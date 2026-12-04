// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2023 Samsung Electronics.
 *
 */

#include <linux/slab.h>
#include <linux/skbuff.h>
#include <linux/netdevice.h>
#include <net/sock.h>
#include <soc/samsung/exynos-cpif-iommu.h>

#include "modem_utils.h"
#include "modem_ctrl.h"
#include "cpif_pdsc_mng.h"

#include <soc/samsung/exynos-pcie-iommu-exp.h>
#include "link_device_pcie_iommu.h"

struct cpif_pdsc_mng *cpif_create_pdsc_mng(struct pktproc_pdsc_info *pinfo, u16 f_pad, u16 e_pad,
		void *pdsc_ap_base, phys_addr_t pdsc_ap_pbase,
		u64 pdsc_cp_base, u64 num_pdsc,
		u64 databuf_cp_pbase, u32 buff_rgn_size,
		bool iocc_enabled, struct device *dev, int pktproc_use_36bit_addr)
{
	struct cpif_pdsc_mng *ret = NULL;
	int i = 0;

	ret = kvzalloc(sizeof(struct cpif_pdsc_mng), GFP_KERNEL);
	if (unlikely(!ret)) {
		mif_err("failed to create pdsc manager\n");
		goto fail;
	}

	pinfo->front_padding_size = f_pad;
	pinfo->end_padding_size = SKB_DATA_ALIGN(e_pad);
	pinfo->align = PDESC_BUF_ALIGN_64B; /* 64 byte size align */
	if (pktproc_use_36bit_addr)
		pinfo->pdsc_pbase = pdsc_cp_base >> 4;
	else
		pinfo->pdsc_pbase = pdsc_cp_base;
	pinfo->num_pdsc = num_pdsc;
	pinfo->fore_ptr = 0;
	pinfo->rear_ptr = 0;
	ret->pinfo = pinfo;

	ret->pdsc_arr = kvzalloc(sizeof(struct cpif_page_desc) * num_pdsc, GFP_KERNEL);
	if (unlikely(!ret->pdsc_arr))
		goto fail;
	for (i = 0; i < num_pdsc; i++)
		ret->pdsc_arr[i].pdsc = (struct pktproc_pdsc *)((u8 *)pdsc_ap_base +
				sizeof(struct pktproc_pdsc) * i);

	ret->page_pool = cpif_page_pool_create(num_pdsc, PDSC_PAGE_SIZE);
	if (unlikely(!ret->page_pool))
		goto fail;

	ret->pdsc_ap_base = pdsc_ap_base;
	ret->pdsc_ap_pbase = pdsc_ap_pbase;
	ret->pdsc_cp_base = pdsc_cp_base;
	ret->page_cp_base = databuf_cp_pbase;
	ret->iocc_enabled = iocc_enabled;
	ret->dma_addr = kzalloc(sizeof(dma_addr_t) * num_pdsc, GFP_KERNEL);
	if (!ret->dma_addr) {
		mif_err("kzalloc() dma_addr failed\n");
		goto fail;
	}
	ret->dev = dev;

	/* sysmmu map page descriptor region and never unmap */
	if (cpif_iommu_map(ret->pdsc_cp_base, ret->pdsc_ap_pbase,
				sizeof(struct pktproc_pdsc) * num_pdsc, DMA_BIDIRECTIONAL))
		goto fail;

	spin_lock_init(&ret->lock);

	mif_info("pdsc manager: pinfo: front pad: %u end pad: %u align: %u pdsc_pbase: 0x%x\n",
			ret->pinfo->front_padding_size, ret->pinfo->end_padding_size,
			ret->pinfo->align, ret->pinfo->pdsc_pbase);
	mif_info("pdsc manager: pinfo: num_pdsc: %u fore: %u rear: %u\n", ret->pinfo->num_pdsc,
			ret->pinfo->fore_ptr, ret->pinfo->rear_ptr);
	mif_info("pdsc manager: pdsc_ap_base: 0x%llx pdsc_ap_pbase: 0x%llx pdsc_cp_base: 0x%llx page_cp_base: 0x%llx iocc_enabled: %u\n",
			(u64)ret->pdsc_ap_base, ret->pdsc_ap_pbase, ret->pdsc_cp_base, ret->page_cp_base, ret->iocc_enabled);

	return ret;

fail:
	mif_err("failed to create pdsc manager\n");
	if (ret) {
		if (ret->pdsc_arr)
			kvfree(ret->pdsc_arr);
		if (ret->page_pool)
			cpif_page_pool_delete(ret->page_pool);
		if (ret->dma_addr)
			kfree(ret->dma_addr);
		kvfree(ret);
	}

	return NULL;
}
EXPORT_SYMBOL(cpif_create_pdsc_mng);

void cpif_exit_pdsc_mng(struct cpif_pdsc_mng *pm)
{
	if (pm) {
		if (pm->page_pool)
			cpif_page_pool_delete(pm->page_pool);
		kvfree(pm->pdsc_arr);
		kvfree(pm);
	}
}
EXPORT_SYMBOL(cpif_exit_pdsc_mng);

static int update_page_desc(struct cpif_pdsc_mng *pm, int i, bool initialize)
{
	struct cpif_page_desc *page_desc = &pm->pdsc_arr[i];
	struct modem_ctl *mc = dev_get_drvdata(pm->dev);
	bool used_tmp_alloc;
	int ret = 0;

	if (page_desc->mapped) {
		if (!pm->iocc_enabled && pm->dma_addr[i]) { /* cache invalidation required */
			dma_unmap_single_attrs(pm->dev, pm->dma_addr[i], PDSC_PAGE_SIZE,
					DMA_FROM_DEVICE, 0);
			pm->dma_addr[i] = 0;
		}
		ret = cpif_iommu_unmap(page_desc->cp_addr, PDSC_PAGE_SIZE);
#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
		ret = pcie_iommu_unmap(cp_shmem_get_base(SHMEM_PKTPROC) + (page_desc->cp_addr-0x20000000), PDSC_PAGE_SIZE, mc->pcie_ch_num);
#endif
		if (ret < 0) {
			mif_err("failed to unmap page desc: %u cp_addr: 0x%llx\n",
					i, page_desc->cp_addr);
			goto done;
		}
		page_desc->mapped = false;
		page_desc->page_allocated = false;
	}

	if (!page_desc->old_ap_refreshed) {
		if (!initialize) {
			if (atomic_read(&page_desc->old_ap_ref)) {
				mif_err("prev old ap addr remains: ref: %u cp_addr: 0x%llx old_ap_addr: 0x%llx\n",
						atomic_read(&page_desc->old_ap_ref),
						page_desc->cp_addr, (u64)page_desc->old_ap_addr);
				mif_err("idx: %u fore: %u rear: %u\n", i, pm->pinfo->fore_ptr,
						pm->pinfo->rear_ptr);
				handle_cp_fault(true);
				ret = -ENOSPC;
				goto done;
			}
			if (unlikely(!page_desc->pdsc->num_pkts)) {
				mif_err("page descriptor returned with no pkts in desc: %u\n", i);
				handle_cp_fault(true);
				ret = -EINVAL;
				goto done;
			}
			page_desc->old_ap_addr = page_desc->ap_addr;
			atomic_set(&page_desc->old_ap_ref, page_desc->pdsc->num_pkts);
			page_ref_add(page_desc->page, page_desc->pdsc->num_pkts - 1);
		} else {
			page_desc->old_ap_addr = NULL;
			atomic_set(&page_desc->old_ap_ref, 0);
		}
		page_desc->old_ap_refreshed = true;
	}

	if (!page_desc->page_allocated) {
		if (!(cm->page_pool->page_alloc_complete)) {
			cpif_page_pool_continue(PDSC_PAGE_SIZE, cm->page_pool);
		page_desc->ap_addr = cpif_page_alloc(pm->page_pool, PDSC_PAGE_SIZE, &used_tmp_alloc);
		if (unlikely(!page_desc->ap_addr)) {
			mif_err("failed to alloc page to page desc: %u cp_addr: 0x%llx\n",
					i, page_desc->cp_addr);
			ret = -ENOMEM;
			goto done;
		}
		page_desc->page_allocated = true;
		page_desc->page = cpif_get_cur_page(pm->page_pool, used_tmp_alloc);
	}


	if (!page_desc->mapped) {
		page_desc->cp_addr = pm->page_cp_base + (PDSC_PAGE_SIZE * i);
		ret = cpif_iommu_map(page_desc->cp_addr, virt_to_phys(page_desc->ap_addr), PDSC_PAGE_SIZE,
				DMA_BIDIRECTIONAL);
#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
		ret = pcie_iommu_map(cp_shmem_get_base(SHMEM_PKTPROC) + (page_desc->cp_addr-0x20000000), virt_to_phys(page_desc->ap_addr), PDSC_PAGE_SIZE, 0, mc->pcie_ch_num);
#endif
		if (unlikely(ret)) {
			mif_err("failed to map page desc: %u cp_addr: 0x%llx\n",
					i, page_desc->cp_addr);
			goto done;
		}
		page_desc->mapped = true;
		page_desc->cp_start_addr = page_desc->cp_addr;
		page_desc->cp_end_addr = page_desc->cp_addr + PDSC_PAGE_SIZE;
		page_desc->ap_start_addr = (u8 *)page_desc->ap_addr;
		page_desc->ap_end_addr = (u8 *)page_desc->ap_addr + PDSC_PAGE_SIZE;
		page_desc->pdsc->cp_page_addr = page_desc->cp_addr;
		page_desc->pdsc->cp_page_size = PDSC_PAGE_SIZE;
		page_desc->pdsc->ap_page_addr = virt_to_phys(page_desc->ap_addr);
		//page_desc->pdsc->num_pkts = 0; /* no init for debugging */

		if (i == 0)
			page_desc->pdsc->pdsc_control = (1 << 7);
		else if (i == (pm->pinfo->num_pdsc - 1))
			page_desc->pdsc->pdsc_control = (1 << 3);
		else
			page_desc->pdsc->pdsc_control = 0;
	}
	if (!pm->iocc_enabled) { /* flush after pdsc update */
		pm->dma_addr[i] = dma_map_single_attrs(pm->dev, page_desc->ap_addr,
				PDSC_PAGE_SIZE, DMA_FROM_DEVICE, 0);
		if (dma_mapping_error(pm->dev, pm->dma_addr[i])) {
			mif_err("dma_map_single_attrs() failed\n");
			pm->dma_addr[i] = 0;
			page_ref_dec(page_desc->page); /* back to pool & recycled later */
			ret = -ENOMEM;
			goto done;
		}
	}

	page_desc->old_ap_refreshed = false;

done:
	return ret;

}

int cpif_init_pdsc_mng(struct cpif_pdsc_mng *pm)
{
	unsigned long flags;
	int i = 0;
	int ret = 0;

	spin_lock_irqsave(&pm->lock, flags);

	if (pm->page_pool)
		cpif_page_pool_init(pm->page_pool);

	pm->pinfo->rear_ptr = 0;

	for (i = 0; i < pm->pinfo->num_pdsc; i++) {
		ret = update_page_desc(pm, i, true);
		if (ret) {
			mif_err("failed to initialize due to page desc %u\n", i);
			goto done;
		}
	}
	pm->pinfo->fore_ptr = pm->pinfo->num_pdsc - 1;

	mif_info("num_pdsc: %u pdsc_ap_base: 0x%llx pdsc_ap_pbase: 0x%llx cp_base: 0x%llx page_cp_base: 0x%llx\n",
			pm->pinfo->num_pdsc, (u64)pm->pdsc_ap_base, pm->pdsc_ap_pbase, pm->pdsc_cp_base,
			pm->page_cp_base);
done:
	spin_unlock_irqrestore(&pm->lock, flags);
	return ret;
}
EXPORT_SYMBOL(cpif_init_pdsc_mng);

int cpif_update_pdsc_arr(struct cpif_pdsc_mng *pm)
{
	struct pktproc_pdsc_info *pinfo = pm->pinfo;
	u32 idx = pinfo->fore_ptr;
	u32 space = circ_get_space(pinfo->num_pdsc, idx, pinfo->rear_ptr);
	unsigned long flags;
	int ret = 0;

	spin_lock_irqsave(&pm->lock, flags);

	if (space == 0) /* no more pkts to handle */
		goto done;

	while (space) {
		idx = circ_new_ptr(pinfo->num_pdsc, idx, 1);
		ret = update_page_desc(pm, idx, false);
		if (ret) {
			mif_err("failed to update pdsc_arr at idx: %u\n", idx);
			if (idx == 0)
				idx = pinfo->num_pdsc - 1;
			else
				idx--;
			goto done;
		}
		space--;
	}

done:
	pinfo->fore_ptr = idx;
	spin_unlock_irqrestore(&pm->lock, flags);

	return ret;
}
EXPORT_SYMBOL(cpif_update_pdsc_arr);

void *get_ap_vaddr(struct cpif_pdsc_mng *pm, u64 cp_addr, bool drain, int *page_idx, u32 buff_idx)
{
	u32 offset = 0;
	void *ap_addr = NULL;
	struct cpif_page_desc *page_desc = NULL;
	static int prev_old_ref = 0;
	static int prev_page_idx = 0;

	/* first, get index of page that cp_addr belongs to */
	*page_idx = (cp_addr - pm->page_cp_base) / PDSC_PAGE_SIZE;
	page_desc = &pm->pdsc_arr[*page_idx];
	offset = cp_addr - page_desc->cp_addr;

	if (unlikely(!page_desc->old_ap_addr)) {
		mif_err("old ap address not found: idx: %u cp_addr: 0x%llx page cp addr: 0x%llx\n",
				*page_idx, cp_addr, page_desc->pdsc->cp_page_addr);
		goto done;
	}
	ap_addr = (void *)((u8 *)page_desc->old_ap_addr + offset);
	if (drain) {
		if (atomic_read(&page_desc->old_ap_ref) == 0) {
			mif_err("ref already 0: pdsc: %u desc: %u cp_addr: 0x%llx ap_addr: 0x%llx page_cp_addr: 0x%llx\n",
					*page_idx, buff_idx, cp_addr, (u64)ap_addr, page_desc->cp_addr);
			ap_addr = NULL;
			goto done;
		}
		atomic_dec(&page_desc->old_ap_ref);
	}

	if (prev_old_ref != 0 && prev_page_idx != *page_idx) { /* prev idx not drained yet */
		mif_err("Prev page not drained yet: page_idx: %u old_ref: %u, cp_addr: 0x%llx\n",
				*page_idx, prev_old_ref, cp_addr);
		ap_addr = NULL;
		goto done;
	} else {
		prev_page_idx = *page_idx;
		prev_old_ref = atomic_read(&page_desc->old_ap_ref);
	}

done:
	return ap_addr;
}
EXPORT_SYMBOL(get_ap_vaddr);

u8 *use_page_from_pdsc(struct cpif_pdsc_mng *pm, u32 packet_len, u64 *cp_addr)
{
	u32 total_pkt_size = ALIGN(pm->pinfo->front_padding_size + packet_len +
			pm->pinfo->end_padding_size, 64);
	struct pktproc_pdsc_info *pinfo = pm->pinfo;
	struct cpif_page_desc *page_desc = &pm->pdsc_arr[pinfo->rear_ptr];
	u8 *ap_addr = NULL;
	unsigned long flags;

	if (pinfo->rear_ptr == pinfo->fore_ptr) /* no more space left */ {
		mif_err("no more page to write: page desc: rear: %u fore: %u\n",
				pinfo->rear_ptr, pinfo->fore_ptr);
		return NULL;
	}

	spin_lock_irqsave(&pm->lock, flags);
	if (total_pkt_size > (page_desc->cp_end_addr - page_desc->cp_start_addr)) {
		u32 space = circ_get_space(pinfo->num_pdsc, pinfo->rear_ptr, pinfo->fore_ptr);

		if (space < 1) {
			mif_err("no more page to use: rear: %u fore: %u space: %u\n",
					pinfo->rear_ptr, pinfo->fore_ptr, space);
			return NULL;
		}

		pinfo->rear_ptr = circ_new_ptr(pm->pinfo->num_pdsc, pinfo->rear_ptr, 1);
		page_desc = &pm->pdsc_arr[pinfo->rear_ptr];
		page_desc->pdsc->num_pkts = 0;
	}
	ap_addr = page_desc->ap_start_addr;
	*cp_addr = page_desc->cp_start_addr;
	page_desc->ap_start_addr += total_pkt_size;
	page_desc->cp_start_addr += total_pkt_size;
	page_desc->pdsc->num_pkts++;
	spin_unlock_irqrestore(&pm->lock, flags);

	return ap_addr;
}
EXPORT_SYMBOL(use_page_from_pdsc);

void complete_page_of_pdsc(struct cpif_pdsc_mng *pm)
{
	struct pktproc_pdsc_info *pinfo = pm->pinfo;
	u32 space = circ_get_space(pinfo->num_pdsc, pinfo->rear_ptr, pinfo->fore_ptr);
	struct cpif_page_desc *page_desc = &pm->pdsc_arr[pinfo->rear_ptr];

	if (space < 1) {
		mif_err("no more page to use: rear: %u fore: %u space: %u\n",
				pinfo->rear_ptr, pinfo->fore_ptr, space);
		page_desc->cp_start_addr = page_desc->cp_end_addr; /* prevent usage */
		return;
	}
	pinfo->rear_ptr = circ_new_ptr(pm->pinfo->num_pdsc, pinfo->rear_ptr, 1);
	pm->pdsc_arr[pinfo->rear_ptr].pdsc->num_pkts = 0;
	return;
}
EXPORT_SYMBOL(complete_page_of_pdsc);


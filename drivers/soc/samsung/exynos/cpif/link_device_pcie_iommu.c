// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2021 Samsung Electronics.
 *
 */
#include <linux/of.h>
#include <linux/of_platform.h>
#include <soc/samsung/exynos-hsi-iommu-exp.h>
#include "link_device_pcie_iommu.h"

void cpif_pcie_iommu_enable_regions(struct mem_link_device *mld, struct device_node *np)
{
	static bool enabled_region;
	struct pktproc_adaptor *ppa = &mld->pktproc;
	struct device_node *np_pcie;
	struct platform_device *pdev_pcie;
	struct iommu_domain *iommu_dom = NULL;
	u32 shmem_idx;
	u32 size;
	int ret;
	int vid = 0;

	if (enabled_region)
		return;

	if (of_property_read_u32(np, "vid", &vid)) {
		mif_err("Failed to parse the pcie vid\n");
		return;
	}
	np_pcie = of_parse_phandle(np, "sysmmu_pcie", 0);
	if (!np_pcie) {
		mif_err("Failed to get pcie sysmmu device node\n");
		return;
	}
	pdev_pcie = of_find_device_by_node(np_pcie);
	if (!pdev_pcie) {
		mif_err("Failed to get pcie sysmmu platform device\n");
		return;
	}
	iommu_dom = hsi_sysmmu_get_domain_for_dev(&pdev_pcie->dev, vid);
	if (!iommu_dom) {
		mif_err("Failed to get iommu domain\n");
		return;
	}

	for (shmem_idx = 0 ; shmem_idx < MAX_CP_SHMEM ; shmem_idx++) {
		if (shmem_idx == SHMEM_MSI && !(mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE))
			continue;

		if (shmem_idx == SHMEM_PKTPROC)
#if !IS_ENABLED(CONFIG_CP_PKTPROC_DL_PDSC) && IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
			size = ppa->desc_rgn_offset - ppa->info_rgn_offset;
#else
			size = ppa->buff_rgn_offset - ppa->info_rgn_offset;
#endif
		else
			size = cp_shmem_get_size(shmem_idx);

		if (cp_shmem_get_base(shmem_idx)) {
			ret = hsi_sysmmu_map(iommu_dom,
					cp_shmem_get_base(shmem_idx),
					cp_shmem_get_base(shmem_idx),
					size, 0);
			if (ret < 0)
				mif_err("Failed to hsi_sysmmu_map(%d): %d\n", __LINE__, ret);
			mif_info("pcie iommu idx:%d addr:0x%08lx size:0x%08x ret:%d\n",
					shmem_idx, cp_shmem_get_base(shmem_idx), size, ret);
		}
	}

	enabled_region = true;
}

int cpif_pcie_iommu_init(struct pktproc_queue *q)
{
	struct cpif_pcie_iommu_ctrl *ioc = &q->ioc;
	size_t size = sizeof(void *) * q->num_desc;

	mif_info("iommu init num_desc:%u\n", q->num_desc);

	if (ioc->pf_buf) {
		memset(ioc->pf_buf, 0, size);
	} else {
		ioc->pf_buf = kvzalloc(size, GFP_KERNEL);
		if (!ioc->pf_buf)
			return -ENOMEM;
	}

	return 0;
}

void cpif_pcie_iommu_try_ummap_va(struct pktproc_queue *q, unsigned long src_pa,
				  void *addr, u32 idx)
{
/* remove unuse function */
#if 0
	struct modem_ctl *mc = dev_get_drvdata(q->ppa->dev);
	struct cpif_pcie_iommu_ctrl *ioc = &q->ioc;
	u32 unmap_size;
	size_t ret;

	if (!ioc->unmap_src_pa)
		goto set_unmap;

	unmap_size = !idx ? ioc->end_map_size : ioc->unmap_page_size;

	if (src_pa >= ioc->unmap_src_pa && src_pa < ioc->unmap_src_pa + unmap_size)
		return;

	ret = pcie_iommu_unmap(ioc->unmap_src_pa, unmap_size, mc->pcie_ch_num);
	if (ret != unmap_size) {
		mif_err("invalid unmap size:0x%zX expected:0x%X src_pa:0x%lX\n",
			ret, unmap_size, ioc->unmap_src_pa);
	}
	ioc->mapped_cnt--;
	ioc->mapped_size -= unmap_size;

set_unmap:
	ioc->unmap_src_pa = src_pa;
	ioc->unmap_page_size = page_size(virt_to_head_page(addr));
#endif
}

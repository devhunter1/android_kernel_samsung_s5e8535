// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2021 Samsung Electronics.
 *
 */

#include <linux/slab.h>
#include <linux/skbuff.h>
#include <linux/netdevice.h>
#include <net/sock.h>

#include "cpif_netrx_mng.h"
#include <soc/samsung/exynos-hsi-iommu-exp.h>

struct cpif_netrx_mng *cpif_create_netrx_mng(struct cpif_addr_pair *desc_addr_pair,
						u64 desc_size, u64 databuf_cp_pbase,
						u64 frag_size, u64 num_packet,
						struct iommu_domain *dom)
{
	struct cpif_netrx_mng *cm;
	u64 temp;
	u64 num_packet_per_page;
	u64 total_page_count;
	u64 tmp_size;

	if (!desc_addr_pair) {
		mif_err("desc addr pair not given\n");
		return NULL;
	}

	cm = kvzalloc(sizeof(struct cpif_netrx_mng), GFP_KERNEL);
	if (unlikely(!cm))
		goto fail_cm;

	cm->use_one_vmap = desc_addr_pair->is_tmp_alloc;
	cm->frag_size = frag_size;
	cm->num_packet = num_packet;

	cm->apair_arr = kvzalloc(sizeof(struct cpif_addr_pair) * num_packet, GFP_KERNEL);
	if (unlikely(!cm->apair_arr))
		goto fail_apair_arr;

	/*
	 * finding the least number of pages required for data map
	 * reserve twice as large of the least required
	 */
	num_packet_per_page = NETRX_POOL_PAGE_SIZE / frag_size;
	total_page_count = (num_packet / num_packet_per_page) * CPIF_PAGE_POOL_MULT + 1;
	/**
	 * total buffer size is calculated based on worst case. buffer
	 * composed of 4KB pages only
	 */
	cm->total_buf_size = (total_page_count  + 1) * NETRX_POOL_PAGE_SIZE;

	cm->desc_map = cpif_vmap_create(desc_addr_pair->cp_addr, desc_size, desc_size, 0, dom);
	if (!cm->desc_map)
		goto fail_vmap;

	cm->data_map = cpif_vmap_create(databuf_cp_pbase, cm->total_buf_size, frag_size,
			cm->use_one_vmap ? num_packet : total_page_count, dom);
	if (!cm->data_map) {
		cpif_vmap_free(cm->desc_map);
		goto fail_vmap;
	}

	if (!cm->use_one_vmap) {
		tmp_size = calc_vmap_size(frag_size, PAGE_SIZE, num_packet);
		temp = calc_vmap_size(frag_size, NETRX_POOL_PAGE_SIZE, num_packet);
		tmp_size = tmp_size > temp ? tmp_size : temp;
		cm->temp_map = cpif_vmap_create(databuf_cp_pbase + cm->total_buf_size, tmp_size, frag_size,
				num_packet, dom);
		cm->total_buf_size += tmp_size;
	} else
		cm->temp_map = cm->data_map;

	if (!cm->use_one_vmap && !cm->temp_map) {
		cpif_vmap_free(cm->desc_map);
		cpif_vmap_free(cm->data_map);
		goto fail_vmap;
	}

	/* map descriptor region in advance */
	temp = cpif_vmap_map_area(cm->desc_map, 0, 0, virt_to_phys(desc_addr_pair->ap_addr));
	if (temp != desc_addr_pair->cp_addr)
		goto fail;

	/* create recycling page array */
	cm->data_pool = cpif_page_pool_create((num_packet / num_packet_per_page), NETRX_POOL_PAGE_SIZE);
	if (unlikely(!cm->data_pool))
		goto fail;

	mif_info("netrx mng: num_packet: %llu frag_size: %llu total_buf_size: %llu\n",
		 cm->num_packet, cm->frag_size, cm->total_buf_size);
	mif_info("desc vmap: va_start: 0x%llX va_end: 0x%llX va_size: %llu\n",
		 cm->desc_map->va_start, cm->desc_map->va_end, cm->desc_map->va_size);
	mif_info("data vmap: va_start: 0x%llX va_end: 0x%llX va_size: %llu\n",
		 cm->data_map->va_start, cm->data_map->va_end, cm->data_map->va_size);
	mif_info("temp vmap: va_start: 0x%llX va_end: 0x%llX va_size: %llu\n",
		 cm->temp_map->va_start, cm->temp_map->va_end, cm->temp_map->va_size);
	mif_info("data_pool: num_pages: %d\n", cm->data_pool->rpage_arr_len);

	return cm;

fail:
	cpif_vmap_free(cm->desc_map);
	cpif_vmap_free(cm->data_map);
	if (!cm->use_one_vmap) cpif_vmap_free(cm->temp_map);
fail_vmap:
	kvfree(cm->apair_arr);
fail_apair_arr:
	kvfree(cm);

fail_cm:
	return NULL;
}
EXPORT_SYMBOL(cpif_create_netrx_mng);

void cpif_exit_netrx_mng(struct cpif_netrx_mng *cm)
{
	if (cm) {
		if (cm->data_pool)
			cm->data_pool = cpif_page_pool_delete(cm->data_pool);

		cpif_vmap_free(cm->desc_map);
		cpif_vmap_free(cm->data_map);
		if (!cm->use_one_vmap) cpif_vmap_free(cm->temp_map);
		kvfree(cm->apair_arr);
		kvfree(cm);
	}
}
EXPORT_SYMBOL(cpif_exit_netrx_mng);

void cpif_init_netrx_mng(struct cpif_netrx_mng *cm)
{
	if (cm->data_map && cm->data_pool) {
		int i = cm->unmap_idx;

		cpif_vmap_init(cm->data_map);
		if (!cm->use_one_vmap) cpif_vmap_init(cm->temp_map);
		cpif_page_pool_init(cm->data_pool);

		while (i != cm->map_idx) {
			if (++i >= cm->num_packet)
				i = 0;
			__free_pages(cm->apair_arr[i].page, cm->apair_arr[i].page_order);
			cm->apair_arr[i].vmap_flag = 0;
		}

		memset(cm->apair_arr, 0, sizeof(struct cpif_addr_pair) * cm->num_packet);
		cm->map_idx = 0;
		cm->unmap_idx = 0;
	}
}
EXPORT_SYMBOL(cpif_init_netrx_mng);

struct cpif_addr_pair *cpif_map_rx_buf(struct cpif_netrx_mng *cm, u32 idx)
{
	struct page *page;
	void *data;
	u64 page_size, cp_addr;
	struct cpif_addr_pair *ret = NULL;
	bool used_tmp_alloc = false;
	struct cpif_vmap_item *in_item;

	if (unlikely(!cm->data_map)) {
		mif_err_limited("data map is not created yet\n");
		goto done;
	}

	if (unlikely(!cm->temp_map)) {
		mif_err_limited("temp map is not created yet\n");
		goto done;
	}

	data = cpif_page_alloc(cm->data_pool, cm->frag_size, &used_tmp_alloc);
	if (!data) {
		mif_err_limited("failed to page alloc: return\n");
		goto done;
	}

	page = cpif_get_cur_page(cm->data_pool, used_tmp_alloc);
	page_size = cpif_cur_page_size(cm->data_pool, used_tmp_alloc);

	if (used_tmp_alloc || cm->use_one_vmap) {
		cp_addr = cpif_vmap_map_area(cm->temp_map, page_to_phys(page),
						page_size, virt_to_phys(data));
	} else {
		in_item = &cm->data_map->item_arr[cm->data_pool->rpage_arr_idx];
		if (!in_item->vaddr_base)
			cp_addr = cpif_vmap_map_area(cm->data_map, page_to_phys(page),
						page_size, virt_to_phys(data));
		else
			cp_addr = in_item->vaddr_base + virt_to_phys(data) - page_to_phys(page);
	}

	if (!cp_addr) {  /* cp_addr cannot be allocated */
		mif_err_limited("failed to vmap and get cp_addr\n");
		goto done;
	}

	/* returns addr that cp is allowed to write */
	ret = &cm->apair_arr[idx];

	ret->cp_addr = cp_addr;
	ret->ap_addr = data;
	ret->page = page;
	ret->page_order = get_order(page_size);
	ret->vmap_flag = 1;
	cm->map_idx = idx;

	if (used_tmp_alloc)
		ret->is_tmp_alloc = 1;
	else
		ret->is_tmp_alloc = 0;

done:
	return ret;
}
EXPORT_SYMBOL(cpif_map_rx_buf);

void *cpif_unmap_rx_buf(struct cpif_netrx_mng *cm, u32 idx)
{
	u64 ap_paddr = 0;
	void *ap_addr = NULL;
	struct cpif_addr_pair *apair = &cm->apair_arr[idx];

	if (unlikely(!cm->data_map)) {
		mif_err_limited("data map does not exist\n");
		goto done;
	}

	if (unlikely(!cm->temp_map)) {
		mif_err_limited("temp map does not exist\n");
		goto done;
	}

	if (cm->already_retrieved) {
		ap_addr = cm->already_retrieved;
		cm->already_retrieved = NULL;
		goto done;
	}

	if (apair->is_tmp_alloc || cm->use_one_vmap) {
		if (likely(apair->vmap_flag)) {
			ap_paddr = cpif_vmap_unmap_area(cm->temp_map, apair->cp_addr);
			apair->vmap_flag = 0;
		} else {
			mif_err("address apair already unmapped! : %d\n", idx);
			ap_addr = apair->ap_addr;
			goto done;
		}
		if (unlikely(!ap_paddr)) {
			mif_err_limited("failed to receive ap_addr\n");
			goto done;
		}

		ap_addr = phys_to_virt(ap_paddr);
	} else
		ap_addr = apair->ap_addr;

	cm->unmap_idx = idx;

done:
	return ap_addr; /* returns NULL or unmapped AP virtual address */
}
EXPORT_SYMBOL(cpif_unmap_rx_buf);

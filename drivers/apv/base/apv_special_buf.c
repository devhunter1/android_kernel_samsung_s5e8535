// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/base/apv_special_buf.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/dma-heap.h>
#include <linux/iommu.h>

#include "apv_special_buf.h"

#include "helper/apv_debug.h"

static inline size_t __apv_get_sg_length(struct sg_table *sgt)
{
	struct scatterlist *sg;
	size_t size = 0;
	int i;

	for_each_sg(sgt->sgl, sg, sgt->orig_nents, i) {
		size += sg->length;
	}

	return size;
}

static int __apv_fw_alloc(apv_special_buf *buf, struct device *device)
{
	struct page *fw_pages;
	unsigned long nr_pages = buf->size >> PAGE_SHIFT;
	int ret;

	apv_debug_enter();

	buf->cma_area = device->cma_area;
	fw_pages = cma_alloc(buf->cma_area, nr_pages, 0, false);
	if (!fw_pages) {
		dev_err(device, "Failed to allocate with CMA\n");
		apv_debug_leave();
		return -ENOMEM;
	}

	buf->sgt = kmalloc(sizeof(struct sg_table), GFP_KERNEL);
	if (!buf->sgt) {
		dev_err(device, "Failed to allocate with kmalloc\n");
		goto err_cma_alloc;
	}

	ret = sg_alloc_table(buf->sgt, 1, GFP_KERNEL);
	if (ret) {
		dev_err(device, "Failed to allocate sg_table\n");
		goto err_sg_alloc;
	}

	sg_set_page(buf->sgt->sgl, fw_pages, buf->size, 0);

	buf->paddr = page_to_phys(fw_pages);
	buf->vaddr = phys_to_virt(buf->paddr);

	apv_debug_leave();
	return 0;

err_sg_alloc:
	kfree(buf->sgt);
	buf->sgt = NULL;
err_cma_alloc:
	cma_release(buf->cma_area, fw_pages, nr_pages);

	apv_debug_leave();
	return -ENOMEM;
}

static void __apv_fw_free(apv_special_buf *buf)
{
	apv_debug_enter();

	if (buf->sgt) {
		cma_release(buf->cma_area, phys_to_page(buf->paddr), (buf->size >> PAGE_SHIFT));
		sg_free_table(buf->sgt);
		kfree(buf->sgt);
	}
	buf->sgt = NULL;
	buf->dma_buf = NULL;
	buf->attachment = NULL;
	buf->daddr = 0;
	buf->vaddr = NULL;
	buf->name[0] = 0;

	apv_debug_leave();
}

static int __apv_dma_heap_alloc(apv_special_buf *buf, struct device *device)
{
	struct dma_heap *dma_heap;
	struct iosys_map map = IOSYS_MAP_INIT_VADDR(NULL);
	const char *heapname;
	int ret = 0;

	apv_debug_enter();

	heapname = "system-uncached";

	/* control by DMA heap API */
	dma_heap = dma_heap_find(heapname);
	if (!dma_heap) {
		apv_err("Failed to get DMA heap (name: %s)\n", heapname);
		goto err_dma_heap_find;
	}

	buf->dma_buf = dma_heap_buffer_alloc(dma_heap, buf->size, 0, 0);
	if (IS_ERR(buf->dma_buf)) {
		apv_err("Failed to allocate buffer (err %ld)\n", PTR_ERR(buf->dma_buf));
		goto err_dma_heap_alloc;
	}
	apv_debug(4, "dma_heap_buffer_alloc(buf size: %zu)\n", buf->size);

	dma_heap_put(dma_heap);

	/* control by DMA buf API */
	buf->attachment = dma_buf_attach(buf->dma_buf, device);
	if (IS_ERR(buf->attachment)) {
		apv_err("Failed to get dma_buf_attach (err %ld)\n", PTR_ERR(buf->attachment));
		goto err_attach;
	}

	buf->sgt = dma_buf_map_attachment_unlocked(buf->attachment, DMA_BIDIRECTIONAL);
	if (IS_ERR(buf->sgt)) {
		apv_err("Failed to get sgt (err %ld)\n", PTR_ERR(buf->sgt));
		goto err_map;
	}

	buf->daddr = sg_dma_address(buf->sgt->sgl);
	if (IS_ERR_VALUE(buf->daddr)) {
		apv_err("Failed to get iova (err 0x%p)\n", &buf->daddr);
		goto err_daddr;
	}

	buf->map_size = __apv_get_sg_length(buf->sgt);
	if (!buf->map_size || (buf->map_size < buf->size)) {
		apv_err("Failed to get iova map size (sg length: %zu / buf size: %zu)\n",
			buf->map_size, buf->size);
		goto err_vaddr;
	}

	ret = dma_buf_vmap_unlocked(buf->dma_buf, &map);
	if (ret) {
		apv_err("Failed to get vaddr\n");
		goto err_vaddr;
	}

	buf->vaddr = map.vaddr;
	buf->paddr = page_to_phys(sg_page(buf->sgt->sgl));

	apv_debug_leave();
	return 0;

err_vaddr:
	buf->vaddr = NULL;
	buf->map_size = 0;
err_daddr:
	buf->daddr = 0;
	dma_buf_unmap_attachment_unlocked(buf->attachment, buf->sgt, DMA_BIDIRECTIONAL);
err_map:
	buf->sgt = NULL;
	dma_buf_detach(buf->dma_buf, buf->attachment);
err_attach:
	buf->attachment = NULL;
	dma_buf_put(buf->dma_buf);
err_dma_heap_alloc:
	dma_heap_put(dma_heap);
	buf->dma_buf = NULL;
err_dma_heap_find:

	apv_debug_leave();
	return -ENOMEM;
}

static void __apv_dma_heap_free(apv_special_buf *buf)
{
	struct iosys_map map = IOSYS_MAP_INIT_VADDR(buf->vaddr);

	apv_debug_enter();

	if (buf->vaddr)
		dma_buf_vunmap_unlocked(buf->dma_buf, &map);
	if (buf->sgt)
		dma_buf_unmap_attachment_unlocked(buf->attachment, buf->sgt, DMA_BIDIRECTIONAL);
	if (buf->attachment)
		dma_buf_detach(buf->dma_buf, buf->attachment);
	if (buf->dma_buf)
		dma_buf_put(buf->dma_buf);

	buf->dma_buf = NULL;
	buf->attachment = NULL;
	buf->sgt = NULL;
	buf->daddr = 0;
	buf->vaddr = NULL;
	buf->map_size = 0;

	apv_debug_leave();
}

int apv_get_special_buf(apv_special_buf *buf, struct device *device)
{
	int ret = 0;

	apv_debug_enter();

	switch (buf->buftype) {
	case APVBUF_FIRMWARE:
		ret = __apv_fw_alloc(buf, device);
		break;
	case APVBUF_NORMAL:
		ret = __apv_dma_heap_alloc(buf, device);
		break;
	default:
		ret = -EINVAL;
	}

	apv_debug_leave();
	return ret;
}

int apv_cleanup_special_buf(apv_special_buf *buf)
{
	int ret = 0;

	apv_debug_enter();

	switch (buf->buftype) {
	case APVBUF_FIRMWARE:
		__apv_fw_free(buf);
		break;
	case APVBUF_NORMAL:
		__apv_dma_heap_free(buf);
		break;
	default:
		ret = -EINVAL;
	}

	apv_debug_leave();
	return 0;
}

MODULE_IMPORT_NS(DMA_BUF);

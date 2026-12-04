// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/base/apv_ush.c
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

#include "apv_ush.h"

#include "helper/apv_debug.h"

int apv_get_ush(apv_ush *handle, char *name)
{
	struct iosys_map map = IOSYS_MAP_INIT_VADDR(NULL);
	int ret = 0;

	apv_debug_enter();

	handle->dma_buf = dma_buf_get(handle->fd);
	if (IS_ERR(handle->dma_buf)) {
		apv_err("[MEMINFO][SH][%s] Failed to import fd\n", name);
		ret = PTR_ERR(handle->dma_buf);
		goto import_dma_fail;
	}

	if (handle->dma_buf->size < handle->size) {
		apv_err("[MEMINFO][SH][%s] User-provided dma_buf size(%ld) is smaller than required size(%ld)\n",
				name, handle->dma_buf->size, handle->size);
		ret = -EINVAL;
		goto dma_buf_size_fail;
	}
	ret = dma_buf_vmap_unlocked(handle->dma_buf, &map);
	if (ret) {
		apv_err("[MEMINFO][SH][%s] Failed to get kernel virtual address\n", name);
		ret = -EINVAL;
		goto map_kernel_fail;
	}

	handle->vaddr = map.vaddr;
	apv_debug(4, "[MEMINFO][SH][%s] shared handle fd: %d, vaddr: 0x%p, buf size: %zu, data size: %zu\n",
			name, handle->fd, handle->vaddr, handle->dma_buf->size, handle->size);

	apv_debug_leave();
	return 0;

map_kernel_fail:
	handle->vaddr = NULL;
dma_buf_size_fail:
	dma_buf_put(handle->dma_buf);
import_dma_fail:
	handle->dma_buf = NULL;
	handle->fd = -1;

	apv_debug_leave();
	return ret;
}

void apv_cleanup_ush(apv_ush *handle)
{
	struct iosys_map map = IOSYS_MAP_INIT_VADDR(handle->vaddr);

	apv_debug_enter();

	if (handle->vaddr)
		dma_buf_vunmap_unlocked(handle->dma_buf, &map);

	if (handle->dma_buf)
		dma_buf_put(handle->dma_buf);

	handle->size = 0;
	handle->dma_buf = NULL;
	handle->vaddr = NULL;
	handle->fd = -1;

	apv_debug_leave();
}

MODULE_IMPORT_NS(DMA_BUF);

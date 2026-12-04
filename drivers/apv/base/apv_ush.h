/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/base/apv_ush.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_USH_H
#define __APV_USH_H __FILE__

#include <linux/dma-buf.h>

typedef struct apv_ush {
	int fd;
	size_t size;
	struct dma_buf *dma_buf;
	void *vaddr;
} apv_ush;

static inline void apv_init_ush(apv_ush *handle)
{
	handle->fd = -1;
	handle->dma_buf = NULL;
	handle->vaddr = NULL;
}

static inline void apv_init_ush_w_size(apv_ush *handle, size_t s)
{
	handle->fd = -1;
	handle->size = s;
	handle->dma_buf = NULL;
	handle->vaddr = NULL;
}

int apv_get_ush(apv_ush *handle, char *name);
void apv_cleanup_ush(apv_ush *handle);

#endif /* __APV_USH_H */

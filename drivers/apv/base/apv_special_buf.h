/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/base/apv_special_buf.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_SPECIAL_BUF_H
#define __APV_SPECIAL_BUF_H __FILE__

#include <linux/dma-buf.h>
#include <linux/scatterlist.h>
#include <linux/cma.h>
#include <linux/types.h>
#include <linux/device.h>

#define APV_NUM_SPECIAL_BUF_NAME 25

typedef enum apv_special_buf_type {
	APVBUF_INVALID = 0,
	APVBUF_NORMAL,
	APVBUF_FIRMWARE,
} apv_special_buf_type;

typedef struct apv_special_buf {
	apv_special_buf_type buftype;
	struct dma_buf *dma_buf;
	struct dma_buf_attachment *attachment;
	struct sg_table *sgt;
	dma_addr_t daddr;
	dma_addr_t iova;
	phys_addr_t paddr;
	void *vaddr;
	size_t size;
	size_t map_size;
	struct cma *cma_area;
	char name[APV_NUM_SPECIAL_BUF_NAME];
} apv_special_buf;

int apv_get_special_buf(apv_special_buf *buf, struct device *device);
int apv_cleanup_special_buf(apv_special_buf *buf);

#endif /* __APV_SPECIAL_BUF_H */

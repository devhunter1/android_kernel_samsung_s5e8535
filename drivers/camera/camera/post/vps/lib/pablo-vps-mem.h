/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung EXYNOS CAMERA PostProcessing VPS driver
 *
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef VPS_MEM_H
#define VPS_MEM_H

#include <linux/types.h>
#include "pablo-mem.h"
#include "pablo-vps-debug.h"
#include "pablo-kernel-variant.h"

#define VPS_CMA_RETRY_CNT 100
#define VPS_CMA_SLEEP_US  10000

struct vps_mem {
	struct device *dev;
	struct is_mem mem;
	struct cma *cma;
	const struct vps_dma_ops *dma_ops;
	const struct vps_cma_ops *cma_ops;
};

struct vps_dma_buf {
	struct dma_buf *dmabuf;
	struct dma_buf_attachment *attachment;
	struct sg_table *sgt;
	ulong kva;
	dma_addr_t dva;
	enum dma_data_direction dir;
};

struct pb_set {
	struct is_priv_buf *pb;
	ulong kva;
	dma_addr_t dva;
	phys_addr_t paddr;
	struct page *pg;
	size_t cma_size;
};

static inline dma_addr_t vps_dma_map_page(struct device *dev, struct page *page, size_t offset,
					  size_t size, enum dma_data_direction dir)
{
	return dma_map_page_attrs(dev, page, offset, size, dir, 0);
}

static inline void vps_dma_unmap_page(struct device *dev, dma_addr_t addr, size_t size,
				      enum dma_data_direction dir)
{
	dma_unmap_page_attrs(dev, addr, size, dir, 0);
}

struct vps_cma_ops {
	struct page *(*cma_alloc)(struct cma *cma, unsigned long count, unsigned int align,
				  bool no_warn);
	dma_addr_t (*map_page)(struct device *dev, struct page *page, size_t offset, size_t size,
			       enum dma_data_direction dir);
	void (*unmap_page)(struct device *dev, dma_addr_t addr, size_t size,
			   enum dma_data_direction dir);
	bool (*cma_release)(struct cma *cma, const struct page *pages, unsigned long count);
	phys_addr_t (*get_paddr)(struct pb_set *pb_set);
	ulong (*get_kva)(struct pb_set *pb_set);
	void (*sync_single_for_device)(struct device *dev, dma_addr_t addr, size_t size,
				       enum dma_data_direction dir);
};
struct vps_dma_ops {
	struct dma_buf_attachment *(*attach)(struct dma_buf *dma_buf, struct device *dev);
	void (*detach)(struct dma_buf *dma_buf, struct dma_buf_attachment *db_attach);
	struct dma_buf *(*get)(int fd);
	void (*put)(struct dma_buf *dma_buf);
	struct sg_table *(*map_attachment)(struct dma_buf_attachment *db_attach,
					   enum dma_data_direction dir);
	void (*unmap_attachment)(struct dma_buf_attachment *db_attach, struct sg_table *sgt,
				 enum dma_data_direction dir);
	int (*begin_cpu_access)(struct dma_buf *dma_buf, enum dma_data_direction dir);
	int (*end_cpu_access)(struct dma_buf *dma_buf, enum dma_data_direction dir);
	void *(*vmap)(struct dma_buf *dma_buf);
	void (*vunmap)(struct dma_buf *dbuf, void *kva);
	dma_addr_t (*get_dva)(struct scatterlist *sg);
};

struct vps_mem *vps_mem_init(struct platform_device *pdev);
void vps_mem_deinit(struct vps_mem *vps_mem);
int vps_alloc_cma(struct vps_mem *vps_mem, struct pb_set *pb_set, size_t size);
void vps_free_cma(struct vps_mem *vps_mem, struct pb_set *pb_set, size_t size);
int vps_alloc_heap(struct vps_mem *vps_mem, struct pb_set *pb_set, size_t size, bool uncached);
int vps_dma_sync(struct pb_set *pb_set);
void vps_free_heap(struct pb_set *pb_set);
dma_addr_t vps_get_dva_from_sg(struct scatterlist *sg);
const struct vps_cma_ops *vps_get_cma_ops(void);
const struct vps_dma_ops *vps_get_dma_ops(void);
int vps_dma_buf_map(struct vps_mem *vps_mem, struct vps_dma_buf *dbuf, int dmafd, bool is_need_kva,
		    struct device *dev);
void vps_dma_buf_unmap(struct vps_mem *vps_mem, struct vps_dma_buf *dbuf);
#endif /* VPS_COMMON_CONFIG_H */

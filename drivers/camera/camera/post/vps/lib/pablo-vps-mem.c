// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung EXYNOS CAMERA PostProcessing vps driver
 *
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/of_reserved_mem.h>
#include <linux/cma.h>
#include <linux/dma-map-ops.h>

#include "pablo-vps-mem.h"

struct vps_mem *vps_mem_init(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct vps_mem *vps_mem;
	int ret = 0;

	vps_mem = pablo_zalloc(sizeof(*vps_mem), GFP_KERNEL);
	if (!vps_mem)
		return ERR_PTR(-ENOMEM);

	vps_mem->dev = dev;
	ret = is_mem_init(&vps_mem->mem, pdev);
	if (ret) {
		vps_err("failed to init is_mem(ret:%d)\n", ret);
		goto cleanup;
	}

	if (of_property_read_bool(dev->of_node, "fw_bin-cma-alloc")) {
		ret = of_reserved_mem_device_init(dev);
		if (ret) {
			vps_err("failed to get VCPU rmem region(ret:%d)", ret);
			goto cleanup;
		}

		vps_mem->cma = dev_get_cma_area(dev);
		vps_mem->cma_ops = vps_get_cma_ops();
	}

	vps_mem->dma_ops = vps_get_dma_ops();
	dma_set_mask(&pdev->dev, DMA_BIT_MASK(32));

	return vps_mem;

cleanup:
	pablo_mem_deinit(&vps_mem->mem);
	pablo_free(vps_mem);

	return ERR_PTR(ret);
}
KUNIT_EXPORT_SYMBOL(vps_mem_init);

void vps_mem_deinit(struct vps_mem *vps_mem)
{
	struct device *dev = vps_mem->dev;
	struct is_mem *mem = &vps_mem->mem;

	if (of_property_read_bool(dev->of_node, "fw_bin-cma-alloc"))
		of_reserved_mem_device_release(dev);

	if (mem && mem->priv)
		pablo_mem_deinit(mem);

	pablo_free(vps_mem);
}
KUNIT_EXPORT_SYMBOL(vps_mem_deinit);

static struct page *__cma_page_alloc(struct vps_mem *vps_mem, size_t size)
{
	struct cma *cma = vps_mem->cma;
	const struct vps_cma_ops *cma_ops = vps_mem->cma_ops;
	struct page *pg;
	int i;

	for (i = 0; i < VPS_CMA_RETRY_CNT; ++i) {
		pg = cma_ops->cma_alloc(cma, size >> PAGE_SHIFT, PAGE_SIZE, false);
		if (pg)
			return pg;

		vps_warn("failed to alloc cma. retry(%d)", i + 1);
		fsleep(VPS_CMA_SLEEP_US);
	}

	return NULL;
}

static phys_addr_t get_paddr(struct pb_set *pb_set)
{
	return page_to_phys(pb_set->pg);
}

static ulong get_kva(struct pb_set *pb_set)
{
	return (ulong)phys_to_virt(page_to_phys(pb_set->pg));
}

int vps_alloc_cma(struct vps_mem *vps_mem, struct pb_set *pb_set, size_t size)
{
	const struct vps_cma_ops *cma_ops = vps_mem->cma_ops;
	struct is_priv_buf *pb;
	struct page *pg;
	size_t cma_size;
	int ret = 0;

	cma_size = PAGE_ALIGN(size);

	pg = __cma_page_alloc(vps_mem, cma_size);
	if (!pg) {
		vps_err("failed to alloc cma finally");
		return -ENOMEM;
	}

	pb = pablo_zalloc(sizeof(*pb), GFP_KERNEL);
	if (!pb)
		goto cleanup;

	pb_set->dva = cma_ops->map_page(vps_mem->dev, pg, 0, cma_size, DMA_TO_DEVICE);
	if (dma_mapping_error(vps_mem->dev, pb_set->dva)) {
		vps_err("failed to map page\n");
		ret = -ENOMEM;
		goto cleanup;
	}

	pb_set->pg = pg;
	pb_set->pb = pb;
	pb_set->paddr = cma_ops->get_paddr(pb_set);
	pb_set->kva = cma_ops->get_kva(pb_set);
	pb_set->cma_size = cma_size;

	vps_info("kva:0x%lx, dva:0x%llx, size:%#zx\n", pb_set->kva, pb_set->dva, pb_set->cma_size);

	return 0;

cleanup:
	pablo_free(pb);

	cma_ops->cma_release(vps_mem->cma, pg, size >> PAGE_SHIFT);

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_alloc_cma);

void vps_free_cma(struct vps_mem *vps_mem, struct pb_set *pb_set, size_t size)
{
	struct device *dev = vps_mem->dev;
	struct cma *cma = vps_mem->cma;
	const struct vps_cma_ops *cma_ops = vps_mem->cma_ops;

	if (!pb_set)
		return;

	if (pb_set->dva)
		cma_ops->unmap_page(dev, pb_set->dva, pb_set->cma_size, DMA_TO_DEVICE);

	cma_ops->cma_release(cma, pb_set->pg, size >> PAGE_SHIFT);

	pablo_free(pb_set->pb);
	pb_set->pb = NULL;
}
KUNIT_EXPORT_SYMBOL(vps_free_cma);

int vps_alloc_heap(struct vps_mem *vps_mem, struct pb_set *pb_set, size_t size, bool uncached)
{
	struct is_mem *mem = &vps_mem->mem;

	if (uncached)
		pb_set->pb = CALL_PTR_MEMOP(mem, alloc, mem->priv, size, "system-uncached", 0);
	else
		pb_set->pb = CALL_PTR_MEMOP(mem, alloc, mem->priv, size, NULL, 0);

	if (IS_ERR_OR_NULL(pb_set->pb)) {
		vps_err("failed to alloc heap buffer(ret:%ld)\n", PTR_ERR(pb_set->pb));
		return PTR_ERR(pb_set->pb);
	}

	pb_set->kva = CALL_BUFOP(pb_set->pb, kvaddr, pb_set->pb);
	pb_set->dva = CALL_BUFOP(pb_set->pb, dvaddr, pb_set->pb);
	vps_dbg("kva:0x%lx, dva:0x%llx, size:%#zx uncached:%s\n", pb_set->kva, pb_set->dva, size,
		uncached ? "true" : "false");

	return 0;
}
KUNIT_EXPORT_SYMBOL(vps_alloc_heap);

int vps_dma_sync(struct pb_set *pb_set)
{
	CALL_BUFOP(pb_set->pb, sync_for_device, pb_set->pb, 0, pb_set->pb->size, DMA_TO_DEVICE);

	return 0;
}
KUNIT_EXPORT_SYMBOL(vps_dma_sync);

void vps_free_heap(struct pb_set *pb_set)
{
	if (IS_ERR_OR_NULL(pb_set->pb))
		return;

	CALL_BUFOP(pb_set->pb, free, pb_set->pb);
	pb_set->pb = NULL;
}
KUNIT_EXPORT_SYMBOL(vps_free_heap);

dma_addr_t vps_get_dva_from_sg(struct scatterlist *sg)
{
	return (dma_addr_t)sg_dma_address(sg);
};
KUNIT_EXPORT_SYMBOL(vps_get_dva_from_sg);

static const struct vps_cma_ops cma_ops = {
	.cma_alloc = cma_alloc,
	.map_page = vps_dma_map_page,
	.unmap_page = vps_dma_unmap_page,
	.cma_release = cma_release,
	.get_paddr = get_paddr,
	.get_kva = get_kva,
	.sync_single_for_device = dma_sync_single_for_device,
};

const struct vps_cma_ops *vps_get_cma_ops(void)
{
	return &cma_ops;
}
KUNIT_EXPORT_SYMBOL(vps_get_cma_ops);

static const struct vps_dma_ops dma_ops = {
	.attach = dma_buf_attach,
	.detach = dma_buf_detach,
	.get = dma_buf_get,
	.put = dma_buf_put,
	.map_attachment = pkv_dma_buf_map_attachment,
	.unmap_attachment = pkv_dma_buf_unmap_attachment,
	.begin_cpu_access = dma_buf_begin_cpu_access,
	.end_cpu_access = dma_buf_end_cpu_access,
	.vmap = pkv_dma_buf_vmap,
	.vunmap = pkv_dma_buf_vunmap,
	.get_dva = vps_get_dva_from_sg,
};

const struct vps_dma_ops *vps_get_dma_ops(void)
{
	return &dma_ops;
}
KUNIT_EXPORT_SYMBOL(vps_get_dma_ops);

int vps_dma_buf_map(struct vps_mem *vps_mem, struct vps_dma_buf *dbuf, int dmafd, bool is_need_kva,
		    struct device *dev)
{
	const struct vps_dma_ops *dma_ops = vps_mem->dma_ops;
	int err;

	if (unlikely(!dma_ops))
		return -EINVAL;

	if (dmafd < 0)
		return -EINVAL;

	dbuf->dmabuf = dma_ops->get(dmafd);
	if (IS_ERR_OR_NULL(dbuf->dmabuf)) {
		err = PTR_ERR(dbuf->dmabuf);
		vps_err("failed to get dma_buf %d (fd: %d)\n", err, dmafd);
		goto err_buf_get;
	}

	dbuf->attachment = dma_ops->attach(dbuf->dmabuf, dev);
	if (IS_ERR_OR_NULL(dbuf->attachment)) {
		err = PTR_ERR(dbuf->attachment);
		vps_err("failed to attach %d (fd: %d)\n", err, dmafd);
		goto err_buf_attach;
	}

	dbuf->sgt = dma_ops->map_attachment(dbuf->attachment, dbuf->dir);
	if (IS_ERR_OR_NULL(dbuf->sgt)) {
		err = PTR_ERR(dbuf->sgt);
		vps_err("failed to map attachment %d (fd: %d)\n", err, dmafd);
		goto err_buf_attachment;
	}

	dbuf->dva = (dma_addr_t)dma_ops->get_dva(dbuf->sgt->sgl);
	if (!dbuf->dva) {
		err = -ENOMEM;
		vps_err("failed to get sg_dma_address %d (fd: %d)\n", err, dmafd);
		goto err_sg_dma_address;
	}

	if (is_need_kva == true) {
		dbuf->kva = (ulong)dma_ops->vmap(dbuf->dmabuf);
		if (!dbuf->kva) {
			err = -ENOMEM;
			vps_err("failed to get kvaddr %d (fd: %d)\n", err, dmafd);
			goto err_kvaddr;
		}
	}

	vps_dbg("fd(%d) dva(%pad) kva(0x%pK) size(0x%zx) dir(%d)\n", dmafd, &dbuf->dva,
		(void *)dbuf->kva, dbuf->dmabuf->size, dbuf->dir);

	return 0;

err_kvaddr:
	if (dbuf->kva) {
		dma_ops->vunmap(dbuf->dmabuf, (void *)(dbuf->kva));
		dbuf->kva = 0;
	}
err_sg_dma_address:
	dma_ops->unmap_attachment(dbuf->attachment, dbuf->sgt, dbuf->dir);
err_buf_attachment:
	dma_ops->detach(dbuf->dmabuf, dbuf->attachment);
err_buf_attach:
	dma_ops->put(dbuf->dmabuf);
err_buf_get:
	dbuf->dmabuf = NULL;
	dbuf->attachment = NULL;
	dbuf->sgt = NULL;

	return err;
}
KUNIT_EXPORT_SYMBOL(vps_dma_buf_map);

void vps_dma_buf_unmap(struct vps_mem *vps_mem, struct vps_dma_buf *dbuf)
{
	const struct vps_dma_ops *dma_ops = vps_mem->dma_ops;

	if (!dbuf || !dbuf->dmabuf)
		return;

	if (unlikely(!dma_ops))
		return;

	vps_dbg("dva(%pad) kva(0x%pK) size(0x%zx) dir(%d)\n", &dbuf->dva, (void *)dbuf->kva,
		dbuf->dmabuf->size, dbuf->dir);

	if (dbuf->kva) {
		dma_ops->vunmap(dbuf->dmabuf, (void *)(dbuf->kva));
		dbuf->kva = 0;
	}

	dma_ops->unmap_attachment(dbuf->attachment, dbuf->sgt, dbuf->dir);
	dma_ops->detach(dbuf->dmabuf, dbuf->attachment);
	dma_ops->put(dbuf->dmabuf);

	dbuf->sgt = NULL;
	dbuf->attachment = NULL;
	dbuf->dmabuf = NULL;
}
KUNIT_EXPORT_SYMBOL(vps_dma_buf_unmap);

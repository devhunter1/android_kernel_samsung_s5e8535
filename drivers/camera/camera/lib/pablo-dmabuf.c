// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#define pr_fmt(fmt) "[" KBUILD_MODNAME "] pablo-dmabuf: " fmt

#include <linux/of.h>
#include <linux/device.h>
#include <linux/genalloc.h>
#include <linux/dma-heap.h>
#include <linux/dma-buf.h>
#include <linux/dma-mapping.h>
#include <linux/module.h>
#include <linux/of_platform.h>

#include "pablo-dmabuf.h"
#include "pablo-kernel-variant.h"
#include "is-common-config.h"
#include "pablo-mem.h"

#if IS_ENABLED(CONFIG_DMABUF_HEAPS_SAMSUNG_POSTALLOC)
#include <linux/samsung-dma-buf.h>
#else
#define samsung_dma_buffer_get_priv(b)		({ NULL; })
#define samsung_dma_buffer_set_priv(b, p)	do { (void)(b); (void)(p); } while (0)
#endif

#define CONFIG_PABLO_DVA_CFG_DEBUG_ADDR 0

static struct gen_pool *pablo_dva_pool;
static struct dma_heap *pablo_dma_heap, *pablo_uncached_dma_heap;
static struct device *pablo_dmabuf_dev;

static int pablo_dva_pool_init(struct device *dev)
{
	const char *propname = "samsung,iommu-reserved-map";
	const __be32 *prop;
	int n_addr_cells = of_n_addr_cells(dev->of_node);
	int n_size_cells = of_n_size_cells(dev->of_node);
	int n_all_cells = n_addr_cells + n_size_cells;
	u64 base, size;
	int i, cnt, ret;

	prop = of_get_property(dev->of_node, propname, &cnt);
	if (!prop) {
		pr_info("no pablo DVA pool reserved map\n");
		return 0;
	}

	cnt /= sizeof(u32);
	if (cnt % n_all_cells != 0) {
		pr_err("invalid number(%d) of DVA pool map\n", cnt);
		return -EINVAL;
	}

	pablo_dva_pool = gen_pool_create(PAGE_SHIFT, -1);
	if (IS_ERR(pablo_dva_pool)) {
		pr_err("failed to create pablo DVA pool\n");
		return PTR_ERR(pablo_dva_pool);
	}

	for (i = 0; i < cnt; i += n_all_cells) {
		base = of_read_number(prop + i, n_addr_cells);
		size = of_read_number(prop + i + n_addr_cells, n_size_cells);
		if (base & ~dma_get_mask(dev) || (base + size - 1) & ~dma_get_mask(dev)) {
			pr_err("unreachable DVA region [%#llx..%#llx)\n",
								base, base + size);
			continue;
		}

		ret = gen_pool_add(pablo_dva_pool, base, size, -1);
		if (ret) {
			pr_err("failed to add [%#llx..%#llx) to pablo DVA pool\n",
								base, base + size);
			goto err_add_pool;
		}

		pr_info("added [%#llx..%#llx) to pablo DVA pool\n",
								base, base + size);
	}

	if (!gen_pool_size(pablo_dva_pool)) {
		pr_err("no valid pablo DVA pool configuration\n");
		goto err_pool_size;
	}

	return 0;

err_pool_size:
err_add_pool:
	gen_pool_destroy(pablo_dva_pool);

	return -EINVAL;
}

int pablo_dmabuf_init(struct device *dev)
{
	int ret;

	ret = pablo_dva_pool_init(dev);
	if (ret)
		goto err_init_dva_pool;

	pablo_dma_heap = dma_heap_find("pablo");
	if (!pablo_dma_heap) {
		pr_err("failed to find pablo DMA heap\n");
		ret = -EINVAL;
		goto err_find_pablo_dma_heap;
	}

	pablo_uncached_dma_heap = dma_heap_find("pablo-uncached");
	if (!pablo_uncached_dma_heap) {
		pr_err("failed to find pablo-uncached DMA heap\n");
		ret = -EINVAL;
		goto err_find_pablo_uncached_dma_heap;
	}

	pablo_dmabuf_dev = dev;

	return 0;

err_find_pablo_uncached_dma_heap:
	dma_heap_put(pablo_dma_heap);
	pablo_dma_heap = NULL;

err_find_pablo_dma_heap:
	if (pablo_dva_pool)
		gen_pool_destroy(pablo_dva_pool);

err_init_dva_pool:
	pablo_dva_pool = NULL;

	return ret;
}
EXPORT_SYMBOL(pablo_dmabuf_init);

void pablo_dmabuf_exit(void)
{
	pablo_dmabuf_dev = NULL;

	if (pablo_uncached_dma_heap) {
		dma_heap_put(pablo_uncached_dma_heap);
		pablo_uncached_dma_heap = NULL;
	}

	if (pablo_dma_heap) {
		dma_heap_put(pablo_dma_heap);
		pablo_dma_heap = NULL;
	}

	if (pablo_dva_pool) {
		gen_pool_destroy(pablo_dva_pool);
		pablo_dva_pool = NULL;
	}
}
EXPORT_SYMBOL(pablo_dmabuf_exit);

static struct dma_buf *pablo_dmabuf_alloc(size_t len, unsigned int flags)
{
	struct dma_heap *pdh;

	pdh = (flags & DMA_HEAP_FLAG_UNCACHED) ? pablo_uncached_dma_heap : pablo_dma_heap;
	if (!pdh)
		return ERR_PTR(-EINVAL);

	return dma_heap_buffer_alloc(pdh, len, O_RDWR | O_CLOEXEC, 0);
}

static void pablo_dmabuf_free(struct dma_buf *dmabuf)
{
	dma_heap_buffer_free(dmabuf);
}

struct pablo_dmabuf;
/**
 * struct pablo_dmabuf_ops - operations on struct pablo_dmabuf
 * @release: called when suppose to release the &pablo_dmabuf
 */
struct pablo_dmabuf_ops {
	void (*release)(struct pablo_dmabuf *pdb);
};

/*
 * struct pablo_dmabuf - dma_buf for pablo
 * @size:	the total size of original entries
 * @orig_nents:	the number of original entries
 * @dmabuf:	the merged dmabuf
 * @count:	the number of merged buffers
 * @dmabufs:	dmabuf array representing each buffers
 */
struct pablo_dmabuf {
	const struct pablo_dmabuf_ops *ops;
	size_t size;
	unsigned int orig_nents;
	struct dma_buf *dmabuf;
	int count;
	struct dma_buf *dmabufs[];
};

static void pablo_dmabuf_merge_release(struct pablo_dmabuf *pdb)
{
	int i;

	if (pdb) {
		for (i = 0; i < pdb->count; i++)
			dma_buf_put(pdb->dmabufs[i]);

		if (!IS_ERR(pdb->dmabuf))
			pablo_dmabuf_free(pdb->dmabuf);

		pablo_free(pdb);
	}
}

static struct pablo_dmabuf_ops pablo_dmabuf_merge_ops = {
	.release = pablo_dmabuf_merge_release,
};

static bool is_pablo_dmabuf(struct dma_buf *dmabuf)
{
	struct pablo_dmabuf *pdb = samsung_dma_buffer_get_priv(dmabuf->priv);

	if (!pdb)
		return false;

	return pdb->ops == &pablo_dmabuf_merge_ops;
}

static struct pablo_dmabuf *pablo_dmabuf_merge_alloc(int fds[], int count)
{
	struct pablo_dmabuf *pdb __free(pablo_free) = pablo_zalloc(sizeof(*pdb) +
							sizeof(pdb->dmabufs[0]) * count,
							GFP_KERNEL);
	struct dma_buf_attachment *attachment;
	struct sg_table *sgt;
	int i;

	if (!pdb)
		return ERR_PTR(-ENOMEM);

	pdb->size = 0;
	pdb->orig_nents = 0;
	pdb->count = count;

	for (i = 0; i < count; i++) {
		pdb->dmabufs[i] = dma_buf_get(fds[i]);
		if (IS_ERR(pdb->dmabufs[i])) {
			pr_err("failed to get dmabuf of fd %d @ %u/%u\n",
							fds[i], i, count);
			goto err_get;
		}

		attachment = dma_buf_attach(pdb->dmabufs[i], pablo_dmabuf_dev);
		if (IS_ERR(attachment)) {
			pr_err("failed to attach dmabuf of fd %d @ %u/%u\n",
							fds[i], i, count);
			goto err_attach;
		}

		sgt = pkv_dma_buf_map_attachment(attachment, DMA_BIDIRECTIONAL);
		if (IS_ERR(sgt)) {
			pr_err("failed to map dmabuf of fd %d @ %u/%u\n",
							fds[i], i, count);
			goto err_map;
		}

		pdb->size += pdb->dmabufs[i]->size;
		pdb->orig_nents += sgt->orig_nents;

		pkv_dma_buf_unmap_attachment(attachment, sgt, DMA_BIDIRECTIONAL);
		dma_buf_detach(pdb->dmabufs[i], attachment);
	}

	return_ptr(pdb);

err_map:
	dma_buf_detach(pdb->dmabufs[i], attachment);
err_attach:
err_get:
	while (i-- > 0)
		dma_buf_put(pdb->dmabufs[i]);

	return ERR_PTR(-EINVAL);
}

static int pablo_dmabuf_merge_init(struct pablo_dmabuf *pdb, unsigned int flags)
{
	struct dma_buf_attachment *attachment;
	struct sg_table *sgt, *pdb_sgt;
	struct scatterlist *sg, *pdb_sg;
	int i, j;

	pdb->dmabuf = pablo_dmabuf_alloc(pdb->orig_nents * PAGE_SIZE, flags);
	if (IS_ERR(pdb->dmabuf)) {
		pr_err("failed to alloc dmabuf from pablo heap: %ld\n",
						PTR_ERR(pdb->dmabuf));
		return -ENOMEM;
	}
	pdb->dmabuf->size = pdb->size;

	pdb_sgt = samsung_dma_buffer_get_priv(pdb->dmabuf->priv);
	if (!pdb_sgt)
		return -EINVAL;

	pdb_sg = pdb_sgt->sgl;

	for (i = 0; i < pdb->count; i++) {
		attachment = dma_buf_attach(pdb->dmabufs[i], pablo_dmabuf_dev);
		if (IS_ERR(attachment)) {
			pr_err("failed to attach dmabuf @ %u/%u\n", i, pdb->count);
			goto err_attach;
		}

		sgt = pkv_dma_buf_map_attachment(attachment, DMA_BIDIRECTIONAL);
		if (IS_ERR(sgt)) {
			pr_err("failed to map dmabuf @ %u/%u\n", i, pdb->count);
			goto err_map;
		}

		if (IS_ENABLED(CONFIG_PABLO_DVA_CFG_DEBUG_ADDR)) {
			for_each_sgtable_dma_sg(sgt, sg, j)
				pr_info("origin - DMA addr %pad len 0x%x\n",
						&sg_dma_address(sg), sg_dma_len(sg));
		}

		for_each_sgtable_sg(sgt, sg, j) {
			if (IS_ENABLED(CONFIG_PABLO_DVA_CFG_DEBUG_ADDR)) {
				pr_info("origin - phy addr 0x%llx len 0x%x ofs 0x%x\n",
						sg_phys(sg), sg->length, sg->offset);
			}

			sg_set_page(pdb_sg, sg_page(sg), sg->length, sg->offset);
			pdb_sg = sg_next(pdb_sg);
		}

		pkv_dma_buf_unmap_attachment(attachment, sgt, DMA_BIDIRECTIONAL);
		dma_buf_detach(pdb->dmabufs[i], attachment);
	}

	samsung_dma_buffer_set_priv(pdb->dmabuf->priv, pdb);

	if (IS_ENABLED(CONFIG_PABLO_DVA_CFG_DEBUG_ADDR)) {
		attachment = dma_buf_attach(pdb->dmabuf, pablo_dmabuf_dev);
		if (IS_ERR(attachment)) {
			pr_err("failed to attach merged dmabuf\n");
			return -EINVAL;
		}

		sgt = pkv_dma_buf_map_attachment(attachment, DMA_BIDIRECTIONAL);
		if (IS_ERR(sgt)) {
			pr_err("failed to map merged dmabuf\n");
			return -EINVAL;
		}

		for_each_sgtable_dma_sg(sgt, sg, i)
			pr_info("merged - DMA addr %pad len 0x%x\n",
					&sg_dma_address(sg), sg_dma_len(sg));
		for_each_sgtable_sg(sgt, sg, i)
			pr_info("merged - phy addr: 0x%llx, len: 0x%x, ofs: 0x%x\n",
					sg_phys(sg), sg->length, sg->offset);

		pkv_dma_buf_unmap_attachment(attachment, sgt, DMA_BIDIRECTIONAL);
		dma_buf_detach(pdb->dmabuf, attachment);
	}

	return 0;

err_map:
	dma_buf_detach(pdb->dmabufs[i], attachment);
err_attach:
	pablo_dmabuf_free(pdb->dmabuf);
	pdb->dmabuf = ERR_PTR(-EINVAL);

	return -EINVAL;
}

static struct pablo_dmabuf *pablo_dmabuf_merge_create(int fds[], int count, unsigned int flags)
{
	struct pablo_dmabuf *pdb;
	int ret;

	pdb = pablo_dmabuf_merge_alloc(fds, count);
	if (IS_ERR(pdb)) {
		pr_err("failed to create merged dmabuf: %ld\n", PTR_ERR(pdb));
		return pdb;
	}

	ret = pablo_dmabuf_merge_init(pdb, flags);
	if (ret) {
		pr_err("failed to init merged dmabuf: %d\n", ret);
		pablo_dmabuf_merge_release(pdb);
		return ERR_PTR(ret);
	}

	return pdb;
}

struct dma_buf *pablo_dmabuf_merge(int fds[], int count, unsigned int flags)
{
	struct pablo_dmabuf *pdb;

	if (!pablo_dmabuf_dev) {
		pr_info("no pablo DMABUF device\n");
		return ERR_PTR(-EINVAL);
	}

	if (!count) {
		pr_err("invalid (%d) dmabuf merge request\n", count);
		return ERR_PTR(-EINVAL);
	}

	pdb = pablo_dmabuf_merge_create(fds, count, flags);
	if (IS_ERR(pdb))
		return ERR_PTR(-EINVAL);

	return pdb->dmabuf;
}

void pablo_dmabuf_release_dmabuf(struct dma_buf *dmabuf)
{
	struct pablo_dmabuf *pdb = samsung_dma_buffer_get_priv(dmabuf->priv);

	pablo_dmabuf_merge_release(pdb);
}

void pablo_dmabuf_release_fd(int fd)
{
	struct dma_buf *dmabuf;
	struct pablo_dmabuf *pdb;

	dmabuf = dma_buf_get(fd);
	if (IS_ERR(dmabuf)) {
		pr_err("failed to get dmabuf %d\n", fd);
		return;
	}

	if (is_pablo_dmabuf(dmabuf)) {
		pdb = samsung_dma_buffer_get_priv(dmabuf->priv);
		if (pdb)
			pdb->ops->release(pdb);
	}

	dma_buf_put(dmabuf);
}

MODULE_DESCRIPTION("Samsung EXYNOS SoC Pablo DMA-BUF module");
MODULE_ALIAS("platform:pablo-dmabuf");
PKV_MODULE_IMPORT_NS(DMA_BUF);
MODULE_LICENSE("GPL");

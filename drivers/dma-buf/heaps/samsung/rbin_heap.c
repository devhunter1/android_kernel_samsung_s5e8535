// SPDX-License-Identifier: GPL-2.0
/*
 * DMABUF Rbin heap exporter for Samsung
 *
 * Copyright (c) 2021 Samsung Electronics Co., Ltd.
 */

#include <linux/dma-buf.h>
#include <linux/dma-mapping.h>
#include <linux/dma-heap.h>
#include <linux/err.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_reserved_mem.h>
#include <linux/scatterlist.h>

#include "rbinregion.h"
#include "heap_private.h"

static int rbin_heap_allocate(struct samsung_dma_buffer *buffer)
{
	struct scatterlist *sg;
	struct list_head pages;
	struct page *page, *tmp_page;
	unsigned long size_remain;
	unsigned long last_size;
	int i = 0;
	int ret = -ENOMEM;

	size_remain = last_size = PAGE_ALIGN(buffer->len);
	if (size_remain >> PAGE_SHIFT > get_rbin_available())
		return ret;

	INIT_LIST_HEAD(&pages);
	while (size_remain > 0) {
		/*
		 * Avoid trying to allocate memory if the process
		 * has been killed by SIGKILL
		 */
		if (fatal_signal_pending(current)) {
			perrfn("Fatal signal pending pid #%d", current->pid);
			ret = -EINTR;
			goto free_buffer;
		}

		page = alloc_rbin_page_from_pool(size_remain);
		if (!page) {
			page = alloc_rbin_page(size_remain, &last_size);
			if (IS_ERR(page))
				goto free_buffer;
		}
		list_add_tail(&page->lru, &pages);
		size_remain -= page_private(page);
		i++;
	}

	if (sg_alloc_table(&buffer->sg_table, i, GFP_KERNEL)) {
		perrfn("failed to allocate sgtable (nents : %d)", i);
		goto free_buffer;
	}

	sg = buffer->sg_table.sgl;
	list_for_each_entry_safe(page, tmp_page, &pages, lru) {
		sg_set_page(sg, page, page_private(page), 0);
		sg = sg_next(sg);
		list_del(&page->lru);
	}

	heap_cache_flush(buffer);
	add_rbin_stat(buffer->len >> PAGE_SHIFT, ALLOCED_PAGES);

	return 0;

free_buffer:
	list_for_each_entry_safe(page, tmp_page, &pages, lru)
		free_rbin_page(page);

	return ret;
}


static void rbin_heap_release(struct samsung_dma_buffer *buffer, enum freed_reason reason)
{
	struct sg_table *table;
	struct scatterlist *sg;
	int i;

	table = &buffer->sg_table;
	for_each_sg(table->sgl, sg, table->nents, i)
		free_rbin_page(sg_page(sg));
	sub_rbin_stat(buffer->len >> PAGE_SHIFT, ALLOCED_PAGES);
	sg_free_table(&buffer->sg_table);
}

static const struct samsung_heap_ops rbin_heap_ops = {
	.allocate = rbin_heap_allocate,
	.release = rbin_heap_release,
};

static struct samsung_dma_heap rbin_dma_heap = {
	.name = "camera",
	.flags = DMA_HEAP_FLAG_DEFERRED_FREE,
	.ops = &rbin_heap_ops,
	.alignment = PAGE_SIZE,
};

static struct samsung_dma_heap rbin_uncached_dma_heap = {
	.name = "camera-uncached",
	.flags = DMA_HEAP_FLAG_UNCACHED | DMA_HEAP_FLAG_DEFERRED_FREE,
	.ops = &rbin_heap_ops,
	.alignment = PAGE_SIZE,
};

static int rbin_heap_probe(struct platform_device *pdev)
{
	struct reserved_mem *rmem;
	struct device_node *rmem_np;

	rmem_np = of_parse_phandle(pdev->dev.of_node, "memory-region", 0);
	if (!rmem_np) {
		perrdev(&pdev->dev, "memory-region handle not found");
		return -ENODEV;
	}
	rmem = of_reserved_mem_lookup(rmem_np);
	if (!rmem) {
		perrdev(&pdev->dev, "memory-region handle not found");
		return -ENODEV;
	}
	if (!rmem->size) {
		perrdev(&pdev->dev, "memory-region has no size");
		return -EINVAL;
	}
	if (is_dma_heap_exception_page(phys_to_page(rmem->base)) ||
	    is_dma_heap_exception_page(phys_to_page(rmem->base + rmem->size - PAGE_SIZE))) {
		perrdev(&pdev->dev, "memory-region has invalid base address");
		return -EINVAL;
	}
	if (init_rbinregion(rmem->base, rmem->size)) {
		perrdev(&pdev->dev, "failed to init rbinregion");
		return -ENOMEM;
	}
	if (samsung_heap_add(&rbin_dma_heap))
		return -EINVAL;
	if (samsung_heap_add(&rbin_uncached_dma_heap))
		return -EINVAL;
	pr_info("%s created %s\n", __func__, rmem->name);
	return 0;
}

static const struct of_device_id rbin_heap_of_match[] = {
	{ .compatible = "samsung,dma-heap-rbin", },
	{ },
};
MODULE_DEVICE_TABLE(of, rbin_heap_of_match);

static struct platform_driver rbin_heap_driver = {
	.driver		= {
		.name	= "samsung,dma-heap-rbin",
		.of_match_table = rbin_heap_of_match,
	},
	.probe		= rbin_heap_probe,
};

int __init rbin_dma_heap_init(void)
{
	return platform_driver_register(&rbin_heap_driver);
}

void rbin_dma_heap_exit(void)
{
	platform_driver_unregister(&rbin_heap_driver);
}

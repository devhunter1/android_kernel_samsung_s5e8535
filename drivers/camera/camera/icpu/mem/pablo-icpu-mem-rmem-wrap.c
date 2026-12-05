// SPDX-License-Identifier: GPL
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/platform_device.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/iommu.h>
#include <linux/dma-mapping.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/of_address.h>
#include <linux/of_reserved_mem.h>
#include <linux/vmalloc.h>

#include "pablo-kernel-variant.h"
#include "pablo-icpu.h"
#include "pablo-icpu-mem-wrapper.h"
#include "pablo-debug.h"
#include "pablo-mem.h"

static struct icpu_logger _log = {
	.level = LOGLEVEL_INFO,
	.prefix = "[ICPU-RMEM_WRAP]",
};

struct icpu_logger *get_icpu_rmem_log(void);
struct icpu_logger *get_icpu_rmem_log(void)
{
	return &_log;
}

struct icpu_rmem_buf {
	size_t size;

	dma_addr_t                      daddr;
	dma_addr_t                      iova;
	phys_addr_t                     paddr;
	void                            *vaddr;

	size_t                          map_size;

	void *priv;
};

static struct reserved_mem *pablo_icpu_rmem;

static int __iommu_map_rmem(struct device *dev, struct icpu_rmem_buf *fw_buf)
{
	struct device_node *node = dev->of_node;
	dma_addr_t reserved_base;
	const __be32 *prop;
	int ret;

	prop = of_get_property(node, "samsung,iommu-reserved-map", NULL);
	if (!prop) {
		ICPU_ERR("No reserved F/W dma area");
		return -ENOENT;
	}

	reserved_base = of_read_number(prop, of_n_addr_cells(node));

	if (!reserved_base) {
		ICPU_ERR("There is no firmware reserved_base");
		return -ENOMEM;
	}

	ret = pkv_iommu_map(dev, reserved_base, fw_buf->paddr, fw_buf->size);
	if (ret < 0) {
		ICPU_ERR("iommu_map(%pad) fail: %d\n", &reserved_base, ret);
		goto out;
	}

	fw_buf->daddr = reserved_base;
	fw_buf->map_size = fw_buf->size;

out:
	return ret;
}

static void *__rmem_vmap(const struct reserved_mem *rmem)
{
	phys_addr_t phys = rmem->base;
	size_t size = rmem->size;
	unsigned int num_pages = (unsigned int)DIV_ROUND_UP(size, PAGE_SIZE);
	pgprot_t prot = pgprot_writecombine(PAGE_KERNEL);
	struct page **pages, **page;
	void *vaddr = NULL;

	pages = pablo_calloc(num_pages, sizeof(pages[0]), GFP_KERNEL);
	if (!pages)
		goto out;

	for (page = pages; (page - pages < num_pages); page++) {
		*page = phys_to_page(phys);
		phys += PAGE_SIZE;
	}

	vaddr = vmap(pages, num_pages, VM_MAP, prot);
	pablo_free(pages);
out:
	return vaddr;
}

static int _icpu_mem_rmem_alloc(struct device *dev, struct icpu_buf *special_buf)
{
	int ret;
	struct icpu_rmem_buf *buf;

	if (!special_buf || !dev) {
		ICPU_ERR("invalid parameters");
		return -EINVAL;
	}

	if (!pablo_icpu_rmem) {
		ICPU_ERR("Failed to allocate pablo_icpu_rmem");
		return -ENOMEM;
	}

	buf = pablo_zalloc(sizeof(struct icpu_rmem_buf), GFP_KERNEL);
	if (!buf) {
		ICPU_ERR("Failed to allocate icpu_rmem_buf");
		return -ENOMEM;
	}


	buf->size = special_buf->size;
	buf->paddr = pablo_icpu_rmem->base;
	buf->vaddr = __rmem_vmap(pablo_icpu_rmem);

	ret = __iommu_map_rmem(dev, buf);
	if (ret) {
		ICPU_ERR("iommu map rmem fail");
		goto iommu_map_rmem_fail;
	}

	buf->priv = dev;
	special_buf->data = buf;
	special_buf->paddr = buf->paddr;
	special_buf->daddr = buf->daddr;
	special_buf->vaddr = buf->vaddr;

	return 0;

iommu_map_rmem_fail:
	pablo_free(buf);

	return -ENOMEM;
}

static void _icpu_mem_rmem_free(struct icpu_buf *buf)
{
	struct icpu_rmem_buf *rbuf;

	if (!buf || !buf->data)
		return;

	rbuf = buf->data;

	pkv_iommu_unmap(rbuf->priv, rbuf->daddr, rbuf->map_size);
	vunmap(rbuf->vaddr);

	pablo_free(rbuf);
}

static void _icpu_mem_rmem_sync_for_device(struct icpu_buf *buf)
{
}

struct icpu_buf_ops icpu_buf_ops_rmem = {
	.alloc = _icpu_mem_rmem_alloc,
	.free = _icpu_mem_rmem_free,
	.sync_for_device = _icpu_mem_rmem_sync_for_device,
};

int pablo_icpu_rmem_init(void *pdev)
{
	struct of_phandle_iterator i;
	struct device_node *np;
	struct reserved_mem *rmem;

	np = ((struct platform_device *)pdev)->dev.of_node;

	if (of_phandle_iterator_init(&i, np, "memory-region", NULL, 0)) {
		probe_warn("no memory-region for reserved memory");
		return 0;
	}

	while (!of_phandle_iterator_next(&i)) {
		if (!i.node) {
			probe_warn("invalid memory-region phandle");
			continue;
		}

		rmem = of_reserved_mem_lookup(i.node);
		if (!rmem) {
			probe_err("failed to get [%s] reserved memory", i.node->name);
			return -EINVAL;
		}

		pablo_icpu_rmem = rmem;
	}

	return 0;
}

void pablo_icpu_rmem_deinit(void)
{
}

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
void *pablo_kunit_get_rmem(void);
void *pablo_kunit_get_rmem(void)
{
	return (void *)pablo_icpu_rmem;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_rmem);
#endif

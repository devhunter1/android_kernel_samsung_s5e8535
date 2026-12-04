// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2022 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Samsung DMA register setting mode
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <drm/drm_atomic.h>
#include <drm/drm_fourcc.h>

#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/clk.h>
#include <linux/platform_device.h>
#include <linux/component.h>
#include <linux/irq.h>
#include <linux/dma-buf.h>
#include <soc/samsung/exynos-smc.h>
#include <linux/dma-heap.h>
#include <linux/iommu.h>
#include <linux/pm_runtime.h>
#include <linux/iosys-map.h>

#include <exynos_drm_sfr_dma.h>
#include <exynos_drm_hwapg.h>
#include <soc/samsung/exynos/debug-snapshot.h>
#include <dpu_trace.h>


#define SFRDMA_CLEAR_ALL_MASK GENMASK(SFRDMA_MODE_SFR - 1, 0)


struct dpuf_dma {
	void *vaddr;
	dma_addr_t dma_addr;
};

static int drm_dma_alloc_map_buf(struct device *dev, struct dpuf_dma *dma, size_t size)
{
	struct platform_device *pdev;
	struct dma_buf *buf;
	struct dma_heap *dma_heap;
	struct iosys_map map = IOSYS_MAP_INIT_VADDR(NULL);
	struct dma_buf_attachment *attachment;
	struct sg_table *sg_table;
	dma_addr_t dma_addr;
	int ret;

	pr_debug("%s +\n", __func__);

	size = ALIGN(size, DMA_DATA_SIZE);

	dma_heap = dma_heap_find("system-uncached");
	if (IS_ERR_OR_NULL(dma_heap)) {
		pr_err("dma_heap_find() failed [%p]\n", dma_heap);
		return -ENODEV;
	}

	buf = dma_heap_buffer_alloc(dma_heap, (size_t)size, 0, 0);
	dma_heap_put(dma_heap);
	if (IS_ERR_OR_NULL(buf)) {
		pr_err("dma_buf allocation is failed [%p]\n", buf);
		return PTR_ERR(buf);
	}

	ret = dma_buf_vmap_unlocked(buf, &map);
	if (ret) {
		pr_err("failed to vmap buffer [%x]\n", ret);
		return -EINVAL;
	}

	attachment = dma_buf_attach(buf, dev);
	if (IS_ERR_OR_NULL(attachment)) {
		pr_err("failed to attach dma_buf [%p]\n", attachment);
		return -EINVAL;
	}

	sg_table = dma_buf_map_attachment_unlocked(attachment, DMA_TO_DEVICE);
	if (IS_ERR_OR_NULL(sg_table)) {
		pr_err("failed to map attachment [%p]\n", sg_table);
		return -EINVAL;
	}

	dma_addr = sg_dma_address(sg_table->sgl);
	if (IS_ERR_VALUE(dma_addr)) {
		pr_err("failed to map iovmm [%llu]\n", dma_addr);
		return -EINVAL;
	}

	pdev = to_platform_device(dev);
	dma->vaddr = map.vaddr;
	dma->dma_addr = dma_addr;

	return 0;
}

int exynos_sfrdma_initialize(struct device *dev, u32 id, void __iomem *reg, bool en)
{
	BUILD_BUG_ON(SFRDMA_SUBIP_DPUF_MAX > SFRDMA_SUBIP_DPUB_OFFSET);
	return sfrdma_reg_init(id, reg, en);
}

void *exynos_sfrdma_get_vaddr(u32 id, enum sfrdma_mode mode)
{
	return sfrdma_reg_get_vaddr(id, mode);
}

dma_addr_t exynos_sfrdma_get_paddr(u32 id, enum sfrdma_mode mode)
{
	return sfrdma_reg_get_paddr(id, mode);
}

int exynos_sfrdma_register(struct device *dev, u32 id, enum sfrdma_mode mode, u32 size)
{
	struct dpuf_dma dma;
	struct dpuf_dma *pdma;
	bool en = true;

	if (mode == SFRDMA_MODE_SFR) {
		size = sizeof(u64) * SFRDMA_MAX_DATASPACE_CNT;
	}

	if (size == 0) {
		pr_err("%s: invalid size(%d)\n", __func__, mode);
		return -EINVAL;
	}

	pdma = &dma;

	if (drm_dma_alloc_map_buf(dev, pdma, size) < 0) {
		pr_warn("%s: failed to alloc dma_buf\n", __func__);
		en = false;
	}
	sfrdma_reg_register(id, pdma->vaddr, pdma->dma_addr, mode, size, en);

	pr_info("sfrdma [mode:%d:%d] vaddr:%p paddr:0x%llx\n",
			mode, id, pdma->vaddr, pdma->dma_addr);

	return 0;
}

void exynos_sfrdma_request_update(u32 id, enum sfrdma_mode mode)
{
	return sfrdma_reg_enable_flag(id, SFRDMA_MODE_CGC);
}

int exynos_sfrdma_update(u32 decon_id)
{
	int ret;

	DPU_SLICE(__func__);

	ret = sfrdma_reg_update(decon_id);
	if (ret < 0)
		dbg_snapshot_expire_watchdog_with_msg("DPU: SFRDMA: TIMEOUT");

	return ret;
}

void exynos_sfrdma_config(bool changed, bool active)
{
	if (!changed)
		return;

	sfrdma_reg_set_external_connect(active);
}

void exynos_sfrdma_mode_switch(bool en)
{
	sfrdma_reg_set_switch(en, SFRDMA_MODE_SFR);
}

void exynos_sfrdma_clear_data(void)
{
	int id;

	for (id = 0; id < MAX_DPUF_CNT; ++id)
		sfrdma_reg_clear(id, SFRDMA_CLEAR_ALL_MASK);
}

void sfrdma_dump(struct exynos_drm_crtc *exynos_crtc)
{
	sfrdma_reg_dump();
}

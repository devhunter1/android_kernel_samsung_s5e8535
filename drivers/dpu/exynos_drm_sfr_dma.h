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

#ifndef _EXYNOS_DRM_SFR_DMA_H_
#define _EXYNOS_DRM_SFR_DMA_H_

#include <exynos_drm_drv.h>
#include <samsung_drm.h>

#include <sfrdma_cal.h>
#include <dpp_cal.h>
#include <dpuf_cal.h>

#define DMA_DATA_SIZE		(128)

#define ALIGN(x, a)                     __ALIGN_KERNEL((x), (a))
#define ALIGN_DOWN(x, a)                __ALIGN_KERNEL((x) - ((a) - 1), (a))

int exynos_sfrdma_initialize(struct device *dev, u32 id, void __iomem *reg, bool en);
void *exynos_sfrdma_get_vaddr(u32 id, enum sfrdma_mode mode);
dma_addr_t exynos_sfrdma_get_paddr(u32 id, enum sfrdma_mode mode);
int exynos_sfrdma_register(struct device *dev, u32 id, enum sfrdma_mode mode, u32 size);
void exynos_sfrdma_request_update(u32 id, enum sfrdma_mode mode);
int exynos_sfrdma_update(u32 decon_id);
void exynos_sfrdma_config(bool changed, bool active);
void exynos_sfrdma_mode_switch(bool en);
void exynos_sfrdma_clear_data(void);
#endif

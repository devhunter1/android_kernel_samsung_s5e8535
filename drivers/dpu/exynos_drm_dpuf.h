/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * DPUF Block Control
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __EXYNOS_DRM_DPUF_H__
#define __EXYNOS_DRM_DPUF_H__

#include <linux/spinlock.h>
#include <samsung_drm.h>
#include <dpuf_cal.h>

struct dpuf_block_votf {
	bool enabled; /* whether the votf be enabled */
	spinlock_t slock; /* slock for ref-count */
	u32 enable_count; /* ring clock ref-count */
	u32 base_addr; /* physical address of vOTF block in DPUF */
};

struct dpuf_block_regs {
	void __iomem *sysreg;
	void __iomem *sramc;
	void __iomem *pmu;
	void __iomem *ecu;
};

struct dpuf_block {
	struct device *dev;
	u32 id;
	struct dpuf_block_regs regs;
	struct dpp_dpuf_resource resource;
	struct dpuf_block_votf *votf;
	struct exynos_hwapg_context *hwapg_ctx;
};

extern struct dpuf_block *dpuf_blkdata[MAX_DPUF_CNT];
static inline struct dpuf_block *get_dpuf_blkdata(u32 fid)
{
	if (fid < MAX_DPUF_CNT)
		return dpuf_blkdata[fid];

	return NULL;
}

int dpuf_check_resource(u32 fid, const struct dpp_params_info *p, unsigned long attr); /* was __dpp_check */
void exynos_dpuf_reset_resource_cnt(void);
void exynos_dpuf_set_ring_clk(struct dpuf_block *dpuf, bool en);
struct dpuf_block *exynos_drm_parse_dpuf(struct device *dev, struct device_node *np);

#endif /* __EXYNOS_DRM_DPUF_H__ */

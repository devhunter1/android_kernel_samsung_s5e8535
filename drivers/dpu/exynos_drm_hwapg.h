// SPDX-License-Identifier: GPL-2.0-only
/* exynos_drm_hwapg.h
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */

#ifndef __EXYNOS_DRM_HWAPG__
#define __EXYNOS_DRM_HWAPG__

#include "exynos_drm_dsim.h"
#include <linux/types.h>
#include <linux/spinlock.h>

enum dpu_hwapg_dst {
	DPU_HWAPG_DST_DPUF0 = 0,
	DPU_HWAPG_DST_DPUF1,
	DPU_HWAPG_DST_MAX
};
#define dpuf_to_hwapg_dst(id) ((enum dpu_hwapg_dst)id + DPU_HWAPG_DST_DPUF0)
#define hwapg_dst_to_dpuf_id(dst) (int)((enum dpu_hwapg_dst)dst - DPU_HWAPG_DST_DPUF0)

enum dpu_hwapg_src {
	DPU_HWAPG_SRC_DECON0 = 0,
	DPU_HWAPG_SRC_DECON1,
	DPU_HWAPG_SRC_DECON2,
	DPU_HWAPG_SRC_DECON3,
	DPU_HWAPG_SRC_WB0,
	DPU_HWAPG_SRC_WB1,
	DPU_HWAPG_SRC_DSIMFC0,
	DPU_HWAPG_SRC_DSIMFC1,
	DPU_HWAPG_SRC_VMC,
	DPU_HWAPG_SRC_DQE0,
	DPU_HWAPG_SRC_DQE1,
	DPU_HWAPG_SRC_MDNIE0,
	DPU_HWAPG_SRC_MDNIE1,
	DPU_HWAPG_SRC_OUTDOOR0,
	DPU_HWAPG_SRC_OUTDOOR1,
	DPU_HWAPG_SRC_TUI,
	DPU_HWAPG_SRC_SFRDMA0,
	DPU_HWAPG_SRC_SFRDMA1,
	DPU_HWAPG_SRC_MAX
};
#define decon_to_hwapg_src(id) ((enum dpu_hwapg_src)id + DPU_HWAPG_SRC_DECON0)
#define dsimfc_to_hwapg_src(id) ((enum dpu_hwapg_src)id + DPU_HWAPG_SRC_DSIMFC0)
#define wb_to_hwapg_src(id)  ((enum dpu_hwapg_src)id + DPU_HWAPG_SRC_WB0)
#define dqe_to_hwapg_src(id)  ((enum dpu_hwapg_src)id + DPU_HWAPG_SRC_DQE0)
#define mdnie_to_hwapg_src(id)  ((enum dpu_hwapg_src)id + DPU_HWAPG_SRC_MDNIE0)
#define outdoor_to_hwapg_src(id)  ((enum dpu_hwapg_src)id + DPU_HWAPG_SRC_OUTDOOR0)
#define sfrdma_to_hwapg_src(id)  ((enum dpu_hwapg_src)id + DPU_HWAPG_SRC_SFRDMA0)
#define hwapg_src_to_decon_id(id) (int)((enum dpu_hwapg_src)src - DPU_HWAPG_SRC_DECON0)

struct exynos_hwapg_ctrl {
	uint32_t src_mask;
	struct mutex lock;
};

struct exynos_hwapg_context {
	bool enable;
	enum dpu_hwapg_dst dst;
	struct exynos_hwapg_ctrl ctrl;
};
struct exynos_hwapg_ops {
	void (*block)(struct exynos_hwapg_context *ctx, enum dpu_hwapg_src src);
	void (*unblock)(struct exynos_hwapg_context *ctx,
			enum dpu_hwapg_src src);
};

struct exynos_hwapg_context *exynos_drm_hwapg_register(struct device *dev,
						       enum dpu_hwapg_dst dst);
void exynos_hwapg_block(enum dpu_hwapg_dst dst, enum dpu_hwapg_src src);
void exynos_hwapg_unblock(enum dpu_hwapg_dst dst, enum dpu_hwapg_src src);
void exynos_hwapg_block_all(enum dpu_hwapg_src src);
void exynos_hwapg_reinit(enum dpu_hwapg_src src);
void exynos_hwapg_unblock_all(enum dpu_hwapg_src src);
int exynos_hwapg_profile_start(void);
int exynos_hwapg_profile_finish(void);
void exynos_check_hwapg_blocked(bool reset);
char *exynos_hwapg_get_mask_state(void);
void exynos_hwapg_dump_status(void);
#endif /* __EXYNOS_DRM_HWAPG__ */

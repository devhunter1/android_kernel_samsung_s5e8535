/* SPDX-License-Identifier: GPL-2.0-only
 * exynos_drm_dpp.h
 *
 * Copyright (c) 2018 Samsung Electronics Co., Ltd.
 * Authors:
 *	Seong-gyu Park <seongyu.park@samsung.com>
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */

#ifndef _EXYNOS_DRM_DPP_H_
#define _EXYNOS_DRM_DPP_H_

#include <exynos_drm_drv.h>
#include <exynos_drm_dpuf.h>
#include <samsung_drm.h>
#include <dpp_cal.h>
#include <dpuf_cal.h>

#define plane_to_dpp(p) ((p)->ctx)

enum dpp_state {
	DPP_STATE_OFF = 0,
	DPP_STATE_ON,
};

struct rcd_block_mode {
        int x;
        int y;
        u32 w;
        u32 h;
};

struct exynos_hdr;
struct dpp_device {
	struct device *dev;

	u32 id;
	u32 port;
	struct ip_version dpp_ver;
	struct ip_version dma_ver;
	unsigned long attr;
	enum dpp_state state;

	int dma_irq;
	int dpp_irq;

	uint32_t *pixel_formats;
	unsigned int num_pixel_formats;

	struct dpp_regs	regs;
	struct dpp_params_info win_config;

	spinlock_t slock;
	spinlock_t dma_slock;

	bool protection;

	const struct dpp_restrict restriction;
	struct dpuf_block *dpuf;

	struct exynos_drm_plane *plane;
	struct exynos_hdr *hdr;

	bool sfr_dma_en;
	bool rcd_block_mode_en;
	struct rcd_block_mode rcd_blk;
};

extern struct dpp_device *dpp_drvdata[MAX_DPP_CNT];

static inline struct dpp_device *get_dpp_drvdata(u32 id)
{
	if (id < MAX_DPP_CNT)
		return dpp_drvdata[id];

	return NULL;
}

int dpp_restore(struct dpp_device *dpp);
void dpp_dump(struct dpp_device *dpps[], int dpp_cnt);
void rcd_dump(struct dpp_device *dpp);
int exynos_parse_formats(struct device *dev, uint32_t **pixel_formats);

int dpp_restore(struct dpp_device *dpp);
#endif

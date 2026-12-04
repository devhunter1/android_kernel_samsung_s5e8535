/*
 * drivers/media/platform/exynos/mfc/base/mfc_llc.c
 *
 * Copyright (c) 2019 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/module.h>
#include <soc/samsung/exynos-sci.h>

#include "mfc_llc.h"

static void __mfc_llc_share_alloc(struct mfc_core *core, enum exynos_sci_llc_region_index region,
		int enable, int way, int shared_idx)
{
	struct llc_shared_info llc_shared_info;
	int i;

	if (!core->dev->llc_shared_ready) {
		mfc_core_debug(3, "[LLC] %s shared LLC %s by other core\n",
				region == LLC_REGION_MFC0_INT ? "Internal" : "DPB",
				enable ? "will be enabled" : "already disabled");
		return;
	}

	llc_shared_info.num_policy = MFC_NUM_CORE;
	llc_shared_info.total_way = way;
	for (i = 0 ; i < llc_shared_info.num_policy; i++) {
		llc_shared_info.policy_info[i].region_index = region + i;
		llc_shared_info.policy_info[i].target_way = 0;
		llc_shared_info.policy_info[i].num_way = way;
		mfc_core_debug(2, "[LLC] %s(%d) %dway shared %s (shared idx: %d)\n",
				region == LLC_REGION_MFC0_INT ? "Internal" : "DPB",
				region + i, way, enable ? "alloc" : "free", shared_idx);
	}

	llc_shared_alloc(shared_idx, &llc_shared_info, enable);
}

static void __mfc_llc_alloc(struct mfc_core *core, enum exynos_sci_llc_region_index region,
		int enable, int way)
{
	unsigned int region_index = region + core->id;

	/* region_index, enable */
	llc_qpd_on(region_index, enable);
	/* region_index, enable, cache way */
	llc_region_alloc(region_index, enable, way);

	mfc_core_debug(2, "[LLC] %s %s %dway\n", enable ? "alloc" : "free",
			region == LLC_REGION_MFC0_INT ? "Internal" : "DPB", way);
	MFC_TRACE_CORE("[LLC] %s %s %dway\n", enable ? "alloc" : "free",
			region == LLC_REGION_MFC0_INT ? "Internal" : "DPB", way);
}

void __mfc_llc_init(struct mfc_core *core)
{
	struct mfc_llc_shared_info *shared_info;
	int i, llcaid_idx, sfr_idx;

	if (core->llc_shared && core->dev->llc_shared_ready) {
		for (i = 0; i < MFC_NUM_LLC_REGION; i++) {
			shared_info = &core->dev->mfc_llc_shared_info[i];
			shared_info->shared_idx = get_llc_shared_index(shared_info->shared_name);
			mfc_core_debug(2, "[LLC] get shared index %d for %s\n",
					shared_info->shared_idx, shared_info->shared_name);
		}
	}

	for (llcaid_idx = 0; llcaid_idx < core->llcaid_cnt; llcaid_idx++) {
		for (sfr_idx = 0; sfr_idx < core->llcaid_info[llcaid_idx].num_sfrs; sfr_idx++) {
			writel(core->llcaid_info[llcaid_idx].sfrs[sfr_idx].data,
				core->llcaid_info[llcaid_idx].base +
				core->llcaid_info[llcaid_idx].sfrs[sfr_idx].offset);
		}
	}
}

void mfc_llc_enable(struct mfc_core *core)
{
	/* default 1way(1MB) per region */
	struct mfc_llc_shared_info *shared_info;
	int way = 1;

	mfc_core_debug_enter();

	if (core->dev->debugfs.llc_disable)
		return;

	__mfc_llc_init(core);

	if (core->llc_shared) {
		shared_info = &core->dev->mfc_llc_shared_info[0];
		__mfc_llc_share_alloc(core, LLC_REGION_MFC0_INT, 1, way, shared_info->shared_idx);
		shared_info = &core->dev->mfc_llc_shared_info[1];
		__mfc_llc_share_alloc(core, LLC_REGION_MFC0_DPB, 1, way, shared_info->shared_idx);
		core->dev->llc_shared_ready = 1;
	} else {
		__mfc_llc_alloc(core, LLC_REGION_MFC0_INT, 1, way);
		if (!core->llc_int_only)
			__mfc_llc_alloc(core, LLC_REGION_MFC0_DPB, 1, way);
	}

	core->llc_on_status = 1;
	mfc_core_info("[LLC] enabled\n");
	MFC_TRACE_CORE("[LLC] enabled\n");

	mfc_core_debug_leave();
}

void mfc_llc_disable(struct mfc_core *core)
{
	struct mfc_llc_shared_info *shared_info;

	mfc_core_debug_enter();

	if (core->llc_shared) {
		shared_info = &core->dev->mfc_llc_shared_info[0];
		__mfc_llc_share_alloc(core, LLC_REGION_MFC0_INT, 0, 0, shared_info->shared_idx);
		shared_info = &core->dev->mfc_llc_shared_info[1];
		__mfc_llc_share_alloc(core, LLC_REGION_MFC0_DPB, 0, 0, shared_info->shared_idx);
		core->dev->llc_shared_ready = 0;
	} else {
		__mfc_llc_alloc(core, LLC_REGION_MFC0_INT, 0, 0);
		if (!core->llc_int_only)
			__mfc_llc_alloc(core, LLC_REGION_MFC0_DPB, 0, 0);
	}

	core->llc_on_status = 0;
	core->llc_int_only = 0;
	core->llc_shared = 0;

	mfc_core_info("[LLC] disabled\n");
	MFC_TRACE_CORE("[LLC] disabled\n");

	mfc_core_debug_leave();
}

void mfc_llc_handle_resol(struct mfc_core *core, struct mfc_ctx *ctx)
{
	if (!core->llc_on_status)
		mfc_llc_enable(core);

	if (core->num_inst == 1) {
		if (UNDER_FHD_RES(ctx)) {
			mfc_ctx_debug(2, "[LLC] disable LLC for under FHD (%dx%d)\n",
					ctx->crop_width, ctx->crop_height);
			mfc_llc_disable(core);
		} else if (ctx->type == MFCINST_ENCODER) {
			if (!IS_MFC_HEAVY_PERF(ctx, ctx->operating_framerate / 1000)) {
				mfc_ctx_debug(2, "[LLC] disable LLC(MFC DPB) for ENC under UHD60 (%dx%d, %lufps)\n",
						ctx->crop_width, ctx->crop_height, ctx->operating_framerate / 1000);
				mfc_llc_disable(core);
				core->llc_int_only = 1;
				mfc_llc_enable(core);
			} else if (IS_MULTI_MODE(ctx)) {
				mfc_ctx_debug(2, "[LLC] share LLC for encoder multicore mode\n");
				mfc_llc_disable(core);
				core->llc_shared = 1;
				mfc_llc_enable(core);
			}
		}
	} else if (!core->llc_int_only) {
		mfc_ctx_debug(2, "[LLC] disable LLC(MFC DPB) for multi-instance\n");
		mfc_llc_disable(core);
		core->llc_int_only = 1;
		mfc_llc_enable(core);
	}
}

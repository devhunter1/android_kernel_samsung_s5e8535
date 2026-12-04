// SPDX-License-Identifier: GPL-2.0-only
/* exynos_drm_hwapg.c
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */

#include <linux/io.h>
#include <linux/types.h>
#include <soc/samsung/cal-if.h>
#include <exynos_drm_hwapg.h>
#include <exynos_drm_decon.h>
#include <exynos_drm_dpuf.h>
#include <dpuf_cal.h>
#include <soc/samsung/exynos/debug-snapshot.h>

static int dpu_hwapg_log_level = 6;
module_param(dpu_hwapg_log_level, int, 0600);
MODULE_PARM_DESC(dpu_hwapg_log_level, "log level for dpu hwapg [default : 6]");

#define EXYNOS_DPU_HWAPG_NAME "exynos-dpu-hwapg"
#define hwapg_info(fmt, ...)	\
dpu_pr_info(EXYNOS_DPU_HWAPG_NAME, 0, dpu_hwapg_log_level, fmt, ##__VA_ARGS__)

#define hwapg_warn(fmt, ...)	\
dpu_pr_warn(EXYNOS_DPU_HWAPG_NAME, 0, dpu_hwapg_log_level, fmt, ##__VA_ARGS__)

#define hwapg_err(fmt, ...)	\
dpu_pr_err(EXYNOS_DPU_HWAPG_NAME, 0, dpu_hwapg_log_level, fmt, ##__VA_ARGS__)

#define hwapg_debug(fmt, ...)\
dpu_pr_debug(EXYNOS_DPU_HWAPG_NAME, 0, dpu_hwapg_log_level, fmt, ##__VA_ARGS__)

static struct exynos_hwapg_context *hwapg_ctx_ptr[DPU_HWAPG_DST_MAX];

#define for_each_hwapg_context(ctx, i)          \
	for (i = 0; i < DPU_HWAPG_DST_MAX; ++i) \
		if ((ctx = hwapg_ctx_ptr[i]) && ctx->enable)

static inline bool is_valid_dst(enum dpu_hwapg_dst dst)
{
	if (dst >= DPU_HWAPG_DST_MAX) {
		hwapg_err("%s, invalid dst(%d)\n", __func__, (uint32_t)dst);
		return false;
	}

	return true;
}

static inline bool is_valid_source(enum dpu_hwapg_src src)
{
	if (src >= DPU_HWAPG_SRC_MAX) {
		hwapg_err("%s, invalid source(%d)\n", __func__, (uint32_t)src);
		return false;
	}

	return true;
}

static inline int hwapg_src_to_dpu_id(enum dpu_hwapg_src src)
{
	if (src >= DPU_HWAPG_SRC_MAX) {
		hwapg_err("%s, invalid source id(%d)\n", __func__, src);
		return -1;
	}

	if (src > DPU_HWAPG_SRC_DECON3)
		return 0;

	return hwapg_src_to_decon_id(src);
}

static void exynos_hwapg_mask_set(enum dpu_hwapg_src src,
				  enum dpu_hwapg_dst dst)
{
	int fid;
	int dpu_id;

	if (!is_valid_dst(dst))
		return;

	if (dst > DPU_HWAPG_DST_DPUF1)
		return;

	dpu_id = hwapg_src_to_dpu_id(src);
	if (dpu_id < 0)
		return;

	fid = hwapg_dst_to_dpuf_id(dst);

	dpuf_reg_set_apg_mask(fid, 0, true);
}

static void exynos_hwapg_mask_unset(enum dpu_hwapg_src src,
				    enum dpu_hwapg_dst dst)
{
	int fid;
	int dpu_id;

	if (!is_valid_dst(dst))
		return;

	if (dst > DPU_HWAPG_DST_DPUF1)
		return;

	dpu_id = hwapg_src_to_dpu_id(src);
	if (dpu_id < 0)
		return;

	fid = hwapg_dst_to_dpuf_id(dst);

	dpuf_reg_set_apg_mask(fid, 0, false);
}

static void _exynos_hwapg_block(struct exynos_hwapg_context *ctx,
			       enum dpu_hwapg_src src)
{
	struct exynos_hwapg_ctrl *ctrl = &ctx->ctrl;

	if (!is_valid_source(src))
		return;

	mutex_lock(&ctrl->lock);
	if (ctrl->src_mask == 0) {
		struct decon_device *decon = get_decon_drvdata(0);
		struct exynos_drm_crtc *exynos_crtc = decon->crtc;
		exynos_hwapg_mask_set(src, ctx->dst);
		DPU_EVENT_LOG("APG_BLOCK", exynos_crtc, 0,
			      "DST:%d, MASK:0x%08x", ctx->dst,
			      ctrl->src_mask | (uint32_t)BIT(src));
	}
	ctrl->src_mask |= BIT(src);
	hwapg_debug("%s, src:%d, dst:%d, mask:0x%08x from [%ps]\n", __func__,
		(int)src, (int)ctx->dst, ctrl->src_mask,
		__builtin_return_address(1));
	mutex_unlock(&ctrl->lock);
}

static void _exynos_hwapg_unblock(struct exynos_hwapg_context *ctx,
				  enum dpu_hwapg_src src)
{
	struct exynos_hwapg_ctrl *ctrl = &ctx->ctrl;

	if (!is_valid_source(src))
		return;

	mutex_lock(&ctrl->lock);
	if (ctrl->src_mask == 0)
		goto out;

	ctrl->src_mask &= ~BIT(src);
	if (ctrl->src_mask == 0) {
		struct decon_device *decon = get_decon_drvdata(0);
		struct exynos_drm_crtc *exynos_crtc = decon->crtc;
		exynos_hwapg_mask_unset(src, ctx->dst);
		DPU_EVENT_LOG("APG_UNBLOCK", exynos_crtc, 0,
			      "DST:%d (MASK F0:0x%08x F1:0x%08x)", ctx->dst,
			      hwapg_ctx_ptr[0]->ctrl.src_mask,
			      hwapg_ctx_ptr[1]->ctrl.src_mask);
	}
	hwapg_debug("%s, src:%d, dst:%d, mask:0x%08x, from [%ps]\n", __func__,
		    (int)src, (int)ctx->dst, ctrl->src_mask,
		    __builtin_return_address(1));

out:
	mutex_unlock(&ctrl->lock);
}

struct exynos_hwapg_context *exynos_drm_hwapg_register(struct device *dev,
						       enum dpu_hwapg_dst dst)
{
	struct exynos_hwapg_context *hwapg_ctx = NULL;

	if (dst < 0 || dst >= DPU_HWAPG_DST_MAX) {
		hwapg_err("Invalid input parameters\n");
		return NULL;
	}

	if (!hwapg_ctx_ptr[dst]) {
		hwapg_ctx = devm_kzalloc(
			dev, sizeof(struct exynos_hwapg_context), GFP_KERNEL);
		if (!hwapg_ctx) {
			pr_err("Failed to allocate hwapg_ctx\n");
			return NULL;
		}
		mutex_init(&hwapg_ctx->ctrl.lock);
		hwapg_ctx->dst = dst;
		hwapg_ctx_ptr[dst] = hwapg_ctx;
	} else
		hwapg_ctx = hwapg_ctx_ptr[dst];

	hwapg_ctx->enable = true;
	dpuf_reg_apg_enable(dst, true);

	hwapg_info("%s hwapg(%d)is successfully registered\n", __func__, dst);

	return hwapg_ctx;
}

void exynos_hwapg_block(enum dpu_hwapg_dst dst, enum dpu_hwapg_src src)
{
	struct exynos_hwapg_context *ctx;

	if (!is_valid_dst(dst))
		return;

	ctx = hwapg_ctx_ptr[dst];
	if (ctx == NULL)
		return;

	if (ctx->enable)
		_exynos_hwapg_block(hwapg_ctx_ptr[dst], src);
}

void exynos_hwapg_unblock(enum dpu_hwapg_dst dst, enum dpu_hwapg_src src)
{
	struct exynos_hwapg_context *ctx;

	if (!is_valid_dst(dst))
		return;

	ctx = hwapg_ctx_ptr[dst];
	if (ctx == NULL)
		return;

	if (ctx->enable)
		_exynos_hwapg_unblock(ctx, src);
}

void exynos_hwapg_reinit(enum dpu_hwapg_src src)
{
	struct exynos_hwapg_context *ctx;
	int fid;

	for_each_hwapg_context(ctx, fid)
	{
		mutex_lock(&ctx->ctrl.lock);

		if (ctx->ctrl.src_mask == 0x0)
			dpuf_reg_apg_reinit(fid);

		mutex_unlock(&ctx->ctrl.lock);
	}
}

void exynos_hwapg_block_all(enum dpu_hwapg_src src)
{
	int fid;

	for (fid = 0; fid < MAX_DPUF_CNT; fid++)
		exynos_hwapg_block(dpuf_to_hwapg_dst(fid), src);
}

void exynos_hwapg_unblock_all(enum dpu_hwapg_src src)
{
	int fid;

	for (fid = 0; fid < MAX_DPUF_CNT; fid++)
		exynos_hwapg_unblock(dpuf_to_hwapg_dst(fid), src);
}

int exynos_hwapg_profile_start(void)
{
	struct decon_device *decon = get_decon_drvdata(0);
	int fid;

	if (IS_DECON_OFF_STATE(decon)) {
		hwapg_warn("%s, dpu is off\n", __func__);
		return -EINVAL;
	}

	hwapg_info("%s, start profile hwapg\n", __func__);
	for (fid = 0; fid < MAX_DPUF_CNT; fid++)
		dpuf_reg_ecu_start_apg_mon(fid);

	return 0;
}

void exynos_hwapg_dump_status(void)
{
	struct exynos_hwapg_context *ctx;
	int fid;

	hwapg_info("=== DPUF HWAPG status ===\n");
	for_each_hwapg_context(ctx, fid)
		hwapg_info("DPUF%d - SRC_MASK:0x%08x, STATE:0x%08x\n", fid,
			   ctx->ctrl.src_mask, dpuf_reg_get_apg_mask(fid, 0));
}

int exynos_hwapg_profile_finish(void)
{
	struct decon_device *decon = get_decon_drvdata(0);
	u32 result;
	int fid;

	if (IS_DECON_OFF_STATE(decon)) {
		hwapg_warn("%s, dpu is off\n", __func__);
		return -EINVAL;
	}

	hwapg_info("=== DPUF HWAPG ENTRY RATIO ===\n");
	for (fid = 0; fid < MAX_DPUF_CNT; fid++) {
		result = dpuf_reg_ecu_finish_apg_mon(fid);
		hwapg_info("DPUF%d: %d%%\n", fid, result);
	}
	hwapg_info("==============================\n");

	return 0;
}

void exynos_check_hwapg_blocked(bool reset)
{
	struct exynos_hwapg_context *ctx;
	int fid;

	for_each_hwapg_context(ctx, fid)
	{
		mutex_lock(&ctx->ctrl.lock);
		if (ctx->ctrl.src_mask &&
		    !(dpuf_reg_get_apg_mask(fid, 0))) {
			hwapg_warn("DPUF%d HWAPG is unblocked!(mask:0x%08x)\n",
				   fid, ctx->ctrl.src_mask);
			if (reset) {
				dpuf_reg_set_apg_mask(fid, 0, true);
			} else {
				dbg_snapshot_expire_watchdog_with_msg("DPU: HWAPG: mask not matched");
				WARN_ON(1);
			}
		}
		mutex_unlock(&ctx->ctrl.lock);
	}
}

char target_mask_string[50];
char *exynos_hwapg_get_mask_state(void)
{
	int i;
	char *p = target_mask_string;
	bool enabled = false;
	struct exynos_hwapg_context *ctx;

	p += sprintf(p, "APG:");

	for_each_hwapg_context(ctx, i)
	{
		enabled = true;
		mutex_lock(&ctx->ctrl.lock);
		p += sprintf(p, " F%d:0x%08x", i, ctx->ctrl.src_mask);
		if (ctx->ctrl.src_mask)
			p += sprintf(p, "(0x%x)", dpuf_reg_get_apg_mask(i, 0));
		mutex_unlock(&ctx->ctrl.lock);
	}

	if (!enabled)
		target_mask_string[0] = '\0';
	else
		*p = '\0';

	return target_mask_string;
}

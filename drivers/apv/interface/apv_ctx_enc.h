/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/interface/apv_ctx_enc.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_CTX_ENC_H
#define __APV_CTX_ENC_H __FILE__

#include <linux/device.h>
#include <media/v4l2-ioctl.h>

#include "apv_ctx.h"

#include "control/apv_scheduler.h"
#include "control/apv_task_enc_frame.h"
#include "control/apv_task_enc_seq.h"
#include "hal/apv_api.h"
#include "hal/apv_platdata.h"
#include "hal/apv_pm.h"
#include "hal/apv_regs_data.h"
#include "base/apv_tile_composer.h"
#include "base/apv_waitable.h"

#define APV_NUM_ENC_CONTEXTS 16

typedef struct apv_ctx_enc {
	apv_ctx parent;

	apv_enc_regs enc_regs;

	apv_special_buf scratch_buf;

	apv_strm_info dst_info;

	apv_img_info src_img_info;
	unsigned int dst_buf_size;

	apv_ush sh_handle_hdr;

	apv_tile_composer *tile_composer;
	apv_tile_cmp_work t_work[2];
	apv_tile_cmp_work *cur_t_work;
	unsigned int next_strm_work_idx; /* index for next stream work */

	apv_waitable waitable;
	atomic_t wait_for_tile_work_done;
	unsigned int delayed_strm_copy;
	bool need_to_use_empty_src;

	apv_task_enc_seq task_enc_seq;
	apv_task_enc_frame task_enc_frame;
} apv_ctx_enc;

void apv_ctx_enc_probe(apv_ctx_enc *ctx_enc, struct device *dev, void __iomem *base,
	apv_scheduler *s, apv_api *a, struct mutex *mutex, int no, apv_codec_type t,
	struct video_device *vdev, apv_mem_manager *mm, apv_qos_manager *qm,
	apv_platdata *p, apv_debugfs *d, apv_pm *pm, apv_tile_composer *tc);
void apv_ctx_enc_remove(apv_ctx_enc *ctx_enc);

void apv_ctx_enc_init(apv_ctx_enc *ctx_enc, const struct vb2_ops *ops, apv_enc_default_params *p);
void apv_ctx_enc_deinit(apv_ctx_enc *ctx_enc);

int apv_ctx_enc_get_ctrl_val(apv_ctx *ctx, struct v4l2_control *ctrl, apv_platdata *pdata);
int apv_ctx_enc_set_ctrl_val(apv_ctx *ctx, struct v4l2_control *ctrl);

int apv_ctx_enc_set_ctrl_param(apv_ctx *ctx, struct v4l2_control *ctrl);

static inline int apv_ctx_enc_ready_queue_setup(apv_ctx *ctx, apv_queue_position pos)
{
	if (apv_ctx_gt_or_e_state(ctx, APVINST_FINISHED) && (pos == QUEUE_SRC)) {
		apv_err_ctx("invalid state: %d\n", ctx->state);
		return -EINVAL;
	}

	if (apv_ctx_not_equal_state(ctx, APVINST_GOT_INST) && (pos == QUEUE_DST)) {
		apv_err_ctx("invalid state: %d\n", ctx->state);
		return -EINVAL;
	}

	return 0;
}

static inline int apv_ctx_enc_ready_reqbufs(apv_ctx *ctx, apv_queue_position pos)
{
	if (apv_ctx_ls_or_e_state(ctx, APVINST_FREE) && (pos == QUEUE_SRC)) {
		apv_err_ctx("invalid state: %d\n", ctx->state);
		return -EINVAL;
	}

	if (apv_ctx_ls_or_e_state(ctx, APVINST_FREE) && (pos == QUEUE_DST)) {
		apv_err_ctx("invalid state: %d\n", ctx->state);
		return -EINVAL;
	}

	return 0;
}

static inline int apv_ctx_enc_get_dst_buf_size(apv_ctx_enc *ctx_enc)
{
	return ctx_enc->dst_buf_size;
}

static inline void apv_ctx_enc_set_dst_buf_size(apv_ctx_enc *ctx_enc, unsigned int size)
{
	ctx_enc->dst_buf_size = size;
}

#endif /* __APV_CTX_ENC_H */

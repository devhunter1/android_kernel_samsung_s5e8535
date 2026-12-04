/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/interface/apv_ctx_dec.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_CTX_DEC_H
#define __APV_CTX_DEC_H __FILE__

#include <linux/device.h>
#include <media/v4l2-ioctl.h>

#include "apv_ctx.h"

#include "control/apv_scheduler.h"
#include "control/apv_task_dec_frame.h"
#include "control/apv_task_dec_seq.h"
#include "hal/apv_api.h"
#include "hal/apv_platdata.h"
#include "hal/apv_pm.h"
#include "hal/apv_regs_data.h"

#define APV_NUM_DEC_CONTEXTS 16

/**
 * enum apv_check_state - The state for user notification
 */
typedef enum apv_check_state {
	APV_DEC_STATE_PROCESSING = 0,
	APV_DEC_STATE_RES_DETECT,
	APV_DEC_STATE_TERMINATING,
} apv_check_state;

typedef struct stored_dpb_info {
	int fd[APV_MAX_PLANES];
} stored_dpb_info;

typedef struct apv_dec_ref_info {
	int index;
	stored_dpb_info dpb[APV_MAX_BUFFERS];
} apv_dec_ref_info;

typedef struct apv_ctx_dec {
	apv_ctx parent;

	apv_dec_regs dec_regs;

	apv_strm_info src_info;

	apv_img_info dst_img_info;
	unsigned int src_buf_size;

	apv_ush sh_handle_dpb;
	apv_dec_ref_info *ref_info;

	apv_ush sh_handle_hdr;
	void *hdr10_plus_full;
	apv_special_buf metadata_buf;

	apv_task_dec_seq task_dec_seq;
	apv_task_dec_frame task_dec_frame;

	int (*wait_seq_done_b)(struct apv_ctx_dec *);
} apv_ctx_dec;

void apv_ctx_dec_probe(apv_ctx_dec *ctx_dec, struct device *dev, void __iomem *base,
	apv_scheduler *s, apv_api *a, struct mutex *mutex, int no, apv_codec_type t,
	struct video_device *vdev, apv_mem_manager *mm, apv_qos_manager *qm,
	apv_platdata *p, apv_debugfs *d, apv_pm *pm);
void apv_ctx_dec_remove(apv_ctx_dec *ctx_dec);

int apv_ctx_dec_init(apv_ctx_dec *ctx_dec, const struct vb2_ops *ops);
void apv_ctx_dec_deinit(apv_ctx_dec *ctx_dec);

int apv_ctx_dec_get_ctrl_val(apv_ctx *ctx, struct v4l2_control *ctrl, apv_platdata *pdata);
int apv_ctx_dec_set_ctrl_val(apv_ctx *ctx, struct v4l2_control *ctrl);

static inline int apv_ctx_dec_ready_queue_setup(apv_ctx *ctx, apv_queue_position pos)
{
	if ((pos == QUEUE_SRC) && apv_ctx_not_equal_state(ctx, APVINST_GOT_INST)) {
		apv_err_ctx("invalid state: %d\n", ctx->state);
		return -EINVAL;
	}

	if ((pos == QUEUE_DST) &&
		(apv_ctx_not_equal_state(ctx, APVINST_RUNNABLE) && apv_ctx_not_equal_state(ctx, APVINST_RES_CHANGING))) {
		apv_err_ctx("invalid state: %d\n", ctx->state);
		return -EINVAL;
	}

	return 0;
}

static inline int apv_ctx_dec_ready_reqbufs(apv_ctx *ctx, apv_queue_position pos)
{
	if ((pos == QUEUE_SRC) && apv_ctx_not_equal_state(ctx, APVINST_GOT_INST)) {
		apv_err_ctx("invalid state: %d\n", ctx->state);
		return -EINVAL;
	}

	if ((pos == QUEUE_DST) && apv_ctx_ls_or_e_state(ctx, APVINST_INIT)) {
		apv_err_ctx("invalid state: %d\n", ctx->state);
		return -EINVAL;
	}

	return 0;
}

static inline bool apv_ctx_dec_ready_g_fmt_vid_cap_mplane(apv_ctx *ctx)
{
	if (apv_ctx_gt_or_e_state(ctx, APVINST_RUNNABLE) && apv_ctx_ls_state(ctx, APVINST_ERROR)) {
		return true;
	} else {
		apv_err_ctx("invalid state: %d\n", ctx->state);
		return false;
	}
}

static inline int apv_ctx_dec_get_src_buf_size(apv_ctx_dec *ctx_dec)
{
	return ctx_dec->src_buf_size;
}

static inline void apv_ctx_dec_set_src_buf_size(apv_ctx_dec *ctx_dec, unsigned int size)
{
	ctx_dec->src_buf_size = size;
}

#endif /* __APV_CTX_DEC_H */

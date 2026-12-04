/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/hal/apv_ctrl_enc_fn.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_CTRL_ENC_FN_H
#define __APV_CTRL_ENC_FN_H __FILE__

#include "apv_regs_data.h"

#include "base/apv_regs.h"
#include "base/apv_regs_access.h"

static inline void set_e_FRAME_TAG(void *data, apv_buf_ctrl *item)
{
	apv_enc_regs *enc = (apv_enc_regs *)data;

	if (enc->enc_options.strm_copy_by_fw_delay) {
		enc->p_data.tag = enc->p_data.delay_tag;
		enc->p_data.delay_tag = item->val;
	} else {
		enc->p_data.tag = item->val;
	}
}

static inline void set_e_RC_FRAME_RATE(void *data, apv_buf_ctrl *item)
{
	apv_enc_regs *enc = (apv_enc_regs *)data;

	enc->fps.frame_delta = FRAME_RATE_RESOLUTION / item->val;
	enc->fps.frame_rate_resolution = FRAME_RATE_RESOLUTION;
}

static inline void set_e_TILE_Y_QP(void *data, apv_buf_ctrl *item)
{
	apv_enc_regs *enc = (apv_enc_regs *)data;

	enc->rc_ctrl.tile_qp = item->val;
}

static inline void set_e_TILE_CB_QP(void *data, apv_buf_ctrl *item)
{
	apv_enc_regs *enc = (apv_enc_regs *)data;

	enc->rc_ctrl.tile_cb_qp = item->val;
}

static inline void set_e_TILE_CR_QP(void *data, apv_buf_ctrl *item)
{
	apv_enc_regs *enc = (apv_enc_regs *)data;

	enc->rc_ctrl.tile_cr_qp = item->val;
}

static inline void set_e_PROFILE(void *data, apv_buf_ctrl *item)
{
	apv_enc_regs *enc = (apv_enc_regs *)data;

	enc->frame_info_0.enc_profile = item->val;
}

static inline void set_e_LEVEL(void *data, apv_buf_ctrl *item)
{
	apv_enc_regs *enc = (apv_enc_regs *)data;

	enc->frame_info_0.enc_level = item->val;
}

static inline void set_e_BAND(void *data, apv_buf_ctrl *item)
{
	apv_enc_regs *enc = (apv_enc_regs *)data;

	enc->frame_info_0.band_idc = item->val;
}

static inline void set_e_TILE_NUM_ROW(void *data, apv_buf_ctrl *item)
{
	apv_enc_regs *enc = (apv_enc_regs *)data;

	enc->frame_info_1.num_row_tile_minus1 = item->val - 1;
}

static inline void set_e_TILE_NUM_COL(void *data, apv_buf_ctrl *item)
{
	apv_enc_regs *enc = (apv_enc_regs *)data;

	enc->frame_info_1.num_col_tile_minus1 = item->val - 1;
}

static inline void set_e_BITRATE(void *data, apv_buf_ctrl *item)
{
	apv_enc_regs *enc = (apv_enc_regs *)data;

	enc->bit_rate = item->val;
}

static inline void get_e_FRAME_TAG(void *data, apv_buf_ctrl *item)
{
	apv_enc_regs *enc = (apv_enc_regs *)data;

	item->val = enc->p_data.tag;
}

static inline void get_e_AVERAGE_QP(void *data, apv_buf_ctrl *item)
{
	apv_enc_regs *enc = (apv_enc_regs *)data;

	item->val = enc->average_frame_qp;
}

#endif /* __APV_CTRL_ENC_FN_H */

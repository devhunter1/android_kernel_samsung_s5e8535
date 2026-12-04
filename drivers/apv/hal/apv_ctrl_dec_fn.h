/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/hal/apv_ctrl_dec_fn.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_CTRL_DEC_FN_H
#define __APV_CTRL_DEC_FN_H __FILE__

#include "apv_regs_api.h"
#include "apv_regs_data.h"

#include "base/apv_regs.h"
#include "base/apv_regs_access.h"

enum mfc_frame_error_type {
	MFC_ERR_FRAME_NO_ERR			= 0,
	MFC_ERR_FRAME_CONCEALMENT		= 1,
};

enum mfc_display_status_type {
	MFC_REG_DEC_STATUS_DECODING_DISPLAY	= 1,
	MFC_REG_DEC_STATUS_DECODING_EMPTY	= 3,
};

static inline void set_d_FRAME_TAG(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	dec->p_data.tag = item->val;
}

static inline void get_d_FRAME_TAG(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->p_data.tag;
}

static inline void get_d_CRC_DATA_LUMA(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->disp_vp_dma_crc.luma_crc;
}

static inline void get_d_CRC_DATA_CHROMA(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->disp_vp_dma_crc.chroma0_crc;
}

static inline void get_d_DISPLAY_STATUS(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;
	bool dec_empty = apv_regs_d_no_dpb_is_consumed(dec, dec->p_data.error_code);

	if (dec->disp_status.display_status == APV_D_DECODING_AND_DISPLAY)
		item->val = MFC_REG_DEC_STATUS_DECODING_DISPLAY;
	else if (dec_empty)
		item->val = MFC_REG_DEC_STATUS_DECODING_EMPTY;
	else
		item->val = -1;
}

static inline void get_d_CRC_DATA_2BIT_LUMA(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->disp_vp_dma_crc.luma_header_crc;
}

static inline void get_d_CRC_DATA_2BIT_CHROMA(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->disp_vp_dma_crc.chroma0_header_crc;
}

static inline void get_d_FRAME_ERROR_TYPE(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->p_data.error_code;
	if (item->val == APV_ERROR_FRAME_CONCEALED)
		item->val = MFC_ERR_FRAME_CONCEALMENT;
	else
		item->val = MFC_ERR_FRAME_NO_ERR;
}

static inline void get_d_SEI_MAX_PIC_AVERAGE_LIGHT(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->cont_light_level.max_pic_avg_light_level;
}

static inline void get_d_SEI_MAX_CONTENT_LIGHT(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->cont_light_level.max_content_light_level;
}

static inline void get_d_SEI_MAX_DISPLAY_LUMINANCE(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->disp_color_volume.max_disp_master_lumi;
}

static inline void get_d_SEI_MIN_DISPLAY_LUMINANCE(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->disp_color_volume.min_disp_master_lumi;
}

static inline void get_d_SEI_WHITE_POINT(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->disp_color_volume.white_point;
}

static inline void get_d_SEI_DISPLAY_PRIMARIES_0(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->disp_color_volume.display_primaries_0;
}

static inline void get_d_SEI_DISPLAY_PRIMARIES_1(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->disp_color_volume.display_primaries_1;
}

static inline void get_d_SEI_DISPLAY_PRIMARIES_2(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->disp_color_volume.display_primaries_2;
}

static inline void get_d_FULL_RANGE_FLAG(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->color_description.full_range_flag;
}

static inline void get_d_MATRIX_COEFFICIENTS(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->color_description.matrix_coefficients;
}

static inline void get_d_COLOUR_PRIMARIES(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->color_description.colour_primaries;
}

static inline void get_d_TRANSFER_CHARACTERISTICS(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->color_description.transfer_characteristics;
}

static inline void get_d_APV_TILE_NUM_ROW(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->disp_info_1.num_rows;
}

static inline void get_d_APV_TILE_NUM_COL(void *data, apv_buf_ctrl *item)
{
	apv_dec_regs *dec = (apv_dec_regs *)data;

	item->val = dec->disp_info_1.num_cols;
}

#endif /* __APV_CTRL_DEC_FN_H */

/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/hal/apv_ctrl_dec.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_CTRL_DEC_H
#define __APV_CTRL_DEC_H __FILE__

#include "apv_ctrl.h"
#include "apv_ctrl_dec_fn.h"

#include "base/apv_media.h"

static apv_ctrl_item apv_dec_src_ctrl_list[] = {
	{	/* buffer additional information */
		.type = APV_CTRL_TYPE_SRC,
		.id = V4L2_CID_MPEG_VIDEO_SRC_BUF_FLAG,

		.set_data = NULL,
		.get_data = NULL,
	},
	{
		.type = APV_CTRL_TYPE_SRC_SET,
		.id = V4L2_CID_MPEG_MFC51_VIDEO_FRAME_TAG,

		.set_data = set_d_FRAME_TAG,
		.get_data = NULL,
	},
};

#define SIZE_DEC_SRC_CTRL_LIST ARRAY_SIZE(apv_dec_src_ctrl_list)

static apv_ctrl_item apv_dec_dst_ctrl_list[] = {
	{	/* buffer additional information */
		.type = APV_CTRL_TYPE_DST,
		.id = V4L2_CID_MPEG_VIDEO_DST_BUF_FLAG,

		.set_data = NULL,
		.get_data = NULL,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_MFC51_VIDEO_FRAME_TAG,

		.set_data = NULL,
		.get_data = get_d_FRAME_TAG,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_MFC51_VIDEO_CRC_DATA_LUMA,

		.set_data = NULL,
		.get_data = get_d_CRC_DATA_LUMA,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_MFC51_VIDEO_CRC_DATA_CHROMA,

		.set_data = NULL,
		.get_data = get_d_CRC_DATA_CHROMA,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_MFC51_VIDEO_DISPLAY_STATUS,

		.set_data = NULL,
		.get_data = get_d_DISPLAY_STATUS,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_MFC51_VIDEO_CRC_DATA_2BIT_LUMA,

		.set_data = NULL,
		.get_data = get_d_CRC_DATA_2BIT_LUMA,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_MFC51_VIDEO_CRC_DATA_2BIT_CHROMA,

		.set_data = NULL,
		.get_data = get_d_CRC_DATA_2BIT_CHROMA,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_FRAME_ERROR_TYPE,

		.set_data = NULL,
		.get_data = get_d_FRAME_ERROR_TYPE,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_SEI_MAX_PIC_AVERAGE_LIGHT,

		.set_data = NULL,
		.get_data = get_d_SEI_MAX_PIC_AVERAGE_LIGHT,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_SEI_MAX_CONTENT_LIGHT,

		.set_data = NULL,
		.get_data = get_d_SEI_MAX_CONTENT_LIGHT,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_SEI_MAX_DISPLAY_LUMINANCE,

		.set_data = NULL,
		.get_data = get_d_SEI_MAX_DISPLAY_LUMINANCE,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_SEI_MIN_DISPLAY_LUMINANCE,

		.set_data = NULL,
		.get_data = get_d_SEI_MIN_DISPLAY_LUMINANCE,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_SEI_WHITE_POINT,

		.set_data = NULL,
		.get_data = get_d_SEI_WHITE_POINT,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_SEI_DISPLAY_PRIMARIES_0,

		.set_data = NULL,
		.get_data = get_d_SEI_DISPLAY_PRIMARIES_0,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_SEI_DISPLAY_PRIMARIES_1,

		.set_data = NULL,
		.get_data = get_d_SEI_DISPLAY_PRIMARIES_1,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_SEI_DISPLAY_PRIMARIES_2,

		.set_data = NULL,
		.get_data = get_d_SEI_DISPLAY_PRIMARIES_2,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_FULL_RANGE_FLAG,

		.set_data = NULL,
		.get_data = get_d_FULL_RANGE_FLAG,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_MATRIX_COEFFICIENTS,

		.set_data = NULL,
		.get_data = get_d_MATRIX_COEFFICIENTS,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_COLOUR_PRIMARIES,

		.set_data = NULL,
		.get_data = get_d_COLOUR_PRIMARIES,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_TRANSFER_CHARACTERISTICS,

		.set_data = NULL,
		.get_data = get_d_TRANSFER_CHARACTERISTICS,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_APV_TILE_NUM_ROW,

		.set_data = NULL,
		.get_data = get_d_APV_TILE_NUM_ROW,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_APV_TILE_NUM_COL,

		.set_data = NULL,
		.get_data = get_d_APV_TILE_NUM_COL,
	},
};

#define SIZE_DEC_DST_CTRL_LIST ARRAY_SIZE(apv_dec_dst_ctrl_list)

apv_ctrls_ops *apv_get_dec_ctrl_ops(void);

#endif /* __APV_CTRL_DEC_H */

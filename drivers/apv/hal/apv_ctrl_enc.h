/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/hal/apv_ctrl_enc.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_CTRL_ENC_H
#define __APV_CTRL_ENC_H __FILE__

#include "apv_ctrl.h"
#include "apv_ctrl_enc_fn.h"

#include "base/apv_media.h"

static apv_ctrl_item apv_enc_src_ctrl_list[] = {
	{	/* buffer additional information */
		.type = APV_CTRL_TYPE_SRC,
		.id = V4L2_CID_MPEG_VIDEO_SRC_BUF_FLAG,

		.set_data = NULL,
		.get_data = NULL,
	},
	{
		.type = APV_CTRL_TYPE_SRC_SET,
		.id = V4L2_CID_MPEG_MFC51_VIDEO_FRAME_TAG,

		.set_data = set_e_FRAME_TAG,
		.get_data = NULL,
	},
	{	/* bit rate change */
		.type = APV_CTRL_TYPE_SRC_SET,
		.id = V4L2_CID_MPEG_VIDEO_BITRATE,

		.set_data = set_e_BITRATE,
		.get_data = NULL,
	},
	{
		.type = APV_CTRL_TYPE_SRC_SET,
		.id = V4L2_CID_MPEG_VIDEO_APV_RC_FRAME_RATE,

		.set_data = set_e_RC_FRAME_RATE,
		.get_data = NULL,
	},
	{	/* APV TILE Y QP */
		.type = APV_CTRL_TYPE_SRC_SET,
		.id = V4L2_CID_MPEG_VIDEO_APV_TILE_Y_QP,

		.set_data = set_e_TILE_Y_QP,
		.get_data = NULL,
	},
	{	/* APV TILE CB QP */
		.type = APV_CTRL_TYPE_SRC_SET,
		.id = V4L2_CID_MPEG_VIDEO_APV_TILE_CB_QP,

		.set_data = set_e_TILE_CB_QP,
		.get_data = NULL,
	},
	{	/* APV TILE CR QP */
		.type = APV_CTRL_TYPE_SRC_SET,
		.id = V4L2_CID_MPEG_VIDEO_APV_TILE_CR_QP,

		.set_data = set_e_TILE_CR_QP,
		.get_data = NULL,
	},
	{
		.type = APV_CTRL_TYPE_SRC_SET,
		.id = V4L2_CID_MPEG_VIDEO_APV_PROFILE,

		.set_data = set_e_PROFILE,
		.get_data = NULL,
	},
	{
		.type = APV_CTRL_TYPE_SRC_SET,
		.id = V4L2_CID_MPEG_VIDEO_APV_LEVEL,

		.set_data = set_e_LEVEL,
		.get_data = NULL,
	},
	{
		.type = APV_CTRL_TYPE_SRC_SET,
		.id = V4L2_CID_MPEG_VIDEO_APV_BAND,

		.set_data = set_e_BAND,
		.get_data = NULL,
	},
	{
		.type = APV_CTRL_TYPE_SRC_SET,
		.id = V4L2_CID_MPEG_VIDEO_APV_TILE_NUM_ROW,

		.set_data = set_e_TILE_NUM_ROW,
		.get_data = NULL,
	},
	{
		.type = APV_CTRL_TYPE_SRC_SET,
		.id = V4L2_CID_MPEG_VIDEO_APV_TILE_NUM_COL,

		.set_data = set_e_TILE_NUM_COL,
		.get_data = NULL,
	},
};

#define SIZE_ENC_SRC_CTRL_LIST ARRAY_SIZE(apv_enc_src_ctrl_list)

static apv_ctrl_item apv_enc_dst_ctrl_list[] = {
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
		.get_data = get_e_FRAME_TAG,
	},
	{
		.type = APV_CTRL_TYPE_DST_GET,
		.id = V4L2_CID_MPEG_VIDEO_AVERAGE_QP,

		.set_data = NULL,
		.get_data = get_e_AVERAGE_QP,
	},
};

#define SIZE_ENC_DST_CTRL_LIST ARRAY_SIZE(apv_enc_dst_ctrl_list)

apv_ctrls_ops *apv_get_enc_ctrl_ops(void);

#endif /* __APV_CTRL_ENC_H */

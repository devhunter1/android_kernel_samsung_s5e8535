/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/apv_v4l2_dec.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_V4L2_DEC_H
#define __APV_V4L2_DEC_H __FILE__

#include <linux/videodev2.h>
#include <media/v4l2-ioctl.h>

#include "base/apv_media.h"

static apv_fmt dec_fmt_list[] = {

};

#define SIZE_DEC_FMT_LIST ARRAY_SIZE(dec_fmt_list)

static struct v4l2_queryctrl dec_s_ctrl_list[] = {
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_FRAME_TAG,
		.name = "Frame Tag",
		.minimum = 0,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_CRC_ENABLE,
		.name = "CRC enable",
		.minimum = 0,
		.maximum = 1,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_SRC_BUF_FLAG,
		.name = "SRC Buffer flag",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_DST_BUF_FLAG,
		.name = "DST Buffer flag",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_PRIORITY,
		.name = "priority",
		.minimum = 0,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_FRAME_RATE,
		.name = "Frames per second",
		.minimum = 0,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_QOS_RATIO,
		.name = "QoS ratio value",
		.minimum = 20,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_MFC_SET_DYNAMIC_DPB_MODE,
		.name = "Set dynamic DPB",
		.minimum = 0,
		.maximum = 1,
	},
	{
		.id = V4L2_CID_MPEG_MFC_SET_USER_SHARED_HANDLE,
		.name = "Shared handle for dynamic DPB",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_MFC_HDR_USER_SHARED_HANDLE,
		.name = "Shared handle for Dynamic HDR10+",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_SKIP_LAZY_UNMAP,
		.name = "skip lazy unmap",
		.minimum = 0,
		.maximum = 1,
	},
};

#define SIZE_DEC_S_CTRL_LIST ARRAY_SIZE(dec_s_ctrl_list)

static struct v4l2_queryctrl dec_g_ctrl_list[] = {
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_FRAME_TAG,
		.name = "Frame Tag",
		.minimum = 0,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_CRC_DATA_LUMA,
		.name = "CRC luma",
		.minimum = 0,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_CRC_DATA_CHROMA,
		.name = "CRC chroma",
		.minimum = 0,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_CHECK_STATE, /* return apv_check_state*/
		.name = "APV state",
		.minimum = 0,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_DISPLAY_STATUS,
		.name = "Display status",
		.minimum = 0,
		.maximum = 3,
	},
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_CRC_DATA_2BIT_LUMA,
		.name = "CRC 2bit luma",
		.minimum = 0,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_CRC_DATA_2BIT_CHROMA,
		.name = "CRC 2bit chroma",
		.minimum = 0,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_SRC_BUF_FLAG,
		.name = "SRC Buffer flag",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_DST_BUF_FLAG,
		.name = "DST Buffer flag",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_FRAME_ERROR_TYPE,
		.name = "error code",
		.minimum = 0,
		.maximum = 1,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_PRIORITY,
		.name = "priority",
		.minimum = 0,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_FRAME_RATE,
		.name = "Frames per second",
		.minimum = 0,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_MFC_GET_VERSION_INFO,
		.name = "Get APV version information",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_MFC_GET_EXT_INFO,
		.name = "Get extra information",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_APV_TILE_NUM_ROW,
		.name = "number of row tile",
		.minimum = 1,
		.maximum = 20,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_APV_TILE_NUM_COL,
		.name = "number of column tile",
		.minimum = 1,
		.maximum = 20,
	},

/* kernel/kernel-6.12/include/uapi/linux/v4l2-controls.h */
	{
		.id = V4L2_CID_MIN_BUFFERS_FOR_CAPTURE,
		.name = "min buffers of DPB",
		.minimum = 0,
		.maximum = 1,
	},
};

#define SIZE_DEC_G_CTRL_LIST ARRAY_SIZE(dec_g_ctrl_list)

#endif /* __APV_V4L2_DEC_H */

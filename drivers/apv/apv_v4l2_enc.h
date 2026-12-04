/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/apv_v4l2_enc.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_V4L2_ENC_H
#define __APV_V4L2_ENC_H __FILE__

#include <linux/videodev2.h>
#include <media/v4l2-ioctl.h>

#include "base/apv_media.h"

static apv_fmt enc_fmt_list[] = {
	{
		.name = "NV16M P210 10bit SBWC",
		.fourcc = V4L2_PIX_FMT_NV16M_P210_SBWC,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422 | APV_FMT_SBWC,
		.num_planes = 2,
		.num_memblks = 2,
	},
	{
		.name = "NV61M P210 10bit SBWC",
		.fourcc = V4L2_PIX_FMT_NV61M_P210_SBWC,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422 | APV_FMT_SBWC,
		.num_planes = 2,
		.num_memblks = 2,
	},
	{
		.name = "NV16M P210 10bit SBWC64",
		.fourcc = V4L2_PIX_FMT_NV16M_P210_SBWC_64,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422 | APV_FMT_SBWC,
		.num_planes = 2,
		.num_memblks = 2,
	},
	{
		.name = "NV61M P210 10bit SBWC64",
		.fourcc = V4L2_PIX_FMT_NV61M_P210_SBWC_64,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422 | APV_FMT_SBWC,
		.num_planes = 2,
		.num_memblks = 2,
	},
	{
		.name = "NV16M P210 10bit SBWC256",
		.fourcc = V4L2_PIX_FMT_NV16M_P210_SBWC_256,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422 | APV_FMT_SBWC,
		.num_planes = 2,
		.num_memblks = 2,
	},
	{
		.name = "NV61M P210 10bit SBWC256",
		.fourcc = V4L2_PIX_FMT_NV61M_P210_SBWC_256,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422 | APV_FMT_SBWC,
		.num_planes = 2,
		.num_memblks = 2,
	},
	{
		.name = "NV61M P210 10bit SBWCL64",
		.fourcc = V4L2_PIX_FMT_NV61M_P210_SBWCL_64_FR,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422 | APV_FMT_SBWC,
		.num_planes = 2,
		.num_memblks = 2,
	},
};

#define SIZE_ENC_FMT_LIST ARRAY_SIZE(enc_fmt_list)

static struct v4l2_queryctrl enc_s_ctrl_list[] = {
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_FRAME_TAG,
		.name = "Frame Tag",
		.minimum = 0,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_APV_RC_FRAME_RATE,
		.name = "APV Frame rate",
		.minimum = 1,
		.maximum = FRAME_RATE_RESOLUTION,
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
		.id = V4L2_CID_MPEG_VIDEO_DROP_CONTROL,
		.name = "Drop control",
		.minimum = 0,
		.maximum = 1,
	},
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_FRAME_RATE,
		.name = "Frames per second",
		.minimum = 0,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_QOS_RATIO,
		.name = "QoS ratio",
		.minimum = 20,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_APV_TILE_Y_QP,
		.name = "APV Min QP value for Y",
		.minimum = 0,
		.maximum = 63,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_APV_TILE_CB_QP,
		.name = "APV Min QP value for CB",
		.minimum = 0,
		.maximum = 63,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_APV_TILE_CR_QP,
		.name = "APV Min QP value for CR",
		.minimum = 0,
		.maximum = 63,
	},
	{
		.id = V4L2_CID_MPEG_MFC_HDR_USER_SHARED_HANDLE,
		.name = "Shared handle for Dynamic HDR10+",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_APV_PROFILE,
		.name = "APV Profile",
		.minimum = 0,
		.maximum = 6,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_APV_LEVEL,
		.name = "APV level",
		.minimum = 30,
		.maximum = 123,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_APV_BAND,
		.name = "APV band",
		.minimum = 0,
		.maximum = 3,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_STATIC_INFO_ENABLE,
		.name = "Static info enable",
		.minimum = 0,
		.maximum = 1,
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
		.id = V4L2_CID_MPEG_MFC51_VIDEO_FRAME_SKIP_MODE,
		.name = "Frame skip enable",
		.minimum = V4L2_MPEG_MFC51_VIDEO_FRAME_SKIP_MODE_DISABLED,
		.maximum = V4L2_MPEG_MFC51_VIDEO_FRAME_SKIP_MODE_BUF_LIMIT,
	},
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_PADDING,
		.name = "Padding control enable",
		.minimum = 0,
		.maximum = 1,
	},
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_PADDING_YUV,
		.name = "Padding Color YUV Value",
		.minimum = 0,
		.maximum = (1 << 24) - 1,
	},
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_RC_REACTION_COEFF,
		.name = "Rate control reaction coeff.",
		.minimum = 1,
		.maximum = (1 << 16) - 1,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_GOP_SIZE,
		.name = "The period of intra frame",
		.minimum = 0,
		.maximum = (1 << 30) - 1,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_BITRATE,
		.name = "Target bit rate rate-control",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_FRAME_RC_ENABLE,
		.name = "Frame level rate control enable",
		.minimum = 0,
		.maximum = 1,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_MB_RC_ENABLE,
		.name = "MB level rate control enable",
		.minimum = 0,
		.maximum = 1,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_MULTI_SLICE_MODE,
		.name = "The slice partitioning method",
		.minimum = V4L2_MPEG_VIDEO_MULTI_SLICE_MODE_SINGLE,
		.maximum = V4L2_MPEG_VIDEO_MULTI_SLICE_MODE_MAX_FIXED_BYTES,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_HEADER_MODE,
		.name = "Sequence header mode",
		.minimum = V4L2_MPEG_VIDEO_HEADER_MODE_SEPARATE,
		.maximum = V4L2_MPEG_VIDEO_HEADER_MODE_AT_THE_READY,
	},
};

#define SIZE_ENC_S_CTRL_LIST ARRAY_SIZE(enc_s_ctrl_list)

static struct v4l2_queryctrl enc_g_ctrl_list[] = {
	{
		.id = V4L2_CID_MPEG_MFC51_VIDEO_FRAME_TAG,
		.name = "Frame Tag",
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
		.id = V4L2_CID_MPEG_VIDEO_PRIORITY,
		.name = "priority",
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

/* kernel/kernel-6.12/include/uapi/linux/v4l2-controls.h */
	{
		.id = V4L2_CID_MPEG_VIDEO_AVERAGE_QP,
		.name = "Frames average QP",
		.minimum = 0,
		.maximum = 63,
	},
};

#define SIZE_ENC_G_CTRL_LIST ARRAY_SIZE(enc_g_ctrl_list)

#endif /* __APV_V4L2_ENC_H */

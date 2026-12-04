/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/apv_v4l2.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_V4L2_H
#define __APV_V4L2_H __FILE__

#include "interface/apv_ctx.h"
#include "base/apv_utils.h"
#include "helper/apv_debug.h"

#define fh_to_apv_ctx(x) container_of(x, apv_ctx, fh)

static apv_fmt fmt_list[] = {
	{
		.name = "NV16M P210 10bit",
		.fourcc = V4L2_PIX_FMT_NV16M_P210,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422,
		.num_planes = 2,
		.num_memblks = 2,
	},
	{
		.name = "NV61M P210 10bit",
		.fourcc = V4L2_PIX_FMT_NV61M_P210,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422,
		.num_planes = 2,
		.num_memblks = 2,
	},
	{
		.name = "NV16N P210 10bit single",
		.fourcc = V4L2_PIX_FMT_NV16N_P210,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422,
		.num_planes = 2,
		.num_memblks = 1,
	},
	{
		.name = "NV61N P210 10bit single",
		.fourcc = V4L2_PIX_FMT_NV61N_P210,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422,
		.num_planes = 2,
		.num_memblks = 1,
	},
	{
		.name = "NV16N P210 10bit SBWC single",
		.fourcc = V4L2_PIX_FMT_NV16N_P210_SBWC,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422 | APV_FMT_SBWC,
		.num_planes = 2,
		.num_memblks = 1,
	},
	{
		.name = "NV61N P210 10bit SBWC single",
		.fourcc = V4L2_PIX_FMT_NV61N_P210_SBWC,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422 | APV_FMT_SBWC,
		.num_planes = 2,
		.num_memblks = 1,
	},
	{
		.name = "NV16N P210 10bit SBWC64 single",
		.fourcc = V4L2_PIX_FMT_NV16N_P210_SBWC_64,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422 | APV_FMT_SBWC,
		.num_planes = 2,
		.num_memblks = 1,
	},
	{
		.name = "NV61N P210 10bit SBWC64 single",
		.fourcc = V4L2_PIX_FMT_NV61N_P210_SBWC_64,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422 | APV_FMT_SBWC,
		.num_planes = 2,
		.num_memblks = 1,
	},
	{
		.name = "NV61N P210 10bit SBWC256 single",
		.fourcc = V4L2_PIX_FMT_NV61N_P210_SBWC_256,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422 | APV_FMT_SBWC,
		.num_planes = 2,
		.num_memblks = 1,
	},
	{
		.name = "NV16N P210 10bit SBWC256 single",
		.fourcc = V4L2_PIX_FMT_NV16N_P210_SBWC_256,
		.type = APV_FMT_FRAME | APV_FMT_10BIT | APV_FMT_422 | APV_FMT_SBWC,
		.num_planes = 2,
		.num_memblks = 1,
	},
	{
		.name = "APV Encoded Stream",
		.fourcc = V4L2_PIX_FMT_APV,
		.type = APV_FMT_STREAM,
		.num_planes = 1,
		.num_memblks = 1,
	},
};

#define SIZE_FMT_LIST ARRAY_SIZE(fmt_list)


static inline apv_fmt *__apv_v4l2_find_format(unsigned int fourcc)
{
	int i;
	apv_fmt *fmt = NULL;

	apv_debug_enter();

	for (i = 0; i < SIZE_FMT_LIST; i++) {
		if (fmt_list[i].fourcc == fourcc) {
			fmt = &fmt_list[i];
			break;
		}
	}

	apv_debug_leave();
	return fmt;
}

static inline int __apv_v4l2_enum_fmt(struct v4l2_fmtdesc *f, unsigned int type, unsigned long j)
{
	apv_fmt *fmt;
	unsigned long i = 0;

	apv_debug_enter();

	for (i = 0; i < SIZE_FMT_LIST; ++i) {
		if (!(fmt_list[i].type & type))
			continue;

		if (j == f->index) {
			fmt = &fmt_list[i];
			strscpy(f->description, fmt->name, sizeof(f->description));
			f->pixelformat = fmt->fourcc;

			apv_debug_leave();
			return 0;
		}

		++j;
	}

	apv_debug_leave();
	return -EINVAL;
}


static struct v4l2_queryctrl hdr_ctrl_list[] = {
	{
		.id = V4L2_CID_MPEG_VIDEO_SEI_MAX_PIC_AVERAGE_LIGHT,
		.name = "Max pic average light",
		.minimum = 0,
		.maximum = 0xFFFF,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_SEI_MAX_CONTENT_LIGHT,
		.name = "Max content light",
		.minimum = 0,
		.maximum = 0xFFFF,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_SEI_MAX_DISPLAY_LUMINANCE,
		.name = "Max display luminance",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_SEI_MIN_DISPLAY_LUMINANCE,
		.name = "Min display luminance",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_MATRIX_COEFFICIENTS,
		.name = "Matrix coefficients",
		.minimum = 0,
		.maximum = 10,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_SEI_WHITE_POINT,
		.name = "White point",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_SEI_DISPLAY_PRIMARIES_0,
		.name = "Display primaries 0",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_SEI_DISPLAY_PRIMARIES_1,
		.name = "Display primaries 1",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_SEI_DISPLAY_PRIMARIES_2,
		.name = "Display primaries 2",
		.minimum = INT_MIN,
		.maximum = INT_MAX,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_FULL_RANGE_FLAG,
		.name = "Color range",
		.minimum = 0,
		.maximum = 1,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_COLOUR_PRIMARIES,
		.name = "Colour primaries",
		.minimum = 0,
		.maximum = 22,
	},
	{
		.id = V4L2_CID_MPEG_VIDEO_TRANSFER_CHARACTERISTICS,
		.name = "Transfer characteristics",
		.minimum = 0,
		.maximum = 18,
	},
};

#define SIZE_HDR_CTRL_LIST ARRAY_SIZE(hdr_ctrl_list)


static inline struct v4l2_queryctrl *__apv_v4l2_get_ctrl(struct v4l2_queryctrl *ctrl_list,
	unsigned int size, int id)
{
	int i;

	apv_debug_enter();

	for (i = 0; i < size; ++i) {
		if (id == ctrl_list[i].id) {
			apv_debug_leave();
			return &ctrl_list[i];
		}
	}

	apv_debug_leave();
	return NULL;
}

static inline int __apv_v4l2_check_s_ctrl(apv_ctx *ctx, struct v4l2_control *ctrl,
	struct v4l2_queryctrl *(*get_s_ctrl)(int))
{
	struct v4l2_queryctrl *c;

	apv_debug_enter();

	c = get_s_ctrl(ctrl->id);
	if (!c) {
		apv_err_ctx("[CTRLS] not supported CID (%#x)\n", ctrl->id);
		apv_debug_leave();
		return -EINVAL;
	}

	if (ctrl->value < c->minimum || ctrl->value > c->maximum) {
		apv_err_ctx("[CTRLS][%s] id: %#x, invalid value (%d)\n", c->name, ctrl->id, ctrl->value);
		apv_debug_leave();
		return -ERANGE;
	}

	apv_debug_ctx(2, "[CTRLS][%s] id: %#x, value: %d (%#x)\n",
		c->name, ctrl->id, ctrl->value, ctrl->value);

	apv_debug_leave();
	return 0;
}

static inline int __apv_v4l2_reqbufs(struct file *file, void *priv, struct v4l2_requestbuffers *reqbufs,
	int (*ready_reqbufs)(apv_ctx *, apv_queue_position))
{
	int ret = 0;
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);

	apv_debug_enter();

	if (reqbufs->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		ret = ready_reqbufs(ctx, QUEUE_SRC);
	} else if (reqbufs->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		ret = ready_reqbufs(ctx, QUEUE_DST);
	}

	if (ret != 0) {
		apv_debug_leave();
		return -EINVAL;
	}

	if (reqbufs->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE\n");
		ret = apv_queue_reqbufs(&ctx->srcq, reqbufs);
	} else if (reqbufs->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE\n");
		ret = apv_queue_reqbufs(&ctx->dstq, reqbufs);
	}

	apv_debug_leave();
	return ret;
}

static inline int __apv_v4l2_querybuf(struct file *file, void *priv, struct v4l2_buffer *buf)
{
	int ret = 0;
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);

	apv_debug_enter();

	if (buf->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		ret = vb2_querybuf(apv_queue_get_vb2_queue(&ctx->srcq), buf);
	} else if (buf->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		ret = vb2_querybuf(apv_queue_get_vb2_queue(&ctx->dstq), buf);
	} else {
		ret = -EINVAL;
	}

	apv_debug_leave();
	return ret;
}

static inline int __apv_v4l2_streamoff(struct file *file, void *priv, enum v4l2_buf_type type)
{
	int ret = -EINVAL;
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);
	apv_accessor *accessor = (apv_accessor *)ctx;

	apv_debug_enter();

	if (type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE\n");
		ret = vb2_streamoff(apv_queue_get_vb2_queue(&ctx->srcq), type);
	} else if (type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE\n");
		ret = vb2_streamoff(apv_queue_get_vb2_queue(&ctx->dstq), type);
		if (!ret)
			apv_qm_off(accessor->qos_manager, ctx->ctx_id);
	} else {
		apv_err_ctx("unknown v4l2 buffer type\n");
	}

	apv_debug_leave();
	return ret;
}

static inline int __apv_v4l2_g_ext_ctrls(struct file *file, void *priv, struct v4l2_ext_controls *f,
	apv_platdata *pdata, int (*get_ctrl_val)(apv_ctx *, struct v4l2_control *, apv_platdata *))
{
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);
	struct v4l2_ext_control *ext_ctrl;
	struct v4l2_control ctrl;
	int i;
	int ret = 0;

	apv_debug_enter();

	if (f->which != V4L2_CTRL_CLASS_CODEC) {
		apv_debug_leave();
		return -EINVAL;
	}

	for (i = 0; i < f->count; i++) {
		ext_ctrl = (f->controls + i);

		ctrl.id = ext_ctrl->id;

		ret = get_ctrl_val(ctx, &ctrl, pdata);
		if (ret == 0) {
			ext_ctrl->value = ctrl.value;
		} else {
			f->error_idx = i;
			break;
		}
		apv_debug_ctx(2, "[CTRLS][%d] id: %#x, value: %d\n", i, ext_ctrl->id, ext_ctrl->value);
	}

	apv_debug_leave();
	return ret;
}

const struct v4l2_ioctl_ops *apv_get_dec_v4l2_ioctl_ops(void);
const struct v4l2_ioctl_ops *apv_get_enc_v4l2_ioctl_ops(void);

#endif /* __APV_V4L2_H */

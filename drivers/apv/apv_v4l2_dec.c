// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/apv_v4l2_dec.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_v4l2.h"
#include "apv_v4l2_dec.h"
#include "apv_dev.h"

#include "interface/apv_ctx_dec.h"
#include "base/apv_regs.h"
#include "helper/apv_qos_manager.h"

#define MAX_FRAME_SIZE (2*1024*1024)

static apv_fmt *__apv_v4l2_dec_find_format(apv_ctx *ctx, unsigned int fourcc)
{
	apv_fmt *fmt = NULL;

	apv_debug_enter();

	fmt = __apv_v4l2_find_format(fourcc);
	if (fmt != NULL) {
		apv_debug_leave();
		return fmt;
	}

	if (!fmt)
		apv_err_ctx("Unsupported format: 0x%x\n", fourcc);

	apv_debug_ctx(3, "fourcc: %s\n", (fmt)? fmt->name:"unknown");

	apv_debug_leave();
	return fmt;
}

static int __apv_v4l2_dec_enum_fmt(struct v4l2_fmtdesc *f, unsigned int type)
{
	int ret;

	apv_debug_enter();

	ret = __apv_v4l2_enum_fmt(f, type, 0);
	if (ret == 0) {
		apv_debug_leave();
		return 0;
	}

	apv_debug_leave();
	return -EINVAL;
}

static struct v4l2_queryctrl *__apv_v4l2_dec_get_s_ctrl(int id)
{
	int i;

	apv_debug_enter();

	for (i = 0; i < SIZE_DEC_S_CTRL_LIST; ++i) {
		if (id == dec_s_ctrl_list[i].id) {
			apv_debug_leave();
			return &dec_s_ctrl_list[i];
		}
	}

	apv_debug_leave();
	return NULL;
}

static int __apv_v4l2_dec_check_s_ctrl(apv_ctx_dec *ctx_dec, struct v4l2_control *ctrl)
{
	int ret = 0;

	apv_debug_enter();

	ret = __apv_v4l2_check_s_ctrl((apv_ctx *)ctx_dec, ctrl, __apv_v4l2_dec_get_s_ctrl);

	apv_debug_leave();
	return ret;
}

static struct v4l2_queryctrl *__apv_v4l2_dec_get_g_ctrl(int id)
{
	struct v4l2_queryctrl *ret;
	int i;

	apv_debug_enter();

	for (i = 0; i < SIZE_DEC_G_CTRL_LIST; ++i) {
		if (id == dec_g_ctrl_list[i].id) {
			apv_debug_leave();
			return &dec_g_ctrl_list[i];
		}
	}

	ret = __apv_v4l2_get_ctrl(hdr_ctrl_list, SIZE_HDR_CTRL_LIST, id);
	if (ret != NULL) {
		apv_debug_leave();
		return ret;
	}

	apv_debug_leave();
	return NULL;
}

static int __apv_v4l2_dec_check_g_ctrl(apv_ctx *ctx, struct v4l2_control *ctrl)
{
	struct v4l2_queryctrl *c;

	apv_debug_enter();

	c = __apv_v4l2_dec_get_g_ctrl(ctrl->id);
	if (!c) {
		apv_err_ctx("[CTRLS] not supported CID (%#x)\n", ctrl->id);
		apv_debug_leave();
		return -EINVAL;
	}

	apv_debug_ctx(6, "[CTRLS][%s] id: %#x\n", c->name, ctrl->id);

	apv_debug_leave();
	return 0;
}

/* Query capabilities of the device */
static int apv_v4l2_dec_querycap(struct file *file, void *priv, struct v4l2_capability *cap)
{
	apv_debug_enter();

	strncpy(cap->driver, "APV", sizeof(cap->driver) - 1);
	strncpy(cap->card, "decoder", sizeof(cap->card) - 1);

	apv_debug_leave();
	return 0;
}

static void __apv_v4l2_dec_update_pix_format(apv_ctx *ctx, struct v4l2_format *f)
{
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	struct v4l2_pix_format_mplane *pix_fmt_mp = &f->fmt.pix_mp;
	apv_img_info *img_info = &ctx_dec->dst_img_info;
	int i;

	apv_debug_enter();

	pix_fmt_mp->width = apv_img_info_get_width(img_info);
	pix_fmt_mp->height = apv_img_info_get_height(img_info);
	pix_fmt_mp->num_planes = apv_queue_get_num_memblks(&ctx->dstq);
	pix_fmt_mp->pixelformat = apv_queue_get_fourcc(&ctx->dstq);
	pix_fmt_mp->field = V4L2_FIELD_NONE;

	for (i = 0; i < apv_queue_get_num_memblks(&ctx->dstq); i++) {
		pix_fmt_mp->plane_fmt[i].bytesperline = apv_img_info_get_stride(img_info, i);
		if (apv_queue_get_num_memblks(&ctx->dstq) == 1) {
			pix_fmt_mp->plane_fmt[i].sizeimage = apv_img_info_get_total_plane_size(img_info);
		} else {
			pix_fmt_mp->plane_fmt[i].sizeimage = apv_img_info_get_size(img_info, i);
			if (apv_img_info_get_is_sbwc(img_info)) {
				pix_fmt_mp->plane_fmt[i].sizeimage += apv_img_info_get_header_size(img_info, i);
			}
		}
	}

	apv_debug_leave();
}

static int apv_v4l2_dec_enum_fmt_vid_out_mplane(struct file *file, void *priv, struct v4l2_fmtdesc *f)
{
	return __apv_v4l2_dec_enum_fmt(f, APV_FMT_STREAM);
}

static int apv_v4l2_dec_enum_fmt_vid_cap_mplane(struct file *file, void *priv, struct v4l2_fmtdesc *f)
{
	return __apv_v4l2_dec_enum_fmt(f, APV_FMT_FRAME);
}

/* Get format */
static int apv_v4l2_dec_g_fmt_vid_out_mplane(struct file *file, void *priv, struct v4l2_format *f)
{
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	struct v4l2_pix_format_mplane *pix_fmt_mp = &f->fmt.pix_mp;

	apv_debug_enter();

	pix_fmt_mp->width = 0;
	pix_fmt_mp->height = 0;
	pix_fmt_mp->field = V4L2_FIELD_NONE;
	pix_fmt_mp->plane_fmt[0].bytesperline = apv_ctx_dec_get_src_buf_size(ctx_dec);
	pix_fmt_mp->plane_fmt[0].sizeimage = apv_ctx_dec_get_src_buf_size(ctx_dec);
	pix_fmt_mp->pixelformat = apv_queue_get_fourcc(&ctx->srcq);
	pix_fmt_mp->num_planes = apv_queue_get_num_memblks(&ctx->srcq);

	apv_debug_leave();
	return 0;
}

static int apv_v4l2_dec_g_fmt_vid_cap_mplane(struct file *file, void *priv, struct v4l2_format *f)
{
	int ret = 0;
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	apv_img_info *img_info = &ctx_dec->dst_img_info;
	apv_fmt *fmt;

	apv_debug_enter();

	if (apv_ctx_equal_state(ctx, APVINST_GOT_INST)) {
		ret = ctx_dec->wait_seq_done_b(ctx_dec);
		if (ret == -1) { /* nothing happened */
			apv_debug_leave();
			return ret;
		}
	}

	if (apv_ctx_dec_ready_g_fmt_vid_cap_mplane(ctx)) {
		if (apv_queue_need_ch_fmt(&ctx->dstq)) { /* need to change format from sbwc to nonsbwc */
			fmt = __apv_v4l2_dec_find_format(ctx, apv_queue_get_fourcc_for_new_fmt(&ctx->dstq));
			apv_debug_ctx(2, "changed to nonsbwc fmt: %s\n", (fmt)? fmt->name:"unknown");

			apv_queue_set_fmt(&ctx->dstq, fmt);
			apv_img_info_set_fmt(img_info, fmt);
			apv_qos_data_set_sbwc(&ctx->qos_data, img_info->is_sbwc);
		}

		apv_debug_ctx(2, "is_10bit = %d, is_422 = %d, is_sbwc = %d\n",
			apv_img_info_get_is_10bit(img_info), apv_img_info_get_is_422(img_info),
			apv_img_info_get_is_sbwc(img_info));
		APV_TRACE_CTX("10bit: %d, 422: %d, sbwc: %d\n",
			apv_img_info_get_is_10bit(img_info), apv_img_info_get_is_422(img_info),
			apv_img_info_get_is_sbwc(img_info));

		fmt = apv_queue_get_fmt(&ctx->dstq);

		apv_info_ctx("now format is : %s\n", (fmt)? fmt->name:"unknown");
		APV_TRACE_CTX("now format is : %s\n", (fmt)? fmt->name:"unknown");

		apv_img_info_update_stride_n_size(img_info, APV_CODEC_TYPE_DEC);
		__apv_v4l2_dec_update_pix_format(ctx, f);
	}

	if (apv_ctx_equal_state(ctx, APVINST_RES_CHANGING)) {
		apv_ctx_set_state(ctx, APVINST_RUNNABLE);
	}

	apv_debug_leave();
	return 0;
}

/* Try format */
static int apv_v4l2_dec_try_fmt(struct file *file, void *priv, struct v4l2_format *f)
{
	struct v4l2_pix_format_mplane *pix_fmt_mp = &f->fmt.pix_mp;
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);
	apv_fmt *fmt;

	apv_debug_enter();

	fmt = __apv_v4l2_dec_find_format(ctx, pix_fmt_mp->pixelformat);
	if (!fmt) {
		/* error */
		apv_debug_leave();
		return -EINVAL;
	}

	apv_debug_leave();
	return 0;
}

static int apv_v4l2_dec_s_fmt_vid_out_mplane(struct file *file, void *priv, struct v4l2_format *f)
{
	int ret = 0;
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	struct v4l2_pix_format_mplane *pix_fmt_mp = &f->fmt.pix_mp;
	apv_fmt *fmt = NULL;
	struct vb2_queue *vq = NULL;

	apv_debug_enter();

	if (apv_ctx_gt_or_e_state(ctx, APVINST_GOT_INST)) {
		apv_err_ctx("Already opened, so close first\n");
		apv_debug_leave();
		return -EINVAL;
	}

	vq = apv_queue_get_vb2_queue(&ctx->srcq);
	if (vq == NULL) {
		apv_err_ctx("vb2_queue is null\n");
		apv_debug_leave();
		return -EBUSY;
	}

	if (vq->streaming) {
		apv_err_ctx("queue is busy\n");
		apv_debug_leave();
		return -EBUSY;
	}

	fmt = __apv_v4l2_dec_find_format(ctx, pix_fmt_mp->pixelformat);
	if (!fmt) {
		apv_err_ctx("__apv_v4l2_dec_find_format returns null\n");
		apv_debug_leave();
		return -EINVAL;
	}
	apv_queue_set_fmt(&ctx->srcq, fmt);

	if ((pix_fmt_mp->width > 0) && (pix_fmt_mp->height > 0)) {
		apv_img_info_set_resolution(&ctx_dec->dst_img_info,
			pix_fmt_mp->width, pix_fmt_mp->height);
		apv_qos_data_set_frame_mb(&ctx->qos_data, pix_fmt_mp->width, pix_fmt_mp->height);
	}

	/* As this buffer will contain compressed data, the size is set
	* to the maximum size. */
	if (pix_fmt_mp->plane_fmt[0].sizeimage)
		apv_ctx_dec_set_src_buf_size(ctx_dec, pix_fmt_mp->plane_fmt[0].sizeimage);
	else
		apv_ctx_dec_set_src_buf_size(ctx_dec, MAX_FRAME_SIZE);

	pix_fmt_mp->plane_fmt[0].bytesperline = 0;

	/* Open instance */
	ctx->open_inst_b(ctx);

	apv_debug_leave();
	return ret;
}

/* Set format */
static int apv_v4l2_dec_s_fmt_vid_cap_mplane(struct file *file, void *priv, struct v4l2_format *f)
{
	int ret = 0;
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	struct v4l2_pix_format_mplane *pix_fmt_mp = &f->fmt.pix_mp;
	apv_img_info *img_info = &ctx_dec->dst_img_info;
	u32 fourcc;
	apv_fmt *fmt;
	struct vb2_queue *vq = NULL;

	apv_debug_enter();

	vq = apv_queue_get_vb2_queue(&ctx->dstq);
	if (vq == NULL) {
		apv_debug_leave();
		return -EBUSY;
	}

	if (vq->streaming) {
		apv_debug_leave();
		return -EBUSY;
	}

	fourcc = pix_fmt_mp->pixelformat;

	if (apv_is_sbwc_fourcc(fourcc) && (*g_sbwc_disable)) {
		fourcc = apv_get_nonsbwc_fourcc(fourcc);
		apv_info_ctx("Debug option is selected as non-SBWC format.\n");
		apv_info_ctx("Changed the format to non-SBWC format.\n");
	}

	fmt = __apv_v4l2_dec_find_format(ctx, fourcc);
	if (!fmt) {
		apv_debug_leave();
		return -EINVAL;
	}

	apv_queue_set_fmt(&ctx->dstq, fmt);
	apv_img_info_set_fmt(img_info, fmt);
	apv_qos_data_set_sbwc(&ctx->qos_data, img_info->is_sbwc);

	apv_debug_leave();
	return ret;
}

/* Reqeust buffers */
static int apv_v4l2_dec_reqbufs(struct file *file, void *priv, struct v4l2_requestbuffers *reqbufs)
{
	int ret = 0;

	apv_debug_enter();

	ret = __apv_v4l2_reqbufs(file, priv, reqbufs, apv_ctx_dec_ready_reqbufs);

	apv_debug_leave();
	return ret;
}

/* Query buffer */
static int apv_v4l2_dec_querybuf(struct file *file, void *priv, struct v4l2_buffer *buf)
{
	int ret = 0;

	apv_debug_enter();

	ret = __apv_v4l2_querybuf(file, priv, buf);

	apv_debug_leave();
	return ret;
}

/* Queue a buffer */
static int apv_v4l2_dec_qbuf(struct file *file, void *priv, struct v4l2_buffer *buf)
{
	int ret = 0;
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);

	apv_debug_enter();

	if (!V4L2_TYPE_IS_MULTIPLANAR(buf->type)) {
		apv_err_ctx("Invalid V4L2 Buffer for driver: type(%d)\n", buf->type);
		return -EINVAL;
	}

	if (!buf->length) {
		apv_err_ctx("multiplanar but length is zero\n");
		return -EIO;
	}

	if (buf->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE\n");
		if (buf->m.planes[0].bytesused > buf->m.planes[0].length) {
			apv_debug_leave();
			return -EIO;
		}

		/* vb2 does not allow zero bytesused */
		if (!buf->m.planes[0].bytesused) {
			buf->m.planes[0].bytesused = buf->m.planes[0].length;
			apv_debug_ctx(2, "bytesused is zero\n");
		}

		ret = vb2_qbuf(apv_queue_get_vb2_queue(&ctx->srcq), NULL, buf);
	} else {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE\n");

		ret = vb2_qbuf(apv_queue_get_vb2_queue(&ctx->dstq), NULL, buf);
	}

	apv_debug_leave();
	return ret;
}

/* Dequeue a buffer */
static int apv_v4l2_dec_dqbuf(struct file *file, void *priv, struct v4l2_buffer *buf)
{
	int ret = 0;
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	apv_dec_ref_info *dstInfo, *srcInfo;
	unsigned int *dst_sei_full, *src_sei_full;

	apv_debug_enter();

	if (buf->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE\n");
		ret = vb2_dqbuf(apv_queue_get_vb2_queue(&ctx->srcq), buf, file->f_flags & O_NONBLOCK);
	} else {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE\n");
		ret = vb2_dqbuf(apv_queue_get_vb2_queue(&ctx->dstq), buf, file->f_flags & O_NONBLOCK);

		if (buf->index >= APV_MAX_DPBS) {
			apv_debug_leave();
			return -EINVAL;
		}

		/* Memcpy from ctx_dec->ref_info to shared memory */
		if (ctx_dec->ref_info) {
			srcInfo = &ctx_dec->ref_info[buf->index];

			if (ctx_dec->sh_handle_dpb.vaddr != NULL) {
				dstInfo = (apv_dec_ref_info *)
					ctx_dec->sh_handle_dpb.vaddr + buf->index;
				memcpy(dstInfo, srcInfo, sizeof(struct apv_dec_ref_info));
				dstInfo->index = buf->index;
			}
		}

		/* Memcpy from ctx_dec->hdr10_plus_full to shared memory */
		if (ctx_dec->sh_handle_hdr.vaddr && ctx_dec->hdr10_plus_full) {
			src_sei_full = HDR10_PLUS_ADDR(ctx_dec->hdr10_plus_full, buf->index);
			dst_sei_full = HDR10_PLUS_ADDR(ctx_dec->sh_handle_hdr.vaddr, buf->index);
			memcpy(dst_sei_full, src_sei_full, APV_HDR10_PLUS_DATA_SIZE);
		}
	}

	apv_debug_leave();
	return ret;
}

/* Stream on */
static int apv_v4l2_dec_streamon(struct file *file, void *priv, enum v4l2_buf_type type)
{
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);
	apv_accessor *accessor = (apv_accessor *)ctx;
	int ret = -EINVAL;;

	apv_debug_enter();

	if (type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE\n");
		ret = vb2_streamon(apv_queue_get_vb2_queue(&ctx->srcq), type);
	} else if (type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE\n");
		ret = vb2_streamon(apv_queue_get_vb2_queue(&ctx->dstq), type);
		if (!ret) {
			apv_qm_data_update_priority(accessor->qos_manager, &ctx->qos_data, 0);
			apv_qm_data_update_ctx_mb(accessor->qos_manager, &ctx->qos_data);
			apv_qm_on(accessor->qos_manager, &ctx->qos_data, ctx->ctx_id);
		}
	} else {
		apv_err_ctx("unknown v4l2 buffer type\n");
	}

	apv_debug_leave();
	return ret;
}

/* Stream off, which equals to a pause */
static int apv_v4l2_dec_streamoff(struct file *file, void *priv, enum v4l2_buf_type type)
{
	int ret = -EINVAL;

	apv_debug_enter();

	ret = __apv_v4l2_streamoff(file, priv, type);

	apv_debug_leave();
	return ret;
}

/* Query a ctrl */
static int apv_v4l2_dec_queryctrl(struct file *file, void *priv, struct v4l2_queryctrl *qc)
{
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);
	struct v4l2_queryctrl *c;

	apv_debug_enter();

	c = __apv_v4l2_dec_get_s_ctrl(qc->id);
	if (!c) {
		apv_debug_ctx(6, "[CTRLS] not supported CID (%#x)\n", qc->id);
		apv_debug_leave();
		return -EINVAL;
	}
	*qc = *c;

	apv_debug_leave();
	return 0;
}

/* Get a ctrl */
static int apv_v4l2_dec_g_ctrl(struct file *file, void *priv, struct v4l2_control *ctrl)
{
	apv_dev *dev = video_drvdata(file);
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);
	int ret = 0;

	apv_debug_enter();

	apv_debug_ctx(6, "[CTRLS] id: %#x\n", ctrl->id);
	ret = __apv_v4l2_dec_check_g_ctrl(ctx, ctrl);
	if (ret != 0) {
		apv_err_ctx("[CTRLS] not supported CID (%#x)\n", ctrl->id);
		apv_debug_leave();
		return ret;
	}

	ret = apv_ctx_dec_get_ctrl_val(ctx, ctrl, dev->pdata);

	apv_debug_ctx(2, "[CTRLS] id: %#x, value: %d\n", ctrl->id, ctrl->value);
	apv_debug_leave();
	return ret;
}

/* Set a ctrl */
static int apv_v4l2_dec_s_ctrl(struct file *file, void *priv, struct v4l2_control *ctrl)
{
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	int ret = 0;

	apv_debug_enter();

	apv_debug_ctx(2, "[CTRLS] id: %#x, value: %d\n", ctrl->id, ctrl->value);
	ret = __apv_v4l2_dec_check_s_ctrl(ctx_dec, ctrl);
	if (ret) {
		apv_err_ctx("[CTRLS] id: %#x, value: %d, reason: %d\n", ctrl->id, ctrl->value, ret);
		apv_debug_leave();
		return ret;
	}

	ret = apv_ctx_dec_set_ctrl_val(ctx, ctrl);

	apv_debug_leave();
	return ret;
}

static int apv_v4l2_dec_g_selection(struct file *file, void *priv, struct v4l2_selection *s)
{
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	apv_img_info *img_info = &ctx_dec->dst_img_info;

	apv_debug_enter();

	s->r.left = 0;
	s->r.top = 0;
	s->r.width = apv_img_info_get_width(img_info);
	s->r.height = apv_img_info_get_height(img_info);

	apv_debug_leave();
	return 0;
}

static int apv_v4l2_dec_g_ext_ctrls(struct file *file, void *priv, struct v4l2_ext_controls *f)
{
	apv_dev *dev = video_drvdata(file);
	int ret = 0;

	apv_debug_enter();

	ret = __apv_v4l2_g_ext_ctrls(file, priv, f, dev->pdata, apv_ctx_dec_get_ctrl_val);

	apv_debug_leave();
	return ret;
}

/* v4l2_ioctl_ops */
static const struct v4l2_ioctl_ops apv_dec_ioctl_ops = {
	.vidioc_querycap		= apv_v4l2_dec_querycap,
	.vidioc_enum_fmt_vid_out	= apv_v4l2_dec_enum_fmt_vid_out_mplane,
	.vidioc_enum_fmt_vid_cap	= apv_v4l2_dec_enum_fmt_vid_cap_mplane,
	.vidioc_g_fmt_vid_out_mplane	= apv_v4l2_dec_g_fmt_vid_out_mplane,
	.vidioc_g_fmt_vid_cap_mplane	= apv_v4l2_dec_g_fmt_vid_cap_mplane,
	.vidioc_try_fmt_vid_out_mplane	= apv_v4l2_dec_try_fmt,
	.vidioc_try_fmt_vid_cap_mplane	= apv_v4l2_dec_try_fmt,
	.vidioc_s_fmt_vid_out_mplane	= apv_v4l2_dec_s_fmt_vid_out_mplane,
	.vidioc_s_fmt_vid_cap_mplane	= apv_v4l2_dec_s_fmt_vid_cap_mplane,
	.vidioc_reqbufs			= apv_v4l2_dec_reqbufs,
	.vidioc_querybuf		= apv_v4l2_dec_querybuf,
	.vidioc_qbuf			= apv_v4l2_dec_qbuf,
	.vidioc_dqbuf			= apv_v4l2_dec_dqbuf,
	.vidioc_streamon		= apv_v4l2_dec_streamon,
	.vidioc_streamoff		= apv_v4l2_dec_streamoff,
	.vidioc_queryctrl		= apv_v4l2_dec_queryctrl,
	.vidioc_g_ctrl			= apv_v4l2_dec_g_ctrl,
	.vidioc_s_ctrl			= apv_v4l2_dec_s_ctrl,
	.vidioc_g_selection		= apv_v4l2_dec_g_selection,
	.vidioc_g_ext_ctrls		= apv_v4l2_dec_g_ext_ctrls,
};

const struct v4l2_ioctl_ops *apv_get_dec_v4l2_ioctl_ops(void)
{
	return &apv_dec_ioctl_ops;
}

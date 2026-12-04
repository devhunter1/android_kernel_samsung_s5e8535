/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/apv_vb2.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_VB2_H
#define __APV_VB2_H __FILE__

#include <media/videobuf2-core.h>
#include <media/videobuf2-dma-sg.h>
#include <linux/dma-direct.h>

#include "interface/apv_ctx.h"
#include "hal/apv_ctrl.h"
#include "base/apv_media.h"
#include "base/apv_queue.h"

#define vb_to_apv_buf(x) container_of(x, apv_buf, vb.vb2_buf)

static inline dma_addr_t apv_vb2_get_daddr(struct vb2_buffer *vb, unsigned int n)
{
	struct sg_table *sgt;
	dma_addr_t addr = 0;

	sgt = vb2_dma_sg_plane_desc(vb, n);
	addr = sg_dma_address(sgt->sgl);
	WARN_ON((addr == 0) || IS_ERR_VALUE(addr));

	return addr;
}

static inline void apv_vb2_buf_prepare(struct vb2_buffer *vb, bool is_stream)
{
	int i, ret;
	enum dma_data_direction dir;
	struct dma_buf *dbuf;

	dir = V4L2_TYPE_IS_OUTPUT(vb->type) ? DMA_TO_DEVICE : DMA_FROM_DEVICE;

	/* vb->num_planes: equal to the number of fd */
	for (i = 0; i < vb->num_planes; i++) {
		dbuf = vb->planes[i].dbuf;

		/* check for partial cache flush support */
		ret = -ENOTSUPP;
		if (is_stream && dbuf->ops->end_cpu_access_partial)
			ret = dma_buf_end_cpu_access_partial(dbuf, dir, vb->planes[i].data_offset,
				(vb2_get_plane_payload(vb, i) - vb->planes[i].data_offset));

		if (ret < 0)
			dma_buf_end_cpu_access(dbuf, dir);
	}
}

static inline void __apv_vb2_buf_cleanup(struct vb2_buffer *vb)
{
	apv_debug_enter();

	struct vb2_queue *vq = vb->vb2_queue;
	apv_ctx *ctx = vq->drv_priv;
	unsigned int index = vb->index;

	if (vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		ctx->pbc.c_ops->cleanup_buf_ctrls(&ctx->pbc, APV_CTRL_TYPE_SRC, index);
	} else if (vq->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		ctx->pbc.c_ops->cleanup_buf_ctrls(&ctx->pbc, APV_CTRL_TYPE_DST, index);
	}

	apv_debug_leave();
}

static inline int __apv_vb2_start_streaming(struct vb2_queue *vq, unsigned int count)
{
	apv_ctx *ctx = vq->drv_priv;
	int ret = -1;

	apv_debug_enter();

	if (vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_info_ctx("V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE (state = %d)\n", apv_ctx_get_state(ctx));
		ret = ctx->start_streaming(ctx, QUEUE_SRC);
	} else if (vq->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		apv_info_ctx("V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE (state = %d)\n", apv_ctx_get_state(ctx));
		ret = ctx->start_streaming(ctx, QUEUE_DST);
	} else {
		/* error */
	}

	apv_debug_leave();
	return ret;
}

static inline void __apv_vb2_stop_streaming(struct vb2_queue *vq)
{
	apv_ctx *ctx = vq->drv_priv;

	apv_debug_enter();

	if (vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_info_ctx("V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE (state = %d)\n", apv_ctx_get_state(ctx));
		ctx->stop_streaming(ctx, QUEUE_SRC);
		ctx->pbc.c_ops->reset_all_src_buf_ctrls(&ctx->pbc);
	} else if (vq->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		apv_info_ctx("V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE (state = %d)\n", apv_ctx_get_state(ctx));
		ctx->stop_streaming(ctx, QUEUE_DST);
		ctx->pbc.c_ops->reset_all_dst_buf_ctrls(&ctx->pbc);
	} else {
		/* error */
	}

	if (apv_ctx_equal_state(ctx, APVINST_FINISHED))
		apv_ctx_set_state(ctx, APVINST_RUNNABLE);

	apv_debug_leave();
}

static inline void __apv_vb2_dma_buf_finish(struct vb2_buffer *vb, bool is_stream)
{
	int i, ret;
	struct dma_buf *dbuf;

	if (V4L2_TYPE_IS_OUTPUT(vb->type))
		return;

	/* vb->num_planes: equal to the number of fd */
	for (i = 0; i < vb->num_planes; i++) {
		dbuf = vb->planes[i].dbuf;

		/* check to support partial cache flush */
		ret = -ENOTSUPP;
		if (is_stream && dbuf->ops->begin_cpu_access_partial)
			ret = dma_buf_begin_cpu_access_partial(dbuf, DMA_FROM_DEVICE,
					vb->planes[i].data_offset,
					(vb2_get_plane_payload(vb, i) - vb->planes[i].data_offset));

		if (ret < 0)
			dma_buf_begin_cpu_access(dbuf, DMA_FROM_DEVICE);
	}
}

static inline void apv_vb2_buf_finish(struct vb2_buffer *vb, bool is_enc)
{
	struct vb2_queue *vq = vb->vb2_queue;
	apv_ctx *ctx = vq->drv_priv;
	apv_buf *buf = vb_to_apv_buf(vb);
	unsigned int index = vb->index;

	apv_debug_enter();

	if (vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		/* Copy to src buffer flag */
		ctx->pbc.c_ops->set_buf_ctrl_val(&ctx->pbc.src_bctrls[index],
				V4L2_CID_MPEG_VIDEO_SRC_BUF_FLAG, buf->flag);
		ctx->pbc.c_ops->to_ctx_ctrls(&ctx->pbc, &ctx->pbc.src_bctrls[index], QUEUE_SRC);
	} else if (vq->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		/* Copy to dst buffer flag */
		ctx->pbc.c_ops->set_buf_ctrl_val(&ctx->pbc.dst_bctrls[index],
				V4L2_CID_MPEG_VIDEO_DST_BUF_FLAG, buf->flag);
		ctx->pbc.c_ops->to_ctx_ctrls(&ctx->pbc, &ctx->pbc.dst_bctrls[index], QUEUE_DST);
		if (is_enc == true)
			__apv_vb2_dma_buf_finish(vb, true);
		else
			__apv_vb2_dma_buf_finish(vb, false);
	}

	apv_debug_ctx(2, "DQ %s[%d], addr: 0x%08llx\n",
		vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE ? "SRC" : "DST",
		buf->vb.vb2_buf.index, buf->addr[0]);
	APV_TRACE_CTX("DQ %s[%d], addr:0x%08llx\n",
		vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE ? "SRC" : "DST",
		buf->vb.vb2_buf.index, buf->addr[0]);

	apv_debug_leave();
}

#endif /* __APV_VB2_H */

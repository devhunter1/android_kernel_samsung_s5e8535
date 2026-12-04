// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/apv_vb2_dec.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/device.h>
#include <linux/mutex.h>

#include "apv_vb2.h"
#include "apv_vb2_dec.h"

#include "interface/apv_ctx_dec.h"
#include "hal/apv_ctrl_dec.h"

static void apv_vb2_dec_lock(struct vb2_queue *vq)
{
	apv_ctx *ctx = vq->drv_priv;
	apv_debug_ctx(8, "lock: ctx->dev_mutex\n");
	mutex_lock(ctx->dev_mutex);
}

static void apv_vb2_dec_unlock(struct vb2_queue *vq)
{
	apv_ctx *ctx = vq->drv_priv;
	mutex_unlock(ctx->dev_mutex);
	apv_debug_ctx(8, "unlock: ctx->dev_mutex\n");
}

static int apv_vb2_dec_queue_setup(struct vb2_queue *vq,
				unsigned int *buf_count, unsigned int *plane_count,
				unsigned int psize[], struct device *alloc_devs[])
{
	apv_ctx *ctx = vq->drv_priv;
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	int ret = 0;
	int i;

	apv_debug_enter();

	if (vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		ret = apv_ctx_dec_ready_queue_setup(ctx, QUEUE_SRC);
	} else if (vq->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		ret = apv_ctx_dec_ready_queue_setup(ctx, QUEUE_DST);
	}

	if (ret != 0) {
		apv_debug_leave();
		return -EINVAL;
	}

	if (vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE\n");

		*plane_count = 1; /* single plane */

		if (*buf_count < 1)
			*buf_count = 1;
		if (*buf_count > APV_MAX_BUFFERS)
			*buf_count = APV_MAX_BUFFERS;

		/* need to use minimum size to prevent qbuf fail */
		psize[0] = 1;
		alloc_devs[0] = ctx->device;
	} else if (vq->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE\n");

		*plane_count = apv_queue_get_num_memblks(&ctx->dstq);

		if (*buf_count < APV_MIN_NUM_DPB)
			*buf_count = APV_MIN_NUM_DPB;
		if (*buf_count > APV_MAX_BUFFERS)
			*buf_count = APV_MAX_BUFFERS;

		if (apv_queue_get_num_memblks(&ctx->dstq) == 1) {
			psize[0] = apv_img_info_get_total_plane_size(&ctx_dec->dst_img_info);
			alloc_devs[0] = ctx->device;
		} else {
			for (i = 0; i < apv_queue_get_num_planes(&ctx->dstq); i++) {
				psize[i] = apv_img_info_get_size(&ctx_dec->dst_img_info, i);
				alloc_devs[i] = ctx->device;
			}
		}
	} else {
		apv_err_ctx("Invalid queue type: %d\n", vq->type);
		apv_debug_leave();
		return -EINVAL;
	}

	apv_debug_leave();
	return ret;
}

static int apv_vb2_dec_buf_init(struct vb2_buffer *vb)
{
	struct vb2_queue *vq = vb->vb2_queue;
	struct apv_ctx *ctx = vq->drv_priv;
	apv_buf *buf = vb_to_apv_buf(vb);
	int i = 0, ret = 0;

	apv_debug_enter();

	if (vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE\n");
		ret = apv_queue_check_vb(&ctx->srcq, vb);
		if (ret < 0) {
			apv_debug_leave();
			return ret;
		}

		buf->addr[0] = apv_vb2_get_daddr(vb, 0);
		apv_debug_ctx(3, "src plane: addr: 0x%08llx\n", buf->addr[0]);

		ret = ctx->pbc.c_ops->init_buf_ctrls(&ctx->pbc, APV_CTRL_TYPE_SRC, vb->index,
			apv_dec_src_ctrl_list, SIZE_DEC_SRC_CTRL_LIST);
		if (ret < 0)
			apv_err_ctx("Failed in init_buf_ctrls\n");
	} else if (vq->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE\n");
		ret = apv_queue_check_vb(&ctx->dstq, vb);
		if (ret < 0) {
			apv_debug_leave();
			return ret;
		}

		for (i = 0; i < apv_queue_get_num_memblks(&ctx->dstq); i++) {
			buf->addr[i] = apv_vb2_get_daddr(vb, i);
			apv_debug_ctx(3, "dst plane[%d]: addr: 0x%08llx\n", i, buf->addr[i]);
		}

		ret = ctx->pbc.c_ops->init_buf_ctrls(&ctx->pbc, APV_CTRL_TYPE_DST, vb->index,
			apv_dec_dst_ctrl_list, SIZE_DEC_DST_CTRL_LIST);
		if (ret < 0)
			apv_err_ctx("Failed in init_buf_ctrls\n");
	} else {
		apv_err_ctx("Inavlid queue type: %d\n", vq->type);
		apv_debug_leave();
		return -EINVAL;
	}

	apv_debug_leave();
	return ret;
}

static int apv_vb2_dec_buf_prepare(struct vb2_buffer *vb)
{
	struct vb2_queue *vq = vb->vb2_queue;
	apv_ctx *ctx = vq->drv_priv;
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	apv_buf *buf = vb_to_apv_buf(vb);
	unsigned int index = vb->index;
	size_t buf_size;
	int ret = 0;
	int i;

	apv_debug_enter();

	if (vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE\n");
		buf_size = vb->planes[0].dbuf->size;
		apv_debug_ctx(3, "buf_size = %zu\n", buf_size);
		apv_debug_ctx(3, "buf->vb.vb2_buf.planes[0].bytesused = %d\n",
			buf->vb.vb2_buf.planes[0].bytesused);
		if (buf_size < apv_ctx_dec_get_src_buf_size(ctx_dec)) {
			apv_debug_leave();
			return -EINVAL;
		}

		ctx->pbc.c_ops->to_buf_ctrls(&ctx->pbc, &ctx->pbc.src_bctrls[index], QUEUE_SRC);

		/* Copy src buffer flag to buf_ctrl */
		buf->flag = ctx->pbc.c_ops->get_buf_ctrl_val(&ctx->pbc.src_bctrls[index],
			V4L2_CID_MPEG_VIDEO_SRC_BUF_FLAG);

		apv_debug_ctx(2, "src buf->flag = 0x%08x\n", buf->flag);

		apv_vb2_buf_prepare(vb, true);
	} else if (vq->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE\n");

		/*
		 * During resolution change operation, buffer size might be smaller than expected.
		 * However, it should be accepted during the operation
		 * since we don't know when buffer size is changed exactly.
		 * After the operation, there must be the stream off, so there must be no problem.
		 */
		if (apv_ctx_not_equal_state(ctx, APVINST_RES_CHANGING)) {
			for (i = 0; i < apv_queue_get_num_memblks(&ctx->dstq); i++) {
				buf_size = vb->planes[i].dbuf->size;
				apv_debug_ctx(3, "buf_size = %zu\n", buf_size);
				apv_debug_ctx(3, "buf->vb.vb2_buf.planes[0].bytesused = %d\n",
					buf->vb.vb2_buf.planes[0].bytesused);
				if (buf_size < apv_img_info_get_size(&ctx_dec->dst_img_info, i)) {
					apv_debug_leave();
					return -EINVAL;
				}
			}
		}

		ctx->pbc.c_ops->to_buf_ctrls(&ctx->pbc, &ctx->pbc.dst_bctrls[index], QUEUE_DST);

		buf->flag = ctx->pbc.c_ops->get_buf_ctrl_val(&ctx->pbc.dst_bctrls[index],
			V4L2_CID_MPEG_VIDEO_DST_BUF_FLAG);

		apv_vb2_buf_prepare(vb, false);
		apv_debug_ctx(2, "dst buf->flag = 0x%08x\n", buf->flag);
	} else {
		apv_err_ctx("Inavlid queue type: %d\n", vq->type);
		apv_debug_leave();
		return -EINVAL;
	}

	apv_debug_leave();
	return ret;
}

static void apv_vb2_dec_buf_finish(struct vb2_buffer *vb)
{
	apv_debug_enter();

	apv_vb2_buf_finish(vb, false);

	apv_debug_leave();
}

static void apv_vb2_dec_buf_cleanup(struct vb2_buffer *vb)
{
	apv_debug_enter();

	__apv_vb2_buf_cleanup(vb);

	apv_debug_leave();
}

static int apv_vb2_dec_start_streaming(struct vb2_queue *vq, unsigned int count)
{
	apv_ctx *ctx = vq->drv_priv;
	int ret = -1;

	apv_debug_enter();

	if (apv_ctx_equal_state(ctx, APVINST_FREE)) {
		apv_err_ctx("ctx is free.\n");
		return ret;
	}

	ret = __apv_vb2_start_streaming(vq, count);

	apv_debug_leave();
	return ret;
}

static void apv_vb2_dec_stop_streaming(struct vb2_queue *vq)
{
	apv_ctx *ctx = vq->drv_priv;

	apv_debug_enter();

	if (apv_ctx_equal_state(ctx, APVINST_FREE)) {
		apv_err_ctx("ctx is free.\n");
		return;
	}

	__apv_vb2_stop_streaming(vq);

	apv_debug_leave();
}

static void apv_vb2_dec_buf_queue(struct vb2_buffer *vb)
{
	struct vb2_queue *vq = vb->vb2_queue;
	apv_ctx *ctx = vq->drv_priv;
	apv_buf *buf = vb_to_apv_buf(vb);

	apv_debug_enter();

	if (vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE\n");

		if (vb->memory == V4L2_MEMORY_DMABUF) {
			apv_debug_ctx(3, "vb->memory == V4L2_MEMORY_DMABUF, getting vir_addr\n");
			buf->vir_addr[0] = vb2_plane_vaddr(vb, 0);
			if (buf->vir_addr[0]) {
				apv_debug_print_strm(6, buf->vir_addr[0]);
			} else {
				apv_debug_ctx(3, "buf->vir_addr[0] = NULL\n");
			}
		} else {
			apv_debug_ctx(3, "vb->memory != V4L2_MEMORY_DMABUF, NOT getting vir_addr\n");
		}

		ctx->qbuf(ctx, QUEUE_SRC, buf);
		apv_debug_ctx(3, "After ctx->qbuf(ctx, QUEUE_SRC, buf);\n");
	} else if (vq->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		apv_debug_ctx(3, "V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE\n");
		ctx->qbuf(ctx, QUEUE_DST, buf);
		apv_debug_ctx(3, "After ctx->qbuf(ctx, QUEUE_DST, buf);\n");
	} else {
		/* error */
	}

	apv_debug_leave();
}

struct vb2_ops apv_dec_qops = {
	.wait_finish		= apv_vb2_dec_lock,
	.wait_prepare		= apv_vb2_dec_unlock,
	.queue_setup		= apv_vb2_dec_queue_setup,
	.buf_init		= apv_vb2_dec_buf_init,
	.buf_prepare		= apv_vb2_dec_buf_prepare,
	.buf_finish		= apv_vb2_dec_buf_finish,
	.buf_cleanup		= apv_vb2_dec_buf_cleanup,
	.start_streaming	= apv_vb2_dec_start_streaming,
	.stop_streaming		= apv_vb2_dec_stop_streaming,
	.buf_queue		= apv_vb2_dec_buf_queue,
};

const struct vb2_ops *apv_get_vb2_dec_ops(void)
{
	return &apv_dec_qops;
}

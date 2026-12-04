// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/apv_vb2_enc.c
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
#include "apv_vb2_enc.h"

#include "interface/apv_ctx_enc.h"
#include "hal/apv_ctrl_enc.h"

static void apv_vb2_enc_lock(struct vb2_queue *vq)
{
	apv_ctx *ctx = vq->drv_priv;
	apv_debug_ctx(8, "lock: ctx->dev_mutex\n");
	mutex_lock(ctx->dev_mutex);
}

static void apv_vb2_enc_unlock(struct vb2_queue *vq)
{
	apv_ctx *ctx = vq->drv_priv;
	mutex_unlock(ctx->dev_mutex);
	apv_debug_ctx(8, "unlock: ctx->dev_mutex\n");
}

static int apv_vb2_enc_queue_setup(struct vb2_queue *vq,
				unsigned int *buf_count, unsigned int *plane_count,
				unsigned int psize[], struct device *alloc_devs[])
{
	apv_ctx *ctx = vq->drv_priv;
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;
	int ret = 0;
	int i;

	apv_debug_enter();

	if (vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		ret = apv_ctx_enc_ready_queue_setup(ctx, QUEUE_SRC);
	} else if (vq->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		ret = apv_ctx_enc_ready_queue_setup(ctx, QUEUE_DST);
	}

	if (ret != 0) {
		apv_debug_leave();
		return -EINVAL;
	}

	if (vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE\n");

		if (apv_queue_is_fmt_set(&ctx->srcq))
			*plane_count = apv_queue_get_num_memblks(&ctx->srcq);
		else
			*plane_count = APV_ENC_OUT_PLANE_COUNT;

		if (*buf_count < 1)
			*buf_count = 1;
		if (*buf_count > APV_MAX_BUFFERS)
			*buf_count = APV_MAX_BUFFERS;

		/* need to use minimum size to prevent qbuf fail */
		if (*plane_count == 1) {
			psize[0] = 1;
			alloc_devs[0] = ctx->device;
		} else {
			for (i = 0; i < *plane_count; i++) {
				psize[i] = 1;
				alloc_devs[i] = ctx->device;
			}
		}
	} else if (vq->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE\n");
		if (apv_queue_is_fmt_set(&ctx->dstq))
			*plane_count = apv_queue_get_num_memblks(&ctx->dstq);
		else
			*plane_count = APV_ENC_CAP_PLANE_COUNT;

		if (*buf_count < 1)
			*buf_count = 1;
		if (*buf_count > APV_MAX_BUFFERS)
			*buf_count = APV_MAX_BUFFERS;

		psize[0] = apv_ctx_enc_get_dst_buf_size(ctx_enc);
		alloc_devs[0] = ctx->device;

		vq->dma_dir = DMA_BIDIRECTIONAL;
	} else {
		apv_err_ctx("Invalid queue type: %d\n", vq->type);
		apv_debug_leave();
		return -EINVAL;
	}

	apv_debug_ctx(3, "buf_count: %d, plane_count: %d, type: %#x\n", *buf_count, *plane_count, vq->type);

	for (i = 0; i < *plane_count; i++)
		apv_debug_ctx(3, "plane[%d] size: %d\n", i, psize[i]);

	apv_debug_leave();
	return ret;
}

static int apv_vb2_enc_buf_init(struct vb2_buffer *vb)
{
	struct vb2_queue *vq = vb->vb2_queue;
	struct apv_ctx *ctx = vq->drv_priv;
	int ret = 0;

	apv_debug_enter();

	if (vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE\n");
		ret = apv_queue_check_vb(&ctx->srcq, vb);
		if (ret < 0) {
			apv_debug_leave();
			return ret;
		}

		ret = ctx->pbc.c_ops->init_buf_ctrls(&ctx->pbc, APV_CTRL_TYPE_SRC, vb->index,
			apv_enc_src_ctrl_list, SIZE_ENC_SRC_CTRL_LIST);
		if (ret < 0)
			apv_err_ctx("Failed in init_buf_ctrls\n");
	} else if (vq->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE\n");
		ret = apv_queue_check_vb(&ctx->dstq, vb);
		if (ret < 0) {
			apv_debug_leave();
			return ret;
		}

		ret = ctx->pbc.c_ops->init_buf_ctrls(&ctx->pbc, APV_CTRL_TYPE_DST, vb->index,
			apv_enc_dst_ctrl_list, SIZE_ENC_DST_CTRL_LIST);
		if (ret < 0)
			apv_err_ctx("Failed in init_buf_ctrls\n");
	} else  {
		apv_err_ctx("Inavlid queue type: %d\n", vq->type);
		apv_debug_leave();
		return -EINVAL;
	}

	apv_debug_leave();
	return ret;
}

static int apv_vb2_enc_buf_prepare(struct vb2_buffer *vb)
{
	struct vb2_queue *vq = vb->vb2_queue;
	apv_ctx *ctx = vq->drv_priv;
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;
	apv_img_info *src_img_info = &ctx_enc->src_img_info;
	apv_buf *buf = vb_to_apv_buf(vb);
	unsigned int index = vb->index;
	size_t buf_size;
	int ret = 0;
	int i, mem_get_count = 0;
	struct dma_buf *bufcon_dmabuf[APV_MAX_PLANES];
	dma_addr_t start_raw;
	unsigned int calc_size = 0;

	apv_debug_enter();

	if (vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE\n");
		if (apv_queue_get_num_memblks(&ctx->srcq) == 1) {
			buf_size = vb->planes[0].dbuf->size;
			calc_size = apv_img_info_get_total_plane_size(&ctx_enc->src_img_info);
			apv_debug_ctx(3, "[FRAME] single plane vb size: %lu, calc size: %d\n",
				buf_size, calc_size);
			if (buf_size < calc_size) {
				apv_err_ctx("[FRAME] single plane size(%lu) is smaller than (%d)\n",
					buf_size, calc_size);
				apv_debug_leave();
				return -EINVAL;
			}
		} else {
			for (i = 0; i < apv_queue_get_num_memblks(&ctx->srcq); i++) {
				buf_size = vb->planes[i].dbuf->size;
				calc_size = apv_img_info_get_size(&ctx_enc->src_img_info, i);
				apv_debug_ctx(3, "[FRAME] plane[%d] vb size: %lu, calc size: %d\n",
					i, buf_size, calc_size);
				if (buf_size < calc_size) {
					apv_err_ctx("[FRAME] plane[%d] size(%lu) is smaller than (%d)\n",
						i, buf_size, calc_size);
					apv_debug_leave();
					return -EINVAL;
				}
			}
		}

		for (i = 0; i < apv_queue_get_num_memblks(&ctx->srcq); i++) {
			bufcon_dmabuf[i] = dma_buf_get(vb->planes[i].m.fd);
			if (IS_ERR(bufcon_dmabuf[i])) {
				apv_err_ctx("failed to get bufcon dmabuf\n");
				goto err_mem_put;
			}

			mem_get_count++;

			dma_buf_put(bufcon_dmabuf[i]);
			start_raw = apv_vb2_get_daddr(vb, 0);
			if (start_raw == 0) {
				apv_err_ctx("Plane mem not allocated\n");
				apv_debug_leave();
				return -ENOMEM;
			}

			buf->addr[i] = apv_vb2_get_daddr(vb, i);
		}
		if (apv_queue_get_num_memblks(&ctx->srcq) == 1) {
			/* If memblks is 1, driver calculate and store the address of second plane itself. */
			buf->addr[1] = buf->addr[0] + apv_img_info_get_size(src_img_info, 0) +
					apv_img_info_get_header_size(src_img_info, 0);
		}

		ctx->pbc.c_ops->to_buf_ctrls(&ctx->pbc, &ctx->pbc.src_bctrls[index], QUEUE_SRC);

		/* Copy src buffer flag to buf_ctrl */
		buf->flag = ctx->pbc.c_ops->get_buf_ctrl_val(&ctx->pbc.src_bctrls[index],
			V4L2_CID_MPEG_VIDEO_SRC_BUF_FLAG);

		apv_debug_ctx(2, "src buf->flag = 0x%08x\n", buf->flag);
	} else if (vq->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE\n");
		buf_size = vb->planes[0].dbuf->size;
		apv_debug_ctx(3, "[STREAM] vb size: %lu, calc size: %u\n", buf_size, apv_ctx_enc_get_dst_buf_size(ctx_enc));
		if (buf_size < apv_ctx_enc_get_dst_buf_size(ctx_enc)) {
			apv_err_ctx("[STREAM] size(%lu) is smaller than (%d)\n", buf_size, apv_ctx_enc_get_dst_buf_size(ctx_enc));
			apv_debug_leave();
			return -EINVAL;
		}

		buf->addr[0] = apv_vb2_get_daddr(vb, 0);

		ctx->pbc.c_ops->to_buf_ctrls(&ctx->pbc, &ctx->pbc.dst_bctrls[index], QUEUE_DST);

		buf->flag = ctx->pbc.c_ops->get_buf_ctrl_val(&ctx->pbc.dst_bctrls[index],
			V4L2_CID_MPEG_VIDEO_DST_BUF_FLAG);

		apv_debug_ctx(2, "dst buf->flag = 0x%08x\n", buf->flag);
	} else {
		apv_err_ctx("Inavlid queue type: %d\n", vq->type);
		apv_debug_leave();
		return -EINVAL;
	}

	apv_vb2_buf_prepare(vb, false);

	apv_debug_leave();
	return ret;

err_mem_put:
	for (i = 0; i < mem_get_count; i++)
		dma_buf_put(bufcon_dmabuf[i]);

	apv_debug_leave();
	return -ENOMEM;
}

static void apv_vb2_enc_buf_finish(struct vb2_buffer *vb)
{
	apv_debug_enter();

	apv_vb2_buf_finish(vb, true);

	apv_debug_leave();
}

static void apv_vb2_enc_buf_cleanup(struct vb2_buffer *vb)
{
	apv_debug_enter();

	__apv_vb2_buf_cleanup(vb);

	apv_debug_leave();
}

static int apv_vb2_enc_start_streaming(struct vb2_queue *vq, unsigned int count)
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

static void apv_vb2_enc_stop_streaming(struct vb2_queue *vq)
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

static void apv_vb2_enc_buf_queue(struct vb2_buffer *vb)
{
	struct vb2_queue *vq = vb->vb2_queue;
	apv_ctx *ctx = vq->drv_priv;
	apv_buf *buf = vb_to_apv_buf(vb);
	unsigned int strm_buf_size;

	apv_debug_enter();

	if (vq->type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE\n");
		ctx->qbuf(ctx, QUEUE_SRC, buf);
		apv_debug_ctx(3, "After ctx->qbuf(ctx, QUEUE_SRC, buf);\n");
	} else if (vq->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
		apv_debug_ctx(2, "V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE\n");

		if (vb->memory == V4L2_MEMORY_DMABUF) {
			apv_debug_ctx(3, "vb->memory == V4L2_MEMORY_DMABUF, getting vir_addr\n");
			buf->vir_addr[0] = vb2_plane_vaddr(vb, 0);
			strm_buf_size = vb->planes[0].dbuf->size;

			apv_debug_ctx(2, "[CPB] dst index: %d, addr[0]: 0x%08llx, buf->vir_addr[0]: 0x%08lx\n",
				buf->vb.vb2_buf.index, buf->addr[0], (unsigned long)buf->vir_addr[0]);

			if (!buf->vir_addr[0]) {
				apv_err_ctx("buf->vir_addr[0] = NULL\n");
			}
		}

		ctx->qbuf(ctx, QUEUE_DST, buf);
		apv_debug_ctx(3, "After ctx->qbuf(ctx, QUEUE_DST, buf);\n");
	} else {
		/* error */
	}

	apv_debug_leave();
}

struct vb2_ops apv_enc_qops = {
	.wait_finish		= apv_vb2_enc_lock,
	.wait_prepare		= apv_vb2_enc_unlock,
	.queue_setup		= apv_vb2_enc_queue_setup,
	.buf_init		= apv_vb2_enc_buf_init,
	.buf_prepare		= apv_vb2_enc_buf_prepare,
	.buf_finish		= apv_vb2_enc_buf_finish,
	.buf_cleanup		= apv_vb2_enc_buf_cleanup,
	.start_streaming	= apv_vb2_enc_start_streaming,
	.stop_streaming		= apv_vb2_enc_stop_streaming,
	.buf_queue		= apv_vb2_enc_buf_queue,
};

const struct vb2_ops *apv_get_vb2_enc_ops(void)
{
	return &apv_enc_qops;
}

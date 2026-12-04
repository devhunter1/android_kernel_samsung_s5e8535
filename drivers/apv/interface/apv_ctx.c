// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/interface/apv_ctx.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_ctx.h"

#include "hal/apv_ctrl_dec_fn.h"
#include "hal/apv_regs_api.h"
#include "base/apv_media.h"
#include "base/apv_mem_manager.h"
#include "base/apv_regs.h"
#include "base/apv_utils.h"

static void __apv_ctx_open_b(apv_ctx *ctx);
static void __apv_ctx_close_b(apv_ctx *ctx);
static void __apv_ctx_wait_for_frame_done_b(apv_ctx *ctx);
static void __apv_ctx_notify_frame_done_i(apv_ctx *ctx, apv_task *task);

void apv_ctx_probe(apv_ctx *ctx, struct device *dev, void __iomem *base,
	apv_scheduler *s, apv_api *a, struct mutex *mutex, int id, apv_codec_type t,
	struct video_device *vdev, apv_mem_manager *mm, apv_qos_manager *qm,
	apv_platdata *p, apv_debugfs *d, apv_pm *pm)
{
	apv_accessor *accessor = (apv_accessor *)ctx;

	apv_debug_enter();

	apv_accessor_probe(accessor, dev, base, mm, qm, p, d, pm, true);

	ctx->device = dev;
	ctx->dev_mutex = mutex;
	v4l2_fh_init(&ctx->fh, vdev);
	v4l2_fh_add(&ctx->fh);

	ctx->sched = s;
	ctx->api = a;

	ctx->ctx_id = id;
	ctx->codec_type = t;

	ctx->instance_id = -1;
	ctx->state = APVINST_FREE;
	atomic_set(&ctx->wait_for_frame_done, 0);
	ctx->sequence = 0;

	ctx->skip_lazy_unmap = 0;

	ctx->open_inst_b = __apv_ctx_open_b;
	ctx->close_inst_b = __apv_ctx_close_b;

	ctx->start_streaming = NULL;
	ctx->stop_streaming = NULL;
	ctx->qbuf = NULL;
	ctx->handle_exception_i = NULL;
	ctx->handle_bufs_i = NULL;
	ctx->setup_frame_start_task_i = NULL;
	ctx->wait_for_tile_work_done_b = NULL;

	apv_debug_leave();
}

void apv_ctx_remove(apv_ctx *ctx)
{
	apv_accessor *accessor = (apv_accessor *)ctx;

	apv_debug_enter();

	apv_accessor_remove(accessor);

	v4l2_fh_del(&ctx->fh);
	v4l2_fh_exit(&ctx->fh);

	apv_debug_leave();
}

int apv_ctx_init(apv_ctx *ctx, const struct vb2_ops *ops)
{
	int ret = 0;
	apv_accessor *accessor = (apv_accessor *)ctx;
	apv_mem_manager *mm = (apv_mem_manager *)accessor->mem_manager;

	apv_debug_enter();

	apv_accessor_init(accessor);

	ret = apv_alloc_instance_context(mm, &accessor->ctx_buf);
	if (ret != 0) {
		apv_err_ctx("apv_alloc_instance_context() failed.\n");
		apv_dump_info_n_stop_debug_mode(accessor->regs_base, 0/*just dump info*/,
			"apv_alloc_instance_context() failed.\n");
		return ret;
	}

	accessor->com_regs.ctx_mem_info.context_mem_addr = accessor->ctx_buf.daddr;
	accessor->com_regs.ctx_mem_info.context_mem_size = accessor->ctx_buf.size;

	apv_debug_ctx(4, "[Context] daddr %#llx, size %zu\n",
		accessor->ctx_buf.daddr, accessor->ctx_buf.size);

	if (ctx->codec_type == APV_CODEC_TYPE_DEC)
		accessor->com_regs.h2r_command.enc_or_dec = APV_H2R_CMD_DECODER;
	else if (ctx->codec_type == APV_CODEC_TYPE_ENC)
		accessor->com_regs.h2r_command.enc_or_dec = APV_H2R_CMD_ENCODER;
	else {
		/* error */
	}

	ctx->instance_id = -1;
	apv_ctx_set_state(ctx, APVINST_INIT);
	atomic_set(&ctx->wait_for_frame_done, 0);
	ctx->sequence = 0;

	ctx->skip_lazy_unmap = 0;

	apv_fps_init(&ctx->ts_fps);
	apv_bufps_init(&ctx->srcq_fps);
	apv_qos_data_init(&ctx->qos_data);

	mutex_init(&ctx->user_mutex);
	spin_lock_init(&ctx->slock);

	apv_queue_init(&ctx->srcq, QUEUE_SRC, ops, (void *)ctx);
	apv_queue_init(&ctx->dstq, QUEUE_DST, ops, (void *)ctx);

	apv_task_open_init(&ctx->task_open, ctx->ctx_id, ctx->sched, ctx->api, APV_TASK_SYSTEM, APV_TASK_TYPE_OPEN);
	apv_task_open_set_data(&ctx->task_open, &accessor->com_regs);

	apv_task_close_init(&ctx->task_close, ctx->ctx_id, ctx->sched, ctx->api, APV_TASK_SYSTEM, APV_TASK_TYPE_CLOSE);
	apv_task_close_set_data(&ctx->task_close, &accessor->com_regs);

	apv_debug_leave();

	return ret;
}

void apv_ctx_deinit(apv_ctx *ctx)
{
	apv_accessor *accessor = (apv_accessor *)ctx;

	apv_debug_enter();

	apv_qm_off(accessor->qos_manager, ctx->ctx_id);
	apv_release_instance_context(accessor->mem_manager, &accessor->ctx_buf);

	ctx->instance_id = -1;
	apv_ctx_set_state(ctx, APVINST_FREE);
	atomic_set(&ctx->wait_for_frame_done, 0);
	ctx->sequence = 0;

	mutex_destroy(&ctx->user_mutex);

	apv_queue_deinit(&ctx->srcq);
	APV_TRACE_CTX("SRCQ_FLUSH/n");
	apv_queue_deinit(&ctx->dstq);
	APV_TRACE_CTX("DSTQ_FLUSH/n");

	apv_task_open_deinit(&ctx->task_open);
	apv_task_close_deinit(&ctx->task_close);

	apv_accessor_deinit(accessor);

	apv_debug_leave();
}

void apv_ctx_handle_unused_src_buf_i(apv_ctx *ctx, apv_buf_flag f)
{
	apv_buf *buf = NULL;
	unsigned int index;

	apv_debug_enter();

	buf = apv_get_del_buf(&ctx->srcq);
	if (!buf) {
		apv_err_ctx("no src buffer\n");
		apv_debug_leave();
		return;
	}

	index = buf->vb.vb2_buf.index;
	apv_debug_ctx(2, "Return unused SRC[%d], addr: 0x%08llx\n", index, buf->addr[0]);
	APV_TRACE_CTX("Return unused SRC[%d], addr: 0x%08llx\n", index, buf->addr[0]);

	apv_buf_clear_flag(buf);
	apv_buf_set_flag(buf, f);

	vb2_buffer_done(&buf->vb.vb2_buf, VB2_BUF_STATE_DONE);

	apv_debug_leave();
	return;
}

apv_task_done_type apv_ctx_handle_frame_done_cb_i(unsigned long cb_arg)
{
	apv_task_done_type ret = APV_TASK_DONE_STOP;
	apv_ctx *ctx = (apv_ctx *)cb_arg;
	apv_task *task = (apv_task *)ctx->task_frame;
	apv_exception exception;
	unsigned long flags;

	apv_debug_enter();

	if (ctx->handle_exception_i == NULL || ctx->handle_bufs_i == NULL
		|| ctx->setup_frame_start_task_i == NULL) {
		apv_debug_ctx(2, "At least one of the function pointers are NULL\n");
		apv_debug_leave();
		return APV_TASK_DONE_ERR;
	}

	exception = ctx->handle_exception_i(ctx);

	if (exception == APV_E_NONE)
		ctx->handle_bufs_i(ctx);

	apv_debug_ctx(8, "lock: ctx->slock\n");
	spin_lock_irqsave(&ctx->slock, flags);

	if ((exception == APV_E_NONE) || (exception == APV_E_ERR_BUT_GO)) {
		ret = ctx->setup_frame_start_task_i(ctx);
		apv_debug_ctx(2, "ret = %d\n", ret);

		if (ret == APV_TASK_DONE_CONTINUE) {
			apv_debug_ctx(3, "APV_TASK_DONE_CONTINUE\n");
		} else if (ret == APV_TASK_DONE_STOP) {
			apv_debug_ctx(3, "APV_TASK_DONE_STOP\n");
		} else {
			apv_err_ctx("Wrong return value (ret = %d)\n", ret);
		}
	}

	apv_task_set_state_stop_working(task);

	__apv_ctx_notify_frame_done_i(ctx, task);

	spin_unlock_irqrestore(&ctx->slock, flags);
	apv_debug_ctx(8, "unlock: ctx->slock\n");

	apv_debug_leave();
	return ret;
}

int apv_ctx_start_streaming(apv_ctx *ctx, apv_queue_position pos)
{
	apv_debug_enter();

	if ((pos != QUEUE_SRC) && (pos != QUEUE_DST)) {
		apv_err_ctx("wrong position = %d\n", pos);
		apv_debug_leave();
		return -1;
	}

	if (pos == QUEUE_SRC) {
		apv_debug_ctx(2, "QUEUE_SRC\n");
		APV_TRACE_CTX("SRC START_STREAMING\n");
		apv_queue_streamon(&ctx->srcq);
	} else if (pos == QUEUE_DST) {
		apv_debug_ctx(2, "QUEUE_DST\n");
		APV_TRACE_CTX("DST START_STREAMING\n");
		apv_queue_streamon(&ctx->dstq);
	}

	apv_debug_leave();
	return 0;
}

int apv_ctx_stop_streaming_b(apv_ctx *ctx, apv_queue_position pos, apv_task *task)
{
	int ret = 0;

	apv_debug_enter();

	if ((pos != QUEUE_SRC) && (pos != QUEUE_DST)) {
		apv_err_ctx("wrong position = %d\n", pos);
		apv_debug_leave();
		return -1;
	}

	if (pos == QUEUE_SRC) {
		apv_fps_init(&ctx->ts_fps);
		apv_bufps_init(&ctx->srcq_fps);
		apv_debug_ctx(2, "QUEUE_SRC\n");
		APV_TRACE_CTX("SRC STOP_STREAMING\n");
		apv_queue_streamoff(&ctx->srcq);
	} else if (pos == QUEUE_DST) {
		apv_debug_ctx(2, "QUEUE_DST\n");
		APV_TRACE_CTX("DST STOP_STREAMING\n");
		apv_queue_streamoff(&ctx->dstq);
	}

	__apv_ctx_wait_for_frame_done_b(ctx);

	if (apv_ctx_equal_state(ctx, APVINST_ERROR)) {
		apv_err_ctx("(Instance id %d) is in error state.\n", apv_ctx_get_instance_id(ctx));
		ret = -1;
		goto err_stop_streaming;
	}

	if (ctx->wait_for_tile_work_done_b) {
		ctx->wait_for_tile_work_done_b(ctx);

		if (apv_ctx_equal_state(ctx, APVINST_ERROR)) {
			apv_err_ctx("(Instance id %d) is in error state.\n", apv_ctx_get_instance_id(ctx));
			ret = -1;
			goto err_stop_streaming;
		}
	}

err_stop_streaming:
	if (pos == QUEUE_SRC) {
		apv_queue_flush(&ctx->srcq);
		APV_TRACE_CTX("SRCQ_FLUSH/n");
	} else if (pos == QUEUE_DST) {
		apv_queue_flush(&ctx->dstq);
		APV_TRACE_CTX("DSTQ_FLUSH/n");
	}

	if (apv_ctx_equal_state(ctx, APVINST_RUNNING))
		apv_ctx_set_state(ctx, APVINST_RUNNABLE);

	apv_debug_leave();
	return ret;
}

static void __apv_ctx_open_b(apv_ctx *ctx)
{
	int ret = 0;
	apv_task_owner *owner = (apv_task_owner *)ctx;
	apv_task *task = (apv_task *)&ctx->task_open;
	apv_accessor *accessor = (apv_accessor *)ctx;

	apv_debug_enter();

	apv_debug(8, "lock: ctx->user_mutex\n");
	mutex_lock(&ctx->user_mutex);

	owner->add_task(task);
	apv_debug_ctx(2, "added the open task\n");

	apv_debug_ctx(2, "start waiting RET_OPEN_INSTANCE\n");
	ret = owner->wait_task(owner, task);
	if (ret < 0) {
		apv_err_ctx("OPEN_INST wait timeout\n");
		apv_dump_info_n_stop_always(accessor->regs_base, "OPEN_INST wait timeout\n");
	}
	apv_debug_ctx(2, "finished waiting RET_OPEN_INSTANCE\n");

	ctx->instance_id = apv_task_get_instance_id(task);
	apv_debug_ctx(2, "ctx->instance_id = %d\n", ctx->instance_id);
	APV_TRACE_CTX("get inst_id: %d\n", ctx->instance_id);

	apv_task_set_instance_id((apv_task *)&ctx->task_close, ctx->instance_id);
	apv_task_set_instance_id((apv_task *)ctx->task_seq, ctx->instance_id);
	apv_task_set_instance_id((apv_task *)ctx->task_frame, ctx->instance_id);

	apv_ctx_set_state(ctx, APVINST_GOT_INST);

	mutex_unlock(&ctx->user_mutex);
	apv_debug(8, "unlock: ctx->user_mutex\n");

	apv_debug_leave();
	return;
}

static void __apv_ctx_close_b(apv_ctx *ctx)
{
	int ret = 0;
	apv_task_owner *owner = (apv_task_owner *)ctx;
	apv_task *task = (apv_task *)&ctx->task_close;
	apv_accessor *accessor = (apv_accessor *)ctx;

	apv_debug_enter();

	apv_debug_ctx(2, "ctx->state = %d\n", ctx->state);

	if (apv_ctx_ls_state(ctx, APVINST_GOT_INST)) {
		apv_err_ctx("Not opened yet. ctx->state = %d\n", ctx->state);
		apv_debug_leave();
		return;
	}

	accessor->com_regs.instance_id = apv_ctx_get_instance_id(ctx);
	apv_debug_ctx(2, "instance_id = %d\n", accessor->com_regs.instance_id);
	APV_TRACE_CTX("instance_id = %d\n", accessor->com_regs.instance_id);

	apv_debug(8, "lock: ctx->user_mutex\n");
	mutex_lock(&ctx->user_mutex);

	apv_queue_streamoff(&ctx->srcq);
	apv_queue_streamoff(&ctx->dstq);

	__apv_ctx_wait_for_frame_done_b(ctx);

	if (apv_ctx_equal_state(ctx, APVINST_ERROR)) {
		apv_err_ctx("(Instance id %d) is in error state.\n", apv_ctx_get_instance_id(ctx));
		ret = -1;
		goto err_close1;
	}

	if (ctx->wait_for_tile_work_done_b) {
		ctx->wait_for_tile_work_done_b(ctx);

		if (apv_ctx_equal_state(ctx, APVINST_ERROR)) {
			apv_err_ctx("(Instance id %d) is in error state.\n", apv_ctx_get_instance_id(ctx));
			ret = -1;
			goto err_close1;
		}
	}

err_close1:
	apv_queue_flush(&ctx->srcq);
	APV_TRACE_CTX("SRCQ_FLUSH/n");
	apv_queue_flush(&ctx->dstq);
	APV_TRACE_CTX("DSTQ_FLUSH/n");

	owner->add_task(task);
	apv_debug_ctx(2, "added the close task\n");

	apv_ctx_set_state(ctx, APVINST_CLOSING);

	apv_debug_ctx(2, "start waiting APV_R2H_CMD_RET_CLOSE_INSTANCE\n");
	ret = owner->wait_task(owner, task);
	if (ret < 0) {
		apv_err_ctx("CLOSE_INST wait timeout\n");
		apv_dump_info_n_stop_always(accessor->regs_base, "CLOSE_INST wait timeout\n");
		goto err_close2;
	}

	if (apv_ctx_equal_state(ctx, APVINST_ERROR)) {
		apv_err_ctx("(Instance id %d) is in error state.\n", apv_ctx_get_instance_id(ctx));
		ret = -1;
		goto err_close2;
	}
	apv_debug_ctx(2, "finished waiting APV_R2H_CMD_RET_CLOSE_INSTANCE\n");

	apv_ctx_set_state(ctx, APVINST_INIT);

err_close2:
	mutex_unlock(&ctx->user_mutex);
	apv_debug(8, "unlock: ctx->user_mutex\n");

	apv_debug_leave();
	return;
}

static void __apv_ctx_wait_for_frame_done_b(apv_ctx *ctx)
{
	apv_accessor *accessor = (apv_accessor *)ctx;
	apv_task_owner *owner = (apv_task_owner *)ctx;
	apv_task *task = NULL;
	unsigned long flags;
	int ret;

	apv_debug_enter();

	if (atomic_read(&ctx->wait_for_frame_done)) {
		apv_err_ctx("it is trying double wait_for_frame_done.\n");
		apv_debug_leave();
		return;
	}

	apv_debug_ctx(8, "lock: ctx->slock\n");
	spin_lock_irqsave(&ctx->slock, flags);

	apv_debug_ctx(2, "ctx->instance_id = %d\n", ctx->instance_id);
	apv_debug_ctx(2, "ctx->state = %d\n", ctx->state);

	if (apv_ctx_state_is_open(ctx)) {
		if (apv_ctx_gt_or_e_state(ctx, APVINST_RUNNABLE) && apv_ctx_ls_or_e_state(ctx, APVINST_FINISHED)) {
			task = (apv_task *)ctx->task_frame;
			apv_debug_ctx(3, "task_frame is selected.\n");
		} else { /* ctx->state == APVINST_GOT_INST */
			task = (apv_task *)ctx->task_seq;
			apv_debug_ctx(3, "task_seq is selected.\n");
		}

		if (apv_task_is_working(task)) {
			apv_debug_ctx(3, "need to wait task done.\n");
			atomic_set(&ctx->wait_for_frame_done, 1);
		} else if (apv_task_is_queued(task)) {
			apv_debug_ctx(3, "try to remove task from scheduler.\n");
			ret = owner->remove_task(task);
			if (ret != 0) {
				apv_err_ctx("failed to remove task from scheduler.\n");
			}
		} else {
			apv_debug_ctx(3, "task is in free state. no need to wait.\n");
		}
	}

	spin_unlock_irqrestore(&ctx->slock, flags);
	apv_debug_ctx(8, "unlock: ctx->slock\n");

	if (atomic_read(&ctx->wait_for_frame_done)) {
		apv_debug_ctx(2, "start waiting for task to be finished.\n");
		ret = owner->wait_task(owner, task);
		if (ret < 0) {
			apv_err_ctx("FRAME_DONE wait timeout\n");
			apv_dump_info_n_stop_always(accessor->regs_base, "FRAME_DONE wait timeout\n");
		}

		atomic_set(&ctx->wait_for_frame_done, 0);
		apv_debug_ctx(8, "After owner->wait_task(owner, task);\n");
	}

	apv_debug_leave();
}

static void __apv_ctx_notify_frame_done_i(apv_ctx *ctx, apv_task *task)
{
	apv_debug_enter();

	if (atomic_read(&ctx->wait_for_frame_done)) {
		apv_debug_ctx(2, "wake up the thread in wait_for_frame_done fn.\n");

		task->wakeup_task(task);
	} else {
		apv_debug_ctx(2, "wait_for_frame_done == 0\n");
	}

	apv_debug_leave();
}

void apv_ctx_handle_empty_last_frame_m(apv_ctx *ctx, bool dec)
{
	unsigned int index, i;
	apv_buf *buf = NULL;
	int src_tag;

	apv_debug_enter();

	/* Return src buffer */
	buf = apv_get_del_buf(&ctx->srcq);
	if (!buf) {
		apv_err_ctx("no src buffer\n");
		apv_debug_leave();
		return;
	}

	index = buf->vb.vb2_buf.index;
	apv_debug_ctx(2, "[Last] Return SRC[%d], addr: 0x%08llx\n", index, buf->addr[0]);
	APV_TRACE_CTX("[Last] Return SRC[%d], addr: 0x%08llx\n", index, buf->addr[0]);

	for (i = 0; i < buf->vb.vb2_buf.num_planes; i++)
		vb2_set_plane_payload(&buf->vb.vb2_buf, i, 0);

	src_tag = ctx->pbc.c_ops->get_buf_ctrl_val(&ctx->pbc.src_bctrls[index],
		V4L2_CID_MPEG_MFC51_VIDEO_FRAME_TAG);

	vb2_buffer_done(&buf->vb.vb2_buf, VB2_BUF_STATE_DONE);

	/* Return dst buffer with LAST_FRAME flag */
	buf = apv_get_del_buf(&ctx->dstq);
	if (!buf) {
		apv_err_ctx("no dst buffer\n");
		apv_debug_leave();
		return;
	}

	index = buf->vb.vb2_buf.index;
	apv_debug_ctx(2, "[Last] Return DST[%d], addr: 0x%08llx\n", index, buf->addr[0]);
	APV_TRACE_CTX("[Last] Return DST[%d], addr: 0x%08llx\n", index, buf->addr[0]);

	for (i = 0; i < buf->vb.vb2_buf.num_planes; i++)
		vb2_set_plane_payload(&buf->vb.vb2_buf, i, 0);

	if (dec == true)
		ctx->pbc.c_ops->set_buf_ctrl_val(&ctx->pbc.dst_bctrls[index],
			V4L2_CID_MPEG_MFC51_VIDEO_DISPLAY_STATUS, MFC_REG_DEC_STATUS_DECODING_EMPTY);

	ctx->pbc.c_ops->set_buf_ctrl_val(&ctx->pbc.dst_bctrls[index],
		V4L2_CID_MPEG_MFC51_VIDEO_FRAME_TAG, src_tag);

	apv_buf_clear_flag(buf);

	apv_buf_set_flag(buf, APV_FLAG_LAST_FRAME);

	vb2_buffer_done(&buf->vb.vb2_buf, VB2_BUF_STATE_DONE);

	apv_debug_ctx(2, "Last source/destination buffers are returned.\n");

	apv_debug_leave();
}

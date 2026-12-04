// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/interface/apv_ctx_dec.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/vmalloc.h>

#include "apv_ctx_dec.h"

#include "control/apv_task_streaming.h"
#include "hal/apv_ctrl_dec.h"
#include "hal/apv_regs_api.h"
#include "hal/apv_regs_data.h"
#include "base/apv_regs.h"
#include "base/apv_queue.h"
#include "base/apv_media.h"
#include "base/apv_rate.h"
#include "helper/apv_debug.h"

static int __apv_ctx_dec_start_streaming(apv_ctx *ctx, apv_queue_position pos);
static int __apv_ctx_dec_stop_streaming(apv_ctx *ctx, apv_queue_position pos);
static int __apv_ctx_dec_qbuf(apv_ctx *ctx, apv_queue_position pos, apv_buf *buf);
static apv_exception __apv_ctx_dec_handle_exception_i(apv_ctx *ctx);
static void __apv_ctx_dec_handle_bufs_i(apv_ctx *ctx);
static apv_task_done_type __apv_ctx_dec_setup_frame_start_task_i(apv_ctx *ctx);
static int __apv_ctx_dec_wait_seq_done_b(apv_ctx_dec *ctx_dec);
static void __apv_ctx_dec_set_default_options(apv_ctx_dec *ctx_dec);


void apv_ctx_dec_probe(apv_ctx_dec *ctx_dec, struct device *dev, void __iomem *base,
	apv_scheduler *s, apv_api *a, struct mutex *mutex, int no, apv_codec_type t,
	struct video_device *vdev, apv_mem_manager *mm, apv_qos_manager *qm,
	apv_platdata *p, apv_debugfs *d, apv_pm *pm)
{
	apv_ctx *ctx = (apv_ctx *)ctx_dec;

	apv_debug_enter();

	apv_ctx_probe(ctx, dev, base, s, a, mutex, no, t, vdev, mm, qm, p, d, pm);

	ctx->pbc.c_ops = apv_get_dec_ctrl_ops();
	ctx->pbc.base = base;

	ctx->start_streaming = __apv_ctx_dec_start_streaming;
	ctx->stop_streaming = __apv_ctx_dec_stop_streaming;
	ctx->qbuf = __apv_ctx_dec_qbuf;
	ctx->handle_exception_i = __apv_ctx_dec_handle_exception_i;
	ctx->handle_bufs_i = __apv_ctx_dec_handle_bufs_i;
	ctx->setup_frame_start_task_i = __apv_ctx_dec_setup_frame_start_task_i;
	ctx->wait_for_tile_work_done_b = NULL;

	ctx_dec->wait_seq_done_b = __apv_ctx_dec_wait_seq_done_b;

	apv_debug_leave();
}

void apv_ctx_dec_remove(apv_ctx_dec *ctx_dec)
{
	apv_debug_enter();

	apv_ctx_remove((apv_ctx *)ctx_dec);

	apv_debug_leave();
}

int apv_ctx_dec_init(apv_ctx_dec *ctx_dec, const struct vb2_ops *ops)
{
	apv_accessor *accessor = (apv_accessor *)ctx_dec;
	apv_ctx *ctx = (apv_ctx *)ctx_dec;
	apv_task_streaming *stask;
	apv_task_dec_frame *dtask;
	int i;
	int ret = 0;

	apv_debug_enter();

	ret = apv_ctx_init(ctx, ops);
	if (ret) {
		apv_err_ctx("Failed ctx init(%d)\n", ret);
		return ret;
	}

	ctx->pbc.c_ops = apv_get_dec_ctrl_ops();
	ctx->pbc.c_ops->init_ctx_ctrls(&ctx->pbc, apv_dec_src_ctrl_list, SIZE_DEC_SRC_CTRL_LIST,
		apv_dec_dst_ctrl_list, SIZE_DEC_DST_CTRL_LIST);

	memset(&ctx_dec->dec_regs, 0, sizeof(apv_dec_regs));
	memset(&ctx_dec->dst_img_info, 0, sizeof(apv_img_info));
	memset(&ctx_dec->src_info, 0, sizeof(apv_strm_info));

	ctx_dec->src_buf_size = 0;

	apv_task_dec_seq_init(&ctx_dec->task_dec_seq, ctx->ctx_id, ctx->sched, ctx->api,
		APV_TASK_SYSTEM, APV_TASK_TYPE_DEC_SEQ);
	apv_task_dec_seq_set_data(&ctx_dec->task_dec_seq, &accessor->com_regs, &ctx_dec->dec_regs);

	dtask = &ctx_dec->task_dec_frame;
	stask = (apv_task_streaming *)&ctx_dec->task_dec_frame;

	apv_task_dec_frame_init(dtask, ctx->ctx_id, ctx->sched, ctx->api,
		APV_TASK_REAL_TIME, APV_TASK_TYPE_DEC_FRAME);
	apv_task_dec_frame_set_data(dtask, &accessor->com_regs, &ctx_dec->dec_regs);
	apv_task_streaming_set_fd_cb(stask, apv_ctx_handle_frame_done_cb_i, (unsigned long)ctx_dec);

	ctx->task_seq = (apv_task_oneshot *)&ctx_dec->task_dec_seq;
	ctx->task_frame = (apv_task_streaming *)&ctx_dec->task_dec_frame;

	apv_init_ush_w_size(&ctx_dec->sh_handle_dpb, sizeof(apv_dec_ref_info) * APV_MAX_BUFFERS);

	ctx_dec->ref_info = vmalloc(ctx_dec->sh_handle_dpb.size);
	if (ctx_dec->ref_info != NULL) {
		for (i = 0; i < APV_MAX_BUFFERS; i++)
			ctx_dec->ref_info[i].dpb[0].fd[0] = APV_INIT_FD;
	} else {
		apv_err_ctx("failed to allocate decoder information data\n");
	}

	apv_init_ush_w_size(&ctx_dec->sh_handle_hdr, APV_HDR10_PLUS_DATA_SIZE * APV_MAX_BUFFERS);

	ctx_dec->hdr10_plus_full = NULL;
	ctx_dec->metadata_buf.vaddr = NULL;

	apv_debug_leave();

	return ret;
}

void apv_ctx_dec_deinit(apv_ctx_dec *ctx_dec)
{
	apv_accessor *accessor = (apv_accessor *)ctx_dec;
	apv_ctx *ctx = (apv_ctx *)ctx_dec;

	apv_debug_enter();

	apv_ctx_deinit(ctx);

	ctx->pbc.c_ops->cleanup_ctx_ctrls(&ctx->pbc);

	apv_cleanup_ush(&ctx_dec->sh_handle_dpb);

	if (ctx_dec->ref_info != NULL)
		vfree(ctx_dec->ref_info);

	apv_cleanup_ush(&ctx_dec->sh_handle_hdr);

	if (ctx_dec->hdr10_plus_full)
		vfree(ctx_dec->hdr10_plus_full);

	apv_release_metadata_buffer(accessor->mem_manager, &ctx_dec->metadata_buf);

	apv_task_dec_seq_deinit(&ctx_dec->task_dec_seq);

	apv_task_dec_frame_deinit(&ctx_dec->task_dec_frame);

	apv_debug_leave();
}

static int __apv_ctx_dec_setup_seq_start(apv_ctx_dec *ctx_dec, u32 fourcc)
{
	apv_accessor *accessor = (apv_accessor *)ctx_dec;
	apv_ctx *ctx = (apv_ctx *)ctx_dec;
	apv_dec_regs *dec = &ctx_dec->dec_regs;
	apv_buf *buf;
	int ret = 0;

	apv_debug_enter();

	accessor->com_regs.instance_id = apv_ctx_get_instance_id(ctx);
	apv_debug_ctx(2, "instance_id = %d\n", accessor->com_regs.instance_id);
	APV_TRACE_CTX("instance_id = %d\n", accessor->com_regs.instance_id);

	apv_regs_data_fill_pixel_format(&accessor->com_regs.pixel_format, fourcc);

	if (ctx_dec->sh_handle_hdr.vaddr && !ctx_dec->metadata_buf.vaddr) {
		ret = apv_alloc_metadata_buffer(accessor->mem_manager, &ctx_dec->metadata_buf, APV_HDR10_PLUS_DATA_SIZE);
		if (ret != 0) {
			apv_err_ctx("apv_alloc_metadata_buffer() failed.\n");
			apv_dump_info_n_stop_debug_mode(accessor->regs_base, 0,
				"apv_alloc_metadata_buffer() failed.\n");
			apv_debug_leave();
			return ret;
		}
	}

	if (ctx_dec->sh_handle_hdr.vaddr && !ctx_dec->hdr10_plus_full) {
		ctx_dec->hdr10_plus_full = vmalloc(ctx_dec->sh_handle_hdr.size);
		if (!ctx_dec->hdr10_plus_full)
			apv_err_ctx("Failed to allocate hdr10 plus full information data\n");
	}

	__apv_ctx_dec_set_default_options(ctx_dec);

	buf = apv_get_buf(&ctx->srcq);

	dec->cpb_info.addr = buf->addr[0];
	dec->cpb_info.size = apv_buf_get_aligned_strm_vb2_buf_size(buf, APV_DEC_STREAM_BUF_ALIGN);
	dec->cpb_info.offset = buf->strm_offset;
	dec->cpb_info.strm_data_size = buf->strm_size;

	apv_debug_ctx(2, "[CPB] Set SRC[%d], strm: %u, offset: %u, addr: 0x%08llx\n",
		buf->vb.vb2_buf.index, dec->cpb_info.strm_data_size,
		dec->cpb_info.offset, dec->cpb_info.addr);
	APV_TRACE_CTX("Set SRC[%d], strm: %u, offset: %u, addr: 0x%08llx\n",
		buf->vb.vb2_buf.index, dec->cpb_info.strm_data_size,
		dec->cpb_info.offset, dec->cpb_info.addr);

	apv_debug_leave();
	return ret;
}

static int __apv_ctx_dec_add_seq_start_task(apv_ctx_dec *ctx_dec, u32 fourcc)
{
	apv_task_owner *owner = (apv_task_owner *)ctx_dec;
	apv_ctx *ctx = (apv_ctx *)ctx_dec;
	apv_task *task = (apv_task *)&ctx_dec->task_dec_seq;
	int ret = 0;

	apv_debug_enter();

	if (apv_task_is_not_free(task)) {
		apv_err_ctx("task is not on free state (instance_id = %d, type = %d, state = %d).\n",
			apv_task_get_instance_id(task), task->task_type, task->task_state);
		apv_debug_leave();
		return ret;
	}

	ret =__apv_ctx_dec_setup_seq_start(ctx_dec, fourcc);
	if (ret != 0) {
		apv_debug_leave();
		return ret;
	}
	owner->add_task(task);
	apv_debug_ctx(2, "added the seq task\n");

	apv_debug_leave();
	return ret;
}

static bool __apv_ctx_dec_handle_seq_done(apv_ctx_dec *ctx_dec)
{
	apv_ctx *ctx = (apv_ctx *)ctx_dec;
	apv_dec_regs *dec = &ctx_dec->dec_regs;
	apv_img_info *img_info = &ctx_dec->dst_img_info;
	apv_strm_info *src_info = &ctx_dec->src_info;
	apv_task *task;

	apv_debug_enter();

	task = (apv_task *)&ctx_dec->task_dec_seq;

	apv_debug_ctx(2, "task->err_code: %d\n", apv_task_get_err_code(task));
	apv_debug_ctx(2, "dec->disp_status.compressor_support: %d\n", dec->disp_status.compressor_support);

	if (apv_is_sbwc_fourcc(apv_queue_get_fourcc(&ctx->dstq))
			&& apv_regs_d_dont_support_sbwc(dec, apv_task_get_err_code(task))) {
		apv_debug_ctx(2, "HW doesn't support the stream in SBWC format.\n");
		apv_debug_leave();
		return true;
	}

	src_info->profile = dec->disp_info_0.disp_pic_profile;
	src_info->level = dec->disp_info_0.disp_pic_level;

	apv_img_info_set_resolution(img_info,
		dec->disp_resol.disp_frame_width, dec->disp_resol.disp_frame_height);
	apv_qos_data_set_frame_mb(&ctx->qos_data,
		dec->disp_resol.disp_frame_width, dec->disp_resol.disp_frame_height);

	apv_img_info_update_stride_n_size(img_info, APV_CODEC_TYPE_DEC);

	apv_img_info_check_size(img_info, dec->min_dpb_size.num_planes,
		dec->min_dpb_size.dpb_size, dec->min_dpb_size.header_dpb_size);

	apv_debug_ctx(2, "422 format? %d\n", apv_img_info_get_is_422(img_info));
	apv_debug_ctx(2, "10 bit? %d\n", apv_img_info_get_is_10bit(img_info));

	apv_debug_ctx(2, "resolution (w x h) = (%d x %d)\n",
		dec->disp_resol.disp_frame_width, dec->disp_resol.disp_frame_height);

	apv_debug_leave();
	return false;
}

static int __apv_ctx_dec_wait_seq_done_b(apv_ctx_dec *ctx_dec)
{
	int ret = -1;
	apv_task_owner *owner = (apv_task_owner *)ctx_dec;
	apv_accessor *accessor = (apv_accessor *)ctx_dec;
	apv_ctx *ctx = (apv_ctx *)ctx_dec;
	apv_object *obj = (apv_object *)accessor;
	apv_platdata *pdata = obj->pdata;
	bool dont_support_sbwc = false;
	u32 nonsbwc_fourcc;
	int err;
	apv_task *task;
	apv_dec_regs *dec;
	apv_img_info *img_info;
	apv_fmt *fmt;

	apv_debug_enter();

	apv_debug(8, "lock: ctx->user_mutex\n");
	mutex_lock(&ctx->user_mutex);

	apv_debug_ctx(2, "ctx->state = %d\n", ctx->state);

	if (apv_ctx_equal_state(ctx, APVINST_GOT_INST)) {
		task = (apv_task *)&ctx_dec->task_dec_seq;

		apv_debug_ctx(2, "start waiting APV_R2H_CMD_RET_SEQ_DONE\n");
		ret = owner->wait_task(owner, task);
		if (ret < 0) {
			apv_err_ctx("SEQ_DONE wait_task timeout\n");
			apv_dump_info_n_stop_always(accessor->regs_base, "SEQ_DONE wait_task timeout\n");
		}
		apv_debug_ctx(2, "finished waiting APV_R2H_CMD_RET_SEQ_DONE\n");

		err = apv_task_get_err_code(task);
		if (apv_regs_d_unrecover_err(&ctx_dec->dec_regs, err)) {
			apv_err_ctx("Unrecoverable error(%d) occurred.\n", err);
			apv_dump_info_n_stop_always(accessor->regs_base, "Unrecoverable error occurred.\n");
		}

		dec = &ctx_dec->dec_regs;
		img_info = &ctx_dec->dst_img_info;
		fmt = apv_img_info_get_fmt(img_info);

		apv_info_ctx("bitdepth = %d, chroma_format = %d\n",
			(dec->disp_info_0.bit_depth_minus8 + 8), dec->disp_info_0.chroma_format_idc);

		if ((apv_img_info_get_bitdepth(img_info) != (dec->disp_info_0.bit_depth_minus8 + 8)) ||
				(apv_img_info_get_chroma_fmt(img_info) != dec->disp_info_0.chroma_format_idc)) {
			apv_err_ctx("doesn't support %s format.\n", (!fmt) ? "unknown" : fmt->name);

			apv_ctx_set_state(ctx, APVINST_ERROR);
			ret = -EINVAL;
			goto err_wait_seq_done;
		}

		dont_support_sbwc = __apv_ctx_dec_handle_seq_done(ctx_dec);
		if (dont_support_sbwc) {
			apv_queue_flush(&ctx->dstq);
			APV_TRACE_CTX("DSTQ_FLUSH/n");

			nonsbwc_fourcc = apv_get_nonsbwc_fourcc(apv_queue_get_fourcc(&ctx->dstq));
			apv_queue_set_fourcc_for_new_fmt(&ctx->dstq, nonsbwc_fourcc);

			apv_debug_ctx(2, "start seq_start again w/ non-sbwc fourcc\n");
			ret = __apv_ctx_dec_add_seq_start_task(ctx_dec, nonsbwc_fourcc);
			if (ret < 0) {
				mutex_unlock(&ctx->user_mutex);
				apv_debug(8, "unlock: ctx->user_mutex\n");

				apv_debug_leave();
				return ret;
			}

			apv_debug_ctx(2, "start waiting APV_R2H_CMD_RET_SEQ_DONE\n");
			ret = owner->wait_task(owner, task);
			if (ret < 0) {
				apv_err_ctx("SEQ_DONE wait_task timeout\n");
				apv_dump_info_n_stop_always(accessor->regs_base, "SEQ_DONE wait_task timeout\n");
			}
			apv_debug_ctx(2, "finished waiting APV_R2H_CMD_RET_SEQ_DONE\n");

			err = apv_task_get_err_code(task);
			if (apv_regs_d_unrecover_err(&ctx_dec->dec_regs, err)) {
				apv_err_ctx("Unrecoverable error(%d) occurred.\n", err);
				apv_dump_info_n_stop_always(accessor->regs_base, "Unrecoverable error occurred.\n");
			}

			if ((apv_img_info_get_bitdepth(img_info) != (dec->disp_info_0.bit_depth_minus8 + 8)) ||
					(apv_img_info_get_chroma_fmt(img_info) != dec->disp_info_0.chroma_format_idc)) {
				apv_err_ctx("doesn't support %s format.\n", (!fmt) ? "unknown" : fmt->name);
				apv_ctx_set_state(ctx, APVINST_ERROR);
				ret = -EINVAL;
				goto err_wait_seq_done;
			}

			dont_support_sbwc = __apv_ctx_dec_handle_seq_done(ctx_dec);
			if (dont_support_sbwc) {
				apv_err_ctx("don't support sbwc.\n");
				apv_dump_info_n_stop_debug_mode(accessor->regs_base, pdata->debug_mode,
					"don't support sbwc.\n");
			}
		}

		apv_ctx_set_state(ctx, APVINST_RUNNABLE);
		ret = 0;
	}

err_wait_seq_done:
	apv_debug_ctx(2, "ctx->state = %d\n", ctx->state);

	mutex_unlock(&ctx->user_mutex);
	apv_debug(8, "unlock: ctx->user_mutex\n");

	apv_debug_leave();
	return ret;
}

static int __apv_ctx_dec_setup_frame_start_m(apv_ctx_dec *ctx_dec)
{
	apv_accessor *accessor = (apv_accessor *)ctx_dec;
	apv_ctx *ctx = (apv_ctx *)ctx_dec;
	apv_dec_regs *dec = &ctx_dec->dec_regs;
	apv_img_info *img_info = &ctx_dec->dst_img_info;
	apv_buf *buf;
	unsigned int index;

	apv_debug_enter();

	accessor->com_regs.h2r_command.cache_flush_flag = APV_H2R_CMD_CACHE_FLUSH_FLAG_X;
	accessor->com_regs.instance_id = apv_ctx_get_instance_id(ctx);
	accessor->com_regs.timeout_value = apv_qm_get_timeout_value(accessor->qos_manager);
	apv_debug_ctx(2, "instance_id = %d\n", accessor->com_regs.instance_id);
	APV_TRACE_CTX("instance_id = %d\n", accessor->com_regs.instance_id);

	apv_regs_data_fill_pixel_format(&accessor->com_regs.pixel_format, apv_queue_get_fourcc(&ctx->dstq));

	if (ctx_dec->sh_handle_hdr.vaddr && ctx_dec->hdr10_plus_full && ctx_dec->metadata_buf.vaddr)
		dec->dec_option.metadata_enable = APV_D_METADATA_ENABLE;
	else
		dec->dec_option.metadata_enable = APV_D_METADATA_DISABLE;

	/*
	 * When decoding to SBWC, only compressed data is written to DPB,
	 * so there may be garbage in the rest of the area.
	 * Therefore, if there is a possibility of using SBWC (even after INIT_BUF),
	 * the DPB should be cleared for the CRC matching test.
	 * Ensures that the DPB is always cleared when the CRC is enabed
	 * for situations where it is not possible to predict whether the SBWC will be used.
	 */
	if (accessor->com_regs.pixel_format.compressor_ctrl == APV_COMPRESSOR_CTRL_ENABLE &&
			dec->debug_info.crc_ctrl == APV_D_DEBUG_INFO_ENABLE_CRC) {
		dec->debug_info.dpb_clear_enable = APV_D_DEBUG_INFO_CLEAR_DPB;
	} else {
		dec->debug_info.dpb_clear_enable = APV_D_DEBUG_INFO_DONT_CLEAR_DPB;
	}

	buf = apv_get_buf(&ctx->dstq);

	apv_regs_data_fill_d_dst_info(dec, buf, img_info, apv_queue_get_num_memblks(&ctx->dstq));

	dec->metadata_addr = ctx_dec->metadata_buf.daddr;
	apv_debug_ctx(4, "[MEMINFO] metadata buf 0x%llx size: 1K\n", ctx_dec->metadata_buf.daddr);

	index = buf->vb.vb2_buf.index;
	apv_debug_ctx(2, "[DPB] Set DST[%d], addr: 0x%08llx\n", index, buf->addr[0]);
	APV_TRACE_CTX("Set DST[%d], addr: 0x%08llx\n", index, buf->addr[0]);

	buf = apv_get_buf(&ctx->srcq);

	dec->cpb_info.addr = buf->addr[0];
	dec->cpb_info.size = apv_buf_get_aligned_strm_vb2_buf_size(buf, APV_DEC_STREAM_BUF_ALIGN);
	dec->cpb_info.offset = buf->strm_offset;
	dec->cpb_info.strm_data_size = buf->strm_size;

	index = buf->vb.vb2_buf.index;
	apv_debug_ctx(2, "[CPB] Set SRC[%d], strm: %u, offset: %u, addr: 0x%08llx\n",
		index, dec->cpb_info.strm_data_size,
		dec->cpb_info.offset, dec->cpb_info.addr);
	APV_TRACE_CTX("Set SRC[%d], strm: %u, offset: %u, addr: 0x%08llx\n",
		index, dec->cpb_info.strm_data_size,
		dec->cpb_info.offset, dec->cpb_info.addr);

	ctx->pbc.c_ops->apply_ctrls_val(&ctx->pbc, (void *)dec, index);

	apv_debug_leave();
	return 0;
}

static void __apv_ctx_dec_handle_empty_last_frame_m(apv_ctx *ctx)
{
	apv_debug_enter();

	apv_ctx_handle_empty_last_frame_m(ctx, true);

	apv_debug_leave();
}

static bool __apv_ctx_dec_queues_ready_m(apv_ctx *ctx)
{
	bool ret = false;

	bool srcq_bigger_than_0 = apv_queue_get_count(&ctx->srcq) > 0;
	bool dstq_bigger_than_0 = apv_queue_get_count(&ctx->dstq) > 0;
	bool srcq_streamon = apv_queue_is_streamon(&ctx->srcq);
	bool dstq_streamon = apv_queue_is_streamon(&ctx->dstq);

	apv_debug_enter();

	apv_debug_ctx(3, "srcq_bigger_than_0 = %d\n", srcq_bigger_than_0);
	apv_debug_ctx(3, "dstq_bigger_than_0 = %d\n", dstq_bigger_than_0);
	apv_debug_ctx(3, "srcq_streamon = %d\n", srcq_streamon);
	apv_debug_ctx(3, "dstq_streamon = %d\n", dstq_streamon);

	apv_debug_ctx(1, "[c:%d] src = %d(streamon:%d), dst = %d(streamon = %d)\n",
			ctx->instance_id,
			apv_queue_get_count(&ctx->srcq), srcq_streamon,
			apv_queue_get_count(&ctx->dstq), dstq_streamon);

	if (srcq_streamon & dstq_streamon
		&& srcq_bigger_than_0 && dstq_bigger_than_0) {
		if (apv_buf_check_d_empty_last_frame(apv_get_buf(&ctx->srcq))) {
			apv_debug_ctx(2, "Empty last frame is on top.\n");
			apv_ctx_set_state(ctx, APVINST_FINISHED);
			ret = false;

			__apv_ctx_dec_handle_empty_last_frame_m(ctx);
		} else {
			apv_debug_ctx(2, "Queues are ready\n");
			ret = true;
		}
	} else {
		apv_debug_ctx(2, "Queues are NOT ready\n");
		ret = false;
	}

	apv_debug_leave();
	return ret;
}

static int __apv_ctx_dec_try_add_frame_start_task(apv_ctx_dec *ctx_dec)
{
	apv_task_owner *owner = (apv_task_owner *)ctx_dec;
	apv_task *task = (apv_task *)&ctx_dec->task_dec_frame;
	apv_ctx *ctx = (apv_ctx *)ctx_dec;
	unsigned long flags;

	apv_debug_enter();

	apv_debug_ctx(8, "lock: ctx->slock\n");
	spin_lock_irqsave(&ctx->slock, flags);

	if (apv_ctx_equal_state(ctx, APVINST_RUNNABLE) && __apv_ctx_dec_queues_ready_m(ctx)) {
		__apv_ctx_dec_setup_frame_start_m(ctx_dec);
		apv_ctx_set_state(ctx, APVINST_RUNNING);

		owner->add_task(task);
	}

	spin_unlock_irqrestore(&ctx->slock, flags);
	apv_debug_ctx(8, "unlock: ctx->slock\n");

	apv_debug_leave();
	return 0;
}

static int __apv_ctx_dec_try_add_task(struct apv_ctx *ctx, apv_queue_position pos)
{
	int ret = 0;
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	bool srcq_bigger_than_0 = apv_queue_get_count(&ctx->srcq) > 0;
	bool srcq_streamon = apv_queue_is_streamon(&ctx->srcq);

	apv_debug_enter();

	if (apv_ctx_equal_state(ctx, APVINST_CLOSING) || apv_ctx_ls_or_e_state(ctx, APVINST_INIT)) {
		apv_debug_ctx(2, "ctx->state = %d\n", ctx->state);
		apv_debug_leave();
		return ret;
	}

	if (pos == QUEUE_SRC) {
		apv_debug_ctx(2, "QUEUE_SRC\n");
		if (apv_ctx_equal_state(ctx, APVINST_GOT_INST) && srcq_bigger_than_0 && srcq_streamon) {
			apv_debug_ctx(2, "ctx->state = %d\n", ctx->state);
			apv_debug_ctx(2, "srcq_bigger_than_0 = %d\n", srcq_bigger_than_0);
			apv_debug_ctx(2, "srcq_streamon = %d\n", srcq_streamon);

			ret = __apv_ctx_dec_add_seq_start_task(ctx_dec, apv_queue_get_fourcc(&ctx->dstq));

			apv_debug_leave();
			return ret;
		}
	} else if (pos == QUEUE_DST) {
		apv_debug_ctx(2, "QUEUE_DST\n");
	}

	__apv_ctx_dec_try_add_frame_start_task(ctx_dec);

	apv_debug_leave();
	return ret;
}

static int __apv_ctx_dec_start_streaming(apv_ctx *ctx, apv_queue_position pos)
{
	int ret = 0;

	apv_debug_enter();

	apv_debug(8, "lock: ctx->user_mutex\n");
	mutex_lock(&ctx->user_mutex);

	ret = apv_ctx_start_streaming(ctx, pos);
	if (ret == 0)
		ret = __apv_ctx_dec_try_add_task(ctx, pos);

	mutex_unlock(&ctx->user_mutex);
	apv_debug(8, "unlock: ctx->user_mutex\n");

	apv_debug_leave();
	return ret;
}

static int __apv_ctx_dec_stop_streaming(apv_ctx *ctx, apv_queue_position pos)
{
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	apv_task *task = (apv_task *)&ctx_dec->task_dec_frame;
	int ret = 0;

	apv_debug_enter();

	apv_debug(8, "lock: ctx->user_mutex\n");
	mutex_lock(&ctx->user_mutex);

	ret = apv_ctx_stop_streaming_b(ctx, pos, task);

	mutex_unlock(&ctx->user_mutex);
	apv_debug(8, "unlock: ctx->user_mutex\n");

	apv_debug_leave();
	return ret;
}

static int __apv_ctx_dec_qbuf(apv_ctx *ctx, apv_queue_position pos, apv_buf *buf)
{
	int ret = -1;

	apv_debug_enter();

	if ((pos != QUEUE_SRC) && (pos != QUEUE_DST)) {
		apv_err_ctx("wrong position = %d\n", pos);
		apv_debug_leave();
		return -1;
	}

	apv_debug(8, "lock: ctx->user_mutex\n");
	mutex_lock(&ctx->user_mutex);

	if (pos == QUEUE_SRC) {
		buf->cconsumed = 0;
		buf->strm_offset = apv_buf_calc_strm_offset(buf, buf->cconsumed);
		buf->strm_size = apv_buf_calc_strm_size(buf, buf->cconsumed);

		if (apv_buf_check_d_data_last_frame(buf))
			apv_info_ctx("non-empty last frame is enqueued\n");
		if (apv_buf_check_d_empty_last_frame(buf))
			apv_info_ctx("empty last frame is enqueued\n");

		apv_debug_ctx(2, "QUEUE_SRC\n");
		apv_add_tail_buf(&ctx->srcq, buf);

		apv_ctx_src_qbuf(ctx, buf);

		apv_debug_ctx(2, "[CPB] Q SRC[%d], strm: %u, offset: %u, addr: 0x%08llx\n",
			buf->vb.vb2_buf.index, buf->strm_size, buf->strm_offset, buf->addr[0]);
		APV_TRACE_CTX("Q SRC[%d], strm: %u, offset: %u, addr:0x%08llx\n",
			buf->vb.vb2_buf.index, buf->strm_size, buf->strm_offset, buf->addr[0]);
	} else if (pos == QUEUE_DST) {
		apv_debug_ctx(2, "QUEUE_DST\n");
		apv_add_tail_buf(&ctx->dstq, buf);

		apv_debug_ctx(2, "[DPB] Q DST[%d], addr: 0x%08llx\n",
			buf->vb.vb2_buf.index, buf->addr[0]);
		APV_TRACE_CTX("Q DST[%d], addr:0x%08llx\n",
			buf->vb.vb2_buf.index, buf->addr[0]);
	}

	ret = __apv_ctx_dec_try_add_task(ctx, pos);

	mutex_unlock(&ctx->user_mutex);
	apv_debug(8, "unlock: ctx->user_mutex\n");

	apv_debug_leave();
	return ret;
}

static void __apv_ctx_dec_return_res_ch_buf(apv_ctx *ctx)
{
	apv_buf *buf = NULL;
	unsigned int index, i;
	int src_tag;

	apv_debug_enter();

	/* Return src buffer */
	buf = apv_get_buf(&ctx->srcq);
	if (!buf) {
		apv_err_ctx("no src buffer\n");
		apv_debug_leave();
		return;
	}

	index = buf->vb.vb2_buf.index;
	apv_debug_ctx(2, "src index: %d, addr[0]: 0x%08llx\n", index, buf->addr[0]);
	apv_debug_ctx(2, "src index: %d, addr[0]: 0x%08llx\n", index, buf->addr[0]);

	src_tag = ctx->pbc.c_ops->get_buf_ctrl_val(&ctx->pbc.src_bctrls[index],
		V4L2_CID_MPEG_MFC51_VIDEO_FRAME_TAG);

	/* Return dst buffer */
	buf = apv_get_del_buf(&ctx->dstq);
	if (!buf) {
		apv_err_ctx("no dst buffer\n");
		apv_debug_leave();
		return;
	}

	index = buf->vb.vb2_buf.index;
	apv_debug_ctx(2, "[DPB] Return DST[%d], addr: 0x%08llx\n", index, buf->addr[0]);
	APV_TRACE_CTX("Return DST[%d], addr: 0x%08llx\n", index, buf->addr[0]);

	for (i = 0; i < buf->vb.vb2_buf.num_planes; i++)
		vb2_set_plane_payload(&buf->vb.vb2_buf, i, 0);

	ctx->pbc.c_ops->set_buf_ctrl_val(&ctx->pbc.dst_bctrls[index],
		V4L2_CID_MPEG_MFC51_VIDEO_DISPLAY_STATUS, MFC_REG_DEC_STATUS_DECODING_EMPTY);

	ctx->pbc.c_ops->set_buf_ctrl_val(&ctx->pbc.dst_bctrls[index],
		V4L2_CID_MPEG_MFC51_VIDEO_FRAME_TAG, src_tag);

	apv_ctx_set_state(ctx, APVINST_RES_CHANGING);

	vb2_buffer_done(&buf->vb.vb2_buf, VB2_BUF_STATE_DONE);

	apv_debug_leave();
}

static apv_exception __apv_ctx_dec_handle_exception_i(apv_ctx *ctx)
{
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	apv_accessor *accessor = (apv_accessor *)ctx_dec;
	apv_dec_regs *dec = &ctx_dec->dec_regs;
	apv_task *task = (apv_task *)&ctx_dec->task_dec_frame;
	apv_img_info *img_info = &ctx_dec->dst_img_info;
	apv_object *obj = (apv_object *)accessor;
	apv_platdata *pdata = obj->pdata;
	bool dec_empty, res_ch, dont_support_sbwc;
	u32 nonsbwc_fourcc;
	unsigned int new_w, new_h;
	int err;

	apv_debug_enter();

	err = apv_task_get_err_code(task);
	dec_empty = apv_regs_d_no_dpb_is_consumed(dec, err);
	res_ch = apv_regs_d_resolution_change(dec);
	dont_support_sbwc = apv_is_sbwc_fourcc(apv_queue_get_fourcc(&ctx->dstq))
			&& apv_regs_d_dont_support_sbwc(dec, apv_task_get_err_code(task));

	apv_debug_ctx(2, "err = %d\n", err);
	apv_debug_ctx(2, "dec_empty = %d\n", dec_empty);
	apv_debug_ctx(2, "res_ch = %d\n", res_ch);
	apv_debug_ctx(2, "dont_support_sbwc = %d\n", dont_support_sbwc);

	if (res_ch) {
		__apv_ctx_dec_return_res_ch_buf(ctx);
		apv_queue_flush(&ctx->dstq);
		APV_TRACE_CTX("DSTQ_FLUSH/n");

		new_w = dec->disp_resol.disp_frame_width;
		new_h = dec->disp_resol.disp_frame_height;

		apv_img_info_set_resolution(img_info, new_w, new_h);
		apv_qos_data_set_frame_mb(&ctx->qos_data, new_w, new_h);

		apv_debug_ctx(2, "new resolution (w x h) = (%d x %d)\n", new_w, new_h);

		apv_img_info_update_stride_n_size(img_info, APV_CODEC_TYPE_DEC);

		apv_img_info_check_size(img_info, dec->min_dpb_size.num_planes,
			dec->min_dpb_size.dpb_size, dec->min_dpb_size.header_dpb_size);

		if (dont_support_sbwc) {
			nonsbwc_fourcc = apv_get_nonsbwc_fourcc(apv_queue_get_fourcc(&ctx->dstq));
			apv_queue_set_fourcc_for_new_fmt(&ctx->dstq, nonsbwc_fourcc);
			apv_regs_data_fill_pixel_format(&accessor->com_regs.pixel_format, nonsbwc_fourcc);

			apv_debug_ctx(2, "doesn't support SBWC format\n");
		}

		apv_info_ctx("Resolution is changed (%dx%d).\n", new_w, new_h);
		APV_TRACE_CTX("Resolution is changed (%dx%d).\n", new_w, new_h);

		apv_debug_leave();
		return APV_E_RES_CHANGING;
	}

	if (dont_support_sbwc) {
		__apv_ctx_dec_return_res_ch_buf(ctx);
		apv_queue_flush(&ctx->dstq);
		APV_TRACE_CTX("DSTQ_FLUSH/n");

		nonsbwc_fourcc = apv_get_nonsbwc_fourcc(apv_queue_get_fourcc(&ctx->dstq));
		apv_queue_set_fourcc_for_new_fmt(&ctx->dstq, nonsbwc_fourcc);
		apv_regs_data_fill_pixel_format(&accessor->com_regs.pixel_format, nonsbwc_fourcc);

		apv_debug_ctx(2, "Doesn't support SBWC format. Need to change to non SBWC format.\n");

		apv_debug_leave();
		return APV_E_RES_CHANGING;
	}

	if (apv_regs_d_unrecover_err(&ctx_dec->dec_regs, err)) {
		apv_err_ctx("Unrecoverable error(%d) occurred.\n", err);
		apv_dump_info_n_stop_debug_mode(accessor->regs_base, pdata->debug_mode,
			"Unrecoverable error occurred.\n");

		apv_debug_leave();
		return APV_E_ERR_BUT_GO;
	}

	if (apv_regs_d_pic_header_err(err)) {
		apv_info_ctx("picture header error (%d) occurred.\n", err);
		apv_ctx_handle_unused_src_buf_i(ctx, APV_FLAG_NO_SUPPORT);

		apv_debug_leave();
		return APV_E_ERR_BUT_GO;
	}

	if (dec_empty) {
		apv_ctx_handle_unused_src_buf_i(ctx, APV_FLAG_CONSUMED_ONLY);

		apv_debug_leave();
		return APV_E_ERR_BUT_GO;
	}

	apv_debug_leave();
	return APV_E_NONE;
}

static bool __apv_ctx_dec_handle_src_buf_i(apv_ctx_dec *ctx_dec)
{
	apv_ctx *ctx = (apv_ctx *)ctx_dec;
	apv_buf *buf = NULL;
	unsigned int index, consumed;
	bool ret = false;
	bool deleted = false;

	apv_debug_enter();

	consumed = ctx_dec->dec_regs.cpb_info.decoded_strm_size;
	apv_debug_ctx(2, "consumed = %d\n", consumed);

	if (consumed == 0) {
		apv_err_ctx("src buffer is not consumed at all.\n");
		apv_debug_leave();
		return ret;
	}

	buf = apv_get_del_if_used_up(&ctx->srcq, consumed, &deleted);
	if (!buf) {
		apv_err_ctx("no src buffer\n");
		apv_debug_leave();
		return ret;
	}

	if (!deleted) {
		apv_info_ctx("src buffer is not used up.\n");
		apv_debug_leave();
		return ret;
	}

	index = buf->vb.vb2_buf.index;
	apv_debug_ctx(2, "[CPB] Return SRC[%d], addr: 0x%08llx\n", index, buf->addr[0]);
	APV_TRACE_CTX("Return SRC[%d], addr: 0x%08llx\n", index, buf->addr[0]);

	apv_debug_ctx(2, "Before vb2_buffer_done(0x%08llx, VB2_BUF_STATE_DONE);\n",
		(unsigned long long)&buf->vb.vb2_buf);

	ret = apv_buf_check_d_data_last_frame(buf) && apv_buf_empty(buf);

	vb2_buffer_done(&buf->vb.vb2_buf, VB2_BUF_STATE_DONE);

	apv_debug_leave();
	return ret;
}

void __apv_ctx_dec_get_metadata(apv_ctx_dec *ctx_dec, int index)
{
	apv_ctx *ctx = (apv_ctx *)ctx_dec;
	unsigned int *sei_addr = NULL;
	unsigned int *dst_addr;
	int sei_size;

	apv_debug_enter();

	dst_addr = HDR10_PLUS_ADDR(ctx_dec->hdr10_plus_full, index);

	/* SEI data - 0x0: payload type, 0x4: payload size, 0x8: payload data */
	sei_addr = ctx_dec->metadata_buf.vaddr + APV_META_SEI_NAL_SIZE_OFFSET;
	sei_size = *sei_addr;

	/* HAL needs SEI data size info "size(4 bytes) + SEI data" */
	sei_size += APV_META_SEI_NAL_SIZE_OFFSET;
	apv_debug_ctx(2, "[HDR+] copy metadata, size: %d\n", sei_size);

	memcpy(dst_addr, sei_addr, sei_size);

	apv_debug_leave();
}

static void __apv_ctx_dec_handle_dst_buf_i(apv_ctx_dec *ctx_dec, bool last_frame_done)
{
	apv_ctx *ctx = (apv_ctx *)ctx_dec;
	apv_dec_regs *dec = &ctx_dec->dec_regs;
	apv_task *task = (apv_task *)&ctx_dec->task_dec_frame;
	apv_buf *buf = NULL;
	unsigned int i, index, tile_num;
	apv_img_info *img_info = &ctx_dec->dst_img_info;
	apv_dec_ref_info *ref_info = NULL;

	apv_debug_enter();

	buf = apv_get_del_buf(&ctx->dstq);
	if (!buf) {
		apv_err_ctx("no dst buffer\n");
		apv_debug_leave();
		return;
	}

	index = buf->vb.vb2_buf.index;
	apv_debug_ctx(2, "[DPB] Returen DST[%d], addr: 0x%08llx\n", index, buf->addr[0]);
	APV_TRACE_CTX("Return DST[%d], addr: 0x%08llx\n", index, buf->addr[0]);

	buf->vb.sequence = ctx->sequence;
	buf->vb.field = V4L2_FIELD_NONE;

	apv_debug_ctx(2, "apv_queue_get_num_memblks(&ctx->dstq) = %d\n", apv_queue_get_num_memblks(&ctx->dstq));
	if (apv_queue_get_num_memblks(&ctx->dstq) == 1) {
		apv_debug_ctx(2, "Before vb2_set_plane_payload(0x%08llx, 0, %d);\n",
			(unsigned long long)&buf->vb.vb2_buf, apv_img_info_get_total_plane_size(img_info));
		vb2_set_plane_payload(&buf->vb.vb2_buf, 0, apv_img_info_get_total_plane_size(img_info));
	} else {
		for (i = 0; i < apv_queue_get_num_memblks(&ctx->dstq); i++) {
			apv_debug_ctx(2, "Before vb2_set_plane_payload(0x%08llx, %d, %d);\n",
				(unsigned long long)&buf->vb.vb2_buf, i, apv_img_info_get_size(img_info, i));
			vb2_set_plane_payload(&buf->vb.vb2_buf, i, apv_img_info_get_size(img_info, i));
		}
	}

	buf->vb.flags &= ~(V4L2_BUF_FLAG_KEYFRAME | V4L2_BUF_FLAG_PFRAME | V4L2_BUF_FLAG_BFRAME
		| V4L2_BUF_FLAG_ERROR);
	buf->vb.flags |= V4L2_BUF_FLAG_KEYFRAME;
	if (apv_task_get_err_code(task)) {
		buf->vb.flags |= V4L2_BUF_FLAG_ERROR;
	}

	apv_debug_ctx(2, "buf->vb.flags = %d\n", buf->vb.flags);

	/* update released info */
	ref_info = &ctx_dec->ref_info[buf->vb.vb2_buf.index];
	ref_info->dpb[0].fd[0] = buf->vb.vb2_buf.planes[0].m.fd;
	ref_info->dpb[1].fd[0] = APV_INIT_FD;

	apv_buf_clear_flag(buf);

	apv_buf_set_flag(buf, APV_FLAG_IDR);

	if (last_frame_done) {
		apv_buf_set_flag(buf, APV_FLAG_LAST_FRAME);
		apv_debug_ctx(2, "last frame flag is set to output buffer.\n");
	}

	if (dec->disp_info_1.cll_info_avail) {
		apv_buf_set_flag(buf, APV_FLAG_HDR_CONTENT_LIGHT);
		apv_debug_ctx(2, "Content light level has been parsed\n");
	}

	if (dec->disp_info_1.mastering_display_info_avail) {
		apv_buf_set_flag(buf, APV_FLAG_HDR_DISPLAY_COLOUR);
		apv_debug_ctx(2, "matering display colour has been parsed\n");
	}

	if (dec->color_description.colour_desc_present_flag) {
		apv_buf_set_flag(buf, APV_FLAG_HDR_VIDEO_SIGNAL_TYPE);
		apv_buf_set_flag(buf, APV_FLAG_HDR_MAXTIX_COEFF);
		apv_buf_set_flag(buf, APV_FLAG_HDR_COLOUR_DESC);
		apv_debug_ctx(2, "colour description has been parsed\n");
	}

	if (dec->disp_info_1.metadata_avail && ctx_dec->hdr10_plus_full) {
		apv_buf_set_flag(buf, APV_FLAG_HDR_PLUS);
		__apv_ctx_dec_get_metadata(ctx_dec, index);
		apv_debug_ctx(2, "HDR10 plus full SEI metadata parsed\n");
	}

	ctx->pbc.c_ops->retrieve_ctrls_val(&ctx->pbc, (void *)dec, index);

	tile_num = dec->disp_info_1.num_rows * dec->disp_info_1.num_cols;
	apv_qos_data_set_tile_num(&ctx->qos_data, tile_num);

	ctx->sequence++;

	if (last_frame_done) {
		apv_debug_ctx(2, "Last source/destination buffers are returned.\n");
		apv_ctx_set_state(ctx, APVINST_FINISHED);
	}

	if (apv_task_get_err_code(task)) {
		apv_debug_ctx(2, "Before vb2_buffer_done(0x%08llx, VB2_BUF_STATE_ERROR);\n",
			(unsigned long long)&buf->vb.vb2_buf);
		vb2_buffer_done(&buf->vb.vb2_buf, VB2_BUF_STATE_ERROR);
	} else {
		apv_debug_ctx(2, "Before vb2_buffer_done(0x%08llx, VB2_BUF_STATE_DONE);\n",
			(unsigned long long)&buf->vb.vb2_buf);
		vb2_buffer_done(&buf->vb.vb2_buf, VB2_BUF_STATE_DONE);
	}

	apv_debug_leave();
}

static void __apv_ctx_dec_handle_bufs_i(apv_ctx *ctx)
{
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	bool last_frame_done = false;

	apv_debug_enter();

	last_frame_done = __apv_ctx_dec_handle_src_buf_i(ctx_dec);

	__apv_ctx_dec_handle_dst_buf_i(ctx_dec, last_frame_done);

	apv_debug_leave();
}

static bool __apv_ctx_dec_ready_i(apv_ctx *ctx)
{
	bool ret = false;

	apv_debug_enter();

	apv_debug_ctx(2, "ctx->state = %d\n", ctx->state);

	if (apv_ctx_equal_state(ctx, APVINST_RUNNING)) {
		if (__apv_ctx_dec_queues_ready_m(ctx)) {
			apv_debug_ctx(2, "ready to run\n");
			ret = true;
		} else {
			apv_debug_ctx(2, "NOT ready to run\n");

			if (apv_ctx_equal_state(ctx, APVINST_RUNNING)) {
				apv_ctx_set_state(ctx, APVINST_RUNNABLE);
			}

			apv_debug_ctx(2, "ctx->state = %d\n", ctx->state);
			ret = false;
		}
	} else {
		apv_debug_ctx(2, "NOT ready to run\n");
		ret = false;
	}

	apv_debug_leave();
	return ret;
}

static apv_task_done_type __apv_ctx_dec_setup_frame_start_task_i(apv_ctx *ctx)
{
	apv_task_done_type ret = APV_TASK_DONE_ERR;

	apv_debug_enter();

	if (__apv_ctx_dec_ready_i(ctx)) {
		__apv_ctx_dec_setup_frame_start_m((apv_ctx_dec *)ctx);
		apv_debug_ctx(2, "APV_TASK_DONE_CONTINUE\n");
		ret = APV_TASK_DONE_CONTINUE;
	} else {
		apv_debug_ctx(2, "APV_TASK_DONE_STOP\n");
		ret = APV_TASK_DONE_STOP;
	}

	apv_debug_leave();
	return ret;
}

/* Get ctrl */
int apv_ctx_dec_get_ctrl_val(apv_ctx *ctx, struct v4l2_control *ctrl, apv_platdata *pdata)
{
	int ret = 0;

	apv_debug_enter();

	switch (ctrl->id) {
	case V4L2_CID_MPEG_MFC51_VIDEO_CHECK_STATE:
		if (apv_ctx_equal_state(ctx, APVINST_FINISHED) || apv_ctx_equal_state(ctx, APVINST_CLOSING))
			ctrl->value = APV_DEC_STATE_TERMINATING;
		else if (apv_ctx_equal_state(ctx, APVINST_RES_CHANGING))
			ctrl->value = APV_DEC_STATE_RES_DETECT;
		else
			ctrl->value = APV_DEC_STATE_PROCESSING;
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC51_VIDEO_CHECK_STATE (%d)\n", ctrl->value);
		break;
	case V4L2_CID_MPEG_VIDEO_PRIORITY:
		ctrl->value = apv_qos_data_get_prio(&ctx->qos_data);
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_PRIORITY (%d)\n", ctrl->value);
		break;
	case V4L2_CID_MPEG_MFC_GET_EXT_INFO:
		ctrl->value = apv_media_dec_ext_info();
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC_GET_EXT_INFO (%d)\n", ctrl->value);
		break;
	case V4L2_CID_MPEG_MFC_GET_VERSION_INFO:
		ctrl->value = pdata->ip_ver;
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC_GET_VERSION_INFO (%d)\n", ctrl->value);
		break;
	case V4L2_CID_MIN_BUFFERS_FOR_CAPTURE:
		ctrl->value = APV_MIN_NUM_DPB;
		apv_debug_ctx(2, "V4L2_CID_MIN_BUFFERS_FOR_CAPTURE (%d)\n", ctrl->value);
		break;
	default:
		ret = ctx->pbc.c_ops->get_ctx_ctrl_val(&ctx->pbc, ctrl);

		apv_debug_ctx(2, "default: CID (%#x): value (%#x)\n", ctrl->id, ctrl->value);
		break;
	}

	apv_debug_leave();
	return ret;
}

/* Set ctrl */
int apv_ctx_dec_set_ctrl_val(apv_ctx *ctx, struct v4l2_control *ctrl)
{
	apv_ctx_dec *ctx_dec = (apv_ctx_dec *)ctx;
	apv_accessor *accessor = (apv_accessor *)ctx;
	apv_dec_regs *dec = &ctx_dec->dec_regs;
	int ret = 0;

	apv_debug_enter();

	switch (ctrl->id) {
	case V4L2_CID_MPEG_MFC51_VIDEO_CRC_ENABLE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC51_VIDEO_CRC_ENABLE (%d)\n", ctrl->value);
		if (ctrl->value)
			dec->debug_info.crc_ctrl = APV_D_DEBUG_INFO_ENABLE_CRC;
		else
			dec->debug_info.crc_ctrl = APV_D_DEBUG_INFO_DISABLE_CRC;
		break;
	case V4L2_CID_MPEG_VIDEO_PRIORITY:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_PRIORITY (%d)\n", ctrl->value);
		apv_qm_data_update_user_prio(accessor->qos_manager, &ctx->qos_data, ctrl->value, 0);
		if (ctx->qos_data.rt == APV_RT) {
			apv_qm_data_update_framerate(accessor->qos_manager, &ctx->qos_data,
				apv_fps_get_rate(&ctx->ts_fps), apv_bufps_get_rate(&ctx->srcq_fps));
			apv_qm_check_rt_resource(accessor->qos_manager,
				&ctx->qos_data, ctx->ctx_id);
		}
		break;
	case V4L2_CID_MPEG_MFC51_VIDEO_FRAME_RATE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC51_VIDEO_FRAME_RATE (%d)\n", ctrl->value);
		apv_qm_data_update_op_rate(accessor->qos_manager, &ctx->qos_data, ctrl->value, 0);
		if (ctx->qos_data.rt == APV_RT) {
			apv_qm_data_update_framerate(accessor->qos_manager, &ctx->qos_data,
				apv_fps_get_rate(&ctx->ts_fps), apv_bufps_get_rate(&ctx->srcq_fps));
			apv_qm_check_rt_resource(accessor->qos_manager,
				&ctx->qos_data, ctx->ctx_id);
		}
		break;
	case V4L2_CID_MPEG_VIDEO_QOS_RATIO:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_QOS_RATIO (%d)\n", ctrl->value);
		apv_qos_data_set_qos_ratio(&ctx->qos_data, ctrl->value);
		break;
	case V4L2_CID_MPEG_MFC_SET_DYNAMIC_DPB_MODE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC_SET_DYNAMIC_DPB_MODE (%d)\n", ctrl->value);
		/* Dummy */
		break;
	case V4L2_CID_MPEG_MFC_SET_USER_SHARED_HANDLE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC_SET_USER_SHARED_HANDLE (%d)\n", ctrl->value);
		if (ctx_dec->sh_handle_dpb.fd == -1) {
			ctx_dec->sh_handle_dpb.fd = ctrl->value;
			if (apv_get_ush(&ctx_dec->sh_handle_dpb, "DPB")) {
				apv_debug_leave();
				return -EINVAL;
			}
		}
		break;
	case V4L2_CID_MPEG_MFC_HDR_USER_SHARED_HANDLE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC_HDR_USER_SHARED_HANDLE (%d)\n", ctrl->value);
		if (ctx_dec->sh_handle_hdr.fd == -1) {
			ctx_dec->sh_handle_hdr.fd = ctrl->value;
			if (apv_get_ush(&ctx_dec->sh_handle_hdr, "HDR10+"))
				apv_init_ush(&ctx_dec->sh_handle_hdr);
		}
		break;
	case V4L2_CID_MPEG_VIDEO_SKIP_LAZY_UNMAP:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_SKIP_LAZY_UNMAP (%d)\n", ctrl->value);
		/* TO-DO */
		ctx->skip_lazy_unmap = ctrl->value;
		break;
	default:
		ret = ctx->pbc.c_ops->set_ctx_ctrl_val(&ctx->pbc, ctrl);
		if (ret)
			apv_err_ctx("[CTRLS] Invalid CID (%#x)\n", ctrl->id);
		break;
	}

	apv_debug_leave();
	return ret;
}

static void __apv_ctx_dec_set_default_options(apv_ctx_dec *ctx_dec)
{
	apv_dec_regs *dec = &ctx_dec->dec_regs;

	if (ctx_dec->hdr10_plus_full)
		dec->dec_option.metadata_enable = APV_D_METADATA_ENABLE;
	else
		dec->dec_option.metadata_enable = APV_D_METADATA_DISABLE;

	dec->dec_option.stride_size_align = APV_D_STRIDE_SIZE_ALIGN_16B;

	dec->debug_info.crc_ctrl = APV_D_DEBUG_INFO_DISABLE_CRC;
	dec->debug_info.dpb_clear_enable = APV_D_DEBUG_INFO_DONT_CLEAR_DPB;
}

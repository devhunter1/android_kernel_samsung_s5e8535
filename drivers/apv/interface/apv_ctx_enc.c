// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/interface/apv_ctx_enc.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_ctx_enc.h"

#include "control/apv_task_streaming.h"
#include "hal/apv_ctrl_enc.h"
#include "hal/apv_regs_api.h"
#include "hal/apv_regs_data.h"
#include "base/apv_hdr.h"
#include "base/apv_media.h"
#include "base/apv_queue.h"
#include "base/apv_regs.h"
#include "base/apv_rate.h"
#include "helper/apv_debug.h"

static int __apv_ctx_enc_start_streaming(apv_ctx *ctx, apv_queue_position pos);
static int __apv_ctx_enc_stop_streaming(apv_ctx *ctx, apv_queue_position pos);
static int __apv_ctx_enc_qbuf(apv_ctx *ctx, apv_queue_position pos, apv_buf *buf);
static apv_exception __apv_ctx_enc_handle_exception_i(apv_ctx *ctx);
static void __apv_ctx_enc_handle_bufs_i(apv_ctx *ctx);
static apv_task_done_type __apv_ctx_enc_setup_frame_start_task_i(apv_ctx *ctx);
static void __apv_ctx_enc_print_enc_params(apv_ctx *ctx);
static void __apv_ctx_enc_strm_compose_done_cb(unsigned long arg, apv_tile_cmp_work *t_work);
static void __apv_ctx_enc_wait_for_tile_work_done_b(apv_ctx *ctx);
static void __apv_ctx_enc_wait_for_tile_work_delay_done_b(apv_ctx *ctx);


void apv_ctx_enc_probe(apv_ctx_enc *ctx_enc, struct device *dev, void __iomem *base,
	apv_scheduler *s, apv_api *a, struct mutex *mutex, int no, apv_codec_type t,
	struct video_device *vdev, apv_mem_manager *mm, apv_qos_manager *qm,
	apv_platdata *p, apv_debugfs *d, apv_pm *pm, apv_tile_composer *tc)
{
	apv_ctx *ctx = (apv_ctx *)ctx_enc;

	apv_debug_enter();

	apv_ctx_probe(ctx, dev, base, s, a, mutex, no, t, vdev, mm, qm, p, d, pm);

	ctx->pbc.c_ops = apv_get_enc_ctrl_ops();
	ctx->pbc.base = base;

	ctx->start_streaming = __apv_ctx_enc_start_streaming;
	ctx->stop_streaming = __apv_ctx_enc_stop_streaming;
	ctx->qbuf = __apv_ctx_enc_qbuf;
	ctx->handle_exception_i = __apv_ctx_enc_handle_exception_i;
	ctx->handle_bufs_i = __apv_ctx_enc_handle_bufs_i;
	ctx->setup_frame_start_task_i = __apv_ctx_enc_setup_frame_start_task_i;
	ctx->wait_for_tile_work_done_b = NULL;

	ctx_enc->tile_composer = tc;

	apv_debug_leave();
}

void apv_ctx_enc_remove(apv_ctx_enc *ctx_enc)
{
	apv_debug_enter();

	apv_ctx_remove((apv_ctx *)ctx_enc);

	apv_debug_leave();
}

static int __apv_ctx_enc_alloc_strm_work_delay(apv_ctx_enc *ctx_enc, apv_accessor *accessor,
	unsigned int img_width, unsigned int img_height)
{
	apv_ctx *ctx = (apv_ctx *)ctx_enc;
	size_t size;
	int ret = 0;

	apv_debug_enter();

	size = apv_get_tile_strm_delay_buf_size(img_width, img_height);

	if (ctx_enc->t_work[0].tile_strm_buf.buftype == APVBUF_INVALID) {
		ret = apv_alloc_tile_strm_buffer(accessor->mem_manager, &ctx_enc->t_work[0].tile_strm_buf, size);
		if (ret != 0) {
			apv_err_ctx("apv_alloc_tile_strm_buffer(size = %zu) failed.\n", size);
			apv_dump_info_n_stop_debug_mode(accessor->regs_base, 0,
				"apv_alloc_tile_strm_buffer failed.\n");
			apv_debug_leave();
			return ret;
		}
	}

	apv_debug_leave();

	return ret;
}

static int __apv_ctx_enc_alloc_strm_work(apv_ctx_enc *ctx_enc, apv_accessor *accessor,
	unsigned int img_width, unsigned int img_height)
{
	apv_ctx *ctx = (apv_ctx *)ctx_enc;
	apv_enc_regs *enc = &ctx_enc->enc_regs;
	unsigned int n_r_tiles, n_c_tiles;
	apv_mem_manager *mm = accessor->mem_manager;
	size_t size;
	int ret = 0;

	apv_debug_enter();

	size = apv_get_tile_strm_buf_size(img_width, img_height);

	if (ctx_enc->t_work[0].tile_strm_buf.buftype == APVBUF_INVALID) {
		ret = apv_alloc_tile_strm_buffer(mm, &ctx_enc->t_work[0].tile_strm_buf, size);
		if (ret != 0) {
			apv_err_ctx("apv_alloc_tile_strm_buffer(size = %zu) failed.\n", size);
			apv_dump_info_n_stop_debug_mode(accessor->regs_base, 0,
				"apv_alloc_tile_strm_buffer failed.\n");
			apv_debug_leave();
			return ret;
		}
	}

	if (ctx_enc->t_work[1].tile_strm_buf.buftype == APVBUF_INVALID) {
		ret = apv_alloc_tile_strm_buffer(mm, &ctx_enc->t_work[1].tile_strm_buf, size);
		if (ret != 0) {
			apv_err_ctx("apv_alloc_tile_strm_buffer(size = %zu) failed.\n", size);
			apv_dump_info_n_stop_debug_mode(accessor->regs_base, 0,
				"apv_alloc_tile_strm_buffer failed.\n");
			apv_debug_leave();
			goto err_stream_buf1;
		}
	}

	if (enc->frame_info_1.enable_strm_copy_by_fw == APV_E_ENABLE_STRM_COPY_BY_DRV) {
		n_r_tiles = enc->frame_info_1.num_row_tile_minus1 + 1;
		n_c_tiles = enc->frame_info_1.num_col_tile_minus1 + 1;

		size = apv_get_tile_strm_size_info_buf_size(n_r_tiles * n_c_tiles);

		ctx_enc->t_work[0].n_row_tiles = ctx_enc->t_work[1].n_row_tiles = n_r_tiles;
		ctx_enc->t_work[0].n_col_tiles = ctx_enc->t_work[1].n_col_tiles = n_c_tiles;

		if (ctx_enc->t_work[0].tile_strm_size_info_buf.buftype == APVBUF_INVALID) {
			ret = apv_alloc_tile_strm_size_info_buffer(mm,
				&ctx_enc->t_work[0].tile_strm_size_info_buf, size);
			if (ret != 0) {
				apv_err_ctx("apv_alloc_tile_strm_size_info_buffer(size = %zu) failed.\n", size);
				apv_dump_info_n_stop_debug_mode(accessor->regs_base, 0,
					"apv_alloc_tile_strm_size_info_buffer failed.\n");
				apv_debug_leave();
				goto err_info_buf0;
			}
		}

		if (ctx_enc->t_work[1].tile_strm_size_info_buf.buftype == APVBUF_INVALID) {
			ret = apv_alloc_tile_strm_size_info_buffer(mm,
				&ctx_enc->t_work[1].tile_strm_size_info_buf, size);
			if (ret != 0) {
				apv_err_ctx("apv_alloc_tile_strm_size_info_buffer(size = %zu) failed.\n", size);
				apv_dump_info_n_stop_debug_mode(accessor->regs_base, 0,
					"apv_alloc_tile_strm_size_info_buffer failed.\n");
				apv_debug_leave();
				goto err_info_buf1;
			}
		}
	}

	apv_debug_leave();

	return ret;

err_info_buf1:
	if (ctx_enc->t_work[0].tile_strm_size_info_buf.buftype != APVBUF_INVALID)
		apv_release_tile_strm_size_info_buffer(mm, &ctx_enc->t_work[0].tile_strm_size_info_buf);
err_info_buf0:
	if (ctx_enc->t_work[1].tile_strm_buf.buftype != APVBUF_INVALID)
		apv_release_tile_strm_buffer(mm, &ctx_enc->t_work[1].tile_strm_buf);
err_stream_buf1:
	if (ctx_enc->t_work[0].tile_strm_buf.buftype != APVBUF_INVALID)
		apv_release_tile_strm_buffer(mm, &ctx_enc->t_work[0].tile_strm_buf);

	return ret;
}

static void __apv_ctx_enc_release_strm_work(apv_ctx_enc *ctx_enc, apv_mem_manager *mm)
{
	apv_debug_enter();

	if (ctx_enc->t_work[0].tile_strm_buf.buftype != APVBUF_INVALID)
		apv_release_tile_strm_buffer(mm, &ctx_enc->t_work[0].tile_strm_buf);

	if (ctx_enc->t_work[0].tile_strm_size_info_buf.buftype != APVBUF_INVALID)
		apv_release_tile_strm_size_info_buffer(mm, &ctx_enc->t_work[0].tile_strm_size_info_buf);

	if (ctx_enc->t_work[1].tile_strm_buf.buftype != APVBUF_INVALID)
		apv_release_tile_strm_buffer(mm, &ctx_enc->t_work[1].tile_strm_buf);

	if (ctx_enc->t_work[1].tile_strm_size_info_buf.buftype != APVBUF_INVALID)
		apv_release_tile_strm_size_info_buffer(mm, &ctx_enc->t_work[1].tile_strm_size_info_buf);

	apv_debug_leave();
}

static void __apv_ctx_enc_init_strm_work(apv_ctx_enc *ctx_enc)
{
	apv_debug_enter();

	ctx_enc->t_work[0].busy = false;

	memset(&ctx_enc->t_work[0].tile_strm_buf, 0, sizeof(apv_special_buf));
	ctx_enc->t_work[0].tile_strm_buf.buftype = APVBUF_INVALID;

	memset(&ctx_enc->t_work[0].tile_strm_size_info_buf, 0, sizeof(apv_special_buf));
	ctx_enc->t_work[0].tile_strm_size_info_buf.buftype = APVBUF_INVALID;

	apv_tile_composer_init_work(ctx_enc->tile_composer, &ctx_enc->t_work[0]);
	ctx_enc->t_work[0].id = 0;
	ctx_enc->t_work[0].cb = __apv_ctx_enc_strm_compose_done_cb;
	ctx_enc->t_work[0].cb_arg = (unsigned long)ctx_enc;


	ctx_enc->t_work[1].busy = false;

	memset(&ctx_enc->t_work[1].tile_strm_buf, 0, sizeof(apv_special_buf));
	ctx_enc->t_work[1].tile_strm_buf.buftype = APVBUF_INVALID;

	memset(&ctx_enc->t_work[1].tile_strm_size_info_buf, 0, sizeof(apv_special_buf));
	ctx_enc->t_work[1].tile_strm_size_info_buf.buftype = APVBUF_INVALID;

	apv_tile_composer_init_work(ctx_enc->tile_composer, &ctx_enc->t_work[1]);
	ctx_enc->t_work[1].id = 1;
	ctx_enc->t_work[1].cb = __apv_ctx_enc_strm_compose_done_cb;
	ctx_enc->t_work[1].cb_arg = (unsigned long)ctx_enc;

	ctx_enc->cur_t_work = &ctx_enc->t_work[0];
	ctx_enc->next_strm_work_idx = 1;

	apv_debug_leave();
}

static void __apv_ctx_enc_deinit_strm_work(apv_ctx_enc *ctx_enc, apv_mem_manager *mm)
{
	apv_debug_enter();

	if (ctx_enc->t_work[0].busy) {
		apv_tile_composer_cancel(ctx_enc->tile_composer, &ctx_enc->t_work[0]);
	}

	ctx_enc->t_work[0].busy = false;


	if (ctx_enc->t_work[1].busy) {
		apv_tile_composer_cancel(ctx_enc->tile_composer, &ctx_enc->t_work[1]);
	}

	ctx_enc->t_work[1].busy = false;


	__apv_ctx_enc_release_strm_work(ctx_enc, mm);

	ctx_enc->cur_t_work = NULL;
	ctx_enc->next_strm_work_idx = 0;

	apv_debug_leave();
}

static inline bool __apv_ctx_enc_strm_work_ready_m(apv_ctx *ctx)
{
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;
	bool busy = ctx_enc->t_work[ctx_enc->next_strm_work_idx].busy;

	return (busy == false);
}

static inline bool __apv_ctx_enc_strm_work_is_free(apv_ctx *ctx)
{
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;
	unsigned idx = (ctx_enc->next_strm_work_idx + 1) % 2;
	bool busy;

	busy = (ctx_enc->t_work[ctx_enc->next_strm_work_idx].busy)
			|| (ctx_enc->t_work[idx].busy);

	return (busy == false);
}

static inline bool __apv_ctx_enc_strm_work_is_busy(apv_ctx *ctx)
{
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;
	unsigned idx = (ctx_enc->next_strm_work_idx + 1) % 2;
	bool busy;

	busy = (ctx_enc->t_work[ctx_enc->next_strm_work_idx].busy)
			|| (ctx_enc->t_work[idx].busy);

	return (busy == true);
}

static void __apv_ctx_enc_notify_tile_work_done(apv_ctx *ctx)
{
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;

	apv_debug_enter();

	if (atomic_read(&ctx_enc->wait_for_tile_work_done)) {
		if (__apv_ctx_enc_strm_work_is_free(ctx)) {
			apv_debug_ctx(2, "wake up the thread in wait_for_tile_work_done fn.\n");

			ctx_enc->waitable.wakeup_waitable(&ctx_enc->waitable);
			atomic_set(&ctx_enc->wait_for_tile_work_done, 0);
		}
	}

	apv_debug_leave();
}

void apv_ctx_enc_init(apv_ctx_enc *ctx_enc, const struct vb2_ops *ops, apv_enc_default_params *p)
{
	apv_accessor *accessor = (apv_accessor *)ctx_enc;
	apv_ctx *ctx = (apv_ctx *)ctx_enc;
	apv_task_streaming *stask;
	apv_task_enc_frame *etask;

	apv_debug_enter();

	apv_ctx_init(ctx, ops);

	ctx->pbc.c_ops = apv_get_enc_ctrl_ops();
	ctx->pbc.c_ops->init_ctx_ctrls(&ctx->pbc, apv_enc_src_ctrl_list, SIZE_ENC_SRC_CTRL_LIST,
		apv_enc_dst_ctrl_list, SIZE_ENC_DST_CTRL_LIST);

	memset(&ctx_enc->enc_regs, 0, sizeof(apv_enc_regs));
	apv_regs_data_fill_e_default_params(&ctx_enc->enc_regs, p);

	memset(&ctx_enc->scratch_buf, 0, sizeof(apv_special_buf));
	ctx_enc->scratch_buf.buftype = APVBUF_INVALID;

	memset(&ctx_enc->dst_info, 0, sizeof(apv_strm_info));
	memset(&ctx_enc->src_img_info, 0, sizeof(apv_img_info));

	ctx_enc->dst_buf_size = 0;

	__apv_ctx_enc_init_strm_work(ctx_enc);
	if (ctx_enc->enc_regs.enc_options.strm_copy_by_fw_delay)
		ctx->wait_for_tile_work_done_b = __apv_ctx_enc_wait_for_tile_work_delay_done_b;
	else
		ctx->wait_for_tile_work_done_b = __apv_ctx_enc_wait_for_tile_work_done_b;
	ctx_enc->delayed_strm_copy = 0;
	ctx_enc->need_to_use_empty_src = 0;
	apv_waitable_init(&ctx_enc->waitable);
	atomic_set(&ctx_enc->wait_for_tile_work_done, 0);

	apv_task_enc_seq_init(&ctx_enc->task_enc_seq, ctx->ctx_id, ctx->sched, ctx->api,
		APV_TASK_SYSTEM, APV_TASK_TYPE_ENC_SEQ);
	apv_task_enc_seq_set_data(&ctx_enc->task_enc_seq, &accessor->com_regs, &ctx_enc->enc_regs);

	etask = &ctx_enc->task_enc_frame;
	stask = (apv_task_streaming *)&ctx_enc->task_enc_frame;

	apv_task_enc_frame_init(etask, ctx->ctx_id, ctx->sched, ctx->api,
		APV_TASK_REAL_TIME, APV_TASK_TYPE_ENC_FRAME);
	apv_task_enc_frame_set_data(etask, &accessor->com_regs, &ctx_enc->enc_regs);
	apv_task_streaming_set_fd_cb(stask, apv_ctx_handle_frame_done_cb_i, (unsigned long)ctx_enc);

	ctx->task_seq = (apv_task_oneshot *)&ctx_enc->task_enc_seq;
	ctx->task_frame = (apv_task_streaming *)&ctx_enc->task_enc_frame;

	apv_init_ush_w_size(&ctx_enc->sh_handle_hdr, sizeof(hdr10_plus_meta) * APV_MAX_BUFFERS);

	apv_debug_leave();
}

void apv_ctx_enc_deinit(apv_ctx_enc *ctx_enc)
{
	apv_accessor *accessor = (apv_accessor *)ctx_enc;
	apv_ctx *ctx = (apv_ctx *)ctx_enc;

	apv_debug_enter();

	apv_ctx_deinit(ctx);

	ctx->pbc.c_ops->cleanup_ctx_ctrls(&ctx->pbc);

	apv_task_enc_seq_deinit(&ctx_enc->task_enc_seq);

	apv_task_enc_frame_deinit(&ctx_enc->task_enc_frame);

	apv_cleanup_ush(&ctx_enc->sh_handle_hdr);

	if (ctx_enc->scratch_buf.buftype != APVBUF_INVALID) {
		apv_release_scratch_buffer(accessor->mem_manager, &ctx_enc->scratch_buf);
	}

	__apv_ctx_enc_deinit_strm_work(ctx_enc, accessor->mem_manager);
	apv_waitable_deinit(&ctx_enc->waitable);
	atomic_set(&ctx_enc->wait_for_tile_work_done, 0);

	apv_debug_leave();
}

static inline void __apv_ctx_enc_common_setup(apv_ctx_enc *ctx_enc)
{
	apv_accessor *accessor = (apv_accessor *)ctx_enc;
	apv_ctx *ctx = (apv_ctx *)ctx_enc;
	apv_enc_regs *enc = &ctx_enc->enc_regs;
	apv_img_info *img_info = &ctx_enc->src_img_info;
	unsigned int img_width, img_height, crop_width, crop_height;

	apv_debug_enter();

	accessor->com_regs.instance_id = apv_ctx_get_instance_id(ctx);
	apv_debug_ctx(2, "instance_id = %d\n", accessor->com_regs.instance_id);
	APV_TRACE_CTX("instance_id = %d\n", accessor->com_regs.instance_id);

	apv_regs_data_fill_pixel_format(&accessor->com_regs.pixel_format, apv_queue_get_fourcc(&ctx->srcq));

	img_width = apv_img_info_get_width(img_info);
	img_height = apv_img_info_get_height(img_info);
	crop_width = apv_img_info_get_crop_width(img_info);
	crop_height = apv_img_info_get_crop_height(img_info);
	apv_debug_ctx(2, "resolution (%d x %d) with crop (%d x %d)\n", img_width, img_height, crop_width, crop_height);

	apv_regs_data_fill_e_resolution(enc, crop_width, crop_height);
	apv_regs_data_fill_e_offset(enc, apv_img_info_get_crop_top(img_info), apv_img_info_get_crop_left(img_info));

	apv_debug_leave();
}

static int __apv_ctx_enc_setup_seq_start(apv_ctx_enc *ctx_enc)
{
	apv_accessor *accessor = (apv_accessor *)ctx_enc;
	apv_ctx *ctx = (apv_ctx *)ctx_enc;
	apv_enc_regs *enc = &ctx_enc->enc_regs;
	apv_img_info *img_info = &ctx_enc->src_img_info;
	unsigned int img_width, img_height;
	size_t size;
	int ret = 0;

	apv_debug_enter();

	__apv_ctx_enc_common_setup(ctx_enc);

	img_width = apv_img_info_get_width(img_info);
	img_height = apv_img_info_get_height(img_info);
	apv_info_ctx("resolution (%d x %d) with crop (%d x %d)\n", img_width, img_height,
		apv_img_info_get_crop_width(img_info), apv_img_info_get_crop_height(img_info));

	if (ctx_enc->scratch_buf.buftype == APVBUF_INVALID) {
		size = apv_get_scratch_buf_size(apv_img_info_get_fourcc(img_info), img_width, img_height);

		if (size != 0) {
			ret = apv_alloc_scratch_buffer(accessor->mem_manager, &ctx_enc->scratch_buf, size);
			if (ret != 0) {
				apv_err_ctx("apv_alloc_scratch_buffer() failed.\n");
				apv_dump_info_n_stop_debug_mode(accessor->regs_base, 0,
					"apv_alloc_scratch_buffer() failed.\n");

				apv_debug_leave();
				return ret;
			}

			apv_regs_data_fill_e_scratch_buf(enc, size, &ctx_enc->scratch_buf);
		}
	}

	if (enc->enc_options.strm_copy_by_fw_delay) {
		ret = __apv_ctx_enc_alloc_strm_work_delay(ctx_enc, accessor, img_width, img_height);
		apv_regs_data_fill_e_tile_strm_buf(enc, &ctx_enc->t_work[0].tile_strm_buf);
	} else {
		ret = __apv_ctx_enc_alloc_strm_work(ctx_enc, accessor, img_width, img_height);
	}

	apv_debug_leave();
	return ret;
}

static int __apv_ctx_enc_add_seq_start_task_b(apv_ctx_enc *ctx_enc)
{
	int ret = 0;
	apv_task_owner *owner = (apv_task_owner *)ctx_enc;
	apv_ctx *ctx = (apv_ctx *)ctx_enc;
	apv_task *task = (apv_task *)&ctx_enc->task_enc_seq;
	apv_accessor *accessor = (apv_accessor *)ctx_enc;

	apv_debug_enter();

	ret = __apv_ctx_enc_setup_seq_start(ctx_enc);
	if (ret < 0) {
		return ret;
	}

	__apv_ctx_enc_print_enc_params(ctx);

	owner->add_task(task);
	apv_debug_ctx(2, "added the seq task\n");

	apv_debug_ctx(2, "start waiting APV_R2H_CMD_RET_SEQ_DONE\n");
	ret = owner->wait_task(owner, task);
	if (ret < 0) {
		apv_err_ctx("SEQ_DONE wait timeout\n");
		apv_dump_info_n_stop_always(accessor->regs_base, "SEQ_DONE wait timeout\n");
	}
	apv_debug_ctx(2, "finished waiting APV_R2H_CMD_RET_SEQ_DONE\n");

	apv_ctx_set_state(ctx, APVINST_RUNNABLE);

	apv_debug_leave();
	return ret;
}

static void __apv_ctx_enc_setup_frame_start_m(apv_ctx_enc *ctx_enc)
{
	apv_accessor *accessor = (apv_accessor *)ctx_enc;
	apv_ctx *ctx = (apv_ctx *)ctx_enc;
	apv_enc_regs *enc = &ctx_enc->enc_regs;
	apv_img_info *img_info = &ctx_enc->src_img_info;
	hdr10_plus_meta *src_sei_meta;
	apv_buf *buf = NULL;
	unsigned int index = 0;

	apv_debug_enter();

	__apv_ctx_enc_common_setup(ctx_enc);

	accessor->com_regs.h2r_command.cache_flush_flag = APV_H2R_CMD_CACHE_FLUSH_FLAG_X;
	accessor->com_regs.timeout_value = apv_qm_get_timeout_value(accessor->qos_manager);

	if (ctx_enc->need_to_use_empty_src) {
		apv_info_ctx("[DPB] Set SRC empty for delayed copy stream\n");
		APV_TRACE_CTX("Set SRC empty\n");
	} else {
		buf = apv_get_buf(&ctx->srcq);
		if (buf) {
			apv_regs_data_fill_e_src_info(enc, buf, img_info);

			index = buf->vb.vb2_buf.index;
			apv_debug_ctx(2, "[DPB] Set SRC[%d], addr: 0x%08llx\n", index, buf->addr[0]);
			APV_TRACE_CTX("Set SRC[%d], addr: 0x%08llx\n", index, buf->addr[0]);

			if (ctx_enc->sh_handle_hdr.fd == -1) {
				apv_debug_ctx(2, "[HDR+] there is no handle for SEI meta\n");
			} else {
				src_sei_meta = (hdr10_plus_meta *)ctx_enc->sh_handle_hdr.vaddr + index;
				if (src_sei_meta->valid)
				{
					apv_debug_ctx(2, "[HDR+] there is valid SEI meta data in buf[%d]\n", index);

					apv_regs_data_fill_e_hdr10_info(enc, src_sei_meta);
				}
			}
		}
	}

	if (!enc->enc_options.strm_copy_by_fw_delay)
		apv_regs_data_fill_e_tile_strm_buf(enc,
			&ctx_enc->t_work[ctx_enc->next_strm_work_idx].tile_strm_buf);

	if (enc->frame_info_1.enable_strm_copy_by_fw == APV_E_ENABLE_STRM_COPY_BY_FW) {
		buf = apv_get_buf(&ctx->dstq);

		apv_debug_ctx(2, "[CPB] Set DST[%d], addr: 0x%08llx\n",
			buf->vb.vb2_buf.index, buf->addr[0]);
		APV_TRACE_CTX("Set DST[%d], addr: 0x%08llx\n",
			buf->vb.vb2_buf.index, buf->addr[0]);

		apv_regs_data_fill_e_strm_buf(enc, buf);
	} else if (enc->frame_info_1.enable_strm_copy_by_fw == APV_E_ENABLE_STRM_COPY_BY_DRV) {
		apv_regs_data_fill_e_tile_strm_size_info_buf(enc,
			&ctx_enc->t_work[ctx_enc->next_strm_work_idx].tile_strm_size_info_buf);
	}

	ctx_enc->cur_t_work = &ctx_enc->t_work[ctx_enc->next_strm_work_idx];
	ctx_enc->cur_t_work->busy = true;

	ctx_enc->next_strm_work_idx = (ctx_enc->next_strm_work_idx + 1) % 2;
	apv_debug_ctx(2, "ctx_enc->next_strm_work_idx = %d\n", ctx_enc->next_strm_work_idx);

	ctx->pbc.c_ops->apply_ctrls_val(&ctx->pbc, (void *)enc, index);

	apv_debug_leave();
}

static void __apv_ctx_enc_handle_empty_last_frame_m(apv_ctx *ctx)
{
	apv_debug_enter();

	apv_ctx_handle_empty_last_frame_m(ctx, false);

	apv_debug_leave();
}

static bool __apv_ctx_enc_queues_ready_m(apv_ctx *ctx)
{
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;
	bool ret = false;

	bool srcq_bigger_than_0 = apv_queue_get_count(&ctx->srcq) > 0;
	bool dstq_bigger_than_0 = apv_queue_get_count(&ctx->dstq) > 0;
	bool srcq_streamon = apv_queue_is_streamon(&ctx->srcq);
	bool dstq_streamon = apv_queue_is_streamon(&ctx->dstq);

	apv_debug_enter();

	apv_debug_ctx(2, "srcq_bigger_than_0 = %d\n", srcq_bigger_than_0);
	apv_debug_ctx(2, "dstq_bigger_than_0 = %d\n", dstq_bigger_than_0);
	apv_debug_ctx(2, "srcq_streamon = %d\n", srcq_streamon);
	apv_debug_ctx(2, "dstq_streamon = %d\n", dstq_streamon);

	if (srcq_streamon & dstq_streamon
		&& srcq_bigger_than_0 && dstq_bigger_than_0) {
		if (apv_buf_check_e_empty_last_frame(apv_get_buf(&ctx->srcq))) {
			apv_debug_ctx(2, "Empty last frame is on top.\n");
			apv_ctx_set_state(ctx, APVINST_FINISHED);
			ret = false;

			__apv_ctx_enc_handle_empty_last_frame_m(ctx);
		} else if (apv_buf_check_flag(apv_get_buf(&ctx->srcq), APV_FLAG_ENC_SRC_FAKE) &&
					!apv_buf_check_flag(apv_get_buf(&ctx->srcq), APV_FLAG_ENC_CSD)) {
			apv_debug_ctx(2, "Empty frame is on top.\n");
			apv_ctx_set_state(ctx, APVINST_FINISHED);
			ret = false;
		} else {
			apv_debug_ctx(2, "Queues are ready\n");
			ret = true;
		}
	} else if (ctx_enc->need_to_use_empty_src && dstq_bigger_than_0) {
		apv_debug_ctx(2, "ready to run for delayed stream\n");
		ret = true;
	} else {
		apv_debug_ctx(2, "Queues are NOT ready\n");
		ret = false;
	}

	apv_debug_leave();
	return ret;
}

static int __apv_ctx_enc_try_add_frame_start_task(apv_ctx_enc *ctx_enc)
{
	apv_task_owner *owner = (apv_task_owner *)ctx_enc;
	apv_task *task = (apv_task *)&ctx_enc->task_enc_frame;
	apv_ctx *ctx = (apv_ctx *)ctx_enc;
	unsigned long flags;

	apv_debug_enter();

	apv_debug_ctx(8, "lock: ctx->slock\n");
	spin_lock_irqsave(&ctx->slock, flags);

	if (apv_ctx_equal_state(ctx, APVINST_RUNNABLE) && __apv_ctx_enc_queues_ready_m(ctx)) {
		if (__apv_ctx_enc_strm_work_ready_m(ctx)) {
			__apv_ctx_enc_setup_frame_start_m(ctx_enc);
			apv_ctx_set_state(ctx, APVINST_RUNNING);

			__apv_ctx_enc_print_enc_params(ctx);

			owner->add_task(task);
		} else {
			apv_err_ctx("No strm work is available. Double buffering is NOT enough.\n");
		}
	}

	spin_unlock_irqrestore(&ctx->slock, flags);
	apv_debug_ctx(8, "unlock: ctx->slock\n");

	apv_debug_leave();
	return 0;
}

static int __apv_ctx_enc_try_add_task(struct apv_ctx *ctx, apv_queue_position pos)
{
	int ret = 0;
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;
	bool dstq_streamon = apv_queue_is_streamon(&ctx->dstq);

	apv_debug_enter();

	if (apv_ctx_equal_state(ctx, APVINST_CLOSING) || apv_ctx_ls_or_e_state(ctx, APVINST_INIT)) {
		apv_debug_ctx(2, "ctx->state = %d\n", ctx->state);
		apv_debug_leave();
		return ret;
	}

	if (pos == QUEUE_SRC) {
		apv_debug_ctx(2, "QUEUE_SRC\n");
	} else if (pos == QUEUE_DST) {
		apv_debug_ctx(2, "QUEUE_DST\n");
	}

	if (apv_ctx_equal_state(ctx, APVINST_GOT_INST) /* first frame */
		|| apv_ctx_equal_state(ctx, APVINST_RES_CHANGING)) { /* dynamic change */
		if (dstq_streamon) {
			apv_debug_ctx(2, "ctx->state = %d\n", ctx->state);
			apv_debug_ctx(2, "dstq_streamon = %d\n", dstq_streamon);

			ret = __apv_ctx_enc_add_seq_start_task_b(ctx_enc);

			apv_debug_leave();
			return ret;
		}
	}

	__apv_ctx_enc_try_add_frame_start_task(ctx_enc);

	apv_debug_leave();
	return ret;
}

static int __apv_ctx_enc_start_streaming(apv_ctx *ctx, apv_queue_position pos)
{
	int ret = 0;

	apv_debug_enter();

	apv_debug(8, "lock: ctx->user_mutex\n");
	mutex_lock(&ctx->user_mutex);

	ret = apv_ctx_start_streaming(ctx, pos);
	if (ret == 0)
		ret = __apv_ctx_enc_try_add_task(ctx, pos);

	mutex_unlock(&ctx->user_mutex);
	apv_debug(8, "unlock: ctx->user_mutex\n");

	apv_debug_leave();
	return ret;
}

static int __apv_ctx_enc_stop_streaming(apv_ctx *ctx, apv_queue_position pos)
{
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;
	apv_task *task = (apv_task *)&ctx_enc->task_enc_frame;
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

static int __apv_ctx_enc_qbuf(apv_ctx *ctx, apv_queue_position pos, apv_buf *buf)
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
		if (apv_buf_check_e_data_last_frame(buf))
			apv_info_ctx("non-empty last frame is enqueued\n");
		if (apv_buf_check_e_empty_last_frame(buf))
			apv_info_ctx("empty last frame is enqueued\n");

		apv_debug_ctx(2, "QUEUE_SRC\n");
		apv_add_tail_buf(&ctx->srcq, buf);

		apv_ctx_src_qbuf(ctx, buf);
	} else if (pos == QUEUE_DST) {
		apv_debug_ctx(2, "QUEUE_DST\n");
		apv_add_tail_buf(&ctx->dstq, buf);
	}

	apv_debug_ctx(2, "[CPB] Q %s[%d], addr: 0x%08llx\n",
		pos == QUEUE_SRC ? "SRC" : "DST",
		buf->vb.vb2_buf.index, buf->addr[0]);
	APV_TRACE_CTX("Q %s[%d], addr:0x%08llx\n",
		pos == QUEUE_SRC ? "SRC" : "DST",
		buf->vb.vb2_buf.index, buf->addr[0]);

	ret = __apv_ctx_enc_try_add_task(ctx, pos);

	mutex_unlock(&ctx->user_mutex);
	apv_debug(8, "unlock: ctx->user_mutex\n");

	apv_debug_leave();
	return ret;
}

static apv_exception __apv_ctx_enc_handle_exception_i(apv_ctx *ctx)
{
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;
	apv_enc_regs *enc = &ctx_enc->enc_regs;
	apv_accessor *accessor = (apv_accessor *)ctx_enc;
	apv_task *task = (apv_task *)&ctx_enc->task_enc_frame;
	apv_object *obj = (apv_object *)accessor;
	apv_platdata *pdata = obj->pdata;
	bool buffer_full = false;
	unsigned long flags;
	int err;

	apv_debug_enter();

	err = apv_task_get_err_code(task);
	buffer_full = apv_regs_e_buffer_full(&accessor->com_regs);

	apv_debug_ctx(2, "err = %d\n", err);
	if (buffer_full)
		apv_info("buffer_full = %d\n", buffer_full);

	if (buffer_full) {
		apv_ctx_handle_unused_src_buf_i(ctx, APV_FLAG_CONSUMED_ONLY);

		apv_debug_ctx(8, "lock: ctx->slock\n");
		spin_lock_irqsave(&ctx->slock, flags);

		ctx_enc->cur_t_work->busy = false;

		if (enc->frame_info_1.enable_strm_copy_by_fw == APV_E_ENABLE_STRM_COPY_BY_DRV) {
			__apv_ctx_enc_notify_tile_work_done(ctx);
		}

		spin_unlock_irqrestore(&ctx->slock, flags);
		apv_debug_ctx(8, "unlock: ctx->slock\n");

		apv_debug_leave();
		return APV_E_ERR_BUT_GO;
	}

	if ((err != 0) && (err < APV_ERROR_FRAME_CONCEALED)) {
		apv_err_ctx("error(%d) occurred.\n", err);
		apv_dump_info_n_stop_debug_mode(accessor->regs_base, pdata->debug_mode,
			"error occurred.\n");

		apv_debug_leave();
		return APV_E_ERR_BUT_GO;
	}

	apv_debug_leave();
	return APV_E_NONE;
}

static bool __apv_ctx_enc_handle_src_buf_i(apv_ctx_enc *ctx_enc)
{
	apv_ctx *ctx = (apv_ctx *)ctx_enc;
	apv_enc_regs *enc = &ctx_enc->enc_regs;
	apv_buf *buf = NULL;
	unsigned int index;
	bool ret = false;

	apv_debug_enter();

	if (ctx_enc->need_to_use_empty_src) {
		apv_debug_ctx(2, "Return SRC empty by delayed last stream(empty src:%d, delay: %d)\n",
					  ctx_enc->need_to_use_empty_src, ctx_enc->delayed_strm_copy);
		ctx_enc->need_to_use_empty_src = 0;
		ctx_enc->delayed_strm_copy = 0;
		ret = true;
		apv_debug_leave();
		return ret;
	}

	buf = apv_get_del_buf(&ctx->srcq);
	if (!buf) {
		apv_err_ctx("no src buffer\n");
		apv_debug_leave();
		return ret;
	}

	index = buf->vb.vb2_buf.index;
	apv_debug_ctx(2, "[DPB] Return SRC[%d], addr: 0x%08llx\n", index, buf->addr[0]);
	APV_TRACE_CTX("Return SRC[%d], addr: 0x%08llx\n", index, buf->addr[0]);

	apv_debug_ctx(2, "Before vb2_buffer_done(0x%08llx, VB2_BUF_STATE_DONE);\n",
		(unsigned long long)&buf->vb.vb2_buf);

	ret = apv_buf_check_e_data_last_frame(buf);
	if (ret && enc->enc_options.strm_copy_by_fw_delay) {
		apv_debug_ctx(2, "The last frame has been detected and will be processed after a one-frame delay.\n");
		ctx_enc->need_to_use_empty_src = 1;
		ret = false;
	}

	vb2_buffer_done(&buf->vb.vb2_buf, VB2_BUF_STATE_DONE);

	apv_debug_leave();
	return ret;
}

static void __apv_ctx_enc_dst_buf_done_m(apv_ctx_enc *ctx_enc,
		apv_buf *buf, bool last_frame_done, int err_code, unsigned int strm_size)
{
	apv_ctx *ctx = (apv_ctx *)ctx_enc;

	apv_debug_enter();

	apv_debug_ctx(2, "[CPB] dst index: %d, addr[0]: 0x%08llx, buf->vir_addr[0]: 0x%08lx\n",
		buf->vb.vb2_buf.index, buf->addr[0], (unsigned long)buf->vir_addr[0]);
	apv_debug_ctx(2, "[CPB] strm_size = %d\n", strm_size);

	buf->vb.flags &= ~(V4L2_BUF_FLAG_KEYFRAME | V4L2_BUF_FLAG_PFRAME | V4L2_BUF_FLAG_BFRAME
		| V4L2_BUF_FLAG_ERROR);
	buf->vb.flags |= V4L2_BUF_FLAG_KEYFRAME;
	if (err_code) {
		buf->vb.flags |= V4L2_BUF_FLAG_ERROR;
	}

	apv_debug_ctx(2, "buf->vb.flags = %d\n", buf->vb.flags);

	vb2_set_plane_payload(&buf->vb.vb2_buf, 0, strm_size);
	apv_debug_print_strm(6, buf->vir_addr[0]);

	apv_buf_clear_flag(buf);

	apv_buf_set_flag(buf, APV_FLAG_IDR);

	if (last_frame_done) {
		apv_buf_set_flag(buf, APV_FLAG_LAST_FRAME);
		apv_debug_ctx(2, "last frame flag is set to output buffer.\n");
	}

	apv_debug_ctx(2, "Before vb2_buffer_done(0x%08llx, VB2_BUF_STATE_DONE);\n",
		(unsigned long long)&buf->vb.vb2_buf);

	if (last_frame_done) {
		apv_debug_ctx(2, "Last source/destination buffers are returned.\n");
		apv_ctx_set_state(ctx, APVINST_FINISHED);
	}

	vb2_buffer_done(&buf->vb.vb2_buf, VB2_BUF_STATE_DONE);

	apv_debug_leave();
}

static void __apv_ctx_enc_strm_compose_done_cb(unsigned long arg, apv_tile_cmp_work *t_work)
{
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)arg;
	apv_ctx *ctx = (apv_ctx *)ctx_enc;
	unsigned long flags;

	apv_debug_enter();

	__apv_ctx_enc_dst_buf_done_m(ctx_enc, t_work->buf, t_work->last_frame_done, t_work->error_code,
		t_work->strm_size);

	apv_debug_ctx(8, "lock: ctx->slock\n");
	spin_lock_irqsave(&ctx->slock, flags);

	t_work->busy = false;

	__apv_ctx_enc_notify_tile_work_done(ctx);

	spin_unlock_irqrestore(&ctx->slock, flags);
	apv_debug_ctx(8, "unlock: ctx->slock\n");

	__apv_ctx_enc_try_add_frame_start_task(ctx_enc);

	apv_debug_leave();
}

static void __apv_ctx_enc_handle_dst_buf_i(apv_ctx_enc *ctx_enc, bool last_frame_done)
{
	apv_ctx *ctx = (apv_ctx *)ctx_enc;
	apv_enc_regs *enc = &ctx_enc->enc_regs;
	apv_task *task = (apv_task *)&ctx_enc->task_enc_frame;
	apv_buf *buf = NULL;
	unsigned int index;

	apv_debug_enter();

	if (enc->enc_options.strm_copy_by_fw_delay && enc->strm_buf_info.strm_size == 0) {
		apv_debug_ctx(2, "there is no encoded stream by delayed stream copy\n");
		ctx_enc->delayed_strm_copy = 1;
		ctx_enc->cur_t_work->busy = false;
		return;
	}

	buf = apv_get_del_buf(&ctx->dstq);
	if (!buf) {
		apv_err_ctx("no dst buffer\n");
		apv_debug_leave();
		return;
	}

	index = buf->vb.vb2_buf.index;
	apv_debug_ctx(2, "[CPB] Return DST[%d], addr: 0x%08llx\n", index, buf->addr[0]);
	APV_TRACE_CTX("Return DST[%d], addr: 0x%08llx\n", index, buf->addr[0]);

	ctx->pbc.c_ops->retrieve_ctrls_val(&ctx->pbc, (void *)enc, index);

	if (enc->frame_info_1.enable_strm_copy_by_fw == APV_E_ENABLE_STRM_COPY_BY_DRV) {
		ctx_enc->cur_t_work->buf = buf;
		ctx_enc->cur_t_work->error_code = apv_task_get_err_code(task);
		ctx_enc->cur_t_work->last_frame_done = last_frame_done;

		apv_tile_composer_queue(ctx_enc->tile_composer, ctx_enc->cur_t_work);
	} else {
		__apv_ctx_enc_dst_buf_done_m(ctx_enc, buf, last_frame_done, apv_task_get_err_code(task),
				enc->strm_buf_info.strm_size);

		ctx_enc->cur_t_work->busy = false;
	}

	apv_debug_leave();
}

static void __apv_ctx_enc_handle_bufs_i(apv_ctx *ctx)
{
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;
	bool last_frame_done = false;

	apv_debug_enter();

	last_frame_done = __apv_ctx_enc_handle_src_buf_i(ctx_enc);

	__apv_ctx_enc_handle_dst_buf_i(ctx_enc, last_frame_done);

	apv_debug_leave();
}

static bool __apv_ctx_enc_ready_i(apv_ctx *ctx)
{
	bool ret = false;

	apv_debug_enter();

	apv_debug_ctx(2, "ctx->state = %d\n", ctx->state);

	if (apv_ctx_equal_state(ctx, APVINST_RUNNING)) {
		if (__apv_ctx_enc_queues_ready_m(ctx)) {
			if (__apv_ctx_enc_strm_work_ready_m(ctx)) {
				apv_debug_ctx(2, "ready to run\n");
				ret = true;
			} else {
				apv_err_ctx("No strm work is available. Double buffering is NOT enough.\n");

				if (apv_ctx_equal_state(ctx, APVINST_RUNNING)) {
					apv_ctx_set_state(ctx, APVINST_RUNNABLE);
				}

				apv_debug_ctx(2, "ctx->state = %d\n", ctx->state);
				ret = false;
			}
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

static apv_task_done_type __apv_ctx_enc_setup_frame_start_task_i(apv_ctx *ctx)
{
	apv_task_done_type ret = APV_TASK_DONE_ERR;

	apv_debug_enter();

	if (__apv_ctx_enc_ready_i(ctx)) {
		__apv_ctx_enc_setup_frame_start_m((apv_ctx_enc *)ctx);
		apv_debug_ctx(2, "APV_TASK_DONE_CONTINUE\n");
		ret = APV_TASK_DONE_CONTINUE;
	} else {
		apv_debug_ctx(2, "APV_TASK_DONE_STOP\n");
		ret = APV_TASK_DONE_STOP;
	}

	apv_debug_leave();
	return ret;
}

static void __apv_ctx_enc_wait_for_tile_work_delay_done_b(apv_ctx *ctx)
{
	apv_accessor *accessor = (apv_accessor *)ctx;
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;
	apv_task_owner *owner = (apv_task_owner *)ctx;
	apv_task *task = (apv_task *)&ctx_enc->task_enc_frame;
	int ret;

	apv_debug_enter();

	if (!ctx_enc->delayed_strm_copy) {
		apv_debug_ctx(3, "already handled the delayed copy stream.\n");
		apv_debug_leave();
		return;
	}

	if (atomic_read(&ctx->wait_for_frame_done)) {
		apv_err_ctx("it is trying double wait_for_frame_done.\n");
		apv_debug_leave();
		return;
	}

	if (apv_ctx_equal_state(ctx, APVINST_RUNNABLE)) {
		ctx_enc->need_to_use_empty_src = 1;
		if (__apv_ctx_enc_queues_ready_m(ctx) && __apv_ctx_enc_strm_work_ready_m(ctx)) {
			__apv_ctx_enc_setup_frame_start_m(ctx_enc);
			apv_ctx_set_state(ctx, APVINST_RUNNING);

			atomic_set(&ctx->wait_for_frame_done, 1);
			owner->add_task(task);
		} else {
			ctx_enc->need_to_use_empty_src = 0;
		}
	}

	if (atomic_read(&ctx->wait_for_frame_done)) {
		apv_debug_ctx(2, "start waiting for task to be finished.\n");
		ret = owner->wait_task(owner, task);
		if (ret < 0) {
			apv_err_ctx("FRAME_DONE wait timeout\n");
			apv_dump_info_n_stop_always(accessor->regs_base, "FRAME_DONE wait timeout\n");
		}

		atomic_set(&ctx->wait_for_frame_done, 0);
		apv_debug_ctx(2, "finished waiting APV_R2H_CMD_RET_FRAME_DONE (empty src %d, delay %d)\n",
						ctx_enc->need_to_use_empty_src, ctx_enc->delayed_strm_copy);
	}

	apv_debug_leave();
}

static void __apv_ctx_enc_wait_for_tile_work_done_b(apv_ctx *ctx)
{
	apv_accessor *accessor = (apv_accessor *)ctx;
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;
	unsigned long flags;
	int ret;

	apv_debug_enter();

	if (atomic_read(&ctx_enc->wait_for_tile_work_done)) {
		apv_err_ctx("it is trying double wait_for_tile_work_done.\n");
		apv_debug_leave();
		return;
	}

	apv_debug_ctx(8, "lock: ctx->slock\n");
	spin_lock_irqsave(&ctx->slock, flags);

	apv_debug_ctx(2, "ctx->instance_id = %d\n", ctx->instance_id);
	apv_debug_ctx(2, "ctx->state = %d\n", ctx->state);

	if (apv_ctx_state_is_open(ctx)) {
		if (__apv_ctx_enc_strm_work_is_busy(ctx)) {
			apv_debug_ctx(2, "need to wait tile_work done.\n");
			atomic_set(&ctx_enc->wait_for_tile_work_done, 1);
		} else {
			apv_debug_ctx(2, "no tile work is busy. no need to wait.\n");
		}
	}

	spin_unlock_irqrestore(&ctx->slock, flags);
	apv_debug_ctx(8, "unlock: ctx->slock\n");

	if (atomic_read(&ctx_enc->wait_for_tile_work_done)) {
		apv_debug_ctx(2, "start waiting for tile_work to be finished.\n");
		ret = ctx_enc->waitable.wait_waitable(&ctx_enc->waitable);
		if (ret < 0) {
			apv_err_ctx("tile_work wait timeout\n");
			apv_dump_info_n_stop_always(accessor->regs_base, "tile_work wait timeout\n");
		}
		apv_debug_ctx(2, "After ctx_enc->waitable.wait_waitable(&ctx_enc->waitable);\n");
	}

	apv_debug_leave();
}

/* Get ctrl */
int apv_ctx_enc_get_ctrl_val(apv_ctx *ctx, struct v4l2_control *ctrl, apv_platdata *pdata)
{
	int ret = 0;

	apv_debug_enter();

	switch (ctrl->id) {
	case V4L2_CID_MPEG_MFC_GET_EXT_INFO:
		ctrl->value = apv_media_enc_ext_info();
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC_GET_EXT_INFO (%d)\n", ctrl->value);
		break;
	case V4L2_CID_MPEG_MFC_GET_VERSION_INFO:
		ctrl->value = pdata->ip_ver;
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC_GET_VERSION_INFO (%d)\n", ctrl->value);
		break;
	case V4L2_CID_MPEG_VIDEO_PRIORITY:
		ctrl->value = apv_qos_data_get_prio(&ctx->qos_data);
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_PRIORITY (%d)\n", ctrl->value);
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
int apv_ctx_enc_set_ctrl_val(apv_ctx *ctx, struct v4l2_control *ctrl)
{
	int ret = 0;

	apv_debug_enter();

	ret = ctx->pbc.c_ops->set_ctx_ctrl_val(&ctx->pbc, ctrl);
	if (ret == 0) {
		apv_debug_leave();
		return ret;
	}

	ret = apv_ctx_enc_set_ctrl_param(ctx, ctrl);
	if (ret == 0) {
		apv_debug_leave();
		return ret;
	}

	apv_err_ctx("[CTRLS] Invalid CID (%#x)\n", ctrl->id);
	apv_debug_leave();
	return -EINVAL;
}

/* Set ctrl */
int apv_ctx_enc_set_ctrl_param(apv_ctx *ctx, struct v4l2_control *ctrl)
{
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;
	apv_accessor *accessor = (apv_accessor *)ctx;
	apv_enc_regs *enc = &ctx_enc->enc_regs;
	unsigned int tile_num;
	int ret = 0;

	apv_debug_enter();

	switch (ctrl->id) {
	case V4L2_CID_MPEG_VIDEO_APV_RC_FRAME_RATE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_APV_RC_FRAME_RATE (%d)\n", ctrl->value);
		apv_qos_data_set_rc_framerate(&ctx->qos_data, ctrl->value);
		enc->fps.frame_delta = FRAME_RATE_RESOLUTION / ctrl->value;
		enc->fps.frame_rate_resolution = FRAME_RATE_RESOLUTION;
		break;
	case V4L2_CID_MPEG_VIDEO_PRIORITY:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_PRIORITY (%d)\n", ctrl->value);
		apv_qm_data_update_user_prio(accessor->qos_manager, &ctx->qos_data, ctrl->value, 1);
		if (ctx->qos_data.rt == APV_RT) {
			apv_qm_data_update_framerate(accessor->qos_manager, &ctx->qos_data,
				apv_fps_get_rate(&ctx->ts_fps), apv_bufps_get_rate(&ctx->srcq_fps));
			apv_qm_check_rt_resource(accessor->qos_manager, &ctx->qos_data, ctx->ctx_id);
		}
		break;
	case V4L2_CID_MPEG_VIDEO_DROP_CONTROL:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_DROP_CONTROL (%d)\n", ctrl->value);
		/* It's supported by default */
		break;
	case V4L2_CID_MPEG_MFC51_VIDEO_FRAME_RATE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC51_VIDEO_FRAME_RATE (%d)\n", ctrl->value);
		apv_qm_data_update_op_rate(accessor->qos_manager, &ctx->qos_data, ctrl->value, 1);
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
	case V4L2_CID_MPEG_VIDEO_APV_TILE_Y_QP:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_APV_TILE_Y_QP (%d)\n", ctrl->value);
		enc->rc_ctrl.tile_qp = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_APV_TILE_CB_QP:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_APV_TILE_CB_QP (%d)\n", ctrl->value);
		enc->rc_ctrl.tile_cb_qp = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_APV_TILE_CR_QP:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_APV_TILE_CR_QP (%d)\n", ctrl->value);
		enc->rc_ctrl.tile_cr_qp = ctrl->value;
		break;
	case V4L2_CID_MPEG_MFC_HDR_USER_SHARED_HANDLE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC_HDR_USER_SHARED_HANDLE (%d)\n", ctrl->value);
		if (ctx_enc->sh_handle_hdr.fd == -1) {
			ctx_enc->sh_handle_hdr.fd = ctrl->value;
			if (apv_get_ush(&ctx_enc->sh_handle_hdr, "HDR10+"))
				apv_init_ush(&ctx_enc->sh_handle_hdr);
		}
		break;
	case V4L2_CID_MPEG_VIDEO_APV_PROFILE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_APV_PROFILE (%d)\n", ctrl->value);
		enc->frame_info_0.enc_profile = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_APV_LEVEL:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_APV_LEVEL (%d)\n", ctrl->value);
		enc->frame_info_0.enc_level = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_APV_BAND:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_APV_BAND (%d)\n", ctrl->value);
		enc->frame_info_0.band_idc = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_SEI_MAX_PIC_AVERAGE_LIGHT:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_SEI_MAX_PIC_AVERAGE_LIGHT (%d)\n", ctrl->value);
		enc->cont_light_level.max_pic_avg_light_level = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_SEI_MAX_CONTENT_LIGHT:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_SEI_MAX_CONTENT_LIGHT (%d)\n", ctrl->value);
		enc->cont_light_level.max_content_light_level = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_SEI_MAX_DISPLAY_LUMINANCE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_SEI_MAX_DISPLAY_LUMINANCE (%d)\n", ctrl->value);
		enc->disp_color_volume.max_disp_master_lumi = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_SEI_MIN_DISPLAY_LUMINANCE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_SEI_MIN_DISPLAY_LUMINANCE (%d)\n", ctrl->value);
		enc->disp_color_volume.min_disp_master_lumi = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_SEI_WHITE_POINT:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_SEI_WHITE_POINT (%d)\n", ctrl->value);
		enc->disp_color_volume.white_point = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_SEI_DISPLAY_PRIMARIES_0:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_SEI_DISPLAY_PRIMARIES_0 (%d)\n", ctrl->value);
		enc->disp_color_volume.display_primaries_0 = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_SEI_DISPLAY_PRIMARIES_1:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_SEI_DISPLAY_PRIMARIES_1 (%d)\n", ctrl->value);
		enc->disp_color_volume.display_primaries_1 = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_SEI_DISPLAY_PRIMARIES_2:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_SEI_DISPLAY_PRIMARIES_2 (%d)\n", ctrl->value);
		enc->disp_color_volume.display_primaries_2 = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_FULL_RANGE_FLAG:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_FULL_RANGE_FLAG (%d)\n", ctrl->value);
		enc->color_description.full_range_flag = ctrl->value;
		enc->color_description.colour_desc_present_flag = 1;
		break;
	case V4L2_CID_MPEG_VIDEO_MATRIX_COEFFICIENTS:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_MATRIX_COEFFICIENTS (%d)\n", ctrl->value);
		enc->color_description.matrix_coefficients = ctrl->value;
		enc->color_description.colour_desc_present_flag = 1;
		break;
	case V4L2_CID_MPEG_VIDEO_COLOUR_PRIMARIES:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_COLOUR_PRIMARIES (%d)\n", ctrl->value);
		enc->color_description.colour_primaries = ctrl->value;
		enc->color_description.colour_desc_present_flag = 1;
		break;
	case V4L2_CID_MPEG_VIDEO_TRANSFER_CHARACTERISTICS:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_TRANSFER_CHARACTERISTICS (%d)\n", ctrl->value);
		enc->color_description.transfer_characteristics = ctrl->value;
		enc->color_description.colour_desc_present_flag = 1;
		break;
	case V4L2_CID_MPEG_VIDEO_STATIC_INFO_ENABLE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_STATIC_INFO_ENABLE (%d)\n", ctrl->value);
		enc->frame_info_1.mastering_display_info_enable = ctrl->value;
		enc->frame_info_1.cll_info_enable = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_BITRATE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_BITRATE (%d)\n", ctrl->value);
		enc->bit_rate = ctrl->value;
		break;
	case V4L2_CID_MPEG_MFC51_VIDEO_PADDING:
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC51_VIDEO_PADDING (%d)\n", ctrl->value);
		enc->padding_ctrl.pad_ctrl = ctrl->value;
		break;
	case V4L2_CID_MPEG_MFC51_VIDEO_PADDING_YUV:
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC51_VIDEO_PADDING_YUV (%d)\n", ctrl->value);
		enc->padding_ctrl.luma_pad_val = (ctrl->value >> 16) & 0xff;
		enc->padding_ctrl.cb_pad_val = (ctrl->value >> 8) & 0xff;
		enc->padding_ctrl.cr_pad_val = (ctrl->value >> 0) & 0xff;
		break;
	case V4L2_CID_MPEG_VIDEO_FRAME_RC_ENABLE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_FRAME_RC_ENABLE (%d)\n", ctrl->value);
		enc->rc_ctrl.rc_enable = ctrl->value;
		break;
	case V4L2_CID_MPEG_VIDEO_APV_TILE_NUM_ROW:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_APV_TILE_NUM_ROW (%d)\n", ctrl->value);
		enc->frame_info_1.num_row_tile_minus1 = ctrl->value - 1;
		tile_num = (enc->frame_info_1.num_col_tile_minus1 + 1) * ctrl->value;
		apv_qos_data_set_tile_num(&ctx->qos_data, tile_num);
		break;
	case V4L2_CID_MPEG_VIDEO_APV_TILE_NUM_COL:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_APV_TILE_NUM_COL (%d)\n", ctrl->value);
		enc->frame_info_1.num_col_tile_minus1 = ctrl->value - 1;
		tile_num = (enc->frame_info_1.num_row_tile_minus1 + 1) * ctrl->value;
		apv_qos_data_set_tile_num(&ctx->qos_data, tile_num);
		break;
	case V4L2_CID_MPEG_VIDEO_MB_RC_ENABLE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_MB_RC_ENABLE (%d)\n", ctrl->value);
		/* Dummy */
		break;
	case V4L2_CID_MPEG_MFC51_VIDEO_RC_REACTION_COEFF:
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC51_VIDEO_RC_REACTION_COEFF (%d)\n", ctrl->value);
		/* Dummy */
		break;
	case V4L2_CID_MPEG_MFC51_VIDEO_FRAME_SKIP_MODE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_MFC51_VIDEO_FRAME_SKIP_MODE (%d)\n", ctrl->value);
		/* Dummy */
		break;
	case V4L2_CID_MPEG_VIDEO_GOP_SIZE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_GOP_SIZE (%d)\n", ctrl->value);
		/* Dummy */
		break;
	case V4L2_CID_MPEG_VIDEO_MULTI_SLICE_MODE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_MULTI_SLICE_MODE (%d)\n", ctrl->value);
		/* Dummy */
		break;
	case V4L2_CID_MPEG_VIDEO_HEADER_MODE:
		apv_debug_ctx(2, "V4L2_CID_MPEG_VIDEO_HEADER_MODE (%d)\n", ctrl->value);
		/* Dummy */
		break;
	default:
		apv_debug_ctx(2, "default: CID (0x%08x): value (%d)\n", ctrl->id, ctrl->value);
		ret = -1;
		break;
	}

	apv_debug_leave();
	return ret;
}

static void __apv_ctx_enc_print_enc_params(apv_ctx *ctx)
{
	apv_ctx_enc *ctx_enc = (apv_ctx_enc *)ctx;
	apv_enc_regs *enc = &ctx_enc->enc_regs;

	apv_debug_ctx(3, "strm_copy_by_fw_delay: %d", enc->enc_options.strm_copy_by_fw_delay);

	apv_debug_ctx(3, "tile_ext_qp_enable: %d", enc->rc_ctrl.tile_ext_qp_enable);
	apv_debug_ctx(3, "rc_enable: %d", enc->rc_ctrl.rc_enable);
	apv_debug_ctx(3, "q_matrix_enable: %d", enc->rc_ctrl.q_matrix_enable);
	apv_debug_ctx(3, "tile_cr_qp: %d", enc->rc_ctrl.tile_cr_qp);
	apv_debug_ctx(3, "tile_cb_qp: %d", enc->rc_ctrl.tile_cb_qp);
	apv_debug_ctx(3, "tile_qp: %d", enc->rc_ctrl.tile_qp);

	apv_debug_ctx(3, "frame_rate_resolution: %d", enc->fps.frame_rate_resolution);
	apv_debug_ctx(3, "frame_delta: %d", enc->fps.frame_delta);

	apv_debug_ctx(3, "bit_rate: %d", enc->bit_rate);

	apv_debug_ctx(3, "band_idc: %d", enc->frame_info_0.band_idc);
	apv_debug_ctx(3, "chroma_format_idc: %d", enc->frame_info_0.chroma_format_idc);
	apv_debug_ctx(3, "bit_depth_minus8: %d", enc->frame_info_0.bit_depth_minus8);
	apv_debug_ctx(3, "enc_level: %d", enc->frame_info_0.enc_level);
	apv_debug_ctx(3, "enc_profile: %d", enc->frame_info_0.enc_profile);

	apv_debug_ctx(3, "mastering_display_info_enable: %d", enc->frame_info_1.mastering_display_info_enable);
	apv_debug_ctx(3, "cll_info_enable: %d", enc->frame_info_1.cll_info_enable);
	apv_debug_ctx(3, "hdr10_plus_enable: %d", enc->frame_info_1.hdr10_plus_enable);
	apv_debug_ctx(3, "enable_strm_copy_by_fw: %d", enc->frame_info_1.enable_strm_copy_by_fw);
	apv_debug_ctx(3, "enable_tile_size_in_fh_flag: %d", enc->frame_info_1.enable_tile_size_in_fh_flag);
	apv_debug_ctx(3, "disable_raw_format: %d", enc->frame_info_1.disable_raw_format);
	apv_debug_ctx(3, "capture_time_distance: %d", enc->frame_info_1.capture_time_distance);
	apv_debug_ctx(3, "num_row_tile_minus1: %d", enc->frame_info_1.num_row_tile_minus1);
	apv_debug_ctx(3, "num_col_tile_minus1: %d", enc->frame_info_1.num_col_tile_minus1);
}

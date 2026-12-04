/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/interface/apv_ctx.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_CTX_H
#define __APV_CTX_H __FILE__

#include <media/v4l2-device.h>

#include "apv_accessor.h"

#include "control/apv_scheduler.h"
#include "control/apv_task.h"
#include "control/apv_task_close.h"
#include "control/apv_task_oneshot.h"
#include "control/apv_task_open.h"
#include "control/apv_task_streaming.h"
#include "hal/apv_api.h"
#include "hal/apv_ctrl.h"
#include "hal/apv_pm.h"
#include "base/apv_mem_manager.h"
#include "base/apv_queue.h"
#include "base/apv_rate.h"
#include "base/apv_special_buf.h"
#include "base/apv_ush.h"
#include "helper/apv_debug.h"

#ifdef DEBUG
#define apv_debug_ctx(level, fmt, args...)							\
	do {											\
		if (*g_debug_level >= level) {							\
			printk(KERN_DEBUG "[APV] [%s:%d]%s:%d: " fmt,				\
			ctx->codec_type == APV_CODEC_TYPE_DEC ? "d" : "e",			\
				ctx->ctx_id, __func__, __LINE__, ##args);			\
		}										\
		if ((g_memlog->log_enable)							\
			&& (g_memlog->debugfs->logging_option & APV_LOG_MEM_PRT)		\
			&& (g_memlog->debugfs->memlog_level >= level)) {			\
			memlog_write_printf(g_memlog->log_obj, MEMLOG_LEVEL_INFO,		\
				"[DEBUG] [%s:%d]%s:%d: " fmt,					\
				ctx->codec_type == APV_CODEC_TYPE_DEC ? "d" : "e",		\
				ctx->ctx_id, __func__, __LINE__, ##args);			\
		}										\
	} while (0)
#else
#define apv_debug_ctx(fmt, args...)
#endif

#define apv_err_ctx(fmt, args...)								\
	do {											\
		printk(KERN_ERR "[APV] [%s:%d]%s:%d: " fmt,					\
			ctx->codec_type == APV_CODEC_TYPE_DEC ? "d" : "e",			\
			ctx->ctx_id, __func__, __LINE__, ##args);				\
		if ((g_memlog->log_enable)							\
			&& (g_memlog->debugfs->logging_option & APV_LOG_MEM_PRT)) {		\
			memlog_write_printf(g_memlog->log_obj, MEMLOG_LEVEL_ERR,		\
				"[ERR] [%s:%d]%s:%d: " fmt,					\
				ctx->codec_type == APV_CODEC_TYPE_DEC ? "d" : "e",		\
				ctx->ctx_id, __func__, __LINE__, ##args);			\
		}										\
	} while (0)

#define apv_info_ctx(fmt, args...)								\
	do {											\
		printk(KERN_INFO "[APV] [%s:%d]%s:%d: " fmt, 					\
			ctx->codec_type == APV_CODEC_TYPE_DEC ? "d" : "e",			\
			ctx->ctx_id, __func__, __LINE__, ##args);				\
		if ((g_memlog->log_enable)							\
			&& (g_memlog->debugfs->logging_option & APV_LOG_MEM_PRT)) {		\
			memlog_write_printf(g_memlog->log_obj, MEMLOG_LEVEL_CAUTION,		\
				"[INFO] [%s:%d]%s:%d: " fmt,					\
				ctx->codec_type == APV_CODEC_TYPE_DEC ? "d" : "e",		\
				ctx->ctx_id, __func__, __LINE__, ##args);			\
		}										\
	} while (0)

#define APV_TRACE_CTX(fmt, args...)								\
	do {											\
		int cpu = raw_smp_processor_id();						\
		int cnt;									\
		cnt = atomic_inc_return(&g_trace->trace_ref) & (APV_TRACE_COUNT_MAX - 1);	\
		g_trace->trace_data[cnt].time = cpu_clock(cpu);					\
		snprintf(g_trace->trace_data[cnt].str, APV_TRACE_STR_LEN,			\
			"[c:%d] " fmt, ctx->ctx_id, ##args);					\
	} while (0)


/**
 * enum apv_state - The state of an APV instance.
 */
typedef enum apv_inst_state {
	APVINST_FREE = 0,
	APVINST_INIT = 100,
	APVINST_GOT_INST,
	APVINST_RUNNABLE,
	APVINST_RUNNING,
	APVINST_RES_CHANGING,
	APVINST_FINISHING,
	APVINST_FINISHED,
	APVINST_CLOSING,

	APVINST_ERROR, /* state that ctx handles an error */
} apv_inst_state;

typedef enum apv_exception {
	APV_E_NONE = 0,
	APV_E_RES_CHANGING,
	APV_E_ERR_BUT_GO,
} apv_exception;

/**
 * apv_ctx - This struct contains the instance context
 */
typedef struct apv_ctx {
	apv_accessor parent;

	struct device *device;
	struct mutex *dev_mutex; /* apv_dev_mutex, Used in vb2_ops.wait_finish()/.wait_prepare() */
	struct v4l2_fh fh;

	apv_scheduler *sched;
	apv_api *api;

	int ctx_id; /* this is the ctx number */
	apv_codec_type codec_type;

	int instance_id; /* this is for communication with F/W */
	apv_inst_state state;

	unsigned int sequence;

	apv_fps ts_fps;
	apv_bufps srcq_fps;
	apv_qos_data qos_data;

	int skip_lazy_unmap;

	/*
	 * for locking user interface functions
	 * open_inst_b(), close_inst_b(), start_streaming(), stop_streaming(), qbuf()
	 * wait_seq_done_b()
	 * Note: dst g_fmt thread (wait_seq_done_b) and src qbuf thread (qbuf) work independently.
	 */
	struct mutex user_mutex;
	spinlock_t slock; /* for locking operations based on ctx state */

	void (*open_inst_b)(struct apv_ctx *);
	void (*close_inst_b)(struct apv_ctx *);

	atomic_t wait_for_frame_done;

	apv_per_buf_ctrl pbc; /* per buffer controls */

	apv_queue srcq;
	apv_queue dstq;

	apv_task_open task_open;
	apv_task_close task_close;

	apv_task_oneshot *task_seq;
	apv_task_streaming *task_frame;

	/* sub classes (ctx_dec, ctx_enc) should implement the followings */
	int (*start_streaming)(struct apv_ctx *, apv_queue_position);
	int (*stop_streaming)(struct apv_ctx *, apv_queue_position);
	int (*qbuf)(struct apv_ctx *, apv_queue_position, apv_buf *);
	apv_exception (*handle_exception_i)(struct apv_ctx *);
	void (*handle_bufs_i)(struct apv_ctx *);
	apv_task_done_type (*setup_frame_start_task_i)(struct apv_ctx *);
	void (*wait_for_tile_work_done_b)(struct apv_ctx *);
} apv_ctx;

void apv_ctx_probe(apv_ctx *ctx, struct device *dev, void __iomem *base,
	apv_scheduler *s, apv_api *a, struct mutex *mutex, int no, apv_codec_type t,
	struct video_device *vdev, apv_mem_manager *mm, apv_qos_manager *qm,
	apv_platdata *p, apv_debugfs *d, apv_pm *pm);
void apv_ctx_remove(apv_ctx *ctx);

int apv_ctx_init(apv_ctx *ctx, const struct vb2_ops *ops);
void apv_ctx_deinit(apv_ctx *ctx);

void apv_ctx_handle_unused_src_buf_i(apv_ctx *ctx, apv_buf_flag f);

apv_task_done_type apv_ctx_handle_frame_done_cb_i(unsigned long cb_arg);

int apv_ctx_start_streaming(apv_ctx *ctx, apv_queue_position pos);
int apv_ctx_stop_streaming_b(apv_ctx *ctx, apv_queue_position pos, apv_task *task);

void apv_ctx_handle_empty_last_frame_m(apv_ctx *ctx, bool dec);

static inline int apv_ctx_get_ctx_id(apv_ctx *ctx)
{
	return ctx->ctx_id;
}

static inline apv_codec_type apv_ctx_get_codec_type(apv_ctx *ctx)
{
	return ctx->codec_type;
}

static inline int apv_ctx_get_instance_id(apv_ctx *ctx)
{
	return ctx->instance_id;
}

static inline bool apv_ctx_equal_state(apv_ctx *ctx, apv_inst_state s)
{
	return (ctx->state == s);
}

static inline bool apv_ctx_not_equal_state(apv_ctx *ctx, apv_inst_state s)
{
	return (ctx->state != s);
}

static inline bool apv_ctx_gt_or_e_state(apv_ctx *ctx, apv_inst_state s)
{
	return (ctx->state >= s);
}

static inline bool apv_ctx_ls_or_e_state(apv_ctx *ctx, apv_inst_state s)
{
	return (ctx->state <= s);
}

static inline bool apv_ctx_gt_state(apv_ctx *ctx, apv_inst_state s)
{
	return (ctx->state > s);
}

static inline bool apv_ctx_ls_state(apv_ctx *ctx, apv_inst_state s)
{
	return (ctx->state < s);
}

static inline bool apv_ctx_state_is_open(apv_ctx *ctx)
{
	return (apv_ctx_gt_or_e_state(ctx, APVINST_GOT_INST) && apv_ctx_ls_or_e_state(ctx, APVINST_FINISHED));
}

static inline bool apv_ctx_state_is_active(apv_ctx *ctx)
{
	return (apv_ctx_gt_or_e_state(ctx, APVINST_RUNNABLE) && apv_ctx_ls_or_e_state(ctx, APVINST_RUNNING));
}

static inline apv_inst_state apv_ctx_get_state(apv_ctx *ctx)
{
	return ctx->state;
}

static inline void apv_ctx_set_state(apv_ctx *ctx, apv_inst_state to)
{
	apv_inst_state from = ctx->state;
	ctx->state = to;
	apv_debug_ctx(2, "changed ctx->state from (%d) to (%d)\n", from, to);
	APV_TRACE_CTX("state: %d->%d\n", from, to);
}

static inline void apv_ctx_src_qbuf(apv_ctx *ctx, apv_buf *buf)
{
	apv_accessor *accessor = (apv_accessor *)ctx;

	apv_debug_enter();

	apv_fps_feed_ts(&ctx->ts_fps, buf->vb.vb2_buf.timestamp);
	apv_bufps_tick(&ctx->srcq_fps);
	apv_qm_data_update_framerate(accessor->qos_manager, &ctx->qos_data,
		apv_fps_get_rate(&ctx->ts_fps), apv_bufps_get_rate(&ctx->srcq_fps));
	apv_qm_on(accessor->qos_manager, &ctx->qos_data, ctx->ctx_id);

	apv_debug_leave();
}

#endif /* __APV_CTX_H */

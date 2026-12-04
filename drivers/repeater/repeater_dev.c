/*
 * copyright (c) 2017 Samsung Electronics Co., Ltd.
 *             http://www.samsung.com
 *
 * Core file for Samsung EXYNOS TSMUX driver
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/of.h>
#include <linux/slab.h>
#include <linux/hrtimer.h>
#include <linux/ktime.h>
#include <linux/delay.h>
#include <linux/moduleparam.h>
#include <linux/pm_runtime.h>

#include <media/wfd_logger.h>
#include "repeater_dev.h"
#include "repeater_dbg.h"

#define REPEATER_CUR_CONTEXTS_NUM		0

static struct repeater_device *g_repeater_device;
static spinlock_t repeater_spinlock;

#define ENCODING_PERIOD_TIME_US			1000000
#define MAX_WAIT_TIME_DUMP				10000000

#define MAX_WAIT_TIME_GET_STATUS 1000000

#define MAX_NO_BUF_ERROR_COUNT	100
#define MAX_LOGGING_FRAME_COUNT 30

#define MAX_COUNT_FOR_DIRECT_MODE 5
#define MAX_NUM_CLUSTER	3

struct wfd_logger_info *g_repeater_logger = NULL;
int g_repeater_log_level;
int g_repeater_debug_level;
module_param(g_repeater_debug_level, int, 0600);

int g_repeater_test_error;
module_param(g_repeater_test_error, int, 0600);

static inline void increase_log_level(struct repeater_context *ctx, int log_level)
{
	ctx->remain_logging_frame = MAX_LOGGING_FRAME_COUNT;
	if (g_repeater_log_level < log_level)
		g_repeater_log_level = log_level;
}

static inline uint64_t calc_mode_change_margin(int32_t fps, uint64_t encoding_period_us)
{
	if (fps == 30)
		return (encoding_period_us * 9) / 10;
	else
		return (encoding_period_us * 8) / 10;
}

/*
 * If fps is 60, MFC encoding is called when repeater_set_valid_buffer is called
 */

int repeater_request_buffer(struct shared_buffer_info *info, int owner)
{
	int ret = 0;
	struct repeater_context *ctx;
	int i = 0;
	int *buf_fd;
	int idx = REPEATER_CUR_CONTEXTS_NUM;
	unsigned long flags;
	int (*repeater_drc_cb)(void);

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	if (!g_repeater_device || !info) {
		print_repeater_wfdlogger(RPT_ERROR, "g_repeater %pK, info %pK\n",
			g_repeater_device, info);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	ctx = g_repeater_device->ctx[idx];
	if (!ctx) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx is NULL\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	if (ctx->ctx_status.buffer_status != REPEATER_CTX_MAP) {
		print_repeater_wfdlogger(RPT_ERROR, "buffer_status(%d) is invalid\n",
			ctx->ctx_status.buffer_status);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	if (owner != REQ_BUF_OWNER_DPU && owner != REQ_BUF_OWNER_MFC) {
		print_repeater_wfdlogger(RPT_ERROR, "owner(%d) is invalid\n", owner);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	if (g_repeater_test_error == REPEATER_ERR_REQ_BUFFER) {
		print_repeater_wfdlogger(RPT_ERROR, "g_repeater_test_error\n");
		increase_log_level(ctx, RPT_DBG);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	info->pixel_format = ctx->info.pixel_format;
	info->width = ctx->info.width;
	info->height = ctx->info.height;
	if (ctx->info.buffer_count > MAX_SHARED_BUF_NUM) {
		print_repeater_wfdlogger(RPT_ERROR, "buffer_count is invalid %d",
			ctx->info.buffer_count);
		ctx->info.buffer_count = MAX_SHARED_BUF_NUM;
	}
	info->buffer_count = ctx->info.buffer_count;
	buf_fd = ctx->info.buf_fd;

	for (i = 0; i < info->buffer_count; i++) {
		if (IS_ERR(ctx->dmabufs[i])) {
			print_repeater_wfdlogger(RPT_ERROR, "dmabufs is error\n");
			spin_unlock_irqrestore(&repeater_spinlock, flags);
			return -EFAULT;
		}
		get_dma_buf(ctx->dmabufs[i]);
		info->bufs[i] = ctx->dmabufs[i];
	}

	print_repeater_wfdlogger(RPT_INFO,
		"f 0x%x, w %d, h %d, buf_cnt %d\n", info->pixel_format,
		info->width, info->height, info->buffer_count);
	for (i = 0; i < info->buffer_count; i++)
		print_repeater_wfdlogger(RPT_INFO,
			"owner %d, dma_buf[%d] %pK\n", owner, i, info->bufs[i]);

	if (owner == REQ_BUF_OWNER_DPU && ctx->dpu_dpms_off == true) {
		init_shared_buffer(&ctx->shared_bufs, MAX_SHARED_BUF_NUM);
		/* DPU d/d calls repeater_request_buffer */
		ctx->dpu_dpms_off = false;
		/* MFC d/d will call repeater_request_buffer */
		if (ctx->repeater_drc_cb) {
			repeater_drc_cb = ctx->repeater_drc_cb;
			spin_unlock_irqrestore(&repeater_spinlock, flags);
			repeater_drc_cb();
			spin_lock_irqsave(&repeater_spinlock, flags);
		} else {
			print_repeater_wfdlogger(RPT_ERROR, "repeater_drc_cb is invalid\n");
		}
	}

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}
EXPORT_SYMBOL(repeater_request_buffer);

int repeater_dpu_dpms_off(void)
{
	int ret = 0;
	struct repeater_context *ctx;
	int idx = REPEATER_CUR_CONTEXTS_NUM;
	unsigned long flags;

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	if (!g_repeater_device) {
		print_repeater_wfdlogger(RPT_ERROR, "g_repeater_device is null\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	ctx = g_repeater_device->ctx[idx];
	if (!ctx) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx is NULL\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	if (ctx->ctx_status.buffer_status == REPEATER_CTX_INIT) {
		print_repeater_wfdlogger(RPT_ERROR, "buffer_status(%d) is invalid\n",
			ctx->ctx_status.buffer_status);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	ctx->dpu_dpms_off = true;

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}
EXPORT_SYMBOL(repeater_dpu_dpms_off);

void repeater_change_to_direct_mode(struct repeater_context *ctx)
{
	hrtimer_cancel(&ctx->repeat_timer);

	print_repeater_wfdlogger(RPT_DBG, "mode change to DIRECT MODE\n");
	ctx->ctx_status.mode = REPEATER_CTX_DIRECT_MODE;
	ctx->is_scheduled = true;

	schedule_delayed_work(&ctx->schedule_work,
			usecs_to_jiffies(ctx->max_skipped_frame * ctx->encoding_period_us));
}

void repeater_change_to_repeat_mode(struct repeater_context *ctx)
{
	ktime_t cur_ktime, next_enc_ktime;

	if (delayed_work_pending(&ctx->schedule_work))
		cancel_delayed_work(&ctx->schedule_work);

	print_repeater_wfdlogger(RPT_DBG, "mode change to REPEAT MODE\n");
	ctx->ctx_status.mode = REPEATER_CTX_REPEAT_MODE;
	ctx->is_scheduled = false;

	cur_ktime = ktime_get();
	next_enc_ktime = ktime_set(0, (ctx->enc_param.time_stamp + ctx->encoding_period_us) * 1000);

	hrtimer_start(&ctx->repeat_timer,
			next_enc_ktime > cur_ktime ? next_enc_ktime : cur_ktime,
			HRTIMER_MODE_ABS);
}

void repeater_reset_skipping_enc_schedule(struct repeater_context *ctx)
{
	print_repeater_wfdlogger(RPT_DBG, "reset skipping enc schedule: %lld\n",
			ctx->max_skipped_frame * ctx->encoding_period_us);

	mod_delayed_work(system_wq, &ctx->schedule_work,
			usecs_to_jiffies(ctx->max_skipped_frame * ctx->encoding_period_us));
}

void repeater_set_hdr_info(struct repeater_context *ctx,
		int buf_idx, struct repeater_encoding_param *enc_param)
{
	if ((ctx->prev_dataspace->color_transfer == ctx->dataspace[buf_idx]->color_transfer)
			&& (ctx->prev_dataspace->color_standard == ctx->dataspace[buf_idx]->color_standard)
			&& (ctx->prev_dataspace->color_range == ctx->dataspace[buf_idx]->color_range) ) {
		enc_param->hdr_static_meta = NULL;
		enc_param->hdr_dynamic_meta = NULL;
		enc_param->dataspace = NULL;
	} else {
		if (ctx->hdr_static_meta[buf_idx]->max_display_luminance != 0)
			enc_param->hdr_static_meta = ctx->hdr_static_meta[buf_idx];
		enc_param->dataspace = ctx->dataspace[buf_idx];

		ctx->prev_dataspace->color_standard = ctx->dataspace[buf_idx]->color_standard;
		ctx->prev_dataspace->color_transfer = ctx->dataspace[buf_idx]->color_transfer;
		ctx->prev_dataspace->color_range = ctx->dataspace[buf_idx]->color_range;

		print_repeater_wfdlogger(RPT_INFO, "dataspace is changed, s(%d), t(%d), r(%d)\n",
				ctx->dataspace[buf_idx]->color_standard,
				ctx->dataspace[buf_idx]->color_transfer,
				ctx->dataspace[buf_idx]->color_range);
		print_repeater_wfdlogger(RPT_DBG, "r_x(%u), r_y(%u), g_x(%u), g_y(%u), b_x(%u), b_y(%u)\n",
				ctx->hdr_static_meta[buf_idx]->red_x,
				ctx->hdr_static_meta[buf_idx]->red_y,
				ctx->hdr_static_meta[buf_idx]->green_x,
				ctx->hdr_static_meta[buf_idx]->green_y,
				ctx->hdr_static_meta[buf_idx]->blue_x,
				ctx->hdr_static_meta[buf_idx]->blue_y);

		print_repeater_wfdlogger(RPT_DBG, "wp_x(%u), wp_y(%u), max_lu(%u), min_lu(%u), max_cll(%u), max_fall(%u)\n",
				ctx->hdr_static_meta[buf_idx]->whitepoint_x,
				ctx->hdr_static_meta[buf_idx]->whitepoint_y,
				ctx->hdr_static_meta[buf_idx]->max_display_luminance,
				ctx->hdr_static_meta[buf_idx]->min_display_luminance,
				ctx->hdr_static_meta[buf_idx]->max_content_light_level,
				ctx->hdr_static_meta[buf_idx]->max_frame_average_light_level);
	}
	if (ctx->hdr_dynamic_meta[buf_idx]->size != 0) {
		print_repeater_wfdlogger(RPT_DBG, "hdr_dynamic_meta.size(%d)\n",
				ctx->hdr_dynamic_meta[buf_idx]->size);
		enc_param->hdr_dynamic_meta = ctx->hdr_dynamic_meta[buf_idx];
	}
	else
		enc_param->hdr_dynamic_meta = NULL;
}

int repeater_request_encoding_locked(struct repeater_context *ctx,
		struct shared_buffer *shr_bufs, int buf_idx, unsigned long *flags)
{
	int ret = 0;
	uint64_t cur_timestamp;
	struct repeater_encoding_param enc_param;
	int (*repeater_encode_cb)(int, struct repeater_encoding_param *param);

	if (!ctx->repeater_encode_cb) {
		print_repeater_wfdlogger(RPT_ERROR, "repeater_encode_cb is NULL\n");
		return -EFAULT;
	}

	ret = set_encoding_start(shr_bufs, buf_idx);
	if (ret == 0) {
		cur_timestamp = ktime_to_us(ktime_get());
		ctx->enc_param.time_stamp = cur_timestamp;
		enc_param.time_stamp = cur_timestamp;
		enc_param.fps = ctx->info.fps;

		repeater_encode_cb = ctx->repeater_encode_cb;
		print_repeater_wfdlogger(RPT_DBG, "mode %d, enc time_stamp %lld, fps %d\n",
			ctx->ctx_status.mode, enc_param.time_stamp, enc_param.fps);

		repeater_set_hdr_info(ctx, buf_idx, &enc_param);

		spin_unlock_irqrestore(&repeater_spinlock, *flags);
		ret = repeater_encode_cb(buf_idx, &enc_param);
		spin_lock_irqsave(&repeater_spinlock, *flags);
		if (ret) {
			print_repeater_wfdlogger(RPT_ERROR, "repeater_encode_cb failed %d\n", ret);
			ret = set_encoding_done(shr_bufs);
		}
	}

	return ret;
}

int repeater_get_valid_buffer(
	int *buf_idx, struct repeater_hdr_static_metadata **hdr_static_meta,
	struct repeater_hdr_dynamic_metadata **hdr_dynamic_meta,
	struct repeater_dataspace **dataspace)
{
	int ret = 0;
	struct repeater_context *ctx;
	struct shared_buffer *shr_bufs;
	int idx = REPEATER_CUR_CONTEXTS_NUM;
	unsigned long flags;

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	if (!g_repeater_device || !buf_idx) {
		print_repeater_wfdlogger(RPT_ERROR, "g_repeater %pK, buf_idx %pK\n",
			g_repeater_device, buf_idx);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	ctx = g_repeater_device->ctx[idx];
	if (!ctx) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx is NULL\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	if (ctx->ctx_status.buffer_status == REPEATER_CTX_INIT || ctx->repeater_encode_cb == NULL) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx_status.buffer_status %d, %s\n",
			ctx->ctx_status.buffer_status, ctx->repeater_encode_cb == NULL ? "cb is NULL" : "cb is not NULL");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	shr_bufs = &ctx->shared_bufs;
	ret = get_capturing_buf_idx(shr_bufs, buf_idx);
	if (ret || g_repeater_test_error == REPEATER_ERR_GET_CAPTURING_BUF) {
		increase_log_level(ctx, RPT_DBG_SHR_BUF);
		ctx->error = -REPEATER_ERR_GET_CAPTURING_BUF;
		wake_up_interruptible(&ctx->wait_queue_error);
		print_repeater_wfdlogger(RPT_ERROR, "get_capturing_buf_idx() return %d, g_repeater_test_error %d\n",
			ret, g_repeater_test_error);
	} else {
		*hdr_static_meta = ctx->hdr_static_meta[*buf_idx];
		*hdr_dynamic_meta = ctx->hdr_dynamic_meta[*buf_idx];
		*dataspace = ctx->dataspace[*buf_idx];
	}

	print_repeater_wfdlogger(RPT_DBG, "ret %d, buf_idx %d\n", ret, *buf_idx);

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}
EXPORT_SYMBOL(repeater_get_valid_buffer);

int repeater_set_valid_buffer(int buf_idx)
{
	int ret = 0;
	struct repeater_context *ctx;
	struct shared_buffer *shr_bufs;
	int idx = REPEATER_CUR_CONTEXTS_NUM;
	unsigned long flags;
	uint64_t cur_timestamp;
	uint64_t capture_interval_us;
	uint64_t encode_interval_us;

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	print_repeater_wfdlogger(RPT_DBG, "buf_idx %d\n", buf_idx);

	if (!g_repeater_device) {
		print_repeater_wfdlogger(RPT_ERROR, "g_repeater_device is null\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	ctx = g_repeater_device->ctx[idx];
	if (!ctx) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx is NULL\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	if (ctx->ctx_status.buffer_status == REPEATER_CTX_INIT) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx_status.buffer_status(%d) is invalid\n",
			ctx->ctx_status.buffer_status);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	if (ctx->start_mode == REPEATER_START_ONESHOT && ctx->enc_param.time_stamp) {
		print_repeater_wfdlogger(RPT_ERROR, "repeater is one shot mode and already one frame encoded\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return ret;
	}

	shr_bufs = &ctx->shared_bufs;

	ret = set_captured_buf_idx(shr_bufs, buf_idx);
	if (ret || g_repeater_test_error == REPEATER_ERR_SET_CAPTURED_BUF) {
		increase_log_level(ctx, RPT_DBG_SHR_BUF);
		ctx->error = -REPEATER_ERR_SET_CAPTURED_BUF;
		wake_up_interruptible(&ctx->wait_queue_error);
		print_repeater_wfdlogger(RPT_ERROR, "set_captured_buf_idx() return %d, g_repeater_test_error %d\n",
			ret, g_repeater_test_error);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	if (ctx->ctx_status.status != REPEATER_CTX_START) {
		print_repeater_wfdlogger(RPT_DBG, "ctx_status.status(%d) should be START\n",
			ctx->ctx_status.status);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return ret;
	}

	cur_timestamp = ktime_to_us(ktime_get());
	capture_interval_us = cur_timestamp - ctx->prev_capture_timestamp;
	encode_interval_us = cur_timestamp - ctx->enc_param.time_stamp;
	ctx->prev_capture_timestamp = cur_timestamp;

	print_repeater_wfdlogger(RPT_DBG, "capture_interval: %lld, encode_interval: %lld\n",
			capture_interval_us, encode_interval_us);

	if (capture_interval_us < ctx->mode_change_margin_us) {
		ctx->count_to_direct_mode = 0;
		if (ctx->ctx_status.mode == REPEATER_CTX_DIRECT_MODE)
			repeater_change_to_repeat_mode(ctx);
	} else if (ctx->ctx_status.mode == REPEATER_CTX_REPEAT_MODE) {
		print_repeater_wfdlogger(RPT_DBG, "count_to_direct_mode: %u\n", ctx->count_to_direct_mode);
		ctx->count_to_direct_mode++;
	} else if (ctx->start_mode != REPEATER_START_ONESHOT)
		repeater_reset_skipping_enc_schedule(ctx);

	if (ctx->ctx_status.mode == REPEATER_CTX_DIRECT_MODE
			&& (encode_interval_us > ctx->mode_change_margin_us)) {
		print_repeater_wfdlogger(RPT_DBG, "request encoding\n");
		ret = repeater_request_encoding_locked(ctx, shr_bufs, buf_idx, &flags);
	}

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}
EXPORT_SYMBOL(repeater_set_valid_buffer);

int repeater_register_encode_cb(
	int (*repeater_encode_cb)(int, struct repeater_encoding_param *param))
{
	int ret = 0;
	struct repeater_context *ctx;
	int idx = REPEATER_CUR_CONTEXTS_NUM;
	unsigned long flags;

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	if (!g_repeater_device) {
		print_repeater_wfdlogger(RPT_ERROR, "g_repeater_device is null\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	ctx = g_repeater_device->ctx[idx];
	if (!ctx) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx is NULL\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	ctx->repeater_encode_cb = repeater_encode_cb;

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}
EXPORT_SYMBOL(repeater_register_encode_cb);

int repeater_register_drc_cb(
	int (*repeater_drc_cb)(void))
{
	int ret = 0;
	struct repeater_context *ctx;
	int idx = REPEATER_CUR_CONTEXTS_NUM;
	unsigned long flags;

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	if (!g_repeater_device) {
		print_repeater_wfdlogger(RPT_ERROR, "g_repeater_device is null\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	ctx = g_repeater_device->ctx[idx];
	if (!ctx) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx is NULL\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	ctx->repeater_drc_cb = repeater_drc_cb;

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}
EXPORT_SYMBOL(repeater_register_drc_cb);

int repeater_encoding_done(int encoding_ret)
{
	int ret = 0;
	struct repeater_context *ctx;
	struct shared_buffer *shr_bufs;
	int idx = REPEATER_CUR_CONTEXTS_NUM;
	unsigned long flags;

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	if (!g_repeater_device) {
		print_repeater_wfdlogger(RPT_ERROR, "g_repeater_device is null\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	ctx = g_repeater_device->ctx[idx];
	if (!ctx) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx is NULL\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	shr_bufs = &ctx->shared_bufs;
	ret = set_encoding_done(shr_bufs);
	if (ret) {
		// shared buffer isn't init on DRC
		print_repeater_wfdlogger(RPT_DBG, "set_encoding_done() return %d\n", ret);
	}

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}
EXPORT_SYMBOL(repeater_encoding_done);

int repeater_notify_error(int owner)
{
	int ret = 0;
	struct repeater_context *ctx;
	int idx = REPEATER_CUR_CONTEXTS_NUM;
	unsigned long flags;

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	if (!g_repeater_device) {
		print_repeater_wfdlogger(RPT_ERROR, "g_repeater_device is null\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	ctx = g_repeater_device->ctx[idx];
	if (!ctx) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx is NULL\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	increase_log_level(ctx, RPT_DBG_SHR_BUF);

	ctx->error = -REPEATER_ERR_NOTIFY;
	wake_up_interruptible(&ctx->wait_queue_error);
	print_repeater_wfdlogger(RPT_ERROR, "owner %d\n", owner);

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}
EXPORT_SYMBOL(repeater_notify_error);

int repeater_set_decoder_info(uint32_t width, uint32_t height, uint32_t fps)
{
	int ret = 0;
	unsigned long flags;
	struct cpufreq_policy *policy;
	int i = 0;
	int num_cluster = 0;
	static struct freq_qos_request qos_req_cluster[MAX_NUM_CLUSTER];
	struct repeater_cpu_clk cpu_clk_table[MAX_NUM_CLUSTER];
	bool cpu_min_clk_required = false;

	print_repeater(RPT_DBG, "++\n");

	/* UHD 120FPS, FHD 240FPS */
	if (fps >= 120 && width * height >= 1920 * 1080)
		cpu_min_clk_required = true;

	print_repeater(RPT_DBG, "width %d, height %d, fps %d, cpu_min_clk_required %d\n",
		width, height, fps, cpu_min_clk_required);

	spin_lock_irqsave(&repeater_spinlock, flags);

	if (!g_repeater_device) {
		print_repeater_wfdlogger(RPT_ERROR, "g_repeater_device is null\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}
	num_cluster = g_repeater_device->num_cluster;

	if (cpu_min_clk_required && !g_repeater_device->cpu_clk_requested) {
		memcpy(&cpu_clk_table[0], &g_repeater_device->cpu_clk_table[0],
			sizeof(struct repeater_cpu_clk) * num_cluster);
		g_repeater_device->cpu_clk_requested = true;
		spin_unlock_irqrestore(&repeater_spinlock, flags);

		for (i = 0; i < num_cluster; i++) {
			policy = cpufreq_cpu_get(cpu_clk_table[i].num_cpu);
			if (policy) {
				freq_qos_tracer_add_request(&policy->constraints,
						&qos_req_cluster[i], FREQ_QOS_MIN,
						cpu_clk_table[i].cpu_clk);
				print_repeater(RPT_DBG, "CPU cluster[%d]: %d\n",
						i, cpu_clk_table[i].cpu_clk);
			}
		}
	} else if (!cpu_min_clk_required && g_repeater_device->cpu_clk_requested) {
		g_repeater_device->cpu_clk_requested = false;
		spin_unlock_irqrestore(&repeater_spinlock, flags);

		for (i = 0; i < num_cluster; i++) {
			freq_qos_tracer_remove_request(&qos_req_cluster[i]);
			print_repeater(RPT_DBG, "CPU cluster[%d] off\n", i);
		}
	} else {
		spin_unlock_irqrestore(&repeater_spinlock, flags);
	}

	print_repeater(RPT_DBG, "--\n");

	return ret;
}
EXPORT_SYMBOL(repeater_set_decoder_info);

enum hrtimer_restart repeat_timer_cb(struct hrtimer *timer)
{
	unsigned long flags;
	struct repeater_context *ctx = container_of(timer, struct repeater_context, repeat_timer);

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	if (ctx->ctx_status.mode == REPEATER_CTX_DIRECT_MODE) {
		print_repeater_wfdlogger(RPT_ERROR, "repeat timer should be working only while REPEAT_MODE\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return HRTIMER_NORESTART;
	}
	schedule_work(&ctx->encoding_work);

	hrtimer_forward(timer, hrtimer_get_expires(timer), ktime_set(0, ctx->encoding_period_us * 1000));

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return HRTIMER_RESTART;
}

void schedule_work_handler(struct work_struct *work)
{
	unsigned long flags;
	struct delayed_work *sch_work;
	struct repeater_context *ctx;

	print_repeater(RPT_DBG, "++\n");

	sch_work = container_of(work, struct delayed_work, work);
	if (!sch_work) {
		print_repeater_wfdlogger(RPT_ERROR, "no sch_work\n");
		return;
	}

	spin_lock_irqsave(&repeater_spinlock, flags);
	print_repeater_wfdlogger(RPT_DBG, "++++\n");

	ctx = container_of(sch_work, struct repeater_context, schedule_work);
	if (!ctx) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx is NULL\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return;
	}

	print_repeater_wfdlogger(RPT_DBG, "start encoding work handler\n");
	schedule_work(&ctx->encoding_work);

	print_repeater_wfdlogger(RPT_DBG, "----\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	print_repeater(RPT_DBG, "--\n");
}

void encoding_work_handler(struct work_struct *work)
{
	struct repeater_context *ctx;
	struct shared_buffer *shr_bufs;
	int32_t buf_idx = -1;
	int32_t ret;
	uint64_t cur_timestamp;
	uint64_t capture_interval_us;
	unsigned long flags;

	spin_lock_irqsave(&repeater_spinlock, flags);
	print_repeater_wfdlogger(RPT_DBG, "++\n");

	ctx = container_of(work, struct repeater_context, encoding_work);
	if (!ctx) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx is NULL\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return;
	}

	if (ctx->ctx_status.buffer_status == REPEATER_CTX_INIT) {
		print_repeater_wfdlogger(RPT_ERROR, "buffer_status(%d) is invalid \n",
			ctx->ctx_status.buffer_status);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return;
	}

	if (ctx->ctx_status.status != REPEATER_CTX_START) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx_status.status(%d) is invalid \n",
			ctx->ctx_status.status);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return;
	}

	if (ctx->remain_logging_frame > 0)
		ctx->remain_logging_frame--;
	else
		g_repeater_log_level = 0;

	shr_bufs = &ctx->shared_bufs;
	ret = get_latest_captured_buf_idx(shr_bufs, &buf_idx);
	if (ret == -EBUSY || g_repeater_test_error == REPEATER_ERR_GET_LATEST_CAPTURED_BUF_BUSY) {
		increase_log_level(ctx, RPT_DBG_SHR_BUF);
		ctx->error = -REPEATER_ERR_GET_LATEST_CAPTURED_BUF_BUSY;
		wake_up_interruptible(&ctx->wait_queue_error);
		print_repeater_wfdlogger(RPT_ERROR, "get_latest_captured_buf_idx() return -EBUSY\n");
		print_repeater_wfdlogger(RPT_ERROR, "g_repeater_test_error %d\n", g_repeater_test_error);
	} else if (ret == -ENOBUFS || g_repeater_test_error == REPEATER_ERR_GET_LATEST_CAPTURED_BUF_NO) {
		ctx->nobuf_err_count++;
		if (ctx->nobuf_err_count >= MAX_NO_BUF_ERROR_COUNT) {
			/* After a DRC, a situation with no blended frames can persist for a long time. */
			/* So, it doesn't switch to GGWFD just because there are no blended frames. */
			/* Example) Gallary UHD video playback (DLNA on) */
			increase_log_level(ctx, RPT_DBG_SHR_BUF);
			print_repeater_wfdlogger(RPT_ERROR, "get_latest_captured_buf_idx() return -ENOBUFS\n");
			print_repeater_wfdlogger(RPT_ERROR, "g_repeater_test_error %d\n", g_repeater_test_error);
		}
	} else {
		ctx->nobuf_err_count = 0;
	}

	print_repeater_wfdlogger(RPT_DBG, "buf_idx %d, dpu_dpms_off %d\n",
		buf_idx, ctx->dpu_dpms_off);
	if (ret == 0 && buf_idx >= 0 && !ctx->dpu_dpms_off) {
		print_repeater_wfdlogger(RPT_DBG, "buf_idx %d\n", buf_idx);
		ctx->buf_idx_dump = buf_idx;
		wake_up_interruptible(&ctx->wait_queue_dump);

		print_repeater_wfdlogger(RPT_DBG, "request encoding\n");
		repeater_request_encoding_locked(ctx, shr_bufs, buf_idx, &flags);
	} else {
		print_repeater_wfdlogger(RPT_ERROR,
				"skip encoding, ret %d, buf_idx %d, dpu_dpms_off %d\n",
				ret, buf_idx, ctx->dpu_dpms_off);
	}

	if (ctx->ctx_status.mode == REPEATER_CTX_REPEAT_MODE) {
		cur_timestamp = ktime_to_us(ktime_get());
		capture_interval_us = cur_timestamp - ctx->prev_capture_timestamp;

		print_repeater_wfdlogger(RPT_DBG, "capture_interval: %lld, count_to_direct_mode: %u\n",
				capture_interval_us, ctx->count_to_direct_mode);

		if (capture_interval_us >= ctx->mode_change_margin_us)
			ctx->count_to_direct_mode++;

		if (ctx->count_to_direct_mode > MAX_COUNT_FOR_DIRECT_MODE)
			repeater_change_to_direct_mode(ctx);
	} else if (ctx->is_scheduled)
		repeater_reset_skipping_enc_schedule(ctx);

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);
}

int repeater_ioctl_map_buf(
	struct repeater_context *ctx, struct repeater_info *info)
{
	int ret = 0;
	unsigned long flags;
	int i = 0;

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	if (ctx->ctx_status.buffer_status == REPEATER_CTX_MAP) {
		print_repeater_wfdlogger(RPT_ERROR, "buffer_status(%d) is invalid",
			ctx->ctx_status.buffer_status);
		print_repeater_wfdlogger(RPT_DBG, "--\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	memcpy(&ctx->info, info, sizeof(struct repeater_info));

	if (ctx->info.buffer_count > MAX_SHARED_BUF_NUM) {
		print_repeater_wfdlogger(RPT_ERROR, "buffer_count is invalid %d",
			ctx->info.buffer_count);
		ctx->info.buffer_count = MAX_SHARED_BUF_NUM;
	}

	if (ctx->info.fps != 30 && ctx->info.fps != 60) {
		print_repeater_wfdlogger(RPT_ERROR, "fps is invalid %d",
			ctx->info.fps);
		ctx->info.fps = 30;
	}

	for (i = 0; i < ctx->info.buffer_count; i++) {
		ctx->dmabufs[i] = dma_buf_get(ctx->info.buf_fd[i]);
		if (!IS_ERR(ctx->dmabufs[i])) {
			print_repeater_wfdlogger(RPT_DBG,
				"dmabufs[%d] %pK\n", i, ctx->dmabufs[i]);
		}
	}
	ctx->ctx_status.buffer_status = REPEATER_CTX_MAP;
	ctx->encoding_period_us = ENCODING_PERIOD_TIME_US / ctx->info.fps;
	ctx->mode_change_margin_us = calc_mode_change_margin(ctx->info.fps, ctx->encoding_period_us);
	print_repeater_wfdlogger(RPT_INFO, "encoding_period_us: %lld, mode_change_margin_us: %lld\n",
			ctx->encoding_period_us, ctx->mode_change_margin_us);

	memcpy(info, &ctx->info, sizeof(struct repeater_info));

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}

int repeater_ioctl_unmap_buf(struct repeater_context *ctx)
{
	int ret = 0;
	unsigned long flags;
	int i;

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	if (ctx->ctx_status.buffer_status != REPEATER_CTX_MAP) {
		print_repeater_wfdlogger(RPT_ERROR, "buffer_status(%d) is invalid",
			ctx->ctx_status.buffer_status);
		print_repeater_wfdlogger(RPT_DBG, "--\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	if (ctx->info.buffer_count > MAX_SHARED_BUF_NUM) {
		print_repeater_wfdlogger(RPT_ERROR, "buffer_count is invalid %d",
			ctx->info.buffer_count);
		ctx->info.buffer_count = MAX_SHARED_BUF_NUM;
	}

	for (i = 0; i < ctx->info.buffer_count; i++) {
		if (!IS_ERR_OR_NULL(ctx->dmabufs[i])) {
			dma_buf_put(ctx->dmabufs[i]);
			ctx->dmabufs[i] = 0;
		}
	}
	ctx->ctx_status.buffer_status = REPEATER_CTX_UNMAP;

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}

int repeater_ioctl_start(struct repeater_context *ctx, int start_mode)
{
	int ret = 0;
	unsigned long flags;
	struct shared_buffer *shr_bufs;

	spin_lock_irqsave(&repeater_spinlock, flags);

	if (ctx->ctx_status.status == REPEATER_CTX_START) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx_status.status(%d) is invalid\n",
				ctx->ctx_status.status);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	ctx->start_mode = start_mode;
	if (start_mode)
		ctx->ctx_status.mode = REPEATER_CTX_DIRECT_MODE;

	print_repeater_wfdlogger(RPT_DBG, "++\n");
	print_repeater_wfdlogger(RPT_INFO, "ctx_status.status %d, fps %d, start_mode %d\n",
		ctx->ctx_status.status, ctx->info.fps, start_mode);

	if (ctx->ctx_status.buffer_status == REPEATER_CTX_UNMAP) {
		print_repeater_wfdlogger(RPT_ERROR, "buffer_status is unmap %d\n",
			ctx->ctx_status.buffer_status);
	}

	shr_bufs = &ctx->shared_bufs;
	init_shared_buffer(shr_bufs, MAX_SHARED_BUF_NUM);
	ctx->ctx_status.status = REPEATER_CTX_START;
	if (ctx->ctx_status.mode == REPEATER_CTX_REPEAT_MODE) {
		hrtimer_start(&ctx->repeat_timer, ktime_get(), HRTIMER_MODE_ABS);
		print_repeater_wfdlogger(RPT_INFO, "start repeat timer\n");
	}

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}

int repeater_ioctl_stop(struct repeater_context *ctx)
{
	int ret = 0;
	unsigned long flags;

	spin_lock_irqsave(&repeater_spinlock, flags);

	if (ctx->ctx_status.status == REPEATER_CTX_STOP) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx_status.status(%d) is invalid\n",
				ctx->ctx_status.status);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	print_repeater_wfdlogger(RPT_DBG, "++\n");
	print_repeater_wfdlogger(RPT_INFO, "ctx_status.status %d\n",
		ctx->ctx_status.status);

	if (ctx->ctx_status.buffer_status == REPEATER_CTX_UNMAP) {
		print_repeater_wfdlogger(RPT_ERROR, "buffer_status is unmap %d\n",
			ctx->ctx_status.buffer_status);
	}

	ctx->ctx_status.status = REPEATER_CTX_STOP;
	ctx->repeater_encode_cb = NULL;
	wake_up_interruptible(&ctx->wait_queue_error);
	print_repeater_wfdlogger(RPT_DBG, "----\n");
	spin_unlock_irqrestore(&repeater_spinlock, flags);

	hrtimer_cancel(&ctx->repeat_timer);
	print_repeater(RPT_INFO, "cancel repeat timer\n");

	cancel_delayed_work_sync(&ctx->schedule_work);
	print_repeater(RPT_INFO, "cancel_delayed_work_sync\n");

	cancel_work_sync(&ctx->encoding_work);
	print_repeater(RPT_INFO, "cancel_work_sync\n");

	print_repeater(RPT_DBG, "--\n");

	return ret;
}

int repeater_ioctl_pause(struct repeater_context *ctx)
{
	int ret = 0;
	unsigned long flags;

	spin_lock_irqsave(&repeater_spinlock, flags);

	if (ctx->ctx_status.status == REPEATER_CTX_PAUSE) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx_status.status(%d) is invalid\n",
				ctx->ctx_status.status);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	print_repeater_wfdlogger(RPT_DBG, "++\n");
	print_repeater_wfdlogger(RPT_INFO, "ctx_status.status %d\n",
		ctx->ctx_status.status);

	if (ctx->ctx_status.buffer_status == REPEATER_CTX_UNMAP) {
		print_repeater_wfdlogger(RPT_ERROR, "buffer_status is unmap %d\n",
			ctx->ctx_status.buffer_status);
	}

	ctx->ctx_status.status = REPEATER_CTX_PAUSE;
	print_repeater_wfdlogger(RPT_DBG, "----\n");
	spin_unlock_irqrestore(&repeater_spinlock, flags);

	hrtimer_cancel(&ctx->repeat_timer);
	print_repeater(RPT_INFO, "cancel repeat timer\n");

	print_repeater(RPT_DBG, "--\n");

	return ret;
}

int repeater_ioctl_resume(struct repeater_context *ctx)
{
	int ret = 0;
	unsigned long flags;

	spin_lock_irqsave(&repeater_spinlock, flags);

	if (ctx->ctx_status.status == REPEATER_CTX_START) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx_status.status(%d) is invalid\n",
				ctx->ctx_status.status);
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	print_repeater_wfdlogger(RPT_DBG, "++\n");
	print_repeater_wfdlogger(RPT_INFO, "ctx_status.status %d\n",
		ctx->ctx_status.status);

	if (ctx->ctx_status.buffer_status == REPEATER_CTX_UNMAP) {
		print_repeater_wfdlogger(RPT_ERROR, "buffer_status is unmap %d\n",
			ctx->ctx_status.buffer_status);
	}

	ctx->ctx_status.status = REPEATER_CTX_START;

	hrtimer_start(&ctx->repeat_timer, ktime_get(), HRTIMER_MODE_ABS);
	print_repeater_wfdlogger(RPT_INFO, "start repeat timer\n");

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}

int repeater_ioctl_dump(struct repeater_context *ctx)
{
	int ret = 0;
	unsigned long jiffies_from_usec = usecs_to_jiffies(MAX_WAIT_TIME_DUMP);
	unsigned long flags;

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	if (ctx->ctx_status.status != REPEATER_CTX_START) {
		print_repeater_wfdlogger(RPT_ERROR, "ctx_status is invalid %d\n",
			ctx->ctx_status.status);
		print_repeater_wfdlogger(RPT_DBG, "--\n");
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return -EFAULT;
	}

	ret = wait_event_interruptible_timeout(ctx->wait_queue_dump,
		ctx->buf_idx_dump >= 0, jiffies_from_usec);

	print_repeater_wfdlogger(RPT_INFO,
		"wait_event_interruptible_timeout(%lu) ret %d, ctx->buf_idx_dump %d\n",
		jiffies_from_usec, ret, ctx->buf_idx_dump);

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}

int repeater_ioctl_set_max_skipped_frame(
	struct repeater_context *ctx, int max_skipped_frame)
{
	int ret = 0;
	unsigned long flags;

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	if (max_skipped_frame >= 0) {
		ctx->max_skipped_frame = max_skipped_frame ? max_skipped_frame : 1;
		ret = 0;
		print_repeater_wfdlogger(RPT_INFO, "max_skipped_frame: %lld\n", ctx->max_skipped_frame);
	} else {
		print_repeater_wfdlogger(RPT_ERROR, "max_skipped_frame is invalid %d\n",
			max_skipped_frame);
		ret = -EFAULT;
	}

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}

static int repeater_ioctl_get_status(
	struct repeater_context *ctx, int *status)
{
	unsigned long jiffies_from_usec = usecs_to_jiffies(MAX_WAIT_TIME_GET_STATUS);
	unsigned long flags;
	int wait_time = 0;
	int ret = 0;

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	print_repeater_wfdlogger(RPT_DBG, "ctx->ctx_status.status %d, ctx->error %d\n",
		ctx->ctx_status.status, ctx->error);

	if (ctx->ctx_status.status != REPEATER_CTX_START ||
		g_repeater_test_error == REPEATER_ERR_BAD_STATUS) {
		increase_log_level(ctx, RPT_DBG);
		print_repeater_wfdlogger(RPT_ERROR, "repeater_ioctl_get_status(), status is %d, test error %d\n",
			ctx->ctx_status.status, g_repeater_test_error);
		*status = -REPEATER_ERR_BAD_STATUS;
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return ret;
	}
	if (ctx->error) {
		print_repeater_wfdlogger(RPT_ERROR, "repeater_ioctl_get_status(), ctx->error is %d\n",
			ctx->ctx_status.status);
		*status = ctx->error;
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		return ret;
	}
	spin_unlock_irqrestore(&repeater_spinlock, flags);

	wait_time = wait_event_interruptible_timeout(ctx->wait_queue_error,
		false, jiffies_from_usec);

	print_repeater_wfdlogger(RPT_DBG,
		"wait_event_interruptible_timeout(wait_queue_error), wait_time %d\n", wait_time);

	spin_lock_irqsave(&repeater_spinlock, flags);
	*status = ctx->error;

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}

static int repeater_ioctl_get_log_info(struct repeater_context *ctx, char* log)
{
	int log_size = 0;
	int err = 0;

	if (g_repeater_logger == NULL) {
		print_repeater(RPT_ERROR, "g_repeater_logger is NULL\n");
		return -EFAULT;
	}

	print_repeater(RPT_INFO, "g_repeater_logger rewind %d, offset %d, size %d\n",
		g_repeater_logger->rewind, g_repeater_logger->offset, g_repeater_logger->size);

	if (g_repeater_logger->rewind) {
		log_size = g_repeater_logger->size;
		if (copy_to_user((char __user *)log, g_repeater_logger->log_buf + g_repeater_logger->offset,
			g_repeater_logger->size - g_repeater_logger->offset)) {
			err = -EFAULT;
		}
		if (copy_to_user((char __user *)log + g_repeater_logger->size - g_repeater_logger->offset,
			g_repeater_logger->log_buf, g_repeater_logger->offset)) {
			err = -EFAULT;
		}
	} else {
		log_size = g_repeater_logger->offset;
		if (copy_to_user((char __user *)log, g_repeater_logger->log_buf, g_repeater_logger->offset)) {
			err = -EFAULT;
		}
	}

	if (err) {
		print_repeater(RPT_ERROR, "fail to copy_to_user\n");
		return err;
	} else {
		return log_size;
	}
}

int repeater_ioctl_set_fps(struct repeater_context *ctx, int fps)
{
	int ret = 0;
	unsigned long flags;

	spin_lock_irqsave(&repeater_spinlock, flags);

	print_repeater_wfdlogger(RPT_DBG, "++\n");

	if (fps == 30 || fps == 60) {
		ctx->info.fps = fps;
		ctx->encoding_period_us = ENCODING_PERIOD_TIME_US / ctx->info.fps;
		ctx->mode_change_margin_us = calc_mode_change_margin(ctx->info.fps, ctx->encoding_period_us);
		print_repeater_wfdlogger(RPT_INFO, "fps %d, enc_period_us: %lld, margin_us: %lld\n",
			ctx->info.fps, ctx->encoding_period_us, ctx->mode_change_margin_us);
		if (ctx->ctx_status.mode == REPEATER_CTX_DIRECT_MODE)
			repeater_change_to_repeat_mode(ctx);
	} else {
		print_repeater_wfdlogger(RPT_ERROR, "fps is invalid %d\n",
			fps);
		ret = -EFAULT;
	}

	print_repeater_wfdlogger(RPT_DBG, "--\n");

	spin_unlock_irqrestore(&repeater_spinlock, flags);

	return ret;
}

static int repeater_open(struct inode *inode, struct file *filp)
{
	int ret = 0;
	struct repeater_device *repeater_dev = container_of(filp->private_data,
		struct repeater_device, misc_dev);
	struct repeater_context *ctx;
	struct shared_buffer *shr_bufs;
	unsigned long flags;
	struct wfd_logger_info *wfd_logger_temp;
	int ctx_num;
	int i;
	bool alloc_fail = false;

	print_repeater(RPT_DBG, "++\n");

	ctx_num = atomic_fetch_add_unless(&repeater_dev->ctx_num, 1, REPEATER_MAX_CONTEXTS_NUM);
	if (ctx_num >= REPEATER_MAX_CONTEXTS_NUM) {
		print_repeater(RPT_ERROR, "too many context\n");
		ret = -EBUSY;
		return ret;
	}

	ctx = kzalloc(sizeof(struct repeater_context), GFP_KERNEL);
	if (!ctx) {
		atomic_dec(&repeater_dev->ctx_num);
		ret = -ENOMEM;
		return ret;
	}

	for (i = 0; i < MAX_SHARED_BUF_NUM; i++) {
		ctx->hdr_static_meta[i] = kzalloc(sizeof(struct repeater_hdr_static_metadata), GFP_KERNEL);
		ctx->hdr_dynamic_meta[i] = kzalloc(sizeof(struct repeater_hdr_dynamic_metadata), GFP_KERNEL);
		ctx->dataspace[i] = kzalloc(sizeof(struct repeater_dataspace), GFP_KERNEL);
		if (!ctx->hdr_static_meta[i] || !ctx->hdr_dynamic_meta[i] || !ctx->dataspace[i]) {
			alloc_fail = true;
		}
	}

	ctx->prev_dataspace = kzalloc(sizeof(struct repeater_dataspace), GFP_KERNEL);
	if (!ctx->prev_dataspace)
		alloc_fail = true;

	if (alloc_fail) {
		for (i = 0; i < MAX_SHARED_BUF_NUM; i++) {
			if (ctx->hdr_static_meta[i])
				kfree(ctx->hdr_static_meta[i]);
			if (ctx->hdr_dynamic_meta[i])
				kfree(ctx->hdr_dynamic_meta[i]);
			if (ctx->dataspace[i])
				kfree(ctx->dataspace[i]);
		}
		if (ctx->prev_dataspace)
			kfree(ctx->prev_dataspace);
		atomic_dec(&repeater_dev->ctx_num);
		ret = -ENOMEM;
		return ret;
	}

	ctx->prev_dataspace->color_standard = WFD_BT709;
	ctx->prev_dataspace->color_transfer = WFD_SRGB;
	ctx->prev_dataspace->color_range = WFD_LIMITED;

	ctx->repeater_dev = repeater_dev;
	repeater_dev->ctx[ctx_num] = ctx;

	filp->private_data = ctx;

	ctx->ctx_status.buffer_status = REPEATER_CTX_INIT;
	ctx->ctx_status.status = REPEATER_CTX_STOP;
	ctx->ctx_status.mode = REPEATER_CTX_REPEAT_MODE;

	shr_bufs = &ctx->shared_bufs;
	init_shared_buffer(shr_bufs, MAX_SHARED_BUF_NUM);
	ctx->enc_param.time_stamp = 0;
	ctx->dpu_dpms_off = false;
	ctx->error = 0;
	ctx->nobuf_err_count = 0;
	ctx->prev_capture_timestamp = 0;
	ctx->is_scheduled = false;
	ctx->count_to_direct_mode = 0;

	wfd_logger_temp = wfd_logger_init();
	spin_lock_irqsave(&repeater_spinlock, flags);
	g_repeater_device = repeater_dev;
	g_repeater_logger = wfd_logger_temp;
	print_repeater(RPT_INFO, "repeater node is opened\n");
	spin_unlock_irqrestore(&repeater_spinlock, flags);

	init_waitqueue_head(&ctx->wait_queue_error);

	init_waitqueue_head(&ctx->wait_queue_dump);
	ctx->buf_idx_dump = -1;

	pm_runtime_get_sync(repeater_dev->dev);

	ctx->max_skipped_frame = 1;
	g_repeater_test_error = 0;

	g_repeater_log_level = RPT_INFO;
	ctx->remain_logging_frame = 0;

	INIT_WORK(&ctx->encoding_work, encoding_work_handler);
	INIT_DELAYED_WORK(&ctx->schedule_work, schedule_work_handler);

	hrtimer_init(&ctx->repeat_timer, CLOCK_MONOTONIC, HRTIMER_MODE_ABS);
	ctx->repeat_timer.function = repeat_timer_cb;

	print_repeater(RPT_DBG, "--\n");

	return ret;
}

static int repeater_release(struct inode *inode, struct file *filp)
{
	int ret = 0;
	struct repeater_context *ctx = filp->private_data;
	struct repeater_device *repeater_dev = ctx->repeater_dev;
	unsigned long flags;
	int i;

	print_repeater(RPT_DBG, "++\n");

	if (ctx->ctx_status.status == REPEATER_CTX_START ||
			ctx->ctx_status.status == REPEATER_CTX_PAUSE)
		repeater_ioctl_stop(ctx);

	if (ctx->ctx_status.buffer_status == REPEATER_CTX_MAP)
		repeater_ioctl_unmap_buf(ctx);

	pm_runtime_put_sync(repeater_dev->dev);

	spin_lock_irqsave(&repeater_spinlock, flags);
	if (g_repeater_device->cpu_clk_requested) {
		spin_unlock_irqrestore(&repeater_spinlock, flags);
		repeater_set_decoder_info(0, 0, 0);
		spin_lock_irqsave(&repeater_spinlock, flags);
	}

	print_repeater_wfdlogger(RPT_DBG, "++++\n");
	for (i = 0; i < MAX_SHARED_BUF_NUM; i++) {
		kfree(ctx->hdr_static_meta[i]);
		kfree(ctx->hdr_dynamic_meta[i]);
		kfree(ctx->dataspace[i]);
	}
	kfree(ctx->prev_dataspace);
	kfree(ctx);
	filp->private_data = NULL;

	g_repeater_device = NULL;
	print_repeater_wfdlogger(RPT_INFO, "repeater node is released\n");
	print_repeater_wfdlogger(RPT_DBG, "----\n");
	wfd_logger_deinit(g_repeater_logger);
	g_repeater_logger = NULL;
	spin_unlock_irqrestore(&repeater_spinlock, flags);

	atomic_dec(&repeater_dev->ctx_num);
	print_repeater(RPT_DBG, "--\n");
	return ret;
}

static long repeater_ioctl(struct file *filp,
	unsigned int cmd, unsigned long arg)
{
	int ret = 0;
	struct repeater_context *ctx;
	struct repeater_info info;
	int max_skipped_frame = 0;
	int status;
	int start_mode;
	int fps = 30;

	print_repeater(RPT_DBG, "++\n");

	ctx = filp->private_data;
	if (!ctx) {
		print_repeater(RPT_ERROR, "ctx is NULL\n");
		ret = -ENOTTY;
		return ret;
	}

	switch (cmd) {
	case REPEATER_IOCTL_MAP_BUF:
		if (copy_from_user(&info,
			(struct repeater_info __user *)arg,
			sizeof(struct repeater_info))) {
			ret = -EFAULT;
			break;
		}

		ret = repeater_ioctl_map_buf(ctx, &info);

		if (copy_to_user((struct repeater_info __user *)arg,
			&info,
			sizeof(struct repeater_info))) {
			ret = -EFAULT;
			break;
		}
	break;

	case REPEATER_IOCTL_UNMAP_BUF:
		ret = repeater_ioctl_unmap_buf(ctx);
	break;

	case REPEATER_IOCTL_START:
		if (copy_from_user(&start_mode,
			(int *)arg,
			sizeof(int))) {
			ret = -EFAULT;
			break;
		}
		ret = repeater_ioctl_start(ctx, start_mode);
	break;

	case REPEATER_IOCTL_STOP:
		ret = repeater_ioctl_stop(ctx);
	break;

	case REPEATER_IOCTL_PAUSE:
		ret = repeater_ioctl_pause(ctx);
	break;

	case REPEATER_IOCTL_RESUME:
		ret = repeater_ioctl_resume(ctx);
	break;

	case REPEATER_IOCTL_DUMP:
		ret = repeater_ioctl_dump(ctx);
		if (copy_to_user((int __user *)arg,
			&ctx->buf_idx_dump,
			sizeof(int))) {
			ret = -EFAULT;
			break;
		}
		ctx->buf_idx_dump = -1;
	break;

	case REPEATER_IOCTL_SET_MAX_SKIPPED_FRAME:
		if (copy_from_user(&max_skipped_frame,
			(int __user *)arg, sizeof(int))) {
			ret = -EFAULT;
			break;
		}
		ret = repeater_ioctl_set_max_skipped_frame(ctx, max_skipped_frame);
	break;

	case REPEATER_IOCTL_GET_STATUS:
		ret = repeater_ioctl_get_status(ctx, &status);
		if (copy_to_user((int __user *)arg, &status, sizeof(int))) {
			ret = -EFAULT;
			break;
		}
	break;

	case REPEATER_IOCTL_GET_LOG_INFO:
		ret = repeater_ioctl_get_log_info(ctx, (char __user *)arg);
	break;

	case REPEATER_IOCTL_SET_FPS:
		if (copy_from_user(&fps, (int __user *)arg, sizeof(int))) {
			ret = -EFAULT;
			break;
		}
		ret = repeater_ioctl_set_fps(ctx, fps);
	break;

	default:
		ret = -ENOTTY;
	}

	print_repeater(RPT_DBG, "--\n");
	return ret;

}

#if IS_ENABLED(CONFIG_PM_SLEEP)
static int repeater_suspend(struct device *dev)
{
	print_repeater(RPT_DBG, "\n");
	device_set_wakeup_path(dev);
	return 0;
}

static int repeater_resume(struct device *dev)
{
	print_repeater(RPT_DBG, "\n");
	return 0;
}

static const struct dev_pm_ops repeater_dev_pm_ops = {
	SET_SYSTEM_SLEEP_PM_OPS(repeater_suspend, repeater_resume)
};
#endif


static const struct file_operations repeater_fops = {
	.owner          = THIS_MODULE,
	.open           = repeater_open,
	.release        = repeater_release,
	.unlocked_ioctl = repeater_ioctl,
	.compat_ioctl = repeater_ioctl,
};

static int repeater_get_cpu_min_clk_from_dt(struct repeater_device *repeater_dev) {
	struct device *dev = repeater_dev->dev;
	int len, ret;
	int i;

	print_repeater(RPT_DBG, "++\n");

	len = of_property_count_u32_elems(dev->of_node, "120fps_decoder_cpu_min_clk");
	if (len <= 0) {
		print_repeater(RPT_ERROR, "No 120fps_decoder_cpu_min_clk in dt\n");
		return -1;
	}

	print_repeater(RPT_DBG, "of_property_count_u32_elems len %d\n", len);

	repeater_dev->num_cluster = len / 2;
	repeater_dev->cpu_clk_table = devm_kcalloc(dev, repeater_dev->num_cluster,
				sizeof(struct repeater_cpu_clk) * repeater_dev->num_cluster, GFP_KERNEL);
	ret = of_property_read_u32_array(dev->of_node, "120fps_decoder_cpu_min_clk",
				   (unsigned int *)repeater_dev->cpu_clk_table, len);

	print_repeater(RPT_DBG, "of_property_read_u32_array ret %d\n", ret);

	for (i = 0; i < repeater_dev->num_cluster; i++) {
		print_repeater(RPT_DBG, "i %d, num_cpu %d, cpu_clk %d\n",
			i, repeater_dev->cpu_clk_table[i].num_cpu, repeater_dev->cpu_clk_table[i].cpu_clk);
	}

	print_repeater(RPT_DBG, "--\n");

	return 0;
}

static int repeater_probe(struct platform_device *pdev)
{
	int ret = 0;
	struct repeater_device *repeater_dev;

	print_repeater(RPT_DBG, "++\n");

	repeater_dev = devm_kzalloc(&pdev->dev, sizeof(struct repeater_device),
					GFP_KERNEL);
	if (!repeater_dev)
		return -ENOMEM;

	atomic_set(&repeater_dev->ctx_num, 0);
	repeater_dev->dev = &pdev->dev;
	repeater_dev->misc_dev.minor = MISC_DYNAMIC_MINOR;
	repeater_dev->misc_dev.fops = &repeater_fops;
	repeater_dev->misc_dev.name = NODE_NAME;
	ret = misc_register(&repeater_dev->misc_dev);
	if (ret)
		goto err_misc_register;

	platform_set_drvdata(pdev, repeater_dev);

	pm_runtime_enable(&pdev->dev);

	spin_lock_init(&repeater_spinlock);
	g_repeater_debug_level = RPT_ERROR;

	repeater_get_cpu_min_clk_from_dt(repeater_dev);

	print_repeater(RPT_DBG, "--\n");

	return ret;

err_misc_register:
	print_repeater(RPT_ERROR, "--, err_misc_dev\n");

	return ret;
}

static void repeater_remove(struct platform_device *pdev)
{
	struct repeater_device *repeater_dev = platform_get_drvdata(pdev);

	print_repeater(RPT_DBG, "++\n");

	pm_runtime_disable(&pdev->dev);

	if (repeater_dev) {
		misc_deregister(&repeater_dev->misc_dev);
		kfree(repeater_dev);
	}

	print_repeater(RPT_DBG, "--\n");
}

static void repeater_shutdown(struct platform_device *pdev)
{
	print_repeater(RPT_DBG, "++\n");

	print_repeater(RPT_DBG, "--\n");
}

static const struct of_device_id exynos_repeater_match[] = {
	{
		.compatible = "samsung,exynos-repeater",
	},
	{},
};
MODULE_DEVICE_TABLE(of, exynos_repeater_match);

static struct platform_driver repeater_driver = {
	.probe		= repeater_probe,
	.remove		= repeater_remove,
	.shutdown	= repeater_shutdown,
	.driver = {
		.name	= MODULE_NAME,
		.owner	= THIS_MODULE,
		.of_match_table = of_match_ptr(exynos_repeater_match),
#if IS_ENABLED(CONFIG_PM_SLEEP)
		.pm		= &repeater_dev_pm_ops,
#endif
	}
};

static int exynos_repeater_register(void)
{
	platform_driver_register(&repeater_driver);
	return 0;
}

static void exynos_repeater_unregister(void)
{
	platform_driver_unregister(&repeater_driver);
}

module_init(exynos_repeater_register);
module_exit(exynos_repeater_unregister);
MODULE_AUTHOR("Shinwon Lee <shinwon.lee@samsung.com>");
MODULE_DESCRIPTION("EXYNOS repeater driver");
MODULE_IMPORT_NS(DMA_BUF);
MODULE_LICENSE("GPL");

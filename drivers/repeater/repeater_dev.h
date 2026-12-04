/*
 * Copyright (c) 2017 Samsung Electronics Co., Ltd.
 *             http://www.samsung.com
 *
 * Header file for Exynos REPEATER driver
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef _REPEATER_DEV_H_
#define _REPEATER_DEV_H_

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/device.h>
#include <linux/version.h>
#include <linux/platform_device.h>
#include <linux/miscdevice.h>
#include <linux/types.h>
#include <linux/dma-buf.h>
#include <linux/timer.h>
#include <linux/pm_qos.h>
#include <soc/samsung/exynos_pm_qos.h>
#include <soc/samsung/freq-qos-tracer.h>

#include <media/exynos_repeater.h>

#include "repeater.h"
#include "repeater_buf.h"

#define REPEATER_MAX_CONTEXTS_NUM		1

enum repeater_buffer_status {
	REPEATER_CTX_INIT,
	REPEATER_CTX_MAP,
	REPEATER_CTX_UNMAP,
};

enum repeater_status {
	REPEATER_CTX_STOP,
	REPEATER_CTX_START,
	REPEATER_CTX_PAUSE,
};

enum repeater_mode {
	REPEATER_CTX_REPEAT_MODE,
	REPEATER_CTX_DIRECT_MODE,
};

struct repeater_context_status {
	enum repeater_buffer_status buffer_status;
	enum repeater_status status;
	enum repeater_mode mode;
};

struct repeater_cpu_clk {
	unsigned int num_cpu;
	unsigned int cpu_clk;
};

struct repeater_device {
	struct miscdevice misc_dev;
	struct device *dev;
	atomic_t ctx_num;
	struct repeater_context *ctx[REPEATER_MAX_CONTEXTS_NUM];

	struct repeater_cpu_clk *cpu_clk_table;
	unsigned int num_cluster;
	bool cpu_clk_requested;
};

struct repeater_context {
	struct repeater_device *repeater_dev;
	struct repeater_info info;
	struct dma_buf *dmabufs[MAX_SHARED_BUF_NUM];

	struct shared_buffer shared_bufs;
	struct repeater_encoding_param enc_param;
	uint64_t encoding_period_us;
	uint64_t mode_change_margin_us;
	struct repeater_context_status ctx_status;
	int (*repeater_encode_cb)(int, struct repeater_encoding_param *param);
	int (*repeater_drc_cb)(void);

	struct work_struct encoding_work;
	struct delayed_work schedule_work;

	/* LLWFD DRC */
	bool dpu_dpms_off;

	/* frame skipping */
	uint64_t max_skipped_frame;
	bool is_scheduled;

	wait_queue_head_t wait_queue_error;
	int error;
	int nobuf_err_count;

	/* To tsmux otf unit test */
	int start_mode;

	/* To dump data */
	wait_queue_head_t wait_queue_dump;
	int buf_idx_dump;

	/* log level */
	int remain_logging_frame;

	uint64_t prev_capture_timestamp;
	uint32_t count_to_direct_mode;

	struct hrtimer repeat_timer;

	/* HDR */
	struct repeater_hdr_static_metadata *hdr_static_meta[MAX_SHARED_BUF_NUM];
	struct repeater_hdr_dynamic_metadata *hdr_dynamic_meta[MAX_SHARED_BUF_NUM];
	struct repeater_dataspace *dataspace[MAX_SHARED_BUF_NUM];
	struct repeater_dataspace *prev_dataspace;
};

#define NODE_NAME		"repeater"
#define MODULE_NAME		"exynos-repeater"

#endif /* _REPEATER_DEV_H_ */

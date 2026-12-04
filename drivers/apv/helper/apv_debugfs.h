/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/helper/apv_debugfs.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_DEBUGFS_H
#define __APV_DEBUGFS_H __FILE__

#include <linux/device.h>
#include <linux/platform_device.h>

#include "apv_perf_measure.h"

#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
#include <soc/samsung/exynos/memlogger.h>
#endif

#define APV_DEFAULT_MEMLOG_LEVEL	4
#define APV_DEFAULT_LOGGING_OPTION	0x7

#define APV_DEADC0DE_VAL		0xDEADC0DE

#define APV_TRACE_STR_LEN		80
#define APV_TRACE_COUNT_MAX		1024
#define APV_TRACE_COUNT_PRINT		100

typedef struct apv_trace_data {
	unsigned long long time;
	char str[APV_TRACE_STR_LEN];
} apv_trace_data;

typedef struct apv_trace {
	atomic_t trace_ref;
	apv_trace_data trace_data[APV_TRACE_COUNT_MAX];
} apv_trace;

enum apv_logging_option {
	APV_LOG_NONE		= 0,
	APV_LOG_PRT		= (1 << 0),
	APV_LOG_MEM_PRT		= (1 << 1),
	APV_LOG_MEM_SFR_DUMP	= (1 << 2),
	APV_LOG_MEM		= ((1 << 1) | (1 << 2)),
	APV_LOG_ALL		= 0x7,
};

enum apv_sfr_dump_type {
	APV_DUMP_NONE					= 0,
	APV_DUMP_DEC_SEQ_START				= (1 << 0),
	APV_DUMP_DEC_NAL_START_FIRST			= (1 << 1),
	APV_DUMP_DEC_NAL_START				= (1 << 2),
	APV_DUMP_ENC_SEQ_START				= (1 << 3),
	APV_DUMP_ENC_NAL_START_FIRST			= (1 << 4),
	APV_DUMP_ENC_NAL_START				= (1 << 5),
	APV_DUMP_ERR_INT				= (1 << 6),
	APV_DUMP_WARN_INT				= (1 << 7),
};

enum apv_feature_option {
	APV_OPTION_NONE				= 0,
	APV_OPTION_MEERKAT_DISABLE		= (1 << 0),
	APV_OPTION_STREAM_COPY_BY_FW		= (1 << 1),
	APV_OPTION_STREAM_COPY_BY_DRV		= (1 << 2),
	APV_OPTION_STREAM_COPY_BY_FW_DELAY	= (1 << 3),
};

typedef struct apv_regression {
	/* Regression result */
	unsigned int *val;
	unsigned int cnt;
	bool option;
} apv_regression;

typedef struct apv_info {
	void (*apv_info_callback)(unsigned long, struct seq_file *);
	unsigned long apv_info_callback_arg;
} apv_info;

typedef struct apv_debugfs {
	struct device *device;

	struct dentry *root;

	unsigned int debug_level;
	unsigned int sfr_dump;
	unsigned int feature_option;
	unsigned int sbwc_disable;
	unsigned int perf_boost_mode;
	unsigned int perf_measure;
	unsigned int perf_option;

	unsigned int memlog_level;
	unsigned int logging_option;

	apv_regression regression;
	apv_perf perf;
	apv_trace trace;

	apv_info info;
} apv_debugfs;

int apv_debugfs_probe(apv_debugfs *debugfs, void *private, void __iomem *regs_base,
	struct device *d);
void apv_debugfs_remove(apv_debugfs *debugfs);

void apv_debugfs_init(apv_debugfs *debugfs);
void apv_debugfs_deinit(apv_debugfs *debugfs);

void apv_debugfs_set_apv_info_cb(apv_debugfs *debugfs,
	void (*apv_info_cb)(unsigned long, struct seq_file *), unsigned long apv_info_cb_arg);

#endif /* __APV_DEBUGFS_H */

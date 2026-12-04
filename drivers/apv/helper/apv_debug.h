/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/helper/apv_debug.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_DEBUG_H
#define __APV_DEBUG_H __FILE__

#include <linux/sched/clock.h>

#include "apv_memlog.h"
#include "apv_debugfs.h"

extern unsigned int *g_debug_level;
extern unsigned int *g_feature_option;
extern unsigned int *g_sbwc_disable;
extern unsigned int *g_perf_measure;
extern apv_trace *g_trace;
extern apv_memlog *g_memlog;

#define DEBUG

#ifdef DEBUG

#define APV_DUBUG_STRM_ROW_SIZE	16
#define APV_DUBUG_STRM_GRP_SIZE	1
#define APV_DUBUG_STRM_SIZE	32

/* Debug level:
 * 1: CMD, INT, Ready condition
 * 2: Important information
 * 3: Additional information
 * 4: Memory information
 * 5: QoS information
 * 6: Controls information
 * 8: Lock/Unlock
 * 10: Function in/out
 */
#define apv_debug(level, fmt, args...)							\
	do {										\
		if (*g_debug_level >= level)						\
			printk(KERN_DEBUG "[APV] %s:%d: " fmt, __func__, __LINE__, ##args);	\
		if ((g_memlog->log_enable)						\
			&& (g_memlog->debugfs->logging_option & APV_LOG_MEM_PRT)	\
			&& (g_memlog->debugfs->memlog_level >= level))			\
			memlog_write_printf(g_memlog->log_obj, MEMLOG_LEVEL_INFO,	\
				"[DEBUG] %s:%d: " fmt, __func__, __LINE__, ##args);	\
	} while (0)
#else
#define apv_debug(fmt, args...)
#endif

#define apv_debug_enter() apv_debug(10, "enter\n")
#define apv_debug_leave() apv_debug(10, "leave\n")

#define apv_err(fmt, args...)								\
	do {										\
		printk(KERN_ERR "[APV] %s:%d: " fmt, __func__, __LINE__, ##args); 		\
		if ((g_memlog->log_enable)						\
			&& (g_memlog->debugfs->logging_option & APV_LOG_MEM_PRT))	\
			memlog_write_printf(g_memlog->log_obj, MEMLOG_LEVEL_ERR,	\
				"[ERR] %s:%d: " fmt, __func__, __LINE__, ##args);	\
	} while (0)

#define apv_info(fmt, args...)								\
	do {										\
		printk(KERN_INFO "[APV] %s:%d: " fmt, __func__, __LINE__, ##args);		\
		if ((g_memlog->log_enable)						\
			&& (g_memlog->debugfs->logging_option & APV_LOG_MEM_PRT))	\
			memlog_write_printf(g_memlog->log_obj, MEMLOG_LEVEL_CAUTION,	\
				"[INFO] %s:%d: " fmt, __func__, __LINE__, ##args);	\
	} while (0)


#define apv_strm(level, fmt, args...)							\
	do {										\
		if (*g_debug_level >= level)						\
			print_hex_dump(KERN_ERR, "" fmt, ##args);			\
	} while (0)

static inline void apv_debug_print_strm(u32 level, unsigned char *stream_vir)
{
	if (stream_vir) {
		apv_strm(level, "[APV][Strm] ",
			DUMP_PREFIX_OFFSET, APV_DUBUG_STRM_ROW_SIZE, APV_DUBUG_STRM_GRP_SIZE,
			stream_vir, APV_DUBUG_STRM_SIZE, false);
	}
}

#define APV_TRACE_DEV(fmt, args...)								\
	do {											\
		int cpu = raw_smp_processor_id();						\
		int cnt;									\
		cnt = atomic_inc_return(&g_trace->trace_ref) & (APV_TRACE_COUNT_MAX - 1);		\
		g_trace->trace_data[cnt].time = cpu_clock(cpu);					\
		snprintf(g_trace->trace_data[cnt].str, APV_TRACE_STR_LEN,				\
				fmt, ##args);				\
	} while (0)

#endif /* __APV_DEBUG_H */

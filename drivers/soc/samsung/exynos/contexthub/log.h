/*
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */

#ifndef __LOG_H__
#define __LOG_H__

#include "soc.h"
#include <linux/io.h>

#define LOGBUF_SIZE (80)
#define LOGBUF_TOTAL_SIZE (LOGBUF_SIZE * LOGBUF_NUM)
#define LOGBUF_DATA_SIZE (LOGBUF_SIZE - sizeof(u64) - sizeof(u32) - sizeof(u16) - 3 * sizeof(u8))
#define LOGBUF_FLUSH_THRESHOLD (LOGBUF_NUM / 2)

#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
#include <soc/samsung/exynos/memlogger.h>

struct memlogs {
	struct memlog *memlog_chub;
	struct memlog_obj *memlog_file_chub;
	struct memlog_obj *memlog_obj_chub;
	struct memlog_obj *memlog_arr_file_chub;
	struct memlog_obj *memlog_arr_chub;
	struct memlog_obj *memlog_sram_file_chub;
	struct memlog_obj *memlog_sram_chub;
	struct memlog_obj *memlog_printf_file_chub;
	struct memlog_obj *memlog_printf_chub;
};
#endif

struct logbuf_content {
	char buf[LOGBUF_DATA_SIZE];
	u64 timestamp;
	u32 nextaddr;
	u16 size;
	u8 level;
	u8 error;
	u8 newline;
};

struct ipc_logbuf {
	struct logbuf_content log[LOGBUF_NUM];
	u32 eq;			/* write owner chub (index_writer) */
	u32 dq;			/* read onwer ap (index_reader) */
	u32 size;
	u8 full;
	u8 flush_req;
	u8 flush_active;
	u8 loglevel;
	/* for debug */
	int dbg_full_cnt;
	int errcnt;
	int reqcnt;
	u32 fw_num;
};

struct chub_log {
	atomic_t kthread_run;
	wait_queue_head_t kthread_wait;
	struct task_struct *thread;
	struct ipc_logbuf *logbuf;
#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
	/* memlogger */
	struct memlogs mlog;
#endif
};

void rt_log_init(void);
ssize_t rt_logbuf_read(char *buf, size_t size, loff_t offset);
void log_notify_thread(void *data);
int log_suspend(void *data);
int log_init(void *data);
void chub_printf(struct device *dev, int level, int fw_idx, const char *fmt, ...);
#define nanohub_debug(fmt, ...)				chub_printf(NULL, 'D', 0, fmt, ##__VA_ARGS__)
#define nanohub_info(fmt, ...)				chub_printf(NULL, 'I', 0, fmt, ##__VA_ARGS__)
#define nanohub_warn(fmt, ...)				chub_printf(NULL, 'W', 0, fmt, ##__VA_ARGS__)
#define nanohub_err(fmt, ...)				chub_printf(NULL, 'E', 0, fmt, ##__VA_ARGS__)
#define nanohub_dev_debug(dev, fmt, ...)	chub_printf(dev, 'D', 0, fmt, ##__VA_ARGS__)
#define nanohub_dev_info(dev, fmt, ...)		chub_printf(dev, 'I', 0, fmt, ##__VA_ARGS__)
#define nanohub_dev_warn(dev, fmt, ...)		chub_printf(dev, 'W', 0, fmt, ##__VA_ARGS__)
#define nanohub_dev_err(dev, fmt, ...)		chub_printf(dev, 'E', 0, fmt, ##__VA_ARGS__)

#endif

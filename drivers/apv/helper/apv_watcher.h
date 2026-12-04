/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/helper/apv_watcher.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_WATCHER_H
#define __APV_WATCHER_H __FILE__

#include <asm/atomic.h>
#include <linux/workqueue.h>
#include <linux/timer.h>

#define APV_NUM_WATCHER_NAME 25

typedef struct apv_watcher {
	struct workqueue_struct *wt_workqueue;
	struct work_struct wt_work;
	atomic_t mk_worker_run;

	atomic_t wt_tick_running;
	atomic_t wt_tick_cnt;

	spinlock_t slock; /* for locking watcher operation */
	unsigned int wt_tick_interval;
	unsigned int wt_tick_cnt_watching;
	char wt_name[APV_NUM_WATCHER_NAME];

	struct timer_list wt_timer;

	void (*wt_callback)(unsigned long arg, const char *fmt);
	unsigned long wt_callback_arg;
} apv_watcher;

int apv_watcher_probe(apv_watcher *watcher);
void apv_watcher_remove(apv_watcher *watcher);

void apv_watcher_init(apv_watcher *watcher, unsigned int i, unsigned int c, const char *n);
void apv_watcher_deinit(apv_watcher *watcher);

void apv_watcher_set_cb(apv_watcher *watcher,
	void (*cb)(unsigned long, const char *), unsigned long cb_arg);

void apv_watcher_worker(struct work_struct *work);
void apv_watcher_tick(struct timer_list *timer);

void apv_watcher_start_tick(apv_watcher *watcher);
void apv_watcher_stop_tick(apv_watcher *watcher);

#endif /* __APV_WATCHER_H */

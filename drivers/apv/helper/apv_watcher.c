// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/helper/apv_watcher.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/kernel.h>

#include "apv_watcher.h"
#include "apv_debug.h"

int apv_watcher_probe(apv_watcher *watcher)
{
	apv_debug_enter();

	watcher->wt_workqueue = create_singlethread_workqueue("apv/watcher");
	if (!watcher->wt_workqueue) {
		return -1; // error
	}

	INIT_WORK(&watcher->wt_work, apv_watcher_worker);

	apv_debug_leave();
	return 0;
}

void apv_watcher_remove(apv_watcher *watcher)
{
	apv_debug_enter();

	flush_workqueue(watcher->wt_workqueue);
	destroy_workqueue(watcher->wt_workqueue);

	apv_debug_leave();
}

void apv_watcher_init(apv_watcher *watcher, unsigned int i, unsigned int c, const char *n)
{
	apv_debug_enter();

	atomic_set(&watcher->mk_worker_run, 0);
	atomic_set(&watcher->wt_tick_running, 0);
	atomic_set(&watcher->wt_tick_cnt, 0);

	spin_lock_init(&watcher->slock);

	watcher->wt_tick_interval = i;
	watcher->wt_tick_cnt_watching = c;
	snprintf(watcher->wt_name, APV_NUM_WATCHER_NAME, n);

	timer_setup(&watcher->wt_timer, apv_watcher_tick, 0);

	apv_debug_leave();
}

void apv_watcher_deinit(apv_watcher *watcher)
{
	apv_debug_enter();

	del_timer_sync(&watcher->wt_timer);

	apv_debug_leave();
}

void apv_watcher_set_cb(apv_watcher *watcher,
	void (*cb)(unsigned long, const char *), unsigned long cb_arg)
{
	apv_debug_enter();

	watcher->wt_callback = cb;
	watcher->wt_callback_arg = cb_arg;

	apv_debug_leave();
}

void apv_watcher_worker(struct work_struct *work)
{
	apv_watcher *watcher = NULL;
	char err_message[128];

	apv_debug_enter();

	watcher = container_of(work, apv_watcher, wt_work);

	if (atomic_read(&watcher->mk_worker_run) == 1) {
		apv_debug_leave();
		return;
	}

	atomic_set(&watcher->mk_worker_run, 1);
	snprintf(err_message, 128, "[%s] call the callback function\n", watcher->wt_name);
	apv_err("[%s] call the callback function\n", watcher->wt_name);

	watcher->wt_callback(watcher->wt_callback_arg, err_message);

	apv_debug_leave();
}

void apv_watcher_tick(struct timer_list *timer)
{
	apv_watcher *watcher = from_timer(watcher, timer, wt_timer);
	unsigned long flags;

	apv_debug_enter();

	apv_debug(8, "lock: watcher->slock\n");
	spin_lock_irqsave(&watcher->slock, flags);

	if (atomic_read(&watcher->wt_tick_running) == 0) {
		spin_unlock_irqrestore(&watcher->slock, flags);
		apv_debug(8, "unlock: watcher->slock\n");
		apv_debug_leave();
		return;
	}

	atomic_inc(&watcher->wt_tick_cnt);
	apv_debug(2, "[%s] tick_count = %d\n", watcher->wt_name, atomic_read(&watcher->wt_tick_cnt));

	if (atomic_read(&watcher->wt_tick_cnt) >= watcher->wt_tick_cnt_watching) {
		apv_err("[%s] Time's up (%d tick_cnt). stop ticking\n",
			watcher->wt_name, atomic_read(&watcher->wt_tick_cnt));
		atomic_set(&watcher->wt_tick_running, 0);

		queue_work(watcher->wt_workqueue, &watcher->wt_work);
	} else {
		apv_debug(2, "[%s] update ticking\n", watcher->wt_name);
		mod_timer(&watcher->wt_timer, jiffies + msecs_to_jiffies(watcher->wt_tick_interval));
	}

	spin_unlock_irqrestore(&watcher->slock, flags);
	apv_debug(8, "unlock: watcher->slock\n");

	apv_debug_leave();
}

void apv_watcher_start_tick(apv_watcher *watcher)
{
	unsigned long flags;

	apv_debug_enter();

	apv_debug(8, "lock: watcher->slock\n");
	spin_lock_irqsave(&watcher->slock, flags);

	apv_debug(2, "[%s] start ticking\n", watcher->wt_name);
	atomic_set(&watcher->wt_tick_running, 1);
	mod_timer(&watcher->wt_timer, jiffies + msecs_to_jiffies(watcher->wt_tick_interval));

	atomic_set(&watcher->wt_tick_cnt, 0);
	atomic_set(&watcher->mk_worker_run, 0);

	spin_unlock_irqrestore(&watcher->slock, flags);
	apv_debug(8, "unlock: watcher->slock\n");

	apv_debug_leave();
}

void apv_watcher_stop_tick(apv_watcher *watcher)
{
	unsigned long flags;

	apv_debug_enter();

	apv_debug(8, "lock: watcher->slock\n");
	spin_lock_irqsave(&watcher->slock, flags);

	apv_debug(2, "[%s] stop ticking\n", watcher->wt_name);
	atomic_set(&watcher->wt_tick_running, 0);

	spin_unlock_irqrestore(&watcher->slock, flags);
	apv_debug(8, "unlock: watcher->slock\n");

	apv_debug_leave();
}

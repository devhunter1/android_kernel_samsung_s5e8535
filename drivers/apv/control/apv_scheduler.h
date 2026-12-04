/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/control/apv_scheduler.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_SCHEDULER_H
#define __APV_SCHEDULER_H __FILE__

#include <linux/list.h>
#include <linux/spinlock.h>

#include "apv_butler.h"
#include "apv_task.h"

#include "hal/apv_object.h"
#include "hal/apv_pm.h"

typedef struct apv_task_queue {
	struct list_head head;
	unsigned int count;
} apv_task_queue;

typedef struct apv_scheduler {
	apv_object parent;

	spinlock_t slock; /* for locking task queues */

	apv_task_queue sys_task_queue;
	apv_task_queue rt_task_queue; /* For real-time encoding/decoding tasks */
	apv_task_queue be_task_queue; /* For best-effort encoding/decoding tasks */

	bool apv_working;

	apv_butler *butler;
} apv_scheduler;

void apv_scheduler_probe(apv_scheduler *sched, apv_butler *b,
	apv_platdata *p, apv_debugfs *d, apv_pm *pm);
void apv_scheduler_remove(apv_scheduler *sched);

void apv_scheduler_init(apv_scheduler *sched);
void apv_scheduler_deinit(apv_scheduler *sched);

int apv_scheduler_add_task(apv_scheduler *sched, apv_task *task);
int apv_scheduler_remove_task(apv_scheduler *sched, apv_task *task);

/*
 * One of the following three functions
 * should be called at the end of ISR.
 * Otherwise, the scheduler will not work ever.
 */
int apv_scheduler_add_task_i(apv_scheduler *sched, apv_task *task);
int apv_scheduler_schedule_i(apv_scheduler *sched);
int apv_scheduler_no_schedule_i(apv_scheduler *sched);

#endif /* __APV_SCHEDULER_H */

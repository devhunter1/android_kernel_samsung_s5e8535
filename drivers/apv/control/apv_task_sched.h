/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/control/apv_task_sched.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_TASK_SCHED_H
#define __APV_TASK_SCHED_H __FILE__

#include "apv_scheduler.h"
#include "apv_task.h"

typedef struct apv_task_sched {
	apv_task parent;

	apv_scheduler *scheduler;

	int (*add_task)(struct apv_task *, bool);
	int (*remove_task)(struct apv_task *);
} apv_task_sched;

int apv_task_sched_init(apv_task_sched *task, int id, apv_scheduler *s, apv_api *a,
	apv_task_priority p, apv_task_type t);
int apv_task_sched_deinit(apv_task_sched *task);

#endif /* __APV_TASK_SCHED_H */

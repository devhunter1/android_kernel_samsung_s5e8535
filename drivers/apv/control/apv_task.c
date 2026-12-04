// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/control/apv_task.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/jiffies.h>
#include <linux/sched.h>

#include "apv_task.h"

static int __apv_task_wait_task(apv_task *task)
{
	apv_waitable *waitable = (apv_waitable *)task;
	int ret;

	apv_debug_enter();

	ret = waitable->wait_waitable(waitable);

	apv_debug_leave();
	return ret;
}

static int __apv_task_wakeup_task(apv_task *task)
{
	apv_waitable *waitable = (apv_waitable *)task;
	int ret;

	apv_debug_enter();

	ret = waitable->wakeup_waitable(waitable);

	apv_debug_leave();
	return ret;
}

int apv_task_init(apv_task *task, int id, apv_api *a, apv_task_priority p, apv_task_type t)
{
	apv_waitable_init((apv_waitable *)task);

	INIT_LIST_HEAD(&task->list);

	task->task_id = id;
	task->api = a;
	task->task_priority = p;
	task->task_type = t;

	task->instance_id = -1;

	apv_task_set_state_off_queue(task);

	spin_lock_init(&task->slock);

	task->wait_task = __apv_task_wait_task;
	task->wakeup_task = __apv_task_wakeup_task;

	return 0;
}

int apv_task_deinit(apv_task *task)
{
	apv_waitable_deinit((apv_waitable *)task);

	return 0;
}

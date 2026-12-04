// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/control/apv_task_sched.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_task_sched.h"

static int __apv_task_sched_add(apv_task *task, bool on_isr)
{
	int ret = -1;
	apv_task_sched *task_sched = (apv_task_sched *)task;
	unsigned long flags;

	apv_debug_enter();

	if (apv_task_is_not_free(task)) {
		apv_err("task is not on free state (instance_id = %d, type = %d, state = %d).\n",
			apv_task_get_instance_id(task), task->task_type, task->task_state);
		apv_debug_leave();
		return ret;
	}

	apv_debug(8, "lock: task->slock\n");
	spin_lock_irqsave(&task->slock, flags);

	apv_task_set_state_on_queue(task);
	if (on_isr)
		ret = apv_scheduler_add_task_i(task_sched->scheduler, task);
	else
		ret = apv_scheduler_add_task(task_sched->scheduler, task);

	if (ret != 0) {
		apv_err("failed to add the task\n");
		apv_task_set_state_off_queue(task);
	}

	spin_unlock_irqrestore(&task->slock, flags);
	apv_debug(8, "unlock: task->slock\n");

	apv_debug_leave();
	return ret;
}

static int __apv_task_sched_remove(apv_task *task)
{
	int ret = -1;
	apv_task_sched *task_sched = (apv_task_sched *)task;
	unsigned long flags;

	apv_debug_enter();

	if (apv_task_is_free(task)) {
		apv_err("task is on free state.\n");
		apv_debug_leave();
		return ret;
	}

	apv_debug(8, "lock: task->slock\n");
	spin_lock_irqsave(&task->slock, flags);

	ret = apv_scheduler_remove_task(task_sched->scheduler, task);
	if (ret != 0)
		apv_debug(2, "failed to remove the task\n");

	spin_unlock_irqrestore(&task->slock, flags);
	apv_debug(8, "unlock: task->slock\n");

	apv_debug_leave();
	return ret;
}

int apv_task_sched_init(apv_task_sched *task, int id, apv_scheduler *s, apv_api *a,
	apv_task_priority p, apv_task_type t)
{
	apv_task_init((apv_task *)task, id, a, p, t);

	task->scheduler = s;

	task->add_task = __apv_task_sched_add;
	task->remove_task = __apv_task_sched_remove;

	return 0;
}

int apv_task_sched_deinit(apv_task_sched *task)
{
	apv_task_deinit((apv_task *)task);

	return 0;
}

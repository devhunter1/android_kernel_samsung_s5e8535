// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/control/apv_scheduler.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_scheduler.h"

#include "helper/apv_debug.h"

void apv_scheduler_probe(apv_scheduler *sched, apv_butler *b,
	apv_platdata *p, apv_debugfs *d, apv_pm *pm)
{
	apv_debug_enter();

	apv_object_probe(&sched->parent, p, d, pm);

	sched->butler = b;

	apv_debug_leave();
}

void apv_scheduler_remove(apv_scheduler *sched)
{
	apv_debug_enter();

	apv_object_remove(&sched->parent);

	apv_debug_leave();
}

void apv_scheduler_init(apv_scheduler *sched)
{
	apv_debug_enter();

	spin_lock_init(&sched->slock);

	INIT_LIST_HEAD(&sched->sys_task_queue.head);
	INIT_LIST_HEAD(&sched->rt_task_queue.head);
	INIT_LIST_HEAD(&sched->be_task_queue.head);

	sched->sys_task_queue.count = 0;
	sched->rt_task_queue.count = 0;
	sched->be_task_queue.count = 0;

	sched->apv_working = false;

	apv_debug_leave();
}

void apv_scheduler_deinit(apv_scheduler *sched)
{
	apv_debug_enter();

	apv_debug_leave();
}

static apv_task *__apv_scheduler_get_del_task(apv_scheduler *sched)
{
	apv_task *task = NULL;

	apv_debug_enter();

	if (list_empty(&sched->sys_task_queue.head)) {
		if (list_empty(&sched->rt_task_queue.head)) {
			if (list_empty(&sched->be_task_queue.head)) {
				apv_debug_leave();
				return NULL;
			}

			task = list_entry(sched->be_task_queue.head.next, apv_task, list);
			list_del(&task->list);
			sched->be_task_queue.count--;

			apv_debug(2, "BE task (priority: %d, type: %d, id: %d) is selected.\n",
				task->task_priority, task->task_type, task->task_id);

			apv_debug_leave();
			return task;
		}

		task = list_entry(sched->rt_task_queue.head.next, apv_task, list);
		list_del(&task->list);
		sched->rt_task_queue.count--;

		apv_debug(2, "RT task (priority: %d, type: %d, id: %d) is selected.\n",
			task->task_priority, task->task_type, task->task_id);

		apv_debug_leave();
		return task;
	}

	task = list_entry(sched->sys_task_queue.head.next, apv_task, list);
	list_del(&task->list);
	sched->sys_task_queue.count--;

	apv_debug(2, "System task (priority: %d, type: %d, id: %d) is selected.\n",
		task->task_priority, task->task_type, task->task_id);

	apv_debug_leave();
	return task;
}

/*
 * this function should be protected by apv_scheduler.lock
 * sched->apv_working should be false
 */
static int __apv_scheduler_schedule_l(apv_scheduler *sched)
{
	apv_task *next_task = __apv_scheduler_get_del_task(sched);

	apv_debug_enter();

	if (next_task != NULL) {
		apv_butler_queue_task(sched->butler, next_task);

		apv_debug_leave();
		return 0;
	}

	apv_debug_leave();
	return -1;
}

static apv_task_queue *__apv_scheduler_get_queue(apv_scheduler *sched, apv_task *task)
{
	apv_task_queue *queue;

	apv_debug_enter();

	switch (task->task_priority) {
	case APV_TASK_SYSTEM:
		queue = &sched->sys_task_queue;
		break;
	case APV_TASK_REAL_TIME:
		queue = &sched->rt_task_queue;
		break;
	case APV_TASK_BEST_EFFORT:
		queue = &sched->be_task_queue;
		break;
	default:
		apv_err("Invalid task priority (%d)\n", task->task_priority);
		break;
	}

	apv_debug_leave();
	return queue;
}

int apv_scheduler_add_task(apv_scheduler *sched, apv_task *task)
{
	unsigned long flags;
	apv_task_queue *queue;
	int ret = -1;

	apv_debug_enter();

	if (task == NULL) {
		apv_err("task is NULL.\n");
		apv_debug_leave();
		return -1;
	}

	apv_debug(8, "lock: sched->slock\n");
	spin_lock_irqsave(&sched->slock, flags);

	queue = __apv_scheduler_get_queue(sched, task);

	list_add_tail(&task->list, &queue->head);
	queue->count++;

	if (sched->apv_working == false) {
		ret = __apv_scheduler_schedule_l(sched);
		if (ret == 0) { // the task is scheduled to start
			sched->apv_working = true;
		} else {
			apv_err("__apv_scheduler_schedule_l() failed.\n");
		}
	}

	spin_unlock_irqrestore(&sched->slock, flags);
	apv_debug(8, "unlock: sched->slock\n");

	apv_debug_leave();
	return 0;
}

int apv_scheduler_remove_task(apv_scheduler *sched, apv_task *task)
{
	apv_task *obj;
	unsigned long flags;
	apv_task_queue *queue;
	int ret  = -1;

	apv_debug_enter();

	if (task == NULL) {
		apv_debug_leave();
		return ret;
	}

	apv_debug(2, "task (priority: %d, type: %d, id: %d) is requested to be removed.\n",
		task->task_priority, task->task_type, task->task_id);

	apv_debug(8, "lock: sched->slock\n");
	spin_lock_irqsave(&sched->slock, flags);

	queue = __apv_scheduler_get_queue(sched, task);

	list_for_each_entry(obj, &queue->head, list) {
		if (apv_task_same_task(task, obj)) {
			list_del(&obj->list);
			apv_task_set_state_off_queue(obj);

			ret = 0;
			apv_debug(2, "found the task and removed it from the queue.\n");
			break;
		}
	}

	spin_unlock_irqrestore(&sched->slock, flags);
	apv_debug(8, "unlock: sched->slock\n");

	apv_debug_leave();
	return ret;
}

int apv_scheduler_add_task_i(apv_scheduler *sched, apv_task *task)
{
	unsigned long flags;
	apv_task_queue *queue;
	int ret = -1;

	apv_debug_enter();

	if (task == NULL) {
		apv_err("task is NULL.\n");
		sched->apv_working = false;
		apv_debug_leave();
		return -1;
	}

	apv_debug(8, "lock: sched->slock\n");
	spin_lock_irqsave(&sched->slock, flags);

	queue = __apv_scheduler_get_queue(sched, task);

	list_add_tail(&task->list, &queue->head);
	queue->count++;

	ret = __apv_scheduler_schedule_l(sched);
	if (ret == -1) {
		apv_err("__apv_scheduler_schedule_l() failed.\n");
		sched->apv_working = false;
	}

	spin_unlock_irqrestore(&sched->slock, flags);
	apv_debug(8, "unlock: sched->slock\n");

	apv_debug_leave();
	return 0;
}

int apv_scheduler_schedule_i(apv_scheduler *sched)
{
	unsigned long flags;
	int ret = -1;

	apv_debug_enter();

	apv_debug(8, "lock: sched->slock\n");
	spin_lock_irqsave(&sched->slock, flags);

	ret = __apv_scheduler_schedule_l(sched);
	if (ret == -1) {
		sched->apv_working = false;
	}

	spin_unlock_irqrestore(&sched->slock, flags);
	apv_debug(8, "unlock: sched->slock\n");

	apv_debug_leave();
	return ret;
}

int apv_scheduler_no_schedule_i(apv_scheduler *sched)
{
	unsigned long flags;
	int ret = -1;

	apv_debug_enter();

	apv_debug(8, "lock: sched->slock\n");
	spin_lock_irqsave(&sched->slock, flags);

	sched->apv_working = false;

	spin_unlock_irqrestore(&sched->slock, flags);
	apv_debug(8, "unlock: sched->slock\n");

	apv_debug_leave();
	return ret;
}

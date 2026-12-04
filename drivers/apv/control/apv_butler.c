// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/control/apv_butler.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_butler.h"

#include "helper/apv_debug.h"

static void apv_butler_worker(struct work_struct *work)
{
	apv_butler *butler = NULL;

	apv_debug_enter();

	butler = container_of(work, apv_butler, butler_work);

	if (butler->task == NULL) {
		apv_debug_leave();
		return;
	}

	butler->task->trigger_task(butler->task);

	apv_debug_leave();
}

void apv_butler_probe(apv_butler *butler, apv_platdata *p, apv_debugfs *d, apv_pm *pm)
{
	apv_debug_enter();

	apv_object_probe(&butler->parent, p, d, pm);

	apv_debug_leave();
}

void apv_butler_remove(apv_butler *butler)
{
	apv_debug_enter();

	apv_object_remove(&butler->parent);

	apv_debug_leave();
}

int apv_butler_init(apv_butler *butler)
{
	int ret = 0;

	apv_debug_enter();

	butler->butler_wq = alloc_workqueue("apv/butler", WQ_UNBOUND|WQ_MEM_RECLAIM|WQ_HIGHPRI, 1);
	if (butler->butler_wq == NULL) {
		apv_err("failed to get work_queue, alloc_workqueue()\n");
		apv_debug_leave();
		ret = -ENOENT;
		return ret;
	}
	INIT_WORK(&butler->butler_work, apv_butler_worker);

	butler->task = NULL;
	spin_lock_init(&butler->slock);

	apv_debug_leave();

	return ret;
}

void apv_butler_deinit(apv_butler *butler)
{
	apv_debug_enter();

	flush_workqueue(butler->butler_wq);
	destroy_workqueue(butler->butler_wq);

	apv_debug_leave();
}

int apv_butler_queue_task(apv_butler *butler, apv_task *task)
{
	int ret = -1;
	unsigned long flags;

	apv_debug_enter();

	apv_debug(8, "lock: butler->slock\n");
	spin_lock_irqsave(&butler->slock, flags);

	if (butler->task != NULL) {
		apv_err("butler->task is occupied.\n");
		ret = -1;
	} else {
		butler->task = task;
		apv_task_set_state_start_working(task);

		queue_work(butler->butler_wq, &butler->butler_work);
		ret = 0;
	}

	spin_unlock_irqrestore(&butler->slock, flags);
	apv_debug(8, "unlock: butler->slock\n");

	apv_debug_leave();
	return ret;
}

apv_task *apv_butler_dequeue_task_i(apv_butler *butler)
{
	unsigned long flags;
	apv_task *ret_task = NULL;

	apv_debug_enter();

	apv_debug(8, "lock: butler->slock\n");
	spin_lock_irqsave(&butler->slock, flags);

	ret_task = butler->task;
	butler->task = NULL;

	spin_unlock_irqrestore(&butler->slock, flags);
	apv_debug(8, "unlock: butler->slock\n");

	apv_debug_leave();
	return ret_task;
}

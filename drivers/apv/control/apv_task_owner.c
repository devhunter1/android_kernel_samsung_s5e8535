// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/control/apv_task_owner.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_task_owner.h"
#include "apv_task_sched.h"

static void __apv_task_owner_add_task(apv_task *task)
{
	apv_task_sched *task_sched = (apv_task_sched *)task;

	apv_debug_enter();

	task_sched->add_task(task, false);

	apv_debug_leave();
}

static int __apv_task_owner_remove_task(apv_task *task)
{
	apv_task_sched *task_sched = (apv_task_sched *)task;
	int ret;

	apv_debug_enter();

	ret = task_sched->remove_task(task);

	apv_debug_leave();
	return ret;
}

static int __apv_task_owner_wait(apv_task_owner *owner, apv_task *task)
{
	int ret = 0;

	apv_debug_enter();

	apv_debug(2, "task type = %d\n", task->task_type);

	switch (task->task_type) {
	case APV_TASK_TYPE_HW_INIT:
	case APV_TASK_TYPE_SYS_INIT:
	case APV_TASK_TYPE_OPEN:
	case APV_TASK_TYPE_DEC_SEQ:
	case APV_TASK_TYPE_ENC_SEQ:
	case APV_TASK_TYPE_CLOSE:
	case APV_TASK_TYPE_CFLUSH:
	case APV_TASK_TYPE_DEC_FRAME:
	case APV_TASK_TYPE_ENC_FRAME:
		ret = task->wait_task(task);
		break;
	default:
		break;
	}

	apv_debug_leave();
	return ret;
}

void apv_task_owner_probe(apv_task_owner *owner, apv_platdata *p, apv_debugfs *d, apv_pm *pm,
	bool is_inst)
{
	apv_object_probe(&owner->parent, p, d, pm);

	owner->is_instance = is_inst;

	owner->add_task = __apv_task_owner_add_task;
	owner->remove_task = __apv_task_owner_remove_task;
	owner->wait_task = __apv_task_owner_wait;
}

void apv_task_owner_remove(apv_task_owner *owner)
{
	apv_object_remove(&owner->parent);
}

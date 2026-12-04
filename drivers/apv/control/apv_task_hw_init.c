// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/control/apv_task_hw_init.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_task_hw_init.h"

int apv_task_hw_init_init(apv_task_hw_init *task, int id, apv_scheduler *s, apv_api *a,
	apv_task_priority p, apv_task_type t)
{
	apv_task *ptask = (apv_task *)task;

	apv_task_oneshot_init((apv_task_oneshot *)task, id, s, a, p, t);

	ptask->trigger_task = apv_task_hw_init_trigger;
	ptask->complete_task = apv_task_hw_init_complete;

	return 0;
}

int apv_task_hw_init_deinit(apv_task_hw_init *task)
{
	return 0;
}

int apv_task_hw_init_set_data(apv_task_hw_init *task, apv_drm_regs *drm)
{
	task->drm_regs = drm;

	return 0;
}

int apv_task_hw_init_trigger(apv_task *task)
{
	int ret = 0;
	apv_task_hw_init *ctask = (apv_task_hw_init *)task;

	apv_debug_enter();

	apv_hw_init_s(task->api, ctask->drm_regs);

	apv_debug_leave();
	return ret;
}

apv_task_done_type apv_task_hw_init_complete(apv_task *task)
{
	apv_task_hw_init *ctask = (apv_task_hw_init *)task;

	apv_debug_enter();

	apv_hw_init_d(task->api, ctask->drm_regs);

	apv_task_set_state_stop_working(task);

	task->wakeup_task(task);

	apv_debug_leave();
	return APV_TASK_DONE_STOP;
}

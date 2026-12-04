// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/control/apv_task_open.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_task_open.h"

int apv_task_open_init(apv_task_open *task, int id, apv_scheduler *s, apv_api *a,
	apv_task_priority p, apv_task_type t)
{
	apv_task *ptask = (apv_task *)task;

	apv_task_oneshot_init((apv_task_oneshot *)task, id, s, a, p, t);

	ptask->trigger_task = apv_task_open_trigger;
	ptask->complete_task = apv_task_open_complete;

	return 0;
}

int apv_task_open_deinit(apv_task_open *task)
{
	apv_task_oneshot_deinit((apv_task_oneshot *)task);

	return 0;
}

/*
 * When this function is called the following information should be set
 * and never be changed afterward.
 *
 * com->h2r_command.enc_or_dec;
 * com->ctx_mem_info;
 */
int apv_task_open_set_data(apv_task_open *task, apv_com_regs *com)
{
	task->com_regs = com;

	return 0;
}

int apv_task_open_trigger(apv_task *task)
{
	apv_task_open *ctask = (apv_task_open *)task;

	apv_debug_enter();

	apv_open_instance_s(task->api, task->task_id, ctask->com_regs);

	apv_debug_leave();
	return 0;
}

apv_task_done_type apv_task_open_complete(apv_task *task)
{
	apv_task_open *ctask = (apv_task_open *)task;

	apv_debug_enter();

	apv_task_set_err_code(task, apv_open_instance_d(task->api, ctask->com_regs));

	apv_debug(2, "instance id = %d\n", ctask->com_regs->ret_instance_id);

	apv_task_set_instance_id(task, ctask->com_regs->ret_instance_id);

	apv_task_set_state_stop_working(task);

	task->wakeup_task(task);

	apv_debug_leave();
	return APV_TASK_DONE_STOP;
}

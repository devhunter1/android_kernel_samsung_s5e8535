// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/control/apv_task_dec_seq.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_task_dec_seq.h"

int apv_task_dec_seq_init(apv_task_dec_seq *task, int id, apv_scheduler *s, apv_api *a,
	apv_task_priority p, apv_task_type t)
{
	apv_task *ptask = (apv_task *)task;

	apv_task_oneshot_init((apv_task_oneshot *)task, id, s, a, p, t);

	ptask->trigger_task = apv_task_dec_seq_trigger;
	ptask->complete_task = apv_task_dec_seq_complete;

	return 0;
}

int apv_task_dec_seq_deinit(apv_task_dec_seq *task)
{
	apv_task_oneshot_deinit((apv_task_oneshot *)task);

	return 0;
}

int apv_task_dec_seq_set_data(apv_task_dec_seq *task, apv_com_regs *com, apv_dec_regs *dec)
{
	task->com_regs = com;
	task->dec_regs = dec;

	return 0;
}

int apv_task_dec_seq_trigger(apv_task *task)
{
	apv_task_dec_seq *ctask = (apv_task_dec_seq *)task;

	apv_debug_enter();

	apv_dec_seq_s(task->api, task->task_id, ctask->com_regs, ctask->dec_regs);

	apv_debug_leave();
	return 0;
}

apv_task_done_type apv_task_dec_seq_complete(apv_task *task)
{
	apv_task_dec_seq *ctask = (apv_task_dec_seq *)task;

	apv_debug_enter();

	apv_task_set_err_code(task, apv_dec_seq_d(task->api, ctask->com_regs, ctask->dec_regs));

	apv_task_set_state_stop_working(task);

	task->wakeup_task(task);

	apv_debug_leave();
	return APV_TASK_DONE_STOP;
}

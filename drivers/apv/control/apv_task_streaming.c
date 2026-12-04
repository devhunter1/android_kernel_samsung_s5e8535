// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/control/apv_task_streaming.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_task_streaming.h"

int apv_task_streaming_init(apv_task_streaming *task, int id, apv_scheduler *s, apv_api *a,
	apv_task_priority p, apv_task_type t)
{
	apv_task_sched_init((apv_task_sched *)task, id, s, a, p, t);

	task->handle_frame_done_cb = NULL;
	task->handle_frame_done_cb_arg = 0;

	return 0;
}

int apv_task_streaming_deinit(apv_task_streaming *task)
{
	apv_task_sched_deinit((apv_task_sched *)task);

	return 0;
}

void apv_task_streaming_set_fd_cb(apv_task_streaming *task,
	apv_task_done_type (*cb)(unsigned long), unsigned long cb_arg)
{
	task->handle_frame_done_cb = cb;
	task->handle_frame_done_cb_arg = cb_arg;
}

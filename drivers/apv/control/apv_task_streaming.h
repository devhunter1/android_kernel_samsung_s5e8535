/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/control/apv_task_streaming.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_TASK_STREAMING_H
#define __APV_TASK_STREAMING_H __FILE__

#include "apv_task_sched.h"

typedef struct apv_task_streaming {
	apv_task_sched parent;

	apv_task_done_type (*handle_frame_done_cb)(unsigned long arg);
	unsigned long handle_frame_done_cb_arg;
} apv_task_streaming;

int apv_task_streaming_init(apv_task_streaming *task, int id, apv_scheduler *s, apv_api *a,
	apv_task_priority p, apv_task_type t);
int apv_task_streaming_deinit(apv_task_streaming *task);

void apv_task_streaming_set_fd_cb(apv_task_streaming *task,
	apv_task_done_type (*cb)(unsigned long), unsigned long cb_arg);

#endif /* __APV_TASK_STREAMING_H */

/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/control/apv_task_oneshot.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_TASK_ONESHOT_H
#define __APV_TASK_ONESHOT_H __FILE__

#include "apv_task_sched.h"

typedef struct apv_task_oneshot {
	apv_task_sched parent;
} apv_task_oneshot;

int apv_task_oneshot_init(apv_task_oneshot *task, int id, apv_scheduler *s, apv_api *a,
	apv_task_priority p, apv_task_type t);
int apv_task_oneshot_deinit(apv_task_oneshot *task);

#endif /* __APV_TASK_ONESHOT_H */

/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/control/apv_task_open.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_TASK_OPEN_H
#define __APV_TASK_OPEN_H __FILE__

#include "apv_task_oneshot.h"

typedef struct apv_task_open {
	apv_task_oneshot parent;

	apv_com_regs *com_regs;
 } apv_task_open;

int apv_task_open_init(apv_task_open *task, int id, apv_scheduler *s, apv_api *a,
	apv_task_priority p, apv_task_type t);
int apv_task_open_deinit(apv_task_open *task);

int apv_task_open_set_data(apv_task_open *task, apv_com_regs *com);

int apv_task_open_trigger(apv_task *task);
apv_task_done_type apv_task_open_complete(apv_task *task);

#endif /* __APV_TASK_OPEN_H */

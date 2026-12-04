/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/control/apv_task_hw_init.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_TASK_HW_INIT_H
#define __APV_TASK_HW_INIT_H __FILE__

#include <linux/device.h>

#include "apv_task_oneshot.h"

#include "hal/apv_regs_data.h"

typedef struct apv_task_hw_init {
	apv_task_oneshot parent;

	apv_drm_regs *drm_regs;
 } apv_task_hw_init;

int apv_task_hw_init_init(apv_task_hw_init *task, int id, apv_scheduler *s, apv_api *a,
	apv_task_priority p, apv_task_type t);
int apv_task_hw_init_deinit(apv_task_hw_init *task);

int apv_task_hw_init_set_data(apv_task_hw_init *task, apv_drm_regs *drm);

int apv_task_hw_init_trigger(apv_task *task);
apv_task_done_type apv_task_hw_init_complete(apv_task *task);

#endif /* __APV_TASK_HW_INIT_H */

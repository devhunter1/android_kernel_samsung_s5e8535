/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/control/apv_task_owenr.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_TASK_OWNER_H
#define __APV_TASK_OWNER_H __FILE__

#include "apv_task.h"

#include "hal/apv_object.h"
#include "hal/apv_pm.h"

typedef struct apv_task_owner {
	apv_object parent;

	bool is_instance;

	void (*add_task)(apv_task *);
	int (*remove_task)(apv_task *);
	int (*wait_task)(struct apv_task_owner *, apv_task *);
} apv_task_owner;

void apv_task_owner_probe(apv_task_owner *owner, apv_platdata *p, apv_debugfs *d, apv_pm *pm,
	bool is_inst);
void apv_task_owner_remove(apv_task_owner *owner);

#endif /* __APV_TASK_OWNER_H */

/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/control/apv_butler.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_BUTLER_H
#define __APV_BUTLER_H __FILE__

#include <linux/workqueue.h>
#include <linux/spinlock.h>

#include "apv_task.h"

#include "hal/apv_object.h"
#include "hal/apv_pm.h"

typedef struct apv_butler {
	apv_object parent;

	struct workqueue_struct *butler_wq;
	struct work_struct butler_work;

	apv_task *task;
	spinlock_t slock; /* for locking queue/dequeue a task to the butler */
} apv_butler;

void apv_butler_probe(apv_butler *butler, apv_platdata *p, apv_debugfs *d, apv_pm *pm);
void apv_butler_remove(apv_butler *butler);

int apv_butler_init(apv_butler *butler);
void apv_butler_deinit(apv_butler *butler);

int apv_butler_queue_task(apv_butler *butler, apv_task *task);
apv_task *apv_butler_dequeue_task_i(apv_butler *butler);

#endif /* __APV_BUTLER_H */

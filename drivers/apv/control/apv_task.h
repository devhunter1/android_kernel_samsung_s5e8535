/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/control/apv_task.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_TASK_H
#define __APV_TASK_H __FILE__

#include <linux/list.h>
#include <asm/atomic.h>
#include <linux/wait.h>
#include <linux/mutex.h>
#include <linux/spinlock.h>

#include "hal/apv_api.h"
#include "hal/apv_regs_api.h"
#include "base/apv_waitable.h"
#include "helper/apv_debug.h"

/**
 * apv_task_priority
 */
typedef enum apv_task_priority {
	APV_TASK_SYSTEM = 0,
	APV_TASK_REAL_TIME = 1,
	APV_TASK_BEST_EFFORT = 2,
} apv_task_priority;

/**
 * apv_task_type
 */
typedef enum apv_task_type {
	APV_TASK_TYPE_HW_INIT = 0,
	APV_TASK_TYPE_SYS_INIT = 1,
	APV_TASK_TYPE_OPEN = 2,
	APV_TASK_TYPE_DEC_SEQ = 3,
	APV_TASK_TYPE_ENC_SEQ = 4,
	APV_TASK_TYPE_DEC_FRAME = 5,
	APV_TASK_TYPE_ENC_FRAME = 6,
	APV_TASK_TYPE_CLOSE = 7,
	APV_TASK_TYPE_CFLUSH = 8,
} apv_task_type;

typedef enum apv_task_done_type {
	APV_TASK_DONE_ERR = 0,
	APV_TASK_DONE_CONTINUE = 1,
	APV_TASK_DONE_STOP = 2,
	APV_TASK_DONE_SUSPEND = 3,
} apv_task_done_type;

typedef enum apv_task_state {
	APV_TASK_STATE_FREE = 0,
	APV_TASK_STATE_QUEUED = 1,
	APV_TASK_STATE_WORKING = 2,
} apv_task_state;

typedef struct apv_task {
	apv_waitable parent;

	struct list_head list;

	int task_id; /* identical to id of ctx that it belongs to. -1 is for host */
	apv_api *api;
	apv_task_priority task_priority;
	apv_task_type task_type;

	int instance_id;
	int err_code;

	apv_task_state task_state;
	spinlock_t slock; /* for locking task-handover */

	int (*wait_task)(struct apv_task *);
	int (*wakeup_task)(struct apv_task *);

	int (*trigger_task)(struct apv_task *);
	enum apv_task_done_type (*complete_task)(struct apv_task *);
} apv_task;

int apv_task_init(apv_task *task, int id, apv_api *a, apv_task_priority p, apv_task_type t);
int apv_task_deinit(apv_task *task);

static inline void apv_task_set_state_on_queue(apv_task *task)
{
	task->task_state = APV_TASK_STATE_QUEUED;
	apv_debug(2, "task->task_state = APV_TASK_STATE_QUEUED\n");
}

static inline void apv_task_set_state_off_queue(apv_task *task)
{
	task->task_state = APV_TASK_STATE_FREE;
	apv_debug(2, "task->task_state = APV_TASK_STATE_FREE\n");
}

static inline void apv_task_set_state_start_working(apv_task *task)
{
	task->task_state = APV_TASK_STATE_WORKING;
	apv_debug(2, "task->task_state = APV_TASK_STATE_WORKING\n");
}

static inline void apv_task_set_state_stop_working(apv_task *task)
{
	task->task_state = APV_TASK_STATE_FREE;
	apv_debug(2, "task->task_state = APV_TASK_STATE_FREE\n");
}

static inline bool apv_task_is_queued(apv_task *task)
{
	apv_debug(2, "task->task_state = %d\n", task->task_state);
	return (task->task_state == APV_TASK_STATE_QUEUED);
}

static inline bool apv_task_is_working(apv_task *task)
{
	apv_debug(2, "task->task_state = %d\n", task->task_state);
	return (task->task_state == APV_TASK_STATE_WORKING);
}

static inline bool apv_task_is_free(apv_task *task)
{
	apv_debug(2, "task->task_state = %d\n", task->task_state);
	return (task->task_state == APV_TASK_STATE_FREE);
}

static inline bool apv_task_is_not_free(apv_task *task)
{
	apv_debug(2, "task->task_state = %d\n", task->task_state);
	return !(task->task_state == APV_TASK_STATE_FREE);
}

static inline bool apv_task_same_task(apv_task *task1, apv_task *task2)
{
	return ((task1->task_id == task2->task_id) && (task1->task_type == task2->task_type));
}

static inline void apv_task_set_instance_id(apv_task *task, int id)
{
	task->instance_id = id;
}

static inline int apv_task_get_instance_id(apv_task *task)
{
	return task->instance_id;
}

static inline void apv_task_set_err_code(apv_task *task, int code)
{
	apv_api *api = task->api;
	apv_object *obj = (apv_object *)api;
	apv_debugfs *debugfs = obj->debugfs;

	task->err_code = code;
	if (code > 0) {
		if (code < APV_ERROR_FRAME_CONCEALED) {
			apv_err("There is an error (%d).\n", code);
			if (debugfs->sfr_dump & APV_DUMP_ERR_INT)
				apv_dump_sfr(api->regs_base);
		} else {
			apv_info("There is a warning (%d).\n", code);
			if (debugfs->sfr_dump & APV_DUMP_WARN_INT)
				apv_dump_sfr(api->regs_base);
		}
	} else if (code < 0) {
		apv_err("There is an error that cannot be set (%d).\n", code);
	}
}

static inline int apv_task_get_err_code(apv_task *task)
{
	return task->err_code;
}

#endif /* __APV_TASK_H */

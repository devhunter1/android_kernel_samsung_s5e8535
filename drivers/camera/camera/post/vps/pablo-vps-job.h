/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung EXYNOS CAMERA PostProcessing vps driver
 *
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef _VPS_JOB_H_
#define _VPS_JOB_H_

#include <linux/types.h>

#include "pablo-vps-debug.h"
#include "pablo-hw-api-vps.h"
#include "pablo-vps-mem.h"
#include "pablo-mailbox-msg.h"

#define VPS_JOB_MAX 15

#define vps_job_lock(this)   mutex_lock(&this->lock)
#define vps_job_unlock(this) mutex_unlock(&this->lock)

enum {
	JOB_STATE_FREE,
	JOB_STATE_QUEUED,
	JOB_STATE_WAIT,
	JOB_STATE_INVALID,
	JOB_STATE_MAX = JOB_STATE_INVALID
};

static const char *const job_state_name[JOB_STATE_MAX] = { "FREE", "QUEUED", "WAIT" };

struct vps_job {
	struct list_head list;
	u32 id;
	u32 timeout; /* graph timeout from framework */
	u32 buf_index; /* v4l2 buffer index */
	struct vps_graph *graph;
	struct command cmd;
	struct message msg;
	struct delayed_work dwork;
	struct vps_jobmgr *jobmgr;
	bool is_expired;
	u32 state;
	u32 scenario;
};

struct vps_jobmgr {
	struct list_head queues[JOB_STATE_MAX];
	int queued_count[JOB_STATE_MAX];
	struct mutex lock;
	struct vps_job jobs[VPS_JOB_MAX];
	struct workqueue_struct *wq;
};

int vps_job_init(struct vps_jobmgr *jobmgr, void (*timeout_func)(struct work_struct *work));
int vps_job_count(struct vps_jobmgr *jobmgr, int queue);
int vps_job_put(struct vps_jobmgr *jobmgr, struct vps_job *job, int state);
struct vps_job *vps_job_peek_by_id(struct vps_jobmgr *jobmgr, int job_id, int state);
struct vps_job *vps_job_peek_by_gid(struct vps_jobmgr *jobmgr, int graph_id, int state);
struct vps_job *vps_job_peek(struct vps_jobmgr *jobmgr, int state);
struct vps_job *vps_job_get(struct vps_jobmgr *jobmgr, int state);
struct vps_job *vps_job_get_by_id(struct vps_jobmgr *jobmgr, int job_id, int state);
int vps_job_trans(struct vps_jobmgr *jobmgr, struct vps_job *job, int state);
void vps_job_deinit(struct vps_jobmgr *jobmgr);
#endif

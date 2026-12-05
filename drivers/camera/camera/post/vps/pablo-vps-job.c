// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series VPS driver
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *	http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "pablo-vps-job.h"
#include "pablo-vps-graph.h"

int vps_job_init(struct vps_jobmgr *jobmgr, void (*timeout_func)(struct work_struct *work))
{
	int i, ret = 0;
	struct vps_job *job;

	if (check_null(jobmgr))
		return -EINVAL;

	mutex_init(&jobmgr->lock);

	for (i = 0; i < JOB_STATE_MAX; i++) {
		INIT_LIST_HEAD(&jobmgr->queues[i]);
		jobmgr->queued_count[i] = 0;
	}

	for (i = 0; i < VPS_JOB_MAX; i++) {
		INIT_LIST_HEAD(&jobmgr->jobs[i].list);
		job = &jobmgr->jobs[i];
		job->id = i;
		job->jobmgr = jobmgr;
		INIT_DELAYED_WORK(&job->dwork, timeout_func);
		vps_job_put(jobmgr, &jobmgr->jobs[i], JOB_STATE_FREE);
	}

	jobmgr->wq = alloc_workqueue("vps_job_workqueue", WQ_HIGHPRI | WQ_UNBOUND, 0);
	if (!jobmgr->wq) {
		vps_err("failed to alloc workqueue.\n");
		return -ENOMEM;
	}

	vps_info("initialized with %d jobs.\n", VPS_JOB_MAX);

	return ret;
}
EXPORT_SYMBOL_GPL(vps_job_init);

int vps_job_count(struct vps_jobmgr *jobmgr, int queue)
{
	if (check_null(jobmgr))
		return -EINVAL;

	return jobmgr->queued_count[queue];
}
EXPORT_SYMBOL_GPL(vps_job_count);

int vps_job_put(struct vps_jobmgr *jobmgr, struct vps_job *job, int state)
{
	if (check_null(jobmgr))
		return -EINVAL;

	if (check_null(job))
		return -EINVAL;

	job->state = state;
	list_add_tail(&job->list, &jobmgr->queues[state]);
	jobmgr->queued_count[state]++;

	return 0;
}
EXPORT_SYMBOL_GPL(vps_job_put);

struct vps_job *vps_job_peek(struct vps_jobmgr *jobmgr, int state)
{
	struct vps_job *job = NULL;

	if (check_null(jobmgr))
		return NULL;

	if (!vps_job_count(jobmgr, state))
		goto exit;

	job = list_first_entry(&jobmgr->queues[state], struct vps_job, list);

exit:
	return job;
}
EXPORT_SYMBOL_GPL(vps_job_peek);

struct vps_job *vps_job_peek_by_id(struct vps_jobmgr *jobmgr, int job_id, int state)
{
	struct vps_job *tmp, *job_iter, *job = NULL;

	if (check_null(jobmgr))
		return NULL;

	if (!vps_job_count(jobmgr, state))
		goto exit;

	list_for_each_entry_safe(job_iter, tmp, &jobmgr->queues[state], list) {
		if (job_iter->id == job_id) {
			job = job_iter;
			goto exit;
		}
	}

exit:
	return job;
}
EXPORT_SYMBOL_GPL(vps_job_peek_by_id);

struct vps_job *vps_job_peek_by_gid(struct vps_jobmgr *jobmgr, int graph_id, int state)
{
	struct vps_job *tmp, *job_iter, *job = NULL;

	if (check_null(jobmgr))
		return NULL;

	if (!vps_job_count(jobmgr, state))
		goto exit;

	list_for_each_entry_safe(job_iter, tmp, &jobmgr->queues[state], list) {
		if (job_iter->graph->id == graph_id) {
			job = job_iter;
			goto exit;
		}
	}
exit:
	return job;
}
EXPORT_SYMBOL_GPL(vps_job_peek_by_gid);

struct vps_job *vps_job_get(struct vps_jobmgr *jobmgr, int state)
{
	struct vps_job *job = NULL;

	if (check_null(jobmgr))
		return NULL;

	if (!vps_job_count(jobmgr, state))
		goto exit;

	job = list_first_entry(&jobmgr->queues[state], struct vps_job, list);
	list_del(&job->list);
	jobmgr->queued_count[state]--;

	job->state = JOB_STATE_INVALID;

exit:
	return job;
}
EXPORT_SYMBOL_GPL(vps_job_get);

struct vps_job *vps_job_get_by_id(struct vps_jobmgr *jobmgr, int job_id, int state)
{
	struct vps_job *tmp, *job = NULL;

	if (check_null(jobmgr))
		return NULL;

	if (!vps_job_count(jobmgr, state))
		goto exit;

	list_for_each_entry_safe(job, tmp, &jobmgr->queues[state], list) {
		if (job->id == job_id) {
			list_del(&job->list);
			jobmgr->queued_count[state]--;
			job->state = JOB_STATE_INVALID;
			goto exit;
		}
	}

exit:
	return job;
}
EXPORT_SYMBOL_GPL(vps_job_get_by_id);

int vps_job_trans(struct vps_jobmgr *jobmgr, struct vps_job *job, int state)
{
	int ret = 0;

	if (check_null(jobmgr))
		return -EINVAL;

	if (check_null(job))
		return -EINVAL;

	if (job->state == JOB_STATE_INVALID) {
		ret = -EINVAL;
		goto exit;
	}

	if (!vps_job_count(jobmgr, job->state)) {
		ret = -EINVAL;
		vps_err("job queue(%s) is empty\n", job_state_name[job->state]);
		goto exit;
	}

	list_del(&job->list);
	jobmgr->queued_count[job->state]--;

	job->state = state;

	list_add_tail(&job->list, &jobmgr->queues[state]);
	jobmgr->queued_count[state]++;

exit:
	return ret;
}
EXPORT_SYMBOL_GPL(vps_job_trans);

void vps_job_deinit(struct vps_jobmgr *jobmgr)
{
	struct vps_job *tmp, *job = NULL;
	int i;

	if (check_null(jobmgr))
		return;

	for (i = 0; i < JOB_STATE_MAX; i++) {
		if (vps_job_count(jobmgr, i)) {
			list_for_each_entry_safe(job, tmp, &jobmgr->queues[i], list) {
				cancel_delayed_work_sync(&job->dwork);
				list_del(&job->list);
			}
		}
	}

	destroy_workqueue(jobmgr->wq);
}
EXPORT_SYMBOL_GPL(vps_job_deinit);

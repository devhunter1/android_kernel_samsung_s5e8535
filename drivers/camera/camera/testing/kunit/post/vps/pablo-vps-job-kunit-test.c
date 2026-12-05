// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-kunit-test.h"
#include "pablo-vps.h"
#include "pablo-vps-job.h"
#include "pablo-vps-graph.h"

#define JOB_ID	 7
#define GRAPH_ID 5

static struct pablo_vps_test_ctx {
	struct vps_dev vps;
} pkt_ctx;

static void vps_cancel_job_work(struct work_struct *work)
{
}

static void pablo_vps_job_init_deinit_kunit_test(struct kunit *test)
{
	int test_result;

	test_result = vps_job_init(NULL, vps_cancel_job_work);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	test_result = vps_job_count(NULL, JOB_STATE_FREE);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	vps_job_deinit(NULL);
}

static void pablo_vps_job_get_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_job *job = NULL;
	int test_result;

	job = vps_job_get(NULL, JOB_STATE_FREE);
	KUNIT_EXPECT_NULL(test, job);

	job = vps_job_get(&vps->jobmgr, JOB_STATE_QUEUED);
	KUNIT_EXPECT_NULL(test, job);

	job = vps_job_get(&vps->jobmgr, JOB_STATE_FREE);
	KUNIT_EXPECT_NOT_NULL(test, job);

	test_result = vps_job_put(&vps->jobmgr, job, JOB_STATE_QUEUED);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	job = vps_job_get_by_id(&vps->jobmgr, job->id, JOB_STATE_QUEUED);
	KUNIT_EXPECT_NOT_NULL(test, job);
}

static void pablo_vps_job_put_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_job *job = NULL;
	int test_result;

	job = vps_job_get(&vps->jobmgr, JOB_STATE_FREE);
	KUNIT_EXPECT_NOT_NULL(test, job);

	test_result = vps_job_put(NULL, job, JOB_STATE_WAIT);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	test_result = vps_job_put(&vps->jobmgr, NULL, JOB_STATE_WAIT);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	test_result = vps_job_put(&vps->jobmgr, job, JOB_STATE_WAIT);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_job_peek_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_job *job = NULL;
	struct vps_graph graph;
	int test_result;

	job = vps_job_peek(NULL, JOB_STATE_QUEUED);
	KUNIT_EXPECT_NULL(test, job);

	job = vps_job_peek(&vps->jobmgr, JOB_STATE_WAIT);
	KUNIT_EXPECT_NULL(test, job);

	job = vps_job_peek_by_id(NULL, JOB_ID, JOB_STATE_QUEUED);
	KUNIT_EXPECT_NULL(test, job);

	job = vps_job_peek_by_id(&vps->jobmgr, JOB_ID, JOB_STATE_QUEUED);
	KUNIT_EXPECT_NULL(test, job);

	job = vps_job_get(&vps->jobmgr, JOB_STATE_FREE);
	KUNIT_EXPECT_NOT_NULL(test, job);

	graph.id = GRAPH_ID;
	job->graph = &graph;

	test_result = vps_job_put(&vps->jobmgr, job, JOB_STATE_QUEUED);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	job = vps_job_peek_by_id(&vps->jobmgr, job->id, JOB_STATE_QUEUED);
	KUNIT_EXPECT_NOT_NULL(test, job);

	job = vps_job_peek_by_gid(&vps->jobmgr, GRAPH_ID, JOB_STATE_QUEUED);
	KUNIT_EXPECT_NOT_NULL(test, job);
}

static void pablo_vps_job_trans_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_job *job = NULL;
	int test_result;

	test_result = vps_job_trans(NULL, job, JOB_STATE_QUEUED);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	test_result = vps_job_trans(&vps->jobmgr, NULL, JOB_STATE_WAIT);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	job = vps_job_peek(&vps->jobmgr, JOB_STATE_FREE);
	KUNIT_EXPECT_NOT_NULL(test, job);

	job->state = JOB_STATE_INVALID;
	test_result = vps_job_trans(&vps->jobmgr, job, JOB_STATE_WAIT);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	job->state = JOB_STATE_QUEUED;
	test_result = vps_job_trans(&vps->jobmgr, job, JOB_STATE_WAIT);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	job->state = JOB_STATE_FREE;
	test_result = vps_job_trans(&vps->jobmgr, job, JOB_STATE_QUEUED);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static int pablo_vps_job_kunit_test_init(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	int test_result;

	test_result = vps_job_init(&vps->jobmgr, vps_cancel_job_work);
	KUNIT_EXPECT_EQ(test, test_result, 0);
	return 0;
}

static void pablo_vps_job_kunit_test_exit(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;

	vps_job_deinit(&vps->jobmgr);
}

static struct kunit_case pablo_vps_job_kunit_test_cases[] = {
	KUNIT_CASE(pablo_vps_job_init_deinit_kunit_test),
	KUNIT_CASE(pablo_vps_job_get_kunit_test),
	KUNIT_CASE(pablo_vps_job_put_kunit_test),
	KUNIT_CASE(pablo_vps_job_peek_kunit_test),
	KUNIT_CASE(pablo_vps_job_trans_kunit_test),
	{},
};

struct kunit_suite pablo_vps_job_kunit_test_suite = {
	.name = "pablo-vps-job-kunit-test",
	.init = pablo_vps_job_kunit_test_init,
	.exit = pablo_vps_job_kunit_test_exit,
	.test_cases = pablo_vps_job_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_vps_job_kunit_test_suite);

MODULE_LICENSE("GPL");

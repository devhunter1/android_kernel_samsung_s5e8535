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
#include <linux/kernel.h>

#include "pablo-kunit-test.h"
#include "pablo-vps-config.h"
#include "pablo-mailbox-msgid.h"
#include "pablo-vps-debug.h"

#define JOB_ID	  7
#define MSGID_NUM 2

static struct pablo_vps_test_ctx {
	struct vps_msgid_pool msgid_pool;
} pkt_ctx;

static void pablo_vps_msgid_kunit_test(struct kunit *test)
{
	struct vps_msgid_pool *msgid_pool = &pkt_ctx.msgid_pool;
	struct vps_msgid_info msgid_info[MSGID_NUM] = { 0 };
	struct vps_msgid_info *test_msgid_info;
	int msgid;
	int test_result;

	msgid = vps_msgid_issue(msgid_pool, &msgid_info[0]);
	KUNIT_EXPECT_EQ(test, msgid, 0);

	test_msgid_info = vps_msgid_get(msgid_pool, msgid);
	KUNIT_EXPECT_NOT_NULL(test, test_msgid_info);

	msgid_info[1].jid = JOB_ID;
	msgid = vps_msgid_issue(msgid_pool, &msgid_info[1]);
	KUNIT_EXPECT_EQ(test, msgid, 1);

	msgid = vps_msgid_get_mid_by_jid(msgid_pool, JOB_ID);
	KUNIT_EXPECT_EQ(test, msgid, 1);

	test_result = vps_msgid_destroy(msgid_pool, msgid);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static int pablo_vps_msgid_kunit_test_init(struct kunit *test)
{
	struct vps_msgid_pool *msgid_pool = &pkt_ctx.msgid_pool;

	vps_msgid_init(msgid_pool);

	return 0;
}

static void pablo_vps_msgid_kunit_test_exit(struct kunit *test)
{
}

static struct kunit_case pablo_vps_msgid_kunit_test_cases[] = {
	KUNIT_CASE(pablo_vps_msgid_kunit_test),
	{},
};

struct kunit_suite pablo_vps_msgid_kunit_test_suite = {
	.name = "pablo-vps-msgid-kunit-test",
	.init = pablo_vps_msgid_kunit_test_init,
	.exit = pablo_vps_msgid_kunit_test_exit,
	.test_cases = pablo_vps_msgid_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_vps_msgid_kunit_test_suite);

MODULE_LICENSE("GPL");

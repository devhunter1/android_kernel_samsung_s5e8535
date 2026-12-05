// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-kunit-test.h"
#include "pablo-sock.h"
#include "pablo-eist-mbox.h"

static struct pablo_kunit_eist_mbox_func *eist_mbox_func;

#define INSTANCE_ID 1
#define INVALID_DBG_MSG 0xFF

static struct pablo_eist_sock_hdr test_hdr;
static struct pablo_eist_dbg_msg test_dbg_msg;

static void pablo_eist_mbox_debug_msg_kunit_test(struct kunit *test)
{
	int ret;
	u32 instance_id = INSTANCE_ID;

	/* Expect -ENODEV because no eist client is connected */
	ret = pablo_eist_debug_msg(DBG_MSG_STREAM_ON, &instance_id);
	KUNIT_EXPECT_EQ(test, ret, -ENODEV);
}

static void test_reset(void)
{
	memset(&test_hdr, 0, sizeof(test_hdr));
	memset(&test_dbg_msg, 0, sizeof(test_dbg_msg));
	test_dbg_msg.instance_id = INSTANCE_ID;
}

static void assert_stream_event_msg(struct kunit *test, const struct pablo_eist_sock_hdr *hdr)
{
	KUNIT_EXPECT_EQ(test, hdr->cmd, PABLO_EIST_CMD_STREAM_EVENT);
	KUNIT_EXPECT_EQ(test, hdr->type, PABLO_EIST_SOCK_EVENT);
	KUNIT_EXPECT_EQ(test, hdr->data_type, PABLO_EIST_SOCK_DATA_TYPE_STR);
	KUNIT_EXPECT_EQ(test, hdr->opt.has, true);
	KUNIT_EXPECT_EQ(test, hdr->opt.stream_id, INSTANCE_ID);
}

static void pablo_eist_mbox_add_opt_stream_kunit_test(struct kunit *test)
{
	size_t ret;

	test_reset();
	ret = eist_mbox_func->add_opt_stream(DBG_MSG_STREAM_ON, &test_dbg_msg, &test_hdr);
	KUNIT_EXPECT_EQ(test, ret, 0);
	assert_stream_event_msg(test, &test_hdr);
}

static void pablo_eist_mbox_fill_hdr_opt_kunit_test(struct kunit *test)
{
	size_t ret;

	/* test case 0: invalid msg type */
	test_reset();
	ret = eist_mbox_func->fill_hdr_opt(INVALID_DBG_MSG, &test_dbg_msg, &test_hdr);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, test_hdr.cmd, PABLO_EIST_CMD_UNKNOWN);

	/* test case 1: DBG_MSG_STREAM_ON case */
	test_reset();
	ret = eist_mbox_func->fill_hdr_opt(DBG_MSG_STREAM_ON, &test_dbg_msg, &test_hdr);
	assert_stream_event_msg(test, &test_hdr);
	KUNIT_EXPECT_EQ(test, test_hdr.opt.stream_on, true);

	/* test case 2: DBG_MSG_STREAM_OFF case */
	test_reset();
	ret = eist_mbox_func->fill_hdr_opt(DBG_MSG_STREAM_OFF, &test_dbg_msg, &test_hdr);
	assert_stream_event_msg(test, &test_hdr);
	KUNIT_EXPECT_EQ(test, test_hdr.opt.stream_on, false);
}

static int pablo_eist_mbox_kunit_test_init(struct kunit *test)
{
	int ret;

	eist_mbox_func = pablo_kunit_get_eist_mbox_test();
	KUNIT_ASSERT_NOT_NULL(test, eist_mbox_func);

	pablo_sock_init();

	ret = pablo_eist_start();
	KUNIT_EXPECT_EQ(test, ret, 0);

	return 0;
}

static void pablo_eist_mbox_kunit_test_exit(struct kunit *test)
{
	pablo_sock_exit();
}

static struct kunit_case pablo_eist_mbox_kunit_test_cases[] = {
	KUNIT_CASE(pablo_eist_mbox_debug_msg_kunit_test),
	KUNIT_CASE(pablo_eist_mbox_add_opt_stream_kunit_test),
	KUNIT_CASE(pablo_eist_mbox_fill_hdr_opt_kunit_test),
	{},
};

struct kunit_suite pablo_eist_mbox_kunit_test_suite = {
	.name = "pablo-eist-mbox-kunit-test",
	.init = pablo_eist_mbox_kunit_test_init,
	.exit = pablo_eist_mbox_kunit_test_exit,
	.test_cases = pablo_eist_mbox_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_eist_mbox_kunit_test_suite);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Pablo EIST Mbox KUnit Test");

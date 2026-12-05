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
#include "pablo-json.h"
#include "pablo-eist.h"

#define EIST_TEST_EXPECT_VAL -ENOTCONN

static struct pablo_kunit_eist_func *eist_func;

static void pablo_eist_handle_cmd_kunit_test(struct kunit *test)
{
	int ret;
	char *recv = NULL;
	char recv_msg[] = "{\"rid\": 1,\"cmd\": \"get_stream\", \"type\": \"req\"}";
	size_t size = sizeof(recv_msg);

	ret = eist_func->handle_eist_cmd(recv, size);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	ret = eist_func->handle_eist_cmd(recv_msg, size);
	KUNIT_EXPECT_EQ(test, ret, EIST_TEST_EXPECT_VAL);
}

static void pablo_eist_parse_cmd_kunit_test(struct kunit *test)
{
	int ret;
	u32 stream_id;
	char recv_msg[] =
		"{\"rid\": 1,\"cmd\": \"get_stream\", \"type\": \"req\", \"size\": 0, \"hdr_opt\": {\"stream_id\": 0}}";
	struct pablo_eist_sock_hdr hdr;

	ret = eist_func->parse_eist_cmd(recv_msg, &hdr);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, hdr.type, PABLO_EIST_SOCK_REQUEST);
	KUNIT_EXPECT_EQ(test, hdr.cmd, PABLO_EIST_CMD_GET_STREAM);
	KUNIT_EXPECT_EQ(test, hdr.id, 1);
	KUNIT_EXPECT_NOT_NULL(test, hdr.json_opt);

	stream_id = pablo_json_get_property_llong(hdr.json_opt, "stream_id");
	KUNIT_EXPECT_EQ(test, stream_id, 0);
}

static void pablo_eist_handle_get_binary_kunit_test(struct kunit *test)
{
	int ret;
	struct pablo_eist_sock_hdr hdr;

	hdr.id = 123;
	hdr.cmd = PABLO_EIST_CMD_GET_BINARY;
	hdr.type = PABLO_EIST_SOCK_REQUEST;

	ret = eist_func->handle_get_binary(&hdr);
	KUNIT_EXPECT_EQ(test, ret, EIST_TEST_EXPECT_VAL);
}

static void pablo_eist_handle_get_stream_kunit_test(struct kunit *test)
{
	int ret;
	struct pablo_eist_sock_hdr hdr;

	hdr.id = 123;
	hdr.cmd = PABLO_EIST_CMD_GET_STREAM;
	hdr.type = PABLO_EIST_SOCK_REQUEST;

	ret = eist_func->handle_get_stream(&hdr);
	KUNIT_EXPECT_EQ(test, ret, EIST_TEST_EXPECT_VAL);
}

static void pablo_eist_send_msg_kunit_test(struct kunit *test)
{
	int ret;
	char stream_default[] = "{\"stream\":[]}";
	struct pablo_eist_sock_hdr hdr;

	/* Expect False - EIST is initialied but there is no connected client */
	KUNIT_EXPECT_FALSE(test, pablo_eist_is_working());

	ret = pablo_eist_send_msg(NULL, NULL, 0, false);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	ret = pablo_eist_send_msg(&hdr, stream_default, ARRAY_SIZE(stream_default), false);
	KUNIT_EXPECT_EQ(test, ret, EIST_TEST_EXPECT_VAL);
}

static void pablo_eist_get_cmd_str_kunit_test(struct kunit *test)
{
	u32 i;
	const char *s;
	const struct pablo_eist_cmd_map *map = eist_func->cmd_map;

	s = eist_func->get_eist_cmd_str((enum pablo_eist_cmd)0xFF);
	KUNIT_EXPECT_STREQ(test, s, "unknown");

	for (i = 0; i < PABLO_EIST_CMD_MAX; ++i) {
		s = eist_func->get_eist_cmd_str(map[i].cmd);
		KUNIT_EXPECT_STREQ(test, s, map[i].cmd_str);
	}
}

static void pablo_eist_get_cmd_kunit_test(struct kunit *test)
{
	u32 i;
	const struct pablo_eist_cmd_map *map = eist_func->cmd_map;
	enum pablo_eist_cmd cmd;

	for (i = 0; i < PABLO_EIST_CMD_MAX; ++i) {
		KUNIT_EXPECT_NOT_NULL(test, map[i].cmd_str);
		cmd = eist_func->get_eist_cmd(map[i].cmd_str);
		KUNIT_EXPECT_EQ(test, cmd, map[i].cmd);
	}
}

static void pablo_eist_async_send_kunit_test(struct kunit *test)
{
	int ret;
	char stream_default[] = "{\"stream\":[]}";
	struct pablo_eist_sock_hdr hdr;

	ret = eist_func->async_send(&hdr, stream_default, ARRAY_SIZE(stream_default));
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_eist_sync_send_kunit_test(struct kunit *test)
{
	int ret;
	char stream_default[] = "{\"stream\":[]}";
	struct pablo_eist_sock_hdr hdr;

	ret = eist_func->sync_send(&hdr, stream_default, ARRAY_SIZE(stream_default));
	KUNIT_EXPECT_EQ(test, ret, EIST_TEST_EXPECT_VAL);
}

static int pablo_eist_kunit_test_init(struct kunit *test)
{
	int ret;

	eist_func = pablo_kunit_get_eist_test();
	KUNIT_ASSERT_NOT_NULL(test, eist_func);

	pablo_sock_init();

	ret = pablo_eist_start();
	KUNIT_EXPECT_EQ(test, ret, 0);

	return 0;
}

static void pablo_eist_kunit_test_exit(struct kunit *test)
{
	pablo_eist_stop();
	pablo_sock_exit();
}

static struct kunit_case pablo_eist_kunit_test_cases[] = {
	KUNIT_CASE(pablo_eist_handle_cmd_kunit_test),
	KUNIT_CASE(pablo_eist_parse_cmd_kunit_test),
	KUNIT_CASE(pablo_eist_handle_get_binary_kunit_test),
	KUNIT_CASE(pablo_eist_handle_get_stream_kunit_test),
	KUNIT_CASE(pablo_eist_send_msg_kunit_test),
	KUNIT_CASE(pablo_eist_get_cmd_str_kunit_test),
	KUNIT_CASE(pablo_eist_get_cmd_kunit_test),
	KUNIT_CASE(pablo_eist_async_send_kunit_test),
	KUNIT_CASE(pablo_eist_sync_send_kunit_test),
	{},
};

struct kunit_suite pablo_eist_kunit_test_suite = {
	.name = "pablo-eist-kunit-test",
	.init = pablo_eist_kunit_test_init,
	.exit = pablo_eist_kunit_test_exit,
	.test_cases = pablo_eist_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_eist_kunit_test_suite);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Pablo EIST KUnit Test");

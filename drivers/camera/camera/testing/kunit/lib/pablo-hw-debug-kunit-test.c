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

#include <linux/vmalloc.h>

#include "pablo-kunit-test.h"
#include "pablo-hw-debug.h"

static struct pablo_kunit_test_ctx {
	struct pablo_hw_dbg_info *dbg_info;
} pkt_ctx;

enum pablo_hw_kunit_dbg_type {
	DBG_NONE = 0,
	DBG_S_TRIGGER,
	DBG_CR_DUMP,
	DBG_STATE_DUMP,
	DBG_RTA_DUMP,
	DBG_S2D,
	DBG_APB_DIRECT,
	DBG_EN_DTP,
	DBG_TYPE_NUM,
};

static struct dbg_parser_info kunit_dbg_parsers[DBG_TYPE_NUM] = {
	[DBG_S_TRIGGER] = DBG_S_TRIGGER_PARSER,
	[DBG_CR_DUMP] = DBG_CR_DUMP_PARSER,
	[DBG_STATE_DUMP] = DBG_STATE_DUMP_PARSER,
	[DBG_RTA_DUMP] = DBG_RTA_DUMP_PARSER,
	[DBG_S2D] = DBG_S2D_PARSER,
	[DBG_APB_DIRECT] = DBG_APB_DIRECT_PARSER,
	[DBG_EN_DTP] = DBG_EN_DTP_PARSER,
};

static void hw_dbg_info_init_kunit_test(struct kunit *test)
{
	struct pablo_hw_dbg_info *dbg_info = pkt_ctx.dbg_info;

	if (dbg_info)
		hw_dbg_info_free(&dbg_info);

	hw_dbg_info_init(&dbg_info, DBG_TYPE_NUM);

	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, dbg_info->en);
	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, dbg_info);

	hw_dbg_info_free(&dbg_info);
}

static void hw_dbg_info_free_kunit_test(struct kunit *test)
{
	struct pablo_hw_dbg_info *dbg_info = pkt_ctx.dbg_info;

	if (!dbg_info)
		hw_dbg_info_init(&dbg_info, DBG_TYPE_NUM);

	hw_dbg_info_free(&dbg_info);

	KUNIT_EXPECT_NULL(test, dbg_info);
}
static void hw_dbg_set_kunit_test(struct kunit *test)
{
	char *input_text;
	int ret;
	struct pablo_hw_dbg_info *dbg_info = pkt_ctx.dbg_info;

	if (!dbg_info)
		hw_dbg_info_init(&dbg_info, DBG_TYPE_NUM);

	/* TC #1 : Failure (Too Short Argument) */
	input_text = "2";
	ret = hw_dbg_set(input_text, dbg_info, kunit_dbg_parsers, DBG_TYPE_NUM, "TEST");
	KUNIT_EXPECT_EQ(test, dbg_info->en[2], 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* TC #2 : Failure (Invalid DBG Type (Parameter = 0)) */
	input_text = "0 1";
	ret = hw_dbg_set(input_text, dbg_info, kunit_dbg_parsers, DBG_TYPE_NUM, "TEST");
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* TC #3 : Failure (Invalid DBG Type (Parameter > DBG_TYPE_NUM)) */
	input_text = "9 1";
	ret = hw_dbg_set(input_text, dbg_info, kunit_dbg_parsers, DBG_TYPE_NUM, "TEST");
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* TC #4 : Failure (Invalid 'en' Value) */
	input_text = "2 a";
	ret = hw_dbg_set(input_text, dbg_info, kunit_dbg_parsers, DBG_TYPE_NUM, "TEST");
	KUNIT_EXPECT_EQ(test, dbg_info->en[2], 0);
	KUNIT_EXPECT_NE(test, ret, 0);

	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	/* TC #5 : Success (Non S_TRIGGER)*/
	input_text = "2 1";
	ret = hw_dbg_set(input_text, dbg_info, kunit_dbg_parsers, DBG_TYPE_NUM, "TEST");
	KUNIT_EXPECT_EQ(test, dbg_info->en[2], 1);
	KUNIT_EXPECT_EQ(test, ret, 0);

	input_text = "2 0";
	ret = hw_dbg_set(input_text, dbg_info, kunit_dbg_parsers, DBG_TYPE_NUM, "TEST");
	KUNIT_EXPECT_EQ(test, dbg_info->en[2], 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	hw_dbg_info_free(&dbg_info);
}

static void hw_dbg_is_enabled_kunit_test(struct kunit *test)
{
	struct pablo_hw_dbg_info *dbg_info = pkt_ctx.dbg_info;
	int ret;

	if (!dbg_info)
		hw_dbg_info_init(&dbg_info, DBG_TYPE_NUM);

	/* TC #1 : Error Case. Abnormal DBG Type */
	ret = hw_dbg_is_enabled(dbg_info, DBG_TYPE_NUM, 15);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	/* TC #2 : Normal Case */
	dbg_info->en[DBG_S_TRIGGER] = 1;
	KUNIT_EXPECT_EQ(test, hw_dbg_is_enabled(dbg_info, DBG_TYPE_NUM, DBG_S_TRIGGER), 1);

	dbg_info->en[DBG_S_TRIGGER] = 0;
	KUNIT_EXPECT_EQ(test, hw_dbg_is_enabled(dbg_info, DBG_TYPE_NUM, DBG_S_TRIGGER), 0);

	hw_dbg_info_free(&dbg_info);
}

static void _parse_dbg_s_trigger_kunit_test(struct kunit *test)
{
	struct pablo_hw_dbg_info *dbg_info = pkt_ctx.dbg_info;

	char *input_text;
	char **input_text_list;

	int argc, ret = 0;

	if (!dbg_info)
		hw_dbg_info_init(&dbg_info, DBG_TYPE_NUM);

	/* TC #1 : Not Enough Argument */
	input_text = "0 0 0x1";
	input_text_list = argv_split(GFP_KERNEL, input_text, &argc);

	ret = _parse_dbg_s_trigger(input_text_list, argc, dbg_info, "TEST");

	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	argv_free(input_text_list);

	/* TC #2 : Invalid Instance */
	input_text = "a 0 0x1 0";
	input_text_list = argv_split(GFP_KERNEL, input_text, &argc);

	ret = _parse_dbg_s_trigger(input_text_list, argc, dbg_info, "TEST");

	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	argv_free(input_text_list);

	/* TC #3 : Invalid fcount */
	input_text = "0 a 0x1 0";
	input_text_list = argv_split(GFP_KERNEL, input_text, &argc);

	ret = _parse_dbg_s_trigger(input_text_list, argc, dbg_info, "TEST");

	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	argv_free(input_text_list);

	/* TC #4 : Invalid int_msk0 */
	input_text = "0 0 a 0";
	input_text_list = argv_split(GFP_KERNEL, input_text, &argc);

	ret = _parse_dbg_s_trigger(input_text_list, argc, dbg_info, "TEST");

	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	argv_free(input_text_list);

	/* TC #5 : Invalid int_msk1 */
	input_text = "0 0 0x1 a";
	input_text_list = argv_split(GFP_KERNEL, input_text, &argc);

	ret = _parse_dbg_s_trigger(input_text_list, argc, dbg_info, "TEST");

	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	argv_free(input_text_list);

	/* TC #6 : Success */
	input_text = "0 0 0x1 0";
	input_text_list = argv_split(GFP_KERNEL, input_text, &argc);

	ret = _parse_dbg_s_trigger(input_text_list, argc, dbg_info, "TEST");
	KUNIT_EXPECT_EQ(test, dbg_info->instance, 0);
	KUNIT_EXPECT_EQ(test, dbg_info->fcount, 0);
	KUNIT_EXPECT_EQ(test, dbg_info->int_msk[0], 0x1);
	KUNIT_EXPECT_EQ(test, dbg_info->int_msk[1], 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	argv_free(input_text_list);

	hw_dbg_info_free(&dbg_info);
}

static int pablo_hw_debug_kunit_test_init(struct kunit *test)
{
	return 0;
}

static void pablo_hw_debug_kunit_test_exit(struct kunit *test)
{
	if (pkt_ctx.dbg_info)
		kunit_kfree(test, (void *)pkt_ctx.dbg_info);
}

static struct kunit_case pablo_hw_debug_kunit_test_cases[] = {
	KUNIT_CASE(hw_dbg_info_init_kunit_test),  KUNIT_CASE(hw_dbg_info_free_kunit_test),
	KUNIT_CASE(hw_dbg_set_kunit_test),	  KUNIT_CASE(_parse_dbg_s_trigger_kunit_test),
	KUNIT_CASE(hw_dbg_is_enabled_kunit_test), {},
};

struct kunit_suite pablo_hw_debug_kunit_test_suite = {
	.name = "pablo-hw-debug-kunit-test",
	.init = pablo_hw_debug_kunit_test_init,
	.exit = pablo_hw_debug_kunit_test_exit,
	.test_cases = pablo_hw_debug_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_debug_kunit_test_suite);

MODULE_LICENSE("GPL");

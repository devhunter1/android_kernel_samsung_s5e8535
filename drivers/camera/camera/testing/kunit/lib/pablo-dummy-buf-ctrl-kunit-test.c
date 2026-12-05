// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-kunit-test.h"
#include "pablo-dummy-buf-ctrl.h"
#include "is-core.h"

struct pablo_dummy_buf *db_kunit;

static void pablo_dummy_buf_alloc_kunit_test(struct kunit *test)
{
	int ret;

	CALL_DUMMY_BUF_OPS(db_kunit, update_size, 100, 100);

	/* TC#1. First alloc */
	ret = CALL_DUMMY_BUF_OPS(db_kunit, alloc);
	KUNIT_EXPECT_TRUE(test, ret == 0);
	KUNIT_EXPECT_TRUE(test, db_kunit->sd.num_planes == 1);
	KUNIT_EXPECT_TRUE(test, db_kunit->sd.num_batch == 1);
	KUNIT_EXPECT_TRUE(test, db_kunit->sd.num_buffers == 1);
	KUNIT_EXPECT_TRUE(test, test_bit(PABLO_SUBDEV_ALLOC, &db_kunit->sd.state));

	/* TC#2. Second alloc (already allocated) */
	ret = CALL_DUMMY_BUF_OPS(db_kunit, alloc);
	KUNIT_EXPECT_TRUE(test, ret == 0);

	/* Cleanup */
	CALL_DUMMY_BUF_OPS(db_kunit, free);
	KUNIT_EXPECT_TRUE(test, !test_bit(PABLO_SUBDEV_ALLOC, &db_kunit->sd.state));
}

static void pablo_dummy_buf_free_kunit_test(struct kunit *test)
{
	int ret;

	CALL_DUMMY_BUF_OPS(db_kunit, update_size, 100, 100);

	/* TC#1. Free without alloc */
	ret = CALL_DUMMY_BUF_OPS(db_kunit, free);
	KUNIT_EXPECT_TRUE(test, ret == 0);

	/* TC#2. Alloc then free */
	ret = CALL_DUMMY_BUF_OPS(db_kunit, alloc);
	KUNIT_EXPECT_TRUE(test, ret == 0);
	ret = CALL_DUMMY_BUF_OPS(db_kunit, free);
	KUNIT_EXPECT_TRUE(test, ret == 0);
}

static void pablo_dummy_buf_update_size_kunit_test(struct kunit *test)
{
	/* Initial values */
	db_kunit->sd.width = 100;
	db_kunit->sd.height = 100;

	/* TC#1. Update with larger width */
	CALL_DUMMY_BUF_OPS(db_kunit, update_size, 200, 50);
	KUNIT_EXPECT_TRUE(test, db_kunit->sd.width == 200);
	KUNIT_EXPECT_TRUE(test, db_kunit->sd.height == 100);

	/* TC#2. Update with larger height */
	CALL_DUMMY_BUF_OPS(db_kunit, update_size, 150, 300);
	KUNIT_EXPECT_TRUE(test, db_kunit->sd.width == 200);
	KUNIT_EXPECT_TRUE(test, db_kunit->sd.height == 300);
}

static struct kunit_case pablo_dummy_buf_ctrl_kunit_test_cases[] = {
	KUNIT_CASE(pablo_dummy_buf_alloc_kunit_test),
	KUNIT_CASE(pablo_dummy_buf_free_kunit_test),
	KUNIT_CASE(pablo_dummy_buf_update_size_kunit_test),
	{},
};

static int pablo_dummy_buf_ctrl_kunit_test_init(struct kunit *test)
{
	int ret;
	struct is_core *core = is_get_is_core();
	struct is_mem *mem = &core->resourcemgr.mem;

	db_kunit = kunit_kzalloc(test, sizeof(struct pablo_dummy_buf), GFP_KERNEL);

	/* TC. Init */
	ret = pablo_dummy_buf_init(db_kunit, mem, "DB_KUNIT");
	KUNIT_EXPECT_TRUE(test, ret == 0);

	/* Verify initialized values */
	KUNIT_EXPECT_TRUE(test, db_kunit->ops != NULL);
	KUNIT_EXPECT_TRUE(test, !strcmp(db_kunit->sd.name, "DB_KUNIT"));
	KUNIT_EXPECT_TRUE(test, !test_bit(PABLO_SUBDEV_ALLOC, &db_kunit->sd.state));

	return 0;
}

static void pablo_dummy_buf_ctrl_kunit_test_exit(struct kunit *test)
{
	/* TC. Deinit */
	pablo_dummy_buf_deinit(db_kunit);
	/* No return value to check, just verify no crash */

	kunit_kfree(test, db_kunit);
}

struct kunit_suite pablo_dummy_buf_ctrl_kunit_test_suite = {
	.name = "pablo-dummy-buf-ctrl-kunit-test",
	.init = pablo_dummy_buf_ctrl_kunit_test_init,
	.exit = pablo_dummy_buf_ctrl_kunit_test_exit,
	.test_cases = pablo_dummy_buf_ctrl_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_dummy_buf_ctrl_kunit_test_suite);

MODULE_LICENSE("GPL");

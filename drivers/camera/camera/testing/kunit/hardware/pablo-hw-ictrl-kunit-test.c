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

#include <linux/platform_device.h>
#include "pablo-kunit-test.h"
#include "pablo-kunit-test-env.h"
#include "pablo-hw-ictrl.h"
#include "pablo-hw-api-ictrl.h"
#include "pablo-hw-chain-info.h"

static struct pablo_hw_ictrl_test_ctx {
	struct pablo_hw_kunit_test_ctx test_env;
	struct pablo_ictrl_hw *ictrl_hw;
	struct pablo_ictrl_hw *ictrl_hw_orig;
	struct is_hardware hw;
	struct is_hw_ip hw_ip;
} test_ctx;

/* Define testcases */
static void pablo_hw_ictrl_probe_kunit_test(struct kunit *test)
{
	int ret;

	platform_driver_unregister(pablo_ictrl_hw_get_driver());

	ret = platform_driver_register(pablo_ictrl_hw_get_driver());
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = ictrl_init_debug_info();
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_ictrl_open_close_kunit_test(struct kunit *test)
{
	int ret;

	if (IS_DEVICE(test_ctx.test_env)) {
		ret = pablo_ictrl_hw_close();
		KUNIT_EXPECT_EQ(test, ret, 0);

		ret = pablo_ictrl_hw_open(&test_ctx.hw);
		KUNIT_EXPECT_EQ(test, ret, 0);

	} else {
		ret = pablo_ictrl_hw_open(&test_ctx.hw);
		KUNIT_EXPECT_EQ(test, ret, 0);

		ret = pablo_ictrl_hw_close();
		KUNIT_EXPECT_EQ(test, ret, 0);
	}
}

static void pablo_hw_ictrl_csub_init_deinit_kunit_test(struct kunit *test)
{
	int ret;
	struct pablo_ictrl_csub *test_ictrl;

	test_ictrl = kunit_kzalloc(test, sizeof(struct pablo_ictrl_csub), GFP_KERNEL);
	test_ictrl->name = "ICTRL_CSUB1";
	test_ictrl->base = kunit_kzalloc(test, 0x800, GFP_KERNEL);
	test_ictrl->csub_num = ICTRL_CSUB_IP_MTNR0;
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_ictrl);

	ret = pablo_ictrl_hw_open(&test_ctx.hw);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = pablo_ictrl_csub_init(test_ictrl);
	KUNIT_EXPECT_EQ(test, ret, 0);

	pablo_ictrl_csub_deinit(test_ictrl);

	kunit_kfree(test, test_ictrl->base);
	kunit_kfree(test, test_ictrl);
}

static void pablo_hw_ictrl_check_and_int_frame_start(struct kunit *test)
{
	struct pablo_kunit_ictrl_func *fp = pablo_kunit_get_ictrl_test();

	u32 id = 0; /* even → IS_INT0(id) true   */
	u32 status = BIT_MASK(INT_FRAME_START); /* only FRAME_START bit set */
	u32 grp_enable = 0;
	u32 csub_num = ICTRL_CSUB_IP_MTNR0;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	int ret;

	ret = pablo_ictrl_hw_open(&test_ctx.hw);
	KUNIT_EXPECT_EQ(test, ret, 0);
	hw_ip->hardware = &test_ctx.hw;
	hw_ip->num_buffers = 1;
	atomic_set(&hw_ip->count.fs, 0);

	set_bit(HW_OPEN, &hw_ip->state);
	set_bit(HW_RUN, &hw_ip->state);

	test_ctx.ictrl_hw->ictrl_num = 1;
	test_ctx.ictrl_hw->ictrls[0].hw_ip = hw_ip;
	test_ctx.ictrl_hw->ictrls[0].csub_num = csub_num;

	grp_enable = BIT_MASK(csub_num);

	fp->check_and_int(id, grp_enable, status);

	KUNIT_EXPECT_EQ(test, atomic_read(&hw_ip->count.fs), 1);
}

static void pablo_hw_ictrl_check_and_int_frame_end(struct kunit *test)
{
	struct pablo_kunit_ictrl_func *fp = pablo_kunit_get_ictrl_test();

	u32 id = 0;
	u32 status = BIT_MASK(INT_FRAME_END);
	u32 grp_enable = 0;
	u32 csub_num = ICTRL_CSUB_IP_MTNR0;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	int ret;

	ret = pablo_ictrl_hw_open(&test_ctx.hw);
	KUNIT_EXPECT_EQ(test, ret, 0);
	hw_ip->hardware = &test_ctx.hw;
	atomic_set(&hw_ip->count.fs, 0);

	set_bit(HW_OPEN, &hw_ip->state);
	set_bit(HW_RUN, &hw_ip->state);
	init_waitqueue_head(&hw_ip->status.wait_queue);

	test_ctx.ictrl_hw->ictrl_num = 1;
	test_ctx.ictrl_hw->ictrls[0].hw_ip = hw_ip;
	test_ctx.ictrl_hw->ictrls[0].csub_num = csub_num;
	grp_enable = BIT_MASK(csub_num);

	fp->check_and_int(id, grp_enable, status);

	KUNIT_EXPECT_EQ(test, atomic_read(&hw_ip->count.fe), 1);
}

static struct kunit_case skip_setup_test_cases[] = {
	KUNIT_CASE(pablo_hw_ictrl_probe_kunit_test),
};

static struct kunit_case pablo_hw_ictrl_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_ictrl_probe_kunit_test),
	KUNIT_CASE(pablo_hw_ictrl_open_close_kunit_test),
	KUNIT_CASE(pablo_hw_ictrl_csub_init_deinit_kunit_test),
	KUNIT_CASE(pablo_hw_ictrl_check_and_int_frame_start),
	KUNIT_CASE(pablo_hw_ictrl_check_and_int_frame_end),
	{},
};

static int pablo_hw_ictrl_skip_setup(struct kunit *test)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(skip_setup_test_cases); i++)
		if (!strcmp(test->name, skip_setup_test_cases[i].name))
			return 1;

	return 0;
}

static void pablo_hw_ictrl_mock_setup(struct kunit *test)
{
	struct pablo_kunit_ictrl_func *fp = pablo_kunit_get_ictrl_test();

	test_ctx.ictrl_hw = kunit_kzalloc(
		test, sizeof(struct pablo_ictrl_hw) + sizeof(struct pablo_ictrl_csub), GFP_KERNEL);
	KUNIT_EXPECT_NOT_NULL(test, test_ctx.ictrl_hw);

	test_ctx.ictrl_hw->name = "ICTRL_TOP";
	fp->pablo_ictrl_hw_set(test_ctx.ictrl_hw);
	test_ctx.ictrl_hw->base = test_ctx.test_env.test_addr;
	test_ctx.ictrl_hw->sysreg_base = kunit_kzalloc(test, 0x4, GFP_KERNEL);
}

static int pablo_hw_ictrl_kunit_test_init(struct kunit *test)
{
	struct pablo_kunit_ictrl_func *fp = pablo_kunit_get_ictrl_test();

	if (pablo_hw_ictrl_skip_setup(test))
		return 0;

	test->priv = &test_ctx.test_env;
	pablo_kunit_env_init(test);

	test_ctx.ictrl_hw_orig = fp->pablo_ictrl_hw_get();

	if (!IS_DEVICE(test_ctx.test_env)) {
		pablo_hw_ictrl_mock_setup(test);
	} else {
		test_ctx.ictrl_hw = test_ctx.ictrl_hw_orig;
		KUNIT_EXPECT_NOT_NULL(test, test_ctx.ictrl_hw);
	}

	return 0;
}

static void pablo_hw_ictrl_kunit_test_exit(struct kunit *test)
{
	struct pablo_kunit_ictrl_func *fp = pablo_kunit_get_ictrl_test();

	if (pablo_hw_ictrl_skip_setup(test))
		return;

	if (!IS_DEVICE(test_ctx.test_env)) {
		kunit_kfree(test, test_ctx.ictrl_hw->sysreg_base);
		kunit_kfree(test, test_ctx.ictrl_hw);
	}

	pablo_kunit_env_exit(test);
	fp->pablo_ictrl_hw_set(test_ctx.ictrl_hw_orig);
}

static struct kunit_suite pablo_hw_ictrl_kunit_test_suite = {
	.name = "pablo-hw-ictrl-kunit-test",
	.init = pablo_hw_ictrl_kunit_test_init,
	.exit = pablo_hw_ictrl_kunit_test_exit,
	.test_cases = pablo_hw_ictrl_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_ictrl_kunit_test_suite);

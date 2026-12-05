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

#include "pablo-kunit-test-env.h"

#define HW_R_IP_VERSION 0x0d00
#define HW_R_IP_RESET	0x0010

/*
 * Telos doesn't have YUVP BLK & Common CTRL
 * Telos real hw code to be added later
 */
#if !IS_ENABLED(CONFIG_PABLO_V14_30_0)
static struct pablo_hw_kunit_test_ctx test_ctx;

static void pablo_hw_version_kunit_test(struct kunit *test)
{
	u32 ret, version;
	u32 major;

	ret = pmio_read(test_ctx.hw_ip.pmio, HW_R_IP_VERSION, &version);
	KUNIT_EXPECT_EQ(test, ret, 0);

	major = version >> 24 & 0xFFFF;

	if (test_ctx.on_device)
		KUNIT_EXPECT_NE(test, major, 0x0);
	else
		KUNIT_EXPECT_EQ(test, major, 0x0);
}

static void pablo_hw_reset_kunit_test(struct kunit *test)
{
	u32 retry = 1000000; /* 1s */
	u32 val, ret;

	pmio_write(test_ctx.hw_ip.pmio, HW_R_IP_RESET, 1);

	do {
		ret = pmio_read(test_ctx.hw_ip.pmio, HW_R_IP_RESET, &val);
		KUNIT_EXPECT_EQ(test, ret, 0);

		if (val)
			udelay(1);
		else
			break;
	} while (--retry);

	KUNIT_EXPECT_EQ(test, val, TVAL(test_ctx, /* real */ 0, /* mock */ 1));
}

static struct kunit_case pablo_real_hw_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_version_kunit_test),
	KUNIT_CASE(pablo_hw_reset_kunit_test),
	{},
};

static int pablo_real_hw_kunit_test_init(struct kunit *test)
{
	/* Use arbitrary hardware for real hw testing */
	test_ctx.hw_ip.id = DEV_HW_YPP;
	test_ctx.hw_probe = is_hw_yuvp_probe;
	test_ctx.hw_remove = is_hw_yuvp_remove;
	test->priv = &test_ctx;
	pablo_kunit_env_init(test);

	return 0;
}

static void pablo_real_hw_kunit_test_exit(struct kunit *test)
{
	pablo_kunit_env_exit(test);
}

static struct kunit_suite pablo_real_hw_kunit_test_suite = {
	.name = "pablo-real-hw-kunit-test",
	.test_cases = pablo_real_hw_kunit_test_cases,
	.init = pablo_real_hw_kunit_test_init,
	.exit = pablo_real_hw_kunit_test_exit,
};

define_pablo_kunit_test_suites(&pablo_real_hw_kunit_test_suite);
#endif
MODULE_LICENSE("GPL");

/******************************************************************************
 *                                                                            *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd. All rights reserved       *
 *                                                                            *
 * Bluetooth Driver Unittest for KUNIT                                        *
 *                                                                            *
 ******************************************************************************/
#include <kunit/test.h>


/******************************************************************************
 * Fake tricks
 ******************************************************************************/

/******************************************************************************
 * Test target code
 ******************************************************************************/

/******************************************************************************
 * Common test code
 ******************************************************************************/
static int bt_sample_suite_init(struct kunit_suite *suite)
{
	return 0;
}

static void bt_sample_suite_exit(struct kunit_suite *suite)
{
	return;
}

static int bt_sample_init(struct kunit *test)
{
	kunit_info(test, "bt sample init\n");
	return 0;
}

static void bt_sample_exit(struct kunit *test)
{
	kunit_info(test, "bt sample exit\n");
}

/******************************************************************************
 * Test cases
 ******************************************************************************/
static void bt_exynos_sample_test(struct kunit *test)
{
	kunit_info(test, "bt sample test case\n");
	KUNIT_SUCCEED(test);
}

static struct kunit_case bt_sample_test_cases[] = {
	KUNIT_CASE(bt_exynos_sample_test),
	{}
};

static struct kunit_suite bt_sample_test_suite = {
	.name = "bt_exynos",
	.suite_init = bt_sample_suite_init,
	.suite_exit = bt_sample_suite_exit,
	.init = bt_sample_init,
	.exit = bt_sample_exit,
	.test_cases = bt_sample_test_cases,
	.attr.speed = KUNIT_SPEED_NORMAL,
};

kunit_test_suite(bt_sample_test_suite);
MODULE_LICENSE("GPL");

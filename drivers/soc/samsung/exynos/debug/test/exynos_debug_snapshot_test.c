// SPDX-License-Identifier: GPL-2.0

#include <linux/platform_device.h>
#include <kunit/test.h>
#include <kunit/visibility.h>
#include "exynos_debug_snapshot_test.h"

// static struct platform_device debug_snapshot_test_pdev;
MODULE_IMPORT_NS(EXPORTED_FOR_KUNIT_TESTING);

static int debug_snapshot_test_suite_init(struct kunit_suite *suite)
{
	// dev_set_name(&debug_snapshot_test_pdev.dev, "debug_snapshot_test_dev");
	return 0;
}

static void debug_snapshot_test_suite_exit(struct kunit_suite *suite)
{
	return;
}

static int debug_snapshot_test_init(struct kunit *test)
{
	return 0;
}

static void debug_snapshot_test_exit(struct kunit *test)
{
	return;
}

static void dbg_snapshot_wday_to_string_test(struct kunit *test)
{
	KUNIT_ASSERT_STREQ(test, dbg_snapshot_wday_to_string(0), "Sun");
}

static struct kunit_case debug_snapshot_test_cases[] = {
	KUNIT_CASE(dbg_snapshot_wday_to_string_test),
	{}
};

static struct kunit_suite debug_snapshot_test_suite = {
	.name = "debug_snapshot_exynos",
	.init = debug_snapshot_test_init,
	.exit = debug_snapshot_test_exit,
	.suite_init = debug_snapshot_test_suite_init,
	.suite_exit = debug_snapshot_test_suite_exit,
	.test_cases = debug_snapshot_test_cases,
};

kunit_test_suites(&debug_snapshot_test_suite);

MODULE_LICENSE("GPL");

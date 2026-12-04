// SPDX-License-Identifier: GPL-2.0

#include <linux/platform_device.h>
#include <kunit/test.h>
#include <kunit/visibility.h>
#include <test/exynos_memlogger_test.h>

MODULE_IMPORT_NS(EXPORTED_FOR_KUNIT_TESTING);

static struct platform_device memlogger_test_pdev;

static int memlogger_test_suite_init(struct kunit_suite *suite)
{
	dev_set_name(&memlogger_test_pdev.dev, "memlogger_test_dev");
	return 0;
}

static void memlogger_test_suite_exit(struct kunit_suite *suite)
{
	return;
}

static int memlogger_test_init(struct kunit *test)
{
	return 0;
}

static void memlogger_test_exit(struct kunit *test)
{
	return;
}

static void memlog_memcpy_align_4_test(struct kunit *test)
{
	u8 src[4] = {0x7,0x6,0x5,0x4};
	u32 dest = 0;
	memlog_memcpy_align_4(&dest, src, sizeof(u8) * 4);

	KUNIT_ASSERT_EQ(test, dest, 0x4050607);
}

static struct kunit_case memlogger_test_cases[] = {
	KUNIT_CASE(memlog_memcpy_align_4_test),
	{}
};

static struct kunit_suite memlogger_test_suite = {
	.name = "memlogger_exynos",
	.init = memlogger_test_init,
	.exit = memlogger_test_exit,
	.suite_init = memlogger_test_suite_init,
	.suite_exit = memlogger_test_suite_exit,
	.test_cases = memlogger_test_cases,
};

kunit_test_suites(&memlogger_test_suite);

MODULE_LICENSE("GPL");


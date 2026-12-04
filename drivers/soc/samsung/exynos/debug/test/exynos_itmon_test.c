// SPDX-License-Identifier: GPL-2.0

#include <linux/platform_device.h>
#include <linux/kernel.h>
#include <linux/of.h>
#include <linux/list.h>
#include <linux/of_device.h>

#include <kunit/test.h>
#include <kunit/static_stub.h>
#include <kunit/visibility.h>

#include <test/exynos_itmon_test.h>
#include <soc/samsung/exynos/exynos-itmon.h>

MODULE_IMPORT_NS(EXPORTED_FOR_KUNIT_TESTING);

static struct itmon_dev *itmon_test;
static struct platform_device *itmon_test_pdev;
struct itmon_notifier itmon_test_info;

static struct itmon_dev g_itmon_dev;
static struct itmon_platdata g_itmon_platdata;
static char g_itmon_history[PAGE_SIZE];

static int itmon_test_suite_init(struct kunit_suite *suite)
{
	int ret;
	itmon_test_pdev = platform_device_alloc("itmon_test_dev", -1);
	if (!itmon_test_pdev)
		printk("Failed to allocate itmon_test_dev platform device\n");
	ret = platform_device_add(itmon_test_pdev);
	if (ret)
		printk("Failed to add itmon_test_dev platform device\n");

	return 0;
}

static void itmon_test_suite_exit(struct kunit_suite *suite)
{
	return;
}

static void update_p_itmon_history(struct itmon_history *p_itmon)
{
	p_itmon->idx = 1;
	p_itmon->nr_entry = 3;
	snprintf(p_itmon->data[0], sizeof(p_itmon->data[0]), "fourth");
	snprintf(p_itmon->data[1], sizeof(p_itmon->data[0]), "second");
	snprintf(p_itmon->data[2], sizeof(p_itmon->data[0]), "third");
}


static int itmon_test_init(struct kunit *test)
{
	struct itmon_platdata *pdata;

	memset(&g_itmon_dev, 0, sizeof(g_itmon_dev));
	memset(&g_itmon_platdata, 0, sizeof(g_itmon_platdata));
	memset(&g_itmon_history, 0, sizeof(g_itmon_history));

	itmon_test = &g_itmon_dev;

	itmon_test->dev = &itmon_test_pdev->dev;
	pdata = &g_itmon_platdata;
	itmon_test->pdata = pdata;

	p_itmon_history = (struct itmon_history *)&g_itmon_history;
	update_p_itmon_history(p_itmon_history);
	printk("Sucess to itmon_test init\n");
	return 0;
}

static void itmon_test_exit(struct kunit *test)
{
	return;
}

static void itmon_if_probe_test(struct kunit *test)
{
	int result = 1;

	result = itmon_if_probe(itmon_test_pdev);
	KUNIT_EXPECT_EQ(test, result, 0);
}

static void itmon_print_history_test(struct kunit *test)
{
	itmon_print_history();
	KUNIT_EXPECT_EQ(test, 1, 1);
}

static void itmon_enable_test(bool en)
{
	printk("itmon_enable_test\n");
}

static int itmon_enable_by_name_test(const char *name, bool en)
{
	printk("itmon_enable_by_name_test\n");
	return 1;
}

static void itmon_pd_test(const char *pd_name, bool en)
{
	printk("itmon_pd_test\n");
	return;
}

static void itmon_register_itmon_if_ops_test(struct kunit *test)
{
	struct itmon_interface_ops ops;
	int result;

	itmon_en(true);
	result = itmon_en_by_name("itmon_test", true);
	itmon_pd_sync("pd_test", true);
	KUNIT_EXPECT_EQ(test, result, -ENODEV);

	ops.enable = itmon_enable_test;
	ops.enable_by_name = itmon_enable_by_name_test;
	ops.pd_sync = itmon_pd_test;
	register_itmon_if_ops(&ops);

	itmon_en(true);
	result = itmon_en_by_name("itmon_test", true);
	itmon_pd_sync("pd_test", true);
	KUNIT_EXPECT_EQ(test, result, 1);
}

static int itmon_test_notifier(struct notifier_block *nb, unsigned long l, void *nb_data)
{
	struct itmon_notifier *itmon_info = nb_data;
	printk("itmon_test_notifier test errcode : %d\n", itmon_info->errcode);
	return itmon_info->errcode;
}

static struct notifier_block itmon_notifier_test_nb = {
	.notifier_call = itmon_test_notifier,
	.priority = INT_MAX,
};

static void itmon_notifier_test(struct kunit *test)
{
	int result = 1;

	itmon_test_info.errcode = 0x10;
	itmon_notifier_chain_register(&itmon_notifier_test_nb);
	result = itmon_notifier_call_chain(&itmon_test_info);
	KUNIT_EXPECT_EQ(test, result, 0x10);

	itmon_notifier_chain_unregister(&itmon_notifier_test_nb);
	result = itmon_notifier_call_chain(&itmon_test_info);
	KUNIT_EXPECT_EQ(test, result, 0);
}

static struct kunit_case itmon_test_cases[] = {
	KUNIT_CASE(itmon_if_probe_test),
	KUNIT_CASE(itmon_print_history_test),
	KUNIT_CASE(itmon_register_itmon_if_ops_test),
	KUNIT_CASE(itmon_notifier_test),
	{}
};

static struct kunit_suite itmon_test_suite = {
	.name = "itmon_exynos",
	.init = itmon_test_init,
	.exit = itmon_test_exit,
	.suite_init = itmon_test_suite_init,
	.suite_exit = itmon_test_suite_exit,
	.test_cases = itmon_test_cases,
};

kunit_test_suites(&itmon_test_suite);

MODULE_LICENSE("GPL");

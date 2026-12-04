#include <kunit/test.h>
#include <kunit/visibility.h>

#include "../hts.h"
#include "../hts_backup.c"
#include "../hts_etc.c"
#include "../hts_pmu.c"
#include "../hts_var.c"
#include "../hts_devfs.c"
#include "../hts_sysfs.c"
#include "../hts_logic.c"
#include "../hts_vh.c"
#include "../hts_ops.c"
#include "../hts_common.c"

MODULE_IMPORT_NS(EXPORTED_FOR_KUNIT_TESTING);

static int hts_test_init(struct kunit *test)
{
	return 0;
}

static void hts_common_get_config_test(struct kunit *test)
{
	struct task_struct *new_task = kunit_kzalloc(test, sizeof(struct task_struct), GFP_KERNEL);
	struct hts_config *new_config = hts_task_get_config(new_task);

	KUNIT_ASSERT_PTR_EQ(test, new_config, NULL);

	new_config = hts_task_get_or_alloc_config(new_task);

	KUNIT_ASSERT_PTR_NE(test, new_config, NULL);

	hts_task_free_config(new_task);
}

static void hts_common_list_test(struct kunit *test)
{
	struct plist_head head;
	struct plist_node new_node;

	plist_head_init(&head);
	plist_node_init(&new_node, 0);

	KUNIT_ASSERT_EQ(test, plist_head_empty(&head), true);

	hts_plist_add(&new_node, &head);

	KUNIT_ASSERT_NE(test, plist_head_empty(&head), true);

	hts_plist_del(&new_node, &head);

	KUNIT_ASSERT_EQ(test, plist_head_empty(&head), true);
}

static void hts_common_write_buffer_test(struct kunit *test)
{
#define	BUFFER_SIZE	(1023)
#define	DATA_SIZE	(6)
	unsigned long *buffer;
	u64 data[DATA_SIZE];
	int i;

	buffer = kunit_kzalloc(test, 8192, GFP_KERNEL);
	memset(buffer, 0, 8192);

	for (i = 0; i < DATA_SIZE; ++i)
		data[i] = i;

	for (i = 0; i < BUFFER_SIZE / DATA_SIZE; ++i)
		hts_write_to_buffer(buffer, BUFFER_SIZE, data, DATA_SIZE);

	for (i = 0; i < BUFFER_SIZE - 2; ++i)
		KUNIT_ASSERT_EQ(test, buffer[i + 1], i % DATA_SIZE);

	hts_write_to_buffer(buffer, BUFFER_SIZE, data, DATA_SIZE);

	KUNIT_ASSERT_EQ(test, buffer[BUFFER_SIZE - 2], 0);
	KUNIT_ASSERT_EQ(test, buffer[BUFFER_SIZE - 1], 1);
	KUNIT_ASSERT_EQ(test, buffer[BUFFER_SIZE], 2);
	KUNIT_ASSERT_EQ(test, buffer[1], 3);
	KUNIT_ASSERT_EQ(test, buffer[2], 4);
	KUNIT_ASSERT_EQ(test, buffer[3], 5);
}

static void hts_var_mask_test(struct kunit *test)
{
	struct hts_drvdata *drvdata = kunit_kzalloc(test, sizeof(struct hts_drvdata), GFP_KERNEL);
	struct hts_devfs *devfs = &drvdata->devfs;
	struct cpumask mask;
	unsigned long value;
	int bit;

	KUNIT_ASSERT_EQ(test, hts_var_get_mask_count(devfs), 0);

	hts_var_add_mask(devfs, 0xf);
	hts_var_add_mask(devfs, 0x30);

	value = 0xc0;
	for_each_set_bit(bit, &value, CONFIG_VENDOR_NR_CPUS)
		cpumask_set_cpu(bit, &mask);

	hts_var_add_cpumask(devfs, &mask);

	KUNIT_ASSERT_EQ(test, hts_var_get_mask_count(devfs), 3);

	KUNIT_ASSERT_EQ(test, hts_var_get_mask_index(devfs, 0), 0);
	KUNIT_ASSERT_EQ(test, hts_var_get_mask_index(devfs, 1), 0);
	KUNIT_ASSERT_EQ(test, hts_var_get_mask_index(devfs, 2), 0);
	KUNIT_ASSERT_EQ(test, hts_var_get_mask_index(devfs, 3), 0);
	KUNIT_ASSERT_EQ(test, hts_var_get_mask_index(devfs, 4), 1);
	KUNIT_ASSERT_EQ(test, hts_var_get_mask_index(devfs, 5), 1);
	KUNIT_ASSERT_EQ(test, hts_var_get_mask_index(devfs, 6), 2);
	KUNIT_ASSERT_EQ(test, hts_var_get_mask_index(devfs, 7), 2);

	hts_var_clear_mask(devfs);

	KUNIT_ASSERT_EQ(test, hts_var_get_mask_count(devfs), 0);

	KUNIT_ASSERT_EQ(test, devfs->available_cpu[0][0], 0);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[0][1], 0);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[1][0], 0);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[1][1], 0);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[2][0], 0);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[2][1], 0);

	hts_var_enable_mask(devfs, 0, 0);
	hts_var_enable_mask(devfs, 0, 1);
	hts_var_enable_mask(devfs, 1, 0);
	hts_var_enable_mask(devfs, 1, 1);
	hts_var_enable_mask(devfs, 2, 0);
	hts_var_enable_mask(devfs, 2, 1);

	KUNIT_ASSERT_EQ(test, devfs->available_cpu[0][0], 1);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[0][1], 1);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[1][0], 1);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[1][1], 1);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[2][0], 1);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[2][1], 1);

	hts_var_disable_mask(devfs, 0, 0);
	hts_var_disable_mask(devfs, 0, 1);
	hts_var_disable_mask(devfs, 1, 0);
	hts_var_disable_mask(devfs, 1, 1);
	hts_var_disable_mask(devfs, 2, 0);
	hts_var_disable_mask(devfs, 2, 1);

	KUNIT_ASSERT_EQ(test, devfs->available_cpu[0][0], 0);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[0][1], 0);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[1][0], 0);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[1][1], 0);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[2][0], 0);
	KUNIT_ASSERT_EQ(test, devfs->available_cpu[2][1], 0);
}

static void hts_sysfs_test(struct kunit *test)
{
	struct hts_drvdata *drvdata = kunit_kzalloc(test, sizeof(struct hts_drvdata), GFP_KERNEL);

	drvdata->pdev = platform_device_alloc("kunit_platform", -1);
	KUNIT_ASSERT_NOT_NULL(test, drvdata->pdev);
	KUNIT_ASSERT_EQ(test, platform_device_add(drvdata->pdev), 0);
	KUNIT_ASSERT_EQ(test, hts_sysfs_initialize(drvdata), 0);
}

static void hts_etc_probing_finish_test(struct kunit *test)
{
	int ret = 0;
	struct hts_drvdata *drvdata = kunit_kzalloc(test, sizeof(struct hts_drvdata), GFP_KERNEL);

	ret = hts_etc_probing_finish(drvdata);
	KUNIT_ASSERT_EQ(test, ret, 0);
	KUNIT_ASSERT_EQ(test, drvdata->etc.probed, 1);
}

static struct kunit_case hts_test_cases[] = {
	KUNIT_CASE(hts_common_get_config_test),
	KUNIT_CASE(hts_common_list_test),
	KUNIT_CASE(hts_common_write_buffer_test),
	KUNIT_CASE(hts_var_mask_test),
	KUNIT_CASE(hts_sysfs_test),
	KUNIT_CASE(hts_etc_probing_finish_test),
	{},
};

static struct kunit_suite hts_test_suite = {
	.name = "hts_exynos",
	.init = hts_test_init,
	.test_cases = hts_test_cases,
};

kunit_test_suites(&hts_test_suite);

MODULE_LICENSE("GPL");

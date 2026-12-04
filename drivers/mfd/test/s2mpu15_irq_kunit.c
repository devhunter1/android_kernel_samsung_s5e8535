/* SPDX-License-Identifier: GPL-2.0 */
/*
 * KUnit for notifier in s2mpu15
 *
 * Copyright (C) 2025, Samsung Electronics.
 */

#include <kunit/test.h>
#include "s2se510_irq_stub.h"
#include <linux/pmic/s2mpu15-mfd.h>
#include "../s2mpu15_core.c"
#include "../s2mpu15_irq.c"

MODULE_IMPORT_NS(EXPORTED_FOR_KUNIT_TESTING);

#if !defined (CONFIG_OF)
#define CONFIG_OF 1
#endif

static struct of_device_id fake_s2mpu15_i2c_dt_ids[] = {
	{ .compatible = "samsung,s2mpu15_mfd", .data = (void *)TYPE_S2MPU15 },
	{ },
};

static struct i2c_driver fake_s2mpu15_i2c_driver = {
	.driver		= {
		.name	= "fake_i2c_driver",
		.owner	= THIS_MODULE,
#if IS_ENABLED(CONFIG_OF)
		.of_match_table	= fake_s2mpu15_i2c_dt_ids,
#endif /* CONFIG_OF */
		.suppress_bind_attrs = true,
	},
	.probe		= s2mpu15_i2c_probe,
	.remove		= s2mpu15_i2c_remove,
	.id_table	= s2mpu15_i2c_id,
};

static struct i2c_client *mock_i2c = NULL;
static struct s2mpu15_dev *mock_s2mpu15 = NULL;
static struct s2p_dev *mock_s2mpu15_sdev = NULL;

static int s2mpu15_irq_test_init(struct kunit *test)
{
	int ret = 0;
	struct device_node *mock_node;
	struct property *prop;
	const char *compatible_str = s2mpu15_i2c_driver.driver.of_match_table[0].compatible;

	printk("%s is called", __func__);

	// i2c_add_driver(&s2mpu15_i2c_driver);

	mock_i2c = kunit_kzalloc(test, sizeof(struct i2c_client), GFP_KERNEL);
	device_initialize(&mock_i2c->dev);
	dev_set_name(&mock_i2c->dev, "mock-i2c-device");
	// mock_dev->release = (void (*)(struct device *)) kfree;

	mock_node = kunit_kzalloc(test, sizeof(struct device_node), GFP_KERNEL);
	mock_node->name = kstrdup("fake_device_node", GFP_KERNEL);
	prop = kunit_kzalloc(test, sizeof(struct property), GFP_KERNEL);
	prop->name = "compatible";
	prop->length = strlen(compatible_str) + 1;
	prop->value = kunit_kzalloc(test, prop->length, GFP_KERNEL);
	memcpy(prop->value, compatible_str, prop->length);
	prop->next = NULL;
	mock_node->properties = prop;

	mock_i2c->dev.of_node = mock_node;
	mock_i2c->dev.of_node_reused = 0;
	mock_i2c->dev.driver = &fake_s2mpu15_i2c_driver.driver;
	spin_lock_init(&mock_i2c->dev.devres_lock);

	// TODO: devm_mfd_add_devices problem needs to be solved. If it is done, then kunit test can use s2mpu15_i2c_probe.
	// ret = s2mpu15_i2c_probe(mock_i2c);
	// KUNIT_EXPECT_EQ(test, ret, 0);

	// mock_s2mpu15 = i2c_get_clientdata(mock_i2c);

	mock_s2mpu15 = devm_kzalloc(&mock_i2c->dev, sizeof(struct s2mpu15_dev), GFP_KERNEL);
	ret = of_s2mpu15_core_parse_dt(&mock_i2c->dev, mock_s2mpu15);
	KUNIT_ASSERT_EQ(test, ret, 0);

	mock_s2mpu15_sdev = devm_kzalloc(&mock_i2c->dev, sizeof(struct s2p_dev), GFP_KERNEL);

	mock_s2mpu15_sdev->irq_base_count = S2MPU15_IRQ_NR;
	mock_s2mpu15_sdev->device_type = TYPE_S2MPU15;

	ret = s2p_init(&mock_i2c->dev, mock_s2mpu15_sdev);
	KUNIT_ASSERT_EQ(test, ret, 0);

	mock_s2mpu15->dev = &mock_i2c->dev;
	mock_s2mpu15->sdev = mock_s2mpu15_sdev;

	ret = s2mpu15_set_exynos_func(mock_s2mpu15_sdev);
	KUNIT_ASSERT_EQ(test, ret, 0);

	s2mpu15_set_base_addr(mock_s2mpu15);
	i2c_set_clientdata(mock_i2c, mock_s2mpu15);

	ret = s2mpu15_get_rev_id(mock_s2mpu15);
	KUNIT_ASSERT_EQ(test, ret, 0);

	ret = s2mpu15_irq_init(mock_s2mpu15);
	KUNIT_ASSERT_EQ(test, ret, 0);

	printk("%s is done", __func__);

	return 0;
}

static void s2mpu15_irq_test_exit(struct kunit *test)
{
	printk("%s is clalled", __func__);
}

static void s2mpu15_get_base_addr_test(struct kunit *test)
{
	int ret = 0;

	printk("%s is called", __func__);

	mock_s2mpu15->pmic1 = 100;

	ret = s2mpu15_get_base_addr(mock_s2mpu15, S2MPU15_PMIC_INT1);
	KUNIT_ASSERT_EQ(test, ret, mock_s2mpu15->pmic1);
}

static void s2mpu15_get_base_addr_with_invalid_src_test(struct kunit *test)
{
	int ret = 0;

	printk("%s is called", __func__);

	mock_s2mpu15->pmic1 = 100;

	ret = s2mpu15_get_base_addr(mock_s2mpu15, S2MPU15_PMIC_INT8 + 1);
	KUNIT_ASSERT_NE(test, ret, mock_s2mpu15->pmic1);
	KUNIT_ASSERT_EQ(test, ret, -EINVAL);
}

static void s2mpu15_irq_handler_test(struct kunit *test)
{
	int ret = 0;
	uint8_t vgi_src[6] = {0};

	printk("%s is called", __func__);

	vgi_src[1] |= S2MPU15_VGI0_IRQ_M;
	ret = s2mpu15_irq_handler(mock_s2mpu15->dev, vgi_src);
	KUNIT_ASSERT_EQ(test, ret, 0);

	ret = s2mpu15_irq_handler(mock_s2mpu15->dev, NULL);
	KUNIT_ASSERT_EQ(test, ret, -ENODEV);
}

static struct kunit_case s2mpu15_irq_test_cases[]={
	KUNIT_CASE(s2mpu15_get_base_addr_test),
	KUNIT_CASE(s2mpu15_get_base_addr_with_invalid_src_test),
	KUNIT_CASE(s2mpu15_irq_handler_test),
	{}
};

static struct kunit_suite s2mpu15_irq_test_suite = {
	.name = "mainpmicmfd_exynos",
	.init = s2mpu15_irq_test_init,
	.exit = s2mpu15_irq_test_exit,
	.test_cases = s2mpu15_irq_test_cases,
};

kunit_test_suites(&s2mpu15_irq_test_suite);

MODULE_LICENSE("GPL");

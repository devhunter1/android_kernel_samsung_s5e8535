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
#include <exynos-is.h>

#include "pablo-kunit-test.h"
#include "pablo-init.h"
#include "is-core.h"

static struct pablo_init_test_ctx {
	struct device_node dnode;
	struct platform_device dev;
} pkt_ctx;

static struct pkt_init_ops *pkt_ops;
static void pablo_set_prop(struct property *prop, char *name, u32 len, u32 *value)
{
	prop[0].name = name;
	prop[0].length = len;
	prop[0].value = value;
}

static void pablo_init_parse_dt_kunit_test(struct kunit *test)
{
	struct device_node *node = &pkt_ctx.dnode;
	struct platform_device *pdev = &pkt_ctx.dev;
	struct pablo_init_persistent *pablo_init_data = get_pip();
	struct property *prop;
	const int prop_count = 2;
	u32 value[] = { 0x04000000, 0x38B00000 };

	prop = kunit_kzalloc(test, sizeof(struct property) * prop_count, GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, prop);

	pablo_set_prop(&prop[0], "secure_mem_info", 20, value);
	pablo_set_prop(&prop[1], "non_secure_mem_info", 28, value);

	pdev->dev.of_node = node;
	pdev->dev.of_node->properties = &prop[0];
	prop[0].next = &prop[1];
	pkt_ops->pablo_init_parse_dt(&pdev->dev);

	KUNIT_EXPECT_EQ(test, (u32)pablo_init_data->secure_mem_info[0], be32_to_cpup(&value[0]));
	KUNIT_EXPECT_EQ(test, (u32)pablo_init_data->secure_mem_info[1], be32_to_cpup(&value[1]));
	KUNIT_EXPECT_EQ(test, (u32)pablo_init_data->non_secure_mem_info[0], be32_to_cpup(&value[0]));
	KUNIT_EXPECT_EQ(test, (u32)pablo_init_data->non_secure_mem_info[1], be32_to_cpup(&value[1]));

	kunit_kfree(test, prop);
}

static int pablo_init_kunit_test_init(struct kunit *test)
{
	memset(&pkt_ctx, 0, sizeof(pkt_ctx));

	pkt_ops = pablo_kunit_get_pablo_init_test();

	return 0;
}

static struct kunit_case pablo_init_kunit_test_cases[] = {
	KUNIT_CASE(pablo_init_parse_dt_kunit_test),
	{},
};

struct kunit_suite pablo_init_kunit_test_suite = {
	.name = "pablo-init-kunit-test",
	.init = pablo_init_kunit_test_init,
	.test_cases = pablo_init_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_init_kunit_test_suite);

MODULE_LICENSE("GPL v2");

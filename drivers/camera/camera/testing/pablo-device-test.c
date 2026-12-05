// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-device-test.h"
#include "is-core.h"

int pablo_device_power_on(void)
{
	int ret;
	struct is_core *core = is_get_is_core();

	ret = is_resource_get(&core->resourcemgr, RESOURCE_TYPE_ISCHAIN);
	if (ret) {
		pr_err("is_resource_get is fail (%d)\n", ret);
		return ret;
	}

	pr_info("%s is_resource_get is success\n", __func__);

	return 0;
}
KUNIT_EXPORT_SYMBOL(pablo_device_power_on);

int pablo_device_power_off(void)
{
	int ret;
	struct is_core *core = is_get_is_core();

	ret = is_resource_put(&core->resourcemgr, RESOURCE_TYPE_ISCHAIN);
	if (ret) {
		pr_err("is_resource_put is fail (%d)\n", ret);
		return ret;
	}

	pr_info("%s is_resource_put is success\n", __func__);

	return 0;
}
KUNIT_EXPORT_SYMBOL(pablo_device_power_off);

MODULE_LICENSE("GPL");

/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2026 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __IS_DT_SYSFS_H__
#define __IS_DT_SYSFS_H__

#include <linux/kobject.h>
#include <exynos-is-module.h>

/**
 * sensor_sysfs_create - Create sysfs entries for sensor module
 * @pdata: Pointer to exynos_platform_is_module structure
 *
 * Return: 0 on success, negative error code on failure
 */
int sensor_sysfs_create(struct exynos_platform_is_module *pdata);

#endif /* __IS_DT_SYSFS_H__ */

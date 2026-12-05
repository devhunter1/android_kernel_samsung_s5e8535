/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef _IS_SYSFS_SENSOR_H_
#define _IS_SYSFS_SENSOR_H_

#include <exynos-is-sensor.h>

enum is_vendor_device_type {
	SENSOR_TYPE = 0,
	ACTUATOR_TYPE,
	EEPROM_TYPE,
	DEVICE_TYPE_MAX,
};

int is_create_sensor_sysfs(struct class *camera_class);
void is_destroy_sensor_sysfs(struct class *camera_class);
#endif /* _IS_SYSFS_SENSOR_H_ */

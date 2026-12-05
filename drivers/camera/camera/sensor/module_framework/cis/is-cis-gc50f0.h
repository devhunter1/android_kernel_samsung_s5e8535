/*
 * Samsung Exynos5 SoC series Sensor driver
 *
 *
 * Copyright (c) 2026 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef IS_CIS_GC50F0_H
#define IS_CIS_GC50F0_H

#include "is-cis.h"

#define GC50F0_WAIT_STREAM_ON_CNT (1000)
#define GC50F0_WAIT_STREAM_OFF_CNT (1000)

enum sensor_gc50f0_mode_enum {
	SENSOR_GC50F0_4080x3060_30FPS = 0,
	SENSOR_GC50F0_4080x2296_30FPS,
	SENSOR_GC50F0_2032x1524_90FPS,
	SENSOR_GC50F0_3200x1800_60FPS,
	SENSOR_GC50F0_8160x6120_10FPS,
	SENSOR_GC50F0_1920x1080_120FPS,
	SENSOR_GC50F0_2032x1148_120FPS,
	SENSOR_GC50F0_MODE_MAX,
};

struct sensor_gc50f0_private_data {
	const struct sensor_regs global;
};

static const struct sensor_reg_addr sensor_gc50f0_reg_addr = {
	.fll = 0x0340,
	.cit = 0x0202,
	.cit_shifter = 0x022d,
	.again = 0x0204,
	.dgain = 0x0276,
	.group_param_hold = 0x0104,
};

#endif

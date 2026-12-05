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

#ifndef IS_CIS_GC13A0_H
#define IS_CIS_GC13A0_H

#include "is-cis.h"

#define GC13A0_WAIT_STREAM_ON_CNT (250)
#define GC13A0_WAIT_STREAM_OFF_CNT (250)

enum sensor_gc13a0_mode_enum {
	SENSOR_GC13A0_4128x3096_30FPS = 0,
	SENSOR_GC13A0_4128x2324_30FPS,
	SENSOR_GC13A0_3408x2556_30FPS,
	SENSOR_GC13A0_3712x2556_30FPS,
	SENSOR_GC13A0_2064x1548_60FPS,
	SENSOR_GC13A0_2064x1512_60FPS,
	SENSOR_GC13A0_2064x1548_30FPS,
	SENSOR_GC13A0_2064x1160_30FPS,
	SENSOR_GC13A0_1696x1272_30FPS,
	SENSOR_GC13A0_1856x1044_30FPS,
	SENSOR_GC13A0_3408x1960_30FPS,
	SENSOR_GC13A0_MODE_MAX
};

struct sensor_gc13a0_private_data {
	const struct sensor_regs global;
};

static const struct sensor_reg_addr sensor_gc13a0_reg_addr = {
	.fll = 0x0340,
	.fll_shifter = 0,
	.cit = 0x0202,
	.cit_shifter = 0, /* not supported */
	.again = 0x0204,
	.dgain = 0x020E,
	.group_param_hold = 0x0104,
};

#endif

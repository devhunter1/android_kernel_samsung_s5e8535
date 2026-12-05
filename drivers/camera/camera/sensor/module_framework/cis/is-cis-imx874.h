/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Samsung Exynos SoC series Sensor driver
 *
 *
 * Copyright (c) 2016 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef IS_CIS_IMX874_H
#define IS_CIS_IMX874_H

#include "is-cis.h"

#define IMX874_OB_MARGIN	(60)

#define AEB_IMX874_LUT0	0x0E10
#define AEB_IMX874_LUT1	0x0E50

#define AEB_IMX874_OFFSET_CIT		0x0
#define AEB_IMX874_OFFSET_AGAIN		0x2
#define AEB_IMX874_OFFSET_DGAIN		0x4
#define AEB_IMX874_OFFSET_FLL		0xE

enum sensor_imx874_mode_enum {
	SENSOR_IMX874_4000X3000_30FPS_10BIT = 0,
	SENSOR_IMX874_4000X3000_60FPS_10BIT = 1,
	SENSOR_IMX874_4000X3000_60FPS_12BIT = 2,
	SENSOR_IMX874_4000X3000_24FPS_10BIT_LN4 = 3,
	SENSOR_IMX874_4000X3000_30FPS_12BIT_DSG_PDHG = 4,
	SENSOR_IMX874_4000X3000_30FPS_12BIT_DSG_PDLG = 5,
	SENSOR_IMX874_4000X3000_24FPS_12BIT_DSG_LN2_PDHG = 6,
	SENSOR_IMX874_4000X3000_24FPS_12BIT_DSG_LN2_PDLG = 7,
	SENSOR_IMX874_4000X3000_15FPS_12BIT_DSG_LN4_PDHG = 8,
	SENSOR_IMX874_4000X3000_15FPS_12BIT_DSG_LN4_PDLG = 9,
	SENSOR_IMX874_4000X3000_30FPS_12BIT_AD11 = 10,
	SENSOR_IMX874_4000X2252_60FPS_10BIT = 11,
	SENSOR_IMX874_4000X2252_60FPS_12BIT = 12,
	SENSOR_IMX874_4000X2252_30FPS_10BIT_LN4 = 13,
	SENSOR_IMX874_4000X2252_60FPS_12BIT_AD11 = 14,
	SENSOR_IMX874_2000X1500_120FPS_10BIT = 15,
	SENSOR_IMX874_4000X2252_30FPS_12BIT_DSG_PDHG = 16,
	SENSOR_IMX874_4000X2252_60FPS_12BIT_DSG_PDLG = 17,
	SENSOR_IMX874_4000X2252_30FPS_12BIT_DSG_LN2_PDHG = 18,
	SENSOR_IMX874_4000X2252_30FPS_12BIT_DSG_LN2_PDLG = 19,
	SENSOR_IMX874_4000X2252_24FPS_12BIT_DSG_LN4_PDHG = 20,
	SENSOR_IMX874_4000X2252_24FPS_12BIT_DSG_LN4_PDLG = 21,
	SENSOR_IMX874_4000X2252_30FPS_10BIT_LN4_PDNOLN = 22,
	SENSOR_IMX874_3392X2544_60FPS_10BIT = 23,
	SENSOR_IMX874_3392X2544_60FPS_12BIT = 24,
	SENSOR_IMX874_3392X1908_60FPS_10BIT = 25,
	SENSOR_IMX874_3392X1908_60FPS_12BIT = 26,
	SENSOR_IMX874_1696X1272_30FPS_10BIT = 27,
	SENSOR_IMX874_2000X1124_30FPS_10BIT = 28,
	SENSOR_IMX874_1696X954_30FPS_10BIT = 29,
	SENSOR_IMX874_4000x2252_30FPS_12BIT_LN4_PDNOLN = 30,
	SENSOR_IMX874_MODE_MAX,
};

struct sensor_imx874_private_runtime {
	u32 lte_on_delay;
};

static const struct sensor_reg_addr sensor_imx874_reg_addr = {
	.fll = 0x0340,
	.fll_aeb_long = AEB_IMX874_LUT0 + AEB_IMX874_OFFSET_FLL,
	.fll_aeb_short = AEB_IMX874_LUT1 + AEB_IMX874_OFFSET_FLL,
	.fll_shifter = 0x3161,
	.cit = 0x0202,
	.cit_aeb_long = AEB_IMX874_LUT0 + AEB_IMX874_OFFSET_CIT,
	.cit_aeb_short = AEB_IMX874_LUT1 + AEB_IMX874_OFFSET_CIT,
	.cit_shifter = 0x3160,
	.again = 0x0204,
	.again_aeb_long = AEB_IMX874_LUT0 + AEB_IMX874_OFFSET_AGAIN,
	.again_aeb_short = AEB_IMX874_LUT1 + AEB_IMX874_OFFSET_AGAIN,
	.dgain = 0x020E,
	.dgain_secondary = 0x0218,
	.dgain_aeb_long = AEB_IMX874_LUT0 + AEB_IMX874_OFFSET_DGAIN,
	.dgain_aeb_short = AEB_IMX874_LUT1 + AEB_IMX874_OFFSET_DGAIN,
	.group_param_hold = 0x0104,
};

struct sensor_imx874_private_data {
	const struct sensor_regs global;
	const struct sensor_regs init_aeb_10;
	const struct sensor_regs init_aeb_12;
	const struct sensor_regs enable_scramble;
};

#define MODE_GROUP_NONE (-1)
enum sensor_imx874_mode_group_enum {
	SENSOR_IMX874_MODE_DEFAULT,
	SENSOR_IMX874_MODE_AEB,
	SENSOR_IMX874_MODE_IDCG,
	SENSOR_IMX874_MODE_AEB_IDCG,
	SENSOR_IMX874_MODE_LN2,
	SENSOR_IMX874_MODE_LN4,
	SENSOR_IMX874_MODE_ADC11,
	SENSOR_IMX874_MODE_MODE_GROUP_MAX
};
static u32 sensor_imx874_mode_groups[SENSOR_IMX874_MODE_MODE_GROUP_MAX];

/**
 * Register address & data
 */
#define DATA_IMX874_GPH_HOLD            (0x01)
#define DATA_IMX874_GPH_RELEASE         (0x00)

int sensor_imx874_cis_stream_on(struct v4l2_subdev *subdev);
int sensor_imx874_cis_stream_off(struct v4l2_subdev *subdev);
int sensor_imx874_cis_get_max_analog_gain(struct v4l2_subdev *subdev, u32 *max_again);
int sensor_imx874_cis_update_seamless_mode(struct v4l2_subdev *subdev);
#endif

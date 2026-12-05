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

#ifndef IS_CIS_JN3_H
#define IS_CIS_JN3_H

#include "is-cis.h"

#ifdef CONFIG_CAMERA_VENDOR_MCD
#define CIS_CALIBRATION	1
#else
#define CIS_CALIBRATION	0
#endif

#if IS_ENABLED(CIS_CALIBRATION)
enum jn3_endian {
	JN3_LITTLE_ENDIAN = 0,
	JN3_BIG_ENDIAN = 1,
	JN3_CHECK_ENDIAN = 2,
	JN3_CONTINUE_ENDIAN = 3,
};
#define JN3_ENDIAN(a, b, endian)  ((endian == JN3_BIG_ENDIAN) ? ((a << 8)|(b)) : ((a)|(b << 8)))

#define JN3_IXC_NEXT  3
#define JN3_IXC_ARGV2  2
#define JN3_IXC_ARGV1  1
#define JN3_IXC_ARGV0  0
#endif

#define JN3_IXC_MODE_EEPROM	(10 + IXC_MODE_BASE_16BIT)
#define JN3_XTC_MAX  1

struct sensor_jn3_xtc_cal_info {
	u32 start;
	u32 end;
	u32 endian;
};

#define AEB_JN3_LUT0	0x0E10
#define AEB_JN3_LUT1	0x0E1E

#define AEB_JN3_OFFSET_CIT		0x0
#define AEB_JN3_OFFSET_AGAIN	0x2
#define AEB_JN3_OFFSET_DGAIN	0x4
#define AEB_JN3_OFFSET_FLL		0x6

static const struct sensor_reg_addr sensor_jn3_reg_addr = {
	.fll = 0x0340,
	.fll_aeb_long = AEB_JN3_LUT0 + AEB_JN3_OFFSET_FLL,
	.fll_aeb_short = AEB_JN3_LUT1 + AEB_JN3_OFFSET_FLL,
	.fll_shifter = 0x0702,
	.cit = 0x0202,
	.cit_aeb_long = AEB_JN3_LUT0 + AEB_JN3_OFFSET_CIT,
	.cit_aeb_short = AEB_JN3_LUT1 + AEB_JN3_OFFSET_CIT,
	.cit_shifter = 0x0704,
	.again = 0x0204,
	.again_aeb_long = AEB_JN3_LUT0 + AEB_JN3_OFFSET_AGAIN,
	.again_aeb_short = AEB_JN3_LUT1 + AEB_JN3_OFFSET_AGAIN,
	.dgain = 0x020E,
	.dgain_aeb_long = AEB_JN3_LUT0 + AEB_JN3_OFFSET_DGAIN,
	.dgain_aeb_short = AEB_JN3_LUT1 + AEB_JN3_OFFSET_DGAIN,
	.group_param_hold = 0x0104,
};

struct sensor_jn3_check_reg {
	const u16 page;
	const u16 addr;
	const u16 check_data;
	const u32 max_cnt;
	const u32 interval;
};

struct sensor_jn3_private_runtime {
	bool eeprom_cal_available;
	bool load_retention;
	bool is_frame_duration_on;
	bool need_inactive_retention;
};

struct sensor_jn3_private_data {
	const struct sensor_regs global;
	const struct sensor_regs retention_init;
	const struct sensor_regs retention_enable;
	const struct sensor_regs fcm_index;
	const struct sensor_regs stream_on;
	const struct sensor_regs stream_off;
	const struct sensor_regs hw_rms_on;
	const struct sensor_regs hw_rms_off;
	const struct sensor_regs xtc_cal;
	const struct sensor_regs frame_duration_on;
	const struct sensor_regs frame_duration_off;
	const struct sensor_regs init_aeb_10bit;
	const struct sensor_regs init_aeb_12bit;
	const struct sensor_regs aeb_on;
	const struct sensor_regs aeb_off;
	const struct sensor_regs default_cal;
	const struct sensor_jn3_check_reg *verify_retention_ready;
	const struct sensor_jn3_check_reg *verify_retention_pass;
};

#define JN3_FCI_NONE 0x00FF

/**
 * Register address & data
 */
#define REG_JN3_FCM_INDEX		0x0B30

#define DATA_JN3_GPH_HOLD		0x01
#define DATA_JN3_GPH_RELEASE	0x00


int sensor_jn3_cis_stream_on(struct v4l2_subdev *subdev);
int sensor_jn3_cis_stream_off(struct v4l2_subdev *subdev);
int sensor_jn3_cis_update_seamless_mode(struct v4l2_subdev *subdev);
int sensor_jn3_cis_check_register_poll(struct v4l2_subdev *subdev,
				       const struct sensor_jn3_check_reg *check_reg);
#endif

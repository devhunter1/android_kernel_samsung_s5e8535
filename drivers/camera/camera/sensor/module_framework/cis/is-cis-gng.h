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

#ifndef IS_CIS_GNG_H
#define IS_CIS_GNG_H

#include "is-cis.h"

#define AEB_GNG_LUT0	0x0E10
#define AEB_GNG_LUT1	0x0E22

#define AEB_GNG_OFFSET_CIT		0x0
#define AEB_GNG_OFFSET_AGAIN	0x2
#define AEB_GNG_OFFSET_DGAIN	0x4
#define AEB_GNG_OFFSET_FLL		0x6

static const struct sensor_reg_addr sensor_gng_reg_addr = {
	.fll = 0x0340,
	.fll_aeb_long = AEB_GNG_LUT0 + AEB_GNG_OFFSET_FLL,
	.fll_aeb_short = AEB_GNG_LUT1 + AEB_GNG_OFFSET_FLL,
	.fll_shifter = 0x0702,
	.cit = 0x0202,
	.cit_aeb_long = AEB_GNG_LUT0 + AEB_GNG_OFFSET_CIT,
	.cit_aeb_short = AEB_GNG_LUT1 + AEB_GNG_OFFSET_CIT,
	.cit_shifter = 0x0704,
	.again = 0x0204,
	.again_aeb_long = AEB_GNG_LUT0 + AEB_GNG_OFFSET_AGAIN,
	.again_aeb_short = AEB_GNG_LUT1 + AEB_GNG_OFFSET_AGAIN,
	.dgain = 0x020E,
	.dgain_aeb_long = AEB_GNG_LUT0 + AEB_GNG_OFFSET_DGAIN,
	.dgain_aeb_short = AEB_GNG_LUT1 + AEB_GNG_OFFSET_DGAIN,
	.group_param_hold = 0x0104,
};

#ifdef CONFIG_CAMERA_VENDOR_MCD
#define CIS_CALIBRATION	1
#else
#define CIS_CALIBRATION	0
#endif
#if IS_ENABLED(CIS_CALIBRATION)
enum gng_endian {
	GNG_LITTLE_ENDIAN = 0,
	GNG_BIG_ENDIAN = 1,
};
#define GNG_ENDIAN(a, b, endian)  ((endian == GNG_BIG_ENDIAN) ? ((a << 8)|(b)) : ((a)|(b << 8)))

#define GNG_BURST_WRITE	0
#define GNG_CAL_ROW_LEN	(3)
#define GNG_CAL_START_ADDR	(0)
#define GNG_CAL_END_ADDR	(1)
#if IS_ENABLED(GNG_BURST_WRITE)
#define GNG_CAL_BURST_CHECK	(2)
#endif
#endif

#define MODE_GROUP_BASE (100)
#define MODE_GROUP_NONE	(MODE_GROUP_BASE + 1)

enum sensor_gng_mode_group_enum {
	SENSOR_GNG_MODE_NORMAL,
	SENSOR_GNG_MODE_IDCG,
	SENSOR_GNG_MODE_LN2,
	SENSOR_GNG_MODE_LN4,
	SENSOR_GNG_MODE_RMS_CROP,
	SENSOR_GNG_MODE_MODE_GROUP_MAX
};
static u32 sensor_gng_mode_groups[SENSOR_GNG_MODE_MODE_GROUP_MAX];

#define GNG_FCI_NONE (0x00FF)

struct sensor_gng_private_runtime {
	bool eeprom_cal_available;
	bool first_entrance;
	bool load_retention;
	bool need_stream_on_retention;
	s32 crop_shift_offset_x;
	s32 crop_shift_offset_y;
	bool crop_shift_enabled;
	u16 cur_fast_change_idx;
};

struct sensor_gng_private_data {
	const struct sensor_regs init_tnp;
	const struct sensor_regs global;
	const struct sensor_regs skip_download_xtc;
	const struct sensor_regs pre_xtc;
	const struct sensor_regs sram_for_fcm;
	const struct sensor_regs fcm_init;
	const struct sensor_regs aeb_on;
	const struct sensor_regs aeb_off;
	const struct sensor_regs aeb_10bit_image_dt;
	const struct sensor_regs aeb_12bit_image_dt;
	const struct sensor_regs aeb_init_perframe_normal;
	const struct sensor_regs aeb_init_perframe_idcg;
};

static const u16 sensor_gng_skip_download_xtc[] = {
	0x6028, 0x2001, 0x02,
	0x602A, 0x612C, 0x02,
	0x6F12, 0x0000, 0x02,
};

static const u16 sensor_gng_pre_xtc[] = {
	0xFCFC, 0x4000, 0x02,
	0x6028, 0x2005, 0x02,
	0x602A, 0x0BD0, 0x02,
};

static const u16 sensor_gng_aeb_10bit_image_dt[] = {
	0x0E02, 0x0000, 0x02,
	0x0E04, 0x3C23, 0x02,

	0x0E18, 0x0000, 0x02, /* Long frame Main Image Virtual Channel (XX XX) */
	0x0E1A, 0x2B2B, 0x02, /* Long frame Main Image Data Type (XX XX) */
	0x0E1C, 0x0200, 0x02, /* Long frame PDAF Virtual Channel (XX00) */
	0x0E1E, 0x2B00, 0x02, /* Long frame PDAF Data Type (XX00) */
	// 0x0E28, 0x000A, 0x02, /* Long frame Frame ID (00XX) */

	0x0E2A, 0x0101, 0x02, /* Short frame */
	0x0E2C, 0x2B2B, 0x02,
	0x0E2E, 0x0300, 0x02,
	0x0E30, 0x2B00, 0x02,
	// 0x0E32, 0x000B, 0x02,
};

static const u16 sensor_gng_aeb_12bit_image_dt[] = {
	0x0E02, 0x0000, 0x02,
	0x0E04, 0x3C23, 0x02,

	0x0E18, 0x0000, 0x02, /* Long frame Main Image Virtual Channel (XX XX) */
	0x0E1A, 0x2C2C, 0x02, /* Long frame Main Image Data Type (XX XX) */
	0x0E1C, 0x0200, 0x02, /* Long frame PDAF Virtual Channel (XX00) */
	0x0E1E, 0x2B00, 0x02, /* Long frame PDAF Data Type (XX00) */
	// 0x0E20, 0x000A, 0x02, /* Long frame Frame ID (00XX) */

	0x0E2A, 0x0101, 0x02, /* Short frame */
	0x0E2C, 0x2C2C, 0x02,
	0x0E2E, 0x0300, 0x02,
	0x0E30, 0x2B00, 0x02,
	// 0x0E32, 0x000B, 0x02,
};

static const u16 sensor_gng_aeb_init_perframe_normal[] = {
	0x0E10, 0x2D90, 0x02,
	0x0E12, 0x0020, 0x02,
	0x0E14, 0x0100, 0x02,
	0x0E16, 0x2DA8, 0x02,
	0x0E22, 0x16C0, 0x02,
	0x0E24, 0x0020, 0x02,
	0x0E26, 0x0100, 0x02,
	0x0E28, 0x16D4, 0x02,
};

static const u16 sensor_gng_aeb_init_perframe_idcg[] = {
	0x0E10, 0x2D90, 0x02,
	0x0E12, 0x0020, 0x02,
	0x0E14, 0x0100, 0x02,
	0x0E16, 0x2DA8, 0x02,
	0x0E22, 0x16C0, 0x02,
	0x0E24, 0x0020, 0x02,
	0x0E26, 0x0100, 0x02,
	0x0E28, 0x16D4, 0x02,
};

static const u16 sensor_gng_aeb_on[] = {
	0xFCFC, 0x4000, 0x02,
	0x0E00, 0x0203, 0x02,
};

static const u16 sensor_gng_aeb_off[] = {
	0xFCFC, 0x4000, 0x02,
	0x0E00, 0x0003, 0x02,
};

/* BG_GR */
const u16 sensor_gng_flip_mode_normal[] = {
	0x0101, 0x03, 0x01,
};

/* GB_RG */
const u16 sensor_gng_flip_mode_horizontal[] = {
	0x0101, 0x02, 0x01,
};

/* GR_BG */
const u16 sensor_gng_flip_mode_vertical[] = {
	0x0101, 0x01, 0x01,
};

/* RG_GB */
const u16 sensor_gng_flip_mode_horizontal_vertical[] = {
	0x0101, 0x00, 0x01,
};

#define DATA_GNG_GPH_HOLD            (0x01)
#define DATA_GNG_GPH_RELEASE         (0x00)

int sensor_gng_cis_set_global_setting(struct v4l2_subdev *subdev);
int sensor_gng_cis_stream_on(struct v4l2_subdev *subdev);
int sensor_gng_cis_stream_off(struct v4l2_subdev *subdev);
int sensor_gng_cis_wait_streamon(struct v4l2_subdev *subdev);
int sensor_gng_cis_wait_streamoff(struct v4l2_subdev *subdev);
int sensor_gng_cis_set_remosaic_crop_shift(struct v4l2_subdev *subdev, u32 mode);
int sensor_gng_cis_retention_prepare(struct v4l2_subdev *subdev);
int sensor_gng_cis_retention_crc_check(struct v4l2_subdev *subdev);

#if IS_ENABLED(CIS_CALIBRATION)
int sensor_gng_cis_set_cal(struct v4l2_subdev *subdev);
#endif
#endif

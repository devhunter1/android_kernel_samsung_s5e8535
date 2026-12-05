// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2019 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/slab.h>
#include <linux/init.h>
#include <linux/list.h>
#include <linux/platform_device.h>
#include <linux/spi/spi.h>
#include <linux/vmalloc.h>
#include <linux/firmware.h>
#include <linux/i2c.h>
#include <linux/gpio.h>
#include <linux/of.h>
#include <linux/of_gpio.h>
#include <linux/io.h>
#include <linux/clk.h>
#include <linux/platform_device.h>
#include <linux/regulator/consumer.h>
#include <linux/delay.h>
#include <linux/file.h>
#include <soc/samsung/exynos-pmu-if.h>

#include <exynos-is-sensor.h>
#include "is-device-sensor-peri.h"
#include "pablo-hw-api-common.h"
#include "is-hw-api-ois-mcu.h"
#include "is-vendor-ois.h"
#include "is-device-ois.h"
#include "is-sfr-ois-mcu-v1_1_1.h"
#ifdef CONFIG_AF_HOST_CONTROL
#include "is-device-af.h"
#endif
#include "is-vendor-private.h"
#include "is-sec-define.h"
#if defined(CONFIG_CAMERA_USE_INTERNAL_MCU)
#include "is-vendor-ois-internal-mcu.h"
#elif defined(CONFIG_CAMERA_USE_MCU)
#include "is-vendor-ois-external-mcu.h"
#endif

static const struct v4l2_subdev_ops subdev_ops;

void is_vendor_ois_parsing_raw_data(uint8_t *buf, long efs_size, long *raw_data_x, long *raw_data_y, long *raw_data_z)
{
	int ret;
	int i = 0, j = 0;
	char efs_data_pre[MAX_GYRO_EFS_DATA_LENGTH + 1];
	char efs_data_post[MAX_GYRO_EFS_DATA_LENGTH + 1];
	bool detect_point = false;
	int sign = 1;
	long raw_pre = 0, raw_post = 0;

	memset(efs_data_pre, 0x0, sizeof(efs_data_pre));
	memset(efs_data_post, 0x0, sizeof(efs_data_post));
	i = 0;
	j = 0;
	while ((*(buf + i)) != ',') {
		if (((char)*(buf + i)) == '-' ) {
			sign = -1;
			i++;
		}

		if (((char)*(buf + i)) == '.') {
			detect_point = true;
			i++;
			j = 0;
		}

		if (detect_point) {
			memcpy(efs_data_post + j, buf + i, 1);
			j++;
		} else {
			memcpy(efs_data_pre + j, buf + i, 1);
			j++;
		}

		if (++i > MAX_GYRO_EFS_DATA_LENGTH) {
			err_mcu("wrong EFS data.");
			break;
		}
	}
	i++;
	ret = kstrtol(efs_data_pre, 10, &raw_pre);
	ret = kstrtol(efs_data_post, 10, &raw_post);
	*raw_data_x = sign * (raw_pre * 1000 + raw_post);

	detect_point = false;
	j = 0;
	raw_pre = 0;
	raw_post = 0;
	sign = 1;
	memset(efs_data_pre, 0x0, sizeof(efs_data_pre));
	memset(efs_data_post, 0x0, sizeof(efs_data_post));
	while ((*(buf + i)) != ',') {
		if (((char)*(buf + i)) == '-' ) {
			sign = -1;
			i++;
		}

		if (((char)*(buf + i)) == '.') {
			detect_point = true;
			i++;
			j = 0;
		}

		if (detect_point) {
			memcpy(efs_data_post + j, buf + i, 1);
			j++;
		} else {
			memcpy(efs_data_pre + j, buf + i, 1);
			j++;
		}

		if (++i > MAX_GYRO_EFS_DATA_LENGTH) {
			err_mcu("wrong EFS data.");
			break;
		}
	}
	ret = kstrtol(efs_data_pre, 10, &raw_pre);
	ret = kstrtol(efs_data_post, 10, &raw_post);
	*raw_data_y = sign * (raw_pre * 1000 + raw_post);

	detect_point = false;
	j = 0;
	raw_pre = 0;
	raw_post = 0;
	sign = 1;
	memset(efs_data_pre, 0x0, sizeof(efs_data_pre));
	memset(efs_data_post, 0x0, sizeof(efs_data_post));
	while (i < efs_size) {
		if (((char)*(buf + i)) == '-' ) {
			sign = -1;
			i++;
		}

		if (((char)*(buf + i)) == '.') {
			detect_point = true;
			i++;
			j = 0;
		}

		if (detect_point) {
			memcpy(efs_data_post + j, buf + i, 1);
			j++;
		} else {
			memcpy(efs_data_pre + j, buf + i, 1);
			j++;
		}

		if (i++ > MAX_GYRO_EFS_DATA_LENGTH) {
			err_mcu("wrong EFS data.");
			break;
		}
	}
	ret = kstrtol(efs_data_pre, 10, &raw_pre);
	ret = kstrtol(efs_data_post, 10, &raw_post);
	*raw_data_z = sign * (raw_pre * 1000 + raw_post);

	info_mcu("%s : X raw_x = %ld, raw_y = %ld, raw_z = %ld\n", __func__, *raw_data_x, *raw_data_y, *raw_data_z);
}

long is_vendor_ois_get_efs_data(struct ois_mcu_dev *mcu, long *raw_data_x, long *raw_data_y, long *raw_data_z)
{
	long efs_size = 0;
	struct is_core *core = NULL;
	struct is_vendor_private *vendor_priv;

	core = is_get_is_core();
	vendor_priv = core->vendor.private_data;

	info_mcu("%s : E\n", __func__);

	efs_size = vendor_priv->gyro_efs_size;

	if (efs_size == 0) {
		err_mcu("efs read failed.");
		goto p_err;
	}

	is_vendor_ois_parsing_raw_data(vendor_priv->gyro_efs_data, efs_size, raw_data_x, raw_data_y, raw_data_z);

p_err:
	return efs_size;
}

int is_vendor_ois_get_af_position(int *af_position)
{
	int ret = 0;
	int i = 0;
	struct is_module_enum *module = NULL;
	struct v4l2_subdev *subdev_module = NULL;
	struct is_device_sensor *device = NULL;
	struct is_actuator *actuator = NULL;
	int sensor_list[3] = {SENSOR_POSITION_REAR, -1, -1};
	int sensor_size = 1;
	int sensor_id = 0;
#if defined(CAMERA_2ND_OIS)
	sensor_list[1] = SENSOR_POSITION_REAR2;
	sensor_size = 2;
#endif
#if defined(CAMERA_3RD_OIS)
	sensor_list[2] = SENSOR_POSITION_REAR4;
	sensor_size = 3;
#endif

	dbg_ois("[%s] E\n", __func__);

	for (i = 0; i < sensor_size; i++) {
		if (sensor_list[i] == -1)
			continue;

		ret = is_vendor_get_module_from_position(sensor_list[i], &module);
		if (!module || ret)
			continue;

		subdev_module = module->subdev;
		if (!subdev_module) {
			err_mcu("%s, subdev_module is NULL\n", __func__);
			continue;
		}

		device = v4l2_get_subdev_hostdata(subdev_module);
		if (!device) {
			err_mcu("%s, device is NULL\n", __func__);
			continue;
		}

		sensor_id = module->pdata->id;
		actuator = device->actuator[sensor_id];
		if (!actuator) {
			err_mcu("%s, actuator is NULL\n", __func__);
			continue;
		}

#if defined(OIS_CAAFPOS_12BIT)
		if (actuator->position <= 0)
			af_position[i] = (actuator->vendor_first_pos & 0x0FFF);
		else
			af_position[i] = (actuator->position  & 0x0FFF);
#else
		if (actuator->position <= 0)
			af_position[i] = (actuator->vendor_first_pos >> 4);
		else
			af_position[i] = (actuator->position >> 4);
#endif

		info_mcu("[%s] sen: %d, af pos: 0x%X\n", __func__, sensor_list[i], af_position[i]);
	}
	return ret;
}

int is_vendor_ois_set_ggfadeupdown(struct v4l2_subdev *subdev, int up, int down)
{
	int ret = 0;
	struct is_ois *ois = NULL;
	struct is_mcu *is_mcu = NULL;
	struct ois_mcu_dev *mcu = NULL;
	u8 status = 0;
	int retries = 100;
	u8 data[2];
	int af_position[3] = {MCU_AF_INIT_POSITION, MCU_AF_INIT_POSITION, MCU_AF_INIT_POSITION};
#ifdef USE_OIS_SLEEP_MODE
	u8 read_sensorStart = 0;
#endif

	WARN_ON(!subdev);

	mcu = (struct ois_mcu_dev *)v4l2_get_subdevdata(subdev);
	if(!mcu) {
		err("%s, mcu subdev is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	is_mcu = (struct is_mcu *)v4l2_get_subdev_hostdata(subdev);
	if(!is_mcu) {
		err("%s, is_mcu is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	ois = is_mcu->ois;

	dbg_ois("%s up:%d down:%d\n", __func__, up, down);

	is_vendor_ois_get_af_position(af_position);
	/* Wide af position value */
#if defined(OIS_CAAFPOS_12BIT)
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CAAFPOS_REAR_0, af_position[0] & 0xFF);
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CAAFPOS_REAR_1, (af_position[0] >> 8) & 0xF);
#if defined(CAMERA_2ND_OIS)
	/* Tele af position value */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CAAFPOS_REAR2_0, af_position[1] & 0xFF);
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CAAFPOS_REAR2_1, (af_position[1] >> 8) & 0xF);
#endif
#if defined(CAMERA_3RD_OIS)
	/* Tele2 af position value */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CAAFPOS_REAR3_0, af_position[2] & 0xFF);
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CAAFPOS_REAR3_1, (af_position[2] >> 8) & 0xF);
#endif
#else
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR_AF, (u8)af_position[0]);
#if defined(CAMERA_2ND_OIS)
	/* Tele af position value */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR2_AF, (u8)af_position[1]);
#endif
#if defined(CAMERA_3RD_OIS)
	/* Tele2 af position value */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR3_AF, (u8)af_position[2]);
#endif
#endif
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CACTRL_WRITE, 0x01);

	/* set fadeup */
	data[0] = up & 0xFF;
	data[1] = (up >> 8) & 0xFF;
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_FADE_UP1, data[0]);
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_FADE_UP2, data[1]);

	/* set fadedown */
	data[0] = down & 0xFF;
	data[1] = (down >> 8) & 0xFF;
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_FADE_DOWN1, data[0]);
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_FADE_DOWN2, data[1]);

	/* wait idle status
	 * 100msec delay is needed between "ois_power_on" and "ois_mode_s6".
	 */
	do {
		status = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_STATUS);
		if (status == 0x01 || status == 0x13)
			break;
		if (--retries < 0) {
			err("%s : read register fail!. status: 0x%x\n", __func__, status);
			ret = -1;
			break;
		}
		usleep_range(1000, 1100);
	} while (status != 0x01);

	dbg_ois("%s retryCount = %d , status = 0x%x\n", __func__, 100 - retries, status);

	return ret;
}

int is_vendor_ois_set_mode(struct v4l2_subdev *subdev, int mode)
{
	int ret = 0;
	struct is_ois *ois = NULL;
	struct is_mcu *is_mcu = NULL;
	struct ois_mcu_dev *mcu = NULL;

	WARN_ON(!subdev);

	is_mcu = (struct is_mcu *)v4l2_get_subdev_hostdata(subdev);
	if(!is_mcu) {
		err("%s, is_mcu is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	mcu = (struct ois_mcu_dev *)v4l2_get_subdevdata(subdev);
	if(!mcu) {
		err("%s, mcu subdev is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	if (!mcu->ois_wide_init
#if defined(CAMERA_2ND_OIS)
		&& !mcu->ois_tele_init
#endif
#if defined(CAMERA_3RD_OIS)
		&& !mcu->ois_tele2_init
#endif
	)
		return 0;

	ois = is_mcu->ois;

	if (ois->fadeupdown == false) {
		if (mcu->ois_fadeupdown == false || mcu->is_mcu_active == false) {
			mcu->ois_fadeupdown = true;
			is_vendor_ois_set_ggfadeupdown(subdev, 1000, 1000);
		}
		ois->fadeupdown = true;
	}

	if (mode == ois->pre_ois_mode) {
		return ret;
	}

	ois->pre_ois_mode = mode;
	info_mcu("%s: ois_mode value(%d)\n", __func__, mode);

	switch(mode) {
		case OPTICAL_STABILIZATION_MODE_STILL:
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x00);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
			break;
		case OPTICAL_STABILIZATION_MODE_VIDEO:
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x01);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
			break;
		case OPTICAL_STABILIZATION_MODE_CENTERING:
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x05);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
			break;
		case OPTICAL_STABILIZATION_MODE_HOLD:
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x06);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
			break;
		case OPTICAL_STABILIZATION_MODE_STILL_ZOOM:
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x13);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
			break;
		case OPTICAL_STABILIZATION_MODE_VDIS:
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x14);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
			break;
		case OPTICAL_STABILIZATION_MODE_VDIS_ASR:
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x15);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
			break;
		case OPTICAL_STABILIZATION_MODE_SINE_X:
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_SINE_1, 0x01);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_SINE_2, 0x01);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_SINE_3, 0x2D);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x03);
			msleep(20);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
			break;
		case OPTICAL_STABILIZATION_MODE_SINE_Y:
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_SINE_1, 0x02);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_SINE_2, 0x01);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_SINE_3, 0x2D);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x03);
			msleep(20);
			is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
			break;
		default:
			dbg_ois("%s: ois_mode value(%d)\n", __func__, mode);
			break;
	}

#ifdef USE_OIS_STABILIZATION_DELAY
	if (!mcu->is_mcu_active) {
		usleep_range(USE_OIS_STABILIZATION_DELAY, USE_OIS_STABILIZATION_DELAY + 10);
		mcu->is_mcu_active = true;
		info_mcu("%s : Stabilization delay applied\n", __func__);
	}
#endif

	return ret;
}

int is_vendor_ois_set_mode_fac(struct v4l2_subdev *subdev, int mode)
{
	int ret = 0;
	struct is_ois *ois = NULL;
	struct is_mcu *is_mcu = NULL;
	struct ois_mcu_dev *mcu = NULL;

	WARN_ON(!subdev);

	is_mcu = (struct is_mcu *)v4l2_get_subdev_hostdata(subdev);
	if (!is_mcu) {
		err("%s, is_mcu is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	mcu = (struct ois_mcu_dev *)v4l2_get_subdevdata(subdev);
	if (!mcu) {
		err("%s, mcu subdev is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	ois = is_mcu->ois;

	if (ois->fadeupdown == false) {
		if (mcu->ois_fadeupdown == false || mcu->is_mcu_active == false) {
			mcu->ois_fadeupdown = true;
			is_vendor_ois_set_ggfadeupdown(subdev, 1000, 1000);
		}
		ois->fadeupdown = true;
	}

	if (mode == ois->pre_ois_mode)
		return ret;

	ois->pre_ois_mode = mode;
	info_mcu("%s: ois_mode value(%d)\n", __func__, mode);

	switch (mode) {
	case OPTICAL_STABILIZATION_MODE_STILL:
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x00);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
		break;
	case OPTICAL_STABILIZATION_MODE_VIDEO:
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x01);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
		break;
	case OPTICAL_STABILIZATION_MODE_CENTERING:
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x05);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
		break;
	case OPTICAL_STABILIZATION_MODE_HOLD:
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x06);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
		break;
	case OPTICAL_STABILIZATION_MODE_STILL_ZOOM:
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x13);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
		break;
	case OPTICAL_STABILIZATION_MODE_VDIS:
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x14);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
		break;
	case OPTICAL_STABILIZATION_MODE_VDIS_ASR:
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x15);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
		break;
	case OPTICAL_STABILIZATION_MODE_SINE_X:
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_SINE_1, 0x01);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_SINE_2, 0x01);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_SINE_3, 0x2D);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x03);
		msleep(20);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
		break;
	case OPTICAL_STABILIZATION_MODE_SINE_Y:
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_SINE_1, 0x02);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_SINE_2, 0x01);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_SINE_3, 0x2D);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x03);
		msleep(20);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
		break;
	default:
		dbg_ois("%s: ois_mode value(%d)\n", __func__, mode);
		break;
	}

#ifdef USE_OIS_STABILIZATION_DELAY
	if (!mcu->is_mcu_active) {
		usleep_range(USE_OIS_STABILIZATION_DELAY, USE_OIS_STABILIZATION_DELAY + 10);
		mcu->is_mcu_active = true;
		info_mcu("%s : Stabilization delay applied\n", __func__);
	}
#endif

	return ret;
}

int is_vendor_ois_shift_compensation(struct v4l2_subdev *subdev, int position, int resolution)
{
	int ret = 0;
	struct is_ois *ois;
	struct ois_mcu_dev *mcu = NULL;
	struct is_mcu *is_mcu = NULL;
	struct is_module_enum *module = NULL;
	struct is_device_sensor_peri *sensor_peri = NULL;
	int position_changed;

	WARN_ON(!subdev);

	mcu = (struct ois_mcu_dev *)v4l2_get_subdevdata(subdev);
	if(!mcu) {
		err("%s, mcu subdev is NULL", __func__);
		ret = -EINVAL;
		goto p_err;
	}

	is_mcu = (struct is_mcu *)v4l2_get_subdev_hostdata(subdev);
	if(!is_mcu) {
		err("%s, is_mcu is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	sensor_peri = is_mcu->sensor_peri;
	if (!sensor_peri) {
		err("%s, sensor_peri is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	module = sensor_peri->module;
	if (!module) {
		err("%s, module is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	ois = is_mcu->ois;

#if defined(OIS_CAAFPOS_12BIT)
	position_changed = position & 0xFFF;

	if (position_changed < MIN_AF_POSITION)
		position_changed = MIN_AF_POSITION;

	if (module->position == SENSOR_POSITION_REAR && ois->af_pos_wide != position_changed) {
		/* Wide af position value */
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CAAFPOS_REAR_0, position_changed & 0xFF);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CAAFPOS_REAR_1, (position_changed >> 8) & 0x0F);
		ois->af_pos_wide = position_changed;
	}
#if !defined(USE_TELE_OIS_AF_COMMON_INTERFACE) && defined(CAMERA_2ND_OIS)
	else if (module->position == SENSOR_POSITION_REAR2 && ois->af_pos_tele != position_changed) {
		/* Tele af position value */
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CAAFPOS_REAR2_0, position_changed & 0xFF);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CAAFPOS_REAR2_1, (position_changed >> 8) & 0x0F);
		ois->af_pos_tele = position_changed;
	}
#elif !defined(USE_TELE2_OIS_AF_COMMON_INTERFACE) && defined(CAMERA_3RD_OIS)
	else if (module->position == SENSOR_POSITION_REAR4 && ois->af_pos_tele2 != position_changed) {
		/* Tele af position value */
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CAAFPOS_REAR3_0, position_changed & 0xFF);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CAAFPOS_REAR3_1, (position_changed >> 8) & 0x0F);
		ois->af_pos_tele2 = position_changed;
	}
#endif
#else
	position_changed = position >> 4;

	if (position_changed < MIN_AF_POSITION)
		position_changed = MIN_AF_POSITION;

	if (module->position == SENSOR_POSITION_REAR && ois->af_pos_wide != position_changed) {
		/* Wide af position value */
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR_AF, (u8)position_changed);
		ois->af_pos_wide = position_changed;
	}
#if !defined(USE_TELE_OIS_AF_COMMON_INTERFACE) && defined(CAMERA_2ND_OIS)
	else if (module->position == SENSOR_POSITION_REAR2 && ois->af_pos_tele != position_changed) {
		/* Tele af position value */
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR2_AF, (u8)position_changed);
		ois->af_pos_tele = position_changed;
	}
#elif !defined(USE_TELE2_OIS_AF_COMMON_INTERFACE) && defined(CAMERA_3RD_OIS)
	else if (module->position == SENSOR_POSITION_REAR4 && ois->af_pos_tele2 != position_changed) {
		/* Tele af position value */
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR3_AF, (u8)position_changed);
		ois->af_pos_tele2 = position_changed;
	}
#endif
#endif
p_err:
	return ret;
}

int is_vendor_ois_self_test(struct is_core *core)
{
	u8 val = 0;
	u8 reg_val = 0, x = 0, y = 0, z = 0;
	u16 x_gyro_log = 0, y_gyro_log = 0, z_gyro_log = 0;
	int retries = 30;
	struct ois_mcu_dev *mcu = NULL;

	info_mcu("%s : E\n", __func__);

	mcu = core->mcu;

	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_CAL, 0x08);

	do {
		val = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_CAL);
		 msleep(50);
		if (--retries < 0) {
			err("Read register failed!!!!, data = 0x%04x\n", val);
			break;
		}
	} while (val);

	val = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_RESULT);

	/* Gyro selfTest result */
	reg_val = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_VAL_X);
	x = reg_val;
	reg_val = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_LOG_X);
	x_gyro_log = (reg_val << 8) | x;

	reg_val = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_VAL_Y);
	y = reg_val;
	reg_val = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_LOG_Y);
	y_gyro_log = (reg_val << 8) | y;

	reg_val = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_VAL_Z);
	z = reg_val;
	reg_val = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_LOG_Z);
	z_gyro_log = (reg_val << 8) | z;

	info_mcu("%s(GSTLOG0=%d, GSTLOG1=%d, GSTLOG2=%d)\n", __func__, x_gyro_log, y_gyro_log, z_gyro_log);

	info_mcu("%s(%d) : X\n", __func__, val);
	return (int)val;
}

#if defined(USE_TELE_OIS_AF_COMMON_INTERFACE) || defined(USE_TELE2_OIS_AF_COMMON_INTERFACE)
int is_vendor_ois_af_move_lens(struct is_core *core)
{
	struct ois_mcu_dev *mcu = NULL;

	mcu = core->mcu;

	info_mcu("%s : E\n", __func__);

	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CTRL_AF, MCU_AF_MODE_ACTIVE);
#if defined(USE_TELE_OIS_AF_COMMON_INTERFACE)
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_POS1_REAR2_AF, 0x80);
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_POS2_REAR2_AF, 0x00);
#elif defined(USE_TELE2_OIS_AF_COMMON_INTERFACE)
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_POS1_REAR3_AF, 0x80);
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_POS2_REAR3_AF, 0x00);
#endif

	info_mcu("%s : X\n", __func__);

	return 0;
}
#endif


void is_vendor_ois_mgless(struct is_core *core)
{
	struct ois_mcu_dev *mcu = NULL;
	u8 val = 0;
	int module_num = 1, i = 0;
	struct is_ois_info *ois_pinfo = NULL;

	is_ois_get_phone_version(&ois_pinfo);
#ifdef CAMERA_2ND_OIS
	module_num = 2;
#endif
#ifdef CAMERA_3RD_OIS
	module_num = 3;
#endif

	info_mcu(" - E\n");

	mcu = core->mcu;
	if (!mcu) {
		err_mcu("mcu is null\n");
		return;
	}
#if defined(OIS_MGLESS)
	val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MGLESS_KEY);
#else
	val = 0;
#endif

	for (i = 0; i < module_num * 2; i++)
		ois_pinfo->mgless[i] = (val >> i) & 0x1;
}

s16 is_vendor_ois_get_reg_s16(void __iomem *base, int cmd0, int cmd1)
{
	s16 reg_value = 0;
	u8 tmp_value[2] = {0, };

	tmp_value[0] = is_mcu_get_reg_u8(base, cmd0);
	tmp_value[1] = is_mcu_get_reg_u8(base, cmd1);

	reg_value = (tmp_value[1] << 8) | tmp_value[0];

	return reg_value;
}

bool is_vendor_ois_sine_wavecheck_all(struct is_core *core,
					int *param, int *sinx, int *siny, int *result, int *sinxy2)
{
	u8 val = 0;
	int retries = 10;
	int sinx_count[3] = {0, };
	int siny_count[3] = {0, };
	int sinxy2_count[3] = {0, };
	int module_num = 1, i = 0;
	int cmd_start[3] = {OIS_CMD_REAR_SINX_COUNT1, OIS_CMD_REAR2_SINX_COUNT1, OIS_CMD_REAR3_SINX_COUNT1};
	int cmd_mgless_start[2] = {OIS_CMD_REAR_SINX2Y2_COUNT1, OIS_CMD_REAR_SINX2Y2_DIFF1};
	int cmd = OIS_CMD_REAR_SINX_COUNT1;
	int cmd_mgless = OIS_CMD_REAR_SINX2Y2_COUNT1;
	bool mgless_x = false, mgless_y = false;
	struct ois_mcu_dev *mcu = NULL;
	struct is_ois_info *ois_pinfo = NULL;
	u8 threshold = 150;
	u8 freq_level = 5;
	u8 amp_level = 42;

	if (param) {
		threshold = (u8)param[0];
		if (param[1] > 0 && param[1] <= 50)
			freq_level = (u8)param[1];
		if (param[2] > 0 && param[2] <= 50)
			amp_level = (u8)param[2];
	}

	is_ois_get_phone_version(&ois_pinfo);
	is_vendor_ois_mgless(core);
#if defined(CAMERA_2ND_OIS)
	module_num = 2;
#endif
#if defined(CAMERA_3RD_OIS)
	module_num = 3;
#endif
	mcu = core->mcu;

	/* OIS SEL (wide: 1, tele: 2, w/t: 3, tele2: 4, all: 7) */
#if defined(CAMERA_3RD_OIS)
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_OIS_SEL, 0x07);
#elif defined(CAMERA_2ND_OIS)
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_OIS_SEL, 0x03);
#else
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_OIS_SEL, 0x01);
#endif

	/* Error threshold level */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_THRESH_ERR_LEV, threshold);
#if defined(CAMERA_2ND_OIS)
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_THRESH_ERR_LEV_M2, threshold);
#endif
#if defined(CAMERA_3RD_OIS)
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_THRESH_ERR_LEV_M3, threshold);
#endif

	/* count value for error judgement level */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_ERR_VAL_CNT, 0x00);

	/* frequency level for measurement */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_FREQ_LEV, freq_level);

	/* amplitude level for measurement */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_AMPLI_LEV, amp_level);

	/* dummy pulse setting */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_DUM_PULSE, 0x03);

	/* vyvle level for measurement */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_VYVLE_LEV, 0x02);

	/* start sine wave check operation */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START_WAVE_CHECK, 0x01);

	retries = 22;
	do {
		val = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START_WAVE_CHECK);
		msleep(100);
		if (--retries < 0) {
			err("sine wave operation fail, val = 0x%02x.\n", val);
			break;
		}
	} while (val);

	*result = (int)is_vendor_ois_get_reg_s16(mcu->regs[OM_REG_CORE], OIS_CMD_MCERR_W, OIS_CMD_MCERR_W2);

	for (i = 0; i < module_num; i++) {
		cmd = cmd_start[i];
		sinx_count[i] = (int)is_vendor_ois_get_reg_s16(mcu->regs[OM_REG_CORE], cmd, cmd + 1);
		cmd += 2;
		siny_count[i] = (int)is_vendor_ois_get_reg_s16(mcu->regs[OM_REG_CORE], cmd, cmd + 1);
		cmd += 2;
		sinx[i] = (int)is_vendor_ois_get_reg_s16(mcu->regs[OM_REG_CORE], cmd, cmd + 1);
		cmd += 2;
		siny[i] = (int)is_vendor_ois_get_reg_s16(mcu->regs[OM_REG_CORE], cmd, cmd + 1);

		mgless_x = ois_pinfo->mgless[2 * i] & 0x1;
		mgless_y = ois_pinfo->mgless[2 * i + 1] & 0x1;

		if (IS_ENABLED(OIS_MGLESS) && (mgless_x || mgless_y)) {
			if (i > 1) {
				warning_mcu("%s module-%d does not yet support mlgess autotest\n", __func__, i);
				continue;
			}
			cmd_mgless = cmd_mgless_start[0];
			sinxy2_count[i] = (int)is_vendor_ois_get_reg_s16(mcu->regs[OM_REG_CORE], cmd_mgless, cmd_mgless + 1);
			cmd_mgless = cmd_mgless_start[1];
			sinxy2[i] = (int)is_vendor_ois_get_reg_s16(mcu->regs[OM_REG_CORE], cmd_mgless, cmd_mgless + 1);
			info_mcu("%s [module%d] threshold = %d, sinx = %d, siny = %d, sinxy2 = %d, sinx_count = %d, syny_count = %d, synxy2_count = %d\n",
				__func__, i, threshold, sinx[i], siny[i], sinxy2[i], sinx_count[i], siny_count[i], sinxy2_count[i]);
		} else
			info_mcu("%s [module%d] threshold = %d, sinx = %d, siny = %d, sinx_count = %d, syny_count = %d\n",
				__func__, i, threshold, sinx[i], siny[i], sinx_count[i], siny_count[i]);
	}

	if (*result == 0x0)
		return true;
	else
		return false;
}

bool is_vendor_ois_auto_test_all(struct is_core *core,
				int *param, bool *x_result, bool *y_result, int *sin_x, int *sin_y,
				bool *xy2_result, int *sin_xy2)
{
	int result = 0;
	int shift_result = 0;
	bool value = false;
	int i = 0;
	int module_num = 1;
	bool mgless_x = false, mgless_y = false;
	struct is_ois_info *ois_pinfo = NULL;
	int mgless_err_sbit = 12;

	is_ois_get_phone_version(&ois_pinfo);
#if defined(CAMERA_2ND_OIS)
	module_num = 2;
#endif
#if defined(CAMERA_3RD_OIS)
	module_num = 3;
#endif
	info_mcu("%s : E\n", __func__);

#ifdef CONFIG_AF_HOST_CONTROL
#if defined(CAMERA_2ND_OIS)
#ifdef USE_TELE_OIS_AF_COMMON_INTERFACE
	is_vendor_ois_af_move_lens(core);
#else
	is_af_move_lens(core, SENSOR_POSITION_REAR2);
#endif
	msleep(100);
#endif
#if defined(CAMERA_3RD_OIS)
#ifdef USE_TELE2_OIS_AF_COMMON_INTERFACE
	is_vendor_ois_af_move_lens(core);
#else
	is_af_move_lens(core, SENSOR_POSITION_REAR4);
#endif
	msleep(100);
#endif
	is_af_move_lens(core, SENSOR_POSITION_REAR);
	msleep(100);
#endif /* CONFIG_AF_HOST_CONTROL */

	value = is_vendor_ois_sine_wavecheck_all(core, param, sin_x, sin_y, &result, sin_xy2);

	for (i = 0; i < module_num; i++) {
		if (sin_x[i] == -1 && sin_y[i] == -1) {
			err_mcu("%d-th OIS device is not prepared.", i);
			x_result[i] = false;
			y_result[i] = false;
			xy2_result[i] = false;

			return false;
		}
	}
	if (value == true) {
		for (i = 0; i < module_num; i++) {
			x_result[i] = true;
			y_result[i] = true;
			xy2_result[i] = true;
		}
		return true;
	} else {
		info_mcu("OIS autotest is failed result = 0x%04x\n", result);
		shift_result = result;
		for (i = 0; i < module_num; i++) {
			x_result[i] = ((result >> (4 * i)) & 0x1) ? false : true;
			y_result[i] = ((result >> (4 * i)) & 0x2) ? false : true;
			mgless_x = ois_pinfo->mgless[2 * i] & 0x1;
			mgless_y = ois_pinfo->mgless[2 * i + 1] & 0x1;
			if (mgless_x || mgless_y)
				xy2_result[i] = ((result >> mgless_err_sbit) & 0x1) ? false : true;
		}
		return false;
	}
}

bool is_vendor_ois_adv_sine_wavecheck_all(struct is_core *core,
					int *param, int *sinx, int *siny, int *result, int *sinxy2)
{
	u8 val = 0;
	int retries = 10;
	int module_num = 1, i = 0;
	int cmd_start[3] = {OIS_CMD_REAR_SINX_COUNT1, OIS_CMD_REAR2_SINX_COUNT1, OIS_CMD_REAR3_SINX_COUNT1};
	int cmd_mgless_start[2] = {OIS_CMD_REAR_SINX2Y2_COUNT1, OIS_CMD_REAR_SINX2Y2_DIFF1};
	int cmd = OIS_CMD_REAR_SINX_COUNT1;
	int cmd_mgless = OIS_CMD_REAR_SINX2Y2_COUNT1;
	bool mgless_x = false, mgless_y = false;
	struct ois_mcu_dev *mcu = NULL;
	struct is_ois_info *ois_pinfo = NULL;
	u8 threshold = 150;
	u8 freq_level[3] = {3, 7, 11};
	u8 amp_level[3] = {6, 3, 5};

	if (param) {
		threshold = (u8)param[0];
		for (i = 0; i < 3; i++) {
			if (param[i + 1] > 0 && param[i + 1] <= 50)
				freq_level[i] = (u8)param[i + 1];
			if (param[i + 4] > 0 && param[i + 4] <= 50)
				amp_level[i] = (u8)param[i + 4];
		}
	}

	is_ois_get_phone_version(&ois_pinfo);
	is_vendor_ois_mgless(core);
#if defined(CAMERA_2ND_OIS)
	module_num = 2;
#endif
#if defined(CAMERA_3RD_OIS)
	module_num = 3;
#endif
	mcu = core->mcu;

	/* OIS SEL (wide: 1, tele: 2, w/t: 3, tele2: 4, all: 7) */
#if defined(CAMERA_3RD_OIS)
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_OIS_SEL, 0x07);
#elif defined(CAMERA_2ND_OIS)
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_OIS_SEL, 0x03);
#else
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_OIS_SEL, 0x01);
#endif

	/* Error threshold level */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_THRESH_ERR_LEV, (u8)threshold);
#if defined(CAMERA_2ND_OIS)
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_THRESH_ERR_LEV_M2, (u8)threshold);
#endif
#if defined(CAMERA_3RD_OIS)
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_THRESH_ERR_LEV_M3, (u8)threshold);
#endif

	/* count value for error judgement level */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_ERR_VAL_CNT, 0x00);

	/* dummy pulse setting */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_DUM_PULSE, 0x03);

	/* vyvle level for measurement */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_VYVLE_LEV, 0x03);

	/* frequency level for measurement */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_ADV_AUTOTEST_FREQ_FIRST, freq_level[0]);
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_ADV_AUTOTEST_FREQ_SECOND, freq_level[1]);
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_ADV_AUTOTEST_FREQ_THIRD, freq_level[2]);

	/* amplitude level for measurement */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_ADV_AUTOTEST_AMP_FIRST, amp_level[0]);
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_ADV_AUTOTEST_AMP_SECOND, amp_level[1]);
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_ADV_AUTOTEST_AMP_THIRD, amp_level[2]);

	/* start sine wave check operation */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START_WAVE_CHECK, 0x04);

	retries = 220;
	do {
		val = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START_WAVE_CHECK);
		usleep_range(10000, 11000);
		if (--retries < 0) {
			err("sine wave operation fail, val = 0x%02x.\n", val);
			break;
		}
	} while (val);

	*result = (int)is_vendor_ois_get_reg_s16(mcu->regs[OM_REG_CORE], OIS_CMD_MCERR_W, OIS_CMD_MCERR_W2);

	for (i = 0; i < module_num; i++) {
		cmd = cmd_start[i];
		sinx[i * 2] = (int)is_vendor_ois_get_reg_s16(mcu->regs[OM_REG_CORE], cmd, cmd + 1);
		cmd += 2;
		siny[i * 2] = (int)is_vendor_ois_get_reg_s16(mcu->regs[OM_REG_CORE], cmd, cmd + 1);
		cmd += 2;
		sinx[i * 2 + 1] = (int)is_vendor_ois_get_reg_s16(mcu->regs[OM_REG_CORE], cmd, cmd + 1);
		cmd += 2;
		siny[i * 2 + 1] = (int)is_vendor_ois_get_reg_s16(mcu->regs[OM_REG_CORE], cmd, cmd + 1);

		mgless_x = ois_pinfo->mgless[2 * i] & 0x1;
		mgless_y = ois_pinfo->mgless[2 * i + 1] & 0x1;

		if (IS_ENABLED(OIS_MGLESS) && (mgless_x || mgless_y)) {
			if (i > 1) {
				warning_mcu("%s module-%d does not yet support mlgess autotest\n", __func__, i);
				continue;
			}
			cmd_mgless = cmd_mgless_start[0];
			sinxy2[i * 2] = (int)is_vendor_ois_get_reg_s16(mcu->regs[OM_REG_CORE], cmd_mgless, cmd_mgless + 1);
			cmd_mgless = cmd_mgless_start[1];
			sinxy2[i * 2 + 1] = (int)is_vendor_ois_get_reg_s16(mcu->regs[OM_REG_CORE], cmd_mgless, cmd_mgless + 1);
			info_mcu("%s [module%d] threshold = %d, sinx = %d, siny = %d, sinxy2 = %d, sinx_var = %d, syny_var = %d, synxy2_var = %d\n",
				__func__, i, threshold, sinx[i * 2 + 1], siny[i * 2 + 1], sinxy2[i * 2 + 1],
				sinx[i * 2], siny[i * 2], sinxy2[i * 2]);
		} else
			info_mcu("%s [module%d] threshold = %d, sinx = %d, siny = %d, sinx_var = %d, syny_var = %d\n",
				__func__, i, threshold, sinx[i * 2 + 1], siny[i * 2 + 1], sinx[i * 2], siny[i * 2]);
	}

	if (*result == 0x0)
		return true;
	else
		return false;
}

bool is_vendor_ois_adv_auto_test_all(struct is_core *core,
				int *param, bool *x_result, bool *y_result, int *sin_x, int *sin_y,
				bool *xy2_result, int *sin_xy2)
{
	int result = 0;
	int shift_result = 0;
	bool value = false;
	int i = 0;
	int module_num = 1;
	bool mgless_x = false, mgless_y = false;
	struct is_ois_info *ois_pinfo = NULL;
	int mgless_err_sbit = 12;

	is_ois_get_phone_version(&ois_pinfo);
#if defined(CAMERA_2ND_OIS)
	module_num = 2;
#endif
#if defined(CAMERA_3RD_OIS)
	module_num = 3;
#endif
	info_mcu("%s : E\n", __func__);

#ifdef CONFIG_AF_HOST_CONTROL
#if defined(CAMERA_2ND_OIS)
#ifdef USE_TELE_OIS_AF_COMMON_INTERFACE
	is_vendor_ois_af_move_lens(core);
#else
	is_af_move_lens(core, SENSOR_POSITION_REAR2);
#endif
	msleep(100);
#endif
#if defined(CAMERA_3RD_OIS)
#ifdef USE_TELE2_OIS_AF_COMMON_INTERFACE
	is_vendor_ois_af_move_lens(core);
#else
	is_af_move_lens(core, SENSOR_POSITION_REAR4);
#endif
	msleep(100);
#endif
	is_af_move_lens(core, SENSOR_POSITION_REAR);
	msleep(100);
#endif /* CONFIG_AF_HOST_CONTROL */

	value = is_vendor_ois_adv_sine_wavecheck_all(core, param, sin_x, sin_y, &result, sin_xy2);

	for (i = 0; i < module_num; i++) {
		if (sin_x[i] == -1 && sin_y[i] == -1) {
			err_mcu("%d-th OIS device is not prepared.", i);
			x_result[i] = false;
			y_result[i] = false;
			xy2_result[i] = false;
			return false;
		}
	}
	if (value == true) {
		for (i = 0; i < module_num; i++) {
			x_result[i] = true;
			y_result[i] = true;
			xy2_result[i] = true;
		}
		return true;
	} else {
		info_mcu("OIS autotest is failed result = 0x%04x\n", result);
		shift_result = result;
		for (i = 0; i < module_num; i++) {
			x_result[i] = ((result >> (4 * i)) & 0x1) ? false : true;
			y_result[i] = ((result >> (4 * i)) & 0x2) ? false : true;
			mgless_x = ois_pinfo->mgless[2 * i] & 0x1;
			mgless_y = ois_pinfo->mgless[2 * i + 1] & 0x1;
			if (mgless_x || mgless_y)
				xy2_result[i] = ((result >> mgless_err_sbit) & 0x1) ? false : true;
		}
		return false;
	}
}

#if defined(CAMERA_2ND_OIS)
bool is_vendor_ois_sine_wavecheck_rear2(struct is_core *core,
					int threshold, int *sinx, int *siny, int *result,
					int *sinx_2nd, int *siny_2nd)
{
	u8 buf = 0, val = 0;
	int retries = 10;
	int sinx_count = 0, siny_count = 0;
	int sinx_count_2nd = 0, siny_count_2nd = 0;
	u8 u8_sinx_count[2] = {0, }, u8_siny_count[2] = {0, };
	u8 u8_sinx[2] = {0, }, u8_siny[2] = {0, };
	struct ois_mcu_dev *mcu = NULL;

	mcu = core->mcu;

	/* OIS SEL (wide: 1, tele: 2, w/t: 3, tele2: 4, all: 7) */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_OIS_SEL, 0x03);
	/* error threshold level */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_THRESH_ERR_LEV, (u8)threshold);
	/* error threshold level */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_THRESH_ERR_LEV_M2, (u8)threshold);
	/* count value for error judgement level */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_ERR_VAL_CNT, 0x00);
	/* frequency level for measurement */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_FREQ_LEV, 0x05);
	/* amplitude level for measurement */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_AMPLI_LEV, 0x2A);
	/* dummy pulse setting */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_DUM_PULSE, 0x03);
	/* vyvle level for measurement */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_VYVLE_LEV, 0x02);
	/* start sine wave check operation */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START_WAVE_CHECK, 0x01);

	retries = 22;
	do {
		val = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START_WAVE_CHECK);
		msleep(100);
		if (--retries < 0) {
			err("sine wave operation fail.\n");
			break;
		}
	} while (val);

	buf = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MCERR_W);

	*result = (int)buf;

	u8_sinx_count[0] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR_SINX_COUNT1);
	u8_sinx_count[1] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR_SINX_COUNT2);
	sinx_count = (u8_sinx_count[1] << 8) | u8_sinx_count[0];
	if (sinx_count > 0x7FFF) {
		sinx_count = -((sinx_count ^ 0xFFFF) + 1);
	}
	u8_siny_count[0] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR_SINY_COUNT1);
	u8_siny_count[1] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR_SINY_COUNT2);
	siny_count = (u8_siny_count[1] << 8) | u8_siny_count[0];
	if (siny_count > 0x7FFF) {
		siny_count = -((siny_count ^ 0xFFFF) + 1);
	}
	u8_sinx[0] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR_SINX_DIFF1);
	u8_sinx[1] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR_SINX_DIFF2);
	*sinx = (u8_sinx[1] << 8) | u8_sinx[0];
	if (*sinx > 0x7FFF) {
		*sinx = -((*sinx ^ 0xFFFF) + 1);
	}
	u8_siny[0] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR_SINY_DIFF1);
	u8_siny[1] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR_SINY_DIFF2);
	*siny = (u8_siny[1] << 8) | u8_siny[0];
	if (*siny > 0x7FFF) {
		*siny = -((*siny ^ 0xFFFF) + 1);
	}

	u8_sinx_count[0] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR2_SINX_COUNT1);
	u8_sinx_count[1] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR2_SINX_COUNT2);
	sinx_count_2nd = (u8_sinx_count[1] << 8) | u8_sinx_count[0];
	if (sinx_count_2nd > 0x7FFF) {
		sinx_count_2nd = -((sinx_count_2nd ^ 0xFFFF) + 1);
	}
	u8_siny_count[0] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR2_SINY_COUNT1);
	u8_siny_count[1] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR2_SINY_COUNT2);
	siny_count_2nd = (u8_siny_count[1] << 8) | u8_siny_count[0];
	if (siny_count_2nd > 0x7FFF) {
		siny_count_2nd = -((siny_count_2nd ^ 0xFFFF) + 1);
	}
	u8_sinx[0] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR2_SINX_DIFF1);
	u8_sinx[1] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR2_SINX_DIFF2);
	*sinx_2nd = (u8_sinx[1] << 8) | u8_sinx[0];
	if (*sinx_2nd > 0x7FFF) {
		*sinx_2nd = -((*sinx_2nd ^ 0xFFFF) + 1);
	}
	u8_siny[0] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR2_SINY_DIFF1);
	u8_siny[1] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_REAR2_SINY_DIFF2);
	*siny_2nd = (u8_siny[1] << 8) | u8_siny[0];
	if (*siny_2nd > 0x7FFF) {
		*siny_2nd = -((*siny_2nd ^ 0xFFFF) + 1);
	}

	info_mcu("threshold = %d, sinx = %d, siny = %d, sinx_count = %d, syny_count = %d\n",
		threshold, *sinx, *siny, sinx_count, siny_count);

	info_mcu("threshold = %d, sinx_2nd = %d, siny_2nd = %d, sinx_count_2nd = %d, syny_count_2nd = %d\n",
		threshold, *sinx_2nd, *siny_2nd, sinx_count_2nd, siny_count_2nd);

	if (buf == 0x0) {
		return true;
	} else {
		return false;
	}
}

bool is_vendor_ois_auto_test_rear2(struct is_core *core,
					int threshold, bool *x_result, bool *y_result, int *sin_x, int *sin_y,
					bool *x_result_2nd, bool *y_result_2nd, int *sin_x_2nd, int *sin_y_2nd)
{
	int result = 0;
	bool value = false;

#ifdef CONFIG_AF_HOST_CONTROL
#if defined(CAMERA_2ND_OIS)
#ifdef USE_TELE_OIS_AF_COMMON_INTERFACE
	is_vendor_ois_af_move_lens(core);
#else
	is_af_move_lens(core, SENSOR_POSITION_REAR2);
#endif
	msleep(100);
#endif
#if defined(CAMERA_3RD_OIS)
#ifdef USE_TELE2_OIS_AF_COMMON_INTERFACE
	is_vendor_ois_af_move_lens(core);
#else
	is_af_move_lens(core, SENSOR_POSITION_REAR4);
#endif
	msleep(100);
#endif
	is_af_move_lens(core, SENSOR_POSITION_REAR);
	msleep(100);
#endif

	value = is_vendor_ois_sine_wavecheck_rear2(core, threshold, sin_x, sin_y, &result,
				sin_x_2nd, sin_y_2nd);

	if (*sin_x == -1 && *sin_y == -1) {
		err("OIS device is not prepared.");
		*x_result = false;
		*y_result = false;

		return false;
	}

	if (*sin_x_2nd == -1 && *sin_y_2nd == -1) {
		err("OIS 2 device is not prepared.");
		*x_result_2nd = false;
		*y_result_2nd = false;

		return false;
	}

	if (value == true) {
		*x_result = true;
		*y_result = true;
		*x_result_2nd = true;
		*y_result_2nd = true;

		return true;
	} else {
		err("OIS autotest_2nd is failed result (0x0051) = 0x%x\n", result);
		if ((result & 0x03) == 0x00) {
			*x_result = true;
			*y_result = true;
		} else if ((result & 0x03) == 0x01) {
			*x_result = false;
			*y_result = true;
		} else if ((result & 0x03) == 0x02) {
			*x_result = true;
			*y_result = false;
		} else {
			*x_result = false;
			*y_result = false;
		}

		if ((result & 0x30) == 0x00) {
			*x_result_2nd = true;
			*y_result_2nd = true;
		} else if ((result & 0x30) == 0x10) {
			*x_result_2nd = false;
			*y_result_2nd = true;
		} else if ((result & 0x30) == 0x20) {
			*x_result_2nd = true;
			*y_result_2nd = false;
		} else {
			*x_result_2nd = false;
			*y_result_2nd = false;
		}

		return false;
	}
}
#endif

bool is_vendor_ois_run_ringing_test(struct is_core *core,
				int *param, int *result, int module_position)
{
	u8 val = 0;
	int retries = 10;
	int result_num = 10, module_id = 0, i = 0;
	int cmd = OIS_CMD_MCRPOS_ST_X;
	bool mgless_x = false, mgless_y = false;
	struct ois_mcu_dev *mcu = NULL;
	struct is_ois_info *ois_pinfo = NULL;
	u8 threshold = 20;
	u8 mcrpos_param[4] = {0, 0, 50, 50};
	char tmp_buffer[100] = {0, };
	int buf_offset = 0;

	if (param) {
		threshold = (u8)param[0];
		for (i = 0; i < 4; i++) {
			mcrpos_param[i] = (u8)param[i + 1];
			if (mcrpos_param[i] > 100)
				mcrpos_param[i] = 100;
		}
	}

	is_ois_get_phone_version(&ois_pinfo);
	is_vendor_ois_mgless(core);

	mcu = core->mcu;

	if (module_position == SENSOR_POSITION_REAR)
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_OIS_SEL, 0x01);
	else if (module_position == SENSOR_POSITION_REAR2) {
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_OIS_SEL, 0x02);
		module_id = 1;
	} else if (module_position == SENSOR_POSITION_REAR4) {
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_OIS_SEL, 0x04);
		module_id = 2;
	} else {
		err("unsupported module position %d", module_position);
		return false;
	}

	/* Threshold level */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MCRTH, (u8)threshold);

	/* start position x, y, target position x, y */
	cmd = OIS_CMD_MCRPOS_ST_X;
	for (i = 0; i < 4; i++)
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], cmd + i, mcrpos_param[i]);

	/* start ringing test */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START_WAVE_CHECK, 0x02);

	/* timeout 5 sec */
	retries = 500;
	do {
		val = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START_WAVE_CHECK);
		usleep_range(10000, 11000);
		if (--retries < 0) {
			err("sine wave operation fail, val = 0x%02x.\n", val);
			break;
		}
	} while (val);

	if (ois_pinfo) {
		mgless_x = ois_pinfo->mgless[module_id * 2];
		mgless_y = ois_pinfo->mgless[module_id * 2 + 1];
		if (mgless_x || mgless_y)
			result_num = 15;
	}

	cmd = OIS_CMD_MCR_RES1;
	for (i = 0; i < result_num; i++) {
		result[i] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], cmd + i);
		if (i < result_num - 1)
			buf_offset += sprintf(tmp_buffer + buf_offset, "%d,", result[i]);
		else
			buf_offset += sprintf(tmp_buffer + buf_offset, "%d", result[i]);
	}
	info_mcu("%s : result = %s\n", __func__, tmp_buffer);

	if (val == 0x0)
		return true;
	else
		return false;
}

bool is_vendor_ois_ringing_test(struct is_core *core,
				int *param, int *result, int module_position)
{
	info_mcu("%s : E\n", __func__);

#ifdef CONFIG_AF_HOST_CONTROL
	if (module_position == SENSOR_POSITION_REAR)
		is_af_move_lens(core, SENSOR_POSITION_REAR);
	else if (module_position == SENSOR_POSITION_REAR2)
#ifdef USE_TELE_OIS_AF_COMMON_INTERFACE
		is_vendor_ois_af_move_lens(core);
#else
		is_af_move_lens(core, SENSOR_POSITION_REAR2);
#endif
	else if (module_position == SENSOR_POSITION_REAR4)
#ifdef USE_TELE2_OIS_AF_COMMON_INTERFACE
		is_vendor_ois_af_move_lens(core);
#else
		is_af_move_lens(core, SENSOR_POSITION_REAR4);
#endif

	msleep(100);
#endif /* CONFIG_AF_HOST_CONTROL */

	return is_vendor_ois_run_ringing_test(core, param, result, module_position);
}

void is_vendor_ois_enable(struct is_core *core)
{
	struct ois_mcu_dev *mcu = NULL;

	mcu = core->mcu;

	info_mcu("%s : E\n", __func__);

	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x00);

	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);

	info_mcu("%s : X\n", __func__);
}

int is_vendor_ois_disable(struct v4l2_subdev *subdev)
{
	struct ois_mcu_dev *mcu = NULL;

	info_mcu("%s : E\n", __func__);

	mcu = (struct ois_mcu_dev*)v4l2_get_subdevdata(subdev);
	if(!mcu) {
		err("%s, mcu subdev is NULL", __func__);
		return -EINVAL;
	}

	if (mcu->ois_hw_check) {
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x00);
		usleep_range(2000, 2100);

		mcu->ois_fadeupdown = false;
		mcu->ois_hw_check = false;

		/* off all ois */
		mcu->ois_wide_init = false;
		mcu->ois_tele_init = false;
		mcu->ois_tele2_init = false;

		info_mcu("%s ois stop.X\n", __func__);
	}

	info_mcu("%s : X\n", __func__);

	return 0;
}

void is_vendor_ois_get_hall_position(struct is_core *core, u16 *targetPos, u16 *hallPos)
{
	struct ois_mcu_dev *mcu = NULL;
	u8 pos_temp[2] = {0, };
	u16 pos = 0;
	u8 ois_start_status = 0x0;

	mcu = core->mcu;

	info_mcu("%s : E\n", __func__);

	/* set centering mode */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x05);

	/* enable position data read */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_FWINFO_CTRL, 0x01);

	ois_start_status = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START);
	if (ois_start_status != 0x1)
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x01);
	else
		info_mcu("%s OIS has already started\n", __func__);

	msleep(150);

	pos_temp[0] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_TARGET_POS_REAR_X);
	pos_temp[1] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_TARGET_POS_REAR_X2);
	pos = (pos_temp[1] << 8) | pos_temp[0];
	targetPos[0] = pos;

	pos_temp[0] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_TARGET_POS_REAR_Y);
	pos_temp[1] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_TARGET_POS_REAR_Y2);
	pos = (pos_temp[1] << 8) | pos_temp[0];
	targetPos[1] = pos;

	pos_temp[0] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_HALL_POS_REAR_X);
	pos_temp[1] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_HALL_POS_REAR_X2);
	pos = (pos_temp[1] << 8) | pos_temp[0];
	hallPos[0] = pos;

	pos_temp[0] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_HALL_POS_REAR_Y);
	pos_temp[1] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_HALL_POS_REAR_Y2);
	pos = (pos_temp[1] << 8) | pos_temp[0];
	hallPos[1] = pos;

	info_mcu("%s : wide pos = 0x%04x, 0x%04x, 0x%04x, 0x%04x\n", __func__, targetPos[0], targetPos[1], hallPos[0], hallPos[1]);

#if defined(CAMERA_2ND_OIS)
	pos_temp[0] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_TARGET_POS_REAR2_X);
	pos_temp[1] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_TARGET_POS_REAR2_X2);
	pos = (pos_temp[1] << 8) | pos_temp[0];
	targetPos[2] = pos;

	pos_temp[0] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_TARGET_POS_REAR2_Y);
	pos_temp[1] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_TARGET_POS_REAR2_Y2);
	pos = (pos_temp[1] << 8) | pos_temp[0];
	targetPos[3] = pos;

	pos_temp[0] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_HALL_POS_REAR2_X);
	pos_temp[1] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_HALL_POS_REAR2_X2);
	pos = (pos_temp[1] << 8) | pos_temp[0];
	hallPos[2] = pos;

	pos_temp[0] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_HALL_POS_REAR2_Y);
	pos_temp[1] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_HALL_POS_REAR2_Y2);
	pos = (pos_temp[1] << 8) | pos_temp[0];
	hallPos[3] = pos;

	info_mcu("%s : tele pos = 0x%04x, 0x%04x, 0x%04x, 0x%04x\n", __func__, targetPos[2], targetPos[3], hallPos[2], hallPos[3]);
#endif
#if defined(CAMERA_3RD_OIS)
	pos_temp[0] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_TARGET_POS_REAR3_X);
	pos_temp[1] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_TARGET_POS_REAR3_X2);
	pos = (pos_temp[1] << 8) | pos_temp[0];
	targetPos[4] = pos;

	pos_temp[0] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_TARGET_POS_REAR3_Y);
	pos_temp[1] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_TARGET_POS_REAR3_Y2);
	pos = (pos_temp[1] << 8) | pos_temp[0];
	targetPos[5] = pos;

	pos_temp[0] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_HALL_POS_REAR3_X);
	pos_temp[1] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_HALL_POS_REAR3_X2);
	pos = (pos_temp[1] << 8) | pos_temp[0];
	hallPos[4] = pos;

	pos_temp[0] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_HALL_POS_REAR3_Y);
	pos_temp[1] = is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_HALL_POS_REAR3_Y2);
	pos = (pos_temp[1] << 8) | pos_temp[0];
	hallPos[5] = pos;

	info_mcu("%s : tele2 pos = 0x%04x, 0x%04x, 0x%04x, 0x%04x\n", __func__, targetPos[4], targetPos[5], hallPos[4], hallPos[5]);
#endif

	/* disable position data read */
	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_FWINFO_CTRL, 0x00);

	info_mcu("%s : X\n", __func__);
}

bool is_vendor_ois_offset_test(struct is_core *core, long *raw_data_x, long *raw_data_y, long *raw_data_z)
{
	int i = 0;
	u8 val = 0, x = 0, y = 0, z = 0;
	int x_sum = 0, y_sum = 0, z_sum = 0, sum = 0;
	int retries = 0, avg_count = 30;
	bool result = false;
	int scale_factor = OIS_GYRO_SCALE_FACTOR;
	struct ois_mcu_dev *mcu = NULL;

	mcu = core->mcu;

	info_mcu("%s : E\n", __func__);

	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_CAL, 0x01);

	retries = avg_count;
	do {
		val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_CAL);
		 msleep(50);
		if (--retries < 0) {
			err("Read register failed!!!!, data = 0x%04x\n", val);
			break;
		}
	} while (val);

	/* Gyro result check */
	val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_RESULT);

	if ((val & 0x63) == 0x0) {
		info_mcu("[%s] Gyro result check success. Result is OK. gyro value = 0x%02x", __func__, val);
		result = true;
	} else {
		info_mcu("[%s] Gyro result check fail. Result is NG. gyro value = 0x%02x", __func__, val);
		result = false;
	}

	sum = 0;
	retries = avg_count;
	for (i = 0; i < retries; retries--) {
		val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_RAW_DEBUG_X1);
		x = val;
		val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_RAW_DEBUG_X2);
		x_sum = (val << 8) | x;
		if (x_sum > 0x7FFF) {
			x_sum = -((x_sum ^ 0xFFFF) + 1);
		}
		sum += x_sum;
	}
	sum = sum * 10 / avg_count;
	*raw_data_x = sum * 1000 / scale_factor / 10;

	sum = 0;
	retries = avg_count;
	for (i = 0; i < retries; retries--) {
		val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_RAW_DEBUG_Y1);
		y = val;
		val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_RAW_DEBUG_Y2);
		y_sum = (val << 8) | y;
		if (y_sum > 0x7FFF) {
			y_sum = -((y_sum ^ 0xFFFF) + 1);
		}
		sum += y_sum;
	}
	sum = sum * 10 / avg_count;
	*raw_data_y = sum * 1000 / scale_factor / 10;

	sum = 0;
	retries = avg_count;
	for (i = 0; i < retries; retries--) {
		val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_RAW_DEBUG_Z1);
		z = val;
		val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_RAW_DEBUG_Z2);
		z_sum = (val << 8) | z;
		if (z_sum > 0x7FFF) {
			z_sum = -((z_sum ^ 0xFFFF) + 1);
		}
		sum += z_sum;
	}
	sum = sum * 10 / avg_count;
	*raw_data_z = sum * 1000 / scale_factor / 10;

	//is_mcu_fw_version(core); // TEMP_2020
	info_mcu("%s : X raw_x = %ld, raw_y = %ld, raw_z = %ld\n", __func__, *raw_data_x, *raw_data_y, *raw_data_z);

	return result;
}

void is_vendor_ois_get_offset_data(struct is_core *core, long *raw_data_x, long *raw_data_y, long *raw_data_z)
{
	u8 val = 0;
	int retries = 0, avg_count = 40;
	struct ois_mcu_dev *mcu = NULL;

	mcu = core->mcu;

	info_mcu("%s : E\n", __func__);

	/* check ois status */
	retries = avg_count;
	do {
		val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_STATUS);
		msleep(50);
		if (--retries < 0) {
			err_mcu("%s Read status failed!!!!, data = 0x%04x\n", __func__, val);
			break;
		}
	} while (val != 0x01);

	is_vendor_ois_get_efs_data(mcu, raw_data_x, raw_data_y, raw_data_z);

	return;
}

void is_vendor_ois_gyro_sleep(struct is_core *core)
{
	u8 val = 0;
	int retries = 20;
	struct ois_mcu_dev *mcu = NULL;

	mcu = core->mcu;

	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x00);

	do {
		val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_STATUS);

		if (val == 0x01 || val == 0x13)
			break;

		usleep_range(1000, 1100);
	} while (--retries > 0);

	if (retries <= 0) {
		err("Read register failed!!!!, data = 0x%04x\n", val);
	}

	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_SLEEP, 0x03);
	usleep_range(1000, 1100);

	return;
}

void is_vendor_ois_exif_data(struct is_core *core)
{
	u8 error_reg[2], status_reg;
	u16 error_sum;
	struct ois_mcu_dev *mcu = NULL;
	 struct is_ois_exif *ois_exif_data = NULL;

	mcu = core->mcu;

	is_ois_get_exif_data(&ois_exif_data);

	error_reg[0] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_RESULT);
	error_reg[1] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CHECKSUM);

	error_sum = (error_reg[1] << 8) | error_reg[0];

	status_reg = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_STATUS);

	ois_exif_data->error_data = error_sum;
	ois_exif_data->status_data = status_reg;

	return;
}

u8 is_vendor_ois_read_status(struct is_core *core)
{
	u8 status = 0;
	struct ois_mcu_dev *mcu = NULL;

	mcu = core->mcu;

	status = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_READ_STATUS);

	return status;
}

u8 is_vendor_ois_read_cal_checksum(struct is_core *core)
{
	u8 status = 0;
	struct ois_mcu_dev *mcu = NULL;

	mcu = core->mcu;

	status = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CHECKSUM);

	return status;
}

int is_vendor_ois_set_coef(struct v4l2_subdev *subdev, u8 coef)
{
	int ret = 0;
	struct is_ois *ois = NULL;
	struct ois_mcu_dev *mcu = NULL;
	struct is_mcu *is_mcu = NULL;

	WARN_ON(!subdev);

	is_mcu = (struct is_mcu *)v4l2_get_subdev_hostdata(subdev);
	if (!is_mcu) {
		err("%s, is_mcu is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	mcu = (struct ois_mcu_dev *)v4l2_get_subdevdata(subdev);
	if (!mcu) {
		err("%s, mcu is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	if (!mcu->ois_wide_init
#if defined(CAMERA_2ND_OIS)
		&& !mcu->ois_tele_init
#endif
#if defined(CAMERA_3RD_OIS)
		&& !mcu->ois_tele2_init
#endif
	)
		return 0;

	ois = is_mcu->ois;

	if (ois->pre_coef == coef)
		return ret;

	dbg_ois("%s %d\n", __func__, coef);

	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_SET_COEF, coef);

	ois->pre_coef = coef;

	return ret;
}

void is_vendor_ois_set_center_shift(struct v4l2_subdev *subdev, int16_t *shiftValue)
{
	int i = 0;
	int j = 0;
	u8 data[2];
	struct ois_mcu_dev *mcu = NULL;

	WARN_ON(!subdev);

	mcu = (struct ois_mcu_dev *)v4l2_get_subdevdata(subdev);
	if (!mcu) {
		err("%s, mcu is NULL", __func__);
		return;
	}

	info_mcu("%s wide x = %hd, wide y = %hd, tele x = %hd, tele y = %hd, tele2 x = %hd, tele2 y = %hd",
		__func__, shiftValue[0], shiftValue[1], shiftValue[2], shiftValue[3], shiftValue[4], shiftValue[5]);

	for (i = 0; i < 6; i++) {
		data[0] = shiftValue[i] & 0xFF;
		data[1] = (shiftValue[i] >> 8) & 0xFF;
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE],
			OIS_CMD_XCOEF_M1_1 + j++, data[0]);
		is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE],
			OIS_CMD_XCOEF_M1_1 + j++, data[1]);
	}
}

int is_vendor_ois_set_centering(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_ois *ois = NULL;
	struct ois_mcu_dev *mcu = NULL;
	struct is_mcu *is_mcu = NULL;

	WARN_ON(!subdev);

	mcu = (struct ois_mcu_dev *)v4l2_get_subdevdata(subdev);
	if(!mcu) {
		err("%s, mcu is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	is_mcu = (struct is_mcu *)v4l2_get_subdev_hostdata(subdev);
	if(!is_mcu) {
		err("%s, is_mcu is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	ois = is_mcu->ois;

	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE, 0x05);

	ois->pre_ois_mode = OPTICAL_STABILIZATION_MODE_CENTERING;

	return ret;
}

u8 is_vendor_ois_read_mode(struct v4l2_subdev *subdev)
{
	int ret = 0;
	u8 mode = OPTICAL_STABILIZATION_MODE_OFF;
	struct ois_mcu_dev *mcu = NULL;
	struct is_mcu *is_mcu = NULL;

	mcu = (struct ois_mcu_dev *)v4l2_get_subdevdata(subdev);
	if(!mcu) {
		err("%s, mcu is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	is_mcu = (struct is_mcu *)v4l2_get_subdev_hostdata(subdev);
	if(!is_mcu) {
		err("%s, is_mcu is NULL", __func__);
		ret = -EINVAL;
		return ret;
	}

	mode = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_MODE);

	switch(mode) {
		case 0x00:
			mode = OPTICAL_STABILIZATION_MODE_STILL;
			break;
		case 0x01:
			mode = OPTICAL_STABILIZATION_MODE_VIDEO;
			break;
		case 0x05:
			mode = OPTICAL_STABILIZATION_MODE_CENTERING;
			break;
		case 0x13:
			mode = OPTICAL_STABILIZATION_MODE_STILL_ZOOM;
			break;
		case 0x14:
			mode = OPTICAL_STABILIZATION_MODE_VDIS;
			break;
		default:
			dbg_ois("%s: ois_mode value(%d)\n", __func__, mode);
			break;
	}

	return mode;
}

bool is_vendor_ois_gyro_cal(struct is_core *core, long *x_value, long *y_value, long *z_value)
{
	u8 val = 0, x = 0, y = 0, z = 0;
	int retries = 30;
	int scale_factor = OIS_GYRO_SCALE_FACTOR;
	int x_sum = 0, y_sum = 0, z_sum = 0;
	bool result = false;
	struct ois_mcu_dev *mcu = NULL;

	mcu = core->mcu;

	info_mcu("%s : E\n", __func__);

	/* check ois status */
	do {
		val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_STATUS);
		 msleep(20);
		if (--retries < 0) {
			err_mcu("%s Read status failed!!!!, data = 0x%04x\n", __func__, val);
			return false;
		}
	} while (val != 0x01);

	retries = 70;

	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_CAL, 0x01);

	do {
		val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_CAL);
		msleep(15);
		if (--retries < 0) {
			err("Read register failed!!!!, data = 0x%04x\n", val);
			break;
		}
	} while (val);

	/* Gyro result check */
	val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_RESULT);

	if ((val & 0x63) == 0x0) {
		info_mcu("[%s] Written cal is OK. val = 0x%02x.", __func__, val);
		result = true;
	} else {
		info_mcu("[%s] Written cal is NG. val = 0x%02x.", __func__, val);
		result = false;
	}

	val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_RAW_DEBUG_X1);
	x = val;
	val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_RAW_DEBUG_X2);
	x_sum = (val << 8) | x;
	if (x_sum > 0x7FFF) {
		x_sum = -((x_sum ^ 0xFFFF) + 1);
	}

	val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_RAW_DEBUG_Y1);
	y = val;
	val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_RAW_DEBUG_Y2);
	y_sum = (val << 8) | y;
	if (y_sum > 0x7FFF) {
		y_sum = -((y_sum ^ 0xFFFF) + 1);
	}

	val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_RAW_DEBUG_Z1);
	z = val;
	val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_RAW_DEBUG_Z2);
	z_sum = (val << 8) | z;
	if (z_sum > 0x7FFF) {
		z_sum = -((z_sum ^ 0xFFFF) + 1);
	}

	*x_value = x_sum * 1000 / scale_factor;
	*y_value = y_sum * 1000 / scale_factor;
	*z_value = z_sum * 1000 / scale_factor;

	info_mcu("%s X (x = %ld/y = %ld/z = %ld) : result = %d\n", __func__, *x_value, *y_value, *z_value, result);

	return result;
}
bool is_vendor_ois_read_gyro_noise(struct is_core *core, long *x_value, long *y_value)
{
	u8 val = 0, x = 0, y = 0;
	int retries = 30;
	int scale_factor = OIS_GYRO_SCALE_FACTOR;
	int x_sum = 0, y_sum = 0;
	bool result = true;
	struct ois_mcu_dev *mcu = NULL;

	mcu = core->mcu;

	info_mcu("%s : E\n", __func__);

	msleep(500);

	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_START, 0x00);
	usleep_range(1000, 1100);

	/* check ois status */
	do {
		val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_STATUS);
		msleep(20);
		if (--retries < 0) {
			err_mcu("%s Read status failed!!!!, data = 0x%04x\n", __func__, val);
			result = false;
			break;
		}
	} while (val != 0x01);

	is_mcu_set_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_SET_GYRO_NOISE, 0x01);

	msleep(1000);

	val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_READ_GYRO_NOISE_X1);
	x = val;
	val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_READ_GYRO_NOISE_X2);
	x_sum = (val << 8) | x;
	if (x_sum > 0x7FFF) {
		x_sum = -((x_sum ^ 0xFFFF) + 1);
	}

	val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_READ_GYRO_NOISE_Y1);
	y = val;
	val = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_READ_GYRO_NOISE_Y2);
	y_sum = (val << 8) | y;
	if (y_sum > 0x7FFF) {
		y_sum = -((y_sum ^ 0xFFFF) + 1);
	}

	*x_value = x_sum * 1000 / scale_factor;
	*y_value = y_sum * 1000 / scale_factor;

	info_mcu("%s X (x = %ld/y = %ld) : result = %d\n", __func__, *x_value, *y_value, result);

	return result;
}

void is_vendor_ois_check_valid(struct v4l2_subdev *subdev, u8 *value)
{
	struct ois_mcu_dev *mcu = NULL;
	u8 error_reg[2] = {0, };

	mcu = (struct ois_mcu_dev *)v4l2_get_subdevdata(subdev);
	if(!mcu) {
		err("%s, mcu is NULL", __func__);
		return;
	}

	is_vendor_ois_init_factory(subdev);

	error_reg[0] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_GYRO_RESULT);
	error_reg[1] = (u8)is_mcu_get_reg_u8(mcu->regs[OM_REG_CORE], OIS_CMD_CHECKSUM);
	info_mcu("%s error reg value = 0x%02x/0x%02x", __func__, error_reg[0], error_reg[1]);

	*value = error_reg[1];

	return;
}

bool is_vendor_ois_get_active(struct v4l2_subdev *subdev)
{
	struct ois_mcu_dev *mcu = NULL;

	mcu = (struct ois_mcu_dev *)v4l2_get_subdevdata(subdev);
	if(!mcu) {
		err("%s, mcu is NULL", __func__);
		return false;
	}

	return mcu->ois_hw_check;
}

static struct is_ois_ops ois_ops_mcu = {
	.ois_init = is_vendor_ois_init,
	.ois_init_fac = is_vendor_ois_init_factory,
#if defined(CAMERA_3RD_OIS)
	.ois_init_rear2 = is_vendor_ois_init_rear2,
#endif
	.ois_deinit = is_vendor_ois_deinit,
	.ois_set_mode = is_vendor_ois_set_mode,
	.ois_set_mode_fac = is_vendor_ois_set_mode_fac,
	.ois_deinit_fac = is_vendor_ois_deinit_fac,
	.ois_shift_compensation = is_vendor_ois_shift_compensation,
	.ois_self_test = is_vendor_ois_self_test,
	.ois_mgless = is_vendor_ois_mgless,
	.ois_auto_test = is_vendor_ois_auto_test_all,
	.ois_adv_auto_test = is_vendor_ois_adv_auto_test_all,
	.ois_ringing_test = is_vendor_ois_ringing_test,
#if defined(CAMERA_2ND_OIS)
	.ois_auto_test_rear2 = is_vendor_ois_auto_test_rear2,
	.ois_set_power_mode = is_vendor_ois_set_power_mode,
#endif
	.ois_set_dev_ctrl = is_vendor_ois_set_dev_ctrl,
	.ois_check_fw = is_vendor_ois_check_fw,
	.ois_enable = is_vendor_ois_enable,
	.ois_disable = is_vendor_ois_disable,
	.ois_offset_test = is_vendor_ois_offset_test,
	.ois_get_offset_data = is_vendor_ois_get_offset_data,
	.ois_gyro_sleep = is_vendor_ois_gyro_sleep,
	.ois_exif_data = is_vendor_ois_exif_data,
	.ois_read_status = is_vendor_ois_read_status,
	.ois_read_cal_checksum = is_vendor_ois_read_cal_checksum,
	.ois_set_coef = is_vendor_ois_set_coef,
	.ois_set_center = is_vendor_ois_set_centering,
	.ois_read_mode = is_vendor_ois_read_mode,
	.ois_calibration_test = is_vendor_ois_gyro_cal,
	.ois_read_gyro_noise = is_vendor_ois_read_gyro_noise,
	.ois_set_af_active = is_vendor_ois_af_set_active,
	.ois_get_hall_pos = is_vendor_ois_get_hall_position,
	.ois_check_cross_talk = is_vendor_ois_check_cross_talk,
	.ois_check_hall_cal = is_vendor_ois_check_hall_cal,
	.ois_check_valid = is_vendor_ois_check_valid,
#ifdef USE_OIS_HALL_DATA_FOR_VDIS
	.ois_get_hall_data = is_vendor_ois_get_hall_data,
#endif
	.ois_get_active = is_vendor_ois_get_active,
	.ois_read_ext_clock = is_vendor_ois_read_ext_clock,
	.ois_parsing_raw_data = is_vendor_ois_parsing_raw_data,
	.ois_center_shift = is_vendor_ois_set_center_shift,
};

void is_vendor_ois_get_ops(struct is_ois_ops **ois_ops)
{
	*ois_ops = &ois_ops_mcu;
}

// SPDX-License-Identifier: GPL-2.0-or-later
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

#include <linux/i2c.h>
#include <linux/slab.h>
#include <linux/irq.h>
#include <linux/interrupt.h>
#include <linux/delay.h>
#include <linux/version.h>
#include <linux/gpio.h>
#include <linux/clk.h>
#include <linux/regulator/consumer.h>
#include <linux/videodev2.h>
#include <videodev2_exynos_camera.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/platform_device.h>
#include <linux/of_gpio.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-subdev.h>
#include <exynos-is-sensor.h>

#include "is-hw.h"
#include "is-core.h"
#include "is-param.h"
#include "is-device-sensor.h"
#include "is-device-sensor-peri.h"
#include "is-resourcemgr.h"
#include "is-dt.h"
#include "is-cis-jn3.h"
#include "is-cis-jn3-setA-19p2.h"
#include "is-helper-ixc.h"

#define SENSOR_NAME "S5KJN3"

static void sensor_jn3_cis_init_private(struct v4l2_subdev *subdev)
{
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_jn3_private_runtime *priv_runtime;

	priv_runtime = (struct sensor_jn3_private_runtime *)cis->priv_runtime;

	priv_runtime->load_retention = false;
	priv_runtime->is_frame_duration_on = false;
	priv_runtime->need_inactive_retention = false;
}

static int sensor_jn3_cis_init(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;

#if !defined(CONFIG_CAMERA_VENDOR_MCD)
	memset(cis->cis_data, 0, sizeof(cis_shared_data));

	ret = sensor_cis_check_rev(cis);
	if (ret < 0) {
		warn("sensor_jn3_check_rev is fail when cis init");
		return -EINVAL;
	}
#endif

	sensor_jn3_cis_init_private(subdev);

	cis_data->cur_width = cis->sensor_info->max_width;
	cis_data->cur_height = cis->sensor_info->max_height;
	cis_data->low_expo_start = 33000;

	cis_data->sens_config_index_pre = SENSOR_JN3_MODE_MAX;
	cis_data->sens_config_index_cur = 0;
	CALL_CISOPS(cis, cis_data_calculation, subdev, cis_data->sens_config_index_cur);

	return ret;
}

static int sensor_jn3_cis_deinit(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_jn3_private_runtime *priv_runtime = (struct sensor_jn3_private_runtime *)cis->priv_runtime;
	struct sensor_jn3_private_data *priv = (struct sensor_jn3_private_data *)cis->sensor_info->priv;

	if (priv_runtime->load_retention == false) {
		info("%s: need to load retention\n", __func__);
		sensor_jn3_cis_stream_on(subdev);
		sensor_cis_wait_streamon(subdev);
		sensor_jn3_cis_stream_off(subdev);
		sensor_cis_wait_streamoff(subdev);
		info("%s: complete to load retention\n", __func__);
	}

	if (priv_runtime->need_inactive_retention) {
		sensor_cis_set_retention_mode(subdev, SENSOR_RETENTION_INACTIVE);
		return ret;
	}

	if (sensor_jn3_cis_check_register_poll(subdev, priv->verify_retention_ready) == 0)
		info("[%s] retention SRAM CRC check: pass!\n", __func__);
	else
		err("retention SRAM CRC check: fail!");

	return ret;
}

static const struct is_cis_log log_jn3[] = {
	{I2C_READ, 8, 0x0018, 0, "read_8 0x0018 revision_number"},
	{I2C_READ, 8, 0x0005, 0, "read_8 0x0005 frame_count"},
	{I2C_READ, 16, 0x0204, 0, "read_16 0x0204 analog_gain"},
	{I2C_READ, 16, 0x020E, 0, "read_16 0x020E digital_gain"},
	{I2C_READ, 8, 0x0100, 0, "read_8 0x0100 Stream on / off"},
	{I2C_READ, 16, 0x0340, 0, "read_16 0x0340 Frame Length Lines Setting"},
	{I2C_READ, 16, 0x0202, 0, "read_16 0x0202 Integration Setting"},
	{I2C_READ, 8, 0x0104, 0, "read_8 0x0104 GPH"},
};

static int sensor_jn3_cis_log_status(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_jn3_private_runtime *priv_runtime = (struct sensor_jn3_private_runtime *)cis->priv_runtime;


	if (sensor_cis_support_retention_mode(subdev)
		&& cis->cis_data->stream_on == false
		&& !is_get_debug_param(IS_DEBUG_PARAM_PHY_TUNE))
		priv_runtime->need_inactive_retention = true;

	sensor_cis_log_status(cis, log_jn3, ARRAY_SIZE(log_jn3), (char *)__func__);

	return ret;
}

#if IS_ENABLED(CONFIG_CAMERA_VENDOR_MCD)
int sensor_jn3_cis_write_calibration(struct v4l2_subdev *subdev, u16 start_addr, u16 end_addr,
				     u16 *endian)
{
	int ret = 0;
	int i = 0;
	int cnt = 0;
	u16 val = 0;
	char *cal_buf = NULL;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct is_vendor_rom *rom_info = NULL;

	end_addr = 0x5413;
	info("[%s] eeprom read, start set cal [0x%04X] ~ [0x%04X]\n",
		__func__, start_addr, end_addr);

	is_sec_get_rom_info(&rom_info, ROM_ID_REAR2);
	cal_buf = rom_info->buf;

	*endian = JN3_BIG_ENDIAN;

	for (i = start_addr; i <= end_addr+1; i += 2) {
		val = JN3_ENDIAN(cal_buf[i], cal_buf[i + 1], *endian);
		ret = cis->ixc_ops->write16(cis->client, i - start_addr, val);
		cnt = cnt + 2;
		if (ret < 0) {
			err("cis->ixc_ops->write16 fail!!");
			return ret;
		}

#ifdef DEBUG_CAL_WRITE
		info("[%s] cal offset[0x%04X], val[0x%04X]\n", __func__, i, val);
#endif
	}

	info("[%s] eeprom xtc written %d bytes\n", __func__, cnt);

	return ret;
}

static int sensor_jn3_cis_set_cal(struct v4l2_subdev *subdev)
{
	int ret = 0;
	int i = 0;
	int index = 0;
	u16 cur_endian = JN3_BIG_ENDIAN;
	u32 size;
	const u16 *regs;
	struct is_vendor_rom *rom_info = NULL;
	struct sensor_jn3_xtc_cal_info cal_info[JN3_XTC_MAX];
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_jn3_private_data *priv;
	struct sensor_jn3_private_runtime *priv_runtime;

	priv = (struct sensor_jn3_private_data *)cis->sensor_info->priv;
	priv_runtime = (struct sensor_jn3_private_runtime *)cis->priv_runtime;

	info("[%s] E\n", __func__);

	priv_runtime->eeprom_cal_available = false;

	is_sec_get_rom_info(&rom_info, ROM_ID_REAR2);

	if (rom_info->crc_error || rom_info->read_error || !rom_info->read_done) {
		err("eeprom read fail status, skip set cal");
		return -EINVAL;
	}

	for (i = 0; i < rom_info->rom_xtc_cal_data_addr_list_len; i += 4) {
		if (rom_info->rom_xtc_cal_data_addr_list_len < i + 4) {
			err("out of bounds - xtc cal data list");
			return -EINVAL;
		}
		index = rom_info->rom_xtc_cal_data_addr_list[i];
		cal_info[index].start = rom_info->rom_xtc_cal_data_addr_list[i + 1];
		cal_info[index].end = rom_info->rom_xtc_cal_data_addr_list[i + 2];
		cal_info[index].endian = rom_info->rom_xtc_cal_data_addr_list[i + 3];
	}

	regs = priv->xtc_cal.regs;
	size = priv->xtc_cal.size;

	IXC_MUTEX_LOCK(cis->ixc_lock);
	for (i = 0; i < size; i += JN3_IXC_NEXT) {
		switch (regs[i + JN3_IXC_ARGV0]) {
		case JN3_IXC_MODE_EEPROM:
			index = regs[i + JN3_IXC_ARGV1];

			if (cal_info[index].endian != JN3_CONTINUE_ENDIAN)
				cur_endian = cal_info[index].endian;

			sensor_jn3_cis_write_calibration(subdev,
				cal_info[index].start, cal_info[index].end, &cur_endian);

			break;

		default:
			ret = cis->ixc_ops->write16(cis->client,
				regs[i + JN3_IXC_ARGV0], regs[i + JN3_IXC_ARGV1]);
			if (ret < 0) {
				err("is_sensor_write16 fail, ret(%d), addr(%#x), data(%#x)",
					ret, regs[i + JN3_IXC_ARGV0], regs[i + JN3_IXC_ARGV1]);
				break;
			}
		}
	}

	priv_runtime->eeprom_cal_available = true;

	info("[%s] X\n", __func__);
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	return ret;
}
#else
static int sensor_jn3_cis_set_cal(struct v4l2_subdev *subdev)
{
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_jn3_private_data *priv =
		(struct sensor_jn3_private_data *)cis->sensor_info->priv;

	return sensor_cis_write_registers(subdev, priv->default_cal);
}
#endif

static int sensor_jn3_cis_init_aeb(struct is_cis *cis, u32 hwformat)
{
	int ret = 0;
	struct sensor_jn3_private_data *priv = (struct sensor_jn3_private_data *)cis->sensor_info->priv;

	if (hwformat == HW_FORMAT_RAW10)
		ret |= sensor_cis_write_registers(cis->subdev, priv->init_aeb_10bit);
	else if (hwformat == HW_FORMAT_RAW12)
		ret |= sensor_cis_write_registers(cis->subdev, priv->init_aeb_12bit);

	if (ret < 0)
		err("sensor_jn3_cis_init_aeb fail!! %d", ret);

	return ret;
}

static int sensor_jn3_cis_aeb_on(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_jn3_private_data *priv = (struct sensor_jn3_private_data *)cis->sensor_info->priv;

	info("[%d][%s] enable 2AEB 2VC\n", cis->id, __func__);
	ret = sensor_cis_write_registers(subdev, priv->aeb_on);

	return ret;
}

static int sensor_jn3_cis_aeb_off(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_jn3_private_data *priv = (struct sensor_jn3_private_data *)cis->sensor_info->priv;

	info("[%d][%s] disable AEB\n", cis->id, __func__);
	ret = sensor_cis_write_registers(subdev, priv->aeb_off);

	return ret;
}

static int sensor_jn3_cis_check_aeb(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_device_sensor *device;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	struct sensor_jn3_private_data *priv = (struct sensor_jn3_private_data *)cis->sensor_info->priv;
	struct sensor_jn3_private_runtime *priv_runtime = (struct sensor_jn3_private_runtime *)cis->priv_runtime;

	device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	WARN_ON(!device);

	if (cis_data->stream_on == false
		|| (!is_sensor_check_aeb_mode(device) && !cis_data->update_nfi_seamless_mode)) {
		if (sensor_cis_get_cur_aeb(cis)) {
			info("[%d][%s] current AEB status is enabled. need AEB disable\n", cis->id, __func__);
			sensor_cis_set_seamless_ctl_aeb_off(cis);
			/* AEB disable */
			ret = sensor_jn3_cis_aeb_off(subdev);
			info("[%d][%s] disable AEB in not support mode\n", cis->id, __func__);
		}
		return -1; //continue;
	}

	if (!sensor_cis_aeb_changed(cis))
		return -1; // continue;

	if (!priv_runtime->is_frame_duration_on && !cis_data->update_nfi_seamless_mode) {
		sensor_cis_write_registers(subdev, priv->frame_duration_on);
		info("[%s] frame_duration_on\n", __func__);
		priv_runtime->is_frame_duration_on = true;
	}

	if (sensor_cis_get_cur_aeb(cis))
		sensor_jn3_cis_aeb_on(subdev);
	else
		sensor_jn3_cis_aeb_off(subdev);

	info("[%s] done\n", __func__);

	return ret;
}

static int sensor_jn3_cis_set_seamless_nfi_mode(struct v4l2_subdev *subdev, u32 next_mode)
{
	int ret = 0;
	bool nfi_toggle;
	u32 cur_mode = 0, ex_mode = 0, ex_mode_extra;
	u16 sensor_fcm_index = JN3_FCI_NONE;
	const struct sensor_cis_mode_info *next_mode_info;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	struct sensor_jn3_private_data *priv;
	struct sensor_jn3_private_runtime *priv_runtime;
	struct is_device_sensor *ids;

	priv = (struct sensor_jn3_private_data *)cis->sensor_info->priv;
	priv_runtime = (struct sensor_jn3_private_runtime *)cis->priv_runtime;

	ids = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	nfi_toggle = !ids->nfi_toggle;
	cur_mode = cis->cis_data->sens_config_index_cur;
	ex_mode = ids->cfg[nfi_toggle]->ex_mode;
	ex_mode_extra = ids->cfg[nfi_toggle]->ex_mode_extra;

	if (cur_mode == next_mode)
		return -EINVAL;

	next_mode_info = cis->sensor_info->mode_infos[next_mode];
	sensor_fcm_index = next_mode_info->setfile_fcm_index;

	info("[%s][%d][NFI][SEN_DBG] changed => [%d, %s, FCI:%d]\n", __func__,
		cis_data->sen_vsync_count, next_mode,
		next_mode_info->name,
		sensor_fcm_index);

	cis->cis_data->cur_width = ids->cfg[nfi_toggle]->width;
	cis->cis_data->cur_height = ids->cfg[nfi_toggle]->height;

	IXC_MUTEX_LOCK(cis->ixc_lock);

	sensor_jn3_cis_check_aeb(subdev);
	ret |= cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);
	if (sensor_cis_aeb_off_changed(cis)) {
		ret |= cis->ixc_ops->write16(cis->client, 0x0B32, 0x0200);
		info("[%s][%d] N+3 Update \n", __func__, cis_data->sen_vsync_count);
	} else {
		ret |= cis->ixc_ops->write16(cis->client, 0x0B32, 0x0100);
		info("[%s][%d] N+2 Update \n", __func__, cis_data->sen_vsync_count);
	}

	/* Update the Sensor_FCM_Mode setting */
	ret |= cis->ixc_ops->write16(cis->client, 0x0B30, next_mode_info->setfile_fcm_index);
	if (ex_mode_extra == EX_EXTRA_NFI) {
		ret |= cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);
		ret |= cis->ixc_ops->write16(cis->client, 0x0118, 0x0104);
	} else {
		ret |= cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);
		ret |= cis->ixc_ops->write16(cis->client, 0x0118, 0x0000);
	}

	ret |= cis->ixc_ops->write16(cis->client, 0xFCFC, 0x2001);
	if (ex_mode != EX_AI_REMOSAIC)
		// Remosaic on - Bayer Pattern
		ret |= cis->ixc_ops->write16(cis->client, 0x4D78, 0x0200);
	else
		// Remosaic off
		ret |= cis->ixc_ops->write16(cis->client, 0x4D78, 0x0000);

	ret |= cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);

	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	if (ret < 0)
		err("sensor_jn3_fcm[%d] fail!!", next_mode);

	cis_data->sens_config_index_pre = cis_data->sens_config_index_cur;
	cis_data->sens_config_index_cur = next_mode;

	CALL_CISOPS(cis, cis_data_calculation, subdev, next_mode);
	CALL_CISOPS(cis, cis_set_seamless_group, subdev, next_mode);

	pr_info("[%s]  Done pre[%d]->cur[%d] fcm_index[0x%x] ex_mode[%d]", __func__, cur_mode,
		next_mode, next_mode_info->setfile_fcm_index, ex_mode);

	cis_data->seamless_mode_changed = true;
	cis_data->nfi_update_vsync_count = cis_data->sen_vsync_count;

	return ret;
}

static int sensor_jn3_cis_check_seamless_mode(struct v4l2_subdev *subdev, u32 *next_mode,
					      u16 *next_fast_change_idx)
{
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	u32 seamless_mode, i;
	u32 cur_seamless_ctl_wo_aeb = cis_data->cur_seamless_ctl.mode  & ~(SENSOR_MODE_AEB);
	int ret = 0;

	for (i = 0; i < cis_data->seamless_group_count; i++) {
		seamless_mode = cis_data->seamless_group[i];

		if (cur_seamless_ctl_wo_aeb == cis->sensor_info->mode_infos[seamless_mode]->mode) {
			*next_mode = seamless_mode;
			*next_fast_change_idx = cis->sensor_info->mode_infos[seamless_mode]->setfile_fcm_index;
			break;
		}
	}

	return ret;
}

static int sensor_jn3_set_check_remosaic_mode(struct v4l2_subdev *subdev, u16 bayer_pattern)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);

	ret |= cis->ixc_ops->write16(cis->client, 0xFCFC, 0x2001);
	if (bayer_pattern == SENSOR_BAYER_PATTERN_BAYER) {
		ret |= cis->ixc_ops->write16(cis->client, 0x4D78, 0x0200);
		info("[%s] Remosaic on - Bayer Pattern\n", __func__);
	} else if(bayer_pattern == SENSOR_BAYER_PATTERN_TETRA) {
		ret |= cis->ixc_ops->write16(cis->client, 0x4D78, 0x0000);
		info("[%s] Remosaic off - Tetra Pattern\n", __func__);
	}

	ret |= cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);
	ret |= cis->ixc_ops->write16(cis->client, 0x0B32, 0x0100);
	ret |= cis->ixc_ops->write16(cis->client, 0x0B30, 0x011F);

	return ret;
}

static bool sensor_jn3_cis_update_nfi_seamless_mode(struct v4l2_subdev *subdev)
{
	bool ret = true;
	bool nfi_toggle;
	u32 next_mode = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	struct is_device_sensor *ids = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);

	WARN_ON(!ids);

	nfi_toggle = !ids->nfi_toggle;
	next_mode = cis_data->nfi_sensor_mode_index[nfi_toggle];

	sensor_jn3_cis_set_seamless_nfi_mode(subdev, next_mode);

	return ret;
}

int sensor_jn3_cis_update_seamless_mode(struct v4l2_subdev *subdev)
{
	int ret = 0;
	unsigned int mode = 0;
	unsigned int next_mode = 0;
	u16 cur_fast_change_idx = JN3_FCI_NONE;
	u16 next_fast_change_idx = 0;
	bool is_aeb_changed = false;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	const struct sensor_cis_mode_info *mode_info;
	struct sensor_jn3_private_data *priv = (struct sensor_jn3_private_data *)cis->sensor_info->priv;
	struct sensor_jn3_private_runtime *priv_runtime = (struct sensor_jn3_private_runtime *)cis->priv_runtime;
	ktime_t st = ktime_get();

	FIMC_BUG(!cis->cis_data);

	mode = cis_data->sens_config_index_cur;
	cur_fast_change_idx = cis->sensor_info->mode_infos[mode]->setfile_fcm_index;
	next_mode = mode;

	if (sensor_cis_get_retention_mode(subdev) != SENSOR_RETENTION_ACTIVATED) {
		err("retention is not activated");
		return -EINVAL;
	}

	mode_info = cis->sensor_info->mode_infos[next_mode];
	next_fast_change_idx = mode_info->setfile_fcm_index;
	if (next_fast_change_idx == JN3_FCI_NONE) {
		dbg_sensor(1, "[%s] fast_change_idx is none", __func__);
		return ret;
	}

	if (cis_data->cur_pattern_mode != SENSOR_TEST_PATTERN_MODE_OFF) {
		dbg_sensor(1, "[%d][%s] cur_pattern_mode (%d)", cis->id, __func__, cis_data->cur_pattern_mode);
		return ret;
	}

	if (cis->cis_data->update_nfi_seamless_mode) {
		sensor_jn3_cis_update_nfi_seamless_mode(subdev);
		cis->cis_data->update_nfi_seamless_mode = false;

		if (priv_runtime->is_frame_duration_on) {
			ret |= sensor_cis_write_registers(subdev, priv->frame_duration_off);
			info("[%s] frame_duration_off\n", __func__);
			priv_runtime->is_frame_duration_on = false;
		}

		return ret;
	}

	IXC_MUTEX_LOCK(cis->ixc_lock);

	if (cis_data->stream_on == false
		&& cis_data->seamless_ctl_before_stream.mode == 0) {
		info("[%s] skip update seamless mode in stream off\n", __func__);
		goto p_i2c_unlock;
	}

	cis_data->seamless_ctl_before_stream.mode = 0;

	if (sensor_jn3_cis_check_aeb(subdev) == 0) {
		is_aeb_changed = true;
		goto p_out;
	}

	sensor_jn3_cis_check_seamless_mode(subdev, &next_mode, &next_fast_change_idx);

	if (mode == next_mode && cur_fast_change_idx == next_fast_change_idx &&
		!sensor_cis_bayer_pattern_changed(cis))
		goto p_i2c_unlock;

	if (!priv_runtime->is_frame_duration_on) {
		ret |= sensor_cis_write_registers(subdev, priv->frame_duration_on);
		info("[%s] frame_duration_on\n", __func__);
		priv_runtime->is_frame_duration_on = true;
	}

	sensor_jn3_set_check_remosaic_mode(subdev, sensor_cis_get_cur_bayer_pattern(cis));
	if (mode != next_mode) {
		if (cis_data->stream_on == true)
			ret |= cis->ixc_ops->write16(cis->client, 0x0B32, 0x0100);
		ret |= cis->ixc_ops->write16(cis->client, 0x0B30, next_fast_change_idx);
	}

	if (ret < 0)
		err("sensor_jn3_set_registers fail!!");

	cis_data->sens_config_index_pre = cis_data->sens_config_index_cur;
	cis_data->sens_config_index_cur = next_mode;

	CALL_CISOPS(cis, cis_data_calculation, subdev, next_mode);

p_out:
	info("[%s][%d][SEN_DBG] changed => [%d, %s] FCI[0x%x] AEB[%s] RC[%s,Zoom:%d,Tetra:%d] time %lldus\n",
		__func__, cis_data->sen_vsync_count,
		cis_data->sens_config_index_cur,
		cis->sensor_info->mode_infos[cis_data->sens_config_index_cur]->name,
		next_fast_change_idx,
		(sensor_cis_get_cur_aeb(cis) ? "on" : "off"),
		(sensor_cis_get_cur_cropped_rms(cis) ? "on" : "off"),
		sensor_cis_get_cur_rms_crop_zoom_ratio(cis),
		sensor_cis_get_cur_bayer_pattern(cis),
		PABLO_KTIME_US_DELTA_NOW(st));

	cis_data->seamless_mode_changed = true;

p_i2c_unlock:
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	return ret;
}

static int sensor_jn3_cis_mode_change(struct v4l2_subdev *subdev, u32 mode)
{
	int ret = 0;
	u32 ex_mode, ex_mode_extra;
	struct is_device_sensor *device;
	const struct sensor_cis_mode_info *mode_info;
	const struct sensor_cis_mode_info *mode_info_extra;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_jn3_private_data *priv;
	struct sensor_jn3_private_runtime *priv_runtime;
	cis_shared_data *cis_data = cis->cis_data;

	priv_runtime = (struct sensor_jn3_private_runtime *)cis->priv_runtime;
	priv = (struct sensor_jn3_private_data *)cis->sensor_info->priv;

	device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	WARN_ON(!device);

	if (mode >= cis->sensor_info->mode_count) {
		err("invalid mode(%d)!!", mode);
		return -EINVAL;
	}

	ex_mode = is_sensor_g_ex_mode(device);
	ex_mode_extra = is_sensor_g_ex_mode_extra(device);

	info("[%s] sensor mode(%d) ex_mode(%d) ex_mode_extra[%d]\n", __func__, mode, ex_mode,
		ex_mode_extra);

	CALL_CISOPS(cis, cis_set_seamless_group, subdev, mode);

	sensor_jn3_cis_init_private(subdev);

	mode_info = cis->sensor_info->mode_infos[mode];

	ret |= sensor_jn3_cis_aeb_off(subdev);

	priv_runtime->load_retention = false;

	if (sensor_cis_get_retention_mode(subdev) == SENSOR_RETENTION_ACTIVATED) {
		if (cis_data->is_data.op_mode == CAMERA_OP_MODE_HAL3_FAC && mode == SENSOR_JN3_FULL_8160X6120_24FPS) {
			ret = cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);
			ret |= cis->ixc_ops->write16(cis->client, 0x0B30, 0x01FF);
			mode_info_extra = cis->sensor_info->mode_infos[SENSOR_JN3_FULL_8160X6120_24FPS_IQV];
			ret |= sensor_cis_write_registers_locked(subdev, mode_info_extra->setfile);
			info("[%s] write setfile(SENSOR_JN3_FULL_8160X6120_24FPS_IQV)\n", __func__);
		} else {
			ret = cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);
			ret |= cis->ixc_ops->write16(cis->client, 0x0B32, 0x0000);
			ret |= cis->ixc_ops->write16(cis->client, 0x0B30, mode_info->setfile_fcm_index);
			info("[%s] write setfile_fcm_index(0x%04X)\n", __func__, mode_info->setfile_fcm_index);
		}
	} else {
		info("[%s] not support retention sensor mode(%d)\n", __func__, mode);
		ret |= sensor_cis_write_registers_locked(subdev, mode_info->setfile);
	}

	/* remosaic configuration */
	ret |= cis->ixc_ops->write16(cis->client, 0xFCFC, 0x2001);
	if (mode_info->remosaic_mode && ex_mode != EX_AI_REMOSAIC) {
		ret |= cis->ixc_ops->write16(cis->client, 0x4D78, 0x0200);
		ret |= cis->ixc_ops->write16(cis->client, 0x4428, 0x0000);
	} else {
		ret |= cis->ixc_ops->write16(cis->client, 0x4D78, 0x0000);
		ret |= cis->ixc_ops->write16(cis->client, 0x4428, 0xCD00);
	}
	ret |= cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);

	/* VC configuration */
	ret |= cis->ixc_ops->write16(cis->client, 0x0260, 0x0002);
	ret |= cis->ixc_ops->write16(cis->client, 0x0262, 0x0002);
	ret |= cis->ixc_ops->write16(cis->client, 0x0264, 0x0208);
	ret |= cis->ixc_ops->write16(cis->client, 0xFCFC, 0x2001);
	ret |= cis->ixc_ops->write16(cis->client, 0x8B36, 0x0000);

	if (ex_mode_extra == EX_EXTRA_NFI) {
		ret |= cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);
		ret |= cis->ixc_ops->write16(cis->client, 0x0118, 0x0104);
	} else {
		ret |= cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);
		ret |= cis->ixc_ops->write16(cis->client, 0x0118, 0x0004);
	}

	cis_data->sens_config_index_pre = mode;

	info("[%s] [SEN_DBG] selected [%d, %s]\n", __func__, mode, mode_info->name);

	return ret;
}

int sensor_jn3_cis_check_register_poll(struct v4l2_subdev *subdev,
				       const struct sensor_jn3_check_reg *check_reg)
{
	int ret = 0;
	u32 wait_cnt = 0;
	u16 val = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);

	IXC_MUTEX_LOCK(cis->ixc_lock);

	cis->ixc_ops->write16(cis->client, 0xFCFC, check_reg->page);
	do {
		if (wait_cnt >= check_reg->max_cnt) {
			err("check register fail. addr(0x%x) data(0x%x)", check_reg->addr, val);
			ret = -EINVAL;
			break;
		}

		usleep_range(check_reg->interval, check_reg->interval + 10);
		cis->ixc_ops->read16(cis->client, check_reg->addr, &val);

		wait_cnt++;
	} while (val != check_reg->check_data);

	cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);

	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	return ret;
}

static int sensor_jn3_cis_set_global_setting_internal(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_jn3_private_data *priv;
	struct sensor_jn3_private_runtime *priv_runtime;

	priv = (struct sensor_jn3_private_data *)cis->sensor_info->priv;
	priv_runtime = (struct sensor_jn3_private_runtime *)cis->priv_runtime;

	ret = cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);
	/* clock stretch : on 0x04, off 0x06*/
	ret = cis->ixc_ops->write16(cis->client, 0x6006, 0x0400);

	info("[%s] global setting start\n", __func__);
	ret |= sensor_cis_write_registers_locked(subdev, priv->global);
	info("[%s] global setting done\n", __func__);

	if (sensor_cis_support_retention_mode(subdev)) {
		ret = cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);
		info("[%s] fcm index start\n", __func__);
		ret |= sensor_cis_write_registers_locked(subdev, priv->fcm_index);
		info("[%s] fcm index done\n", __func__);
	}

	info("[%s] xtc cal start\n", __func__);
	ret |= sensor_jn3_cis_set_cal(subdev);
	info("[%s] xtc cal done\n", __func__);
	if (ret < 0) {
		err("[%s] fail!!, ret = %d", __func__, ret);
		return ret;
	}

	return ret;
}

static int sensor_jn3_cis_retention_prepare(struct v4l2_subdev *subdev)
{
	int ret = 0;
	int retry_count = 0;
	int max_retry_count = 10;
	const struct sensor_cis_mode_info *mode_info;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_jn3_private_data *priv;
	struct sensor_jn3_private_runtime *priv_runtime;

	priv = (struct sensor_jn3_private_data *)cis->sensor_info->priv;
	priv_runtime = (struct sensor_jn3_private_runtime *)cis->priv_runtime;

	ret = cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);
	ret |= cis->ixc_ops->write16(cis->client, 0x0B30, 0x01FF);

	//FAST AE Setting
	mode_info = cis->sensor_info->mode_infos[SENSOR_JN3_4SUM_2040X1530_120FPS];
	ret |= sensor_cis_write_registers_locked(subdev, mode_info->setfile);

	if (ret < 0) {
		err("sensor_jn3_set_registers fail!!");
		return ret;
	}

	ret |= cis->ixc_ops->write8(cis->client, 0x0100, 0x01); /* stream on */

	for (retry_count = 0; retry_count < max_retry_count; retry_count++) {
		ret = CALL_CISOPS(cis, cis_wait_streamon, subdev);
		if (ret < 0)
			err("wait streamon failed retry %d", retry_count);
		else
			break;
	}

	if (ret < 0) {
		err("retention prepare stream on fail!!");
		return ret;
	}

	ret |= sensor_cis_write_registers_locked(subdev, priv->retention_enable);

	ret |= cis->ixc_ops->write8(cis->client, 0x0100, 0x00); /* stream off */

	for (retry_count = 0; retry_count < max_retry_count; retry_count++) {
		ret = CALL_CISOPS(cis, cis_wait_streamoff, subdev);
		if (ret < 0)
			err("wait streamoff failed retry %d", retry_count);
		else
			break;
	}

	if (sensor_jn3_cis_check_register_poll(subdev, priv->verify_retention_ready) == 0) {
		info("[%s] retention SRAM CRC check: pass!\n", __func__);
	} else {
		err("retention SRAM CRC check: fail!");
	}

	sensor_cis_set_retention_mode(subdev, SENSOR_RETENTION_ACTIVATED);

	info("[%s][SEN_DBG] retention sensor RAM write done\n", __func__);

	return ret;
}

static int sensor_jn3_cis_retention_init(struct v4l2_subdev *subdev)
{
	int ret = 0;
	const struct sensor_cis_mode_info *mode_info;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_jn3_private_data *priv = (struct sensor_jn3_private_data *)cis->sensor_info->priv;

	usleep_range(10000, 10001);

	ret = cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);
	/* clock stretch : on 0x04, off 0x06*/
	ret = cis->ixc_ops->write16(cis->client, 0x6006, 0x0400);

	ret |= sensor_cis_write_registers_locked(subdev, priv->retention_init);

	usleep_range(3000, 3001);

	if (sensor_jn3_cis_check_register_poll(subdev, priv->verify_retention_pass) == 0) {
		info("[%s] retention SRAM CRC check: pass!\n", __func__);
	} else {
		err("retention SRAM CRC check: fail!");

		ret = sensor_jn3_cis_set_global_setting_internal(subdev);
		if (ret < 0) {
			err("CRC error recover: rewrite sensor global setting failed");
			return ret;
		}

		ret = sensor_jn3_cis_retention_prepare(subdev);
		if (ret < 0) {
			err("CRC error recover: retention prepare failed");
			return ret;
		}
	}

	ret = cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);
	ret |= cis->ixc_ops->write16(cis->client, 0x0B30, 0x01FF);

	// FAST AE Setting
	info("[%s] write initial fast ae!\n", __func__);
	mode_info = cis->sensor_info->mode_infos[SENSOR_JN3_4SUM_4000X2252_120FPS];
	ret |= sensor_cis_write_registers_locked(subdev, mode_info->setfile);

	return ret;
}

static int sensor_jn3_cis_set_global_setting(struct v4l2_subdev *subdev)
{
	int ret = 0;
	u32 retention_mode;

	retention_mode = sensor_cis_get_retention_mode(subdev);

	if (sensor_cis_support_retention_mode(subdev)) {
		if (retention_mode == SENSOR_RETENTION_INACTIVE) {
			ret |= sensor_jn3_cis_set_global_setting_internal(subdev);
			ret |= sensor_jn3_cis_retention_prepare(subdev);
		} else if (retention_mode == SENSOR_RETENTION_ACTIVATED) {
			ret |= sensor_jn3_cis_retention_init(subdev);
		}
	} else {
		ret |= sensor_jn3_cis_set_global_setting_internal(subdev);
	}

	if (ret < 0) {
		err("sensor_jn3_set_registers fail!!");
		return ret;
	}

	info("[%s] done - retention_mode[%d]\n", __func__, retention_mode);

	return ret;
}

static int sensor_jn3_cis_force_aeb_off(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);

	if (sensor_cis_get_pre_aeb(cis) && sensor_cis_get_cur_aeb(cis)) {
		info("[%s] current AEB status is enabled. need AEB disable\n", __func__);
		sensor_cis_set_seamless_ctl_aeb_off(cis);
		ret |= sensor_jn3_cis_aeb_off(subdev);
		info("[%s] disable AEB\n", __func__);
	}

	return ret;
}

static bool sensor_jn3_cis_check_frame_duration_on(struct v4l2_subdev *subdev)
{
	struct is_device_sensor *device;
	cis_shared_data *cis_data;
	struct is_cis *cis = sensor_cis_get_cis(subdev);

	device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	WARN_ON(!device);

	cis_data = cis->cis_data;

	if (cis_data->video_mode == true)
		return true;

	if (cis_data->is_data.op_mode != CAMERA_OP_MODE_HAL3_TW
		&& cis_data->is_data.op_mode != CAMERA_OP_MODE_HAL3_ATTACH)
		return true;

	if (cis_data->is_data.scene_mode != AA_SCENE_MODE_DISABLED
		&& cis_data->is_data.scene_mode != AA_SCENE_MODE_AI_HIGHRES)
		return true;

	if (device->image.framerate > 30)
		return true;

	if (device->image.framerate == 30 && cis_data->last_exp.val < 8000)
		return true;

	info("[%s] op_mode[%d] scene_mode[%d] fps[%d] exp[%d]\n",
		__func__, cis_data->is_data.op_mode, cis_data->is_data.scene_mode,
		device->image.framerate, cis_data->last_exp.val);

	return false;
}

int sensor_jn3_cis_stream_on(struct v4l2_subdev *subdev)
{
	int ret = 0;
	u32 hwformat = 0;
	struct is_device_sensor *device;
	u16 fast_change_idx = 0x00FF;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	struct sensor_jn3_private_data *priv = (struct sensor_jn3_private_data *)cis->sensor_info->priv;
	struct sensor_jn3_private_runtime *priv_runtime = (struct sensor_jn3_private_runtime *)cis->priv_runtime;
	ktime_t st = ktime_get();

	device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	WARN_ON(!device);

	dbg_sensor(1, "[MOD:D:%d] %s\n", cis->id, __func__);

	is_vendor_set_mipi_clock(device);

	IXC_MUTEX_LOCK(cis->ixc_lock);

	/* init_aeb */
	if (is_sensor_check_aeb_mode(device)) {
		hwformat = device->cfg[device->nfi_toggle]->input[CSI_VIRTUAL_CH_0].hwformat;
		sensor_jn3_cis_init_aeb(cis, hwformat);
	}

	if (sensor_jn3_cis_check_frame_duration_on(subdev)) {
		ret |= sensor_cis_write_registers(subdev, priv->frame_duration_on);
		info("[%s] frame_duration_on\n", __func__);
		priv_runtime->is_frame_duration_on = true;
	} else {
		ret |= sensor_cis_write_registers(subdev, priv->frame_duration_off);
		info("[%s] frame_duration_off\n", __func__);
		priv_runtime->is_frame_duration_on = false;
	}

	cis->ixc_ops->read16(cis->client, 0x0B30, &fast_change_idx);

	/* Sensor stream on */
	info("[%s][SEN_DBG] stream on [%s] set_cal_available[%d] FCI[0x%x] vsync_count[%d]\n",
		__func__, cis->sensor_info->mode_infos[cis_data->sens_config_index_cur]->name,
		priv_runtime->eeprom_cal_available, fast_change_idx, cis_data->sen_vsync_count);

	cis->ixc_ops->write8(cis->client, 0x0100, 0x01);

	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	cis_data->stream_on = true;
	priv_runtime->load_retention = true;

	if (IS_ENABLED(DEBUG_SENSOR_TIME))
		dbg_sensor(1, "[%s] time %lldus", __func__, PABLO_KTIME_US_DELTA_NOW(st));

	return ret;
}

int sensor_jn3_cis_stream_off(struct v4l2_subdev *subdev)
{
	int ret = 0;
	u8 cur_frame_count = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	struct sensor_jn3_private_data *priv;

	priv = (struct sensor_jn3_private_data *)cis->sensor_info->priv;
	ktime_t st = ktime_get();

	dbg_sensor(1, "[MOD:D:%d] %s\n", cis->id, __func__);

	IXC_MUTEX_LOCK(cis->ixc_lock);

	sensor_jn3_cis_force_aeb_off(subdev);

	ret |= sensor_cis_write_registers(subdev, priv->retention_enable);
	cis->ixc_ops->read8(cis->client, 0x0005, &cur_frame_count);
	info("[%s][%d][SEN_DBG] cur_frame_count[%d], vsync_count[%d]\n",
		__func__, cis->id, cur_frame_count, cis_data->sen_vsync_count);

	cis->ixc_ops->write8(cis->client, 0x0100, 0x00);
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	cis_data->stream_on = false;

	if (IS_ENABLED(DEBUG_SENSOR_TIME))
		dbg_sensor(1, "[%s] time %lldus", __func__, PABLO_KTIME_US_DELTA_NOW(st));

	return ret;
}

static int sensor_jn3_cis_set_wb_gain(struct v4l2_subdev *subdev, struct wb_gains wb_gains)
{
	int ret = 0;
	int mode = 0;
	u16 abs_gains[3] = {0, }; /* R, G, B */
	u32 avg_g = 0;
	const struct sensor_cis_mode_info *mode_info;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	ktime_t st = ktime_get();

	if (!cis->use_wb_gain)
		return ret;

	mode = cis_data->sens_config_index_cur;
	mode_info = cis->sensor_info->mode_infos[mode];

	if (!mode_info->wb_gain_support)
		return 0;

	if (wb_gains.gr != wb_gains.gb) {
		err("gr, gb not euqal"); /* check DDK layer */
		return -EINVAL;
	}

	if (wb_gains.gr < 1024 || wb_gains.r < 1024 || wb_gains.b < 1024) {
		err("invalid RGB(%d, %d, %d)", wb_gains.r, wb_gains.gr, wb_gains.b); /* check DDK layer */
		return -EINVAL;
	}

	dbg_sensor(1, "%s [%d] DDK value: gr(%d), r(%d), b(%d), gb(%d)\n",
		__func__, cis_data->sen_vsync_count, wb_gains.gr, wb_gains.r, wb_gains.b, wb_gains.gb);

	avg_g = (wb_gains.gr + wb_gains.gb) / 2;
	abs_gains[0] = (u16)(wb_gains.r & 0xFFFF);
	abs_gains[1] = (u16)(avg_g & 0xFFFF);
	abs_gains[2] = (u16)(wb_gains.b & 0xFFFF);

	dbg_sensor(1, "%s [%d] abs_gain_r(0x%4X), abs_gain_g(0x%4X), abs_gain_b(0x%4X)\n",
		__func__, cis_data->sen_vsync_count, abs_gains[0], abs_gains[1], abs_gains[2]);

	IXC_MUTEX_LOCK(cis->ixc_lock);
	ret |= cis->ixc_ops->write16(cis->client, 0xFCFC, 0x4000);
	ret |= cis->ixc_ops->write16(cis->client, 0x0D82, abs_gains[0]);
	ret |= cis->ixc_ops->write16(cis->client, 0x0D84, abs_gains[1]);
	ret |= cis->ixc_ops->write16(cis->client, 0x0D86, abs_gains[2]);
	if (ret < 0) {
		err("sensor_jn3_set_registers fail!!");
		goto p_i2c_err;
	}

	if (IS_ENABLED(DEBUG_SENSOR_TIME))
		dbg_sensor(1, "[%s] time %lldus", __func__, PABLO_KTIME_US_DELTA_NOW(st));

p_i2c_err:
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	return ret;
}

static int sensor_jn3_cis_get_updated_binning_ratio(struct v4l2_subdev *subdev, u32 fcount,
						    u32 *binning_ratio)
{
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	u32 applied_mode;
	u32 zoom_ratio, remosaic_crop_zoom_ratio;
	unsigned long sflag;
	u32 ref_history_index;
	int sensor_delay = 2;

	spin_lock_irqsave(&cis->cis_slock, sflag);

	ref_history_index = (NUM_FRAMES + fcount - sensor_delay) % NUM_FRAMES;

	remosaic_crop_zoom_ratio = cis_data->seamless_history[ref_history_index].remosaic_crop_zoom_ratio;
	applied_mode = cis_data->seamless_history[ref_history_index].mode;

	if (cis_data->pending_seamless_change == true
		&& cis_data->pending_update_frame_timing == true
		&& fcount == cis_data->pending_seamless_change_vsync_cnt + sensor_delay
		&& cis_data->cur_seamless_ctl.remosaic_crop_zoom_ratio != remosaic_crop_zoom_ratio) {
		info("[%s][F%d][PV%d] wrong request timing detected! [%d:%d]\n",
			__func__, fcount, cis_data->pending_seamless_change_vsync_cnt,
			cis_data->cur_seamless_ctl.remosaic_crop_zoom_ratio,
			remosaic_crop_zoom_ratio);
		remosaic_crop_zoom_ratio = cis_data->cur_seamless_ctl.remosaic_crop_zoom_ratio;
		applied_mode = cis_data->cur_seamless_ctl.mode;
	}

	spin_unlock_irqrestore(&cis->cis_slock, sflag);

	zoom_ratio = (remosaic_crop_zoom_ratio >> 2) & 0xFF; /* 2 ~ 9 bit : Zoom Value */

	if ((applied_mode & SENSOR_MODE_CROPPED_RMS) && zoom_ratio == 20)
		*binning_ratio = 1000;

	if (cis_data->remosaic_crop_update_vsync_cnt > 0
		&& fcount < cis_data->remosaic_crop_update_vsync_cnt + 2)
		info("[%s][F%d->F%d] pre_zoom_ratio(%d), binning_ratio(%d)\n",
			__func__, fcount, (fcount - sensor_delay), zoom_ratio, *binning_ratio);
	else
		dbg_sensor(1, "[%s][F%d->F%d] pre_zoom_ratio(%d), binning_ratio(%d)\n",
			__func__, fcount, (fcount - sensor_delay), zoom_ratio, *binning_ratio);

	return 0;
}

static int sensor_jn3_cis_set_test_pattern(struct v4l2_subdev *subdev,
					   struct camera2_sensor_ctl *sensor_ctl)
{
	int ret = 0;
	u32 mode = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);

	mode = cis->cis_data->sens_config_index_cur;

	dbg_sensor(1, "[MOD:D:%d] %s, sensor mode(%d), cur_pattern_mode(%d), testPatternMode(%d)\n",
			cis->id, __func__, mode, cis->cis_data->cur_pattern_mode, sensor_ctl->testPatternMode);

	if (cis->cis_data->cur_pattern_mode != sensor_ctl->testPatternMode) {
		if (sensor_ctl->testPatternMode == SENSOR_TEST_PATTERN_MODE_OFF) {
			info("%s: set DEFAULT pattern! (testpatternmode : %d)\n", __func__, sensor_ctl->testPatternMode);

			IXC_MUTEX_LOCK(cis->ixc_lock);
			cis->ixc_ops->write16(cis->client, 0x0600, 0x0000);
			cis->ixc_ops->write16(cis->client, 0x0620, 0x0000);
			IXC_MUTEX_UNLOCK(cis->ixc_lock);

			cis->cis_data->cur_pattern_mode = sensor_ctl->testPatternMode;
		} else if (sensor_ctl->testPatternMode == SENSOR_TEST_PATTERN_MODE_BLACK) {
			info("%s: set BLACK pattern! (testpatternmode :%d), Data : 0x(%x, %x, %x, %x)\n",
				__func__, sensor_ctl->testPatternMode,
				(unsigned short)sensor_ctl->testPatternData[0],
				(unsigned short)sensor_ctl->testPatternData[1],
				(unsigned short)sensor_ctl->testPatternData[2],
				(unsigned short)sensor_ctl->testPatternData[3]);

			IXC_MUTEX_LOCK(cis->ixc_lock);
			cis->ixc_ops->write16(cis->client, 0x0600, 0x0001);
			cis->ixc_ops->write16(cis->client, 0x0620, 0x0001);
			IXC_MUTEX_UNLOCK(cis->ixc_lock);

			cis->cis_data->cur_pattern_mode = sensor_ctl->testPatternMode;
		}
	}

	return ret;
}

static struct is_cis_ops cis_ops_jn3 = {
	.cis_init = sensor_jn3_cis_init,
	.cis_deinit = sensor_jn3_cis_deinit,
	.cis_log_status = sensor_jn3_cis_log_status,
	.cis_group_param_hold = sensor_cis_set_group_param_hold,
	.cis_set_global_setting = sensor_jn3_cis_set_global_setting,
	.cis_mode_change = sensor_jn3_cis_mode_change,
	.cis_stream_on = sensor_jn3_cis_stream_on,
	.cis_stream_off = sensor_jn3_cis_stream_off,
	.cis_data_calculation = sensor_cis_data_calculation,
	.cis_set_exposure_time = sensor_cis_set_exposure_time,
	.cis_get_min_exposure_time = sensor_cis_get_min_exposure_time,
	.cis_get_max_expo_margin_time = sensor_cis_get_max_expo_margin_time,
	.cis_adjust_frame_duration = sensor_cis_adjust_frame_duration,
	.cis_set_frame_duration = sensor_cis_set_frame_duration,
	.cis_set_frame_rate = sensor_cis_set_frame_rate,
	.cis_adjust_analog_gain = sensor_cis_adjust_analog_gain,
	.cis_set_analog_gain = sensor_cis_set_analog_gain,
	.cis_get_analog_gain = sensor_cis_get_analog_gain,
	.cis_get_min_analog_gain = sensor_cis_get_min_analog_gain,
	.cis_get_max_analog_gain = sensor_cis_get_max_analog_gain,
	.cis_calc_again_code = sensor_cis_calc_again_code,
	.cis_calc_again_permile = sensor_cis_calc_again_permile,
	.cis_set_digital_gain = sensor_cis_set_digital_gain,
	.cis_get_digital_gain = sensor_cis_get_digital_gain,
	.cis_get_min_digital_gain = sensor_cis_get_min_digital_gain,
	.cis_get_max_digital_gain = sensor_cis_get_max_digital_gain,
	.cis_calc_dgain_code = sensor_cis_calc_dgain_code,
	.cis_calc_dgain_permile = sensor_cis_calc_dgain_permile,
	.cis_compensate_gain_for_extremely_br = sensor_cis_compensate_gain_for_extremely_br,
	.cis_wait_streamoff = sensor_cis_wait_streamoff,
	.cis_wait_streamon = sensor_cis_wait_streamon,
	.cis_set_wb_gains = sensor_jn3_cis_set_wb_gain,
	.cis_check_rev_on_init = sensor_cis_check_rev_on_init,
	.cis_set_initial_exposure = sensor_cis_set_initial_exposure,
//	.cis_recover_stream_on = sensor_cis_recover_stream_on,
//	.cis_recover_stream_off = sensor_cis_recover_stream_off,
	.cis_set_test_pattern = sensor_jn3_cis_set_test_pattern,
	.cis_update_seamless_mode = sensor_jn3_cis_update_seamless_mode,
	.cis_seamless_ctl_before_stream = sensor_cis_seamless_ctl_before_stream,
	.cis_wait_seamless_update_delay = sensor_cis_wait_seamless_update_delay,
	.cis_get_updated_binning_ratio = sensor_jn3_cis_get_updated_binning_ratio,
	.cis_set_flip_mode = sensor_cis_set_flip_mode,
	.cis_set_seamless_group = sensor_cis_set_seamless_group,
	.cis_get_sensor_status = sensor_cis_get_sensor_status,
};

DEFINE_I2C_DRIVER_PROBE(cis_jn3_probe_i2c)
{
	int ret;
	u32 mclk_freq_khz;
	struct is_cis *cis;
	struct is_device_sensor_peri *sensor_peri;
	char const *setfile;
	struct device_node *dnode = client->dev.of_node;
	struct device *dev;

	ret = sensor_cis_probe(client, &(client->dev), &sensor_peri, I2C_TYPE);
	if (ret) {
		probe_info("%s: sensor_cis_probe ret(%d)\n", __func__, ret);
		return ret;
	}

	dev = &client->dev;
	cis = &sensor_peri->cis;
	cis->ctrl_delay = N_PLUS_TWO_FRAME;
	cis->cis_ops = &cis_ops_jn3;
	/* belows are depend on sensor cis. MUST check sensor spec */
	cis->bayer_order = OTF_INPUT_ORDER_BAYER_GR_BG;
	cis->use_wb_gain = true;
	cis->reg_addr = &sensor_jn3_reg_addr;
	cis->priv_runtime =
			devm_kzalloc(dev, sizeof(struct sensor_jn3_private_runtime), GFP_KERNEL);
	if (!cis->priv_runtime) {
		kfree(cis->cis_data);
		kfree(cis->subdev);
		probe_err("cis->priv_runtime is NULL");
		return -ENOMEM;
	}

	ret = of_property_read_string(dnode, "setfile", &setfile);
	if (ret) {
		err("setfile index read fail(%d), take default setfile!!", ret);
		setfile = "default";
	}

	mclk_freq_khz = sensor_peri->module->pdata->mclk_freq_khz;

	if (mclk_freq_khz == 19200)	{
		if (strcmp(setfile, "setA") == 0) {
			probe_info("%s setfile_A mclk: 19.2MHz\n", __func__);
			cis->sensor_info = &sensor_jn3_info_A_19p2;
		} else {
			err("%s setfile index out of bound, take default (setfile_A mclk: 19.2MHz)", __func__);
			cis->sensor_info = &sensor_jn3_info_A_19p2;
		}
	}

	is_vendor_set_mipi_mode(cis);

	probe_info("%s done\n", __func__);

	return ret;
}

PKV_DEFINE_I2C_DRIVER_REMOVE(cis_jn3_remove_i2c)
{
	PKV_DEFINE_I2C_DRIVER_REMOVE_RETURN;
}

static const struct of_device_id sensor_cis_jn3_match[] = {
	{
		.compatible = "samsung,exynos-is-cis-jn3",
	},
	{},
};
MODULE_DEVICE_TABLE(of, sensor_cis_jn3_match);

static const struct i2c_device_id sensor_cis_jn3_idt[] = {
	{ SENSOR_NAME, 0 },
	{},
};

static struct i2c_driver sensor_cis_jn3_driver = {
	.probe	= cis_jn3_probe_i2c,
	.remove	= cis_jn3_remove_i2c,
	.driver = {
		.name	= SENSOR_NAME,
		.owner	= THIS_MODULE,
		.of_match_table = sensor_cis_jn3_match,
		.suppress_bind_attrs = true,
	},
	.id_table = sensor_cis_jn3_idt
};

#ifdef MODULE
module_driver(sensor_cis_jn3_driver, i2c_add_driver,
	i2c_del_driver)
#else
static int __init sensor_cis_jn3_init(void)
{
	int ret;

	ret = i2c_add_driver(&sensor_cis_jn3_driver);
	if (ret)
		err("failed to add %s driver: %d\n",
			sensor_cis_jn3_driver.driver.name, ret);

	return ret;
}
late_initcall_sync(sensor_cis_jn3_init);
#endif

MODULE_DESCRIPTION("Sensor CIS jn3 Driver");
MODULE_LICENSE("GPL");
MODULE_SOFTDEP("pre: fimc-is");

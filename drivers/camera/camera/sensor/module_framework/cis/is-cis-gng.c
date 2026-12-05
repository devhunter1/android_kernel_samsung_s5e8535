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
#include "is-cis-gng.h"
#include "is-helper-ixc.h"
#include "is-cis-gng-setA-19p2.h"
#ifdef CONFIG_CAMERA_VENDOR_MCD
#include "is-sec-define.h"
#endif

#define SENSOR_NAME "S5KGNG"
/* #define DEBUG_CAL_WRITE */

#if IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)
void sensor_gng_cis_set_mode_group(u32 mode)
{
	sensor_gng_mode_groups[SENSOR_GNG_MODE_NORMAL] = mode;
	sensor_gng_mode_groups[SENSOR_GNG_MODE_IDCG] = MODE_GROUP_NONE;
	sensor_gng_mode_groups[SENSOR_GNG_MODE_LN2] = MODE_GROUP_NONE;
	sensor_gng_mode_groups[SENSOR_GNG_MODE_LN4] = MODE_GROUP_NONE;
	sensor_gng_mode_groups[SENSOR_GNG_MODE_RMS_CROP] = MODE_GROUP_NONE;

	switch (mode) {
	case GNG_4SUM_LN1_RAW10_4080X3060_120FPS_3993MSPS:
		sensor_gng_mode_groups[SENSOR_GNG_MODE_LN2] = GNG_4SUM_LN2_RAW10_4080X3060_60FPS_3993MSPS;
		sensor_gng_mode_groups[SENSOR_GNG_MODE_LN4] = GNG_4SUM_LN4_RAW10_4080X3060_30FPS_3993MSPS;
		// sensor_gng_mode_groups[SENSOR_GNG_MODE_RMS_CROP] = GNG_FULL_LN1_RAW10_4080X3060_60FPS_2969MSPS;
		break;

	case GNG_4SUM_IDCG_LN1_RAW12_4080X3060_60FPS_3993MSPS:
		sensor_gng_mode_groups[SENSOR_GNG_MODE_LN2] = GNG_4SUM_IDCG_LN2_RAW12_4080X3060_30FPS_3993MSPS;
		sensor_gng_mode_groups[SENSOR_GNG_MODE_LN4] = GNG_4SUM_IDCG_LN4_RAW12_4080X3060_30FPS_3993MSPS;
		sensor_gng_mode_groups[SENSOR_GNG_MODE_IDCG] = GNG_4SUM_IDCG_LN1_RAW12_4080X3060_60FPS_3993MSPS;
		// sensor_gng_mode_groups[SENSOR_GNG_MODE_RMS_CROP] = GNG_FULL_DSG_LN1_RAW12_4080X3060_30FPS_2969MSPS;
		break;
	case GNG_4SUM_LN1_RAW10_4080X2296_120FPS_3993MSPS:
		sensor_gng_mode_groups[SENSOR_GNG_MODE_LN2] = GNG_4SUM_LN2_RAW10_4080X2296_60FPS_3993MSPS;
		sensor_gng_mode_groups[SENSOR_GNG_MODE_LN4] = GNG_4SUM_LN4_RAW10_4080X2296_30FPS_3993MSPS;
		// sensor_gng_mode_groups[SENSOR_GNG_MODE_RMS_CROP] = GNG_FULL_LN1_RAW10_4080X2296_60FPS_2969MSPS;
		break;

	case GNG_4SUM_IDCG_LN1_RAW12_4080X2296_60FPS_3993MSPS:
		sensor_gng_mode_groups[SENSOR_GNG_MODE_LN2] = GNG_4SUM_IDCG_LN2_RAW12_4080X2296_60FPS_3993MSPS;
		sensor_gng_mode_groups[SENSOR_GNG_MODE_LN4] = GNG_4SUM_IDCG_LN4_RAW12_4080X2296_30FPS_3993MSPS;
		sensor_gng_mode_groups[SENSOR_GNG_MODE_IDCG] = GNG_4SUM_IDCG_LN1_RAW12_4080X2296_60FPS_3993MSPS;
		// sensor_gng_mode_groups[SENSOR_GNG_MODE_RMS_CROP] = GNG_FULL_DSG_LN1_RAW12_4080X2296_60FPS_2969MSPS;
		break;
	}

	info("[%s] normal(%d) idcg(%d) ln2(%d) ln4(%d) rms(%d)\n", __func__,
		sensor_gng_mode_groups[SENSOR_GNG_MODE_NORMAL],
		sensor_gng_mode_groups[SENSOR_GNG_MODE_IDCG],
		sensor_gng_mode_groups[SENSOR_GNG_MODE_LN2],
		sensor_gng_mode_groups[SENSOR_GNG_MODE_LN4],
		sensor_gng_mode_groups[SENSOR_GNG_MODE_RMS_CROP]);
}
#endif

void sensor_gng_cis_init_private(struct v4l2_subdev *subdev)
{
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_gng_private_runtime *priv_runtime;

	priv_runtime = (struct sensor_gng_private_runtime *)cis->priv_runtime;

	priv_runtime->first_entrance = true;
	priv_runtime->load_retention = false;
}

/* CIS OPS */
int sensor_gng_cis_init(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_gng_private_runtime *priv_runtime = (struct sensor_gng_private_runtime *)cis->priv_runtime;

#if !defined(CONFIG_CAMERA_VENDOR_MCD)
	memset(cis->cis_data, 0, sizeof(cis_shared_data));

	ret = sensor_cis_check_rev(cis);
	if (ret < 0) {
		warn("sensor_gng_check_rev is fail when cis init");
		return -EINVAL;
	}
#endif

	sensor_gng_cis_init_private(subdev);

	priv_runtime->crop_shift_offset_x = 0;
	priv_runtime->crop_shift_offset_y = 0;
	priv_runtime->crop_shift_enabled = false;

	cis->cis_data->cur_width = cis->sensor_info->max_width;
	cis->cis_data->cur_height = cis->sensor_info->max_height;
	cis->cis_data->low_expo_start = 33000;

	cis->cis_data->sens_config_index_pre = SENSOR_GNG_MODE_MAX;
	cis->cis_data->sens_config_index_cur = 0;
	CALL_CISOPS(cis, cis_data_calculation, subdev, cis->cis_data->sens_config_index_cur);

	return ret;
}

int sensor_gng_cis_deinit(struct v4l2_subdev *subdev)
{
	int ret = 0;

#if IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_gng_private_runtime *priv_runtime = (struct sensor_gng_private_runtime *)cis->priv_runtime;

	if (priv_runtime->load_retention == false) {
		info("%s: need to load retention\n", __func__);
		sensor_gng_cis_stream_on(subdev);
		sensor_gng_cis_wait_streamon(subdev);
		sensor_gng_cis_stream_off(subdev);
		sensor_gng_cis_wait_streamoff(subdev);
		info("%s: complete to load retention\n", __func__);
	}

	/* retention mode CRC wait calculation */
	usleep_range(10000, 10000);
#endif

	return ret;
}

static const struct is_cis_log log_gng[] = {
	{I2C_READ, 8, 0x0005, 0, "frame_count"},
	/* 4000 page */
	// {I2C_WRITE, 16, 0x6000, 0x0005, "page unlock"},
	{I2C_WRITE, 16, 0xFCFC, 0x4000, "0x4000 page"},
	{I2C_READ, 16, 0x0000, 0, "model_id"},
	{I2C_READ, 16, 0x0002, 0, "revision_number"},
	{I2C_READ, 16, 0x0100, 0, "0x0100"},
	{I2C_READ, 16, 0x0110, 0, "0x0110"},
	{I2C_READ, 16, 0x0104, 0, "0x0104"},
	{I2C_READ, 16, 0x0112, 0, "0x0112"},
	{I2C_READ, 16, 0x0202, 0, "0x0202"},
	{I2C_READ, 16, 0x0264, 0, "0x0264"},
	{I2C_READ, 16, 0x0702, 0, "0x0702"},
	{I2C_READ, 16, 0x0704, 0, "0x0704"},
	{I2C_READ, 16, 0x0340, 0, "0x0340"},
	{I2C_READ, 16, 0x0342, 0, "0x0342"},
	{I2C_READ, 16, 0x0344, 0, "0x0344"},
	{I2C_READ, 16, 0x0346, 0, "0x0346"},
	{I2C_READ, 16, 0x0348, 0, "0x0348"},
	{I2C_READ, 16, 0x034A, 0, "0x034A"},
	{I2C_READ, 16, 0x034C, 0, "0x034C"},
	{I2C_READ, 16, 0x034E, 0, "0x034E"},
	{I2C_READ, 16, 0x0350, 0, "0x0350"},
	{I2C_READ, 16, 0x0352, 0, "0x0352"},
	{I2C_READ, 16, 0x0728, 0, "0x0728"},
	{I2C_READ, 16, 0x072A, 0, "0x072A"},
	{I2C_READ, 16, 0x0B30, 0, "0x0B30"},
	{I2C_READ, 16, 0x0E00, 0, "0x0E00"},
	{I2C_READ, 16, 0x0E18, 0, "0x0E18"},
	{I2C_READ, 16, 0x0E1A, 0, "0x0E1A"},
	{I2C_READ, 16, 0x0E1C, 0, "0x0E1C"},
	{I2C_READ, 16, 0x0E20, 0, "0x0E20"},
	{I2C_READ, 16, 0x0E26, 0, "0x0E26"},
	{I2C_READ, 16, 0x0E28, 0, "0x0E28"},
	{I2C_READ, 16, 0x0E2A, 0, "0x0E2A"},
	/* 2001 page */
	{I2C_WRITE, 16, 0xFCFC, 0x2001, "0x2001 page"},
	{I2C_READ, 16, 0x43E8, 0, "0x43E8"},
	{I2C_READ, 16, 0x43EA, 0, "0x43EA"},
	{I2C_READ, 16, 0x43EE, 0, "0x43EE"},
	{I2C_READ, 16, 0x43F0, 0, "0x43F0"},
	{I2C_READ, 16, 0x43F2, 0, "0x43F2"},
	{I2C_READ, 16, 0x4D82, 0, "0x4D82"},
	{I2C_READ, 16, 0x4D84, 0, "0x4D84"},
	{I2C_READ, 16, 0x4D86, 0, "0x4D86"},
	{I2C_READ, 16, 0x4D88, 0, "0x4D88"},
	{I2C_READ, 16, 0x309C, 0, "0x309C"},
	{I2C_READ, 16, 0x309E, 0, "0x309E"},
	{I2C_READ, 16, 0x4B90, 0, "0x4B90"},
	{I2C_READ, 16, 0x4B92, 0, "0x4B92"},
	{I2C_READ, 16, 0x4B94, 0, "0x4B94"},
	{I2C_READ, 16, 0x4B96, 0, "0x4B96"},
	{I2C_READ, 16, 0x4B98, 0, "0x4B98"},
	{I2C_READ, 16, 0x4B9A, 0, "0x4B9A"},
	{I2C_READ, 16, 0x4B9C, 0, "0x4B9C"},
	{I2C_READ, 16, 0x4B9E, 0, "0x4B9E"},
	{I2C_READ, 16, 0x4BA0, 0, "0x4BA0"},
	{I2C_READ, 16, 0x4BA2, 0, "0x4BA2"},
	{I2C_READ, 16, 0x4BA4, 0, "0x4BA4"},
	{I2C_READ, 16, 0x4BA6, 0, "0x4BA6"},
	{I2C_READ, 16, 0x4BA8, 0, "0x4BA8"},
	{I2C_READ, 16, 0x4BAA, 0, "0x4BAA"},
	{I2C_READ, 16, 0x4BAC, 0, "0x4BAC"},
	{I2C_READ, 16, 0x4BAE, 0, "0x4BAE"},
	{I2C_READ, 16, 0x4BB0, 0, "0x4BB0"},
	{I2C_READ, 16, 0x4BB2, 0, "0x4BB2"},
	{I2C_READ, 16, 0x4BB4, 0, "0x4BB4"},
	{I2C_READ, 16, 0x4BB6, 0, "0x4BB6"},
	{I2C_READ, 16, 0x4BB8, 0, "0x4BB8"},
	{I2C_READ, 16, 0x4BBA, 0, "0x4BBA"},
	{I2C_READ, 16, 0x4BBC, 0, "0x4BBC"},
	{I2C_READ, 16, 0x4BBE, 0, "0x4BBE"},
	{I2C_READ, 16, 0x4BC0, 0, "0x4BC0"},
	{I2C_READ, 16, 0x4BC4, 0, "0x4BC4"},
	{I2C_READ, 16, 0x4BC6, 0, "0x4BC6"},
	{I2C_READ, 16, 0x4BCA, 0, "0x4BCA"},
	{I2C_READ, 16, 0x4BD0, 0, "0x4BD0"},
	{I2C_READ, 16, 0x4BD4, 0, "0x4BD4"},
	/* restore 4000 page */
	{I2C_WRITE, 16, 0xFCFC, 0x4000, "0x4000 page"},
	// {I2C_WRITE, 16, 0x6000, 0x0085, "page lock"},
};

int sensor_gng_cis_log_status(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);

#if IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)
	if (sensor_cis_support_retention_mode(subdev) && cis->cis_data->stream_on == false)
		sensor_cis_set_retention_mode(subdev, SENSOR_RETENTION_INACTIVE);
#endif

	sensor_cis_log_status(cis, log_gng, ARRAY_SIZE(log_gng), (char *)__func__);

	return ret;
}

int sensor_gng_cis_set_global_setting_internal(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_gng_private_data *priv = (struct sensor_gng_private_data *)cis->sensor_info->priv;
	struct is_device_sensor *device;

	device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	WARN_ON(!device);

	IXC_MUTEX_LOCK(cis->ixc_lock);
	info("[%s] global setting internal start\n", __func__);
	/* setfile global setting is at camera entrance */
	ret |= sensor_cis_write_registers(subdev, priv->init_tnp);
	ret |= sensor_cis_write_registers(subdev, priv->global);
	if (ret < 0) {
		err("sensor_gng_set_registers fail!!");
		goto p_err;
	}

	info("[%s] global setting internal done\n", __func__);

	if (sensor_cis_support_retention_mode(subdev)) {
#if IS_ENABLED(CIS_CALIBRATION)
		ret |= sensor_gng_cis_set_cal(subdev);
		if (ret < 0) {
			err("sensor_gng_cis_set_cal fail!!");
			goto p_err;
		}
#endif
	}

p_err:
	IXC_MUTEX_UNLOCK(cis->ixc_lock);
	return ret;
}

#if IS_ENABLED(GNG_BURST_WRITE)
int sensor_gng_cis_write16_burst(void *vclient, u16 addr, u8 *val, u32 num, bool endian)
{
	int ret = 0;
	struct i2c_msg msg[1];
	int i = 0;
	u8 *wbuf;
	struct i2c_client *client = (struct i2c_client *)vclient;

	if (val == NULL) {
		err("val array is null");
		ret = -ENODEV;
		goto p_err;
	}

	if (!client->adapter) {
		err("Could not find adapter!");
		ret = -ENODEV;
		goto p_err;
	}

	wbuf = pablo_malloc((2 + (num * 2)), GFP_KERNEL);
	if (!wbuf) {
		err("failed to alloc buffer for burst i2c");
		ret = -ENODEV;
		goto p_err;
	}

	msg->addr = client->addr;
	msg->flags = 0;
	msg->len = 2 + (num * 2);
	msg->buf = wbuf;
	wbuf[0] = (addr & 0xFF00) >> 8;
	wbuf[1] = (addr & 0xFF);
	if (endian == GNG_BIG_ENDIAN) {
		for (i = 0; i < num; i++) {
			wbuf[(i * 2) + 2] = (val[(i * 2)] & 0xFF);
			wbuf[(i * 2) + 3] = (val[(i * 2) + 1] & 0xFF);
			ixc_info("I2CW16(%d) [0x%04x] : 0x%02x%02x\n", client->addr, addr, (val[(i * 2)] & 0xFF), (val[(i * 2) + 1] & 0xFF));
		}
	} else {
		for (i = 0; i < num; i++) {
			wbuf[(i * 2) + 2] = (val[(i * 2) + 1] & 0xFF);
			wbuf[(i * 2) + 3] = (val[(i * 2)] & 0xFF);
			ixc_info("I2CW16(%d) [0x%04x] : 0x%02x%02x\n", client->addr, addr, (val[(i * 2)] & 0xFF), (val[(i * 2) + 1] & 0xFF));
		}
	}

	ret = is_i2c_transfer(client->adapter, msg, 1);
	if (ret < 0) {
		err("i2c transfer fail(%d)", ret);
		goto p_err_free;
	}

	pablo_free(wbuf);
	return 0;

p_err_free:
	pablo_free(wbuf);
p_err:
	return ret;
}
#endif

#if IS_ENABLED(CIS_CALIBRATION)
int sensor_gng_cis_set_cal(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_vendor_rom *rom_info = NULL;
	char *cal_buf = NULL;
	bool endian = GNG_LITTLE_ENDIAN;
	int start_addr = 0, end_addr = 0;
#if IS_ENABLED(GNG_BURST_WRITE)
	int cal_size = 0;
#endif
	int i = 0;
	u16 val = 0;
	int len = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_gng_private_data *priv = (struct sensor_gng_private_data *)cis->sensor_info->priv;
	struct sensor_gng_private_runtime *priv_runtime = (struct sensor_gng_private_runtime *)cis->priv_runtime;

	info("[%s] E\n", __func__);

#if IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)
	if (priv_runtime->eeprom_cal_available)
		return 0;
#endif

	is_sec_get_rom_info(&rom_info, ROM_ID_REAR);

	if (rom_info->crc_error || rom_info->read_error || !rom_info->read_done) {
		err("eeprom read fail status, skip set cal");
		priv_runtime->eeprom_cal_available = false;
		return 0;
	}

	info("[%s] eeprom read, start set cal\n", __func__);
	cal_buf = rom_info->buf;

#ifdef CAMERA_GNG_CAL_MODULE_VERSION
	if (rom_info->header_ver[10] < CAMERA_GNG_CAL_MODULE_VERSION) {
		start_addr = rom_info->rom_xtc_cal_data_addr_list[GNG_CAL_START_ADDR];
		if (cal_buf[start_addr + 2] == 0xFF && cal_buf[start_addr + 3] == 0xFF &&
			cal_buf[start_addr + 4] == 0xFF && cal_buf[start_addr + 5] == 0xFF &&
			cal_buf[start_addr + 6] == 0xFF && cal_buf[start_addr + 7] == 0xFF &&
			cal_buf[start_addr + 8] == 0xFF && cal_buf[start_addr + 9] == 0xFF &&
			cal_buf[start_addr + 10] == 0xFF && cal_buf[start_addr + 11] == 0xFF &&
			cal_buf[start_addr + 12] == 0xFF && cal_buf[start_addr + 13] == 0xFF &&
			cal_buf[start_addr + 14] == 0xFF && cal_buf[start_addr + 15] == 0xFF &&
			cal_buf[start_addr + 16] == 0xFF && cal_buf[start_addr + 17] == 0xFF) {
			info("empty Cal - cal offset[0x%04X] = val[0x%02X], cal offset[0x%04X] = val[0x%02X]\n",
				start_addr + 2, cal_buf[start_addr + 2], start_addr + 17, cal_buf[start_addr + 17]);
			info("[%s] empty Cal\n", __func__);
			return 0;
		}

		len = (rom_info->rom_xtc_cal_data_addr_list_len / GNG_CAL_ROW_LEN) - 1;
		if (len >= 0) {
			end_addr = rom_info->rom_xtc_cal_data_addr_list[len * GNG_CAL_ROW_LEN + GNG_CAL_END_ADDR];
			if (end_addr >= 15) {
				if (cal_buf[end_addr] == 0xFF && cal_buf[end_addr - 1] == 0xFF &&
					cal_buf[end_addr - 2] == 0xFF && cal_buf[end_addr - 3] == 0xFF &&
					cal_buf[end_addr - 4] == 0xFF && cal_buf[end_addr - 5] == 0xFF &&
					cal_buf[end_addr - 6] == 0xFF && cal_buf[end_addr - 7] == 0xFF &&
					cal_buf[end_addr - 8] == 0xFF && cal_buf[end_addr - 9] == 0xFF &&
					cal_buf[end_addr - 10] == 0xFF && cal_buf[end_addr - 11] == 0xFF &&
					cal_buf[end_addr - 12] == 0xFF && cal_buf[end_addr - 13] == 0xFF &&
					cal_buf[end_addr - 14] == 0xFF && cal_buf[end_addr - 15] == 0xFF) {
					info("empty Cal - cal offset[0x%04X] = val[0x%02X], cal offset[0x%04X] = val[0x%02X]\n",
						end_addr, cal_buf[end_addr], end_addr - 15, cal_buf[end_addr - 15]);
					info("[%s] empty Cal\n", __func__);
					return 0;
				}
			}
		}
	}
#endif

	if (rom_info->rom_xtc_cal_data_addr_list_len <= 0) {
		err("Not available DT, skip set cal");
		priv_runtime->eeprom_cal_available = false;
		return 0;
	}

	start_addr = rom_info->rom_xtc_cal_data_addr_list[GNG_CAL_START_ADDR];
	if (rom_info->rom_xtc_cal_endian_check) {
		if (cal_buf[start_addr] == 0xFF && cal_buf[start_addr + 1] == 0x00)
			endian = GNG_BIG_ENDIAN;
		else
			endian = GNG_LITTLE_ENDIAN;

		start_addr = start_addr + 2;
	} else {
		endian = GNG_LITTLE_ENDIAN;
	}

	info("[%s] XTC start, %s endian\n", __func__, (endian == GNG_BIG_ENDIAN) ? "Big" : "Little");

	ret |= sensor_cis_write_registers(subdev, priv->pre_xtc);

	for (len = 0; len < rom_info->rom_xtc_cal_data_addr_list_len / GNG_CAL_ROW_LEN; len++) {
		dbg_sensor(1, "[%s] XTC Calibration Data E\n", __func__);
		if (len != 0)
			start_addr = rom_info->rom_xtc_cal_data_addr_list[len * GNG_CAL_ROW_LEN + GNG_CAL_START_ADDR];
		end_addr = rom_info->rom_xtc_cal_data_addr_list[len * GNG_CAL_ROW_LEN + GNG_CAL_END_ADDR];

#if IS_ENABLED(GNG_BURST_WRITE)
		if (rom_info->rom_xtc_cal_data_addr_list[len * GNG_CAL_ROW_LEN + GNG_CAL_BURST_CHECK]) {
			cal_size = (end_addr - start_addr) / 2 + 1;
			dbg_sensor(1, "[%s] rom_xtc_cal burst write start(0x%X) end(0x%X) size(%d)\n", __func__, start_addr, end_addr, cal_size);
			ret = sensor_gng_cis_write16_burst(cis->client, 0x6F12, (u8 *)&cal_buf[start_addr], cal_size, endian);
			if (ret < 0) {
				err("sensor_gng_cis_write16_burst fail!!");
				goto p_err;
			}
		} else
#endif
		{
			for (i = start_addr; i <= end_addr; i += 2) {
				val = GNG_ENDIAN(cal_buf[i], cal_buf[i + 1], endian);
				ret = cis->ixc_ops->write16(cis->client, 0x6F12, val);
				if (ret < 0) {
					err("cis->ixc_ops->write16 fail!!");
					goto p_err;
				}
#ifdef DEBUG_CAL_WRITE
				info("cal offset[0x%04X] , val[0x%04X]\n", i, val);
#endif
			}
		}

		dbg_sensor(1, "[%s] XTC Calibration Data X\n", __func__);
	}
	info("[%s] XTC end\n", __func__);

	priv_runtime->eeprom_cal_available = true;

	info("[%s] X\n", __func__);

p_err:
	return ret;
}
#endif

int sensor_gng_cis_write_aeb_on(struct v4l2_subdev *subdev)
{
	int ret = 0;
	u32 mode = 0;
	const struct sensor_cis_mode_info *mode_info;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_gng_private_data *priv;

	priv = (struct sensor_gng_private_data *)cis->sensor_info->priv;

	mode = cis->cis_data->sens_config_index_cur;
	mode_info = cis->sensor_info->mode_infos[mode];

	ret |= sensor_cis_write_registers(subdev, priv->aeb_on);

	cis->cis_data->fll_margin_ratio_aeb = 2000; /* x2*/

	return ret;
}

int sensor_gng_cis_write_aeb_off(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_gng_private_data *priv;

	priv = (struct sensor_gng_private_data *)cis->sensor_info->priv;

	cis->ixc_ops->write8(cis->client, 0x0E00, 0x00);

	ret |= sensor_cis_write_registers(subdev, priv->aeb_off);

	return ret;
}

int sensor_gng_cis_force_aeb_off(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;

	if (cis_data->cur_hdr_mode == SENSOR_HDR_MODE_2AEB_2VC
		&& cis_data->pre_hdr_mode == SENSOR_HDR_MODE_2AEB_2VC) {
		info("[%s] current AEB status is enabled. need AEB disable\n", __func__);
		sensor_cis_set_cur_seamless_ctl_aeb_off(cis->cis_data);
		ret |= sensor_gng_cis_write_aeb_off(subdev);
		info("[%s] disable AEB\n", __func__);
	}

	return ret;
}

bool sensor_gng_cis_check_aeb(struct v4l2_subdev *subdev)
{
	struct is_device_sensor *device;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	u32 mode = cis_data->sens_config_index_cur;
	const struct sensor_cis_mode_info *mode_info = cis->sensor_info->mode_infos[mode];
	ktime_t st;

	device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	WARN_ON(!device);

	if (cis_data->cur_hdr_mode == SENSOR_HDR_MODE_2AEB_2VC
		&& (cis_data->stream_on == false
			|| !is_sensor_check_aeb_mode(device)
			|| mode_info->remosaic_mode)) {
		info("[%s] Not support AEB\n", __func__);
		sensor_cis_set_cur_seamless_ctl_aeb_off(cis->cis_data);
		sensor_gng_cis_write_aeb_off(subdev);
		info("[%s] disable AEB\n", __func__);
		return false;
	}

	if (cis_data->cur_hdr_mode == cis_data->pre_hdr_mode)
		return false;

	st = ktime_get();
	if (cis_data->cur_hdr_mode == SENSOR_HDR_MODE_2AEB_2VC) {
		info("[%s][%d] enable AEB\n", __func__, cis_data->sen_vsync_count);
		sensor_gng_cis_write_aeb_on(subdev);
	} else {
		info("[%s][%d] disable AEB\n", __func__, cis_data->sen_vsync_count);
		sensor_gng_cis_write_aeb_off(subdev);
	}

	info("[%s][%d] done, time %lldus\n",
		__func__, cis_data->sen_vsync_count, PABLO_KTIME_US_DELTA_NOW(st));

	return true;
}

#if IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)
int sensor_gng_cis_check_12bit(struct v4l2_subdev *subdev,
	u32 *next_mode, u16 *next_fast_change_idx)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	const struct sensor_cis_mode_info *mode_info;

	if (sensor_gng_mode_groups[SENSOR_GNG_MODE_IDCG] == MODE_GROUP_NONE) {
		ret = -1;
		goto EXIT;
	}

	switch (cis->cis_data->cur_12bit_mode) {
	case SENSOR_12BIT_STATE_REAL_12BIT:
		*next_mode = sensor_gng_mode_groups[SENSOR_GNG_MODE_IDCG];
		mode_info = cis->sensor_info->mode_infos[*next_mode];
		*next_fast_change_idx = mode_info->setfile_fcm_index;
		break;
	case SENSOR_12BIT_STATE_PSEUDO_12BIT:
	default:
		ret = -1;
		break;
	}

EXIT:
	return ret;
}

int sensor_gng_cis_check_lownoise(struct v4l2_subdev *subdev,
	u32 *next_mode, u16 *next_fast_change_idx)
{
	int ret = 0;
	u32 temp_mode = MODE_GROUP_NONE;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	const struct sensor_cis_mode_info *mode_info;

	if ((sensor_gng_mode_groups[SENSOR_GNG_MODE_LN2] == MODE_GROUP_NONE
		&& sensor_gng_mode_groups[SENSOR_GNG_MODE_LN4] == MODE_GROUP_NONE)) {
		ret = -1;
		goto EXIT;
	}

	switch (cis->cis_data->cur_lownoise_mode) {
	case IS_CIS_LN2:
		temp_mode = sensor_gng_mode_groups[SENSOR_GNG_MODE_LN2];
		break;
	case IS_CIS_LN4:
		temp_mode = sensor_gng_mode_groups[SENSOR_GNG_MODE_LN4];
		break;
	case IS_CIS_LNOFF:
	default:
		break;
	}

	if (temp_mode == MODE_GROUP_NONE) {
		ret = -1;
	}

	if (ret == 0) {
		*next_mode = temp_mode;
		mode_info = cis->sensor_info->mode_infos[*next_mode];
		*next_fast_change_idx = mode_info->setfile_fcm_index;
	}

EXIT:
	return ret;
}

int sensor_gng_cis_check_cropped_remosaic(struct v4l2_subdev *subdev,
	u32 cur_fast_change_idx, u32 *next_mode, u16 *next_fast_change_idx)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	u32 zoom_ratio = cis->cis_data->cur_remosaic_zoom_ratio;
	const struct sensor_cis_mode_info *mode_info;

	if (sensor_gng_mode_groups[SENSOR_GNG_MODE_RMS_CROP] == MODE_GROUP_NONE
		|| zoom_ratio == 0) {
		ret = -1;
		goto EXIT;
	}

	*next_mode = sensor_gng_mode_groups[SENSOR_GNG_MODE_RMS_CROP];
	mode_info = cis->sensor_info->mode_infos[*next_mode];

	if (zoom_ratio == cis->cis_data->pre_remosaic_zoom_ratio) {
		*next_fast_change_idx = cur_fast_change_idx;
		ret = -2; //keep cropped remosaic
		dbg_sensor(1, "%s : cur zoom ratio is same pre zoom ratio (%u)", __func__, zoom_ratio);
		goto EXIT;
	}

	info("%s : zoom_ratio %u turn on cropped remosaic\n", __func__, zoom_ratio);

	if (cur_fast_change_idx == GNG_FCI_NONE) {
		err("fast change idx is none!!");
		ret = -1;
	} else {
		*next_fast_change_idx = mode_info->setfile_fcm_index;
	}

EXIT:
	return ret;
}

int sensor_gng_cis_update_seamless_mode(struct v4l2_subdev *subdev)
{
	int ret = 0;
	unsigned int mode = 0;
	unsigned int next_mode = 0;
	u16 cur_fast_change_idx = GNG_FCI_NONE;
	u16 next_fast_change_idx = 0;
	bool is_aeb_changed = false, is_tetra_changed = false;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	const struct sensor_cis_mode_info *mode_info;
	ktime_t st = ktime_get();

	mode = cis_data->sens_config_index_cur;
	cur_fast_change_idx = cis->sensor_info->mode_infos[mode]->setfile_fcm_index;

	if (sensor_cis_get_retention_mode(subdev) != SENSOR_RETENTION_ACTIVATED) {
		err("retention is not activated");
		ret = -1;
		return ret;
	}

	next_mode = sensor_gng_mode_groups[SENSOR_GNG_MODE_NORMAL];
	if (next_mode == MODE_GROUP_NONE) {
		err("mode group is none");
		ret = -1;
		return ret;
	}

	mode_info = cis->sensor_info->mode_infos[next_mode];
	next_fast_change_idx = mode_info->setfile_fcm_index;
	if (next_fast_change_idx == GNG_FCI_NONE) {
		dbg_sensor(1, "[%s] fast_change_idx is none", __func__);
		return ret;
	}

	if (cis_data->cur_pattern_mode != SENSOR_TEST_PATTERN_MODE_OFF) {
		dbg_sensor(1, "[%s] cur_pattern_mode (%d)", __func__, cis_data->cur_pattern_mode);
		return ret;
	}

	IXC_MUTEX_LOCK(cis->ixc_lock);

	if (cis_data->stream_on == false
		&& cis_data->seamless_ctl_before_stream.mode == 0) {
		info("[%s] skip update seamless mode in stream off\n", __func__);
		goto p_i2c_unlock;
	}

	cis_data->seamless_ctl_before_stream.mode = 0;

	if (sensor_gng_cis_check_aeb(subdev) == true) {
		is_aeb_changed = true;
		goto p_out;
	}

	sensor_gng_cis_check_12bit(subdev, &next_mode, &next_fast_change_idx);
	sensor_gng_cis_check_lownoise(subdev, &next_mode, &next_fast_change_idx);
	sensor_gng_cis_check_cropped_remosaic(subdev, cur_fast_change_idx,
		&next_mode, &next_fast_change_idx);

	if (cis_data->cur_bayer_pattern != cis_data->pre_bayer_pattern) {
		if (mode != next_mode) {
			ret |= cis->ixc_ops->write16(cis->client, 0x0B32, 0x0100);
			ret |= cis->ixc_ops->write16(cis->client, 0x0B30, next_fast_change_idx);
		}

		ret |= cis->ixc_ops->write16(cis->client, 0x6028, 0x2005);
		ret |= cis->ixc_ops->write16(cis->client, 0x602A, 0x0134);	
		if (cis_data->cur_bayer_pattern) {
			info("[%s] Remosaic off - Tetra Pattern", __func__);
			ret |= cis->ixc_ops->write16(cis->client, 0x6F12, 0x0000);
		} else {
			info("[%s] Remosaic on - Bayer Pattern", __func__);
			ret |= cis->ixc_ops->write16(cis->client, 0x6F12, 0x0200);
		}

		// if (mode == next_mode) {
		// 	ret |= cis->ixc_ops->write16(cis->client, 0x0B32, 0x0100);
		// 	if (cis_data->cur_bayer_pattern)
		// 		ret |= cis->ixc_ops->write16(cis->client, 0x0B30, 0x010A);
		// 	else
		// 		ret |= cis->ixc_ops->write16(cis->client, 0x0B30, 0x0109);
		// }

		is_tetra_changed = true;
	}

	if ((mode == next_mode && cur_fast_change_idx == next_fast_change_idx && !is_tetra_changed)
		|| next_mode == MODE_GROUP_NONE)
		goto p_i2c_unlock;


	if (!is_tetra_changed) {
		if (cis_data->stream_on == true)
			ret |= cis->ixc_ops->write16(cis->client, 0x0B32, 0x0100);

		ret |= cis->ixc_ops->write16(cis->client, 0x0B30, next_fast_change_idx);
	}

	if (ret < 0)
		err("sensor_gng_set_registers fail!!");

	cis_data->sens_config_index_pre = cis_data->sens_config_index_cur;
	cis_data->sens_config_index_cur = next_mode;

	CALL_CISOPS(cis, cis_data_calculation, subdev, next_mode);

p_out:
	info("[%s][%d] pre(%d, %s)->cur(%d, %s)\n",
		__func__, cis_data->sen_vsync_count,
		cis_data->sens_config_index_pre,
		cis->sensor_info->mode_infos[cis_data->sens_config_index_pre]->name,
		cis_data->sens_config_index_cur,
		cis->sensor_info->mode_infos[cis_data->sens_config_index_cur]->name);

	info("[%s][%d] 12bit[%d] LN[%d] ZOOM[%d] AEB[%d] => FCI[0x%x], time %lldus\n",
		__func__, cis_data->sen_vsync_count,
		cis_data->cur_12bit_mode,
		cis_data->cur_lownoise_mode,
		cis_data->cur_remosaic_zoom_ratio,
		cis_data->cur_hdr_mode,
		next_fast_change_idx,
		PABLO_KTIME_US_DELTA_NOW(st));

	cis_data->seamless_mode_changed = true;

p_i2c_unlock:
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	return ret;
}
#endif

int sensor_gng_cis_get_seamless_mode_info(struct v4l2_subdev *subdev)
{
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	int ret = 0, cnt = 0;
	u32 mode;

	if (sensor_gng_mode_groups[SENSOR_GNG_MODE_LN2] != MODE_GROUP_NONE) {
		cis_data->seamless_mode_info[cnt].mode = SENSOR_MODE_LN2;
		sensor_cis_get_mode_info(subdev, sensor_gng_mode_groups[SENSOR_GNG_MODE_LN2],
			&cis_data->seamless_mode_info[cnt]);
		cnt++;
	}

	if (sensor_gng_mode_groups[SENSOR_GNG_MODE_LN4] != MODE_GROUP_NONE) {
		cis_data->seamless_mode_info[cnt].mode = SENSOR_MODE_LN4;
		sensor_cis_get_mode_info(subdev, sensor_gng_mode_groups[SENSOR_GNG_MODE_LN4],
			&cis_data->seamless_mode_info[cnt]);
		cnt++;
	}

	if (sensor_gng_mode_groups[SENSOR_GNG_MODE_IDCG] != MODE_GROUP_NONE) {
		cis_data->seamless_mode_info[cnt].mode = SENSOR_MODE_REAL_12BIT;
		sensor_cis_get_mode_info(subdev, sensor_gng_mode_groups[SENSOR_GNG_MODE_IDCG],
			&cis_data->seamless_mode_info[cnt]);
		cnt++;

		mode = sensor_gng_mode_groups[SENSOR_GNG_MODE_IDCG];
		if (cis->sensor_info->mode_infos[mode]->aeb_support) {
			cis_data->seamless_mode_info[cnt].mode = SENSOR_MODE_REAL_12BIT | SENSOR_MODE_AEB;
			sensor_cis_get_mode_info(subdev, mode, &cis_data->seamless_mode_info[cnt]);
			cnt++;
		}
	}

	if (sensor_gng_mode_groups[SENSOR_GNG_MODE_RMS_CROP] != MODE_GROUP_NONE) {
		cis_data->seamless_mode_info[cnt].mode = SENSOR_MODE_CROPPED_RMS;
		sensor_cis_get_mode_info(subdev, sensor_gng_mode_groups[SENSOR_GNG_MODE_RMS_CROP],
			&cis_data->seamless_mode_info[cnt]);
		cnt++;
	}

	mode = cis->cis_data->sens_config_index_cur;
	if (cis->sensor_info->mode_infos[mode]->aeb_support) {
		cis_data->seamless_mode_info[cnt].mode = SENSOR_MODE_AEB;
		sensor_cis_get_mode_info(subdev, mode, &cis_data->seamless_mode_info[cnt]);
		cnt++;
	}

	cis_data->seamless_mode_cnt = cnt;

	return ret;
}

int sensor_gng_cis_check_aeb_mode(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_device_sensor *device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	const struct sensor_cis_mode_info *mode_info = cis->sensor_info->mode_infos[cis_data->sens_config_index_cur];
	struct sensor_gng_private_data *priv = (struct sensor_gng_private_data *)cis->sensor_info->priv;

	WARN_ON(!device);

	if (is_sensor_check_aeb_mode(device)) {
		IXC_MUTEX_LOCK(cis->ixc_lock);
		if (mode_info->state_12bit != SENSOR_12BIT_STATE_OFF) {
			ret |= sensor_cis_write_registers(subdev, priv->aeb_12bit_image_dt);
			// if (mode_info->state_12bit == SENSOR_12BIT_STATE_PSEUDO_12BIT)
			// 	ret |= sensor_cis_write_registers(subdev, priv->aeb_init_perframe_normal);
			// else
			// 	ret |= sensor_cis_write_registers(subdev, priv->aeb_init_perframe_idcg);
		} else {
			ret |= sensor_cis_write_registers(subdev, priv->aeb_10bit_image_dt);
			// ret |= sensor_cis_write_registers(subdev, priv->aeb_init_perframe_normal);
		}
		IXC_MUTEX_UNLOCK(cis->ixc_lock);
	}

	return ret;
}

int sensor_gng_cis_check_remosaic_mode(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_device_sensor *device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	u32 ex_mode = is_sensor_g_ex_mode(device);

	IXC_MUTEX_LOCK(cis->ixc_lock);
	ret |= cis->ixc_ops->write16(cis->client, 0x6028, 0x2005);
	ret |= cis->ixc_ops->write16(cis->client, 0x602A, 0x0134);
	if (ex_mode == EX_AI_REMOSAIC) {
		ret |= cis->ixc_ops->write16(cis->client, 0x6F12, 0x0000); // Remosaic off - Tetra Pattern
	} else {
		ret |= cis->ixc_ops->write16(cis->client, 0x6F12, 0x0200); // Remosaic on - Bayer Pattern
	}
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	return ret;
}

int sensor_gng_cis_check_vc_mode(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);

	IXC_MUTEX_LOCK(cis->ixc_lock);
	ret |= cis->ixc_ops->write16(cis->client, 0x0260, 0x0001);
	ret |= cis->ixc_ops->write16(cis->client, 0x0264, 0x0206);
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	return ret;
}

int sensor_gng_cis_mode_change(struct v4l2_subdev *subdev, u32 mode)
{
	int ret = 0;
	u32 ex_mode, ex_mode_extra;
	const struct sensor_cis_mode_info *mode_info;
	struct is_device_sensor *device;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
#if IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)
	struct sensor_gng_private_runtime *priv_runtime = (struct sensor_gng_private_runtime *)cis->priv_runtime;
#endif

	device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	WARN_ON(!device);

	if (mode >= cis->sensor_info->mode_count) {
		err("invalid mode(%d)!!", mode);
		ret = -EINVAL;
		goto p_err;
	}

#if IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)
	sensor_gng_cis_set_mode_group(mode);
#endif
	sensor_gng_cis_get_seamless_mode_info(subdev);
	sensor_gng_cis_init_private(subdev);

	ex_mode = is_sensor_g_ex_mode(device);
	ex_mode_extra = is_sensor_g_ex_mode_extra(device);

	sensor_gng_cis_check_vc_mode(subdev);
	sensor_gng_cis_check_remosaic_mode(subdev);
	sensor_gng_cis_check_aeb_mode(subdev);

	IXC_MUTEX_LOCK(cis->ixc_lock);

	sensor_gng_cis_write_aeb_off(subdev);

	info("[%s] sensor mode(%d) ex_mode(%d) ex_mode_extra(%d)\n", __func__, mode, ex_mode, ex_mode_extra);

	mode_info = cis->sensor_info->mode_infos[mode];

#if IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)
	/* Retention mode sensor mode select */
	if (sensor_cis_get_retention_mode(subdev) == SENSOR_RETENTION_ACTIVATED) {
		priv_runtime->load_retention = false;

		if (mode_info->setfile_fcm_index != GNG_FCI_NONE) {
			ret |= sensor_cis_write_registers(subdev, mode_info->setfile_fcm);
			ret |= cis->ixc_ops->write16(cis->client, 0x0B32, 0x0000);
			if (ret < 0) {
				err("sensor_gng_set_registers fail!!");
				goto p_err_i2c_unlock;
			}
		} else {
			info("[%s] not support retention sensor mode(%d)\n", __func__, mode);

			ret |= sensor_cis_write_registers(subdev, mode_info->setfile);

			if (ret < 0) {
				err("sensor_gng_set_registers fail!!");
				goto p_err_i2c_unlock;
			}
		}
	} else
#endif
	{
		info("[%s] not support retention sensor mode(%d)\n", __func__, mode);

		ret |= sensor_cis_write_registers(subdev, mode_info->setfile);

		if (ret < 0) {
			err("sensor_gng_set_registers fail!!");
			goto p_err_i2c_unlock;
		}
	}

	cis_data->sens_config_index_pre = mode;

	cis_data->remosaic_mode = mode_info->remosaic_mode;

	cis_data->pre_lownoise_mode = IS_CIS_LNOFF;
	cis_data->pre_12bit_mode = mode_info->state_12bit;
	cis_data->pre_remosaic_zoom_ratio = 0;
	cis_data->pre_hdr_mode = SENSOR_HDR_MODE_SINGLE;

	if (cis_data->seamless_ctl_before_stream.mode & SENSOR_MODE_LN2)
		cis_data->cur_lownoise_mode = IS_CIS_LN2;
	else if (cis_data->seamless_ctl_before_stream.mode & SENSOR_MODE_LN4)
		cis_data->cur_lownoise_mode = IS_CIS_LN4;
	else
		cis_data->cur_lownoise_mode = IS_CIS_LNOFF;

	if (cis_data->seamless_ctl_before_stream.mode & SENSOR_MODE_REAL_12BIT)
		cis_data->cur_12bit_mode = SENSOR_12BIT_STATE_REAL_12BIT;
	else
		cis_data->cur_12bit_mode = mode_info->state_12bit;

	if (cis_data->seamless_ctl_before_stream.mode & SENSOR_MODE_CROPPED_RMS)
		cis_data->cur_remosaic_zoom_ratio =
			cis_data->seamless_ctl_before_stream.remosaic_crop_zoom_ratio;
	else
		cis_data->cur_remosaic_zoom_ratio = 0;

	if (cis_data->seamless_ctl_before_stream.mode & SENSOR_MODE_AEB)
		cis_data->cur_hdr_mode = SENSOR_HDR_MODE_2AEB_2VC;
	else
		cis_data->cur_hdr_mode = SENSOR_HDR_MODE_SINGLE;

	sensor_cis_set_cur_seamless_ctl(cis_data);

	info("[%s] [SEN_DBG] mode[%d, %s] 12bit[%d] LN[%d] ZOOM[%d] AEB[%d] => setfile_fcm_index[0x%x]\n",
		__func__, mode, cis->sensor_info->mode_infos[mode]->name,
		cis_data->cur_12bit_mode,
		cis_data->cur_lownoise_mode,
		cis_data->cur_remosaic_zoom_ratio,
		cis_data->cur_hdr_mode,
		mode_info->setfile_fcm_index);

p_err_i2c_unlock:
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

p_err:
	/* sensor_gng_cis_log_status(subdev); */

	return ret;
}

int sensor_gng_cis_set_global_setting(struct v4l2_subdev *subdev)
{
	int ret = 0;
#if IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_gng_private_runtime *priv_runtime = (struct sensor_gng_private_runtime *)cis->priv_runtime;
	u32 retention_mode = sensor_cis_get_retention_mode(subdev);

	/* setfile global setting is at camera entrance */
	if (retention_mode == SENSOR_RETENTION_INACTIVE) {
		/* for re-write remosaic cal in sensor_gng_cis_set_cal */
		priv_runtime->eeprom_cal_available = false;
		sensor_gng_cis_set_global_setting_internal(subdev);
		sensor_gng_cis_retention_prepare(subdev);
	} else if (retention_mode == SENSOR_RETENTION_ACTIVATED) {
		sensor_gng_cis_retention_crc_check(subdev);
	} else { /* SENSOR_RETENTION_UNSUPPORTED */
		priv_runtime->eeprom_cal_available = false;
		sensor_gng_cis_set_global_setting_internal(subdev);
	}
#else
	info("[%s] global setting start\n", __func__);
	/* setfile global setting is at camera entrance */
	ret = sensor_gng_cis_set_global_setting_internal(subdev);
	if (ret < 0) {
		err("sensor_gng_set_registers fail!!");
		goto p_err;
	}
	info("[%s] global setting done\n", __func__);
#endif

#if IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)
#else
p_err:
#endif
	return ret;
}


#if IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)
int sensor_gng_cis_retention_prepare(struct v4l2_subdev *subdev)
{
	int ret = 0;
	const struct sensor_cis_mode_info *mode_info;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_gng_private_data *priv = (struct sensor_gng_private_data *)cis->sensor_info->priv;
	struct sensor_gng_private_runtime *priv_runtime = (struct sensor_gng_private_runtime *)cis->priv_runtime;

	info("[%s] E\n", __func__);

#if IS_ENABLED(CIS_CALIBRATION)
	IXC_MUTEX_LOCK(cis->ixc_lock);
	ret |= sensor_gng_cis_set_cal(subdev);
	IXC_MUTEX_UNLOCK(cis->ixc_lock);
	if (ret < 0) {
		err("sensor_gng_cis_set_cal fail!!");
		goto p_err;
	}
#else
	IXC_MUTEX_LOCK(cis->ixc_lock);
	ret |= sensor_cis_write_registers(subdev, priv->skip_download_xtc);
	IXC_MUTEX_UNLOCK(cis->ixc_lock);
	if (ret < 0) {
		err("skip_download_xtc fail!!");
		goto p_err;
	}
#endif

	IXC_MUTEX_LOCK(cis->ixc_lock);
	ret |= sensor_cis_write_registers(subdev, priv->sram_for_fcm);
	ret |= sensor_cis_write_registers(subdev, priv->fcm_init);
	IXC_MUTEX_UNLOCK(cis->ixc_lock);
	if (ret < 0) {
		err("sensor_gng_set_registers fail!!");
		goto p_err;
	}

	ret |= sensor_gng_cis_check_vc_mode(subdev);

	//FAST AE Setting
	IXC_MUTEX_LOCK(cis->ixc_lock);
	ret |= cis->ixc_ops->write16(cis->client, 0x0310, 0x00DD);
	mode_info = cis->sensor_info->mode_infos[GNG_FHD_LN1_RAW10_2040X1532_120FPS_2828MSPS];
	ret |= sensor_cis_write_registers(subdev, mode_info->setfile_fcm);
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	if (priv_runtime->need_stream_on_retention) {
		IXC_MUTEX_LOCK(cis->ixc_lock);
		ret |= cis->ixc_ops->write16(cis->client, 0x0B32, 0x0000);
		ret |= cis->ixc_ops->write16(cis->client, 0x0100, 0x0103); //stream on
		IXC_MUTEX_UNLOCK(cis->ixc_lock);

		sensor_gng_cis_wait_streamon(subdev);

		IXC_MUTEX_LOCK(cis->ixc_lock);
		ret |= cis->ixc_ops->write16(cis->client, 0x0100, 0x0003); //stream off
		IXC_MUTEX_UNLOCK(cis->ixc_lock);

		sensor_gng_cis_wait_streamoff(subdev);
		priv_runtime->need_stream_on_retention = false;
	}

	if (ret < 0) {
		err("cis->ixc_ops->write fail!!");
		goto p_err;
	}

	sensor_cis_set_retention_mode(subdev, SENSOR_RETENTION_ACTIVATED);

	info("[%s] X - retention sensor RAM write done\n", __func__);

p_err:

	return ret;
}

int sensor_gng_cis_retention_crc_check(struct v4l2_subdev *subdev)
{
	int ret = 0;
	u16 crc_check = 0;
	u32 wait_cnt = 0, time_out_cnt = 100;
	// u16 check = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_gng_private_runtime *priv_runtime = (struct sensor_gng_private_runtime *)cis->priv_runtime;

	info("[%s] E\n", __func__);

	IXC_MUTEX_LOCK(cis->ixc_lock);
	/* retention mode CRC check */
	cis->ixc_ops->read16(cis->client, 0x19C2, &crc_check);
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	while (crc_check != 0x0100) {
		usleep_range(3000, 3000);
		wait_cnt++;
		IXC_MUTEX_LOCK(cis->ixc_lock);
		ret |= cis->ixc_ops->read16(cis->client, 0x19C2, &crc_check);
		IXC_MUTEX_UNLOCK(cis->ixc_lock);
		if (wait_cnt >= time_out_cnt) {
			err("crc_check 0x19C2 (0x%x) fail!!, wait_cnt(%d)", crc_check, wait_cnt);
			break;
		}
	}

	if (crc_check == 0x0100) {
		info("[%s] retention SRAM CRC check: pass!\n", __func__);

		/* init pattern */
		cis->ixc_ops->write16(cis->client, 0x0600, 0x0000);
		cis->ixc_ops->write16(cis->client, 0x0620, 0x0000);
	} else {
		info("[%s] retention SRAM CRC check: fail!\n", __func__);

		CALL_CISOPS(cis, cis_log_status, subdev);

		info("retention CRC Check register value: 0x%x\n", crc_check);
		info("[%s] rewrite retention modes to SRAM\n", __func__);

		ret = sensor_gng_cis_set_global_setting_internal(subdev);
		if (ret < 0) {
			err("CRC error recover: rewrite sensor global setting failed");
			goto p_err;
		}

		priv_runtime->eeprom_cal_available = false;

		ret = sensor_gng_cis_retention_prepare(subdev);
		if (ret < 0) {
			err("CRC error recover: retention prepare failed");
			goto p_err;
		}
	}

	info("[%s] X\n", __func__);

p_err:
	return ret;
}
#endif

int sensor_gng_cis_wait_streamon(struct v4l2_subdev *subdev)
{
	int ret = 0;
	int retry_count = 0;
	int max_retry_count = 10;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_gng_private_runtime *priv_runtime = (struct sensor_gng_private_runtime *)cis->priv_runtime;

	info("[%s] E\n", __func__);

	if (priv_runtime->need_stream_on_retention) {
		for (retry_count = 0; retry_count < max_retry_count; retry_count++) {
			ret = sensor_cis_wait_streamon(subdev);
			if (ret < 0) {
				err("wait failed retry %d", retry_count);
			} else {
				break;
			}
		}
		if (ret < 0)
			goto p_err;
	} else {
		ret = sensor_cis_wait_streamon(subdev);
		if (ret < 0)
			goto p_err;
	}

p_err:
	info("[%s] X ret[%d] retry_count[%d]\n", __func__, ret, retry_count);

	return ret;
}

int sensor_gng_cis_wait_streamoff(struct v4l2_subdev *subdev)
{
	int ret = 0;
#if IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)
	u32 wait_cnt = 0, time_out_cnt = 1000;
	u16 check = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
#endif

	info("[%s] E\n", __func__);

	ret = sensor_cis_wait_streamoff(subdev);
	if (ret < 0)
		goto p_err;

#if IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)
	IXC_MUTEX_LOCK(cis->ixc_lock);
	ret |= cis->ixc_ops->read16(cis->client, 0x19C4, &check);
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	wait_cnt = 0;
	while (check != 0x0100) {
		usleep_range(500, 500);
		wait_cnt++;
		IXC_MUTEX_LOCK(cis->ixc_lock);
		ret |= cis->ixc_ops->read16(cis->client, 0x19C4, &check);
		IXC_MUTEX_UNLOCK(cis->ixc_lock);
		if (wait_cnt >= time_out_cnt) {
			err("check 0x19C4 (0x%x) fail!!", check);
			goto p_err;
		}
	}

p_err:
	info("[%s] X, ret[%d] wait_cnt[%d]\n", __func__, ret, wait_cnt);
#else
p_err:
	info("[%s] X, ret[%d]\n", __func__, ret);
#endif

	return ret;
}

int sensor_gng_cis_stream_on(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_device_sensor *device;
	u16 fast_change_idx = 0x00FF;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	// struct sensor_gng_private_data *priv = (struct sensor_gng_private_data *)cis->sensor_info->priv;
	struct sensor_gng_private_runtime *priv_runtime = (struct sensor_gng_private_runtime *)cis->priv_runtime;
	ktime_t st = ktime_get();

	device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	WARN_ON(!device);

	/* update mipi rate */
	is_vendor_set_mipi_clock(device);

	IXC_MUTEX_LOCK(cis->ixc_lock);

	/* EMB Header off */
	ret |= cis->ixc_ops->write8(cis->client, 0x0118, 0x00);

	cis->ixc_ops->read16(cis->client, 0x0B30, &fast_change_idx);

	/* Sensor stream on */
	info("[%s] set_cal_available(%d), FCI(0x%x), vsync_count(%d)\n",
		__func__, priv_runtime->eeprom_cal_available, fast_change_idx, cis_data->sen_vsync_count);
	cis->ixc_ops->write8(cis->client, 0x0100, 0x01);

	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	cis_data->stream_on = true;
	priv_runtime->load_retention = true;

	if (IS_ENABLED(DEBUG_SENSOR_TIME))
		dbg_sensor(1, "[%s] time %lldus", __func__, PABLO_KTIME_US_DELTA_NOW(st));

	return ret;
}

int sensor_gng_cis_stream_off(struct v4l2_subdev *subdev)
{
	int ret = 0;
	u8 cur_frame_count = 0;
	u16 fast_change_idx = 0x00FF;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	ktime_t st = ktime_get();

	if (unlikely(!cis->client)) {
		err("client is NULL");
		ret = -EINVAL;
		goto p_err;
	}

	cis_data->stream_on = false;

	IXC_MUTEX_LOCK(cis->ixc_lock);

	sensor_gng_cis_force_aeb_off(subdev);

	cis->ixc_ops->read8(cis->client, 0x0005, &cur_frame_count);
	cis->ixc_ops->read16(cis->client, 0x0B30, &fast_change_idx);
	info("[%s] frame_count(0x%x), FCI(0x%x), vsync_count(%d)\n",
		__func__, cur_frame_count, fast_change_idx, cis_data->sen_vsync_count);

	cis->ixc_ops->write8(cis->client, 0x0100, 0x00);

	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	if (IS_ENABLED(DEBUG_SENSOR_TIME))
		dbg_sensor(1, "[%s] time %lldus", __func__, PABLO_KTIME_US_DELTA_NOW(st));

p_err:
	return ret;
}

int sensor_gng_cis_set_wb_gain(struct v4l2_subdev *subdev, struct wb_gains wb_gains)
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
		err("sensor_gng_set_registers fail!!");
		goto p_i2c_err;
	}

	if (IS_ENABLED(DEBUG_SENSOR_TIME))
		dbg_sensor(1, "[%s] time %lldus", __func__, PABLO_KTIME_US_DELTA_NOW(st));

p_i2c_err:
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	return ret;
}

int sensor_gng_cis_get_updated_binning_ratio(struct v4l2_subdev *subdev, u32 fcount, u32 *binning_ratio)
{
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	u32 rms_mode, zoom_ratio, remosaic_crop_zoom_ratio;
	unsigned long sflag;
	u32 ref_history_index;
	int sensor_delay = 2;

	if (sensor_gng_mode_groups[SENSOR_GNG_MODE_RMS_CROP] == MODE_GROUP_NONE)
		return 0;

	spin_lock_irqsave(&cis->cis_slock, sflag);

	ref_history_index = (NUM_FRAMES + fcount - sensor_delay) % NUM_FRAMES;

	remosaic_crop_zoom_ratio = cis_data->seamless_history[ref_history_index].remosaic_crop_zoom_ratio;

	if (cis_data->pending_seamless_change == true
		&& cis_data->pending_update_frame_timing == true
		&& fcount == cis_data->pending_seamless_change_vsync_cnt + sensor_delay
		&& cis_data->cur_seamless_ctl.remosaic_crop_zoom_ratio != remosaic_crop_zoom_ratio) {
		info("[%s][F%d][PV%d] wrong request timing detected! [%d:%d]\n",
			__func__, fcount, cis_data->pending_seamless_change_vsync_cnt,
			cis_data->cur_seamless_ctl.remosaic_crop_zoom_ratio,
			remosaic_crop_zoom_ratio);
		remosaic_crop_zoom_ratio = cis_data->cur_seamless_ctl.remosaic_crop_zoom_ratio;
	}

	zoom_ratio = (remosaic_crop_zoom_ratio >> 2) & 0xFF; /* 2 ~ 9 bit : Zoom Value */
	rms_mode = sensor_gng_mode_groups[SENSOR_GNG_MODE_RMS_CROP];

	if (rms_mode)
		*binning_ratio = 1000;

	spin_unlock_irqrestore(&cis->cis_slock, sflag);

	if (cis_data->remosaic_crop_update_vsync_cnt > 0
		&& fcount < cis_data->remosaic_crop_update_vsync_cnt + 2)
		info("[%s][F%d->F%d] pre_zoom_ratio(%d), binning_ratio(%d)\n",
			__func__, fcount, (fcount - sensor_delay), zoom_ratio, *binning_ratio);
	else
		dbg_sensor(1, "[%s][F%d->F%d] pre_zoom_ratio(%d), binning_ratio(%d)\n",
			__func__, fcount, (fcount - sensor_delay), zoom_ratio, *binning_ratio);

	return 0;
}

int sensor_gng_cis_set_test_pattern(struct v4l2_subdev *subdev,
				    struct camera2_sensor_ctl *sensor_ctl)
{
	int ret = 0;
	u32 mode = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;

	mode = cis_data->sens_config_index_cur;

	dbg_sensor(1, "[MOD:D:%d] %s, sensor mode(%d), cur_pattern_mode(%d), testPatternMode(%d)\n",
			cis->id, __func__, mode, cis_data->cur_pattern_mode, sensor_ctl->testPatternMode);

	if (cis_data->cur_pattern_mode != sensor_ctl->testPatternMode) {
		if (sensor_ctl->testPatternMode == SENSOR_TEST_PATTERN_MODE_OFF) {
			info("%s: set DEFAULT pattern! (testpatternmode : %d)\n", __func__, sensor_ctl->testPatternMode);

			IXC_MUTEX_LOCK(cis->ixc_lock);
			cis->ixc_ops->write16(cis->client, 0x0600, 0x0000);
			cis->ixc_ops->write16(cis->client, 0x0620, 0x0000);
			IXC_MUTEX_UNLOCK(cis->ixc_lock);

			cis_data->cur_pattern_mode = sensor_ctl->testPatternMode;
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

			cis_data->cur_pattern_mode = sensor_ctl->testPatternMode;
		}
	}

	return ret;
}

static struct is_cis_ops cis_ops_gng = {
	.cis_init = sensor_gng_cis_init,
	.cis_deinit = sensor_gng_cis_deinit,
	.cis_log_status = sensor_gng_cis_log_status,
	.cis_group_param_hold = sensor_cis_set_group_param_hold,
	.cis_set_global_setting = sensor_gng_cis_set_global_setting,
	.cis_mode_change = sensor_gng_cis_mode_change,
	.cis_stream_on = sensor_gng_cis_stream_on,
	.cis_stream_off = sensor_gng_cis_stream_off,
	.cis_data_calculation = sensor_cis_data_calculation,
	.cis_set_exposure_time = sensor_cis_set_exposure_time,
	.cis_get_min_exposure_time = sensor_cis_get_min_exposure_time,
	.cis_get_max_exposure_time = sensor_cis_get_max_exposure_time,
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
	.cis_wait_streamoff = sensor_gng_cis_wait_streamoff,
	.cis_wait_streamon = sensor_gng_cis_wait_streamon,
	.cis_set_wb_gains = sensor_gng_cis_set_wb_gain,
	.cis_check_rev_on_init = sensor_cis_check_rev_on_init,
	.cis_set_initial_exposure = sensor_cis_set_initial_exposure,
//	.cis_recover_stream_on = sensor_cis_recover_stream_on,
//	.cis_recover_stream_off = sensor_cis_recover_stream_off,
	.cis_set_test_pattern = sensor_gng_cis_set_test_pattern,
#if IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)
	.cis_update_seamless_mode = sensor_gng_cis_update_seamless_mode,
	.cis_seamless_ctl_before_stream = sensor_cis_seamless_ctl_before_stream,
	.cis_wait_seamless_update_delay = sensor_cis_wait_seamless_update_delay,
#endif
	.cis_get_updated_binning_ratio = sensor_gng_cis_get_updated_binning_ratio,
	.cis_set_flip_mode = sensor_cis_set_flip_mode,
};

DEFINE_I2C_DRIVER_PROBE(cis_gng_probe_i2c)
{
	int ret;
	u32 mclk_freq_khz;
	struct is_cis *cis;
	struct is_device_sensor_peri *sensor_peri;
	char const *setfile;
	struct device_node *dnode = client->dev.of_node;
	struct sensor_gng_private_runtime *priv_runtime;
	struct device *dev;

	ret = sensor_cis_probe(client, &(client->dev), &sensor_peri, I2C_TYPE);
	if (ret) {
		probe_info("%s: sensor_cis_probe ret(%d)\n", __func__, ret);
		return ret;
	}

	dev = &client->dev;
	cis = &sensor_peri->cis;
	cis->ctrl_delay = N_PLUS_TWO_FRAME;
	cis->cis_ops = &cis_ops_gng;

	/* belows are depend on sensor cis. MUST check sensor spec */
	cis->bayer_order = OTF_INPUT_ORDER_BAYER_GB_RG;
	cis->use_wb_gain = true;
	cis->reg_addr = &sensor_gng_reg_addr;
	cis->priv_runtime =
			devm_kzalloc(dev, sizeof(struct sensor_gng_private_runtime), GFP_KERNEL);
	if (!cis->priv_runtime) {
		kfree(cis->cis_data);
		kfree(cis->subdev);
		probe_err("cis->priv_runtime is NULL");
		return -ENOMEM;
	}

	priv_runtime = (struct sensor_gng_private_runtime *)cis->priv_runtime;
	priv_runtime->eeprom_cal_available = false;
	priv_runtime->first_entrance = false;
	priv_runtime->need_stream_on_retention = true;

	ret = of_property_read_string(dnode, "setfile", &setfile);
	if (ret) {
		err("setfile index read fail(%d), take default setfile!!", ret);
		setfile = "default";
	}

	mclk_freq_khz = sensor_peri->module->pdata->mclk_freq_khz;

	if (mclk_freq_khz == 19200) {
#ifndef USE_GNG_MIRROR_FLIP
		if (strcmp(setfile, "default") == 0 || strcmp(setfile, "setA") == 0) {
			probe_info("%s setfile_A mclk: 19.2MHz\n", __func__);
			cis->sensor_info = &sensor_gng_info_A_19p2;
		}
#else
		if (strcmp(setfile, "setB") == 0) {
			probe_info("%s setfile_B mclk: 19.2MHz\n", __func__);
			cis->sensor_info = &sensor_gng_info_B_19p2;
		}
#endif
	}

	is_vendor_set_mipi_mode(cis);

	probe_info("%s done\n", __func__);

	return ret;
}

PKV_DEFINE_I2C_DRIVER_REMOVE(cis_gng_remove_i2c)
{
	PKV_DEFINE_I2C_DRIVER_REMOVE_RETURN;
}

static const struct of_device_id sensor_cis_gng_match[] = {
	{
		.compatible = "samsung,exynos-is-cis-gng",
	},
	{},
};
MODULE_DEVICE_TABLE(of, sensor_cis_gng_match);

static const struct i2c_device_id sensor_cis_gng_idt[] = {
	{ SENSOR_NAME, 0 },
	{},
};

static struct i2c_driver sensor_cis_gng_driver = {
	.probe	= cis_gng_probe_i2c,
	.remove	= cis_gng_remove_i2c,
	.driver = {
		.name	= SENSOR_NAME,
		.owner	= THIS_MODULE,
		.of_match_table = sensor_cis_gng_match,
		.suppress_bind_attrs = true,
	},
	.id_table = sensor_cis_gng_idt
};

#ifdef MODULE
module_driver(sensor_cis_gng_driver, i2c_add_driver,
	i2c_del_driver)
#else
static int __init sensor_cis_gng_init(void)
{
	int ret;

	ret = i2c_add_driver(&sensor_cis_gng_driver);
	if (ret)
		err("failed to add %s driver: %d",
			sensor_cis_gng_driver.driver.name, ret);

	return ret;
}
late_initcall_sync(sensor_cis_gng_init);
#endif

MODULE_LICENSE("GPL");
MODULE_SOFTDEP("pre: fimc-is");

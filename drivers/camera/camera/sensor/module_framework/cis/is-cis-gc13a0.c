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
#include <linux/syscalls.h>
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
#include "is-cis-gc13a0.h"
#include "is-cis-gc13a0-setA.h"

#include "is-helper-ixc.h"
#include "interface/is-interface-library.h"

#define SENSOR_NAME "GC13A0"

u32 sensor_gc13a0_cis_calc_gain_code(u32 permile)
{
	return ((permile * 1024) / 1000);
}

u32 sensor_gc13a0_cis_calc_gain_permile(u32 code)
{
	return ((code * 1000 / 1024));
}

int sensor_gc13a0_cis_init(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);

	cis->cis_data->cur_width = cis->sensor_info->max_width;
	cis->cis_data->cur_height = cis->sensor_info->max_height;
	cis->cis_data->low_expo_start = 33000;
	cis->need_mode_change = false;
	cis->long_term_mode.sen_strm_off_on_step = 0;
	cis->long_term_mode.sen_strm_off_on_enable = false;

	cis->cis_data->sens_config_index_pre = SENSOR_GC13A0_MODE_MAX;
	cis->cis_data->sens_config_index_cur = 0;
	CALL_CISOPS(cis, cis_data_calculation, subdev, cis->cis_data->sens_config_index_cur);

	return ret;
}

static const struct is_cis_log log_gc13a0[] = {
	{I2C_READ, 16, 0x0000, 0, "model_id"},
	{I2C_READ, 16, 0x03f0, 0, "rev_number"},
	{I2C_READ, 16, 0x0146, 0, "frame_count"},
	{I2C_READ, 8, 0x0100, 0, "mode_select"},
	{I2C_READ, 16, 0x0136, 0, "0x0136"},
	{I2C_READ, 16, 0x0202, 0, "cit"},
	{I2C_READ, 16, 0x0204, 0, "again"},
	{I2C_READ, 16, 0x0340, 0, "fll"},
	{I2C_READ, 16, 0x0342, 0, "llp"},
	{I2C_READ, 8, 0x3C02, 0, "0x3C02"},
	{I2C_READ, 8, 0x3C03, 0, "0x3C03"},
	{I2C_READ, 8, 0x3C05, 0, "0x3C05"},
	{I2C_READ, 8, 0x3500, 0, "0x3500"},
};

int sensor_gc13a0_cis_log_status(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);

	sensor_cis_log_status(cis, log_gc13a0, ARRAY_SIZE(log_gc13a0), (char *)__func__);

	return ret;
}

int sensor_gc13a0_cis_set_global_setting(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_gc13a0_private_data *priv = NULL;

	priv = (struct sensor_gc13a0_private_data *)cis->sensor_info->priv;

	info("[%s] start\n", __func__);
	ret = sensor_cis_write_registers_locked(subdev, priv->global);
	if (ret < 0) {
		err("global setting fail!!");
		goto p_err;
	}

	info("[%s] done\n", __func__);

p_err:
	return ret;
}

int sensor_gc13a0_cis_mode_change(struct v4l2_subdev *subdev, u32 mode)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	const struct sensor_cis_mode_info *mode_info;

	if (mode >= cis->sensor_info->mode_count) {
		err("invalid mode(%d)!!", mode);
		ret = -EINVAL;
		goto p_err;
	}

	cis->mipi_clock_index_cur = CAM_MIPI_NOT_INITIALIZED;

	info("[%s] sensor mode(%d)\n", __func__, mode);

	mode_info = cis->sensor_info->mode_infos[mode];

	ret = sensor_cis_write_registers_locked(subdev, mode_info->setfile);
	if (ret < 0) {
		err("sensor_gc13a0_set_registers fail!!");
		goto p_err;
	}

	cis->cis_data->seamless_mode_cnt = 0;
	cis->cis_data->sens_config_index_pre = mode;

	info("[%s] mode changed(%d)\n", __func__, mode);

p_err:
	return ret;
}

int sensor_gc13a0_cis_stream_on(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct is_device_sensor *device;
	ktime_t st = ktime_get();

	device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	WARN_ON(!device);

	dbg_sensor(1, "[MOD:D:%d] %s\n", cis->id, __func__);

	is_vendor_set_mipi_clock(device);

	/* Sensor stream on */
	cis->ixc_ops->write8(cis->client, 0x0100, 0x01);
	cis->cis_data->stream_on = true;

	info("%s\n", __func__);

	if (IS_ENABLED(DEBUG_SENSOR_TIME))
		dbg_sensor(1, "[%s] time %lldus\n", __func__, PABLO_KTIME_US_DELTA_NOW(st));

	return ret;
}

int sensor_gc13a0_cis_stream_off(struct v4l2_subdev *subdev)
{
	int ret = 0;
	u16 cur_frame_count = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	ktime_t st = ktime_get();

	dbg_sensor(1, "[MOD:D:%d] %s\n", cis->id, __func__);

	cis->ixc_ops->read16(cis->client, 0x146, &cur_frame_count);
	cis->ixc_ops->write8(cis->client, 0x0100, 0x00);
	info("%s: frame_count(0x%x)\n", __func__, cur_frame_count);

	cis->cis_data->stream_on = false;

	if (IS_ENABLED(DEBUG_SENSOR_TIME))
		dbg_sensor(1, "[%s] time %lldus\n", __func__, PABLO_KTIME_US_DELTA_NOW(st));

	return ret;
}

int sensor_gc13a0_cis_wait_streamoff(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	u32 wait_cnt = 0;
	u8 mipi_status = 0;
	bool isStreaming = 0;

	/* Checking stream off */
	do {
		IXC_MUTEX_LOCK(cis->ixc_lock);
		ret = cis->ixc_ops->read8(cis->client, 0x0180, &mipi_status); /* mipi status */
		IXC_MUTEX_UNLOCK(cis->ixc_lock);

		isStreaming = (mipi_status & (0x1 << 6)) ? 1 : 0; /* 0x0180[6]: 0 streamoff */
		if (!isStreaming)
			break;

		usleep_range(2000, 2100);
		wait_cnt++;

		dbg_sensor(1, "[MOD:D:%d] %s, isStreaming(%d), (wait_limit(%d) < time_out(%d))\n",
				cis->id, __func__, isStreaming, wait_cnt, GC13A0_WAIT_STREAM_OFF_CNT);
	} while (wait_cnt < GC13A0_WAIT_STREAM_OFF_CNT);

	if (wait_cnt < GC13A0_WAIT_STREAM_OFF_CNT)
		info("%s: finished after wait_cnt(%d)\n", __func__, wait_cnt);
	else
		warn("%s: failed, wait_cnt(%d) > time_out_cnt(%d)\n", __func__, wait_cnt, GC13A0_WAIT_STREAM_OFF_CNT);

	return ret;
}

int sensor_gc13a0_cis_wait_streamon(struct v4l2_subdev *subdev)
{
	int ret = 0;
	u32 polling_cnt = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	u16 prev_frame_value = 0;
	u16 cur_frame_value = 0;

	FIMC_BUG(!subdev);

	IXC_MUTEX_LOCK(cis->ixc_lock);
	ret = cis->ixc_ops->read16(cis->client, 0x0146, &prev_frame_value);
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	if (ret < 0) {
		err("i2c transfer fail addr(%x), val(%x), ret = %d\n", 0x0146, prev_frame_value, ret);
		goto p_err;
	}

	/* Checking stream on */
	do {
		IXC_MUTEX_LOCK(cis->ixc_lock);
		ret = cis->ixc_ops->read16(cis->client, 0x0146, &cur_frame_value);
		IXC_MUTEX_UNLOCK(cis->ixc_lock);

		if (ret < 0) {
			err("i2c transfer fail addr(%x), val(0x%x), ret = %d\n", 0x0146, cur_frame_value, ret);
			break;
		}

		if (cur_frame_value != prev_frame_value)
			break;

		usleep_range(2000, 2100);
		polling_cnt++;

		dbg_sensor(1, "[MOD:D:%d] %s, fcount(0x%x), (polling_cnt(%d) < GC13A0_WAIT_STREAM_ON_CNT(%d))\n",
				cis->id, __func__, prev_frame_value, polling_cnt, GC13A0_WAIT_STREAM_ON_CNT);
	} while (polling_cnt < GC13A0_WAIT_STREAM_ON_CNT);

	if (polling_cnt < GC13A0_WAIT_STREAM_ON_CNT)
		info("%s: finished after %d ms\n", __func__, polling_cnt);
	else
		warn("%s: finished : polling timeout occurred after %d ms\n", __func__, polling_cnt);

p_err:
	return ret;
}

static struct is_cis_ops cis_ops = {
	.cis_init = sensor_gc13a0_cis_init,
	.cis_log_status = sensor_gc13a0_cis_log_status,
	.cis_group_param_hold = sensor_cis_set_group_param_hold,
	.cis_set_global_setting = sensor_gc13a0_cis_set_global_setting,
	.cis_mode_change = sensor_gc13a0_cis_mode_change,
	.cis_stream_on = sensor_gc13a0_cis_stream_on,
	.cis_stream_off = sensor_gc13a0_cis_stream_off,
	.cis_wait_streamon = sensor_gc13a0_cis_wait_streamon,
	.cis_wait_streamoff = sensor_gc13a0_cis_wait_streamoff,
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
	.cis_calc_again_code = sensor_gc13a0_cis_calc_gain_code,
	.cis_calc_again_permile = sensor_gc13a0_cis_calc_gain_permile,
	.cis_set_digital_gain = sensor_cis_set_digital_gain,
	.cis_get_digital_gain = sensor_cis_get_digital_gain,
	.cis_get_min_digital_gain = sensor_cis_get_min_digital_gain,
	.cis_get_max_digital_gain = sensor_cis_get_max_digital_gain,
	.cis_calc_dgain_code = sensor_gc13a0_cis_calc_gain_code,
	.cis_calc_dgain_permile = sensor_gc13a0_cis_calc_gain_permile,
	.cis_compensate_gain_for_extremely_br = sensor_cis_compensate_gain_for_extremely_br,
	.cis_check_rev_on_init = sensor_cis_check_rev_on_init,
};

DEFINE_I2C_DRIVER_PROBE(cis_gc13a0_probe_i2c)
{
	int ret;
	struct is_cis *cis;
	struct is_device_sensor_peri *sensor_peri;
	char const *setfile;
	struct device_node *dnode = client->dev.of_node;

	ret = sensor_cis_probe(client, &(client->dev), &sensor_peri, I2C_TYPE);
	if (ret) {
		probe_info("%s: sensor_cis_probe ret(%d)\n", __func__, ret);
		return ret;
	}

	cis = &sensor_peri->cis;
	cis->ctrl_delay = N_PLUS_TWO_FRAME;
	cis->cis_ops = &cis_ops;
	/* belows are depend on sensor cis. MUST check sensor spec */
	cis->bayer_order = OTF_INPUT_ORDER_BAYER_GR_BG;
	cis->reg_addr = &sensor_gc13a0_reg_addr;

	ret = of_property_read_string(dnode, "setfile", &setfile);
	if (ret) {
		err("setfile index read fail(%d), take default setfile!!", ret);
		setfile = "default";
	}

	if (strcmp(setfile, "default") == 0 || strcmp(setfile, "setA") == 0)
		probe_info("%s setfile_A\n", __func__);
	else
		err("%s setfile index out of bound, take default (setfile_A)", __func__);

	cis->sensor_info = &sensor_gc13a0_info_A;
	is_vendor_set_mipi_mode(cis);

	probe_info("%s done\n", __func__);
	return ret;
}

PKV_DEFINE_I2C_DRIVER_REMOVE(cis_gc13a0_remove_i2c)
{
	PKV_DEFINE_I2C_DRIVER_REMOVE_RETURN;
}

static const struct of_device_id sensor_cis_gc13a0_match[] = {
	{
		.compatible = "samsung,exynos-is-cis-gc13a0",
	},
	{},
};
MODULE_DEVICE_TABLE(of, sensor_cis_gc13a0_match);

static const struct i2c_device_id sensor_cis_gc13a0_idt[] = {
	{ SENSOR_NAME, 0 },
	{},
};

static struct i2c_driver sensor_cis_gc13a0_driver = {
	.probe	= cis_gc13a0_probe_i2c,
	.remove	= cis_gc13a0_remove_i2c,
	.driver = {
		.name	= SENSOR_NAME,
		.owner	= THIS_MODULE,
		.of_match_table = sensor_cis_gc13a0_match,
		.suppress_bind_attrs = true,
	},
	.id_table = sensor_cis_gc13a0_idt
};

#ifdef MODULE
module_driver(sensor_cis_gc13a0_driver, i2c_add_driver,
	i2c_del_driver);
#else
static int __init sensor_cis_gc13a0_init(void)
{
	int ret;

	ret = i2c_add_driver(&sensor_cis_gc13a0_driver);
	if (ret)
		err("failed to add %s driver: %d\n",
			sensor_cis_gc13a0_driver.driver.name, ret);

	return ret;
}
late_initcall_sync(sensor_cis_gc13a0_init);
#endif
MODULE_LICENSE("GPL");
MODULE_SOFTDEP("pre: fimc-is");

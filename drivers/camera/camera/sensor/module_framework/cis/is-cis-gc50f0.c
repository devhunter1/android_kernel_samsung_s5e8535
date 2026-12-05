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
#include "is-cis-gc50f0.h"
#include "is-cis-gc50f0-setA.h"

#include "is-helper-ixc.h"
#include "interface/is-interface-library.h"

#define SENSOR_NAME "GC50F0"

static bool lte_enabled = false;
u32 sensor_gc50f0_cis_calc_again_code(u32 permile)
{
	return ((permile * 1024) / 1000);
}

u32 sensor_gc50f0_cis_calc_again_permile(u32 code)
{
	return ((code * 1000 / 1024));
}

u32 sensor_gc50f0_cis_calc_dgain_code(u32 permile)
{
	return ((permile * 8192) / 1000);
}

u32 sensor_gc50f0_cis_calc_dgain_permile(u32 code)
{
	return ((code * 1000) / 8192);
}

int sensor_gc50f0_cis_init(struct v4l2_subdev *subdev)
{
	int ret = 0;
	ktime_t st = ktime_get();
	struct is_cis *cis = sensor_cis_get_cis(subdev);

	cis->cis_data->stream_on = false;
	cis->cis_data->cur_width = cis->sensor_info->max_width;
	cis->cis_data->cur_height = cis->sensor_info->max_height;
	cis->cis_data->low_expo_start = 33000;
	cis->need_mode_change = false;
	cis->long_term_mode.sen_strm_off_on_step = 0;
	cis->long_term_mode.sen_strm_off_on_enable = false;

	cis->cis_data->sens_config_index_pre = SENSOR_GC50F0_MODE_MAX;
	cis->cis_data->sens_config_index_cur = 0;
	CALL_CISOPS(cis, cis_data_calculation, subdev, cis->cis_data->sens_config_index_cur);

	if (IS_ENABLED(CONFIG_DEBUG_SENSOR_TIME))
		dbg_sensor(1, "[%s] time %lldus", __func__, PABLO_KTIME_US_DELTA_NOW(st));

	return ret;
}

static const struct is_cis_log log_gc50f0[] = {
	{I2C_READ, 16, 0x0000, 0, "model_id"},
	{I2C_READ, 8, 0x0002, 0, "rev_number"},
	{I2C_READ, 8, 0x115, 0, "frame_count"},
	{I2C_READ, 8, 0x0100, 0, "mode_select"},
	{I2C_READ, 8, 0x0100, 0, "0x0100"},
	{I2C_READ, 8, 0x0102, 0, "0x0102"},
	{I2C_READ, 16, 0x0136, 0, "0x0136"},
	{I2C_READ, 16, 0x0202, 0, "cit"},
	{I2C_READ, 16, 0x0204, 0, "again"},
	{I2C_READ, 16, 0x0276, 0, "dgain"},
	{I2C_READ, 16, 0x0340, 0, "fll"},
	{I2C_READ, 16, 0x0342, 0, "llp"},
};

int sensor_gc50f0_cis_log_status(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);

	sensor_cis_log_status(cis, log_gc50f0, ARRAY_SIZE(log_gc50f0), (char *)__func__);

	return ret;
}

int sensor_gc50f0_cis_set_global_setting(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct sensor_gc50f0_private_data *priv = NULL;

	priv = (struct sensor_gc50f0_private_data *)cis->sensor_info->priv;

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

int sensor_gc50f0_cis_mode_change(struct v4l2_subdev *subdev, u32 mode)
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
		err("sensor_gc50f0_set_registers fail!!");
		goto p_err;
	}

	cis->cis_data->seamless_mode_cnt = 0;
	cis->cis_data->sens_config_index_pre = mode;

	info("[%s] mode changed(%d)\n", __func__, mode);

p_err:
	return ret;
}

int sensor_gc50f0_cis_stream_on(struct v4l2_subdev *subdev)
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

int sensor_gc50f0_cis_lte_off(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	struct ae_param again, dgain;

	again.long_val = cis_data->auto_exposure[NEXT_FRAME].analog_gain;
	again.short_val = cis_data->auto_exposure[NEXT_FRAME].analog_gain;

	dgain.long_val = cis_data->auto_exposure[NEXT_FRAME].digital_gain;
	dgain.short_val = cis_data->auto_exposure[NEXT_FRAME].digital_gain;

	dbg_sensor(1, "[%d][%s] LTE exit - NEXT_FRAME: analog_gain(%d), digital_gain(%d)\n",
		cis->id, __func__, again.long_val, dgain.long_val);

	ret |= CALL_CISOPS(cis, cis_set_analog_gain, cis->subdev, &again);
	ret |= CALL_CISOPS(cis, cis_set_digital_gain, cis->subdev, &dgain);

	lte_enabled = false;

	IXC_MUTEX_LOCK(cis->ixc_lock);
	ret |= cis->ixc_ops->write16(cis->client, 0x0342, 0x070a);
	ret |= cis->ixc_ops->write16(cis->client, cis->reg_addr->fll, cis->cis_data->frame_length_lines);
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	return ret;
}

int sensor_gc50f0_cis_stream_off(struct v4l2_subdev *subdev)
{
	int ret = 0;
	u8 cur_frame_count = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	ktime_t st = ktime_get();

	dbg_sensor(1, "[MOD:D:%d] %s\n", cis->id, __func__);

	cis->ixc_ops->read8(cis->client, 0x115, &cur_frame_count);
	cis->ixc_ops->write8(cis->client, 0x0230, 0x00); /* Reset LTE Register */

	if (lte_enabled) {
		ret |= sensor_gc50f0_cis_lte_off(subdev);
	}

	cis->ixc_ops->write8(cis->client, 0x0100, 0x00);
	info("%s: frame_count(0x%x)\n", __func__, cur_frame_count);

	cis->cis_data->stream_on = false;

	if (IS_ENABLED(DEBUG_SENSOR_TIME))
		dbg_sensor(1, "[%s] time %lldus\n", __func__, PABLO_KTIME_US_DELTA_NOW(st));

	return ret;
}

int sensor_gc50f0_cis_wait_streamon(struct v4l2_subdev *subdev)
{
	int ret = 0;
	u32 polling_cnt = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	u8 prev_frame_value = 0;
	u8 cur_frame_value = 0;

	IXC_MUTEX_LOCK(cis->ixc_lock);
	ret = cis->ixc_ops->read8(cis->client, 0x115, &prev_frame_value);
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	if (ret < 0) {
		err("i2c transfer fail addr(%x), val(%x), ret = %d\n", 0x115, prev_frame_value, ret);
		goto p_err;
	}

	/* Checking stream on */
	do {
		usleep_range(2000, 2100);
		polling_cnt++;

		IXC_MUTEX_LOCK(cis->ixc_lock);
		ret = cis->ixc_ops->read8(cis->client, 0x115, &cur_frame_value);
		IXC_MUTEX_UNLOCK(cis->ixc_lock);
		if (ret < 0) {
			err("i2c transfer fail addr(%x), val(0x%x), ret = %d\n", 0x115, cur_frame_value, ret);
			break;
		}

		if (cur_frame_value != prev_frame_value)
			break;

		dbg_sensor(1, "[MOD:D:%d] %s, fcount(0x%x), (polling_cnt(%d) < GC50F0_WAIT_STREAM_ON_CNT(%d))\n",
				cis->id, __func__, prev_frame_value, polling_cnt, GC50F0_WAIT_STREAM_ON_CNT);
	} while (polling_cnt < GC50F0_WAIT_STREAM_ON_CNT);

	if (polling_cnt < GC50F0_WAIT_STREAM_ON_CNT)
		info("%s: finished after %d ms\n", __func__, polling_cnt);
	else
		warn("%s: finished : polling timeout occurred after %d ms\n", __func__, polling_cnt);

p_err:
	return ret;
}

int sensor_gc50f0_cis_wait_streamoff(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	u32 wait_cnt = 0;
	u8 curr_frame_count = 0;

	/* Checking stream off */
	do {
		usleep_range(2000, 2100);
		wait_cnt++;

		IXC_MUTEX_LOCK(cis->ixc_lock);
		ret = cis->ixc_ops->read8(cis->client, 0x0115, &curr_frame_count);
		IXC_MUTEX_UNLOCK(cis->ixc_lock);

		if (curr_frame_count == 0xFF)
			break;

		dbg_sensor(1, "[MOD:D:%d] %s, sensor_fcount(0x%x), (wait_limit(%d) < time_out(%d))\n",
				cis->id, __func__, curr_frame_count, wait_cnt, GC50F0_WAIT_STREAM_OFF_CNT);
	} while (wait_cnt < GC50F0_WAIT_STREAM_OFF_CNT);

	if (wait_cnt < GC50F0_WAIT_STREAM_OFF_CNT)
		info("%s: finished after wait_cnt(%d)\n", __func__, wait_cnt);
	else
		warn("%s: failed, wait_cnt(%d) > time_out_cnt(%d)\n", __func__, wait_cnt, GC50F0_WAIT_STREAM_OFF_CNT);

	return ret;
}

int sensor_gc50f0_cis_get_max_digital_gain(struct v4l2_subdev *subdev, u32 *max_dgain)
{
	int ret = 0;
	const struct sensor_cis_mode_info *mode_info;
	cis_shared_data *cis_data;
	u32 mode;
	struct is_cis *cis = sensor_cis_get_cis(subdev);

	WARN_ON(!max_dgain);

	cis_data = cis->cis_data;
	mode = cis_data->sens_config_index_cur;
	mode_info = cis->sensor_info->mode_infos[mode];

	cis_data->max_digital_gain[0] = mode_info->max_digital_gain + 1;
	cis_data->max_digital_gain[1] = CALL_CISOPS(cis, cis_calc_dgain_permile, cis_data->max_digital_gain[0]);

	*max_dgain = cis_data->max_digital_gain[1];

	dbg_sensor(1, "%s [%d][%s] code %d, permile %d\n", __func__, cis->id,
		cis->sensor_info->name, cis_data->max_digital_gain[0], cis_data->max_digital_gain[1]);

	return ret;
}

int sensor_gc50f0_cis_get_digital_gain(struct v4l2_subdev *subdev, u32 *dgain)
{
	int ret = 0;
	u16 digital_gain = 0;
	u8 dig_gain_x8 = 0;
	u32 dgain_val = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);

	WARN_ON(!dgain);

	IXC_MUTEX_LOCK(cis->ixc_lock);
	ret = cis->ixc_ops->read8(cis->client, 0x0275, &dig_gain_x8);
	ret |= cis->ixc_ops->read16(cis->client, cis->reg_addr->dgain, &digital_gain);
	if (ret < 0)
		goto p_err_i2c_unlock;

	dgain_val = (dig_gain_x8 << 16 | digital_gain);

	*dgain = CALL_CISOPS(cis, cis_calc_dgain_permile, dgain_val);

	dbg_sensor(1, "%s [%d][%s] cur_dgain = x%d.%03d, digital_gain(%#x)\n",
			__func__, cis->id, cis->sensor_info->name, (*dgain / 1000), (*dgain % 1000), dgain_val);

p_err_i2c_unlock:
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	return ret;
}

int sensor_gc50f0_cis_set_digital_gain(struct v4l2_subdev *subdev, struct ae_param *dgain)
{
	int ret = 0;
	cis_shared_data *cis_data;
	u32 long_dgain = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);

	WARN_ON(!dgain);

	cis_data = cis->cis_data;
	cis_data->last_dgain = *dgain;

	/* dgain->long_val & dgain->val are union values*/
	long_dgain = (u32)CALL_CISOPS(cis, cis_calc_dgain_code, dgain->long_val);

	if (long_dgain < cis_data->min_digital_gain[0]) {
		info("[%s] not proper long_gain value, reset to min_digital_gain\n", __func__);
		long_dgain = cis_data->min_digital_gain[0];
	}

	if (long_dgain > cis_data->max_digital_gain[0]) {
		info("[%s] not proper long_gain value, reset to max_digital_gain\n", __func__);
		long_dgain = cis_data->max_digital_gain[0];
	}

	IXC_MUTEX_LOCK(cis->ixc_lock);
	ret = cis->ixc_ops->write8(cis->client, 0x0275, long_dgain >> 16);
	ret = cis->ixc_ops->write16(cis->client, cis->reg_addr->dgain, long_dgain & 0xFFFF);
	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	dbg_sensor(1, "%s [%d][%d][%s] SS_CTL L[%d] S[%d] => D_GAIN_L[%#x]\n",
		__func__, cis->id, cis_data->sen_vsync_count, cis->sensor_info->name,
		dgain->long_val, dgain->short_val, long_dgain);

	return ret;
}

bool sensor_gc50f0_cis_check_lte(struct v4l2_subdev *subdev, u32 input_duration)
{
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;

	if (cis->cis_data->stream_on == false)
		return false;

	if (cis_data->is_data.scene_mode != AA_SCENE_MODE_HYPERLAPSE)
		return false;

	if (input_duration > 400000) {
		dbg_sensor(1, "[%d][%s][%d] enable LTE : input_duration(%d)\n",
			cis->id, __func__, cis_data->sen_vsync_count, input_duration);
		return true;
	}

	return false;
}

/* only in case of Night hyperlapse*/
int sensor_gc50f0_cis_lte_on(struct v4l2_subdev *subdev, u32 frame_duration, u32 input_duration)
{
	int ret = 0;
	u64 pclk_khz = 0;
	u32 min_fine_int = 0;
	const struct sensor_cis_mode_info *mode_info;
	unsigned int mode = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;
	u16 cit = 0, hts = 0, vts = 0;
	u32 max_coarse;

	mode = cis_data->sens_config_index_cur;
	mode_info = cis->sensor_info->mode_infos[mode];

	if (cis->cis_data->stream_on == false) {
		info("[%s][%d] already stream off input_duration(%d)\n",
			__func__, cis->cis_data->sen_vsync_count, input_duration);
		return ret;
	}

	min_fine_int = cis_data->min_fine_integration_time;
	pclk_khz = cis_data->pclk / (1000);

	// Initialize to default normal mode values
	hts = cis_data->line_length_pck;
	vts = cis_data->frame_length_lines;

	if (frame_duration >= 1400000 && frame_duration <= 1600000) { //for 45x hyperlapse night
		hts = 0x1520;
		vts = 0xea18;
	} else if (frame_duration >= 490000 && frame_duration <= 530000) { //for 15x hyperlapse night
		hts = 0x1520;
		vts = 0x4E08;
	}

	cit = ((input_duration * pclk_khz) / 1000 - min_fine_int) / (2 * hts);
	cit = ALIGN_DOWN(cit, mode_info->align_cit);

	dbg_sensor(1, "[%d][%s][%d] frame_duration(%dms), exposure(%d), cit(0x%x)\n",
		cis->id, __func__, cis_data->sen_vsync_count, (frame_duration / 1000), input_duration, cit);

	if (cit < cis_data->min_coarse_integration_time) {
		dbg_sensor(1, "%s [%d][%d][%s] cit(%d) min(%d)\n",
			__func__, cis->id, cis_data->sen_vsync_count, cis->sensor_info->name,
			cit, cis_data->min_coarse_integration_time);
		cit = cis_data->min_coarse_integration_time;
	}

	if (hts != cis_data->line_length_pck || vts != cis_data->frame_length_lines) {
		max_coarse = vts - cis_data->max_margin_coarse_integration_time;
	} else {
		max_coarse = cis_data->max_coarse_integration_time;
	}

	if (cit > max_coarse) {
		dbg_sensor(1, "%s [%d][%d][%s] cit(%d) max(%d)\n",
			__func__, cis->id, cis_data->sen_vsync_count, cis->sensor_info->name,
			cit, max_coarse);
		cit = max_coarse;
	}

	if (!lte_enabled) { //Only first frame of hyperlapse

		// Use ISP-calculated auto-exposure values for LTE conditions
		struct ae_param again, dgain;

		/* stream off */
		sensor_gc50f0_cis_stream_off(subdev);
		sensor_gc50f0_cis_wait_streamoff(subdev);

		again.long_val = cis_data->auto_exposure[NEXT_FRAME].analog_gain;
		again.short_val = cis_data->auto_exposure[NEXT_FRAME].analog_gain;

		dgain.long_val = cis_data->auto_exposure[NEXT_FRAME].digital_gain;
		dgain.short_val = cis_data->auto_exposure[NEXT_FRAME].digital_gain;

		dbg_sensor(1, "[%d][%s] LTE entry - NEXT_FRAME gains: analog(%d), digital(%d)\n",
			cis->id, __func__, again.long_val, dgain.long_val);

		ret |= CALL_CISOPS(cis, cis_set_analog_gain, cis->subdev, &again);

		ret |= CALL_CISOPS(cis, cis_set_digital_gain, cis->subdev, &dgain);

		IXC_MUTEX_LOCK(cis->ixc_lock);

		ret |= cis->ixc_ops->write8(cis->client, 0x0084, 0x01); // LTE mode

		/* HTS */
		ret |= cis->ixc_ops->write16(cis->client, 0x0342, hts);

		/* VTS */
		ret |= cis->ixc_ops->write16(cis->client, cis->reg_addr->fll, vts);

		/* CIT */
		ret |= cis->ixc_ops->write16(cis->client, cis->reg_addr->cit, cit);
		IXC_MUTEX_UNLOCK(cis->ixc_lock);

		/* stream on */
		sensor_gc50f0_cis_stream_on(subdev);
		sensor_gc50f0_cis_wait_streamon(subdev);
	} else {
		IXC_MUTEX_LOCK(cis->ixc_lock);
		/* CIT */
		ret |= cis->ixc_ops->write16(cis->client, cis->reg_addr->cit, cit);
		IXC_MUTEX_UNLOCK(cis->ixc_lock);
	}

	lte_enabled = true;
	return ret;
}

int sensor_gc50f0_cis_set_frame_duration(struct v4l2_subdev *subdev, u32 frame_duration)
{
	int ret = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	cis_shared_data *cis_data = cis->cis_data;

	if (frame_duration < cis_data->min_frame_us_time) {
		dbg_sensor(1, "frame duration is less than min(%d)\n", frame_duration);
		frame_duration = cis_data->min_frame_us_time;
	}

	if (sensor_gc50f0_cis_check_lte(subdev, frame_duration) == true) {
		cis_data->cur_frame_us_time = frame_duration;
		cis_data->last_frame_duration = frame_duration;
	} else {
		ret |= sensor_cis_set_frame_duration(subdev, frame_duration);
	}

	return ret;
}

int sensor_gc50f0_cis_set_exposure_time(struct v4l2_subdev *subdev, struct ae_param *target_exposure)
{
	int ret = 0;
	const struct sensor_cis_mode_info *mode_info;
	cis_shared_data *cis_data;
	unsigned int mode = 0;
	u64 pclk_khz = 0;
	u32 cit = 0;
	u32 line_length_pck = 0;
	u32 min_fine_int = 0;
	u32 input_duration;
	u8 cit_shifter = 0;
	u32 lte_cit = 0;
	struct is_cis *cis = sensor_cis_get_cis(subdev);
	struct ae_param exp;

	if (target_exposure->val <= 0) {
		err("invalid target exposure(%d)", target_exposure->val);
		ret = -EINVAL;
		goto p_err;
	}

	cis_data = cis->cis_data;
	cis_data->last_exp = *target_exposure;
	exp = *target_exposure;

	mode = cis_data->sens_config_index_cur;
	mode_info = cis->sensor_info->mode_infos[mode];

	line_length_pck = cis_data->line_length_pck;

	/* Skip exposure update from AE thread during LTE mode */
	if (cis->long_term_mode.sen_strm_off_on_enable && cis_data->stream_on) {
		dbg_sensor(1, "[%s] skip exposure update during LTE mode\n", __func__);
		return 0;
	}
	input_duration = exp.val;

	/* For night hyperlpase */
	if ((cis_data->is_data.scene_mode == AA_SCENE_MODE_HYPERLAPSE) && (cis_data->cur_frame_us_time > 400000)) {
		ret |= sensor_gc50f0_cis_lte_on(subdev, cis_data->cur_frame_us_time, input_duration);
		return ret;
	}

	cit_shifter = sensor_cis_get_duration_shifter(cis, input_duration);
	exp.val >>= cit_shifter;

	pclk_khz = cis_data->pclk / (1000);
	min_fine_int = cis_data->min_fine_integration_time;

	cit = ((exp.val * pclk_khz) / 1000 - min_fine_int) / line_length_pck;
	cit = ALIGN_DOWN(cit, mode_info->align_cit);
	CALL_CISOPS(cis, cis_adjust_cit_for_extremely_br, subdev, &cit);
	if (cit < cis_data->min_coarse_integration_time) {
		dbg_sensor(1, "%s [%d][%d][%s] cit(%d) min(%d)\n",
			__func__, cis->id, cis_data->sen_vsync_count, cis->sensor_info->name,
			cit, cis_data->min_coarse_integration_time);
		cit = cis_data->min_coarse_integration_time;
	}

	if (cit > cis_data->max_coarse_integration_time) {
		dbg_sensor(1, "%s [%d][%d][%s] cit(%d) max(%d)\n",
			__func__, cis->id, cis_data->sen_vsync_count, cis->sensor_info->name,
			cit, cis_data->max_coarse_integration_time);
		cit = cis_data->max_coarse_integration_time;
	}

	IXC_MUTEX_LOCK(cis->ixc_lock);

	if (cis->reg_addr->cit_shifter > 0 && cit_shifter > 0) {
		ret |= cis->ixc_ops->write8(cis->client, 0x0084, 0x01);
	}

	ret |= cis->ixc_ops->write16(cis->client, cis->reg_addr->cit, cit);

	if (cis->reg_addr->cit_shifter > 0) {
		if (cit_shifter > 0) {
			lte_cit = (((pclk_khz * input_duration) / 1000) / line_length_pck) - cit;
			lte_cit = ALIGN_DOWN(lte_cit, mode_info->align_cit);

			ret |= cis->ixc_ops->write8(cis->client, cis->reg_addr->cit_shifter, lte_cit >> 16);
			ret |= cis->ixc_ops->write16(cis->client, cis->reg_addr->cit_shifter + 1, lte_cit & 0xFFFF);
			ret |= cis->ixc_ops->write8(cis->client, 0x0230, 0xc);
		} else {
			ret |= cis->ixc_ops->write8(cis->client, 0x0230, 0x00); /* Reset LTE Register */
		}
	}

	IXC_MUTEX_UNLOCK(cis->ixc_lock);

	if (exp.val != target_exposure->val)
		dbg_sensor(1, "%s [%d][%d][%s] SS_CTL input - L[%d]\n",
			__func__, cis->id, cis_data->sen_vsync_count, cis->sensor_info->name,
			target_exposure->val);

	dbg_sensor(1, "%s [%d][%d][%s] SS_CTL L[%d] => FLL[%#x] CIT[%#x] LTE_CIT[%#x]\n",
		__func__, cis->id, cis_data->sen_vsync_count, cis->sensor_info->name,
		exp.val,
		cis_data->frame_length_lines, cit, lte_cit);

p_err:
	return ret;
}

static struct is_cis_ops cis_ops = {
	.cis_init = sensor_gc50f0_cis_init,
	.cis_log_status = sensor_gc50f0_cis_log_status,
	.cis_group_param_hold = sensor_cis_set_group_param_hold,
	.cis_set_global_setting = sensor_gc50f0_cis_set_global_setting,
	.cis_mode_change = sensor_gc50f0_cis_mode_change,
	.cis_stream_on = sensor_gc50f0_cis_stream_on,
	.cis_stream_off = sensor_gc50f0_cis_stream_off,
	.cis_wait_streamon = sensor_gc50f0_cis_wait_streamon,
	.cis_wait_streamoff = sensor_gc50f0_cis_wait_streamoff,
	.cis_data_calculation = sensor_cis_data_calculation,
	.cis_set_exposure_time = sensor_gc50f0_cis_set_exposure_time,
	.cis_get_min_exposure_time = sensor_cis_get_min_exposure_time,
	.cis_get_max_exposure_time = sensor_cis_get_max_exposure_time,
	.cis_adjust_frame_duration = sensor_cis_adjust_frame_duration,
	.cis_set_frame_duration = sensor_gc50f0_cis_set_frame_duration,
	.cis_set_frame_rate = sensor_cis_set_frame_rate,
	.cis_adjust_analog_gain = sensor_cis_adjust_analog_gain,
	.cis_set_analog_gain = sensor_cis_set_analog_gain,
	.cis_get_analog_gain = sensor_cis_get_analog_gain,
	.cis_get_min_analog_gain = sensor_cis_get_min_analog_gain,
	.cis_get_max_analog_gain = sensor_cis_get_max_analog_gain,
	.cis_calc_again_code = sensor_gc50f0_cis_calc_again_code,
	.cis_calc_again_permile = sensor_gc50f0_cis_calc_again_permile,
	.cis_set_digital_gain = sensor_gc50f0_cis_set_digital_gain,
	.cis_get_digital_gain = sensor_gc50f0_cis_get_digital_gain,
	.cis_get_min_digital_gain = sensor_cis_get_min_digital_gain,
	.cis_get_max_digital_gain = sensor_gc50f0_cis_get_max_digital_gain,
	.cis_calc_dgain_code = sensor_gc50f0_cis_calc_dgain_code,
	.cis_calc_dgain_permile = sensor_gc50f0_cis_calc_dgain_permile,
	.cis_compensate_gain_for_extremely_br = sensor_cis_compensate_gain_for_extremely_br,
	.cis_check_rev_on_init = sensor_cis_check_rev_on_init,
};

DEFINE_I2C_DRIVER_PROBE(cis_gc50f0_probe_i2c)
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
	cis->bayer_order = OTF_INPUT_ORDER_BAYER_GB_RG;
	cis->reg_addr = &sensor_gc50f0_reg_addr;

	ret = of_property_read_string(dnode, "setfile", &setfile);
	if (ret) {
		err("setfile index read fail(%d), take default setfile!!", ret);
		setfile = "default";
	}

	if (strcmp(setfile, "default") == 0 || strcmp(setfile, "setA") == 0)
		probe_info("%s setfile_A\n", __func__);
	else
		err("%s setfile index out of bound, take default (setfile_A)", __func__);

	cis->sensor_info = &sensor_gc50f0_info_A;
	is_vendor_set_mipi_mode(cis);

	probe_info("%s done\n", __func__);
	return ret;
}

PKV_DEFINE_I2C_DRIVER_REMOVE(cis_gc50f0_remove_i2c)
{
	PKV_DEFINE_I2C_DRIVER_REMOVE_RETURN;
}

static const struct of_device_id sensor_cis_gc50f0_match[] = {
	{
		.compatible = "samsung,exynos-is-cis-gc50f0",
	},
	{},
};
MODULE_DEVICE_TABLE(of, sensor_cis_gc50f0_match);

static const struct i2c_device_id sensor_cis_gc50f0_idt[] = {
	{ SENSOR_NAME, 0 },
	{},
};

static struct i2c_driver sensor_cis_gc50f0_driver = {
	.probe	= cis_gc50f0_probe_i2c,
	.remove	= cis_gc50f0_remove_i2c,
	.driver = {
		.name	= SENSOR_NAME,
		.owner	= THIS_MODULE,
		.of_match_table = sensor_cis_gc50f0_match,
		.suppress_bind_attrs = true,
	},
	.id_table = sensor_cis_gc50f0_idt
};

#ifdef MODULE
module_driver(sensor_cis_gc50f0_driver, i2c_add_driver,
	i2c_del_driver);
#else
static int __init sensor_cis_gc50f0_init(void)
{
	int ret;

	ret = i2c_add_driver(&sensor_cis_gc50f0_driver);
	if (ret)
		err("failed to add %s driver: %d\n",
			sensor_cis_gc50f0_driver.driver.name, ret);

	return ret;
}
late_initcall_sync(sensor_cis_gc50f0_init);
#endif
MODULE_LICENSE("GPL");
MODULE_SOFTDEP("pre: fimc-is");

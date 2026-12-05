// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos5 SoC series Flash driver
 *
 *
 * Copyright (c) 2014 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/gpio.h>

#include "is-flash.h"

static int flash_normalize_strength(struct is_flash *flash, u32 intensity)
{
	int real_intensity = 0;
	enum aa_ae_flashmode aeflashMode = flash->flash_data.aeflashMode;
	int level_index;
	int normalized_strength = 0;
	int strength_level_count = 0;

	if (intensity == 0)
		return 0;

	if (aeflashMode == AA_FLASHMODE_CAPTURE)
		strength_level_count = flash->flash_strength_level_count;
	else
		strength_level_count = flash->torch_strength_level_count;

	for (level_index = 0; level_index < strength_level_count; level_index++) {
		normalized_strength =
			FLASH_NORMALIZED_STRENGH_MAX * (level_index + 1) / strength_level_count;
		if (intensity <= normalized_strength)
			break;
	}

	if (level_index >= strength_level_count) {
		err("abnormal intensity(%d) -> default(MAX)", intensity);
		level_index = strength_level_count - 1;
	}

	switch (aeflashMode) {
	case AA_FLASHMODE_ON_ALWAYS: /*TORCH mode*/
	case AA_FLASHMODE_ON:
		real_intensity = flash->torch_strength_level[level_index];
		break;
	case AA_FLASHMODE_CAPTURE: /*Main flash mode*/
		real_intensity = flash->flash_strength_level[level_index];
		break;
	default:
		break;
	}

	info("[%s] (%d) -> (%d)mA\n", __func__, intensity, real_intensity);

	return real_intensity;
}

struct is_flash *get_flash(struct v4l2_subdev *subdev)
{
	struct is_flash *flash = NULL;

	WARN_ON(!subdev);

	flash = (struct is_flash *)v4l2_get_subdevdata(subdev);

	WARN_ON(!flash);

	return flash;
}
EXPORT_SYMBOL_GPL(get_flash);

int flash_init(struct v4l2_subdev *subdev, u32 val)
{
	int ret = 0;
	struct is_flash *flash = get_flash(subdev);

	flash->flash_data.mode = CAM2_FLASH_MODE_OFF;
	flash->flash_data.intensity = 100; /* TODO: Need to figure out min/max range */
	flash->flash_data.firing_time_us = 1 * 1000 * 1000; /* Max firing time is 1sec */
	flash->flash_data.flash_fired = false;

	CALL_FLASHOPS(flash, gpio_init, subdev);
	CALL_FLASHOPS(flash, flash_control, subdev, 0, false);

	return ret;
}
EXPORT_SYMBOL_GPL(flash_init);

int flash_s_ctrl(struct v4l2_subdev *subdev, struct v4l2_control *ctrl)
{
	int ret = 0;
	struct is_flash *flash = get_flash(subdev);

	switch (ctrl->id) {
	case V4L2_CID_FLASH_SET_INTENSITY:
		/* TODO : Check min/max intensity */
		dbg_flash("[%s] V4L2_CID_FLASH_SET_INTENSITY : ctrl->value(%d)\n", __func__,
			  ctrl->value);
		if (ctrl->value < 0) {
			err("failed to flash set intensity(%d)", ctrl->value);
			ret = -EINVAL;
			goto p_err;
		}
		flash->flash_data.intensity = ctrl->value;
		break;
	case V4L2_CID_FLASH_SET_FIRING_TIME:
		/* TODO : Check min/max firing time */
		dbg_flash("[%s] V4L2_CID_FLASH_SET_FIRING_TIME : ctrl->value(%d)\n", __func__,
			  ctrl->value);
		if (ctrl->value < 0) {
			err("failed to flash set firing time(%d)", ctrl->value);
			ret = -EINVAL;
			goto p_err;
		}
		flash->flash_data.firing_time_us = ctrl->value;
		break;
	case V4L2_CID_FLASH_SET_FIRE:
		dbg_flash("[%s] V4L2_CID_FLASH_SET_FIRE : ctrl->value(%d)\n", __func__,
			  ctrl->value);
		ret = CALL_FLASHOPS(flash, set_fire, subdev, ctrl->value);
		if (ret) {
			err("set_fire(mode:%d, val:%d) is fail(%d)", (int)flash->flash_data.mode,
			    ctrl->value, ret);
			ret = -EINVAL;
			goto p_err;
		}
		break;
	case V4L2_CID_FLASH_SET_TORCH_PRE_CONFIG:
		dbg_flash("[%s] V4L2_CID_FLASH_SET_TORCH_PRE_CONFIG : ctrl->value(%d)\n", __func__,
			  ctrl->value);
		ret = CALL_FLASHOPS(flash, set_torch_pre_config, subdev, ctrl->value);
		if (ret) {
			err("set_torch_pre_config fail(%d)", ctrl->value);
			ret = -EINVAL;
			goto p_err;
		}
		break;
	default:
		err("err!!! Unknown CID(%#x)", ctrl->id);
		ret = -EINVAL;
		goto p_err;
	}

p_err:
	return ret;
}

long flash_ioctl(struct v4l2_subdev *subdev, unsigned int cmd, void *arg)
{
	int ret = 0;
	struct v4l2_control *ctrl;

	ctrl = (struct v4l2_control *)arg;
	switch (cmd) {
	case SENSOR_IOCTL_FLS_S_CTRL:
		ret = flash_s_ctrl(subdev, ctrl);
		if (ret) {
			err("err!!! flash_gpio_s_ctrl failed(%d)", ret);
			goto p_err;
		}
		break;
	case SENSOR_IOCTL_FLS_G_CTRL:
		break;
	default:
		err("err!!! Unknown command(%#x)", cmd);
		ret = -EINVAL;
		goto p_err;
	}
p_err:
	return (long)ret;
}
EXPORT_SYMBOL_GPL(flash_ioctl);

int control_flash_gpio(u32 gpio, int val)
{
	int ret = 0;

	if (gpio_is_valid(gpio)) {
		ret = gpio_request(gpio, NULL);
		if (ret < 0) {
			err("gpio request fail(%d)", gpio);
			return ret;
		}
		gpio_set_value(gpio, val);
		gpio_free(gpio);
	}

	return ret;
}
EXPORT_SYMBOL_GPL(control_flash_gpio);

int flash_set_fire(struct v4l2_subdev *subdev, u32 intensity)
{
	int ret = 0;
	struct is_flash *flash = get_flash(subdev);
	enum flash_mode mode = flash->flash_data.mode;

	mutex_lock(&flash->control_lock);

	info("[%s] mode = %s, intensity = %d\n", __func__,
	     mode == CAM2_FLASH_MODE_OFF    ? "OFF" :
	     mode == CAM2_FLASH_MODE_SINGLE ? "FLASH" :
					      "TORCH",
	     intensity);

	if ((flash->torch_strength_level_count && mode == CAM2_FLASH_MODE_TORCH) ||
	    (flash->flash_strength_level_count && mode == CAM2_FLASH_MODE_SINGLE))
		intensity = flash_normalize_strength(flash, intensity);

	CALL_FLASHOPS(flash, set_torch_pre_config, subdev, intensity);

	if (mode == CAM2_FLASH_MODE_OFF)
		ret = CALL_FLASHOPS(flash, flash_control, subdev, 0, false);
	else
		ret = CALL_FLASHOPS(flash, flash_control, subdev, intensity, true);

	mutex_unlock(&flash->control_lock);

	if (ret)
		err("flash_control fail");

	return ret;
}
EXPORT_SYMBOL_GPL(flash_set_fire);

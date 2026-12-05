/*
 * Samsung Exynos5 SoC series Flash driver
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/leds-aw36518.h>

#include "is-flash.h"

extern int aw36518_create_sysfs(struct class*);

static int sensor_aw36518_flash_control(struct v4l2_subdev *subdev, u32 intensity, bool on)
{
	struct is_flash *flash = get_flash(subdev);
	enum flash_mode mode = flash->flash_data.mode;
	int ret = 0;

	info("[%s] mode = %s, intensity = %d\n", __func__,
		mode == CAM2_FLASH_MODE_OFF ? "OFF" :
		mode == CAM2_FLASH_MODE_SINGLE ? "FLASH" : "TORCH",
		intensity);

	if (on) {
		switch (mode) {
		case CAM2_FLASH_MODE_SINGLE:
			ret = aw36518_fled_mode_ctrl(AW36518_FLED_MODE_MAIN_FLASH, intensity);
			break;
		case CAM2_FLASH_MODE_TORCH:
			ret = aw36518_fled_mode_ctrl(AW36518_FLED_MODE_TORCH_FLASH, 0);
			break;
		default:
			err("Invalid flash mode");
			aw36518_fled_mode_ctrl(AW36518_FLED_MODE_OFF, 0);
			control_flash_gpio(flash->flash_gpio, 0);
			ret = -EINVAL;
			break;
		}
	} else {
		ret = aw36518_fled_mode_ctrl(AW36518_FLED_MODE_OFF, 0);
	}

	return ret;
}

static int sensor_aw36518_gpio_init(struct v4l2_subdev *subdev)
{
	struct is_flash *flash = get_flash(subdev);
	int ret = 0;

	if (gpio_is_valid(flash->flash_gpio)) {
		ret = gpio_request_one(flash->flash_gpio, GPIOF_OUT_INIT_LOW, "CAM_FLASH_GPIO_OUTPUT");
		if (ret)
			err("Failed to gpio request(%d)", ret);
		else
			gpio_free(flash->flash_gpio);
	}

	return ret;
}

static int sensor_aw36518_set_torch_pre_config(struct v4l2_subdev *subdev, u32 intensity)
{
	int ret = 0;
	struct is_flash *flash = get_flash(subdev);
	enum aa_ae_flashmode aeflashMode = flash->flash_data.aeflashMode;

	dbg_flash("[%s] aeflashMode(%d), intensity(%d)\n",
		__func__, aeflashMode, intensity);

	switch (aeflashMode) {
	case AA_FLASHMODE_ON_ALWAYS: /*TORCH mode*/
		if (flash->flash_data.fixed_movie_currrent) {
			info("[%s] fixed_movie_currrent(%d -> %d)\n",
				__func__, intensity, flash->flash_data.fixed_movie_currrent);
			intensity = flash->flash_data.fixed_movie_currrent;
		}

		aw36518_set_torch_current(AW36518_TORCH_RECORDING, intensity);
		break;
	case AA_FLASHMODE_ON:
		aw36518_set_torch_current(AW36518_TORCH_PREFLASH, 0);
		break;
	case AA_FLASHMODE_CAPTURE: /*Main flash mode*/
		break;
	case AA_FLASHMODE_OFF: /*OFF mode*/
		break;
	default:
		break;
	}
	return ret;
}

static const struct v4l2_subdev_core_ops core_ops = {
	.init = flash_init,
	.ioctl = flash_ioctl,
};

static const struct v4l2_subdev_ops subdev_ops = {
	.core = &core_ops,
};

static struct is_flash_ops flash_ops_aw36518 = {
	.gpio_init = sensor_aw36518_gpio_init,
	.flash_control = sensor_aw36518_flash_control,
	.set_fire = flash_set_fire,
	.set_torch_pre_config = sensor_aw36518_set_torch_pre_config,
};

static int flash_aw36518_probe(struct device *dev, struct i2c_client *client)
{
	int ret = 0;
	struct is_core *core;
	struct v4l2_subdev *subdev_flash;
	struct is_device_sensor *device;
	struct is_flash *flash;
	struct device_node *dnode;
	struct class *camera_class;
	const u32 *sensor_id_spec;
	u32 sensor_id_len;
	u32 sensor_id[IS_SENSOR_COUNT];
	int i;

	FIMC_BUG(!dev);

	probe_info("%s start\n", __func__);
	dnode = dev->of_node;

	core = is_get_is_core();
	if (!core) {
		probe_info("core device is not yet probed");
		ret = -EPROBE_DEFER;
		goto exit;
	}

	sensor_id_spec = of_get_property(dnode, "id", &sensor_id_len);
	if (!sensor_id_spec) {
		err("sensor_id num read is fail(%d)", ret);
		goto exit;
	}

	sensor_id_len /= (unsigned int)sizeof(*sensor_id_spec);

	ret = of_property_read_u32_array(dnode, "id", sensor_id, sensor_id_len);
	if (ret) {
		err("sensor_id read is fail(%d)", ret);
		goto exit;
	}

	for (i = 0; i < sensor_id_len; i++) {
		device = &core->sensor[sensor_id[i]];
		if (!device) {
			err("sensor device is NULL");
			ret = -EPROBE_DEFER;
			goto exit;
		}
	}

	flash = kzalloc(sizeof(struct is_flash) * sensor_id_len, GFP_KERNEL);
	if (!flash) {
		err("flash is NULL");
		ret = -ENOMEM;
		goto exit;
	}

	subdev_flash =
		kzalloc(sizeof(struct v4l2_subdev) * sensor_id_len, GFP_KERNEL);
	if (!subdev_flash) {
		err("subdev_flash is NULL");
		ret = -ENOMEM;
		kfree(flash);
		goto exit;
	}

	for (i = 0; i < sensor_id_len; i++) {
		probe_info("%s sensor_id %d\n", __func__, sensor_id[i]);
		flash[i].id = FLADRV_NAME_AW36518;
		flash[i].subdev = &subdev_flash[i];
		flash[i].client = client;
		flash[i].flash_ops = &flash_ops_aw36518;

		flash[i].flash_gpio = of_get_named_gpio(dnode, "flash-gpio", 0);
		if (!gpio_is_valid(flash[i].flash_gpio)) {
			dev_err(dev, "failed to get FLASH_GPIO\n");
			kfree(subdev_flash);
			kfree(flash);
			ret = -EINVAL;
			goto exit;
		} else {
			ret = gpio_request_one(flash[i].flash_gpio, GPIOF_OUT_INIT_LOW, "CAM_FLASH_OUTPUT");
			if (ret)
				err("Failed to gpio request(%d)", ret);
			else
				gpio_free(flash[i].flash_gpio);
		}

		flash[i].torch_strength_level_count = of_property_count_u32_elems(dnode, "torch_strength_level");
		flash[i].flash_strength_level_count = of_property_count_u32_elems(dnode, "flash_strength_level");

		if (flash[i].torch_strength_level_count > 0)
			of_property_read_u32_array(dnode, "torch_strength_level",
					flash[i].torch_strength_level, flash[i].torch_strength_level_count);

		if (flash[i].flash_strength_level_count > 0)
			of_property_read_u32_array(dnode, "flash_strength_level",
					flash[i].flash_strength_level, flash[i].flash_strength_level_count);

		if (of_property_read_u32(dnode, "fixed_movie_currrent",
			&flash[i].flash_data.fixed_movie_currrent))
			flash[i].flash_data.fixed_movie_currrent = 0;

		flash[i].flash_data.mode = CAM2_FLASH_MODE_OFF;
		flash[i].flash_data.intensity =
			255; /* TODO: Need to figure out min/max range */
		flash[i].flash_data.firing_time_us =
			1 * 1000 * 1000; /* Max firing time is 1sec */

		mutex_init(&flash[i].control_lock);

		device = &core->sensor[sensor_id[i]];
		device->subdev_flash = &subdev_flash[i];
		device->flash = &flash[i];

		if (client)
			v4l2_i2c_subdev_init(&subdev_flash[i], client, &subdev_ops);
		else
			v4l2_subdev_init(&subdev_flash[i], &subdev_ops);

		v4l2_set_subdevdata(&subdev_flash[i], &flash[i]);
		v4l2_set_subdev_hostdata(&subdev_flash[i], device);
		snprintf(subdev_flash[i].name, V4L2_SUBDEV_NAME_SIZE,
			 "flash-subdev.%d", flash[i].id);

		probe_info("%s done\n", __func__);
	}

	camera_class = is_get_camera_class();
	aw36518_create_sysfs(camera_class);

exit:
	return ret;
}

static int flash_aw36518_remove(struct platform_device *pdev)
{
	struct v4l2_subdev *subdev = NULL;
	struct is_flash *flash = NULL;

	subdev = platform_get_drvdata(pdev);
	FIMC_BUG(!subdev);

	flash = (struct is_flash *)v4l2_get_subdevdata(subdev);
	FIMC_BUG(!flash);

	aw36518_fled_mode_ctrl(AW36518_FLED_MODE_OFF, 0);
	platform_set_drvdata(pdev, NULL);

	kfree(subdev);
	kfree(flash);

	return 0;
}

static int flash_aw36518_platform_probe(struct platform_device *pdev)
{
	int ret = 0;
	struct device *dev;

	FIMC_BUG(!pdev);

	dev = &pdev->dev;

	ret = flash_aw36518_probe(dev, NULL);
	if (ret < 0) {
		pr_err("flash gpio probe fail(%d)\n", ret);
		goto p_err;
	}

	pr_info("%s done\n", __func__);
p_err:
	return ret;
}

static const struct of_device_id exynos_is_sensor_flash_aw36518_match[] = {
	{
		.compatible = "samsung,sensor-flash-aw36518",
	},
	{},
};
MODULE_DEVICE_TABLE(of, exynos_is_sensor_flash_aw36518_match);

/* register platform driver */
static struct platform_driver
	sensor_flash_aw36518_platform_driver = {
		.probe = flash_aw36518_platform_probe,
		.remove = flash_aw36518_remove,
		.driver = {
			.name = "FIMC-IS-SENSOR-FLASH-AW36518-PLATFORM",
			.owner = THIS_MODULE,
			.of_match_table = exynos_is_sensor_flash_aw36518_match,
	}
};

#ifdef MODULE
static int flash_aw36518_module_init(void)
{
	int ret = 0;

	ret = platform_driver_register(&sensor_flash_aw36518_platform_driver);
	if (ret) {
		err("flash_aw36518 driver register failed(%d)", ret);
		return ret;
	}

	return ret;
}

static void flash_aw36518_module_exit(void)
{
	platform_driver_unregister(&sensor_flash_aw36518_platform_driver);
}
module_init(flash_aw36518_module_init);
module_exit(flash_aw36518_module_exit);
#else
static int __init is_sensor_flash_aw36518_init(void)
{
	int ret;

	ret = platform_driver_probe(&sensor_flash_aw36518_platform_driver,
					flash_aw36518_platform_probe);
	if (ret)
		err("failed to probe %s driver: %d\n",
			sensor_flash_aw36518_platform_driver.driver.name, ret);

	return ret;
}
late_initcall_sync(is_sensor_flash_aw36518_init);
#endif

MODULE_LICENSE("GPL");
MODULE_SOFTDEP("pre: fimc-is");
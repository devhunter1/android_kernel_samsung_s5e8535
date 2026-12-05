// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "is-device-sensor-peri.h"
#include "is-cis-csit.h"

#define SENSOR_NAME "CSIT"

static u32 format_arr[][HW_FORMAT_LIST] = {
	{ HW_FORMAT_RAW8, 0x2A },
	{ HW_FORMAT_RAW10, 0x2B },
	{ HW_FORMAT_RAW12, 0x2C },
	{ HW_FORMAT_RAW14, 0x2D },
};

static int sensor_csit_cis_wxh_setting(u16 width, u16 height, struct is_cis *cis)
{
	switch (cis->id) {
	case CIS_ID_0:
		cis->ixc_ops->write8(cis->client, REG_CAM0_WIDTH_HI, GET_UPPER_VAL(width));
		cis->ixc_ops->write8(cis->client, REG_CAM0_WIDTH_LO, GET_LOWER_VAL(width));
		cis->ixc_ops->write8(cis->client, REG_CAM0_HEIGHT_HI, GET_UPPER_VAL(height));
		cis->ixc_ops->write8(cis->client, REG_CAM0_HEIGHT_LO, GET_LOWER_VAL(height));
		break;
	case CIS_ID_1:
		cis->ixc_ops->write8(cis->client, REG_CAM1_WIDTH_HI, GET_UPPER_VAL(width));
		cis->ixc_ops->write8(cis->client, REG_CAM1_WIDTH_LO, GET_LOWER_VAL(width));
		cis->ixc_ops->write8(cis->client, REG_CAM1_HEIGHT_HI, GET_UPPER_VAL(height));
		cis->ixc_ops->write8(cis->client, REG_CAM1_HEIGHT_LO, GET_LOWER_VAL(height));
		break;
	case CIS_ID_2:
		cis->ixc_ops->write8(cis->client, REG_CAM2_WIDTH_HI, GET_UPPER_VAL(width));
		cis->ixc_ops->write8(cis->client, REG_CAM2_WIDTH_LO, GET_LOWER_VAL(width));
		cis->ixc_ops->write8(cis->client, REG_CAM2_HEIGHT_HI, GET_UPPER_VAL(height));
		cis->ixc_ops->write8(cis->client, REG_CAM2_HEIGHT_LO, GET_LOWER_VAL(height));
		break;
	default:
		pr_err("cis id is invalid(%d)", cis->id);
		break;
	}

	pr_info("[@]Zebu CSIT%d WXH setting is done. WIDTH : %d, HEIGHT : %d\n",
		cis->id, width, height);

	return 0;
}

static int sensor_csit_cis_data_type(u16 data_type, struct is_cis *cis)
{
	switch (cis->id) {
	case CIS_ID_0:
		cis->ixc_ops->write8(cis->client, REG_CAM0_IMAGE_FORMAT_HI, GET_UPPER_VAL(data_type));
		cis->ixc_ops->write8(cis->client, REG_CAM0_IMAGE_FORMAT_LO, GET_LOWER_VAL(data_type));
		break;
	case CIS_ID_1:
		cis->ixc_ops->write8(cis->client, REG_CAM1_IMAGE_FORMAT_HI, GET_UPPER_VAL(data_type));
		cis->ixc_ops->write8(cis->client, REG_CAM1_IMAGE_FORMAT_LO, GET_LOWER_VAL(data_type));
		break;
	case CIS_ID_2:
		cis->ixc_ops->write8(cis->client, REG_CAM2_IMAGE_FORMAT_HI, GET_UPPER_VAL(data_type));
		cis->ixc_ops->write8(cis->client, REG_CAM2_IMAGE_FORMAT_LO, GET_LOWER_VAL(data_type));
		break;
	default:
		pr_err("cis id is invalid(%d)", cis->id);
		break;
	}

	pr_info("[@]Zebu CSIT%d CSI_DATA_TYPE is set to %x\n", cis->id, data_type);

	return 0;
}

static int sensor_csit_cis_lane_setting(u8 lane_number, struct is_cis *cis)
{
	switch (cis->id) {
	case CIS_ID_0:
		cis->ixc_ops->write8(cis->client, REG_CAM0_NUM_OF_LANE, lane_number);
		break;
	case CIS_ID_1:
		cis->ixc_ops->write8(cis->client, REG_CAM1_NUM_OF_LANE, lane_number);
		break;
	case CIS_ID_2:
		cis->ixc_ops->write8(cis->client, REG_CAM2_NUM_OF_LANE, lane_number);
		break;
	default:
		pr_err("cis id is invalid(%d)", cis->id);
		break;
	}

	pr_info("[@]Zebu CSIT%d CSI_LANE_MODE is set to %x\n", cis->id, lane_number);

	return 0;
}

static int sensor_csit_cis_streaming_mode(struct is_cis *cis)
{
	switch (cis->id) {
	case CIS_ID_0:
		cis->ixc_ops->write8(cis->client, REG_CAM0_SEND_FRAME, CSIT_EN);
		break;
	case CIS_ID_1:
		cis->ixc_ops->write8(cis->client, REG_CAM1_SEND_FRAME, CSIT_EN);
		break;
	case CIS_ID_2:
		cis->ixc_ops->write8(cis->client, REG_CAM2_SEND_FRAME, CSIT_EN);
		break;
	default:
		pr_err("cis id is invalid(%d)", cis->id);
		break;
	}

	pr_info("[@]Zebu CSIT%d streaming on\n", cis->id);

	return 0;
}

static int sensor_csit_cis_standby_mode(struct is_cis *cis)
{
	switch (cis->id) {
	case CIS_ID_0:
		cis->ixc_ops->write8(cis->client, REG_CAM0_SEND_FRAME_OFF, CSIT_DIS);
		break;
	case CIS_ID_1:
		cis->ixc_ops->write8(cis->client, REG_CAM1_SEND_FRAME_OFF, CSIT_DIS);
		break;
	case CIS_ID_2:
		cis->ixc_ops->write8(cis->client, REG_CAM2_SEND_FRAME_OFF, CSIT_DIS);
		break;
	default:
		pr_err("cis id is invalid(%d)", cis->id);
		break;
	}

	pr_info("[@]Zebu CSIT%d status : standby_mode. waitting for streaming on order from host....\n",
		cis->id);

	return 0;
}

static int __find_hw_fmt(u16 fmt)
{
	u16 i, value = 0;

	for (i = 0; i < ARRAY_SIZE(format_arr); i++) {
		if (fmt == format_arr[i][HW_FORMAT_TYPE]) {
			value = format_arr[i][HW_FORMAT_VAL];
			break;
		}
	}

	return value;
}

static int sensor_csit_cis_stream_on(struct v4l2_subdev *subdev)
{
	struct is_device_sensor *device;
	struct is_sensor_cfg *sensor_cfg;
	struct is_vci_config *vci_cfg;
	struct is_cis *cis = (struct is_cis *)v4l2_get_subdevdata(subdev);

	device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	if (!device) {
		err("device is NULL");
		return -EINVAL;
	}

	sensor_cfg = device->cfg[device->nfi_toggle];

	vci_cfg = &sensor_cfg->input[CSI_VIRTUAL_CH_0];
	if (vci_cfg->hwformat == HW_FORMAT_UNKNOWN)
		return -1;

	sensor_csit_cis_wxh_setting((u16)vci_cfg->width, (u16)vci_cfg->height, cis);
	sensor_csit_cis_lane_setting(CSI_DATA_LANES_MAX, cis); /* 4 lane */
	sensor_csit_cis_data_type(__find_hw_fmt((u16)vci_cfg->hwformat), cis);
	sensor_csit_cis_streaming_mode(cis);

	return 0;
}

static int sensor_csit_cis_stream_off(struct v4l2_subdev *subdev)
{
	struct is_device_sensor *device;
	struct is_cis *cis = (struct is_cis *)v4l2_get_subdevdata(subdev);

	if (!subdev) {
		err("subdev is NULL");
		return -EINVAL;
	}

	device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	if (!device) {
		err("device is NULL");
		return -EINVAL;
	}

	sensor_csit_cis_standby_mode(cis);

	pr_info("[@]Zebu CSIT stream off\n");

	return 0;
}

static struct is_cis_ops cis_ops = {
	.cis_stream_on = sensor_csit_cis_stream_on,
	.cis_stream_off = sensor_csit_cis_stream_off,
};

DEFINE_I2C_DRIVER_PROBE(cis_csit_probe_i2c)
{

	int ret;
	struct is_cis *cis;
	struct is_device_sensor_peri *sensor_peri;

	ret = sensor_cis_probe(client, &(client->dev), &sensor_peri, I2C_TYPE);
	if (ret) {
		probe_info("%s: sensor_cis_probe ret(%d)\n", __func__, ret);
		goto err_cis_probe;
	}

	cis = &sensor_peri->cis;
	cis->ctrl_delay = N_PLUS_ONE_FRAME;
	cis->cis_ops = &cis_ops;
	/* belows are depend on sensor cis. MUST check sensor spec */
	cis->bayer_order = OTF_INPUT_ORDER_BAYER_GR_BG;
	cis->reg_addr = &sensor_csit_reg_addr;

	probe_info("%s done, ret(%d)\n", __func__, ret);

	return 0;

err_cis_probe:
	return ret;
}

PKV_DEFINE_I2C_DRIVER_REMOVE(cis_csit_remove_i2c)
{
	PKV_DEFINE_I2C_DRIVER_REMOVE_RETURN;
}

static const struct of_device_id exynos_is_sensor_cis_csit_match[] = {
	{
		.compatible = "samsung,exynos-is-cis-csit",
		.data = NULL,
	},
	{},
};
MODULE_DEVICE_TABLE(of, exynos_is_sensor_cis_csit_match);

static const struct i2c_device_id sensor_cis_csit_idt[] = {
	{ SENSOR_NAME, 0 },
	{},
};

static struct i2c_driver sensor_cis_csit_driver = {
	.probe = cis_csit_probe_i2c,
	.remove = cis_csit_remove_i2c,
	.driver = {
		.name = SENSOR_NAME,
		.owner = THIS_MODULE,
		.of_match_table = exynos_is_sensor_cis_csit_match,
		.suppress_bind_attrs = true,
	},
	.id_table = sensor_cis_csit_idt
};

#ifdef MODULE
module_driver(sensor_cis_csit_driver, i2c_add_driver,
		i2c_del_driver)
#else
static int __init sensor_cis_csit_init(void)
{
	int ret;

	ret = i2c_add_driver(&sensor_cis_csit_driver);
	if (ret)
		err("failed to add %s driver: %d", sensor_cis_csit_driver.driver.name, ret);

	return ret;
}
late_initcall_sync(sensor_cis_csit_init);
#endif
MODULE_LICENSE("GPL");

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
#include "is-cis-csm.h"

#define SENSOR_NAME "CSM"

static const u32 line_blinking[][CSM_BLK] = {
	{ 0, 2000, 1000 },     { 2001, 4000, 2000 }, { 4001, 8192, 3500 },
	{ 8193, 16320, 7000 }, { 0, 0, 0 },
};

static const u32 frame_blinking[][CSM_BLK] = {
	{ 0, 1500, 2000 },	  { 1501, 3000, 4000 }, { 3001, 6144, 400000 },
	{ 6145, 12240, 1000000 }, { 0, 0, 0 },
};

static const u32 blinking_for_icpu[CSM_BLINKING_OPTION] = { 15000, 500000 };

static u32 custom_blinking[CSM_BLINKING_OPTION] = { 0, 0 };

static int blinking_ops_set(const char *val, const struct kernel_param *kp)
{
	int ret;

	ret = sscanf(val, "%d %d", &custom_blinking[CSM_LINE], &custom_blinking[CSM_FRAME]);
	if (ret != 2) {
		pr_err("Invalid input. Expected format\n");
		return -EINVAL;
	}

	pr_info("Custom blinking set: line = %d, frame = %d\n", custom_blinking[CSM_LINE],
		custom_blinking[CSM_FRAME]);

	return 0;
}

static int blinking_ops_get(char *buffer, const struct kernel_param *kp)
{
	if (!custom_blinking[CSM_LINE] || !custom_blinking[CSM_FRAME]) {
		scnprintf(buffer, PAGE_SIZE, "Custom blinking not set yet.\n");
	} else {
		scnprintf(buffer, PAGE_SIZE, "Custom blinking set: line = %d, frame = %d\n",
			  custom_blinking[CSM_LINE], custom_blinking[CSM_FRAME]);
	}

	return 0;
}

static const struct kernel_param_ops blinking_ops = {
	.set = blinking_ops_set,
	.get = blinking_ops_get,
};
module_param_cb(debug_blinking, &blinking_ops, NULL, 0644);

static u32 format_arr[][HW_FORMAT_LIST] = {
	{ HW_FORMAT_RAW10, 0x0A0A },
	{ HW_FORMAT_RAW12, 0x0C0C },
};

static void is_csm_i2c_write(void __iomem *base_addr, u32 offset, u32 val)
{
	writel(val, base_addr + offset);
}

static u32 is_csm_i2c_read(void __iomem *base_addr, u32 offset)
{
	return readl(base_addr + offset);
}

static int sensor_csm_cis_num_frame(struct csm_dev *csm)
{
	u32 d_phy = 0x2;
	u32 frm_info = SENSOR_FRAME_CNT & 0xFFFF;

	is_csm_i2c_write(csm->regs_base, REG_CSI_SIGNALING_MODE, d_phy); /* d-phy */
	is_csm_i2c_write(csm->regs_base, REG_CSM_NUM_FRAME, frm_info);
	pr_info("[@]Veloce CSM%d CSI2 dphy 32bit 4 lane MODE at frame(%d)\n", csm->id, frm_info);

	return 0;
}

static int __image_change(u32 img_index, struct csm_dev *csm)
{
	u32 frame_count;

	frame_count = is_csm_i2c_read(csm->regs_base, REG_FRAME_COUNT);
	is_csm_i2c_write(csm->regs_base, REG_CSM_IMAGE_CHANGE_INDEX, img_index);
	pr_info("[@]Veloce CSM%d img_idx(%d) is changed at %dth frame(%d)\n", csm->id, img_index,
		frame_count + 1, frame_count);

	return 0;
}

static int sensor_csm_cis_init_setting(u32 img_idx, u32 l_blinking, u32 f_blinking, struct csm_dev *csm)
{
	is_csm_i2c_write(csm->regs_base, REG_CSM_LINE_BLINKING, l_blinking);
	is_csm_i2c_write(csm->regs_base, REG_CSM_FRAME_BLINKING, f_blinking);
	__image_change(img_idx, csm);
	pr_info("[@]Veloce CSM%d LINE BLINKING : %d FRAME BLINKING : %d\n", csm->id, l_blinking,
		f_blinking);
	pr_info("[@]Veloce CSM%d is initialized..\n", csm->id);

	return 0;
}

static int sensor_csm_cis_size(u32 width, u32 height, struct csm_dev *csm)
{
	is_csm_i2c_write(csm->regs_base, REG_CSM_PHYSICAL_PIXEL_PER_LINE, width);
	is_csm_i2c_write(csm->regs_base, REG_CSM_PHYSICAL_PIXEL_PER_HEIGHT, height);

	pr_info("[@]Veloce CSM%d PHYSICAL_PIXEL is set to Line : %08x, Height : %08x\n", csm->id,
		width, height);

	return 0;
}

static int sensor_csm_cis_roi_setting(int roi_width, int roi_height, struct csm_dev *csm)
{
	int x_addr_start = 0x00;
	int y_addr_start = 0x00;
	int x_addr_end = x_addr_start + roi_width - 1;
	int y_addr_end = y_addr_start + roi_height - 1;

	is_csm_i2c_write(csm->regs_base, REG_X_ADDR_START_HI, ((x_addr_start & 0xFF00) >> 8));
	is_csm_i2c_write(csm->regs_base, REG_X_ADDR_START_LO, x_addr_start & 0xFF);
	is_csm_i2c_write(csm->regs_base, REG_Y_ADDR_START_HI, ((y_addr_start & 0xFF00) >> 8));
	is_csm_i2c_write(csm->regs_base, REG_Y_ADDR_START_LO, y_addr_start & 0xFF);
	is_csm_i2c_write(csm->regs_base, REG_X_ADDR_END_HI, ((x_addr_end & 0xFF00) >> 8));
	is_csm_i2c_write(csm->regs_base, REG_X_ADDR_END_LO, x_addr_end & 0xFF);
	is_csm_i2c_write(csm->regs_base, REG_Y_ADDR_END_HI, ((y_addr_end & 0xFF00) >> 8));
	is_csm_i2c_write(csm->regs_base, REG_Y_ADDR_END_LO, y_addr_end & 0xFF);

	pr_info("[@]Veloce CSM%d ROI setting is done. ROI WIDTH : %d, ROI HEIGHT : %d\n", csm->id,
		roi_width, roi_height);

	return 0;
}

static int sensor_csm_cis_crop_setting(int crop_width, int crop_height, struct csm_dev *csm)
{
	is_csm_i2c_write(csm->regs_base, REG_DIGITAL_CROP_IMAGE_WIDTH_HI,
			 ((crop_width & 0xFF00) >> 8));
	is_csm_i2c_write(csm->regs_base, REG_DIGITAL_CROP_IMAGE_WIDTH_LO, crop_width & 0xFF);
	is_csm_i2c_write(csm->regs_base, REG_DIGITAL_CROP_IMAGE_HEIGHT_HI,
			 ((crop_height & 0xFF00) >> 8));
	is_csm_i2c_write(csm->regs_base, REG_DIGITAL_CROP_IMAGE_HEIGHT_LO, crop_height & 0xFF);

	pr_info("[@]Veloce CSM%d CROP setting is done. CROP WIDTH : %d, CROP HEIGHT : %d\n",
		csm->id, crop_width, crop_height);

	return 0;
}

static int sensor_csm_cis_output_size_setting(u32 out_wdt, u32 out_hgt, struct csm_dev *csm)
{
	is_csm_i2c_write(csm->regs_base, REG_X_OUTPUT_SIZE_HI, ((out_wdt & 0xFF00) >> 8));
	is_csm_i2c_write(csm->regs_base, REG_X_OUTPUT_SIZE_LO, out_wdt & 0xFF);
	is_csm_i2c_write(csm->regs_base, REG_Y_OUTPUT_SIZE_HI, ((out_hgt & 0xFF00) >> 8));
	is_csm_i2c_write(csm->regs_base, REG_Y_OUTPUT_SIZE_LO, out_hgt & 0xFF);

	pr_info("[@]Veloce CSM%d OUTPUT setting is done. OUTPUT WIDTH : %d, OUTPUT HEIGHT : %d\n",
		csm->id, out_wdt, out_hgt);

	return 0;
}

static int sensor_csm_cis_data_type(u32 data_type, struct csm_dev *csm)
{
	is_csm_i2c_write(csm->regs_base, REG_CSI_DATA_FORMAT_HI, (data_type & 0xFF00) >> 8);
	is_csm_i2c_write(csm->regs_base, REG_CSI_DATA_FORMAT_LO, data_type & 0xFF);

	return 0;
}

static int sensor_csm_cis_identifiler_setting(u32 virtual_id, struct csm_dev *csm)
{
	u32 val, frame_count;

	val = is_csm_i2c_read(csm->regs_base, REG_MODE_SELECT);
	frame_count = is_csm_i2c_read(csm->regs_base, REG_FRAME_COUNT);
	if (val == 1) {
		pr_info("[@]Veloce CSM%d Virtual ID can't be changed CSM transimitting = %d.\n",
			csm->id, frame_count);
	} else {
		is_csm_i2c_write(csm->regs_base, REG_CSI_CHANNEL_IDENTIFIER, virtual_id);
		pr_info("[@]Veloce CSM%d Virtual ID is changed to %d at CSM frame count = %d.\n",
			csm->id, virtual_id, frame_count);
	}

	return 0;
}

static int sensor_csm_cis_flip_enable(u32 flip_enable, struct csm_dev *csm)
{
	u32 val = flip_enable;

	is_csm_i2c_write(csm->regs_base, REG_IMAGE_ORIENTATION, val);
	pr_info("[@]Veloce CSM%d flip set\n", csm->id);

	return 0;
}

static int sensor_csm_cis_subsampling_enable(u32 X_EVEN_INC, u32 X_EVEN_ODD, u32 Y_EVEN_INC,
					     u32 Y_EVEN_ODD, struct csm_dev *csm)
{
	u32 x_even_inc_high = (X_EVEN_INC & 0xF0) >> 4;
	u32 x_even_inc_low = (X_EVEN_INC & 0xF);
	u32 x_even_odd_high = (X_EVEN_ODD & 0xF0) >> 4;
	u32 x_even_odd_low = (X_EVEN_ODD & 0xF);
	u32 y_even_inc_high = (Y_EVEN_INC & 0xF0) >> 4;
	u32 y_even_inc_low = (Y_EVEN_INC & 0xF);
	u32 y_even_odd_high = (Y_EVEN_ODD & 0xF0) >> 4;
	u32 y_even_odd_low = (Y_EVEN_ODD & 0xF);

	is_csm_i2c_write(csm->regs_base, REG_X_EVEN_INC_HI, x_even_inc_high);
	is_csm_i2c_write(csm->regs_base, REG_X_EVEN_INC_LO, x_even_inc_low);
	is_csm_i2c_write(csm->regs_base, REG_X_ODD_INC_HI, x_even_odd_high);
	is_csm_i2c_write(csm->regs_base, REG_X_ODD_INC_LO, x_even_odd_low);
	is_csm_i2c_write(csm->regs_base, REG_Y_EVEN_INC_HI, y_even_inc_high);
	is_csm_i2c_write(csm->regs_base, REG_Y_EVEN_INC_LO, y_even_inc_low);
	is_csm_i2c_write(csm->regs_base, REG_Y_ODD_INC_HI, y_even_odd_high);
	is_csm_i2c_write(csm->regs_base, REG_Y_ODD_INC_LO, y_even_odd_low);

	pr_info("[@]Veloce CSM%d inc set\n", csm->id);

	return 0;
}

static int sensor_csm_cis_lane_setting(u32 lane_number, struct csm_dev *csm)
{
	if (lane_number < CSI_DATA_LANES_MAX) {
		is_csm_i2c_write(csm->regs_base, REG_CSI_LANE_MODE, lane_number);

		pr_info("[@]Veloce CSM%d CSI_LANE_MODE is set to %x\n", csm->id, lane_number);
		return 0;
	}
	return 0;
}

static int sensor_csm_cis_streaming_mode(struct csm_dev *csm)
{
	is_csm_i2c_write(csm->regs_base, REG_MODE_SELECT, 1);
	pr_info("[@]Veloce CSM%d streaming on\n", csm->id);

	return 0;
}

static int sensor_csm_cis_standby_mode(struct csm_dev *csm)
{
	u32 val;

	is_csm_i2c_write(csm->regs_base, REG_MODE_SELECT, 0);

	while (1) {
		val = is_csm_i2c_read(csm->regs_base, REG_MODE_SELECT);
		if (val == 0) {
			pr_info("[@]Veloce CSM%d MODE register : %x, value is %d\n", csm->id,
				REG_MODE_SELECT, val);
			break;
		}
		msleep(CHECK_WAIT_TIME);
	}

	pr_info("[@]Veloce CSM%d status : standby_mode. waitting for streaming on order from host....\n",
		csm->id);

	return 0;
}

static int sensor_csm_cis_emb(u32 mode, u32 emb_index, struct csm_dev *csm)
{
	u32 frame_count;
	u32 sel = mode == CSM_LINE;
	const u32 index = sel ? REG_CSM_BOTTOM_EMB_INDEX : REG_CSM_TOP_EMB_INDEX;
	const char *position = sel ? "BOTTOM" : "TOP";

	frame_count = is_csm_i2c_read(csm->regs_base, REG_FRAME_COUNT);
	is_csm_i2c_write(csm->regs_base, index, emb_index);
	pr_info("[@]Veloce CSM%d %s EMB Index : %d will be transmit at %dth frame.(current frame count is %d)\n",
		csm->id, position, emb_index, frame_count + 1, frame_count);

	return 0;
}

static int sensor_csm_cis_s_pd(u32 mode, struct is_vci_config *cfg, struct csm_dev *csm)
{
	const u32 offset[][CSM_PD_INFO] = {
		{ REG_CSM_PD_H_WDT, REG_CSM_PD_H_HGT, REG_CSM_PD_H_VC_ID },
		{ REG_CSM_PD_V_WDT, REG_CSM_PD_V_HGT, REG_CSM_PD_V_VC_ID },
	};
	u32 sel = mode == CSM_LINE;
	const u32 *reg_list = sel ? offset[CSM_LINE] : offset[CSM_FRAME];
	const char direction = sel ? 'H' : 'V';

	is_csm_i2c_write(csm->regs_base, reg_list[CSM_PD_WDT], cfg->width);
	is_csm_i2c_write(csm->regs_base, reg_list[CSM_PD_HGT], cfg->height);
	is_csm_i2c_write(csm->regs_base, reg_list[CSM_PD_ID], cfg->map);
	pr_info("[@]Veloce CSM%d PD_%c Width : %d Height : %d, Virtual ID : %d\n", csm->id,
		direction, cfg->width, cfg->height, cfg->map);

	return 0;
}

static int sensor_csm_cis_s_pd_en(u32 mode, u32 value, struct csm_dev *csm)
{
	u32 sel = mode == CSM_LINE;
	const u32 offset = sel ? REG_CSM_PD_H : REG_CSM_PD_V;
	const char direction = sel ? 'H' : 'V';
	const char *actrive = value ? "EN" : "DIS";

	is_csm_i2c_write(csm->regs_base, offset, value);
	pr_info("[@]Veloce CSM%d PD_%c_%s.\n", csm->id, direction, actrive);

	return 0;
}

static int __find_blinking(u32 value, u32 mode, u32 sensor_cnt)
{
	u32 i, blinking = 0;
	u32 sel = (mode == CSM_LINE);
	u32 size = sel ? ARRAY_SIZE(line_blinking) : ARRAY_SIZE(frame_blinking);
	const u32(*blinking_list)[CSM_BLK] = sel ? line_blinking : frame_blinking;

	for (i = 0; i < size; i++) {
		if (value >= blinking_list[i][CSM_BLK_MIN] &&
		    value <= blinking_list[i][CSM_BLK_MAX]) {
			blinking = blinking_list[i][CSM_BLK_VAL];
			break;
		}
	}

	if (is_debug_support_crta())
		blinking = MAX(blinking_for_icpu[mode], blinking);

	if (sensor_cnt)
		blinking *= sensor_cnt;

	if (custom_blinking[mode])
		blinking = custom_blinking[mode];

	return blinking;
}

static int __find_hw_fmt(u32 fmt)
{
	u32 i, value = 0;

	for (i = 0; i < ARRAY_SIZE(format_arr); i++) {
		if (fmt == format_arr[i][HW_FORMAT_TYPE]) {
			value = format_arr[i][HW_FORMAT_VAL];
			break;
		}
	}

	return value;
}

static int sensor_csm_cis_stream_on(struct v4l2_subdev *subdev)
{
	struct is_device_sensor *device;
	struct is_sensor_cfg *sensor_cfg;
	struct is_vci_config *vci_cfg, *vci_pd_cfg;
	u32 l_blinking;
	u32 f_blinking;
	u32 pd_idx, mode;
	struct is_cis *cis = (struct is_cis *)v4l2_get_subdevdata(subdev);
	struct csm_dev *csm = (struct csm_dev *)(cis->client);
	u32 device_id, sensor_cnt = 0;
	struct is_device_sensor *ids;

	device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	if (!device) {
		err("device is NULL");
		return -EINVAL;
	}

	sensor_cfg = device->cfg[device->nfi_toggle];

	vci_cfg = &sensor_cfg->input[CSI_VIRTUAL_CH_0];
	if (vci_cfg->hwformat == HW_FORMAT_UNKNOWN)
		return -1;

	sensor_csm_cis_size(vci_cfg->width, vci_cfg->height, csm);

	for (mode = CSM_LINE; mode <= CSM_FRAME; mode++) {
		pd_idx = (mode == CSM_LINE) ? sensor_cfg->hpd_vc[0] : sensor_cfg->vpd_vc[0];
		if (pd_idx) {
			vci_pd_cfg = &sensor_cfg->input[pd_idx];
			sensor_csm_cis_s_pd_en(mode, CSM_EN, csm);
			sensor_csm_cis_s_pd(mode, vci_pd_cfg, csm);
		} else {
			sensor_csm_cis_s_pd_en(mode, CSM_DIS, csm);
		}
	}

	for (device_id = 0; device_id < IS_SENSOR_COUNT; device_id++) {
		ids = is_get_sensor_device(device_id);
		if (!ids || !test_bit(IS_SENSOR_START, &ids->state))
			continue;

		if (ids->position > SENSOR_POSITION_MAX) {
			minfo("[DVFS]Invalid sensor position(%d)\n", ids, ids->position);
			continue;
		}
		sensor_cnt++;
	}

	/* first image index, line blinking, frame blinking, csm_addr */
	l_blinking = __find_blinking(vci_cfg->width, CSM_LINE, 0);
	f_blinking = __find_blinking(vci_cfg->height, CSM_FRAME, sensor_cnt);

	pr_info("[@]Veloce CSM%d BLINKING value is adjusted to reflect sensor_cnt(%d).\n", csm->id,
		sensor_cnt);

	sensor_csm_cis_init_setting(sensor_cfg->img_idx, l_blinking, f_blinking, csm);
	sensor_csm_cis_roi_setting(vci_cfg->width, vci_cfg->height, csm);
	sensor_csm_cis_crop_setting(vci_cfg->width, vci_cfg->height, csm);
	sensor_csm_cis_output_size_setting(vci_cfg->width, vci_cfg->height, csm);
	sensor_csm_cis_flip_enable(CSM_DIS, csm);
	sensor_csm_cis_subsampling_enable(CSM_EN, CSM_EN, CSM_EN, CSM_EN, csm);
	sensor_csm_cis_identifiler_setting(CSI_VIRTUAL_CH_0, csm);
	sensor_csm_cis_lane_setting(CSI_DATA_LANES_4, csm); /* 4 lane */
	sensor_csm_cis_data_type(__find_hw_fmt(vci_cfg->hwformat), csm);
	sensor_csm_cis_emb(CSM_TOP, 0, csm);
	sensor_csm_cis_emb(CSM_BTM, 0, csm);
	sensor_csm_cis_streaming_mode(csm);

	return 0;
}

static int sensor_csm_cis_stream_off(struct v4l2_subdev *subdev)
{
	struct is_device_sensor *device;
	struct is_cis *cis = (struct is_cis *)v4l2_get_subdevdata(subdev);
	struct csm_dev *csm = (struct csm_dev *)(cis->client);

	if (!subdev) {
		err("subdev is NULL");
		return -EINVAL;
	}

	device = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev);
	if (!device) {
		err("device is NULL");
		return -EINVAL;
	}

	sensor_csm_cis_standby_mode(csm);
	pr_info("[@]Veloce CSM stream off\n");

	return 0;
}

static struct is_cis_ops cis_ops = {
	.cis_stream_on = sensor_csm_cis_stream_on,
	.cis_stream_off = sensor_csm_cis_stream_off,
};

static int cis_csm_probe(struct platform_device *pdev)
{
	int ret;
	struct is_cis *cis;
	struct is_device_sensor_peri *sensor_peri;
	struct csm_dev *csm;
	struct resource *res;
	struct device *dev = &pdev->dev;

	csm = devm_kzalloc(dev, sizeof(struct csm_dev), GFP_KERNEL);
	if (!csm) {
		ret = -ENOMEM;
		goto err_cis_probe;
	}

	platform_set_drvdata(pdev, csm);

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res) {
		dev_err(dev, "can't get memory resource\n");
		return -ENODEV;
	}

	csm->regs_base = devm_ioremap(dev, res->start, resource_size(res));
	if (!csm->regs_base) {
		dev_err(dev, "ioremap failed\n");
		return -ENOMEM;
	}

	ret = sensor_cis_probe(csm, &(pdev->dev), &sensor_peri, IXC_NONE);
	if (ret) {
		probe_info("%s: sensor_cis_probe ret(%d)\n", __func__, ret);
		goto err_cis_probe;
	}

	cis = &sensor_peri->cis;
	cis->ctrl_delay = N_PLUS_ONE_FRAME;
	cis->cis_ops = &cis_ops;
	/* belows are depend on sensor cis. MUST check sensor spec */
	cis->bayer_order = OTF_INPUT_ORDER_BAYER_GR_BG;
	csm->id = cis->id;

	sensor_csm_cis_num_frame(csm);

	probe_info("%s done, ret(%d)\n", __func__, ret);

	return 0;

err_cis_probe:
	return ret;
}

PKV_DEFINE_PLATFORM_DRIVER_REMOVE(cis_csm_remove)
{
	pkv_platform_driver_remove_return;
}

static const struct of_device_id exynos_is_sensor_cis_csm_match[] = {
	{
		.compatible = "samsung,exynos-is-cis-csm",
		.data = NULL,
	},
	{},
};
MODULE_DEVICE_TABLE(of, exynos_is_sensor_cis_csm_match);

struct platform_driver sensor_cis_csm_driver = {
	.probe = cis_csm_probe,
	.remove = cis_csm_remove,
	.driver = {
		.name = SENSOR_NAME,
		.owner = THIS_MODULE,
		.of_match_table = exynos_is_sensor_cis_csm_match,
	},
};

#ifdef MODULE
static int sensor_cis_csm_init(void)
{
	int ret;

	ret = platform_driver_register(&sensor_cis_csm_driver);
	if (ret) {
		pr_err("%s: platform_driver_register is failed(%d)", __func__, ret);
		return ret;
	}

	return 0;
}
module_init(sensor_cis_csm_init);

void sensor_cis_csm_exit(void)
{
	platform_driver_unregister(&sensor_cis_csm_driver);
}
module_exit(sensor_cis_csm_exit);
#else
static int __init sensor_cis_csm_init(void)
{
	int ret;

	ret = platform_driver_probe(&sensor_cis_csm_driver, cis_csm_probe);
	if (ret)
		err("failed to probe %s driver: %d\n", sensor_cis_csm_driver.driver.name, ret);

	return ret;
}
device_initcall_sync(sensor_cis_csm_init);
#endif
MODULE_LICENSE("GPL");

/*
 * Samsung Exynos5 SoC series FIMC-IS driver
 *
 * exynos5 fimc-is core functions
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/device.h>

#include "is-sysfs.h"
#include "is-core.h"
#include "is-sec-define.h"
#include "is-device-sensor-peri.h"
#include "is-vendor-private.h"
#include "is-device-rom.h"
#include "is-sysfs-sensor.h"
#include "is-sysfs-hwparam.h"

struct device *camera_sensor_dev;

static ssize_t rear_sensor_mode_factory_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return camera_sensor_modes_show(buf, CAM_INFO_REAR);
}
static DEVICE_ATTR_RO(rear_sensor_mode_factory);

static ssize_t rear2_sensor_mode_factory_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return camera_sensor_modes_show(buf, CAM_INFO_REAR2);
}
static DEVICE_ATTR_RO(rear2_sensor_mode_factory);

static ssize_t rear3_sensor_mode_factory_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return camera_sensor_modes_show(buf, CAM_INFO_REAR3);
}
static DEVICE_ATTR_RO(rear3_sensor_mode_factory);

static ssize_t rear4_sensor_mode_factory_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return camera_sensor_modes_show(buf, CAM_INFO_REAR4);
}
static DEVICE_ATTR_RO(rear4_sensor_mode_factory);

static ssize_t front_sensor_mode_factory_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return camera_sensor_modes_show(buf, CAM_INFO_FRONT);
}
static DEVICE_ATTR_RO(front_sensor_mode_factory);

static ssize_t front2_sensor_mode_factory_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return camera_sensor_modes_show(buf, CAM_INFO_FRONT2);
}
static DEVICE_ATTR_RO(front2_sensor_mode_factory);

#ifdef USE_SENSOR_DEBUG
static ssize_t adaptive_mipi_mode_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	struct is_device_sensor_peri *sensor_peri = NULL;
	struct is_module_enum *module;
	struct is_cis *cis;

	is_vendor_get_module_from_position(0, &module);

	sensor_peri = (struct is_device_sensor_peri *)module->private_data;
	WARN_ON(!sensor_peri);

	cis = &sensor_peri->cis;
	WARN_ON(!cis);

	return sprintf(buf, "adaptive mipi mode : %d\n", cis->vendor_test_adaptive_mipi_mode);
}

/**
 * ModeA[Index 0] : adb shell "echo 10 > /sys/class/camera/sensor/adaptive_mipi_mode"
 * ModeB[Index 1] : adb shell "echo 11 > /sys/class/camera/sensor/adaptive_mipi_mode"
 * ModeC[Index 2] : adb shell "echo 12 > /sys/class/camera/sensor/adaptive_mipi_mode"
 * ModeB[Index 3] : adb shell "echo 13 > /sys/class/camera/sensor/adaptive_mipi_mode"
 * ...
 * Reset : adb shell "echo 0 > /sys/class/camera/sensor/adaptive_mipi_mode"
 */
static ssize_t adaptive_mipi_mode_store(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	int ret, argc, pos, mipi_mode;
	char **argv;
	struct is_device_sensor_peri *sensor_peri = NULL;
	struct is_module_enum *module;
	struct is_cis *cis;

	argv = argv_split(GFP_KERNEL, buf, &argc);
	if (!argv) {
		err("No argument!");
		return -EINVAL;
	}

	ret = kstrtoint(argv[0], 0, &mipi_mode);
	info("[%s] mipi mode : %d\n", __func__, mipi_mode);

	if (mipi_mode < 0 || mipi_mode > 100)
		return count;

	for (pos = 0; pos < SENSOR_POSITION_MAX; pos++) {
		is_vendor_get_module_from_position(pos, &module);
		if (!module)
			continue;

		sensor_peri = (struct is_device_sensor_peri *)module->private_data;
		WARN_ON(!sensor_peri);

		cis = &sensor_peri->cis;
		WARN_ON(!cis);

		cis->vendor_test_adaptive_mipi_mode = mipi_mode;
	}

	return count;
}
static DEVICE_ATTR_RW(adaptive_mipi_mode);

static int backup_i2c_addr_list[SENSOR_POSITION_MAX][DEVICE_TYPE_MAX];
static bool i2c_block_current_state[SENSOR_POSITION_MAX][DEVICE_TYPE_MAX];

static const struct cam_cp_cell_info test_cp_cell_infos[] = {
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_091_LTE_LB01, 300, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_092_LTE_LB02, 900, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_093_LTE_LB03, 1900, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_094_LTE_LB04, 2175, 1, 20000, 25),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_095_LTE_LB05, 2525, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_097_LTE_LB07, 3100, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_098_LTE_LB08, 3625, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_102_LTE_LB12, 5095, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_103_LTE_LB13, 5230, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_107_LTE_LB17, 5790, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_108_LTE_LB18, 5925, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_109_LTE_LB19, 6075, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_110_LTE_LB20, 6300, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_115_LTE_LB25, 8365, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_116_LTE_LB26, 8865, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_118_LTE_LB28, 9435, 1, 10000, 25),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_122_LTE_LB32, 10140, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_128_LTE_LB38, 38000, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_129_LTE_LB39, 38450, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_130_LTE_LB40, 39400, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_131_LTE_LB41, 40620, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_156_LTE_LB66, 66886, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_256_NR5G_N001, 428000, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_257_NR5G_N002, 392000, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_258_NR5G_N003, 368500, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_260_NR5G_N005, 176300, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_262_NR5G_N007, 531000, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_263_NR5G_N008, 188500, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_267_NR5G_N012, 147500, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_268_NR5G_N013, 150200, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_273_NR5G_N018, 173500, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_275_NR5G_N020, 161200, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_280_NR5G_N025, 392500, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_281_NR5G_N026, 175300, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_283_NR5G_N028, 156100, 1, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_293_NR5G_N038, 519000, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_294_NR5G_N039, 380000, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_295_NR5G_N040, 470000, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_296_NR5G_N041, 518601, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_321_NR5G_N066, 431000, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_330_NR5G_N075, 294900, 1, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_332_NR5G_N077, 650000, 1, 100000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_333_NR5G_N078, 636667, 1, 100000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_091_LTE_LB01, 300, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_092_LTE_LB02, 900, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_093_LTE_LB03, 1900, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_094_LTE_LB04, 2175, 2, 20000, 25),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_095_LTE_LB05, 2525, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_097_LTE_LB07, 3100, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_098_LTE_LB08, 3625, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_102_LTE_LB12, 5095, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_103_LTE_LB13, 5230, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_107_LTE_LB17, 5790, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_108_LTE_LB18, 5925, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_109_LTE_LB19, 6075, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_110_LTE_LB20, 6300, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_115_LTE_LB25, 8365, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_116_LTE_LB26, 8865, 2, 10000, 25),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_118_LTE_LB28, 9435, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_122_LTE_LB32, 10140, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_128_LTE_LB38, 38000, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_129_LTE_LB39, 38450, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_130_LTE_LB40, 39400, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_131_LTE_LB41, 40620, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_3_LTE, CAM_BAND_156_LTE_LB66, 66886, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_256_NR5G_N001, 428000, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_257_NR5G_N002, 392000, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_258_NR5G_N003, 368500, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_260_NR5G_N005, 176300, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_262_NR5G_N007, 531000, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_263_NR5G_N008, 188500, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_267_NR5G_N012, 147500, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_268_NR5G_N013, 150200, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_273_NR5G_N018, 173500, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_275_NR5G_N020, 161200, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_280_NR5G_N025, 392500, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_281_NR5G_N026, 175300, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_283_NR5G_N028, 156100, 2, 10000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_293_NR5G_N038, 519000, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_294_NR5G_N039, 380000, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_295_NR5G_N040, 470000, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_296_NR5G_N041, 518601, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_321_NR5G_N066, 431000, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_330_NR5G_N075, 294900, 2, 20000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_332_NR5G_N077, 650000, 2, 100000, -10),
	DEFINE_TEST_BAND_INFO(CAM_RAT_7_NR5G, CAM_BAND_333_NR5G_N078, 636667, 2, 100000, -10),
};

static ssize_t test_mipi_mode_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return sprintf(buf, "test_set_adaptive_mipi_mode\n");
}

/**
 * Command : adb shell "echo 0 1 > /sys/class/camera/sensor/test_mipi_mode"
 * @param 0 Select sensor position
 * @param 1 Select adaptive mipi mode : Disable[1]
 */
static ssize_t test_mipi_mode_store(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	int ret, argc, position, adaptive_mipi_mode;
	char **argv;
	struct is_device_sensor_peri *sensor_peri = NULL;
	struct is_module_enum *module;
	struct is_cis *cis;

	argv = argv_split(GFP_KERNEL, buf, &argc);
	if (!argv) {
		err("No argument!");
		return -EINVAL;
	}

	ret = kstrtouint(argv[0], 0, &position);
	ret = kstrtouint(argv[1], 0, &adaptive_mipi_mode);

	is_vendor_get_module_from_position(position, &module);
	WARN_ON(!module);

	sensor_peri = (struct is_device_sensor_peri *)module->private_data;
	WARN_ON(!sensor_peri);

	cis = &sensor_peri->cis;
	WARN_ON(!cis);

	if (cis->mipi_sensor_mode_size == 0) {
		info("[%s][%d] adaptive mipi is not supported", __func__, position);
	} else {
		info("[%s][%d] adaptive_mipi is %s", __func__,
			position, (adaptive_mipi_mode == 1) ? "disabled" : "enabled");
		if (adaptive_mipi_mode == 1)
			cis->vendor_use_adaptive_mipi = false;
		else
			cis->vendor_use_adaptive_mipi = true;
	}

	return count;
}
static DEVICE_ATTR_RW(test_mipi_mode);

static struct cam_cp_noti_cell_infos g_test_cell_infos;

u32 cell_info_offsets[] = {
	offsetof(struct cam_cp_cell_info, rat),
	offsetof(struct cam_cp_cell_info, band),
	offsetof(struct cam_cp_cell_info, channel),
	offsetof(struct cam_cp_cell_info, connection_status),
	offsetof(struct cam_cp_cell_info, bandwidth),
	offsetof(struct cam_cp_cell_info, sinr),
	offsetof(struct cam_cp_cell_info, rsrp),
	offsetof(struct cam_cp_cell_info, rsrq),
	offsetof(struct cam_cp_cell_info, cqi),
	offsetof(struct cam_cp_cell_info, dl_mcs),
	offsetof(struct cam_cp_cell_info, pusch_power),
};

u32 cell_info_sizes[] = {
	sizeof(((struct cam_cp_cell_info *)0)->rat),
	sizeof(((struct cam_cp_cell_info *)0)->band),
	sizeof(((struct cam_cp_cell_info *)0)->channel),
	sizeof(((struct cam_cp_cell_info *)0)->connection_status),
	sizeof(((struct cam_cp_cell_info *)0)->bandwidth),
	sizeof(((struct cam_cp_cell_info *)0)->sinr),
	sizeof(((struct cam_cp_cell_info *)0)->rsrp),
	sizeof(((struct cam_cp_cell_info *)0)->rsrq),
	sizeof(((struct cam_cp_cell_info *)0)->cqi),
	sizeof(((struct cam_cp_cell_info *)0)->dl_mcs),
	sizeof(((struct cam_cp_cell_info *)0)->pusch_power),
};

static ssize_t test_manual_mipi_cell_infos_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return sprintf(buf, "test_manual_mipi_cell_infos\n");
}

/**
 * Command : adb shell "echo set 1 1 0 1 10000 > /sys/class/camera/sensor/test_manual_mipi_cell_infos"
 * Command : adb shell "echo clear > /sys/class/camera/sensor/test_manual_mipi_cell_infos"
 * Command : adb shell "echo execute > /sys/class/camera/sensor/test_manual_mipi_cell_infos"
 * @param 0 Command to execute (set, clear, execute)
 * @param 1 rat
 * @param 2 band
 * @param 3 channel
 * @param 4 connection_status
 * @param 5 bandwidth
 * @param 6 sinr
 * @param 7 rsrp
 * @param 8 rsrq
 * @param 9 cqi
 * @param 10 dl_mcs
 * @param 11 pusch_power
 */
static ssize_t test_manual_mipi_cell_infos_store(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	int ret = 0, argc;
	char **argv;
	char *command;
	int i;
	int pos;
	int32_t i32tmp;

	argv = argv_split(GFP_KERNEL, buf, &argc);
	if (!argv) {
		err("No argument!");
		return -EINVAL;
	}
	
	command = argv[0];

	info("[%s] command : %s ", __func__, command);

	if (!strcmp(command, "set")) {
		pos = g_test_cell_infos.num_cell;
		for (i = 1; i < argc; i++) {
			ret |= kstrtoint(argv[i], 0, &i32tmp);
			memcpy((char *)&(g_test_cell_infos.cell_list[pos]) + cell_info_offsets[i-1],
					&i32tmp,
					cell_info_sizes[i - 1]);
		}

		g_test_cell_infos.num_cell++;
	} else if (!strcmp(command, "clear")) {
		memset(&g_test_cell_infos, 0, sizeof(struct cam_cp_noti_cell_infos));
		is_vendor_set_cp_test_cell(false);
	} else if (!strcmp(command, "execute")) {
		is_vendor_set_cp_test_cell_infos(&g_test_cell_infos);
		is_vendor_set_cp_test_cell(true);
	} else {
		err("[%s] command error %s", __func__, command);
		ret = -EINVAL;
	}

	return count;
}
static DEVICE_ATTR_RW(test_manual_mipi_cell_infos);

static ssize_t test_auto_mipi_cell_infos_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return sprintf(buf, "test_auto_mipi_cell_infos\n");
}

/**
 * Command : adb shell "echo 1 3 6 > /sys/class/camera/sensor/test_auto_mipi_cell_infos"
 * @param 0 test cp cell info index starting with 1
 */
static ssize_t test_auto_mipi_cell_infos_store(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	int ret = 0, argc;
	char **argv;
	int i;
	int pos;
	int test_idx;

	argv = argv_split(GFP_KERNEL, buf, &argc);
	if (!argv) {
		err("No argument!");
		return -EINVAL;
	}

	memset(&g_test_cell_infos, 0, sizeof(struct cam_cp_noti_cell_infos));

	for (i = 0; i < argc; i++) {
		ret |= kstrtoint(argv[i], 0, &test_idx);

		info("[%s] apply test cell info index : %d", __func__, test_idx);
		test_idx--; //start with 0
		pos = g_test_cell_infos.num_cell;
		memcpy(&g_test_cell_infos.cell_list[pos],
				&test_cp_cell_infos[test_idx],
				sizeof(struct cam_cp_cell_info));
		g_test_cell_infos.num_cell++;
	}

	is_vendor_set_cp_test_cell_infos(&g_test_cell_infos);
	is_vendor_set_cp_test_cell(true);

	return count;
}
static DEVICE_ATTR_RW(test_auto_mipi_cell_infos);

static ssize_t test_seamless_mode_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	int pos;
	struct is_device_sensor_peri *sensor_peri = NULL;
	struct is_module_enum *module;
	struct is_cis *cis;
	int len = 0;

	for (pos = 0; pos < SENSOR_POSITION_MAX; pos++) {
		is_vendor_get_module_from_position(pos, &module);
		if(!module) continue;

		sensor_peri = (struct is_device_sensor_peri *)module->private_data;
		WARN_ON(!sensor_peri);

		cis = &sensor_peri->cis;
		WARN_ON(!cis);
		WARN_ON(!cis->cis_data);

		if (cis->cis_data->stream_on) {
			len += sprintf(buf + len, "pos(%d) mode(%d) remosaic_crop_zoom_ratio(%d)\n",
				pos,
				cis->cis_data->cur_seamless_ctl.mode,
				cis->cis_data->cur_seamless_ctl.remosaic_crop_zoom_ratio);
		}
	}

	return len;
}

/**
 * Command : adb shell "echo 0 1 2 > /sys/class/camera/sensor/test_seamless_mode"
 * @param 0 Select sensor position
 * @param 1 Select mode
 * @param 2 Select remosaic_crop_zoom_ratio
 */
static ssize_t test_seamless_mode_store(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	int ret, argc, position, mode, remosaic_crop_zoom_ratio;
	char **argv;
	struct is_device_sensor_peri *sensor_peri = NULL;
	struct is_module_enum *module;
	struct is_cis *cis;

	argv = argv_split(GFP_KERNEL, buf, &argc);
	if (!argv) {
		err("No argument!");
		return -EINVAL;
	}

	ret = kstrtouint(argv[0], 0, &position);
	info("[%s] sensor position %d", __func__, position);

	ret = kstrtouint(argv[1], 0, &mode);
	info("[%s] mode %d", __func__, mode);

	ret = kstrtouint(argv[2], 0, &remosaic_crop_zoom_ratio);
	info("[%s] remosaic_crop_zoom_ratio %d", __func__, remosaic_crop_zoom_ratio);

	is_vendor_get_module_from_position(position, &module);
	WARN_ON(!module);

	sensor_peri = (struct is_device_sensor_peri *)module->private_data;
	WARN_ON(!sensor_peri);

	cis = &sensor_peri->cis;
	WARN_ON(!cis);
	WARN_ON(!cis->cis_data);

	cis->cis_data->cur_seamless_ctl.mode = mode;
	cis->cis_data->cur_seamless_ctl.remosaic_crop_zoom_ratio = remosaic_crop_zoom_ratio;

	ret = CALL_CISOPS(cis, cis_update_seamless_mode, cis->subdev);

	return count;
}
static DEVICE_ATTR_RW(test_seamless_mode);

static ssize_t test_i2c_block_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return sprintf(buf, "test_i2c_block\n");
}

/**
 * Command : adb shell "echo 0 1 2 3 > /sys/class/camera/sensor/test_i2c_block"
 * @param 0 Select sensor position
 * @param 1 Select sensor i2c block enable
 * @param 2 Select actuator i2c block enable
 * @param 3 Select eeprom i2c block enable
 */
static ssize_t test_i2c_block_store(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	bool is_all_eeprom_i2c_enable = true;
	bool is_device_i2c_block[DEVICE_TYPE_MAX] = {false, };
	int ret = 0, argc, position, i = 0;
	char **argv;
	struct is_device_sensor_peri *sensor_peri = NULL;
	struct is_module_enum *module = NULL;
	struct is_cis *cis = NULL;
	struct is_actuator *actuator = NULL;
	struct v4l2_subdev *subdev = NULL;
	struct is_device_sensor *device = NULL;
	struct i2c_client *device_client[DEVICE_TYPE_MAX] = {NULL, };
	struct is_core *core = is_get_is_core();
	struct is_vendor_private *vendor_priv = core->vendor.private_data;

	argv = argv_split(GFP_KERNEL, buf, &argc);
	if (!argv) {
		err("No argument!");
		return -EINVAL;
	}

	ret = kstrtouint(argv[0], 0, &position);
	info("[%s] sensor position(%d)\n", __func__, position);

	for (i = SENSOR_TYPE; i < DEVICE_TYPE_MAX; i++) {
		ret = kstrtobool(argv[i + 1], &is_device_i2c_block[i]);
		info("[%s] is_device_i2c_block[%d](%d)\n", __func__, i, is_device_i2c_block[i]);
	}

	is_vendor_get_module_from_position(position, &module);
	WARN_ON(!module);

	sensor_peri = (struct is_device_sensor_peri *)module->private_data;
	WARN_ON(!sensor_peri);

	subdev = module->subdev;
	WARN_ON(!subdev);

	device = v4l2_get_subdev_hostdata(subdev);
	WARN_ON(!device);

	info("[%s] sensor_name(%s) position(%d)\n", __func__, module->sensor_name, position);

	if (position >= SENSOR_POSITION_MAX || position < SENSOR_POSITION_REAR) {
		err("not available position");
		return -EINVAL;
	}

	cis = &sensor_peri->cis;
	if (cis) {
		device_client[SENSOR_TYPE] = cis->client;
		info("[%s] cis_addr(0x%x)\n", __func__, device_client[SENSOR_TYPE]->addr);
	} else
		err("not available cis");

	actuator = device->actuator[device->pdev->id];
	if (actuator) {
		device_client[ACTUATOR_TYPE] = actuator->client;
		info("[%s] actuator_addr(0x%x)\n", __func__, device_client[ACTUATOR_TYPE]->addr);
	} else
		err("not available actuator");

	device_client[EEPROM_TYPE] = vendor_priv->rom[module->pdata->rom_id].client;
	if (device_client[EEPROM_TYPE])
		info("[%s] eeprom_addr(0x%x)\n", __func__, device_client[EEPROM_TYPE]->addr);
	else
		err("not available eeprom_client");

	for (i = SENSOR_TYPE; i < DEVICE_TYPE_MAX; i++) {
		if (device_client[i]) {
			if (device_client[i]->addr)
				backup_i2c_addr_list[position][i] = device_client[i]->addr;

			device_client[i]->addr
				= is_device_i2c_block[i] ? 0 : backup_i2c_addr_list[position][i];
			i2c_block_current_state[position][i] = is_device_i2c_block[i];
		}
	}

	for (i = SENSOR_POSITION_REAR; i < SENSOR_POSITION_MAX; i++) {
		if (i2c_block_current_state[i][EEPROM_TYPE] == true) {
			is_all_eeprom_i2c_enable = false;
			break;
		}
	}

	vendor_priv->force_cal_reload = is_all_eeprom_i2c_enable ? false : true;
	info("[%s] force_cal_reload %s\n", __func__,
		is_all_eeprom_i2c_enable ? "disabled" : "enabled");

	return count;
}
static DEVICE_ATTR_RW(test_i2c_block);
#endif

static struct attribute *is_sysfs_attr_entries_sensor[] = {
	&dev_attr_rear_sensor_mode_factory.attr,
	&dev_attr_rear2_sensor_mode_factory.attr,
	&dev_attr_rear3_sensor_mode_factory.attr,
	&dev_attr_rear4_sensor_mode_factory.attr,
	&dev_attr_front_sensor_mode_factory.attr,
	&dev_attr_front2_sensor_mode_factory.attr,
#ifdef USE_SENSOR_DEBUG
	&dev_attr_adaptive_mipi_mode.attr,
	&dev_attr_test_mipi_mode.attr,
	&dev_attr_test_manual_mipi_cell_infos.attr,
	&dev_attr_test_auto_mipi_cell_infos.attr,
	&dev_attr_test_seamless_mode.attr,
	&dev_attr_test_i2c_block.attr,
#endif
	NULL,
};

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
struct attribute **pablo_vendor_sysfs_get_sensor_attr_tbl(void)
{
	return is_sysfs_attr_entries_sensor;
}
KUNIT_EXPORT_SYMBOL(pablo_vendor_sysfs_get_sensor_attr_tbl);
#endif

static const struct attribute_group is_sysfs_attr_group_sensor = {
	.attrs	= is_sysfs_attr_entries_sensor,
};

int is_create_sensor_sysfs(struct class *camera_class)
{
	int ret = 0;

	camera_sensor_dev = device_create(camera_class, NULL, 1, NULL, "sensor");
	if (IS_ERR(camera_sensor_dev)) {
		pr_err("failed to create sensor device!\n");
		return ret;
	}

	ret = sysfs_create_group(&camera_sensor_dev->kobj, &is_sysfs_attr_group_sensor);
	if (ret < 0) {
		pr_err("failed to add device group %s\n", is_sysfs_attr_group_sensor.name);
		return ret;
	}

	return ret;
}

void is_destroy_sensor_sysfs(struct class *camera_class)
{
	sysfs_remove_group(&camera_sensor_dev->kobj, &is_sysfs_attr_group_sensor);

	if (camera_class && camera_sensor_dev)
		device_destroy(camera_class, camera_sensor_dev->devt);
}

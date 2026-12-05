// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-kunit-test.h"
#include "pablo-subdev-api.h"
#include "is-device-sensor.h"

static struct pablo_kunit_subdev_api_ops *subdev_api_ops;

static struct pablo_subdev_api_test_ctx {
	struct is_device_sensor sensor;
	struct is_device_ischain device;
	struct is_frame frame;
	struct camera2_node_group node_group;
	struct is_resourcemgr resourcemgr;
} pkt_ctx;

static void pablo_is_crop_zoom_kunit_test(struct kunit *test)
{
	uint32_t crop_zoom_test_values[][3][4] = {
		{
			/* crop zoom true case */
			{ 0, 0, 3056, 1720 },
			{ 660, 146, 2350, 1322 },
			{ 0, 0, 4000, 2252 },
		},
		{
			/* crop zoom true case */
			{ 0, 0, 4080, 2296 },
			{ 230, 124, 2040, 1140 },
			{ 0, 0, 4000, 2252 },
		},
		{
			/* crop zoom false case */
			{ 0, 0, 2084, 1172 },
			{ 0, 0, 2084, 1172 },
			{ 0, 0, 4000, 2252 },
		},
	};
	struct is_crop *input, *incrop, *output;

	/* Test case 1: Conditions met for returning true */
	input = (struct is_crop *)crop_zoom_test_values[0][0];
	incrop = (struct is_crop *)crop_zoom_test_values[0][1];
	output = (struct is_crop *)crop_zoom_test_values[0][2];
	KUNIT_EXPECT_TRUE(test, subdev_api_ops->is_crop_zoom(input, incrop, output));

	/* Test case 2: Conditions met - output size is smaller than input, but still crop case */
	input = (struct is_crop *)crop_zoom_test_values[1][0];
	incrop = (struct is_crop *)crop_zoom_test_values[1][1];
	output = (struct is_crop *)crop_zoom_test_values[1][2];
	KUNIT_EXPECT_TRUE(test, subdev_api_ops->is_crop_zoom(input, incrop, output));

	/* Test case 3: Conditions not met - no valid area of the crop region outside */
	input = (struct is_crop *)crop_zoom_test_values[2][0];
	incrop = (struct is_crop *)crop_zoom_test_values[2][1];
	output = (struct is_crop *)crop_zoom_test_values[2][2];

	KUNIT_EXPECT_FALSE(test, subdev_api_ops->is_crop_zoom(input, incrop, output));
}

static void mock_dvfs_async_update_work_fn(struct work_struct *data)
{
	struct is_dvfs_ctrl *dvfs_ctrl =
		container_of((void *)data, struct is_dvfs_ctrl, async_update_work);
	u32 dvfs_t = dvfs_ctrl->async_ctrl.dvfs_t;

	dvfs_ctrl->cur_lv[dvfs_t] = dvfs_ctrl->async_ctrl.lv;
}

static void pablo_update_dvfs_for_zoom_kunit_test(struct kunit *test)
{
	int ret;
	struct pablo_crop_region crop_region[] = {
		{
			/* No scaling case */
			{ 0, 0, 4000, 2252 },
			{ 0, 0, 4080, 2252 },
			{ 0, 0, 4080, 2252 },
			{ 0, 0, 4080, 2252 },
			{ 0, 0, 4080, 2252 },
		},
		{
			/* Minimum dzoom ratio (x1.2) case */
			{ 0, 0, 3884, 2184 },
			{ 338, 191, 3208, 1802 },
			{ 0, 0, 4852, 2730 },
			{ 422, 238, 4008, 2254 },
			{ 0, 0, 4000, 2252 },
		},
		{
			/* Maximum dzoom ratio (x15) case */
			{ 0, 0, 3918, 2204 },
			{ 302, 171, 672, 376 },
			{ 0, 0, 3828, 2154 },
			{ 906, 513, 2020, 1130 },
			{ 0, 0, 4000, 2252 },
		},
	};
	static u32 test_sn_dvfs_data[][IS_DVFS_END] = {
		{ 0, 5, 9, 7, 0, 8, 3, 0, 1, 0 },
	};
	static struct is_dvfs_qos_data test_qos_data[] = {
		{ 0, 664, 664000 },
		{ 1, 533, 533000 },
		{ 2, 468, 468000 },
		{ 3, 400, 400000 },
		{ 4, 332, 332000 },
		{ 5, 234, 234000 },
		{ 6, 166, 166000 },
		{ 7, 100, 100000 },
	};
	struct is_dvfs_scenario_ctrl static_ctrl;
	struct is_dvfs_scenario_ctrl dynamic_ctrl;

	pkt_ctx.device.resourcemgr = &pkt_ctx.resourcemgr;
	pkt_ctx.device.sensor = &pkt_ctx.sensor;
	pkt_ctx.frame.node_group = &pkt_ctx.node_group;

	/* dvfs setting */
	INIT_WORK(&pkt_ctx.resourcemgr.dvfs_ctrl.async_update_work, mock_dvfs_async_update_work_fn);

	pkt_ctx.resourcemgr.dvfs_ctrl.static_ctrl = &static_ctrl;
	pkt_ctx.resourcemgr.dvfs_ctrl.dynamic_ctrl = &dynamic_ctrl;
	pkt_ctx.resourcemgr.dvfs_ctrl.dvfs_info.dvfs_data = &test_sn_dvfs_data[0];
	memcpy(&pkt_ctx.resourcemgr.dvfs_ctrl.dvfs_info.qos_tb[IS_DVFS_ISP], &test_qos_data,
	       sizeof(test_qos_data));
	static_ctrl.cur_scenario_id = 0;
	set_bit(IS_DVFS_PATH_ZOOM, &pkt_ctx.resourcemgr.dvfs_ctrl.dvfs_info.path[IS_DVFS_ISP]);

	pkt_ctx.sensor.image.framerate = 30;

	/* Test case 1: basic test */
	ret = subdev_api_ops->update_dvfs_for_zoom(&pkt_ctx.device, &pkt_ctx.frame, &crop_region[0]);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_LT(test, pkt_ctx.resourcemgr.dvfs_ctrl.cur_lv[IS_DVFS_ISP], 9);

	/* Test case 2: zoom x1.2 */
	ret = subdev_api_ops->update_dvfs_for_zoom(&pkt_ctx.device, &pkt_ctx.frame, &crop_region[1]);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_LT(test, pkt_ctx.resourcemgr.dvfs_ctrl.cur_lv[IS_DVFS_ISP], 9);

	/* Test case 3: zoom max */
	ret = subdev_api_ops->update_dvfs_for_zoom(&pkt_ctx.device, &pkt_ctx.frame, &crop_region[2]);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_LT(test, pkt_ctx.resourcemgr.dvfs_ctrl.cur_lv[IS_DVFS_ISP], 8);

	/* Test case 4: not change dvfs level on reprocessing mode */
	pkt_ctx.resourcemgr.dvfs_ctrl.cur_lv[IS_DVFS_ISP] = 9;
	pkt_ctx.resourcemgr.dvfs_ctrl.dynamic_ctrl->cur_frame_tick = 10;
	ret = subdev_api_ops->update_dvfs_for_zoom(&pkt_ctx.device, &pkt_ctx.frame, &crop_region[2]);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, pkt_ctx.resourcemgr.dvfs_ctrl.cur_lv[IS_DVFS_ISP], 9);

	/* Test case 5: Invalid input: resource manager is not initialized */
	pkt_ctx.device.resourcemgr = NULL;
	ret = subdev_api_ops->update_dvfs_for_zoom(&pkt_ctx.device, &pkt_ctx.frame, &crop_region[2]);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	cancel_work_sync(&pkt_ctx.resourcemgr.dvfs_ctrl.async_update_work);
}

static void pablo_update_dvfs_for_rnr_kunit_test(struct kunit *test)
{
	struct is_dvfs_ctrl *dvfs_ctrl;
	struct is_dvfs_rnr_mode *rnr_mode;
	int ret;

	/* Test case 1: resourcemgr NULL case */
	pkt_ctx.device.resourcemgr = NULL;
	ret = subdev_api_ops->update_dvfs_for_rnr(&pkt_ctx.device, true);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* Test case 2: Set same RNR state (no change) */
	pkt_ctx.device.resourcemgr = &pkt_ctx.resourcemgr;
	dvfs_ctrl = &pkt_ctx.resourcemgr.dvfs_ctrl;
	rnr_mode = &dvfs_ctrl->rnr_mode;

	rnr_mode->rnr = false;
	ret = subdev_api_ops->update_dvfs_for_rnr(&pkt_ctx.device, false);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_FALSE(test, rnr_mode->rnr);
}

static void pablo_update_dvfs_for_dvnr_kunit_test(struct kunit *test)
{
	struct is_dvfs_ctrl *dvfs_ctrl;
	struct is_dvfs_dvnr_mode *dvnr_mode;
	int ret;

	/* Test case 1: resourcemgr NULL case */
	pkt_ctx.device.resourcemgr = NULL;
	ret = subdev_api_ops->update_dvfs_for_dvnr(&pkt_ctx.device, true);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* Test case 2: Set same DVNR state (no change) */
	pkt_ctx.device.resourcemgr = &pkt_ctx.resourcemgr;
	dvfs_ctrl = &pkt_ctx.resourcemgr.dvfs_ctrl;
	dvnr_mode = &dvfs_ctrl->dvnr_mode;

	dvnr_mode->dvnr = false;
	ret = subdev_api_ops->update_dvfs_for_dvnr(&pkt_ctx.device, false);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_FALSE(test, dvnr_mode->dvnr);
}

static int pablo_subdev_api_kunit_test_init(struct kunit *test)
{
	memset(&pkt_ctx, 0, sizeof(pkt_ctx));
	subdev_api_ops = pablo_kunit_get_subdev_api_ops();

	return 0;
}

static void pablo_subdev_api_kunit_test_exit(struct kunit *test)
{
	subdev_api_ops = NULL;
}

static struct kunit_case pablo_subdev_api_kunit_test_cases[] = {
	KUNIT_CASE(pablo_is_crop_zoom_kunit_test),
	KUNIT_CASE(pablo_update_dvfs_for_zoom_kunit_test),
	KUNIT_CASE(pablo_update_dvfs_for_rnr_kunit_test),
	KUNIT_CASE(pablo_update_dvfs_for_dvnr_kunit_test),
	{},
};

struct kunit_suite pablo_subdev_api_kunit_test_suite = {
	.name = "pablo-subdev-api-kunit-test",
	.init = pablo_subdev_api_kunit_test_init,
	.exit = pablo_subdev_api_kunit_test_exit,
	.test_cases = pablo_subdev_api_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_subdev_api_kunit_test_suite);

MODULE_LICENSE("GPL");

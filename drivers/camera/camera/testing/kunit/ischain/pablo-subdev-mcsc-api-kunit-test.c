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
#include "pablo-subdev-mcsc-api.h"
#include "is-hw-chain.h"

#define ZOOM_DIVIDER   PRECISION
#define ZOOM_RATIO_X1  GET_ZOOM_RATIO(10, 10)
#define ZOOM_RATIO_X2  GET_ZOOM_RATIO(10, 20)
#define ZOOM_RATIO_X6  GET_ZOOM_RATIO(10, 60)
#define ZOOM_RATIO_X15 GET_ZOOM_RATIO(10, 150)

static struct pablo_kunit_subdev_mcsc_api_ops *subdev_mcsc_api_ops;

struct mcsc_api_crop_test_cases {
	struct is_crop input;
	struct is_crop incrop;
	struct is_crop output;
	u32 zoom_ratio;
};

struct mcsc_api_crop_test_expected {
	struct is_crop crop_base;
	struct is_crop crop_src;
};

static struct mcsc_api_crop_test_cases crop_test_cases[] = {
	{
		/* zoom x1 case */
		.input = { .x = 0, .y = 0, .w = 4080, .h = 2296 },
		.incrop = { .x = 0, .y = 0, .w = 4080, .h = 2296 },
		.output = { .x = 0, .y = 0, .w = 4000, .h = 2252 },
		.zoom_ratio = ZOOM_RATIO_X1,
	},
	{
		/* zoom x2 case */
		.input = { .x = 0, .y = 0, .w = 4080, .h = 2296 },
		.incrop = { .x = 0, .y = 0, .w = 4080, .h = 2296 },
		.output = { .x = 0, .y = 0, .w = 4000, .h = 2252 },
		.zoom_ratio = ZOOM_RATIO_X2,
	},
	{
		/* zoom x6 case */
		.input = { .x = 0, .y = 0, .w = 2300, .h = 1294 },
		.incrop = { .x = 470, .y = 262, .w = 1388, .h = 752 },
		.output = { .x = 0, .y = 0, .w = 4000, .h = 2252 },
		.zoom_ratio = ZOOM_RATIO_X6,
	},
	{
		/* zoom x15 case */
		.input = { .x = 0, .y = 0, .w = 1274, .h = 718 },
		.incrop = { .x = 304, .y = 172, .w = 666, .h = 374 },
		.output = { .x = 0, .y = 0, .w = 4000, .h = 2252 },
		.zoom_ratio = ZOOM_RATIO_X15,
	},
};

static struct pablo_subdev_mcsc_api_test_ctx {
	struct is_device_ischain device;
	struct is_frame frame;
	struct camera2_node_group node_group;
} pkt_ctx;

static void pablo_is_mcsc_slot_kunit_test(struct kunit *test)
{
	int i;
	u32 valid_mcsc_slots[] = {
		IS_LVN_MCSC_P0, IS_LVN_MCSC_P1, IS_LVN_MCSC_P2,
		IS_LVN_MCSC_P3, IS_LVN_MCSC_P4, IS_LVN_MCSC_P5,
	};
	u32 invalid_mcsc_slots[] = {
		0x0,
		IS_VIDEO_COMMON,
		IS_LVN_MCSC_P0 - 1,
#if IS_ENABLED(CONFIG_MCSC_HDR_PATH)
		IS_LVN_MCSC_HDR + 1,
#else
		IS_LVN_MCSC_P5 + 1,
#endif
		IS_VIDEO_MAX_NUM,
		0xFFFFFFFF,
	};

	/* Test case 1: Valid MCSC slot IDs */
	for (i = 0; i < ARRAY_SIZE(valid_mcsc_slots); i++)
		KUNIT_EXPECT_TRUE(test, subdev_mcsc_api_ops->is_mcsc_slot(valid_mcsc_slots[i]));

	/* Test case 2: Invalid MCSC slot ID */
	for (i = 0; i < ARRAY_SIZE(invalid_mcsc_slots); i++)
		KUNIT_EXPECT_FALSE(test, subdev_mcsc_api_ops->is_mcsc_slot(invalid_mcsc_slots[i]));
}

static void pablo_calc_mcsc_crop_region_with_size_kunit_test(struct kunit *test)
{
	int i;
	struct is_crop crop_base;
	struct is_crop crop_src;

	struct mcsc_api_crop_test_expected crop_test_expected[] = {
		/* zoom x1 case */
		{
			{ .x = 0, .y = 0, .w = 4080, .h = 2296 },
			{ .x = 0, .y = 0, .w = 4080, .h = 2296 },
		},
		/* zoom x2 case */
		{
			{ .x = 0, .y = 0, .w = 4080, .h = 2296 },
			{ .x = 0, .y = 0, .w = 4080, .h = 2296 },
		},
		/* zoom x6 case */
		{
			{ .x = 0, .y = 0, .w = 4002, .h = 2252 },
			{ .x = 818, .y = 456, .w = 2414, .h = 1308 },
		},
		/* zoom x15 case */
		{
			{ .x = 0, .y = 0, .w = 3822, .h = 2154 },
			{ .x = 912, .y = 516, .w = 1998, .h = 1122 },
		},
	};

	for (i = 0; i < ARRAY_SIZE(crop_test_cases); i++) {
		subdev_mcsc_api_ops->calc_mcsc_crop_region_with_size(&crop_test_cases[i].input,
								     &crop_test_cases[i].incrop,
								     &crop_test_cases[i].output,
								     &crop_base, &crop_src);

		KUNIT_EXPECT_EQ_MSG(test, crop_base.w, crop_test_expected[i].crop_base.w,
				    "%dth test case failed", i);
		KUNIT_EXPECT_EQ_MSG(test, crop_base.h, crop_test_expected[i].crop_base.h,
				    "%dth test case failed", i);
		KUNIT_EXPECT_EQ_MSG(test, crop_src.x, crop_test_expected[i].crop_src.x,
				    "%dth test case failed", i);
		KUNIT_EXPECT_EQ_MSG(test, crop_src.y, crop_test_expected[i].crop_src.y,
				    "%dth test case failed", i);
		KUNIT_EXPECT_EQ_MSG(test, crop_src.w, crop_test_expected[i].crop_src.w,
				    "%dth test case failed", i);
		KUNIT_EXPECT_EQ_MSG(test, crop_src.h, crop_test_expected[i].crop_src.h,
				    "%dth test case failed", i);
	}
}

static void pablo_calc_mcsc_crop_region_with_ratio_kunit_test(struct kunit *test)
{
	int i;
	struct is_crop crop_base;
	struct is_crop crop_src;

	struct mcsc_api_crop_test_expected crop_test_expected[] = {
		/* zoom x1 case */
		{
			{ .x = 0, .y = 0, .w = 4080, .h = 2296 },
			{ .x = 0, .y = 0, .w = 4080, .h = 2296 },
		},
		/* zoom x2 case */
		{
			{ .x = 0, .y = 0, .w = 4080, .h = 2296 },
			{ .x = 0, .y = 0, .w = 4080, .h = 2296 },
		},
		/* zoom x6 case */
		{
			{ .x = 0, .y = 0, .w = 4004, .h = 2252 },
			{ .x = 818, .y = 455, .w = 2420, .h = 1310 },
		},
		/* zoom x15 case */
		{
			{ .x = 0, .y = 0, .w = 3822, .h = 2154 },
			{ .x = 912, .y = 516, .w = 2000, .h = 1124 },
		},
	};

	for (i = 0; i < ARRAY_SIZE(crop_test_cases); i++) {
		if (crop_test_cases[i].output.w > MCSC_LINE_BUF_SIZE)
			continue;

		subdev_mcsc_api_ops->calc_mcsc_crop_region_with_ratio(
			&crop_test_cases[i].input, &crop_test_cases[i].incrop,
			&crop_test_cases[i].output, &crop_base, &crop_src, ZOOM_DIVIDER,
			crop_test_cases[i].zoom_ratio);

		KUNIT_EXPECT_EQ_MSG(test, crop_base.w, crop_test_expected[i].crop_base.w,
				    "%dth test case failed", i);
		KUNIT_EXPECT_EQ_MSG(test, crop_base.h, crop_test_expected[i].crop_base.h,
				    "%dth test case failed", i);
		KUNIT_EXPECT_EQ_MSG(test, crop_src.x, crop_test_expected[i].crop_src.x,
				    "%dth test case failed", i);
		KUNIT_EXPECT_EQ_MSG(test, crop_src.y, crop_test_expected[i].crop_src.y,
				    "%dth test case failed", i);
		KUNIT_EXPECT_EQ_MSG(test, crop_src.w, crop_test_expected[i].crop_src.w,
				    "%dth test case failed", i);
		KUNIT_EXPECT_EQ_MSG(test, crop_src.h, crop_test_expected[i].crop_src.h,
				    "%dth test case failed", i);
	}
}

static void pablo_calc_mcsc_incrop_region_kunit_test(struct kunit *test)
{
	struct camera2_node node = { .vid = IS_LVN_MCSC_P0 };

	struct is_crop input = { .x = 0, .y = 0, .w = 1920, .h = 1080 };
	struct is_crop incrop = { .x = 100, .y = 50, .w = 1000, .h = 800 };
	u32 zoom_value;
	u32 zoom_divider = ZOOM_DIVIDER;
	int shift_x = 0;
	int shift_y = 0;
	u32 crop_type = SCALER_CROPPING_TYPE_CENTER_ONLY;
	int ret;

	/* Test case 1:  zoom_ratio < 1.0x */
	zoom_value = 1 * zoom_divider - 10;
	ret = pablo_calc_mcsc_incrop_region(&pkt_ctx.device, &pkt_ctx.frame, &node, input, &incrop,
					    zoom_divider, zoom_value, shift_x, shift_y, crop_type);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	/* Test case 2:  zoom_ratio 1.0x */
	zoom_value = 1 * zoom_divider;
	ret = pablo_calc_mcsc_incrop_region(&pkt_ctx.device, &pkt_ctx.frame, &node, input, &incrop,
					    zoom_divider, zoom_value, shift_x, shift_y, crop_type);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, incrop.w, 1000);
	KUNIT_EXPECT_EQ(test, incrop.h, 800);
	KUNIT_EXPECT_EQ(test, incrop.x, 460);
	KUNIT_EXPECT_EQ(test, incrop.y, 140);

	/* Test case 3:  zoom_ratio > 2.0, 3.0x */
	zoom_value = 3 * zoom_divider;
	incrop = (struct is_crop){ .x = 100, .y = 50, .w = 1000, .h = 800 };

	ret = pablo_calc_mcsc_incrop_region(&pkt_ctx.device, &pkt_ctx.frame, &node, input, &incrop,
					    zoom_divider, zoom_value, shift_x, shift_y, crop_type);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, incrop.w, 336);
	KUNIT_EXPECT_EQ(test, incrop.h, 268);
	KUNIT_EXPECT_EQ(test, incrop.x, 792);
	KUNIT_EXPECT_EQ(test, incrop.y, 406);

	/* Test case 4:  zoom_ratio 3.0x, shift_x, shift_y  */
	shift_x = 5;
	shift_y = 4;
	incrop = (struct is_crop){ .x = 100, .y = 50, .w = 1000, .h = 800 };

	ret = pablo_calc_mcsc_incrop_region(&pkt_ctx.device, &pkt_ctx.frame, &node, input, &incrop,
					    zoom_divider, zoom_value, shift_x, shift_y, crop_type);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, incrop.x, 792);
	KUNIT_EXPECT_EQ(test, incrop.y, 406);

	/* Test case 5:  zoom_ratio 3.0x, shift_x, shift_y, crop_type */
	crop_type = SCALER_CROPPING_TYPE_FREEFORM;
	incrop = (struct is_crop){ .x = 100, .y = 50, .w = 1000, .h = 800 };

	ret = pablo_calc_mcsc_incrop_region(&pkt_ctx.device, &pkt_ctx.frame, &node, input, &incrop,
					    zoom_divider, zoom_value, shift_x, shift_y, crop_type);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, incrop.x, 786);
	KUNIT_EXPECT_EQ(test, incrop.y, 402);
}

static void pablo_find_mcsc_node_with_max_height_kunit_test(struct kunit *test)
{
	int i;

	/* Initialize the frame and node group */
	pkt_ctx.frame.node_group = &pkt_ctx.node_group;

	for (i = 0; i < CAPTURE_NODE_MAX; i++) {
		pkt_ctx.node_group.capture[i].vid = 0;
		pkt_ctx.node_group.capture[i].request = 0;
	}

	/* Test case 1: No MCSC nodes */
	KUNIT_EXPECT_EQ(test, pablo_find_mcsc_node_with_max_height(&pkt_ctx.frame),
			CAPTURE_NODE_MAX);

	/* Test case 2: One MCSC node */
	pkt_ctx.node_group.capture[0].vid = IS_LVN_MCSC_P0;
	pkt_ctx.node_group.capture[0].request = BIT(0);
	((struct is_crop *)pkt_ctx.node_group.capture[0].output.cropRegion)->w = 2400;
	((struct is_crop *)pkt_ctx.node_group.capture[0].output.cropRegion)->h = 1350;
	KUNIT_EXPECT_EQ(test, pablo_find_mcsc_node_with_max_height(&pkt_ctx.frame), 0);

	/* Test case 3: Multiple MCSC nodes with different heights */
	pkt_ctx.node_group.capture[1].vid = IS_LVN_MCSC_P1;
	pkt_ctx.node_group.capture[1].request = BIT(0);
	((struct is_crop *)pkt_ctx.node_group.capture[1].output.cropRegion)->w = 4000;
	((struct is_crop *)pkt_ctx.node_group.capture[1].output.cropRegion)->h = 2252;
	KUNIT_EXPECT_EQ(test, pablo_find_mcsc_node_with_max_height(&pkt_ctx.frame), 1);

	pkt_ctx.node_group.capture[2].vid = IS_LVN_MCSC_P2;
	pkt_ctx.node_group.capture[2].request = BIT(0);
	((struct is_crop *)pkt_ctx.node_group.capture[2].output.cropRegion)->w = 1920;
	((struct is_crop *)pkt_ctx.node_group.capture[2].output.cropRegion)->h = 1080;
	KUNIT_EXPECT_EQ(test, pablo_find_mcsc_node_with_max_height(&pkt_ctx.frame), 1);

	/* Test case 4: Multiple MCSC nodes with the same height */
	((struct is_crop *)pkt_ctx.node_group.capture[1].output.cropRegion)->w = 2400;
	((struct is_crop *)pkt_ctx.node_group.capture[1].output.cropRegion)->h = 1350;
	KUNIT_EXPECT_EQ(test, pablo_find_mcsc_node_with_max_height(&pkt_ctx.frame), 0);

	/* Test case 5: Non-MCSC node is ignored - assign a non-MCSC slot */
	pkt_ctx.node_group.capture[2].vid = IS_VIDEO_COMMON;
	pkt_ctx.node_group.capture[2].request = BIT(0);
	((struct is_crop *)pkt_ctx.node_group.capture[2].output.cropRegion)->h = 480;
	KUNIT_EXPECT_EQ(test, pablo_find_mcsc_node_with_max_height(&pkt_ctx.frame), 0);

	/* Test case 6: Node without request is ignored */
	pkt_ctx.node_group.capture[3].vid = IS_LVN_MCSC_P3;
	pkt_ctx.node_group.capture[3].request = 0;
	((struct is_crop *)pkt_ctx.node_group.capture[3].output.cropRegion)->h = 480;
	KUNIT_EXPECT_EQ(test, pablo_find_mcsc_node_with_max_height(&pkt_ctx.frame), 0);
}

static void pablo_get_mcsc_crop_region_kunit_test(struct kunit *test)
{
	int node_id = 0, ret;
	struct pablo_crop_region crop_region;

	struct camera2_node ldr_node = { .vid = IS_LVN_MCSC_P0,
					 .input = { .cropRegion = { 0, 0, 1920, 1080 } },
					 .output = { .cropRegion = { 0, 0, 1920, 1080 } } };

	struct camera2_node cap_node = { .vid = IS_LVN_MCSC_P0,
					 .input = { .cropRegion = { 100, 50, 1000, 800 } },
					 .output = { .cropRegion = { 0, 0, 1280, 720 } } };

	pkt_ctx.frame.node_group->leader = ldr_node;
	pkt_ctx.frame.node_group->capture[0] = cap_node;

	ret = pablo_get_mcsc_crop_region(&pkt_ctx.device, &pkt_ctx.frame, node_id, &crop_region);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, crop_region.input.w, 1920);
	KUNIT_EXPECT_EQ(test, crop_region.input.h, 1080);
	KUNIT_EXPECT_EQ(test, crop_region.incrop.w, 1000);
	KUNIT_EXPECT_EQ(test, crop_region.incrop.h, 800);
	KUNIT_EXPECT_EQ(test, crop_region.output.w, 1280);
	KUNIT_EXPECT_EQ(test, crop_region.output.h, 720);
}

static void pablo_get_mcsc_crop_region_with_ratio_kunit_test(struct kunit *test)
{
	int node_id = 0, ret;
	int shift_x = 0;
	int shift_y = 0;
	struct pablo_crop_region crop_region;
	u32 crop_type = SCALER_CROPPING_TYPE_CENTER_ONLY;
	u32 zoom_ratio = ZOOM_RATIO_X1;

	struct camera2_node ldr_node = { .vid = IS_LVN_MCSC_P0,
					 .input = { .cropRegion = { 0, 0, 1920, 1080 } },
					 .output = { .cropRegion = { 0, 0, 1920, 1080 } } };

	struct camera2_node cap_node = { .vid = IS_LVN_MCSC_P0,
					 .input = { .cropRegion = { 100, 50, 1000, 800 } },
					 .output = { .cropRegion = { 0, 0, 1280, 720 } } };

	pkt_ctx.frame.node_group->leader = ldr_node;
	pkt_ctx.frame.node_group->capture[0] = cap_node;

	ret = pablo_get_mcsc_crop_region_with_ratio(&pkt_ctx.device, &pkt_ctx.frame, node_id,
						    ZOOM_DIVIDER, zoom_ratio, shift_x, shift_y,
						    crop_type, &crop_region);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, crop_region.input.w, 1920);
	KUNIT_EXPECT_EQ(test, crop_region.input.h, 1080);
	KUNIT_EXPECT_EQ(test, crop_region.incrop.w, 1000);
	KUNIT_EXPECT_EQ(test, crop_region.incrop.h, 800);
	KUNIT_EXPECT_EQ(test, crop_region.output.w, 1280);
	KUNIT_EXPECT_EQ(test, crop_region.output.h, 720);
}

static int pablo_subdev_mcsc_api_kunit_test_init(struct kunit *test)
{
	memset(&pkt_ctx, 0, sizeof(pkt_ctx));
	pkt_ctx.frame.node_group = &pkt_ctx.node_group;

	subdev_mcsc_api_ops = pablo_kunit_get_subdev_mcsc_api_ops();

	return 0;
}

static void pablo_subdev_mcsc_api_kunit_test_exit(struct kunit *test)
{
	subdev_mcsc_api_ops = NULL;
}

static struct kunit_case pablo_subdev_mcsc_api_kunit_test_cases[] = {
	KUNIT_CASE(pablo_is_mcsc_slot_kunit_test),
	KUNIT_CASE(pablo_calc_mcsc_crop_region_with_size_kunit_test),
	KUNIT_CASE(pablo_calc_mcsc_crop_region_with_ratio_kunit_test),
	KUNIT_CASE(pablo_calc_mcsc_incrop_region_kunit_test),
	KUNIT_CASE(pablo_find_mcsc_node_with_max_height_kunit_test),
	KUNIT_CASE(pablo_get_mcsc_crop_region_kunit_test),
	KUNIT_CASE(pablo_get_mcsc_crop_region_with_ratio_kunit_test),
	{},
};

struct kunit_suite pablo_subdev_mcsc_api_kunit_test_suite = {
	.name = "pablo-subdev-mcsc-api-kunit-test",
	.init = pablo_subdev_mcsc_api_kunit_test_init,
	.exit = pablo_subdev_mcsc_api_kunit_test_exit,
	.test_cases = pablo_subdev_mcsc_api_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_subdev_mcsc_api_kunit_test_suite);

MODULE_LICENSE("GPL");

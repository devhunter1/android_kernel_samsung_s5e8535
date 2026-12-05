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
#include "is-subdev-ctrl.h"
#include "is-device-ischain.h"
#include "is-device-sensor.h"

const struct is_subdev_ops *pablo_get_is_subdev_paf_ops(void);

static struct test_ctx {
	struct is_video_ctx vctx;
	struct is_group group;
	struct is_queue iq;
	struct is_device_ischain idi;
	struct is_region is_region;
	struct is_frame frame;
	struct is_vb2_buf vbuf;
	struct dma_buf dbuf;
	struct vb2_queue vq;
	struct camera2_shot_ext shot_ext;
	struct is_param_region parameter;
	const struct is_subdev_ops *ops;
} test_ctx;

static enum is_video_dev_num _test_vector[] = {
	/* dma out */
	IS_LVN_PDP0_STAT,
	IS_LVN_PDP1_STAT,
	IS_LVN_PDP2_STAT,
	/* invalid vid */
	IS_VIDEO_COMMON,
};

static void pablo_subdev_paf_tag_kunit_test(struct kunit *test)
{
	int ret, i;
	const struct is_subdev_ops *ops = test_ctx.ops;
	struct is_device_ischain *idi = &test_ctx.idi;
	struct is_subdev *subdev = &idi->group[GROUP_SLOT_PAF]->leader;
	struct is_frame *frame = &test_ctx.frame;
	struct camera2_node *node = &frame->node_group->leader;
	struct camera2_node *cap_node;
	struct is_sub_buf *sbuf = &test_ctx.iq.out_buf[0];

	for (i = 0; i < sizeof(_test_vector) / sizeof(enum is_video_dev_num); i++) {
		cap_node = &frame->node_group->capture[0];
		cap_node->vid = _test_vector[i];
		cap_node->request = 1;

		sbuf->sub[0].dbuf[0] = &test_ctx.dbuf;

		ret = ops->tag(subdev, idi, frame, node);
		if (cap_node->vid == IS_VIDEO_COMMON) {
			/* not paf slot */
			KUNIT_EXPECT_EQ(test, ret, 0);
			KUNIT_EXPECT_PTR_EQ(test, frame->dbuf_pdp_stat[0], NULL);
		} else {
			/* paf slot */
			KUNIT_EXPECT_EQ(test, ret, 0);
			KUNIT_EXPECT_PTR_EQ(test, frame->dbuf_pdp_stat[0], &test_ctx.dbuf);
		}

		frame->dbuf_pdp_stat[0] = NULL;
		sbuf->sub[0].dbuf[0] = NULL;
	}
}

static int pablo_subdev_paf_kunit_test_init(struct kunit *test)
{
	struct is_device_ischain *idi = &test_ctx.idi;
	struct is_frame *frame = &test_ctx.frame;

	test_ctx.ops = pablo_get_is_subdev_paf_ops();
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_ctx.ops);

	test_ctx.vctx.queue = &test_ctx.iq;
	test_ctx.vq.drv_priv = &test_ctx.vctx;
	test_ctx.vbuf.vb.vb2_buf.vb2_queue = &test_ctx.vq;
	frame->vbuf = &test_ctx.vbuf;
	frame->shot_ext = &test_ctx.shot_ext;
	frame->shot = &test_ctx.shot_ext.shot;
	frame->node_group = &test_ctx.shot_ext.node_group;
	frame->parameter = &test_ctx.parameter;
	idi->is_region = &test_ctx.is_region;
	idi->group[GROUP_SLOT_PAF] = &test_ctx.group;

	return 0;
}

static void pablo_subdev_paf_kunit_test_exit(struct kunit *test)
{
}

static struct kunit_case pablo_subdev_paf_kunit_test_cases[] = {
	KUNIT_CASE(pablo_subdev_paf_tag_kunit_test),
	{},
};

struct kunit_suite pablo_subdev_paf_kunit_test_suite = {
	.name = "pablo-subdev-paf-kunit-test",
	.init = pablo_subdev_paf_kunit_test_init,
	.exit = pablo_subdev_paf_kunit_test_exit,
	.test_cases = pablo_subdev_paf_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_subdev_paf_kunit_test_suite);

MODULE_LICENSE("GPL");

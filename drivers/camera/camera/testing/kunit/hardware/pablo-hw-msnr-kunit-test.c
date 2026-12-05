// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-kunit-test.h"
#include "is-hw-ip.h"
#include "pablo-hw-msnr.h"
#include "is-hw-api-msnr-v13.h"

static struct pablo_hw_msnr_kunit_test_ctx {
	struct is_hw_ip hw_ip;
	struct is_hardware hardware;
	struct is_interface_ischain itfc;
	struct is_framemgr framemgr;
	struct is_frame frame;
	struct camera2_shot_ext shot_ext;
	struct camera2_shot shot;
	struct is_param_region parameter;
	struct is_mem mem;
	struct is_mem_ops memops;
	struct msnr_param msnr_param;
	struct is_region region;
	void *test_addr;
	struct is_hw_ip_ops hw_ops;
	struct is_hw_ip_ops *org_hw_ops;
	struct is_hardware_ops hardware_ops;
	struct pablo_ictrl_csub *ictrl_orig;
	int hw_slot;
} test_ctx;

/* Define the test cases. */

static int __reset_stub(struct is_hw_ip *hw_ip, u32 instance)
{
	return 0;
}

static void pablo_hw_msnr_open_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, init, instance, false, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, deinit, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

#if (IS_ENABLED(CONFIG_PABLO_ICTRL))
static void __hw_msnr_ictrl_init(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_hw_msnr *hw_msnr;

	hw_msnr = (struct is_hw_msnr *)hw_ip->priv_info;
	test_ctx.ictrl_orig = hw_msnr->pcc->ictrl;
	hw_msnr->pcc->ictrl = kunit_kzalloc(test, sizeof(struct pablo_ictrl_csub), 0);
	hw_msnr->pcc->ictrl->base = kunit_kzalloc(test, 0x800, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, hw_msnr->pcc->ictrl->base);
}

static void __hw_msnr_ictrl_deinit(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_hw_msnr *hw_msnr;

	hw_msnr = (struct is_hw_msnr *)hw_ip->priv_info;
	if (hw_msnr->pcc->ictrl) {
		kunit_kfree(test, hw_msnr->pcc->ictrl->base);
		kunit_kfree(test, hw_msnr->pcc->ictrl);
		hw_msnr->pcc->ictrl = test_ctx.ictrl_orig;
	}
}
#else
#define __hw_msnr_ictrl_init(test)   ((void)(test), 0)
#define __hw_msnr_ictrl_deinit(test) ((void)(test), 0)
#endif

static void __open_init_setparam(struct is_hw_ip *hw_ip, u32 instance, struct kunit *test)
{
	int ret;
	ulong hw_map = 0;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, init, instance, false, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	test_ctx.frame.shot = &test_ctx.shot;
	test_ctx.frame.shot_ext = &test_ctx.shot_ext;
	test_ctx.frame.node_group = &test_ctx.shot_ext.node_group;
	test_ctx.frame.parameter = &test_ctx.parameter;
	hw_ip->region[instance] = &test_ctx.region;

	set_bit(hw_ip->id, &hw_map);

	__hw_msnr_ictrl_init(test);

	ret = CALL_HWIP_OPS(hw_ip, enable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void __set_param_4_shot(struct is_param_region *param_region)
{
	set_bit(PARAM_MSNR_CIN_L0, test_ctx.frame.pmap);
	set_bit(PARAM_MSNR_CIN_L1, test_ctx.frame.pmap);
	set_bit(PARAM_MSNR_CIN_L2, test_ctx.frame.pmap);
	set_bit(PARAM_MSNR_CIN_L3, test_ctx.frame.pmap);
	set_bit(PARAM_MSNR_CIN_L4, test_ctx.frame.pmap);
	set_bit(PARAM_MSNR_COUT_YUV, test_ctx.frame.pmap);
	set_bit(PARAM_MSNR_WDMA_LME, test_ctx.frame.pmap);

	param_region->msnr.cin_msnr_l0.cmd = OTF_INPUT_COMMAND_ENABLE;
	param_region->msnr.cin_msnr_l0.format = OTF_INPUT_FORMAT_Y;
	param_region->msnr.cin_msnr_l0.bitwidth = 0;
	param_region->msnr.cin_msnr_l0.order = 0;
	param_region->msnr.cin_msnr_l0.width = 1920;
	param_region->msnr.cin_msnr_l0.height = 1440;
	param_region->msnr.cin_msnr_l0.bayer_crop_width = 1920;
	param_region->msnr.cin_msnr_l0.bayer_crop_height = 1440;

	param_region->msnr.cin_msnr_l1.cmd = OTF_INPUT_COMMAND_ENABLE;
	param_region->msnr.cin_msnr_l1.format = OTF_INPUT_FORMAT_YUV444;
	param_region->msnr.cin_msnr_l1.bitwidth = 0;
	param_region->msnr.cin_msnr_l1.order = 0;
	param_region->msnr.cin_msnr_l1.width = 960;
	param_region->msnr.cin_msnr_l1.height = 720;
	param_region->msnr.cin_msnr_l1.bayer_crop_width = 960;
	param_region->msnr.cin_msnr_l1.bayer_crop_height = 720;

	param_region->msnr.cin_msnr_l2.cmd = OTF_INPUT_COMMAND_ENABLE;
	param_region->msnr.cin_msnr_l2.format = OTF_INPUT_FORMAT_YUV444;
	param_region->msnr.cin_msnr_l2.bitwidth = 0;
	param_region->msnr.cin_msnr_l2.order = 0;
	param_region->msnr.cin_msnr_l2.width = 480;
	param_region->msnr.cin_msnr_l2.height = 360;
	param_region->msnr.cin_msnr_l2.bayer_crop_width = 480;
	param_region->msnr.cin_msnr_l2.bayer_crop_height = 360;

	param_region->msnr.cin_msnr_l3.cmd = OTF_INPUT_COMMAND_ENABLE;
	param_region->msnr.cin_msnr_l3.format = OTF_INPUT_FORMAT_YUV444;
	param_region->msnr.cin_msnr_l3.bitwidth = 0;
	param_region->msnr.cin_msnr_l3.order = 0;
	param_region->msnr.cin_msnr_l3.width = 240;
	param_region->msnr.cin_msnr_l3.height = 180;
	param_region->msnr.cin_msnr_l3.bayer_crop_width = 240;
	param_region->msnr.cin_msnr_l3.bayer_crop_height = 180;

	param_region->msnr.cin_msnr_l4.cmd = OTF_INPUT_COMMAND_ENABLE;
	param_region->msnr.cin_msnr_l4.format = OTF_INPUT_FORMAT_YUV444;
	param_region->msnr.cin_msnr_l4.bitwidth = 0;
	param_region->msnr.cin_msnr_l4.order = 0;
	param_region->msnr.cin_msnr_l4.width = 120;
	param_region->msnr.cin_msnr_l4.height = 90;
	param_region->msnr.cin_msnr_l4.bayer_crop_width = 120;
	param_region->msnr.cin_msnr_l4.bayer_crop_height = 90;

	param_region->msnr.cout_msnr_yuv.cmd = OTF_OUTPUT_COMMAND_ENABLE;
	param_region->msnr.cout_msnr_yuv.format = OTF_OUTPUT_FORMAT_YUV444;
	param_region->msnr.cout_msnr_yuv.bitwidth = OTF_OUTPUT_BIT_WIDTH_12BIT;
	param_region->msnr.cout_msnr_yuv.order = 2;
	param_region->msnr.cout_msnr_yuv.width = 1920;
	param_region->msnr.cout_msnr_yuv.height = 1440;

	param_region->msnr.wdma_lme.cmd = DMA_OUTPUT_COMMAND_ENABLE;
	param_region->msnr.wdma_lme.format = DMA_INOUT_FORMAT_Y;
	param_region->msnr.wdma_lme.width = 320;
	param_region->msnr.wdma_lme.height = 240;
	param_region->msnr.wdma_lme.bitwidth = 8;
	param_region->msnr.wdma_lme.msb = 7;
	param_region->msnr.wdma_lme.plane = 1;
}

static void __deinit_close(struct is_hw_ip *hw_ip, u32 instance, struct kunit *test)
{
	int ret;
	ulong hw_map = 0;

	set_bit(hw_ip->id, &hw_map);

	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, deinit, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_msnr_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_msnr_shot_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_hw_msnr *hw_msnr;

	set_bit(hw_ip->id, &hw_map);
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	hw_msnr = (struct is_hw_msnr *)hw_ip->priv_info;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_msnr_check_perframe_kunit_test(struct kunit *test)
{
	int ret, i;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_hw_msnr *hw_msnr;
	struct is_crop ret_crop = {
		0,
	};
	u32 resolution[][2] = {
		{ 1920, 1440 },
		{ 960, 768 },
		{ 480, 384 },
	};
	u32 width, height;
	u32 l0_width, l0_height;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, instance, test);

	__set_param_4_shot(param_region);

	hw_msnr = (struct is_hw_msnr *)hw_ip->priv_info;
	for (i = 0; i < ARRAY_SIZE(resolution); i++) {
		l0_width = resolution[i][0];
		l0_height = resolution[i][1];
		param_region->msnr.cin_msnr_l0.width = l0_width;
		param_region->msnr.cin_msnr_l0.height = l0_height;
		param_region->msnr.cin_msnr_l1.width = l0_width / 2;
		param_region->msnr.cin_msnr_l1.height = l0_height / 2;
		param_region->msnr.cin_msnr_l2.width = l0_width / 4;
		param_region->msnr.cin_msnr_l2.height = l0_height / 4;
		param_region->msnr.cin_msnr_l3.width = l0_width / 8;
		param_region->msnr.cin_msnr_l3.height = l0_height / 8;
		param_region->msnr.cin_msnr_l4.width = l0_width / 16;
		param_region->msnr.cin_msnr_l4.height = l0_height / 16;
		param_region->msnr.cout_msnr_yuv.width = l0_width;
		param_region->msnr.cout_msnr_yuv.height = l0_height;
		ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
		KUNIT_EXPECT_EQ(test, ret, 0);
		UTC_UPDATE_FLAG(utc_flag, test);
		msnr_hw_g_chain_img_size_l0(hw_ip->pmio, &width, &height);
		KUNIT_EXPECT_EQ(test, width, l0_width);
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_EQ(test, height, l0_height);
		UTC_UPDATE_FLAG(utc_flag, test);
		msnr_hw_g_chain_img_size_l1(hw_ip->pmio, &width, &height);
		KUNIT_EXPECT_EQ(test, width, l0_width / 2);
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_EQ(test, height, l0_height / 2);
		UTC_UPDATE_FLAG(utc_flag, test);
		msnr_hw_g_chain_img_size_l2(hw_ip->pmio, &width, &height);
		KUNIT_EXPECT_EQ(test, width, l0_width / 4);
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_EQ(test, height, l0_height / 4);
		UTC_UPDATE_FLAG(utc_flag, test);
		msnr_hw_g_chain_img_size_l3(hw_ip->pmio, &width, &height);
		KUNIT_EXPECT_EQ(test, width, l0_width / 8);
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_EQ(test, height, l0_height / 8);
		UTC_UPDATE_FLAG(utc_flag, test);
		msnr_hw_g_chain_img_size_l4(hw_ip->pmio, &width, &height);
		KUNIT_EXPECT_EQ(test, width, l0_width / 16);
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_EQ(test, height, l0_height / 16);
		UTC_UPDATE_FLAG(utc_flag, test);
		/* check that crop_yuv is set */
		ret = msnr_hw_g_crop_yuv(hw_ip->pmio, &ret_crop);
		KUNIT_EXPECT_EQ(test, ret, 1);
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_EQ(test, ret_crop.w, param_region->msnr.cout_msnr_yuv.width);
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_EQ(test, ret_crop.h, param_region->msnr.cout_msnr_yuv.height);
		UTC_UPDATE_FLAG(utc_flag, test);
	}

	__deinit_close(hw_ip, instance, test);

	set_utc_result(KUTC_MSNR_PER_FRM_CTRL, UTC_ID_MSNR_PER_FRM_CTRL, utc_flag);
	set_utc_result(KUTC_MSNR_META_INF, UTC_ID_MSNR_META_INF, utc_flag);
}

static void pablo_hw_msnr_enable_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	ulong hw_map = 0;
	bool utc_flag = true;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_msnr_ictrl_init(test);

	ret = CALL_HWIP_OPS(hw_ip, init, instance, false, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(hw_ip->id, &hw_map);

	ret = CALL_HWIP_OPS(hw_ip, enable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, deinit, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_msnr_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_utc_result(KUTC_MSNR_EN_DIS, UTC_ID_MSNR_EN_DIS, utc_flag);
}

static void pablo_hw_msnr_itf_yuv_input_kunit_test(struct kunit *test)
{
	int ret, cmp;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_hw_msnr *hw_msnr;
	struct param_otf_input *set_param0;
	struct param_otf_input *set_param1;
	struct param_otf_input *set_param2;
	struct param_otf_input *set_param3;
	struct param_otf_input *set_param4;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, instance, test);

	__set_param_4_shot(param_region);

	hw_msnr = (struct is_hw_msnr *)hw_ip->priv_info;
	set_param0 = &hw_msnr->param_set[0].cin_msnr_l0;
	set_param1 = &hw_msnr->param_set[0].cin_msnr_l1;
	set_param2 = &hw_msnr->param_set[0].cin_msnr_l2;
	set_param3 = &hw_msnr->param_set[0].cin_msnr_l3;
	set_param4 = &hw_msnr->param_set[0].cin_msnr_l4;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	cmp = memcmp(&param_region->msnr.cin_msnr_l0, set_param0, sizeof(struct param_otf_input));
	KUNIT_EXPECT_EQ(test, cmp, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	cmp = memcmp(&param_region->msnr.cin_msnr_l1, set_param1, sizeof(struct param_otf_input));
	KUNIT_EXPECT_EQ(test, cmp, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	cmp = memcmp(&param_region->msnr.cin_msnr_l2, set_param2, sizeof(struct param_otf_input));
	KUNIT_EXPECT_EQ(test, cmp, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	cmp = memcmp(&param_region->msnr.cin_msnr_l3, set_param3, sizeof(struct param_otf_input));
	KUNIT_EXPECT_EQ(test, cmp, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	cmp = memcmp(&param_region->msnr.cin_msnr_l4, set_param4, sizeof(struct param_otf_input));
	KUNIT_EXPECT_EQ(test, cmp, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	__deinit_close(hw_ip, instance, test);

	set_utc_result(KUTC_MSNR_SET_YUVIN, UTC_ID_MSNR_SET_YUVIN, utc_flag);
}

static void pablo_hw_msnr_itf_yuv_output_kunit_test(struct kunit *test)
{
	int ret, cmp;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_hw_msnr *hw_msnr;
	struct param_otf_output *set_param;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, instance, test);

	__set_param_4_shot(param_region);

	hw_msnr = (struct is_hw_msnr *)hw_ip->priv_info;
	set_param = &hw_msnr->param_set[0].cout_msnr_yuv;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	cmp = memcmp(&param_region->msnr.cout_msnr_yuv, set_param, sizeof(struct param_otf_output));
	KUNIT_EXPECT_EQ(test, cmp, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	__deinit_close(hw_ip, instance, test);

	set_utc_result(KUTC_MSNR_SET_YUVOUT, UTC_ID_MSNR_SET_YUVOUT, utc_flag);
}

static void pablo_hw_msnr_itf_lme_dma_output_kunit_test(struct kunit *test)
{
	int ret, cmp;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_hw_msnr *hw_msnr;
	struct param_dma_output *set_param;
	struct is_frame *frame = &test_ctx.frame;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	hw_msnr = (struct is_hw_msnr *)hw_ip->priv_info;

	test_ctx.hardware_ops.dma_cfg = is_hardware_dma_cfg;
	hw_ip->hw_ops = &test_ctx.hardware_ops;

	frame->num_buffers = 1;
	frame->dva_msnr_cap_lme[0] = (dma_addr_t)test_ctx.test_addr;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	set_param = &hw_msnr->param_set[0].wdma_lme;
	cmp = memcmp(&param_region->msnr.wdma_lme, set_param, sizeof(struct param_dma_output));
	KUNIT_EXPECT_EQ(test, cmp, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, set_param->cmd, param_region->msnr.wdma_lme.cmd);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, set_param->format, param_region->msnr.wdma_lme.format);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, set_param->width, param_region->msnr.wdma_lme.width);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, set_param->height, param_region->msnr.wdma_lme.height);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, set_param->bitwidth, param_region->msnr.wdma_lme.bitwidth);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, set_param->msb, param_region->msnr.wdma_lme.msb);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, set_param->plane, param_region->msnr.wdma_lme.plane);
	UTC_UPDATE_FLAG(utc_flag, test);

	__deinit_close(hw_ip, 0, test);

	set_utc_result(KUTC_MSNR_LME_WDMA, UTC_ID_MSNR_LME_WDMA, utc_flag);
}

static void pablo_hw_msnr_handle_interrupt_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	struct is_interface_ischain *itfc = &test_ctx.itfc;
	int hw_slot = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_slot_id, hw_ip->id);
	bool utc_flag = true;

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler);

	/* not opened */
	ret = itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_msnr_ictrl_init(test);

	/* overflow recorvery */
	set_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);
	ret = itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);
	clear_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* not run */
	ret = itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_bit(HW_RUN, &hw_ip->state);
	*(u32 *)(test_ctx.test_addr + 0x0800) = 0xFFFFFFFF;
	*(u32 *)(test_ctx.test_addr + 0x0804) = 0xFFFFFFFF;
	ret = itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	__hw_msnr_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_utc_result(KUTC_MSNR_CHK_ERR_BIT, UTC_ID_MSNR_CHK_ERR_BIT, utc_flag);
}

static void pablo_hw_msnr_reset_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	struct is_hw_msnr *hw;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_msnr_ictrl_init(test);

	hw = (struct is_hw_msnr *)hw_ip->priv_info;
	hw->pcc->ops = NULL;
	hw_ip->ops = test_ctx.org_hw_ops;
	ret = CALL_HWIP_OPS(hw_ip, reset, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_msnr_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_msnr_set_param_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	ulong hw_map = 0;
	IS_DECLARE_PMAP(pmap);

	set_bit(hw_ip->id, &hw_map);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, init, instance, false, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, set_param, &test_ctx.region, pmap, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, deinit, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_msnr_set_config_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 chain_id = 0;
	u32 instance = 0;
	u32 fcount = 0;
	struct is_msnr_config conf;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, set_config, chain_id, instance, fcount, &conf);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_msnr_dump_regs_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	u32 fcount = 0;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, dump_regs, instance, fcount, NULL, 0, IS_REG_DUMP_CR);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, dump_regs, instance, fcount, NULL, 0, IS_REG_DUMP_DMA);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_msnr_notify_timeout_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;

	ret = CALL_HWIP_OPS(hw_ip, notify_timeout, instance);
	KUNIT_EXPECT_EQ(test, ret, -ENODEV);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_msnr_ictrl_init(test);

	ret = CALL_HWIP_OPS(hw_ip, notify_timeout, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_msnr_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_msnr_restore_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_msnr_ictrl_init(test);

	ret = CALL_HWIP_OPS(hw_ip, restore, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_msnr_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_msnr_frame_ndone_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	enum ShotErrorType type = IS_SHOT_UNKNOWN;

	ret = CALL_HWIP_OPS(hw_ip, frame_ndone, &test_ctx.frame, type);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_msnr_err_hdl_lme_dma_output_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_hw_msnr *hw_msnr;
	struct param_dma_output *set_param;
	struct is_frame *frame = &test_ctx.frame;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	hw_msnr = (struct is_hw_msnr *)hw_ip->priv_info;

	test_ctx.hardware_ops.dma_cfg = is_hardware_dma_cfg;
	hw_ip->hw_ops = &test_ctx.hardware_ops;

	frame->num_buffers = 1;

	/* TC0 : lme dma is enabled when dma is set */
	frame->dva_msnr_cap_lme[0] = (dma_addr_t)test_ctx.test_addr;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	set_param = &hw_msnr->param_set[0].wdma_lme;
	KUNIT_EXPECT_EQ(test, set_param->cmd, DMA_OUTPUT_COMMAND_ENABLE);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC1 : lme dma is disabled when dma address is 0 */
	frame->dva_msnr_cap_lme[0] = 0;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	set_param = &hw_msnr->param_set[0].wdma_lme;
	KUNIT_EXPECT_EQ(test, set_param->cmd, DMA_OUTPUT_COMMAND_DISABLE);
	UTC_UPDATE_FLAG(utc_flag, test);

	__deinit_close(hw_ip, 0, test);

	set_utc_result(KUTC_MSNR_DIS_DMA, UTC_ID_MSNR_DIS_DMA, utc_flag);
}

static void pablo_hw_msnr_set_regs_kunit_test(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;

	KUNIT_EXPECT_EQ(test, CALL_HWIP_OPS(hw_ip, set_regs, 0, 0, 0, NULL, 0), 0);
}

static void pablo_hw_msnr_setfile_kunit_test(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;

	KUNIT_EXPECT_EQ(test, CALL_HWIP_OPS(hw_ip, load_setfile, 0, 0), 0);

	KUNIT_EXPECT_EQ(test, CALL_HWIP_OPS(hw_ip, apply_setfile, 0, 0, 0), 0);

	KUNIT_EXPECT_EQ(test, CALL_HWIP_OPS(hw_ip, delete_setfile, 0, 0), 0);
}

static void pablo_hw_msnr_get_meta_kunit_test(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;

	KUNIT_EXPECT_EQ(test, CALL_HWIP_OPS(hw_ip, get_meta, &test_ctx.frame, 0), 0);
}

static void pablo_hw_msnr_get_cap_meta_kunit_test(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;

	KUNIT_EXPECT_EQ(test, CALL_HWIP_OPS(hw_ip, get_cap_meta, 0, 0, 0, 0, 0), 0);
}

static void pablo_hw_msnr_s_bypass_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_hw_msnr *hw_msnr;
	struct is_msnr_config ret_cfg = {
		0,
	};
	struct is_crop ret_crop = {
		0,
	};
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, instance, test);
	__set_param_4_shot(param_region);

	hw_msnr = (struct is_hw_msnr *)hw_ip->priv_info;

	/* internal block is bypassed */
	hw_msnr->config[0].lmeds_w = 320;
	hw_msnr->config[0].lmeds_h = 240;
	hw_msnr->config[0].lmeds_bypass = 1;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC0 : check that lmeds is bypassed */
	ret = msnr_hw_g_dslme_config(hw_ip->pmio, &ret_cfg);
	KUNIT_EXPECT_EQ(test, ret, 1);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, ret_cfg.lmeds_w, hw_msnr->config[0].lmeds_w);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, ret_cfg.lmeds_h, hw_msnr->config[0].lmeds_h);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC1 : check that crop_hf is bypassed */
	ret = msnr_hw_g_crop_hf(hw_ip->pmio, &ret_crop);
	KUNIT_EXPECT_EQ(test, ret, 1);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, ret_crop.w, param_region->msnr.cin_msnr_l0.width);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, ret_crop.h, param_region->msnr.cin_msnr_l0.height);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MSNR_BYPASS_BLK, UTC_ID_MSNR_BYPASS_BLK, utc_flag);

	__deinit_close(hw_ip, instance, test);
}

static struct kunit_case pablo_hw_msnr_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_msnr_open_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_shot_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_check_perframe_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_enable_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_itf_yuv_input_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_itf_yuv_output_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_itf_lme_dma_output_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_handle_interrupt_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_reset_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_set_param_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_set_config_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_dump_regs_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_notify_timeout_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_restore_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_frame_ndone_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_err_hdl_lme_dma_output_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_set_regs_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_setfile_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_get_meta_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_get_cap_meta_kunit_test),
	KUNIT_CASE(pablo_hw_msnr_s_bypass_kunit_test),
	{},
};

static void __setup_hw_ip(struct kunit *test)
{
	int ret;
	enum is_hardware_id hw_id = DEV_HW_MSNR;
	struct is_interface *itf = NULL;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_hw_ip *org_hw_ip;
	struct is_interface_ischain *itfc = &test_ctx.itfc;

	hw_ip->hardware = &test_ctx.hardware;

	org_hw_ip = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_ip, hw_id);
	KUNIT_ASSERT_NOT_NULL(test, org_hw_ip);

	hw_ip->regs_start[REG_SETA] = org_hw_ip->regs_start[REG_SETA];

	ret = pablo_hw_msnr_probe(hw_ip, itf, itfc, hw_id, "MSNR");
	KUNIT_ASSERT_EQ(test, ret, 0);

	hw_ip->id = hw_id;
	snprintf(hw_ip->name, sizeof(hw_ip->name), "MSNR");
	hw_ip->itf = itf;
	hw_ip->itfc = itfc;
	atomic_set(&hw_ip->fcount, 0);
	atomic_set(&hw_ip->status.Vvalid, V_BLANK);
	atomic_set(&hw_ip->rsccount, 0);
	init_waitqueue_head(&hw_ip->status.wait_queue);
	hw_ip->state = 0;

	hw_ip->framemgr = &test_ctx.framemgr;

	test_ctx.org_hw_ops = (struct is_hw_ip_ops *)hw_ip->ops;
	test_ctx.hw_ops = *(hw_ip->ops);
	test_ctx.hw_ops.reset = __reset_stub;
	hw_ip->ops = &test_ctx.hw_ops;

	test_ctx.hw_slot = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_slot_id, hw_id);
}

static int pablo_hw_msnr_kunit_test_init(struct kunit *test)
{
	int ret;

	test_ctx.hardware = is_get_is_core()->hardware;

	test_ctx.test_addr = kunit_kzalloc(test, 0x8000, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_ctx.test_addr);

	test_ctx.hw_ip.regs[REG_SETA] = test_ctx.test_addr;

	ret = is_mem_init(&test_ctx.mem, is_get_is_core()->pdev);
	KUNIT_ASSERT_EQ(test, ret, 0);

	__setup_hw_ip(test);

	return 0;
}

static void pablo_hw_msnr_kunit_test_exit(struct kunit *test)
{
	kunit_kfree(test, test_ctx.test_addr);
	memset(&test_ctx, 0, sizeof(test_ctx));
}

struct kunit_suite pablo_hw_msnr_kunit_test_suite = {
	.name = "pablo-hw-msnr-kunit-test",
	.init = pablo_hw_msnr_kunit_test_init,
	.exit = pablo_hw_msnr_kunit_test_exit,
	.test_cases = pablo_hw_msnr_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_msnr_kunit_test_suite);

MODULE_LICENSE("GPL");

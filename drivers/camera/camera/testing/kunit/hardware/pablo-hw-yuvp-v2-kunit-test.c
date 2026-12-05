// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2022 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-kunit-test.h"
#include "is-hw-ip.h"
#include "is-hw-yuvp-v2.h"
#include "is-hw-api-yuvp-v2_0.h"
static struct pablo_hw_yuvp_kunit_test_ctx {
	struct is_hw_ip		hw_ip;
	struct is_hardware	hardware;
	struct is_interface_ischain	itfc;
	struct is_framemgr	framemgr;
	struct is_frame		frame;
	struct camera2_shot_ext	shot_ext;
	struct camera2_shot	shot;
	struct is_param_region	parameter;
	struct is_mem		mem;
	struct is_mem_ops	memops;
	struct yuvp_param	yuvp_param;
	struct is_region	region;
	void			*test_addr;
	struct is_hw_ip_ops	hw_ops;
	struct is_hw_ip_ops     *org_hw_ops;
	struct is_hardware_ops hardware_ops;
} test_ctx;

/* Define the test cases. */

static void pablo_hw_yuvp_open_kunit_test(struct kunit *test)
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

static void pablo_hw_yuvp_handle_interrupt0_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	struct is_interface_ischain *itfc = &test_ctx.itfc;
	u32 int_req_int0 = 0x0800;
	u32 int_req_int_en = 0x0804;

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, itfc->itf_ip[9].handler[INTR_HWIP1].handler);

	/* not opened */
	ret = itfc->itf_ip[9].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* overflow recorvery */
	set_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);
	ret = itfc->itf_ip[9].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);
	clear_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);

	/* not run */
	ret = itfc->itf_ip[9].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(HW_RUN, &hw_ip->state);
	*(u32 *)(test_ctx.test_addr + int_req_int0) = 0xFFFFFFFF;
	*(u32 *)(test_ctx.test_addr + int_req_int_en) = 0xFFFFFFFF;
	ret = itfc->itf_ip[9].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_yuvp_handle_interrupt1_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	struct is_interface_ischain *itfc = &test_ctx.itfc;

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, itfc->itf_ip[9].handler[INTR_HWIP2].handler);

	/* not opened */
	ret = itfc->itf_ip[9].handler[INTR_HWIP2].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* overflow recorvery */
	set_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);
	ret = itfc->itf_ip[9].handler[INTR_HWIP2].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);
	clear_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);

	/* not run */
	ret = itfc->itf_ip[9].handler[INTR_HWIP2].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(HW_RUN, &hw_ip->state);
	*(u32 *)(test_ctx.test_addr + 0x0800) = 0xFFFFFFFF;
	*(u32 *)(test_ctx.test_addr + 0x0804) = 0xFFFFFFFF;
	ret = itfc->itf_ip[9].handler[INTR_HWIP2].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static bool __set_rta_regs_false(struct is_hw_ip *hw_ip, u32 instance, u32 set_id, bool skip,
		struct is_frame *frame, void *buf)
{
	return false;
}

static bool __set_rta_regs_true(struct is_hw_ip *hw_ip, u32 instance, u32 set_id, bool skip,
		struct is_frame *frame, void *buf)
{
	return true;
}

static int __reset_stub(struct is_hw_ip *hw_ip, u32 instance)
{
	return 0;
}

static void __open_init_setparam(struct is_hw_ip *hw_ip, u32 instance, struct kunit *test)
{
	int ret;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, init, instance, false, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	test_ctx.frame.shot = &test_ctx.shot;
	test_ctx.frame.shot_ext = &test_ctx.shot_ext;
	test_ctx.frame.node_group = &test_ctx.shot_ext.node_group;
	test_ctx.frame.parameter = &test_ctx.parameter;
	hw_ip->region[instance] = &test_ctx.region;
}

static void __set_param_4_shot(struct is_param_region *param_region)
{
	set_bit(PARAM_YUVP_OTF_INPUT, test_ctx.frame.pmap);
	set_bit(PARAM_YUVP_OTF_OUTPUT, test_ctx.frame.pmap);
	set_bit(PARAM_YUVP_DMA_INPUT, test_ctx.frame.pmap);
	set_bit(PARAM_YUVP_CLAHE, test_ctx.frame.pmap);
	set_bit(PARAM_YUVP_SVHIST, test_ctx.frame.pmap);
	set_bit(PARAM_YUVP_DRC, test_ctx.frame.pmap);
	set_bit(PARAM_YUVP_SEG, test_ctx.frame.pmap);
	set_bit(PARAM_YUVP_YUV, test_ctx.frame.pmap);
	set_bit(PARAM_YUVP_STRIPE_INPUT, test_ctx.frame.pmap);

	param_region->yuvp.otf_input.format = OTF_INPUT_FORMAT_YUV422;
	param_region->yuvp.otf_input.width = 1920;
	param_region->yuvp.otf_input.height = 1440;
	param_region->yuvp.otf_input.bayer_crop_width = 1920;
	param_region->yuvp.otf_input.bayer_crop_height = 1440;
	param_region->yuvp.otf_input.physical_width = 1920;
	param_region->yuvp.otf_input.physical_height = 1440;

	param_region->yuvp.otf_output.format = OTF_INPUT_FORMAT_BAYER;
	param_region->yuvp.otf_output.width = 1920;
	param_region->yuvp.otf_output.height = 1440;

	param_region->yuvp.dma_input.format = DMA_INOUT_FORMAT_YUV422;
	param_region->yuvp.dma_input.bitwidth = DMA_INOUT_BIT_WIDTH_10BIT;
	param_region->yuvp.dma_input.plane = DMA_INOUT_PLANE_2;
	param_region->yuvp.dma_input.width = 1920;
	param_region->yuvp.otf_output.height = 1440;
	param_region->yuvp.dma_input.dma_crop_width = 1920;
	param_region->yuvp.dma_input.dma_crop_height = 1440;
	param_region->yuvp.dma_input.bayer_crop_width = 1920;
	param_region->yuvp.dma_input.bayer_crop_height = 1440;
	param_region->yuvp.dma_input.msb = DMA_INOUT_BIT_WIDTH_10BIT - 1;
	param_region->yuvp.dma_input.stride_plane0 = 1920;
	param_region->yuvp.dma_input.stride_plane1 = 1920;
	param_region->yuvp.dma_input.stride_plane2 = 1920;

	param_region->yuvp.clahe.cmd = 1;
	param_region->yuvp.clahe.bitwidth = 16;
	param_region->yuvp.clahe.msb = 7;

	param_region->yuvp.svhist.cmd = 1;
	param_region->yuvp.svhist.bitwidth = 16;
	param_region->yuvp.svhist.msb = 7;

	param_region->yuvp.drc.cmd = 1;
	param_region->yuvp.drc.bitwidth = 16;
	param_region->yuvp.drc.msb = 7;

	param_region->yuvp.seg.cmd = 1;
	param_region->yuvp.seg.bitwidth = 16;
	param_region->yuvp.seg.msb = 7;

	param_region->yuvp.stripe_input.total_count = 0;
}

static void __deinit_close(struct is_hw_ip *hw_ip, u32 instance, struct kunit *test)
{
	int ret;

	ret = CALL_HWIP_OPS(hw_ip, deinit, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_yuvp_shot_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_param_region *param_region;
	struct is_hw_yuvp *hw_yuvp;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs_false;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, instance, test);

	param_region = &test_ctx.parameter;
	__set_param_4_shot(param_region);
	param_region->yuvp.otf_input.cmd = OTF_INPUT_COMMAND_ENABLE;

	hw_yuvp = (struct is_hw_yuvp *)hw_ip->priv_info;
	hw_yuvp->config.yuvnr_contents_aware_isp_en = 1;
	hw_yuvp->config.ccm_contents_aware_isp_en = 1;
	hw_yuvp->config.sharpen_contents_aware_isp_en = 1;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ops.set_rta_regs = __set_rta_regs_true;
	hw_yuvp->config.yuvnr_contents_aware_isp_en = 0;
	hw_yuvp->config.ccm_contents_aware_isp_en = 0;
	hw_yuvp->config.sharpen_contents_aware_isp_en = 0;
	param_region->yuvp.stripe_input.total_count = 2;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__deinit_close(hw_ip, instance, test);
}

static void pablo_hw_yuvp_enable_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	ulong hw_map = 0;
	bool utc_flag = true;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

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

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_utc_result(KUTC_YUVP_EN_DIS, UTC_ID_YUVP_EN_DIS, utc_flag);
}

static void pablo_hw_yuvp_set_config_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 chain_id = 0;
	u32 instance = 0;
	u32 fcount = 0;
	struct is_yuvp_config conf;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, set_config, chain_id, instance, fcount, &conf);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_yuvp_dump_regs_kunit_test(struct kunit *test)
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

static void pablo_hw_yuvp_set_regs_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 chain_id = 0;
	u32 instance = 0;
	u32 fcount = 0;

	ret = CALL_HWIP_OPS(hw_ip, set_regs, chain_id, instance, fcount, NULL, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_yuvp_notify_timeout_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;

	ret = CALL_HWIP_OPS(hw_ip, notify_timeout, instance);
	KUNIT_EXPECT_EQ(test, ret, -ENODEV);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, notify_timeout, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_yuvp_restore_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, restore, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_yuvp_setfile_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 scenario = 0;
	u32 instance = 0;
	ulong hw_map = 0;

	ret = CALL_HWIP_OPS(hw_ip, load_setfile, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, apply_setfile, scenario, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, delete_setfile, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_yuvp_get_meta_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	ulong hw_map = 0;

	ret = CALL_HWIP_OPS(hw_ip, get_meta, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_yuvp_set_param_kunit_test(struct kunit *test)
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

static void pablo_hw_yuvp_frame_ndone_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	enum ShotErrorType type = IS_SHOT_UNKNOWN;

	ret = CALL_HWIP_OPS(hw_ip, frame_ndone, &test_ctx.frame, type);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_yuvp_reset_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;

	hw_ip->ops = test_ctx.org_hw_ops;

	ret = CALL_HWIP_OPS(hw_ip, reset, instance);
	KUNIT_EXPECT_EQ(test, ret, -ENODEV);
}

static void pablo_hw_yuvp_err_hdl_dma_output_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_hw_yuvp *hw_yuvp;
	struct param_dma_input *set_param;
	struct is_frame *frame = &test_ctx.frame;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);
	param_region->yuvp.dma_input.cmd = DMA_OUTPUT_COMMAND_ENABLE;

	hw_yuvp = (struct is_hw_yuvp *)hw_ip->priv_info;

	test_ctx.hardware_ops.dma_cfg = is_hardware_dma_cfg;
	hw_ip->hw_ops = &test_ctx.hardware_ops;

	frame->num_buffers = 1;
	hw_yuvp->config.drc_bypass = 1;

	/* TC0 : check when dma address is set */
	frame->dvaddr_buffer[0] = (dma_addr_t)test_ctx.test_addr;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	set_param = &hw_yuvp->param_set[0].dma_input;
	KUNIT_EXPECT_EQ(test, set_param->cmd, DMA_OUTPUT_COMMAND_ENABLE);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC1 : check when dma address is zero */
	frame->dvaddr_buffer[0] = 0;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	set_param = &hw_yuvp->param_set[0].dma_input;
	KUNIT_EXPECT_EQ(test, set_param->cmd, DMA_OUTPUT_COMMAND_DISABLE);
	UTC_UPDATE_FLAG(utc_flag, test);

	__deinit_close(hw_ip, 0, test);

	set_utc_result(KUTC_YUVP_DIS_DMA, UTC_ID_YUVP_DIS_DMA, utc_flag);
}

static void pablo_hw_yuvp_check_perframe_kunit_test(struct kunit *test)
{
	int ret, i;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_hw_yuvp *hw_yuvp;
	u32 resolution[][2] = {
		{ 1920, 1440 },
		{ 1000, 750 },
		{ 500, 375 },
	};
	u32 width, height;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs_false;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, instance, test);

	param_region = &test_ctx.parameter;
	__set_param_4_shot(param_region);
	param_region->yuvp.otf_input.cmd = OTF_INPUT_COMMAND_ENABLE;

	hw_yuvp = (struct is_hw_yuvp *)hw_ip->priv_info;
	ops.set_rta_regs = __set_rta_regs_true;

	for (i = 0; i < ARRAY_SIZE(resolution); i++) {
		param_region->yuvp.otf_input.width = resolution[i][0];
		param_region->yuvp.otf_input.height = resolution[i][1];
		ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
		KUNIT_EXPECT_EQ(test, ret, 0);
		UTC_UPDATE_FLAG(utc_flag, test);
		yuvp_hw_g_size(hw_ip->pmio, COREX_DIRECT, &width, &height);
		KUNIT_EXPECT_EQ(test, width, resolution[i][0]);
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_EQ(test, height, resolution[i][1]);
		UTC_UPDATE_FLAG(utc_flag, test);
	}

	__deinit_close(hw_ip, instance, test);

	set_utc_result(KUTC_YUVP_PER_FRM_CTRL, UTC_ID_YUVP_PER_FRM_CTRL, utc_flag);
	set_utc_result(KUTC_YUVP_META_INF, UTC_ID_YUVP_META_INF, utc_flag);
}

static void pablo_hw_yuvp_itf_yuv_otf_input_kunit_test(struct kunit *test)
{
	int ret, cmp;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_hw_yuvp *hw_yuvp;
	struct param_otf_input *set_param;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs_false;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, instance, test);

	param_region = &test_ctx.parameter;
	__set_param_4_shot(param_region);
	param_region->yuvp.otf_input.cmd = OTF_INPUT_COMMAND_ENABLE;

	hw_yuvp = (struct is_hw_yuvp *)hw_ip->priv_info;
	set_param = &hw_yuvp->param_set[0].otf_input;
	ops.set_rta_regs = __set_rta_regs_true;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	cmp = memcmp(&param_region->yuvp.otf_input, set_param, sizeof(struct param_otf_input));
	KUNIT_EXPECT_EQ(test, cmp, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	__deinit_close(hw_ip, instance, test);

	set_utc_result(KUTC_YUVP_SET_YUVIN, UTC_ID_YUVP_SET_YUVIN, utc_flag);
	set_utc_result(KUTC_YUVP_PATH_CONF, UTC_ID_YUVP_PATH_CONF, utc_flag);
}

static void pablo_hw_yuvp_itf_yuv_m2m_input_kunit_test(struct kunit *test)
{
	int ret, cmp;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_hw_yuvp *hw_yuvp;
	struct param_dma_input *set_param;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs_false;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, instance, test);

	param_region = &test_ctx.parameter;
	__set_param_4_shot(param_region);
	param_region->yuvp.dma_input.cmd = DMA_INPUT_COMMAND_ENABLE;

	hw_yuvp = (struct is_hw_yuvp *)hw_ip->priv_info;
	set_param = &hw_yuvp->param_set[0].dma_input;
	ops.set_rta_regs = __set_rta_regs_true;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	cmp = memcmp(&param_region->yuvp.dma_input, set_param, sizeof(struct param_dma_input));
	KUNIT_EXPECT_EQ(test, cmp, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	__deinit_close(hw_ip, instance, test);

	set_utc_result(KUTC_YUVP_SET_YUVIN, UTC_ID_YUVP_SET_YUVIN, utc_flag);
	set_utc_result(KUTC_YUVP_PATH_CONF, UTC_ID_YUVP_PATH_CONF, utc_flag);
}

static struct kunit_case pablo_hw_yuvp_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_yuvp_open_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_handle_interrupt0_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_handle_interrupt1_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_shot_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_enable_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_set_config_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_dump_regs_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_set_regs_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_notify_timeout_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_restore_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_setfile_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_get_meta_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_set_param_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_frame_ndone_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_reset_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_err_hdl_dma_output_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_check_perframe_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_itf_yuv_otf_input_kunit_test),
	KUNIT_CASE(pablo_hw_yuvp_itf_yuv_m2m_input_kunit_test),
	{},
};

static void __setup_hw_ip(struct kunit *test)
{
	int ret;
	enum is_hardware_id hw_id = DEV_HW_YPP;
	struct is_interface *itf = NULL;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_interface_ischain *itfc = &test_ctx.itfc;

	hw_ip->hardware = &test_ctx.hardware;

	ret = is_hw_yuvp_probe(hw_ip, itf, itfc, hw_id, "YUVP");
	KUNIT_ASSERT_EQ(test, ret, 0);

	hw_ip->id = hw_id;
	snprintf(hw_ip->name, sizeof(hw_ip->name), "YUVP");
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
}

static int pablo_hw_yuvp_kunit_test_init(struct kunit *test)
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

static void pablo_hw_yuvp_kunit_test_exit(struct kunit *test)
{
	kunit_kfree(test, test_ctx.test_addr);
	memset(&test_ctx, 0, sizeof(test_ctx));
}

struct kunit_suite pablo_hw_yuvp_kunit_test_suite = {
	.name = "pablo-hw-yuvp-v2-kunit-test",
	.init = pablo_hw_yuvp_kunit_test_init,
	.exit = pablo_hw_yuvp_kunit_test_exit,
	.test_cases = pablo_hw_yuvp_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_yuvp_kunit_test_suite);

MODULE_LICENSE("GPL");

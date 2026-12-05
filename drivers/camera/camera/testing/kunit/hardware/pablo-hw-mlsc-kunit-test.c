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
#include "pablo-hw-mlsc.h"

#define STREAM_ID(id) (id % IS_STREAM_COUNT)

static struct pablo_hw_mlsc_kunit_test_ctx {
	struct is_hw_ip hw_ip;
	struct is_interface_ischain itfc;
	struct is_frame frame;
	struct is_framemgr framemgr;
	struct is_hardware hardware;
	struct pablo_rta_frame_info prfi;
	void *base;
	struct is_mem mem;
	struct is_param_region p_region;
	struct camera2_shot shot;
	struct camera2_shot_ext shot_ext;
	struct is_region region;
	struct is_group group;
	struct is_hardware_ops hardware_ops;
} test_ctx;

static int hw_frame_done(struct is_hw_ip *hw_ip, struct is_frame *frame, int wq_id, u32 output_id,
	enum ShotErrorType done_type, bool get_meta)
{
	/* This is dummy function */
	return (int)done_type;
}

static const struct is_hardware_ops hw_ops = {
	.frame_done = hw_frame_done,
};

/* Define testcases */
static void pablo_hw_mlsc_open_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_mlsc *hw;
	u32 instance = STREAM_ID(__LINE__);
	u32 pcc_mode = test_bit(HW_OTF, &hw_ip->state) ? PCC_OTF : PCC_M2M;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_OPEN, &hw_ip->state));

	KUNIT_ASSERT_PTR_NE(test, hw_ip->priv_info, NULL);

	hw = (struct pablo_hw_mlsc *)hw_ip->priv_info;
	KUNIT_EXPECT_EQ(test, hw->subdev_cloader.instance, instance);
	KUNIT_EXPECT_EQ(test, hw->subdev_cloader.num_buffers, 2);
	KUNIT_EXPECT_NE(test, hw->subdev_cloader.size[0], 0);
	KUNIT_EXPECT_STREQ(test, hw->pcc->name, hw_ip->name);
	KUNIT_EXPECT_EQ(test, hw->pcc->mode, pcc_mode);
	KUNIT_EXPECT_PTR_NE(test, hw->pcc->ops, NULL);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, init, instance, false, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_INIT, &hw_ip->state));

	ret = CALL_HWIP_OPS(hw_ip, close, 0);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);
	KUNIT_EXPECT_PTR_EQ(test, hw_ip->priv_info, NULL);
	KUNIT_EXPECT_FALSE(test, test_bit(HW_OPEN, &hw_ip->state));
}

static void pablo_hw_mlsc_handle_interrupt_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	struct is_interface_ischain *itfc = &test_ctx.itfc;

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, itfc->itf_ip[17].handler[INTR_HWIP1].handler);

	/* not opened */
	ret = itfc->itf_ip[17].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* overflow recorvery */
	set_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);
	ret = itfc->itf_ip[17].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);
	clear_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);

	/* not run */
	ret = itfc->itf_ip[17].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(HW_RUN, &hw_ip->state);
	*(u32 *)(test_ctx.base + 0x0800) = 0xFFFFFFFF;
	*(u32 *)(test_ctx.base + 0x0804) = 0xFFFFFFFF;
	ret = itfc->itf_ip[17].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);
}

static void pablo_hw_mlsc_enable_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = STREAM_ID(__LINE__);
	ulong hw_map = 0L;
	bool utc_flag = true;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_ASSERT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, enable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_FALSE(test, test_bit(HW_RUN, &hw_ip->state));

	set_bit(hw_ip->id, &hw_map);
	set_bit(HW_INIT, &hw_ip->state);
	ret = CALL_HWIP_OPS(hw_ip, enable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);

	set_utc_result(KUTC_MLSC_EN_DIS, UTC_ID_MLSC_EN_DIS, utc_flag);
}

static void pablo_hw_mlsc_disable_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = STREAM_ID(__LINE__);
	ulong hw_map = 0UL;
	bool utc_flag = true;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_ASSERT_EQ(test, ret, 0);

	set_bit(HW_RUN, &hw_ip->state);
	set_bit(HW_CONFIG, &hw_ip->state);

	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_RUN, &hw_ip->state));
	KUNIT_EXPECT_TRUE(test, test_bit(HW_CONFIG, &hw_ip->state));

	set_bit(hw_ip->id, &hw_map);
	set_bit(HW_INIT, &hw_ip->state);
	set_bit(instance, &hw_ip->run_rsc_state);
	atomic_set(&hw_ip->instance, instance);

	atomic_set(&hw_ip->status.Vvalid, V_BLANK);
	set_bit(HW_CONFIG, &hw_ip->state);
	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_RUN, &hw_ip->state));
	KUNIT_EXPECT_FALSE(test, test_bit(HW_CONFIG, &hw_ip->state));

	hw_ip->run_rsc_state = 0UL;
	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_FALSE(test, test_bit(HW_RUN, &hw_ip->state));
	KUNIT_EXPECT_FALSE(test, test_bit(HW_CONFIG, &hw_ip->state));

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);

	set_utc_result(KUTC_MLSC_EN_DIS, UTC_ID_MLSC_EN_DIS, utc_flag);
}

static void __open_init_setparam(struct is_hw_ip *hw_ip, u32 instance, struct kunit *test)
{
	int ret;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_ASSERT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, init, instance, false, 0);
	KUNIT_ASSERT_EQ(test, ret, 0);

	test_ctx.frame.shot = &test_ctx.shot;
	test_ctx.frame.shot_ext = &test_ctx.shot_ext;
	test_ctx.frame.node_group = &test_ctx.shot_ext.node_group;
	test_ctx.frame.parameter = &test_ctx.p_region;
	test_ctx.frame.instance = instance;

	hw_ip->region[instance] = &test_ctx.region;
}

static void __set_param_4_shot(struct is_param_region *param_region)
{
	set_bit(PARAM_MLSC_OTF_INPUT, test_ctx.frame.pmap);
	set_bit(PARAM_MLSC_DMA_INPUT, test_ctx.frame.pmap);

	param_region->mlsc.otf_input.format = OTF_INPUT_FORMAT_YUV422;
	param_region->mlsc.otf_input.bitwidth = OTF_INPUT_BIT_WIDTH_12BIT;
	param_region->mlsc.otf_input.order = 0;
	param_region->mlsc.otf_input.width = 320;
	param_region->mlsc.otf_input.height = 240;

	param_region->mlsc.dma_input.format = DMA_INOUT_FORMAT_YUV422;
	param_region->mlsc.dma_input.bitwidth = DMA_INOUT_BIT_WIDTH_10BIT;
	param_region->mlsc.dma_input.order = 0;
	param_region->mlsc.dma_input.width = 320;
	param_region->mlsc.dma_input.height = 240;
	param_region->mlsc.dma_input.msb = DMA_INOUT_BIT_WIDTH_10BIT - 1;
	param_region->mlsc.dma_input.plane = DMA_INOUT_PLANE_2;

	param_region->mlsc.yuv.format = DMA_INOUT_FORMAT_YUV444;
	param_region->mlsc.yuv.bitwidth = DMA_INOUT_BIT_WIDTH_12BIT;
	param_region->mlsc.yuv.order = DMA_INOUT_ORDER_CrCb;
	param_region->mlsc.yuv.width = 320;
	param_region->mlsc.yuv.height = 240;
	param_region->mlsc.yuv.msb = DMA_INOUT_BIT_WIDTH_12BIT - 1;
	param_region->mlsc.yuv.plane = DMA_INOUT_PLANE_3;

	param_region->mlsc.cav.format = DMA_INOUT_FORMAT_YUV444;
	param_region->mlsc.cav.bitwidth = DMA_INOUT_BIT_WIDTH_8BIT;
	param_region->mlsc.cav.order = DMA_INOUT_ORDER_CbCr;
	param_region->mlsc.cav.width = 320;
	param_region->mlsc.cav.height = 240;
	param_region->mlsc.cav.dma_crop_width = 320;
	param_region->mlsc.cav.dma_crop_height = 240;
	param_region->mlsc.cav.msb = DMA_INOUT_BIT_WIDTH_8BIT - 1;
	param_region->mlsc.cav.plane = DMA_INOUT_PLANE_1;
}

static void __deinit_close(struct is_hw_ip *hw_ip, u32 instance, struct kunit *test)
{
	int ret;

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);
}

static void pablo_hw_mlsc_shot_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_frame *frame = &test_ctx.frame;
	struct is_param_region *p_region = &test_ctx.p_region;
	struct is_group *group = &test_ctx.group;
	u32 instance = STREAM_ID(__LINE__);
	ulong hw_map = 0;

	frame->shot = &test_ctx.shot;

	/* TC#1. There is no HW id in hw_map. */
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, instance, test);

	__set_param_4_shot(p_region);

	/* TC#2. Run mlsc by otf input. */
	frame->type = SHOT_TYPE_EXTERNAL;
	p_region->mlsc.otf_input.cmd = 1;
	clear_bit(IS_GROUP_RNR_2ND, &group->state);
	hw_ip->group[instance] = group;
	set_bit(PARAM_MLSC_OTF_INPUT, frame->pmap);
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__deinit_close(hw_ip, instance, test);
}

static void pablo_hw_mlsc_frame_ndone_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_frame *frame = &test_ctx.frame;
	enum ShotErrorType type = __LINE__ % SHOT_ERR_PERFRAME;

	ret = CALL_HWIP_OPS(hw_ip, frame_ndone, &test_ctx.frame, type);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(hw_ip->id, &frame->core_flag);
	ret = CALL_HWIP_OPS(hw_ip, frame_ndone, &test_ctx.frame, type);
	KUNIT_EXPECT_EQ(test, ret, type);
}

static void pablo_hw_mlsc_notify_timeout_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = STREAM_ID(__LINE__);
	bool utc_flag = true;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_ASSERT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, init, instance, false, 0);
	KUNIT_ASSERT_EQ(test, ret, 0);

	atomic_set(&hw_ip->status.Vvalid, V_VALID);
	ret = CALL_HWIP_OPS(hw_ip, notify_timeout, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	atomic_set(&hw_ip->status.Vvalid, V_BLANK);
	ret = CALL_HWIP_OPS(hw_ip, notify_timeout, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);

	set_utc_result(KUTC_MLSC_TIMEOUT, UTC_ID_MLSC_TIMEOUT, utc_flag);
}

static void pablo_hw_mlsc_reset_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = STREAM_ID(__LINE__);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_ASSERT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, reset, instance);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);
}

static void pablo_hw_mlsc_restore_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = STREAM_ID(__LINE__);

	ret = CALL_HWIP_OPS(hw_ip, restore, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_ASSERT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, restore, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);
}

static void pablo_hw_mlsc_set_regs_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 chain_id = 0;
	u32 instance = 0;
	u32 fcount = 0;
	struct cr_set cr;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, set_regs, chain_id, instance, fcount, &cr, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);
}

static void pablo_hw_mlsc_set_config_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 chain_id = 0;
	u32 instance = 0;
	u32 fcount = 0;
	struct is_mlsc_config conf;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, set_config, chain_id, instance, fcount, &conf);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);
}

static const int reg_dump_type_result[] = {
	[IS_REG_DUMP_CR] = 0,
	[IS_REG_DUMP_DMA] = 0,
};

static void pablo_hw_mlsc_dump_regs_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = STREAM_ID(__LINE__);
	u32 fcount = __LINE__;
	u32 dump_type;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, init, instance, false, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	for (dump_type = 0; dump_type < ARRAY_SIZE(reg_dump_type_result); dump_type++) {
		ret = CALL_HWIP_OPS(hw_ip, dump_regs, instance, fcount, NULL, 0, dump_type);
		KUNIT_EXPECT_EQ(test, ret, reg_dump_type_result[dump_type]);
	}

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);
}

static void pablo_hw_mlsc_query_kunit_test(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_rta_frame_info *prfi = &test_ctx.prfi;
	struct is_frame *frame = &test_ctx.frame;
	struct is_param_region *p_region = &test_ctx.p_region;
	u32 instance = STREAM_ID(__LINE__);
	u32 test_cmd = 1;

	frame->parameter = p_region;
	p_region->mlsc.svhist.cmd = test_cmd;
	p_region->mlsc.lme_ds.cmd = test_cmd;

	CALL_HWIP_OPS(hw_ip, query, instance, PABLO_QUERY_GET_PCFI, frame, prfi);
	KUNIT_EXPECT_EQ(test, prfi->mlsc_out_svhist_buffer, test_cmd);
	KUNIT_EXPECT_EQ(test, prfi->mlsc_out_meds_buffer, test_cmd);
}

static void pablo_hw_mlsc_cmp_fcount_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = STREAM_ID(__LINE__);
	u32 fcount = __LINE__;

	/* Run with hw null */
	ret = CALL_HWIP_OPS(hw_ip, cmp_fcount, fcount);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, cmp_fcount, fcount);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);
}

static void pablo_hw_mlsc_check_perframe_kunit_test(struct kunit *test)
{
	int ret, i;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_frame *frame = &test_ctx.frame;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.p_region;
	struct is_group *group = &test_ctx.group;
	struct pablo_hw_mlsc *hw_mlsc;
	u32 resolution[][2] = {
		{ 1920, 1440 },
		{ 960, 768 },
		{ 480, 384 },
	};
	long debug_val;
	bool pmio_flag;
	struct param_otf_input *set_param;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	hw_mlsc = (struct pablo_hw_mlsc *)hw_ip->priv_info;
	set_bit(PARAM_MLSC_OTF_INPUT, frame->pmap);

	param_region->mlsc.otf_input.cmd = OTF_INPUT_COMMAND_ENABLE;

	debug_val = is_get_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA);
	pmio_flag = pmio_cache_get_only(hw_ip->pmio);
	is_set_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA, 1);
	pmio_cache_set_only(hw_ip->pmio, false);

	clear_bit(IS_GROUP_RNR_2ND, &group->state);
	hw_ip->group[0] = group;

	for (i = 0; i < ARRAY_SIZE(resolution); i++) {
		param_region->mlsc.otf_input.width = resolution[i][0];
		param_region->mlsc.otf_input.height = resolution[i][1];
		ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
		KUNIT_EXPECT_EQ(test, ret, 0);
		set_param = &hw_mlsc->param_set[0].otf_input;
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_EQ(test, set_param->width, resolution[i][0]);
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_EQ(test, set_param->height, resolution[i][1]);
		UTC_UPDATE_FLAG(utc_flag, test);
	}

	set_utc_result(KUTC_MLSC_PER_FRM_CTRL, UTC_ID_MLSC_PER_FRM_CTRL, utc_flag);
	set_utc_result(KUTC_MLSC_META_INF, UTC_ID_MLSC_META_INF, utc_flag);

	is_set_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA, debug_val);
	pmio_cache_set_only(hw_ip->pmio, pmio_flag);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_mlsc_itf_yuv_input_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_frame *frame = &test_ctx.frame;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.p_region;
	struct is_group *group = &test_ctx.group;
	struct pablo_hw_mlsc *hw_mlsc;
	long debug_val;
	bool pmio_flag;
	struct param_otf_input *otf_param;
	struct param_dma_input *dma_param;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	hw_mlsc = (struct pablo_hw_mlsc *)hw_ip->priv_info;

	debug_val = is_get_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA);
	pmio_flag = pmio_cache_get_only(hw_ip->pmio);
	is_set_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA, 1);
	pmio_cache_set_only(hw_ip->pmio, false);

	clear_bit(IS_GROUP_RNR_2ND, &group->state);
	hw_ip->group[0] = group;

	/* TC0 : case otf_input */
	set_bit(PARAM_MLSC_OTF_INPUT, frame->pmap);
	param_region->mlsc.otf_input.cmd = OTF_INPUT_COMMAND_ENABLE;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	otf_param = &hw_mlsc->param_set[frame->instance].otf_input;
	KUNIT_EXPECT_EQ(test, otf_param->width, param_region->mlsc.otf_input.width);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, otf_param->height, param_region->mlsc.otf_input.height);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC1 : case dma_input */
	set_bit(PARAM_MLSC_DMA_INPUT, frame->pmap);
	param_region->mlsc.dma_input.cmd = DMA_INPUT_COMMAND_ENABLE;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	dma_param = &hw_mlsc->param_set[frame->instance].dma_input;
	KUNIT_EXPECT_EQ(test, dma_param->width, param_region->mlsc.dma_input.width);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, dma_param->height, param_region->mlsc.dma_input.height);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MLSC_ITF_YUV_IN, UTC_ID_MLSC_ITF_YUV_IN, utc_flag);

	is_set_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA, debug_val);
	pmio_cache_set_only(hw_ip->pmio, pmio_flag);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_mlsc_err_hdl_dma_output_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_frame *frame = &test_ctx.frame;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.p_region;
	struct is_group *group = &test_ctx.group;
	struct pablo_hw_mlsc *hw_mlsc;
	struct param_dma_output *set_param;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	hw_mlsc = (struct pablo_hw_mlsc *)hw_ip->priv_info;

	set_bit(PARAM_MLSC_OTF_INPUT, frame->pmap);
	param_region->mlsc.otf_input.cmd = OTF_INPUT_COMMAND_ENABLE;

	frame->type = SHOT_TYPE_EXTERNAL;
	clear_bit(IS_GROUP_RNR_2ND, &group->state);
	hw_ip->group[0] = group;

	test_ctx.hardware_ops.dma_cfg = is_hardware_dma_cfg;
	hw_ip->hw_ops = &test_ctx.hardware_ops;

	frame->num_buffers = 1;

	set_bit(PARAM_MLSC_YUV444, frame->pmap);
	param_region->mlsc.yuv.cmd = DMA_OUTPUT_COMMAND_ENABLE;

	/* TC0 : lme dma is enabled when dma is set */
	frame->dva_mlsc_yuv444[0] = (dma_addr_t)test_ctx.base;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	set_param = &hw_mlsc->param_set[0].dma_output_yuv;
	KUNIT_EXPECT_EQ(test, set_param->cmd, DMA_OUTPUT_COMMAND_ENABLE);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC1 : lme dma is disabled when dma address is 0 */
	frame->dva_mlsc_yuv444[0] = 0;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	set_param = &hw_mlsc->param_set[0].dma_output_yuv;
	KUNIT_EXPECT_EQ(test, set_param->cmd, DMA_OUTPUT_COMMAND_DISABLE);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MLSC_DIS_DMA, UTC_ID_MLSC_DIS_DMA, utc_flag);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_mlsc_err_handle_scale_down_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_frame *frame = &test_ctx.frame;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.p_region;
	struct is_group *group = &test_ctx.group;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	set_bit(PARAM_MLSC_OTF_INPUT, frame->pmap);
	param_region->mlsc.otf_input.cmd = OTF_INPUT_COMMAND_ENABLE;

	frame->type = SHOT_TYPE_EXTERNAL;
	clear_bit(IS_GROUP_RNR_2ND, &group->state);
	hw_ip->group[0] = group;

	test_ctx.hardware_ops.dma_cfg = is_hardware_dma_cfg;
	hw_ip->hw_ops = &test_ctx.hardware_ops;

	frame->num_buffers = 1;

	set_bit(PARAM_MLSC_CAV, frame->pmap);
	param_region->mlsc.cav.cmd = DMA_OUTPUT_COMMAND_ENABLE;

	frame->dva_mlsc_cav[0] = (dma_addr_t)test_ctx.base;

	/* TC : Abnormal case in which the crop width is set to be larger than dma out size */
	param_region->mlsc.cav.dma_crop_width = 640;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MLSC_ERR_HDR_SC_DN, UTC_ID_MLSC_ERR_HDR_SC_DN, utc_flag);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_mlsc_err_handle_dma_fmt_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_frame *frame = &test_ctx.frame;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.p_region;
	struct is_group *group = &test_ctx.group;
	struct pablo_hw_mlsc *hw_mlsc;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	hw_mlsc = (struct pablo_hw_mlsc *)hw_ip->priv_info;

	set_bit(PARAM_MLSC_OTF_INPUT, frame->pmap);
	param_region->mlsc.otf_input.cmd = OTF_INPUT_COMMAND_ENABLE;

	frame->type = SHOT_TYPE_EXTERNAL;
	clear_bit(IS_GROUP_RNR_2ND, &group->state);
	hw_ip->group[0] = group;

	test_ctx.hardware_ops.dma_cfg = is_hardware_dma_cfg;
	hw_ip->hw_ops = &test_ctx.hardware_ops;

	frame->num_buffers = 1;

	set_bit(PARAM_MLSC_CAV, frame->pmap);
	param_region->mlsc.cav.cmd = DMA_OUTPUT_COMMAND_ENABLE;

	frame->dva_mlsc_cav[0] = (dma_addr_t)test_ctx.base;

	/* TC0 : case to check format */
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC1 : case to check abnormal format */
	param_region->mlsc.cav.format = DMA_INOUT_FORMAT_YUV422_CHUNKER;
	param_region->mlsc.cav.plane = DMA_INOUT_PLANE_2;
	param_region->mlsc.cav.order = DMA_INOUT_ORDER_CbCr;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC2 : case to check abnormal plane */
	param_region->mlsc.cav.format = DMA_INOUT_FORMAT_YUV422;
	param_region->mlsc.cav.plane = DMA_INOUT_PLANE_1;
	param_region->mlsc.cav.order = DMA_INOUT_ORDER_CbCr;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC3 : case to check abnormal order */
	param_region->mlsc.cav.format = DMA_INOUT_FORMAT_YUV422;
	param_region->mlsc.cav.plane = DMA_INOUT_PLANE_1;
	param_region->mlsc.cav.order = DMA_INOUT_ORDER_YYCbCr;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MLSC_ERR_HDR_SET_WDMA, UTC_ID_MLSC_ERR_HDR_SET_WDMA, utc_flag);

	__deinit_close(hw_ip, 0, test);
}

static bool __set_rta_regs(struct is_hw_ip *hw_ip, u32 instance, u32 set_id, bool skip,
			   struct is_frame *frame, void *buf)
{
	return true;
}

static void pablo_hw_mlsc_s_bypass_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_frame *frame = &test_ctx.frame;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.p_region;
	struct pablo_hw_mlsc *hw_mlsc;
	struct is_group *group = &test_ctx.group;
	struct pablo_hw_helper_ops ops;
	long debug_val;
	bool pmio_flag;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	hw_ip->group[0] = group;

	set_bit(PARAM_MLSC_OTF_INPUT, frame->pmap);
	param_region->mlsc.otf_input.cmd = OTF_INPUT_COMMAND_ENABLE;

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_CONFIG, &hw_ip->state));
	UTC_UPDATE_FLAG(utc_flag, test);

	debug_val = is_get_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA);
	pmio_flag = pmio_cache_get_only(hw_ip->pmio);
	is_set_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA, 1);
	pmio_cache_set_only(hw_ip->pmio, false);

	hw_mlsc = (struct pablo_hw_mlsc *)hw_ip->priv_info;

	clear_bit(IS_GROUP_RNR_2ND, &group->state);

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_TRUE(test, mlsc_hw_g_bypass(hw_ip->pmio));
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MLSC_BYPASS, UTC_ID_MLSC_BYPASS, utc_flag);

	is_set_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA, debug_val);
	pmio_cache_set_only(hw_ip->pmio, pmio_flag);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_mlsc_enable_negative_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = STREAM_ID(__LINE__);
	ulong hw_map = 0L;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_ASSERT_EQ(test, ret, 0);

	/* error case: HW_INIT not set */
	set_bit(hw_ip->id, &hw_map);
	ret = CALL_HWIP_OPS(hw_ip, enable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);
}

static void pablo_hw_mlsc_disable_negative_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = STREAM_ID(__LINE__);
	ulong hw_map = 0UL;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_ASSERT_EQ(test, ret, 0);

	set_bit(HW_RUN, &hw_ip->state);
	set_bit(HW_CONFIG, &hw_ip->state);

	/* error case 1: HW_INIT not set */
	set_bit(hw_ip->id, &hw_map);
	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	/* error case 2: V_VALID state causes timeout */
	set_bit(HW_INIT, &hw_ip->state);
	atomic_set(&hw_ip->status.Vvalid, V_VALID);
	set_bit(instance, &hw_ip->run_rsc_state);
	atomic_set(&hw_ip->instance, instance);
	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);
}

static void pablo_hw_mlsc_shot_negative_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_frame *frame = &test_ctx.frame;
	struct is_param_region *p_region = &test_ctx.p_region;
	u32 instance = STREAM_ID(__LINE__);
	ulong hw_map = 0;

	frame->shot = &test_ctx.shot;

	/* error case 1: HW not initialized */
	set_bit(hw_ip->id, &hw_map);
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	__open_init_setparam(hw_ip, instance, test);
	__set_param_4_shot(p_region);

	/* error case 2: Run mlsc without input */
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	__deinit_close(hw_ip, instance, test);
}

static struct kunit_case pablo_hw_mlsc_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_mlsc_open_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_handle_interrupt_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_enable_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_enable_negative_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_disable_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_disable_negative_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_shot_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_shot_negative_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_frame_ndone_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_notify_timeout_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_reset_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_restore_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_set_regs_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_set_config_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_dump_regs_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_query_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_cmp_fcount_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_check_perframe_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_itf_yuv_input_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_err_hdl_dma_output_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_err_handle_scale_down_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_err_handle_dma_fmt_kunit_test),
	KUNIT_CASE(pablo_hw_mlsc_s_bypass_kunit_test),
	{},
};

static void setup_hw_ip(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_hw_ip *org_hw_ip;
	struct is_hardware *hardware = &test_ctx.hardware;

	org_hw_ip = CALL_HW_CHAIN_INFO_OPS(hardware, get_hw_ip, DEV_HW_MLSC0);
	KUNIT_ASSERT_NOT_NULL(test, org_hw_ip);

	hw_ip->locomotive = hw_ip;
	hw_ip->id = DEV_HW_MLSC0;
	atomic_set(&hw_ip->status.Vvalid, V_BLANK);
	init_waitqueue_head(&hw_ip->status.wait_queue);
	hw_ip->hw_ops = &hw_ops;
	hw_ip->regs[REG_SETA] = test_ctx.base;
	hw_ip->regs_start[REG_SETA] = org_hw_ip->regs_start[REG_SETA];
	hw_ip->regs_end[REG_SETA] = org_hw_ip->regs_end[REG_SETA];
	hw_ip->hardware = &test_ctx.hardware;
	hw_ip->framemgr = &test_ctx.framemgr;
}

static int pablo_hw_mlsc_kunit_test_init(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_interface *itf = NULL;
	struct is_interface_ischain *itfc = &test_ctx.itfc;

	memset(&test_ctx, 0, sizeof(test_ctx));
	test_ctx.base = kunit_kzalloc(test, 0x8000, 0);
	test_ctx.hardware = is_get_is_core()->hardware;

	ret = is_mem_init(&test_ctx.mem, is_get_is_core()->pdev);
	KUNIT_ASSERT_EQ(test, ret, 0);

	ret = pablo_hw_chain_info_probe(&test_ctx.hardware);
	KUNIT_ASSERT_EQ(test, ret, 0);

	setup_hw_ip(test);

	ret = pablo_hw_mlsc_probe(hw_ip, itf, itfc, DEV_HW_MLSC0, "MLSC");
	KUNIT_ASSERT_EQ(test, ret, 0);

	return 0;
}

static void pablo_hw_mlsc_kunit_test_exit(struct kunit *test)
{
	kunit_kfree(test, test_ctx.base);

	memset(&test_ctx, 0, sizeof(test_ctx));
}

struct kunit_suite pablo_hw_mlsc_kunit_test_suite = {
	.name = "pablo-hw-mlsc-kunit-test",
	.init = pablo_hw_mlsc_kunit_test_init,
	.exit = pablo_hw_mlsc_kunit_test_exit,
	.test_cases = pablo_hw_mlsc_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_mlsc_kunit_test_suite);

MODULE_LICENSE("GPL");

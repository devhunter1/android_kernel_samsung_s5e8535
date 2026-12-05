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
#include "pablo-hw-rgbp.h"
#include "pablo-icpu-adapter.h"
#include "pablo-hw-api-rgbp.h"

#define STREAM_ID(id) (id % IS_STREAM_COUNT)
#define MAX_IP_NUM    2

static struct pablo_hw_rgbp_kunit_test_ctx {
	void *base;
	struct is_hw_ip *hw_ip[MAX_IP_NUM];
	struct is_interface_ischain itfc;
	struct is_frame frame;
	struct is_framemgr framemgr;
	struct camera2_shot_ext shot_ext;
	struct camera2_shot shot;
	struct is_hardware hardware;
	struct is_param_region parameter;
	struct pablo_rta_frame_info prfi;
	struct is_mem mem;
	struct is_region region;
	void *test_addr;
	struct pablo_icpu_adt_msg_ops icpu_msg_ops;
	const struct pablo_icpu_adt_msg_ops *org_icpu_msg_ops;
	struct is_hardware_ops hw_ops;
} test_ctx;

static struct param_otf_input test_input = {
	.cmd = OTF_INPUT_COMMAND_ENABLE,
	.format = OTF_INPUT_FORMAT_BAYER,
	.order = OTF_INPUT_ORDER_BAYER_GB_RG,
	.width = 4000,
	.height = 3000,
};

static struct param_dma_input test_dma_input = {
	.format = DMA_INOUT_FORMAT_BAYER,
	.order = DMA_INOUT_ORDER_CrCb,
	.bitwidth = DMA_INOUT_BIT_WIDTH_8BIT,
	.msb = 7,
	.plane = DMA_INOUT_PLANE_1,
	.width = 4000,
	.height = 3000,
};

static struct param_dma_output test_dma_output = {
	.format = DMA_INOUT_FORMAT_Y,
	.order = DMA_INOUT_ORDER_CrCb,
	.bitwidth = DMA_INOUT_BIT_WIDTH_8BIT,
	.msb = 7,
	.plane = DMA_INOUT_PLANE_1,
	.width = 4000,
	.height = 3000,
};

static int __register_response_msg_cb_stub(struct pablo_icpu_adt *icpu_adt, u32 instance,
	enum pablo_hic_cmd_id msg, pablo_response_msg_cb cb)
{
	return 0;
}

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
static void pablo_hw_rgbp_open_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	struct pablo_hw_rgbp *hw;
	u32 instance = STREAM_ID(__LINE__);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_OPEN, &hw_ip->state));

	KUNIT_ASSERT_PTR_NE(test, hw_ip->priv_info, NULL);

	hw = (struct pablo_hw_rgbp *)hw_ip->priv_info;
	KUNIT_EXPECT_EQ(test, hw->subdev_cloader.instance, instance);
	KUNIT_EXPECT_EQ(test, hw->subdev_cloader.num_buffers, 2);
	KUNIT_EXPECT_NE(test, hw->subdev_cloader.size[0], 0);

	KUNIT_EXPECT_STREQ(test, hw->pcc->name, hw_ip->name);
	KUNIT_EXPECT_PTR_NE(test, hw->pcc->ops, NULL);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);
}

static void pablo_hw_rgbp_enable_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip[] = { test_ctx.hw_ip[0], test_ctx.hw_ip[1] };
	u32 instance = STREAM_ID(__LINE__);
	ulong hw_map = 0L;
	bool utc_flag = true;

	ret = CALL_HWIP_OPS(hw_ip[0], open, instance);
	KUNIT_ASSERT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip[0], enable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_FALSE(test, test_bit(HW_RUN, &hw_ip[0]->state));
	UTC_UPDATE_FLAG(utc_flag, test);

	set_bit(hw_ip[0]->id, &hw_map);
	set_bit(HW_INIT, &hw_ip[0]->state);
	ret = CALL_HWIP_OPS(hw_ip[0], enable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip[1], open, instance);
	KUNIT_ASSERT_EQ(test, ret, 0);

	set_bit(HW_RUN, &hw_ip[1]->state);
	ret = CALL_HWIP_OPS(hw_ip[0], enable, instance, hw_map);
	clear_bit(HW_RUN, &hw_ip[1]->state);

	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_RUN, &hw_ip[0]->state));
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip[1], close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);

	ret = CALL_HWIP_OPS(hw_ip[0], enable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip[0], close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);

	set_utc_result(KUTC_RGBP_EN_DIS, UTC_ID_RGBP_EN_DIS, utc_flag);
}

static void pablo_hw_rgbp_disable_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	u32 instance = STREAM_ID(__LINE__);
	ulong hw_map = 0UL;
	bool utc_flag = true;

	atomic_set(&hw_ip->instance, instance + 1);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_ASSERT_EQ(test, ret, 0);

	set_bit(HW_RUN, &hw_ip->state);
	set_bit(HW_CONFIG, &hw_ip->state);

	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_bit(hw_ip->id, &hw_map);
	set_bit(HW_INIT, &hw_ip->state);
	atomic_set(&hw_ip->status.Vvalid, V_BLANK);
	set_bit(instance, &hw_ip->run_rsc_state);
	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_RUN, &hw_ip->state));
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_CONFIG, &hw_ip->state));
	UTC_UPDATE_FLAG(utc_flag, test);

	atomic_set(&hw_ip->instance, instance);
	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_RUN, &hw_ip->state));
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_FALSE(test, test_bit(HW_CONFIG, &hw_ip->state));
	UTC_UPDATE_FLAG(utc_flag, test);

	set_bit(HW_CONFIG, &hw_ip->state);
	hw_ip->run_rsc_state = 0UL;
	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_FALSE(test, test_bit(HW_RUN, &hw_ip->state));
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_FALSE(test, test_bit(HW_CONFIG, &hw_ip->state));
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);

	set_utc_result(KUTC_RGBP_EN_DIS, UTC_ID_RGBP_EN_DIS, utc_flag);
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
	test_ctx.frame.parameter = &test_ctx.region.parameter;
	test_ctx.frame.instance = instance;

	hw_ip->region[instance] = &test_ctx.region;
}

static void __deinit_close(struct is_hw_ip *hw_ip, u32 instance, struct kunit *test)
{
	int ret;

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);
}

static void pablo_hw_rgbp_shot_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	struct is_frame *frame = &test_ctx.frame;
	struct cr_set cr = { 0x4, 0x12345678 };
	struct pablo_hw_rgbp_iq *iq_set;
	u32 instance = STREAM_ID(__LINE__);
	u32 fcount = __LINE__;
	ulong hw_map = 0;
	u32 chain_id = 0;

	frame->parameter = &test_ctx.region.parameter;
	frame->shot = &test_ctx.shot;

	/* TC#1. There is no HW id in hw_map. */
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, instance, test);

	iq_set = &((struct pablo_hw_rgbp *)hw_ip->priv_info)->iq_set;

	ret = CALL_HWIP_OPS(hw_ip, set_regs, chain_id, instance, fcount, &cr, 1);
	KUNIT_EXPECT_EQ(test, iq_set->size, 1);
	KUNIT_EXPECT_EQ(test, iq_set->regs->reg_data, cr.reg_data);
	KUNIT_EXPECT_EQ(test, iq_set->regs->reg_addr, cr.reg_addr);

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_CONFIG, &hw_ip->state));

	__deinit_close(hw_ip, instance, test);
}

static void pablo_hw_rgbp_frame_ndone_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	struct is_frame *frame = &test_ctx.frame;
	enum ShotErrorType type = __LINE__ % SHOT_ERR_PERFRAME;

	ret = CALL_HWIP_OPS(hw_ip, frame_ndone, &test_ctx.frame, type);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(hw_ip->id, &frame->core_flag);
	ret = CALL_HWIP_OPS(hw_ip, frame_ndone, &test_ctx.frame, type);
	KUNIT_EXPECT_EQ(test, ret, type);
}

static void pablo_hw_rgbp_notify_timeout_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	u32 instance = STREAM_ID(__LINE__);
	bool utc_flag = true;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, notify_timeout, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_RGBP_TIMEOUT, UTC_ID_RGBP_TIMEOUT, utc_flag);
}

static void pablo_hw_rgbp_reset_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	u32 instance = STREAM_ID(__LINE__);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_ASSERT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, reset, instance);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);
}

static void pablo_hw_rgbp_restore_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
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

static void pablo_hw_rgbp_change_chain_kunit_test(struct kunit *test)
{
	struct is_hw_ip *hw_ip[] = { test_ctx.hw_ip[0], test_ctx.hw_ip[1] };
	u32 instance = STREAM_ID(__LINE__);
	u32 next_id;
	int ret;

	next_id = 0;
	ret = CALL_HWIP_OPS(hw_ip[0], change_chain, instance, next_id, hw_ip[0]->hardware);
	KUNIT_EXPECT_EQ(test, ret, 0);

	next_id = 1;
	ret = CALL_HWIP_OPS(hw_ip[0], open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip[1], open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(HW_INIT, &hw_ip[1]->state);
	set_bit(HW_RUN, &hw_ip[1]->state);
	ret = CALL_HWIP_OPS(hw_ip[0], change_chain, instance, next_id, hw_ip[0]->hardware);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip[1], close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);

	ret = CALL_HWIP_OPS(hw_ip[0], close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);
}

static const int reg_dump_type_result[] = {
	[IS_REG_DUMP_CR] = 0,
	[IS_REG_DUMP_DMA] = 0,
};

static void pablo_hw_rgbp_dump_regs_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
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

static void pablo_hw_rgbp_set_config_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	struct is_rgbp_config conf, *hw_conf;
	u32 instance = STREAM_ID(__LINE__);
	u32 fcount = __LINE__;
	u32 chain_id = 0;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	hw_conf = &((struct pablo_hw_rgbp *)hw_ip->priv_info)->config[instance];

	conf.magic = 0x12345678;
	ret = CALL_HWIP_OPS(hw_ip, set_config, chain_id, instance, fcount, &conf);
	KUNIT_EXPECT_EQ(test, hw_conf->magic, conf.magic);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);
}

static void pablo_hw_rgbp_cmp_fcount_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	u32 instance = STREAM_ID(__LINE__);
	u32 fcount = __LINE__;
	int last_fcount;

	/* Run with hw null */
	ret = CALL_HWIP_OPS(hw_ip, cmp_fcount, fcount);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	last_fcount = CALL_HWIP_OPS(hw_ip, cmp_fcount, 0) * (-1);

	ret = CALL_HWIP_OPS(hw_ip, cmp_fcount, fcount);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);
}

static void pablo_hw_rgbp_query_kunit_test(struct kunit *test)
{
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	struct pablo_rta_frame_info *prfi = &test_ctx.prfi;
	struct is_frame *frame = &test_ctx.frame;
	struct is_param_region *p_region = &test_ctx.region.parameter;
	u32 instance = STREAM_ID(__LINE__);
	struct is_crop otf = { 0, 0, 1920, 1080 };

	frame->parameter = p_region;
	p_region->rgbp.otf_input.cmd = OTF_INPUT_COMMAND_ENABLE;
	p_region->rgbp.otf_input.width = otf.w;
	p_region->rgbp.otf_input.height = otf.h;

	CALL_HWIP_OPS(hw_ip, query, instance, PABLO_QUERY_GET_PCFI, frame, prfi);
	KUNIT_EXPECT_EQ(test, prfi->rgbp_input_size.width, otf.w);
	KUNIT_EXPECT_EQ(test, prfi->rgbp_input_size.height, otf.h);

	p_region->rgbp.otf_input.cmd = OTF_INPUT_COMMAND_DISABLE;
	CALL_HWIP_OPS(hw_ip, query, instance, PABLO_QUERY_GET_PCFI, frame, prfi);
	KUNIT_EXPECT_EQ(test, prfi->rgbp_input_size.width, 0);
	KUNIT_EXPECT_EQ(test, prfi->rgbp_input_size.height, 0);
}

static void pablo_hw_rgbp_handle_interrupt_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	struct is_interface_ischain *itfc = &test_ctx.itfc;
	enum is_hardware_id hw_id = DEV_HW_RGBP0;
	u32 instance = 0;
	int hw_slot;

	hw_slot = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_slot_id, hw_id);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler);

	/* not opened */
	ret = itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* not run */
	ret = itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(HW_RUN, &hw_ip->state);
	*(u32 *)(test_ctx.base + 0x0800) = 0xFFFFFFFF;
	*(u32 *)(test_ctx.base + 0x0804) = 0xFFFFFFFF;
	ret = itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);
}

static void pablo_hw_rgbp_err_hdl_dma_output_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	struct is_frame *frame = &test_ctx.frame;
	struct is_param_region *param_region;
	u32 instance = STREAM_ID(__LINE__);
	ulong hw_map = 0;
	struct pablo_hw_rgbp *hw_rgbp;
	struct param_dma_input *set_param;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, instance, test);

	hw_rgbp = (struct pablo_hw_rgbp *)hw_ip->priv_info;

	param_region = frame->parameter;
	param_region->rgbp.dma_input = test_dma_input;

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_CONFIG, &hw_ip->state));

	test_ctx.hw_ops.dma_cfg = is_hardware_dma_cfg;
	hw_ip->hw_ops = &test_ctx.hw_ops;

	frame->num_buffers = 1;

	set_bit(PARAM_RGBP_DMA_INPUT, frame->pmap);

	param_region->rgbp.dma_input.cmd = DMA_INPUT_COMMAND_ENABLE;

	/* TC : cmd is disabled when target address for output dma is zero */
	frame->dvaddr_buffer[0] = (dma_addr_t)test_ctx.test_addr;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	set_param = &hw_rgbp->param_set[frame->instance].dma_input;
	KUNIT_EXPECT_EQ(test, set_param->cmd, DMA_OUTPUT_COMMAND_ENABLE);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC : cmd is disabled when target address for output dma is zero */
	frame->dvaddr_buffer[MCSC_OUTPUT0] = 0;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	set_param = &hw_rgbp->param_set[frame->instance].dma_input;
	KUNIT_EXPECT_EQ(test, set_param->cmd, DMA_OUTPUT_COMMAND_DISABLE);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_RGBP_DIS_DMA, UTC_ID_RGBP_DIS_DMA, utc_flag);

	__deinit_close(hw_ip, instance, test);
}

static void pablo_hw_rgbp_check_perframe_kunit_test(struct kunit *test)
{
	int ret, i;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	struct is_frame *frame = &test_ctx.frame;
	u32 instance = STREAM_ID(__LINE__);
	ulong hw_map = 0;
	struct pablo_hw_rgbp *hw_rgbp;
	struct rgbp_param_set *param_set;
	u32 resolution[][2] = {
		{ 4000, 3000 },
		{ 2000, 1500 },
		{ 1000, 750 },
		{ 500, 375 },
	};
	u32 width, height;
	long debug_val;
	bool pmio_flag;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, instance, test);

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_CONFIG, &hw_ip->state));

	hw_rgbp = (struct pablo_hw_rgbp *)hw_ip->priv_info;
	param_set = &hw_rgbp->param_set[instance];

	debug_val = is_get_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA);
	pmio_flag = pmio_cache_get_only(hw_ip->pmio);
	is_set_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA, 1);
	pmio_cache_set_only(hw_ip->pmio, false);

	param_set->otf_input = test_input;
	for (i = 0; i < ARRAY_SIZE(resolution); i++) {
		param_set->otf_input.width = resolution[i][0];
		param_set->otf_input.height = resolution[i][1];
		ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
		KUNIT_EXPECT_EQ(test, ret, 0);
		UTC_UPDATE_FLAG(utc_flag, test);
		rgbp_hw_g_chain_src_size(hw_ip->pmio, &width, &height);
		KUNIT_EXPECT_EQ(test, param_set->otf_input.width, width);
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_EQ(test, param_set->otf_input.height, height);
		UTC_UPDATE_FLAG(utc_flag, test);
	}

	is_set_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA, debug_val);
	pmio_cache_set_only(hw_ip->pmio, pmio_flag);

	set_utc_result(KUTC_RGBP_PER_FRM_CTRL, UTC_ID_RGBP_PER_FRM_CTRL, utc_flag);
	set_utc_result(KUTC_RGBP_META_INF, UTC_ID_RGBP_META_INF, utc_flag);

	__deinit_close(hw_ip, instance, test);
}

static void pablo_hw_rgbp_interface_byr_input_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	struct is_frame *frame = &test_ctx.frame;
	struct is_param_region *param_region;
	u32 instance = STREAM_ID(__LINE__);
	ulong hw_map = 0;
	struct param_otf_input *in_param;
	struct pablo_hw_rgbp *hw_rgbp;
	struct param_otf_input *set_param;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, instance, test);

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_CONFIG, &hw_ip->state));

	hw_rgbp = (struct pablo_hw_rgbp *)hw_ip->priv_info;

	param_region = frame->parameter;

	set_bit(PARAM_RGBP_OTF_INPUT, frame->pmap);

	param_region->rgbp.otf_input = test_input;
	in_param = &param_region->rgbp.otf_input;

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_param = &hw_rgbp->param_set[frame->instance].otf_input;
	KUNIT_EXPECT_EQ(test, in_param->cmd, set_param->cmd);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, in_param->format, set_param->format);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, in_param->width, set_param->width);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, in_param->height, set_param->height);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_RGBP_CONFIG_BYRIN, UTC_ID_RGBP_CONFIG_BYRIN, utc_flag);

	__deinit_close(hw_ip, instance, test);
}

static void pablo_hw_rgbp_s_bypass_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	struct is_frame *frame = &test_ctx.frame;
	u32 instance = STREAM_ID(__LINE__);
	ulong hw_map = 0;
	struct pablo_hw_rgbp *hw_rgbp;
	struct rgbp_param_set *param_set;
	long debug_val;
	bool pmio_flag;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, instance, test);

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_TRUE(test, test_bit(HW_CONFIG, &hw_ip->state));

	hw_rgbp = (struct pablo_hw_rgbp *)hw_ip->priv_info;
	param_set = &hw_rgbp->param_set[instance];

	debug_val = is_get_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA);
	pmio_flag = pmio_cache_get_only(hw_ip->pmio);
	is_set_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA, 1);
	pmio_cache_set_only(hw_ip->pmio, false);

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_TRUE(test, rgbp_hw_g_bypass(hw_ip->pmio));
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_RGBP_BYPASS, UTC_ID_RGBP_BYPASS, utc_flag);

	is_set_debug_param(IS_DEBUG_PARAM_DISABLE_CRTA, debug_val);
	pmio_cache_set_only(hw_ip->pmio, pmio_flag);

	__deinit_close(hw_ip, instance, test);
}

static void pablo_hw_rgbp_err_hdl_wdma_cfg_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	struct is_frame *frame = &test_ctx.frame;
	struct is_param_region *param_region;
	u32 instance = STREAM_ID(__LINE__);
	ulong hw_map = 0;
	struct pablo_hw_rgbp *hw_rgbp;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, instance, test);

	hw_rgbp = (struct pablo_hw_rgbp *)hw_ip->priv_info;

	param_region = frame->parameter;
	param_region->rgbp.hist = test_dma_output;

	test_ctx.hw_ops.dma_cfg = is_hardware_dma_cfg;
	hw_ip->hw_ops = &test_ctx.hw_ops;

	frame->num_buffers = 1;

	set_bit(PARAM_RGBP_HIST, frame->pmap);

	param_region->rgbp.hist.cmd = DMA_INPUT_COMMAND_ENABLE;
	frame->dva_rgbp_hist[0] = (dma_addr_t)test_ctx.test_addr;

	/* TC : normal format, plane, order */
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC : abnormal format */
	param_region->rgbp.hist.bitwidth = DMA_INOUT_BIT_WIDTH_12BIT;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	// if result of _pablo_hw_rgbp_s_dma is reflected in shot, modify comparison value from 0 to -EINVAL.
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_RGBP_CHK_RANGE, UTC_ID_RGBP_CHK_RANGE, utc_flag);

	__deinit_close(hw_ip, instance, test);
}

static void pablo_hw_rgbp_enable_negative_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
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

static void pablo_hw_rgbp_disable_negative_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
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
	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, -ETIME);
	KUNIT_EXPECT_FALSE(test, test_bit(HW_RUN, &hw_ip->state));
	KUNIT_EXPECT_FALSE(test, test_bit(HW_CONFIG, &hw_ip->state));

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);
}

static void pablo_hw_rgbp_shot_negative_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = test_ctx.hw_ip[0];
	struct is_frame *frame = &test_ctx.frame;
	ulong hw_map = 0;

	frame->parameter = &test_ctx.region.parameter;
	frame->shot = &test_ctx.shot;

	/* error case: HW is not initialized */
	set_bit(hw_ip->id, &hw_map);
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);
}

static void pablo_hw_rgbp_change_chain_negative_kunit_test(struct kunit *test)
{
	struct is_hw_ip *hw_ip[] = { test_ctx.hw_ip[0], test_ctx.hw_ip[1] };
	u32 instance = STREAM_ID(__LINE__);
	u32 next_id;
	int ret;

	/* error case 1: no next chain when not opened */
	next_id = 1;
	ret = CALL_HWIP_OPS(hw_ip[0], change_chain, instance, next_id, hw_ip[0]->hardware);
	KUNIT_EXPECT_EQ(test, ret, -ENODEV);

	/* error case 2: hw_ip[1] not opened */
	ret = CALL_HWIP_OPS(hw_ip[0], open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip[0], change_chain, instance, next_id, hw_ip[0]->hardware);
	KUNIT_EXPECT_EQ(test, ret, -ENODEV);

	ret = CALL_HWIP_OPS(hw_ip[0], close, instance);
	KUNIT_ASSERT_EQ(test, ret, -ETIME);
}

static struct kunit_case pablo_hw_rgbp_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_rgbp_open_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_enable_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_enable_negative_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_disable_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_disable_negative_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_shot_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_shot_negative_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_frame_ndone_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_notify_timeout_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_reset_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_restore_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_change_chain_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_change_chain_negative_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_dump_regs_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_set_config_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_cmp_fcount_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_query_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_handle_interrupt_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_err_hdl_dma_output_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_check_perframe_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_interface_byr_input_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_s_bypass_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_err_hdl_wdma_cfg_kunit_test),
	{},
};

static void __setup_hw_ip(struct kunit *test, u32 hw_id)
{
	struct is_hw_ip *hw_ip, org_hw_ip;
	struct is_interface_ischain *itfc = &test_ctx.itfc;
	int ret, idx;

	idx = hw_id - DEV_HW_RGBP0;

	test_ctx.hw_ip[idx] = CALL_HW_CHAIN_INFO_OPS(&test_ctx.hardware, get_hw_ip, hw_id);
	KUNIT_ASSERT_NOT_NULL(test, test_ctx.hw_ip[idx]);

	hw_ip = test_ctx.hw_ip[idx];

	org_hw_ip = *hw_ip;

	memset(hw_ip, 0x0, sizeof(*hw_ip));

	hw_ip->regs_start[REG_SETA] = org_hw_ip.regs_start[REG_SETA];
	hw_ip->regs_end[REG_SETA] = org_hw_ip.regs_end[REG_SETA];
	hw_ip->regs[REG_SETA] = test_ctx.base;
	hw_ip->framemgr = &test_ctx.framemgr;
	hw_ip->hardware = &test_ctx.hardware;
	hw_ip->hw_ops = &hw_ops;

	ret = pablo_hw_rgbp_probe(hw_ip, NULL, itfc, hw_id, "RGBP");
	KUNIT_ASSERT_EQ(test, ret, 0);

	hw_ip->id = hw_id;
	snprintf(hw_ip->name, sizeof(hw_ip->name), "RGBP%d", idx);
	hw_ip->itf = NULL;
	hw_ip->itfc = itfc;
	atomic_set(&hw_ip->fcount, 0);
	atomic_set(&hw_ip->status.Vvalid, V_BLANK);
	atomic_set(&hw_ip->rsccount, 0);
	init_waitqueue_head(&hw_ip->status.wait_queue);
	hw_ip->state = 0;
	hw_ip->ip_num = MAX_IP_NUM;

	hw_ip->locomotive = test_ctx.hw_ip[0];
}

static int pablo_hw_rgbp_kunit_test_init(struct kunit *test)
{
	int ret, i;
	struct pablo_icpu_adt *icpu_adt;

	memset(&test_ctx, 0, sizeof(test_ctx));

	icpu_adt = pablo_get_icpu_adt();
	test_ctx.org_icpu_msg_ops = icpu_adt->msg_ops;
	test_ctx.icpu_msg_ops = *(icpu_adt->msg_ops);
	test_ctx.icpu_msg_ops.register_response_msg_cb = __register_response_msg_cb_stub;
	icpu_adt->msg_ops = &test_ctx.icpu_msg_ops;

	test_ctx.base = kunit_kzalloc(test, 0x8000, 0);
	test_ctx.hardware = is_get_is_core()->hardware;

	test_ctx.test_addr = kunit_kzalloc(test, 0x8000, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_ctx.test_addr);

	ret = is_mem_init(&test_ctx.mem, is_get_is_core()->pdev);
	KUNIT_ASSERT_EQ(test, ret, 0);

	for (i = 0; i < MAX_IP_NUM; i++)
		__setup_hw_ip(test, DEV_HW_RGBP0 + i);

	return 0;
}

static void pablo_hw_rgbp_kunit_test_exit(struct kunit *test)
{
	struct pablo_icpu_adt *icpu_adt;

	icpu_adt = pablo_get_icpu_adt();
	icpu_adt->msg_ops = test_ctx.org_icpu_msg_ops;

	kunit_kfree(test, test_ctx.base);
	kunit_kfree(test, test_ctx.test_addr);
	memset(&test_ctx, 0, sizeof(test_ctx));
}

struct kunit_suite pablo_hw_rgbp_kunit_test_suite = {
	.name = "pablo-hw-rgbp-kunit-test",
	.init = pablo_hw_rgbp_kunit_test_init,
	.exit = pablo_hw_rgbp_kunit_test_exit,
	.test_cases = pablo_hw_rgbp_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_rgbp_kunit_test_suite);

MODULE_LICENSE("GPL");

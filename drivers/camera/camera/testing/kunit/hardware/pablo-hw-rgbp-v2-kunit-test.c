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
#include "is-hw-rgbp.h"
#include "is-hw-api-rgbp-v2_0.h"

static struct pablo_hw_rgbp_kunit_test_ctx {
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
	struct byrp_param	byrp_param;
	struct is_region	region;
	void			*test_addr;
} test_ctx;

static struct param_otf_input test_input = {
	.cmd = OTF_INPUT_COMMAND_ENABLE,
	.format = OTF_INPUT_FORMAT_BAYER,
	.order = OTF_INPUT_ORDER_BAYER_GB_RG,
	.width = 4000,
	.height = 3000,
};

/* Define the test cases. */

static void pablo_hw_rgbp_open_kunit_test(struct kunit *test)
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

static void pablo_hw_rgbp_handle_interrupt0_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	struct is_interface_ischain *itfc = &test_ctx.itfc;

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, itfc->itf_ip[12].handler[INTR_HWIP1].handler);

	/* not opened */
	ret = itfc->itf_ip[12].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* overflow recorvery */
	set_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);
	ret = itfc->itf_ip[12].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);
	clear_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);

	/* not run */
	ret = itfc->itf_ip[12].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(HW_RUN, &hw_ip->state);
	*(u32*)(test_ctx.test_addr + 0x0800) = 0xFFFFFFFF;
	*(u32*)(test_ctx.test_addr + 0x0804) = 0xFFFFFFFF;
	ret = itfc->itf_ip[12].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_rgbp_handle_interrupt1_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	struct is_interface_ischain *itfc = &test_ctx.itfc;

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, itfc->itf_ip[12].handler[INTR_HWIP2].handler);

	/* not opened */
	ret = itfc->itf_ip[12].handler[INTR_HWIP2].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* overflow recorvery */
	set_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);
	ret = itfc->itf_ip[12].handler[INTR_HWIP2].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);
	clear_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);

	/* not run */
	ret = itfc->itf_ip[12].handler[INTR_HWIP2].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(HW_RUN, &hw_ip->state);
	*(u32*)(test_ctx.test_addr + 0x0810) = 0xFFFFFFFF;
	*(u32*)(test_ctx.test_addr + 0x0814) = 0xFFFFFFFF;
	ret = itfc->itf_ip[12].handler[INTR_HWIP2].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static bool __set_rta_regs(struct is_hw_ip *hw_ip, u32 instance, u32 set_id, bool skip,
		struct is_frame *frame, void *buf)
{
	return true;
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

static void __deinit_close(struct is_hw_ip *hw_ip, u32 instance, struct kunit *test)
{
	int ret;

	ret = CALL_HWIP_OPS(hw_ip, deinit, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_rgbp_shot_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_frame *frame = &test_ctx.frame;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_hw_rgbp *hw_rgbp;
	struct rgbp_param_set *param_set;


	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, 0, test);

	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	hw_rgbp = (struct is_hw_rgbp *)hw_ip->priv_info;
	param_set = &hw_rgbp->param_set[0];
	param_set->otf_input = test_input;

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_rgbp_enable_kunit_test(struct kunit *test)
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

	set_utc_result(KUTC_RGBP_EN_DIS, UTC_ID_RGBP_EN_DIS, utc_flag);
}

static void pablo_hw_rgbp_set_config_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 chain_id = 0;
	u32 instance = 0;
	u32 fcount = 0;
	struct is_rgbp_config conf;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, set_config, chain_id, instance, fcount, &conf);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_rgbp_dump_regs_kunit_test(struct kunit *test)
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

static void pablo_hw_rgbp_set_regs_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 chain_id = 0;
	u32 instance = 0;
	u32 fcount = 0;

	ret = CALL_HWIP_OPS(hw_ip, set_regs, chain_id, instance, fcount, NULL, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_rgbp_notify_timeout_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	bool utc_flag = true;

	ret = CALL_HWIP_OPS(hw_ip, notify_timeout, instance);
	KUNIT_EXPECT_EQ(test, ret, -ENODEV);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, notify_timeout, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_RGBP_TIMEOUT, UTC_ID_RGBP_TIMEOUT, utc_flag);
}

static void pablo_hw_rgbp_restore_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;

	ret = CALL_HWIP_OPS(hw_ip, restore, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_rgbp_setfile_kunit_test(struct kunit *test)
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

static void pablo_hw_rgbp_get_meta_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	ulong hw_map = 0;

	ret = CALL_HWIP_OPS(hw_ip, get_meta, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_rgbp_set_param_kunit_test(struct kunit *test)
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

static void pablo_hw_rgbp_frame_ndone_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	enum ShotErrorType type = IS_SHOT_UNKNOWN;

	ret = CALL_HWIP_OPS(hw_ip, frame_ndone, &test_ctx.frame, type);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_rgbp_dma_cfg_kunit_test(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 dma_cmd = 1;
	u32 plane = DMA_INOUT_PLANE_2;
	dma_addr_t dst_dva[IS_MAX_PLANES] = { 0 };
	dma_addr_t sc0TargetAddress[IS_MAX_PLANES];
	int ret;
	bool utc_flag = true;

	sc0TargetAddress[0] = (dma_addr_t)test_ctx.test_addr;

	test_ctx.frame.num_buffers = 1;
	ret = is_hardware_dma_cfg("", hw_ip, &test_ctx.frame, 0, test_ctx.frame.num_buffers,
		&dma_cmd, plane, dst_dva, sc0TargetAddress);
	KUNIT_EXPECT_EQ(test, dma_cmd, ret);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, dst_dva[0], sc0TargetAddress[0]);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_RGBP_DIS_DMA, UTC_ID_RGBP_DIS_DMA, utc_flag);
}

static void pablo_hw_rgbp_check_perframe_kunit_test(struct kunit *test)
{
	int ret, i;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_frame *frame = &test_ctx.frame;
	ulong hw_map = 0;
	struct is_hw_rgbp *hw_rgbp;
	struct rgbp_param_set *param_set;
	u32 resolution[][2] = {
		{ 4000, 3000 },
		{ 2000, 1500 },
		{ 1000, 750 },
		{ 500, 375 },
	};
	u32 width, height;
	bool pmio_flag;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, 0, test);

	hw_rgbp = (struct is_hw_rgbp *)hw_ip->priv_info;
	param_set = &hw_rgbp->param_set[0];
	pmio_flag = pmio_cache_get_only(hw_ip->pmio);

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

	pmio_cache_set_only(hw_ip->pmio, pmio_flag);

	set_utc_result(KUTC_RGBP_PER_FRM_CTRL, UTC_ID_RGBP_PER_FRM_CTRL, utc_flag);
	set_utc_result(KUTC_RGBP_META_INF, UTC_ID_RGBP_META_INF, utc_flag);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_rgbp_interface_byr_input_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_frame *frame = &test_ctx.frame;
	struct is_param_region *param_region;
	ulong hw_map = 0;
	struct param_otf_input *in_param;
	struct is_hw_rgbp *hw_rgbp;
	struct param_otf_input *set_param;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, 0, test);

	hw_rgbp = (struct is_hw_rgbp *)hw_ip->priv_info;

	set_bit(PARAM_RGBP_OTF_INPUT, frame->pmap);

	param_region = frame->parameter;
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

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_rgbp_s_bypass_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_frame *frame = &test_ctx.frame;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	bool utc_flag = true;
	struct is_hw_rgbp *hw_rgbp;
	struct rgbp_param_set *param_set;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, 0, test);

	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	hw_rgbp = (struct is_hw_rgbp *)hw_ip->priv_info;
	param_set = &hw_rgbp->param_set[0];
	param_set->otf_input = test_input;

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_TRUE(test, rgbp_hw_g_block_bypass(hw_ip->pmio, COREX_DIRECT));
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_RGBP_BYPASS, UTC_ID_RGBP_BYPASS, utc_flag);

	__deinit_close(hw_ip, 0, test);
}

static struct kunit_case pablo_hw_rgbp_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_rgbp_open_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_handle_interrupt0_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_handle_interrupt1_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_shot_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_enable_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_set_config_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_dump_regs_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_set_regs_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_notify_timeout_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_restore_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_setfile_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_get_meta_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_set_param_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_frame_ndone_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_dma_cfg_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_check_perframe_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_interface_byr_input_kunit_test),
	KUNIT_CASE(pablo_hw_rgbp_s_bypass_kunit_test),
	{},
};

static void __setup_hw_ip(struct kunit *test)
{
	int ret;
	enum is_hardware_id hw_id = DEV_HW_RGBP;
	struct is_interface *itf = NULL;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_interface_ischain *itfc = &test_ctx.itfc;

	hw_ip->hardware = &test_ctx.hardware;

	ret = is_hw_rgbp_probe(hw_ip, itf, itfc, hw_id, "RGBP");
	KUNIT_ASSERT_EQ(test, ret, 0);

	hw_ip->id = hw_id;
	snprintf(hw_ip->name, sizeof(hw_ip->name), "RGBP");
	hw_ip->itf = itf;
	hw_ip->itfc = itfc;
	atomic_set(&hw_ip->fcount, 0);
	atomic_set(&hw_ip->status.Vvalid, V_BLANK);
	atomic_set(&hw_ip->rsccount, 0);
	init_waitqueue_head(&hw_ip->status.wait_queue);
	hw_ip->state = 0;

	hw_ip->framemgr = &test_ctx.framemgr;
}

static int pablo_hw_rgbp_kunit_test_init(struct kunit *test)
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

static void pablo_hw_rgbp_kunit_test_exit(struct kunit *test)
{
	kunit_kfree(test, test_ctx.test_addr);
	memset(&test_ctx, 0, sizeof(test_ctx));
}

struct kunit_suite pablo_hw_rgbp_kunit_test_suite = {
	.name = "pablo-hw-rgbp-v2-kunit-test",
	.init = pablo_hw_rgbp_kunit_test_init,
	.exit = pablo_hw_rgbp_kunit_test_exit,
	.test_cases = pablo_hw_rgbp_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_rgbp_kunit_test_suite);

MODULE_LICENSE("GPL");

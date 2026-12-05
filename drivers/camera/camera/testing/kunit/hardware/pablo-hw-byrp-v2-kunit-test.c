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
#include "is-core.h"
#include "is-hw-byrp-v2.h"

static struct pablo_hw_byrp_kunit_test_ctx {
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
	struct is_hw_ip_ops	hw_ops;
	struct is_hw_ip_ops     *org_hw_ops;
	struct is_hardware_ops hardware_ops;
} test_ctx;

static struct param_dma_input test_dma_input = {
	.cmd = DMA_INPUT_COMMAND_ENABLE,
	.format = DMA_INOUT_FORMAT_BAYER_PACKED,
	.bitwidth = DMA_INOUT_BIT_WIDTH_16BIT,
	.order = DMA_INOUT_ORDER_YYCbCr,
	.dma_crop_offset = 0,
	.msb = 7,
};

/* Define the test cases. */

static void pablo_hw_byrp_open_kunit_test(struct kunit *test)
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

static void pablo_hw_byrp_handle_interrupt_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	struct is_interface_ischain *itfc = &test_ctx.itfc;

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, itfc->itf_ip[11].handler[INTR_HWIP1].handler);

	/* not opened */
	ret = itfc->itf_ip[11].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* overflow recorvery */
	set_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);
	ret = itfc->itf_ip[11].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);
	clear_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);

	/* not run */
	ret = itfc->itf_ip[11].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(HW_RUN, &hw_ip->state);
	*(u32 *)(test_ctx.test_addr + 0x0800) = 0xFFFFFFFF;
	*(u32 *)(test_ctx.test_addr + 0x0804) = 0xFFFFFFFF;
	ret = itfc->itf_ip[11].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static bool __set_rta_regs(struct is_hw_ip *hw_ip, u32 instance, u32 set_id, bool skip,
		struct is_frame *frame, void *buf)
{
	return true;
}

static int __reset_stub(struct is_hw_ip *hw_ip, u32 instance)
{
	return 0;
}

static int __wait_idle_stub(struct is_hw_ip *hw_ip, u32 instance)
{
	return 0;
}

static void __g_binning_size(u32 binning_ratio, u32 *binning_x, u32 *binning_y)
{
	const struct is_frame *frame = &test_ctx.frame;
	u32 bns_binning = frame->shot->udm.frame_info.bns_binning[0];
	u32 sw_binning_x, sw_binning_y;

	if (frame->shot_ext) {
		sw_binning_x =
			frame->shot_ext->binning_ratio_x ? frame->shot_ext->binning_ratio_x : 1000;
		sw_binning_y =
			frame->shot_ext->binning_ratio_y ? frame->shot_ext->binning_ratio_y : 1000;
	} else {
		sw_binning_x = 1000;
		sw_binning_y = 1000;
	}

	*binning_x = (1024ULL * binning_ratio * bns_binning * sw_binning_x) / 1000 / 1000 / 1000;
	*binning_y = (1024ULL * binning_ratio * bns_binning * sw_binning_y) / 1000 / 1000 / 1000;
	if (*binning_x == 0 || *binning_y == 0) {
		*binning_x = 1024;
		*binning_y = 1024;
	}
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
	set_bit(PARAM_BYRP_DMA_INPUT, test_ctx.frame.pmap);
	set_bit(PARAM_BYRP_HDR, test_ctx.frame.pmap);
	set_bit(PARAM_BYRP_BYR, test_ctx.frame.pmap);
	set_bit(PARAM_BYRP_BYR_PROCESSED, test_ctx.frame.pmap);
	set_bit(PARAM_BYRP_STRIPE_INPUT, test_ctx.frame.pmap);

	param_region->byrp.dma_input.cmd = DMA_OUTPUT_COMMAND_ENABLE;
	param_region->byrp.dma_input.format = DMA_INOUT_FORMAT_BAYER_PACKED;
	param_region->byrp.dma_input.bitwidth = DMA_INOUT_BIT_WIDTH_10BIT;
	param_region->byrp.dma_input.order = DMA_INOUT_ORDER_CrCb;
	param_region->byrp.dma_input.plane = DMA_INOUT_PLANE_1;
	param_region->byrp.dma_input.msb = 9;

	param_region->byrp.byr.cmd = DMA_OUTPUT_COMMAND_ENABLE;
	param_region->byrp.byr.bitwidth = DMA_INOUT_BIT_WIDTH_12BIT;
	param_region->byrp.byr.msb = 11;
}

static void __deinit_close(struct is_hw_ip *hw_ip, u32 instance, struct kunit *test)
{
	int ret;

	ret = CALL_HWIP_OPS(hw_ip, deinit, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_byrp_shot_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;

	set_bit(hw_ip->id, &hw_map);

	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	is_hw_byrp_s_debug_type(BYRP_DBG_DTP);

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	is_hw_byrp_c_debug_type(BYRP_DBG_DTP);

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_byrp_enable_kunit_test(struct kunit *test)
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
	set_utc_result(KUTC_BYRP_EN_DIS, UTC_ID_BYRP_EN_DIS, utc_flag);
}

static void pablo_hw_byrp_set_config_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 chain_id = 0;
	u32 instance = 0;
	u32 fcount = 0;
	struct is_byrp_config conf;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, set_config, chain_id, instance, fcount, &conf);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_byrp_dump_regs_kunit_test(struct kunit *test)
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

static void pablo_hw_byrp_set_regs_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 chain_id = 0;
	u32 instance = 0;
	u32 fcount = 0;

	ret = CALL_HWIP_OPS(hw_ip, set_regs, chain_id, instance, fcount, NULL, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_byrp_notify_timeout_kunit_test(struct kunit *test)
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

static void pablo_hw_byrp_restore_kunit_test(struct kunit *test)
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

static void pablo_hw_byrp_setfile_kunit_test(struct kunit *test)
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

static void pablo_hw_byrp_get_meta_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	ulong hw_map = 0;

	ret = CALL_HWIP_OPS(hw_ip, get_meta, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_byrp_set_param_kunit_test(struct kunit *test)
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

static void pablo_hw_byrp_frame_ndone_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	enum ShotErrorType type = IS_SHOT_UNKNOWN;

	ret = CALL_HWIP_OPS(hw_ip, frame_ndone, &test_ctx.frame, type);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_byrp_reset_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;

	hw_ip->ops = test_ctx.org_hw_ops;

	ret = CALL_HWIP_OPS(hw_ip, reset, instance);
	KUNIT_EXPECT_EQ(test, ret, -ENODEV);
}

static void pablo_hw_byrp_err_hdl_dma_output_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_hw_byrp *hw_byrp;
	struct param_dma_input *set_param;
	struct is_frame *frame = &test_ctx.frame;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);

	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	test_ctx.hardware_ops.dma_cfg = is_hardware_dma_cfg;
	hw_ip->hw_ops = &test_ctx.hardware_ops;
	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;

	frame->num_buffers = 1;

	/* TC0 : check when dma address is set */
	frame->dvaddr_buffer[0] = (dma_addr_t)test_ctx.test_addr;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	set_param = &hw_byrp->param_set[0].dma_input;
	KUNIT_EXPECT_EQ(test, set_param->cmd, DMA_OUTPUT_COMMAND_ENABLE);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC1 : check when dma address is zero */
	frame->dvaddr_buffer[0] = 0;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	set_param = &hw_byrp->param_set[0].dma_input;
	KUNIT_EXPECT_EQ(test, set_param->cmd, DMA_OUTPUT_COMMAND_DISABLE);
	UTC_UPDATE_FLAG(utc_flag, test);

	__deinit_close(hw_ip, 0, test);

	set_utc_result(KUTC_BYRP_DIS_DMA, UTC_ID_BYRP_DIS_DMA, utc_flag);
}

static void pablo_hw_byrp_s_binning_ratio_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	u32 binning_x, binning_y, g_binning_x, g_binning_y;
	u32 binning_ratio[] = {
		8000, /* 8192 - Binning 8 */
		4000, /* 4096 - Binning 4 */
		2000, /* 2048 - Binning 2 */
		1000, /* 1024 - No Binning */
	};
	int i;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);

	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	test_ctx.frame.shot->udm.frame_info.bns_binning[0] = 1000;
	test_ctx.frame.shot->udm.frame_info.bns_binning[1] = 1000;

	for (i = 0; i < ARRAY_SIZE(binning_ratio); i++) {
		test_ctx.frame.shot->udm.frame_info.sensor_binning[0] = binning_ratio[i];
		test_ctx.frame.shot->udm.frame_info.sensor_binning[1] = binning_ratio[i];

		ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
		KUNIT_EXPECT_EQ(test, ret, 0);
		UTC_UPDATE_FLAG(utc_flag, test);
		__g_binning_size(binning_ratio[i], &binning_x, &binning_y);
		byrp_hw_g_binning_size(hw_ip->pmio, &g_binning_x, &g_binning_y);
		KUNIT_EXPECT_EQ(test, g_binning_x, binning_x);
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_EQ(test, g_binning_y, binning_y);
		UTC_UPDATE_FLAG(utc_flag, test);
	}

	__deinit_close(hw_ip, 0, test);

	set_utc_result(KUTC_BYRP_BINNING_RATIO, UTC_ID_BYRP_BINNING_RATIO, utc_flag);
}

static void pablo_hw_byrp_check_perframe_kunit_test(struct kunit *test)
{
	int ret, i;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	u32 resolution[][2] = {
		{ 4000, 3000 },
		{ 2000, 1500 },
		{ 1000, 750 },
		{ 500, 375 },
	};
	u32 width, height;
	bool pmio_flag = pmio_cache_get_only(hw_ip->pmio);
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);

	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	pmio_cache_set_only(hw_ip->pmio, false);

	param_region->byrp.dma_input = test_dma_input;
	for (i = 0; i < ARRAY_SIZE(resolution); i++) {
		param_region->byrp.dma_input.width = resolution[i][0];
		param_region->byrp.dma_input.height = resolution[i][1];
		ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
		KUNIT_EXPECT_EQ(test, ret, 0);
		UTC_UPDATE_FLAG(utc_flag, test);
		byrp_hw_g_chain_size(hw_ip->pmio, COREX_DIRECT, &width, &height);
		KUNIT_EXPECT_EQ(test, width, resolution[i][0]);
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_EQ(test, height, resolution[i][1]);
		UTC_UPDATE_FLAG(utc_flag, test);
	}

	pmio_cache_set_only(hw_ip->pmio, pmio_flag);

	__deinit_close(hw_ip, 0, test);

	set_utc_result(KUTC_BYRP_PER_FRM_CTRL, UTC_ID_BYRP_PER_FRM_CTRL, utc_flag);
	set_utc_result(KUTC_BYRP_META_INF, UTC_ID_BYRP_META_INF, utc_flag);
}

static struct kunit_case pablo_hw_byrp_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_byrp_open_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_handle_interrupt_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_shot_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_enable_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_set_config_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_dump_regs_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_set_regs_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_notify_timeout_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_restore_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_setfile_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_get_meta_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_set_param_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_frame_ndone_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_reset_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_err_hdl_dma_output_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_s_binning_ratio_kunit_test),
	KUNIT_CASE(pablo_hw_byrp_check_perframe_kunit_test),
	{},
};

static void __setup_hw_ip(struct kunit *test)
{
	int ret;
	enum is_hardware_id hw_id = DEV_HW_BYRP;
	struct is_interface *itf = NULL;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_interface_ischain *itfc = &test_ctx.itfc;

	hw_ip->hardware = &test_ctx.hardware;

	ret = is_hw_byrp_probe(hw_ip, itf, itfc, hw_id, "BYRP");
	KUNIT_ASSERT_EQ(test, ret, 0);

	hw_ip->id = hw_id;
	snprintf(hw_ip->name, sizeof(hw_ip->name), "BYRP");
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
	test_ctx.hw_ops.wait_idle = __wait_idle_stub;
	hw_ip->ops = &test_ctx.hw_ops;
}

static int pablo_hw_byrp_kunit_test_init(struct kunit *test)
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

static void pablo_hw_byrp_kunit_test_exit(struct kunit *test)
{
	kunit_kfree(test, test_ctx.test_addr);
	memset(&test_ctx, 0, sizeof(test_ctx));
}

struct kunit_suite pablo_hw_byrp_kunit_test_suite = {
	.name = "pablo-hw-byrp-v2-kunit-test",
	.init = pablo_hw_byrp_kunit_test_init,
	.exit = pablo_hw_byrp_kunit_test_exit,
	.test_cases = pablo_hw_byrp_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_byrp_kunit_test_suite);

MODULE_LICENSE("GPL");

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
#include "pablo-hw-mtnr1.h"
#include "is-hw-api-mtnr1-v13.h"
#include "pablo-hw-debug.h"

static struct pablo_hw_mtnr1_kunit_test_ctx {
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
	struct mtnr_param	mtnr_param;
	struct is_region	region;
	void			*test_addr;
	struct is_hw_ip_ops	hw_ops;
	struct is_hw_ip_ops     *org_hw_ops;
	struct is_hardware_ops hardware_ops;
	struct pablo_hw_dbg_info *dbg_info;
	struct pablo_ictrl_csub *ictrl_orig;
} test_ctx;

/* Define the test cases. */

static void pablo_hw_mtnr1_open_kunit_test(struct kunit *test)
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
static void __hw_mtnr1_ictrl_init(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_hw_mtnr1 *hw_mtnr;

	hw_mtnr = (struct is_hw_mtnr1 *)hw_ip->priv_info;
	test_ctx.ictrl_orig = hw_mtnr->pcc->ictrl;
	hw_mtnr->pcc->ictrl = kunit_kzalloc(test, sizeof(struct pablo_ictrl_csub), 0);
	hw_mtnr->pcc->ictrl->base = kunit_kzalloc(test, 0x800, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, hw_mtnr->pcc->ictrl->base);
}

static void __hw_mtnr1_ictrl_deinit(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_hw_mtnr1 *hw_mtnr;

	hw_mtnr = (struct is_hw_mtnr1 *)hw_ip->priv_info;
	if (hw_mtnr->pcc->ictrl) {
		kunit_kfree(test, hw_mtnr->pcc->ictrl->base);
		kunit_kfree(test, hw_mtnr->pcc->ictrl);
		hw_mtnr->pcc->ictrl = test_ctx.ictrl_orig;
	}
}
#else
#define __hw_mtnr1_ictrl_init(test)   ((void)(test), 0)
#define __hw_mtnr1_ictrl_deinit(test) ((void)(test), 0)
#endif

static void pablo_hw_mtnr1_handle_interrupt_kunit_test(struct kunit *test)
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

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mtnr1_ictrl_init(test);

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

	__hw_mtnr1_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_utc_result(KUTC_MTNR_CHK_ERR_BIT, UTC_ID_MTNR_CHK_ERR_BIT, utc_flag);
}

static u32 __dma_cfg(char *name, struct is_hw_ip *hw_ip,
			struct is_frame *frame, int cur_idx, u32 num_buffers,
			u32 *cmd, u32 plane,
			dma_addr_t *dst_dva, dma_addr_t *src_dva)
{
	return *cmd;
}

static int __reset_stub(struct is_hw_ip *hw_ip, u32 instance)
{
	return 0;
}

static int __wait_idle_stub(struct is_hw_ip *hw_ip, u32 instance)
{
	return 0;
}

static bool __set_rta_regs(struct is_hw_ip *hw_ip, u32 instance, u32 set_id, bool skip,
			   struct is_frame *frame, void *buf)
{
	return true;
}

static void __open_init_setparam(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map,
				 struct kunit *test)
{
	int ret;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, init, instance, false, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(hw_ip->id, &hw_map);

	ret = CALL_HWIP_OPS(hw_ip, set_param, &test_ctx.region, test_ctx.frame.pmap, instance,
			    hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	test_ctx.frame.shot = &test_ctx.shot;
	test_ctx.frame.shot_ext = &test_ctx.shot_ext;
	test_ctx.frame.node_group = &test_ctx.shot_ext.node_group;
	test_ctx.frame.parameter = &test_ctx.parameter;
	hw_ip->region[instance] = &test_ctx.region;

	__hw_mtnr1_ictrl_init(test);

	ret = CALL_HWIP_OPS(hw_ip, enable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void __set_param_4_shot(struct is_param_region *param_region, struct is_mtnr1_config *config)
{
	param_region->mtnr.rdma_cur_l0.cmd = DMA_INPUT_COMMAND_ENABLE;
	param_region->mtnr.rdma_cur_l0.format = DMA_INOUT_FORMAT_Y;
	param_region->mtnr.rdma_cur_l0.bitwidth = DMA_INOUT_BIT_WIDTH_12BIT;
	param_region->mtnr.rdma_cur_l0.order = DMA_INOUT_ORDER_CrCb;
	param_region->mtnr.rdma_cur_l0.plane = DMA_INOUT_PLANE_1;
	param_region->mtnr.rdma_cur_l0.width = 320;
	param_region->mtnr.rdma_cur_l0.height = 240;
	param_region->mtnr.rdma_cur_l0.bitwidth = config->imgL1_bit;
	param_region->mtnr.rdma_cur_l0.msb = config->imgL1_bit - 1;

	param_region->mtnr.rdma_cur_l1.cmd = DMA_INPUT_COMMAND_ENABLE;
	param_region->mtnr.rdma_cur_l1.format = DMA_INOUT_FORMAT_YUV444;
	param_region->mtnr.rdma_cur_l1.bitwidth = DMA_INOUT_BIT_WIDTH_12BIT;
	param_region->mtnr.rdma_cur_l1.order = DMA_INOUT_ORDER_CrCb;
	param_region->mtnr.rdma_cur_l1.plane = DMA_INOUT_PLANE_3;
	param_region->mtnr.rdma_cur_l1.width = 160;
	param_region->mtnr.rdma_cur_l1.height = 120;
	param_region->mtnr.rdma_cur_l1.bitwidth = param_region->mtnr.rdma_cur_l0.bitwidth;
	param_region->mtnr.rdma_cur_l1.msb = param_region->mtnr.rdma_cur_l0.msb;

	param_region->mtnr.rdma_cur_l2.cmd = DMA_INPUT_COMMAND_ENABLE;
	param_region->mtnr.rdma_cur_l2.format = DMA_INOUT_FORMAT_YUV444;
	param_region->mtnr.rdma_cur_l2.bitwidth = DMA_INOUT_BIT_WIDTH_12BIT;
	param_region->mtnr.rdma_cur_l2.order = DMA_INOUT_ORDER_CrCb;
	param_region->mtnr.rdma_cur_l2.plane = DMA_INOUT_PLANE_3;
	param_region->mtnr.rdma_cur_l2.width = 80;
	param_region->mtnr.rdma_cur_l2.height = 60;
	param_region->mtnr.rdma_cur_l2.bitwidth = param_region->mtnr.rdma_cur_l0.bitwidth;
	param_region->mtnr.rdma_cur_l2.msb = param_region->mtnr.rdma_cur_l0.msb;

	param_region->mtnr.rdma_cur_l3.cmd = DMA_INPUT_COMMAND_ENABLE;
	param_region->mtnr.rdma_cur_l3.format = DMA_INOUT_FORMAT_YUV444;
	param_region->mtnr.rdma_cur_l3.bitwidth = DMA_INOUT_BIT_WIDTH_12BIT;
	param_region->mtnr.rdma_cur_l3.order = DMA_INOUT_ORDER_CrCb;
	param_region->mtnr.rdma_cur_l3.plane = DMA_INOUT_PLANE_3;
	param_region->mtnr.rdma_cur_l3.width = 40;
	param_region->mtnr.rdma_cur_l3.height = 30;
	param_region->mtnr.rdma_cur_l3.bitwidth = param_region->mtnr.rdma_cur_l0.bitwidth;
	param_region->mtnr.rdma_cur_l3.msb = param_region->mtnr.rdma_cur_l0.msb;

	param_region->mtnr.rdma_cur_l4.cmd = DMA_INPUT_COMMAND_ENABLE;
	param_region->mtnr.rdma_cur_l4.format = DMA_INOUT_FORMAT_YUV444;
	param_region->mtnr.rdma_cur_l4.bitwidth = DMA_INOUT_BIT_WIDTH_12BIT;
	param_region->mtnr.rdma_cur_l4.order = DMA_INOUT_ORDER_CrCb;
	param_region->mtnr.rdma_cur_l4.plane = DMA_INOUT_PLANE_3;
	param_region->mtnr.rdma_cur_l4.width = 20;
	param_region->mtnr.rdma_cur_l4.height = 16;
	param_region->mtnr.rdma_cur_l4.bitwidth = param_region->mtnr.rdma_cur_l0.bitwidth;
	param_region->mtnr.rdma_cur_l4.msb = param_region->mtnr.rdma_cur_l0.msb;

	param_region->mtnr.wdma_prev_l1.format = DMA_INOUT_FORMAT_Y;
	param_region->mtnr.wdma_prev_l1.bitwidth = DMA_INOUT_BIT_WIDTH_12BIT;
	param_region->mtnr.wdma_prev_l1.order = DMA_INOUT_ORDER_CrCb;
	param_region->mtnr.wdma_prev_l1.plane = DMA_INOUT_PLANE_1;
	param_region->mtnr.wdma_prev_l1.width = 160;
	param_region->mtnr.wdma_prev_l1.height = 120;
	param_region->mtnr.wdma_prev_l1.bitwidth = param_region->mtnr.rdma_cur_l0.bitwidth;
	param_region->mtnr.wdma_prev_l1.msb = param_region->mtnr.rdma_cur_l0.msb;

	param_region->mtnr.wdma_prev_l2.format = DMA_INOUT_FORMAT_Y;
	param_region->mtnr.wdma_prev_l2.bitwidth = DMA_INOUT_BIT_WIDTH_12BIT;
	param_region->mtnr.wdma_prev_l2.order = DMA_INOUT_ORDER_CrCb;
	param_region->mtnr.wdma_prev_l2.plane = DMA_INOUT_PLANE_1;
	param_region->mtnr.wdma_prev_l2.width = 80;
	param_region->mtnr.wdma_prev_l2.height = 60;
	param_region->mtnr.wdma_prev_l2.bitwidth = param_region->mtnr.rdma_cur_l0.bitwidth;
	param_region->mtnr.wdma_prev_l2.msb = param_region->mtnr.rdma_cur_l0.msb;

	param_region->mtnr.wdma_prev_l3.width = 40;
	param_region->mtnr.wdma_prev_l3.height = 30;
	param_region->mtnr.wdma_prev_l3.bitwidth = param_region->mtnr.rdma_cur_l0.bitwidth;
	param_region->mtnr.wdma_prev_l3.msb = param_region->mtnr.rdma_cur_l0.msb;

	param_region->mtnr.wdma_prev_l4.width = 20;
	param_region->mtnr.wdma_prev_l4.height = 16;
	param_region->mtnr.wdma_prev_l4.bitwidth = param_region->mtnr.rdma_cur_l0.bitwidth;
	param_region->mtnr.wdma_prev_l4.msb = param_region->mtnr.rdma_cur_l0.msb;

	set_bit(PARAM_MTNR_CIN_MTNR1_WGT, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_MSNR_L0, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_CUR_L0, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_CUR_L4, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_PREV_L0, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_PREV_L0_WGT, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_MV_GEOMATCH, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_SEG_L0, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_WDMA_PREV_L0, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_WDMA_PREV_L0_WGT, test_ctx.frame.pmap);

	set_bit(PARAM_MTNR_CIN_DLFE_WGT, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_MSNR_L1, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_MSNR_L2, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_MSNR_L3, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_MSNR_L4, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_MTNR0_WGT, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_DLFE_CUR, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_DLFE_PREV, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_CUR_L1, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_CUR_L2, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_CUR_L3, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_PREV_L1, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_PREV_L2, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_PREV_L3, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_PREV_L4, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_PREV_L1_WGT, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_SEG_L1, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_SEG_L2, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_SEG_L3, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_SEG_L4, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_WDMA_PREV_L1, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_WDMA_PREV_L2, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_WDMA_PREV_L3, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_WDMA_PREV_L4, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_WDMA_PREV_L1_WGT, test_ctx.frame.pmap);
}

static void __deinit_close(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map, struct kunit *test)
{
	int ret;

	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, deinit, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mtnr1_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_mtnr1_shot_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_hardware_ops hw_ops = {
		0,
	};
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_hw_mtnr1 *hw_mtnr1;
	struct is_mtnr1_config *config;
	struct mtnr_param_set *param_set;
	struct is_param_region *param_region = &test_ctx.parameter;
	enum is_hw_mtnr1_subdev buf_id;
	struct pablo_hw_dbg_info *dbg_info = test_ctx.dbg_info;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, instance, hw_map, test);

	hw_ops.dma_cfg = __dma_cfg;
	hw_ip->hw_ops = &hw_ops;

	hw_mtnr1 = (struct is_hw_mtnr1 *)hw_ip->priv_info;
	config = &hw_mtnr1->config[instance][MTNR1_MODE_NORMAL];
	config->mixerL1_en = 1;
	config->geomatchL1_en = 0;
	config->imgL1_bit = 12;
	__set_param_4_shot(param_region, config);

	dbg_info->en[MTNR1_DBG_DTP] = 1;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	dbg_info->en[MTNR1_DBG_DTP] = 0;

	dbg_info->en[MTNR1_DBG_TNR] = 1;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	config->mixerL1_mode = MTNR1_TNR_MODE_FIRST;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	config->mixerL1_mode = MTNR1_TNR_MODE_NORMAL;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	config->mixerL1_still_en = 1;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	for (buf_id = 0; buf_id < MTNR1_SD_END; buf_id++)
		set_bit(PABLO_SUBDEV_ALLOC, &hw_mtnr1->subdev[instance][buf_id].state);

	config->mixerL1_en = 0;
	param_set = &hw_mtnr1->param_set[instance];
	param_set->stripe_input.total_count = 2;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	dbg_info->en[MTNR1_DBG_TNR] = 0;

	__deinit_close(hw_ip, instance, hw_map, test);
}

static void pablo_hw_mtnr1_enable_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	ulong hw_map = 0;
	bool utc_flag = true;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mtnr1_ictrl_init(test);

	ret = CALL_HWIP_OPS(hw_ip, init, instance, false, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(hw_ip->id, &hw_map);

	is_set_debug_param(IS_DEBUG_PARAM_CRC_SEED, 55);

	ret = CALL_HWIP_OPS(hw_ip, enable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	is_set_debug_param(IS_DEBUG_PARAM_CRC_SEED, 0);

	ret = CALL_HWIP_OPS(hw_ip, enable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, deinit, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mtnr1_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_utc_result(KUTC_MTNR_EN_DIS, UTC_ID_MTNR_EN_DIS, utc_flag);
}

static void pablo_hw_mtnr1_set_config_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 chain_id = 0;
	u32 instance = 0;
	u32 fcount = 0;
	struct is_mtnr1_config conf;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, set_config, chain_id, instance, fcount, &conf);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_mtnr1_dump_regs_kunit_test(struct kunit *test)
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

static void pablo_hw_mtnr1_set_regs_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 chain_id = 0;
	u32 instance = 0;
	u32 fcount = 0;

	ret = CALL_HWIP_OPS(hw_ip, set_regs, chain_id, instance, fcount, NULL, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_mtnr1_notify_timeout_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;

	ret = CALL_HWIP_OPS(hw_ip, notify_timeout, instance);
	KUNIT_EXPECT_EQ(test, ret, -ENODEV);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mtnr1_ictrl_init(test);

	ret = CALL_HWIP_OPS(hw_ip, notify_timeout, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mtnr1_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_mtnr1_restore_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mtnr1_ictrl_init(test);

	ret = CALL_HWIP_OPS(hw_ip, restore, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mtnr1_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_mtnr1_setfile_kunit_test(struct kunit *test)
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

static void pablo_hw_mtnr1_get_meta_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	ulong hw_map = 0;

	ret = CALL_HWIP_OPS(hw_ip, get_meta, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_mtnr1_get_cap_meta_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	ulong hw_map = 0;

	ret = CALL_HWIP_OPS(hw_ip, get_cap_meta, hw_map, 0, 0, 0x100,
		(ulong)test_ctx.test_addr);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_mtnr1_set_param_kunit_test(struct kunit *test)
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

static void pablo_hw_mtnr1_frame_ndone_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	enum ShotErrorType type = IS_SHOT_UNKNOWN;

	ret = CALL_HWIP_OPS(hw_ip, frame_ndone, &test_ctx.frame, type);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_mtnr1_reset_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	struct is_hw_mtnr1 *hw;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	hw = (struct is_hw_mtnr1 *)hw_ip->priv_info;
	hw->pcc->ops = NULL;
	hw_ip->ops = test_ctx.org_hw_ops;
	ret = CALL_HWIP_OPS(hw_ip, reset, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_mtnr1_rdma_sbwc_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_hardware_ops hw_ops = {
		0,
	};
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_hw_mtnr1 *hw_mtnr1;
	struct is_mtnr1_config *config;
	struct is_param_region *param_region = &test_ctx.parameter;
	u32 comp_sbwc_en = 0;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, instance, hw_map, test);

	hw_ops.dma_cfg = __dma_cfg;
	hw_ip->hw_ops = &hw_ops;

	hw_mtnr1 = (struct is_hw_mtnr1 *)hw_ip->priv_info;
	config = &hw_mtnr1->config[instance][MTNR1_MODE_NORMAL];
	config->mixerL1_en = 1;
	config->geomatchL1_en = 0;
	config->imgL1_bit = 12;
	__set_param_4_shot(param_region, config);

	param_region->mtnr.rdma_cur_l1.sbwc_type = DMA_INPUT_SBWC_LOSSY_32B;
	param_region->mtnr.rdma_cur_l2.sbwc_type = DMA_INPUT_SBWC_LOSSY_32B;
	param_region->mtnr.rdma_cur_l3.sbwc_type = DMA_INPUT_SBWC_LOSSY_32B;
	param_region->mtnr.rdma_cur_l4.sbwc_type = DMA_INPUT_SBWC_LOSSY_32B;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	CALL_DMA_OPS(&hw_mtnr1->rdma[MTNR1_RDMA_CUR_L1_Y], dma_get_comp_sbwc_type, &comp_sbwc_en);
	KUNIT_EXPECT_EQ(test, comp_sbwc_en, DMA_INPUT_SBWC_LOSSY_32B);
	UTC_UPDATE_FLAG(utc_flag, test);
	CALL_DMA_OPS(&hw_mtnr1->rdma[MTNR1_RDMA_CUR_L1_U], dma_get_comp_sbwc_type, &comp_sbwc_en);
	KUNIT_EXPECT_EQ(test, comp_sbwc_en, DMA_INPUT_SBWC_LOSSY_32B);
	UTC_UPDATE_FLAG(utc_flag, test);
	CALL_DMA_OPS(&hw_mtnr1->rdma[MTNR1_RDMA_CUR_L1_V], dma_get_comp_sbwc_type, &comp_sbwc_en);
	KUNIT_EXPECT_EQ(test, comp_sbwc_en, DMA_INPUT_SBWC_LOSSY_32B);
	UTC_UPDATE_FLAG(utc_flag, test);

	__deinit_close(hw_ip, instance, hw_map, test);

	set_utc_result(KUTC_MTNR_SET_SBWC_CFG, UTC_ID_MTNR_SET_SBWC_CFG, utc_flag);
}

static void pablo_hw_mtnr1_itf_check_perframe_kunit_test(struct kunit *test)
{
	int ret, i;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_hardware_ops hw_ops = {
		0,
	};
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_hw_mtnr1 *hw_mtnr1;
	struct is_mtnr1_config *config;
	struct is_param_region *param_region = &test_ctx.parameter;
	u32 resolution[][10] = {
		{ 320, 240, 160, 120, 80, 60, 40, 30, 20, 16 },
		{ 640, 480, 320, 240, 160, 120, 80, 60, 40, 30 },
		{ 1280, 960, 640, 480, 320, 240, 160, 120, 80, 60 },
	};
	u32 width, height;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, instance, hw_map, test);

	hw_ops.dma_cfg = __dma_cfg;
	hw_ip->hw_ops = &hw_ops;

	hw_mtnr1 = (struct is_hw_mtnr1 *)hw_ip->priv_info;
	config = &hw_mtnr1->config[instance][MTNR1_MODE_NORMAL];
	config->mixerL1_en = 1;
	config->geomatchL1_en = 0;
	config->imgL1_bit = 12;
	__set_param_4_shot(param_region, config);

	for (i = 0; i < ARRAY_SIZE(resolution); i++) {
		param_region->mtnr.rdma_cur_l0.width = resolution[i][0];
		param_region->mtnr.rdma_cur_l0.height = resolution[i][1];
		param_region->mtnr.rdma_cur_l1.width = resolution[i][2];
		param_region->mtnr.rdma_cur_l1.height = resolution[i][3];
		param_region->mtnr.rdma_cur_l2.width = resolution[i][4];
		param_region->mtnr.rdma_cur_l2.height = resolution[i][5];
		param_region->mtnr.rdma_cur_l3.width = resolution[i][6];
		param_region->mtnr.rdma_cur_l3.height = resolution[i][7];
		param_region->mtnr.rdma_cur_l4.width = resolution[i][8];
		param_region->mtnr.rdma_cur_l4.height = resolution[i][9];
		param_region->mtnr.wdma_prev_l0.width = resolution[i][0];
		param_region->mtnr.wdma_prev_l0.height = resolution[i][1];

		ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
		KUNIT_EXPECT_EQ(test, ret, 0);
		UTC_UPDATE_FLAG(utc_flag, test);

		mtnr1_hw_g_input_size_l1(hw_ip->pmio, COREX_DIRECT, &width, &height);
		ret = (width == resolution[i][2]) && (height == resolution[i][3]);
		KUNIT_EXPECT_TRUE(test, ret);
		UTC_UPDATE_FLAG(utc_flag, test);
	}

	__deinit_close(hw_ip, instance, hw_map, test);

	set_utc_result(KUTC_MTNR_PER_FRM_CTRL, UTC_ID_MTNR_PER_FRM_CTRL, utc_flag);
	set_utc_result(KUTC_MTNR_META_INF, UTC_ID_MTNR_META_INF, utc_flag);
}

static void pablo_hw_mtnr1_itf_yuv_input_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_hardware_ops hw_ops = {
		0,
	};
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_hw_mtnr1 *hw_mtnr1;
	struct is_mtnr1_config *config;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct param_dma_input *in_param;
	struct param_dma_input *set_param;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, instance, hw_map, test);

	hw_ops.dma_cfg = __dma_cfg;
	hw_ip->hw_ops = &hw_ops;

	hw_mtnr1 = (struct is_hw_mtnr1 *)hw_ip->priv_info;
	config = &hw_mtnr1->config[instance][MTNR1_MODE_NORMAL];
	config->mixerL1_en = 1;
	config->geomatchL1_en = 0;
	config->imgL1_bit = 12;
	__set_param_4_shot(param_region, config);

	in_param = &param_region->mtnr.rdma_cur_l1;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	if (!ret) {
		set_param = &hw_mtnr1->param_set[instance].rdma_cur_l1;
		KUNIT_EXPECT_TRUE(test, (in_param->cmd == set_param->cmd));
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_TRUE(test, (in_param->format == set_param->format));
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_TRUE(test, (in_param->width == set_param->width));
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_TRUE(test, (in_param->height == set_param->height));
		UTC_UPDATE_FLAG(utc_flag, test);
	}

	__deinit_close(hw_ip, instance, hw_map, test);

	set_utc_result(KUTC_MTNR_INPUT_YUV, UTC_ID_MTNR_INPUT_YUV, utc_flag);
}

static void pablo_hw_mtnr1_itf_yuv_output_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_hardware_ops hw_ops = {
		0,
	};
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_hw_mtnr1 *hw_mtnr1;
	struct is_mtnr1_config *config;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct param_dma_output *out_param;
	struct param_dma_output *set_param;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, instance, hw_map, test);

	hw_ops.dma_cfg = __dma_cfg;
	hw_ip->hw_ops = &hw_ops;

	hw_mtnr1 = (struct is_hw_mtnr1 *)hw_ip->priv_info;
	config = &hw_mtnr1->config[instance][MTNR1_MODE_NORMAL];
	config->mixerL1_en = 1;
	config->geomatchL1_en = 0;
	config->imgL1_bit = 12;
	__set_param_4_shot(param_region, config);

	out_param = &param_region->mtnr.wdma_prev_l1;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	if (!ret) {
		set_param = &hw_mtnr1->param_set[instance].wdma_prev_l1;
		KUNIT_EXPECT_TRUE(test, (out_param->cmd == set_param->cmd));
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_TRUE(test, (out_param->format == set_param->format));
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_TRUE(test, (out_param->width == set_param->width));
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_TRUE(test, (out_param->height == set_param->height));
		UTC_UPDATE_FLAG(utc_flag, test);
	}

	__deinit_close(hw_ip, instance, hw_map, test);

	set_utc_result(KUTC_MTNR_OUTPUT_YUV, UTC_ID_MTNR_OUTPUT_YUV, utc_flag);
}

static void pablo_hw_mtnr1_err_hdl_dma_output_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	ulong hw_map = 0;
	struct is_hw_mtnr1 *hw_mtnr1;
	struct is_mtnr1_config *config;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct param_dma_input *set_param;
	struct is_frame *frame = &test_ctx.frame;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	__open_init_setparam(hw_ip, 0, hw_map, test);

	hw_mtnr1 = (struct is_hw_mtnr1 *)hw_ip->priv_info;
	config = &hw_mtnr1->config[0][MTNR1_MODE_NORMAL];
	config->mixerL1_en = 1;
	config->geomatchL1_en = 0;
	config->imgL1_bit = 12;
	__set_param_4_shot(param_region, config);

	param_region->mtnr.rdma_cur_l0.cmd = DMA_OUTPUT_COMMAND_ENABLE;
	test_ctx.hardware_ops.dma_cfg = is_hardware_dma_cfg;
	hw_ip->hw_ops = &test_ctx.hardware_ops;

	frame->num_buffers = 1;

	/* TC0 : check when dma address is set */
	frame->dva_mtnr1_out_cur_l1_yuv[0] = (dma_addr_t)test_ctx.test_addr;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	set_param = &hw_mtnr1->param_set[0].rdma_cur_l1;
	KUNIT_EXPECT_EQ(test, set_param->cmd, DMA_OUTPUT_COMMAND_ENABLE);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC1 : check when dma address is zero */
	frame->dva_mtnr1_out_cur_l1_yuv[0] = 0;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	set_param = &hw_mtnr1->param_set[0].rdma_cur_l1;
	KUNIT_EXPECT_EQ(test, set_param->cmd, DMA_OUTPUT_COMMAND_DISABLE);
	UTC_UPDATE_FLAG(utc_flag, test);

	__deinit_close(hw_ip, 0, hw_map, test);

	set_utc_result(KUTC_MTNR_DIS_DMA, UTC_ID_MTNR_DIS_DMA, utc_flag);
}

static void pablo_hw_mtnr1_s_bypass_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	struct is_hardware_ops hw_ops = {
		0,
	};
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_hw_mtnr1 *hw_mtnr1;
	struct is_mtnr1_config *config;
	struct is_param_region *param_region = &test_ctx.parameter;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, instance, hw_map, test);

	hw_ops.dma_cfg = __dma_cfg;
	hw_ip->hw_ops = &hw_ops;

	hw_mtnr1 = (struct is_hw_mtnr1 *)hw_ip->priv_info;
	config = &hw_mtnr1->config[instance][MTNR1_MODE_NORMAL];
	config->geomatchL1_en = 0;
	config->imgL1_bit = 12;
	config->mixerL1_en = 1;
	__set_param_4_shot(param_region, config);

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC0 : crop_wgt_otf is bypassed */
	KUNIT_EXPECT_EQ(test, mtnr1_hw_g_crop_wgt_otf(hw_ip->pmio), 1);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC1 : crop_dma is bypassed */
	KUNIT_EXPECT_EQ(test, mtnr1_hw_g_crop_clean_img_dma(hw_ip->pmio), 1);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC2 : crop_wgt is bypassed */
	KUNIT_EXPECT_EQ(test, mtnr1_hw_g_crop_wgt_dma(hw_ip->pmio), 1);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MTNR_BYPASS, UTC_ID_MTNR_BYPASS, utc_flag);

	__deinit_close(hw_ip, instance, hw_map, test);
}

#if IS_ENABLED(ENABLE_RECURSIVE_NR)
static void pablo_hw_mtnr1_recursive_nr_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_hardware_ops hw_ops = { 0, };
	u32 instance = 0;
	ulong hw_map = 0;
	struct is_hw_mtnr1 *hw_mtnr1;
	struct is_mtnr1_config *config;
	struct is_param_region *param_region;
	enum is_hw_mtnr1_subdev buf_id;
	struct pablo_internal_subdev *sd;
	struct pablo_hw_dbg_info *dbg_info = test_ctx.dbg_info;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mtnr1_ictrl_init(test);

	ret = CALL_HWIP_OPS(hw_ip, init, instance, false, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(hw_ip->id, &hw_map);

	ret = CALL_HWIP_OPS(hw_ip, enable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, set_param, &test_ctx.region, test_ctx.frame.pmap, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	test_ctx.frame.shot = &test_ctx.shot;
	test_ctx.frame.shot_ext = &test_ctx.shot_ext;
	test_ctx.frame.node_group = &test_ctx.shot_ext.node_group;
	test_ctx.frame.parameter = &test_ctx.parameter;
	hw_ops.dma_cfg = __dma_cfg;
	hw_ip->hw_ops = &hw_ops;
	hw_ip->region[instance] = &test_ctx.region;

	hw_mtnr1 = (struct is_hw_mtnr1 *)hw_ip->priv_info;
	config = &hw_mtnr1->config[instance][MTNR1_MODE_NORMAL];
	config->mixerL1_en = 1;
	config->geomatchL1_en = 0;
	config->imgL1_bit = 12;
	param_region = &test_ctx.parameter;
	param_region->mtnr.rdma_cur_l0.cmd = DMA_INPUT_COMMAND_ENABLE;
	param_region->mtnr.rdma_cur_l0.width = 320;
	param_region->mtnr.rdma_cur_l0.height = 240;
	param_region->mtnr.rdma_cur_l0.bitwidth = config->imgL1_bit;
	param_region->mtnr.rdma_cur_l0.msb = config->imgL1_bit - 1;
	param_region->mtnr.rdma_cur_l1.cmd = DMA_INPUT_COMMAND_ENABLE;
	param_region->mtnr.rdma_cur_l1.width = 160;
	param_region->mtnr.rdma_cur_l1.height = 120;
	param_region->mtnr.rdma_cur_l1.bitwidth = param_region->mtnr.rdma_cur_l0.bitwidth;
	param_region->mtnr.rdma_cur_l1.msb = param_region->mtnr.rdma_cur_l0.msb;
	param_region->mtnr.rdma_cur_l2.cmd = DMA_INPUT_COMMAND_ENABLE;
	param_region->mtnr.rdma_cur_l2.width = 80;
	param_region->mtnr.rdma_cur_l2.height = 60;
	param_region->mtnr.rdma_cur_l2.bitwidth = param_region->mtnr.rdma_cur_l0.bitwidth;
	param_region->mtnr.rdma_cur_l2.msb = param_region->mtnr.rdma_cur_l0.msb;
	param_region->mtnr.rdma_cur_l3.cmd = DMA_INPUT_COMMAND_ENABLE;
	param_region->mtnr.rdma_cur_l3.width = 40;
	param_region->mtnr.rdma_cur_l3.height = 30;
	param_region->mtnr.rdma_cur_l3.bitwidth = param_region->mtnr.rdma_cur_l0.bitwidth;
	param_region->mtnr.rdma_cur_l3.msb = param_region->mtnr.rdma_cur_l0.msb;
	param_region->mtnr.rdma_cur_l4.cmd = DMA_INPUT_COMMAND_ENABLE;
	param_region->mtnr.rdma_cur_l4.width = 20;
	param_region->mtnr.rdma_cur_l4.height = 16;
	param_region->mtnr.rdma_cur_l4.bitwidth = param_region->mtnr.rdma_cur_l0.bitwidth;
	param_region->mtnr.rdma_cur_l4.msb = param_region->mtnr.rdma_cur_l0.msb;
	param_region->mtnr.wdma_prev_l1.width = 320;
	param_region->mtnr.wdma_prev_l1.height = 240;
	param_region->mtnr.wdma_prev_l1.bitwidth = param_region->mtnr.rdma_cur_l0.bitwidth;
	param_region->mtnr.wdma_prev_l1.msb = param_region->mtnr.rdma_cur_l0.msb;

	set_bit(PARAM_MTNR_CIN_MTNR1_WGT, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_MSNR_L0, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_CUR_L0, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_CUR_L4, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_PREV_L0, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_PREV_L0_WGT, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_MV_GEOMATCH, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_SEG_L0, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_WDMA_PREV_L0, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_WDMA_PREV_L0_WGT, test_ctx.frame.pmap);

	set_bit(PARAM_MTNR_CIN_DLFE_WGT, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_MSNR_L1, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_MSNR_L2, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_MSNR_L3, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_MSNR_L4, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_MTNR0_WGT, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_DLFE_CUR, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_COUT_DLFE_PREV, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_CUR_L1, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_CUR_L2, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_CUR_L3, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_PREV_L1, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_PREV_L2, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_PREV_L3, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_PREV_L4, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_PREV_L1_WGT, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_SEG_L1, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_SEG_L2, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_SEG_L3, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_RDMA_SEG_L4, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_WDMA_PREV_L1, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_WDMA_PREV_L2, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_WDMA_PREV_L3, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_WDMA_PREV_L4, test_ctx.frame.pmap);
	set_bit(PARAM_MTNR_WDMA_PREV_L1_WGT, test_ctx.frame.pmap);

	dbg_info->en[MTNR1_DBG_TNR] = 1;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	config->mixerL1_mode = MTNR1_TNR_MODE_FIRST;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	config->mixerL1_mode = MTNR1_TNR_MODE_NORMAL;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* 2NR buffers are not yet allocated */
	for (buf_id = MTNR1_SD_IN_L1_YUV_2NR; buf_id < MTNR1_SD_MAX; buf_id++) {
		sd = &hw_mtnr1->subdev[instance][buf_id];

		KUNIT_EXPECT_EQ(test, test_bit(PABLO_SUBDEV_ALLOC, &sd->state), 0);
	}

	/* 2nr test */
	test_ctx.frame.node_group->leader.recursiveNrType = NODE_RECURSIVE_NR_TYPE_2ND;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* 2NR buffers are allocated */
	for (buf_id = MTNR1_SD_IN_L1_YUV_2NR; buf_id < MTNR1_SD_MAX; buf_id++) {
		sd = &hw_mtnr1->subdev[instance][buf_id];

		KUNIT_EXPECT_EQ(test, test_bit(PABLO_SUBDEV_ALLOC, &sd->state), 1);
	}

	test_ctx.frame.node_group->leader.iterationType = NODE_ITERATION_TYPE_NONE;
	config->mixerL1_mode = MTNR1_TNR_MODE_FIRST;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* 2NR buffers are not yet freed */
	for (buf_id = MTNR1_SD_IN_L1_YUV_2NR; buf_id < MTNR1_SD_MAX; buf_id++) {
		sd = &hw_mtnr1->subdev[instance][buf_id];

		KUNIT_EXPECT_EQ(test, test_bit(PABLO_SUBDEV_ALLOC, &sd->state), 1);
	}

	config->mixerL1_mode = MTNR1_TNR_MODE_NORMAL;
	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* 2NR buffers will not free until disable */
	for (buf_id = MTNR1_SD_IN_L1_YUV_2NR; buf_id < MTNR1_SD_MAX; buf_id++) {
		sd = &hw_mtnr1->subdev[instance][buf_id];

		KUNIT_EXPECT_EQ(test, test_bit(PABLO_SUBDEV_ALLOC, &sd->state), 1);
	}

	dbg_info->en[MTNR1_DBG_TNR] = 0;

	ret = CALL_HWIP_OPS(hw_ip, disable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* 2NR buffers freed at disable */
	for (buf_id = MTNR1_SD_IN_L1_YUV_2NR; buf_id < MTNR1_SD_MAX; buf_id++) {
		sd = &hw_mtnr1->subdev[instance][buf_id];

		KUNIT_EXPECT_EQ(test, test_bit(PABLO_SUBDEV_ALLOC, &sd->state), 0);
	}

	ret = CALL_HWIP_OPS(hw_ip, deinit, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mtnr1_ictrl_init(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}
#endif

static struct kunit_case pablo_hw_mtnr1_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_mtnr1_open_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_handle_interrupt_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_shot_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_enable_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_set_config_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_dump_regs_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_set_regs_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_notify_timeout_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_restore_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_setfile_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_get_meta_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_get_cap_meta_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_set_param_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_frame_ndone_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_reset_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_rdma_sbwc_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_itf_check_perframe_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_itf_yuv_input_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_itf_yuv_output_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_err_hdl_dma_output_kunit_test),
	KUNIT_CASE(pablo_hw_mtnr1_s_bypass_kunit_test),
#if IS_ENABLED(ENABLE_RECURSIVE_NR)
	KUNIT_CASE(pablo_hw_mtnr1_recursive_nr_kunit_test),
#endif
	{},
};

static void __setup_hw_ip(struct kunit *test)
{
	int ret;
	enum is_hardware_id hw_id = DEV_HW_MTNR1;
	struct is_interface *itf = NULL;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_hw_ip *org_hw_ip;
	struct is_interface_ischain *itfc = &test_ctx.itfc;

	hw_ip->hardware = &test_ctx.hardware;

	org_hw_ip = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_ip, DEV_HW_MTNR1);
	KUNIT_ASSERT_NOT_NULL(test, org_hw_ip);

	hw_ip->regs_start[REG_SETA] = org_hw_ip->regs_start[REG_SETA];

	ret = pablo_hw_mtnr1_probe(hw_ip, itf, itfc, hw_id, "MTNR1");
	KUNIT_ASSERT_EQ(test, ret, 0);

	hw_ip->id = hw_id;
	snprintf(hw_ip->name, sizeof(hw_ip->name), "MTNR1");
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
	test_ctx.dbg_info = get_mtnr1_dbg_info();
	hw_ip->ops = &test_ctx.hw_ops;
}

static int pablo_hw_mtnr1_kunit_test_init(struct kunit *test)
{
	int ret;

	test_ctx.hardware = is_get_is_core()->hardware;

	test_ctx.test_addr = kunit_kzalloc(test, 0x8000, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_ctx.test_addr);

	test_ctx.hw_ip.regs[REG_SETA] = test_ctx.test_addr;

	ret = is_mem_init(&test_ctx.mem, is_get_is_core()->pdev);
	KUNIT_ASSERT_EQ(test, ret, 0);

	ret = pablo_hw_chain_info_probe(&test_ctx.hardware);
	KUNIT_ASSERT_EQ(test, ret, 0);

	__setup_hw_ip(test);

	return 0;
}

static void pablo_hw_mtnr1_kunit_test_exit(struct kunit *test)
{
	kunit_kfree(test, test_ctx.test_addr);

	memset(&test_ctx, 0, sizeof(test_ctx));
}

struct kunit_suite pablo_hw_mtnr1_kunit_test_suite = {
	.name = "pablo-hw-mtnr1-kunit-test",
	.init = pablo_hw_mtnr1_kunit_test_init,
	.exit = pablo_hw_mtnr1_kunit_test_exit,
	.test_cases = pablo_hw_mtnr1_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_mtnr1_kunit_test_suite);

MODULE_LICENSE("GPL");

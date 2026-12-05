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
#include <linux/videodev2_exynos_media.h>

#include "pablo-kunit-test.h"
#include "is-hw-ip.h"
#include "pablo-hw-mcsc-v5.h"
#include "pablo-hw-api-mcsc-v5.h"
#include "is-hw-control.h"
#if IS_ENABLED(CONFIG_PABLO_V13_0_0)
#include "sfr/pablo-sfr-mcsc-v13_0.h"
#elif IS_ENABLED(CONFIG_PABLO_V14_0_0)
#include "sfr/pablo-sfr-mcsc-v14_0.h"
#elif IS_ENABLED(CONFIG_PABLO_V15_0_0)
#include "sfr/pablo-sfr-mcsc-v15_0.h"
#endif
#include "hardware/sfr/is-sfr-common-dma-v2.h"
#include "pablo-hw-debug.h"

#define MCSC_GET_V(reg_val, F) is_hw_get_field_value(reg_val, &dma_fields[F])

extern u32 is_hardware_dma_cfg(char *name, struct is_hw_ip *hw_ip,
			struct is_frame *frame, int cur_idx, u32 num_buffers,
			u32 *cmd, u32 plane,
			dma_addr_t *dst_dva, dma_addr_t *src_dva);

struct pablo_hw_mcsc_kunit_test_ctx {
	struct is_hw_ip		hw_ip;
	struct is_hardware	hardware;
	struct is_interface_ischain	itfc;
	struct is_framemgr	framemgr;
	struct is_frame		frame;
	struct camera2_shot_ext	shot_ext;
	struct is_param_region	parameter;
	struct is_mem		mem;
	struct is_region	region;
	void			*test_addr;
	struct is_hardware_ops hw_ops;
	struct is_mcsc_config 	mcsc_config;
	struct is_hw_ip_ops	ip_ops;
	struct is_hw_ip_ops     *org_ip_ops;
	struct pablo_ictrl_csub *ictrl_orig;
} test_ctx;

static struct param_mcs_input test_yuv_cap_input = {
	.width = 4000,
	.height = 3000,
	.dma_cmd = DMA_INPUT_COMMAND_DISABLE,
	.otf_cmd = OTF_INPUT_COMMAND_ENABLE,
};

static struct param_mcs_input test_yuv_cap_input2 = {
	.width = 8192,
	.height = 15600,
	.dma_cmd = DMA_INPUT_COMMAND_DISABLE,
	.otf_cmd = OTF_INPUT_COMMAND_ENABLE,
};

static struct param_mcs_output test_yuv_scale_dn_output = {
	.dma_cmd = DMA_OUTPUT_COMMAND_ENABLE,
	.cmd = 2,
	.width = 320,
	.height = 240,
	.dma_format = DMA_INOUT_FORMAT_YUV420,
	.dma_bitwidth = DMA_INOUT_BIT_WIDTH_8BIT,
	.plane = DMA_INOUT_PLANE_2,
	.dma_order = DMA_INOUT_ORDER_CrCb,
	.crop_offset_x = 0,
	.crop_offset_y = 0,
	.crop_width = 4000,
	.crop_height = 3000,
};

static struct param_mcs_output test_yuv_scale_dn_output2 = {
	.dma_cmd = DMA_OUTPUT_COMMAND_ENABLE,
	.cmd = 2,
	.width = 320,
	.height = 240,
	.dma_format = DMA_INOUT_FORMAT_YUV420,
	.dma_bitwidth = DMA_INOUT_BIT_WIDTH_8BIT,
	.plane = DMA_INOUT_PLANE_2,
	.dma_order = DMA_INOUT_ORDER_CrCb,
	.crop_offset_x = 0,
	.crop_offset_y = 0,
	.crop_width = 4000,
	.crop_height = 3000,
};

static struct param_mcs_output test_zoom_output = {
	.dma_cmd = DMA_OUTPUT_COMMAND_ENABLE,
	.cmd = 2,
	.width = 4000,
	.height = 3000,
	.dma_format = DMA_INOUT_FORMAT_YUV420,
	.dma_bitwidth = DMA_INOUT_BIT_WIDTH_8BIT,
	.plane = DMA_INOUT_PLANE_2,
	.dma_order = DMA_INOUT_ORDER_CrCb,
	.crop_offset_x = 0,
	.crop_offset_y = 0,
	.crop_width = 4000,
	.crop_height = 3000,
	.full_input_width = 4000,
	.full_output_width = 4000,
};

static struct param_mcs_output test_yuv_up_output = {
	.dma_cmd = DMA_OUTPUT_COMMAND_ENABLE,
	.cmd = 2,
	.width = 4000,
	.height = 3000,
	.dma_format = DMA_INOUT_FORMAT_YUV420,
	.dma_bitwidth = DMA_INOUT_BIT_WIDTH_8BIT,
	.plane = DMA_INOUT_PLANE_2,
	.dma_order = DMA_INOUT_ORDER_CrCb,
	.crop_offset_x = 0,
	.crop_offset_y = 0,
	.crop_width = 320,
	.crop_height = 240,
	.full_input_width = 320,
	.full_output_width = 4000,
};

static struct param_mcs_output test_yuv_dn_output = {
	.otf_cmd = OTF_INPUT_COMMAND_DISABLE,
	.dma_cmd = DMA_OUTPUT_COMMAND_ENABLE,
	.dma_format = DMA_INOUT_FORMAT_YUV422,
	.dma_bitwidth = DMA_INOUT_BIT_WIDTH_8BIT,
	.dma_order = 1,
	.plane = 2,
	.crop_offset_x = 0,
	.crop_offset_y = 0,
	.crop_width = 4000,
	.crop_height = 3000,
	.width = 320,
	.height = 240,
	.dma_stride_y = 320,
	.dma_stride_c = 320,
	.cmd = 2,
	.full_input_width = 4000,
	.full_output_width = 320,
	.bitsperpixel = 2056,
};

/* Define the test cases. */

static void pablo_hw_mcsc_open_kunit_test(struct kunit *test)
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
static void __hw_mcsc_ictrl_init(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_mcsc *hw_mcsc;

	hw_mcsc = (struct pablo_hw_mcsc *)hw_ip->priv_info;
	test_ctx.ictrl_orig = hw_mcsc->pcc->ictrl;
	hw_mcsc->pcc->ictrl = kunit_kzalloc(test, sizeof(struct pablo_ictrl_csub), 0);
	hw_mcsc->pcc->ictrl->base = kunit_kzalloc(test, 0x800, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, hw_mcsc->pcc->ictrl->base);
}

static void __hw_mcsc_ictrl_deinit(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_mcsc *hw_mcsc;

	hw_mcsc = (struct pablo_hw_mcsc *)hw_ip->priv_info;
	if (hw_mcsc->pcc->ictrl) {
		kunit_kfree(test, hw_mcsc->pcc->ictrl->base);
		kunit_kfree(test, hw_mcsc->pcc->ictrl);
		hw_mcsc->pcc->ictrl = test_ctx.ictrl_orig;
	}
}
#else
#define __hw_mcsc_ictrl_init(test)   ((void)(test), 0)
#define __hw_mcsc_ictrl_deinit(test) ((void)(test), 0)
#endif

static void pablo_hw_mcsc_handle_interrupt_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	struct is_interface_ischain *itfc = &test_ctx.itfc;
	int hw_slot;

	hw_slot = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_slot_id, DEV_HW_MCSC0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler);

	/* not opened */
	ret = itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mcsc_ictrl_init(test);

	/* overflow recorvery */
	set_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);
	ret = itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);
	clear_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag);

	/* not run */
	ret = itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_bit(HW_RUN, &hw_ip->state);
	*(u32 *)(test_ctx.test_addr + 0x0800) = 0xFFFFFFFF;
	*(u32 *)(test_ctx.test_addr + 0x0804) = 0xFFFFFFFF;
	ret = itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler(0, hw_ip);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mcsc_ictrl_deinit(test);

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

static void pablo_hw_mcsc_yuv_range(struct is_hw_ip *hw_ip, ulong hw_map,
				    enum scaler_output_yuv_range type, struct is_frame *frame,
				    struct pablo_hw_mcsc *hw_mcsc,
				    struct is_param_region *param_region, struct kunit *test)
{
	int ret;
	u32 val;
	u32 y_ofs, y_gain, c_gain00, c_gain01, c_gain10, c_gain11;
	bool utc_flag = true;
	struct scaler_bchs_config *sc_bchs = &hw_mcsc->config.sc_bchs;

	y_ofs = sc_bchs->y_offset[type];
	y_gain = sc_bchs->y_gain[type];
	c_gain00 = sc_bchs->c_gain00[type];
	c_gain01 = sc_bchs->c_gain01[type];
	c_gain10 = sc_bchs->c_gain10[type];
	c_gain11 = sc_bchs->c_gain11[type];

	param_region->mcs.output[MCSC_OUTPUT0].yuv_range = type;

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	val = MCSC_GET_R(hw_ip->pmio, MCSC_R_YUV_POST_PC0_BCHS_BC);
	KUNIT_EXPECT_EQ(test, y_ofs, (val & 0xFFFF0000) >> 16);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, y_gain, (val & 0x0000FFFF));
	UTC_UPDATE_FLAG(utc_flag, test);

	val = MCSC_GET_R(hw_ip->pmio, MCSC_R_YUV_POST_PC0_BCHS_HS1);
	KUNIT_EXPECT_EQ(test, c_gain00, (val & 0x0000FFFF));
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, c_gain01, (val & 0xFFFF0000) >> 16);
	UTC_UPDATE_FLAG(utc_flag, test);

	val = MCSC_GET_R(hw_ip->pmio, MCSC_R_YUV_POST_PC0_BCHS_HS2);
	KUNIT_EXPECT_EQ(test, c_gain10, (val & 0x0000FFFF));
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, c_gain11, (val & 0xFFFF0000) >> 16);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MCSC_YUV_RANGE, UTC_ID_MCSC_YUV_RANGE, utc_flag);
}

static void pablo_hw_mcsc_bchs_clamp(struct is_hw_ip *hw_ip, ulong hw_map, struct is_frame *frame,
				     struct pablo_hw_mcsc *hw_mcsc,
				     struct is_param_region *param_region,
				     enum scaler_output_yuv_range type, struct kunit *test)
{
	int ret;
	int val_y, val_c;
	struct scaler_bchs_config *sc_bchs = &hw_mcsc->config.sc_bchs;
	bool utc_flag = true;

	param_region->mcs.output[MCSC_OUTPUT0].yuv_range = type;

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	val_y = MCSC_GET_R(hw_ip->pmio, MCSC_R_YUV_POST_PC0_BCHS_CLAMP_Y);
	val_c = MCSC_GET_R(hw_ip->pmio, MCSC_R_YUV_POST_PC0_BCHS_CLAMP_C);

	KUNIT_EXPECT_EQ(test, sc_bchs->y_max[type], (val_y & 0xFFFF0000) >> 16);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, sc_bchs->y_min[type], (val_y & 0x0000FFFF));
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, sc_bchs->c_max[type], (val_c & 0xFFFF0000) >> 16);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, sc_bchs->c_min[type], (val_c & 0x0000FFFF));
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MCSC_BCHS_CLAMP, UTC_ID_MCSC_BCHS_CLAMP, utc_flag);
}

static bool __hw_cmp_mcsc_dma(struct is_hw_ip *hw_ip, struct param_mcs_output *output)
{
	struct is_common_dma dma;
	unsigned int corex_offset;
	u32 reg_val, img_format;
	bool flag;

	pablo_hw_mcsc_adjust_output_img_fmt(output->dma_bitwidth, output->dma_format, output->plane,
		output->dma_order, &img_format, &flag);

	dma.base = hw_ip->pmio;
	dma.set_id = COREX_DIRECT;
	dma.reg_ofs = MCSC_R_YUV_WDMASC_W0_ENABLE;
	corex_offset = GET_COREX_OFFSET(dma.set_id);

	reg_val = PMIO_GET_R(
		dma.base, corex_offset + dma.reg_ofs + dma_regs[DMA_R_DATA_FORMAT].sfr_offset);

	flag = (MCSC_GET_V(reg_val, DMA_F_DATA_FORMAT_YUV) == img_format) &&
	       (MCSC_GET_V(reg_val, DMA_F_DATA_FORMAT_TYPE) == DMA_FMT_YUV);

	return flag;
}

static void pablo_hw_mcsc_check_perframe(struct is_hw_ip *hw_ip, ulong hw_map,
					 struct is_frame *frame,
					 struct is_param_region *param_region, struct kunit *test)
{
	int ret;
	struct param_mcs_input input = test_yuv_cap_input;
	struct param_mcs_output output = test_zoom_output;
	int zoom = 8;
	int i;
	u32 width, height;
	bool utc_flag = true;

	/* TC0 : change size */
	for (i = 1; i <= zoom; i *= 2) {
		input.width = test_yuv_cap_input.width / i;
		input.height = test_yuv_cap_input.height / i;
		output.crop_width = test_zoom_output.crop_width / i;
		output.crop_height = test_zoom_output.crop_height / i;
		output.full_input_width = test_zoom_output.full_input_width / i;
		param_region->mcs.input = input;
		param_region->mcs.output[MCSC_OUTPUT0] = output;
		ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
		KUNIT_EXPECT_EQ(test, ret, 0);
		UTC_UPDATE_FLAG(utc_flag, test);
		is_scaler_get_input_img_size(hw_ip->pmio, 0, &width, &height);
		KUNIT_EXPECT_EQ(test, input.width, width);
		UTC_UPDATE_FLAG(utc_flag, test);
		KUNIT_EXPECT_EQ(test, input.height, height);
		UTC_UPDATE_FLAG(utc_flag, test);
	}

	/* TC1 : change flip */
	param_region->mcs.input = test_yuv_cap_input;
	param_region->mcs.output[MCSC_OUTPUT0] = test_zoom_output;
	for (i = 1; i <= 3; i++) { /* 1: x-flip, 2:y-flip, 3:x-y-flip */
		param_region->mcs.output[MCSC_OUTPUT0].flip = i;
		ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
		KUNIT_EXPECT_EQ(test, ret, 0);
		UTC_UPDATE_FLAG(utc_flag, test);
		ret = is_scaler_get_flip_type(hw_ip->pmio);
		KUNIT_EXPECT_EQ(test, i, ret);
		UTC_UPDATE_FLAG(utc_flag, test);
	}

	/* TC2 : change format */
	param_region->mcs.output[MCSC_OUTPUT0].dma_format = DMA_INOUT_FORMAT_YUV422;
	param_region->mcs.output[MCSC_OUTPUT0].plane = DMA_INOUT_PLANE_1;
	param_region->mcs.output[MCSC_OUTPUT0].dma_order = DMA_INOUT_ORDER_CrYCbY;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	ret = __hw_cmp_mcsc_dma(hw_ip, &param_region->mcs.output[MCSC_OUTPUT0]);
	KUNIT_EXPECT_TRUE(test, ret);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MCSC_PER_FRM_CTRL, UTC_ID_MCSC_PER_FRM_CTRL, utc_flag);
}

static void __open_init_setparam(struct is_hw_ip *hw_ip, u32 instance, struct kunit *test)
{
	int ret;
	ulong hw_map = 0;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mcsc_ictrl_init(test);

	ret = CALL_HWIP_OPS(hw_ip, init, instance, false, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	test_ctx.frame.shot = &test_ctx.shot_ext.shot;
	test_ctx.frame.shot_ext = &test_ctx.shot_ext;
	test_ctx.frame.node_group = &test_ctx.shot_ext.node_group;
	test_ctx.frame.parameter = &test_ctx.parameter;
	test_ctx.hw_ip.region[instance] = &test_ctx.region;

	test_ctx.frame.sc0TargetAddress[0] = (dma_addr_t)test_ctx.test_addr;
	test_ctx.frame.sc1TargetAddress[0] = (dma_addr_t)test_ctx.test_addr;
	test_ctx.frame.sc2TargetAddress[0] = (dma_addr_t)test_ctx.test_addr;
	test_ctx.frame.sc3TargetAddress[0] = (dma_addr_t)test_ctx.test_addr;
	test_ctx.frame.sc4TargetAddress[0] = (dma_addr_t)test_ctx.test_addr;
	test_ctx.frame.sc5TargetAddress[0] = (dma_addr_t)test_ctx.test_addr;

	test_ctx.parameter.mcs.stripe_input.full_width = 320;

	set_bit(hw_ip->id, &hw_map);

	ret = CALL_HWIP_OPS(hw_ip, enable, instance, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void __set_param_4_shot(struct is_param_region *param_region)
{
	int i;

	set_bit(PARAM_MCS_INPUT, test_ctx.frame.pmap);
	set_bit(PARAM_MCS_OUTPUT0, test_ctx.frame.pmap);
	set_bit(PARAM_MCS_OUTPUT1, test_ctx.frame.pmap);
	set_bit(PARAM_MCS_OUTPUT2, test_ctx.frame.pmap);
	set_bit(PARAM_MCS_OUTPUT3, test_ctx.frame.pmap);
	set_bit(PARAM_MCS_OUTPUT4, test_ctx.frame.pmap);
	set_bit(PARAM_MCS_STRIPE_INPUT, test_ctx.frame.pmap);

	param_region->mcs.input.width = 320;
	param_region->mcs.input.height = 240;
	param_region->mcs.input.plane = DMA_INOUT_PLANE_2;
	param_region->mcs.input.stripe_in_start_pos_x = 0;
	param_region->mcs.input.stripe_in_end_pos_x = 320;
	param_region->mcs.input.stripe_roi_start_pos_x = 0;
	param_region->mcs.input.stripe_roi_end_pos_x = 320;

	/* output dma test */
	for (i = 0; i < MCSC_OUTPUT_MAX; i++) {
		param_region->mcs.output[i].width = 640;
		param_region->mcs.output[i].height = 480;
		param_region->mcs.output[i].dma_format = DMA_INOUT_FORMAT_YUV420;
		param_region->mcs.output[i].dma_bitwidth = DMA_INOUT_BIT_WIDTH_8BIT;
		param_region->mcs.output[i].plane = DMA_INOUT_PLANE_2;
		param_region->mcs.output[i].dma_order = DMA_INOUT_ORDER_CrCb;
		param_region->mcs.output[i].full_input_width = 640;
		param_region->mcs.output[i].full_output_width = 120;
		param_region->mcs.output[i].crop_offset_x = 0;
		param_region->mcs.output[i].crop_offset_y = 0;
		param_region->mcs.output[i].crop_width = 320;
		param_region->mcs.output[i].crop_height = 240;
	}

	param_region->mcs.output[MCSC_INPUT_HF].dma_cmd = DMA_OUTPUT_COMMAND_DISABLE;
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

	__hw_mcsc_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void __mcsc_basic_test(struct is_hw_ip *hw_ip, struct pablo_hw_mcsc *hw_mcsc,
			      struct is_frame *frame, ulong hw_map, struct kunit *test)
{
	int ret;

	hw_mcsc->rdma_max_cnt = 1;

	frame->num_buffers = 1;
	frame->dvaddr_buffer[0] = (dma_addr_t)test_ctx.test_addr;
	frame->dvaddr_buffer[1] = (dma_addr_t)test_ctx.test_addr;

	set_bit(0, &hw_mcsc->out_en);
	test_ctx.hw_ops.dma_cfg = is_hardware_dma_cfg;
	hw_ip->hw_ops = &test_ctx.hw_ops;

	hw_mcsc->cur_ni[SUBBLK_HF] = 2;

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_mcsc_shot_kunit_test(struct kunit *test)
{
	int ret, k;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_frame *frame = &test_ctx.frame;
	struct pablo_hw_mcsc *hw_mcsc;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	param_region->mcs.control.cmd = CONTROL_COMMAND_TEST;
	param_region->mcs.input.otf_cmd = OTF_INPUT_COMMAND_ENABLE;

	/* basic test */
	hw_mcsc = (struct pablo_hw_mcsc *)hw_ip->priv_info;
	__mcsc_basic_test(hw_ip, hw_mcsc, frame, hw_map, test);

	/* output dma test */
	for (k = 0; k < MCSC_OUTPUT_MAX; k++)
		param_region->mcs.output[k].dma_cmd = DMA_OUTPUT_COMMAND_ENABLE;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_mcsc_enable_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	ulong hw_map = 0;
	bool utc_flag = true;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mcsc_ictrl_init(test);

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

	__hw_mcsc_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	set_utc_result(KUTC_MCSC_EN_DIS, UTC_ID_MCSC_EN_DIS, utc_flag);
}

static void pablo_hw_mcsc_dump_regs_kunit_test(struct kunit *test)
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

static void pablo_hw_mcsc_notify_timeout_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mcsc_ictrl_init(test);

	ret = CALL_HWIP_OPS(hw_ip, notify_timeout, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mcsc_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_mcsc_restore_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mcsc_ictrl_init(test);

	ret = CALL_HWIP_OPS(hw_ip, restore, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	__hw_mcsc_ictrl_deinit(test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_mcsc_set_param_kunit_test(struct kunit *test)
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
	KUNIT_EXPECT_PTR_EQ(test, hw_ip->region[instance], &test_ctx.region);

	ret = CALL_HWIP_OPS(hw_ip, deinit, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_mcsc_frame_ndone_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	enum ShotErrorType type = IS_SHOT_UNKNOWN;

	ret = CALL_HWIP_OPS(hw_ip, frame_ndone, &test_ctx.frame, type);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_mcsc_set_ni_kunit_test(struct kunit *test)
{
	test_ctx.frame.shot = &test_ctx.shot_ext.shot;
	is_hw_mcsc_set_ni(&test_ctx.hardware, &test_ctx.frame, 0);
	KUNIT_EXPECT_EQ(test, test_ctx.hardware.ni_udm[0][0].currentFrameNoiseIndex,
		test_ctx.frame.shot->udm.ni.currentFrameNoiseIndex);
}

struct pablo_hw_mcsc_test_vector {
	int ret;
	u32 bitwidth, format, plane, order, img_format;
};

static struct pablo_hw_mcsc_test_vector adj_input[] = {
	/* 420 FORMAT */
	{0, 0, DMA_INOUT_FORMAT_YUV420, 2, DMA_INOUT_ORDER_CbCr, MCSC_YUV420_2P_UFIRST},
	{0, 0, DMA_INOUT_FORMAT_YUV420, 2, DMA_INOUT_ORDER_CrCb, MCSC_YUV420_2P_VFIRST},
	{-EINVAL, 0, DMA_INOUT_FORMAT_YUV420, 2, DMA_INOUT_ORDER_NO, 0},
	{0, 0, DMA_INOUT_FORMAT_YUV420, 3, DMA_INOUT_ORDER_NO, MCSC_YUV420_3P},
	{-EINVAL, 0, DMA_INOUT_FORMAT_YUV420, 1, DMA_INOUT_ORDER_NO, 0},
	/* 422 FORMAT */
	{0, 0, DMA_INOUT_FORMAT_YUV422, 1, DMA_INOUT_ORDER_CrYCbY, MCSC_YUV422_1P_VYUY},
	{0, 0, DMA_INOUT_FORMAT_YUV422, 1, DMA_INOUT_ORDER_CbYCrY, MCSC_YUV422_1P_UYVY},
	{0, 0, DMA_INOUT_FORMAT_YUV422, 1, DMA_INOUT_ORDER_YCrYCb, MCSC_YUV422_1P_YVYU},
	{0, 0, DMA_INOUT_FORMAT_YUV422, 1, DMA_INOUT_ORDER_YCbYCr, MCSC_YUV422_1P_YUYV},
	{-EINVAL, 0, DMA_INOUT_FORMAT_YUV422, 1, DMA_INOUT_ORDER_NO, 0},
	{0, 0, DMA_INOUT_FORMAT_YUV422, 2, DMA_INOUT_ORDER_CbCr, MCSC_YUV422_2P_UFIRST},
	{0, 0, DMA_INOUT_FORMAT_YUV422, 2, DMA_INOUT_ORDER_CrCb, MCSC_YUV422_2P_VFIRST},
	{-EINVAL, 0, DMA_INOUT_FORMAT_YUV422, 2, DMA_INOUT_ORDER_NO, 0},
	{0, 0, DMA_INOUT_FORMAT_YUV422, 3, DMA_INOUT_ORDER_NO, MCSC_YUV422_3P},
	{-EINVAL, 0, DMA_INOUT_FORMAT_YUV422, 0, DMA_INOUT_ORDER_NO, 0},
	/* Y FORMAT */
	{0, 0, DMA_INOUT_FORMAT_Y, 1, DMA_INOUT_ORDER_NO, MCSC_MONO_Y8},
	{-EINVAL, 0, DMA_INOUT_FORMAT_BAYER, 1, DMA_INOUT_ORDER_NO, 0},
};

static void pablo_hw_mcsc_adjust_input_img_fmt_kunit_test(struct kunit *test)
{
	int ret, k;
	u32 img_format;

	for (k = 0; k < sizeof(adj_input) / sizeof(struct pablo_hw_mcsc_test_vector); k++) {
		img_format = 0;
		ret = pablo_hw_mcsc_adjust_input_img_fmt(adj_input[k].format, adj_input[k].plane,
			adj_input[k].order, &img_format);
		KUNIT_EXPECT_EQ(test, ret, adj_input[k].ret);
		KUNIT_EXPECT_EQ(test, img_format, adj_input[k].img_format);
	}
}

static struct pablo_hw_mcsc_test_vector adj_output[] = {
	/* DMA_INOUT_BIT_WIDTH_8BIT */
	/* 420 FORMAT */
	{0, 8, DMA_INOUT_FORMAT_YUV420, 2, DMA_INOUT_ORDER_CbCr, MCSC_YUV420_2P_UFIRST},
	{0, 8, DMA_INOUT_FORMAT_YUV420, 2, DMA_INOUT_ORDER_CrCb, MCSC_YUV420_2P_VFIRST},
	{-EINVAL, 8, DMA_INOUT_FORMAT_YUV420, 2, DMA_INOUT_ORDER_NO, 0},
	{0, 8, DMA_INOUT_FORMAT_YUV420, 3, DMA_INOUT_ORDER_NO, MCSC_YUV420_3P},
	/* 422 FORMAT */
	{0, 8, DMA_INOUT_FORMAT_YUV422, 1, DMA_INOUT_ORDER_CrYCbY, MCSC_YUV422_1P_VYUY},
	{0, 8, DMA_INOUT_FORMAT_YUV422, 1, DMA_INOUT_ORDER_CbYCrY, MCSC_YUV422_1P_UYVY},
	{0, 8, DMA_INOUT_FORMAT_YUV422, 1, DMA_INOUT_ORDER_YCrYCb, MCSC_YUV422_1P_YVYU},
	{0, 8, DMA_INOUT_FORMAT_YUV422, 1, DMA_INOUT_ORDER_YCbYCr, MCSC_YUV422_1P_YUYV},
	{-EINVAL, 8, DMA_INOUT_FORMAT_YUV422, 1, DMA_INOUT_ORDER_NO, 0},
	{0, 8, DMA_INOUT_FORMAT_YUV422, 2, DMA_INOUT_ORDER_CbCr, MCSC_YUV422_2P_UFIRST},
	{0, 8, DMA_INOUT_FORMAT_YUV422, 2, DMA_INOUT_ORDER_CrCb, MCSC_YUV422_2P_VFIRST},
	{-EINVAL, 8, DMA_INOUT_FORMAT_YUV422, 2, DMA_INOUT_ORDER_NO, 0},
	{0, 8, DMA_INOUT_FORMAT_YUV422, 3, DMA_INOUT_ORDER_NO, MCSC_YUV422_3P},
	{-EINVAL, 8, DMA_INOUT_FORMAT_YUV422, 4, DMA_INOUT_ORDER_NO, 0},
	/* 444 FORMAT */
	{0, 8, DMA_INOUT_FORMAT_YUV444, 1, DMA_INOUT_ORDER_NO, MCSC_YUV444_1P},
	{0, 8, DMA_INOUT_FORMAT_YUV444, 3, DMA_INOUT_ORDER_NO, MCSC_YUV444_3P},
	{-EINVAL, 8, DMA_INOUT_FORMAT_YUV444, 4, DMA_INOUT_ORDER_NO, 0},
	/* Y FORMAT */
	{0, 8, DMA_INOUT_FORMAT_Y, 1, DMA_INOUT_ORDER_NO, MCSC_MONO_Y8},
	{-EINVAL, 8, DMA_INOUT_FORMAT_BAYER, 1, DMA_INOUT_ORDER_NO, 0},
	/* RGB FORMAT */
	{0, 8, DMA_INOUT_FORMAT_RGB, 1, DMA_INOUT_ORDER_NO, MCSC_RGB_RGBA8888},

	/* DMA_INOUT_BIT_WIDTH_10BIT */
	/* 420 FORMAT */
	{0, 10, DMA_INOUT_FORMAT_YUV420, 2, DMA_INOUT_ORDER_CbCr, MCSC_YUV420_2P_UFIRST_PACKED10},
	{0, 10, DMA_INOUT_FORMAT_YUV420, 2, DMA_INOUT_ORDER_CrCb, MCSC_YUV420_2P_VFIRST_PACKED10},
	{-EINVAL, 10, DMA_INOUT_FORMAT_YUV420, 2, DMA_INOUT_ORDER_NO, 0},
	{0, 10, DMA_INOUT_FORMAT_YUV420, 4, DMA_INOUT_ORDER_CbCr, MCSC_YUV420_2P_UFIRST_8P2},
	{0, 10, DMA_INOUT_FORMAT_YUV420, 4, DMA_INOUT_ORDER_CrCb, MCSC_YUV420_2P_VFIRST_8P2},
	{-EINVAL, 10, DMA_INOUT_FORMAT_YUV420, 4, DMA_INOUT_ORDER_NO, 0},
	{-EINVAL, 10, DMA_INOUT_FORMAT_YUV420, 0, DMA_INOUT_ORDER_NO, 0},
	/* 422 FORMAT */
	{0, 10, DMA_INOUT_FORMAT_YUV422, 2, DMA_INOUT_ORDER_CbCr, MCSC_YUV422_2P_UFIRST_PACKED10},
	{0, 10, DMA_INOUT_FORMAT_YUV422, 2, DMA_INOUT_ORDER_CrCb, MCSC_YUV422_2P_VFIRST_PACKED10},
	{-EINVAL, 10, DMA_INOUT_FORMAT_YUV422, 2, DMA_INOUT_ORDER_NO, 0},
	{0, 10, DMA_INOUT_FORMAT_YUV422, 4, DMA_INOUT_ORDER_CbCr, MCSC_YUV422_2P_UFIRST_8P2},
	{0, 10, DMA_INOUT_FORMAT_YUV422, 4, DMA_INOUT_ORDER_CrCb, MCSC_YUV422_2P_VFIRST_8P2},
	{-EINVAL, 10, DMA_INOUT_FORMAT_YUV422, 4, DMA_INOUT_ORDER_NO, 0},
	{-EINVAL, 10, DMA_INOUT_FORMAT_YUV422, 0, DMA_INOUT_ORDER_NO, 0},
	/* RGB FORMAT */
	{0, 10, DMA_INOUT_FORMAT_RGB, 1, DMA_INOUT_ORDER_RGBA, MCSC_RGB_RGBA1010102},
	{0, 10, DMA_INOUT_FORMAT_RGB, 1, DMA_INOUT_ORDER_ABGR, MCSC_RGB_ABGR1010102},
	{-EINVAL, 10, DMA_INOUT_FORMAT_RGB, 1, DMA_INOUT_ORDER_NO, 0},
	/* 444 FORMAT */
	{0, 10, DMA_INOUT_FORMAT_YUV444, 1, DMA_INOUT_ORDER_NO, MCSC_YUV444_1P_PACKED10},
	{0, 10, DMA_INOUT_FORMAT_YUV444, 3, DMA_INOUT_ORDER_NO, MCSC_YUV444_3P_PACKED10},
	{-EINVAL, 10, DMA_INOUT_FORMAT_YUV444, 4, DMA_INOUT_ORDER_NO, 0},
	{-EINVAL, 10, DMA_INOUT_FORMAT_BAYER, 1, DMA_INOUT_ORDER_NO, 0},

	/* DMA_INOUT_BIT_WIDTH_16BIT */
	/* 420 FORMAT */
	{0, 16, DMA_INOUT_FORMAT_YUV420, 2, DMA_INOUT_ORDER_CbCr, MCSC_YUV420_2P_UFIRST_P010},
	{0, 16, DMA_INOUT_FORMAT_YUV420, 2, DMA_INOUT_ORDER_CrCb, MCSC_YUV420_2P_VFIRST_P010},
	{-EINVAL, 16, DMA_INOUT_FORMAT_YUV420, 2, DMA_INOUT_ORDER_NO, 0},
	/* 422 FORMAT */
	{0, 16, DMA_INOUT_FORMAT_YUV422, 2, DMA_INOUT_ORDER_CbCr, MCSC_YUV422_2P_UFIRST_P210},
	{0, 16, DMA_INOUT_FORMAT_YUV422, 2, DMA_INOUT_ORDER_CrCb, MCSC_YUV422_2P_VFIRST_P210},
	{-EINVAL, 16, DMA_INOUT_FORMAT_YUV422, 2, DMA_INOUT_ORDER_NO, 0},
	/* 444 FORMAT */
	{0, 16, DMA_INOUT_FORMAT_YUV444, 1, DMA_INOUT_ORDER_NO, MCSC_YUV444_1P_UNPACKED},
	{0, 16, DMA_INOUT_FORMAT_YUV444, 3, DMA_INOUT_ORDER_NO, MCSC_YUV444_3P_UNPACKED},
	{-EINVAL, 16, DMA_INOUT_FORMAT_YUV444, 4, DMA_INOUT_ORDER_NO, 0},
	{-EINVAL, 16, DMA_INOUT_FORMAT_BAYER, 1, DMA_INOUT_ORDER_NO, 0},
	{-EINVAL, 32, DMA_INOUT_FORMAT_BAYER, 1, DMA_INOUT_ORDER_NO, 0},

	/* DMA_INOUT_BIT_WIDTH_32BIT */
	/* RGB FORMAT */
	{0, 32, DMA_INOUT_FORMAT_RGB, 1, DMA_INOUT_ORDER_ARGB, MCSC_RGB_ARGB8888},
	{0, 32, DMA_INOUT_FORMAT_RGB, 1, DMA_INOUT_ORDER_BGRA, MCSC_RGB_BGRA8888},
	{0, 32, DMA_INOUT_FORMAT_RGB, 1, DMA_INOUT_ORDER_RGBA, MCSC_RGB_RGBA8888},
	{0, 32, DMA_INOUT_FORMAT_RGB, 1, DMA_INOUT_ORDER_ABGR, MCSC_RGB_ABGR8888},
};

static void pablo_hw_mcsc_adjust_output_img_fmt_kunit_test(struct kunit *test)
{
	int ret, k;
	u32 img_format;
	bool conv420_flag;
	struct is_fmt *fmt_p010 = is_find_format(V4L2_PIX_FMT_NV12M_P010, 1);
	struct is_fmt *fmt_p210 = is_find_format(V4L2_PIX_FMT_NV16M_P210, 1);
	bool utc_flag010;
	bool utc_flag210;

	for (k = 0; k < sizeof(adj_output) / sizeof(struct pablo_hw_mcsc_test_vector); k++) {
		img_format = 0;
		ret = pablo_hw_mcsc_adjust_output_img_fmt(adj_output[k].bitwidth,
			adj_output[k].format, adj_output[k].plane,
			adj_output[k].order, &img_format, &conv420_flag);
		KUNIT_EXPECT_EQ(test, ret, adj_output[k].ret);
		KUNIT_EXPECT_EQ(test, img_format, adj_output[k].img_format);
		if (adj_output[k].bitwidth == fmt_p010->hw_bitwidth &&
			adj_output[k].format == fmt_p010->hw_format &&
			adj_output[k].plane == fmt_p010->num_planes - 1)
			if (!utc_flag010)
				utc_flag010 = true;

		if (adj_output[k].bitwidth == fmt_p210->hw_bitwidth &&
			adj_output[k].format == fmt_p210->hw_format &&
			adj_output[k].plane == fmt_p210->num_planes - 1)
			if (!utc_flag210)
				utc_flag210 = true;
	}
	set_utc_result(KUTC_MCSC_FMT_P010, UTC_ID_MCSC_FMT_P010, utc_flag010);
	set_utc_result(KUTC_MCSC_FMT_P210, UTC_ID_MCSC_FMT_P210, utc_flag210);
}

struct pablo_hw_mcsc_chk_test_vector {
	int ret;
	enum mcsc_io_type type;
	u32 format, bit_width, width, height;
};

static struct pablo_hw_mcsc_chk_test_vector chk_fmt[] = {
	{0, HW_MCSC_OTF_INPUT, 0, 0, 320, 0},
	{0, HW_MCSC_OTF_INPUT, 0, 0, 0, 240},
	{0, HW_MCSC_DMA_INPUT, OTF_INPUT_FORMAT_YUV422, 14, 320, 240},
	{0, HW_MCSC_DMA_INPUT, OTF_INPUT_FORMAT_BAYER, 14, 320, 240},
	{0, HW_MCSC_DMA_INPUT, OTF_INPUT_FORMAT_YUV422, 14, 320, 0},
	{0, HW_MCSC_DMA_INPUT, OTF_INPUT_FORMAT_YUV422, 14, 0, 240},
	{0, HW_MCSC_DMA_OUTPUT, OTF_INPUT_FORMAT_YUV422, 14, 320, 240},
	{0, HW_MCSC_DMA_OUTPUT, OTF_INPUT_FORMAT_BAYER, 14, 320, 240},
	{0, HW_MCSC_DMA_OUTPUT, OTF_INPUT_FORMAT_YUV422, 14, 320, 0},
	{0, HW_MCSC_DMA_OUTPUT, OTF_INPUT_FORMAT_YUV422, 14, 0, 240},
};

static void pablo_hw_mcsc_check_format_kunit_test(struct kunit *test)
{
	int ret, k;
	bool utc_flag = true;

	for (k = 0; k < sizeof(chk_fmt) / sizeof(struct pablo_hw_mcsc_chk_test_vector); k++) {
		ret = pablo_hw_mcsc_check_format(chk_fmt[k].type, chk_fmt[k].format,
			chk_fmt[k].bit_width, chk_fmt[k].width, chk_fmt[k].height);
		KUNIT_EXPECT_EQ(test, ret, -EINVAL);
		UTC_UPDATE_FLAG(utc_flag, test);
	}

	set_utc_result(KUTC_MCSC_FMT_ERR, UTC_ID_MCSC_FMT_ERR, utc_flag);
}

static void pablo_hw_mcsc_reset_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	u32 instance = 0;
	bool utc_flag = true;

	hw_ip->ops = test_ctx.org_ip_ops;

	ret = CALL_HWIP_OPS(hw_ip, open, instance);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, reset, instance);
	KUNIT_EXPECT_EQ(test, ret, -EBUSY);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = CALL_HWIP_OPS(hw_ip, close, instance);
	KUNIT_EXPECT_EQ(test, ret, -EBUSY);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MCSC_RST_TO, UTC_ID_MCSC_RST_TO, utc_flag);

	hw_ip->ops = &test_ctx.ip_ops;
}

static u32 __hw_cmp_mcsc_dma_en(struct pablo_mmio *base)
{
	struct is_common_dma dma;
	unsigned int corex_offset;
	u32 reg_val;

	dma.base = base;
	dma.set_id = COREX_DIRECT;
	dma.reg_ofs = MCSC_R_YUV_WDMASC_W0_ENABLE;
	corex_offset = GET_COREX_OFFSET(dma.set_id);

	reg_val = PMIO_GET_R(dma.base, corex_offset + dma.reg_ofs + dma_regs[DMA_R_EN].sfr_offset);

	return reg_val;
}

static void pablo_hw_mcsc_err_hdl_dma_output_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_frame *frame = &test_ctx.frame;
	struct pablo_hw_mcsc *hw_mcsc;
	u32 dma_val;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	param_region->mcs.control.cmd = CONTROL_COMMAND_TEST;
	param_region->mcs.input.otf_cmd = OTF_INPUT_COMMAND_ENABLE;

	hw_mcsc = (struct pablo_hw_mcsc *)hw_ip->priv_info;
	__mcsc_basic_test(hw_ip, hw_mcsc, frame, hw_map, test);

	/* TC : output dma test */
	param_region->mcs.output[MCSC_OUTPUT0].dma_cmd = DMA_OUTPUT_COMMAND_ENABLE;
	frame->sc0TargetAddress[0] = (dma_addr_t)test_ctx.test_addr;
	frame->sc0TargetAddress[1] = (dma_addr_t)test_ctx.test_addr;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	dma_val = __hw_cmp_mcsc_dma_en(hw_ip->pmio);
	KUNIT_EXPECT_EQ(test, dma_val, DMA_OUTPUT_COMMAND_ENABLE);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC : cmd is disabled when target address for output dma is zero */
	frame->sc0TargetAddress[MCSC_OUTPUT0] = 0;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	dma_val = __hw_cmp_mcsc_dma_en(hw_ip->pmio);
	KUNIT_EXPECT_EQ(test, dma_val, DMA_OUTPUT_COMMAND_DISABLE);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MCSC_DIS_DMA, UTC_ID_MCSC_DIS_DMA, utc_flag);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_mcsc_yuv_range_kunit_test(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_frame *frame = &test_ctx.frame;
	struct pablo_hw_mcsc *hw_mcsc;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	param_region->mcs.control.cmd = CONTROL_COMMAND_TEST;
	param_region->mcs.input.otf_cmd = OTF_INPUT_COMMAND_ENABLE;

	/* basic test */
	hw_mcsc = (struct pablo_hw_mcsc *)hw_ip->priv_info;
	__mcsc_basic_test(hw_ip, hw_mcsc, frame, hw_map, test);

	param_region->mcs.output[MCSC_OUTPUT0].dma_cmd = DMA_OUTPUT_COMMAND_ENABLE;

	/* TC : case SCALER_OUTPUT_YUV_RANGE_FULL */
	pablo_hw_mcsc_yuv_range(hw_ip, hw_map, SCALER_OUTPUT_YUV_RANGE_FULL, frame, hw_mcsc,
				param_region, test);
	/* TC : case SCALER_OUTPUT_YUV_RANGE_FULL */
	pablo_hw_mcsc_yuv_range(hw_ip, hw_map, SCALER_OUTPUT_YUV_RANGE_NARROW, frame, hw_mcsc,
				param_region, test);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_mcsc_post_s_bypass_kunit_test(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_frame *frame = &test_ctx.frame;
	struct pablo_hw_mcsc *hw_mcsc;
	int ret;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	param_region->mcs.control.cmd = CONTROL_COMMAND_TEST;

	/* basic test */
	hw_mcsc = (struct pablo_hw_mcsc *)hw_ip->priv_info;
	__mcsc_basic_test(hw_ip, hw_mcsc, frame, hw_map, test);

	param_region->mcs.input = test_yuv_cap_input;
	param_region->mcs.output[MCSC_OUTPUT0] = test_yuv_scale_dn_output;
	param_region->mcs.output[MCSC_OUTPUT0].dma_cmd = DMA_OUTPUT_COMMAND_ENABLE;

	/* TC : set post-scaler when it is scale down more than 1/4 */
	param_region->mcs.output[MCSC_OUTPUT0] = test_yuv_scale_dn_output;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	ret = is_scaler_get_post_pc_enable(hw_ip->pmio);
	KUNIT_EXPECT_TRUE(test, ret);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC : bypass post-scaler when it is scale down from 1 to 1/4 */
	param_region->mcs.output[MCSC_OUTPUT0].width = 1000;
	param_region->mcs.output[MCSC_OUTPUT0].height = 750;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	ret = is_scaler_get_post_pc_enable(hw_ip->pmio);
	KUNIT_EXPECT_TRUE(test, !ret);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MCSC_CHECK_POST_SC, UTC_ID_MCSC_CHECK_POST_SC, utc_flag);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_mcsc_check_conv420_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_frame *frame = &test_ctx.frame;
	struct pablo_hw_mcsc *hw_mcsc;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	param_region->mcs.control.cmd = CONTROL_COMMAND_TEST;
	param_region->mcs.input.otf_cmd = OTF_INPUT_COMMAND_ENABLE;

	/* basic test */
	hw_mcsc = (struct pablo_hw_mcsc *)hw_ip->priv_info;
	__mcsc_basic_test(hw_ip, hw_mcsc, frame, hw_map, test);

	param_region->mcs.output[MCSC_OUTPUT0].dma_cmd = DMA_OUTPUT_COMMAND_ENABLE;

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	ret = MCSC_GET_R(hw_ip->pmio, MCSC_R_YUV_POST_PC0_CONV420_CTRL);
	KUNIT_EXPECT_TRUE(test, ret);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MCSC_CONV420, UTC_ID_MCSC_CONV420, utc_flag);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_mcsc_bchs_clamp_kunit_test(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_frame *frame = &test_ctx.frame;
	struct pablo_hw_mcsc *hw_mcsc;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	param_region->mcs.control.cmd = CONTROL_COMMAND_TEST;
	param_region->mcs.input.otf_cmd = OTF_INPUT_COMMAND_ENABLE;

	/* basic test */
	hw_mcsc = (struct pablo_hw_mcsc *)hw_ip->priv_info;
	__mcsc_basic_test(hw_ip, hw_mcsc, frame, hw_map, test);

	param_region->mcs.output[MCSC_OUTPUT0].dma_cmd = DMA_OUTPUT_COMMAND_ENABLE;

	/* TC : case SCALER_OUTPUT_YUV_RANGE_FULL */
	pablo_hw_mcsc_bchs_clamp(hw_ip, hw_map, frame, hw_mcsc, param_region,
				 SCALER_OUTPUT_YUV_RANGE_FULL, test);

	/* TC : case SCALER_OUTPUT_YUV_RANGE_NARROW */
	pablo_hw_mcsc_bchs_clamp(hw_ip, hw_map, frame, hw_mcsc, param_region,
				 SCALER_OUTPUT_YUV_RANGE_NARROW, test);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_mcsc_max_resolution_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_frame *frame = &test_ctx.frame;
	struct pablo_hw_mcsc *hw_mcsc;
	u32 max_width = 8192;
	u32 max_height = 15600;
	u32 over_wdt = 2;
	u32 width, height;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	param_region->mcs.control.cmd = CONTROL_COMMAND_TEST;
	param_region->mcs.input.otf_cmd = OTF_INPUT_COMMAND_ENABLE;

	/* basic test */
	hw_mcsc = (struct pablo_hw_mcsc *)hw_ip->priv_info;
	__mcsc_basic_test(hw_ip, hw_mcsc, frame, hw_map, test);

	param_region->mcs.input = test_yuv_cap_input;
	param_region->mcs.output[MCSC_OUTPUT0] = test_yuv_scale_dn_output;

	/* TC0 : check with max width */
	param_region->mcs.input.width = max_width;
	param_region->mcs.input.height = max_height;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	is_scaler_get_input_img_size(hw_ip->pmio, 0, &width, &height);
	KUNIT_EXPECT_TRUE(test, param_region->mcs.input.width == width);
	UTC_UPDATE_FLAG(utc_flag, test);

	/* TC1 : check with max width exceeded */
	param_region->mcs.input.width = max_width + over_wdt;
	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);
	UTC_UPDATE_FLAG(utc_flag, test);
	is_scaler_get_input_img_size(hw_ip->pmio, 0, &width, &height);
	KUNIT_EXPECT_TRUE(test, (param_region->mcs.input.width - over_wdt) == width);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MCSC_MAX_WIDTH, UTC_ID_MCSC_MAX_WIDTH, utc_flag);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_mcsc_check_perframe_kunit_test(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_frame *frame = &test_ctx.frame;
	struct pablo_hw_mcsc *hw_mcsc;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	param_region->mcs.control.cmd = CONTROL_COMMAND_TEST;
	param_region->mcs.input.otf_cmd = OTF_INPUT_COMMAND_ENABLE;

	/* basic test */
	hw_mcsc = (struct pablo_hw_mcsc *)hw_ip->priv_info;
	__mcsc_basic_test(hw_ip, hw_mcsc, frame, hw_map, test);

	pablo_hw_mcsc_check_perframe(hw_ip, hw_map, frame, param_region, test);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_mcsc_interface_yuv_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_frame *frame = &test_ctx.frame;
	struct pablo_hw_mcsc *hw_mcsc;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	param_region->mcs.control.cmd = CONTROL_COMMAND_TEST;
	param_region->mcs.input.otf_cmd = OTF_INPUT_COMMAND_ENABLE;

	/* basic test */
	hw_mcsc = (struct pablo_hw_mcsc *)hw_ip->priv_info;
	__mcsc_basic_test(hw_ip, hw_mcsc, frame, hw_map, test);

	param_region->mcs.input.width = 1920;
	param_region->mcs.input.height = 1080;
	param_region->mcs.input.dma_cmd = DMA_INPUT_COMMAND_DISABLE;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);
	set_utc_result(KUTC_MCSC_M2M_YUVOUT, UTC_ID_MCSC_M2M_YUVOUT, utc_flag);

	ret = is_scaler_get_cinfifo_ctrl(hw_ip->pmio);
	KUNIT_EXPECT_TRUE(test, ret);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MCSC_OTF_YUVIN, UTC_ID_MCSC_OTF_YUVIN, utc_flag);

	__deinit_close(hw_ip, 0, test);
}

static void pablo_hw_mcsc_check_range_kunit_test(struct kunit *test)
{
	int ret;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_frame *frame = &test_ctx.frame;
	struct pablo_hw_mcsc *hw_mcsc;
	bool utc_flag = true;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	param_region->mcs.control.cmd = CONTROL_COMMAND_TEST;
	param_region->mcs.input.otf_cmd = OTF_INPUT_COMMAND_ENABLE;

	/* basic test */
	hw_mcsc = (struct pablo_hw_mcsc *)hw_ip->priv_info;
	__mcsc_basic_test(hw_ip, hw_mcsc, frame, hw_map, test);

	param_region->mcs.output[MCSC_OUTPUT0] = test_yuv_up_output;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	param_region->mcs.input = test_yuv_cap_input;
	param_region->mcs.output[MCSC_OUTPUT0] = test_yuv_dn_output;

	ret = CALL_HWIP_OPS(hw_ip, shot, &test_ctx.frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MCSC_ERR_SCALE, UTC_ID_MCSC_ERR_SCALE, utc_flag);

	__deinit_close(hw_ip, 0, test);
}

struct scale_ratio_test_case {
	int scale_ratio;
	int expected_poly_hratio;
	int expected_poly_vratio;
	int expected_post_hratio;
	int expected_post_vratio;
};

struct scale_ratio_test_case scale_ratio_table_v1[] = {
	{ 10, 4, 4, -1, -1 },
	{ 20, 4, 4, -1, -1 },
	{ 50, 4, 4, -1, -1 },
	{ 100, -1, -1, 16, 16 },
};

struct scale_ratio_test_case scale_ratio_table_v2_upper_size[] = {
	{ 5, 4, 4, -1, -1 },  { 10, -1, -1, 2, 2 },    { 20, 8, 8, -1, -1 },
	{ 50, -1, -1, 4, 4 }, { 100, 16, 16, -1, -1 },
};

struct scale_ratio_test_case scale_ratio_table_v2_under_size[] = {
	{ 4, 2, 2, -1, -1 },  { 5, -1, -1, 2, 2 },  { 10, 4, 4, -1, -1 },
	{ 20, -1, -1, 4, 4 }, { 50, 8, 8, -1, -1 }, { 100, -1, -1, 8, 8 },
};

static void scale_ratio_test(struct kunit *test, struct is_hw_ip *hw_ip, struct is_frame *frame,
			     struct is_param_region *param_region,
			     const struct scale_ratio_test_case *tbl, size_t tbl_cnt,
			     u32 init_crop_w, u32 init_crop_h, u32 init_scale_ratio, u32 crop_mode,
			     ulong hw_map)
{
	int ret;
	u32 poly_hratio, poly_vratio;
	u32 post_hratio, post_vratio;
	u32 i, scale_ratio;

	/* base in,out */
	param_region->mcs.input.crop_mode = crop_mode;
	param_region->mcs.output[MCSC_OUTPUT0].crop_offset_x = 0;
	param_region->mcs.output[MCSC_OUTPUT0].crop_offset_y = 0;
	param_region->mcs.output[MCSC_OUTPUT0].crop_width = init_crop_w;
	param_region->mcs.output[MCSC_OUTPUT0].crop_height = init_crop_h;

	param_region->mcs.output[MCSC_OUTPUT0].scale_ratio_h = GET_ZOOM_RATIO(init_scale_ratio, 1);
	param_region->mcs.output[MCSC_OUTPUT0].scale_ratio_v = GET_ZOOM_RATIO(init_scale_ratio, 1);
	param_region->mcs.output[MCSC_OUTPUT0].width =
		param_region->mcs.output[MCSC_OUTPUT0].crop_width / init_scale_ratio;
	param_region->mcs.output[MCSC_OUTPUT0].height =
		param_region->mcs.output[MCSC_OUTPUT0].crop_height / init_scale_ratio;

	ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* init poly‑scaler scale (assume post‑scaler bypass) */
	is_scaler_get_poly_scaler_ratio(hw_ip->pmio, 0, &poly_hratio, &poly_vratio);
	KUNIT_EXPECT_EQ(test, poly_hratio, GET_ZOOM_RATIO(init_scale_ratio, 1));
	KUNIT_EXPECT_EQ(test, poly_vratio, GET_ZOOM_RATIO(init_scale_ratio, 1));

	for (i = 0; i < tbl_cnt; i++) {
		scale_ratio = tbl[i].scale_ratio;

		param_region->mcs.output[MCSC_OUTPUT0].scale_ratio_h =
			GET_ZOOM_RATIO(scale_ratio, 1);
		param_region->mcs.output[MCSC_OUTPUT0].scale_ratio_v =
			GET_ZOOM_RATIO(scale_ratio, 1);
		param_region->mcs.output[MCSC_OUTPUT0].width = init_crop_w / scale_ratio;
		param_region->mcs.output[MCSC_OUTPUT0].height = init_crop_h / scale_ratio;

		ret = CALL_HWIP_OPS(hw_ip, shot, frame, hw_map);
		KUNIT_EXPECT_EQ(test, ret, 0);

		if (tbl[i].expected_poly_hratio != -1) {
			is_scaler_get_poly_scaler_ratio(hw_ip->pmio, 0, &poly_hratio, &poly_vratio);
			KUNIT_EXPECT_EQ(test, poly_hratio,
					GET_ZOOM_RATIO(tbl[i].expected_poly_hratio, 1));
			KUNIT_EXPECT_EQ(test, poly_vratio,
					GET_ZOOM_RATIO(tbl[i].expected_poly_vratio, 1));

			is_scaler_get_post_scaler_ratio(hw_ip->pmio, 0, &post_hratio, &post_vratio);
			KUNIT_EXPECT_EQ(
				test, post_hratio,
				GET_ZOOM_RATIO(param_region->mcs.output[MCSC_OUTPUT0].scale_ratio_h,
					       poly_hratio));
			KUNIT_EXPECT_EQ(
				test, post_vratio,
				GET_ZOOM_RATIO(param_region->mcs.output[MCSC_OUTPUT0].scale_ratio_v,
					       poly_vratio));
		} else {
			is_scaler_get_post_scaler_ratio(hw_ip->pmio, 0, &post_hratio, &post_vratio);
			KUNIT_EXPECT_EQ(test, post_hratio,
					GET_ZOOM_RATIO(tbl[i].expected_post_hratio, 1));
			KUNIT_EXPECT_EQ(test, post_vratio,
					GET_ZOOM_RATIO(tbl[i].expected_post_vratio, 1));

			is_scaler_get_poly_scaler_ratio(hw_ip->pmio, 0, &poly_hratio, &poly_vratio);
			KUNIT_EXPECT_EQ(
				test, poly_hratio,
				GET_ZOOM_RATIO(param_region->mcs.output[MCSC_OUTPUT0].scale_ratio_h,
					       post_hratio));
			KUNIT_EXPECT_EQ(
				test, poly_vratio,
				GET_ZOOM_RATIO(param_region->mcs.output[MCSC_OUTPUT0].scale_ratio_v,
					       post_vratio));
		}
	}
}

static void pablo_hw_mcsc_check_scale_ratio(struct kunit *test)
{
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct pablo_hw_helper_ops ops;
	ulong hw_map = 0;
	struct is_param_region *param_region = &test_ctx.parameter;
	struct is_frame *frame = &test_ctx.frame;
	struct pablo_hw_mcsc *hw_mcsc;

	set_bit(hw_ip->id, &hw_map);
	ops.set_rta_regs = __set_rta_regs;
	hw_ip->help_ops = &ops;
	__open_init_setparam(hw_ip, 0, test);

	__set_param_4_shot(param_region);

	param_region->mcs.control.cmd = CONTROL_COMMAND_TEST;

	/* basic test */
	hw_mcsc = (struct pablo_hw_mcsc *)hw_ip->priv_info;
	__mcsc_basic_test(hw_ip, hw_mcsc, frame, hw_map, test);

	/* TC : crop_mode = CROP_MODE_RATIO */
	param_region->mcs.input = test_yuv_cap_input;
	param_region->mcs.output[MCSC_OUTPUT0] = test_yuv_scale_dn_output;
	param_region->mcs.output[MCSC_OUTPUT0].dma_cmd = DMA_OUTPUT_COMMAND_ENABLE;

	scale_ratio_test(test, hw_ip, frame, param_region, scale_ratio_table_v1,
			 ARRAY_SIZE(scale_ratio_table_v1), 8000, 6000, 4, 1, hw_map);

	if (pablo_poly_scaler_is_crop_mode_3rd_party_enabled(2)) {
		/* TC : crop_mode = CROP_MODE_RATIO_3RD_PARTY (poly input crop > 4096) */
		param_region->mcs.input = test_yuv_cap_input2;
		param_region->mcs.output[MCSC_OUTPUT0] = test_yuv_scale_dn_output2;
		param_region->mcs.output[MCSC_OUTPUT0].dma_cmd = DMA_OUTPUT_COMMAND_ENABLE;

		scale_ratio_test(test, hw_ip, frame, param_region, scale_ratio_table_v2_upper_size,
				 ARRAY_SIZE(scale_ratio_table_v2_upper_size), 6400, 4800, 4, 2,
				 hw_map);

		/* TC : crop_mode = CROP_MODE_RATIO_3RD_PARTY (poly input crop <= 4096) */
		param_region->mcs.input = test_yuv_cap_input2;
		param_region->mcs.output[MCSC_OUTPUT0] = test_yuv_scale_dn_output2;
		param_region->mcs.output[MCSC_OUTPUT0].dma_cmd = DMA_OUTPUT_COMMAND_ENABLE;

		scale_ratio_test(test, hw_ip, frame, param_region, scale_ratio_table_v2_under_size,
				 ARRAY_SIZE(scale_ratio_table_v2_under_size), 3200, 2400, 2, 2,
				 hw_map);
	}

	__deinit_close(hw_ip, 0, test);
}

static struct kunit_case pablo_hw_mcsc_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_mcsc_open_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_handle_interrupt_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_shot_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_enable_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_dump_regs_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_notify_timeout_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_restore_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_set_param_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_frame_ndone_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_set_ni_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_adjust_input_img_fmt_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_adjust_output_img_fmt_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_check_format_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_reset_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_err_hdl_dma_output_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_yuv_range_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_post_s_bypass_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_check_conv420_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_bchs_clamp_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_max_resolution_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_check_perframe_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_interface_yuv_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_check_range_kunit_test),
	KUNIT_CASE(pablo_hw_mcsc_check_scale_ratio),
	{},
};

static void __setup_hw_ip(struct kunit *test)
{
	int ret;
	enum is_hardware_id hw_id = DEV_HW_MCSC0;
	struct is_interface *itf = NULL;
	struct is_hw_ip *hw_ip = &test_ctx.hw_ip;
	struct is_hw_ip *org_hw_ip;
	struct is_interface_ischain *itfc = &test_ctx.itfc;

	hw_ip->hardware = &test_ctx.hardware;

	org_hw_ip = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_ip, DEV_HW_MCSC0);
	KUNIT_ASSERT_NOT_NULL(test, org_hw_ip);

	hw_ip->regs_start[REG_SETA] = org_hw_ip->regs_start[REG_SETA];
	hw_ip->regs_end[REG_SETA] = org_hw_ip->regs_end[REG_SETA];

	ret = is_hw_mcsc_probe(hw_ip, itf, itfc, hw_id, "MCSC");
	KUNIT_ASSERT_EQ(test, ret, 0);

	hw_ip->id = hw_id;
	snprintf(hw_ip->name, sizeof(hw_ip->name), "MCSC");
	hw_ip->itf = itf;
	hw_ip->itfc = itfc;
	atomic_set(&hw_ip->fcount, 0);
	atomic_set(&hw_ip->status.Vvalid, V_BLANK);
	atomic_set(&hw_ip->rsccount, 0);
	init_waitqueue_head(&hw_ip->status.wait_queue);
	hw_ip->state = 0;

	hw_ip->framemgr = &test_ctx.framemgr;

	test_ctx.org_ip_ops = (struct is_hw_ip_ops *)hw_ip->ops;
	test_ctx.ip_ops = *(hw_ip->ops);
	test_ctx.ip_ops.reset = __reset_stub;
	hw_ip->ops = &test_ctx.ip_ops;
}

static int pablo_hw_mcsc_kunit_test_init(struct kunit *test)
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

static void pablo_hw_mcsc_kunit_test_exit(struct kunit *test)
{
	kunit_kfree(test, test_ctx.test_addr);
	memset(&test_ctx, 0, sizeof(test_ctx));
}

struct kunit_suite pablo_hw_mcsc_kunit_test_suite = {
	.name = "pablo-hw-mcsc-v5-kunit-test",
	.init = pablo_hw_mcsc_kunit_test_init,
	.exit = pablo_hw_mcsc_kunit_test_exit,
	.test_cases = pablo_hw_mcsc_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_mcsc_kunit_test_suite);

MODULE_LICENSE("GPL");

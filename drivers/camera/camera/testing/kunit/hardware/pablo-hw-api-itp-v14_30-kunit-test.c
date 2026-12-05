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

#include <linux/slab.h>
#include "pablo-kunit-test.h"
#include "is-type.h"
#include "pablo-hw-api-common.h"
#include "pablo-hw-common-dma-client.h"
#include "pablo-hw-api-itp.h"
#include "hardware/sfr/pablo-sfr-itp-v14_30.h"

static struct itp_test_ctx {
	void *test_addr;
	struct pablo_itp_config config;
	struct is_frame frame;
	struct isp_param_set param_set;
} test_ctx;

/* IP register direct read/write */
#define ITP_SET_R_DIRECT(base, R, val) \
	is_hw_set_reg(base, &itp_regs[R], val)
#define ITP_SET_R(base, set, R, val) \
	is_hw_set_reg(base + GET_COREX_OFFSET(set), &itp_regs[R], val)
#define ITP_GET_R_DIRECT(base, R) \
	is_hw_get_reg(base, &itp_regs[R])
#define ITP_GET_R(base, set, R) \
	is_hw_get_reg(base + GET_COREX_OFFSET(set), &itp_regs[R])

#define ITP_SET_F_DIRECT(base, R, F, val) \
	is_hw_set_field(base, &itp_regs[R], &itp_fields[F], val)
#define ITP_SET_F(base, set, R, F, val) \
	is_hw_set_field(base + GET_COREX_OFFSET(set), &itp_regs[R], &itp_fields[F], val)
#define ITP_GET_F_DIRECT(base, R, F) \
	is_hw_get_field(base, &itp_regs[R], &itp_fields[F])
#define ITP_GET_F(base, set, R, F) \
	is_hw_get_field(base + GET_COREX_OFFSET(set), &itp_regs[R], &itp_fields[F])
#define ITP_SET_V(reg_val, F, val) \
		is_hw_set_field_value(reg_val, &itp_fields[F], val)

static void pablo_hw_api_itp_g_int_status_kunit_test(struct kunit *test)
{
	int i;
	u32 set_val = 0xFFFF, get_val;
	u32 offset = 0x10;
	bool clear = true;

	for (i = INTR_HWIP1; i <= INTR_HWIP2; i++) {
		ITP_SET_R_DIRECT(test_ctx.test_addr, ITP_R_CONTINT_SIPUITP1P20P0_INT1 + (offset * i), set_val);
		get_val = itp_hw_g_int_status(test_ctx.test_addr, i, clear);
		KUNIT_EXPECT_EQ(test, set_val, get_val);
		get_val = ITP_GET_R_DIRECT(test_ctx.test_addr, ITP_R_CONTINT_SIPUITP1P20P0_INT1_CLEAR + (offset * i));
		KUNIT_EXPECT_EQ(test, set_val, get_val);
	}
}

static void pablo_hw_api_itp_is_occurred0_kunit_test(struct kunit *test)
{
	u32 set_val = 0xFFFFFFFF;
	int get_val;

	get_val = itp_hw_is_occurred0(set_val, INTR0_FRAME_START);
	KUNIT_EXPECT_EQ(test, get_val, BIT_MASK(FRAME_START));

	get_val = itp_hw_is_occurred0(set_val, INTR0_FRAME_END);
	KUNIT_EXPECT_EQ(test, get_val, BIT_MASK(FRAME_END_INTERRUPT));

	get_val = itp_hw_is_occurred0(set_val, INTR0_ERR);
	KUNIT_EXPECT_EQ(test, get_val, INT1_ERR_MASK);

	get_val = itp_hw_is_occurred0(set_val, INTR0_MAX);
	KUNIT_EXPECT_EQ(test, get_val, 0);
}

static void pablo_hw_api_itp_rdma_create_kunit_test(struct kunit *test)
{
	int ret;
	struct pablo_common_dma_client dma = { 0 };
	u32 dma_id = 0;
	int test_idx;

	for (test_idx = ITP_RDMA_BYR; test_idx < ITP_RDMA_MAX; test_idx++) {
		dma_id = test_idx;
		ret = itp_hw_rdma_create(&dma, test_ctx.test_addr, dma_id);
		KUNIT_EXPECT_EQ(test, ret, 0);
	}

	dma_id = -1;
	ret = itp_hw_rdma_create(&dma, test_ctx.test_addr, dma_id);
	KUNIT_EXPECT_EQ(test, ret, SET_ERROR);
}

static void pablo_hw_api_itp_wdma_create_kunit_test(struct kunit *test)
{
	int ret;
	struct pablo_common_dma_client dma = { 0 };
	u32 dma_id = 0;

	dma_id = ITP_WDMA_YUV;
	ret = itp_hw_wdma_create(&dma, test_ctx.test_addr, dma_id);
	KUNIT_EXPECT_EQ(test, ret, 0);

	dma_id = -1;
	ret = itp_hw_wdma_create(&dma, test_ctx.test_addr, dma_id);
	KUNIT_EXPECT_EQ(test, ret, SET_ERROR);
}

static void pablo_hw_api_itp_s_reset_kunit_test(struct kunit *test)
{
	u32 ret;

	ret = itp_hw_s_reset(test_ctx.test_addr);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = ITP_GET_R_DIRECT(test_ctx.test_addr, ITP_R_SW_RESET);
	KUNIT_EXPECT_EQ(test, ret, 1);
}

static void pablo_hw_api_itp_wait_idle_kunit_test(struct kunit *test)
{
	int ret;

	ITP_SET_F_DIRECT(test_ctx.test_addr, ITP_R_IDLENESS_STATUS, ITP_F_IDLENESS_STATUS, 0);
	ret = itp_hw_wait_idle(test_ctx.test_addr);
	KUNIT_EXPECT_EQ(test, ret, -EBUSY);

	ITP_SET_F_DIRECT(test_ctx.test_addr, ITP_R_IDLENESS_STATUS, ITP_F_IDLENESS_STATUS, 1);
	ret = itp_hw_wait_idle(test_ctx.test_addr);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_api_itp_s_corex_init_kunit_test(struct kunit *test)
{
	u32 ret, enable = 1;

	itp_hw_s_corex_init(test_ctx.test_addr, enable);
	ret = ITP_GET_R_DIRECT(test_ctx.test_addr, ITP_R_COREX_ENABLE);
	KUNIT_EXPECT_EQ(test, ret, enable);
}

static void pablo_hw_api_itp_s_init_kunit_test(struct kunit *test)
{
	u32 ret;

	itp_hw_s_init(test_ctx.test_addr);

	ret = ITP_GET_F_DIRECT(test_ctx.test_addr, ITP_R_AUTO_MASK_PREADY, ITP_F_AUTO_MASK_PREADY);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F_DIRECT(test_ctx.test_addr, ITP_R_IP_PROCESSING, ITP_F_IP_PROCESSING);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_R_DIRECT(test_ctx.test_addr, ITP_R_YUV_COUTFIFO_T2_WAIT_FOR_FS);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_R_DIRECT(test_ctx.test_addr, ITP_R_YUV_COUTFIFO_ERROR_ENABLE);
	KUNIT_EXPECT_EQ(test, ret, 0x7);
	ret = ITP_GET_R_DIRECT(test_ctx.test_addr, ITP_R_YUV_COUTFIFO_COUNT_AT_STALL);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_R_DIRECT(test_ctx.test_addr, ITP_R_YUV_COUTFIFO_STALL_EN_THR);
	KUNIT_EXPECT_EQ(test, ret, 9);
}

static void pablo_hw_api_itp_s_oneshot_enable_kunit_test(struct kunit *test)
{
	u32 ret;

	itp_hw_s_one_shot_enable(test_ctx.test_addr);

	ret = ITP_GET_F_DIRECT(test_ctx.test_addr, ITP_R_ONE_SHOT_ENABLE, ITP_F_ONE_SHOT_ENABLE);
	KUNIT_EXPECT_EQ(test, ret, 1);
}

static void pablo_hw_api_itp_s_core_kunit_test(struct kunit *test)
{
	u32 ret;
	u32 set_id = 0;
	u32 width, height;
	struct isp_param_set *param_set = &test_ctx.param_set;

	itp_hw_s_core(test_ctx.test_addr, set_id, param_set);

	/* cinfifo*/
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_BYR_CINFIFO_CINFIFO_ENABLE);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* coutfifo*/
	width = param_set->otf_output.width;
	height = param_set->otf_output.height;
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_COUTFIFO_IMAGE_DIMENSIONS, ITP_F_YUV_COUTFIFO_IMAGE_WIDTH);
	KUNIT_EXPECT_EQ(test, ret, width);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_COUTFIFO_IMAGE_DIMENSIONS, ITP_F_YUV_COUTFIFO_IMAGE_HEIGHT);
	KUNIT_EXPECT_EQ(test, ret, height);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_YUV_COUTFIFO_T1_INTERVAL);
	KUNIT_EXPECT_EQ(test, ret, ITP_MIN_VBLANK);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_YUV_COUTFIFO_T3_INTERVAL);
	KUNIT_EXPECT_EQ(test, ret, ITP_MIN_HBLANK);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_YUV_COUTFIFO_CINFIFO_ENABLE);
	KUNIT_EXPECT_EQ(test, ret, 1);

	/* input_mux*/
	ret = ITP_GET_F_DIRECT(test_ctx.test_addr,
		ITP_R_IP_CHAIN_INPUT_SELECT, ITP_F_IP_CHAIN_INPUT_SELECT);
	KUNIT_EXPECT_EQ(test, ret, RDMA);

	/* common */
	ret = ITP_GET_F_DIRECT(test_ctx.test_addr,
		ITP_R_INTERRUPT_AUTO_MASK, ITP_F_INTERRUPT_AUTO_MASK);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F_DIRECT(test_ctx.test_addr,
		ITP_R_IP_USE_CINFIFO_FRAME_START_IN, ITP_F_IP_USE_CINFIFO_FRAME_START_IN);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_F(test_ctx.test_addr, set_id, ITP_R_BYR_CROP_BYPASS, ITP_F_BYR_CROP_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_IP_ROL_SELECT);
	KUNIT_EXPECT_EQ(test, ret, 0x3FF);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_IP_ROL_MODE);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_R_DIRECT(test_ctx.test_addr, ITP_R_DMA_SIPUITP1P20P0_DEBUG);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_DMA_SIPUITP1P20P0_WR_SLOT_LEN_0);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_DMA_SIPUITP1P20P0_SLOT_REG_WR0_8);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_DMA_SIPUITP1P20P0_SLOT_REG_WR0_9);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_0);
	KUNIT_EXPECT_EQ(test, ret, 0x76543210);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_1);
	KUNIT_EXPECT_EQ(test, ret, 0xFEDCBA98);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_0);
	KUNIT_EXPECT_EQ(test, ret, 0x76543210);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_1);
	KUNIT_EXPECT_EQ(test, ret, 0xFEDCBA98);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_0);
	KUNIT_EXPECT_EQ(test, ret, 0x76543210);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_1);
	KUNIT_EXPECT_EQ(test, ret, 0xFEDCBA98);
	ret = ITP_GET_R(test_ctx.test_addr, set_id,
		ITP_R_DMACLUSTER_SIPUITP1P20P0_WRITE_CLUSTER_1_SLOT_CONFIGURATION_1);
	KUNIT_EXPECT_EQ(test, ret, 0xFF);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_YUV444TO422_CONTROL, ITP_F_YUV_YUV444TO422_CH3_INV_EN);
	KUNIT_EXPECT_EQ(test, ret, 0x1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_YUV444TO422_BYPASS, ITP_F_YUV_YUV444TO422_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_YUV_CONVERTER_CONVREGS_FORMAT_SEL);
	KUNIT_EXPECT_EQ(test, ret, ITP_FMT_YUV422);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_YUV_CONVERTER_CONVREGS_CH0_SEL);
	KUNIT_EXPECT_EQ(test, ret, ITP_R_Y);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_YUV_CONVERTER_CONVREGS_CH1_SEL);
	KUNIT_EXPECT_EQ(test, ret, ITP_G_U);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_YUV_CONVERTER_CONVREGS_CH2_SEL);
	KUNIT_EXPECT_EQ(test, ret, ITP_B_V);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_YUV_CONVERTER_CONVREGS_POS_U);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_YUV_CONVERTER_CONVREGS_POS_V);
	KUNIT_EXPECT_EQ(test, ret, 1);

	/* order */
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DNS_PIXEL_ORDER, ITP_F_BYR_DNS_PIXEL_ORDER);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_PIXEL_ORDER, ITP_F_BYR_DMSC_PIXEL_ORDER);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id, ITP_R_RGB_SHARPENING_PIXEL_ORDER,
		ITP_F_RGB_SHARPENING_PIXEL_ORDER);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id, ITP_R_BYR_NOISEFILTER_PIXEL_ORDER,
		ITP_F_BYR_NOISEFILTER_PIXEL_ORDER);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_YUV444TO422_CONTROL, ITP_F_YUV_YUV444TO422_ORDER);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/* int mask */
	ret = ITP_GET_F_DIRECT(test_ctx.test_addr,
		ITP_R_CONTINT_SIPUITP1P20P0_LEVEL_PULSE_N_SEL,
		ITP_F_CONTINT_SIPUITP1P20P0_LEVEL_PULSE_N_SEL);
	KUNIT_EXPECT_EQ(test, ret, BIT_MASK(ITP_INT_LEVEL) | BIT_MASK(ITP_INT_PULSE));
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_IP_USE_END_INTERRUPT_ENABLE, ITP_F_IP_USE_END_INTERRUPT_ENABLE);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_IP_END_INTERRUPT_ENABLE, ITP_F_IP_END_INTERRUPT_ENABLE);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_IP_CORRUPTED_INTERRUPT_ENABLE);
	KUNIT_EXPECT_EQ(test, ret, INT_CRPT_EN_MASK);
	ret = ITP_GET_R_DIRECT(test_ctx.test_addr, ITP_R_CONTINT_SIPUITP1P20P0_INT1_ENABLE);
	KUNIT_EXPECT_EQ(test, ret, INT1_EN_MASK);
	ret = ITP_GET_R_DIRECT(test_ctx.test_addr, ITP_R_CONTINT_SIPUITP1P20P0_INT2_ENABLE);
	KUNIT_EXPECT_EQ(test, ret, INT2_EN_MASK);

	/* shadow */
	ret = ITP_GET_F_DIRECT(test_ctx.test_addr,
		ITP_R_SELREGISTER, ITP_F_SELREGISTER);
	KUNIT_EXPECT_EQ(test, ret, ITP_SHADOW_SET_A);
	ret = ITP_GET_F_DIRECT(test_ctx.test_addr,
		ITP_R_SELREGISTERMODE, ITP_F_SELREGISTERMODE);
	KUNIT_EXPECT_EQ(test, ret, ITP_IMMEDIATE_MODE);
	ret = ITP_GET_F_DIRECT(test_ctx.test_addr,
		ITP_R_SHADOW_CONTROL, ITP_F_SHADOW_DISABLE);
	KUNIT_EXPECT_EQ(test, ret, ITP_SHADOW_DIS);
	ret = ITP_GET_F_DIRECT(test_ctx.test_addr,
		ITP_R_SHADOW_SW_TRIGGER, ITP_F_SHADOW_SW_TRIGGER);
	KUNIT_EXPECT_EQ(test, ret, 1);
}

static void __pablo_itp_check_bypass(struct kunit *test)
{
	u32 ret;
	u32 set_id = 0;

	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_CROP_BYPASS, ITP_F_BYR_CROP_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_BITMASK_BYPASS, ITP_F_BYR_BITMASK_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_BYPASS, ITP_F_BYR_DMSC_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_RGB_RGBTOYUV_BYPASS, ITP_F_RGB_RGBTOYUV_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_RGB_POSTGAMMA_BYPASS, ITP_F_RGB_POSTGAMMA_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_RGB_CCM9_BYPASS, ITP_F_RGB_CCM9_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_CROP_BYPASS, ITP_F_YUV_CROP_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_F_BYR_DNS_BYPASS, ITP_F_BYR_DNS_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_RGB_SHARPENING_BYPASS, ITP_F_RGB_SHARPENING_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_RGB_DITHER_BYPASS, ITP_F_RGB_DITHER_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_RGB_STAINKILLER_BYPASS, ITP_F_RGB_STAINKILLER_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_RGB_DRCDIST_BYPASS, ITP_F_RGB_DRCDIST_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_RGB_DRCTMC_BYPASS, ITP_F_RGB_DRCTMC_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_RGB_SKIND_BYPASS_REG, ITP_F_RGB_SKIND_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_RGB_GAMMARGB_BYPASS, ITP_F_RGB_GAMMARGB_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_NOISEFILTER_BYPASS, ITP_F_BYR_NOISEFILTER_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_RGB_NSMIX_BYPASS, ITP_F_RGB_NSMIX_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_SHARPADDER_BYPASS, ITP_F_YUV_SHARPADDER_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);
}

static void __pablo_itp_check_dmsc_coeff(struct kunit *test)
{
	u32 ret;
	u32 set_id = 0;

	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_BYR_DMSC_CONFIG);
	KUNIT_EXPECT_EQ(test, ret, 0x4A8004E);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_HORVERINTERP, ITP_F_BYR_DMSC_ENHTHRESH_VAL);
	KUNIT_EXPECT_EQ(test, ret, 159);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_HORVERINTERP_1, ITP_F_BYR_DMSC_FIX_YELLOW_C);
	KUNIT_EXPECT_EQ(test, ret, 8);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_HORVERINTERP_2, ITP_F_BYR_DMSC_FIX_YELLOW_SLOPE);
	KUNIT_EXPECT_EQ(test, ret, 7);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_HORVERINTERP_2, ITP_F_BYR_DMSC_COLOR_GRADE_MULT);
	KUNIT_EXPECT_EQ(test, ret, 1001);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_HORVERINTERP_3, ITP_F_BYR_DMSC_COLOR_GRADE_THRESH);
	KUNIT_EXPECT_EQ(test, ret, 205);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_MTRX3BY3PARAMS, ITP_F_BYR_DMSC_GRADIENT_GRADE_CENT);
	KUNIT_EXPECT_EQ(test, ret, 220);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_MTRX3BY3PARAMS, ITP_F_BYR_DMSC_MONOCHROM);
	KUNIT_EXPECT_EQ(test, ret, 216);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_MTRX3BY3PARAMS, ITP_F_BYR_DMSC_GREEN_GRADE_THRESH);
	KUNIT_EXPECT_EQ(test, ret, 11);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_MTRX3BY3PARAMS_1, ITP_F_BYR_DMSC_GREEN_GRADE_MULT);
	KUNIT_EXPECT_EQ(test, ret, 784);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_PLUSSCROSSDETECTOR, ITP_F_BYR_DMSC_VARIANT_NORM_FACTOR);
	KUNIT_EXPECT_EQ(test, ret, 942);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_PLUSSCROSSDETECTOR_1, ITP_F_BYR_DMSC_PLUS_FAVOR_THRESH);
	KUNIT_EXPECT_EQ(test, ret, 11);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_PLUSSCROSSDETECTOR_2, ITP_F_BYR_DMSC_MONO_ALG_LOW);
	KUNIT_EXPECT_EQ(test, ret, 79);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_PLUSSCROSSDETECTOR_3, ITP_F_BYR_DMSC_MONO_ALG_HIGH);
	KUNIT_EXPECT_EQ(test, ret, 83);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_DECISIONMIXEDPIXEL, ITP_F_BYR_DMSC_DECISION_THRESH);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_ANTISPARKLEANTIALIASING, ITP_F_BYR_DMSC_SATVAL);
	KUNIT_EXPECT_EQ(test, ret, 138);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_ANTISPARKLEANTIALIASING_1, ITP_F_BYR_DMSC_DESAT_THRESH);
	KUNIT_EXPECT_EQ(test, ret, 102);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_POSTPROCESSINGFALSECOLORREMOVAL, ITP_F_BYR_DMSC_LINE_SUPPORT);
	KUNIT_EXPECT_EQ(test, ret, 3);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_POSTPROCESSINGFALSECOLORREMOVAL, ITP_F_BYR_DMSC_VERT_COL_MULT);
	KUNIT_EXPECT_EQ(test, ret, 272);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_POSTPROCESSINGFALSECOLORREMOVAL_1, ITP_F_BYR_DMSC_VERT_COL_THR);
	KUNIT_EXPECT_EQ(test, ret, 430);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_POSTPROCESSINGFALSECOLORREMOVAL_2, ITP_F_BYR_DMSC_VERT_COL_WEIGHT);
	KUNIT_EXPECT_EQ(test, ret, 4);

	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_BYR_DMSC_SATSHARPBLUR_CONFIG);
	KUNIT_EXPECT_EQ(test, ret, 0x7983);

	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_NEAREDGEDESATURATION, ITP_F_BYR_DMSC_EDGE_DESAT);
	KUNIT_EXPECT_EQ(test, ret, 21);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_NEAREDGEDESATURATION_1, ITP_F_BYR_DMSC_EDGE_DESAT_THRESH_LOW);
	KUNIT_EXPECT_EQ(test, ret, 245);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_NEAREDGEDESATURATION_2, ITP_F_BYR_DMSC_EDGE_DESAT_THRESH_HIGH);
	KUNIT_EXPECT_EQ(test, ret, 103);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_NEAREDGEDESATURATION_3, ITP_F_BYR_DMSC_EDGE_DESAT_LMT);
	KUNIT_EXPECT_EQ(test, ret, 4);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_NEARGRAYDESATURATION, ITP_F_BYR_DMSC_NEAR_GRAY_DESAT);
	KUNIT_EXPECT_EQ(test, ret, 33);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_NEARGRAYDESATURATION, ITP_F_BYR_DMSC_NEAR_GRAY_DESAT_MIX_THR);
	KUNIT_EXPECT_EQ(test, ret, 12);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_NEARGRAYDESATURATION, ITP_F_BYR_DMSC_NEAR_GRAY_MULT);
	KUNIT_EXPECT_EQ(test, ret, 1183);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_DEMNARROWSHARPENING, ITP_F_BYR_DMSC_SHARPEN_LOW);
	KUNIT_EXPECT_EQ(test, ret, 12);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_DEMNARROWSHARPENING, ITP_F_BYR_DMSC_SHARPEN_HIGH);
	KUNIT_EXPECT_EQ(test, ret, 25);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_DEMNARROWSHARPENING, ITP_F_BYR_DMSC_SHARPEN_THRESH);
	KUNIT_EXPECT_EQ(test, ret, 24);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_DEMNARROWSHARPENING_1, ITP_F_BYR_DMSC_SHARP_LOW_LIMIT);
	KUNIT_EXPECT_EQ(test, ret, 70);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_DESPECKLEFORDEMSHARPENING, ITP_F_BYR_DMSC_DESPCKLE4DEMSHARP);
	KUNIT_EXPECT_EQ(test, ret, 4);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_DESPECKLEFORDEMSHARPENING, ITP_F_BYR_DMSC_DFD_REDUCE_COEFF);
	KUNIT_EXPECT_EQ(test, ret, 3);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_DEMDENOISINGANDBLURRING, ITP_F_BYR_DMSC_GRD_NOISE_VAL);
	KUNIT_EXPECT_EQ(test, ret, 6);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_DEMDENOISINGANDBLURRING, ITP_F_BYR_DMSC_GBD_NOISE_VAL);
	KUNIT_EXPECT_EQ(test, ret, 8);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_DEMDENOISINGANDBLURRING, ITP_F_BYR_DMSC_BLUR_LOW);
	KUNIT_EXPECT_EQ(test, ret, 21);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_DEMDENOISINGANDBLURRING, ITP_F_BYR_DMSC_BLUR_HIGH);
	KUNIT_EXPECT_EQ(test, ret, 234);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_DMSC_DEMDENOISINGANDBLURRING, ITP_F_BYR_DMSC_BLUR_RANGE);
	KUNIT_EXPECT_EQ(test, ret, 3);
}

static void __pablo_itp_check_rgb2yuv_coeff(struct kunit *test)
{
	u32 ret;
	u32 set_id = 0;

	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_COEFF);
	KUNIT_EXPECT_EQ(test, ret, 4899);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_COEFF_1);
	KUNIT_EXPECT_EQ(test, ret, -2763);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_COEFF_2);
	KUNIT_EXPECT_EQ(test, ret, 8192);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_COEFF_3);
	KUNIT_EXPECT_EQ(test, ret, 9617);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_COEFF_4);
	KUNIT_EXPECT_EQ(test, ret, -5427);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_COEFF_5);
	KUNIT_EXPECT_EQ(test, ret, -6859);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_COEFF_6);
	KUNIT_EXPECT_EQ(test, ret, 1868);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_COEFF_7);
	KUNIT_EXPECT_EQ(test, ret, 8192);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_COEFF_8);
	KUNIT_EXPECT_EQ(test, ret, -1331);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_OFFSET);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_OFFSET_1);
	KUNIT_EXPECT_EQ(test, ret, 512);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_OFFSET_2);
	KUNIT_EXPECT_EQ(test, ret, 512);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_LIMITS);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_LIMITS_1);
	KUNIT_EXPECT_EQ(test, ret, 1023);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_LIMITS_2);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_LIMITS_3);
	KUNIT_EXPECT_EQ(test, ret, 1023);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_LIMITS_4);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_RGBTOYUV_LIMITS_5);
	KUNIT_EXPECT_EQ(test, ret, 1023);
}

static void __pablo_itp_check_444to422_coeff(struct kunit *test)
{
	u32 ret;
	u32 set_id = 0;

	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_YUV444TO422_COEFFS, ITP_F_YUV_YUV444TO422_COEFFS_0_0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_YUV444TO422_COEFFS, ITP_F_YUV_YUV444TO422_COEFFS_0_1);
	KUNIT_EXPECT_EQ(test, ret, 32);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_YUV444TO422_COEFFS, ITP_F_YUV_YUV444TO422_COEFFS_0_2);
	KUNIT_EXPECT_EQ(test, ret, 64);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_YUV444TO422_COEFFS, ITP_F_YUV_YUV444TO422_COEFFS_0_3);
	KUNIT_EXPECT_EQ(test, ret, 32);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_YUV444TO422_COEFFS_1, ITP_F_YUV_YUV444TO422_COEFFS_0_4);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_api_itp_s_bypass_kunit_test(struct kunit *test)
{
	u32 set_id = 0;

	itp_hw_s_block_bypass(test_ctx.test_addr, set_id);

	__pablo_itp_check_bypass(test);
	__pablo_itp_check_dmsc_coeff(test);
	__pablo_itp_check_rgb2yuv_coeff(test);
	__pablo_itp_check_444to422_coeff(test);
}

static void pablo_hw_api_itp_s_drc_kunit_test(struct kunit *test)
{
	int ret;
	u32 set_id = 0, instance = 0, fcount = 0;
	u32 val;
	struct pablo_itp_config *conf = &test_ctx.config;
	struct isp_param_set *param_set = &test_ctx.param_set;
	struct itp_cfg cfg;

	conf->drc_bypass = 0;
	param_set->stripe_input.index = 0;
	param_set->stripe_input.total_count = 0;

	ret = itp_hw_s_drc(test_ctx.test_addr, set_id, instance, fcount, conf, param_set, &cfg);
	KUNIT_EXPECT_EQ(test, ret, 0);

	val = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_DRCDIST_BYPASS);
	KUNIT_EXPECT_EQ(test, val, conf->drc_bypass);
	val = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_DRCTMC_BYPASS);
	KUNIT_EXPECT_EQ(test, val, conf->drc_bypass);
	val = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_DRCDIST_GRID_EN);
	KUNIT_EXPECT_EQ(test, val, !conf->drc_bypass);

	val = ITP_GET_F(test_ctx.test_addr, set_id, ITP_R_RGB_DRCDIST_CONFIG,
		ITP_F_RGB_DRCDIST_NOT_FIRST_STRIP);
	KUNIT_EXPECT_EQ(test, val, 0);
	val = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_DRCDIST_COL_OFFSET_EN_FOR_STRIP);
	KUNIT_EXPECT_EQ(test, val, 0);
}

static void pablo_hw_api_itp_s_face_region_kunit_test(struct kunit *test)
{
	int ret;
	u32 set_id = 0;
	u32 val;
	struct pablo_itp_config *conf = &test_ctx.config;
	struct isp_param_set *param_set = &test_ctx.param_set;

	conf->snadd_face_count = SHARP_MAX_FACE_COUNT + 1;
	ret = itp_hw_s_face_region(test_ctx.test_addr, set_id, conf, param_set);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	/* NO STRIP CASE */
	conf->snadd_face_count = 1;
	param_set->stripe_input.total_count = 0;
	conf->snadd_face_region_start_x[0] = 1;
	conf->snadd_face_region_start_y[0] = 2;
	conf->snadd_face_region_end_x[0] = 3;
	conf->snadd_face_region_end_y[0] = 4;

	ret = itp_hw_s_face_region(test_ctx.test_addr, set_id, conf, param_set);
	KUNIT_EXPECT_EQ(test, ret, 0);

	val = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_SHARPADDER_FACE_REGION_X1, ITP_F_YUV_SHARPADDER_FACE_REGION_X1_0_0);
	KUNIT_EXPECT_EQ(test, val, conf->snadd_face_region_start_x[0]);
	val = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_SHARPADDER_FACE_REGION_Y1, ITP_F_YUV_SHARPADDER_FACE_REGION_Y1_0_0);
	KUNIT_EXPECT_EQ(test, val, conf->snadd_face_region_start_y[0]);
	val = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_SHARPADDER_FACE_REGION_X2, ITP_F_YUV_SHARPADDER_FACE_REGION_X2_0_0);
	KUNIT_EXPECT_EQ(test, val, conf->snadd_face_region_end_x[0]);
	val = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_SHARPADDER_FACE_REGION_Y2, ITP_F_YUV_SHARPADDER_FACE_REGION_Y2_0_0);
	KUNIT_EXPECT_EQ(test, val, conf->snadd_face_region_end_y[0]);

	param_set->stripe_input.total_count = 2;
	ret = itp_hw_s_face_region(test_ctx.test_addr, set_id, conf, param_set);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_api_itp_s_crop_size_kunit_test(struct kunit *test)
{
	u32 ret;
	u32 set_id = 0;
	u32 x = 0, y = 0;
	u32 w = 320, h = 240;
	struct isp_param_set *param_set = &test_ctx.param_set;

	itp_hw_s_crop_size(test_ctx.test_addr, set_id, ITP_BYR_CROP, param_set, x, y, w, h);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_CROP_BYPASS, ITP_F_BYR_CROP_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_CROP_START_X, ITP_F_BYR_CROP_START_X);
	KUNIT_EXPECT_EQ(test, ret, x);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_CROP_START_Y, ITP_F_BYR_CROP_START_Y);
	KUNIT_EXPECT_EQ(test, ret, y);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_CROP_SIZE_X, ITP_F_BYR_CROP_SIZE_X);
	KUNIT_EXPECT_EQ(test, ret, w);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_BYR_CROP_SIZE_Y, ITP_F_BYR_CROP_SIZE_Y);
	KUNIT_EXPECT_EQ(test, ret, h);

	itp_hw_s_crop_size(test_ctx.test_addr, set_id, ITP_YUV_CROP, param_set, x, y, w, h);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_CROP_BYPASS, ITP_F_YUV_CROP_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_CROP_START_X, ITP_F_YUV_CROP_START_X);
	KUNIT_EXPECT_EQ(test, ret, x);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_CROP_START_Y, ITP_F_YUV_CROP_START_Y);
	KUNIT_EXPECT_EQ(test, ret, y);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_CROP_SIZE_X, ITP_F_YUV_CROP_SIZE_X);
	KUNIT_EXPECT_EQ(test, ret, w);
	ret = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_YUV_CROP_SIZE_Y, ITP_F_YUV_CROP_SIZE_Y);
	KUNIT_EXPECT_EQ(test, ret, h);

	itp_hw_s_crop_size(test_ctx.test_addr, set_id, ITP_CROP_MAX, param_set, x, y, w, h);
}

static void pablo_hw_api_itp_s_module_size_kunit_test(struct kunit *test)
{
	u32 ret;
	u32 set_id = 0;
	struct pablo_itp_config *conf = &test_ctx.config;
	struct itp_cfg cfg;
	struct isp_param_set *param_set = &test_ctx.param_set;

	conf->stainkiller_radialgain_en = 1;
	cfg.sensor_calibrated_width = 640;
	cfg.sensor_calibrated_height = 480;
	cfg.sensor_binning_x = 1000;
	cfg.sensor_binning_y = 1000;
	cfg.bcrop_x = 50;
	cfg.bcrop_y = 50;
	itp_hw_s_module_size(test_ctx.test_addr, set_id, conf, param_set, &cfg);

	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_BYR_DNS_START_X);
	KUNIT_EXPECT_EQ(test, ret, cfg.bcrop_x);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_BYR_DNS_START_Y);
	KUNIT_EXPECT_EQ(test, ret, cfg.bcrop_y);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_BYR_DNS_STEP_X);
	KUNIT_EXPECT_EQ(test, ret, 256);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_BYR_DNS_STEP_Y);
	KUNIT_EXPECT_EQ(test, ret, 256);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_BYR_DNS_SENSOR_WIDTH);
	KUNIT_EXPECT_EQ(test, ret, cfg.sensor_calibrated_width);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_BYR_DNS_SENSOR_HEIGHT);
	KUNIT_EXPECT_EQ(test, ret, cfg.sensor_calibrated_height);

	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_STAINKILLER_CROPX);
	KUNIT_EXPECT_EQ(test, ret, cfg.bcrop_x);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_STAINKILLER_CROPY);
	KUNIT_EXPECT_EQ(test, ret, cfg.bcrop_y);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_STAINKILLER_XBIN);
	KUNIT_EXPECT_EQ(test, ret, 1024);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_STAINKILLER_YBIN);
	KUNIT_EXPECT_EQ(test, ret, 1024);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_STAINKILLER_X_IMAGE_SIZE);
	KUNIT_EXPECT_EQ(test, ret, cfg.sensor_calibrated_width);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_STAINKILLER_Y_IMAGE_SIZE);
	KUNIT_EXPECT_EQ(test, ret, cfg.sensor_calibrated_height);

	conf->stainkiller_radialgain_en = 0;
	itp_hw_s_module_size(test_ctx.test_addr, set_id, conf, param_set, &cfg);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_STAINKILLER_CROPX);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_STAINKILLER_CROPY);
	KUNIT_EXPECT_EQ(test, ret, 0);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_STAINKILLER_X_IMAGE_SIZE);
	KUNIT_EXPECT_EQ(test, ret, 320);
	ret = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_RGB_STAINKILLER_Y_IMAGE_SIZE);
	KUNIT_EXPECT_EQ(test, ret, 240);
}

static void pablo_hw_api_itp_hw_dump_kunit_test(struct kunit *test)
{
	itp_hw_dump(test_ctx.test_addr);
}

static void pablo_hw_api_itp_hw_dma_dump_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client dma = { 0 };

	itp_hw_dma_dump(&dma);
}

static void pablo_hw_api_itp_hw_g_input_param_kunit_test(struct kunit *test)
{
	int ret;
	u32 instance = 0;
	u32 id;
	struct param_dma_input *dma_input;
	struct isp_param_set *param_set = &test_ctx.param_set;
	dma_addr_t *input_dva;

	id = ITP_RDMA_BYR;
	ret = itp_hw_g_input_param(param_set, instance, id, &dma_input, &input_dva);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_PTR_EQ(test, (dma_addr_t *)param_set->input_dva, (dma_addr_t *)input_dva);
	KUNIT_EXPECT_PTR_EQ(test, (struct param_dma_input *)&param_set->dma_input,
		(struct param_dma_input *)dma_input);

	id = ITP_RDMA_DRC;
	itp_hw_g_input_param(param_set, instance, id, &dma_input, &input_dva);
	KUNIT_EXPECT_PTR_EQ(test, (dma_addr_t *)param_set->input_dva_drc, (dma_addr_t *)input_dva);
	KUNIT_EXPECT_PTR_EQ(test, (struct param_dma_input *)&param_set->dma_input_drc,
		(struct param_dma_input *)dma_input);

	id = ITP_RDMA_MAX;
	ret = itp_hw_g_input_param(param_set, instance, id, &dma_input, &input_dva);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);
}

static void pablo_hw_api_itp_hw_g_output_param_kunit_test(struct kunit *test)
{
	int ret;
	u32 instance = 0;
	u32 id;
	struct param_dma_output *dma_output;
	struct isp_param_set *param_set = &test_ctx.param_set;
	dma_addr_t *output_dva;

	id = ITP_WDMA_YUV;
	ret = itp_hw_g_output_param(param_set, instance, id, &dma_output, &output_dva);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_PTR_EQ(test, (dma_addr_t *)param_set->output_dva_yuv, (dma_addr_t *)output_dva);
	KUNIT_EXPECT_PTR_EQ(test, (struct param_dma_output *)&param_set->dma_output_yuv,
		(struct param_dma_output *)dma_output);

	id = ITP_WDMA_MAX;
	ret = itp_hw_g_output_param(param_set, instance, id, &dma_output, &output_dva);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);
}

static void pablo_hw_api_itp_hw_s_dma_corex_id_kunit_test(struct kunit *test)
{
	u32 set_id = 0;
	struct pablo_common_dma_client dma = { 0 };

	itp_hw_s_dma_corex_id(&dma, set_id);
}

static void pablo_hw_api_itp_hw_s_rdma_init_kunit_test(struct kunit *test)
{
	int ret;
	u32 enable = 1, i;
	u32 set_id = COREX_DIRECT;
	struct pablo_common_dma_client dma = { 0 };
	struct param_dma_input input = { 0 };
	struct param_stripe_input stripe_input = { 0 };
	struct is_crop crop = { 0 };

	input.bitwidth = 8;

	for (i = ITP_RDMA_BYR; i < ITP_RDMA_MAX; i++) {
		dma.id = i;
		ret = itp_hw_s_rdma_init(test_ctx.test_addr, set_id, &dma, &input, &stripe_input, enable, &crop);
		KUNIT_EXPECT_EQ(test, ret, 0);
	}

	dma.id = ITP_RDMA_MAX;
	ret = itp_hw_s_rdma_init(test_ctx.test_addr, set_id, &dma, &input, &stripe_input, enable, &crop);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	enable = 0;
	ret = itp_hw_s_rdma_init(test_ctx.test_addr, set_id, &dma, &input, &stripe_input, enable, &crop);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_api_itp_hw_s_rdma_addr_kunit_test(struct kunit *test)
{
	int ret;
	struct pablo_common_dma_client dma = { 0 };
	dma_addr_t input_dva;
	u32 set_id = COREX_DIRECT;
	u32 id = ITP_RDMA_BYR;
	struct isp_param_set param_set = { 0 };

	ret = itp_hw_s_rdma_addr(test_ctx.test_addr, &dma, set_id, id, &param_set, &input_dva);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_api_itp_hw_s_rdma_act_clnt_kunit_test(struct kunit *test)
{
	int ret;
	u32 set_id = 0;
	u32 val;

	ITP_SET_R(test_ctx.test_addr, set_id, ITP_R_DMA_SIPUITP1P20P0_ACT_RD_CLNT_0, 0);

	ret = itp_hw_s_rdma_act_clnt(test_ctx.test_addr, set_id, ITP_RDMA_BYR);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_DMA_SIPUITP1P20P0_ACT_RD_CLNT_0);
	KUNIT_EXPECT_EQ(test, val, BIT(ITP_RDMA_BYR));

	ret = itp_hw_s_rdma_act_clnt(test_ctx.test_addr, set_id, ITP_RDMA_DRC);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_DMA_SIPUITP1P20P0_ACT_RD_CLNT_0);
	KUNIT_EXPECT_EQ(test, val, BIT(ITP_RDMA_BYR) | BIT(ITP_RDMA_DRC));

	ret = itp_hw_s_rdma_act_clnt(test_ctx.test_addr, set_id, ITP_RDMA_MAX);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);
}

static void pablo_hw_api_itp_hw_s_rdma_cluster_enable_kunit_test(struct kunit *test)
{
	int ret;
	u32 set_id = 0;
	u32 val;

	ret = itp_hw_s_rdma_cluster_enable(test_ctx.test_addr, set_id, ITP_RDMA_BYR);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_DMACLUSTER_SIPUITP1P20P0_READ_CLUSTER_1_CLIENT_ENABLE,
		ITP_F_DMACLUSTER_SIPUITP1P20P0_READ_CLUSTER_1_CLIENT_0_ENABLE);
	KUNIT_EXPECT_EQ(test, val, 1);

	ret = itp_hw_s_rdma_cluster_enable(test_ctx.test_addr, set_id, ITP_RDMA_DRC);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = ITP_GET_F(test_ctx.test_addr, set_id,
		ITP_R_DMACLUSTER_SIPUITP1P20P0_READ_CLUSTER_1_CLIENT_ENABLE,
		ITP_F_DMACLUSTER_SIPUITP1P20P0_READ_CLUSTER_1_CLIENT_1_ENABLE);
	KUNIT_EXPECT_EQ(test, val, 1);

	ret = itp_hw_s_rdma_act_clnt(test_ctx.test_addr, set_id, ITP_RDMA_MAX);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);
}

static void pablo_hw_api_itp_hw_s_wdma_init_kunit_test(struct kunit *test)
{
	int ret;
	u32 enable = 1;
	u32 set_id = 0;
	struct pablo_common_dma_client dma = { 0 };
	struct isp_param_set *param_set = &test_ctx.param_set;

	param_set->stripe_input.total_count = 0;
	dma.id = ITP_WDMA_YUV;
	ret = itp_hw_s_wdma_init(&dma, param_set, test_ctx.test_addr, set_id, enable);
	KUNIT_EXPECT_EQ(test, ret, 0);

	param_set->stripe_input.total_count = 2;
	param_set->stripe_input.left_margin = 320;
	param_set->stripe_input.right_margin = 320;
	param_set->dma_input.width = 320;
	ret = itp_hw_s_wdma_init(&dma, param_set, test_ctx.test_addr, set_id, enable);
	KUNIT_EXPECT_EQ(test, ret, 0);

	param_set->stripe_input.total_count = 0;
	ret = itp_hw_s_wdma_init(&dma, param_set, test_ctx.test_addr, set_id, enable);

	enable = 0;
	ret = itp_hw_s_wdma_init(&dma, param_set, test_ctx.test_addr, set_id, enable);
	KUNIT_EXPECT_EQ(test, ret, 0);

	dma.id = ITP_WDMA_MAX;
	ret = itp_hw_s_wdma_init(&dma, param_set, test_ctx.test_addr, set_id, enable);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);
}

static void pablo_hw_api_itp_hw_s_wdma_addr_kunit_test(struct kunit *test)
{
	int ret;
	struct pablo_common_dma_client dma = { 0 };

	ret = itp_hw_s_wdma_addr(&dma, test_ctx.test_addr);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_api_itp_hw_s_wdma_act_clnt_kunit_test(struct kunit *test)
{
	u32 set_id = 0;
	u32 val;

	itp_hw_s_wdma_act_clnt(test_ctx.test_addr, set_id);
	val = ITP_GET_R(test_ctx.test_addr, set_id, ITP_R_DMA_SIPUITP1P20P0_ACT_WR_CLNT_0);
	KUNIT_EXPECT_EQ(test, val, 0x2);
}

static void pablo_hw_api_itp_hw_s_wdma_cluster_enable_kunit_test(struct kunit *test)
{
	u32 set_id = 0, val;
	int ret;

	ret = itp_hw_s_wdma_cluster_enable(test_ctx.test_addr, set_id, ITP_WDMA_YUV);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = ITP_GET_R(test_ctx.test_addr, set_id,
		ITP_R_DMACLUSTER_SIPUITP1P20P0_WRITE_CLUSTER_1_CLIENT_ENABLE);
	KUNIT_EXPECT_EQ(test, val, 0x3);

	ret = itp_hw_s_wdma_cluster_enable(test_ctx.test_addr, set_id, ITP_WDMA_MAX);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);
}

static void pablo_hw_api_itp_hw_g_dma_max_cnt_kunit_test(struct kunit *test)
{
	int ret;

	ret = itp_hw_g_rdma_max_cnt();
	KUNIT_EXPECT_EQ(test, ret, ITP_RDMA_MAX);

	ret = itp_hw_g_wdma_max_cnt();
	KUNIT_EXPECT_EQ(test, ret, ITP_WDMA_MAX);
}

static void pablo_hw_api_itp_hw_update_param_kunit_test(struct kunit *test)
{
	struct isp_param src;
	struct isp_param_set *param_set = &test_ctx.param_set;

	IS_DECLARE_PMAP(pmap);

	src.dma_input.cmd = 1;
	src.drc_input.cmd = 1;
	src.otf_output.cmd = 1;
	src.dma_output.cmd = 1;
	src.stripe_input.total_count = 1;
	param_set->dma_input.cmd = 0;
	param_set->dma_input_drc.cmd = 0;
	param_set->otf_output.cmd = 0;
	param_set->dma_output_yuv.cmd = 0;
	param_set->stripe_input.total_count = 0;

	itp_hw_update_param(&src, pmap, param_set);
	KUNIT_EXPECT_NE(test, src.dma_input.cmd, param_set->dma_input.cmd);
	KUNIT_EXPECT_NE(test, src.drc_input.cmd, param_set->dma_input_drc.cmd);
	KUNIT_EXPECT_NE(test, src.otf_output.cmd, param_set->otf_output.cmd);
	KUNIT_EXPECT_NE(test, src.dma_output.cmd, param_set->dma_output_yuv.cmd);
	KUNIT_EXPECT_NE(test, src.stripe_input.total_count, param_set->stripe_input.total_count);

	set_bit(PARAM_ISP_DMA_INPUT, pmap);
	set_bit(PARAM_ISP_RDMA_DRC, pmap);
	set_bit(PARAM_ISP_OTF_OUTPUT, pmap);
	set_bit(PARAM_ISP_WDMA_OUTPUT, pmap);
	set_bit(PARAM_ISP_STRIPE_INPUT, pmap);

	itp_hw_update_param(&src, pmap, param_set);
	KUNIT_EXPECT_EQ(test, src.dma_input.cmd, param_set->dma_input.cmd);
	KUNIT_EXPECT_EQ(test, src.drc_input.cmd, param_set->dma_input_drc.cmd);
	KUNIT_EXPECT_EQ(test, src.otf_output.cmd, param_set->otf_output.cmd);
	KUNIT_EXPECT_EQ(test, src.dma_output.cmd, param_set->dma_output_yuv.cmd);
	KUNIT_EXPECT_EQ(test, src.stripe_input.total_count, param_set->stripe_input.total_count);
}

static void pablo_hw_api_itp_hw_g_dma_param_ptr_kunit_test(struct kunit *test)
{
	struct is_frame *dma_frame = &test_ctx.frame;
	struct isp_param_set *param_set = &test_ctx.param_set;
	struct param_dma_input *pdi;
	struct param_dma_output *pdo;
	dma_addr_t *dma_frame_dva;
	dma_addr_t *param_set_dva;
	int ret;
	char *name;

	name = __getname();

	/* RDMA */
	ret = itp_hw_g_rdma_param_ptr(ITP_RDMA_BYR, dma_frame, param_set, name,
				       &dma_frame_dva, &pdi, &param_set_dva);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_PTR_EQ(
		test, (dma_addr_t *)dma_frame_dva, (dma_addr_t *)dma_frame->dvaddr_buffer);
	KUNIT_EXPECT_PTR_EQ(test, (struct param_dma_input *)pdi,
		(struct param_dma_input *)&param_set->dma_input);
	KUNIT_EXPECT_PTR_EQ(
		test, (dma_addr_t *)param_set_dva, (dma_addr_t *)param_set->input_dva);

	ret = itp_hw_g_rdma_param_ptr(ITP_RDMA_DRC, dma_frame, param_set, name,
				       &dma_frame_dva, &pdi, &param_set_dva);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_PTR_EQ(
		test, (dma_addr_t *)dma_frame_dva, (dma_addr_t *)dma_frame->dva_itp_drc);
	KUNIT_EXPECT_PTR_EQ(test, (struct param_dma_input *)pdi,
		(struct param_dma_input *)&param_set->dma_input_drc);
	KUNIT_EXPECT_PTR_EQ(
		test, (dma_addr_t *)param_set_dva, (dma_addr_t *)param_set->input_dva_drc);

	ret = itp_hw_g_rdma_param_ptr(ITP_RDMA_MAX, dma_frame, param_set, name,
				       &dma_frame_dva, &pdi, &param_set_dva);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	/* WDMA */
	ret = itp_hw_g_wdma_param_ptr(ITP_WDMA_YUV, dma_frame, param_set, name,
				       &dma_frame_dva, &pdo, &param_set_dva);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_PTR_EQ(
		test, (dma_addr_t *)dma_frame_dva, (dma_addr_t *)dma_frame->dva_itp_yuv);
	KUNIT_EXPECT_PTR_EQ(test, (struct param_dma_output *)pdo,
		(struct param_dma_output *)&param_set->dma_output_yuv);
	KUNIT_EXPECT_PTR_EQ(
		test, (dma_addr_t *)param_set_dva, (dma_addr_t *)param_set->output_dva_yuv);

	ret = itp_hw_g_wdma_param_ptr(ITP_WDMA_MAX, dma_frame, param_set, name,
				       &dma_frame_dva, &pdo, &param_set_dva);
	KUNIT_EXPECT_EQ(test, ret, -EINVAL);

	__putname(name);
}

static void pablo_hw_api_itp_hw_s_crc_kunit_test(struct kunit *test)
{
	u32 seed = 0;

	itp_hw_s_crc(test_ctx.test_addr, seed);
}

static struct kunit_case pablo_hw_api_itp_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_api_itp_g_int_status_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_is_occurred0_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_rdma_create_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_wdma_create_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_s_reset_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_wait_idle_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_s_corex_init_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_s_init_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_s_oneshot_enable_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_s_core_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_s_bypass_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_s_drc_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_s_face_region_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_s_crop_size_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_s_module_size_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_dump_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_dma_dump_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_g_input_param_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_g_output_param_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_s_dma_corex_id_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_s_rdma_init_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_s_rdma_addr_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_s_rdma_act_clnt_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_s_rdma_cluster_enable_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_s_wdma_init_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_s_wdma_addr_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_s_wdma_act_clnt_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_s_wdma_cluster_enable_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_g_dma_max_cnt_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_update_param_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_g_dma_param_ptr_kunit_test),
	KUNIT_CASE(pablo_hw_api_itp_hw_s_crc_kunit_test),
	{},
};

static int pablo_hw_api_itp_kunit_test_init(struct kunit *test)
{
	test_ctx.test_addr = kunit_kzalloc(test, 0x8000, 0);
	struct isp_param_set *param_set = &test_ctx.param_set;

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_ctx.test_addr);

	/* coutfifo */
	param_set->otf_output.cmd = 1;
	param_set->otf_output.width = 320;
	param_set->otf_output.height = 240;

	/* rdma */
	param_set->dma_input.cmd = 1;
	param_set->dma_input.width = 320;
	param_set->dma_input.height = 240;
	param_set->dma_input.order = 1;

	return 0;
}

static void pablo_hw_api_itp_kunit_test_exit(struct kunit *test)
{
	kunit_kfree(test, test_ctx.test_addr);
	memset(&test_ctx, 0, sizeof(struct itp_test_ctx));
}

struct kunit_suite pablo_hw_api_itp_kunit_test_suite = {
	.name = "pablo-hw-api-itp-v14_30-kunit-test",
	.init = pablo_hw_api_itp_kunit_test_init,
	.exit = pablo_hw_api_itp_kunit_test_exit,
	.test_cases = pablo_hw_api_itp_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_api_itp_kunit_test_suite);

MODULE_LICENSE("GPL");

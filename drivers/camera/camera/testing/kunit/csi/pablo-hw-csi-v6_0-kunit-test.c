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
#include "is-hw-api-csi.h"
#include "is-device-csi.h"
#include "is-device-sensor.h"
#include "csi/is-hw-csi-v6_0.h"
#include "is-hw.h"

#define DMA_INPUT_MUX_NUM	5

/*
 * [00]: OTF0 VC0~3
 * ...
 * [08]: OTF0 VC2~5
 * ...
 */
#define DMA_MUX_VAL_BASE_LC_0_3		0x0
#define DMA_MUX_VAL_BASE_LC_2_5		0x8

/* Define the test cases. */
static void pablo_hw_csi_bns_dump_kunit_test(struct kunit *test)
{
	int ret;
	void *test_addr = NULL;
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, func);
	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, func->csi_hw_bns_dump);

	ret = func->csi_hw_bns_dump(test_addr, IS_REG_DUMP_TO_KLOG);
	KUNIT_EXPECT_EQ(test, ret, -EFAULT);

	test_addr = kunit_kzalloc(test, 0x8000, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_addr);
	ret = func->csi_hw_bns_dump(test_addr, IS_REG_DUMP_TO_KLOG);
	KUNIT_EXPECT_EQ(test, ret, 0);

	kunit_kfree(test, test_addr);
}

static void pablo_hw_csi_clear_fro_count_kunit_test(struct kunit *test)
{
	int ret;
	void *test_addr = NULL;
	void *test_addr2 = NULL;
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, func);
	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, func->csi_hw_clear_fro_count);

	ret = func->csi_hw_clear_fro_count(test_addr, test_addr2);
	KUNIT_EXPECT_EQ(test, ret, -EFAULT);

	test_addr = kunit_kzalloc(test, 0x8000, 0);
	test_addr2 = kunit_kzalloc(test, 0x8000, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_addr);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_addr2);
	ret = func->csi_hw_clear_fro_count(test_addr, test_addr2);
	KUNIT_EXPECT_EQ(test, ret, 0);

	kunit_kfree(test, test_addr);
	kunit_kfree(test, test_addr2);
}

static void pablo_hw_csi_fro_dump_kunit_test(struct kunit *test)
{
	int ret;
	void *test_addr = NULL;
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, func);
	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, func->csi_hw_fro_dump);

	ret = func->csi_hw_fro_dump(test_addr, IS_REG_DUMP_TO_KLOG);
	KUNIT_EXPECT_EQ(test, ret, -EFAULT);

	test_addr = kunit_kzalloc(test, 0x8000, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_addr);
	ret = func->csi_hw_fro_dump(test_addr, IS_REG_DUMP_TO_KLOG);
	KUNIT_EXPECT_EQ(test, ret, 0);

	kunit_kfree(test, test_addr);
}

static void pablo_hw_csi_g_dam_common_frame_id_kunit_test(struct kunit *test)
{
	int ret;
	u32 batch_num = 1;
	u32 frame_id[2] = { 0 };
	void *test_addr = kunit_kzalloc(test, 0x8000, 0);
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_addr);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, func);
	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, func->csi_hw_g_dma_common_frame_id);

	ret = func->csi_hw_g_dma_common_frame_id(test_addr, batch_num, frame_id);
	KUNIT_EXPECT_EQ(test, ret, -ENOEXEC);

	batch_num = 8;
	*(u32 *)(test_addr +
		csi_dma_cmn_regs[CSIS_DMA_CMN_R_CSIS_CMN_FRO_PREV_FRAME_ID0].sfr_offset) = 0x23333333;

	ret = func->csi_hw_g_dma_common_frame_id(test_addr, batch_num, frame_id);
	KUNIT_EXPECT_EQ(test, ret, (int)0);
	KUNIT_EXPECT_EQ(test, frame_id[0], (u32)0x33333332);
	KUNIT_EXPECT_EQ(test, frame_id[1], (u32)0x0);

	batch_num = 16;
	*(u32 *)(test_addr +
		csi_dma_cmn_regs[CSIS_DMA_CMN_R_CSIS_CMN_FRO_PREV_FRAME_ID0].sfr_offset) = 0x23333333;
	*(u32 *)(test_addr +
		csi_dma_cmn_regs[CSIS_DMA_CMN_R_CSIS_CMN_FRO_PREV_FRAME_ID1].sfr_offset) = 0x45555555;
	ret = func->csi_hw_g_dma_common_frame_id(test_addr, batch_num, frame_id);
	KUNIT_EXPECT_EQ(test, ret, (int)0);
	KUNIT_EXPECT_EQ(test, frame_id[0], (u32)0x55555554);
	KUNIT_EXPECT_EQ(test, frame_id[1], (u32)0x55555555);

	kunit_kfree(test, test_addr);
}

static void pablo_hw_csi_g_irq_src_kunit_test(struct kunit *test)
{
	int ret;
	struct csis_irq_src irq_src = { 0 };
	bool clear = true;
	u32 fs_int_src = 0xAA;
	u32 fe_int_src = 0xBB;
	u32 line_end = 0xCC;
	void *test_addr = kunit_kzalloc(test, 0x8000, 0);
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_addr);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, func);
	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, func->csi_hw_g_irq_src);

	*(u32 *)(test_addr + csi_regs[CSIS_R_FS_INT_SRC].sfr_offset) = fs_int_src;
	*(u32 *)(test_addr + csi_regs[CSIS_R_FE_INT_SRC].sfr_offset) = fe_int_src;
	*(u32 *)(test_addr + csi_regs[CSIS_R_LINE_END].sfr_offset) = line_end;
	*(u32 *)(test_addr + csi_regs[CSIS_R_ERR_LOST_FS].sfr_offset) = 0xF;
	*(u32 *)(test_addr + csi_regs[CSIS_R_ERR_LOST_FE].sfr_offset) = 0xF;
	*(u32 *)(test_addr + csi_regs[CSIS_R_ERR_VRESOL].sfr_offset) = 0xF;
	*(u32 *)(test_addr + csi_regs[CSIS_R_ERR_HRESOL].sfr_offset) = 0xF;
	*(u32 *)(test_addr + csi_regs[CSIS_R_CSIS_INT_SRC0].sfr_offset) = CSIS_IRQ_MASK0;
	*(u32 *)(test_addr + csi_regs[CSIS_R_CSIS_INT_SRC1].sfr_offset) = CSIS_IRQ_MASK1;

	ret = func->csi_hw_g_irq_src(test_addr, &irq_src, clear);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, irq_src.err_flag, (bool)true);
	KUNIT_EXPECT_EQ(test, irq_src.otf_start, fs_int_src);
	KUNIT_EXPECT_EQ(test, irq_src.otf_end, fe_int_src);
	KUNIT_EXPECT_EQ(test, irq_src.line_end, line_end);
	KUNIT_EXPECT_EQ(test, irq_src.err_id[0], (ulong)0xFFFF);

	*(u32 *)(test_addr + csi_regs[CSIS_R_CSIS_INT_SRC0].sfr_offset) = 0x0;
	*(u32 *)(test_addr + csi_regs[CSIS_R_CSIS_INT_SRC1].sfr_offset) = 0x0;
	ret = func->csi_hw_g_irq_src(test_addr, &irq_src, clear);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, irq_src.err_flag, (bool)false);

	kunit_kfree(test, test_addr);
}

static void pablo_hw_csi_g_frame_ptr_kunit_test(struct kunit *test)
{
	u32 frame_ptr;
	u32 vc = 0;
	u32 f_no;
	void *test_addr = kunit_kzalloc(test, 0x8000, 0);
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_addr);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, func);
	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, func->csi_hw_g_frameptr);

	for(f_no = 0; f_no < 0x1F; f_no++) {
		*(u32 *)(test_addr + csi_dmax_chx_regs[CSIS_DMAX_CHX_R_ACT_CTRL].sfr_offset) = f_no << 2;
		frame_ptr = func->csi_hw_g_frameptr(test_addr, vc);
		KUNIT_EXPECT_EQ(test, frame_ptr, f_no);
	}

	kunit_kfree(test, test_addr);
}

static void pablo_hw_csi_g_output_cur_dma_enable_kunit_test(struct kunit *test)
{
	bool enable;
	void *test_addr = kunit_kzalloc(test, 0x8000, 0);
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_addr);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, func);
	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, func->csi_hw_g_output_cur_dma_enable);

	*(u32 *)(test_addr + csi_dmax_chx_regs[CSIS_DMAX_CHX_R_ACT_CTRL].sfr_offset) = 0x0;
	enable = func->csi_hw_g_output_cur_dma_enable(test_addr);
	KUNIT_EXPECT_EQ(test, enable, (bool)false);

	*(u32 *)(test_addr + csi_dmax_chx_regs[CSIS_DMAX_CHX_R_ACT_CTRL].sfr_offset) = 0x1;
	enable = func->csi_hw_g_output_cur_dma_enable(test_addr);
	KUNIT_EXPECT_EQ(test, enable, (bool)true);

	kunit_kfree(test, test_addr);
}

static void pablo_hw_csi_reset_bns_kunit_test(struct kunit *test)
{
	u32 val;
	void *test_addr = kunit_kzalloc(test, 0x8000, 0);
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_addr);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, func);
	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, func->csi_hw_reset_bns);

	func->csi_hw_reset_bns(test_addr);

	val = *(u32 *)(test_addr + csi_bns_regs[CSIS_BNS_R_BYR_BNS_BYPASS].sfr_offset);
	KUNIT_EXPECT_EQ(test, val, (u32)0x1);

	kunit_kfree(test, test_addr);
}

static void pablo_hw_csi_s_bns_ch_kunit_test(struct kunit *test)
{
	u32 ch, val, otf_ch_max = 4;
	void *test_addr = kunit_kzalloc(test, 0x8000, 0);
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_addr);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, func);
	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, func->csi_hw_s_bns_ch);

	for (ch = 0; ch < otf_ch_max; ch++) {
		func->csi_hw_s_bns_ch(test_addr, ch);
		val = *(u32 *)(test_addr);
		KUNIT_EXPECT_EQ(test, ch, val);
	}

	kunit_kfree(test, test_addr);
}

static void pablo_hw_csi_s_dma_common_pattern_kunit_test(struct kunit *test)
{
	int ret;
	int clk_mhz;
	int vvalid;
	int vblank;
	int vblank_size;
	u32 width = 1920;
	u32 height = 1080;
	u32 fps = 30;
	u32 clk = 24000000;
	u32 hblank = 0xFF;
	u32 v_to_hblank = 0x14;
	u32 h_to_vblank = 0x28;
	u32 val;
	void *test_addr = kunit_kzalloc(test, 0x8000, 0);
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_addr);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, func);
	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, func->csi_hw_s_dma_common_pattern_enable);
	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, func->csi_hw_s_dma_common_pattern_disable);

	ret = func->csi_hw_s_dma_common_pattern_enable(test_addr, width, height, fps, clk);
	KUNIT_EXPECT_EQ(test, ret, 0);

	val = *(u32 *)(test_addr +
		csi_dma_cmn_regs[CSIS_DMA_CMN_R_CSIS_CMN_TEST_PATTERN_CTRL].sfr_offset);
	KUNIT_EXPECT_EQ(test, hblank, (u32)((val >> 8) & 0xFF));
	KUNIT_EXPECT_EQ(test, v_to_hblank, (u32)(val >> 16) & 0xFF);
	KUNIT_EXPECT_EQ(test, h_to_vblank, (u32)(val & 0xFF));

	val = *(u32 *)(test_addr +
		csi_dma_cmn_regs[CSIS_DMA_CMN_R_CSIS_CMN_TEST_PATTERN_SIZE].sfr_offset);
	KUNIT_EXPECT_EQ(test, width / 2, (u32)(val & 0x3FFF));
	KUNIT_EXPECT_EQ(test, height, (u32)((val >> 16) & 0x3FFF));

	clk_mhz = clk / 1000000;
	vvalid = (width * height) / (clk_mhz * 2);
	vblank = ((1000000 / fps) - vvalid);
	if (vblank < 0)
		vblank = 1000; /* 1000 us */
	vblank_size = vblank * clk_mhz;

	val = *(u32 *)(test_addr +
		csi_dma_cmn_regs[CSIS_DMA_CMN_R_CSIS_CMN_TEST_PATTERN_ON].sfr_offset);
	KUNIT_EXPECT_EQ(test, (u32)(val >> 31), (u32)1);
	KUNIT_EXPECT_EQ(test, (u32)(val >> 30) & 0x1, (u32)1);
	KUNIT_EXPECT_EQ(test, (u32)(val & 0x3FFFFFFF), (u32)vblank_size);

	/* error return check */
	width = 1;
	ret = func->csi_hw_s_dma_common_pattern_enable(test_addr, width, height, fps, clk);
	KUNIT_EXPECT_EQ(test, ret, (int)-EINVAL);

	func->csi_hw_s_dma_common_pattern_disable(test_addr);
	val = *(u32 *)(test_addr +
		csi_dma_cmn_regs[CSIS_DMA_CMN_R_CSIS_CMN_TEST_PATTERN_ON].sfr_offset);
	KUNIT_EXPECT_EQ(test, (u32)(val >> 31), (u32)0);

	kunit_kfree(test, test_addr);
}

static void pablo_hw_csi_hw_s_dma_input_mux(struct kunit *test)
{
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();
	void *reg_mux = kunit_kzalloc(test, sizeof(u32), 0);
	u32 otf_ch = 2;
	u32 bns_dma_mux_val = 0x24;
	u32 otf_out_id, val;
	u32 mux_val_base;
	struct csis_dma_mux_info dmi;

	/* Case 1. CSIS OTF out -> WDMA */
	dmi.csi_ch = 0;
	dmi.wdma_ch = 0;
	dmi.otf_ch = otf_ch;
	dmi.scaler_en = false;
	for (otf_out_id = CSI_OTF_OUT_SINGLE; otf_out_id < CSI_OTF_OUT_CH_NUM; otf_out_id++) {
		if (otf_out_id == CSI_OTF_OUT_SINGLE || otf_out_id == CSI_OTF_OUT_SHORT)
			mux_val_base = DMA_MUX_VAL_BASE_LC_0_3;
		else /* CSI_OTF_OUT_MID */
			mux_val_base = DMA_MUX_VAL_BASE_LC_2_5;

		dmi.otf_out_id = otf_out_id;

		func->csi_hw_s_dma_input_mux(reg_mux, &dmi);
		val = *(u32 *)(reg_mux);
		KUNIT_EXPECT_EQ(test, mux_val_base + otf_ch, val);
	}

	/* Case 2. CSIS OTF out -> BNS -> WDMA */
	dmi.scaler_en = true;
	dmi.mux_val = bns_dma_mux_val;
	dmi.scaler_type = CSIS_SCALER_TYPE_BNS;

	func->csi_hw_s_dma_input_mux(reg_mux, &dmi);
	val = *(u32 *)(reg_mux);
	KUNIT_EXPECT_EQ(test, bns_dma_mux_val, val);

	/* Case 3. CSIS OTF out -> MCB -> WDMA */
	dmi.scaler_type = CSIS_SCALER_TYPE_MCB;

	func->csi_hw_s_dma_input_mux(reg_mux, &dmi);
	val = *(u32 *)(reg_mux);
	KUNIT_EXPECT_EQ(test, bns_dma_mux_val + otf_ch, val);

	kunit_kfree(test, reg_mux);
}

static void pablo_hw_csi_hw_s_init_input_mux(struct kunit *test)
{
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();
	void *reg_mux = kunit_kzalloc(test, sizeof(u32), 0);
	u32 wdma_ch, val;

	for (wdma_ch = 0; wdma_ch < DMA_INPUT_MUX_NUM; wdma_ch++) {
		func->csi_hw_s_init_input_mux(reg_mux, wdma_ch);
		val = *(u32 *)(reg_mux);
		KUNIT_EXPECT_EQ(test, 0xFFFFFFFF, val);
	}

	kunit_kfree(test, reg_mux);
}

static void pablo_hw_csi_hw_s_sbwc_ctrl(struct kunit *test)
{
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();
	void *reg_mux = kunit_kzalloc(test, 0x8000, 0);
	u32 sbwc_en, sbwc_type, comp_64b_align, val;

	sbwc_en = 1;
	sbwc_type = DMA_INPUT_SBWC_LOSSYLESS_32B;
	comp_64b_align = 0;

	func->csi_hw_s_sbwc_ctrl(reg_mux, sbwc_en, sbwc_type, comp_64b_align);

	val = *(u32 *)(reg_mux + csi_dmax_regs[CSIS_DMAX_R_SBWC_CTRL].sfr_offset);
	KUNIT_EXPECT_EQ(test, val, (u32)0x1);


	sbwc_en = 1;
	sbwc_type = DMA_INPUT_SBWC_LOSSYLESS_64B;
	comp_64b_align = 1;

	func->csi_hw_s_sbwc_ctrl(reg_mux, sbwc_en, sbwc_type, comp_64b_align);

	val = *(u32 *)(reg_mux + csi_dmax_regs[CSIS_DMAX_R_SBWC_CTRL].sfr_offset);
	KUNIT_EXPECT_EQ(test, val, (u32)0xd);

	kunit_kfree(test, reg_mux);
}

static void pablo_hw_csi_hw_s_config_sbwc_kunit_test(struct kunit *test)
{
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();
	struct is_camif_wdma *wdma;
	u32 test_result;
	int flags = 0;

	wdma = kunit_kzalloc(test, sizeof(struct is_camif_wdma), GFP_KERNEL);
	wdma->regs_ctl = kunit_kmalloc(test, SZ_64K, flags);
	test_result = func->csi_hw_s_config_sbwc(2040, wdma->regs_ctl, 0);
	KUNIT_EXPECT_EQ(test, test_result, DMA_OUTPUT_SBWC_DISABLE);
	kunit_kfree(test, wdma->regs_ctl);
	kunit_kfree(test, wdma);
}

static bool hw_get_dma_fmt(
	struct kunit *test, u32 hwformat, u32 pack_fmt, u32 unpack_fmt, u32 pack_bitwdt)
{
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();
	u32 dma_format, bitwidth, bpp, dim;
	bool pack_flag = false, unpack_flag = false;
	bool pack;

	pack = true;
	func->csi_hw_get_dma_fmt(hwformat, pack, &dma_format, &bitwidth, &bpp, &dim);
	KUNIT_EXPECT_EQ(test, dma_format, pack_fmt);
	KUNIT_EXPECT_EQ(test, bitwidth, pack_bitwdt);
	KUNIT_EXPECT_EQ(test, bpp, pack_bitwdt);
	if (pack_bitwdt == 8)
		KUNIT_EXPECT_EQ(test, dim, CSIS_REG_DMA_1D_DMA);
	else
		KUNIT_EXPECT_EQ(test, dim, CSIS_REG_DMA_2D_DMA);
	if (dma_format == pack_fmt && bitwidth == pack_bitwdt)
		pack_flag = true;

	pack = false;
	func->csi_hw_get_dma_fmt(hwformat, pack, &dma_format, &bitwidth, &bpp, &dim);
	KUNIT_EXPECT_EQ(test, dma_format, unpack_fmt);
	KUNIT_EXPECT_EQ(test, bitwidth, 16);
	KUNIT_EXPECT_EQ(test, bpp, pack_bitwdt);
	KUNIT_EXPECT_EQ(test, dim, CSIS_REG_DMA_2D_DMA);
	if (dma_format == unpack_fmt && bitwidth == 16)
		unpack_flag = true;

	if (pack_flag && unpack_flag)
		return true;

	return false;
}

static void pablo_hw_csi_hw_get_dma_fmt_kunit_test(struct kunit *test)
{
	bool flag;

	/* RAW8 */
	flag = hw_get_dma_fmt(test, HW_FORMAT_RAW8, CSIS_DMA_FMT_U8BIT_PACK,
		CSIS_DMA_FMT_U8BIT_UNPACK_MSB_ZERO, 8);
	set_utc_result(KUTC_S_FMT_RAW8, UTC_ID_FMT_RAW8, flag == true);

	/* RAW10 */
	flag = hw_get_dma_fmt(test, HW_FORMAT_RAW10, CSIS_DMA_FMT_U10BIT_PACK,
		CSIS_DMA_FMT_U10BIT_UNPACK_MSB_ZERO, 10);
	set_utc_result(KUTC_S_FMT_RAW10, UTC_ID_FMT_RAW10, flag == true);

	/* RAW12 */
	flag = hw_get_dma_fmt(test, HW_FORMAT_RAW12, CSIS_DMA_FMT_U12BIT_PACK,
		CSIS_DMA_FMT_U12BIT_UNPACK_MSB_ZERO, 12);
	set_utc_result(KUTC_S_FMT_RAW12, UTC_ID_FMT_RAW12, flag == true);
}

static void pablo_hw_csi_hw_s_fmt_dma_kunit_test(struct kunit *test)
{
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();
	struct is_camif_wdma *wdma;
	int flags = 0;
	u32 dim = CSIS_REG_DMA_2D_DMA;
	u32 dma_format = CSIS_DMA_FMT_U10BIT_PACK;
	u32 width = 4000, height = 3000;
	u32 stride = width * 10 / 8;
	u32 cr_fmt, cr_resol, cr_stride;

	wdma = kunit_kzalloc(test, sizeof(struct is_camif_wdma), GFP_KERNEL);
	wdma->regs_vc[0] = kunit_kmalloc(test, SZ_64K, flags);

	func->csi_hw_s_fmt_dma(wdma->regs_vc[0], dim, dma_format, width, height, stride);

	cr_fmt = is_hw_get_reg(wdma->regs_vc[0], &csi_dmax_chx_regs[CSIS_DMAX_CHX_R_FMT]);
	KUNIT_EXPECT_EQ(test, cr_fmt, (dim << 6) | dma_format);

	cr_resol = is_hw_get_reg(wdma->regs_vc[0], &csi_dmax_chx_regs[CSIS_DMAX_CHX_R_RESOL]);
	KUNIT_EXPECT_EQ(test, cr_resol, (height << 16) | ALIGN(width, 8));

	cr_stride = is_hw_get_reg(wdma->regs_vc[0], &csi_dmax_chx_regs[CSIS_DMAX_CHX_R_STRIDE]);
	KUNIT_EXPECT_EQ(test, cr_stride, stride);

	kunit_kfree(test, wdma->regs_vc[0]);
	kunit_kfree(test, wdma);
}

static void pablo_hw_csi_hw_s_config_dma_kunit_tes(struct kunit *test)
{
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();
	struct is_vci_config vci_config;
	u32 width = 2040;
	struct is_camif_wdma *wdma;
	int flags = 0;
	int test_result;
	bool pack = true;

	wdma = kunit_kzalloc(test, sizeof(struct is_camif_wdma), GFP_KERNEL);
	wdma->regs_ctl = kunit_kmalloc(test, SZ_64K, flags);
	wdma->regs_vc[0] = kunit_kmalloc(test, SZ_64K, flags);
	vci_config.hwformat = HW_FORMAT_RAW10;
	vci_config.width = width;
	test_result = func->csi_hw_s_config_dma(wdma->regs_ctl, wdma->regs_vc[0], 0, &vci_config,
						pack, NONE);
	KUNIT_EXPECT_EQ(test, test_result, 0);
	KUNIT_EXPECT_EQ(test, vci_config.stride, ALIGN(width * 10 / 8, 32));
	kunit_kfree(test, wdma->regs_vc[0]);
	kunit_kfree(test, wdma->regs_ctl);
	kunit_kfree(test, wdma);
}

static struct kunit_case pablo_hw_csi_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_csi_bns_dump_kunit_test),
	KUNIT_CASE(pablo_hw_csi_clear_fro_count_kunit_test),
	KUNIT_CASE(pablo_hw_csi_fro_dump_kunit_test),
	KUNIT_CASE(pablo_hw_csi_g_dam_common_frame_id_kunit_test),
	KUNIT_CASE(pablo_hw_csi_g_irq_src_kunit_test),
	KUNIT_CASE(pablo_hw_csi_g_frame_ptr_kunit_test),
	KUNIT_CASE(pablo_hw_csi_g_output_cur_dma_enable_kunit_test),
	KUNIT_CASE(pablo_hw_csi_reset_bns_kunit_test),
	KUNIT_CASE(pablo_hw_csi_s_bns_ch_kunit_test),
	KUNIT_CASE(pablo_hw_csi_s_dma_common_pattern_kunit_test),
	KUNIT_CASE(pablo_hw_csi_hw_s_dma_input_mux),
	KUNIT_CASE(pablo_hw_csi_hw_s_init_input_mux),
	KUNIT_CASE(pablo_hw_csi_hw_s_sbwc_ctrl),
	KUNIT_CASE(pablo_hw_csi_hw_s_config_sbwc_kunit_test),
	KUNIT_CASE(pablo_hw_csi_hw_get_dma_fmt_kunit_test),
	KUNIT_CASE(pablo_hw_csi_hw_s_fmt_dma_kunit_test),
	KUNIT_CASE(pablo_hw_csi_hw_s_config_dma_kunit_tes),
	{},
};

struct kunit_suite pablo_hw_csi_kunit_test_suite = {
	.name = "pablo-hw-csi-v6_0-kunit-test",
	.test_cases = pablo_hw_csi_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_csi_kunit_test_suite);

MODULE_LICENSE("GPL");

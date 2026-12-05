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

#include "pablo-kunit-test.h"
#include "is-hw-api-csi.h"
#include "is-device-csi.h"
#include "is-device-sensor.h"
#include "csi/is-hw-csi-v5_4_3.h"
#include "is-hw.h"

#define DMA_INPUT_MUX_NUM	2

static void pablo_hw_csi_clear_fro_count_kunit_test(struct kunit *test)
{
	void *test_addr = kunit_kzalloc(test, 0x8000, 0);
	void *test_addr2 = kunit_kzalloc(test, 0x8000, 0);
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_addr);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_addr2);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, func);

	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, func->csi_hw_clear_fro_count);

	func->csi_hw_clear_fro_count(test_addr, test_addr2);

	kunit_kfree(test, test_addr);
	kunit_kfree(test, test_addr2);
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
	KUNIT_EXPECT_EQ(test, irq_src.err_id[0], (ulong)0xF3FF);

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
	void *test_addr = kunit_kzalloc(test, 0x8000, 0);
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_addr);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, func);

	KUNIT_EXPECT_NOT_ERR_OR_NULL(test, func->csi_hw_g_frameptr);

	frame_ptr = func->csi_hw_g_frameptr(test_addr, vc);
	KUNIT_EXPECT_EQ(test, frame_ptr, (u32)0);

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

	*(u32 *)(test_addr + csi_vcdma_regs[CSIS_R_DMA_N_ACT_CTRL].sfr_offset) = 0x0;
	enable = func->csi_hw_g_output_cur_dma_enable(test_addr);
	KUNIT_EXPECT_EQ(test, enable, (bool)false);

	*(u32 *)(test_addr + csi_vcdma_regs[CSIS_R_DMA_N_ACT_CTRL].sfr_offset) = 0x1;
	enable = func->csi_hw_g_output_cur_dma_enable(test_addr);
	KUNIT_EXPECT_EQ(test, enable, (bool)true);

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
	u32 hblank = 70;
	u32 v_to_hblank = 0x80;
	u32 h_to_vblank = 0x40;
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
		csi_dma_regs[CSIS_DMA_R_TEST_PATTERN_CTRL].sfr_offset);
	KUNIT_EXPECT_EQ(test, hblank, (u32)((val >> 8) & 0xFF));
	KUNIT_EXPECT_EQ(test, v_to_hblank, (u32)(val >> 16) & 0xFF);
	KUNIT_EXPECT_EQ(test, h_to_vblank, (u32)(val & 0xFF));

	val = *(u32 *)(test_addr +
		csi_dma_regs[CSIS_DMA_R_TEST_PATTERN_SIZE].sfr_offset);
	KUNIT_EXPECT_EQ(test, width, (u32)(val & 0x3FFF));
	KUNIT_EXPECT_EQ(test, height, (u32)((val >> 16) & 0x3FFF));

	clk_mhz = clk / 1000000;
	vvalid = (width * height) / (clk_mhz * 2);
	vblank = ((1000000 / fps) - vvalid);
	if (vblank < 0)
		vblank = 1000; /* 1000 us */
	vblank_size = vblank * clk_mhz;

	val = *(u32 *)(test_addr +
		csi_dma_regs[CSIS_DMA_R_TEST_PATTERN_ON].sfr_offset);
	KUNIT_EXPECT_EQ(test, (u32)(val >> 31), (u32)1);
	KUNIT_EXPECT_EQ(test, (u32)(val >> 30) & 0x1, (u32)1);
	KUNIT_EXPECT_EQ(test, (u32)(val & 0x3FFFFFFF), (u32)vblank_size);

	/* error return check */
	width = 1;
	ret = func->csi_hw_s_dma_common_pattern_enable(test_addr, width, height, fps, clk);
	KUNIT_EXPECT_EQ(test, ret, (int)-EINVAL);

	func->csi_hw_s_dma_common_pattern_disable(test_addr);
	val = *(u32 *)(test_addr +
		csi_dma_regs[CSIS_DMA_R_TEST_PATTERN_ON].sfr_offset);
	KUNIT_EXPECT_EQ(test, (u32)(val >> 31), (u32)0);

	kunit_kfree(test, test_addr);
}

static void pablo_hw_csi_hw_s_dma_input_mux(struct kunit *test)
{
	struct pablo_kunit_hw_csi_func *func = pablo_kunit_get_hw_csi_test();
	void *reg_mux = kunit_kzalloc(test, 0x8000, 0);
	u32 csi_ch = 3;
	u32 val;
	struct csis_dma_mux_info dmi;

	dmi.csi_ch = csi_ch;
	dmi.wdma_ch = 0;
	dmi.otf_ch = 2;
	dmi.scaler_en = false;

	/* csi->ch ---> wdma_ch */
	func->csi_hw_s_dma_input_mux(reg_mux, &dmi);
	val = readl(reg_mux);
	KUNIT_EXPECT_EQ(test, val, csi_ch);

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
		KUNIT_EXPECT_EQ(test, wdma_ch, val);
	}

	kunit_kfree(test, reg_mux);
}

static void pablo_hw_csi_hw_s_config_dma_kunit_test(struct kunit *test)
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
	kunit_kfree(test, wdma->regs_vc[0]);
	kunit_kfree(test, wdma->regs_ctl);
	kunit_kfree(test, wdma);
}

static struct kunit_case pablo_hw_csi_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_csi_clear_fro_count_kunit_test),
	KUNIT_CASE(pablo_hw_csi_g_irq_src_kunit_test),
	KUNIT_CASE(pablo_hw_csi_g_frame_ptr_kunit_test),
	KUNIT_CASE(pablo_hw_csi_g_output_cur_dma_enable_kunit_test),
	KUNIT_CASE(pablo_hw_csi_s_dma_common_pattern_kunit_test),
	KUNIT_CASE(pablo_hw_csi_hw_s_dma_input_mux),
	KUNIT_CASE(pablo_hw_csi_hw_s_init_input_mux),
	KUNIT_CASE(pablo_hw_csi_hw_s_config_dma_kunit_test),
	{},
};

struct kunit_suite pablo_hw_csi_kunit_test_suite = {
	.name = "pablo-hw-csi-v5_4_3-kunit-test",
	.test_cases = pablo_hw_csi_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_csi_kunit_test_suite);

MODULE_LICENSE("GPL");

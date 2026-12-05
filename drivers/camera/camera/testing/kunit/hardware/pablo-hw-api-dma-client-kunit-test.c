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

#include "pablo-hw-common-dma-client.h"
#include "hardware/sfr/pablo-sfr-common-dma-client.h"

static struct dma_client_test_ctx {
	struct pablo_common_dma_client dma;
} test_ctx;

#define SET_F(base, R, F, val) \
	is_hw_set_field(base, &dma_regs[R], &dma_fields[F], val)
#define SET_R(base, R, val) \
	is_hw_set_reg(base, &dma_regs[R], val)

#define GET_F(base, R, F) \
	is_hw_get_field(base, &dma_regs[R], &dma_fields[F])
#define GET_R(base, R) \
	is_hw_get_reg(base, &dma_regs[R])

/* Define the test cases. */
static void pablo_hw_api_common_dma_compatibles_kunit_test(struct kunit *test)
{
	int ret;

	ret = is_hw_dma_get_bayer_format(0, 0, 0, 0, 0, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = is_hw_dma_get_header_stride(0, 0, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = is_hw_dma_get_payload_stride(0, 0, 0, 0, 0, 0, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = is_hw_dma_get_comp_sbwc_en(0, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_api_common_dma_create_kunit_test(struct kunit *test)
{
	int ret;
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 dma_id = 0;
	char *name;

	name = __getname();
	snprintf(name, PATH_MAX, "DMA_CLIENT_KUNIT");

	ret = pablo_hw_dma_client_set_ops(dma);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = pablo_dma_client_create(dma, dma_base, dma_id, name);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_DMA_OPS(dma, dma_set_corex_id, COREX_DIRECT);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, dma->set_id, COREX_DIRECT);

	__putname(name);
}

static void pablo_hw_api_common_dma_set_get_size_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	u32 width = 320;
	u32 height = 240;
	u32 g_width = 0, g_height = 0;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_size, width, height);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_DMA_OPS(dma, dma_get_size, &g_width, &g_height);
	KUNIT_EXPECT_EQ(test, ret, 0);

	KUNIT_EXPECT_EQ(test, width, g_width);
	KUNIT_EXPECT_EQ(test, height, g_height);
}

static void pablo_hw_api_common_dma_set_get_enable_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	u32 enable = 1;
	u32 g_enable = 0;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_enable, enable);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_DMA_OPS(dma, dma_get_enable, &g_enable);
	KUNIT_EXPECT_EQ(test, ret, 0);

	KUNIT_EXPECT_EQ(test, enable, g_enable);
}

static void pablo_hw_api_common_dma_set_get_addr_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	dma_addr_t addr = 0xFFFFFFFF;
	dma_addr_t g_addr = 0x0;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_img_addr, addr);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ret = CALL_DMA_OPS(dma, dma_get_img_addr, &g_addr);
	KUNIT_EXPECT_EQ(test, ret, 0);

	KUNIT_EXPECT_EQ(test, addr, g_addr);
}

static void pablo_hw_api_common_dma_set_burst_length_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 length = 320;
	u32 val;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_burst_length, length);
	KUNIT_EXPECT_EQ(test, ret, 0);

	val = GET_R(dma_base, DMA_R_GEOM_BURST_LENGTH);
	KUNIT_EXPECT_EQ(test, val, length);
}

static void pablo_hw_api_common_dma_set_total_width_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 width = 320;
	u32 val;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_total_width, width);
	KUNIT_EXPECT_EQ(test, ret, 0);

	val = GET_R(dma_base, DMA_R_GEOM_TOTAL_WIDTH);
	KUNIT_EXPECT_EQ(test, val, width);
}

static void pablo_hw_api_common_dma_set_fmt_width_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 width = 320;
	u32 val;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_fmt_lwidth, width);
	KUNIT_EXPECT_EQ(test, ret, 0);

	val = GET_R(dma_base, DMA_R_FRMT_LWIDTH);
	KUNIT_EXPECT_EQ(test, val, width);
}

static void pablo_hw_api_common_dma_set_line_direction_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 dir = 10;
	u32 val;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_line_direction, dir);
	KUNIT_EXPECT_EQ(test, ret, 0);

	val = GET_R(dma_base, DMA_R_GEOM_LINE_DIRECTION);
	KUNIT_EXPECT_EQ(test, val, dir);
}

static void pablo_hw_api_common_dma_set_line_gap_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 gap = 10;
	u32 val;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_line_gap, gap);
	KUNIT_EXPECT_EQ(test, ret, 0);

	val = GET_R(dma_base, DMA_R_FRMT_LINEGAP);
	KUNIT_EXPECT_EQ(test, val, gap);
}

static void pablo_hw_api_common_dma_set_pre_gap_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 gap = 10;
	u32 val;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_pre_gap, gap);
	KUNIT_EXPECT_EQ(test, ret, 0);

	val = GET_R(dma_base, DMA_R_FRMT_PREGAP);
	KUNIT_EXPECT_EQ(test, val, gap);
}

static void pablo_hw_api_common_dma_set_post_gap_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 gap = 10;
	u32 val;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_post_gap, gap);
	KUNIT_EXPECT_EQ(test, ret, 0);

	val = GET_R(dma_base, DMA_R_FRMT_POSTGAP);
	KUNIT_EXPECT_EQ(test, val, gap);
}

static void pablo_hw_api_common_dma_set_pixel_gap_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 gap = 10;
	u32 val;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_pixel_gap, gap);
	KUNIT_EXPECT_EQ(test, ret, 0);

	val = GET_R(dma_base, DMA_R_FRMT_PIXELGAP);
	KUNIT_EXPECT_EQ(test, val, gap);
}

static void pablo_hw_api_common_dma_set_stall_gap_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 gap = 10;
	u32 val;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_stall_gap, gap);
	KUNIT_EXPECT_EQ(test, ret, 0);

	val = GET_R(dma_base, DMA_R_FRMT_STALLGAP);
	KUNIT_EXPECT_EQ(test, val, gap);
}

static void pablo_hw_api_common_dma_set_fmt_packing_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 val;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_fmt_packing, DMA_INOUT_BIT_WIDTH_8BIT);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_R(dma_base, DMA_R_FRMT_PACKING);
	KUNIT_EXPECT_EQ(test, val, DMA_INOUT_BIT_WIDTH_8BIT);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_packing, DMA_INOUT_BIT_WIDTH_10BIT);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_R(dma_base, DMA_R_FRMT_PACKING);
	KUNIT_EXPECT_EQ(test, val, DMA_INOUT_BIT_WIDTH_10BIT);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_packing, DMA_INOUT_BIT_WIDTH_12BIT);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_R(dma_base, DMA_R_FRMT_PACKING);
	KUNIT_EXPECT_EQ(test, val, DMA_INOUT_BIT_WIDTH_12BIT);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_packing, DMA_INOUT_BIT_WIDTH_14BIT);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_R(dma_base, DMA_R_FRMT_PACKING);
	KUNIT_EXPECT_EQ(test, val, DMA_INOUT_BIT_WIDTH_14BIT);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_packing, DMA_INOUT_BIT_WIDTH_16BIT);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_R(dma_base, DMA_R_FRMT_PACKING);
	KUNIT_EXPECT_EQ(test, val, DMA_INOUT_BIT_WIDTH_16BIT);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_packing, DMA_INOUT_BIT_WIDTH_4BIT);
	KUNIT_EXPECT_EQ(test, ret, 1);
}

static void pablo_hw_api_common_dma_set_fmt_bpad_value_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 val;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bpad_value, DMA_SET_DIRECT, 0, BPAD_MSB);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BPAD_SET);
	KUNIT_EXPECT_EQ(test, val, BPAD_MSB);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bpad_value, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_8BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BPAD_SET);
	KUNIT_EXPECT_EQ(test, val, BPAD_8B_8B);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bpad_value, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_10BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BPAD_SET);
	KUNIT_EXPECT_EQ(test, val, BPAD_10B_6B);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bpad_value, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_12BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BPAD_SET);
	KUNIT_EXPECT_EQ(test, val, BPAD_12B_4B);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bpad_value, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_14BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BPAD_SET);
	KUNIT_EXPECT_EQ(test, val, BPAD_14B_2B);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bpad_value, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_16BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BPAD_SET);
	KUNIT_EXPECT_EQ(test, val, BPAD_16B_NOPAD);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bpad_value, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_4BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 1);
}

static void pablo_hw_api_common_dma_set_fmt_bpad_type_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 val;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bpad_type, DMA_SET_DIRECT, 0, BPAD_ZEROS);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BPAD_TYPE);
	KUNIT_EXPECT_EQ(test, val, BPAD_ZEROS);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bpad_type, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_8BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BPAD_TYPE);
	KUNIT_EXPECT_EQ(test, val, BPAD_ZEROS);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bpad_type, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_10BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BPAD_TYPE);
	KUNIT_EXPECT_EQ(test, val, BPAD_NOPAD);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bpad_type, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_12BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BPAD_TYPE);
	KUNIT_EXPECT_EQ(test, val, BPAD_NOPAD);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bpad_type, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_4BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 1);
}

static void pablo_hw_api_common_dma_set_fmt_bshift_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 val;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bshift, DMA_SET_DIRECT, 0, BPAD_8B_8B);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BSHIFT_SET);
	KUNIT_EXPECT_EQ(test, val, BPAD_8B_8B);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bshift, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_8BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BSHIFT_SET);
	KUNIT_EXPECT_EQ(test, val, BPAD_8B_8B);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bshift, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_10BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BSHIFT_SET);
	KUNIT_EXPECT_EQ(test, val, BPAD_10B_6B);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bshift, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_12BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BSHIFT_SET);
	KUNIT_EXPECT_EQ(test, val, BPAD_12B_4B);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bshift, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_14BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BSHIFT_SET);
	KUNIT_EXPECT_EQ(test, val, BPAD_14B_2B);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bshift, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_16BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM, DMA_F_FRMT_BSHIFT_SET);
	KUNIT_EXPECT_EQ(test, val, BPAD_16B_NOPAD);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_bshift, DMA_SET_CALC, DMA_INOUT_BIT_WIDTH_4BIT, 0);
	KUNIT_EXPECT_EQ(test, ret, 1);

}

static void pablo_hw_api_common_dma_set_fmt_ppack_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 val, ppack = 1;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_fmt_ppack_set, ppack);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM_FULL, DMA_F_FRMT_PPACK_SET);
	KUNIT_EXPECT_EQ(test, val, ppack);
}

static void pablo_hw_api_common_dma_set_fmt_pmix_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 val, pmix = 1;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_fmt_pmix_set, pmix);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM_FULL, DMA_F_FRMT_PMIX_SET);
	KUNIT_EXPECT_EQ(test, val, pmix);
}

static void pablo_hw_api_common_dma_set_fmt_ch_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 val, ch = 1;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_fmt_ch0_mask, ch);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM_FULL, DMA_F_FRMT_CH0_MASK);
	KUNIT_EXPECT_EQ(test, val, ch);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_ch1_mask, ch);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM_FULL, DMA_F_FRMT_CH1_MASK);
	KUNIT_EXPECT_EQ(test, val, ch);

	ret = CALL_DMA_OPS(dma, dma_set_fmt_ch2_mask, ch);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_F(dma_base, DMA_R_FRMT_MNM_FULL, DMA_F_FRMT_CH2_MASK);
	KUNIT_EXPECT_EQ(test, val, ch);
}

static void pablo_hw_api_common_dma_set_flush_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 val, flush = 1;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_flush, flush);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_R(dma_base, DMA_R_CLIENT_FLUSH);
	KUNIT_EXPECT_EQ(test, val, flush);
}

static void pablo_hw_api_common_dma_set_outstanding_limit_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	u32 val, limit = 1;
	int ret;

	ret = CALL_DMA_OPS(dma, dma_set_outstanding_limit, limit);
	KUNIT_EXPECT_EQ(test, ret, 0);
	val = GET_R(dma_base, DMA_R_OUTSTANDING_LIMIT);
	KUNIT_EXPECT_EQ(test, val, limit);
}

static void pablo_hw_api_common_dma_get_status_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;
	u32 busy = 1;
	u32 error = 1;
	u32 token_err = 1;
	u32 geom_state = 3;
	u32 geom_type = 7;
	u32 fifo_fullness = 0xFFFF;
	u32 b = 0, e = 0, t = 0, gs = 0, gt = 0, f = 0;

	SET_R(dma_base, DMA_R_STATUS, 0);
	SET_F(dma_base, DMA_R_STATUS, DMA_F_BUSY, busy);
	SET_F(dma_base, DMA_R_STATUS, DMA_F_ERROR, error);
	SET_F(dma_base, DMA_R_STATUS, DMA_F_TOKEN_ERROR, token_err);
	SET_F(dma_base, DMA_R_STATUS, DMA_F_GEOM_STATE, geom_state);
	SET_F(dma_base, DMA_R_STATUS, DMA_F_GEOM_TYPE, geom_type);
	SET_F(dma_base, DMA_R_STATUS, DMA_F_FIFO_FULLNESS, fifo_fullness);

	ret = CALL_DMA_OPS(dma, dma_get_status, &b, &e, &t, &gs, &gt, &f);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, busy, b);
	KUNIT_EXPECT_EQ(test, error, e);
	KUNIT_EXPECT_EQ(test, token_err, t);
	KUNIT_EXPECT_EQ(test, geom_state, gs);
	KUNIT_EXPECT_EQ(test, geom_type, gt);
	KUNIT_EXPECT_EQ(test, fifo_fullness, f);
}

static void pablo_hw_api_common_dma_get_track_status_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;
	u32 byte = 1;
	u32 line = 2;
	u32 strip = 3;
	u32 b = 0, l = 0, s = 0;

	SET_R(dma_base, DMA_R_TRACK_STATUS_BYTE, byte);
	SET_R(dma_base, DMA_R_TRACK_STATUS_LINE, line);
	SET_R(dma_base, DMA_R_TRACK_STATUS_STRIP, strip);

	ret = CALL_DMA_OPS(dma, dma_get_track_status, &b, &l, &s);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, byte, b);
	KUNIT_EXPECT_EQ(test, line, l);
	KUNIT_EXPECT_EQ(test, strip, s);
}

static void pablo_hw_api_common_dma_set_track_size_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;
	u32 width = 320;
	u32 height = 240;
	u32 w, h;

	ret = CALL_DMA_OPS(dma, dma_set_track_size, width, height);
	KUNIT_EXPECT_EQ(test, ret, 0);

	w = GET_R(dma_base, DMA_R_TRACK_KEY_BYTE);
	h = GET_R(dma_base, DMA_R_TRACK_KEY_LINE);

	KUNIT_EXPECT_EQ(test, width, w);
	KUNIT_EXPECT_EQ(test, height, h);
}

static void pablo_hw_api_common_dma_set_track_enable_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;
	u32 en = 1;
	u32 e;

	ret = CALL_DMA_OPS(dma, dma_set_track_enable, en);
	KUNIT_EXPECT_EQ(test, ret, 0);

	e = GET_R(dma_base, DMA_R_TRACK_ENABLE);
	KUNIT_EXPECT_EQ(test, en, e);
}

static void pablo_hw_api_common_dma_set_int_vector_mask_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;
	u32 mask = 0xFF;
	u32 m = 0;

	SET_R(dma_base, DMA_R_INTERRUPT_VECTOR_MASKED, mask);

	ret = CALL_DMA_OPS(dma, dma_get_int_vector_masked, &m);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, mask, m);
}

static void pablo_hw_api_common_dma_set_int_vector_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;
	u32 vector = 0xFF;
	u32 v = 0;

	SET_R(dma_base, DMA_R_INTERRUPT_VECTOR, vector);

	ret = CALL_DMA_OPS(dma, dma_get_int_vector, &v);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, vector, v);
}

static void pablo_hw_api_common_dma_set_int_vector_clear_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;
	u32 clear = 1;
	u32 c;

	ret = CALL_DMA_OPS(dma, dma_set_int_vector_clear, clear);
	KUNIT_EXPECT_EQ(test, ret, 0);
	c = GET_R(dma_base, DMA_R_INTERRUPT_VECTOR_CLEAR);
	KUNIT_EXPECT_EQ(test, clear, c);
}

static void pablo_hw_api_common_dma_set_int_mask_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;
	u32 mask = 0xFF;
	u32 m;

	ret = CALL_DMA_OPS(dma, dma_set_int_mask, mask);
	KUNIT_EXPECT_EQ(test, ret, 0);
	m = GET_R(dma_base, DMA_R_INTERRUPT_MASK);
	KUNIT_EXPECT_EQ(test, mask, m);
}

static void pablo_hw_api_common_dma_get_stall_counter_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;
	u32 count = 1;
	u32 c = 0;

	SET_R(dma_base, DMA_R_STALL_COUNTER, count);

	ret = CALL_DMA_OPS(dma, dma_get_stall_counter, &c);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, count, c);
}

static void pablo_hw_api_common_dma_set_stall_counter_rst_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;
	u32 rst;

	ret = CALL_DMA_OPS(dma, dma_set_stall_counter_rst);
	KUNIT_EXPECT_EQ(test, ret, 0);
	rst = GET_R(dma_base, DMA_R_STALL_COUNTER_RESET);
	KUNIT_EXPECT_EQ(test, rst, 1);
}

static void pablo_hw_api_common_dma_set_virtual_credit_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;
	u32 credit = 1;
	u32 c;

	ret = CALL_DMA_OPS(dma, dma_set_virtual_credit, credit);
	KUNIT_EXPECT_EQ(test, ret, 0);
	c = GET_R(dma_base, DMA_R_VIRTUAL_CREDIT);
	KUNIT_EXPECT_EQ(test, credit, c);
}

static void pablo_hw_api_common_dma_set_data_fifo_depth_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;
	u32 depth = 1;
	u32 d;

	ret = CALL_DMA_OPS(dma, dma_set_data_fifo_depth, depth);
	KUNIT_EXPECT_EQ(test, ret, 0);
	d = GET_R(dma_base, DMA_R_DATA_FIFO_DEPTH);
	KUNIT_EXPECT_EQ(test, depth, d);
}

static void pablo_hw_api_common_dma_set_burst_alignment_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;
	u32 alignment = 1;
	u32 a;

	ret = CALL_DMA_OPS(dma, dma_set_burst_alignment, alignment);
	KUNIT_EXPECT_EQ(test, ret, 0);
	a = GET_R(dma_base, DMA_R_BURST_ALIGNMENT);
	KUNIT_EXPECT_EQ(test, alignment, a);
}

static void pablo_hw_api_common_dma_get_descriptor_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;
	u32 des1 = 1;
	u32 des2 = 2;
	u32 d1 = 0, d2 = 0;

	SET_R(dma_base, DMA_R_DESCRIPTOR_1, des1);
	SET_R(dma_base, DMA_R_DESCRIPTOR_2, des2);

	ret = CALL_DMA_OPS(dma, dma_get_descriptor, &d1, &d2);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, des1, d1);
	KUNIT_EXPECT_EQ(test, des2, d2);
}

static void pablo_hw_api_common_dma_print_info_kunit_test(struct kunit *test)
{
	struct pablo_common_dma_client *dma = &test_ctx.dma;
	void __iomem *dma_base = dma->base;
	int ret;

	SET_R(dma_base, DMA_R_CLIENT_ENABLE, 0);
	ret = CALL_DMA_OPS(dma, dma_print_info, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);


	SET_R(dma_base, DMA_R_CLIENT_ENABLE, 1);
	ret = CALL_DMA_OPS(dma, dma_print_info, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static int pablo_hw_common_dma_client_kunit_test_init(struct kunit *test)
{
	test_ctx.dma.base = kunit_kzalloc(test, 0x8000, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_ctx.dma.base);

	return 0;
}

static void pablo_hw_common_dma_client_kunit_test_exit(struct kunit *test)
{
	kunit_kfree(test, test_ctx.dma.base);
}

static struct kunit_case pablo_hw_api_common_dma_client_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_api_common_dma_compatibles_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_create_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_get_size_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_get_enable_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_get_addr_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_burst_length_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_total_width_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_fmt_width_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_line_direction_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_line_gap_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_pre_gap_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_post_gap_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_pixel_gap_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_stall_gap_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_fmt_packing_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_fmt_bpad_value_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_fmt_bpad_type_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_fmt_bshift_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_fmt_ppack_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_fmt_pmix_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_fmt_ch_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_flush_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_outstanding_limit_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_get_status_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_get_track_status_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_track_size_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_track_enable_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_int_vector_mask_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_int_vector_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_int_vector_clear_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_int_mask_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_get_stall_counter_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_stall_counter_rst_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_virtual_credit_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_data_fifo_depth_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_set_burst_alignment_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_get_descriptor_kunit_test),
	KUNIT_CASE(pablo_hw_api_common_dma_print_info_kunit_test),
	{},
};

struct kunit_suite pablo_hw_api_common_dma_client_kunit_test_suite = {
	.name = "pablo-hw-api-common-dma-client-kunit-test",
	.test_cases = pablo_hw_api_common_dma_client_kunit_test_cases,
	.init = pablo_hw_common_dma_client_kunit_test_init,
	.exit = pablo_hw_common_dma_client_kunit_test_exit,
};
define_pablo_kunit_test_suites(&pablo_hw_api_common_dma_client_kunit_test_suite);

MODULE_LICENSE("GPL");

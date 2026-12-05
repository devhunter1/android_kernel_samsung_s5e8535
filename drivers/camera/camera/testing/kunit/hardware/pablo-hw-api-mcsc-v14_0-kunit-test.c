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
#include "pablo-hw-api-mcsc-v5.h"
#include "hardware/sfr/pablo-sfr-mcsc-v14_0.h"
#include "hardware/sfr/is-sfr-common-dma-v2.h"

#define MCSC_GET_F(base, R, F)	PMIO_GET_F(base, R, F)
#define MCSC_GET_V(reg_val, F)	is_hw_get_field_value(reg_val, &dma_fields[F])

#define KUNIT_LUT_SET_REGISTER_NUM_X2 (4)
#define KUNIT_LUT_SET_REGISTER_NUM_X3 (8)

static const unsigned int kunit_smartscaler_lut_x2[KUNIT_LUT_SET_REGISTER_NUM_X2] = {
	0xa21cc20a, 0x740827c8, 0xb25dc28a, 0x780a2be0
};

static const unsigned int kunit_smartscaler_lut_x3[KUNIT_LUT_SET_REGISTER_NUM_X3] = {
	0xb0dffffe, 0x850c4417, 0x58a2c1b2, 0x031205c0,
	0xfc0fec81, 0x00007b07, 0xe0c0007e, 0x870e4417
};

const struct scaler_filter_vcoef v_coef_4tap[MAX_SCALER_SCALING_RATIO_INDEX] = {
	/* x8/8 */
	{
		{  0, -15, -25, -31, -33, -33, -31, -27, -23},
		{512, 508, 495, 473, 443, 408, 367, 324, 279},
		{  0,  20,  45,  75, 110, 148, 190, 234, 279},
		{  0,  -1,  -3,  -5,  -8, -11, -14, -19, -23},
	},
	/* x7/8 */
	{
		{ 32,  17,   3,  -7, -14, -18, -20, -20, -19},
		{448, 446, 437, 421, 399, 373, 343, 310, 275},
		{ 32,  55,  79, 107, 138, 170, 204, 240, 275},
		{  0,  -6,  -7,  -9, -11, -13, -15, -18, -19},
	},
	/* x6/8 */
	{
		{ 61,  46,  31,  19,   9,   2,  -3,  -7,  -9},
		{390, 390, 383, 371, 356, 337, 315, 291, 265},
		{ 61,  83, 106, 130, 156, 183, 210, 238, 265},
		{  0,  -7,  -8,  -8,  -9, -10, -10, -10,  -9},
	},
	/* x5/8 */
	{
		{ 85,  71,  56,  43,  32,  23,  16,   9,   5},
		{341, 341, 336, 328, 317, 304, 288, 271, 251},
		{ 86, 105, 124, 145, 166, 187, 209, 231, 251},
		{  0,  -5,  -4,  -4,  -3,  -2,  -1,   1,   5},
	},
	/* x4/8 */
	{
		{104,  89,  76,  63,  52,  42,  33,  26,  20},
		{304, 302, 298, 293, 285, 275, 264, 251, 236},
		{104, 120, 136, 153, 170, 188, 205, 221, 236},
		{  0,   1,   2,   3,   5,   7,  10,  14,  20},
	},
	/* x3/8 */
	{
		{118, 103,  90,  78,  67,  57,  48,  40,  33},
		{276, 273, 270, 266, 260, 253, 244, 234, 223},
		{118, 129, 143, 157, 171, 185, 199, 211, 223},
		{  0,   7,   9,  11,  14,  17,  21,  27,  33},
	},
	/* x2/8 */
	{
		{127, 111, 100,  88,  78,  68,  59,  50,  43},
		{258, 252, 250, 247, 242, 237, 230, 222, 213},
		{127, 135, 147, 159, 171, 182, 193, 204, 213},
		{  0,  14,  15,  18,  21,  25,  30,  36,  43},
	}
};

const struct scaler_filter_hcoef h_coef_8tap[MAX_SCALER_SCALING_RATIO_INDEX] = {
	/* x8/8 */
	{
		{  0,  -2,  -4,  -5,  -6,  -6,  -6,  -6,  -5},
		{  0,   8,  14,  20,  23,  25,  26,  25,  23},
		{  0, -25, -46, -62, -73, -80, -83, -82, -78},
		{512, 509, 499, 482, 458, 429, 395, 357, 316},
		{  0,  30,  64, 101, 142, 185, 228, 273, 316},
		{  0,  -9, -19, -30, -41, -53, -63, -71, -78},
		{  0,   2,   5,   8,  12,  15,  19,  21,  23},
		{  0,  -1,  -1,  -2,  -3,  -3,  -4,  -5,  -5},
	},
	/* x7/8 */
	{
		{ 12,   9,   7,   5,   3,   2,   1,   0,  -1},
		{-32, -24, -16,  -9,  -3,   2,   7,  10,  13},
		{ 56,  29,   6, -14, -30, -43, -53, -60, -65},
		{444, 445, 438, 426, 410, 390, 365, 338, 309},
		{ 52,  82, 112, 144, 177, 211, 244, 277, 309},
		{-32, -39, -46, -52, -58, -63, -66, -66, -65},
		{ 12,  13,  14,  15,  16,  16,  16,  15,  13},
		{  0,  -3,  -3,  -3,  -3,  -3,  -2,  -2,  -1},
	},
	/* x6/8 */
	{
		{  8,   9,   8,   8,   8,   7,   7,   5,   5},
		{-44, -40, -36, -32, -27, -22, -18, -13,  -9},
		{100,  77,  57,  38,  20,   5,  -9, -20, -30},
		{384, 382, 377, 369, 358, 344, 329, 310, 290},
		{100, 123, 147, 171, 196, 221, 245, 268, 290},
		{-44, -47, -49, -49, -48, -47, -43, -37, -30},
		{  8,   8,   7,   5,   3,   1,  -2,  -5,  -9},
		{  0,   0,   1,   2,   2,   3,   3,   4,   5},
	},
	/* x5/8 */
	{
		{ -3,  -3,  -1,   0,   1,   2,   2,   3,   3},
		{-31, -32, -33, -32, -31, -30, -28, -25, -23},
		{130, 113,  97,  81,  66,  52,  38,  26,  15},
		{320, 319, 315, 311, 304, 296, 286, 274, 261},
		{130, 147, 165, 182, 199, 216, 232, 247, 261},
		{-31, -29, -26, -22, -17, -11,  -3,   5,  15},
		{ -3,  -6,  -8, -11, -13, -16, -18, -21, -23},
		{  0,   3,   3,   3,   3,   3,   3,   3,   3},
	},
	/* x4/8 */
	{
		{-11, -10,  -9,  -8,  -7,  -6,  -5,  -5,  -4},
		{  0,  -4,  -7, -10, -12, -14, -15, -16, -17},
		{140, 129, 117, 106,  95,  85,  74,  64,  55},
		{255, 254, 253, 250, 246, 241, 236, 229, 222},
		{140, 151, 163, 174, 185, 195, 204, 214, 222},
		{  0,   5,  10,  16,  22,  29,  37,  46,  55},
		{-12, -13, -14, -15, -16, -16, -17, -17, -17},
		{  0,   0,  -1,  -1,  -1,  -2,  -2,  -3,  -4},
	},
	/* x3/8 */
	{
		{ -5,  -5,  -5,  -5,  -5,  -5,  -5,  -5,  -5},
		{ 31,  27,  23,  19,  16,  12,  10,   7,   5},
		{133, 126, 119, 112, 105,  98,  91,  84,  78},
		{195, 195, 194, 193, 191, 189, 185, 182, 178},
		{133, 139, 146, 152, 158, 163, 169, 174, 178},
		{ 31,  37,  41,  47,  53,  59,  65,  71,  78},
		{ -6,  -4,  -3,  -2,  -2,   0,   1,   3,   5},
		{  0,  -3,  -3,  -4,  -4,  -4,  -4,  -4,  -5},
	},
	/* x2/8 */
	{
		{ 10,   9,   7,   6,   5,   4,   4,   3,   2},
		{ 52,  48,  45,  41,  38,  35,  31,  29,  26},
		{118, 114, 110, 106, 102,  98,  94,  89,  85},
		{152, 152, 151, 150, 149, 148, 146, 145, 143},
		{118, 122, 125, 129, 132, 135, 138, 140, 143},
		{ 52,  56,  60,  64,  68,  72,  77,  81,  85},
		{ 10,  11,  13,  15,  17,  19,  21,  23,  26},
		{  0,   0,   1,   1,   1,   1,   1,   2,   2},
	}
};

const struct scaler_filter_vcoef uv_v_coef_4tap[MAX_SCALER_SCALING_RATIO_INDEX] = {
	/* x8/8 */
	{
		{  0, -15, -25, -31, -33, -33, -31, -27, -23},
		{512, 508, 495, 473, 443, 408, 367, 324, 279},
		{  0,  20,  45,  75, 110, 148, 190, 234, 279},
		{  0,  -1,  -3,  -5,  -8, -11, -14, -19, -23},
	},
	/* x7/8 */
	{
		{ 32,  17,   3,  -7, -14, -18, -20, -20, -19},
		{448, 446, 437, 421, 399, 373, 343, 310, 275},
		{ 32,  55,  79, 107, 138, 170, 204, 240, 275},
		{  0,  -6,  -7,  -9, -11, -13, -15, -18, -19},
	},
	/* x6/8 */
	{
		{ 61,  46,  31,  19,   9,   2,  -3,  -7,  -9},
		{390, 390, 383, 371, 356, 337, 315, 291, 265},
		{ 61,  83, 106, 130, 156, 183, 210, 238, 265},
		{  0,  -7,  -8,  -8,  -9, -10, -10, -10,  -9},
	},
	/* x5/8 */
	{
		{ 85,  71,  56,  43,  32,  23,  16,   9,   5},
		{341, 341, 336, 328, 317, 304, 288, 271, 251},
		{ 86, 105, 124, 145, 166, 187, 209, 231, 251},
		{  0,  -5,  -4,  -4,  -3,  -2,  -1,   1,   5},
	},
	/* x4/8 */
	{
		{104,  89,  76,  63,  52,  42,  33,  26,  20},
		{304, 302, 298, 293, 285, 275, 264, 251, 236},
		{104, 120, 136, 153, 170, 188, 205, 221, 236},
		{  0,   1,   2,   3,   5,   7,  10,  14,  20},
	},
	/* x3/8 */
	{
		{118, 103,  90,  78,  67,  57,  48,  40,  33},
		{276, 273, 270, 266, 260, 253, 244, 234, 223},
		{118, 129, 143, 157, 171, 185, 199, 211, 223},
		{  0,   7,   9,  11,  14,  17,  21,  27,  33},
	},
	/* x2/8 */
	{
		{127, 111, 100,  88,  78,  68,  59,  50,  43},
		{258, 252, 250, 247, 242, 237, 230, 222, 213},
		{127, 135, 147, 159, 171, 182, 193, 204, 213},
		{  0,  14,  15,  18,  21,  25,  30,  36,  43},
	}
};

const struct scaler_filter_hcoef uv_h_coef_4tap[MAX_SCALER_SCALING_RATIO_INDEX] = {
	/* x8/8 */
	{
		{  0, -15, -25, -31, -33, -33, -31, -27, -23},
		{512, 508, 495, 473, 443, 408, 367, 324, 279},
		{  0,  20,  45,  75, 110, 148, 190, 234, 279},
		{  0,  -1,  -3,  -5,  -8, -11, -14, -19, -23},
	},
	/* x7/8 */
	{
		{ 32,  17,   3,  -7, -14, -18, -20, -20, -19},
		{448, 446, 437, 421, 399, 373, 343, 310, 275},
		{ 32,  55,  79, 107, 138, 170, 204, 240, 275},
		{  0,  -6,  -7,  -9, -11, -13, -15, -18, -19},
	},
	/* x6/8 */
	{
		{ 61,  46,  31,  19,   9,   2,  -3,  -7,  -9},
		{390, 390, 383, 371, 356, 337, 315, 291, 265},
		{ 61,  83, 106, 130, 156, 183, 210, 238, 265},
		{  0,  -7,  -8,  -8,  -9, -10, -10, -10,  -9},
	},
	/* x5/8 */
	{
		{ 85,  71,  56,  43,  32,  23,  16,   9,   5},
		{341, 341, 336, 328, 317, 304, 288, 271, 251},
		{ 86, 105, 124, 145, 166, 187, 209, 231, 251},
		{  0,  -5,  -4,  -4,  -3,  -2,  -1,   1,   5},
	},
	/* x4/8 */
	{
		{104,  89,  76,  63,  52,  42,  33,  26,  20},
		{304, 302, 298, 293, 285, 275, 264, 251, 236},
		{104, 120, 136, 153, 170, 188, 205, 221, 236},
		{  0,   1,   2,   3,   5,   7,  10,  14,  20},
	},
	/* x3/8 */
	{
		{118, 103,  90,  78,  67,  57,  48,  40,  33},
		{276, 273, 270, 266, 260, 253, 244, 234, 223},
		{118, 129, 143, 157, 171, 185, 199, 211, 223},
		{  0,   7,   9,  11,  14,  17,  21,  27,  33},
	},
	/* x2/8 */
	{
		{127, 111, 100,  88,  78,  68,  59,  50,  43},
		{258, 252, 250, 247, 242, 237, 230, 222, 213},
		{127, 135, 147, 159, 171, 182, 193, 204, 213},
		{  0,  14,  15,  18,  21,  25,  30,  36,  43},
	}
};

static struct pablo_hw_api_mcsc_kunit_test_ctx {
	struct scaler_coef_config sc_y_coef, sc_uv_coef;
	void *addr;
	struct pmio_config		pmio_config;
	struct pablo_mmio		*pmio;
	struct pmio_field *pmio_fields;
} test_ctx;

/* Define the test cases. */

static void pablo_hw_api_mcsc_dump_kunit_test(struct kunit *test)
{
	int i;
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;

	for (i = 0; i <= IS_REG_DUMP_MODE_NUM; i++)
		mcsc_hw_dump(tctx->pmio, i, IS_REG_DUMP_TO_KLOG);
}

static void pablo_hw_api_mcsc_djag_strip_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;
	u32 pre_dst_h = 0, start_pos_h = 0;
	u32 test_result;

	is_scaler_set_djag_strip_config(tctx->pmio, pre_dst_h, start_pos_h);

	is_scaler_get_djag_strip_config(tctx->pmio, &pre_dst_h, &start_pos_h);
	KUNIT_EXPECT_EQ(test, pre_dst_h, (u32)0);
	KUNIT_EXPECT_EQ(test, start_pos_h, (u32)0);

	test_result = is_scaler_get_djag_strip_enable(tctx->pmio);
	KUNIT_EXPECT_EQ(test, test_result, (u32)0);
}

static void pablo_hw_api_mcsc_poly_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;
	u32 output_id = 0;
	u32 w = 0, h = 0;
	u32 pos_x = 0, pos_y = 0;
	u32 pre_dst_h = 0, start_pos_h = 0;
	u32 enable;

	is_scaler_set_poly_out_crop_size(tctx->pmio, output_id, pos_x, pos_y, w, h);

	is_scaler_get_poly_out_crop_size(tctx->pmio, output_id, &w, &h);
	KUNIT_EXPECT_EQ(test, w, (u32)0);
	KUNIT_EXPECT_EQ(test, h, (u32)0);

	is_scaler_get_poly_src_size(tctx->pmio, output_id, &w, &h);
	KUNIT_EXPECT_EQ(test, w, (u32)0);
	KUNIT_EXPECT_EQ(test, h, (u32)0);

	is_scaler_set_poly_strip_config(tctx->pmio, output_id, pre_dst_h, start_pos_h);
	is_scaler_get_poly_strip_config(tctx->pmio, output_id, &pre_dst_h, &start_pos_h);
	KUNIT_EXPECT_EQ(test, pre_dst_h, (u32)0);
	KUNIT_EXPECT_EQ(test, start_pos_h, (u32)0);

	enable = is_scaler_get_poly_strip_enable(tctx->pmio, output_id);
	KUNIT_EXPECT_EQ(test, enable, (u32)0);
}

static void pablo_hw_api_mcsc_post_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;
	u32 output_id = 0;
	u32 w = 0, h = 0;
	u32 pos_x = 0, pos_y = 0;
	u32 pre_dst_h = 0, start_pos_h = 0;
	u32 enable;

	is_scaler_get_post_img_size(tctx->pmio, output_id, &w, &h);
	KUNIT_EXPECT_EQ(test, w, (u32)0);
	KUNIT_EXPECT_EQ(test, h, (u32)0);

	is_scaler_set_post_out_crop_size(tctx->pmio, output_id, pos_x, pos_y, w, h);

	is_scaler_get_post_out_crop_size(tctx->pmio, output_id, &w, &h);
	KUNIT_EXPECT_EQ(test, w, (u32)0);
	KUNIT_EXPECT_EQ(test, h, (u32)0);

	is_scaler_set_post_strip_config(tctx->pmio, output_id, pre_dst_h, start_pos_h);
	is_scaler_get_post_strip_config(tctx->pmio, output_id, &pre_dst_h, &start_pos_h);
	KUNIT_EXPECT_EQ(test, pre_dst_h, (u32)0);
	KUNIT_EXPECT_EQ(test, start_pos_h, (u32)0);

	enable = is_scaler_get_post_strip_enable(tctx->pmio, output_id);
	KUNIT_EXPECT_EQ(test, enable, (u32)0);
}

static void pablo_hw_api_mcsc_rdma_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;

	is_scaler_clear_rdma_addr(tctx->pmio);

	is_scaler_set_rdma_10bit_type(tctx->pmio, 0);

	is_scaler_set_rdma_frame_seq(tctx->pmio, 0);
}

static u32 pablo_hw_get_mcsc_dma(struct is_common_dma *dma, u32 reg)
{
	unsigned int corex_offset = GET_COREX_OFFSET(dma->set_id);

	return PMIO_GET_R(dma->base, corex_offset + dma->reg_ofs + dma_regs[reg].sfr_offset);
}

static void pablo_hw_api_mcsc_wdma_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;
	u32 output_id = 0;
	u32 plane = 0;
	u32 out_fmt = MCSC_RGB_ARGB8888;
	struct is_common_dma dma;
	u32 y_addr, cb_addr, cr_addr;
	u32 format_type, mono_mode;
	u32 reg_val, val;
	u32 utc_flag;

	is_scaler_clear_rdma_addr(tctx->pmio);

	dma.base = tctx->pmio;
	output_id = MCSC_OUTPUT2;
	is_scaler_set_wdma_format(&dma, tctx->pmio, 0, output_id, plane, out_fmt);

	is_scaler_get_wdma_addr(tctx->pmio, output_id, &y_addr, &cb_addr, &cr_addr, 0);
	KUNIT_EXPECT_EQ(test, y_addr, (u32)0);
	KUNIT_EXPECT_EQ(test, cb_addr, (u32)0);
	KUNIT_EXPECT_EQ(test, cr_addr, (u32)0);

	is_scaler_set_mono_ctrl(tctx->pmio, 0, MCSC_MONO_Y8);
	dma.available_yuv_format_map = 0xFFFFFFFFFF & IS_YUV_FORMAT_MASK;
	pmio_dma_set_ops(&dma);
	is_scaler_set_wdma_format(&dma, tctx->pmio, 0, output_id, plane, out_fmt);

	format_type = is_scaler_get_wdma_fmt_info(&out_fmt, &mono_mode, 0, output_id, tctx->pmio);
	reg_val = pablo_hw_get_mcsc_dma(&dma, DMA_R_MONO_MODE);
	KUNIT_EXPECT_EQ(test, reg_val, mono_mode);
	utc_flag = reg_val == mono_mode;
	reg_val = pablo_hw_get_mcsc_dma(&dma, DMA_R_DATA_FORMAT);
	val = MCSC_GET_V(reg_val, DMA_F_DATA_FORMAT_YUV);
	KUNIT_EXPECT_EQ(test, val, out_fmt);
	UTC_UPDATE_FLAG(utc_flag, test);
	val = MCSC_GET_V(reg_val, DMA_F_DATA_FORMAT_TYPE);
	KUNIT_EXPECT_EQ(test, val, format_type);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MCSC_FMT_MONO, UTC_ID_MCSC_FMT_MONO, utc_flag);
}

static void pablo_hw_api_mcsc_hwfc_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;
	u32 idx;
	u32 output_id = 0;

	is_scaler_s_cloader(tctx->pmio);
	is_scaler_set_hwfc_mode(tctx->pmio, output_id);

	idx = is_scaler_get_hwfc_idx_bin(tctx->pmio, output_id);
	KUNIT_EXPECT_EQ(test, idx, (u32)0);

	idx = is_scaler_get_hwfc_cur_idx(tctx->pmio, output_id);
	KUNIT_EXPECT_EQ(test, idx, (u32)0);
}

static void pablo_hw_api_mcsc_get_idle_status_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;
	u32 status;
	u32 hw_id = 0;

	status = is_scaler_get_idle_status(tctx->pmio, hw_id);
	KUNIT_EXPECT_EQ(test, status, (u32)0);
}

static void pablo_hw_api_mcsc_get_version_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;
	u32 version;

	version = is_scaler_get_version(tctx->pmio);
	KUNIT_EXPECT_EQ(test, version, (u32)0);
}

static void pablo_hw_api_mcsc_input_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;
	u32 hw_id = 0;
	u32 w = 0, h = 0;

	is_scaler_set_input_img_size(tctx->pmio, hw_id, w, h);
	is_scaler_get_input_img_size(tctx->pmio, hw_id, &w, &h);
	KUNIT_EXPECT_EQ(test, w, (u32)0);
	KUNIT_EXPECT_EQ(test, h, (u32)0);

	is_scaler_get_input_source(tctx->addr, hw_id);
}

static void pablo_hw_api_mcsc_set_crc_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;
	u32 seed = 0;

	pablo_kunit_scaler_hw_set_crc(tctx->pmio, seed);
}

static void pablo_hw_api_mcsc_set_poly_scaler_coef_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;
	u32 output_id = 0;
	u32 hratio, vratio;
	struct scaler_coef_config *sc_coefs[2];
	u32 src_width = 320, src_height = 240;
	u32 dst_width = src_width, dst_height = src_height;
	u32 val;
	bool utc_flag = true;

	sc_coefs[MCSC_SC_COEF_Y] = &tctx->sc_y_coef;
	sc_coefs[MCSC_SC_COEF_UV] = &tctx->sc_uv_coef;

	hratio = GET_ZOOM_RATIO(src_width, dst_width);
	vratio = GET_ZOOM_RATIO(src_height, dst_height);
	is_scaler_set_poly_scaler_coef(tctx->pmio, output_id, hratio, vratio, sc_coefs, MCSC_SC_COEF_PLANE_NUM);

	/* check one of the horizontal Y coefficients randomly (4th tap of phase 1) */
	val = MCSC_GET_F(tctx->pmio, MCSC_R_YUV_POLY_SC0_Y_H_COEFF_1_23,
		MCSC_F_YUV_POLY_SC0_Y_H_COEFF_1_3);
	KUNIT_EXPECT_EQ(test, (u32)509, val);
	UTC_UPDATE_FLAG(utc_flag, test);

	dst_width = 240;
	dst_height = 180;	/* zoom ratio x6_8 */
	hratio = GET_ZOOM_RATIO(src_width, dst_width);
	vratio = GET_ZOOM_RATIO(src_height, dst_height);
	output_id = 1;
	is_scaler_set_poly_scaler_coef(tctx->pmio, output_id, hratio, vratio, sc_coefs, MCSC_SC_COEF_PLANE_NUM);

	/* check one of the horizontal UV coefficients randomly (2nd tap of phase 2) */
	val = MCSC_GET_F(tctx->pmio, MCSC_R_YUV_POLY_SC1_UV_H_COEFF_2_01,
		MCSC_F_YUV_POLY_SC1_UV_H_COEFF_2_1);
	KUNIT_EXPECT_EQ(test, (u32)383, val);
	UTC_UPDATE_FLAG(utc_flag, test);

	dst_width = 160;
	dst_height = 120;	/* zoom ratio x4_8 */
	hratio = GET_ZOOM_RATIO(src_width, dst_width);
	vratio = GET_ZOOM_RATIO(src_height, dst_height);
	output_id = 2;
	is_scaler_set_poly_scaler_coef(tctx->pmio, output_id, hratio, vratio, sc_coefs, MCSC_SC_COEF_PLANE_NUM);

	/* check one of the vertical Y coefficients randomly (3rd tap of phase 3) */
	val = MCSC_GET_F(tctx->pmio, MCSC_R_YUV_POLY_SC2_Y_V_COEFF_3_23,
		MCSC_F_YUV_POLY_SC2_Y_V_COEFF_3_2);
	KUNIT_EXPECT_EQ(test, (u32)153, val);
	UTC_UPDATE_FLAG(utc_flag, test);

	dst_width = 80;
	dst_height = 60;	/* zoom ratio x2_8 */
	hratio = GET_ZOOM_RATIO(src_width, dst_width);
	vratio = GET_ZOOM_RATIO(src_height, dst_height);
	output_id = 4;
	is_scaler_set_poly_scaler_coef(tctx->pmio, output_id, hratio, vratio, sc_coefs, MCSC_SC_COEF_PLANE_NUM);

	/* check one of the vertical UV coefficients randomly (4th tap of phase 4) */
	val = MCSC_GET_F(tctx->pmio, MCSC_R_YUV_POLY_SC4_UV_V_COEFF_4_23,
		MCSC_F_YUV_POLY_SC4_UV_V_COEFF_4_3);
	KUNIT_EXPECT_EQ(test, (u32)21, val);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_MCSC_POLY_COEF, UTC_ID_MCSC_POLY_COEF, utc_flag);
}

static void pablo_hw_api_mcsc_set_post_scaler_coef_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;
	u32 output_id = 0;
	u32 hratio, vratio;
	u32 src_width = 320, src_height = 240;
	u32 dst_width = src_width, dst_height = src_height; /* zoom ratio x8_8 */
	u32 val;
	struct scaler_coef_config *sc_coefs[MCSC_SC_COEF_PLANE_NUM];

	sc_coefs[MCSC_SC_COEF_Y] = &tctx->sc_y_coef;
	sc_coefs[MCSC_SC_COEF_UV] = &tctx->sc_uv_coef;

	hratio = GET_ZOOM_RATIO(src_width, dst_width);
	vratio = GET_ZOOM_RATIO(src_height, dst_height);
	is_scaler_set_post_scaler_coef(tctx->pmio, output_id, hratio, vratio, sc_coefs, MCSC_SC_COEF_PLANE_NUM);

	/* check one of the horizontal Y coefficients randomly (4th tap of phase 1) */
	val = MCSC_GET_F(tctx->pmio, MCSC_R_YUV_POSTPC_PC0_Y_H_COEFF_1_23,
		MCSC_F_YUV_POSTPC_PC0_Y_H_COEFF_1_3);
	KUNIT_EXPECT_EQ(test, (u32)509, val);

	dst_width = 240;
	dst_height = 180;	/* zoom ratio x6_8 */
	hratio = GET_ZOOM_RATIO(src_width, dst_width);
	vratio = GET_ZOOM_RATIO(src_height, dst_height);
	output_id = 1;
	is_scaler_set_post_scaler_coef(tctx->pmio, output_id, hratio, vratio, sc_coefs, MCSC_SC_COEF_PLANE_NUM);

	/* check one of the horizontal UV coefficients randomly (2nd tap of phase 2) */
	val = MCSC_GET_F(tctx->pmio, MCSC_R_YUV_POSTPC_PC1_UV_H_COEFF_2_01,
		MCSC_F_YUV_POSTPC_PC1_UV_H_COEFF_2_1);
	KUNIT_EXPECT_EQ(test, (u32)383, val);

	dst_width = 160;
	dst_height = 120;	/* zoom ratio x4_8 */
	hratio = GET_ZOOM_RATIO(src_width, dst_width);
	vratio = GET_ZOOM_RATIO(src_height, dst_height);
	output_id = 2;
	is_scaler_set_post_scaler_coef(tctx->pmio, output_id, hratio, vratio, sc_coefs, MCSC_SC_COEF_PLANE_NUM);

	/* check one of the vertical Y coefficients randomly (3rd tap of phase 3) */
	val = MCSC_GET_F(tctx->pmio, MCSC_R_YUV_POSTPC_PC2_Y_V_COEFF_3_23,
		MCSC_F_YUV_POSTPC_PC2_Y_V_COEFF_3_2);
	KUNIT_EXPECT_EQ(test, (u32)153, val);

	dst_width = 80;
	dst_height = 60;	/* zoom ratio x2_8 */
	hratio = GET_ZOOM_RATIO(src_width, dst_width);
	vratio = GET_ZOOM_RATIO(src_height, dst_height);
	output_id = 0;
	is_scaler_set_post_scaler_coef(tctx->pmio, output_id, hratio, vratio, sc_coefs, MCSC_SC_COEF_PLANE_NUM);

	/* check one of the vertical UV coefficients randomly (4th tap of phase 4) */
	val = MCSC_GET_F(tctx->pmio, MCSC_R_YUV_POSTPC_PC0_UV_V_COEFF_4_23,
		MCSC_F_YUV_POSTPC_PC0_UV_V_COEFF_4_3);
	KUNIT_EXPECT_EQ(test, (u32)21, val);
}

static void pablo_hw_api_mcsc_set_hwfc_config_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;
	u32 output_id = MCSC_OUTPUT3;
	u32 format = DMA_INOUT_FORMAT_YUV420;
	u32 plane = 2;
	u32 width = 320, height = 240;
	u32 val;

	is_scaler_set_hwfc_config(tctx->pmio, output_id, format, plane,
		output_id * HWFC_DMA_ID_OFFSET, width, height, 1);

	val = MCSC_GET_F(tctx->pmio, MCSC_R_YUV_HWFC_TOTAL_WIDTH_BYTE1_A,
		MCSC_F_YUV_HWFC_TOTAL_WIDTH_BYTE1_A);
	KUNIT_EXPECT_EQ(test, width, val);

	val = MCSC_GET_F(tctx->pmio, MCSC_R_YUV_HWFC_IMAGE_HEIGHT,
		MCSC_F_YUV_HWFC_IMAGE_HEIGHT_A);
	KUNIT_EXPECT_EQ(test, height, val);

	output_id = MCSC_OUTPUT4;
	format = DMA_INOUT_FORMAT_YUV422;
	plane = 1;
	is_scaler_set_hwfc_config(tctx->pmio, output_id, format, plane,
		output_id * HWFC_DMA_ID_OFFSET, width, height, 1);

	val = MCSC_GET_F(tctx->pmio, MCSC_R_YUV_HWFC_TOTAL_IMAGE_BYTE0_B,
		MCSC_F_YUV_HWFC_TOTAL_IMAGE_BYTE0_B);
	KUNIT_EXPECT_EQ(test, (width * height) << 1, val);

	val = MCSC_GET_F(tctx->pmio, MCSC_R_YUV_HWFC_IMAGE_HEIGHT,
		MCSC_F_YUV_HWFC_IMAGE_HEIGHT_B);
	KUNIT_EXPECT_EQ(test, height, val);
}

static void pablo_hw_api_mcsc_get_payload_size_kunit_test(struct kunit *test)
{
	struct param_mcs_output output = { 0 };
	u32 payload, i, stride, height, result, plane = 2;

	/* sbwc */
	output.sbwc_type = DMA_INPUT_SBWC_LOSSY_32B;
	output.dma_format = DMA_INOUT_FORMAT_YUV420;
	output.dma_bitwidth = 8;
	output.full_output_width = 320;
	output.height = 240;
	stride = ALIGN(((output.full_output_width + 31) / 32) * 96, 32);

	for (i = 0; i < plane; i++) {
		height = i ? output.height / 2 : output.height;
		result = (height + MCSC_COMP_BLOCK_HEIGHT - 1) / MCSC_COMP_BLOCK_HEIGHT * stride;
		payload = is_scaler_get_payload_size(&output, i);
		KUNIT_EXPECT_EQ(test, payload, result);
	}

	/* normal */
	output.sbwc_type = DMA_INPUT_SBWC_DISABLE;
	for (i = 0; i < plane; i++) {
		payload = is_scaler_get_payload_size(&output, i);
		KUNIT_EXPECT_EQ(test, payload, (u32)0);
	}
}

static void pablo_hw_api_mcsc_smartscaler_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;
	const u32 src_width = 320;
	const u32 src_height = 240;
	const int scale_ratio[] = { -2, 1, 2, 3, 3 };
	const int valid_ratio_start_idx = 2;
	u32 dst_width, dst_height, i, hratio, vratio, smartscaler_ratio, prev_smartscaler_ratio = 0;
	u32 val = 0;

	for (i = 0; i < ARRAY_SIZE(scale_ratio); i++) {
		if (scale_ratio[i] < 0) { /* scale down */
			dst_width = src_width / abs(scale_ratio[i]);
			dst_height = src_height / abs(scale_ratio[i]);
		} else {
			dst_width = src_width * scale_ratio[i];
			dst_height = src_height * scale_ratio[i];
		}
		hratio = GET_ZOOM_RATIO(src_width, dst_width);
		vratio = GET_ZOOM_RATIO(src_height, dst_height);

		smartscaler_ratio = pablo_get_smartscaler_scale_ratio(min(hratio, vratio));
		if (i >= valid_ratio_start_idx)
			KUNIT_EXPECT_EQ(test, smartscaler_ratio, (u32)scale_ratio[i]);
		else
			KUNIT_EXPECT_EQ(test, smartscaler_ratio, SMART_SCALER_RATIO_DISABLED);

		pablo_set_smartscaler(tctx->pmio, prev_smartscaler_ratio, smartscaler_ratio,
				      dst_width, dst_height);
		prev_smartscaler_ratio = smartscaler_ratio;

		val = MCSC_GET_F(tctx->pmio, MCSC_R_YUV_DJAG_CTRL, MCSC_F_Y_SMARTSCALER_ENABLE);
		if (i >= valid_ratio_start_idx)
			KUNIT_EXPECT_EQ(test, 1, val);
		else
			KUNIT_EXPECT_EQ(test, 0, val);

		val = MCSC_GET_F(tctx->pmio, MCSC_R_Y_SMARTSCALER_CTRL,
				 MCSC_F_Y_SMARTSCALER_SCALE_RATIO);
		if (i >= valid_ratio_start_idx)
			KUNIT_EXPECT_EQ(test, smartscaler_ratio, val);
		else
			KUNIT_EXPECT_EQ(test, 0, val);

		if (prev_smartscaler_ratio != smartscaler_ratio) {
			val = MCSC_GET_F(tctx->pmio, MCSC_R_Y_SMARTSCALER_LUT_WRITE_VALUE,
					 MCSC_F_Y_SMARTSCALER_LUT_WRITE_VALUE);
			if (i >= valid_ratio_start_idx) {
				if (scale_ratio[i] == SMART_SCALER_RATIO_X2)
					KUNIT_EXPECT_EQ(test,
							kunit_smartscaler_lut_x2[KUNIT_LUT_SET_REGISTER_NUM_X2 - 1],
							val);
				else if (scale_ratio[i] == SMART_SCALER_RATIO_X3)
					KUNIT_EXPECT_EQ(test,
							kunit_smartscaler_lut_x3[KUNIT_LUT_SET_REGISTER_NUM_X3 - 1],
							val);
			} else
				KUNIT_EXPECT_EQ(test, 0, val);
		}
	}
}

static void pablo_hw_api_mcsc_hw_is_occurred_kunit_test(struct kunit *test)
{
	bool occur;
	u32 status;
	ulong type;

	/* TC#1. No interrupt. */
	status = 0;
	type = BIT_MASK(INT_FRAME_START);
	occur = mcsc_hw_is_occurred(status, type);
	KUNIT_EXPECT_EQ(test, occur, false);

	/* TC#2. Test each interrupt. */
	status = BIT_MASK(INTR0_MCSC_FRAME_START_INT);
	type = BIT_MASK(INT_FRAME_START);
	occur = mcsc_hw_is_occurred(status, type);
	KUNIT_EXPECT_EQ(test, occur, true);

	status = BIT_MASK(INTR0_MCSC_FRAME_END_INT);
	type = BIT_MASK(INT_FRAME_END);
	occur = mcsc_hw_is_occurred(status, type);
	KUNIT_EXPECT_EQ(test, occur, true);

	status = BIT_MASK(INTR0_MCSC_COREX_END_INT_0);
	type = BIT_MASK(INT_COREX_END);
	occur = mcsc_hw_is_occurred(status, type);
	KUNIT_EXPECT_EQ(test, occur, true);

	status = BIT_MASK(INTR0_MCSC_SETTING_DONE_INT);
	type = BIT_MASK(INT_SETTING_DONE);
	occur = mcsc_hw_is_occurred(status, type);
	KUNIT_EXPECT_EQ(test, occur, true);

	status = BIT_MASK(INTR0_MCSC_CMDQ_ERROR_INT);
	type = BIT_MASK(INT_ERR0);
	occur = mcsc_hw_is_occurred(status, type);
	KUNIT_EXPECT_EQ(test, occur, true);

	status = BIT_MASK(INTR1_MCSC_DMA_VOTF_LOST_FLUSH);
	type = BIT_MASK(INT_ERR1);
	occur = mcsc_hw_is_occurred(status, type);
	KUNIT_EXPECT_EQ(test, occur, true);

	/* TC#3. Test interrupt ovarlapping. */
	status = BIT_MASK(INTR0_MCSC_FRAME_START_INT);
	type = BIT_MASK(INTR0_MCSC_FRAME_START_INT) | BIT_MASK(INTR0_MCSC_FRAME_END_INT);
	occur = mcsc_hw_is_occurred(status, type);
	KUNIT_EXPECT_EQ(test, occur, false);

	status = BIT_MASK(INTR0_MCSC_FRAME_START_INT) | BIT_MASK(INTR0_MCSC_FRAME_END_INT);
	occur = mcsc_hw_is_occurred(status, type);
	KUNIT_EXPECT_EQ(test, occur, true);
}

static void pablo_hw_api_mcsc_hw_g_int_grp_en_kunit_test(struct kunit *test)
{
	u32 int_grp_en;

	int_grp_en = mcsc_hw_g_int_grp_en();

	KUNIT_EXPECT_EQ(test, int_grp_en, MCSC_INT_GRP_EN_MASK);
}

static void pablo_hw_api_mcsc_dma_max_cnt_kunit_test(struct kunit *test)
{
	u32 rdma_max_cnt, wdma_max_cnt;

	rdma_max_cnt = mcsc_hw_g_rdma_max_cnt();
	KUNIT_EXPECT_EQ(test, rdma_max_cnt, MCSC_RDMA_MAX);

	wdma_max_cnt = mcsc_hw_g_wdma_max_cnt();
	KUNIT_EXPECT_EQ(test, wdma_max_cnt, MCSC_WDMA_MAX);
}

static void pablo_hw_api_mcsc_hw_s_cotf_kunit_test(struct kunit *test)
{
	struct pablo_hw_api_mcsc_kunit_test_ctx *tctx = test->priv;
	u32 hf_enable;
	u32 val;
	int test_case;

	for (test_case = 0; test_case <= 1; ++test_case) {
		hf_enable = test_case;
		mcsc_hw_s_cotf(tctx->pmio, hf_enable);

		val = MCSC_GET_F(tctx->pmio, MCSC_R_IP_USE_OTF_PATH_01,
				 MCSC_F_IP_USE_OTF_IN_FOR_PATH_0);
		KUNIT_EXPECT_EQ(test, val, 1);

		val = MCSC_GET_F(tctx->pmio, MCSC_R_IP_USE_OTF_PATH_01,
				 MCSC_F_IP_USE_OTF_IN_FOR_PATH_1);
		KUNIT_EXPECT_EQ(test, val, hf_enable);
	}
}

static int __pablo_hw_api_mcsc_pmio_init(struct kunit *test)
{
	test_ctx.pmio_config.name = "mcsc";

	test_ctx.pmio_config.mmio_base = test_ctx.addr;

	test_ctx.pmio_config.cache_type = PMIO_CACHE_NONE;

	mcsc_hw_g_pmio_cfg(&test_ctx.pmio_config);

	test_ctx.pmio = pmio_init(NULL, NULL, &test_ctx.pmio_config);

	if (IS_ERR(test_ctx.pmio)) {
		err("failed to init mcsc PMIO: %ld", PTR_ERR(test_ctx.pmio));
		return -ENOMEM;
	}

	return 0;
}

static void __pablo_hw_api_mcsc_pmio_deinit(struct kunit *test)
{
	pmio_exit(test_ctx.pmio);
}

static int pablo_hw_api_mcsc_kunit_test_init(struct kunit *test)
{
	int ret, i;

	for (i = 0; i < MAX_SCALER_SCALING_RATIO_INDEX; i++) {
		memcpy(&test_ctx.sc_y_coef.poly_sc_h_coef[i], &h_coef_8tap[i], sizeof(struct scaler_filter_hcoef));
		memcpy(&test_ctx.sc_y_coef.post_sc_h_coef[i], &h_coef_8tap[i], sizeof(struct scaler_filter_hcoef));
		memcpy(&test_ctx.sc_y_coef.poly_sc_v_coef[i], &v_coef_4tap[i], sizeof(struct scaler_filter_vcoef));
		memcpy(&test_ctx.sc_y_coef.post_sc_v_coef[i], &v_coef_4tap[i], sizeof(struct scaler_filter_vcoef));

		memcpy(&test_ctx.sc_uv_coef.poly_sc_h_coef[i], &uv_h_coef_4tap[i], sizeof(struct scaler_filter_hcoef));
		memcpy(&test_ctx.sc_uv_coef.post_sc_h_coef[i], &uv_h_coef_4tap[i], sizeof(struct scaler_filter_hcoef));
		memcpy(&test_ctx.sc_uv_coef.poly_sc_v_coef[i], &uv_v_coef_4tap[i], sizeof(struct scaler_filter_vcoef));
		memcpy(&test_ctx.sc_uv_coef.post_sc_v_coef[i], &uv_v_coef_4tap[i], sizeof(struct scaler_filter_vcoef));
	}

	test_ctx.addr = kunit_kzalloc(test, 0x10000, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_ctx.addr);
	test->priv = &test_ctx;

	ret = __pablo_hw_api_mcsc_pmio_init(test);
	KUNIT_ASSERT_EQ(test, ret, 0);

	return 0;
}

static void pablo_hw_api_mcsc_kunit_test_exit(struct kunit *test)
{
	__pablo_hw_api_mcsc_pmio_deinit(test);

	kunit_kfree(test, test_ctx.addr);
	memset(&test_ctx, 0, sizeof(struct pablo_hw_api_mcsc_kunit_test_ctx));
}

static struct kunit_case pablo_hw_api_mcsc_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_api_mcsc_dump_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_djag_strip_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_poly_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_post_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_rdma_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_wdma_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_hwfc_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_get_idle_status_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_get_version_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_input_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_set_crc_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_set_poly_scaler_coef_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_set_post_scaler_coef_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_set_hwfc_config_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_get_payload_size_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_smartscaler_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_hw_is_occurred_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_hw_g_int_grp_en_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_dma_max_cnt_kunit_test),
	KUNIT_CASE(pablo_hw_api_mcsc_hw_s_cotf_kunit_test),
	{},
};

struct kunit_suite pablo_hw_api_mcsc_kunit_test_suite = {
	.name = "pablo-hw-api-mcsc-v14_0-kunit-test",
	.init = pablo_hw_api_mcsc_kunit_test_init,
	.exit = pablo_hw_api_mcsc_kunit_test_exit,
	.test_cases = pablo_hw_api_mcsc_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_api_mcsc_kunit_test_suite);

MODULE_LICENSE("GPL");

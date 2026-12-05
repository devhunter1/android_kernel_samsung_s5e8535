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

#include "is-hw-api-yuvp-v3_0.h"
#include "hardware/sfr/is-sfr-yuvp-v13_0.h"
#include "is-hw-common-dma.h"

static struct pablo_hw_api_yuvp_kunit_test_ctx {
	void *addr;
	struct pmio_config pmio_config;
	struct pablo_mmio *pmio;
	struct pmio_field *pmio_fields;
	struct yuvp_param_set param_set;
	struct yuvp_radial_cfg radial_cfg;
} test_ctx;

static struct is_rectangle yuvp_size_test_config[] = {
	{ 128, 32 }, /* min size */
	{ 4880, 12288 }, /* max size */
	{ 4032, 3024 }, /* customized size */
};

#define YUVP_WIDTH 1920
#define YUVP_HEIGHT 1080

enum yuvp_chain_demux_type {
	YUVP_DEMUX_RDMA_YUV444_TO_DTP = (1 << 0),
	YUVP_DEMUX_RDMA_YUV422_TO_COUT = (1 << 1),
	YUVP_DEMUX_SEGCONF_DRCTMC = (1 << 8),
	YUVP_DEMUX_SEGCONF_CCM = (1 << 9),
	YUVP_DEMUX_SEGCONF_PCC = (1 << 10),
	YUVP_DEMUX_SEGCONF_SHARPEN = (1 << 11),
};

/* CMDQ Interrupt group mask */
#define YUVP_INT_GRP_EN_MASK                                                                       \
	((0) | BIT_MASK(PCC_INT_GRP_FRAME_START) | BIT_MASK(PCC_INT_GRP_FRAME_END) |               \
	 BIT_MASK(PCC_INT_GRP_ERR_CRPT) | BIT_MASK(PCC_INT_GRP_CMDQ_HOLD) |                        \
	 BIT_MASK(PCC_INT_GRP_SETTING_DONE) | BIT_MASK(PCC_INT_GRP_DEBUG) |                        \
	 BIT_MASK(PCC_INT_GRP_ENABLE_ALL))

#define YUVP_LUT_REG_CNT 2560
#define YUVP_LUT_NUM	 2 // DRC, Face DRC

/* Define the test cases. */
static void pablo_hw_api_yuvp_hw_is_occurred0_kunit_test(struct kunit *test)
{
	u32 ret, status;
	int test_idx;
	u32 err_interrupt_list[] = {
		INTR0_YUVP_CMDQ_ERROR_INT,	  INTR0_YUVP_C_LOADER_ERROR_INT,
		INTR0_YUVP_COREX_ERROR_INT,	  INTR0_YUVP_CINFIFO_0_ERROR_INT,
		INTR0_YUVP_COUTFIFO_0_ERROR_INT,  INTR0_YUVP_COUTFIFO_1_ERROR_INT,
		INTR0_YUVP_VOTF_GLOBAL_ERROR_INT, INTR0_YUVP_VOTF_LOST_CONNECTION_INT,
		/* INTR1_YUVP_OTF_SEQ_ID_ERROR_INT, */
	};

	status = 1 << INTR0_YUVP_FRAME_START_INT;
	ret = yuvp_hw_is_occurred0(status, INTR_FRAME_START);
	KUNIT_EXPECT_EQ(test, ret, status);

	status = 1 << INTR0_YUVP_FRAME_END_INT;
	ret = yuvp_hw_is_occurred0(status, INTR_FRAME_END);
	KUNIT_EXPECT_EQ(test, ret, status);

	status = 1 << INTR0_YUVP_COREX_END_INT_0;
	ret = yuvp_hw_is_occurred0(status, INTR_COREX_END_0);
	KUNIT_EXPECT_EQ(test, ret, status);

	status = 1 << INTR0_YUVP_COREX_END_INT_1;
	ret = yuvp_hw_is_occurred0(status, INTR_COREX_END_1);
	KUNIT_EXPECT_EQ(test, ret, status);

	for (test_idx = 0; test_idx < ARRAY_SIZE(err_interrupt_list); test_idx++) {
		status = 1 << err_interrupt_list[test_idx];
		ret = yuvp_hw_is_occurred0(status, INTR_ERR);
		KUNIT_EXPECT_EQ(test, ret, status);
	}
}

static void pablo_hw_api_yuvp_hw_is_occurred1_kunit_test(struct kunit *test)
{
	u32 ret, status;

	status = 1 << INTR1_YUVP_VOTF_LOST_FLUSH;
	ret = yuvp_hw_is_occurred1(status, INTR_ERR);
	KUNIT_EXPECT_EQ(test, ret, status);

	ret = yuvp_hw_is_occurred1(status, INTR_SETTING_DONE);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_api_yuvp_hw_s_init_kunit_test(struct kunit *test)
{
	yuvp_hw_s_init(test_ctx.pmio);
}

static void pablo_hw_api_yuvp_hw_wait_idle_kunit_test(struct kunit *test)
{
	int ret;

	ret = yuvp_hw_wait_idle(test_ctx.pmio);

	KUNIT_EXPECT_EQ(test, ret, -ETIME);
}

static void pablo_hw_api_yuvp_hw_s_coutfifo_kunit_test(struct kunit *test)
{
	u32 val;
	u32 set_id = COREX_DIRECT;

	yuvp_hw_s_coutfifo(test_ctx.pmio, set_id);

	val = YUVP_GET_F(test_ctx.pmio, YUVP_R_YUV_COUTFIFO_INTERVALS,
			 YUVP_F_YUV_COUTFIFO_INTERVAL_HBLANK);
	KUNIT_EXPECT_EQ(test, val, HBLANK_CYCLE);

	val = YUVP_GET_F(test_ctx.pmio, YUVP_R_YUV_COUTFIFO_INTERVAL_VBLANK,
			 YUVP_F_YUV_COUTFIFO_INTERVAL_VBLANK);
	KUNIT_EXPECT_EQ(test, val, VBLANK_CYCLE);

	val = YUVP_GET_R(test_ctx.pmio, YUVP_R_YUV_COUTFIFO_ENABLE);
	KUNIT_EXPECT_EQ(test, val, 1);

	val = YUVP_GET_F(test_ctx.pmio, YUVP_R_YUV_COUTFIFO_CONFIG, YUVP_F_YUV_COUTFIFO_DEBUG_EN);
	KUNIT_EXPECT_EQ(test, val, 1);

	val = YUVP_GET_F(test_ctx.pmio, YUVP_R_YUV_COUTFIFO_CONFIG,
			 YUVP_F_YUV_COUTFIFO_VVALID_RISE_AT_FIRST_DATA_EN);
	KUNIT_EXPECT_EQ(test, val, 1);
}

static void pablo_hw_api_yuvp_hw_s_cinfifo_kunit_test(struct kunit *test)
{
	u32 val;
	u32 set_id = COREX_DIRECT;

	yuvp_hw_s_cinfifo(test_ctx.pmio, set_id);

	val = YUVP_GET_F(test_ctx.pmio, YUVP_R_YUV_CINFIFO_INTERVALS,
			 YUVP_F_YUV_CINFIFO_INTERVAL_HBLANK);
	KUNIT_EXPECT_EQ(test, val, HBLANK_CYCLE);

	val = YUVP_GET_R(test_ctx.pmio, YUVP_R_YUV_CINFIFO_ENABLE);
	KUNIT_EXPECT_EQ(test, val, 1);

	val = YUVP_GET_F(test_ctx.pmio, YUVP_R_YUV_CINFIFO_CONFIG,
			 YUVP_F_YUV_CINFIFO_STALL_BEFORE_FRAME_START_EN);
	KUNIT_EXPECT_EQ(test, val, 1);

	val = YUVP_GET_F(test_ctx.pmio, YUVP_R_YUV_CINFIFO_CONFIG, YUVP_F_YUV_CINFIFO_DEBUG_EN);
	KUNIT_EXPECT_EQ(test, val, 1);
}

static void pablo_hw_api_yuvp_hw_s_core_kunit_test(struct kunit *test)
{
	u32 val;
	u32 num_buffers = 0;
	u32 set_id = COREX_DIRECT;

	yuvp_hw_s_core(test_ctx.pmio, num_buffers, set_id);

	/* _yuvp_hw_s_common */
	if (IS_ENABLED(CONFIG_PABLO_ICTRL)) {
		val = YUVP_GET_R(test_ctx.pmio, YUVP_R_STAT_RDMACL_EN);
		KUNIT_EXPECT_EQ(test, val, 0);
	} else {
		val = YUVP_GET_R(test_ctx.pmio, YUVP_R_STAT_RDMACL_EN);
		KUNIT_EXPECT_EQ(test, val, 1);
	}

	/* _yuvp_hw_s_secure_id */
	val = YUVP_GET_R(test_ctx.pmio, YUVP_R_SECU_CTRL_SEQID);
	KUNIT_EXPECT_EQ(test, val, 0);
}


static void pablo_hw_api_yuvp_hw_s_rdma_init_kunit_test(struct kunit *test)
{
	int ret;
	struct is_common_dma dma = { 0 };
	struct yuvp_param_set *param_set = &test_ctx.param_set;
	struct param_dma_input dma_input;
	u32 clahe_grid_num = 1440;
	u32 drc_grid_w = YUVP_WIDTH, drc_grid_h = YUVP_HEIGHT;
	u32 cache_hint = 1;
	u32 comp_sbwc_en, payload_size, strip_offset, header_offset;
	u32 exp_payload_size, stride_p;

	dma.base = test_ctx.pmio;
	dma.available_bayer_format_map = 0x777 & IS_BAYER_FORMAT_MASK;
	pmio_dma_set_ops(&dma);

	param_set->stripe_input.index = 1;
	param_set->stripe_input.total_count = 1;
	param_set->stripe_input.start_pos_x = 10;

	dma_input.bitwidth = DMA_INOUT_BIT_WIDTH_12BIT;
	dma_input.format = DMA_INOUT_FORMAT_YUV422;
	dma_input.msb = DMA_INOUT_BIT_WIDTH_12BIT - 1;
	dma_input.order = DMA_INOUT_ORDER_CbCr;
	dma_input.width = YUVP_WIDTH;
	dma_input.height = YUVP_HEIGHT;

	dma.id = YUVP_RDMA_MAX;
	memcpy(&(param_set->dma_input), &dma_input, sizeof(struct param_dma_input));
	ret = yuvp_hw_s_rdma_init(&dma, param_set, 1, clahe_grid_num, drc_grid_w, drc_grid_h, 0,
				  cache_hint, &comp_sbwc_en, &payload_size, &strip_offset,
				  &header_offset);
	KUNIT_EXPECT_EQ(test, ret, SET_ERROR);

	dma.id = YUVP_RDMA_Y;
	ret = yuvp_hw_s_rdma_init(&dma, param_set, 1, clahe_grid_num, drc_grid_w, drc_grid_h, 0,
				  cache_hint, &comp_sbwc_en, &payload_size, &strip_offset,
				  &header_offset);
	KUNIT_EXPECT_EQ(test, ret, 0);

	param_set->dma_input.sbwc_type = DMA_INPUT_SBWC_LOSSY_64B;
	stride_p = ((dma_input.width + 31) / 32) * (128);
	exp_payload_size =
		((dma_input.height + YUVP_COMP_BLOCK_HEIGHT - 1) / YUVP_COMP_BLOCK_HEIGHT) *
		stride_p;
	ret = yuvp_hw_s_rdma_init(&dma, param_set, 1, clahe_grid_num, drc_grid_w, drc_grid_h, 0,
				  cache_hint, &comp_sbwc_en, &payload_size, &strip_offset,
				  &header_offset);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, comp_sbwc_en, 2);
	KUNIT_EXPECT_EQ(test, payload_size, exp_payload_size);

	dma.id = YUVP_RDMA_SEG;
	memcpy(&(param_set->dma_input_seg), &dma_input, sizeof(struct param_dma_input));
	param_set->dma_input_seg.sbwc_type = DMA_INPUT_SBWC_LOSSY_64B;
	ret = yuvp_hw_s_rdma_init(&dma, param_set, 1, clahe_grid_num, drc_grid_w, drc_grid_h, 0,
				  cache_hint, &comp_sbwc_en, &payload_size, &strip_offset,
				  &header_offset);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, comp_sbwc_en, 2);
	KUNIT_EXPECT_EQ(test, payload_size, 0);
	KUNIT_EXPECT_EQ(test, strip_offset, 128);
	KUNIT_EXPECT_EQ(test, header_offset, 1);

	dma.id = YUVP_RDMA_DRC0;
	memcpy(&(param_set->dma_input_drc), &dma_input, sizeof(struct param_dma_input));
	ret = yuvp_hw_s_rdma_init(&dma, param_set, 1, clahe_grid_num, drc_grid_w, drc_grid_h, 0,
				  cache_hint, &comp_sbwc_en, &payload_size, &strip_offset,
				  &header_offset);
	KUNIT_EXPECT_EQ(test, ret, 0);

	dma.id = YUVP_RDMA_CLAHE;
	memcpy(&(param_set->dma_input_clahe), &dma_input, sizeof(struct param_dma_input));
	ret = yuvp_hw_s_rdma_init(&dma, param_set, 1, clahe_grid_num, drc_grid_w, drc_grid_h, 0,
				  cache_hint, &comp_sbwc_en, &payload_size, &strip_offset,
				  &header_offset);
	KUNIT_EXPECT_EQ(test, ret, 0);

	dma.id = YUVP_RDMA_PCC_HIST;
	memcpy(&(param_set->dma_input_pcchist), &dma_input, sizeof(struct param_dma_input));
	ret = yuvp_hw_s_rdma_init(&dma, param_set, 1, clahe_grid_num, drc_grid_w, drc_grid_h, 0,
				  cache_hint, &comp_sbwc_en, &payload_size, &strip_offset,
				  &header_offset);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_api_yuvp_hw_rdma_create_kunit_test(struct kunit *test)
{
	int ret;
	struct is_common_dma dma = { 0 };
	u32 dma_id = 0;
	unsigned int dma_info[][2] = {
		{ YUVP_R_YUV_RDMAY_EN, YUVP_F_YUV_RDMAY_EN },
		{ YUVP_R_YUV_RDMAU_EN, YUVP_F_YUV_RDMAU_EN },
		{ YUVP_R_YUV_RDMAV_EN, YUVP_F_YUV_RDMAV_EN },
		{ YUVP_R_STAT_RDMADRC_EN, YUVP_F_STAT_RDMADRC_EN },
		{ YUVP_R_STAT_RDMADRC1_EN, YUVP_F_STAT_RDMADRC1_EN },
		{ YUVP_R_STAT_RDMASEG_EN, YUVP_F_STAT_RDMASEG_EN },
		{ YUVP_R_STAT_RDMAPCCHIST_EN, YUVP_F_STAT_RDMAPCCHIST_EN },
		{ YUVP_R_STAT_RDMACLAHE_EN, YUVP_F_STAT_RDMACLAHE_EN },
	};

	for (dma_id = YUVP_RDMA_Y; dma_id < YUVP_RDMA_MAX; dma_id++) {
		ret = yuvp_hw_rdma_create(&dma, test_ctx.pmio, dma_id);
		KUNIT_EXPECT_EQ(test, ret, 0);
		KUNIT_EXPECT_EQ(test, dma.reg_ofs, dma_info[dma_id][0]);
		KUNIT_EXPECT_EQ(test, dma.field_ofs, dma_info[dma_id][1]);
	}

	/* DMA id err test */
	dma_id = YUVP_RDMA_MAX;
	ret = yuvp_hw_rdma_create(&dma, test_ctx.pmio, dma_id);
	KUNIT_EXPECT_EQ(test, ret, SET_ERROR);
}

static void pablo_hw_api_yuvp_hw_s_dma_cache_hint_kunit_test(struct kunit *test)
{
	int ret;
	u32 cache_hint = 0;

	ret = yuvp_hw_get_rdma_cache_hint(YUVP_RDMA_Y, &cache_hint);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, cache_hint, 0x7);

	ret = yuvp_hw_get_rdma_cache_hint(YUVP_RDMA_MAX, &cache_hint);
	KUNIT_EXPECT_EQ(test, ret, -1);

	cache_hint = 0;
	ret = yuvp_hw_get_rdma_cache_hint(YUVP_WDMA_PCC_HIST, &cache_hint);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, cache_hint, 0x7);

	ret = yuvp_hw_get_rdma_cache_hint(YUVP_WDMA_MAX, &cache_hint);
}

static void pablo_hw_api_yuvp_hw_get_input_dva_kunit_test(struct kunit *test)
{
	int ret;
	struct yuvp_param_set *param_set = &test_ctx.param_set;
	u32 cmd, dma_id = 0;
	dma_addr_t *input_dva;
	dma_addr_t *exp_dva[] = {
		param_set->input_dva,	      param_set->input_dva,	  param_set->input_dva,
		param_set->input_dva_drc,     param_set->input_dva_drc,	  param_set->input_dva_seg,
		param_set->input_dva_pcchist, param_set->input_dva_clahe,
	};

	param_set->dma_input.cmd = 1;
	param_set->dma_input_seg.cmd = 1;
	param_set->dma_input_drc.cmd = 1;
	param_set->dma_input_clahe.cmd = 1;
	param_set->dma_input_pcchist.cmd = 1;

	param_set->dma_input.plane = DMA_INOUT_PLANE_3;

	for (dma_id = YUVP_RDMA_Y; dma_id < YUVP_RDMA_MAX; dma_id++) {
		cmd = 0;
		input_dva = NULL;
		ret = yuvp_hw_get_input_dva(dma_id, &cmd, &input_dva, param_set, 0);
		KUNIT_EXPECT_EQ(test, ret, 0);
		KUNIT_EXPECT_EQ(test, (unsigned long long)input_dva,
				(unsigned long long)exp_dva[dma_id]);
		KUNIT_EXPECT_EQ(test, cmd, 1);
	}

	dma_id = YUVP_RDMA_V;
	param_set->dma_input.plane = DMA_INOUT_PLANE_1;
	cmd = 0;
	input_dva = NULL;
	ret = yuvp_hw_get_input_dva(dma_id, &cmd, &input_dva, param_set, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_NULL(test, input_dva);
	KUNIT_EXPECT_EQ(test, cmd, 0);

	dma_id = YUVP_RDMA_DRC1;
	cmd = 0;
	input_dva = NULL;
	ret = yuvp_hw_get_input_dva(dma_id, &cmd, &input_dva, param_set, 1);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, (unsigned long long)input_dva,
			(unsigned long long)param_set->input_dva_drc);
	KUNIT_EXPECT_EQ(test, cmd, DMA_INPUT_COMMAND_DISABLE);

	dma_id = YUVP_RDMA_MAX;
	ret = yuvp_hw_get_input_dva(dma_id, &cmd, &input_dva, param_set, 0);
	KUNIT_EXPECT_EQ(test, ret, -1);
}

static void pablo_hw_api_yuvp_hw_s_rdma_corex_id_kunit_test(struct kunit *test)
{
	struct is_common_dma dma = { 0 };
	u32 set_id = COREX_DIRECT;

	yuvp_hw_s_rdma_corex_id(&dma, set_id);
}

static void pablo_hw_api_yuvp_hw_s_rdma_addr_kunit_test(struct kunit *test)
{
	int ret;
	struct is_common_dma dma = { 0 };
	dma_addr_t addr = 0;
	u32 plane = 0;
	u32 num_buffers = 0;
	int buf_idx = 0;
	u32 comp_sbwc_en = 0;
	u32 payload_size = 0;
	u32 strip_offset = 0;
	u32 header_offset = 0;

	ret = yuvp_hw_s_rdma_addr(&dma, &addr, plane, num_buffers, buf_idx, comp_sbwc_en,
				  payload_size, strip_offset, header_offset);
	KUNIT_EXPECT_EQ(test, ret, 0);

	dma.id = YUVP_RDMA_MAX;
	ret = yuvp_hw_s_rdma_addr(&dma, &addr, plane, num_buffers, buf_idx, comp_sbwc_en,
				  payload_size, strip_offset, header_offset);
	KUNIT_EXPECT_EQ(test, ret, SET_ERROR);
}

static void pablo_hw_api_yuvp_hw_s_wdma_init_kunit_test(struct kunit *test)
{
	int ret;
	struct is_common_dma dma = { 0 };
	struct yuvp_param_set *param_set = &test_ctx.param_set;
	u32 cmd = 0;
	u32 cache_hint = 1;
	u32 sbwc_en, payload_size;
	u32 exp_data[][3] = {
		{ DMA_INPUT_SBWC_LOSSYLESS_32B, 1, (YUVP_PCC_HIST_WIDTH / 32) * 192 },
		{ DMA_INPUT_SBWC_LOSSY_32B, 2, YUVP_PCC_HIST_WIDTH / 32 * 128 },
		{ DMA_INPUT_SBWC_LOSSYLESS_64B, 1, 1 },
		{ DMA_INPUT_SBWC_DISABLE, 0, 0 },
		{ DMA_INPUT_SBWC_LOSSY_64B, 2, 1 },
		{ DMA_INPUT_SBWC_DISABLE, 0, 0 },
	};
	u32 sbwc_loop = ARRAY_SIZE(exp_data) / 3;
	u32 sbwc_idx;

	dma.base = test_ctx.pmio;
	dma.available_bayer_format_map = 0x777 & IS_BAYER_FORMAT_MASK;
	pmio_dma_set_ops(&dma);

	ret = yuvp_hw_s_wdma_init(&dma, param_set, cmd, 0, 0, 0, 0, cache_hint, &sbwc_en,
				  &payload_size);
	KUNIT_EXPECT_EQ(test, ret, 0);

	dma.id = YUVP_WDMA_PCC_HIST;

	param_set->dma_output_pcchist.bitwidth = DMA_INOUT_BIT_WIDTH_12BIT;
	param_set->dma_output_pcchist.format = DMA_INOUT_FORMAT_YUV422;
	param_set->dma_output_pcchist.msb = DMA_INOUT_BIT_WIDTH_12BIT - 1;
	param_set->dma_output_pcchist.order = DMA_INOUT_ORDER_CbCr;
	param_set->dma_output_pcchist.width = YUVP_WIDTH;
	param_set->dma_output_pcchist.height = YUVP_HEIGHT;

	cmd = 1;
	for (sbwc_idx = 0; sbwc_idx < sbwc_loop; sbwc_idx++) {
		param_set->dma_output_pcchist.sbwc_type = exp_data[sbwc_idx][0];
		ret = yuvp_hw_s_wdma_init(&dma, param_set, cmd, 0, 0, 0, 0, cache_hint, &sbwc_en,
					  &payload_size);
		KUNIT_EXPECT_EQ(test, ret, 0);
		KUNIT_EXPECT_EQ(test, sbwc_en, exp_data[sbwc_idx][1]);
		KUNIT_EXPECT_EQ(test, payload_size, exp_data[sbwc_idx][2]);
	}
}

static void pablo_hw_api_yuvp_hw_wdma_create_kunit_test(struct kunit *test)
{
	int ret;
	struct is_common_dma dma = { 0 };
	u32 dma_id = 0;
	int test_idx;

	for (test_idx = YUVP_WDMA_PCC_HIST; test_idx < YUVP_WDMA_MAX; test_idx++) {
		dma_id = test_idx;

		ret = yuvp_hw_wdma_create(&dma, test_ctx.pmio, dma_id);
		KUNIT_EXPECT_EQ(test, ret, 0);
	}

	/* DMA id err test */
	dma_id = -1;
	ret = yuvp_hw_wdma_create(&dma, test_ctx.pmio, dma_id);
	KUNIT_EXPECT_EQ(test, ret, SET_ERROR);
}

static void pablo_hw_api_yuvp_hw_get_output_dva_kunit_test(struct kunit *test)
{
	int ret;
	struct yuvp_param_set *param_set = &test_ctx.param_set;
	u32 cmd;
	dma_addr_t *output_dva;

	param_set->dma_output_pcchist.cmd = 1;

	ret = yuvp_hw_get_output_dva(YUVP_WDMA_PCC_HIST, &cmd, &output_dva, param_set);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, (unsigned long long)output_dva,
			(unsigned long long)param_set->output_dva_pcchist);
	KUNIT_EXPECT_EQ(test, cmd, 1);

	ret = yuvp_hw_get_output_dva(YUVP_WDMA_MAX, &cmd, &output_dva, param_set);
	KUNIT_EXPECT_EQ(test, ret, -1);
}

static void pablo_hw_api_yuvp_hw_s_wdma_corex_id_kunit_test(struct kunit *test)
{
	struct is_common_dma dma = { 0 };
	u32 set_id = COREX_DIRECT;

	yuvp_hw_s_wdma_corex_id(&dma, set_id);
}

static void pablo_hw_api_yuvp_hw_s_wdma_addr_kunit_test(struct kunit *test)
{
	int ret;
	struct is_common_dma dma = { 0 };
	dma_addr_t addr = 0;
	u32 plane = 0;
	u32 num_buffers = 0;
	int buf_idx = 0;
	u32 comp_sbwc_en = 0;
	u32 payload_size = 0;

	ret = yuvp_hw_s_wdma_addr(&dma, &addr, plane, num_buffers, buf_idx, comp_sbwc_en,
				  payload_size);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_api_yuvp_hw_g_int_en_kunit_test(struct kunit *test)
{
	struct pablo_common_ctrl_cfg cfg = {
		0,
	};
	int ret;

	yuvp_hw_g_int_en(cfg.int_en);
	KUNIT_EXPECT_EQ(test, cfg.int_en[PCC_INT_0], INT0_YUVP_EN_MASK);
	KUNIT_EXPECT_EQ(test, cfg.int_en[PCC_INT_1], INT1_YUVP_EN_MASK);
	KUNIT_EXPECT_EQ(test, cfg.int_en[PCC_CMDQ_INT], 0);
	KUNIT_EXPECT_EQ(test, cfg.int_en[PCC_COREX_INT], 0);

	ret = yuvp_hw_g_int_grp_en();
	KUNIT_EXPECT_EQ(test, ret, YUVP_INT_GRP_EN_MASK);
}

static void pablo_hw_api_yuvp_hw_s_strip_kunit_test(struct kunit *test)
{
	u32 set_id = COREX_DIRECT;
	u32 stripe_enable = 0;
	u32 start_pos = 0;
	int ret;

	ret = yuvp_hw_s_strip(test_ctx.pmio, set_id, stripe_enable, start_pos, YUVP_STRIP_TYPE_NONE,
			      0, 0, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_api_yuvp_hw_s_size_kunit_test(struct kunit *test)
{
	u32 set_id = COREX_DIRECT;
	u32 width, height;
	u32 stripe_enable = 0;
	int test_idx;
	u32 val;

	for (test_idx = 0; test_idx < ARRAY_SIZE(yuvp_size_test_config); test_idx++) {
		width = yuvp_size_test_config[test_idx].w;
		height = yuvp_size_test_config[test_idx].h;

		yuvp_hw_s_size(test_ctx.pmio, set_id, width, height, stripe_enable);
		val = YUVP_GET_R(test_ctx.pmio + GET_COREX_OFFSET(set_id), YUVP_R_CHAIN_IMG_SIZE);
		KUNIT_EXPECT_EQ(test, val, width << 16 | height);
	}
}

static void pablo_hw_api_yuvp_hw_s_input_path_kunit_test(struct kunit *test)
{
	int path = YUVP_INPUT_OTF;
	u32 set_id = COREX_DIRECT;
	u32 set_val, expected_val = 1;

	yuvp_hw_s_input_path(test_ctx.pmio, set_id, path);
	set_val = YUVP_GET_F(test_ctx.pmio, YUVP_R_IP_USE_OTF_PATH_01,
			     YUVP_F_IP_USE_OTF_IN_FOR_PATH_0);
	KUNIT_EXPECT_EQ(test, set_val, expected_val);
}

static void pablo_hw_api_yuvp_hw_s_output_path_kunit_test(struct kunit *test)
{
	int path = YUVP_INPUT_OTF;
	u32 set_id = COREX_DIRECT;
	u32 set_val, expected_val = 1;

	yuvp_hw_s_output_path(test_ctx.pmio, set_id, path);
	set_val = YUVP_GET_F(test_ctx.pmio, YUVP_R_IP_USE_OTF_PATH_01,
			     YUVP_F_IP_USE_OTF_OUT_FOR_PATH_0);
	KUNIT_EXPECT_EQ(test, set_val, expected_val);
}

static void pablo_hw_api_yuvp_hw_s_demux_enable_kunit_test(struct kunit *test)
{
	int ret;
	struct yuvp_param_set *param_set = &test_ctx.param_set;
	struct is_yuvp_config config = {
		0,
	};
	u32 exp_val;

	param_set->dma_input.cmd = DMA_INPUT_COMMAND_ENABLE;

	param_set->dma_input.format = DMA_INOUT_FORMAT_YUV444;
	exp_val = YUVP_DEMUX_RDMA_YUV444_TO_DTP;
	yuvp_hw_s_demux_enable(test_ctx.pmio, COREX_DIRECT, param_set, config);
	ret = YUVP_GET_R(test_ctx.pmio + GET_COREX_OFFSET(COREX_DIRECT), YUVP_R_CHAIN_DEMUX_ENABLE);
	KUNIT_EXPECT_EQ(test, ret, exp_val);

	param_set->dma_input.format = DMA_INOUT_FORMAT_YUV422;
	exp_val = YUVP_DEMUX_RDMA_YUV422_TO_COUT;
	yuvp_hw_s_demux_enable(test_ctx.pmio, COREX_DIRECT, param_set, config);
	ret = YUVP_GET_R(test_ctx.pmio + GET_COREX_OFFSET(COREX_DIRECT), YUVP_R_CHAIN_DEMUX_ENABLE);
	KUNIT_EXPECT_EQ(test, ret, exp_val);

	param_set->dma_input_seg.cmd = DMA_INPUT_COMMAND_ENABLE;
	config.drc_contents_aware_isp_en = 1;
	exp_val |= YUVP_DEMUX_SEGCONF_DRCTMC;
	config.ccm_contents_aware_isp_en = 1;
	exp_val |= YUVP_DEMUX_SEGCONF_CCM;
	config.pcc_contents_aware_isp_en = 1;
	exp_val |= YUVP_DEMUX_SEGCONF_PCC;
	config.sharpen_contents_aware_isp_en = 1;
	exp_val |= YUVP_DEMUX_SEGCONF_SHARPEN;
	yuvp_hw_s_demux_enable(test_ctx.pmio, COREX_DIRECT, param_set, config);
	ret = YUVP_GET_R(test_ctx.pmio + GET_COREX_OFFSET(COREX_DIRECT), YUVP_R_CHAIN_DEMUX_ENABLE);
	KUNIT_EXPECT_EQ(test, ret, exp_val);
}

static void pablo_hw_api_yuvp_hw_s_mux_dtp_kunit_test(struct kunit *test)
{
	int type = 0;
	u32 val;
	u32 set_id = COREX_DIRECT;

	yuvp_hw_s_mux_dtp(test_ctx.pmio, set_id, type);

	val = YUVP_GET_R(test_ctx.pmio, YUVP_R_CHAIN_MUX_SELECT);
	KUNIT_EXPECT_EQ(test, val, type);
}

static void pablo_hw_api_yuvp_hw_s_mux_cout_sel_kunit_test(struct kunit *test)
{
	int ret;
	struct yuvp_param_set *param_set = &test_ctx.param_set;

	param_set->dma_input.cmd = DMA_INPUT_COMMAND_ENABLE;

	param_set->dma_input.format = DMA_INOUT_FORMAT_YUV444;
	yuvp_hw_s_mux_cout_sel(test_ctx.pmio, COREX_DIRECT, param_set);
	ret = YUVP_GET_F(test_ctx.pmio + GET_COREX_OFFSET(COREX_DIRECT), YUVP_R_CHAIN_MUX_SELECT,
			 YUVP_F_MUX_COUTFIFO_SELECT);
	KUNIT_EXPECT_EQ(test, ret, 0);

	param_set->dma_input.format = DMA_INOUT_FORMAT_YUV422;
	yuvp_hw_s_mux_cout_sel(test_ctx.pmio, COREX_DIRECT, param_set);
	ret = YUVP_GET_F(test_ctx.pmio + GET_COREX_OFFSET(COREX_DIRECT), YUVP_R_CHAIN_MUX_SELECT,
			 YUVP_F_MUX_COUTFIFO_SELECT);
	KUNIT_EXPECT_EQ(test, ret, 1);
}

static void pablo_hw_api_yuvp_hw_s_mux_segconf_sel_kunit_test(struct kunit *test)
{
	int ret;
	u32 exp_sel;

	for (exp_sel = 0; exp_sel < 2; exp_sel++) {
		yuvp_hw_s_mux_segconf_sel(test_ctx.pmio, COREX_DIRECT, exp_sel);
		ret = YUVP_GET_F(test_ctx.pmio + GET_COREX_OFFSET(COREX_DIRECT),
				 YUVP_R_CHAIN_MUX_SELECT, YUVP_F_MUX_SEGCONF_SELECT);
		KUNIT_EXPECT_EQ(test, ret, exp_sel);
	}
}

static void pablo_hw_api_yuvp_hw_s_mono_mode_kunit_test(struct kunit *test)
{
	u32 set_id = COREX_DIRECT;

	yuvp_hw_s_mono_mode(test_ctx.pmio, set_id, false);
}

static void pablo_hw_api_yuvp_hw_dma_dump_kunit_test(struct kunit *test)
{
	struct is_common_dma dma = { 0 };

	yuvp_hw_dma_dump(&dma);
}

static void pablo_hw_api_yuvp_hw_dump_kunit_test(struct kunit *test)
{
	yuvp_hw_dump(test_ctx.pmio, IS_REG_DUMP_CR, IS_REG_DUMP_TO_KLOG);
	yuvp_hw_dump(test_ctx.pmio, IS_REG_DUMP_DBG_STATE, IS_REG_DUMP_TO_KLOG);
	yuvp_hw_dump(test_ctx.pmio, IS_REG_DUMP_MODE_NUM, IS_REG_DUMP_TO_KLOG);
}

static void pablo_hw_api_yuvp_hw_s_bypass_kunit_test(struct kunit *test)
{
	int ret;

	yuvp_hw_s_block_bypass(test_ctx.pmio, COREX_DIRECT);

	ret = yuvp_hw_g_block_bypass(test_ctx.pmio, COREX_DIRECT);
	KUNIT_EXPECT_EQ(test, ret, 1);

	yuvp_hw_s_clahe_bypass(test_ctx.pmio, COREX_DIRECT, 1);

	ret = YUVP_GET_R(test_ctx.pmio + GET_COREX_OFFSET(COREX_DIRECT), YUVP_R_RGB_CLAHE_BYPASS);
	KUNIT_EXPECT_EQ(test, ret, 1);

	/* Not support but for code coverage*/
	yuvp_hw_s_svhist_bypass(test_ctx.pmio, COREX_DIRECT, 1);
}

static void pablo_hw_api_yuvp_hw_s_cnr_size_kunit_test(struct kunit *test)
{
	int ret;
	u32 strip_enable = 1;
	struct yuvp_radial_cfg *radial_cfg = &test_ctx.radial_cfg;

	ret = yuvp_hw_s_cnr_size(test_ctx.pmio, COREX_DIRECT, 0, YUVP_WIDTH, YUVP_WIDTH,
				 YUVP_HEIGHT, strip_enable, radial_cfg);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_api_yuvp_hw_s_sharpen_size_kunit_test(struct kunit *test)
{
	u32 ret;
	u32 width = 16320;
	u32 height = 12240;
	u32 cap_wdt = 4000;
	u32 cap_hgt = 3000;
	u32 binning_val = 1000;
	u32 strip_enable = 1;
	struct yuvp_radial_cfg *radial_cfg = &test_ctx.radial_cfg;
	int start_crop_x, start_crop_y;
	u32 offset_x, offset_y;
	u32 yuvpp_strip_start_pos = 0;
	u32 exp_val;
	u32 sensor_center_x, sensor_center_y;

	radial_cfg->sensor_crop_x = 40;
	radial_cfg->sensor_crop_y = 40;
	radial_cfg->sensor_full_width = width;
	radial_cfg->sensor_full_height = height;
	radial_cfg->sensor_binning_x = cap_wdt;
	radial_cfg->sensor_binning_y = cap_wdt;
	radial_cfg->bns_binning_x = binning_val;
	radial_cfg->bns_binning_y = binning_val;
	radial_cfg->sw_binning_x = binning_val;
	radial_cfg->sw_binning_y = binning_val;

	offset_x = radial_cfg->sensor_crop_x +
		   (radial_cfg->bns_binning_x *
		    (radial_cfg->rgbp_crop_offset_x + yuvpp_strip_start_pos) / 1000);
	offset_y = radial_cfg->sensor_crop_y +
		   (radial_cfg->bns_binning_y * radial_cfg->rgbp_crop_offset_y / 1000);

	sensor_center_x = (radial_cfg->sensor_full_width >> 1) & (~0x1);
	sensor_center_y = (radial_cfg->sensor_full_height >> 1) & (~0x1);

	start_crop_x = -sensor_center_x + radial_cfg->sensor_binning_x * offset_x / 1000;
	start_crop_y = -sensor_center_y + radial_cfg->sensor_binning_y * offset_y / 1000;
	exp_val = (((start_crop_y & 0xffff) << 16) | (start_crop_x & 0xffff));

	yuvp_hw_s_sharpen_size(test_ctx.pmio, COREX_DIRECT, 0, cap_wdt, cap_wdt, cap_hgt,
			       strip_enable, radial_cfg);

	ret = YUVP_GET_R(test_ctx.pmio + GET_COREX_OFFSET(COREX_DIRECT),
			 YUVP_R_YUV_SHARPENHANCER_CROP);
	KUNIT_EXPECT_EQ(test, ret, exp_val);

	ret = YUVP_GET_R(test_ctx.pmio + GET_COREX_OFFSET(COREX_DIRECT),
			 YUVP_R_YUV_SHARPENHANCER_BINNING);
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static void pablo_hw_api_yuvp_hw_s_dtp_pattern_kunit_test(struct kunit *test)
{
	u32 set_id = COREX_DIRECT;
	enum yuvp_dtp_pattern pattern = YUVP_DTP_PATTERN_SOLID;
	u32 val;

	yuvp_hw_s_dtp_pattern(test_ctx.pmio, set_id, pattern);

	val = YUVP_GET_R(test_ctx.pmio + GET_COREX_OFFSET(set_id), YUVP_R_YUV_DTP_BYPASS);
	KUNIT_EXPECT_EQ(test, val, 0);
	val = YUVP_GET_R(test_ctx.pmio + GET_COREX_OFFSET(set_id),
			 YUVP_R_YUV_DTP_TEST_PATTERN_MODE);
	KUNIT_EXPECT_EQ(test, val, pattern);
}

static void pablo_hw_api_yuvp_hw_g_count_kunit_test(struct kunit *test)
{
	u32 ret;

	ret = yuvp_hw_g_rdma_max_cnt();
	KUNIT_EXPECT_EQ(test, ret, YUVP_RDMA_MAX);

	ret = yuvp_hw_g_wdma_max_cnt();
	KUNIT_EXPECT_EQ(test, ret, YUVP_WDMA_MAX);

	ret = yuvp_hw_g_reg_cnt();
	KUNIT_EXPECT_EQ(test, ret, YUVP_REG_CNT + YUVP_LUT_REG_CNT * YUVP_LUT_NUM);
}

static void pablo_hw_api_yuvp_hw_s_crc_kunit_test(struct kunit *test)
{
	u32 seed = 0;

	yuvp_hw_s_crc(test_ctx.pmio, seed);
}

static void pablo_hw_api_yuvp_hw_s_strgen_kunit_test(struct kunit *test)
{
	u32 set_id = COREX_DIRECT;
	u32 val;

	yuvp_hw_s_strgen(test_ctx.pmio, set_id);

	val = YUVP_GET_F(test_ctx.pmio, YUVP_R_YUV_CINFIFO_CONFIG,
			 YUVP_F_YUV_CINFIFO_STRGEN_MODE_EN);
	KUNIT_EXPECT_EQ(test, val, 1);

	val = YUVP_GET_F(test_ctx.pmio, YUVP_R_YUV_CINFIFO_CONFIG,
			 YUVP_F_YUV_CINFIFO_STRGEN_MODE_DATA_TYPE);
	KUNIT_EXPECT_EQ(test, val, 0);

	val = YUVP_GET_F(test_ctx.pmio, YUVP_R_YUV_CINFIFO_CONFIG,
			 YUVP_F_YUV_CINFIFO_STRGEN_MODE_DATA);
	KUNIT_EXPECT_EQ(test, val, 128);
}

static int __pablo_hw_api_yuvp_pmio_init(struct kunit *test)
{
	test_ctx.pmio_config.name = "yuvp";

	test_ctx.pmio_config.mmio_base = test_ctx.addr;

	test_ctx.pmio_config.cache_type = PMIO_CACHE_NONE;

	yuvp_hw_init_pmio_config(&test_ctx.pmio_config);

	test_ctx.pmio = pmio_init(NULL, NULL, &test_ctx.pmio_config);

	if (IS_ERR(test_ctx.pmio)) {
		err("failed to init yuvp PMIO: %ld", PTR_ERR(test_ctx.pmio));
		return -ENOMEM;
	}

	return 0;
}

static void __pablo_hw_api_yuvp_pmio_deinit(struct kunit *test)
{
	pmio_exit(test_ctx.pmio);
}

static int pablo_hw_api_yuvp_kunit_test_init(struct kunit *test)
{
	int ret;

	test_ctx.addr = kunit_kzalloc(test, 0x10000, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_ctx.addr);

	ret = __pablo_hw_api_yuvp_pmio_init(test);
	KUNIT_ASSERT_EQ(test, ret, 0);

	return 0;
}

static void pablo_hw_api_yuvp_kunit_test_exit(struct kunit *test)
{
	__pablo_hw_api_yuvp_pmio_deinit(test);

	kunit_kfree(test, test_ctx.addr);
	memset(&test_ctx, 0, sizeof(struct pablo_hw_api_yuvp_kunit_test_ctx));
}

static struct kunit_case pablo_hw_api_yuvp_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_api_yuvp_hw_is_occurred0_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_is_occurred1_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_init_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_wait_idle_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_coutfifo_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_cinfifo_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_core_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_rdma_init_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_rdma_create_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_dma_cache_hint_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_get_input_dva_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_rdma_corex_id_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_rdma_addr_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_wdma_init_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_wdma_create_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_get_output_dva_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_wdma_corex_id_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_wdma_addr_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_g_int_en_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_strip_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_size_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_input_path_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_output_path_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_demux_enable_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_mux_dtp_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_mux_cout_sel_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_mux_segconf_sel_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_mono_mode_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_dma_dump_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_dump_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_bypass_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_cnr_size_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_sharpen_size_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_dtp_pattern_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_g_count_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_crc_kunit_test),
	KUNIT_CASE(pablo_hw_api_yuvp_hw_s_strgen_kunit_test),
	{},
};

struct kunit_suite pablo_hw_api_yuvp_kunit_test_suite = {
	.name = "pablo-hw-api-yuvp-v13_0-kunit-test",
	.init = pablo_hw_api_yuvp_kunit_test_init,
	.exit = pablo_hw_api_yuvp_kunit_test_exit,
	.test_cases = pablo_hw_api_yuvp_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_api_yuvp_kunit_test_suite);

MODULE_LICENSE("GPL");

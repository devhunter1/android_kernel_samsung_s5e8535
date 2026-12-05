// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * YUVSC HW control APIs
 *
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "is-hw.h"
#include "pmio.h"
#include "is-hw-common-dma.h"
#include "is-hw-dvfs.h"
#include "sfr/pablo-sfr-yuvsc-v15_0.h"
#include "pablo-hw-api-yuvsc.h"

/* PMIO MACRO */
#define SET_CR(base, R, val)		PMIO_SET_R(base, R, val)
#define SET_CR_F(base, R, F, val)	PMIO_SET_F(base, R, F, val)
#define SET_CR_V(base, reg_val, F, val) PMIO_SET_V(base, reg_val, F, val)

#define GET_CR(base, R)	     PMIO_GET_R(base, R)
#define GET_CR_F(base, R, F) PMIO_GET_F(base, R, F)

/* LOG MACRO */
#define HW_NAME			       "YUVSC"
#define yuvsc_info(fmt, args...)       info_hw("[%s]" fmt "\n", HW_NAME, ##args)
#define yuvsc_dbg(level, fmt, args...) dbg_hw(level, "[%s]" fmt "\n", HW_NAME, ##args)
#define yuvsc_warn(fmt, args...)       warn_hw("[%s]" fmt, HW_NAME, ##args)
#define yuvsc_err(fmt, args...)	       err_hw("[%s]" fmt, HW_NAME, ##args)

#define GET_HW(hw_ip)			   ((struct pablo_hw_yuvsc *)hw_ip->priv_info)
#define CALL_HW_YUVSC_OPS(hw, op, args...) ((hw && hw->ops) ? hw->ops->op(args) : 0)

/* CMDQ Interrupt group mask */
#define YUVSC_INT_GRP_EN_MASK	((0)\
	|BIT_MASK(PCC_INT_GRP_FRAME_START)\
	|BIT_MASK(PCC_INT_GRP_FRAME_END)\
	|BIT_MASK(PCC_INT_GRP_ERR_CRPT)\
	|BIT_MASK(PCC_INT_GRP_CMDQ_HOLD)\
	|BIT_MASK(PCC_INT_GRP_SETTING_DONE)\
	|BIT_MASK(PCC_INT_GRP_DEBUG)\
	|BIT_MASK(PCC_INT_GRP_ENABLE_ALL)\
)

/* Tuning Parameters */
#define VBLANK_CYCLE 0xA
#define HBLANK_CYCLE 50
#define LIC_HBLALK_CYCLE 50

#define YUVSC_LIC_CH_CNT 4

struct yuvsc_line_buffer {
	u32 offset[YUVSC_LIC_CH_CNT];
};

/* for image max width : 4080 */
/* FIXME: need to be set for multiple context */
static struct yuvsc_line_buffer lb_offset = {
	.offset = { 0, 9632, 17792, 21888 }, /* offset < 26000 & 16px aligned (8ppc) */
};

enum yuvsc_cotf_in_id {
	YUVSC_COTF_IN,
};

enum yuvsc_cotf_out_id {
	YUVSC_COTF_OUT,
};

struct yuvsc_int_mask {
	ulong bitmask;
	bool partial;
};

static void _yuvsc_hw_s_sr(struct pablo_mmio *pmio, bool enable);

/* Internal functions */
static void _yuvsc_hw_s_otf(struct pablo_mmio *pmio, bool en)
{
	if (en) {
		/* cin */
		SET_CR(pmio, YUVSC_R_RGB_CINFIFO_ENABLE, 1);

		SET_CR_F(pmio, YUVSC_R_RGB_CINFIFO_CONFIG,
			 YUVSC_F_RGB_CINFIFO_STALL_BEFORE_FRAME_START_EN, 1);
		SET_CR_F(pmio, YUVSC_R_RGB_CINFIFO_CONFIG, YUVSC_F_RGB_CINFIFO_AUTO_RECOVERY_EN, 1);
		SET_CR_F(pmio, YUVSC_R_RGB_CINFIFO_CONFIG, YUVSC_F_RGB_CINFIFO_DEBUG_EN, 1);

		SET_CR_F(pmio, YUVSC_R_RGB_CINFIFO_INTERVAL_VBLANK,
			 YUVSC_F_RGB_CINFIFO_INTERVAL_VBLANK, VBLANK_CYCLE);
		SET_CR_F(pmio, YUVSC_R_RGB_CINFIFO_INTERVAL_HBLANK_AR,
			 YUVSC_F_RGB_CINFIFO_INTERVAL_HBLANK_AR, IS_DVFS_OTF_HBLANK_AR_CYCLE);

		SET_CR_F(pmio, YUVSC_R_CHAIN_LBCTRL_HBLANK, YUVSC_F_CHAIN_LBCTRL_HBLANK,
			 HBLANK_CYCLE);

		/* cout */
		SET_CR(pmio, YUVSC_R_YUV_COUTFIFO_ENABLE, 1);

		SET_CR_F(pmio, YUVSC_R_YUV_COUTFIFO_CONFIG,
			 YUVSC_F_YUV_COUTFIFO_VVALID_RISE_AT_FIRST_DATA_EN, 0);
		SET_CR_F(pmio, YUVSC_R_YUV_COUTFIFO_CONFIG, YUVSC_F_YUV_COUTFIFO_DEBUG_EN, 1);
		SET_CR_F(pmio, YUVSC_R_YUV_COUTFIFO_CONFIG, YUVSC_F_YUV_COUTFIFO_BACK_STALL_EN, 1);

		SET_CR_F(pmio, YUVSC_R_YUV_COUTFIFO_INTERVAL_VBLANK,
			 YUVSC_F_YUV_COUTFIFO_INTERVAL_VBLANK, VBLANK_CYCLE);
		SET_CR_F(pmio, YUVSC_R_YUV_COUTFIFO_INTERVAL_VBLANK,
			 YUVSC_F_YUV_COUTFIFO_INTERVAL_HBLANK, HBLANK_CYCLE);
		SET_CR_F(pmio, YUVSC_R_YUV_COUTFIFO_VHD_IF_MODE,
			 YUVSC_F_YUV_COUTFIFO_VVALID_DURATION_MODE, 1);
	} else {
		SET_CR(pmio, YUVSC_R_RGB_CINFIFO_ENABLE, 0);
		SET_CR(pmio, YUVSC_R_YUV_COUTFIFO_ENABLE, 0);
	}
}

static void _yuvsc_hw_s_cloader(struct pablo_mmio *pmio)
{
	SET_CR_F(pmio, YUVSC_R_STAT_RDMACL_EN, YUVSC_F_STAT_RDMACL_EN, 1);
}

static void yuvsc_hw_init(struct pablo_mmio *pmio)
{
	_yuvsc_hw_s_otf(pmio, true);
	_yuvsc_hw_s_cloader(pmio);
}

static void _yuvsc_hw_s_scaler(struct pablo_mmio *pmio, struct is_crop *in, struct is_crop *out)
{
	struct {
		u32 h;
		u32 v;
	} zoom_ratio = { GET_ZOOM_RATIO(10, 10), GET_ZOOM_RATIO(10, 10) };
	enum scaler_state {
		SCALER_ENABLE,
		SCALER_BYPASS,
	};
	u32 val;

	if ((out->w > in->w) || (out->h > in->h)) {
		yuvsc_err(
			"%s: YUVSC do not support scale up. input(%dx%d), output(%dx%d -> %dx%d)\n",
			__func__, in->w, in->h, out->w, out->h, in->w, in->h);

		out->w = in->w;
		out->h = in->h;
	}

	SET_CR(pmio, YUVSC_R_YUV_SCALER_BYPASS, SCALER_ENABLE);

	zoom_ratio.h = GET_ZOOM_RATIO(in->w, out->w);
	zoom_ratio.v = GET_ZOOM_RATIO(in->h, out->h);

	SET_CR(pmio, YUVSC_R_YUV_SCALER_H_RATIO, zoom_ratio.h);
	SET_CR(pmio, YUVSC_R_YUV_SCALER_V_RATIO, zoom_ratio.v);

	val = 0;
	val = SET_CR_V(pmio, val, YUVSC_F_YUV_SCALER_DST_HSIZE, out->w);
	val = SET_CR_V(pmio, val, YUVSC_F_YUV_SCALER_DST_VSIZE, out->h);
	SET_CR(pmio, YUVSC_R_YUV_SCALER_DST_SIZE, val);
}

static void _yuvsc_hw_s_dirty_out_chain(struct pablo_mmio *pmio, struct yuvsc_param_set *param_set)
{
	/* YUV422TO420
	 * The module is always set to none bypass.
	 * It is because output format is fixed to YUV420.
	 * If output format needs to be changed.
	 * TODO : Add code in here.
	 */
}

static void _yuvsc_hw_s_calmap_in_chain(struct pablo_mmio *pmio, struct yuvsc_param_set *param_set)
{
	struct param_otf_output *otf_output;
	struct param_dma_input *dma_input;
	struct is_crop out_crop;
	u32 val;
	u32 zoom_ratio_h;
	u32 zoom_ratio_v;
	enum crop_state {
		CROP_ENABLE,
		CROP_BYPASS,
	};
	enum scaler_state {
		SCALER_ENABLE,
		SCALER_BYPASS,
	};

	dma_input = &param_set->dma_input_cmap;
	otf_output = &param_set->otf_output;

	if (!(dma_input->cmd))
		return;

	/* YUV420TO422
	 * The module is always set to none bypass.
	 * It is because input format is fixed to YUV422.
	 * Regarding to "source_sampling_position" and "current_position",
	 * These CRs are fully depended on image format from CRTA.
	 * If output format or those CRs need to be changed.
	 * TODO : Add code in here.
	 */

	/* Chain DMA img size is available only for RDMA */
	val = 0;
	val = SET_CR_V(pmio, val, YUVSC_F_CHAIN_DMA_IMG_WIDTH, dma_input->width);
	val = SET_CR_V(pmio, val, YUVSC_F_CHAIN_DMA_IMG_HEIGHT, dma_input->height);
	SET_CR(pmio, YUVSC_R_CHAIN_DMA_IMG_SIZE, val);

	out_crop.x = (dma_input->dma_crop_offset) >> 16;
	out_crop.y = (dma_input->dma_crop_offset) & 0x0000FFFF;
	out_crop.w = dma_input->dma_crop_width;
	out_crop.h = dma_input->dma_crop_height;

	/* Crop
	 * In case of DMA input size is smaller than crop output size.
	 */
	if (dma_input->width < out_crop.w || dma_input->height < out_crop.h || out_crop.w == 0 ||
	    out_crop.h == 0) {
		yuvsc_err(
			"%s: YUVSC do not support size up in crop. input(%dx%d), output(%dx%d -> %dx%d)\n",
			__func__, dma_input->width, dma_input->height, out_crop.w, out_crop.h,
			dma_input->width, dma_input->height);

		out_crop.x = 0;
		out_crop.y = 0;
		out_crop.w = dma_input->width;
		out_crop.h = dma_input->height;
	}

	if (dma_input->width == out_crop.w && dma_input->height == out_crop.h) {
		SET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERCROP_BYPASS, CROP_BYPASS);
		SET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERCROP_START_X, 0);
		SET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERCROP_START_Y, 0);
	} else {
		SET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERCROP_BYPASS, CROP_ENABLE);
		SET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERCROP_START_X, out_crop.x);
		SET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERCROP_START_Y, out_crop.y);
	}

	SET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERCROP_SIZE_X, out_crop.w);
	SET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERCROP_SIZE_Y, out_crop.h);

	/* Scaler
	 * scaler phase offset - It is not used for downscale. This scaler can't support upscale.
	 */
	if (otf_output->width > out_crop.w || otf_output->height > out_crop.h) {
		yuvsc_err(
			"%s : YUVSC do not support scaler up. input (%d x %d), output (%d x %d)\n",
			__func__, out_crop.w, out_crop.h, otf_output->width, otf_output->height);
		SET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERSCALER_BYPASS, SCALER_BYPASS);
		return;
	}

	if (out_crop.w == otf_output->width && out_crop.h == otf_output->height) {
		SET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERSCALER_BYPASS, SCALER_BYPASS);
	} else {
		SET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERSCALER_BYPASS, SCALER_ENABLE);

		zoom_ratio_h = GET_ZOOM_RATIO(out_crop.w, otf_output->width);
		zoom_ratio_v = GET_ZOOM_RATIO(out_crop.h, otf_output->height);

		SET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERSCALER_H_RATIO, zoom_ratio_h);
		SET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERSCALER_V_RATIO, zoom_ratio_v);
	}

	val = 0;
	val = SET_CR_V(pmio, val, YUVSC_F_YUV_PREMLNRFILTERSCALER_DST_VSIZE, otf_output->height);
	val = SET_CR_V(pmio, val, YUVSC_F_YUV_PREMLNRFILTERSCALER_DST_HSIZE, otf_output->width);
	SET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERSCALER_DST_SIZE, val);

	/* Filter core
	 * Since all CR of filter core has itune parameter type,
	 * CR set is not needed in here.
	 */
}

static void _yuvsc_hw_s_chain(struct pablo_mmio *pmio, struct yuvsc_param_set *param_set)
{
	struct is_crop in = { 0, 0, param_set->otf_input.width, param_set->otf_input.height };
	struct is_crop out = { 0, 0, param_set->otf_output.width, param_set->otf_output.height };
	u32 val;

	val = 0;
	val = SET_CR_V(pmio, val, YUVSC_F_CHAIN_SRC_IMG_WIDTH, in.w);
	val = SET_CR_V(pmio, val, YUVSC_F_CHAIN_SRC_IMG_HEIGHT, in.h);
	SET_CR(pmio, YUVSC_R_CHAIN_SRC_IMG_SIZE, val);

	_yuvsc_hw_s_scaler(pmio, &in, &out);

	val = 0;
	val = SET_CR_V(pmio, val, YUVSC_F_CHAIN_SCALED_IMG_WIDTH, out.w);
	val = SET_CR_V(pmio, val, YUVSC_F_CHAIN_SCALED_IMG_HEIGHT, out.h);
	SET_CR(pmio, YUVSC_R_CHAIN_SCALED_IMG_SIZE, val);

	SET_CR(pmio, YUVSC_R_YUV_CROP_SIZE_X, out.w);
	SET_CR(pmio, YUVSC_R_YUV_CROP_SIZE_Y, out.h);

	val = 0;
	val = SET_CR_V(pmio, val, YUVSC_F_CHAIN_DST_IMG_WIDTH, out.w);
	val = SET_CR_V(pmio, val, YUVSC_F_CHAIN_DST_IMG_HEIGHT, out.h);
	SET_CR(pmio, YUVSC_R_CHAIN_DST_IMG_SIZE, val);

	if (param_set->dma_input_cmap.cmd)
		_yuvsc_hw_s_calmap_in_chain(pmio, param_set);
	else if (param_set->dma_output_dirty.cmd)
		_yuvsc_hw_s_dirty_out_chain(pmio, param_set);
}

static void _yuvsc_hw_s_crc(struct pablo_mmio *pmio, u8 seed)
{
	SET_CR_F(pmio, YUVSC_R_RGB_CINFIFO_STREAM_CRC,
		YUVSC_F_RGB_CINFIFO_CRC_SEED, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_COUTFIFO_STREAM_CRC,
		YUVSC_F_YUV_COUTFIFO_CRC_SEED, seed);
	SET_CR_F(pmio, YUVSC_R_STAT_RDMACL_IMG_CRC_1P,
		YUVSC_F_STAT_RDMACL_IMG_CRC_1P, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_RDMAPREMLNRFILTERY_IMG_CRC_1P,
		YUVSC_F_YUV_RDMAPREMLNRFILTERY_IMG_CRC_1P, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_RDMAPREMLNRFILTERY_HEADER_CRC_1P,
		YUVSC_F_YUV_RDMAPREMLNRFILTERY_HEADER_CRC_1P, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_RDMAPREMLNRFILTERUV_IMG_CRC_1P,
		YUVSC_F_YUV_RDMAPREMLNRFILTERUV_IMG_CRC_1P, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_RDMAPREMLNRFILTERUV_HEADER_CRC_1P,
		YUVSC_F_YUV_RDMAPREMLNRFILTERUV_HEADER_CRC_1P, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_WDMAPREMLNRFILTERY_IMG_CRC_1P,
		YUVSC_F_YUV_WDMAPREMLNRFILTERY_IMG_CRC_1P, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_WDMAPREMLNRFILTERY_HEADER_CRC_1P,
		YUVSC_F_YUV_WDMAPREMLNRFILTERY_HEADER_CRC_1P, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_WDMAPREMLNRFILTERUV_IMG_CRC_1P,
		YUVSC_F_YUV_WDMAPREMLNRFILTERUV_IMG_CRC_1P, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_WDMAPREMLNRFILTERUV_HEADER_CRC_1P,
		YUVSC_F_YUV_WDMAPREMLNRFILTERUV_HEADER_CRC_1P, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_PREMLNRFILTERYUV422TO420_STREAM_CRC,
		YUVSC_F_YUV_PREMLNRFILTERYUV422TO420_CRC_SEED, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_PREMLNRFILTERYUV420TO422_STREAM_CRC,
		YUVSC_F_YUV_PREMLNRFILTERYUV420TO422_CRC_SEED, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_PREMLNRFILTERSCALER_STREAM_CRC,
		YUVSC_F_YUV_PREMLNRFILTERSCALER_CRC_SEED, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_PREMLNRFILTERCORE_STREAM_CRC,
		 YUVSC_F_YUV_PREMLNRFILTERCORE_CRC_SEED, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_PREMLNRFILTERCROP_STREAM_CRC,
		YUVSC_F_YUV_PREMLNRFILTERCROP_CRC_SEED, seed);
	SET_CR_F(pmio, YUVSC_R_RGB_RGBTOYUV_STREAM_CRC,
		YUVSC_F_RGB_RGBTOYUV_CRC_SEED, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_YUV444TO422_STREAM_CRC,
		YUVSC_F_YUV_YUV444TO422_CRC_SEED, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_SCALER_STREAM_CRC,
		YUVSC_F_YUV_SCALER_CRC_SEED, seed);
	SET_CR_F(pmio, YUVSC_R_RGB_GAMMA_STREAM_CRC,
		YUVSC_F_RGB_GAMMA_CRC_SEED, seed);
	SET_CR_F(pmio, YUVSC_R_YUV_CROP_STREAM_CRC,
		YUVSC_F_YUV_CROP_CRC_SEED, seed);
}

static void yuvsc_hw_s_core(struct pablo_mmio *pmio, struct yuvsc_param_set *param_set)
{
	u32 seed;

	_yuvsc_hw_s_chain(pmio, param_set);

	seed = is_get_debug_param(IS_DEBUG_PARAM_CRC_SEED);
	if (unlikely(seed))
		_yuvsc_hw_s_crc(pmio, seed);
}

static void _yuvsc_hw_s_cin(struct pablo_mmio *pmio, struct yuvsc_param_set *param_set,
			    u32 *cotf_en)
{
	u32 otf_in = param_set->otf_input.cmd;

	if (otf_in)
		*cotf_en |= BIT_MASK(YUVSC_COTF_IN);

	SET_CR_F(pmio, YUVSC_R_IP_USE_OTF_PATH_01, YUVSC_F_IP_USE_OTF_IN_FOR_PATH_0, otf_in);
	SET_CR_F(pmio, YUVSC_R_IP_USE_OTF_PATH_01, YUVSC_F_IP_USE_OTF_IN_FOR_PATH_1,
		 0); /* Always disable */
}

static void _yuvsc_hw_s_cout(struct pablo_mmio *pmio, struct yuvsc_param_set *param_set,
			     u32 *cotf_en)
{
	u32 otf_out = param_set->otf_output.cmd;

	if (otf_out)
		*cotf_en |= BIT_MASK(YUVSC_COTF_OUT);

	SET_CR_F(pmio, YUVSC_R_IP_USE_OTF_PATH_01, YUVSC_F_IP_USE_OTF_OUT_FOR_PATH_0, otf_out);
	SET_CR_F(pmio, YUVSC_R_IP_USE_OTF_PATH_01, YUVSC_F_IP_USE_OTF_OUT_FOR_PATH_1,
		 0); /* Always disable */
}

static void _yuvsc_hw_s_preMLNRFLT(struct pablo_mmio *pmio, struct yuvsc_param_set *param_set)
{
	if (param_set->dma_output_dirty.cmd || param_set->dma_input_cmap.cmd)
		SET_CR(pmio, YUVSC_R_CHAIN_DEMUX_ENABLE, 1);
	else
		SET_CR(pmio, YUVSC_R_CHAIN_DEMUX_ENABLE, 0);
}

static void yuvsc_hw_s_path(struct pablo_mmio *pmio, struct yuvsc_param_set *param_set,
			    struct pablo_common_ctrl_frame_cfg *frame_cfg)
{
	struct pablo_common_ctrl_cr_set *ext_cr_set;

	_yuvsc_hw_s_cin(pmio, param_set, &frame_cfg->cotf_in_en);
	_yuvsc_hw_s_cout(pmio, param_set, &frame_cfg->cotf_out_en);
	_yuvsc_hw_s_preMLNRFLT(pmio, param_set);

	ext_cr_set = &frame_cfg->ext_cr_set;
	ext_cr_set->cr = yuvsc_ext_cr_set;
	ext_cr_set->size = ARRAY_SIZE(yuvsc_ext_cr_set);
}

static void yuvsc_hw_s_lbctrl(struct pablo_mmio *pmio, u32 ch)
{
	SET_CR_F(pmio, YUVSC_R_CHAIN_LBCTRL_OFFSET_GRP0,
		 YUVSC_F_CHAIN_LBCTRL_OFFSET_GRP0, lb_offset.offset[ch]);
}

static void yuvsc_hw_g_int_en(u32 *int_en)
{
	int_en[PCC_INT_0] = INT0_EN_MASK;
	int_en[PCC_INT_1] = INT1_EN_MASK;
	/* Not used */
	int_en[PCC_CMDQ_INT] = 0;
	int_en[PCC_COREX_INT] = 0;
}

static u32 yuvsc_hw_g_int_grp_en(void)
{
	return YUVSC_INT_GRP_EN_MASK;
}

static inline u32 _yuvsc_hw_g_idleness_state(struct pablo_mmio *pmio)
{
	return GET_CR_F(pmio, YUVSC_R_IDLENESS_STATUS, YUVSC_F_IDLENESS_STATUS);
}

static int _yuvsc_hw_wait_idleness(struct pablo_mmio *pmio)
{
	u32 retry = 0;

	while (!_yuvsc_hw_g_idleness_state(pmio)) {
		if (retry++ > YUVSC_TRY_COUNT) {
			yuvsc_err("Failed to wait IDLENESS. retry %u", retry);
			return -ETIME;
		}

		usleep_range(3, 4);
	}

	return 0;
}

static inline u32 _yuvsc_hw_g_int_state(struct pablo_mmio *pmio, u32 int_src, u32 int_clr,
					bool clear)
{
	u32 int_state;

	int_state = GET_CR(pmio, int_src);

	if (clear)
		SET_CR(pmio, int_clr, int_state);

	return int_state;
}

static int yuvsc_hw_wait_idle(struct pablo_mmio *pmio)
{
	u32 idle, int0_state, int1_state;
	int ret;

	idle = _yuvsc_hw_g_idleness_state(pmio);
	int0_state = _yuvsc_hw_g_int_state(pmio, YUVSC_R_INT_REQ_INT0, 0, false);
	int1_state = _yuvsc_hw_g_int_state(pmio, YUVSC_R_INT_REQ_INT1, 0, false);

	yuvsc_info("Wait IDLENESS start. idleness 0x%x int0 0x%x int1 0x%x", idle, int0_state,
		   int1_state);

	ret = _yuvsc_hw_wait_idleness(pmio);

	idle = _yuvsc_hw_g_idleness_state(pmio);
	int0_state = _yuvsc_hw_g_int_state(pmio, YUVSC_R_INT_REQ_INT0, 0, false);
	int1_state = _yuvsc_hw_g_int_state(pmio, YUVSC_R_INT_REQ_INT1, 0, false);

	yuvsc_info("Wait IDLENESS done. idleness 0x%x int0 0x%x int1 0x%x", idle, int0_state,
		   int1_state);

	return ret;
}

static int yuvsc_hw_s_reset(struct pablo_mmio *pmio)
{
	int ret;
	u32 val = 0;
	u32 retry = YUVSC_TRY_COUNT;

	/* SW W/A for known reset sequence bug in U/V projects. */
	_yuvsc_hw_s_sr(pmio, true);

	SET_CR(pmio, YUVSC_R_SW_RESET, 1);
	do {
		val = GET_CR(pmio, YUVSC_R_SW_RESET);
		if (val)
			udelay(1);
		else
			break;
	} while (--retry);

	if (val) {
		err_hw("[YUVSC] sw reset timeout(%#x)", val);
		return -ETIME;
	}

	ret = yuvsc_hw_wait_idle(pmio);

	return ret;
}

static const struct is_reg yuvsc_dbg_cr[] = {
	/* The order of DBG_CR should match with the DBG_CR parser. */
	/* Chain Size */
	{ 0x0200, "CHAIN_SRC_IMG_SIZE" },
	{ 0x0204, "CHAIN_SCALED_IMG_SIZE" },
	{ 0x0208, "CHAIN_DST_IMG_SIZE" },
	/* CINFIFO Status */
	{ 0x1000, "RGB_CINFIFO_ENABLE" },
	{ 0x1014, "RGB_CINFIFO_STATUS" },
	{ 0x1018, "RGB_CINFIFO_INPUT_CNT" },
	{ 0x101c, "RGB_CINFIFO_STALL_CNT" },
	{ 0x1020, "RGB_CINFIFO_FIFO_FULLNESS" },
	{ 0x1040, "RGB_CINFIFO_INT" },
	/* COUTFIFO Status */
	{ 0x1200, "YUV_COUTFIFO_ENABLE" },
	{ 0x1214, "YUV_COUTFIFO_STATUS" },
	{ 0x1218, "YUV_COUTFIFO_INPUT_CNT" },
	{ 0x121c, "YUV_COUTFIFO_STALL_CNT" },
	{ 0x1220, "YUV_COUTFIFO_FIFO_FULLNESS" },
	{ 0x1240, "YUV_COUTFIFO_INT" },
	/* Enable */
	{ 0x1800, "YUV_RDMAPREMLNRFILTERY_EN" },
	{ 0x1a00, "YUV_RDMAPREMLNRFILTERUV_EN" },
	{ 0x2000, "YUV_WDMAPREMLNRFILTERY_EN" },
	{ 0x2200, "YUV_WDMAPREMLNRFILTERUV_EN" },
	/* Bypass */
	{ 0x3000, "YUV_PREMLNRFILTERYUV422TO420_BYPASS" },
	{ 0x3200, "YUV_PREMLNRFILTERYUV420TO422_BYPASS" },
	{ 0x3400, "YUV_PREMLNRFILTERSCALER_BYPASS" },
	{ 0x3700, "YUV_PREMLNRFILTERCORE_BYPASS" },
	{ 0x3a00, "YUV_PREMLNRFILTERCROP_BYPASS" },
	{ 0x4c00, "RGB_RGBTOYUV_BYPASS" },
	{ 0x4d00, "YUV_YUV444TO422_ISP_BYPASS" },
	{ 0x5200, "YUV_SCALER_BYPASS" },
	{ 0x5a00, "RGB_GAMMA_BYPASS" },
	{ 0x6100, "YUV_CROP_BYPASS" },
};

static void _yuvsc_hw_dump_dbg_state(struct pablo_mmio *pmio)
{
	void *ctx;
	const struct is_reg *cr;
	u32 i, val;

	ctx = pmio->ctx ? pmio->ctx : (void *)pmio;
	pmio->reg_read(ctx, YUVSC_R_IP_VERSION, &val);

	is_dbg("[HW:%s] v%02u.%02u.%02u ======================================\n", pmio->name,
	       (val >> 24) & 0xff, (val >> 16) & 0xff, val & 0xffff);
	for (i = 0; i < ARRAY_SIZE(yuvsc_dbg_cr); i++) {
		cr = &yuvsc_dbg_cr[i];

		pmio->reg_read(ctx, cr->sfr_offset, &val);
		is_dbg("[HW:%s]%40s %08x\n", pmio->name, cr->reg_name, val);
	}
	is_dbg("[HW:%s]=================================================\n", pmio->name);
}

static void yuvsc_hw_dump(struct pablo_mmio *pmio, u32 mode, u32 type)
{
	switch (mode) {
	case IS_REG_DUMP_CR:
		pablo_hw_dump_regs(pmio, yuvsc_regs, YUVSC_REG_CNT, type);
		break;
	case IS_REG_DUMP_DBG_STATE:
		yuvsc_info("%s:DUMP DBG_STATE", __FILENAME__);
		_yuvsc_hw_dump_dbg_state(pmio);
		break;
	default:
		yuvsc_err("%s:Not supported dump_mode %d", __FILENAME__, mode);
		break;
	}
}

static struct yuvsc_int_mask int_mask[INT_TYPE_NUM] = {
	[INT_FRAME_START] = { BIT_MASK(INTR0_YUVSC_FRAME_START_INT), false },
	[INT_FRAME_END] = { BIT_MASK(INTR0_YUVSC_FRAME_END_INT), false },
	[INT_COREX_END] = { BIT_MASK(INTR0_YUVSC_COREX_END_INT_0), false },
	[INT_SETTING_DONE] = { BIT_MASK(INTR0_YUVSC_SETTING_DONE_INT), true },
	[INT_ERR0] = { INT0_ERR_MASK, true },
	[INT_WARN0] = { INT0_WARN_MASK, true },
	[INT_ERR1] = { INT1_ERR_MASK, true },
};

static bool yuvsc_hw_is_occurred(u32 status, ulong type)
{
	ulong i;
	u32 bitmask = 0, partial_mask = 0;
	bool occur = true;

	for_each_set_bit(i, &type, INT_TYPE_NUM) {
		if (int_mask[i].partial)
			partial_mask |= int_mask[i].bitmask;
		else
			bitmask |= int_mask[i].bitmask;
	}

	if (bitmask)
		occur = occur && ((status & bitmask) == bitmask);

	if (partial_mask)
		occur = occur && (status & partial_mask);

	return occur;
}

static void _yuvsc_hw_s_sr(struct pablo_mmio *pmio, bool enable)
{
	u32 val;

	if (!enable) {
		/*
		 * Before releasing the DMA of Shared Resource,
		 * the module must be disabled in advance.
		 * internal cache. if it set to false, CR is written through APB directly.
		 */
		pmio_cache_set_only(pmio, false);
		SET_CR(pmio, YUVSC_R_YUV_RDMAPREMLNRFILTERY_EN, 0);
		SET_CR(pmio, YUVSC_R_YUV_RDMAPREMLNRFILTERUV_EN, 0);
		SET_CR(pmio, YUVSC_R_YUV_WDMAPREMLNRFILTERY_EN, 0);
		SET_CR(pmio, YUVSC_R_YUV_WDMAPREMLNRFILTERUV_EN, 0);
		SET_CR(pmio, YUVSC_R_ALLOC_SR_ENABLE, enable);
		pmio_cache_set_only(pmio, true);

		return;
	}

	val = 0;
	val = SET_CR_V(pmio, val, YUVSC_F_ALLOC_SR_GRP0, 0);
	val = SET_CR_V(pmio, val, YUVSC_F_ALLOC_SR_GRP1, 0);
	val = SET_CR_V(pmio, val, YUVSC_F_ALLOC_SR_GRP2, 0);
	val = SET_CR_V(pmio, val, YUVSC_F_ALLOC_SR_GRP3, 0);
	SET_CR(pmio, YUVSC_R_ALLOC_SR_GRP_0TO3, val);

	val = 0;
	val = SET_CR_V(pmio, val, YUVSC_F_ALLOC_SR_GRP8, 0);
	val = SET_CR_V(pmio, val, YUVSC_F_ALLOC_SR_GRP9, 0);
	val = SET_CR_V(pmio, val, YUVSC_F_ALLOC_SR_GRP10, 0);
	val = SET_CR_V(pmio, val, YUVSC_F_ALLOC_SR_GRP11, 0);
	SET_CR(pmio, YUVSC_R_ALLOC_SR_GRP_8TO11, val);

	val = 0;
	val = SET_CR_V(pmio, val, YUVSC_F_ALLOC_SR_GRP12, 0);
	val = SET_CR_V(pmio, val, YUVSC_F_ALLOC_SR_GRP13, 0);
	SET_CR(pmio, YUVSC_R_ALLOC_SR_GRP_12TO15, val);

	SET_CR(pmio, YUVSC_R_ALLOC_SR_ENABLE, enable);
}

void yuvsc_hw_s_sr(struct pablo_hw_yuvsc *hw, u32 instance, struct pablo_mmio *pmio, bool enable,
		   u32 ch_id, u32 num_buffers)
{
	if (!enable)
		goto resource_release;

	if (!(hw->param_set[instance].dma_input_cmap.cmd || hw->param_set[instance].dma_output_dirty.cmd))
		return;

	if (num_buffers > 1) {
		dbg_hw(2, "[YUVSC][F%d] PreNRfilter is not available on FRO mode!\n", instance);
		return;
	}

resource_release:
	_yuvsc_hw_s_sr(pmio, enable);
}

static void yuvsc_hw_s_strgen(struct pablo_mmio *pmio)
{
	SET_CR_F(pmio, YUVSC_R_RGB_CINFIFO_CONFIG, YUVSC_F_RGB_CINFIFO_STRGEN_MODE_EN, 1);
	SET_CR_F(pmio, YUVSC_R_RGB_CINFIFO_CONFIG, YUVSC_F_RGB_CINFIFO_STRGEN_MODE_DATA_TYPE, 1);
	SET_CR_F(pmio, YUVSC_R_RGB_CINFIFO_CONFIG, YUVSC_F_RGB_CINFIFO_STRGEN_MODE_DATA, 255);
	SET_CR(pmio, YUVSC_R_IP_USE_CINFIFO_NEW_FRAME_IN, PCC_ASAP);
}

static void yuvsc_hw_s_rms_crop(struct pablo_size *in_size, struct yuvsc_param *yuvsc_p,
				u32 rms_crop_ratio)
{
	struct pablo_area rms_crop;
	ulong ds_ratio_x, ds_ratio_y;

	ds_ratio_x = GET_ZOOM_RATIO(yuvsc_p->otf_output.crop_width, yuvsc_p->otf_output.width);
	ds_ratio_y = GET_ZOOM_RATIO(yuvsc_p->otf_output.crop_height, yuvsc_p->otf_output.height);

	/**
	 * YUVSC OTF in
	 */
	rms_crop.size.width = yuvsc_p->otf_input.width;
	rms_crop.size.height = yuvsc_p->otf_input.height;

	/* Scale-up to RMS crop region */
	rms_crop.size.width = rms_crop.size.width * rms_crop_ratio / 10;
	rms_crop.size.height = rms_crop.size.height * rms_crop_ratio / 10;

	/* Boundary check */
	rms_crop.size.width = MIN(rms_crop.size.width, in_size->width);
	rms_crop.size.height = MIN(rms_crop.size.height, in_size->height);

	/* Check HW align constraint */
	rms_crop.size.width = ALIGN_DOWN(rms_crop.size.width, 2);

	/* Update otf in */
	in_size->width = yuvsc_p->otf_input.width = rms_crop.size.width;
	in_size->height = yuvsc_p->otf_input.height = rms_crop.size.height;
}

static void yuvsc_hw_clr_cotf_err(struct pablo_mmio *pmio)
{
	u32 val;

	val = GET_CR(pmio, YUVSC_R_RGB_CINFIFO_INT);
	SET_CR(pmio, YUVSC_R_RGB_CINFIFO_INT_CLEAR, val);

	val = GET_CR(pmio, YUVSC_R_YUV_COUTFIFO_INT);
	SET_CR(pmio, YUVSC_R_YUV_COUTFIFO_INT_CLEAR, val);
}

static const struct yuvsc_hw_ops hw_ops = {
	.reset = yuvsc_hw_s_reset,
	.init = yuvsc_hw_init,
	.s_core = yuvsc_hw_s_core,
	.s_path = yuvsc_hw_s_path,
	.s_lbctrl = yuvsc_hw_s_lbctrl,
	.g_int_en = yuvsc_hw_g_int_en,
	.g_int_grp_en = yuvsc_hw_g_int_grp_en,
	.wait_idle = yuvsc_hw_wait_idle,
	.dump = yuvsc_hw_dump,
	.is_occurred = yuvsc_hw_is_occurred,
	.s_strgen = yuvsc_hw_s_strgen,
	.s_rms_crop = yuvsc_hw_s_rms_crop,
	.clr_cotf_err = yuvsc_hw_clr_cotf_err,
};

const struct yuvsc_hw_ops *yuvsc_hw_g_ops(void)
{
	return &hw_ops;
}
KUNIT_EXPORT_SYMBOL(yuvsc_hw_g_ops);

int yuvsc_hw_g_pmio_cfg(struct pmio_config *pcfg)
{
	pcfg->rd_table = &yuvsc_rd_ranges_table;
	pcfg->volatile_table = &yuvsc_volatile_ranges_table;

	pcfg->max_register = YUVSC_R_YUV_CROP_STREAM_CRC;
	pcfg->num_reg_defaults_raw = (pcfg->max_register / PMIO_REG_STRIDE) + 1;
	pcfg->dma_addr_shift = LSB_BIT;

	pcfg->fields = yuvsc_field_descs;
	pcfg->num_fields = ARRAY_SIZE(yuvsc_field_descs);

	pcfg->reg_defaults_raw = pablo_malloc(pcfg->num_reg_defaults_raw << 2, GFP_KERNEL);
	if (!pcfg->reg_defaults_raw)
		return -ENOMEM;

	return 0;
}
KUNIT_EXPORT_SYMBOL(yuvsc_hw_g_pmio_cfg);

u32 yuvsc_hw_g_reg_cnt(void)
{
	return YUVSC_REG_CNT;
}

u32 yuvsc_hw_g_rdma_max_cnt(void)
{
	return YUVSC_RDMA_MAX;
}

u32 yuvsc_hw_g_wdma_max_cnt(void)
{
	return YUVSC_WDMA_MAX;
}

u32 yuvsc_hw_g_rdma_cfg_max_cnt(void)
{
	return YUVSC_RDMA_CFG_MAX;
}

u32 yuvsc_hw_g_wdma_cfg_max_cnt(void)
{
	return YUVSC_WDMA_CFG_MAX;
}

static void yuvsc_hw_rdma_fmt_map(int dma_id, ulong *yuvsc_fmt_map)
{
	*yuvsc_fmt_map =
		(0 | BIT_MASK(DMA_FMT_U10BIT_PACK) | BIT_MASK(DMA_FMT_U10BIT_UNPACK_LSB_ZERO) |
		 BIT_MASK(DMA_FMT_U10BIT_UNPACK_MSB_ZERO)) &
		IS_BAYER_FORMAT_MASK;
	/* Always 2 plane = same as Bayer. */
}

static int yuvsc_hw_rdma_create_pmio(struct is_common_dma *dma, void *base, u32 dma_id)
{
	ulong available_format_map;
	int ret = SET_SUCCESS;
	char *name;

	name = __getname();
	if (!name) {
		err_hw("[YUVSC] Failed to get name buffer");
		return -ENOMEM;
	}

	switch (dma_id) {
	case YUVSC_RDMA_Y:
		dma->reg_ofs = YUVSC_R_YUV_RDMAPREMLNRFILTERY_EN;
		dma->field_ofs = YUVSC_F_YUV_RDMAPREMLNRFILTERY_EN;

		yuvsc_hw_rdma_fmt_map(dma_id, &available_format_map);
		snprintf(name, PATH_MAX, "YUVSC_RDMA_Y");
		break;
	case YUVSC_RDMA_UV:
		dma->reg_ofs = YUVSC_R_YUV_RDMAPREMLNRFILTERUV_EN;
		dma->field_ofs = YUVSC_F_YUV_RDMAPREMLNRFILTERUV_EN;

		yuvsc_hw_rdma_fmt_map(dma_id, &available_format_map);
		snprintf(name, PATH_MAX, "YUVSC_RDMA_UV");
		break;
	default:
		err_hw("[BYRP] NOT support DMA[%d]", dma_id);
		ret = SET_ERROR;
		goto err_dma_create;
	}

	ret = pmio_dma_set_ops(dma);
	ret |= pmio_dma_create(dma, base, dma_id, name, available_format_map, 0, 0);
	CALL_DMA_OPS(dma, dma_set_corex_id, COREX_DIRECT);

err_dma_create:
	__putname(name);

	return ret;
}

int yuvsc_hw_rdma_create(struct is_common_dma *dma, struct pablo_mmio *pmio, u32 dma_id)
{
	return yuvsc_hw_rdma_create_pmio(dma, pmio, dma_id);
}

static void yuvsc_hw_wdma_fmt_map(int dma_id, ulong *yuvsc_fmt_map)
{
	*yuvsc_fmt_map =
		(0 | BIT_MASK(DMA_FMT_U10BIT_PACK) | BIT_MASK(DMA_FMT_U10BIT_UNPACK_LSB_ZERO) |
		 BIT_MASK(DMA_FMT_U10BIT_UNPACK_MSB_ZERO)) &
		IS_BAYER_FORMAT_MASK;
}

static int yuvsc_hw_wdma_create_pmio(struct is_common_dma *dma, void *base, u32 dma_id)
{
	ulong available_format_map;
	int ret = SET_SUCCESS;
	char *name;

	name = __getname();
	if (!name) {
		err_hw("[YUVSC] Failed to get name buffer");
		return -ENOMEM;
	}

	switch (dma_id) {
	case YUVSC_WDMA_Y:
		dma->reg_ofs = YUVSC_R_YUV_WDMAPREMLNRFILTERY_EN;
		dma->field_ofs = YUVSC_F_YUV_WDMAPREMLNRFILTERY_EN;

		yuvsc_hw_wdma_fmt_map(dma_id, &available_format_map);
		snprintf(name, PATH_MAX, "YUVSC_WDMA_Y");
		break;
	case YUVSC_WDMA_UV:
		dma->reg_ofs = YUVSC_R_YUV_WDMAPREMLNRFILTERUV_EN;
		dma->field_ofs = YUVSC_F_YUV_WDMAPREMLNRFILTERUV_EN;

		yuvsc_hw_wdma_fmt_map(dma_id, &available_format_map);
		snprintf(name, PATH_MAX, "YUVSC_WDMA_UV");
		break;
	default:
		err_hw("[BYRP] NOT support DMA[%d]", dma_id);
		ret = SET_ERROR;
		goto err_dma_create;
	}

	ret = pmio_dma_set_ops(dma);
	ret |= pmio_dma_create(dma, base, dma_id, name, available_format_map, 0, 0);
	CALL_DMA_OPS(dma, dma_set_corex_id, COREX_DIRECT);

err_dma_create:
	__putname(name);

	return ret;
}

int yuvsc_hw_wdma_create(struct is_common_dma *dma, struct pablo_mmio *pmio, u32 dma_id)
{
	return yuvsc_hw_wdma_create_pmio(dma, pmio, dma_id);
}

void pablo_hw_s_yuvsc_internal_shot(struct yuvsc_param_set *dst)
{
	dst->dma_output_dirty.cmd = DMA_OUTPUT_COMMAND_DISABLE;
	dst->dma_input_cmap.cmd = DMA_INPUT_COMMAND_DISABLE;
}

static int yuvsc_hw_rdma_param_ptr(u32 id, struct is_frame *frame,
				   struct yuvsc_param_set *param_set, char **name,
				   struct param_dma_input **pdi)
{
	int ret = 0;

	/* DMA is not available on FRO mode */
	if ((!param_set->dma_input_cmap.cmd) || (frame->num_buffers > 1))
		return 1;

	switch (id) {
	case YUVSC_RDMA_Y:
		param_set->input_dva_yuv[YUVSC_RDMA_Y] = frame->dva_yuvsc_cmap[YUVSC_RDMA_Y];
		*pdi = &param_set->dma_input_cmap;
		*name = "CMAP_Y_yuvsc_img";
		break;
	case YUVSC_RDMA_UV:
		param_set->input_dva_yuv[YUVSC_RDMA_UV] = frame->dva_yuvsc_cmap[YUVSC_RDMA_UV];
		*pdi = &param_set->dma_input_cmap;
		*name = "CMAP_UV_yuvsc_img";
		break;
	default:
		ret = -EINVAL;
		err_hw("[YUVSC] invalid rdma param id[%d]", id);
		break;
	}

	return ret;
}

static int yuvsc_hw_wdma_param_ptr(u32 id, struct is_frame *frame,
				   struct yuvsc_param_set *param_set, char **name,
				   struct param_dma_output **pdo)
{
	int ret = 0;

	/* DMA is not available on FRO mode */
	if ((!param_set->dma_output_dirty.cmd) || (frame->num_buffers > 1))
		return 1;

	switch (id) {
	case YUVSC_WDMA_Y:
		param_set->output_dva_yuv[YUVSC_WDMA_Y] = frame->dva_yuvsc_dirty[YUVSC_WDMA_Y];
		*pdo = &param_set->dma_output_dirty;
		*name = "Dirty_Y_yuvsc_img";
		break;
	case YUVSC_WDMA_UV:
		param_set->output_dva_yuv[YUVSC_WDMA_UV] = frame->dva_yuvsc_dirty[YUVSC_WDMA_UV];
		*pdo = &param_set->dma_output_dirty;
		*name = "Dirty_UV_yuvsc_img";
		break;
	default:
		ret = -EINVAL;
		err_hw("[YUVSC] invalid wdma param id[%d]", id);
		break;
	}

	return ret;
}

static int yuvsc_hw_s_rdma_cfg(u32 id, struct pablo_hw_yuvsc *hw_yuvsc,
			       struct yuvsc_param_set *param_set, u32 num_buffers,
			       struct param_dma_input *pdi)
{
	struct is_common_dma *dma;
	struct param_dma_input *dma_input;
	u32 comp_sbwc_en, comp_64b_align = 1, quality_control = 0;
	u32 dma_stride, dma_header_stride = 0, stride_align = 1;
	u32 hwformat, memory_bitwidth, pixelsize, sbwc_type;
	u32 format, bus_info;
	u32 width, height;
	u32 payload_size = 0;
	dma_addr_t *input_dva;
	dma_addr_t *header_addr;
	int ret = SET_SUCCESS;

	dma = &hw_yuvsc->rdma[id];
	dma_input = &param_set->dma_input_cmap;

	if (pdi->cmd == 0)
		goto skip_dma;

	if (num_buffers > 1) {
		dbg_hw(2, "[YUVSC][F%d][%s][%d] rdma_cfg is not available on FRO mode!\n",
		       param_set->fcount, dma->name, id);
		goto skip_dma;
	}

	ret |= CALL_DMA_OPS(dma, dma_enable, pdi->cmd);

	switch (id) {
	case YUVSC_RDMA_Y:
		input_dva = &param_set->input_dva_yuv[YUVSC_RDMA_Y];
		width = dma_input->width;
		height = dma_input->height;
		break;
	case YUVSC_RDMA_UV: /* Fix to yuv420 */
		input_dva = &param_set->input_dva_yuv[YUVSC_RDMA_UV];
		width = dma_input->width;
		height = (dma_input->height + 1) / 2;
		break;
	default:
		err_hw("[YUVSC] NOT support RDMA [%d]", id);
		goto skip_dma;
	}

	stride_align = 16;
	hwformat = dma_input->format;
	sbwc_type = dma_input->sbwc_type;
	memory_bitwidth = dma_input->bitwidth;
	pixelsize = dma_input->msb + 1;
	bus_info = 0x00000000UL; /* cache hint [6:4], No cache hint = Not use LLC */

	comp_sbwc_en = is_hw_dma_get_comp_sbwc_en(sbwc_type, &comp_64b_align);

	/* HACK : DMA type will be aligned with MCSC YUVDMA
	 * pixelsize and memory_bitwidth can be set from is_fmt_is_formats.
	 *  refer to CSWPR-13566
	 */
	if (comp_sbwc_en)
		memory_bitwidth = DMA_INOUT_BIT_WIDTH_10BIT;

	pixelsize = DMA_INOUT_BIT_WIDTH_10BIT;

	dbg_hw(2, "[API][%s]%s %dx%d, format: %d, bitwidth: %d, pixelsize: %d\n", __func__,
	       dma->name, width, height, hwformat, memory_bitwidth, pixelsize);

	if (!is_hw_dma_get_bayer_format(memory_bitwidth, pixelsize, hwformat, comp_sbwc_en, true,
					&format)) /* YUV420 is same as bayer */
		ret |= CALL_DMA_OPS(dma, dma_set_format, format, DMA_FMT_BAYER);
	else
		goto skip_dma;

	if (comp_sbwc_en == 0) {
		dma_stride =
			is_hw_dma_get_img_stride(memory_bitwidth, pixelsize, hwformat, width,
						 stride_align,
						 true); /* User defined stride is not applied */
	} else if (comp_sbwc_en == 1 || comp_sbwc_en == 2) {
		dma_stride =
			is_hw_dma_get_payload_stride(comp_sbwc_en, pixelsize, width, comp_64b_align,
						     quality_control, YUVSC_COMP_BLOCK_WIDTH,
						     YUVSC_COMP_BLOCK_HEIGHT);
		dma_header_stride =
			is_hw_dma_get_header_stride(width, YUVSC_COMP_BLOCK_WIDTH, stride_align);
	} else {
		err_hw("[YUVSC][%s] Invalid SBWC mode. ret %d", dma->name, comp_sbwc_en);
		goto skip_dma;
	}

	ret |= CALL_DMA_OPS(dma, dma_set_img_addr, input_dva, 0, 0, 0);

	if (comp_sbwc_en == 1 ||
	    comp_sbwc_en == 2) { /* For SBWC LOSSLESS/LOSSY 32B, 64B, 256B type */
		ret |= CALL_DMA_OPS(dma, dma_set_comp_64b_align, comp_64b_align);
		ret |= CALL_DMA_OPS(dma, dma_set_header_stride, dma_header_stride, 0);

		payload_size = DIV_ROUND_UP(height, YUVSC_COMP_BLOCK_HEIGHT) * dma_stride;
		header_addr = input_dva + payload_size;
		ret |= CALL_DMA_OPS(dma, dma_set_header_addr, header_addr, 0, 0, 0);
	}

	ret |= CALL_DMA_OPS(dma, dma_set_size, width, height);
	ret |= CALL_DMA_OPS(dma, dma_set_img_stride, dma_stride, 0, 0);
	ret |= CALL_DMA_OPS(dma, dma_set_comp_sbwc_en, comp_sbwc_en);
	ret |= CALL_DMA_OPS(dma, dma_set_bus_info, bus_info);

	dbg_hw(2, "[YUVSC][F%d][%s][%d] rdma_cfg: ON\n", param_set->fcount, dma->name, id);

	return ret;

skip_dma:
	dbg_hw(2, "[YUVSC][F%d][%s][%d] rdma_cfg: OFF\n", param_set->fcount, dma->name, id);
	CALL_DMA_OPS(dma, dma_enable, 0);

	return SET_ERROR;
}

static int yuvsc_hw_s_wdma_cfg(u32 id, struct pablo_hw_yuvsc *hw_yuvsc,
			       struct yuvsc_param_set *param_set, u32 num_buffers,
			       struct param_dma_output *pdo)
{
	struct is_common_dma *dma;
	struct param_dma_output *dma_output;
	u32 comp_sbwc_en, comp_64b_align = 1, quality_control = 0;
	u32 dma_stride, dma_header_stride = 0, stride_align = 1;
	u32 hwformat, memory_bitwidth, pixelsize, sbwc_type;
	u32 format, bus_info;
	u32 width, height;
	u32 payload_size = 0;
	u32 cache_hint = 0;
	dma_addr_t *output_dva;
	dma_addr_t *header_addr;
	int ret = SET_SUCCESS;

	dma = &hw_yuvsc->wdma[id];
	dma_output = &param_set->dma_output_dirty;

	if (pdo->cmd == 0)
		goto skip_dma;

	if (num_buffers > 1) {
		dbg_hw(2, "[YUVSC][F%d][%s][%d] wdma_cfg is not available on FRO mode!\n", param_set->fcount,
				dma->name, id);
		goto skip_dma;
	}

	ret |= CALL_DMA_OPS(dma, dma_enable, pdo->cmd);

	switch (id) {
	case YUVSC_WDMA_Y:
		output_dva = &param_set->output_dva_yuv[YUVSC_WDMA_Y];
		width = dma_output->width;
		height = dma_output->height;
		break;
	case YUVSC_WDMA_UV: /* Fix to yuv420 */
		output_dva = &param_set->output_dva_yuv[YUVSC_WDMA_UV];
		width = dma_output->width;
		height = (dma_output->height + 1) / 2;
		break;
	default:
		err_hw("[YUVSC] NOT support DMA [%d]", id);
		goto skip_dma;
	}

	stride_align = 16;
	cache_hint = IS_LLC_CACHE_HINT_INVALID;
	hwformat = dma_output->format;
	sbwc_type = dma_output->sbwc_type;
	memory_bitwidth = dma_output->bitwidth;
	pixelsize = dma_output->msb + 1;
	bus_info = 0x00000000UL; /* cache hint [6:4], No cache hint = No usage of LLC */

	comp_sbwc_en = is_hw_dma_get_comp_sbwc_en(sbwc_type, &comp_64b_align);

	/* HACK : DMA type will be aligned with MCSC YUVDMA
	 * pixelsize and memory_bitwidth can be set from is_fmt_is_formats.
	 *  refer to CSWPR-13566
	 */
	if (comp_sbwc_en)
		memory_bitwidth = DMA_INOUT_BIT_WIDTH_10BIT;

	pixelsize = DMA_INOUT_BIT_WIDTH_10BIT;

	dbg_hw(2, "[API][%s]%s %dx%d, format: %d, bitwidth: %d, pixelsize: %d\n", __func__,
	       dma->name, width, height, hwformat, memory_bitwidth, pixelsize);

	if (!is_hw_dma_get_bayer_format(memory_bitwidth, pixelsize, hwformat, comp_sbwc_en, true,
					&format))
		ret |= CALL_DMA_OPS(dma, dma_set_format, format, DMA_FMT_BAYER);
	else
		goto skip_dma;

	if (comp_sbwc_en == 0) {
		dma_stride =
			is_hw_dma_get_img_stride(memory_bitwidth, pixelsize, hwformat, width,
						 stride_align,
						 true); /* User defined stride is not applied */
	} else if (comp_sbwc_en == 1 || comp_sbwc_en == 2) {
		dma_stride =
			is_hw_dma_get_payload_stride(comp_sbwc_en, pixelsize, width, comp_64b_align,
						     quality_control, YUVSC_COMP_BLOCK_WIDTH,
						     YUVSC_COMP_BLOCK_HEIGHT);
		dma_header_stride =
			is_hw_dma_get_header_stride(width, YUVSC_COMP_BLOCK_WIDTH, stride_align);
	} else {
		err_hw("[YUVSC][%s] Invalid SBWC mode. ret %d", dma->name, comp_sbwc_en);
		goto skip_dma;
	}

	ret |= CALL_DMA_OPS(dma, dma_set_img_addr, output_dva, 0, 0, 0);

	if (comp_sbwc_en == 1 ||
	    comp_sbwc_en == 2) { /* For SBWC LOSSLESS/LOSSY 32B, 64B, 256B type */
		ret |= CALL_DMA_OPS(dma, dma_set_comp_64b_align, comp_64b_align);
		ret |= CALL_DMA_OPS(dma, dma_set_header_stride, dma_header_stride, 0);

		payload_size = DIV_ROUND_UP(height, YUVSC_COMP_BLOCK_HEIGHT) * dma_stride;
		header_addr = output_dva + payload_size; /* should be checked. */
		ret |= CALL_DMA_OPS(dma, dma_set_header_addr, header_addr, 0, 0, 0);
	}

	ret |= CALL_DMA_OPS(dma, dma_set_size, width, height);
	ret |= CALL_DMA_OPS(dma, dma_set_img_stride, dma_stride, 0, 0);
	ret |= CALL_DMA_OPS(dma, dma_set_comp_sbwc_en, comp_sbwc_en);
	ret |= CALL_DMA_OPS(dma, dma_set_bus_info, bus_info);

	dbg_hw(2, "[YUVSC][F%d][%s][%d] wdma_cfg: ON\n", param_set->fcount, dma->name, id);
	return ret;

skip_dma:
	CALL_DMA_OPS(dma, dma_enable, 0);
	dbg_hw(2, "[YUVSC][F%d][%s][%d] wdma_cfg: OFF\n", param_set->fcount, dma->name, id);

	return SET_ERROR;
}

void pablo_hw_s_yuvsc_dma(struct pablo_hw_yuvsc *hw, struct pablo_mmio *pmio, u32 instance,
			  struct is_frame *frame, struct yuvsc_param_set *param_set)
{
	char *name = NULL;
	struct param_dma_input *pdi;
	struct param_dma_output *pdo;
	u32 ret;

	param_set->instance = instance;

	if ((!param_set->dma_input_cmap.cmd && !param_set->dma_output_dirty.cmd) || frame->num_buffers > 1)
		goto dma_disable;

	if (param_set->dma_input_cmap.cmd && param_set->dma_output_dirty.cmd) {
		err_hw("[YUVSC][F%d] Failed to initialize DMAs due to wrong mode setting.",
		       instance);
		goto dma_disable;
	}

	for (int i = 0; i < hw->rdma_param_max_cnt; ++i) {
		ret = yuvsc_hw_rdma_param_ptr(i, frame, param_set, &name, &pdi);
		if (ret)
			continue;

		ret = yuvsc_hw_s_rdma_cfg(i, hw, param_set, frame->num_buffers, pdi);
		if (ret)
			err_hw("[YUVSC][F%d] Failed to initialize YUVSC_RDMA(%d)", instance, i);
	}

	for (int i = 0; i < hw->wdma_param_max_cnt; ++i) {
		ret = yuvsc_hw_wdma_param_ptr(i, frame, param_set, &name, &pdo);
		if (ret)
			continue;

		ret = yuvsc_hw_s_wdma_cfg(i, hw, param_set, frame->num_buffers, pdo);
		if (ret)
			err_hw("[YUVSC][F%d] Failed to initialize YUVSC_WDMA(%d)", instance, i);
	}

	return;

dma_disable:
	SET_CR(pmio, YUVSC_R_YUV_WDMAPREMLNRFILTERY_EN, 0);
	SET_CR(pmio, YUVSC_R_YUV_WDMAPREMLNRFILTERUV_EN, 0);
	SET_CR(pmio, YUVSC_R_YUV_RDMAPREMLNRFILTERY_EN, 0);
	SET_CR(pmio, YUVSC_R_YUV_RDMAPREMLNRFILTERUV_EN, 0);
}

void pablo_hw_yuvsc_premlnrfiltercore_xcorr_ic(struct pablo_mmio *pmio, u32 *out)
{
	*out = GET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERCORE_XCORR_IC);
}

void pablo_hw_yuvsc_premlnrfiltercore_xcorr_cc(struct pablo_mmio *pmio, u32 *out)
{
	*out = GET_CR(pmio, YUVSC_R_YUV_PREMLNRFILTERCORE_XCORR_CC);
}

void pablo_hw_yuvsc_update_dma_param(struct is_frame *frame,
		struct yuvsc_param_set *p_set, struct is_yuvsc_config *cfg)
{
	struct is_param_region *p_region;
	struct yuvsc_param *param;

	p_region = frame->parameter;
	param = &p_region->yuvsc;

	if (test_bit(PARAM_YUVSC_DMA_INPUT, frame->pmap)) {
		memcpy(&p_set->dma_input_cmap, &param->dma_input_cmap,
		       sizeof(struct param_dma_input));

		if (p_set->dma_input_cmap.cmd && !cfg->prefilter_recording_enable) {
			p_set->dma_input_cmap.cmd = cfg->prefilter_recording_enable;
			dbg_hw(2, "[YUVSC][F%d] Fail to set RDMA due to RTA config!\n", frame->instance);
		}
	}

	if (test_bit(PARAM_YUVSC_DMA_OUTPUT, frame->pmap))
		memcpy(&p_set->dma_output_dirty, &param->dma_output_dirty,
		       sizeof(struct param_dma_output));
}

void yuvsc_compare_cfg(struct is_hw_ip *hw_ip, u32 instance, u32 fcount,
		struct is_yuvsc_config *org_cfg, struct is_yuvsc_config *new_cfg)
{
	if (org_cfg->prefilter_recording_enable != new_cfg->prefilter_recording_enable)
		msinfo_hw("[F:%d] YUVSC preNRfilter enable(%d)\n", instance, hw_ip, fcount,
			  new_cfg->prefilter_recording_enable);
}

/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef PABLO_HW_API_IPP_H
#define PABLO_HW_API_IPP_H

#include "pablo-hw-api-common.h"
#include "is-interface-ddk.h"
#include "pablo-hw-common-dma-client.h"
#include "is-type.h"
#if IS_ENABLED(CONFIG_PABLO_ICPU_ADT_V2)
#include "pablo-crta-interface.h"
#endif
#include "pablo-mmio.h"

#define IPP_COREX_SDW_BIT	15
#define IPP_COREX_SDW_OFFSET	(1 << IPP_COREX_SDW_BIT)
#define IPP_CH_MAX		2
#define IPP_STAT_BUF_NUM	2

#define COREX_IGNORE			(0)
#define COREX_COPY			(1)
#define COREX_SWAP			(2)

#define HW_TRIGGER			(0)
#define SW_TRIGGER			(1)

#define IPP_LINE_BUFFER_MAX	7487

enum ipp_input_path {
	OTF = 0,
	STRGEN = 1,
	DMA = 2,
	IPP_INPUT_PATH_NUM
};

enum ipp_fifo_end_type {
	LAST_DATA = 0,
	VVALID_FALL = 1,
};

enum ipp_int_on_col_row_src {
	IPP_CINFIFO = 0,
	IPP_BCROP0 = 1,
	IPP_BCROP2 = 2,
};

enum ipp_frame_start_type {
	VVALID_ASAP = 0,
	VVALID_RISE = 1,
};

enum ipp_input_bitwidth {
	INPUT_10B = 0,
	INPUT_12B = 1,
	INPUT_14B = 2,
	IPP_INPUT_BITWIDTH_NUM
};

enum ipp_int_src {
	IPP_INT1,
	IPP_INT2,
	IPP_INT_NUM
};

enum ipp_int_type {
	IPP_INT_PULSE = 0,
	IPP_INT_LEVEL = 1,
};

enum ipp_event_type {
	IPP_INIT,
	/* INT1 */
	IPP_FS,
	IPP_LINE,
	IPP_FE,
	IPP_COREX_END,
	IPP_ERR,
	/* INT2 */
	IPP_CDAF,
	IPP_THSTAT,
};

enum ipp_dma_id {
	IPP_DMA_NONE,
	IPP_R_BYR,
	IPP_RDMA_NUM,
	IPP_W_ZSL = IPP_RDMA_NUM,
	IPP_W_STRP,
	IPP_W_THSTAT,
	IPP_W_GRID_ZSL,
	IPP_W_GRID_STRP,
	IPP_DMA_NUM
};

enum ipp_lic_mode {
	IPP_LIC_DYNAMIC = 0,
	IPP_LIC_STATIC = 1,
	IPP_LIC_SINGLE = 2,
};

enum ipp_crop_id {
	IPP_CROP_0,
	IPP_CROP_2,
	IPP_CROP_NUM,
};

enum ipp_grid_id {
	IPP_GRID_CGRAS,
};

enum ipp_stat_id {
	IPP_STAT_CDAF,
	IPP_STAT_ID_NUM,
};

enum ipp_drc_id {
	IPP_DRC_ZSL = 0,
	IPP_DRC_STRP = 1,
	IPP_DRC_NUM
};

enum is_ipp_subdev_id {
	IS_IPP_CDAF,
	IS_IPP_STAT,
	IS_IPP_DRC_ZSL,
	IS_IPP_DRC_STRP,
	IS_IPP_DUMMY,
	IS_IPP_SUBDEV_NUM
};

struct ipp_lic_lut {
	enum ipp_lic_mode mode;
	u32 param[IPP_CH_MAX]; /* per channel */
};

struct ipp_lic_cfg {
	bool bypass;
	enum ipp_lic_mode mode;
	enum ipp_input_path input_path;
	enum ipp_input_bitwidth input_bitwidth;
	u32 input_width;
	u32 input_height;
	u32 half_ppc_en;
	u32 buffer_offset;
};

struct ipp_grid_cfg {
	u32 binning_x; /* @4.10 */
	u32 binning_y; /* @4.10 */
	u32 step_x; /* @10.10, virtual space */
	u32 step_y; /* @10.10, virtual space */
	u32 crop_x; /* 0-32K@15.10, virtual space */
	u32 crop_y; /* 0-24K@15.10, virtual space */
	u32 crop_radial_x;
	u32 crop_radial_y;
};

struct ipp_stat_buf_info {
	u32 w;
	u32 h;
	u32 bpp;
	u32 num;
};

struct ipp_size_cfg {
	struct is_rectangle sensor_calibrated;
	u32 sensor_center_x;
	u32 sensor_center_y;
	u32 sensor_binning_x;
	u32 sensor_binning_y;
	struct is_crop sensor_crop;
	struct is_crop bcrop0;
	struct is_crop bcrop2; /* for strip processing purpose only */
	struct is_rectangle bds;
	u32 drc_expected_grid_step_bit[2];
	struct is_rectangle drc_zsl;
	struct is_rectangle drc_strp;
	u32 drc_grid_step[2][2]; /* drc index & step_w & step_h */
	u32 lsc_step_x;
	u32 lsc_step_y;
};

/*
 * CHAIN_CONFIG
 */
int ipp_hw_s_input(void __iomem *base, enum ipp_input_path input, u32 width, u32 height);
int ipp_hw_s_format(void __iomem *base, u32 width, u32 height,
		enum ipp_input_bitwidth bitwidth);
void ipp_hw_s_default_blk_cfg(void __iomem *base);
u32 ipp_hw_g_reg_cnt(void);
int ipp_hw_g_stat_size(u32 sd_id, struct ipp_stat_buf_info *info);

/*
 * TOP
 */
void ipp_hw_s_global_enable(void __iomem *base, bool enable);
int ipp_hw_s_one_shot_enable(void __iomem *base);
int ipp_hw_s_reset(void __iomem *base);
void ipp_hw_s_post_frame_gap(void __iomem *base, u32 gap);
void ipp_hw_core_init(void __iomem *base);
void ipp_hw_ctx_init(void __iomem *base);
void ipp_hw_init_read_access_pointer(void __iomem *base);


/*
 * CONTINT
 */
void ipp_hw_s_int_enable(void __iomem *base);
u32 ipp_hw_g_int1_status(void __iomem *base, bool clear);
u32 ipp_hw_g_int2_status(void __iomem *base, bool clear);
void ipp_hw_s_int1_status(void __iomem *base, enum ipp_event_type type);
void ipp_hw_s_int2_status(void __iomem *base, enum ipp_event_type type);
void ipp_hw_c_int1(void __iomem *base);
void ipp_hw_c_int2(void __iomem *base);
void ipp_hw_s_int_on_col_row(void __iomem *base, bool enable,
	enum ipp_int_on_col_row_src src, u32 col, u32 row);
void ipp_hw_wait_isr_clear(void __iomem *base);
u32 ipp_hw_is_occurred(ulong state, enum ipp_event_type type);
void ipp_hw_print_err(char *name, u32 instance, u32 fcount, ulong src1, ulong src2);


/*
 * DMA
 */
int ipp_hw_create_dma(void __iomem *base, enum ipp_dma_id dma_id,
		struct pablo_common_dma_client *dma);
int ipp_hw_s_rdma_client(struct pablo_common_dma_client *dma,
		struct taa_param_set *param);

int ipp_hw_s_wdma_client(struct pablo_common_dma_client *dma,
	struct taa_param_set *param, u32 sum_of_prev_strip_width, u32 strip_width);
int ipp_hw_s_rdma_cluster(void __iomem *base, u32 hw_id, struct taa_param_set *param);
int ipp_hw_s_wdma_cluster(void __iomem *base, u32 hw_id, u32 dma_id, struct taa_param_set *param);

void ipp_hw_config_lock_delay_handler(void __iomem *base, u32 hw_id,
		struct is_priv_buf *pb_buf, u32 num_buffers);

/*
 * LIC
 */
void ipp_hw_s_lic_cfg(void __iomem *base, struct ipp_lic_cfg *cfg, enum ipp_input_path input);
void ipp_hw_s_lic_size(void __iomem *base, struct ipp_lic_cfg *cfg);
void ipp_hw_update_lic_width(void __iomem *base, struct param_stripe_input *stripe_input);



/*
 * COREX
 */
void ipp_hw_s_corex_enable(void __iomem *base, bool enable);
void ipp_hw_s_corex_type(void __iomem *base, u32 type);
void ipp_hw_corex_resume(void __iomem *base);

/*
 * CROP_0
 */
void ipp_hw_s_crop(void __iomem *base, struct ipp_size_cfg *size_cfg);

/*
 * BDS
 */
void ipp_hw_s_bds(void __iomem *base, struct ipp_size_cfg *size_cfg,
	struct param_stripe_input *stripe_input);

/*
 * CGRAS
 */
void ipp_hw_s_cgras(void __iomem *base, struct ipp_size_cfg *size_cfg,
	struct param_stripe_input *stripe_input);

/*
 * DESPECKLE
 */
void ipp_hw_s_despeckle(void __iomem *base, struct ipp_size_cfg *size_cfg,
	struct param_stripe_input *stripe_input);

/*
 * DTP
 */
void ipp_hw_s_dtp(void __iomem *base, struct ipp_size_cfg *size_cfg);

/*
 * DRC
 */
void ipp_hw_s_drc(void __iomem *base, struct ipp_size_cfg *size_cfg,
	struct param_stripe_input *stripe_input);

/*
 * HW Information APIs
 */
int ipp_hw_g_stat_data(void __iomem *base, u32 stat_id, void *data);
void ipp_hw_s_stat_cfg(u32 sd_id, dma_addr_t addr, struct taa_param_set *p_set);

/*
 * DEBUG
 */
void ipp_hw_dump(void __iomem *base);
void ipp_hw_print_stall_status(void __iomem *base, int ch);

/*
 * CRC
 */
void ipp_hw_s_crc(void *base, u32 seed);

#endif

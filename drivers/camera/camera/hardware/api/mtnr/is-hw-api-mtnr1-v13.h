/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * MTNR1 HW control APIs
 *
 * Copyright (C) 2023 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef IS_HW_API_MTNR1_V13_0_H
#define IS_HW_API_MTNR1_V13_0_H

#include "pablo-hw-mtnr1.h"
#include "is-hw-common-dma.h"
#include "pablo-mmio.h"
#include "is-hw-api-type.h"

#define COREX_IGNORE (0)
#define COREX_COPY (1)
#define COREX_SWAP (2)

#define HW_TRIGGER (0)
#define SW_TRIGGER (1)

struct pablo_common_ctrl_frame_cfg;

enum set_status {
	SET_SUCCESS,
	SET_ERROR,
};

enum mtnr1_event_type {
	INTR_FRAME_START,
	INTR_FRAME_END,
	INTR_COREX_END_0,
	INTR_COREX_END_1,
	INTR_SETTING_DONE,
	INTR_ERR,
	INTR_WRN,
};

enum mtnr1_dtp_type {
	MTNR1_DTP_BYPASS,
	MTNR1_DTP_SOLID_IMAGE,
	MTNR1_DTP_COLOR_BAR,
};

enum mtnr1_dtp_color_bar {
	MTNR1_DTP_COLOR_BAR_BT601,
	MTNR1_DTP_COLOR_BAR_BT709,
};

struct mtnr1_radial_cfg {
	u32 sensor_full_width;
	u32 sensor_full_height;
	u32 sensor_binning_x;
	u32 sensor_binning_y;
	u32 sensor_crop_x;
	u32 sensor_crop_y;
	u32 bns_binning_x;
	u32 bns_binning_y;
	u32 sw_binning_x;
	u32 sw_binning_y;
	u32 rgbp_crop_offset_x;
	u32 rgbp_crop_offset_y;
	u32 rgbp_crop_w;
	u32 rgbp_crop_h;
};

u32 mtnr1_hw_is_occurred(unsigned int status, enum mtnr1_event_type type);
u32 mtnr1_hw_is_occurred1(unsigned int status, enum mtnr1_event_type type);
int mtnr1_hw_wait_idle(struct pablo_mmio *base);
void mtnr1_hw_dump(struct pablo_mmio *pmio, u32 mode, u32 type);
void mtnr1_hw_s_core(struct pablo_mmio *base, u32 set_id);
void mtnr1_hw_dma_dump(struct is_common_dma *dma);
void mtnr1_hw_s_dma_corex_id(struct is_common_dma *dma, u32 set_id);
int mtnr1_hw_s_rdma_init(struct is_common_dma *dma, struct param_dma_input *dma_input,
			 struct param_stripe_input *stripe_input, struct param_dma_input *cur_dma_input,
			 u32 *sbwc_en, u32 *payload_size,
			 u32 *strip_offset, u32 *header_offset, struct is_mtnr1_config *config,
			 bool is_dvnr_1st_mode);
int mtnr1_hw_s_rdma_addr(struct is_common_dma *dma, dma_addr_t *addr, u32 plane, u32 num_buffers,
	int buf_idx, u32 comp_sbwc_en, u32 payload_size, u32 strip_offset, u32 header_offset);
int mtnr1_hw_s_wdma_init(struct is_common_dma *dma, struct param_dma_output *dma_output,
			 struct param_stripe_input *stripe_input, struct param_dma_input *cur_dma_input,
			 u32 *sbwc_en, u32 *payload_size,
			 u32 *strip_offset, u32 *header_offset, struct is_mtnr1_config *config,
			 bool is_dvnr_1st_mode);
int mtnr1_hw_s_wdma_addr(struct is_common_dma *dma, dma_addr_t *addr, u32 plane, u32 num_buffers,
	int buf_idx, u32 comp_sbwc_en, u32 payload_size, u32 strip_offset, u32 header_offset);
void mtnr1_hw_g_int_en(u32 *int_en);
u32 mtnr1_hw_g_int_grp_en(void);
void mtnr1_hw_s_otf_input_dlfe_wgt(struct pablo_mmio *base, u32 set_id, u32 enable);
void mtnr1_hw_s_otf_output_mtnr0_wgt(struct pablo_mmio *base, u32 set_id, u32 enable);
void mtnr1_hw_s_otf_output_msnr_ls(struct pablo_mmio *base, u32 set_id, u32 enable);
void mtnr1_hw_s_input_size_l1(struct pablo_mmio *base, u32 set_id, u32 width, u32 height);
void mtnr1_hw_g_input_size_l1(struct pablo_mmio *base, u32 set_id, u32 *width, u32 *height);
void mtnr1_hw_s_input_size_l2(struct pablo_mmio *base, u32 set_id, u32 width, u32 height);
void mtnr1_hw_s_input_size_l3(struct pablo_mmio *base, u32 set_id, u32 width, u32 height);
void mtnr1_hw_s_input_size_l4(struct pablo_mmio *base, u32 set_id, u32 width, u32 height);
int mtnr1_hw_rdma_create(struct is_common_dma *dma, void *base, u32 input_id);
int mtnr1_hw_wdma_create(struct is_common_dma *dma, void *base, u32 input_id);
void mtnr1_hw_s_block_bypass(struct pablo_mmio *base, u32 set_id);
void mtnr1_hw_s_geomatch_size_l1(struct pablo_mmio *base, u32 set_id, u32 frame_width,
	u32 dma_width, u32 height, bool strip_enable, u32 strip_start_pos,
	struct is_mtnr1_config *mtnr_config);
void mtnr1_hw_s_geomatch_size_l2(struct pablo_mmio *base, u32 set_id, u32 frame_width,
	u32 dma_width, u32 height, bool strip_enable, u32 strip_start_pos,
	struct is_mtnr1_config *mtnr_config);
void mtnr1_hw_s_geomatch_size_l3(struct pablo_mmio *base, u32 set_id, u32 frame_width,
	u32 dma_width, u32 height, bool strip_enable, u32 strip_start_pos,
	struct is_mtnr1_config *mtnr_config);
void mtnr1_hw_s_geomatch_size_l4(struct pablo_mmio *base, u32 set_id, u32 frame_width,
	u32 dma_width, u32 height, bool strip_enable, u32 strip_start_pos,
	struct is_mtnr1_config *mtnr_config);
void mtnr1_hw_s_mixer_size(struct pablo_mmio *base, u32 set_id, u32 frame_width, u32 dma_width,
	u32 height, bool strip_enable, u32 strip_start_pos, struct mtnr1_radial_cfg *radial_cfg,
	struct is_mtnr1_config *mtnr_config);
void mtnr1_hw_s_crop_clean_img_otf(
	struct pablo_mmio *base, u32 set_id, struct is_crop crop[], bool bypass);
void mrnt1_hw_s_zoom_boundary(struct pablo_mmio *base, u32 set_id,
	u32 boundary_start_x, u32 boundary_start_y, u32 inner_box_size_x, u32 inner_box_size_y);
u32 mtnr1_hw_g_crop_clean_img_otf(struct pablo_mmio *base);
void mtnr1_hw_s_crop_wgt_otf(
	struct pablo_mmio *base, u32 set_id, u32 start_x, u32 width, u32 height, bool bypass);
u32 mtnr1_hw_g_crop_wgt_otf(struct pablo_mmio *base);
void mtnr1_hw_s_crop_clean_img_dma(
	struct pablo_mmio *base, u32 set_id, struct mtnr_param_set *param_set, u32 height, bool bypass);
u32 mtnr1_hw_g_crop_clean_img_dma(struct pablo_mmio *base);
void mtnr1_hw_s_crop_wgt_dma(
	struct pablo_mmio *base, u32 set_id, u32 start_x, u32 width, u32 height, bool bypass);
u32 mtnr1_hw_g_crop_wgt_dma(struct pablo_mmio *base);
void mtnr1_hw_s_img_bitshift(struct pablo_mmio *base, u32 set_id, u32 img_shift_bit);
void mtnr1_hw_s_wgt_bitshift(struct pablo_mmio *base, u32 set_id, u32 wgt_shift_bit);
void mtnr1_hw_g_img_bitshift(struct pablo_mmio *base, u32 set_id, u32 *shift, u32 *shift_chroma,
	u32 *offset, u32 *offset_chroma);
void mtnr1_hw_g_wgt_bitshift(struct pablo_mmio *base, u32 set_id, u32 *shift);
void mtnr1_hw_s_mono_mode(struct pablo_mmio *base, u32 set_id, bool enable);
void mtnr1_hw_s_mvf_resize_offset(struct pablo_mmio *base, u32 set_id,
		u32 in_w, u32 in_h, u32 out_w, u32 out_h, u32 pos);
void mtnr1_hw_s_mv_size(struct pablo_mmio *base, u32 frame_width,
		struct param_stripe_input *stripe_input, struct is_mtnr1_config *config);
void mtnr1_hw_s_crc(struct pablo_mmio *base, u32 seed);

u32 mtnr1_hw_g_reg_cnt(void);
void mtnr1_hw_s_dtp(struct pablo_mmio *base, u32 enable, enum mtnr1_dtp_type type, u32 y, u32 u,
	u32 v, enum mtnr1_dtp_color_bar cb);
void mtnr1_hw_debug_s_geomatch_mode(struct pablo_mmio *base, u32 set_id, u32 tnr_mode);
void mtnr1_hw_debug_s_mixer_mode(struct pablo_mmio *base, u32 set_id, u32 tnr_mode);
void mtnr1_hw_s_strgen(struct pablo_mmio *base, u32 set_id);
void mtnr1_hw_init_pmio_config(struct pmio_config *cfg);
void mtnr1_hw_pmio_write_test(struct pablo_mmio *base, u32 set_id);
void mtnr1_hw_pmio_read_test(struct pablo_mmio *base, u32 set_id);

void mtnr1_hw_s_seg_otf_to_msnr(struct pablo_mmio *base, u32 en);
void mtnr1_hw_s_still_last_frame_en(struct pablo_mmio *base, u32 en);

#endif

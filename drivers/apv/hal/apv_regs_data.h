/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/hal/apv_regs_data.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_REGS_DATA_H
#define __APV_REGS_DATA_H __FILE__

#include <linux/types.h>

#include "base/apv_hdr.h"
#include "base/apv_img_info.h"
#include "base/apv_media.h"
#include "base/apv_mem_manager.h"
#include "base/apv_special_buf.h"
#include "base/apv_queue.h"


/*
 * Sysmmu Registers
 */

struct s_fault_info2 {
	unsigned int pmmu_id;
	unsigned int master_id;
	unsigned int stream_id;
};

typedef struct apv_sysmmu_regs {
	unsigned int fault_status; // Get
	unsigned int fault_axid; // Get
	struct s_fault_info2 fault_info2; // Get
} apv_sysmmu_regs;


/*
 * DRM Registers
 */

typedef struct apv_drm_regs {
	dma_addr_t fw0_base_addr;
	dma_addr_t fw1_base_addr;

	unsigned int fw_sfr_security;
	unsigned int fw_sel;
} apv_drm_regs;


/*
 * Codec Common Registers
 */

struct c_bus_status {
	unsigned int write_pendign;
	unsigned int read_pendign;
};

struct c_h2r_command {
	unsigned int enc_or_dec; // set
	unsigned int cache_flush_flag; // set
	unsigned int h2r_cmd; // set
};

struct c_fw_version {
	unsigned int year;
	unsigned int month;
	unsigned int day;
	unsigned int all;
};

struct c_context_mem_info {
	dma_addr_t context_mem_addr;
	unsigned int context_mem_size;
};

struct c_pixel_format {
	unsigned int lossy_comp_block_size;
	unsigned int comp_10bit_block_size;
	unsigned int compressor_ctrl;
	unsigned int pixel_format;
};

typedef struct apv_com_regs {
	struct c_bus_status bus_status; // Get
	struct c_h2r_command h2r_command; // set
	unsigned int r2h_command; // Get
	struct c_fw_version fw_version; // Get
	struct c_context_mem_info ctx_mem_info; // Set
	unsigned int instance_id; // Set
	unsigned int timeout_value; // Set
	struct c_pixel_format pixel_format; // Set
	unsigned int apv_version; // Get
	unsigned int ret_instance_id; // Get
	unsigned int error_code; // Get
	unsigned int hw_cycle; // Get
	unsigned int processing_cycle; // Get
} apv_com_regs;


/*
 * Decoder Registers
 */

struct d_decoder_option {
	unsigned int metadata_enable;
	unsigned int stride_size_align;
};

struct d_dpb_size {
	unsigned int num_planes;
	unsigned int dpb_size[APV_MAX_PLANES];
	unsigned int header_dpb_size[APV_MAX_PLANES];
};

struct d_debug_info {
	unsigned int dpb_clear_enable;
	unsigned int crc_ctrl;
};

struct d_dpb_addr {
	unsigned int num_planes;
	dma_addr_t dpb_addr[APV_MAX_PLANES];
	dma_addr_t header_dpb_addr[APV_MAX_PLANES];
};

struct d_dpb_stride_size {
	unsigned int num_planes;
	unsigned int dpb_stride_size[APV_MAX_PLANES];
	unsigned int header_dpb_stride_size[APV_MAX_PLANES];
};

struct d_cpb_info {
	dma_addr_t addr; // Set
	unsigned int size; // Set
	unsigned int offset; // Set
	unsigned int strm_data_size; // Set
	unsigned int decoded_strm_size; // Get
};

struct d_display_info_0 {
	unsigned int band_idc;
	unsigned int chroma_format_idc;
	unsigned int bit_depth_minus8;
	unsigned int disp_pic_level;
	unsigned int disp_pic_profile;
};

struct d_display_info_1 {
	unsigned int mastering_display_info_avail;
	unsigned int cll_info_avail; /* content_light_level_info_avail */
	unsigned int metadata_avail;
	unsigned int hdr10_plus_avail;
	unsigned int capture_time_distance;
	unsigned int num_rows;
	unsigned int num_cols;
};

struct d_display_resol {
	unsigned int disp_frame_width;
	unsigned int disp_frame_height;
};

struct d_display_status {
	unsigned int compressor_support;
	unsigned int resolution_change;
	unsigned int crc_generated;
	unsigned int display_status;
};

struct d_color_description {
	unsigned int colour_desc_present_flag;
	unsigned int colour_primaries;
	unsigned int transfer_characteristics;
	unsigned int matrix_coefficients;
	unsigned int full_range_flag;
};

struct d_display_crc {
	unsigned int luma0_crc;
	unsigned int luma1_crc;
	unsigned int chroma_crc;
	unsigned int third_crc; // valid only 4:4:4
	unsigned int luma0_header_crc;
	unsigned int luma1_header_crc;
	unsigned int chroma_header_crc;
	unsigned int third_header_crc; // valid only 4:4:4
};

struct d_display_vp_dma_crc {
	unsigned int luma_crc;
	unsigned int chroma0_crc;
	unsigned int chroma1_crc;
	unsigned int luma_header_crc;
	unsigned int chroma0_header_crc;
	unsigned int chroma1_header_crc;
};

struct d_content_light_level_info {
	unsigned int max_content_light_level;
	unsigned int max_pic_avg_light_level;
};

struct d_mastering_display_colour_volume {
	unsigned int max_disp_master_lumi;
	unsigned int min_disp_master_lumi;
	unsigned int white_point;
	unsigned int display_primaries_0;
	unsigned int display_primaries_1;
	unsigned int display_primaries_2;
};

struct d_drv_private {
	unsigned int tag;
	unsigned int error_code;
};

typedef struct apv_dec_regs {
	struct d_decoder_option dec_option; // Set
	struct d_dpb_size min_dpb_size; // Get
	struct d_debug_info debug_info; // Set
	struct d_dpb_size dpb_size; // Set
	struct d_dpb_addr dpb_addr; // Set
	struct d_dpb_stride_size dpb_stride; // Set
	dma_addr_t metadata_addr; // Set
	struct d_cpb_info cpb_info; // Set and Get
	struct d_display_info_0 disp_info_0; // Get
	struct d_display_info_1 disp_info_1; // Get
	struct d_display_resol disp_resol; // Get
	struct d_display_status disp_status; // Get
	struct d_color_description color_description; // Get
	struct d_display_crc disp_crc; // Get
	struct d_display_vp_dma_crc disp_vp_dma_crc; // Get
	struct d_content_light_level_info cont_light_level; // Get
	struct d_mastering_display_colour_volume disp_color_volume; // Get

	struct d_drv_private p_data;
} apv_dec_regs;


/*
 * Encoder Registers
 */

struct e_enc_options {
	unsigned int strm_copy_by_fw_delay;
};

struct e_cropped_frame_resol {
	unsigned int cropped_frame_width;
	unsigned int cropped_frame_height;
};

struct e_rc_ctrl {
	unsigned int tile_ext_qp_enable;
	unsigned int rc_enable;
	unsigned int q_matrix_enable;
	unsigned int tile_cr_qp;
	unsigned int tile_cb_qp;
	unsigned int tile_qp;
};

struct e_frame_rate {
	unsigned int frame_rate_resolution;
	unsigned int frame_delta;
};

struct e_scratch_buf_info {
	dma_addr_t addr;
	unsigned int size;
};

struct e_color_description {
	unsigned int colour_desc_present_flag;
	unsigned int colour_primaries;
	unsigned int transfer_characteristics;
	unsigned int matrix_coefficients;
	unsigned int full_range_flag;
};

struct e_frame_crop_offset {
	unsigned int top_offset;
	unsigned int left_offset;
};

struct e_frame_info_0 {
	unsigned int band_idc;
	unsigned int chroma_format_idc;
	unsigned int bit_depth_minus8;
	unsigned int enc_level;
	unsigned int enc_profile;
};

struct e_frame_info_1 {
	unsigned int mastering_display_info_enable;
	unsigned int cll_info_enable; /* content_light_level_info_enable */
	unsigned int hdr10_plus_enable;
	unsigned int enable_strm_copy_by_fw;
	unsigned int enable_tile_size_in_fh_flag;
	unsigned int disable_raw_format;
	unsigned int capture_time_distance;
	unsigned int num_row_tile_minus1;
	unsigned int num_col_tile_minus1;
};

struct e_padding_ctrl {
	unsigned int pad_ctrl;
	unsigned int cr_pad_val;
	unsigned int cb_pad_val;
	unsigned int luma_pad_val;
};

struct e_source_addr {
	unsigned int num_planes;
	dma_addr_t src_addr[APV_MAX_PLANES];
	dma_addr_t src_header_addr[APV_MAX_PLANES];
};

struct e_source_stride_size {
	unsigned int num_planes;
	unsigned int stride_size[APV_MAX_PLANES];
	unsigned int header_stride_size[APV_MAX_PLANES];
};

struct e_stream_buffer_info {
	dma_addr_t buf_addr; // Set
	unsigned int buf_size; // Set
	unsigned int strm_size; // Get
};

struct e_tile_stream_buffer_info {
	dma_addr_t tile_strm_buf_addr[4];
	unsigned int tile_strm_buf_size;
	dma_addr_t tile_strm_size_info_addr;
};

struct e_content_light_level_info {
	unsigned int max_content_light_level;
	unsigned int max_pic_avg_light_level;
};

struct e_mastering_display_colour_volume {
	unsigned int max_disp_master_lumi;
	unsigned int min_disp_master_lumi;
	unsigned int white_point;
	unsigned int display_primaries_0;
	unsigned int display_primaries_1;
	unsigned int display_primaries_2;
};

struct e_st_2094_40_0_1 {
	unsigned int T35_tpoc_upper; /* T35_term_provider_oriented_code_upper */
	unsigned int T35_tpc; /* T35_term_provider_code */
	unsigned int T35_country_code;
	unsigned int num_windows;
	unsigned int application_version;
	unsigned int application_identifier;
	unsigned int T35_tpoc_lower; /* T35_term_provider_oriented_code_lower */
};

struct e_st_2094_40_2 {
	unsigned int targeted_sdapl_flag; /* targeted_system_display_actual_peak_luminance_flag */
	unsigned int targeted_sdml; /* targeted_system_display_maximum_luminance */
};

struct e_st_2094_40_3_5 {
	unsigned int maxscl_0[3];
};

struct e_st_2094_40_6 {
	unsigned int num_dist_maxrgb_p_tiles_0;
	unsigned int average_maxrgb_0;
};

struct e_st_2094_40_7_21 {
	unsigned int p_tiles_0[15];
	unsigned int p_tages_0[15];
};

struct e_st_2094_40_22 {
	unsigned int tone_mapping_flag_0;
	unsigned int mastering_dapl_flag; /* mastering_disp_actual_peak_luminance_flag */
	unsigned int fraction_bright_pixels_0;
};

struct e_st_2094_40_23 {
	unsigned int num_bezier_curve_anchors_0;
	unsigned int knee_point_y_0;
	unsigned int knee_point_x_0;
};

struct e_st_2094_40_24_28 {
	unsigned int bca_0[15];
};

struct e_st_2094_40_29 {
	unsigned int color_saturation_weight_0;
	unsigned int color_sm_flag_0; /* color_saturation_mapping_flag_0 */
};

struct e_drv_private {
	unsigned int tag;
	unsigned int delay_tag;
	unsigned int error_code;
};

typedef struct apv_enc_regs {
	struct e_enc_options enc_options; // Set
	struct e_cropped_frame_resol cropped_resol; // Set
	struct e_rc_ctrl rc_ctrl; // Set
	struct e_frame_rate fps; // Set
	unsigned int bit_rate; // Set
	struct e_scratch_buf_info scratch_buf_info; // Set
	struct e_color_description color_description; // Set
	struct e_frame_crop_offset frame_crop_offset; // Set
	struct e_frame_info_0 frame_info_0; // Set
	struct e_frame_info_1 frame_info_1; // Set
	struct e_padding_ctrl padding_ctrl; // Set
	struct e_source_addr source_addr; // Set
	struct e_source_stride_size source_stride_size; // Set
	dma_addr_t tile_ext_qp_buffer_addr; // Set
	dma_addr_t q_matrix_buffer_addr; // Set
	struct e_stream_buffer_info strm_buf_info; // Set and Get
	struct e_tile_stream_buffer_info tile_strm_buf_info; // Set
	unsigned int average_frame_qp; // Get
	struct e_content_light_level_info cont_light_level; // Set
	struct e_mastering_display_colour_volume disp_color_volume; // Set
	struct e_st_2094_40_0_1 st_2094_40_0_1; // Set
	struct e_st_2094_40_2 st_2094_40_2; // Set
	struct e_st_2094_40_3_5 st_2094_40_3_5; // Set
	struct e_st_2094_40_6 st_2094_40_6; // Set
	struct e_st_2094_40_7_21 dist_maxrgb_percent; // Set
	struct e_st_2094_40_22 st_2094_40_22; // Set
	struct e_st_2094_40_23 st_2094_40_23; // Set
	struct e_st_2094_40_24_28 bezier_curve_anchors; // Set
	struct e_st_2094_40_29 st_2094_40_29; // Set

	struct e_drv_private p_data;
} apv_enc_regs;

typedef struct apv_enc_default_params {
	struct e_enc_options enc_options;
	struct e_rc_ctrl rc_ctrl;
	struct e_frame_rate fps;
	unsigned int bit_rate;
	struct e_frame_info_0 frame_info_0;
	struct e_frame_info_1 frame_info_1;
} apv_enc_default_params;

int apv_regs_data_fill_pixel_format(struct c_pixel_format *p_fmt, u32 fourcc);

void apv_regs_data_fill_d_dst_info(apv_dec_regs *dec, apv_buf *buf, apv_img_info *info, u32 memblks);

void apv_regs_data_fill_e_src_info(apv_enc_regs *enc, apv_buf *buf, apv_img_info *info);
void apv_regs_data_fill_e_hdr10_info(apv_enc_regs * enc, hdr10_plus_meta *sei_meta);
void apv_regs_data_fill_e_scratch_buf(apv_enc_regs * enc, unsigned int s, apv_special_buf *s_buf);
void apv_regs_data_fill_e_tile_strm_buf(apv_enc_regs * enc, apv_special_buf *tile_strm_buf);
void apv_regs_data_fill_e_tile_strm_size_info_buf(apv_enc_regs * enc,
	apv_special_buf *tile_strm_size_info_buf);

void apv_regs_data_fill_e_default_params(apv_enc_regs *enc, apv_enc_default_params *p);

static inline void apv_regs_data_fill_e_resolution(apv_enc_regs *enc, unsigned int w, unsigned int h)
{
	enc->cropped_resol.cropped_frame_width = w;
	enc->cropped_resol.cropped_frame_height = h;
}

static inline void apv_regs_data_fill_e_offset(apv_enc_regs *enc, unsigned int t, unsigned int l)
{
	enc->frame_crop_offset.top_offset = t;
	enc->frame_crop_offset.left_offset = l;
}

static inline void apv_regs_data_fill_e_strm_buf(apv_enc_regs *enc, apv_buf *buf)
{
	enc->strm_buf_info.buf_addr = buf->addr[0];
	enc->strm_buf_info.buf_size = apv_buf_get_aligned_strm_vb2_buf_size(buf, APV_ENC_STREAM_BUF_ALIGN);
}
#endif /* __APV_REGS_DATA_H */

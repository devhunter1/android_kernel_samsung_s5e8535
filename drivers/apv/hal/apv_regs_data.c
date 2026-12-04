// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/hal/apv_regs_data.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_regs_data.h"

#include "base/apv_regs.h"
#include "helper/apv_debug.h"

int apv_regs_data_fill_pixel_format(struct c_pixel_format *p_fmt, u32 fourcc)
{
	int ret = 0;

	apv_debug_enter();

	switch (fourcc) {
	case V4L2_PIX_FMT_NV16N_P210:
	case V4L2_PIX_FMT_NV16M_P210:
		p_fmt->lossy_comp_block_size = APV_LOSSY_BLK_SIZE_LOSSLESS;
		p_fmt->comp_10bit_block_size = APV_COMP_10BIT_BLK_SIZE_160;
		p_fmt->compressor_ctrl = APV_COMPRESSOR_CTRL_DISABLE;
		p_fmt->pixel_format = APV_PIXEL_FORMAT_P210_U_FIRST;
		break;
	case V4L2_PIX_FMT_NV61N_P210:
	case V4L2_PIX_FMT_NV61M_P210:
		p_fmt->lossy_comp_block_size = APV_LOSSY_BLK_SIZE_LOSSLESS;
		p_fmt->comp_10bit_block_size = APV_COMP_10BIT_BLK_SIZE_160;
		p_fmt->compressor_ctrl = APV_COMPRESSOR_CTRL_DISABLE;
		p_fmt->pixel_format = APV_PIXEL_FORMAT_P210_V_FIRST;
		break;
	case V4L2_PIX_FMT_NV16N_P210_SBWC:
	case V4L2_PIX_FMT_NV16M_P210_SBWC:
		p_fmt->lossy_comp_block_size = APV_LOSSY_BLK_SIZE_LOSSLESS;
		p_fmt->comp_10bit_block_size = APV_COMP_10BIT_BLK_SIZE_160;
		p_fmt->compressor_ctrl = APV_COMPRESSOR_CTRL_ENABLE;
		p_fmt->pixel_format = APV_PIXEL_FORMAT_P210_U_FIRST;
		break;
	case V4L2_PIX_FMT_NV61N_P210_SBWC:
	case V4L2_PIX_FMT_NV61M_P210_SBWC:
		p_fmt->lossy_comp_block_size = APV_LOSSY_BLK_SIZE_LOSSLESS;
		p_fmt->comp_10bit_block_size = APV_COMP_10BIT_BLK_SIZE_160;
		p_fmt->compressor_ctrl = APV_COMPRESSOR_CTRL_ENABLE;
		p_fmt->pixel_format = APV_PIXEL_FORMAT_P210_V_FIRST;
		break;
	case V4L2_PIX_FMT_NV16N_P210_SBWC_64:
	case V4L2_PIX_FMT_NV16M_P210_SBWC_64:
		p_fmt->lossy_comp_block_size = APV_LOSSY_BLK_SIZE_LOSSLESS;
		p_fmt->comp_10bit_block_size = APV_COMP_10BIT_BLK_SIZE_192;
		p_fmt->compressor_ctrl = APV_COMPRESSOR_CTRL_ENABLE;
		p_fmt->pixel_format = APV_PIXEL_FORMAT_P210_U_FIRST;
		break;
	case V4L2_PIX_FMT_NV61N_P210_SBWC_64:
	case V4L2_PIX_FMT_NV61M_P210_SBWC_64:
		p_fmt->lossy_comp_block_size = APV_LOSSY_BLK_SIZE_LOSSLESS;
		p_fmt->comp_10bit_block_size = APV_COMP_10BIT_BLK_SIZE_192;
		p_fmt->compressor_ctrl = APV_COMPRESSOR_CTRL_ENABLE;
		p_fmt->pixel_format = APV_PIXEL_FORMAT_P210_V_FIRST;
		break;
	case V4L2_PIX_FMT_NV16N_P210_SBWC_256:
	case V4L2_PIX_FMT_NV16M_P210_SBWC_256:
		p_fmt->lossy_comp_block_size = APV_LOSSY_BLK_SIZE_LOSSLESS;
		p_fmt->comp_10bit_block_size = APV_COMP_10BIT_BLK_SIZE_256;
		p_fmt->compressor_ctrl = APV_COMPRESSOR_CTRL_ENABLE;
		p_fmt->pixel_format = APV_PIXEL_FORMAT_P210_U_FIRST;
		break;
	case V4L2_PIX_FMT_NV61N_P210_SBWC_256:
	case V4L2_PIX_FMT_NV61M_P210_SBWC_256:
		p_fmt->lossy_comp_block_size = APV_LOSSY_BLK_SIZE_LOSSLESS;
		p_fmt->comp_10bit_block_size = APV_COMP_10BIT_BLK_SIZE_256;
		p_fmt->compressor_ctrl = APV_COMPRESSOR_CTRL_ENABLE;
		p_fmt->pixel_format = APV_PIXEL_FORMAT_P210_V_FIRST;
		break;
	case V4L2_PIX_FMT_NV61M_P210_SBWCL_64_FR:
		p_fmt->lossy_comp_block_size = APV_LOSSY_BLK_SIZE_64;
		p_fmt->comp_10bit_block_size = 0; /* not necessary */
		p_fmt->compressor_ctrl = APV_COMPRESSOR_CTRL_ENABLE;
		p_fmt->pixel_format = APV_PIXEL_FORMAT_P210_V_FIRST;
		break;
	default:
		apv_err("Unsupported fourcc = %d\n", fourcc);
		ret = -1;
		break;
	}

	apv_debug(2, "lossy_comp_block_size = %d\n", p_fmt->lossy_comp_block_size);
	apv_debug(2, "comp_10bit_block_size = %d\n", p_fmt->comp_10bit_block_size);
	apv_debug(2, "compressor_ctrl = %d\n", p_fmt->compressor_ctrl);
	apv_debug(2, "pixel_format = %d\n", p_fmt->pixel_format);

	apv_debug_leave();
	return ret;
}

static inline void __apv_regs_data_fill_dbuf_info(apv_dec_regs *dec,
	apv_buf *buf, apv_img_info *info, int i)
{
	dec->dpb_size.dpb_size[i] = apv_img_info_get_size(info, i);
	dec->dpb_stride.dpb_stride_size[i] = apv_img_info_get_stride(info, i);

	if (dec->dpb_size.dpb_size[i] < dec->min_dpb_size.dpb_size[i]) {
		apv_err("dec->dpb_size.dpb_size[%d] is less than min dpb size", i);
		apv_err("dpb_size: %u, min_dpb_size: %u\n",
				dec->dpb_size.dpb_size[i], dec->min_dpb_size.dpb_size[i]);
	}

	apv_debug(4, "plane[%d]: dpb_size: %u, dpb_stride_size: %u, dpb_addr: 0x%08llx\n",
			i, dec->dpb_size.dpb_size[i],
			dec->dpb_stride.dpb_stride_size[i], dec->dpb_addr.dpb_addr[i]);
}

static inline void __apv_regs_data_fill_hbuf_info(apv_dec_regs *dec,
	apv_buf *buf, apv_img_info *info, int i)
{
	dec->dpb_size.header_dpb_size[i] = apv_img_info_get_header_size(info, i);
	dec->dpb_stride.header_dpb_stride_size[i] = apv_img_info_get_header_stride(info, i);

	if (dec->dpb_size.header_dpb_size[i] < dec->min_dpb_size.header_dpb_size[i]) {
		apv_err("dec->dpb_size.header_dpb_size[%d] is less than min header dpb size", i);
		apv_err("dpb_size: %u, min_dpb_size: %u\n",
				dec->dpb_size.header_dpb_size[i], dec->min_dpb_size.header_dpb_size[i]);
	}

	apv_debug(4, "header_plane[%d]: header_dpb_size: %u\n", i, dec->dpb_size.header_dpb_size[i]);
	apv_debug(4, "header_dpb_stride_size: %u, header_dpb_addr: 0x%08llx\n",
			dec->dpb_stride.header_dpb_stride_size[i], dec->dpb_addr.header_dpb_addr[i]);
}

void apv_regs_data_fill_d_dst_info(apv_dec_regs *dec, apv_buf *buf, apv_img_info *info, u32 memblks)
{
	unsigned int offset = 0, img_num_planes;
	int i;

	apv_debug_enter();

	img_num_planes = apv_img_info_get_num_planes(info);

	dec->dpb_size.num_planes = img_num_planes;
	dec->dpb_addr.num_planes = img_num_planes;
	dec->dpb_stride.num_planes = img_num_planes;

	if (memblks == 1) {
		for (i = 0; i < img_num_planes; i++) {
			dec->dpb_addr.dpb_addr[i] = buf->addr[0] + offset;
			offset += apv_img_info_get_size(info, i);
			__apv_regs_data_fill_dbuf_info(dec, buf, info, i);

			if (apv_img_info_get_is_sbwc(info)) {
				dec->dpb_addr.header_dpb_addr[i] = buf->addr[0] + offset;
				offset += apv_img_info_get_header_size(info, i);
				__apv_regs_data_fill_hbuf_info(dec, buf, info, i);
			}
		}
	} else {
		for (i = 0; i < img_num_planes; i++) {
			dec->dpb_addr.dpb_addr[i] = buf->addr[i];
			__apv_regs_data_fill_dbuf_info(dec, buf, info, i);

			if (apv_img_info_get_is_sbwc(info)) {
				dec->dpb_addr.header_dpb_addr[i] = buf->addr[i] + apv_img_info_get_size(info, i);
				__apv_regs_data_fill_hbuf_info(dec, buf, info, i);
			}
		}
	}

	apv_debug_leave();
}

void apv_regs_data_fill_e_src_info(apv_enc_regs *enc, apv_buf *buf, apv_img_info *info)
{
	unsigned int img_num_planes;
	int i;

	apv_debug_enter();

	enc->frame_info_0.chroma_format_idc = apv_img_info_get_chroma_fmt(info);
	enc->frame_info_0.bit_depth_minus8 = (apv_img_info_get_bitdepth(info) - 8);

	img_num_planes = apv_img_info_get_num_planes(info);

	enc->source_addr.num_planes = img_num_planes;
	enc->source_stride_size.num_planes = img_num_planes;

	for (i = 0; i < img_num_planes; i++) {
		enc->source_stride_size.stride_size[i] = apv_img_info_get_stride(info, i);
		enc->source_addr.src_addr[i] = buf->addr[i];

		apv_debug(4, "[BUFINFO] stride_size[0]: 0x%08x\n", enc->source_stride_size.stride_size[0]);
		apv_debug(4, "[BUFINFO] stride_size[1]: 0x%08x\n", enc->source_stride_size.stride_size[1]);
		apv_debug(4, "[BUFINFO] stride_size[2]: 0x%08x\n", enc->source_stride_size.stride_size[2]);

		if (apv_img_info_get_is_sbwc(info)) {
			enc->source_stride_size.header_stride_size[i] = apv_img_info_get_header_stride(info, i);
			enc->source_addr.src_header_addr[i] = buf->addr[i] + apv_img_info_get_size(info, i);

			apv_debug(4, "plane[%d]: src_header_addr: 0x%08llx, header_stride_size: %u, \n",
				i, enc->source_addr.src_header_addr[i],
				enc->source_stride_size.header_stride_size[i]);
		}
	}

	apv_debug_leave();
}

void apv_regs_data_fill_e_hdr10_info(apv_enc_regs * enc, hdr10_plus_meta *sei_meta)
{
	int i, num_win, num_distribution;

	apv_debug_enter();

	enc->frame_info_1.hdr10_plus_enable = sei_meta->valid;

	/* iru_t_t35 */
	enc->st_2094_40_0_1.T35_country_code = sei_meta->t35_country_code;
	enc->st_2094_40_0_1.T35_tpc = sei_meta->t35_terminal_provider_code;
	enc->st_2094_40_0_1.T35_tpoc_upper = (sei_meta->t35_terminal_provider_oriented_code >> 8);

	/* window information */
	num_win = (sei_meta->num_windows & 0x3);
	if (!num_win || (num_win > HDR_MAX_WINDOWS_APV)) {
		apv_debug(2, "[HDR+] num_window is only supported till %d\n", HDR_MAX_WINDOWS_APV);
		num_win = HDR_MAX_WINDOWS_APV;
		sei_meta->num_windows = num_win;
	}

	/* application */
	enc->st_2094_40_0_1.T35_tpoc_lower = sei_meta->t35_terminal_provider_oriented_code;
	enc->st_2094_40_0_1.application_identifier = sei_meta->application_identifier;
	enc->st_2094_40_0_1.application_version = sei_meta->application_version;
	enc->st_2094_40_0_1.num_windows = sei_meta->num_windows;

	/* luminance */
	enc->st_2094_40_2.targeted_sdml = sei_meta->target_maximum_luminance;
	enc->st_2094_40_2.targeted_sdapl_flag = sei_meta->target_actual_peak_luminance_flag;

	/* scl */
	for (i = 0; i < HDR_MAX_SCL; i++)
		enc->st_2094_40_3_5.maxscl_0[i] = sei_meta->win_info[0].maxscl[i];

	/* distribution */
	enc->st_2094_40_6.average_maxrgb_0 = sei_meta->win_info[0].average_maxrgb;
	enc->st_2094_40_6.num_dist_maxrgb_p_tiles_0 = sei_meta->win_info[0].num_distribution_maxrgb_percentiles;

	num_distribution = (sei_meta->win_info[0].num_distribution_maxrgb_percentiles & 0xF);
	for (i = 0; i < num_distribution; i++) {
		enc->dist_maxrgb_percent.p_tages_0[i] = sei_meta->win_info[0].distribution_maxrgb_percentages[i];
		enc->dist_maxrgb_percent.p_tiles_0[i] = sei_meta->win_info[0].distribution_maxrgb_percentiles[i];
	}

	/* bright pixels, luminance */
	enc->st_2094_40_22.fraction_bright_pixels_0 = sei_meta->win_info[0].fraction_bright_pixels;
	enc->st_2094_40_22.mastering_dapl_flag = sei_meta->mastering_actual_peak_luminance_flag;

	/* tone mapping */
	enc->st_2094_40_22.tone_mapping_flag_0 = sei_meta->win_info[0].tone_mapping_flag;
	if (sei_meta->win_info[0].tone_mapping_flag & 0x1) {
		enc->st_2094_40_23.knee_point_x_0 = sei_meta->win_info[0].knee_point_x;
		enc->st_2094_40_23.knee_point_y_0 = sei_meta->win_info[0].knee_point_y;
		enc->st_2094_40_23.num_bezier_curve_anchors_0 = sei_meta->win_info[0].num_bezier_curve_anchors;
		for (i = 0; i < HDR_MAX_BEZIER_CURVES; i++)
			enc->bezier_curve_anchors.bca_0[i] = sei_meta->win_info[0].bezier_curve_anchors[i];
	}

	/* color saturation */
	if (sei_meta->win_info[0].color_saturation_mapping_flag & 0x1) {
		enc->st_2094_40_29.color_sm_flag_0 = sei_meta->win_info[0].color_saturation_mapping_flag;
		enc->st_2094_40_29.color_saturation_weight_0 = sei_meta->win_info[0].color_saturation_weight;
	}

	apv_debug_leave();
}

void apv_regs_data_fill_e_scratch_buf(apv_enc_regs * enc, unsigned int s, apv_special_buf *s_buf)
{
	apv_debug_enter();

	enc->scratch_buf_info.size = s;
	enc->scratch_buf_info.addr = s_buf->daddr;

	apv_debug_leave();
}

void apv_regs_data_fill_e_tile_strm_buf(apv_enc_regs * enc, apv_special_buf *tile_strm_buf)
{
	int i;

	apv_debug_enter();

	apv_debug(4, "tile_strm_buf->size / APV_TILE_STREAM_NUM = 0x%zx\n",
		tile_strm_buf->size / APV_TILE_STREAM_NUM);

	enc->tile_strm_buf_info.tile_strm_buf_size = tile_strm_buf->size / APV_TILE_STREAM_NUM;
	for (i = 0; i < APV_TILE_STREAM_NUM; i++) {
		enc->tile_strm_buf_info.tile_strm_buf_addr[i] =
			tile_strm_buf->daddr + enc->tile_strm_buf_info.tile_strm_buf_size * i;
	}

	apv_debug_leave();
}

void apv_regs_data_fill_e_tile_strm_size_info_buf(apv_enc_regs * enc,
	apv_special_buf *tile_strm_size_info_buf)
{
	apv_debug_enter();

	enc->tile_strm_buf_info.tile_strm_size_info_addr = tile_strm_size_info_buf->daddr;

	apv_debug_leave();
}

void apv_regs_data_fill_e_default_params(apv_enc_regs *enc, apv_enc_default_params *p)
{
	apv_enc_default_params *params = p;

	/* ENC_OPTIONS */
	if (*g_feature_option & APV_OPTION_STREAM_COPY_BY_FW_DELAY)
		enc->enc_options.strm_copy_by_fw_delay = 1;
	else if ((*g_feature_option & APV_OPTION_STREAM_COPY_BY_FW) ||
		(*g_feature_option & APV_OPTION_STREAM_COPY_BY_DRV))
		enc->enc_options.strm_copy_by_fw_delay = 0;
	else
		enc->enc_options.strm_copy_by_fw_delay = params->enc_options.strm_copy_by_fw_delay;

	/* RC_CTRL  */
	enc->rc_ctrl.tile_ext_qp_enable = params->rc_ctrl.tile_ext_qp_enable;
	enc->rc_ctrl.rc_enable = params->rc_ctrl.rc_enable;
	enc->rc_ctrl.q_matrix_enable = params->rc_ctrl.q_matrix_enable;
	enc->rc_ctrl.tile_cr_qp = params->rc_ctrl.tile_cr_qp;
	enc->rc_ctrl.tile_cb_qp = params->rc_ctrl.tile_cb_qp;
	enc->rc_ctrl.tile_qp = params->rc_ctrl.tile_qp;

	/* FRAME_RATE */
	enc->fps.frame_rate_resolution = params->fps.frame_rate_resolution;
	enc->fps.frame_delta = params->fps.frame_delta;

	/* BIT_RATE */
	enc->bit_rate = params->bit_rate;

	/* FRAME_INFO_0 */
	enc->frame_info_0.band_idc = params->frame_info_0.band_idc;
	enc->frame_info_0.chroma_format_idc = params->frame_info_0.chroma_format_idc;
	enc->frame_info_0.bit_depth_minus8 = params->frame_info_0.bit_depth_minus8;
	enc->frame_info_0.enc_level = params->frame_info_0.enc_level;
	enc->frame_info_0.enc_profile = params->frame_info_0.enc_profile;

	/* FRAME_INFO_1 */
	enc->frame_info_1.mastering_display_info_enable = params->frame_info_1.mastering_display_info_enable;
	enc->frame_info_1.cll_info_enable = params->frame_info_1.cll_info_enable;
	enc->frame_info_1.hdr10_plus_enable = params->frame_info_1.hdr10_plus_enable;

	if ((*g_feature_option & APV_OPTION_STREAM_COPY_BY_FW) ||
			(enc->enc_options.strm_copy_by_fw_delay))
		enc->frame_info_1.enable_strm_copy_by_fw = APV_E_ENABLE_STRM_COPY_BY_FW;
	else if (*g_feature_option & APV_OPTION_STREAM_COPY_BY_DRV)
		enc->frame_info_1.enable_strm_copy_by_fw = APV_E_ENABLE_STRM_COPY_BY_DRV;
	else
		enc->frame_info_1.enable_strm_copy_by_fw = params->frame_info_1.enable_strm_copy_by_fw;

	enc->frame_info_1.enable_tile_size_in_fh_flag = params->frame_info_1.enable_tile_size_in_fh_flag;
	enc->frame_info_1.disable_raw_format = params->frame_info_1.disable_raw_format;
	enc->frame_info_1.capture_time_distance = params->frame_info_1.capture_time_distance;
	enc->frame_info_1.num_row_tile_minus1 = params->frame_info_1.num_row_tile_minus1;
	enc->frame_info_1.num_col_tile_minus1 = params->frame_info_1.num_col_tile_minus1;
}

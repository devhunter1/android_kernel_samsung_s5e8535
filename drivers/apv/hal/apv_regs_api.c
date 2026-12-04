// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/hal/apv_regs_api.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/jiffies.h>
#include <soc/samsung/exynos/debug-snapshot.h>

#include "apv_regs_api.h"

#include "helper/apv_debug.h"
#include "helper/apv_perf_measure.h"

/* Busy wait timeout */
#define APV_BW_TIMEOUT		500

void apv_regs_reset(void __iomem *base)
{
	int i;

	apv_set_r2h_int(base, APV_R2H_INT_CLEAR);
	apv_set_h2r_int(base, APV_H2R_INT_CLEAR);

	apv_set_h2r_cmd_enc_dec(base, APV_H2R_CMD_ENCODER);
	apv_set_h2r_cmd_cache_flush_flag(base, APV_H2R_CMD_CACHE_FLUSH_FLAG_X);
	apv_set_h2r_cmd(base, APV_H2R_CMD_EMPTY);

	apv_set_r2h_cmd(base, APV_R2H_CMD_RET_EMPTY);

	for (i = 0; i < APV_REGS_CLEAR_COUNT; i++)
		APV_WRITEL(base, 0, APV_REGS_CLEAR_START + (i*4));

	apv_set_apv_reset(base, APV_RESET_RESET);
	apv_set_apv_reset(base, APV_RESET_RELEASE);

	apv_debug(2, "reset registers\n");
}

void apv_regs_set_base_addr(void __iomem *base, apv_drm_regs *drm)
{
	apv_set_fw_sel(base, drm->fw_sel);
	if (drm->fw_sel == APV_FW_SEL_FW1_BASE_ADDR) {
		apv_set_fw1_base_addr(base, drm->fw1_base_addr);

		apv_debug(2, "FW addr:0x%#x\n", (u32)drm->fw1_base_addr);
		APV_TRACE_DEV("FW addr:0x%#x\n", (u32)drm->fw1_base_addr);
	} else {
		/* Do not set secure base address */
		// apv_set_fw0_base_addr(base, drm->fw0_base_addr);
	}
}

void apv_regs_clock_on(void __iomem *base)
{
	apv_debug(2, "enable clock\n");
	APV_TRACE_DEV("enable clock\n");
	apv_set_apv_clock_off(base, APV_ENABLE_CLOCK);
}

void apv_regs_clock_off(void __iomem *base)
{
	apv_set_apv_clock_off(base, APV_DISABLE_CLOCK);
	apv_debug(2, "disable clock\n");
	APV_TRACE_DEV("disable clock\n");
}

void apv_regs_risc_on(void __iomem *base)
{
	apv_info("RISC_ON\n");
	APV_TRACE_DEV("RISC_ON\n");
	apv_regs_clock_on(base);
	apv_set_risc_on(base, APV_ENABLE_RISC);
}

#if 0
void apv_regs_risc_off(void __iomem *base)
{
	apv_wait_pending(base);

	apv_set_risc_on(base, APV_DISABLE_RISC);
	apv_regs_clock_off(base);
	apv_info("RISC_OFF\n");
	APV_TRACE_DEV("RISC_OFF\n");
}
#endif

void apv_regs_issue_command(void __iomem *base, int ctx_id, int inst_id,
	unsigned int cmd, apv_watcher *meerkat, apv_watcher *idle_checker)
{
	apv_set_r2h_cmd(base, APV_R2H_CMD_RET_EMPTY);

	if (*g_perf_measure) {
		if (cmd == APV_H2R_CMD_FRAME_START)
			apv_perf_measure_on();
	}

	apv_watcher_stop_tick(idle_checker); /* Stop idle_checker */
	apv_watcher_start_tick(meerkat); /* Start meerkat */

	/*
	 * watchers must be handled before sending a command to FW
	 * otherwise, interrupt may be generated before handling watchers
	 * which means meerkat may watch FW interrupt that is already generated.
	 * thread scheduling causes this problem.
	 */
	apv_debug(1, "[c:%d] HOST2RISC_COMMAND %d (inst_id: %d)\n",
			ctx_id, cmd, inst_id);
	APV_TRACE_DEV("[c:%d] H2R_CMD: %d (inst_id:%d)\n",
			ctx_id, cmd, inst_id);
	apv_set_h2r_cmd(base, cmd);
	apv_set_h2r_int(base, APV_H2R_INT_SET);
}

void apv_regs_clear_int(void __iomem *base)
{
	apv_set_r2h_cmd(base, APV_R2H_CMD_RET_EMPTY);
	apv_set_r2h_int(base, APV_R2H_INT_CLEAR);
}

unsigned int apv_regs_get_int_reason(void __iomem *base)
{
	return apv_get_r2h_cmd(base);
}

#if 0
int apv_wait_pending(void __iomem *base)
{
	unsigned int status = 0;
	unsigned long timeout;

	timeout = jiffies + msecs_to_jiffies(APV_BW_TIMEOUT);
	do {
		if (time_after(jiffies, timeout)) {
			return -EIO;
		}
		status = apv_get_bus_pending_status(base);
	} while (status != 0);

	APV_TRACE_DEV("pending wait done\n");

	return 0;
}
#endif

void apv_regs_sysinit_s_com_regs(void __iomem *base, apv_com_regs *com)
{
	apv_set_context_mem_addr(base, com->ctx_mem_info.context_mem_addr);
	apv_set_context_mem_size(base, com->ctx_mem_info.context_mem_size);
}

void apv_regs_sysinit_d_com_regs(void __iomem *base, apv_com_regs *com)
{
	com->r2h_command = apv_get_r2h_cmd(base);

	com->fw_version.year = apv_get_fw_ver_year(base);
	com->fw_version.month = apv_get_fw_ver_month(base);
	com->fw_version.day = apv_get_fw_ver_day(base);

	com->fw_version.all = 0;
	com->fw_version.all += (com->fw_version.day * APV_FW_VER_DAY_DIGIT);
	com->fw_version.all += (com->fw_version.month * APV_FW_VER_MONTH_DIGIT);
	com->fw_version.all += (com->fw_version.year * APV_FW_VER_YEAR_DIGIT);

	com->apv_version = apv_get_apv_version(base);

	com->error_code = apv_get_error_status(base);
}

void apv_regs_cache_flush_d_com_regs(void __iomem *base, apv_com_regs *com)
{
	com->r2h_command = apv_get_r2h_cmd(base);
}

void apv_regs_open_s_com_regs(void __iomem *base, apv_com_regs *com)
{
	apv_set_h2r_cmd_enc_dec(base, com->h2r_command.enc_or_dec);

	apv_set_context_mem_addr(base, com->ctx_mem_info.context_mem_addr);
	apv_set_context_mem_size(base, com->ctx_mem_info.context_mem_size);
}

void apv_regs_open_d_com_regs(void __iomem *base, apv_com_regs *com)
{
	com->r2h_command = apv_get_r2h_cmd(base);
	com->ret_instance_id = apv_get_ret_instance_id(base);
	com->error_code = apv_get_error_status(base);
}

void apv_regs_close_s_com_regs(void __iomem *base, apv_com_regs *com)
{
	apv_set_h2r_cmd_cache_flush_flag(base, com->h2r_command.cache_flush_flag);

	apv_set_instance_id(base, com->instance_id);
}

void apv_regs_close_d_com_regs(void __iomem *base, apv_com_regs *com)
{
	com->r2h_command = apv_get_r2h_cmd(base);
	com->ret_instance_id = apv_get_ret_instance_id(base);
	com->error_code = apv_get_error_status(base);
}

void apv_regs_seq_s_com_regs(void __iomem *base, apv_com_regs *com)
{
	apv_set_instance_id(base, com->instance_id);

	apv_set_lossy_comp_block_size(base, com->pixel_format.lossy_comp_block_size);
	apv_set_comp_10bit_block_size(base, com->pixel_format.comp_10bit_block_size);
	apv_set_compressor_ctrl(base, com->pixel_format.compressor_ctrl);
	apv_set_pixel_format(base, com->pixel_format.pixel_format);
}

static inline void __apv_regs_d_com_regs(void __iomem *base, apv_com_regs *com)
{
	com->r2h_command = apv_get_r2h_cmd(base);
	apv_debug(2, "com->r2h_command = %d\n", com->r2h_command);
	com->ret_instance_id = apv_get_ret_instance_id(base);
	apv_debug(2, "com->ret_instance_id = %d\n", com->ret_instance_id);
	com->error_code = apv_get_error_status(base);
	apv_debug(2, "com->error_code = %d\n", com->error_code);
}

void apv_regs_seq_d_com_regs(void __iomem *base, apv_com_regs *com)
{
	__apv_regs_d_com_regs(base, com);
}

void apv_regs_seq_s_dec_regs(void __iomem *base, apv_dec_regs *dec)
{
	apv_set_d_meta_enable(base, dec->dec_option.metadata_enable);
	apv_set_d_stride_size_align(base, dec->dec_option.stride_size_align);

	apv_set_d_cpb_buffer_addr(base, dec->cpb_info.addr);
	apv_set_d_cpb_buffer_size(base, dec->cpb_info.size);
	apv_set_d_cpb_buffer_offset(base, dec->cpb_info.offset);
	apv_set_d_strm_data_size(base, dec->cpb_info.strm_data_size);
}

static inline void __apv_regs_d_dec_regs(void __iomem *base, apv_dec_regs *dec)
{
	dec->min_dpb_size.dpb_size[0] = apv_get_d_min_first_plane_dpb_size(base);
	dec->min_dpb_size.dpb_size[1] = apv_get_d_min_second_plane_dpb_size(base);
	dec->min_dpb_size.dpb_size[2] = apv_get_d_min_third_plane_dpb_size(base);
	dec->min_dpb_size.header_dpb_size[0] = apv_get_d_min_first_plane_header_dpb_size(base);
	dec->min_dpb_size.header_dpb_size[1] = apv_get_d_min_second_plane_header_dpb_size(base);
	dec->min_dpb_size.header_dpb_size[2] = apv_get_d_min_third_plane_header_dpb_size(base);

	dec->cpb_info.decoded_strm_size = apv_get_d_decoded_strm_size(base);

	dec->disp_info_0.band_idc = apv_get_d_band_idc(base);
	dec->disp_info_0.chroma_format_idc = apv_get_d_chroma_format_idc(base);
	dec->disp_info_0.bit_depth_minus8 = apv_get_d_bit_depth_minus8(base);
	dec->disp_info_0.disp_pic_level = apv_get_d_level(base);
	dec->disp_info_0.disp_pic_profile = apv_get_d_profile(base);

	dec->disp_resol.disp_frame_width = apv_get_d_display_frame_width(base);
	dec->disp_resol.disp_frame_height = apv_get_d_display_frame_height(base);

	dec->disp_status.compressor_support = apv_get_d_compressor_support(base);
}

void apv_regs_seq_d_dec_regs(void __iomem *base, apv_dec_regs *dec)
{
	__apv_regs_d_dec_regs(base, dec);
}

static inline void __apv_regs_s_enc_regs(void __iomem *base, apv_enc_regs *enc)
{
	apv_set_e_enable_strm_copy_by_fw_delay(base, enc->enc_options.strm_copy_by_fw_delay);
	if (enc->enc_options.strm_copy_by_fw_delay) {
		apv_set_e_tile0_strm_buf_addr(base, enc->tile_strm_buf_info.tile_strm_buf_addr[0]);
		apv_set_e_tile1_strm_buf_addr(base, enc->tile_strm_buf_info.tile_strm_buf_addr[1]);
		apv_set_e_tile2_strm_buf_addr(base, enc->tile_strm_buf_info.tile_strm_buf_addr[2]);
		apv_set_e_tile3_strm_buf_addr(base, enc->tile_strm_buf_info.tile_strm_buf_addr[3]);
		apv_set_e_tile_strm_buf_size(base, enc->tile_strm_buf_info.tile_strm_buf_size);
	}

	apv_set_e_cropped_frame_width(base, enc->cropped_resol.cropped_frame_width);
	apv_set_e_cropped_frame_height(base, enc->cropped_resol.cropped_frame_height);

	apv_set_e_rc_ctrl_tile_ext_qp_enable(base, enc->rc_ctrl.tile_ext_qp_enable);
	apv_set_e_rc_ctrl_rc_enable(base, enc->rc_ctrl.rc_enable);
	apv_set_e_rc_ctrl_q_matrix_enable(base, enc->rc_ctrl.q_matrix_enable);
	apv_set_e_rc_ctrl_tile_cr_qp(base, enc->rc_ctrl.tile_cr_qp);
	apv_set_e_rc_ctrl_tile_cb_qp(base, enc->rc_ctrl.tile_cb_qp);
	apv_set_e_rc_ctrl_tile_qp(base, enc->rc_ctrl.tile_qp);

	apv_set_e_frame_rate_resolution(base, enc->fps.frame_rate_resolution);
	apv_set_e_frame_delta(base, enc->fps.frame_delta);

	apv_set_e_bit_rate(base, enc->bit_rate);

	apv_set_e_scratch_buf_addr(base, enc->scratch_buf_info.addr);
	apv_set_e_scratch_buf_size(base, enc->scratch_buf_info.size);
}

void apv_regs_seq_s_enc_regs(void __iomem *base, apv_enc_regs *enc)
{
	__apv_regs_s_enc_regs(base, enc);
}

void apv_regs_seq_d_enc_regs(void __iomem *base, apv_enc_regs *enc)
{

}

void apv_regs_frame_s_com_regs(void __iomem *base, apv_com_regs *com)
{
	apv_set_h2r_cmd_cache_flush_flag(base, com->h2r_command.cache_flush_flag);

	apv_set_instance_id(base, com->instance_id);

	apv_set_timeout_value(base, com->timeout_value);

	apv_set_lossy_comp_block_size(base, com->pixel_format.lossy_comp_block_size);
	apv_set_comp_10bit_block_size(base, com->pixel_format.comp_10bit_block_size);
	apv_set_compressor_ctrl(base, com->pixel_format.compressor_ctrl);
	apv_set_pixel_format(base, com->pixel_format.pixel_format);
}

void apv_regs_frame_d_com_regs(void __iomem *base, apv_com_regs *com)
{
	__apv_regs_d_com_regs(base, com);
}

void apv_regs_frame_s_dec_regs(void __iomem *base, apv_dec_regs *dec)
{
	apv_set_d_meta_enable(base, dec->dec_option.metadata_enable);
	apv_set_d_stride_size_align(base, dec->dec_option.stride_size_align);

	apv_set_d_debug_info_dpb_clear(base, dec->debug_info.dpb_clear_enable);
	apv_set_d_debug_info_crc_ctrl(base, dec->debug_info.crc_ctrl);

	apv_set_d_first_dpb_size(base, dec->dpb_size.dpb_size[0]);
	apv_set_d_second_dpb_size(base, dec->dpb_size.dpb_size[1]);
	apv_set_d_third_dpb_size(base, dec->dpb_size.dpb_size[2]);;

	apv_set_d_first_header_dpb_size(base, dec->dpb_size.header_dpb_size[0]);
	apv_set_d_second_header_dpb_size(base, dec->dpb_size.header_dpb_size[1]);
	apv_set_d_third_header_dpb_size(base, dec->dpb_size.header_dpb_size[2]);

	apv_set_d_first_dpb_addr(base, dec->dpb_addr.dpb_addr[0]);
	apv_set_d_second_dpb_addr(base, dec->dpb_addr.dpb_addr[1]);
	apv_set_d_third_dpb_addr(base, dec->dpb_addr.dpb_addr[2]);

	apv_set_d_first_header_dpb_addr(base, dec->dpb_addr.header_dpb_addr[0]);
	apv_set_d_second_header_dpb_addr(base, dec->dpb_addr.header_dpb_addr[1]);
	apv_set_d_third_header_dpb_addr(base, dec->dpb_addr.header_dpb_addr[2]);

	apv_set_d_first_dpb_stride_addr(base, dec->dpb_stride.dpb_stride_size[0]);
	apv_set_d_second_dpb_stride_addr(base, dec->dpb_stride.dpb_stride_size[1]);;
	apv_set_d_third_dpb_stride_addr(base, dec->dpb_stride.dpb_stride_size[2]);

	apv_set_d_first_header_dpb_stride_addr(base, dec->dpb_stride.header_dpb_stride_size[0]);
	apv_set_d_second_header_dpb_stride_addr(base, dec->dpb_stride.header_dpb_stride_size[1]);
	apv_set_d_third_header_dpb_stride_addr(base, dec->dpb_stride.header_dpb_stride_size[2]);

	apv_set_d_meta_data_addr(base, dec->metadata_addr);

	apv_set_d_cpb_buffer_addr(base, dec->cpb_info.addr);
	apv_set_d_cpb_buffer_size(base, dec->cpb_info.size);
	apv_set_d_cpb_buffer_offset(base, dec->cpb_info.offset);
	apv_set_d_strm_data_size(base, dec->cpb_info.strm_data_size);
}

void apv_regs_frame_d_dec_regs(void __iomem *base, apv_dec_regs *dec)
{
	__apv_regs_d_dec_regs(base, dec);

	dec->disp_info_1.mastering_display_info_avail = apv_get_d_mastering_disp_info_avail(base);
	dec->disp_info_1.cll_info_avail = apv_get_d_content_light_level_info_avail(base);
	dec->disp_info_1.metadata_avail = apv_get_d_metadata_avail(base);
	dec->disp_info_1.hdr10_plus_avail = apv_get_d_hdr10_plus_avail(base);
	dec->disp_info_1.capture_time_distance = apv_get_d_capture_time_distance(base);
	dec->disp_info_1.num_rows = apv_get_d_num_rows(base);
	dec->disp_info_1.num_cols = apv_get_d_num_cols(base);

	if (*g_perf_measure)
		apv_perf_set_data(dec->disp_info_1.num_rows, dec->disp_info_1.num_cols,
			dec->cpb_info.strm_data_size);

	dec->disp_status.resolution_change = apv_get_d_resolution_change(base);
	dec->disp_status.crc_generated = apv_get_d_crc_generated(base);
	dec->disp_status.display_status = apv_get_d_display_status(base);

	dec->color_description.colour_desc_present_flag = apv_get_d_color_desc_present(base);
	dec->color_description.colour_primaries = apv_get_d_color_primaries(base);
	dec->color_description.transfer_characteristics = apv_get_d_transfer_characteristics(base);
	dec->color_description.matrix_coefficients = apv_get_d_matrix_coefficients(base);
	dec->color_description.full_range_flag = apv_get_d_full_range_flag(base);

	if (dec->debug_info.crc_ctrl == APV_D_DEBUG_INFO_ENABLE_CRC) {
		dec->disp_crc.luma0_crc = apv_get_d_disp_luma0_crc(base);
		dec->disp_crc.luma1_crc = apv_get_d_disp_luma1_crc(base);
		dec->disp_crc.chroma_crc = apv_get_d_disp_chroma_crc(base);
		dec->disp_crc.third_crc = apv_get_d_disp_third_crc(base);
		dec->disp_crc.luma0_header_crc = apv_get_d_disp_luma0_header_crc(base);
		dec->disp_crc.luma1_header_crc = apv_get_d_disp_luma1_header_crc(base);
		dec->disp_crc.chroma_header_crc = apv_get_d_disp_chroma_header_crc(base);
		dec->disp_crc.third_header_crc = apv_get_d_disp_third_header_crc(base);

		dec->disp_vp_dma_crc.luma_crc = apv_get_d_disp_vp_dma_luma_crc(base);
		dec->disp_vp_dma_crc.chroma0_crc = apv_get_d_disp_vp_dma_chroma0_crc(base);
		dec->disp_vp_dma_crc.chroma1_crc = apv_get_d_disp_vp_dma_chroma1_crc(base);
		dec->disp_vp_dma_crc.luma_header_crc = apv_get_d_disp_vp_dma_luma_header_crc(base);
		dec->disp_vp_dma_crc.chroma0_header_crc = apv_get_d_disp_vp_dma_chroma0_header_crc(base);
		dec->disp_vp_dma_crc.chroma1_header_crc = apv_get_d_disp_vp_dma_chroma1_header_crc(base);
	}

	if (dec->disp_info_1.cll_info_avail == APV_D_CONTENT_LIGHT_LEVEL_INFO_O) {
		dec->cont_light_level.max_content_light_level = apv_get_d_max_content_light_level(base);
		dec->cont_light_level.max_pic_avg_light_level = apv_get_d_max_pic_avg_light_level(base);
	}

	if (dec->disp_info_1.mastering_display_info_avail == APV_D_MASTERING_DISPLAY_INFO_O) {
		dec->disp_color_volume.max_disp_master_lumi = apv_get_d_max_disp_master_lumi(base);
		dec->disp_color_volume.min_disp_master_lumi = apv_get_d_min_disp_master_lumi(base);
		dec->disp_color_volume.white_point = apv_get_d_white_point(base);
		dec->disp_color_volume.display_primaries_0 = apv_get_d_disp_primaries_0(base);
		dec->disp_color_volume.display_primaries_1 = apv_get_d_disp_primaries_1(base);
		dec->disp_color_volume.display_primaries_2 = apv_get_d_disp_primaries_2(base);
	}
}

void apv_regs_frame_s_enc_regs(void __iomem *base, apv_enc_regs *enc)
{
	__apv_regs_s_enc_regs(base, enc);

	apv_set_e_color_desc_present_flag(base, enc->color_description.colour_desc_present_flag);
	apv_set_e_color_primaries(base, enc->color_description.colour_primaries);
	apv_set_e_transfer_characteristics(base, enc->color_description.transfer_characteristics);
	apv_set_e_matrix_coefficents(base, enc->color_description.matrix_coefficients);
	apv_set_e_full_range_flag(base, enc->color_description.full_range_flag);

	apv_set_e_top_offset(base, enc->frame_crop_offset.top_offset);
	apv_set_e_left_offset(base, enc->frame_crop_offset.left_offset);

	apv_set_e_band_idc(base, enc->frame_info_0.band_idc);
	apv_set_e_chroma_format_idc(base, enc->frame_info_0.chroma_format_idc);
	apv_set_e_bit_depth_minus8(base, enc->frame_info_0.bit_depth_minus8);
	apv_set_e_level(base, enc->frame_info_0.enc_level);
	apv_set_e_profile(base, enc->frame_info_0.enc_profile);

	apv_set_e_mastering_disp_info_enable(base, enc->frame_info_1.mastering_display_info_enable);
	apv_set_e_content_light_level_info_enable(base, enc->frame_info_1.cll_info_enable);
	apv_set_e_hdr10_plus_enable(base, enc->frame_info_1.hdr10_plus_enable);
	apv_set_e_enable_strm_copy_by_fw(base, enc->frame_info_1.enable_strm_copy_by_fw);
	apv_set_e_enable_tile_size_in_fh_flag(base, enc->frame_info_1.enable_tile_size_in_fh_flag);
	apv_set_e_diable_raw_format(base, enc->frame_info_1.disable_raw_format);
	apv_set_e_capture_time_distance(base, enc->frame_info_1.capture_time_distance);
	apv_set_e_num_row_tile_minus1(base, enc->frame_info_1.num_row_tile_minus1);
	apv_set_e_num_col_tile_minus1(base, enc->frame_info_1.num_col_tile_minus1);

	apv_set_e_pad_ctrl(base, enc->padding_ctrl.pad_ctrl);
	apv_set_e_cr_pad_val(base, enc->padding_ctrl.cr_pad_val);
	apv_set_e_cb_pad_val(base, enc->padding_ctrl.cb_pad_val);
	apv_set_e_luma_pad_val(base, enc->padding_ctrl.luma_pad_val);

	apv_set_e_first_plane_addr(base, enc->source_addr.src_addr[0]);
	apv_set_e_second_plane_addr(base, enc->source_addr.src_addr[1]);
	apv_set_e_third_plane_addr(base, enc->source_addr.src_addr[2]);

	apv_set_e_first_plane_header_addr(base, enc->source_addr.src_header_addr[0]);
	apv_set_e_second_plane_header_addr(base, enc->source_addr.src_header_addr[1]);
	apv_set_e_third_plane_header_addr(base, enc->source_addr.src_header_addr[2]);

	apv_set_e_first_plane_stride(base, enc->source_stride_size.stride_size[0]);
	apv_set_e_second_plane_stride(base, enc->source_stride_size.stride_size[1]);
	apv_set_e_third_plane_stride(base, enc->source_stride_size.stride_size[2]);

	apv_set_e_first_plane_header_stride(base, enc->source_stride_size.header_stride_size[0]);
	apv_set_e_second_plane_header_stride(base, enc->source_stride_size.header_stride_size[1]);
	apv_set_e_third_plane_header_stride(base, enc->source_stride_size.header_stride_size[2]);

	apv_set_e_tile_qp_buffer_addr(base, enc->tile_ext_qp_buffer_addr);
	apv_set_e_q_matrix_buffer_addr(base, enc->q_matrix_buffer_addr);

	apv_set_e_strm_buffer_addr(base, enc->strm_buf_info.buf_addr);
	apv_set_e_strm_buffer_size(base, enc->strm_buf_info.buf_size);

	apv_set_e_tile0_strm_buf_addr(base, enc->tile_strm_buf_info.tile_strm_buf_addr[0]);
	apv_set_e_tile1_strm_buf_addr(base, enc->tile_strm_buf_info.tile_strm_buf_addr[1]);
	apv_set_e_tile2_strm_buf_addr(base, enc->tile_strm_buf_info.tile_strm_buf_addr[2]);
	apv_set_e_tile3_strm_buf_addr(base, enc->tile_strm_buf_info.tile_strm_buf_addr[3]);
	apv_set_e_tile_strm_buf_size(base, enc->tile_strm_buf_info.tile_strm_buf_size);
	apv_set_e_tile_strm_size_info_addr(base, enc->tile_strm_buf_info.tile_strm_size_info_addr);

	if (enc->frame_info_1.cll_info_enable == APV_E_CONTENT_LIGHT_LEVEL_INFO_O) {
		apv_set_e_max_content_light_level(base, enc->cont_light_level.max_content_light_level);
		apv_set_e_max_pic_avg_light_level(base, enc->cont_light_level.max_pic_avg_light_level);
	}

	if (enc->frame_info_1.mastering_display_info_enable == APV_E_MASTERING_DISPLAY_INFO_O) {
		apv_set_e_max_disp_master_luminance(base, enc->disp_color_volume.max_disp_master_lumi);
		apv_set_e_min_disp_master_luminance(base, enc->disp_color_volume.min_disp_master_lumi);
		apv_set_e_white_point(base, enc->disp_color_volume.white_point);
		apv_set_e_display_primaries_0(base, enc->disp_color_volume.display_primaries_0);
		apv_set_e_display_primaries_1(base, enc->disp_color_volume.display_primaries_1);
		apv_set_e_display_primaries_2(base, enc->disp_color_volume.display_primaries_2);
	}

	if (enc->frame_info_1.hdr10_plus_enable == APV_E_HDR10_PLUS_ENABLE_O) {
		apv_set_e_T35_tpoc_upper(base, enc->st_2094_40_0_1.T35_tpoc_upper);
		apv_set_e_T35_tpc(base, enc->st_2094_40_0_1.T35_tpc);
		apv_set_e_T35_country_code(base, enc->st_2094_40_0_1.T35_country_code);
		apv_set_e_num_windows(base, enc->st_2094_40_0_1.num_windows);
		apv_set_e_application_version(base, enc->st_2094_40_0_1.application_version);
		apv_set_e_application_identifier(base, enc->st_2094_40_0_1.application_identifier);
		apv_set_e_T35_tpoc_lower(base, enc->st_2094_40_0_1.T35_tpoc_lower);

		apv_set_e_targeted_sdapl_flag(base, enc->st_2094_40_2.targeted_sdapl_flag);
		apv_set_e_targeted_sdml(base, enc->st_2094_40_2.targeted_sdml);

		apv_set_e_maxscl_0_0(base, enc->st_2094_40_3_5.maxscl_0[0]);
		apv_set_e_maxscl_0_1(base, enc->st_2094_40_3_5.maxscl_0[1]);
		apv_set_e_maxscl_0_2(base, enc->st_2094_40_3_5.maxscl_0[2]);

		apv_set_e_num_dist_maxrgb_p_tiles_0(base, enc->st_2094_40_6.num_dist_maxrgb_p_tiles_0);
		apv_set_e_avg_maxrgb_0(base, enc->st_2094_40_6.average_maxrgb_0);

		apv_set_e_dist_maxrgb_p_tiles_0_0(base, enc->dist_maxrgb_percent.p_tiles_0[0]);
		apv_set_e_dist_maxrgb_p_tages_0_0(base, enc->dist_maxrgb_percent.p_tages_0[0]);
		apv_set_e_dist_maxrgb_p_tiles_0_1(base, enc->dist_maxrgb_percent.p_tiles_0[1]);
		apv_set_e_dist_maxrgb_p_tages_0_1(base, enc->dist_maxrgb_percent.p_tages_0[1]);
		apv_set_e_dist_maxrgb_p_tiles_0_2(base, enc->dist_maxrgb_percent.p_tiles_0[2]);
		apv_set_e_dist_maxrgb_p_tages_0_2(base, enc->dist_maxrgb_percent.p_tages_0[2]);
		apv_set_e_dist_maxrgb_p_tiles_0_3(base, enc->dist_maxrgb_percent.p_tiles_0[3]);
		apv_set_e_dist_maxrgb_p_tages_0_3(base, enc->dist_maxrgb_percent.p_tages_0[3]);
		apv_set_e_dist_maxrgb_p_tiles_0_4(base, enc->dist_maxrgb_percent.p_tiles_0[4]);
		apv_set_e_dist_maxrgb_p_tages_0_4(base, enc->dist_maxrgb_percent.p_tages_0[4]);
		apv_set_e_dist_maxrgb_p_tiles_0_5(base, enc->dist_maxrgb_percent.p_tiles_0[5]);
		apv_set_e_dist_maxrgb_p_tages_0_5(base, enc->dist_maxrgb_percent.p_tages_0[5]);
		apv_set_e_dist_maxrgb_p_tiles_0_6(base, enc->dist_maxrgb_percent.p_tiles_0[6]);
		apv_set_e_dist_maxrgb_p_tages_0_6(base, enc->dist_maxrgb_percent.p_tages_0[6]);
		apv_set_e_dist_maxrgb_p_tiles_0_7(base, enc->dist_maxrgb_percent.p_tiles_0[7]);
		apv_set_e_dist_maxrgb_p_tages_0_7(base, enc->dist_maxrgb_percent.p_tages_0[7]);
		apv_set_e_dist_maxrgb_p_tiles_0_8(base, enc->dist_maxrgb_percent.p_tiles_0[8]);
		apv_set_e_dist_maxrgb_p_tages_0_8(base, enc->dist_maxrgb_percent.p_tages_0[8]);
		apv_set_e_dist_maxrgb_p_tiles_0_9(base, enc->dist_maxrgb_percent.p_tiles_0[9]);
		apv_set_e_dist_maxrgb_p_tages_0_9(base, enc->dist_maxrgb_percent.p_tages_0[9]);
		apv_set_e_dist_maxrgb_p_tiles_0_10(base, enc->dist_maxrgb_percent.p_tiles_0[10]);
		apv_set_e_dist_maxrgb_p_tages_0_10(base, enc->dist_maxrgb_percent.p_tages_0[10]);
		apv_set_e_dist_maxrgb_p_tiles_0_11(base, enc->dist_maxrgb_percent.p_tiles_0[11]);
		apv_set_e_dist_maxrgb_p_tages_0_11(base, enc->dist_maxrgb_percent.p_tages_0[11]);
		apv_set_e_dist_maxrgb_p_tiles_0_12(base, enc->dist_maxrgb_percent.p_tiles_0[12]);
		apv_set_e_dist_maxrgb_p_tages_0_12(base, enc->dist_maxrgb_percent.p_tages_0[12]);
		apv_set_e_dist_maxrgb_p_tiles_0_13(base, enc->dist_maxrgb_percent.p_tiles_0[13]);
		apv_set_e_dist_maxrgb_p_tages_0_13(base, enc->dist_maxrgb_percent.p_tages_0[13]);
		apv_set_e_dist_maxrgb_p_tiles_0_14(base, enc->dist_maxrgb_percent.p_tiles_0[14]);
		apv_set_e_dist_maxrgb_p_tages_0_14(base, enc->dist_maxrgb_percent.p_tages_0[14]);

		apv_set_e_tone_mapping_flag_0(base, enc->st_2094_40_22.tone_mapping_flag_0);
		apv_set_e_mastering_dapl_flag(base, enc->st_2094_40_22.mastering_dapl_flag);
		apv_set_e_fraction_bright_pixels_0(base, enc->st_2094_40_22.fraction_bright_pixels_0);

		apv_set_e_num_bezier_curve_anchors_0(base, enc->st_2094_40_23.num_bezier_curve_anchors_0);
		apv_set_e_knee_point_y_0(base, enc->st_2094_40_23.knee_point_y_0);
		apv_set_e_knee_point_x_0(base, enc->st_2094_40_23.knee_point_x_0);

		apv_set_e_bezier_curve_anchors_0_0(base, enc->bezier_curve_anchors.bca_0[0]);
		apv_set_e_bezier_curve_anchors_0_1(base, enc->bezier_curve_anchors.bca_0[1]);
		apv_set_e_bezier_curve_anchors_0_2(base, enc->bezier_curve_anchors.bca_0[2]);
		apv_set_e_bezier_curve_anchors_0_3(base, enc->bezier_curve_anchors.bca_0[3]);
		apv_set_e_bezier_curve_anchors_0_4(base, enc->bezier_curve_anchors.bca_0[4]);
		apv_set_e_bezier_curve_anchors_0_5(base, enc->bezier_curve_anchors.bca_0[5]);
		apv_set_e_bezier_curve_anchors_0_6(base, enc->bezier_curve_anchors.bca_0[6]);
		apv_set_e_bezier_curve_anchors_0_7(base, enc->bezier_curve_anchors.bca_0[7]);
		apv_set_e_bezier_curve_anchors_0_8(base, enc->bezier_curve_anchors.bca_0[8]);
		apv_set_e_bezier_curve_anchors_0_9(base, enc->bezier_curve_anchors.bca_0[9]);
		apv_set_e_bezier_curve_anchors_0_10(base, enc->bezier_curve_anchors.bca_0[10]);
		apv_set_e_bezier_curve_anchors_0_11(base, enc->bezier_curve_anchors.bca_0[11]);
		apv_set_e_bezier_curve_anchors_0_12(base, enc->bezier_curve_anchors.bca_0[12]);
		apv_set_e_bezier_curve_anchors_0_13(base, enc->bezier_curve_anchors.bca_0[13]);
		apv_set_e_bezier_curve_anchors_0_14(base, enc->bezier_curve_anchors.bca_0[14]);

		apv_set_e_color_saturation_weight_0(base, enc->st_2094_40_29.color_saturation_weight_0);
		apv_set_e_color_sm_flag_0(base, enc->st_2094_40_29.color_sm_flag_0);
	}
}

void apv_regs_frame_d_enc_regs(void __iomem *base, apv_enc_regs *enc)
{
	enc->strm_buf_info.strm_size = apv_get_e_strm_size(base);

	if (*g_perf_measure) {
		if (enc->frame_info_1.enable_strm_copy_by_fw == APV_E_ENABLE_STRM_COPY_BY_FW) {
			apv_perf_set_data(enc->frame_info_1.num_row_tile_minus1 + 1,
				enc->frame_info_1.num_col_tile_minus1 + 1, enc->strm_buf_info.strm_size);
		} else {
			apv_perf_set_tiles(enc->frame_info_1.num_row_tile_minus1 + 1,
				enc->frame_info_1.num_col_tile_minus1 + 1);
		}
	}

	enc->average_frame_qp = apv_get_e_avg_frmae_qp(base);
}

void apv_save_enc_regression_result(void __iomem *base, apv_regression *regression)
{
	regression->val[regression->cnt++] = apv_get_e_tile_qp_y(base);
	regression->val[regression->cnt++] = apv_get_e_tile_qp_cb(base);
	regression->val[regression->cnt++] = apv_get_e_tile_qp_cr(base);
	regression->val[regression->cnt++] = APV_DEADC0DE_VAL;
}


#define APV_SFR_AREA_COUNT	22

void apv_dump_sfr(void __iomem *base)
{
	int i;
	int addr[APV_SFR_AREA_COUNT][2] = {
		{ 0x0, 0x80 },
		{ 0xF000, 0x700 },
		{ 0x1000, 0x200 },
		{ 0x5000, 0x80 },
		{ 0x2000, 0x110 },
		{ 0x6000, 0x110 },
		{ 0x3000, 0x80 },
		{ 0x7000, 0x80 },
		{ 0x9000, 0x7C },
		{ 0x9800, 0x7C },
		{ 0x4000, 0x50 },
		{ 0x8000, 0x50 },
		{ 0x0800, 0x210 },
		{ 0x8800, 0x3C },
		{ 0xB400, 0x5C },
		{ 0xC000, 0x19C },
		{ 0xC400, 0x19C },
		{ 0xC800, 0x19C },
		{ 0xD400, 0x1DC },
		{ 0xE000, 0x1A0 },
		{ 0xE400, 0x1A0 },
		{ 0xE800, 0x1A0 },
	};

	pr_err("-----------dumping APV registers (SFR base = %#lx)\n", (uintptr_t)base);

	for (i = 0; i < APV_SFR_AREA_COUNT; i++) {
		printk("[%04X .. %04X]\n", addr[i][0], addr[i][0] + addr[i][1]);
		print_hex_dump(KERN_ERR, "", DUMP_PREFIX_OFFSET, 32, 4, base + addr[i][0], addr[i][1], false);
		printk("...\n");
	}
}

void __apv_dump_trace(void)
{
	int i, cnt, trace_cnt;
	int trace_count_print = APV_TRACE_COUNT_PRINT;

	pr_err("-----------dumping APV trace info\n");

	trace_cnt = atomic_read(&g_trace->trace_ref);
	for (i = trace_count_print - 1; i >= 0; i--) {
		cnt = ((trace_cnt + APV_TRACE_COUNT_MAX) - i) % APV_TRACE_COUNT_MAX;
		if (g_trace->trace_data[cnt].time == 0)
			continue;
		pr_err("APV trace[%d]: time=%llu, str=%s", cnt,
				g_trace->trace_data[cnt].time, g_trace->trace_data[cnt].str);
	}
}

void __apv_dump_info(void __iomem *base)
{
	__apv_dump_trace();
	apv_dump_sfr(base);
}

void apv_dump_info_n_stop_always(void __iomem *base, const char *fmt)
{
	__apv_dump_info(base);
	dbg_snapshot_expire_watchdog_with_msg(fmt);
	BUG();
}

void apv_dump_info_n_stop_debug_mode(void __iomem *base, int debug_mode, const char *fmt)
{
	__apv_dump_info(base);
	if (debug_mode) {
		dbg_snapshot_expire_watchdog_with_msg(fmt);
		BUG();
	}
}

void apv_regs_get_sysmmu_info(void __iomem *base, apv_sysmmu_regs *sys, int data)
{
	if (!base) {
		pr_err("there is no sysmmu base mapping\n");
		return;
	}

	sys->fault_status = apv_get_s_fault_status(base, data);
	sys->fault_axid = apv_get_s_axid(base, data);
	sys->fault_info2.pmmu_id = apv_get_s_pmmu_id(base, data);
	sys->fault_info2.master_id = apv_get_s_master_id(base, data);
	sys->fault_info2.stream_id = apv_get_s_stream_id(base, data);
}

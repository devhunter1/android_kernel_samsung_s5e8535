/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/hal/apv_regs_access.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_REGS_ACCESS_H
#define __APV_REGS_ACCESS_H __FILE__

#include <asm/io.h>

#include "apv_regs.h"

#define APV_READL(base, offset)			readl((base) + (offset))
#define APV_WRITEL(base, data, offset)		writel((data), ((base) + (offset)))

#define APV_MMU_READL(base, offset)		readl((base) + (offset))

#define apv_get_value(val, mask, shift)	(((val) >> (shift)) & (mask))
#define apv_get_clear_set_value(val, mask, shift, value)	\
	do {							\
		val &= ~(mask << shift);			\
		val |= ((value & mask) << shift);			\
	} while (0)

static inline unsigned int apv_get_reg(void __iomem *base, unsigned int offset, unsigned int mask, unsigned int shift)
{
	unsigned int ret = apv_get_value(APV_READL(base, offset), mask, shift);
	return ret;
}

static inline void apv_set_reg(void __iomem *base, unsigned int offset, unsigned int mask, unsigned int shift, int value)
{
	unsigned int reg = APV_READL(base, offset);
	apv_get_clear_set_value(reg, mask, shift, value);
	APV_WRITEL(base, reg, offset);
}


/*
 * Gets/Sets for SYSMMU Registers
 */

/* RO, 0x8060 + (n * 0x1000): MMU_FAULT_STATUS */
#define apv_get_s_fault_status(base, data) APV_READL(base, APV_S_FAULT_STATUS + (data * 0x1000))
/* RO, 0x8078 + (n * 0x1000): MMU_FAULT_INFO1_VM */
#define apv_get_s_axid(base, data) \
	apv_get_reg(base, APV_S_FAULT_INFO1, APV_S_AXID_MASK, APV_S_AXID_SHIFT)
/* RO, 0x807C + (n * 0x1000): MMU_FAULT_INFO2_VM */
#define apv_get_s_pmmu_id(base, data) \
	apv_get_reg(base, APV_S_FAULT_INFO2 + (data * 0x1000), APV_S_PMMU_ID_MASK, APV_S_PMMU_ID_SHIFT)
#define apv_get_s_master_id(base, data) \
	apv_get_reg(base, APV_S_FAULT_INFO2 + (data * 0x1000), APV_S_MATER_ID_MASK, APV_S_MASTER_ID_MASK)
#define apv_get_s_stream_id(base, data) \
	apv_get_reg(base, APV_S_FAULT_INFO2 + (data * 0x1000), APV_S_STREAM_ID_MASK, APV_S_STREAM_D_SHIFT)


/*
 * Gets/Sets for DRM Registers
 */

/* WO, 0x0000: FW0_BASE_ADDR */
#define apv_set_fw0_base_addr(base, value) (APV_WRITEL(base, value, APV_FW0_BASE_ADDR))

/* WO, 0x1000: FW1_BASE_ADDR */
#define apv_set_fw1_base_addr(base, value) (APV_WRITEL(base, value, APV_FW1_BASE_ADDR))

/* WO, 0xF000: FW_SFR_SECURITY */
#define apv_set_fw_sfr_security(base, value) \
	apv_set_reg(base, APV_FW_SFR_SECURITY, APV_FW_SFR_SECURITY_MASK, APV_FW_SFR_SECURITY_SHIFT, value)

/* WO, 0xF004: FW_SEL */
#define apv_set_fw_sel(base, value) \
	apv_set_reg(base, APV_FW_SEL, APV_FW_SEL_MASK, APV_FW_SEL_SHIFT, value)


/*
 * Gets/Sets for Codec Common Registers
 */

/* WO, 0x0000: RISC_ON */
#define apv_set_risc_on(base, value) \
	apv_set_reg(base, APV_RISC_ON, APV_RISC_ON_MASK, APV_RISC_ON_SHIFT, value)

/* RW, 0x003C: RISC2HOST_INT */
#define apv_get_r2h_int(base) \
	apv_get_reg(base, APV_RISC2HOST_INT, APV_R2H_INT_MASK, APV_R2H_INT_SHIFT)

#define apv_set_r2h_int(base, value) \
	apv_set_reg(base, APV_RISC2HOST_INT, APV_R2H_INT_MASK, APV_R2H_INT_SHIFT, value)

/* WO, 0x0044: HOST2RISC_INT */
#define apv_set_h2r_int(base, value) \
	apv_set_reg(base, APV_HOST2RISC_INT, APV_H2R_INT_MASK, APV_H2R_INT_SHIFT, value)

/* RO, 0x0818: APV_BUS_STATUS */
#define apv_get_write_pending_status(base) \
	apv_get_reg(base, APV_BUS_STATUS, APV_BUS_STATUS_W_PENDING_MASK, APV_BUS_STATUS_W_PENDING_SHIFT)
#define apv_get_read_pending_status(base) \
	apv_get_reg(base, APV_BUS_STATUS, APV_BUS_STATUS_R_PENDING_MASK, APV_BUS_STATUS_R_PENDING_SHIFT)
#define apv_get_bus_pending_status(base) \
	apv_get_reg(base, APV_BUS_STATUS, APV_BUS_STATUS_RW_PENDING_MASK, APV_BUS_STATUS_RW_PENDING_SHIFT)

/* WO, 0x0920: APV_CLOCK_OFF */
#define apv_set_apv_clock_off(base, value) \
	apv_set_reg(base, APV_CLOCK_OFF, APV_CLOCK_OFF_MASK, APV_CLOCK_OFF_SHIFT, value)

/* WO, 0x1070: APV_RESET */
#define apv_set_apv_reset(base, value) \
	apv_set_reg(base, APV_RESET, APV_RESET_MASK, APV_RESET_SHIFT, value)

/* RW, 0x1100: HOST2RISC_CMD */
#define apv_get_h2r_cmd_enc_dec(base) \
	apv_get_reg(base, APV_HOST2RISC_COMMAND, APV_ENCODER_OR_DECODER_MASK, APV_ENCODER_OR_DECODER_SHIFT)
#define apv_get_h2r_cmd_cache_flush_flag(base) \
	apv_get_reg(base, APV_HOST2RISC_COMMAND,APV_CACHE_FLUSH_FLAG_MASK, APV_CACHE_FLUSH_FLAG_SHIFT)
#define apv_get_h2r_cmd(base) \
	apv_get_reg(base, APV_HOST2RISC_COMMAND, APV_HOST2RISC_COMMAND_MASK, APV_HOST2RISC_COMMAND_SHIFT)

#define apv_set_h2r_cmd_enc_dec(base, value) \
	apv_set_reg(base, APV_HOST2RISC_COMMAND, APV_ENCODER_OR_DECODER_MASK, APV_ENCODER_OR_DECODER_SHIFT, value)
#define apv_set_h2r_cmd_cache_flush_flag(base, value) \
	apv_set_reg(base, APV_HOST2RISC_COMMAND, APV_CACHE_FLUSH_FLAG_MASK, APV_CACHE_FLUSH_FLAG_SHIFT, value)
#define apv_set_h2r_cmd(base, value) \
	apv_set_reg(base, APV_HOST2RISC_COMMAND, APV_HOST2RISC_COMMAND_MASK, APV_HOST2RISC_COMMAND_SHIFT, value)

/* RW, 0x1104: RISC2HOST_COMMAND */
#define apv_get_r2h_cmd(base) \
	apv_get_reg(base, APV_RISC2HOST_COMMAND, APV_RISC2HOST_COMMAND_MASK, APV_RISC2HOST_COMMAND_SHIFT)

#define apv_set_r2h_cmd(base, value) \
	apv_set_reg(base, APV_RISC2HOST_COMMAND, APV_RISC2HOST_COMMAND_MASK, APV_RISC2HOST_COMMAND_SHIFT, value)

/* RO, 0xF000: FIRMWARE_VERSION */
#define apv_get_fw_ver_year(base) \
	(apv_get_reg(base, APV_FIRMWARE_VERSION, APV_FW_VER_DIGIT_MASK, APV_FW_VER_YEAR_SHFT_U) * 10	\
	+ apv_get_reg(base, APV_FIRMWARE_VERSION, APV_FW_VER_DIGIT_MASK, APV_FW_VER_YEAR_SHFT_L))
#define apv_get_fw_ver_month(base) \
	(apv_get_reg(base, APV_FIRMWARE_VERSION, APV_FW_VER_DIGIT_MASK, APV_FW_VER_MONTH_SHFT_U) * 10	\
	+ apv_get_reg(base, APV_FIRMWARE_VERSION, APV_FW_VER_DIGIT_MASK, APV_FW_VER_MONTH_SHFT_L))
#define apv_get_fw_ver_day(base) \
	(apv_get_reg(base, APV_FIRMWARE_VERSION, APV_FW_VER_DIGIT_MASK, APV_FW_VER_DAY_SHFT_U) * 10	\
	+ apv_get_reg(base, APV_FIRMWARE_VERSION, APV_FW_VER_DIGIT_MASK, APV_FW_VER_DAY_SHFT_L))

/* WO, 0xF004: CONTEXT_MEM_ADDR */
#define apv_set_context_mem_addr(base, value) (APV_WRITEL(base, value, APV_CONTEXT_MEM_ADDR))

/* WO, 0xF008: CONTEXT_MEM_SIZE */
#define apv_set_context_mem_size(base, value) (APV_WRITEL(base, value, APV_CONTEXT_MEM_SIZE))

/* WO, 0xF00C: INSTANCE_ID */
#define apv_set_instance_id(base, value) \
	apv_set_reg(base, APV_INSTANCE_ID, APV_INSTANCE_ID_MASK, APV_INSTANCE_ID_SHFT, value)

/* WO, 0xF010: APV_TIMEOUT_VALUE */
#define apv_set_timeout_value(base, value) (APV_WRITEL(base, value, APV_TIMEOUT_VALUE))

/* WO, 0xF014: PIXEL_FORMAT */
#define apv_set_lossy_comp_block_size(base, value) \
		apv_set_reg(base, APV_PIXEL_FORMAT, APV_LOSSY_COMP_BLOCK_SIZE_MASK, APV_LOSSY_COMP_BLOCK_SIZE_SHFT, value)
#define apv_set_comp_10bit_block_size(base, value) \
	apv_set_reg(base, APV_PIXEL_FORMAT,	APV_COMP_10BIT_BLK_SIZE_MASK, APV_COMP_10BIT_BLK_SIZE_SHFT, value)
#define apv_set_compressor_ctrl(base, value) \
	apv_set_reg(base, APV_PIXEL_FORMAT, APV_COMPRESSOR_CTRL_MASK, APV_COMPRESSOR_CTRL_SHFT, value)
#define apv_set_pixel_format(base, value) \
	apv_set_reg(base, APV_PIXEL_FORMAT, APV_PIXEL_FORMAT_MASK, APV_PIXEL_FORMAT_SHFT, value)

/* RO, 0xF02C: APV_VERSION */
#define apv_get_apv_version(base) \
	apv_get_reg(base, APV_VERSION, APV_VERSION_MASK, APV_VERSION_SHFT)

/* RO, 0xF030: RET_INSTANCE_ID */
#define apv_get_ret_instance_id(base) \
	apv_get_reg(base, APV_RET_INSTANCE_ID, APV_RET_INSTANCE_ID_MASK, APV_RET_INSTANCE_ID_SHFT)

/* RO, 0xF034: ERROR_CODE */
#define apv_get_error_status(base) \
	apv_get_reg(base, APV_ERROR_CODE, APV_ERROR_STATUS_MASK, APV_ERROR_STATUS_SHFT)

/* RO, 0xF038: HW_CYCLE */
#define apv_get_hw_cycle(base) (APV_READL(base, APV_HW_CYCLE))

/* RO, 0xF03C: PROCESSING_CYCLE */
#define apv_get_processing_cycle(base) (APV_READL(base, APV_PROCESSING_CYCLE))


/*
 * Gets/Sets for Decoder Registers details
 */

/* WO, 0xF040: D_DECODER_OPTIONS */
#define apv_set_d_meta_enable(base, value) \
	apv_set_reg(base, APV_D_DECODER_OPTIONS, APV_D_METADATA_ENABLE_MASK, APV_D_METADATA_ENABLE_SHFT, value)
#define apv_set_d_stride_size_align(base, value) \
	apv_set_reg(base, APV_D_DECODER_OPTIONS, APV_D_STRIDE_SIZE_ALIGN_MASK, APV_D_STRIDE_SIZE_ALIGN_SHFT, value)

/* RO, 0xF044: D_MIN_FIRST_PLANE_DPB_SIZE */
#define apv_get_d_min_first_plane_dpb_size(base) (APV_READL(base, APV_D_MIN_FIRST_PLANE_DPB_SIZE))

/* RO, 0xF048: D_MIN_SECOND_PLANE_DPB_SIZE */
#define apv_get_d_min_second_plane_dpb_size(base) (APV_READL(base, APV_D_MIN_SECOND_PLANE_DPB_SIZE))

/* RO, 0xF04C: D_MIN_THIRD_PLANE_DPB_SIZE */
#define apv_get_d_min_third_plane_dpb_size(base) (APV_READL(base, APV_D_MIN_THIRD_PLANE_DPB_SIZE))

/* RO, 0xF050: D_MIN_FIRST_PLANE_HEADER_DPB_SIZE */
#define apv_get_d_min_first_plane_header_dpb_size(base) (APV_READL(base, APV_D_MIN_FIRST_PLANE_HEADER_DPB_SIZE))

/* RO, 0xF054: D_MIN_SECOND_PLANE_HEADER_DPB_SIZE */
#define apv_get_d_min_second_plane_header_dpb_size(base) (APV_READL(base, APV_D_MIN_SECOND_PLANE_HEADER_DPB_SIZE))

/* RO, 0xF058: D_MIN_THIRD_PLANE_HEADER_DPB_SIZE */
#define apv_get_d_min_third_plane_header_dpb_size(base) (APV_READL(base, APV_D_MIN_THIRD_PLANE_HEADER_DPB_SIZE))

/* WO, 0xF060: D_DEBUG_INFO */
#define apv_set_d_debug_info_dpb_clear(base, value) \
	apv_set_reg(base, APV_D_DEBUG_INFO, APV_D_DPB_CLEAR_ENABLE_MASK, APV_D_DPB_CLEAR_ENABLE_SHFT, value)
#define apv_set_d_debug_info_crc_ctrl(base, value) \
	apv_set_reg(base, APV_D_DEBUG_INFO, APV_D_CRC_CTRL_MASK, APV_D_CRC_CTRL_SHFT, value)

/* WO, 0xF064: D_FIRST_PLANE_DPB_SIZE */
#define apv_set_d_first_dpb_size(base, value) (APV_WRITEL(base, value, APV_D_FIRST_PLANE_DPB_SIZE))

/* WO, 0xF068: D_SECOND_PLANE_DPB_SIZE */
#define apv_set_d_second_dpb_size(base, value) (APV_WRITEL(base, value, APV_D_SECOND_PLANE_DPB_SIZE))

/* WO, 0xF06C: D_THIRD_PLANE_DPB_SIZE */
#define apv_set_d_third_dpb_size(base, value) (APV_WRITEL(base, value, APV_D_THIRD_PLANE_DPB_SIZE))

/* WO, 0xF070: D_FIRST_PLANE_HEADER_DPB_SIZE */
#define apv_set_d_first_header_dpb_size(base, value) (APV_WRITEL(base, value, APV_D_FIRST_PLANE_HEADER_DPB_SIZE))

/* WO, 0xF074: D_SECOND_PLANE_HEADER_DPB_SIZE */
#define apv_set_d_second_header_dpb_size(base, value) (APV_WRITEL(base, value, APV_D_SECOND_PLANE_HEADER_DPB_SIZE))

/* WO, 0xF078: D_THIRD_PLANE_HEADER_DPB_SIZE */
#define apv_set_d_third_header_dpb_size(base, value) (APV_WRITEL(base, value, APV_D_THIRD_PLANE_HEADER_DPB_SIZE))

/* WO, 0xF07C: D_FIRST_PLANE_DPB_ADDR */
#define apv_set_d_first_dpb_addr(base, value) (APV_WRITEL(base, value, APV_D_FIRST_PLANE_DPB_ADDR))

/* WO, 0xF080: D_SECOND_PLANE_DPB_ADDR */
#define apv_set_d_second_dpb_addr(base, value) (APV_WRITEL(base, value, APV_D_SECOND_PLANE_DPB_ADDR))

/* WO, 0xF084: D_THIRD_PLANE_DPB_ADDR */
#define apv_set_d_third_dpb_addr(base, value) (APV_WRITEL(base, value, APV_D_THIRD_PLANE_DPB_ADDR))

/* WO, 0xF088: D_FIRST_PLANE_HEADER_DPB_ADDR */
#define apv_set_d_first_header_dpb_addr(base, value) (APV_WRITEL(base, value, APV_D_FIRST_PLANE_HEADER_DPB_ADDR))

/* WO, 0xF08C: D_SECOND_PLANE_HEADER_DPB_ADDR */
#define apv_set_d_second_header_dpb_addr(base, value) (APV_WRITEL(base, value, APV_D_SECOND_PLANE_HEADER_DPB_ADDR))

/* WO, 0xF090: D_THIRD_PLANE_HEADER_DPB_ADDR */
#define apv_set_d_third_header_dpb_addr(base, value) (APV_WRITEL(base, value, APV_D_THIRD_PLANE_HEADER_DPB_ADDR))

/* WO, 0xF094: D_FIRST_PLANE_DPB_STRIDE_SIZE */
#define apv_set_d_first_dpb_stride_addr(base, value) (APV_WRITEL(base, value, APV_D_FIRST_PLANE_DPB_STRIDE_SIZE))

/* WO, 0xF098: D_SECOND_PLANE_DPB_STRIDE_SIZE */
#define apv_set_d_second_dpb_stride_addr(base, value) (APV_WRITEL(base, value, APV_D_SECOND_PLANE_DPB_STRIDE_SIZE))

/* WO, 0xF09C: D_THIRD_PLANE_DPB_STRIDE_SIZE */
#define apv_set_d_third_dpb_stride_addr(base, value) (APV_WRITEL(base, value, APV_D_THIRD_PLANE_DPB_STRIDE_SIZE))

/* WO, 0xF0A0: D_FIRST_PLANE_HEADER_DPB_STRIDE_SIZE */
#define apv_set_d_first_header_dpb_stride_addr(base, value) (APV_WRITEL(base, value, APV_D_FIRST_PLANE_HEADER_DPB_STRIDE_SIZE))

/* WO, 0xF0A4: D_SECOND_PLANE_HEADER_DPB_STRIDE_SIZE */
#define apv_set_d_second_header_dpb_stride_addr(base, value) (APV_WRITEL(base, value, APV_D_SECOND_PLANE_HEADER_DPB_STRIDE_SIZE))

/* WO, 0xF0A8: D_THIRD_PLANE_HEADER_DPB_STRIDE_SIZE */
#define apv_set_d_third_header_dpb_stride_addr(base, value) (APV_WRITEL(base, value, APV_D_THIRD_PLANE_HEADER_DPB_STRIDE_SIZE))

/* WO, 0xF0AC: D_METADATA_ADDR */
#define apv_set_d_meta_data_addr(base, value) (APV_WRITEL(base, value, APV_D_METADATA_ADDR))

/* WO, 0xF0B0: D_CPB_BUFFER_ADDR */
#define apv_set_d_cpb_buffer_addr(base, value) (APV_WRITEL(base, value, APV_D_CPB_BUFFER_ADDR))

/* WO, 0xF0B4: D_CPB_BUFFER_SIZE */
#define apv_set_d_cpb_buffer_size(base, value) (APV_WRITEL(base, value, APV_D_CPB_BUFFER_SIZE))

/* WO, 0xF0B8: D_CPB_BUFFER_OFFSET */
#define apv_set_d_cpb_buffer_offset(base, value) (APV_WRITEL(base, value, APV_D_CPB_BUFFER_OFFSET))

/* WO, 0xF0BC: D_STREAM_DATA_SIZE */
#define apv_set_d_strm_data_size(base, value) (APV_WRITEL(base, value, APV_D_STREAM_DATA_SIZE))

/* RO, 0xF0C0: D_DECODED_STREAM_SIZE */
#define apv_get_d_decoded_strm_size(base) (APV_READL(base, APV_D_DECODED_STREAM_SIZE))

/* RO, 0xF0C4: D_DISPLAY_INFO_0 */
#define apv_get_d_band_idc(base) \
	apv_get_reg(base, APV_D_DISPLAY_INFO_0, APV_D_BAND_IDC_MASK, APV_D_BAND_IDC_SHFT)
#define apv_get_d_chroma_format_idc(base) \
	apv_get_reg(base, APV_D_DISPLAY_INFO_0, APV_D_CHROMA_FORMAT_IDC_MASK, APV_D_CHROMA_FORMAT_IDC_SHFT)
#define apv_get_d_bit_depth_minus8(base) \
	apv_get_reg(base, APV_D_DISPLAY_INFO_0, APV_D_BIT_DEPTH_MINUS8_MASK, APV_D_BIT_DEPTH_MINUS8_SHFT)
#define apv_get_d_level(base) \
	apv_get_reg(base, APV_D_DISPLAY_INFO_0, APV_D_DISP_PIC_LEVEL_MASK, APV_D_DISP_PIC_LEVEL_SHFT)
#define apv_get_d_profile(base) \
	apv_get_reg(base, APV_D_DISPLAY_INFO_0, APV_D_DISP_PIC_PROFILE_MASK, APV_D_DISP_PIC_PROFILE_SHFT)

/* RO, 0xF0C8: D_DISPLAY_INFO_1 */
#define apv_get_d_mastering_disp_info_avail(base) \
	apv_get_reg(base, APV_D_DISPLAY_INFO_1, APV_D_MASTERING_DISPLAY_INFO_AVAIL_MASK, APV_D_MASTERING_DISPLAY_INFO_AVAIL_SHFT)
#define apv_get_d_content_light_level_info_avail(base) \
	apv_get_reg(base, APV_D_DISPLAY_INFO_1, APV_D_CONTENT_LIGHT_LEVEL_INFO_AVAIL_MASK, APV_D_CONTENT_LIGHT_LEVEL_INFO_AVAIL_SHFT)
#define apv_get_d_metadata_avail(base) \
	apv_get_reg(base, APV_D_DISPLAY_INFO_1, APV_D_METADATA_AVAIL_MASK, APV_D_METADATA_AVAIL_SHFT)
#define apv_get_d_hdr10_plus_avail(base) \
	apv_get_reg(base, APV_D_DISPLAY_INFO_1, APV_D_HDR10_PLUS_AVAIL_MASK, APV_D_HDR10_PLUS_AVAIL_SHFT)
#define apv_get_d_capture_time_distance(base) \
	apv_get_reg(base, APV_D_DISPLAY_INFO_1, APV_D_CAPTURE_TIME_DISTANCE_MASK, APV_D_CAPTURE_TIME_DISTANCE_SHFT)
#define apv_get_d_num_rows(base) \
	apv_get_reg(base, APV_D_DISPLAY_INFO_1, APV_D_NUM_ROWS_MASK, APV_D_NUM_ROWS_SHFT)
#define apv_get_d_num_cols(base) \
	apv_get_reg(base, APV_D_DISPLAY_INFO_1, APV_D_NUM_COLS_MASK, APV_D_NUM_COLS_SHFT)

/* RO, 0xF0CC: D_DISPLAY_FRAME_WIDTH */
#define apv_get_d_display_frame_width(base) (APV_READL(base, APV_D_DISPLAY_FRAME_WIDTH))

/* RO, 0xF0D0: D_DISPLAY_FRAME_HEIGHT */
#define apv_get_d_display_frame_height(base) (APV_READL(base, APV_D_DISPLAY_FRAME_HEIGHT))

/* RO, 0xF0D4: D_DISPLAY_STATUS */
#define apv_get_d_compressor_support(base) \
	apv_get_reg(base, APV_D_DISPLAY_STATUS, APV_D_COMPRESSOR_SUPPORT_MASK, APV_D_COMPRESSOR_SUPPORT_SHFT)
#define apv_get_d_resolution_change(base) \
	apv_get_reg(base, APV_D_DISPLAY_STATUS, APV_D_RESOLUTION_CHANGE_MASK, APV_D_RESOLUTION_CHANGE_SHFT)
#define apv_get_d_crc_generated(base) \
	apv_get_reg(base, APV_D_DISPLAY_STATUS, APV_D_CRC_GENERATED_MASK, APV_D_CRC_GENERATED_SHFT)
#define apv_get_d_display_status(base) \
	apv_get_reg(base, APV_D_DISPLAY_STATUS, APV_D_DISPLAY_STATUS_MASK, APV_D_DISPLAY_STATUS_SHFT)

/* RO, 0xF0D8: D_COLOR_DESCRIPTION */
#define apv_get_d_color_desc_present(base) \
	apv_get_reg(base, APV_D_COLOR_DESCRIPTION, APV_D_COLOUR_DESC_PRESENT_FLAG_MASK, APV_D_COLOUR_DESC_PRESENT_FLAG_SHFT)
#define apv_get_d_color_primaries(base) \
	apv_get_reg(base, APV_D_COLOR_DESCRIPTION, APV_D_COLOUR_PRIMARIES_MASK, APV_D_COLOUR_PRIMARIES_SHFT)
#define apv_get_d_transfer_characteristics(base) \
	apv_get_reg(base, APV_D_COLOR_DESCRIPTION, APV_D_TRANSFER_CHARACTERISTICS_MASK, APV_D_TRANSFER_CHARACTERISTICS_SHFT)
#define apv_get_d_matrix_coefficients(base) \
	apv_get_reg(base, APV_D_COLOR_DESCRIPTION, APV_D_MATRIX_COEFFICIENTS_MASK, APV_D_MATRIX_COEFFICIENTS_SHFT)
#define apv_get_d_full_range_flag(base) \
	apv_get_reg(base, APV_D_COLOR_DESCRIPTION, APV_D_FULL_RANGE_FLAG_MASK, APV_D_FULL_RANGE_FLAG_SHFT)

/* RO, 0xF0DC: D_DISPLAY_LUMA0_CRC */
#define apv_get_d_disp_luma0_crc(base) (APV_READL(base, APV_D_DISPLAY_LUMA0_CRC))

/* RO, 0xF0E0: D_DISPLAY_LUMA1_CRC */
#define apv_get_d_disp_luma1_crc(base) (APV_READL(base, APV_D_DISPLAY_LUMA1_CRC))

/* RO, 0xF0E4: D_DISPLAY_CHROMA_CRC */
#define apv_get_d_disp_chroma_crc(base) (APV_READL(base, APV_D_DISPLAY_CHROMA_CRC))

/* RO, 0xF0E8: D_DISPLAY_THIRD_CRC */
#define apv_get_d_disp_third_crc(base) (APV_READL(base, APV_D_DISPLAY_THIRD_CRC))

/* RO, 0xF0EC: D_DISPLAY_LUMA0_HEADER_CRC */
#define apv_get_d_disp_luma0_header_crc(base) (APV_READL(base, APV_D_DISPLAY_LUMA0_HEADER_CRC))

/* RO, 0xF0F0: D_DISPLAY_LUMA1_HEADER_CRC */
#define apv_get_d_disp_luma1_header_crc(base) (APV_READL(base, APV_D_DISPLAY_LUMA1_HEADER_CRC))

/* RO, 0xF0F4: D_DISPLAY_CHROMA_HEADER_CRC */
#define apv_get_d_disp_chroma_header_crc(base) (APV_READL(base, APV_D_DISPLAY_CHROMA_HEADER_CRC))

/* RO, 0xF0F8: D_DISPLAY_THIRD_HEADER_CRC */
#define apv_get_d_disp_third_header_crc(base) (APV_READL(base, APV_D_DISPLAY_THIRD_HEADER_CRC))

/* RO, 0xF0FC: D_DISPLAY_VP_DMA_LUMA_CRC */
#define apv_get_d_disp_vp_dma_luma_crc(base) (APV_READL(base, APV_D_DISPLAY_VP_DMA_LUMA_CRC))

/* RO, 0xF100: D_DISPLAY_VP_DMA_CHROMA0_CRC */
#define apv_get_d_disp_vp_dma_chroma0_crc(base) (APV_READL(base, APV_D_DISPLAY_VP_DMA_CHROMA0_CRC))

/* RO, 0xF104: D_DISPLAY_VP_DMA_CHROMA1_CRC */
#define apv_get_d_disp_vp_dma_chroma1_crc(base) (APV_READL(base, APV_D_DISPLAY_VP_DMA_CHROMA1_CRC))

/* RO, 0xF108: D_DISPLAY_VP_DMA_LUMA_HEADER_CRC */
#define apv_get_d_disp_vp_dma_luma_header_crc(base) (APV_READL(base, APV_D_DISPLAY_VP_DMA_LUMA_HEADER_CRC))

/* RO, 0xF10C: D_DISPLAY_VP_DMA_CHROMA0_HEADER_CRC */
#define apv_get_d_disp_vp_dma_chroma0_header_crc(base) (APV_READL(base, APV_D_DISPLAY_VP_DMA_CHROMA0_HEADER_CRC))

/* RO, 0xF110: D_DISPLAY_VP_DMA_CHROMA1_HEADER_CRC */
#define apv_get_d_disp_vp_dma_chroma1_header_crc(base) (APV_READL(base, APV_D_DISPLAY_VP_DMA_CHROMA1_HEADER_CRC))

/* RO, 0xF120: D_CONTENT_LIGHT_LEVEL_INFO */
#define apv_get_d_max_content_light_level(base) \
	apv_get_reg(base, APV_D_CONTENT_LIGHT_LEVEL_INFO, APV_D_MAX_CONTENT_LIGHT_LEVEL_MASK, APV_D_MAX_CONTENT_LIGHT_LEVEL_SHFT)
#define apv_get_d_max_pic_avg_light_level(base) \
	apv_get_reg(base, APV_D_CONTENT_LIGHT_LEVEL_INFO, APV_D_MAX_PIC_AVG_LIGHT_LEVEL_MASK, APV_D_MAX_PIC_AVG_LIGHT_LEVEL_SHFT)

/* RO, 0xF124: D_MASTERING_DISPLAY_COLOUR_VOLUME_0 */
#define apv_get_d_max_disp_master_lumi(base) (APV_READL(base, APV_D_MASTERING_DISPLAY_COLOUR_VOLUME_0))

/* RO, 0xF128: D_MASTERING_DISPLAY_COLOUR_VOLUME_1 */
#define apv_get_d_min_disp_master_lumi(base) (APV_READL(base, APV_D_MASTERING_DISPLAY_COLOUR_VOLUME_1))

/* RO, 0xF12C: D_MASTERING_DISPLAY_COLOUR_VOLUME_2 */
#define apv_get_d_white_point(base) \
	apv_get_reg(base, APV_D_MASTERING_DISPLAY_COLOUR_VOLUME_2, APV_D_WHITE_POINT_MASK, APV_D_WHITE_POINT_SHFT)

/* RO, 0xF130: D_MASTERING_DISPLAY_COLOUR_VOLUME_3 */
#define apv_get_d_disp_primaries_0(base) \
	apv_get_reg(base, APV_D_MASTERING_DISPLAY_COLOUR_VOLUME_3, APV_D_DISPLAY_PRIMARIES_0_MASK, APV_D_DISPLAY_PRIMARIES_0_SHFT)

/* RO, 0xF134: D_MASTERING_DISPLAY_COLOUR_VOLUME_4 */
#define apv_get_d_disp_primaries_1(base) \
	apv_get_reg(base, APV_D_MASTERING_DISPLAY_COLOUR_VOLUME_4, APV_D_DISPLAY_PRIMARIES_1_MASK, APV_D_DISPLAY_PRIMARIES_1_SHFT)

/* RO, 0xF138: D_MASTERING_DISPLAY_COLOUR_VOLUME_5 */
#define apv_get_d_disp_primaries_2(base) \
	apv_get_reg(base, APV_D_MASTERING_DISPLAY_COLOUR_VOLUME_5, APV_D_DISPLAY_PRIMARIES_2_MASK, APV_D_DISPLAY_PRIMARIES_2_SHFT)


/*
 * Gets/Sets for Encoder Registers details
 */
/* WO, 0xF1BC: E_ENC_OPTIONS */
#define apv_set_e_enable_strm_copy_by_fw_delay(base, value) \
	apv_set_reg(base, APV_E_ENC_OPTIONS, APV_E_ENABLE_STREAM_COPY_BY_FW_DELAY_MASK, APV_E_ENABLE_STREAM_COPY_BY_FW_DELAY_SHFT, value)

/* WO, 0xF1C0: E_CROPPED_FRAME_WIDTH */
#define apv_set_e_cropped_frame_width(base, value) (APV_WRITEL(base, value, APV_E_CROPPED_FRAME_WIDTH))

/* WO, 0xF1C4: E_CROPPED_FRAME_HEIGHT */
#define apv_set_e_cropped_frame_height(base, value) (APV_WRITEL(base, value, APV_E_CROPPED_FRAME_HEIGHT))

/* WO, 0xF1C8: E_RC_CTRL */
#define apv_set_e_rc_ctrl_tile_ext_qp_enable(base, value) \
	apv_set_reg(base, APV_E_RC_CTRL, APV_E_TILE_EXT_QP_ENABLE_MASK, APV_E_TILE_EXT_QP_ENABLE_SHFT, value)
#define apv_set_e_rc_ctrl_rc_enable(base, value) \
	apv_set_reg(base, APV_E_RC_CTRL, APV_E_RC_ENABLE_MASK, APV_E_RC_ENABLE_SHFT, value)
#define apv_set_e_rc_ctrl_q_matrix_enable(base, value) \
	apv_set_reg(base, APV_E_RC_CTRL, APV_E_Q_MATRIX_ENABLE_MASK, APV_E_Q_MATRIX_ENABLE_SHFT, value)
#define apv_set_e_rc_ctrl_tile_cr_qp(base, value) \
	apv_set_reg(base, APV_E_RC_CTRL, APV_E_TILE_CR_QP_MASK, APV_E_TILE_CR_QP_SHFT, value)
#define apv_set_e_rc_ctrl_tile_cb_qp(base, value) \
	apv_set_reg(base, APV_E_RC_CTRL, APV_E_TILE_CB_QP_MASK, APV_E_TILE_CB_QP_SHFT, value)
#define apv_set_e_rc_ctrl_tile_qp(base, value) \
	apv_set_reg(base, APV_E_RC_CTRL, APV_E_TILE_Y_QP_MASK, APV_E_TILE_Y_QP_SHFT, value)

/* WO, 0xF1CC: E_FRAME_RATE */
#define apv_set_e_frame_rate_resolution(base, value) \
	apv_set_reg(base, APV_E_FRAME_RATE, APV_E_FRAME_RATE_RESOLUTION_MASK, APV_E_FRAME_RATE_RESOLUTION_SHFT, value)
#define apv_set_e_frame_delta(base, value) \
	apv_set_reg(base, APV_E_FRAME_RATE, APV_E_FRAME_DELTA_MASK, APV_E_FRAME_DELTA_SHFT, value)

/* WO, 0xF1D0: E_BIT_RATE */
#define apv_set_e_bit_rate(base, value) (APV_WRITEL(base, value, APV_E_BIT_RATE))

/* WO, 0xF1D4: E_SCRATCH_BUFFER_ADDR */
#define apv_set_e_scratch_buf_addr(base, value) (APV_WRITEL(base, value, APV_E_SCRATCH_BUFFER_ADDR))

/* WO, 0xF1D8: E_SCRATCH_BUFFER_SIZE */
#define apv_set_e_scratch_buf_size(base, value) (APV_WRITEL(base, value, APV_E_SCRATCH_BUFFER_SIZE))

/* WO, 0xF1DC: E_COLOR_DESCRIPTION */
#define apv_set_e_color_desc_present_flag(base, value) \
	apv_set_reg(base, APV_E_COLOR_DESCRIPTION, APV_E_COLOUR_DESC_PRESENT_FLAG_MASK, APV_E_COLOUR_DESC_PRESENT_FLAG_SHFT, value)
#define apv_set_e_color_primaries(base, value) \
	apv_set_reg(base, APV_E_COLOR_DESCRIPTION, APV_E_COLOUR_PRIMARIES_MASK, APV_E_COLOUR_PRIMARIES_SHFT, value)
#define apv_set_e_transfer_characteristics(base, value) \
	apv_set_reg(base, APV_E_COLOR_DESCRIPTION, APV_E_TRANSFER_CHARACTERISTICS_MASK, APV_E_TRANSFER_CHARACTERISTICS_SHFT, value)
#define apv_set_e_matrix_coefficents(base, value) \
	apv_set_reg(base, APV_E_COLOR_DESCRIPTION, APV_E_MATRIX_COEFFICIENTS_MASK, APV_E_MATRIX_COEFFICIENTS_SHFT, value)
#define apv_set_e_full_range_flag(base, value) \
	apv_set_reg(base, APV_E_COLOR_DESCRIPTION, APV_E_FULL_RANGE_FLAG_MASK, APV_E_FULL_RANGE_FLAG_SHFT, value)

/* WO, 0xF1E0: E_FRAME_CROP_OFFSET */
#define apv_set_e_top_offset(base, value) \
	apv_set_reg(base, APV_E_FRAME_CROP_OFFSET, APV_E_TOP_OFFSET_MASK, APV_E_TOP_OFFSET_SHFT, value)
#define apv_set_e_left_offset(base, value) \
	apv_set_reg(base, APV_E_FRAME_CROP_OFFSET, APV_E_LEFT_OFFSET_MASK, APV_E_LEFT_OFFSET_SHFT, value)

/* WO, 0xF1E4: E_FRAME_INFO_0 */
#define apv_set_e_band_idc(base, value) \
		apv_set_reg(base, APV_E_FRAME_INFO_0, APV_E_BAND_IDC_MASK, APV_E_BAND_IDC_SHFT, value)
#define apv_set_e_chroma_format_idc(base, value) \
	apv_set_reg(base, APV_E_FRAME_INFO_0, APV_E_CHROMA_FORMAT_IDC_MASK, APV_E_CHROMA_FORMAT_IDC_SHFT, value)
#define apv_set_e_bit_depth_minus8(base, value) \
	apv_set_reg(base, APV_E_FRAME_INFO_0, APV_E_BIT_DEPTH_MINUS8_MASK, APV_E_BIT_DEPTH_MINUS8_SHFT, value)
#define apv_set_e_level(base, value) \
	apv_set_reg(base, APV_E_FRAME_INFO_0, APV_E_LEVEL_MASK, APV_E_LEVEL_SHFT, value)
#define apv_set_e_profile(base, value) \
	apv_set_reg(base, APV_E_FRAME_INFO_0, APV_E_PROFILE_MASK, APV_E_PROFILE_SHFT, value)

/* WO, 0xF1E8: E_FRAME_INFO_1 */
#define apv_set_e_mastering_disp_info_enable(base, value) \
	apv_set_reg(base, APV_E_FRAME_INFO_1, APV_E_MASTERING_DISPLAY_INFO_ENABLE_MASK, APV_E_MASTERING_DISPLAY_INFO_ENABLE_SHFT, value)
#define apv_set_e_content_light_level_info_enable(base, value) \
	apv_set_reg(base, APV_E_FRAME_INFO_1, APV_E_CONTENT_LIGHT_LEVEL_INFO_ENABLE_MASK, APV_E_CONTENT_LIGHT_LEVEL_INFO_ENABLE_SHFT, value)
#define apv_set_e_hdr10_plus_enable(base, value) \
	apv_set_reg(base, APV_E_FRAME_INFO_1, APV_E_HDR10_PLUS_ENABLE_MASK, APV_E_HDR10_PLUS_ENABLE_SHFT, value)
#define apv_set_e_enable_strm_copy_by_fw(base, value) \
	apv_set_reg(base, APV_E_FRAME_INFO_1, APV_E_ENABLE_STREAM_COPY_BY_FW_MASK, APV_E_ENABLE_STREAM_COPY_BY_FW_SHFT, value)
#define apv_set_e_enable_tile_size_in_fh_flag(base, value) \
	apv_set_reg(base, APV_E_FRAME_INFO_1, APV_E_ENABLE_TILE_SIZE_IN_FH_FLAG_MASK, APV_E_ENABLE_TILE_SIZE_IN_FH_FLAG_SHFT, value)
#define apv_set_e_diable_raw_format(base, value) \
	apv_set_reg(base, APV_E_FRAME_INFO_1, APV_E_DISABLE_RAW_FORMAT_MASK, APV_E_DISABLE_RAW_FORMAT_SHFT, value)
#define apv_set_e_capture_time_distance(base, value) \
	apv_set_reg(base, APV_E_FRAME_INFO_1, APV_E_CAPTURE_TIME_DISTANCE_MASK, APV_E_CAPTURE_TIME_DISTANCE_SHFT, value)
#define apv_set_e_num_row_tile_minus1(base, value) \
	apv_set_reg(base, APV_E_FRAME_INFO_1, APV_E_NUM_ROW_TILE_MINUS1_MASK, APV_E_NUM_ROW_TILE_MINUS1_SHFT, value)
#define apv_set_e_num_col_tile_minus1(base, value) \
	apv_set_reg(base, APV_E_FRAME_INFO_1, APV_E_NUM_COL_TILE_MINUS1_MASK, APV_E_NUM_COL_TILE_MINUS1_SHFT, value)

/* WO, 0xF1EC: E_PADDING_CTRL */
#define apv_set_e_pad_ctrl(base, value) \
	apv_set_reg(base, APV_E_PADDING_CTRL, APV_E_PAD_CTRL_MASK, APV_E_PAD_CTRL_SHFT, value)
#define apv_set_e_cr_pad_val(base, value) \
	apv_set_reg(base, APV_E_PADDING_CTRL, APV_E_CR_PAD_VAL_MASK, APV_E_CR_PAD_VAL_SHFT, value)
#define apv_set_e_cb_pad_val(base, value) \
	apv_set_reg(base, APV_E_PADDING_CTRL, APV_E_CB_PAD_VAL_MASK, APV_E_CB_PAD_VAL_SHFT, value)
#define apv_set_e_luma_pad_val(base, value) \
	apv_set_reg(base, APV_E_PADDING_CTRL, APV_E_LUMA_PAD_VAL_MASK, APV_E_LUMA_PAD_VAL_SHFT, value)

/* WO, 0xF1F0: E_SOURCE_FIRST_PLANE_ADDR */
#define apv_set_e_first_plane_addr(base, value) (APV_WRITEL(base, value, APV_E_SOURCE_FIRST_PLANE_ADDR))

/* WO, 0xF1F4: E_SOURCE_SECOND_PLANE_ADDR */
#define apv_set_e_second_plane_addr(base, value) (APV_WRITEL(base, value, APV_E_SOURCE_SECOND_PLANE_ADDR))

/* WO, 0xF1F8: E_SOURCE_THIRD_PLANE_ADDR */
#define apv_set_e_third_plane_addr(base, value) (APV_WRITEL(base, value, APV_E_SOURCE_THIRD_PLANE_ADDR))

/* WO, 0xF1FC: E_SOURCE_FIRST_PLANE_HEADER_ADDR */
#define apv_set_e_first_plane_header_addr(base, value) (APV_WRITEL(base, value, APV_E_SOURCE_FIRST_PLANE_HEADER_ADDR))

/* WO, 0xF200: E_SOURCE_SECOND_PLANE_HEADER_ADDR */
#define apv_set_e_second_plane_header_addr(base, value) (APV_WRITEL(base, value, APV_E_SOURCE_SECOND_PLANE_HEADER_ADDR))

/* WO, 0xF204: E_SOURCE_THIRD_PLANE_HEADER_ADDR */
#define apv_set_e_third_plane_header_addr(base, value) (APV_WRITEL(base, value, APV_E_SOURCE_THIRD_PLANE_HEADER_ADDR))

/* WO, 0xF208: E_SOURCE_FIRST_PLANE_STRIDE */
#define apv_set_e_first_plane_stride(base, value) (APV_WRITEL(base, value, APV_E_SOURCE_FIRST_PLANE_STRIDE))

/* WO, 0xF20C: E_SOURCE_SECOND_PLANE_STRIDE */
#define apv_set_e_second_plane_stride(base, value) (APV_WRITEL(base, value, APV_E_SOURCE_SECOND_PLANE_STRIDE))

/* WO, 0xF210: E_SOURCE_THIRD_PLANE_STRIDE */
#define apv_set_e_third_plane_stride(base, value) (APV_WRITEL(base, value, APV_E_SOURCE_THIRD_PLANE_STRIDE))

/* WO, 0xF214: E_SOURCE_FIRST_PLANE_HEADER_STRIDE */
#define apv_set_e_first_plane_header_stride(base, value) (APV_WRITEL(base, value, APV_E_SOURCE_FIRST_PLANE_HEADER_STRIDE))

/* WO, 0xF218: E_SOURCE_SECOND_PLANE_HEADER_STRIDE */
#define apv_set_e_second_plane_header_stride(base, value) (APV_WRITEL(base, value, APV_E_SOURCE_SECOND_PLANE_HEADER_STRIDE))

/* WO, 0xF21C: E_SOURCE_THIRD_PLANE_HEADER_STRIDE */
#define apv_set_e_third_plane_header_stride(base, value) (APV_WRITEL(base, value, APV_E_SOURCE_THIRD_PLANE_HEADER_STRIDE))

/* WO, 0xF220: E_TILE_EXT_QP_BUFFER_ADDR */
#define apv_set_e_tile_qp_buffer_addr(base, value) (APV_WRITEL(base, value, APV_E_TILE_EXT_QP_BUFFER_ADDR))

/* WO, 0xF224: E_Q_MATRIX_BUFFER_ADDR */
#define apv_set_e_q_matrix_buffer_addr(base, value) (APV_WRITEL(base, value, APV_E_Q_MATRIX_BUFFER_ADDR))

/* WO, 0xF228: E_STREAM_BUFFER_ADDR */
#define apv_set_e_strm_buffer_addr(base, value) (APV_WRITEL(base, value, APV_E_STREAM_BUFFER_ADDR))

/* WO, 0xF22C: E_STREAM_BUFFER_SIZE */
#define apv_set_e_strm_buffer_size(base, value) (APV_WRITEL(base, value, APV_E_STREAM_BUFFER_SIZE))

/* RO, 0xF230: E_STREAM_SIZE */
#define apv_get_e_strm_size(base) (APV_READL(base, APV_E_STREAM_SIZE))

/* WO, 0xF234: E_TILE0_STREAM_BUFFER_ADDR */
#define apv_set_e_tile0_strm_buf_addr(base, value) (APV_WRITEL(base, value, APV_E_TILE0_STREAM_BUFFER_ADDR))

/* WO, 0xF238: E_TILE1_STREAM_BUFFER_ADDR */
#define apv_set_e_tile1_strm_buf_addr(base, value) (APV_WRITEL(base, value, APV_E_TILE1_STREAM_BUFFER_ADDR))

/* WO, 0xF23C: E_TILE2_STREAM_BUFFER_ADDR */
#define apv_set_e_tile2_strm_buf_addr(base, value) (APV_WRITEL(base, value, APV_E_TILE2_STREAM_BUFFER_ADDR))

/* WO, 0xF240: E_TILE3_STREAM_BUFFER_ADDR */
#define apv_set_e_tile3_strm_buf_addr(base, value) (APV_WRITEL(base, value, APV_E_TILE3_STREAM_BUFFER_ADDR))

/* WO, 0xF244: E_TILE_STREAM_BUFFER_SIZE */
#define apv_set_e_tile_strm_buf_size(base, value) (APV_WRITEL(base, value, APV_E_TILE_STREAM_BUFFER_SIZE))

/* WO, 0xF248: E_TILE_STREAM_SIZE_INFO_ADDR */
#define apv_set_e_tile_strm_size_info_addr(base, value) (APV_WRITEL(base, value, APV_E_TILE_STREAM_SIZE_INFO_ADDR))

/* RO, 0xF24C: E_FRAME_DONE_INFO */
#define apv_get_e_avg_frmae_qp(base) \
	apv_get_reg(base, APV_E_FRAME_DONE_INFO, APV_E_AVG_FRAME_QP_MASK, APV_E_AVG_FRAME_QP_SHFT)

/* WO, 0xF25C: E_DONTENT_LIGHT_LEVEL_INFO */
#define apv_set_e_max_content_light_level(base, value) \
	apv_set_reg(base, APV_E_CONTENT_LIGHT_LEVEL_INFO, APV_E_MAX_CONTENT_LIGHT_LEVEL_MASK, APV_E_MAX_CONTENT_LIGHT_LEVEL_SHFT, value)
#define apv_set_e_max_pic_avg_light_level(base, value) \
	apv_set_reg(base, APV_E_CONTENT_LIGHT_LEVEL_INFO, APV_E_MAX_PIC_AVG_LIGHT_LEVEL_MASK, APV_E_MAX_PIC_AVG_LIGHT_LEVEL_SHFT, value)

/* WO, 0xF260: E_MASTERING_DISPLAY_COLOUR_VOLUME_0 */
#define apv_set_e_max_disp_master_luminance(base, value) (APV_WRITEL(base, value, APV_E_MASTERING_DISPLAY_COLOUR_VOLUME_0))

/* WO, 0xF264: E_MASTERING_DISPLAY_COLOUR_VOLUME_1 */
#define apv_set_e_min_disp_master_luminance(base, value) (APV_WRITEL(base, value, APV_E_MASTERING_DISPLAY_COLOUR_VOLUME_1))

/* WO, 0xF268: E_MASTERING_DISPLAY_COLOUR_VOLUME_2 */
#define apv_set_e_white_point(base, value) \
	apv_set_reg(base, APV_E_MASTERING_DISPLAY_COLOUR_VOLUME_2, APV_E_WHITE_POINT_MASK, APV_E_WHITE_POINT_SHFT, value)

/* WO, 0xF26C: E_MASTERING_DISPLAY_COLOUR_VOLUME_3 */
#define apv_set_e_display_primaries_0(base, value) \
	apv_set_reg(base, APV_E_MASTERING_DISPLAY_COLOUR_VOLUME_3, APV_E_DISPLAY_PRIMARIES_0_MASK, APV_E_DISPLAY_PRIMARIES_0_SHFT, value)

/* WO, 0xF270: E_MASTERING_DISPLAY_COLOUR_VOLUME_4 */
#define apv_set_e_display_primaries_1(base, value) \
	apv_set_reg(base, APV_E_MASTERING_DISPLAY_COLOUR_VOLUME_4, APV_E_DISPLAY_PRIMARIES_1_MASK, APV_E_DISPLAY_PRIMARIES_1_SHFT, value)

/* WO, 0xF274: E_MASTERING_DISPLAY_COLOUR_VOLUME_5 */
#define apv_set_e_display_primaries_2(base, value) \
	apv_set_reg(base, APV_E_MASTERING_DISPLAY_COLOUR_VOLUME_5, APV_E_DISPLAY_PRIMARIES_2_MASK, APV_E_DISPLAY_PRIMARIES_2_SHFT, value)

/* WO, 0xF278: E_ST_2094_40_0 */
#define apv_set_e_T35_tpoc_upper(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_0, APV_E_T35_TERM_PROV_ORI_CODE_UPPER_MASK, APV_E_T35_TERM_PROV_ORI_CODE_UPPER_SHFT, value)
#define apv_set_e_T35_tpc(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_0, APV_E_T35_TERMINAL_PROVIDER_CODE_MASK, APV_E_T35_TERMINAL_PROVIDER_CODE_SHFT, value)
#define apv_set_e_T35_country_code(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_0, APV_E_T35_COUNTRY_CODE_MASK, APV_E_T35_COUNTRY_CODE_SHFT, value)

/* WO, 0xF27C: E_ST_2094_40_1 */
#define apv_set_e_num_windows(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_1, APV_E_NUM_WINDOWS_MASK, APV_E_NUM_WINDOWS_SHFT, value)
#define apv_set_e_application_version(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_1, APV_E_APPLICATION_VERSION_MASK, APV_E_APPLICATION_VERSION_SHFT, value)
#define apv_set_e_application_identifier(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_1, APV_E_APPLICATION_IDENTIFIER_MASK, APV_E_APPLICATION_IDENTIFIER_SHFT, value)
#define apv_set_e_T35_tpoc_lower(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_1, APV_E_T35_TERM_PROV_ORI_CODE_LOWER_MASK, APV_E_T35_TERM_PROV_ORI_CODE_LOWER_SHFT, value)

/* WO, 0xF280: E_ST_2094_40_2 */
#define apv_set_e_targeted_sdapl_flag(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_2, APV_E_TRGTD_SYS_DISP_ACT_PEAK_LUMI_FLAG_MASK, APV_E_TRGTD_SYS_DISP_ACT_PEAK_LUMI_FLAG_SHFT, value)
#define apv_set_e_targeted_sdml(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_2, APV_E_TRGTD_SYS_DISP_MAX_LUMI_MASK, APV_E_TRGTD_SYS_DISP_MAX_LUMI_SHFT, value)

/* WO, 0xF284: E_ST_2094_40_3 */
#define apv_set_e_maxscl_0_0(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_3, APV_E_MAXSCL_0_0_MASK, APV_E_MAXSCL_0_0_SHFT, value)

/* WO, 0xF288: E_ST_2094_40_4 */
#define apv_set_e_maxscl_0_1(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_4, APV_E_MAXSCL_0_1_MASK, APV_E_MAXSCL_0_1_SHFT, value)

/* WO, 0xF28C: E_ST_2094_40_5 */
#define apv_set_e_maxscl_0_2(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_5, APV_E_MAXSCL_0_2_MASK, APV_E_MAXSCL_0_2_SHFT, value)

/* WO, 0xF290: E_ST_2094_40_6 */
#define apv_set_e_num_dist_maxrgb_p_tiles_0(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_6, APV_E_NUM_DIST_MAXRGB_PERCENTILES_0_MASK, APV_E_NUM_DIST_MAXRGB_PERCENTILES_0_SHFT, value)
#define apv_set_e_avg_maxrgb_0(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_6, APV_E_AVG_MAXRGB_0_MASK, APV_E_AVG_MAXRGB_0_SHFT, value)

/* WO, 0xF294: E_ST_2094_40_7 */
#define apv_set_e_dist_maxrgb_p_tiles_0_0(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_7, APV_E_DIST_MAXRGB_PERCENTILES_0_0_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_0_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_0(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_7, APV_E_DIST_MAXRGB_PERCENTAGES_0_0_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_0_SHFT, value)

/* WO, 0xF298: E_ST_2094_40_8 */
#define apv_set_e_dist_maxrgb_p_tiles_0_1(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_8, APV_E_DIST_MAXRGB_PERCENTILES_0_1_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_1_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_1(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_8, APV_E_DIST_MAXRGB_PERCENTAGES_0_1_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_1_SHFT, value)

/* WO, 0xF29C: E_ST_2094_40_9 */
#define apv_set_e_dist_maxrgb_p_tiles_0_2(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_9, APV_E_DIST_MAXRGB_PERCENTILES_0_2_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_2_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_2(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_9, APV_E_DIST_MAXRGB_PERCENTAGES_0_2_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_2_SHFT, value)

/* WO, 0xF2A0: E_ST_2094_40_10 */
#define apv_set_e_dist_maxrgb_p_tiles_0_3(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_10, APV_E_DIST_MAXRGB_PERCENTILES_0_3_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_3_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_3(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_10, APV_E_DIST_MAXRGB_PERCENTAGES_0_3_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_3_SHFT, value)

/* WO, 0xF2A4: E_ST_2094_40_11 */
#define apv_set_e_dist_maxrgb_p_tiles_0_4(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_11, APV_E_DIST_MAXRGB_PERCENTILES_0_4_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_4_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_4(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_11, APV_E_DIST_MAXRGB_PERCENTAGES_0_4_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_4_SHFT, value)

/* WO, 0xF2A8: E_ST_2094_40_12 */
#define apv_set_e_dist_maxrgb_p_tiles_0_5(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_12, APV_E_DIST_MAXRGB_PERCENTILES_0_5_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_5_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_5(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_12, APV_E_DIST_MAXRGB_PERCENTAGES_0_5_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_5_SHFT, value)

/* WO, 0xF2AC: E_ST_2094_40_13 */
#define apv_set_e_dist_maxrgb_p_tiles_0_6(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_13, APV_E_DIST_MAXRGB_PERCENTILES_0_6_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_6_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_6(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_13, APV_E_DIST_MAXRGB_PERCENTAGES_0_6_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_6_SHFT, value)

/* WO, 0xF2B0: E_ST_2094_40_14 */
#define apv_set_e_dist_maxrgb_p_tiles_0_7(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_14, APV_E_DIST_MAXRGB_PERCENTILES_0_7_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_7_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_7(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_14, APV_E_DIST_MAXRGB_PERCENTAGES_0_7_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_7_SHFT, value)

/* WO, 0xF2B4: E_ST_2094_40_15 */
#define apv_set_e_dist_maxrgb_p_tiles_0_8(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_15, APV_E_DIST_MAXRGB_PERCENTILES_0_8_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_8_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_8(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_15, APV_E_DIST_MAXRGB_PERCENTAGES_0_8_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_8_SHFT, value)

/* WO, 0xF2B8: E_ST_2094_40_16 */
#define apv_set_e_dist_maxrgb_p_tiles_0_9(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_16, APV_E_DIST_MAXRGB_PERCENTILES_0_9_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_9_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_9(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_16, APV_E_DIST_MAXRGB_PERCENTAGES_0_9_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_9_SHFT, value)

/* WO, 0xF2BC: E_ST_2094_40_17 */
#define apv_set_e_dist_maxrgb_p_tiles_0_10(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_17, APV_E_DIST_MAXRGB_PERCENTILES_0_10_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_10_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_10(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_17, APV_E_DIST_MAXRGB_PERCENTAGES_0_10_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_10_SHFT, value)

/* WO, 0xF2C0: E_ST_2094_40_18 */
#define apv_set_e_dist_maxrgb_p_tiles_0_11(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_18, APV_E_DIST_MAXRGB_PERCENTILES_0_11_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_11_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_11(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_18, APV_E_DIST_MAXRGB_PERCENTAGES_0_11_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_11_SHFT, value)

/* WO, 0xF2C4: E_ST_2094_40_19 */
#define apv_set_e_dist_maxrgb_p_tiles_0_12(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_19, APV_E_DIST_MAXRGB_PERCENTILES_0_12_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_12_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_12(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_19, APV_E_DIST_MAXRGB_PERCENTAGES_0_12_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_12_SHFT, value)

/* WO, 0xF2C8: E_ST_2094_40_20 */
#define apv_set_e_dist_maxrgb_p_tiles_0_13(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_20, APV_E_DIST_MAXRGB_PERCENTILES_0_13_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_13_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_13(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_20, APV_E_DIST_MAXRGB_PERCENTAGES_0_13_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_13_SHFT, value)

/* WO, 0xF2CC: E_ST_2094_40_21 */
#define apv_set_e_dist_maxrgb_p_tiles_0_14(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_21, APV_E_DIST_MAXRGB_PERCENTILES_0_14_MASK, APV_E_DIST_MAXRGB_PERCENTILES_0_14_SHFT, value)
#define apv_set_e_dist_maxrgb_p_tages_0_14(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_21, APV_E_DIST_MAXRGB_PERCENTAGES_0_14_MASK, APV_E_DIST_MAXRGB_PERCENTAGES_0_14_SHFT, value)

/* WO, 0xF2D0: E_ST_2094_40_22 */
#define apv_set_e_tone_mapping_flag_0(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_22, APV_E_TONE_MAPPING_FLAG_0_MASK, APV_E_TONE_MAPPING_FLAG_0_SHFT, value)
#define apv_set_e_mastering_dapl_flag(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_22, APV_E_MASTERING_DISP_ACTUAL_PEAK_LUMI_FLAG_MASK, APV_E_MASTERING_DISP_ACTUAL_PEAK_LUMI_FLAG_SHFT, value)
#define apv_set_e_fraction_bright_pixels_0(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_22, APV_E_FRACTION_BRIGHT_PIXELS_0_MASK, APV_E_FRACTION_BRIGHT_PIXELS_0_SHFT, value)

/* WO, 0xF2D4: E_ST_2094_40_23 */
#define apv_set_e_num_bezier_curve_anchors_0(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_23, APV_E_NUM_BEZIER_CURVE_ANCHORS_0_MASK, APV_E_NUM_BEZIER_CURVE_ANCHORS_0_SHFT, value)
#define apv_set_e_knee_point_y_0(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_23, APV_E_KNEE_POINT_Y_0_MASK, APV_E_KNEE_POINT_Y_0_SHFT, value)
#define apv_set_e_knee_point_x_0(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_23, APV_E_KNEE_POINT_X_0_MASK, APV_E_KNEE_POINT_X_0_SHFT, value)

/* WO, 0xF2D8: E_ST_2094_40_24 */
#define apv_set_e_bezier_curve_anchors_0_2(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_24, APV_E_BEZIER_CURVE_ANCHORS_0_2_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_2_SHFT, value)
#define apv_set_e_bezier_curve_anchors_0_1(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_24, APV_E_BEZIER_CURVE_ANCHORS_0_1_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_1_SHFT, value)
#define apv_set_e_bezier_curve_anchors_0_0(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_24, APV_E_BEZIER_CURVE_ANCHORS_0_0_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_0_SHFT, value)

/* WO, 0xF2DC: E_ST_2094_40_25 */
#define apv_set_e_bezier_curve_anchors_0_5(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_25, APV_E_BEZIER_CURVE_ANCHORS_0_5_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_5_SHFT, value)
#define apv_set_e_bezier_curve_anchors_0_4(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_25, APV_E_BEZIER_CURVE_ANCHORS_0_4_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_4_SHFT, value)
#define apv_set_e_bezier_curve_anchors_0_3(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_25, APV_E_BEZIER_CURVE_ANCHORS_0_3_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_3_SHFT, value)

/* WO, 0xF2E0: E_ST_2094_40_26 */
#define apv_set_e_bezier_curve_anchors_0_8(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_26, APV_E_BEZIER_CURVE_ANCHORS_0_8_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_8_SHFT, value)
#define apv_set_e_bezier_curve_anchors_0_7(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_26, APV_E_BEZIER_CURVE_ANCHORS_0_7_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_7_SHFT, value)
#define apv_set_e_bezier_curve_anchors_0_6(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_26, APV_E_BEZIER_CURVE_ANCHORS_0_6_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_6_SHFT, value)

/* WO, 0xF2E4: E_ST_2094_40_27 */
#define apv_set_e_bezier_curve_anchors_0_11(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_27, APV_E_BEZIER_CURVE_ANCHORS_0_11_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_11_SHFT, value)
#define apv_set_e_bezier_curve_anchors_0_10(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_27, APV_E_BEZIER_CURVE_ANCHORS_0_10_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_10_SHFT, value)
#define apv_set_e_bezier_curve_anchors_0_9(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_27, APV_E_BEZIER_CURVE_ANCHORS_0_9_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_9_SHFT, value)

/* WO, 0xF2E8: E_ST_2094_40_28 */
#define apv_set_e_bezier_curve_anchors_0_14(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_28, APV_E_BEZIER_CURVE_ANCHORS_0_14_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_14_SHFT, value)
#define apv_set_e_bezier_curve_anchors_0_13(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_28, APV_E_BEZIER_CURVE_ANCHORS_0_13_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_13_SHFT, value)
#define apv_set_e_bezier_curve_anchors_0_12(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_28, APV_E_BEZIER_CURVE_ANCHORS_0_12_MASK, APV_E_BEZIER_CURVE_ANCHORS_0_12_SHFT, value)

/* WO, 0xF2EC: E_ST_2094_40_29 */
#define apv_set_e_color_saturation_weight_0(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_29, APV_E_COLOR_SATURATION_WEIGHT_0_MASK, APV_E_COLOR_SATURATION_WEIGHT_0_SHFT, value)
#define apv_set_e_color_sm_flag_0(base, value) \
	apv_set_reg(base, APV_E_ST_2094_40_29, APV_E_COLOR_SATURATION_MAPPING_FLAG_0_MASK, APV_E_COLOR_SATURATION_MAPPING_FLAG_0_SHFT, value)


/* RO, 0x2100: E_TILE_QP_Y */
#define apv_get_e_tile_qp_y(base) (APV_READL(base, APV_E_TILE_QP_Y))

/* RO, 0x2104: E_TILE_QP_CB */
#define apv_get_e_tile_qp_cb(base) (APV_READL(base, APV_E_TILE_QP_CB))

/* RO, 0x2108: E_TILE_QP_CR */
#define apv_get_e_tile_qp_cr(base) (APV_READL(base, APV_E_TILE_QP_CR))


#endif /* __APV_REGS_ACCESS_H */

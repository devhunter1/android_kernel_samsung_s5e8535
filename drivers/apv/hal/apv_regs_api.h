/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/hal/apv_regs_api.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_REGS_API_H
#define __APV_REGS_API_H __FILE__

#include <linux/io.h>

#include "apv_regs_data.h"

#include "base/apv_regs.h"
#include "base/apv_regs_access.h"
#include "helper/apv_debugfs.h"
#include "helper/apv_watcher.h"

void apv_regs_reset(void __iomem *regs_base);

void apv_regs_set_base_addr(void __iomem *regs_base, apv_drm_regs *drm);
void apv_regs_clock_on(void __iomem *regs_base);
void apv_regs_clock_off(void __iomem *regs_base);
void apv_regs_risc_on(void __iomem *regs_base);
#if 0
void apv_regs_risc_off(void __iomem *regs_base);
#endif

void apv_regs_issue_command(void __iomem *base, int ctx_id, int inst_id,
	unsigned int cmd, apv_watcher *meerkat, apv_watcher *idle_checker);

void apv_regs_clear_int(void __iomem *regs_base);
unsigned int apv_regs_get_int_reason(void __iomem *regs_base);

#if 0
int apv_wait_pending(void __iomem *regs_base);
#endif

void apv_regs_sysinit_s_com_regs(void __iomem *regs_base, apv_com_regs *com);
void apv_regs_sysinit_d_com_regs(void __iomem *regs_base, apv_com_regs *com);

void apv_regs_cache_flush_d_com_regs(void __iomem *regs_base, apv_com_regs *com);

void apv_regs_open_s_com_regs(void __iomem *regs_base, apv_com_regs *com);
void apv_regs_open_d_com_regs(void __iomem *regs_base, apv_com_regs *com);

void apv_regs_close_s_com_regs(void __iomem *regs_base, apv_com_regs *com);
void apv_regs_close_d_com_regs(void __iomem *regs_base, apv_com_regs *com);

void apv_regs_seq_s_com_regs(void __iomem *regs_base, apv_com_regs *com);
void apv_regs_seq_d_com_regs(void __iomem *regs_base, apv_com_regs *com);

void apv_regs_seq_s_dec_regs(void __iomem *regs_base, apv_dec_regs *dec);
void apv_regs_seq_d_dec_regs(void __iomem *regs_base, apv_dec_regs *dec);

void apv_regs_seq_s_enc_regs(void __iomem *regs_base, apv_enc_regs *enc);
void apv_regs_seq_d_enc_regs(void __iomem *regs_base, apv_enc_regs *enc);

void apv_regs_frame_s_com_regs(void __iomem *regs_base, apv_com_regs *com);
void apv_regs_frame_d_com_regs(void __iomem *regs_base, apv_com_regs *com);

void apv_regs_frame_s_dec_regs(void __iomem *regs_base, apv_dec_regs *dec);
void apv_regs_frame_d_dec_regs(void __iomem *regs_base, apv_dec_regs *dec);

void apv_regs_frame_s_enc_regs(void __iomem *regs_base, apv_enc_regs *enc);
void apv_regs_frame_d_enc_regs(void __iomem *regs_base, apv_enc_regs *enc);

void apv_save_enc_regression_result(void __iomem *base, apv_regression *regression);

void apv_dump_sfr(void __iomem *regs_base);
void apv_dump_info_n_stop_always(void __iomem *base, const char * fmt);
void apv_dump_info_n_stop_debug_mode(void __iomem *base, int debug_mode, const char *fmt);

void apv_regs_get_sysmmu_info(void __iomem *base, apv_sysmmu_regs *sys, int data);

static inline bool apv_regs_d_no_dpb_is_consumed(apv_dec_regs *dec, int err)
{
	unsigned int decoded_strm_size = dec->cpb_info.decoded_strm_size;
	unsigned int display_status = dec->disp_status.display_status;

	apv_debug(2, "dec->cpb_info.decoded_strm_size = %d\n", decoded_strm_size);
	apv_debug(2, "dec->disp_status.display_status = %d\n", display_status);
	apv_debug(2, "error_code = %d\n", err);

	if (err == APV_ERROR_HEADER_NOT_FOUND)
		apv_info("header is not found.\n");

	if (decoded_strm_size == 0)
		apv_info("decoded_strm_size is 0.\n");

	if (display_status == APV_D_NO_DPB_IS_CONSUMED)
		apv_info("display_status is APV_D_NO_DPB_IS_CONSUMED.\n");

	return ((display_status == APV_D_NO_DPB_IS_CONSUMED)
		|| (decoded_strm_size == 0) || (err == APV_ERROR_HEADER_NOT_FOUND));
}

static inline bool apv_regs_d_resolution_change(apv_dec_regs *dec)
{
	return (dec->disp_status.resolution_change != APV_D_RESOLUTION_CHANGED_X);
}

static inline bool apv_regs_d_dont_support_sbwc(apv_dec_regs *dec, int err)
{
	bool ret = (dec->disp_status.compressor_support == APV_D_COMPRESSOR_SUPPORT_X);

	return (ret && (err == APV_ERROR_UNSUPPORTED_FEATURE));
}

static inline bool apv_regs_d_pic_header_err(int err)
{
	return (err == APV_ERROR_INCORRECT_PICTURE_HEADER_ERROR);
}

static inline bool apv_regs_d_unrecover_err(apv_dec_regs *dec, int err)
{
	if (err == 0)
		return false;

	if (err < APV_ERROR_UNSUPPORTED_FEATURE)
		return true;

	if (APV_ERROR_UNSUPPORTED_RESOLUTION == err)
		return true;

	if ((APV_ERROR_INVALID_PBU_TYPE < err)
			&& (err < APV_ERROR_INCORRECT_PICTURE_HEADER_ERROR))
		return true;

	if ((APV_ERROR_INCORRECT_PICTURE_HEADER_ERROR < err)
			&& (err <= APV_ERROR_UNDEFINED_HANDLER_EXCEPTION))
		return true;

	return false;
}

static inline bool apv_regs_e_buffer_full(apv_com_regs *com)
{
	return (com->r2h_command == APV_R2H_CMD_RET_FRAME_ABORT);
}

static inline bool apv_regs_is_err(unsigned int code)
{
	if ((0 < code) && (code < APV_ERROR_FRAME_CONCEALED))
		return true;
	else
		return false;
}

static inline bool apv_regs_is_warning(unsigned int code)
{
	if (APV_ERROR_FRAME_CONCEALED <= code)
		return true;
	else
		return false;
}

#endif /* __APV_REGS_API_H */

// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/base/apv_img_info.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_img_info.h"

#include "helper/apv_debug.h"

static inline void __apv_img_info_update_stride(apv_img_info *info)
{
	apv_debug_enter();

	switch (info->fmt->fourcc) {
	/* for compress format (SBWC) */
	case V4L2_PIX_FMT_NV16M_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV61M_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV16N_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV61N_P210_SBWC: // SBWC, multiple of 32
		info->stride[0] = SBWC_10B_STRIDE(info->img_width);
		info->stride[1] = SBWC_10B_STRIDE(info->img_width);
		info->stride[2] = 0;
		info->header_stride[0] = SBWC_HEADER_STRIDE(info->img_width);
		info->header_stride[1] = SBWC_HEADER_STRIDE(info->img_width);
		info->header_stride[2] = 0;
		break;
	case V4L2_PIX_FMT_NV16M_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV61M_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV16N_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV61N_P210_SBWC_64: // SBWC, multiple of 64
		info->stride[0] = SBWC_64_10B_STRIDE(info->img_width);
		info->stride[1] = SBWC_64_10B_STRIDE(info->img_width);
		info->stride[2] = 0;
		info->header_stride[0] = SBWC_HEADER_STRIDE(info->img_width);
		info->header_stride[1] = SBWC_HEADER_STRIDE(info->img_width);
		info->header_stride[2] = 0;
		break;
	case V4L2_PIX_FMT_NV16M_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV61M_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV16N_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV61N_P210_SBWC_256: // SBWC, multiple of 256
		info->stride[0] = SBWC_256_10B_STRIDE(info->img_width);
		info->stride[1] = SBWC_256_10B_STRIDE(info->img_width);
		info->stride[2] = 0;
		info->header_stride[0] = SBWC_HEADER_STRIDE(info->img_width);
		info->header_stride[1] = SBWC_HEADER_STRIDE(info->img_width);
		info->header_stride[2] = 0;
		break;
	default:
		break;
	}

	apv_debug_leave();
}

static inline void __apv_img_info_print_stride(apv_img_info *info)
{
	int i;

	for (i = 0; i < info->fmt->num_planes; i++) {
		apv_debug(4, "stride[%d]: %u, header_stride[%d]: %u\n",
				i, info->stride[i], i, info->header_stride[i]);
	}
}

static void __apv_img_info_update_dec_dpb_stride(apv_img_info *info)
{
	apv_debug_enter();

	if (!info->fmt) {
		apv_err("format is not set yet\n");
		apv_debug_leave();
		return;
	}

	switch (info->fmt->fourcc) {
	case V4L2_PIX_FMT_NV61N_P210:
	case V4L2_PIX_FMT_NV16N_P210:
	case V4L2_PIX_FMT_NV61M_P210:
	case V4L2_PIX_FMT_NV16M_P210:
		info->stride[0] = ALIGN(info->img_width * 2, DEC_STRIDE_ALIGN);
		info->stride[1] = ALIGN(info->img_width * 2, DEC_STRIDE_ALIGN);
		info->stride[2] = 0;
		info->header_stride[0] = 0;
		info->header_stride[1] = 0;
		info->header_stride[2] = 0;
		break;
	/* for compress format (SBWC) */
	case V4L2_PIX_FMT_NV16N_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV61N_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV16N_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV61N_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV16N_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV61N_P210_SBWC_256: // SBWC, multiple of 256
		__apv_img_info_update_stride(info);
		break;
	default:
		apv_err("doesn't support the format (%s).\n", (!info->fmt)? "unknown":info->fmt->name);
		break;
	}

	__apv_img_info_print_stride(info);

	apv_debug_leave();
}

static void __apv_img_info_update_enc_src_stride(apv_img_info *info)\
{
	apv_debug_enter();

	if (!info->fmt) {
		apv_err("format is not set yet\n");
		apv_debug_leave();
		return;
	}

	switch (info->fmt->fourcc) {
	case V4L2_PIX_FMT_NV61N_P210:
	case V4L2_PIX_FMT_NV16N_P210:
	case V4L2_PIX_FMT_NV61M_P210:
	case V4L2_PIX_FMT_NV16M_P210:
		if (info->stride[0] == 0) {
			info->stride[0] = ALIGN(info->img_width * 2, ENC_STRIDE_ALIGN);
		}
		info->stride[1] = info->stride[0];
		info->stride[2] = 0;
		break;
	/* for compress format (SBWC) */
	case V4L2_PIX_FMT_NV16M_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV61M_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV16N_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV61N_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV16M_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV61M_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV16N_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV61N_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV16M_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV61M_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV16N_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV61N_P210_SBWC_256: // SBWC, multiple of 256
		__apv_img_info_update_stride(info);
		break;
	case V4L2_PIX_FMT_NV61M_P210_SBWCL_64_FR: // SBWCLossy, multiple of 64
		info->stride[0] = SBWCL_64_FR_STRIDE(info->img_width);
		info->stride[1] = SBWCL_64_FR_STRIDE(info->img_width);
		info->stride[2] = 0;
		info->header_stride[0] = SBWC_HEADER_STRIDE(info->img_width);
		info->header_stride[1] = SBWC_HEADER_STRIDE(info->img_width);
		info->header_stride[2] = 0;
		break;
	default:
		apv_err("doesn't support the format (%s).\n", (!info->fmt)? "unknown":info->fmt->name);
		break;
	}

	__apv_img_info_print_stride(info);

	apv_debug_leave();
}

#if 0
void apv_img_info_update_stride(apv_img_info *info, apv_codec_type codec)
{
	apv_debug_enter();

	if (codec == APV_CODEC_TYPE_DEC) {
		__apv_img_info_update_dec_dpb_stride(info);
	} else if (codec == APV_CODEC_TYPE_ENC) {
		__apv_img_info_update_enc_src_stride(info);
	} else {
		/* error */
	}

	apv_debug_leave();
}
#endif

static inline void __apv_img_info_update_size(apv_img_info *info)
{
	apv_debug_enter();

	switch (info->fmt->fourcc) {
	/* for compress format (SBWC) */
	case V4L2_PIX_FMT_NV16M_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV61M_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV16N_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV61N_P210_SBWC: // SBWC, multiple of 32
		info->size[0] = SBWC_10B_Y_SIZE(info->img_width, info->img_height);
		info->size[1] = SBWC_10B_Y_SIZE(info->img_width, info->img_height);
		info->size[2] = 0;
		info->header_size[0] = SBWC_256_10B_Y_HEADER_SIZE(info->img_width, info->img_height);
		info->header_size[1] = SBWC_256_10B_Y_HEADER_SIZE(info->img_width, info->img_height);
		info->header_size[2] = 0;
		break;
	case V4L2_PIX_FMT_NV16M_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV61M_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV16N_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV61N_P210_SBWC_64: // SBWC, multiple of 64
		info->size[0] = SBWC_64_10B_Y_SIZE(info->img_width, info->img_height);
		info->size[1] = SBWC_64_10B_Y_SIZE(info->img_width, info->img_height);
		info->size[2] = 0;
		info->header_size[0] = SBWC_256_10B_Y_HEADER_SIZE(info->img_width, info->img_height);
		info->header_size[1] = SBWC_256_10B_Y_HEADER_SIZE(info->img_width, info->img_height);
		info->header_size[2] = 0;
		break;
	case V4L2_PIX_FMT_NV16M_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV61M_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV16N_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV61N_P210_SBWC_256: // SBWC, multiple of 256
		info->size[0] = SBWC_256_10B_Y_SIZE(info->img_width, info->img_height);
		info->size[1] = SBWC_256_10B_Y_SIZE(info->img_width, info->img_height);
		info->size[2] = 0;
		info->header_size[0] = SBWC_256_10B_Y_HEADER_SIZE(info->img_width, info->img_height);
		info->header_size[1] = SBWC_256_10B_Y_HEADER_SIZE(info->img_width, info->img_height);
		info->header_size[2] = 0;
		break;
	default:
		break;
	}

	apv_debug_leave();
}

static inline void __apv_img_info_update_total_plane_size(apv_img_info *info)
{
	int i;

	apv_debug_enter();

	for (i = 0; i < info->fmt->num_planes; i++) {
		info->total_plane_size += info->size[i];
	}

	if (info->is_sbwc) {
		for (i = 0; i < info->fmt->num_planes; i++) {
			info->total_plane_size += info->header_size[i];
		}
	}

	apv_debug_leave();
}

static inline void __apv_img_info_print_size(apv_img_info *info)
{
	int i;

	for (i = 0; i < info->fmt->num_planes; i++) {
		apv_debug(4, "size[%d]: %u, header_size[%d]: %u\n",
				i, info->size[i], i, info->header_size[i]);
	}
}

static void __apv_img_info_update_dec_dpb_size(apv_img_info *info)
{
	int i;
	int extra = APV_BUF_EXTRA_SIZE;

	apv_debug_enter();

	if (!info->fmt) {
		apv_err("format is not set yet\n");
		apv_debug_leave();
		return;
	}

	__apv_img_info_update_dec_dpb_stride(info);

	info->total_plane_size = 0;

	for (i = 0; i < info->fmt->num_planes; i++) {
		info->size[i] = 0;
		info->header_size[i] = 0;
	}

	switch (info->fmt->fourcc) {
	case V4L2_PIX_FMT_NV16N_P210:
	case V4L2_PIX_FMT_NV61N_P210:
		info->size[0] = info->stride[0] * ALIGN(info->img_height, 16);
		info->size[1] = info->stride[1] * ALIGN(info->img_height, 16);
		break;
	case V4L2_PIX_FMT_NV16M_P210:
	case V4L2_PIX_FMT_NV61M_P210:
		info->size[0] = info->stride[0] * ALIGN(info->img_height, 16) + extra;
		info->size[1] = info->stride[1] * ALIGN(info->img_height, 16) + extra;
		break;
	/* for compress format (SBWC) */
	case V4L2_PIX_FMT_NV16N_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV61N_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV16N_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV61N_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV16N_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV61N_P210_SBWC_256: // SBWC, multiple of 256
		__apv_img_info_update_size(info);
		break;
	default:
		apv_err("doesn't support the format (%s).\n", (!info->fmt)? "unknown":info->fmt->name);
		break;
	}

	__apv_img_info_print_size(info);

	__apv_img_info_update_total_plane_size(info);

	apv_debug_leave();
}

static void __apv_img_info_update_enc_src_size(apv_img_info *info)
{
	int i;

	apv_debug_enter();

	if (!info->fmt) {
		apv_err("format is not set yet\n");
		apv_debug_leave();
		return;
	}

	__apv_img_info_update_enc_src_stride(info);

	info->total_plane_size = 0;

	for (i = 0; i < info->fmt->num_planes; i++) {
		info->size[i] = 0;
		info->header_size[i] = 0;
	}

	switch (info->fmt->fourcc) {
	case V4L2_PIX_FMT_NV16N_P210:
	case V4L2_PIX_FMT_NV61N_P210:
	case V4L2_PIX_FMT_NV16M_P210:
	case V4L2_PIX_FMT_NV61M_P210:
		info->size[0] = info->stride[0] * ALIGN(info->img_height, 16);
		info->size[1] = info->stride[1] * ALIGN(info->img_height, 16);
		break;
	/* for compress format (SBWC) */
	case V4L2_PIX_FMT_NV16M_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV61M_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV16N_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV61N_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV16M_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV61M_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV16N_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV61N_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV16M_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV61M_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV16N_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV61N_P210_SBWC_256: // SBWC, multiple of 256
		__apv_img_info_update_size(info);
		break;
	case V4L2_PIX_FMT_NV61M_P210_SBWCL_64_FR: // SBWCLossy, multiple of 64
		info->size[0] = SBWCL_64_FR_Y_SIZE(info->img_width, ALIGN(info->img_height, ALIGN_16));
		info->size[1] =  SBWCL_64_FR_Y_SIZE(info->img_width, ALIGN(info->img_height, ALIGN_16));
		info->size[2] = 0;
		info->header_size[0] = SBWC_256_10B_Y_HEADER_SIZE(info->img_width, info->img_height);
		info->header_size[1] = SBWC_256_10B_Y_HEADER_SIZE(info->img_width, info->img_height);
		info->header_size[2] = 0;
		break;
	default:
		apv_err("doesn't support the format (%s).\n", (!info->fmt)? "unknown":info->fmt->name);
		break;
	}

	__apv_img_info_print_size(info);

	__apv_img_info_update_total_plane_size(info);

	apv_debug_leave();
}

void apv_img_info_update_stride_n_size(apv_img_info *info, apv_codec_type codec)
{
	apv_debug_enter();

	if (codec == APV_CODEC_TYPE_DEC) {
		__apv_img_info_update_dec_dpb_size(info);
	} else if (codec == APV_CODEC_TYPE_ENC) {
		__apv_img_info_update_enc_src_size(info);
	} else {
		/* error */
	}

	apv_info("[Image resolution] w: %d, h: %d, Y stride: %d, C stride: %d\n",
			info->img_width, info->img_height, info->stride[0], info->stride[1]);

	apv_debug_leave();
}

bool apv_img_info_check_size(apv_img_info *info,
	unsigned int num_planes, unsigned int *dpb_size, unsigned int *header_dpb_size)
{
	int i;

	apv_debug_enter();

	if (!info) {
		apv_err("img_info is NULL.\n");
		return false;
	}

	for (i = 0; i < num_planes; i++) {
		if (info->size[i] < dpb_size[i]) {
			apv_err("size[%d](%u) < dpb_size[%d](%u)\n", i, info->size[i], i, dpb_size[i]);
			apv_debug_leave();
			return false;
		}
	}

	if (info->is_sbwc) {
		for (i = 0; i < num_planes; i++) {
			if (info->header_size[i] < header_dpb_size[i]) {
				apv_err("header_size[%d](%u) < header_dpb_size[%d](%u)\n",
						i, info->header_size[i], i, header_dpb_size[i]);
				apv_debug_leave();
				return false;
			}
		}
	}

	apv_debug_leave();
	return true;
}

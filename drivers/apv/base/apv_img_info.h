/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/base/apv_img_info.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_IMG_INFO_H
#define __APV_IMG_INFO_H __FILE__

#include "apv_media.h"
#include "apv_regs.h"
#include "apv_utils.h"

#include "helper/apv_debug.h"

typedef struct apv_img_info {
	apv_fmt *fmt;
	bool is_sbwc;
	apv_sbwc_lossy_type sbwc_lossy_type;

	unsigned int bitdepth;
	bool is_10bit;

	unsigned int chfmt;
	bool is_422;

	unsigned int img_width;
	unsigned int img_height;

	unsigned int crop_top;
	unsigned int crop_left;
	unsigned int crop_width;
	unsigned int crop_height;

	unsigned int total_plane_size;

	unsigned int size[APV_MAX_PLANES];
	unsigned int stride[APV_MAX_PLANES];
	unsigned int header_size[APV_MAX_PLANES];
	unsigned int header_stride[APV_MAX_PLANES];
} apv_img_info;

#if 0
void apv_img_info_update_stride(apv_img_info *info, apv_codec_type codec);
#endif
void apv_img_info_update_stride_n_size(apv_img_info *info, apv_codec_type codec);
bool apv_img_info_check_size(apv_img_info *info,
	unsigned int num_planes, unsigned int *dpb_size, unsigned int *header_dpb_size);

static inline void apv_img_info_set_fmt(apv_img_info *info, apv_fmt *fmt)
{
	info->fmt = fmt;

	info->is_sbwc = (fmt->type & APV_FMT_SBWC)? true:false;
	if (fmt->fourcc == V4L2_PIX_FMT_NV61M_P210_SBWCL_64_FR)
		info->sbwc_lossy_type = APV_SBWCL_HEADER_FR;

	if (fmt->type & APV_FMT_422) {
		info->chfmt = APV_D_CHROMA_FORMAT_IDC_422;
		info->is_422 = true;
	} else {
		info->chfmt = APV_D_CHROMA_FORMAT_IDC_444;
		info->is_422 = false;
	}

	if (fmt->type & APV_FMT_10BIT) {
		info->is_10bit = true;
		info->bitdepth = 10;
	} else {
		info->is_10bit = false;
		info->bitdepth = 12;
	}
}

static inline void apv_img_info_set_stride(apv_img_info *info, int idx, unsigned int pix_stride)
{
    /* pixel stride to byte stride */
	info->stride[idx] = (pix_stride * 2);
}

static inline apv_fmt *apv_img_info_get_fmt(apv_img_info *info)
{
	return info->fmt;
}

static inline bool apv_img_info_get_is_sbwc(apv_img_info *info)
{
	return info->is_sbwc;
}

static inline apv_sbwc_lossy_type apv_img_info_get_sbwc_lossy_type(apv_img_info *info)
{
	return info->sbwc_lossy_type;
}

static inline u32 apv_img_info_get_fourcc(apv_img_info *info)
{
	if (!info->fmt) {
		apv_err("info->fmt is null\n");
		return 0;
	}

	return info->fmt->fourcc;
}

static inline unsigned int apv_img_info_get_num_planes(apv_img_info *info)
{
	if (!info->fmt) {
		apv_err("info->fmt is null\n");
		return 0;
	}

	return info->fmt->num_planes;
}

static inline unsigned int apv_img_info_get_bitdepth(apv_img_info *info)
{
	return info->bitdepth;
}

static inline bool apv_img_info_get_is_10bit(apv_img_info *info)
{
	return info->is_10bit;
}

static inline unsigned int apv_img_info_get_chroma_fmt(apv_img_info *info)
{
	return info->chfmt;
}

static inline bool apv_img_info_get_is_422(apv_img_info *info)
{
	return info->is_422;
}

static inline void apv_img_info_set_resolution(apv_img_info *info,
	unsigned int w, unsigned int h)
{
	info->crop_top = 0;
	info->crop_left = 0;
	info->crop_width = info->img_width = w;
	info->crop_height = info->img_height = h;

	apv_info("[STREAM] width: %d, height: %d\n", w, h);

	if (w == 0 || h == 0)
		apv_err("[STREAM] wrong resolution w: %d, h: %d\n", w, h);
}

static inline bool apv_img_info_set_crop(apv_img_info *info,
	int t, int l, int w, int h)
{
	if (t < 0 || l < 0 || w <= 0 || h <= 0) {
		return false;
	}

	if ((h > info->img_height) || (t > info->img_height) ||
		(w > info->img_width) || (l > info->img_width) ||
		(l > ((int)info->img_width - w)) ||
		(t > ((int)info->img_height - h))) {
		return false;
	}

	apv_info("[STREAM] crop (l: %d, t: %d, w: %d, h: %d)\n", l, t, w, h);

	info->crop_top = t;
	info->crop_left = l;
	info->crop_width = w;
	info->crop_height = h;

	return true;
}

static inline unsigned int apv_img_info_get_width(apv_img_info *info)
{
	return info->img_width;
}

static inline unsigned int apv_img_info_get_height(apv_img_info *info)
{
	return info->img_height;
}

static inline unsigned int apv_img_info_get_crop_top(apv_img_info *info)
{
	return info->crop_top;
}

static inline unsigned int apv_img_info_get_crop_left(apv_img_info *info)
{
	return info->crop_left;
}

static inline unsigned int apv_img_info_get_crop_width(apv_img_info *info)
{
	return info->crop_width;
}

static inline unsigned int apv_img_info_get_crop_height(apv_img_info *info)
{
	return info->crop_height;
}

static inline unsigned int apv_img_info_get_total_plane_size(apv_img_info *info)
{
	return info->total_plane_size;
}

static inline unsigned int apv_img_info_get_size(apv_img_info *info, int idx)
{
	return info->size[idx];
}

static inline unsigned int apv_img_info_get_stride(apv_img_info *info, int idx)
{
	return info->stride[idx];
}

static inline unsigned int apv_img_info_get_header_size(apv_img_info *info, int idx)
{
	return info->header_size[idx];
}

static inline unsigned int apv_img_info_get_header_stride(apv_img_info *info, int idx)
{
	return info->header_stride[idx];
}

#endif /* __APV_IMG_INFO_H */

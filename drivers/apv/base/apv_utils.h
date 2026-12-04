/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/base/apv_utils.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_UTILS_H
#define __APV_UTILS_H __FILE__

#include <media/videobuf2-core.h>

#define APV_ENC_CAP_PLANE_COUNT 1
#define APV_ENC_OUT_PLANE_COUNT 2

#define APV_MAX_PLANES 3
#define APV_MIN_NUM_DPB 1
#define APV_BUF_EXTRA_SIZE 256
#define APV_MAX_DPBS 32
#define APV_MAX_BUFFERS 32
#define APV_DEC_STREAM_BUF_ALIGN 512
#define APV_ENC_STREAM_BUF_ALIGN 512
#define APV_TILE_STREAM_NUM 4
#define APV_TILE_MIN_STREAM_SIZE (2 * 1024 * 1024)  /* 2MB */
#define APV_META_SEI_NAL_SIZE_OFFSET 0x4
#define APV_INIT_FD -1

#define DEC_STRIDE_ALIGN (256)
#define ENC_STRIDE_ALIGN (16)

#define ALIGN_16 16

/* HDR */
#define HDR_MAX_WINDOWS 3
#define HDR_MAX_SCL 3
#define HDR_MAX_DISTRIBUTION 15
#define HDR_MAX_BEZIER_CURVES 15
#define HDR_MAX_WINDOWS_APV 1
#define APV_HDR10_PLUS_DATA_SIZE 1024

#define HDR10_PLUS_ADDR(base, idx) (base + ((idx) * APV_HDR10_PLUS_DATA_SIZE))

#define DpbSizeY(y) ((ALIGN(y, 8) + 3) / 4)
#define mb_height(y) (ALIGN(y, ALIGN_16))

#define APV_FMT_STREAM		(1 << 0)
#define APV_FMT_FRAME		(1 << 1)
#define APV_FMT_10BIT		(1 << 2)
#define APV_FMT_422		(1 << 3)
#define APV_FMT_SBWC		(1 << 4)
#define APV_FMT_SBWCLHFR	(1 << 5)

/* APV SBWC Lossy type */
typedef enum apv_sbwc_lossy_type {
	APV_SBWCL_HEADER_Q =	1, /* Quality priority mode */
	APV_SBWCL_HEADER_FR =	2, /* Footprint Reduction priority mode */
	APV_SBWCL_HEADER_B =	3, /* Bandwidth priority mode */
} apv_sbwc_lossy_type;


typedef struct apv_fmt {
	char *name;
	u32 fourcc;
	u32 type;
	u32 num_planes;
	u32 num_memblks;
} apv_fmt;

typedef enum apv_codec_type {
	APV_CODEC_TYPE_NONE =	-1,
	APV_CODEC_TYPE_DEC =	0,
	APV_CODEC_TYPE_ENC =	1,
} apv_codec_type;

typedef struct apv_strm_info {
	unsigned int profile;
	unsigned int level;
} apv_strm_info;

struct vb2_mem_ops *apv_mem_ops(void);

unsigned int apv_get_nonsbwc_fourcc(u32 org_format);
bool apv_is_sbwc_fourcc(u32 org_fourcc);
size_t apv_get_scratch_buf_size(u32 fourcc, u32 w, u32 h);

static inline size_t apv_get_tile_strm_buf_size(unsigned int width, unsigned int height)
{
	return MAX(APV_TILE_MIN_STREAM_SIZE, (width * height)) * APV_TILE_STREAM_NUM;
}

static inline size_t apv_get_tile_strm_delay_buf_size(unsigned int width, unsigned int height)
{
	return apv_get_tile_strm_buf_size(width, height) * 2;
}

static inline size_t apv_get_tile_strm_size_info_buf_size(unsigned int numTile)
{
	return 2 * ALIGN((((numTile * 4) / 2) + 175), ALIGN_16)
			+ 2 * ALIGN(((numTile * 4) + 175), ALIGN_16);
}

static inline unsigned int apv_get_tile_strm_size_info_y_buf_size(unsigned int numTile)
{
	return ALIGN((((numTile * 4) / 2) + 175), ALIGN_16);
}

static inline unsigned int apv_get_tile_strm_size_info_cbcr_buf_size(unsigned int numTile)
{
	return ALIGN(((numTile * 4) + 175), ALIGN_16);
}

#endif /* __APV_UTILS_H */

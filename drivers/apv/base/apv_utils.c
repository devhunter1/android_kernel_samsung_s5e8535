// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/base/apv_utils.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <media/videobuf2-dma-sg.h>

#include "apv_utils.h"
#include "apv_media.h"

#include "helper/apv_debug.h"

struct vb2_mem_ops *apv_mem_ops(void)
{
	return (struct vb2_mem_ops *)&vb2_dma_sg_memops;
}

unsigned int apv_get_nonsbwc_fourcc(u32 org_fourcc)
{
	u32 nonsbwc_fourcc = 0;

	switch (org_fourcc) {
	case V4L2_PIX_FMT_NV61N_P210_SBWC:
	case V4L2_PIX_FMT_NV61N_P210_SBWC_64:
	case V4L2_PIX_FMT_NV61N_P210_SBWC_256:
		nonsbwc_fourcc = V4L2_PIX_FMT_NV61N_P210;
		break;
	case V4L2_PIX_FMT_NV16N_P210_SBWC:
	case V4L2_PIX_FMT_NV16N_P210_SBWC_64:
	case V4L2_PIX_FMT_NV16N_P210_SBWC_256:
		nonsbwc_fourcc = V4L2_PIX_FMT_NV16N_P210;
		break;
	case V4L2_PIX_FMT_NV61M_P210_SBWC:
	case V4L2_PIX_FMT_NV61M_P210_SBWC_64:
	case V4L2_PIX_FMT_NV61M_P210_SBWC_256:
	case V4L2_PIX_FMT_NV61M_P210_SBWCL_64_FR:
		nonsbwc_fourcc = V4L2_PIX_FMT_NV61M_P210;
		break;
	case V4L2_PIX_FMT_NV16M_P210_SBWC:
	case V4L2_PIX_FMT_NV16M_P210_SBWC_64:
	case V4L2_PIX_FMT_NV16M_P210_SBWC_256:
		nonsbwc_fourcc = V4L2_PIX_FMT_NV16M_P210;
		break;
	default:
		apv_err("[SBWC] Cannot find nonsbwc fourcc: %d\n", org_fourcc);
		break;
	}

	return nonsbwc_fourcc;
}

bool apv_is_sbwc_fourcc(u32 org_fourcc)
{
	bool ret = false;

	switch (org_fourcc) {
	case V4L2_PIX_FMT_NV61N_P210_SBWC:
	case V4L2_PIX_FMT_NV61N_P210_SBWC_64:
	case V4L2_PIX_FMT_NV61N_P210_SBWC_256:
	case V4L2_PIX_FMT_NV16N_P210_SBWC:
	case V4L2_PIX_FMT_NV16N_P210_SBWC_64:
	case V4L2_PIX_FMT_NV16N_P210_SBWC_256:
	case V4L2_PIX_FMT_NV61M_P210_SBWC:
	case V4L2_PIX_FMT_NV61M_P210_SBWC_64:
	case V4L2_PIX_FMT_NV61M_P210_SBWC_256:
	case V4L2_PIX_FMT_NV61M_P210_SBWCL_64_FR:
	case V4L2_PIX_FMT_NV16M_P210_SBWC:
	case V4L2_PIX_FMT_NV16M_P210_SBWC_64:
	case V4L2_PIX_FMT_NV16M_P210_SBWC_256:
		ret = true;
		break;
	default:
		break;
	}

	return ret;
}

/* It's used only for SBWC encoding */
size_t apv_get_scratch_buf_size(u32 fourcc, u32 w, u32 h)
{
	size_t size = 0;

	switch (fourcc) {
	case V4L2_PIX_FMT_NV16N_P210:
	case V4L2_PIX_FMT_NV61N_P210:
	case V4L2_PIX_FMT_NV16M_P210:
	case V4L2_PIX_FMT_NV61M_P210:
		size = 0;
		break;
	case V4L2_PIX_FMT_NV61N_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV61N_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV61N_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV16N_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV16N_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV16N_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV61M_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV61M_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV61M_P210_SBWC_256: // SBWC, multiple of 256
	case V4L2_PIX_FMT_NV61M_P210_SBWCL_64_FR: // SBWC Lossy (Footprint Reduction)
	case V4L2_PIX_FMT_NV16M_P210_SBWC: // SBWC, multiple of 32
	case V4L2_PIX_FMT_NV16M_P210_SBWC_64: // SBWC, multiple of 64
	case V4L2_PIX_FMT_NV16M_P210_SBWC_256: // SBWC, multiple of 256
		/* E_SOURCE_FIRST_PLANE_HEADER_STRIDE = (((frame_width + 63) / 64 + 15) / 16) * 16*/
		/* #define SBWC_HEADER_STRIDE(w) ((((((w) + 63) / 64) + 15) / 16) * 16) */
		size = SBWC_HEADER_STRIDE(w) * DpbSizeY(h) * 2; /* 4:2:2 */
		break;
	default:
		break;
	}

	size = ALIGN(size, 64);

	return size;
}

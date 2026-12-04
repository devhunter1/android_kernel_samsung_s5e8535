/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/base/apv_buf.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_BUF_H
#define __APV_BUF_H __FILE__

#include <linux/types.h>
#include <media/videobuf2-v4l2.h>

#include <linux/dma-buf.h>
#include <linux/list.h>

#include "apv_utils.h"

#include "helper/apv_debug.h"

typedef enum apv_buf_flag {
	/* DST DQBUF (DEC) */
	APV_FLAG_HDR_CONTENT_LIGHT      = 0,
	APV_FLAG_HDR_DISPLAY_COLOUR     = 1,
	APV_FLAG_HDR_MAXTIX_COEFF       = 2,
	APV_FLAG_HDR_COLOUR_DESC        = 3,
	APV_FLAG_HDR_VIDEO_SIGNAL_TYPE  = 4,

	APV_FLAG_HDR_PLUS               = 6,

	APV_FLAG_IDR		            = 10,
	/* SRC DQBUF (ENC/DEC) */
	APV_FLAG_CONSUMED_ONLY		= 15,

	/* SRC DQBUF (DEC) */
	APV_FLAG_NO_SUPPORT		= 16,

	/* SRC QBUF (ENC) */
	APV_FLAG_ENC_SRC_FAKE           = 27,
	APV_FLAG_ENC_SRC_UNCOMP         = 28,
	APV_FLAG_ENC_CSD                = 29,
	/* SRC QBUF (DEC) */
	APV_FLAG_EMPTY_DATA             = 30,
	/* SRC QBUF/DQBUF (ENC/DEC) */
	APV_FLAG_LAST_FRAME             = 31,
} apv_buf_flag;

/**
 * struct apv_buf - APV buffer
 *
 */
typedef struct apv_buf {
	struct vb2_v4l2_buffer vb;
	struct list_head list;
	dma_addr_t addr[APV_MAX_PLANES];
	struct dma_buf *dmabufs[APV_MAX_PLANES];
	struct dma_buf_attachment *attachments[APV_MAX_PLANES];
	unsigned char *vir_addr[APV_MAX_PLANES];
	unsigned int cconsumed;
	unsigned int strm_offset;
	unsigned int strm_size;
	u32 flag; /* apv_buf_flag */
} apv_buf;

size_t apv_buf_get_aligned_strm_vb2_buf_size(apv_buf *buf, int align);
unsigned int apv_buf_calc_strm_size(apv_buf *buf, unsigned int consumed);
int apv_buf_calc_strm_offset(apv_buf *buf, unsigned int consumed);

static inline bool apv_buf_empty(apv_buf *buf)
{
	return (buf->strm_offset >= buf->vb.vb2_buf.planes[0].bytesused);
}

static inline void apv_buf_clear_flag(apv_buf *buf)
{
	buf->flag = 0;
}

static inline void apv_buf_set_flag(apv_buf *buf, apv_buf_flag f)
{
	buf->flag |= (1 << f);
}

static inline int apv_buf_check_flag(apv_buf *buf, apv_buf_flag f)
{
	if (buf->flag & (1 << f))
		return 1;

	return 0;
}

static inline bool apv_buf_check_d_empty_last_frame(apv_buf *buf)
{
	if (apv_buf_check_flag(buf, APV_FLAG_EMPTY_DATA) || (buf->strm_size == 0)) {
		apv_debug(2, "This buf is the dec last frame w/ no data.\n");
		return true;
	}

	return false;
}

static inline bool apv_buf_check_d_data_last_frame(apv_buf *buf)
{
	if ((apv_buf_check_flag(buf, APV_FLAG_LAST_FRAME))
		&& !(apv_buf_check_flag(buf, APV_FLAG_EMPTY_DATA))) {
		apv_debug(2, "This buf is the dec last frame w/ data.\n");
		return true;
	}

	return false;
}

static inline bool apv_buf_check_e_empty_last_frame(apv_buf *buf)
{
	if ((apv_buf_check_flag(buf, APV_FLAG_LAST_FRAME))
		&& (apv_buf_check_flag(buf, APV_FLAG_ENC_SRC_FAKE))) {
		apv_debug(2, "This buf is the enc last frame w/ no data.\n");
		return true;
	}

	return false;
}

static inline bool apv_buf_check_e_data_last_frame(apv_buf *buf)
{
	if ((apv_buf_check_flag(buf, APV_FLAG_LAST_FRAME))
		&& !(apv_buf_check_flag(buf, APV_FLAG_ENC_SRC_FAKE))) {
		apv_debug(2, "This buf is the enc last frame w/ data.\n");
		return true;
	}

	return false;
}

#endif /* __APV_BUF_H */

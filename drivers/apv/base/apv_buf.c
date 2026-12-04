// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/base/apv_buf.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_buf.h"

size_t apv_buf_get_aligned_strm_vb2_buf_size(apv_buf *buf, int align)
{
	size_t buf_size = 0, aligned_buf_size = 0;
	dma_addr_t addr = 0;
	struct vb2_buffer *vb = NULL;

	apv_debug_enter();

	if (buf) {
		vb = &buf->vb.vb2_buf;
		addr = buf->addr[0];

		apv_debug(4, "[BUFINFO] index: %d, addr: 0x%08llx\n", vb->index, addr);

		buf_size = vb->planes[0].dbuf->size;
		apv_debug(4, "[STREAM] buf_size: %zu\n", buf_size);

		aligned_buf_size = ALIGN(buf_size, align);
		apv_debug(4, "[STREAM] aligned_buf_size: %zu\n", aligned_buf_size);

		if (aligned_buf_size > buf_size) {
			apv_err("aligned_buf_size (%zu) is bigger than buf_size (%zu).\n",
				aligned_buf_size, buf_size);
			buf_size = aligned_buf_size - align;
			apv_debug(4, "[STREAM] reduced buf_size: %zu\n", buf_size);
		}
	} else {
		apv_err("buf is null\n");
	}

	apv_debug_leave();
	return buf_size;
}

unsigned int apv_buf_calc_strm_size(apv_buf *buf, unsigned int consumed)
{
	struct vb2_plane *vb_plane = &buf->vb.vb2_buf.planes[0];
	unsigned int strm_size;

	apv_debug_enter();

	/*
	 * struct v4l2_plane data_offset is included in bytesused.
	 * So the size of image is bytesused - data_offset from start of the plane.
	 * And the consumed is cumulate-decoded size.
	 */

	if (!vb_plane->bytesused || (vb_plane->bytesused == vb_plane->dbuf->size)) {
		strm_size = 0;
	} else if (vb_plane->bytesused > vb_plane->data_offset) {
		strm_size = vb_plane->bytesused - vb_plane->data_offset;
	} else {
		strm_size = vb_plane->bytesused;
		apv_err("[STREAM] invalid offset (bytesused %d, data_offset: %d)\n",
			vb_plane->bytesused, vb_plane->data_offset);
	}

	if (consumed) {
		if (strm_size >= consumed) {
			strm_size -= consumed;
		} else {
			strm_size = 0;
			apv_err("[STREAM] invalid consumed (strm_size: %d, consumed: %d)",
				strm_size, consumed);
		}
	}

	apv_debug(2, "[STREAM] strm_size: %d (addr[0]: 0x%08llx, bytesused %d, data_offset %d, consumed %d)\n",
		strm_size, buf->addr[0], vb_plane->bytesused, vb_plane->data_offset, consumed);

	apv_debug_leave();
	return strm_size;
}

int apv_buf_calc_strm_offset(apv_buf *buf, unsigned int consumed)
{
	struct vb2_plane *vb_plane = &buf->vb.vb2_buf.planes[0];
	unsigned int offset = vb_plane->data_offset;

	apv_debug_enter();

	if (consumed)
		offset += consumed;

	apv_debug(2, "[STREAM] offset: %d (addr[0]: 0x%08llx, bytesused %d, data_offset %d, consumed %d)\n",
		offset, buf->addr[0], vb_plane->bytesused, vb_plane->data_offset, consumed);

	apv_debug_leave();
	return offset;
}

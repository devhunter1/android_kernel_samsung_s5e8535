// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/base/apv_tile_composer.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <media/videobuf2-core.h>
#include <linux/time.h>

#include "apv_tile_composer.h"

#include "helper/apv_debug.h"
#include "helper/apv_perf_measure.h"

static void __apv_tile_composer_compose_tile(apv_tile_cmp_work *t_work);

static void apv_tile_composer_worker(struct work_struct *work)
{
	apv_tile_cmp_work *t_work = NULL;

	apv_debug_enter();

	t_work = container_of(work, apv_tile_cmp_work, tile_work);

	__apv_tile_composer_compose_tile(t_work);

	t_work->cb(t_work->cb_arg, t_work);

	apv_debug_leave();
}

int apv_tile_composer_init(apv_tile_composer *composer)
{
	int ret = 0;

	apv_debug_enter();

	composer->composer_wq = alloc_workqueue("apv/composer", WQ_UNBOUND|WQ_MEM_RECLAIM|WQ_HIGHPRI, 1);
	if (composer->composer_wq == NULL) {
		apv_err("failed to get work_queue, alloc_workqueue()\n");
		apv_debug_leave();
		ret = -ENOENT;
		return ret;
	}

	apv_debug_leave();

	return ret;
}

void apv_tile_composer_deinit(apv_tile_composer *composer)
{
	apv_debug_enter();

	flush_workqueue(composer->composer_wq);
	destroy_workqueue(composer->composer_wq);

	apv_debug_leave();
}

void apv_tile_composer_init_work(apv_tile_composer *composer, apv_tile_cmp_work *work)
{
	apv_debug_enter();
	INIT_WORK(&work->tile_work, apv_tile_composer_worker);
	apv_debug_leave();
}

void apv_tile_composer_queue(apv_tile_composer *composer, apv_tile_cmp_work *work)
{
	apv_debug_enter();
	queue_work(composer->composer_wq, &work->tile_work);
	apv_debug_leave();
}

void apv_tile_composer_cancel(apv_tile_composer *composer, apv_tile_cmp_work *work)
{
	apv_debug_enter();
	cancel_work_sync(&work->tile_work);
	apv_debug_leave();
}

static inline unsigned int __apv_read_le32(unsigned char *buf) {
	unsigned int value = 0;

	value = (buf[0]) | (buf[1] << 8) | (buf[2] << 16) | (buf[3] << 24);

	return value;
}

static void __apv_tile_composer_compose_tile(apv_tile_cmp_work *t_work)
{
	unsigned int n_tiles = t_work->n_row_tiles * t_work->n_col_tiles;
	apv_buf *buf = t_work->buf;

	unsigned int y_size_buf_size, cbcr_size_buf_size;
	unsigned char *single_size_buf, *p_y0_size_buf, *p_y1_size_buf, *p_cb_size_buf, *p_cr_size_buf;
	unsigned int y0_size_idx = 0, y1_size_idx = 0, cb_size_idx = 0, cr_size_idx = 0;

	unsigned int tile_buf_size;
	unsigned char *single_tile_buf, *p_y0_tile_buf, *p_y1_tile_buf, *p_cb_tile_buf, *p_cr_tile_buf;
	unsigned int y0_tile_offset = 0, y1_tile_offset = 0, cb_tile_offset = 0, cr_tile_offset = 0;

	unsigned int strm_buf_size;
	unsigned char *p_strm_buf;
	unsigned int strm_offset = 0;

	unsigned int n_y0_tiles, n_y1_tiles, n_cb_tiles, n_cr_tiles;
	unsigned int i, size;

	struct timespec64 begin;
	struct timespec64 end;
	struct timespec64 time_diff;
	unsigned int strm_cmp_time;

	apv_debug_enter();

	if (*g_perf_measure)
		ktime_get_ts64(&begin);

	apv_debug(4, "n_tiles: %d\n", n_tiles);

	y_size_buf_size = apv_get_tile_strm_size_info_y_buf_size(n_tiles);
	cbcr_size_buf_size = apv_get_tile_strm_size_info_cbcr_buf_size(n_tiles);

	apv_debug(4, "y_size_buf_size: %d\n", y_size_buf_size);
	apv_debug(4, "cbcr_size_buf_size: %d\n", cbcr_size_buf_size);

	single_size_buf = (unsigned char *)t_work->tile_strm_size_info_buf.vaddr;
	p_y0_size_buf = single_size_buf;
	p_y1_size_buf = single_size_buf + y_size_buf_size;
	p_cb_size_buf = single_size_buf + (2 * y_size_buf_size);
	p_cr_size_buf = single_size_buf + (2 * y_size_buf_size) + cbcr_size_buf_size;

	apv_debug(4, "p_y0_size_buf: 0x%08lx ~ 0x%08lx, buf_size: 0x%x\n",
		(unsigned long)p_y0_size_buf, (unsigned long)(p_y0_size_buf + y_size_buf_size - 1), y_size_buf_size);
	apv_debug(4, "p_y1_size_buf: 0x%08lx ~ 0x%08lx, buf_size: 0x%x\n",
		(unsigned long)p_y1_size_buf, (unsigned long)(p_y1_size_buf + y_size_buf_size - 1), y_size_buf_size);
	apv_debug(4, "p_cb_size_buf: 0x%08lx ~ 0x%08lx, buf_size: 0x%x\n",
		(unsigned long)p_cb_size_buf, (unsigned long)(p_cb_size_buf + cbcr_size_buf_size - 1), cbcr_size_buf_size);
	apv_debug(4, "p_cr_size_buf: 0x%08lx ~ 0x%08lx, buf_size: 0x%x\n",
		(unsigned long)p_cr_size_buf, (unsigned long)(p_cr_size_buf + cbcr_size_buf_size - 1), cbcr_size_buf_size);

	apv_debug_print_strm(6, p_y0_size_buf);
	apv_debug_print_strm(6, p_y1_size_buf);
	apv_debug_print_strm(6, p_cb_size_buf);
	apv_debug_print_strm(6, p_cr_size_buf);

	tile_buf_size = t_work->tile_strm_buf.size / APV_TILE_STREAM_NUM;
	apv_debug(4, "t_buf_size %d\n", tile_buf_size);

	single_tile_buf = (unsigned char *)t_work->tile_strm_buf.vaddr;
	p_y0_tile_buf = single_tile_buf;
	p_y1_tile_buf = single_tile_buf + tile_buf_size;
	p_cb_tile_buf = single_tile_buf + (2 * tile_buf_size);
	p_cr_tile_buf = single_tile_buf + (3 * tile_buf_size);

	apv_debug(4, "p_y0_tile_buf: 0x%08lx ~ 0x%08lx, buf_size: 0x%x\n",
		(unsigned long)p_y0_tile_buf, (unsigned long)(p_y0_tile_buf + tile_buf_size - 1), tile_buf_size);
	apv_debug(4, "p_y1_tile_buf: 0x%08lx ~ 0x%08lx, buf_size: 0x%x\n",
		(unsigned long)p_y1_tile_buf, (unsigned long)(p_y1_tile_buf + tile_buf_size - 1), tile_buf_size);
	apv_debug(4, "p_cb_tile_buf: 0x%08lx ~ 0x%08lx, buf_size: 0x%x\n",
		(unsigned long)p_cb_tile_buf, (unsigned long)(p_cb_tile_buf + tile_buf_size - 1), tile_buf_size);
	apv_debug(4, "p_cr_tile_buf: 0x%08lx ~ 0x%08lx, buf_size: 0x%x\n",
		(unsigned long)p_cr_tile_buf, (unsigned long)(p_cr_tile_buf + tile_buf_size - 1), tile_buf_size);

	apv_debug_print_strm(6, p_y0_tile_buf);
	apv_debug_print_strm(6, p_y1_tile_buf);
	apv_debug_print_strm(6, p_cb_tile_buf);
	apv_debug_print_strm(6, p_cr_tile_buf);

	p_strm_buf = buf->vir_addr[0];
	strm_buf_size = buf->vb.vb2_buf.planes[0].dbuf->size;
	apv_debug(4, "p_strm_buf: 0x%08lx ~ 0x%08lx, buf_size: 0x%x\n",
		(unsigned long)p_strm_buf, (unsigned long)(p_strm_buf + strm_buf_size - 1), strm_buf_size);

	if (p_strm_buf == NULL) {
		apv_err("p_strm_buf is NULL. Cannot compose the encoded stream.\n");
		t_work->strm_size = 0;
		return;
	}

	n_y0_tiles = __apv_read_le32(&p_y0_size_buf[y0_size_idx]);
	y0_size_idx += 4;
	n_y1_tiles = __apv_read_le32(&p_y1_size_buf[y1_size_idx]);
	y1_size_idx += 4;
	n_cb_tiles = __apv_read_le32(&p_cb_size_buf[cb_size_idx]);
	cb_size_idx += 4;
	n_cr_tiles = __apv_read_le32(&p_cr_size_buf[cr_size_idx]);
	cr_size_idx += 4;

	for (i = 0; i < n_tiles; i++) {
		apv_debug(4, "Tile number: %d\n", i + 1);

		/* Y stream copy */
		if (i % 2 == 0) {
			size = __apv_read_le32(&p_y0_size_buf[y0_size_idx]);
			y0_size_idx += 4;
			memcpy(p_strm_buf + strm_offset, p_y0_tile_buf + y0_tile_offset, size);
			apv_debug(4, "y0: memcpy(0x%lx, 0x%lx, 0x%x)\n",
				(unsigned long)(p_strm_buf + strm_offset), (unsigned long)(p_y0_tile_buf + y0_tile_offset), size);
			y0_tile_offset += size;
			strm_offset += size;
			apv_debug(4, "y0 copy done\n");
		} else {
			size = __apv_read_le32(&p_y1_size_buf[y1_size_idx]);
			y1_size_idx += 4;
			memcpy(p_strm_buf + strm_offset, p_y1_tile_buf + y1_tile_offset, size);
			apv_debug(4, "y1: memcpy(0x%lx, 0x%lx, 0x%x)\n",
				(unsigned long)(p_strm_buf + strm_offset), (unsigned long)(p_y1_tile_buf + y1_tile_offset), size);
			y1_tile_offset += size;
			strm_offset += size;
			apv_debug(4, "y1 copy done\n");
		}

		/* cb stream copy */
		size = __apv_read_le32(&p_cb_size_buf[cb_size_idx]);
		cb_size_idx += 4;
		memcpy(p_strm_buf + strm_offset, p_cb_tile_buf + cb_tile_offset, size);
		apv_debug(4, "cb: memcpy(0x%lx, 0x%lx, 0x%x)\n",
			(unsigned long)(p_strm_buf + strm_offset), (unsigned long)(p_cb_tile_buf + cb_tile_offset), size);
		cb_tile_offset += size;
		strm_offset += size;
		apv_debug(4, "cb copy done\n");

		/* cr stream copy */
		size = __apv_read_le32(&p_cr_size_buf[cr_size_idx]);
		cr_size_idx += 4;
		memcpy(p_strm_buf + strm_offset, p_cr_tile_buf + cr_tile_offset, size);
		apv_debug(4, "cr: memcpy(0x%lx, 0x%lx, 0x%x)\n",
			(unsigned long)(p_strm_buf + strm_offset), (unsigned long)(p_cr_tile_buf + cr_tile_offset), size);
		cr_tile_offset += size;
		strm_offset += size;
		apv_debug(4, "cr copy done\n");
	}

	t_work->strm_size = strm_offset;

	if (*g_perf_measure) {
		ktime_get_ts64(&end);
		time_diff = timespec64_sub(end, begin);
		strm_cmp_time = (unsigned int)(timespec64_to_ns(&time_diff) / NSEC_PER_USEC);
		apv_perf_set_strm_info(strm_offset, strm_cmp_time);
	}

	apv_debug_leave();
}

/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/base/apv_tile_composer.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_TILE_COMPOSER_H
#define __APV_TILE_COMPOSER_H __FILE__

#include <linux/workqueue.h>

#include "apv_buf.h"
#include "apv_special_buf.h"

typedef struct apv_tile_cmp_work {
	bool busy;

	unsigned int n_row_tiles;
	unsigned int n_col_tiles;

	apv_special_buf tile_strm_buf;
	apv_special_buf tile_strm_size_info_buf;

	struct work_struct tile_work;

	unsigned int id;
	void (*cb)(unsigned long arg, struct apv_tile_cmp_work *t_work);
	unsigned long cb_arg;

	apv_buf *buf;
	unsigned int error_code;
	bool last_frame_done;

	unsigned int strm_size;
} apv_tile_cmp_work;

typedef struct apv_tile_composer {
	struct workqueue_struct *composer_wq;
} apv_tile_composer;

int apv_tile_composer_init(apv_tile_composer *composer);
void apv_tile_composer_deinit(apv_tile_composer *composer);

void apv_tile_composer_init_work(apv_tile_composer *composer, apv_tile_cmp_work *work);

void apv_tile_composer_queue(apv_tile_composer *composer, apv_tile_cmp_work *work);
void apv_tile_composer_cancel(apv_tile_composer *composer, apv_tile_cmp_work *work);

#endif /* __APV_TILE_COMPOSER_H */

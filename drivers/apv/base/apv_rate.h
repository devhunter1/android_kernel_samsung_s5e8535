/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/base/apv_rate.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_RATE_H
#define __APV_RATE_H __FILE__

#include <linux/clk.h>
#include <linux/time.h>

#define APV_RATE_ARRAY_CNT 15
#define APV_RATE_DEFAULT_RATE 240

#define COL_FRAME_RATE		0
#define COL_FRAME_INTERVAL	1

#define APV_MAX_INTERVAL	(2 * USEC_PER_SEC)

typedef struct apv_rate {
	unsigned long rate;
	unsigned int idx;
	unsigned int count;
	struct timespec64 ts[APV_RATE_ARRAY_CNT];
	unsigned int ts_diff[APV_RATE_ARRAY_CNT];
} apv_rate;

static inline void apv_rate_init(apv_rate *f)
{
	f->rate = 0;
	f->idx = 0;
	f->count = 0;
}

static inline unsigned long apv_rate_get_rate(apv_rate *f)
{
	return f->rate;
}

typedef struct apv_fps {
	apv_rate parent;
} apv_fps;

static inline void apv_fps_init(apv_fps *f)
{
	apv_rate_init((apv_rate *)f);
}

static inline unsigned int apv_fps_get_rate(apv_fps *f)
{
	return apv_rate_get_rate((apv_rate *)f);
}

void apv_fps_feed_ts(apv_fps *f, u64 t);

typedef struct apv_bufps {
	apv_rate parent;
} apv_bufps;

static inline void apv_bufps_init(apv_bufps *f)
{
	apv_rate_init((apv_rate *)f);
}

static inline unsigned int apv_bufps_get_rate(apv_bufps *f)
{
	return apv_rate_get_rate((apv_rate *)f);
}

void apv_bufps_tick(apv_bufps *f);

#endif /* __APV_RATE_H */

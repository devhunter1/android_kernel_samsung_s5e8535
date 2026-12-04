// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/base/apv_rate.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_rate.h"

#include "helper/apv_debug.h"

/*
 * A framerate table determines framerate by the interval(us) of each frame.
 * Framerate is not accurate, just rough value to seperate overload section.
 * Base line of each section are selected from middle value.
 * 25fps(40000us), 40fps(25000us), 80fps(12500us)
 * 144fps(6940us), 205fps(4860us), 320fps(3125us)
 *
 * interval(us) | 0         3125          4860          6940          12500         25000        40000
 * framerate    |    480fps   |    240fps   |    180fps   |    120fps   |    60fps    |    30fps   |	24fps
 */

static unsigned long framerate_table[][2] = {
	{  24000, 40000 },
	{  30000, 25000 },
	{  60000, 12500 },
	{ 120000,  6940 },
	{ 240000,  3125 },
	{ 480000,     0 },
};

static unsigned int __apv_rate_get_avg(unsigned int *diff, unsigned int size)
{
	int i;
	unsigned int sum = 0;

	for (i = 0; i < size; i++) {
		apv_debug(5, "diff[%d] = %d\n", i, diff[i]);
		sum += diff[i];
	}

	apv_debug(5, "sum = %d, sum/size = %d\n", sum, sum / size);
	return (sum / size);
}

static unsigned long __apv_rate_get_framerate_by_interval(int interval)
{
	unsigned long (*table)[2];
	unsigned long i;
	int size;

	/* if the interval is too big (2sec), framerate set to 0 */
	if (interval > APV_MAX_INTERVAL || interval <= 0)
		return 0;

	table = framerate_table;
	size = ARRAY_SIZE(framerate_table);

	for (i = 0; i < size; i++) {
		if (interval > table[i][COL_FRAME_INTERVAL])
			return table[i][COL_FRAME_RATE];
	}

	return 0;
}

static int __apv_rate_update(apv_rate *f)
{
	unsigned int prev_idx;
	unsigned int curr_idx = f->idx;
	unsigned int curr_ts, prev_ts;
	unsigned int avg_diff;
	unsigned long new_fps;

	apv_debug_enter();

	f->count = (f->count == (APV_RATE_ARRAY_CNT + 1))? f->count:(f->count + 1);
	f->idx = (f->idx + 1) % APV_RATE_ARRAY_CNT;

	if (f->count == 1)
		return 0;

	prev_idx = (curr_idx == 0)? (APV_RATE_ARRAY_CNT - 1):(curr_idx - 1);

	curr_ts = (unsigned int)(timespec64_to_ns(&f->ts[curr_idx]) / NSEC_PER_USEC); /* NSEC_PER_USEC = 1,000 */
	prev_ts = (unsigned int)(timespec64_to_ns(&f->ts[prev_idx]) / NSEC_PER_USEC);

	if (curr_ts >= prev_ts) {
		f->ts_diff[prev_idx] = curr_ts - prev_ts;
		apv_debug(5, "f->ts_diff[prev_idx] = %d\n", f->ts_diff[prev_idx]);
	} else {
		apv_debug(5, "current[%d] ts (%d) is less than prev[%d] ts (%d)\n", curr_idx, curr_ts, prev_idx, prev_ts);
		f->ts_diff[prev_idx] = 0;
	}

	if (f->count == (APV_RATE_ARRAY_CNT + 1)) {
		avg_diff = __apv_rate_get_avg(f->ts_diff, APV_RATE_ARRAY_CNT);
		new_fps = __apv_rate_get_framerate_by_interval(avg_diff);
		if (new_fps != f->rate) {
			f->rate = new_fps;
			apv_debug(5, "avg_diff = %d (ms)\n", avg_diff);
			apv_debug(5, "f->rate = %lu (fps)\n", f->rate);

			apv_debug_leave();
			return 1;
		}
	}

	apv_debug_leave();
	return 0;
}

void apv_fps_feed_ts(apv_fps *f, u64 t)
{
	apv_rate *freq = (apv_rate *)f;

	apv_debug_enter();

	freq->ts[freq->idx].tv_sec = t / NSEC_PER_SEC;
	freq->ts[freq->idx].tv_nsec = (t - (freq->ts[freq->idx].tv_sec * NSEC_PER_SEC));
	apv_debug(5, "timestamp = %lld\n", t);

	__apv_rate_update(freq);
	apv_debug(5, "Frame rate = %lu (fps)\n", freq->rate);

	apv_debug_leave();
}

void apv_bufps_tick(apv_bufps *f)
{
	apv_rate *freq = (apv_rate *)f;
	unsigned int curr_time;

	apv_debug_enter();

	ktime_get_ts64(&freq->ts[freq->idx]);
	curr_time = (unsigned int)(timespec64_to_ns(&freq->ts[freq->idx]) / NSEC_PER_USEC);
	apv_debug(5, "curr_time = %d\n", curr_time);

	__apv_rate_update(freq);

	apv_debug(5, "Buffer rate = %lu (bufps)\n", freq->rate);

	apv_debug_leave();
}
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/helper/apv_perf_measure.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_perf_measure.h"

extern unsigned int *g_perf_option;
extern apv_perf *g_perf;

static void __apv_measure_init(void);
static void __apv_measure_deinit(void);

static void __apv_measure_on(void);
static void __apv_measure_off(void);
static void __apv_measure_store(void);

void apv_perf_init(void)
{
	dev_err(g_perf->device, "apv_perf_init is called.\n");

	g_perf->new_start = false;
	g_perf->toggle = false;
	g_perf->count = 0;

	__apv_measure_init();
}

void apv_perf_deinit(void)
{
	dev_err(g_perf->device, "apv_perf_deinit is called.\n");

	__apv_measure_deinit();
}

void apv_perf_measure_on(void)
{
	struct timespec64 time_diff;

	if (g_perf->toggle) {
		ktime_get_ts64(&g_perf->end);

		time_diff = timespec64_sub(g_perf->end, g_perf->begin);
		g_perf->data.cur.i2n_diff = (unsigned int)(timespec64_to_ns(&time_diff) / NSEC_PER_USEC);
		g_perf->toggle = false;
	}

	g_perf->new_start = true;
	g_perf->count++;

	__apv_measure_on();

	ktime_get_ts64(&g_perf->begin);
}

void apv_perf_measure_off(void)
{
	struct timespec64 time_diff;

	if ((g_perf->new_start) && (g_perf->count > 0)) {
		ktime_get_ts64(&g_perf->end);

		__apv_measure_off();

		time_diff = timespec64_sub(g_perf->end, g_perf->begin);
		g_perf->data.cur.n2i_diff = (unsigned int)(timespec64_to_ns(&time_diff) / NSEC_PER_USEC);

		g_perf->toggle = true;

		ktime_get_ts64(&g_perf->begin);
	}

	g_perf->new_start = false;
}

void apv_perf_set_data(unsigned int r, unsigned c, unsigned int s)
{
	g_perf->data.cur.row_tiles = r;
	g_perf->data.cur.col_tiles = c;
	g_perf->data.cur.strm_size = s;
	g_perf->data.cur.strm_cmp_time = 0;
	__apv_measure_store();
}

void apv_perf_set_tiles(unsigned int r, unsigned c)
{
	g_perf->data.cur.row_tiles = r;
	g_perf->data.cur.col_tiles = c;
}

void apv_perf_set_strm_info(unsigned int s, unsigned int t)
{
	g_perf->data.cur.strm_size = s;
	g_perf->data.cur.strm_cmp_time = t;
	__apv_measure_store();
}

/* need to add implementation below */

static void __apv_measure_init(void) {}
static void __apv_measure_deinit(void) {}

static void __apv_measure_on(void) {}
static void __apv_measure_off(void) {}
static void __apv_measure_store(void) {}

void apv_perf_probe(struct device *device, void __iomem *regs_base)
{
	g_perf->device = device;
	g_perf->regs_base = regs_base;
}

void apv_perf_result(struct seq_file *s) {}

/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/helper/apv_perf_measure.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_PERF_MEASURE_H
#define __APV_PERF_MEASURE_H __FILE__

#include <linux/clk.h>
#include <linux/time.h>
#include <linux/io.h>
#include <linux/seq_file.h>
#include <linux/device.h>
#include <linux/platform_device.h>

#define PERF_NUM_FRAMES 50

typedef struct apv_perf_item {
	unsigned int n2i_diff;
	unsigned int i2n_diff;
	unsigned int hwfw_cycle;
	unsigned int hw_cycle;

	unsigned int Cycle0;
	unsigned int Request0;
	unsigned int Data0;
	unsigned int Busy0;
	unsigned int Latency0;
	unsigned int RRblock0;
	unsigned int RDblock0;

	unsigned int Cycle1;
	unsigned int Request1;
	unsigned int Data1;
	unsigned int Busy1;
	unsigned int Latency1;
	unsigned int RRblock1;
	unsigned int RDblock1;

	unsigned int row_tiles;
	unsigned int col_tiles;
	unsigned int strm_size;
	unsigned int strm_cmp_time;
} apv_perf_item;

typedef struct apv_perf_data {
	unsigned int count_A;

	apv_perf_item cur;

	apv_perf_item arr[PERF_NUM_FRAMES];
} apv_perf_data;

typedef struct apv_perf {
	struct device *device;
	void __iomem *regs_base;

	void __iomem *regs_base0;
	void __iomem *regs_base1;

	struct timespec64 begin;
	struct timespec64 end;

	bool new_start;
	bool toggle;
	int count;

	apv_perf_data data;
} apv_perf;

void apv_perf_probe(struct device *device, void __iomem *regs_base);

void apv_perf_init(void);
void apv_perf_deinit(void);

void apv_perf_measure_on(void);
void apv_perf_measure_off(void);

void apv_perf_set_data(unsigned int r, unsigned c, unsigned int s);
void apv_perf_set_tiles(unsigned int r, unsigned c);
void apv_perf_set_strm_info(unsigned int s, unsigned int t);

void apv_perf_result(struct seq_file *s);

#endif /* __APV_PERF_MEASURE_H */

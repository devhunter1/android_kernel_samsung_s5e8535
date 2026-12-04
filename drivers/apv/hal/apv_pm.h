/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/hal/apv_pm.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_PM_H
#define __APV_PM_H __FILE__

#include <linux/types.h>
#include <linux/spinlock.h>
#include <linux/clk.h>
#include <linux/io.h>

#include "apv_platdata.h"

#include "helper/apv_debugfs.h"

typedef struct apv_pm {
	atomic_t pwr_ref;
	atomic_t clk_ref;

	int clock_on_steps;
	int clock_off_steps;

	void (*pm_callback)(unsigned long arg, const char *fmt);
	unsigned long pm_callback_arg;

	struct clk *clock;
	spinlock_t slock; /* for locking clock on/off operation */

	struct device *device;
	void __iomem *regs_base;
} apv_pm;

void apv_pm_probe(apv_pm *pm, 	struct device *device, apv_platdata *p, apv_debugfs *d);
void apv_pm_remove(apv_pm *pm);

void apv_pm_set_cb(apv_pm *pm, void (*cb)(unsigned long, const char *), unsigned long cb_arg);

int apv_pm_init(apv_pm *pm);
int apv_pm_deinit(apv_pm *pm);

#if 0
int apv_pm_clock_on(apv_pm *pm);
int apv_pm_clock_off(apv_pm *pm);
#endif

static inline int apv_pm_get_pwr_ref_cnt(apv_pm *pm)
{
	return atomic_read(&pm->pwr_ref);
}

#if 0
static inline int apv_pm_get_clk_ref_cnt(apv_pm *pm)
{
	return atomic_read(&pm->clk_ref);
}
#endif

#endif /* __APV_PM_H */

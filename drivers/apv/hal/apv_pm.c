// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/hal/apv_pm.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/pm_runtime.h>

#include "apv_pm.h"
#include "apv_regs_api.h"

#include "helper/apv_debug.h"

#define APV_CLOCK_NAME "aclk_apv"

void apv_pm_probe(apv_pm *pm, struct device *device, apv_platdata *p, apv_debugfs *d)
{
	pm->device = device;
	pm_runtime_enable(pm->device);
}

void apv_pm_remove(apv_pm *pm)
{
	pm_runtime_disable(pm->device);
}

void apv_pm_set_cb(apv_pm *pm, void (*cb)(unsigned long, const char *), unsigned long cb_arg)
{
	pm->pm_callback = cb;
	pm->pm_callback_arg = cb_arg;
}

int apv_pm_init(apv_pm *pm)
{
	int ret;

	apv_debug_enter();

	atomic_set(&pm->pwr_ref, 0);
	atomic_set(&pm->clk_ref, 0);

	pm->clock_on_steps = 0;
	pm->clock_off_steps = 0;

	apv_debug(2, "power on\n");
	ret = pm_runtime_get_sync(pm->device);
	if (ret < 0) {
		apv_err("APV pm_runtime_get_sync() fail.\n");
		pm->pm_callback(pm->pm_callback_arg, "APV pm_runtime_get_sync() fail.\n");
		goto err_power_on;
	}

	pm->clock = clk_get(pm->device, APV_CLOCK_NAME);
	if (IS_ERR(pm->clock)) {
		ret = -ENOENT;
		goto err_clk_get;
	}

	ret = clk_prepare(pm->clock);
	if (ret) {
		apv_err("APV clk_prepare() fail.\n");
		goto err_clk_prepare;
	}

	spin_lock_init(&pm->slock);

	atomic_inc(&pm->pwr_ref);

	apv_debug_leave();
	return 0;

err_clk_prepare:
	clk_put(pm->clock);
err_clk_get:
err_power_on:
	apv_debug_leave();
	return ret;
}

int apv_pm_deinit(apv_pm *pm)
{
	int ret;

	apv_debug_enter();

	clk_unprepare(pm->clock);
	clk_put(pm->clock);

	ret = pm_runtime_put_sync(pm->device);
	if (ret < 0) {
		apv_err("APV pm_runtime_put_sync() fail.\n");
		pm->pm_callback(pm->pm_callback_arg, "APV pm_runtime_put_sync() fail.\n");
		apv_debug_leave();
		return ret;
	}
	apv_debug(2, "power off\n");

	atomic_dec(&pm->pwr_ref);

	apv_debug_leave();
	return ret;
}

#if 0
int apv_pm_clock_on(apv_pm *pm)
{
	unsigned long flags;
	int ret = 0;
	int clk_ref;

	apv_debug_enter();

	apv_debug(8, "lock: pm->slock\n");
	spin_lock_irqsave(&pm->slock, flags);

	pm->clock_on_steps = 1;
	clk_ref = atomic_read(&pm->clk_ref);

	pm->clock_on_steps |= 0x1 << 1;
	pm->clock_on_steps |= 0x1 << 2;
	ret = apv_wait_pending(pm->device);
	if (ret != 0) {
		pm->pm_callback(pm->pm_callback_arg);
		goto err_pm_clock_on;
	}
	pm->clock_on_steps |= 0x1 << 3;

	pm->clock_on_steps |= 0x1 << 4;

	pm->clock_on_steps |= 0x1 << 6;
	ret = clk_enable(pm->clock);
	if (ret < 0) {
		pm->pm_callback(pm->pm_callback_arg);
		goto err_pm_clock_on;
	}

	pm->clock_on_steps |= 0x1 << 7;
	atomic_inc_return(&pm->clk_ref);

	pm->clock_on_steps |= 0x1 << 8;
	clk_ref = atomic_read(&pm->clk_ref);

err_pm_clock_on:
	spin_unlock_irqrestore(&pm->slock, flags);
	apv_debug(8, "unlock: pm->slock\n");

	apv_debug_leave();
	return ret;
}

int apv_pm_clock_off(apv_pm *pm)
{
	unsigned long flags;
	int clk_ref;

	apv_debug_enter();

	apv_debug(8, "lock: pm->slock\n");
	spin_lock_irqsave(&pm->slock, flags);

	pm->clock_off_steps = 1;
	atomic_dec_return(&pm->clk_ref);

	pm->clock_off_steps |= 0x1 << 1;
	clk_ref = atomic_read(&pm->clk_ref);

	if (clk_ref < 0) {
		atomic_set(&pm->clk_ref, 0);
		pm->clock_off_steps |= 0x1 << 2;
	} else {
		pm->clock_off_steps |= 0x1 << 3;
		clk_disable(pm->clock);

		pm->clock_off_steps |= 0x1 << 4;
	}

	pm->clock_off_steps |= 0x1 << 7;
	clk_ref = atomic_read(&pm->clk_ref);

	spin_unlock_irqrestore(&pm->slock, flags);
	apv_debug(8, "unlock: pm->slock\n");

	apv_debug_leave();
	return 0;
}
#endif

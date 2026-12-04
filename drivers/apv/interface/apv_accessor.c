// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/interface/apv_accessor.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_accessor.h"

static void __apv_accessor_reset(apv_accessor *accessor)
{
	memset(&accessor->com_regs, 0, sizeof(apv_com_regs));
}

void apv_accessor_probe(apv_accessor *accessor, struct device *dev, void __iomem *base,
	apv_mem_manager *mm, apv_qos_manager *qm, apv_platdata *p, apv_debugfs *d, apv_pm *pm,
	bool is_inst)
{
	apv_task_owner_probe((apv_task_owner *)accessor, p, d, pm, is_inst);

	accessor->device = dev;

	accessor->regs_base = base;

	accessor->mem_manager = mm;
	accessor->qos_manager = qm;

	__apv_accessor_reset(accessor);
}

void apv_accessor_remove(apv_accessor *accessor)
{
	apv_task_owner_remove((apv_task_owner *)accessor);
}

void apv_accessor_init(apv_accessor *accessor)
{
	__apv_accessor_reset(accessor);
}

void apv_accessor_deinit(apv_accessor *accessor)
{
	__apv_accessor_reset(accessor);
}

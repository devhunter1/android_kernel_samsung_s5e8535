/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/interface/apv_accessor.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_ACCESSOR_H
#define __APV_ACCESSOR_H __FILE__

#include <linux/io.h>

#include "control/apv_task_owner.h"
#include "hal/apv_pm.h"
#include "base/apv_mem_manager.h"
#include "base/apv_special_buf.h"
#include "helper/apv_qos_manager.h"

typedef struct apv_accessor {
	apv_task_owner parent;

	struct device *device;

	void __iomem *regs_base;

	apv_mem_manager *mem_manager;
	apv_qos_manager *qos_manager;

	apv_com_regs com_regs;
	apv_special_buf ctx_buf;
} apv_accessor;

void apv_accessor_probe(apv_accessor *accessor, struct device *dev, void __iomem *base,
	apv_mem_manager *mm, apv_qos_manager *qm, apv_platdata *p, apv_debugfs *d, apv_pm *pm,
	bool is_inst);
void apv_accessor_remove(apv_accessor *accessor);

void apv_accessor_init(apv_accessor *accessor);
void apv_accessor_deinit(apv_accessor *accessor);

#endif /* __APV_ACCESSOR_H */

/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/control/apv_isr.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_ISR_H
#define __APV_ISR_H __FILE__

#include <linux/interrupt.h>

#include "apv_butler.h"
#include "apv_scheduler.h"

#include "hal/apv_object.h"
#include "hal/apv_pm.h"

typedef struct apv_isr {
	apv_object parent;

	void __iomem *regs_base;

	apv_butler *butler;
	apv_scheduler *scheduler;
} apv_isr;

void apv_isr_probe(apv_isr *isr, apv_butler *b, apv_scheduler *s, void __iomem *rb,
	apv_platdata *p, apv_debugfs *d, apv_pm *pm);
void apv_isr_remove(apv_isr *isr);

void apv_isr_init(apv_isr *isr);
void apv_isr_deinit(apv_isr *isr);

irqreturn_t apv_top_half_irq(int irq, void *priv);
irqreturn_t apv_irq(int irq, void *priv);

#endif /* __APV_ISR_H */

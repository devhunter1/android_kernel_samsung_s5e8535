/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) 2019 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Header file for SAMSUNG DSIMFC CAL
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __SAMSUNG_DSIMFC_CAL_H__
#define __SAMSUNG_DSIMFC_CAL_H__

/* TODO: Delete */
#if IS_ENABLED(CONFIG_SOC_S5E9965)
#include "cal_ts/regs-dsimfc.h"
#elif IS_ENABLED(CONFIG_SOC_S5E9955)
#include "cal_sl/regs-dsimfc.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8855)
#include "cal_st/regs-dsimfc.h"
#elif IS_ENABLED(CONFIG_SOC_S5E9945)
#include "cal_rt/regs-dsimfc.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8865)
#include "cal_tr/regs-dsimfc.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8535)
#include "cal_rc/regs-dsimfc.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8365)
#include "cal_tl/regs-dsimfc.h"
#endif

#if IS_ENABLED(CONFIG_EXYNOS_DMA_DSIMFC)
struct dsimfc_config {
	u8 di;
	u32 size;
	u32 unit;
	dma_addr_t buf;
	u8 done;
};

/* DSIMFC CAL APIs exposed to DSIMFC driver */
void dsimfc_regs_desc_init(void __iomem *regs, const char *name,
		unsigned int id);
void dsimfc_reg_init(u32 id);
void dsimfc_reg_set_config(u32 id, struct dsimfc_config *config);
void dsimfc_reg_irq_enable(u32 id);
int dsimfc_reg_deinit(u32 id, bool reset);
void dsimfc_reg_set_start(u32 id);

/* DMA_DSIMFC DEBUG */
void __dsimfc_dump(u32 id, void __iomem *regs);

/* DMA_DSIMFC interrupt handler */
u32 dsimfc_reg_get_irq_and_clear(u32 id);

#endif

#endif /* __SAMSUNG_DSIMFC_CAL_H__ */

/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Header file for SAMSUNG DQE CAL
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __SAMSUNG_DQE_CAL_H__
#define __SAMSUNG_DQE_CAL_H__

#include <linux/types.h>

/* TODO: Delete */
#if IS_ENABLED(CONFIG_SOC_S5E9965)
#include "cal_ts/regs-dqe.h"
#elif IS_ENABLED(CONFIG_SOC_S5E9955)
#include "cal_sl/regs-dqe.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8855)
#include "cal_st/regs-dqe.h"
#elif IS_ENABLED(CONFIG_SOC_S5E9945)
#include "cal_rt/regs-dqe.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8865)
#include "cal_tr/regs-dqe.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8535)
#include "cal_rc/regs-dqe.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8365)
#include "cal_tl/regs-dqe.h"
#endif

struct dqe_regs {
	void __iomem *dqe_base_regs;
	void __iomem *edma_base_regs;
};

enum dqe_reg_type {
	DQE_REG_GAMMA_MATRIX,
	DQE_REG_DISP_DITHER,
	DQE_REG_CGC_DITHER,
	DQE_REG_CGC_CON,
	DQE_REG_CGC_DMA,
	DQE_REG_CGC,
	DQE_REG_DEGAMMA,
	DQE_REG_REGAMMA,
	DQE_REG_HSC,
	DQE_REG_ATC,
	DQE_REG_SCL,
	DQE_REG_DE,
	DQE_REG_LPD,
	DQE_REG_RCD,
	DQE_REG_LINEAR_MATRIX,
	DQE_REG_MAX,
};

enum dqe_reg_hsc_opt {
	DQE_REG_HSC_CON,
	DQE_REG_HSC_POLY,
	DQE_REG_HSC_GAIN,
	DQE_REG_HSC_MAX,
};

enum dqe_reg_cgc_opt {
	DQE_REG_CGC_R,
	DQE_REG_CGC_G,
	DQE_REG_CGC_B,
	DQE_REG_CGC_MAX,
};

enum dqe_reg_bpc_slot {
	DQE_REG_BPC_10	= 0,
	DQE_REG_BPC_8,
	DQE_REG_BPC_MAX,
};

struct dqe_reg_rect {
	u32 width;
	u32 height;
};

void __dqe_dump(u32 id, struct dqe_regs *regs, bool en_lut);
u32 dqe_reg_get_version(u32 id);
u32 dqe_reg_get_lut(u32 id, enum dqe_reg_type type, u32 index, u32 opt);
void dqe_reg_set_lut(u32 id, enum dqe_reg_type type, u32 index, u32 value, u32 opt);
void dqe_reg_set_lut_on(u32 id, enum dqe_reg_type type, u32 on);
void dqe_regs_desc_init(u32 id, void __iomem *regs, const char *name,
		enum dqe_regs_type type);
void dqe_reg_init(u32 id, struct dqe_reg_rect *in, struct dqe_reg_rect *out);
void dqe_reg_set_rcd_en(u32 id, bool en);
#endif /* __SAMSUNG_DQE_CAL_H__ */

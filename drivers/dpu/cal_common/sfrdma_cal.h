/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Header file for SAMSUNG SFRDMA CAL
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __SAMSUNG_SFRDMA_CAL_H__
#define __SAMSUNG_SFRDMA_CAL_H__

#include <exynos_panel.h>
#include <cal_config.h>

/* TODO: Delete */
#if IS_ENABLED(CONFIG_SOC_S5E9965)
#include "cal_ts/regs-sfrdma.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8865)
#include "cal_tr/regs-sfrdma.h"
#elif IS_ENABLED(CONFIG_SOC_S5E9955)
#include "cal_sl/regs-sfrdma.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8535)
#include "cal_rc/regs-sfrdma.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8365)
#include "cal_tl/regs-sfrdma.h"
#endif

#define SFRDMA_MAX_DATASPACE_CNT 2048
#define DPUB_OFFSET 5

enum sfrdma_mode {
	SFRDMA_MODE_CGC = 0,
	SFRDMA_MODE_RSVD0,
	SFRDMA_MODE_RSVD1,
	SFRDMA_MODE_SFR,
	SFRDMA_MODE_MAX,
};

/*
 * SFRDMA HEADER IP OFFSET [21:16]
 *
 * [21] 0:DPUF 1:DPUB
 * [20:16] refer HDD
 *
 * subip changed idx [21] + [17:16]
 */
enum sfrdma_subip {
	/* DPUF */
	SFRDMA_SUBIP_DPU_DMA = 0x0,
	SFRDMA_SUBIP_DPP,
	SFRDMA_SUBIP_SCL_COEF,
	SFRDMA_SUBIP_SRAMC,
	SFRDMA_SUBIP_HDR_COMM,
	SFRDMA_SUBIP_HDR_LSI,
	SFRDMA_SUBIP_HDR_MCD,
	SFRDMA_SUBIP_DPUF_MAX,

	/* DPUB */
	SFRDMA_SUBIP_DPUB_OFFSET = (1 << DPUB_OFFSET),
	SFRDMA_SUBIP_DECON_MAIN = SFRDMA_SUBIP_DPUB_OFFSET,
	SFRDMA_SUBIP_DECON_WIN,
	SFRDMA_SUBIP_DECON_SUB0,
	SFRDMA_SUBIP_DECON_SUB1,
	SFRDMA_SUBIP_DECON0_WINCON,
	SFRDMA_SUBIP_DECON1_WINCON,
	SFRDMA_SUBIP_DECON2_WINCON,
	SFRDMA_SUBIP_DECON3_WINCON,
	SFRDMA_SUBIP_DQE0,
	SFRDMA_SUBIP_DQE1,
	SFRDMA_SUBIP_AIQE0, /* 0x3A */
	SFRDMA_SUBIP_AIQE0_VGEN,
	SFRDMA_SUBIP_AIQE1,
	SFRDMA_SUBIP_AIQE1_VGEN,
	SFRDMA_SUBIP_DPUB_MAX,

	/* Reserved */
	SFRDMA_SUBIP_MAX = SFRDMA_SUBIP_DPUB_MAX,
};

/*
 * SFRDMA HEADER ID OFFSET [15:12]
 *
 * [15:12]
 * - Refer HDD
 */

enum sfrdma_subip_type {
	SFRDMA_SUBIP_ID_TYPE_NONE = 0,
	SFRDMA_SUBIP_ID_TYPE_ID,
	SFRDMA_SUBIP_ID_TYPE_LAYER,
	SFRDMA_SUBIP_ID_TYPE_MAX,
};

int sfrdma_reg_write(int id, u32 offset, u32 val, enum sfrdma_subip type);

#if defined(_SFRDMA_REGS_H_)
int sfrdma_reg_init(u32 id, void __iomem *reg, bool en);
void sfrdma_reg_register(u32 id, void *data, dma_addr_t addr,
			enum sfrdma_mode mode, u32 size, bool en);
int sfrdma_reg_update(u32 decon_id);
void sfrdma_reg_set_switch(bool en, enum sfrdma_mode mode);
void sfrdma_reg_set_external_connect(bool en);
void sfrdma_reg_clear(int id, u32 clear_mask);
void *sfrdma_reg_get_vaddr(u32 id, enum sfrdma_mode mode);
dma_addr_t sfrdma_reg_get_paddr(u32 id, enum sfrdma_mode mode);
void sfrdma_reg_enable_flag(u32 id, enum sfrdma_mode mode);
void sfrdma_reg_dump(void);
#else
static inline int sfrdma_reg_init(u32 id, void __iomem *reg, bool en) { return -EPERM; }
static inline void sfrdma_reg_register(u32 id, void *data, dma_addr_t addr,
				enum sfrdma_mode mode, u32 size, bool en) {}
static inline int sfrdma_reg_update(u32 decon_id) { return 0; }
static inline void sfrdma_reg_set_switch(bool en, enum sfrdma_mode mode) {}
static inline void sfrdma_reg_set_external_connect(bool en) {}
static inline void sfrdma_reg_clear(int id, u32 clear_mask) {}
static inline void *sfrdma_reg_get_vaddr(u32 id, enum sfrdma_mode mode) { return NULL; }
static inline dma_addr_t sfrdma_reg_get_paddr(u32 id, enum sfrdma_mode mode) { return 0; };
static inline void sfrdma_reg_enable_flag(u32 id, enum sfrdma_mode mode) {}
static inline void sfrdma_reg_dump(void) {}
#endif

#endif /* __SAMSUNG_SFRDMA_CAL_H__ */

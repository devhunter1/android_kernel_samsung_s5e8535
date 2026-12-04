/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Header file for SAMSUNG DPUF CAL incl. SYSREG, PMU
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __SAMSUNG_DPUF_CAL_H__
#define __SAMSUNG_DPUF_CAL_H__

#include <cal_config.h>
#include <dpp_cal.h>

#if IS_ENABLED(CONFIG_SOC_S5E9965)
#include "cal_ts/regs-dpuf.h"
#elif IS_ENABLED(CONFIG_SOC_S5E9955)
#include "cal_sl/regs-dpuf.h"
#endif

struct dpp_dpuf_resource {
	u8 check;
	u32 sajc;
	u32 sbwc;
	u32 rot;
	u32 scl;
	u32 itp_csc;
	u32 sramc; /* sranm controller count */
	u32 sram_w; /* sram unit (x80bit)  */
	u32 sram; /* total sram count */
};


enum dpuf_regs_type {
	REGS_DPUF_SYSREG = 0,
	REGS_DPUF_SRAMC,
	REGS_DPUF_PMU,
	REGS_DPUF_ECU,
	REGS_DPUF_TYPE_MAX
};

#if defined(_REGS_DPUF_H)
void dpuf_regs_desc_init(void __iomem *reg_base, const char *name,
			 enum dpuf_regs_type type, unsigned int id);
int dpuf_reg_check_resource(int fid,
			    const struct dpp_params_info *p,
			    struct dpp_dpuf_req_rsc *req_rsc,
			    unsigned long attr);
u32 dpuf_reg_get_apg_mask(u32 id, u32 dpu_id);
void dpuf_reg_set_apg_mask(u32 id, u32 dpu_id, bool enable);
void dpuf_reg_apg_enable(u32 id, bool enable);
void dpuf_reg_apg_reinit(u32 id);
void dpuf_reg_ecu_start_apg_mon(u32 id);
u32 dpuf_reg_ecu_finish_apg_mon(u32 id);
#else
#define MAX_DPUF_CNT 1
int __dpp_check(u32 id, const struct dpp_params_info *p, unsigned long attr);
static inline void dpuf_regs_desc_init(void __iomem *reg_base, const char *name,
			 enum dpuf_regs_type type, unsigned int id) {}
static inline int dpuf_reg_check_resource(int fid,
			    const struct dpp_params_info *p,
			    struct dpp_dpuf_req_rsc *req_rsc,
			    unsigned long attr) { return __dpp_check(fid, p, attr); }
static inline u32 dpuf_reg_get_apg_mask(u32 id, u32 dpu_id) {return 0;}
static inline void dpuf_reg_set_apg_mask(u32 id, u32 dpu_id, bool enable) {}
static inline void dpuf_reg_apg_enable(u32 id, bool enable) {}
static inline void dpuf_reg_ecu_start_apg_mon(u32 id) {}
static inline u32 dpuf_reg_ecu_finish_apg_mon(u32 id) {return 0;}
static inline void dpuf_reg_apg_reinit(u32 id) {}
#endif

#endif /* __SAMSUNG_DPUF_CAL_H__ */

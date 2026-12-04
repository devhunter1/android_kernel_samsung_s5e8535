/* SPDX-License-Identifier: GPL-2.0-only
 *
 * regs-dpuf.h
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Register definition file for DPUF block control
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef _REGS_DPUF_H
#define _REGS_DPUF_H

#define MAX_DPUF_CNT 2
enum dpuf_regs_id { REGS_DPUF0_ID = 0, REGS_DPUF1_ID, REGS_DPUF_ID_MAX };

/* ======= SYSREG ===== */
#define DPUF_MERGER_PACTIVE_MASK0	   0x700
#define PACT_QE_MMU_DPUF		   BIT(28)
#define PACT_QE_D2_DPUF			   BIT(27)
#define PACT_QE_D1_DPUF			   BIT(26)
#define PACT_QE_D0_DPUF			   BIT(25)
#define PACT_LH_INT_COMB_DPUF		   BIT(24)
#define PACT_SYSMMU_S0_PMMU2_DPUF	   BIT(23)
#define PACT_SYSMMU_S0_PMMU1_DPUF	   BIT(22)
#define PACT_SYSMMU_S0_PMMU0_DPUF	   BIT(21)
#define PACT_SYSMMU_S0_DPUF		   BIT(20)
#define PACT_PPMU_D0_DPUB		   BIT(19)
#define PACT_PPMU_D1_DPUF		   BIT(18)
#define PACT_PPMU_D0_DPUF		   BIT(17)
#define PACT_SLH_AXI_MI_LP_DPUB_DPUF	   BIT(16)
#define PACT_LH_AST_SI_G_PPMU_DPUF	   BIT(15)
#define PACT_LH_AXI_SI_D1_DPUF		   BIT(14)
#define PACT_LH_AXI_SI_D0_DPUF		   BIT(13)
#define PACT_LH_AXI_MI_LD0_DPUB_DPUF	   BIT(12)
#define PACT_LH_AST_SI_OTF_FCMD0_DPUF_DPUB BIT(11)
#define PACT_LH_AST_SI_OTF_CGC0_DPUF_DPUB  BIT(10)
#define PACT_LH_AST_SI_OTF7_DPUF_DPUB	   BIT(9)
#define PACT_LH_AST_SI_OTF6_DPUF_DPUB	   BIT(8)
#define PACT_LH_AST_SI_OTF5_DPUF_DPUB	   BIT(7)
#define PACT_LH_AST_SI_OTF4_DPUF_DPUB	   BIT(6)
#define PACT_LH_AST_SI_OTF3_DPUF_DPUB	   BIT(5)
#define PACT_LH_AST_SI_OTF2_DPUF_DPUB	   BIT(4)
#define PACT_LH_AST_SI_OTF1_DPUF_DPUB	   BIT(3)
#define PACT_LH_AST_SI_OTF0_DPUF_DPUB	   BIT(2)
#define PACT_LH_AST_MI_OTF0_DPUB_DPUF	   BIT(1)
#define PACT_DPUF			   BIT(0)

#define DPUF_MERGER_WAKEUP_MASK0	   0x710
#define WAKEUP_INST_OFF_REQ_L7		   BIT(31)
#define WAKEUP_INST_OFF_REQ_L6		   BIT(30)
#define WAKEUP_INST_OFF_REQ_L5		   BIT(29)
#define WAKEUP_INST_OFF_REQ_L4		   BIT(28)
#define WAKEUP_INST_OFF_REQ_L3		   BIT(27)
#define WAKEUP_INST_OFF_REQ_L2		   BIT(26)
#define WAKEUP_INST_OFF_REQ_L1		   BIT(25)
#define WAKEUP_INST_OFF_REQ_L0		   BIT(24)
#define WAKEUP_SHD_UP_EN_L7		   BIT(23)
#define WAKEUP_SHD_UP_EN_L6		   BIT(22)
#define WAKEUP_SHD_UP_EN_L5		   BIT(21)
#define WAKEUP_SHD_UP_EN_L4		   BIT(20)
#define WAKEUP_SHD_UP_EN_L3		   BIT(19)
#define WAKEUP_SHD_UP_EN_L2		   BIT(18)
#define WAKEUP_SHD_UP_EN_L1		   BIT(17)
#define WAKEUP_SHD_UP_EN_L0		   BIT(16)
#define WAKEUP_FRM_PROC_L7		   BIT(15)
#define WAKEUP_FRM_PROC_L6		   BIT(14)
#define WAKEUP_FRM_PROC_L5		   BIT(13)
#define WAKEUP_FRM_PROC_L4		   BIT(12)
#define WAKEUP_FRM_PROC_L3		   BIT(11)
#define WAKEUP_FRM_PROC_L2		   BIT(10)
#define WAKEUP_FRM_PROC_L1		   BIT(9)
#define WAKEUP_FRM_PROC_L0		   BIT(8)
#define WAKEUP_SHD_UP_EN_DECON_SRAMCON	   (0xF << 4)
#define WAKEUP_FRM_START_EN_DECON_SRAMCON  (0xF)

#define DPUF_MERGER_WAKEUP_MASK1	   0x714
#define WAKEUP_SLH_AXI_MI_PMU_DPUF	   BIT(7)
#define WAKEUP_SLH_AXI_MI_LP_DPUB_DPUF	   BIT(6)
#define WAKEUP_LH_AXI_MI_LD0_DPUB_DPUF	   BIT(5)
#define WAKEUP_LH_AST_MI_OTF0_DPUB_DPUF	   BIT(4)
#define WAKEUP_LAYER2_ACTIVE_CMU_DPUF	   BIT(3)
#define WAKEUP_SHD_UP_EN_WB		   BIT(2)
#define WAKEUP_INST_OFF_REQ_WB		   BIT(1)
#define WAKEUP_FRM_PROC_WB		   BIT(0)

#define DPUF_MERGER_EXPIRE_VAL		   0x720
#define DPUF_URGENT_FORCE_OUT		   0x740
#define QURGENT_RD_CH0			   BIT(0)
#define QURGENT_WR_CH0			   BIT(1)
#define QURGENT_WR_CH1			   BIT(2)
#define QURGENT_RD_CH1			   BIT(3)

/* ======= LOCAL PMU ===== */
#define DPUF_PMU_STATE_CONFIG		   0x0
#define DPUF_PMU_STATUS			   0x8
#define DPUF_PMU_STATES			   0xC
#define DPUF_PMU_INTERRUPT		   0x10
#define DPUF_PMU_CTRL			   0x14
#define ENABLE_APG			   BIT(0)

/* ======= SRAMCON ===== */
#define SRAMCON_DISP_BASE		   0x8000 /* DISP0 ~ 3 */
#define SRAMCON_DISP_OFFSET		   0x1000
#define DPUF_DISP_APG_MASK_CTRL 0x20
#define DPUF_DISP_APG_MASK_CTRL_OFFSET(_id)            \
	(SRAMCON_DISP_BASE + DPUF_DISP_APG_MASK_CTRL + \
	 _id * SRAMCON_DISP_OFFSET)
#define DPUF_APG_MASK_AUTO_CLR BIT(4)
#define DPUF_APG_MASK	       BIT(0)

/* ======= ECU ===== */
enum {
	DPUF_ECU_EVENT_PLL = 0,
	DPUF_ECU_EVENT_GRESETN,
	DPUF_ECU_EVENT_PMERGE,
	DPUF_ECU_EVENT_MAX,
};

#define DPUF_ECU_RUN		0x0
#define DPUF_ECU_CLR		0x10
#define DPUF_ECU_COUNTER_MODE	0x30
#define ECU_TRIG_MODE_EDGE 0
#define ECU_TRIG_MODE_LEVEL 1
#define DPUF_ECU_EN_EVENT	0x40
#define DPUF_ECU_POLARITY	0x50
#define ECU_POLARITY_POS 0
#define ECU_POLARITY_NEG 1
#define DPUF_ECU_COUNTER_BASE	0x100
#define DPUF_ECU_COUNTER(event) (DPUF_ECU_COUNTER_BASE + (event)*0x10)
#define DPUF_ECU_COUNT_REF 0x510
#define DPUF_ECU_OVERFLOW 0x520

/* ======= PMU_ALIVE ===== */
#define PMU_DPUF_OPTION(_id)	 (0x1E0C + (_id)*0x40)
#define PMU_DPUF_APG_OPTION_MASK (0x1 << 3)

#endif
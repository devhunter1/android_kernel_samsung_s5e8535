/* SPDX-License-Identifier: GPL-2.0-only
 *
 * decon_reg.c
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Jaehoe Yang <jaehoe.yang@samsung.com>
 * Jiun Yu <jiun.yu@samsung.com>
 *
 * Register access functions for Samsung EXYNOS DECON driver
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <cal_config.h>
#include <decon_cal.h>
#include <dqe_cal.h>
#include <dp_cal.h>
#include <dpuf_cal.h>
#ifdef __linux__
#include <exynos_drm_decon.h>
#include <linux/of_address.h>
#endif
#include <soc/samsung/exynos/exynos-soc.h>
#include <sfrdma_cal.h>

#include "regs-decon.h"
#include "regs-dqe.h"
#include "regs-sfrdma.h"
//#define S5E3HAF_10BPC_COMPRESSION

/* TODO: Merge with the same define in dsim_reg.c */
#define AP_OSC_KHZ	(76800)

enum decon_dsc_id {
	DECON_DSC_ENC0 = 0x0,
	DECON_DSC_ENC1 = 0x1,
	DECON_DSC_ENC2 = 0x2,
	DECON_DSC_ENC3 = 0x3,
	DECON_DSC_ENC4 = 0x4,
	DECON_DSC_ENC5 = 0x5,
};

enum decon_win_alpha_coef {
	BND_COEF_ZERO		  = 0x0,
	BND_COEF_ONE		  = 0x1,
	BND_COEF_AF		  = 0x2,
	BND_COEF_1_M_AF		  = 0x3,
	BND_COEF_AB		  = 0x4,
	BND_COEF_1_M_AB		  = 0x5,
	BND_COEF_PLANE_ALPHA0	  = 0x6,
	BND_COEF_1_M_PLANE_ALPHA0 = 0x7,
	BND_COEF_PLANE_ALPHA1	  = 0x8,
	BND_COEF_1_M_PLANE_ALPHA1 = 0x9,
	BND_COEF_ALPHA_MULT	  = 0xA,
	BND_COEF_1_M_ALPHA_MULT	  = 0xB,
};

enum decon_win_alpha_sel {
	ALPHA_MULT_SRC_SEL_ALPHA0 = 0,
	ALPHA_MULT_SRC_SEL_ALPHA1 = 1,
	ALPHA_MULT_SRC_SEL_AF = 2,
	ALPHA_MULT_SRC_SEL_AB = 3,
};

static struct cal_regs_desc regs_decon[REGS_DECON_TYPE_MAX][REGS_DECON_ID_MAX];

#define decon_regs_desc(id)			(&regs_decon[REGS_DECON][id])
#define decon_read(id, offset)			\
	cal_read(decon_regs_desc(id), offset)
#define decon_readq(id, offset)			\
	cal_readq(decon_regs_desc(id), offset)
#define decon_write(id, offset, val)		\
	cal_write(decon_regs_desc(id), offset, val)
#define decon_read_mask(id, offset, mask)	\
	cal_read_mask(decon_regs_desc(id), offset, mask)
#define decon_write_mask(id, offset, val, mask)	\
	cal_write_mask(decon_regs_desc(id), offset, val, mask)

#define win_regs_desc(id)			\
	(&regs_decon[REGS_DECON_WIN][id])
#define win_read(id, offset)			\
	cal_read(win_regs_desc(0), offset)
#define win_write(id, offset, val)		\
	cal_write(win_regs_desc(0), offset, val)
#define win_read_mask(id, offset, mask)		\
	cal_read_mask(win_regs_desc(0), offset, mask)
#define win_write_mask(id, offset, val, mask)	\
	cal_write_mask(win_regs_desc(0), offset, val, mask)

#define wincon_regs_desc(id)				\
	(&regs_decon[REGS_DECON_WINCON][id])
#define wincon_read(id, offset)				\
	cal_read(wincon_regs_desc(id), offset)
#define wincon_write(id, offset, val)			\
	cal_write(wincon_regs_desc(id), offset, val)
#define wincon_read_mask(id, offset, mask)		\
	cal_read_mask(wincon_regs_desc(id), offset, mask)
#define wincon_write_mask(id, offset, val, mask)	\
	cal_write_mask(wincon_regs_desc(id), offset, val, mask)

#define sub_regs_desc(id)			\
	(&regs_decon[REGS_DECON_SUB][id])
#define dsimif_read(offset)			\
	cal_read(sub_regs_desc(0), offset)
#define dsimif_write(offset, val)		\
	cal_write(sub_regs_desc(0), offset, val)
#define dsimif_read_mask(offset, mask)		\
	cal_read_mask(sub_regs_desc(0), offset, mask)
#define dsimif_write_mask(offset, val, mask)	\
	cal_write_mask(sub_regs_desc(0), offset, val, mask)

#define sub1_regs_desc(id)			\
	(&regs_decon[REGS_DECON_SUB1][id])
#define scaler_read(offset)			\
	cal_read(sub1_regs_desc(0), offset)
#define scaler_write(offset, val)		\
	cal_write(sub1_regs_desc(0), offset, val)
#define scaler_read_mask(offset, mask)		\
	cal_read_mask(sub1_regs_desc(0), offset, mask)
#define scaler_write_mask(offset, val, mask)	\
	cal_write_mask(sub1_regs_desc(0), offset, val, mask)

#define dpif_read(offset)			\
	cal_read(sub_regs_desc(0), offset)
#define dpif_write(offset, val)			\
	cal_write(sub_regs_desc(0), offset, val)
#define dpif_read_mask(offset, mask)		\
	cal_read_mask(sub_regs_desc(0), offset, mask)
#define dpif_write_mask(offset, val, mask)	\
	cal_write_mask(sub_regs_desc(0), offset, val, mask)

#define dsc_read(offset)			\
	cal_read(sub_regs_desc(0), offset)
#define dsc_write(offset, val)			\
	cal_write(sub_regs_desc(0), offset, val)
#define dsc_read_mask(offset, mask)		\
	cal_read_mask(sub_regs_desc(0), offset, mask)
#define dsc_write_mask(offset, val, mask)	\
	cal_write_mask(sub_regs_desc(0), offset, val, mask)
#define sfrdma_dsc_write(offset, val)		\
	if(sfrdma_reg_write(0, offset, val, SFRDMA_SUBIP_DECON_SUB0) < 0) \
		cal_write(sub_regs_desc(0), offset, val)

/* SRAMCON_Dx @DPUF0 & @DPUF1(will be removed in EVT1) */
#define srcd_regs_desc(id, fid)					\
	(&regs_decon[REGS_DECON_SRAMC + fid][id])

#define srcd_read(id, offset, fid)				\
	cal_read(srcd_regs_desc(id, fid), offset)
#define srcd_write(id, offset, val, fid)			\
	cal_write(srcd_regs_desc(id, fid), offset, val)
#define srcd_read_mask(id, offset, mask, fid)		\
	cal_read_mask(srcd_regs_desc(id, fid), offset, mask)
#define srcd_write_mask(id, offset, val, mask, fid)		\
	cal_write_mask(srcd_regs_desc(id, fid), offset, val, mask)

#define cmu_dpub_regs_desc(id)			\
	(&regs_decon[REGS_DECON_CMU][id])
#define cmu_dpub_read(offset)			\
	cal_read(cmu_dpub_regs_desc(0), offset)
#define cmu_dpub_write(offset, val)		\
	cal_write(cmu_dpub_regs_desc(0), offset, val)
#define cmu_dpub_read_mask(offset, mask)		\
	cal_read_mask(cmu_dpub_regs_desc(0), offset, mask)
#define cmu_dpub_write_mask(offset, val, mask)	\
	cal_write_mask(cmu_dpub_regs_desc(0), offset, val, mask)

void decon_regs_desc_init(void __iomem *regs, const char *name,
		enum decon_regs_type type, unsigned int id)
{
	cal_regs_desc_check(type, id, REGS_DECON_TYPE_MAX, REGS_DECON_ID_MAX);
	cal_regs_desc_set(regs_decon, regs, name, type, id);
}

/******************* SRAMC_Display & Global CAL functions ********************/
static const u32 sramc_g_base[] = {
	SRAMC_G_BASE_ADDR,
	SRAMC_G1_BASE_ADDR,
};

static void sramc_g_reg_init(u32 id, u32 fid)
{
	static void __iomem *sramc_g_regs[MAX_DPUF_CNT] = {
		NULL,
	};

	if ((id != REGS_DECON0_ID) && (id != REGS_DECON1_ID))
		return;

	if (sramc_g_regs[fid] == NULL) {
		sramc_g_regs[fid] = ioremap(sramc_g_base[fid], 0x14);
		if (!sramc_g_regs[fid]) {
			cal_log_err(id, "sramc_g%d_regs ioremap is faileid\n",
				    fid);
			return;
		}
	}

	/*
	 * If SRMCON reset is performed,
	 *  secure settings will be cleared.
	 */
	writel(SRAMC_G_PSLVERR_EN, sramc_g_regs[fid] + SRAMC_G_COM_PSLVERR_CON);
	writel(SRAMC_SRAM_FULL_ALLOC_WAIT,
	       sramc_g_regs[fid] + SRAMC_G_COM_SRAM_FULL_CON);
}

static void sramc_d_reg_set_pslave_err(u32 id, u32 en, u32 fid)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	mask = SRAMC_D_PSLVERR_EN;
	srcd_write_mask(id, SRAMC_D_COM_PSLVERR_CON, val, mask, fid);
}

static void sramc_d_reg_set_irq_enable(u32 id, u32 fid)
{
	srcd_write_mask(id, SRAMC_D_COM_IRQ_CON, ~0, SRAMC_IRQ_EN, fid);
}

static void sramc_d_reg_set_irq_mask(u32 id, u32 en, u32 fid)
{
	u32 val = en ? ~0 : 0;

	srcd_write_mask(id, SRAMC_D_COM_IRQ_MASK, val, SRAMC_INT_ERROR_MASK, fid);
}

static void sramc_d_reg_clear_irq(u32 id, u32 irq, u32 fid)
{
	srcd_write_mask(id, SRAMC_D_COM_IRQ_STATUS, ~0, irq, fid);
}

void sramc_d_reg_get_irq_and_clear(u32 id)
{
	u32 fid;
	u32 val, i;

	for (fid = 0; fid < 2; fid++) {
		/* SRAMCx_Dx */
		val = srcd_read(id, SRAMC_D_COM_INT_ERROR_STATUS, fid);
		cal_log_err(id, "SRAMC%d_D_ERROR_STATUS : 0x%x", fid,
				SRAMC_D_COM_INT_ERROR_STATUS_GET(val));
		if (val & SRAMC_SRAM_FULL)
			cal_log_err(id, "SRAMC%d_D%d: SRAM full\n", fid, id);
		for (i = 0; i < 2; i++) {
			if (val & SRAMC_SAJC_FULL(i))
				cal_log_err(id, "SRAMC%d_D%d: SAJC%d full\n", fid, id, i);
			if (val & SRAMC_SBWC_FULL(i))
				cal_log_err(id, "SRAMC%d_D%d: SBWC%d full\n", fid, id, i);
			if (val & SRAMC_ROT_FULL(i))
				cal_log_err(id, "SRAMC%d_D%d: ROT%d full\n", fid, id, i);
			if (val & SRAMC_SCL_FULL(i))
				cal_log_err(id, "SRAMC%d_D%d: SCL%d full\n", fid, id, i);
		}
		sramc_d_reg_clear_irq(id, val, fid);
	}
}

static void sramc_d_reg_init(u32 id, u32 fid)
{
	sramc_d_reg_set_pslave_err(id, 1, fid);
	sramc_d_reg_set_irq_enable(id, fid);
	sramc_d_reg_set_irq_mask(id, 0, fid);
}

/******************* DECON CAL functions *************************/
static int decon_reg_reset(u32 id)
{
	u32 val;
	int ret;

	decon_write_mask(id, GLOBAL_CON, ~0, GLOBAL_CON_SRESET);
	ret = readl_poll_timeout_atomic(decon_regs_desc(id)->regs + GLOBAL_CON,
			val, !(val & GLOBAL_CON_SRESET), 10, 2000);
	if (ret)
		cal_log_err(id, "failed to reset decon%d\n", id);

	return ret;
}

/* select op mode */
static void decon_reg_set_operation_mode(u32 id, enum decon_op_mode mode)
{
	u32 val, mask;

	mask = GLOBAL_CON_OPERATION_MODE_F;
	if (mode == DECON_COMMAND_MODE)
		val = GLOBAL_CON_OPERATION_MODE_CMD_F;
	else
		val = GLOBAL_CON_OPERATION_MODE_VIDEO_F;
	decon_write_mask(id, GLOBAL_CON, val, mask);
}

static void decon_reg_direct_on_off(u32 id, u32 en)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	mask = (GLOBAL_CON_DECON_EN | GLOBAL_CON_DECON_EN_F);
	decon_write_mask(id, GLOBAL_CON, val, mask);
}

static void decon_reg_per_frame_off(u32 id)
{
	decon_write_mask(id, GLOBAL_CON, 0, GLOBAL_CON_DECON_EN_F);
}

static int decon_reg_wait_run_status_timeout(u32 id, unsigned long timeout_us)
{
	u32 val;
	int ret;

	ret = readl_poll_timeout_atomic(decon_regs_desc(id)->regs + GLOBAL_CON,
			val, (val & GLOBAL_CON_RUN_STATUS), 10, timeout_us);
	if (ret) {
		cal_log_err(id, "failed to change running status of DECON%d\n",
				id);
		return ret;
	}

	return 0;
}

/* Determine that DECON is perfectly shut off through checking this function */
static int decon_reg_wait_run_is_off_timeout(u32 id, unsigned long timeout_us)
{
	u32 val;
	int ret;

	ret = readl_poll_timeout_atomic(decon_regs_desc(id)->regs + GLOBAL_CON,
			val, !(val & GLOBAL_CON_RUN_STATUS), 10, timeout_us);
	if (ret) {
		cal_log_err(id, "failed to change off status of DECON%d\n", id);
		return ret;
	}

	return 0;
}

/* In bring-up, all bits are disabled */
static void decon_reg_set_clkgate_mode(u32 id, u32 en)
{
	u32 val, mask;

	val = en ? ~0 : 0;

	/* all unmask */
	mask = CLOCK_CON_AUTO_CG_MASK | CLOCK_CON_QACTIVE_MASK | CLOCK_CON_QACTIVE_PLL_MASK;
	decon_write_mask(id, CLOCK_CON, val, mask);
}

#define CMU_OPTION0_RESTORE_VAL 0x0BF
static void decon_reg_invalidate_qactive_delay(bool en)
{
	u32 val = en ? 0 : CMU_OPTION0_RESTORE_VAL;
	cmu_dpub_write_mask(CMU_DPUB_OPTION0, val, CMU_DPUB_QREQN_EXPIRE_MASK);
}

void decon_reg_set_qactive_tie(u32 id, u32 en)
{
	struct decon_device *decon = get_decon_drvdata(id);
	u32 val = en ? ~0 : 0;

	if (decon->config.mode.op_mode == DECON_VIDEO_HYBRID_MODE)
		decon_reg_invalidate_qactive_delay(!en);

	decon_write_mask(id, CLOCK_CON, val, CLOCK_CON_QACTIVE_MASK);
}

#if 0
static void decon_reg_set_pslave_err(u32 id, u32 en)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	mask = PSLVERR_EN;
	decon_write_mask(0, SECURE_CON, val, mask);
}
#endif

#if 0
static void decon_reg_set_te_qactive_pll_mode(u32 id, u32 en)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	/* all unmask */
	mask = CLOCK_CON_QACTIVE_PLL_ON;
	decon_write_mask(0, CLOCK_CON, val, mask);
}
#endif

static void decon_reg_set_ewr_mode(u32 id, u32 en)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	mask = EWR_EN_F;
	decon_write_mask(id, EWR_CON, val, mask);
}

/*
 * Current API does not support to configure various cases fully!
 * Therefore, modify/add configuration cases if necessary
 *
 * [ 9965 ]
 * #1) OUTFIFO uses redundant SRAM resources of compression IP
 *     according to the compression usage scenario.
 * #2) When a DECON operates with concurrent write back or dual blender mode,
 *     SRAM_EN_SEC_#_F should be configured for SRAM allocation
 *     of secondary OUTFIFO path.
 * #3) SRAM pool : index 0 ~ 15 -> PRI and SEC have to share SRAMs
 *     - if sram0 is enabled at PRI, SEC can not enable sram0
 *     - PRI_0 : index 0 ~ 7 / PRI_1 : index 8 ~ 15
 *
 * [ EVT0 ]
 * < SRAM index : 0 ~ 15 >
 *  - entry : 8(384) / 10(384) / 13(352) / others(512: 4K pixels)
 *  __________________________________________________________________
 *  index | available when             | main usage
 *  __________________________________________________________________
 *     0  | Without conflict           | DECON0
 *     1  | Without conflict           | DECON0
 *     2  | Without conflict           | DECON0
 *     3  | Without conflict           | DECON0
 *     4  | Without conflict           | DECON1
 *     5  | Without conflict           | DECON1
 *     6  | Without conflict           | DECON1
 *     7  | Without conflict           | DECON1
 *     8  | Without conflict           | DECON3
 *     9  | DECON0: Dual DSC disabled  | DECON0
 *    10  | DECON1: Dual DSC disabled  | DECON1
 *    11  | DECON2: Dual DSC disabled  | DECON2/DECON3
 *    12  | DECON2: Dual DSC disabled  | DECON2/DECON3
 *    13  | DECON1: Single DSC         | DECON1/DECON2/DECON3
 *    14  | DECON1: No compression     | DECON1/DECON2/DECON3
 *    15  | DECON1: No compression     | DECON1/DECON2/DECON3
 *  __________________________________________________________________
 *
 * Following settings are based on following scenario:
 *  < DECON0 > - main display
 *  < DECON1 > - sub display
 *  < DECON2 > - DP 8K
 *  < DECON3 > - SWB/CWB
 */
static void decon_reg_set_sram_enable(u32 id, struct decon_config *config)
{
	u32 sram_pri0 = 0, sram_pri1 = 0;
	u32 sram_sec0 = 0, sram_sec1 = 0;

	switch (id) {
	case 0:
		sram_pri0 = SRAM0_EN_F | SRAM1_EN_F | SRAM7_EN_F;
		sram_pri1 = SRAM8_EN_F;
		if (decon_reg_is_cwb(config->out_type)) {
			sram_pri0 = SRAM0_EN_F | SRAM1_EN_F;
			sram_pri1 = 0;
			sram_sec0 = SRAM7_EN_F;
			sram_sec1 = SRAM8_EN_F | SRAM12_EN_F | SRAM13_EN_F |
				SRAM14_EN_F | SRAM15_EN_F;
		}
		break;
	case 1:
		sram_pri0 = SRAM2_EN_F | SRAM3_EN_F;
		break;
	case 2: //DP
	case 3: //SWB
	default:
		sram_pri0 = SRAM4_EN_F | SRAM5_EN_F | SRAM6_EN_F;
		if (is_dual_blender(config)) {
			sram_pri0 = SRAM4_EN_F | SRAM5_EN_F;
			sram_sec0 = SRAM6_EN_F;
			sram_sec1 = SRAM12_EN_F;
		}
		break;
	}

	decon_write(id, SRAM_EN_OF_PRI_0, sram_pri0);
	decon_write(id, SRAM_EN_OF_PRI_1, sram_pri1);
	decon_write(id, SRAM_EN_OF_SEC_0, sram_sec0);
	decon_write(id, SRAM_EN_OF_SEC_1, sram_sec1);
}

static void decon_reg_set_outfifo_size_ctl0(u32 id, u32 width, u32 height)
{
	u32 val;
	u32 th, mask;

	/* OUTFIFO */
	val = OUTFIFO_HEIGHT_F(height) | OUTFIFO_WIDTH_F(width);
	decon_write(id, OF_SIZE_0, val);

	/* may be implemented later by considering 1/2H transfer */
	th = OUTFIFO_TH_1H_F; /* 1H transfer */
	mask = OUTFIFO_TH_MASK;
	decon_write_mask(id, OF_TH_TYPE, th, mask);
}

static void decon_reg_set_outfifo_size_ctl1(u32 id, u32 width)
{
	u32 val;

	val = OUTFIFO_1_WIDTH_F(width);
	decon_write(id, OF_SIZE_1, val);
}

static void decon_reg_set_outfifo_size_ctl2(u32 id, u32 width, u32 height)
{
	u32 val;

	val = OUTFIFO_COMPRESSED_SLICE_HEIGHT_F(height) |
			OUTFIFO_COMPRESSED_SLICE_WIDTH_F(width);

	decon_write(id, OF_SIZE_2, val);
}

static void decon_reg_set_rgb_order(u32 id, struct decon_config *config)
{
	decon_write(id, OF_PIXEL_ORDER, OUTFIFO_PIXEL_ORDER_SWAP_F(config->of_rgb_order));
}

#if defined(CONFIG_EXYNOS_LATENCY_MONITOR)
/* need to set once at init time */
static void decon_reg_set_latency_monitor_enable(u32 id, u32 en)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	mask = LATENCY_COUNTER_ENABLE;
	decon_write_mask(id, OF_LAT_MON, val, mask);
}
#else
static inline void decon_reg_set_latency_monitor_enable(u32 id, u32 en) { }
#endif

/* Enable WR/RD urgent signal */
static void decon_reg_set_wr_urgent_enable(u32 id, u32 en)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	mask = WRITE_URGENT_GENERATION_EN_F;
	decon_write_mask(id, OF_URGENT_EN, val, mask);
}

static void decon_reg_set_rd_urgent_enable(u32 id, u32 en)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	mask = READ_URGENT_GENERATION_EN_F;
	decon_write_mask(id, OF_URGENT_EN, val, mask);
}

static void decon_reg_set_rd_urgent_threshold(u32 id, u32 high, u32 low)
{
	u32 val;

	val = READ_URGENT_HIGH_THRESHOLD_F(high) |
		READ_URGENT_LOW_THRESHOLD_F(low);
	decon_write(id, OF_RD_URGENT_0, val);
}

static void decon_reg_set_rd_wait_cycle(u32 id, u32 wait_cycle)
{
	u32 val;

	val = READ_URGENT_WAIT_CYCLE_F(wait_cycle);
	decon_write(id, OF_RD_URGENT_1, val);
}

static void decon_reg_set_wr_urgent_threshold(u32 id, u32 high, u32 low)
{
	u32 val;

	val = WRITE_URGENT_HIGH_THRESHOLD_F(high) |
		WRITE_URGENT_LOW_THRESHOLD_F(low);
	decon_write(id, OF_WR_URGENT_0, val);
}

/* Enable DTA control */
static void decon_reg_set_dta_enable(u32 id, bool en)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	mask = DTA_EN_F;
	decon_write_mask(id, OF_DTA_CONTROL, val, mask);
}

static void decon_reg_set_dta_threshold(u32 id, u32 high, u32 low)
{
	u32 val;

	val = DTA_HIGH_TH_F(high) | DTA_LOW_TH_F(low);
	decon_write(id, OF_DTA_THRESHOLD, val);
}

/*
 * 0x0 = DECON0/OUT0 drives DSIMIF0
 * 0x1 = DECON0/OUT1 drives DSIMIF0
 * 0x2 = DECON1/OUT0 drives DSIMIF0
 * 0x3 = Reserved, do not use
 * 0x4 = DECON2/OUT0 drives DSIMIF0
 */
static void decon_reg_set_outif(u32 id, struct decon_config *cfg)
{
	enum decon_out_type out_type = cfg->out_type;
	u32 dsimif_start_time = 0;

	switch (out_type) {
	case DECON_OUT_DSI0:
	case DECON_OUT_CWB_ENH:
	case DECON_OUT_CWB_BND:
	case DECON_OUT_CWB_COMP:
		dsimif_write(DSIMIF_SEL(0), SEL_DSIM(id == 1 ? 2 : 0));
		dsimif_write(DSIMIF_START_TIME_CON(0), dsimif_start_time);
		break;
	case DECON_OUT_DSI1:
		dsimif_write(DSIMIF_SEL(1), SEL_DSIM(id == 1 ? 2 : 0));
		dsimif_write(DSIMIF_START_TIME_CON(1), dsimif_start_time);
		break;
	case DECON_OUT_DSI:
		dsimif_write(DSIMIF_SEL(0), SEL_DSIM(0));
		dsimif_write(DSIMIF_SEL(1), SEL_DSIM(1));
		dsimif_write(DSIMIF_START_TIME_CON(0), dsimif_start_time);
		dsimif_write(DSIMIF_START_TIME_CON(1), dsimif_start_time);
		break;
	case DECON_OUT_DP0:
		dpif_write(DPIF_SEL(0), SEL_DP(id));
		break;
	case DECON_OUT_DP1:
		dpif_write(DPIF_SEL(1), SEL_DP(id));
		break;
	default:
		break;
	}
}


static u32 decon_reg_get_dsimif(u32 id, struct decon_config *cfg)
{
	u32 val;
	enum decon_out_type out_type = cfg->out_type;

	switch (out_type) {
	case DECON_OUT_DSI1:
		val = dsimif_read(DSIMIF_SEL(1));
		break;
	default:
		val = dsimif_read(DSIMIF_SEL(0));
		break;
	}

	return SEL_DSIM_GET(val);
}


/*
 * OUTIF_DSIx in DECON determines that blended data is transferred
 * to which output device. It may be a little confusing, In single
 * DSI mode, only OUTIF_DSI0 is used whether the output device is
 * DSI0 or DSI1.
 * OUTIF_DSI1 is only used in case of dual DSI mode.
 */
static void decon_reg_set_data_path(u32 id, struct decon_config *cfg)
{
	enum decon_out_type out_type = cfg->out_type;
	u32 dsc_count = cfg->dsc.dsc_count;
	u32 data_path0 = 0;
	u32 data_path1 = 0;

	switch (out_type) {
	case DECON_OUT_DSI0:
	case DECON_OUT_DSI1:
		data_path0 = OUTIF_DSI0;
		break;
	case DECON_OUT_DSI:
		data_path0 = OUTIF_DSI0 | OUTIF_DSI1;
		break;
	case DECON_OUT_DP0:
	case DECON_OUT_DP1:
		data_path0 = OUTIF_DPIF | DUAL_BLENDER_F(is_dual_blender(cfg));
		cal_log_info(id, "[Dual Blender] %s Dual Blender\n",
				(is_dual_blender(cfg) == 1)? "ENABLE" : "DISABLE");
		break;
	case DECON_OUT_CWB_ENH:
		data_path0 = OUTIF_DSI0 | OUTIF_WB;
		data_path1 = CWB_SRC_F(CWB_SRC_ENH_OUT) | CWB_OF_IDX_F(CWB_OF_IDX_OF3) |
			WB_SEL_IF_F(WB_SEL_IF_0) | CWB_ONESHOT_F;
		break;
	case DECON_OUT_CWB_BND:
		data_path0 = OUTIF_DSI0 | OUTIF_WB;
		data_path1 = CWB_SRC_F(CWB_SRC_BND_OUT) | CWB_OF_IDX_F(CWB_OF_IDX_OF3) |
			WB_SEL_IF_F(WB_SEL_IF_0) | CWB_ONESHOT_F;
		break;
	case DECON_OUT_CWB_COMP:
		data_path0 = OUTIF_DSI0 | OUTIF_WB;
		data_path1 = CWB_SRC_F(CWB_SRC_COMP_OUT) | CWB_OF_IDX_F(CWB_OF_IDX_OF2) |
			WB_SEL_IF_F(WB_SEL_IF_0) | CWB_ONESHOT_F;
		break;
	case DECON_OUT_WB:
		data_path0 = OUTIF_WB;
		data_path1 = WB_SEL_IF_0;
		break;
	default:
		data_path0 = OUTIF_DSI0;
		cal_log_warn(id, "default data path is set(DSI0)\n");
		break;
	}

	if (dsc_count == 2)
		data_path0 |= COMP_DSCC | COMP_DSC1 | COMP_DSC0;
	else if (dsc_count == 1)
		data_path0 |= COMP_DSC0;

	decon_write_mask(id, DATA_PATH_CON, data_path0,
			COMP_OUTIF_PATH_MASK | DUAL_BLENDER_MASK);
	decon_write(id, DATA_PATH_CON_1, data_path1);
}

static bool decon_reg_check_shd_outif_path(u32 id, struct decon_config *cfg)
{
	u32 val = decon_read(id, SHADOW_OFFSET + DATA_PATH_CON);
	enum decon_out_type out_type = cfg->out_type;
	u32 outif_path = 0;

	switch (out_type) {
	case DECON_OUT_DSI0:
	case DECON_OUT_DSI1:
		outif_path = OUTIF_DSI0;
		break;
	case DECON_OUT_DSI:
		outif_path = OUTIF_DSI0 | OUTIF_DSI1;
		break;
	case DECON_OUT_DP0:
	case DECON_OUT_DP1:
		outif_path = OUTIF_DPIF;
		break;
	case DECON_OUT_CWB_ENH:
		outif_path = OUTIF_DSI0 | OUTIF_WB;
		break;
	case DECON_OUT_CWB_BND:
		outif_path = OUTIF_DSI0 | OUTIF_WB;
		break;
	case DECON_OUT_CWB_COMP:
		outif_path = OUTIF_DSI0 | OUTIF_WB;
		break;
	case DECON_OUT_WB:
		outif_path = OUTIF_WB;
		break;
	default:
		outif_path = OUTIF_DSI0;
		cal_log_warn(id, "default data path is set(DSI0)\n");
		break;
	}

	return (OUTIF_PATH_GET(val) == outif_path);
}

void decon_reg_set_blender_ext(u32 id, bool en)
{
	u32 val = 0, mask = 0;

	if (en) {
		/* 8-12-10 conversion: 2bit extension
		 * Use 4bit zero-padding extension and 2bit ordered dithering
		 * to reduce contouring artifacts
		 */
		val |= (BLENDER_EXT_EN_F(1) |
				BLENDER_EXT_TYPE_F(BLENDER_EXT_TYPE_ZERO_PADDING));
		val |= (BLENDER_DITHER_EN_F(1) |
				BLENDER_DITHER_TYPE_F(BLENDER_DITHER_TYPE_DITHER) |
				BLENDER_DITHER_BIT_F(BLENDER_DITHER_BIT_2BIT) |
				BLENDER_DITHER_MASK_SPIN_F(0));
	} else {
		/* 10-14-10 conversion: Retain input BPC with quality compensation
		 * Use 4bit MSB copy extension and 4bit random dithering
		 * to mitigate AIQE banding artifacts
		 */
		val |= (BLENDER_EXT_EN_F(1) |
				BLENDER_EXT_TYPE_F(BLENDER_EXT_TYPE_MSB_PADDING));
		val |= (BLENDER_DITHER_EN_F(1) |
				BLENDER_DITHER_TYPE_F(BLENDER_DITHER_TYPE_RANDOM) |
				BLENDER_DITHER_BIT_F(BLENDER_DITHER_BIT_2BIT) |
				BLENDER_DITHER_MASK_SPIN_F(1));
	}

	mask |= (BLENDER_EXT_EN_MASK | BLENDER_EXT_TYPE_MASK);
	mask |= (BLENDER_DITHER_EN_MASK | BLENDER_DITHER_TYPE_MASK |
			BLENDER_DITHER_BIT_MASK | BLENDER_DITHER_MASK_SPIN_MASK);
	decon_write_mask(id, BLD_EXT_CON, val, mask);
}

void decon_reg_set_dqe_enable(u32 id, bool en)
{
	u32 val;

	val = en ? ENHANCE_DQE_ON : 0;
	decon_write_mask(id, DATA_PATH_CON, val, ENHANCE_DQE_ON);
}

void decon_reg_set_rcd_enable(u32 id, bool en)
{
	u32 val;

	val = en ? ENHANCE_RCD_ON : 0;
	decon_write_mask(id, DATA_PATH_CON, val, ENHANCE_RCD_ON);
}

static void __decon_reg_set_scaler_enable(u32 id, bool en)
{
	u32 val;

	val = en ? DISP_SCALER_ON : 0;
	decon_write_mask(id, DATA_PATH_CON, val, DISP_SCALER_ON);
}

static void __decon_reg_reset_disp_scaler(void)
{
	u32 addr;
	u32 val = (1 << 20);

	addr = SCL0_CORE_SCALED_IMG_SIZE;
	scaler_write(addr, 0);

	addr = SCL0_CORE_MAIN_H_RATIO;
	scaler_write_mask(addr, H_RATIO(val), H_RATIO_MASK);

	addr = SCL0_CORE_MAIN_V_RATIO;
	scaler_write_mask(addr, V_RATIO(val), V_RATIO_MASK);
}

static void decon_reg_config_disp_scaler(u32 id, struct decon_config *config)
{
	u32 addr, in_w, in_h, out_w, out_h;
	int h_ratio, v_ratio;

	if (!config->pscaler.en ||
		(config->pscaler.en && config->pscaler.type != DECON_SCALER_DISP)) {
		__decon_reg_set_scaler_enable(id, 0);
		__decon_reg_reset_disp_scaler();
		return;
	}

	in_w = config->image_width;
	in_h = config->image_height;
	out_w = config->pscaler.width;
	out_h = config->pscaler.height;

	h_ratio = in_w * (1 << 20) / out_w;
	v_ratio = in_h * (1 << 20) / out_h;

	__decon_reg_set_scaler_enable(id, 1);

	addr = SCL0_CORE_SCALED_IMG_SIZE;
	scaler_write(addr, SCALED_IMG_HEIGHT(out_h) | SCALED_IMG_WIDTH(out_w));
	addr = SCL0_CORE_MAIN_H_RATIO;
	scaler_write_mask(addr, H_RATIO(h_ratio), H_RATIO_MASK);
	addr = SCL0_CORE_MAIN_V_RATIO;
	scaler_write_mask(addr, V_RATIO(v_ratio), V_RATIO_MASK);
}

/* Not supported DQE Scaler */
void decon_reg_set_scaler_enable(u32 id, bool en)
{
	return;
}

void decon_reg_set_aiqe_enable(u32 id, bool en)
{
	u32 val;

	val = en ? AIQE_ON : 0;
	decon_write_mask(id, DATA_PATH_CON, val, AIQE_ON);
}

void decon_reg_set_aiqe_scaler_enable(u32 id, bool en)
{
	u32 val;

	val = en ? AIQE_SCALER_ON : 0;
	decon_write_mask(id, DATA_PATH_CON, val, AIQE_SCALER_ON);
}

void decon_reg_set_dither_enable(u32 id, bool en)
{
	u32 val;

	val = en ? ENHANCE_DITHER_ON : 0;
	decon_write_mask(id, DATA_PATH_CON, val, ENHANCE_DITHER_ON);

	/*Only decon2/decon3 need this setting,decon0/1 have been using dqe dither!*/
	if (id == 2 || id == 3) {
		val = BLENDER_DITHER_EN_F(en);
		decon_write_mask(id, BLD_EXT_CON, val, BLENDER_DITHER_EN_MASK);
	}
}

void decon_reg_set_win_idx_base(u32 id, u32 win_id_0, u32 win_id_1)
{
	u32 val, mask;

	val = WIN_IDX_BASE_0_F(win_id_0) | WIN_IDX_BASE_1_F(win_id_1);
	mask = WIN_IDX_BASE_0_MASK | WIN_IDX_BASE_1_MASK;
	decon_write_mask(id, BLD_WIN_IDX_BASE, val, mask);
}

/*
 * [width]
 * - no compression  : x-resolution
 * - dsc compression : width_per_enc
 */
static void dsc_reg_set_encoder(u32 id, struct decon_config *config,
		struct decon_dsc *dsc_enc, bool gen_pps);
static void decon_reg_set_data_path_size(u32 id, struct decon_config *config)
{
	struct exynos_dsc *dsc = &config->dsc;
	u32 width_f = config->image_width;
	u32 height = config->pscaler.en ? config->pscaler.height : config->image_height;
	u32 comp_slice_width; /* compressed slice width */
	u32 align = (id == 0 || id == 1) ? 4 : 2; /* LCD: 4, Other(DP): 2 */

	if (is_dual_blender(config))
		width_f /= 2;

	/* OUTFIFO */
	if (dsc->enabled) {
		struct decon_dsc dsc_enc;

		dsc_reg_set_encoder(id, config, &dsc_enc, false);
		width_f = dsc_enc.width_per_enc;
		/* OUTFIFO_COMPRESSED_SLICE_WIDTH must be a multiple of 2 */
		comp_slice_width = get_comp_dsc_width(dsc, config->out_bpc, align);
		decon_reg_set_outfifo_size_ctl2(id, comp_slice_width, dsc_enc.slice_height);
		if (dsc->dsc_count == 2)
			decon_reg_set_outfifo_size_ctl1(id, width_f);
	}

	decon_reg_set_outfifo_size_ctl0(id, width_f, height);
}

static void decon_reg_set_bpc(u32 id, u32 bpc)
{
	u32 val = 0, mask;

	if (bpc >= 10)
		val = GLOBAL_CON_TEN_BPC_MODE_F;

	mask = GLOBAL_CON_TEN_BPC_MODE_MASK;

	decon_write_mask(id, GLOBAL_CON, val, mask);
}

static void decon_reg_config_win_channel(u32 id, u32 win_idx, int ch)
{
	u32 val, mask;

	val = WIN_CHMAP_F(ch);
	mask = WIN_CHMAP_MASK;
	wincon_write_mask(id, DECON_CON_WIN(win_idx), val, mask);
}

/* TODO: Change to a static function */
u32 decon_reg_convert_usec_to_osccnt(u32 usec)
{
	u32 osc_cnt;

	osc_cnt = usec * AP_OSC_KHZ / 1000;

	return osc_cnt;
}

#if IS_ENABLED(CONFIG_EXYNOS_CMD_SVSYNC) || IS_ENABLED(CONFIG_EXYNOS_CMD_SVSYNC_ONOFF)
static void decon_reg_set_vfp_threshold(u32 id, u32 svsync_time)
{
	u32 vfp_th = decon_reg_convert_usec_to_osccnt(svsync_time);

	decon_write(id, VFP_THRESHOLD_DP, vfp_th);
}

static void decon_reg_set_opmode_option(u32 id, struct decon_config *cfg)
{
	u32 val, mask;
	enum decon_op_mode mode = cfg->mode.op_mode;
	enum decon_opmode_option option =
		cfg->svsync.en ? DECON_CMD_SVSYNC : DECON_CMD_LEGACY;

	if (mode == DECON_COMMAND_MODE) {
		mask = CMD_FRAME_CON_F_MASK;
		val = CMD_FRAME_CON_F(option);
	} else {
		mask = VDO_FRAME_CON_F_MASK;
		val = VDO_FRAME_CON_F(option);
	}

	decon_write_mask(id, OPMODE_OPTION, val, mask);
}

void decon_reg_set_svsync_enable(u32 id, struct decon_config *config)
{
	decon_reg_set_vfp_threshold(id, config->svsync.threshold_time);
	decon_reg_set_opmode_option(id, config);
}
#endif

void decon_reg_init_trigger(u32 id, struct decon_config *cfg)
{
	u32 val, mask;
	enum decon_trig_mode mode = cfg->mode.trig_mode;

	mask = HW_TRIG_EN | SW_TRIG_EN | HW_TRIG_SEL_MASK | HW_TRIG_MASK_DECON;
	val = (mode == DECON_SW_TRIG) ? SW_TRIG_EN : HW_TRIG_EN;

	if (cfg->te_from == DECON_TE_FROM_DDI2)
		val |= HW_TRIG_SEL_FROM_DDI2;
	else if (cfg->te_from == DECON_TE_FROM_DDI1)
		val |= HW_TRIG_SEL_FROM_DDI1;
	else if (cfg->te_from == DECON_TE_FROM_DDI0)
		val |= HW_TRIG_SEL_FROM_DDI0;
	else
		val |= HW_TRIG_SEL_FROM_NONE;

	/* The trigger is masked initially */
	val |= HW_TRIG_MASK_DECON;

	decon_write_mask(id, TRIG_CON, val, mask);
}

/*
 * wakeup_us : usec unit
 * cnt : TE rising ~ expire
 * (example)
 *    if 60fps, TE period = 16666us(=1/fps) & wakeup_us = 100
 *    cnt = (16666 - 100) time = 16566us
 *    <meaning> wakeup at 16.566ms after TE rising
 */
#if defined(CONFIG_DRM_SAMSUNG_EWR)
static u32 decon_get_ewr_cycle(int fps, int wakeup_us)
{
	u32 expire_time_us = (1000000 / fps) - wakeup_us;

	return decon_reg_convert_usec_to_osccnt(expire_time_us);
}

static void decon_reg_set_ewr_enable(u32 id, u32 en)
{
	u32 val, mask;

	mask = EWR_EN_F;
	val = en ? ~0 : 0;
	decon_write_mask(id, EWR_CON, val, mask);
}

static void decon_reg_set_ewr_timer(u32 id, u32 cnt)
{
	decon_write(id, EWR_TIMER, cnt);
}

static void decon_reg_set_ewr_control(u32 id, u32 cnt, u32 en)
{
	decon_reg_set_ewr_timer(id, cnt);
	decon_reg_set_ewr_enable(id, en);
}

void decon_reg_update_ewr_control(u32 id, u32 fps)
{
	u32 cnt = decon_get_ewr_cycle(fps, 100);

	decon_reg_set_ewr_timer(id, cnt);
}
#endif

static void dsc_reg_set_pps_58_59_rc_range_param0(u32 dsc_id, u32 rc_range)
{
	u32 val, mask;

	val = PPS58_59_RC_RANGE_PARAM(rc_range);
	mask = PPS58_59_RC_RANGE_PARAM_MASK;
	dsc_write_mask(DSC_PPS56_59(dsc_id), val, mask);
}

static void dsc_reg_set_pps_36_87(u32 dsc_id, struct drm_dsc_config *dsc_cfg)
{
	u32 val;

	val = PPS36_FLATNESS_MIN_QP(dsc_cfg->flatness_min_qp);
	val |= PPS37_FLATNESS_MAX_QP(dsc_cfg->flatness_max_qp);
	val |= PPS38_39_RC_MODEL_SIZE(dsc_cfg->rc_model_size);
	sfrdma_dsc_write(DSC_PPS36_39(dsc_id), val);

	val = PPS40_RC_EDGE_FACTOR(dsc_cfg->rc_edge_factor >> 1);
	val |= PPS41_RC_QUANT_INCR_LIMIT0(dsc_cfg->rc_quant_incr_limit0);
	val |= PPS42_RC_QUANT_INCR_LIMIT1(dsc_cfg->rc_quant_incr_limit1);
	val |= PPS44_RC_TGT_OFFSET_HI(dsc_cfg->rc_tgt_offset_high);
	val |= PPS44_RC_TGT_OFFSET_LO(dsc_cfg->rc_tgt_offset_low);
	sfrdma_dsc_write(DSC_PPS40_43(dsc_id), val);

	val = PPS44_RC_BUF_THRESH_0(dsc_cfg->rc_buf_thresh[0]);
	val |= PPS45_RC_BUF_THRESH_1(dsc_cfg->rc_buf_thresh[1]);
	val |= PPS46_RC_BUF_THRESH_2(dsc_cfg->rc_buf_thresh[2]);
	val |= PPS47_RC_BUF_THRESH_3(dsc_cfg->rc_buf_thresh[3]);
	sfrdma_dsc_write(DSC_PPS44_47(dsc_id), val);

	val = PPS48_RC_BUF_THRESH_4(dsc_cfg->rc_buf_thresh[4]);
	val |= PPS49_RC_BUF_THRESH_5(dsc_cfg->rc_buf_thresh[5]);
	val |= PPS50_RC_BUF_THRESH_6(dsc_cfg->rc_buf_thresh[6]);
	val |= PPS51_RC_BUF_THRESH_7(dsc_cfg->rc_buf_thresh[7]);
	sfrdma_dsc_write(DSC_PPS48_51(dsc_id), val);

	val = PPS52_RC_BUF_THRESH_8(dsc_cfg->rc_buf_thresh[8]);
	val |= PPS53_RC_BUF_THRESH_9(dsc_cfg->rc_buf_thresh[9]);
	val |= PPS54_RC_BUF_THRESH_A(dsc_cfg->rc_buf_thresh[10]);
	val |= PPS55_RC_BUF_THRESH_B(dsc_cfg->rc_buf_thresh[11]);
	sfrdma_dsc_write(DSC_PPS52_55(dsc_id), val);

	val = PPS56_RC_BUF_THRESH_C(dsc_cfg->rc_buf_thresh[12]);
	val |= PPS57_RC_BUF_THRESH_D(dsc_cfg->rc_buf_thresh[13]);
	val |= PPS58_59_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 0));
	dsc_write(DSC_PPS56_59(dsc_id), val);

	val = PPS60_61_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 1));
	val |= PPS62_63_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 2));
	sfrdma_dsc_write(DSC_PPS60_63(dsc_id), val);

	val = PPS64_65_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 3));
	val |= PPS66_67_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 4));
	sfrdma_dsc_write(DSC_PPS64_67(dsc_id), val);

	val = PPS68_69_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 5));
	val |= PPS70_71_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 6));
	sfrdma_dsc_write(DSC_PPS68_71(dsc_id), val);

	val = PPS72_73_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 7));
	val |= PPS74_75_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 8));
	sfrdma_dsc_write(DSC_PPS72_75(dsc_id), val);

	val = PPS76_77_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 9));
	val |= PPS78_79_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 10));
	sfrdma_dsc_write(DSC_PPS76_79(dsc_id), val);

	val = PPS80_81_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 11));
	val |= PPS82_83_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 12));
	sfrdma_dsc_write(DSC_PPS80_83(dsc_id), val);

	val = PPS84_85_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 13));
	val |= PPS86_87_RC_RANGE_PARAM(exynos_drm_dsc_get_rc_range_params(dsc_cfg, 14));
	sfrdma_dsc_write(DSC_PPS84_87(dsc_id), val);
}

/* full size default value */
static u32 dsc_get_dual_slice_mode(struct exynos_dsc *dsc)
{
	u32 dual_slice_en = 0;

	if (dsc->dsc_count == 1) {
		if (dsc->slice_count == 2)
			dual_slice_en = 1;
	} else if (dsc->dsc_count == 2) {
		if (dsc->slice_count == 4)
			dual_slice_en = 1;
	} else {
		dual_slice_en = 0;
	}

	return dual_slice_en;
}

/* full size default value */
static u32 dsc_get_slice_mode_change(struct exynos_dsc *dsc)
{
	u32 slice_mode_ch = 0;

	if ((dsc->dsc_count == 2) && (dsc->slice_count == 2))
		slice_mode_ch = 1;

	return slice_mode_ch;
}

static void dsc_reg_config_control(u32 dsc_id, u32 ds_en, u32 sm_ch,
		u32 slice_width)
{
	u32 val;
	u32 remainder, grpcntline;

	val = DSC_SWAP(0x0, 0x1, 0x0);
	val |= DSC_DUAL_SLICE_EN_F(ds_en);
	val |= DSC_SLICE_MODE_CH_F(sm_ch);
	val |= DSC_FLATNESS_DET_TH_F(0x2);
	sfrdma_dsc_write(DSC_CONTROL1(dsc_id), val);

	remainder = slice_width % 3 ? : 3;
	grpcntline = (slice_width + 2) / 3;

	val = DSC_REMAINDER_F(remainder) | DSC_GRPCNTLINE_F(grpcntline);
	sfrdma_dsc_write(DSC_CONTROL3(dsc_id), val);
}

/*
 * - default : 0
 * - range : [0, 32] & (multiples of 2)
 *    if non-zero value is applied, this means slice_w increasing.
 *    therefore, DECON & DSIM setting must also be aligned.
 *    --> must check if DDI module is supporting this feature !!!
 */
#define NUM_EXTRA_MUX_BITS	246
static void dsc_calc_pps_info_v2(struct decon_config *config, struct decon_dsc *dsc_enc)
{
	u32 i, j;
	u32 slice_width_byte_unit;
	u32 comp_slice_width_byte_unit, comp_slice_width_pixel_unit;
	u32 dsc_enc0_w = 0;
	u32 dual_slice_en = 0;
	struct drm_dsc_config *dsc_cfg = &config->dsc_cfg;

	/* 3bytes per pixel */
	slice_width_byte_unit = dsc_cfg->slice_width * 3;
	/* integer value, /3 for 1/3 compression */
	comp_slice_width_byte_unit = slice_width_byte_unit / 3;
	/* integer value, /3 for pixel unit */
	comp_slice_width_pixel_unit = comp_slice_width_byte_unit / 3;

	i = comp_slice_width_byte_unit % 3;
	j = comp_slice_width_pixel_unit % 2;

	if (i == 0 && j == 0) {
		dsc_enc0_w = comp_slice_width_pixel_unit;
	} else if (i == 0 && j != 0) {
		dsc_enc0_w = comp_slice_width_pixel_unit + 1;
	} else if (i != 0) {
		while (1) {
			comp_slice_width_pixel_unit++;
			j = comp_slice_width_pixel_unit % 2;
			if (j == 0)
				break;
		}
		dsc_enc0_w = comp_slice_width_pixel_unit;
	}

	dual_slice_en = dsc_get_dual_slice_mode(&config->dsc);
	if (dual_slice_en) {
		dsc_enc0_w = dsc_enc0_w * 2;
	}

	/* Save information to structure variable */
	dsc_enc->version = exynos_drm_dsc_get_version(dsc_cfg);
	dsc_enc->comp_cfg = exynos_drm_dsc_get_comp_config(dsc_cfg);
	dsc_enc->bit_per_pixel = dsc_cfg->bits_per_pixel;
	dsc_enc->bits_per_component = dsc_cfg->bits_per_component;
	dsc_enc->line_buf_depth = dsc_cfg->line_buf_depth;
	dsc_enc->pic_height = dsc_cfg->pic_height;
	dsc_enc->pic_width = (dsc_cfg->pic_width) >> is_dual_blender(config);
	dsc_enc->slice_height = dsc_cfg->slice_height;
	dsc_enc->slice_width = dsc_cfg->slice_width;
	dsc_enc->chunk_size = dsc_cfg->slice_chunk_size;
	dsc_enc->initial_xmit_delay = dsc_cfg->initial_xmit_delay;
	dsc_enc->initial_dec_delay = dsc_cfg->initial_dec_delay;
	dsc_enc->initial_scale_value = dsc_cfg->initial_scale_value;
	dsc_enc->scale_increment_interval = dsc_cfg->scale_increment_interval;
	dsc_enc->scale_decrement_interval = dsc_cfg->scale_decrement_interval;
	dsc_enc->first_line_bpg_offset = dsc_cfg->first_line_bpg_offset;
	dsc_enc->nfl_bpg_offset = dsc_cfg->nfl_bpg_offset;
	dsc_enc->slice_bpg_offset = dsc_cfg->slice_bpg_offset;
	dsc_enc->initial_offset = dsc_cfg->initial_offset;
	dsc_enc->final_offset = dsc_cfg->final_offset;
	dsc_enc->rc_range_parameters = exynos_drm_dsc_get_rc_range_params(dsc_cfg, 0);

	dsc_enc->width_per_enc = dsc_enc0_w;
}

static void dsc_calc_pps_info(struct decon_config *config, struct decon_dsc *dsc_enc)
{
	u32 width, height;
	u32 slice_width, slice_height;
	u32 pic_width, pic_height;
	u32 width_eff;
	u32 dual_slice_en = 0;
	u32 bpp, chunk_size;
	u32 slice_bits;
	u32 groups_per_line, groups_total;

	/* initial values, also used for other pps calcualtion */
	const u32 rc_model_size = 0x2000;
	u32 num_extra_mux_bits = NUM_EXTRA_MUX_BITS;
	const u32 initial_xmit_delay = 0x200;
	const u32 initial_dec_delay = 0x4c0;
	/* when 'slice_w >= 70' */
	const u32 initial_scale_value = 0x20;
	const u32 first_line_bpg_offset = 0x0c;
	const u32 initial_offset = 0x1800;
	const u32 rc_range_parameters = 0x0102;

	u32 final_offset, final_scale;
	u32 flag, nfl_bpg_offset, slice_bpg_offset;
	u32 scale_increment_interval, scale_decrement_interval;
	u32 slice_width_byte_unit, comp_slice_width_byte_unit;
	u32 comp_slice_width_pixel_unit;
	u32 overlap_w = 0;
	u32 dsc_enc0_w = 0;
	u32 dsc_enc1_w = 0;
	u32 i, j;

	width = config->pscaler.en ? config->pscaler.width : config->image_width;
	height = config->pscaler.en ? config->pscaler.height : config->image_height;

	overlap_w = dsc_enc->overlap_w;

	if (config->dsc.dsc_count == 2)
		/* OVERLAP can be used in the dual-slice case (if one ENC) */
		width_eff = (width >> 1) + overlap_w;
	else
		width_eff = width + overlap_w;

	pic_width = width_eff;
	dual_slice_en = dsc_get_dual_slice_mode(&config->dsc);
	if (dual_slice_en)
		slice_width = width_eff >> 1;
	else
		slice_width = width_eff;

	pic_height = height;
	slice_height = config->dsc.slice_height;

	bpp = 8;
	chunk_size = slice_width;
	slice_bits = 8 * chunk_size * slice_height;

	while ((slice_bits - num_extra_mux_bits) % 48)
		num_extra_mux_bits--;

	groups_per_line = (slice_width + 2) / 3;
	groups_total = groups_per_line * slice_height;

	final_offset = rc_model_size - ((initial_xmit_delay * (8<<4) + 8)>>4)
		+ num_extra_mux_bits;
	final_scale = 8 * rc_model_size / (rc_model_size - final_offset);

	flag = (first_line_bpg_offset * 2048) % (slice_height - 1);
	nfl_bpg_offset = (first_line_bpg_offset * 2048) / (slice_height - 1);
	if (flag)
		nfl_bpg_offset = nfl_bpg_offset + 1;

	flag = 2048 * (rc_model_size - initial_offset + num_extra_mux_bits)
		% groups_total;
	slice_bpg_offset = 2048
		* (rc_model_size - initial_offset + num_extra_mux_bits)
		/ groups_total;
	if (flag)
		slice_bpg_offset = slice_bpg_offset + 1;

	scale_increment_interval = (2048 * final_offset) / ((final_scale - 9)
		* (nfl_bpg_offset + slice_bpg_offset));
	scale_decrement_interval = groups_per_line / (initial_scale_value - 8);

	/* 3bytes per pixel */
	slice_width_byte_unit = slice_width * 3;
	/* integer value, /3 for 1/3 compression */
	comp_slice_width_byte_unit = slice_width_byte_unit / 3;
	/* integer value, /3 for pixel unit */
	comp_slice_width_pixel_unit = comp_slice_width_byte_unit / 3;

	i = comp_slice_width_byte_unit % 3;
	j = comp_slice_width_pixel_unit % 2;

	if (i == 0 && j == 0) {
		dsc_enc0_w = comp_slice_width_pixel_unit;
		if (config->dsc.dsc_count == 2)
			dsc_enc1_w = comp_slice_width_pixel_unit;
	} else if (i == 0 && j != 0) {
		dsc_enc0_w = comp_slice_width_pixel_unit + 1;
		if (config->dsc.dsc_count == 2)
			dsc_enc1_w = comp_slice_width_pixel_unit + 1;
	} else if (i != 0) {
		while (1) {
			comp_slice_width_pixel_unit++;
			j = comp_slice_width_pixel_unit % 2;
			if (j == 0)
				break;
		}
		dsc_enc0_w = comp_slice_width_pixel_unit;
		if (config->dsc.dsc_count == 2)
			dsc_enc1_w = comp_slice_width_pixel_unit;
	}

	if (dual_slice_en) {
		dsc_enc0_w = dsc_enc0_w * 2;
		if (config->dsc.dsc_count == 2)
			dsc_enc1_w = dsc_enc1_w * 2;
	}

	/* Save information to structure variable */
	dsc_enc->version = 0x11;
	dsc_enc->comp_cfg = 0x30;
	dsc_enc->bit_per_pixel = bpp << 4;
#if defined(S5E3HAF_10BPC_COMPRESSION)
	dsc_enc->bits_per_component = 10;
#else
	dsc_enc->bits_per_component = 8;
#endif
	dsc_enc->line_buf_depth = dsc_enc->bits_per_component + 1;
	dsc_enc->pic_height = pic_height;
	dsc_enc->pic_width = pic_width;
	dsc_enc->slice_height = slice_height;
	dsc_enc->slice_width = slice_width;
	dsc_enc->chunk_size = chunk_size;
	dsc_enc->initial_xmit_delay = initial_xmit_delay;
	dsc_enc->initial_dec_delay = initial_dec_delay;
	dsc_enc->initial_scale_value = initial_scale_value;
	dsc_enc->scale_increment_interval = scale_increment_interval;
	dsc_enc->scale_decrement_interval = scale_decrement_interval;
	dsc_enc->first_line_bpg_offset = first_line_bpg_offset;
	dsc_enc->nfl_bpg_offset = nfl_bpg_offset;
	dsc_enc->slice_bpg_offset = slice_bpg_offset;
	dsc_enc->initial_offset = initial_offset;
	dsc_enc->final_offset = final_offset;
	dsc_enc->rc_range_parameters = rc_range_parameters;

	dsc_enc->width_per_enc = dsc_enc0_w;

	if (config->vendor_pps_en) {
		if (config->vendor_pps.initial_xmit_delay)
			dsc_enc->initial_xmit_delay = config->vendor_pps.initial_xmit_delay;
		if (config->vendor_pps.initial_dec_delay)
			dsc_enc->initial_dec_delay = config->vendor_pps.initial_dec_delay;
		if (config->vendor_pps.scale_increment_interval)
			dsc_enc->scale_increment_interval =
				config->vendor_pps.scale_increment_interval;
		if (config->vendor_pps.final_offset)
			dsc_enc->final_offset = config->vendor_pps.final_offset;
		if (config->vendor_pps.comp_cfg)
			dsc_enc->comp_cfg = config->vendor_pps.comp_cfg;
	}
}

static void dsc_reg_set_pps(u32 dsc_id, struct decon_dsc *dsc_enc)
{
	u32 val;
	u32 initial_dec_delay;

	val = dsc_read(DSC_PPS00_03(dsc_id));
	val &= ~(PPS00_VER_MASK | PPS03_BPC_LBD_MASK);
	val |= PPS00_VER(dsc_enc->version);
	val |= PPS03_BPC_LBD(dsc_enc->bits_per_component << 4 | dsc_enc->line_buf_depth);
	sfrdma_dsc_write(DSC_PPS00_03(dsc_id), val);
	//cal_log_info(dsc_id, "DSC_PPS00_03 = 0x%08x\n", val);

	val = PPS04_COMP_CFG(dsc_enc->comp_cfg);
	val |= PPS05_BPP(dsc_enc->bit_per_pixel);
	val |= PPS06_07_PIC_HEIGHT(dsc_enc->pic_height);
	sfrdma_dsc_write(DSC_PPS04_07(dsc_id), val);

	val = PPS08_09_PIC_WIDHT(dsc_enc->pic_width);
	val |= PPS10_11_SLICE_HEIGHT(dsc_enc->slice_height);
	sfrdma_dsc_write(DSC_PPS08_11(dsc_id), val);

	val = PPS12_13_SLICE_WIDTH(dsc_enc->slice_width);
	val |= PPS14_15_CHUNK_SIZE(dsc_enc->chunk_size);
	sfrdma_dsc_write(DSC_PPS12_15(dsc_id), val);

	/* VESA SCR v4 was included after DSC 1.2a */
	if (dsc_enc->version <= 0x11 && dsc_enc->initial_dec_delay == 0)
		initial_dec_delay = 0x01B4;
	else
		initial_dec_delay = dsc_enc->initial_dec_delay;
	val = PPS18_19_INIT_DEC_DELAY(initial_dec_delay);
	val |= PPS16_17_INIT_XMIT_DELAY(dsc_enc->initial_xmit_delay);
	sfrdma_dsc_write(DSC_PPS16_19(dsc_id), val);

	val = PPS21_INIT_SCALE_VALUE(dsc_enc->initial_scale_value);
	val |= PPS22_23_SCALE_INC_INTERVAL(dsc_enc->scale_increment_interval);
	sfrdma_dsc_write(DSC_PPS20_23(dsc_id), val);

	val = PPS24_25_SCALE_DEC_INTERVAL(dsc_enc->scale_decrement_interval);
	val |= PPS27_FL_BPG_OFFSET(dsc_enc->first_line_bpg_offset);
	sfrdma_dsc_write(DSC_PPS24_27(dsc_id), val);

	val = PPS28_29_NFL_BPG_OFFSET(dsc_enc->nfl_bpg_offset);
	val |= PPS30_31_SLICE_BPG_OFFSET(dsc_enc->slice_bpg_offset);
	sfrdma_dsc_write(DSC_PPS28_31(dsc_id), val);

	val = PPS32_33_INIT_OFFSET(dsc_enc->initial_offset);
	val |= PPS34_35_FINAL_OFFSET(dsc_enc->final_offset);
	sfrdma_dsc_write(DSC_PPS32_35(dsc_id), val);

	/* min_qp0 = 0 , max_qp0 = 4 , bpg_off0 = 2 */
	dsc_reg_set_pps_58_59_rc_range_param0(dsc_id,
		dsc_enc->rc_range_parameters);

	/* PPS79 ~ PPS87 : 3HF4 is different with VESA SCR v4 */
	if (dsc_enc->version <= 0x11) {
		sfrdma_dsc_write(DSC_PPS76_79(dsc_id), 0x1AB62AF6);
		sfrdma_dsc_write(DSC_PPS80_83(dsc_id), 0x2B342B74);
		sfrdma_dsc_write(DSC_PPS84_87(dsc_id), 0x3B746BF4);
	}

	/*
	 * SLSI was generated PPS table in probing time based on the PPS cmds
	 * or dsc configuration in dt. If new QP table is required by force,
	 * then the following code should be activated based on verified QP value.
	 */
#if defined(S5E3HAF_10BPC_COMPRESSION)
	if (dsc_enc->bits_per_component > 8) {
		val = PPS36_FLATNESS_MIN_QP(0x07);
		val |= PPS37_FLATNESS_MAX_QP(0x10);
		val |= PPS38_39_RC_MODEL_SIZE(0x2000);
		sfrdma_dsc_write(DSC_PPS36_39(dsc_id), val);


		val = PPS40_RC_EDGE_FACTOR(0x06);
		val |= PPS41_RC_QUANT_INCR_LIMIT0(0x0F);
		val |= PPS42_RC_QUANT_INCR_LIMIT1(0x0F);
		val |= PPS44_RC_TGT_OFFSET_HI(0x3);
		val |= PPS44_RC_TGT_OFFSET_LO(0x3);
		sfrdma_dsc_write(DSC_PPS40_43(dsc_id), val);

		sfrdma_dsc_write(DSC_PPS60_63(dsc_id), 0x22002A40);
		sfrdma_dsc_write(DSC_PPS64_67(dsc_id), 0x2ABE3AFC);
		sfrdma_dsc_write(DSC_PPS68_71(dsc_id), 0x3AFA3AF8);

		sfrdma_dsc_write(DSC_PPS72_75(dsc_id), 0x3B383B78);
		sfrdma_dsc_write(DSC_PPS76_79(dsc_id), 0x3BB64BF6);
		sfrdma_dsc_write(DSC_PPS80_83(dsc_id), 0x4C344C74);
		sfrdma_dsc_write(DSC_PPS84_87(dsc_id), 0x5C748CF4);
	}
#endif
}

/*
 * Following PPS SFRs will be set from DDI PPS Table (DSC Decoder)
 * : not 'fix' type
 *   - PPS04 ~ PPS35
 *   - PPS58 ~ PPS59
 *   <PPS Table e.g.> SEQ_PPS_SLICE4[] @ s6e3hf4_param.h
 */
static void dsc_get_decoder_pps_info(struct decon_dsc *dsc_dec,
		const unsigned char pps_t[90])
{
	dsc_dec->comp_cfg = (u32) pps_t[4];
	dsc_dec->bit_per_pixel = (u32) pps_t[5];
	dsc_dec->pic_height = (u32) (pps_t[6] << 8 | pps_t[7]);
	dsc_dec->pic_width = (u32) (pps_t[8] << 8 | pps_t[9]);
	dsc_dec->slice_height = (u32) (pps_t[10] << 8 | pps_t[11]);
	dsc_dec->slice_width = (u32) (pps_t[12] << 8 | pps_t[13]);
	dsc_dec->chunk_size = (u32) (pps_t[14] << 8 | pps_t[15]);
	dsc_dec->initial_xmit_delay = (u32) (pps_t[16] << 8 | pps_t[17]);
	dsc_dec->initial_dec_delay = (u32) (pps_t[18] << 8 | pps_t[19]);
	dsc_dec->initial_scale_value = (u32) pps_t[21];
	dsc_dec->scale_increment_interval = (u32) (pps_t[22] << 8 | pps_t[23]);
	dsc_dec->scale_decrement_interval = (u32) (pps_t[24] << 8 | pps_t[25]);
	dsc_dec->first_line_bpg_offset = (u32) pps_t[27];
	dsc_dec->nfl_bpg_offset = (u32) (pps_t[28] << 8 | pps_t[29]);
	dsc_dec->slice_bpg_offset = (u32) (pps_t[30] << 8 | pps_t[31]);
	dsc_dec->initial_offset = (u32) (pps_t[32] << 8 | pps_t[33]);
	dsc_dec->final_offset = (u32) (pps_t[34] << 8 | pps_t[35]);
	dsc_dec->rc_range_parameters = (u32) (pps_t[58] << 8 | pps_t[59]);
}

static u32 dsc_cmp_pps_enc_dec(u32 id, struct decon_dsc *p_enc,
		struct decon_dsc *p_dec)
{
	u32 diff_cnt = 0;

	if (p_enc->comp_cfg != p_dec->comp_cfg) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] comp_cfg(enc:dec=%d:%d)\n",
			p_enc->comp_cfg, p_dec->comp_cfg);
	}
	if (p_enc->bit_per_pixel != p_dec->bit_per_pixel) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] bit_per_pixel(enc:dec=%d:%d)\n",
			p_enc->bit_per_pixel, p_dec->bit_per_pixel);
	}
	if (p_enc->pic_height != p_dec->pic_height) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] pic_height(enc:dec=%d:%d)\n",
			p_enc->pic_height, p_dec->pic_height);
	}
	if (p_enc->pic_width != p_dec->pic_width) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] pic_width(enc:dec=%d:%d)\n",
			p_enc->pic_width, p_dec->pic_width);
	}
	if (p_enc->slice_height != p_dec->slice_height) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] slice_height(enc:dec=%d:%d)\n",
			p_enc->slice_height, p_dec->slice_height);
	}
	if (p_enc->slice_width != p_dec->slice_width) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] slice_width(enc:dec=%d:%d)\n",
			p_enc->slice_width, p_dec->slice_width);
	}
	if (p_enc->chunk_size != p_dec->chunk_size) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] chunk_size(enc:dec=%d:%d)\n",
			p_enc->chunk_size, p_dec->chunk_size);
	}
	if (p_enc->initial_xmit_delay != p_dec->initial_xmit_delay) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] init_xmit_delay(enc:dec=%d:%d)\n",
			p_enc->initial_xmit_delay, p_dec->initial_xmit_delay);
	}
	if (p_enc->initial_dec_delay != p_dec->initial_dec_delay) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] init_dec_delay(enc:dec=%d:%d)\n",
			p_enc->initial_dec_delay, p_dec->initial_dec_delay);
	}
	if (p_enc->initial_scale_value != p_dec->initial_scale_value) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] init_scale_value(enc:dec=%d:%d)\n",
			p_enc->initial_scale_value,
			p_dec->initial_scale_value);
	}
	if (p_enc->scale_increment_interval !=
			p_dec->scale_increment_interval) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] scl_inc_interval(enc:dec=%d:%d)\n",
					p_enc->scale_increment_interval,
					p_dec->scale_increment_interval);
	}
	if (p_enc->scale_decrement_interval !=
			p_dec->scale_decrement_interval) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] scl_dec_interval(enc:dec=%d:%d)\n",
					p_enc->scale_decrement_interval,
					p_dec->scale_decrement_interval);
	}
	if (p_enc->first_line_bpg_offset != p_dec->first_line_bpg_offset) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] first_line_bpg(enc:dec=%d:%d)\n",
					p_enc->first_line_bpg_offset,
					p_dec->first_line_bpg_offset);
	}
	if (p_enc->nfl_bpg_offset != p_dec->nfl_bpg_offset) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] nfl_bpg_offset(enc:dec=%d:%d)\n",
			p_enc->nfl_bpg_offset, p_dec->nfl_bpg_offset);
	}
	if (p_enc->slice_bpg_offset != p_dec->slice_bpg_offset) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] slice_bpg_offset(enc:dec=%d:%d)\n",
			p_enc->slice_bpg_offset, p_dec->slice_bpg_offset);
	}
	if (p_enc->initial_offset != p_dec->initial_offset) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] initial_offset(enc:dec=%d:%d)\n",
			p_enc->initial_offset, p_dec->initial_offset);
	}
	if (p_enc->final_offset != p_dec->final_offset) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] final_offset(enc:dec=%d:%d)\n",
			p_enc->final_offset, p_dec->final_offset);
	}
	if (p_enc->rc_range_parameters != p_dec->rc_range_parameters) {
		diff_cnt++;
		cal_log_debug(id, "[dsc_pps] rc_range_params(enc:dec=%d:%d)\n",
						p_enc->rc_range_parameters,
						p_dec->rc_range_parameters);
	}

	cal_log_debug(id, "[dsc_pps] total different count : %d\n", diff_cnt);

	return diff_cnt;
}

/*
 * This table is only used to check DSC setting value when debugging
 * Copy or Replace table's data from current using LCD information
 * ( e.g. : SEQ_PPS_SLICE4 @ s6e3hf4_param.h )
 */
static const unsigned char DDI_PPS_INFO[] = {
	0x11, 0x00, 0x00, 0x89, 0x30,
	0x80, 0x0A, 0x00, 0x05, 0xA0,
	0x00, 0x40, 0x01, 0x68, 0x01,
	0x68, 0x02, 0x00, 0x01, 0xB4,

	0x00, 0x20, 0x04, 0xF2, 0x00,
	0x05, 0x00, 0x0C, 0x01, 0x87,
	0x02, 0x63, 0x18, 0x00, 0x10,
	0xF0, 0x03, 0x0C, 0x20, 0x00,

	0x06, 0x0B, 0x0B, 0x33, 0x0E,
	0x1C, 0x2A, 0x38, 0x46, 0x54,
	0x62, 0x69, 0x70, 0x77, 0x79,
	0x7B, 0x7D, 0x7E, 0x01, 0x02,

	0x01, 0x00, 0x09, 0x40, 0x09,
	0xBE, 0x19, 0xFC, 0x19, 0xFA,
	0x19, 0xF8, 0x1A, 0x38, 0x1A,
	0x78, 0x1A, 0xB6, 0x2A, 0xF6,

	0x2B, 0x34, 0x2B, 0x74, 0x3B,
	0x74, 0x6B, 0xF4, 0x00, 0x00
};

static void dsc_reg_set_encoder(u32 id, struct decon_config *config,
		struct decon_dsc *dsc_enc, bool gen_pps)
{
	u32 i;
	u32 dsc_id;
	u32 ds_en = 0;
	u32 sm_ch = 0;
	/* DDI PPS table : for compare with ENC PPS value */
	struct decon_dsc dsc_dec;
	/* set corresponding table like 'SEQ_PPS_SLICE4' */
	const unsigned char *pps_t = DDI_PPS_INFO;
	u32 chk_en = 0;

	ds_en = dsc_get_dual_slice_mode(&config->dsc);
	cal_log_debug(id, "dual slice(%d)\n", ds_en);

	sm_ch = dsc_get_slice_mode_change(&config->dsc);
	cal_log_debug(id, "slice mode change(%d)\n", sm_ch);

	if (gen_pps)
		dsc_calc_pps_info(config, dsc_enc);
	else
		dsc_calc_pps_info_v2(config, dsc_enc);

	if (id == 0 || id == 1) {
		dsc_id = (id == 0) ? DECON_DSC_ENC0 : DECON_DSC_ENC2;
		for (i = 0; i < config->dsc.dsc_count; i++) {
			dsc_reg_config_control(dsc_id + i, ds_en, sm_ch,
					dsc_enc->slice_width);
			dsc_reg_set_pps(dsc_id + i, dsc_enc);
			if (!gen_pps)
				dsc_reg_set_pps_36_87(dsc_id + i, &config->dsc_cfg);
		}

	} else if (id == 2) {	/* only for DP */
		dsc_reg_config_control(DECON_DSC_ENC4, ds_en, sm_ch,
				dsc_enc->slice_width);
		dsc_reg_set_pps(DECON_DSC_ENC4, dsc_enc);
		dsc_reg_set_pps_36_87(DECON_DSC_ENC4, &config->dsc_cfg);
		if (is_dual_blender(config)) {
			cal_log_info(id, "[Dual Blender] Enable DSC5\n");
			dsc_reg_config_control(DECON_DSC_ENC5, ds_en, sm_ch,
					dsc_enc->slice_width);
			dsc_reg_set_pps(DECON_DSC_ENC5, dsc_enc);
			dsc_reg_set_pps_36_87(DECON_DSC_ENC5, &config->dsc_cfg);
		}
	}

	if (chk_en) {
		dsc_get_decoder_pps_info(&dsc_dec, pps_t);
		if (dsc_cmp_pps_enc_dec(id, dsc_enc, &dsc_dec))
			cal_log_debug(id, "[WARNING] Check PPS value!!\n");
	}
}

static void decon_reg_clear_int_all(u32 id)
{
	u32 mask;

	mask = (INT_EN_FRAME_DONE
			| INT_EN_DQE_DIMMING_END
			| INT_EN_DQE_DIMMING_START
			| INT_EN_FRAME_START);
	decon_write_mask(id, DECON_INT_PEND, ~0, mask);

	mask = (INT_EN_UNDERRUN | INT_EN_RESOURCE_CONFLICT | INT_EN_TIME_OUT);
	decon_write_mask(id, DECON_INT_PEND_EXTRA, ~0, mask);
}

static void decon_reg_set_blender_bg_size(u32 id, struct decon_config *config)
{
	u32 width, val;

	width = config->image_width;
	if (is_dual_blender(config))
		width /= 2;
	if (config->mode.dsi_mode == DSI_MODE_DUAL_DSI)
		width *= 2;

	val = BLENDER_BG_HEIGHT_F(config->image_height) | BLENDER_BG_WIDTH_F(width);
	decon_write(id, BLD_BG_IMG_SIZE_PRI, val);
}

u32 decon_reg_get_enable_windows(u32 id)
{
	u32 win_idx;
	u32 enable_wins = 0;

	for (win_idx = 0; win_idx < MAX_WIN_PER_DECON; win_idx++) {
		if (wincon_read_mask(id, DECON_CON_WIN(win_idx), _WIN_EN_F))
			enable_wins |= (1 << win_idx);
	}

	return enable_wins;
}

static void decon_reg_update_req_global(u32 id)
{
	u32 mask = SHD_REG_UP_REQ_GLOBAL | SHD_REG_UP_REQ_FOR_DECON;
	struct decon_device *decon = get_decon_drvdata(id);

	cal_log_debug(id, "+\n");

	if (decon->config.mode.op_mode == DECON_VIDEO_HYBRID_MODE)
		dsim_reg_set_pll_sleep_block(id, true);

	/* Since video mode updated immediately after "Global SHD Update"
	 * (The subsequent update is frame done timing), update write
	 * should not be written by dividing "Global SHD Update" &
	 * "DQE SHD Update", instead, it has to be done together as in
	 * decon_reg_update_req_global_dqe()
	 * For command mode, TE unmask is added later, so
	 * "Global SHD Update" & "DQE SHD Update" occurs in the same timing
	 * by TE
	 * So, decon_reg_update_req_global() should work for both
	 * command & video mode of operation.
	 * In DP scenario, decon dither can be enabled by ENHANCE_DITHER_ON.
	 */

	if ((id <= 1) && decon_read_mask(id, DATA_PATH_CON, ENHANCE_DQE_ON))
		mask |= (SHD_REG_UP_REQ_DQE | SHD_REG_UP_REQ_DQE_CGC);

	if (decon_read_mask(id, DATA_PATH_CON, COMP_DSC_MASK))
		mask |= SHD_REG_UP_REQ_CMP;

	if (decon_read_mask(id, DATA_PATH_CON, AIQE_ON_SCALER_ON))
		mask |= SHD_REG_UP_REQ_AIQE;

	decon_write_mask(id, SHD_REG_UP_REQ, ~0, mask);
}

static int decon_reg_stop_perframe_dsi(u32 id, struct decon_config *config,
		u32 fps)
{
	int ret = 0;
	/* timeout_us : 1000000us / fps + 50% margin */
	const int timeout_us = DIV_ROUND_UP(USEC_PER_SEC * 15, fps * 10);

	cal_log_debug(id, "%s +\n", __func__);

	if ((config->mode.op_mode == DECON_COMMAND_MODE) &&
			(config->mode.trig_mode == DECON_HW_TRIG))
		decon_reg_set_trigger(id, config->mode.trig_mode, DECON_TRIG_MASK);

	/* perframe stop */
	decon_reg_per_frame_off(id);
	decon_reg_update_req_global(id);

	ret = decon_reg_wait_run_is_off_timeout(id, timeout_us);

	cal_log_debug(id, "%s -\n", __func__);
	return ret;
}

#if IS_ENABLED(CONFIG_DRM_SAMSUNG_DP)
static int decon_reg_stop_perframe_dp(u32 id, u32 fps)
{
	int ret = 0;
	/* timeout_us : 1000000us / fps + 50% margin */
	const int timeout_us = DIV_ROUND_UP(USEC_PER_SEC * 15, fps * 10);

	cal_log_debug(id, "%s +\n", __func__);

	/* perframe stop */
	decon_reg_per_frame_off(id);
	decon_reg_update_req_global(id);

	ret = decon_reg_wait_run_is_off_timeout(id, timeout_us);
	if (ret == 0)
		dp_reg_lh_p_ch_power(0);
	else
		cal_log_err(id,	"%s fail, skip lh_p_ch_power off\n", __func__);

	cal_log_debug(id, "%s -\n", __func__);
	return ret;
}
#else
static inline int decon_reg_stop_perframe_dp(u32 id, u32 fps) { return 0; }
#endif

static bool __is_recovery_begin(struct decon_device *decon)
{
	bool begin = false;
	enum recovery_state state = exynos_recovery_get_state(decon);

	if ((state == RECOVERY_TRIGGER) || (state == RECOVERY_BEGIN))
		begin = true;

	return begin;
}

static bool __is_recovery_running(struct decon_device *decon)
{
	bool recovering = false;
	enum recovery_state state = exynos_recovery_get_state(decon);

	if ((__is_recovery_begin(decon)) || (state == RECOVERY_RESTORE))
		recovering = true;

	return recovering;
}

static int decon_reg_init_datalane_state(u32 id)
{
	struct decon_device *decon;
	struct dsim_device *dsim;

	decon = get_decon_drvdata(id);
	if (!decon)
		return -EINVAL;

	dsim = decon_get_dsim(decon);
	if (!dsim)
		return -EINVAL;

	if (__is_recovery_running(decon))
		dsim_reg_set_datalane_state(dsim->id);

	return 0;
}

static int decon_reg_stop_inst_dsi(u32 id, struct decon_config *config, u32 fps)
{
	int ret = 0;
	const int timeout_us = DIV_ROUND_UP(USEC_PER_SEC * 15, fps * 10);

	cal_log_debug(id, "%s +\n", __func__);

	if ((config->mode.op_mode == DECON_COMMAND_MODE) &&
			(config->mode.trig_mode == DECON_HW_TRIG))
		decon_reg_set_trigger(id, config->mode.trig_mode, DECON_TRIG_MASK);

	/* instant stop */
	decon_reg_direct_on_off(id, 0);
	decon_reg_update_req_global(id);
	decon_reg_init_datalane_state(id);

	ret = decon_reg_wait_run_is_off_timeout(id, timeout_us);

	cal_log_debug(id, "%s -\n", __func__);
	return ret;
}

#if IS_ENABLED(CONFIG_DRM_SAMSUNG_DP)
static int decon_reg_stop_inst_dp(u32 id, u32 fps)
{
	int ret = 0;
	const int timeout_us = DIV_ROUND_UP(USEC_PER_SEC * 15, fps * 10);

	cal_log_debug(id, "%s +\n", __func__);

	/* instant stop */
	decon_reg_direct_on_off(id, 0);
	decon_reg_update_req_global(id);

	dp_reg_lh_p_ch_power(0);

	ret = decon_reg_wait_run_is_off_timeout(id, timeout_us);

	cal_log_debug(id, "%s -\n", __func__);
	return ret;
}
#else
static inline int decon_reg_stop_inst_dp(u32 id, u32 fps) { return 0; }
#endif

void decon_reg_set_win_enable(u32 id, u32 win_idx, u32 en)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	mask = _WIN_EN_F;
	wincon_write_mask(id, DECON_CON_WIN(win_idx), val, mask);
	cal_log_debug(id, "%s: WINCON%d = 0x%x\n", __func__, win_idx,
			wincon_read(id, DECON_CON_WIN(win_idx)));
}

/*
 * argb_color : 32-bit
 * A[31:24] - R[23:16] - G[15:8] - B[7:0]
 */
static void decon_reg_set_win_mapcolor(u32 id, u32 win_idx, u32 argb_color)
{
	u32 val, mask;
	u32 mc_alpha = 0, mc_red = 0;
	u32 mc_green = 0, mc_blue = 0;

	mc_alpha = (argb_color >> 24) & 0xFF;
	mc_red = (argb_color >> 16) & 0xFF;
	mc_green = (argb_color >> 8) & 0xFF;
	mc_blue = (argb_color >> 0) & 0xFF;

	val = decon_read(id, GLOBAL_CON) & GLOBAL_CON_TEN_BPC_MODE_F;
	if (val) {
		mc_red = (mc_red << 2) | ((mc_red >> 6) & 0x3);
		mc_green = (mc_green << 2) | ((mc_green >> 6) & 0x3);
		mc_blue = (mc_blue << 2) | ((mc_blue >> 6) & 0x3);
	}
	cal_log_debug(id, "TEN_BPC=%d : A=%02Xh, R=%03Xh, G=%03Xh, B=%03Xh\n",
			val ? 1 : 0, mc_alpha, mc_red, mc_green, mc_blue);

	val = WIN_MAPCOLOR_A_F(mc_alpha) | WIN_MAPCOLOR_R_F(mc_red);
	mask = WIN_MAPCOLOR_A_MASK | WIN_MAPCOLOR_R_MASK;
	win_write_mask(id, WIN_COLORMAP_0(win_idx), val, mask);

	val = WIN_MAPCOLOR_G_F(mc_green) | WIN_MAPCOLOR_B_F(mc_blue);
	mask = WIN_MAPCOLOR_G_MASK | WIN_MAPCOLOR_B_MASK;
	win_write_mask(id, WIN_COLORMAP_1(win_idx), val, mask);
}

static void decon_reg_set_win_plane_alpha(u32 id, u32 win_idx, u32 a0, u32 a1)
{
	u32 val, mask;

	val = WIN_ALPHA1_F(a1) | WIN_ALPHA0_F(a0);
	mask = WIN_ALPHA1_MASK | WIN_ALPHA0_MASK;
	win_write_mask(id, WIN_FUNC_CON_0(win_idx), val, mask);
}

static void decon_reg_set_winmap(u32 id, u32 win_idx, u32 color, u32 en)
{
	u32 val, mask;

	/* Enable */
	val = en ? ~0 : 0;
	mask = WIN_MAPCOLOR_EN_F;
	wincon_write_mask(id, DECON_CON_WIN(win_idx), val, mask);
	cal_log_debug(id, "%s: 0x%x\n", __func__,
			wincon_read(id, DECON_CON_WIN(win_idx)));

	/* Color Set */
	decon_reg_set_win_mapcolor(id, win_idx, color);
}

/* ALPHA_MULT selection used in (a',b',c',d') coefficient */
static void decon_reg_set_win_alpha_mult(u32 id, u32 win_idx, u32 a_sel)
{
	u32 val, mask;

	val = WIN_ALPHA_MULT_SRC_SEL_F(a_sel);
	mask = WIN_ALPHA_MULT_SRC_SEL_MASK;
	win_write_mask(id, WIN_FUNC_CON_0(win_idx), val, mask);
}

static void decon_reg_set_win_sub_coeff(u32 id, u32 win_idx,
		u32 fgd, u32 bgd, u32 fga, u32 bga)
{
	u32 val, mask;

	/*
	 * [ Blending Equation ]
	 * Color : Cr = (a x Cf) + (b x Cb)  <Cf=FG pxl_C, Cb=BG pxl_C>
	 * Alpha : Ar = (c x Af) + (d x Ab)  <Af=FG pxl_A, Ab=BG pxl_A>
	 *
	 * [ User-defined ]
	 * a' = WINx_FG_ALPHA_D_SEL : Af' that is multiplied by FG Pixel Color
	 * b' = WINx_BG_ALPHA_D_SEL : Ab' that is multiplied by BG Pixel Color
	 * c' = WINx_FG_ALPHA_A_SEL : Af' that is multiplied by FG Pixel Alpha
	 * d' = WINx_BG_ALPHA_A_SEL : Ab' that is multiplied by BG Pixel Alpha
	 */

	val = (WIN_FG_ALPHA_D_SEL_F(fgd)
		| WIN_BG_ALPHA_D_SEL_F(bgd)
		| WIN_FG_ALPHA_A_SEL_F(fga)
		| WIN_BG_ALPHA_A_SEL_F(bga));
	mask = (WIN_FG_ALPHA_D_SEL_MASK
		| WIN_BG_ALPHA_D_SEL_MASK
		| WIN_FG_ALPHA_A_SEL_MASK
		| WIN_BG_ALPHA_A_SEL_MASK);
	win_write_mask(id, WIN_FUNC_CON_1(win_idx), val, mask);
}

static void decon_reg_set_win_func(u32 id, u32 win_idx,
		enum decon_win_func pd_func)
{
	u32 val, mask;

	val = WIN_FUNC_F(pd_func);
	mask = WIN_FUNC_MASK;
	win_write_mask(id, WIN_FUNC_CON_0(win_idx), val, mask);
}

static void decon_reg_set_win_bnd_function(u32 id, u32 win_idx,
		struct decon_window_regs *regs)
{
	int plane_a = regs->plane_alpha;
	u32 blend = regs->blend;
	enum decon_win_func pd_func = PD_FUNC_USER_DEFINED;
	u8 alpha0 = plane_a;
	u8 alpha1 = 0;
	bool is_plane_a = false;
	u32 af_d = BND_COEF_ONE, ab_d = BND_COEF_ZERO,
		af_a = BND_COEF_ONE, ab_a = BND_COEF_ZERO;

	if ((plane_a > 0) && (plane_a <= 0xff))
		is_plane_a = true;

	if ((blend == DECON_BLENDING_NONE) && is_plane_a) {
		af_d = BND_COEF_PLANE_ALPHA0;
		ab_d = BND_COEF_ZERO;
		af_a = BND_COEF_PLANE_ALPHA0;
		ab_a = BND_COEF_ZERO;
	} else if (blend == DECON_BLENDING_COVERAGE) {
		af_d = BND_COEF_ALPHA_MULT;
		ab_d = BND_COEF_1_M_ALPHA_MULT;
		af_a = BND_COEF_ALPHA_MULT;
		ab_a = BND_COEF_1_M_ALPHA_MULT;
	} else if (blend == DECON_BLENDING_PREMULT) {
		af_d = BND_COEF_PLANE_ALPHA0;
		ab_d = BND_COEF_1_M_ALPHA_MULT;
		af_a = BND_COEF_PLANE_ALPHA0;
		ab_a = BND_COEF_1_M_ALPHA_MULT;
	} else if (blend == DECON_BLENDING_NONE) {
		cal_log_debug(id, "none blending(no plane alpha) mode\n");
	} else {
		cal_log_warn(id, "undefined blending mode\n");
	}

	decon_reg_set_win_plane_alpha(id, win_idx, alpha0, alpha1);
	decon_reg_set_win_alpha_mult(id, win_idx, ALPHA_MULT_SRC_SEL_AF);
	decon_reg_set_win_func(id, win_idx, pd_func);
	if (pd_func == PD_FUNC_USER_DEFINED)
		decon_reg_set_win_sub_coeff(id,
				win_idx, af_d, ab_d, af_a, ab_a);
}

/*
 * PLL_SLEEP_CON register is changed from 7.3 version
 * - pll sleep is controlled by dsim link instead of decon
 *   (DSIM_OPTION_SUITE[21]: OPT_PLL_SLEEP_SELF_CTRL
 */
void decon_reg_set_pll_sleep(u32 id, u32 en)
{
	return;
}

/*
 * PLL_SLEEP_MASK is removed from 7.3 version.
 * - pll sleep is controlled by dsim link instead of decon
 *   (DSIM_OPTION_SUITE[21]: OPT_PLL_SLEEP_SELF_CTRL
 */
void decon_reg_set_pll_wakeup(u32 id, u32 en)
{
	return;
}

/*
 * PLL_SLEEP_CON register is changed from 7.3 version
 * - PLL_WAKEUP_EN
 *   0 = Disable PLL sleep control
 *   1 = Enable PLL sleep control
 */
void decon_reg_set_pll_wakeup_en(u32 id, u32 en)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	mask = PLL_WAKEUP_EN;
	decon_write_mask(id, PLL_SLEEP_CON, val, mask);
}

static void decon_reg_set_urgent(u32 id, struct decon_config *config)
{
	// Only set urgent for DECON0 now
	if (id == 0) {
		decon_reg_set_rd_urgent_enable(id,
				config->mode.op_mode ? 0 : config->urgent.rd_en);
		decon_reg_set_rd_urgent_threshold(id,
						  config->urgent.rd_hi_thres,
						  config->urgent.rd_lo_thres);
		decon_reg_set_rd_wait_cycle(id, config->urgent.rd_wait_cycle);
		decon_reg_set_wr_urgent_enable(id, config->urgent.wr_en);
		decon_reg_set_wr_urgent_threshold(id,
						  config->urgent.wr_hi_thres,
						  config->urgent.wr_lo_thres);
		decon_reg_set_dta_enable(id, config->urgent.dta_en);
		decon_reg_set_dta_threshold(id,
					    config->urgent.dta_hi_thres,
					    config->urgent.dta_lo_thres);
	}
}

static void decon_reg_set_ur_control(u32 id, u32 en, u32 lo, u32 hi)
{
	u32 val;

	val = LINE_CNT_HIGH_TH_F_V(hi) | LINE_CNT_LOW_TH_F_V(lo) | HANDLER_EN_F_V(en);

	decon_write(id, UNDERRUN_CON, val);
}

static void decon_reg_set_ur_color(u32 id, u32 color)
{
	u32 val;

	val = COLOR_B_F_V(color) | COLOR_G_F_V(color) | COLOR_R_F_V(color);

	decon_write(id, UNDERRUN_PIXEL_COL, val);
}

static void decon_reg_set_underrun_handler(u32 id, struct decon_config *config)
{
	struct decon_underrun *h = &config->underrun_handler;

	// Only set urgent for DECON0 now
	if (id == 0) {
		decon_reg_set_ur_control(id, h->ur_en, h->ur_lo_cnt, h->ur_hi_cnt);
		decon_reg_set_ur_color(id, h->ur_color);
	}
}


static void decon_reg_get_version(u32 id, struct decon_config *config)
{
	u32 val;

	if (config->version.major == 0 && config->version.minor == 0) {
		val = decon_read(id, DECON_VERSION);
		config->version.major = HEXSTR2DEC(DECON_VERSION_GET_MAJOR(val));
		config->version.minor = HEXSTR2DEC(DECON_VERSION_GET_MINOR(val));
		cal_log_info(id, "decon version : %02d.%02d.00\n",
				config->version.major, config->version.minor);
	}
}

static void decon_reg_set_vmc_mode(u32 id, enum decon_op_mode mode)
{
	u32 val, mask;

	val = (mode == DECON_VIDEO_HYBRID_MODE) ? ~0 : 0;
	mask = VMC_MODE_EN;
	decon_write_mask(id, VMC_CNTL, val, mask);
}

static void decon_reg_set_bpc_and_dither(u32 id, struct decon_config *config)
{
	/*
	 * decon processes data in the bpc mode of DPP,
	 * If any input data of DECON from DPP is 10bpc mode,
	 * then DECON and the others DPP also support 10bpc mode.
	 */
	decon_reg_set_bpc(id, config->in_bpc);

	if (!(config->out_type & DECON_OUT_DP))
		return;

	/* The DECON(w/o DQE dither) must use DECON dither. */
	if (config->in_bpc >= 10 && config->out_bpc == 8)
		decon_reg_set_dither_enable(id, true);
	else
		decon_reg_set_dither_enable(id, false);
}

/******************** EXPORTED DECON CAL APIs ********************/
void decon_reg_init_sramc(u32 id, u32 fid)
{
	sramc_g_reg_init(id, fid);
	sramc_d_reg_init(id, fid);
}

void decon_reg_config_data_path(u32 id, struct decon_config *config)
{
       decon_reg_set_blender_bg_size(id, config);

       decon_reg_set_rgb_order(id, config);

       decon_reg_set_outif(id, config);

       decon_reg_set_data_path(id, config);

       decon_reg_set_data_path_size(id, config);

       decon_reg_set_sram_enable(id, config);

       decon_reg_config_disp_scaler(id, config);

       decon_reg_set_bpc_and_dither(id, config);
}

int decon_reg_init(u32 id, struct decon_config *config)
{
	int fid;
	int ret = 0;

	for (fid = 0; fid < MAX_DPUF_CNT; fid++)
		decon_reg_init_sramc(id, fid);

	decon_reg_set_clkgate_mode(id, 0);

	/* TODO: Remove set plsave error in NWd.
	 * SECURE_CON register is secure type */
	//decon_reg_set_pslave_err(id, 1);

	if (config->out_type & DECON_OUT_DP) {
		/* Can not use qactive pll at 2100
		 * Must use ewr instead of qactive at 2100
		 * decon_reg_set_te_qactive_pll_mode(id, 1);
		 */
		decon_reg_set_ewr_mode(id, 1);
	}

	decon_reg_set_operation_mode(id, config->mode.op_mode);
	decon_reg_set_vmc_mode(id, config->mode.op_mode);

	/* enable once at init time */
	decon_reg_set_latency_monitor_enable(id, 1);
	/* enable rd/wr urgent */
	decon_reg_set_urgent(id, config);
	decon_reg_set_underrun_handler(id, config);

#if IS_ENABLED(CONFIG_EXYNOS_CMD_SVSYNC) || IS_ENABLED(CONFIG_EXYNOS_CMD_SVSYNC_ONOFF)
	decon_reg_set_svsync_enable(id, config);
#endif

	/* Set a TRIG mode */
	/* This code is for only DECON 2 s/w trigger mode */
	decon_reg_init_trigger(id, config);
	decon_reg_config_data_path(id, config);

	if (config->mode.op_mode == DECON_COMMAND_MODE) {
#if defined(CONFIG_DRM_SAMSUNG_EWR)
		decon_reg_set_ewr_control(id,
				decon_get_ewr_cycle(config->fps, 100), 1);
#endif
	}

	/* asserted interrupt should be cleared before initializing decon hw */
	decon_reg_clear_int_all(id);

#if defined(CONFIG_EXYNOS_PLL_SLEEP)
	if (config->out_type & DECON_OUT_DSI)
		decon_reg_set_pll_wakeup_en(id, 1);
#endif

	decon_reg_set_interrupts(id, 1);
	decon_reg_get_version(id, config);

	/*
	 * decon idle update is required
	 * for decon to send esync_dsim to dsim
	 * even before decon runs.
	 */
	if (config->mode.op_mode == DECON_VIDEO_HYBRID_MODE) {
		if (decon_reg_get_dsimif(id, config) != SEL_DSIM(id == 1 ? 2 : 0)) {
			cal_log_warn(id, "dsimif wasn't set\n");
			return -1;
		}
		if (decon_reg_get_run_status(id))
			cal_log_info(id, "already running\n");
		else {
			decon_write_mask(id, SHD_REG_UP_REQ, ~0, SHD_REG_UP_REQ_GLOBAL);
			if (!decon_reg_check_shd_outif_path(id, config)) {
				cal_log_warn(id, "outif_path wasn't set\n");
				decon_write_mask(id, SHD_REG_UP_REQ, ~0, SHD_REG_UP_REQ_GLOBAL);
				if (!decon_reg_check_shd_outif_path(id, config))
					ret = -1;
			}
		}
	}

	return ret;
}

void decon_reg_cwb_update_req(u32 id)
{
	decon_write_mask(id, DATA_PATH_CON_1, CWB_ONESHOT_UP_F, CWB_ONESHOT_UP_F);
}

int decon_reg_start(u32 id, struct decon_config *config)
{
	int ret = 0;
#if IS_ENABLED(CONFIG_DRM_SAMSUNG_DP)
	if (config->out_type & DECON_OUT_DP)
		dp_reg_lh_p_ch_power(1);
#endif

	decon_reg_direct_on_off(id, 1);
	decon_reg_update_req_global(id);

	/*
	 * DECON goes to run-status as soon as
	 * request shadow update without HW_TE
	 */
	ret = decon_reg_wait_run_status_timeout(id, 2 * 1000); /* timeout 2ms */

	return ret;
}

int decon_reg_chk_rsc_status_by_decon_id(u32 id)
{
	u32 occupancy = 0;
	int i = 0, ret = 0;
	u64 rsc_ch = decon_reg_get_rsc_ch(id);

	cal_log_info(id, "[RSC CH][0x%016llX]\n", rsc_ch);
	for (i = 0; i < MAX_WIN_PER_DECON; ++i) {
		occupancy = is_decon_using_ch(rsc_ch, i);
		if (id == occupancy) {
			cal_log_err(id, "ERR ID:%d, CHs: %d\n", occupancy, i);
			ret = -EINVAL;
		}
	}
	return ret;
}

/*
 * stop sequence should be carefully for stability
 * try sequecne
 *	1. perframe off
 *	2. instant off
 */
int decon_reg_stop(u32 id, struct decon_config *config, bool rst, u32 fps)
{
	int ret = 0;
	bool recovering = false;
	struct decon_device *decon = container_of(config, struct decon_device,
					config);

	decon_reg_set_interrupts(id, 0);

	if (__is_recovery_running(decon))
		recovering = true;

#if defined(CONFIG_EXYNOS_PLL_SLEEP)
	/* when pll is asleep, need to wake it up before stopping */
	if (config->out_type & DECON_OUT_DSI &&
		config->mode.op_mode == DECON_COMMAND_MODE &&
		config->mode.dsi_mode != DSI_MODE_DUAL_DSI &&
		!recovering)
		decon_reg_set_pll_wakeup(id, 1);
#endif

	if (config->out_type & DECON_OUT_DP) {
		/* Can not use qactive pll at 2100
		 * Must use ewr instead of qactive at 2100
		 * decon_reg_set_te_qactive_pll_mode(id, 0);
		 */
		decon_reg_set_ewr_mode(id, 0);
	}

	/* call perframe stop */
	if (config->out_type & DECON_OUT_DSI) {
		if (recovering) {
			ret = decon_reg_stop_inst_dsi(id, config, fps);
			if (ret < 0)
				cal_log_err(id, "inst_stop(DSI) failed during recovery\n");
		} else {
			ret = decon_reg_stop_perframe_dsi(id, config, fps);
			if (ret < 0) {
				cal_log_err(id, "failed to perframe_stop(DSI)\n");
				/* if fails, call decon instant off */
				ret = decon_reg_stop_inst_dsi(id, config, fps);
				if (ret < 0)
					cal_log_err(id, "failed to inst_stop(DSI)\n");
			}
		}
	} else if (config->out_type & DECON_OUT_DP) {
		ret = decon_reg_stop_perframe_dp(id, fps);
		if (ret < 0) {
			cal_log_err(id, "failed to perframe_stop\n");
			/* if fails, call decon instant off */
			ret = decon_reg_stop_inst_dp(id, fps);
			if (ret < 0)
				cal_log_err(id, "failed to instant_stop(DP)\n");
		}
	}

	/* assert reset when stopped normally or requested */
	if (!ret && rst)
		decon_reg_reset(id);

	decon_reg_clear_int_all(id);

	return ret;
}

void decon_reg_set_window_control(u32 id, int win_idx,
		struct decon_window_regs *regs, u32 winmap_en)
{
	cal_log_debug(id, "win id = %d\n", win_idx);
	decon_reg_set_win_bnd_function(id, win_idx, regs);
	win_write(id, WIN_START_POSITION(win_idx), regs->start_pos);
	win_write(id, WIN_END_POSITION(win_idx), regs->end_pos);
	win_write(id, WIN_START_TIME_CON(win_idx), regs->start_time);
	decon_reg_set_winmap(id, win_idx, regs->colormap, winmap_en);

	decon_reg_config_win_channel(id, win_idx, regs->ch);
	decon_reg_set_win_enable(id, win_idx, 1);

	cal_log_debug(id, "regs->ch(%d)\n", regs->ch);
}

void decon_reg_set_trigger(u32 id, enum decon_trig_mode trig_mode,
		enum decon_set_trig trig)
{
	u32 val, mask;

	if (trig_mode == DECON_SW_TRIG) {
		val = (trig == DECON_TRIG_UNMASK) ? SW_TRIG : 0;
		mask = SW_TRIG;
	} else { /* DECON_HW_TRIG */
		val = (trig == DECON_TRIG_UNMASK) ? 0 : HW_TRIG_MASK_DECON;
		mask = HW_TRIG_MASK_DECON;
	}

	decon_write_mask(id, TRIG_CON, val, mask);
}

bool decon_reg_get_trigger_mask(u32 id)
{
	if (decon_read_mask(id, TRIG_CON, HW_TRIG_MASK_DECON))
		return true;
	else
		return false;
}

int decon_reg_wait_update_done_timeout(u32 id, unsigned long timeout_us)
{
	u32 val;
	int ret;

	if (IS_ENABLED(CONFIG_BOARD_EMULATOR))
		timeout_us *= 1000;

	ret = readl_poll_timeout_atomic(
			decon_regs_desc(id)->regs + SHD_REG_UP_REQ, val,
			!val, 10, timeout_us);
	if (ret) {
		cal_log_err(id, "timeout of updating decon registers\n");
		return ret;
	}

	return 0;
}

int decon_reg_wait_idle_status_timeout(u32 id, unsigned long timeout)
{
	u32 val;
	int ret;

	ret = readl_poll_timeout_atomic(
			decon_regs_desc(id)->regs + GLOBAL_CON, val,
			(val & GLOBAL_CON_IDLE_STATUS), 10, timeout);
	if (ret) {
		cal_log_err(id, "wait timeout decon idle status\n");
		return ret;
	}

	return 0;
}

void decon_reg_set_interrupts(u32 id, u32 en)
{
	u32 val, mask;
	struct decon_device *decon = get_decon_drvdata(id);

	decon_reg_clear_int_all(id);

	mask = SRAMC_D_COM_INT_ERROR_MASK;
	if ((decon->irq_sramc_d) >= 0)
		sramc_d_reg_clear_irq(id, mask, 0);
	if ((decon->irq_sramc1_d) >= 0)
		sramc_d_reg_clear_irq(id, mask, 1);

	if (en) {
		val = (INT_EN_FRAME_DONE
			| INT_EN_FRAME_START
			| INT_EN_DQE_DIMMING_END
			| INT_EN_DQE_DIMMING_START
			| INT_EN_EXTRA
			| INT_EN);

		decon_write_mask(id, DECON_INT_EN, val, INT_EN_MASK);
		cal_log_debug(id, "interrupt val = %x\n", val);

		val = (INT_EN_RESOURCE_CONFLICT | INT_EN_TIME_OUT);
		val |= INT_EN_UNDERRUN;
		decon_write(id, DECON_INT_EN_EXTRA, val);
	} else {
		mask = (INT_EN_EXTRA | INT_EN);
		decon_write_mask(id, DECON_INT_EN, 0, mask);
	}
}

/* opt: 1 = print SEL_SRAM */
static void decon_reg_read_resource_status(u32 id, u32 opt)
{
	u32 i;

	cal_log_warn(id, "decon%d RSC_STATUS_0: SEL_CH  = 0x%x\n",
		id, decon_read(id, RSC_STATUS_0));
	cal_log_warn(id, "decon%d RSC_STATUS_1: SEL_CH  = 0x%x\n",
		id, decon_read(id, RSC_STATUS_1));
	cal_log_warn(id, "decon%d RSC_STATUS_2: SEL_WIN = 0x%x\n",
		id, decon_read(id, RSC_STATUS_2));
	cal_log_warn(id, "decon%d RSC_STATUS_3: SEL_WIN = 0x%x\n",
		id, decon_read(id, RSC_STATUS_3));
	cal_log_warn(id, "decon%d RSC_STATUS_4: SEL_DSC = 0x%x\n",
		id, decon_read(id, RSC_STATUS_4));
	cal_log_warn(id, "decon%d RSC_STATUS_5: SEL_DSCC = 0x%x\n",
		id, decon_read(id, RSC_STATUS_5));
	cal_log_warn(id, "decon%d RSC_STATUS_6: SEL_WB/SCALER = 0x%x\n",
		id, decon_read(id, RSC_STATUS_6));

	if (opt) {
		for (i = 0; i < 2; i++) {
			cal_log_warn(id, "decon%d RSC_STATUS_%d = 0x%x\n",
				id, (7 + i),
				decon_read(id, RSC_STATUS_7 + (i * 4)));
		}
	}
}

int decon_reg_get_interrupt_and_clear(u32 id, u32 *ext_irq)
{
	u32 val, val1;
	u32 reg_id;

	reg_id = DECON_INT_PEND;
	val = decon_read(id, reg_id);

	if (val & INT_PEND_FRAME_START)
		decon_write(id, reg_id, INT_PEND_FRAME_START);

	if (val & INT_PEND_FRAME_DONE)
		decon_write(id, reg_id, INT_PEND_FRAME_DONE);

	if (val & INT_PEND_DQE_DIMMING_START)
		decon_write(id, reg_id, INT_PEND_DQE_DIMMING_START);

	if (val & INT_PEND_DQE_DIMMING_END)
		decon_write(id, reg_id, INT_PEND_DQE_DIMMING_END);

	if (val & INT_PEND_EXTRA) {
		decon_write(id, reg_id, INT_PEND_EXTRA);

		reg_id = DECON_INT_PEND_EXTRA;
		val1 = decon_read(id, reg_id);
		*ext_irq = val1;

		if (val1 & INT_PEND_UNDERRUN)
			decon_write(id, reg_id, INT_PEND_UNDERRUN);

		if (val1 & INT_PEND_RESOURCE_CONFLICT) {
			decon_write(id, reg_id, INT_PEND_RESOURCE_CONFLICT);
			decon_reg_read_resource_status(id, 1);
		}

		if (val1 & INT_EN_TIME_OUT)
			decon_write(id, reg_id, INT_EN_TIME_OUT);
	}

	return val;
}

/* id: dsim_id */
void decon_reg_set_start_crc(u32 id, u32 en)
{
	dsimif_write_mask(DSIMIF_CRC_CON(id), en ? ~0 : 0, CRC_START);
}

void decon_reg_get_crc_data(u32 id, u32 crc_data[3])
{
	crc_data[0] = dsimif_read(DSIMIF_CRC_DATA_R(id));
	crc_data[1] = dsimif_read(DSIMIF_CRC_DATA_G(id));
	crc_data[2] = dsimif_read(DSIMIF_CRC_DATA_B(id));
}

void __decon_dump(u32 id, struct decon_regs *regs, bool dsc_en)
{
	int i;
	void __iomem *main_regs = regs->regs;
	void __iomem *win_regs = regs->win_regs;
	void __iomem *sub_regs = regs->sub_regs;
	void __iomem *sub1_regs = regs->sub1_regs;
	void __iomem *wincon_regs = regs->wincon_regs;
	void __iomem *srcd_regs;
	u32 srcd_cnt = MAX_SRAMC_D_REGS;

	/* decon_main */
	cal_log_info(id, "\n=== DECON%d_MAIN SFR DUMP ===\n", id);
	dpu_print_hex_dump(main_regs, main_regs + 0x0000, 0x370);
	dpu_print_hex_dump(main_regs, main_regs + 0xD00, 0x300);
	/* shadow */
	cal_log_info(id, "=== DECON%d_MAIN SHADOW SFR DUMP ===\n", id);
	dpu_print_hex_dump(main_regs, main_regs + SHADOW_OFFSET, 0x2B0);

	/* decon_win & decon_wincon : 16EA */
	for (i = 0; i < MAX_WIN_PER_DECON; i++) {
		if (!(WIN_EN_F(i) & wincon_read(id, DECON_CON_WIN(i))))
			continue;

		cal_log_info(id, "\n=== DECON_WIN%d SFR DUMP ===\n", i);
		dpu_print_hex_dump(win_regs, win_regs + WIN_OFFSET(i), 0x20);
		cal_log_info(id, "=== DECON_WINCON%d SFR DUMP ===\n", i);
		dpu_print_hex_dump(wincon_regs, wincon_regs + WIN_OFFSET(i),
				0x4);

		/* shadow */
		cal_log_info(id, "=== DECON_WIN%d SHADOW SFR DUMP ===\n", i);
		dpu_print_hex_dump(win_regs,
				win_regs + WIN_OFFSET(i) + SHADOW_OFFSET, 0x20);
		cal_log_info(id, "=== DECON_WINCON%d SHADOW SFR DUMP ===\n", i);
		dpu_print_hex_dump(wincon_regs,
				wincon_regs + WIN_OFFSET(i) + SHADOW_OFFSET,
				0x4);
	}

	/* dsimif : 2EA */
	for (i = 0; i < 2; i++) {
		cal_log_info(id, "\n=== DECON_SUB.DSIMIF%d SFR DUMP ===\n", i);
		dpu_print_hex_dump(sub_regs,
				sub_regs + DSIMIF_OFFSET(i), 0x10);
		dpu_print_hex_dump(sub_regs,
				sub_regs + DSIMIF_OFFSET(i) + 0x80, 0x10);
		/* shadow */
		cal_log_info(id, "= DECON_SUB.DSIMIF%d SHADOW SFR DUMP =\n", i);
		dpu_print_hex_dump(sub_regs,
				sub_regs + DSIMIF_OFFSET(i) + SHADOW_OFFSET,
				0x10);
		dpu_print_hex_dump(sub_regs,
				sub_regs + DSIMIF_OFFSET(i) + SHADOW_OFFSET +
				0x80, 0x10);
	}

	/* dpif : 2EA */
	for (i = 0; i < 2; i++) {
		cal_log_info(id, "\n=== DECON_SUB.DPIF%d SFR DUMP ===\n", i);
		dpu_print_hex_dump(sub_regs, sub_regs + DPIF_OFFSET(i), 0x4);
		dpu_print_hex_dump(sub_regs,
				sub_regs + DPIF_OFFSET(i) + 0x80, 0x10);
		/* shadow */
		cal_log_info(id, "= DECON_SUB.DPIF%d SHADOW SFR DUMP =\n", i);
		dpu_print_hex_dump(sub_regs,
				sub_regs + DPIF_OFFSET(i) + SHADOW_OFFSET, 0x4);
		dpu_print_hex_dump(sub_regs,
				sub_regs + DPIF_OFFSET(i) + SHADOW_OFFSET +
				0x80, 0x10);
	}

	/* dsc : 6EA */
	if (dsc_en) {
		for (i = 0; i < 6; i++) {
			cal_log_info(id, "\n= DECON_SUB.DSC%d SFR DUMP =\n", i);
			dpu_print_hex_dump(sub_regs,
					sub_regs + COMP_OFFSET(i), 0x88);
			/* shadow */
			cal_log_info(id, "=== DECON_SUB.DSC%d SHADOW SFR DUMP ===\n",
					i);
			dpu_print_hex_dump(sub_regs,
					sub_regs + COMP_OFFSET(i) +
					SHADOW_OFFSET, 0x88);
		}
	}

	/* scaler */
	cal_log_info(id, "=== DECON%d_MAIN SCALER SFR DUMP ===\n", id);
	if (sub1_regs)
		dpu_print_hex_dump(sub1_regs, sub1_regs + 0x200, 0x200);

	for (i = 0; i < srcd_cnt; i++) {
		cal_log_info(id, "\n=== DPU SRAMC%d SFR DUMP ===\n", i);
		srcd_regs = regs->sramc_d_regs[i];
		dpu_print_hex_dump(srcd_regs, srcd_regs + 0x0000, 0x40);
		/* shadow */
		cal_log_info(id, "=== DPU SRAMC%d SHADOW SFR DUMP ===\n", i);
		dpu_print_hex_dump(srcd_regs,
				srcd_regs + SRAMC_DG_COM_SHD_OFFSET, 0x40);
	}
}

u32 decon_reg_get_update_request(u32 id)
{
	return decon_read(id, SHD_REG_UP_REQ);
}

u32 decon_reg_get_frame_cnt(u32 id)
{
	return decon_read(id, FRAME_COUNT);
}

u32 decon_reg_get_idle_status(u32 id)
{
	u32 val;

	val = decon_read(id, GLOBAL_CON);
	if (val & GLOBAL_CON_IDLE_STATUS)
		return 1;

	return 0;
}

u32 decon_reg_get_run_status(u32 id)
{
	u32 val;

	val = decon_read(id, GLOBAL_CON);
	if (val & GLOBAL_CON_RUN_STATUS)
		return 1;

	return 0;
}

u64 decon_reg_get_rsc_ch(u32 id)
{
	return decon_readq(id, RSC_STATUS_0);
}

u64 decon_reg_get_rsc_win(u32 id)
{
	return decon_readq(id, RSC_STATUS_2);
}

u32 is_decon_using_ch(u64 rsc_ch, u32 ch)
{
	return ((rsc_ch >> (ch * 4)) & 0xF);
}

u32 is_decon_using_win(u64 rsc_win, u32 win)
{
	return ((rsc_win >> (win * 4)) & 0xF);
}

bool decon_reg_check_th_error(u32 id)
{
	bool ret = false;

	if (decon_read_mask(id, DBG_INFO_DSIMIF0_0, TH_ERROR_MASK)) {
		cal_log_info(id, "%s:matched:check 1-line th_error\n", __func__);
		ret = true;
	}

	return ret;
}

/* added from v7.4 */
void decon_reg_set_shd_up_option(u32 id, struct decon_config *config)
{
	/*
	 * When global update request write occurs during frame blank period,
	 * the update is postponed to next frame blank start.
	 */
	decon_write_mask(id, DECON_SHD_UP_OPTION, ~0,
		SHD_UP_OPTION_MASK_FRAME_BLANK_UPDATE);
}

void decon_reg_opmode_switch(u32 id, struct decon_config *config)
{
	decon_reg_set_vmc_mode(id, config->mode.op_mode);
	decon_reg_set_operation_mode(id, config->mode.op_mode);
}

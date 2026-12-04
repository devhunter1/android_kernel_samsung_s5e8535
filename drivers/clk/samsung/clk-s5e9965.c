/*
 * Copyright (c) 2022 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * Common Clock Framework support for S5E9965 SoC.
 */

#include <linux/clk.h>
#include <linux/clkdev.h>
#include <linux/clk-provider.h>
#include <linux/module.h>
#include <linux/of_platform.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/platform_device.h>
#include <soc/samsung/cal-if.h>
#include <dt-bindings/clock/s5e9965.h>

#include <soc/samsung/cmucal/s5e9965/cmucal-vclk.h>
#include <soc/samsung/cmucal/s5e9965/cmucal-node.h>
#include <soc/samsung/cmucal/s5e9965/cmucal-qch.h>
#include <soc/samsung/cmucal/s5e9965/clkout_s5e9965.h>

#include "composite.h"

static struct samsung_clk_provider *s5e9965_clk_provider;
/*
 * list of controller registers to be saved and restored during a
 * suspend/resume cycle.
 */
/* fixed rate clocks generated outside the soc */
static struct samsung_fixed_rate s5e9965_fixed_rate_ext_clks[] = {
	FRATE(OSCCLK1, "fin_pll1", NULL, 0, 76800000),
	FRATE(OSCCLK2, "fin_pll2", NULL, 0, 25600000),
};

static struct init_vclk s5e9965_alive_hwacg_vclks[] = {
	HWACG_VCLK(GATE_MCT_ALIVE_QCH, MCT_ALIVE_QCH, "GATE_MCT_ALIVE_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_alive_vclks[] = {
	VCLK(DOUT_CLKALIVE_CHUBVTS_NOC, ALIVE_DIV_CLKALIVE_CHUBVTS_NOC, "DOUT_CLKALIVE_CHUBVTS_NOC", 0, 0, NULL),
};

static struct init_vclk s5e9965_top_hwacg_vclks[] = {
	HWACG_VCLK(GATE_DFTMUX_CMU_QCH_CIS_CLK0, DFTMUX_CMU_QCH_CIS_CLK0, "GATE_DFTMUX_CMU_QCH_CIS_CLK0", NULL, 0, VCLK_GATE | VCLK_QCH_DIS, NULL),
	HWACG_VCLK(GATE_DFTMUX_CMU_QCH_CIS_CLK1, DFTMUX_CMU_QCH_CIS_CLK1, "GATE_DFTMUX_CMU_QCH_CIS_CLK1", NULL, 0, VCLK_GATE | VCLK_QCH_DIS, NULL),
	HWACG_VCLK(GATE_DFTMUX_CMU_QCH_CIS_CLK2, DFTMUX_CMU_QCH_CIS_CLK2, "GATE_DFTMUX_CMU_QCH_CIS_CLK2", NULL, 0, VCLK_GATE | VCLK_QCH_DIS, NULL),
	HWACG_VCLK(GATE_DFTMUX_CMU_QCH_CIS_CLK3, DFTMUX_CMU_QCH_CIS_CLK3, "GATE_DFTMUX_CMU_QCH_CIS_CLK3", NULL, 0, VCLK_GATE | VCLK_QCH_DIS, NULL),
	HWACG_VCLK(GATE_DFTMUX_CMU_QCH_CIS_CLK4, DFTMUX_CMU_QCH_CIS_CLK4, "GATE_DFTMUX_CMU_QCH_CIS_CLK4", NULL, 0, VCLK_GATE | VCLK_QCH_DIS, NULL),
	HWACG_VCLK(GATE_DFTMUX_CMU_QCH_CIS_CLK5, DFTMUX_CMU_QCH_CIS_CLK5, "GATE_DFTMUX_CMU_QCH_CIS_CLK5", NULL, 0, VCLK_GATE | VCLK_QCH_DIS, NULL),
};

static struct init_vclk s5e9965_top_vclks[] = {
	VCLK(POUT_SHARED3_D1, TOP_PLL_SHARED3_D1, "POUT_SHARED3_D1", 0, 0, NULL),
	VCLK(POUT_SHARED4_D1, TOP_PLL_SHARED4_D1, "POUT_SHARED4_D1", 0, 0, NULL),
	VCLK(DOUT_CLKCMU_UFS_UFS_EMBD, TOP_DIV_CLKCMU_UFS_UFS_EMBD, "DOUT_CLKCMU_UFS_UFS_EMBD", 0, 0, NULL),
	VCLK(DOUT_CLKCMU_HSI0_NOC, TOP_DIV_CLKCMU_UFS_NOC, "DOUT_CLKCMU_HSI0_NOC", 0, 0, NULL),
	VCLK(DOUT_DIV_CLKCMU_CIS_CLK0, TOP_DIV_CLKCMU_CIS_CLK0, "DOUT_DIV_CLKCMU_CIS_CLK0", 0, 0, NULL),
	VCLK(DOUT_DIV_CLKCMU_CIS_CLK1, TOP_DIV_CLKCMU_CIS_CLK1, "DOUT_DIV_CLKCMU_CIS_CLK1", 0, 0, NULL),
	VCLK(DOUT_DIV_CLKCMU_CIS_CLK2, TOP_DIV_CLKCMU_CIS_CLK2, "DOUT_DIV_CLKCMU_CIS_CLK2", 0, 0, NULL),
	VCLK(DOUT_DIV_CLKCMU_CIS_CLK3, TOP_DIV_CLKCMU_CIS_CLK3, "DOUT_DIV_CLKCMU_CIS_CLK3", 0, 0, NULL),
	VCLK(DOUT_DIV_CLKCMU_CIS_CLK4, TOP_DIV_CLKCMU_CIS_CLK4, "DOUT_DIV_CLKCMU_CIS_CLK4", 0, 0, NULL),
	VCLK(DOUT_DIV_CLKCMU_CIS_CLK5, TOP_DIV_CLKCMU_CIS_CLK5, "DOUT_DIV_CLKCMU_CIS_CLK5", 0, 0, NULL),
	VCLK(DOUT_DIV_CLKCMU_AUD_AUDIF0, TOP_DIV_CLKCMU_AUD_AUDIF0, "DOUT_DIV_CLKCMU_AUD_AUDIF0", 0, 0, NULL),
	VCLK(DOUT_DIV_CLKCMU_AUD_AUDIF1, TOP_DIV_CLKCMU_AUD_AUDIF1, "DOUT_DIV_CLKCMU_AUD_AUDIF1", 0, 0, NULL),
	VCLK(DOUT_DIV_CLKCMU_AUD_SPI, TOP_DIV_CLKCMU_AUD_SPI, "DOUT_DIV_CLKCMU_AUD_SPI", 0, 0, NULL),
};

static struct init_vclk s5e9965_ufs_hwacg_vclks[] = {
	HWACG_VCLK(GATE_UFS_EMBD_QCH, UFS_EMBD_QCH, "GATE_UFS_EMBD_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_mif_hwacg_vclks[] = {
	HWACG_VCLK(MUX_MIF_DDRPHY2X, MIF0_CLKMUX_MIF_DDRPHY2X, "MUX_MIF_DDRPHY2X", NULL, 0, 0, NULL),
};

static struct init_vclk s5e9965_peric0_hwacg_vclks[] = {
	HWACG_VCLK(GATE_PERIC0_CMU_PERIC0_QCH, CMU_PERIC0_QCH, "GATE_PERIC0_CMU_PERIC0_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_peric0_vclks[] = {
	VCLK(DOUT_DIV_CLK_PERIC0_USI04, PERIC0_DIV_CLK_PERIC0_USI04, "DOUT_DIV_CLK_PERIC0_USI04", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC0_I2C, PERIC0_DIV_CLK_PERIC0_I2C, "DOUT_DIV_CLK_PERIC0_I2C", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC0_DBG_UART, PERIC0_DIV_CLK_PERIC0_DBG_UART, "DOUT_DIV_CLK_PERIC0_DBG_UART", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC0_USI22_SPI_I2C, PERIC0_DIV_CLK_PERIC0_USI22_SPI_I2C, "DOUT_DIV_CLK_PERIC0_USI22_SPI_I2C", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC0_USI09, PERIC0_DIV_CLK_PERIC0_USI09, "DOUT_DIV_CLK_PERIC0_USI09", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC0_USI10, PERIC0_DIV_CLK_PERIC0_USI10, "DOUT_DIV_CLK_PERIC0_USI10", 0, 0, NULL),
};

static struct init_vclk s5e9965_peric1_hwacg_vclks[] = {
	HWACG_VCLK(GATE_PERIC1_CMU_PERIC1_QCH, CMU_PERIC1_QCH, "GATE_PERIC1_CMU_PERIC1_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_peric1_vclks[] = {
	VCLK(DOUT_DIV_CLK_PERIC1_UART_BT, PERIC1_DIV_CLK_PERIC1_UART_BT, "DOUT_DIV_CLK_PERIC1_UART_BT", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC1_I2C, PERIC1_DIV_CLK_PERIC1_I2C, "DOUT_DIV_CLK_PERIC1_I2C", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC1_USI07, PERIC1_DIV_CLK_PERIC1_USI07, "DOUT_DIV_CLK_PERIC1_USI07", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC1_USI08, PERIC1_DIV_CLK_PERIC1_USI08, "DOUT_DIV_CLK_PERIC1_USI08", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC1_USI07_SPI_I2C, PERIC1_DIV_CLK_PERIC1_USI07_SPI_I2C, "DOUT_DIV_CLK_PERIC1_USI07_SPI_I2C", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC1_USI08_SPI_I2C, PERIC1_DIV_CLK_PERIC1_USI08_SPI_I2C, "DOUT_DIV_CLK_PERIC1_USI08_SPI_I2C", 0, 0, NULL),
};

static struct init_vclk s5e9965_peric2_hwacg_vclks[] = {
	HWACG_VCLK(GATE_PERIC2_CMU_PERIC2_QCH, CMU_PERIC2_QCH, "GATE_PERIC2_CMU_PERIC2_QCH", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_PWM_QCH, PWM_QCH, "GATE_PWM_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_peric2_vclks[] = {
	VCLK(DOUT_DIV_CLK_PERIC2_I2C, PERIC2_DIV_CLK_PERIC2_I2C, "DOUT_DIV_CLK_PERIC2_I2C", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC2_USI00, PERIC2_DIV_CLK_PERIC2_USI00, "DOUT_DIV_CLK_PERIC2_USI00", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC2_USI01, PERIC2_DIV_CLK_PERIC2_USI01, "DOUT_DIV_CLK_PERIC2_USI01", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC2_USI02, PERIC2_DIV_CLK_PERIC2_USI02, "DOUT_DIV_CLK_PERIC2_USI02", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC2_USI03, PERIC2_DIV_CLK_PERIC2_USI03, "DOUT_DIV_CLK_PERIC2_USI03", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC2_USI05, PERIC2_DIV_CLK_PERIC2_USI05, "DOUT_DIV_CLK_PERIC2_USI05", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC2_USI06, PERIC2_DIV_CLK_PERIC2_USI06, "DOUT_DIV_CLK_PERIC2_USI06", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC2_USI11, PERIC2_DIV_CLK_PERIC2_USI11, "DOUT_DIV_CLK_PERIC2_USI11", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC2_USI00_SPI_I2C, PERIC2_DIV_CLK_PERIC2_USI00_SPI_I2C, "DOUT_DIV_CLK_PERIC2_USI00_SPI_I2C", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC2_USI01_SPI_I2C, PERIC2_DIV_CLK_PERIC2_USI01_SPI_I2C, "DOUT_DIV_CLK_PERIC2_USI01_SPI_I2C", 0, 0, NULL),
};

static struct init_vclk s5e9965_peric3_hwacg_vclks[] = {
	HWACG_VCLK(GATE_PERIC3_CMU_PERIC3_QCH, CMU_PERIC3_QCH, "GATE_PERIC3_CMU_PERIC3_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_peric3_vclks[] = {
	VCLK(DOUT_DIV_CLK_PERIC3_I2C, PERIC3_DIV_CLK_PERIC3_I2C, "DOUT_DIV_CLK_PERIC3_I2C", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC3_USI12, PERIC3_DIV_CLK_PERIC3_USI12, "DOUT_DIV_CLK_PERIC3_USI12", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC3_USI13, PERIC3_DIV_CLK_PERIC3_USI13, "DOUT_DIV_CLK_PERIC3_USI13", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC3_USI14, PERIC3_DIV_CLK_PERIC3_USI14, "DOUT_DIV_CLK_PERIC3_USI14", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC3_USI15, PERIC3_DIV_CLK_PERIC3_USI15, "DOUT_DIV_CLK_PERIC3_USI15", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC3_USI16, PERIC3_DIV_CLK_PERIC3_USI16, "DOUT_DIV_CLK_PERIC3_USI16", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC3_USI17, PERIC3_DIV_CLK_PERIC3_USI17, "DOUT_DIV_CLK_PERIC3_USI17", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC3_USI18, PERIC3_DIV_CLK_PERIC3_USI18, "DOUT_DIV_CLK_PERIC3_USI18", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC3_USI12_SPI_I2C, PERIC3_DIV_CLK_PERIC3_USI12_SPI_I2C, "DOUT_DIV_CLK_PERIC3_USI12_SPI_I2C", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_PERIC3_USI13_SPI_I2C, PERIC3_DIV_CLK_PERIC3_USI13_SPI_I2C, "DOUT_DIV_CLK_PERIC3_USI13_SPI_I2C", 0, 0, NULL),
};

static struct init_vclk s5e9965_peris_hwacg_vclks[] = {
	HWACG_VCLK(UMUX_CLKCMU_PERIS_NOC, PERIS_MUX_CLKCMU_PERIS_NOC_USER, "UMUX_CLKCMU_PERIS_NOC", NULL, 0, 0, NULL),
	HWACG_VCLK(GATE_WDT0_QCH, WDT0_QCH, "GATE_WDT0_QCH", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_WDT1_QCH, WDT1_QCH, "GATE_WDT1_QCH", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_PDMA_QCH, PDMA_QCH, "GATE_PDMA_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_aud_hwacg_vclks[] = {
	HWACG_VCLK(UMUX_CLKVTS_AUD_DMIC, AUD_MUX_CLKVTS_AUD_DMIC_USER, "UMUX_CLKVTS_AUD_DMIC", NULL, 0, 0, NULL),
	HWACG_VCLK(GATE_ABOX_QCH_BCLK_DSIF, ABOX_QCH_BCLK_DSIF, "GATE_ABOX_QCH_BCLK_DSIF", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_ABOX_QCH_BCLK0, ABOX_QCH_BCLK0, "GATE_ABOX_QCH_BCLK0", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_ABOX_QCH_BCLK1, ABOX_QCH_BCLK1, "GATE_ABOX_QCH_BCLK1", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_ABOX_QCH_BCLK2, ABOX_QCH_BCLK2, "GATE_ABOX_QCH_BCLK2", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_ABOX_QCH_BCLK3, ABOX_QCH_BCLK3, "GATE_ABOX_QCH_BCLK3", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_ABOX_QCH_BCLK4, ABOX_QCH_BCLK4, "GATE_ABOX_QCH_BCLK4", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_ABOX_QCH_BCLK5, ABOX_QCH_BCLK5, "GATE_ABOX_QCH_BCLK5", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_ABOX_QCH_BCLK6, ABOX_QCH_BCLK6, "GATE_ABOX_QCH_BCLK6", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(UMUX_CLKCMU_AUD_SPI_USER, AUD_MUX_CLKCMU_AUD_SPI_USER, "UMUX_CLKCMU_AUD_SPI_USER", NULL, 0, 0, NULL),
};

static struct init_vclk s5e9965_aud_vclks[] = {
	VCLK(DOUT_DIV_CLK_AUD_DSIF, AUD_DIV_CLK_AUD_DSIF, "DOUT_DIV_CLK_AUD_DSIF", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_AUD_UAIF0, AUD_DIV_CLK_AUD_UAIF0, "DOUT_DIV_CLK_AUD_UAIF0", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_AUD_UAIF1, AUD_DIV_CLK_AUD_UAIF1, "DOUT_DIV_CLK_AUD_UAIF1", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_AUD_UAIF2, AUD_DIV_CLK_AUD_UAIF2, "DOUT_DIV_CLK_AUD_UAIF2", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_AUD_UAIF3, AUD_DIV_CLK_AUD_UAIF3, "DOUT_DIV_CLK_AUD_UAIF3", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_AUD_UAIF4, AUD_DIV_CLK_AUD_UAIF4, "DOUT_DIV_CLK_AUD_UAIF4", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_AUD_UAIF5, AUD_DIV_CLK_AUD_UAIF5, "DOUT_DIV_CLK_AUD_UAIF5", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_AUD_AUDIF, AUD_DIV_CLK_AUD_AUDIF, "DOUT_DIV_CLK_AUD_AUDIF", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_AUD_NOC, AUD_DIV_CLK_AUD_NOC, "DOUT_DIV_CLK_AUD_NOC", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_AUD_CNT, AUD_DIV_CLK_AUD_CNT, "DOUT_DIV_CLK_AUD_CNT", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_AUD_PCMC, AUD_DIV_CLK_AUD_PCMC, "DOUT_DIV_CLK_AUD_PCMC", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_AUD_SERIAL_LIF, AUD_DIV_CLK_AUD_SERIAL_LIF, "DOUT_DIV_CLK_AUD_SERIAL_LIF", 0, 0, NULL),

	VCLK(MOUT_MUX_CLK_AUD_UAIF0, AUD_MUX_CLK_AUD_UAIF0, "MOUT_MUX_CLK_AUD_UAIF0", 0, 0, NULL),
	VCLK(MOUT_MUX_CLK_AUD_UAIF1, AUD_MUX_CLK_AUD_UAIF1, "MOUT_MUX_CLK_AUD_UAIF1", 0, 0, NULL),
	VCLK(MOUT_MUX_CLK_AUD_UAIF2, AUD_MUX_CLK_AUD_UAIF2, "MOUT_MUX_CLK_AUD_UAIF2", 0, 0, NULL),
	VCLK(MOUT_MUX_CLK_AUD_UAIF3, AUD_MUX_CLK_AUD_UAIF3, "MOUT_MUX_CLK_AUD_UAIF3", 0, 0, NULL),
	VCLK(MOUT_MUX_CLK_AUD_UAIF4, AUD_MUX_CLK_AUD_UAIF4, "MOUT_MUX_CLK_AUD_UAIF4", 0, 0, NULL),
	VCLK(MOUT_MUX_CLK_AUD_UAIF5, AUD_MUX_CLK_AUD_UAIF5, "MOUT_MUX_CLK_AUD_UAIF5", 0, 0, NULL),
	VCLK(MOUT_MUX_CLK_AUD_SCLK, AUD_MUX_CLK_AUD_SCLK, "MOUT_MUX_CLK_AUD_SCLK", 0, 0, NULL),
	VCLK(MOUT_MUX_CLK_AUD_SERIAL_LIF, AUD_MUX_CLK_AUD_SERIAL_LIF, "MOUT_MUX_CLK_AUD_SERIAL_LIF", 0, 0, NULL),
	VCLK(MOUT_MUX_CLK_AUD_SPI, AUD_MUX_CLK_AUD_SPI, "MOUT_MUX_CLK_AUD_SPI", 0, 0, NULL),
};

static struct init_vclk s5e9965_audsp_hwacg_vclks[] = {
	HWACG_VCLK(UMUX_CLKAUD_AUDSP_NOC, AUDSP_MUX_CLKAUD_AUDSP_NOC_USER, "UMUX_CLKAUD_AUDSP_NOC", NULL, 0, 0, NULL),
	HWACG_VCLK(MOUT_CLKAUD_AUDSP_NOC, AUDSP_MUX_CLK_AUDSP_NOC, "MOUT_CLKAUD_AUDSP_NOC", NULL, 0, 0, NULL),
	HWACG_VCLK(UMUX_CLKCMU_AUDSP_NOC_USER, AUDSP_MUX_CLKCMU_AUDSP_NOC_USER, "UMUX_CLKCMU_AUDSP_NOC_USER", NULL, 0, 0, NULL),
};

static struct init_vclk s5e9965_audsp_vclks[] = {
	VCLK(DOUT_DIV_CLK_AUDSP_PCLKDBG, AUDSP_DIV_CLK_AUD_PCLKDBG, "DOUT_DIV_CLK_AUDSP_PCLKDBG", 0, 0, NULL),
	VCLK(MOUT_MUX_CLK_AUDSP_NOC, AUDSP_MUX_CLK_AUDSP_NOC, "MOUT_MUX_CLK_AUDSP_NOC", 0, 0, NULL),
	VCLK(DOUT_DIV_CLKAUD_AUDSP_NOC, AUD_DIV_CLKAUD_AUDSP_NOC, "DOUT_DIV_CLKAUD_AUDSP_NOC", 0, 0, NULL),
};

static struct init_vclk s5e9965_byrp_hwacg_vclks[] = {
	HWACG_VCLK(GATE_BYRP_QCH, BYRP_QCH, "GATE_BYRP_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_csis_hwacg_vclks[] = {
	HWACG_VCLK(GATE_MIPI_PHY_LINK_WRAP_QCH_CSIS0, MIPI_PHY_LINK_WRAP_QCH_CSIS0, "GATE_MIPI_PHY_LINK_WRAP_QCH_CSIS0", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_MIPI_PHY_LINK_WRAP_QCH_CSIS1, MIPI_PHY_LINK_WRAP_QCH_CSIS1, "GATE_MIPI_PHY_LINK_WRAP_QCH_CSIS1", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_MIPI_PHY_LINK_WRAP_QCH_CSIS2, MIPI_PHY_LINK_WRAP_QCH_CSIS2, "GATE_MIPI_PHY_LINK_WRAP_QCH_CSIS2", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_MIPI_PHY_LINK_WRAP_QCH_CSIS3, MIPI_PHY_LINK_WRAP_QCH_CSIS3, "GATE_MIPI_PHY_LINK_WRAP_QCH_CSIS3", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_MIPI_PHY_LINK_WRAP_QCH_CSIS4, MIPI_PHY_LINK_WRAP_QCH_CSIS4, "GATE_MIPI_PHY_LINK_WRAP_QCH_CSIS4", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_MIPI_PHY_LINK_WRAP_QCH_CSIS5, MIPI_PHY_LINK_WRAP_QCH_CSIS5, "GATE_MIPI_PHY_LINK_WRAP_QCH_CSIS5", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_MIPI_PHY_LINK_WRAP_QCH_CSIS6, MIPI_PHY_LINK_WRAP_QCH_CSIS6, "GATE_MIPI_PHY_LINK_WRAP_QCH_CSIS6", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_aoccsis_hwacg_vclks[] = {
	HWACG_VCLK(GATE_CSIS_PDP_QCH_DMA, CSIS_PDP_QCH_DMA, "GATE_CSIS_PDP_QCH_DMA", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_CSIS_PDP_QCH_PDP, CSIS_PDP_QCH_PDP, "GATE_CSIS_PDP_QCH_PDP", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_OIS_MCU_TOP_QCH, OIS_MCU_TOP_QCH, "GATE_OIS_MCU_TOP_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_dcpu_hwacg_vclks[] = {
	HWACG_VCLK(GATE_DCPU_QCH, DCPU_QCH, "GATE_DCPU_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_dpub_hwacg_vclks[] = {
	HWACG_VCLK(UMUX_CLKCMU_DPUB_NOC, DPUB_MUX_CLKCMU_DPUB_NOC_USER, "UMUX_CLKCMU_DPUB_NOC", NULL, 0, 0, NULL),
};

static struct init_vclk s5e9965_dpub_vclks[] = {
	VCLK(DOUT_DIV_CLK_DPUB_OSCCLK_DSIM, DPUB_DIV_CLK_DPUB_OSCCLK_DSIM, "DOUT_DIV_CLK_DPUB_OSCCLK_DSIM", 0, 0, NULL),
};

static struct init_vclk s5e9965_g3d_hwacg_vclks[] = {
	HWACG_VCLK(GATE_BG3D_PWRCTL_QCH, BG3D_PWRCTL_QCH, "GATE_BG3D_PWRCTL_QCH", NULL, 0, VCLK_GATE | VCLK_QCH_DIS, NULL),
};

static struct init_vclk s5e9965_hsi0_hwacg_vclks[] = {
	HWACG_VCLK(UMUX_CLKCMU_HSI0_DPGTC, HSI0_MUX_CLKCMU_HSI0_DPGTC_USER, "UMUX_CLKCMU_HSI0_DPGTC", NULL, 0, 0, NULL),
	HWACG_VCLK(UMUX_CLKCMU_HSI0_USB32DRD, HSI0_MUX_CLKCMU_HSI0_USB32DRD_USER, "UMUX_CLKCMU_HSI0_USB32DRD", NULL, 0, 0, NULL),
	HWACG_VCLK(UMUX_CLKCMU_HSI0_NOC, HSI0_MUX_CLKCMU_HSI0_NOC_USER, "UMUX_CLKCMU_HSI0_NOC", NULL, 0, 0, NULL),
	HWACG_VCLK(GATE_USB32DRD_QCH_S_LINK, USB32DRD_QCH_S_LINK, "GATE_USB32DRD_QCH_S_LINK", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_hsi0_vclks[] = {
	VCLK(MOUT_CLK_HSI0_USB32DRD, HSI0_MUX_CLK_HSI0_USB32DRD, "MOUT_CLK_HSI0_USB32DRD", 0, 0, NULL),
	VCLK(MOUT_CLK_HSI0_DPOSC, HSI0_DIV_CLK_HSI0_DPOSC, "MOUT_CLK_HSI0_DPOSC", 0, 0, NULL),
};

static struct init_vclk s5e9965_icpu_hwacg_vclks[] = {
	HWACG_VCLK(GATE_ICPU_QCH_CPU0, ICPU_QCH_CPU0, "GATE_ICPU_QCH_CPU0", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_ICPU_QCH_PERI, ICPU_QCH_PERI, "GATE_ICPU_QCH_PERI", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_lme_hwacg_vclks[] = {
	HWACG_VCLK(GATE_LME_QCH_0, LME_QCH_0, "GATE_LME_QCH_0", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_m2m_hwacg_vclks[] = {
	HWACG_VCLK(UMUX_CLKCMU_M2M_NOC, M2M_MUX_CLKCMU_M2M_NOC_USER, "UMUX_CLKCMU_M2M_NOC", NULL, 0, 0, NULL),
	HWACG_VCLK(GATE_M2M_QCH, M2M_QCH, "GATE_M2M_QCH", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_M2M_FG, FG_QCH, "GATE_FG", NULL, 0, VCLK_GATE, NULL),
	HWACG_VCLK(GATE_M2M_APV, APV_QCH, "GATE_M2M_APV", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_mcsc_hwacg_vclks[] = {
	HWACG_VCLK(GATE_MCSC_QCH, MCSC_QCH, "GATE_MCSC_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_mfc_hwacg_vclks[] = {
	HWACG_VCLK(GATE_MFC_QCH, MFC_QCH, "GATE_MFC", "GATE_MFC_QCH", 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_mfd_hwacg_vclks[] = {
	HWACG_VCLK(GATE_MFD_QCH, MFD_QCH, "GATE_MFD", "GATE_MFD_QCH", 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_mlsc_hwacg_vclks[] = {
	HWACG_VCLK(GATE_MLSC_QCH, MLSC_QCH, "GATE_MLSC_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_msnr_hwacg_vclks[] = {
	HWACG_VCLK(GATE_MSNR_QCH, MSNR_QCH, "GATE_MSNR_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_mtnr_hwacg_vclks[] = {
	HWACG_VCLK(GATE_MTNR_QCH, MTNR_QCH, "GATE_MTNR_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_npe_hwacg_vclks[] = {
	HWACG_VCLK(GATE_NPE_QCH, NPE_QCH, "GATE_NPE_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_vps_hwacg_vclks[] = {
	HWACG_VCLK(GATE_VPS_QCH, CMU_VPS_QCH, "GATE_VPS_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_npucon_hwacg_vclks[] = {
	HWACG_VCLK(UMUX_CLKCMU_NPUCON_NOC, NPUCON_MUX_CLKCMU_NPUCON_NOC_USER, "UMUX_CLKCMU_NPUCON_NOC", NULL, 0, 0, NULL),
	HWACG_VCLK(GATE_IP_NPUCON_QCH, IP_NPUCON_QCH, "GATE_IP_NPUCON_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_rgbp_hwacg_vclks[] = {
	HWACG_VCLK(GATE_RGBP_QCH, RGBP_QCH, "GATE_RGBP_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_vts_hwacg_vclks[] = {
	HWACG_VCLK(UMUX_CLKCMU_VTS_DMIC_USER, VTS_MUX_CLKCMU_VTS_DMIC_USER, "UMUX_CLKCMU_VTS_DMIC_USER", NULL, 0, 0, NULL),
	HWACG_VCLK(MOUT_CLK_VTS_DMIC, VTS_MUX_CLK_VTS_DMIC, "MOUT_CLK_VTS_DMIC", NULL, 0, 0, NULL),
	HWACG_VCLK(MOUT_CLKALIVE_VTS_NOC_USER, VTS_MUX_CLKCHUBVTS_VTS_NOC_USER, "MOUT_CLKALIVE_VTS_NOC_USER", NULL, 0, 0, NULL),
	HWACG_VCLK(MOUT_CLKALIVE_VTS_RCO_USER, VTS_MUX_CLKCHUBVTS_VTS_RCO_USER, "MOUT_CLKALIVE_VTS_RCO_USER", NULL, 0, 0, NULL),
};

static struct init_vclk s5e9965_vts_vclks[] = {
	VCLK(DOUT_DIV_CLK_VTS_DMIC_IF, VTS_DIV_CLK_VTS_DMIC_IF, "DOUT_DIV_CLK_VTS_DMIC_IF", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_VTS_DMIC_IF_DIV2, VTS_DIV_CLK_VTS_DMIC_IF_DIV2, "DOUT_DIV_CLK_VTS_DMIC_IF_DIV2", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_VTS_SERIAL_LIF, VTS_DIV_CLK_VTS_SERIAL_LIF, "DOUT_DIV_CLK_VTS_SERIAL_LIF", 0, 0, NULL),
	VCLK(DOUT_DIV_CLK_VTS_CPU, VTS_DIV_CLK_VTS_CPU, "DOUT_DIV_CLK_VTS_CPU", 0, 0, NULL),
	VCLK(DOUT_DIV_CLKVTS_AUD_DMIC, VTS_DIV_CLK_VTS_AUD_DMIC, "DOUT_DIV_CLKVTS_AUD_DMIC", 0, 0, NULL),
};

static struct init_vclk s5e9965_yuvp_hwacg_vclks[] = {
	HWACG_VCLK(GATE_YUVP_QCH, YUVP_QCH, "GATE_YUVP_QCH", NULL, 0, VCLK_GATE, NULL),
};

static struct init_vclk s5e9965_cpucl0_glb_vclks[] = {
	VCLK(MOUT_CLKCMU_CPUCL0_DBG_NOC_USER, CPUCL0_GLB_MUX_CLKCMU_CPUCL0_GLB_DBG_NOC_USER, "MOUT_CLKCMU_CPUCL0_DBG_NOC_USER", 0, 0, NULL),
};

static struct init_vclk s5e9965_clkout_vclks[] = {
	VCLK(OSC_AUD, VCLK_CLKOUT0, "OSC_AUD", 0, 0, NULL),
};

static struct of_device_id ext_clk_match[] = {
	{.compatible = "samsung,s5e9965-oscclk", .data = (void *)0},
	{},
};

void s5e9965_vclk_init(void)
{
	/* Common clock init */
}

static int s5e9965_clock_probe(struct platform_device *pdev)
{
	struct device_node *np = pdev->dev.of_node;
	void __iomem *reg_base;

	pr_info("S5E9965: Clock setup start\n");
	if (np) {
		reg_base = of_iomap(np, 0);
		if (!reg_base) {
			pr_info("%s: failed to map registers\n", __func__);
			return -EFAULT;
		}
	} else {
		pr_info("%s: unable to determine soc\n", __func__);
		return -ESRCH;
	}

	s5e9965_clk_provider = samsung_clk_init(np, reg_base, CLK_NR_CLKS);
	if (!s5e9965_clk_provider) {
		pr_info("%s: unable to allocate context.\n", __func__);
		return -EFAULT;
	}

	samsung_register_of_fixed_ext(s5e9965_clk_provider, s5e9965_fixed_rate_ext_clks,
					  ARRAY_SIZE(s5e9965_fixed_rate_ext_clks),
					  ext_clk_match);

	/* register HWACG vclk */
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_alive_hwacg_vclks, ARRAY_SIZE(s5e9965_alive_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_top_hwacg_vclks, ARRAY_SIZE(s5e9965_top_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_ufs_hwacg_vclks, ARRAY_SIZE(s5e9965_ufs_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_mif_hwacg_vclks, ARRAY_SIZE(s5e9965_mif_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_peric0_hwacg_vclks, ARRAY_SIZE(s5e9965_peric0_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_peric1_hwacg_vclks, ARRAY_SIZE(s5e9965_peric1_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_peric2_hwacg_vclks, ARRAY_SIZE(s5e9965_peric2_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_peric3_hwacg_vclks, ARRAY_SIZE(s5e9965_peric3_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_peris_hwacg_vclks, ARRAY_SIZE(s5e9965_peris_hwacg_vclks));

	set_clk_exynos_skip_hw(true);

	/* register special vclk */
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_alive_vclks, ARRAY_SIZE(s5e9965_alive_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_top_vclks, ARRAY_SIZE(s5e9965_top_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_peric0_vclks, ARRAY_SIZE(s5e9965_peric0_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_peric1_vclks, ARRAY_SIZE(s5e9965_peric1_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_peric2_vclks, ARRAY_SIZE(s5e9965_peric2_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_peric3_vclks, ARRAY_SIZE(s5e9965_peric3_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_clkout_vclks, ARRAY_SIZE(s5e9965_clkout_vclks));

	samsung_register_vclk(s5e9965_clk_provider, s5e9965_aud_hwacg_vclks, ARRAY_SIZE(s5e9965_aud_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_audsp_hwacg_vclks, ARRAY_SIZE(s5e9965_audsp_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_byrp_hwacg_vclks, ARRAY_SIZE(s5e9965_byrp_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_csis_hwacg_vclks, ARRAY_SIZE(s5e9965_csis_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_aoccsis_hwacg_vclks, ARRAY_SIZE(s5e9965_aoccsis_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_dcpu_hwacg_vclks, ARRAY_SIZE(s5e9965_dcpu_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_dpub_hwacg_vclks, ARRAY_SIZE(s5e9965_dpub_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_g3d_hwacg_vclks, ARRAY_SIZE(s5e9965_g3d_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_hsi0_hwacg_vclks, ARRAY_SIZE(s5e9965_hsi0_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_icpu_hwacg_vclks, ARRAY_SIZE(s5e9965_icpu_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_lme_hwacg_vclks, ARRAY_SIZE(s5e9965_lme_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_m2m_hwacg_vclks, ARRAY_SIZE(s5e9965_m2m_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_mcsc_hwacg_vclks, ARRAY_SIZE(s5e9965_mcsc_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_mfc_hwacg_vclks, ARRAY_SIZE(s5e9965_mfc_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_mfd_hwacg_vclks, ARRAY_SIZE(s5e9965_mfd_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_mlsc_hwacg_vclks, ARRAY_SIZE(s5e9965_mlsc_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_msnr_hwacg_vclks, ARRAY_SIZE(s5e9965_msnr_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_mtnr_hwacg_vclks, ARRAY_SIZE(s5e9965_mtnr_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_npe_hwacg_vclks, ARRAY_SIZE(s5e9965_npe_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_vps_hwacg_vclks, ARRAY_SIZE(s5e9965_vps_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_npucon_hwacg_vclks, ARRAY_SIZE(s5e9965_npucon_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_rgbp_hwacg_vclks, ARRAY_SIZE(s5e9965_rgbp_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_vts_hwacg_vclks, ARRAY_SIZE(s5e9965_vts_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_yuvp_hwacg_vclks, ARRAY_SIZE(s5e9965_yuvp_hwacg_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_cpucl0_glb_vclks, ARRAY_SIZE(s5e9965_cpucl0_glb_vclks));

	samsung_register_vclk(s5e9965_clk_provider, s5e9965_aud_vclks, ARRAY_SIZE(s5e9965_aud_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_audsp_vclks, ARRAY_SIZE(s5e9965_audsp_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_dpub_vclks, ARRAY_SIZE(s5e9965_dpub_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_hsi0_vclks, ARRAY_SIZE(s5e9965_hsi0_vclks));
	samsung_register_vclk(s5e9965_clk_provider, s5e9965_vts_vclks, ARRAY_SIZE(s5e9965_vts_vclks));
	set_clk_exynos_skip_hw(false);

	clk_register_fixed_factor(NULL, "pwm-clock", "fin_pll", CLK_SET_RATE_PARENT, 1, 1);

	samsung_clk_of_add_provider(np, s5e9965_clk_provider);

	s5e9965_vclk_init();

	pr_info("S5E9965: Clock setup completed\n");
	return 0;
}

static const struct of_device_id of_exynos_clock_match[] = {
	{ .compatible = "samsung,s5e9965-clock", },
	{ },
};
MODULE_DEVICE_TABLE(of, of_exynos_clock_match);

static const struct platform_device_id exynos_clock_ids[] = {
	{ "s5e9965-clock", },
	{ }
};

static struct platform_driver s5e9965_clock_driver = {
	.driver = {
		.name = "s5e9965_clock",
		.of_match_table = of_exynos_clock_match,
	},
	.probe		= s5e9965_clock_probe,
	.id_table	= exynos_clock_ids,
};

static int s5e9965_clock_init(void)
{
	return platform_driver_register(&s5e9965_clock_driver);
}
arch_initcall(s5e9965_clock_init);

static void s5e9965_clock_exit(void)
{
	return platform_driver_unregister(&s5e9965_clock_driver);
}
module_exit(s5e9965_clock_exit);

MODULE_LICENSE("GPL");

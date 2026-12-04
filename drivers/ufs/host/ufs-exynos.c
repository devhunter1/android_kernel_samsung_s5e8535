/*
 * UFS Host Controller driver for Exynos specific extensions
 *
 * Copyright (C) 2013-2014 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/suspend.h>
#include <ufs/ufshci.h>
#include <ufs/unipro.h>
#include "ufshcd-pltfrm.h"
#include <ufs/ufs_quirks.h>
#include "ufs-exynos.h"
#include "ufs-exynos-dbg.h"
#include <linux/mfd/syscon.h>
#include <linux/regmap.h>
#include <linux/spinlock.h>
#include <linux/bitfield.h>
#include <linux/pinctrl/consumer.h>
#include <soc/samsung/exynos/exynos-soc.h>
#include <trace/hooks/ufshcd.h>
#include <soc/samsung/exynos-pmu-if.h>
#include <soc/samsung/exynos-cpupm.h>
#include <soc/samsung/exynos-smc.h>

#include <trace/events/ufs_exynos_perf.h>

#ifndef CONFIG_SCSI_UFS_EXYNOS_BLOCK_WDT_RST
#include <soc/samsung/exynos/debug-snapshot.h>
#endif
#include <soc/samsung/exynos/exynos-itmon.h>

#undef RELEASE
#include <soc/samsung/exynos-devfreq.h>

#include <scsi/scsi_cmnd.h>

/* Performance */
#include "ufs-exynos-perf.h"

#if IS_ENABLED(CONFIG_SEC_UFS_FEATURE)
#include <ufs-sec-feature.h>
#endif

#define LDO_DISCHARGE_GUARANTEE	15
#define IS_C_STATE_ON(h) ((h)->c_state == C_ON)
#define PRINT_STATES(h)							\
	dev_err((h)->dev, "%s: prev h_state %d, cur c_state %d\n",	\
				__func__, (h)->h_state, (h)->c_state);

#define MCQ_QCFGPTR_MASK	GENMASK(7, 0)
#define MCQ_QCFGPTR_UNIT	0x200
#define MCQ_SQATTR_OFFSET(c) \
	((((c) >> 16) & MCQ_QCFGPTR_MASK) * MCQ_QCFGPTR_UNIT)
#define MCQ_QCFG_SIZE	0x40
#define STD_MCQ_OFFSET			0x400

#define MCQ_CFG_MAC_MASK	GENMASK(16, 8)
#define MCQ_ENTRY_SIZE_IN_DWORD	8
#define QUEUE_EN_OFFSET 31
#define QUEUE_ID_OFFSET 16

#define DEVFREQ_INT	1

static struct exynos_ufs *ufs_host_backup;

typedef enum {
	UFS_S_MON_LV1 = (1 << 0),
	UFS_S_MON_LV2 = (1 << 1),
} exynos_ufs_mon;

static bool is_smdk;
module_param(is_smdk, bool, 0);
MODULE_PARM_DESC(is_smdk, "To distinguish whether this board is smdk or erd");

/* Functions to map registers or to something by other modules */
static void ufs_udelay(u32 n)
{
	udelay(n);
}

static inline void ufs_map_vs_regions(struct exynos_ufs *ufs)
{
	ufs->handle.ufsp = ufs->reg_ufsp;
	ufs->handle.unipro = ufs->reg_unipro;
	ufs->handle.pma = ufs->reg_phy;
	ufs->handle.cport = ufs->reg_cport;
	ufs->handle.pcs = ufs->reg_pcs;
	ufs->handle.udelay = ufs_udelay;
}

static inline void ufs_map_vs_mcq(struct exynos_ufs *ufs)
{
	struct ufs_hba *hba = ufs->hba;

	ufs->handle.mcq = hba->res[RES_MCQ].base;
	ufs->handle.sqcq = hba->res[RES_MCQ_SQD].base;
}

/* Helper for UFS CAL interface */
int ufs_call_cal(struct exynos_ufs *ufs, void *func)
{
	struct ufs_cal_param *p = &ufs->cal_param;
	int ret;
	cal_if_func fn;

	fn = (cal_if_func)func;
	ret = fn(p);
	if (ret) {
		dev_err(ufs->dev, "%s: %d\n", __func__, ret);
		ret = -EPERM;
	}

	return ret;

}

static inline void __pm_qos_ctrl(struct exynos_ufs *ufs, bool op)
{
	struct uic_pwr_mode *pmd = &ufs->device_pmd_parm;
	s32 int_value = ufs->pm_qos_int_value[pmd->gear];
	s32 val = (op) ? int_value : 0;
	struct ufs_vs_handle *handle = &ufs->handle;
	struct ufs_hba *hba = ufs->hba;
	u32 reg;

	if (!hba)
		return;

	if (!op && !hba->pm_op_in_progress && ufs->ah8_ahit) {
		reg = hci_readl(handle, HCI_AH8_STATE);

		if (reg & ~HCI_AH8_HIBERNATION_STATE) {
			pr_err("%s: skip the release minlock!!\n", __func__);
			return;
		}
	}

	exynos_pm_qos_update_request(&ufs->pm_qos_int, val);
}

static inline void __sicd_ctrl(struct exynos_ufs *ufs, bool op)
{
	/*
	 * 0 : block to enter system idle state
	 * 1 : allow to use system idle state
	 */
	exynos_update_ip_idle_status(ufs->idle_ip_index, (op) ? 0 : 1);
}

static void exynos_ufs_update_active_lanes(struct exynos_ufs *ufs)
{
	struct ufs_cal_param *p = &ufs->cal_param;
	struct ufs_vs_handle *handle = &ufs->handle;
	u32 active_tx_lane = 0;
	u32 active_rx_lane = 0;

	active_tx_lane = unipro_readl(handle, UNIP_PA_ACTIVETXDATALENS);
	active_rx_lane = unipro_readl(handle, UNIP_PA_ACTIVERXDATALENS);

	/*
	 * Exynos driver doesn't consider asymmetric lanes, e.g. rx=2, tx=1
	 * so, for the cases, panic occurs to detect when you face new hardware
	 */
	if (active_rx_lane != active_tx_lane)
		goto out;

	if (active_rx_lane == 0 || active_tx_lane == 0)
		goto out;

	p->active_rx_lane = active_rx_lane;
	p->active_tx_lane = active_tx_lane;

	dev_info(ufs->dev,
		"PA_ActiveTxDataLanes(%d), PA_ActiveRxDataLanes(%d)\n",
		active_tx_lane, active_rx_lane);

	return;
out:
	dev_err(ufs->dev, "%s: invalid active lanes. rx=%d, tx=%d\n", __func__,
		active_rx_lane, active_tx_lane);
	WARN_ON(1);

	return;
}

static void exynos_ufs_update_max_gear(struct exynos_ufs *ufs)
{
	struct uic_pwr_mode *pmd = &ufs->hci_pmd_parm;
	struct ufs_cal_param *p = &ufs->cal_param;
	struct ufs_vs_handle *handle = &ufs->handle;
	u32 max_rx_hs_gear = 0;

	max_rx_hs_gear = unipro_readl(handle, UNIP_PA_MAXRXHSGEAR);

	p->max_gear = min_t(u8, max_rx_hs_gear, pmd->gear);
	pmd->gear = p->max_gear;

	dev_info(ufs->dev, "max_gear(%d), PA_MaxRxHSGear(%d)\n",
			p->max_gear, max_rx_hs_gear);

	/* set for sysfs */
	ufs->params[UFS_S_PARAM_EOM_SZ] =
			EOM_PH_SEL_MAX * EOM_DEF_VREF_MAX *
			ufs_s_eom_repeat[ufs->cal_param.max_gear];
}

static inline void exynos_ufs_ctrl_phy_pwr(struct exynos_ufs *ufs, bool en)
{
	struct ext_cxt *cxt = &ufs->cxt_phy_iso;

	exynos_pmu_update(cxt->offset, cxt->mask, (en ? 1 : 0) ? cxt->val : 0);
}

static inline void __thaw_cport_logger(struct ufs_vs_handle *handle)
{
	hci_writel(handle, CPORT_LOG_TYPE, HCI_PH_CPORT_LOG_CFG);
	hci_writel(handle, CPORT_LOG_EN, HCI_PH_CPORT_LOG_CTRL);
}

static inline void __freeze_cport_logger(struct ufs_vs_handle *handle)
{
	hci_writel(handle, ~CPORT_LOG_EN, HCI_PH_CPORT_LOG_CTRL);
}

int exynos_ufs_check_ah8_fsm_state(struct ufs_hba *hba, u32 state)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	int retry = 50;
	u32 reg;

	if (ufs->ah8_ahit == 0)
		return 0;

	while (retry--) {
		reg = hci_readl(handle, HCI_AH8_STATE);

		if (reg & HCI_AH8_STATE_ERROR)
			goto out;

		if (reg & state)
			break;

		usleep_range(1000, 1100);
	}

	if (!retry)
		goto out;

	return 0;
out:
	dev_err(hba->dev,
			"%s: Error ah8 state: req_state: %08X, reg_val: %08X\n",
			__func__, state, reg);

	return -EINVAL;
}

/*
 * Exynos debugging main function
 */
static void exynos_ufs_dump_debug_info(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	bool __maybe_unused ret = false;

	/* start cs, not permit overlapped dump */
	if (test_and_set_bit(EXYNOS_UFS_BIT_DBG_DUMP, &ufs->flag))
		goto out;

	pr_info("%s: ah8_enter count: %d, ah8_exit count: %d\n", __func__,
			ufs->hibern8_enter_cnt, ufs->hibern8_exit_cnt);

	pr_info("%s: current INT level: %lukhz\n", __func__,
			exynos_devfreq_get_domain_freq(DEVFREQ_INT));

	/* freeze cport logger */
	__freeze_cport_logger(handle);

	exynos_ufs_dump_info(hba, handle, ufs->dev);
	if (!ufs->skip_detect)
		ret = exynos_ufs_check_error(handle);

	/* thaw cport logger */
	__thaw_cport_logger(handle);

	/* finish cs */
	clear_bit(EXYNOS_UFS_BIT_DBG_DUMP, &ufs->flag);

out:
	ufs->need_dump = false;
	ufs->saved_uic_error = 0;

#if !IS_ENABLED(CONFIG_SAMSUNG_PRODUCT_SHIP)
#ifndef CONFIG_SCSI_UFS_EXYNOS_BLOCK_WDT_RST
	if (ret || (hba->saved_err & SYSTEM_BUS_FATAL_ERROR))
		dbg_snapshot_expire_watchdog_with_msg("SBFE");
#endif
#endif
	return;
}

inline void exynos_ufs_ctrl_auto_hci_clk(struct exynos_ufs *ufs, bool en)
{
	struct ufs_vs_handle *handle = &ufs->handle;
	u32 reg = 0;

	reg = hci_readl(handle, HCI_FORCE_HCS);

	if (en)
		reg |= HCI_CORECLK_STOP_EN;
	else
		reg &= ~HCI_CORECLK_STOP_EN;

	hci_writel(handle, reg, HCI_FORCE_HCS);
}

static inline void exynos_ufs_ctrl_clk(struct exynos_ufs *ufs, bool en)
{
	struct ufs_vs_handle *handle = &ufs->handle;
	u32 reg = 0;

	reg = hci_readl(handle, HCI_FORCE_HCS);

	if (en)
		reg |= CLK_STOP_CTRL_EN_ALL;
	else
		reg &= ~CLK_STOP_CTRL_EN_ALL;

	/*
	 * bypass internal gate for unipro clock.
	 * we assume hwacg is enabled
	 */
	reg &= ~(UNIPRO_MCLK_STOP_EN | UNIPRO_PCLK_STOP_EN);

	hci_writel(handle, reg, HCI_FORCE_HCS);
}

static inline void exynos_ufs_gate_clk(struct exynos_ufs *ufs, bool en)
{
	struct ufs_vs_handle *handle = &ufs->handle;
	u32 reg = 0;

	reg = hci_readl(handle, HCI_CLKSTOP_CTRL);

	if (en)
		reg |= CLK_STOP_ALL;
	else
		reg &= ~CLK_STOP_ALL;

	hci_writel(handle, reg, HCI_CLKSTOP_CTRL);
}

static void __exynos_ufs_gate_clk(struct ufs_cal_param *p)
{
	struct exynos_ufs *ufs = container_of(p, struct exynos_ufs, cal_param);
	struct ufs_vs_handle *handle = &ufs->handle;
	u32 reg = 0;

	switch (p->save_and_restore_mode) {
	case SAVE_MODE:
		exynos_ufs_gate_clk(ufs, 1);

		reg = hci_readl(handle, HCI_FORCE_HCS);
		reg &= ~MPHY_APBCLK_STOP_EN;
		hci_writel(handle, reg, HCI_FORCE_HCS);
		break;

	case RESTORE_MODE:
		exynos_ufs_ctrl_clk(ufs, 1);
		exynos_ufs_gate_clk(ufs, 0);
		break;

	default:
		break;
	}
}

static void exynos_ufs_set_unipro_mclk(struct exynos_ufs *ufs)
{
	struct uic_pwr_mode *pmd = &ufs->hci_pmd_parm;
	int ret;
	unsigned long val;

	val = clk_get_rate(ufs->clk_unipro);

	if (!val && !ufs->mclk_rate) {
		pr_info("%s: set mclk directly for zebu\n", __func__);
		ufs->mclk_rate = ufs->mclk_gear5;
		goto out;
	}

	if (val != ufs->mclk_rate) {
		ret = clk_set_rate(ufs->clk_unipro, ufs->mclk_rate);
		dev_info(ufs->dev, "previous mclk: %lu\n", val);
	}

	if (pmd->gear > UFS_HS_G4) {
		ret = clk_set_rate(ufs->clk_unipro, ufs->mclk_gear5);
		ufs->mclk_rate = (u32)clk_get_rate(ufs->clk_unipro);
	}

out:
	dev_info(ufs->dev, "mclk: %lu\n", ufs->mclk_rate);
}

static void exynos_ufs_set_internal_timer(struct exynos_ufs *ufs)
{
	struct ufs_vs_handle *handle = &ufs->handle;
	u32 reg;

	/* IA_TICK_SEL : 1(1us_TO_CNT_VAL) */
	reg = hci_readl(handle, HCI_UFSHCI_V2P1_CTRL);
	reg |= IA_TICK_SEL;
	hci_writel(handle, reg, HCI_UFSHCI_V2P1_CTRL);
}

static void exynos_ufs_init_pmc_req(struct ufs_hba *hba,
		struct ufs_pa_layer_attr *pwr_max,
		struct ufs_pa_layer_attr *pwr_req)
{

	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct uic_pwr_mode *hci_pmd = &ufs->hci_pmd_parm;
	struct uic_pwr_mode *device_pmd = &ufs->device_pmd_parm;

	/*
	 * Exynos driver doesn't consider asymmetric lanes, e.g. rx=2, tx=1
	 * so, for the cases, panic occurs to detect when you face new hardware.
	 * pwr_max comes from core driver, i.e. ufshcd. That keeps the number
	 * of connected lanes.
	 */
	if (pwr_max->lane_rx != pwr_max->lane_tx) {
		dev_err(hba->dev, "%s: invalid connected lanes. rx=%d, tx=%d\n",
			__func__, pwr_max->lane_rx, pwr_max->lane_tx);
		WARN_ON(1);
	}

	/* gear change parameters to core driver */
	if (device_pmd->gear) {
		pwr_req->gear_rx = pwr_req->gear_tx = device_pmd->gear;
	} else {
		pwr_req->gear_rx
			= device_pmd->gear= min_t(u8, pwr_max->gear_rx, hci_pmd->gear);
		pwr_req->gear_tx
			= device_pmd->gear = min_t(u8, pwr_max->gear_tx, hci_pmd->gear);
	}

	pwr_req->lane_rx
		= device_pmd->lane = min_t(u8, pwr_max->lane_rx, hci_pmd->lane);
	pwr_req->lane_tx
		= device_pmd->lane = min_t(u8, pwr_max->lane_tx, hci_pmd->lane);
	pwr_req->pwr_rx = device_pmd->mode = hci_pmd->mode;
	pwr_req->pwr_tx = device_pmd->mode = hci_pmd->mode;
	pwr_req->hs_rate = device_pmd->hs_series = hci_pmd->hs_series;
}

static void exynos_ufs_dev_hw_reset(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;

	/* bit[1] for resetn */
	hci_writel(handle, 0 << 0, HCI_GPIO_OUT);
	udelay(5);
	hci_writel(handle, 1 << 0, HCI_GPIO_OUT);
}

static void exynos_ufs_ah8_run_by_sw(struct exynos_ufs *ufs, bool en)
{
	struct ufs_vs_handle *handle = &ufs->handle;
	u32 reg;

	if (!ufs->ah8_by_h8)
		return;

	reg = hci_readl(handle, HCI_UFSHCI_V2P1_CTRL);

	if (en)
		reg |= AH8_RUN_BY_SW_H8;
	else
		reg &= ~AH8_RUN_BY_SW_H8;

	hci_writel(handle, reg, HCI_UFSHCI_V2P1_CTRL);
}

static void exynos_ufs_config_host(struct exynos_ufs *ufs)
{
	struct ufs_vs_handle *handle = &ufs->handle;
	struct ufs_hba *hba = ufs->hba;
	u32 reg = 0;

	/* internal clock control */
	exynos_ufs_ctrl_auto_hci_clk(ufs, false);
	exynos_ufs_set_unipro_mclk(ufs);

	/* period for interrupt aggregation */
	exynos_ufs_set_internal_timer(ufs);

	/* misc HCI configurations */
	hci_writel(handle, 0xA, HCI_DATA_REORDER);

	/*
	 * Disable PRDT_PREFETCH with MCQ
	 */
	if (!hba->mcq_sup)
		reg = PRDT_PREFECT_EN;
	reg |= PRDT_SET_SIZE(12);
	hci_writel(handle, reg,	HCI_TXPRDT_ENTRY_SIZE);
	hci_writel(handle, PRDT_SET_SIZE(12), HCI_RXPRDT_ENTRY_SIZE);

	/* I_T_L_Q isn't used at the beginning */
	ufs->nexus = 0;
	hci_writel(handle, ufs->nexus, HCI_UTRL_NEXUS_TYPE);
	hci_writel(handle, 0xFFFFFFFF, HCI_UTMRL_NEXUS_TYPE);

	reg = hci_readl(handle, HCI_AXIDMA_RWDATA_BURST_LEN) &
					~BURST_LEN(0);
	hci_writel(handle, WLU_EN | BURST_LEN(3),
					HCI_AXIDMA_RWDATA_BURST_LEN);

	reg = hci_readl(handle, HCI_CLKMODE);
	reg |= (REF_CLK_MODE | PMA_CLKDIV_VAL);
	hci_writel(handle, reg, HCI_CLKMODE);

	reg = hci_readl(handle, HCI_UFSHCI_V2P1_CTRL);
	/* complete after ind signal from UniPro */
	reg |= (UIC_CMD_COMPLETE_SEL | UIC_PMC_BUSY_EN);
	hci_writel(handle, reg, HCI_UFSHCI_V2P1_CTRL);

	/* support SW_H8 cmd during enable AH8 */
	exynos_ufs_ah8_run_by_sw(ufs, true);

	/* enable AXIDMA_FSM_TIMER for detecting bus error */
	reg = AXIDMA_FSM_TIMER(AXIDMA_FSM_TIMER_VALUE);
	reg |= AXIDMA_FSM_TIMER_ENABLE;
	hci_writel(handle, reg, HCI_AXIDMA_FSM_TIMER);

	/*
	 * enable HWACG control
	 *
	 * default value 1->0 from KC.
	 * always "0"(controlled by UFS_ACG_DISABLE)
	 * but this makes sure zero value.
	 */
	reg = hci_readl(handle, HCI_UFS_ACG_DISABLE);
	hci_writel(handle, reg & (~HCI_UFS_ACG_DISABLE_EN),
			HCI_UFS_ACG_DISABLE);
}

static int exynos_ufs_config_externals(struct exynos_ufs *ufs)
{
	struct ext_cxt *cxt;
	int ret = 0;

	/* PHY isolation bypass */
	exynos_ufs_ctrl_phy_pwr(ufs, true);

	/* enable PAD retention */
	if (ufs->always_on) {
		u32 reg;

		cxt = &ufs->cxt_pad_ret;
		exynos_pmu_read(cxt->offset, &reg);
		reg |= cxt->mask;
		exynos_pmu_write(cxt->offset, reg);
	}

	/* dma-cogerent */
	if (ufs->is_dma_coherent == 0)
		goto out;

	if (IS_ERR_OR_NULL(ufs->regmap_sys)) {
		dev_err(ufs->dev, "Fail to access regmap\n");
		goto out;
	}

	cxt = &ufs->cxt_iocc;
	regmap_update_bits(ufs->regmap_sys, cxt->offset, cxt->mask, cxt->val);

out:
	return ret;
}

static int exynos_ufs_get_clks(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct list_head *head = &hba->clk_list_head;
	struct ufs_clk_info *clki;

	if (list_empty(head))
		goto out;

	list_for_each_entry(clki, head, list) {
		/*
		 * get clock with an order listed in device tree
		 *
		 * hci, unipro
		 */
		if (IS_ERR(clki->clk))
			goto out;

		if (!strcmp(clki->name, "GATE_UFS_EMBD")) {
			ufs->clk_hci = clki->clk;
		} else if (!strcmp(clki->name, "UFS_EMBD")) {
			ufs->clk_unipro = clki->clk;
			ufs->mclk_rate = (u32)clk_get_rate(ufs->clk_unipro);
		}
	}
out:
	if (!ufs->clk_hci || !ufs->clk_unipro)
		return -EINVAL;

	return 0;
}

static void exynos_ufs_set_features(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);

	/* caps */
	hba->caps = UFSHCD_CAP_WB_EN | UFSHCD_CAP_CLK_GATING;
	if (ufs->ah8_ahit == 0)
		hba->caps |= UFSHCD_CAP_HIBERN8_WITH_CLK_GATING;

	/* quirks of common driver */
	hba->quirks = UFSHCI_QUIRK_SKIP_RESET_INTR_AGGR |
			UFSHCI_QUIRK_SKIP_MANUAL_WB_FLUSH_CTRL |
			UFSHCD_QUIRK_SKIP_DEF_UNIPRO_TIMEOUT_SETTING;

	if (ufs->mcq_not_supported == 1)
		hba->quirks |= UFSHCD_QUIRK_BROKEN_UFS_HCI_VERSION;
	if (ufs->lsdb_supported == 1)
		hba->quirks |= UFSHCD_QUIRK_BROKEN_LSDBS_CAP;
}

/*
 * Exynos-specific callback functions
 */
static int exynos_ufs_init(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	int ret;

	/* refer to hba */
	ufs->hba = hba;

	/* configure externals */
	ret = exynos_ufs_config_externals(ufs);
	if (ret)
		return ret;

	/* to read standard hci registers */
	ufs->handle.std = hba->mmio_base;

	/* get some clock sources and debug infomation structures */
	ret = exynos_ufs_get_clks(hba);
	if (ret)
		dev_err(ufs->dev, "%s: Not defined clk!!!\n", __func__);

	/* set features, such as caps or quirks */
	exynos_ufs_set_features(hba);

#if IS_ENABLED(CONFIG_SEC_UFS_FEATURE)
	ufs_sec_adjust_caps_quirks(hba);
#endif

	exynos_ufs_fmp_init(hba);

	exynos_ufs_srpmb_config(hba);

	/* init io perf stat, need an identifier later */
	if (!ufs_perf_init(&ufs->perf, ufs->hba))
		dev_err(ufs->dev, "Not enable UFS performance mode\n");

	ufs->pm_state = UFS_PM_NORMAL;
	hba->ahit = ufs->ah8_ahit;

	hba->host->dma_alignment = SZ_4K - 1;

	return 0;
}

static u32 exynos_ufs_get_hci_version(struct ufs_hba *hba)
{
	u32 ufshci_ver;
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;

	ufshci_ver = hci_readl(handle, REG_UFS_VERSION);

	if (ufs->mcq_not_supported == 1)
		hba->mcq_sup = false;

	return ufshci_ver;
}

static void hibern8_enter_stat(struct exynos_ufs *ufs)
{
	u32 upmcrs;

	/*
	 * hibern8 enter results are comprised of upmcrs and uic result,
	 * but you may not get the uic result because an interrupt
	 * for ah8 error is raised and ISR handles this before this is called.
	 * Honestly, upmcrs may also be the same case because UFS driver
	 * considers ah8 error as fatal and host reset is asserted subsequently.
	 * So you don't trust this return value.
	 */
	upmcrs = __get_upmcrs(ufs);
	trace_ufshcd_profile_hibern8(dev_name(ufs->dev), "enter", 0, upmcrs);

	ufs->hibern8_enter_cnt++;
	ufs->hibern8_state = UFS_STATE_AH8;
}

static void hibern8_exit_stat(struct exynos_ufs *ufs)
{

	/*
	 * this is called before actual hibern8 exit,
	 * so return value is meaningless
	 */
	trace_ufshcd_profile_hibern8(dev_name(ufs->dev), "exit", 0, 0);

	ufs->hibern8_exit_cnt++;
	ufs->hibern8_state = UFS_STATE_IDLE;
}

static inline bool exynos_is_ufs_reset(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	int retry = 10;
	u32 reg;

	/* host reset */
	hci_writel(handle, UFS_SW_RST_MASK, HCI_SW_RST);

	while (retry--) {
		reg = hci_readl(handle, HCI_SW_RST);
		if (reg & UFS_SW_RST_MASK)
			usleep_range(1000, 1100);
		else
			return 0;
	}

	return -EAGAIN;
}

static inline void exynos_enable_vendor_irq(struct exynos_ufs *ufs)
{
	struct ufs_vs_handle *handle = &ufs->handle;
	u32 reg;

	/* report to IS.UE reg when UIC error happens during AH8 */
	reg = hci_readl(handle, HCI_AH8_UE_CONFIG);
	reg |= HCI_AH8_ERR_REPORT;
	hci_writel(handle, reg, HCI_AH8_UE_CONFIG);
}

static void exynos_ufs_restore_externals(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);

	if (ufs->regmap_sys) {
		struct ext_cxt *cxt;

		cxt = &ufs->cxt_iocc;
		regmap_update_bits(ufs->regmap_sys, cxt->offset,
				cxt->mask, cxt->val);
	}
}

static void exynos_ufs_ctrl_gpio(struct ufs_cal_param *p)
{
	struct exynos_ufs *ufs = container_of(p, struct exynos_ufs, cal_param);
	int ret = -EINVAL;

	if (p->save_and_restore_mode == SAVE_MODE)
		ret = pinctrl_select_state(ufs->pinctrl, ufs->ufs_stat_sleep);
	else if (p->save_and_restore_mode == RESTORE_MODE)
		ret = pinctrl_select_state(ufs->pinctrl, ufs->ufs_stat_wakeup);
	else
		pr_err("%s: not defined operation\n", __func__);

	if (ret)
		dev_err(ufs->dev, "Fail to control gpio(mode: %d)\n",
				p->save_and_restore_mode);
}

static void exynos_ufs_pad_retention(struct ufs_cal_param *p)
{
	exynos_pmu_update(PMU_TOP_OUT, PAD_RTO_UFS_EMBD, PAD_RTO_UFS_EMBD);
}

static void exynos_ufs_pmu_input_iso(struct ufs_cal_param *p)
{
	if (p->save_and_restore_mode == SAVE_MODE)
		exynos_pmu_update(PMU_UFS_OUT, IP_INISO_PHY, IP_INISO_PHY);
	else if (p->save_and_restore_mode == RESTORE_MODE)
		exynos_pmu_update(PMU_UFS_OUT, IP_INISO_PHY, 0);
	else
		pr_err("%s: not defined operation\n", __func__);
}

/* Operation and runtime registers configuration */
#define MCQ_CFG_n(r, i)	((r) + MCQ_QCFG_SIZE * (i))
#define MCQ_OPR_OFFSET_n(p, i) \
	(hba->mcq_opr[(p)].offset + hba->mcq_opr[(p)].stride * (i))

#define MAX_SUPP_MAX	64
static int exynos_ufs_get_hba_mac(struct ufs_hba *hba)
{
	return MAX_SUPP_MAX;
}

static void __iomem *mcq_opr_base(struct ufs_hba *hba,
					 enum ufshcd_mcq_opr n, int i)
{
	struct ufshcd_mcq_opr_info_t *opr = &hba->mcq_opr[n];

	return opr->base + opr->stride * i;
}

static u32 exynos_mcq_read_cqis(struct ufs_hba *hba, int i)
{
	return readl(mcq_opr_base(hba, OPR_CQIS, i) + REG_CQIS);
}

static int exynos_ufs_get_outstanding_cqs(struct ufs_hba *hba,
			unsigned long *ocqs)
{
	u32 cqis_vs = 0;
	struct ufshcd_res_info *mcq_vs_res = &hba->res[RES_MCQ_SQD];
	int i = 0;
	u32 events;

	if (!mcq_vs_res->base)
		return -EINVAL;

	for (i = 0; i < hba->nr_hw_queues; i++) {
		events = exynos_mcq_read_cqis(hba, i);

		if (events)
			cqis_vs |= (1 << i);
	}

	*ocqs = cqis_vs;
	return 0;
}

static void exynos_config_mcq(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	u32 reg;

	ufshcd_mcq_make_queues_operational(hba);
	ufshcd_mcq_config_mac(hba, hba->nutrs);

	if (ufs->esi_enabled) {
		reg = 0x2;
		ufshcd_writel(hba, GITS0_TRANSLATER, HCI_UFS_ESILBA);
		ufshcd_writel(hba, 0, HCI_UFS_ESIUBA);
	} else {
		reg = 0x1;
	}

	/* Select MCQ mode */
	std_writel(handle, std_readl(handle, REG_UFS_MEM_CFG) | reg,
		      REG_UFS_MEM_CFG);
}

static void exynos_ufs_init_host(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;

	if (exynos_is_ufs_reset(hba))
		goto out;

	/* performance */
	if (ufs->perf)
		ufs_perf_reset(ufs->perf);

	/* configure host */
	exynos_ufs_config_host(ufs);
	exynos_ufs_fmp_enable(hba);

	if (ufshcd_is_auto_hibern8_supported(hba))
		exynos_enable_vendor_irq(ufs);

#if IS_ENABLED(CONFIG_SEC_UFS_FEATURE)
	/* check device_stuck info before host reset */
	ufs_sec_check_device_stuck();
#endif

	hba->ahit = ufs->ah8_ahit;

	ufs->hibern8_enter_cnt = 0;
	ufs->hibern8_exit_cnt = 0;

	return;
out:
	dev_err(ufs->dev, "timeout host sw-reset\n");

	exynos_ufs_dump_info(hba, handle, ufs->dev);
#if !IS_ENABLED(CONFIG_SAMSUNG_PRODUCT_SHIP)
#ifndef CONFIG_SCSI_UFS_EXYNOS_BLOCK_WDT_RST
	dbg_snapshot_expire_watchdog_with_msg("TIMOUT SW-RESET");
#endif
#endif

	return;
}

static int exynos_ufs_setup_clocks(struct ufs_hba *hba, bool on,
					enum ufs_notify_change_status notify)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	int ret = 0;

	if (on) {
		if (notify == PRE_CHANGE) {
			/* Clear for SICD */
			__sicd_ctrl(ufs, true);
			/* PM Qos hold for stability */
			if (hba->pwr_info.gear_rx != UFS_HS_G1)
				__pm_qos_ctrl(ufs, true);
		} else {
			hibern8_exit_stat(ufs);
			ufs->c_state = C_ON;
		}
	} else {
		if (notify == PRE_CHANGE) {
			ufs->c_state = C_OFF;
			hibern8_enter_stat(ufs);

			/* reset perf context to start again */
			if (ufs->perf)
				ufs_perf_reset(ufs->perf);
		} else {
			if (hba->pwr_info.gear_rx != UFS_HS_G1)
				__pm_qos_ctrl(ufs, false);

			/* Set for SICD */
			__sicd_ctrl(ufs, false);
		}
	}

	return ret;
}

static int exynos_ufs_get_available_lane(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	int ret = -EINVAL;

	/* Get the available lane count */
	ufs->available_lane_tx = unipro_readl(handle, UNIP_PA_AVAILTXDATALENS);
	ufs->available_lane_rx = unipro_readl(handle, UNIP_PA_AVAILRXDATALENS);

	/*
	 * Exynos driver doesn't consider asymmetric lanes, e.g. rx=2, tx=1
	 * so, for the cases, panic occurs to detect when you face new hardware
	 */
	if (ufs->available_lane_rx != ufs->available_lane_tx)
		goto out;

	if (ufs->available_lane_rx == 0 || ufs->available_lane_tx == 0)
		goto out;

	ret = exynos_ufs_dbg_set_lanes(handle, ufs->dev,
				ufs->available_lane_rx);
	if (ret)
		goto out;

	ufs->num_rx_lanes = ufs->available_lane_rx;
	ufs->num_tx_lanes = ufs->available_lane_tx;
	ret = 0;

	return ret;
out:
	dev_err(hba->dev, "%s: invalid host available lanes. rx=%d, tx=%d\n",
			__func__, ufs->available_lane_rx,
			ufs->available_lane_tx);
	return ret;
}

static void exynos_ufs_override_hba_params(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);

	if (ufs->always_on)
		hba->spm_lvl = UFS_PM_LVL_3;
	else
		hba->spm_lvl = UFS_PM_LVL_5;
}

static int exynos_ufs_hce_enable_notify(struct ufs_hba *hba,
					enum ufs_notify_change_status notify)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	int ret = 0;

	PRINT_STATES(ufs);

	switch (notify) {
	case PRE_CHANGE:

               /*
		* The maximum segment size must be set after scsi_host_alloc()
		* has been called and before LUN scanning starts
		* (ufshcd_async_scan()). Note: this callback may also be called
		* from other functions than ufshcd_init().
		*/
#if IS_ENABLED(CONFIG_ARM64_16K_PAGES)
		hba->host->max_sectors = SZ_512K / SECTOR_SIZE;
#else
		hba->host->max_segment_size = SZ_4K;
#endif

		/*
		 * This function is called in ufshcd_hba_enable,
		 * maybe boot, wake-up or link start-up failure cases.
		 * To start safely, reset of entire logics of host
		 * is required
		 */
		exynos_ufs_init_host(hba);

		/* device reset */
		exynos_ufs_dev_hw_reset(hba);

		/* Override clk_gating work delay */
		hba->clk_gating.delay_ms = ufs->params[UFS_S_PARAM_H8_D_MS];
		break;
	case POST_CHANGE:
		exynos_ufs_ctrl_clk(ufs, true);
		exynos_ufs_gate_clk(ufs, false);

		ret = exynos_ufs_get_available_lane(hba);

		/* freeze cport logger */
		__thaw_cport_logger(handle);

		ufs->h_state = H_RESET;

		unipro_writel(handle, DBG_SUITE1_ENABLE,
				UNIP_PA_DBG_OPTION_SUITE_1);
		unipro_writel(handle, DBG_SUITE2_ENABLE,
				UNIP_PA_DBG_OPTION_SUITE_2);
		break;
	default:
		break;
	}

	return ret;
}

static int exynos_ufs_link_startup_notify(struct ufs_hba *hba,
					enum ufs_notify_change_status notify)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_cal_param *p = &ufs->cal_param;
	struct ufs_vs_handle *handle = &ufs->handle;
	struct uic_pwr_mode *pmd = &ufs->hci_pmd_parm;
	int ret = 0;

	switch (notify) {
	case PRE_CHANGE:
		/* override some parameters from core driver */
		exynos_ufs_override_hba_params(hba);

		if (!IS_C_STATE_ON(ufs) || ufs->h_state != H_RESET)
			PRINT_STATES(ufs);

		/* hci */
		hci_writel(handle, DFES_ERR_EN | DFES_DEF_DL_ERRS,
			HCI_ERROR_EN_DL_LAYER);
		hci_writel(handle, DFES_ERR_EN | DFES_DEF_N_ERRS,
			HCI_ERROR_EN_N_LAYER);
		hci_writel(handle, DFES_ERR_EN | DFES_DEF_T_ERRS,
			HCI_ERROR_EN_T_LAYER);

		/* cal */
		p->mclk_rate = ufs->mclk_rate;
		p->available_lane = ufs->num_rx_lanes;
		p->max_gear = pmd->gear;

		ret = ufs_call_cal(ufs, ufs_cal_pre_link);
		if (ret) {
			dev_err(ufs->dev, "Fail to ufs_cal_pre_link: %d\n",
					ret);
			goto out;
		}

		break;
	case POST_CHANGE:
		/* update max gear after link*/
		exynos_ufs_update_max_gear(ufs);

		p->connected_tx_lane = unipro_readl(handle,
					UNIP_PA_CONNECTEDTXDATALENS);
		p->connected_rx_lane = unipro_readl(handle,
					UNIP_PA_CONNECTEDRXDATALENS);
		/* cal */
		ret = ufs_call_cal(ufs, ufs_cal_post_link);
		if (ret) {
			dev_err(ufs->dev, "Fail to ufs_cal_post_link: %d\n",
					ret);
			goto out;
		}

		/* print link start-up result */
		dev_info(ufs->dev, "UFS link start-up passes\n");
		ufs->h_state = H_LINK_UP;
		break;
	default:
		break;
	}

out:
	return ret;
}

static inline void __copy_dev_info(struct ufs_hba *hba) {
	struct exynos_ufs *ufs = to_exynos_ufs(hba);

	ufs->cal_param.vendor = hba->dev_info.wmanufacturerid;
	memcpy(ufs->cal_param.model, hba->dev_info.model,
	       strlen(hba->dev_info.model));
}

static int exynos_ufs_pwr_change_notify(struct ufs_hba *hba,
					enum ufs_notify_change_status notify,
					struct ufs_pa_layer_attr *pwr_max,
					struct ufs_pa_layer_attr *pwr_req)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct uic_pwr_mode *act_pmd = &ufs->device_pmd_parm;
	int ret = 0;

	switch (notify) {
	case PRE_CHANGE:
		if (!IS_C_STATE_ON(ufs) ||
				ufs->h_state != H_REQ_BUSY)
			PRINT_STATES(ufs);

		/* Set PMC parameters to be requested */
		exynos_ufs_init_pmc_req(hba, pwr_max, pwr_req);

		/* cal */
		__copy_dev_info(hba);
		ufs->cal_param.pmd = act_pmd;
		ret = ufs_call_cal(ufs, ufs_cal_pre_pmc);
		if (ret)
			dev_err(ufs->dev, "Fail to ufs_cal_pre_pmc: %d\n", ret);

		/*
		 * There are two cases, reset and recovery for LINERESET and
		 * in case of LINERESET, target gear is a previously used value.
		 * So need to use pwr_req to determine which value to be used.
		 */
		if (pwr_req->gear_rx > UFS_HS_G1)
			__pm_qos_ctrl(ufs, true);
		break;
	case POST_CHANGE:
		/* update active lanes after pmc */
		exynos_ufs_update_active_lanes(ufs);

		/* cal */
		ret = ufs_call_cal(ufs, ufs_cal_post_pmc);
		if (ret) {
			dev_err(ufs->dev, "Fail to ufs_cal_post_pmc: %d\n",
					ret);
			goto out;
		}

		dev_info(ufs->dev,
				"Power mode change(%d): M(%d)G(%d)L(%d)HS-series(%d)\n",
				ret, act_pmd->mode, act_pmd->gear,
				act_pmd->lane, act_pmd->hs_series);
		dev_info(ufs->dev, "HS mode config passes\n");

		ufs->h_state = H_LINK_BOOST;
#if IS_ENABLED(CONFIG_SEC_UFS_FEATURE)
		ufs_sec_set_skip_flush(false);
#endif
		break;
	default:
		break;
	}

out:
	return ret;
}

static void exynos_ufs_check_uac(struct ufs_hba *hba, int tag)
{
	struct ufshcd_lrb *lrbp;
	struct scsi_cmnd *scmd;
	struct utp_upiu_rsp *ucd_rsp_ptr;
	u8 sense_key;
	u32 result = 0;

	lrbp = &hba->lrb[tag];
	ucd_rsp_ptr = lrbp->ucd_rsp_ptr;
	scmd = lrbp->cmd;

	result = be32_to_cpu(ucd_rsp_ptr->header.dword_0) >> 24;
	if (result != UPIU_TRANSACTION_RESPONSE)
		return;

	result = be32_to_cpu(ucd_rsp_ptr->header.dword_1);
	if (result & SAM_STAT_CHECK_CONDITION) {
		sense_key = lrbp->ucd_rsp_ptr->sr.sense_data[2] & 0x0F;
		if (sense_key == UNIT_ATTENTION) {
			pr_info("%s: lun = %u, opcode = %u, result = 0x%08X\n",
					__func__, lrbp->lun, scmd->cmnd[0], result);
			result &= ~SAM_STAT_CHECK_CONDITION;
			result |= SAM_STAT_BUSY;
			ucd_rsp_ptr->header.dword_1 = cpu_to_be32(result);
		} else if (sense_key == ILLEGAL_REQUEST) {
			pr_info("%s: occurred illegal request!!\n", __func__);
			exynos_ufs_dump_debug_info(hba);
		}
	}
}

static void exynos_ufs_compl_nexus_t_xfer_req(void *data, struct ufs_hba *hba,
				struct ufshcd_lrb *lrbp)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	int tag;

	if (!lrbp) {
		dev_err(hba->dev, "%s: lrbp: local reference block is null\n",
				__func__);
		return;
	}

	tag = lrbp->task_tag;

	/* cmd_logging */
	exynos_ufs_cmd_log_end(handle, hba, tag);

	/* check uac from PM_SUSPEND_PREPARE to PM_POST_SUSPEND */
	if (lrbp->cmd)
		exynos_ufs_check_uac(hba, tag);

	if (hba->mcq_enabled) {
		if (ufs->perf) {
			if (!hba->clk_gating.active_reqs)
				ufs_perf_reset(ufs->perf);
			else
				ufs_perf_compl_update(ufs->perf, lrbp);
		}
	} else {
		u32 tr_doorbell;
		unsigned long completed_reqs;
		tr_doorbell = std_readl(handle, REG_UTP_TRANSFER_REQ_DOOR_BELL);
		completed_reqs = tr_doorbell ^ hba->outstanding_reqs;
		if (!(hba->outstanding_reqs^completed_reqs)) {
			if (ufs->perf)
				ufs_perf_reset(ufs->perf);
		}
	}
}

static void exynos_ufs_set_nexus_t_task_mgmt(struct ufs_hba *hba, int tag,
						u8 tm_func)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	u32 type;

	if (!IS_C_STATE_ON(ufs) ||
			(ufs->h_state != H_LINK_BOOST &&
			ufs->h_state != H_TM_BUSY &&
			ufs->h_state != H_REQ_BUSY))
		PRINT_STATES(ufs);

	type =  hci_readl(handle, HCI_UTMRL_NEXUS_TYPE);

	switch (tm_func) {
	case UFS_ABORT_TASK:
	case UFS_QUERY_TASK:
		type |= (1 << tag);
		break;
	case UFS_ABORT_TASK_SET:
	case UFS_CLEAR_TASK_SET:
	case UFS_LOGICAL_RESET:
	case UFS_QUERY_TASK_SET:
		type &= ~(1 << tag);
		break;
	}

	hci_writel(handle, type, HCI_UTMRL_NEXUS_TYPE);

	ufs->h_state = H_TM_BUSY;

	exynos_update_ip_idle_status(ufs->idle_ip_index, 0);
}

static inline void exynos_schedule_eh_work(struct ufs_hba *hba)
{
	bool is_saved_err_fatal = false;

	lockdep_assert_held(hba->host->host_lock);
	if (hba->ufshcd_state != UFSHCD_STATE_ERROR) {
		/* hba->saved_uic_err & UFSHCD_UIC_DL_PA_INIT_ERROR */
		is_saved_err_fatal =
			(hba->saved_uic_err & UFSHCD_UIC_DL_PA_INIT_ERROR) ||
			(hba->saved_err &
			 (INT_FATAL_ERRORS | UFSHCD_UIC_HIBERN8_MASK));
		if (hba->force_reset || ufshcd_is_link_broken(hba) ||
				is_saved_err_fatal)
			hba->ufshcd_state = UFSHCD_STATE_EH_SCHEDULED_FATAL;
		else
			hba->ufshcd_state = UFSHCD_STATE_EH_SCHEDULED_NON_FATAL;
		queue_work(hba->eh_wq, &hba->eh_work);
	}
}

static void __check_int_errors(void *data, struct ufs_hba *hba, bool queue_eh_work)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	u32 reg;
	bool is_fatal = false;

	if (hba->errors & UIC_ERROR) {
		if (ufshcd_is_auto_hibern8_supported(hba)) {
			reg = hci_readl(handle, HCI_AH8_STATE);
			pr_err("%s: HCI_AH8_STATE [%08X]\n", __func__, reg);

			reg = hci_readl(handle, HCI_VENDOR_SPECIFIC_IS_ERR_AH8);
			if (reg & HCI_AH8_TIMEOUT) {
				pr_err("%s: occured AH8 timeout[%08X]\n", __func__, reg);
				exynos_ufs_dump_debug_info(hba);
#if !IS_ENABLED(CONFIG_SAMSUNG_PRODUCT_SHIP)
#ifndef CONFIG_SCSI_UFS_EXYNOS_BLOCK_WDT_RST
				dbg_snapshot_expire_watchdog_with_msg("AH8_ERROR");
#endif
#endif
			}
		}

		/*
		 * check if PA_INIT ERROR,UIC_LINK_LOST has occurred after line reset
		 * perfom ufs-dump before ufs linkup in case of problems
		 */
		if ((ufs->saved_uic_error & UFS_EXYNOS_UIC_PA_GENERIC_ERROR) &&
				!ufs->need_dump) {
			if ((hba->uic_error & UFS_EXYNOS_UIC_DL_PA_INIT_ERROR) ||
					(hba->errors & UIC_LINK_LOST)) {
				ufs->need_dump = true;

				pr_err("%s: occurred errors after line-reset[%#08x, %#08x],\
						eh_flags: %#08x\n", __func__,
						hba->errors, hba->uic_error,
						hba->eh_flags);
			}
		}
		ufs->saved_uic_error |= hba->uic_error;
	}

	reg = hci_readl(handle, HCI_VENDOR_SPECIFIC_IS_ERR_UTP);
	if (reg & HCI_UTP_ERR_REPORT) {
		pr_err("%s: occured UTP error[%08X]\n", __func__, reg);
		exynos_ufs_dump_debug_info(hba);
		is_fatal = true;
	}

	/* IS.UTPES (bit 12) */
	if (hba->errors & UTP_ERROR_STATUS)
		is_fatal = true;

	/* imitate ufshcd_check_errors */
	if (is_fatal && !queue_eh_work) {
		hba->force_reset = true;
		hba->saved_err |= hba->errors;
		hba->saved_uic_err |= hba->uic_error;
		exynos_schedule_eh_work(hba);
	}
}

static void __transit_ah8_into_error(struct exynos_ufs *ufs)
{
	struct ufs_hba *hba = ufs->hba;
	struct ufs_vs_handle *handle = &ufs->handle;
	int retry = 100;
	u32 ie, state;

	if (ufs->ah8_ahit == 0)
		return;

	/* interrupt disable */
	ie = std_readl(handle, REG_INTERRUPT_ENABLE);
	std_writel(handle, 0, REG_INTERRUPT_ENABLE);

	/*
	 * AH8 enable right after host reset turn AH8
	 * state into AH8 ERROR. This intends to prevent
	 * from turning on UFS clocks by its subsequent
	 * SW H8 exit.
	 */
	ufshcd_auto_hibern8_update(hba, 1);
	hba->ahit = ufs->ah8_ahit;
	while (retry--) {
		state = hci_readl(handle, HCI_AH8_STATE);
		if (state == HCI_AH8_STATE_ERROR)
			break;

		udelay(1);
	}

	/* interrupt re-enable */
	std_writel(handle, 0xFFFFFFFF, REG_INTERRUPT_STATUS);
	hci_writel(handle, 0xFFFFFFFF, HCI_VENDOR_SPECIFIC_IS_ERR_AH8);
	std_writel(handle, ie, REG_INTERRUPT_ENABLE);

	pr_info("%s: state=0x%08x", __func__, state);
}

static void __transit_ah8_into_rst(struct exynos_ufs *ufs)
{
	struct ufs_vs_handle *handle = &ufs->handle;
	struct ufs_hba *hba = ufs->hba;

	if (ufs->ah8_ahit == 0)
		return;

	ufshcd_auto_hibern8_update(hba, 0);
	hba->ahit = ufs->ah8_ahit;
	hci_writel(handle, HCI_CLEAR_AH8_FSM, HCI_AH8_RESET);
}

static void exynos_ufs_hibern8_notify(struct ufs_hba *hba, enum uic_cmd_dme cmd,
				enum ufs_notify_change_status notify)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	int ret;

	if (cmd == UIC_CMD_DME_HIBER_ENTER) {
		if (!IS_C_STATE_ON(ufs) ||
				(ufs->h_state != H_LINK_UP &&
				 ufs->h_state != H_REQ_BUSY &&
				 ufs->h_state != H_LINK_BOOST))
			PRINT_STATES(ufs);

		if (notify == PRE_CHANGE) {
			if (ufs->ah8_by_h8)
				return;

			if (ufshcd_is_auto_hibern8_supported(hba) && ufs->ah8_ahit) {
				ufshcd_auto_hibern8_update(hba, 0);
				ret = exynos_ufs_check_ah8_fsm_state(hba, HCI_AH8_IDLE_STATE);
				if (ret)
					dev_err(hba->dev,
						"%s: exynos_ufs_check_ah8_fsm_state return value is %d\n",
						__func__, ret);
			}
		} else {
			/* cal */
			ufs_call_cal(ufs, ufs_cal_post_h8_enter);

			ufs->h_state_prev = ufs->h_state;
			ufs->h_state = H_HIBERN8;
		}
	} else {
		if (notify == PRE_CHANGE) {
			__transit_ah8_into_error(ufs);
			ufs->h_state = ufs->h_state_prev;

			/* cal */
			ufs_call_cal(ufs, ufs_cal_pre_h8_exit);
		} else {
			int h8_delay_ms_ovly =
				ufs->params[UFS_S_PARAM_H8_D_MS];

			__transit_ah8_into_rst(ufs);

			/* override h8 enter delay */
			if (h8_delay_ms_ovly)
				hba->clk_gating.delay_ms =
					(unsigned long)h8_delay_ms_ovly;

			if (ufs->always_on && hba->pm_op_in_progress)
				exynos_ufs_ah8_run_by_sw(ufs, true);
		}
	}
}

static int __exynos_ufs_suspend(struct ufs_hba *hba, enum ufs_pm_op pm_op,
		enum ufs_notify_change_status notify)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	int ret = 0;

	if (!IS_C_STATE_ON(ufs) ||
			ufs->h_state != H_HIBERN8)
		PRINT_STATES(ufs);

	if (notify != POST_CHANGE)
		return ret;

#if IS_ENABLED(CONFIG_SEC_UFS_FEATURE)
	if (hba->shutting_down)
		ufs_sec_print_err(true);
	else
		ufs_sec_print_err(false);
#endif

	if (ufs->always_on && !hba->shutting_down) {
		struct ufs_cal_param *p = &ufs->cal_param;

		exynos_ufs_ah8_run_by_sw(ufs, false);

		p->save_and_restore_mode = SAVE_MODE;
		ret = ufs_call_cal(ufs, ufs_save_register);
		if (ret)
			return ret;

		pr_info("%s: dev_state: %d, link_state: %d\n", __func__,
				hba->curr_dev_pwr_mode, hba->uic_link_state);
	} else {
		exynos_ufs_gate_clk(ufs, true);

		hci_writel(handle, 0 << 0, HCI_GPIO_OUT);

		exynos_ufs_ctrl_phy_pwr(ufs, false);
	}

	__pm_qos_ctrl(ufs, false);

	ufs->h_state = H_SUSPEND;

	return ret;
}

static int __exynos_ufs_resume(struct ufs_hba *hba, enum ufs_pm_op pm_op)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_cal_param *p = &ufs->cal_param;
	int ret = 0;

	if (!IS_C_STATE_ON(ufs) ||
			ufs->h_state != H_SUSPEND)
		PRINT_STATES(ufs);

	if (ufs->perf)
		ufs_perf_resume(ufs->perf);

	if (hba->pwr_info.gear_rx > UFS_HS_G1)
		__pm_qos_ctrl(ufs, true);

	exynos_ufs_fmp_resume(hba);

	if (ufs->always_on) {
		struct ufs_vs_handle *handle = &ufs->handle;

		exynos_ufs_restore_externals(hba);

		p->save_and_restore_mode = RESTORE_MODE;
		ret = ufs_call_cal(ufs, ufs_restore_register);
		if (ret)
			goto out;

		pr_info("%s: dev_state: %d, link_state: %d\n", __func__,
				hba->curr_dev_pwr_mode, hba->uic_link_state);

		exynos_ufs_fmp_enable(hba);
		exynos_ufs_fmp_hba_start(hba);

		unipro_writel(handle, DBG_SUITE1_ENABLE,
				UNIP_PA_DBG_OPTION_SUITE_1);
		unipro_writel(handle, DBG_SUITE2_ENABLE,
				UNIP_PA_DBG_OPTION_SUITE_2);

		if (hba->mcq_enabled)
			exynos_config_mcq(hba);
	} else {
		/* system init */
		ret = exynos_ufs_config_externals(ufs);
		if (ret)
			return ret;

		exynos_ufs_pad_retention(p);
	}

	return ret;
out:
	exynos_ufs_dump_info(hba, &ufs->handle, ufs->dev);
#if !IS_ENABLED(CONFIG_SAMSUNG_PRODUCT_SHIP)
#ifndef CONFIG_SCSI_UFS_EXYNOS_BLOCK_WDT_RST
	dbg_snapshot_expire_watchdog_with_msg("SNR_ERROR");
#endif
#endif
	return 0;
}

static int exynos_ufs_suspend(struct device *dev)
{
	struct ufs_hba *hba = dev_get_drvdata(dev);
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	int ret;

	ret = ufshcd_system_suspend(dev);
	if (ret) {
		/* Suspend failed when setup_clocks so vcc-off would not happened */
		dev_err(dev, "%s: failed to suspend: ret = %d\n", __func__, ret);
		return ret;
	}

	/* Save timestamp of vcc/vccq off time */
	ufs->vcc_off_time = ktime_get();

	return ret;
}

static int exynos_ufs_resume(struct device *dev)
{
	struct ufs_hba *hba = dev_get_drvdata(dev);
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	ktime_t now;
	s64 discharge_period;
	int ret;

	if (ufs->vcc_off_time == -1LL)
		goto resume;

	now = ktime_get();
	discharge_period = ktime_to_ms(
				ktime_sub(now, ufs->vcc_off_time));
	if (discharge_period < LDO_DISCHARGE_GUARANTEE) {
		dev_info(dev, "%s: need to give delay: discharge_period = %lld\n",
				__func__, discharge_period);
		mdelay(LDO_DISCHARGE_GUARANTEE - discharge_period);
	}

	ufs->vcc_off_time = -1LL;

resume:
	ret = ufshcd_system_resume(dev);
	if (ret)
		dev_err(dev, "%s: failed to resume: ret = %d\n", __func__, ret);

	return ret;
}

static int __apply_dev_quirks(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	struct ufs_cal_param *p = &ufs->cal_param;
	/* 50us is a heuristic value, so it could change later */
	u32 ref_gate_margin = (hba->dev_info.wspecversion >= 0x300) ?
		hba->dev_info.clk_gating_wait_us : 45;
	u32 peer_hibern8time, reg;

	peer_hibern8time = unipro_readl(handle, UNIP_PA_HIBERN8TIME);
	peer_hibern8time += 1;
	unipro_writel(handle, peer_hibern8time, UNIP_PA_HIBERN8TIME);

	p->ah8_thinern8_time = peer_hibern8time;
	p->ah8_brefclkgatingwaittime = ref_gate_margin;

#if IS_ENABLED(CONFIG_SEC_UFS_FEATURE)
	/* check only at the first init */
	if (!(hba->eh_flags || hba->pm_op_in_progress)) {
		/* sec special features */
		ufs_sec_set_features(hba);
	}
	ufs_sec_config_features(hba);
#endif

	if (hba->mcq_enabled) {
		reg = hci_readl(handle, HCI_UFSHCI_V2P1_CTRL);
		reg &= ~NEXUS_TYPE_SELECT_ENABLE;
		hci_writel(handle, reg, HCI_UFSHCI_V2P1_CTRL);

		/*
		 * disable MCQ_CQ_EVENT_STATUS(CQEE) with ESI
		 * prevent legacy interrupts from being dulicated
		 */
		reg = std_readl(handle, REG_INTERRUPT_ENABLE);
		reg &= ~(MCQ_CQ_EVENT_STATUS);
		std_writel(handle, reg, REG_INTERRUPT_ENABLE);
	}

	/*
	 * we're here, that means the sequence up
	 */
	dev_info(ufs->dev, "UFS device initialized\n");

	return 0;
}

static void __fixup_dev_quirks(struct ufs_hba *hba)
{
	struct device_node *np = hba->dev->of_node;

	hba->dev_quirks &= ~(UFS_DEVICE_QUIRK_RECOVERY_FROM_DL_NAC_ERRORS);

	if(of_find_property(np, "support-extended-features", NULL))
		hba->dev_quirks |= UFS_DEVICE_QUIRK_SUPPORT_EXTENDED_FEATURES;
}

static void exynos_ufs_send_command(void *data, struct ufs_hba *hba, struct ufshcd_lrb *lrbp)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	ufs_perf_op op = UFS_PERF_OP_NONE;
	struct ufs_hw_queue *hwq;
	u32 hwq_num = 0xFFFFFFFF, utag;
	unsigned long flags;
	struct scsi_cmnd *scmd;

	if (!lrbp)
		return;
	scmd = lrbp->cmd;

	if (hba->mcq_enabled) {
		if (lrbp->task_tag != hba->nutrs - UFSHCD_NUM_RESERVED) {
			if (!lrbp->cmd)
				return;

			utag = blk_mq_unique_tag(scsi_cmd_to_rq(lrbp->cmd));
			hwq_num = blk_mq_unique_tag_to_hwq(utag);
			hwq = &hba->uhq[hwq_num];
		} else {
			hwq = hba->dev_cmd_queue;
		}
		spin_lock(&hwq->sq_lock);
	} else {
		spin_lock_irqsave(&hba->outstanding_lock, flags);
	}

	if (!IS_C_STATE_ON(ufs) ||
			(ufs->h_state != H_LINK_UP &&
			ufs->h_state != H_LINK_BOOST &&
			ufs->h_state != H_REQ_BUSY))
		if (!list_empty(&hba->clk_list_head))
			PRINT_STATES(ufs);

	/* cmd_logging */
	exynos_ufs_cmd_log_start(handle, hba, scmd, hwq_num);

	/* perf */
	if (scmd) {
		/* performance, only for SCSI */
		switch( scmd->cmnd[0]) {
		case READ_10:
			op = UFS_PERF_OP_R;
			break;
		case WRITE_10:
			op = UFS_PERF_OP_W;
			break;
		case SYNCHRONIZE_CACHE:
			op = UFS_PERF_OP_S;
			break;
		default:
			;
		}

		if (ufs->perf) {
			u32 chunk_size;
			struct request *rq = scsi_cmd_to_rq(scmd);

			chunk_size = (op == UFS_PERF_OP_R ||
					op == UFS_PERF_OP_W) ?
				rq->__data_len : 0;
			if (ufs->pm_state != UFS_PM_SUSPEND_PREPARE) {
				ufs_perf_update(ufs->perf, chunk_size, lrbp, op);
			}
		}

	}

	/*
	 * check if an update is needed. not require protection
	 * because this functions is wrapped with spin lock outside
	 */
	if (lrbp->cmd) {
		if (test_and_set_bit(lrbp->task_tag, &ufs->nexus))
			goto out;
	} else {
		if (!test_and_clear_bit(lrbp->task_tag, &ufs->nexus))
			goto out;
	}
	hci_writel(handle, (u32)ufs->nexus, HCI_UTRL_NEXUS_TYPE);
out:
	ufs->h_state = H_REQ_BUSY;

	if (hba->mcq_enabled)
		spin_unlock(&hwq->sq_lock);
	else
		spin_unlock_irqrestore(&hba->outstanding_lock, flags);
}

static void exynos_ufs_fill_prdt(void *data, struct ufs_hba *hba, struct ufshcd_lrb *lrbp,
		unsigned int segments, int *err)
{
#if IS_ENABLED(CONFIG_ARM64_16K_PAGES)
	struct scsi_cmnd *cmd = lrbp->cmd;
	struct ufshcd_sg_entry *prd;
	struct scatterlist *sg_list = scsi_sglist(cmd);
	struct scatterlist *sg;
	int i, j;
	int multiple, prd_size;
	dma_addr_t dma_addr;

	if (segments) {
		if (hba->quirks & UFSHCD_QUIRK_PRDT_BYTE_GRAN)
			lrbp->utr_descriptor_ptr->prd_table_length =
				cpu_to_le16(segments * ufshcd_sg_entry_size(hba));
		else
			lrbp->utr_descriptor_ptr->prd_table_length = cpu_to_le16(segments);

		prd = lrbp->ucd_prdt_ptr;
		lrbp->utr_descriptor_ptr->prd_table_length = cpu_to_le16(0);

		for_each_sg(sg_list, sg, segments, i) {
			const unsigned int len = sg_dma_len(sg);

			/*
			 * From the UFSHCI spec: "Data Byte Count (DBC): A '0'
			 * based value that indicates the length, in bytes, of
			 * the data block. A maximum of length of 256KB may
			 * exist for any entry. Bits 1:0 of this field shall be
			 * 11b to indicate Dword granularity. A value of '3'
			 * indicates 4 bytes, '7' indicates 8 bytes, etc."
			 */
			WARN_ONCE(len > SZ_256K, "len = %#x\n", len);
			prd_size = cpu_to_le32(((u32) sg_dma_len(sg)) - 1);
			multiple = (prd_size / SZ_4K) + 1;

			for (j = 0; j < multiple; j++) {
				if (prd_size >= SZ_4K) {
					prd->size = cpu_to_le32((u32) SZ_4K - 1);
					prd_size -= SZ_4K;
				} else {
					prd->size = prd_size;
				}

				dma_addr = sg->dma_address + (j * SZ_4K);
				prd->addr = cpu_to_le64(dma_addr);
				prd->reserved = 0;
				prd = (void *)prd + ufshcd_sg_entry_size(hba);
			}

			lrbp->utr_descriptor_ptr->prd_table_length += cpu_to_le16((u16) multiple);
		}
	} else {
		lrbp->utr_descriptor_ptr->prd_table_length = 0;
	}
#endif
}

static void exynos_ufs_register_vendor_hooks(void)
{
	register_trace_android_vh_ufs_compl_command(
			exynos_ufs_compl_nexus_t_xfer_req, NULL);
	register_trace_android_vh_ufs_check_int_errors(__check_int_errors, NULL);
	register_trace_android_vh_ufs_send_command(exynos_ufs_send_command, NULL);
	register_trace_android_vh_ufs_fill_prdt(exynos_ufs_fill_prdt, NULL);
#if IS_ENABLED(CONFIG_SEC_UFS_FEATURE)
	/* register vendor hooks */
	ufs_sec_register_vendor_hooks();
#endif
}

/* to make device state active */
static int __device_reset(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);

	if (ufs->need_dump && hba->eh_flags)
		exynos_ufs_dump_debug_info(hba);

	if (!ufs->need_dump && ufs->saved_uic_error)
		exynos_ufs_dump_debug_info(hba);

#if IS_ENABLED(CONFIG_SEC_UFS_FEATURE)
	/* guarantee device internal cache flush */
	if (hba->eh_flags && ufs_sec_is_flush_needed()) {
		dev_info(hba->dev, "%s: Waiting ufs device internal cache flush\n",
			__func__);
		ssleep(2);
		ufs_sec_set_skip_flush(true);
		ufs_sec_inc_hwrst_cnt();
	}
#endif

	return 0;
}

static void exynos_ufs_event_notify(struct ufs_hba *hba,
		enum ufs_event_type evt, void *data)
{
#if IS_ENABLED(CONFIG_SEC_UFS_FEATURE)
	ufs_sec_inc_op_err(hba, evt, data);
#endif
}

static int exynos_ufs_op_runtime_config(struct ufs_hba *hba)
{
	struct ufshcd_mcq_opr_info_t *opr;
	struct ufshcd_res_info *mem_res, *sqdao_res;
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	int i;

	mem_res = &hba->res[RES_UFS];
	sqdao_res = &hba->res[RES_MCQ_SQD];

	if (!mem_res->base || !sqdao_res->base)
		return -EINVAL;

	for (i = 0; i < OPR_MAX; i++) {
		opr = &hba->mcq_opr[i];
		opr->offset = sqdao_res->resource->start -
			mem_res->resource->start + 0x16 * i;
		opr->stride = 0x1000;
		opr->base = sqdao_res->base + 0x20 * i;
	}

	// select multi circular
	std_writel(handle, 0x1, 0x180);
	pr_info("%s: set CFG value: %08X\n", __func__, std_readl(handle, 0x180));

	ufs_map_vs_mcq(ufs);

	return 0;
}

static inline int __search_hwq_for_irq(struct irq_inform *vendor_irq, int irq)
{
	struct hlist_node *next;
	struct mcq_irq_entry *entry;
	int num = -1;

	hash_for_each_possible_safe(vendor_irq->hash, entry, next, node, irq) {
		if (entry->mcq_irq == irq) {
			num = entry->num;
			break;
		}
	}

	if (!entry)
		pr_info("%s: entry for IRQ %d not found", __func__, irq);

	return num;
}

static irqreturn_t exynos_vendor_mcq_cq_events(struct ufs_hba *hba, int irq)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct irq_inform *vendor_irq = &ufs->vendor_irq;
	struct ufs_hw_queue *hwq;
	int num = 0;

	num = __search_hwq_for_irq(vendor_irq, irq);
	if (num < 0)
		return IRQ_NONE;

	hwq = &hba->uhq[num];
	ufshcd_mcq_write_cqis(hba, 0x1, num);
	ufshcd_mcq_poll_cqe_lock(hba, hwq);

	return IRQ_HANDLED;
}

static irqreturn_t exynos_vendor_mcq_irq(int irq, void *__hba)
{
	irqreturn_t retval = IRQ_NONE;
	struct ufs_hba *hba = __hba;

	retval |= exynos_vendor_mcq_cq_events(hba, irq);

	return retval;
}

/* Resources */
static const struct ufshcd_res_info ufs_res_info[RES_MAX] = {
	{.name = "ufs_mem",},
	{.name = "mcq",},
	/* Submission Queue DAO */
	{.name = "mcq_sqd",},
	/* Submission Queue Interrupt Status */
	{.name = "mcq_sqis",},
	/* Completion Queue DAO */
	{.name = "mcq_cqd",},
	/* Completion Queue Interrupt Status */
	{.name = "mcq_cqis",},
	/* MCQ vendor specific */
	{.name = "mcq_vs",},
};

static int exynos_ufs_config_esi_affinity(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	const cpumask_t *mask;
	struct msi_desc *desc;
	unsigned int set = IRQ_NO_BALANCING;
	unsigned int clear = 0;
	int ret = 0, i = 0;

	msi_lock_descs(hba->dev);
	msi_for_each_desc(desc, hba->dev, MSI_DESC_ALL) {
		mask = get_cpu_mask(ufs->irq_mask[i]);
		if (!cpumask_subset(mask, cpu_possible_mask)) {
			pr_info("%s: Invalid esi-cpu affinity mask passed\n", __func__);
		}

		irq_modify_status(desc->irq, clear, set);
		ret = irq_set_affinity_hint(desc->irq, cpumask_of(ufs->irq_mask[i]));
		if (ret < 0)
			pr_err("%s: Failed to set affinity hint to cpu %d for ESI %d, err = %d\n",
					__func__, i, desc->irq, ret);
		i++;
	}
	msi_unlock_descs(hba->dev);

	return ret;
}

static void exynos_ufs_write_msi_msg(struct msi_desc *desc, struct msi_msg *msg)
{
	struct device *dev = msi_desc_to_dev(desc);
	struct ufs_hba *hba = dev_get_drvdata(dev);

	ufshcd_writel(hba, msg->address_lo, HCI_UFS_ESILBA);
	ufshcd_writel(hba, msg->address_hi, HCI_UFS_ESIUBA);
}

static irqreturn_t exynos_ufs_mcq_esi_handler(int irq, void *data)
{
	struct msi_desc *desc = data;
	struct device *dev = msi_desc_to_dev(desc);
	struct ufs_hba *hba = dev_get_drvdata(dev);
	struct ufs_hw_queue *hwq;
	u32 id = desc->msi_index;

	hwq = &hba->uhq[id];
	ufshcd_mcq_write_cqis(hba, 0x1, id);
	ufshcd_mcq_poll_cqe_lock(hba, hwq);

	return IRQ_HANDLED;
}

static int exynos_ufs_config_spi(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct irq_inform *vendor_irq = &ufs->vendor_irq;
	int i, ret = 0;
	u32 mask;

	for (i = 0; i < num_possible_cpus(); i++) {
		struct mcq_irq_entry *entry = vendor_irq->entry + i;
		ret = devm_request_irq(hba->dev, entry->mcq_irq,
				exynos_vendor_mcq_irq, IRQF_SHARED, "ufshcd-mcq", hba);
		if (ret) {
			dev_err(hba->dev, "Fail register mcq-irq\n");
			return ret;
		}
		mask = (ufs->irq_num > 0) ? ufs->irq_mask[i] : i;
		irq_set_affinity_hint(entry->mcq_irq, cpumask_of(mask));
	}

	return ret;
}

static int exynos_ufs_config_esi(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct msi_desc *desc;
	struct msi_desc *failed_desc = NULL;
	int nr_irqs, ret = 0;

	if (ufs->esi_enabled)
		goto out;

	nr_irqs = hba->nr_hw_queues - hba->nr_queues[HCTX_TYPE_POLL];
	ret = platform_device_msi_init_and_alloc_irqs(hba->dev, nr_irqs,
			exynos_ufs_write_msi_msg);
	if (ret) {
		pr_err("%s: Failed to request platform MSI %d\n", __func__, ret);
		goto out;
	}

	msi_lock_descs(hba->dev);
	msi_for_each_desc(desc, hba->dev, MSI_DESC_ALL) {
		ret = devm_request_irq(hba->dev, desc->irq,
				exynos_ufs_mcq_esi_handler,
				IRQF_SHARED, "exynos-mcq-esi", desc);
		if (ret) {
			pr_err("%s: Fail to request IRQ for %d, err = %d\n",
					__func__, desc->irq, ret);
			failed_desc = desc;
			break;
		}
	}
	msi_unlock_descs(hba->dev);

	if (ret) {
		/* Rewind */
		msi_lock_descs(hba->dev);
		msi_for_each_desc(desc, hba->dev, MSI_DESC_ALL) {
			if (desc == failed_desc)
				break;
			devm_free_irq(hba->dev, desc->irq, hba);
		}
		msi_unlock_descs(hba->dev);
		platform_device_msi_free_irqs_all(hba->dev);
	}

out:
	if (!ret) {
		ufshcd_writel(hba, GITS0_TRANSLATER, HCI_UFS_ESILBA);
		ufshcd_writel(hba, 0, HCI_UFS_ESIUBA);

		ufshcd_mcq_enable_esi(hba);
		exynos_ufs_config_esi_affinity(hba);

		ufs->esi_enabled = true;
	}

	return ret;
}

static int exynos_ufs_config_irq(struct ufs_hba *hba)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	int ret = 0;

	if (ufs->esi_used)
		ret = exynos_ufs_config_esi(hba);

	if (ret || !ufs->esi_used) {
		pr_info("%s: set SPI mode for MCQ\n", __func__);
		ret = exynos_ufs_config_spi(hba);
	}

	return ret;
}

static int exynos_ufs_config_resource(struct ufs_hba *hba)
{
	struct platform_device *pdev = to_platform_device(hba->dev);
	struct ufshcd_res_info *res;
	struct resource *res_mem;
	int i, ret = 0;

	memcpy(hba->res, ufs_res_info, sizeof(ufs_res_info));

	for (i = 0; i < RES_MAX; i++) {
		res = &hba->res[i];
		res->resource = platform_get_resource_byname(pdev,
							     IORESOURCE_MEM,
							     res->name);
		if (!res->resource) {
			dev_info(hba->dev, "Resource %s not provided\n", res->name);
			if (i == RES_UFS)
				return -ENOMEM;
			continue;
		} else if (i == RES_UFS) {
			res_mem = res->resource;
			res->base = hba->mmio_base;
			continue;
		} else if (i == RES_MCQ) {
			res->base = hba->mmio_base + STD_MCQ_OFFSET;
			hba->mcq_base = res->base;
			continue;
		}

		res->base = devm_ioremap_resource(hba->dev, res->resource);
		if (IS_ERR(res->base)) {
			dev_err(hba->dev, "Failed to map res %s, err=%d\n",
					 res->name, (int)PTR_ERR(res->base));
			res->base = NULL;
			ret = PTR_ERR(res->base);
			return ret;
		}
	}

	return ret;
}

static struct ufs_hba_variant_ops exynos_ufs_ops = {
	.init = exynos_ufs_init,
	.get_ufs_hci_version = exynos_ufs_get_hci_version,
	.resume = __exynos_ufs_resume,
	.device_reset = __device_reset,
	.suspend = __exynos_ufs_suspend,
	.apply_dev_quirks = __apply_dev_quirks,
	.fixup_dev_quirks = __fixup_dev_quirks,
	.setup_clocks = exynos_ufs_setup_clocks,
	.hibern8_notify = exynos_ufs_hibern8_notify,
	.dbg_register_dump = exynos_ufs_dump_debug_info,
	.hce_enable_notify = exynos_ufs_hce_enable_notify,
	.pwr_change_notify = exynos_ufs_pwr_change_notify,
	.setup_task_mgmt = exynos_ufs_set_nexus_t_task_mgmt,
	.link_startup_notify = exynos_ufs_link_startup_notify,
	.event_notify = exynos_ufs_event_notify,
	.program_key = exynos_ufs_fmp_program_key,
	.get_hba_mac = exynos_ufs_get_hba_mac,
	.op_runtime_config = exynos_ufs_op_runtime_config,
	.get_outstanding_cqs = exynos_ufs_get_outstanding_cqs,
	.mcq_config_resource = exynos_ufs_config_resource,
	.config_esi = exynos_ufs_config_irq,
};

static struct ufs_exynos_variant_ops exynos_cal_ops = {
	.gate_clk = __exynos_ufs_gate_clk,
	.ctrl_gpio = exynos_ufs_ctrl_gpio,
	.pad_retention = exynos_ufs_pad_retention,
	.pmu_input_iso = exynos_ufs_pmu_input_iso,
};

static int exynos_ufs_populate_dt_extern(struct device *dev,
					struct exynos_ufs *ufs)
{
	struct device_node *np = dev->of_node;
	struct ext_cxt *cxt;
	int cxt_size, read_size;
	int ret = 0;

	/*
	 * pmu for phy isolation. for the pmu, we use api from outside, not regmap
	 */
	read_size = sizeof(struct ext_cxt) / sizeof(u32);

	cxt = &ufs->cxt_phy_iso;
	cxt_size = of_property_read_variable_u32_array(dev->of_node,
			"ufs,phy_iso", (u32 *)cxt, read_size, read_size);
	if (cxt_size < 0) {
		dev_err(dev, "%s: Fail to get ufs-phy-iso\n", __func__);
		ret = -ENOENT;
		goto out;
	}

	cxt = &ufs->cxt_phy_pwr_off;
	cxt_size = of_property_read_variable_u32_array(dev->of_node,
			"ufs,phy_pwr_off", (u32 *)cxt, read_size, read_size);
	if (cxt_size) {
		dev_info(dev, "%s: enable ufs-phy-pwr-off during sleep\n", __func__);
		exynos_pmu_update(cxt->offset, cxt->mask, cxt->val);
	}

	/*
	 * get addr, val related pad retention for AON
	 */
	cxt = &ufs->cxt_pad_ret;
	cxt_size = of_property_read_variable_u32_array(dev->of_node,
			"ufs,pad_retention", (u32 *)cxt, read_size, read_size);
	if (cxt_size > 0)
		dev_info(dev, "ufs-pad: offset 0x%x, mask 0x%x, value 0x%x\n",
				cxt->offset, cxt->mask,	cxt->val);

	/* others */
	/*
	* w/o 'dma-coherent' means the descriptors would be non-cacheable.
	* so, iocc should be disabled.
	*/
	ufs->is_dma_coherent = !!of_find_property(dev->of_node,
						"dma-coherent", NULL);

	if (!ufs->is_dma_coherent) {
		dev_info(dev, "no 'dma-coherent', ufs iocc disabled\n");
		goto out;
	}

	/* below code are the codes that operate based on dma coherent */
	/* look up phandle for external regions */
	ufs->regmap_sys = syscon_regmap_lookup_by_phandle(np,
			"samsung,sysreg-phandle");
	if (IS_ERR(ufs->regmap_sys)) {
		dev_err(dev, "%s: Fail to find sysreg-phandle\n", __func__);
		ret = PTR_ERR(ufs->regmap_sys);
		goto out;
	}
	cxt = &ufs->cxt_iocc;
	cxt_size = of_property_read_variable_u32_array(dev->of_node,
			"ufs,iocc", (u32 *)cxt, read_size, read_size);
	if (cxt_size < 0) {
		dev_err(dev, "%s: Fail to get ufs-iocc\n", __func__);
		ret = -ENOENT;
	}

	dev_info(dev, "ufs-iocc: offset 0x%x, mask 0x%x, value 0x%x\n",
			cxt->offset, cxt->mask,	cxt->val);
out:
	return ret;
}

static int exynos_ufs_get_pwr_mode(struct device_node *np,
				struct exynos_ufs *ufs)
{
	struct uic_pwr_mode *pmd = &ufs->hci_pmd_parm;

	pmd->mode = FAST_MODE;

	if (of_property_read_u8(np, "ufs,pmd-attr-lane", &pmd->lane))
		pmd->lane = 1;

	if (of_property_read_u8(np, "ufs,pmd-attr-gear", &pmd->gear))
		pmd->gear = 1;

	of_property_read_u32(np, "gear-max-frequency", &ufs->mclk_gear5);

	pmd->hs_series = PA_HS_MODE_B;

	return 0;
}

static int exynos_ufs_populate_dt(struct device *dev, struct exynos_ufs *ufs)
{
	struct device_node *np = dev->of_node;
	struct device_node *child_np;
	struct platform_device *pdev = to_platform_device(dev);
	struct irq_inform *vendor_irq = &ufs->vendor_irq;
	int i;
	int ret;

	/* Regmap for external regions */
	ret = exynos_ufs_populate_dt_extern(dev, ufs);
	if (ret) {
		dev_err(dev, "%s: Fail to populate dt-pmu\n", __func__);
		goto out;
	}

	/* For 8365 case: PMA SFR reads 0 hardware bug is present on EVT0 and
	 * get fixed on EVT0.1 onwards, To compare and operate cal based on
	 * revision just main revision is not sufficient enough because the
	 * main revision is same and '0' on both EVT revision, So use the
	 * chip-id revision which is created using both main and sub
	 * revision in chip driver code. Bits 4 to 7 -> main_rev, Bits 0 to
	 * 3 -> sub_rev. Hence single binary works seamless on both SOC
	 * revision
	 */
	if (exynos_soc_info.product_id == S5E8365_SOC_ID)
		ufs->cal_param.evt_ver = exynos_soc_info.revision;
	else
	/* Get exynos-evt version for featuring. Now get main_rev instead of dt */
		ufs->cal_param.evt_ver = exynos_soc_info.main_rev;
	dev_info(dev, "exynos ufs evt version : %d\n", ufs->cal_param.evt_ver);

	/* PM QoS */
	child_np = of_get_child_by_name(np, "ufs-pm-qos");
	if (!child_np)
		dev_info(dev, "No ufs-pm-qos node, not guarantee pm qos\n");
	else {
		u32 idx_gear = UFS_HS_G1;
		u32 len_table_dt = of_property_count_u32_elems(child_np, "freq-int");
		u32 len_table = min_t(u32, len_table_dt, LEN_OF_INT_TABLE);
		u32 val[LEN_OF_INT_TABLE];

		of_property_read_u32_array(child_np, "freq-int", val, len_table);
		for (i = 0; i < len_table; i++) {
			ufs->pm_qos_int_value[idx_gear] = (s32)val[i];
			if (val[i])
				pr_info("%s: INT val(HS-G%u) = %u\n",
					__func__, idx_gear, val[i]);
			idx_gear++;
		}
	}

	/* UIC specifics */
	exynos_ufs_get_pwr_mode(np, ufs);

	ufs->cal_param.board = 0;
	if (is_smdk)
		ufs->cal_param.board = is_smdk;
	else
		of_property_read_u8(np, "brd-for-cal", &ufs->cal_param.board);
	pr_info("%s: board type: %d\n", __func__, ufs->cal_param.board);
	ufs->cal_param.need_ovrd_vnd_cal = 0;
	of_property_read_u8(np, "need-override-vendor-cal",
			     &ufs->cal_param.need_ovrd_vnd_cal);

	if (of_find_property(np, "samsung,support-ecs", NULL))
		ufs->ecs_enabled = 1;
	of_property_read_u32(np, "non-mcq-irq,affinity", &ufs->irq_affinity);
	/* select cal overwrite */
	ufs->cal_param.overwrite = 0;
	of_property_read_u8(np, "cal-overwrite", &ufs->cal_param.overwrite);

	ufs->ah8_ahit = 0;
	ufs->ah8_by_h8 = 0;
	if (of_find_property(np, "samsung,support-ah8", NULL)) {
		ufs->ah8_ahit = FIELD_PREP(UFSHCI_AHIBERN8_TIMER_MASK, 20) |
			    FIELD_PREP(UFSHCI_AHIBERN8_SCALE_MASK, 2);

		if (of_find_property(np, "samsung,run-by-sw-h8", NULL))
			ufs->ah8_by_h8 = 1;
	}

	if (ufs->ah8_ahit) {
		ufs->cal_param.support_ah8_cal = true;
		ufs->cal_param.ah8_thinern8_time = 3;
		ufs->cal_param.ah8_brefclkgatingwaittime = 1;
	} else {
		ufs->cal_param.support_ah8_cal = false;
	}

	if (of_find_property(np, "samsung,ufs-always-on", NULL)) {
		dev_info(ufs->dev, "UFS always-on supported\n");
		/* override for emulation mode to prevent from accessing pmu */
		ufs->always_on = 1;

		ufs->pinctrl = devm_pinctrl_get(dev);
		if (IS_ERR(ufs->pinctrl)) {
			dev_err(dev, "failed to get pinctrl\n");
			ret = PTR_ERR(ufs->pinctrl);
			ufs->pinctrl = NULL;
			goto out;
		}

		ufs->ufs_stat_wakeup = pinctrl_lookup_state(ufs->pinctrl,
				"ufs_stat_wakeup");
		if (IS_ERR(ufs->ufs_stat_wakeup)) {
			dev_err(dev, "failed to get rst_n, refclk_out pin state\n");
			ret = PTR_ERR(ufs->ufs_stat_wakeup);
			ufs->ufs_stat_wakeup = NULL;
			goto out;
		}

		ufs->ufs_stat_sleep = pinctrl_lookup_state(ufs->pinctrl,
				"ufs_stat_sleep");
		if (IS_ERR(ufs->ufs_stat_sleep)) {
			dev_err(dev, "failed to get gpio pin state\n");
			ret = PTR_ERR(ufs->ufs_stat_sleep);
			ufs->ufs_stat_sleep = NULL;
			goto out;
		}
	}

	if (of_find_property(np, "samsung,support-esi", NULL))
		ufs->esi_used = 1;

	if (of_find_property(np, "ufs,affinity-irq", NULL)) {
		ufs->irq_num = of_property_count_u32_elems(np, "ufs,affinity-irq");
		if (ufs->irq_num > 0)
			of_property_read_u32_array(np, "ufs,affinity-irq",
					ufs->irq_mask, ufs->irq_num);
	}

	if (of_find_property(np, "samsung,skip_detect", NULL))
		ufs->skip_detect = 1;

	/* Disable MCQ from dts based on need*/
	if (of_find_property(np, "samsung,mcq-not-supported", NULL))
		ufs->mcq_not_supported = 1;
	/* Enable LSDBS from dts based on need*/
	if (of_find_property(np, "samsung,lsdb-supported", NULL))
		ufs->lsdb_supported = 1;

	if (!ufs->mcq_not_supported) {
		for (i = 0; i < num_possible_cpus(); i++) {
			struct mcq_irq_entry *entry = vendor_irq->entry + i;

			entry->mcq_irq = platform_get_irq(pdev, i + 1);
			entry->num = i;
			if (entry->mcq_irq < 0) {
				dev_err(dev, "there is no MCQ-IRQ[%d]\n", i);
				break;
			}
			hash_add(vendor_irq->hash, &entry->node, entry->mcq_irq);
		}

		for (i = 0; i < num_possible_cpus(); i++) {
			int num;
			struct irq_inform *vendor_irq = &ufs->vendor_irq;
			struct mcq_irq_entry *entry = vendor_irq->entry + i;
			num = __search_hwq_for_irq(vendor_irq, entry->mcq_irq);
			if (num < 0)
				return -ENOENT;
			pr_info("%s: %dth: IRQ = %d, HWQ = %d",	__func__,
					i, entry->mcq_irq, num);
		}
	}
out:
	return ret;
}

static int exynos_ufs_ioremap(struct exynos_ufs *ufs,
				struct platform_device *pdev)
{
	/* Indicators for logs */
	static const char *ufs_region_names[NUM_OF_UFS_MMIO_REGIONS + 1] = {
		"",			/* standard hci */
		"reg_unipro",		/* unipro */
		"reg_ufsp",		/* ufs protector */
		"reg_phy",		/* phy */
		"reg_cport",		/* cport */
		"reg_pcs",
	};
	struct device *dev = &pdev->dev;
	struct resource *res;
	void **p = NULL;
	int i = 0;
	int ret = 0;

	for (i = 1, p = &ufs->reg_unipro;
			i < NUM_OF_UFS_MMIO_REGIONS + 1; i++, p++) {
		res = platform_get_resource(pdev, IORESOURCE_MEM, i);
		if (!res)
			continue;

		*p = devm_ioremap_resource(dev, res);
		if (!*p) {
			ret = -ENOMEM;
			break;
		}
		dev_info(dev, "%-10s 0x%llx\n", ufs_region_names[i], (u64)*p);
	}

	if (ret)
		dev_err(dev, "Fail to ioremap for %s\n",
			ufs_region_names[i]);
	dev_info(dev, "\n");
	return ret;
}

/* sysfs to support utc, eom or whatever */
struct exynos_ufs_sysfs_attr {
	struct attribute attr;
	ssize_t (*show)(struct exynos_ufs *ufs, char *buf,
			exynos_ufs_param_id id);
	int (*store)(struct exynos_ufs *ufs, const char *buf,
			exynos_ufs_param_id id);
	int id;
};

static ssize_t exynos_ufs_sysfs_default_show(struct exynos_ufs *ufs, char *buf,
					     exynos_ufs_param_id id)
{
	return snprintf(buf, PAGE_SIZE, "%u\n", ufs->params[id]);
}

#define UFS_S_RO(_name, _id)						\
	static struct exynos_ufs_sysfs_attr ufs_s_##_name = {		\
		.attr = { .name = #_name, .mode = 0444 },		\
		.id = _id,						\
		.show = exynos_ufs_sysfs_default_show,			\
	}

#define UFS_S_RW(_name, _id)						\
	static struct exynos_ufs_sysfs_attr ufs_s_##_name = {		\
		.attr = { .name = #_name, .mode = 0666 },		\
		.id = _id,						\
		.show = exynos_ufs_sysfs_default_show,			\
	}

#if !IS_ENABLED(CONFIG_SAMSUNG_PRODUCT_SHIP)

UFS_S_RO(eom_version, UFS_S_PARAM_EOM_VER);

#define HOST		0
#define DEVICE		1

#define PA_SCRAMBLING	0x1585
#define PA_PEER_SCRAMBLING 0x155B

static u32 exynos_eom40_pcs_read(struct exynos_ufs *ufs, u32 ofs, u32 lane, int dir)
{
	struct ufs_hba *hba = ufs->hba;
	u32 val = 0;

	ofs =(ofs - RX_EYEMON_CAPA) / 4 + RX_EYEMON_DEVICE_CAPA;
	ufshcd_dme_get_attr(hba, UIC_ARG_MIB(ofs) |
			(RX_EYEMON_DEVICE_LANE_BASE + lane), &val, dir);
	return val;
}

static void exynos_eom40_pcs_write(struct exynos_ufs *ufs, u32 val, u32 ofs,
		u32 lane, int dir)
{
	struct ufs_hba *hba = ufs->hba;

	ofs =(ofs - RX_EYEMON_CAPA) / 4 + RX_EYEMON_DEVICE_CAPA;
	ufshcd_dme_set_attr(hba, UIC_ARG_MIB(ofs) |
			(RX_EYEMON_DEVICE_LANE_BASE + lane),
			ATTR_SET_NOR, val, dir);
}

static int exynos_change_power_mode(struct ufs_hba *hba, struct uic_pwr_mode *pmd)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	int ret = 0;

	/* Unipro Attribute set */
	unipro_writel(handle, pmd->gear, UNIP_PA_RXGEAR); /* PA_RxGear */
	unipro_writel(handle, pmd->gear, UNIP_PA_TXGEAR); /* PA_TxGear */
	unipro_writel(handle, pmd->lane, UNIP_PA_ACTIVERXDATALENS); /* PA_ActiveRxDataLanes */
	unipro_writel(handle, pmd->lane, UNIP_PA_ACTIVETXDATALENS); /* PA_ActiveTxDataLanes */
	unipro_writel(handle, 1, UNIP_PA_RXTERMINATION); /* PA_RxTermination */
	unipro_writel(handle, 1, UNIP_PA_TXTERMINATION); /* PA_TxTermination */
	unipro_writel(handle, pmd->hs_series, UNIP_PA_HSSERIES); /* PA_HSSeries */

	ret = ufshcd_uic_change_pwr_mode(hba,
			(TX_PWRMODE(FAST_MODE) | RX_PWRMODE(FAST_MODE)));
	if (ret)
		dev_err(hba->dev, "%s: failed to change pwr_mode ret %d\n",
				__func__, ret);

	return ret;
}

static int exynos_ufs_eom40_prepare_store(struct exynos_ufs *ufs, const char *buf,
		exynos_ufs_param_id id)
{
	struct uic_pwr_mode *pmd = &ufs->device_pmd_parm;
	struct ufs_hba *hba = ufs->hba;
	struct ufs_eom40_data *data = &ufs->eom;
	int dir, status, lane;
	int ret;

	ret = sscanf(buf, "%d %d %d", &dir, &lane, &status);

	if (dir == HOST) {
		if (!status) {
			ufs_call_cal(ufs, ufs_cal_disable_eom);
			return 0;
		}
	}

	status = exynos_eom40_pcs_read(ufs, RX_EYEMON_CAPA, lane, dir);
	if (!status)
		pr_err("%s: do not support Eye monitor 4.0!!\n", __func__);

	data->t_max_step = exynos_eom40_pcs_read(ufs, RX_EYEMON_T_MAX_STEP_CAPA,
			lane, dir);
	data->t_max_offset = exynos_eom40_pcs_read(ufs, RX_EYEMON_T_MAX_OFFSET_CAPA,
			lane, dir);
	data->v_max_step = exynos_eom40_pcs_read(ufs, RX_EYEMON_V_MAX_STEP_CAPA,
			lane, dir);
	data->v_max_offset = exynos_eom40_pcs_read(ufs, RX_EYEMON_V_MAX_OFFSET_CAPA,
			lane, dir);
	exynos_eom40_pcs_write(ufs, 1, RX_EYEMON_ENABLE, lane, dir);

	if (data->result)
		devm_kfree(ufs->dev, data->result);
	data->result = devm_kcalloc(ufs->dev, (data->t_max_step * 2) *
			(data->v_max_step * 2),	sizeof(struct ufs_eom40_result),
			GFP_KERNEL);

	// unipro power mode chage with ADAPT_INIT
	ufshcd_dme_configure_adapt(hba, pmd->gear, 1);

	// Turn scrambling on if device supports
	ufshcd_dme_get(hba, UIC_ARG_MIB(PA_PEER_SCRAMBLING), &data->scrambling);
	ufshcd_dme_set_attr(hba, UIC_ARG_MIB(PA_SCRAMBLING), ATTR_SET_NOR,
			data->scrambling, HOST);

	ret = exynos_change_power_mode(hba, pmd);
	if (ret) {
		dev_info(ufs->dev, "pmc set fail\n");
		return ret;
	}

	if (dir == HOST) {
		ret = ufs_call_cal(ufs, ufs_cal_enable_eom);
		if (ret)
			return ret;
	}

	return 0;
}

static ssize_t
exynos_ufs_eom40_prepare_show(struct exynos_ufs *ufs, char *buf,
		exynos_ufs_param_id id)
{
	struct ufs_eom40_data *data = &ufs->eom;

	return snprintf(buf, PAGE_SIZE, "%d %d %d %d %d\n",
			data->v_max_step, data->v_max_offset, data->t_max_step,
			data->t_max_offset, data->scrambling);
}

static struct exynos_ufs_sysfs_attr ufs_s_eom40_prepare = {
	.attr = {.name = "ufs_eom40_prepare", .mode = 0644},
	.show = exynos_ufs_eom40_prepare_show,
	.store = exynos_ufs_eom40_prepare_store,
};

static int exynos_ufs_eom40_start_store(struct exynos_ufs *ufs,
				const char *buf, exynos_ufs_param_id id)
{
	struct ufs_vs_handle *handle = &ufs->handle;
	struct uic_pwr_mode *pmd = &ufs->device_pmd_parm;
	struct ufs_hba *hba = ufs->hba;
	int t_setting, v_setting, dir, lane;
	int target_t_cnt = 62;
	int v_phase, v_ref, index;
	struct ufs_eom40_data *data = &ufs->eom;
	int ret;
	u32 reg;
	int v_set, t_set;

	ret = sscanf(buf, "%d %d %d %d", &dir, &lane, &v_phase, &v_set);
	if (!ret)
		return -EINVAL;

	reg = std_readl(handle, REG_INTERRUPT_ENABLE);
	reg &= ~(UIC_POWER_MODE);
	std_writel(handle, reg, REG_INTERRUPT_ENABLE);

	t_set = data->t_max_step;
	for (v_ref = 0; v_ref < data->t_max_step * 2 - 1; v_ref++) {
		if (v_ref / data->t_max_step) {
			t_setting = t_set;
			t_set += 1;
		} else {
			t_setting = t_set | (1 << 6);
			t_set -= 1;
		}

		if (v_phase / data->v_max_step)
			v_setting = v_set | (1 << 6);
		else
			v_setting = v_set;

		exynos_eom40_pcs_write(ufs, target_t_cnt, RX_EYEMON_TARGET_TEST_CNT,
				lane, dir);
		exynos_eom40_pcs_write(ufs, t_setting, RX_EYEMON_T_STEP,
				lane, dir);
		exynos_eom40_pcs_write(ufs, v_setting, RX_EYEMON_V_STEP,
				lane, dir);

		exynos_eom40_pcs_write(ufs, 1, RX_EYEMON_START, lane, dir);

		// Unipro power mode chagne with ADAPT=3
		ufshcd_dme_configure_adapt(hba, pmd->gear, 3);

		ufshcd_dme_set_attr(hba, UIC_ARG_MIB(PA_SCRAMBLING), ATTR_SET_NOR,
				data->scrambling, HOST);
		ufshcd_dme_set_attr(hba, UIC_ARG_MIB(PA_HSSERIES), ATTR_SET_NOR,
				pmd->hs_series, HOST);
		ufshcd_dme_set_attr(hba, UIC_ARG_MIB(PA_TXTERMINATION),
				ATTR_SET_NOR, 0x1, HOST);
		ufshcd_dme_set_attr(hba, UIC_ARG_MIB(PA_RXTERMINATION),
				ATTR_SET_NOR, 0x1, HOST);
		ufshcd_dme_set_attr(hba, UIC_ARG_MIB(PA_TXGEAR), ATTR_SET_NOR,
				pmd->gear, HOST);
		ufshcd_dme_set_attr(hba, UIC_ARG_MIB(PA_RXGEAR), ATTR_SET_NOR,
				pmd->gear, HOST);
		ufshcd_dme_set_attr(hba, UIC_ARG_MIB(PA_ACTIVETXDATALANES),
				ATTR_SET_NOR, pmd->lane, HOST);
		ufshcd_dme_set_attr(hba, UIC_ARG_MIB(PA_ACTIVERXDATALANES),
				ATTR_SET_NOR, pmd->lane, HOST);

		mdelay(1);
		ufshcd_dme_set_attr(hba, UIC_ARG_MIB(PA_PWRMODE), ATTR_SET_NOR,
				(TX_PWRMODE(FAST_MODE) | RX_PWRMODE(FAST_MODE)),
				HOST);

		mdelay(1);
		ufshcd_dme_peer_get(hba, UIC_ARG_MIB(PA_MAXRXHSGEAR), &reg);

		do {
			reg = exynos_eom40_pcs_read(ufs, RX_EYEMON_START, lane, dir);
		} while (reg);
/*
		reg = exynos_eom40_pcs_read(ufs, RX_EYEMON_TARGET_TESTED_CNT |
				lane, dir);
*/
		index = (v_phase * (data->t_max_step * 2)) + v_ref;

		data->result[index].v_phase = v_phase;
		data->result[index].v_ref = v_ref;
		data->result[index].v_err = exynos_eom40_pcs_read(ufs, RX_EYEMON_ERROR_CNT,
				lane, dir);
	}

	reg = std_readl(handle, REG_INTERRUPT_ENABLE);
	reg |= UIC_POWER_MODE;
	std_writel(handle, reg, REG_INTERRUPT_ENABLE);


	return 0;
}

static struct exynos_ufs_sysfs_attr ufs_s_eom40_start = {
	.attr = {.name = "ufs_eom40_start", .mode = 0644},
	.store = exynos_ufs_eom40_start_store,
};

static int exynos_ufs_eom40_get_data_store(struct exynos_ufs *ufs, const char *buf,
		exynos_ufs_param_id id)
{
	struct ufs_eom40_data *data = &ufs->eom;
	int ret;

	ret = sscanf(buf, "%d", &data->start);
	if (!ret)
		return -EINVAL;

	return 0;
}

static ssize_t
exynos_ufs_eom40_get_data_show(struct exynos_ufs *ufs, char *buf,
		exynos_ufs_param_id id)
{
	struct ufs_eom40_data *data = &ufs->eom;
	struct  ufs_eom40_result *result = data->result;
	ssize_t len = 0;
	int i;

	result += (data->start * (data->t_max_step * 2));

	for (i = 0; i < data->t_max_step * 2 - 1; i++) {
		len += snprintf(buf + len, PAGE_SIZE, "%u %u %u\n",
				result->v_phase, result->v_ref, result->v_err);
		result++;
	}

	return len;
}

static struct exynos_ufs_sysfs_attr ufs_s_eom40_get = {
	.attr = {.name = "ufs_eom40_get", .mode = 0644},
	.show = exynos_ufs_eom40_get_data_show,
	.store = exynos_ufs_eom40_get_data_store,
};

static ssize_t
exynos_ufs_sysfs_ufs_eom_show(struct exynos_ufs *ufs, char *buf,
		exynos_ufs_param_id id)
{
	struct ufs_eom_result_s *p;
	int len = 0;
	int i;

	p = ufs->cal_param.eom[ufs->params[UFS_S_PARAM_LANE]];
	p += ufs->params[UFS_S_PARAM_EOM_OFS];

	if (!p)
		return 0;

	for (i = 0; i < EOM_DEF_VREF_MAX; i++) {
		len += snprintf(buf + len, PAGE_SIZE, "%u %u %u\n", p->v_phase,
				p->v_vref, p->v_err);
		p++;
	}

	return len;
}

static int exynos_ufs_sysfs_ufs_eom_store(struct exynos_ufs *ufs,
				const char *buf, exynos_ufs_param_id id)
{
	int value, offset;
	int ret;

	ret = sscanf(buf, "%d %d", &value, &offset);
	if (value >= ufs->num_rx_lanes) {
		dev_err(ufs->dev, "Fail set lane to %u. Its max is %u\n", value,
				ufs->num_rx_lanes);
		return -EINVAL;
	}

	ufs->params[UFS_S_PARAM_LANE] = value;
	ufs->params[UFS_S_PARAM_EOM_OFS] = offset * EOM_DEF_VREF_MAX;

	return 0;
}

static struct exynos_ufs_sysfs_attr ufs_s_ufs_eom = {
	.attr = { .name = "ufs_eom", .mode = 0666 },
	.id = UFS_S_PARAM_LANE,
	.show = exynos_ufs_sysfs_ufs_eom_show,
	.store = exynos_ufs_sysfs_ufs_eom_store,
};

static int exynos_ufs_sysfs_eom_store(struct exynos_ufs *ufs, const char *buf,
				      exynos_ufs_param_id id)
{
	struct ufs_eom_result_s *p;
	int val;
	int i;
	int ret;

	ret = sscanf(buf, "%d", &val);
	if (!ret) {
		ret = -EINVAL;
		goto out;
	}

	if (val) {
		/* allocate memory for eom per lane */
		for (i = 0; i < MAX_LANE; i++) {
			ufs->cal_param.eom[i] =
				devm_kcalloc(ufs->dev, EOM_MAX_SIZE,
						sizeof(struct ufs_eom_result_s),
						GFP_KERNEL);
			p = ufs->cal_param.eom[i];
			if (!p) {
				dev_err(ufs->dev, "Fail to allocate eom data\n");
				goto fail_mem;
			}
		}
	} else {
		goto fail_mem;
	}

	ret = ufs_call_cal(ufs, ufs_cal_eom);
	if (ret) {
		dev_err(ufs->dev, "Fail to store eom data\n");
		goto fail_mem;
	}
	goto out;

fail_mem:
	for (i = 0; i < MAX_LANE; i++) {
		if (ufs->cal_param.eom[i])
			devm_kfree(ufs->dev, ufs->cal_param.eom[i]);
		ufs->cal_param.eom[i] = NULL;
	}

out:
	return ret;
}

static struct exynos_ufs_sysfs_attr ufs_s_eom = {
	.attr = { .name = "eom", .mode = 0222 },
	.store = exynos_ufs_sysfs_eom_store,
};
#endif

static void exynos_mcq_cq_stop(struct ufs_hba *hba)
{
	u32 i;

	for (i = 0; i < hba->nr_hw_queues; i++)
		writel(0, mcq_opr_base(hba, OPR_CQIS, i) + REG_CQIE);
}

static int exynos_ufs_sysfs_mon_store(struct exynos_ufs *ufs, const char *buf,
				      exynos_ufs_param_id id)
{
	struct ufs_vs_handle *handle = &ufs->handle;
	struct ufs_hba *hba = ufs->hba;
	u32 reg;
	int value;
	int ret;

	ret = sscanf(buf, "%d", &value);
	if (!ret)
		return -EINVAL;

	if (value & UFS_S_MON_LV1) {
		/* Trigger HCI error */
		dev_info(ufs->dev, "Interface error test\n");
		unipro_writel(handle, BIT_POS_DBG_DL_RX_INFO_FORCE |
			DL_RX_INFO_TYPE_ERROR_DETECTED | RX_BUFFER_OVERFLOW,
			UNIP_DBG_RX_INFO_CONTROL_DIRECT);

	} else if (value & UFS_S_MON_LV2) {
		/* Block all the interrupts */
		dev_info(ufs->dev, "Device error test\n");

		reg = std_readl(handle, REG_INTERRUPT_ENABLE);
		reg &= ~(UTP_TRANSFER_REQ_COMPL | MCQ_CQ_EVENT_STATUS);
		std_writel(handle, reg, REG_INTERRUPT_ENABLE);

		if (hba->mcq_enabled)
			exynos_mcq_cq_stop(hba);
	} else {
		dev_err(ufs->dev, "Undefined level\n");
		return -EINVAL;
	}

	ufs->params[id] = value;
	return 0;
}

static struct exynos_ufs_sysfs_attr ufs_s_monitor = {
	.attr = { .name = "monitor", .mode = 0666 },
	.id = UFS_S_PARAM_MON,
	.show = exynos_ufs_sysfs_default_show,
	.store = exynos_ufs_sysfs_mon_store,
};

static ssize_t exynos_ufs_sysfs_show_h8_delay(struct exynos_ufs *ufs,
					      char *buf, exynos_ufs_param_id id)
{
	return snprintf(buf, PAGE_SIZE, "%lu\n", ufs->hba->clk_gating.delay_ms);
}

static struct exynos_ufs_sysfs_attr ufs_s_h8_delay_ms = {
	.attr = { .name = "h8_delay_ms", .mode = 0666 },
	.id = UFS_S_PARAM_H8_D_MS,
	.show = exynos_ufs_sysfs_show_h8_delay,
};

static ssize_t exynos_ufs_sysfs_show_ah8_cnt(struct exynos_ufs *ufs,
					      char *buf, exynos_ufs_param_id id)
{
	return snprintf(buf, PAGE_SIZE, "AH8_Enter_cnt: %d, AH8_Exit_cnt: %d\n",
			ufs->hibern8_enter_cnt, ufs->hibern8_exit_cnt);
}

static struct exynos_ufs_sysfs_attr ufs_s_ah8_cnt = {
	.attr = { .name = "ah8_cnt_show", .mode = 0666 },
	.show = exynos_ufs_sysfs_show_ah8_cnt,
};

/* Convert Auto-Hibernate Idle Timer register value to microseconds */
static int exynos_ufs_ahit_to_us(u32 ahit)
{
	int timer = FIELD_GET(UFSHCI_AHIBERN8_TIMER_MASK, ahit);
	int scale = FIELD_GET(UFSHCI_AHIBERN8_SCALE_MASK, ahit);

	for (; scale > 0; --scale)
		timer *= UFSHCI_AHIBERN8_SCALE_FACTOR;

	return timer;
}

/* Convert microseconds to Auto-Hibernate Idle Timer register value */
static u32 exynos_ufs_us_to_ahit(unsigned int timer)
{
	unsigned int scale;

	for (scale = 0; timer > UFSHCI_AHIBERN8_TIMER_MASK; ++scale)
		timer /= UFSHCI_AHIBERN8_SCALE_FACTOR;

	return FIELD_PREP(UFSHCI_AHIBERN8_TIMER_MASK, timer) |
	       FIELD_PREP(UFSHCI_AHIBERN8_SCALE_MASK, scale);
}

static ssize_t exynos_ufs_auto_hibern8_show(struct exynos_ufs *ufs,
					    char *buf, exynos_ufs_param_id id)
{
	u32 ahit;
	struct ufs_hba *hba = ufs->hba;

	if (!ufshcd_is_auto_hibern8_supported(hba))
		return -EOPNOTSUPP;

	pm_runtime_get_sync(hba->dev);
	ufshcd_hold(hba);
	ahit = ufshcd_readl(hba, REG_AUTO_HIBERNATE_IDLE_TIMER);
	ufshcd_release(hba);
	pm_runtime_put_sync(hba->dev);

	return scnprintf(buf, PAGE_SIZE, "%d\n", exynos_ufs_ahit_to_us(ahit));
}

static int exynos_ufs_auto_hibern8_store(struct exynos_ufs *ufs, const char *buf,
					     exynos_ufs_param_id id)
{
	struct ufs_hba *hba = ufs->hba;
	int value;
	int ret;

	ret = sscanf(buf, "%d", &value);
	if (!ret)
		return -EINVAL;

	if (!ufshcd_is_auto_hibern8_supported(hba))
		return -EOPNOTSUPP;

	if (value > UFSHCI_AHIBERN8_MAX)
		return -EINVAL;

	ufshcd_auto_hibern8_update(hba, exynos_ufs_us_to_ahit(value));

	return 0;
}

static struct exynos_ufs_sysfs_attr ufs_s_auto_hibern8 = {
	.attr = {.name = "auto_hibern8", .mode = 0666},
	.show = exynos_ufs_auto_hibern8_show,
	.store = exynos_ufs_auto_hibern8_store,
};

static ssize_t exynos_ufs_update_cal_show(struct exynos_ufs *ufs, char *buf,
					     exynos_ufs_param_id id)
{
	struct ufs_cal_param *p = &ufs->cal_param;

	if (!p)
		return -EINVAL;

	return scnprintf(buf, PAGE_SIZE, "read cal addr: %#x, value: %#x\n",
			p->addr, p->value);
}

static int exynos_ufs_update_cal_store(struct exynos_ufs *ufs, const char *buf,
					     exynos_ufs_param_id id)
{
	struct ufs_vs_handle *handle = &ufs->handle;
	struct ufs_cal_param *p = &ufs->cal_param;
	char cmd[7];
	u32 addr, value;
	int ret;

	ret = sscanf(buf, "%6s %x %x", cmd, &addr, &value);
	if (!ret)
		return -EINVAL;

	/*
	 * Only for following values are allowed to be changed
	 * Tx deemp, Tx Amplitude, Rx Rs, Rx Cs
	 */
	if (addr != 0x1054 && addr != 0x101C && addr != 0x19B0 && addr != 0x1370)
		return -EINVAL;

	if (!strcmp("write", cmd)) {
		p->addr = addr;
		p->value = value;

		ret = ufs_call_cal(ufs, ufs_cal_store);
		if (ret)
			return -EINVAL;

		if (ufs->always_on) {
			ret = ufs_call_cal(ufs, ufs_cal_snr_store);
			if (ret)
				return -EINVAL;
		}
	} else if (!strcmp("read", cmd)) {
		p->addr = addr;


		ret = ufs_call_cal(ufs, ufs_cal_show);
		if (ret)
			return -EINVAL;

		pr_info("%s: read cal addr: %#x, value: %#x\n", __func__,
				p->addr, p->value);

		if (ufs->always_on) {
			ret = ufs_call_cal(ufs, ufs_cal_snr_show);
			if (ret)
				return -EINVAL;

			pr_info("%s: read snr_cal addr: %#x, value: %#x\n",
				__func__, p->addr, p->value);
		}
	} else if (!strcmp("reinit", cmd)) {
		unipro_writel(handle, BIT_POS_DBG_DL_RX_INFO_FORCE |
			DL_RX_INFO_TYPE_ERROR_DETECTED | RX_BUFFER_OVERFLOW,
			UNIP_DBG_RX_INFO_CONTROL_DIRECT);

	} else {
		pr_err("%s: not define cmd!!\n", __func__);
		return -EINVAL;
	}

	return 0;
}

static struct exynos_ufs_sysfs_attr ufs_s_update_cal = {
	.attr = { .name ="update_cal", .mode = 0666 },
	.show = exynos_ufs_update_cal_show,
	.store = exynos_ufs_update_cal_store,
};

static void exynos_ufs_release(struct ufs_hba *hba)
{
	if (!ufshcd_is_clkgating_allowed(hba))
		return;

	hba->clk_gating.active_reqs--;

	if (hba->clk_gating.active_reqs || hba->clk_gating.is_suspended ||
	    hba->ufshcd_state != UFSHCD_STATE_OPERATIONAL ||
	    hba->outstanding_tasks ||
	    hba->active_uic_cmd || hba->uic_async_done ||
	    hba->clk_gating.state == CLKS_OFF)
		return;

	hba->clk_gating.state = REQ_CLKS_OFF;
	queue_delayed_work(hba->clk_gating.clk_gating_workq,
			   &hba->clk_gating.gate_work,
			   msecs_to_jiffies(hba->clk_gating.delay_ms));
}

static ssize_t exynos_ufs_clkgate_enable_show(struct exynos_ufs *ufs,
					      char *buf, exynos_ufs_param_id id)
{
	struct ufs_hba *hba = ufs->hba;

	return snprintf(buf, PAGE_SIZE, "%d\n", hba->clk_gating.is_enabled);
}

static int exynos_ufs_clkgate_enable_store(struct exynos_ufs *ufs, const char *buf,
						exynos_ufs_param_id id)
{
	struct ufs_hba *hba = ufs->hba;
	unsigned long flags;
	int value;
	int ret;

	ret = sscanf(buf, "%d", &value);
	if (!ret)
		return -EINVAL;

	spin_lock_irqsave(hba->host->host_lock, flags);
	if (value == hba->clk_gating.is_enabled)
		goto out;

	if (value)
		exynos_ufs_release(hba);
	else
		hba->clk_gating.active_reqs++;

	hba->clk_gating.is_enabled = value;
out:
	spin_unlock_irqrestore(hba->host->host_lock, flags);
	return 0;
}

static struct exynos_ufs_sysfs_attr ufs_s_clkgate_enable = {
	.attr = {.name = "clkgate_enable", .mode = 0644},
	.show = exynos_ufs_clkgate_enable_show,
	.store = exynos_ufs_clkgate_enable_store,
};

static ssize_t ufs_exynos_gear_scale_show(struct exynos_ufs *ufs, char *buf,
		exynos_ufs_param_id id)
{
	struct ufs_perf *perf = ufs->perf;
	struct uic_pwr_mode *pmd = &ufs->device_pmd_parm;

	if (perf == NULL)
		return snprintf(buf, PAGE_SIZE, "%d\n", -EINVAL);

	if (!perf->gear_scale_sup)
		return snprintf(buf, PAGE_SIZE, "%s\n", "not supported");

	return snprintf(buf, PAGE_SIZE, "%s[%d]\n",
			perf->exynos_gear_scale? "enabled" : "disabled",
			pmd->gear);
}

static int ufs_exynos_gear_scale_store(struct exynos_ufs *ufs, const char *buf,
		exynos_ufs_param_id id)
{
	struct ufs_perf *perf = ufs->perf;
	struct ufs_perf_gearscale *gear = &perf->gearscale;
	int value;
	int ret;

	if (perf == NULL || !perf->gear_scale_sup)
		return -EINVAL;

	ret = sscanf(buf, "%d", &value);
	if (!ret)
		return -EINVAL;

	if (!value) gear->active_cnt++;
	else gear->active_cnt--;

	if (gear->active_cnt < 0)
		gear->active_cnt = 0;

	ret = ufs_perf_request_boost_mode(&gear->gear_scale_rq,
			(gear->active_cnt > 0) ? REQUEST_BOOST : REQUEST_NORMAL);

	if (!value && (gear->active_cnt == 1))
		mod_timer(&gear->boost_timer, jiffies
				+ msecs_to_jiffies(30 * 60 * 1000));
	else if (gear->active_cnt == 0)
		del_timer(&gear->boost_timer);

	return ret;
}

static struct exynos_ufs_sysfs_attr ufs_s_gear_scale = {
	.attr = { .name = "gear_scale", .mode = 0666 },
	.store = ufs_exynos_gear_scale_store,
	.show = ufs_exynos_gear_scale_show,
};

const static struct attribute *ufs_s_sysfs_attrs[] = {
#if !IS_ENABLED(CONFIG_SAMSUNG_PRODUCT_SHIP)
	&ufs_s_eom_version.attr,
	&ufs_s_ufs_eom.attr,
	&ufs_s_eom.attr,
	&ufs_s_eom40_get.attr,
	&ufs_s_eom40_start.attr,
	&ufs_s_eom40_prepare.attr,
#endif
	&ufs_s_h8_delay_ms.attr,
	&ufs_s_monitor.attr,
	&ufs_s_auto_hibern8.attr,
	&ufs_s_clkgate_enable.attr,
	&ufs_s_ah8_cnt.attr,
	&ufs_s_gear_scale.attr,
	&ufs_s_update_cal.attr,
	NULL,
};

static ssize_t exynos_ufs_sysfs_show(struct kobject *kobj,
				     struct attribute *attr, char *buf)
{
	struct exynos_ufs *ufs = container_of(kobj,
			struct exynos_ufs, sysfs_kobj);
	struct exynos_ufs_sysfs_attr *param = container_of(attr,
			struct exynos_ufs_sysfs_attr, attr);

	if (!param->show) {
		dev_err(ufs->dev, "Fail to show thanks to no existence of show\n");
		return 0;
	}

	return param->show(ufs, buf, param->id);
}

static ssize_t exynos_ufs_sysfs_store(struct kobject *kobj,
				      struct attribute *attr,
				      const char *buf, size_t length)
{
	struct exynos_ufs *ufs = container_of(kobj,
			struct exynos_ufs, sysfs_kobj);
	struct exynos_ufs_sysfs_attr *param = container_of(attr,
			struct exynos_ufs_sysfs_attr, attr);
	int ret = 0;

	if (!param->store)
		return length;

	ret = param->store(ufs, buf, param->id);
	return (ret == 0) ? length : (ssize_t)ret;
}

static const struct sysfs_ops exynos_ufs_sysfs_ops = {
	.show	= exynos_ufs_sysfs_show,
	.store	= exynos_ufs_sysfs_store,
};

static struct kobj_type ufs_s_ktype = {
	.sysfs_ops	= &exynos_ufs_sysfs_ops,
	.release	= NULL,
};

static int exynos_ufs_sysfs_init(struct exynos_ufs *ufs)
{
	int error = -ENOMEM;

	/* create a path of /sys/kernel/ufs_x */
	kobject_init(&ufs->sysfs_kobj, &ufs_s_ktype);
	error = kobject_add(&ufs->sysfs_kobj, kernel_kobj, "ufs");
	if (error) {
		dev_err(ufs->dev, "Fail to register sysfs directory: %d\n",
				error);
		goto fail_kobj;
	}

	/* create attributes */
	error = sysfs_create_files(&ufs->sysfs_kobj, ufs_s_sysfs_attrs);
	if (error) {
		dev_err(ufs->dev, "Fail to create sysfs files: %d\n", error);
		goto fail_kobj;
	}

	/*
	 * Set sysfs params by default. The values could change or
	 * initial configuration could be done elsewhere in the future.
	 *
	 * As for eom_version, you have to move it to store a value
	 * from device tree when eom code is revised, even though I expect
	 * it's not gonna to happen.
	 */
	ufs->params[UFS_S_PARAM_EOM_VER] = 0;
	ufs->params[UFS_S_PARAM_MON] = 0;
	ufs->params[UFS_S_PARAM_H8_D_MS] = 8;

	return 0;

fail_kobj:
	kobject_put(&ufs->sysfs_kobj);
	return error;
}

static inline void exynos_ufs_sysfs_exit(struct exynos_ufs *ufs)
{
	kobject_put(&ufs->sysfs_kobj);
}

static void __ufs_resume_async(struct work_struct *work)
{
	struct exynos_ufs *ufs =
		container_of(work, struct exynos_ufs, resume_work);
	struct ufs_hba *hba = ufs->hba;

	/* to block incoming commands prior to completion of resuming */
	hba->ufshcd_state = UFSHCD_STATE_RESET;
	ufshcd_system_resume(hba->dev);
}

static int exynos_ufs_itmon_notifier(struct notifier_block *nb,
		unsigned long action, void *nb_data)
{
	struct exynos_ufs *ufs = container_of(nb, struct exynos_ufs, itmon_nb);
	struct ufs_hba *hba = ufs->hba;
	struct itmon_notifier *itmon_data = nb_data;
	int size;

	if (IS_ERR_OR_NULL(itmon_data))
		return NOTIFY_DONE;

	size = sizeof("UFS") - 1;
	if ((itmon_data->master && !strncmp("UFS", itmon_data->master, size)) ||
			(itmon_data->dest && !strncmp("UFS", itmon_data->dest,
				size))) {
		exynos_ufs_dump_debug_info(hba);
	}

	return NOTIFY_DONE;
}

static int exynos_ufs_pm_notifier(struct notifier_block *nb,
		unsigned long pm_event, void *v)
{
	struct exynos_ufs *ufs= container_of(nb, struct exynos_ufs, pm_nb);
	struct ufs_hba *hba = ufs->hba;

	switch (pm_event) {
	case PM_SUSPEND_PREPARE:
		pr_info("%s: suspend prepare\n", __func__);
		ufs->pm_state = UFS_PM_SUSPEND_PREPARE;
		if (!hba->mcq_enabled && ufs->irq_affinity > 0)
			irq_set_affinity_hint(hba->irq, cpumask_of(0));
		break;

	case PM_POST_SUSPEND:
		pr_info("%s: post suspend\n", __func__);
		ufs->pm_state = UFS_PM_NORMAL;
		if (!hba->mcq_enabled && ufs->irq_affinity > 0)
			irq_set_affinity_hint(hba->irq, cpumask_of(ufs->irq_affinity));
		break;
	}

	return NOTIFY_OK;
}

static int exynos_ufs_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct exynos_ufs *ufs;
	struct ufs_cal_param *p;
	int ret;

	dev_info(dev, "%s: start\n", __func__);
	dev_info(dev, "===============================\n");

	/* allocate memory */
	ufs = devm_kzalloc(dev, sizeof(*ufs), GFP_KERNEL);
	if (!ufs) {
		ret = -ENOMEM;
		goto out;
	}
	ufs->dev = dev;
	dev->platform_data = ufs;

	/* remap regions */
	ret = exynos_ufs_ioremap(ufs, pdev);
	if (ret)
		goto out;

	ufs_map_vs_regions(ufs);

	/* populate device tree nodes */
	ret = exynos_ufs_populate_dt(dev, ufs);
	if (ret) {
		dev_err(dev, "Fail to get dt info.\n");
		return ret;
	}

	/* init cal */
	ufs->cal_param.handle = &ufs->handle;
	ret = ufs_call_cal(ufs, ufs_cal_init);
	if (ret)
		return ret;

	if (ufs->always_on)
		ufs_call_cal(ufs, ufs_cal_snr_init);

	dev_info(dev, "===============================\n");
	pr_info("## UFS Cal info: %s ##\n", UFS_CAL_VER);

	/* idle ip nofification for SICD, disable by default */
	ufs->idle_ip_index = exynos_get_idle_ip_index(dev_name(ufs->dev), 1);
	__sicd_ctrl(ufs, true);

	/* register pm qos knobs */
	exynos_pm_qos_add_request(&ufs->pm_qos_int,
				PM_QOS_DEVICE_THROUGHPUT, 0);
	/* init dbg */
	exynos_ufs_init_mem_log(pdev);
	ret = exynos_ufs_init_dbg(&ufs->handle, dev->of_node);
	if (ret)
		return ret;

	/* store ufs host symbols to analyse later */
	ufs_host_backup = ufs;

	/* init sysfs */
	exynos_ufs_sysfs_init(ufs);

	/* init specific states */
	ufs->h_state = H_DISABLED;
	ufs->c_state = C_OFF;

#if IS_ENABLED(CONFIG_SEC_UFS_FEATURE)
	ufs_sec_init_logging();
#endif

	/* async resume */
	INIT_WORK(&ufs->resume_work, __ufs_resume_async);

	/* init vcc-off timestamp */
	ufs->vcc_off_time = -1LL;

	/* register vendor hooks: compl_commmand, etc */
	exynos_ufs_register_vendor_hooks();

	/* add itmon notifier */
	ufs->itmon_nb.notifier_call = exynos_ufs_itmon_notifier;
	itmon_notifier_chain_register(&ufs->itmon_nb);

	// save&restore
	p = &ufs->cal_param;
	p->vops = &exynos_cal_ops;
	if (ufs->always_on) {
		unsigned long value;
		int i;

		// have to add save register func using cal
		ret = exynos_smc_readsfr(EXYNOS_PHY_BIAS, &p->m_phy_bias);
		if (ret)
			pr_err("%s: Fail to smc call[%d]", __func__, ret);

		for (i = 0; i < EXYNOS_PMA_OTP_SIZE; i += 4) {
			ret = exynos_smc_readsfr(EXYNOS_PMA_OTP + i, &value);
			if (ret) {
				pr_err("%s: Fail to smc call otp[%d]", __func__, ret);
				return ret;
			}

			p->pma_otp[i] = (u8)FIELD_GET(0xFF, value);
			p->pma_otp[i + 1] = (u8)FIELD_GET(0xFF00, value);
			p->pma_otp[i + 2] = (u8)FIELD_GET(0xFF0000, value);
			p->pma_otp[i + 3] = (u8)FIELD_GET(0xFF000000, value);
		}

		// mphy off with save&restore
		p->snr_phy_power_on = false;

		// save output state to high
		p->save_and_restore_mode = SAVE_MODE;
		exynos_ufs_ctrl_gpio(p);
		p->save_and_restore_mode = RESTORE_MODE;
		exynos_ufs_ctrl_gpio(p);
		p->save_and_restore_mode = 0;
	}

	ufs->need_dump = false;
	ufs->saved_uic_error = 0;

	/* register pm notifier */
	ufs->pm_nb.notifier_call = exynos_ufs_pm_notifier;
	register_pm_notifier(&ufs->pm_nb);

	/* go to core driver through the glue driver */
	ret = ufshcd_pltfrm_init(pdev, &exynos_ufs_ops);
	if (ret) {
		dev_err(dev, "%s: pltfrm_init failed %d\n", __func__, ret);
		goto out;
	}

	if (!(ufs->hba->mcq_enabled) && (ufs->irq_affinity > 0)) {
		 irq_set_affinity_hint(ufs->hba->irq, cpumask_of(ufs->irq_affinity));
	}

out:
	return ret;
}

static void exynos_ufs_remove(struct platform_device *pdev)
{
	struct exynos_ufs *ufs = dev_get_platdata(&pdev->dev);
	struct ufs_hba *hba =  platform_get_drvdata(pdev);

	exynos_ufs_sysfs_exit(ufs);

	disable_irq(hba->irq);
	ufshcd_remove(hba);
	if (ufs->esi_enabled)
		platform_device_msi_free_irqs_all(hba->dev);

	exynos_pm_qos_remove_request(&ufs->pm_qos_int);

	unregister_pm_notifier(&ufs->pm_nb);
	/* performance */
	if (ufs->perf)
		ufs_perf_exit(ufs->perf);

	exynos_ufs_ctrl_phy_pwr(ufs, false);

#if IS_ENABLED(CONFIG_SEC_UFS_FEATURE)
	ufs_sec_remove_features(hba);
#endif
}

static void exynos_ufs_shutdown(struct platform_device *pdev)
{
	struct exynos_ufs *ufs = dev_get_platdata(&pdev->dev);
	struct ufs_hba *hba;

	pr_info("%s: +++\n", __func__);

	hba = (struct ufs_hba *)platform_get_drvdata(pdev);

	hba->ufshcd_state = UFSHCD_STATE_ERROR;

	if (ufs->perf)
		ufs_perf_exit(ufs->perf);

	pr_info("%s: ---\n", __func__);
}

static const struct dev_pm_ops exynos_ufs_dev_pm_ops = {
	SET_SYSTEM_SLEEP_PM_OPS(exynos_ufs_suspend, exynos_ufs_resume)
	.prepare	 = ufshcd_suspend_prepare,
	.complete	 = ufshcd_resume_complete,
};

static const struct of_device_id exynos_ufs_match[] = {
	{ .compatible = "samsung,exynos-ufs", },
	{},
};
MODULE_DEVICE_TABLE(of, exynos_ufs_match);

static struct platform_driver exynos_ufs_driver = {
	.driver = {
		.name = "exynos-ufs",
		.owner = THIS_MODULE,
		.pm = &exynos_ufs_dev_pm_ops,
		.of_match_table = exynos_ufs_match,
		.suppress_bind_attrs = true,
	},
	.probe = exynos_ufs_probe,
	.remove = exynos_ufs_remove,
	.shutdown = exynos_ufs_shutdown,
};

module_platform_driver(exynos_ufs_driver);
MODULE_DESCRIPTION("Exynos Specific UFSHCI driver");
MODULE_AUTHOR("Seungwon Jeon <tgih.jun@samsung.com>");
MODULE_AUTHOR("Kiwoong Kim <kwmad.kim@samsung.com>");
MODULE_LICENSE("GPL");

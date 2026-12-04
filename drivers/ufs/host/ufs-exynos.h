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

#ifndef _UFS_EXYNOS_H_
#define _UFS_EXYNOS_H_

#include <soc/samsung/exynos_pm_qos.h>
#include <linux/platform_device.h>
#include <ufs/ufshcd.h>
#include "exynos-cal.h"
#include "ufs-vs-regs.h"

#if IS_ENABLED(CONFIG_EXYNOS_ITMON)
#include <soc/samsung/exynos/exynos-itmon.h>
#endif
#include <linux/hashtable.h>

#define EOM_DEF_VREF_MAX	256

#define H8T_GRANULARITY		100

/* inject an error to RX */
#define BIT_POS_DBG_DL_RX_INFO_TYPE	18
#define BIT_POS_DBG_DL_RX_INFO_FORCE	(1 << 28)
#define RX_BUFFER_OVERFLOW		(1 << 15)
#define DL_RX_INFO_TYPE_ERROR_DETECTED  (21 << BIT_POS_DBG_DL_RX_INFO_TYPE)

struct ext_cxt {
	u32 offset;
	u32 mask;
	u32 val;
};

/*
 * H_UTP_BOOST and H_FATAL_ERR arn't in here because they were just
 * defined to enable some callback functions explanation.
 */
typedef enum {
	H_DISABLED = 0,
	H_RESET = 1,
	H_LINK_UP = 2,
	H_LINK_BOOST = 3,
	H_TM_BUSY = 4,
	H_REQ_BUSY = 5,
	H_HIBERN8 = 6,
	H_SUSPEND = 7,
} exynos_host_state;

typedef enum {
	C_OFF = 0,
	C_ON,
} exynos_clk_state;

typedef enum {
	UFS_S_PARAM_EOM_VER = 0,
	UFS_S_PARAM_EOM_SZ,
	UFS_S_PARAM_EOM_OFS,
	UFS_S_PARAM_LANE,
	UFS_S_PARAM_H8_D_MS,
	UFS_S_PARAM_MON,
	UFS_S_PARAM_NUM,
} exynos_ufs_param_id;

typedef enum {
	UFS_STATE_AH8,
	UFS_STATE_IDLE,
} exynos_ufs_ah8_state;

struct ufs_eom40_result {
	u32 v_phase;
	u32 v_ref;
	u32 v_err;
};

struct ufs_eom40_data {
	int v_max_step;
	int v_max_offset;
	int t_max_step;
	int t_max_offset;
	int scrambling;

	int start;
	int end;

	struct ufs_eom40_result *result;
};

#define MAX_IRQ         16
struct mcq_irq_entry {
	struct hlist_node node;
	int mcq_irq;
	int num;
};

struct irq_inform {
	int num;
	DECLARE_HASHTABLE(hash, 6);
	struct mcq_irq_entry entry[MAX_IRQ];
};

struct exynos_ia_group {
	u32 enable;
	u32 cfg;
};

typedef enum {
	UFS_PM_NORMAL = 0,
	UFS_PM_SUSPEND_PREPARE,
} ufs_pm_state;

/* UFSHCD UIC layer error flags */
enum {
	UFS_EXYNOS_UIC_DL_PA_INIT_ERROR = (1 << 0), /* Data link layer error */
	UFS_EXYNOS_UIC_DL_NAC_RECEIVED_ERROR = (1 << 1), /* Data link layer error */
	UFS_EXYNOS_UIC_DL_TCx_REPLAY_ERROR = (1 << 2), /* Data link layer error */
	UFS_EXYNOS_UIC_NL_ERROR = (1 << 3), /* Network layer error */
	UFS_EXYNOS_UIC_TL_ERROR = (1 << 4), /* Transport Layer error */
	UFS_EXYNOS_UIC_DME_ERROR = (1 << 5), /* DME error */
	UFS_EXYNOS_UIC_PA_GENERIC_ERROR = (1 << 6), /* Generic PA error */
};

#define MAX_IRQ         16

struct exynos_ufs {
	struct device *dev;
	struct ufs_hba *hba;

	/*
	 * Do not change the order of iomem variables.
	 * Standard HCI regision is populated in core driver.
	 */
	void __iomem *reg_unipro;		/* unipro */
	void __iomem *reg_ufsp;			/* ufs protector */
	void __iomem *reg_phy;			/* phy */
	void __iomem *reg_cport;		/* cport */
	void __iomem *reg_pcs;			/* pcs */
#define NUM_OF_UFS_MMIO_REGIONS 5

	/*
	 * Do not change the order of remap variables.
	 */
	struct regmap *regmap_sys;		/* io coherency */
	struct ext_cxt cxt_phy_iso;
	struct ext_cxt cxt_phy_pwr_off;
	struct ext_cxt cxt_iocc;
	struct ext_cxt cxt_pad_ret;
	bool is_dma_coherent;

	/*
	 * Do not change the order of clock variables
	 */
	struct clk *clk_hci;
	struct clk *clk_unipro;
	u32 mclk_gear5;

	/* exynos specific state */
	exynos_host_state h_state;
	exynos_host_state h_state_prev;
	exynos_clk_state c_state;

	unsigned long mclk_rate;

	int num_rx_lanes;
	int num_tx_lanes;

	struct uic_pwr_mode hci_pmd_parm;
	struct uic_pwr_mode device_pmd_parm;

	/* Support system power mode */
	int idle_ip_index;

	/* PM QoS for stability, not for performance */
	struct exynos_pm_qos_request	pm_qos_int;

#define LEN_OF_INT_TABLE 20
	s32 pm_qos_int_value[LEN_OF_INT_TABLE];

	/* cal */
	struct ufs_cal_param	cal_param;
	struct ufs_eom40_data	eom;

	/* performance */
	void *perf;
	struct ufs_vs_handle handle;

	u32 available_lane_rx;
	u32 available_lane_tx;

	/*
	 * This variable is to make UFS driver's operations change
	 * for specific purposes, e.g. unit test cases, or report
	 * some information to user land.
	 */
	u32 params[UFS_S_PARAM_NUM];

	/* sysfs */
	struct kobject sysfs_kobj;

	/* async resume */
	struct work_struct resume_work;
	int tm_tag;

	u32 ah8_ahit;
	bool ah8_by_h8;

	u32 hibern8_state;
	u32 hibern8_enter_cnt;
	u32 hibern8_exit_cnt;

	/* As pmic ldo drop rate is slow, need to track of
	   device LDO off timestamp */
	s64 vcc_off_time;

	/* flag for runtime */
	unsigned long flag;
#define EXYNOS_UFS_BIT_DBG_DUMP			(0)

	/* cache of hardware contents */
	unsigned long nexus;

	bool ecs_enabled;
	bool always_on;
	struct pinctrl *pinctrl;
	struct pinctrl_state *ufs_stat_wakeup;
	struct pinctrl_state *ufs_stat_sleep;

	struct notifier_block itmon_nb;

	struct irq_inform vendor_irq;
	u32 irq_affinity;

	ufs_pm_state pm_state;
	struct notifier_block pm_nb;

	bool esi_used;
	bool esi_enabled;

	u32 saved_uic_error;
	bool need_dump;

	u32 irq_num;
	u32 irq_mask[MAX_IRQ];

	u32 mcq_not_supported;
	u32 lsdb_supported;

	bool skip_detect;
};

static inline struct exynos_ufs *to_exynos_ufs(struct ufs_hba *hba)
{
	return dev_get_platdata(hba->dev);
}

static inline u32 __get_upmcrs(struct exynos_ufs *ufs)
{
	return (std_readl(&ufs->handle, REG_CONTROLLER_STATUS) >> 8) & 0x7;
}

#ifdef CONFIG_SCSI_UFS_EXYNOS_FMP
void exynos_ufs_fmp_init(struct ufs_hba *hba);
void exynos_ufs_fmp_resume(struct ufs_hba *hba);
void exynos_ufs_fmp_enable(struct ufs_hba *hba);
#ifdef CONFIG_KEYS_IN_CUSTOM_KEYSLOT
int exynos_ufs_fmp_program_key(struct ufs_hba *hba,
				const union ufs_crypto_cfg_entry *cfg, int slot);
#else
#define exynos_ufs_fmp_program_key NULL
#endif
#ifndef CONFIG_KEYS_IN_PRDT
void exynos_ufs_fmp_hba_start(struct ufs_hba *hba);
#else
static inline void exynos_ufs_fmp_hba_start(struct ufs_hba *hba)
{
}
#endif
#else  /* !CONFIG_SCSI_UFS_EXYNOS_FMP */
static inline void exynos_ufs_fmp_init(struct ufs_hba *hba)
{
}
static inline void exynos_ufs_fmp_resume(struct ufs_hba *hba)
{
}
static inline void exynos_ufs_fmp_enable(struct ufs_hba *hba)
{
}
static inline void exynos_ufs_fmp_hba_start(struct ufs_hba *hba)

{
}
#define exynos_ufs_fmp_program_key NULL
#endif /* ONFIG_SCSI_UFS_EXYNOS_FMP */

#if IS_ENABLED(CONFIG_SCSI_UFS_EXYNOS_SRPMB)
int exynos_ufs_srpmb_config(struct ufs_hba *hba);
struct ufs_hba *exynos_ufs_get_ufs_hba(void);
struct scsi_device *exynos_ufs_get_wlun_sdev(void);
#else
static inline int exynos_ufs_srpmb_config(struct ufs_hba *hba)
{
	return -1;
}
static inline struct ufs_hba *exynos_ufs_get_ufs_hba(void)
{
	return NULL;
}
static inline struct scsi_device *exynos_ufs_get_wlun_sdev(void)
{
	return NULL;
}
#endif
int exynos_ufs_check_ah8_fsm_state(struct ufs_hba *hba, u32 state);
int ufs_call_cal(struct exynos_ufs *ufs, void *func);
#endif /* _UFS_EXYNOS_H_ */

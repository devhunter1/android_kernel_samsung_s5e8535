/* SPDX-License-Identifier: GPL-2.0 */
/*
 * PCIe host controller driver for Samsung EXYNOS SoCs
 *
 * Copyright (C) 2019 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __PCIE_EXYNOS_RC_H
#define __PCIE_EXYNOS_RC_H

#include <linux/device.h>
#include <linux/interrupt.h>
#include <linux/kfifo.h>
#include <soc/samsung/exynos/memlogger.h>
#include <soc/samsung/exynos/debug-snapshot.h>
#include "pcie-designware.h"

/* PCIe ELBI registers */
#define PCIE_IRQ0			0x000
#define IRQ_INTA_ASSERT			(0x1 << 14)
#define IRQ_INTB_ASSERT			(0x1 << 16)
#define IRQ_INTC_ASSERT			(0x1 << 18)
#define IRQ_INTD_ASSERT			(0x1 << 20)
#define IRQ_RADM_PM_TO_ACK              (0x1 << 29)
#define IRQ_AER_RC_ERR_MSI		(0x1 << 3)
#define IRQ_SYS_ERR_RC			(0x1 << 7)
#define IRQ_CORRECTABLE_ERR		(0x1 << 12)
#define IRQ_FATAL_ERR			(0x1 << 13)
#define IRQ_NONFATAL_ERR		(0x1 << 27)
#define PCIE_IRQ1			0x004
#define IRQ_LINK_DOWN			(0x1 << 10)
#define PCIE_IRQ2			0x008
#define IRQ_MSI_FALLING_ASSERT		(0x1 << 16)
#define IRQ_MSI_RISING_ASSERT		(0x1 << 17)
#define IRQ_MSI_LEVEL			(0x1 << 20)
#define IRQ_RADM_CPL_TIMEOUT		(0x1 << 24)
#define PCIE_IRQ0_EN			0x010
#define PCIE_IRQ1_EN			0x014
#define IRQ_LINKDOWN_ENABLE_EVT1_1	(0x1 << 10)
#define PCIE_IRQ2_EN			0x018
#define IRQ_LINKDOWN_ENABLE		(0x1 << 14)
#define IRQ_MSI_CTRL_EN_FALLING_EDG	(0x1 << 16)
#define IRQ_MSI_CTRL_EN_RISING_EDG	(0x1 << 17)
#define IRQ_MSI_CTRL_EN_LEVEL		(0x1 << 20)
#define PCIE_APP_LTSSM_ENABLE		0x054
#define PCIE_ELBI_LTSSM_DISABLE		0x0
#define PCIE_ELBI_LTSSM_ENABLE		0x1
#define PCIE_APP_REQ_EXIT_L1		0x06C
#define XMIT_PME_TURNOFF		0x118
#define PCIE_ELBI_RDLH_LINKUP		0x2C8
#define PCIE_CXPL_DEBUG_INFO_H		0x2CC
#define PCIE_PM_DSTATE			0x2E8
#define PCIE_LINKDOWN_RST_CTRL_SEL	0x3A0
#define PCIE_LINKDOWN_RST_MANUAL	(0x1 << 1)
#define PCIE_LINKDOWN_RST_FSM		(0x1 << 0)
#define PCIE_SOFT_RESET			0x3A4
#define SOFT_CORE_RESET			(0x1 << 0)
#define SOFT_PWR_RESET			(0x1 << 1)
#define SOFT_STICKY_RESET		(0x1 << 2)
#define SOFT_NON_STICKY_RESET		(0x1 << 3)
#define SOFT_PHY_RESET			(0x1 << 4)
#define PCIE_QCH_SEL			0x3A8
#define CLOCK_GATING_IN_L12		0x1
#define CLOCK_NOT_GATING		0x3
#define CLOCK_GATING_MASK		0x3
#define CLOCK_GATING_PMU_L1		(0x1 << 11)
#define CLOCK_GATING_PMU_L23READY	(0x1 << 10)
#define CLOCK_GATING_PMU_DETECT_QUIET	(0x1 << 9)
#define CLOCK_GATING_PMU_L12		(0x1 << 8)
#define CLOCK_GATING_PMU_ALL		(0xF << 8)
#define CLOCK_GATING_PMU_MASK		(0xF << 8)
#define CLOCK_GATING_APB_L1		(0x1 << 7)
#define CLOCK_GATING_APB_L23READY	(0x1 << 6)
#define CLOCK_GATING_APB_DETECT_QUIET	(0x1 << 5)
#define CLOCK_GATING_APB_L12		(0X1 << 4)
#define CLOCK_GATING_APB_ALL		(0xF << 4)
#define CLOCK_GATING_APB_MASK		(0xF << 4)
#define CLOCK_GATING_AXI_L1		(0x1 << 3)
#define CLOCK_GATING_AXI_L23READY	(0x1 << 2)
#define CLOCK_GATING_AXI_DETECT_QUIET	(0x1 << 1)
#define CLOCK_GATING_AXI_L12		(0x1 << 0)
#define CLOCK_GATING_AXI_ALL		(0xF << 0)
#define CLOCK_GATING_AXI_MASK		(0xF << 0)
#define PCIE_APP_REQ_EXIT_L1_MODE	0x3BC
#define APP_REQ_EXIT_L1_MODE		0x1
#define L1_REQ_NAK_CONTROL_MASTER	(0x1 << 4)
#define PCIE_SW_WAKE			0x3D4
#define PCIE_STATE_HISTORY_CHECK	0xC00
#define HISTORY_BUFFER_ENABLE		0x3
#define HISTORY_BUFFER_CLEAR		(0x1 << 1)
#define HISTORY_BUFFER_CONDITION_SEL	(0x1 << 2)
#define PCIE_STATE_POWER_S		0xC04
#define PCIE_STATE_POWER_M		0xC08
#define PCIE_HISTORY_REG(x)		(0xC0C + ((x) * 0x4)) /*history_reg0 : 0xC0C*/
#define LTSSM_STATE(x)			(((x) >> 16) & 0x3f)
#define PM_DSTATE(x)			(((x) >> 8) & 0x7)
#define L1SUB_STATE(x)			(((x) >> 0) & 0x7)
#define PCIE_DMA_MONITOR1		0x460
#define PCIE_DMA_MONITOR2		0x464
#define PCIE_DMA_MONITOR3		0x468
#define FSYS1_MON_SEL_MASK		0xf
#define PCIE_MON_SEL_MASK		0xff

#define PCIE_MSTR_PEND_SEL_NAK		0x474
#define NACK_ENABLE			0x1

/* PCIe PMU registers */
#define PCIE_PHY_CONTROL_MASK		0x1
//#define PCIE_GPIO_RETENTION(x)		(0x1 << (16 + (x)))
#define PCIE0_GPIO_RETENTION		(0x1 << 17)
#define PCIE1_GPIO_RETENTION		(0x1 << 19)
#define PCIE_HW_CTRL_EN			(0x1 << 5)
#define PSW_PCIE0		        (0x1 << 13)

/* PCIe DBI registers */
#define PORT_MLTI_DIR_LANE_CHANGE	BIT(6)

/* For Type1 Configuration */
#define PCI_CLASS_MASK			GENMASK(31, 8)
#define PCI_CLASS_SHIFT			(8)

/* AER */
#define PCIE_ROOT_ERR_COR_RX			(0x1 << 0)
#define PCIE_ROOT_MUL_ERR_COR_RX		(0x1 << 1)
#define PCIE_ROOT_ERR_FATAL_NON_FATAL_RX	(0x1 << 2)
#define PCIE_ROOT_MUL_ERR_FATAL_NON_FATAL_RX	(0x1 << 3)
#define PCIE_ROOT_FIRST_UNCORR_FATAL		(0x1 << 4)
#define PCIE_ROOT_NON_FATAL_ERR_MSG_RX		(0x1 << 5)
#define PCIE_ROOT_FATAL_ERR_MSG_RX		(0x1 << 6)

#define AER_INT_MASK	(IRQ_AER_RC_ERR_MSI | IRQ_SYS_ERR_RC |	\
			IRQ_CORRECTABLE_ERR | IRQ_FATAL_ERR |	\
			IRQ_NONFATAL_ERR)
#define PCI_EXP_AER_FLAGS       (PCI_EXP_DEVCTL_CERE | PCI_EXP_DEVCTL_NFERE | \
                                 PCI_EXP_DEVCTL_FERE | PCI_EXP_DEVCTL_URRE)

#define AER_ERR_STATUS_MASK	(PCIE_ROOT_ERR_COR_RX |			\
				PCIE_ROOT_MUL_ERR_COR_RX |		\
				PCIE_ROOT_ERR_FATAL_NON_FATAL_RX |	\
				PCIE_ROOT_MUL_ERR_FATAL_NON_FATAL_RX |	\
				PCIE_ROOT_FIRST_UNCORR_FATAL |		\
				PCIE_ROOT_NON_FATAL_ERR_MSG_RX |	\
				PCIE_ROOT_FATAL_ERR_MSG_RX)

#define AER_NONFATAL                    0
#define AER_FATAL                       1
#define AER_CORRECTABLE                 2

#define AER_AGENT_RECEIVER              0
#define AER_AGENT_REQUESTER             1
#define AER_AGENT_COMPLETER             2
#define AER_AGENT_TRANSMITTER           3

#define AER_AGENT_REQUESTER_MASK(t)     ((t == AER_CORRECTABLE) ?       \
		0 : (PCI_ERR_UNC_COMP_TIME|PCI_ERR_UNC_UNSUP))
#define AER_AGENT_COMPLETER_MASK(t)     ((t == AER_CORRECTABLE) ?       \
		0 : PCI_ERR_UNC_COMP_ABORT)
#define AER_AGENT_TRANSMITTER_MASK(t)   ((t == AER_CORRECTABLE) ?       \
		(PCI_ERR_COR_REP_ROLL|PCI_ERR_COR_REP_TIMER) : 0)

#define AER_GET_AGENT(t, e)                                             \
	((e & AER_AGENT_COMPLETER_MASK(t)) ? AER_AGENT_COMPLETER :      \
	(e & AER_AGENT_REQUESTER_MASK(t)) ? AER_AGENT_REQUESTER :       \
	(e & AER_AGENT_TRANSMITTER_MASK(t)) ? AER_AGENT_TRANSMITTER :   \
	AER_AGENT_RECEIVER)

#define AER_PHYSICAL_LAYER_ERROR        0
#define AER_DATA_LINK_LAYER_ERROR       1
#define AER_TRANSACTION_LAYER_ERROR     2

#define AER_PHYSICAL_LAYER_ERROR_MASK(t) ((t == AER_CORRECTABLE) ?      \
		PCI_ERR_COR_RCVR : 0)
#define AER_DATA_LINK_LAYER_ERROR_MASK(t) ((t == AER_CORRECTABLE) ?     \
	(PCI_ERR_COR_BAD_TLP|                                           \
	PCI_ERR_COR_BAD_DLLP|                                           \
	PCI_ERR_COR_REP_ROLL|                                           \
	PCI_ERR_COR_REP_TIMER) : PCI_ERR_UNC_DLP)

#define AER_GET_LAYER_ERROR(t, e)                                       \
	((e & AER_PHYSICAL_LAYER_ERROR_MASK(t)) ? AER_PHYSICAL_LAYER_ERROR : \
	(e & AER_DATA_LINK_LAYER_ERROR_MASK(t)) ? AER_DATA_LINK_LAYER_ERROR : \
	AER_TRANSACTION_LAYER_ERROR)

#define ERR_COR_ID(d)                   (d & 0xffff)
#define ERR_UNCOR_ID(d)                 (d >> 16)

#define AER_LOG_TLP_MASKS               (PCI_ERR_UNC_POISON_TLP|        \
					PCI_ERR_UNC_ECRC|               \
					PCI_ERR_UNC_UNSUP|              \
					PCI_ERR_UNC_COMP_ABORT|         \
					PCI_ERR_UNC_UNX_COMP|           \
					PCI_ERR_UNC_MALF_TLP)
				 /* For PL16G CAP */
#define PL16G_CAP_PL16G_STATUS_REG	0x164

					  /* For PCIe CAP */
#define PCI_EXP_LNKCAP_L1EL_64USEC	(0x7 << 15)
#define PCI_EXP_DEVCTL2_COMP_TOUT_6_2MS	0x2
#define PCI_EXP_LNKSTA_NEGO_LANE	(0x3F)

					  /* For L1SS CAP */
#define PCI_L1SS_TCOMMON_0US		(0x0 << 8)
#define PCI_L1SS_TCOMMON_32US		(0x20 << 8)
#define PCI_L1SS_TCOMMON_70US		(0x46 << 8)
#define PCI_L1SS_CTL1_ALL_PM_EN		(0xf << 0)
#define PCI_L1SS_CTL1_LTR_THRE_VAL	(0x40a0 << 16)
#define PCI_L1SS_CTL1_LTR_THRE_VAL_0US	(0x4000 << 16)
#define PCI_L1SS_CTL2_TPOWERON_50US	(0x29 << 0)
#define PCI_L1SS_CTL2_TPOWERON_90US	(0x49 << 0)
#define PCI_L1SS_CTL2_TPOWERON_130US	(0x69 << 0)
#define PCI_L1SS_CTL2_TPOWERON_170US	(0x89 << 0)
#define PCI_L1SS_CTL2_TPOWERON_180US	(0x91 << 0)
#define PCI_L1SS_CTL2_TPOWERON_3100US	(0xfa << 0)

/* RAS DES */
#define RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG	0x1AC
#define RAS_DES_CAP_EVENT_COUNTER_DATA_REG	0x1B0

/* For Port Logic Registers */
#define PORT_AFR_L1_ENTRANCE_LAT_8us 	(0x3 << 27)
#define PORT_AFR_L1_ENTRANCE_LAT_16us	(0x4 << 27)
#define PORT_AFR_L1_ENTRANCE_LAT_32us	(0x5 << 27)
#define PORT_AFR_L1_ENTRANCE_LAT_64us	(0x7 << 27)

#define PCIE_PORT_FORCE_OFF		0x708
#define PORT_FORCE_PART_LANE_RXEI	BIT(22)

#define PCIE_PORT_VC0_P_RX_Q_CTRL_OFF	0x748
#define PCIE_PORT_VC0_NP_RX_Q_CTRL_OFF	0x74C
#define PCIE_DATA_CREDIT		(0xFFF << 0)
#define PCIE_HEADER_CREDIT		(0xFF << 12)

#define PCIE_PORT_MSI_CTRL_INT1_MASK	0x838
#define PCIE_PORT_COHERENCY_CTR_3	0x8E8

#define PCIE_PORT_PHY_INTEROP_CTRL_OFF  0x8C4
#define P2NOBEACON_ENABLE		(0x1 << 11)

#define PCIE_PORT_AUX_CLK_FREQ		0xB40
#define PORT_AUX_CLK_FREQ_76MHZ		0x4C

#define PCIE_PORT_L1_SUBSTATES		0xB44
#define PORT_L1_SUBSTATES_VAL		0xEA

/* For ATU CAP */
#define PCIE_ATU_CR1_OUTBOUND0		0x300000
#define PCIE_ATU_CR2_OUTBOUND0		0x300004
#define PCIE_ATU_LOWER_BASE_OUTBOUND0	0x300008
#define PCIE_ATU_UPPER_BASE_OUTBOUND0	0x30000C
#define PCIE_ATU_LIMIT_OUTBOUND0	0x300010
#define PCIE_ATU_LOWER_TARGET_OUTBOUND0	0x300014
#define PCIE_ATU_UPPER_TARGET_OUTBOUND0	0x300018

#define PCIE_ATU_CR1_OUTBOUND1		0x300200
#define PCIE_ATU_CR2_OUTBOUND1		0x300204
#define PCIE_ATU_LOWER_BASE_OUTBOUND1	0x300208
#define PCIE_ATU_UPPER_BASE_OUTBOUND1	0x30020C
#define PCIE_ATU_LIMIT_OUTBOUND1	0x300210
#define PCIE_ATU_LOWER_TARGET_OUTBOUND1	0x300214
#define PCIE_ATU_UPPER_TARGET_OUTBOUND1	0x300218

#define PCIE_ATU_CR1_OUTBOUND2		0x300400
#define PCIE_ATU_CR2_OUTBOUND2		0x300404
#define PCIE_ATU_LOWER_BASE_OUTBOUND2	0x300408
#define PCIE_ATU_UPPER_BASE_OUTBOUND2	0x30040C
#define PCIE_ATU_LIMIT_OUTBOUND2	0x300410
#define PCIE_ATU_LOWER_TARGET_OUTBOUND2	0x300414
#define PCIE_ATU_UPPER_TARGET_OUTBOUND2	0x300418

/* PCIe EOM related definitions */
#define PCIE_EOM_PH_SEL_MAX		128 /* phase max */
#define PCIE_EOM_DEF_VREF_MAX		256 /* vref max */

#define PCIE_EOM_RX_EFOM_DONE			0x140C
#define PCIE_EOM_RX_EFOM_EOM_PH_SEL		0x1558
#define PCIE_EOM_RX_EFOM_MODE			0x1548
#define PCIE_EOM_RX_SSLMS_ADAP_HOLD_PMAD	0x11A0
#define PCIE_EOM_RX_EFOM_NUM_OF_SAMPLE_13_8	0x154C
#define PCIE_EOM_RX_EFOM_NUM_OF_SAMPLE_7_0	0x154C
#define PCIE_EOM_MON_RX_EFOM_ERR_CNT_13_8	0x1564
#define PCIE_EOM_MON_RX_EFOM_ERR_CNT_7_0	0x1560
#define PCIE_EOM_RX_EFOM_DFE_VREF_CTRL		0x1550
#define PCIE_EOM_RX_EFOM_START			0x1540

/* PCIe SYSREG registers */
#define PCIE_SYSREG_HSI1_SHARABLE_MASK		0x3
#define PCIE_SYSREG_HSI1_SHARABLE_ENABLE	0x3
#define PCIE_SYSREG_HSI1_SHARABLE_DISABLE	0x0

#define PCIE_QCH_CTRL_DEBUG_1          0x8024
#define SLV_BRESP_RREST_PEND_MASK      (0x3 << 30)

/* ETC definitions */
#define PCI_DEVICE_ID_EXYNOS		(0xECEC)

#define CAP_NEXT_OFFSET_MASK 		(0xFF << 8)
#define CAP_ID_MASK			(0xFF)
#define EXYNOS_PCIE_AP_MASK		(0xFFFF00)
#define EXYNOS_PCIE_REV_MASK		(0xFF)

#define MAX_RC_NUM		2
#define PCIE_IS_IDLE		1
#define PCIE_IS_ACTIVE		0

#define MAX_PCIE_PIN_STATE	2
#define PCIE_PIN_ACTIVE		0
#define PCIE_PIN_IDLE		1

#define PCI_FIND_CAP_TTL	(48)

#define MAX_TIMEOUT		1200
#define MAX_TIMEOUT_GEN1_GEN2	5000
#define MAX_L2_TIMEOUT		2000
#define MAX_L1_EXIT_TIMEOUT	3000
#define ID_MASK			0xffff

/* History Buffer */
#define PCIE_CTRL_DEBUG_REG(x)		(0x9200 + ((x) * 0x4))
#define CTRL_DEBUG_LTSSM_STATE(x)	(((x) >> 24) & 0xff)
#define CTRL_DEBUG_L1SUB_STATE(x)	(((x) >> 20) & 0xf)
#define CTRL_DEBUG_LOCK_SIG_STATE(x)	(((x) >> 16) & 0xf)
#define CTRL_DEBUG_PHY_DTB_STATE(x)	(((x) >> 12) & 0xf)
#define CTRL_DEBUG_PHY_ESSEN_STATE(x)	(((x) >> 8) & 0xf)
#define CTRL_DEBUG_PHY_FIX_STATE(x)	(((x) >> 4) & 0xf)
#define CTRL_DEBUG_PHY_DYN_STATE(x)	((x) & 0xf)

/* History Buffer V2 */
#define HSI_DEBUG_V2_DEBUG_REG(x)	(0xe000 + ((x) * 0x4))
#define CTRL_DEBUG_V2_LTSSM_STATE(x)	(((x) >> 24) & 0xff)
#define CTRL_DEBUG_V2_L1SUB_STATE(x)	(((x) >> 20) & 0xf)
#define CTRL_DEBUG_V2_FREQ_FAIL_STATE(x)	(((x) >> 16) & 0xf)
#define CTRL_DEBUG_V2_MAC_PHY_STATE(x)	(((x) >> 28) & 0x3)
#define CTRL_DEBUG_V2_MAC_DATA_STATE(x)	(((x) >> 24) & 0xf)
#define CTRL_DEBUG_V2_PHY_DTB_STATE(x)	(((x) >> 16) & 0xf)
#define CTRL_DEBUG_V2_LOWER_4BIT(x)	((x) & 0xf)
#define CTRL_DEBUG_V2_CXPL_DBG_STATE(x)	((x) & 0xff)
#define CTRL_DEBUG_V2_LOWER_16BIT(x)	((x) & 0xffff)
#define CTRL_DEBUG_V2_UPPER_2BIT(x)	(((x) >> 30) & 0x3)
#define CTRL_DEBUG_V2_UPPER_24BIT(x)	(((x) >> 8) & 0xffffff)

#define PCIE_SYSMMU_VID_OFFSET	(1)

/* PCIe driver macro definitions */
#define pcie_info(fmt, args...)					\
	do {							\
		dev_info(exynos_pcie->pci->dev, fmt, ##args);	\
		exynos_pcie_dbg_memlog_print(exynos_pcie,	\
				MEMLOG_LEVEL_INFO,		\
				fmt, ##args);			\
	} while (0);
#define pcie_err(fmt, args...)					\
	do {							\
		dev_err(exynos_pcie->pci->dev, fmt, ##args);	\
		exynos_pcie_dbg_memlog_print(exynos_pcie,	\
				MEMLOG_LEVEL_ERR,		\
				fmt, ##args);			\
	} while (0);
#define pcie_warn(fmt, args...)					\
	do {							\
		dev_warn(exynos_pcie->pci->dev, fmt, ##args);	\
		exynos_pcie_dbg_memlog_print(exynos_pcie,	\
				MEMLOG_LEVEL_CAUTION,		\
				fmt, ##args);			\
	} while(0);
#define pcie_dbg(fmt, args...)					\
	do {							\
		dev_dbg(exynos_pcie->pci->dev, fmt, ##args);	\
		exynos_pcie_dbg_memlog_print(exynos_pcie,	\
				MEMLOG_LEVEL_INFO,		\
				fmt, ##args);			\
	} while(0);
#define pcie_dump(fmt, args...)					\
	do {							\
		dev_dbg(exynos_pcie->pci->dev, fmt, ##args);	\
	} while(0);
#define pcie_aer(dev, fmt, args...)					\
	do {							\
		dev_err(dev, fmt, ##args);	\
		exynos_pcie_dbg_memlog_dump_print(exynos_pcie,	\
				MEMLOG_LEVEL_ERR,		\
				fmt, ##args);			\
	} while(0);

#define to_exynos_pcie(x)	dev_get_drvdata((x)->dev)
#define to_pci_dev_from_dev(dev) container_of((dev), struct pci_dev, dev)

#define PCIE_BUS_PRIV_DATA(pdev) \
	((struct dw_pcie_rp *)pdev->bus->sysdata)

#define CAP_ID_NAME(id)	\
	(id == PCI_CAP_ID_PM)	?	"Power Management" :	\
	(id == PCI_CAP_ID_MSI)	?	"Message Signalled Interrupts" :	\
	(id == PCI_CAP_ID_EXP)	?	"PCI Express" :	\
	(id == PCI_CAP_ID_MSIX)	?	"MSI-X" :	\
	" Unknown id..!!"

#define PCI_EXT_CAP_ID_LM	(0x27)

#define EXT_CAP_ID_NAME(id)	\
	(id == PCI_EXT_CAP_ID_ERR)	?	"Advanced Error Reporting" :	\
	(id == PCI_EXT_CAP_ID_VC)	?	"Virtual Channel Capability" :	\
	(id == PCI_EXT_CAP_ID_DSN)	?	"Device Serial Number" :	\
	(id == PCI_EXT_CAP_ID_PWR)	?	"Power Budgeting" :	\
	(id == PCI_EXT_CAP_ID_RCLD)	?	"RC Link Declaration" :	\
	(id == PCI_EXT_CAP_ID_SECPCI)	?	"Secondary PCIe Capability" :	\
	(id == PCI_EXT_CAP_ID_L1SS)	?	"L1 PM Substates" :	\
	(id == PCI_EXT_CAP_ID_DLF)	?	"Data Link Feature" :	\
	(id == PCI_EXT_CAP_ID_PL_16GT)	?	"Physical Layer 16GT/s"	:	\
	(id == PCI_EXT_CAP_ID_VNDR)	?	"Vendor-Specific"	:	\
	(id == PCI_EXT_CAP_ID_LTR)	?	"Latency Tolerance Reporting"	:	\
	(id == PCI_EXT_CAP_ID_LM)	?	"Lane Margining at the Receiver" :	\
	" Unknown id ..!!"

enum exynos_pcie_opr_state {
	OPR_STATE_PROBE = 0,
	OPR_STATE_POWER_ON,
	OPR_STATE_POWER_OFF,
	OPR_STATE_SETUP_RC,
	OPR_STATE_LINK,
};

enum exynos_pcie_state {
	STATE_LINK_DOWN = 0,
	STATE_LINK_UP_TRY,
	STATE_LINK_DOWN_TRY,
	STATE_LINK_UP,
	STATE_PHY_OPT_OFF,
};

enum __ltssm_states {
	S_DETECT_QUIET			= 0x00,
	S_DETECT_ACT			= 0x01,
	S_POLL_ACTIVE			= 0x02,
	S_POLL_COMPLIANCE		= 0x03,
	S_POLL_CONFIG			= 0x04,
	S_PRE_DETECT_QUIET		= 0x05,
	S_DETECT_WAIT			= 0x06,
	S_CFG_LINKWD_START		= 0x07,
	S_CFG_LINKWD_ACEPT		= 0x08,
	S_CFG_LANENUM_WAIT		= 0x09,
	S_CFG_LANENUM_ACEPT		= 0x0A,
	S_CFG_COMPLETE			= 0x0B,
	S_CFG_IDLE			= 0x0C,
	S_RCVRY_LOCK			= 0x0D,
	S_RCVRY_SPEED			= 0x0E,
	S_RCVRY_RCVRCFG			= 0x0F,
	S_RCVRY_IDLE			= 0x10,
	S_L0				= 0x11,
	S_L0S				= 0x12,
	S_L123_SEND_EIDLE		= 0x13,
	S_L1_IDLE			= 0x14,
	S_L2_IDLE			= 0x15,
	S_L2_WAKE			= 0x16,
	S_DISABLED_ENTRY		= 0x17,
	S_DISABLED_IDLE			= 0x18,
	S_DISABLED			= 0x19,
	S_LPBK_ENTRY			= 0x1A,
	S_LPBK_ACTIVE			= 0x1B,
	S_LPBK_EXIT			= 0x1C,
	S_LPBK_EXIT_TIMEOUT		= 0x1D,
	S_HOT_RESET_ENTRY		= 0x1E,
	S_HOT_RESET			= 0x1F,
};

#define LINK_STATE_DISP(state)  \
	(state == S_DETECT_QUIET)       ? "DETECT QUIET" : \
        (state == S_DETECT_ACT)         ? "DETECT ACT" : \
        (state == S_POLL_ACTIVE)        ? "POLL ACTIVE" : \
        (state == S_POLL_COMPLIANCE)    ? "POLL COMPLIANCE" : \
        (state == S_POLL_CONFIG)        ? "POLL CONFIG" : \
        (state == S_PRE_DETECT_QUIET)   ? "PRE DETECT QUIET" : \
        (state == S_DETECT_WAIT)        ? "DETECT WAIT" : \
        (state == S_CFG_LINKWD_START)   ? "CFG LINKWD START" : \
        (state == S_CFG_LINKWD_ACEPT)   ? "CFG LINKWD ACEPT" : \
        (state == S_CFG_LANENUM_WAIT)   ? "CFG LANENUM WAIT" : \
        (state == S_CFG_LANENUM_ACEPT)  ? "CFG LANENUM ACEPT" : \
        (state == S_CFG_COMPLETE)       ? "CFG COMPLETE" : \
        (state == S_CFG_IDLE)           ? "CFG IDLE" : \
        (state == S_RCVRY_LOCK)         ? "RCVRY LOCK" : \
        (state == S_RCVRY_SPEED)        ? "RCVRY SPEED" : \
        (state == S_RCVRY_RCVRCFG)      ? "RCVRY RCVRCFG" : \
        (state == S_RCVRY_IDLE)         ? "RCVRY IDLE" : \
        (state == S_L0)                 ? "L0" : \
        (state == S_L0S)                ? "L0s" : \
        (state == S_L123_SEND_EIDLE)    ? "L123 SEND EIDLE" : \
        (state == S_L1_IDLE)            ? "L1 IDLE " : \
        (state == S_L2_IDLE)            ? "L2 IDLE"  : \
        (state == S_L2_WAKE)            ? "L2 _WAKE" : \
        (state == S_DISABLED_ENTRY)     ? "DISABLED ENTRY" : \
        (state == S_DISABLED_IDLE)      ? "DISABLED IDLE" : \
        (state == S_DISABLED)           ? "DISABLED" : \
        (state == S_LPBK_ENTRY)         ? "LPBK ENTRY " : \
        (state == S_LPBK_ACTIVE)        ? "LPBK ACTIVE" : \
        (state == S_LPBK_EXIT)          ? "LPBK EXIT" : \
        (state == S_LPBK_EXIT_TIMEOUT)  ? "LPBK EXIT TIMEOUT" : \
        (state == S_HOT_RESET_ENTRY)    ? "HOT RESET ENTRY" : \
        (state == S_HOT_RESET)          ? "HOT RESET" : \
        " Unknown state..!! "

#define EXYNOS_PCIE_STATE_NAME(state)	\
	(state == STATE_LINK_DOWN)	?	"LINK_DOWN" :		\
	(state == STATE_LINK_UP_TRY)	?	"LINK_UP_TRY" :		\
	(state == STATE_LINK_DOWN_TRY)	?	"LINK_DOWN_TRY" :	\
	(state == STATE_LINK_UP)	?	"LINK_UP"	:	\
	" Unknown state ...!!"

enum exynos_pcie_unit_test {
	TEST_START = 0,
	TEST_ALL = TEST_START,
	TEST_LINK,
	TEST_DIS_LINK,
	TEST_CHK_LTSSM,
	TEST_DBG_OPS,
	TEST_LOAD_BIN,
	TEST_L1SS_DIS,
	TEST_L1SS_EN,
	TEST_L1SS_CTRL_STAT,
	TEST_FORCE_PERST,
	TEST_FORCE_ALLPHYDWN,
	TEST_ALL_DUMP,
	TEST_SPEED_CHNG,
	TEST_LANE_CHNG,
	TEST_LINKUP_W_SPD,
	TEST_HISTORY_BUF,
	TEST_RECOVERY,
	TEST_SPEED_LANE_CHECK,
	TEST_TEM,
	TEST_LTSSM_DIS,
	TEST_REG_SET,
	TEST_REG_GET,
	TEST_FOM,
	TEST_SET_LINK_UP_SPEED,
	TEST_END = TEST_SET_LINK_UP_SPEED,
};

#define EXYNOS_PCIE_TEST_CASE_NAME(state)	\
	(state == TEST_ALL)		?	"TEST_ALL" :		\
	(state == TEST_LINK)		?	"TEST_LINK" :		\
	(state == TEST_DIS_LINK)	?	"TEST_DIS_LINK" :	\
	(state == TEST_CHK_LTSSM)	?	"TEST_CHK_LTSSM" :	\
	(state == TEST_DBG_OPS)		?	"TEST_DBG_OPS" :	\
	(state == TEST_LOAD_BIN)	?	"TEST_LOAD_BIN" :	\
	(state == TEST_L1SS_DIS)	?	"TEST_L1SS_DIS" :	\
	(state == TEST_L1SS_EN)		?	"TEST_L1SS_EN" :		\
	(state == TEST_L1SS_CTRL_STAT)	?	"TEST_L1SS_CTRL_STAT" :	\
	(state == TEST_FORCE_PERST)	?	"TEST_FORCE_PERST" :	\
	(state == TEST_FORCE_ALLPHYDWN)	?	"TEST_FORCE_ALLPHYDWN" :	\
	(state == TEST_ALL_DUMP)	?	"TEST_ALL_DUMP" :	\
	(state == TEST_SPEED_CHNG)	?	"TEST_SPEED_CHNG" :	\
	(state == TEST_LANE_CHNG)	?	"TEST_LANE_CHNG" :	\
	(state == TEST_LINKUP_W_SPD)	?	"TEST_LINKUP_W_SPD" :	\
	(state == TEST_HISTORY_BUF)	?	"TEST_HISTORY_BUF" :	\
	(state == TEST_RECOVERY)	?	"TEST_RECOVERY" :	\
	(state == TEST_SPEED_LANE_CHECK)?	"TEST_SPEED_LANE_CHECK" :	\
	(state == TEST_TEM)		?	"TEST_TEM" :		\
	(state == TEST_LTSSM_DIS)	?	"TEST_LTSSM_DIS" :		\
	(state == TEST_REG_SET)		?	"TEST_REG_SET" :		\
	(state == TEST_REG_GET)		?	"TEST_REG_GET" :		\
	(state == TEST_FOM)		?	"TEST_FOM" :		\
	(state == TEST_SET_LINK_UP_SPEED)	?	"TEST_SET_LINK_UP_SPEED" :		\
	" Unknown state ...!!"

/* PCIe driver structure definitions */
struct regmap;
struct exynos_pcie;

struct pcie_eom_result {
	unsigned int phase;
	unsigned int vref;
	unsigned long int err_cnt;
};

struct exynos_pcie_eom_info {
	u32 num_of_sample;
	u32 phase_step;
	u32 phase_start;
	u32 phase_stop;
	u32 vref_step;
	u32 vref_start;
	u32 vref_stop;
	u32 phase, vref, error;
	u32 real_vref_even, real_vref_odd;
	int test_cnt;
};

struct exynos_pcie_ep_cfg {
	/* ex.*/
	int (*msi_init)(struct exynos_pcie *exynos_pcie);
	int (*l1ss_ep_specific_cfg)(struct exynos_pcie *exynos_pcie);
	void (*set_dma_ops)(struct device *dev);
	void (*set_ia_code)(struct exynos_pcie *exynos_pcie);
	void (*modify_read_val)(struct exynos_pcie *exynos_pcie, int where, u32 *val);
	unsigned long udelay_before_perst;
	unsigned long udelay_after_perst;
	unsigned long mdelay_before_perst_low;
	unsigned long mdelay_after_perst_low;
	int linkdn_callback_direct; /* Call callback function in ISR */
	int no_speed_check;
	int enable_eq; /* Enable EQ */
	int linkup_max_count;
	int set_rxei;
	int event_counter;
	int num_lane_1;
	u32 tpoweron_time;
	u32 common_restore_time;
	u32 ltr_threshold;
};

struct exynos_pcie_ltssm_test {
	u32 l0_tick_cnt;
	u32 l1_tick_cnt;
	u32 l11_tick_cnt;
	u32 l12_tick_cnt;
	u32 rcvr_tick_cnt;
	u32 l2_tick_cnt;
};

struct exynos_pcie_dbg_range {
	u32 start;
	u32 end;
};

#define AER_MAX_MULTI_ERR_DEVICES 5 /* Not likely to have more */

static const char *aer_syserr_string[] = {
	"SYS_ERR_CORR",
	"SYS_ERR_NON_FATAL",
	"SYS_ERR_FATAL",
};

static const char *aer_error_severity_string[] = {
	"Uncorrected (Non-Fatal)",
	"Uncorrected (Fatal)",
	"Corrected"
};

static const char *aer_agent_string[] = {
	"Receiver ID",
	"Requester ID",
	"Completer ID",
	"Transmitter ID"
};

static const char *aer_error_layer[] = {
	"Physical Layer",
	"Data Link Layer",
	"Transaction Layer"
};

static const char *aer_correctable_error_string[] = {
	"RxErr",                        /* Bit Position 0       */
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	"BadTLP",                       /* Bit Position 6       */
	"BadDLLP",                      /* Bit Position 7       */
	"Rollover",                     /* Bit Position 8       */
	NULL,
	NULL,
	NULL,
	"Timeout",                      /* Bit Position 12      */
	"NonFatalErr",                  /* Bit Position 13      */
	"CorrIntErr",                   /* Bit Position 14      */
	"HeaderOF",                     /* Bit Position 15      */
	NULL,                           /* Bit Position 16      */
	NULL,                           /* Bit Position 17      */
	NULL,                           /* Bit Position 18      */
	NULL,                           /* Bit Position 19      */
	NULL,                           /* Bit Position 20      */
	NULL,                           /* Bit Position 21      */
	NULL,                           /* Bit Position 22      */
	NULL,                           /* Bit Position 23      */
	NULL,                           /* Bit Position 24      */
	NULL,                           /* Bit Position 25      */
	NULL,                           /* Bit Position 26      */
	NULL,                           /* Bit Position 27      */
	NULL,                           /* Bit Position 28      */
	NULL,                           /* Bit Position 29      */
	NULL,                           /* Bit Position 30      */
	NULL,                           /* Bit Position 31      */
};

static const char *aer_uncorrectable_error_string[] = {
	NULL,		                /* Bit Position 0       */
	NULL,
	NULL,
	NULL,
	"DLP",                          /* Bit Position 4       */
	"SDES",                         /* Bit Position 5       */
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	"TLP",                          /* Bit Position 12      */
	"FCP",                          /* Bit Position 13      */
	"CmpltTO",                      /* Bit Position 14      */
	"CmpltAbrt",                    /* Bit Position 15      */
	"UnxCmplt",                     /* Bit Position 16      */
	"RxOF",                         /* Bit Position 17      */
	"MalfTLP",                      /* Bit Position 18      */
	"ECRC",                         /* Bit Position 19      */
	"UnsupReq",                     /* Bit Position 20      */
	NULL,		                /* Bit Position 21      */
	"UncorrIntErr",                 /* Bit Position 22      */
	NULL,		                /* Bit Position 23      */
	NULL,				/* Bit Position 24      */
	NULL,				/* Bit Position 25      */
	NULL,				/* Bit Position 26      */
	NULL,                           /* Bit Position 27      */
	NULL,                           /* Bit Position 28      */
	NULL,                           /* Bit Position 29      */
	NULL,                           /* Bit Position 30      */
	NULL,                           /* Bit Position 31      */
};

struct pcie_tlp_log {
	u32 dw[4];
};

struct exynos_pcie_aer_err_info {
	struct exynos_pcie *exynos_pcie;
	struct pci_dev *dev[AER_MAX_MULTI_ERR_DEVICES];
	int error_dev_num;

	unsigned int id:16;

	unsigned int severity:2;	/* 0:NONFATAL | 1:FATAL | 2:COR */
	unsigned int __pad1:5;
	unsigned int multi_error_valid:1;

	unsigned int first_error:5;
	unsigned int __pad2:2;
	unsigned int tlp_header_valid:1;

	unsigned int status;            /* COR/UNCOR Error Status */
	unsigned int mask;              /* COR/UNCOR Error Mask */
	struct pcie_tlp_log tlp;        /* TLP Header */

	u32 l1ss_ctl1;
	u16 lnksta;
};

struct exynos_pcie_aer_err_src {
	unsigned int status;
	unsigned int id;
};

#define AER_MAX_TYPEOF_COR_ERRS         16      /* as per PCI_ERR_COR_STATUS */
#define AER_MAX_TYPEOF_UNCOR_ERRS       27      /* as per PCI_ERR_UNCOR_STATUS*/

/* AER stats for the device */
struct aer_stats {
	/* Counters for different type of correctable errors */
	u64 dev_cor_errs[AER_MAX_TYPEOF_COR_ERRS];
	/* Counters for different type of fatal uncorrectable errors */
	u64 dev_fatal_errs[AER_MAX_TYPEOF_UNCOR_ERRS];
	/* Counters for different type of nonfatal uncorrectable errors */
	u64 dev_nonfatal_errs[AER_MAX_TYPEOF_UNCOR_ERRS];
	/* Total number of ERR_COR sent by this device */
	u64 dev_total_cor_errs;
	/* Total number of ERR_FATAL sent by this device */
	u64 dev_total_fatal_errs;
	/* Total number of ERR_NONFATAL sent by this device */
	u64 dev_total_nonfatal_errs;

	/*
	 * Fields for Root ports & root complex event collectors only, these
	 * indicate the total number of ERR_COR, ERR_FATAL, and ERR_NONFATAL
	 * messages received by the root port / event collector, INCLUDING the
	 * ones that are generated internally (by the rootport itself)
	 */
	u64 rootport_total_cor_errs;
	u64 rootport_total_fatal_errs;
	u64 rootport_total_nonfatal_errs;
};

#define AER_ERROR_SOURCE_MAX 128
struct exynos_pcie_aer_mgr {
	struct exynos_pcie	*exynos_pcie;
	struct aer_stats	*aer_stats;
	struct aer_stats	*ep_aer_stats;

	bool			aer_enable;
	unsigned int		corr_counter_limit;
	unsigned int		nf_counter_limit;
	bool			wtd_on_corr;
	bool			wtd_on_nf;
	bool			wtd_on_f;
	DECLARE_KFIFO		(aer_fifo, struct exynos_pcie_aer_err_src,
					AER_ERROR_SOURCE_MAX);
	struct kobject		*aer_dir;

	int corr_err_rcvcnt;
	int nfatal_err_rcvcnt;
	int fatal_err_rcvcnt;

	u32 uncor_mask;
	u32 uncor_sev;
	u32 cor_mask;
};

struct exynos_pcie {
	struct dw_pcie		*pci;
	struct pci_bus		*ep_pci_bus;
	struct pci_dev		*ep_pci_dev;
	void __iomem		*elbi_base;
	void __iomem		*soc_base;
	void __iomem		*phy_base;
	void __iomem		*phyudbg_base;
	void __iomem		*sysreg_iocc_base;
	void __iomem		*sysreg_base;
	void __iomem		*rc_dbi_base;
	void __iomem		*phy_pcs_base;
	void __iomem		*ia_base;
	void __iomem		*ia1_base;
	void __iomem		*ia2_base;
	void __iomem		*dbg_pmu1;
	void __iomem		*dbg_pmu2;
	unsigned int		pci_cap[PCI_FIND_CAP_TTL];
	unsigned int		pci_ext_cap[PCI_FIND_CAP_TTL];
	struct regmap		*pmureg;
	struct regmap		*sysreg;
	int			perst_gpio;
	int			wake_gpio;
	int			ch_num;
	enum exynos_pcie_state	state;
	int			is_ep_scaned;
	int			probe_done;
	int			linkdown_cnt;
	int			idle_ip_index;
	int			pcie_is_linkup;
	bool			use_pcieon_sleep;
	bool			use_sysmmu;
	bool			use_ia;
	bool			use_l1ss;
	bool			cpl_timeout_recovery;
	bool			sudden_linkdown;
	spinlock_t		conf_lock;
	spinlock_t              reg_lock;
	spinlock_t              pcie_l1_exit_lock;
	struct workqueue_struct	*pcie_wq;
	struct pci_dev		*pci_dev;
	struct pci_saved_state	*pci_saved_configs;
	struct delayed_work	dislink_work;
	struct delayed_work	cpl_timeout_work;
	struct notifier_block	sysmmu_fault_nb;
	struct exynos_pcie_register_event *rc_event_reg[5];
#if IS_ENABLED(CONFIG_EXYNOS_CPUPM)
	unsigned int            int_min_lock;
#endif
	u32			ip_ver;
	u32			hsi_dbg_ver;
	struct exynos_pcie_phy	*phy;
	int			l1ss_ctrl_id_state;
	int			ep_device_type;
	int			max_link_speed;
	int			target_speed;
	int			test_target_speed;

	u32			latest_fom;

	struct iommu_domain	*iommu_domain;
	int			vid;

	struct pinctrl		*pcie_pinctrl;
	struct pinctrl_state	*pin_state[MAX_PCIE_PIN_STATE];
	struct notifier_block	itmon_nb;
	struct pcie_eom_result **eom_result;
	u32 eom_rate;

	const struct exynos_pcie_ep_cfg *ep_cfg;

	char			*rmem_msi_name;
	phys_addr_t		rmem_msi_base;
	u32			rmem_msi_size;

	int set_lane_1;

	struct memlog *log_desc;
	struct memlog_obj *log_obj;
	struct memlog *dump_desc;
	struct memlog_obj *dump_obj;

	int ep_power_gpio;
	int ep_reset_gpio;
	u32 pmu_phy_isolation;
	u32 pmu_hw_ctrl_en;
	u32 pmu_gpio_retention;
	u32 pmu_psw_pcie0;
	u32 sysreg_sharability;

	u32 btl_target_addr;
	u32 btl_offset;
	u32 btl_size;

	u32 sysreg_ia0_sel;
	u32 sysreg_ia1_sel;
	u32 sysreg_ia2_sel;

	struct device dup_ep_dev;
	int copy_dup_ep;
	int force_recover_linkdn;
	u32 current_busdev;
	int linkup_fail;

	int separated_msi_start_num;

	struct work_struct ltssm_test_work;
	struct workqueue_struct *ltssm_test_wq;
	int ltssm_test_time_sec;
	struct exynos_pcie_ltssm_test *ltssm_test_data;

	struct exynos_pcie_dbg_range dbg_range_elbi;
	struct exynos_pcie_dbg_range dbg_range_phy;
	struct exynos_pcie_dbg_range dbg_range_pcs;
	struct exynos_pcie_dbg_range dbg_range_udbg;
	struct exynos_pcie_dbg_range dbg_range_dbi;

	struct exynos_pcie_aer_mgr *aer_mgr;
};

struct separated_msi_vector {
	int is_used;
	int irq;
	void *context;
	irq_handler_t msi_irq_handler;
	int flags;
};

#define PCIE_EXYNOS_OP_READ(base, type)					\
static inline type exynos_##base##_read					\
	(struct exynos_pcie *pcie, u32 reg)				\
{									\
		u32 data = 0;						\
		data = readl(pcie->base##_base + reg);			\
		return (type)data;					\
}

#define PCIE_EXYNOS_OP_WRITE(base, type)				\
static inline void exynos_##base##_write				\
	(struct exynos_pcie *pcie, type value, type reg)		\
{									\
		writel(value, pcie->base##_base + reg);			\
}

PCIE_EXYNOS_OP_READ(elbi, u32);
PCIE_EXYNOS_OP_READ(phy, u32);
PCIE_EXYNOS_OP_READ(phy_pcs, u32);
PCIE_EXYNOS_OP_READ(ia, u32);
PCIE_EXYNOS_OP_READ(ia1, u32);
PCIE_EXYNOS_OP_READ(phyudbg, u32);
PCIE_EXYNOS_OP_READ(soc, u32);
PCIE_EXYNOS_OP_WRITE(elbi, u32);
PCIE_EXYNOS_OP_WRITE(phy, u32);
PCIE_EXYNOS_OP_WRITE(phy_pcs, u32);
PCIE_EXYNOS_OP_WRITE(ia, u32);
PCIE_EXYNOS_OP_WRITE(ia1, u32);
PCIE_EXYNOS_OP_WRITE(phyudbg, u32);
PCIE_EXYNOS_OP_WRITE(soc, u32);

/* PCIe driver function prototypes */
int exynos_pcie_rc_poweron(int ch_num);
void exynos_pcie_rc_poweroff(int ch_num);
int exynos_pcie_rc_l1ss_ctrl(int enable, int id);
void exynos_pcie_rc_dump_link_down_status(int ch_num);
int exynos_pcie_rc_rd_own_conf(struct dw_pcie_rp *pp, int where, int size, u32 *val);
int exynos_pcie_rc_wr_own_conf(struct dw_pcie_rp *pp, int where, int size, u32 val);
int exynos_pcie_rc_rd_other_conf(struct dw_pcie_rp *pp, struct pci_bus *bus,
				 u32 devfn, int where, int size, u32 *val);
int exynos_pcie_rc_wr_other_conf(struct dw_pcie_rp *pp, struct pci_bus *bus,
				 u32 devfn, int where, int size, u32 val);
struct pci_dev *exynos_pcie_get_pci_dev(struct exynos_pcie *exynos_pcie);
void exynos_pcie_notify_callback(struct exynos_pcie *exynos_pcie, int event);
/* PCIe debug related functions */
int create_pcie_eom_file(struct device *dev);
void remove_pcie_eom_file(struct device *dev);
int create_pcie_fom_file(struct device *dev);
void remove_pcie_fom_file(struct device *dev);
void exynos_pcie_dbg_register_dump(struct exynos_pcie *exynos_pcie);
void exynos_pcie_dbg_print_link_history(struct exynos_pcie *exynos_pcie);
void exynos_pcie_dbg_dump_link_down_status(struct exynos_pcie *exynos_pcie);
void exynos_pcie_dbg_print_msi_register(struct exynos_pcie *exynos_pcie);
void exynos_pcie_dbg_print_oatu_register(struct exynos_pcie *exynos_pcie);
int create_pcie_sys_file(struct device *dev, int ch_num);
void remove_pcie_sys_file(struct device *dev);
void exynos_pcie_dbg_memlog_init(struct exynos_pcie *exynos_pcie);
int exynos_pcie_dbg_memlog_print(struct exynos_pcie *exynos_pcie,
		int level, const char *fmt, ...);
int exynos_pcie_dbg_memlog_dump_print(struct exynos_pcie *exynos_pcie,
		int level, const char *fmt, ...);

void exynos_pcie_rc_ltssm_test_work(struct work_struct *work);
struct exynos_pcie_aer_mgr *exynos_pcie_aer_init(struct exynos_pcie *exynos_pcie);
void exynos_pcie_aer_one_error(struct exynos_pcie *exynos_pcie,
				struct exynos_pcie_aer_err_src *e_src);

/* For coverage check */
void exynos_pcie_rc_check_function_validity(struct exynos_pcie *exynos_pcie);
#endif

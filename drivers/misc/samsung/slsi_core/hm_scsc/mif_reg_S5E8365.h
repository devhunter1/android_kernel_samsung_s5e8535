/****************************************************************************
 *
 * Copyright (c) 2014 - 2019 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/

#ifndef __MIF_REG_8365_H
#define __MIF_REG_8365_H

/****************************************************************************
 * This header uses values from Telos Exynos 8365 User Manual
 ****************************************************************************/


/*********************************/
/* PLATFORM register definitions */
/*********************************/
#define NUM_MBOX_PLAT	8
#define NUM_SEMAPHORE   12

#define MAILBOX_WLBT_BASE       0x0000
#define MAILBOX_WLBT_REG(r)     (MAILBOX_WLBT_BASE + (r))
#define MCUCTRL                 0x000 /* MCU Controller Register */
/* R0 [31:16]  - Int FROM R4/M4 */
#define INTGR0                  0x008 /* Interrupt Generation Register 0 (r/w) */
#define INTCR0                  0x00C /* Interrupt Clear Register 0 (w) */
#define INTMR0                  0x010 /* Interrupt Mask Register 0 (r/w) */
#define INTSR0                  0x014 /* Interrupt Status Register 0 (r) */
#define INTMSR0                 0x018 /* Interrupt Mask Status Register 0 (r) */
/* R1 [15:0]  - Int TO R4/M4 */
#define INTGR1                  0x01c /* Interrupt Generation Register 1 */
#define INTCR1                  0x020 /* Interrupt Clear Register 1 */
#define INTMR1                  0x024 /* Interrupt Mask Register 1 */
#define INTSR1                  0x028 /* Interrupt Status Register 1 */
#define INTMSR1                 0x02c /* Interrupt Mask Status Register 1 */
#define MIF_INIT                0x0bc /* MIF_init */
#define IS_VERSION              0x004 /* Version Information Register */
#define ISSR_BASE               0x100 /* IS_Shared_Register Base address */
#define ISSR(r)                 (ISSR_BASE + (4 * (r)))
#define SEMAPHORE_BASE          0x0f0 /* IS_Shared_Register Base address */
#define SEMAPHORE(r)            (SEMAPHORE_BASE + (4 * (r)))
#define SEMA0CON                0x0c0
#define SEMA0STATE              0x0c8
#define SEMA1CON                0x0e0
#define SEMA1STATE              0x0e8

#define WLBT_PBUS_BASE			0x14400000

// CBUS : APM_BUS
// PBUS : CFG_BUS

/* New WLBT SFRs for MEM config */
#define WLBT_PBUS_D_TZPC_SFR		(WLBT_PBUS_BASE + 0x10000)
#define WLBT_PBUS_BAAW_CBUS		(WLBT_PBUS_BASE + 0x30000)
#define WLBT_PBUS_SMAPPER		(WLBT_PBUS_BASE + 0x40000)
#define WLBT_PBUS_SYSREG		(WLBT_PBUS_BASE + 0x50000)
#define WLBT_PBUS_BOOT			(WLBT_PBUS_BASE + 0x60000)

#define VGPIO_TX_MONITOR	0xa10
#define VGPIO_TX_MON_BIT29	BIT(29)

#define WLBT_CONFIGURATION	0x3600
#define LOCAL_PWR_CFG		BIT(0) /* Control power state 0: Power down 1: Power on */

#define WLBT_STATUS		0x3604
#define WLBT_STATUS_BIT0	BIT(0) /* Status 0 : Power down 1 : Power on */

#define WLBT_STATES		0x3608 /* STATES [7:0] States index for debugging
					* 0x00 : Reset
					* 0x10 : Power up
					* 0x80 : Power down
					* */
#define WLBT_OPTION		0x360C
#define WLBT_OPTION_DATA	BIT(3)

/* Exynos 3830 UM - TODO */
#define WLBT_CTRL_NS            0x3610 /* WLBT Control SFR non-secure */
#define WLBT_ACTIVE_CLR         BIT(6)  /* WLBT_ACTIVE_REQ is clear internally on WAKEUP */
#define WLBT_ACTIVE_EN          BIT(5)  /* Enable of WIFI_ACTIVE_REQ */

/* Exynos 3830 UM - TODO */
#define WLBT_CTRL_S             0x3614 /* WLBT Control SFR secure */
#define WLBT_START              BIT(3) /* CP control enable 0: Disable 1: Enable */

/* Exynos 3830 UM - TODO */
#define WLBT_OUT 0x3620
#define SWEEPER_BYPASS		BIT(13) /* SWEEPER bypass mode control(WLBT2AP path) If
					 * this bit is set to 1, SWEEPER is bypass mode.
					 */
#define SWEEPER_PND_CLR_REQ	BIT(7) /* SWEEPER_CLEAN Request. SWPPER is the IP
					* that can clean up hung transaction in the Long hop
					* async Bus Interface, when <SUBSYS> get hung
					* state. 0: Normal 1: SWEEPER CLEAN Requested
					*/

#define WLBT_IN			0x3624
#define BUS_READY		BIT(4) /* BUS ready indication signal when reset released. 0:
					* Normal 1: BUS ready state */
#define PWRDOWN_IND		BIT(2) /* PWRDOWN state indication 0: Normal 1: In the
					* power down state */
#define SWEEPER_PND_CLR_ACK	BIT(0) /* SWEEPER_CLEAN ACK signal. SWPPER is the IP
					* that can clean up hung transaction in the Long hop
					* async Bus Interface, when <SUBSYS> get hung
					* state. 0: Normal 1: SWEEPER CLEAN
					* Acknowledged */
#define WLBT_INT_EN		0x3644
#define PWR_REQ_F		BIT(3)
#define TCXO_REQ_F		BIT(5)

#define WLBT_STAT		0x0058
#define WLBT_PWRDN_DONE		BIT(0) /* Check WLBT power-down status.*/
#define WLBT_ACCESS_MIF		BIT(4) /* Check whether WLBT accesses MIF domain */

#define WLBT_DEBUG		0x005C

#define MIF_CTRL		0x3a10
#define TCXO_EN			BIT(0) /* XCLKREQ enable 0: Disable 1: Enable */

#define TOP_OUT			0x3b20

#define WAKEUP_INT_TYPE 0x3b48
#define RESETREQ_WLBT   BIT(19) /* Interrupt type 0:Edge, 1:Level */

#define TCXO_BUF_CTRL		0x3e10
#define TCXO_BUF_BIAS_EN_WLBT	BIT(0)

#ifdef CONFIG_SCSC_MX152_EXT_DUAL_FEM
#define UART_IO_SHARE_CTRL	0x0220
#define SEL_TXD_GPIO_1_20	BIT(20)
#define SEL_TXD_GPIO_1_21	BIT(21)
#endif

/********************************************/
/* WLBT_PBUS_BAAW_DBUS           0x14420000 */
/********************************************/
#define WLBT_PBUS_BAAW_DBUS_BASE 0x14420000
/* REGISTERS addresses are calculated from BASE */
#define WLBT_PBUS_BAAW_DBUS 0x0
#define BAAW0_D_WLBT_START ((WLBT_PBUS_BAAW_DBUS) + 0x0)
#define BAAW0_D_WLBT_END ((WLBT_PBUS_BAAW_DBUS) + 0x4)
#define BAAW0_D_WLBT_REMAP ((WLBT_PBUS_BAAW_DBUS) + 0x8)
#define BAAW0_D_WLBT_INIT_DONE ((WLBT_PBUS_BAAW_DBUS) + 0xc)
#define BAAW1_D_WLBT_START ((WLBT_PBUS_BAAW_DBUS) + 0x10)
#define BAAW1_D_WLBT_END ((WLBT_PBUS_BAAW_DBUS) + 0x14)
#define BAAW1_D_WLBT_REMAP ((WLBT_PBUS_BAAW_DBUS) + 0x18)
#define BAAW1_D_WLBT_INIT_DONE ((WLBT_PBUS_BAAW_DBUS) + 0x1c)

#define WLBT_DBUS_BAAW_0_START          0x80000000 /* Start of DRAM for WLBT R7 */
#define WLBT_DBUS_BAAW_0_END            0x80C00000
#define WLBT_DBUS_BAAW_1_START          0xC0000000
#define WLBT_DBUS_BAAW_1_END            0xDFFFFFFF

/* #define WLBT_DBUS_BAAW_2_START       0x80800000
#define WLBT_DBUS_BAAW_2_END            WLBT_DBUS_BAAW_3_START
#define WLBT_DBUS_BAAW_3_START          0x80C00000
#define WLBT_DBUS_BAAW_3_END            WLBT_DBUS_BAAW_4_START
#define WLBT_DBUS_BAAW_4_START          0x81000000
#define WLBT_DBUS_BAAW_4_END            0x813FFFFF */

#define WLBT_BAAW_CON_INIT_DONE		(1 << 31)
#define WLBT_BAAW_CON_EN_WRITE		(1 << 1)
#define WLBT_BAAW_CON_EN_READ		(1 << 0)
#define WLBT_BAAW_ACCESS_CTRL		(WLBT_BAAW_CON_INIT_DONE | WLBT_BAAW_CON_EN_WRITE | WLBT_BAAW_CON_EN_READ)

#define WLBT_CBUS_BAAW_0_START          0xA0000000		// MAILBOX_AP2WLBT
#define WLBT_CBUS_BAAW_0_END            0xA000FFFF
#define WLBT_CBUS_BAAW_1_START          0xA0020000		// MAILBOX_CP2WLBT
#define WLBT_CBUS_BAAW_1_END            0xA002FFFF
#define WLBT_CBUS_BAAW_2_START          0xA0040000		// MAILBOX_GNSS2WLBT, MAILBOX_APM2WLBT, MAILBOX_WLBT2ABOX, MAILBOX_WLBT2CHUB
#define WLBT_CBUS_BAAW_2_END            0xA007FFFF
#define WLBT_CBUS_BAAW_3_START          0xA0080000		// SYSREG_COMBINE_CHUB2WLBT
#define WLBT_CBUS_BAAW_3_END            0xA008FFFF
#define WLBT_CBUS_BAAW_4_START          0xA0090000		// USI_CHUB0, USI_CHUB1, USI_CHUB2, I2C_CHUB1, I2C_CHUB2, USI_CHUB3, GPIO_CHUB, GPIO_CHUBEINT
#define WLBT_CBUS_BAAW_4_END            0xA010FFFF
#define WLBT_CBUS_BAAW_5_START          0xA0110000		// GPIO_CMGP
#define WLBT_CBUS_BAAW_5_END            0xA011FFFF
#define WLBT_CBUS_BAAW_6_START          0xA0120000		// SYSREG_CMGP2WLBT
#define WLBT_CBUS_BAAW_6_END            0xA012FFFF
#define WLBT_CBUS_BAAW_7_START          0xA0130000		// USI_CMGP0, I2C_CMGP0, USI_CMGP1, I2C_CMGP1, USI_CMGP2, I2C_CMGP2, USI_CMGP3, I2C_CMGP3, USI_CMGP4, I2C_CMGP4, I3C_CMGP0, I3C_CMGP1
#define WLBT_CBUS_BAAW_7_END            0xA01EFFFF
#define WLBT_CBUS_BAAW_8_START          0xA01F0000		// ADC_CMGP0, ADC_CMGP1 
#define WLBT_CBUS_BAAW_8_END            0xA020FFFF
#define WLBT_CBUS_BAAW_9_START          0xA0210000		// CHUB_SRAM
#define WLBT_CBUS_BAAW_9_END            0xA02FFFFF

#define WLBT_PBUS_MBOX_CP2WLBT_BASE	0x11B60000
#define WLBT_PBUS_MBOX_GNSS2WLBT_BASE	0x11B80000
#define WLBT_PBUS_MBOX_APM2WLBT_BASE	0x11B90000
#define WLBT_PBUS_MBOX_AP2WLBT_BASE	0x11B40000
#define WLBT_PBUS_MBOX_WLBT2ABOX_BASE	0x11BA0000
#define WLBT_PBUS_MBOX_WLBT2CHUB_BASE	0x11BB0000
#define WLBT_PBUS_GPIO_CMGP_BASE	0x11430000
#define WLBT_PBUS_ADC_CMGP_AP_BASE	0x11A80000
#define WLBT_PBUS_ADC_CMGP_CP_BASE	0x11A90000
#define WLBT_PBUS_SYSREG_CMGP2WLBT_BASE	0x11490000
#define WLBT_PBUS_CHUB_BASE             0x10E00000
#define WLBT_PBUS_SYSREG_COMBINE_CHUB2WLBT 0x11140000
#define WLBT_PBUS_USI_CHUB0 0x11170000
#define WLBT_PBUS_USI_CMGP0 0x11500000

/* CHIP_VERSION_ID SFR (remap block) 0x14c50410
 */
#define CHIP_VERSION_ID_OFFSET          0x414
#define CHIP_VERSION_ID_VER_MASK        0xFFFFFFFF      /* [00:31] Version ID */
#define CHIP_VERSION_ID_IP_PMU          0x0000F000      /* [12:15] PMU ROM Rev */
#define CHIP_VERSION_ID_IP_MINOR        0x000F0000      /* [16:19] Minor Rev */
#define CHIP_VERSION_ID_IP_MAJOR        0x00F00000      /* [20:23] Major Rev */
#define CHIP_VERSION_ID_IP_PMU_SHIFT    12
#define CHIP_VERSION_ID_IP_MINOR_SHIFT  16
#define CHIP_VERSION_ID_IP_MAJOR_SHIFT  20

/* TZASC (TrustZone Address Space Controller) configuration for Katmai onwards */
#define EXYNOS_SET_CONN_TZPC    0
#define SMC_CMD_CONN_IF         (0x82000710)
#endif /* __MIF_REG_3830_H */

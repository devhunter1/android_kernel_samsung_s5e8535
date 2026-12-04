// SPDX-License-Identifier: GPL-2.0-only
/* cal_regs.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#pragma once

/*******************************************************
 *********************** Defines ***********************
 *******************************************************/
#define INT_OFFSET	0x14
#define INTGR		0x8
#define INTCR		0xC
#define INTMR		0x10
#define INTSR		0x14
#define INTMSR		0x18

#define WDTCHDOG_TIMER_MASK (0x1 << 5)
#define INTERRUPT_GENERATION_MASK (0x1 << 2)

#define REG_WDT_WTCON 0x0
#define REG_WDT_WTDAT 0x4
#define REG_WDT_WTCNT 0x8
#define REG_WDT_WTCLRINT 0xC
#define REG_WDT_WTMINCNT 0x10

/*******************************************************
 ************************ Enums ************************
 *******************************************************/
enum {
	DCPU_REG_MCU = 0,
	DCPU_REG_SYS,
	DCPU_MBOX_AP,
	DCPU_MBOX_APM,
	DCPU_MBOX_CHUB,
	DCPU_REG_WDT,
	DCPU_REG_MAX,
};

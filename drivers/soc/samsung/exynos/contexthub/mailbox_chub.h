/*
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */

#ifndef __MAILBOX_CHUB_H__
#define __MAILBOX_CHUB_H__

#include <linux/irqreturn.h>
#include "mailbox.h"

enum IPC_INT {
	IPC_INT_INIT = 0,
	IPC_INT_A2C_DATA,
	IPC_INT_C2A_DATA,
	IPC_INT_A2C_WAKE_CLR,
	IPC_INT_C2A_WAKE_CLR,
	IPC_INT_A2C_WAKE,
	IPC_INT_C2A_WAKE,
	IPC_INT_DIRECT,
	IPC_INT_LOG,
	IPC_INT_ALIVE = 15,
	IPC_INT_MAX,
};

enum AP_STAT {
	AP_RESUME_NOIRQ = 1,
	AP_SUSPEND_NOIRQ,
	AP_PREPARE,
	AP_COMPLETE,
	AP_SUSPEND,
	AP_RESUME,
	AP_ALIVE_CHECK,
};

enum IPC_DIRECT {
	IPC_DIRECT_RESET_HARDFUALT = 0,
	IPC_DIRECT_MULTI_OS,
	IPC_DIRECT_RESET_ASSERT,
	IPC_DIRECT_IPC_ERROR,
	IPC_DIRECT_DEBUG,
};

struct chub_direct_message {
	 u16 evt;
	 u16 data;
};

#define SR_C2A_DIRECT	MAILBOX_SR0
#define SR_A2C_DIRECT	MAILBOX_SR1
#define SR_IRQ			MAILBOX_SR2
#define SR_AP_STAT		MAILBOX_SR3

void mailboxChubOpen(void *base);
irqreturn_t mailbox_irq_handler(int irq, void *data);

#endif

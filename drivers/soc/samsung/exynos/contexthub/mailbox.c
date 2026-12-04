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

#include <linux/io.h>
#include <kunit/visibility.h>
#include "mailbox.h"

#define REG_MAILBOX_IS_VERSION	0x0004 //Version Information
#define REG_MAILBOX_INTGR0		0x0008 //Interrupt Generation Register
#define REG_MAILBOX_INTCR0		0x000C //Interrupt Clear Register
#define REG_MAILBOX_INTMR0		0x0010 //Interrupt Mask Register
#define REG_MAILBOX_INTSR0		0x0014 //Interrupt Status Register
#define REG_MAILBOX_INTMSR0		0x0018 //Interrupt Mask Status
#define REG_MAILBOX_INTGR1		0x001C //Interrupt Generation Register
#define REG_MAILBOX_INTCR1		0x0020 //Interrupt Clear Register
#define REG_MAILBOX_INTMR1		0x0024 //Interrupt Mask Register
#define REG_MAILBOX_INTSR1		0x0028 //Interrupt Status Register
#define REG_MAILBOX_INTMSR1		0x002C //Interrupt Mask Status Register
#define REG_MAILBOX_SR0			0x0100 //Shared Register 0
#define REG_MAILBOX_SR1			0x0104 //Shared Register 1
#define REG_MAILBOX_SR2			0x0108 //Shared Register 2
#define REG_MAILBOX_SR3			0x010C //Shared Register 3

#define MAILBOX_SR_NUM			4

#define DBG_ENABLE	0

enum MailboxStat {
	MAILBOX_STAT_CLOSE,
	MAILBOX_STAT_OPEN,
};

struct MailboxInfo {
	uint64_t baseAddr;
	bool isMaster;
	enum MailboxStat stat;
};

static struct MailboxInfo mMailboxInfo[MAILBOX_MAX];

VISIBLE_IF_KUNIT inline uint32_t mailboxGetStat(uint32_t id)
{
	return mMailboxInfo[id].stat;
}
EXPORT_SYMBOL_IF_KUNIT(mailboxGetStat);

void mailboxSetSharedReg(uint32_t id, uint32_t num, uint32_t val) {

	if (num >= MAILBOX_SR_NUM) {
		return;
	}

	if (mailboxGetStat(id) == MAILBOX_STAT_CLOSE) {
		return;
	}

	__raw_writel(val, (void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_SR0 + (num * 4)));
}

uint32_t mailboxGetSharedReg(uint32_t id, uint32_t num) {

	if (num >= MAILBOX_SR_NUM) {
		return 0;
	}

	if (mailboxGetStat(id) == MAILBOX_STAT_CLOSE) {
		return 0;
	}

	return __raw_readl((void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_SR0 + (num * 4)));
}

uint32_t mailboxGetVersion(uint32_t id) {

	if (mailboxGetStat(id) == MAILBOX_STAT_CLOSE) {
		return 0;
	}

	return __raw_readl((void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_IS_VERSION));
}

uint16_t mailboxGetIntStat(uint32_t id) {

	uint16_t intStat;

	if (mailboxGetStat(id) == MAILBOX_STAT_CLOSE) {
		return 0;
	}

	if (mMailboxInfo[id].isMaster)
		intStat = __raw_readl((void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_INTSR0)) >> MAILBOX_INT_MAX;
	else
		intStat = __raw_readl((void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_INTSR1));

	return intStat;
}

void mailboxSetInterrupt(uint32_t id, uint16_t interrupt) {

	if (mailboxGetStat(id) == MAILBOX_STAT_CLOSE) {
		return;
	}

	if (mMailboxInfo[id].isMaster)
		__raw_writel(interrupt, (void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_INTGR1));
	else
		__raw_writel(interrupt << MAILBOX_INT_MAX, (void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_INTGR0));
}

void mailboxClearInterrupt(uint32_t id, uint16_t interrupt) {

	if (mailboxGetStat(id) == MAILBOX_STAT_CLOSE) {
		return;
	}

	if (mMailboxInfo[id].isMaster)
		__raw_writel(interrupt << MAILBOX_INT_MAX, (void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_INTCR0));
	else
		__raw_writel(interrupt, (void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_INTCR1));
}

void mailboxClearInterruptAll(uint32_t id) {
	mailboxClearInterrupt(id, 0xFFFF);
}

void mailboxSetInterruptMask(uint32_t id, uint16_t interrupt) {
	uint32_t regValue;

	if (mailboxGetStat(id) == MAILBOX_STAT_CLOSE) {
		return;
	}

	if (mMailboxInfo[id].isMaster) {
		regValue = __raw_readl((void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_INTMR0));
		regValue |= (interrupt << MAILBOX_INT_MAX);
		__raw_writel(regValue, (void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_INTMR0));
	} else {
		regValue = __raw_readl((void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_INTMR1));
		regValue |= interrupt;
		__raw_writel(regValue, (void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_INTMR1));
	}
}

void mailboxClearInterruptMask(uint32_t id, uint16_t interrupt) {
	uint32_t regValue;

	if (mailboxGetStat(id) == MAILBOX_STAT_CLOSE) {
		return;
	}

	if (mMailboxInfo[id].isMaster) {
		regValue = __raw_readl((void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_INTMR0));
		regValue &= ~(interrupt << MAILBOX_INT_MAX);
		__raw_writel(regValue, (void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_INTMR0));
	} else {
		regValue = __raw_readl((void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_INTMR1));
		regValue &= ~interrupt;
		__raw_writel(regValue, (void *)(mMailboxInfo[id].baseAddr + REG_MAILBOX_INTMR1));
	}
}

void mailboxOpen(uint32_t id, uint64_t base, bool isMaster) {
	struct MailboxInfo *mailbox = mMailboxInfo + id;

	mailbox->stat = MAILBOX_STAT_OPEN;
	mailbox->baseAddr = base;
	mailbox->isMaster = isMaster;

	mailboxClearInterruptAll(id);
}

void mailboxClose(uint32_t id) {
	struct MailboxInfo *mailbox = mMailboxInfo + id;

	mailbox->stat = MAILBOX_STAT_CLOSE;
}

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

#ifndef __MAILBOX_H__
#define __MAILBOX_H__

#include <linux/types.h>

#define MAILBOX_INT_MAX			16

#define MAILBOX_CHUB			0
#define MAILBOX_MAX				1

#define MAILBOX_SR0				0
#define MAILBOX_SR1				1
#define MAILBOX_SR2				2
#define MAILBOX_SR3				3

void mailboxOpen(uint32_t id, uint64_t base, bool isMaster);
void mailboxClose(uint32_t id);
void mailboxClearInterruptAll(uint32_t id);
void mailboxClearInterrupt(uint32_t id, uint16_t intStat);
void mailboxSetInterrupt(uint32_t id, uint16_t interrupt);
void mailboxSetInterruptMask(uint32_t id, uint16_t interrupt);
void mailboxClearInterruptMask(uint32_t id, uint16_t intStat);
uint16_t mailboxGetIntStat(uint32_t id);
uint32_t mailboxGetVersion(uint32_t id);
void mailboxSetSharedReg(uint32_t id, uint32_t num, uint32_t val);
uint32_t mailboxGetSharedReg(uint32_t id, uint32_t num);
#endif

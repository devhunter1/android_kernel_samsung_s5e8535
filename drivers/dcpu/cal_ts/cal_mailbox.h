// SPDX-License-Identifier: GPL-2.0-only
/* cal_msg.h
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
#define DCPU_MBOX_RX_MASK	(0xFFFF0000)

#define MCUCTRL		0x0
#define IS_VERSION	0x4

/* AP(0), DCPU(1) */
#define MIF_INIT	0xBC
#define SEMACON_0	0xC0
#define SEMASTATE_0	0xC8
#define SEMACON_1	0xE0
#define SEMASTATE_1	0xE8
#define SEMAPHORE	0xF0

/* ISSR0:0x100, ISSR1:0x104, ... ISSR4:0x10C */
#define ISSR_BASE	0x100
#define ISSR_OFFSET	0x4

/*******************************************************
 ************************ Enums ************************
 *******************************************************/
enum dcpu_mbox_direction {
	MBOX_INBOX = 0,
	MBOX_OUTBOX,
	DCPU_MAIL_MAX,
};

/*******************************************************
 ***************** Function Declarator *****************
 *******************************************************/
int cal_mailbox_clear_irq(void);
struct cal_msg *get_cal_mbox(void);

// SPDX-License-Identifier: GPL-2.0-only
/* cal_mbox.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 * Authors:
 *	Sung Yun Kim <ksy0584.kim@samsung.com>
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */
#include "dcpu_interface.h"
#include "cal_common.h"

/*******************************************************
 *********************** Defines ***********************
 *******************************************************/
#define dcpu_mailbox_read(offset) dcpu_read_io(DCPU_MBOX_AP, offset)
#define dcpu_mailbox_write(offset, val) dcpu_write_io(DCPU_MBOX_AP, offset, val)
#define dcpu_mailbox_write_mask(offset, val, mask) dcpu_write_io_mask(DCPU_MBOX_AP, offset, val, mask)

/*******************************************************
 ********************** Functions **********************
 *******************************************************/
int cal_mailbox_read(int buf_id)
{
	int val;

	val = dcpu_mailbox_read(buf_id * ISSR_OFFSET + ISSR_BASE);
	dcpu_info("received mbox: %d\n", val);

	return 0;
}

int cal_mailbox_write(int id, int val)
{
	dcpu_mailbox_write(id * ISSR_OFFSET + ISSR_BASE, val);

	return 0;
}

int cal_mailbox_set_irq(void)
{
	int id = MBOX_INBOX;
	u32 irq_status = dcpu_mailbox_read(id * INT_OFFSET + INTSR);

	dcpu_mailbox_write(id * INT_OFFSET + INTCR, irq_status & DCPU_MBOX_RX_MASK);

	return irq_status;
}

int cal_mailbox_clear_irq(void)
{
	int id = MBOX_INBOX;

	dcpu_mailbox_write(id * INT_OFFSET + INTCR, DCPU_MBOX_RX_MASK);

	return 0;
}

int cal_mailbox_send(u32 mbox)
{
	int id = MBOX_OUTBOX;
	u32 mask;
	// if (mbox >= MSG_AP2DCPU_FROMAP_MAX) {
	// 	dcpu_err("invalid mbox: %d\n", mbox);
	// 	return;
	// }

	mask = ((u32)1 << mbox);
	dcpu_mailbox_write_mask(id * INT_OFFSET + INTGR, mask, mask);

	return 0;
}

static struct cal_msg cal_mbox_ops = {
	.read = cal_mailbox_read,
	.write = cal_mailbox_write,
	.send = cal_mailbox_send,
	.set_irq = cal_mailbox_set_irq,
	.clear_irq = cal_mailbox_clear_irq,
};

struct cal_msg *get_cal_mbox(void)
{
	return &cal_mbox_ops;
}

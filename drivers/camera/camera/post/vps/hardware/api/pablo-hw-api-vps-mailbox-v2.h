/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series VPS driver
 *
 * Copyright (c) 2026 Samsung Electronics Co., Ltd.
 *	http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef PERI_MAILBOX_V2_H_
#define PERI_MAILBOX_V2_H_

#include <linux/version.h>

#define MAILBOX_INTR_H2V_MAX	4
#define MAILBOX_INTR_V2H_MAX	5
#define MAILBOX_SHARED_MAX	64

/*
 *  +-----------------------------+-----------  <--- The mailbox register start address
 *  |      struct mailbox_sfr     |    |     |       (0x291C1000)
 *  +-----------------------------+----------|  <--- VPS_R_MBOX__FROM_HOST__TO_VCPU_0
 *  |      struct mailbox_header  |    |     |       (0x291C1058)
 *  +-----------------------------+----------|

 *  +-----------------------------+-----------  <--- The mailbox base address
 *  |      Mailbox #1             |          |       DSRAM(0x291EDC00)
 *  |    host to vcpu (normal)    |          |
 *  +-----------------------------+          |
 *  |      Mailbox #2             |          |
 *  |    vcpu to host (response)  |          |
 *  +-----------------------------+-----------
 *  |      Mailbox #3             |          |
 *  |    vcpu to host (log)       |          |
 *  +-----------------------------+-----------
 */

#define VCPU_RSVD_N(str, end) u32 reserved##str[((end - str) >> 2) - 1]

enum INTREQ_DIR {
	INT_TO_HOST = 0,
	INT_TO_CASIP = INT_TO_HOST,
	INT_TO_CQ = INT_TO_CASIP,
	INT_TO_VCPU = 1,
	UNUSED_DIR_2,
	UNUSED_DIR_3,
	UNUSED_DIR_4,
	UNUSED_DIR_5,
	UNUSED_DIR_6,
	UNUSED_DIR_7,
	UNUSED_DIR_8,
	INTREQ_DIR_MAX
};

enum INTREQ_GRP {
	HOST_AND_VCPU_0 = 0, /* between VCPU and HOST */
	HOST_AND_VCPU_1,
	VCPU_TO_HOST_REPORT = HOST_AND_VCPU_1, /* VCPU to HOST for log report */
	HOST_AND_VCPU_2,
	HOST_AND_VCPU_3,
	CASIP0_TO_VCPU,
	CASIP1_TO_VCPU,
	CQ_TO_VCPU,
	INTREQ_GRP_MAX
};

struct intr_ctrl_regs {
	u32 gr; /* Interrupt Generation Register */
	u32 cr; /* Interrupt Clear Register */
	u32 mr; /* Interrupt Mask register */
	u32 sr; /* Interrupt Status Register */
	u32 msr; /* Interrupt Mask Status Register */
};

struct sema_state {
	/* 0x00c0 */
	u32 semacon;
	/* 0x00c0 ~ 0x00c8 */
	VCPU_RSVD_N(0x00c0, 0x00c8);
	/* 0x00c8 */
	u32 semastate;
};

struct mbox_regs {
	u32 mcuctrl;
	/* 0x0004 */
	u32 is_version;
	/* 0x0008 ~ 0x00B8 r means "interrupt rising direction"*/
	struct intr_ctrl_regs r_dir[INTREQ_DIR_MAX];
	/* 0x00bc */
	u32 mif_init;
	/* 0x00c0 ~ 0x00e8 */
	struct sema_state sema0;
	/* 0x00c8 ~ 0x00e0 */
	VCPU_RSVD_N(0x00c8, 0x00e0);
	/* 0x00c0 ~ 0x00e8 */
	struct sema_state sema1;
	/* 0x00c8 ~ 0x00f0 */
	VCPU_RSVD_N(0x00e8, 0x00f0);
	/* 0x00f0 */
	u32 semaphore;
	/* 0x00f0 ~ 0x0100 */
	VCPU_RSVD_N(0x00f0, 0x0100);
	/* 0x0100 ~ 0x01fc */
	u32 shared[MAILBOX_SHARED_MAX];
	/* 0x01fc, 0x1000 */
	VCPU_RSVD_N(0x01fc, 0x1000);
};

struct mailbox_sfr {
	struct mbox_regs grp[INTREQ_GRP_MAX];
	u32 data[MAILBOX_SHARED_MAX];
};

#endif	/* PERI_MAILBOX_V2_H_ */

/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series VPS driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *	http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef PERI_MAILBOX_V1_H_
#define PERI_MAILBOX_V1_H_

#include <linux/version.h>

#define MAILBOX_INTR_MAX		4
#define MAILBOX_SHARED_MAX 160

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

struct mailbox_sfr {
	u32 enable[MAILBOX_INTR_MAX];
	u32 status[MAILBOX_INTR_MAX];
	u32 mstatus[MAILBOX_INTR_MAX];
	u32 h2v_intr[MAILBOX_INTR_MAX];
	u32 v2h_intr[MAILBOX_INTR_MAX];
	u32 c2v_intr[MAILBOX_INTR_MAX];
	u32 data[MAILBOX_SHARED_MAX];
};

#endif	/* PERI_MAILBOX_V1_H_ */

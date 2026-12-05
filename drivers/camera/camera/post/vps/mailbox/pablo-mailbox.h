/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series VPS driver
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *	http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef PERI_MAILBOX_H_
#define PERI_MAILBOX_H_

#include <linux/version.h>

#define MAILBOX_FW_SIGNATURE		0x0C0FFEE0
#define MAILBOX_HOST_SIGNATURE		0xC0DEC0DE

#define MAILBOX_H2VCTRL_NORMAL		0
#define MAILBOX_H2VCTRL_MAX		1

#define MAILBOX_V2HCTRL_RESPONSE	0
#define MAILBOX_V2HCTRL_REPORT		1
#define MAILBOX_V2HCTRL_MAX		2

#define MAX_MAILBOX			3
#define	MAILBOX_1_SIZE			SZ_4K
#define	MAILBOX_2_SIZE			SZ_4K
#define	MAILBOX_3_SIZE			SZ_1K

#define MAILBOX_SIZE			(MAILBOX_1_SIZE + MAILBOX_2_SIZE + MAILBOX_3_SIZE)
#define MAILBOX_REPORT_SIZE		MAILBOX_3_SIZE

#define MAILBOX_DUMP_SIZE  0x120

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

struct mailbox_ctrl {
	u32 sgmt_ofs; /* plus offset from the mailbox base address */
	u32 sgmt_len; /* plus length in byte from sgmt_ofs */
	u32 wptr;
	u32 rptr;
};

struct fw_stats {
	/* utilization in us per second */
	u32 cpu_utilization;
	u32 scaler_utilization;
	u32 casip_utilization;
	u32 npe_utilization;
};

struct casip_bin_info {
	u32 pm_addr;
	u32 pm_size;
	u32 dm_addr;
	u32 dm_size;
};

struct vps_mbox_info {
	u32 dva_addr;
	u32 dva_size;
};

/* mailbox header size is 108 byte (0x6c) */
struct mailbox_hdr {
	/* firmware should update this after firmware initialization is done */
	u32 fw_signature;
	/* host should update this after host configuration is done */
	u32 host_signature;
	/* vps hardware version info */
	u32 hw_info;
	/* for warm boot of firmware boottype to be set as warm boot signature */
	u32 boottype;
	struct fw_stats stats;
	struct mailbox_ctrl h2vctrl[MAILBOX_H2VCTRL_MAX];
	struct mailbox_ctrl v2hctrl[MAILBOX_V2HCTRL_MAX];
	struct casip_bin_info casip_info;
	u32 log_dram;
	/* this means the time when read trigger is generated on report mailbox */
	u32 log_level;
	/* start time in micro second at boot */
	u32 debug_time;
	/* firmware boot progress */
	u32 debug_code;
	u32 freq_in_use;
	/* it used when setting up from driver for compatibility with other project.*/
	struct vps_mbox_info use_mbox_dva;
};

void mailbox_send_interrupt(u32 idx);

static u32 VPS_MAILBOX_SECTION_CONFIG[MAX_MAILBOX] = {
	MAILBOX_1_SIZE, /* Size of 1st mailbox */
	MAILBOX_2_SIZE, /* Size of 2nd mailbox */
	MAILBOX_3_SIZE, /* Size of 3rd mailbox */
};

#define VPS_MBOX_BASE(x)		(x)
#define VPS_MAILBOX_GET_CTRL(x, y)	((x)+(y))

#endif	/* PERI_MAILBOX_H_ */

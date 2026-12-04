/* SPDX-License-Identifier: GPL-2.0 */
/****************************************************************************
 *
 * Copyright (c) 2012 - 2025 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/

#ifndef __SCSC_DCTAS_H__
#define __SCSC_DCTAS_H__

#include <linux/version.h>
#include "scsc_mx_module.h"
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 4, 0))
#include IN_SCSC_INC(scsc_wakelock.h)
#else
#include <linux/wakelock.h>
#endif
#include IN_SCSC_INC(scsc_logring.h)


#define OFFSET_WPAN_TEAR_COUNTER	(0x2000)
#define OFFSET_WPAN_STATE		(0x2001)
#define OFFSET_WPAN_AVERAGE		(0x2002)

#define DCTAS_STATE_NOT_ASSIGNED	(0x00)
#define DCTAS_STATE_UNUSED		(0x01)
#define DCTAS_STATE_USED		(0x02)

#define DCTAS_AVERAGE_LOW		(0x00)
#define DCTAS_AVERAGE_MIDLOW		(0x01)
#define DCTAS_AVERAGE_MID		(0x02)
#define DCTAS_AVERAGE_MIDHIGH		(0x03)
#define DCTAS_AVERAGE_HIGH		(0x04)
#define DCTAS_AVERAGE_OVER		(0x05)
#define DCTAS_AVERAGE_UNDERLOW		(0x99)

#define DCTAS_TURN_OFF_30S		(30000)

#define CP_SHMEM_READ_U8(dctas, offset) (*((u8 *)dctas.cp_base_addr + (offset)))
#define CP_SHMEM_WRITE_U8(dctas, offset, v) (*((u8 *)dctas.cp_base_addr + (offset)) = v)

struct scsc_bt_dctas {
	bool			dctas_initialized;
	struct scsc_wake_lock	wpan_wl_dctas;
	void __iomem		*cp_base_addr;
	struct delayed_work	wpan_off_average_work;
};

void scsc_bt_dctas_init(void);
void scsc_bt_dctas_deinit(void);

void scsc_bt_dctas_wpan_on(void);
void scsc_bt_dctas_wpan_off(void);

#endif /* __SCSC_DCTAS_H__ */

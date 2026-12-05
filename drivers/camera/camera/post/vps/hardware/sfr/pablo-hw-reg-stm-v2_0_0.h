/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2026 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef CAMERAPP_SFR_VPS_STM_V2_0_0_H
#define CAMERAPP_SFR_VPS_STM_V2_0_0_H

#define VPS_STM_BASE 0x29113000
#define VPS_SYSREG_BASE 0x29040000
#define CSSYS_VPS_BASE 0x29110000

#define CSSYS_VPS_I_EXT_QACTIVE 0x424

#define CSSYS_VPS_SW_QACTIVE 0x602C
#define CSSYS_VPS_PWR_EN 0x6030
#define CSSYS_VPS_STM_SEL 0x6034
#define CSSYS_VPS_TO_DETECT 0x6004

#define VPS_STMHEBSR 0xd60
#define VPS_STMHEER 0xd00
#define VPS_STMHEMCR 0xd64
#define VPS_STMTCSR 0xe80
#define VPS_STMLAR 0xfb0

#define VPS_STM_LAR_UNLOCK 0xC5ACCE55
#define VPS_STM_LAR_LOCK 0x0

#endif

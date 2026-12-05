/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef IS_GROUP_MGR_CONFIG_H
#define IS_GROUP_MGR_CONFIG_H

/* #define DEBUG_AA */
/* #define DEBUG_FLASH */

#define OTF_ASYNC_SHOTS 1
#define OTF_SYNC_SHOTS	1
#define M2M_ASYNC_SHOTS 1

#define GROUP_STREAM_INVALID	0xFFFFFFFF

#define GROUP_ID_SS0 0
#define GROUP_ID_SS1 1
#define GROUP_ID_SS2 2
#define GROUP_ID_SS3 3
#define GROUP_ID_PAF0 4 /* For Backward compatilility */
#define GROUP_ID_3AA0 5
#define GROUP_ID_3AA1 6
#define GROUP_ID_ISP0 7
#define GROUP_ID_MCS0 8
#define GROUP_ID_MCS1 9
#define GROUP_ID_MAX 10
#define GROUP_ID(id) (1UL << (id))

#define GROUP_SLOT_SENSOR 0
#define GROUP_SLOT_PAF 1
#define GROUP_SLOT_3AA 2
#define GROUP_SLOT_ISP 3
#define GROUP_SLOT_MCS 4
#define GROUP_SLOT_MAX 5

#define GROUP_ID_3AA_MAX 2

#define IS_SENSOR_GROUP(id) ((id) <= GROUP_ID_SS3)

static const u32 slot_to_gid[GROUP_SLOT_MAX] = {
	[GROUP_SLOT_SENSOR] = GROUP_ID_SS0,
	[GROUP_SLOT_PAF] = GROUP_ID_PAF0,
	[GROUP_SLOT_3AA] = GROUP_ID_3AA0,
	[GROUP_SLOT_ISP] = GROUP_ID_ISP0,
	[GROUP_SLOT_MCS] = GROUP_ID_MCS0,
};

static const char *const group_id_name[GROUP_ID_MAX + 1] = {
	[GROUP_ID_SS0] = "G:SS0",
	[GROUP_ID_SS1] = "G:SS1",
	[GROUP_ID_SS2] = "G:SS2",
	[GROUP_ID_SS3] = "G:SS3",
	[GROUP_ID_PAF0] = "G:PDP0",
	[GROUP_ID_3AA0] = "G:IPP0",
	[GROUP_ID_3AA1] = "G:IPP1",
	[GROUP_ID_ISP0] = "G:ITP",
	[GROUP_ID_MCS0] = "G:MCSC0",
	[GROUP_ID_MCS1] = "G:MCSC1",
	[GROUP_ID_MAX] = "G:MAX" };

#endif

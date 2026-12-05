/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung EXYNOS CAMERA PostProcessing VPS driver
 *
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef VPS_PROFILE_H
#define VPS_PROFILE_H

#include <linux/types.h>
#include <linux/ktime.h>

#define ENABLE_RESULT_PRINT 1

enum vps_profile_type {
	PROFILE_TYPE_FIRMWARE_START = 0,
	PROFILE_TYPE_FIRMWARE_END = 0xFF,
	PROFILE_TYPE_FIRMWARE_LOAD_TIME = PROFILE_TYPE_FIRMWARE_START,
	PROFILE_TYPE_FIRMWARE_PROCESS_TIME,
	PROFILE_TYPE_FIRMWARE_UNLOAD_TIME,
	PROFILE_TYPE_HW_NPE_TIME,

	PROFILE_TYPE_HW_CASIP_TIME,
	PROFILE_TYPE_HW_CASIP_KERNEL_TIME,
	PROFILE_TYPE_HW_CASIP_IDMA_TIME,
	PROFILE_TYPE_HW_CASIP_ODMA_TIME,
	PROFILE_TYPE_HW_CASIP_SCALER_TIME,

	PROFILE_TYPE_DRIVER_START = 0x100,
	PROFILE_TYPE_DRIVER_LOAD_CMD = PROFILE_TYPE_DRIVER_START,
	PROFILE_TYPE_DRIVER_BUF_PREPARE,
	PROFILE_TYPE_DRIVER_BUF_QUEUE,
	PROFILE_TYPE_DRIVER_QBUF,
	PROFILE_TYPE_DRIVER_BUF_FINISH,
	PROFILE_TYPE_DRIVER_DQBUF,
	PROFILE_TYPE_DRIVER_UNLOAD_CMD,
	PROFILE_TYPE_DRIVER_PURGE_CMD,
	PROFILE_TYPE_DRIVER_PROCESS_CMD,
	PROFILE_TYPE_DRIVER_EXECUTE_GRAPH,
	PROFILE_TYPE_DRIVER_DMA_MAP,
	PROFILE_TYPE_DRIVER_MAX,
	PROFILE_TYPE_DRIVER_END = 0x1FF,

	PROFILE_TYPE_FRAMEWORK_START = 0x200,
	PROFILE_TYPE_FRAMEWORK_END = 0x2FF,

	PROFILE_TYPE_MAX = 0x300,
	PROFILE_TYPE_NONE = 0xFFFFFFFF,
};

#define PROF_DRV_START PROFILE_TYPE_DRIVER_START
#define PROF_DRV_MAX   (PROFILE_TYPE_DRIVER_MAX - PROF_DRV_START)

static const char *vps_profile_name[PROF_DRV_MAX] = {
	"DRIVER_LOAD_CMD",    "DRIVER_BUF_PREPARE",   "DRIVER_BUF_QUEUE",  "DRIVER_QBUF",
	"BUF_FINISH",	      "DRIVER_DQBUF",	      "DRIVER_UNLOAD_CMD", "DRIVER_PURGE_CMD",
	"DRIVER_PROCESS_CMD", "DRIVER_EXECUTE_GRAPH", "DRIVER_DMA_MAP"
};

struct vps_profile_data {
	u32 count;
	u32 sum_time_us;
	u32 min_time_us;
	u32 max_time_us;
};

struct vps_profile_info {
	struct vps_profile_data data[PROF_DRV_MAX];
	ktime_t start_time[PROF_DRV_MAX];
	atomic_t enable;
	u32 graph_id;
	int dma_fd;
};

int vps_profile_get_enable(u32 index);
void vps_profile_init(void);
void vps_profile_enable(u32 index);
void vps_profile_disable(u32 index, ulong data_addr);
void vps_profile_start(u32 graph_id, u32 index);
void vps_profile_late_start(u32 graph_id, ktime_t update_time, u32 index);
void vps_profile_end(u32 graph_id, u32 index);

#endif /* VPS_PROFILE_H */

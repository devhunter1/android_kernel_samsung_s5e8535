// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung EXYNOS CAMERA PostProcessing vps driver
 *
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-vps-profile.h"
#include "pablo-vps-graph.h"
#include "is-time.h"

static struct vps_profile_info profile_info[VPS_GRAPH_MAX];

static struct vps_profile_info *vps_profile_find_info(u32 graph_id)
{
	struct vps_profile_info *info = NULL;

	for (int i = 0; i < VPS_GRAPH_MAX; i++) {
		if (atomic_read(&profile_info[i].enable) &&
		    (profile_info[i].graph_id == graph_id)) {
			info = &profile_info[i];
			break;
		}
	}

	return info;
}

#if ENABLE_RESULT_PRINT
static void vps_profile_print(u32 graph_id)
{
	struct vps_profile_info *info = vps_profile_find_info(graph_id);
	int i;

	if (!info)
		return;

	pr_info("----------------------------------------------------------------------\n");
	pr_info("-----------VPS DEVICE DRIVER PERFORMANCE REPORT(graph_id:%d)----------\n",
		graph_id);
	pr_info("----------------------------------------------------------------------\n");

	for (i = 0; i < PROF_DRV_MAX; i++) {
		pr_info("%-20s - min:%5uus, max:%6uus, avg:%5uus, cnt:%3u\n", vps_profile_name[i],
			(info->data[i].min_time_us == 0xFFFFFFFF) ? 0 : info->data[i].min_time_us,
			info->data[i].max_time_us, info->data[i].sum_time_us / info->data[i].count,
			info->data[i].count);
	}

	pr_info("----------------------------------------------------------------------\n");
}
#endif

int vps_profile_get_enable(u32 graph_id)
{
	struct vps_profile_info *info = vps_profile_find_info(graph_id);

	if (!info)
		return 0;

	return atomic_read(&info->enable);
}
EXPORT_SYMBOL_GPL(vps_profile_get_enable);

static void vps_profile_clear(struct vps_profile_info *info)
{
	int i;

	if (!info)
		return;

	atomic_set(&info->enable, 0);
	info->graph_id = 0;
	info->dma_fd = -1;
	for (i = 0; i < PROF_DRV_MAX; i++) {
		info->data[i].count = 0;
		info->data[i].sum_time_us = 0;
		info->data[i].min_time_us = 0xFFFFFFFF; /* max u32 value */
		info->data[i].max_time_us = 0;
		info->start_time[i] = 0;
	}
}

void vps_profile_init(void)
{
	struct vps_profile_info *info;
	int i;

	for (i = 0; i < VPS_GRAPH_MAX; i++) {
		info = &profile_info[i];
		vps_profile_clear(info);
	}
}
EXPORT_SYMBOL_GPL(vps_profile_init);

void vps_profile_enable(u32 graph_id)
{
	for (int i = 0; i < VPS_GRAPH_MAX; i++) {
		if (atomic_cmpxchg(&profile_info[i].enable, 0, 1) == 0) {
			profile_info[i].graph_id = graph_id;
			break;
		}
	}
}
EXPORT_SYMBOL_GPL(vps_profile_enable);

void vps_profile_disable(u32 graph_id, ulong data_addr)
{
	struct vps_profile_info *info = vps_profile_find_info(graph_id);

	if (!info)
		return;

	memcpy((void *)data_addr + sizeof(struct vps_profile_data) * PROF_DRV_START, &info->data,
	       sizeof(struct vps_profile_data) * PROF_DRV_MAX);
#if ENABLE_RESULT_PRINT
	vps_profile_print(graph_id);
#endif
	vps_profile_clear(info);
}
EXPORT_SYMBOL_GPL(vps_profile_disable);

void vps_profile_start(u32 graph_id, u32 index)
{
	struct vps_profile_info *info = vps_profile_find_info(graph_id);

	if (!info)
		return;

	info->start_time[index - PROF_DRV_START] = ktime_get();
}
EXPORT_SYMBOL_GPL(vps_profile_start);

void vps_profile_late_start(u32 graph_id, ktime_t update_time, u32 index)
{
	struct vps_profile_info *info = vps_profile_find_info(graph_id);

	if (!info)
		return;

	info->start_time[index - PROF_DRV_START] = update_time;
}
EXPORT_SYMBOL_GPL(vps_profile_late_start);

void vps_profile_end(u32 graph_id, u32 index)
{
	struct vps_profile_info *info = vps_profile_find_info(graph_id);
	ktime_t time;

	if (!info)
		return;

	time = PABLO_KTIME_US_DELTA_NOW(info->start_time[index - PROF_DRV_START]);

	info->data[index - PROF_DRV_START].count++;
	info->data[index - PROF_DRV_START].sum_time_us += time;

	if (ktime_compare(time, info->data[index - PROF_DRV_START].min_time_us) < 0)
		info->data[index - PROF_DRV_START].min_time_us = time;
	if (ktime_compare(time, info->data[index - PROF_DRV_START].max_time_us) > 0)
		info->data[index - PROF_DRV_START].max_time_us = time;

	vps_dbg("%s: cnt(%d) time(%lld us)\n", vps_profile_name[index - PROF_DRV_START],
		info->data[index - PROF_DRV_START].count, time);
}
EXPORT_SYMBOL_GPL(vps_profile_end);

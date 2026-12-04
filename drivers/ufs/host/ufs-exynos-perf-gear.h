/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Gear scale with UFS
 *
 * Copyright (C) 2020 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 */
#ifndef _UFS_EXYNOS_PERF_GEAR_H_
#define _UFS_EXYNOS_PERF_GEAR_H_

#include <soc/samsung/exynos_pm_qos.h>
#include <linux/workqueue.h>

enum ufs_perf_state {
	UFS_EXYNOS_BOOT,
	UFS_EXYNOS_PERF_OPERATIONAL,
	UFS_EXYNOS_PERF_DISABLED,
	UFS_EXYNOS_SHUTDOWN,
};

struct ufs_perf_gearscale {
	/* threshold for TP */
	int tp_level;

	/* stats */
	u8 traffic;
	bool g_scale_en;
	u8 exynos_stat;
	int min_gear;

	/* notifier */
	struct notifier_block reboot_nb;

	struct workqueue_struct *scale_wq;
	struct delayed_work gear_work;
	struct delayed_work devfreq_work;

	/* boost mode support */
	spinlock_t hs_lock;
	struct list_head hs_list;
	int active_cnt;
	struct timer_list boost_timer;

	struct ufs_boost_request gear_scale_rq;
	struct exynos_pm_qos_request pm_qos_int;

};

#endif /* _UFS_EXYNOS_PERF_GEAR_H_ */

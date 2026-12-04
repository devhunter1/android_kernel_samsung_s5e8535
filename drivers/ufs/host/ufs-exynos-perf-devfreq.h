/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * IO Performance mode with UFS
 *
 * Copyright (C) 2020 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 */
#ifndef _UFS_PERF_DEVFREQ_H_
#define _UFS_PERF_DEVFREQ_H_

struct ufs_perf_devfreq {
	/* sysfs */
	struct kobject sysfs_kobj;

	/* threshold for TP */
	u32 qd_max;
	int seq_level;
	int rnd_level;
	u8 traffic;
	u8 state;

	/* sync */
	spinlock_t lock;

	struct workqueue_struct *devfreq_wq;
	struct delayed_work ctrl_devfreq;
	struct delayed_work ufs_io_timeout;

	/* knobs */
	struct exynos_pm_qos_request	pm_qos_int;
	s32			val_pm_qos_int;
	struct exynos_pm_qos_request	pm_qos_mif;
	s32			val_pm_qos_mif;

	struct notifier_block cpufreq_nb;
	struct freq_qos_request *pm_qos_cluster;
	s32			*cluster_qos_value;
#define MAX_CLUSTERS		5
	int num_clusters;
	unsigned int clusters[MAX_CLUSTERS];

	char ecs_range[2][10];

	bool ecs_enabled;

	struct ufs_hba *hba;

	int bts_scen_idx;
};

#endif /* _UFS_PERF_DEVFREQ_H_ */

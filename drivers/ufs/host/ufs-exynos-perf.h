/*
 * IO Performance mode with UFS
 *
 * Copyright (C) 2019 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * Authors:
 *	Kiwoong <kwmad.kim@samsung.com>
 */
#ifndef _UFS_PERF_H_
#define _UFS_PERF_H_

#include <linux/types.h>
#include <linux/kthread.h>
#include <linux/spinlock.h>
#include <linux/sched/clock.h>
#include <linux/list.h>
#include <linux/cpufreq.h>
#include <ufs/ufshcd.h>
#include <ufs/ufs_exynos_boost.h>
#include <linux/cpufreq.h>
#include <soc/samsung/exynos_pm_qos.h>
#include <soc/samsung/freq-qos-tracer.h>

#include "ufs-exynos-perf-devfreq.h"
#include "ufs-exynos-perf-gear.h"

typedef enum {
	UFS_PERF_OP_NONE = 0,
	UFS_PERF_OP_R,
	UFS_PERF_OP_W,
	UFS_PERF_OP_S,
	UFS_PERF_OP_MAX,
} ufs_perf_op;

enum ufs_perf_ctrl {
	UFS_PERF_CTRL_NONE = 0,	/* Not used to run handler */
	UFS_PERF_CTRL_LOCK,
	UFS_PERF_CTRL_RELEASE,
};

typedef enum {
	UFS_PERF_ENTRY_QUEUED = 0,
	UFS_PERF_ENTRY_RESET,
} ufs_perf_entry;

typedef enum {
	UPDATE_DEVFREQ = 0,
	UPDATE_GEAR,
	UPDATE_MAX,
} perf_update;

#define __UPDATE_DEVFREQ	BIT(UPDATE_DEVFREQ)
#define __UPDATE_GEAR		BIT(UPDATE_GEAR)

typedef enum {
	PERF_NORMAL = 0,
	PERF_SUSPEND_PREPARE,
} perf_state;

typedef enum {
	TRAFFIC_NONE = 0,
	TRAFFIC_LOW,
	TRAFFIC_HIGH,
} traffic;

typedef enum {
	CTRL_OP_NONE = 0,
	CTRL_OP_DOWN,
	CTRL_OP_UP,
} ctrl_op;

#define PERF_EVENT_HIST_LENGTH 8

struct ufs_perf_stat {
	int level;
	int tput;
	u64 seq_count;
	u64 rnd_count;
};

struct ufs_perf_event_hist {
	int pos;
	int boost[PERF_EVENT_HIST_LENGTH];
	u64 tstamp[PERF_EVENT_HIST_LENGTH];
	struct ufs_perf_stat val[PERF_EVENT_HIST_LENGTH];
	unsigned long long cnt;
};

struct ufs_perf {
	int id;

	/* stats chosen by externals */
	u32 stat_bits;

	/* interface from request to control */
	spinlock_t lock_handle;

	/* sysfs */
	struct kobject sysfs_kobj;

	struct ufs_perf_devfreq devfreq;
	struct ufs_perf_gearscale gearscale;
	struct cpumask cpu_domain;

	void (*update[UPDATE_MAX])(struct ufs_perf *perf);
	void (*resume[UPDATE_MAX])(struct ufs_perf *perf);

	/* handle only for wb */
	struct ufs_hba *hba;

	/* gear scale support */
	u8 gear_scale_sup;
	u8 exynos_gear_scale;

	struct notifier_block pm_nb;
	perf_state perf_suspend;

	/* value 1 whenever resuming, and then we can deal with
	   UAC(Unit Attention Condition). */
	u32 uac_state;

	u64 seq_count;
	u64 rnd_count;
	u64 transferred_bytes;
	bool seq_flag;
	bool rnd_flag;
	int level;
	int tput;
	unsigned int timestamp;
	struct work_struct update_work;

	struct ufs_perf_event_hist event;
};

/* EXTERNAL FUNCTIONS */
void ufs_perf_reset(void *data);
void ufs_perf_compl_update(void *data, struct ufshcd_lrb *lrbp);
void ufs_perf_update(void *data, u32 chunk_size, struct ufshcd_lrb *lrbp, ufs_perf_op op);
void ufs_perf_resume(void *data);
bool ufs_perf_init(void **data, struct ufs_hba *hba);
void ufs_perf_exit(void *data);
void ufs_init_cpufreq_request(struct ufs_perf *perf, bool add_knob);
void ufs_perf_evt_hist(struct ufs_perf *perf, int boost);

/* ufs devfreq */
void ufs_perf_init_devfreq(struct ufs_perf *perf);
void ufs_perf_exit_devfreq(struct ufs_perf *perf);

void ufs_gear_scale_init(struct ufs_perf *perf);
void ufs_gear_scale_exit(struct ufs_perf *perf);
int ufs_gear_change(struct ufs_hba *hba, bool en);
int ufs_gear_scale_update(struct ufs_perf *perf);

#endif /* _UFS_PERF_H_ */

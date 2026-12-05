/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung EXYNOS CAMERA PostProcessing VPS driver
 *
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef VPS_DVFS_H
#define VPS_DVFS_H

#include "pablo-kernel-variant.h"

#if IS_ENABLED(CONFIG_EXYNOS_PM_QOS)
#include <dt-bindings/soc/samsung/exynos_pm_qos.h>

static inline void vps_pm_qos_add_request(struct exynos_pm_qos_request *req,
					  int exynos_pm_qos_class, s32 value)
{
	exynos_pm_qos_add_request_trace((char *)__func__, __LINE__, req, exynos_pm_qos_class,
					value);
};
#define vps_pm_qos_request	  exynos_pm_qos_request
#define vps_pm_qos_update_request exynos_pm_qos_update_request
#define vps_pm_qos_remove_request exynos_pm_qos_remove_request
#define vps_pm_qos_request_active exynos_pm_qos_request_active

#if !defined(PM_QOS_NPE_NOCL1B_THROUGHPUT) && defined(PM_QOS_NPE_THROUGHPUT)
#define PM_QOS_NPE_NOCL1B_THROUGHPUT PM_QOS_NPE_THROUGHPUT
#endif

#else
#define vps_pm_qos_request dev_pm_qos_request
#define vps_pm_qos_add_request(args...)
#define vps_pm_qos_update_request(args...)
#define vps_pm_qos_remove_request(args...)
#define vps_pm_qos_request_active(arg...) 0

#define PM_QOS_VPS_THROUGHPUT 0
#endif

#define VPS_DVFS_VPS 0
#define VPS_DVFS_NPE 1
#define VPS_DVFS_END 2

#define VPS_DBG_DVFS_DT 0

#define VPS_DVFS_SET_DEFAULT_TIME_MS 500
#define VPS_DVFS_SET_DEFAULT_TIME    msecs_to_jiffies(VPS_DVFS_SET_DEFAULT_TIME_MS)

enum vps_dvfs_lv {
	VPS_DVFS_LV_END = 10,
};

enum vps_dvfs_val {
	VPS_DVFS_VAL_LEV,
	VPS_DVFS_VAL_FRQ,
	VPS_DVFS_VAL_QOS,
	VPS_DVFS_VAL_END,
};

enum VPS_DVFS_SN {
	VPS_DVFS_SN_DEFAULT,
	VPS_DVFS_SN_KPI,
	VPS_DVFS_SN_30FPS,
	VPS_DVFS_SN_60FPS,
	VPS_DVFS_SN_CAPTURE,
	VPS_DVFS_SN_30FPS_DVNR,
	VPS_DVFS_SN_BOOT,
	VPS_DVFS_SN_END,
};

static int qos_thput[VPS_DVFS_END] = {
	PM_QOS_VPS_THROUGHPUT,
	PM_QOS_NPE_NOCL1B_THROUGHPUT,
};

struct vps_dvfs_dt_info {
	/* These fields are to return qos value for dvfs scenario */
	u32 (*dvfs_data)[VPS_DVFS_END];
	u32 qos_tb[VPS_DVFS_END][VPS_DVFS_LV_END][VPS_DVFS_VAL_END];
	const char *qos_name[VPS_DVFS_END];
	u32 scenario_count;
};

struct vps_dvfs_ctrl {
	struct delayed_work dvfs_set_dwork;
	struct workqueue_struct *wq;
	u32 cur_lv[VPS_DVFS_END];
	struct vps_dvfs_dt_info dvfs_info;
	void (*callback)(u32 freq);
	struct vps_pm_qos_ops *pm_qos_ops;
	struct task_struct *dvfs_set_task;
	wait_queue_head_t task_wait;
	struct mutex lock;
	bool task_pending;
	int cur_scn;
};

struct vps_dvfs_dt_t {
	const char *parse_scenario_nm; /* string for parsing from DTS */
	u32 scenario_id; /* scenario_id */
};

struct vps_pm_qos_ops {
	void (*add_request)(struct vps_pm_qos_request *req, int exynos_pm_qos_class, s32 value);
	void (*update_request)(struct vps_pm_qos_request *req, s32 new_value);
	void (*remove_request)(struct vps_pm_qos_request *req);
	int (*request_active)(struct vps_pm_qos_request *req);
};

/* for DT parsing */
static struct vps_dvfs_dt_t vps_dvfs_dt_arr[VPS_DVFS_SN_END] = {
	{
		.parse_scenario_nm = "vps_dvfs_default",
		.scenario_id = VPS_DVFS_SN_DEFAULT,
	},
	{
		.parse_scenario_nm = "vps_dvfs_kpi",
		.scenario_id = VPS_DVFS_SN_KPI,
	},
	{
		.parse_scenario_nm = "vps_dvfs_30fps",
		.scenario_id = VPS_DVFS_SN_30FPS,
	},
	{
		.parse_scenario_nm = "vps_dvfs_60fps",
		.scenario_id = VPS_DVFS_SN_60FPS,
	},
	{
		.parse_scenario_nm = "vps_dvfs_capture",
		.scenario_id = VPS_DVFS_SN_CAPTURE,
	},
	{
		.parse_scenario_nm = "vps_dvfs_30fps_dvnr",
		.scenario_id = VPS_DVFS_SN_30FPS_DVNR,
	},
	{
		.parse_scenario_nm = "vps_dvfs_boot",
		.scenario_id = VPS_DVFS_SN_BOOT,
	},
};

#ifdef CONFIG_PM_DEVFREQ
int vps_dvfs_init(struct vps_dvfs_ctrl *dvfs_ctrl, struct device_node *np,
		  void (*callback)(u32 freq));
void vps_dvfs_stop(struct vps_dvfs_ctrl *dvfs_ctrl);
void vps_dvfs_queue_dwork(struct vps_dvfs_ctrl *dvfs_ctrl);
void vps_dvfs_cancel_dwork(struct vps_dvfs_ctrl *dvfs_ctrl);
void vps_dvfs_mod_dwork(struct vps_dvfs_ctrl *dvfs_ctrl);
u32 vps_dvfs_get_freq(struct vps_dvfs_ctrl *dvfs_ctrl, u32 type, u32 scenario_id);
int vps_dvfs_add(struct vps_dvfs_ctrl *dvfs_ctrl, int scenario_id);
int vps_dvfs_remove(struct vps_dvfs_ctrl *dvfs_ctrl, int scenario_id);
void vps_dvfs_set_queue(struct vps_dvfs_ctrl *dvfs_ctrl, int new_scn);
int vps_dvfs_start(struct vps_dvfs_ctrl *dvfs_ctrl);
#else
static inline int vps_dvfs_init(struct vps_dvfs_ctrl *dvfs_ctrl, struct device_node *np,
				void (*callback)(u32 freq))
{
	return 0;
}
static inline void vps_dvfs_stop(struct vps_dvfs_ctrl *dvfs_ctrl)
{
}
static inline void vps_dvfs_queue_dwork(struct vps_dvfs_ctrl *dvfs_ctrl)
{
}
static inline void vps_dvfs_cancel_dwork(struct vps_dvfs_ctrl *dvfs_ctrl)
{
}
static inline void vps_dvfs_mod_dwork(struct vps_dvfs_ctrl *dvfs_ctrl)
{
}
static inline u32 vps_dvfs_get_freq(struct vps_dvfs_ctrl *dvfs_ctrl, u32 type, u32 scenario_id)
{
	return 0;
}
static inline int vps_dvfs_add(struct vps_dvfs_ctrl *dvfs_ctrl, int scenario_id)
{
	return 0;
}
static inline int vps_dvfs_remove(struct vps_dvfs_ctrl *dvfs_ctrl, int scenario_id)
{
	return 0;
}
static inline void vps_dvfs_set_queue(struct vps_dvfs_ctrl *dvfs_ctrl, int new_scn)
{
}
static inline int vps_dvfs_start(struct vps_dvfs_ctrl *dvfs_ctrl)
{
	return 0;
}
#endif /* CONFIG_PM_DEVFREQ */
#endif /* VPS_DVFS_H */

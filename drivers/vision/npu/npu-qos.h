/*
 * Samsung Exynos SoC series NPU driver
 *
 * Copyright (c) 2017 Samsung Electronics Co., Ltd.
 *              http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef _NPU_QOS_H_
#define _NPU_QOS_H_
#include <linux/version.h>
#include <soc/samsung/exynos_pm_qos.h>
#include <soc/samsung/freq-qos-tracer.h>
#include <linux/mutex.h>
#include <linux/list.h>
#include <linux/notifier.h>
#include <soc/samsung/bts.h>

#define NPU_QOS_DEFAULT_VALUE   (INT_MAX)

#if IS_ENABLED(CONFIG_NPU_SET_INITIAL_FREQ)
#define NPU_PM_QOS_NPU0_INITAIL_VALUE 1066000
#define NPU_PM_QOS_NPU0_MAX_INITAIL_VALUE 1066000
#endif

struct npu_qos_freq_lock {
	u32	npu_freq_maxlock;
	u32	dnc_freq_maxlock;
};

struct npu_qos_setting {
	struct mutex		npu_qos_lock;
	struct platform_device	*dvfs_npu_dev;

	struct exynos_pm_qos_request	npu_qos_req_npu0;
	struct exynos_pm_qos_request	npu_qos_req_npu1;
	struct exynos_pm_qos_request	npu_qos_req_npucon;
	struct exynos_pm_qos_request	npu_qos_req_mif;
	struct exynos_pm_qos_request	npu_qos_req_int;
	struct exynos_pm_qos_request	npu_qos_req_gpu;

	struct exynos_pm_qos_request	npu_qos_req_npu0_max;
	struct exynos_pm_qos_request	npu_qos_req_npu1_max;
	struct exynos_pm_qos_request	npu_qos_req_npucon_max;
	struct exynos_pm_qos_request	npu_qos_req_mif_max;
	struct exynos_pm_qos_request	npu_qos_req_int_max;
	struct exynos_pm_qos_request	npu_qos_req_gpu_max;

#if IS_ENABLED(CONFIG_NPU_SET_INITIAL_FREQ)
	struct exynos_pm_qos_request	npu_qos_req_init_npu0;
	struct exynos_pm_qos_request	npu_qos_req_init_npu0_max;
	atomic_t	open_count;
#endif

	struct freq_qos_request			npu_qos_req_cpu_cl0;
	struct freq_qos_request			npu_qos_req_cpu_cl1;
	struct freq_qos_request			npu_qos_req_cpu_cl2;
	struct freq_qos_request			npu_qos_req_cpu_cl0_max;
	struct freq_qos_request			npu_qos_req_cpu_cl1_max;
	struct freq_qos_request			npu_qos_req_cpu_cl2_max;

	struct cpufreq_policy			*cl0_policy;
	struct cpufreq_policy			*cl1_policy;
	struct cpufreq_policy			*cl2_policy;

#if IS_ENABLED(CONFIG_SOC_S5E9955) || IS_ENABLED(CONFIG_SOC_S5E9965)
	struct freq_qos_request			npu_qos_req_cpu_cl3;
	struct freq_qos_request			npu_qos_req_cpu_cl3_max;
	struct cpufreq_policy			*cl3_policy;
	s32		req_cl3_freq;
#endif

	s32		req_cl0_freq;
	s32		req_cl1_freq;
	s32		req_cl2_freq;

	s32		req_npu0_freq;
	s32		req_npu1_freq;
	s32		req_npucon_freq;

	s32		req_mif_freq;
	s32		req_int_freq;
	s32		req_gpu_freq;

	s32		req_mo_scen;
	u32		req_cpu_aff;

	u32		dsp_type;
	u32		dsp_max_freq;
	u32		npu_max_freq;

	struct notifier_block npu_qos_max_nb;
	bool		skip_max_noti;
	struct npu_scheduler_info *info;
};

struct npu_session_qos_req {
	s32		sessionUID;
	s32		req_freq;
	s32		req_mo_scen;
	__u32		eCategory;
	struct list_head list;
};

struct npu_system;
int npu_qos_probe(struct npu_system *system);
int npu_qos_release(struct npu_system *system);
int npu_qos_open(struct npu_system *system);
int npu_qos_close(struct npu_system *system);
int npu_qos_param_handler(struct npu_session *sess, struct vs4l_param *param);

extern void npu_dvfs_pm_qos_add_request(struct exynos_pm_qos_request *req,
					int exynos_pm_qos_class, s32 value);
extern void npu_dvfs_pm_qos_update_request(struct exynos_pm_qos_request *req,
							s32 new_value);

#endif	/* _NPU_QOS_H_ */

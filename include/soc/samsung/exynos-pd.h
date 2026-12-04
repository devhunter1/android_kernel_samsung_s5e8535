/*
 * Exynos PM domain support.
 *
 * Copyright (c) 2016 Samsung Electronics Co., Ltd.
 *              http://www.samsung.com
 *
 * Implementation of Exynos specific power domain control which is used in
 * conjunction with runtime-pm. Support for both device-tree and non-device-tree
 * based power domain support is included.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#ifndef __EXYNOS_PD_H
#define __EXYNOS_PD_H __FILE__

#include <linux/io.h>
#include <linux/err.h>
#include <linux/delay.h>
#include <linux/of_address.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/pm_domain.h>
#include <linux/pm_runtime.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/debugfs.h>

#include <linux/mfd/samsung/core.h>

#include <soc/samsung/exynos-cpupm.h>
#include <dt-bindings/power/exynos-power.h>

#define EXYNOS_PD_PREFIX	"EXYNOS-PD: "
#define EXYNOS_PD_DBG_PREFIX	"EXYNOS-PD-DBG: "

#ifndef pr_fmt
#define pr_fmt(fmt) fmt
#endif

#ifdef CONFIG_EXYNOS_PM_DOMAIN_DEBUG
#define DEBUG_PRINT_INFO(fmt, ...) printk(EXYNOS_PD_DBG_PREFIX pr_fmt(fmt), ##__VA_ARGS__)
#else
#define DEBUG_PRINT_INFO(fmt, ...)
#endif

/* In Exynos, the number of MAX_POWER_DOMAIN is less than 15 */
#define MAX_PARENT_POWER_DOMAIN	15

struct exynos_pm_domain;

struct exynos_pm_domain {
	struct generic_pm_domain genpd;
	char *name;
	unsigned int cal_pdid;
	struct device_node *of_node;
	int (*pd_control)(unsigned int cal_id, int on);
	int (*check_status)(struct exynos_pm_domain *pd);
	struct mutex access_lock;
	int idle_ip_index;
	unsigned int need_smc;
	unsigned int cmu_id;
	bool skip_idle_ip;
#if IS_ENABLED(CONFIG_SOC_S5E9955)
	bool need_glock;
#endif
	struct raw_notifier_head noti;
	u32 off_count;
	u64 off_start_ktime;
	u64 idle_time;
};

struct exynos_pd_dbg_info {
	struct device *dev;
#ifdef CONFIG_DEBUG_FS
	struct dentry *d;
	struct file_operations fops;
#endif
};

struct exynos_pd_profile {
	struct list_head list;
	struct exynos_pm_domain *pd;
};

struct exynos_pd_profile_info {
	struct list_head head;
#ifdef CONFIG_DEBUG_FS
	struct dentry *d;
	struct file_operations fops;
#endif
	bool is_profile_running;
	u64 profile_start_ktime;
	u64 profile_end_ktime;
};

#if defined(CONFIG_EXYNOS_PD) || defined(CONFIG_EXYNOS_PD_MODULE)
bool is_exynos_pd_profile_running(void);
void exynos_pd_profile_enable(bool enable);
#else
static inline bool is_exynos_pd_profile_running(void)
{
	return false;
}
static inline void exynos_pd_profile_enable(bool enable) {}
#endif

#if defined(CONFIG_EXYNOS_PD) || defined(CONFIG_EXYNOS_PD_MODULE)
struct exynos_pm_domain *exynos_pd_lookup_name(const char *domain_name);
#ifdef CONFIG_DEBUG_FS
void *exynos_pd_lookup_cmu_id(u32 cmu_id);
#endif
int exynos_pd_status(struct exynos_pm_domain *pd);
int exynos_pd_add_notifier(struct device *dev, struct notifier_block *nb);
#else
static inline struct exynos_pm_domain *exynos_pd_lookup_name(const char *domain_name)
{
	return NULL;
}
#ifdef CONFIG_DEBUG_FS
static inline void *exynos_pd_lookup_cmu_id(u32 cmu_id)
{
	return NULL;
}
#endif
static inline int exynos_pd_status(struct exynos_pm_domain *pd)
{
	return 1;
}
static inline int exynos_pd_add_notifier(struct device *dev, struct notifier_block *nb)
{
	return 0;
}
#endif

enum exynos_pd_noti_event {
	EXYPD__OFF_PRE,
	EXYPD__OFF_POST,
	EXYPD__ON_PRE,
	EXYPD__ON_POST,
};

#endif /* __EXYNOS_PD_H */

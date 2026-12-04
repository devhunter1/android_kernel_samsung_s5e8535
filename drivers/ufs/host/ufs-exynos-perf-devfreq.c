// SPDX-License-Identifier: GPL-2.0-only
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
#include <linux/of.h>
#include <linux/ems.h>
#include "ufs-exynos-perf.h"
#include "ufs-exynos.h"

#include <soc/samsung/bts.h>
#include <soc/samsung/exynos-cpupm.h>
#include <trace/events/ufs_exynos_perf.h>

struct ufs_perf_devfreq *_devfreq;

static void ufs_perf_ctrl_devfreq(struct work_struct *work)
{
	struct ufs_perf_devfreq *devfreq = container_of(to_delayed_work(work),
			struct ufs_perf_devfreq, ctrl_devfreq);
	struct ufs_hba *hba = devfreq->hba;
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_perf *perf = ufs->perf;
	struct cpumask mask;
	u8 traffic = devfreq->traffic;
	int i, boost;

	if (devfreq->state == traffic)
		return;

	boost = (traffic == TRAFFIC_HIGH) ? 1 : 0;

	if (devfreq->ecs_enabled) {
		emstune_set_sched_io_boost(boost);

		cpulist_parse(devfreq->ecs_range[boost], &mask);
		ecs_request("ufs_perf", &mask, ECS_MIN);
	}

	if (traffic == TRAFFIC_HIGH) {

		if (devfreq->val_pm_qos_int)
			exynos_pm_qos_update_request(&devfreq->pm_qos_int,
					devfreq->val_pm_qos_int);
		if (devfreq->val_pm_qos_mif)
			exynos_pm_qos_update_request(&devfreq->pm_qos_mif,
					devfreq->val_pm_qos_mif);

		if (devfreq->bts_scen_idx != 0)
			bts_add_scenario(devfreq->bts_scen_idx);

		ufs_perf_evt_hist(perf, boost);
	} else {
		if (perf->seq_count || perf->rnd_count)
			return;

		if (devfreq->val_pm_qos_int)
			exynos_pm_qos_update_request(&devfreq->pm_qos_int, 0);
		if (devfreq->val_pm_qos_mif)
			exynos_pm_qos_update_request(&devfreq->pm_qos_mif, 0);

		if (devfreq->bts_scen_idx != 0)
			bts_del_scenario(devfreq->bts_scen_idx);

		ufs_perf_evt_hist(perf, boost);
	}

	pr_info("%s: boost[%d:%d:%d:%llu:%llu]\n", __func__, boost, perf->level,
				perf->tput, perf->seq_count, perf->rnd_count);
	trace_ufs_perf_lock("dvfs", traffic);

	for (i = 0; i < devfreq->num_clusters; i++) {
		struct cpufreq_policy *policy;

		policy = cpufreq_cpu_get(devfreq->clusters[i]);
		if (!policy)
			continue;

		if (!devfreq->pm_qos_cluster)
			return;

		if (!freq_qos_request_active(&devfreq->pm_qos_cluster[policy->cpu])) {
			pr_info("%s: unknown object[%d]\n", __func__, policy->cpu);
			continue;
		}

		if (traffic == TRAFFIC_HIGH)
			freq_qos_update_request(&devfreq->pm_qos_cluster[policy->cpu],
					devfreq->cluster_qos_value[i]);
		else
			freq_qos_update_request(&devfreq->pm_qos_cluster[policy->cpu], 0);
	}
	devfreq->state = traffic;
}

static void ufs_init_devfreq_request(struct ufs_perf *perf) {
	struct ufs_perf_devfreq *devfreq = &perf->devfreq;
	struct ufs_hba *hba = perf->hba;
	struct device *dev = hba->dev;
	struct device_node *np = dev->of_node;
	struct device_node *child_np;

	child_np = of_get_child_by_name(np, "ufs-pm-qos");

	devfreq->val_pm_qos_int = 0;
	devfreq->val_pm_qos_mif = 0;

	if (!child_np)
		dev_info(dev, "%s: No ufs-pm-qos node, not guarantee pm qos\n",
				__func__);
	else {
		of_property_read_u32(child_np, "perf-int",
				&devfreq->val_pm_qos_int);
		of_property_read_u32(child_np, "perf-mif",
				&devfreq->val_pm_qos_mif);
	}

	exynos_pm_qos_add_request(&devfreq->pm_qos_int, PM_QOS_DEVICE_THROUGHPUT, 0);
	exynos_pm_qos_add_request(&devfreq->pm_qos_mif, PM_QOS_BUS_THROUGHPUT, 0);
}

static int ufs_perf_cpufreq_nb(struct notifier_block *nb,
		unsigned long event, void *arg)
{
	struct ufs_perf_devfreq *devfreq = _devfreq;
	struct cpufreq_policy *policy = (struct cpufreq_policy *)arg;

	if (event != CPUFREQ_CREATE_POLICY)
		return NOTIFY_OK;

	freq_qos_tracer_add_request(&policy->constraints,
			&devfreq->pm_qos_cluster[policy->cpu], FREQ_QOS_MIN, 0);

	return NOTIFY_OK;
}

int ufs_perf_parse_cpu_clusters(struct ufs_perf *perf)
{
	struct device *dev = perf->hba->dev;
	struct ufs_perf_devfreq *devfreq = &perf->devfreq;
	struct device_node *cpus, *map, *cluster, *cpu_node;
	unsigned int *clusters = devfreq->clusters;
	int num_clusters = 0;
	char name[20];

	cpus = of_find_node_by_path("/cpus");
	if (!cpus) {
		dev_err(dev, "No CPU information found in DT\n");
		return -ENOENT;
	}

	map = of_get_child_by_name(cpus, "cpu-map");
	if (!map) {
		dev_err(dev, "No CPU MAP node found in DT\n");
		return -ENOENT;
	}

	do {
		snprintf(name, sizeof(name), "cluster%d", num_clusters);
		cluster = of_get_child_by_name(map, name);
		if (cluster) {
			cpu_node = of_get_child_by_name(cluster, "core0");
			if (cpu_node) {
				cpu_node = of_parse_phandle(cpu_node, "cpu", 0);
				clusters[num_clusters] =
					of_cpu_node_to_id(cpu_node);
			}
			num_clusters++;
		} else {
			break;
		}
	} while (cluster);
	devfreq->num_clusters = num_clusters;

	return 0;
}

void ufs_init_cpufreq_request(struct ufs_perf *perf, bool add_knob)
{
	struct ufs_hba *hba = perf->hba;
	struct device *dev = perf->hba->dev;
	struct ufs_perf_devfreq *devfreq = &perf->devfreq;
	unsigned int wished[MAX_CLUSTERS] = {0,};
	struct cpufreq_policy *policy;
	struct cpufreq_frequency_table *pos, *table;
	struct device_node *np = dev->of_node;
	struct device_node *child_np;
	int table_len = 0;
	int i, ret;

	ret = ufs_perf_parse_cpu_clusters(perf);
	if (ret) {
		dev_err(dev, "%s: failed to parse CPU DT\n", __func__);
		return;
	}

	child_np = of_get_child_by_name(np, "ufs-pm-qos");
	if (!child_np)
		dev_info(dev, "%s: No ufs-pm-qos node, not quarantee pm qos\n",
				__func__);
	else {
		ret = of_property_count_u32_elems(child_np,
						"cpufreq-qos-levels");
		if (ret < 0) {
			dev_info(dev, "%s: No ufs-pm-qos node, not quarantee pm qos\n", __func__);
			return;
		}
		of_property_read_u32_array(child_np,
						"cpufreq-qos-levels", wished,
						ret);
	}

	pr_info("%s: clusters num: %d\n", __func__, devfreq->num_clusters);
	policy = cpufreq_cpu_get(devfreq->clusters[devfreq->num_clusters - 1]);
	if (!policy)
		return;

	devfreq->pm_qos_cluster = devm_kzalloc(hba->dev,
			sizeof(struct freq_qos_request) * (policy->cpu + 1),
			GFP_KERNEL);
	if (!devfreq->pm_qos_cluster) {
		pr_info("%s: pm_qos_cluster alloc fail!!\n", __func__);
		return;
	}

	devfreq->cluster_qos_value = devm_kzalloc(hba->dev,
			sizeof(s32) * (policy->cpu + 1), GFP_KERNEL);
	if (!devfreq->cluster_qos_value) {
		pr_info("%s: cluster_qos_value alloc fail!!\n", __func__);
		return;
	}

	for (i = 0; i < devfreq->num_clusters; i++) {
		policy = cpufreq_cpu_get(devfreq->clusters[i]);
		if (!policy)
			continue;

		if (add_knob)
			ufs_perf_cpufreq_nb(NULL, CPUFREQ_CREATE_POLICY, policy);

		table = policy->freq_table;
		table_len = 0;
		cpufreq_for_each_valid_entry(pos, table) {
			table_len++;
		}

		if (table_len > wished[i])
			pos = table + wished[i];
		else
			pos = table + (table_len - 1);

		devfreq->cluster_qos_value[i] = pos->frequency;
	}
}

static void io_timeout(struct work_struct *work)
{
	struct ufs_perf_devfreq *devfreq = container_of(to_delayed_work(work),
			struct ufs_perf_devfreq, ufs_io_timeout);
	struct ufs_hba *hba = devfreq->hba;
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_perf *perf = ufs->perf;
	unsigned long flags;

	if (perf->seq_count && perf->rnd_count)
		return;

	spin_lock_irqsave(&devfreq->lock, flags);
	perf->level = 0;
	devfreq->traffic = TRAFFIC_LOW;
	spin_unlock_irqrestore(&devfreq->lock, flags);

	cancel_delayed_work(&devfreq->ctrl_devfreq);
	queue_delayed_work(devfreq->devfreq_wq, &devfreq->ctrl_devfreq, 0);
}

void perf_update_devfreq(struct ufs_perf *perf)
{
	struct ufs_perf_devfreq *devfreq = &perf->devfreq;
	unsigned long flags;
	traffic traffic;

	spin_lock_irqsave(&devfreq->lock, flags);
	if (perf->seq_count >= devfreq->qd_max &&
			perf->level >= devfreq->seq_level) {
		traffic = TRAFFIC_HIGH;
		perf->seq_flag = 1;
		perf->rnd_flag = 0;
	} else if (perf->seq_flag && (perf->level >= devfreq->seq_level)) {
		traffic = TRAFFIC_HIGH;
	} else if (perf->rnd_count >= devfreq->qd_max &&
			perf->level >= devfreq->rnd_level) {
		traffic = TRAFFIC_HIGH;
		perf->seq_flag = 0;
		perf->rnd_flag = 1;
	} else if (perf->rnd_flag && (perf->level >= devfreq->rnd_level)) {
		traffic = TRAFFIC_HIGH;
	} else {
		traffic = TRAFFIC_LOW;
		perf->seq_flag = 0;
		perf->rnd_flag = 0;
	}

	if (devfreq->traffic != traffic) {
		devfreq->traffic = traffic;

		if (traffic == TRAFFIC_HIGH) {
			cancel_delayed_work(&devfreq->ctrl_devfreq);
			cancel_delayed_work(&devfreq->ufs_io_timeout);
			queue_delayed_work(devfreq->devfreq_wq, &devfreq->ctrl_devfreq, 0);
		} else {
			queue_delayed_work(devfreq->devfreq_wq, &devfreq->ctrl_devfreq,
					jiffies_to_msecs(10));
		}
	}

	spin_unlock_irqrestore(&devfreq->lock, flags);

	if (!perf->seq_count && !perf->rnd_count)
		queue_delayed_work(devfreq->devfreq_wq, &devfreq->ufs_io_timeout,
				jiffies_to_msecs(5));
}

void ufs_perf_exit_devfreq(struct ufs_perf *perf)
{
	struct ufs_hba *hba = perf->hba;
	struct ufs_perf_devfreq *devfreq = &perf->devfreq;
	int i;

	cancel_delayed_work_sync(&devfreq->ufs_io_timeout);
	cancel_delayed_work_sync(&devfreq->ctrl_devfreq);
	destroy_workqueue(devfreq->devfreq_wq);

	exynos_pm_qos_remove_request(&devfreq->pm_qos_int);
	exynos_pm_qos_remove_request(&devfreq->pm_qos_mif);

	for (i = 0; i < devfreq->num_clusters; i++) {
		struct cpufreq_policy *policy;

		policy = cpufreq_cpu_get(devfreq->clusters[i]);
		if (!policy)
			continue;

		if (!devfreq->pm_qos_cluster)
			return;

		freq_qos_tracer_remove_request(&devfreq->pm_qos_cluster[policy->cpu]);
	}

	devm_kfree(hba->dev, devfreq->pm_qos_cluster);
	devm_kfree(hba->dev, devfreq->cluster_qos_value);

	if (devfreq->ecs_enabled)
		ecs_request_unregister("ufs_perf", ECS_MIN);
}

void ufs_perf_init_devfreq(struct ufs_perf *perf)
{
	struct ufs_hba *hba = perf->hba;
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_perf_devfreq *devfreq = &perf->devfreq;
	struct cpufreq_policy pol;

	perf->update[UPDATE_DEVFREQ] = perf_update_devfreq;
	devfreq->qd_max = 30;
	devfreq->seq_level = 4;		/* 800MB/s */
	devfreq->rnd_level = 3;		/* 400MB/s */
	devfreq->ecs_enabled = ufs->ecs_enabled;

	devfreq->devfreq_wq = alloc_workqueue("devfreq_wq", WQ_HIGHPRI | WQ_UNBOUND, 0);
	if (!devfreq->devfreq_wq)
		pr_err("%s: failed to create eh workqueue\n", __func__);

	INIT_DELAYED_WORK(&devfreq->ctrl_devfreq, ufs_perf_ctrl_devfreq);
	INIT_DELAYED_WORK(&devfreq->ufs_io_timeout, io_timeout);
	spin_lock_init(&devfreq->lock);
	ufs_init_devfreq_request(perf);

	_devfreq = devfreq;
	devfreq->hba = hba;

	if (cpufreq_get_policy(&pol, 0) != 0) {
		devfreq->cpufreq_nb.notifier_call = ufs_perf_cpufreq_nb;
		cpufreq_register_notifier(&devfreq->cpufreq_nb,
				CPUFREQ_POLICY_NOTIFIER);

		ufs_init_cpufreq_request(perf, false);

	} else {
		ufs_init_cpufreq_request(perf, true);
	}

	if (devfreq->ecs_enabled) {
		/* related to outside */
		ecs_request_register("ufs_perf", NULL, ECS_MIN);
		sprintf(devfreq->ecs_range[0], "");
		sprintf(devfreq->ecs_range[1], "0-%u", nr_cpu_ids - 1);
	}

	/* MO */
	devfreq->bts_scen_idx = bts_get_scenindex("ufs_performance");
	pr_info("%s: bts_scen_idx = %d\n", __func__, devfreq->bts_scen_idx);
}

MODULE_DESCRIPTION("Exynos UFS performance booster");
MODULE_AUTHOR("Hoyoung Seo <hy50.seo@samsung.com>");
MODULE_LICENSE("GPL");
MODULE_VERSION("0.1");

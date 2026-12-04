#include <linux/kernel.h>
#include <linux/delay.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/pm_runtime.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/list.h>
#include <linux/dma-mapping.h>
#include <linux/timer.h>
#include <linux/cpufreq.h>

#include <soc/samsung/exynos_pm_qos.h>

#include "exynos_usb_tpmon.h"
#include "trace.h"

#define IGNORE_DELTA			500000 /* 500 msec */
#define ACCUMULATING_TIME		1000000 /* 1 sec */
#define QOS_UNLOCK_TIME			(HZ * 2) /* 2 sec */

static unsigned int tpmon_threshold[THRES_NUM+1] = {0, 10, 5}; /* DUMMY(0), RNDIS(1), UAS(2) MB/s */

static ssize_t
usb_tpmon_show_threshold(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return snprintf(buf, PAGE_SIZE, "RNDIS: %u, UAS: %u\n",
			tpmon_threshold[RNDIS_THRES],
			tpmon_threshold[UAS_THRES]);
}

static ssize_t
usb_tpmon_store_threshold(struct device *dev,
		struct device_attribute *attr, const char *buf, size_t n)
{
	unsigned int func, thres;

	if (sscanf(buf, "%u %u", &func, &thres) != 2)
		return -EINVAL;

	if (func > THRES_NUM) {
		pr_info("%s: function %u is invalid(can not set a threshold)\n", __func__, func);
		return -EINVAL;
	}

	tpmon_threshold[func] = thres;

	return n;
}

static DEVICE_ATTR(threshold, S_IWUSR | S_IRUSR | S_IRGRP,
	usb_tpmon_show_threshold, usb_tpmon_store_threshold);

struct tpmon_devfreq {
#define MAX_CLUSTERS	5
	int num_clusters;
	unsigned int clusters[MAX_CLUSTERS];

	struct freq_qos_request *pm_qos_cluster;
	s32 *cluster_qos_value;

	struct exynos_pm_qos_request pm_qos_mif;
	s32 val_pm_qos_mif;
	struct exynos_pm_qos_request pm_qos_int;
	s32 val_pm_qos_int;
	struct exynos_pm_qos_request pm_qos_hsi0;
	s32 val_pm_qos_hsi0;
};

struct tpmon_data {
	struct device *dev;
	u64	accumulated_time; /* usec */
	u64	accumulated_data;

	ktime_t	last_time;
	int gathered_data;
	int qos_level;

	struct workqueue_struct	*tpmon_wq;
	struct work_struct tpmon_work;

	struct timer_list qos_unlock_timer;

	struct tpmon_devfreq devfreq;
	int perf_req, perf_stat;
};

static void usb_tpmon_freq_ctrl(struct tpmon_data *tpmon, int perf_req);
static struct tpmon_data tpmon;

void usb_tpmon_check_tp(int data_size, int func)
{
	ktime_t current_time;
	u64 time_delta_us;
	u64 val;

	//pr_info("%s data_size %d\n", __func__, data_size);

	/* Unconditionally enable perf on requesting more than 128K data */
	if (data_size >= 128 * 1024 && !tpmon.perf_req) {
		tpmon.perf_req = 1;
		queue_work(tpmon.tpmon_wq, &tpmon.tpmon_work);
	}

	current_time = ktime_get();
	time_delta_us = ktime_us_delta(current_time, tpmon.last_time);

	if (time_delta_us > IGNORE_DELTA) {
		tpmon.last_time = current_time;
		tpmon.accumulated_time = 0;
		tpmon.accumulated_data = 0;
		tpmon.gathered_data = 0;

		return;
	}

	tpmon.accumulated_time += time_delta_us;
	tpmon.accumulated_data += data_size;
	tpmon.last_time = current_time;
	tpmon.gathered_data++;

	if (tpmon.accumulated_time <= ACCUMULATING_TIME)
		return;

	val = tpmon.accumulated_data / tpmon.accumulated_time *
		USEC_PER_SEC /* usec -> sec */;

	val /= SZ_1M; /* Change to MB */

	pr_info("usb_tpmon: throughput %llu MB/sec (%llu Mbit/s)\n", val, val * 8);

	tpmon.perf_req = val >= tpmon_threshold[func] ? 1 : 0;
	queue_work(tpmon.tpmon_wq, &tpmon.tpmon_work);

	/* reset accumulated data after setting QoS */
	tpmon.accumulated_time = 0;
	tpmon.accumulated_data = 0;
	tpmon.gathered_data = 0;

	return;
}

void usb_tpmon_init_data(void)
{
	pr_info("Intialization USB TPMON data.\n");
	tpmon.accumulated_time = 0;
	tpmon.accumulated_data = 0;
	tpmon.last_time = 0;
	tpmon.gathered_data = 0;
}

static void timer_qos_unlock(struct timer_list *t)
{
	pr_info("%s: Unlock USB QOS...\n", __func__);
	/* 1. Set USB Normal Mode */
	tpmon.perf_req = 0;
	queue_work(tpmon.tpmon_wq, &tpmon.tpmon_work);
	if (!otg_connection)
		dwc3_otg_pm_ctrl(g_dwc3_exynos, 1);
}

static void usb_tpmon_work(struct work_struct *data)
{
	if (tpmon.perf_req) {
		/* Setup Unlock Timer */
		pr_debug("%s: Start Unlock Timer!!\n", __func__);
		mod_timer(&tpmon.qos_unlock_timer,
				jiffies + QOS_UNLOCK_TIME);
	}

	if (tpmon.perf_req == tpmon.perf_stat) {
		pr_debug("%s: perf_req == perf_stat (%d == %d) return!\n",
			__func__, tpmon.perf_req, tpmon.perf_stat);
		return;
	}

	usb_tpmon_freq_ctrl(&tpmon, tpmon.perf_req);
	if (!otg_connection)
		dwc3_otg_pm_ctrl(g_dwc3_exynos, 0);
}

static int usb_tpmon_parse_cpu_clusters(struct tpmon_data *tpmon)
{
	struct device *dev = tpmon->dev;
	struct tpmon_devfreq *devfreq = &tpmon->devfreq;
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
		if (!cluster)
			break;

		cpu_node = of_get_child_by_name(cluster, "core0");
		if (cpu_node) {
			cpu_node = of_parse_phandle(cpu_node, "cpu", 0);
			clusters[num_clusters] =
				of_cpu_node_to_id(cpu_node);
		}
		num_clusters++;
	} while (cluster);
	devfreq->num_clusters = num_clusters;

	return 0;
}

static void usb_tpmon_init_cpufreq(struct tpmon_data *tpmon)
{
	struct device *dev = tpmon->dev;
	struct tpmon_devfreq *devfreq = &tpmon->devfreq;
	unsigned int wished[MAX_CLUSTERS] = {0,};
	struct cpufreq_policy *policy;
	struct cpufreq_frequency_table *pos, *table;
	struct device_node *np = dev->of_node;
	struct device_node *child_np;
	int table_len = 0;
	int i, ret;

	ret = usb_tpmon_parse_cpu_clusters(tpmon);
	if (ret) {
		dev_err(dev, "%s: failed to parse CPU DT\n", __func__);
		return;
	}

	child_np = of_get_child_by_name(np, "usb-pm-qos");
	if (!child_np)
		dev_info(dev, "%s: No usb-pm-qos node, not quarantee pm qos\n",
				__func__);
	else {
		ret = of_property_count_u32_elems(child_np,
						"cpufreq-qos-levels");
		if (ret < 0) {
			dev_info(dev, "%s: No usb-pm-qos node, not quarantee pm qos\n", __func__);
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

	devfreq->pm_qos_cluster = devm_kzalloc(dev,
			sizeof(struct freq_qos_request) * (policy->cpu + 1),
			GFP_KERNEL);
	if (!devfreq->pm_qos_cluster) {
		pr_info("%s: pm_qos_cluster alloc fail!\n", __func__);
		return;
	}

	devfreq->cluster_qos_value = devm_kzalloc(dev,
			sizeof(s32) * (policy->cpu + 1), GFP_KERNEL);
	if (!devfreq->cluster_qos_value) {
		pr_info("%s: cluster_qos_value alloc fail!\n", __func__);
		return;
	}

	for (i = 0; i < devfreq->num_clusters; i++) {
		policy = cpufreq_cpu_get(devfreq->clusters[i]);
		if (!policy)
			continue;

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

		freq_qos_add_request(&policy->constraints,
				&devfreq->pm_qos_cluster[policy->cpu], FREQ_QOS_MIN, 0);
	}

	pr_info("%s ---\n", __func__);
}

static void usb_tpmon_init_devfreq(struct tpmon_data *tpmon)
{
	struct device *dev = tpmon->dev;
	struct tpmon_devfreq *devfreq = &tpmon->devfreq;
	struct device_node *np = dev->of_node;
	struct device_node *child_np;

	devfreq->val_pm_qos_int = 0;
	devfreq->val_pm_qos_mif = 0;

	child_np = of_get_child_by_name(np, "usb-pm-qos");

	if (!child_np) {
		dev_info(dev, "%s: No usb-pm-qos node, return\n", __func__);
		return;
	}

	of_property_read_u32(child_np, "perf-int",
			&devfreq->val_pm_qos_int);
	of_property_read_u32(child_np, "perf-mif",
			&devfreq->val_pm_qos_mif);
	of_property_read_u32(child_np, "perf-hsi0",
			&devfreq->val_pm_qos_hsi0);
	dev_info(dev, "%s read perf-int: %d\n", __func__, devfreq->val_pm_qos_int);
	dev_info(dev, "%s read perf-mif: %d\n", __func__, devfreq->val_pm_qos_mif);
	dev_info(dev, "%s read perf-hsi0: %d\n", __func__, devfreq->val_pm_qos_hsi0);

	exynos_pm_qos_add_request(&devfreq->pm_qos_int, PM_QOS_DEVICE_THROUGHPUT, 0);
	exynos_pm_qos_add_request(&devfreq->pm_qos_mif, PM_QOS_BUS_THROUGHPUT, 0);
	exynos_pm_qos_add_request(&devfreq->pm_qos_hsi0, PM_QOS_HSI0_THROUGHPUT, 0);
}
static void usb_tpmon_freq_ctrl(struct tpmon_data *tpmon, int perf_req)
{
	struct tpmon_devfreq *devfreq = &tpmon->devfreq;
	int value, i;

	pr_info("%s perf_req : %d\n", __func__, perf_req);

	if (devfreq->val_pm_qos_mif) {
		value = perf_req ? devfreq->val_pm_qos_mif : 0;
		exynos_pm_qos_update_request(&devfreq->pm_qos_mif, value);
	}

	if (devfreq->val_pm_qos_int) {
		value = perf_req ? devfreq->val_pm_qos_int : 0;
		exynos_pm_qos_update_request(&devfreq->pm_qos_int, value);
	}

	if (devfreq->val_pm_qos_hsi0) {
		value = perf_req ? devfreq->val_pm_qos_hsi0 : 0;
		exynos_pm_qos_update_request(&devfreq->pm_qos_hsi0, value);
	}

	if (!devfreq->pm_qos_cluster)
		return;

	for (i = 0; i < devfreq->num_clusters; i++) {
		struct cpufreq_policy *policy;

		policy = cpufreq_cpu_get(devfreq->clusters[i]);
		if (!policy)
			continue;


		if (!freq_qos_request_active(&devfreq->pm_qos_cluster[policy->cpu])) {
			pr_info("%s: unknown object[%d]\n", __func__, policy->cpu);
			continue;
		}

		value = perf_req ? devfreq->cluster_qos_value[i] : 0;
		freq_qos_update_request(&devfreq->pm_qos_cluster[policy->cpu], value);
	}
	tpmon->perf_stat = perf_req;
}
void usb_tpmon_init(struct device *dev)
{
	int ret;

	pr_info("%s\n", __func__);

	tpmon.tpmon_wq = alloc_ordered_workqueue("usb_tpmon_wq",
				__WQ_LEGACY | WQ_MEM_RECLAIM | WQ_FREEZABLE);
	INIT_WORK(&tpmon.tpmon_work, usb_tpmon_work);
	timer_setup(&tpmon.qos_unlock_timer, timer_qos_unlock, 0);

	ret = sysfs_create_file(&dev->kobj, &dev_attr_threshold.attr);
	if (ret)
		dev_err(dev, "%s - Couldn't create sysfs for tpmon threshold\n", __func__);

	tpmon.dev = dev;

	usb_tpmon_init_cpufreq(&tpmon);
	usb_tpmon_init_devfreq(&tpmon);
}

void usb_tpmon_exit(void)
{
	pr_info("%s\n", __func__);
	destroy_workqueue(tpmon.tpmon_wq);
}

void usb_tpmon_open(void)
{
	pr_info("%s\n", __func__);
	usb_tpmon_init_data();
}

/* Call this function at removing USB */
void usb_tpmon_close(void)
{
	pr_info("%s\n", __func__);
	pr_info("USB TPMON - Unlock all.\n");
	pr_info("USB TPMON - Del Timer!!!.\n");
	del_timer_sync(&tpmon.qos_unlock_timer);

	if (tpmon.perf_stat)
		usb_tpmon_freq_ctrl(&tpmon, 0);
}


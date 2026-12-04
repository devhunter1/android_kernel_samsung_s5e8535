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
#include <linux/version.h>
#include <soc/samsung/exynos_pm_qos.h>
#include <linux/pm_opp.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <soc/samsung/exynos-devfreq.h>
#if IS_ENABLED(CONFIG_SOC_S5E9965)
#include <dtc/dt-bindings/soc/samsung/s5e9965-devfreq.h>
#elif IS_ENABLED(CONFIG_SOC_S5E9955)
#include <dtc/dt-bindings/soc/samsung/s5e9955-devfreq.h>
#else
#include <dtc/dt-bindings/soc/samsung/s5e8865-devfreq.h>
#endif

#include "npu-log.h"
#include "npu-device.h"
#include "npu-state.h"
#include "dsp-dhcp.h"

struct npu_state npu_state;

static ssize_t sysfs_show_cur_state(const struct class *class,
		const struct class_attribute *attr, char *buf)
{
	int i = 0;
	i += scnprintf(buf + i, PAGE_SIZE - i, "%u\n", npu_state.cur_state);
	return i;
}
#if IS_ENABLED(CONFIG_SOC_S5E9955)
static bool _is_down(int set_idx) {
	unsigned long cur_npu0_freq = exynos_devfreq_get_domain_freq(DEVFREQ_NPU);
	unsigned long set_npu0_freq = npu_state.npu_freq_level[set_idx].npu0;
	unsigned long cur_npu1_freq = exynos_devfreq_get_domain_freq(DEVFREQ_DSP);
	unsigned long set_npu1_freq = npu_state.npu_freq_level[set_idx].npu1;
	if (cur_npu0_freq > set_npu0_freq)
		return true;
	if ((cur_npu0_freq == set_npu0_freq)
		&& (cur_npu0_freq == npu_state.npu_freq_level[npu_state.node_num - 1].npu0)) {
		if (cur_npu1_freq > set_npu1_freq)
			return true;
	}
	return false;
}
#endif
static ssize_t sysfs_store_cur_state(const struct class *class,
		const struct class_attribute *attr, const char *buf, size_t count)
{
	int ret = 0, value = 0;
	ret = sscanf(buf, "%d", &value);
	if (ret != 1) {
		pr_err("%s(%d) Failed to parse input\n", __func__, __LINE__);
		return count;
	}
	if (value < 0 || value >= npu_state.node_num) {
		pr_err("%s(%d) Invalid state value\n", __func__, __LINE__);
		return count;
	}
	npu_state.cur_state = (u32)value;
#if IS_ENABLED(CONFIG_SOC_S5E9965)
	npu_dvfs_pm_qos_update_request(&npu_state.npu_state_npucon_max,
			npu_state.npu_freq_level[npu_state.cur_state].npucon);
	npu_dvfs_pm_qos_update_request(&npu_state.npu_state_npu0_max,
			npu_state.npu_freq_level[npu_state.cur_state].npu0);
	npu_dvfs_pm_qos_update_request(&npu_state.npu_state_npu1_max,
			npu_state.npu_freq_level[npu_state.cur_state].npu1);
#elif IS_ENABLED(CONFIG_SOC_S5E9955)
	if (_is_down(value)) {
		npu_dvfs_pm_qos_update_request(&npu_state.npu_state_npu1_max,
				npu_state.npu_freq_level[npu_state.cur_state].npu1);
		npu_dvfs_pm_qos_update_request(&npu_state.npu_state_npucon_max,
				npu_state.npu_freq_level[npu_state.cur_state].npucon);
		npu_dvfs_pm_qos_update_request(&npu_state.npu_state_npu0_max,
				npu_state.npu_freq_level[npu_state.cur_state].npu0);
	} else {
		npu_dvfs_pm_qos_update_request(&npu_state.npu_state_npu0_max,
				npu_state.npu_freq_level[npu_state.cur_state].npu0);
		npu_dvfs_pm_qos_update_request(&npu_state.npu_state_npucon_max,
				npu_state.npu_freq_level[npu_state.cur_state].npucon);
		npu_dvfs_pm_qos_update_request(&npu_state.npu_state_npu1_max,
				npu_state.npu_freq_level[npu_state.cur_state].npu1);
	}
#else
	npu_dvfs_pm_qos_update_request(&npu_state.npu_state_npucon_max,
			npu_state.npu_freq_level[npu_state.cur_state].npucon);
	npu_dvfs_pm_qos_update_request(&npu_state.npu_state_npu0_max,
			npu_state.npu_freq_level[npu_state.cur_state].npu0);
#endif
	return count;
}

static ssize_t sysfs_show_state_list(const struct class *class,
		const struct class_attribute *attr, char *buf)
{
	int i = 0;
	int count = 0;
	for (i = 0; i < npu_state.node_num; i++) {
		count += scnprintf(&buf[count], PAGE_SIZE - count, "%d ", i);
	}
	count += scnprintf(&buf[count], PAGE_SIZE - count, "\n");
	return count;
}

static ssize_t sysfs_show_npu_clock(const struct class *class,
		const struct class_attribute *attr, char *buf)
{
	int i = 0;
	int count = 0;
	unsigned long npucon_freq = 0;
	unsigned long npu0_freq = 0;
	unsigned long npu1_freq = 0;
	for(i = 0; i < npu_state.node_count; i++) {
		count += scnprintf(&buf[count], PAGE_SIZE - count, "%s, ", npu_state.node_name[i]);
	}
	count += scnprintf(&buf[count], PAGE_SIZE - count, "\n");
#if IS_ENABLED(CONFIG_SOC_S5E9965)
	npucon_freq = exynos_devfreq_get_domain_freq(DEVFREQ_NPUCON);
	npu0_freq = exynos_devfreq_get_domain_freq(DEVFREQ_NPU0);
	npu1_freq = exynos_devfreq_get_domain_freq(DEVFREQ_NPU1);
	count += scnprintf(buf + count, PAGE_SIZE - count, "%lu, %lu, %lu\n",
			npucon_freq, npu0_freq, npu1_freq);
#elif IS_ENABLED(CONFIG_SOC_S5E9955)
	npucon_freq = exynos_devfreq_get_domain_freq(DEVFREQ_DNC);
	npu0_freq = exynos_devfreq_get_domain_freq(DEVFREQ_NPU);
	npu1_freq = exynos_devfreq_get_domain_freq(DEVFREQ_DSP);
	count += scnprintf(buf + count, PAGE_SIZE - count, "%lu, %lu, %lu\n",
			npucon_freq, npu0_freq, npu1_freq);
#else
	npucon_freq = exynos_devfreq_get_domain_freq(DEVFREQ_DNC);
	npu0_freq = exynos_devfreq_get_domain_freq(DEVFREQ_NPU);
	(void)npu1_freq;

	count += scnprintf(buf + count, PAGE_SIZE - count, "%lu, %lu\n", npucon_freq, npu0_freq);
#endif
	return count;
}
static ssize_t sysfs_show_npu_clock_table(const struct class *class,
		const struct class_attribute *attr, char *buf)
{
	int i = 0;
	int count = 0;
	for (i = 0; i < npu_state.node_count; i++) {

		count += scnprintf(&buf[count], PAGE_SIZE - count, "%s, ", npu_state.node_name[i]);
	}
	count += scnprintf(&buf[count], PAGE_SIZE - count, "\n");
	for (i = 0; i < npu_state.node_num; i++) {

#if IS_ENABLED(CONFIG_SOC_S5E9965) || IS_ENABLED(CONFIG_SOC_S5E9955)
		count += scnprintf(&buf[count], PAGE_SIZE - count, "%u, %u, %u\n",
				npu_state.npu_freq_level[i].npucon,
				npu_state.npu_freq_level[i].npu0,
				npu_state.npu_freq_level[i].npu1);
#else
		count += scnprintf(&buf[count], PAGE_SIZE - count, "%u, %u\n",
		npu_state.npu_freq_level[i].npucon, npu_state.npu_freq_level[i].npu0);
#endif
	}
	return count;
}

static ssize_t sysfs_show_time_in_state(const struct class *class,
	const struct class_attribute *attr, char *buf)
{
#if IS_ENABLED(CONFIG_SOC_S5E9965) || IS_ENABLED(CONFIG_SOC_S5E9955)
	int i = 0;
	int count = 0;
	struct npu_device *dev = npu_state.npu_device;
	dhcp_table *dhcp_table = dev->system.dhcp_table;

	for(i = 0; i < npu_state.node_num; i++) {
		count += scnprintf(&buf[count], PAGE_SIZE - count, "%u\t%u\n",
				npu_state.npu_freq_level[i].npu0,
				dhcp_table->TIME_IN_STATE[npu_state.node_num - i - 1] / 1000);
	}

	return count;
#else
	int count = 0;
	count += scnprintf(&buf[count], PAGE_SIZE - count, "time_in_state is not supported\n");
	return count;
#endif
}

static int npu_qos_parsing_dt(struct npu_device *device)
{
	int i = 0, ret = 0;
	struct device *dev = device->dev;
	ret = of_property_read_u32(dev->of_node, "samsung,npunode-num",
				&npu_state.node_num);
	if (ret) {
		probe_err("failed parsing npunode dt(npunode-num)\n");
		return ret;
	}
	if (npu_state.node_num >= NPU_MAX_FREQ_NODE_NUM) {
		probe_err("npunode-num(%d) is bigger than NPU_MAX_NODE_NUM(%d)\n",
			npu_state.node_num, NPU_MAX_FREQ_NODE_NUM);
		return -ENOSPC;
	}
	npu_state.npu_freq_level = (struct npu_state_freq_info*)kmalloc(
		sizeof(struct npu_state_freq_info) * npu_state.node_num, GFP_KERNEL);
    if (!npu_state.npu_freq_level) {
        probe_err("Failed to allocate memory for npu_freq_level\n");
        return -ENOMEM;
    }
	npu_state.node_count = of_property_count_strings(dev->of_node, "samsung,npunode-names");
	if (IS_ERR_VALUE((unsigned long)npu_state.node_count)) {
		probe_err("failed to count node name in %s node\n", dev->of_node->name);
		ret = -ENXIO;
		goto p_err;
	}
	/* npu - dnc engine */
	ret = of_property_read_u32_array(dev->of_node, "samsung,npunode-freq",
			(u32 *)npu_state.npu_freq_level, npu_state.node_count * npu_state.node_num);
	if (ret) {
		probe_err("failed parsing governor dt(npugovernor-npufreq)\n");
		ret = -ENXIO;
		goto p_err;
	}
	for(i = 0; i < npu_state.node_count; i++) {
		ret = of_property_read_string_index(dev->of_node, "samsung,npunode-names",
					i, (const char **)&npu_state.node_name[i]);
		if (ret) {
			probe_err("failed to read node name %d from %s node : %d\n",
					i, dev->of_node->name, ret);
			ret = -ENXIO;
            goto p_err;
		}
	}
#if IS_ENABLED(CONFIG_SOC_S5E9965) ||  IS_ENABLED(CONFIG_SOC_S5E9955)
	probe_info(" NPU (NPUCON NPU0 NPU1) freq\n");
	for (i = 0; i < npu_state.node_num; i++)
		probe_info("[%d] %u %u %u\n", i,
				npu_state.npu_freq_level[i].npucon,
				npu_state.npu_freq_level[i].npu0,
				npu_state.npu_freq_level[i].npu1);
#else
	probe_info("NPU (NPUCON NPU) freq\n");
	for (i = 0; i < npu_state.node_num; i++)
		probe_info("[%d] %u %u\n", i,
				npu_state.npu_freq_level[i].npucon,
				npu_state.npu_freq_level[i].npu0);
#endif

    return 0;
p_err:
	kfree(npu_state.npu_freq_level);
	npu_state.npu_freq_level = NULL;
	return ret;
}
static struct class_attribute npu_state_sysfs_attr[] = {
	__ATTR(cur_state, 0600,
		sysfs_show_cur_state,
		sysfs_store_cur_state),
	__ATTR(state_list, 0400,
		sysfs_show_state_list,
		NULL),
	__ATTR(npu_clock, 0444,
		sysfs_show_npu_clock,
		NULL),
	__ATTR(npu_clock_table, 0400,
		sysfs_show_npu_clock_table,
		NULL),
    __ATTR(time_in_state, 0400,
        sysfs_show_time_in_state,
        NULL),
};
static struct attribute *npu_state_class_attrs[] = {
	&npu_state_sysfs_attr[0].attr,
	&npu_state_sysfs_attr[1].attr,
	&npu_state_sysfs_attr[2].attr,
	&npu_state_sysfs_attr[3].attr,
	&npu_state_sysfs_attr[4].attr,
	NULL,
};
ATTRIBUTE_GROUPS(npu_state_class);
static struct class npu_state_class = {
	.name		= "npu_state",
	.class_groups	= npu_state_class_groups,
};
int npu_state_sysfs_create(struct npu_system *system)
{
	int ret = 0;
	struct npu_device *device;
	device = container_of(system, struct npu_device, system);
	ret = npu_qos_parsing_dt(device);
	if (ret) {
		probe_err("npu_qos parsing dt failed\n");
		return ret;
	}
	exynos_pm_qos_add_request(&npu_state.npu_state_npu0_max,
            NPU_PM_QOS_NPU0_THROUGHPUT_MAX,
			NPU_PM_QOS_NPU0_THROUGHPUT_MAX_DEFAULT_VALUE);
	exynos_pm_qos_add_request(&npu_state.npu_state_npucon_max,
            NPU_PM_QOS_NPUCON_THROUGHPUT_MAX,
			NPU_PM_QOS_NPUCON_THROUGHPUT_MAX_DEFAULT_VALUE);
#if IS_ENABLED(CONFIG_SOC_S5E9965) || IS_ENABLED(CONFIG_SOC_S5E9955)
	exynos_pm_qos_add_request(&npu_state.npu_state_npu1_max,
            NPU_PM_QOS_NPU1_THROUGHPUT_MAX,
			NPU_PM_QOS_NPU1_THROUGHPUT_MAX_DEFAULT_VALUE);
#endif
	npu_state.cur_state = 0;
    npu_state.npu_device = device;

	probe_info("npu_state create\n");
	probe_info("creating sysfs group %s\n", npu_state_class.name);
	ret = class_register(&npu_state_class);
	if (ret) {
		probe_err("failed(%d) to create sysfs for %s\n",
						ret, npu_state_class.name);
	}
	return ret;
}

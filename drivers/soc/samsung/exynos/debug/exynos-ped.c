/*
 * Copyright (c) 2023 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Parity Error detector(PED) Driver for Samsung Exynos SOC
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/kernel.h>
#include <linux/device.h>
#include <linux/of.h>
#include <linux/module.h>
#include <linux/io.h>
#include <linux/interrupt.h>
#include <linux/of_irq.h>
#include <linux/platform_device.h>
#include <linux/pm_domain.h>
#include <linux/suspend.h>
#include <linux/platform_device.h>
#include <linux/panic_notifier.h>
#include <soc/samsung/cal-if.h>
#include <soc/samsung/exynos/debug-snapshot.h>
#include <soc/samsung/exynos-cpupm.h>
#include <soc/samsung/exynos/memlogger.h>
#include <exynos-ped.h>

static struct ped_dev *g_ped;

static bool ped_pd_is_power_up(struct lh_nodegroup *group)
{
	if (!group)
		return false;

	if (!group->pd_support)
		return true;

	return group->pd_status.power_on;
}

static bool ped_extra_group_pd_is_power_up(struct extra_nodegroup *group)
{
	if (!group)
		return false;

	if (!group->pd_support)
		return true;

	return group->pd_status.power_on;
}

struct lh_nodegroup *find_group_by_name(struct ped_dev *ped, const char* name)
{
	struct ped_platdata *pdata;
	struct lh_nodegroup *group = NULL;
	int i;

	if (!ped)
		return NULL;
	pdata = ped->pdata;
	dev_dbg(ped->dev, "%s: Looking for %s..\n", __func__, name);

	for (i = 0; i < pdata->num_nodegroup; i++) {
		if(!strncmp(name, pdata->lh_group[i].name,
				sizeof(pdata->lh_group[i].name))) {
			dev_dbg(ped->dev, "%s: %s(0x%08llx) found.\n", __func__,
				name, pdata->lh_group[i].phy_regs);
			group = &pdata->lh_group[i];
			break;
		}
	}

	return group;
}

struct extra_nodegroup *find_extra_group_by_name(struct ped_dev *ped, const char* name)
{
	struct ped_platdata *pdata;
	struct extra_nodegroup *group = NULL;
	int i;

	if (!ped)
		return NULL;
	pdata = ped->pdata;
	dev_dbg(ped->dev, "%s: Looking for %s..\n", __func__, name);

	for (i = 0; i < pdata->num_extra_nodegroup; i++) {
		if(!strncmp(name, pdata->extra_group[i].name,
				sizeof(pdata->extra_group[i].name))) {
			dev_dbg(ped->dev, "%s: %s(0x%08llx) found.\n", __func__,
				name, pdata->extra_group[i].phy_regs);
			group = &pdata->extra_group[i];
			break;
		}
	}

	return group;
}

static inline u32 count_to_bitmap(int count)
{
	if (count <= 0)
		return 0;
	if (count >= 32)
		return 0xFFFFFFFF;

	return (1U << count) - 1;
}

static inline void ped_int_clear(struct lh_nodegroup *group, bool en)
{
	writel(en ? 1 : 0, group->regs + LH_INT_CLR);
	mb();
}

static void ped_init_group(int num, u32 mask, void __iomem *ien_set, void __iomem *ien_clr)
{
	u32 val;

	if (!num)
		return;
	val = count_to_bitmap(num);

	writel(val, ien_set);
	mb();
	writel(mask, ien_clr);
	mb();
}

static void ped_init_by_group(struct lh_nodegroup *group)
{
	if (!ped_pd_is_power_up(group)) {
		dev_info(g_ped->dev, "%s: %s power off\n", __func__, &group->name[0]);
		return;
	}

	ped_int_clear(group, true);

	ped_init_group(group->num_group0, group->group0_mask,
		       group->regs + LH_INTC0_IEN_SET,
		       group->regs + LH_INTC0_IEN_CLR);

	ped_init_group(group->num_group1, group->group1_mask,
		       group->regs + LH_INTC1_IEN_SET,
		       group->regs + LH_INTC1_IEN_CLR);

	ped_int_clear(group, false);

	return;
}

static void ped_clear_group(int num, u32 mask, void __iomem *ien_clr)
{
	u32 val;

	if (!num)
		return;
	val = count_to_bitmap(num);

	val &= ~mask;

	writel(val, ien_clr);
	mb();
}

static void ped_clear_by_group(struct lh_nodegroup *group, bool is_sicd)
{
	if (!ped_pd_is_power_up(group)) {
		dev_info(g_ped->dev, "%s: %s power off\n", __func__, &group->name[0]);
		return;
	}

	ped_clear_group(group->num_group0,
			(is_sicd) ? group->group0_sicd_mask : group->group0_mask,
			group->regs + LH_INTC0_IEN_CLR);

	ped_clear_group(group->num_group1,
			(is_sicd) ? group->group1_sicd_mask : group->group1_mask,
			group->regs + LH_INTC1_IEN_CLR);
	return;
}

#define for_each_group_if(entry, idx, array, max, condition)			\
	for (idx = 0; idx < max; idx++)						\
		if (!(condition))						\
			continue;						\
		else								\
			for ((entry) = &(array)[idx]; (entry); (entry) = NULL)

#define for_each_group(entry, idx, array, max)				\
	for (idx = 0; idx < max; idx++)					\
		for ((entry) = &(array)[idx]; (entry); (entry) = NULL)

static int ped_init_all(struct ped_dev *ped)
{
	struct ped_platdata *pdata;
	struct lh_nodegroup *group;
	int i;

	if (!ped)
		return -ENODEV;

	if (ped->init_skip)
		return 0;

	pdata = ped->pdata;

	for_each_group_if(group, i, pdata->lh_group,
			  pdata->num_nodegroup, !pdata->lh_group[i].pd_support) {
		ped_init_by_group(group);
	}

	return 0;
}

static int ped_init_all_after_sicd(struct ped_dev *ped)
{
	struct ped_platdata *pdata;
	struct lh_nodegroup *group;
	int i;

	if (!ped)
		return -ENODEV;

	if (ped->init_skip)
		return 0;

	pdata = ped->pdata;

	for_each_group_if(group, i, pdata->lh_group,
			  pdata->num_nodegroup, !pdata->lh_group[i].pd_support) {

		if (!(group->group0_sicd_mask | group->group1_sicd_mask))
			continue;

		ped_init_by_group(group);
	}

	return 0;
}

static int ped_clear_all(struct ped_dev *ped)
{
	struct ped_platdata *pdata;
	struct lh_nodegroup *group;
	int i;

	if (!ped)
		return -ENODEV;

	if (ped->init_skip)
		return 0;

	pdata = ped->pdata;

	for_each_group(group, i, pdata->lh_group, pdata->num_nodegroup) {
		unsigned long flags;

		if (group->pd_support)
			raw_spin_lock_irqsave(&group->pd_status.lock, flags);

		if (!ped_pd_is_power_up(group)) {
			raw_spin_unlock_irqrestore(&group->pd_status.lock, flags);
			continue;
		}

		ped_int_clear(group, true);
		ped_clear_by_group(group, false);
		ped_int_clear(group, false);

		if (group->pd_support)
			raw_spin_unlock_irqrestore(&group->pd_status.lock, flags);
	}

	return 0;
}

static int ped_clear_all_before_sicd(struct ped_dev *ped)
{
	struct ped_platdata *pdata;
	struct lh_nodegroup *group;
	int i;

	if (!ped)
		return -ENODEV;

	if (ped->init_skip)
		return 0;

	pdata = ped->pdata;


	for_each_group_if(group, i, pdata->lh_group, pdata->num_nodegroup,
			  (pdata->lh_group[i].group0_sicd_mask |
			   pdata->lh_group[i].group1_sicd_mask)) {
		unsigned long flags;

		if (group->pd_support)
			raw_spin_lock_irqsave(&group->pd_status.lock, flags);

		ped_clear_by_group(group, true);

		if (group->pd_support)
			raw_spin_unlock_irqrestore(&group->pd_status.lock, flags);
	}

	return 0;
}

static void write_ped_history(const char *name, int grp, u64 result)
{
	struct ped_log_data log_data;

	if (!g_ped->log_err_obj)
		return;

	strncpy(log_data.name, name, sizeof(log_data.name) - 1);
	log_data.grp = grp;
	log_data.result = result;
	log_data.accumulated_count = ++g_ped->accumulated_count;
	memlog_write_array(g_ped->log_err_obj, MEMLOG_LEVEL_EMERG, &log_data);
}

static bool ped_dump_parity_fault(struct lh_nodegroup *group)
{
	bool need_wdt_rst;
	u32 result_g0 = 0;
	u32 result_g1 = 0;

	if (g_ped->monitoring_enabled)
		need_wdt_rst = false;
	else
		need_wdt_rst = true;

	if (!ped_pd_is_power_up(group)) {
		write_ped_history(&group->name[0], 0, PED_GRP_POWER_OFF_MAGIC);
		dev_info(g_ped->dev, "Block:%s Group#0:None(power down)\n", &group->name[0]);
		return need_wdt_rst;
	}

	if (group->num_group0 > 0) {
		result_g0 = readl(group->regs + LH_INTC0_IPEND);
		dev_info(g_ped->dev, "Block:%s Group#0:0x%08x\n", &group->name[0], result_g0);
		write_ped_history(&group->name[0], 0, result_g0);
	}

	if (group->num_group1 > 0) {
		result_g1 = readl(group->regs + LH_INTC1_IPEND);
		dev_info(g_ped->dev, "Block:%s Group#1:0x%08x\n", &group->name[0], result_g1);
		write_ped_history(&group->name[0], 1, result_g1);
	}

	if ((result_g0 & ~group->group0_ignore) || (result_g1 & ~group->group1_ignore)) {
		if (g_ped->monitoring_enabled)
			dev_dbg(g_ped->dev, "%s: PED fault (monitoring mode)\n", __func__);
		else
			dev_dbg(g_ped->dev, "%s: Need WDT to get S2D\n", __func__);
	} else {
		need_wdt_rst = false;
	}

	return need_wdt_rst;
}

static bool ped_dump_extra_parity_fault(struct extra_nodegroup *group)
{
	bool need_wdt_rst;
	u64 result = 0;

	if (g_ped->monitoring_enabled)
		need_wdt_rst = false;
	else
		need_wdt_rst = true;

	if (!ped_extra_group_pd_is_power_up(group)) {
		write_ped_history(&group->name[0], 0, PED_GRP_POWER_OFF_MAGIC);
		dev_info(g_ped->dev, "Block:%s Group:None(power down)\n", &group->name[0]);
		return need_wdt_rst;
	}

	result = readl(group->regs + TREX_PARITY_VECTOR_0);
	if (group->nr_vector > 1)
		result |= ((u64)readl(group->regs + TREX_PARITY_VECTOR_1) << 32);

	write_ped_history(&group->name[0], 0, result);
	dev_info(g_ped->dev, "Block:%s Group:0x%016llx\n", &group->name[0], result);

	return need_wdt_rst;
}

static void ped_extra_group_fault_injection(struct extra_nodegroup *group)
{
	void __iomem *reg;
	unsigned long flags;

	reg  = group->regs;

	local_irq_save(flags);
	writel(0x5, reg + TREX_PARITY_CTRL);
	mb();
	local_irq_restore(flags);
}

static void ped_clear_extra_group(struct extra_nodegroup *group)
{
	if (!ped_extra_group_pd_is_power_up(group))
		return;

	writel(0x3, group->regs + TREX_PARITY_CTRL);
	mb();
	writel(0x1, group->regs + TREX_PARITY_CTRL);
	mb();
}

static bool ped_dump_parity_fault_summary(void)
{
	struct lh_nodegroup *parity_int_comb;
	u64 result;
	int i, j;
	struct ped_platdata *pdata = g_ped->pdata;
	bool is_unhandled = false;
	bool need_wdt_rst = false;

	parity_int_comb = find_group_by_name(g_ped, "PARITY_INT_COMB");

	result = readl(parity_int_comb->regs + LH_INTC1_IPEND);
	result = result << 32;
	result |= readl(parity_int_comb->regs + LH_INTC0_IPEND);

	dev_info(g_ped->dev, "==================================\n");
	dev_info(g_ped->dev, "PARITY_INT_COMB : %016llx\n", result);

	for (i = 0; i < pdata->num_aggregator_list; i++) {
		if (result & ((u64)1 << i)) {
			const char *src = pdata->lh_aggregator_list[i];
			bool handled = false;

			dev_info(g_ped->dev, "Block %s: parity error found!!\n", src);
			for (j = 0; j < pdata->num_nodegroup; j++) {
				if(!strncmp(src, pdata->lh_group[j].name, strlen(src))) {
					unsigned long flags;
					struct lh_nodegroup *group;

					group = &pdata->lh_group[j];

					if (group->pd_support) {
						raw_spin_lock_irqsave(&group->pd_status.lock,
								      flags);
					}

					if (!ped_dump_parity_fault(group)) {
						/* clear interrupt */
						ped_clear_by_group(group, false);
						ped_init_by_group(group);
					} else {
						need_wdt_rst = true;
					}

					if (group->pd_support) {
						raw_spin_unlock_irqrestore(&group->pd_status.lock,
									   flags);
					}

					handled = true;
				}
			}

			for (j = 0; j < pdata->num_extra_nodegroup; j++) {
				if(!strncmp(src, pdata->extra_group[j].name, strlen(src))) {
					unsigned long flags;
					struct extra_nodegroup *group;

					group = &pdata->extra_group[j];

					if (group->pd_support) {
						raw_spin_lock_irqsave(&group->pd_status.lock,
								      flags);
					}

					if (!ped_dump_extra_parity_fault(group))
						ped_clear_extra_group(group);
					else
						need_wdt_rst = true;

					if (group->pd_support) {
						raw_spin_unlock_irqrestore(&group->pd_status.lock,
									   flags);
					}

					handled = true;
				}

			}

			if (!handled) {
				dev_info(g_ped->dev, "Block %s: parity error unhandled\n", src);
				is_unhandled = true;
			}
		}
	}

	if (is_unhandled) {
		write_ped_history(&parity_int_comb->name[0], 0, result);

		if (!g_ped->monitoring_enabled)
			need_wdt_rst = true;
	}

	if (!need_wdt_rst) {
		ped_clear_by_group(parity_int_comb, false);
		ped_init_by_group(parity_int_comb);
	}

	dev_info(g_ped->dev, "==================================\n");
	return need_wdt_rst;
}

static irqreturn_t ped_irq_handler(int irq, void *data)
{
	unsigned long flags;
	bool need_wdt_rst = false;

	dev_err(g_ped->dev, "Parity Error Detected!\n");

	spin_lock_irqsave(&g_ped->ctrl_lock, flags);

	need_wdt_rst = ped_dump_parity_fault_summary();

	spin_unlock_irqrestore(&g_ped->ctrl_lock, flags);

	if (need_wdt_rst)
		dbg_snapshot_do_dpm_policy(GO_S2D_ID);
	else
		dev_info(g_ped->dev, "No WDT. Ignore parity error!\n");

	return IRQ_HANDLED;
}

static void ped_fault_injection(struct lh_nodegroup *group)
{
	void __iomem *reg;
	unsigned long flags;

	reg  = group->regs;

	local_irq_save(flags);
	writel(1, reg + LH_FAULT_INJECT);
	mb();
	writel(0, reg + LH_FAULT_INJECT);
	mb();
	local_irq_restore(flags);
}

static ssize_t fault_injection_store(struct device *dev,
		struct device_attribute *attr, const char *buf, size_t count)
{
	struct ped_dev *ped;
	struct ped_platdata *pdata;
	struct lh_nodegroup *group;
	struct extra_nodegroup *extra_group;
	bool pd_support;
	struct ped_pd_status *pd_status;
	char name[16];
	int ret;
	unsigned long flags;

	ped = g_ped;
	pdata = ped->pdata;

	ret = sscanf(buf, "%15s", name);
	if (ret != 1) {
		dev_err(dev, "%s: Please type a group name.\n", __func__);
		return count;
	}

	group = find_group_by_name(g_ped, name);
	if (!group) {
		extra_group = find_extra_group_by_name(g_ped, name);

		if (!extra_group) {
			dev_err(dev, "%s: group  %s not found\n", __func__, name);
			return count;
		} else {
			pd_support = extra_group->pd_support;
			pd_status = &extra_group->pd_status;
		}
	} else {
		pd_support = group->pd_support;
		pd_status = &group->pd_status;
	}

	if (pd_support)
		raw_spin_lock_irqsave(&pd_status->lock, flags);

	if (!!group) {
		if (ped_pd_is_power_up(group))
			ped_fault_injection(group);
		else
			dev_err(dev, "%s: group %s power down! Skip it\n", __func__, name);
	} else {
		if (ped_extra_group_pd_is_power_up(extra_group))
			ped_extra_group_fault_injection(extra_group);
		else
			dev_err(dev, "%s: group %s power down! Skip it\n", __func__, name);
	}

	if (pd_support)
		raw_spin_unlock_irqrestore(&pd_status->lock, flags);

	return count;
}

static ssize_t monitoring_mode_show(struct device *dev,
				    struct device_attribute *attr, char *buf)
{
	if (!g_ped)
		return sysfs_emit(buf, "not probed\n");

	return sysfs_emit(buf, "%sabled\n", g_ped->monitoring_enabled ? "En" : "Dis");
}

static ssize_t monitoring_mode_store(struct device *dev,
				     struct device_attribute *attr,
				     const char *buf, size_t count)
{
	unsigned int val;
	int ret;

	if (!g_ped)
		return -EINVAL;

	ret = kstrtouint(buf, 0, &val);
	if (ret)
		return ret;

	if (val != 0 && val != 1)
		return -EINVAL;

	if (val)
		g_ped->monitoring_enabled = true;
	else
		g_ped->monitoring_enabled = false;

	return count;
}

static DEVICE_ATTR_WO(fault_injection);
static DEVICE_ATTR_RW(monitoring_mode);

static struct attribute *ped_drv_attrs[] = {
	&dev_attr_fault_injection.attr,
	&dev_attr_monitoring_mode.attr,
	NULL,
};

static const struct attribute_group ped_drv_attr_group = {
	.attrs = ped_drv_attrs,
};

static int ped_cpupm_notifier(struct notifier_block *self,
				unsigned long cmd, void *v)
{
	if (g_ped->suspend_state)
		goto out;

	switch (cmd) {
	case DSUPD_ENTER:
	case SICD_ENTER:
		ped_clear_all_before_sicd(g_ped);
		break;

	case DSUPD_EXIT:
	case SICD_EXIT:
		ped_init_all_after_sicd(g_ped);
		break;

	default:
		break;
	}
out:
	return NOTIFY_DONE;
}

static struct notifier_block ped_cpupm_notifier_block = {
	.notifier_call = ped_cpupm_notifier,
};

static int ped_pm_notifier(struct notifier_block *notifier, unsigned long pm_event, void *v)
{
	struct irq_desc *desc = irq_to_desc(g_ped->irq);

	switch (pm_event) {
	case PM_POST_SUSPEND:
		dev_dbg(g_ped->dev, "resume...\n");
		ped_init_all(g_ped);
		if (desc && desc->depth > 0)
			enable_irq(g_ped->irq);
		g_ped->suspend_state = false;
		break;
	default:
		break;
	}

	return NOTIFY_OK;
}

static size_t ped_memlog_data_to_string(void *src, size_t src_size,
					void *buf, size_t count, loff_t *pos)
{
	size_t n = 0;
	struct ped_log_data *data;
	unsigned long sec, usec;

	data = src;

	sec = data->ts / 1000000000;
	usec = (data->ts % 1000000000) / 1000;
	n += scnprintf(buf + n, count - n,
				"[%5lu.%06lu] %s-grp%llu:%08llx (%llu)\n",
				sec, usec, data->name, data->grp, data->result,
				data->accumulated_count);
	*pos += n;

	return sizeof(*data);
}

static int ped_panic_handler(struct notifier_block *nb, unsigned long mode, void *cmd)
{
	struct ped_log_data (*ped_history)[PED_LOG_CNT];
	int i, cnt;

	if (!g_ped->accumulated_count)
		return NOTIFY_OK;

	ped_history = g_ped->log_err_obj->vaddr;

	dev_err(g_ped->dev, "%llu PED fault history.\n", g_ped->accumulated_count);
	if (g_ped->accumulated_count > PED_LOG_CNT)
		cnt = PED_LOG_CNT;
	else
		cnt = g_ped->accumulated_count;

	for (i = (int)((g_ped->accumulated_count - 1) & (PED_LOG_CNT - 1)); cnt > 0; cnt--) {
		struct ped_log_data *data;
		unsigned long sec, usec;

		data = &(*ped_history)[i];
		sec = data->ts / 1000000000;
		usec = (data->ts % 1000000000) / 1000;
		dev_err(g_ped->dev, "[%5lu.%06lu] %s-grp%llu:%08llx (%llu)\n",
				    sec, usec, data->name, data->grp, data->result,
				    data->accumulated_count);

		if (i == 0)
			i = PED_LOG_CNT - 1;
		else
			i--;
	}

	return NOTIFY_OK;
}

static struct notifier_block nb_ped_panic_block = {
	.notifier_call = ped_panic_handler,
};

static void ped_memlog_register(void)
{
	int ret;

	if (!g_ped) {
		pr_err("Failed to get g_ped\n");
		return;
	}

	ret = memlog_register("ped", g_ped->dev, &g_ped->log_desc);
	if (ret) {
		pr_err("Failed to register PED memlog, err=%d\n", ret);
		return;
	}
	g_ped->log_err_obj = memlog_alloc_array(g_ped->log_desc, PED_LOG_CNT,
						sizeof(struct ped_log_data),
						NULL, "ped", "ped_log_data", 0);
	if (!g_ped->log_err_obj) {
		pr_err("Failed to allocate buffer for PED logging\n");
		memlog_unregister(g_ped->log_desc);
        } else {
		memlog_register_data_to_string(g_ped->log_err_obj, ped_memlog_data_to_string);
		atomic_notifier_chain_register(&panic_notifier_list, &nb_ped_panic_block);
	}
}

static void ped_memlog_unregister(void)
{
	memlog_free(g_ped->log_err_obj);
	memlog_unregister(g_ped->log_desc);
}

static int setup_ped_platdata(struct platform_device *pdev, struct ped_platdata *pdata)
{
	const struct ped_drv_data *drv_data;

	drv_data = of_device_get_match_data(&pdev->dev);

	if (!drv_data)
		return -ENODEV;

	pdata->lh_group = drv_data->lh_group;
	pdata->extra_group = drv_data->extra_group;
	pdata->num_extra_nodegroup = drv_data->num_extra_nodegroup;
	pdata->num_nodegroup = drv_data->num_nodegroup;
	pdata->lh_aggregator_list = drv_data->lh_aggregator_list;
	pdata->num_aggregator_list = drv_data->num_aggregator_list;

	return 0;
}

static int ped_pd_handler(struct notifier_block *nb, unsigned long event, void *arg)
{
	unsigned long flags;
	struct lh_nodegroup *group;
	struct ped_pd_status *status = container_of(nb, struct ped_pd_status, pd_nb);

	group = container_of(status, struct lh_nodegroup, pd_status);

	switch (event) {
	case EXYPD__OFF_PRE:
		raw_spin_lock_irqsave(&group->pd_status.lock, flags);
		status->power_on = false;
		raw_spin_unlock_irqrestore(&group->pd_status.lock, flags);
		break;
	case  EXYPD__ON_POST:
		raw_spin_lock_irqsave(&group->pd_status.lock, flags);
		status->power_on = true;
		raw_spin_unlock_irqrestore(&group->pd_status.lock, flags);
		break;
	default :
		break;
	}

	return NOTIFY_OK;
}

static int ped_init_group_power_status(struct device *dev, struct ped_pd_status *pd_status)
{
	struct exynos_pm_domain *pd_domain;

	pd_domain = exynos_pd_lookup_name(pd_status->name);
	if (!pd_domain)
		return -ENODEV;

	raw_spin_lock_init(&pd_status->lock);

	dev->pm_domain = &pd_domain->genpd.domain;
	pd_status->pd_nb.notifier_call = ped_pd_handler;

	exynos_pd_add_notifier(dev, &pd_status->pd_nb);

	if (exynos_pd_status(pd_domain) > 0)
		pd_status->power_on = true;
	else
		pd_status->power_on = false;

	return 0;
}

static int ped_probe(struct platform_device *pdev)
{
	struct ped_dev *ped;
	struct ped_platdata *pdata;
	char *node_name;
	struct device *dummy_dev;
	unsigned int irq;
	int ret, i;
	u32 val;
	struct device_node *np = pdev->dev.of_node;

	ped = devm_kzalloc(&pdev->dev,
				sizeof(struct ped_dev), GFP_KERNEL);
	if (!ped)
		return -ENOMEM;
	ped->dev = &pdev->dev;

	spin_lock_init(&ped->ctrl_lock);

	pdata = devm_kzalloc(&pdev->dev,
				sizeof(struct ped_platdata), GFP_KERNEL);
	if (!pdata)
		return -ENOMEM;

	if (setup_ped_platdata(pdev, pdata))
		return -ENODEV;

	ped->pdata = pdata;

	dummy_dev = devm_kzalloc(&pdev->dev, sizeof(struct device), GFP_KERNEL);
	if (!dummy_dev)
		return -ENOMEM;

	for (i = 0; i < pdata->num_nodegroup; i++) {
		struct lh_nodegroup *group = &pdata->lh_group[i];

		node_name = group->name;

		group->regs = devm_ioremap(&pdev->dev, group->phy_regs, LH_END_OF_REGS);
		if (group->regs == NULL) {
			dev_err(&pdev->dev, "failed to claim register region - %s\n", node_name);
			return -ENOENT;
		}

		if (group->pd_support) {
			if (ped_init_group_power_status(dummy_dev, &group->pd_status)) {
				dev_err(&pdev->dev,
					"failed to init power status - %s\n",
					node_name);
				return -ENODEV;
			}
		}
	}

	for (i = 0; i < pdata->num_extra_nodegroup; i++) {
		struct extra_nodegroup *group = &pdata->extra_group[i];

		node_name = group->name;

		group->regs = devm_ioremap(&pdev->dev, group->phy_regs + TREX_PARITY_BASE_OFFSET,
					   TREX_PARITY_SIZE);
		if (group->regs == NULL) {
			dev_err(&pdev->dev, "failed to claim register region - %s\n", node_name);
			return -ENOENT;
		}

		if (group->pd_support) {
			if (ped_init_group_power_status(dummy_dev, &group->pd_status)) {
				dev_err(&pdev->dev,
					"failed to init power status - %s\n",
					node_name);
				return -ENODEV;
			}
		}
	}

	devm_kfree(&pdev->dev, dummy_dev);

	irq = irq_of_parse_and_map(pdev->dev.of_node, 0);
	ped->irq = irq;
	irq_set_status_flags(irq, IRQ_NOAUTOEN);
	disable_irq(irq);
	ret = devm_request_irq(&pdev->dev, irq, ped_irq_handler, IRQF_NOBALANCING,
			dev_name(&pdev->dev), ped);
	if (ret != 0) {
		dev_err(&pdev->dev, "failed to request irq - %s\n", dev_name(&pdev->dev));
		return -ENOENT;
	}

	if (device_property_read_bool(&pdev->dev, "init-skip")) {
		ped->init_skip = true;
		dev_info(&pdev->dev, "Init skip is enabled\n");
	} else {
		dev_info(&pdev->dev, "Init skip is disabled\n");
	}

	if (np) {
		ret = of_property_read_u32(np, "monitoring-enable", &val);
		if (ret == 0 && val == 1)
			ped->monitoring_enabled = true;
	}
	dev_info(&pdev->dev, "monitoring %s\n", ped->monitoring_enabled ? "enabled" : "disabled");

	platform_set_drvdata(pdev, ped);
	ped->suspend_state = false;
	g_ped = ped;
	ped_init_all(g_ped);

	pm_notifier(ped_pm_notifier, INT_MAX);

	exynos_cpupm_notifier_register(&ped_cpupm_notifier_block);

	pdata->probed = true;
	dev_info(&pdev->dev, "success to probe Exynos PED v2 driver\n");

	ret = sysfs_create_group(&pdev->dev.kobj, &ped_drv_attr_group);
	if (ret)
		dev_err(&pdev->dev, "failed to create sysfs group: %d\n", ret);

	ped_memlog_register();

	enable_irq(ped->irq);

	return 0;
}

static void ped_remove(struct platform_device *pdev)
{
	ped_memlog_unregister();
	platform_set_drvdata(pdev, NULL);
}

static int ped_suspend(struct device *dev)
{
	dev_dbg(dev, "%s\n", __func__);

	g_ped->suspend_state = true;
	disable_irq(g_ped->irq);

	return ped_clear_all(g_ped);
}

static int ped_resume(struct device *dev)
{
	dev_dbg(dev, "%s\n", __func__);
	return 0;
}

static DEFINE_SIMPLE_DEV_PM_OPS(ped_pm_ops, ped_suspend, ped_resume);

#if IS_ENABLED(CONFIG_SOC_S5E9955)
static const struct ped_drv_data ped_drv_data_s5e9955 = {
	.lh_group = &s5e9955_nodegroup_list[0],
	.num_nodegroup = ARRAY_SIZE(s5e9955_nodegroup_list),
	.extra_group = &s5e9955_extra_nodegroup_list[0],
	.num_extra_nodegroup = ARRAY_SIZE(s5e9955_extra_nodegroup_list),
	.lh_aggregator_list = &s5e9955_lh_aggregator_list[0],
	.num_aggregator_list = ARRAY_SIZE(s5e9955_lh_aggregator_list),
};
#endif

#if IS_ENABLED(CONFIG_SOC_S5E9965)
static const struct ped_drv_data ped_drv_data_s5e9965 = {
	.lh_group = &s5e9965_nodegroup_list[0],
	.num_nodegroup = ARRAY_SIZE(s5e9965_nodegroup_list),
	.extra_group = &s5e9965_extra_nodegroup_list[0],
	.num_extra_nodegroup = ARRAY_SIZE(s5e9965_extra_nodegroup_list),
	.lh_aggregator_list = &s5e9965_lh_aggregator_list[0],
	.num_aggregator_list = ARRAY_SIZE(s5e9965_lh_aggregator_list),
};
#endif

static const struct of_device_id ped_dt_match[] = {
	{
		.compatible = "samsung,exynos",
		.data = NULL,
	},
#if IS_ENABLED(CONFIG_SOC_S5E9955)
	{
		.compatible = "samsung,s5e9955-exynos-ped",
		.data = &ped_drv_data_s5e9955,
	},
#endif
#if IS_ENABLED(CONFIG_SOC_S5E9965)
	{
		.compatible = "samsung,s5e9965-exynos-ped",
		.data = &ped_drv_data_s5e9965,
	},
#endif
	{},
};
MODULE_DEVICE_TABLE(of, ped_dt_match);

static struct platform_driver exynos_ped_v2_driver = {
	.probe = ped_probe,
	.remove = ped_remove,
	.driver = {
		.name = "exynos-ped-v2",
		.of_match_table = ped_dt_match,
		.pm = &ped_pm_ops,
	},
};
module_platform_driver(exynos_ped_v2_driver);

MODULE_DESCRIPTION("Samsung Exynos PED V2 DRIVER");
MODULE_LICENSE("GPL v2");
MODULE_ALIAS("platform:exynos-ped");

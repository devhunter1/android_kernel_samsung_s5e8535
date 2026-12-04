/*
 * Copyright (c) 2023 samsung electronics co., ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * Exynos CPUFREQ driver implementation
 */

#define pr_fmt(fmt)	KBUILD_MODNAME ": " fmt

#include <linux/init.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/cpu.h>
#include <linux/cpumask.h>
#include <linux/cpufreq.h>
#include <linux/pm_opp.h>
#include <linux/suspend.h>
#include <linux/platform_device.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/irq_work.h>
#include <linux/kthread.h>
#if IS_ENABLED(CONFIG_SCHED_EMS)
#include <linux/ems.h>
#endif

#include <uapi/linux/sched/types.h>

#include <soc/samsung/exynos/debug-snapshot.h>
#include <soc/samsung/cal-if.h>
#include <soc/samsung/ect_parser.h>
#include <soc/samsung/freq-qos-tracer.h>
#include <soc/samsung/exynos-dm.h>
#if IS_ENABLED(CONFIG_EXYNOS_CPU_THERMAL) || IS_ENABLED(CONFIG_EXYNOS_CPU_THERMAL_MODULE)
#include <soc/samsung/cpu_cooling.h>
#endif

#define CREATE_TRACE_POINTS
#include <trace/events/exynos_cpufreq.h>

#include <kunit/visibility.h>

struct exynos_cpufreq_file_operations {
	struct file_operations		fops;
	struct miscdevice		miscdev;
	struct freq_constraints		*freq_constraints;
	enum				freq_qos_req_type req_type;
	unsigned int			default_value;
};

struct exynos_cpufreq_domain {
	bool				enabled;

	struct cpumask			cpus;
	unsigned int			id;
	unsigned int			cal_id;
	unsigned int			dss_type;
	int				dm_type;

	struct cpufreq_frequency_table	*freq_table;
	unsigned int			table_size;

	unsigned int			max_freq;
	unsigned int			min_freq;
	unsigned int			boot_freq;
	unsigned int			resume_freq;
	unsigned int			request_freq;
	unsigned int			curr_freq;
	int				reason;
	int				flag;
	bool 				booting_boost;

	bool				fast_switch;
	raw_spinlock_t			fast_switch_lock;

	bool				in_suspend;

	struct freq_qos_request		min_qos_req;
	struct freq_qos_request		max_qos_req;
	struct freq_qos_request		user_min_qos_req;
	struct freq_qos_request		user_max_qos_req;
	struct freq_qos_request		suspend_min_qos_req;
	struct freq_qos_request		suspend_max_qos_req;
	struct delayed_work 		work;

	struct exynos_cpufreq_file_operations	min_qos_fops;
	struct exynos_cpufreq_file_operations	max_qos_fops;

	struct device_node		*dn;
	struct kobject			kobj;

	struct list_head		list;
	struct list_head		dm_list;

	struct mutex			lock;
};

unsigned int dm_dsu_type;

enum {
	FLEXBOOT_LIT = 1,	// LIT Core Flex and All Level Freq Change Allow
	FLEXBOOT_MID,		// MID Core Flex and All Level Freq Change Allow
	FLEXBOOT_BIG,		// BIG Core Flex and All Level Freq Change Allow
	FLEXBOOT_FLEX_ONLY,	// All Core Flex only. max limit
	FLEXBOOT_ALL,		// All Core Flex and All Level Freq Change Allow
	FLEXBOOT_B_VECTOR,
};

#define B_VECTOR_ALL	0xE4
#define B_VECTOR_MIN	0xE5
#define B_VECTOR_MAX	0xE6

#define SQT_IS_LOADING	(0x12384321)

int flexable_cpu_boot;
EXPORT_SYMBOL(flexable_cpu_boot);
module_param(flexable_cpu_boot, int, 0440);

static unsigned int sqt_cpufreq_loading;
module_param(sqt_cpufreq_loading, uint, 0440);

/* List head of cpufreq domain */
static LIST_HEAD(domains);
/******************************************************************************
 *                              HELPER FUNCTION                               *
 ******************************************************************************/
static struct cpufreq_policy *get_cpufreq_policy(struct exynos_cpufreq_domain *domain)
{
	struct cpumask active_cpus;

	cpumask_and(&active_cpus, cpu_active_mask, &domain->cpus);
	if (cpumask_empty(&active_cpus))
		return NULL;

	return cpufreq_cpu_get(cpumask_any(&active_cpus));
}

VISIBLE_IF_KUNIT struct exynos_cpufreq_domain *find_domain(unsigned int cpu)
{
	struct exynos_cpufreq_domain *domain;

	list_for_each_entry(domain, &domains, list)
		if (cpumask_test_cpu(cpu, &domain->cpus))
			return domain;

	pr_err("Cannot find cpufreq domain by cpu\n");

	return NULL;
}
EXPORT_SYMBOL_IF_KUNIT(find_domain);

int exynos_cpufreq_get_minfreq(int domain_id, u32 *min_freq)
{
	struct exynos_cpufreq_domain *domain;

	list_for_each_entry(domain, &domains, list) {
		if (domain->id == domain_id) {
			*min_freq = domain->min_freq;
			return 0;
		}
	}

	return -ENODEV;
}
EXPORT_SYMBOL_GPL(exynos_cpufreq_get_minfreq);

static unsigned int resolve_freq(struct cpufreq_policy *policy, unsigned int target_freq,
		int relation)
{
	int index = -1;

	if (relation == CPUFREQ_RELATION_L)
		index = cpufreq_table_find_index_al(policy, target_freq, false);
	else if (relation == CPUFREQ_RELATION_H)
		index = cpufreq_table_find_index_ah(policy, target_freq, false);

	if (index < 0) {
		pr_err("Target frequency(%d) is out of range\n", target_freq);
		return 0;
	}

	return policy->freq_table[index].frequency;
}

/******************************************************************************
 *                               CPUFREQ DEV FOPS                             *
 ******************************************************************************/
static ssize_t cpufreq_fops_write(struct file *filp, const char __user *buf,
		size_t count, loff_t *f_pos)
{
	struct freq_qos_request *req = filp->private_data;
	int value, ret;

	if (count == sizeof(int)) {
		if (copy_from_user(&value, buf, sizeof(int)))
			return -EFAULT;
	} else {
		ret = kstrtos32_from_user(buf, count, 16, &value);
		if (ret)
			return ret;
	}

	freq_qos_update_request(req, value);

	return count;
}

static ssize_t cpufreq_fops_read(struct file *filp, char __user *buf,
		size_t count, loff_t *f_pos)
{
	int value = 0;

	return simple_read_from_buffer(buf, count, f_pos, &value, sizeof(int));
}

static int cpufreq_fops_open(struct inode *inode, struct file *filp)
{
	struct exynos_cpufreq_file_operations *fops;
	struct freq_qos_request *req;
	int ret;

	fops = container_of(filp->f_op, struct exynos_cpufreq_file_operations, fops);
	req = kzalloc(sizeof(*req), GFP_KERNEL);
	if (!req)
		return -ENOMEM;

	filp->private_data = req;
	ret = freq_qos_tracer_add_request(fops->freq_constraints, req,
			fops->req_type, fops->default_value);

	return ret;
}

static int cpufreq_fops_release(struct inode *inode, struct file *filp)
{
	struct freq_qos_request *req = filp->private_data;

	freq_qos_tracer_remove_request(req);
	kfree(req);

	return 0;
}

static int init_fops(struct exynos_cpufreq_domain *domain, struct cpufreq_policy *policy)
{
	char *node_name_buffer;
	int ret, buffer_size;

	buffer_size = sizeof(char [64]);
	node_name_buffer = kzalloc(buffer_size, GFP_KERNEL);
	if (node_name_buffer == NULL)
		return -ENOMEM;

	snprintf(node_name_buffer, buffer_size, "cluster%d_freq_min", domain->id);

	domain->min_qos_fops.fops.write		= cpufreq_fops_write;
	domain->min_qos_fops.fops.read		= cpufreq_fops_read;
	domain->min_qos_fops.fops.open		= cpufreq_fops_open;
	domain->min_qos_fops.fops.release	= cpufreq_fops_release;
	domain->min_qos_fops.fops.llseek	= noop_llseek;

	domain->min_qos_fops.miscdev.minor	= MISC_DYNAMIC_MINOR;
	domain->min_qos_fops.miscdev.name	= node_name_buffer;
	domain->min_qos_fops.miscdev.fops	= &domain->min_qos_fops.fops;

	domain->min_qos_fops.freq_constraints	= &policy->constraints;
	domain->min_qos_fops.default_value	= FREQ_QOS_MIN_DEFAULT_VALUE;
	domain->min_qos_fops.req_type		= FREQ_QOS_MIN;

	ret = misc_register(&domain->min_qos_fops.miscdev);
	if (ret) {
		pr_err("CPUFREQ couldn't register misc device min for domain%d", domain->id);
		kfree(node_name_buffer);
		return ret;
	}

	node_name_buffer = kzalloc(buffer_size, GFP_KERNEL);
	if (node_name_buffer == NULL)
		return -ENOMEM;

	snprintf(node_name_buffer, buffer_size, "cluster%d_freq_max", domain->id);

	domain->max_qos_fops.fops.write		= cpufreq_fops_write;
	domain->max_qos_fops.fops.read		= cpufreq_fops_read;
	domain->max_qos_fops.fops.open		= cpufreq_fops_open;
	domain->max_qos_fops.fops.release	= cpufreq_fops_release;
	domain->max_qos_fops.fops.llseek	= noop_llseek;

	domain->max_qos_fops.miscdev.minor	= MISC_DYNAMIC_MINOR;
	domain->max_qos_fops.miscdev.name	= node_name_buffer;
	domain->max_qos_fops.miscdev.fops	= &domain->max_qos_fops.fops;

	domain->max_qos_fops.freq_constraints	= &policy->constraints;
	domain->max_qos_fops.default_value	= FREQ_QOS_MAX_DEFAULT_VALUE;
	domain->max_qos_fops.req_type		= FREQ_QOS_MAX;

	ret = misc_register(&domain->max_qos_fops.miscdev);
	if (ret) {
		pr_err("CPUFREQ couldn't register misc device max for domain%d", domain->id);
		kfree(node_name_buffer);
		return ret;
	}

	return 0;
}

/******************************************************************************
 *                            FREQUENCY SCALING                               *
 ******************************************************************************/
static void debug_pre_scale(struct exynos_cpufreq_domain *domain, unsigned int target_freq)
{
#if !IS_ENABLED(CONFIG_PRECISE_DVFS_LOGGING)
	dbg_snapshot_freq(domain->dss_type, domain->curr_freq, target_freq, DSS_FLAG_IN);
#endif
	dbg_snapshot_printk("ID %d: %d -> %d (%d), reason=%d, flag=%d\n",
			domain->id, domain->curr_freq, target_freq, DSS_FLAG_IN,
			domain->reason, domain->flag);
}

static void debug_post_scale(struct exynos_cpufreq_domain *domain, unsigned int target_freq,
		int result)
{
	dbg_snapshot_printk("ID %d: %d -> %d (%d)\n",
			domain->id, domain->curr_freq, target_freq, DSS_FLAG_OUT);
#if !IS_ENABLED(CONFIG_PRECISE_DVFS_LOGGING)
	dbg_snapshot_freq(domain->dss_type, domain->curr_freq, target_freq,
			result < 0 ? result : DSS_FLAG_OUT);
#endif
}

static int scale_slowpath(struct exynos_cpufreq_domain *domain, unsigned int target_freq,
		unsigned int relation, struct cpufreq_policy *policy)
{
	struct cpufreq_freqs freqs = {
		.policy = policy,
		.old = domain->curr_freq,
		.new = target_freq,
		.flags = 0,
	};
	int ret = 0;

	mutex_lock(&domain->lock);

	if (domain->curr_freq == target_freq) {
		ret = -EINVAL;
		goto out;
	}

	cpufreq_freq_transition_begin(policy, &freqs);
	debug_pre_scale(domain, target_freq);

	ret = cal_dfs_set_rate(domain->cal_id, target_freq);

	debug_post_scale(domain, target_freq, ret);
	cpufreq_freq_transition_end(policy, &freqs, ret);

	if (ret < 0) {
		pr_err("Failed to scale frequency of domain%d (%d -> %d)\n",
				domain->id, domain->curr_freq, target_freq);
		goto out;
	}

	pr_debug("CPUFREQ domain%d frequency change %u kHz -> %u kHz\n",
			domain->id, domain->curr_freq, target_freq);

#if IS_ENABLED(CONFIG_SCHED_EMS)
	et_arch_set_freq_scale(policy->related_cpus, target_freq, policy->cpuinfo.max_freq, NULL);
	mlt_cpufreq_transition_notifier(domain->id, target_freq);
#endif

	domain->curr_freq = target_freq;

out:
	mutex_unlock(&domain->lock);

	return ret;
}

#if IS_ENABLED(CONFIG_EXYNOS_DVFS_MANAGER)
static int scale_fastpath(struct exynos_cpufreq_domain *domain, unsigned int target_freq,
		unsigned int relation)
{
	int ret = 0;

	if (domain->request_freq == target_freq)
		return -EINVAL;

	domain->request_freq = target_freq;

	debug_pre_scale(domain, target_freq);

	ret = cal_dfs_set_rate_fast(domain->cal_id, target_freq);

	/* In fastpath, frequency change done event is delivered by fast_switch_notifier */
	if (ret < 0) {
		pr_err("Failed to scale frequency of domain%d (%d -> %d)\n",
				domain->id, domain->curr_freq, target_freq);
		return ret;
	}

	pr_debug("CPUFREQ domain%d frequency change %u kHz -> %u kHz\n",
			domain->id, domain->curr_freq, target_freq);

	return 0;
}

/**
 * dm_scaler - Carry out a frequency update.
 *
 * This function is called by DVFS manager to request frequency update.
 * This function is only used when "CONFIG_EXYNOS_DVFS_MANAGER" is enabled.
 */
static int dm_scaler(int dm_type, void *devdata, unsigned int target_freq,
		unsigned int relation)
{
	struct exynos_cpufreq_domain *domain = devdata;
	struct cpufreq_policy *policy;
	struct cpumask active_cpus;
	int ret = 0;

	cpumask_and(&active_cpus, cpu_active_mask, &domain->cpus);
	if (cpumask_empty(&active_cpus)) {
		pr_info("There is no active cpus in policy%d\n", cpumask_first(&domain->cpus));
		return -ENODEV;
	}

	policy = cpufreq_cpu_get(cpumask_any(&active_cpus));
	if (!policy) {
		pr_info("Failed to get cpufreq policy%d\n", cpumask_any(&active_cpus));
		return -ENODEV;
	}
#if IS_ENABLED(CONFIG_SCHED_EMS)
	domain->reason = ego_get_update_reason(policy);
	domain->flag = ego_get_flag(policy);
#endif

	if (domain->fast_switch)
		ret = scale_fastpath(domain, target_freq, relation);
	else
		ret = scale_slowpath(domain, target_freq, relation, policy);

	cpufreq_cpu_put(policy);

	return ret;
}

#elif IS_ENABLED(CONFIG_EXYNOS_ESCA_DVFS_MANAGER)
SRCU_NOTIFIER_HEAD_STATIC(exynos_cpufreq_transition_notifier_list);
int exynos_cpufreq_register_transition_notifier(struct notifier_block *nb)
{
	return srcu_notifier_chain_register(
			&exynos_cpufreq_transition_notifier_list, nb);
}
EXPORT_SYMBOL(exynos_cpufreq_register_transition_notifier);

static int exynos_cpufreq_transition_notifier_call(unsigned int domain_id,
						   unsigned int target_freq)
{
	return srcu_notifier_call_chain(
		&exynos_cpufreq_transition_notifier_list,
		target_freq,
		&domain_id);
}

/**
 * dm_scaler - Receive frequency transition for the update request.
 *
 * This function is called by "ESCA" DVFS manager to nofity cpufreq transition.
 * This function is only used when "CONFIG_EXYNOS_ESCA_DVFS_MANAGER" is enabled.
 */
static int dm_scaler(int dm_type, void *devdata, unsigned int target_freq,
		unsigned int duration)
{
	struct exynos_cpufreq_domain *domain = devdata;
	struct cpufreq_policy *policy = get_cpufreq_policy(domain);
	unsigned long latency = (unsigned long)ktime_to_us(duration);
	unsigned long flags;

	if (unlikely(!policy))
		return 0;

	raw_spin_lock_irqsave(&domain->fast_switch_lock, flags);

	debug_post_scale(domain, target_freq, 0);

	/* Frequency has not actually changed */
	if (domain->curr_freq == target_freq) {
		trace_cpufreq_scale_freq(domain->id, domain->curr_freq, target_freq,
					"early-return", latency);
		raw_spin_unlock_irqrestore(&domain->fast_switch_lock, flags);
		return 0;
	}

	/* To measure DVFS latency */
	trace_cpufreq_scale_freq(domain->id, domain->curr_freq, target_freq,
				"changed", latency);

	/*
	 * Update curr_freq.
	 * Frequency may actually be applied differently than
	 * requested vaule when dtm throttling.
	 */
	domain->curr_freq = target_freq;

	raw_spin_unlock_irqrestore(&domain->fast_switch_lock, flags);

	exynos_cpufreq_transition_notifier_call(domain->id, target_freq);

#if IS_ENABLED(CONFIG_SCHED_EMS)
	et_arch_set_freq_scale(policy->related_cpus, target_freq, policy->cpuinfo.max_freq, NULL);
	mlt_cpufreq_transition_notifier(domain->id, target_freq);
#endif

	return 0;
}

#else
/* No DVFS manager, dummpy code */
static int dm_scaler(int dm_type, void *devdata, unsigned int target_freq,
		unsigned int duration)
{
	struct exynos_cpufreq_domain *domain = devdata;
	struct cpufreq_policy *policy = get_cpufreq_policy(domain);

	if (unlikely(!policy))
		return 0;

	return 0;
}
#endif

/******************************************************************************
 *                          CPUFREQ DRIVER INTERFACE                          *
 ******************************************************************************/
/*
 * The time it takes on this CPU to switch between two frequencies in nanoseconds
 */
#define TRANSITION_LATENCY	5000000
static int exynos_cpufreq_init(struct cpufreq_policy *policy)
{
	struct exynos_cpufreq_domain *domain = find_domain(policy->cpu);

	if (unlikely(!domain))
		return -EINVAL;

	policy->fast_switch_possible = domain->fast_switch;
	policy->freq_table = domain->freq_table;
	policy->cpuinfo.transition_latency = TRANSITION_LATENCY;
	policy->dvfs_possible_from_any_cpu = true;
	cpumask_copy(policy->cpus, &domain->cpus);

	init_fops(domain, policy);

	domain->enabled = true;

	pr_info("Initialize cpufreq policy%d\n", policy->cpu);

	return 0;
}

VISIBLE_IF_KUNIT int exynos_cpufreq_verify(struct cpufreq_policy_data *new_policy)
{
	struct exynos_cpufreq_domain *domain;
	struct cpufreq_policy *policy;
	unsigned long max_capacity, capacity;
	unsigned int min = new_policy->min, max = new_policy->max;
	int policy_cpu = new_policy->cpu;

	domain = find_domain(policy_cpu);
	if (unlikely(!domain))
		return -EINVAL;

	policy = cpufreq_cpu_get(policy_cpu);
	if (!policy)
		return -ENODATA;

	/*
	 * When min/max frequency has been updated, find a valid frequency from the table
	 */
	if (min != policy->min)
		min = resolve_freq(policy, min, CPUFREQ_RELATION_L);
	if (max != policy->max)
		max = resolve_freq(policy, max, CPUFREQ_RELATION_H);

	min = min(min, max);

	new_policy->min = min;
	new_policy->max = max;

	cpufreq_cpu_put(policy);

	/* Update DM and thermal pressure with new min/max frequency */
	policy_update_call_to_DM(domain->dm_type, new_policy->min, new_policy->max);

	max_capacity = arch_scale_cpu_capacity(policy_cpu);
	capacity = (new_policy->max * max_capacity) / new_policy->cpuinfo.max_freq;
	//arch_set_thermal_pressure(&domain->cpus, max_capacity - capacity);

	return 0;
}
EXPORT_SYMBOL_IF_KUNIT(exynos_cpufreq_verify);

static int exynos_cpufreq_target(struct cpufreq_policy *policy, unsigned int target_freq,
		unsigned int relation)
{
	struct exynos_cpufreq_domain *domain = find_domain(policy->cpu);
	unsigned long freq;

	if (unlikely(!domain) || !domain->enabled)
		return -EINVAL;
#if IS_ENABLED(CONFIG_SCHED_EMS)
	domain->reason = ego_get_update_reason(policy);
	domain->flag = ego_get_flag(policy);
#endif
	if (list_empty(&domain->dm_list))
		return scale_slowpath(domain, target_freq, relation, policy);

	freq = (unsigned long)target_freq;

	return DM_CALL(domain->dm_type, &freq);
}

static unsigned int exynos_cpufreq_fast_switch(struct cpufreq_policy *policy,
		unsigned int target_freq)
{
	struct exynos_cpufreq_domain *domain = find_domain(policy->cpu);
	unsigned long freq, flags;

	if (unlikely(!domain) || !domain->enabled)
		return 0;

	freq = (unsigned long)target_freq;

	raw_spin_lock_irqsave(&domain->fast_switch_lock, flags);

	if (domain->request_freq == target_freq) {
		trace_cpufreq_scale_freq(domain->id, domain->request_freq, target_freq,
					"same-request", 0);
		raw_spin_unlock_irqrestore(&domain->fast_switch_lock, flags);
		return freq;
	}

#if IS_ENABLED(CONFIG_EXYNOS_ESCA_DVFS_MANAGER)
	trace_cpufreq_scale_freq(domain->id, domain->request_freq, target_freq,
				"request", 0);

	domain->request_freq = target_freq;
#if IS_ENABLED(CONFIG_SCHED_EMS)
	domain->reason = ego_get_update_reason(policy);
	domain->flag = ego_get_flag(policy);
#endif
	debug_pre_scale(domain, target_freq);
#endif
	if (DM_CALL(domain->dm_type, &freq))
		freq = 0;

	raw_spin_unlock_irqrestore(&domain->fast_switch_lock, flags);

	return freq;
}

static unsigned int exynos_cpufreq_get(unsigned int cpu)
{
	struct exynos_cpufreq_domain *domain = find_domain(cpu);
	unsigned int freq;

	if (unlikely(!domain))
		return 0;

	/* DVFS has not occur yet. Return boot freq. */
	if (unlikely(!domain->curr_freq))
		return domain->boot_freq;

	freq = (unsigned int)cal_dfs_get_rate(domain->cal_id);

	/* Abnormal condition. Return old freq. */
	if (!freq)
		return domain->curr_freq;

	return freq;
}

static int __exynos_cpufreq_suspend(struct cpufreq_policy *policy,
		struct exynos_cpufreq_domain *domain)
{
	struct work_struct *update_work = &policy->update;
	unsigned int freq;

	if (unlikely(!domain))
		return 0;

	/* skip resume freq during system restart to avoid WQ_MEM_RECLAIM warning by flush_work() */
	if (system_state == SYSTEM_RESTART)
		return 0;

	mutex_lock(&domain->lock);
	mutex_unlock(&domain->lock);

	freq = domain->resume_freq;

	freq_qos_update_request(&domain->suspend_min_qos_req, freq);
	freq_qos_update_request(&domain->suspend_max_qos_req, freq);

	flush_work(update_work);

	return 0;
}

static int exynos_cpufreq_suspend(struct cpufreq_policy *policy)
{
	return __exynos_cpufreq_suspend(policy, find_domain(policy->cpu));
}

static int __exynos_cpufreq_resume(struct cpufreq_policy *policy,
		struct exynos_cpufreq_domain *domain, bool release_max)
{
	if (unlikely(!domain))
		return -EINVAL;

	mutex_lock(&domain->lock);
	mutex_unlock(&domain->lock);

	if (domain->in_suspend && release_max) {
		freq_qos_update_request(&domain->suspend_max_qos_req, domain->max_freq);
	} else {
		freq_qos_update_request(&domain->suspend_max_qos_req, domain->max_freq);
		freq_qos_update_request(&domain->suspend_min_qos_req, domain->min_freq);
		domain->in_suspend = false;
	}

	return 0;
}

static int exynos_cpufreq_resume(struct cpufreq_policy *policy)
{
	return __exynos_cpufreq_resume(policy, find_domain(policy->cpu), true);
}

static int exynos_cpufreq_online(struct cpufreq_policy *policy)
{
	/* nothing to do */
	return 0;
}

static int exynos_cpufreq_offline(struct cpufreq_policy *policy)
{
	/* nothing to do */
	return 0;
}

static struct cpufreq_driver exynos_driver = {
	.name		= "exynos_cpufreq",
	.flags		= CPUFREQ_HAVE_GOVERNOR_PER_POLICY,
	.init		= exynos_cpufreq_init,
	.verify		= exynos_cpufreq_verify,
	.target		= exynos_cpufreq_target,
	.get		= exynos_cpufreq_get,
	.fast_switch	= exynos_cpufreq_fast_switch,
	.suspend	= exynos_cpufreq_suspend,
	.resume		= exynos_cpufreq_resume,
	.online		= exynos_cpufreq_online,
	.offline	= exynos_cpufreq_offline,
	.attr		= cpufreq_generic_attr,
};

/******************************************************************************
 *                               FREQ QOS HANDLER                             *
 ******************************************************************************/
/******************************************************************************
 *                                 DVFS MANAGER                               *
 ******************************************************************************/
struct exynos_cpufreq_dm {
	struct list_head		list;
	struct exynos_dm_constraint	c;
	int				master_cal_id;
	int				slave_cal_id;
	int				table_index;
};

struct dm_work {
	struct work_struct work;
	int slave_type;
	int table_index;
} dm_work;

static void change_dm_table_work(struct work_struct *work)
{
	struct exynos_cpufreq_domain *domain;
	struct exynos_cpufreq_dm *dm;
	int slave_type = dm_work.slave_type;
	int new_index = dm_work.table_index;

	list_for_each_entry(domain, &domains, list) {
		list_for_each_entry(dm, &domain->dm_list, list) {
			if (dm->c.dm_slave != slave_type)
				continue;

			if (!dm->c.support_variable_freq_table)
				continue;

			if (dm->table_index == new_index)
				continue;

			exynos_dm_change_freq_table(&dm->c, new_index);

			dm->table_index = new_index;
		}
	}
}

static int init_constraint_table_ect(struct exynos_dm_freq *dm_table, int table_length,
		struct device_node *dn)
{
	struct ect_minlock_domain *ect_domain;
	const char *ect_name;
	void *block;
	unsigned int row, col;
	bool valid_row = false;
	int ret;

	ret = of_property_read_string(dn, "ect-name", &ect_name);
	if (ret)
		return ret;

	block = ect_get_block(BLOCK_MINLOCK);
	if (!block)
		return -ENODEV;

	ect_domain = ect_minlock_get_domain(block, (char *)ect_name);
	if (!ect_domain)
		return -ENODEV;

	for (row = 0; row < table_length; row++) {
		unsigned int freq = dm_table[row].master_freq;

		for (col = 0; col < ect_domain->num_of_level; col++) {
			/* find row same as frequency */
			if (freq == ect_domain->level[col].main_frequencies) {
				dm_table[row].slave_freq = ect_domain->level[col].sub_frequencies;
				valid_row = true;
				break;
			}
		}

		/*
		 * Due to higher levels of constraint_freq should not be NULL,
		 * they should be filled with highest value of sub_frequencies
		 * of ect until finding first(highest) domain frequency fit with
		 * main_frequeucy of ect.
		 */
		if (!valid_row)
			dm_table[row].slave_freq = ect_domain->level[0].sub_frequencies;
	}

	return 0;
}

static int init_constraint_table_dt(struct exynos_dm_freq *dm_table, int table_length,
		struct device_node *dn)
{
	struct exynos_dm_freq *table;
	int size, table_size;
	int row, col;

	/*
	 * A DM constraint table row consists of master and slave frequency
	 * value, the size of a row is 64bytes. Divide size in half when
	 * table is allocated.
	 */
	size = of_property_count_u32_elems(dn, "table");
	if (size < 0)
		return size;

	table_size = size / 2;
	table = kcalloc(table_size, sizeof(struct exynos_dm_freq), GFP_KERNEL);
	if (!table)
		return -ENOMEM;

	of_property_read_u32_array(dn, "table", (unsigned int *)table, size);

	for (row = 0; row < table_length; row++) {
		unsigned int freq = dm_table[row].master_freq;

		for (col = 0; col < table_size; col++) {
			if (freq <= table[col].master_freq) {
				dm_table[row].slave_freq = table[col].slave_freq;
				break;
			}
		}
	}

	kfree(table);

	return 0;
}

static struct exynos_dm_freq *alloc_dm_table(struct exynos_cpufreq_domain *domain)
{
	struct exynos_dm_freq *dm_table;
	int index, r_index;

	dm_table = kcalloc(domain->table_size, sizeof(struct exynos_dm_freq), GFP_KERNEL);
	if (!dm_table)
		return NULL;

	/*
	 * fill master freq, domain frequency table is in ascending
	 * order, but DM constraint table must be in descending
	 * order.
	 */
	index = 0;
	r_index = domain->table_size - 1;
	while (r_index >= 0) {
		dm_table[index].master_freq =
			domain->freq_table[r_index].frequency;
		index++;
		r_index--;
	}

	return dm_table;
}

static int init_dm_constraint(struct exynos_cpufreq_domain *domain,
		struct device_node *dn, struct exynos_dm_constraint *c)
{
	struct exynos_dm_freq *dm_table;
	struct device_node *child;
	int index = 0, num_freq_table = 0;

	/* support to disable DM constraint at runtime */
	if (of_property_read_bool(dn, "dynamic-disable"))
		c->support_dynamic_disable = true;

	/* guidance indicates H/W constraint */
	if (of_property_read_bool(dn, "guidance"))
		c->guidance = true;

	num_freq_table = of_get_child_count(dn);

	if (num_freq_table > 1) {
		c->support_variable_freq_table = true;
		c->num_table_index = num_freq_table;
		c->variable_freq_table = kcalloc(num_freq_table, sizeof(struct exynos_dm_freq *),
				GFP_KERNEL);
	}

	c->table_length = domain->table_size;

	for_each_child_of_node(dn, child) {
		dm_table = alloc_dm_table(domain);
		if (!dm_table)
			return -ENOMEM;

		if (c->guidance) {
			if (init_constraint_table_ect(dm_table, domain->table_size, child))
				return -ENOMEM;
		} else {
			if (init_constraint_table_dt(dm_table, domain->table_size, child))
				return -ENOMEM;
		}

		if (c->support_variable_freq_table) {
			c->variable_freq_table[index] = dm_table;
			index++;
		} else {
			c->freq_table = dm_table;
		}

#if IS_ENABLED(CONFIG_SCHED_EMS)
		if (c->dm_slave == dm_dsu_type) {
			et_register_dsu_constraint(cpumask_any(&domain->cpus),
					dm_table, domain->table_size);
		}
#endif
	}

	return 0;
}

static int init_dm(struct exynos_cpufreq_domain *domain, struct device_node *dn)
{
	struct exynos_cpufreq_dm *dm;
	struct device_node *root;
	struct of_phandle_iterator iter;
	int cur_freq;
	int ret, err;

	ret = of_property_read_u32(dn, "dm-type", &domain->dm_type);
	if (ret)
		return ret;

	/*
	 * If cpus of domain are offline, initialize cur_freq of dm_data
	 * with min_freq to avoid freq/volt constraint with other
	 * freq/voltage domain.
	 */
	if (cpumask_intersects(&domain->cpus, cpu_online_mask))
		cur_freq = exynos_cpufreq_get(cpumask_any(&domain->cpus));
	else
		cur_freq = domain->min_freq;

	ret = exynos_dm_data_init(domain->dm_type, domain, domain->min_freq,
			domain->max_freq, cur_freq);
	if (ret)
		return ret;

	/* Initialize list head of DVFS Manager constraints */
	INIT_LIST_HEAD(&domain->dm_list);

	/*
	 * Initialize DVFS Manager constraints
	 * - constraint_type : minimum or maximum constraint
	 * - constraint_dm_type : cpu/mif/int/.. etc
	 * - guidance : constraint from chipset characteristic
	 * - freq_table : constraint table
	 */
	root = of_get_child_by_name(dn, "dm-constraints");
	of_for_each_phandle(&iter, err, root, "list", NULL, 0) {
		dm = kzalloc(sizeof(struct exynos_cpufreq_dm), GFP_KERNEL);
		if (!dm)
			goto init_fail;

		list_add_tail(&dm->list, &domain->dm_list);

		of_property_read_u32(iter.node, "const-type", &dm->c.constraint_type);
		of_property_read_u32(iter.node, "dm-slave", &dm->c.dm_slave);
		of_property_read_u32(iter.node, "master-cal-id", &dm->master_cal_id);
		of_property_read_u32(iter.node, "slave-cal-id", &dm->slave_cal_id);

		/* initialize DM constraint table */
		if (init_dm_constraint(domain, iter.node, &dm->c))
			goto init_fail;

		/* register DM constraint */
		ret = register_exynos_dm_constraint_table(domain->dm_type, &dm->c);
		if (ret)
			goto init_fail;
	}

	return register_exynos_dm_freq_scaler(domain->dm_type, dm_scaler);

init_fail:
	while (!list_empty(&domain->dm_list)) {
		dm = list_last_entry(&domain->dm_list, struct exynos_cpufreq_dm, list);
		list_del(&dm->list);
		kfree(dm->c.freq_table);
		kfree(dm);
	}

	return 0;
}

/******************************************************************************
 *                             CPU HOTPLUG CALLBACK                           *
 ******************************************************************************/
static int exynos_cpufreq_cpu_up_callback(unsigned int cpu)
{
	struct exynos_cpufreq_domain *domain;
	struct cpumask mask;

	/*
	 * CPU frequency is not changed before cpufreq_resume() is called.
	 * Therefore, if it is called by enable_nonboot_cpus(),
	 * it is ignored.
	 */
	if (cpuhp_tasks_frozen)
		return 0;

	domain = find_domain(cpu);
	if (unlikely(!domain))
		return 0;

	/*
	 * The first incoming cpu in domain enables frequency scaling
	 * and clears limit of frequency.
	 */
	cpumask_and(&mask, &domain->cpus, cpu_online_mask);
	if (cpumask_weight(&mask) == 1) {
		domain->enabled = true;
		freq_qos_update_request(&domain->max_qos_req, domain->max_freq);
	}

	return 0;
}

static int exynos_cpufreq_cpu_down_callback(unsigned int cpu)
{
	struct exynos_cpufreq_domain *domain;
	struct cpumask mask;

	/*
	 * CPU frequency is not changed after cpufreq_suspend() is called.
	 * Therefore, if it is called by disable_nonboot_cpus(),
	 * it is ignored.
	 */
	if (cpuhp_tasks_frozen)
		return 0;

	domain = find_domain(cpu);
	if (unlikely(!domain))
		return 0;

	/*
	 * The last outgoing cpu in domain limits frequency to minimum
	 * and disables frequency scaling.
	 */
	cpumask_and(&mask, &domain->cpus, cpu_online_mask);
	if (cpumask_weight(&mask) == 1) {
		freq_qos_update_request(&domain->max_qos_req, domain->min_freq);
		domain->enabled = false;
	}

	return 0;
}

/******************************************************************************
 *                               NOTIFIER HANDLER                             *
 ******************************************************************************/
#if IS_ENABLED(CONFIG_EXYNOS_DVFS_MANAGER)
static int exynos_cpufreq_fast_switch_notifier(struct notifier_block *notifier,
		unsigned long domain_id, void *data)
{
	struct exynos_cpufreq_domain *domain = NULL;
	struct cpufreq_policy *policy = NULL;
	unsigned int freq = ((struct exynos_dm_fast_switch_notify_data *)data)->freq;

	list_for_each_entry(domain, &domains, list)
		if ((domain->cal_id & 0xffff) == domain_id)
			break;

	if (unlikely(!domain))
		return NOTIFY_DONE;

	if (!domain->fast_switch)
		return NOTIFY_BAD;

	policy = get_cpufreq_policy(domain);
	if (unlikely(!policy))
		return NOTIFY_DONE;

	debug_post_scale(domain, freq, 0);
	domain->curr_freq = freq;

#if IS_ENABLED(CONFIG_SCHED_EMS)
	et_arch_set_freq_scale(policy->related_cpus, freq, policy->cpuinfo.max_freq, NULL);
	mlt_cpufreq_transition_notifier(domain->id, freq);
#endif

	return NOTIFY_OK;
}

static struct notifier_block exynos_cpufreq_fast_switch_nb = {
	.notifier_call = exynos_cpufreq_fast_switch_notifier,
};
#endif

static int exynos_cpufreq_pm_notifier(struct notifier_block *notifier,
		unsigned long pm_event, void *v)
{
	struct exynos_cpufreq_domain *domain;
	struct cpufreq_policy *policy;
	struct cpumask active_cpus;

	switch (pm_event) {
	case PM_SUSPEND_PREPARE:
		list_for_each_entry_reverse(domain, &domains, list) {
			cpumask_and(&active_cpus, cpu_active_mask, &domain->cpus);
			if (cpumask_empty(&active_cpus))
				continue;

			policy = cpufreq_cpu_get(cpumask_any(&active_cpus));
			if (!policy)
				continue;

			if (__exynos_cpufreq_suspend(policy, domain)) {
				cpufreq_cpu_put(policy);
				return NOTIFY_BAD;
			}
			domain->in_suspend = true;
			cpufreq_cpu_put(policy);
		}
		break;
	case PM_POST_SUSPEND:
		list_for_each_entry(domain, &domains, list) {
			cpumask_and(&active_cpus, cpu_active_mask, &domain->cpus);
			if (cpumask_empty(&active_cpus))
				continue;

			policy = cpufreq_cpu_get(cpumask_any(&active_cpus));
			if (!policy)
				continue;

			if (__exynos_cpufreq_resume(policy, domain, false)) {
				cpufreq_cpu_put(policy);
				return NOTIFY_BAD;
			}
			cpufreq_cpu_put(policy);
		}
		break;
	}
	return NOTIFY_OK;
}

static struct notifier_block exynos_cpufreq_pm = {
	.notifier_call = exynos_cpufreq_pm_notifier,
	.priority = INT_MAX,
};

#if IS_ENABLED(CONFIG_SCHED_EMS)
static void change_dm_table(int type, int index)
{
	if (dm_work.table_index == index)
		return;

	dm_work.slave_type = type;
	dm_work.table_index = index;

	schedule_work(&dm_work.work);
}

static int exynos_cpufreq_emstune_notifier(struct notifier_block *nb, unsigned long val, void *v)
{
	change_dm_table(dm_dsu_type, emstune_cpu_dsu_table_index(v));

	return NOTIFY_OK;
}

static struct notifier_block exynos_cpufreq_emstune_nb = {
	.notifier_call = exynos_cpufreq_emstune_notifier,
};
#endif

static void freq_qos_release(struct exynos_cpufreq_domain *domain)
{
	freq_qos_update_request(&domain->min_qos_req, domain->min_freq);
	freq_qos_update_request(&domain->max_qos_req, domain->max_freq);
}

static inline bool sqt_is_enable(void)
{
#if IS_ENABLED(CONFIG_SEC_FACTORY)
	return true;
#else
	if (sqt_cpufreq_loading == SQT_IS_LOADING)
		return true;
	return false;
#endif
}

static int init_freq_qos(struct exynos_cpufreq_domain *domain, struct cpufreq_policy *policy);
static int exynos_cpufreq_policy_notifier(struct notifier_block *nb, unsigned long val, void *data)
{
	struct cpufreq_policy *policy = data;
	struct exynos_cpufreq_domain *domain;
	int ret;

	if (val != CPUFREQ_CREATE_POLICY)
		return NOTIFY_OK;

	domain = find_domain(policy->cpu);
	if (unlikely(!domain))
		return NOTIFY_BAD;

#if IS_ENABLED(CONFIG_EXYNOS_CPU_THERMAL) || IS_ENABLED(CONFIG_EXYNOS_CPU_THERMAL_MODULE)
	exynos_cpufreq_cooling_register(domain->dn, policy);
#endif

	ret = init_freq_qos(domain, policy);
	if (ret) {
		pr_info("Failed to init pm_qos with err %d\n", ret);
		return ret;
	}

	return NOTIFY_OK;
}

static struct notifier_block exynos_cpufreq_policy_nb = {
	.notifier_call = exynos_cpufreq_policy_notifier,
	.priority = INT_MIN,
};

/******************************************************************************
 *                               SYSFS HANDLER                                *
 ******************************************************************************/
#define show_store_freq_qos(type)					\
static ssize_t freq_qos_##type##_show(struct device *dev,		\
		struct device_attribute *attr, char *buf)		\
{									\
	struct exynos_cpufreq_domain *domain;				\
	ssize_t count = 0;						\
									\
	list_for_each_entry(domain, &domains, list)			\
		count += snprintf(buf + count, 30,			\
			"policy%d: qos_%s: %d\n",			\
			cpumask_first(&domain->cpus), #type,		\
			domain->user_##type##_qos_req.pnode.prio);	\
									\
	return count;							\
}									\
									\
static ssize_t freq_qos_##type##_store(struct device *dev,		\
		struct device_attribute *attr,				\
		const char *buf, size_t count)				\
{									\
	struct exynos_cpufreq_domain *domain;				\
	int freq, cpu;							\
									\
	if (!sscanf(buf, "%d %8d", &cpu, &freq))			\
		return -EINVAL;						\
									\
	if (cpu < 0 || cpu >= NR_CPUS || freq < 0)			\
		return -EINVAL;						\
									\
	domain = find_domain(cpu);					\
	if (unlikely(!domain))						\
		return -EINVAL;						\
									\
	freq_qos_update_request(&domain->user_##type##_qos_req, freq);	\
									\
	return count;							\
}

show_store_freq_qos(min);
show_store_freq_qos(max);

static ssize_t boot_completed_store(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	struct exynos_cpufreq_domain *domain;
	int boot_completed;

	if (!sscanf(buf, "%d", &boot_completed))
		return -EINVAL;

	list_for_each_entry(domain, &domains, list) {
		if (boot_completed && domain->booting_boost) {
			domain->booting_boost = false;
			freq_qos_release(domain);
			pr_info("exynos_cpufreq: domain%d booting boost is released\n", domain->id);
		}
	}
	return count;
}

static DEVICE_ATTR_RW(freq_qos_max);
static DEVICE_ATTR_RW(freq_qos_min);
static DEVICE_ATTR_WO(boot_completed);

static void init_sysfs(struct kobject *kobj)
{
	if (sysfs_create_file(kobj, &dev_attr_freq_qos_max.attr))
		pr_err("Failed to create user_max node\n");

	if (sysfs_create_file(kobj, &dev_attr_freq_qos_min.attr))
		pr_err("Failed to create user_min node\n");

	if (sysfs_create_file(kobj, &dev_attr_boot_completed.attr))
		pr_err("Failed to create boot_completed node\n");
}

/* user_min_freq, user_max_freq
 * customer requirement: min/max control by cpufreq policy node
 * for support freq-qos-tracer, create this sysfs
 */
#define show_one(file_name, type)					\
static ssize_t show_##file_name						\
(struct cpufreq_policy *policy, char *buf)				\
{									\
	struct exynos_cpufreq_domain *domain;				\
									\
	domain = find_domain(policy->cpu);				\
	if (unlikely(!domain))						\
		return -EINVAL;						\
									\
	return sprintf(buf, "%u\n", domain->user_##type##_qos_req.pnode.prio);	\
}

#define store_one(file_name, type)					\
static ssize_t store_##file_name					\
(struct cpufreq_policy *policy, const char *buf, size_t count)		\
{									\
	unsigned long val;						\
	int ret;							\
	struct exynos_cpufreq_domain *domain;				\
									\
	ret = kstrtol(buf, 0, &val);					\
	if (ret)							\
		return ret;						\
									\
	domain = find_domain(policy->cpu);				\
	if (unlikely(!domain))						\
		return -EINVAL;						\
									\
	ret = freq_qos_update_request(&domain->user_##type##_qos_req, val);	\
	return ret >= 0 ? count : ret;					\
}

show_one(user_min_freq, min);
show_one(user_max_freq, max);
store_one(user_min_freq, min);
store_one(user_max_freq, max);

cpufreq_freq_attr_rw(user_min_freq);
cpufreq_freq_attr_rw(user_max_freq);

/******************************************************************************
 *                            DRIVER INITIALIZATION                           *
 ******************************************************************************/
static void print_domain_info(struct exynos_cpufreq_domain *domain)
{
	int i;
	char buf[10];

	pr_info("CPUFREQ of domain%d cal-id : %#x\n", domain->id, domain->cal_id);

	scnprintf(buf, sizeof(buf), "%*pbl", cpumask_pr_args(&domain->cpus));
	pr_info("CPUFREQ of domain%d sibling cpus : %s\n", domain->id, buf);

	pr_info("CPUFREQ of domain%d boot freq = %d kHz resume freq = %d kHz\n",
			domain->id, domain->boot_freq, domain->resume_freq);

	pr_info("CPUFREQ of domain%d max freq : %d kHz, min freq : %d kHz\n",
			domain->id, domain->max_freq, domain->min_freq);

	pr_info("CPUFREQ of domain%d table size = %d\n", domain->id, domain->table_size);

	for (i = 0; i < domain->table_size; i++) {
		if (domain->freq_table[i].frequency == CPUFREQ_ENTRY_INVALID)
			continue;

		pr_info("CPUFREQ of domain%d : L%-2d  %7d kHz\n", domain->id,
				domain->freq_table[i].driver_data,
				domain->freq_table[i].frequency);
	}
}

static void freq_qos_release_work(struct work_struct *work)
{
	struct exynos_cpufreq_domain *domain;

	domain = container_of(to_delayed_work(work), struct exynos_cpufreq_domain, work);
	freq_qos_release(domain);
}

static int init_freq_qos(struct exynos_cpufreq_domain *domain,
		struct cpufreq_policy *policy)
{
	struct device_node *dn = domain->dn;
	unsigned int boot_qos, val;
	int ret;
	s64 boost_duration;

	/* replace freq qos notifier with exynos-cpufreq's one */

	ret = freq_qos_tracer_add_request(&policy->constraints,
			&domain->min_qos_req, FREQ_QOS_MIN, domain->min_freq);
	if (ret < 0)
		return ret;

	ret = freq_qos_tracer_add_request(&policy->constraints,
			&domain->max_qos_req, FREQ_QOS_MAX, domain->max_freq);
	if (ret < 0)
		return ret;

	ret = freq_qos_tracer_add_request(&policy->constraints,
			&domain->user_min_qos_req, FREQ_QOS_MIN, domain->min_freq);
	if (ret < 0)
		return ret;

	ret = freq_qos_tracer_add_request(&policy->constraints,
			&domain->user_max_qos_req, FREQ_QOS_MAX, domain->max_freq);
	if (ret < 0)
		return ret;

	ret = sysfs_create_file(&policy->kobj, &user_min_freq.attr);
	if (ret < 0)
		return ret;

	ret = sysfs_create_file(&policy->kobj, &user_max_freq.attr);
	if (ret < 0)
		return ret;

	ret = freq_qos_tracer_add_request (&policy->constraints,
			&domain->suspend_min_qos_req, FREQ_QOS_MIN, domain->min_freq);

	if (ret < 0)
		return ret;

	ret = freq_qos_tracer_add_request(&policy->constraints,
			&domain->suspend_max_qos_req, FREQ_QOS_MAX, domain->max_freq);

	if (ret < 0)
		return ret;

	/* boost_duration = 40s - now */
	boost_duration = ktime_to_ms(ktime_sub(ktime_set(40, 0), ktime_get()));
	if (boost_duration < 0)
		return 0;

	/*
	 * Booting boost is set to smaller of max frequency of domain
	 * and pm_qos-booting value defined in device tree.
	 */
	boot_qos = domain->max_freq;
	if (!of_property_read_u32(dn, "pm_qos-booting", &val))
		boot_qos = min(boot_qos, val);

	if (!sqt_is_enable()) {
		freq_qos_update_request(&domain->min_qos_req, boot_qos);
		freq_qos_update_request(&domain->max_qos_req, boot_qos);
	} else {
		pr_info("%s: flexable_cpu_boot = %d\n", __func__, flexable_cpu_boot);

		if (flexable_cpu_boot == FLEXBOOT_ALL) {
			pr_info("All skip boot cpu[%d] max qos lock\n", domain->id);
		} else if ((flexable_cpu_boot >= FLEXBOOT_LIT) && (flexable_cpu_boot <= FLEXBOOT_BIG)) {
			if (domain->id == (flexable_cpu_boot - 1))
				pr_info("skip boot cpu[%d] max qos lock\n", domain->id);
			else
				freq_qos_update_request(&domain->max_qos_req, boot_qos);
		} else if (flexable_cpu_boot == FLEXBOOT_FLEX_ONLY) {
			freq_qos_update_request(&domain->max_qos_req, boot_qos);
		} else if (flexable_cpu_boot == FLEXBOOT_B_VECTOR) {
			if (!of_property_read_u32(dn, "pm_qos-booting", &val)) {
				if ((val >> 24) == B_VECTOR_ALL) {
					val &= 0xFFFFFF;
					boot_qos = val;

					freq_qos_update_request(&domain->min_qos_req, val);
					freq_qos_update_request(&domain->max_qos_req, val);
				} else if ((val >> 24) == B_VECTOR_MIN) {
					val &= 0xFFFFFF;
					boot_qos = val;

					freq_qos_update_request(&domain->min_qos_req, val);
				} else if ((val >> 24) == B_VECTOR_MAX) {
					val &= 0xFFFFFF;
					boot_qos = val;

					freq_qos_update_request(&domain->max_qos_req, val);
				} else
					pr_info("skip boot cpu[%d] max qos lock cause of b-vector\n", domain->id);
			}
		} else {
			freq_qos_update_request(&domain->min_qos_req, boot_qos);
			freq_qos_update_request(&domain->max_qos_req, boot_qos);
		}
	}

	domain->booting_boost = true;

	INIT_DELAYED_WORK(&domain->work, freq_qos_release_work);
	schedule_delayed_work(&domain->work, msecs_to_jiffies(boost_duration));

	pr_info("domain%d operates at %dKHz until boot_compledted\n",
			domain->id, boot_qos);

	return 0;
}

static int init_fast_switch(struct exynos_cpufreq_domain *domain,
		struct device_node *dn)
{
	domain->fast_switch = of_property_read_bool(dn, "fast-switch");
	if (!domain->fast_switch)
		return 0;

	raw_spin_lock_init(&domain->fast_switch_lock);

	return 0;
}

/* If gap of both frequency is lower than threshold(khz), lower freq is merged to higher freq */
#define FREQ_MERGE_THRESHOLD	48000
static void adjust_freq_table_with_min_max_freq(unsigned int *freq_table,
		int table_size, struct exynos_cpufreq_domain *domain)
{
	int index;

	for (index = 0; index < table_size; index++) {
		if (freq_table[index] == domain->min_freq)
			break;

		if (index && (freq_table[index] > domain->min_freq)) {
			freq_table[index - 1] = domain->min_freq;
			break;
		}
	}

	for (index = table_size - 1; index >= 0; index--) {
		if (freq_table[index] == domain->max_freq)
			break;

		if (freq_table[index] < domain->max_freq) {
			if (domain->max_freq - freq_table[index] < FREQ_MERGE_THRESHOLD) {
				freq_table[index] = domain->max_freq;
				break;
			}

			if (index <= (table_size - 2)) {
				freq_table[index + 1] = domain->max_freq;
				break;
			}
		}
	}
}

struct freq_volt {
	unsigned int freq;
	unsigned int volt;
};

static inline bool is_within_range(int freq, int min, int max)
{
	return (min <= freq) && (freq <= max);
}

static int init_domain(struct exynos_cpufreq_domain *domain, struct device_node *dn)
{
	struct freq_volt *fv_table;
	const char *buf;
	const char *dss_name;
	char temp[10];
	int dss_type;
	unsigned int freq_table[100];
	unsigned int freq, raw_table_size;
	int i, pos;
	int cpu;
	int ret;

	ret = of_property_read_string(dn, "sibling-cpus", &buf);
	if (ret)
		return ret;

	cpulist_parse(buf, &domain->cpus);
	cpumask_and(&domain->cpus, &domain->cpus, cpu_possible_mask);
	if (cpumask_weight(&domain->cpus) == 0)
		return -ENODEV;

	/* Get CAL ID */
	ret = of_property_read_u32(dn, "cal-id", &domain->cal_id);
	if (ret)
		return ret;

	/* Get DSS type */
	if (of_property_read_string(dn, "dss-name", &dss_name)) {
		sprintf(temp, "%s%d", "CPUCL", domain->id);
		dss_name = temp;
	}
	dss_type = dbg_snapshot_get_freq_idx(dss_name);
	if (dss_type == -EFAULT)
		pr_info("%s: domain%d: Cannot get dss_type by name(%s)", __func__, domain->id, dss_name);
	else
		domain->dss_type = dss_type;

	/*
	 * Set min/max frequency.
	 * If max-freq property exists in device tree, max frequency is
	 * selected to smaller one between the value defined in device
	 * tree and CAL. In case of min-freq, min frequency is selected
	 * to bigger one.
	 */
	domain->max_freq = cal_dfs_get_max_freq(domain->cal_id);
	domain->min_freq = cal_dfs_get_min_freq(domain->cal_id);

	if (!of_property_read_u32(dn, "max-freq", &freq))
		domain->max_freq = min(domain->max_freq, freq);
	if (!of_property_read_u32(dn, "min-freq", &freq))
		domain->min_freq = max(domain->min_freq, freq);

	/* Get freq-table from device tree and cut the out of range */
	raw_table_size = of_property_count_u32_elems(dn, "freq-table");
	if (of_property_read_u32_array(dn, "freq-table", freq_table, raw_table_size)) {
		pr_err("Cannnot find freq-table node in DT\n");
		return -ENODATA;
	}

	/*
	 * Min/max freq must exist in freq table. If it does not exist,
	 * the freq close to min/max freq is replaced with min/max freq.
	 * Replaced freq is as below:
	 *  - min freq : lowest freq higher than given min freq
	 *  - max freq : highest freq lower than given max freq
	 */
	adjust_freq_table_with_min_max_freq(freq_table, raw_table_size, domain);

	domain->table_size = 0;
	for (i = 0; i < raw_table_size; i++) {
		if (!is_within_range(freq_table[i], domain->min_freq, domain->max_freq)) {
			freq_table[i] = CPUFREQ_ENTRY_INVALID;
			continue;
		}

		domain->table_size++;
	}

	/*
	 * Get volt table from CAL with given freq-table
	 * cal_dfs_get_freq_volt_table() is called by filling the desired
	 * frequency in fv_table, the corresponding volt is filled.
	 */
	fv_table = kcalloc(domain->table_size, sizeof(struct freq_volt), GFP_KERNEL);
	if (!fv_table) {
		pr_err("%s: Failed to alloc fv_table\n", __func__);
		return -ENOMEM;
	}

	/*
	 * Initialize boot and resume freq.
	 * If cal returns invalid freq, set as min freq for workaround.
	 */
	domain->boot_freq = cal_dfs_get_boot_freq(domain->cal_id);
	if (!is_within_range(domain->boot_freq, domain->min_freq, domain->max_freq))
		domain->boot_freq = domain->min_freq;

	domain->resume_freq = cal_dfs_get_resume_freq(domain->cal_id);
	if (!is_within_range(domain->resume_freq, domain->min_freq, domain->max_freq))
		domain->resume_freq = domain->min_freq;

	/* Resolve freq table to boot freq */
	for (i = domain->table_size - 1; i > 0; i--) {
		if (freq_table[i] == domain->boot_freq)
			break;
		else if (freq_table[i] < domain->boot_freq) {
			pr_err("%s: ERROR: no boot freq in table(table[%d]: %d --> %d)\n",
				__func__, i, freq_table[i], domain->boot_freq);
			freq_table[i] = domain->boot_freq;
			break;
		}
	}

	pos = 0;
	for (i = 0; i < raw_table_size; i++) {
		if (freq_table[i] == CPUFREQ_ENTRY_INVALID)
			continue;
		fv_table[pos++].freq = freq_table[i];
	}

	if (cal_dfs_get_freq_volt_table(domain->cal_id,
				fv_table, domain->table_size)) {
		pr_err("%s: Failed to get fv table from CAL\n", __func__);
		kfree(fv_table);
		return -EINVAL;
	}

	/*
	 * Allocate and initialize frequency table.
	 * Last row of frequency table must be set to CPUFREQ_TABLE_END.
	 * Table size should be one larger than real table size.
	 */
	domain->freq_table = kcalloc(domain->table_size + 1,
			sizeof(struct cpufreq_frequency_table), GFP_KERNEL);
	if (!domain->freq_table) {
		kfree(fv_table);
		return -ENOMEM;
	}

	for (i = 0; i < domain->table_size; i++) {
		domain->freq_table[i].driver_data = i;
		domain->freq_table[i].frequency = fv_table[i].freq;
	}
	domain->freq_table[i].driver_data = i;
	domain->freq_table[i].frequency = CPUFREQ_TABLE_END;

	/* Resolve resume_freq */
	for (i = domain->table_size - 1; i >= 0; i--) {
		freq = domain->freq_table[i].frequency;
		if (freq == domain->resume_freq) {
			break;
		} else if (freq < domain->resume_freq) {
			pr_info("%s: no resume freq in table(table[%d] %u, resume_freq %u)\n",
				__func__, i, freq, domain->resume_freq);
			domain->resume_freq = freq;
			break;
		}
	}

	/*
	 * Add OPP table for thermal.
	 * Thermal CPU cooling is based on the OPP table.
	 */
	for (i = domain->table_size - 1; i >= 0; i--) {
		for_each_cpu_and(cpu, &domain->cpus, cpu_possible_mask)
			dev_pm_opp_add(get_cpu_device(cpu),
					fv_table[i].freq * 1000, fv_table[i].volt);
	}

	kfree(fv_table);

	domain->in_suspend = false;
	mutex_init(&domain->lock);

	/*
	 * Initialize CPUFreq DVFS Manager
	 * DVFS Manager is the optional function, it does not check return value
	 */
	init_dm(domain, dn);

	/* Register EM to device of CPU in this domain */
	cpu = cpumask_first(&domain->cpus);
	dev_pm_opp_of_register_em(get_cpu_device(cpu), &domain->cpus);

	/* Initialize fields to test fast switch */
	init_fast_switch(domain, dn);

	pr_info("Complete to initialize cpufreq-domain%d\n", domain->id);

	return 0;
}

static int exynos_cpufreq_probe(struct platform_device *pdev)
{
	struct device_node *dn;
	struct exynos_cpufreq_domain *domain;
	unsigned int domain_id = 0;
	int ret = 0;

	/*
	 * Pre-initialization.
	 * allocate and initialize cpufreq domain
	 */
	of_property_read_u32(pdev->dev.of_node, "dm-dsu-type", &dm_dsu_type);
	for_each_child_of_node(pdev->dev.of_node, dn) {
		domain = kzalloc(sizeof(struct exynos_cpufreq_domain), GFP_KERNEL);
		if (unlikely(!domain)) {
			pr_err("Failed to allocate domain%d\n", domain_id);
			return -ENOMEM;
		}

		domain->id = domain_id++;
		if (init_domain(domain, dn)) {
			pr_err("Failed to initialize cpufreq domain%d\n", domain->id);
			kfree(domain->freq_table);
			kfree(domain);
			continue;
		}

		domain->dn = dn;
		list_add_tail(&domain->list, &domains);

		print_domain_info(domain);
	}

	if (!domain_id) {
		pr_err("Failed to initialize cpufreq driver\n");
		return -ENOMEM;
	}

	cpufreq_register_notifier(&exynos_cpufreq_policy_nb, CPUFREQ_POLICY_NOTIFIER);

#if IS_ENABLED(CONFIG_EXYNOS_DVFS_MANAGER)
	exynos_dm_fast_switch_notifier_register(&exynos_cpufreq_fast_switch_nb);
#endif

	ret = cpufreq_register_driver(&exynos_driver);
	if (ret) {
		pr_err("Failed to register cpufreq driver\n");
		return ret;
	}

	/* Post-initialization */
	init_sysfs(&pdev->dev.kobj);

	cpuhp_setup_state_nocalls(CPUHP_AP_ONLINE_DYN, "exynos:cpufreq",
			exynos_cpufreq_cpu_up_callback, exynos_cpufreq_cpu_down_callback);

	register_pm_notifier(&exynos_cpufreq_pm);

#if IS_ENABLED(CONFIG_SCHED_EMS)
	emstune_register_notifier(&exynos_cpufreq_emstune_nb);
#endif
	INIT_WORK(&dm_work.work, change_dm_table_work);

	pr_info("Initialized Exynos cpufreq driver\n");

	return ret;
}

static const struct of_device_id of_exynos_cpufreq_match[] = {
	{ .compatible = "samsung,exynos-cpufreq", },
	{ },
};
MODULE_DEVICE_TABLE(of, of_exynos_cpufreq_match);

static struct platform_driver exynos_cpufreq_driver = {
	.driver = {
		.name = "exynos-cpufreq",
		.owner = THIS_MODULE,
		.of_match_table = of_exynos_cpufreq_match,
	},
	.probe = exynos_cpufreq_probe,
};

module_platform_driver(exynos_cpufreq_driver);

MODULE_SOFTDEP("pre: ems");
MODULE_DESCRIPTION("Exynos CPUFREQ");
MODULE_LICENSE("GPL");

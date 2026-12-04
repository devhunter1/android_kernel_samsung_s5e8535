// SPDX-License-Identifier: GPL-2.0+
/*
 * Module interface to map PIDs to  MPAM PARTIDs
 *
 * Copyright (C) 2021 Arm Ltd.
 */

#define DEBUG

#define pr_fmt(fmt) "MPAM_policy: " fmt

#include <linux/fs.h>
#include <linux/fs_context.h>
#include <linux/kernfs.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <linux/sysfs.h>
#include <linux/user_namespace.h>

#include <linux/cgroup.h>
#include <linux/sched.h>
#include <linux/sched/cputime.h>
#include <trace/hooks/fpsimd.h>
#include <trace/hooks/sched.h>
#include <trace/hooks/cgroup.h>
#include <soc/samsung/exynos-mpam.h>
/* FIXME: user_ddk_unsafe_headers can't set include path
 * "common/include" is already in path, so temporarily include by "../"
 */
#include "../kernel/sched/sched.h"
#include <soc/samsung/ems.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Yeonghwan Son <yhwan.son@samsung.com>");
MODULE_SOFTDEP("mpam_policy pre: exynos-mpam");


#define MPAM_PARTID_MAP_SIZE	(50)
#define MPAM_POLICY_SUPER_MAGIC 0xBADC0FFEE

static struct kobject *mpam_policy_kobj;
static unsigned int mpam_mode;

static char *mpam_path_partid_map[] = {
	"DEFAULT_PARTID",
	"/",
	"/background",
	"/camera-daemon",
	"/system-background",
	"/foreground",
	"/restricted",
	"/top-app",
	"/dexopt",
	"/audio-app"
};

/*
 * cgroup css->id -> PARTID cache
 *
 * Not sure how stable those IDs are supposed to be. If we are supposed to
 * support cgroups being deleted, we may need more hooks to cache that.
 */
static int mpam_css_partid_map[MPAM_PARTID_MAP_SIZE] = { [0 ... 49] = -1 };
/* Get the css:partid mapping */
static int mpam_map_css_partid(struct cgroup_subsys_state *css)
{
	int partid;

	if (!css)
		goto no_match;

	if (css->id >= MPAM_PARTID_MAP_SIZE)
		goto no_match;

	/*
	 * The map is stable post init so no risk of two concurrent tasks
	 * cobbling each other
	 */
	partid = READ_ONCE(mpam_css_partid_map[css->id]);
	if (partid >= 0) {
#ifdef ENABLE_MPAM_DEBUG
		trace_printk("mpam_map_css_partid: css-id=%d, partid=%d\n", css->id, partid);
#endif
		return partid;
	}
#ifdef ENABLE_MPAM_DEBUG
		trace_printk("mpam_map_css_partid: css-id=%d, invalid partid=%d\n", css->id, partid);
#endif

no_match:
	/* No match, use sensible default */
	return MPAM_PARTID_DEFAULT;
}

static void mpam_kick_task(struct task_struct *p);

static int mpam_map_task_partid_cgroup(struct task_struct *p)
{
	struct cgroup_subsys_state *css;
	int partid;

	rcu_read_lock();
	css = task_css(p, cpuset_cgrp_id);
	partid = mpam_map_css_partid(css);
	rcu_read_unlock();
	return partid;
}

/*
 * Get the task_struct:partid mapping
 * This is the place to add special logic for a task-specific (rather than
 * cgroup-wide) PARTID.
 */
static void mpam_map_task_partid(struct task_struct *p, int *partid_i, int *partid_d)
{
	if (mpam_mode == CGROUP_MODE) {
		*partid_i = *partid_d = mpam_map_task_partid_cgroup(p);
	}
	else if (mpam_mode == TID_MODE) {
		*partid_i = mpam_partid_i(p);
		*partid_d = mpam_partid_d(p);
	}
}

/*
 * Sync @p's associated PARTID with this CPU's register.
 */
static void mpam_sync_task(struct task_struct *p)
{
	int partid_i, partid_d;
	mpam_map_task_partid(p, &partid_i, &partid_d);

	mpam_write_partid(partid_i, partid_d);
}

/*
 * Same as mpam_sync_task(), with a pre-filter for the current task.
 */
static void mpam_sync_current(void *task)
{
	if (task && task != current)
		return;

	mpam_sync_task(current);
}

/*
 * Same as mpam_sync_current(), with an explicit mb for partid mapping changes.
 * Note: technically not required for arm64+GIC since we get explicit barriers
 * when raising and handling an IPI. See:
 * f86c4fbd930f ("irqchip/gic: Ensure ordering between read of INTACK and shared data")
 */
static void mpam_sync_current_mb(void *task)
{
	if (task && task != current)
		return;

	/* Pairs with smp_wmb() following mpam_cgroup_partid_map[] updates */
	smp_rmb();
	mpam_sync_task(current);
}

static bool __task_curr(struct task_struct *p)
{
	return cpu_curr(task_cpu(p)) == p;
}

static void mpam_kick_task(struct task_struct *p)
{
	/*
	 * If @p is no longer on the task_cpu(p) we see here when the smp_call
	 * actually runs, then it had a context switch, so it doesn't need the
	 * explicit update - no need to chase after it.
	 */
	if (__task_curr(p))
		smp_call_function_single(task_cpu(p), mpam_sync_current, p, 1);
}

static void mpam_hook_switch(void __always_unused *data,
			     struct task_struct *prev, struct task_struct *next)
{
	mpam_sync_task(next);
}

static void mpam_hook_attach(void __always_unused *data,
		struct cgroup_subsys *ss, struct cgroup_taskset *tset)
{
	struct cgroup_subsys_state *css;
	struct task_struct *p;

#ifdef ENABLE_MPAM_DEBUG
	trace_printk("mpam_hook_attach\n");
#endif

	if (ss->id != cpuset_cgrp_id)
		return;

	cgroup_taskset_first(tset, &css);
	cgroup_taskset_for_each(p, css, tset)
		mpam_kick_task(p);
}

/* Check if css' path matches any in mpam_path_partid_map and cache that */
static void __map_css_partid(struct cgroup_subsys_state *css, char *tmp, int pathlen)
{
	int partid;

	cgroup_path(css->cgroup, tmp, pathlen);

	for (partid = 0; partid < ARRAY_SIZE(mpam_path_partid_map); partid++) {
		if (!strcmp(mpam_path_partid_map[partid], tmp)) {
			printk("cpuset:mpam mapping path=%s (css_id=%d) to partid=%d\n", tmp, css->id, partid);
			WRITE_ONCE(mpam_css_partid_map[css->id], partid);
		}
	}
}

/* Recursive DFS */
static void __map_css_children(struct cgroup_subsys_state *css, char *tmp, int pathlen)
{
	struct cgroup_subsys_state *child;

	list_for_each_entry_rcu(child, &css->children, sibling) {
		if (!child || !child->cgroup)
			continue;

		__map_css_partid(child, tmp, pathlen);
		__map_css_children(child, tmp, pathlen);
	}
}

static int mpam_init_cgroup_partid_map(void)
{
	struct cgroup_subsys_state *css;
	struct cgroup *cgroup;
	char buf[200];
	int ret = 0;

	rcu_read_lock();
	/*
	 * cgroup_get_from_path() would be much cleaner, but that seems to be v2
	 * only. Getting current's cgroup is only a means to get a cgroup handle,
	 * use that to get to the root. Clearly doesn't work if several roots
	 * are involved.
	 */
	cgroup = task_cgroup(current, cpuset_cgrp_id);
	if (IS_ERR(cgroup)) {
		ret = PTR_ERR(cgroup);
		goto out_unlock;
	}

	cgroup = &cgroup->root->cgrp;
	if (cpuset_cgrp_id >= CGROUP_SUBSYS_COUNT)
		goto out_unlock;

	css = rcu_dereference(cgroup->subsys[cpuset_cgrp_id]);
	if (IS_ERR_OR_NULL(css)) {
		ret = -ENOENT;
		goto out_unlock;
	}

	__map_css_partid(css, buf, 50);
	__map_css_children(css, buf, 50);

out_unlock:
	rcu_read_unlock();
	return ret;
}

/*
 * Default-0 is a sensible thing, and it avoids us having to do anything
 * to setup the task_struct vendor data field that serves as partid.
 * If it becomes different than zero, we need the following after registering
 * the sched_switch hook:
 * - a for_each_process_thread() loop, to initialize existing tasks
 * - a trace_task_newtask hook, to initialize tasks that are being
 *   forked and may not be covered by the above loop
 */
static_assert(MPAM_PARTID_DEFAULT == 0);
static int mpam_policy_hooks_init(void)
{
	int ret = 0;

	ret = register_trace_android_vh_is_fpsimd_save(mpam_hook_switch, NULL);
	if (ret)
		return ret;

	ret = register_trace_android_vh_cgroup_attach(mpam_hook_attach, NULL);
	if (ret)
		return ret;

	return ret;
}

static struct notifier_block late_init_nb;

static int mpam_late_init_notifier(struct notifier_block *nb,
		unsigned long late_init, void *data)
{
	int ret = NOTIFY_DONE;

	if (late_init) {
		mpam_init_cgroup_partid_map();
	}

	return notifier_from_errno(ret);
}

static int mpam_late_init_register(void)
{
	late_init_nb.notifier_call = mpam_late_init_notifier;
	late_init_nb.next = NULL;
	late_init_nb.priority = 0;

	return mpam_late_init_notifier_register(&late_init_nb);
}

static void read_mpam_i(void *val)
{
	*(int *)val = mpam_partid_i(current);
}

static void read_mpam_d(void *val)
{
	*(int *)val = mpam_partid_d(current);
}

static ssize_t mpam_i_show(struct kobject *kobj, struct kobj_attribute *attr,
			char *buf)
{
	int cpu, partid;
	int ret = 0;

	for_each_online_cpu(cpu) {
		smp_call_function_single(cpu, read_mpam_i, &partid, 1);
		ret += snprintf(buf + ret, PAGE_SIZE - ret, "cpu%d: %d\n", cpu, partid);
	}
	return ret;
}

static ssize_t mpam_i_store(struct kobject *kobj, struct kobj_attribute *attr,
			const char *buf, size_t count)
{
	int pid, partid;
	struct task_struct *target;

	if (sscanf(buf, "%d %d", &pid, &partid) != 2)
		return -EINVAL;

	if (pid < 0 || partid < 0 || partid >= mpam_get_partid_count(NULL))
		return -EINVAL;

	target = get_pid_task(find_vpid(pid), PIDTYPE_PID);
	if (!target)
		return -ENOENT;

	mpam_partid_i(target) = partid;

	put_task_struct(target);

	return count;
}

static ssize_t mpam_d_show(struct kobject *kobj, struct kobj_attribute *attr,
			char *buf)
{
	int cpu, partid;
	int ret = 0;

	for_each_online_cpu(cpu) {
		smp_call_function_single(cpu, read_mpam_d, &partid, 1);
		ret += snprintf(buf + ret, PAGE_SIZE - ret, "cpu%d: %d\n", cpu, partid);
	}
	return ret;
}

static ssize_t mpam_d_store(struct kobject *kobj, struct kobj_attribute *attr,
			const char *buf, size_t count)
{
	int pid, partid;
	struct task_struct *target;

	if (sscanf(buf, "%d %d", &pid, &partid) != 2)
		return -EINVAL;

	if (pid < 0 || partid < 0 || partid >= mpam_get_partid_count(NULL))
		return -EINVAL;

	target = get_pid_task(find_vpid(pid), PIDTYPE_PID);
	if (!target)
		return -ENOENT;

	mpam_partid_d(target) = partid;

	put_task_struct(target);

	return count;
}

static ssize_t mode_show(struct kobject *kobj, struct kobj_attribute *attr,
			char *buf)
{
	return snprintf(buf, PAGE_SIZE, "%u", mpam_mode);
}

static ssize_t mode_store(struct kobject *kobj, struct kobj_attribute *attr,
			const char *buf, size_t count)
{
	unsigned int mode;

	if (sscanf(buf, "%u", &mode) != 1)
		return -EINVAL;
	if (mode >= NUM_OF_MODE)
		return -EINVAL;

	mpam_mode = mode;
	mpam_set_mode(mode);
	return count;
}

static struct kobj_attribute mpam_i_attr =
	__ATTR(mpam_i, 0644, mpam_i_show, mpam_i_store);

static struct kobj_attribute mpam_d_attr =
	__ATTR(mpam_d, 0644, mpam_d_show, mpam_d_store);

static struct kobj_attribute mode_attr =
	__ATTR(mode, 0644, mode_show, mode_store);

static struct attribute *mpam_policy_ctrl_attrs[] = {
	&mpam_i_attr.attr,
	&mpam_d_attr.attr,
	&mode_attr.attr,
	NULL,
};

static struct attribute_group mpam_policy_ctrl_group = {
	.attrs = mpam_policy_ctrl_attrs,
};

static int mpam_init_sysfs(void)
{
	mpam_policy_kobj = kobject_create_and_add("mpam_policy", kernel_kobj);
	if (!mpam_policy_kobj)
		return -ENOMEM;
	if (sysfs_create_group(mpam_policy_kobj, &mpam_policy_ctrl_group))
		return -ENOMEM;

	return 0;
}

static int __init mpam_policy_init(void)
{
	int ret;

	mpam_policy_hooks_init();

	/*
	 * Ensure the partid map update is visible before kicking the CPUs.
	 * Pairs with smp_rmb() in mpam_sync_current_mb().
	 */
	smp_wmb();
	/*
	 * Hooks are registered, kick every CPU to force sync currently running
	 * tasks.
	 */
	smp_call_function(mpam_sync_current_mb, NULL, 1);

	ret = mpam_late_init_register();
	if (ret)
		return ret;

	mpam_init_cgroup_partid_map();

	ret = mpam_init_sysfs();

	return ret;
}

module_init(mpam_policy_init);

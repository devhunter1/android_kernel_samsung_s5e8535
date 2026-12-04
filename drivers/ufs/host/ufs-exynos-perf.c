/*
 * IO performance mode with UFS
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
#include <linux/of.h>
#include "ufs-exynos-perf.h"

#include <scsi/scsi_cmnd.h>

#define CREATE_TRACE_POINTS
#include <linux/pm_qos.h>
#include <linux/suspend.h>
#include <trace/events/ufs_exynos_perf.h>

static DEFINE_PER_CPU(u64, transferred_bytes);
static unsigned int interval_ms = 1;
static unsigned int interval_bytes = 512 * 1024;
#define MB(x) ((x) / 1024 / 1024)

/*
 * Convert throughput to level. Level is defined as below:
 * 0: 0   - "< 100" MB/s
 * 1: 100 - "< 200" MB/s
 * 2: 200 - "< 400" MB/s
 * 3: 400 - "< 800" MB/s
 * ...so on
 */

static int tp2level(int tput)
{
	if (tput < 100)
		return 0;
	return (int) ilog2(tput / 100) + 1;
}

static u64 get_transferred_bytes(void)
{
	u64 bytes = 0;
	int cpu;

	for_each_possible_cpu(cpu)
		bytes += per_cpu(transferred_bytes, cpu);

	return bytes;
}

static void update_traffic(struct work_struct *work)
{
	struct ufs_perf *perf = container_of(work, struct ufs_perf, update_work);
	unsigned int old_time = perf->timestamp;
	u64 old_transferred = perf->transferred_bytes;
	unsigned int duration_ms;
	u64 amount;
	int tput;
	int index;

	perf->transferred_bytes = get_transferred_bytes();
	perf->timestamp = jiffies_to_msecs(jiffies);

	duration_ms = perf->timestamp - old_time;
	amount = perf->transferred_bytes - old_transferred;
	tput = MB(amount) * 1000 / duration_ms;
	perf->tput = tput;
	perf->level = tp2level(tput);

	for (index = 0; index < UPDATE_MAX; index++) {
		if (!(BIT(index) & perf->stat_bits))
			continue;
		perf->update[index](perf);
	}

	trace_ufs_perf_level("perf->level", perf->level, perf->tput);
}

void ufs_perf_compl_update(void *data, struct ufshcd_lrb *lrbp)
{
	struct ufs_perf *perf = (struct ufs_perf *)data;
	struct scsi_cmnd *scmd = lrbp->cmd;
	unsigned long len = 0;
	unsigned int duration_ms;
	u64 amount;

	if (scmd) {
		switch (scmd->cmnd[0]) {
		case READ_10:
		case WRITE_10:
			len = be32_to_cpu(lrbp->ucd_req_ptr->sc.exp_data_transfer_len);
			break;

		default:
			len = scsi_cmd_to_rq(scmd)->__data_len;
		}
	}

	if (len >= SZ_256K && perf->seq_count > 0)
		perf->seq_count--;

	if (len == SZ_4K && perf->rnd_count > 0)
		perf->rnd_count--;

	duration_ms = jiffies_to_msecs(jiffies) - perf->timestamp;
	amount = get_transferred_bytes() - perf->transferred_bytes;

	if ((duration_ms >= interval_ms) && (amount >= interval_bytes))
		schedule_work(&perf->update_work);
}

/* EXTERNAL FUNCTIONS */
void ufs_perf_update(void *data, u32 chunk_size, struct ufshcd_lrb *lrbp,
		ufs_perf_op op)
{
	struct ufs_perf *perf = (struct ufs_perf *)data;
	struct scsi_cmnd *scmd = lrbp->cmd;
	ktime_t time = ktime_get();
	unsigned long len;
	unsigned int duration_ms;
	u64 amount;

	if (perf->perf_suspend == PERF_SUSPEND_PREPARE)
		return;

	switch(op) {
	case UFS_PERF_OP_R:
	case UFS_PERF_OP_W:
		len = be32_to_cpu(lrbp->ucd_req_ptr->sc.exp_data_transfer_len);
		break;

	default:
		len = scsi_cmd_to_rq(scmd)->__data_len;
		return;
	}

	if (len >= SZ_256K)
		perf->seq_count++;

	if (len == SZ_4K)
		perf->rnd_count++;

	this_cpu_add(transferred_bytes, len);

	duration_ms = jiffies_to_msecs(jiffies) - perf->timestamp;
	amount = get_transferred_bytes() - perf->transferred_bytes;

	if ((duration_ms >= interval_ms) && (amount >= interval_bytes))
		schedule_work(&perf->update_work);

	trace_ufs_perf("update", op, perf->seq_count,
			ktime_to_us(ktime_sub(ktime_get(), time)), len, perf->level);
}

void ufs_perf_reset(void *data)
{
	struct ufs_perf *perf = (struct ufs_perf *)data;
	int index;

	perf->seq_count = 0;
	perf->rnd_count = 0;

	for (index = 0; index < UPDATE_MAX; index++) {
		if (!(BIT(index) & perf->stat_bits))
			continue;
		perf->update[index](perf);
	}
}

void ufs_perf_resume(void *data)
{
	struct ufs_perf *perf = (struct ufs_perf *)data;

	perf->seq_count = 0;
	perf->rnd_count = 0;
}

static int exynos_ufs_perf_pm_notifier(struct notifier_block *nb,
		unsigned long pm_event, void *v)
{
	struct ufs_perf *perf = container_of(nb, struct ufs_perf, pm_nb);

	switch (pm_event) {
	case PM_SUSPEND_PREPARE:
		pr_info("%s: suspend prepare\n", __func__);
		perf->perf_suspend = PERF_SUSPEND_PREPARE;
		break;
	case PM_POST_SUSPEND:
		pr_info("%s: post suspend\n", __func__);
		perf->perf_suspend = PERF_NORMAL;
		break;
	}

	return NOTIFY_OK;
}

struct ufs_perf_sysfs_attr {
	struct attribute attr;
	ssize_t (*show)(struct ufs_perf *perf, char *buf);
	int (*store)(struct ufs_perf *perf, const char *buf);
};

void ufs_perf_evt_hist(struct ufs_perf *perf, int boost)
{
	struct ufs_perf_event_hist *e;

	e = &perf->event;
	e->val[e->pos].level = perf->level;
	e->val[e->pos].tput = perf->tput;
	e->val[e->pos].seq_count = perf->seq_count;
	e->val[e->pos].rnd_count = perf->rnd_count;
	e->boost[e->pos] = boost;
	e->tstamp[e->pos] = local_clock();
	e->cnt += 1;
	e->pos = (e->pos + 1) % PERF_EVENT_HIST_LENGTH;
}

static ssize_t ufs_perf_sysfs_show_state(struct ufs_perf *perf, char *buf)
{
	return snprintf(buf, PAGE_SIZE, "level: %d, tp: %d, sc: %llu, rc: %llu\n",
			perf->level, perf->tput, perf->seq_count, perf->rnd_count);
}

static struct ufs_perf_sysfs_attr ufs_perf_state = {
	.attr = { .name = "state", .mode = 0666 },
	.show = ufs_perf_sysfs_show_state,
};

static ssize_t ufs_perf_sysfs_show_hist(struct ufs_perf *perf, char *buf)
{
	int i, ret = 0;
	bool found = false;
	const struct ufs_perf_event_hist *e;

	e = &perf->event;
	for (i = 0; i < PERF_EVENT_HIST_LENGTH; i++) {
		int p = (i + e->pos) % PERF_EVENT_HIST_LENGTH;

		if (e->tstamp[p] == 0)
			continue;

		ret = pr_info("perf[%d] = en: %d, l: %d, tp: %d, sc: %llu, rc: %llu at %lld us\n",
				p, e->boost[p], e->val[p].level, e->val[p].tput,
				e->val[p].seq_count, e->val[p].rnd_count,
				div_u64(e->tstamp[p], 1000));

		found = true;
	}

	if (!found)
		return snprintf(buf, PAGE_SIZE, "No record of hist\n");

	return snprintf(buf, PAGE_SIZE, "Check kernel log\n");
}

static struct ufs_perf_sysfs_attr ufs_perf_hist = {
	.attr = { .name = "hist", .mode = 0666 },
	.show = ufs_perf_sysfs_show_hist,
};

static ssize_t ufs_perf_sysfs_show_devfreq(struct ufs_perf *perf, char *buf)
{
	struct ufs_perf_devfreq *devfreq = &perf->devfreq;

	if (!devfreq)
		return -EINVAL;

	return snprintf(buf, PAGE_SIZE, "qd_max: %d, seq_level: %d, rnd_level: %d\n",
			devfreq->qd_max, devfreq->seq_level, devfreq->rnd_level);

}

static int ufs_perf_sysfs_store_devfreq(struct ufs_perf *perf, const char *buf)
{
	struct ufs_perf_devfreq *devfreq = &perf->devfreq;
	int qd_max, seq_lvl, rnd_lvl;
	int ret;

	if (!devfreq)
		return -EINVAL;

	ret = sscanf(buf, "%d %d %d", &qd_max, &seq_lvl, &rnd_lvl);
	if (!ret)
		return -EINVAL;

	devfreq->qd_max = qd_max;
	devfreq->seq_level = seq_lvl;
	devfreq->rnd_level = rnd_lvl;

	return 0;
}

static struct ufs_perf_sysfs_attr ufs_perf_devfreq = {
	.attr = { .name = "devfreq", .mode = 0666 },
	.show = ufs_perf_sysfs_show_devfreq,
	.store = ufs_perf_sysfs_store_devfreq,
};

static ssize_t ufs_perf_sysfs_show_gearscale(struct ufs_perf *perf, char *buf)
{
	struct ufs_perf_gearscale *gear = &perf->gearscale;

	if (!gear)
		return -EINVAL;

	return snprintf(buf, PAGE_SIZE, "tp_lvl: %d, min_gear: %d\n",
			gear->tp_level, gear->min_gear);

}

static int ufs_perf_sysfs_store_gearscale(struct ufs_perf *perf, const char *buf)
{
	struct ufs_perf_gearscale *gear = &perf->gearscale;
	int tp_lvl, min_gear;
	int ret;

	if (!gear)
		return -EINVAL;

	ret = sscanf(buf, "%d %d", &tp_lvl, &min_gear);
	if (!ret)
		return -EINVAL;

	gear->tp_level = tp_lvl;
	gear->min_gear = min_gear;

	return 0;
}

static struct ufs_perf_sysfs_attr ufs_perf_gearscale = {
	.attr = { .name = "gearscale", .mode = 0666 },
	.show = ufs_perf_sysfs_show_gearscale,
	.store = ufs_perf_sysfs_store_gearscale,
};

const static struct attribute *ufs_perf_sysfs_attrs[] = {
	&ufs_perf_state.attr,
	&ufs_perf_hist.attr,
	&ufs_perf_devfreq.attr,
	&ufs_perf_gearscale.attr,
	NULL,
};

static ssize_t ufs_perf_sysfs_show(struct kobject *kobj,
				     struct attribute *attr, char *buf)
{
	struct ufs_perf *perf = container_of(kobj,
			struct ufs_perf, sysfs_kobj);
	struct ufs_perf_sysfs_attr *param = container_of(attr,
			struct ufs_perf_sysfs_attr, attr);

	if (!param->show) {
		pr_err("%s: Fail to show thanks to no existence of show\n", __func__);
		return 0;
	}

	return param->show(perf, buf);
}

static ssize_t ufs_perf_sysfs_store(struct kobject *kobj,
				      struct attribute *attr,
				      const char *buf, size_t length)
{
	struct ufs_perf *perf = container_of(kobj,
			struct ufs_perf, sysfs_kobj);
	struct ufs_perf_sysfs_attr *param = container_of(attr,
			struct ufs_perf_sysfs_attr, attr);
	int ret = 0;

	if (!param->store)
		return length;

	ret = param->store(perf, buf);
	return (ret == 0) ? length : (ssize_t)ret;
}

static const struct sysfs_ops ufs_perf_sysfs_ops = {
	.show	= ufs_perf_sysfs_show,
	.store	= ufs_perf_sysfs_store,
};

static struct kobj_type ufs_perf_ktype = {
	.sysfs_ops	= &ufs_perf_sysfs_ops,
	.release	= NULL,
};

static void ufs_perf_sysfs_exit(struct ufs_perf *perf)
{
	kobject_put(&perf->sysfs_kobj);
}

static int ufs_perf_sysfs_init(struct ufs_perf *perf)
{
	int ret;

	/* create a path of /sys/kernel/ufs_x */
	kobject_init(&perf->sysfs_kobj, &ufs_perf_ktype);
	ret = kobject_add(&perf->sysfs_kobj, kernel_kobj, "ufs_perf");
	if (ret) {
		pr_err("%s: Fail to register sysfs directory: %d\n",
				__func__, ret);
		goto fail_kobj;
	}

	/* create attributes */
	ret = sysfs_create_files(&perf->sysfs_kobj, ufs_perf_sysfs_attrs);
	if (ret) {
		pr_err("%s: Fail to create sysfs files: %d\n",
				__func__, ret);
		goto fail_kobj;
	}

fail_kobj:

	return ret;
}

bool ufs_perf_init(void **data, struct ufs_hba *hba)
{
	struct device *dev = hba->dev;
	struct device_node *np = dev->of_node;
	struct ufs_perf *perf;
	bool ret = false;

	/* perf and perf->handler is used to check using performance mode */
	*data = devm_kzalloc(hba->dev, sizeof(struct ufs_perf), GFP_KERNEL);
	if (*data == NULL)
		goto out;

	perf = (struct ufs_perf *)(*data);

	spin_lock_init(&perf->lock_handle);

	perf->hba = hba;

	perf->gear_scale_sup = 0;
	perf->exynos_gear_scale = 0;
	if (of_find_property(np, "samsung,ufs-gear-scale", NULL)) {
		dev_info(dev, "%s: enable ufs-gear-scale\n", __func__);
		perf->gear_scale_sup = 1;
		perf->exynos_gear_scale = 1;
	}

	perf->pm_nb.notifier_call = exynos_ufs_perf_pm_notifier;
	register_pm_notifier(&perf->pm_nb);

	/* initial values, TODO: */
	perf->stat_bits = __UPDATE_DEVFREQ;

	/* register updates and ctrls */
	ufs_perf_init_devfreq(perf);

	if (perf->gear_scale_sup) {
		perf->stat_bits |= __UPDATE_GEAR;
		ufs_gear_scale_init(perf);
	}

	ufs_perf_sysfs_init(perf);

	perf->perf_suspend = PERF_NORMAL;
	ret = true;

	perf->transferred_bytes = 0;
	perf->level = 0;
	perf->timestamp = jiffies_to_msecs(jiffies);
	INIT_WORK(&perf->update_work, update_traffic);

	perf->seq_flag = 0;
	perf->rnd_flag = 0;

out:
	return ret;
}

void ufs_perf_exit(void *data)
{
	struct ufs_perf *perf = (struct ufs_perf *)data;

	ufs_perf_exit_devfreq(perf);

	if (perf->gear_scale_sup)
		ufs_gear_scale_exit(perf);

	ufs_perf_sysfs_exit(perf);
	unregister_pm_notifier(&perf->pm_nb);
}

MODULE_AUTHOR("Kiwoong Kim <kwmad.kim@samsung.com>");
MODULE_DESCRIPTION("Exynos UFS performance booster");
MODULE_LICENSE("GPL");
MODULE_VERSION("0.1");

// SPDX-License-Identifier: GPL-2.0-only
/*
 * Gear scale with UFS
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
#include <linux/devfreq.h>
#include "ufs-exynos.h"
#include "ufs-exynos-perf.h"
#include "ufs-vs-regs.h"
#include <soc/samsung/exynos-cpupm.h>
#include <linux/reboot.h>

#include <trace/events/ufs_exynos_perf.h>
#include <ufs/ufs_exynos_boost.h>

struct ufs_perf_gearscale *_gear;

void exynos_get_devfreq_noti(struct work_struct *work)
{
	struct ufs_perf_gearscale *gear = container_of(to_delayed_work(work),
				struct ufs_perf_gearscale, devfreq_work);
	struct ufs_perf *perf = container_of(gear, struct ufs_perf, gearscale);
	struct ufs_hba *hba = perf->hba;
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct devfreq *devfreq;

	devfreq = devfreq_get_devfreq_by_phandle(ufs->dev, "devfreq", 0);

	if (IS_ERR(devfreq)) {
		schedule_delayed_work(&gear->devfreq_work,
				msecs_to_jiffies(10000));
	} else {
		gear->exynos_stat = UFS_EXYNOS_PERF_OPERATIONAL;
		dev_info(ufs->dev, "%s: success get phandle!!\n", __func__);
	}
}

static int exynos_ufs_reboot_handler(struct notifier_block *nb,	unsigned long l,
				void *p)
{
	struct ufs_perf_gearscale *gear = container_of(nb,
				struct ufs_perf_gearscale, reboot_nb);

	gear->exynos_stat = UFS_EXYNOS_SHUTDOWN;
	return 0;
}

static void __set_power_mode(struct ufs_hba *hba, struct uic_pwr_mode *pmd)
{
	/* info gear update */
	hba->pwr_info.gear_rx = pmd->gear;
	hba->pwr_info.gear_tx = pmd->gear;
	hba->pwr_info.lane_rx = pmd->lane;
	hba->pwr_info.lane_tx = pmd->lane;
	hba->pwr_info.pwr_rx = FAST_MODE;
	hba->pwr_info.pwr_tx = FAST_MODE;
	hba->pwr_info.hs_rate = PA_HS_MODE_B;
}

static int exynos_change_power_mode(struct ufs_hba *hba, struct uic_pwr_mode *pmd)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct ufs_vs_handle *handle = &ufs->handle;
	int ret = 0;

	/* Unipro Attribute set */
	unipro_writel(handle, pmd->gear, UNIP_PA_RXGEAR); /* PA_RxGear */
	unipro_writel(handle, pmd->gear, UNIP_PA_TXGEAR); /* PA_TxGear */
	unipro_writel(handle, pmd->lane, UNIP_PA_ACTIVERXDATALENS); /* PA_ActiveRxDataLanes */
	unipro_writel(handle, pmd->lane, UNIP_PA_ACTIVETXDATALENS); /* PA_ActiveTxDataLanes */
	unipro_writel(handle, 1, UNIP_PA_RXTERMINATION); /* PA_RxTermination */
	unipro_writel(handle, 1, UNIP_PA_TXTERMINATION); /* PA_TxTermination */
	unipro_writel(handle, pmd->hs_series, UNIP_PA_HSSERIES); /* PA_HSSeries */

	ret = ufshcd_uic_change_pwr_mode(hba,
			(TX_PWRMODE(FAST_MODE) | RX_PWRMODE(FAST_MODE)));
	if (ret)
		dev_err(hba->dev, "%s: failed to change pwr_mode ret %d\n",
				__func__, ret);

	return ret;
}

int ufs_gear_change(struct ufs_hba *hba, bool en)
{
	struct exynos_ufs *ufs = to_exynos_ufs(hba);
	struct uic_pwr_mode *pmd = &ufs->hci_pmd_parm;
	struct uic_pwr_mode *act_pmd = &ufs->device_pmd_parm;
	struct ufs_perf *perf = ufs->perf;
	struct ufs_perf_gearscale *gear = &perf->gearscale;
	unsigned long flags;
	int prev, ret = 0;

	if (perf->perf_suspend == PERF_SUSPEND_PREPARE)
		return -EBUSY;

	prev = act_pmd->gear;

	/* update gear-scale minlock */
	exynos_pm_qos_update_request(&gear->pm_qos_int,
			ufs->pm_qos_int_value[pmd->gear]);

	act_pmd->gear = en ? pmd->gear : gear->min_gear;
	if (prev == act_pmd->gear) {
		/* release gear-scale minlock */
		exynos_pm_qos_update_request(&gear->pm_qos_int, 0);

		return ret;
	}

	pr_info("%s: prev: %u, target gear = %u\n", __func__, prev,
			(u32)act_pmd->gear);

	/* pre pmc */
	ufs->cal_param.pmd = act_pmd;

	ret = ufs_call_cal(ufs, ufs_cal_pre_pmc);
	if (ret) {
		dev_info(ufs->dev, "cal pre pmc fail\n");
		goto out;
	}

	/* gear change */
	ret = exynos_change_power_mode(hba, act_pmd);
	if (ret) {
		dev_info(ufs->dev, "pmc set fail\n");
		goto out;
	}

	/* post pmc */
	ret = ufs_call_cal(ufs, ufs_cal_post_pmc);
	if (ret) {
		dev_info(ufs->dev, "cal post pmc fail\n");
		goto out;
	}

	/*
	 * Except with reset recovery, hba->pwr_info is virtually decided here.
	 */
	__set_power_mode(hba, act_pmd);

	dev_info(ufs->dev, "ufs power mode change: m(%d)g(%d)l(%d)hs-series(%d)\n",
			(act_pmd->mode & 0xF), act_pmd->gear, act_pmd->lane,
			act_pmd->hs_series);

	trace_ufs_perf_gear("gear change", prev, act_pmd->gear);

	if (act_pmd->gear > gear->min_gear)
		exynos_pm_qos_update_request(&ufs->pm_qos_int,
				ufs->pm_qos_int_value[pmd->gear]);
	else
		exynos_pm_qos_update_request(&ufs->pm_qos_int, 0);

out:
	/* release gear-scale minlock */
	exynos_pm_qos_update_request(&gear->pm_qos_int, 0);

	if (ret) {
		spin_lock_irqsave(&perf->lock_handle, flags);
		gear->traffic = (prev > gear->min_gear) ? TRAFFIC_HIGH : TRAFFIC_LOW;
		spin_unlock_irqrestore(&perf->lock_handle, flags);

		act_pmd->gear = prev;
	}
	return ret;
}

static void ufs_g_scale_handler(struct work_struct *work)
{
	struct ufs_perf_gearscale *gear = container_of(to_delayed_work(work),
			struct ufs_perf_gearscale, gear_work);
	struct ufs_perf *perf = container_of(gear, struct ufs_perf, gearscale);
	struct ufs_hba *hba = perf->hba;
	unsigned long flags;
	int ret = 0;

	spin_lock_irqsave(hba->host->host_lock, flags);
	if (hba->ufshcd_state != UFSHCD_STATE_OPERATIONAL) {
		spin_unlock_irqrestore(hba->host->host_lock, flags);
		goto out;
	}
	spin_unlock_irqrestore(hba->host->host_lock, flags);

	if (gear->exynos_stat != UFS_EXYNOS_PERF_OPERATIONAL)
		goto out;

	if (hba->pm_op_in_progress || (hba->eh_flags & 1))
		goto out;

	if (!ufshcd_is_link_active(hba) || !ufshcd_is_ufs_dev_active(hba))
		goto out;

	ret = ufs_gear_change(hba, gear->g_scale_en);
	if (ret) {
		pr_err("gear change fail\n");
		spin_lock_irqsave(&gear->hs_lock, flags);
		gear->g_scale_en = gear->g_scale_en ? 0 : 1;
		spin_unlock_irqrestore(&gear->hs_lock, flags);
	}

	return;
out:
	gear->traffic = TRAFFIC_NONE;
}

static void update_gearscale(struct ufs_perf *perf)
{
	struct ufs_perf_gearscale *gear = &perf->gearscale;
	unsigned long flags;
	u8 traffic;

	spin_lock_irqsave(&gear->hs_lock, flags);

	if(perf->level >= gear->tp_level)
		traffic = TRAFFIC_HIGH;
	else
		traffic = TRAFFIC_LOW;

	if (gear->traffic != traffic) {
		gear->traffic = traffic;
		gear->g_scale_en = (traffic == TRAFFIC_HIGH) ? 1 : 0;

		if (traffic == TRAFFIC_HIGH)
			mod_delayed_work(gear->scale_wq, &gear->gear_work, 0);
		else
			mod_delayed_work(gear->scale_wq, &gear->gear_work, jiffies_to_msecs(500));
	}

	spin_unlock_irqrestore(&gear->hs_lock, flags);
}

int ufs_gear_scale_update(struct ufs_perf *perf)
{
	struct ufs_perf_gearscale *gear = &perf->gearscale;
	int ret = 0;

	if (perf->exynos_gear_scale) {
		perf->stat_bits |= __UPDATE_GEAR;
		gear->exynos_stat = UFS_EXYNOS_PERF_OPERATIONAL;
		gear->traffic = TRAFFIC_NONE;
	} else {
		perf->stat_bits &= ~__UPDATE_GEAR;
		gear->exynos_stat = UFS_EXYNOS_PERF_DISABLED;

		cancel_delayed_work_sync(&gear->gear_work);
		ret = ufs_gear_change(perf->hba, true);
		if (ret) {
			pr_err("%s: ufs_gear_change failed: ret = %d\n",
					__func__, ret);

			perf->exynos_gear_scale = 1;
		}
	}

	return ret;
}

void __ufs_perf_add_boost_mode_request(char *func, unsigned int line,
						struct ufs_boost_request *rq)
{
	struct ufs_perf_gearscale *gear = _gear;
	struct ufs_perf *perf = container_of(gear, struct ufs_perf, gearscale);

	if (!gear)
		return;

	if (!perf || !perf->gear_scale_sup) {
		pr_info("Gear scale not supported\n");
		return;
	}

	if (!rq)
		return;

	pr_info("%s: Add boost mode request\n", __func__);
	INIT_LIST_HEAD(&rq->list);
	rq->func = func;
	rq->line = line;
}
EXPORT_SYMBOL_GPL(__ufs_perf_add_boost_mode_request);

int ufs_perf_request_boost_mode(struct ufs_boost_request *rq,
						enum ufs_perf_request_mode mode)
{
	struct ufs_perf_gearscale *gear = _gear;
	struct ufs_perf *perf = container_of(gear, struct ufs_perf, gearscale);
	struct ufs_boost_request *iter, *tmp = NULL;
	struct exynos_ufs *ufs;
	struct uic_pwr_mode *act_pmd;
	u8 prev;
	int ret = 0;

	if (!gear) {
		ret = -ENOMEM;
		goto out;
	}

	if (!perf || !rq) {
		ret = -ENOMEM;
		goto out;
	}

	if (!perf->gear_scale_sup)
		goto out;

	ufs = to_exynos_ufs(perf->hba);
	act_pmd = &ufs->device_pmd_parm;
	prev = perf->exynos_gear_scale;

	switch (mode) {
	case REQUEST_NORMAL:
		/* Check the request is in the list or not */
		spin_lock(&gear->hs_lock);
		list_for_each_entry(iter, &gear->hs_list, list) {
			if (!strcmp(iter->func, rq->func) &&
					(iter->line == rq->line)) {
				tmp = iter;
				break;
			}
		}

		if (tmp) {
			/* remove the request from the hs_list */
			list_del(&tmp->list);
			tmp->e_time = ktime_to_ms(ktime_get());
			spin_unlock(&gear->hs_lock);

			/* Check whether hs_list is empty or not */
			if (list_empty(&gear->hs_list))
				perf->exynos_gear_scale = 1;
		} else {
			spin_unlock(&gear->hs_lock);
			goto out;
		}
		break;

	case REQUEST_BOOST:
		/* Check the request is already in the list or not */
		spin_lock(&gear->hs_lock);
		list_for_each_entry(iter, &gear->hs_list, list) {
			if (!strcmp(iter->func, rq->func) &&
					(iter->line == rq->line)) {
				spin_unlock(&gear->hs_lock);
				goto out;
			}
		}

		/* queue the request into the hs_list */
		rq->s_time = ktime_to_ms(ktime_get());
		list_add(&rq->list, &gear->hs_list);
		spin_unlock(&gear->hs_lock);

		/* If gear scale was enabled, disable gear scale */
		if (perf->exynos_gear_scale)
			perf->exynos_gear_scale = 0;
		break;

	default:
		ret = -EINVAL;
		break;
	}

	pr_info("%s: prev ufs gear: %d\n", __func__, (u32)act_pmd->gear);
	if (prev != perf->exynos_gear_scale) {
		pr_info("ufs: gear scale %s by boost request from %s\n",
			(perf->exynos_gear_scale) ? "enabled" : "disabled" ,
			rq->func);
		ufs_gear_scale_update(perf);
	}

out:
	return ret;
}
EXPORT_SYMBOL_GPL(ufs_perf_request_boost_mode);

static void boost_timeout(struct timer_list *t)
{
	struct ufs_perf_gearscale *gear = from_timer(gear, t, boost_timer);

	if (gear->active_cnt) {
		pr_info("%s: timeout! disable boost_mode!\n", __func__);
		ufs_perf_request_boost_mode(&gear->gear_scale_rq, REQUEST_NORMAL);
		gear->active_cnt = 0;
	}
}

void ufs_gear_scale_exit(struct ufs_perf *perf)
{
	struct ufs_perf_gearscale *gear = &perf->gearscale;

	cancel_delayed_work_sync(&gear->gear_work);
	destroy_workqueue(gear->scale_wq);

	exynos_pm_qos_remove_request(&gear->pm_qos_int);
}

void ufs_gear_scale_init(struct ufs_perf *perf)
{
	struct ufs_perf_gearscale *gear = &perf->gearscale;

	/* register callbacks */
	perf->update[UPDATE_GEAR] = update_gearscale;

	/* default thresholds for stats */
	gear->tp_level = 4;
	gear->min_gear = 3;
	gear->traffic = TRAFFIC_HIGH;
	gear->exynos_stat = UFS_EXYNOS_BOOT;

	gear->reboot_nb.notifier_call = exynos_ufs_reboot_handler;
	register_reboot_notifier(&gear->reboot_nb);

	gear->scale_wq = alloc_workqueue("scale_wq", WQ_HIGHPRI | WQ_UNBOUND, 0);
	if (!gear->scale_wq)
		pr_err("%s: failed to create scale workqueue\n", __func__);

	INIT_DELAYED_WORK(&gear->gear_work, ufs_g_scale_handler);
	INIT_DELAYED_WORK(&gear->devfreq_work, exynos_get_devfreq_noti);
	schedule_delayed_work(&gear->devfreq_work, msecs_to_jiffies(10000));

	/* boost mode request support */
	_gear = &perf->gearscale;
	INIT_LIST_HEAD(&gear->hs_list);
	spin_lock_init(&gear->hs_lock);
	ufs_perf_add_boost_mode_request(&gear->gear_scale_rq);
	gear->active_cnt = 0;

	timer_setup(&gear->boost_timer, boost_timeout, 0);
	exynos_pm_qos_add_request(&gear->pm_qos_int,
				PM_QOS_DEVICE_THROUGHPUT, 0);
}

MODULE_DESCRIPTION("Exynos UFS gear scale");
MODULE_AUTHOR("Hoyoung Seo <hy50.seo@samsung.com>");
MODULE_LICENSE("GPL");
MODULE_VERSION("0.1");

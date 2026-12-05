// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung EXYNOS CAMERA PostProcessing vps driver
 *
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-vps-dvfs.h"
#include "pablo-vps-debug.h"

#ifdef CONFIG_PM_DEVFREQ
static struct vps_pm_qos_request vps_exynos_pm_qos[VPS_DVFS_END];

static struct vps_pm_qos_ops default_pm_qos_ops = {
#if IS_ENABLED(CONFIG_EXYNOS_PM_QOS)
	.add_request = vps_pm_qos_add_request,
	.update_request = vps_pm_qos_update_request,
	.remove_request = vps_pm_qos_remove_request,
	.request_active = vps_pm_qos_request_active,
#endif
};

static int vps_parse_dvfs_data(struct vps_dvfs_ctrl *dvfs_ctrl, struct device_node *np)
{
	int i, scn_id;
	int ret = 0;
	char *pprop;
	u32 dvfs_t;
	u32 level[VPS_DVFS_END];

	pprop = __getname();
	if (unlikely(!pprop))
		return -ENOMEM;

	dvfs_ctrl->dvfs_info.dvfs_data =
		kvzalloc(sizeof(u32) * VPS_DVFS_END * VPS_DVFS_SN_END, GFP_KERNEL);
	if (ZERO_OR_NULL_PTR(dvfs_ctrl->dvfs_info.dvfs_data)) {
		ret = -ENOMEM;
		goto err_alloc;
	}

	dvfs_ctrl->dvfs_info.scenario_count = VPS_DVFS_SN_END;

	for (i = 0; i < VPS_DVFS_SN_END; i++) {
		snprintf(pprop, PATH_MAX, "%s", vps_dvfs_dt_arr[i].parse_scenario_nm);
		scn_id = vps_dvfs_dt_arr[i].scenario_id;
		of_property_read_u32_array(np, pprop, level, VPS_DVFS_END);

		for (dvfs_t = 0; dvfs_t < VPS_DVFS_END; dvfs_t++) {
			if (!dvfs_ctrl->dvfs_info.qos_name[dvfs_t])
				continue;
			dvfs_ctrl->dvfs_info.dvfs_data[scn_id][dvfs_t] = level[dvfs_t];
		}
	}
	__putname(pprop);

#if VPS_DBG_DVFS_DT
	for (i = 0; i < VPS_DVFS_SN_END; i++) {
		vps_info("---- %s ----\n", vps_dvfs_dt_arr[i].parse_scenario_nm);

		for (dvfs_t = 0; dvfs_t < VPS_DVFS_END; dvfs_t++) {
			if (dvfs_ctrl->dvfs_info.qos_name[dvfs_t])
				vps_info("[%d][%s] = %d\n", i,
					dvfs_ctrl->dvfs_info.qos_name[dvfs_t],
					dvfs_ctrl->dvfs_info.dvfs_data[i][dvfs_t]);
		}
	}
#endif
	return 0;

err_alloc:
	if (dvfs_ctrl->dvfs_info.dvfs_data)
		kvfree(dvfs_ctrl->dvfs_info.dvfs_data);

	__putname(pprop);

	return ret;
}

static int vps_parse_dvfs_table(struct vps_dvfs_ctrl *dvfs_ctrl, struct device_node *np)
{
	int ret = 0;
	int table_cnt = 0;
	struct device_node *table_np = NULL;
	const char *dvfs_table_desc;

	while ((table_np = of_get_next_child(np, table_np))) {
		ret = of_property_read_string(table_np, "desc", &dvfs_table_desc);
		if (ret)
			dvfs_table_desc = "NOT defined";

		vps_info("dvfs table[%d] is %s", table_cnt, dvfs_table_desc);
		vps_parse_dvfs_data(dvfs_ctrl, table_np);
		table_cnt++;
	}

	return ret;
}

static int vps_parse_qos_table(struct vps_dvfs_ctrl *dvfs_ctrl, struct device_node *np)
{
	u32 dvfs_typ = 0;
	int elems_lv, lv;
	struct device_node *next;

	for_each_child_of_node(np, next) {
		if (of_find_property(next, "typ", NULL)) {
			of_property_read_u32(next, "typ", &dvfs_typ);
		} else {
			vps_warn("dvfs_typ read is fail");
			return -EINVAL;
		}

		elems_lv = of_property_count_u32_elems(next, "lev");
		if (elems_lv > VPS_DVFS_LV_END) {
			vps_warn("too many elements(%d)\n", elems_lv);
			continue;
		}

		dvfs_ctrl->dvfs_info.qos_name[dvfs_typ] = next->name;

		for (lv = 0; lv < elems_lv; lv++) {
			of_property_read_u32_index(next, "lev", lv,
				&dvfs_ctrl->dvfs_info.qos_tb[dvfs_typ][lv][VPS_DVFS_VAL_LEV]);
			of_property_read_u32_index(next, "frq", lv,
				&dvfs_ctrl->dvfs_info.qos_tb[dvfs_typ][lv][VPS_DVFS_VAL_FRQ]);
			of_property_read_u32_index(next, "qos", lv,
				&dvfs_ctrl->dvfs_info.qos_tb[dvfs_typ][lv][VPS_DVFS_VAL_QOS]);
		}
	}

	return 0;
}

void vps_dvfs_set_queue(struct vps_dvfs_ctrl *dvfs_ctrl, int new_scn)
{
	int en_vps_dvfs = vps_debug_get_en_dvfs();

	if (!IS_ENABLED(CONFIG_EXYNOS_PM_QOS) || !en_vps_dvfs)
		return;

	mutex_lock(&dvfs_ctrl->lock);
	dvfs_ctrl->cur_scn = new_scn;
	dvfs_ctrl->task_pending = true;
	mutex_unlock(&dvfs_ctrl->lock);

	wake_up_interruptible(&dvfs_ctrl->task_wait);
}
EXPORT_SYMBOL_GPL(vps_dvfs_set_queue);

static void vps_dvfs_set_default_dwork(struct work_struct *work)
{
	struct vps_dvfs_ctrl *dvfs_ctrl =
		container_of(work, typeof(*dvfs_ctrl), dvfs_set_dwork.work);

	vps_dbg("\n");

	vps_dvfs_set_queue(dvfs_ctrl, VPS_DVFS_SN_DEFAULT);
}

int vps_dvfs_init(struct vps_dvfs_ctrl *dvfs_ctrl, struct device_node *np,
		  void (*callback)(u32 freq))
{
	struct device_node *qos_np;
	struct device_node *dvfs_np;
	int ret = 0;

	qos_np = of_get_child_by_name(np, "vps_qos");
	if (qos_np) {
		ret = vps_parse_qos_table(dvfs_ctrl, qos_np);
		if (ret)
			vps_err("parse_qos_table is fail(%d)", ret);
	}

	dvfs_np = of_get_child_by_name(np, "vps_dvfs");
	if (dvfs_np) {
		ret = vps_parse_dvfs_table(dvfs_ctrl, dvfs_np);
		if (ret)
			vps_err("parse_dvfs_table is fail(%d)", ret);
	}

	dvfs_ctrl->callback = callback;
	dvfs_ctrl->pm_qos_ops = &default_pm_qos_ops;

	init_waitqueue_head(&dvfs_ctrl->task_wait);
	mutex_init(&dvfs_ctrl->lock);

	return ret;
}
EXPORT_SYMBOL_GPL(vps_dvfs_init);

void vps_dvfs_queue_dwork(struct vps_dvfs_ctrl *dvfs_ctrl)
{
	if (!dvfs_ctrl->wq)
		return;

	queue_delayed_work(dvfs_ctrl->wq, &dvfs_ctrl->dvfs_set_dwork, VPS_DVFS_SET_DEFAULT_TIME);
}
EXPORT_SYMBOL_GPL(vps_dvfs_queue_dwork);

void vps_dvfs_cancel_dwork(struct vps_dvfs_ctrl *dvfs_ctrl)
{
	if (!dvfs_ctrl->wq)
		return;

	cancel_delayed_work_sync(&dvfs_ctrl->dvfs_set_dwork);
}
EXPORT_SYMBOL_GPL(vps_dvfs_cancel_dwork);

void vps_dvfs_mod_dwork(struct vps_dvfs_ctrl *dvfs_ctrl)
{
	if (!dvfs_ctrl->wq)
		return;

	mod_delayed_work(dvfs_ctrl->wq, &dvfs_ctrl->dvfs_set_dwork, VPS_DVFS_SET_DEFAULT_TIME);
}
EXPORT_SYMBOL_GPL(vps_dvfs_mod_dwork);

void vps_dvfs_stop(struct vps_dvfs_ctrl *dvfs_ctrl)
{
	if (!dvfs_ctrl->wq)
		return;

	kthread_stop(dvfs_ctrl->dvfs_set_task);
	wake_up_interruptible(&dvfs_ctrl->task_wait);
	vps_dvfs_cancel_dwork(dvfs_ctrl);
	destroy_workqueue(dvfs_ctrl->wq);

	dvfs_ctrl->wq = NULL;
}
EXPORT_SYMBOL_GPL(vps_dvfs_stop);

static inline int vps_get_qos_lv(struct vps_dvfs_ctrl *dvfs_ctrl, u32 type, u32 scenario_id)
{
	if (type >= VPS_DVFS_END) {
		vps_err("failed to find DVFS value");
		return -EINVAL;
	}

	if (scenario_id >= dvfs_ctrl->dvfs_info.scenario_count) {
		vps_err("invalid scenario_id(%d)", scenario_id);
		return -EINVAL;
	}

	if (check_null(dvfs_ctrl->dvfs_info.dvfs_data))
		return -EINVAL;

	return dvfs_ctrl->dvfs_info.dvfs_data[scenario_id][type];
}

static inline u32 *vps_get_qos_table(struct vps_dvfs_ctrl *dvfs_ctrl, u32 type, u32 scenario_id)
{
	int lv;
	u32 *qos_tb;
	const char *name;

	name = dvfs_ctrl->dvfs_info.qos_name[type];
	if (!name)
		return NULL;

	lv = vps_get_qos_lv(dvfs_ctrl, type, scenario_id);
	if (lv < 0) {
		vps_err("fail to get qos level\n");
		return NULL;
	}

	if (lv >= VPS_DVFS_LV_END)
		return NULL;

	qos_tb = dvfs_ctrl->dvfs_info.qos_tb[type][lv];

	return qos_tb;
}

u32 vps_dvfs_get_freq(struct vps_dvfs_ctrl *dvfs_ctrl, u32 type, u32 scenario_id)
{
	int en_vps_dvfs = vps_debug_get_en_dvfs();
	u32 *qos_tb[VPS_DVFS_END];
	u32 freq;

	if (!IS_ENABLED(CONFIG_EXYNOS_PM_QOS) || !en_vps_dvfs)
		return 0;

	memset(qos_tb, 0, sizeof(qos_tb));

	qos_tb[type] = vps_get_qos_table(dvfs_ctrl, type, scenario_id);
	if (!qos_tb[type]) {
		vps_err("failed to set dvfs. qos table is null for scenario(%d)\n", scenario_id);
		return 0;
	}

	freq = qos_tb[type][VPS_DVFS_VAL_FRQ];

	return freq;
}
EXPORT_SYMBOL_GPL(vps_dvfs_get_freq);

static inline void _vps_dvfs_add(struct vps_dvfs_ctrl *dvfs_ctrl, int scenario_id, u32 dvfs_t)
{
	struct vps_pm_qos_ops *pm_qos_ops = dvfs_ctrl->pm_qos_ops;
	u32 *qos_tb;
	u32 qos, lv;

	/* get QoS table */
	qos_tb = vps_get_qos_table(dvfs_ctrl, dvfs_t, scenario_id);
	if (!qos_tb)
		return;

	/* get QoS freq value */
	qos = qos_tb[VPS_DVFS_VAL_QOS];
	/* get dvfs level */
	lv = qos_tb[VPS_DVFS_VAL_LEV];

	if (qos > 0 && !pm_qos_ops->request_active(&vps_exynos_pm_qos[dvfs_t])) {
		pm_qos_ops->add_request(&vps_exynos_pm_qos[dvfs_t], qos_thput[dvfs_t], qos);
		dvfs_ctrl->cur_lv[dvfs_t] = lv;
	}
}

int vps_dvfs_add(struct vps_dvfs_ctrl *dvfs_ctrl, int scenario_id)
{
	u32 dvfs_t;

	vps_info("scenario_id(%d)\n", scenario_id);

	if (check_null(dvfs_ctrl))
		return -EINVAL;

	for (dvfs_t = 0; dvfs_t < VPS_DVFS_END; dvfs_t++)
		_vps_dvfs_add(dvfs_ctrl, scenario_id, dvfs_t);

	return 0;
}
EXPORT_SYMBOL_GPL(vps_dvfs_add);

static inline void _vps_dvfs_remove(struct vps_dvfs_ctrl *dvfs_ctrl, int scenario_id, u32 dvfs_t)
{
	struct vps_pm_qos_ops *pm_qos_ops = dvfs_ctrl->pm_qos_ops;
	u32 *qos_tb;
	u32 qos;

	qos_tb = vps_get_qos_table(dvfs_ctrl, dvfs_t, scenario_id);
	if (!qos_tb) {
		vps_err("failed to get qos table(scenario:%d)\n", scenario_id);
		return;
	}

	/* get QoS value */
	qos = qos_tb[VPS_DVFS_VAL_QOS];
	if (qos > 0)
		pm_qos_ops->remove_request(&vps_exynos_pm_qos[dvfs_t]);
}

int vps_dvfs_remove(struct vps_dvfs_ctrl *dvfs_ctrl, int scenario_id)
{
	u32 dvfs_t;

	vps_info("scenario_id(%d)\n", scenario_id);

	if (check_null(dvfs_ctrl))
		return -EINVAL;

	for (dvfs_t = 0; dvfs_t < VPS_DVFS_END; dvfs_t++)
		_vps_dvfs_remove(dvfs_ctrl, scenario_id, dvfs_t);

	return 0;
}
EXPORT_SYMBOL_GPL(vps_dvfs_remove);

static inline int _vps_dvfs_set(struct vps_dvfs_ctrl *dvfs_ctrl, u32 *qos_tb, u32 dvfs_t)
{
	struct vps_pm_qos_ops *pm_qos_ops = dvfs_ctrl->pm_qos_ops;
	u32 qos, lv, ret = 0;

	if (!qos_tb) {
		vps_err("qos_tb is NULL\n");
		return -EINVAL;
	}
	/* get QoS freq value */
	qos = qos_tb[VPS_DVFS_VAL_QOS];
	/* get dvfs level */
	lv = qos_tb[VPS_DVFS_VAL_LEV];

	if (qos && dvfs_ctrl->cur_lv[dvfs_t] != lv) {
		ret++;
		pm_qos_ops->update_request(&vps_exynos_pm_qos[dvfs_t], qos);
		dvfs_ctrl->cur_lv[dvfs_t] = lv;
	}

	return ret;
}

static int vps_dvfs_set(struct vps_dvfs_ctrl *dvfs_ctrl, int scenario_id)
{
	u32 dvfs_t;
	u32 *qos_tb[VPS_DVFS_END];
	u32 lv[VPS_DVFS_END] = { 0 };
	int updated = 0;

	memset(qos_tb, 0, sizeof(qos_tb));
	for (dvfs_t = 0; dvfs_t < VPS_DVFS_END; dvfs_t++) {
		if (!dvfs_ctrl->dvfs_info.qos_name[dvfs_t])
			continue;

		qos_tb[dvfs_t] = vps_get_qos_table(dvfs_ctrl, dvfs_t, scenario_id);
		if (!qos_tb[dvfs_t]) {
			vps_err("failed to set dvfs. qos table is null for scenario(%d)\n",
				scenario_id);
			return -EINVAL;
		}

		lv[dvfs_t] = qos_tb[dvfs_t][VPS_DVFS_VAL_LEV];
		qos_tb[dvfs_t] = dvfs_ctrl->dvfs_info.qos_tb[dvfs_t][lv[dvfs_t]];
	}

	for (dvfs_t = 0; dvfs_t < VPS_DVFS_END; dvfs_t++)
		updated += _vps_dvfs_set(dvfs_ctrl, qos_tb[dvfs_t], dvfs_t);

	if (updated > 0)
		vps_info("scenario(%d)-[%s] [%s(%d:%d)] [%s(%d:%d)]\n", scenario_id,
			 vps_dvfs_dt_arr[scenario_id].parse_scenario_nm,
			 dvfs_ctrl->dvfs_info.qos_name[VPS_DVFS_VPS], lv[VPS_DVFS_VPS],
			 qos_tb[VPS_DVFS_VPS][VPS_DVFS_VAL_FRQ],
			 dvfs_ctrl->dvfs_info.qos_name[VPS_DVFS_NPE], lv[VPS_DVFS_NPE],
			 qos_tb[VPS_DVFS_NPE][VPS_DVFS_VAL_FRQ]);

	if (dvfs_ctrl->callback)
		dvfs_ctrl->callback(vps_dvfs_get_freq(dvfs_ctrl, VPS_DVFS_VPS, scenario_id));

	return 0;
}

static int vps_dvfs_thread_fn(void *data)
{
	struct vps_dvfs_ctrl *dvfs_ctrl = data;
	int scenario;

	while (!kthread_should_stop()) {
		wait_event_interruptible(dvfs_ctrl->task_wait,
					 dvfs_ctrl->task_pending || kthread_should_stop());

		mutex_lock(&dvfs_ctrl->lock);
		if (!dvfs_ctrl->task_pending) {
			vps_info("task_pending is false. skip dvfs set\n");
			mutex_unlock(&dvfs_ctrl->lock);
			continue;
		}

		dvfs_ctrl->task_pending = false;
		scenario = dvfs_ctrl->cur_scn;
		mutex_unlock(&dvfs_ctrl->lock);

		vps_dvfs_set(dvfs_ctrl, scenario);
	}

	return 0;
}

int vps_dvfs_start(struct vps_dvfs_ctrl *dvfs_ctrl)
{
	int vps_levels[VPS_DVFS_END] = { 0 };
	int en_vps_dvfs = vps_debug_get_en_dvfs();
	u32 dvfs_t;
	u32 *qos_tb[VPS_DVFS_END];
	int ret = 0;

	if (!IS_ENABLED(CONFIG_EXYNOS_PM_QOS))
		return -EINVAL;

	vps_info("DVFS enabled: %s\n", en_vps_dvfs ? "true" : "false");

	dvfs_ctrl->wq = NULL;
	if (en_vps_dvfs) {
		dvfs_ctrl->wq = alloc_workqueue("vps_dvfs_set_default_wq", WQ_UNBOUND, 0);
		if (!dvfs_ctrl->wq) {
			vps_err("failed to alloc workqueue.\n");
			return -ENOMEM;
		}
		INIT_DELAYED_WORK(&dvfs_ctrl->dvfs_set_dwork, vps_dvfs_set_default_dwork);

		dvfs_ctrl->task_pending = false;
		dvfs_ctrl->dvfs_set_task =
			kthread_run(vps_dvfs_thread_fn, dvfs_ctrl, "vps_dvfs_worker");
		if (IS_ERR(dvfs_ctrl->dvfs_set_task)) {
			ret = PTR_ERR(dvfs_ctrl->dvfs_set_task);
			vps_err("failed to run kthread for dvfs(ret:%d)\n", ret);
		}
	} else {
		vps_levels[VPS_DVFS_VPS] = vps_debug_get_vps_lv();
		vps_levels[VPS_DVFS_NPE] = vps_debug_get_npe_lv();

		memset(qos_tb, 0, sizeof(qos_tb));

		for (dvfs_t = 0; dvfs_t < VPS_DVFS_END; dvfs_t++) {
			if (!dvfs_ctrl->dvfs_info.qos_name[dvfs_t])
				continue;

			qos_tb[dvfs_t] = dvfs_ctrl->dvfs_info.qos_tb[dvfs_t][vps_levels[dvfs_t]];
		}

		for (dvfs_t = 0; dvfs_t < VPS_DVFS_END; dvfs_t++) {
			ret = _vps_dvfs_set(dvfs_ctrl, qos_tb[dvfs_t], dvfs_t);
			if (ret < 0)
				return ret;
		}

		vps_info("[%s(%d:%d)] [%s(%d:%d)]", dvfs_ctrl->dvfs_info.qos_name[VPS_DVFS_VPS],
			 vps_levels[VPS_DVFS_VPS], qos_tb[VPS_DVFS_VPS][VPS_DVFS_VAL_FRQ],
			 dvfs_ctrl->dvfs_info.qos_name[VPS_DVFS_NPE], vps_levels[VPS_DVFS_NPE],
			 qos_tb[VPS_DVFS_NPE][VPS_DVFS_VAL_FRQ]);
	}

	return ret;
}
EXPORT_SYMBOL_GPL(vps_dvfs_start);
#endif

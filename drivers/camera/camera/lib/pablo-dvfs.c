// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2023 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-dvfs.h"
#include "pablo-debug.h"
#include "pablo-mem.h"

#ifdef CONFIG_PM_DEVFREQ
static struct is_pm_qos_request pablo_exynos_pm_qos[IS_DVFS_END];
static struct is_dvfs_dt_t *pablo_dvfs_dt_arr;
static hw_dvfs_lv_getter_t hw_dvfs_lv_getter;
static pablo_clock_change_cb clock_change_cb[IS_DVFS_END];

static struct is_pm_qos_ops default_pm_qos_req_ops = {
#if IS_ENABLED(CONFIG_EXYNOS_PM_QOS)
	.add_request = is_pm_qos_add_request,
	.update_request = is_pm_qos_update_request,
	.remove_request = is_pm_qos_remove_request,
	.request_active = is_pm_qos_request_active,
#endif
};

static struct is_emstune_ops default_emstune_ops = {
	.add_request = pkv_emstune_add_request,
	.remove_request = pkv_emstune_remove_request,
	.boost = pkv_emstune_boost,
};

static struct is_dvfs_ext_func default_dvfs_ext_func = {
	.pm_qos_ops = &default_pm_qos_req_ops,
	.emstune_ops = &default_emstune_ops,
};

static struct is_dvfs_ext_func pablo_dvfs_ext_func;

static int is_hw_dvfs_init(struct is_dvfs_ctrl *dvfs_ctrl, struct is_dvfs_dt_t *dvfs_dt_arr)
{
	int i, ret = 0;

	dvfs_ctrl->static_ctrl->cur_scenario_id = 0;
	dvfs_ctrl->dynamic_ctrl->cur_scenario_id = 0;
	dvfs_ctrl->dynamic_ctrl->cur_frame_tick = -1;
	dvfs_ctrl->zoom_frame_tick = -1;

	if (!dvfs_ctrl->dvfs_info.scenario_count) {
		warn("[DVFS] There is NO DVFS scenario.");
		return 0;
	}

	if (!dvfs_ctrl->scenario_idx) {
		dvfs_ctrl->scenario_idx =
			pablo_zalloc(sizeof(int) * dvfs_ctrl->dvfs_info.scenario_count, GFP_KERNEL);

		if (ZERO_OR_NULL_PTR(dvfs_ctrl->scenario_idx)) {
			err("[DVFS] dvfs_ctrl alloc is failed!!");
			return -ENOMEM;
		}
	}

	pablo_dvfs_dt_arr = dvfs_dt_arr;
	for (i = 0; i < dvfs_ctrl->dvfs_info.scenario_count; i++)
		dvfs_ctrl->scenario_idx[pablo_dvfs_dt_arr[i].scenario_id] = i;

	return ret;
}

static void is_hw_dvfs_deinit(struct is_dvfs_ctrl *dvfs_ctrl)
{
	pablo_free(dvfs_ctrl->scenario_idx);
	dvfs_ctrl->scenario_idx = NULL;
}

static char *is_hw_dvfs_get_scenario_name(struct is_dvfs_ctrl *dvfs_ctrl, int id)
{
	return (char *)pablo_dvfs_dt_arr[dvfs_ctrl->scenario_idx[id]].parse_scenario_nm;
}

static int is_hw_dvfs_get_frame_tick(struct is_dvfs_ctrl *dvfs_ctrl, int id)
{
	return pablo_dvfs_dt_arr[dvfs_ctrl->scenario_idx[id]].keep_frame_tick;
}

static void is_dvfs_dec_dwork_fn(struct work_struct *data)
{
	struct is_dvfs_ctrl *dvfs_ctrl = container_of((void *)data, struct is_dvfs_ctrl, dec_dwork);

	mutex_lock(&dvfs_ctrl->lock);

	/* perform an internal dvfs setting for gradual CSIS level down control in otf path */
	is_set_dvfs_otf(dvfs_ctrl, dvfs_ctrl->static_ctrl->cur_scenario_id);

	mutex_unlock(&dvfs_ctrl->lock);
}

static void is_dvfs_async_update_work_fn(struct work_struct *data)
{
	struct is_dvfs_ctrl *dvfs_ctrl =
		container_of((void *)data, struct is_dvfs_ctrl, async_update_work);
	u32 dvfs_t = dvfs_ctrl->async_ctrl.dvfs_t;
	pablo_clock_change_cb callback;
	u32 freq, cur_lv;

	mutex_lock(&dvfs_ctrl->lock);
	pablo_dvfs_ext_func.pm_qos_ops->update_request(&pablo_exynos_pm_qos[dvfs_t],
						       dvfs_ctrl->async_ctrl.qos);
	dvfs_ctrl->cur_lv[dvfs_t] = dvfs_ctrl->async_ctrl.lv;
	mutex_unlock(&dvfs_ctrl->lock);

	callback = clock_change_cb[dvfs_t];
	if (callback) {
		cur_lv = dvfs_ctrl->cur_lv[dvfs_t];
		freq = dvfs_ctrl->dvfs_info.qos_tb[dvfs_t][cur_lv].frq;
		callback(freq);
	}
}

static inline bool _is_mif_max_state_changed(struct is_dvfs_ctrl *dvfs_ctrl, bool mif_max_in)
{
	return test_bit(IS_DVFS_ENTER_MIF_MAX, &dvfs_ctrl->state) == mif_max_in;
}

static inline void _update_mif_max_state(struct is_dvfs_ctrl *dvfs_ctrl, bool mif_max_in)
{
	if (mif_max_in)
		set_bit(IS_DVFS_ENTER_MIF_MAX, &dvfs_ctrl->state);
	else
		clear_bit(IS_DVFS_ENTER_MIF_MAX, &dvfs_ctrl->state);
}

static inline bool _is_iter_state_changed(struct is_dvfs_ctrl *dvfs_ctrl, bool iter_in)
{
	return test_bit(IS_DVFS_ENTER_ITER, &dvfs_ctrl->state) == iter_in;
}

static inline void _update_iter_state(struct is_dvfs_ctrl *dvfs_ctrl, bool iter_in)
{
	if (iter_in)
		set_bit(IS_DVFS_ENTER_ITER, &dvfs_ctrl->state);
	else
		clear_bit(IS_DVFS_ENTER_ITER, &dvfs_ctrl->state);
}

static inline bool _is_zoom_out_state(struct is_dvfs_ctrl *dvfs_ctrl, bool zoom_in)
{
	return !test_bit(IS_DVFS_ENTER_ZOOM, &dvfs_ctrl->state) && !zoom_in;
}

static inline void _update_zoom_state(struct is_dvfs_ctrl *dvfs_ctrl, bool zoom_in)
{
	bool zoom_state = test_bit(IS_DVFS_ENTER_ZOOM, &dvfs_ctrl->state);

	if (!zoom_state && zoom_in)
		set_bit(IS_DVFS_ENTER_ZOOM, &dvfs_ctrl->state);

	if (zoom_state && !zoom_in)
		clear_bit(IS_DVFS_ENTER_ZOOM, &dvfs_ctrl->state);
}

int is_dvfs_set_ext_func(struct is_dvfs_ext_func *ext_func)
{
	FIMC_BUG(!ext_func);

	if (ext_func->pm_qos_ops) {
		pablo_dvfs_ext_func.pm_qos_ops = ext_func->pm_qos_ops;
		if (IS_ENABLED(CONFIG_EXYNOS_PM_QOS)) {
			FIMC_BUG(!pablo_dvfs_ext_func.pm_qos_ops->add_request);
			FIMC_BUG(!pablo_dvfs_ext_func.pm_qos_ops->update_request);
			FIMC_BUG(!pablo_dvfs_ext_func.pm_qos_ops->remove_request);
			FIMC_BUG(!pablo_dvfs_ext_func.pm_qos_ops->request_active);
		}
	}

	if (ext_func->emstune_ops) {
		pablo_dvfs_ext_func.emstune_ops = ext_func->emstune_ops;

		FIMC_BUG(!pablo_dvfs_ext_func.emstune_ops->add_request);
		FIMC_BUG(!pablo_dvfs_ext_func.emstune_ops->remove_request);
		FIMC_BUG(!pablo_dvfs_ext_func.emstune_ops->boost);
	}

	return 0;
}
EXPORT_SYMBOL_GPL(is_dvfs_set_ext_func);

int is_dvfs_init(struct is_dvfs_ctrl *dvfs_ctrl, struct is_dvfs_dt_t *dvfs_dt_arr,
		 hw_dvfs_lv_getter_t hw_dvfs_lv_get_func)
{
	int ret = 0;
	u32 dvfs_t;

	FIMC_BUG(!dvfs_ctrl);
	FIMC_BUG(!dvfs_dt_arr);
	FIMC_BUG(!hw_dvfs_lv_get_func);

	for (dvfs_t = 0; dvfs_t < IS_DVFS_END; dvfs_t++)
		dvfs_ctrl->cur_lv[dvfs_t] = IS_DVFS_LV_END;

	dvfs_ctrl->cur_hpg_qos = 0;
	dvfs_ctrl->cur_hmp_bst = 0;
	dvfs_ctrl->cur_cpus = NULL;
	_update_mif_max_state(dvfs_ctrl, false);
	_update_iter_state(dvfs_ctrl, false);
	_update_zoom_state(dvfs_ctrl, false);

	/* init spin_lock for clock gating */
	mutex_init(&dvfs_ctrl->lock);

	if (!(dvfs_ctrl->static_ctrl))
		dvfs_ctrl->static_ctrl = pablo_zalloc(sizeof(struct is_dvfs_scenario_ctrl), GFP_KERNEL);
	if (!(dvfs_ctrl->dynamic_ctrl))
		dvfs_ctrl->dynamic_ctrl =
			pablo_zalloc(sizeof(struct is_dvfs_scenario_ctrl), GFP_KERNEL);

	if (!dvfs_ctrl->static_ctrl || !dvfs_ctrl->dynamic_ctrl) {
		err("[DVFS] dvfs_ctrl alloc is failed!!");
		return -ENOMEM;
	}

	/* assign static / dynamic scenario check logic data */
	ret = is_hw_dvfs_init(dvfs_ctrl, dvfs_dt_arr);
	if (ret) {
		err("[DVFS] is_hw_dvfs_init is failed(%d)", ret);
		return ret;
	}

	dvfs_ctrl->dec_dtime = IS_DVFS_DEC_DTIME;
	INIT_DELAYED_WORK(&dvfs_ctrl->dec_dwork, is_dvfs_dec_dwork_fn);
	INIT_WORK(&dvfs_ctrl->async_update_work, is_dvfs_async_update_work_fn);

	is_dvfs_set_ext_func(&default_dvfs_ext_func);
	hw_dvfs_lv_getter = hw_dvfs_lv_get_func;

	return 0;
}
EXPORT_SYMBOL_GPL(is_dvfs_init);

void pablo_dvfs_deinit(struct is_dvfs_ctrl *dvfs_ctrl)
{
	is_hw_dvfs_deinit(dvfs_ctrl);

	pablo_free(dvfs_ctrl->dynamic_ctrl);
	dvfs_ctrl->dynamic_ctrl = NULL;

	pablo_free(dvfs_ctrl->static_ctrl);
	dvfs_ctrl->static_ctrl = NULL;
}
EXPORT_SYMBOL_GPL(pablo_dvfs_deinit);

int is_dvfs_sel_static(struct is_dvfs_ctrl *dvfs_ctrl, int scenario_id)
{
	struct is_dvfs_scenario_ctrl *static_ctrl;

	FIMC_BUG(!dvfs_ctrl);

	static_ctrl = dvfs_ctrl->static_ctrl;
	FIMC_BUG(!static_ctrl);

	dbg_dvfs(1, "%s common: %d, vendor: %d\n", __func__,
		 dvfs_ctrl->dvfs_scenario & IS_DVFS_SCENARIO_COMMON_MODE_MASK,
		 (dvfs_ctrl->dvfs_scenario >> IS_DVFS_SCENARIO_VENDOR_SHIFT) &
			 IS_DVFS_SCENARIO_VENDOR_MASK);

	if (!dvfs_ctrl->dvfs_info.scenario_count)
		return -EINVAL;

	if ((scenario_id < 0) ||
	    (scenario_id > 0 && scenario_id >= dvfs_ctrl->dvfs_info.scenario_count))
		scenario_id = IS_SCENARIO_DEFAULT;

	static_ctrl->cur_scenario_id = scenario_id;
	static_ctrl->cur_frame_tick = -1;
	static_ctrl->scenario_nm = is_hw_dvfs_get_scenario_name(dvfs_ctrl, scenario_id);
	dvfs_ctrl->zoom_frame_tick = -1;

	info("[DVFS] static scenario(%d)-[%s]\n", scenario_id, dvfs_ctrl->static_ctrl->scenario_nm);

	return scenario_id;
}
EXPORT_SYMBOL_GPL(is_dvfs_sel_static);

static bool _is_dvfs_dynamic(int vendor, bool reprocessing_mode)
{
	if (vendor == IS_DVFS_SCENARIO_VENDOR_SSM)
		return false;

	if (vendor == IS_DVFS_SCENARIO_VENDOR_AEB_SHORT_R_PREVIEW)
		return false;

	if (reprocessing_mode)
		return true;

	return false;
}

int is_dvfs_sel_dynamic(struct is_dvfs_ctrl *dvfs_ctrl, bool reprocessing_mode)
{
	struct is_dvfs_scenario_ctrl *dynamic_ctrl;
	int vendor;

	FIMC_BUG(!dvfs_ctrl);

	dynamic_ctrl = dvfs_ctrl->dynamic_ctrl;
	FIMC_BUG(!dynamic_ctrl);

	if (dynamic_ctrl->cur_frame_tick >= 0) {
		(dynamic_ctrl->cur_frame_tick)--;
		/*
		 * when cur_frame_tick is lower than 0, clear current scenario.
		 * This means that current frame tick to keep dynamic scenario
		 * was expired.
		 */
		if (dynamic_ctrl->cur_frame_tick < 0)
			dynamic_ctrl->cur_scenario_id = -1;
	}

	vendor = (dvfs_ctrl->dvfs_scenario >> IS_DVFS_SCENARIO_VENDOR_SHIFT) &
		 IS_DVFS_SCENARIO_VENDOR_MASK;
	if (!_is_dvfs_dynamic(vendor, reprocessing_mode))
		return -EAGAIN;

	return 0;
}
EXPORT_SYMBOL_GPL(is_dvfs_sel_dynamic);

bool is_dvfs_update_dynamic(struct is_dvfs_ctrl *dvfs_ctrl, int scenario_id)
{
	struct is_dvfs_scenario_ctrl *dynamic_ctrl;

	FIMC_BUG(!dvfs_ctrl);

	dynamic_ctrl = dvfs_ctrl->dynamic_ctrl;
	FIMC_BUG(!dynamic_ctrl);

	dynamic_ctrl->cur_frame_tick = is_hw_dvfs_get_frame_tick(dvfs_ctrl, scenario_id);
	dynamic_ctrl->scenario_nm = is_hw_dvfs_get_scenario_name(dvfs_ctrl, scenario_id);

	if (dynamic_ctrl->cur_scenario_id != scenario_id)
		dynamic_ctrl->cur_scenario_id = scenario_id;
	else
		return false;

	return true;
}
EXPORT_SYMBOL_GPL(is_dvfs_update_dynamic);

int is_dvfs_get_freq(struct is_dvfs_ctrl *dvfs_ctrl, u32 *qos_freq)
{
	int dvfs_t, cur_lv;

	FIMC_BUG(!dvfs_ctrl);
	FIMC_BUG(!qos_freq);

	for (dvfs_t = 0; dvfs_t < IS_DVFS_END; dvfs_t++) {
		cur_lv = dvfs_ctrl->cur_lv[dvfs_t];
		if (cur_lv < IS_DVFS_LV_END) {
			qos_freq[dvfs_t] = dvfs_ctrl->dvfs_info.qos_tb[dvfs_t][cur_lv].frq;
		}
	}

	return 0;
}
EXPORT_SYMBOL_GPL(is_dvfs_get_freq);

static inline int is_get_qos_lv(struct is_dvfs_ctrl *dvfs_ctrl, u32 type, u32 scenario_id)
{
	if (type >= IS_DVFS_END) {
		err("[DVFS] Cannot find DVFS value");
		return -EINVAL;
	}

	if (scenario_id >= dvfs_ctrl->dvfs_info.scenario_count) {
		err("[DVFS] invalid scenario_id(%d)", scenario_id);
		return -EINVAL;
	}

	FIMC_BUG(!dvfs_ctrl->dvfs_info.dvfs_data);

	return dvfs_ctrl->dvfs_info.dvfs_data[scenario_id][type];
}

static inline struct is_dvfs_qos_data *is_get_qos_table(struct is_dvfs_ctrl *dvfs_ctrl, u32 type,
							u32 scenario_id)
{
	int lv;
	struct is_dvfs_qos_data *qos_tb;
	const char *name;

	name = dvfs_ctrl->dvfs_info.qos_name[type];
	if (!name)
		return NULL;

	lv = is_get_qos_lv(dvfs_ctrl, type, scenario_id);
	if (lv < 0) {
		err("[DVFS] fail is_get_qos_lv()");
		return NULL;
	}

	if (lv >= IS_DVFS_LV_END)
		return NULL;

	qos_tb = &dvfs_ctrl->dvfs_info.qos_tb[type][lv];

	return qos_tb;
}

static inline const char *is_get_cpus(struct is_dvfs_ctrl *dvfs_ctrl, u32 scenario_id)
{
	if (scenario_id >= dvfs_ctrl->dvfs_info.scenario_count) {
		err("invalid scenario_id(%d)", scenario_id);
		return NULL;
	}

	return dvfs_ctrl->dvfs_info.dvfs_cpu[scenario_id];
}

static inline void _is_add_dvfs(struct is_dvfs_ctrl *dvfs_ctrl, int scenario_id, u32 qos_thput,
				u32 dvfs_t)
{
	struct is_dvfs_qos_data *qos_tb;
	u32 qos, lv;

	qos_tb = is_get_qos_table(dvfs_ctrl, dvfs_t, scenario_id);
	if (!qos_tb)
		return;

	qos = qos_tb->qos;
	lv = qos_tb->lv;
	if (qos > 0 &&
	    !pablo_dvfs_ext_func.pm_qos_ops->request_active(&pablo_exynos_pm_qos[dvfs_t])) {
		pablo_dvfs_ext_func.pm_qos_ops->add_request(&pablo_exynos_pm_qos[dvfs_t], qos_thput,
							    qos);
		dvfs_ctrl->cur_lv[dvfs_t] = lv;
	}
}

static inline void _is_remove_dvfs(struct is_dvfs_ctrl *dvfs_ctrl, int scenario_id, u32 dvfs_t)
{
	struct is_dvfs_qos_data *qos_tb;
	u32 qos;

	qos_tb = is_get_qos_table(dvfs_ctrl, dvfs_t, scenario_id);
	if (!qos_tb)
		return;

	qos = qos_tb->qos;
	if (qos > 0)
		pablo_dvfs_ext_func.pm_qos_ops->remove_request(&pablo_exynos_pm_qos[dvfs_t]);
}

static inline void _is_set_dvfs_async(struct is_dvfs_ctrl *dvfs_ctrl, u32 dvfs_t, u32 qos, u32 lv)
{
	dvfs_ctrl->async_ctrl.dvfs_t = dvfs_t;
	dvfs_ctrl->async_ctrl.qos = qos;
	dvfs_ctrl->async_ctrl.lv = lv;
	schedule_work(&dvfs_ctrl->async_update_work);
}

static inline void _is_set_dvfs(struct is_dvfs_ctrl *dvfs_ctrl, struct is_dvfs_qos_data *qos_tb,
				u32 dvfs_t, bool async)
{
	u32 qos, lv;
	pablo_clock_change_cb callback;

	if (!qos_tb)
		return;

	qos = qos_tb->qos;
	lv = qos_tb->lv;

	if (qos && dvfs_ctrl->cur_lv[dvfs_t] != lv) {
		if (async)
			return _is_set_dvfs_async(dvfs_ctrl, dvfs_t, qos, lv);

		pablo_dvfs_ext_func.pm_qos_ops->update_request(&pablo_exynos_pm_qos[dvfs_t], qos);
		dvfs_ctrl->cur_lv[dvfs_t] = lv;
	}

	callback = clock_change_cb[dvfs_t];

	if (callback)
		callback(qos_tb->frq);
}

void is_set_mif_max(struct is_dvfs_ctrl *dvfs_ctrl, bool mif_max_in)
{
	const u32 dvfs_t = IS_DVFS_MIF;
	const char *name = dvfs_ctrl->dvfs_info.qos_name[dvfs_t];
	struct is_dvfs_qos_data *qos_tb;
	int scenario_id;

	if (_is_mif_max_state_changed(dvfs_ctrl, mif_max_in))
		return;

	mutex_lock(&dvfs_ctrl->lock);
	_update_mif_max_state(dvfs_ctrl, mif_max_in);

	if (mif_max_in) {
		scenario_id = IS_SCENARIO_DEFAULT;
	} else {
		/*
		 * When a dynamic scenario is running, the DVFS value will be restored
		 * after the dynamic scenario finishes.
		 */
		if (dvfs_ctrl->dynamic_ctrl->cur_frame_tick > 0) {
			/* restore sceanrio */
			mutex_unlock(&dvfs_ctrl->lock);
			return;
		}

		scenario_id = dvfs_ctrl->static_ctrl->cur_scenario_id;
	}
	mutex_unlock(&dvfs_ctrl->lock);

	qos_tb = is_get_qos_table(dvfs_ctrl, dvfs_t, scenario_id);
	if (!qos_tb) {
		err("[DVFS] Failed to get QoS table for %s, scenario %d", name, scenario_id);
		return;
	}

	pr_info("[DVFS] %s [%s(%d:%d)]\n", __func__, name, qos_tb->lv, qos_tb->frq);

	_is_set_dvfs(dvfs_ctrl, qos_tb, dvfs_t, false);
}
EXPORT_SYMBOL_GPL(is_set_mif_max);

int is_add_dvfs(struct is_dvfs_ctrl *dvfs_ctrl, int scenario_id, u32 *qos_thput)
{
	u32 dvfs_t;

	info("[RSC] %s", __func__);
	FIMC_BUG(!dvfs_ctrl);
	FIMC_BUG(!qos_thput);

	for (dvfs_t = 0; dvfs_t < IS_DVFS_END; dvfs_t++)
		_is_add_dvfs(dvfs_ctrl, scenario_id, qos_thput[dvfs_t], dvfs_t);

	return 0;
}
EXPORT_SYMBOL_GPL(is_add_dvfs);

int is_remove_dvfs(struct is_dvfs_ctrl *dvfs_ctrl, int scenario_id)
{
	u32 dvfs_t;

	info("[RSC] %s", __func__);
	FIMC_BUG(!dvfs_ctrl);

	cancel_delayed_work_sync(&dvfs_ctrl->dec_dwork);
	cancel_work_sync(&dvfs_ctrl->async_update_work);

	for (dvfs_t = 0; dvfs_t < IS_DVFS_END; dvfs_t++)
		_is_remove_dvfs(dvfs_ctrl, scenario_id, dvfs_t);

	return 0;
}
EXPORT_SYMBOL_GPL(is_remove_dvfs);

static bool _is_get_enabled_thrott_domain(struct is_dvfs_ctrl *dvfs_ctrl, u32 dvfs_t)
{
	if (test_bit(IS_DVFS_TICK_THROTT, &dvfs_ctrl->state)) {
		if (dvfs_t == IS_DVFS_INT_CAM && IS_ENABLED(CONFIG_THROTTLING_INTCAM_ENABLE))
			return true;
		if (dvfs_t == IS_DVFS_MIF && IS_ENABLED(CONFIG_THROTTLING_MIF_ENABLE))
			return true;
		if (dvfs_t == IS_DVFS_INT && IS_ENABLED(CONFIG_THROTTLING_INT_ENABLE))
			return true;
	}

	return false;
}

static inline int _get_zoom_level(struct is_dvfs_ctrl *dvfs_ctrl, u32 dvfs_t, u32 lv,
				  const char *name)
{
	u32 n_lv = lv, frq;
	struct is_dvfs_dt_info *dvfs_info = &dvfs_ctrl->dvfs_info;

	if (!test_bit(IS_DVFS_PATH_ZOOM, &dvfs_info->path[dvfs_t]))
		return lv;

	if (test_bit(IS_DVFS_ENTER_ZOOM, &dvfs_ctrl->state)) {
		frq = dvfs_info->qos_tb[dvfs_t][lv].frq;
		n_lv = dvfs_ctrl->zoom_lv;
		is_dmsg_concate(DMSG_INDEX_DVFS, "[%s(%d:%d)]zoom->", name, lv, frq);
	}

	return n_lv;
}

static inline int _get_step_down_otf_level(struct is_dvfs_ctrl *dvfs_ctrl, u32 dvfs_t, u32 lv)
{
	struct is_dvfs_dt_info *dvfs_info = &dvfs_ctrl->dvfs_info;

	if (test_bit(IS_DVFS_PATH_OTF, &dvfs_info->path[dvfs_t]) &&
	    lv > dvfs_ctrl->cur_lv[dvfs_t] + 1) {
		lv = dvfs_ctrl->cur_lv[dvfs_t] + 1;
		if (dvfs_ctrl->dynamic_ctrl->cur_frame_tick > 0)
			lv = dvfs_ctrl->cur_lv[dvfs_t];

		schedule_delayed_work(&dvfs_ctrl->dec_dwork,
				      msecs_to_jiffies(dvfs_ctrl->dec_dtime));
	}

	return lv;
}

static inline int _get_iter_level(struct is_dvfs_ctrl *dvfs_ctrl, u32 dvfs_t, u32 lv,
				  const char *name)
{
	u32 n_lv = lv, n_frq, frq, clk;
	struct is_dvfs_dt_info *dvfs_info = &dvfs_ctrl->dvfs_info;

	if (!test_bit(IS_DVFS_ENTER_ITER, &dvfs_ctrl->state))
		return lv;

	if (!test_bit(IS_DVFS_PATH_ITER, &dvfs_info->path[dvfs_t]))
		return lv;

	frq = dvfs_info->qos_tb[dvfs_t][lv].frq;
	is_dmsg_concate(DMSG_INDEX_DVFS, "[%s(%d:%d)]iter->", name, lv, frq);

	n_frq = frq * 2;

	for (lv = 0; lv < IS_DVFS_LV_END; lv++) {
		clk = dvfs_info->qos_tb[dvfs_t][lv].frq;

		if (clk >= n_frq)
			n_lv = lv;
		else
			break;
	}

	return n_lv;
}

static int is_set_dvfs_by_path(struct is_dvfs_ctrl *dvfs_ctrl, int scenario_id, u32 path,
			       bool repro)
{
	struct is_sysfs_debug *sysfs_debug = is_get_sysfs_debug();
	const char *name;
	u32 dvfs_t, lv;
	struct is_dvfs_qos_data *qos_tb[IS_DVFS_END];
	int t_scenario_id;
	struct is_dvfs_dt_info *dvfs_info = &dvfs_ctrl->dvfs_info;
	bool async = (path == IS_DVFS_PATH_ZOOM);
	bool all = (path == IS_DVFS_PATH_ALL);

	if (!IS_ENABLED(ENABLE_DVFS) || !sysfs_debug->en_dvfs)
		return -EINVAL;

	if (dvfs_ctrl->user_qos_on)
		return -EINVAL;

	is_dmsg_init(DMSG_INDEX_DVFS);

	/* General PM QOS */
	for (dvfs_t = 0; dvfs_t < IS_DVFS_END; dvfs_t++) {
		/* Skip for updating partial domain */
		if (!all && !test_bit(path, &dvfs_info->path[dvfs_t]))
			continue;

		/* Skip undefined doamin depend on SOC */
		if (!dvfs_info->path[dvfs_t])
			continue;

		if (dvfs_t == IS_DVFS_MIF && test_bit(IS_DVFS_ENTER_MIF_MAX, &dvfs_ctrl->state))
			continue;

		name = dvfs_info->qos_name[dvfs_t];

		/* when thrott_ctrl is not OFF, the value of thrott_ctrl is thrott scenario id */
		t_scenario_id = scenario_id;
		if (dvfs_ctrl->thrott_ctrl && _is_get_enabled_thrott_domain(dvfs_ctrl, dvfs_t))
			t_scenario_id = dvfs_ctrl->thrott_ctrl;

		qos_tb[dvfs_t] = is_get_qos_table(dvfs_ctrl, dvfs_t, t_scenario_id);
		if (!qos_tb[dvfs_t])
			lv = hw_dvfs_lv_getter(dvfs_ctrl, dvfs_t);
		else
			lv = qos_tb[dvfs_t]->lv;

		if (path == IS_DVFS_PATH_ZOOM && !repro)
			lv = _get_zoom_level(dvfs_ctrl, dvfs_t, lv, name);

		lv = _get_step_down_otf_level(dvfs_ctrl, dvfs_t, lv);

		lv = (!repro) ? _get_iter_level(dvfs_ctrl, dvfs_t, lv, name) : lv;

		if (lv >= IS_DVFS_LV_END)
			continue;

		qos_tb[dvfs_t] = &dvfs_info->qos_tb[dvfs_t][lv];
		_is_set_dvfs(dvfs_ctrl, qos_tb[dvfs_t], dvfs_t, async);
		is_dmsg_concate(DMSG_INDEX_DVFS, "[%s(%d:%d)]", name, lv, qos_tb[dvfs_t]->frq);
	}

	info("[DVFS] %s", is_dmsg_print(DMSG_INDEX_DVFS));

	return 0;
}

static void _is_dvfs_update_emstune(struct is_dvfs_ctrl *dvfs_ctrl, int scenario_id)
{
	int hpg_qos = is_get_qos_lv(dvfs_ctrl, IS_DVFS_HPG, scenario_id);
	/* hpg_qos : number of minimum online CPU */
	if (hpg_qos > 0 && (dvfs_ctrl->cur_hpg_qos != hpg_qos)) {
		dvfs_ctrl->cur_hpg_qos = hpg_qos;

		/* for migration to big core */
		if (hpg_qos > 4) {
			if (!dvfs_ctrl->cur_hmp_bst) {
				info("[DVFS] BOOST on\n");
				pablo_dvfs_ext_func.emstune_ops->boost(1);
				dvfs_ctrl->cur_hmp_bst = 1;
			}
		} else {
			if (dvfs_ctrl->cur_hmp_bst) {
				info("[DVFS] BOOST off\n");
				pablo_dvfs_ext_func.emstune_ops->boost(0);
				dvfs_ctrl->cur_hmp_bst = 0;
			}
		}
	}
}

static void _is_set_dvfs_with_additional_config(struct is_dvfs_ctrl *dvfs_ctrl, int scenario_id,
						bool reprocessing_mode, const char *path_name)
{
	int hpg_qos;
	const char *cpus;

	/* Others */
	hpg_qos = is_get_qos_lv(dvfs_ctrl, IS_DVFS_HPG, scenario_id);
	if (!reprocessing_mode)
		_is_dvfs_update_emstune(dvfs_ctrl, scenario_id);

	cpus = is_get_cpus(dvfs_ctrl, dvfs_ctrl->static_ctrl->cur_scenario_id);
	if (cpus && (!dvfs_ctrl->cur_cpus || strcmp(dvfs_ctrl->cur_cpus, cpus)))
		dvfs_ctrl->cur_cpus = cpus;

	info("[DVFS] [%s: HPG(%d, %d), CPU(%s), THROTT_CTRL(%d)]\n", path_name, hpg_qos,
	     dvfs_ctrl->cur_hmp_bst, cpus ? cpus : "", dvfs_ctrl->thrott_ctrl);
}

static int is_set_dvfs_all(struct is_dvfs_ctrl *dvfs_ctrl, int scenario_id, bool reprocessing_mode)
{
	_is_set_dvfs_with_additional_config(dvfs_ctrl, scenario_id, reprocessing_mode, "ALL");
	return is_set_dvfs_by_path(dvfs_ctrl, scenario_id, IS_DVFS_PATH_ALL, reprocessing_mode);
}

int is_set_dvfs_otf(struct is_dvfs_ctrl *dvfs_ctrl, int scenario_id)
{
	return is_set_dvfs_by_path(dvfs_ctrl, scenario_id, IS_DVFS_PATH_OTF, false);
}
EXPORT_SYMBOL_GPL(is_set_dvfs_otf);

int is_set_dvfs_m2m(struct is_dvfs_ctrl *dvfs_ctrl, int scenario_id, bool reprocessing_mode)
{
	_is_set_dvfs_with_additional_config(dvfs_ctrl, scenario_id, reprocessing_mode, "M2M");
	return is_set_dvfs_by_path(dvfs_ctrl, scenario_id, IS_DVFS_PATH_M2M, reprocessing_mode);
}
EXPORT_SYMBOL_GPL(is_set_dvfs_m2m);

void is_set_dvfs_iter(struct is_dvfs_ctrl *dvfs_ctrl, bool iter_in)
{
	int cur_scenario_id = dvfs_ctrl->static_ctrl->cur_scenario_id;

	if (_is_iter_state_changed(dvfs_ctrl, iter_in))
		return;

	_update_iter_state(dvfs_ctrl, iter_in);
	is_set_dvfs_by_path(dvfs_ctrl, cur_scenario_id, IS_DVFS_PATH_ITER, false);
}
EXPORT_SYMBOL_GPL(is_set_dvfs_iter);

static inline bool _is_zoom_frame_tick_countdown(struct is_dvfs_ctrl *dvfs_ctrl, bool zoom_in)
{
	/* Always reset zoom frame tick on zoom state. */
	if (zoom_in) {
		dvfs_ctrl->zoom_frame_tick = KEEP_FRAME_TICK_ZOOM;
		return true;
	}

	/* Countdown has expired. */
	if (dvfs_ctrl->zoom_frame_tick <= 0)
		return false;

	/* Countdown is still active. */
	dvfs_ctrl->zoom_frame_tick--;

	return true;
}

static inline bool _is_zoom_lv_changed(struct is_dvfs_ctrl *dvfs_ctrl, u32 lv)
{
	return (dvfs_ctrl->cur_lv[IS_DVFS_ISP] != lv);
}

void is_set_dvfs_zoom(struct is_dvfs_ctrl *dvfs_ctrl, bool zoom_in, u32 lv)
{
	int cur_scenario_id = dvfs_ctrl->static_ctrl->cur_scenario_id;

	/* If already in zoom out state and input is also zoom out, exit. */
	if (_is_zoom_out_state(dvfs_ctrl, zoom_in))
		return;

	/* If dynamic scenario is running, exit. */
	if (dvfs_ctrl->dynamic_ctrl->cur_frame_tick > 0)
		return;

	/* zoom out state is changed after the countdown expires. */
	if (_is_zoom_frame_tick_countdown(dvfs_ctrl, zoom_in) && !zoom_in)
		return;

	_update_zoom_state(dvfs_ctrl, zoom_in);

	/* if current level is the same as the zoom level, exit. */
	if (zoom_in && !_is_zoom_lv_changed(dvfs_ctrl, lv))
		return;

	dvfs_ctrl->zoom_lv = lv;

	is_set_dvfs_by_path(dvfs_ctrl, cur_scenario_id, IS_DVFS_PATH_ZOOM, false);
}
EXPORT_SYMBOL_GPL(is_set_dvfs_zoom);

int pablo_set_static_dvfs(struct is_dvfs_ctrl *dvfs_ctrl, int scenario_id, int path,
			  bool reprocessing_mode)
{
	int scn;

	mutex_lock(&dvfs_ctrl->lock);

	scn = is_dvfs_sel_static(dvfs_ctrl, scenario_id);
	if (scn >= IS_SCENARIO_DEFAULT) {
		if (path == IS_DVFS_PATH_OTF)
			is_set_dvfs_otf(dvfs_ctrl, scn); /* TODO: OTF scenario */
		else if (path == IS_DVFS_PATH_M2M)
			is_set_dvfs_m2m(dvfs_ctrl, scn, reprocessing_mode);
		else
			is_set_dvfs_all(dvfs_ctrl, scn, reprocessing_mode);
	}

	mutex_unlock(&dvfs_ctrl->lock);

	return scn;
}
EXPORT_SYMBOL_GPL(pablo_set_static_dvfs);

void is_set_dvfs_fast_launch(struct is_dvfs_ctrl *dvfs_ctrl)
{
	int scn = dvfs_ctrl->static_ctrl->cur_scenario_id;

	if (dvfs_ctrl->dynamic_ctrl->cur_frame_tick > 0)
		return;

	if (scn >= IS_SCENARIO_DEFAULT) {
		info("[DVFS] static scenario(%d)-[%sFAST_LAUNCH]\n", scn,
		     dvfs_ctrl->static_ctrl->scenario_nm);
		/* In fast launch time, set default dvfs scenario */
		is_set_dvfs_m2m(dvfs_ctrl, IS_SCENARIO_DEFAULT, false);
		/* reset cur_frame_tick to restore to the detected scenario after fast launch */
		dvfs_ctrl->dynamic_ctrl->cur_frame_tick = KEEP_FRAME_TICK_FAST_LAUNCH;
	}
}
EXPORT_SYMBOL_GPL(is_set_dvfs_fast_launch);

unsigned int is_get_bit_count(unsigned long bits)
{
	unsigned int count = 0;

	while (bits) {
		bits &= (bits - 1);
		count++;
	}

	return count;
}
EXPORT_SYMBOL_GPL(is_get_bit_count);

int pablo_register_change_dvfs_cb(u32 dvfs_t, pablo_clock_change_cb cb)
{
	if (clock_change_cb[dvfs_t] && cb) {
		err("clock_change_cb[%d] is already registered", dvfs_t);
		return -1;
	}

	clock_change_cb[dvfs_t] = cb;

	return 0;
}
EXPORT_SYMBOL_GPL(pablo_register_change_dvfs_cb);

int is_dvfs_ems_init(void)
{
	pablo_dvfs_ext_func.emstune_ops->add_request();
	return 0;
}
EXPORT_SYMBOL_GPL(is_dvfs_ems_init);

int is_dvfs_ems_reset(struct is_dvfs_ctrl *dvfs_ctrl)
{
	if (dvfs_ctrl->cur_hmp_bst)
		pablo_dvfs_ext_func.emstune_ops->boost(0);

	pablo_dvfs_ext_func.emstune_ops->remove_request();
	return 0;
}
EXPORT_SYMBOL_GPL(is_dvfs_ems_reset);
#endif

u32 pablo_get_dvfs_level_from_clock(struct is_dvfs_ctrl *dvfs_ctrl, u32 dvfs_t, u32 clock)
{
	u32 lv, clk;
	u32 find_lv = IS_DVFS_LV_END;

	for (lv = 0; lv < IS_DVFS_LV_END; lv++) {
		clk = dvfs_ctrl->dvfs_info.qos_tb[dvfs_t][lv].frq;
		if (clk >= clock)
			find_lv = lv;
		else
			break;
	}

	return find_lv;
}
EXPORT_SYMBOL_GPL(pablo_get_dvfs_level_from_clock);

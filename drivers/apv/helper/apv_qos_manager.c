// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/helper/apv_qos_manager.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/err.h>
#include <soc/samsung/freq-qos-tracer.h>

#include "apv_qos_manager.h"
#include "apv_debug.h"

/* 200000000 means 250.0msec ~ 1.25sec based on INT freq (800MHz ~ 160MHz) */
#define APV_DEFAULT_TIMEOUT_VALUE	200000000
#define APV_TIMEOUT_VALUE_IN_MSEC	250 /* 250ms */

extern unsigned int *g_perf_boost_mode;

static void __apv_qm_show_table(apv_qos_manager *qm)
{
	apv_qos_management_table *table = qm->qos_mgnt_table;
	int i;

	apv_debug(5, "<bw_enc>      peak = %d, read = %d, write = %d\n",
		table->bw_info.bw_enc.peak, table->bw_info.bw_enc.read, table->bw_info.bw_enc.write);
	apv_debug(5, "<bw_dec>      peak = %d, read = %d, write = %d\n",
		table->bw_info.bw_dec.peak, table->bw_info.bw_dec.read, table->bw_info.bw_dec.write);
	apv_debug(5, "<sbwc_bw_enc> peak = %d, read = %d, write = %d\n",
		table->bw_info_sbwc.bw_enc.peak, table->bw_info_sbwc.bw_enc.read, table->bw_info_sbwc.bw_enc.write);
	apv_debug(5, "<sbwc_bw_dec> peak = %d, read = %d, write = %d\n",
		table->bw_info_sbwc.bw_dec.peak, table->bw_info_sbwc.bw_dec.read, table->bw_info_sbwc.bw_dec.write);

	apv_debug(5, "num_default_qos_steps = %d\n", table->num_default_qos_steps);
	apv_debug(5, "num_encoder_qos_steps = %d\n", table->num_encoder_qos_steps);
	apv_debug(5, "max_mb = %d\n", table->max_mb);
	apv_debug(5, "max_hw_mb = %d\n", table->max_hw_mb);
	apv_debug(5, "weight_non_sbwc = %d\n", table->weight_non_sbwc);
	apv_debug(5, "weight_tile_step = %d\n", table->weight_tile_step);

	for (i = 0; i < table->num_default_qos_steps; i++) {
		apv_debug(5, "apv_d_qos_variant_%d:\n", i);
		apv_debug(5, "    thrd_mb = %d\n", table->default_qos_table[i].threshold_mb);
		apv_debug(5, "    freq_m2m = %d\n", table->default_qos_table[i].freq_m2m);
		apv_debug(5, "    freq_int = %d\n", table->default_qos_table[i].freq_int);
		apv_debug(5, "    freq_mif = %d\n", table->default_qos_table[i].freq_mif);
		apv_debug(5, "    time_fw = %d\n", table->default_qos_table[i].time_fw);
	}

	for (i = 0; i < table->num_encoder_qos_steps; i++) {
		apv_debug(5, "apv_e_qos_variant_%d:\n", i);
		apv_debug(5, "    thrd_mb = %d\n", table->encoder_qos_table[i].threshold_mb);
		apv_debug(5, "    freq_m2m = %d\n", table->encoder_qos_table[i].freq_m2m);
		apv_debug(5, "    freq_int = %d\n", table->encoder_qos_table[i].freq_int);
		apv_debug(5, "    freq_mif = %d\n", table->encoder_qos_table[i].freq_mif);
		apv_debug(5, "    time_fw = %d\n", table->encoder_qos_table[i].time_fw);
	}

	apv_debug(5, "apv_perf_boost_table:\n");
	apv_debug(5, "    num_cluster = %d\n", table->qos_boost_entry->num_cluster);
	apv_debug(5, "    num_cpu[0] = %d, num_cpu[1] = %d, num_cpu[2] = %d\n",
		table->qos_boost_entry->num_cpu[0], table->qos_boost_entry->num_cpu[1],
		table->qos_boost_entry->num_cpu[2]);
	apv_debug(5, "	  freq_cluster[0] = %d, freq_cluster[1] = %d, freq_cluster[2] = %d\n",
		table->qos_boost_entry->freq_cluster[0], table->qos_boost_entry->freq_cluster[1],
		table->qos_boost_entry->freq_cluster[2]);
	apv_debug(5, "    freq_int = %d\n", table->qos_boost_entry->freq_int);
	apv_debug(5, "    freq_mif = %d\n", table->qos_boost_entry->freq_mif);
}

static unsigned int __apv_qos_get_steps(apv_qos_manager *qm, unsigned int table_type)
{
	apv_qos_management_table *qos_mgnt_table = qm->qos_mgnt_table;

	if (table_type == APV_QOS_TABLE_TYPE_DEFAULT)
		return qos_mgnt_table->num_default_qos_steps;
	else
		return qos_mgnt_table->num_encoder_qos_steps;
}

static apv_qos_entry *__apv_qos_get_table(apv_qos_manager *qm, unsigned int table_type)
{
	apv_qos_management_table *qos_mgnt_table = qm->qos_mgnt_table;

	if (table_type == APV_QOS_TABLE_TYPE_DEFAULT)
		return qos_mgnt_table->default_qos_table;
	else
		return qos_mgnt_table->encoder_qos_table;
}

static void __apv_qos_add(apv_qos_manager *qm, unsigned int table_type, unsigned int qos_level)
{
	apv_qos_entry *qos_table;

	qos_table = __apv_qos_get_table(qm, table_type);

#ifdef CONFIG_APV_USE_BUS_DEVFREQ
	exynos_pm_qos_add_request(&qm->qos_req_int, PM_QOS_DEVICE_THROUGHPUT,
			qos_table[qos_level].freq_int);
	exynos_pm_qos_add_request(&qm->qos_req_mif, PM_QOS_BUS_THROUGHPUT,
			qos_table[qos_level].freq_mif);
#endif

	qm->qos_enabled = true;

	qm->last_qos_level = qos_level;
	qm->last_table_type = table_type;
	qm->last_m2m_freq = qos_table[qos_level].freq_m2m;

	apv_debug(2, "[QoS] QoS add[%d] - m2m:%d, int:%d, mif:%d\n",
		qos_level, qos_table[qos_level].freq_m2m,
		qos_table[qos_level].freq_int, qos_table[qos_level].freq_mif);
	APV_TRACE_DEV("QoS add[%d] - m2m:%d, int:%d, mif:%d\n",
		qos_level, qos_table[qos_level].freq_m2m,
		qos_table[qos_level].freq_int, qos_table[qos_level].freq_mif);
}

static void __apv_qos_update(apv_qos_manager *qm, unsigned int table_type, unsigned int qos_level)
{
	apv_qos_entry *qos_table;

	qos_table = __apv_qos_get_table(qm, table_type);

#ifdef CONFIG_APV_USE_BUS_DEVFREQ
	exynos_pm_qos_update_request(&qm->qos_req_int, qos_table[qos_level].freq_int);
	exynos_pm_qos_update_request(&qm->qos_req_mif, qos_table[qos_level].freq_mif);
#endif
	qm->last_qos_level = qos_level;
	qm->last_table_type = table_type;
	qm->last_m2m_freq = qos_table[qos_level].freq_m2m;

	apv_debug(2, "[QoS] QoS update[%d] - m2m:%d, int:%d, mif:%d\n",
		qos_level, qos_table[qos_level].freq_m2m,
		qos_table[qos_level].freq_int, qos_table[qos_level].freq_mif);
	APV_TRACE_DEV("QoS update[%d] - m2m:%d, int:%d, mif:%d\n",
		qos_level, qos_table[qos_level].freq_m2m,
		qos_table[qos_level].freq_int, qos_table[qos_level].freq_mif);
}

static void __apv_qos_remove(apv_qos_manager *qm)
{
#ifdef CONFIG_APV_USE_BUS_DEVFREQ
	exynos_pm_qos_remove_request(&qm->qos_req_int);
	exynos_pm_qos_remove_request(&qm->qos_req_mif);
#endif

	qm->qos_enabled = false;

	qm->last_qos_level = -1;
	qm->last_table_type = -1;
	qm->last_m2m_freq = 0;

	apv_debug(2, "[QoS] QoS remove\n");
	APV_TRACE_DEV("QoS remove\n");
}

static unsigned int __apv_qos_calculate_level(apv_qos_manager *qm,
	unsigned long hw_mb, unsigned long total_fps, unsigned int table_type)
{
	apv_qos_management_table *qos_mgnt_table = qm->qos_mgnt_table;
	apv_qos_entry *qos_table;
	unsigned int num_qos_step, fw_time, sw_time;
	unsigned long total_mb;
	int i;

	num_qos_step = __apv_qos_get_steps(qm, table_type);
	qos_table = __apv_qos_get_table(qm, table_type);

	/* search the suitable qos table */
	for (i = num_qos_step - 1; i >= 0; i--) {
		fw_time = qos_table[i].time_fw;
		sw_time = (APV_DRV_TIME + fw_time);

		total_mb = ((1000000 * hw_mb) / (1000000 - (total_fps * sw_time)));

		apv_debug(5, "[QoS] %s table[%d] fw_time: %dus, hw_mb: %ld, "
				"sw_time: %d, total_fps: %lu, total_mb: %ld\n",
				table_type ? "enc" : "default",
				i, fw_time, hw_mb, sw_time, total_fps, total_mb);

		if ((total_mb > qos_table[i].threshold_mb) || (i == 0))
			break;
	}

	if (total_mb > qos_mgnt_table->max_mb)
		apv_debug(5, "[QoS] overspec mb %ld > %d\n", total_mb, qos_mgnt_table->max_mb);

	return i;
}

static void __apv_qos_boost_enable(apv_qos_manager *qm)
{
#ifdef CONFIG_APV_USE_BUS_DEVFREQ
	apv_qos_management_table *mgnt_table = qm->qos_mgnt_table;
	apv_qos_boost_entry *qos_boost_entry = mgnt_table->qos_boost_entry;
	struct cpufreq_policy *policy;
	int i;

	if (*g_perf_boost_mode & APV_PERF_BOOST_DVFS) {
		exynos_pm_qos_add_request(&qm->qos_req_int, PM_QOS_DEVICE_THROUGHPUT,
				qos_boost_entry->freq_int);
		exynos_pm_qos_add_request(&qm->qos_req_mif, PM_QOS_BUS_THROUGHPUT,
				qos_boost_entry->freq_mif);
		apv_debug(2, "[QoS][BOOST] DVFS on, INT:%d, MIF:%d\n",
				qos_boost_entry->freq_int, qos_boost_entry->freq_mif);
	}

	if (*g_perf_boost_mode & APV_PERF_BOOST_CPU) {
		for (i = 0; i < qos_boost_entry->num_cluster; i++) {
			policy = cpufreq_cpu_get(qos_boost_entry->num_cpu[i]);
			if (policy) {
				freq_qos_tracer_add_request(&policy->constraints,
					&qm->qos_req_cluster[i], FREQ_QOS_MIN,
					qos_boost_entry->freq_cluster[i]);
				apv_debug(2, "[QoS][BOOST] CPU cluster[%d] on: %d\n",
					i, qos_boost_entry->freq_cluster[i]);
			}
		}
	}

	qm->qos_boost_enable = true;
#endif
}

static void __apv_qos_boost_disable(apv_qos_manager *qm)
{
#ifdef CONFIG_APV_USE_BUS_DEVFREQ
	apv_qos_management_table *mgnt_table = qm->qos_mgnt_table;
	apv_qos_boost_entry *qos_boost_entry = mgnt_table->qos_boost_entry;
	int i;

	if (*g_perf_boost_mode & APV_PERF_BOOST_DVFS) {
		exynos_pm_qos_remove_request(&qm->qos_req_int);
		exynos_pm_qos_remove_request(&qm->qos_req_mif);
		apv_debug(2, "[QoS][BOOST] DVFS off\n");
	}

	if (*g_perf_boost_mode & APV_PERF_BOOST_CPU) {
		for (i = 0; i < qos_boost_entry->num_cluster; i++) {
			freq_qos_tracer_remove_request(&qm->qos_req_cluster[i]);
			apv_debug(2, "[QoS][BOOST] CPU cluster[%d] off\n", i);
		}
	}

	qm->qos_boost_enable = false;
#endif
}

static void __apv_qos_update_data(apv_qos_manager *qm, apv_qos_data *qos_data, int ctx_id)
{
	qm->qos_data[ctx_id] = qos_data;
}

static void __apv_qos_clear_data(apv_qos_manager *qm, int ctx_id)
{
	qm->qos_data[ctx_id] = NULL;
}

void apv_qm_probe(apv_qos_manager *qm, apv_qos_management_table *table)
{
	qm->qos_mgnt_table = table;

	apv_qm_set_idle(qm, 0);
}

void apv_qm_remove(apv_qos_manager *qm)
{
}

static void __apv_qm_init_values(apv_qos_manager *qm)
{
	int i;

	for(i = 0; i < NUM_QOS_DATA; i++)
		__apv_qos_clear_data(qm, i);

	qm->last_total_mb = 0;
	qm->last_qos_level = -1;
	qm->last_table_type = -1;
	qm->last_m2m_freq = 0;
	qm->qos_enabled = false;
}

void apv_qm_init(apv_qos_manager *qm)
{
	mutex_init(&qm->qos_mutex);

	__apv_qm_show_table(qm);

	if (*g_perf_boost_mode) {
		__apv_qos_boost_enable(qm);
		return;
	}

	__apv_qm_init_values(qm);
}

void apv_qm_deinit(apv_qos_manager *qm)
{
	if (qm->qos_boost_enable)
		__apv_qos_boost_disable(qm);

	mutex_destroy(&qm->qos_mutex);
}

u32 apv_qm_get_timeout_value(apv_qos_manager *qm)
{
	u32 timeout_value = APV_DEFAULT_TIMEOUT_VALUE;

	if (qm->last_m2m_freq != 0) {
		timeout_value = (qm->last_m2m_freq * APV_TIMEOUT_VALUE_IN_MSEC);
	}
	apv_debug(2, "timeout_value = %d, last_m2m_freq = %d\n",
		timeout_value, qm->last_m2m_freq);

	return timeout_value;
}

#if 0
static void __apv_qos_boost_cpu_enable(apv_qos_manager *qm)
{
#ifdef CONFIG_APV_USE_BUS_DEVFREQ
	apv_qos_management_table *mgnt_table = qm->qos_mgnt_table;
	apv_qos_boost_entry *qos_boost_entry = mgnt_table->qos_boost_entry;
	struct cpufreq_policy *policy;
	int i;

	for (i = 0; i < qos_boost_entry->num_cluster; i++) {
		policy = cpufreq_cpu_get(qos_boost_entry->num_cpu[i]);
		if (policy) {
			freq_qos_tracer_add_request(&policy->constraints,
				&qm->qos_req_cluster[i], FREQ_QOS_MIN,
				qos_boost_entry->freq_cluster[i]);
			apv_debug(2, "[QoS][BOOST] CPU cluster[%d]: %d\n",
				i, qos_boost_entry->freq_cluster[i]);
		}
	}
#endif
}
#endif

void apv_qm_check_rt_resource(apv_qos_manager *qm, apv_qos_data *data, int ctx_id)
{
	apv_qos_management_table *qos_mgnt_table = qm->qos_mgnt_table;
	unsigned long total_rt_mb = 0;
	int i;

	apv_debug(8, "lock: qm->qos_mutex\n");
	mutex_lock(&qm->qos_mutex);

	for(i = 0; i < NUM_QOS_DATA; i++)
		if (qm->qos_data[i] && (i != ctx_id)
			&& qm->qos_data[i]->ctx_mb
			&& (qm->qos_data[i]->rt == APV_RT))
				total_rt_mb += qm->qos_data[i]->ctx_mb;
	total_rt_mb += data->ctx_mb;
	if (total_rt_mb > qos_mgnt_table->max_mb) {
		data->prio = 1;
		apv_debug(5, "[QoS] RT resource is full, so update prio: %d->1\n", data->prio);
	}

	mutex_unlock(&qm->qos_mutex);
	apv_debug(8, "unlock: qm->qos_mutex\n");
}

void apv_qm_on(apv_qos_manager *qm, apv_qos_data *qos_data, int ctx_id)
{
	unsigned int i, dec_found = 0, table_type, qos_level;
	unsigned long total_mb = 0;
	unsigned long total_fps = 0;

	if (qm->qos_boost_enable)
		return;
	if (qos_data->updated == false)
		return;

	apv_debug(8, "lock: qm->qos_mutex\n");
	mutex_lock(&qm->qos_mutex);

	qos_data->updated = false;

	if (qm->qos_data[ctx_id] == NULL)
		__apv_qos_update_data(qm, qos_data, ctx_id);

	for(i = 0; i < NUM_QOS_DATA; i++) {
		if (qm->qos_data[i] && qm->qos_data[i]->ctx_mb) {
			total_mb += qm->qos_data[i]->ctx_mb;
			total_fps += (qm->qos_data[i]->framerate / 1000);
			if (i < NUM_QOS_DATA_DEC)
				dec_found = 1;
		}
	}

	if (total_mb == qm->last_total_mb || total_mb == 0) {
		apv_debug(5, "[QoS] There is no change(total mb: %lu)\n", total_mb);
		mutex_unlock(&qm->qos_mutex);
		apv_debug(8, "unlock: qm->qos_mutex\n");
		return;
	}

	qm->last_total_mb = total_mb;

	if (dec_found)
		table_type = APV_QOS_TABLE_TYPE_DEFAULT;
	else
		table_type = APV_QOS_TABLE_TYPE_ENCODER;

	qos_level = __apv_qos_calculate_level(qm, total_mb, total_fps, table_type);

	if (qm->qos_enabled == false) {
		__apv_qos_add(qm, table_type, qos_level);
	} else {
		if (qos_level != qm->last_qos_level || table_type != qm->last_table_type)
			__apv_qos_update(qm, table_type, qos_level);
		else
			apv_debug(5, "[QoS] There is no change(qos level, table type)\n");
	}

	if (qm->idle_enabled) {
		apv_debug(6, "[QoS][APVIDLE] restart QoS control\n");
		apv_qm_set_idle(qm, 0);
	}

	mutex_unlock(&qm->qos_mutex);
	apv_debug(8, "unlock: qm->qos_mutex\n");
}

void apv_qm_off(apv_qos_manager *qm, int ctx_id)
{
	unsigned int i, dec_found = 0, table_type, qos_level;
	unsigned long total_mb = 0;
	unsigned long total_fps = 0;

	if (qm->qos_boost_enable)
		return;

	apv_debug(8, "lock: qm->qos_mutex\n");
	mutex_lock(&qm->qos_mutex);

	if (qm->qos_data[ctx_id])
		__apv_qos_clear_data(qm, ctx_id);

	for(i = 0; i < NUM_QOS_DATA; i++) {
		if (qm->qos_data[i] && qm->qos_data[i]->ctx_mb) {
			total_mb += qm->qos_data[i]->ctx_mb;
			total_fps += (qm->qos_data[i]->framerate / 1000);
			if (i < NUM_QOS_DATA_DEC)
				dec_found = 1;
		}
	}

	if (total_mb == qm->last_total_mb) {
		apv_debug(5, "[QoS] There is no change(total mb)\n");
		mutex_unlock(&qm->qos_mutex);
		apv_debug(8, "unlock: qm->qos_mutex\n");
		return;
	}

	qm->last_total_mb = total_mb;

	if (dec_found)
		table_type = APV_QOS_TABLE_TYPE_DEFAULT;
	else
		table_type = APV_QOS_TABLE_TYPE_ENCODER;

	if (qm->qos_enabled == true) {
		if (total_mb == 0) {
			__apv_qos_remove(qm);
		} else {
			qos_level = __apv_qos_calculate_level(qm, total_mb, total_fps, table_type);

			if (qos_level != qm->last_qos_level || table_type != qm->last_table_type)
				__apv_qos_update(qm, table_type, qos_level);
			else
				apv_debug(5, "[QoS] There is no change(qos level, table type)\n");
		}
	}

	mutex_unlock(&qm->qos_mutex);
	apv_debug(8, "unlock: qm->qos_mutex\n");
}

void apv_qm_off_idle(apv_qos_manager *qm)
{
	unsigned int i;

	if (qm->qos_boost_enable)
		return;

	for (i = 0; i < NUM_QOS_DATA; i++){
		if (qm->qos_data[i]) {
			/* updated will be used for next qos_on */
			qm->qos_data[i]->updated = true;
			__apv_qos_clear_data(qm, i);
		}
	}

	if (qm->qos_enabled == true) {
		__apv_qos_remove(qm);
	}

	__apv_qm_init_values(qm);
}

static void __apv_qm_data_update_ctx_mb(apv_qos_manager *qm, apv_qos_data *qos_data)
{
	apv_qos_management_table *qos_mgnt_table = qm->qos_mgnt_table;
	unsigned long ctx_mb;

	ctx_mb = qos_data->frame_mb * (qos_data->framerate / 1000);
	ctx_mb = (ctx_mb * qos_data->qos_ratio) / 100;
	ctx_mb = ctx_mb + ((ctx_mb * (qos_data->tile_num / qos_mgnt_table->weight_tile_step)) / 100);
	if (!qos_data->is_sbwc)
		ctx_mb = (ctx_mb * qos_mgnt_table->weight_non_sbwc) / 100;
	if (ctx_mb != qos_data->ctx_mb) {
		qos_data->ctx_mb = ctx_mb;
		qos_data->updated = true;
	}

	apv_debug(5, "[QoS] ctx_mb: %lu, frame_mb: %u, framerate: %lu, "
		"qos_ratio: %u, tile_num: %u, is_sbwc: %d\n",
		ctx_mb, qos_data->frame_mb, qos_data->framerate / 1000,
		qos_data->qos_ratio, qos_data->tile_num, qos_data->is_sbwc);
}

void apv_qm_data_update_ctx_mb(apv_qos_manager *qm, apv_qos_data *qos_data)
{
	apv_debug(8, "lock: qm->qos_mutex\n");
	mutex_lock(&qm->qos_mutex);

	__apv_qm_data_update_ctx_mb(qm, qos_data);

	mutex_unlock(&qm->qos_mutex);
	apv_debug(8, "unlock: qm->qos_mutex\n");
}

void apv_qm_data_update_framerate(apv_qos_manager *qm, apv_qos_data *qos_data,
	unsigned long ts_rate, unsigned long bufq_rate)
{
	unsigned long new_framerate;

	apv_debug(8, "lock: qm->qos_mutex\n");
	mutex_lock(&qm->qos_mutex);

	if (!ts_rate) {
		if (qos_data->rt == APV_RT && qos_data->op_framerate)
			new_framerate = qos_data->op_framerate;
		else if (qos_data->rt == APV_RT && qos_data->rc_framerate)
			new_framerate = qos_data->rc_framerate;
		else if (qos_data->op_framerate > qos_data->framerate)
			new_framerate = qos_data->op_framerate;
		else
			new_framerate = qos_data->framerate;
	} else {
		new_framerate = ts_rate;

		if (qos_data->op_framerate > new_framerate) {
			new_framerate = qos_data->op_framerate;
			apv_debug(5, "[QoS] use operating framerate(%lu)\n",
				qos_data->op_framerate);
		}

		if (((qos_data->rt == APV_NON_RT) || (qos_data->rt == APV_UNDEF_RT))
			&& (bufq_rate > new_framerate)) {
			new_framerate = bufq_rate;
			apv_debug(5, "[QoS] use BUFQ framerate(%lu)\n",
				bufq_rate);
		}
	}

	if (qos_data->framerate != new_framerate) {
		apv_debug(5, "[QoS] fps changed: %lu -> %lu\n",
			qos_data->framerate, new_framerate);
		qos_data->framerate = new_framerate;
		__apv_qm_data_update_ctx_mb(qm, qos_data);
	}

	mutex_unlock(&qm->qos_mutex);
	apv_debug(8, "unlock: qm->qos_mutex\n");
}

void apv_qm_data_update_priority(apv_qos_manager *qm, apv_qos_data *qos_data, int is_enc)
{
	int new_rt, new_prio = qos_data->user_prio;

	apv_debug(8, "lock: qm->qos_mutex\n");
	mutex_lock(&qm->qos_mutex);

	if (qos_data->op_framerate > 0) {
		if (qos_data->user_prio == 0) {
			new_rt = APV_RT;
		} else if (qos_data->user_prio >= 1) {
			new_rt = APV_RT_CON;
		} else {
			new_prio = 1;
			new_rt = APV_RT_LOW;
		}
	} else {
		if (qos_data->user_prio == 0) {
			if (is_enc)
				new_rt = APV_RT;
			else {
				new_prio = 1;
				new_rt = APV_RT_LOW;
			}
		} else if (qos_data->user_prio >= 1) {
			new_rt = APV_NON_RT;
		} else {
			new_prio = 1;
			new_rt = APV_UNDEF_RT;
		}
	}

	apv_debug(2, "[QoS] update rt: %d -> %d, operating fps: %lu, prio: %d->%d\n",
			qos_data->rt, new_rt, (qos_data->op_framerate / 1000),
			qos_data->user_prio, new_prio);
	APV_TRACE_DEV("rt: %d->%d, ofps:%lu, prio:%d\n", qos_data->rt, new_rt,
			(qos_data->op_framerate / 1000), new_prio);

	qos_data->prio = new_prio;
	qos_data->rt = new_rt;

	mutex_unlock(&qm->qos_mutex);
	apv_debug(8, "unlock: qm->qos_mutex\n");
}

void apv_qm_data_update_op_rate(apv_qos_manager *qm, apv_qos_data *qos_data, unsigned long op_rate, int is_enc)
{
	qos_data->op_framerate = op_rate;
	apv_qm_data_update_priority(qm, qos_data, is_enc);
}

void apv_qm_data_update_user_prio(apv_qos_manager *qm, apv_qos_data *qos_data, int user_prio, int is_enc)
{
	qos_data->user_prio = user_prio;
	apv_qm_data_update_priority(qm, qos_data, is_enc);
}

void apv_qos_data_init(apv_qos_data *qos_data)
{
	qos_data->updated = false;

	qos_data->ctx_mb = 0;
	qos_data->frame_mb = 0;

	qos_data->framerate = APV_MAX_FPS;
	qos_data->op_framerate = 0;
	qos_data->rc_framerate = 0;

	qos_data->is_sbwc = 0;
	qos_data->tile_num = DEFAULT_TILE_NUM;
	qos_data->qos_ratio = 100;

	qos_data->user_prio = -1;
	qos_data->prio = 0;
	qos_data->rt = -1;
}

void apv_qos_data_set_frame_mb(apv_qos_data *qos_data, unsigned int w, unsigned int h)
{
	qos_data->frame_mb = GET_MB(w) * GET_MB(h);
}

void apv_qos_data_set_rc_framerate(apv_qos_data *qos_data, unsigned long rc_framerate)
{
	qos_data->rc_framerate = rc_framerate;
}

void apv_qos_data_set_sbwc(apv_qos_data *qos_data, bool is_sbwc)
{
	qos_data->is_sbwc = is_sbwc;
}

void apv_qos_data_set_tile_num(apv_qos_data *qos_data, unsigned int tile_num)
{
	qos_data->tile_num = tile_num;
}

void apv_qos_data_set_qos_ratio(apv_qos_data *qos_data, unsigned int qos_ratio)
{
	qos_data->qos_ratio = qos_ratio;
}

void apv_qos_idle_worker(apv_qos_manager *qm)
{
	apv_debug_enter();

	apv_debug(8, "lock: qm->qos_mutex\n");
	mutex_lock(&qm->qos_mutex);

#ifdef CONFIG_APV_USE_BUS_DEVFREQ
	apv_qm_off_idle(qm);
#endif

	apv_qm_set_idle(qm, 1);
	apv_info("[QoS][APVIDLE] go to idle mode\n");
	APV_TRACE_DEV("Go to Idle mode\n");

	mutex_unlock(&qm->qos_mutex);
	apv_debug(8, "unlock: qm->qos_mutex\n");

	apv_debug_leave();
	return;
}
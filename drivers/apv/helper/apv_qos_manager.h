/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/helper/apv_qos_manager.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_QOS_MANAGER_H
#define __APV_QOS_MANAGER_H __FILE__s

#include <linux/mutex.h>

#if IS_ENABLED(CONFIG_EXYNOS_PM_QOS) || IS_ENABLED(CONFIG_EXYNOS_PM_QOS_MODULE)
#include <linux/pm_qos.h>
#include <soc/samsung/exynos_pm_qos.h>

#define CONFIG_APV_USE_BUS_DEVFREQ
#endif

#ifdef CONFIG_EXYNOS_BTS
#include <soc/samsung/bts.h>

#define CONFIG_APV_USE_BTS
#endif

#define APV_MAX_FPS			(480000)

#define MB_COUNT_PER_UHD_FRAME		32400
#define MAX_FPS_PER_UHD_FRAME		60
#define MIN_BW_PER_SEC			1

#define APV_DRV_TIME			500

#define MAX_TIME_INDEX			15
#define MAX_NUM_CLUSTER			3

#define NUM_QOS_DATA			16
#define NUM_QOS_DATA_DEC		8

#define DEFAULT_TILE_NUM		2

#define GET_MB(size)	((size + 15) / 16)

enum {
	APV_QOS_TABLE_TYPE_DEFAULT	= 0,
	APV_QOS_TABLE_TYPE_ENCODER	= 1,
};

typedef enum apv_ts_type {
	APV_TS_SRC		= 0x1,
	APV_TS_DST_Q		= 0x2,
	APV_TS_SRC_Q		= 0x3,
	APV_TS_DST_DQ		= 0x4,
} apv_ts_type;

enum apv_rt {
	/* real-time */
	APV_RT                  = 0,
	/* low-priority real-time */
	APV_RT_LOW              = 1,
	/* constrained real-time */
	APV_RT_CON              = 2,
	/* non real-time */
	APV_NON_RT              = 3,
	APV_UNDEF_RT       		= 4,
};

typedef enum apv_perf_boost_type {
	APV_PERF_BOOST_DVFS	= (1 << 0),
	APV_PERF_BOOST_CPU	= (1 << 1),
} apv_perf_boost_type;

typedef struct apv_bw_data {
	unsigned int peak;
	unsigned int read;
	unsigned int write;
} apv_bw_data;

typedef struct apv_bw_info {
	struct apv_bw_data bw_enc;
	struct apv_bw_data bw_dec;
} apv_bw_info;

typedef struct apv_qos_entry {
	unsigned int threshold_mb;
	unsigned int freq_m2m;
	unsigned int freq_int;
	unsigned int freq_mif;
	unsigned int time_fw;
} apv_qos_entry;

typedef struct apv_qos_boost_entry {
	unsigned int num_cluster;
	unsigned int num_cpu[MAX_NUM_CLUSTER];
	unsigned int freq_int;
	unsigned int freq_mif;
	unsigned int freq_cluster[MAX_NUM_CLUSTER];
} apv_qos_boost_entry;

typedef struct apv_qos_management_table {
	apv_bw_info bw_info;
	apv_bw_info bw_info_sbwc;

	unsigned int num_default_qos_steps;
	unsigned int num_encoder_qos_steps;
	unsigned int max_mb;
	unsigned int max_hw_mb;
	unsigned int weight_non_sbwc;
	unsigned int weight_tile_step;

	apv_qos_entry *default_qos_table;
	apv_qos_entry *encoder_qos_table;
	apv_qos_boost_entry *qos_boost_entry;
} apv_qos_management_table;

typedef struct apv_qos_data {
	bool updated;

	/* macro block */
	unsigned long ctx_mb;
	unsigned int frame_mb;
	/* framerate */
	unsigned long framerate;
	unsigned long rc_framerate;
	unsigned long op_framerate;
	/* priority */
	int user_prio;
	int prio;
	int rt;
	/* weight */
	bool is_sbwc;
	unsigned int tile_num;
	unsigned int qos_ratio;
} apv_qos_data;

typedef struct apv_qos_manager {
	apv_qos_management_table *qos_mgnt_table;

	apv_qos_data *qos_data[NUM_QOS_DATA];

	unsigned long last_total_mb;
	unsigned int last_qos_level;
	unsigned int last_table_type;
	unsigned int last_m2m_freq;
	bool qos_enabled;
	bool qos_boost_enable;

	struct mutex qos_mutex; /* for locking qos operations */

	bool idle_enabled;

#ifdef CONFIG_APV_USE_BUS_DEVFREQ
	struct exynos_pm_qos_request qos_req_int;
	struct exynos_pm_qos_request qos_req_mif;
	struct freq_qos_request qos_req_cluster[MAX_NUM_CLUSTER];
#endif

#ifdef CONFIG_APV_USE_BTS
	struct bts_bw apv_bw;
	unsigned int apv_bw_index;
#endif
} apv_qos_manager;

void apv_qm_probe(apv_qos_manager *qm, apv_qos_management_table *table);
void apv_qm_remove(apv_qos_manager *qm);

void apv_qm_init(apv_qos_manager *qm);
void apv_qm_deinit(apv_qos_manager *qm);

u32 apv_qm_get_timeout_value(apv_qos_manager *qm);
void apv_qm_check_rt_resource(apv_qos_manager *qm, apv_qos_data *data, int ctx_id);

void apv_qm_on(apv_qos_manager *qm, apv_qos_data *data, int ctx_id);
void apv_qm_off(apv_qos_manager *qm, int ctx_id);
void apv_qm_off_idle(apv_qos_manager *qm);

void apv_qm_data_update_ctx_mb(apv_qos_manager *qm, apv_qos_data *qos_data);
void apv_qm_data_update_framerate(apv_qos_manager *qm, apv_qos_data *qos_data,
		unsigned long ts_rate, unsigned long bufq_rate);

void apv_qm_data_update_priority(apv_qos_manager *qm, apv_qos_data *qos_data, int is_enc);
void apv_qm_data_update_op_rate(apv_qos_manager *qm, apv_qos_data *qos_data, unsigned long op_rate, int is_enc);
void apv_qm_data_update_user_prio(apv_qos_manager *qm, apv_qos_data *qos_data, int user_prio, int is_enc);

void apv_qos_data_init(apv_qos_data *qos_data);
void apv_qos_data_set_frame_mb(apv_qos_data *qos_data, unsigned int w, unsigned int h);
void apv_qos_data_set_rc_framerate(apv_qos_data *qos_data, unsigned long rc_framerate);
void apv_qos_data_set_sbwc(apv_qos_data *qos_data, bool is_sbwc);
void apv_qos_data_set_tile_num(apv_qos_data *qos_data, unsigned int tile_num);
void apv_qos_data_set_qos_ratio(apv_qos_data *qos_data, unsigned int qos_ratio);
void apv_qos_idle_worker(apv_qos_manager *qm);

static inline void apv_qm_set_idle(apv_qos_manager *qm, bool enable)
{
	qm->idle_enabled = enable;
}

static inline int apv_qos_data_get_prio(apv_qos_data *qos_data)
{
	return qos_data->prio;
}

#endif /* __APV_QOS_MANAGER_H */

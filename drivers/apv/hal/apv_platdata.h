/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/hal/apv_platdata.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_PLATDATA_H
#define __APV_PLATDATA_H __FILE__

#include <linux/device.h>
#include <linux/of.h>

#include "apv_regs_data.h"

#include "base/apv_mem_manager.h"
#include "helper/apv_qos_manager.h"

#define APV_MAX_DEFAULT_PARAM		100
#define APV_MAX_NUM_FREQ		10

typedef enum apv_hwacg_type {
	APV_HWACG_NONE			= 0,
	APV_HWACG_DRV_CTRL		= 1,
	APV_HWACG_HWFW_CTRL		= 2,
} apv_hwacg_type;

typedef struct apv_platdata {
	unsigned int ip_ver;

	unsigned int debug_mode;

	/* HWACG */
	apv_hwacg_type support_hwacg;

	/* Encoder default parameter */
	apv_enc_default_params enc_params;

	apv_mem_management_table mem_mgnt_table;
	apv_qos_management_table qos_mgnt_table;
} apv_platdata;

void apv_platdata_parse_dt(apv_platdata *pdata, struct device_node *np, struct device *device);

static inline apv_enc_default_params *apv_platdata_get_enc_params(apv_platdata *pdata)
{
	return &pdata->enc_params;
}

static inline apv_mem_management_table *apv_platdata_get_mem_table(apv_platdata *pdata)
{
	return &pdata->mem_mgnt_table;
}

static inline apv_qos_management_table *apv_platdata_get_qos_table(apv_platdata *pdata)
{
	return &pdata->qos_mgnt_table;
}

#endif /* __APV_PLATDATA_H */

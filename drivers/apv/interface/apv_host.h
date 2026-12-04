/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/interface/apv_host.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_HOST_H
#define __APV_HOST_H __FILE__

#include <linux/device.h>
#include <linux/mutex.h>

#include "apv_accessor.h"
#include "apv_ctx_dec.h"
#include "apv_ctx_enc.h"

#include "control/apv_scheduler.h"
#include "control/apv_task_cflush.h"
#include "control/apv_task_hw_init.h"
#include "control/apv_task_sys_init.h"
#include "hal/apv_api.h"
#include "hal/apv_platdata.h"
#include "hal/apv_pm.h"
#include "base/apv_mem_manager.h"
#include "base/apv_tile_composer.h"

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
#include <soc/samsung/exynos/exynos-s2mpu.h>
#endif

#define APV_NUM_DEC_INSTANCE 8
#define APV_NUM_ENC_INSTANCE 8
#define APV_NUM_INSTANCE 16

typedef enum apv_fw_status {
	APV_FW_NONE		= 0,
	APV_FW_ALLOC		= (1 << 0),
	APV_FW_LOADED		= (1 << 2),
	APV_FW_VERIFIED		= (1 << 3),
} apv_fw_status;

typedef struct apv_fw {
	unsigned int hw_info;
	unsigned int fw_date;
	size_t fw_size;
	apv_fw_status fw_status;
} apv_fw;

typedef struct apv_host {
	apv_accessor parent;

	struct device *device;

	apv_drm_regs drm_regs;
	apv_special_buf fw_buf;
	apv_fw fw;
	unsigned int apv_version;

	struct mutex host_mutex; /* for locking dctx & ectx */

	apv_ctx_dec dctx[APV_NUM_DEC_INSTANCE];
	apv_ctx_enc ectx[APV_NUM_ENC_INSTANCE];

	unsigned int dec_num_inst;
	unsigned int enc_num_inst;

	apv_scheduler *sched;
	apv_api *api;
	apv_tile_composer tile_composer;

	apv_task_hw_init task_hw_init;
	apv_task_sys_init task_sys_init;
	apv_task_cflush task_cflush;
} apv_host;

void apv_host_probe(apv_host *host, struct device *dev, void __iomem *base,
	void __iomem *base_drm,	apv_scheduler *sched, apv_api *api, struct mutex *mut,
	struct video_device *dec_vdev, struct video_device *enc_vdev,
	apv_mem_manager *mm, apv_qos_manager *qm, apv_platdata *p, apv_debugfs *d, apv_pm *pm);
void apv_host_remove(apv_host *host);

int apv_host_init(apv_host *host);
void apv_host_deinit(apv_host *host);

int apv_host_hw_sys_init_b(apv_host *host);
int apv_host_hw_init_only_b(apv_host *host);
int apv_host_cflush_b(apv_host *host);

apv_ctx_dec *apv_host_get_dctx(apv_host *host, const struct vb2_ops *ops);
apv_ctx_enc *apv_host_get_ectx(apv_host *host, const struct vb2_ops *ops, apv_platdata* pdata);

void apv_host_release_dctx(apv_host *host, apv_ctx_dec *ctx_dec);
void apv_host_release_ectx(apv_host *host, apv_ctx_enc *ctx_enc);

#endif /* __APV_HOST_H */

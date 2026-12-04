/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/hal/apv_api.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_API_H
#define __APV_API_H __FILE__

#include <linux/io.h>
#include <linux/mm.h>

#include "apv_pm.h"
#include "apv_regs_data.h"

#include "hal/apv_object.h"
#include "base/apv_special_buf.h"
#include "base/apv_utils.h"
#include "helper/apv_debugfs.h"
#include "helper/apv_memlog.h"
#include "helper/apv_watcher.h"

typedef struct apv_api {
	apv_object parent;

	void __iomem *regs_base;
	void __iomem *drm_regs_base;

	apv_watcher meerkat;
	apv_watcher idle_checker;
	apv_pm pm;

	apv_memlog *memlog;
} apv_api;

void apv_api_probe(apv_api *api, void __iomem *rb, void __iomem *rb_drm, struct device *device,
	apv_platdata *p, apv_debugfs *d, apv_memlog *mlog);
void apv_api_remove(apv_api *api);

static inline apv_pm *apv_api_get_pm(apv_api *api)
{
	return &api->pm;
}

void apv_api_set_cb(apv_api *api,
	void (*mk_cb)(unsigned long, const char *), unsigned long mk_cb_arg,
	void (*ic_cb)(unsigned long, const char *), unsigned long ic_cb_arg,
	void (*pm_cb)(unsigned long, const char *), unsigned long pm_cb_arg);

void apv_api_init(apv_api *api);
void apv_api_deinit(apv_api *api);

void apv_hw_init_s(apv_api *api, apv_drm_regs *drm);
int apv_hw_init_d(apv_api *api, apv_drm_regs *drm);

void apv_sys_init_s(apv_api *api, int ctx_id, apv_com_regs *com);
int apv_sys_init_d(apv_api *api, apv_com_regs *com);

void apv_cache_flush_s(apv_api *api, int ctx_id,  apv_com_regs *com);
int apv_cache_flush_d(apv_api *api, apv_com_regs *com);

void apv_open_instance_s(apv_api *api, int ctx_id,  apv_com_regs *com);
int apv_open_instance_d(apv_api *api, apv_com_regs *com);

void apv_close_instance_s(apv_api *api, int ctx_id,  apv_com_regs *com);
int apv_close_instance_d(apv_api *api, apv_com_regs *com);

void apv_dec_seq_s(apv_api *api, int ctx_id,  apv_com_regs *com, apv_dec_regs *dec);
int apv_dec_seq_d(apv_api *api, apv_com_regs *com, apv_dec_regs *dec);

void apv_enc_seq_s(apv_api *api, int ctx_id,  apv_com_regs *com, apv_enc_regs *enc);
int apv_enc_seq_d(apv_api *api, apv_com_regs *com, apv_enc_regs *enc);

void apv_dec_frame_s(apv_api *api, int ctx_id,  apv_com_regs *com, apv_dec_regs *dec);
int apv_dec_frame_d(apv_api *api, apv_com_regs *com, apv_dec_regs *dec);

void apv_enc_frame_s(apv_api *api, int ctx_id,  apv_com_regs *com, apv_enc_regs *enc);
int apv_enc_frame_d(apv_api *api, apv_com_regs *com, apv_enc_regs *enc);

#endif /* __APV_API_H */

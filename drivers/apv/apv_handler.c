// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/apv_handler.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_handler.h"
#include "apv_dev.h"

#include "interface/apv_accessor.h"
#include "interface/apv_ctx.h"
#include "interface/apv_ctx_dec.h"
#include "interface/apv_ctx_enc.h"
#include "interface/apv_host.h"
#include "hal/apv_regs_api.h"
#include "hal/apv_regs_data.h"
#include "base/apv_mem_manager.h"
#include "helper/apv_debug.h"
#include "helper/apv_debugfs.h"

void apv_handler_print_apv_info(unsigned long arg, struct seq_file *s)
{
	apv_dev *dev = (apv_dev *)arg;
	apv_host *host = &dev->host;
	apv_object *obj = (apv_object *)host;
	apv_pm *pm = apv_api_get_pm(&dev->api);
	apv_ctx *ctx;
	apv_ctx_dec *ctx_dec;
	apv_ctx_enc *ctx_enc;
	int i;

	apv_debug_enter();

	seq_puts(s, ">> APV device information\n");
	seq_printf(s, "[version] H/W: 0x%x, F/W: %d\n", obj->pdata->ip_ver, host->fw.fw_date);
	seq_printf(s, "[PM] power: %d, last_qos_level = %d\n",
			apv_pm_get_pwr_ref_cnt(pm), dev->qos_manager.last_qos_level);
	seq_printf(s, "[Debug Mode] %s\n", dev->pdata->debug_mode ? "enabled" : "disabled");
	seq_printf(s, "[Perf Boost] %s\n", obj->debugfs->perf_boost_mode ? "enabled" : "disabled");
	seq_printf(s, "[Host] num of dec inst: %d, num of enc inst: %d\n", host->dec_num_inst, host->enc_num_inst);

	seq_puts(s, ">> APV dec instance information\n");
	for (i = 0; i < APV_NUM_DEC_INSTANCE; i++) {
		ctx_dec = &host->dctx[i];
		ctx = (apv_ctx *)ctx_dec;

		if (apv_ctx_equal_state(ctx, APVINST_FREE))
			continue;

		seq_printf(s, "[CTX:DEC][id:%d][inst_id:%d][state:%d][fmt:%s] ",
			ctx->ctx_id, ctx->instance_id, ctx->state,
			ctx_dec->dst_img_info.fmt ? ctx_dec->dst_img_info.fmt->name : "undefined dst fmt");

		seq_printf(s, "[size:%dx%d][crop(whlt):%d %d %d %d] ",
			ctx_dec->dst_img_info.img_width, ctx_dec->dst_img_info.img_height,
			ctx_dec->dst_img_info.crop_width,ctx_dec->dst_img_info.crop_height,
			ctx_dec->dst_img_info.crop_left, ctx_dec->dst_img_info.crop_top);

		seq_printf(s, "[fps:%d][bufps:%d]\n",
			apv_fps_get_rate(&ctx->ts_fps),
			apv_bufps_get_rate(&ctx->srcq_fps));
	}

	seq_puts(s, ">> APV enc instance information\n");
	for (i = 0; i < APV_NUM_ENC_INSTANCE; i++) {
		ctx_enc = &host->ectx[i];
		ctx = (apv_ctx *)ctx_enc;

		if (apv_ctx_equal_state(ctx, APVINST_FREE))
			continue;

		seq_printf(s, "[CTX:ENC][id:%d][inst_id:%d][state:%d][fmt:%s] ",
			ctx->ctx_id, ctx->instance_id, ctx->state,
			ctx_enc->src_img_info.fmt ? ctx_enc->src_img_info.fmt->name : "undefined src fmt");

		seq_printf(s, "[size:%dx%d][crop(whlt):%d %d %d %d] ",
			ctx_enc->src_img_info.img_width, ctx_enc->src_img_info.img_height,
			ctx_enc->src_img_info.crop_width,ctx_enc->src_img_info.crop_height,
			ctx_enc->src_img_info.crop_left, ctx_enc->src_img_info.crop_top);

		seq_printf(s, "[fps:%d][bufps:%d]\n",
			apv_fps_get_rate(&ctx->ts_fps),
			apv_bufps_get_rate(&ctx->srcq_fps));
	}

	apv_debug_leave();
}

void apv_handler_meerkat(unsigned long arg, const char *fmt)
{
	apv_dev *dev = (apv_dev *)arg;
	apv_host *host = &dev->host;
	apv_accessor *accessor = (apv_accessor *)host;

	apv_debug_enter();

	apv_dump_info_n_stop_always(accessor->regs_base, fmt);

	apv_debug_leave();
}

void apv_handler_idle_checker(unsigned long arg, const char *fmt)
{
	apv_dev *dev = (apv_dev *)arg;

	apv_debug_enter();

#ifdef CONFIG_APV_USE_BUS_DEVFREQ
	apv_qos_idle_worker(&dev->qos_manager);
 #endif
	apv_debug_leave();
}

void apv_handler_pm_error(unsigned long arg, const char *fmt)
{
	apv_dev *dev = (apv_dev *)arg;
	apv_host *host = &dev->host;
	apv_accessor *accessor = (apv_accessor *)host;

	apv_debug_enter();

	apv_dump_info_n_stop_always(accessor->regs_base, fmt);

	apv_debug_leave();
}

int apv_handler_sysmmu_fault(struct iommu_domain *domain, struct device *device,
	unsigned long iova, int data, void *param)
{
	apv_dev *dev = (apv_dev *)param;
	apv_api *api = &dev->api;
	apv_sysmmu_regs sysmmu_regs;

	apv_debug_enter();

	if (apv_pm_get_pwr_ref_cnt(&api->pm) == 0) {
		apv_info("This is not an APV issue(not executed)\n");
		apv_debug_leave();
		return 0;
	}

	apv_regs_get_sysmmu_info(dev->sysmmu_base, &sysmmu_regs, data);

	if (sysmmu_regs.fault_status == 0) {
		apv_info("This is not an APV issue(fault status is zero)\n");
		apv_debug_leave();
		return 0;
	}

	if (sysmmu_regs.fault_info2.pmmu_id == 0 && sysmmu_regs.fault_info2.master_id < 2) {
		apv_info("This is not an APV issue(MFC or FG)\n");
		apv_debug_leave();
		return 0;
	}

	apv_err("APV PAGE FAULT at %#lx, AxID: %#x, PMMU ID: %#x, MASTER ID: %#x, STREAM ID: %#x\n",
			iova, sysmmu_regs.fault_axid, sysmmu_regs.fault_info2.pmmu_id,
			sysmmu_regs.fault_info2.master_id, sysmmu_regs.fault_info2.stream_id);

	apv_dump_info_n_stop_always(dev->regs_base, "APV PAGE FAULT\n");

	apv_debug_leave();
	return 0;
}

#if IS_ENABLED(CONFIG_EXYNOS_ITMON) || IS_ENABLED(CONFIG_EXYNOS_ITMON_V2)
int apv_handler_itmon_error(struct notifier_block *nb, unsigned long action, void *nb_data)
{
	apv_dev *dev;
	apv_platdata *pdata;
	struct itmon_notifier *itmon_info = nb_data;
	char name[10];
	size_t size;

	apv_debug_enter();

	dev = container_of(nb, struct apv_dev, itmon_nb);
	pdata = dev->pdata;

	if (IS_ERR_OR_NULL(itmon_info)) {
		apv_debug_leave();
		return NOTIFY_OK;
	}

	/*
	 * Node name is defined in bootloader
	 * port: M2M_D1 (FG, APV, MMU), M2M_D2 (APV only)
	 * master: APV_M0, 1, 3, 4, 5
	 * dest: M2M_P
	 */

	size = strlen("M2M_P");
	snprintf(name, size + 1, "M2M_P");

	if (itmon_info->dest &&
		strncmp(name, itmon_info->dest, size) == 0) {
		apv_info("[ITMON] dest is M2M_P!\n");
	}

	size = strlen("APV");
	snprintf(name, size + 1, "APV");

	if (itmon_info->master &&
		strncmp(name, itmon_info->master, size) == 0) {
		if (!dev->itmon_notified) {
			apv_err("[ITMON] dump APV information\n");
			dev->itmon_notified = 1;
			apv_dump_info_n_stop_debug_mode(dev->regs_base, pdata->debug_mode,
				"APV ITMON occured\n");
			apv_debug_leave();
			return NOTIFY_OK;
		} else {
			apv_err("[ITMON] APV notifier has already been called.\n");
		}
	}

	apv_debug_leave();
	return NOTIFY_BAD;
}
#endif

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
int apv_handler_s2mpu_fault(struct s2mpu_notifier_block *nb_block,
	struct s2mpu_notifier_info *nb_info)
{
	apv_dev *dev = NULL;
	apv_host *host = NULL;
	apv_accessor *accessor = NULL;

	apv_debug_enter();

	if (strncmp(APV_FW_BUF_NAME, nb_info->subsystem, strlen(APV_FW_BUF_NAME)) == 0) {
		dev = container_of(nb_block, apv_dev, apv_s2mpu_nb);
	} else {
		apv_debug_leave();
		return S2MPU_NOTIFY_OK;
	}

	if (!dev) {
		pr_err("There is no apv_dev\n");
		apv_debug_leave();
		return S2MPU_NOTIFY_BAD;
	}

	dev_err(dev->device, "apv_handler_s2mpu_fault: +\n");

	host = &dev->host;
	accessor = (apv_accessor *)host;

	apv_dump_info_n_stop_always(accessor->regs_base, "S2MPU fault occured\n");

	dev_err(dev->device, "apv_handler_s2mpu_fault: -\n");

	apv_debug_leave();
	return S2MPU_NOTIFY_BAD;
}
#endif
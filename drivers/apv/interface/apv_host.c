// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/interface/apv_host.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_host.h"

#include "hal/apv_regs_api.h"
#include "base/apv_mem_manager.h"
#include "base/apv_regs.h"

void apv_host_probe(apv_host *host, struct device *dev, void __iomem *base,
	void __iomem *base_drm, apv_scheduler *sched, apv_api *api, struct mutex *mut,
	struct video_device *dec_vdev, struct video_device *enc_vdev,
	apv_mem_manager *mm, apv_qos_manager *qm, apv_platdata *p, apv_debugfs *d, apv_pm *pm)
{
	int i;
	apv_accessor *accessor = (apv_accessor *)host;

	apv_debug_enter();

	apv_accessor_probe(accessor, dev, base, mm, qm, p, d, pm, false);

	host->device = dev;
	memset(&host->drm_regs, 0, sizeof(apv_drm_regs));

	host->fw.fw_status = APV_FW_NONE;

	for (i = 0; i < APV_NUM_DEC_INSTANCE; i++) {
		apv_ctx_dec_probe(&host->dctx[i], dev, base, sched, api, mut,
			i, APV_CODEC_TYPE_DEC, dec_vdev, mm, qm, p, d, pm);
	}
	host->dec_num_inst = 0;

	for (i = 0; i < APV_NUM_ENC_INSTANCE; i++) {
		apv_ctx_enc_probe(&host->ectx[i], dev, base, sched, api, mut, (i + APV_NUM_DEC_INSTANCE),
			APV_CODEC_TYPE_ENC, enc_vdev, mm, qm, p, d, pm, &host->tile_composer);
	}
	host->enc_num_inst = 0;

	host->sched = sched;
	host->api = api;

	apv_debug_leave();
}

void apv_host_remove(apv_host *host)
{
	int i;
	apv_accessor *accessor = (apv_accessor *)host;

	apv_debug_enter();

	apv_accessor_remove(accessor);

	for (i = 0; i < APV_NUM_DEC_INSTANCE; i++) {
		apv_ctx_dec_remove(&host->dctx[i]);
	}
	host->dec_num_inst = 0;

	for (i = 0; i < APV_NUM_ENC_INSTANCE; i++) {
		apv_ctx_enc_remove(&host->ectx[i]);
	}
	host->enc_num_inst = 0;

	host->fw.fw_status = APV_FW_NONE;

	apv_debug_leave();
}

int apv_host_init(apv_host *host)
{
	int ret = 0;
	apv_accessor *accessor = (apv_accessor *)host;
	apv_mem_manager *mm = (apv_mem_manager *)accessor->mem_manager;

	apv_debug_enter();

	ret = apv_alloc_common_context(mm, &accessor->ctx_buf);
	if (ret != 0) {
		apv_err("apv_alloc_common_context() failed.\n");
		apv_dump_info_n_stop_debug_mode(accessor->regs_base, 0,
			"apv_alloc_common_context() failed.\n");
		return ret;
	}

	accessor->com_regs.ctx_mem_info.context_mem_addr = accessor->ctx_buf.daddr;
	accessor->com_regs.ctx_mem_info.context_mem_size = accessor->ctx_buf.size;

	apv_debug(4, "[Context] daddr %#llx, size %zu\n",
		accessor->ctx_buf.daddr, accessor->ctx_buf.size);

	ret = apv_alloc_firmware(mm, &host->fw_buf);
	if (ret) {
		apv_err("Failed alloc firmware memory\n");
		apv_dump_info_n_stop_debug_mode(accessor->regs_base, 0,
			"Failed alloc firmware memory\n");
		goto err_alloc_fw;
	}
	host->fw.fw_status = APV_FW_ALLOC;

	ret = apv_load_firmware(mm, &host->fw_buf);
	if (ret < 0) {
		apv_err("Failed firmware loading\n");
		apv_dump_info_n_stop_debug_mode(accessor->regs_base, 0,
			"Failed firmware loading\n");
		goto err_load_fw;
	}
	host->fw.fw_size = ret;
	host->fw.fw_status = APV_FW_LOADED;

	host->drm_regs.fw0_base_addr = 0;
	host->drm_regs.fw1_base_addr = host->fw_buf.daddr;
	host->drm_regs.fw_sfr_security = APV_FW_SFR_SECURITY_NONSECURE;
	host->drm_regs.fw_sel = APV_FW_SEL_FW1_BASE_ADDR;

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
	ret = apv_verify_fw(&host->fw_buf, host->fw.fw_size);
	if (ret < 0) {
		apv_err("Failed firmware verification\n");
		apv_dump_info_n_stop_debug_mode(accessor->regs_base, 0,
			"Failed firmware verification\n");
		goto err_load_fw;
	}
	host->fw.fw_status = APV_FW_VERIFIED;
#endif

	mutex_init(&host->host_mutex);

	ret = apv_tile_composer_init(&host->tile_composer);
	if (ret) {
		apv_err("Failed tile composer init(%d)\n", ret);
		goto err_tile_composer_init;
	}

	apv_task_hw_init_init(&host->task_hw_init, -1, host->sched, host->api,
		APV_TASK_SYSTEM, APV_TASK_TYPE_HW_INIT);
	apv_task_hw_init_set_data(&host->task_hw_init, &host->drm_regs );

	apv_task_sys_init_init(&host->task_sys_init, -1, host->sched, host->api,
		APV_TASK_SYSTEM, APV_TASK_TYPE_SYS_INIT);
	apv_task_sys_init_set_data(&host->task_sys_init, &accessor->com_regs);

	apv_task_cflush_init(&host->task_cflush, -1, host->sched, host->api,
		APV_TASK_SYSTEM, APV_TASK_TYPE_CFLUSH);
	apv_task_cflush_set_data(&host->task_cflush, &accessor->com_regs);

	apv_debug_leave();

	return ret;

err_tile_composer_init:
	apv_release_verify_fw(&host->fw_buf);
err_load_fw:
	apv_release_firmware(mm, &host->fw_buf);
	host->fw.fw_status = APV_FW_NONE;
err_alloc_fw:
	apv_release_common_context(mm, &accessor->ctx_buf);

	return ret;
}

void apv_host_deinit(apv_host *host)
{
	int ret = 0;
	apv_accessor *accessor = (apv_accessor *)host;

	apv_debug_enter();

	apv_release_common_context(accessor->mem_manager, &accessor->ctx_buf);

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
	if (host->fw.fw_status == APV_FW_VERIFIED) {
		apv_release_verify_fw(&host->fw_buf);
		host->fw.fw_status = APV_FW_LOADED;
	}
#endif
	if ((host->fw.fw_status == APV_FW_LOADED) || (host->fw.fw_status == APV_FW_ALLOC)) {
		ret = apv_release_firmware(accessor->mem_manager, &host->fw_buf);
		host->fw.fw_status = APV_FW_NONE;
	}

	mutex_destroy(&host->host_mutex);

	apv_tile_composer_deinit(&host->tile_composer);

	apv_task_hw_init_deinit(&host->task_hw_init);
	apv_task_sys_init_deinit(&host->task_sys_init);
	apv_task_cflush_deinit(&host->task_cflush);

	apv_debug_leave();
}

int apv_host_hw_sys_init_b(apv_host *host)
{
	int ret = 0;
	apv_task_owner *owner = (apv_task_owner *)host;
	apv_accessor *accessor = (apv_accessor *)host;

	apv_debug_enter();

	owner->add_task((apv_task *)&host->task_hw_init);
	apv_debug(2, "added the hw_init task\n");

	apv_debug(2, "start waiting RET_FIRMWARE_STATUS\n");
	ret = owner->wait_task(owner, (apv_task *)&host->task_hw_init);
	if (ret == -1) {
		apv_err("HW_Init Time out\n");
		apv_dump_info_n_stop_always(accessor->regs_base, "HW_Init Time out\n");
	}
	apv_debug(2, "finished waiting RET_FIRMWARE_STATUS\n");

	owner->add_task((apv_task *)&host->task_sys_init);
	apv_debug(2, "added the sys_init task\n");

	apv_debug(2, "start waiting RET_SYS_INIT\n");
	ret = owner->wait_task(owner, (apv_task *)&host->task_sys_init);
	if (ret == -1) {
		apv_err("sys_init Time out\n");
		apv_dump_info_n_stop_always(accessor->regs_base, "sys_init Time out\n");
	}
	apv_debug(2, "finished waiting RET_SYS_INIT\n");

	host->fw.fw_date = accessor->com_regs.fw_version.all;
	host->apv_version = accessor->com_regs.apv_version;

	apv_debug_leave();
	return ret;
}

int apv_host_hw_init_only_b(apv_host *host)
{
	int ret = 0;
	apv_task_owner *owner = (apv_task_owner *)host;
	apv_accessor *accessor = (apv_accessor *)host;

	apv_debug_enter();

	owner->add_task((apv_task *)&host->task_hw_init);
	apv_debug(2, "added the hw_init task\n");

	apv_debug(2, "start waiting RET_FIRMWARE_STATUS\n");
	ret = owner->wait_task(owner, (apv_task *)&host->task_hw_init);
	if (ret == -1) {
		apv_err("HW_Init Time out\n");
		apv_dump_info_n_stop_always(accessor->regs_base, "HW_Init Time out\n");
	}
	apv_debug(2, "finished waiting RET_FIRMWARE_STATUS\n");

	apv_debug_leave();
	return ret;
}

int apv_host_cflush_b(apv_host *host)
{
	int ret = 0;
	apv_task_owner *owner = (apv_task_owner *)host;
	apv_accessor *accessor = (apv_accessor *)host;

	apv_debug_enter();

	owner->add_task((apv_task *)&host->task_cflush);
	apv_debug(2, "added the cflush task\n");

	apv_debug(2, "start waiting RET_CACHE_FLUSH\n");
	ret = owner->wait_task(owner, (apv_task *)&host->task_cflush);
	if (ret == -1) {
		apv_err("cflush Time out\n");
		apv_dump_info_n_stop_always(accessor->regs_base, "cflush Time out\n");
	}
	apv_debug(2, "finished waiting RET_CACHE_FLUSH\n");

	apv_debug_leave();
	return ret;
}

apv_ctx_dec *apv_host_get_dctx(apv_host *host, const struct vb2_ops *ops)
{
	apv_ctx_dec *ctx_dec = NULL;
	int i;
	int ret = 0;

	apv_debug_enter();

	apv_debug(8, "lock: host->host_mutex\n");
	mutex_lock(&host->host_mutex);

	for (i = 0; i < APV_NUM_DEC_INSTANCE; i++) {
		if (apv_ctx_equal_state((apv_ctx *)&host->dctx[i], APVINST_FREE)) {
			ctx_dec = &host->dctx[i];
			host->dec_num_inst++;
			break;
		}
	}

	apv_info("host->dec_num_inst = %d\n", host->dec_num_inst);

	if (i != APV_NUM_DEC_INSTANCE) {
		ret = apv_ctx_dec_init(ctx_dec, ops);
		if (ret) {
			host->dec_num_inst--;
			apv_err("Failed ctx_dec init(%d)\n", ret);
			ctx_dec = NULL;
		}
	}

	mutex_unlock(&host->host_mutex);
	apv_debug(8, "unlock: host->host_mutex\n");

	apv_debug_leave();
	return ctx_dec;
}

apv_ctx_enc *apv_host_get_ectx(apv_host *host, const struct vb2_ops *ops, apv_platdata* pdata)
{
	apv_ctx_enc *ctx_enc = NULL;
	int i;

	apv_debug_enter();

	apv_debug(8, "lock: host->host_mutex\n");
	mutex_lock(&host->host_mutex);

	for (i = 0; i < APV_NUM_ENC_INSTANCE; i++) {
		if (apv_ctx_equal_state((apv_ctx *)&host->ectx[i], APVINST_FREE)) {
			ctx_enc = &host->ectx[i];
			host->enc_num_inst++;
			break;
		}
	}

	apv_info("host->enc_num_inst = %d\n", host->enc_num_inst);

	if (i != APV_NUM_ENC_INSTANCE)
		apv_ctx_enc_init(ctx_enc, ops, apv_platdata_get_enc_params(pdata));

	mutex_unlock(&host->host_mutex);
	apv_debug(8, "unlock: host->host_mutex\n");

	apv_debug_leave();
	return ctx_enc;
}

void apv_host_release_dctx(apv_host *host, apv_ctx_dec *ctx_dec)
{
	apv_ctx *ctx = NULL;

	apv_debug_enter();

	apv_debug(8, "lock: host->host_mutex\n");
	mutex_lock(&host->host_mutex);

	ctx = (apv_ctx *)ctx_dec;

	ctx->close_inst_b(ctx);

	apv_ctx_dec_deinit(ctx_dec);
	apv_info("APV decoder [%d] is released.\n", apv_ctx_get_ctx_id(ctx));

	host->dec_num_inst--;

	apv_info("host->dec_num_inst = %d\n", host->dec_num_inst);

	mutex_unlock(&host->host_mutex);
	apv_debug(8, "unlock: host->host_mutex\n");

	apv_debug_leave();
}

void apv_host_release_ectx(apv_host *host, apv_ctx_enc *ctx_enc)
{
	apv_ctx *ctx = NULL;

	apv_debug_enter();

	apv_debug(8, "lock: host->host_mutex\n");
	mutex_lock(&host->host_mutex);

	ctx = (apv_ctx *)ctx_enc;

	ctx->close_inst_b(ctx);

	apv_ctx_enc_deinit(ctx_enc);
	apv_info("APV encoder [%d] is released.\n", apv_ctx_get_ctx_id(ctx));

	host->enc_num_inst--;

	apv_info("host->enc_num_inst = %d\n", host->enc_num_inst);

	mutex_unlock(&host->host_mutex);
	apv_debug(8, "unlock: host->host_mutex\n");

	apv_debug_leave();
}

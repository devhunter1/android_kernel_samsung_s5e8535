// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/hal/apv_api.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_api.h"
#include "apv_regs_api.h"

#include "helper/apv_memlog.h"
#include "helper/apv_debug.h"
#include "base/apv_regs_access.h"
#include "hal/apv_regs_api.h"

#define MEERKAT_NAME "apv_meerkat"
#define MEERKAT_TICK_INTERVAL 1000 /* ms */
#define MEERKAT_TICK_CNT 10

#define IDLE_CHECKER_NAME "apv_idle_checker"
#define IDLE_CHECKER_TICK_INTERVAL 1000 /* ms */
#define IDLE_CHECKER_TICK_CNT 5

void apv_api_probe(apv_api *api, void __iomem *rb, void __iomem *rb_drm, struct device *device,
	apv_platdata *p, apv_debugfs *d, apv_memlog *mlog)
{
	apv_debug_enter();

	api->regs_base = rb;
	api->drm_regs_base = rb_drm;

	apv_watcher_probe(&api->meerkat);
	apv_watcher_probe(&api->idle_checker);
	apv_pm_probe(&api->pm, device, p, d);

	apv_object_probe(&api->parent, p, d, &api->pm);

	api->memlog = mlog;

	apv_debug_leave();
}

void apv_api_remove(apv_api *api)
{
	apv_debug_enter();

	apv_object_remove(&api->parent);

	apv_watcher_remove(&api->meerkat);
	apv_watcher_remove(&api->idle_checker);
	apv_pm_remove(&api->pm);

	apv_debug_leave();
}

void apv_api_set_cb(apv_api *api,
	void (*mk_cb)(unsigned long, const char *), unsigned long mk_cb_arg,
	void (*ic_cb)(unsigned long, const char *), unsigned long ic_cb_arg,
	void (*pm_cb)(unsigned long, const char *), unsigned long pm_cb_arg)
{
	apv_watcher_set_cb(&api->meerkat, mk_cb, mk_cb_arg);
	apv_watcher_set_cb(&api->idle_checker, ic_cb, ic_cb_arg);
	apv_pm_set_cb(&api->pm, pm_cb, pm_cb_arg);
}

void apv_api_init(apv_api *api)
{
	apv_debug_enter();

	apv_watcher_init(&api->meerkat,
		MEERKAT_TICK_INTERVAL, MEERKAT_TICK_CNT, MEERKAT_NAME);
	apv_watcher_init(&api->idle_checker,
		IDLE_CHECKER_TICK_INTERVAL, IDLE_CHECKER_TICK_CNT, IDLE_CHECKER_NAME);
	apv_pm_init(&api->pm);

	apv_debug_leave();
}

void apv_api_deinit(apv_api *api)
{
	apv_debug_enter();

	apv_regs_clock_off(api->regs_base);

	apv_pm_deinit(&api->pm);
	apv_watcher_deinit(&api->idle_checker);
	apv_watcher_deinit(&api->meerkat);

	apv_debug_leave();
}

void apv_hw_init_s(apv_api *api, apv_drm_regs *drm)
{
	apv_debug_enter();

	apv_regs_set_base_addr(api->drm_regs_base, drm);

	apv_regs_reset(api->regs_base);

	apv_regs_set_base_addr(api->drm_regs_base, drm);

	apv_regs_risc_on(api->regs_base);

	/* Start the timeout watchdog */
	apv_watcher_start_tick(&api->meerkat);

	apv_debug_leave();
}

int apv_hw_init_d(apv_api *api, apv_drm_regs *drm)
{
	apv_object *obj = (apv_object *)api;
	apv_platdata *pdata = obj->pdata;
	unsigned int r2h_command;
	apv_debug_enter();

	r2h_command = apv_regs_get_int_reason(api->regs_base);
	apv_regs_clear_int(api->regs_base);

	if (r2h_command != APV_R2H_CMD_RET_FIRMWARE_STATUS) {
		apv_err("It's not the expected interrupt(%d)\n", r2h_command);
		apv_dump_info_n_stop_debug_mode(api->regs_base, pdata->debug_mode,
			"It's not the expected interrupt\n");
		apv_debug_leave();
		return -1;
	}

	apv_debug_leave();
	return 0;
}

void apv_sys_init_s(apv_api *api, int ctx_id, apv_com_regs *com)
{
	apv_debug_enter();

	apv_regs_clear_int(api->regs_base);

	apv_regs_sysinit_s_com_regs(api->regs_base, com);

	apv_regs_issue_command(api->regs_base, ctx_id, com->instance_id,
		APV_H2R_CMD_SYS_INIT, &(api->meerkat), &(api->idle_checker));

	apv_debug_leave();
}

int apv_sys_init_d(apv_api *api, apv_com_regs *com)
{
	apv_object *obj = (apv_object *)api;
	apv_platdata *pdata = obj->pdata;

	apv_debug_enter();

	apv_regs_sysinit_d_com_regs(api->regs_base, com);

	apv_regs_clear_int(api->regs_base);

	if (com->r2h_command != APV_R2H_CMD_RET_SYS_INIT) {
		apv_err("It's not the expected interrupt(%d) error_code: %d\n",
			com->r2h_command, com->error_code);
		apv_dump_info_n_stop_debug_mode(api->regs_base, pdata->debug_mode,
			"It's not the expected interrupt(%d)\n");
		apv_debug_leave();
		return -1;
	}

	if (com->apv_version != obj->pdata->ip_ver) {
		apv_err("APV H/W version mismatch (FW says (0x%x), DT says (0x%x))\n",
				com->apv_version, obj->pdata->ip_ver);
		apv_dump_info_n_stop_debug_mode(api->regs_base, pdata->debug_mode,
			"APV H/W version mismatch\n");
		apv_debug_leave();
		return -1;
	}

	apv_debug_leave();
	return com->error_code;
}

void apv_cache_flush_s(apv_api *api, int ctx_id, apv_com_regs *com)
{
	apv_debug_enter();

	apv_regs_clear_int(api->regs_base);

	apv_regs_issue_command(api->regs_base, ctx_id, com->instance_id,
		APV_H2R_CMD_CACHE_FLUSH, &(api->meerkat), &(api->idle_checker));

	apv_debug_leave();
}

int apv_cache_flush_d(apv_api *api, apv_com_regs *com)
{
	apv_object *obj = (apv_object *)api;
	apv_platdata *pdata = obj->pdata;

	apv_debug_enter();

	apv_regs_cache_flush_d_com_regs(api->regs_base, com);

	apv_regs_clear_int(api->regs_base);

	if (com->r2h_command != APV_R2H_CMD_RET_CACHE_FLUSH) {
		apv_err("It's not the expected interrupt(%d) error_code: %d\n",
			com->r2h_command, com->error_code);
		apv_dump_info_n_stop_debug_mode(api->regs_base, pdata->debug_mode,
			"It's not the expected interrupt\n");
		apv_debug_leave();
		return -1;
	}

	apv_debug_leave();
	return 0;
}

void apv_open_instance_s(apv_api *api, int ctx_id, apv_com_regs *com)
{
	apv_debug_enter();

	apv_regs_clear_int(api->regs_base);

	apv_regs_open_s_com_regs(api->regs_base, com);

	apv_regs_issue_command(api->regs_base, ctx_id, com->instance_id,
		APV_H2R_CMD_OPEN_INSTANCE, &(api->meerkat), &(api->idle_checker));

	apv_debug_leave();
}

int apv_open_instance_d(apv_api *api, apv_com_regs *com)
{
	apv_object *obj = (apv_object *)api;
	apv_platdata *pdata = obj->pdata;

	apv_debug_enter();

	apv_regs_open_d_com_regs(api->regs_base, com);

	apv_regs_clear_int(api->regs_base);

	if (com->r2h_command != APV_R2H_CMD_RET_OPEN_INSTANCE) {
		apv_err("It's not the expected interrupt(%d) error_code: %d\n",
			com->r2h_command, com->error_code);
		apv_dump_info_n_stop_debug_mode(api->regs_base, pdata->debug_mode,
			"It's not the expected interrupt\n");
		apv_debug_leave();
		return -1;
	}

	apv_debug_leave();
	return com->error_code;
}

void apv_close_instance_s(apv_api *api, int ctx_id, apv_com_regs *com)
{
	apv_debug_enter();

	apv_regs_clear_int(api->regs_base);

	apv_regs_close_s_com_regs(api->regs_base, com);

	apv_regs_issue_command(api->regs_base, ctx_id, com->instance_id,
		APV_H2R_CMD_CLOSE_INSTANCE, &(api->meerkat), &(api->idle_checker));

	apv_debug_leave();
}

int apv_close_instance_d(apv_api *api, apv_com_regs *com)
{
	apv_object *obj = (apv_object *)api;
	apv_platdata *pdata = obj->pdata;

	apv_debug_enter();

	apv_regs_close_d_com_regs(api->regs_base, com);

	apv_regs_clear_int(api->regs_base);

	if (com->r2h_command != APV_R2H_CMD_RET_CLOSE_INSTANCE) {
		apv_err("It's not the expected interrupt(%d) error_code: %d\n",
			com->r2h_command, com->error_code);
		apv_dump_info_n_stop_debug_mode(api->regs_base, pdata->debug_mode,
			"It's not the expected interrupt\n");
		apv_debug_leave();
		return -1;
	}

	apv_debug_leave();
	return com->error_code;
}

void apv_dec_seq_s(apv_api *api, int ctx_id, apv_com_regs *com, apv_dec_regs *dec)
{
	apv_object *obj = (apv_object *)api;
	apv_debugfs *debugfs = obj->debugfs;

	apv_debug_enter();

	apv_regs_clear_int(api->regs_base);

	apv_regs_seq_s_com_regs(api->regs_base, com);
	apv_regs_seq_s_dec_regs(api->regs_base, dec);

	if (debugfs->sfr_dump & APV_DUMP_DEC_SEQ_START)
		apv_dump_sfr(api->regs_base);

	apv_regs_issue_command(api->regs_base, ctx_id, com->instance_id,
		APV_H2R_CMD_SEQ_START, &(api->meerkat), &(api->idle_checker));

	apv_debug_leave();
}

static inline int __apv_seq_d(apv_api *api, apv_com_regs *com)
{
	apv_object *obj = (apv_object *)api;
	apv_platdata *pdata = obj->pdata;
	apv_debug_enter();

	apv_regs_seq_d_com_regs(api->regs_base, com);

	apv_regs_clear_int(api->regs_base);

	if ((com->r2h_command != APV_R2H_CMD_RET_SEQ_DONE)
			&& (com->r2h_command != APV_R2H_CMD_RET_ERROR)) {
		apv_err("It's not the expected interrupt(%d) error_code: %d\n",
			com->r2h_command, com->error_code);
		apv_dump_info_n_stop_debug_mode(api->regs_base, pdata->debug_mode,
			"It's not the expected interrupt\n");
		apv_debug_leave();
		return -1;
	}

	if (com->instance_id != com->ret_instance_id) {
		apv_err("instance_id mismatch (%d != %d)\n", com->instance_id, com->ret_instance_id);
		apv_dump_info_n_stop_debug_mode(api->regs_base, pdata->debug_mode,
			"instance_id mismatch\n");
		apv_debug_leave();
		return -2;
	}

	apv_debug_leave();
	return com->error_code;
}

int apv_dec_seq_d(apv_api *api, apv_com_regs *com, apv_dec_regs *dec)
{
	int ret = 0;

	apv_debug_enter();

	apv_regs_seq_d_dec_regs(api->regs_base, dec);

	ret = __apv_seq_d(api, com);

	apv_debug_leave();
	return ret;
}

void apv_enc_seq_s(apv_api *api, int ctx_id, apv_com_regs *com, apv_enc_regs *enc)
{
	apv_object *obj = (apv_object *)api;
	apv_debugfs *debugfs = obj->debugfs;

	apv_debug_enter();

	apv_regs_clear_int(api->regs_base);

	apv_regs_seq_s_com_regs(api->regs_base, com);
	apv_regs_seq_s_enc_regs(api->regs_base, enc);

	if ((api->memlog->sfr_enable) &&
		(api->memlog->debugfs->logging_option & APV_LOG_MEM_SFR_DUMP))
		memlog_do_dump(api->memlog->sfr_obj, MEMLOG_LEVEL_INFO);

	if (debugfs->sfr_dump & APV_DUMP_ENC_SEQ_START)
		apv_dump_sfr(api->regs_base);

	apv_regs_issue_command(api->regs_base, ctx_id, com->instance_id,
		APV_H2R_CMD_SEQ_START, &(api->meerkat), &(api->idle_checker));

	apv_debug_leave();
}

int apv_enc_seq_d(apv_api *api, apv_com_regs *com, apv_enc_regs *enc)
{
	int ret = 0;

	apv_debug_enter();

	apv_regs_seq_d_enc_regs(api->regs_base, enc);

	ret = __apv_seq_d(api, com);

	apv_debug_leave();
	return ret;
}

void apv_dec_frame_s(apv_api *api, int ctx_id, apv_com_regs *com, apv_dec_regs *dec)
{
	apv_object *obj = (apv_object *)api;
	apv_debugfs *debugfs = obj->debugfs;

	apv_debug_enter();

	apv_regs_clear_int(api->regs_base);

	apv_regs_frame_s_com_regs(api->regs_base, com);
	apv_regs_frame_s_dec_regs(api->regs_base, dec);

	if ((debugfs->sfr_dump & APV_DUMP_DEC_NAL_START) ||
		(debugfs->sfr_dump & APV_DUMP_DEC_NAL_START_FIRST))
		apv_dump_sfr(api->regs_base);

	if (debugfs->sfr_dump & APV_DUMP_DEC_NAL_START_FIRST)
		debugfs->sfr_dump &= ~APV_DUMP_DEC_NAL_START_FIRST;

	apv_regs_issue_command(api->regs_base, ctx_id, com->instance_id,
		APV_H2R_CMD_FRAME_START, &(api->meerkat), &(api->idle_checker));

	apv_debug_leave();
}

int apv_dec_frame_d(apv_api *api, apv_com_regs *com, apv_dec_regs *dec)
{
	apv_object *obj = (apv_object *)api;
	apv_platdata *pdata = obj->pdata;

	apv_debug_enter();

	apv_regs_frame_d_com_regs(api->regs_base, com);
	apv_regs_frame_d_dec_regs(api->regs_base, dec);

	dec->p_data.error_code = com->error_code;

	apv_regs_clear_int(api->regs_base);

	if ((com->r2h_command != APV_R2H_CMD_RET_FRAME_DONE)
		&& (com->r2h_command != APV_R2H_CMD_RET_ERROR)) {
		apv_err("It's not the expected interrupt(%d) error_code: %d\n",
			com->r2h_command, com->error_code);
		apv_dump_info_n_stop_debug_mode(api->regs_base, pdata->debug_mode,
			"It's not the expected interrupt\n");
		apv_debug_leave();
		return -1;
	}

	apv_debug_leave();
	return com->error_code;
}

void apv_enc_frame_s(apv_api *api, int ctx_id, apv_com_regs *com, apv_enc_regs *enc)
{
	apv_object *obj = (apv_object *)api;
	apv_debugfs *debugfs = obj->debugfs;

	apv_debug_enter();

	apv_regs_clear_int(api->regs_base);

	apv_regs_frame_s_com_regs(api->regs_base, com);
	apv_regs_frame_s_enc_regs(api->regs_base, enc);

	if ((debugfs->sfr_dump & APV_DUMP_ENC_NAL_START) ||
		(debugfs->sfr_dump & APV_DUMP_ENC_NAL_START_FIRST))
		apv_dump_sfr(api->regs_base);

	if (debugfs->sfr_dump & APV_DUMP_ENC_NAL_START_FIRST)
		debugfs->sfr_dump &= ~APV_DUMP_ENC_NAL_START_FIRST;

	apv_regs_issue_command(api->regs_base, ctx_id, com->instance_id,
		APV_H2R_CMD_FRAME_START, &(api->meerkat), &(api->idle_checker));

	apv_debug_leave();
}

int apv_enc_frame_d(apv_api *api, apv_com_regs *com, apv_enc_regs *enc)
{
	apv_object *obj = (apv_object *)api;
	apv_platdata *pdata = obj->pdata;
	apv_regression *regression = &obj->debugfs->regression;

	apv_debug_enter();

	apv_regs_frame_d_com_regs(api->regs_base, com);
	apv_regs_frame_d_enc_regs(api->regs_base, enc);

	enc->p_data.error_code = com->error_code;

	apv_regs_clear_int(api->regs_base);

	if ((com->r2h_command != APV_R2H_CMD_RET_FRAME_DONE)
			&& (com->r2h_command != APV_R2H_CMD_RET_ERROR)
			&& (com->r2h_command != APV_R2H_CMD_RET_FRAME_ABORT)) {
		apv_err("It's not the expected interrupt(%d) error_code: %d\n",
			com->r2h_command, com->error_code);
		apv_dump_info_n_stop_debug_mode(api->regs_base, pdata->debug_mode,
			"It's not the expected interrupt\n");
		apv_debug_leave();
		return -1;
	}

	if (regression->option)
		apv_save_enc_regression_result(api->regs_base, regression);

	apv_debug_leave();
	return com->error_code;
}

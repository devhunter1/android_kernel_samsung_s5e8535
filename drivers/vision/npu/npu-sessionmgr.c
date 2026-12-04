/*
 * Samsung Exynos SoC series NPU driver
 *
 * Copyright (c) 2017 Samsung Electronics Co., Ltd.
 *              http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "npu-sessionmgr.h"
#include "npu-hw-device.h"
#include "npu-log.h"
#include "npu-system.h"
#include "npu-device.h"
#if IS_ENABLED(CONFIG_NPU_DD_GOVERNOR)
#include "include/npu-config.h"
#endif

#if IS_ENABLED(CONFIG_NPU_USE_DTM_EMODE)
extern atomic_t npu_dtm_session_cnt;
#endif

int npu_sessionmgr_probe(struct npu_sessionmgr *sessionmgr)
{
	int i = 0, ret = 0;
	mutex_init(&sessionmgr->mlock);

	for (i = 0; i < NPU_MAX_SESSION; i++)
		sessionmgr->session[i] = NULL;
	atomic_set(&sessionmgr->session_cnt, 0);
#if IS_ENABLED(CONFIG_NPU_USE_HW_DEVICE)
	for (i = 0; i < NPU_MAX_SESSION; i++)
		sessionmgr->unified_id_map_cnt[i] = 0;

	ret = npu_util_bitmap_init(&sessionmgr->unified_id_map, "unified_bitmap", NPU_MAX_SESSION);
	if (ret)
		probe_err("npu_util_bitmap_init failed(%d)\n", ret);
#endif

	INIT_LIST_HEAD(&sessionmgr->active_session_list);
	mutex_init(&sessionmgr->active_list_lock);
#if IS_ENABLED(CONFIG_NPU_DD_GOVERNOR)
	atomic_set(&sessionmgr->queue_cnt, 0);
	hash_init(sessionmgr->model_info_hash_head);
	npu_sessionmgr_init_vars(sessionmgr);
#endif

	exynos_pm_qos_add_request(&sessionmgr->npu_qos_req_mif_for_bw, PM_QOS_BUS_THROUGHPUT, 0);
	exynos_pm_qos_add_request(&sessionmgr->npu_qos_req_int_for_bw, PM_QOS_DEVICE_THROUGHPUT, 0);

	return ret;
}
#if IS_ENABLED(CONFIG_NPU_DD_GOVERNOR)
int npu_sessionmgr_release(struct npu_sessionmgr *sessionmgr)
{
	struct npu_model_info_hash *h;
	struct hlist_node *tmp;
	int i;
	hash_for_each_safe(sessionmgr->model_info_hash_head, i, tmp, h, hlist) {
		hash_del(&h->hlist);
		kfree(h);
	}
	return 0;
}

int npu_reduce_mif_all_session(struct npu_sessionmgr *sessionmgr)
{
	int i;
	struct vs4l_param param;

	mutex_lock(&sessionmgr->mlock);
	/*Search and reduce MIF from all sessions */
	for (i = 0; i < NPU_MAX_SESSION; i++) {
		if (!sessionmgr->session[i])
			continue;
		param.target = NPU_S_PARAM_QOS_MIF;
		param.offset = NPU_QOS_DEFAULT_VALUE;
		npu_qos_param_handler(sessionmgr->session[i], &param);
		param.target = NPU_S_PARAM_QOS_INT;
		param.offset = NPU_QOS_DEFAULT_VALUE;
		npu_qos_param_handler(sessionmgr->session[i], &param);
	}
	mutex_unlock(&sessionmgr->mlock);
	return 0;
}
#endif
int npu_sessionmgr_open(struct npu_sessionmgr *sessionmgr)
{
	int i = 0, ret = 0;

	for (i = 0; i < NPU_MAX_SESSION; i++)
		sessionmgr->unified_id_map_cnt[i] = 0;

	npu_util_bitmap_zero(&sessionmgr->unified_id_map);
	return ret;
}

/*
int npu_sessionmgr_close(struct npu_sessionmgr *sessionmgr)
{
	int ret = 0;


	return ret;
}

int npu_sessionmgr_start(struct npu_sessionmgr *sessionmgr)
{
	int ret = 0;

	return ret;
}

int npu_sessionmgr_stop(struct npu_sessionmgr *sessionmgr)
{
	int ret = 0;

	return ret;
}
*/

int npu_sessionmgr_regID(struct npu_sessionmgr *sessionmgr, struct npu_session *session)
{
	int ret = 0;
	u32 index;

	if (unlikely(!sessionmgr)) {
		npu_err("Failed to get sessionmgr\n");
		return -EINVAL;
	}

	mutex_lock(&sessionmgr->mlock);

	for (index = 0; index < NPU_MAX_SESSION; index++) {
		if (!sessionmgr->session[index]) {
			sessionmgr->session[index] = session;
			session->uid = index;
			atomic_inc(&sessionmgr->session_cnt);
#if IS_ENABLED(CONFIG_NPU_USE_DTM_EMODE)
			atomic_set(&npu_dtm_session_cnt, atomic_read(&sessionmgr->session_cnt));
#endif
			break;
		}
	}

	mutex_unlock(&sessionmgr->mlock);
	session->global_lock = &sessionmgr->mlock;

	if (index >= NPU_MAX_SESSION)
		return -ENOSPC;

	mutex_lock(&sessionmgr->active_list_lock);
	list_add_tail(&session->active_session, &sessionmgr->active_session_list);
	mutex_unlock(&sessionmgr->active_list_lock);

	return ret;
}

int npu_sessionmgr_unregID(struct npu_sessionmgr *sessionmgr, struct npu_session *session)
{
	struct npu_session *cur, *next;

	mutex_lock(&sessionmgr->active_list_lock);
	list_for_each_entry_safe(cur, next, &sessionmgr->active_session_list, active_session) {
		if (cur == session) {
			list_del(&cur->active_session);
			break;
		}
	}
	mutex_unlock(&sessionmgr->active_list_lock);

	mutex_lock(&sessionmgr->mlock);
	sessionmgr->session[session->uid] = NULL;
	atomic_dec(&sessionmgr->session_cnt);
#if IS_ENABLED(CONFIG_NPU_USE_DTM_EMODE)
	atomic_set(&npu_dtm_session_cnt, atomic_read(&sessionmgr->session_cnt));
#endif
	mutex_unlock(&sessionmgr->mlock);

	return 0;
}

int npu_sessionmgr_set_unifiedID(struct npu_session *session)
{
	int i = 0, ret = 0, id = -1;
	struct npu_sessionmgr *sessionmgr;

	sessionmgr = session->cookie;
	mutex_lock(&sessionmgr->mlock);

	for (i = 0; i < NPU_MAX_SESSION; i++) {
		if (sessionmgr->session[i]) {
			if ((sessionmgr->session[i]->uid != session->uid) &&
					(sessionmgr->session[i]->unified_op_id == session->unified_op_id)) {
				session->unified_id = sessionmgr->session[i]->unified_id;
				id = sessionmgr->session[i]->unified_id;
				sessionmgr->unified_id_map_cnt[id]++;
				npu_info("reuse unified id = %d\n", session->unified_id);
				break;
			}
		}
	}

	if (id == -1) {
		id = npu_util_bitmap_set_region(&sessionmgr->unified_id_map, 1);
		if (id <= -1) {
			npu_err("Failed to allocate unified bitmap\n");
			ret = id;
			mutex_unlock(&sessionmgr->mlock);
			return ret;
		}
		session->unified_id = id;
		sessionmgr->unified_id_map_cnt[id] = 1;
		npu_info("create unified id = %d\n", session->unified_id);
	}
	mutex_unlock(&sessionmgr->mlock);

	return ret;
}

void npu_sessionmgr_unset_unifiedID(struct npu_session *session)
{
	struct npu_sessionmgr *sessionmgr;

	sessionmgr = session->cookie;

	if (session->ss_state & BIT(NPU_SESSION_STATE_SET_UNIFIED_ID)) {
		mutex_lock(&sessionmgr->mlock);

		sessionmgr->unified_id_map_cnt[session->unified_id]--;
		if (sessionmgr->unified_id_map_cnt[session->unified_id]) {
			mutex_unlock(&sessionmgr->mlock);
			return;
		}

		npu_util_bitmap_clear_region(&sessionmgr->unified_id_map, session->unified_id, 1);

		mutex_unlock(&sessionmgr->mlock);
	}
}

int npu_sessionmgr_dump(struct npu_sessionmgr *sessionmgr, bool need_lock)
{
	int ret = 0;
	struct npu_device *device;
	struct npu_vertex *vertex;
	struct npu_system *system;
	struct npu_hw_device **hwdev_list = get_hwdev_list();
	const u32 hwdev_num = get_hwdev_num();

	SESSION_CALL_STACK;

	if (!sessionmgr) {
		npu_session_log("no sessionmgr\n");
		ret = -EINVAL;
		return ret;
	}

	npu_session_log("------------------------------------------------\n");

	device = container_of(sessionmgr, struct npu_device, sessionmgr);
	vertex = &device->vertex;
	system = &device->system;

	if (need_lock)
		mutex_lock(&sessionmgr->mlock);

	npu_session_log("<DEVICE>\n");
	npu_session_log("\tdevice state[0x%lx] err_state[0x%lx]\n", device->state, device->err_state);
	npu_session_log("------------------------------------------------\n");

	npu_session_log("<HW DEVICE>\n");
	for (int i = 0; i < hwdev_num; i++) {
		struct npu_hw_device *hwdev = hwdev_list[i];
		if (!hwdev)
			continue;

		npu_session_log("\t[%s]\n", hwdev->name);
		npu_session_log("\t\t status[0x%x] boot_cnt[%d] init_cnt[%d]\n",
			hwdev->status, atomic_read(&hwdev->boot_cnt.refcount), atomic_read(&hwdev->init_cnt.refcount));
	}
	npu_session_log("------------------------------------------------\n");

	npu_session_log("<SYSTEM>\n");
	npu_session_log("\tresume_steps[0x%lx] resume_soc_steps[0x%lx]\n",
		system->resume_steps, system->resume_soc_steps);

	if (is_kpi_mode_enabled(true)) {
		npu_session_log("\tBoost Mode[%u]\n", npu_get_perf_mode());
	}
	npu_session_log("------------------------------------------------\n");

	npu_session_log("<VERTEX>\n");
	npu_session_log("\topen_cnt[%u] start_cnt[%u]\n",
		atomic_read(&vertex->open_cnt.refcount), atomic_read(&vertex->start_cnt.refcount));
	npu_session_log("------------------------------------------------\n");

#if IS_ENABLED(CONFIG_NPU_AFM)
	{
		struct npu_afm *afm = system->afm;
		npu_session_log("<AFM>\n");
		npu_session_log("\tafm state[0x%x] ocp_warn_status[0x%x] restore_status[0x%x]\n",
			atomic_read(&afm->afm_state), atomic_read(&afm->ocp_warn_status), atomic_read(&afm->restore_status));
		npu_session_log("------------------------------------------------\n");
	}
#endif

	npu_session_log("<SESSION>\n");
	npu_session_log("\tsession_cnt[%d]\n", atomic_read(&sessionmgr->session_cnt));
	npu_session_log("\t ------------------------------------------------------------------------------------------------------------------------------------------\n");
	npu_session_log("\t                 module name                   uid  fid  p_tgid  tgid   pid   vctx_state  ss_state  bootupERRhand  parent     current \n");
	npu_session_log("\t ------------------------------------------------------------------------------------------------------------------------------------------\n");

	for (int i = 0; i < NPU_MAX_SESSION; i++) {
		struct npu_session *sess;
		struct npu_vertex_ctx *vctx;
		struct npu_queue *queue;
		sess = sessionmgr->session[i];

		if (!sess)
			continue;

		if (sess->hids == NPU_HWDEV_ID_NONE)
			continue;

		vctx = &sess->vctx;
		queue = &vctx->queue;

		npu_session_log(
			"\t%45s %3u  %3u   %5u  %5u %5u     0x%04x     0x%04lx        %1d %15s %15s\n",
			sess->model_name,
			sess->uid, sess->frame_id, sess->p_tgid, sess->tgid, sess->pid,
			vctx->state, sess->ss_state, sess->is_bootup_error_handling_called,
			sess->p_comm, sess->comm
		);
		npu_session_log("\t ------------------------------------------------------------------------------------------------------------------------------------------\n");
	}

	for (int i = 0; i < NPU_MAX_SESSION; i++) {
		struct npu_session *sess;
		struct npu_vertex_ctx *vctx;
		struct npu_queue *queue;
		sess = sessionmgr->session[i];

		if (!sess)
			continue;

		if (sess->hids == NPU_HWDEV_ID_NONE)
			continue;

		vctx = &sess->vctx;
		queue = &vctx->queue;

		npu_session_log("\t[IN/OUT QUEUE] of session[%2u]\n", sess->uid);
		for (int j = 0; j < NPU_MAX_QUEUE; j += 8) {
			npu_session_log("\t\t[%2d][0x%08lx/0x%08lx]\t[%2d][0x%08lx/0x%08lx]\t[%2d][0x%08lx/0x%08lx]\t[%2d][0x%08lx/0x%08lx]\n",
					j, queue->inqueue[j].state, queue->otqueue[j].state, 		j+1, queue->inqueue[j+1].state, queue->otqueue[j+1].state,
					j+2, queue->inqueue[j+2].state, queue->otqueue[j+2].state, 	j+3, queue->inqueue[j+3].state, queue->otqueue[j+3].state);
			npu_session_log("\t\t[%2d][0x%08lx/0x%08lx]\t[%2d][0x%08lx/0x%08lx]\t[%2d][0x%08lx/0x%08lx]\t[%2d][0x%08lx/0x%08lx]\n",
					j+4, queue->inqueue[j+4].state, queue->otqueue[j+4].state,	j+5, queue->inqueue[j+5].state, queue->otqueue[j+5].state,
					j+6, queue->inqueue[j+6].state, queue->otqueue[j+6].state,	j+7, queue->inqueue[j+7].state, queue->otqueue[j+7].state);
		}
		npu_session_log("\t\t--------------------------------------------------------------------------------------------------------------\n");
	}

	npu_session_log("------------------------------------------------\n");

	if (need_lock)
		mutex_unlock(&sessionmgr->mlock);

	return ret;
}

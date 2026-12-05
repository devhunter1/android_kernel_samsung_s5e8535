// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series VPS driver
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *	http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/vmalloc.h>

#include "pablo-vps-interface.h"
#include "pablo-vps-graph.h"
#include "pablo-vps.h"
#include "pablo-hw-api-vps.h"
#include "pablo-vps-debug.h"
#include "pablo-irq.h"
#include "pablo-vps-profile.h"

int vps_interface_send_cmd(struct vps_dev *vps, struct message *msg, struct command *cmd);

static void vps_interface_send_intr(struct vps_interface *interface)
{
	ktime_t start_time, now;
	s64 elapsed_ms;

	start_time = ktime_get();

	while (vps_mbox_get_h2v_intr_normal(interface->sfr)) {
		usleep_range(10, 50);

		now = ktime_get();
		elapsed_ms = ktime_ms_delta(now, start_time);

		if (elapsed_ms > VPS_INTR_CLR_TIMEOUT_MSEC) {
			vps_err("Timeout waiting for interrupt clear\n");
			break;
		}
	}

	vps_mbox_gen_h2v_intr_normal(interface->sfr);
}

static irqreturn_t vps_interface_response_isr(int irq, void *data)
{
	struct vps_dev *vps = data;
	struct vps_interface *interface = vps->interface;

	if (test_bit(VPS_DEV_OFF, &vps->state))
		return IRQ_HANDLED;

	vps_mbox_clear_v2h_intr_response(interface->sfr);
	wake_up_interruptible(&interface->wait);

	return IRQ_HANDLED;
}

static int vps_interface_response_avail(struct vps_dev *vps)
{
	struct vps_interface *interface = vps->interface;
	struct message msg;

	return mbx_ipc_peek_msg(VPS_MBOX_BASE((void *)interface->mbox_addr),
				&interface->mbox_hdr->v2hctrl[MAILBOX_V2HCTRL_RESPONSE], &msg);
}

static int vps_interface_send_process(struct vps_dev *vps, struct vps_job *job,
				      struct vps_msgid_info *msgid_info)
{
	struct vps_interface *interface = vps->interface;
	struct vps_jobmgr *jobmgr = job->jobmgr;
	struct message msg = { 0 };
	int mid;
	int ret = 0;

	mid = vps_msgid_issue(&interface->msgid_pool, msgid_info);
	if (mid < 0) {
		vps_err("failed to get msg id\n");
		return mid;
	}

	msg.command = msgid_info->cmd;
	msg.length = (u32)sizeof(struct command);
	msg.mid = mid;

	memcpy(&job->msg, &msg, sizeof(struct message));

	queue_delayed_work(jobmgr->wq, &job->dwork, msecs_to_jiffies(job->timeout));
	mod_timer(&vps->timer, jiffies + VPS_TIMEOUT);

	if (!test_bit(VPS_DEV_RUN, &vps->state))
		vps_dvfs_cancel_dwork(&vps->dvfs_ctrl);

	vps_dvfs_set_queue(&vps->dvfs_ctrl, job->scenario);

	ret = vps_interface_send_cmd(vps, &msg, &job->cmd);
	if (ret)
		vps_err("failed to send cmd(ret:%d)\n", ret);

	return ret;
}

static int vps_interface_resend_cmd(struct vps_ctx *ctx)
{
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_jobmgr *jobmgr = &vps->jobmgr;
	struct vps_job *wait_job;
	struct vps_msgid_info msgid_info = { 0 };
	int ret = 0;

	wait_job = vps_job_peek(jobmgr, JOB_STATE_WAIT);
	if (!wait_job) {
		vps_err("failed to peek job(cnt:%d)\n", vps_job_count(jobmgr, JOB_STATE_WAIT));
		ret = -ENODATA;
		goto err;
	}

	vps_job_trans(jobmgr, wait_job, JOB_STATE_QUEUED);

	msgid_info.cmd = wait_job->msg.command;
	msgid_info.gid = wait_job->graph->id;
	msgid_info.jid = wait_job->id;
	msgid_info.data = (void *)ctx;

	vps_dbg("oid(0x%x) jid(%d) priority(%d) n_param(%d) timeout(%d) queued_job(%d)\n",
		wait_job->cmd.c.process.oid, wait_job->cmd.c.process.fid,
		wait_job->cmd.c.process.priority, wait_job->cmd.c.process.n_param,
		wait_job->timeout, vps_job_count(jobmgr, JOB_STATE_QUEUED));

	ret = vps_interface_send_process(vps, wait_job, &msgid_info);
	if (ret)
		vps_err("failed to send cmd(ret:%d)\n", ret);

err:
	return ret;
}

static void vps_interface_cancel_done(struct vps_ctx *ctx, struct vps_msgid_info *msgid_info,
				      enum err_cmnd_response res)
{
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_interface *interface = vps->interface;
	struct vps_jobmgr *jobmgr = &vps->jobmgr;
	struct vps_job *job;

	vps_job_lock(jobmgr);
	job = vps_job_peek_by_id(jobmgr, msgid_info->jid, JOB_STATE_QUEUED);
	if (!job) {
		vps_err("failed to peek job(cnt:%d) by id(%d)\n",
			vps_job_count(jobmgr, JOB_STATE_QUEUED), msgid_info->jid);
		goto err;
	}

	if (res == -ERR_PROC_CASIP_KERNEL) {
		vps_err("job(%d) timed out(%d); cannot cancel while running\n", job->id,
			job->timeout);
		goto err;
	}

	if (!res)
		vps_err("job(%d) timeout(%d) exceeded and the job was canceled\n", job->id,
			job->timeout);

	vps_buffer_done(ctx, job->buf_index, VPS_BUF_FLAG_JOB_TIMEOUT);
	cancel_delayed_work_sync(&job->dwork);

	/* destroy msgid issued for buf_queue */
	vps_msgid_destroy(&interface->msgid_pool, job->msg.mid);

	vps_job_trans(jobmgr, job, JOB_STATE_FREE);
	if (!vps_job_count(&vps->jobmgr, JOB_STATE_QUEUED))
		clear_bit(VPS_DEV_RUN, &vps->state);

err:
	vps_job_unlock(jobmgr);
}

static void vps_interface_process_done(struct vps_ctx *ctx, struct vps_msgid_info *msgid_info,
				       enum err_cmnd_response res)
{
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_jobmgr *jobmgr = &vps->jobmgr;
	struct vps_job *done_job;
	int buf_state, ret;

	vps_job_lock(jobmgr);
	done_job = vps_job_peek_by_id(jobmgr, msgid_info->jid, JOB_STATE_QUEUED);
	if (!done_job) {
		vps_err("failed to peek job(cnt:%d) by id(%d)\n",
			vps_job_count(jobmgr, JOB_STATE_QUEUED), msgid_info->jid);
		goto err;
	}

	if (res)
		buf_state = VB2_BUF_STATE_ERROR;
	else if (done_job->is_expired)
		buf_state = VPS_BUF_FLAG_JOB_TIMEOUT;
	else
		buf_state = VB2_BUF_STATE_DONE;

	vps_buffer_done(ctx, done_job->buf_index, buf_state);
	vps_job_trans(jobmgr, done_job, JOB_STATE_FREE);

	cancel_delayed_work_sync(&done_job->dwork);

	if (vps_job_count(jobmgr, JOB_STATE_WAIT)) {
		ret = vps_interface_resend_cmd(ctx);
		if (ret) {
			vps_err("failed to resend cmd(ret:%d)\n", ret);
			goto err;
		}
	} else if (!vps_job_count(jobmgr, JOB_STATE_QUEUED)) {
		if (test_bit(VPS_DEV_RUN, &vps->state)) {
			vps_dvfs_queue_dwork(&vps->dvfs_ctrl);
			clear_bit(VPS_DEV_RUN, &vps->state);
		}
	}

err:
	vps_job_unlock(jobmgr);
}

static int vps_interface_cmd_done(struct vps_dev *vps, int mid, enum err_cmnd_response res)
{
	struct vps_interface *interface = vps->interface;
	struct vps_ctx *ctx;
	struct vps_msgid_info *msgid_info;
	u32 ret = 0;

	msgid_info = vps_msgid_get(&interface->msgid_pool, mid);
	if (!msgid_info) {
		vps_err("failed to get msgid with mid(%d)\n", mid);
		return -ENODATA;
	}

	ctx = (struct vps_ctx *)msgid_info->data;
	if (!ctx) {
		vps_err("failed to get ctx from msgid_info\n");
		return -ENODATA;
	}

	vps_dbg("cmd(%s) mid(%d) jid(%d) oid(%d) res(%d)\n", cmd_str[msgid_info->cmd], mid,
		msgid_info->jid, msgid_info->gid, res);

	switch (msgid_info->cmd) {
	case COMMAND_LOAD:
	case COMMAND_UNLOAD:
	case COMMAND_PURGE:
	case COMMAND_PROFILE_CTL:
		vps->ctrls_ret = res;
		wake_up_interruptible(&vps->ctrls_wait);
		break;
	case COMMAND_CANCEL:
		vps_interface_cancel_done(ctx, msgid_info, res);
		break;
	case COMMAND_PROCESS:
		vps_profile_end(msgid_info->gid, PROFILE_TYPE_DRIVER_PROCESS_CMD);
		vps_interface_process_done(ctx, msgid_info, res);
		break;
	case COMMAND_FW_TEST:
		break;
	default:
		break;
	}

	vps_msgid_destroy(&interface->msgid_pool, mid);

	wake_up(&vps->wait);
	wake_up(&ctx->wait);

	return ret;
}

static int vps_interface_get_result(struct vps_dev *vps, int *ret_mid)
{
	struct vps_interface *interface = vps->interface;
	int ret = 0, channel;
	struct message msg;
	struct command cmd;
	ulong mbox_addr = interface->mbox_addr;

	/* TODO: adding channel by priority if it needed */
	channel = MAILBOX_V2HCTRL_RESPONSE;

	ret = mbx_ipc_get_msg(VPS_MBOX_BASE((void *)mbox_addr),
			      &interface->mbox_hdr->v2hctrl[channel], &msg);
	if (ret <= 0)
		goto err_msg;

	ret = mbx_ipc_get_cmd(VPS_MBOX_BASE((void *)mbox_addr),
			      &interface->mbox_hdr->v2hctrl[channel], &msg, &cmd);
	if (ret)
		goto err_msg;

	if (msg.command == COMMAND_DONE) {
		*ret_mid = msg.mid;
		ret = -ERR_NO_ERR;
	} else if (msg.command == COMMAND_NDONE) {
		struct vps_msgid_info *msgid_info = vps_msgid_get(&interface->msgid_pool, msg.mid);
		*ret_mid = msg.mid;
		vps_err("%s NDONE. oid(0x%x) mid(%d) fid(%d) error(%u/0x%04x)\n",
			cmd_str[msgid_info->cmd], msgid_info->gid, msg.mid, cmd.c.ndone.fid,
			-cmd.c.ndone.error, -cmd.c.ndone.error);
		ret = cmd.c.ndone.error;
	} else {
		vps_err("invalid msg.command: (%d)\n", msg.command);
		ret = -EINVAL;
		*ret_mid = ret;
		goto err_msg;
	}

	return ret;

err_msg:
	vps_err("failed to get mailbox message from mbox_addr (ret:%d)\n", ret);

	return ret;
}

static int vps_interface_rsp_thr_fn(void *data)
{
	struct vps_dev *vps = data;
	struct vps_interface *interface = vps->interface;
	int mid, res, ret = 0;
	struct vps_jobmgr *jobmgr = &vps->jobmgr;

	while (!kthread_should_stop()) {
		wait_event_interruptible(interface->wait,
					 kthread_should_stop() | vps_interface_response_avail(vps));
		del_timer_sync(&vps->timer);

		if (kthread_should_stop())
			break;

		/* response from firmware COMMAND_* result */
		res = vps_interface_get_result(vps, &mid);

		ret = vps_interface_cmd_done(vps, mid, res);
		if (ret) {
			vps_err("failed to process cmd. mid(%d), res(%d)\n", mid, res);
			return ret;
		}

		if (vps_job_count(jobmgr, JOB_STATE_QUEUED))
			mod_timer(&vps->timer, jiffies + VPS_TIMEOUT);
	}

	return ret;
}

static irqreturn_t vps_interface_report_isr(int irq, void *data)
{
	struct vps_dev *vps = data;
	struct vps_interface *interface = vps->interface;
	struct workqueue_struct *wq = interface->wq;
	struct work_struct *work_report = &interface->work_report;

	vps_mbox_clear_v2h_intr_report(interface->sfr);

	if (wq)
		queue_work(wq, work_report);

	return IRQ_HANDLED;
}

static irqreturn_t (*vps_isr_list[VPS_IRQ_MAX])(int, void *) = {
	/* The host AP can receive up to 5 interrupts from the VCPU. */
	vps_interface_response_isr, vps_interface_report_isr, NULL, NULL, NULL
};

static void vps_interface_print_info(struct vps_dev *vps)
{
	struct vps_interface *interface = vps->interface;
	ulong mbox_addr = interface->mbox_addr;

	vps_info("=============  interface mbox hdr =============\n");
	vps_info("mbox_hdr: 0x%pK\n", interface->mbox_hdr);
	vps_info("mbox_hdr.host_signature: 0x%x\n", interface->mbox_hdr->host_signature);
	vps_info("mbox_hdr.fw_signature: 0x%x\n", interface->mbox_hdr->fw_signature);
	vps_info("sfr: 0x%pK\n", interface->sfr);
	vps_info("addr: 0x%lX\n", VPS_MBOX_BASE((mbox_addr)));
}

int vps_interface_send_cmd(struct vps_dev *vps, struct message *msg, struct command *cmd)
{
	int ret = 0;
	struct vps_interface *interface = vps->interface;
	struct mailbox_ctrl *ctrl;
	u32 intr_type = MAILBOX_V2HCTRL_RESPONSE;
	ulong mbox_addr = interface->mbox_addr;

	interface->mbox_hdr->log_level = vps_debug_get_fw_level();

	if (msg->command == COMMAND_PROCESS) {
		set_bit(VPS_DEV_RUN, &vps->state);
		vps_profile_start(cmd->c.process.oid, PROFILE_TYPE_DRIVER_PROCESS_CMD);
	}
	ctrl = &interface->mbox_hdr->h2vctrl[intr_type];

	mutex_lock(&interface->lock);
	ret = mbx_ipc_put(VPS_MBOX_BASE((void *)mbox_addr), ctrl, msg, cmd);
	if (ret)
		goto err;

	vps->ctrls_ret = ERR_RETURN_MAX;

	vps_interface_send_intr(interface);
	mutex_unlock(&interface->lock);

	vps_dbg("payload(0x%x) mid(%d) command(%s)\n", cmd->payload, msg->mid,
		cmd_str[msg->command]);

	if (msg->command != COMMAND_PROCESS && msg->command != COMMAND_CANCEL &&
	    msg->command != COMMAND_PWR_DN) {
		if (!wait_event_interruptible_timeout(vps->ctrls_wait,
						      vps->ctrls_ret != ERR_RETURN_MAX,
						      VPS_LOAD_UNLOAD_TIMEOUT)) {
			vps_err("load or unload cmd timeout(ret:%d)\n", vps->ctrls_ret);
			return -ERR_DD_LOAD_UNLOAD_TIMEOUT;
		}
		ret = vps->ctrls_ret;
	}

	return ret;
err:
	switch (ret) {
	case -ERESOURCE:
		vps_warn("No space left on mailbox : ret = %d\n", ret);
		break;
	default:
		vps_err("mbx_ipc_put err with %d\n", ret);
		break;
	}
	mutex_unlock(&interface->lock);

	return ret;
}

static void vps_interface_get_report(struct work_struct *data)
{
	struct vps_interface *interface;
	char *base;
	size_t size;
	u32 wptr, rptr, sgmt_len;
	char buf[BUFSIZE - 1] = "\0";
	struct mailbox_ctrl *ctrl;
	ulong mbox_addr;

	interface = container_of(data, struct vps_interface, work_report);

	if (interface->mbox_hdr == NULL)
		return;

	mbox_addr = interface->mbox_addr;

	ctrl = &(interface->mbox_hdr->v2hctrl[MAILBOX_V2HCTRL_REPORT]);
	wptr = ctrl->wptr;
	rptr = ctrl->rptr;
	sgmt_len = ctrl->sgmt_len;
	base = VPS_MAILBOX_GET_CTRL(VPS_MBOX_BASE((void *)mbox_addr), ctrl->sgmt_ofs);

	if (wptr < rptr) { /* When wptr circled a time */
		while (rptr != 0) {
			if ((sgmt_len - rptr) >= BUFSIZE) {
				size = BUFSIZE - 1;
				memcpy_fromio(buf, base + LINE_TO_SGMT(sgmt_len, rptr), size);
				rptr += size;
			} else {
				size = sgmt_len - rptr;
				memcpy_fromio(buf, base + LINE_TO_SGMT(sgmt_len, rptr), size);
				rptr = 0;
			}
			vps_raw("%s", buf);
			buf[0] = '\0';
		}
	}

	while (wptr != rptr) {
		if ((wptr - rptr) > BUFSIZE - 1) {/* need more memcpy from io */
			size = BUFSIZE - 1;
			memcpy_fromio(buf, base + LINE_TO_SGMT(sgmt_len, rptr), size);
			rptr += size;
		} else {
			size = wptr - rptr;
			memcpy_fromio(buf, base + LINE_TO_SGMT(sgmt_len, rptr), size);
			rptr = wptr;
		}
		vps_raw("%s", buf);
		buf[0] = '\0';
	}
	interface->mbox_hdr->v2hctrl[MAILBOX_V2HCTRL_REPORT].rptr = wptr;
}

static int vps_interface_probe(struct vps_dev *vps)
{
	struct device *dev = vps->dev;
	struct vps_interface *interface;
	struct work_struct *work_report;
	struct workqueue_struct *wq;
	int irq_num = vps->irq_num;
	int i, ret = 0;

	vps_dbg("\n");

	if (check_null(vps))
		return -EINVAL;

	interface = devm_kzalloc(dev, sizeof(struct vps_interface), GFP_KERNEL);
	if (IS_ERR_OR_NULL(interface)) {
		vps_err("failed to alloc interface\n");
		ret = -ENOMEM;
		goto err_alloc_interface;
	}

	if (!vps->regs_base[MBOX_SFR] || !vps->regs_base[MBOX_HEADER]) {
		vps_err("mailbox regs_base is null\n");
		ret = -ENOMEM;
		goto err_regs_base;
	}

	vps_msgid_init(&interface->msgid_pool);
	interface->sfr = vps->regs_base[MBOX_SFR];
	interface->mbox_hdr = vps->regs_base[MBOX_HEADER];
	interface->vps = vps;
	work_report = &interface->work_report;

	for (i = 0; i < irq_num; i++) {
		if (vps_isr_list[i] == NULL)
			continue;
		ret = devm_request_irq(dev, vps->irq[i], vps_isr_list[i], IRQF_TRIGGER_HIGH,
				       "exynos-vps", vps);
		if (ret) {
			dev_err(dev, "failed to request threaded_irq(irq:%d, ret:%d)\n", i, ret);
			ret = -ENOMEM;
			goto err_req_irq;
		}

		pablo_set_affinity_irq(vps->irq[i], true);
	}

	wq = alloc_workqueue("vps_get_report", WQ_UNBOUND | __WQ_ORDERED, 0);
	if (!wq) {
		vps_err("err in alloc_worqueue.\n");
		ret = -ENOMEM;
		goto err_alloc_wq;
	}

	interface->wq = wq;

	mutex_init(&interface->lock);
	INIT_WORK(work_report, vps_interface_get_report);

	vps->interface = interface;

	return ret;

err_alloc_wq:
err_req_irq:
	while (i-- > 0) {
		if (vps_isr_list[i] == NULL)
			continue;
		pablo_set_affinity_irq(vps->irq[i], false);
		devm_free_irq(vps->dev, vps->irq[i], vps);
	}
err_regs_base:
	devm_kfree(dev, interface);
err_alloc_interface:

	return ret;
}

static void vps_interface_set_mbox_addr(struct vps_interface *interface, ulong addr)
{
	vps_dbg("\n");

	interface->mbox_addr = addr;
}

static void vps_interface_set_mbox_hdr(struct vps_interface *interface, u32 pm_dva, u32 pm_size,
				       u32 dm_dva, u32 dm_size)
{
	struct mailbox_hdr *header;

	vps_dbg("\n");

	header = interface->mbox_hdr;

	header->casip_info.pm_addr = pm_dva;
	header->casip_info.pm_size = pm_size;

	header->casip_info.dm_addr = dm_dva;
	header->casip_info.dm_size = dm_size;
}

static void vps_interface_set_mbox_dva(struct vps_interface *interface, u32 mbox_dva, u32 dva_size)
{
	struct mailbox_hdr *header;

	header = interface->mbox_hdr;

	header->use_mbox_dva.dva_addr = mbox_dva;
	header->use_mbox_dva.dva_size = dva_size;
}

static int vps_interface_open(struct vps_dev *vps, struct vps_ctx *ctx)
{
	struct vps_interface *interface = vps->interface;
	struct vps_hw *vps_hw = vps->vps_hw;
	int ret = 0;

	vps_dbg("\n");

	if (vps_hw->pb_mbox_addr.pb && vps_hw->pb_mbox_addr.kva) {
		vps_interface_set_mbox_addr(interface, vps_hw->pb_mbox_addr.kva);
		vps_interface_set_mbox_dva(interface, vps_hw->pb_mbox_addr.dva,
					   vps_hw->pb_mbox_addr.cma_size);
	} else
		vps_interface_set_mbox_addr(interface, (ulong)vps->regs_base[MBOX_BUF]);

	if (!vps_hw->pb_casip_bin[CASIP_PM].pb || !vps_hw->pb_casip_bin[CASIP_DM].pb) {
		vps_err("casip bin data is NULL\n");
		return -EINVAL;
	}

	vps_interface_set_mbox_hdr(interface, vps_hw->pb_casip_bin[CASIP_PM].dva,
				   vps_hw->pb_casip_bin[CASIP_PM].pb->size,
				   vps_hw->pb_casip_bin[CASIP_DM].dva,
				   vps_hw->pb_casip_bin[CASIP_DM].pb->size);

	ret = mailbox_init(vps->regs_base[MBOX_HEADER]);
	if (ret) {
		vps_err("error(%d) in mailbox_init\n", ret);
		vps_interface_print_info(vps);
		return ret;
	}

	init_waitqueue_head(&interface->wait);
	interface->thread = kthread_run(vps_interface_rsp_thr_fn, vps, "vps_response_thread_fn");
	if (IS_ERR_OR_NULL(interface->thread)) {
		ret = PTR_ERR(interface->thread);
		vps_err("failed to run kthread(ret:%d)\n", ret);
		return ret;
	}

	return ret;
}

static int vps_interface_close(struct vps_dev *vps, struct vps_ctx *ctx)
{
	struct vps_interface *interface = vps->interface;
	struct work_struct *work_report;
	struct workqueue_struct *wq;

	vps_info("\n");

	if (check_null(interface))
		return -EINVAL;

	work_report = &interface->work_report;
	wq = interface->wq;

	kthread_stop(interface->thread);
	wake_up_interruptible(&interface->wait);

	if (likely(interface->mbox_hdr))
		mailbox_deinit();

	queue_work(wq, work_report);
	if (wq) {
		if (work_pending(work_report))
			cancel_work_sync(work_report);

		flush_workqueue(wq);
	}

	return 0;
}

static int vps_interface_remove(struct vps_dev *vps)
{
	struct vps_interface *interface = vps->interface;
	struct workqueue_struct *wq = interface->wq;
	struct device *dev = vps->dev;
	int i, irq_num;

	irq_num = vps->irq_num;

	for (i = 0; i < irq_num; i++) {
		if (vps_isr_list[i] == NULL)
			continue;
		pablo_set_affinity_irq(vps->irq[i], false);
		devm_free_irq(dev, vps->irq[i], vps);
	}

	vps_msgid_init(&interface->msgid_pool);

	destroy_workqueue(wq);

	devm_kfree(dev, interface);

	return 0;
}

const struct vps_interface_ops vps_interface_ops = {
	.probe = vps_interface_probe,
	.open = vps_interface_open,
	.close = vps_interface_close,
	.remove = vps_interface_remove,
	.send_cmd = vps_interface_send_cmd,
	.send_process = vps_interface_send_process,
	.resend_cmd = vps_interface_resend_cmd,
};

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
struct pkt_vps_interface_ops pkt_vps_interface_ops = {
	.send_cmd = vps_interface_send_cmd,
	.send_process = vps_interface_send_process,
	.resend_cmd = vps_interface_resend_cmd,
	.send_intr = vps_interface_send_intr,
	.response_isr = vps_interface_response_isr,
	.cmd_done = vps_interface_cmd_done,
	.get_result = vps_interface_get_result,
	.report_isr = vps_interface_report_isr,
	.print_info = vps_interface_print_info,
	.get_report = vps_interface_get_report,
	.response_avail = vps_interface_response_avail,
	.interface_probe = vps_interface_probe,
	.set_mbox_addr = vps_interface_set_mbox_addr,
	.set_mbox_hdr = vps_interface_set_mbox_hdr,
	.set_mbox_dva = vps_interface_set_mbox_dva,
	.interface_open = vps_interface_open,
	.interface_close = vps_interface_close,
	.interface_remove = vps_interface_remove,
};

struct pkt_vps_interface_ops *pablo_kunit_get_vps_interface(void)
{
	return &pkt_vps_interface_ops;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_vps_interface);
#endif

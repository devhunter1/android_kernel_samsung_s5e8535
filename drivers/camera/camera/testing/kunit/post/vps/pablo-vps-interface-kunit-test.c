// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/kthread.h>
#include <linux/kernel.h>
#include <linux/delay.h>
#include <kunit/device.h>

#include "pablo-kunit-test.h"
#include "pablo-vps-interface.h"
#include "pablo-vps-graph.h"
#include "pablo-vps.h"
#include "pablo-hw-api-vps.h"
#include "pablo-vps-debug.h"
#include "pablo-mailbox-ipc.h"

#define MSG_ID		1
#define PARAM_NUM	1
#define GRAPH_ID	2
#define PAYLOAD_DVA	0xffff0000
#define TEST_SIZE	0x100
#define WRITE_PTR	0x80
#define TEST_IRQ	155
#define BUF_INDEX	0
#define JOB_ID		3

static struct pablo_vps_test_ctx {
	struct vps_dev vps;
	struct vps_ctx ctx;
	struct vb2_queue vbq;
} pkt_ctx;

static struct pkt_vps_interface_ops *pkt_ops;

static void pablo_vps_interface_send_cmd_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct command load_cmd = { 0 };
	struct message msg;
	int test_result;

	load_cmd.c.load.oid = GRAPH_ID;
	load_cmd.c.load.n_param = PARAM_NUM;
	load_cmd.payload = PAYLOAD_DVA;
	load_cmd.length = sizeof(struct vps_param) * load_cmd.c.load.n_param;

	msg.mid = MSG_ID;
	msg.command = COMMAND_PROCESS;
	msg.length = (u32)sizeof(struct command);

	test_result = pkt_ops->send_cmd(vps, &msg, &load_cmd);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void tmp_callback_fn(u32 freq)
{
	pr_info("freq : %u\n", freq);
}

static void pablo_vps_interface_send_process_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_ctx *ctx = &pkt_ctx.ctx;
	struct message msg;
	struct vps_job *job = NULL;
	struct vps_graph *graph;
	struct vps_dvfs_ctrl *dvfs_ctrl = &vps->dvfs_ctrl;
	struct device_node *of_node;
	struct vps_msgid_info msgid_info = { 0 };
	int test_result;

	msgid_info.cmd = COMMAND_PROCESS;

	of_node = kunit_kzalloc(test, sizeof(*of_node), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, of_node);

	test_result = vps_dvfs_init(dvfs_ctrl, of_node, tmp_callback_fn);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	vps_debug_set_en_dvfs(0);
	test_result = vps_dvfs_start(dvfs_ctrl);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	job = vps_job_get(&vps->jobmgr, JOB_STATE_FREE);
	graph = vps_graph_add(&ctx->graphmgr, GRAPH_ID, 0, &test_result);
	KUNIT_EXPECT_EQ(test, test_result, 0);
	job->msg.command = COMMAND_PROCESS;
	job->graph = graph;
	vps_job_put(&vps->jobmgr, job, JOB_STATE_WAIT);

	test_result = pkt_ops->send_process(vps, job, &msgid_info);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	job = vps_job_get(&vps->jobmgr, JOB_STATE_FREE);
	job->graph = graph;
	memcpy(&job->msg, &msg, sizeof(struct message));
	vps_job_put(&vps->jobmgr, job, JOB_STATE_WAIT);

	test_result = pkt_ops->send_process(vps, job, &msgid_info);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	vps_dvfs_stop(dvfs_ctrl);

	kunit_kfree(test, of_node);
}

static void pablo_vps_interface_resend_cmd_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_ctx *ctx = &pkt_ctx.ctx;
	struct vps_interface *interface = vps->interface;
	struct command load_cmd = { 0 };
	struct mailbox_ctrl *ctrl;
	struct message msg;
	struct vps_job *job;
	struct vps_graph *graph;
	struct vps_dvfs_ctrl *dvfs_ctrl = &vps->dvfs_ctrl;
	struct device_node *of_node;
	int test_result;

	load_cmd.c.load.oid = GRAPH_ID;
	load_cmd.c.load.n_param = PARAM_NUM;
	load_cmd.payload = PAYLOAD_DVA;
	load_cmd.length = sizeof(struct vps_param) * load_cmd.c.load.n_param;

	msg.mid = MSG_ID;
	msg.command = COMMAND_PROCESS;
	msg.length = (u32)sizeof(struct command);

	ctrl = &interface->mbox_hdr->h2vctrl[MAILBOX_V2HCTRL_RESPONSE];

	of_node = kunit_kzalloc(test, sizeof(*of_node), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, of_node);

	test_result = vps_dvfs_init(dvfs_ctrl, of_node, tmp_callback_fn);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	vps_debug_set_en_dvfs(0);
	test_result = vps_dvfs_start(dvfs_ctrl);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	test_result = pkt_ops->resend_cmd(ctx);
	KUNIT_EXPECT_EQ(test, test_result, -ENODATA);

	job = vps_job_get(&vps->jobmgr, JOB_STATE_FREE);
	graph = vps_graph_add(&ctx->graphmgr, GRAPH_ID, 0, &test_result);
	KUNIT_EXPECT_EQ(test, test_result, 0);
	job->msg.command = COMMAND_PROCESS;
	job->graph = graph;
	vps_job_put(&vps->jobmgr, job, JOB_STATE_WAIT);

	test_result = pkt_ops->resend_cmd(ctx);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	job = vps_job_get(&vps->jobmgr, JOB_STATE_FREE);
	job->graph = graph;
	memcpy(&job->msg, &msg, sizeof(struct message));
	vps_job_put(&vps->jobmgr, job, JOB_STATE_WAIT);

	test_result = pkt_ops->resend_cmd(ctx);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	vps_dvfs_stop(dvfs_ctrl);

	kunit_kfree(test, of_node);
}

static void pablo_vps_interface_send_intr_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_interface *interface = vps->interface;

	pkt_ops->send_intr(interface);
}

static enum thread_status {
	THR_NOT_STARTED = 0,
	THR_RUNNING,
	THR_WAIT_DONE,
} thr_state;
static bool wake_req;
static int vps_interface_rsp_thr_fn(void *data)
{
	struct vps_dev *vps = data;
	struct vps_interface *interface = vps->interface;

	thr_state = THR_RUNNING;

	wait_event_interruptible(interface->wait, kthread_should_stop() | READ_ONCE(wake_req));

	thr_state = THR_WAIT_DONE;

	return 0;
}

static void pablo_vps_interface_response_isr_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_interface *interface = vps->interface;
	int test_result;

	thr_state = THR_NOT_STARTED;
	wake_req = false;

	init_waitqueue_head(&interface->wait);

	interface->thread = kthread_run(vps_interface_rsp_thr_fn, vps, "vps_response_thread_fn");
	KUNIT_ASSERT_FALSE(test, IS_ERR(interface->thread));

	while (thr_state != THR_RUNNING)
		usleep_range(1000, 5000);

	WRITE_ONCE(wake_req, true);

	test_result = pkt_ops->response_isr(TEST_IRQ, vps);
	KUNIT_EXPECT_EQ(test, test_result, IRQ_HANDLED);

	kthread_stop(interface->thread);
	KUNIT_EXPECT_EQ(test, thr_state, THR_WAIT_DONE);
}

static void pablo_vps_interface_cmd_done_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_ctx *ctx = &pkt_ctx.ctx;
	struct vps_interface *interface = vps->interface;
	struct vps_msgid_info msgid_info = { 0 };
	struct vb2_v4l2_buffer *vbuf;
	struct vps_job *done_job;
	int mid;
	int res = 0;
	int test_result;

	ctx->vbq = &pkt_ctx.vbq;

	vbuf = kunit_kzalloc(test, sizeof(struct vb2_v4l2_buffer), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, vbuf);

	ctx->vbq->bufs = kunit_kzalloc(test, sizeof(struct vb2_buffer), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, ctx->vbq->bufs);

	ctx->vbq->bufs[BUF_INDEX] = &vbuf->vb2_buf;

	init_waitqueue_head(&vps->wait);
	init_waitqueue_head(&ctx->wait);

	msgid_info.cmd = COMMAND_PROCESS;
	msgid_info.data = (void *)ctx;

	mid = vps_msgid_issue(&interface->msgid_pool, &msgid_info);
	KUNIT_EXPECT_GE(test, mid, 0);

	test_result = pkt_ops->cmd_done(vps, mid, res);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	msgid_info.cmd = COMMAND_CANCEL;
	msgid_info.data = (void *)ctx;

	mid = vps_msgid_issue(&interface->msgid_pool, &msgid_info);
	KUNIT_EXPECT_GE(test, mid, 0);

	res = 0;
	test_result = pkt_ops->cmd_done(vps, mid, res);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	done_job = vps_job_get(&vps->jobmgr, JOB_STATE_FREE);
	done_job->is_expired = true;
	vps_job_put(&vps->jobmgr, done_job, JOB_STATE_QUEUED);

	msgid_info.cmd = COMMAND_CANCEL;
	msgid_info.data = (void *)ctx;
	msgid_info.jid = done_job->id;

	mid = vps_msgid_issue(&interface->msgid_pool, &msgid_info);
	KUNIT_EXPECT_GE(test, mid, 0);

	res = -ERR_PROC_CASIP_KERNEL;
	test_result = pkt_ops->cmd_done(vps, mid, res);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	msgid_info.cmd = COMMAND_UNLOAD;
	msgid_info.data = (void *)ctx;

	init_waitqueue_head(&vps->ctrls_wait);

	mid = vps_msgid_issue(&interface->msgid_pool, &msgid_info);
	KUNIT_EXPECT_GE(test, mid, 0);

	test_result = pkt_ops->cmd_done(vps, mid, res);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	msgid_info.cmd = COMMAND_LOAD;
	msgid_info.data = (void *)ctx;

	mid = vps_msgid_issue(&interface->msgid_pool, &msgid_info);
	KUNIT_EXPECT_GE(test, mid, 0);

	test_result = pkt_ops->cmd_done(vps, mid, res);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	msgid_info.cmd = COMMAND_PROFILE_CTL;
	msgid_info.data = (void *)ctx;

	mid = vps_msgid_issue(&interface->msgid_pool, &msgid_info);
	KUNIT_EXPECT_GE(test, mid, 0);

	test_result = pkt_ops->cmd_done(vps, mid, res);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	kunit_kfree(test, ctx->vbq->bufs);
	kunit_kfree(test, vbuf);
}

static void pablo_vps_interface_response_avail_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_interface *interface = vps->interface;
	ulong mbox_addr = interface->mbox_addr;
	struct command load_cmd = { 0 };
	struct mailbox_ctrl *ctrl;
	struct message msg;
	int test_result;

	msg.mid = MSG_ID + 1;
	msg.command = COMMAND_DONE;
	msg.length = (u32)sizeof(struct command);

	ctrl = &interface->mbox_hdr->v2hctrl[MAILBOX_V2HCTRL_RESPONSE];
	test_result = mbx_ipc_put(VPS_MBOX_BASE((void *)mbox_addr), ctrl, &msg, &load_cmd);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	test_result = pkt_ops->response_avail(vps);
	KUNIT_EXPECT_EQ(test, test_result, (int)sizeof(struct message));
}

static void pablo_vps_interface_get_result_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_interface *interface = vps->interface;
	ulong mbox_addr = interface->mbox_addr;
	struct vps_msgid_info msgid_info = { 0 };
	struct command cmd = { 0 };
	struct mailbox_ctrl *ctrl;
	struct message msg;
	int test_result;
	int mid;

	msg.mid = MSG_ID + 1;
	msg.command = COMMAND_DONE;
	msg.length = (u32)sizeof(struct command);

	ctrl = &interface->mbox_hdr->v2hctrl[MAILBOX_V2HCTRL_RESPONSE];
	test_result = mbx_ipc_put(VPS_MBOX_BASE((void *)mbox_addr), ctrl, &msg, &cmd);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	test_result = pkt_ops->get_result(vps, &mid);
	KUNIT_EXPECT_EQ(test, test_result, 0);
	KUNIT_EXPECT_EQ(test, mid, MSG_ID + 1);

	msgid_info.cmd = COMMAND_PROCESS;
	msgid_info.gid = GRAPH_ID;

	/* execute twice for passing zero mid */
	vps_msgid_issue(&interface->msgid_pool, &msgid_info);
	mid = vps_msgid_issue(&interface->msgid_pool, &msgid_info);
	KUNIT_EXPECT_GE(test, mid, 0);

	msg.mid = mid;
	msg.command = COMMAND_NDONE;
	msg.length = (u32)sizeof(struct command);

	cmd.c.ndone.fid = JOB_ID;

	ctrl = &interface->mbox_hdr->v2hctrl[MAILBOX_V2HCTRL_RESPONSE];
	test_result = mbx_ipc_put(VPS_MBOX_BASE((void *)mbox_addr), ctrl, &msg, &cmd);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	test_result = pkt_ops->get_result(vps, &mid);
	KUNIT_EXPECT_EQ(test, test_result, 0);
	KUNIT_EXPECT_EQ(test, mid, msg.mid);

	msg.mid = MSG_ID + 3;
	msg.command = COMMAND_F2H_MAX_ID;
	msg.length = (u32)sizeof(struct command);

	ctrl = &interface->mbox_hdr->v2hctrl[MAILBOX_V2HCTRL_RESPONSE];
	test_result = mbx_ipc_put(VPS_MBOX_BASE((void *)mbox_addr), ctrl, &msg, &cmd);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	test_result = pkt_ops->get_result(vps, &mid);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);
	KUNIT_EXPECT_EQ(test, mid, -EINVAL);
}

static bool wq_queued;
static void vps_interface_get_report_test(struct work_struct *data)
{
	wq_queued = true;
}

static void pablo_vps_interface_report_isr_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_interface *interface = vps->interface;
	struct work_struct *work_report = &interface->work_report;
	struct workqueue_struct *wq;
	int test_result;

	wq_queued = false;

	wq = alloc_workqueue("vps_get_report_test", WQ_UNBOUND | __WQ_ORDERED, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, wq);

	INIT_WORK(work_report, vps_interface_get_report_test);

	interface->wq = wq;

	test_result = pkt_ops->report_isr(TEST_IRQ, vps);

	while (wq_queued == false)
		usleep_range(1000, 5000);

	KUNIT_EXPECT_EQ(test, test_result, IRQ_HANDLED);

	destroy_workqueue(wq);
}

static void pablo_vps_interface_print_info_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;

	pkt_ops->print_info(vps);
}

static void pablo_vps_interface_get_report_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_interface *interface = vps->interface;
	struct work_struct *work_report = &interface->work_report;
	ulong mbox_addr = interface->mbox_addr;
	char buf[] = "VPS_INTEFACE_KUNIT_TEST";
	struct mailbox_ctrl *ctrl;

	ctrl = &interface->mbox_hdr->v2hctrl[MAILBOX_V2HCTRL_REPORT];

	strscpy((void *)VPS_MAILBOX_GET_CTRL(VPS_MBOX_BASE((void *)mbox_addr),
			ctrl->sgmt_ofs), buf, strlen(buf));
	ctrl->wptr = strlen(buf);

	pkt_ops->get_report(work_report);

	ctrl->rptr = ctrl->wptr + strlen(buf);
	pkt_ops->get_report(work_report);
}

static void vps_cancel_job_work(struct work_struct *work)
{
}

static struct task_struct *start_kthread_run(int (*threadfn)(void *data),
	void *data)
{
	struct task_struct *th;

	th = kthread_run(threadfn, data, "kthread-mbox-kut");
	return th;
}

static int set_mbx_fw_sig(void *data)
{
	struct mailbox_hdr *hdr = (struct mailbox_hdr *)data;

	do {
		if (hdr->host_signature == MAILBOX_HOST_SIGNATURE)
			break;
		msleep(20);
	} while (!hdr->host_signature);

	hdr->fw_signature = MAILBOX_FW_SIGNATURE;
	return 0;
}

static void pablo_vps_interface_set_mbox_addr_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_interface *interface = vps->interface;

	pkt_ops->set_mbox_addr(interface, PAYLOAD_DVA);
	KUNIT_EXPECT_EQ(test, interface->mbox_addr, PAYLOAD_DVA);
}

static void pablo_vps_interface_set_mbox_hdr_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_interface *interface = vps->interface;
	struct mailbox_hdr *header;

	vps->interface->mbox_hdr = vps->regs_base[MBOX_HEADER];

	pkt_ops->set_mbox_hdr(interface, PAYLOAD_DVA, TEST_SIZE, PAYLOAD_DVA + TEST_SIZE,
			      TEST_SIZE + TEST_SIZE);

	header = interface->mbox_hdr;

	KUNIT_EXPECT_EQ(test, header->casip_info.pm_addr, PAYLOAD_DVA);
	KUNIT_EXPECT_EQ(test, header->casip_info.pm_size, TEST_SIZE);
	KUNIT_EXPECT_EQ(test, header->casip_info.dm_addr, PAYLOAD_DVA + TEST_SIZE);
	KUNIT_EXPECT_EQ(test, header->casip_info.dm_size, TEST_SIZE + TEST_SIZE);
}

static void pablo_vps_interface_set_mbox_dva_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_interface *interface = vps->interface;
	struct mailbox_hdr *header = interface->mbox_hdr;

	pkt_ops->set_mbox_dva(interface, PAYLOAD_DVA, TEST_SIZE);
	KUNIT_EXPECT_EQ(test, header->use_mbox_dva.dva_addr, PAYLOAD_DVA);
	KUNIT_EXPECT_EQ(test, header->use_mbox_dva.dva_size, TEST_SIZE);
}

static void pablo_vps_interface_open_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_ctx *ctx = &pkt_ctx.ctx;
	int test_result;
	static struct mailbox_hdr *mbox_hdr;
	struct is_priv_buf *pm_buf, *dm_buf, *mbox_addr_pb;

	vps->dev = kunit_device_register(test, "vps_test_device");
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, vps->dev);

	vps->vps_hw = vps_hw_init(vps->dev);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, vps->vps_hw);

	pm_buf = kunit_kzalloc(test, sizeof(struct is_priv_buf), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, pm_buf);

	pm_buf->size = TEST_SIZE;

	dm_buf = kunit_kzalloc(test, sizeof(struct is_priv_buf), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, dm_buf);

	mbox_addr_pb = kunit_kzalloc(test, sizeof(struct is_priv_buf), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, mbox_addr_pb);

	dm_buf->size = TEST_SIZE + TEST_SIZE;

	vps->vps_hw->pb_casip_bin[CASIP_PM].pb = NULL;
	vps->vps_hw->pb_casip_bin[CASIP_DM].pb = NULL;

	vps->vps_hw->pb_mbox_addr.pb = NULL;
	vps->vps_hw->pb_mbox_addr.kva = 0;

	test_result = pkt_ops->interface_open(vps, ctx);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	vps->vps_hw->pb_mbox_addr.pb = mbox_addr_pb;
	vps->vps_hw->pb_mbox_addr.kva = (ulong)mbox_addr_pb;

	test_result = pkt_ops->interface_open(vps, ctx);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	vps->vps_hw->pb_casip_bin[CASIP_PM].dva = PAYLOAD_DVA;
	vps->vps_hw->pb_casip_bin[CASIP_PM].pb = pm_buf;
	vps->vps_hw->pb_casip_bin[CASIP_DM].dva = PAYLOAD_DVA + TEST_SIZE;
	vps->vps_hw->pb_casip_bin[CASIP_DM].pb = dm_buf;

	test_result = pkt_ops->interface_open(vps, ctx);
	KUNIT_EXPECT_EQ(test, test_result, -ETIMEDOUT);

	vps->interface->mbox_hdr = vps->regs_base[MBOX_HEADER];

	vps->interface->mbox_hdr->host_signature = 0;
	mbox_hdr = vps->interface->mbox_hdr;

	start_kthread_run(set_mbx_fw_sig, mbox_hdr);
	test_result = pkt_ops->interface_open(vps, ctx);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	kunit_kfree(test, pm_buf);
	kunit_kfree(test, dm_buf);
	kunit_kfree(test, mbox_addr_pb);

	vps->vps_hw->pb_casip_bin[CASIP_PM].pb = NULL;
	vps->vps_hw->pb_casip_bin[CASIP_DM].pb = NULL;
	vps->vps_hw->pb_mbox_addr.pb = NULL;

	vps_hw_deinit(vps->vps_hw);

	kunit_device_unregister(test, vps->dev);
}

static void pablo_vps_interface_remove_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_interface *interface = vps->interface;
	struct vps_interface *temp_interface;
	struct workqueue_struct *wq;
	struct device *dev;
	int test_result;

	dev = kunit_device_register(test, "vps_test_device");
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, dev);

	temp_interface = devm_kzalloc(dev, sizeof(struct vps_interface), GFP_KERNEL);
	vps->interface = temp_interface;
	vps->dev = dev;

	vps->irq_num = 0;
	wq = alloc_workqueue("vps_get_report_test", WQ_UNBOUND | __WQ_ORDERED, 0);
	vps->interface->wq = wq;
	test_result = pkt_ops->interface_remove(vps);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	vps->interface = interface;

	kunit_device_unregister(test, vps->dev);
}

static void pablo_vps_interface_close_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_ctx *ctx = &pkt_ctx.ctx;
	struct workqueue_struct *wq;
	struct vps_interface *interface = vps->interface;
	struct work_struct *work_report = &interface->work_report;
	int test_result;

	vps->interface = NULL;
	test_result = pkt_ops->interface_close(vps, ctx);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	vps->interface = interface;

	wq = alloc_workqueue("vps_get_report_test", WQ_UNBOUND | __WQ_ORDERED, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, wq);

	INIT_WORK(work_report, vps_interface_get_report_test);
	init_waitqueue_head(&interface->wait);

	interface->thread = kthread_run(vps_interface_rsp_thr_fn, vps, "vps_response_thread_fn");
	KUNIT_ASSERT_FALSE(test, IS_ERR(interface->thread));

	interface->wq = wq;
	interface->mbox_hdr = NULL;
	test_result = pkt_ops->interface_close(vps, ctx);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_interface_probe_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_interface *interface = vps->interface;
	static struct mailbox_hdr *mbox_hdr;
	int test_result;

	vps->dev = kunit_device_register(test, "vps_test_device");
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, vps->dev);

	mbox_hdr = vps->interface->mbox_hdr;

	vps->regs_base[MBOX_SFR] = NULL;
	test_result = pkt_ops->interface_probe(vps);
	KUNIT_EXPECT_EQ(test, test_result, -ENOMEM);
	vps->regs_base[MBOX_SFR] = mbox_hdr;

	vps->irq_num = 0;
	test_result = pkt_ops->interface_probe(vps);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	vps->irq_num = 2;

	for (int i = 0; i < 2; i++)
		vps->irq[i] = TEST_IRQ;

	test_result = pkt_ops->interface_probe(vps);
	KUNIT_EXPECT_EQ(test, test_result, -ENOMEM);

	vps->interface = interface;

	kunit_device_unregister(test, vps->dev);
}

static int pablo_vps_interface_kunit_test_init(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_ctx *ctx = &pkt_ctx.ctx;
	struct vps_interface *interface;
	struct mailbox_ctrl ctrl[MAX_MAILBOX] = {0,};
	struct mailbox_hdr *header;
	u32 cur_ofs = 0;
	int i, j;

	memset(&pkt_ctx, 0, sizeof(pkt_ctx));

	pkt_ops = pablo_kunit_get_vps_interface();

	interface = kunit_kzalloc(test, sizeof(struct vps_interface), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, interface);

	for (int i = 0; i < MBOX_MAX; i++) {
		vps->regs_base[i] = kunit_kzalloc(test, 0x10000, 0);
		KUNIT_ASSERT_NOT_ERR_OR_NULL(test, vps->regs_base[i]);
	}

	interface->sfr = vps->regs_base[MBOX_SFR];
	interface->mbox_hdr = vps->regs_base[MBOX_HEADER];
	interface->mbox_addr = (ulong)vps->regs_base[MBOX_BUF];
	interface->vps = vps;

	header = interface->mbox_hdr;

	for (i = 0; i < MAX_MAILBOX; i++) {
		if (unlikely(VPS_MAILBOX_SECTION_CONFIG[i] == 0)) {
			vps_err("invalid mailbox size on %d th mailbox\n", i);
			return -EINVAL;
		}
		if (i == 0)
			cur_ofs = 0;
		else
			cur_ofs += ctrl[i - 1].sgmt_len;
		ctrl[i].sgmt_ofs = cur_ofs;
		ctrl[i].sgmt_len = VPS_MAILBOX_SECTION_CONFIG[i];
		ctrl[i].wptr = ctrl[i].rptr = 0;
	}

	j = 0;
	for (i = 0; i < MAILBOX_H2VCTRL_MAX; i++, j++)
		header->h2vctrl[i] = ctrl[j];
	for (i = 0; i < MAILBOX_V2HCTRL_MAX; i++, j++)
		header->v2hctrl[i] = ctrl[j];

	vps_job_init(&vps->jobmgr, vps_cancel_job_work);

	vps->interface = interface;
	ctx->vps_dev = vps;

	return 0;
}

static void pablo_vps_interface_kunit_test_exit(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_interface *interface = vps->interface;

	pkt_ops = NULL;

	vps_job_deinit(&vps->jobmgr);

	for (int i = 0; i < MBOX_MAX; i++)
		kunit_kfree(test, vps->regs_base[i]);

	kunit_kfree(test, interface);
}

static struct kunit_case pablo_vps_interface_kunit_test_cases[] = {
	KUNIT_CASE(pablo_vps_interface_send_cmd_kunit_test),
	KUNIT_CASE(pablo_vps_interface_send_process_kunit_test),
	KUNIT_CASE(pablo_vps_interface_resend_cmd_kunit_test),
	KUNIT_CASE(pablo_vps_interface_send_intr_kunit_test),
	KUNIT_CASE(pablo_vps_interface_response_isr_kunit_test),
	KUNIT_CASE(pablo_vps_interface_cmd_done_kunit_test),
	KUNIT_CASE(pablo_vps_interface_get_result_kunit_test),
	KUNIT_CASE(pablo_vps_interface_report_isr_kunit_test),
	KUNIT_CASE(pablo_vps_interface_print_info_kunit_test),
	KUNIT_CASE(pablo_vps_interface_get_report_test),
	KUNIT_CASE(pablo_vps_interface_response_avail_kunit_test),
	KUNIT_CASE(pablo_vps_interface_set_mbox_addr_kunit_test),
	KUNIT_CASE(pablo_vps_interface_set_mbox_hdr_kunit_test),
	KUNIT_CASE(pablo_vps_interface_set_mbox_dva_kunit_test),
	KUNIT_CASE(pablo_vps_interface_open_kunit_test),
	KUNIT_CASE(pablo_vps_interface_close_kunit_test),
	KUNIT_CASE(pablo_vps_interface_remove_kunit_test),
	KUNIT_CASE(pablo_vps_interface_probe_kunit_test),
	{},
};

struct kunit_suite pablo_vps_interface_kunit_test_suite = {
	.name = "pablo-vps-interface-kunit-test",
	.init = pablo_vps_interface_kunit_test_init,
	.exit = pablo_vps_interface_kunit_test_exit,
	.test_cases = pablo_vps_interface_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_vps_interface_kunit_test_suite);

MODULE_LICENSE("GPL");

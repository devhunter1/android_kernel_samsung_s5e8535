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
#include <linux/kernel.h>
#include <linux/delay.h>
#include <linux/kthread.h>

#include "pablo-kunit-test.h"
#include "pablo-vps-config.h"
#include "pablo-mailbox-msgid.h"
#include "pablo-vps-debug.h"
#include "pablo-vps-interface.h"
#include "pablo-mailbox-ipc.h"

#define KUNIT_MSG_IPC_ADDR_AT_1K  0x400
#define KUNIT_MSG_IPC_ADDR_AT_512 0x200
#define KUNIT_MSG_IPC_4K_SGMT_LEN 0x1000
#define KUNIT_MSG_IPC_FREQ	  2000

static struct pkt_vps_mbx_ipc_ops *pkt_ops;
static struct mailbox_hdr *mbox_hdr;
static char *mbx_base;

static struct task_struct *start_kthread_run(int (*threadfn)(void *data), void *data)
{
	struct task_struct *th;

	th = kthread_run(threadfn, data, "kthread-mbox-kut");
	return th;
}

static int kthread_set_mbx_fw_sig(void *data)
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

static void pablo_vps_mbox_ipc_mailbox_init_kut(struct kunit *test)
{
	int test_result;

	test_result = pkt_ops->mailbox_init(NULL);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	mbox_hdr->host_signature = 0;
	start_kthread_run(kthread_set_mbx_fw_sig, mbox_hdr);
	test_result = pkt_ops->mailbox_init(mbox_hdr);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_mbox_ipc_mailbox_deinit_kut(struct kunit *test)
{
	mbox_hdr->host_signature = 0;
	start_kthread_run(kthread_set_mbx_fw_sig, mbox_hdr);
	pkt_ops->mailbox_init(mbox_hdr);

	mbox_hdr->fw_signature = 0xdead;
	mbox_hdr->host_signature = 0xdead;
	pkt_ops->mailbox_deinit();

	KUNIT_EXPECT_EQ(test, mbox_hdr->fw_signature, 0);
	KUNIT_EXPECT_EQ(test, mbox_hdr->host_signature, 0);
}

static void pablo_vps_mbox_ipc_get_readable_size_kut(struct kunit *test)
{
	int test_result;
	u32 wptr = KUNIT_MSG_IPC_ADDR_AT_1K;
	u32 rptr = KUNIT_MSG_IPC_ADDR_AT_512;

	test_result = pkt_ops->get_readable_size(wptr, rptr);
	KUNIT_EXPECT_EQ(test, test_result, (wptr - rptr));
}

static void pablo_vps_mbox_ipc_get_writeable_size_kut(struct kunit *test)
{
	int test_result;
	u32 wptr = KUNIT_MSG_IPC_ADDR_AT_1K;
	u32 rptr = KUNIT_MSG_IPC_ADDR_AT_512;
	u32 sgmt_len = KUNIT_MSG_IPC_4K_SGMT_LEN;

	test_result = pkt_ops->get_writable_size(sgmt_len, wptr, rptr);
	KUNIT_EXPECT_EQ(test, test_result, (sgmt_len - (wptr - rptr)));
}

static void pablo_vps_mbox_ipc_copy_msg_from_line_kut(struct kunit *test)
{
	int test_result;
	struct message msg, rmsg;
	int mid = 0;
	u32 wptr = 0, rptr = 0;
	u32 sgmt_len = KUNIT_MSG_IPC_4K_SGMT_LEN;

	msg.magic = MESSAGE_MAGIC;
	msg.mid = mid;
	msg.command = COMMAND_LOAD;
	msg.length = (u32)sizeof(struct command);
	msg.data = wptr + sizeof(struct message);
	pkt_ops->copy_message_to_line(mbx_base, sgmt_len, wptr, &msg);

	test_result = pkt_ops->copy_message_from_line(mbx_base, sgmt_len, rptr, &rmsg);
	KUNIT_EXPECT_EQ(test, test_result, (rptr + sizeof(struct message)));
	KUNIT_EXPECT_EQ(test, rmsg.magic, msg.magic);
	KUNIT_EXPECT_EQ(test, rmsg.mid, msg.mid);
	KUNIT_EXPECT_EQ(test, rmsg.command, msg.command);
	KUNIT_EXPECT_EQ(test, rmsg.length, msg.length);
	KUNIT_EXPECT_EQ(test, rmsg.data, msg.data);
}

static void pablo_vps_mbox_ipc_copy_msg_to_line_kut(struct kunit *test)
{
	int test_result;
	struct message msg, rmsg;
	int mid = 0;
	u32 wptr = 0, rptr = 0;
	u32 sgmt_len = KUNIT_MSG_IPC_4K_SGMT_LEN;

	msg.magic = MESSAGE_MAGIC;
	msg.mid = mid;
	msg.command = COMMAND_LOAD;
	msg.length = (u32)sizeof(struct command);
	msg.data = wptr + sizeof(struct message);

	test_result = pkt_ops->copy_message_to_line(mbx_base, sgmt_len, wptr, &msg);
	KUNIT_EXPECT_EQ(test, test_result, (wptr + sizeof(struct message)));

	pkt_ops->copy_message_from_line(mbx_base, sgmt_len, rptr, &rmsg);
	KUNIT_EXPECT_EQ(test, test_result, (rptr + sizeof(struct message)));
	KUNIT_EXPECT_EQ(test, rmsg.magic, msg.magic);
	KUNIT_EXPECT_EQ(test, rmsg.mid, msg.mid);
	KUNIT_EXPECT_EQ(test, rmsg.command, msg.command);
	KUNIT_EXPECT_EQ(test, rmsg.length, msg.length);
	KUNIT_EXPECT_EQ(test, rmsg.data, msg.data);
}

static void pablo_vps_mbox_ipc_copy_cmd_from_line_kut(struct kunit *test)
{
	int test_result;
	struct command cmd, rcmd;
	u32 cmd_size = sizeof(struct command);
	u32 sgmt_len = KUNIT_MSG_IPC_4K_SGMT_LEN;
	u32 graph_id = 1, index = 1, rptr = 0, wptr = 0;
	u32 dva = 0xdead;

	cmd.c.load.oid = graph_id;
	cmd.c.load.n_param = index;
	cmd.payload = dva;
	cmd.length = sizeof(struct vps_param) * cmd.c.load.n_param;

	pkt_ops->copy_command_to_line(mbx_base, sgmt_len, wptr, &cmd, cmd_size);

	test_result = pkt_ops->copy_command_from_line(mbx_base, sgmt_len, rptr, &rcmd, cmd_size);

	KUNIT_EXPECT_EQ(test, test_result, (rptr + cmd_size));
	KUNIT_EXPECT_EQ(test, rcmd.c.load.oid, cmd.c.load.oid);
	KUNIT_EXPECT_EQ(test, rcmd.c.load.n_param, cmd.c.load.n_param);
	KUNIT_EXPECT_EQ(test, rcmd.payload, cmd.payload);
	KUNIT_EXPECT_EQ(test, rcmd.length, cmd.length);
}

static void pablo_vps_mbox_ipc_copy_cmd_to_line_kut(struct kunit *test)
{
	int test_result;
	struct command cmd, rcmd;
	u32 cmd_size = sizeof(struct command);
	u32 sgmt_len = KUNIT_MSG_IPC_4K_SGMT_LEN;
	u32 graph_id = 1, index = 1, rptr = 0, wptr = 0;
	u32 dva = 0xdead;

	cmd.c.load.oid = graph_id;
	cmd.c.load.n_param = index;
	cmd.payload = dva;
	cmd.length = sizeof(struct vps_param) * cmd.c.load.n_param;

	test_result = pkt_ops->copy_command_to_line(mbx_base, sgmt_len, wptr, &cmd, cmd_size);

	pkt_ops->copy_command_from_line(mbx_base, sgmt_len, rptr, &rcmd, cmd_size);

	KUNIT_EXPECT_EQ(test, test_result, (wptr + cmd_size));
	KUNIT_EXPECT_EQ(test, rcmd.c.load.oid, cmd.c.load.oid);
	KUNIT_EXPECT_EQ(test, rcmd.c.load.n_param, cmd.c.load.n_param);
	KUNIT_EXPECT_EQ(test, rcmd.payload, cmd.payload);
	KUNIT_EXPECT_EQ(test, rcmd.length, cmd.length);
}

static void pablo_vps_mbox_ipc_put_kut(struct kunit *test)
{
	int test_result;
	u32 intr_type = MAILBOX_V2HCTRL_RESPONSE;
	struct mailbox_ctrl *ctrl;
	struct message msg;
	struct command cmd;
	int graph_id = 1;
	int index = 1;
	u32 dva = 0xdead;

	mbox_hdr->host_signature = 0;
	start_kthread_run(kthread_set_mbx_fw_sig, mbox_hdr);
	pkt_ops->mailbox_init(mbox_hdr);

	test_result = mbx_ipc_put(NULL, NULL, NULL, NULL);
	KUNIT_EXPECT_EQ(test, test_result, -EPARAM);

	msg.length = 0;
	test_result = mbx_ipc_put(NULL, NULL, &msg, &cmd);
	KUNIT_EXPECT_EQ(test, test_result, -EPARAM);

	msg.length = (u32)sizeof(struct command);
	test_result = mbx_ipc_put(NULL, NULL, &msg, NULL);
	KUNIT_EXPECT_EQ(test, test_result, -EPARAM);

	msg.length = 1;
	test_result = mbx_ipc_put(NULL, NULL, &msg, &cmd);
	KUNIT_EXPECT_EQ(test, test_result, -EALIGN);

	msg.length = (u32)sizeof(struct command);
	ctrl = &mbox_hdr->h2vctrl[intr_type];
	test_result = mbx_ipc_put(NULL, ctrl, &msg, &cmd);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	msg.length = (u32)sizeof(struct command);
	test_result = mbx_ipc_put((char *)mbox_hdr, NULL, &msg, &cmd);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	cmd.c.load.oid = graph_id;
	cmd.c.load.n_param = index;
	cmd.payload = dva;
	cmd.length = sizeof(struct vps_param) * cmd.c.load.n_param;

	msg.mid = 0;
	msg.command = COMMAND_LOAD;
	msg.length = (u32)sizeof(struct command);

	ctrl = &mbox_hdr->h2vctrl[intr_type];
	test_result = mbx_ipc_put((char *)mbox_hdr, ctrl, &msg, &cmd);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_mbox_ipc_peek_msg_kut(struct kunit *test)
{
	int test_result;
	u32 intr_type = MAILBOX_H2VCTRL_NORMAL;
	struct mailbox_ctrl *ctrl = NULL;
	struct message msg, rmsg;
	struct command cmd;
	int graph_id = 1;
	int index = 1;
	u32 dva = 0xdead;

	mbox_hdr->host_signature = 0;
	start_kthread_run(kthread_set_mbx_fw_sig, mbox_hdr);
	pkt_ops->mailbox_init(mbox_hdr);

	test_result = pkt_ops->mbx_ipc_peek_msg((char *)mbx_base, NULL, NULL);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	test_result = pkt_ops->mbx_ipc_peek_msg((char *)NULL, ctrl, &msg);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	cmd.c.load.oid = graph_id;
	cmd.c.load.n_param = index;
	cmd.payload = dva;
	cmd.length = sizeof(struct vps_param) * cmd.c.load.n_param;

	msg.magic = MESSAGE_MAGIC;
	msg.mid = 0;
	msg.command = COMMAND_LOAD;
	msg.length = (u32)sizeof(struct command);

	ctrl = &mbox_hdr->h2vctrl[intr_type];
	mbx_ipc_put((char *)mbx_base, ctrl, &msg, &cmd);

	test_result = pkt_ops->mbx_ipc_peek_msg((char *)mbx_base, ctrl, &rmsg);
	KUNIT_EXPECT_EQ(test, test_result, sizeof(struct message));

	KUNIT_EXPECT_EQ(test, msg.mid, rmsg.mid);
	KUNIT_EXPECT_EQ(test, msg.command, rmsg.command);
	KUNIT_EXPECT_EQ(test, msg.length, rmsg.length);
}

static void pablo_vps_mbox_ipc_get_msg_kut(struct kunit *test)
{
	int test_result;
	u32 intr_type = MAILBOX_H2VCTRL_NORMAL;
	struct mailbox_ctrl *ctrl = NULL;
	struct message msg, rmsg;
	struct command cmd;
	int graph_id = 1;
	int index = 1;
	u32 dva = 0xdead;

	mbox_hdr->host_signature = 0;
	start_kthread_run(kthread_set_mbx_fw_sig, mbox_hdr);
	pkt_ops->mailbox_init(mbox_hdr);

	test_result = pkt_ops->mbx_ipc_get_msg((char *)NULL, ctrl, &msg);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	cmd.c.load.oid = graph_id;
	cmd.c.load.n_param = index;
	cmd.payload = dva;
	cmd.length = sizeof(struct vps_param) * cmd.c.load.n_param;

	msg.magic = MESSAGE_MAGIC;
	msg.mid = 0;
	msg.command = COMMAND_LOAD;
	msg.length = (u32)sizeof(struct command);

	ctrl = &mbox_hdr->h2vctrl[intr_type];
	mbx_ipc_put((char *)mbx_base, ctrl, &msg, &cmd);

	test_result = pkt_ops->mbx_ipc_get_msg((char *)mbx_base, ctrl, &rmsg);
	KUNIT_EXPECT_EQ(test, test_result, sizeof(struct message));

	KUNIT_EXPECT_EQ(test, msg.mid, rmsg.mid);
	KUNIT_EXPECT_EQ(test, msg.command, rmsg.command);
	KUNIT_EXPECT_EQ(test, msg.length, rmsg.length);
}

static void pablo_vps_mbox_ipc_get_cmd_kut(struct kunit *test)
{
	int test_result;
	u32 intr_type = MAILBOX_H2VCTRL_NORMAL;
	struct mailbox_ctrl *ctrl = NULL;
	struct message msg, rmsg;
	struct command cmd, rcmd;
	int graph_id = 1;
	int index = 1;
	u32 dva = 0xdead;

	mbox_hdr->host_signature = 0;
	start_kthread_run(kthread_set_mbx_fw_sig, mbox_hdr);
	pkt_ops->mailbox_init(mbox_hdr);

	test_result = pkt_ops->mbx_ipc_get_cmd((char *)NULL, ctrl, &msg, &rcmd);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	test_result = pkt_ops->mbx_ipc_get_cmd((char *)NULL, ctrl, NULL, &rcmd);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	cmd.c.load.oid = graph_id;
	cmd.c.load.n_param = index;
	cmd.payload = dva;
	cmd.length = sizeof(struct vps_param) * cmd.c.load.n_param;

	msg.magic = MESSAGE_MAGIC;
	msg.mid = 0;
	msg.command = COMMAND_LOAD;
	msg.length = (u32)sizeof(struct command);
	msg.data = sizeof(struct message);

	ctrl = &mbox_hdr->h2vctrl[intr_type];
	mbx_ipc_put((char *)mbx_base, ctrl, &msg, &cmd);

	pkt_ops->mbx_ipc_get_msg((char *)mbx_base, ctrl, &rmsg);
	test_result = pkt_ops->mbx_ipc_get_cmd((char *)mbx_base, ctrl, &rmsg, &rcmd);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	KUNIT_EXPECT_EQ(test, cmd.c.load.oid, rcmd.c.load.oid);
	KUNIT_EXPECT_EQ(test, cmd.c.load.n_param, rcmd.c.load.n_param);
	KUNIT_EXPECT_EQ(test, cmd.payload, rcmd.payload);
	KUNIT_EXPECT_EQ(test, cmd.length, rcmd.length);
}

static void pablo_vps_mbox_ipc_put_freq_kut(struct kunit *test)
{
	u32 freq = KUNIT_MSG_IPC_FREQ;

	mbox_hdr->host_signature = 0;
	start_kthread_run(kthread_set_mbx_fw_sig, mbox_hdr);
	pkt_ops->mailbox_init(mbox_hdr);

	mbx_ipc_put_freq(freq);

	KUNIT_EXPECT_EQ(test, mbox_hdr->freq_in_use, freq);
}

static void pablo_vps_mbox_ipc_wait_for_mem_value(struct kunit *test)
{
	int test_result;

	mbox_hdr->host_signature = MAILBOX_HOST_SIGNATURE;
	mbox_hdr->fw_signature = MAILBOX_FW_SIGNATURE;

	test_result =
		pkt_ops->wait_for_mem_value(&mbox_hdr->fw_signature, MAILBOX_FW_SIGNATURE, 3000);

	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_mbox_ipc_dbg_print_ctrl(struct kunit *test)
{
	struct mailbox_ctrl *ctrl;
	u32 intr_type = MAILBOX_V2HCTRL_RESPONSE;

	mbox_hdr->host_signature = 0;
	start_kthread_run(kthread_set_mbx_fw_sig, mbox_hdr);
	pkt_ops->mailbox_init(mbox_hdr);

	ctrl = &mbox_hdr->h2vctrl[intr_type];
	pkt_ops->dbg_print_ctrl(ctrl);
}

static int pablo_vps_mbox_ipc_kunit_test_init(struct kunit *test)
{
	pkt_ops = pablo_kunit_get_vps_mbx_ipc();

	mbox_hdr = kmalloc(sizeof(struct mailbox_hdr), GFP_KERNEL);
	if (!mbox_hdr)
		return -ENOMEM;

	mbx_base = kmalloc(KUNIT_MSG_IPC_4K_SGMT_LEN, GFP_KERNEL);
	if (!mbx_base)
		return -ENOMEM;

	return 0;
}

static void pablo_vps_mbox_ipc_kunit_test_exit(struct kunit *test)
{
	kfree(mbox_hdr);
	kfree(mbx_base);
}

static struct kunit_case pablo_vps_mbox_ipc_kunit_test_cases[] = {
	KUNIT_CASE(pablo_vps_mbox_ipc_mailbox_init_kut),
	KUNIT_CASE(pablo_vps_mbox_ipc_mailbox_deinit_kut),
	KUNIT_CASE(pablo_vps_mbox_ipc_get_readable_size_kut),
	KUNIT_CASE(pablo_vps_mbox_ipc_get_writeable_size_kut),
	KUNIT_CASE(pablo_vps_mbox_ipc_copy_msg_from_line_kut),
	KUNIT_CASE(pablo_vps_mbox_ipc_copy_msg_to_line_kut),
	KUNIT_CASE(pablo_vps_mbox_ipc_copy_cmd_from_line_kut),
	KUNIT_CASE(pablo_vps_mbox_ipc_copy_cmd_to_line_kut),
	KUNIT_CASE(pablo_vps_mbox_ipc_put_kut),
	KUNIT_CASE(pablo_vps_mbox_ipc_peek_msg_kut),
	KUNIT_CASE(pablo_vps_mbox_ipc_get_msg_kut),
	KUNIT_CASE(pablo_vps_mbox_ipc_get_cmd_kut),
	KUNIT_CASE(pablo_vps_mbox_ipc_put_freq_kut),
	KUNIT_CASE(pablo_vps_mbox_ipc_wait_for_mem_value),
	KUNIT_CASE(pablo_vps_mbox_ipc_dbg_print_ctrl),
	{},
};

struct kunit_suite pablo_vps_mbox_ipc_kunit_test_suite = {
	.name = "pablo-vps-mbox-ipc-kunit-test",
	.init = pablo_vps_mbox_ipc_kunit_test_init,
	.exit = pablo_vps_mbox_ipc_kunit_test_exit,
	.test_cases = pablo_vps_mbox_ipc_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_vps_mbox_ipc_kunit_test_suite);

MODULE_LICENSE("GPL");

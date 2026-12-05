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

#include <linux/delay.h>
#include <soc/samsung/exynos/debug-snapshot.h>

#include "pablo-mailbox-ipc.h"
#include "pablo-vps-debug.h"

#define LINE_TO_SGMT(sgmt_len, ptr)	((ptr) & ((sgmt_len) - 1))

static int wait_for_mem_value(u32 *addr, const u32 expected, int ms_timeout);
static struct mailbox_hdr *header;

int mailbox_init(struct mailbox_hdr *mbox_hdr)
{
	int ret = 0;
	int i, j;
	u32 cur_ofs = 0;
	struct mailbox_ctrl ctrl[MAX_MAILBOX] = { 0 };
	header = mbox_hdr;

	vps_dbg("mailbox header base at %p\n", header);

	if (!header) {
		vps_err("invalid mailbox header pointer\n");
		ret = -EINVAL;
		goto err_exit;
	}

	header->host_signature = 0;
	header->fw_signature = 0;

	for (i = 0; i < MAX_MAILBOX; i++) {
		if (unlikely(VPS_MAILBOX_SECTION_CONFIG[i] == 0)) {
			vps_err("invalid mailbox size on %d th mailbox\n", i);
			ret = -EINVAL;
			goto err_exit;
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

	header->log_level = vps_debug_get_fw_level();

	/* Write Signature */
	header->host_signature = MAILBOX_HOST_SIGNATURE;

	/* To ensure mailbox_ctrl register write completion. */
	mb();

	vps_dbg("mailbox initialize: wait for firmware boot signature.\n");
	ret = wait_for_mem_value(&(header->fw_signature), MAILBOX_FW_SIGNATURE, 3000);
	if (ret) {
		vps_err("init. error(%d) in firmware waiting\n", ret);
		goto err_exit;
	}
	vps_dbg("header signature \t: %X\n", header->fw_signature);

	vps_info("mailbox initialized successfully.\n");

err_exit:
	return ret;
}

void mailbox_deinit(void)
{
	header->fw_signature = 0;
	header->host_signature = 0;
}

/*
 * Busy-wait for the contents of address is set to expected value,
 * up to ms_timeout ms
 * return value:
 *  0 : OK
 *  -ETIMEDOUT : Timeout
 */
static int wait_for_mem_value(u32 *addr, const u32 expected, int ms_timeout)
{
	int ret = 0;
	int i;
	u32 v = 0;

	for (i = 0; i < ms_timeout; i++) {
		v = readl(addr);
		if (v == expected) {
			ret = 0;
			goto ok_exit;
		}
		mdelay(1);
	}
	/* Timed-out */
	vps_err("failed to boot VCPU. timeout after waiting %d(ms)\n", ms_timeout);

	ret = -ETIMEDOUT;

ok_exit:
	return ret;
}

static inline u32 __get_readable_size(u32 wptr, u32 rptr)
{
	return wptr - rptr;
}

static inline u32 __get_writable_size(u32 sgmt_len, u32 wptr, u32 rptr)
{
	return sgmt_len - __get_readable_size(wptr, rptr);
}

static inline u32 __copy_message_from_line(char *base, u32 sgmt_len, u32 rptr,
						struct message *msg)
{
	msg->magic	= *(u32 *)(base + LINE_TO_SGMT(sgmt_len, rptr + 0x00));
	msg->mid	= *(u32 *)(base + LINE_TO_SGMT(sgmt_len, rptr + 0x04));
	msg->command	= *(u32 *)(base + LINE_TO_SGMT(sgmt_len, rptr + 0x08));
	msg->length	= *(u32 *)(base + LINE_TO_SGMT(sgmt_len, rptr + 0x0C));
	/*
	 * actually, self is not required to copy
	 * msg->self	= *(u32 *)(base + LINE_TO_SGMT(sgmt_len, rptr + 0x10));
	 */
	msg->data	= *(u32 *)(base + LINE_TO_SGMT(sgmt_len, rptr + 0x14));

	return rptr + sizeof(struct message);
}

static inline u32 __copy_message_to_line(char *base, u32 sgmt_len, u32 wptr,
						const struct message *msg)
{
	*(u32 *)(base + LINE_TO_SGMT(sgmt_len, wptr + 0x00)) = msg->magic;
	*(u32 *)(base + LINE_TO_SGMT(sgmt_len, wptr + 0x04)) = msg->mid;
	*(u32 *)(base + LINE_TO_SGMT(sgmt_len, wptr + 0x08)) = msg->command;
	*(u32 *)(base + LINE_TO_SGMT(sgmt_len, wptr + 0x0C)) = msg->length;
	/*
	 * actually, self is not required to copy
	 * *(u32 *)(base + LINE_TO_SGMT(sgmt_len, wptr + 0x10)) = msg->self;
	 */
	*(u32 *)(base + LINE_TO_SGMT(sgmt_len, wptr + 0x14)) = msg->data;

	return wptr + sizeof(struct message);
}

static inline u32 __copy_command_from_line(char *base, u32 sgmt_len, u32 rptr,
						void *cmd, u32 cmd_size)
{
	/* need to reimplement accroding to user environment */
	memcpy(cmd, base + LINE_TO_SGMT(sgmt_len, rptr), cmd_size);
	return rptr + cmd_size;
}

static inline u32 __copy_command_to_line(char *base, u32 sgmt_len, u32 wptr,
						const void *cmd, u32 cmd_size)
{
	memcpy(base + LINE_TO_SGMT(sgmt_len, wptr), cmd, cmd_size);

	return wptr + cmd_size;
}

void dbg_print_ctrl(struct mailbox_ctrl *ctrl)
{
	vps_err("\n");

	if (ctrl) {
		vps_err("sgmt_ofs: (%d)\n", ctrl->sgmt_ofs);
		vps_err("sgmt_len: (%d)\n", ctrl->sgmt_len);
		vps_err("wptr: (%d)\n", ctrl->wptr);
		vps_err("rptr: (%d)\n", ctrl->rptr);
	}
}

int mbx_ipc_put(char *underlay, struct mailbox_ctrl *ctrl, struct message *msg,
			struct command *cmd)
{
	int ret = 0;
	u32 writable_size, readable_size;
	u32 wptr, rptr, sgmt_len;
	u32 cmd_str_wptr, cmd_end_wptr;
	u32 ofs_to_next_sgmt, line_offset;
	char *base;

	if ((msg == NULL) || (msg->length == 0) || (cmd == NULL)) {
		ret = -EPARAM;
		goto p_err;
	}

	if (msg->length != sizeof(struct command)) {
		ret = -EALIGN;
		dbg_print_msg(msg, cmd);
		goto p_err;
	}

	if ((!underlay) || (!ctrl)) {
		ret = -EINVAL;
		goto p_err;
	}

	base = VPS_MAILBOX_GET_CTRL(underlay, ctrl->sgmt_ofs);

	sgmt_len = ctrl->sgmt_len;
	if (!sgmt_len) {
		ret = -EINVAL;
		vps_err("invalid sgmt_len. sgmt_len is zero\n");
		goto p_err;
	}
	rptr = ctrl->rptr;
	wptr = ctrl->wptr;

	writable_size = __get_writable_size(sgmt_len, wptr, rptr);
	if (writable_size < sizeof(struct message)) {
		ret = -ERESOURCE;
		dbg_print_ctrl(ctrl);
		dbg_print_msg(msg, cmd);
		goto p_err;
	}

	cmd_str_wptr = wptr + sizeof(struct message);
	cmd_end_wptr = cmd_str_wptr + msg->length;

	line_offset = LINE_TO_SGMT(sgmt_len, cmd_str_wptr);
	if (line_offset >= sgmt_len) {
		ret = -EINVAL;
		vps_err("invalid line_offset. sgmt_len(%u) cmd_str_wptr(0x%X)\n", sgmt_len,
			cmd_str_wptr);
		goto p_err;
	}

	ofs_to_next_sgmt = sgmt_len - line_offset;
	if (ofs_to_next_sgmt < msg->length) {
		cmd_str_wptr += ofs_to_next_sgmt;
		cmd_end_wptr += ofs_to_next_sgmt;
	}
	readable_size = __get_readable_size(cmd_end_wptr, rptr);
	if (readable_size > sgmt_len) {
		ret = -ERESOURCE;
		dbg_print_ctrl(ctrl);
		dbg_print_msg(msg, cmd);
		goto p_err;
	}

	msg->magic = MESSAGE_MAGIC;
	msg->data = cmd_str_wptr;

	__copy_message_to_line(base, sgmt_len, wptr, msg);
	/* if payload is a continuous thing behind of command, payload should be updated */
	if (msg->length > sizeof(struct command)) {
		cmd->payload = (u32)(cmd_str_wptr + sizeof(struct command));
		vps_info("update cmd->payload: %d\n", cmd->payload);
	}
	__copy_command_to_line(base, sgmt_len, cmd_str_wptr, cmd, (u32)sizeof(struct command));
	/* We should guarantee msg and cmd are written before update wptr */
	dmb(st);
	ctrl->wptr = cmd_end_wptr;
	dsb(st);

p_err:
	return ret;
}
EXPORT_SYMBOL_GPL(mbx_ipc_put);

/*
 * return value
 * plus value : readed size
 * minus value : error code
 * zero : success
 */
int mbx_ipc_peek_msg(char *underlay, struct mailbox_ctrl *ctrl, struct message *msg)
{
	int ret = 0;
	u32 readable_size, updated_rptr;
	u32 wptr, rptr, sgmt_len;
	char *base;

	if (msg == NULL || underlay == NULL) {
		ret = -EINVAL;
		goto p_err;
	}

	base = VPS_MAILBOX_GET_CTRL(underlay, ctrl->sgmt_ofs);
	sgmt_len = ctrl->sgmt_len;
	rptr = ctrl->rptr;
	wptr = ctrl->wptr;
	readable_size = __get_readable_size(wptr, rptr);
	if (readable_size == 0) {
		/* 0 read size means there is no any message but it's ok */
		goto p_no_msg;
	} else if (readable_size < sizeof(struct message)) {
		ret = -ERESOURCE;
		dbg_print_ctrl(ctrl);
		dbg_print_msg(msg, NULL);
		goto p_err;
	}
	updated_rptr = __copy_message_from_line(base, sgmt_len, rptr, msg);
	if (msg->magic != MESSAGE_MAGIC) {
		ret = -EINVAL;
		dbg_print_ctrl(ctrl);
		dbg_print_msg(msg, NULL);
		goto p_err;
	}
	if (msg->length != sizeof(struct command)) {
		ret = -ERESOURCE;
		dbg_print_ctrl(ctrl);
		dbg_print_msg(msg, NULL);
		goto p_err;
	}
	msg->self = rptr;
	ret = (int)sizeof(struct message);

p_err:
p_no_msg:
	return ret;
}

/*
 * return value
 * plus value : readed size
 * minus value : error code
 * zero : success
 */
int mbx_ipc_get_msg(char *underlay, struct mailbox_ctrl *ctrl, struct message *msg)
{
	int ret = 0;
	u32 readable_size, updated_rptr;
	u32 wptr, rptr, sgmt_len;
	char *base;

	if (underlay == NULL) {
		ret = -EINVAL;
		vps_err("underlay is null\n");
		goto p_err;
	}

	base = VPS_MAILBOX_GET_CTRL(underlay, ctrl->sgmt_ofs);
	sgmt_len = ctrl->sgmt_len;
	rptr = ctrl->rptr;
	wptr = ctrl->wptr;

	readable_size = __get_readable_size(wptr, rptr);
	if (readable_size == 0) {
		/* 0 read size means there is no any message but it's ok */
		vps_warn("readable_size(%d)\n", readable_size);
		goto p_no_msg;
	} else if (readable_size < sizeof(struct message)) {
		ret = -ERESOURCE;
		vps_err("readable_size(%d) is less than message size(%lu)\n",
				readable_size, sizeof(struct message));
		dbg_print_ctrl(ctrl);
		dbg_print_msg(msg, NULL);
		goto p_err;
	}
	updated_rptr = __copy_message_from_line(base, sgmt_len, rptr, msg);
	if (msg->magic != MESSAGE_MAGIC) {
		ret = -EINVAL;
		vps_err("magic(0x%x) and 0x%x are different\n",
				msg->magic, MESSAGE_MAGIC);
		dbg_print_ctrl(ctrl);
		dbg_print_msg(msg, NULL);
		goto p_err;
	}

	if (msg->length != sizeof(struct command)) {
		ret = -ERESOURCE;
		vps_err("length(0x%x) and command size(0x%lx) are different\n",
				msg->length, sizeof(struct command));
		dbg_print_ctrl(ctrl);
		dbg_print_msg(msg, NULL);
		goto p_err;
	}

	msg->self = rptr;
	ctrl->rptr = updated_rptr;

	ret = (u32)sizeof(struct message);
p_err:
p_no_msg:
	return ret;
}


int mbx_ipc_get_cmd(char *underlay, struct mailbox_ctrl *ctrl, struct message *msg,
			struct command *cmd)
{
	int ret = 0;
	u32 readable_size, updated_rptr;
	u32 wptr, rptr, sgmt_len;
	char *base;

	if (underlay == NULL) {
		ret = -EINVAL;
		vps_err("underlay is null\n");
		goto p_err;
	}

	if (msg == NULL) {
		ret = -EINVAL;
		vps_err("msg is null\n");
		goto p_err;
	}

	base = VPS_MAILBOX_GET_CTRL(underlay, ctrl->sgmt_ofs);
	sgmt_len = ctrl->sgmt_len;
	rptr = ctrl->rptr;
	wptr = ctrl->wptr;

	readable_size = __get_readable_size(wptr, rptr);
	if (readable_size < sizeof(struct command)) {
		ret = -EINVAL;
		vps_err("readable_size(%d) is less than message size(%lu)\n",
				readable_size, sizeof(struct message));
		dbg_print_ctrl(ctrl);
		dbg_print_msg(msg, cmd);
		goto p_err;
	}

	updated_rptr = __copy_command_from_line(base, sgmt_len, msg->data, cmd,
							(u32)sizeof(struct command));

	ctrl->rptr = updated_rptr;

p_err:
	return ret;
}

void mbx_ipc_put_freq(u32 freq)
{
	header->freq_in_use = freq;
}
EXPORT_SYMBOL_GPL(mbx_ipc_put_freq);

#ifndef CONFIG_VPS_KUNIT_TEST
void dbg_print_msg(struct message *msg, struct command *cmd)
{
	if (check_null(msg))
		return;

	vps_raw("%-10s %-4s %-4s %-6s %-6s %-12s %-6s\n", "MAGIC", "MID", "CMD", "LEN", "DATA",
		"CMD_PAYLOAD", "CMD_LEN");
	vps_raw("------------------------------------------------------------------------------\n");
	vps_raw("0x%-8X %-4d %-4d 0x%-4X 0x%-4X 0x%-10X 0x%-4X\n", msg->magic, msg->mid,
		msg->command, msg->length, msg->data, cmd->payload, cmd->length);

	switch (msg->command) {
	case (COMMAND_LOAD):
		vps_raw("cmd_load->oid: (%d)\n", cmd->c.load.oid);
		break;
	case (COMMAND_PROCESS):
		vps_raw("cmd_process->oid: (%d), cmd_process->fid: (%d)\n", cmd->c.process.oid,
			cmd->c.process.fid);
		break;
	case (COMMAND_DONE):
		vps_raw("cmd_done->fid: (0x%x)\n", cmd->c.done.fid);
		break;
	case (COMMAND_NDONE):
		vps_raw("cmd_ndone->fid: (0x%x), cmd_ndone->error: (0x%x)\n", cmd->c.ndone.fid,
			cmd->c.ndone.error);
		break;
	default:
		break;
	}
	vps_raw("------------------------------------------------------------------------------\n");
}

#endif

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
static struct pkt_vps_mbx_ipc_ops vps_mbx_ipc_ops = {
	.mailbox_init = mailbox_init,
	.mailbox_deinit = mailbox_deinit,
	.mbx_ipc_peek_msg = mbx_ipc_peek_msg,
	.mbx_ipc_get_msg = mbx_ipc_get_msg,
	.mbx_ipc_get_cmd = mbx_ipc_get_cmd,
	.get_readable_size = __get_readable_size,
	.get_writable_size = __get_writable_size,
	.copy_message_from_line = __copy_message_from_line,
	.copy_message_to_line = __copy_message_to_line,
	.copy_command_from_line = __copy_command_from_line,
	.copy_command_to_line = __copy_command_to_line,
	.wait_for_mem_value = wait_for_mem_value,
	.dbg_print_ctrl = dbg_print_ctrl,
};

struct pkt_vps_mbx_ipc_ops *pablo_kunit_get_vps_mbx_ipc(void)
{
	return &vps_mbx_ipc_ops;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_vps_mbx_ipc);
#endif

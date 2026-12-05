/* SPDX-License-Identifier: GPL-2.0 */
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

#ifndef _MAILBOX_IPC_
#define _MAILBOX_IPC_

#include "pablo-mem.h"
#include "pablo-mailbox.h"
#include "pablo-mailbox-msg.h"
#include "pablo-vps-config.h"

#define EPARAM		41
#define ERESOURCE	43
#define EALIGN		44
#define E_RESP_BASE	0x100
#define E_RESP_DD_BASE	0x200

enum err_cmnd_response {
	ERR_NO_ERR = 0,
	/* error but handled, special enum value use internally*/
	ERR_HANDLED = (E_RESP_BASE + 1),
	VPS_HW_RUN = ERR_HANDLED,
	/* No error, it is to cancel next job */
	ERR_CANCEL_NEXT_JOB = (E_RESP_BASE + 2),

	/* align with DD */
	ERR_TIMEOUT = (E_RESP_BASE + 3),
	ERR_TOO_BIG_MSG_ID = (E_RESP_BASE + 4),
	ERR_MSG_ID_NOT_FREE = (E_RESP_BASE + 5),
	ERR_TOO_BIG_CMND_ID = (E_RESP_BASE + 6),
	ERR_CMND_ID_NO_PROC_FUNC = (E_RESP_BASE + 7),
	ERR_WRONG_OBJ_ID = (E_RESP_BASE + 8),
	ERR_CMND_NOT_ALLOWED_FOR_STATE = (E_RESP_BASE + 9),
	ERR_INVALID_DM_BINARY = (E_RESP_BASE + 10),

	ERR_LOAD_NULL_PAYLOAD = (E_RESP_BASE + 20),
	ERR_LOAD_INVALID_NPE_OBJ = (E_RESP_BASE + 21),
	ERR_LOAD_INVALID_CASIP_VGO = (E_RESP_BASE + 22),
	ERR_LOAD_INVALID_PARAM_TYPE = (E_RESP_BASE + 23),

	ERR_PROC_NULL_PAYLOAD = (E_RESP_BASE + 30),
	ERR_PROC_CMD_OBJ_PURGED = (E_RESP_BASE + 31),
	ERR_PROC_PUT_JOBQUEUE_FAIL = (E_RESP_BASE + 32),
	ERR_PROC_PREPARE_FAIL = (E_RESP_BASE + 33),
	ERR_PROC_INVALID_ADDR = (E_RESP_BASE + 34),
	ERR_PROC_NPE_OVERLAPPED = (E_RESP_BASE + 35),
	ERR_PROC_CASIP_DMA_BUS = (E_RESP_BASE + 36),
	ERR_PROC_CASIP_KERNEL = (E_RESP_BASE + 37),
	ERR_PROC_BUFFER_CNTS = (E_RESP_BASE + 38),
	ERR_PROC_HARDWARE_LIMITATION = (E_RESP_BASE + 39),
	ERR_PROC_VM_EXCEEDED_RANGE = (E_RESP_BASE + 40),
	ERR_PROC_CTI_NO_TILE_INFO = (E_RESP_BASE + 41),

	ERR_PURGE_WAIT_FAIL = (E_RESP_BASE + 50),
	ERR_POWERDOWN_LOADED_PROCESS = (E_RESP_BASE + 51),
	ERR_PROFILE_NOTIFY = (E_RESP_BASE + 52),
	ERR_UT_EXCEED_UT_IDX_MAX = (E_RESP_BASE + 53),
	ERR_INVALID_POLICY = (E_RESP_BASE + 54),
	ERR_CANT_CHANGE_POLICY = (E_RESP_BASE + 55),
	ERR_CORE_CTL = (E_RESP_BASE + 56),
	ERR_TIMEOUT_RECOVERED = (E_RESP_BASE + 57),
	ERR_PWR_GATING = (E_RESP_BASE + 58),

	ERR_GOLDEN_CMP_FAIL = (E_RESP_BASE + 70),
	ERR_STL_TEST_FAILED = (E_RESP_BASE + 71),

	ERR_RETURN_MAX = (E_RESP_BASE + 256),

	/* device driver error code */
	ERR_DD_LOAD_DUPLICATED_GRAPH_ID = (E_RESP_DD_BASE + 0x1),
	ERR_DD_LOAD_DUPLICATED_JOB_ID = (E_RESP_DD_BASE + 0x2),
	ERR_DD_LOAD_UNLOAD_TIMEOUT = (E_RESP_DD_BASE + 0x3),
};

int mbx_ipc_put(char *underlay, struct mailbox_ctrl *ctrl, struct message *msg,
					struct command *cmd);
int mbx_ipc_peek_msg(char *underlay, struct mailbox_ctrl *ctrl,
						struct message *msg);
int mbx_ipc_get_msg(char *underlay, struct mailbox_ctrl *ctrl,
						struct message *msg);
int mbx_ipc_get_cmd(char *underlay, struct mailbox_ctrl *ctrl,
						struct message *msg, struct command *cmd);
int mailbox_init(struct mailbox_hdr *mbox_hdr);
void mailbox_deinit(void);
void mbx_ipc_put_freq(u32 freq);
#ifdef CONFIG_VPS_KUNIT_TEST
#define dbg_print_msg(x, y)	do {} while (0)
#else
void dbg_print_msg(struct message *msg, struct command *cmd);
#endif
void dbg_print_ctrl(struct mailbox_ctrl *ctrl);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
struct pkt_vps_mbx_ipc_ops {
	int (*mailbox_init)(struct mailbox_hdr *mbox_hdr);
	void (*mailbox_deinit)(void);
	int (*mbx_ipc_peek_msg)(char *underlay, struct mailbox_ctrl *ctrl,
			struct message *msg);
	int (*mbx_ipc_get_msg)(char *underlay, struct mailbox_ctrl *ctrl,
			struct message *msg);
	int (*mbx_ipc_get_cmd)(char *underlay, struct mailbox_ctrl *ctrl,
			struct message *msg, struct command *cmd);
	u32 (*get_readable_size)(u32 wptr, u32 rptr);
	u32 (*get_writable_size)(u32 sgmt_len, u32 wptr, u32 rptr);
	u32 (*copy_message_from_line)(char *base, u32 sgmt_len, u32 rptr,
		struct message *msg);
	u32 (*copy_message_to_line)(char *base, u32 sgmt_len, u32 wptr,
		const struct message *msg);
	u32 (*copy_command_from_line)(char *base, u32 sgmt_len, u32 rptr,
		void *cmd, u32 cmd_size);
	u32 (*copy_command_to_line)(char *base, u32 sgmt_len, u32 wptr,
		const void *cmd, u32 cmd_size);
	int (*wait_for_mem_value)(u32 *addr, const u32 expected,
		int ms_timeout);
	void (*dbg_print_ctrl)(struct mailbox_ctrl *ctrl);
};

struct pkt_vps_mbx_ipc_ops *pablo_kunit_get_vps_mbx_ipc(void);
#endif

#endif

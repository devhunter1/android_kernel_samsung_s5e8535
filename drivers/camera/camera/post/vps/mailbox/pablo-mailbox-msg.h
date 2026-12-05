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

#ifndef MAILBOX_MSG_H_
#define MAILBOX_MSG_H_

#define MESSAGE_MAGIC 0xC0DECAFE
#define MESSAGE_MARK  0xDEADC0DE

struct cmd_load {
	u32 oid; /* object id */
	u32 n_param; /* The number of load parameters */
	u32 flags;
	u32 priority;
	u32 deadline;
};

struct cmd_unload {
	u32 oid;
};

struct cmd_process {
	u32 oid; /* oid is the same as the graph id */
	u32 fid; /* job id */
	u32 n_param; /* The number of execute parameters */
	u32 priority;
	u32 deadline; /* in millisecond */
	u32 flags; /* feature bit fields */
};

struct cmd_profile_ctl {
	u32 oid;
	u32 ctl;
};

struct cmd_purge {
	u32 oid;
};

struct cmd_fw_test {
	u32 param; /* Number of testcase to be executed */
};

struct cmd_done {
	u32 fid;
	u32 request_specific_value;
};

struct cmd_ndone {
	u32 fid;
	u32 error; /* error code */
};

enum message_cmd {
	COMMAND_LOAD,
	COMMAND_UNLOAD,
	COMMAND_PROCESS,
	COMMAND_PROFILE_CTL,
	COMMAND_PURGE,
	COMMAND_CANCEL,
	COMMAND_FW_TEST,
	COMMAND_PWR_DN,
	COMMAND_H2F_MAX_ID,
	COMMAND_DONE = 100,
	COMMAND_NDONE,
	COMMAND_F2H_MAX_ID
};

static const char *const cmd_str[] = {
	"COMMAND_LOAD",	       "COMMAND_UNLOAD", "COMMAND_PROCESS",
	"COMMAND_PROFILE_CTL", "COMMAND_PURGE",	 "COMMAND_CANCEL",
	"COMMAND_FW_TEST",     "COMMAND_PWR_DN", "COMMAND_H2F_MAX_ID"
};

struct message {
	u32 magic; /* magic number */
	u32 mid; /* message id */
	u32 command; /* command id */
	u32 length; /* size in bytes */
	u32 self; /* self pointer */
	u32 data; /* the pointer of command */
};

struct command {
	union {
		struct cmd_load load;
		struct cmd_unload unload;
		struct cmd_process process;
		struct cmd_process cancel;
		struct cmd_profile_ctl profile_ctl;
		struct cmd_fw_test fw_test;
		struct cmd_purge purge;
		struct cmd_done done;
		struct cmd_ndone ndone;
	} c; /* specific command properties */

	u32 length; /* the size of payload */
	u32 payload;
};
#endif

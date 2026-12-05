/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef PABLO_EIST_H
#define PABLO_EIST_H

#include <linux/types.h>

enum pablo_eist_cmd {
	PABLO_EIST_CMD_UNKNOWN,
	PABLO_EIST_CMD_GET_STREAM,
	PABLO_EIST_CMD_GET_BINARY,
	PABLO_EIST_CMD_GET_STREAM_STATUS,
	PABLO_EIST_CMD_STREAM_EVENT,
	PABLO_EIST_CMD_MAX,
};

enum pablo_eist_sock_data_type {
	PABLO_EIST_SOCK_DATA_TYPE_UNKNOWN,
	PABLO_EIST_SOCK_DATA_TYPE_STR,
	PABLO_EIST_SOCK_DATA_TYPE_BIN,
	PABLO_EIST_SOCK_DATA_TYPE_MAX,
};

enum pablo_eist_sock_msg_type {
	PABLO_EIST_SOCK_REQUEST,
	PABLO_EIST_SOCK_RESPONSE,
	PABLO_EIST_SOCK_ACK,
	PABLO_EIST_SOCK_EVENT,
	PABLO_EIST_SOCK_MSG_TYPE_MAX,
};

struct pablo_eist_sock_hdr_opt {
	bool has;
	u32 stream_id;
	bool stream_on;
};

struct pablo_eist_sock_hdr {
	char *buf;
	unsigned long id;
	unsigned long size;
	enum pablo_eist_cmd cmd;
	enum pablo_eist_sock_msg_type type;
	enum pablo_eist_sock_data_type data_type;
	struct pablo_eist_sock_hdr_opt opt;
	struct pablo_json *json_opt;
};

struct pablo_eist_cmd_map {
	const char *cmd_str;
	enum pablo_eist_cmd cmd;
};

#if IS_ENABLED(CONFIG_PABLO_EIST_SERVER)
int pablo_eist_start(void);
void pablo_eist_stop(void);
bool pablo_eist_is_working(void);
int pablo_eist_send_msg(struct pablo_eist_sock_hdr *hdr, char *payload, unsigned long size,
			bool async);
#else
#define pablo_eist_start() do_nothing_0
#define pablo_eist_stop() do_nothing
#define pablo_eist_is_working() do_nothing_0
#define pablo_eist_send_msg(args...) do_nothing_0
#endif

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
struct pablo_kunit_eist_func {
	const struct pablo_eist_cmd_map *cmd_map;
	int (*parse_eist_cmd)(char *recv_buf, struct pablo_eist_sock_hdr *hdr);
	int (*handle_get_binary)(struct pablo_eist_sock_hdr *hdr);
	int (*handle_get_stream)(struct pablo_eist_sock_hdr *hdr);
	const char *(*get_eist_cmd_str)(enum pablo_eist_cmd);
	enum pablo_eist_cmd (*get_eist_cmd)(const char *str_cmd);
	int (*handle_eist_cmd)(char *buf, size_t size);
	int (*async_send)(struct pablo_eist_sock_hdr *hdr, char *payload, unsigned long size);
	int (*sync_send)(struct pablo_eist_sock_hdr *hdr, char *payload, unsigned long size);
};
struct pablo_kunit_eist_func *pablo_kunit_get_eist_test(void);
#endif

#endif /* PABLO_EIST_H */

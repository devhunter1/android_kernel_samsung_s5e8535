// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#define pr_fmt(fmt) "[@][" KBUILD_MODNAME "] pablo-eist: %s: " fmt, __func__

#include <linux/kernel.h>
#include "pablo-mem.h"
#include "pablo-json.h"
#include "pablo-stream-info.h"
#include "pablo-sock.h"
#include "pablo-eist.h"

#define EIST_MAX_OF_CONS 1
#define EIST_HDR_BUF_SIZE 256

#define EIST_HDR_CMD "cmd"
#define EIST_HDR_REQ_ID "rid"
#define EIST_HDR_OPT "hdr_opt"

struct pablo_eist_send_work {
	struct work_struct work;
	struct pablo_eist_sock_hdr hdr;
	char *payload;
	unsigned long size;
};

struct pablo_eist_ctrl {
	bool initialized;
	struct mutex mlock;
} eist_ctrl;

static const struct pablo_eist_cmd_map eist_cmd_map[] = {
	{ "unknown", PABLO_EIST_CMD_UNKNOWN },
	{ "get_stream", PABLO_EIST_CMD_GET_STREAM },
	{ "get_binary", PABLO_EIST_CMD_GET_BINARY },
	{ "get_stream_status", PABLO_EIST_CMD_GET_STREAM_STATUS },
	{ "stream_event", PABLO_EIST_CMD_STREAM_EVENT },
};

static const char *const eist_sock_msg_type_str[] = {
	"req",
	"res",
	"ack",
	"event",
};

static const char *const eist_sock_data_type_str[] = {
	"unknown",
	"str",
	"bin",
};

#define EIST_SOCK_MSG_TYPE_STR(type)                                                               \
	((type) < PABLO_EIST_SOCK_MSG_TYPE_MAX ? eist_sock_msg_type_str[type] : "unknown")
#define EIST_SOCK_DATA_TYPE_STR(type)                                                              \
	((type) < PABLO_EIST_SOCK_DATA_TYPE_MAX ? eist_sock_data_type_str[type] : "unknown")
#define ON_OFF_STR(on) ((on) ? "on" : "off")

static enum pablo_eist_cmd _get_eist_cmd(const char *str_cmd)
{
	for (size_t i = 0; i < ARRAY_SIZE(eist_cmd_map); i++) {
		if (!strncmp(str_cmd, eist_cmd_map[i].cmd_str, strlen(str_cmd)))
			return eist_cmd_map[i].cmd;
	}

	return PABLO_EIST_CMD_UNKNOWN;
}

static const char *_get_eist_cmd_str(enum pablo_eist_cmd cmd)
{
	for (size_t i = 0; i < ARRAY_SIZE(eist_cmd_map); i++) {
		if (eist_cmd_map[i].cmd == cmd)
			return eist_cmd_map[i].cmd_str;
	}

	return "unknown";
}

static int _handle_get_stream(struct pablo_eist_sock_hdr *hdr)
{
	char *stream, *stream_ptr;
	ssize_t stream_size;
	uint stream_id = IS_STREAM_COUNT;
	char stream_default[] = "{\"stream\":[]}";
	struct pablo_eist_sock_hdr res_hdr;
	bool with_ip_info = false;
	int ret;

	stream = pablo_zalloc(STREAM_BUF_SIZE_MAX, GFP_KERNEL);
	if (!stream)
		return -ENOMEM;

	if (hdr->cmd == PABLO_EIST_CMD_GET_STREAM) {
		with_ip_info = true;
		if (hdr->json_opt) {
			stream_id = pablo_json_get_property_llong(hdr->json_opt, "stream_id");
			if (stream_id >= IS_STREAM_COUNT) {
				pr_err("invalid stream id %d", stream_id);
				pablo_free(stream);
				return -EINVAL;
			}
			pr_info("get stream_id %d\n", stream_id);
		}
	}

	stream_size =
		pablo_make_stream_info_json(stream, STREAM_BUF_SIZE_MAX, stream_id, with_ip_info);
	if (stream_size <= 0) {
		pr_warn("failed to get stream info\n");
		stream_ptr = stream_default;
		stream_size = (ssize_t)sizeof(stream_default);
	} else {
		stream_ptr = stream;
	}

	res_hdr.id = hdr->id;
	res_hdr.cmd = hdr->cmd;
	res_hdr.type = PABLO_EIST_SOCK_RESPONSE;
	res_hdr.data_type = PABLO_EIST_SOCK_DATA_TYPE_STR;
	res_hdr.size = (unsigned long)stream_size;

	ret = pablo_eist_send_msg(&res_hdr, stream_ptr, res_hdr.size, false);

	pablo_free(stream);

	return ret;
}

static int _handle_get_binary(struct pablo_eist_sock_hdr *hdr)
{
	char *bin;
	size_t size = SZ_32M;
	struct pablo_eist_sock_hdr res_hdr;
	int ret;

	bin = pablo_zalloc(size, GFP_KERNEL);
	if (!bin)
		return -ENOMEM;

	/* TODO: get binary from pablo */

	res_hdr.id = hdr->id;
	res_hdr.cmd = PABLO_EIST_CMD_GET_BINARY;
	res_hdr.type = PABLO_EIST_SOCK_RESPONSE;
	res_hdr.data_type = PABLO_EIST_SOCK_DATA_TYPE_BIN;
	res_hdr.size = size;

	ret = pablo_eist_send_msg(&res_hdr, bin, size, false);

	pablo_free(bin);

	return ret;
}

static int _parse_eist_cmd(char *buf, struct pablo_eist_sock_hdr *hdr)
{
	struct pablo_json *root;
	char *str_cmd, *str_rid;
	int ret = 0;

	hdr->buf = buf;
	root = pablo_json_create(hdr->buf, 32);
	str_cmd = pablo_json_get_property_value(root, EIST_HDR_CMD);
	str_rid = pablo_json_get_property_value(root, EIST_HDR_REQ_ID);
	hdr->json_opt = pablo_json_get_property(root, EIST_HDR_OPT);

	if (str_rid) {
		ret = kstrtoul(str_rid, 0, &hdr->id);
		if (ret) {
			pr_err("Invalid id %ld ret %d\n", hdr->id, ret);
			goto parse_err;
		}
	}
	hdr->cmd = _get_eist_cmd(str_cmd);

parse_err:

	pablo_json_destroy(root);

	return ret;
}

static int pablo_eist_cmd_handler(char *buf, size_t size)
{
	struct pablo_eist_sock_hdr hdr;
	int ret;

	if (!buf || !size)
		return -EINVAL;

	ret = _parse_eist_cmd(buf, &hdr);
	if (ret)
		return ret;

	switch (hdr.cmd) {
	case PABLO_EIST_CMD_GET_STREAM:
	case PABLO_EIST_CMD_GET_STREAM_STATUS:
		return _handle_get_stream(&hdr);
	case PABLO_EIST_CMD_GET_BINARY:
		return _handle_get_binary(&hdr);
	default:
		pr_info("nothing to do : %d\n", hdr.cmd);
		break;
	}

	return 0;
}

int pablo_eist_start(void)
{
	int ret;

	if (!IS_ENABLED(CONFIG_PABLO_EIST_SERVER)) {
		pr_err("EIST server is not enabled");
		return -ENODEV;
	}

	if (eist_ctrl.initialized)
		return 0;

	ret = pablo_eist_server_start(pablo_eist_cmd_handler, EIST_MAX_OF_CONS);
	if (ret) {
		pr_err("failed to start EIST server, ret : %d", ret);
		return ret;
	}

	mutex_init(&eist_ctrl.mlock);

	eist_ctrl.initialized = true;

	return 0;
}
EXPORT_SYMBOL_GPL(pablo_eist_start);

void pablo_eist_stop(void)
{
	pablo_eist_server_stop();
	memset(&eist_ctrl, 0x0, sizeof(struct pablo_eist_ctrl));
}
EXPORT_SYMBOL_GPL(pablo_eist_stop);

bool pablo_eist_is_working(void)
{
	if (!eist_ctrl.initialized)
		return false;

	if (!pablo_eist_server_is_working())
		return false;

	return true;
}
EXPORT_SYMBOL_GPL(pablo_eist_is_working);

static char *pablo_eist_make_hdr_opt_json(const struct pablo_eist_sock_hdr *hdr, char *buf,
					  size_t *rem)
{
	char *p = buf;

	p = pablo_json_object_open(p, "hdr_opt", rem);

	switch (hdr->cmd) {
	case PABLO_EIST_CMD_STREAM_EVENT:
		p = pablo_json_uint(p, "stream_id", hdr->opt.stream_id, rem);
		p = pablo_json_str(p, "event", ON_OFF_STR(hdr->opt.stream_on), rem);
		break;
	default:
		break;
	}

	p = pablo_json_object_close(p, rem);

	return p;
}

static size_t pablo_eist_make_hdr_json(const struct pablo_eist_sock_hdr *hdr, char *buf,
				       size_t size)
{
	size_t rem = size;
	char *p;

	p = pablo_json_object_open(buf, NULL, &rem);
	p = pablo_json_uint(p, "rid", hdr->id, &rem);
	p = pablo_json_str(p, "cmd", _get_eist_cmd_str(hdr->cmd), &rem);
	p = pablo_json_uint(p, "size", hdr->size, &rem);
	p = pablo_json_str(p, "type", EIST_SOCK_MSG_TYPE_STR(hdr->type), &rem);
	p = pablo_json_str(p, "data_type", EIST_SOCK_DATA_TYPE_STR(hdr->data_type), &rem);
	if (hdr->opt.has)
		p = pablo_eist_make_hdr_opt_json(hdr, p, &rem);
	p = pablo_json_object_close(p, &rem);
	p = pablo_json_end(p, &rem);
	*(p++) = '\n';
	rem--;

	return size - rem;
}

static int pablo_eist_sync_send(struct pablo_eist_sock_hdr *hdr, char *payload, unsigned long size)
{
	int ret;
	char *hdr_buf;
	unsigned long hdr_size;

	mutex_lock(&eist_ctrl.mlock);

	hdr_buf = pablo_zalloc(EIST_HDR_BUF_SIZE, GFP_KERNEL);
	hdr->id = pablo_eist_server_get_send_id();
	hdr_size = pablo_eist_make_hdr_json(hdr, hdr_buf, EIST_HDR_BUF_SIZE);

	ret = pablo_eist_server_send(hdr_buf, hdr_size);
	if (ret < 0) {
		pr_err("failed to send header, ret :%d\n", ret);
		goto err_send;
	}

	if (payload) {
		ret = pablo_eist_server_send(payload, size);
		if (ret < 0)
			pr_err("failed to send payload, ret :%d\n", ret);
	}

err_send:
	pablo_free(hdr_buf);
	mutex_unlock(&eist_ctrl.mlock);

	return ret;
}

static void eist_send_work_func(struct work_struct *data)
{
	struct pablo_eist_send_work *send_work =
		container_of((void *)data, struct pablo_eist_send_work, work);

	pablo_eist_sync_send(&send_work->hdr, send_work->payload, send_work->size);

	pablo_free(send_work->payload);
	pablo_free(send_work);
}

static int pablo_eist_async_send(struct pablo_eist_sock_hdr *hdr, char *payload, unsigned long size)
{
	struct pablo_eist_send_work *send_work;

	send_work = pablo_zalloc(sizeof(*send_work), GFP_KERNEL);
	if (!send_work)
		return -ENOMEM;

	memcpy(&send_work->hdr, hdr, sizeof(*hdr));

	/* payload is optional */
	if (payload && size > 0) {
		send_work->payload = pablo_zalloc(size, GFP_KERNEL);
		if (!send_work->payload) {
			pablo_free(send_work);
			return -ENOMEM;
		}
		memcpy(send_work->payload, payload, size);
		send_work->size = size;
	}

	INIT_WORK(&send_work->work, eist_send_work_func);
	schedule_work(&send_work->work);

	return 0;
}

int pablo_eist_send_msg(struct pablo_eist_sock_hdr *hdr, char *payload, unsigned long size,
			bool async)
{
	if (!hdr)
		return -EINVAL;

	if (async)
		return pablo_eist_async_send(hdr, payload, size);

	return pablo_eist_sync_send(hdr, payload, size);
}
KUNIT_EXPORT_SYMBOL(pablo_eist_send_msg);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
static struct pablo_kunit_eist_func eist_func = {
	.cmd_map = eist_cmd_map,
	.parse_eist_cmd = _parse_eist_cmd,
	.handle_get_binary = _handle_get_binary,
	.handle_get_stream = _handle_get_stream,
	.get_eist_cmd_str = _get_eist_cmd_str,
	.get_eist_cmd = _get_eist_cmd,
	.handle_eist_cmd = pablo_eist_cmd_handler,
	.async_send = pablo_eist_async_send,
	.sync_send = pablo_eist_sync_send,
};

struct pablo_kunit_eist_func *pablo_kunit_get_eist_test(void)
{
	return &eist_func;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_eist_test);
#endif

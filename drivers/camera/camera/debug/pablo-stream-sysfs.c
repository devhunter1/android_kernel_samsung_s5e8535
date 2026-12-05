// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#define pr_fmt(fmt) "[@][" KBUILD_MODNAME "] pablo-stream-sysfs: " fmt

#include "pablo-debug.h"
#include "is-core.h"
#include "pablo-kernel-variant.h"
#include "pablo-stream-info.h"
#include "pablo-eist.h"

#define WRITABLE_PAGE_SIZE (PAGE_SIZE - 1)

enum pablo_stream_info_mode {
	PABLO_STREAM_INFO_MODE_DEFAULT,
	PABLO_STREAM_INFO_MODE_STREAMS = PABLO_STREAM_INFO_MODE_DEFAULT,
	PABLO_STREAM_INFO_MODE_IP,
	PABLO_STREAM_INFO_MODE_STREAM_IP,
	PABLO_STREAM_INFO_MODE_GET_REMAINED,
	PABLO_STREAM_INFO_MODE_MAX,
};
struct pablo_stream_sysfs_param {
	enum pablo_stream_info_mode mode;
	u32 stream_id;
	u32 group_id;
	int total_size;
	int remained_size;
};

static struct pablo_stream_sysfs_param pablo_stream_info_param;
static char *internal_buf;

static int pablo_stream_info_set(const char *val, const struct kernel_param *kp);
static int pablo_stream_info_get(char *buffer, const struct kernel_param *kp);
static const struct kernel_param_ops pablo_stream_info_param_ops = {
	.set = pablo_stream_info_set,
	.get = pablo_stream_info_get,
};
module_param_cb(debug_stream_info, &pablo_stream_info_param_ops, &pablo_stream_info_param, 0644);

static int make_stream_ip_info_json(char *buffer, size_t buf_size, u32 stream_id, u32 group_id,
			      enum pablo_stream_info_mode mode)
{
	if (mode == PABLO_STREAM_INFO_MODE_IP)
		return pablo_make_hw_ip_info_json(buffer, buf_size, stream_id, group_id);

	return pablo_make_stream_info_json(buffer, buf_size, stream_id,
					  (mode == PABLO_STREAM_INFO_MODE_STREAM_IP));
}

static int get_stream_ip_info_with_retry(char *buffer, size_t buf_size, u32 stream_id, u32 group_id,
					 enum pablo_stream_info_mode mode)
{
	int ret;
	u32 try_page_num = 1;
	size_t new_len, available_size = buf_size;
	char *new_buf;

	ret = make_stream_ip_info_json(buffer, buf_size, stream_id, group_id, mode);
	if (ret != -ENOMEM)
		return ret;

	while (try_page_num < SUPPORT_PAGE_NUM_MAX) {
		new_len = available_size + PAGE_SIZE;
		new_buf = internal_buf ?
				  pkv_kvrealloc(internal_buf, available_size, new_len, GFP_KERNEL) :
				  pablo_zalloc(new_len, GFP_KERNEL);
		if (!new_buf)
			return -ENOMEM;

		available_size = new_len;
		internal_buf = new_buf;

		ret = make_stream_ip_info_json(internal_buf, new_len, stream_id, group_id, mode);
		if (ret > 0)
			return ret;

		try_page_num++;
	}

	pr_err("Exceed the max number of supported kernel pages\n");

	return -ENOMEM;
}

static int get_streams_info(char *buffer, size_t buf_size)
{
	return get_stream_ip_info_with_retry(buffer, buf_size, IS_STREAM_COUNT, GROUP_ID_MAX,
					     PABLO_STREAM_INFO_MODE_STREAMS);
}

static int get_stream_ip_info(char *buffer, size_t buf_size, u32 stream_id)
{
	return get_stream_ip_info_with_retry(buffer, buf_size, stream_id, GROUP_ID_MAX,
					     PABLO_STREAM_INFO_MODE_STREAM_IP);
}

static int get_ip_info(char *buffer, size_t buf_size, u32 stream_id, u32 group_id)
{
	return get_stream_ip_info_with_retry(buffer, buf_size, stream_id, group_id,
					     PABLO_STREAM_INFO_MODE_IP);
}

static void clear_preset(struct pablo_stream_sysfs_param *param)
{
	if (internal_buf) {
		pablo_free(internal_buf);
		internal_buf = NULL;
	}
	param->mode = PABLO_STREAM_INFO_MODE_STREAMS;
	param->remained_size = param->total_size = 0;
}

static int pablo_stream_info_set(const char *val, const struct kernel_param *kp)
{
	struct pablo_stream_sysfs_param *param = (struct pablo_stream_sysfs_param *)kp->arg;
	int ret = -EINVAL;
	int argc;
	char **argv;
	u32 stream_id, group_id;

	clear_preset(param);

	argv = argv_split(GFP_KERNEL, val, &argc);
	if (!argv) {
		pr_err("No argument!\n");
		return ret;
	}

	if (argc < 1) {
		pr_err("Not enough parameters. %d < 1\n", argc);
		goto func_exit;
	}

	if (!strncmp(argv[0], "ip", 2)) {
		if (argc < 3) {
			pr_err("Not enough parameters. %d < 3\n", argc);
			goto func_exit;
		}

		ret = kstrtouint(argv[1], 0, &stream_id);
		if (ret || stream_id >= IS_STREAM_COUNT) {
			pr_err("Invalid stream %d ret %d\n", stream_id, ret);
			goto func_exit;
		}

		ret = kstrtouint(argv[2], 0, &group_id);
		if (ret || group_id >= GROUP_ID_MAX) {
			pr_err("Invalid group id %d ret %d\n", group_id, ret);
			goto func_exit;
		}

		param->stream_id = stream_id;
		param->group_id = group_id;
		param->mode = PABLO_STREAM_INFO_MODE_IP;
	} else if (!strncmp(argv[0], "stream", 6)) {
		if (argc < 2) {
			pr_err("Not enough parameters. %d < 3\n", argc);
			goto func_exit;
		}

		ret = kstrtouint(argv[1], 0, &stream_id);
		if (ret || stream_id >= IS_STREAM_COUNT) {
			pr_err("Invalid stream %d ret %d\n", stream_id, ret);
			goto func_exit;
		}

		param->stream_id = stream_id;
		param->group_id = GROUP_ID_MAX;
		param->mode = PABLO_STREAM_INFO_MODE_STREAM_IP;
	} else if (!strncmp(argv[0], "start_server", 12)) {
		ret = pablo_eist_start();
	} else {
		pr_err("Invalid argument\n");
	}

func_exit:
	argv_free(argv);
	return ret;
}

static int pablo_stream_info_get(char *buffer, const struct kernel_param *kp)
{
	int ret = -EINVAL;
	size_t offset = 0, wr_size;
	size_t buf_size = WRITABLE_PAGE_SIZE;
	struct pablo_stream_sysfs_param *param = (struct pablo_stream_sysfs_param *)kp->arg;

	if (param->mode >= PABLO_STREAM_INFO_MODE_MAX)
		goto err_exit;

	if (param->mode == PABLO_STREAM_INFO_MODE_GET_REMAINED) {
		if (param->total_size >= param->remained_size) {
			wr_size = (param->remained_size >= WRITABLE_PAGE_SIZE) ?
					  WRITABLE_PAGE_SIZE :
					  param->remained_size;
			offset = param->total_size - param->remained_size;
			param->remained_size = param->remained_size - wr_size;
		} else {
			goto err_exit;
		}
	} else {
		if (param->mode == PABLO_STREAM_INFO_MODE_STREAMS)
			ret = get_streams_info(buffer, buf_size);
		else if (param->mode == PABLO_STREAM_INFO_MODE_IP)
			ret = get_ip_info(buffer, buf_size, param->stream_id, param->group_id);
		else if (param->mode == PABLO_STREAM_INFO_MODE_STREAM_IP)
			ret = get_stream_ip_info(buffer, buf_size, param->stream_id);

		if (ret < 0)
			goto err_exit;

		param->total_size = ret;
		wr_size = (param->total_size >= WRITABLE_PAGE_SIZE) ? WRITABLE_PAGE_SIZE :
								      param->total_size;
		param->remained_size = param->total_size - wr_size;
	}

	if (internal_buf)
		memcpy(buffer, internal_buf + offset, wr_size);

	if (param->remained_size <= 0)
		clear_preset(param);
	else
		param->mode = PABLO_STREAM_INFO_MODE_GET_REMAINED;

	return wr_size;

err_exit:
	clear_preset(param);
	return ret;
}

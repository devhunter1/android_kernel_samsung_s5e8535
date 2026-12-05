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

#define pr_fmt(fmt) "[@][" KBUILD_MODNAME "] %s: " fmt, __func__

#include <linux/kernel.h>
#include "pablo-mem.h"
#include "pablo-eist.h"
#include "pablo-eist-mbox.h"

static int pablo_eist_mbox_add_opt_stream(enum pablo_eist_dbg_msg_type msg_type, void *dbg_msg,
					  struct pablo_eist_sock_hdr *hdr)
{
	struct pablo_eist_dbg_msg *msg = (struct pablo_eist_dbg_msg *)dbg_msg;

	hdr->cmd = PABLO_EIST_CMD_STREAM_EVENT;
	hdr->type = PABLO_EIST_SOCK_EVENT;
	hdr->data_type = PABLO_EIST_SOCK_DATA_TYPE_STR;

	hdr->opt.has = true;
	hdr->opt.stream_id = msg->instance_id;
	hdr->opt.stream_on = (msg_type == DBG_MSG_STREAM_ON) ? true : false;

	return 0;
}

static int pablo_eist_mbox_fill_hdr_opt(enum pablo_eist_dbg_msg_type msg_type, void *dbg_msg,
					   struct pablo_eist_sock_hdr *hdr)
{
	if (!hdr || !dbg_msg) {
		pr_err("invalid param, hdr %pK, dbg_msg %pK\n", hdr, dbg_msg);
		return -EINVAL;
	}

	switch (msg_type) {
	case DBG_MSG_STREAM_ON:
	case DBG_MSG_STREAM_OFF:
		return pablo_eist_mbox_add_opt_stream(msg_type, dbg_msg, hdr);
	default:
		return 0;
	}
}

int pablo_eist_debug_msg(enum pablo_eist_dbg_msg_type msg_type, ...)
{
	struct pablo_eist_sock_hdr hdr = { 0 };
	va_list args;
	void *dbg_msg;
	int ret;

	if (!pablo_eist_is_working())
		return -ENODEV;

	va_start(args, msg_type);

	dbg_msg = va_arg(args, void *);

	ret = pablo_eist_mbox_fill_hdr_opt(msg_type, dbg_msg, &hdr);
	if (ret) {
		pr_err("failed to make msg hdr opt\n");
		ret = -EINVAL;
		goto cleanup;
	}

	ret = pablo_eist_send_msg(&hdr, NULL, 0, true);
	if (ret < 0)
		pr_err("failed to send message: %d\n", ret);

cleanup:
	va_end(args);

	return ret;
}
EXPORT_SYMBOL_GPL(pablo_eist_debug_msg);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
static struct pablo_kunit_eist_mbox_func eist_mbox_func = {
	.add_opt_stream = pablo_eist_mbox_add_opt_stream,
	.fill_hdr_opt = pablo_eist_mbox_fill_hdr_opt,
};

struct pablo_kunit_eist_mbox_func *pablo_kunit_get_eist_mbox_test(void)
{
	return &eist_mbox_func;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_eist_mbox_test);
#endif

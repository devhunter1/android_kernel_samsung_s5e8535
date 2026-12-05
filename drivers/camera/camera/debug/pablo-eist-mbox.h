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

#ifndef PABLO_EIST_MBOX_H
#define PABLO_EIST_MBOX_H

#include "pablo-eist.h"

enum pablo_eist_dbg_msg_type {
	DBG_MSG_STREAM_ON,
	DBG_MSG_STREAM_OFF,
};

struct pablo_eist_dbg_msg {
	u32 instance_id;
};

#if IS_ENABLED(CONFIG_PABLO_EIST_SERVER)
int pablo_eist_debug_msg(enum pablo_eist_dbg_msg_type msg_type, ...);
#else
#define pablo_eist_debug_msg(args...) 0
#endif

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
struct pablo_kunit_eist_mbox_func {
	int (*add_opt_stream)(enum pablo_eist_dbg_msg_type msg_type, void *dbg_msg,
				 struct pablo_eist_sock_hdr *hdr);
	int (*fill_hdr_opt)(enum pablo_eist_dbg_msg_type msg_type, void *dbg_msg,
			       struct pablo_eist_sock_hdr *hdr);
};

struct pablo_kunit_eist_mbox_func *pablo_kunit_get_eist_mbox_test(void);
#endif

#endif /* PABLO_EIST_MBOX_H */

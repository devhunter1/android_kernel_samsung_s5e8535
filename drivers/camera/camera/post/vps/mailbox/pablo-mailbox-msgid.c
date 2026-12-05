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

#include <linux/kernel.h>

#include "pablo-vps-config.h"
#include "pablo-mailbox-msgid.h"
#include "pablo-vps-debug.h"


void vps_msgid_init(struct vps_msgid_pool *msgid_pool)
{
	msgid_pool->msgid_used_bit = 0;
}
EXPORT_SYMBOL_GPL(vps_msgid_init);

static int vps_msgid_check(struct vps_msgid_pool *msgid_pool, int msg_id)
{
	if (check_null(msgid_pool))
		return -EINVAL;

	if (msg_id < 0 || msg_id >= MAILBOX_MSG_MAX_NUM) {
		vps_err("invalid mid(%d)\n", msg_id);
		return -EINVAL;
	}

	if (!test_bit(msg_id, &msgid_pool->msgid_used_bit)) {
		vps_err("mid(%d) is empty\n", msg_id);
		return -EINVAL;
	}

	return 0;
}

int vps_msgid_destroy(struct vps_msgid_pool *msgid_pool, u32 msg_id)
{
	int ret = vps_msgid_check(msgid_pool, msg_id);

	if (ret < 0) {
		vps_err("failed to delete msgid_pool from mid(%d)\n", msg_id);
		return ret;
	}

	clear_bit(msg_id, &msgid_pool->msgid_used_bit);

	return 0;
}
EXPORT_SYMBOL_GPL(vps_msgid_destroy);

/* Returns an unoccupied message ID from msgid_pool.
 * returns -ENOSPC if there is not message ID available
 */
int vps_msgid_issue(struct vps_msgid_pool *msgid_pool, struct vps_msgid_info *msgid_info)
{
	int unused_index;

	if (check_null(msgid_pool))
		return -EINVAL;

	do {
		unused_index = ffz(msgid_pool->msgid_used_bit);
		if (unused_index >= MAILBOX_MSG_MAX_NUM)
			return -ENOSPC;

	} while (test_and_set_bit(unused_index, &msgid_pool->msgid_used_bit));

	memcpy(&msgid_pool->info[unused_index], msgid_info, sizeof(struct vps_msgid_info));

	return unused_index;
}
EXPORT_SYMBOL_GPL(vps_msgid_issue);

struct vps_msgid_info *vps_msgid_get(struct vps_msgid_pool *msgid_pool, const int msg_id)
{
	int ret = vps_msgid_check(msgid_pool, msg_id);

	if (ret < 0) {
		vps_err("failed to get msgid_pool from mid(%d)\n", msg_id);
		return NULL;
	}

	return &msgid_pool->info[msg_id];
}
EXPORT_SYMBOL_GPL(vps_msgid_get);

static inline int get_next_msgid_index(unsigned long msgid_used_bit)
{
	return fls(msgid_used_bit);
}

int vps_msgid_get_mid_by_jid(struct vps_msgid_pool *msgid_pool, int job_id)
{
	int ret = -1;
	int i, max_msgid;

	if (check_null(msgid_pool))
		return -EINVAL;

	max_msgid =
		min_t(int, MAILBOX_MSG_MAX_NUM, get_next_msgid_index(msgid_pool->msgid_used_bit));

	for (i = 0; i < max_msgid; i++) {
		if (!test_bit(i, &msgid_pool->msgid_used_bit))
			continue;
		if (msgid_pool->info[i].jid == job_id)
			return i;
	}

	return ret;
}
EXPORT_SYMBOL_GPL(vps_msgid_get_mid_by_jid);

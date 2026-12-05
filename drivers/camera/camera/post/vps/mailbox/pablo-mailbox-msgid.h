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

#ifndef _MAILBOX_MSGID_
#define _MAILBOX_MSGID_

#include "pablo-mailbox-msg.h"

struct vps_msgid_info {
	enum message_cmd cmd;
	int gid; /* graph id (oid) */
	int jid; /* job id (fid) */
	void *data; /* ctx pointer */
};

/* Request ID pool */
struct vps_msgid_pool {
	unsigned long msgid_used_bit;
	struct vps_msgid_info info[MAILBOX_MSG_MAX_NUM];
};

void vps_msgid_init(struct vps_msgid_pool *msgid_pool);
int vps_msgid_destroy(struct vps_msgid_pool *msgid_pool, u32 msg_id);
int vps_msgid_issue(struct vps_msgid_pool *msgid_pool,
			struct vps_msgid_info *msgid_info);
struct vps_msgid_info *vps_msgid_get(struct vps_msgid_pool *msgid_pool,
					const int msg_id);
int vps_msgid_get_mid_by_jid(struct vps_msgid_pool *msgid_pool, int job_id);

#endif /* _MAILBOX_MSGID_ */

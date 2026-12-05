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

#ifndef PABLO_DUMMY_BUF_CTRL_H
#define PABLO_DUMMY_BUF_CTRL_H

#include "pablo-internal-subdev-ctrl.h"

struct pablo_dummy_buf;

#define CALL_DUMMY_BUF_OPS(db, op, args...)                                                        \
	(((db) && (db)->ops && (db)->ops->op) ? ((db)->ops->op(db, ##args)) : 0)

struct pablo_dummy_buf_ops {
	int (*alloc)(struct pablo_dummy_buf *db);
	int (*free)(struct pablo_dummy_buf *db);
	void (*update_size)(struct pablo_dummy_buf *db, u32 width, u32 height);
};

struct pablo_dummy_buf {
	struct mutex lock;
	struct pablo_internal_subdev sd;
	const struct pablo_dummy_buf_ops *ops;
};

struct pablo_dummy_buf *pablo_dummy_buf_get(void);
int pablo_dummy_buf_init(struct pablo_dummy_buf *db, struct is_mem *mem, char *name);
void pablo_dummy_buf_deinit(struct pablo_dummy_buf *db);

#endif /* PABLO_DUMMY_BUF_CTRL_H */

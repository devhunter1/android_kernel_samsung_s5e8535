/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/hal/apv_ctrl.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_CTRL_H
#define __APV_CTRL_H __FILE__

#include <linux/videodev2.h>

#include "base/apv_queue.h"
#include "base/apv_utils.h"

typedef enum apv_ctrl_type {
	APV_CTRL_TYPE_SRC_GET	= 0x1,
	APV_CTRL_TYPE_SRC_SET	= 0x2,
	APV_CTRL_TYPE_DST_GET	= 0x4,
	APV_CTRL_TYPE_DST_SET	= 0x8,
} apv_ctrl_type;

#define APV_CTRL_TYPE_GET (APV_CTRL_TYPE_SRC_GET | APV_CTRL_TYPE_DST_GET)
#define APV_CTRL_TYPE_SET (APV_CTRL_TYPE_SRC_SET | APV_CTRL_TYPE_DST_SET)
#define APV_CTRL_TYPE_SRC (APV_CTRL_TYPE_SRC_SET | APV_CTRL_TYPE_SRC_GET)
#define APV_CTRL_TYPE_DST (APV_CTRL_TYPE_DST_SET | APV_CTRL_TYPE_DST_GET)

struct apv_ctrls_ops;

typedef struct apv_per_buf_ctrl {
	void __iomem *base;

	unsigned long src_ctrls_avail;
	unsigned long dst_ctrls_avail;

	/* per buffer controls */
	struct apv_ctrls_ops *c_ops;
	struct list_head src_cctrls;
	struct list_head dst_cctrls;
	struct list_head src_bctrls[APV_MAX_BUFFERS];
	struct list_head dst_bctrls[APV_MAX_BUFFERS];
} apv_per_buf_ctrl;

typedef struct apv_ctx_ctrl_val {
	int val;
	int has_new;
} apv_ctx_ctrl_val;

typedef struct apv_ctx_ctrl {
	struct list_head list;
	apv_ctrl_type type;
	unsigned int id;
	apv_ctx_ctrl_val set;
	apv_ctx_ctrl_val get;
} apv_ctx_ctrl;

typedef struct apv_buf_ctrl {
	struct list_head list;
	apv_ctrl_type type;
	unsigned int id;
	int val;
	int has_new;

	void (*set_data) (void *data, struct apv_buf_ctrl *item);
	void (*get_data) (void *data, struct apv_buf_ctrl *item);
} apv_buf_ctrl;

typedef struct apv_ctrl_item {
	apv_ctrl_type type;
	unsigned int id;

	void (*set_data) (void *data, struct apv_buf_ctrl *item);
	void (*get_data) (void *data, struct apv_buf_ctrl *item);
} apv_ctrl_item;

/* per buffer contol */
typedef struct apv_ctrls_ops {
	/* controls per buffer */
	int (*init_ctx_ctrls) (apv_per_buf_ctrl *pbc, apv_ctrl_item *slist, unsigned int ssize,
		apv_ctrl_item *dlist, unsigned int dsize);
	int (*cleanup_ctx_ctrls) (apv_per_buf_ctrl *pbc);

	int (*init_buf_ctrls) (apv_per_buf_ctrl *pbc, apv_ctrl_type type, unsigned int idx,
		apv_ctrl_item *ctrl_list, unsigned int size);
	void (*reset_all_src_buf_ctrls) (apv_per_buf_ctrl *pbc);
	void (*reset_all_dst_buf_ctrls) (apv_per_buf_ctrl *pbc);
	int (*cleanup_buf_ctrls) (apv_per_buf_ctrl *pbc, apv_ctrl_type type, unsigned int idx);

	int (*set_ctx_ctrl_val) (apv_per_buf_ctrl *pbc, struct v4l2_control *ctrl);
	int (*get_ctx_ctrl_val) (apv_per_buf_ctrl *pbc, struct v4l2_control *ctrl);

	int (*to_buf_ctrls) (apv_per_buf_ctrl *pbc, struct list_head *head, apv_queue_position pos);
	int (*to_ctx_ctrls) (apv_per_buf_ctrl *pbc, struct list_head *head, apv_queue_position pos);

	int (*apply_ctrls_val) (apv_per_buf_ctrl *pbc, void *data, unsigned int idx);
	int (*retrieve_ctrls_val) (apv_per_buf_ctrl *pbc, void *data, unsigned int idx);

	int (*set_buf_ctrl_val) (struct list_head *head, unsigned int id, int value);
	int (*get_buf_ctrl_val) (struct list_head *head, unsigned int id);
} apv_ctrls_ops;

int apv_ctrl_init_ctx_ctrls(apv_per_buf_ctrl *pbc, apv_ctrl_item *slist, unsigned int ssize,
	apv_ctrl_item *dlist, unsigned int dsize);
int apv_ctrl_cleanup_ctx_ctrls(apv_per_buf_ctrl *pbc);

int apv_ctrl_init_buf_ctrls(apv_per_buf_ctrl *pbc, apv_ctrl_type type, unsigned int idx,
	apv_ctrl_item *ctrl_list, unsigned int size);
void apv_ctrl_reset_all_src_buf_ctrls(apv_per_buf_ctrl *pbc);
void apv_ctrl_reset_all_dst_buf_ctrls(apv_per_buf_ctrl *pbc);
int apv_ctrl_cleanup_buf_ctrls(apv_per_buf_ctrl *pbc, apv_ctrl_type type, unsigned int idx);

int apv_ctrl_to_ctx_ctrls(apv_per_buf_ctrl *pbc, struct list_head *head, apv_queue_position pos);
int apv_ctrl_to_buf_ctrls(apv_per_buf_ctrl *pbc, struct list_head *head, apv_queue_position pos);

int apv_ctrl_get_buf_ctrl_val(struct list_head *head, unsigned int id);
int apv_ctrl_set_buf_ctrl_val(struct list_head *head, unsigned int id, int value);

int apv_ctrl_get_ctx_ctrl_val(apv_per_buf_ctrl *pbc, struct v4l2_control *ctrl);
int apv_ctrl_set_ctx_ctrl_val(apv_per_buf_ctrl *pbc, struct v4l2_control *ctrl);

int apv_ctrl_apply_ctrls_val(apv_per_buf_ctrl *pbc, void *data, unsigned int idx);
int apv_ctrl_retrieve_ctrls_val(apv_per_buf_ctrl *pbc, void *data, unsigned int idx);

#endif /* __APV_CTRL_H */

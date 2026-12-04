// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/hal/apv_ctrl.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_ctrl.h"

#include "helper/apv_debug.h"

static int __apv_ctrl_init_cctrls(apv_per_buf_ctrl *pbc,
	apv_ctrl_item *list, unsigned int size, struct list_head *cctrls)
{
	unsigned long i;
	apv_ctx_ctrl *ctx_ctrl;

	apv_debug_enter();

	INIT_LIST_HEAD(cctrls);

	for (i = 0; i < size; i++) {
		ctx_ctrl = kzalloc(sizeof(apv_ctx_ctrl), GFP_KERNEL);
		if (ctx_ctrl == NULL) {
			apv_err("[PBC][cctrl] Failed to allocate context control id: 0x%08x, type: %d\n",
				list->id, list->type);

			apv_ctrl_cleanup_ctx_ctrls(pbc);
			apv_debug_leave();
			return -ENOMEM;
		}

		ctx_ctrl->type = list->type;
		ctx_ctrl->id = list->id;
		ctx_ctrl->set.val = 0;
		ctx_ctrl->set.has_new = 0;
		ctx_ctrl->get.val = 0;
		ctx_ctrl->get.has_new = 0;

		list_add_tail(&ctx_ctrl->list, cctrls);
		list++;

		apv_debug(6, "[PBC][cctrl] CID (0x%08x) is created\n", ctx_ctrl->id);
	}

	apv_debug_leave();
	return 0;
}

int apv_ctrl_init_ctx_ctrls(apv_per_buf_ctrl *pbc, apv_ctrl_item *slist, unsigned int ssize,
	apv_ctrl_item *dlist, unsigned int dsize)
{
	int ret;

	apv_debug_enter();

	ret = __apv_ctrl_init_cctrls(pbc, slist, ssize, &pbc->src_cctrls);
	if (ret) {
		apv_debug_leave();
		return ret;
	}

	ret = __apv_ctrl_init_cctrls(pbc, dlist, dsize, &pbc->dst_cctrls);

	apv_debug_leave();
	return ret;
}

static void __apv_ctrl_cleanup_cctrls(struct list_head *cctrls)
{
	apv_ctx_ctrl *ctx_ctrl;

	apv_debug_enter();

	while (!list_empty(cctrls)) {
		ctx_ctrl = list_entry((cctrls)->next, apv_ctx_ctrl, list);
		list_del(&ctx_ctrl->list);
		kfree(ctx_ctrl);
	}

	INIT_LIST_HEAD(cctrls);

	apv_debug_leave();
}

int apv_ctrl_cleanup_ctx_ctrls(apv_per_buf_ctrl *pbc)
{
	apv_debug_enter();

	__apv_ctrl_cleanup_cctrls(&pbc->src_cctrls);
	__apv_ctrl_cleanup_cctrls(&pbc->dst_cctrls);

	apv_debug(6, "[PBC][cctrl] ctrls were removed\n");

	apv_debug_leave();
	return 0;
}

void __apv_ctrl_remove_buf_ctrls(struct list_head *head)
{
	apv_buf_ctrl *buf_ctrl;

	apv_debug_enter();

	while (!list_empty(head)) {
		buf_ctrl = list_entry(head->next, apv_buf_ctrl, list);
		list_del(&buf_ctrl->list);
		kfree(buf_ctrl);
	}

	INIT_LIST_HEAD(head);

	apv_debug_leave();
}

void __apv_ctrl_reset_buf_ctrls(struct list_head *head)
{
	apv_buf_ctrl *buf_ctrl;

	apv_debug_enter();

	list_for_each_entry(buf_ctrl, head, list) {
		buf_ctrl->val = 0;
		buf_ctrl->has_new = 0;
	}

	apv_debug_leave();
}

int apv_ctrl_init_buf_ctrls(apv_per_buf_ctrl *pbc, apv_ctrl_type type, unsigned int idx,
	apv_ctrl_item *ctrl_list, unsigned int size)
{
	unsigned long i;
	apv_buf_ctrl *buf_ctrl;
	struct list_head *head;

	apv_debug_enter();

	if (idx >= APV_MAX_BUFFERS) {
		apv_err("[PBC][bctrl] Per-buffer control index is out of range\n");
		apv_debug_leave();
		return -EINVAL;
	}

	if (type & APV_CTRL_TYPE_SRC) {
		if (test_bit(idx, &pbc->src_ctrls_avail)) {
			__apv_ctrl_reset_buf_ctrls(&pbc->src_bctrls[idx]);
			apv_debug_leave();
			return 0;
		}

		head = &pbc->src_bctrls[idx];
	} else if (type & APV_CTRL_TYPE_DST) {
		if (test_bit(idx, &pbc->dst_ctrls_avail)) {
			__apv_ctrl_reset_buf_ctrls(&pbc->dst_bctrls[idx]);
			apv_debug_leave();
			return 0;
		}

		head = &pbc->dst_bctrls[idx];
	} else {
		apv_err("[PBC][bctrl] Control type mismatch. type : %d\n", type);
		apv_debug_leave();
		return -EINVAL;
	}

	INIT_LIST_HEAD(head);

	for (i = 0; i < size; i++) {
		if (!(type & ctrl_list->type))
			continue;

		buf_ctrl = kzalloc(sizeof(apv_buf_ctrl), GFP_KERNEL);
		if (buf_ctrl == NULL) {
			apv_err("[PBC][bctrl] Failed to allocate buffer control id: 0x%08x, type: %d\n",
				ctrl_list->id, ctrl_list->type);

			__apv_ctrl_remove_buf_ctrls(head);
			apv_debug_leave();
			return -ENOMEM;
		}

		buf_ctrl->type = ctrl_list->type;
		buf_ctrl->id = ctrl_list->id;

		buf_ctrl->set_data = ctrl_list->set_data;
		buf_ctrl->get_data = ctrl_list->get_data;

		list_add_tail(&buf_ctrl->list, head);
		ctrl_list++;

		apv_debug(6, "[PBC][bctrl] CID (0x%08x) is created\n", buf_ctrl->id);
	}

	__apv_ctrl_reset_buf_ctrls(head);

	if (type & APV_CTRL_TYPE_SRC)
		set_bit(idx, &pbc->src_ctrls_avail);
	else
		set_bit(idx, &pbc->dst_ctrls_avail);

	apv_debug_leave();
	return 0;
}

void apv_ctrl_reset_all_src_buf_ctrls(apv_per_buf_ctrl *pbc)
{
	int index = 0;

	apv_debug_enter();

	while (index < APV_MAX_BUFFERS) {
		index = find_next_bit(&pbc->src_ctrls_avail, APV_MAX_BUFFERS, index);
		if (index < APV_MAX_BUFFERS)
			__apv_ctrl_reset_buf_ctrls(&pbc->src_bctrls[index]);
		index++;
	}

	apv_debug_leave();
}

void apv_ctrl_reset_all_dst_buf_ctrls(apv_per_buf_ctrl *pbc)
{
	int index = 0;

	apv_debug_enter();

	while (index < APV_MAX_BUFFERS) {
		index = find_next_bit(&pbc->dst_ctrls_avail, APV_MAX_BUFFERS, index);
		if (index < APV_MAX_BUFFERS)
			__apv_ctrl_reset_buf_ctrls(&pbc->dst_bctrls[index]);
		index++;
	}

	apv_debug_leave();
}

int apv_ctrl_cleanup_buf_ctrls(apv_per_buf_ctrl *pbc, apv_ctrl_type type, unsigned int idx)
{
	struct list_head *head;

	apv_debug_enter();

	if (idx >= APV_MAX_BUFFERS) {
		apv_err("[PBC][bctrl] Per-buffer control index is out of range\n");
		apv_debug_leave();
		return -EINVAL;
	}

	if (type & APV_CTRL_TYPE_SRC) {
		if (!(test_and_clear_bit(idx, &pbc->src_ctrls_avail))) {
			apv_debug_leave();
			return 0;
		}

		head = &pbc->src_bctrls[idx];
	} else if (type & APV_CTRL_TYPE_DST) {
		if (!(test_and_clear_bit(idx, &pbc->dst_ctrls_avail))) {
			apv_debug_leave();
			return 0;
		}

		head = &pbc->dst_bctrls[idx];
	} else {
		apv_err("[PBC][bctrl] Control type mismatch. type : %d\n", type);
		apv_debug_leave();
		return -EINVAL;
	}

	__apv_ctrl_remove_buf_ctrls(head);

	apv_debug(6, "[PBC][bctrl] ctrls were removed\n");

	apv_debug_leave();
	return 0;
}

static int __apv_ctrl_set_cctrls(apv_per_buf_ctrl *pbc, struct v4l2_control *ctrl, struct list_head* head)
{
	apv_ctx_ctrl *ctx_ctrl;

	apv_debug_enter();

	list_for_each_entry(ctx_ctrl, head, list) {
		if (!(ctx_ctrl->type & APV_CTRL_TYPE_SET))
			continue;

		if (ctx_ctrl->id == ctrl->id) {
			ctx_ctrl->set.has_new = 1;
			ctx_ctrl->set.val = ctrl->value;

			apv_debug(6, "[PBC][cctrl] CID (0x%08x) is updated: %d\n", ctrl->id, ctrl->value);
			apv_debug_leave();
			return 0;
		}
	}

	apv_debug_leave();
	return -1;
}

int apv_ctrl_set_ctx_ctrl_val(apv_per_buf_ctrl *pbc, struct v4l2_control *ctrl)
{
	int ret = 0;

	apv_debug_enter();

	ret = __apv_ctrl_set_cctrls(pbc, ctrl, &pbc->src_cctrls);
	if (ret == 0) {
		apv_debug_leave();
		return 0;
	}

	ret = __apv_ctrl_set_cctrls(pbc, ctrl, &pbc->dst_cctrls);
	if (ret == 0) {
		apv_debug_leave();
		return 0;
	}

	apv_debug_leave();
	return -EINVAL;
}

static int __apv_ctrl_get_cctrls(apv_per_buf_ctrl *pbc, struct v4l2_control *ctrl, struct list_head* head)
{
	apv_ctx_ctrl *ctx_ctrl;

	apv_debug_enter();

	list_for_each_entry(ctx_ctrl, head, list) {
		if (!(ctx_ctrl->type & APV_CTRL_TYPE_GET))
			continue;

		if (ctx_ctrl->id == ctrl->id) {
			if (ctx_ctrl->get.has_new) {
				ctx_ctrl->get.has_new = 0;
				ctrl->value = ctx_ctrl->get.val;

				apv_debug(6, "[PBC][cctrl] CID (0x%08x) has a new value: %d\n", ctrl->id, ctrl->value);
				apv_debug_leave();
				return 0;
			} else {
				apv_debug(6, "[PBC][cctrl] CID (0x%08x) does not have a new value\n", ctrl->id);
				apv_debug_leave();
				return -EINVAL;
			}
		}
	}

	return -1;
}

int apv_ctrl_get_ctx_ctrl_val(apv_per_buf_ctrl *pbc, struct v4l2_control *ctrl)
{
	int ret = 0;

	apv_debug_enter();

	ret = __apv_ctrl_get_cctrls(pbc, ctrl, &pbc->dst_cctrls);
	if (ret == 0) {
		apv_debug_leave();
		return 0;
	} else if (ret == -EINVAL) {
		apv_debug_leave();
		return -EINVAL;
	}

	ret = __apv_ctrl_get_cctrls(pbc, ctrl, &pbc->src_cctrls);
	if (ret == 0) {
		apv_debug_leave();
		return 0;
	} else if (ret == -EINVAL) {
		apv_debug_leave();
		return -EINVAL;
	}

	apv_err("[PBC][cctrl] Invalid CID (0x%08x)\n", ctrl->id);
	apv_debug_leave();
	return -EINVAL;
}

static int __apv_ctrl_to_bctrls(apv_per_buf_ctrl *pbc, struct list_head *head, struct list_head *chead)
{
	apv_ctx_ctrl *ctx_ctrl;
	apv_buf_ctrl *buf_ctrl;

	apv_debug_enter();

	list_for_each_entry(ctx_ctrl, chead, list) {
		if (!(ctx_ctrl->type & APV_CTRL_TYPE_SET) || !ctx_ctrl->set.has_new)
			continue;

		list_for_each_entry(buf_ctrl, head, list) {
			if (!(buf_ctrl->type & APV_CTRL_TYPE_SET))
				continue;

			if (buf_ctrl->id == ctx_ctrl->id) {
				buf_ctrl->has_new = 1;
				buf_ctrl->val = ctx_ctrl->set.val;

				ctx_ctrl->set.has_new = 0;

				apv_debug(6, "[PBC] CID (0x%08x) is updated: %d\n",
					ctx_ctrl->id, ctx_ctrl->set.val);
				break;
			}
		}
	}

	apv_debug_leave();
	return 0;
}

int apv_ctrl_to_buf_ctrls(apv_per_buf_ctrl *pbc, struct list_head *head, apv_queue_position pos)
{
	apv_debug_enter();

	if ((pos != QUEUE_SRC) && (pos != QUEUE_DST)) {
		apv_err("[PBC] wrong position = %d\n", pos);
		apv_debug_leave();
		return -1;
	}

	if (pos == QUEUE_SRC) {
		__apv_ctrl_to_bctrls(pbc, head, &pbc->src_cctrls);
	} else if (pos == QUEUE_DST) {
		__apv_ctrl_to_bctrls(pbc, head, &pbc->dst_cctrls);
	}

	apv_debug_leave();
	return 0;
}

static int __apv_ctrl_to_cctrls(apv_per_buf_ctrl *pbc, struct list_head *head, struct list_head *chead)
{
	apv_ctx_ctrl *ctx_ctrl;
	apv_buf_ctrl *buf_ctrl;

	apv_debug_enter();

	list_for_each_entry(buf_ctrl, head, list) {
		if (!(buf_ctrl->type & APV_CTRL_TYPE_GET) || !buf_ctrl->has_new)
			continue;

		list_for_each_entry(ctx_ctrl, chead, list) {
			if (!(ctx_ctrl->type & APV_CTRL_TYPE_GET))
				continue;

			if (ctx_ctrl->id == buf_ctrl->id) {
				ctx_ctrl->get.has_new = 1;
				ctx_ctrl->get.val = buf_ctrl->val;

				buf_ctrl->has_new = 0;

				apv_debug(6, "[PBC] CID (0x%08x) is updated: %d\n",
					buf_ctrl->id, buf_ctrl->val);
				break;
			}
		}
	}

	apv_debug_leave();
	return 0;
}

int apv_ctrl_to_ctx_ctrls(apv_per_buf_ctrl *pbc, struct list_head *head, apv_queue_position pos)
{
	apv_debug_enter();

	if ((pos != QUEUE_SRC) && (pos != QUEUE_DST)) {
		apv_err("[PBC] wrong position = %d\n", pos);
		apv_debug_leave();
		return -1;
	}

	if (pos == QUEUE_SRC) {
		__apv_ctrl_to_cctrls(pbc, head, &pbc->src_cctrls);
	} else if (pos == QUEUE_DST) {
		__apv_ctrl_to_cctrls(pbc, head, &pbc->dst_cctrls);
	}

	apv_debug_leave();
	return 0;
}

int apv_ctrl_set_buf_ctrl_val(struct list_head *head, unsigned int id, int value)
{
	apv_buf_ctrl *buf_ctrl;

	apv_debug_enter();

	list_for_each_entry(buf_ctrl, head, list) {
		if (buf_ctrl->id == id) {
			buf_ctrl->has_new = 1;
			buf_ctrl->val = value;

			apv_debug(6, "[PBC][bctrl] CID (0x%08x) is updated: %d\n", id, value);
			apv_debug_leave();
			return 0;
		}
	}

	apv_err("[PBC][bctrl] Invalid CID (0x%08x)\n", id);
	apv_debug_leave();
	return 0;
}

int apv_ctrl_get_buf_ctrl_val(struct list_head *head, unsigned int id)
{
	apv_buf_ctrl *buf_ctrl;
	unsigned int value = 0;

	apv_debug_enter();

	list_for_each_entry(buf_ctrl, head, list) {
		if (buf_ctrl->id == id) {
			value = buf_ctrl->val;

			apv_debug(6, "[PBC][bctrl] CID (0x%08x) has a value: %d\n", id, value);
			apv_debug_leave();
			return value;
		}
	}

	apv_err("[PBC][bctrl] Invalid CID (0x%08x)\n", id);
	apv_debug_leave();
	return value;
}

int apv_ctrl_apply_ctrls_val(apv_per_buf_ctrl *pbc, void *data, unsigned int idx)
{
	struct list_head *head = &pbc->src_bctrls[idx];
	apv_buf_ctrl *buf_ctrl;

	apv_debug_enter();

	list_for_each_entry(buf_ctrl, head, list) {
		if (!(buf_ctrl->type & APV_CTRL_TYPE_SET) || !buf_ctrl->has_new)
			continue;

		if (!buf_ctrl->set_data)
			continue;

		buf_ctrl->set_data(data, buf_ctrl);

		apv_debug(6, "[PBC] CID (0x%08x) is applied: %d\n",
			buf_ctrl->id, buf_ctrl->val);
	}

	apv_debug_leave();
	return 0;
}

int apv_ctrl_retrieve_ctrls_val(apv_per_buf_ctrl *pbc, void *data, unsigned int idx)
{
	struct list_head *head = &pbc->dst_bctrls[idx];
	apv_buf_ctrl *buf_ctrl;

	apv_debug_enter();

	list_for_each_entry(buf_ctrl, head, list) {
		if (!(buf_ctrl->type & APV_CTRL_TYPE_GET))
			continue;

		if (!buf_ctrl->get_data)
			continue;

		buf_ctrl->get_data(data, buf_ctrl);
		buf_ctrl->has_new = 1;

		apv_debug(6, "[PBC] CID (0x%08x) is retrieved: %d\n",
			buf_ctrl->id, buf_ctrl->val);
	}

	apv_debug_leave();
	return 0;
}

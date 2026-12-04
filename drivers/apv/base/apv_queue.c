// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/base/apv_queue.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_queue.h"
#include "apv_utils.h"

static int __apv_vb2_queue_init(apv_queue *queue,
	apv_queue_position pos, const struct vb2_ops *ops, void *drv_priv)
{
	int ret = -1;

	apv_debug_enter();

	if (pos == QUEUE_SRC) {
		queue->vq.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
	} else if (pos == QUEUE_DST) {
		queue->vq.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	}

	queue->vq.drv_priv = drv_priv;
	queue->vq.buf_struct_size = (unsigned int)sizeof(apv_buf);
	queue->vq.io_modes = VB2_DMABUF;
	queue->vq.ops = ops;
	queue->vq.mem_ops = apv_mem_ops();
	queue->vq.timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_COPY;
	ret = vb2_queue_init(&queue->vq);

	apv_debug_leave();
	return ret;
}

void apv_queue_init(apv_queue *queue, apv_queue_position pos,
	const struct vb2_ops *ops, void *drv_priv)
{
	apv_debug_enter();

	spin_lock_init(&queue->slock);
	__apv_vb2_queue_init(queue, pos, ops, drv_priv);

	INIT_LIST_HEAD(&queue->head);
	queue->fmt = NULL;
	queue->fourcc_for_new_fmt = 0;
	queue->qstate = APV_QUEUE_FREE;
	queue->count = 0;
	queue->streamon = false;

	apv_debug_leave();
}

void apv_queue_deinit(apv_queue *queue)
{
	apv_debug_enter();

	apv_queue_flush(queue);
	queue->fmt = NULL;
	queue->fourcc_for_new_fmt = 0;

	vb2_queue_release(&queue->vq);

	apv_debug_leave();
}

void apv_add_tail_buf(apv_queue *queue, apv_buf *buf)
{
	unsigned long flags;

	apv_debug_enter();

	if (buf == NULL) {
		apv_debug_leave();
		return;
	}
	apv_debug(8, "lock: queue->slock\n");
	spin_lock_irqsave(&queue->slock, flags);

	list_add_tail(&buf->list, &queue->head);
	queue->count++;
	apv_debug(3, "queue->count = %d\n", queue->count);

	spin_unlock_irqrestore(&queue->slock, flags);
	apv_debug(8, "unlock: queue->slock\n");

	apv_debug_leave();
}

apv_buf *apv_get_buf(apv_queue *queue)
{
	unsigned long flags;
	apv_buf *buf = NULL;

	apv_debug_enter();

	apv_debug(8, "lock: queue->slock\n");
	spin_lock_irqsave(&queue->slock, flags);

	if (list_empty(&queue->head)) {
		spin_unlock_irqrestore(&queue->slock, flags);
		apv_debug(8, "unlock: queue->slock\n");
		apv_debug_leave();
		return NULL;
	}

	buf = list_entry(queue->head.next, apv_buf, list);

	spin_unlock_irqrestore(&queue->slock, flags);
	apv_debug(8, "unlock: queue->slock\n");

	apv_debug_leave();
	return buf;
}

apv_buf *apv_get_del_buf(apv_queue *queue)
{
	unsigned long flags;
	apv_buf *buf = NULL;

	apv_debug_enter();

	apv_debug(8, "lock: queue->slock\n");
	spin_lock_irqsave(&queue->slock, flags);

	if (list_empty(&queue->head)) {
		spin_unlock_irqrestore(&queue->slock, flags);
		apv_debug(8, "unlock: queue->slock\n");
		apv_debug_leave();
		return NULL;
	}

	buf = list_entry(queue->head.next, apv_buf, list);

	list_del(&buf->list);
	queue->count--;
	apv_debug(3, "queue->count = %d\n", queue->count);

	spin_unlock_irqrestore(&queue->slock, flags);
	apv_debug(8, "unlock: queue->slock\n");

	apv_debug_leave();
	return buf;
}

apv_buf *apv_get_del_if_used_up(apv_queue *queue, unsigned long consumed, bool *del)
{
	unsigned long flags;
	apv_buf *buf = NULL;

	apv_debug_enter();

	apv_debug(8, "lock: queue->slock\n");
	spin_lock_irqsave(&queue->slock, flags);

	if (list_empty(&queue->head)) {
		spin_unlock_irqrestore(&queue->slock, flags);
		apv_debug(8, "unlock: queue->slock\n");
		apv_debug_leave();
		return NULL;
	}

	buf = list_entry(queue->head.next, apv_buf, list);

	buf->cconsumed += consumed;
	buf->strm_offset = apv_buf_calc_strm_offset(buf, buf->cconsumed);
	buf->strm_size = apv_buf_calc_strm_size(buf, buf->cconsumed);

	apv_debug(2, "total consumed (%d), offset (%d), strm_size (%d)\n",
		buf->cconsumed, buf->strm_offset, buf->strm_size);
	APV_TRACE_DEV("consumed(%d), offset(%d), strm_size(%d)\n",
		buf->cconsumed, buf->strm_offset, buf->strm_size);

	if (apv_buf_empty(buf)) {
		list_del(&buf->list);
		queue->count--;
		*del = true;
		apv_debug(3, "buf is deleted. queue->count = %d\n", queue->count);
	} else {
		*del = false;
		apv_debug(3, "buf is not deleted\n");
	}

	spin_unlock_irqrestore(&queue->slock, flags);
	apv_debug(8, "unlock: queue->slock\n");

	apv_debug_leave();
	return buf;
}

void apv_queue_flush(apv_queue *queue)
{
	unsigned long flags;
	apv_buf *buf = NULL;
	int i;

	apv_debug_enter();

	apv_debug(8, "lock: queue->slock\n");
	spin_lock_irqsave(&queue->slock, flags);

	while (!list_empty(&queue->head)) {
		buf = list_entry(queue->head.next, apv_buf, list);

		for (i = 0; i < buf->vb.vb2_buf.num_planes; i++)
			vb2_set_plane_payload(&buf->vb.vb2_buf, i, 0);

		apv_debug(5, "Before vb2_buffer_done(0x%08llx, VB2_BUF_STATE_ERROR);\n",
				(unsigned long long)&buf->vb.vb2_buf);
		vb2_buffer_done(&buf->vb.vb2_buf, VB2_BUF_STATE_ERROR);
		list_del(&buf->list);
		queue->count--;
	}

	INIT_LIST_HEAD(&queue->head);
	queue->qstate = APV_QUEUE_FREE;
	queue->count = 0;
	queue->streamon = false;

	spin_unlock_irqrestore(&queue->slock, flags);
	apv_debug(8, "unlock: queue->slock\n");

	apv_debug_leave();
}

int apv_queue_reqbufs(apv_queue *queue, struct v4l2_requestbuffers *reqbufs)
{
	int ret = 0;

	apv_debug_enter();

	if (reqbufs->count == 0) {
		ret = vb2_reqbufs(&queue->vq, reqbufs);
		queue->qstate = APV_QUEUE_FREE;

		apv_debug(3, "reqbufs->count == 0\n");
		apv_debug_leave();
		return ret;
	}

	if (queue->qstate != APV_QUEUE_FREE) {
		apv_debug(3, "Bufs have been already requested\n");
		apv_debug_leave();
		return -EINVAL;
	}

	ret = vb2_reqbufs(&queue->vq, reqbufs);
	if (ret) {
		apv_debug(3, "vb2_reqbufs() returned an error.\n");
		apv_debug_leave();
		return ret;
	}

	queue->qstate = APV_QUEUE_BUFS_REQUESTED;

	apv_debug_leave();
	return ret;
}

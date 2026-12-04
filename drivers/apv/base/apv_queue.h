/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/base/apv_queue.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_QUEUE_H
#define __APV_QUEUE_H __FILE__

#include <linux/types.h>
#include <media/videobuf2-v4l2.h>

#include <linux/dma-buf.h>
#include <linux/spinlock.h>
#include <linux/list.h>

#include "apv_buf.h"
#include "apv_img_info.h"
#include "apv_media.h"

#include "helper/apv_debug.h"

/**
 * enum apv_queue_state - The state of buffer queue.
 */
typedef enum apv_queue_state {
	APV_QUEUE_FREE = 0,
	APV_QUEUE_BUFS_REQUESTED,
} apv_queue_state;

/**
 * apv_queue_position - src buffer queue or dst buffer queue.
 */
typedef enum apv_queue_position {
	QUEUE_SRC = 0,
	QUEUE_DST,
} apv_queue_position;

typedef struct apv_queue {
	struct list_head head;
	spinlock_t slock; /* for handling queue/dequeue apv_buf to apv_queue */
	struct vb2_queue vq;

	apv_fmt *fmt;
	u32 fourcc_for_new_fmt;

	apv_queue_state qstate;
	unsigned int count;
	bool streamon;
} apv_queue;

void apv_queue_init(apv_queue *queue, apv_queue_position pos,
	const struct vb2_ops *ops, void *drv_priv);
void apv_queue_deinit(apv_queue *queue);

void apv_add_tail_buf(apv_queue *queue, apv_buf *buf);
apv_buf *apv_get_buf(apv_queue *queue);
apv_buf *apv_get_del_buf(apv_queue *queue);
apv_buf *apv_get_del_if_used_up(apv_queue *queue, unsigned long consumed, bool *del);

void apv_queue_flush(apv_queue *queue);

int apv_queue_reqbufs(apv_queue *queue, struct v4l2_requestbuffers *reqbufs);

static inline unsigned int apv_queue_get_count(apv_queue *queue)
{
	return queue->count;
}

static inline void apv_queue_streamon(apv_queue *queue)
{
	queue->streamon = true;
}

static inline void apv_queue_streamoff(apv_queue *queue)
{
	queue->streamon = false;
}

static inline bool apv_queue_is_streamon(apv_queue *queue)
{
	return queue->streamon;
}

static inline apv_fmt *apv_queue_get_fmt(apv_queue *queue)
{
	return queue->fmt;
}

static inline void apv_queue_set_fmt(apv_queue *queue, apv_fmt *fmt)
{
	queue->fmt = fmt;
	queue->fourcc_for_new_fmt = 0;
}

static inline void apv_queue_set_fourcc_for_new_fmt(apv_queue *queue, int fourcc)
{
	queue->fourcc_for_new_fmt = fourcc;
}

static inline u32 apv_queue_get_fourcc_for_new_fmt(apv_queue *queue)
{
	return queue->fourcc_for_new_fmt;
}

static inline bool apv_queue_need_ch_fmt(apv_queue *queue)
{
	return (queue->fourcc_for_new_fmt != 0);
}

static inline bool apv_queue_is_fmt_set(apv_queue *queue)
{
	return ((queue->fmt) != NULL);
}

static inline u32 apv_queue_get_fourcc(apv_queue *queue)
{
	return queue->fmt->fourcc;
}

static inline u32 apv_queue_get_num_memblks(apv_queue *queue)
{
	return queue->fmt->num_memblks;
}

static inline u32 apv_queue_get_num_planes(apv_queue *queue)
{
	return queue->fmt->num_planes;
}

static inline int apv_queue_check_vb(apv_queue *queue, struct vb2_buffer *vb)
{
	if (!queue->fmt)
		return -EINVAL;

	/* vb->num_planes: equal to the number of fd */
	if(queue->fmt->num_memblks != vb->num_planes) {
		apv_err("The number of planes are different (%d != %d)\n",
			queue->fmt->num_memblks, vb->num_planes);
		return -EINVAL;
	}

	return 0;
}

static inline struct vb2_queue *apv_queue_get_vb2_queue(apv_queue *queue)
{
	return &queue->vq;
}

#endif /* __APV_QUEUE_H */

/*
 * Samsung Exynos SoC series NPU driver
 *
 * Copyright (c) 2017 Samsung Electronics Co., Ltd.
 *              http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef _NPU_QUEUE_H_
#define _NPU_QUEUE_H_

#include <linux/types.h>
#include <linux/mutex.h>

#include "include/npu-memory.h"

#define NPU_MAX_QUEUE (32)

enum npu_queue_state {
	NPU_QUEUE_STATE_PREPARE = 1,
	NPU_QUEUE_STATE_UNPREPARE,
	NPU_QUEUE_STATE_QUEUED,
	NPU_QUEUE_STATE_DEQUEUED,
	NPU_QUEUE_STATE_ALLOC,
	NPU_QUEUE_STATE_QUEUED_CANCEL,
	NPU_QUEUE_STATE_DONE,
	NPU_QUEUE_STATE_ALLOC_SYNC_FENCE,
};

struct nq_container {
	u32				count;
	struct npu_memory_buffer		*buffers;
};

struct npu_queue_list {
	u32	id;
	u32	index;
	u32	count;
	u32 direction;
	unsigned long flags;
	unsigned long	state;
	wait_queue_head_t done_wq;
	struct nq_container *containers;
};

struct npu_queue {
	size_t	insize[NPU_FRAME_MAX_CONTAINERLIST];
	size_t	otsize[NPU_FRAME_MAX_CONTAINERLIST];
	struct npu_queue_list	inqueue[NPU_MAX_QUEUE];
	struct npu_queue_list	otqueue[NPU_MAX_QUEUE];

	u32 b_count;
	unsigned long	buffer_pool_state;
	struct npu_memory_buffer *buffer_pool;
};

int npu_queue_open(struct npu_queue_list *queue);
void npu_queue_start(struct npu_queue *queue);
void npu_queue_stop(struct npu_queue *queue);
int npu_queue_poll(struct npu_queue *queue, struct file *file, poll_table *poll);
void npu_queue_close(struct npu_queue *queue, struct npu_queue_list *queue_list, u32 uid);
int npu_queue_qbuf(struct npu_queue *queue, struct vs4l_container_bundle *cbundle, bool sync_fence);
int npu_queue_dqbuf(struct npu_session *session, struct npu_queue *queue, struct vs4l_container_bundle *cbundle, bool nonblocking, bool sync_fence);
void npu_queue_close_sync_fence(struct npu_queue_list *queue_list, struct npu_session *session);
int npu_queue_sync_add(struct npu_queue *queue, struct vs4l_container_bundle *cbundle);
int npu_queue_sync_remove(struct npu_queue *queue, struct vs4l_container_bundle *cbundle);
int npu_queue_prepare(struct npu_queue *queue, struct vs4l_container_bundle *cbundle);
int npu_queue_unprepare(struct npu_queue *queue, struct vs4l_container_bundle *cbundle);
void npu_queue_done(struct npu_queue *queue, struct npu_queue_list *incl, struct npu_queue_list *otcl, unsigned long flags);
int npu_queue_qbuf_cancel(struct npu_queue *queue, struct vs4l_container_bundle *cbundle);
int npu_queue_buffer_pool_free(struct npu_queue *queue, struct npu_session *session);

#endif

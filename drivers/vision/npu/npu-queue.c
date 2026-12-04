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
#include <linux/iommu.h>
#include <linux/dma-buf.h>
#include <linux/dma-resv.h>
#include <linux/dma-heap.h>
#include <linux/sync_file.h>
#include <linux/scatterlist.h>
#include <linux/vmalloc.h>
#include <linux/samsung/samsung-dma-mapping.h>

#include "npu-device.h"
#include "npu-system.h"
#include "npu-util-memdump.h"
#include "npu-queue.h"
#include "npu-vertex.h"
#include "include/npu-config.h"
#include "npu-session.h"
#include "npu-log.h"
#include "npu-hw-device.h"
#include "npu-pm.h"
#include "npu-memory-manual.h"
#include "include/npu-memory.h"

/*
 * queue: npu_queue instance strucure
 * memory: Reference to memory management helper
 * lock: Session-wide mutex to protect access to vb_queue
 */

int npu_queue_unmap(struct npu_memory_region *region, struct npu_memory_buffer *buffer, u32 uid);
int npu_queue_flush(struct npu_queue *queue, struct npu_queue_list *queue_list);

int npu_queue_open(struct npu_queue_list *queue)
{
	int ret = 0, i = 0;

	for (i = 0; i < NPU_MAX_QUEUE; i++) {
		init_waitqueue_head(&queue[i].done_wq);
		queue[i].state = 0;
		set_bit(NPU_QUEUE_STATE_DEQUEUED, &queue[i].state);
	}

	return ret;
}

void npu_queue_close(struct npu_queue *queue, struct npu_queue_list *queue_list, u32 uid)
{
	int i = 0, j = 0;
	struct nq_container *temp_container;
	struct npu_memory_buffer *temp_buffer;

	if (!test_bit(NPU_QUEUE_STATE_UNPREPARE, &queue_list->state))
		npu_queue_flush(queue, queue_list);

	for (i = 0; i < NPU_MAX_QUEUE; i++)
		wake_up_all(&queue_list[i].done_wq);

	for (i = 0; i < NPU_MAX_QUEUE; i++) {
		if (!test_bit(NPU_QUEUE_STATE_ALLOC, &queue_list[i].state))
			continue;

		for (j = 0; j < queue_list[i].count; j++) {
			temp_buffer = queue_list[i].containers[j].buffers;
			if (temp_buffer)
				kvfree(temp_buffer);
		}
		temp_container = queue_list[i].containers;
		if (temp_container)
			kfree(temp_container);
	}

	clear_bit(NPU_QUEUE_STATE_ALLOC, &queue_list->state);
}

void npu_queue_start(struct npu_queue *queue)
{
	struct npu_vertex_ctx *vctx;
	struct npu_session *session;

	vctx = container_of(queue, struct npu_vertex_ctx, queue);
	session = container_of(vctx, struct npu_session, vctx);

	session->ss_state |= BIT(NPU_SESSION_STATE_START);
}

void npu_queue_stop(struct npu_queue *queue)
{
	struct npu_session *session;
	struct npu_vertex_ctx *vctx;

	vctx = container_of(queue, struct npu_vertex_ctx, queue);
	session = container_of(vctx, struct npu_session, vctx);

	session->ss_state |= BIT(NPU_SESSION_STATE_STOP);
}

static int fill_vs4l_buffer(struct npu_queue_list *queue_list, struct vs4l_container_list *c, bool fill)
{
	struct nq_container *container;
	u32 i, j, k;
	int ret = 0;

	c->flags &= ~(1 << VS4L_CL_FLAG_TIMESTAMP);
	c->flags &= ~(1 << VS4L_CL_FLAG_PREPARE);
	c->flags &= ~(1 << VS4L_CL_FLAG_INVALID);
	c->flags &= ~(1 << VS4L_CL_FLAG_DONE);
	c->flags &= ~(1 << VS4L_CL_FLAG_FW_TIMEOUT);
	c->flags &= ~(1 << VS4L_CL_FLAG_HW_TIMEOUT_RECOVERED);
	c->flags &= ~(1 << VS4L_CL_FLAG_HW_TIMEOUT_NOTRECOVERABLE);
	c->flags &= ~(1 << VS4L_CL_FLAG_CANCEL_DD);
	c->flags &= ~(1 << VS4L_CL_FLAG_NORMAL_RECOVERED);

	if (test_bit(NPU_QUEUE_STATE_PREPARE, &queue_list->flags))
		c->flags |= (1 << VS4L_CL_FLAG_PREPARE);

	if (test_bit(VS4L_CL_FLAG_INVALID, &queue_list->flags))
		c->flags |= (1 << VS4L_CL_FLAG_INVALID);

	if (test_bit(VS4L_CL_FLAG_DONE, &queue_list->flags))
		c->flags |= (1 << VS4L_CL_FLAG_DONE);

	if (test_bit(VS4L_CL_FLAG_FW_TIMEOUT, &queue_list->flags))
		c->flags |= (1 << VS4L_CL_FLAG_FW_TIMEOUT);

	if (test_bit(VS4L_CL_FLAG_HW_TIMEOUT_RECOVERED, &queue_list->flags))
		c->flags |= (1 << VS4L_CL_FLAG_HW_TIMEOUT_RECOVERED);

	if (test_bit(VS4L_CL_FLAG_HW_TIMEOUT_NOTRECOVERABLE, &queue_list->flags))
		c->flags |= (1 << VS4L_CL_FLAG_HW_TIMEOUT_NOTRECOVERABLE);

	if (test_bit(VS4L_CL_FLAG_CANCEL_DD, &queue_list->flags))
		c->flags |= (1 << VS4L_CL_FLAG_CANCEL_DD);

	if (test_bit(VS4L_CL_FLAG_NORMAL_RECOVERED, &queue_list->flags))
		c->flags |= (1 << VS4L_CL_FLAG_NORMAL_RECOVERED);

	if (!fill)
		return ret;

	if (queue_list->count != c->count) {
		ret = -ERANGE;
		npu_err("container_list count should not vary than queue_list count\n");
		return ret;
	}

	/* sync buffers */
	for (i = 0; i < queue_list->count; ++i) {
		container = &queue_list->containers[i];
		k = container->count;
		if (k != c->containers[i].count) {
			ret = -ERANGE;
			npu_err("container_list count should not vary than queue_list count\n");
			return ret;
		}

		for (j = 0; j < k; ++j)
			c->containers[i].buffers[j].reserved = container->buffers[j].usr.reserved;
	}

	return ret;
}

static void dma_buf_sync(struct npu_memory_buffer *buffers, u32 direction, u32 action)
{
	unsigned long flags;

	if (is_kpi_mode_enabled(true))
		local_irq_save(flags);

	if (action == NPU_FRAME_QBUF)
		dma_buf_end_cpu_access(buffers->dma.dma_buf, direction);
	else // action == VISION_DQBUF
		dma_buf_begin_cpu_access(buffers->dma.dma_buf, direction);

	if (is_kpi_mode_enabled(true))
		local_irq_restore(flags);
}

void npu_queue_buf_sync(struct npu_queue_list *queue_list, u32 action)
{
	int i = 0, j = 0, k = 0, direction = 0;
	struct nq_container	*container;

	if (queue_list->direction == VS4L_DIRECTION_OT)
		direction = DMA_FROM_DEVICE;
	else
		direction = DMA_TO_DEVICE;

	/* sync buffers */
	for (i = 0; i < queue_list->count; ++i) {
		container = &queue_list->containers[i];
		k = container->count;
		for (j = 0; j < k; ++j) {
			dma_buf_sync(&(container->buffers[j]), direction, action);
		}
	}
}

#if IS_ENABLED(CONFIG_NPU_MEMORY_MANAGEMENT)
int npu_queue_unmap(struct npu_memory_region *region, struct npu_memory_buffer *buffer, u32 uid)
{
	int ret = 0;

	if (!buffer) {
		npu_err("vb_buffer(buffer) is NULL\n");
		ret = -ENOBUFS;
		return ret;
	}

	__npu_memory_region_unmap(region, buffer, true, uid);

	buffer->usr.size = 0;
	buffer->usr.fd = 0;
	buffer->usr.size = 0;
	return ret;
}
#else
int npu_queue_unmap(struct npu_memory *memory, struct npu_memory_buffer *buffer, u32 uid)
{
	int ret = 0;

	if (buffer == NULL) {
		npu_err("vb_buffer(buffer) is NULL\n");
		ret = -ENOBUFS;
		goto p_err;
	}
	buffer->usr.reserved = VS4L_MEMORY_DMABUF_DYNAMIC;
	npu_memory_unmap(memory, buffer, uid);
p_err:
	return ret;
}
#endif

int npu_queue_buffer_pool_free(struct npu_queue *queue, struct npu_session *session)
{
	int ret = 0, i = 0;
	struct npu_memory_buffer		*temp_buffer_pool;

	if (!test_bit(NPU_QUEUE_STATE_ALLOC, &queue->buffer_pool_state)) {
		npu_uinfo("queue is not allocated\n", session, session->hids);
		return ret;
	}

	for (i = 0; i < queue->b_count; ++i) {
		temp_buffer_pool = &queue->buffer_pool[i];

		ret = npu_queue_unmap(npu_memory_region_get_dva_expanded(session->manual), temp_buffer_pool, session->uid);
		if (ret) {
			npu_err("__vb_qbuf_dmabuf is fail(%d)\n", ret);
			return ret;
		}
	}

	temp_buffer_pool = queue->buffer_pool;
	if (temp_buffer_pool)
		vfree(temp_buffer_pool);

	queue->b_count = 0;

	clear_bit(NPU_QUEUE_STATE_ALLOC, &queue->buffer_pool_state);

	npu_uinfo("ret(%d)\n", session, session->hids, ret);
	return ret;
}

int npu_queue_unmapping(struct npu_memory_region *region, size_t *size, struct npu_queue_list *queue_list, u32 uid)
{
	int ret = 0, i = 0, j = 0;
	struct nq_container	*q_container;
	struct npu_memory_buffer		*q_buffer;

	for (i = 0; i < queue_list->count; i++) {
		q_container = &queue_list->containers[i];
		for (j = 0; j < q_container->count; ++j) {
			q_buffer = &q_container->buffers[j];
			q_buffer->usr.fd = 0;
		}
	}

	return ret;
}

#if IS_ENABLED(CONFIG_NPU_MEMORY_MANAGEMENT)
int npu_queue_map(struct npu_queue_list *queue_list, struct npu_memory_region *region,
	struct npu_memory_buffer *buffer, size_t size, bool is_vmap_req, u32 uid)
{
	int ret = 0;

	struct dma_buf *dma_buf;

	buffer->dma.dma_buf = NULL;
	buffer->dma.attachment = NULL;
	buffer->dma.sgt = NULL;
	buffer->dma.daddr = 0;
	buffer->dma.vaddr = NULL;
	INIT_LIST_HEAD(&buffer->list);

	dma_buf = npu_memory_get_dma_buf(buffer->usr.fd, 0, NULL, uid);
	if (IS_ERR_OR_NULL(dma_buf)) {
		npu_err("dma_buf_get is fail(%p)\n", dma_buf);
		ret = -ENOBUFS;
		return ret;
	}
	buffer->dma.dma_buf = dma_buf;
	buffer->dma.aligned_1MB = true;

	ret = __npu_memory_region_map(region, buffer, false, false, is_vmap_req,
		queue_list->direction == VS4L_DIRECTION_OT ? DMA_FROM_DEVICE : DMA_TO_DEVICE, uid);
	if (ret) {
		npu_queue_unmap(region, buffer, uid);
		return ret;
	}

	npu_memory_region_alloc_dbg_info(region, buffer->dma.dma_buf, buffer->usr.size, uid);
	return ret;
}
#else
int npu_queue_map(struct npu_queue_list *queue_list, struct npu_memory *memory,
	struct npu_memory_buffer *buffer, size_t size, bool is_vmap_req, u32 uid)
{
	buffer->usr.reserved = VS4L_MEMORY_DMABUF_DYNAMIC;
	return npu_memory_map(memory, buffer, true, size, is_vmap_req, uid);
}
#endif /* CONFIG_NPU_MEMORY_MANAGEMENT */

#if IS_ENABLED(CONFIG_NPU_MEMORY_MANAGEMENT)
static void npu_queue_replacement(struct npu_memory_buffer *src, struct npu_memory_buffer *dest,
	struct npu_memory_region* region, struct vs4l_buffer *buffer, u32 uid)
{
	memcpy(dest, src, sizeof(*src));
	dest->usr.offset = src->usr.offset = buffer->roi.offset;
}
#else
static void npu_queue_replacement(struct npu_memory_buffer *src, struct npu_memory_buffer *dest,
	__attribute__((unused))struct npu_memory* memory, struct vs4l_buffer *buffer, u32 uid)
{
	dest->usr.fd = src->usr.fd;
	dest->dma.dma_buf = src->dma.dma_buf;
	dest->dma.attachment = src->dma.attachment;
	dest->dma.sgt = src->dma.sgt;
	dest->dma.vaddr = src->dma.vaddr;
	dest->dma.daddr = src->dma.daddr;
	dest->dma.aligned_1MB = src->dma.aligned_1MB;
	dest->usr.offset = src->usr.offset = buffer->roi.offset;
	dest->usr.reserved = src->usr.reserved;
}
#endif /* CONFIG_NPU_MEMORY_MANAGEMENT */

int npu_queue_mapping(struct npu_memory_region *region, size_t	*size, struct npu_queue *queue,
			struct npu_queue_list *queue_list, struct vs4l_container_list *c, bool is_vmap_req, u32 uid)
{
	int ret = 0, i = 0, j = 0, k = 0, flag = 0;
	struct vs4l_container *container;
	struct vs4l_buffer *buffer;
	struct nq_container *q_container;
	struct npu_memory_buffer *q_buffer;
	int total_hit_count = 0;
	int total_buffer_count = 0;

	if (unlikely(!region)) {
		npu_err("Failed to get region\n");
		return -EINVAL;
	}

	queue_list->id = c->id;
	queue_list->index = c->index;
	queue_list->count = c->count;
	queue_list->flags = c->flags;
	queue_list->direction = c->direction;
	npu_info_with_uid("[%s] queue_list->count(%d), c->count(%d)\n",
		uid, (queue_list->direction == 1) ? "in" : "ot", queue_list->count, c->count);

	for (i = 0; i < c->count; ++i) {
		int container_hit_count = 0;
		container = &c->containers[i];
		q_container = &queue_list->containers[i];
		q_container->count = container->count;
		switch (container->memory) {
		case VS4L_MEMORY_DMABUF:
			for (j = 0; j < container->count; ++j) {
				struct dma_buf *dma_buf;
				buffer = &container->buffers[j];
				q_buffer = &q_container->buffers[j];
				dma_buf = dma_buf_get(buffer->m.fd);
				flag = 0;

				for (k = 0; k < queue->b_count; k++) {
					if (dma_buf == queue->buffer_pool[k].dma.dma_buf) {
						flag = 1;
						npu_info_with_uid("[%s]fd(%d) is already mapped\n",
							uid, (queue_list->direction == 1) ? "in" : "ot", buffer->m.fd);
						break;
					}
				}

				if (flag) {
					npu_info_with_uid("[find][%s] k(%d), b_count(%u)\n",
						uid, (queue_list->direction == 1) ? "in" : "ot", k, queue->b_count);
					npu_queue_replacement(&queue->buffer_pool[k], q_buffer, region, buffer, uid);
					container_hit_count++;
				} else {
					if (queue->b_count > VS4L_DIRECTION_OT * NPU_MAX_QUEUE * NPU_FRAME_MAX_CONTAINERLIST) {
						dma_buf_put(dma_buf);
						return -EFBIG;
					}

					npu_info_with_uid("[new][%s] k(%d), b_count(%u)\n",
						uid, (queue_list->direction == 1) ? "in" : "ot", k, queue->b_count);
					q_buffer->usr.fd = buffer->m.fd;
					q_buffer->usr.size = size[i];
					q_buffer->usr.offset = buffer->roi.offset;

					ret = npu_queue_map(queue_list, region, q_buffer, size[i], is_vmap_req, uid);
					if (ret) {
						npu_err_with_uid("__vb_qbuf_dmabuf is fail(%d), size(%zu)\n", uid, ret, size[i]);
						dma_buf_put(dma_buf);
						return ret;
					}

					npu_queue_replacement(q_buffer, &queue->buffer_pool[k], region, buffer, uid);
					npu_memory_buffer_replace(region, q_buffer, &queue->buffer_pool[k], uid);
					queue->b_count++;
				}

				dma_buf_put(dma_buf);
			}
			break;
		default:
			buffer = &container->buffers[j];
			npu_err_with_uid("unsupported container memory type i %d, memory %d, fd %d\n",
					uid, i, container->memory, buffer->m.fd);
			ret = -EOPNOTSUPP;
			return ret;
		}
		npu_info_with_uid("[container][%s][%d] hit ratio = %d/%d\n", uid,
			(queue_list->direction == 1) ? "in" : "ot", i, container_hit_count, container->count);

		total_hit_count += container_hit_count;
		total_buffer_count += container->count;
	}
	npu_info_with_uid("[containerList][%d] total hit ratio = %d/%d\n", uid,
		c->index, total_hit_count, total_buffer_count);

	return ret;
}

int npu_queue_check(unsigned long state, struct vs4l_container_list *c)
{
	int ret = 0;
	int i;

	if (c->index >= NPU_FRAME_MAX_CONTAINERLIST) {
		npu_err("invalid container list index\n");
		ret = -EFBIG;
		goto p_err;
	}

	for (i = 0; i < c->count; i++) {
		if (c->containers[i].count > NPU_FRAME_MAX_BUFFER) {
			npu_err("Max buffers are %d; passed %d buffers\n",
				NPU_FRAME_MAX_BUFFER, c->containers[i].count);
			ret = -ENOSPC;
			goto p_err;
		}
	}

	if (!test_bit(NPU_QUEUE_STATE_DEQUEUED, &state)) {
		npu_err("buffer already in use\n");
		ret = -EPERM;
		goto p_err;
	}

p_err:
	return ret;
}

static int npu_queue_update(struct npu_queue_list *queue_list, struct vs4l_container_list *c)
{
	int ret = 0, i = 0, j = 0;
	struct vs4l_container *container;
	struct vs4l_buffer *buffer;
	struct nq_container *q_container;
	struct npu_memory_buffer *q_buffer;

	queue_list->id = c->id;
	queue_list->flags = c->flags;

	if (queue_list->count != c->count) {
		ret = -ERANGE;
		npu_err("container_list count(%d) should not vary than queue_list count(%d)\n",
			c->count, queue_list->count);
		return ret;
	}

	for (i = 0; i < c->count; ++i) {
		container = &c->containers[i];
		q_container = &queue_list->containers[i];
		q_container->count = container->count;
		switch (container->memory) {
		case VS4L_MEMORY_DMABUF:
			for (j = 0; j < container->count; ++j) {
				buffer = &container->buffers[j];
				q_buffer = &q_container->buffers[j];

				if (q_buffer->usr.offset != buffer->roi.offset)
					q_buffer->usr.offset = buffer->roi.offset;
			}
			break;
		default:
			buffer = &container->buffers[j];
			npu_err("unsupported container memory type i %d, memory %d, fd %d\n",
					i, container->memory, buffer->m.fd);
			ret = -EOPNOTSUPP;
			return ret;
		}
	}

	return ret;
}

int npu_queue_qbuf_cancel(struct npu_queue *queue, struct vs4l_container_bundle *cbundle)
{
	int ret = 0;
	int ret2 = 0;
	struct npu_queue_list *inqueue;
	struct npu_queue_list *otqueue;
	struct npu_vertex_ctx *vctx = container_of(queue, struct npu_vertex_ctx, queue);
	struct npu_session *session = container_of(vctx, struct npu_session, vctx);

	npu_pm_wake_lock(session);

	inqueue = &queue->inqueue[cbundle->m[0].clist->index];
	otqueue = &queue->otqueue[cbundle->m[1].clist->index];

	if (test_bit(VS4L_CL_FLAG_CANCEL_DD, &inqueue->state) || test_bit(VS4L_CL_FLAG_CANCEL_DD, &otqueue->state)
				|| !test_bit(NPU_QUEUE_STATE_QUEUED, &inqueue->state)) {
		set_bit(VS4L_CL_FLAG_CANCEL_DD, &inqueue->flags);
		set_bit(VS4L_CL_FLAG_CANCEL_DD, &otqueue->flags);
		ret = -EPERM;
		npu_warn("the target frame is not in the queue. ret=(%d)\n", ret);
		goto p_err;
	}

	if (test_bit(NPU_QUEUE_STATE_DONE, &inqueue->state)) {
		ret = -EINPROGRESS;
		npu_warn("the target frame is already done. ret=(%d)\n", ret);
		goto p_err;
	}

	if ((inqueue->id != cbundle->m[0].clist->id) || (otqueue->id != cbundle->m[1].clist->id)) {
		ret = -ENODATA;
		npu_userr("inqueue or outqueue id is not matched. ret=(%d)\n", session, session->hids, ret);
		goto p_err;
	}

	ret = npu_session_queue_cancel(queue, inqueue, otqueue);
	if (ret) {
		npu_userr("npu_session_queue_cancel is fail(%d)\n", session, session->hids, ret);
		goto p_err;
	}

	set_bit(NPU_QUEUE_STATE_QUEUED_CANCEL, &inqueue->state);
	set_bit(NPU_QUEUE_STATE_QUEUED_CANCEL, &otqueue->state);

	set_bit(VS4L_CL_FLAG_DONE, &inqueue->flags);
	set_bit(VS4L_CL_FLAG_DONE, &otqueue->flags);

p_err:
	ret2 = fill_vs4l_buffer(inqueue, cbundle->m[0].clist, true);
	if (ret2)
		npu_userr("fails to fill vs4l buffer for output. ret=(%d)\n", session, session->hids, ret2);

	ret2 = fill_vs4l_buffer(otqueue, cbundle->m[1].clist, true);
	if (ret2)
		npu_userr("fails to fill vs4l buffer for output. ret=(%d)\n", session, session->hids, ret2);

	npu_pm_wake_unlock(session);

	return ret;
}

static int npu_queue_check_sync_fence(struct npu_queue_list *queue_list, struct npu_session *session)
{
	int ret = 0;
	struct nq_container *container;
	struct npu_memory_buffer *buffers;
	struct dma_fence *fence;

	container = &queue_list->containers[0];
	buffers = &(container->buffers[0]);

	fence = buffers->fence.d_fence;
	if (fence == NULL) {
		npu_uerr("[FENCE] this buffer does not have fence\n", session, session->hids);
		ret = -EINVAL;
		goto exit;
	}
	npu_uinfo("[FENCE] check done\n", session, session->hids);
exit:
	return ret;
}

static struct dma_fence *npu_queue_cast_sync_fence(struct npu_queue_list *queue_list)
{
	struct nq_container *container;
	struct npu_memory_buffer *buffers;

	container = &queue_list->containers[0];
	buffers = &(container->buffers[0]);

	if (buffers->fence.d_fence == NULL)
		return NULL;

	return buffers->fence.d_fence;
}

static int npu_queue_get_sync_fence(struct npu_queue_list *queue_list, struct npu_session *session, int sync_fd)
{
	int ret = 0;
	struct nq_container *container;
	struct npu_memory_buffer *buffers;
	struct dma_fence *fence;
	struct sync_file *sync_file;

	container = &queue_list->containers[0];
	buffers = &(container->buffers[0]);

	fence = sync_file_get_fence(sync_fd);
	if (IS_ERR_OR_NULL(fence)) {
		npu_uerr("[FENCE] sync_file_get_fence is failed\n", session, session->hids);
		ret = -ENODEV;
		goto p_err;
	}

	sync_file = sync_file_create(fence);
	if (IS_ERR_OR_NULL(sync_file)) {
		npu_uerr("[FENCE] sync_file_create is failed\n", session, session->hids);
		ret = -EINVAL;
		goto p_err;
	}

	buffers->fence.is_out = false;
	buffers->fence.is_alloc = true;
	buffers->fence.fd = sync_fd;
	buffers->fence.d_fence = fence;
	buffers->fence.sync_file = sync_file;

	return ret;
p_err:
	if (fence)
		dma_fence_put(fence);

	return ret;
}

static void npu_queue_put_sync_fence(struct npu_queue_list *queue_list, struct npu_session *session)
{
	struct nq_container *container;
	struct npu_memory_buffer *buffers;
	struct dma_fence *fence;
	struct sync_file *sync_file;

	if (!test_bit(NPU_QUEUE_STATE_ALLOC_SYNC_FENCE, &queue_list[0].state)) {
		npu_uinfo("[FENCE] this infence state is not alloc\n", session, session->hids);
		return;
	}

	npu_uinfo("[FENCE] Start put infence\n", session, session->hids);

	container = &queue_list->containers[0];
	buffers = &(container->buffers[0]);

	fence = buffers->fence.d_fence;
	if (fence) {
		dma_fence_put(fence);
	} else {
		npu_uerr("[FENCE] dma_fence is empty\n", session, session->hids);
	}

	sync_file = buffers->fence.sync_file;
	if (sync_file) {
		fput(sync_file->file);
	} else {
		npu_uerr("[FENCE] sync_file is empty\n", session, session->hids);
	}

	buffers->fence.is_alloc = false;
	buffers->fence.fd = -1;
	buffers->fence.d_fence = NULL;
	buffers->fence.sync_file = NULL;

	return;
}

static const char *npu_queue_fence_get_driver_name(struct dma_fence *fence)
{
	return "npu_queue_fence_driver";
}

static const char *npu_queue_fence_get_timeline_name(struct dma_fence *fence)
{
	return "npu_queue_fence_timeline";
}

static const struct dma_fence_ops npu_queue_fence_ops = {
	.get_driver_name = npu_queue_fence_get_driver_name,
	.get_timeline_name = npu_queue_fence_get_timeline_name,
};

static struct dma_fence *npu_queue_create_fence(struct npu_dma_fence *fence)
{
	struct dma_fence *d_fence;

	d_fence = kzalloc(sizeof(struct dma_fence), GFP_KERNEL);
	if (!d_fence) {
		npu_err("Can not allocate dma_fence\n");
		return NULL;
	}

	fence->d_fence = d_fence;

	spin_lock_init(&fence->lock);

	dma_fence_init(fence->d_fence, &npu_queue_fence_ops, &fence->lock,
			dma_fence_context_alloc(1), 1);

	return fence->d_fence;
}

static int npu_queue_create_sync_fence(struct npu_queue_list *queue_list,struct npu_session *session, u32 *sync_fd)
{
	int ret = 0;
	int fd = -1;
	struct nq_container *container;
	struct npu_memory_buffer *buffers;
	struct dma_fence *fence;
	struct sync_file *sync_file;

	container = &queue_list->containers[0];
	buffers = &(container->buffers[0]);

	fence = npu_queue_create_fence(&buffers->fence);
	if (IS_ERR_OR_NULL(fence)) {
		npu_uerr("[FENCE] npu_queue_create_fence is failed\n", session, session->hids);
		ret = -ENOMEM;
		goto p_err;
	}

	sync_file = sync_file_create(fence);
	if (IS_ERR_OR_NULL(sync_file)) {
		npu_uerr("[FENCE] sync_file_create is failed\n", session, session->hids);
		ret = -ENOMEM;
		goto p_err;
	}
	buffers->fence.sync_file = sync_file;

	fd = get_unused_fd_flags(O_CLOEXEC);
	if (fd < 0) {
		npu_uerr("[FENCE] get_unused_fd_flags is failed\n", session, session->hids);
		ret = -ENOMEM;
		goto p_err;
	}
	npu_uinfo("[FENCE] fd(%d), tgid(%d) pid(%d), current(%s), parent pid(%d), parent(%s)\n",
		session, session->hids, fd, session->tgid, session->pid, session->comm, session->p_tgid, session->p_comm);

	fd_install(fd, sync_file->file);

	buffers->fence.is_out = true;
	buffers->fence.is_alloc = true;
	buffers->fence.fd = fd;
	*sync_fd = fd;

	return ret;
p_err:
	if (buffers->fence.sync_file) {
		fput(sync_file->file);
		buffers->fence.sync_file = NULL;
	}

	if (fence) {
		dma_fence_put(fence);
		buffers->fence.d_fence = NULL;
	}

	return ret;
}

static int npu_queue_remove_sync_fence(struct npu_queue_list *queue_list, struct npu_session *session)
{
	int ret = 0;
	int fd = 0;
	struct nq_container *container;
	struct npu_memory_buffer *buffers;
	struct dma_fence *fence;

	container = &queue_list->containers[0];
	buffers = &(container->buffers[0]);

	fd = buffers->fence.fd;
	fence = buffers->fence.d_fence;
	if (fence == NULL) {
		npu_uerr("[FENCE] dma_fence is empty\n", session, session->hids);
		ret = -ENODEV;
		goto p_err;
	}

	dma_fence_put(fence);

	buffers->fence.d_fence = NULL;
	buffers->fence.sync_file = NULL;
	buffers->fence.fd = -1;
	buffers->fence.is_alloc = false;

p_err:
	return ret;
}

void npu_queue_close_sync_fence(struct npu_queue_list *queue_list, struct npu_session *session)
{
	int ret = 0;
	struct npu_memory_buffer *buffers;

	if (!test_bit(NPU_QUEUE_STATE_ALLOC_SYNC_FENCE, &queue_list[0].state))
		return;

	buffers = queue_list[0].containers[0].buffers;
	if (buffers == NULL) {
		npu_uinfo("[FENCE] buffer is already free\n", session, session->hids);
		return;
	}

	if (buffers->fence.is_alloc) {
		if (buffers->fence.is_out) {
			ret = npu_queue_remove_sync_fence(queue_list, session);
			if (ret)
				npu_uerr("[FENCE] npu_queue_remove_sync_fence(out) is failed(%d)\n", session, session->hids, ret);
		} else { // is_out is false = infence
			npu_queue_put_sync_fence(queue_list, session);
		}

		clear_bit(NPU_QUEUE_STATE_ALLOC_SYNC_FENCE, &queue_list[0].state);
	}

	return;
}

int npu_queue_sync_add(struct npu_queue *queue, struct vs4l_container_bundle *cbundle)
{
	int ret = 0;
	u32 sync_fd = 0;
	struct npu_vertex_ctx *vctx = container_of(queue, struct npu_vertex_ctx, queue);
	struct npu_session *session = container_of(vctx, struct npu_session, vctx);
	struct npu_queue_list *inqueue;
	struct npu_queue_list *otqueue;

	inqueue = &queue->inqueue[cbundle->m[0].clist->index];
	otqueue = &queue->otqueue[cbundle->m[1].clist->index];
	if (unlikely(!inqueue)) {
		npu_userr("Failed to get inqueue\n", session, session->hids);
		ret = -EINVAL;
		goto p_err;
	}

	if (unlikely(!otqueue)) {
		npu_userr("Failed to get otqueue\n", session, session->hids);
		ret = -EINVAL;
		goto p_err;
	}

	if (test_bit(NPU_QUEUE_STATE_QUEUED_CANCEL, &inqueue->state)) {
		if (test_bit(NPU_QUEUE_STATE_DEQUEUED, &inqueue->state)) {
			clear_bit(NPU_QUEUE_STATE_QUEUED_CANCEL, &inqueue->state);
			clear_bit(NPU_QUEUE_STATE_QUEUED_CANCEL, &otqueue->state);
		} else {
			return -EPERM;
		}
	}

	if (!test_bit(NPU_QUEUE_STATE_PREPARE, &inqueue->state) ||
		!test_bit(NPU_QUEUE_STATE_PREPARE, &otqueue->state)) {
		npu_uerr("prepare is not ready, fail(%d)\n", session, session->hids, ret);
		ret = -EPERM;
		goto p_err;
	}

	if ((int)(cbundle->m[0].clist->reserved1) == -1) {
		session->is_fence_skip = true;
	} else {
		ret = npu_queue_get_sync_fence(inqueue, session, (int)(cbundle->m[0].clist->reserved1));
		if (ret) {
			npu_userr("Failed to get fence\n", session, session->hids);
			goto p_err;
		}
		npu_uinfo("[FENCE] success get cbundle(sync_fd(%u)) from GPU\n",
				session, session->hids, cbundle->m[0].clist->reserved1);
		set_bit(NPU_QUEUE_STATE_ALLOC_SYNC_FENCE, &inqueue->state);
	}

	ret = npu_queue_create_sync_fence(otqueue, session, &sync_fd);
	if (ret) {
		npu_userr("[FENCE] Failed to create fence\n", session, session->hids);
		cbundle->m[1].clist->reserved1 = -1;
		goto p_err;
	}

	cbundle->m[1].clist->reserved1 = sync_fd;
	set_bit(NPU_QUEUE_STATE_ALLOC_SYNC_FENCE, &otqueue->state);

	npu_uinfo("[FENCE] success set cbundle(%u), sync_fd(%d)\n",
			session, session->hids, cbundle->m[1].clist->reserved1, sync_fd);
p_err:
	return ret;
}

int npu_queue_sync_remove(struct npu_queue *queue, struct vs4l_container_bundle *cbundle)
{
	int ret = 0;
	struct npu_vertex_ctx *vctx = container_of(queue, struct npu_vertex_ctx, queue);
	struct npu_session *session = container_of(vctx, struct npu_session, vctx);
	struct npu_queue_list *inqueue;
	struct npu_queue_list *otqueue;

	inqueue = &queue->inqueue[cbundle->m[0].clist->index];
	if (unlikely(!inqueue)) {
		npu_userr("Failed to get inqueue\n", session, session->hids);
		ret = -EINVAL;
		goto p_err;
	}

	otqueue = &queue->otqueue[cbundle->m[1].clist->index];
	if (unlikely(!otqueue)) {
		npu_userr("Failed to get otqueue\n", session, session->hids);
		ret = -EINVAL;
		goto p_err;
	}

	if (test_bit(NPU_QUEUE_STATE_QUEUED_CANCEL, &inqueue->state)) {
		if (test_bit(NPU_QUEUE_STATE_DEQUEUED, &inqueue->state)) {
			clear_bit(NPU_QUEUE_STATE_QUEUED_CANCEL, &inqueue->state);
			clear_bit(NPU_QUEUE_STATE_QUEUED_CANCEL, &otqueue->state);
		} else {
			return -EPERM;
		}
	}

	if (!test_bit(NPU_QUEUE_STATE_PREPARE, &inqueue->state) ||
		!test_bit(NPU_QUEUE_STATE_PREPARE, &otqueue->state)) {
		npu_uerr("prepare is not ready, fail(%d)\n", session, session->hids, ret);
		ret = -EPERM;
		goto p_err;
	}

	npu_queue_put_sync_fence(inqueue, session);
	clear_bit(NPU_QUEUE_STATE_ALLOC_SYNC_FENCE, &inqueue->state);

	ret = npu_queue_remove_sync_fence(otqueue, session);
	if (ret) {
		npu_uerr("[FENCE] npu_queue_remove_sync_fence is failed(%d)\n", session, session->hids, ret);
		goto p_err;
	}
	clear_bit(NPU_QUEUE_STATE_ALLOC_SYNC_FENCE, &otqueue->state);

p_err:
	return ret;
}

static int npu_queue_fence_wait(struct dma_fence *fence, struct npu_session *session)
{
	bool interruptible = false;
	int ret = 0;
	long lret = 0;

	lret = dma_fence_wait_timeout(fence, interruptible, msecs_to_jiffies(5000));

	if (lret > 0) {
		npu_uinfo("[FENCE] wait success\n", session, session->hids);
	} else if (lret == 0) {
		npu_uerr("[FENCE] timeout wait\n", session, session->hids);
		ret = -ETIMEDOUT;
	} else { // lret < 0
		npu_uerr("[FENCE] failed (%ld)\n", session, session->hids, lret);
		ret = (int)lret;
	}

	return ret;
}

static int npu_queue_fence_signal(struct dma_fence *fence, struct npu_session *session)
{
	int ret = 0;

	ret = dma_fence_signal(fence);
	if (ret)
		npu_uerr("[FENCE] failed send signal(%d)\n", session, session->hids, ret);

	return ret;
}

int npu_queue_qbuf(struct npu_queue *queue, struct vs4l_container_bundle *cbundle, bool sync_fence)
{
	int ret = 0;
	struct npu_vertex_ctx *vctx = container_of(queue, struct npu_vertex_ctx, queue);
	struct npu_session *session = container_of(vctx, struct npu_session, vctx);
	struct npu_queue_list *inqueue;
	struct npu_queue_list *otqueue;

#if IS_ENABLED(CONFIG_NPU_PM_SLEEP_WAKEUP)
	npu_pm_wake_lock(session);
#endif

	npu_profile_record_start(PROFILE_DD_QUEUE, cbundle->m[0].clist->index, ktime_to_us(ktime_get_boottime()), 2, session->uid);

	inqueue = &queue->inqueue[cbundle->m[0].clist->index];
	otqueue = &queue->otqueue[cbundle->m[1].clist->index];
	if (unlikely(!inqueue)) {
		npu_userr("Failed to get inqueue\n", session, session->hids);
		ret = -EINVAL;
		goto p_err;
	}

	if (unlikely(!otqueue)) {
		npu_userr("Failed to get otqueue\n", session, session->hids);
		ret = -EINVAL;
		goto p_err;
	}

	if (test_bit(NPU_QUEUE_STATE_QUEUED_CANCEL, &inqueue->state)) {
		if (test_bit(NPU_QUEUE_STATE_DEQUEUED, &inqueue->state)) {
			clear_bit(NPU_QUEUE_STATE_QUEUED_CANCEL, &inqueue->state);
			clear_bit(NPU_QUEUE_STATE_QUEUED_CANCEL, &otqueue->state);
		} else {
			return -EPERM;
		}
	}

	if (!test_bit(NPU_QUEUE_STATE_PREPARE, &inqueue->state) ||
		!test_bit(NPU_QUEUE_STATE_PREPARE, &otqueue->state)) {
		ret = npu_queue_prepare(queue, cbundle);
		if (ret) {
			npu_uerr("vpu_queue_qbuf is fail(%d)\n", session, session->hids, ret);
			goto p_err;
		}
	}

	ret = npu_queue_update(inqueue, cbundle->m[0].clist);
	if (ret) {
		npu_userr("npu_queue_update(in) is fail(%d)\n", session, session->hids, ret);
		goto p_err;
	}

	ret = npu_queue_update(otqueue, cbundle->m[1].clist);
	if (ret) {
		npu_userr("npu_queue_update(out) is fail(%d)\n", session, session->hids, ret);
		goto p_err;
	}

	npu_queue_buf_sync(inqueue, NPU_FRAME_QBUF);
	npu_queue_buf_sync(otqueue, NPU_FRAME_QBUF);

	ret = npu_session_update_iofm(queue, inqueue);
	if (ret) {
		npu_uerr("npu_session_update_iofm(in) is fail(%d)\n", session, session->hids, ret);
		npu_session_dump(session);
		npu_sessionmgr_dump(session->cookie, true);
		goto p_err;
	}

	ret = npu_session_update_iofm(queue, otqueue);
	if (ret) {
		npu_uerr("npu_session_update_iofm(out) is fail(%d)\n", session, session->hids, ret);
		npu_session_dump(session);
		npu_sessionmgr_dump(session->cookie, true);
		goto p_err;
	}
	npu_profile_record_end(PROFILE_DD_QUEUE, cbundle->m[0].clist->index, ktime_to_us(ktime_get_boottime()), 2, session->uid);

	npu_profile_record_start(PROFILE_DD_SESSION, cbundle->m[0].clist->index, ktime_to_us(ktime_get_boottime()), 2, session->uid);

	if (sync_fence) {
		ret = npu_queue_check_sync_fence(inqueue, session);
		if (ret) {
			npu_uerr("[FENCE] fail(%d) in npu_queue_check_sync_fence for inqueue\n", session, session->hids, ret);
			goto p_err;
		}
		ret = npu_queue_check_sync_fence(otqueue, session);
		if (ret) {
			npu_uerr("[FENCE] fail(%d) in npu_queue_check_sync_fence for otqueue\n", session, session->hids, ret);
			goto p_err;
		}

		ret = npu_queue_fence_wait(npu_queue_cast_sync_fence(inqueue), session);
		if (ret) {
			npu_uerr("[FENCE] fail(%d) in npu_queue_fence_wait\n", session, session->hids, ret);
			goto p_err;
		} else {
			npu_uinfo("[FENCE] signal is come\n", session, session->hids);
		}
	}

	ret = npu_session_queue(queue, inqueue, otqueue);
	if (ret) {
		npu_uerr("fail(%d) in npu_session_queue\n", session, session->hids, ret);
		npu_session_dump(session);
		npu_sessionmgr_dump(session->cookie, true);
		goto p_err;
	}

	set_bit(NPU_QUEUE_STATE_QUEUED, &inqueue->state);
	set_bit(NPU_QUEUE_STATE_QUEUED, &otqueue->state);

p_err:
#if IS_ENABLED(CONFIG_NPU_PM_SLEEP_WAKEUP)
	npu_pm_wake_unlock(session);
#endif
	return ret;
}

int npu_queue_alloc(struct npu_queue_list *queue_list, struct vs4l_container_list *c)
{
	int ret = 0, i = 0;
	struct nq_container *temp_container;
	struct npu_memory_buffer *temp_buffer;

	if (test_bit(NPU_QUEUE_STATE_ALLOC, &queue_list->state)) {
		npu_info("inqueue/otqueue is already in alloc state\n");
		return ret;
	}

	temp_container = kzalloc(c->count * sizeof(struct nq_container), GFP_KERNEL);
	if (temp_container == NULL) {
		ret = -ENOMEM;
		return ret;
	}

	queue_list->containers = temp_container;
	for (i = 0; i < c->count; i++) {
		temp_buffer = kvmalloc(c->containers[i].count * sizeof(struct npu_memory_buffer), GFP_KERNEL | __GFP_ZERO);
		if (temp_buffer == NULL) {
			ret = -ENOMEM;
			return ret;
		}
		queue_list->containers[i].buffers = temp_buffer;
	}

	return ret;
}

int npu_queue_buffer_pool_alloc(struct npu_queue *queue)
{
	int ret = 0;
	struct npu_memory_buffer *temp_buffer_pool;
	struct npu_vertex_ctx *vctx;
	struct npu_session *session;

	vctx = container_of(queue, struct npu_vertex_ctx, queue);
	session = container_of(vctx, struct npu_session, vctx);

	if (unlikely(!session)) {
		npu_err("Failed to get session\n");
		ret = -EINVAL;
		goto p_err;
	}

	if (test_bit(NPU_QUEUE_STATE_ALLOC, &queue->buffer_pool_state)) {
		npu_info("[POOL] inqueue/otqueue is already in alloc state\n");
		return ret;
	}

	temp_buffer_pool = vzalloc(VS4L_DIRECTION_OT * NPU_MAX_QUEUE * NPU_FRAME_MAX_CONTAINERLIST *
		sizeof(struct npu_memory_buffer));
	if (temp_buffer_pool == NULL) {
		ret = -ENOMEM;
		return ret;
	}

	queue->buffer_pool = temp_buffer_pool;
	queue->b_count = 0;

	npu_uinfo("ret(%d)\n", session, session->hids, ret);
p_err:
	return ret;
}

int npu_queue_prepare(struct npu_queue *queue, struct vs4l_container_bundle *cbundle)
{
	int ret = 0;
	struct npu_vertex_ctx *vctx;
	struct npu_session *session;
	struct npu_queue_list *inqueue;
	struct npu_queue_list *otqueue;
	bool is_vmap_req = true;

	vctx = container_of(queue, struct npu_vertex_ctx, queue);
	session = container_of(vctx, struct npu_session, vctx);

	if (unlikely(!session)) {
		npu_err("Failed to get session\n");
		ret = -EINVAL;
		goto p_err;
	}

	inqueue = &queue->inqueue[cbundle->m[0].clist->index];
	otqueue = &queue->otqueue[cbundle->m[1].clist->index];
	if (unlikely(!inqueue)) {
		npu_userr("Failed to get inqueue\n", session, session->hids);
		ret = -EINVAL;
		goto p_err;
	}

	if (unlikely(!otqueue)) {
		npu_userr("Failed to get otqueue\n", session, session->hids);
		ret = -EINVAL;
		goto p_err;
	}

	inqueue->flags = cbundle->m[0].clist->flags;
	otqueue->flags = cbundle->m[1].clist->flags;

	if (!test_bit(NPU_QUEUE_STATE_DEQUEUED, &inqueue->state)) {
		npu_userr("invalid in invb state(%lu)\n", session, session->hids, inqueue->state);
		return -EPERM;
	}

	if (!test_bit(NPU_QUEUE_STATE_DEQUEUED, &otqueue->state)) {
		npu_userr("invalid in otvb state(%lu)\n", session, session->hids, otqueue->state);
		return -EPERM;
	}

	/* vaddr is not used for NPU, but DSP uses vaddr */
	is_vmap_req = ((session->hids & NPU_HWDEV_ID_DSP) ? true : false);

	ret = npu_queue_check(inqueue->state, cbundle->m[0].clist);
	if (ret) {
		npu_userr("npu_queue_check(in) is fail(%d)\n", session, session->hids, ret);
		goto p_err;
	}

	ret = npu_queue_check(otqueue->state, cbundle->m[1].clist);
	if (ret) {
		npu_userr("npu_queue_check(out) is fail(%d)\n", session, session->hids, ret);
		goto p_err;
	}

	ret = npu_queue_alloc(inqueue, cbundle->m[0].clist);
	if (ret) {
		npu_userr("npu_queue_alloc(in) is fail(%d)\n", session, session->hids, ret);
		goto p_err;
	}

	ret = npu_queue_alloc(otqueue, cbundle->m[1].clist);
	if (ret) {
		npu_userr("npu_queue_alloc(out) is fail(%d)\n", session, session->hids, ret);
		goto p_err;
	}

	ret = npu_queue_buffer_pool_alloc(queue);
	if (ret) {
		npu_userr("npu_queue_buffer_pool_alloc is fail(%d)\n", session, session->hids, ret);
		goto p_err;
	}

	set_bit(NPU_QUEUE_STATE_ALLOC, &inqueue->state);
	set_bit(NPU_QUEUE_STATE_ALLOC, &otqueue->state);
	set_bit(NPU_QUEUE_STATE_ALLOC, &queue->buffer_pool_state);

	ret = npu_queue_mapping(npu_memory_region_get_dva_expanded(session->manual),
		queue->insize, queue, inqueue, cbundle->m[0].clist, is_vmap_req, session->uid);
	if (ret) {
		npu_userr("npu_queue_mapping(in) is fail(%d)\n", session, session->hids, ret);
		goto p_err;
	}

	ret = npu_queue_mapping(npu_memory_region_get_dva_expanded(session->manual),
		queue->otsize, queue, otqueue, cbundle->m[1].clist, is_vmap_req, session->uid);
	if (ret) {
		npu_userr("npu_queue_mapping(out) is fail(%d)\n", session, session->hids, ret);
		goto p_err;
	}

	ret = npu_session_prepare(queue, inqueue);
	if (ret) {
		npu_uerr("npu_session_prepare(in) is fail(%d)\n", session, session->hids, ret);
		npu_session_dump(session);
		npu_sessionmgr_dump(session->cookie, true);
		goto p_err;
	}
	ret = npu_session_prepare(queue, otqueue);
	if (ret) {
		npu_uerr("npu_session_prepare(out) is fail(%d)\n", session, session->hids, ret);
		npu_session_dump(session);
		npu_sessionmgr_dump(session->cookie, true);
		goto p_err;
	}

	set_bit(NPU_QUEUE_STATE_PREPARE, &inqueue->state);
	set_bit(NPU_QUEUE_STATE_PREPARE, &otqueue->state);
	set_bit(NPU_QUEUE_STATE_PREPARE, &queue->buffer_pool_state);

	npu_uinfo("ret(%d)\n", session, session->hids, ret);
p_err:
	return ret;
}

int npu_queue_flush(struct npu_queue *queue, struct npu_queue_list *queue_list)
{
	int ret = 0;
	struct npu_vertex_ctx *vctx;
	struct npu_session *session;

	vctx = container_of(queue, struct npu_vertex_ctx, queue);
	session = container_of(vctx, struct npu_session, vctx);

	ret = npu_queue_unmapping(npu_memory_region_get_dva_expanded(session->manual),
		queue->insize, queue_list, session->uid);
	if (ret) {
		npu_userr("npu_queue_unmapping(in) is fail(%d)\n", session, session->hids, ret);
		goto p_err;
	}

	ret = npu_session_unprepare(queue, queue_list);
	if (ret) {
		npu_userr("npu_session_unprepare(out) is fail(%d)\n", session, session->hids, ret);
		npu_session_dump(session);
		npu_sessionmgr_dump(session->cookie, true);
		goto p_err;
	}

p_err:
	return ret;
}

int npu_queue_unprepare(struct npu_queue *queue, struct vs4l_container_bundle *cbundle)
{
	int ret = 0;
	struct npu_vertex_ctx *vctx;
	struct npu_session *session;
	struct npu_queue_list *inqueue;
	struct npu_queue_list *otqueue;

	vctx = container_of(queue, struct npu_vertex_ctx, queue);
	session = container_of(vctx, struct npu_session, vctx);

	if (unlikely(!session)) {
		npu_err("Failed to get session\n");
		ret = -EINVAL;
		goto p_err;
	}

	inqueue = &queue->inqueue[cbundle->m[0].clist->index];
	otqueue = &queue->otqueue[cbundle->m[1].clist->index];
	if (unlikely(!inqueue)) {
		npu_userr("Failed to get inqueue\n", session, session->hids);
		ret = -EINVAL;
		goto p_err;
	}

	if (unlikely(!otqueue)) {
		npu_userr("Failed to get otqueue\n", session, session->hids);
		ret = -EINVAL;
		goto p_err;
	}

	ret = npu_queue_buffer_pool_free(queue, session);
	if (ret) {
		npu_err("npu_queue_buffer_pool_free is fail(%d)\n", ret);
		goto p_err;
	}

	ret = npu_queue_flush(queue, inqueue);
	if (ret) {
		npu_err("npu_queue_flush(in) is fail(%d)\n", ret);
		goto p_err;
	}

	ret = npu_queue_flush(queue, otqueue);
	if (ret) {
		npu_err("npu_queue_flush(out) is fail(%d)\n", ret);
		goto p_err;
	}

	set_bit(NPU_QUEUE_STATE_UNPREPARE, &inqueue->state);
	set_bit(NPU_QUEUE_STATE_UNPREPARE, &otqueue->state);
	set_bit(NPU_QUEUE_STATE_UNPREPARE, &queue->buffer_pool_state);
	clear_bit(NPU_QUEUE_STATE_PREPARE, &inqueue->state);
	clear_bit(NPU_QUEUE_STATE_PREPARE, &otqueue->state);
	clear_bit(NPU_QUEUE_STATE_PREPARE, &queue->buffer_pool_state);

	npu_uinfo("ret(%d)\n", session, session->hids, ret);
p_err:
	return ret;
}

bool check_done_for_me(struct npu_queue_list *queue)
{
	if (!test_bit(NPU_QUEUE_STATE_DONE, &queue->state))
		return false;

	return true;
}

int npu_queue_wait_for_done(struct npu_session *session, struct npu_queue_list *queue_list, int nonblocking)
{
	int ret = 0;
	u32 timeout = 10000;
	struct npu_vertex *vertex;
	struct npu_device *device;

	vertex = session->vctx.vertex;
	device = container_of(vertex, struct npu_device, vertex);

	if (nonblocking) {
		npu_userr("Nonblocking and no buffers to dequeue, will not wait\n", session, session->hids);
		ret = -EWOULDBLOCK;
		goto p_err;
	}

#if IS_ENABLED(CONFIG_NPU_USE_DTM_EMODE)
	timeout = 60000;
#endif

	if (wait_event_timeout(queue_list->done_wq, check_done_for_me(queue_list), msecs_to_jiffies(timeout)) == 0) {
		npu_userr("timeout executed! [%u secs], index = %d, fid = %d\n", session, session->hids,
								timeout, queue_list->index, queue_list->id);
		npu_util_dump_handle_nrespone(&device->system, "frame req timeout", 0, true);
	}

p_err:
	return ret;
}

int npu_queue_dqbuf(struct npu_session *session, struct npu_queue *queue, struct vs4l_container_bundle *cbundle, bool nonblocking, bool sync_fence)
{
	int ret = 0;
	struct npu_queue_list *inqueue;
	struct npu_queue_list *otqueue;

#if IS_ENABLED(CONFIG_NPU_PM_SLEEP_WAKEUP)
	npu_pm_wake_lock(session);
#endif

	inqueue = &queue->inqueue[cbundle->m[0].clist->index];
	otqueue = &queue->otqueue[cbundle->m[1].clist->index];

	if (!(test_bit(NPU_QUEUE_STATE_QUEUED, &inqueue->state)) ||
		!(test_bit(NPU_QUEUE_STATE_QUEUED, &otqueue->state))) {
		ret = -EPERM;
		npu_userr("invalid in dqbuf state(%lu)\n", session, session->hids, inqueue->state);
		goto p_err;
	}

	ret = npu_queue_wait_for_done(session, otqueue, nonblocking);
	if (ret) {
		if (ret != -EWOULDBLOCK)
			npu_uerr("npu_queue_wait_for_done is fail(%d)\n", session, session->hids, ret);
		return ret;
	}

	if (!test_bit(NPU_QUEUE_STATE_DONE, &inqueue->state)) {
		npu_userr("invalid in invb state(%lu)\n", session, session->hids, inqueue->state);
		ret = -EINPROGRESS;
		goto p_err;
	}

	if (!test_bit(NPU_QUEUE_STATE_DONE, &otqueue->state)) {
		npu_userr("invalid in otvb state(%lu)\n", session, session->hids, otqueue->state);
		ret = -EINPROGRESS;
		goto p_err;
	}

	clear_bit(NPU_QUEUE_STATE_DONE, &inqueue->state);
	clear_bit(NPU_QUEUE_STATE_DONE, &otqueue->state);

	ret = fill_vs4l_buffer(inqueue, cbundle->m[0].clist, false);
	if (ret) {
		npu_userr("fails to fill vs4l buffer for output\n", session, session->hids);
		goto p_err;
	}

	ret = fill_vs4l_buffer(otqueue, cbundle->m[1].clist, false);
	if (ret) {
		npu_userr("fails to fill vs4l buffer for output\n", session, session->hids);
		goto p_err;
	}

	npu_queue_buf_sync(inqueue, NPU_FRAME_DQBUF);
	npu_queue_buf_sync(otqueue, NPU_FRAME_DQBUF);

	ret = npu_session_deque(queue);
	if (ret) {
		npu_userr("fail(%d) in npu_session_deque\n", session, session->hids, ret);
		npu_session_dump(session);
		npu_sessionmgr_dump(session->cookie, true);
		goto p_err;
	}

	set_bit(NPU_QUEUE_STATE_DEQUEUED, &inqueue->state);
	set_bit(NPU_QUEUE_STATE_DEQUEUED, &otqueue->state);
	clear_bit(NPU_QUEUE_STATE_QUEUED, &inqueue->state);
	clear_bit(NPU_QUEUE_STATE_QUEUED, &otqueue->state);

	if (sync_fence) {
		ret = npu_queue_fence_signal(npu_queue_cast_sync_fence(otqueue), session);
		if (ret) {
			npu_userr("[FENCE] failed npu_queue_fence_signal(%d)\n", session, session->hids, ret);
			goto p_err;
		}
		npu_info("[FENCE] Success send to signal\n");
	}
p_err:
#if IS_ENABLED(CONFIG_NPU_PM_SLEEP_WAKEUP)
	npu_pm_wake_unlock(session);
#endif
	return ret;
}

void npu_queue_done(struct npu_queue *queue,
	struct npu_queue_list *inqueue,
	struct npu_queue_list *otqueue,
	unsigned long flags)
{
	inqueue->flags |= flags;
	otqueue->flags |= flags;

	set_bit(NPU_QUEUE_STATE_DONE, &inqueue->state);
	set_bit(NPU_QUEUE_STATE_DONE, &otqueue->state);
	clear_bit(NPU_QUEUE_STATE_QUEUED_CANCEL, &inqueue->state);
	clear_bit(NPU_QUEUE_STATE_QUEUED_CANCEL, &otqueue->state);
	wake_up(&otqueue->done_wq);
}

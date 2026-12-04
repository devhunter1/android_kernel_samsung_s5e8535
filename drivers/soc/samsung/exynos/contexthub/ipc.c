/*
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */

#include <linux/types.h>
#include <linux/kernel.h>

#include "ipc.h"
#include "ipc_pal.h"

static struct Queue *mTxQueue;
static struct Queue *mRxQueue;
static struct IpcPalApi *mIpcPalApi;
static uint8_t ipcRxBuf[IPC_MAX_SIZE];
static struct IpcHandle mIpcHandle[IPC_EVT_MAX];

static inline struct Queue *ipcGetRxQueue(void) {
	return mRxQueue;
}

static inline struct Queue *ipcGetTxQueue(void) {
	return mTxQueue;
}

static bool ipcIsEmpty (struct Queue *queue) {

	if (queue->eq == queue->dq)
		return true;

	return false;
}

static bool ipcIsFull (struct Queue *queue, uint32_t size){

	if (ipcIsEmpty(queue)) {
		if (size >= queue->max)
			return true;
		else
			return false;
	}

	if (queue->dq < queue->eq) {
		if (queue->dq + (queue->max - queue->eq) <= size)
			return true;
	} else {
		if (queue->dq - queue->eq <= size)
			return true;
	}

	return false;
}

int ipcEnqueue (struct Queue *queue, struct IpcPacket *header, const void *data, uint32_t size) {

	uint8_t *src, *dst;
	size_t len, idx;
	int i;

	if (ipcIsFull(queue, IPC_PACKET_SIZE(size)))
		return -3;

	// enqueue ipc header
	idx = queue->eq;

	if (queue->max - idx < IPC_HEADER_SIZE) {
		src = (uint8_t *)header;
		dst = queue->data + idx;
		len = queue->max - idx;
		mIpcPalApi->memcpyToio(dst, src, len);

		src = (uint8_t *)header + len;
		dst = queue->data;
		len = IPC_HEADER_SIZE - len;
		mIpcPalApi->memcpyToio(dst, src, len);
	} else {
		src = (uint8_t *)header;
		dst = queue->data + idx;
		len = IPC_HEADER_SIZE;
		mIpcPalApi->memcpyToio(dst, src, len);
	}

	// enqueue ipc data
	idx = (idx + IPC_HEADER_SIZE) % queue->max;

	if (queue->max - idx < size + IPC_PAD_SIZE(size)) {
		src = (uint8_t *)data;
		dst = queue->data + idx;
		len = queue->max - idx;
		mIpcPalApi->memcpyToio(dst, src, len);

		src = (uint8_t *)data + len;
		dst = queue->data;
		len = size - len;
		mIpcPalApi->memcpyToio(dst, src, len);
	} else {
		src = (uint8_t *)data;
		dst = queue->data + idx;
		len = size;
		mIpcPalApi->memcpyToio(dst, src, len);
	}

	// enqueue ipc padding
	idx = (idx + size) % queue->max;

	for (i = 0; i < IPC_PAD_SIZE(size); i++)
		queue->data[(idx + i) % queue->max] = 0;

	// update queue
	queue->eq = (queue->eq + IPC_PACKET_SIZE(size)) % queue->max;

	return 0;
}

static int ipcDequeue(struct Queue *queue, struct IpcPacket *buf) {
	uint8_t *src, *dst;
	size_t len, idx;

	if(ipcIsEmpty(queue))
		return -1;

	idx = queue->dq;

	if (queue->max - queue->dq < IPC_HEADER_SIZE) {
		src = queue->data + idx;
		dst = (uint8_t *)buf;
		len = queue->max - idx;
		mIpcPalApi->memcpyFromio(dst, src, len);

		src = queue->data;
		dst = (uint8_t *)buf + len;
		len = IPC_HEADER_SIZE - len;
		mIpcPalApi->memcpyFromio(dst, src, len);
	} else {
		src = queue->data + queue->dq;
		dst = (uint8_t *)buf;
		len = IPC_HEADER_SIZE;
		mIpcPalApi->memcpyFromio(dst, src, len);
	}

	idx = (queue->dq + IPC_HEADER_SIZE) % queue->max;

	if (queue->max - idx < buf->len) {
		src = queue->data + idx;
		dst = buf->data;
		len = queue->max - idx;
		mIpcPalApi->memcpyFromio(dst, src, len);

		src = queue->data;
		dst = buf->data + len;
		len = buf->len - len;
		mIpcPalApi->memcpyFromio(dst, src, len);
	} else {
		src = queue->data + idx;
		dst = buf->data;
		len = buf->len;
		mIpcPalApi->memcpyFromio(dst, src, len);
	}

	queue->dq = (queue->dq + IPC_PACKET_SIZE(buf->len)) % queue->max;

	return 0;
}

static struct IpcPacket *ipcGetPacket(struct Queue *queue) {

	struct IpcPacket *packet;
	int ret;

	packet = (struct IpcPacket *)ipcRxBuf;

	ret = ipcDequeue(queue, packet);

	if (ret)
		return NULL;

	return packet;
}

static void ipcProcessPacket(struct IpcPacket *packet) {
	struct IpcHandle *handle;
	uint32_t evt;

	if (packet->sync != IPC_SYNC) {
		ipcDump();
		return;
	}

	evt = packet->evt;
	if (evt >= IPC_EVT_MAX)
		return;

	handle = &mIpcHandle[evt];

	if (handle->callback)
		handle->callback(handle->cookie, packet->data, packet->len);
}

bool ipcOpen(void *data) {
	bool ret;

	mIpcPalApi = ipcGetPalApi();

	ret = mIpcPalApi->open(&mRxQueue, &mTxQueue, data);

	return ret;
}

void ipcClose(void) {
	mRxQueue = NULL;
	mTxQueue = NULL;
	if (mIpcPalApi != NULL)
		mIpcPalApi->close();
}

void ipcRegisterHandle(enum IPC_EVT evt, IpcCallback callback, void *cookie) {
	struct IpcHandle *handle;

	if (evt >= IPC_EVT_MAX)
		return;

	if (!callback)
		return;

	handle = &mIpcHandle[evt];
	handle->callback = callback;
	handle->cookie = cookie;
}

void ipcRxData(void) {

	struct Queue *rxQueue;
	struct IpcPacket *packet;

	rxQueue = ipcGetRxQueue();

	if (rxQueue == NULL)
		return;

	while ((packet = ipcGetPacket(rxQueue))) {
		ipcProcessPacket(packet);
	}
	//mIpcPalApi->ping(IPC_RX_DONE);
}

void ipcTxDone(void) {
	struct Queue *txQueue = ipcGetTxQueue();

	if (ipcIsEmpty(txQueue) == false)
		mIpcPalApi->ping(IPC_TX);
}

// event 전용 API
int ipcTxData(const void *txBuf, uint32_t txSize, enum IPC_EVT evt, bool urgent) {

	struct IpcPacket packet;
	struct Queue *txQueue = ipcGetTxQueue();
	int ret;

	if (txSize > IPC_MAX_PAYLOAD)
		return -1;


	if (txQueue == NULL)
		return -2;

	packet.sync = IPC_SYNC;
	packet.seq = 0;
	packet.evt = evt;
	packet.len = txSize;

	mIpcPalApi->lock();
	ret = ipcEnqueue(txQueue, &packet, txBuf, txSize);
	mIpcPalApi->unlock();

	if (ret)
		return ret;

	if (urgent)
		mIpcPalApi->ping(IPC_TX);

	return ret;
}

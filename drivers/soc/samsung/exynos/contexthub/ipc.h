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

#ifndef __IPC_H__
#define __IPC_H__

#include <linux/types.h>

#include "soc.h"

struct Queue {
	uint32_t eq;
	uint32_t dq;
	uint32_t max;
	uint8_t data[];
};

enum IPC_EVT {
	IPC_EVT_DATA = 0,
	IPC_EVT_UTC,
	IPC_EVT_CHRE,
	//reserved.
	IPC_EVT_MAX,
};

struct IpcPacket {
	uint16_t sync;
	uint16_t seq;
	uint32_t evt;
	uint32_t len;
	uint8_t data[];
};

typedef void (*IpcCallback)(void *cookie, void *buf, uint32_t len);

struct IpcHandle {
	IpcCallback callback;
	void *cookie;
};

#define IPC_HEADER_SIZE		sizeof(struct IpcPacket)
#define IPC_PAD_SIZE(len)	((4 - (len % 4)) % 4)

#define IPC_PACKET_SIZE(len)\
	(sizeof(struct IpcPacket) + (len) + IPC_PAD_SIZE(len))

#define IPC_SYNC			0x2210
#if IS_ENABLED(CONFIG_SHUB)
#define IPC_MAX_PAYLOAD		4096 // 1KB
#endif
#ifndef IPC_MAX_PAYLOAD
#define IPC_MAX_PAYLOAD		(5 * 1024) /* 5KB */
#endif

#define IPC_MAX_SIZE		IPC_PACKET_SIZE(IPC_MAX_PAYLOAD)

unsigned int ipcGetRxMax(void);
bool ipcOpen(void *data);
void ipcClose(void);
void ipcRegisterHandle(enum IPC_EVT evt, IpcCallback callback, void *cookie);
void ipcRxData(void);
void ipcTxDone(void);
int ipcTxData(const void *txBuf, uint32_t txSize, enum IPC_EVT, bool urgent);
int ipcEnqueue (struct Queue *queue, struct IpcPacket *header, const void *data, uint32_t size);

#endif

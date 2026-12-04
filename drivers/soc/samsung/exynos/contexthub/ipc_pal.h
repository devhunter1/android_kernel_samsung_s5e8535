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

#ifndef _IPC_PAL_H_
#define _IPC_PAL_H_

#include "ipc.h"

enum ipcPing {
	IPC_INIT,
	IPC_TX,
	IPC_RX_DONE,
};

struct IpcPalApi {
	uint32_t ipcId;

	bool (*open)(struct Queue **rxQueue,
				 struct Queue **txQueue,
				 void *data);

	void (*close)(void);

	void (*ping)(enum ipcPing ping);

	//kernel use memcpytoio
	void (*memcpyToio)(void *dst, void *src, size_t len);
	void (*memcpyFromio)(void *dst, void *src, size_t len);

	// lock/unlock for enqueue safe
	void (*lock)(void);
	void (*unlock)(void);
	void (*errorHandle)(struct IpcPacket *packet);
};

struct IpcPalApi *ipcGetPalApi(void);

enum ipcDebug {
	TX_FULL,
	TX_CRASH,
};
void ipcDebug(enum ipcDebug id);
void ipcDump(void);

#endif

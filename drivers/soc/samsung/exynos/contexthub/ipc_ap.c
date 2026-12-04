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

#include <linux/spinlock.h>

#include "ipc_pal.h"
#include "ipc.h"
#include "chub.h"
#include "mailbox.h"
#include "mailbox_chub.h"
#include "log.h"

static spinlock_t ipc_lock;
static struct nanohub_ipc_data *ipc_data = NULL;
static struct Queue *mTxQueue = NULL;
static struct Queue *mRxQueue = NULL;

static bool ipcApOpen(struct Queue **rxQueue, struct Queue **txQueue, void *data)
{
	ipc_data = data;
	struct chub_iomem *iomem = &ipc_data->iomem;
	void __iomem *sram = iomem->sram;
	void __iomem *mailbox = iomem->mailbox;
	struct chub_bootargs *map = (struct chub_bootargs *)(sram + BOOTARGS_OFFSET);

	if (map->ipc_version != 2)
		return false;

	// check rx, tx offset is in sram area
	if (map->ipc_ap_rx_offset < iomem->sram_size &&
		map->ipc_ap_tx_offset < iomem->sram_size)
	{
		*rxQueue = (struct Queue *)(sram + map->ipc_ap_rx_offset);
		*txQueue = (struct Queue *)(sram + map->ipc_ap_tx_offset);
		mRxQueue = (struct Queue *)(sram + map->ipc_ap_rx_offset);
		mTxQueue = (struct Queue *)(sram + map->ipc_ap_tx_offset);

		nanohub_info("ipcApOpen rx_offset 0x%X tx_offset 0x%X\n", map->ipc_ap_rx_offset, map->ipc_ap_tx_offset);
	} else {
		nanohub_err("ipcApOpen wrong offset rx 0x%X tx 0x%X\n", map->ipc_ap_rx_offset, map->ipc_ap_tx_offset);
		return false;
	}

	mailboxChubOpen(mailbox);

	spin_lock_init(&ipc_lock);

	return true;
}

static void ipcApClose(void)
{
	return;
}

static void ipcApPing(enum ipcPing ping)
{
	switch(ping) {
		case IPC_INIT:
			mailboxSetInterrupt(MAILBOX_CHUB, (1 << IPC_INT_INIT));
			break;
		case IPC_TX:
			nanohub_debug("mailboxSetInterrupt IPC_INT_A2C_DATA\n");
			mailboxSetInterrupt(MAILBOX_CHUB, (1 << IPC_INT_A2C_DATA));
			break;
		case IPC_RX_DONE:
			mailboxSetInterrupt(MAILBOX_CHUB, (1 << IPC_INT_C2A_DATA));
			break;
	}
}

static void ipcApMemcpy_toio(void *dst, void *src, size_t len)
{
	memcpy_toio(dst, src, len);
}

static void ipcApMemcpy_fromio(void *dst, void *src, size_t len)
{
	memcpy_fromio(dst, src, len);
}

static void ipcApLock(void)
{
	spin_lock(&ipc_lock);
}

static void ipcApUnlock(void)
{
	spin_unlock(&ipc_lock);
}

static struct IpcPalApi ipcApApi = {
	.open = ipcApOpen,
	.close = ipcApClose,
	.ping = ipcApPing,
	.memcpyToio = ipcApMemcpy_toio,
	.memcpyFromio = ipcApMemcpy_fromio,
	.lock = ipcApLock,
	.unlock = ipcApUnlock,
};

struct IpcPalApi *ipcGetPalApi(void)
{
	return &ipcApApi;
}

static void ipcApReset(void)
{
	if (ipc_data) {
		atomic_or(1 << RESET_C2A_IPC_ERROR, &ipc_data->debug.reason);
		schedule_work(&ipc_data->debug.debug_work);
	}
}

static void debugApIpcTxFull(void)
{
	int ret = 0, try_cnt = 0;
	void *buf;
	struct IpcPalApi *mIpcPalApi = ipcGetPalApi();

	buf = kmalloc(IPC_MAX_PAYLOAD, GFP_KERNEL);
	if (!buf) {
		nanohub_err("%s: alloc buf failed\n", __func__);
		return;
	}
	memset(buf, 0xFF, IPC_MAX_PAYLOAD);

	do {
		ret = ipcTxData(buf, IPC_MAX_PAYLOAD, IPC_EVT_UTC, false);
	} while (ret == 0 && (try_cnt++) < 20);

	mIpcPalApi->ping(IPC_TX);

	nanohub_info("%s: ret = %d, try_cnt = %d\n", __func__, ret, try_cnt);

	kfree(buf);
}

static void debugApIpcTxCrash(void)
{
	int ret;
	uint32_t data = 0xFF;
	uint32_t data_len = (uint32_t)(sizeof(data));
	struct IpcPacket packet;
	struct Queue *txQueue = mTxQueue;
	struct IpcPalApi *mIpcPalApi = ipcGetPalApi();

	if (txQueue == NULL) {
		nanohub_err("%s: txQueue is NULL\n", __func__);
		return;
	}

	packet.sync = (IPC_SYNC + 1); //change sync value to simulate crash
	packet.seq = 0;
	packet.evt = IPC_EVT_UTC;
	packet.len = data_len;

	mIpcPalApi->lock();
	ret = ipcEnqueue(txQueue, &packet, &data, data_len);
	mIpcPalApi->unlock();
	if (ret) {
		nanohub_err("%s: ipcEnqueue failed, ret = %d\n", __func__, ret);
		return;
	}

	mIpcPalApi->ping(IPC_TX);
}

void ipcDebug(enum ipcDebug id)
{
	switch(id) {
		case TX_FULL:
			debugApIpcTxFull();
			break;
		case TX_CRASH:
			debugApIpcTxCrash();
			break;
		default:
			return;
	}
}
void ipcDump(void)
{
	nanohub_info("%s\n", __func__);
	if (mTxQueue && mRxQueue) {
		nanohub_info("%s: TxQueue: eq = %u, qd = %u, max =%u\n",
					__func__, mTxQueue->eq, mTxQueue->dq, mTxQueue->max);
		nanohub_info("%s: RxQueue: eq = %u, qd = %u, max =%u\n",
					__func__, mRxQueue->eq, mRxQueue->dq, mRxQueue->max);
	}

	ipcApReset();
}
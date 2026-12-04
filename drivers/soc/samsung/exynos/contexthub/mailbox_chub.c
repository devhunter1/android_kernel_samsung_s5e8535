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

#include "mailbox.h"
#include "mailbox_chub.h"
#include "ipc.h"
#include "main.h"
#include "log.h"
#include "chub.h"

static void contexthub_direct(void *data, uint32_t msg) {

	struct nanohub_ipc_data *ipc_data = data;
	struct chub_direct_message *dm = (struct chub_direct_message *)&msg;

	switch (dm->evt) {
		case IPC_DIRECT_RESET_HARDFUALT:
			atomic_or(1 << RESET_CHUB_HARDFAULT, &ipc_data->debug.reason);
			schedule_work(&ipc_data->debug.debug_work);
			break;
		case IPC_DIRECT_RESET_ASSERT:
			atomic_or(1 << RESET_CHUB_ASSERT_FAIL, &ipc_data->debug.reason);
			schedule_work(&ipc_data->debug.debug_work);
			break;
		case IPC_DIRECT_MULTI_OS:
			nanohub_info("direct MULTI_OS: %d\n", dm->data);
			contexthub_set_os_num(dm->data);
			atomic_or(1 << RESET_MULTI_OS, &ipc_data->debug.reason);
			schedule_work(&ipc_data->debug.debug_work);
			break;
		case IPC_DIRECT_IPC_ERROR:
			atomic_or(1 << RESET_A2C_IPC_ERROR, &ipc_data->debug.reason);
			schedule_work(&ipc_data->debug.debug_work);
			break;
		case IPC_DIRECT_DEBUG:
			nanohub_info("Debug: handle case %d \n", dm->data);
			break;
	}

}

static void mailbox_handle(unsigned int intNum, void *data) {
	uint32_t sr;
	struct nanohub_ipc_data *ipc_data = data;

	switch (intNum) {
		case IPC_INT_INIT:
			nanohub_debug("IPC_INT_INIT\n");
			break;

		case IPC_INT_C2A_DATA:
			nanohub_debug("IPC_INT_C2A_DATA\n");
			ipcRxData();
			break;

		case IPC_INT_A2C_DATA:
			nanohub_debug("IPC_INT_A2C_DATA\n");
			//ipcTxDone();
			break;

		case IPC_INT_C2A_WAKE_CLR:
			nanohub_debug("IPC_INT_C2A_WAKE_CLR\n");
			//atomic_set(&ipc_data->data.irq1_gpio, 1);
			break;

		case IPC_INT_C2A_WAKE:
			nanohub_debug("IPC_INT_C2A_WAKE\n");
			//atomic_set(&ipc_data->data.irq1_gpio, 0);
#ifdef CONFIG_SENSOR_DRV
			nanohub_handle_irq1(&ipc_data->data);
#endif
			log_notify_thread(ipc_data);
			break;

		case IPC_INT_DIRECT:
			nanohub_debug("IPC_INT_DIRECT\n");
			sr = mailboxGetSharedReg(MAILBOX_CHUB, SR_C2A_DIRECT);
			contexthub_direct(data, sr);
			break;

		case IPC_INT_LOG:
			nanohub_debug("IPC_INT_LOG\n");
			log_notify_thread(ipc_data);
			break;

		case IPC_INT_ALIVE:
			atomic_set(&ipc_data->chub_alive.flag, 1);
			wake_up_interruptible_sync(&ipc_data->chub_alive.wq);
			nanohub_debug("IPC_INT_ALIVE\n");
			break;
	}
}


irqreturn_t mailbox_irq_handler(int irq, void *data) {
	u16 intStat;
	u32 i;

	intStat = mailboxGetIntStat(MAILBOX_CHUB);
	nanohub_debug("mailbox_irq_handler intStat %u\n", intStat);
	mailboxClearInterrupt(MAILBOX_CHUB, intStat);

	for (i = 0; i < MAILBOX_INT_MAX; i++) {
		if (intStat & (1 << i))
			mailbox_handle(i, data);
	}

	return IRQ_HANDLED;
}

void mailboxChubOpen(void *base) {
	mailboxOpen(MAILBOX_CHUB, (uint64_t)base, true);
}

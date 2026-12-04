// SPDX-License-Identifier: GPL-2.0-only
/* dcpu_proc.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 * Authors:
 *	Sung Yun Kim <ksy0584.kim@samsung.com>
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */
#include <linux/interrupt.h>

#include "dcpu_drv.h"
#include "dcpu_dbg.h"
#include "dcpu_proc.h"
#include "dcpu_interface.h"

/*******************************************************
 ********************* Functions ***********************
 *******************************************************/
int dcpu_msg_proc(struct dcpu_device *dcpu)
{
	u32 irq_status;

	irq_status = SAFE_CAL_MSG(dcpu, set_irq);
	dcpu_dbg("%s, irq:0x%08x\n", __func__, irq_status);

	if (irq_status & (1 << (u32)MSG_AP2DCPU_BOOT_DONE)) {
		dcpu_info("dcpu_irq_msg_proc: BOOT_DONE\n");
		complete(&dcpu->boot_complete);
	}

	if (irq_status & (1 << (u32)MSG_AP2DCPU_START_ACK)) {
		complete(&dcpu->start_complete);
		dcpu_info("dcpu_irq_msg_proc: START_ACK\n");
	}

	if (irq_status & (1 << (u32)MSG_AP2DCPU_STOP_ACK)) {
		complete(&dcpu->stop_complete);
		dcpu_info("dcpu_irq_msg_proc: STOP_ACK\n");
	}

	if (irq_status & (1 << (u32)MSG_AP2DCPU_ERR)) {
		dcpu_info("dcpu_irq_msg_proc: ERR\n");
		queue_work(system_highpri_wq, &dcpu->reset_work);
	}

	SAFE_CAL_MSG(dcpu, clear_irq);

	return 0;
}

int dcpu_power_on_proc(struct dcpu_device *dcpu)
{
	int ret = 0;

	dcpu_dbg("%s call\n", __func__);

	mutex_lock(&dcpu->dcpu_lock);

	if (dcpu->state != DCPU_STATE_OFF) {
		dcpu_info("dcpu is already on\n");
	} else {
		SAFE_CAL_PWR(dcpu, init, dcpu->dev);
		SAFE_CAL_INFO(dcpu, fw_download, dcpu->dev);
		SAFE_CAL_MSG(dcpu, clear_irq);
		enable_irq(dcpu->irqs.mbox_dcpu2ap);

		// if (!wait_for_completion_timeout(&dcpu->boot_complete,
		// 				msecs_to_jiffies(1000))) {
		// 	dcpu_err("timeout waiting for boot complete\n");
		// 	disable_irq(dcpu->irqs.mbox_dcpu2ap);
		// 	dcpu->state = DCPU_STATE_OFF;
		// 	ret = -ETIMEDOUT;
		// 	return ret;
		// }

		dcpu->state = DCPU_STATE_ON;
		dcpu_info("DCPU Power on\n");
	}

	mutex_unlock(&dcpu->dcpu_lock);
	return ret;
}

int dcpu_power_off_proc(struct dcpu_device *dcpu)
{
	int ret = 0;

	mutex_lock(&dcpu->dcpu_lock);

	if (dcpu->state == DCPU_STATE_OFF) {
		dcpu_info("%s, state is wrong(%d)\n", __func__, dcpu->state);
		ret = -EINVAL;
	} else {
		disable_irq(dcpu->irqs.mbox_dcpu2ap);

		SAFE_CAL_MSG(dcpu, clear_irq);

		dcpu->state = DCPU_STATE_OFF;
		SAFE_CAL_PWR(dcpu, release, dcpu->dev);
		dcpu_info("DCPU power off\n");

	}

	mutex_unlock(&dcpu->dcpu_lock);
	return ret;
}

int dcpu_start_proc(struct dcpu_device *dcpu)
{
	int ret = 0;

	mutex_lock(&dcpu->dcpu_lock);

	if (dcpu->state == DCPU_STATE_OFF) {
		dcpu_err("dcpu is not turned on\n");
		ret = -EINVAL;
	} else if (dcpu->state == DCPU_STATE_START) {
		dcpu_warn("dcpu is already running\n");
	} else {
		/* send start request */
		reinit_completion(&dcpu->start_complete);
		SAFE_CAL_MSG(dcpu, send, MSG_AP2DCPU_START);
		// if (!wait_for_completion_timeout(&dcpu->start_complete,
		// 			msecs_to_jiffies(1000))) {
		// 	dcpu_err("timeout waiting for start complete\n");
		// 	ret = -ETIMEDOUT;
		// 	return ret;
		// }
		dcpu->state = DCPU_STATE_START;
	}

	mutex_unlock(&dcpu->dcpu_lock);
	return ret;
}

int dcpu_stop_proc(struct dcpu_device *dcpu)
{
	mutex_lock(&dcpu->dcpu_lock);
	if (dcpu->state != DCPU_STATE_START) {
		dcpu_warn("dcpu is not running\n");
	} else {
		/* wait for STOP ACK */
		reinit_completion(&dcpu->stop_complete);
		SAFE_CAL_MSG(dcpu, send, MSG_AP2DCPU_STOP);
		// if (!wait_for_completion_timeout(&dcpu->stop_complete,
		// 	msecs_to_jiffies(1000))) {
		// 	dcpu_err("timeout waiting for stop complete..\n");
		// }
		dcpu->state = DCPU_STATE_STOP;
	}

	mutex_unlock(&dcpu->dcpu_lock);
	return 0;
}

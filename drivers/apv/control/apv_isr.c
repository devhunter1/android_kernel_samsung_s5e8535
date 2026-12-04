// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/control/apv_isr.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_isr.h"
#include "apv_task_sched.h"

#include "hal/apv_regs_api.h"
#include "helper/apv_perf_measure.h"
#include "helper/apv_watcher.h"

void apv_isr_probe(apv_isr *isr, apv_butler *b, apv_scheduler *s, void __iomem *rb,
	apv_platdata *p, apv_debugfs *d, apv_pm *pm)
{
	apv_debug_enter();

	apv_object_probe(&isr->parent, p, d, pm);

	isr->butler = b;
	isr->scheduler = s;

	isr->regs_base = rb;

	apv_debug_leave();
}

void apv_isr_remove(apv_isr *isr)
{
	apv_debug_enter();

	apv_object_remove(&isr->parent);

	apv_debug_leave();
}

void apv_isr_init(apv_isr *isr)
{
	apv_debug_enter();

	apv_debug_leave();
}

void apv_isr_deinit(apv_isr *isr)
{
	apv_debug_enter();

	apv_debug_leave();
}

irqreturn_t apv_top_half_irq(int irq, void *priv)
{
	apv_isr *isr = (apv_isr *)priv;
	unsigned int r2h_command;

	r2h_command = apv_regs_get_int_reason(isr->regs_base);

	APV_TRACE_DEV("top R2H_CMD: %d\n", r2h_command);

	if (*g_perf_measure) {
		if (r2h_command == APV_R2H_CMD_RET_FRAME_DONE)
			apv_perf_measure_off();
	}

	apv_debug(2, "top half irq is called\n");

	return IRQ_WAKE_THREAD;
}

/* Bottom half */
irqreturn_t apv_irq(int irq, void *priv)
{
	apv_isr *isr = (apv_isr *)priv;

	apv_butler *butler = isr->butler;
	apv_scheduler *scheduler = isr->scheduler;
	apv_task *task = NULL;
	apv_task_sched *task_sched;
	unsigned int r2h_command, inst_id;
	int ret;

	apv_debug_enter();

	apv_debug(2, "bottom half irq is called\n");

	task = apv_butler_dequeue_task_i(butler);
	task_sched = (apv_task_sched *)task;
	if (task == NULL) {
		apv_err("There's something wrong. No task from butler.\n");
		apv_debug_leave();
		return IRQ_WAKE_THREAD;
	}

	apv_watcher_stop_tick(&(task->api->meerkat));
	apv_watcher_start_tick(&(task->api->idle_checker));

	r2h_command = apv_regs_get_int_reason(isr->regs_base);
	inst_id = apv_get_ret_instance_id(isr->regs_base);
	apv_debug(1, "[c:%d] RISC2HOST_COMMAND %d (inst_id: %d)\n",
			task->task_id, r2h_command, inst_id);
	APV_TRACE_DEV("[c:%d] R2H_CMD: %d (inst_id:%d)\n",
			task->task_id, r2h_command, inst_id);

	ret = task->complete_task(task);

	if (ret == APV_TASK_DONE_CONTINUE) {
		apv_debug(2, "APV_TASK_DONE_CONTINUE\n");

		task_sched->add_task(task, true);
	} else if (ret == APV_TASK_DONE_STOP) {
		apv_debug(2, "APV_TASK_DONE_STOP\n");

		apv_scheduler_schedule_i(scheduler);
	} else if (ret == APV_TASK_DONE_SUSPEND) {
		apv_info("APV_TASK_DONE_SUSPEND\n");

		apv_scheduler_no_schedule_i(scheduler);
	} else {
		apv_err("task->complete_task returned a wrong value (%d).\n", ret);
	}

	apv_debug_leave();

	return IRQ_HANDLED;
}

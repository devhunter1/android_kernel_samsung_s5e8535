/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/control/apv_task_dec_frame.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_TASK_DEC_FRAME_H
#define __APV_TASK_DEC_FRAME_H __FILE__

#include "apv_task_streaming.h"

#include "hal/apv_regs_data.h"

typedef struct apv_task_dec_frame {
	apv_task_streaming parent;

	apv_com_regs *com_regs;
	apv_dec_regs *dec_regs;
} apv_task_dec_frame;

int apv_task_dec_frame_init(apv_task_dec_frame *task, int id, apv_scheduler *s, apv_api *a,
	apv_task_priority p, apv_task_type t);
int apv_task_dec_frame_deinit(apv_task_dec_frame *task);

int apv_task_dec_frame_set_data(apv_task_dec_frame *task, apv_com_regs *com, apv_dec_regs *dec);

int apv_task_dec_frame_trigger(apv_task *task);
apv_task_done_type apv_task_dec_frame_complete(apv_task *task);

#endif /* __APV_TASK_DEC_FRAME_H */

// SPDX-License-Identifier: GPL-2.0-only
/* dcpu_proc.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#pragma once

/********************************************************
 ****************** Function Declarator *****************
 ********************************************************/
int dcpu_msg_proc(struct dcpu_device *dcpu);
int dcpu_power_on_proc(struct dcpu_device *dcpu);
int dcpu_power_off_proc(struct dcpu_device *dcpu);
int dcpu_start_proc(struct dcpu_device *dcpu);
int dcpu_stop_proc(struct dcpu_device *dcpu);

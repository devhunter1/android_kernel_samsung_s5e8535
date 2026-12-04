// SPDX-License-Identifier: GPL-2.0-only
/* cal_common.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#pragma once

#include "cal_pwr.h"
#include "cal_mailbox.h"
#include "cal_mem.h"
#include "cal_mcu.h"
#include "cal_regs.h"

/*******************************************************
 ********************** Structures *********************
 *******************************************************/

/*******************************************************
 ***************** Function Declarator *****************
 *******************************************************/
void dcpu_write_io(int id, u32 offset, u32 val);
void dcpu_write_io_mask(int id, u32 offset, u32 val, u32 mask);
u32 dcpu_read_io(int id, u32 offset);

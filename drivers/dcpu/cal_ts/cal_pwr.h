// SPDX-License-Identifier: GPL-2.0-only
/* cal_pwr.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#pragma once

/*******************************************************
 *********************** Defines ***********************
 *******************************************************/
#define PMU_CORE_STATUS_MASK (0x1)
#define PMU_CORE_DCPU_STATUS 0x1944

#define DCPU_CTRL               0x418

#define PWR_REG_DCPU_ON         0x1
#define PWR_REG_QCH_EN_DCPU_TOP 0x2

/*******************************************************
 ***************** Function Declarator *****************
 *******************************************************/
struct cal_pwr *get_cal_pwr(void);

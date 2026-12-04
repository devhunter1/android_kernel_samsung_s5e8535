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

#ifndef __BAAW_H__
#define __BAAW_H__

#define BAAW_INIT_DONE     (1 << 31)
#define BAAW_EN_AW         (1 << 1)
#define BAAW_EN_AR         (1 << 0)
#define BAAW_EN_ARW        (BAAW_EN_AW | BAAW_EN_AR)
#define BAAW_ADDR_SHIFT    12

#endif

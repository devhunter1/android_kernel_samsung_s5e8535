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

#ifndef __BARAC_V2_H__
#define __BARAC_V2_H__

/* BARAC SFR */
#define BA2_WINDOW_STATUS                (0x0)
#define BA2_WINDOW_CTRL                  (0x4)
#define BA2_WINDOW_END_ADDR              (0x8)
#define BA2_WINDOW_REMAP_ADDR            (0xC)

#define BARAC2_AW_WIN_EN     (1 << 31)
#define BARAC2_AR_WIN_EN     (1 << 30)
#define BARAC2_ARW_WIN_EN    (BARAC2_AW_WIN_EN | BARAC2_AR_WIN_EN)

#endif

// SPDX-License-Identifier: GPL-2.0-only
/* dcpu_memlog.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

struct memlogs {
	struct memlog *dcpu;
	struct memlog_obj *sram_file;
	struct memlog_obj *sram;
	struct memlog_obj *printf_file;
	struct memlog_obj *printf;
};

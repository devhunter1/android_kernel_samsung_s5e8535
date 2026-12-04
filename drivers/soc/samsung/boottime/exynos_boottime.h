// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Exynos Booting Time support
 */

#ifndef EXYNOS_BOOTTIME_H
#define EXYNOS_BOOTTIME_H

#define BOOTTIME_MAGIC		(0xB001)

struct boottime_data {
	unsigned int magic;
	unsigned long long bl_sec;
	unsigned long long bl_usec;
	unsigned long long boot_complete_sec;
	unsigned long long boot_complete_usec;
} __attribute__((packed));

#endif

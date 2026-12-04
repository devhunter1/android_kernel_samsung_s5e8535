/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/helper/apv_memlog.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_MEMLOG_H
#define __APV_MEMLOG_H __FILE__

#include <linux/platform_device.h>
#include <linux/resource.h>

#include "apv_debugfs.h"

#define APV_MEMLOG_SIZE		(512*1024)
#define APV_MEMLOG_SFR_SIZE	(4*1024)

typedef struct apv_memlog {
	apv_debugfs *debugfs;
	struct platform_device *pdev;

#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
	struct memlog *desc;
	struct memlog_obj *log_obj;
	struct memlog_obj *sfr_obj;
	char log_obj_name[9];
	char sfr_obj_name[9];
#endif

	unsigned int log_enable;
	unsigned int sfr_enable;
} apv_memlog;

void apv_memlog_probe(apv_memlog *memlog, apv_debugfs *debugfs,
	struct platform_device *pdev, struct resource *mem, unsigned int size, unsigned int sfr_size);
void apv_memlog_remove(apv_memlog *memlog);

#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
#else
#define memlog_register(...)		do {} while (0)
#define memlog_alloc_file(...)		do {} while (0)
#define memlog_alloc_printf(...)	do {} while (0)
#define memlog_alloc_dump(...)		do {} while (0)
#define memlog_write_printf(...)	do {} while (0)
#define memlog_do_dump(...)		do {} while (0)
#endif

#endif /* __APV_MEMLOG_H */

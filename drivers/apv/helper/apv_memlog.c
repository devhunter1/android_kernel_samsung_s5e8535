// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/helper/apv_memlog.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_memlog.h"

apv_memlog *g_memlog;

#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
static int apv_memlog_file_completed(struct memlog_obj *obj, u32 flags)
{
	/* NOP */
	return 0;
}

static int apv_memlog_status_notify(struct memlog_obj *obj, u32 flags)
{
	/* NOP */
	return 0;
}

static int apv_memlog_level_notify(struct memlog_obj *obj, u32 flags)
{
	/* NOP */
	return 0;
}

static int apv_memlog_enable_notify(struct memlog_obj *obj, u32 flags)
{
	/* NOP */
	return 0;
}

static const struct memlog_ops apv_memlog_ops = {
	.file_ops_completed = apv_memlog_file_completed,
	.log_status_notify = apv_memlog_status_notify,
	.log_level_notify = apv_memlog_level_notify,
	.log_enable_notify = apv_memlog_enable_notify,
};

void apv_memlog_probe(apv_memlog *memlog, apv_debugfs *dfs,
	struct platform_device *pdev, struct resource *mem, unsigned int size, unsigned int sfr_size)
{
	struct memlog *desc;
	struct memlog_obj *log_obj;
	struct memlog_obj *sfr_obj;
	/* dump 0xF000~0xFFF8 */
	int offset = 0xF000;
	int ret;
	unsigned int memlog_size = size;
	unsigned int memlog_sfr_size = sfr_size;

	g_memlog = memlog;

	memlog->debugfs = dfs;
	memlog->pdev = pdev;

	memlog->log_enable = 0;
	memlog->sfr_enable = 0;

	if (memlog_size == 0)
		memlog_size = APV_MEMLOG_SIZE;

	if (memlog_sfr_size == 0)
		memlog_sfr_size = APV_MEMLOG_SFR_SIZE;

	snprintf(memlog->log_obj_name, sizeof(memlog->log_obj_name), "log-mem");
	snprintf(memlog->sfr_obj_name, sizeof(memlog->sfr_obj_name), "sfr-dmp");

	desc = memlog_get_desc("APV");
	if (!desc) {
		ret = memlog_register("APV", &pdev->dev, &desc);
		if (ret) {
			dev_err(&pdev->dev, "failed to register memlog\n");
			return;
		}
	}

	memlog->desc = desc;
	desc->ops = apv_memlog_ops;

	log_obj = memlog_get_obj_by_name(desc, memlog->log_obj_name);
	if (!log_obj) {
		log_obj = memlog_alloc_printf(desc, (memlog_size - memlog_sfr_size),
				NULL, memlog->log_obj_name, 0);
		if (!log_obj) {
			dev_err(&pdev->dev, "failed to alloc memlog memory for log\n");
			return;
		}
	}
	memlog->log_obj = log_obj;
	memlog->log_enable = 1;

	sfr_obj = memlog_get_obj_by_name(desc, memlog->sfr_obj_name);
	if (!sfr_obj) {
		sfr_obj = memlog_alloc_dump(desc, memlog_sfr_size, mem->start + offset,
				true, NULL, memlog->sfr_obj_name);
		if (!sfr_obj) {
			dev_err(&pdev->dev, "failed to alloc memlog memory for sfr_dump\n");
			return;
		}
	}
	memlog->sfr_obj = sfr_obj;
	memlog->sfr_enable = 1;
}

void apv_memlog_remove(apv_memlog *memlog)
{
	memlog->log_enable = 0;
	memlog->sfr_enable = 0;
}
#else
void apv_memlog_probe(apv_memlog *memlog, apv_debugfs *dfs,
	struct platform_device *pdev, struct resource *mem, unsigned int size, unsigned int sfr_size)
{
}

void apv_memlog_remove(apv_memlog *memlog)
{
}
#endif

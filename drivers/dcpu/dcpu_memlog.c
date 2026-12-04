// SPDX-License-Identifier: GPL-2.0-only
/* dcpu_memlog.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 * Authors:
 *	Sung Yun Kim <ksy0584.kim@samsung.com>
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */
#include <linux/of.h>

#include "dcpu_drv.h"
#include "dcpu_dbg.h"
#include "dcpu_memlog.h"
#include "dcpu_interface.h"

/*******************************************************
 ******************* Global variable *******************
 *******************************************************/
struct memlogs memlog;

/*******************************************************
 ******************* Static Functions ******************
 *******************************************************/
static int dcpu_memlog_acquire(struct dcpu_device *dcpu)
{
	int ret = 0;
	struct device_node *np;
	struct platform_device *pdev;
	int memlog_enable;

	pdev = to_platform_device(dcpu->dev);

	NULL_CHECK(dcpu);

	np = dcpu->dev->of_node;
	if (of_property_read_u32(np, "dcpu-memlog", &memlog_enable))
		return 0;


	ret = memlog_register("DCPU", dcpu->dev, &memlog.dcpu);
	if (!memlog.dcpu) {
		dcpu_err("memlog dcpu registration fail ret:%d\n", ret);
		return -1;
	}

	return ret;
}

static int dcpu_memlog_alloc_printfile(void)
{
	memlog.printf_file = memlog_alloc_file(
		memlog.dcpu, "log-fil", SZ_256K, SZ_256K, 1000, 3);
	if (memlog.printf_file) {
		//memlog_obj_set_sysfs_mode(memlog.printf_file, true);
		memlog.printf =
			memlog_alloc_printf(memlog.dcpu, SZ_256K,
					    memlog.printf_file,
					    "log-mem", 0);
	}

	return 0;
}

/*******************************************************
 ********************** Functions **********************
 *******************************************************/
int dcpu_memlog_init(struct dcpu_device *dcpu)
{
	int ret = 0;

	ret = dcpu_memlog_acquire(dcpu);

	dcpu_memlog_alloc_printfile();
	dcpu_info("%s: memlog printf %s\n", __func__, memlog.printf ? "pass" : "fail");

	SAFE_CAL_SRAM(dcpu, alloc_sramfile, memlog.dcpu, memlog.sram_file, memlog.sram);

	return ret;
}

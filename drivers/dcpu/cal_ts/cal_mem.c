// SPDX-License-Identifier: GPL-2.0-only
/* cal_mem.c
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
#include <linux/mm.h>
#include <linux/of.h>
#include <linux/io.h>

#include "dcpu_interface.h"
#include "cal_common.h"

/*******************************************************
 ******************* Global variable *******************
 *******************************************************/
static struct dcpu_sram_memory cal_sram;

/*******************************************************
 *********************** Defines ***********************
 *******************************************************/
#define dcpu_sysreg_read(offset) dcpu_read_io(DCPU_REG_SYS, offset)
#define dcpu_sysreg_write(offset, val) dcpu_write_io(DCPU_REG_SYS, offset, val)
#define dcpu_sysreg_write_mask(offset, val, mask)							   \
	dcpu_write_io_mask(DCPU_REG_SYS, offset, val, mask)

/*******************************************************
 ******************* Static Functions ******************
 *******************************************************/
static int cal_sram_check_valid(size_t size, int offset)
{
	if (cal_sram.io_base == NULL) {
		dcpu_err("unable to access SRAM as ioremap failed\n");
		return -1;
	}

	if (offset < 0) {
		dcpu_err("invalid parameter negative offset 0x%x\n", offset);
		return -1;
	}

	if (offset + size > cal_sram.size) {
		dcpu_err("unable to get sram by 0x%x + 0x%lx > 0x%lx\n", offset,
			size, cal_sram.size);
		return -1;
	}

	return 0;
}

/*******************************************************
 ********************* Functions ***********************
 *******************************************************/
int cal_sram_alloc_sramfile(struct memlog *dcpu, struct memlog_obj *sram_file, struct memlog_obj *sram)
{
	sram_file =
		memlog_alloc_file(dcpu, "srm-fil",
				cal_sram.size, cal_sram.size, 1000, 3);
	if (sram_file) {
		sram = memlog_alloc_dump(
			dcpu, cal_sram.size, cal_sram.base,
			false, sram_file, "srm-dmp");
	}
	dcpu_info("%s: sram %s\n", __func__, sram ? "pass" : "fail");

	return 0;
}

int cal_sysreg_memclk_enable(bool en)
{
	u32 val = en ? ~0 : 0;

	dcpu_sysreg_write_mask(DCPU_MEMCLK, val, EN_MASK);

	return 0;
}

int cal_sysreg_drcg_enable(bool en)
{
	u32 val = en ? ~0 : 0;

	dcpu_sysreg_write_mask(BUS_COMPONENT_DRCG_EN, val,
						BUS_COMPONENT_DRCG_MASK);

	dcpu_dbg("%s, val:0x%08x\n", __func__,
				dcpu_sysreg_read(BUS_COMPONENT_DRCG_EN));

	return 0;
}

int cal_sysreg_sram_config(bool en)
{
	u32 val = en ? ~0 : 0;

	dcpu_sysreg_write_mask(SRAM_CON_CODE, val, RET_BYPASS_EN_MASK);
	dcpu_sysreg_write_mask(SRAM_CON_DATA0, val, RET_BYPASS_EN_MASK);
	dcpu_sysreg_write_mask(SRAM_CON_DATA1, val, RET_BYPASS_EN_MASK);
	dcpu_sysreg_write_mask(SRAM_CON_DATA2, val, RET_BYPASS_EN_MASK);

	return 0;
}

int cal_sram_acquire(struct device *dev)
{
	struct resource *res;
	struct platform_device *pdev;
	struct device_node *np;

	pdev = to_platform_device(dev);

	np = dev->of_node;

	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "sram");
	if (IS_ERR_OR_NULL(res)) {
		dcpu_err("Failed to get code sram\n");
		return -EINVAL;
	}

	/* unable to ioremap via devm_ioremap as ContextHub already initialized the SRAM */
	cal_sram.io_base = devm_ioremap(dev, res->start, resource_size(res));
	if (IS_ERR(cal_sram.io_base)) {
		dcpu_err("Failed to ioremap of sram\n");
		return -EINVAL;
	}

	cal_sram.base = res->start;
	cal_sram.size = resource_size(res);

	dcpu_info(
		"sram: start(0x%x), size(%lld KB 0x%llx), io_base:%p\n",
		(u32)res->start, resource_size(res) / 1024, resource_size(res),
		cal_sram.io_base);

	return 0;
}

int cal_sram_read(void *buffer, size_t size, int offset)
{
	void __iomem *sram;

	if (buffer == NULL) {
		dcpu_err("invalid parameter 0x%p 0x%x\n", buffer, offset);
		return -1;
	}

	if (cal_sram_check_valid(size, offset) < 0)
		return -1;

	sram = cal_sram.io_base + offset;
	memcpy_fromio(buffer, sram, size);

	return size;
}

u8 cal_sram_logbuf_read(int logbuf, int offset)
{
	void __iomem *sram;

	if (cal_sram_check_valid(4, offset) < 0)
		return -1;

	sram = cal_sram.io_base + logbuf + offset;
	return readb(sram);
}

int cal_sram_write(void *buffer, size_t size, int offset)
{
	void __iomem *sram;

	if (buffer == NULL) {
		dcpu_err("invalid parameter 0x%p 0x%x\n", buffer, offset);
		return -1;
	}

	if (cal_sram_check_valid(size, offset) < 0)
		return -1;

	sram = cal_sram.io_base + offset;
	memcpy_toio(sram, buffer, size);

	return size;
}

int cal_sram_get_info_base(void)
{
	return DCPU_INFO_BASE;
}

static struct cal_mem cal_sram_ops = {
	.acquire = cal_sram_acquire,
	.read = cal_sram_read,
	.write = cal_sram_write,
	.get_info_base = cal_sram_get_info_base,
	.alloc_sramfile = cal_sram_alloc_sramfile,
};

struct cal_mem *get_cal_sram(void)
{
	return &cal_sram_ops;
}

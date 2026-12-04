// SPDX-License-Identifier: GPL-2.0-only
/* cal_common.c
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
#include <linux/io.h>

#include "cal_regs.h"
#include "dcpu_interface.h"
#include "cal_common.h"

/*******************************************************
 ******************* Global variable *******************
 *******************************************************/
void __iomem *dcpu_regs[DCPU_REG_MAX];

/*******************************************************
 *********************** Defines ***********************
 *******************************************************/
#define dcpu_wdt_read(offset) dcpu_read_io(DCPU_REG_WDT, offset)
#define dcpu_wdt_write(offset, val) dcpu_write_io(DCPU_REG_WDT, offset, val)
#define dcpu_wdt_write_mask(offset, val, mask)								  \
	dcpu_write_io_mask(DCPU_REG_WDT, offset, val, mask)

#define dcpu_ioremap_regs(REG, name)											  \
	do {																   \
		dcpu_regs[REG] = get_iomem_byname(pdev, name);				 \
		ERR_OR_NULL_CHECK_MSG(dcpu_regs[REG],						  \
					"driver failed to get %s\n", name);	  \
		dcpu_dbg("driver mapped %s to %p\n", name, dcpu_regs[REG]);	\
	} while (0)

#define dcpu_unmap_regs(REG)													\
	do {																   \
		if (!IS_ERR_OR_NULL(dcpu_regs[REG]))						   \
			iounmap(dcpu_regs[REG]);							   \
	} while (0)

/*******************************************************
 ******************* Static Functions ******************
 *******************************************************/
static void __iomem *get_iomem_byname(struct platform_device *pdev,
						const char *name)
{
	struct resource *res;
	void __iomem *ret;

	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, name);
	if (IS_ERR_OR_NULL(res))
		return NULL;

	ret = ioremap(res->start, resource_size(res));
	if (IS_ERR_OR_NULL(ret))
		return ERR_PTR(-ENOMEM);

	return ret;
}

static inline void dcpu_print_hex_dump(void __iomem *regs, const void *buf,
							size_t len)
{
#define PREFIX_LEN 40
#define ROW_LEN 32
	char prefix_buf[PREFIX_LEN];
	unsigned long p;
	size_t i, row;

	for (i = 0; i < len; i += ROW_LEN) {
		p = buf - regs + i;

		if (len - i < ROW_LEN)
			row = len - i;
		else
			row = ROW_LEN;

		snprintf(prefix_buf, sizeof(prefix_buf), "[%08lX] ", p);
		print_hex_dump(KERN_NOTICE, prefix_buf, DUMP_PREFIX_NONE, 32, 4,
						buf + i, row, false);
	}
}

static int cal_wdt_clear_irq(void)
{
	dcpu_wdt_write(REG_WDT_WTCLRINT, 0x1);
	return 0;
}

static int cal_wdt_stop(void)
{
	dcpu_wdt_write_mask(REG_WDT_WTCON, 0,
					WDTCHDOG_TIMER_MASK | INTERRUPT_GENERATION_MASK);
	return 0;
}

/*******************************************************
 ********************** Functions **********************
 *******************************************************/
int cal_dump_regs(void)
{
	return 0;
}

void dcpu_write_io(int id, u32 offset, u32 val)
{
	writel(val, dcpu_regs[id] + offset);
}

void dcpu_write_io_mask(int id, u32 offset, u32 val, u32 mask)
{
	u32 reg_val = readl(dcpu_regs[id] + offset);

	reg_val = (val & mask) | (reg_val & (~mask));
	writel(reg_val, dcpu_regs[id] + offset);
}

u32 dcpu_read_io(int id, u32 offset)
{
	return readl(dcpu_regs[id] + offset);
}

int cal_regs_init(struct device *dev)
{
	struct platform_device *pdev;

	if (!dev->of_node) {
		dcpu_err("driver doesn't support non-dt\n");
		return -ENODEV;
	}
	pdev = to_platform_device(dev);
	dcpu_ioremap_regs(DCPU_REG_MCU, "dcpu");
	dcpu_ioremap_regs(DCPU_REG_SYS, "sysreg_dcpu");
	dcpu_ioremap_regs(DCPU_MBOX_AP, "mbox_ap2dcpu");
	dcpu_ioremap_regs(DCPU_MBOX_APM, "mbox_apm2dcpu");
	dcpu_ioremap_regs(DCPU_MBOX_CHUB, "mbox_chub2dcpu");

	return 0;
}

int cal_regs_deinit(void)
{
	int id;

	for (id = 0; id < DCPU_REG_MAX; id++)
		dcpu_unmap_regs(id);

	return 0;
}

int cal_wdt_handle(void)
{
	cal_wdt_stop();
	cal_wdt_clear_irq();
	return 0;
}

int cal_check_ops(struct dcpu_ops *ops)
{
	return ops->common && ops->msg && ops->sram && ops->dbg && ops->info;
}

static struct cal_common cal_common_ops = {
	.regs_init	= cal_regs_init,
	.regs_deinit = cal_regs_deinit,
	.wdt_handle = cal_wdt_handle,
	.check_ops = cal_check_ops,
	.dump_regs = cal_dump_regs,
};

struct cal_common *get_cal_common(void)
{
	return &cal_common_ops;
}

struct dcpu_ops *cal_mapping(void)
{
	static struct dcpu_ops dcpu_component;

	dcpu_component.common = get_cal_common();
	dcpu_component.pwr = get_cal_pwr();
	dcpu_component.msg = get_cal_mbox();
	dcpu_component.sram = get_cal_sram();
	dcpu_component.dbg = get_cal_mcu_dbg();
	dcpu_component.info = get_cal_mcu_info();

	return &dcpu_component;
}

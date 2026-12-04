// SPDX-License-Identifier: GPL-2.0-only
/* cal_pwr.c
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
#include <linux/delay.h>
#include <linux/pm_runtime.h>

#include "dcpu_interface.h"
#include "cal_common.h"

/*******************************************************
 ******************* Global variable *******************
 *******************************************************/
extern void __iomem *dcpu_regs[DCPU_REG_MAX];

/*******************************************************
 *********************** Defines ***********************
 *******************************************************/

/*******************************************************
 ******************* Static Functions ******************
 *******************************************************/

/*******************************************************
 ********************** Functions **********************
 *******************************************************/
int cal_pwr_acquire(struct device *dev)
{
	int ret = 0;

	pm_runtime_enable(dev);

	return ret;
}

int cal_pwr_init(struct device *dev)
{
	int ret = 0;

	pm_runtime_get_sync(dev);
	dcpu_write_io(DCPU_REG_SYS, DCPU_CTRL, PWR_REG_DCPU_ON | PWR_REG_QCH_EN_DCPU_TOP);

	return ret;
}

int cal_pwr_release(struct device *dev)
{
	int ret = 0;

	pm_runtime_put_sync(dev);
	return ret;
}

static struct cal_pwr cal_pwr_ops = {
	.init = cal_pwr_init,
	.release = cal_pwr_release,
	.acquire = cal_pwr_acquire,
};

struct cal_pwr *get_cal_pwr(void)
{
	return &cal_pwr_ops;
}

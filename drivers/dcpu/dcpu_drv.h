// SPDX-License-Identifier: GPL-2.0-only
/* dcpu_drv.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#pragma once

#include <linux/types.h>
#include <linux/cdev.h>
#include <linux/io.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/platform_device.h>
#include <linux/workqueue.h>

#if IS_ENABLED(CONFIG_EXYNOS_PM_QOS)
#include <soc/samsung/exynos_pm_qos.h>
#endif

#include "dcpu_dbg.h"

/*******************************************************
 *********************** Defines ***********************
 *******************************************************/
#define DCPU_QOS_NM 400000
#define DCPU_QOS_SUD 100000

#define DCPU_MCU_MAGIC "DCPU MCU SW"

#define NULL_CHECK(val)														\
	ERR_OR_NULL_CHECK_MSG(val, "%s %d invalid argument\n", __func__,	   \
				__LINE__)

#define ERR_OR_NULL_CHECK_MSG(val, fmt, ...)								   \
	do {																   \
		if (IS_ERR_OR_NULL(val)) {									 \
			pr_err(dcpu_fmt("%s %d " fmt), __func__, __LINE__,	  \
					##__VA_ARGS__);								 \
			return -EINVAL;										\
		}															  \
	} while (0)

#define ERR_CHECK(val)														 \
	ERR_CHECK_MSG(val, "%s %d invalid parameter\n", __func__, __LINE__)

#define ERR_CHECK_MSG(val, fmt, ...)										   \
	do {																   \
		if (val < 0) {												 \
			pr_err(dcpu_fmt("%s %d " fmt), __func__, __LINE__,	  \
					##__VA_ARGS__);								 \
			return -EINVAL;										\
		}															  \
	} while (0)

/*******************************************************
 ************************ Enums ************************
 *******************************************************/
enum dcpu_state {
	DCPU_STATE_ON,
	DCPU_STATE_OFF,
	DCPU_STATE_START,
	DCPU_STATE_STOP,
	DCPU_STATE_MAX,
};

enum dcpu_mbox_msg_ap2dcpu {
	/* AP->DCPU */
	MSG_AP2DCPU_START = 0,
	MSG_AP2DCPU_STOP,
	MSG_AP2DCPU_FROMAP_MAX,

	/* DCPU->AP */
	MSG_AP2DCPU_BOOT_DONE = 16,
	MSG_AP2DCPU_START_ACK,
	MSG_AP2DCPU_STOP_ACK,
	MSG_AP2DCPU_ERR,
	MSG_AP2DCPU_FROMDCPU_MAX,
};

/*******************************************************
 ********************** Structures *********************
 *******************************************************/
struct dcpu_irqs {
	u32 mbox_dcpu2ap;
	u32 wdt_dcpu;
};

struct dcpu_chardev_info {
	struct cdev cdev;
	dev_t devid;
	struct class *class;
	struct device *csdev;
};

struct dcpu_device {
	struct platform_device *pdev;
	struct device *dev;
	struct dcpu_chardev_info chardev;

	enum dcpu_state state;
	struct mutex dcpu_lock;

	struct dcpu_irqs irqs;
	struct dcpu_ops *cal_ops;

	struct work_struct reset_work;

	struct completion boot_complete;
	struct completion start_complete;
	struct completion stop_complete;
};

struct dcpu_ioctl_desc {
	unsigned int cmd;
	unsigned int flags;
	int (*func)(struct dcpu_device *dev, void __user *argp, uint8_t *buf, uint32_t size);
};

/*******************************************************
 ***************** Function Declarator *****************
 *******************************************************/
int dcpu_dev_init(struct dcpu_device *dcpu);
int dcpu_dbg_init(struct dcpu_device *dcpu);
int dcpu_memlog_init(struct dcpu_device *dcpu);
struct dcpu_device *dcpu_get_drvdata(void);

/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/apv_dev.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_DEV_H
#define __APV_DEV_H __FILE__

#include <linux/ioport.h>
#include <linux/io.h>
#include <media/v4l2-device.h>

#include "interface/apv_host.h"
#include "control/apv_butler.h"
#include "control/apv_isr.h"
#include "control/apv_scheduler.h"
#include "hal/apv_api.h"
#include "hal/apv_platdata.h"
#include "helper/apv_debugfs.h"
#include "helper/apv_memlog.h"

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
#include <soc/samsung/exynos/exynos-s2mpu.h>
#endif

#if IS_ENABLED(CONFIG_EXYNOS_ITMON) || IS_ENABLED(CONFIG_EXYNOS_ITMON_V2)
#include <soc/samsung/exynos/exynos-itmon.h>
#endif

typedef struct apv_dev {
	struct device *device;

	/*
	 * lock for video_device
	 * used in apv_open()/apv_release()
	 * and vb2_ops.wait_finish()/wait_prepare()
	 */
	struct mutex dev_mutex;

	struct resource *apv_mem;
	struct resource *apv_drm_mem;

	void __iomem *regs_base;
	void __iomem *drm_regs_base;

	void __iomem *sysmmu_base;

	int irq;

	struct v4l2_device v4l2_dev;

	struct video_device *vfd_dec;
	struct video_device *vfd_enc;

	apv_platdata *pdata;

	apv_butler butler;
	apv_scheduler scheduler;
	apv_mem_manager mem_manager;
	apv_api api;
	apv_host host;
	apv_isr isr;

	apv_debugfs debugfs;
	apv_qos_manager qos_manager;

	apv_memlog memlog;

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
	struct s2mpu_notifier_block apv_s2mpu_nb;
#endif
#if IS_ENABLED(CONFIG_EXYNOS_ITMON) || IS_ENABLED(CONFIG_EXYNOS_ITMON_V2)
	struct notifier_block itmon_nb;
#endif
	int itmon_notified;
	int check_shutdown;
} apv_dev;

int apv_dev_probe(apv_dev *dev, struct platform_device *pdev, const struct v4l2_file_operations *op);
void apv_dev_remove(apv_dev *dev);

int apv_dev_init(apv_dev *dev);
void apv_dev_deinit(apv_dev *dev);

int apv_dev_suspend(apv_dev *dev);
int apv_dev_resume(apv_dev *dev);

#endif /* __APV_DEV_H */

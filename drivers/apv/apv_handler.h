/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/apv_handler.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_HANDLER_H
#define __APV_HANDLER_H __FILE__

#include <linux/device.h>
#include <linux/notifier.h>
#include <linux/iommu.h>
#include <linux/seq_file.h>
#include <linux/samsung/samsung-iommu.h>

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
#include <soc/samsung/exynos/exynos-s2mpu.h>
#endif

void apv_handler_print_apv_info(unsigned long arg, struct seq_file *s);

void apv_handler_meerkat(unsigned long arg, const char *fmt);
void apv_handler_idle_checker(unsigned long arg, const char *fmt);
void apv_handler_pm_error(unsigned long arg, const char *fmt);

int apv_handler_sysmmu_fault(struct iommu_domain *domain, struct device *device,
	unsigned long iova, int data, void *param);
int apv_handler_itmon_error(struct notifier_block *nb, unsigned long action, void *nb_data);
int apv_handler_s2mpu_fault(struct s2mpu_notifier_block *nb_block,
	struct s2mpu_notifier_info *nb_info);

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
int apv_handler_s2mpu_fault(struct s2mpu_notifier_block *nb_block,
	struct s2mpu_notifier_info *nb_info);
#endif
#endif /* __APV_HANDLER_H */

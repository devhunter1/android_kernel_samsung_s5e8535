/* SPDX-License-Identifier: GPL-2.0
 *
 * Samsung specific header for samsung iommu fault handler
 *
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
 */

#ifndef __SAMSUNG_IOMMU_H
#define __SAMSUNG_IOMMU_H

#include <linux/iommu.h>

int samsung_iommu_register_fault_handler(struct device *dev, iommu_fault_handler_t handler,
					 void *data);
int samsung_iommu_unregister_fault_handler(struct device *dev);

#endif

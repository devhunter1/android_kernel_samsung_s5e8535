/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung EXYNOS CAMERA PostProcessing VPS driver
 *
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef CAMERAPP_VPS_STM_H_
#define CAMERAPP_VPS_STM_H_

#include <linux/types.h>
#include <linux/stm.h>

#include "pablo-vps.h"
#include "pablo-hw-api-common.h"
#include "pablo-vps-debug.h"

enum vps_stm_enabled {
	VPS_STM_DISABLED = 0,
	VPS_STM_ENABLED,
};

struct vps_stm {
	struct stm_source_data data;
	struct vps_dev *vps;
	atomic_t enabled;
	atomic_t probed;
};

struct vps_stm_ops {
	int (*stm_probe)(struct vps_dev *vps);
	int (*stm_enable_capture)(struct vps_dev *vps);
	int (*stm_disable_capture)(struct vps_dev *vps);
	int (*stm_release)(struct vps_dev *vps);
};

struct vps_stm_ops *vps_stm_get_ops(void);

#endif /* CAMERAPP_VPS_STM_H_ */

/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef PABLO_SUBDEV_API_H

#include "is-device-ischain.h"
#include "pablo-subdev-mcsc-api.h"

int pablo_update_dvfs_for_zoom(struct is_device_ischain *device, struct is_frame *frame,
			       struct pablo_crop_region *region);
int pablo_update_dvfs_for_rnr(struct is_device_ischain *device, bool next_rnr);
int pablo_update_dvfs_for_dvnr(struct is_device_ischain *device, bool next_dvnr);
#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
struct pablo_kunit_subdev_api_ops {
	bool (*is_crop_zoom)(struct is_crop *input, struct is_crop *incrop, struct is_crop *output);
	int (*update_dvfs_for_zoom)(struct is_device_ischain *device, struct is_frame *frame,
				    struct pablo_crop_region *region);
	int (*update_dvfs_for_rnr)(struct is_device_ischain *device, bool next_rnr);
	int (*update_dvfs_for_dvnr)(struct is_device_ischain *device, bool next_dvnr);
};

struct pablo_kunit_subdev_api_ops *pablo_kunit_get_subdev_api_ops(void);
#endif

#endif

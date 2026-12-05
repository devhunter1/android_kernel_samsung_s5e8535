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

#ifndef PABLO_SUBDEV_MCSC_API_H

#include "is-device-ischain.h"

struct pablo_crop_region {
	struct is_crop input;
	struct is_crop incrop;
	struct is_crop crop_base;
	struct is_crop crop_src;
	struct is_crop output;
};

int pablo_calc_mcsc_incrop_region(struct is_device_ischain *device, struct is_frame *frame,
				  struct camera2_node *node, struct is_crop input,
				  struct is_crop *incrop, u32 ratio_divider, u32 zoom_ratio,
				  int shift_x, int shift_y, u32 crop_type);
u32 pablo_find_mcsc_node_with_max_height(struct is_frame *frame);
int pablo_get_mcsc_crop_region(struct is_device_ischain *device, struct is_frame *frame,
			       int node_id, struct pablo_crop_region *crop_region);
int pablo_get_mcsc_crop_region_with_ratio(struct is_device_ischain *device, struct is_frame *frame,
					  u32 node_id, u32 ratio_divider, u32 zoom_ratio,
					  int shift_x, int shift_y, u32 crop_type,
					  struct pablo_crop_region *crop_region);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
struct pablo_kunit_subdev_mcsc_api_ops {
	bool (*is_mcsc_slot)(u32 vid);
	void (*calc_mcsc_crop_region_with_size)(struct is_crop *input, struct is_crop *incrop,
						struct is_crop *output, struct is_crop *crop_base,
						struct is_crop *crop_src);
	void (*calc_mcsc_crop_region_with_ratio)(struct is_crop *input, struct is_crop *incrop,
						 struct is_crop *output, struct is_crop *crop_base,
						 struct is_crop *crop_src, u32 ratio_divider,
						 u32 zoom_ratio);
};

struct pablo_kunit_subdev_mcsc_api_ops *pablo_kunit_get_subdev_mcsc_api_ops(void);
#endif
#endif

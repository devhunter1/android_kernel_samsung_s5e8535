/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung EXYNOS CAMERA PostProcessing VPS driver
 *
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef VPS_COMMON_CONFIG_H
#define VPS_COMMON_CONFIG_H

#include <linux/types.h>
#include "pablo-mem.h"

#define MAILBOX_MSG_MAX_NUM	20
#define VPS_MAX_CTX		7

#define VPS_MAX_PLANES		1
#define VPS_MAX_BUFS		VB2_MAX_FRAME
#define VPS_META_PLANE		0

/*
 * struct vps_size_limit - vps variant size information
 *
 * @min_w: minimum pixel width size
 * @min_h: minimum pixel height size
 * @max_w: maximum pixel width size
 * @max_h: maximum pixel height size
 */
struct vps_size_limit {
	u16 min_w;
	u16 min_h;
	u16 max_w;
	u16 max_h;
};

struct vps_variant {
	struct vps_size_limit	limit_input;
	struct vps_size_limit	limit_output;
	u32	version;
};

#endif /* VPS_COMMON_CONFIG_H */

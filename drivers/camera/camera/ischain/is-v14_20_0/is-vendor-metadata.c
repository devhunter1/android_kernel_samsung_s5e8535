// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 * Pablo v14.20 specific functions
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "is-vendor.h"

void is_vendor_override_meta(struct is_framemgr *framemgr, struct is_frame *frame)
{
}

bool check_ae_priority_mode_state(struct is_frame *frame)
{
	return frame->shot->ctl.aa.aePriorityMode == AE_PRIORITY_MODE_OFF ? false : true;
}

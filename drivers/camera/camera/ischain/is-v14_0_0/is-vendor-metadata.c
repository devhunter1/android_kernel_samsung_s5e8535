// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 * Pablo v14.0 specific functions
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "is-vendor.h"

#define SHOT_REQUEST_DELAY 1

void is_vendor_override_meta(struct is_framemgr *framemgr, struct is_frame *frame)
{
	int req_cnt = 0;
	struct is_frame *prev;

	list_for_each_entry_reverse(prev, &framemgr->queued_list[FS_REQUEST], list) {
		if (++req_cnt > SHOT_REQUEST_DELAY)
			break;

		prev->shot->ctl.aa.awbLock = frame->shot->ctl.aa.awbLock;
		prev->shot->ctl.aa.awbMode = frame->shot->ctl.aa.awbMode;
		memcpy(prev->shot->ctl.aa.awbRegions, frame->shot->ctl.aa.awbRegions,
			sizeof(frame->shot->ctl.aa.awbRegions));
		prev->shot->ctl.aa.vendor_awbValue = frame->shot->ctl.aa.vendor_awbValue;
		prev->shot->ctl.aa.vendor_colorTempKelvin = frame->shot->ctl.aa.vendor_colorTempKelvin;
		prev->shot->ctl.color.mode = frame->shot->ctl.color.mode;
		memcpy(prev->shot->ctl.color.transform, frame->shot->ctl.color.transform,
			sizeof(frame->shot->ctl.color.transform));
		memcpy(prev->shot->ctl.color.gains, frame->shot->ctl.color.gains,
			sizeof(frame->shot->ctl.color.gains));
		prev->shot->ctl.color.aberrationCorrectionMode = frame->shot->ctl.color.aberrationCorrectionMode;
		prev->shot->ctl.color.temperature = frame->shot->ctl.color.temperature;
		prev->shot->ctl.color.tint = frame->shot->ctl.color.tint;
	}
}

bool check_ae_priority_mode_state(struct is_frame *frame)
{
	return false;
}


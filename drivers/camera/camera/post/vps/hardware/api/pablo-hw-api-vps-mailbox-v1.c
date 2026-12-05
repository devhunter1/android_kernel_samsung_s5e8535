// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung EXYNOS CAMERA PostProcessing vps driver
 *
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-hw-api-vps.h"
#include "pablo-hw-api-vps-mailbox-v1.h"
#include "pablo-mailbox.h"

u32 vps_mbox_get_h2v_intr_normal(void *sfr)
{
	struct mailbox_sfr *sfr_r = sfr;

	return (u32)sfr_r->h2v_intr[MAILBOX_H2VCTRL_NORMAL];
}
KUNIT_EXPORT_SYMBOL(vps_mbox_get_h2v_intr_normal);

void vps_mbox_gen_h2v_intr_normal(void *sfr)
{
	struct mailbox_sfr *sfr_r = sfr;

	sfr_r->h2v_intr[MAILBOX_H2VCTRL_NORMAL] = 0xFFFFFFFF;
}
KUNIT_EXPORT_SYMBOL(vps_mbox_gen_h2v_intr_normal);

void vps_mbox_clear_v2h_intr_response(void *sfr)
{
	struct mailbox_sfr *sfr_r = sfr;

	sfr_r->v2h_intr[MAILBOX_V2HCTRL_RESPONSE] = 0;
}
KUNIT_EXPORT_SYMBOL(vps_mbox_clear_v2h_intr_response);

void vps_mbox_clear_v2h_intr_report(void *sfr)
{
	struct mailbox_sfr *sfr_r = sfr;

	sfr_r->v2h_intr[MAILBOX_V2HCTRL_REPORT] = 0;
}
KUNIT_EXPORT_SYMBOL(vps_mbox_clear_v2h_intr_report);

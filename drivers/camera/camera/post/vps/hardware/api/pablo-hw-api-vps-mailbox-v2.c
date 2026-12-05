// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung EXYNOS CAMERA PostProcessing vps driver
 *
 * Copyright (C) 2026 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-vps-debug.h"
#include "pablo-hw-api-vps.h"
#include "pablo-hw-api-vps-mailbox-v2.h"

u32 vps_mbox_get_h2v_intr_normal(void *sfr)
{
	struct mailbox_sfr *sfr_r = sfr;

	return (u32)sfr_r->grp[HOST_AND_VCPU_0].r_dir[INT_TO_VCPU].sr;
}
KUNIT_EXPORT_SYMBOL(vps_mbox_get_h2v_intr_normal);

void vps_mbox_gen_h2v_intr_normal(void *sfr)
{
	struct mailbox_sfr *sfr_r = sfr;

	sfr_r->grp[HOST_AND_VCPU_0].r_dir[INT_TO_VCPU].gr = 0x0000FFFF;
}
KUNIT_EXPORT_SYMBOL(vps_mbox_gen_h2v_intr_normal);

void vps_mbox_clear_v2h_intr_response(void *sfr)
{
	struct mailbox_sfr *sfr_r = sfr;
	struct intr_ctrl_regs *intr_ctrl;
	u32 val;

	intr_ctrl = &sfr_r->grp[HOST_AND_VCPU_0].r_dir[INT_TO_HOST];
	val = intr_ctrl->msr;
	intr_ctrl->cr = val;
}
KUNIT_EXPORT_SYMBOL(vps_mbox_clear_v2h_intr_response);

void vps_mbox_clear_v2h_intr_report(void *sfr)
{
	struct mailbox_sfr *sfr_r = sfr;
	struct intr_ctrl_regs *intr_ctrl;
	u32 val;

	intr_ctrl = &sfr_r->grp[VCPU_TO_HOST_REPORT].r_dir[INT_TO_HOST];
	val = intr_ctrl->msr;
	intr_ctrl->cr = val;
}
KUNIT_EXPORT_SYMBOL(vps_mbox_clear_v2h_intr_report);

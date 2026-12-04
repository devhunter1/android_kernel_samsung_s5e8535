/*
 * drivers/media/platform/exynos/mfc/mfc_core_hw_reg_api_votf.c
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "mfc_core_hw_reg_api_votf.h"

void mfc_core_set_gdc_votf(struct mfc_core *core, struct mfc_ctx *ctx)
{
	unsigned int mfc_votf_base = (core->core_pdata->mfc_votf_base >> 16) & 0xFFFF;

	mfc_core_debug(2, "[vOTF] set GDC-MFC %s\n",
			(ctx->gdc_votf == MFC_GDC_OTF) ? "OTF" : "vOTF");

	/* vOTF enable */
	VOTF_WRITEL(0x1, 0x000C);
	VOTF_WRITEL(0x1, 0x0010);
	VOTF_WRITEL(mfc_votf_base, 0x0014);
	VOTF_WRITEL(0x1, 0x0028);
	VOTF_WRITEL(0x1, 0x0024);

	/* TRS0 setting */
	VOTF_WRITEL(0x3, 0x0304);
	VOTF_WRITEL(0x1, 0x0308);
	VOTF_WRITEL(0x2, 0x0314);
	VOTF_WRITEL(0x2, 0x0318);
	VOTF_WRITEL((ctx->crop_height + 31) / 32, 0x031C);
	VOTF_WRITEL(0x1, 0x0300);

	/* TRS1 setting */
	VOTF_WRITEL(0x3, 0x0304 + 0x2C);
	VOTF_WRITEL(0x1, 0x0308 + 0x2C);
	VOTF_WRITEL(0x2, 0x0314 + 0x2C);
	VOTF_WRITEL(0x2, 0x0318 + 0x2C);
	VOTF_WRITEL((ctx->crop_height + 31) / 32, 0x031C + 0x2C);
	VOTF_WRITEL(0x1, 0x0300 + 0x2C);
}

void mfc_core_set_dpu_votf(struct mfc_core *core, struct mfc_ctx *ctx)
{
	unsigned int mfc_votf_base = (core->core_pdata->mfc_votf_base >> 16) & 0xFFFF;
	unsigned int i;
	unsigned int trs_start, trs_end;

	mfc_core_debug(2, "[vOTF] set DPU-MFC vOTF\n");

	/* vOTF enable */
	VOTF_WRITEL(0x1, 0x000C);
	VOTF_WRITEL(0x1, 0x0010);
	VOTF_WRITEL(mfc_votf_base, 0x0014);
	VOTF_WRITEL(0x1, 0x0028);
	VOTF_WRITEL(0x1, 0x0024);

	/* TRS2(buf_idx 0 ~ 7), TRS3(buf_idx 8 ~ 15) setting */
	trs_start = 2;
	trs_end = 4;
	for (i = trs_start; i < trs_end; i++) {
		VOTF_WRITEL(0x1, 0x0300 + (i * 0x2c));
		VOTF_WRITEL(0x3, 0x0304 + (i * 0x2c));
		VOTF_WRITEL(0xFF, 0x0308 + (i * 0x2c));
		VOTF_WRITEL(0x0, 0x0310 + (i * 0x2c));
		VOTF_WRITEL(0x1, 0x0314 + (i * 0x2c));
		VOTF_WRITEL(0x1, 0x0318 + (i * 0x2c));
		VOTF_WRITEL((ctx->crop_height + 31 / 32), 0x031C + (i * 0x2c));
	}
}

void mfc_core_clear_votf(struct mfc_core *core)
{
	mfc_core_debug(2, "[vOTF] clear vOTF\n");

	/* vOTF disable, Do not clear 0x0010 */
	VOTF_WRITEL(0x0, 0x000C);
}

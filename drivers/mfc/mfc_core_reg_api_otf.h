/*
 * drivers/media/platform/exynos/mfc/mfc_core_reg_api_otf.h
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __MFC_CORE_REG_API_OTF_H
#define __MFC_CORE_REG_API_OTF_H __FILE__

#include "base/mfc_regs.h"

#include "base/mfc_utils.h"

static inline void mfc_core_set_enc_src_votf(struct mfc_core *core, int onoff)
{
	unsigned int reg = 0;

	reg = MFC_CORE_READL(MFC_REG_E_PARAM_CHANGE);
	reg &= ~(0x3 << 18);
	reg |= (onoff << 18);
	MFC_CORE_WRITEL(reg, MFC_REG_E_PARAM_CHANGE);
}

static inline void mfc_core_clear_enc_src_votf(struct mfc_core *core)
{
	unsigned int reg = 0;

	reg = MFC_CORE_READL(MFC_REG_E_PARAM_CHANGE);
	reg &= ~(0x3 << 18);
	MFC_CORE_WRITEL(reg, MFC_REG_E_PARAM_CHANGE);
}

void mfc_core_otf_set_frame_addr(struct mfc_core *core, struct mfc_ctx *ctx,
		int num_planes, int last_frame);
void mfc_core_otf_set_stream_size(struct mfc_core *core, struct mfc_ctx *ctx,
		unsigned int size);
void mfc_core_otf_set_votf_index(struct mfc_core *core, struct mfc_ctx *ctx,
		int index);
void mfc_core_otf_set_hwfc_index(struct mfc_core *core, struct mfc_ctx *ctx,
		int index);


#endif /* __MFC_CORE_REG_API_OTF_H */

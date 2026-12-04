/*
 * drivers/media/platform/exynos/mfc/mfc_core_reg_api_av1.h
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __MFC_CORE_REG_API_AV1_H
#define __MFC_CORE_REG_API_AV1_H __FILE__

#include "base/mfc_regs.h"

#include "base/mfc_utils.h"

/* version */
#define mfc_core_get_fimv_info()		((MFC_CORE_READL(MFC_REG_FW_VERSION)		\
						>> MFC_REG_FW_VER_INFO_SHFT)		\
						& MFC_REG_FW_VER_INFO_MASK)
/* for AV1 Film Grain */
#define mfc_core_get_sei_avail_film_grain()		((MFC_CORE_READL(MFC_REG_D_SEI_AVAIL)	\
						>> MFC_REG_D_SEI_AVAIL_FILM_GRAIN_SHIFT)	\
						& MFC_REG_D_SEI_AVAIL_FILM_GRAIN_MASK)
#define mfc_core_get_disp_res_change_av1()	((MFC_CORE_READL(MFC_REG_D_AV1_INFO)	\
						>> MFC_REG_D_AV1_INFO_DISP_RES_SHIFT)	\
						& MFC_REG_D_AV1_INFO_DISP_RES_MASK)
#define mfc_core_get_showable_frame()		((MFC_CORE_READL(MFC_REG_D_AV1_INFO)		\
						>> MFC_REG_D_AV1_INFO_SHOWABLE_FRAME_SHIFT)	\
						& MFC_REG_D_AV1_INFO_SHOWABLE_FRAME_MASK)
#define mfc_core_get_multiple_show_frame()	((MFC_CORE_READL(MFC_REG_D_AV1_INFO)		\
						>> MFC_REG_D_AV1_INFO_MULTIPLE_SHOW_SHIFT)	\
						& MFC_REG_D_AV1_INFO_MULTIPLE_SHOW_MASK)
#define mfc_core_get_av1_filmgrain_present() ((MFC_CORE_READL(MFC_REG_D_AV1_INFO)		\
						>> MFC_REG_D_AV1_INFO_FILMGRAIN_PRESENT_SHIFT)	\
						& MFC_REG_D_AV1_INFO_FILMGRAIN_PRESENT_MASK)
void mfc_core_print_film_grain_info(struct mfc_core *core, struct mfc_ctx *ctx,
		struct av1_film_grain_meta *sei_meta);
void mfc_core_get_film_grain_info(struct mfc_core *core, struct mfc_ctx *ctx,
		struct av1_film_grain_meta *sei_meta);
void mfc_core_get_film_grain_raw(struct mfc_core *core, struct mfc_ctx *ctx, int index);


#endif /* __MFC_CORE_REG_API_AV1_H */

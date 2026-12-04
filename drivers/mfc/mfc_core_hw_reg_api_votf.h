/*
 * drivers/media/platform/exynos/mfc/mfc_core_hw_reg_api_votf.h
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __MFC_CORE_HW_REG_API_VOTF_H
#define __MFC_CORE_HW_REG_API__VOTF_H __FILE__
#include "mfc_core_reg_api.h"

#include "base/mfc_common.h"
#include "base/mfc_utils.h"
void mfc_core_set_gdc_votf(struct mfc_core *core, struct mfc_ctx *ctx);
void mfc_core_set_dpu_votf(struct mfc_core *core, struct mfc_ctx *ctx);
void mfc_core_clear_votf(struct mfc_core *core);
#endif /* __MFC_CORE_HW_REG_API_VOTF_H */

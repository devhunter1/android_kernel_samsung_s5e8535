/*
 * drivers/media/platform/exynos/mfc/mfc_core_nal_q_adv.h
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __MFC_CORE_NAL_Q_ADV_H
#define __MFC_CORE_NAL_Q_ADV_H __FILE__

#include "base/mfc_common.h"
void mfc_core_nal_q_get_film_grain_info(struct mfc_core *core, struct mfc_ctx *ctx,
			DecoderOutputStr *pOutStr, struct av1_film_grain_meta *sei_meta);
void mfc_core_nal_q_get_film_grain_raw(DecoderOutputStr *pOutStr, struct mfc_ctx *ctx,
		int index);
void mfc_core_nal_q_handle_plugin_buf(struct mfc_ctx *ctx, struct mfc_buf *mfc_buf);
#endif //__MFC_CORE_NAL_Q_ADV_H


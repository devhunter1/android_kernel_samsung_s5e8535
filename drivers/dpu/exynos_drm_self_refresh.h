/* SPDX-License-Identifier: GPL-2.0-only
 *
 * exynos_drm_self_refresh.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Headef file for Display Hibernation Feature.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __EXYNOS_DRM_SELF_REFRESH__
#define __EXYNOS_DRM_SELF_REFRESH__

#include <exynos_drm_crtc.h>

void exynos_self_refresh_atomic_queue_dvrr_config(void *ctx, struct drm_atomic_state *old_state);
void exynos_self_refresh_update_esync(void *ctx);
void *exynos_self_refresh_register(struct exynos_drm_crtc *exynos_crtc);
void exynos_self_refresh_atomic_clear_sync(void *ctx);
void exynos_self_refresh_set_dimming_cnt(void *ctx, u32 remain_bq_cnt, u32 full_bq_cnt);
void exynos_self_refresh_set_trans_dimming(void *ctx, enum exynos_drm_trig_type type, bool en);
void *exynos_dsr_register(struct exynos_drm_crtc *exynos_crtc);
int exynos_dsr_atomic_check(void *ctx, struct drm_atomic_state *state);
void exynos_dsr_work_reschedule(void *ctx, const struct drm_crtc_state *crtc_state);
#endif /* __EXYNOS_DRM_SELF_REFRESH__ */

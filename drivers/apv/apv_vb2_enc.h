/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/apv_vb2_enc.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_VB2_ENC_H
#define __APV_VB2_ENC_H __FILE__

#include <media/videobuf2-core.h>

const struct vb2_ops *apv_get_vb2_enc_ops(void);

#endif /* __APV_VB2_ENC_H */

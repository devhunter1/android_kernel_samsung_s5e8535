/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/hal/apv_object.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_OBJECT_H
#define __APV_OBJECT_H __FILE__

#include "apv_platdata.h"
#include "apv_pm.h"

#include "helper/apv_debugfs.h"

typedef struct apv_object {
	apv_platdata *pdata;
	apv_debugfs *debugfs;
	apv_pm *pm;
} apv_object;

void apv_object_probe(apv_object *obj, apv_platdata *p, apv_debugfs *d, apv_pm *pm);
void apv_object_remove(apv_object *obj);

#endif /* __APV_OBJECT_H */

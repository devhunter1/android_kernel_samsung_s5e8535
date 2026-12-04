// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/hal/apv_object.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_object.h"

#include "helper/apv_debug.h"

void apv_object_probe(apv_object *obj, apv_platdata *p, apv_debugfs *d, apv_pm *pm)
{
	obj->pdata = p;
	obj->debugfs = d;
	obj->pm = pm;
}

void apv_object_remove(apv_object *obj)
{
}

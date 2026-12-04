/*
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * Device Tree binding constants for S5E8365 devfreq
 */

#ifndef _DT_BINDINGS_EXYNOS_8365_DEVFREQ_H
#define _DT_BINDINGS_EXYNOS_8365_DEVFREQ_H

/* DEVFREQ TYPE LIST */
#define DEVFREQ_MIF		0
#define DEVFREQ_INT		1
#define DEVFREQ_DISP		2
#define DEVFREQ_AUD		3
#define DEVFREQ_IS		4
#define DEVFREQ_MFCMSCL		5
#define DEVFREQ_TYPE_END	6

/* DEVFREQ GOV TYPE */
#define SIMPLE_INTERACTIVE	0

#define ESS_FLAG_CPU_CL0	0
#define ESS_FLAG_CPU_CL1	1
#define ESS_FLAG_DSU		11
#endif

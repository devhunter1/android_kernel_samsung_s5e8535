/*
 * Copyright (c) 2022 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * Device Tree binding constants for Exynos991 devfreq
 */

#ifndef _DT_BINDINGS_EXYNOS_9965_ESCA_H
#define _DT_BINDINGS_EXYNOS_9965_ESCA_H

#define PID_FRAMEWORK		(0)

#define PID_SPMI		(1)
#define PID_FLEXPMU		(2)
#define PID_SCI_INIT		(3)
#define PID_GPADC		(4)
#define PID_MFD			(5)
#define PID_DVFS		(6)
#define PID_DMC			(7)
#define PID_FVP			(8)
#define PID_PHY_MAX		(9)

#define PID_DM			(1)
#define PID_THERMAL		(2)
#define PID_LLC			(3)
#define PID_BCM			(4)
#define PID_WOW			(5)
#define PID_MIF_GOV		(6)
#define PID_NPUTHERM		(7)
#define PID_APP_MAX		(8)

#endif		/* _DT_BINDINGS_EXYNOS_9965_ESCA_H */

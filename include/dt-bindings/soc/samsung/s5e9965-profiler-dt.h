/*
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __EXYNOS_PROFILER_DT_H
#define __EXYNOS_PROFILER_DT_H

#define	PROFILER_CL0	0
#define	PROFILER_CL1	1
#define	PROFILER_CL2	2
#define	PROFILER_CL3	3
#define	PROFILER_GPU	4
#define	PROFILER_MIF	5
#define	PROFILER_DSU	6
#define	PROFILER_SYSTEM	100
#define	NUM_OF_DOMAIN	(PROFILER_DSU + 1)
#define NUM_OF_CPU_DOMAIN	(PROFILER_CL3 + 1)
#define NUM_OF_THERMISTOR 7

#define BASE_CORE_MIDL0	0	// 0-2
#define BASE_CORE_MIDL1	3	// 3-5
#define BASE_CORE_MIDH	6	// 6-8
#define BASE_CORE_BIG	9	// 9

#define MAXNUM_OF_CPU		10
#define MAXNUM_OF_DVFS		64

#define PROFILER_GET_CPU_BASE_ID(id) ({ \
	int core;                      \
	if (id >= PROFILER_CL3)        \
		core = BASE_CORE_BIG;      \
	else if (id == PROFILER_CL2)  \
		core = BASE_CORE_MIDH;     \
	else if (id == PROFILER_CL1)  \
		core = BASE_CORE_MIDL1;     \
	else                           \
		core = BASE_CORE_MIDL0;      \
	core;                          \
})

#define PROFILER_GET_CL_ID(core) ({     \
	int id;                             \
	if (core >= BASE_CORE_BIG)          \
		id = PROFILER_CL3;              \
	else if (core >= BASE_CORE_MIDH)    \
		id = PROFILER_CL2;             \
	else if (core >= BASE_CORE_MIDL1)    \
		id = PROFILER_CL1;             \
	else                                \
		id = PROFILER_CL0;              \
	id;                                 \
})

#endif /* End __EXYNOS_PROFILER_DT_H */

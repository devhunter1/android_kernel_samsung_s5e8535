/*
 * Samsung Exynos SoC series NPU driver
 *
 * Copyright (c) 2019 Samsung Electronics Co., Ltd.
 *              http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/version.h>
#include <linux/delay.h>
#include <linux/random.h>
#include <linux/printk.h>
#include <linux/cpuidle.h>
#include <soc/samsung/bts.h>
#if IS_ENABLED(CONFIG_EXYNOS_PM_QOS)
#include <soc/samsung/exynos-devfreq.h>
#endif

#include "include/npu-config.h"
#include "npu-device.h"
#include "npu-llc.h"
#include "npu-util-regs.h"
#include "npu-hw-device.h"

#if IS_ENABLED(CONFIG_EXYNOS_BTS) || IS_ENABLED(CONFIG_EXYNOS_BTS_MODULE)
const char* npu_bts_get_scenario_name(u32 index) {
	switch (index) {
		case MO_SCEN_NORMAL:
			return "npu_normal";
		case MO_SCEN_PERF:
			return "npu_performance";
		case MO_SCEN_G3D_HEAVY:
			return "g3d_heavy";
		case MO_SCEN_G3D_PERF:
			return "g3d_performance";
		case MO_SCEN_NPU_GPU_PERF:
			return "npu_gpu_perf";
		default:
			return "unknown";
	}
}

unsigned int npu_bts_get_scenindex(const char *name)
{
	return bts_get_scenindex(name);
}

int npu_bts_add_scenario(unsigned int index, atomic_t *bts_count)
{
	atomic_inc(bts_count);
	return bts_add_scenario(index);
}

int npu_bts_del_scenario(unsigned int index, atomic_t *bts_count)
{
	if (atomic_dec_return(bts_count) >= 0)
		return bts_del_scenario(index);
	else {
		npu_err("bts_count is already 0\n");
		atomic_inc(bts_count);
		return -EINVAL;
	}
}
#else
const char* npu_bts_get_scenario_name(__attribute__((unused))u32 index) {
	return "unknown";
}

unsigned int npu_bts_get_scenindex(
		__attribute__((unused))const char *name)
{
	return 0;
}

int npu_bts_add_scenario(
		__attribute__((unused))unsigned int index, __attribute__((unused))atomic_t bts_count)
{
	return 0;
}

int npu_bts_del_scenario(
		__attribute__((unused))unsigned int index, __attribute__((unused))atomic_t bts_count)
{
	return 0;
}
#endif

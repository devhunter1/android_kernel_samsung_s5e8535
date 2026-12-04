/*
 * Samsung Exynos SoC series NPU driver
 *
 * Copyright (c) 2017 Samsung Electronics Co., Ltd.
 *	http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef _NPU_DEBUG_H_
#define _NPU_DEBUG_H_

#include <linux/debugfs.h>

#define DEBUG_FS_ROOT_NAME "npu"
#define DEBUG_FS_LAYER_INFO_NAME "layer_range"
#define DEBUG_FS_COLD_BOOT_NAME "cold_boot"
#define DEBUG_FS_S2D_MODE_NAME "s2d_mode"
#define DEBUG_FS_DUMP_MODE_NAME "dump_mode"
#define DEBUG_FS_DUMP_NPUMEM_NAME "dump_npumem"
#define DEBUG_FS_DUMP_IMB_NAME "dump_imb"
#if IS_ENABLED(CONFIG_SOC_S5E9965)
#define DEBUG_FS_IFPO_STATE_NAME "ifpo_state"
#define DEBUG_FS_IFPO_DUMP_ON_NAME "ifpo_dump_on"
#define DEBUG_FS_FORCE_STUCK "force_stuck"
#define DEBUG_FS_RECOVERY_DISABLE "recovery_disable"
#define DEBUG_FS_CORESIGHT_PROBE "coresight_probe"
#endif

#define DEBUG_FS_CLOCK_NPUCON_MIN_NAME "npucon_min"
#define DEBUG_FS_CLOCK_NPUCON_MAX_NAME "npucon_max"
#define DEBUG_FS_CLOCK_NPU0_MIN_NAME "npu0_min"
#define DEBUG_FS_CLOCK_NPU0_MAX_NAME "npu0_max"
#define DEBUG_FS_CLOCK_NPU1_MIN_NAME "npu1_min"
#define DEBUG_FS_CLOCK_NPU1_MAX_NAME "npu1_max"
#define DEBUG_FS_CIDLE_NAME "cidle"
#define DEBUG_FS_EXPAND_DVA "expand_dva"

struct npu_debug_copy {
	u32 *copy;
	u32 index;
	size_t start;
	size_t end;
};

struct npu_debug {
	struct dentry *dfile_root;
	unsigned long state;
	struct npu_debug_copy npumem;
	struct npu_debug_copy npuimb;
};

/* Forward declaration */
struct npu_device;

int npu_debug_probe(struct npu_device *npu_device);
int npu_debug_release(void);
int npu_debug_open(struct npu_device *npu_device);
int npu_debug_close(struct npu_device *npu_device);

int npu_debug_register(const char *name, const struct file_operations *ops);
int npu_debug_register_arg(const char *name, void *private_arg,
			   const struct file_operations *ops);
int npu_debug_copy(void);
#endif /* _NPU_DEBUG_H_ */

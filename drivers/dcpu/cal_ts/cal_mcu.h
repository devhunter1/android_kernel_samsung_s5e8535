// SPDX-License-Identifier: GPL-2.0-only
/* cal_mcu.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#pragma once

#define DCPU_MAGIC_SIZE			16

#define DCPU_LOGBUF_BASE		0x1e000

#define REMAP_OFFSET			0x1C
#define DCPU_CTRL0_OFFSET		0xC

#define DCPU_REMAP_BASE_DPU		0x18000000
#define DCPU_REMAP_BASE_SYSREG		0x19840000
#define DCPU_REMAP_BASE_MBOX_AP		0x14F00000
#define DCPU_REMAP_BASE_MBOX_APM	0x14F10000
#define DCPU_REMAP_BASE_MBOX_CHUB	0x14F20000

//value
#define DCPU_IRQ_EABLE_MASK		0x3000000
#define DCPU_BOOT_ON			1
#define DCPU_BOOT_OFF			0


/*******************************************************
 ************************ Enums ************************
 *******************************************************/

enum {
	DCPU_LOGBUF_ENABLE = 0,
	DCPU_DBG_FOPS_MAX,
};

/*******************************************************
 ********************** Structures *********************
 *******************************************************/
struct cal_logbuf {
	char magic[DCPU_MAGIC_SIZE];
	int head;
	int tail;
	int size;
	int capacity;
};

struct cal_debug {
	struct dentry *root;
	struct dentry *logbuf_enable;
	struct task_struct *logbuf_thread;
};

struct cal_memory_map {
	uint32_t addr_logbuf;
	uint32_t addr_ap2dcpu;
	uint32_t addr_dcpu2ap;
	uint32_t addr_mmucfg;
};

struct cal_display_info {
	uint32_t xres;
	uint32_t yres;
	uint32_t addr_fb;
};

struct cal_info {
	char magic[DCPU_MAGIC_SIZE];
	uint32_t version;
	struct cal_memory_map map;
	struct cal_display_info display;
};

/*******************************************************
 ***************** Function Declarator *****************
 *******************************************************/
struct cal_mcu_dbg *get_cal_mcu_dbg(void);
struct cal_mcu_info *get_cal_mcu_info(void);

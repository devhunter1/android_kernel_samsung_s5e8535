// SPDX-License-Identifier: GPL-2.0-only
/* cal_mem.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#pragma once

/*******************************************************
 *********************** Defines ***********************
 *******************************************************/
#define BUS_COMPONENT_DRCG_EN	0x104
#define BUS_COMPONENT_DRCG_MASK (0xFFF)

#define DCPU_INFO_BASE 0x200
#define DCPU_MEMCLK 0x108
#define EN_MASK (0x1 << 0)
#define RET_BYPASS_EN_MASK (0x1 << 1)
#define SRAM_CON_CODE 0x800

#define SRAM_CON_DATA0 0x808
#define RET_BYPASS_EN_MASK (0x1 << 1)
#define WRITE_PROT_MASK (0x1 << 0)

#define SRAM_CON_DATA1 0x80c
#define RET_BYPASS_EN_MASK (0x1 << 1)
#define WRITE_PROT_MASK (0x1 << 0)

#define SRAM_CON_DATA2 0x810
#define RET_BYPASS_EN_MASK (0x1 << 1)
#define WRITE_PROT_MASK (0x1 << 0)

/*******************************************************
 ********************** Structures *********************
 *******************************************************/
static struct dcpu_sram_map {
	__u32 code_start;
	__u32 code_end;
	__u32 ram_start;
	__u32 ram_end;
	__u32 meta_start;
	__u32 meta_end;
	__u32 logbuf_start;
	__u32 logbuf_end;
} sram;

struct dcpu_sram_memory {
	phys_addr_t base;
	size_t size;
	void __iomem *io_base;
};

/*******************************************************
 ***************** Function Declarator *****************
 *******************************************************/
int cal_sram_read(void *buffer, size_t size, int offset);
int cal_sram_write(void *buffer, size_t size, int offset);
u8 cal_sram_logbuf_read(int logbuf, int offset);
struct cal_mem *get_cal_sram(void);

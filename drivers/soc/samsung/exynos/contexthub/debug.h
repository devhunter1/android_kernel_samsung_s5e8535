/*
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */

#ifndef __DEBUG_H__
#define __DEBUG_H__

enum DEBUG_ID {
	DEBUG_ID_SENSORTYPE,
	DEBUG_ID_MAX,
};

typedef struct {
	uint32_t CPUID;
	uint32_t ICSR;
	uint32_t VTOR;
	uint32_t AIRCR;
	uint32_t SCR;
	uint32_t CCR;
	uint8_t  SHP[12];
	uint32_t SHCSR;
	uint32_t CFSR;
	uint32_t HFSR;
	uint32_t DFSR;
	uint32_t MMFAR;
	uint32_t BFAR;
	uint32_t AFSR;
	uint32_t PFR[2];
	uint32_t DFR;
	uint32_t ADR;
	uint32_t MMFR[4];
	uint32_t ISAR[5];
	uint32_t RESERVED0[5];
	uint32_t CPACR;
} SCB_Type;

typedef struct {
	uint32_t ISER[8];
	uint32_t ICER[8];
	uint32_t ISPR[8];
	uint32_t ICPR[8];
	uint32_t IABR[8];
	uint8_t  IPR[240];
	uint32_t STIR;
} NVIC_CHUB;

#define CALLTRACE_MAXDEPTH 10
struct DebugInfo {
	uint32_t gpr[13]; //r0-r12
	uint32_t sp;
	uint32_t msp;
	uint32_t psp;
	uint32_t lr;
	uint32_t pc;
	uint32_t exc_return;
	uint32_t xPSR;
	uint32_t calltrace[CALLTRACE_MAXDEPTH];
	NVIC_CHUB nvic;
	SCB_Type scb;
};

void contexthub_get_calltrace(char *buf, size_t len);
void contexthub_dump_sram(struct nanohub_ipc_data *ipc_data);
void contexthub_create_dump_file(struct nanohub_ipc_data *ipc_data);
int contexthub_debug_init(struct nanohub_ipc_data *ipc_data);
void contexthub_debug_print_reset_cnt(struct nanohub_ipc_data *ipc_data);

#endif

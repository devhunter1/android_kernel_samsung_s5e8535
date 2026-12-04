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

#ifndef __UTC_H__
#define __UTC_H__

enum UTC_EVENT {
	UTC_KERNEL_PANIC,
	UTC_CHUB_PANIC,
	UTC_CHUB_ITMON,
	UTC_CHUB_WDT_RESET,
	UTC_CHUB_ASSERT,
	UTC_CHUB_TIME_SYNC,
	UTC_CHUB_TIME_SCHED,
	UTC_CHUB_CMU,
	UTC_CHUB_GPIO,
	UTC_CHUB_WAKEUP,
	UTC_CHUB_HANG_IPC_LOGBUF_EQ_CRASH,
	UTC_CHUB_HANG_IPC_LOGBUF_DQ_CRASH,
	UTC_CHUB_HANG_IPC_C2A_FULL,
	UTC_CHUB_HANG_IPC_C2A_CRASH,
	UTC_CHUB_HANG_IPC_A2C_FULL,
	UTC_CHUB_HANG_IPC_A2C_CRASH,
	UTC_CHUB_CPU_UTILIZATION,
};

#define SIZE_UTC_NAME (32)

struct utc_header {
	uint32_t id;
	uint32_t len;
};

struct utc_default_packet {
    struct utc_header header;
    uint8_t data[];
};

struct utc_timesync_packet {
	struct utc_header header;
	uint64_t ap_time;
};

#endif

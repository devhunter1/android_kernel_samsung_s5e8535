/*
 * Samsung Exynos SoC series NPU driver
 *
 * Copyright (c) 2017 Samsung Electronics Co., Ltd.
 *              http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/version.h>
#include <linux/atomic.h>
#include <linux/fs.h>
#include <linux/types.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <soc/samsung/exynos/debug-snapshot.h>
#include "include/npu-common.h"
#include "npu-debug.h"
#include "npu-util-memdump.h"
#include "npu-util-regs.h"
#include "include/npu-memory.h"
#include "npu-scheduler.h"
#include "npu-ver.h"
#include "dsp-dhcp.h"
#include "npu-log.h"
#include "npu-device.h"
#include "npu-system.h"

void npu_util_dump_handle_nrespone(struct npu_system *system, char *err_msg, u32 uid, bool need_lock)
{
	int i = 0, ret = 0;
	struct npu_device *device = NULL;

	DUMP_CALL_STACK;

	device = container_of(system, struct npu_device, system);

	npu_log_set_loglevel(0, MEMLOG_LEVEL_CAUTION);
	npu_ver_dump(device);
	fw_will_note(FW_LOGSIZE);
	npu_memory_dump(&device->system.memory);
#if IS_ENABLED(CONFIG_NPU_RTOS_GOVERNOR)
	npu_log_fw_governor(device);
#endif
#if IS_ENABLED(CONFIG_NPU_LOG_BUCK_CONTROL)
	npu_log_buck_control(device);
#endif
	session_fault_listener();
	ret = npu_sessionmgr_dump(&device->sessionmgr, need_lock);
	if (ret)
		npu_err("fail npu_sessionmgr_dump ret=%d\n", ret);

	// dump isa when frame timeout
	ret = npu_debug_memdump_isa(&device->system, &device->sessionmgr, uid);
	if (ret)
		npu_err("fail npu_debug_memdump_isa ret=%d\n", ret);

	for (i = 0; i < 5; i++)
		npu_soc_status_report(&device->system);

#if IS_ENABLED(CONFIG_NPU_DUMP_CMDQ_PC)
	{
		npu_te_status_report(&device->system);
		npu_npusp_status_report(&device->system);

		npu_read_hw_reg(npu_get_io_area(system, "sfrmbox1"), 0x2000, 0xFFFFFFFF, 0);
	}
#endif

	/* trigger a wdreset to analyse s2d dumps in this case */
#if IS_ENABLED(CONFIG_SOC_S5E9955)
	dbg_snapshot_expire_watchdog_with_msg("RTOS stuck or return NDONE");
#else
	{
		dhcp_table *dhcp_table = system->dhcp_table;

		if (err_msg == NULL) {
			if (dhcp_table->ERR_MSG[0])
				dbg_snapshot_expire_watchdog_with_msg(dhcp_table->ERR_MSG);
			else
				dbg_snapshot_expire_watchdog_with_msg("No msg, But rtos return ERROR");
		} else {
			dbg_snapshot_expire_watchdog_with_msg(err_msg);
		}
	}
#endif
}

int npu_util_dump_handle_error_k(struct npu_device *device, char *err_msg)
{
	int ret = 0;
	int i = 0;

	npu_log_set_loglevel(0, MEMLOG_LEVEL_CAUTION);
	npu_ver_dump(device);
	fw_will_note(FW_LOGSIZE);
	npu_memory_dump(&device->system.memory);
#if IS_ENABLED(CONFIG_NPU_RTOS_GOVERNOR)
	npu_log_fw_governor(device);
#endif
#if IS_ENABLED(CONFIG_NPU_LOG_BUCK_CONTROL)
	npu_log_buck_control(device);
#endif
	session_fault_listener();

	for (i = 0; i < 5; i++)
		npu_soc_status_report(&device->system);

#if IS_ENABLED(CONFIG_NPU_DUMP_CMDQ_PC)
	npu_te_status_report(&device->system);
	npu_npusp_status_report(&device->system);

	npu_read_hw_reg(npu_get_io_area(&device->system, "sfrmbox1"), 0x2000, 0xFFFFFFFF, 0);
#endif

	/* trigger a wdreset to analyse s2d dumps in this case */
#if IS_ENABLED(CONFIG_SOC_S5E9955)
	dbg_snapshot_expire_watchdog_with_msg("RTOS stuck or return NDONE");
#else
	dbg_snapshot_expire_watchdog_with_msg(err_msg);
#endif

	return ret;
}

////////////////////////////////////////////////////////////////////////////////////////
// Lifecycle functions

int npu_util_memdump_probe(struct npu_system *system)
{
	return 0;
}

int npu_util_memdump_open(struct npu_system *system)
{
	/* NOP */
	return 0;
}

int npu_util_memdump_close(struct npu_system *system)
{
	/* NOP */
	return 0;
}

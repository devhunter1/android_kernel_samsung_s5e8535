// SPDX-License-Identifier: GPL-2.0-only
/* dcpu_interface.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#pragma once

#include <linux/cdev.h>
#include <linux/platform_device.h>
#include <soc/samsung/exynos/memlogger.h>

#include "dcpu_dbg.h"

/*******************************************************
 *********************** Defines ***********************
 *******************************************************/
#define SAFE_CAL_COMMON(handle, func, ...) \
					((handle && handle->cal_ops && handle->cal_ops->common && handle->cal_ops->common->func) ? \
						handle->cal_ops->common->func(__VA_ARGS__) : -1)

#define SAFE_CAL_PWR(handle, func, ...) \
					((handle && handle->cal_ops && handle->cal_ops->pwr && handle->cal_ops->pwr->func) ? \
						handle->cal_ops->pwr->func(__VA_ARGS__) : -1)

#define SAFE_CAL_MSG(handle, func, ...) \
					((handle && handle->cal_ops && handle->cal_ops->msg && handle->cal_ops->msg->func) ? \
						handle->cal_ops->msg->func(__VA_ARGS__) : -1)

#define SAFE_CAL_SRAM(handle, func, ...) \
					((handle && handle->cal_ops && handle->cal_ops->sram && handle->cal_ops->sram->func) ? \
						handle->cal_ops->sram->func(__VA_ARGS__) : -1)

#define SAFE_CAL_DBG(handle, func, ...) \
					((handle && handle->cal_ops && handle->cal_ops->dbg && handle->cal_ops->dbg \
						&& handle->cal_ops->dbg->func) ? handle->cal_ops->dbg->func(__VA_ARGS__) : -1)

#define SAFE_CAL_INFO(handle, func, ...) \
					((handle && handle->cal_ops && handle->cal_ops->info && handle->cal_ops->info \
						&& handle->cal_ops->info->func) ? handle->cal_ops->info->func(__VA_ARGS__) : -1)

/*******************************************************
 ********************** Structures *********************
 *******************************************************/
struct dcpu_ops {
	struct cal_common *common;
	struct cal_pwr *pwr;
	struct cal_msg *msg;
	struct cal_mem *sram;
	struct cal_mcu_dbg *dbg;
	struct cal_mcu_info *info;
};

struct cal_common {
	int (*regs_init)(struct device *dev);
	int (*regs_deinit)(void);
	int (*wdt_handle)(void);
	int (*check_ops)(struct dcpu_ops *ops);
	int (*dump_regs)(void);
};

struct cal_pwr {
	int (*init)(struct device *dev);
	int (*release)(struct device *dev);
	int (*acquire)(struct device *dev);
};

struct cal_msg {
	int (*read)(int buf_id);
	int (*write)(int id, int val);
	int (*send)(u32 mbox);
	int (*set_irq)(void);
	int (*clear_irq)(void);
};

struct cal_mem {
	int (*acquire)(struct device *dev);
	int (*read)(void *buffer, size_t size, int offset);
	int (*write)(void *buffer, size_t size, int offset);
	int (*get_info_base)(void);
	int (*alloc_sramfile)(struct memlog *dcpu, struct memlog_obj *sram_file, struct memlog_obj *sram);
};

struct cal_mcu_dbg {
	int (*print)(void);
	int (*init)(struct device *dev);
	int (*release)(void);
	int (*set_thread)(int(*func)(void *), void *arg);
	int (*set_mcu_log_level)(int val);
	int (*register_logbuf_fops)(void *dcpu, const struct file_operations *fops);
	int (*reset_assert)(void);
	int (*reset_release)(void);
};

struct cal_mcu_info {
	int (*check_and_get_info)(struct device *dev);
	int (*get_display_info)(void);
	int (*fw_download)(struct device *dev);
};

/*******************************************************
 ***************** Function Declarator *****************
 *******************************************************/
struct dcpu_ops *cal_mapping(void);

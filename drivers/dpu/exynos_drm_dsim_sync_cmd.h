/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Headef file for Samsung MIPI DSI Master Sync Command.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __EXYNOS_DRM_DSI_SYNC_CMD_H__
#define __EXYNOS_DRM_DSI_SYNC_CMD_H__

#define MAX_SYNC_CMDSET_NUM 32
#define MAX_SYNC_CMDSET_PAYLOAD 1024

struct dsim_device;
struct dsim_sync_cmd {
	u32 id;
	struct dsim_device *dsim;

	bool enabled;
	struct completion ph_wr_comp;
	struct completion rd_comp;
	struct timer_list cmd_timer;
	struct work_struct cmd_work;

	int s_cmd_sram;
};

enum {
	MIPI_DCS_STILLEN		= 0x1B,
	MIPI_DCS_STILLOFF		= 0x1C,
	MIPI_DCS_STILLENFLY		= 0x1D,
};

#if IS_ENABLED(CONFIG_EXYNOS_DSIM_SYNC_CMD)
struct dsim_sync_cmd *exynos_sync_cmd_register(struct dsim_device *dsim);
inline void dsim_enable_sync_command(struct dsim_device *dsim);
inline void dsim_disable_sync_command(struct dsim_device *dsim);
void dsim_sync_cmd_irq_handler(struct dsim_device *dsim, unsigned int int_src);
int exynos_dcs_sync_write(struct mipi_dsi_device *dsi, const void *data, size_t len);
#else
static inline struct dsim_sync_cmd *exynos_sync_cmd_register(struct dsim_device *dsim) { return NULL; }
static inline void dsim_enable_sync_command(struct dsim_device *dsim) {}
static inline void dsim_disable_sync_command(struct dsim_device *dsim) {}
static inline void dsim_sync_cmd_irq_handler(struct dsim_device *dsim, unsigned int int_src) {}
static inline int exynos_dcs_sync_write(struct mipi_dsi_device *dsi, const void *data,
		size_t len) { return -EPERM; }
#endif

#endif /* __EXYNOS_DRM_DSI_SYNC_CMD_H__ */

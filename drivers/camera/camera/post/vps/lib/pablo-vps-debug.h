/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung EXYNOS CAMERA PostProcessing VPS driver
 *
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef VPS_DEBUG_H
#define VPS_DEBUG_H

#include <linux/io.h>
#include <linux/platform_device.h>

#include "pablo-kernel-variant.h"

#define WORDS_PER_LINE 4
#define WORD_SIZE      4

#define VPS_MEMLOG_SIZE SZ_2M
#define HEX_DUMP_ROW_SIZE     16 /* number of bytes to print per line */
#define HEX_DUMP_GROUP_SIZE   4 /* number of bytes to print at a time */
#define HEX_DUMP_CHAR_NUM     (HEX_DUMP_GROUP_SIZE * 2)
#define HEX_DUMP_MAX_LINE_LEN ((HEX_DUMP_CHAR_NUM + 1) * (HEX_DUMP_ROW_SIZE / HEX_DUMP_GROUP_SIZE))

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST) || !IS_ENABLED(CONFIG_DEBUG_SNAPSHOT)
#define VPS_EXPIRE_WATCHDOG(...)
#else
#if PKV_VER_GE(6, 12, 0)
#define VPS_EXPIRE_WATCHDOG(fmt, ...) dbg_snapshot_expire_watchdog_with_msg(fmt, ##__VA_ARGS__)
#else
#define VPS_EXPIRE_WATCHDOG(...) dbg_snapshot_expire_watchdog()
#endif
#endif

int vps_debug_get_level(void);
void vps_debug_set_level(int level);

/* Memlogger API & Macro */
#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
#define vps_memlog_info(fmt, args...)                                                              \
	do {                                                                                       \
		struct vps_memlog *vps_memlog = vps_debug_get_memlog();                            \
		struct memlog_obj *mobj = vps_memlog->obj;                                         \
		if (mobj)                                                                          \
			memlog_write_printf(mobj, MEMLOG_LEVEL_INFO, "[VPS][INFO][%s:%d] " fmt,    \
					    __func__, __LINE__, ##args);                           \
	} while (0)
#define vps_memlog_raw(fmt, args...)                                                               \
	do {                                                                                       \
		struct vps_memlog *vps_memlog = vps_debug_get_memlog();                            \
		struct memlog_obj *mobj = vps_memlog->obj;                                         \
		if (mobj)                                                                          \
			memlog_write_printf(mobj, MEMLOG_LEVEL_INFO, fmt, ##args);                 \
	} while (0)
#define vps_memlog_dump(fmt, args...)                                                              \
	do {                                                                                       \
		struct vps_memlog *vps_memlog = vps_debug_get_memlog();                            \
		struct memlog_obj *mobj = vps_memlog->obj;                                         \
		if (mobj)                                                                          \
			memlog_write_printf(mobj, MEMLOG_LEVEL_INFO, "[VPS][DUMP] " fmt, ##args);  \
	} while (0)
#define vps_memlog_dbg(fmt, args...)                                                               \
	do {                                                                                       \
		struct vps_memlog *vps_memlog = vps_debug_get_memlog();                            \
		struct memlog_obj *mobj = vps_memlog->obj;                                         \
		if (mobj)                                                                          \
			memlog_write_printf(mobj, MEMLOG_LEVEL_DEBUG, "[VPS][DBG][%s:%d] " fmt,    \
					    __func__, __LINE__, ##args);                           \
	} while (0)
#define vps_memlog_warn(fmt, args...)                                                              \
	do {                                                                                       \
		struct vps_memlog *vps_memlog = vps_debug_get_memlog();                            \
		struct memlog_obj *mobj = vps_memlog->obj;                                         \
		if (mobj)                                                                          \
			memlog_write_printf(mobj, MEMLOG_LEVEL_CAUTION, "[VPS][WARN][%s:%d] " fmt, \
					    __func__, __LINE__, ##args);                           \
	} while (0)
#define vps_memlog_err(fmt, args...)                                                               \
	do {                                                                                       \
		struct vps_memlog *vps_memlog = vps_debug_get_memlog();                            \
		struct memlog_obj *mobj = vps_memlog->obj;                                         \
		if (mobj)                                                                          \
			memlog_write_printf(mobj, MEMLOG_LEVEL_ERR, "[VPS][ERR][%s:%d] " fmt,      \
					    __func__, __LINE__, ##args);                           \
	} while (0)
#else
#define vps_memlog_info(fmt, args...)                                                              \
	do {                                                                                       \
		(void)(fmt);                                                                       \
		(void)0;                                                                           \
	} while (0)
#define vps_memlog_raw(fmt, args...)                                                               \
	do {                                                                                       \
		(void)(fmt);                                                                       \
		(void)0;                                                                           \
	} while (0)
#define vps_memlog_dump(fmt, args...)                                                              \
	do {                                                                                       \
		(void)(fmt);                                                                       \
		(void)0;                                                                           \
	} while (0)
#define vps_memlog_dbg(fmt, args...)                                                               \
	do {                                                                                       \
		(void)(fmt);                                                                       \
		(void)0;                                                                           \
	} while (0)
#define vps_memlog_warn(fmt, args...)                                                              \
	do {                                                                                       \
		(void)(fmt);                                                                       \
		(void)0;                                                                           \
	} while (0)
#define vps_memlog_err(fmt, args...)                                                               \
	do {                                                                                       \
		(void)(fmt);                                                                       \
		(void)0;                                                                           \
	} while (0)
#endif

#define vps_info(fmt, args...)                                                                     \
	do {                                                                                       \
		if (vps_debug_get_level() >= VPS_LOG_INFO) {                                       \
			pr_info("[VPS][INFO][%s:%d] " fmt, __func__, __LINE__, ##args);            \
		}                                                                                  \
		vps_memlog_info(fmt, ##args);                                                      \
	} while (0)

#define vps_raw(fmt, args...)                                                                      \
	do {                                                                                       \
		if (vps_debug_get_level() >= VPS_LOG_INFO) {                                       \
			pr_info(fmt, ##args);                                                      \
		}                                                                                  \
		vps_memlog_raw(fmt, ##args);                                                       \
	} while (0)

#define vps_dump(fmt, args...)                                                                     \
	do {                                                                                       \
		if (vps_debug_get_level() >= VPS_LOG_INFO) {                                       \
			pr_info("[VPS][DUMP] " fmt, ##args);                                       \
		}                                                                                  \
		vps_memlog_dump(fmt, ##args);                                                      \
	} while (0)

#define vps_dbg(fmt, args...)                                                                      \
	do {                                                                                       \
		if (vps_debug_get_level() >= VPS_LOG_DBG) {                                        \
			pr_info("[VPS][DBG][%s:%d] " fmt, __func__, __LINE__, ##args);             \
		}                                                                                  \
		vps_memlog_dbg(fmt, ##args);                                                       \
	} while (0)

#define vps_warn(fmt, args...)                                                                     \
	do {                                                                                       \
		if (vps_debug_get_level() >= VPS_LOG_WARN) {                                       \
			pr_info("[VPS][WRN][%s:%d] " fmt, __func__, __LINE__, ##args);             \
		}                                                                                  \
		vps_memlog_warn(fmt, ##args);                                                      \
	} while (0)

#define vps_err(fmt, args...)                                                                      \
	do {                                                                                       \
		if (vps_debug_get_level() >= VPS_LOG_ERR) {                                        \
			pr_err("[VPS][ERR][%s:%d] " fmt, __func__, __LINE__, ##args);              \
		}                                                                                  \
		vps_memlog_err(fmt, ##args);                                                       \
	} while (0)

#define check_null(ptr)                                                                            \
	({                                                                                         \
		bool result = false;                                                               \
		if ((ptr) == NULL) {                                                               \
			vps_err("%s is NULL\n", #ptr);                                             \
			result = true;                                                             \
		}                                                                                  \
		result;                                                                            \
	})

enum vps_log_mode {
	VPS_LOG_ERR,
	VPS_LOG_WARN,
	VPS_LOG_INFO,
	VPS_LOG_DBG,
};

enum vps_fw_log_mode {
	LOG_TYPE_NONE,
	LOG_TYPE_ERR,
	LOG_TYPE_WRN,
	LOG_TYPE_INF,
	LOG_TYPE_PERF,
	LOG_TYPE_DBG,
	LOG_TYPE_VBS,
};

struct vps_memlog_ops {
	struct memlog_obj *(*alloc_printf)(struct memlog *desc, size_t size,
					   struct memlog_obj *file_obj, const char *name,
					   u32 uflag);
};

struct vps_memlog {
	struct memlog *desc;
	struct memlog_obj *obj;
	const struct vps_memlog_ops *ops;
};

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
struct pkt_vps_debug_ops {
	int (*dvfs_lvs_set)(const char *val, const struct kernel_param *kp);
	int (*dvfs_lvs_get)(char *buffer, const struct kernel_param *kp);
};

struct pkt_vps_debug_ops *pkt_vps_debug_get_ops(void);
#endif
inline uint vps_debug_get_vps_lv(void);
inline uint vps_debug_get_npe_lv(void);
int vps_debug_get_fw_level(void);
int vps_debug_get_en_dvfs(void);
void vps_debug_set_en_dvfs(int val);
void vps_debug_dump_regs(void __iomem *regs_base, u32 len);
struct vps_memlog *vps_debug_get_memlog(void);
int vps_debug_init(struct device *dev);

#endif /* VPS_DEBUG_H */

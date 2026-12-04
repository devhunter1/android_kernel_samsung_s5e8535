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

#ifndef _NPU_LOG_H_
#define _NPU_LOG_H_

#define DEBUG

#include <linux/version.h>
#include <linux/types.h>
#include <linux/completion.h>
#include <linux/mutex.h>
#include <linux/kfifo.h>
#include <linux/wait.h>
#include <linux/atomic.h>
#include <linux/printk.h>
#include <linux/smp.h>
#include <linux/ftrace.h>
#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
#include <soc/samsung/exynos/memlogger.h>
#else
#endif
#include "include/npu-common.h"
#include "npu-session.h"
#include "npu-sessionmgr.h"

#define NPU_RING_LOG_BUFFER_MAGIC	0x3920FFAC
#define LOG_UNIT_NUM		(1024)
#define	NPU_LOG_ACTIVE		(0xCAFECAFE)
#define	NPU_LOG_DEACTIVE	(0x0)
#define LOG_FUNC_LENTH		30
#define LOG_RTOS_TAG		"[RTOS] "
#define LOG_RTOS_TAG_LENTH	7
#define LOG_ID_LENTH		5
#define LOG_EMSG_LENTH		(0x100)
#define LOG_FUNC_LENTH_WITH_ID		LOG_FUNC_LENTH - LOG_ID_LENTH
#define LOG_FUNC_LENTH_WITH_2_ID		LOG_FUNC_LENTH - LOG_ID_LENTH * 2

struct npu_device;

/* Log level definition */
typedef enum {
	NPU_LOG_TRACE	= 0,
	NPU_LOG_DBG,	/* Default. Set in npu_log.c */
	NPU_LOG_INFO,
	NPU_LOG_WARN,
	NPU_LOG_ERR,
	NPU_LOG_NONE,
	NPU_LOG_INVALID,
} npu_log_level_e;

/* Log obj definition */
typedef enum {
	NPU_LOGOBJ_DD	= 0,
	NPU_LOGOBJ_FW,
	NPU_LOGOBJ_ERR,
#if IS_ENABLED(CONFIG_NPU_RTOS_GOVERNOR)
	NPU_LOGOBJ_GOV,
#endif
	NPU_LOGOBJ_BUCK,
	NPU_LOGOBJ_DUMP,
	NPU_LOGOBJ_HEALTH,
	NPU_LOGOBJ_SESSION,
	NPU_LOGOBJ_SFR,
	NPU_LOGOBJ_DUMP_ISA,
	NPU_LOGOBJ_INVALID,
} npu_logobj_e;

static u32 NPU_LOGOBJ_SECTION_SZ_CONFIG[NPU_LOGOBJ_INVALID] = {
	SZ_1M,
	SZ_512K,
	SZ_64K,
#if IS_ENABLED(CONFIG_NPU_RTOS_GOVERNOR)
	SZ_64K,
#endif
	SZ_128K,
	SZ_256K,
	SZ_128K,
	SZ_256K,
	SZ_256K,
	SZ_8K,
};

static char* NPU_LOGOBJ_SECTION_NAME_CONFIG[NPU_LOGOBJ_INVALID] = {
	"1-dd",
	"2-fw",
	"3-err",
#if IS_ENABLED(CONFIG_NPU_RTOS_GOVERNOR)
	"4-gov",
#endif
	"5-buck",
	"6-dump",
	"7-health",
	"8-sess",
	"9-sfr",
	"10-isa",
};

#define LOG_TAG(x) (x == NPU_HWDEV_ID_NPU) ? "NPU" : (x == NPU_HWDEV_ID_NONE) ? "AIC" : "DSP"
#define NPU_KPTR_LOG    "%pK"

struct npu_log_ops {
	void (*fw_rprt_manager)(void);
	void (*fw_rprt_gather)(void);
	int (*npu_check_unposted_mbox)(int nCtrl);
};

#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
struct npu_log_ioctl {
	u64	timestamp;
	u32	cmd;	/* IOCTL cmd */
	u32	dir;	/* IOCTL dir */
};

union npu_log_tag {
	struct npu_log_ioctl i;
};
#endif

#if IS_ENABLED(CONFIG_NPU_RTOS_GOVERNOR)
#if IS_ENABLED(CONFIG_SOC_S5E9955)
enum exynos_dm_index {
    DM_MIF = 0,
    DM_INT,
    DM_NPU = 6,
    DM_DSP = 19,
    DM_DNC = 20,
    DM_UNPU = 27,
    DM_END,
};
#elif IS_ENABLED(CONFIG_SOC_S5E9965)
enum exynos_dm_index {
    DM_MIF = 0,
    DM_INT,
    DM_NPU0 = 6,
    DM_NPU1,
    DM_NPUCON = 25,
    DM_END = 27,
};
#endif

struct apm_trace {
	u64 time:32;
	u64 direction:1;
	u64 type:1;
	u64 domain:8;
	u64 freq:22;
};
#endif

#if IS_ENABLED(CONFIG_NPU_LOG_BUCK_CONTROL)
struct buck_control_trace {
	u64 time:32;
	u64 buck_state:1;
	u64 on_off:1;
	u64 count:7;
	u64 early_on:8;
	u64 skip_off:9;
	u64 bypass_con:1;
	u64 type:5;
};

typedef enum {
    SKIP_BUCK_OFF_FOR_AFM_SYNC = 0,
    SKIP_BUCK_OFF_FOR_QUEUE_NOT_EMPTY,
    SKIP_BUCK_OFF_FOR_SOON_NEXT_REQUEST,
    SKIP_BUCK_OFF_FOR_COUNTER_NOT_FIRST,
    SKIP_BUCK_ON_FOR_COUNTER_NOT_LAST,
    SKIP_BUCK_OFF_BY_USER,
    REAL_BUCK_OFF,
    REAL_BUCK_ON,
    EXECUTION_STATUS = 20,
    MAX_BUCK_LOG_TYPE = 0x1F // 31
} BUCK_LOG_TYPE;
#endif

struct npu_log {
	char			*st_buf;
	size_t			wr_pos;
	size_t			rp_pos;
	size_t			st_size;
	size_t			line_cnt;
	char			npu_err_in_dmesg;

	size_t			last_dump_line_cnt;
	atomic_t	npu_log_active;

	wait_queue_head_t	wq;

#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
	/* memlog for Unified Logging System*/
	struct memlog *memlog_desc_log;
	struct memlog_obj *npu_memfile_obj;
	struct memlog_obj *npu_log_obj[NPU_LOGOBJ_INVALID];
#endif
	const struct npu_log_ops	*log_ops;
};

/* Log flush wait interval and count when the store log is de-initialized */
#define NPU_STORE_LOG_FLUSH_INTERVAL_MS		500

void npu_fw_report_init(char *buf_addr, const size_t size);
int npu_fw_report_store(char *strRep, size_t nSize);
void dbg_print_fw_report_st(struct npu_log stLog);
void npu_fw_report_deinit(void);
void npu_log_set_loglevel(int slient, int loglevel);
void npu_log_store(int obj_num, npu_log_level_e loglevel, const char *fmt, ...);
void npu_log_sess_store(int obj_num, npu_log_level_e loglevel,
		struct npu_session *session, const char *fmt, ...);

int npu_debug_memdump32_by_memcpy(u32 *start, u32 *end);
int npu_debug_memdump_isa(struct npu_system *system, struct npu_sessionmgr *sessionmgr, u32 uid);
#define ISPRINTABLE(strValue)	((isascii(strValue) && isprint(strValue)) ? \
	((strValue == '%') ? '.' : strValue) : '.')

#define probe_info(fmt, ...)            pr_info("NPU:" fmt, ##__VA_ARGS__)
#define probe_warn(fmt, args...)        pr_warn("NPU:[WRN]" fmt, ##args)
#define probe_err(fmt, args...)         pr_err("NPU:[ERR]%s:%d:" fmt, __func__, __LINE__, ##args)
#define probe_trace(fmt, ...)           pr_info(fmt, ##__VA_ARGS__)

#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
#define npu_log_on_lv_target(OBJ_NUM, LV, fmt, ...)	\
				npu_log_store(OBJ_NUM, LV, "[%d:%15s:%5d:%5d]" fmt, \
					__smp_processor_id(), current->comm, current->pid, current->tgid, ##__VA_ARGS__)

#define npu_log_on_lv_sess_target(OBJ_NUM, LV, sess, fmt, ...)	\
				npu_log_sess_store(OBJ_NUM, LV, sess, "[%d:%15s:%5d:%5d]" fmt, \
					__smp_processor_id(), current->comm, current->pid, current->tgid, ##__VA_ARGS__)

/* target functions with OBJ_NUM, LV */
#define npu_warn_target(fmt, ...)		npu_log_on_lv_target(NPU_LOGOBJ_DD, MEMLOG_LEVEL_CAUTION, fmt, ##__VA_ARGS__)
#define npu_info_target(fmt, ...)		npu_log_on_lv_target(NPU_LOGOBJ_DD, MEMLOG_LEVEL_INFO, fmt, ##__VA_ARGS__)
#define npu_notice_target(fmt, ...)		npu_log_on_lv_target(NPU_LOGOBJ_DD, MEMLOG_LEVEL_NOTICE, fmt, ##__VA_ARGS__)
#define npu_dbg_target(fmt, ...)		npu_log_on_lv_target(NPU_LOGOBJ_DD, MEMLOG_LEVEL_INFO, fmt, ##__VA_ARGS__)
#define npu_trace_target(fmt, ...)		npu_log_on_lv_target(NPU_LOGOBJ_DD, MEMLOG_LEVEL_INFO, fmt, ##__VA_ARGS__)
#define npu_fw_target(fmt, ...)		npu_log_on_lv_target(NPU_LOGOBJ_FW, MEMLOG_LEVEL_CAUTION, fmt, ##__VA_ARGS__)
#define npu_err_target(fmt, ...)	\
({	\
	npu_log_on_lv_target(NPU_LOGOBJ_DD, MEMLOG_LEVEL_ERR, fmt, ##__VA_ARGS__); \
	npu_log_on_lv_target(NPU_LOGOBJ_ERR, MEMLOG_LEVEL_ERR, fmt, ##__VA_ARGS__); \
})
#define npu_err_sess_target(sess, fmt, ...)	\
({	\
	npu_log_on_lv_target(NPU_LOGOBJ_DD, MEMLOG_LEVEL_ERR, fmt, ##__VA_ARGS__); \
	npu_log_on_lv_sess_target(NPU_LOGOBJ_ERR, MEMLOG_LEVEL_ERR, sess, fmt, ##__VA_ARGS__); \
})

#define npu_buck_control_target(fmt, ...)	\
({	\
	npu_log_on_lv_target(NPU_LOGOBJ_BUCK, MEMLOG_LEVEL_CAUTION, fmt, ##__VA_ARGS__);	\
	npu_log_on_lv_target(NPU_LOGOBJ_SFR, MEMLOG_LEVEL_CAUTION, fmt, ##__VA_ARGS__);	\
})
#define npu_dump_target(fmt, ...)		npu_log_on_lv_target(NPU_LOGOBJ_DUMP, MEMLOG_LEVEL_ERR, fmt, ##__VA_ARGS__)
#define npu_health_target(fmt, ...)		npu_log_on_lv_target(NPU_LOGOBJ_HEALTH, MEMLOG_LEVEL_ERR, fmt, ##__VA_ARGS__)
#define npu_session_target(fmt, ...)	npu_log_on_lv_target(NPU_LOGOBJ_SESSION, MEMLOG_LEVEL_ERR, fmt, ##__VA_ARGS__)
#define npu_sfr_target(fmt, ...)		npu_log_on_lv_target(NPU_LOGOBJ_SFR, MEMLOG_LEVEL_CAUTION, fmt, ##__VA_ARGS__)
#if IS_ENABLED(CONFIG_NPU_RTOS_GOVERNOR)
	#define npu_fw_governor_target(fmt, ...) npu_log_on_lv_target(NPU_LOGOBJ_GOV, MEMLOG_LEVEL_CAUTION, fmt, ##__VA_ARGS__)
#endif

#else /* !IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER) */
#define npu_err_target(fmt, ...)		printk(KERN_ERR fmt, ##__VA_ARGS__)
#define npu_err_sess_target(sess, fmt, ...)	printk(KERN_ERR fmt, ##__VA_ARGS__)
#define npu_warn_target(fmt, ...)		printk(KERN_WARNING fmt, ##__VA_ARGS__)
#define npu_info_target(fmt, ...)		printk(KERN_INFO fmt, ##__VA_ARGS__)
#define npu_notice_target(fmt, ...)		printk(KERN_NOTICE fmt, ##__VA_ARGS__)
#define npu_dbg_target(fmt, ...)		printk(KERN_DEBUG fmt, ##__VA_ARGS__)
#define npu_trace_target(fmt, ...)		printk(KERN_INFO fmt, ##__VA_ARGS__)
#if IS_ENABLED(CONFIG_NPU_RTOS_GOVERNOR)
#define npu_fw_governor_target(fmt, ...)	printk(KERN_WARNING fmt, ##__VA_ARGS__)
#endif
#define npu_buck_control_target(fmt, ...)	printk(KERN_WARNING fmt, ##__VA_ARGS__)
#define npu_fw_target(fmt, ...)			printk(KERN_ERR fmt, ##__VA_ARGS__)
#define npu_dump_target(fmt, ...)		printk(KERN_ERR fmt, ##__VA_ARGS__)
#define npu_health_target(fmt, ...)		printk(KERN_ERR fmt, ##__VA_ARGS__)
#define npu_session_target(fmt, ...)	printk(KERN_ERR fmt, ##__VA_ARGS__)
#define npu_sfr_target(fmt, ...)		printk(KERN_WARNING fmt, ##__VA_ARGS__)
#endif

#define npu_err(fmt, args...) \
	npu_err_target("AIC:[ERR ]%-*.*s(%4d):" fmt, LOG_FUNC_LENTH,LOG_FUNC_LENTH, __func__, __LINE__, ##args)

#define npu_warn(fmt, args...) \
	npu_warn_target("AIC:[WRN ]%-*.*s(%4d):" fmt, LOG_FUNC_LENTH,LOG_FUNC_LENTH, __func__, __LINE__, ##args)

#define npu_info(fmt, args...) \
	npu_info_target("AIC:[INFO]%-*.*s(%4d):" fmt, LOG_FUNC_LENTH, LOG_FUNC_LENTH, __func__, __LINE__, ##args)

#define npu_notice(fmt, args...)	\
	npu_notice_target("AIC:[NOTC]%-*.*s(%4d):" fmt, LOG_FUNC_LENTH, LOG_FUNC_LENTH, __func__, __LINE__, ##args)

#define npu_dbg(fmt, args...) \
	npu_dbg_target("AIC:[DBG ]%-*.*s(%4d):" fmt, LOG_FUNC_LENTH, LOG_FUNC_LENTH, __func__, __LINE__, ##args)

#define npu_trace(fmt, args...) \
	npu_trace_target("AIC:[TRAC]%-*.*s(%4d):" fmt, LOG_FUNC_LENTH, LOG_FUNC_LENTH, __func__, __LINE__, ##args)

#define npu_fw_log(fmt, args...) \
	npu_fw_target("AIC:[ERR ]%-*.*s(%4d):" fmt, LOG_FUNC_LENTH,LOG_FUNC_LENTH, __func__, __LINE__, ##args)

#define npu_dump(fmt, args...) \
	npu_dump_target("AIC:[DUMP]%-*.*s(%4d):" fmt, LOG_FUNC_LENTH, LOG_FUNC_LENTH, __func__, __LINE__, ##args)

#define npu_health(fmt, args...) \
	npu_health_target("AIC:[HEAL]%-*.*s(%4d):" fmt, LOG_FUNC_LENTH, LOG_FUNC_LENTH, __func__, __LINE__, ##args)

#if IS_ENABLED(CONFIG_NPU_RTOS_GOVERNOR)
#define npu_fw_governor_log(fmt, args...) \
	npu_fw_governor_target("[GVRN]%-*.*s(%4d):" fmt, LOG_FUNC_LENTH, LOG_FUNC_LENTH, __func__, __LINE__, ##args)
#endif

#define npu_buck_control_log(fmt, args...) \
	npu_buck_control_target("[BUCK]%-*.*s(%4d):" fmt, LOG_FUNC_LENTH, LOG_FUNC_LENTH, __func__, __LINE__, ##args)

#define npu_sfr_log(fmt, args...) \
	npu_sfr_target("[SFR ]%-*.*s(%4d):" fmt, LOG_FUNC_LENTH, LOG_FUNC_LENTH, __func__, __LINE__, ##args)

#define npu_session_log(fmt, args...) \
	npu_session_target("[SESS]%-*.*s(%4d):" fmt, LOG_FUNC_LENTH, LOG_FUNC_LENTH, __func__, __LINE__, ##args)

/* Printout context ID */
#define npu_ierr(fmt, vctx, hid, args...) \
	npu_err_target("%s:[ERR ][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (vctx)->id, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_iserr(fmt, vctx, sess, hid, args...) \
	npu_err_sess_target(sess, "%s:[ERR ][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (vctx)->id, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_iwarn(fmt, vctx, hid, args...) \
	npu_warn_target("%s:[WRN ][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (vctx)->id, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_iinfo(fmt, vctx, hid, args...) \
	npu_info_target("%s:[INFO][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (vctx)->id, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_inotice(fmt, vctx, hid, args...) \
	npu_notice_target("%s:[NOTC][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (vctx)->id, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_idbg(fmt, vctx, hid, args...) \
	npu_dbg_target("%s:[DBG ][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (vctx)->id, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_itrace(fmt, vctx, hid, args...) \
	npu_trace_target("%s:[TRAC][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (vctx)->id, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_idump(fmt, vctx, hid, args...) \
	npu_dump_target("%s:[DUMP][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (vctx)->id, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_ihealth(fmt, vctx, hid, args...) \
	npu_health_target("%s:[HEAL][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (vctx)->id, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

/* Printout unique ID */
#define npu_uerr(fmt, uid_obj, hid, args...) \
	npu_err_target("%s:[ERR ][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (uid_obj)->uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_userr(fmt, uid_obj, hid, args...) \
	npu_err_sess_target(uid_obj, "%s:[ERR ][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (uid_obj)->uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_uwarn(fmt, uid_obj, hid, args...) \
	npu_warn_target("%s:[WRN ][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (uid_obj)->uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_uinfo(fmt, uid_obj, hid, args...) \
	npu_info_target("%s:[INFO][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (uid_obj)->uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_unotice(fmt, uid_obj, hid, args...)	\
	npu_notice_target("%s:[NOTC][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (uid_obj)->uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_udbg(fmt, uid_obj, hid, args...) \
	npu_dbg_target("%s:[DBG ][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (uid_obj)->uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_utrace(fmt, uid_obj, hid, args...) \
	npu_trace_target("%s:[TRAC][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (uid_obj)->uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_udump(fmt, uid_obj, hid, args...) \
	npu_dump_target("%s:[DUMP][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (uid_obj)->uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_uhealth(fmt, uid_obj, hid, args...) \
	npu_health_target("%s:[HEAL][U%02d]%-*.*s(%4d):" fmt, LOG_TAG(hid), (uid_obj)->uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

/* Printout unique ID, by given value */
#define npu_err_with_uid(fmt, uid, args...) \
	npu_err_target("AIC:[ERR ][U%02d]%-*.*s(%4d):" fmt, uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_warn_with_uid(fmt, uid, args...) \
	npu_warn_target("AIC:[WRN ][U%02d]%-*.*s(%4d):" fmt, uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_info_with_uid(fmt, uid, args...) \
	npu_info_target("AIC:[INFO][U%02d]%-*.*s(%4d):" fmt, uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_notice_with_uid(fmt, uid, args...)	\
	npu_notice_target("AIC:[NOTC][U%02d]%-*.*s(%4d):" fmt, uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_dbg_with_uid(fmt, uid, args...) \
	npu_dbg_target("AIC:[DBG ][U%02d]%-*.*s(%4d):" fmt, uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_trace_with_uid(fmt, uid, args...) \
	npu_trace_target("AIC:[TRAC][U%02d]%-*.*s(%4d):" fmt, uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_dump_with_uid(fmt, uid, args...) \
	npu_dump_target("AIC:[DUMP][U%02d]%-*.*s(%4d):" fmt, uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

#define npu_health_with_uid(fmt, uid, args...) \
	npu_health_target("AIC:[HEAL][U%02d]%-*.*s(%4d):" fmt, uid, LOG_FUNC_LENTH_WITH_ID, LOG_FUNC_LENTH_WITH_ID, __func__, __LINE__, ##args)

/* Printout unique ID and frame ID */
#define npu_uferr(fmt, obj_ptr, hid, args...) \
({	typeof(*obj_ptr) *__pt = (obj_ptr); npu_err_target("%s:[ERR ][U%02d][F%2u]%*.*s(%d):" fmt, LOG_TAG(hid), (__pt)->uid, (__pt)->frame_id, \
							LOG_FUNC_LENTH_WITH_2_ID, LOG_FUNC_LENTH_WITH_2_ID, __func__, __LINE__, ##args); })

#define npu_ufwarn(fmt, obj_ptr, hid, args...) \
({	typeof(*obj_ptr) *__pt = (obj_ptr); npu_warn_target("%s:[WRN ][U%02d][F%2u]%*.*s(%d):" fmt, LOG_TAG(hid), (__pt)->uid, (__pt)->frame_id, \
							LOG_FUNC_LENTH_WITH_2_ID, LOG_FUNC_LENTH_WITH_2_ID, __func__, __LINE__, ##args); })

#define npu_ufinfo(fmt, obj_ptr, hid, args...) \
({	typeof(*obj_ptr) *__pt = (obj_ptr); npu_info_target("%s:[INFO][U%02d][F%2u]%*.*s(%d):" fmt, LOG_TAG(hid), (__pt)->uid, (__pt)->frame_id, \
							LOG_FUNC_LENTH_WITH_2_ID, LOG_FUNC_LENTH_WITH_2_ID, __func__, __LINE__, ##args); })

#define npu_ufnotice(fmt, obj_ptr, hid, args...) \
({	typeof(*obj_ptr) *__pt = (obj_ptr); npu_notice_target("%s:[NOTI][U%02d][F%2u]%*.*s(%d):" fmt, LOG_TAG(hid), (__pt)->uid, (__pt)->frame_id, \
							LOG_FUNC_LENTH_WITH_2_ID, LOG_FUNC_LENTH_WITH_2_ID, __func__, __LINE__, ##args); })

#define npu_ufdbg(fmt, obj_ptr, hid, args...) \
({	typeof(*obj_ptr) *__pt = (obj_ptr); npu_dbg_target("%s:[DBG ][U%02d][F%2u]%*.*s(%d):" fmt, LOG_TAG(hid), (__pt)->uid, (__pt)->frame_id, \
							LOG_FUNC_LENTH_WITH_2_ID, LOG_FUNC_LENTH_WITH_2_ID, __func__, __LINE__, ##args); })

#define npu_uftrace(fmt, obj_ptr, hid, args...) \
({	typeof(*obj_ptr) *__pt = (obj_ptr); npu_trace_target("%s:[TRAC][U%02d][F%2u]%*.*s(%d):" fmt, LOG_TAG(hid), (__pt)->uid, (__pt)->frame_id, \
							LOG_FUNC_LENTH_WITH_2_ID, LOG_FUNC_LENTH_WITH_2_ID, __func__, __LINE__, ##args); })

#define npu_ufdump(fmt, obj_ptr, hid, args...) \
({	typeof(*obj_ptr) *__pt = (obj_ptr); npu_dump_target("%s:[DUMP][U%02d][F%2u]%*.*s(%d):" fmt, LOG_TAG(hid), (__pt)->uid, (__pt)->frame_id, \
							LOG_FUNC_LENTH_WITH_2_ID, LOG_FUNC_LENTH_WITH_2_ID, __func__, __LINE__, ##args); })

#define npu_ufhealth(fmt, obj_ptr, hid, args...) \
({	typeof(*obj_ptr) *__pt = (obj_ptr); npu_health_target("%s:[TRAC][U%02d][F%2u]%*.*s(%d):" fmt, LOG_TAG(hid), (__pt)->uid, (__pt)->frame_id, \
							LOG_FUNC_LENTH_WITH_2_ID, LOG_FUNC_LENTH_WITH_2_ID, __func__, __LINE__, ##args); })


/* DUMP CALLER FUNCTION TRACE */
void dump_call_stack(u32 level);
void session_call_stack(u32 level);
#define DUMP_CALL_STACK \
	do {	\
		npu_dump("(%s)\n", __func__);	\
		dump_call_stack(6);	\
	} while (0)
#define SESSION_CALL_STACK \
	do {	\
		npu_session_log("(%s)\n", __func__);	\
		session_call_stack(6);	\
	} while (0)

/* Exported functions */
int npu_log_probe(struct npu_device *npu_device);
int npu_log_release(struct npu_device *npu_device);
int npu_log_open(struct npu_device *npu_device);
int npu_log_close(struct npu_device *npu_device);
int fw_will_note(size_t len);
int fw_will_note_to_kernel(size_t len);

#if IS_ENABLED(CONFIG_NPU_RTOS_GOVERNOR)
int npu_log_fw_governor_probe(struct npu_device *device);
int npu_log_fw_governor(struct npu_device *device);
#endif

#if IS_ENABLED(CONFIG_NPU_LOG_BUCK_CONTROL)
int npu_log_buck_control_probe(struct npu_device *device);
int npu_log_buck_control(struct npu_device *device);
#endif

extern const struct npu_log_ops npu_log_ops;

#endif /* _NPU_LOG_H_ */

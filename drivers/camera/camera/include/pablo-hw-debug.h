/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos5 SoC series FIMC-IS driver
 *
 *
 * Copyright (c) 2011 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef PABLO_HW_DEBUG_H
#define PABLO_HW_DEBUG_H

#include "pablo-dvfs.h"

struct pablo_hw_dbg_info {
	bool *en;
	u32 instance;
	u32 fcount;
	u32 int_msk[2];
	ulong dma_id;
};

typedef int (*dbg_parser)(char **argv, int argc, struct pablo_hw_dbg_info *dbg_info, char *hw_name);
struct dbg_parser_info {
	char name[NAME_MAX];
	char man[NAME_MAX];
	dbg_parser parser;
};

void hw_dbg_info_init(struct pablo_hw_dbg_info **dbg_info, int dbg_type_num);
void hw_dbg_info_free(struct pablo_hw_dbg_info **dbg_info);
int hw_dbg_set(const char *val, struct pablo_hw_dbg_info *dbg_info,
	       struct dbg_parser_info *dbg_parsers, int dbg_type_num, char *hw_name);
int hw_dbg_get(char *buffer, const size_t buf_size, struct pablo_hw_dbg_info *dbg_info,
	       struct dbg_parser_info *dbg_parsers, int dbg_type_num, char *hw_name);
int hw_dbg_usage(char *buffer, const size_t buf_size, struct dbg_parser_info *dbg_parsers,
		 int dbg_type_num, char *hw_name);
int hw_dbg_is_enabled(struct pablo_hw_dbg_info *dbg_info, int dbg_type_num, int dbg_type);
int _parse_dbg_s_trigger(char **argv, int argc, struct pablo_hw_dbg_info *dbg_info, char *hw_name);

/* Debug Parsers */
#define DBG_S_TRIGGER_PARSER                                                                       \
	{                                                                                          \
		"S_TRIGGER",                                                                       \
		"<instance> <fcount> <int_msk0> <int_msk1> ",                                      \
		_parse_dbg_s_trigger,                                                              \
	}
#define DBG_CR_DUMP_PARSER                                                                         \
	{                                                                                          \
		"CR_DUMP",                                                                         \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_CR_DUMP_ONCE_PARSER                                                                    \
	{                                                                                          \
		"CR_DUMP_ONCE",                                                                    \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_STATE_DUMP_PARSER                                                                      \
	{                                                                                          \
		"STATE_DUMP",                                                                      \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_RTA_DUMP_PARSER                                                                        \
	{                                                                                          \
		"RTA_DUMP",                                                                        \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_S2D_PARSER                                                                             \
	{                                                                                          \
		"S2D",                                                                             \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_S2D_FS_PARSER                                                                          \
	{                                                                                          \
		"S2D_FS",                                                                          \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_S2D_FE_PARSER                                                                          \
	{                                                                                          \
		"S2D_FE",                                                                          \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_APB_DIRECT_PARSER                                                                      \
	{                                                                                          \
		"APB_DIRECT",                                                                      \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_EN_DTP_PARSER                                                                          \
	{                                                                                          \
		"EN_DTP",                                                                          \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_DTP_PARSER                                                                             \
	{                                                                                          \
		"DTP",                                                                             \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_DTP_OTF_IMG_PARSER                                                                     \
	{                                                                                          \
		"DTP_OTF_IMG",                                                                     \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_DTP_OTF_DL_PARSER                                                                      \
	{                                                                                          \
		"DTP_OTF_DL",                                                                      \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_EN_STRGEN_PARSER                                                                       \
	{                                                                                          \
		"EN_STRGEN",                                                                       \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_SKIP_DDK_PARSER                                                                        \
	{                                                                                          \
		"SKIP_DDK",                                                                        \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_SKIP_RTA_PARSER                                                                        \
	{                                                                                          \
		"SKIP_RTA",                                                                        \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_BYPASS_PARSER                                                                          \
	{                                                                                          \
		"BYPASS",                                                                          \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_TNR_PARSER                                                                             \
	{                                                                                          \
		"TNR",                                                                             \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_CHECK_SIZE_PARSER                                                                      \
	{                                                                                          \
		"CHECK_SIZE",                                                                      \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_DUMP_PMIO_PARSER                                                                       \
	{                                                                                          \
		"DUMP_PMIO",                                                                       \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_LOG_LEV_1_PARSER                                                                       \
	{                                                                                          \
		"LOG_LEV_1",                                                                       \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_LOG_LEV_2_PARSER                                                                       \
	{                                                                                          \
		"LOG_LEV_2",                                                                       \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_DEFAULT_CONFIG_PARSER                                                                  \
	{                                                                                          \
		"DEFAULT_CONFIG",                                                                  \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_STAT_HPD_DUMP_PARSER                                                                   \
	{                                                                                          \
		"STAT_HPD_DUMP",                                                                   \
		"",                                                                                \
		NULL,                                                                              \
	}
#define DBG_STAT_VPD_DUMP_PARSER                                                                   \
	{                                                                                          \
		"STAT_VPD_DUMP",                                                                   \
		"",                                                                                \
		NULL,                                                                              \
	}

#endif

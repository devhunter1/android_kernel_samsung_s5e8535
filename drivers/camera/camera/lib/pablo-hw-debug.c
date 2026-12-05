// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos5 SoC series FIMC-IS driver
 *
 * exynos5 fimc-is video functions
 *
 * Copyright (c) 2011 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/module.h>
#include <linux/debugfs.h>
#include <linux/delay.h>
#include <linux/wait.h>
#include <linux/vmalloc.h>

#include "pablo-hw-debug.h"
#include "exynos-is.h"
#include "pablo-binary.h"
#include "pablo-lib.h"
#include "is-video.h"
#include "pablo-blob.h"
#include "pablo-debug-param.h"

void hw_dbg_info_init(struct pablo_hw_dbg_info **dbg_info, int dbg_type_num)
{
	struct pablo_hw_dbg_info *dbg_info_addr;

	dbg_info_addr = pablo_zalloc(sizeof(struct pablo_hw_dbg_info), GFP_KERNEL);
	if (!dbg_info_addr) {
		err("Fail to allocate dbg_info!");
		goto err_alloc;
	}

	dbg_info_addr->instance = 0;
	dbg_info_addr->fcount = 0;
	dbg_info_addr->int_msk[0] = 0;
	dbg_info_addr->int_msk[1] = 0;

	dbg_info_addr->en = pablo_zalloc(sizeof(bool) * dbg_type_num, GFP_KERNEL);

	if (!dbg_info_addr->en) {
		err("Fail to allocate dbg_info.en!");
		goto err_alloc;
	}

	dbg_info_addr->en[HW_DBG_NONE] = false;
	*dbg_info = dbg_info_addr;

	return;

err_alloc:
	if (dbg_info_addr)
		pablo_free(dbg_info_addr);
}
EXPORT_SYMBOL(hw_dbg_info_init);

void hw_dbg_info_free(struct pablo_hw_dbg_info **dbg_info)
{
	if (!(*dbg_info))
		return;

	if ((*dbg_info)->en) {
		pablo_free((*dbg_info)->en);
		(*dbg_info)->en = NULL;
	}

	if (*dbg_info) {
		pablo_free(*dbg_info);
		*dbg_info = NULL;
	}
}
EXPORT_SYMBOL(hw_dbg_info_free);

int hw_dbg_set(const char *val, struct pablo_hw_dbg_info *dbg_info,
	       struct dbg_parser_info *dbg_parsers, int dbg_type_num, char *hw_name)
{
	int ret = 0, argc = 0;
	char **argv;
	u32 dbg_type, en, arg_i = 0;

	argv = argv_split(GFP_KERNEL, val, &argc);
	if (!argv) {
		err("[DBG_%s] No argument!", hw_name);
		return -EINVAL;
	} else if (argc < 2) {
		err("[DBG_%s] Too short argument!", hw_name);
		goto func_exit;
	}

	ret = kstrtouint(argv[arg_i++], 0, &dbg_type);
	if (ret || !dbg_type || dbg_type >= dbg_type_num) {
		err("[DBG_%s] Invalid dbg_type %u ret %d", hw_name, dbg_type, ret);
		goto func_exit;
	}

	ret = kstrtouint(argv[arg_i++], 0, &en);
	if (ret) {
		err("[DBG_%s] Invalid en %u ret %d", hw_name, en, ret);
		goto func_exit;
	}

	dbg_info->en[dbg_type] = en;
	info("[DBG_%s] %s[%s]\n", hw_name, dbg_parsers[dbg_type].name,
	     GET_EN_STR(dbg_info->en[dbg_type]));

	argc = (argc > arg_i) ? (argc - arg_i) : 0;

	if (argc && dbg_parsers[dbg_type].parser &&
	    dbg_parsers[dbg_type].parser(&argv[arg_i], argc, dbg_info, hw_name)) {
		err("[DBG_%s] Failed to %s", hw_name, dbg_parsers[dbg_type].name);
		goto func_exit;
	}

func_exit:
	argv_free(argv);

	return ret;
}
EXPORT_SYMBOL(hw_dbg_set);

int hw_dbg_get(char *buffer, const size_t buf_size, struct pablo_hw_dbg_info *dbg_info,
	       struct dbg_parser_info *dbg_parsers, int dbg_type_num, char *hw_name)
{
	int ret;
	u32 dbg_type;

	const char *get_msg = "= %s DEBUG Configuration =====================\n"
			      "  Current Trigger Point:\n"
			      "    - instance %d\n"
			      "    - fcount %d\n"
			      "    - int0_msk 0x%08x int1_msk 0x%08x\n"
			      "================================================\n";

	ret = scnprintf(buffer, buf_size, get_msg, hw_name, dbg_info->instance, dbg_info->fcount,
			dbg_info->int_msk[0], dbg_info->int_msk[1]);

	for (dbg_type = 1; dbg_type < dbg_type_num; dbg_type++)
		ret += scnprintf(buffer + ret, buf_size - ret, "  - %15s[%3s]\n",
				 dbg_parsers[dbg_type].name, GET_EN_STR(dbg_info->en[dbg_type]));

	ret += scnprintf(buffer + ret, buf_size - ret,
			 "================================================\n");

	return ret;
}
EXPORT_SYMBOL(hw_dbg_get);

int hw_dbg_usage(char *buffer, const size_t buf_size, struct dbg_parser_info *dbg_parsers,
		 int dbg_type_num, char *hw_name)
{
	int ret;
	u32 dbg_type;

	ret = scnprintf(buffer, buf_size, "[value] string value, %s debug features\n", hw_name);
	for (dbg_type = 1; dbg_type < dbg_type_num; dbg_type++)
		ret += scnprintf(buffer + ret, buf_size - ret,
				 "  - %15s: echo %d <en> %s> debug_%s\n",
				 dbg_parsers[dbg_type].name, dbg_type, dbg_parsers[dbg_type].man,
				 hw_name);

	return ret;
}
EXPORT_SYMBOL(hw_dbg_usage);

int _parse_dbg_s_trigger(char **argv, int argc, struct pablo_hw_dbg_info *dbg_info, char *hw_name)
{
	int ret;
	u32 instance, fcount, int_msk0, int_msk1;

	if (argc != 4) {
		err("[DBG_%s] Invalid arguments! %d", hw_name, argc);
		return -EINVAL;
	}

	ret = kstrtouint(argv[0], 0, &instance);
	if (ret) {
		err("[DBG_%s] Invalid instance %d ret %d", hw_name, instance, ret);
		return -EINVAL;
	}

	ret = kstrtouint(argv[1], 0, &fcount);
	if (ret) {
		err("[DBG_%s] Invalid fcount %d ret %d", hw_name, fcount, ret);
		return -EINVAL;
	}

	ret = kstrtouint(argv[2], 0, &int_msk0);
	if (ret) {
		err("[DBG_%s] Invalid int_msk0 %d ret %d", hw_name, int_msk0, ret);
		return -EINVAL;
	}

	ret = kstrtouint(argv[3], 0, &int_msk1);
	if (ret) {
		err("[DBG_%s] Invalid int_msk1 %d ret %d", hw_name, int_msk1, ret);
		return -EINVAL;
	}

	dbg_info->instance = instance;
	dbg_info->fcount = fcount;
	dbg_info->int_msk[0] = int_msk0;
	dbg_info->int_msk[1] = int_msk1;

	info("[DBG_%s] S_TRIGGER:[I%d][F%d] INT0 0x%08x INT1 0x%08x\n", hw_name, dbg_info->instance,
	     dbg_info->fcount, dbg_info->int_msk[0], dbg_info->int_msk[1]);

	return 0;
}
EXPORT_SYMBOL(_parse_dbg_s_trigger);

int hw_dbg_is_enabled(struct pablo_hw_dbg_info *dbg_info, int dbg_type_num, int dbg_type)
{
	if (!dbg_type || dbg_type >= dbg_type_num)
		return -EINVAL;

	return dbg_info->en[dbg_type];
}
EXPORT_SYMBOL(hw_dbg_is_enabled);

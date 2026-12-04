// SPDX-License-Identifier: GPL-2.0-only
/* dcpu_dbg.h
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
#define dcpu_fmt(fmt) "DCPU: " fmt
#define dcpu_err(fmt, ...)													  \
	do {																   \
		if (dcpu_log_level >= 3) {									  \
			pr_err(dcpu_fmt(fmt), ##__VA_ARGS__);				   \
		}															  \
	} while (0)

#define dcpu_warn(fmt, ...)													 \
	do {																   \
		if (dcpu_log_level >= 4) {									  \
			pr_warn(dcpu_fmt(fmt), ##__VA_ARGS__);				  \
		}															  \
	} while (0)

#define dcpu_info(fmt, ...)													 \
	do {																   \
		if (dcpu_log_level >= 6)										\
			pr_info(dcpu_fmt(fmt), ##__VA_ARGS__);				  \
	} while (0)

#define dcpu_dbg(fmt, ...)													  \
	do {																   \
		if (dcpu_log_level >= 7)										\
			pr_info(dcpu_fmt(fmt), ##__VA_ARGS__);				  \
	} while (0)


#define NULL_CHECK(val)														\
	ERR_OR_NULL_CHECK_MSG(val, "%s %d invalid argument\n", __func__,	   \
				__LINE__)

#define ERR_OR_NULL_CHECK_MSG(val, fmt, ...)								   \
	do {																   \
		if (IS_ERR_OR_NULL(val)) {									 \
			pr_err(dcpu_fmt("%s %d " fmt), __func__, __LINE__,	  \
					##__VA_ARGS__);								 \
			return -EINVAL;										\
		}															  \
	} while (0)

#define ERR_CHECK(val)														 \
	ERR_CHECK_MSG(val, "%s %d invalid parameter\n", __func__, __LINE__)

#define ERR_CHECK_MSG(val, fmt, ...)										   \
	do {																   \
		if (val < 0) {												 \
			pr_err(dcpu_fmt("%s %d " fmt), __func__, __LINE__,	  \
					##__VA_ARGS__);								 \
			return -EINVAL;										\
		}															  \
	} while (0)

/*******************************************************
 ****************** Extern Variables *******************
 *******************************************************/
extern int dcpu_log_level;

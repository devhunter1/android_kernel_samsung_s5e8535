/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef PABLO_STREAM_INFO_H
#define PABLO_STREAM_INFO_H

#define SUPPORT_PAGE_NUM_MAX 12
#define STREAM_BUF_SIZE_MAX  (SUPPORT_PAGE_NUM_MAX * PAGE_SIZE)

int pablo_make_stream_info_json(char *buffer, size_t buf_size, u32 stream_id, bool with_ip_info);
int pablo_make_hw_ip_info_json(char *buffer, size_t buf_size, u32 stream_id, u32 group_id);

#endif /* PABLO_STREAM_INFO_H */

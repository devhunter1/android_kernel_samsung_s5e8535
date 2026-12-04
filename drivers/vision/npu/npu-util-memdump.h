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

struct npu_system;
struct npu_device;
int npu_util_memdump_probe(struct npu_system *system);
int npu_util_memdump_open(struct npu_system *system);
int npu_util_memdump_close(struct npu_system *system);
int npu_util_dump_handle_error_k(struct npu_device *device, char *err_msg);
void npu_util_dump_handle_nrespone(struct npu_system *system, char *err_msg, u32 uid, bool need_lock);

/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/base/apv_mem_manager.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_MEM_MANAGER_H
#define __APV_MEM_MANAGER_H __FILE__

#include <linux/device.h>

#include "apv_special_buf.h"

#define APV_FW_NAME "apv_fw.bin"
#define APV_FW_BUF_NAME "APV"
#define APV_COMMON_CONTEXT_BUF_NAME "APV common context"
#define APV_INSTANCE_CONTEXT_BUF_NAME "APV instance context"

typedef struct apv_mem_management_table {
	unsigned int reserved_start;
	unsigned int dma_bit_mask;

	unsigned int iova_threshold;

	unsigned int memlog_size;
	unsigned int memlog_sfr_size;
} apv_mem_management_table;

typedef struct apv_mem_manager {
	apv_mem_management_table *mem_mgnt_table;

	struct device *device;
	struct iommu_domain	*domain;
	struct gen_pool *iova_pool;
} apv_mem_manager;

int apv_mem_manager_probe(apv_mem_manager *mm, struct device *device,
	struct iommu_domain	*domain, apv_mem_management_table *table);
void apv_mem_manager_remove(apv_mem_manager *mm);

/*
 * These alloc/release functions should be spinlock free.
 */
int apv_alloc_common_context(apv_mem_manager *mm, apv_special_buf *buf);
int apv_release_common_context(apv_mem_manager *mm, apv_special_buf *buf);

int apv_alloc_instance_context(apv_mem_manager *mm, apv_special_buf *buf);
int apv_release_instance_context(apv_mem_manager *mm, apv_special_buf *buf);

int apv_alloc_scratch_buffer(apv_mem_manager *mm, apv_special_buf *buf, size_t s);
int apv_release_scratch_buffer(apv_mem_manager *mm, apv_special_buf *buf);

int apv_alloc_tile_strm_buffer(apv_mem_manager *mm, apv_special_buf *buf, size_t s);
int apv_release_tile_strm_buffer(apv_mem_manager *mm, apv_special_buf *buf);

int apv_alloc_tile_strm_size_info_buffer(apv_mem_manager *mm, apv_special_buf *buf, size_t s);
int apv_release_tile_strm_size_info_buffer(apv_mem_manager *mm, apv_special_buf *buf);

int apv_alloc_metadata_buffer(apv_mem_manager *mm, apv_special_buf *buf, size_t s);
int apv_release_metadata_buffer(apv_mem_manager *mm, apv_special_buf *buf);

int apv_alloc_firmware(apv_mem_manager *mm, apv_special_buf *buf);
int apv_load_firmware(apv_mem_manager *mm, apv_special_buf *buf);
int apv_release_firmware(apv_mem_manager *mm, apv_special_buf *buf);

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
int apv_verify_fw(apv_special_buf *fw_buf, unsigned int fw_size);
int apv_release_verify_fw(apv_special_buf *fw_buf);
#endif

#endif /* __APV_MEM_MANAGER_H */

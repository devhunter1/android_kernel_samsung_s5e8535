// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/base/apv_mem_manager.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/firmware.h>
#include <linux/iommu.h>
#include <linux/samsung/samsung-iommu.h>
#include <linux/genalloc.h>

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
#include <soc/samsung/exynos/exynos-s2mpu.h>
#endif

#include "apv_mem_manager.h"

#include "helper/apv_debug.h"

#define CODEC_COMMON_CONTEXT_MEM_SIZE PAGE_ALIGN(0x19000) /* 100KB */
#define INSTANCE_CONTEXT_MEM_SIZE PAGE_ALIGN(0x11800) /* 70KB */
#define FIRMWARE_CODE_MEM_SIZE PAGE_ALIGN(0x104000) /* 1MB + 16KB */

static int __apv_iommu_map_firmware(apv_special_buf *buf, struct device *device,
	struct iommu_domain	*domain)
{
	struct device_node *node = device->of_node;
	dma_addr_t reserved_base;
	const __be32 *prop;

	apv_debug_enter();

	prop = of_get_property(node, "samsung,iommu-reserved-map", NULL);
	if (!prop) {
		dev_err(device, "No reserved F/W dma area\n");
		apv_debug_leave();
		return -ENOENT;
	}

	if (buf->buftype == APVBUF_FIRMWARE) {
		reserved_base = of_read_number(prop + of_n_addr_cells(node) +
				of_n_size_cells(node), of_n_addr_cells(node));
	} else {
		dev_err(device, "Wrong firmware buftype %d\n", buf->buftype);
		apv_debug_leave();
		return -EINVAL;
	}

	if (!reserved_base) {
		dev_err(device, "There is no firmware reserved_base\n");
		apv_debug_leave();
		return -ENOMEM;
	}

	buf->map_size = iommu_map_sg(domain, reserved_base,
			buf->sgt->sgl, buf->sgt->orig_nents,
			IOMMU_READ | IOMMU_WRITE, GFP_KERNEL);
	if (!buf->map_size) {
		dev_err(device, "Failed to map iova (err VA: %#llx, PA: %#llx)\n",
				reserved_base, buf->paddr);
		apv_debug_leave();
		return -ENOMEM;
	}

	buf->daddr = reserved_base;
	dev_info(device, "[APV] FW base address: %#llx\n", buf->daddr);

	apv_debug_leave();
	return 0;
}

static struct gen_pool *__apv_iova_pool_init(struct device *device, unsigned int reserved_start)
{
	struct device_node *node = device->of_node;
	struct gen_pool *iova_pool;
	dma_addr_t reserved_base;
	const __be32 *prop;
	size_t reserved_size;
	int n_addr_cells = of_n_addr_cells(node);
	int n_size_cells = of_n_size_cells(node);
	int n_all_cells = n_addr_cells + n_size_cells;
	int i, cnt, ret, found = 0;
	char name[10];

	apv_debug_enter();

	snprintf(name, sizeof(name), "APV");
	iova_pool = devm_gen_pool_create(device, PAGE_SHIFT, -1, name);
	if (IS_ERR(iova_pool)) {
		dev_err(device, "failed to create APV IOVA gen pool\n");
		goto err_init;
	}

	prop = of_get_property(node, "samsung,iommu-reserved-map", &cnt);
	if (!prop) {
		dev_err(device, "No reserved F/W dma area\n");
		goto err_init;
	}

	cnt /= sizeof(unsigned int);
	if (cnt % n_all_cells != 0) {
		dev_err(device, "Invalid number(%d) of values\n", cnt);
		goto err_init;
	}

	for (i = 0; i < cnt; i += n_all_cells) {
		reserved_base = of_read_number(prop + i, n_addr_cells);
		reserved_size = of_read_number(prop + i + n_addr_cells, n_size_cells);
		if (reserved_base == reserved_start) {
			found = 1;
			break;
		}
	}

	if (!found) {
		dev_err(device, "failed to search for reserved address %#x\n",
				reserved_start);
		goto err_init;
	}

	ret = gen_pool_add(iova_pool, reserved_base, reserved_size, -1);
	if (ret) {
		dev_err(device, "failed to set address range of APV IOVA pool (ret: %d)\n", ret);
		goto err_init;
	}
	dev_info(device, "[POOL] Add APV iova ranges %#llx ++ %#zx\n",
					reserved_base, reserved_size);

	apv_debug_leave();
	return iova_pool;

err_init:
	apv_debug_leave();
	return 0;
}

static void __apv_iova_pool_free(apv_special_buf *buf, unsigned int reserved_start,
	struct gen_pool *iova_pool, struct iommu_domain	*domain)
{
	apv_debug_enter();

	/* Project that do not support iova reservation */
	if (!reserved_start) {
		apv_debug_leave();
		return;
	}

	if (!buf->iova) {
		apv_debug(4, "[POOL] There is no reserved iova for %s\n", buf->name);
		apv_debug_leave();
		return;
	}

	if (buf->map_size)
		iommu_unmap(domain, buf->daddr, buf->map_size);

	gen_pool_free(iova_pool, buf->daddr, buf->map_size);

	apv_debug(4, "[POOL] FREE: %s iova: %#llx ++ %#zx, %zu/%zu (avail/total KB)\n",
		buf->name, buf->daddr, buf->map_size,
		gen_pool_avail(iova_pool) / 1024, gen_pool_size(iova_pool) / 1024);

	buf->daddr = buf->iova;
	buf->iova = 0;

	apv_debug_leave();
}

static int __apv_iova_pool_alloc(apv_special_buf *buf, unsigned int reserved_start,
	struct gen_pool *iova_pool, struct iommu_domain	*domain)
{
	size_t size;

	apv_debug_enter();

	/* Project that do not support iova reservation */
	if (!reserved_start) {
		apv_debug_leave();
		return 0;
	}

	if (!iova_pool) {
		apv_err("there is no iova pool\n");
		apv_debug_leave();
		return -ENOMEM;
	}

	buf->iova = buf->daddr;
	buf->daddr = gen_pool_alloc(iova_pool, buf->map_size);
	if (buf->daddr == 0) {
		buf->daddr = buf->iova;
		buf->iova = 0;
		apv_err("[POOL] failed alloc %s iova. %zu/%zu (avail/total KB)\n",
			buf->name, gen_pool_avail(iova_pool) / 1024, gen_pool_size(iova_pool) / 1024);
		apv_debug_leave();
		return -ENOMEM;
	}

	apv_debug(4, "[POOL] ALLOC: %s iova: %#llx ++ %#zx, %zu/%zu (avail/total KB)\n",
		buf->name, buf->daddr, buf->map_size, gen_pool_avail(iova_pool) / 1024,
		gen_pool_size(iova_pool) / 1024);

	size = iommu_map_sg(domain, buf->daddr, buf->sgt->sgl, buf->sgt->orig_nents,
		IOMMU_READ|IOMMU_WRITE, GFP_KERNEL);
	if (!size || (size != buf->map_size)) {
		apv_err("[POOL] Failed to map %s iova %#llx (map size: %zu)\n",
			buf->name, buf->daddr, size);
		__apv_iova_pool_free(buf, reserved_start, iova_pool, domain);
		apv_debug_leave();
		return -ENOMEM;
	}

	apv_debug(4, "[POOL] MAP: %s iova size: %zu(%#zx)\n",
			buf->name, buf->map_size, buf->map_size);

	apv_debug_leave();
	return 0;
}

int apv_mem_manager_probe(apv_mem_manager *mm, struct device *device,
	struct iommu_domain	*domain, apv_mem_management_table *table)
{
	int ret = 0;

	apv_debug_enter();

	mm->mem_mgnt_table = table;

	mm->device = device;
	mm->domain = domain;
	mm->iova_pool = __apv_iova_pool_init(device, mm->mem_mgnt_table->reserved_start);

	if (mm->iova_pool)
		ret = 0;
	else
		ret = -1;

	apv_debug_leave();
	return ret;
}

void apv_mem_manager_remove(apv_mem_manager *mm)
{
}

int apv_alloc_common_context(apv_mem_manager *mm, apv_special_buf *buf)
{
	apv_debug_enter();

	buf->buftype = APVBUF_NORMAL;
	buf->size = CODEC_COMMON_CONTEXT_MEM_SIZE;
	snprintf(buf->name, APV_NUM_SPECIAL_BUF_NAME, APV_COMMON_CONTEXT_BUF_NAME);

	apv_debug_enter();

	if (apv_get_special_buf(buf, mm->device)) {
		dev_err(mm->device, "common context buf allocation is failed\n");
		apv_debug_leave();
		return -ENOMEM;
	}

	if (__apv_iova_pool_alloc(buf, mm->mem_mgnt_table->reserved_start, mm->iova_pool, mm->domain)) {
		dev_err(mm->device, "[POOL] failed to get iova\n");
		apv_release_common_context(mm, buf);
		apv_debug_leave();
		return -ENOMEM;
	}

	apv_debug_leave();
	return 0;
}

int apv_release_common_context(apv_mem_manager *mm, apv_special_buf *buf)
{
	int ret = 0;

	apv_debug_enter();

	__apv_iova_pool_free(buf, mm->mem_mgnt_table->reserved_start, mm->iova_pool, mm->domain);

	ret = apv_cleanup_special_buf(buf);

	apv_debug_leave();
	return ret;
}

int apv_alloc_instance_context(apv_mem_manager *mm, apv_special_buf *buf)
{
	apv_debug_enter();

	buf->buftype = APVBUF_NORMAL;
	buf->size = INSTANCE_CONTEXT_MEM_SIZE;
	snprintf(buf->name, APV_NUM_SPECIAL_BUF_NAME, APV_INSTANCE_CONTEXT_BUF_NAME);

	apv_debug_enter();

	if (apv_get_special_buf(buf, mm->device)) {
		dev_err(mm->device, "instance context buf allocation is failed\n");
		apv_debug_leave();
		return -ENOMEM;
	}

	if (__apv_iova_pool_alloc(buf, mm->mem_mgnt_table->reserved_start, mm->iova_pool, mm->domain)) {
		dev_err(mm->device, "[POOL] failed to get iova\n");
		apv_release_instance_context(mm, buf);
		apv_debug_leave();
		return -ENOMEM;
	}

	apv_debug_leave();
	return 0;
}

int apv_release_instance_context(apv_mem_manager *mm, apv_special_buf *buf)
{
	int ret = 0;

	apv_debug_enter();

	__apv_iova_pool_free(buf, mm->mem_mgnt_table->reserved_start, mm->iova_pool, mm->domain);

	ret = apv_cleanup_special_buf(buf);

	apv_debug_leave();
	return ret;
}

int apv_alloc_scratch_buffer(apv_mem_manager *mm, apv_special_buf *buf, size_t s)
{
	apv_debug_enter();

	buf->buftype = APVBUF_NORMAL;
	buf->size = s;
	snprintf(buf->name, APV_NUM_SPECIAL_BUF_NAME, "APV scratch buffer");

	apv_debug(4, "scratch buf allocation: size = %zu\n", buf->size);

	if (apv_get_special_buf(buf, mm->device)) {
		dev_err(mm->device, "scratch buf allocation is failed\n");
		apv_debug_leave();
		return -ENOMEM;
	}

	if (__apv_iova_pool_alloc(buf, mm->mem_mgnt_table->reserved_start, mm->iova_pool, mm->domain)) {
		dev_err(mm->device, "[POOL] failed to get iova\n");
		apv_release_scratch_buffer(mm, buf);
		apv_debug_leave();
		return -ENOMEM;
	}

	apv_debug_leave();
	return 0;
}

int apv_release_scratch_buffer(apv_mem_manager *mm, apv_special_buf *buf)
{
	int ret = 0;

	apv_debug_enter();

	__apv_iova_pool_free(buf, mm->mem_mgnt_table->reserved_start, mm->iova_pool, mm->domain);

	ret = apv_cleanup_special_buf(buf);

	apv_debug_leave();
	return ret;
}

int apv_alloc_tile_strm_buffer(apv_mem_manager *mm, apv_special_buf *buf, size_t s)
{
	apv_debug_enter();

	buf->buftype = APVBUF_NORMAL;
	buf->size = s;
	snprintf(buf->name, APV_NUM_SPECIAL_BUF_NAME, "APV Tile buffer");

	apv_debug(4, "tile stream buf allocation: size = %zu\n", buf->size);

	if (apv_get_special_buf(buf, mm->device)) {
		dev_err(mm->device, "tile stream buf allocation is failed\n");
		apv_debug_leave();
		return -ENOMEM;
	}

	if (__apv_iova_pool_alloc(buf, mm->mem_mgnt_table->reserved_start, mm->iova_pool, mm->domain)) {
		dev_err(mm->device, "[POOL] failed to get iova\n");
		apv_release_tile_strm_buffer(mm, buf);
		apv_debug_leave();
		return -ENOMEM;
	}

	apv_debug_leave();
	return 0;
}

int apv_release_tile_strm_buffer(apv_mem_manager *mm, apv_special_buf *buf)
{
	int ret = 0;

	apv_debug_enter();

	__apv_iova_pool_free(buf, mm->mem_mgnt_table->reserved_start, mm->iova_pool, mm->domain);

	ret = apv_cleanup_special_buf(buf);

	buf->buftype = APVBUF_INVALID;
	buf->size = 0;

	apv_debug_leave();
	return ret;
}

int apv_alloc_tile_strm_size_info_buffer(apv_mem_manager *mm, apv_special_buf *buf, size_t s)
{
	apv_debug_enter();

	buf->buftype = APVBUF_NORMAL;
	buf->size = s;
	snprintf(buf->name, APV_NUM_SPECIAL_BUF_NAME, "APV Tile info buffer");

	apv_debug(4, "tile stream size info buf allocation: size = %zu\n", buf->size);

	if (apv_get_special_buf(buf, mm->device)) {
		dev_err(mm->device, "tile stream size info buf allocation is failed\n");
		apv_debug_leave();
		return -ENOMEM;
	}

	if (__apv_iova_pool_alloc(buf, mm->mem_mgnt_table->reserved_start, mm->iova_pool, mm->domain)) {
		dev_err(mm->device, "[POOL] failed to get iova\n");
		apv_release_tile_strm_size_info_buffer(mm, buf);
		apv_debug_leave();
		return -ENOMEM;
	}

	apv_debug_leave();
	return 0;
}

int apv_release_tile_strm_size_info_buffer(apv_mem_manager *mm, apv_special_buf *buf)
{
	int ret = 0;

	apv_debug_enter();

	__apv_iova_pool_free(buf, mm->mem_mgnt_table->reserved_start, mm->iova_pool, mm->domain);

	ret = apv_cleanup_special_buf(buf);

	buf->buftype = APVBUF_INVALID;
	buf->size = 0;

	apv_debug_leave();
	return ret;
}

int apv_alloc_metadata_buffer(apv_mem_manager *mm, apv_special_buf *buf, size_t s)
{
	apv_debug_enter();

	buf->buftype = APVBUF_NORMAL;
	buf->size = s;
	snprintf(buf->name, APV_NUM_SPECIAL_BUF_NAME, "APV Metadata buffer");

	apv_debug(4, "metadata buf allocation: size = %zu\n", buf->size);

	if (apv_get_special_buf(buf, mm->device)) {
		dev_err(mm->device, "metadata buf allocation is failed\n");
		apv_debug_leave();
		return -ENOMEM;
	}

	if (__apv_iova_pool_alloc(buf, mm->mem_mgnt_table->reserved_start, mm->iova_pool, mm->domain)) {
		dev_err(mm->device, "[POOL] failed to get iova\n");
		apv_release_metadata_buffer(mm, buf);
		apv_debug_leave();
		return -ENOMEM;
	}

	apv_debug_leave();
	return 0;
}

int apv_release_metadata_buffer(apv_mem_manager *mm, apv_special_buf *buf)
{
	int ret = 0;

	apv_debug_enter();

	__apv_iova_pool_free(buf, mm->mem_mgnt_table->reserved_start, mm->iova_pool, mm->domain);

	ret = apv_cleanup_special_buf(buf);

	apv_debug_leave();
	return ret;
}

int apv_alloc_firmware(apv_mem_manager *mm, apv_special_buf *buf)
{
	apv_debug_enter();

	buf->buftype = APVBUF_FIRMWARE;
	buf->size = FIRMWARE_CODE_MEM_SIZE;
	snprintf(buf->name, APV_NUM_SPECIAL_BUF_NAME, APV_FW_BUF_NAME);

	if (apv_get_special_buf(buf, mm->device)) {
		dev_err(mm->device, "firmware allocation is failed\n");
		apv_debug_leave();
		return -ENOMEM;
	}

	if (__apv_iommu_map_firmware(buf, mm->device, mm->domain)) {
		dev_err(mm->device, "firmware dva reservation is failed\n");
		apv_debug_leave();
		return -ENOMEM;
	}

	apv_debug_leave();
	return 0;
}

int apv_load_firmware(apv_mem_manager *mm, apv_special_buf *buf)
{
	struct firmware *fw_blob;
	size_t fw_mem_size;
	int fw_size, err;

	apv_debug_enter();

	fw_mem_size = FIRMWARE_CODE_MEM_SIZE;

	err = request_firmware((const struct firmware **)&fw_blob, APV_FW_NAME, mm->device);

	if (err != 0) {
		release_firmware(fw_blob);
		dev_err(mm->device, "request_firmware is failed\n");
		apv_debug_leave();
		return -EINVAL;
	}

	if (fw_blob->size > fw_mem_size) {
		release_firmware(fw_blob);
		dev_err(mm->device, "fb_blob->size(%zu) > firmware_mem_size(%zu)\n", fw_blob->size, fw_mem_size);
		apv_debug_leave();
		return -ENOMEM;
	}

	if (buf->sgt == NULL || buf->daddr == 0) {
		release_firmware(fw_blob);
		dev_err(mm->device, "buf->sgt or buf->daddr is null\n");
		apv_debug_leave();
		return -EINVAL;
	}

	memset((buf->vaddr + fw_blob->size), 0, (fw_mem_size - fw_blob->size));
	memcpy(buf->vaddr, fw_blob->data, fw_blob->size);

	apv_debug(2, "FW is loaded, size(%zu), mem_size(%zu)\n", fw_blob->size, fw_mem_size);

	dma_sync_sgtable_for_device(mm->device, buf->sgt, DMA_TO_DEVICE);
	fw_size = fw_blob->size;
	release_firmware(fw_blob);

	apv_debug_leave();
	return fw_size;
}

int apv_release_firmware(apv_mem_manager *mm, apv_special_buf *buf)
{
	int ret = 0;

	apv_debug_enter();

	if (buf->daddr)
		iommu_unmap(mm->domain, buf->daddr, buf->map_size);

	ret = apv_cleanup_special_buf(buf);

	apv_debug_leave();
	return ret;
}

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
int apv_verify_fw(apv_special_buf *fw_buf, unsigned int fw_size)
{
	uint64_t ret64 = 0;

	apv_debug_enter();

	/*
	 * Request F/W verification. This must be requested after power on.
	 * The normal firmware name should be "APV" for S2MPU
	 */
	ret64 = exynos_verify_subsystem_fw(fw_buf->name, 0, fw_buf->paddr, fw_size, fw_buf->size);
	if (ret64) {
		apv_err("Failed F/W verification, ret=%llu\n", ret64);
		apv_debug_leave();
		return -EIO;
	}

	ret64 = exynos_request_fw_stage2_ap(fw_buf->name);
	if (ret64) {
		apv_err("Failed F/W verification to S2MPU, ret=%llu\n", ret64);
		apv_debug_leave();
		return -EIO;
	}

	apv_debug_leave();
	return ret64;
}

int apv_release_verify_fw(apv_special_buf *fw_buf)
{
	uint64_t ret64 = 0;

	apv_debug_enter();

	/* release the permission for fw region */
	ret64 = exynos_s2mpu_release_fw_stage2_ap(fw_buf->name, 0);

	apv_debug(2, "[F/W] release verify fw\n");

	apv_debug_leave();
	return ret64;
}
#endif

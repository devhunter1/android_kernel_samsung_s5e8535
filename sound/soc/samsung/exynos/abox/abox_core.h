/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * ALSA SoC - Samsung Abox Core driver
 *
 * Copyright (c) 2018 Samsung Electronics Co. Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __SND_SOC_ABOX_CORE_H
#define __SND_SOC_ABOX_CORE_H

#define FIRMWARE_MAX SZ_4

enum abox_core_type { CA7, CA32, TYPE_COUNT };
enum abox_core_area { SRAM, DRAM, AUDSP_DRAM };

struct abox_core_firmware {
	const struct firmware *firmware;
	const char *name;
	enum abox_core_area area;
	unsigned int offset;
	/* Exynos Image Loader */
	bool code_signed;
	unsigned int fw_id;
};

struct abox_core {
	struct list_head list;
	struct device *dev;
	int id;
	enum abox_core_type type;
	u32 __iomem *gpr;
	u32 __iomem *status;
	int gpr_count;
	unsigned int pmu_power[OFFSET_MASK];
	unsigned int pmu_enable[OFFSET_MASK];
	unsigned int pmu_standby[OFFSET_MASK];
	unsigned int sys_standby[OFFSET_MASK];
	struct abox_core_firmware fw[FIRMWARE_MAX];
};

static const char * const abox_core_type_name[] = {
	[CA7] = "CA7",
	[CA32] = "CA32",
	[TYPE_COUNT] = NULL,
};

/**
 * abox cores status check
 */
extern bool abox_core_status(void);

/**
 * flush caches for abox cores
 */
extern void abox_core_flush(void);

/**
 * power abox cores on or off
 * @param[in]	on	1 for on, 0 for off
 */
extern void abox_core_power(int on);

/**
 * enable abox cores
 * @param[in]	enable	1 for enable, 0 for disable
 */
extern void abox_core_enable(int enable);

/**
 * wait for standby
 * @return		0 or error code
 */
extern int abox_core_standby(void);

/**
 * print gpr values from gpr dump sfr to kernel log
 */
extern void abox_core_print_gpr(void);

/**
 * print gpr values from dump to kernel log
 * @param[in]	dump	address of gpr dump
 */
extern void abox_core_print_gpr_dump(unsigned int *dump);

/**
 * print gpr values from dump to kernel log
 * @param[in]	tgt	address of target buffer
 */
extern void abox_core_dump_gpr(unsigned int *tgt);

/**
 * print gpr values from dump to kernel log
 * @param[in]	tgt	address of target buffer
 * @param[in]	dump	address of gpr dump
 */
extern void abox_core_dump_gpr_dump(unsigned int *tgt, unsigned int *dump);

/**
 * print gpr values from gpr dump sfr to buffer
 * @param[in]	buf	buffer to print gpr
 * @return		number of characters written into @buf
 */
extern int abox_core_show_gpr(char *buf);

/**
 * verify firmware
 */
extern int abox_core_verify_fw(struct device *dev, struct abox_core_firmware *fw,
		phys_addr_t fw_phys_base, size_t fw_bin_size, size_t fw_mem_size,
		const char* subsystem);

/**
 * download firmware
 * @return		error code
 */
extern int abox_core_download_firmware(void);

/**
 * change firmware
 */
extern void abox_core_change_firmware(void);

/**
 * parse firmware information from device tree
 */
extern int abox_core_of_parse_firmware(struct device_node *np,
		struct abox_core_firmware *fw);


#endif /* __SND_SOC_ABOX_CORE_H */

/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * ALSA SoC - Samsung Abox AUDSP driver
 *
 * Copyright (c) 2024 Samsung Electronics Co. Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __SND_SOC_ABOX_AUDSP_H
#define __SND_SOC_ABOX_AUDSP_H

#include "abox.h"
#include "abox_core.h"

#define AUDSP_TCM_SIZE		SZ_512K
#define AUDSP_ITCM_SIZE		SZ_256K
#define AUDSP_DTCM_SIZE		SZ_256K
#define AUDSP_MODEL_SIZE	0x400000

#define IOVA_DRAM_FIRMWARE_AUDSP		(0x20000000)
#define IOVA_DRAM_FIRMWARE_AUDSP_MODEL		(0x30000000)
#define IOVA_DRAM_FIRMWARE_PARA_AUDSP		(0x40000000)

#define AUDSP_MAILBOX_ISSR0		0x0100
#define AUDSP_MAILBOX_ISSR1		0x0104

#define AUDSP_SOC_VERSION(m, n, r) (((m) << 16) | ((n) << 8) | (r))
#define AUDSP_FLD(name) (GENMASK32(AUDSP_##name##_H, AUDSP_##name##_L))
#define AUDSP_FLD_X(name, x) (GENMASK32(AUDSP_##name##_H(x), AUDSP_##name##_L(x)))
#define AUDSP_FLD_PER_SFR(name) (BITS_PER_SFR / AUDSP_##name##_ITV)
#define AUDSP_SFR(name, o, x) \
	(AUDSP_##name##_BASE + ((x) * AUDSP_##name##_ITV) + (o))
#define AUDSP_FLD_OFFSET(name, o, x) \
	((((x) + (o)) / AUDSP_FLD_PER_SFR(name)) * SFR_STRIDE)
#define AUDSP_SFR_FLD(name, fld, fo, fx) \
	(AUDSP_##name + AUDSP_FLD_OFFSET(fld, fo, fx))
#define AUDSP_SFR_FLD_X(name, x, fld, fo, fx) \
	(AUDSP_##name(x) + AUDSP_FLD_OFFSET(fld, fo, fx))
#define AUDSP_L(name, o, x) (AUDSP_SFR(name, o, x) % BITS_PER_SFR)
#define AUDSP_H(name, o, x) (AUDSP_SFR(name, o, x) % BITS_PER_SFR)

#define AUDSP_IP_INDEX			0x0000
#define AUDSP_VERSION			0x0004
#define AUDSP_QCHANNEL_DISABLE		0x0040
#define AUDSP_DYN_CLOCK_OFF		0x0044
#define AUDSP_CLK_DISABLE		0x0048
#define AUDSP_HIFI5_DLY_CNT		0x0060
#define AUDSP_EXT_INTR_MASK		0x0064

/* AUDSP_VERSION */
#define AUDSP_VERSION_H			31
#define AUDSP_VERSION_L			0
#define AUDSP_VERSION_MASK		AUDSP_FLD(VERSION)
/* AUDSP_QCHANNEL_DISABLE */
#define AUDSP_QCHANNEL_DISABLE_BASE	0
#define AUDSP_QCHANNEL_DISABLE_ITV	1
#define AUDSP_QCHANNEL_DISABLE_H(x)	AUDSP_H(QCHANNEL_DISABLE, 0, x)
#define AUDSP_QCHANNEL_DISABLE_L(x)	AUDSP_L(QCHANNEL_DISABLE, 0, x)
#define AUDSP_QCHANNEL_DISABLE_MASK(x)	AUDSP_FLD_X(QCHANNEL_DISABLE, x)
/* AUDSP_DYN_CLOCK_OFF */
#define AUDSP_DYN_CLOCK_OFF_H		5
#define AUDSP_DYN_CLOCK_OFF_L		0
#define AUDSP_DYN_CLOCK_OFF_MASK		AUDSP_FLD(DYN_CLOCK_OFF)
/* AUDSP_CLK_DISABLE */
#define AUDSP_CLK_DISABLE_H		1
#define AUDSP_CLK_DISABLE_L		0
#define AUDSP_CLK_DISABLE_MASK	AUDSP_FLD(CLK_DISABLE)
/* AUDSP_HIFI5_DLY_CNT */
#define AUDSP_HIFI5_DLY_CNT_H		17
#define AUDSP_HIFI5_DLY_CNT_L		0
#define AUDSP_HIFI5_DLY_CNT_MASK	AUDSP_FLD(HIFI5_DLY_CNT)
/* AUDSP_EXT_INTR_MASK */
#define AUDSP_EXT_INTR_MASK_H	16
#define AUDSP_EXT_INTR_MASK_L	16
#define AUDSP_EXT_INTR_MASK_MASK	AUDSP_FLD(EXT_INTR_MASK)

#define AUDSP_CPU_GEAR_LOCK	0xAD1
#define AUDSP_CPU_GEAR_POWER	0xAD2
#define AUDSP_CPU_GEAR_BOOT	0xAD3

enum audsp_qchannel {
	AUDSP_CCLK,
	AUDSP_CCLK_HIFI5,
	AUDSP_CCLK_HIFI5_NNE,
};

struct audsp_data {
	struct device *dev;
	struct abox_data *abox_data;
	void __iomem *dram_base;
	void __iomem *dram_para_base;
	void __iomem *dram_model_base;
	void __iomem *sfr_base;
	void __iomem *hifi_base;
	void __iomem *tcm_base;
	void __iomem *mailbox_base;
	phys_addr_t dram_phys;
	phys_addr_t dram_para_phys;
	phys_addr_t dram_model_phys;
	phys_addr_t sfr_phys;
	phys_addr_t hifi_phys;
	phys_addr_t tcm_phys;
	size_t sfr_size;
	size_t hifi_size;
	size_t mailbox_size;
	struct iommu_domain *iommu_domain;
	unsigned int pmu_power[OFFSET_MASK];
	unsigned int pmu_audsp_mask[OFFSET_MASK];
	unsigned int pmu_audsp_gresetn_cpu[OFFSET_MASK];
	unsigned int pmu_audsp_cnt_en_wdt[OFFSET_MASK];
	unsigned int pmu_silent_rst[OFFSET_MASK];
	unsigned int pmu_audsp_status;
	unsigned int hifi5_reg_offset;
	struct abox_core_firmware fw[SZ_4];
	bool enabled;
};

#if IS_ENABLED(CONFIG_SND_SOC_SAMSUNG_ABOX_AUDSP)
/**
 * enable or disable AUDSP
 */
extern void audsp_enable(bool en);

/**
 * change AUDSP firmware
 */
extern void audsp_change_firmware(void);

/**
 * AUDSP silent reset
 */
extern void audsp_silent_reset(bool reset);

/**
 * Check if audsp is on
 */
extern bool audsp_is_on(void);

/**
 * Display HIFI register dump
 */
extern void audsp_print_hifi5_dump_structure(void);

/**
 * Display HIFI pdbg sfr
 */
extern void audsp_print_hifi5_pdbg_sfr(void);

/**
 * Get audsp drv data
 */
extern struct audsp_data *audsp_get_data(void);

#else
static inline void audsp_enable(bool en) {}
static inline void audsp_change_firmware(void) {}
static inline void audsp_silent_reset(bool reset) {}
static inline bool audsp_is_on(void)
{
	return 0;
}
static inline void audsp_print_hifi5_dump_structure(void) {}
static inline void audsp_print_hifi5_pdbg_sfr(void) {}
static inline struct audsp_data *audsp_get_data(void)
{
	return NULL;
}
#endif

#endif /* __SND_SOC_ABOX_AUDSP_H */

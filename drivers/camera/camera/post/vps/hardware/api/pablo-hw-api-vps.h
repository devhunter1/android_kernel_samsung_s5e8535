/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung EXYNOS CAMERA PostProcessing vps driver
 *
 * Copyright (C) 2023 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef CAMERAPP_HW_API_VPS_H
#define CAMERAPP_HW_API_VPS_H

#include "pablo-hw-api-common.h"
#include "pmio.h"
#include "pablo-vps-config.h"
#include "pablo-vps-mem.h"

#include "pablo-binary.h"
#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
#include <soc/samsung/exynos/exynos-s2mpu.h>
#endif

#define VPS_SET_F(base, R, F, val) PMIO_SET_F(base, R, F, val)
#define VPS_SET_R(base, R, val)	   PMIO_SET_R(base, R, val)
#define VPS_GET_F(base, R, F)	   PMIO_GET_F(base, R, F)
#define VPS_GET_R(base, R)	   PMIO_GET_R(base, R)
#define ARRAY_SIZE(arr)		   (sizeof(arr) / sizeof((arr)[0]) + __must_be_array(arr))

#define VCPU_BOOT_DONE	     (0xC0FEC0DE)
#define VCPU_BOOT_TIMEOUT_MS 500
#define WAIT_DELAY_US	     1000

enum vps_regs {
	VCPU_REG_BASE,
	NPE_REG_BASE,
	CASIP_REG_BASE,
	CASIP_RDMA0,
	CASIP_WDMA0,
	CASIP_DMA_TM0,
	CASIP_RDAM1,
	CASIP_WDMA1,
	CASIP_DMA_TM1,
	SCALER_REG_BASE,
	MBOX_SFR,
	MBOX_HEADER,
	MBOX_BUF,
	FW_DEBUG,
	MBOX_MAX,
	VPS_REG_MAX = MBOX_SFR,
};

enum casip_bin_type { CASIP_PM, CASIP_DM, CASIP_BIN_MAX };

struct vps_hw {
	struct device *dev;
	struct resource *vcpu_rsc;
	struct vps_mem *vps_mem;
	struct pablo_mmio *pmio;
	struct pb_set pb_casip_bin[CASIP_BIN_MAX];
	struct pb_set pb_vps_bin;
	struct pb_set pb_mbox_addr;
	void __iomem *regs_base;
};

struct iomem_info {
	resource_size_t phys_addr;
	unsigned long value;
	void __iomem *virt_addr;
};

static const char vps_regs_name[VPS_REG_MAX][sizeof("casip_dma_tmX")] = {
	"vps_vcpu",	 "npe",		"casip_sysctrl", "casip_rdma0",	  "casip_wdma0",
	"casip_dma_tm0", "casip_rdma1", "casip_wdma1",	 "casip_dma_tm1", "scaler",
};

void vps_hw_dump_all_regs(void __iomem **regs_base);
int vps_hw_sfr_setting(struct iomem_info *setting_list, int num_setting);
int vps_hw_sfr_setting_print(struct iomem_info *setting_list, int num_setting);
u32 vps_hw_get_ver(void);
void vps_hw_boot(struct pablo_mmio *pmio, bool on);
void vps_hw_qch_enable(struct pablo_mmio *pmio, bool on);
void vps_hw_disable_irq(struct pablo_mmio *pmio, bool on);
void vps_hw_init_pmio_config(struct pmio_config *cfg);
phys_addr_t vps_hw_get_mbox_hdr(void);
phys_addr_t vps_hw_get_mbox_sfr(void);
phys_addr_t vps_hw_get_fw_debug(void);
void vps_hw_set_dram_addr_remap(struct pablo_mmio *pmio, unsigned long dst_addr,
				unsigned long size);
u32 vps_mbox_get_h2v_intr_normal(void *sfr);
void vps_mbox_gen_h2v_intr_normal(void *sfr);
void vps_mbox_clear_v2h_intr_response(void *sfr);
void vps_mbox_clear_v2h_intr_report(void *sfr);
int vps_hw_set_tzpc_sysmmu(void);
#if !IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
int vps_hw_set_pmu_reset(void);
int vps_hw_set_pmu_release(void);
#endif
int vps_hw_pre_load(struct vps_hw *vps_hw);
int vps_hw_post_load(struct vps_hw *vps_hw);
int vps_hw_load_vcpu(struct vps_hw *vps_hw);
void vps_hw_unload_vcpu(struct vps_hw *vps_hw);
int vps_hw_load_casip(struct vps_hw *vps_hw);
void vps_hw_unload_casip(struct vps_hw *vps_hw);
int vps_hw_power_up(struct vps_hw *vps_hw);
void vps_hw_power_down(struct vps_hw *vps_hw);
struct vps_hw *vps_hw_init(struct device *dev);
void vps_hw_deinit(struct vps_hw *vps_hw);
int vps_stm_unlock_access(void);
int vps_stm_lock_access(void);
int vps_set_stm_enable(void);
int vps_cssys_config_enable(void);
int vps_enable_casip_npe_stm(void *vps);
void vps_stm_init(void *vps);
#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
void vps_set_io_ops(void *write, void *read, void *ioremap, void *iounmap);
void vps_set_sign_verify(bool en);
#endif
#endif

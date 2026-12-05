// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung EXYNOS CAMERA PostProcessing vps driver
 *
 * Copyright (C) 2026 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include "is-hw-control.h"
#include "pmio.h"
#include "is-common-config.h"
#include "include/pablo-hw-api-common.h"
#include "hardware/sfr/is-sfr-common-dma-v2.h"

#include "pablo-hw-api-vps.h"
#include "pablo-mailbox-ipc.h"
#include "pablo-hw-reg-vps-v2_0_0.h"
#include "pablo-hw-reg-npe-v2_0_0.h"
#include "pablo-hw-reg-casip-v2_0_0.h"
#include "pablo-hw-reg-scaler-v2_0_0.h"
#include "pablo-hw-reg-stm-v2_0_0.h"
#include "pablo-vps-debug.h"
#include "pablo-vps.h"
#include "pablo-vps-stm.h"

#define VPS_WAIT_SLEEP_STATE_TIME_MS 500
#define VPS_CASIP_CQ_CTRL0_ADDR	     0x29270010
#define CQ_QACTIVE_DIRECT_CTRL_SHIFT 25U
#define CQ_QACTIVE_DIRECT_CTRL_MASK  BIT(CQ_QACTIVE_DIRECT_CTRL_SHIFT)

#if IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
#define VCPU_RESET_BIT 2

/* tzpc setting for veloce */
static struct iomem_info tzpc_setting_list[] = {
	{ 0x29010204, 0xffffffff },
	{ 0x29010214, 0xffffffff },
	{ 0x2a010204, 0xffffffff },
	{ 0x2a010214, 0xffffffff },
};

/* sysmmu non-secure and s2mpu setting for veloce */
static struct iomem_info sysmmu_setting_list[] = {
	{ 0x290a0054, 0xff }, /* SYSMMU_S0_VPS_S2 S2MPU_CTRL_PROTECTION_ENABLE_PER_VID_CLR */
	{ 0x29098000, 0x0 }, /* SYSMMU_S0_VPS_S1_S */
	{ 0x2a0a0054, 0xff }, /* SYSMMU_S0_NPE_S2 S2MPU_CTRL_PROTECTION_ENABLE_PER_VID_CLR */
	{ 0x2a098000, 0x0 }, /* SYSMMU_S0_NPE_S1_S */
};
#else /* PMU setting */
static struct iomem_info pmu_reset_setting_list[] = {
	{ 0x6690002c, 0x00000001 }, /* PMU CPU_OPTION */
	{ 0x66900040, 0x00000000 }, /* PMU CPU_OUT */
};

static struct iomem_info pmu_release_setting_list[] = {
	{ 0x66900040, 0x00000001 }, /* PMU CPU_OUT */
};
#endif

static struct iomem_info vps_sysconfig_list[] = {
	{ 0x29040420, 0x00000000 },
};

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
static bool sign_verify = true;
#endif

static struct io_ops {
	void (*write)(u32 val, void __iomem *addr);
	u32 (*read)(void __iomem *addr);
	void __iomem *(*ioremap)(phys_addr_t offset, size_t size);
	void (*iounmap)(void __iomem *addr);
} __custom_io_ops;

static inline void vps_io_write(u32 val, void __iomem *addr)
{
	if (__custom_io_ops.write)
		__custom_io_ops.write(val, addr);
	else
		writel(val, addr);
}

static inline u32 vps_io_read(void __iomem *addr)
{
	if (__custom_io_ops.read)
		return __custom_io_ops.read(addr);
	else
		return readl(addr);
}

static inline void __iomem *vps_ioremap(phys_addr_t offset, size_t size)
{
	if (__custom_io_ops.ioremap)
		return __custom_io_ops.ioremap(offset, size);
	else
		return ioremap(offset, size);
}

static inline void vps_iounmap(void __iomem *addr)
{
	if (__custom_io_ops.iounmap)
		return __custom_io_ops.iounmap(addr);
	else
		return iounmap(addr);
}

static void vps_hw_dump_regs(void __iomem *base_addr, const struct is_reg *regs, u32 total_cnt)
{
	u32 i = 0;
	u32 reg_value = 0;

	for (i = 0; i < total_cnt; i++) {
		reg_value = vps_io_read(base_addr + regs[i].sfr_offset);
		if ((reg_value != 0xdeadc0de) && (reg_value != 0))
			vps_dump("reg:[%s][0x%04X], value:[0x%08X]\n", regs[i].reg_name,
				 regs[i].sfr_offset, reg_value);
	}
}

void vps_hw_dump_all_regs(void __iomem **regs_base)
{
	vps_dump("VPS SFR DUMP\n");

	vps_dump("%s SFR DUMP\n", vps_regs_name[VCPU_REG_BASE]);
	vps_hw_dump_regs(regs_base[VCPU_REG_BASE], vcpu_regs, VCPU_REG_CNT);

	vps_dump("%s SFR DUMP\n", vps_regs_name[NPE_REG_BASE]);
	vps_hw_dump_regs(regs_base[NPE_REG_BASE], npe_regs, NPE_REG_CNT);

	vps_dump("%s SFR DUMP\n", vps_regs_name[CASIP_REG_BASE]);
	vps_hw_dump_regs(regs_base[CASIP_REG_BASE], casip_regs, CASIP_REG_CNT);

	vps_dump("%s SFR DUMP\n", vps_regs_name[CASIP_RDMA0]);
	vps_hw_dump_regs(regs_base[CASIP_RDMA0], dma_regs, DMA_REG_CNT);

	vps_dump("%s SFR DUMP\n", vps_regs_name[CASIP_WDMA0]);
	vps_hw_dump_regs(regs_base[CASIP_WDMA0], dma_regs, DMA_REG_CNT);

	vps_dump("%s SFR DUMP\n", vps_regs_name[CASIP_DMA_TM0]);
	vps_hw_dump_regs(regs_base[CASIP_DMA_TM0], casip_tm_regs, CASIP_TM_REG_CNT);

	vps_dump("%s SFR DUMP\n", vps_regs_name[CASIP_RDAM1]);
	vps_hw_dump_regs(regs_base[CASIP_RDAM1], dma_regs, DMA_REG_CNT);

	vps_dump("%s SFR DUMP\n", vps_regs_name[CASIP_WDMA1]);
	vps_hw_dump_regs(regs_base[CASIP_WDMA1], dma_regs, DMA_REG_CNT);

	vps_dump("%s SFR DUMP\n", vps_regs_name[CASIP_DMA_TM1]);
	vps_hw_dump_regs(regs_base[CASIP_DMA_TM1], casip_tm_regs, CASIP_TM_REG_CNT);

	vps_dump("%s SFR DUMP\n", vps_regs_name[SCALER_REG_BASE]);
	vps_hw_dump_regs(regs_base[SCALER_REG_BASE], scaler_regs, SCALER_REG_CNT);
}
KUNIT_EXPORT_SYMBOL(vps_hw_dump_all_regs);

int vps_hw_sfr_setting(struct iomem_info *setting_list, int num_setting)
{
	int i;

	vps_dbg("\n");

	for (i = 0; i < num_setting; i++) {
		setting_list[i].virt_addr = vps_ioremap(setting_list[i].phys_addr, 0x4);
		if (!setting_list[i].virt_addr)
			goto map_err;
	}

	for (i = 0; i < num_setting; i++) {
		vps_io_write(setting_list[i].value, setting_list[i].virt_addr);
		vps_iounmap(setting_list[i].virt_addr);
	}

	return 0;

map_err:
	vps_err("failed to remap I/O memory(%d)\n", i);

	while (--i >= 0)
		vps_iounmap(setting_list[i].virt_addr);

	return -ENOMEM;
}
KUNIT_EXPORT_SYMBOL(vps_hw_sfr_setting);

int vps_hw_sfr_setting_print(struct iomem_info *setting_list, int num_setting)
{
	int i;
	unsigned long value;

	vps_dbg("\n");

	for (i = 0; i < num_setting; i++) {
		setting_list[i].virt_addr = vps_ioremap(setting_list[i].phys_addr, 0x4);
		if (!setting_list[i].virt_addr)
			goto map_err;
	}

	for (i = 0; i < num_setting; i++) {
		value = vps_io_read(setting_list[i].virt_addr);
		vps_info("READ - Addr:0x%lx, Value:0x%lx\n",
			 (unsigned long)setting_list[i].virt_addr, value);
		vps_iounmap(setting_list[i].virt_addr);
	}

	return 0;

map_err:
	vps_err("failed to remap I/O memory(%d)\n", i);

	while (--i >= 0)
		vps_iounmap(setting_list[i].virt_addr);

	return -ENOMEM;
}
KUNIT_EXPORT_SYMBOL(vps_hw_sfr_setting_print);

static int vps_hw_sfr_qch_set(struct iomem_info *setting_list, int num_setting, bool power_up)
{
	int i;
	unsigned long read_value = 0;

	vps_dbg("\n");

	for (i = 0; i < num_setting; i++) {
		setting_list[i].virt_addr = vps_ioremap(setting_list[i].phys_addr, 0x4);
		if (!setting_list[i].virt_addr)
			goto map_err;
	}

	for (i = 0; i < num_setting; i++) {
		read_value = vps_io_read(setting_list[i].virt_addr);

		if (power_up) {
			vps_dbg("QCH - Power-up\n");
			read_value |= ((1 << VPSCPU_QCH_ENABLE) | (1 << VPSCPU_IP_PROCESSING));
			vps_io_write(read_value, setting_list[i].virt_addr);
		} else {
			vps_dbg("QCH - Power-down\n");
			read_value &= ~(1 << VPSCPU_IP_PROCESSING);
			vps_io_write(read_value, setting_list[i].virt_addr);
		}

		vps_iounmap(setting_list[i].virt_addr);
	}

	return 0;

map_err:
	vps_err("failed to remap I/O memory(%d)\n", i);

	while (--i >= 0)
		vps_iounmap(setting_list[i].virt_addr);

	return -ENOMEM;
}

u32 vps_hw_get_ver(void)
{
	return IP_VERSION;
}
KUNIT_EXPORT_SYMBOL(vps_hw_get_ver);

void vps_hw_boot(struct pablo_mmio *pmio, bool on)
{
	/* vcpu boot with cold boot. this is mailbox_hdr's boottype */
	if (on)
		VPS_SET_R(pmio, VPS_R_MBOX0_ISSR3, 1);

	VPS_SET_F(pmio, VPS_R_VCPU_BOOT, VPS_F_VCPU_BOOT_CPU_WAIT, on ? 0 : 1);
}
KUNIT_EXPORT_SYMBOL(vps_hw_boot);

static int vps_hw_sysreg_qch_set(bool power_up)
{
	return vps_hw_sfr_qch_set(vps_sysconfig_list, ARRAY_SIZE(vps_sysconfig_list), power_up);
}

void vps_hw_qch_enable(struct pablo_mmio *pmio, bool on)
{
	VPS_SET_F(pmio, VPS_R_VCPU_CONTROL_0, VPS_F_VCPU_CONTROL_0_CLKIN_IP_PROCESSING, on ? 1 : 0);
}
KUNIT_EXPORT_SYMBOL(vps_hw_qch_enable);

void vps_hw_disable_irq(struct pablo_mmio *pmio, bool on)
{
	VPS_SET_F(pmio, VPS_R_VCPU_CONTROL_0, VPS_F_VCPU_CONTROL_0_VCPU_DISABLE_IRQ, on ? 1 : 0);
}
KUNIT_EXPORT_SYMBOL(vps_hw_disable_irq);

static void vps_hw_set_irq_clear(struct pablo_mmio *pmio, u32 val)
{
	VPS_SET_R(pmio, VPS_R_VCPU_IRQ_CLEAR, val);
}

static void vps_hw_clr_casip_cq_qactive(void)
{
	void __iomem *reg;
	u32 val;

	reg = vps_ioremap(VPS_CASIP_CQ_CTRL0_ADDR, sizeof(u32));
	if (!reg) {
		vps_err("failed to ioremap for casip cq qactive\n");
		return;
	}
	val = vps_io_read(reg);
	val &= ~CQ_QACTIVE_DIRECT_CTRL_MASK;

	vps_dbg("val: 0x%X\n", val);

	vps_io_write(val, reg);

	vps_iounmap(reg);
}

void vps_hw_init_pmio_config(struct pmio_config *cfg)
{
	cfg->name = "vps";
	cfg->cache_type = PMIO_CACHE_NONE;
	cfg->num_corexs = 2;
	cfg->corex_stride = 0x8000;

	cfg->volatile_table = &vps_volatile_ranges_table;
	cfg->wr_noinc_table = &vps_none_ranges_table;
	cfg->max_register = VPS_R_VCPU_REMAP_DST_ADDR_MSB_3;
	cfg->num_reg_defaults_raw = ((VPS_R_VCPU_IRQ_CLEAR >> 2) + 1) +
		(((VPS_R_VCPU_REMAP_DST_ADDR_MSB_3 - VPS_R_VCPU_REMAP_SRC_ADDR_LSB_0) >> 2) + 1);

	cfg->dma_addr_shift = 4;
	cfg->ranges = vps_range_cfgs;
	cfg->num_ranges = ARRAY_SIZE(vps_range_cfgs);

	cfg->fields = vps_field_descs;
	cfg->num_fields = ARRAY_SIZE(vps_field_descs);
}
KUNIT_EXPORT_SYMBOL(vps_hw_init_pmio_config);

phys_addr_t vps_hw_get_mbox_hdr(void)
{
	return VPS_R_MBOX0_ISSR0;
}
KUNIT_EXPORT_SYMBOL(vps_hw_get_mbox_hdr);

phys_addr_t vps_hw_get_mbox_sfr(void)
{
	return VPS_R_MBOX0_MCUCTRL;
}
KUNIT_EXPORT_SYMBOL(vps_hw_get_mbox_sfr);

phys_addr_t vps_hw_get_fw_debug(void)
{
	return VPS_R_MBOX1_ISSR0;
}
KUNIT_EXPORT_SYMBOL(vps_hw_get_fw_debug);

void vps_hw_set_dram_addr_remap(struct pablo_mmio *pmio, unsigned long dst_addr, unsigned long size)
{
	VPS_SET_R(pmio, VPS_R_VCPU_REMAP_SRC_ADDR_LSB_0, 0);
	VPS_SET_R(pmio, VPS_R_VCPU_REMAP_SRC_ADDR_MSB_0, 0);

	VPS_SET_R(pmio, VPS_R_VCPU_REMAP_DST_ADDR_LSB_0, dst_addr);
	VPS_SET_R(pmio, VPS_R_VCPU_REMAP_DST_ADDR_MSB_0, dst_addr >> 32);

	VPS_SET_R(pmio, VPS_R_VCPU_REMAP_SIZE_LSB_0, size);
	VPS_SET_R(pmio, VPS_R_VCPU_REMAP_SIZE_MSB__0, size >> 32);
}
KUNIT_EXPORT_SYMBOL(vps_hw_set_dram_addr_remap);

int vps_hw_set_tzpc_sysmmu(void)
{
	int ret = 0;

#if IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
	ret = vps_hw_sfr_setting(tzpc_setting_list, ARRAY_SIZE(tzpc_setting_list));
	if (ret) {
		vps_err("vps TZPC setting failed");
		goto out;
	}

	ret = vps_hw_sfr_setting(sysmmu_setting_list, ARRAY_SIZE(sysmmu_setting_list));
	if (ret) {
		vps_err("vps SYSMMU bypass setting failed");
		goto out;
	}

out:
#endif
	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_hw_set_tzpc_sysmmu);

int vps_hw_set_pmu_reset(void)
{
	int ret = 0;
#if !IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
	ret = vps_hw_sfr_setting(pmu_reset_setting_list, ARRAY_SIZE(pmu_reset_setting_list));
	if (ret)
		vps_err("failed to set PMU reset\n");
#endif

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_hw_set_pmu_reset);

int vps_hw_set_pmu_release(void)
{
	int ret = 0;

#if !IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
	ret = vps_hw_sfr_setting(pmu_release_setting_list, ARRAY_SIZE(pmu_release_setting_list));
	if (ret)
		vps_err("failed to set PMU release\n");
#endif

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_hw_set_pmu_release);

#if IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
static void vps_hw_assert_reset(void)
{
	void __iomem *virt_addr;
	unsigned long reset_value = 0;

	vps_info("\n");

	virt_addr = vps_ioremap(0x0FFF004C, 0x4);
	reset_value = vps_io_read(virt_addr);
	reset_value |= (1 << VCPU_RESET_BIT);

	vps_io_write(reset_value, virt_addr);

	vps_iounmap(virt_addr);
}

static void vps_hw_release_reset(void)
{
	void __iomem *virt_addr;
	unsigned long reset_value = 0;

	vps_info("\n");

	virt_addr = vps_ioremap(0x0FFF0044, 0x4);
	reset_value = vps_io_read(virt_addr);
	reset_value |= (1 << VCPU_RESET_BIT);

	vps_io_write(reset_value, virt_addr);

	vps_iounmap(virt_addr);
}
#endif

int vps_hw_pre_load(struct vps_hw *vps_hw)
{
	int ret = 0;

	ret = vps_hw_set_tzpc_sysmmu();
	if (ret)
		return ret;

	ret = vps_hw_set_pmu_reset();
	if (ret)
		return ret;
#if IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
	vps_hw_assert_reset();
#endif

	vps_hw_sysreg_qch_set(true);

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_hw_pre_load);

int vps_hw_post_load(struct vps_hw *vps_hw)
{
	int ret = 0;

	vps_hw_disable_irq(vps_hw->pmio, false);
	vps_hw_qch_enable(vps_hw->pmio, true);
	vps_hw_set_irq_clear(vps_hw->pmio, 0xF);

	vps_hw_boot(vps_hw->pmio, true);

	ret = vps_hw_set_pmu_release();
	if (ret)
		return ret;
#if IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
	vps_hw_release_reset();
#endif

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_hw_post_load);

int vps_hw_load_vcpu(struct vps_hw *vps_hw)
{
	int ret = 0;
	struct is_binary bin;
	struct pb_set *pb_vps_bin = &vps_hw->pb_vps_bin;
	struct vps_mem *vps_mem = vps_hw->vps_mem;
	const struct vps_cma_ops *cma_ops = vps_mem->cma_ops;

	setup_binary_loader(&bin, 3, -EAGAIN, NULL, NULL);
	ret = request_binary(&bin, VPS_LIB_SDCARD_PATH, VPS_FW_BIN, vps_hw->dev);
	if (ret) {
		vps_err("failed to load %s binary (%d)", VPS_FW_BIN, ret);
		return ret;
	}

	if (vps_mem->cma) {
		ret = vps_alloc_cma(vps_mem, pb_vps_bin, VCPU_FW_BIN_AREA);
		if (ret) {
			vps_err("failed to alloc cma mem(ret:%d)\n", ret);
			goto cleanup;
		}
	} else {
		ret = vps_alloc_heap(vps_mem, pb_vps_bin, VCPU_FW_BIN_AREA, false);
		if (ret) {
			vps_err("failed to alloc heap mem(ret:%d)\n", ret);
			goto cleanup;
		}
	}

	memcpy((void *)pb_vps_bin->kva, bin.data, bin.size);

	vps_dbg("binary info - name:%s, dva:%#llx(kva:%#lx), size:%#lx\n", VPS_FW_BIN,
		pb_vps_bin->dva, pb_vps_bin->kva, bin.size);

	vps_hw_set_dram_addr_remap(vps_hw->pmio, pb_vps_bin->dva, VCPU_FW_BIN_AREA);

	if (cma_ops)
		cma_ops->sync_single_for_device(vps_hw->dev, vps_hw->pb_vps_bin.dva,
						VCPU_FW_BIN_AREA, DMA_TO_DEVICE);
#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
	if (sign_verify) {
		ret = exynos_s2mpu_verify_subsystem_fw("VPS", 0, vps_hw->pb_vps_bin.paddr, bin.size,
						       VCPU_FW_BIN_AREA);
		if (ret) {
			vps_err("failed to verify subsystem fw (ret:%d)", ret);
			goto cleanup;
		}

		ret = exynos_s2mpu_request_fw_stage2_ap("VPS");
		if (ret) {
			vps_err("failed to request fw_stage2_ap, (ret:%d)", ret);
			goto cleanup;
		}
	}
#endif
cleanup:
	release_binary(&bin);

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_hw_load_vcpu);

void vps_hw_unload_vcpu(struct vps_hw *vps_hw)
{
	if (vps_hw->vps_mem->cma && vps_hw->pb_vps_bin.kva)
		vps_free_cma(vps_hw->vps_mem, &vps_hw->pb_vps_bin, vps_hw->pb_vps_bin.cma_size);
	else if (vps_hw->pb_vps_bin.pb)
		vps_free_heap(&vps_hw->pb_vps_bin);

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
	if (sign_verify) {
		int ret = exynos_s2mpu_release_fw_stage2_ap("VPS", 0);
		if (ret)
			vps_err("failed to release fw protection, ret(%d)", ret);
	}
#endif
}
KUNIT_EXPORT_SYMBOL(vps_hw_unload_vcpu);

int vps_hw_load_casip(struct vps_hw *vps_hw)
{
	struct is_binary pm_bin, dm_bin;
	int i, ret = 0;

	setup_binary_loader(&pm_bin, 3, -EAGAIN, NULL, NULL);
	ret = request_binary(&pm_bin, VPS_LIB_SDCARD_PATH, VPS_CASIP_PM_BIN, vps_hw->dev);
	if (ret) {
		vps_err("failed to load %s binary (%d)", VPS_CASIP_PM_BIN, ret);
		return ret;
	}

	setup_binary_loader(&dm_bin, 3, -EAGAIN, NULL, NULL);
	ret = request_binary(&dm_bin, VPS_LIB_SDCARD_PATH, VPS_CASIP_DM_BIN, vps_hw->dev);
	if (ret) {
		vps_err("failed to load %s binary (%d)", VPS_CASIP_DM_BIN, ret);
		goto err_load_pm;
	}

	ret = vps_alloc_heap(vps_hw->vps_mem, &vps_hw->pb_casip_bin[CASIP_PM], pm_bin.size, false);
	if (ret) {
		vps_err("failed to alloc heap mem(ret:%d)\n", ret);
		goto err_alloc_pm;
	}

	memcpy((void *)vps_hw->pb_casip_bin[CASIP_PM].kva, pm_bin.data, pm_bin.size);
	vps_dbg("binary info - name: %s, dva:0x%llX(kva:0x%lx), size: 0x%lx\n", VPS_CASIP_PM_BIN,
		vps_hw->pb_casip_bin[CASIP_PM].dva, vps_hw->pb_casip_bin[CASIP_PM].kva,
		pm_bin.size);

	ret = vps_alloc_heap(vps_hw->vps_mem, &vps_hw->pb_casip_bin[CASIP_DM], dm_bin.size, false);
	if (ret) {
		vps_err("failed to alloc heap mem(ret:%d)\n", ret);
		goto err_alloc_dm;
	}

	memcpy((void *)vps_hw->pb_casip_bin[CASIP_DM].kva, dm_bin.data, dm_bin.size);
	vps_dbg("binary info - name: %s, dva:0x%llX(kva:0x%lx), size: 0x%lx\n", VPS_CASIP_DM_BIN,
		vps_hw->pb_casip_bin[CASIP_DM].dva, vps_hw->pb_casip_bin[CASIP_DM].kva,
		dm_bin.size);

	for (i = 0; i < CASIP_BIN_MAX; i++)
		vps_dma_sync(&vps_hw->pb_casip_bin[i]);

	release_binary(&pm_bin);
	release_binary(&dm_bin);

	return ret;

err_alloc_dm:
	vps_free_heap(&vps_hw->pb_casip_bin[CASIP_PM]);
err_alloc_pm:
	release_binary(&dm_bin);
err_load_pm:
	release_binary(&pm_bin);

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_hw_load_casip);

void vps_hw_unload_casip(struct vps_hw *vps_hw)
{
	int i;

	for (i = 0; i < CASIP_BIN_MAX; i++) {
		if (!vps_hw->pb_casip_bin[i].pb)
			continue;
		vps_free_heap(&vps_hw->pb_casip_bin[i]);
	}
}
KUNIT_EXPORT_SYMBOL(vps_hw_unload_casip);

int vps_hw_power_up(struct vps_hw *vps_hw)
{
	int ret = 0;

	vps_info("\n");

	ret = vps_hw_pre_load(vps_hw);
	if (ret) {
		vps_err("failed to set pre load\n");
		return ret;
	}

	ret = vps_hw_load_vcpu(vps_hw);
	if (ret) {
		vps_err("failed to load vcpu fw\n");
		return ret;
	}

	ret = vps_hw_post_load(vps_hw);
	if (ret) {
		vps_err("failed to set post load\n");
		return ret;
	}

	ret = vps_hw_load_casip(vps_hw);
	if (ret) {
		vps_err("failed to load vcpu fw\n");
		return ret;
	}

	ret = vps_alloc_heap(vps_hw->vps_mem, &vps_hw->pb_mbox_addr, MAILBOX_SIZE, true);
	if (ret) {
		vps_err("failed to alloc heap for mbox addr\n");
		return ret;
	}

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_hw_power_up);

static int __vps_hw_wait_sleep_state(struct vps_hw *vps_hw, u32 timeout_ms)
{
	int ret = 0;
	u32 wait_time = 0;

	do {
		if (VPS_GET_F(vps_hw->pmio, VPS_R_VCPU_STATUS_0,
			      VPS_F_VCPU_STATUS_0_DEEPSLEEPING)) {
			vps_info("VCPU successfully entered sleep state (delay: %d ms)\n",
				 wait_time);
			break;
		}

		usleep_range(10000, 11000);
		wait_time += 10;
	} while (wait_time <= timeout_ms);

	if (wait_time > timeout_ms) {
		vps_err("Failed to enter VCPU sleep state - timeout exceeded (limit: %d ms)\n",
			timeout_ms);
		ret = -ETIMEDOUT;
	}

	return ret;
}

void vps_hw_power_down(struct vps_hw *vps_hw)
{
	struct vps_dev *vps = dev_get_drvdata(vps_hw->dev);
	int ret = 0;

	vps_info("\n");

	vps_hw_disable_irq(vps_hw->pmio, true);

	ret = __vps_hw_wait_sleep_state(vps_hw, VPS_WAIT_SLEEP_STATE_TIME_MS);
	if (ret) {
		vps_err("failed to wait sleep state(ret:%d)\n", ret);
		vps_debug_dump_regs(vps->regs_base[MBOX_HEADER], MAILBOX_DUMP_SIZE);
		vps_dump("fw debug status\n");
		vps_debug_dump_regs(vps->regs_base[MBOX_HEADER] + 0x1000, MAILBOX_DUMP_SIZE);
		vps_hw_dump_all_regs(vps->regs_base);
	}

	vps_hw_clr_casip_cq_qactive();

	vps_hw_sysreg_qch_set(false);
	vps_hw_qch_enable(vps_hw->pmio, false);

	vps_free_heap(&vps_hw->pb_mbox_addr);
}
KUNIT_EXPORT_SYMBOL(vps_hw_power_down);

struct vps_hw *vps_hw_init(struct device *dev)
{
	struct vps_hw *vps_hw;
	struct platform_device *pdev = to_platform_device(dev);

	vps_hw = devm_kzalloc(dev, sizeof(struct vps_hw), GFP_KERNEL);

	vps_hw->vcpu_rsc = platform_get_resource_byname(pdev, IORESOURCE_MEM, "vps_vcpu");

	vps_hw->dev = dev;

	__custom_io_ops.read = NULL;
	__custom_io_ops.write = NULL;

	return vps_hw;
}
KUNIT_EXPORT_SYMBOL(vps_hw_init);

void vps_hw_deinit(struct vps_hw *vps_hw)
{
	devm_kfree(vps_hw->dev, vps_hw);
}
KUNIT_EXPORT_SYMBOL(vps_hw_deinit);

static struct iomem_info unlock_stm_acces_setting_list[] = {
	{ VPS_STM_BASE + VPS_STMLAR, VPS_STM_LAR_UNLOCK },
};

static struct iomem_info lock_stm_acces_setting_list[] = {
	{ VPS_STM_BASE + VPS_STMLAR, VPS_STM_LAR_LOCK },
};

static struct iomem_info cssys_config_setting_list[] = {
	{ VPS_SYSREG_BASE + CSSYS_VPS_I_EXT_QACTIVE, 0x00000001 },
	{ CSSYS_VPS_BASE + CSSYS_VPS_SW_QACTIVE, 0xFFFFFFFF },
	{ CSSYS_VPS_BASE + CSSYS_VPS_PWR_EN, 0xFFFFFFFF },
	{ CSSYS_VPS_BASE + CSSYS_VPS_STM_SEL, 0xFFFFFFFF },
	{ CSSYS_VPS_BASE + CSSYS_VPS_TO_DETECT, 0xFFFFFFFF },
};

static struct iomem_info stm_enable_config_setting_list[] = {
	{ VPS_STM_BASE + VPS_STMHEBSR, 0x00000000 },
	{ VPS_STM_BASE + VPS_STMHEER,  0xffffffff },
	{ VPS_STM_BASE + VPS_STMHEBSR, 0x00000001 },
	{ VPS_STM_BASE + VPS_STMHEER,  0xffffffff },
	{ VPS_STM_BASE + VPS_STMHEMCR, 0x00000001 },
};

static struct iomem_info read_stm_enable_config_setting_list[] = {
	{ VPS_STM_BASE + VPS_STMHEBSR, 0x00000000 },
	{ VPS_STM_BASE + VPS_STMHEER,  0xffffffff },
	{ VPS_STM_BASE + VPS_STMHEBSR, 0x00000001 },
	{ VPS_STM_BASE + VPS_STMHEER,  0xffffffff },
	{ VPS_STM_BASE + VPS_STMHEMCR, 0x00000001 },
	{ VPS_STM_BASE + VPS_STMTCSR,  0x000c0007 },
};

int vps_stm_unlock_access(void)
{
	int ret = 0;

	ret = vps_hw_sfr_setting(unlock_stm_acces_setting_list,
		ARRAY_SIZE(unlock_stm_acces_setting_list));
	if (ret)
		vps_err("vps-stm unlock access setting failed\n");

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_stm_unlock_access);

int vps_stm_lock_access(void)
{
	int ret = 0;

	ret = vps_hw_sfr_setting(lock_stm_acces_setting_list,
		ARRAY_SIZE(lock_stm_acces_setting_list));
	if (ret)
		vps_err("vps-stm lock access setting failed\n");

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_stm_lock_access);

int vps_set_stm_enable(void)
{
	int ret = 0;

	ret = vps_hw_sfr_setting(stm_enable_config_setting_list,
		ARRAY_SIZE(stm_enable_config_setting_list));
	if (ret)
		vps_err("vps-stm stm enable config failed\n");

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_set_stm_enable);

int vps_cssys_config_enable(void)
{
	int ret = 0;

	ret = vps_hw_sfr_setting(cssys_config_setting_list,
		ARRAY_SIZE(cssys_config_setting_list));
	if (ret)
		vps_err("vps-stm stm enable config failed\n");

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_cssys_config_enable);

int vps_enable_casip_npe_stm(void *vps)
{
	struct vps_dev *pvps = (struct vps_dev *)vps;
	void __iomem *casip_base = pvps->regs_base[CASIP_REG_BASE];
	void __iomem *npe_base = pvps->regs_base[NPE_REG_BASE];

	vps_io_write(0xFFFFFFFF, casip_base + CASIP_R_BUSACTREQ);
	vps_io_write(0x3, casip_base + CASIP_R_CASIP_STM_ENABLE);
	vps_io_write(0xFFFFFFFF, npe_base + NPE_R_STM_ENABLE);

	vps_hw_sfr_setting_print(read_stm_enable_config_setting_list,
		ARRAY_SIZE(read_stm_enable_config_setting_list));

	return 0;
}
KUNIT_EXPORT_SYMBOL(vps_enable_casip_npe_stm);

void vps_stm_init(void *vps)
{
	struct vps_dev *pvps = (struct vps_dev *)vps;

	if (IS_ENABLED(CONFIG_CAMERA_PP_VPS_STM))
		pvps->stm_ops = vps_stm_get_ops();
	else
		pvps->stm_ops = NULL;
}
KUNIT_EXPORT_SYMBOL(vps_stm_init);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
void vps_set_io_ops(void *write, void *read, void *ioremap, void *iounmap)
{
	__custom_io_ops.write = write;
	__custom_io_ops.read = read;
	__custom_io_ops.ioremap = ioremap;
	__custom_io_ops.iounmap = iounmap;
}
KUNIT_EXPORT_SYMBOL(vps_set_io_ops);

void vps_set_sign_verify(bool en)
{
	sign_verify = en;
}
KUNIT_EXPORT_SYMBOL(vps_set_sign_verify);
#endif

// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung EXYNOS CAMERA PostProcessing vps driver
 *
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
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
#include "pablo-hw-reg-vps-v1_0_0.h"
#include "pablo-hw-reg-npe-v1_0_0.h"
#include "pablo-hw-reg-casip-v1_0_0.h"
#include "pablo-hw-reg-scaler-v1_0_0.h"
#include "pablo-vps-debug.h"
#include "pablo-vps.h"

#if IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
/* tzpc setting for veloce */
static struct iomem_info tzpc_setting_list[] = {
	{ 0x29010204, 0xffffffff },
	{ 0x29010214, 0xffffffff },
	{ 0x2a010204, 0xffffffff },
	{ 0x2a010214, 0xffffffff },
};

/* sysmmu non-secure and s2mpu setting for veloce */
static struct iomem_info sysmmu_setting_list[] = {
	{ 0x290b0054, 0xff }, /* SYSMMU_S0_VPS_S2 S2MPU_CTRL_PROTECTION_ENABLE_PER_VID_CLR */
	{ 0x290a8000, 0x0 }, /* SYSMMU_S0_VPS_S1_S */
	{ 0x2a0a0054, 0xff }, /* SYSMMU_S0_NPE_S2 S2MPU_CTRL_PROTECTION_ENABLE_PER_VID_CLR */
	{ 0x2a098000, 0x0 }, /* SYSMMU_S0_NPE_S1_S */
};
#else
/* PMU setting */
static struct iomem_info pmu_setting_list[] = {
	{ 0x68c0002c, 0x00000001 },
	{ 0x68c00040, 0x00000001 },
};
#endif

static bool sign_verify = true;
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

u32 vps_hw_get_ver(void)
{
	return IP_VERSION;
}
KUNIT_EXPORT_SYMBOL(vps_hw_get_ver);

void vps_hw_boot(struct pablo_mmio *pmio, bool on)
{
	VPS_SET_R(pmio, VPS_R_VCPU_BOOT, on ? 1 : 0);
}
KUNIT_EXPORT_SYMBOL(vps_hw_boot);

void vps_hw_qch_enable(struct pablo_mmio *pmio, bool on)
{
	VPS_SET_F(pmio, VPS_R_VCPU_CTRL0, VPS_F_VCPU_IPCLKREQ_ON, on ? 1 : 0);
	VPS_SET_F(pmio, VPS_R_VCPU_CTRL0, VPS_F_VCPU_IPCLKREQ_ENABLE, on ? 1 : 0);
}
KUNIT_EXPORT_SYMBOL(vps_hw_qch_enable);

void vps_hw_disable_irq(struct pablo_mmio *pmio, bool on)
{
	VPS_SET_F(pmio, VPS_R_VCPU_CTRL0, VPS_F_VCPU_DISABLE_IRQ, on ? 1 : 0);
}
KUNIT_EXPORT_SYMBOL(vps_hw_disable_irq);

void vps_hw_init_pmio_config(struct pmio_config *cfg)
{
	cfg->name = "vps";
	cfg->cache_type = PMIO_CACHE_NONE;
	cfg->num_corexs = 2;
	cfg->corex_stride = 0x8000;

	cfg->volatile_table = &vps_volatile_ranges_table;
	cfg->wr_noinc_table = &vps_none_ranges_table;
	cfg->max_register = VPS_R_VCPU_MISC1;
	cfg->num_reg_defaults_raw = (VPS_R_VCPU_MISC1 >> 2) + 1;

	cfg->dma_addr_shift = 4;
	cfg->ranges = vps_range_cfgs;
	cfg->num_ranges = ARRAY_SIZE(vps_range_cfgs);

	cfg->fields = vps_field_descs;
	cfg->num_fields = ARRAY_SIZE(vps_field_descs);
}
KUNIT_EXPORT_SYMBOL(vps_hw_init_pmio_config);

phys_addr_t vps_hw_get_mbox_hdr(void)
{
	return VPS_R_MBOX__FROM_HOST__TO_VCPU_0;
}
KUNIT_EXPORT_SYMBOL(vps_hw_get_mbox_hdr);

phys_addr_t vps_hw_get_mbox_sfr(void)
{
	return VPS_R_INTREQ_MBOX_ENABLE__FROM_HOST;
}
KUNIT_EXPORT_SYMBOL(vps_hw_get_mbox_sfr);

phys_addr_t vps_hw_get_fw_debug(void)
{
	return VPS_R_MBOX__FROM_HOST__TO_VCPU_32;
}
KUNIT_EXPORT_SYMBOL(vps_hw_get_fw_debug);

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

int vps_hw_set_pmu_release(void)
{
	int ret = 0;

#if !IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
	ret = vps_hw_sfr_setting(pmu_setting_list, ARRAY_SIZE(pmu_setting_list));
	if (ret)
		vps_err("failed to set PMU\n");
#endif

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_hw_set_pmu_release);

int vps_hw_pre_load(struct vps_hw *vps_hw)
{
	int ret = 0;

	ret = vps_hw_set_tzpc_sysmmu();
	if (ret)
		return ret;

	ret = vps_hw_set_pmu_release();
	if (ret)
		return ret;

	vps_hw_boot(vps_hw->pmio, false);

	vps_hw_qch_enable(vps_hw->pmio, true);
	vps_hw_disable_irq(vps_hw->pmio, false);

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_hw_pre_load);

int vps_hw_post_load(struct vps_hw *vps_hw)
{
	int ret = 0;

	vps_hw_boot(vps_hw->pmio, true);

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_hw_post_load);

int vps_hw_load_vcpu(struct vps_hw *vps_hw)
{
	int ret = 0;
	struct is_binary bin;

	setup_binary_loader(&bin, 3, -EAGAIN, NULL, NULL);
	ret = request_binary(&bin, VPS_LIB_SDCARD_PATH, VPS_FW_BIN, vps_hw->dev);
	if (ret) {
		vps_err("failed to load %s binary (%d)", VPS_FW_BIN, ret);
		return ret;
	}

	if (bin.size <= VPS_SRAM_SIZE) {
		memcpy_toio(vps_hw->regs_base + VCPU_ISRAM_OFFSET, bin.data, bin.size);
	} else {
		vps_err("%s size is bigger than memory area. %d[%d]", VPS_FW_BIN,
			(unsigned int)bin.size, (unsigned int)VPS_SRAM_SIZE);
		ret = -EFBIG;
		goto cleanup;
	}

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
	if (sign_verify) {
		ret = exynos_s2mpu_verify_subsystem_fw("VPS", 0,
						       vps_hw->vcpu_rsc->start + VCPU_ISRAM_OFFSET,
						       bin.size, VPS_SRAM_SIZE);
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
	int ret;

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
	if (sign_verify) {
		ret = exynos_s2mpu_release_fw_stage2_ap("VPS", 0);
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

	return ret;
}
KUNIT_EXPORT_SYMBOL(vps_hw_power_up);

static void vps_hw_set_v2h_mbox_en(struct pablo_mmio *pmio, bool en)
{
	VPS_SET_R(pmio, VPS_R_INTREQ_MBOX_ENABLE__FROM_VCPU, en ? 1 : 0);
}

void vps_hw_power_down(struct vps_hw *vps_hw)
{
	vps_hw_disable_irq(vps_hw->pmio, true);
	vps_hw_set_v2h_mbox_en(vps_hw->pmio, false);
	/* vcpu put sleep mode itself by WFI of WFE */
	vps_hw_qch_enable(vps_hw->pmio, false);
	vps_hw_boot(vps_hw->pmio, false);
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

void vps_stm_init(void *vps)
{
	struct vps_dev *pvps = (struct vps_dev *)vps;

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

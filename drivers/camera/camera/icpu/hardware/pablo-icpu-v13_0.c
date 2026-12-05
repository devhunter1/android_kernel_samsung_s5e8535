// SPDX-License-Identifier: GPL
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2023 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/regmap.h>

#include "pablo-icpu.h"
#include "pablo-icpu-hw.h"
#include "pablo-debug.h"
#include <linux/moduleparam.h>

static struct icpu_logger _log = {
	.level = LOGLEVEL_INFO,
	.prefix = "[ICPU-HW-V13_0]",
};

struct icpu_logger *get_icpu_hw_log(void);
struct icpu_logger *get_icpu_hw_log(void)
{
	return &_log;
}

static struct io_ops {
	void (*write)(u32 addr, u32 val);
	u32 (*read)(u32 addr);
} __custom_io_ops;

static ulong debug_icpu_dual;
module_param(debug_icpu_dual, ulong, 0644);

#define ICPU_RESET_TIMEOUT			10000	/* 10ms */

/* HW CONFIGS */
#define ICPU_REG_OFFSET (0x4)
/* PMU */
#define ICPU_CPU_STATE_CONFIGURATION 0x0
#define ICPU_CPU_OPTION 0x2C
#define ICPU_CPU_OUT 0x40

/* MCTCTL_CORE */
#define ICPU_CPU0_PC_L 0x0
#define ICPU_CPU0_PC_H 0x4
#define ICPU_CPU0_STALL_CNT_L 0x8
#define ICPU_CPU0_STALL_CNT_H 0xC
#define ICPU_CPU1_PC_L 0x10
#define ICPU_CPU1_PC_H 0x14
#define ICPU_CPU1_STALL_CNT_L 0x18
#define ICPU_CPU1_STALL_CNT_H 0x1C
#define ICPU_CPU_ACTIVE_CNT_L 0x20
#define ICPU_CPU_ACTIVE_CNT_H 0x24
#define ICPU_CPU_MONITOR_ENABLE 0x2C
#define ICPU_CPU_MONITOR_ENABLE_DEFAULT 0x1F

/* MCUCTL_PERI */
#define ICPU_CPU_REMAPS0_NS_REG_OFFSET		0x0
#define ICPU_CPU_REMAPS0_S_REG_OFFSET		0x4
#define ICPU_CPU_REMAPD0_NS_REG_OFFSET		0x8
#define ICPU_CPU_REMAPD0_S_REG_OFFSET		0xC
#define ICPU_CPU_WFI_STATUS			0xC4
#define ICPU_CPU_AA64nAA32			0x10C

/* SYSCTRL */
#define ICPU_SYSCTRL_QCH_DISABLE		0x04
#define ICPU_SYSCTRL_AXI_TRANSFER_BLOCK 0x24
#define ICPU_SYSCTRL_MASTER_IP_SW_RESETn 0x2C

#define ICPU_MBOX_FROM_CC_INTR_NUM (0x5)
#define ICPU_MBOX_INTR_CLR_OFFSET (0x8)
#define ICPU_MBOX_FROM_CC_TO_HOST_0_INTR 0x1200
#define ICPU_MBOX_FROM_CC_TO_HOST_1_INTR 0x1204
#define ICPU_MBOX_FROM_CC_TO_HOST_2_INTR 0x1208
#define ICPU_MBOX_FROM_CC_TO_HOST_3_INTR 0x120C
#define ICPU_MBOX_FROM_CC_TO_HOST_4_INTR 0x1210
#define ICPU_MBOX_FROM_HOST_TO_CC_0_INTR 0x1400

/*C_STORE*/
/*C_STORE_CORE : 0x2498_0000*/
#define ICPU_C_STORE_STATUS 0x34
/*C_STORE_RDMA : 0x2499_0000*/
#define ICPU_C_STORE_REG_OFFSET (0x4)
#define ICPU_C_STORE_RDMA_MON_STATUS0 0x1B0
#define ICPU_C_STORE_RDMA_MON_STATUS1 0x1B4
#define ICPU_C_STORE_RDMA_MON_STATUS2 0x1B8
#define ICPU_C_STORE_RDMA_MON_STATUS3 0x1BC
/*C_STORE_WDMA : 0x249A_0000*/
#define ICPU_C_STORE_WDMA_MON_STATUS0 0x1B0
#define ICPU_C_STORE_WDMA_MON_STATUS1 0x1B4
#define ICPU_C_STORE_WDMA_MON_STATUS2 0x1B8
#define ICPU_C_STORE_WDMA_MON_STATUS3 0x1BC

/* Enables or releases the nCORERESET
 * 0 = Enables(Hold, Assert) reset
 * 1 = Releases reset
 */
static int __set_icpu_release_reset(
	void __iomem *sysctrl_base, struct regmap *reg_reset, u32 *bits, unsigned int on)
{
	int ret;
	unsigned int mask;
	unsigned int val;
	struct {
		u32 core0;
		u32 core1;
	} bit = { bits[0], bits[1] };

	if (!reg_reset) {
		ICPU_ERR("No pmureg remap");
		return 0;
	}

	if (IS_ENABLED(CONFIG_CAMERA_CIS_ZEBU_OBJ)) {
		writel(0x0, sysctrl_base + ICPU_SYSCTRL_AXI_TRANSFER_BLOCK);
		writel(0x3, sysctrl_base + ICPU_SYSCTRL_MASTER_IP_SW_RESETn);
		writel(0x0, sysctrl_base + ICPU_SYSCTRL_QCH_DISABLE);
	}

	if (debug_icpu_dual) {
		mask = debug_icpu_dual;
		val = on ? debug_icpu_dual : 0;
	} else {
		mask = BIT(bit.core0) | BIT(bit.core1);
		val = on ? mask : 0;
	}

	if (!IS_ENABLED(CONFIG_CAMERA_CIS_ZEBU_OBJ)) {
		ret = regmap_update_bits(reg_reset, ICPU_CPU_OUT, mask, val);
		if (ret) {
			ICPU_ERR("Failed to icpu pmureg %s (ICPU_CPU_OUT bits=%d, %d)",
				on ? "Release" : "Enable", bit.core0, bit.core1);
			return ret;
		}

		ret = regmap_update_bits(reg_reset, ICPU_CPU_OPTION, mask, val);
		if (ret) {
			ICPU_ERR("Failed to icpu pmureg %s (ICPU_CPU_OPTION bit=%d, %d): 0x%x",
				on ? "Release" : "Enable", bit.core0, bit.core1, ret);
			return ret;
		}
	} else {
		ret = regmap_update_bits(reg_reset, ICPU_CPU_STATE_CONFIGURATION, mask, val);
		if (ret) {
			ICPU_ERR("Failed to icpu pmureg %s (ICPU_CPU_STATE_CONFIGURATION bit=%d, %d)",
				on ? "Release" : "Enable", bit.core0, bit.core1);
		}
	}
	return ret;
}

static inline void __io_write(u32 addr, u32 val)
{
	void __iomem *reg;

	ICPU_INFO("addr: %x, val: %x", addr, val);

	if (__custom_io_ops.write) {
		__custom_io_ops.write(addr, val);
	} else {
		reg = ioremap(addr, 0x4);
		writel(val, reg);
		iounmap(reg);
	}
}

static inline u32 __io_read(u32 addr)
{
	void __iomem *reg;
	u32 val;

	if (__custom_io_ops.read) {
		val = __custom_io_ops.read(addr);
	} else {
		reg = ioremap(addr, 0x4);
		val = readl(reg);
		iounmap(reg);
	}
	ICPU_INFO("addr: %x, val: %x", addr, val);

	return val;
}

static int __wait_io_read(u32 addr, u32 mask, u32 val, u32 timeout_ms)
{
	const unsigned long duration = 150;
	u32 retry = timeout_ms * 1000 / duration / 2;

	while (((__io_read(addr) & mask) != val) && --retry)
		fsleep(duration);

	return retry ? 0 : -ETIMEDOUT;
}

#if (IS_ENABLED(CONFIG_CAMERA_CIS_ZEBU_OBJ))
static int __set_hw_cfg_for_veloce(struct regmap *reg_s2mpu)
{
	if (reg_s2mpu)
		regmap_write(reg_s2mpu, 0, 0xff);
	else
		ICPU_ERR("reg_s2mpu is NULL");

	return 0;
}
#endif

static int __set_base_addr(void __iomem *base_addr, u32 dst_addr)
{

	if (!base_addr)
		return -EINVAL;

	if (dst_addr == 0)
		return -EINVAL;

	/* source
	 * [31-1] : upper 31bit of source address. normally 0.
	 * [0] : remap enable
	 */
	dst_addr = dst_addr >> 4;

	writel(1, base_addr + ICPU_CPU_REMAPS0_NS_REG_OFFSET);
	writel(1, base_addr + ICPU_CPU_REMAPS0_S_REG_OFFSET);

	writel(dst_addr, base_addr + ICPU_CPU_REMAPD0_NS_REG_OFFSET);
	writel(dst_addr, base_addr + ICPU_CPU_REMAPD0_S_REG_OFFSET);

	return 0;
}

static int __set_aarch64(void __iomem *base_addr, bool aarch64)
{
	u32 value;

	if (!base_addr)
		return -EINVAL;

	value = aarch64 ? 0x3 : 0;
	writel(value, base_addr + ICPU_CPU_AA64nAA32);

	return 0;
}

static int __get_icpu_release_reset(struct regmap *reg_reset)
{
	u32 rst_release, mask, core_id;
	bool released;
	u32 ret = 0;

	if (!reg_reset)
		return ret;

	regmap_read(reg_reset, ICPU_CPU_OUT, &rst_release);
	regmap_read(reg_reset, ICPU_CPU_OPTION, &mask);

	for (core_id = 0; core_id < 2; core_id++) {
		released = BIT(core_id) & rst_release & mask;
		if (!released) {
			ICPU_ERR("CPU%d reset is NOT released!", core_id);
			ret = -EPROTO;
		}
	}

	return ret;
}

static int __wait_wfi_state_timeout(void __iomem *base_addr, struct regmap *reg_reset,
					u32 timeout_ms)
{
	int ret = 0;
	u32 wait_time = 0;
	u32 wfi_status;

	do {
		wfi_status = readl(base_addr + ICPU_CPU_WFI_STATUS);
		if (wfi_status == 0x3) {
			ICPU_INFO("wait ICPU_CPU_WFI_STATUS for %d ms", wait_time);
			break;
		}

		usleep_range(10000, 11000);
		wait_time += 10;
	} while (wait_time <= timeout_ms);

	if (wait_time > timeout_ms) {
		ICPU_ERR("wait ICPU_CPU_WFI_STATUS(0x%x) timeout!!", wfi_status);
		return -ETIMEDOUT;
	}

	/* HACK: Check whether each core reset has been released or not. */
	if (!IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON))
		ret = __get_icpu_release_reset(reg_reset);

	return ret;
}

static void __set_reg_sequence(struct icpu_io_sequence *seq)
{
	int i, ret;

	ICPU_INFO("E\n");

	for (i = 0; i < seq->num; i++) {
		if (seq->step[i].type == 0) {
			__io_write(seq->step[i].addr, seq->step[i].val);
		} else if (seq->step[i].type == 1) {
			ret = __wait_io_read(seq->step[i].addr, seq->step[i].mask, seq->step[i].val,
				seq->step[i].timeout);
			ICPU_ERR_IF(ret, "step[%d] Wait io read timeout!!, read val(0x%x)", i,
				__io_read(seq->step[i].addr));
		} else if (seq->step[i].type == 2) {
			/* timeout usec */
			udelay(seq->step[i].timeout);
		} else if (seq->step[i].type == 0xDEAD) {
			is_debug_s2d(true, "ICPU powerdown fail! panic requested!");
		} else {
			ICPU_ERR("step[%d] unknown type(%d)", i, seq->step[i].type);
		}
	}

	ICPU_INFO("X\n");
}

static void __print_debug_reg(struct icpu_hw_iomem_reg_base *reg_base, struct icpu_dbg_reg_info *info)
{
	u32 i, j;
	u32 c_store_rdma_busy, c_store_rdma_axi_busy, c_store_rdma_flush_done, c_store_rdma_mo;
	u32 c_store_wdma_busy, c_store_wdma_axi_busy, c_store_wdma_flush_done;
	u32 c_store_status, c_store_core_status;

	u32 mbox_from_cc_intr[ICPU_MBOX_FROM_CC_INTR_NUM], mbox_from_host_intr;
	u32 mbox_from_cc_intr_clr[ICPU_MBOX_FROM_CC_INTR_NUM], mbox_from_host_intr_clr;

	struct icpu_serial_dbg_reg_info *sdri;

	/* enable icpu monitor */
	iowrite32(1, reg_base->sysctrl_reg_base + ICPU_SYSCTRL_QCH_DISABLE);
	iowrite32(ICPU_CPU_MONITOR_ENABLE_DEFAULT, reg_base->mcuctl_core_reg_base + ICPU_CPU_MONITOR_ENABLE);

	/* print icpu monitor reg */
	ICPU_INFO("CPU0 PC H:0x%x, L:0x%x", ioread32(reg_base->mcuctl_core_reg_base + ICPU_CPU0_PC_H),
		ioread32(reg_base->mcuctl_core_reg_base + ICPU_CPU0_PC_L));
	ICPU_INFO("CPU0 STALL_CNT H:0x%x, L:0x%x",
		ioread32(reg_base->mcuctl_core_reg_base + ICPU_CPU0_STALL_CNT_H),
		ioread32(reg_base->mcuctl_core_reg_base + ICPU_CPU0_STALL_CNT_L));

	ICPU_INFO("CPU1 PC H:0x%x, L:0x%x", ioread32(reg_base->mcuctl_core_reg_base + ICPU_CPU1_PC_H),
		ioread32(reg_base->mcuctl_core_reg_base + ICPU_CPU1_PC_L));
	ICPU_INFO("CPU1 STALL_CNT H:0x%x, L:0x%x",
		ioread32(reg_base->mcuctl_core_reg_base + ICPU_CPU1_STALL_CNT_H),
		ioread32(reg_base->mcuctl_core_reg_base + ICPU_CPU1_STALL_CNT_L));

	ICPU_INFO("ACTIVE_CNT H:0x%x, L:0x%x", ioread32(reg_base->mcuctl_core_reg_base + ICPU_CPU_ACTIVE_CNT_H),
		ioread32(reg_base->mcuctl_core_reg_base + ICPU_CPU_ACTIVE_CNT_L));

	/* disable icpu monitor  */
	iowrite32(0, reg_base->mcuctl_core_reg_base + ICPU_CPU_MONITOR_ENABLE);
	iowrite32(0, reg_base->sysctrl_reg_base + ICPU_SYSCTRL_QCH_DISABLE);

	/* print icpu sysctrl dbg reg and mbox dbg reg */
	for (i = 0; i < info->num_sdri; i++) {
		sdri = &info->sdri[i];
		for (j = 0; j + 3 < sdri->num; j += 4) {
			ICPU_INFO("%s%d:0x%08x, %d:0x%08x, %d:0x%08x, %d:0x%08x", sdri->name,
				j, ioread32(reg_base->sysctrl_reg_base + sdri->start + (sizeof(u32) * j)),
				j + 1, ioread32(reg_base->sysctrl_reg_base + sdri->start + (sizeof(u32) * (j + 1))),
				j + 2, ioread32(reg_base->sysctrl_reg_base + sdri->start + (sizeof(u32) * (j + 2))),
				j + 3, ioread32(reg_base->sysctrl_reg_base + sdri->start + (sizeof(u32) * (j + 3))));
		}
	}

	/* print icpu mbox_from_cc_to_host_x_intr */
	for (i = 0; i < ICPU_MBOX_FROM_CC_INTR_NUM; i++) {
		mbox_from_cc_intr[i] = ioread32(reg_base->sysctrl_reg_base + ICPU_MBOX_FROM_CC_TO_HOST_0_INTR +
			(i * ICPU_REG_OFFSET));
		mbox_from_cc_intr_clr[i] = (mbox_from_cc_intr[i] >> ICPU_MBOX_INTR_CLR_OFFSET) & 0x1;
	}

	ICPU_INFO("MBOX_FROM_CC_TO_HOST_X_INTR:0x%x, 0x%x, 0x%x, 0x%x, 0x%x",
		mbox_from_cc_intr[0],
		mbox_from_cc_intr[1],
		mbox_from_cc_intr[2],
		mbox_from_cc_intr[3],
		mbox_from_cc_intr[4]);

	/* print icpu mbox_from_host_to_cc_0_intr */
	mbox_from_host_intr = ioread32(reg_base->sysctrl_reg_base + ICPU_MBOX_FROM_HOST_TO_CC_0_INTR);
	mbox_from_host_intr_clr = (mbox_from_host_intr >> ICPU_MBOX_INTR_CLR_OFFSET) & 0x1;

	ICPU_INFO("MBOX_FROM_HOST_TO_CC_0_INTR :0x%x",
		mbox_from_host_intr);

	/* print icpu mbox_from_cc_to_host_x_intr_clr and mbox_from_host_to_cc_0_intr_clr */
	ICPU_INFO("MBOX_FROM_CC_INT_CLR:(0x%x, 0x%x, 0x%x, 0x%x, 0x%x), MBOX_FROM_HOST_INT_CLR:0x%x",
		mbox_from_cc_intr_clr[0], mbox_from_cc_intr_clr[1], mbox_from_cc_intr_clr[2],
		mbox_from_cc_intr_clr[3], mbox_from_cc_intr_clr[4], mbox_from_host_intr_clr);

	if (!reg_base->cstore_rdma_reg_base) {
		ICPU_INFO("failed to get cstore_rdma_reg_base");
		return;
	}
	if (!reg_base->cstore_wdma_reg_base) {
		ICPU_INFO("failed to get cstore_wdma_reg_base");
		return;
	}
	/*
	 * c_store_rdma_busy : c_store_status[0]
	 * c_store_rdma_axi_busy : c_store_status[1]
	 * c_store_rdma_flush_done: c_store_status[2]
	 * c_store_wdma_busy : c_store_status[3]
	 * c_store_wdma_axi_busy : c_store_status[4]
	 * c_store_wdma_flush_done; : c_store_status[5]
	 * c_store_core_status : c_store_status[7:6]
	 * c_store_rdma_mo : rdma_mon_status0[16]
	 */
	c_store_status = ioread32(reg_base->cstore_reg_base + ICPU_C_STORE_STATUS);
	c_store_rdma_busy = (c_store_status) & 0x1;
	c_store_rdma_axi_busy = (c_store_status >> 1) & 0x1;
	c_store_rdma_flush_done = (c_store_status >> 2) & 0x1;
	c_store_wdma_busy = (c_store_status >> 3) & 0x1;
	c_store_wdma_axi_busy = (c_store_status >> 4) & 0x1;
	c_store_wdma_flush_done = (c_store_status >> 5) & 0x1;
	c_store_core_status = (c_store_status >> 6) & 0x3;
	c_store_rdma_mo = (ioread32(reg_base->cstore_rdma_reg_base +  ICPU_C_STORE_RDMA_MON_STATUS0) >> 16) & 0x1;

	/* print icpu cstore rdma/wdma status */
	ICPU_INFO("C_STORE_RDMA BUSY:0x%x, AXI_BUSY:0x%x, FLUSH_DONE:0x%x, MO:0x%x",
		c_store_rdma_busy, c_store_rdma_axi_busy, c_store_rdma_flush_done, c_store_rdma_mo);
	ICPU_INFO("C_STORE_WDMA BUSY:0x%x, AXI_BUSY:0x%x, FLUSH_DONE:0x%x",
		c_store_wdma_busy, c_store_wdma_axi_busy, c_store_wdma_flush_done);
}

static u32 __get_debug_num_cores(void)
{
	return debug_icpu_dual;
}

static void __panic_handler(struct icpu_hw_iomem_reg_base *reg_base, struct icpu_dbg_reg_info *info)
{
	__print_debug_reg(reg_base, info);
}

static void __set_debug_reg(void __iomem *sysctrl_base,
		struct icpu_serial_dbg_reg_info *sdri, u32 index, u32 val)
{
	if (!sdri) {
		ICPU_ERR("dbg reg info is NULL");
		return;
	}

	if (index >= sdri->num) {
		ICPU_ERR("invalid %s index(%d/%d)", sdri->name, index, sdri->num);
		return;
	}

	ICPU_INFO("%s index(%d), val(0x%x)", sdri->name, index, val);
	iowrite32(val, sysctrl_base + sdri->start + sizeof(u32) * index);
}

void icpu_hw_init(struct icpu_hw *hw)
{
	memset(hw, 0x0, sizeof(struct icpu_hw));

	hw->set_base_addr = __set_base_addr;
	hw->set_aarch64 = __set_aarch64;
#if (IS_ENABLED(CONFIG_CAMERA_CIS_ZEBU_OBJ))
	hw->hw_misc_prepare = __set_hw_cfg_for_veloce;
#endif
	hw->release_reset = __set_icpu_release_reset;
	hw->wait_wfi_state_timeout = __wait_wfi_state_timeout;
	hw->set_reg_sequence = __set_reg_sequence;
	hw->panic_handler = __panic_handler;
	hw->set_debug_reg = __set_debug_reg;
	hw->print_debug_reg = __print_debug_reg;
	hw->get_debug_num_cores = __get_debug_num_cores;

	__custom_io_ops.read = 0;
	__custom_io_ops.write = 0;
}
KUNIT_EXPORT_SYMBOL(icpu_hw_init);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
void icpu_hw_config_io_ops(void *write, void *read)
{
	__custom_io_ops.write = write;
	__custom_io_ops.read = read;
}
KUNIT_EXPORT_SYMBOL(icpu_hw_config_io_ops);

void icpu_hw_reset_io_ops(void)
{
	__custom_io_ops.read = 0;
	__custom_io_ops.write = 0;
}
KUNIT_EXPORT_SYMBOL(icpu_hw_reset_io_ops);

void icpu_hw_set_debug_num_core(u32 n)
{
	debug_icpu_dual = n;
}
KUNIT_EXPORT_SYMBOL(icpu_hw_set_debug_num_core);
#endif

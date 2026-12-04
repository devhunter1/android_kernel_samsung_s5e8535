// SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note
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

#include <linux/version.h>
#include <linux/delay.h>
#include <linux/stm.h>
#include <linux/iommu.h>
#include <soc/samsung/exynos/exynos-soc.h>
#include <linux/atomic.h>
#include <linux/sched/clock.h>
#include <linux/coresight.h>
#include <linux/clockchips.h>

#include "../../clocksources/exynos_mct_v3.h"
#include "npu-log.h"
#include "include/npu-config.h"
#include "include/npu-common.h"
#include "npu-device.h"
#include "npu-system.h"
#include "npu-util-regs.h"
#include "include/npu-stm-soc.h"
#include "npu-if-session-protodrv.h"
#include "npu-hw-device.h"
#include "dsp-dhcp.h"

#if IS_ENABLED(CONFIG_NPU_STM_NEED_BUSP_DIV)
#define NPU_STM_NEED_BUSP_DIV	(0x1)
#else
#define NPU_STM_NEED_BUSP_DIV	(0x0)
#endif

static const u32 VALID_STM_TABLE_ID[] = {
	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
	0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
	0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
	0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F,
};

/* Constants for STM_SEL SFR for SYNC signal -> USD0[0:15] is available */
static const u32 STM_SEL_SYNC = 0x78;		/* [6:4] = 0b111 / [3:0] = 0b0001 */

/* ARM Lock Access Register */
static const u32 NPU_CORESIGHT_LAR = 0xfb0;

static void update_stm_ts_stat(void);
static u32 get_stm_trace_set(void);
static int __enable_npu_stm_sfr(struct npu_system *system, u32 stm_sel, int hid);
static int __stm_sync(struct npu_system *system, unsigned int need_sync);

/* To pass system reference to link/unlink call back */
static int npu_stm_link(struct stm_source_data *data);
static void npu_stm_unlink(struct stm_source_data *data);

/* Value of npu_stm_data.enabled */
enum npu_stm_enabled {
	NPU_STM_DISABLED = 0,
	NPU_STM_ENABLED,
};

enum npu_stm_sync_enable {
	NPU_STM_SYNC_DISABLED = 0,
	NPU_STM_SYNC_ENABLED,
};

struct npu_stm_data {
	struct stm_source_data	stm_source_data;
	struct npu_system	*system;
	atomic_t		enabled;
	atomic_t		probed;
	atomic_t		guarantee;
	atomic_t		guarantee_working;
	unsigned int		enable_cnt;
	unsigned int		sdma_vc_set;
};

static struct npu_stm_data npu_stm_data = {
	.stm_source_data = {
		.nr_chans = 1,
		.name = "Exynos-NPU",
		.link = npu_stm_link,
		.unlink = npu_stm_unlink,
	},
	.system = NULL,
	.enabled = ATOMIC_INIT(NPU_STM_DISABLED),
	.probed = ATOMIC_INIT(0),
	.guarantee = ATOMIC_INIT(0),
	.guarantee_working = ATOMIC_INIT(0),
	.enable_cnt = 0,
	.sdma_vc_set = 0,
};

/**************************************************************************
 * STM timestamp synchronizer sysfs interface
 */
static const unsigned long OSC_CLK_DEFAULT = 26;
static const u32 TRACE_SET_MASK = 0xFF;

/* Definition for STM register offsets */
enum {
	STMHEER		= 0xD00,
	STMHETER	= 0xD20,
	STMHEBSR	= 0xD60,
	STMHEMCR	= 0xD64,
} stm_regs_e;

struct npu_stm_ts_stat {
	unsigned long long kmsg_time_ns;
	u64 stm_val;
	unsigned long stm_rate;
	u32 trace_set;
	struct npu_iomem_area *sfr_mct_g;
};
static struct npu_stm_ts_stat npu_stm_ts_stat = {
	.kmsg_time_ns = 0,
	.stm_val = 0,
	.stm_rate = OSC_CLK_DEFAULT,
	.trace_set = 0,
};

static inline void NPU_CS_LOCK(void __iomem *addr) {
	do {
		/* Wait for things to settle */
		mb();
		writel_relaxed(0x0, addr + NPU_CORESIGHT_LAR);
	} while (0);
}

static inline void NPU_CS_UNLOCK(void __iomem *addr)
{
	do {
		writel_relaxed(CORESIGHT_UNLOCK, addr + NPU_CORESIGHT_LAR);
		/* Make sure everyone has seen this */
		mb();
	} while (0);
}

static int __npu_stm_sync(struct npu_system *system)
{
	return __stm_sync(system, NPU_STM_SYNC_DISABLED);
}

static void npu_update_stm_ts_stat(void)
{
	update_stm_ts_stat();
}

static int npu_enable_stm_sfr(struct npu_system *system, int hid)
{
	return __enable_npu_stm_sfr(system, get_stm_trace_set(), hid);
}

static void npu_stm_set_stm_sel(struct npu_system *system, u32 stm_sel)
{
	/* TODO : how to support multi sfr name */
	npu_write_hw_reg(npu_get_io_area(system, "sfrnpucon"), 0x20014, (stm_sel << 4), 0x000001F0, 0);
	npu_info("STM sel : 0x%x\n", stm_sel);
}

/* MCT means multi core timer */
static u64 read_global_mct_64(void)
{
	unsigned int lo, hi, hi2;

	hi2 = npu_read_hw_reg(npu_stm_ts_stat.sfr_mct_g, EXYNOS_MCT_CNT_U, 0xFFFFFFFF, 0);
	do {
		hi = hi2;
		lo = npu_read_hw_reg(npu_stm_ts_stat.sfr_mct_g, EXYNOS_MCT_CNT_L, 0xFFFFFFFF, 0);
		hi2 = npu_read_hw_reg(npu_stm_ts_stat.sfr_mct_g, EXYNOS_MCT_CNT_U, 0xFFFFFFFF, 0);
	} while (hi != hi2);

	return ((u64)hi << 32) | lo;
}

static ssize_t stm_ts_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	int ret;
	unsigned long long kmsg_time_us;
	u64 stm_val_us;

	/* Calculate rounded value to micro seconds */
	kmsg_time_us = (npu_stm_ts_stat.kmsg_time_ns + 500) / 1000;
	stm_val_us =
		(npu_stm_ts_stat.stm_val + (npu_stm_ts_stat.stm_rate / 2))
		/ npu_stm_ts_stat.stm_rate;

	ret = scnprintf(buf, PAGE_SIZE,
		"STM timestamp status :\n"
		" - kmsg_time : %llu us\n"
		" - kmsg_raw_time : %llu\n"
		" - STM time : %llu us\n"
		" - STM raw_time : %llu\n"
		" - STM TS rate : %lu MHz\n"
		" - Trace set : %02x\n",
		kmsg_time_us, npu_stm_ts_stat.kmsg_time_ns,
		stm_val_us, npu_stm_ts_stat.stm_val,
		npu_stm_ts_stat.stm_rate,
		npu_stm_ts_stat.trace_set);

	return ret;
}

static ssize_t stm_ts_store(
	struct device *dev, struct device_attribute *attr,
	const char *buf, size_t len)
{
	unsigned long trace_set;
	int ret;
	size_t i;

	ret = kstrtoul(buf, 16, &trace_set);
	if (ret) {
		ret = -EFAULT;
		npu_err("Failed to parsing trace set. ret = %d\n", ret);
		return ret;
	}

	for (i = 0; i < ARRAY_SIZE(VALID_STM_TABLE_ID); i++) {
		if ((u32)trace_set == VALID_STM_TABLE_ID[i]) {
			npu_stm_ts_stat.trace_set = ((u32)trace_set & TRACE_SET_MASK);
			npu_info("STM table id : 0x%x\n", npu_stm_ts_stat.trace_set);
			return len;
		}
	}

	/* No matching trace set */
	return -EINVAL;
}

/*
 * sysfs attribute for STM Timestamp stat
 *   name = dev_attr_stm_ts
 *   show = stm_ts_show
 *   store = stm_ts_store
 */
static DEVICE_ATTR_RW(stm_ts);

static ssize_t stm_guarantee_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	if (atomic_read(&npu_stm_data.guarantee))
		buf[0] = '1';
	else
		buf[0] = '0';

	buf[1] = '\n';

	return 2;
}

static ssize_t stm_guarantee_store(
	struct device *dev, struct device_attribute *attr,
	const char *buf, size_t len)
{
	if (len <= 0)
		return 0;

	switch (buf[0]) {
	case '0':
		atomic_set(&npu_stm_data.guarantee, 0);
		return len;
	case '1':
		atomic_set(&npu_stm_data.guarantee, 1);
		return len;
	default:
		return -EOPNOTSUPP;
	}
}

/*
 * sysfs attribute for guaranteed STM
 *   name = dev_attr_stm_guarantee
 *   show = stm_guarantee_show
 *   store = stm_guarantee_store
 */
static DEVICE_ATTR_RW(stm_guarantee);

static ssize_t stm_qactive_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	int ret = 0;
	u32 cssys_cpucl0_qactive, cssys_npu_qactive;
	struct npu_device *device;
	struct npu_hw_device *hdev;

	device = container_of(npu_stm_data.system, struct npu_device, system);
	if (!device) {
		ret = -EINVAL;
		npu_err("Failed to get npu_device\n");
		goto p_err;
	}

	npu_hwdev_register_hwdevs(device, npu_stm_data.system);
	hdev = npu_stm_data.system->hwdev_list[NPU_HWDEV_ID_DNC];

	if (hdev) {
		ret = pm_runtime_get_sync(hdev->dev);
		if (ret) {
			npu_err("fail in runtime resume(%d)\n", ret);
			ret = -EINVAL;
			goto p_err;
		}
	}

	cssys_cpucl0_qactive =
		npu_read_hw_reg(npu_get_io_area(npu_stm_data.system, "sfrcoresight"), 0x2C, 0xFFFFFFFF, 0);
#ifdef NPU_USE_CORESIGHT_NEW_CSLOCK
	cssys_npu_qactive =
		npu_smc_read_hw_reg(npu_get_io_area(npu_stm_data.system, "sfrcssys_npu"), 0x2C, 0xFFFFFFFF, 0);
#else
	cssys_npu_qactive =
		npu_read_hw_reg(npu_get_io_area(npu_stm_data.system, "sfrcssys_npu"), 0x2C, 0xFFFFFFFF, 0);
#endif
	ret = scnprintf(buf, PAGE_SIZE, "QACTIVE - cssys_cpucl0(0x%x), cssys_npu(0x%x)\n",
						cssys_cpucl0_qactive, cssys_npu_qactive);

	if (hdev) {
		int ret2 = 0;
		ret2 = pm_runtime_put_sync(hdev->dev);
		if (ret2) {
			npu_err("fail in runtime suspend(%d)\n", ret2);
			ret = -EINVAL;
			goto p_err;
		}
	}
p_err:
	return ret;
}

static ssize_t stm_qactive_store(
	struct device *dev, struct device_attribute *attr,
	const char *buf, size_t len)
{
	int ret = 0;
	unsigned int x = 0;

	struct npu_device *device;
	struct npu_hw_device *hdev;

	device = container_of(npu_stm_data.system, struct npu_device, system);
	if (!device) {
		ret = -EINVAL;
		npu_err("Failed to get npu_device\n");
		goto p_err;
	}

	npu_hwdev_register_hwdevs(device, npu_stm_data.system);
	hdev = npu_stm_data.system->hwdev_list[NPU_HWDEV_ID_DNC];

	if (hdev) {
		ret = pm_runtime_get_sync(hdev->dev);
		if (ret) {
			npu_err("fail in runtime resume(%d)\n", ret);
			ret = -EINVAL;
			goto p_err;
		}
	}

	if (sscanf(buf, "%u", &x) > 0) {
		if (x > 2) {
			npu_err("Invalid qactive setting : 0x%x, please input 0(off) or 1(on)\n", x);
			ret = -EOPNOTSUPP;
			goto p_err;
		}
	}

	if (x) {
		npu_write_hw_reg(npu_get_io_area(npu_stm_data.system, "sfrcoresight"), 0x2C, 0x1, 0x00000001, 0);
#ifdef NPU_USE_CORESIGHT_NEW_CSLOCK
		npu_smc_write_hw_reg(npu_get_io_area(npu_stm_data.system, "sfrcssys_npu"), 0x2C, 0x1, 0x00000001, 0);
#else
		npu_write_hw_reg(npu_get_io_area(npu_stm_data.system, "sfrcssys_npu"), 0x2C, 0x1, 0x00000001, 0);
#endif
	} else {
		npu_write_hw_reg(npu_get_io_area(npu_stm_data.system, "sfrcoresight"), 0x2C, 0x0, 0x00000001, 0);
#ifdef NPU_USE_CORESIGHT_NEW_CSLOCK
		npu_smc_write_hw_reg(npu_get_io_area(npu_stm_data.system, "sfrcssys_npu"), 0x2C, 0x0, 0x00000001, 0);
#else
		npu_write_hw_reg(npu_get_io_area(npu_stm_data.system, "sfrcssys_npu"), 0x2C, 0x0, 0x00000001, 0);
#endif
	}

	ret = len;

	if (hdev) {
		int ret2 = 0;
		ret2 = pm_runtime_put_sync(hdev->dev);
		if (ret2) {
			npu_err("fail in runtime suspend(%d)\n", ret2);
			ret = -EINVAL;
			goto p_err;
		}
	}
p_err:
	return ret;
}

static DEVICE_ATTR_RW(stm_qactive);

static ssize_t stm_sdma_vc_set_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	int ret = 0;

	ret = scnprintf(buf, PAGE_SIZE, "sdma_vc_set : 0x%x\n",npu_stm_data.sdma_vc_set);

	return ret;
}

static ssize_t stm_sdma_vc_set_store(
	struct device *dev, struct device_attribute *attr,
	const char *buf, size_t len)
{
	int ret = 0;
	unsigned int x = 0;

	if (sscanf(buf, "%u", &x) > 0) {
		if (x > 2) {
			npu_err("Invalid sdma_vc_set setting : 0x%x, please input 0(0-15) or 1(16-31)\n", x);
			ret = -EOPNOTSUPP;
			goto err_exit;
		}
	}

	npu_stm_data.sdma_vc_set = x;

	ret = len;
err_exit:
	return ret;
}

static DEVICE_ATTR_RW(stm_sdma_vc_set);

/* Register SYSFS entry and initialize MCT clock rate */
static int register_stm_ts_sysfs(struct npu_system *system)
{
	int ret = 0;
	struct clk *mct_clk;
	struct npu_device *device = container_of(system, struct npu_device, system);

	/* Create SYSFS entry for Guaranteed STM setting */
	ret = sysfs_create_file(&device->dev->kobj, &dev_attr_stm_guarantee.attr);
	if (ret) {
		probe_err("sysfs_create_file error : ret = %d\n", ret);
		goto err_exit;
	}

	/* Create SYSFS entry for STM Timestamp check */
	ret = sysfs_create_file(&device->dev->kobj, &dev_attr_stm_ts.attr);
	if (ret) {
		probe_err("sysfs_create_file error : ret = %d\n", ret);
		goto err_exit;
	}

	ret = sysfs_create_file(&device->dev->kobj, &dev_attr_stm_qactive.attr);
	if (ret) {
		probe_err("sysfs_create_file error : ret = %d\n", ret);
		goto err_exit;
	}

	ret = sysfs_create_file(&device->dev->kobj, &dev_attr_stm_sdma_vc_set.attr);
	if (ret) {
		probe_err("sysfs_create_file error : ret = %d\n", ret);
		goto err_exit;
	}

	mct_clk = clk_get(NULL, "fin_pll");
	if (IS_ERR(mct_clk))
		npu_stm_ts_stat.stm_rate = OSC_CLK_DEFAULT;
	else
		npu_stm_ts_stat.stm_rate = clk_get_rate(mct_clk) / 1000000;

	npu_stm_ts_stat.sfr_mct_g = npu_get_io_area(system, "sfrmctg");

err_exit:
	return ret;
}

/* Make sync point of MCT and kernel clock */
static void update_stm_ts_stat(void)
{
	/* Get timer value */
	npu_stm_ts_stat.stm_val = read_global_mct_64();
	npu_stm_ts_stat.kmsg_time_ns = sched_clock();
}

static u32 get_stm_trace_set(void)
{
	return npu_stm_ts_stat.trace_set;
}

/*********************************************************
 * STM managing functions
 */
static int __busp_div_1to1(struct npu_system *system, int enable_div)
{
	int ret = 0;

	if (!enable_div)
		return ret;

	ret = npu_cmd_map(system, "buspdiv1to1");

	if (ret) {
		npu_err("Failed to write registers on busp_div_1to1_regs array (%d)\n", ret);
		goto err_exit;
	}

	npu_info("BUSP divider is set to 1:1. Guaranteed STM available.\n");
err_exit:
	return ret;
}

static int __busp_div_1to4(struct npu_system *system, int enable_div)
{
	int ret = 0;

	if (!enable_div)
		return ret;

	ret = npu_cmd_map(system, "buspdiv1to4");

	if (ret) {
		npu_err("Failed to write registers on busp_div_1to4_regs array (%d)\n", ret);
		goto err_exit;
	}

	npu_info("BUSP divider is restored to 1:4. Guaranteed STM no longer available.\n");
err_exit:
	return ret;
}

static int __enable_npu_stm_sfr(struct npu_system *system, u32 stm_sel, int hid)
{
	int ret = 0;

	npu_info("hid : %d\n", hid);

//	if (!npu_stm_data.enable_cnt) {
//		npu_info("enable stm for dnc\n");
//		ret = npu_cmd_map(system, "enstmnpucon");
//		npu_stm_data.enable_cnt++;
//		if (stm_sel != 0xCAFE)
//			npu_stm_set_stm_sel(system, stm_sel);
//	}

	if (stm_sel != 0xCAFE)
		npu_stm_set_stm_sel(system, stm_sel);

	if (hid & NPU_HWDEV_ID_DNC) {
		npu_info("enable stm for dnc\n");
#if IS_ENABLED(CONFIG_SOC_S5E9965)
		ret = npu_cmd_map(system, "enstmnpucon");
#else
		ret = npu_cmd_map(system, "enstmdnc");
#endif
	} else if (hid & NPU_HWDEV_ID_DSP) {
		npu_info("enable stm for dsp\n");
#if IS_ENABLED(CONFIG_SOC_S5E9965)
		ret = npu_cmd_map(system, "enstmnpucon");
		ret = npu_cmd_map(system, "enstmnpusp");
#else
		ret = npu_cmd_map(system, "enstmdnc");
		ret = npu_cmd_map(system, "enstmdsp");
#endif
//		npu_stm_data.enable_cnt++;
	} else if (hid & NPU_HWDEV_ID_NPU) {
		npu_info("enable stm for npu\n");
#if IS_ENABLED(CONFIG_SOC_S5E9965)
		ret = npu_cmd_map(system, "enstmnpucon");
		ret = npu_cmd_map(system, "enstmnpu");
#else
		ret = npu_cmd_map(system, "enstmdnc");
		ret = npu_cmd_map(system, "enstmnpu");
#endif
//		npu_stm_data.enable_cnt++;
	}

	if (!npu_stm_data.enable_cnt) {
		if (!npu_stm_data.sdma_vc_set) {
#if IS_ENABLED(CONFIG_SOC_S5E9965)
			ret = npu_cmd_map(npu_stm_data.system, "npudma_vc0");
#else
			ret = npu_cmd_map(npu_stm_data.system, "sdma_vc0");
#endif
		} else {
#if !IS_ENABLED(CONFIG_SOC_S5E9965)
			ret = npu_cmd_map(npu_stm_data.system, "sdma_vc1");
#endif
		}
	}

	if (ret) {
		npu_err("Failed to write registers on enable_npu_stm_regs array (%d)\n", ret);
		goto err_exit;
	}

	npu_info("STM enabled(%d), sdma_vc_set(0x%x)\n", hid, npu_stm_data.sdma_vc_set);
err_exit:
	return ret;
}

static int __disable_npu_stm_sfr(struct npu_system *system, int hid)
{
	int ret = 0;

	npu_info("hid : %d\n", hid);

	if (hid & NPU_HWDEV_ID_DNC) {
		npu_info("disable stm for dnc\n");
#if IS_ENABLED(CONFIG_SOC_S5E9965)
		ret = npu_cmd_map(system, "disstmnpucon");
#else
		ret = npu_cmd_map(system, "disstmdnc");
#endif
	} else if (hid & NPU_HWDEV_ID_DSP) {
		npu_info("disable stm for dsp\n");
#if IS_ENABLED(CONFIG_SOC_S5E9965)
		ret = npu_cmd_map(system, "disstmnpusp");
		ret = npu_cmd_map(system, "disstmnpucon");
#else
		ret = npu_cmd_map(system, "disstmdsp");
		ret = npu_cmd_map(system, "disstmdnc");
#endif
	} else if (hid & NPU_HWDEV_ID_NPU) {
		npu_info("disable stm for npu\n");
		ret = npu_cmd_map(system, "disstmnpu");
#if IS_ENABLED(CONFIG_SOC_S5E9965)
		ret = npu_cmd_map(system, "disstmnpucon");
#else
		ret = npu_cmd_map(system, "disstmdnc");
#endif
	}
	if (ret) {
		npu_err("Failed to write registers on disable_npu_stm_regs array (%d)\n", ret);
		goto err_exit;
	}

	npu_info("STM disabled(%d)\n", hid);
err_exit:
	return ret;
}

#ifdef NPU_USE_CORESIGHT_NEW_CSLOCK
/*
 * Allow all 64 HW events generated in NPU pass through the CoreSight path.
 * Current CoreSight driver implementation only allows either 0~31th or 32~63th
 * can be traced, but not both, while the CoreSight hardware can trace
 * 64 events at once. This function manually overrides STMHEBSR, STMHETER and STMHEER
 * to make the events traced.
 */
static int npu_stm_allow_64_trace(struct npu_system *system)
{
	int	ret = 0;
	u32	old_hemcr;	/* Backup of current STMHEMCR value */
	u32	old_hemcr_1;	/* Backup of current STMHEMCR value */

	/* Unlock STM register for writing */
	NPU_CS_UNLOCK(npu_get_io_area(system, "sfrstm")->vaddr);

	old_hemcr = npu_smc_read_hw_reg(npu_get_io_area(system, "sfrstm"), STMHEMCR, 0xFFFFFFFF, 0);

	/* Stop STM before set trace configuration : Settings are in effect after restarting */
	/* Enable events both bank 0 and 1 */
	ret = npu_cmd_map(system, "allow64stm");
	if (ret) {
		npu_err("Failed to write registers on probe_npu_stm_regs array (%d)\n", ret);
		goto err_exit;
	}

	/* Restore STMHEMCR */
	npu_smc_write_hw_reg(npu_get_io_area(system, "sfrstm"), STMHEMCR, old_hemcr, 0xFFFFFFFF, 0);

	/* Lock the STM SFR again */
	NPU_CS_LOCK(npu_get_io_area(system, "sfrstm")->vaddr);

	NPU_CS_UNLOCK(npu_get_io_area(system, "sfrstm1")->vaddr);

	old_hemcr_1 = npu_smc_read_hw_reg(npu_get_io_area(system, "sfrstm1"), STMHEMCR, 0xFFFFFFFF, 0);

	/* Stop STM before set trace configuration : Settings are in effect after restarting */
	/* Enable events both bank 0 and 1 */
	ret = npu_cmd_map(system, "allow64stm1");
	if (ret) {
		npu_err("Failed to write registers on probe_npu_stm_regs array (%d)\n", ret);
		goto err_exit_stm1;
	}

	/* Restore STMHEMCR */
	npu_smc_write_hw_reg(npu_get_io_area(system, "sfrstm1"), STMHEMCR, old_hemcr_1, 0xFFFFFFFF, 0);

	/* Lock the STM SFR again */
	NPU_CS_LOCK(npu_get_io_area(system, "sfrstm1")->vaddr);

	npu_dbg("128 STM events are enabled\n");
	return ret;

err_exit:
	/* Lock the STM SFR again */
	NPU_CS_LOCK(npu_get_io_area(system, "sfrstm")->vaddr);
	return ret;

err_exit_stm1:
	/* Lock the STM SFR again */
	NPU_CS_LOCK(npu_get_io_area(system, "sfrstm1")->vaddr);
	return ret;
}
#else
/*
 * Allow all 64 HW events generated in NPU pass through the CoreSight path.
 * Current CoreSight driver implementation only allows either 0~31th or 32~63th
 * can be traced, but not both, while the CoreSight hardware can trace
 * 64 events at once. This function manually overrides STMHEBSR, STMHETER and STMHEER
 * to make the events traced.
 */
static int npu_stm_allow_64_trace(struct npu_system *system)
{
	int	ret = 0;
	u32	old_hemcr;	/* Backup of current STMHEMCR value */
	u32	old_hemcr_1;	/* Backup of current STMHEMCR value */

	/* Unlock STM register for writing */
	NPU_CS_UNLOCK(npu_get_io_area(system, "sfrstm")->vaddr);

	old_hemcr = npu_read_hw_reg(npu_get_io_area(system, "sfrstm"), STMHEMCR, 0xFFFFFFFF, 0);

	/* Stop STM before set trace configuration : Settings are in effect after restarting */
	/* Enable events both bank 0 and 1 */
	ret = npu_cmd_map(system, "allow64ns");
	if (ret) {
		npu_err("Failed to write registers on probe_npu_stm_regs array (%d)\n", ret);
		goto err_exit;
	}

	/* Restore STMHEMCR */
	npu_write_hw_reg(npu_get_io_area(system, "sfrstm"), STMHEMCR, old_hemcr, 0xFFFFFFFF, 0);

	/* Lock the STM SFR again */
	NPU_CS_LOCK(npu_get_io_area(system, "sfrstm")->vaddr);

	NPU_CS_UNLOCK(npu_get_io_area(system, "sfrstm1")->vaddr);

	old_hemcr_1 = npu_read_hw_reg(npu_get_io_area(system, "sfrstm1"), STMHEMCR, 0xFFFFFFFF, 0);

	/* Stop STM before set trace configuration : Settings are in effect after restarting */
	/* Enable events both bank 0 and 1 */
	ret = npu_cmd_map(system, "allow64ns1");
	if (ret) {
		npu_err("Failed to write registers on probe_npu_stm_regs array (%d)\n", ret);
		goto err_exit_stm1;
	}

	/* Restore STMHEMCR */
	npu_write_hw_reg(npu_get_io_area(system, "sfrstm1"), STMHEMCR, old_hemcr_1, 0xFFFFFFFF, 0);

	/* Lock the STM SFR again */
	NPU_CS_LOCK(npu_get_io_area(system, "sfrstm1")->vaddr);

	npu_dbg("128 STM events are enabled\n");
	return ret;

err_exit:
	/* Lock the STM SFR again */
	NPU_CS_LOCK(npu_get_io_area(system, "sfrstm")->vaddr);
	return ret;

err_exit_stm1:
	/* Lock the STM SFR again */
	NPU_CS_LOCK(npu_get_io_area(system, "sfrstm1")->vaddr);
	return ret;
}

#endif

/*
 * Write SYNC_EVENT_SEQ to lower 16b part of STM_SFR0 with STM_SYNC_DELAY_US.
 * This function will be a match point when synching timestamp of
 * STM and ftrace
 */
static void stm_sync_signal(struct npu_system *system)
{
	int	ret;

	ret = npu_cmd_map(system, "syncevent");

	if (ret)
		npu_err("Failed to write registers on sync_event_seq array (%d)\n", ret);
}

/*
 * Make Sync HW signal
 * STM source of DNC will be switched to DSP #1 temporary, to enable host-triggerd signal.
 */
static int __stm_sync(struct npu_system *system, unsigned int need_sync)
{
	u32	ret = 0;

	if (need_sync == NPU_STM_SYNC_DISABLED)
		return 0;

	/* Enable STM with DSP #1 setting */
	ret = __enable_npu_stm_sfr(system, STM_SEL_SYNC, 0);
	if (ret) {
		npu_err("__enable_npu_stm_sfr failed : %d\n", ret);
		goto err_exit;
	}

	/* Post 8 STM trigger, with 100us delay */
	npu_info("Start STM sync.\n");
	stm_sync_signal(system);

	/* Update timestamp */
	update_stm_ts_stat();

	/* Disable STM */
	ret = __disable_npu_stm_sfr(system, 0);
	if (ret) {
		npu_err("__disable_npu_stm_sfr failed : %d\n", ret);
		goto err_exit;
	}

err_exit:
	return ret;
}

/*********************************************************
 * STM Link / Unlink handlers
 */
/* Helper function to invoke npu_stm_enable or npu_stm_disable if NPU is currently running */
static int npu_stm_enable_if_running(struct npu_system *system)
{
	if (npu_if_session_protodrv_is_opened())
		return npu_stm_enable(system, 0);

	npu_info("STM enabling will be deferred until the block power enabled.\n");
	return 0;
}

static int npu_stm_disable_if_running(struct npu_system *system)
{
	if (npu_if_session_protodrv_is_opened())
		return npu_stm_disable(system, 0);

	npu_info("STM disabling is not necessary when block power is off.\n");
	return 0;
}


static int npu_stm_link(struct stm_source_data *data)
{
	int ret = 0;

	struct npu_stm_data *npu_stm
		= container_of(data, struct npu_stm_data, stm_source_data);
	npu_info("called : data = %p, system = %p\n", data, npu_stm->system);

	/* Enable full STM events */
	ret = npu_stm_allow_64_trace(npu_stm->system);
	if (ret) {
		npu_err("npu_stm_allow_64_trace failed : %d\n", ret);
		goto err_exit;
	}

	/* Invoke enable_npu_stm if the state is changed */
	if (atomic_cmpxchg(&npu_stm->enabled, NPU_STM_DISABLED, NPU_STM_ENABLED)
		== NPU_STM_DISABLED) {

		npu_info("Do enable_npu_stm\n");
		if (likely(npu_stm->system)) {
			ret = npu_stm_enable_if_running(npu_stm->system);
			if (unlikely(ret)) {
				npu_err("npu_stm_enable_if_running() error : %d\n", ret);
				goto err_exit;
			}
		}
	}

	npu_stm_data.enable_cnt = 0;
err_exit:
	return ret;
}

static void npu_stm_unlink(struct stm_source_data *data)
{
	int ret = 0;

	struct npu_stm_data *npu_stm
		= container_of(data, struct npu_stm_data, stm_source_data);
	npu_info("called : data = %p, system = %p\n", data, npu_stm->system);

	/* Invoke disable_npu_stm if the state is changed */
	if (atomic_cmpxchg(&npu_stm->enabled, NPU_STM_ENABLED, NPU_STM_DISABLED)
		== NPU_STM_ENABLED) {

		npu_info("Do disable_npu_stm\n");
		if (likely(npu_stm->system)) {
			ret = npu_stm_disable_if_running(npu_stm->system);
			if (unlikely(ret))
				npu_err("npu_stm_disable() error : %d\n", ret);
		}
	}
}

/*********************************************************
 * Exported functions
 */
void npu_stm_set_dhcp(struct npu_system *system, int hid, bool on)
{
	dhcp_table *dhcp_table = system->dhcp_table;

	if (atomic_read(&npu_stm_data.enabled) != NPU_STM_ENABLED) {
		/* No need to be enabled */
		npu_info("Now, stm disabled\n");
		return;
	}

	if (hid & NPU_HWDEV_ID_DNC) {
		if (on) {
			dhcp_table->STM_ENABLE = STM_ENABLE_TO_DHCP;
			npu_info("DNC - stm enabled, set ENABLE to DHCP\n");
		} else {
			dhcp_table->STM_ENABLE = STM_DISABLE_TO_DHCP;
			npu_info("DNC - stm disabled, set DISABLE to DHCP\n");
		}
	}
}

int npu_stm_enable(struct npu_system *system, int hid)
{
	int ret = 0;

	if (atomic_read(&npu_stm_data.enabled) != NPU_STM_ENABLED) {
		/* No need to be enabled */
		npu_info("Now, stm disabled\n");
		return ret;
	}

	if (npu_stm_data.enable_cnt)
		goto enable_more;

	/* Adjust BUSP divider if guaranteed STM is activated */
	if (atomic_read(&npu_stm_data.guarantee)) {
		ret = __busp_div_1to1(system, NPU_STM_NEED_BUSP_DIV);
		if (ret) {
			npu_err("__busp_div_1to1 failed : %d\n", ret);
			goto err_exit;
		}
		atomic_set(&npu_stm_data.guarantee_working, 1);
	}

	/* Send sync signal */
	ret = __npu_stm_sync(system);
	if (ret) {
		npu_err("__stm_sync failed : %d\n", ret);
		goto err_exit;
	}

	/* Enable STM with trace set defined in SYSFS */
	npu_info("STM enabled with stm_trace_set 0x%08x\n", get_stm_trace_set());

enable_more:
	ret = npu_enable_stm_sfr(system, hid);
	if (ret) {
		npu_err("npu_enable_stm_sfr failed : %d\n", ret);
		goto err_exit;
	}

	npu_update_stm_ts_stat();

	npu_stm_data.enable_cnt++;

	npu_info("complete, cnt (%d)\n", npu_stm_data.enable_cnt);

err_exit:
	return ret;
}

int npu_stm_disable(struct npu_system *system, int hid)
{
	int ret = 0;

	if (system->fw_load_success != NPU_FW_LOAD_SUCCESS) {
		npu_err("FW was not load(%u)\n", system->fw_load_success);
		goto err_exit;
	}

	if (atomic_read(&npu_stm_data.enabled) != NPU_STM_ENABLED) {
		/* No need to be enabled */
		npu_info("Now, stm disabled\n");
		return ret;
	}

	npu_stm_data.enable_cnt--;
	/*
	 * Disabling will not check npu_stm->enabled flag,
	 * to make sure the STM disabled before shutdown.
	 * But please keep in mind that the npu_stm_disable() can be
	 * more than one time when stm_unlink() is called while the
	 * NPU is turned on.
	 */
	ret = __disable_npu_stm_sfr(system, hid);
	if (ret) {
		npu_err("__disable_npu_stm_sfr failed : %d\n", ret);
		goto err_exit;
	}

	if (npu_stm_data.enable_cnt)
		goto skip_gaurantee;

	/* Restores BUSP divider if guarantee flag was asserted */
	if (atomic_cmpxchg(&npu_stm_data.guarantee_working, 1, 0) == 1) {
		ret = __busp_div_1to4(system, NPU_STM_NEED_BUSP_DIV);
		if (ret) {
			npu_err("__busp_div_1to4 failed : %d\n", ret);
			goto err_exit;
		}
	}

skip_gaurantee:
	npu_info("complete, cnt(%d) \n", npu_stm_data.enable_cnt);
err_exit:
	return ret;
}

#if IS_ENABLED(CONFIG_NPU_FW_ACCESS_MCT)
static int enable_mct_fw_access(struct npu_system *system)
{
	int ret = 0;

	if (!system->pdev)
		return 0;

err_exit:
	return ret;
}

static int disable_mct_fw_access(struct npu_system *system)
{
	return 0;
}
#else	/* !CONFIG_NPU_FW_ACCESS_MCT */
#define enable_mct_fw_access(s)		(0)
#define disable_mct_fw_access(s)	(0)
#endif

/* Probe and Release called from npu_system_soc_probe() and npu_system_soc_release() */
int npu_stm_probe(struct npu_system *system)
{
	int ret = 0;

	npu_stm_data.system = system;
	ret = stm_source_register_device(NULL, &npu_stm_data.stm_source_data);
	if (ret) {
		probe_err("fail(%d) in stm_source_register_device()\n", ret);
		goto err_exit;
	}

	ret = register_stm_ts_sysfs(system);
	if (ret) {
		probe_err("fail(%d) in register_stm_ts_sysfs()\n", ret);
		goto err_exit_stm_register;
	}

	ret = enable_mct_fw_access(system);
	if (ret) {
		probe_err("fail(%d) in enable_mct_fw_access()\n", ret);
		goto err_exit_stm_register;
	}

	probe_info("%s completed\n", __func__);

	atomic_set(&npu_stm_data.probed, 1);

	return ret;

err_exit_stm_register:
	stm_source_unregister_device(&npu_stm_data.stm_source_data);
err_exit:

	return ret;
}

int npu_stm_release(struct npu_system *system)
{
	int ret = 0;

	/* Check whether the initialization is completed */
	if (!atomic_read(&npu_stm_data.probed))
		return ret;

	stm_source_unregister_device(&npu_stm_data.stm_source_data);

	ret = disable_mct_fw_access(system);
	if (ret) {
		probe_err("fail(%d) in disable_mct_fw_access()\n", ret);
		goto err_exit;
	}

	atomic_set(&npu_stm_data.probed, 0);
err_exit:
	return ret;
}


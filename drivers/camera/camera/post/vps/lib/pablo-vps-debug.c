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

#include <linux/sched/clock.h>
#include <linux/unaligned.h>

#include "pablo-vps-debug.h"

static int log_level = VPS_LOG_INFO;
static int fw_log_level = LOG_TYPE_INF;
static int en_vps_dvfs = 1;
static uint vps_level;
static uint npe_level;
module_param_named(log_level, log_level, uint, 0644);
module_param_named(fw_log_level, fw_log_level, uint, 0644);
module_param_named(en_vps_dvfs, en_vps_dvfs, uint, 0644);

static struct vps_memlog vps_memlog;

static int vps_debug_dvfs_lvs_set(const char *val, const struct kernel_param *kp)
{
	int ret;

	ret = sscanf(val, "%d %d", &vps_level, &npe_level);
	if (ret != 2) {
		pr_err("Invalid input. Expected format: 'vps_level npe_level'\n");
		return -EINVAL;
	}

	vps_info("DVFS levels set: VPS=%u, NPE=%u\n", vps_level, npe_level);

	return 0;
}

static int vps_debug_dvfs_lvs_get(char *buffer, const struct kernel_param *kp)
{
	size_t buf_size = PAGE_SIZE;

	if (vps_debug_get_en_dvfs())
		return scnprintf(
			buffer, buf_size,
			"DVFS is enabled.\nif you want to set DVFS by levels, DVFS should be disabled\n");
	else
		return scnprintf(buffer, buf_size, "%u %u\nDVFS levels set: VPS=%u, NPE=%u\n",
				 vps_level, npe_level, vps_level, npe_level);
}

static const struct kernel_param_ops dvfs_levels_ops = {
	.set = vps_debug_dvfs_lvs_set,
	.get = vps_debug_dvfs_lvs_get,
};
module_param_cb(dvfs_levels, &dvfs_levels_ops, NULL, 0644);

inline uint vps_debug_get_vps_lv(void)
{
	return READ_ONCE(vps_level);
}
EXPORT_SYMBOL_GPL(vps_debug_get_vps_lv);

inline uint vps_debug_get_npe_lv(void)
{
	return READ_ONCE(npe_level);
}
EXPORT_SYMBOL_GPL(vps_debug_get_npe_lv);

void vps_debug_set_level(int level)
{
	log_level = level;
}
EXPORT_SYMBOL_GPL(vps_debug_set_level);

int vps_debug_get_level(void)
{
	return log_level;
}
EXPORT_SYMBOL_GPL(vps_debug_get_level);

int vps_debug_get_fw_level(void)
{
	return fw_log_level;
}
EXPORT_SYMBOL_GPL(vps_debug_get_fw_level);

int vps_debug_get_en_dvfs(void)
{
	return en_vps_dvfs;
}
EXPORT_SYMBOL_GPL(vps_debug_get_en_dvfs);

void vps_debug_set_en_dvfs(int val)
{
	en_vps_dvfs = val;
}
EXPORT_SYMBOL_GPL(vps_debug_set_en_dvfs);

void vps_debug_dump_regs(void __iomem *regs_base, u32 len)
{
	u8 *buf;
	u32 *ptr;
	int i, j, linelen, ngroups, groupsize;
	int lx = 0, ret = 0, remaining = len;
	unsigned char linebuf[HEX_DUMP_MAX_LINE_LEN];
	unsigned long pa_offset;
	phys_addr_t page_pa;

	buf = kmalloc(len, GFP_KERNEL);
	if (!buf)
		return;

	pa_offset = (unsigned long)regs_base & (PAGE_SIZE - 1);
	page_pa = (phys_addr_t)page_to_phys(vmalloc_to_page(regs_base)) + pa_offset;

	vps_dump("phys addr:%pa size:%#x\n", &page_pa, len);

	memcpy_fromio(buf, regs_base, len);

	for (i = 0; i < len; i += HEX_DUMP_ROW_SIZE) {
		lx = 0;
		linelen = min(remaining, HEX_DUMP_ROW_SIZE);
		remaining -= HEX_DUMP_ROW_SIZE;

		if (linelen % HEX_DUMP_GROUP_SIZE)
			break;

		groupsize = HEX_DUMP_GROUP_SIZE;
		ngroups = linelen / groupsize;
		ptr = (u32 *)(buf + i);

		for (j = 0; j < ngroups; j++) {
			ret = snprintf(linebuf + lx, sizeof(linebuf) - lx, "%s%8.8x", j ? " " : "",
				       get_unaligned(ptr + j));
			if (ret >= sizeof(linebuf) - lx) {
				vps_err("snprintf overflow (ret:%d) >= (lb_size:%lu - lx:%d)\n",
					ret, sizeof(linebuf), lx);
				break;
			}
			lx += ret;
		}

		linebuf[lx] = '\0';
		vps_dump("%.8x: %s\n", i, linebuf);
	}

	kfree(buf);
}
EXPORT_SYMBOL_GPL(vps_debug_dump_regs);

struct vps_memlog *vps_debug_get_memlog(void)
{
	return &vps_memlog;
}
EXPORT_SYMBOL(vps_debug_get_memlog);

static const struct vps_memlog_ops vps_memlog_ops = {
#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
	.alloc_printf = memlog_alloc_printf,
#endif
};

int vps_debug_init(struct device *dev)
{
	int ret = 0;

#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
	ret = memlog_register("VPS", dev, &vps_memlog.desc);
	if (ret) {
		vps_err("failed to memlog_register for CAM");
		return ret;
	}

	vps_memlog.ops = &vps_memlog_ops;
	vps_memlog.obj =
		vps_memlog.ops->alloc_printf(vps_memlog.desc, VPS_MEMLOG_SIZE, NULL, "log-mem", 0);
#endif

	return ret;
}
EXPORT_SYMBOL_GPL(vps_debug_init);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
struct pkt_vps_debug_ops pkt_vps_debug_ops = {
	.dvfs_lvs_set = vps_debug_dvfs_lvs_set,
	.dvfs_lvs_get = vps_debug_dvfs_lvs_get,
};

struct pkt_vps_debug_ops *pkt_vps_debug_get_ops(void)
{
	return &pkt_vps_debug_ops;
}
EXPORT_SYMBOL_GPL(pkt_vps_debug_get_ops);
#endif

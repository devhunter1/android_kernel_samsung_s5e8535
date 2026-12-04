/*
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */

#include <linux/delay.h>
#include <linux/iio/iio.h>

#include "chub.h"
#include "debug.h"
#include "main.h"
#include "ipc_pal.h"
#include "mailbox_chub.h"
#include "soc.h"
#include "barac.h"
#include "barac_v2.h"
#include "baaw.h"
#include "utc.h"
#include "log.h"

#if IS_ENABLED(CONFIG_SHUB)
#include "chub_shub.h"
#include <soc/samsung/exynos/nanohub.h>
#endif

#define FUNC_NAME_LEN_MAX 50
#define CALLTRACE_STR_MAX  ((FUNC_NAME_LEN_MAX + 20) * CALLTRACE_MAXDEPTH)
static char calltrace_str[CALLTRACE_STR_MAX];
static unsigned int calltrace_str_idx;

static char chub_utc_name[][SIZE_UTC_NAME] = {
	[UTC_KERNEL_PANIC]		= "kernel_panic",
	[UTC_CHUB_PANIC]		= "chub_panic",
	[UTC_CHUB_ITMON]		= "chub_itmon",
	[UTC_CHUB_WDT_RESET]		= "chub_wdt_reset",
	[UTC_CHUB_ASSERT]		= "assert",
	[UTC_CHUB_TIME_SYNC]		= "time_sync",
	[UTC_CHUB_TIME_SCHED]		= "sched",
	[UTC_CHUB_CMU]		= "cmu",
	[UTC_CHUB_GPIO]		= "gpio",
	[UTC_CHUB_WAKEUP]		= "wakeup_timer",
	[UTC_CHUB_HANG_IPC_LOGBUF_EQ_CRASH]		= "ipc_logbuf_eq_crash",
	[UTC_CHUB_HANG_IPC_LOGBUF_DQ_CRASH]		= "ipc_logbuf_dq_crash",
	[UTC_CHUB_HANG_IPC_C2A_FULL]		= "ipc_c2a_evt_full",
	[UTC_CHUB_HANG_IPC_C2A_CRASH]		= "ipc_c2a_evt_crash",
	[UTC_CHUB_HANG_IPC_A2C_FULL]		= "ipc_a2c_evt_full",
	[UTC_CHUB_HANG_IPC_A2C_CRASH]		= "ipc_a2c_evt_crash",
	[UTC_CHUB_CPU_UTILIZATION]		= "cpu_utilization",
};

static ssize_t chub_bin_dram_read(struct file *file, struct kobject *kobj,
				struct bin_attribute *battr, char *buf,
				loff_t off, size_t size)
{
	if (!battr || !battr->private)
		return -ENODEV;

	memcpy(buf, battr->private + off, size);
	return size;
}

static ssize_t chub_bin_dumped_sram_read(struct file *file, struct kobject *kobj,
				struct bin_attribute *battr, char *buf,
				loff_t off, size_t size)
{
	if (!battr || !battr->private)
		return -ENODEV;

	memcpy(buf, battr->private + off, size);
	return size;
}

static ssize_t chub_bin_sram_read(struct file *file, struct kobject *kobj,
				struct bin_attribute *battr, char *buf,
				loff_t off, size_t size)
{
	if (!battr || !battr->private)
		return -ENODEV;

	memcpy_fromio(buf, battr->private + off, size);
	return size;
}

static ssize_t chub_bin_logbuf_dram_read(struct file *file, struct kobject *kobj,
				struct bin_attribute *battr, char *buf,
				loff_t off, size_t size)
{
	return rt_logbuf_read(buf, size, off);
}

static BIN_ATTR_RO(chub_bin_dram, 0);
static BIN_ATTR_RO(chub_bin_dumped_sram, 0);
static BIN_ATTR_RO(chub_bin_sram, 0);
static BIN_ATTR_RO(chub_bin_logbuf_dram, 0);

static struct bin_attribute *chub_bin_attrs[] = {
	&bin_attr_chub_bin_dram,
	&bin_attr_chub_bin_dumped_sram,
	&bin_attr_chub_bin_sram,
	&bin_attr_chub_bin_logbuf_dram,
};

static ssize_t chub_alive_show(struct device *dev,
			     struct device_attribute *attr, char *buf)
{
	int ret;
	int index = 0;
	struct nanohub_data *data = dev_get_nanohub_data(dev);

	ret = contexthub_alive_check(data->iio_dev->dev.parent);

	if (ret)
		index += sprintf(buf, "chub alive\n");
	else
		index += sprintf(buf, "chub isn't alive\n");

	return index;
}

static ssize_t chub_utc_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	int i, index;

	for (i = 0, index = 0; i < sizeof(chub_utc_name) / SIZE_UTC_NAME; i++)
		if (chub_utc_name[i][0])
			index += sprintf(buf + index, " [%d] %s\n", i, chub_utc_name[i]);

	return index;
}

static ssize_t chub_utc_store(struct device *dev,
				struct device_attribute *attr,
				const char *buf, size_t count)
{
	char *kbuf = kstrdup(buf, GFP_KERNEL);
	char *token, *cur;
	uint32_t utc_id;
	void *packet = NULL;
	uint32_t packet_len = 0;

	if (!kbuf) {
		nanohub_err("%s: kbuf is NULL\n", __func__);
		return -EINVAL;
	}

	cur = kbuf;
	token = strsep(&cur, " ");
	if (!token || kstrtou32(token, 10, &utc_id)) {
		nanohub_err("%s: Invalid UTC ID\n", __func__);
		kfree(kbuf);
		return -EINVAL;
	}

	nanohub_info("%s: Case id %u\n", __func__, utc_id);
	switch(utc_id) {
		case UTC_KERNEL_PANIC:
			kfree(kbuf);
			panic("nanohub: UTC_KERNEL_PANIC\n");
			return count;
		case UTC_CHUB_HANG_IPC_A2C_FULL:
			ipcDebug(TX_FULL);
			break;
		case UTC_CHUB_HANG_IPC_A2C_CRASH:
			ipcDebug(TX_CRASH);
			break;
		case UTC_CHUB_TIME_SYNC: {
			struct utc_timesync_packet *timesync_packet;
			packet_len = sizeof(struct utc_timesync_packet);
			timesync_packet = kzalloc(packet_len, GFP_KERNEL);
			if (!timesync_packet) {
				nanohub_err("nanohub: %s: alloc packet failed\n", __func__);
				kfree(kbuf);
				return -EINVAL;
			}
			timesync_packet->header.id = utc_id;
			timesync_packet->header.len = sizeof(uint64_t);
			timesync_packet->ap_time = ktime_get_boottime();
			packet = timesync_packet;
			break;
		}
		case UTC_CHUB_PANIC:
		case UTC_CHUB_ITMON:
		case UTC_CHUB_WDT_RESET:
		case UTC_CHUB_ASSERT:
		case UTC_CHUB_TIME_SCHED:
		case UTC_CHUB_CMU:
		case UTC_CHUB_GPIO:
		case UTC_CHUB_WAKEUP:
		case UTC_CHUB_HANG_IPC_LOGBUF_EQ_CRASH:
		case UTC_CHUB_HANG_IPC_LOGBUF_DQ_CRASH:
		case UTC_CHUB_CPU_UTILIZATION:
		default: {
			struct utc_default_packet *default_packet;
			size_t data_len = cur ? strlen(cur) : 0;
			packet_len = data_len + sizeof(struct utc_default_packet);
			default_packet = kzalloc(packet_len, GFP_KERNEL);
			if (!default_packet) {
				nanohub_err("%s: alloc packet failed\n", __func__);
				kfree(kbuf);
				return -EINVAL;
			}
			default_packet->header.id = utc_id;
			default_packet->header.len = data_len;
			if (data_len > 0 )
				memcpy(default_packet->data, cur, data_len);
			packet = default_packet;
			break;
		}
	}

	if (packet) {
		ipcTxData(packet, packet_len, IPC_EVT_UTC, true);
		kfree(packet);
	}

	kfree(kbuf);

	return count;
}

static ssize_t chub_policy_show(struct device *dev,
			     struct device_attribute *attr, char *buf)
{
	struct nanohub_data *data = dev_get_nanohub_data(dev);
	struct nanohub_ipc_data *ipc_data = dev_get_drvdata(data->iio_dev->dev.parent);
	int force_wdt = atomic_read(&ipc_data->debug.force_wdt);

	if (force_wdt == 2)
		return sprintf(buf, "2: AP watchdog reset when CHUB reset occured.\n");
	else if (force_wdt == 1)
		return sprintf(buf, "1: AP watchdog reset when CHUB hardfault/wdt execption occurs. (CFSR:0x%08x)\n",
				atomic_read(&ipc_data->debug.force_wdt_cfsr));
	else
		return sprintf(buf, "0: Silent Reset when CHUB hardfault/wdt execption occurs.\n");

}

#define MAX_POLICY_ARGC 2
static ssize_t chub_policy_store(struct device *dev,
				      struct device_attribute *attr,
				      const char *buf, size_t count)
{
	struct nanohub_data *data = dev_get_nanohub_data(dev);
	struct nanohub_ipc_data *ipc_data = dev_get_drvdata(data->iio_dev->dev.parent);
	int argc = 0;
	char *p = (char *)buf;
	char *args;
	long params[MAX_POLICY_ARGC];
	int err = 0;

	for(int i = 0; i < MAX_POLICY_ARGC; i++)
		params[i] = 0;

	while((args = strsep(&p, " ")) != NULL && argc < MAX_POLICY_ARGC) {
		if (strlen(args) == 0) continue;
		err = kstrtol(args, 16, &params[argc]);

		if (err)
			break;
		argc++;
	}

	if (!argc)
		return -EINVAL;

	nanohub_info("%s: force_wdt:%ld (CFSR:0x%08lx)\n", __func__, params[0], params[1]);

	if (params[0] == 2)
	    atomic_set(&ipc_data->debug.force_wdt, 2);
	else if (params[0] == 1)
	    atomic_set(&ipc_data->debug.force_wdt, 1);
	else
	    atomic_set(&ipc_data->debug.force_wdt, 0);
	atomic_set(&ipc_data->debug.force_wdt_cfsr, (uint32_t) params[1]);

	return count;
}

static struct device_attribute attributes[] = {
	__ATTR(utc, 0664, chub_utc_show, chub_utc_store),
	__ATTR(alive, 0440, chub_alive_show, NULL),
	__ATTR(policy, 0600, chub_policy_show, chub_policy_store),
};

static void print_function(struct nanohub_ipc_data *ipc_data, uint32_t addr)
{
	u32 index;
	u32 offset;
	u32 i;
	u32 length;
	char *funcname_table;
	char funcname[FUNC_NAME_LEN_MAX];

	if (ipc_data->symbol_table == NULL)
		return;

	funcname_table = (char *)(ipc_data->symbol_table) + ipc_data->symbol_table->size;

	for (index = 0 ; index < ipc_data->symbol_table->count ; index++) {
		if ((ipc_data->symbol_table->symbol[index].base <= addr) &&
		    ((addr - ipc_data->symbol_table->symbol[index].base) <
		    ipc_data->symbol_table->symbol[index].size))
			break;
	}

	if (index >= ipc_data->symbol_table->count) {
		nanohub_info("[ %08x ] no symbol\n", addr);
		if (calltrace_str_idx < CALLTRACE_STR_MAX)
			calltrace_str_idx += snprintf(calltrace_str + calltrace_str_idx,
							CALLTRACE_STR_MAX - calltrace_str_idx,
							"[%08x] no symbol;", addr);
		return;
	}

	offset = addr - ipc_data->symbol_table->symbol[index].base;
	length = min(ipc_data->symbol_table->symbol[index].length, FUNC_NAME_LEN_MAX - 1);

	for (i = 0; i < length; i++)
		funcname[i] = funcname_table[ipc_data->symbol_table->symbol[index].offset + i];
	funcname[i] = '\0';

	nanohub_info("[ %08x ] %s + 0x%x\n", addr, funcname, offset);
	if (calltrace_str_idx < CALLTRACE_STR_MAX)
		calltrace_str_idx += snprintf(calltrace_str + calltrace_str_idx,
						CALLTRACE_STR_MAX - calltrace_str_idx,
						"[%08x] %s + 0x%x;",
						addr, funcname, offset);
}

#define REG_CHUB_DUMPGPR_CTRL (0x0)
#define REG_CHUB_DUMPGPR_PCR  (0x4)
#define REG_CHUB_DUMPGPR_GP0R (0x10)
#define REG_CHUB_DUMPGPR_GP1R (0x14)
#define REG_CHUB_DUMPGPR_GP2R (0x18)
#define REG_CHUB_DUMPGPR_GP3R (0x1c)
#define REG_CHUB_DUMPGPR_GP4R (0x20)
#define REG_CHUB_DUMPGPR_GP5R (0x24)
#define REG_CHUB_DUMPGPR_GP6R (0x28)
#define REG_CHUB_DUMPGPR_GP7R (0x2c)
#define REG_CHUB_DUMPGPR_GP8R (0x30)
#define REG_CHUB_DUMPGPR_GP9R (0x34)
#define REG_CHUB_DUMPGPR_GPAR (0x38)
#define REG_CHUB_DUMPGPR_GPBR (0x3c)
#define REG_CHUB_DUMPGPR_GPCR (0x40)
#define REG_CHUB_DUMPGPR_GPDR (0x44)
#define REG_CHUB_DUMPGPR_GPER (0x48)
#define REG_CHUB_DUMPGPR_GPFR (0x4c)

static void print_dumpgpr_info(struct nanohub_ipc_data *ipc_data)
{
	int i;
	uint32_t dump_gpr[17];

	__raw_writel(0x1, ipc_data->iomem.chub_dumpgpr);
	__raw_writel(0x0, ipc_data->iomem.chub_dumpgpr);

	for(i = 0; i < 16; i++)
		dump_gpr[i] = __raw_readl(ipc_data->iomem.chub_dumpgpr + REG_CHUB_DUMPGPR_GP0R + (4 * i));

	dump_gpr[16] = __raw_readl(ipc_data->iomem.chub_dumpgpr + REG_CHUB_DUMPGPR_PCR);

	nanohub_info("dumpgpr r0 0x%X, r1 0x%X, r2 0x%X, r3 0x%X, r4 0x%X, r5 0x%X, r6 0x%X, r7 0x%X\n",
							dump_gpr[0], dump_gpr[1], dump_gpr[2], dump_gpr[3],
							dump_gpr[4], dump_gpr[5], dump_gpr[6], dump_gpr[7]);

	nanohub_info("dumpgpr r8 0x%X, r9 0x%X, r10 0x%X, r11 0x%X, r12 0x%X, msp 0x%X, psp 0x%X, lr 0x%X, pc 0x%X\n",
							dump_gpr[8], dump_gpr[9], dump_gpr[10], dump_gpr[11],
							dump_gpr[12], dump_gpr[13], dump_gpr[15], dump_gpr[14], dump_gpr[16]);

	calltrace_str_idx = 0;
	print_function(ipc_data, dump_gpr[16]);
}

static void print_core_info(struct nanohub_ipc_data *ipc_data)
{
	struct chub_bootargs *map;
	void __iomem *sram;
	struct DebugInfo *debug_info;

	sram = ipc_data->iomem.sram;
	map = (struct chub_bootargs *)(sram + BOOTARGS_OFFSET);
	debug_info = (struct DebugInfo *)(sram + map->ipc_debug_offset);

	if (debug_info->msp == 0 && debug_info->psp == 0)
		return;

	nanohub_info("%s: Hardfault info\n",	__func__);
	nanohub_info(" MSP       : 0x%08x\n",	debug_info->msp);
	nanohub_info(" PSP:      : 0x%08x\n",	debug_info->psp);
	nanohub_info(" NVIC_ISER : 0x%08X\n",	debug_info->nvic.ISER[0]);
	nanohub_info(" NVIC_ICER : 0x%08X\n",	debug_info->nvic.ICER[0]);
	nanohub_info(" NVIC_ISPR : 0x%08X\n",	debug_info->nvic.ISPR[0]);
	nanohub_info(" NVIC_ICPR : 0x%08X\n",	debug_info->nvic.ICPR[0]);
	nanohub_info(" NVIC_IABR : 0x%08X\n",	debug_info->nvic.IABR[0]);
	nanohub_info(" NVIC_IP   : 0x%08X\n",	*(uint32_t *)(debug_info->nvic.IPR));
	nanohub_info(" NVIC_STIR : 0x%08X\n",	debug_info->nvic.STIR);
	nanohub_info(" SHCSR     : 0x%08X\n",	debug_info->scb.SHCSR);
	nanohub_info(" CFSR      : 0x%08X\n",	debug_info->scb.CFSR);
	nanohub_info(" HFSR      : 0x%08X\n",	debug_info->scb.HFSR);
	nanohub_info(" DFSR      : 0x%08X\n",	debug_info->scb.DFSR);
	nanohub_info(" MMFAR     : 0x%08X\n",	debug_info->scb.MMFAR);
	nanohub_info(" BFAR      : 0x%08X\n",	debug_info->scb.BFAR);
	nanohub_info("=== restored hardfault gpr ===\n");
	nanohub_info(" R0 : 0x%08x\n",		debug_info->gpr[0]);
	nanohub_info(" R1 : 0x%08x\n",		debug_info->gpr[1]);
	nanohub_info(" R2 : 0x%08x\n",		debug_info->gpr[2]);
	nanohub_info(" R3 : 0x%08x\n",		debug_info->gpr[3]);
	nanohub_info(" R4 : 0x%08x\n",		debug_info->gpr[4]);
	nanohub_info(" R5 : 0x%08x\n",		debug_info->gpr[5]);
	nanohub_info(" R6 : 0x%08x\n",		debug_info->gpr[6]);
	nanohub_info(" R7 : 0x%08x\n",		debug_info->gpr[7]);
	nanohub_info(" R8 : 0x%08x\n",		debug_info->gpr[8]);
	nanohub_info(" R9 : 0x%08x\n",		debug_info->gpr[9]);
	nanohub_info(" R10: 0x%08x\n",		debug_info->gpr[10]);
	nanohub_info(" R11: 0x%08x\n",		debug_info->gpr[11]);
	nanohub_info(" R12: 0x%08x\n",		debug_info->gpr[12]);
	nanohub_info(" SP : 0x%08x\n",		debug_info->sp);
	nanohub_info(" LR : 0x%08x\n",		debug_info->lr);
	nanohub_info(" PC : 0x%08x\n",		debug_info->pc);
}

static void print_barac_info(struct nanohub_ipc_data *ipc_data)
{
	void __iomem *barac_addr;
	u32 log_st;

	if (ipc_data == NULL)
		return;

	for (int i = 0; i < REMAPPER_MAX; i++) {
		barac_addr = ipc_data->iomem.chub_remapper[i].addr;

		if (barac_addr == NULL)
			break;

		log_st = __raw_readl(barac_addr + REG_BARAC_BA_LOG_ST_OFFSET);

		if (log_st & BA_LOG_ST_AW_CONFLIT) {
			nanohub_err("%s: %s: AW window conflict\n", __func__,
				ipc_data->iomem.chub_remapper[i].name);
		}

		if (log_st & BA_LOG_ST_AW_CART) {
			u32 awlog0, awlog1, awlog2, awlog3;
			u64 awaddr;

			awlog0 = __raw_readl(barac_addr + REG_BARAC_BA_AWLOG0_OFFSET);
			awlog1 = __raw_readl(barac_addr + REG_BARAC_BA_AWLOG1_OFFSET);
			awlog2 = __raw_readl(barac_addr + REG_BARAC_BA_AWLOG2_OFFSET);
			awlog3 = __raw_readl(barac_addr + REG_BARAC_BA_AWLOG3_OFFSET);

			awaddr = ((u64)(awlog1 & BA_ARLOG1_ARLOG_ARADDR39_32) << 32) | (u64)awlog0;

			nanohub_err("%s: %s: AW window error\n", __func__,
				ipc_data->iomem.chub_remapper[i].name);
			nanohub_err("  AWADDR : 0x%010llX\n", awaddr);
			nanohub_err("  AWQOS  : 0x%X\n",
				(awlog1 & BA_AWLOG1_AWLOG_AWQOS) >> BA_AWLOG1_AWLOG_AWQOS_BIT);
			nanohub_err("  AWSIZE : 0x%X\n",
				(awlog1 & BA_AWLOG1_AWLOG_AWSIZE) >> BA_AWLOG1_AWLOG_AWSIZE_BIT);
			nanohub_err("  AWPROT : 0x%X\n",
				(awlog1 & BA_AWLOG1_AWLOG_AWPROT) >> BA_AWLOG1_AWLOG_AWPROT_BIT);
			nanohub_err("  AWLOCK : 0x%X\n",
				(awlog1 & BA_AWLOG1_AWLOG_AWLOCK) >> BA_AWLOG1_AWLOG_AWLOCK_BIT);
			nanohub_err("  AWCACHE: 0x%X\n",
				(awlog1 & BA_AWLOG1_AWLOG_AWCACHE) >> BA_AWLOG1_AWLOG_AWCACHE_BIT);
			nanohub_err("  AWBURST: 0x%X\n",
				(awlog1 & BA_AWLOG1_AWLOG_AWBURST) >> BA_AWLOG1_AWLOG_AWBURST_BIT);
			nanohub_err("  AWLEN  : 0x%X\n",
				(awlog1 & BA_AWLOG1_AWLOG_AWLEN) >> BA_AWLOG1_AWLOG_AWLEN_BIT);

			__raw_writel(BA_LOG_CLR_AW_CAPT_CLEAR, barac_addr + REG_BARAC_BA_LOG_CLR_OFFSET);
		}

		if (log_st & BA_LOG_ST_AR_CONFLIT) {
			nanohub_err("%s: %s: AR window conflict\n", __func__,
				ipc_data->iomem.chub_remapper[i].name);
		}

		if (log_st & BA_LOG_ST_AR_CART) {
			u32 arlog0, arlog1, arlog2, arlog3;
			u64 araddr;

			arlog0 = __raw_readl(barac_addr + REG_BARAC_BA_ARLOG0_OFFSET);
			arlog1 = __raw_readl(barac_addr + REG_BARAC_BA_ARLOG1_OFFSET);
			arlog2 = __raw_readl(barac_addr + REG_BARAC_BA_ARLOG2_OFFSET);
			arlog3 = __raw_readl(barac_addr + REG_BARAC_BA_ARLOG3_OFFSET);

			araddr = ((u64)(arlog1 & BA_ARLOG1_ARLOG_ARADDR39_32) << 32) | (u64)arlog0;

			nanohub_err("%s: %s: AR window error\n", __func__,
				ipc_data->iomem.chub_remapper[i].name);
			nanohub_err("  ARADDR : 0x%010llX\n", araddr);
			nanohub_err("  ARQOS  : 0x%X\n",
				(arlog1 & BA_ARLOG1_ARLOG_ARQOS) >> BA_ARLOG1_ARLOG_ARQOS_BIT);
			nanohub_err("  ARSIZE : 0x%X\n",
				(arlog1 & BA_ARLOG1_ARLOG_ARSIZE) >> BA_ARLOG1_ARLOG_ARSIZE_BIT);
			nanohub_err("  ARPROT : 0x%X\n",
				(arlog1 & BA_ARLOG1_ARLOG_ARPROT) >> BA_ARLOG1_ARLOG_ARPROT_BIT);
			nanohub_err("  ARLOCK : 0x%X\n",
				(arlog1 & BA_ARLOG1_ARLOG_ARLOCK) >> BA_ARLOG1_ARLOG_ARLOCK_BIT);
			nanohub_err("  ARCACHE: 0x%X\n",
				(arlog1 & BA_ARLOG1_ARLOG_ARCACHE) >> BA_ARLOG1_ARLOG_ARCACHE_BIT);
			nanohub_err("  ARBURST: 0x%X\n",
				(arlog1 & BA_ARLOG1_ARLOG_ARBURST) >> BA_ARLOG1_ARLOG_ARBURST_BIT);
			nanohub_err("  ARLEN  : 0x%X\n",
				(arlog1 & BA_ARLOG1_ARLOG_ARLEN) >> BA_ARLOG1_ARLOG_ARLEN_BIT);

			__raw_writel(BA_LOG_CLR_AR_CAPT_CLEAR, barac_addr + REG_BARAC_BA_LOG_CLR_OFFSET);
		}
	}
}

static void print_remapper_info(struct nanohub_ipc_data *ipc_data)
{
	if (ipc_data->requirement.remapper == CHUB_REMAPPER_BARAC ||
		ipc_data->requirement.remapper == CHUB_REMAPPER_BARAC_V2)
		print_barac_info(ipc_data);
}

static void print_calltrace(struct nanohub_ipc_data *ipc_data)
{
	struct chub_bootargs *map;
	void __iomem *sram;
	struct DebugInfo *debug_info;
	int i;

	sram = ipc_data->iomem.sram;
	map = (struct chub_bootargs *)(sram + BOOTARGS_OFFSET);
	debug_info = (struct DebugInfo *)(sram + map->ipc_debug_offset);

	nanohub_info("=== calltrace ===\n");

	if (debug_info->pc) {
		calltrace_str_idx = 0;
		print_function(ipc_data, debug_info->pc);
	}

	for (i = 0; i < CALLTRACE_MAXDEPTH; i++) {
		if (debug_info->calltrace[i] == 0)
			break;

		if (debug_info->calltrace[i] == 0xFFFFFFFF) {
			nanohub_info("[          ] <<- exception\n");
			if (calltrace_str_idx < CALLTRACE_STR_MAX)
				calltrace_str_idx += snprintf(calltrace_str + calltrace_str_idx,
								CALLTRACE_STR_MAX - calltrace_str_idx,
								"[        ] <<- exception;");
			continue;
		}
		print_function(ipc_data, debug_info->calltrace[i]);
	}
	calltrace_str[CALLTRACE_STR_MAX - 1] = '\0';
}

static void print_debug_info(struct nanohub_ipc_data *ipc_data)
{
	print_dumpgpr_info(ipc_data);
	print_core_info(ipc_data);
	print_remapper_info(ipc_data);
	print_calltrace(ipc_data);
}

void contexthub_get_calltrace(char *buf, size_t buf_len) {
	size_t len = (buf_len < calltrace_str_idx + 1) ? buf_len : calltrace_str_idx + 1;
	strncpy(buf, calltrace_str, len);
	buf[buf_len - 1] = '\0';
}
EXPORT_SYMBOL(contexthub_get_calltrace);

void contexthub_dump_sram(struct nanohub_ipc_data *ipc_data)
{
	nanohub_info("contexthub_dump_sram\n");
#if IS_ENABLED(CONFIG_SHUB)
	struct contexthub_dump dump;
#endif
	memcpy_fromio(ipc_data->iomem.dram, ipc_data->iomem.sram, ipc_data->iomem.sram_size);
	nanohub_debug("dump dram 0x%lX sram 0x%lX size 0x%lX\n",
				(unsigned long)ipc_data->iomem.dram,
				(unsigned long)ipc_data->iomem.sram,
				(unsigned long)ipc_data->iomem.sram_size);

#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
	if (ipc_data->requirement.memlogger_dump) {
		if (ipc_data->log.mlog.memlog_sram_chub)
			memlog_do_dump(ipc_data->log.mlog.memlog_sram_chub, MEMLOG_LEVEL_EMERG);
		else
			nanohub_err("%s: memlog_sram_chub is NULL\n", __func__);
	}
#endif

	print_debug_info(ipc_data);
#if IS_ENABLED(CONFIG_SHUB)
	dump.reason = 0;
	dump.dump = ipc_data->iomem.dram;
	dump.size = ipc_data->iomem.sram_size;
	contexthub_dump_notifier_call(CHUB_ERR_DUMP, &dump);
#endif
}

#ifdef CONFIG_SENSOR_DRV
void contexthub_create_dump_file(struct nanohub_ipc_data *ipc_data)
{
	nanohub_info("contexthub_create_dump_file\n");
	//request HAL to create dump file
	nanohub_add_dump_request(&ipc_data->data);
}
#endif

#if IS_ENABLED(CONFIG_DEBUG_SNAPSHOT)
static void contexthub_trigger_reset_policy(struct nanohub_ipc_data *ipc_data, unsigned int reason)
{
	struct chub_bootargs *map;
	struct DebugInfo *debug_info;

	map = (struct chub_bootargs *)(ipc_data->iomem.sram + BOOTARGS_OFFSET);
	debug_info = (struct DebugInfo *)(ipc_data->iomem.sram + map->ipc_debug_offset);

	if (atomic_read(&ipc_data->debug.force_wdt) == 2) {
		nanohub_err("%s: policy: CHUB reset --> AP watchdog reset\n", __func__);
		dbg_snapshot_expire_watchdog_with_msg("AP Watchdog by CHUB Reset");
	} else if (atomic_read(&ipc_data->debug.force_wdt) == 1) {
		if (reason & (1 << RESET_CHUB_HARDFAULT)) {
			if (!atomic_read(&ipc_data->debug.force_wdt_cfsr /*all hardfault*/) ||
				(debug_info->scb.CFSR & atomic_read(&ipc_data->debug.force_wdt_cfsr) /*specific hardfault*/)) {
				nanohub_err("%s: policy: CHUB Hardfault exception --> AP watchdog reset\n", __func__);
				dbg_snapshot_expire_watchdog_with_msg("AP Watchdog by CHUB HardFault");
			}
		}

		if (reason & (1 << RESET_CHUB_WDT)) {
			nanohub_err("%s: policy: CHUB watchdog exception --> AP watchdog reset\n", __func__);
			dbg_snapshot_expire_watchdog_with_msg("AP Watchdog by CHUB Watchdog");
		}
	}
}
#endif

static void handle_debug_work_func(struct work_struct *work)
{
	struct contexthub_debug *chub_debug=
		container_of(work, struct contexthub_debug, debug_work);
	struct nanohub_ipc_data *ipc_data =
		container_of(chub_debug, struct nanohub_ipc_data, debug);
	unsigned int reason;
	int ret;
	static int reset_fail_cnt = 0;

	if (reset_fail_cnt >= 10) {
		nanohub_err("chub reset fail occurs consecutively 10 times!\n");
		return;
	}

	reason = atomic_read(&chub_debug->reason);
	atomic_set(&chub_debug->reason, 0);

	// Do not make dump files when it is multi-os reason
	if (!(reason & (1 << RESET_MULTI_OS))) {
		contexthub_dump_sram(ipc_data);
#ifdef CONFIG_SENSOR_DRV
		contexthub_create_dump_file(ipc_data);
#endif
#if IS_ENABLED(CONFIG_DEBUG_SNAPSHOT)
		contexthub_trigger_reset_policy(ipc_data, reason);
#endif
	} else {
		// Wait for cold boot done
		ret = wait_event_interruptible_timeout(ipc_data->chub_alive.wq,
				atomic_read(&ipc_data->atomic.chub_status) == CHUB_ST_POWER_ON,
				msecs_to_jiffies(2000));

		if (!ret) {
			nanohub_err("multi-os waiting for boot done timeout!\n");
			return;
		}
	}

	for (int i = 0; i < RESET_MAX; i++) {
		if (reason & (1 << i)) {
			chub_debug->reset_cnt[i]++;
			nanohub_info("request silent reset!! reason: %s \n",
					reset_reason_str[i]);
		}
	}
	contexthub_debug_print_reset_cnt(ipc_data);
	ret = contexthub_power_reset(ipc_data->device);

	if (ret) {
		reset_fail_cnt++;
		if (reset_fail_cnt >= 10)
			ipcClose();
		nanohub_err("reset fail %d times\n", reset_fail_cnt);
	} else {
		reset_fail_cnt = 0;
	}
}

const char* reset_reason_str[RESET_MAX] = {
	"Unknown",
	"User",
	"Comms Fail",
	"ITMON",
	"S2MPU",
	"Multi OS",
	"CHUB WDT",
	"Hard Fault",
	"Assert Fail",
	"C2A Ipc Error",
	"A2C Ipc Error",
};

void contexthub_debug_print_reset_cnt(struct nanohub_ipc_data *ipc_data)
{
	nanohub_info("Reset Reason Counts:\n");
	for (int i = 0; i < RESET_MAX; i++) {
		nanohub_info("    %-12s : %d\n", reset_reason_str[i],
				ipc_data->debug.reset_cnt[i]);
	}
}

int contexthub_debug_init(struct nanohub_ipc_data *ipc_data)
{
	int i;
	int ret;
	struct device *dev;
	struct platform_device *pdev;
	pdev = ipc_data->device;
#ifdef CONFIG_SENSOR_DRV
	struct nanohub_data *data = &ipc_data->data;
	dev = data->io[ID_NANOHUB_SENSOR].dev;
#else
	dev = &pdev->dev;
#endif

	bin_attr_chub_bin_sram.size = ipc_data->iomem.sram_size;
	bin_attr_chub_bin_sram.private = ipc_data->iomem.sram;

	bin_attr_chub_bin_dumped_sram.size = ipc_data->iomem.sram_size;
	bin_attr_chub_bin_dumped_sram.private = ipc_data->iomem.dram;

	bin_attr_chub_bin_dram.size = ipc_data->iomem.dram_size;
	bin_attr_chub_bin_dram.private= ipc_data->iomem.dram;

	for (i = 0; i < ARRAY_SIZE(chub_bin_attrs); i++) {
		struct bin_attribute *attr = chub_bin_attrs[i];
		ret = device_create_bin_file(dev, attr);
		if (ret < 0)
			nanohub_err("Failed to create file: %s\n", attr->attr.name);
	}

	for (i = 0; i < ARRAY_SIZE(attributes); i++) {
		ret = device_create_file(dev, &attributes[i]);
		if (ret) {
			nanohub_err("Failed to create file: %s\n", attributes[i].attr.name);
		}
	}

	atomic_set(&ipc_data->debug.reason, 0);
	//control reset for debug
	atomic_set(&ipc_data->debug.reset_ctrl, 1);
	memset(ipc_data->debug.reset_cnt, 0x0, sizeof(ipc_data->debug.reset_cnt));
	INIT_WORK(&ipc_data->debug.debug_work, handle_debug_work_func);
	wake_lock_init(&ipc_data->debug.wakelock_reset, &pdev->dev,
					"nanohub_wakelock_reset");

	return ret;
}

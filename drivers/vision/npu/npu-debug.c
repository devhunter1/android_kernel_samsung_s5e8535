/*
 * Samsung Exynos SoC series NPU driver
 *
 * Copyright (c) 2017 Samsung Electronics Co., Ltd.
 *	http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/vmalloc.h>
#include <linux/debugfs.h>
#include <linux/delay.h>
#include <linux/ctype.h>
#include <linux/types.h>
#include <linux/list.h>
#include <linux/slab.h>
#include <linux/bitops.h>
#include <linux/pm_runtime.h>

#include "npu-debug.h"
#include "npu-device.h"
#include "npu-system.h"
#include "npu-ver.h"
#include "dsp-dhcp.h"
#include "npu-util-regs.h"
#include "npu-log.h"
#include "npu-memory-manual.h"
#include "include/soc/npu-soc.h"
#if IS_ENABLED(CONFIG_SOC_S5E9965)
#include "npu-hw-device.h"
#include "../coresight/coresight-priv.h"
#endif

/* Singleton reference to debug object */
static struct npu_debug *npu_debug_ref;

typedef enum {
	FS_READY = 0,
} npu_debug_state_bits_e;

static inline void set_state_bit(npu_debug_state_bits_e state_bit)
{
	int old = test_and_set_bit(state_bit, &(npu_debug_ref->state));

	if (old)
		npu_warn("state(%d): state set requested but already set.", state_bit);
}

static inline void clear_state_bit(npu_debug_state_bits_e state_bit)
{
	int old = test_and_clear_bit(state_bit, &(npu_debug_ref->state));

	if (!old)
		npu_warn("state(%d): state clear requested but already cleared.", state_bit);
}

static inline int check_state_bit(npu_debug_state_bits_e state_bit)
{
	return test_bit(state_bit, &(npu_debug_ref->state));
}
#if NPU_DD_SYNC_VERSION > 5
int npu_debug_copy(void)
{
	int ret = 0, i = 0;

	u32 *temp = NULL;
	struct npu_device	*npu_device;
	struct npu_system *npu_system;
	u32 start, end;
	u32 start_offset, end_offset;
	void __iomem *npumem;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	npu_system = &npu_device->system;
	if (!npu_system) {
		npu_err("Failed to get npu_system\n");
		return -EINVAL;
	}

	if (!npu_system->dhcp_table->DUMP_COUNT) {
		if (npu_debug_ref->npumem.copy) {
			vfree(npu_debug_ref->npumem.copy);
			npu_debug_ref->npumem.copy = NULL;
		}

		if (npu_debug_ref->npuimb.copy) {
			vfree(npu_debug_ref->npuimb.copy);
			npu_debug_ref->npuimb.copy = NULL;
		}
		return -EINVAL;
	}

	if (npu_debug_ref->npumem.copy) {
		start = npu_system->dhcp_table->DUMP[npu_debug_ref->npumem.index].START_ADDR;
		end = npu_system->dhcp_table->DUMP[npu_debug_ref->npumem.index].END_ADDR;
		npumem = ioremap(npu_device->system.dhcp_table->DUMP_NPUMEM_ADDR, SZ_2M + SZ_4M);

		npu_debug_ref->npumem.start = start;
		npu_debug_ref->npumem.end = start + end;

		for (i = 0; i < ((SZ_2M + SZ_4M)/sizeof(int)); i++)
			npu_debug_ref->npumem.copy[i] = readl(npumem + (sizeof(int) * i));
	}

	if (npu_debug_ref->npuimb.copy) {
		npu_debug_ref->npuimb.start = npu_system->dhcp_table->DUMP[npu_debug_ref->npuimb.index].START_ADDR;
		npu_debug_ref->npuimb.end = npu_system->dhcp_table->DUMP[npu_debug_ref->npuimb.index].END_ADDR;

		start = (npu_debug_ref->npuimb.start >> 28) & 0xF;
		start_offset = npu_debug_ref->npuimb.start & 0xFFFFFFF;

		end = (npu_debug_ref->npuimb.end >> 28) & 0xF;
		end_offset = npu_debug_ref->npuimb.end & 0xFFFFFFF;

		if (start > npu_system->imb_alloc_data.alloc_chunk_cnt)
			return -ERANGE;

		if (start == end) {
			temp = (u32 *)(npu_system->imb_alloc_data.chunk[start].dma.vaddr + start_offset);
			memcpy(npu_debug_ref->npuimb.copy, temp, end_offset - start_offset);
			return ret;
		}

		npu_debug_ref->npuimb.end = 0;

		for (i = start; i <= end; i++) {
			if (i == start) {
				temp = (u32 *)(npu_system->imb_alloc_data.chunk[i].dma.vaddr + start_offset);
				memcpy(npu_debug_ref->npuimb.copy, temp, end_offset - start_offset);
				npu_debug_ref->npuimb.end += start_offset;
			} else if (i == end) {
				temp = (u32 *)(npu_system->imb_alloc_data.chunk[i].dma.vaddr);
				memcpy(npu_debug_ref->npuimb.copy, temp, end_offset);
				npu_debug_ref->npuimb.end += end_offset;
			} else {
				temp = (u32 *)(npu_system->imb_alloc_data.chunk[i].dma.vaddr);
				memcpy(npu_debug_ref->npuimb.copy, temp, npu_system->imb_alloc_data.chunk[i].usr.size);
				npu_debug_ref->npuimb.end += npu_system->imb_alloc_data.chunk[i].usr.size;
			}
		}

		npu_debug_ref->npuimb.start = 0;
	}

	npu_device->system.dump_condition = FALSE;

	return ret;
}

int npu_debug_parsing(u32 *value, const char __user *user_buf, size_t count)
{
	int ret = 0, i = 0;
	u8 *buf = NULL;
	char *sptr, *token;
	u32 mem_val;

	buf = vmalloc(count + 1);
	if (!buf) {
		ret = -ENOMEM;
		goto p_err;
	}

	ret = copy_from_user(buf, user_buf, count);
	if (ret) {
		ret = -EFAULT;
		goto p_err;
	}

	buf[count] = '\0';
	sptr = buf;

	i = 0;
	while (sptr) {
		if (!sptr)
			break;

		token = strsep(&sptr, " ");
		ret = kstrtou32(token, 0, &mem_val);
		if (ret) {
			ret = -EFAULT;
			goto p_err;
		}
		value[i] = mem_val;
		i++;
	}

p_err:
	vfree(buf);
	return ret;
}
#endif

static int npu_hw_debug_layer_range_show(struct seq_file *file, void *unused)
{
	struct npu_device	*npu_device;
	struct device		*dev;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	/* Retrieve struct device to use devm_XX api */
	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	dev = npu_device->dev;
	if (unlikely(!dev)) {
		npu_err("Failed to get dev\n");
		return -ENODEV;
	}

	seq_printf(file, "layer_range start:%#x / end:%#x\n",
			npu_device->system.layer_start, npu_device->system.layer_end);
	seq_puts(file, "Command to set layer_range to run layer by layer\n");
	seq_printf(file, "%#x is default value and it is ignored\n",
			NPU_SET_DEFAULT_LAYER);
	seq_puts(file, " echo ${start} ${end} > /d/npu/hardware/layer_range\n");
	seq_puts(file, "Please use a decimal number\n");

	return 0;
}

static int npu_hw_debug_layer_range_open(struct inode *inode, struct file *filp)
{
	return single_open(filp, npu_hw_debug_layer_range_show,
			inode->i_private);
}

static ssize_t npu_hw_debug_layer_range_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret;

	struct npu_device	*npu_device;
	struct device		*dev;

	char buf[30];
	ssize_t size;
	unsigned int start_layer;
	unsigned int end_layer;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	/* Retrieve struct device to use devm_XX api */
	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	dev = npu_device->dev;
	if (unlikely(!dev)) {
		npu_err("Failed to get dev\n");
		ret = -ENODEV;
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EFAULT;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = sscanf(buf, "%u %u", &start_layer, &end_layer);
	if (ret != 2) {
		npu_err("Failed to get layer_range parameter(%d)\n", ret);
		ret = -EFAULT;
		goto p_err;
	}

	mutex_lock(&npu_device->sessionmgr.mlock);
	if (atomic_read(&npu_device->sessionmgr.session_cnt)) {
		npu_err("device already opened (%u)\n",
				atomic_read(&npu_device->sessionmgr.session_cnt));
	} else {
		npu_device->system.layer_start = start_layer;
		npu_device->system.layer_end = end_layer;
		npu_info("layer_range is set (%d ~ %d)\n",
				start_layer, end_layer);
	}
	mutex_unlock(&npu_device->sessionmgr.mlock);

	return size;
p_err:
	return ret;
}

static const struct file_operations npu_hw_debug_layer_range_fops = {
	.open		= npu_hw_debug_layer_range_open,
	.read		= seq_read,
	.write		= npu_hw_debug_layer_range_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

static int npu_hw_debug_cold_boot_show(struct seq_file *file, void *unused)
{
	int ret = 0;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	seq_printf(file, "Current npu's fw_cold_boot flag is %s(%d).\n",
			npu_system->fw_cold_boot ? "true" : "false", npu_system->fw_cold_boot);

	seq_puts(file, "Please use this command for enabling cold booot : \"echo 1 > /d/npu/cold_boot\"\n");

	return 0;
p_err:
	return ret;
}

static int npu_hw_debug_cold_boot_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_hw_debug_cold_boot_show,
			inode->i_private);
}

static ssize_t npu_hw_debug_cold_boot_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	char buf[30];
	ssize_t size;
	int fw_cold_boot;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EFAULT;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtoint(buf, 10, &fw_cold_boot);
	if (ret) {
		npu_err("Failed to get fw_cold_boot parameter(%d), buf='%s'\n", ret, buf);
		ret = -EFAULT;
		goto p_err;
	}

	mutex_lock(&npu_device->sessionmgr.mlock);
	npu_system->fw_cold_boot = fw_cold_boot;
	mutex_unlock(&npu_device->sessionmgr.mlock);

	return size;
p_err:
	return ret;
}

static const struct file_operations npu_debug_cold_boot_fops = {
	.open		= npu_hw_debug_cold_boot_open,
	.read		= seq_read,
	.write		= npu_hw_debug_cold_boot_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

static int npu_hw_debug_s2d_mode_show(struct seq_file *file, void *unused)
{
	int ret = 0;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	seq_printf(file, "Current s2d mode is %s(0x%x(%u)).\n",
			(npu_system->s2d_mode == NPU_S2D_MODE_ON) ? "ON" : "OFF",
			npu_system->s2d_mode, npu_system->s2d_mode);

	seq_puts(file, "Please use this command for enabling s2d_mode : \"echo 538050818 > /d/npu/s2d_mode\"\n");

	return 0;
p_err:
	return ret;
}

static int npu_hw_debug_s2d_mode_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_hw_debug_s2d_mode_show,
			inode->i_private);
}

static ssize_t npu_hw_debug_s2d_mode_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	char buf[30];
	ssize_t size;
	int s2d_mode;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EFAULT;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtoint(buf, 10, &s2d_mode);
	if (ret) {
		npu_err("Failed to get s2d_mode parameter(%d)\n", ret);
		ret = -EFAULT;
		goto p_err;
	}

	mutex_lock(&npu_device->sessionmgr.mlock);
	if (s2d_mode == NPU_S2D_MODE_ON) {
		npu_system->s2d_mode = NPU_S2D_MODE_ON;
	} else  {
		npu_system->s2d_mode = NPU_S2D_MODE_OFF;
	}
	mutex_unlock(&npu_device->sessionmgr.mlock);

	return size;
p_err:
	return ret;
}

static const struct file_operations npu_debug_s2d_mode_fops = {
	.open		= npu_hw_debug_s2d_mode_open,
	.read		= seq_read,
	.write		= npu_hw_debug_s2d_mode_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

#if NPU_DD_SYNC_VERSION > 5
static int npu_hw_debug_dump_mode_show(struct seq_file *file, void *unused)
{
	int ret = 0, i = 0;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	for (i = 0 ; i < 12; i++) {
		if (npu_system->dhcp_table->DUMP[i].MODE != MODE_NONE) {
			seq_printf(file, "DUMP mode(0x%8x) Start ADDR(0x%8x), End ADDR(0x%8x) Target(0x%8x) PC(0x%8x), COUNT(%d)\n",
			npu_system->dhcp_table->DUMP[i].MODE, npu_system->dhcp_table->DUMP[i].START_ADDR,
			npu_system->dhcp_table->DUMP[i].END_ADDR, npu_system->dhcp_table->DUMP[i].TARGET, npu_system->dhcp_table->DUMP[i].CMDQ_PC,
			npu_system->dhcp_table->DUMP_COUNT);
		}
	}

p_err:
	return ret;
}

static int npu_hw_debug_dump_mode_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_hw_debug_dump_mode_show,
			inode->i_private);
}

static void npu_hw_debug_dump_mode_update(struct dhcp_dump *dhcp_dump, u32 *val)
{
	dhcp_dump->MODE = val[0];
	dhcp_dump->START_ADDR = val[1];
	dhcp_dump->END_ADDR = val[2];
	if (val[3])
		dhcp_dump->TARGET = val[3];
	else
		dhcp_dump->TARGET = 0;

	if (val[4])
		dhcp_dump->CMDQ_PC = val[4];
	else
		dhcp_dump->CMDQ_PC = 0;
}

static ssize_t npu_hw_debug_dump_mode_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;
	u32 value[10] = {0,};
	int i = 0;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		return ret;
	}

	ret = npu_debug_parsing(value, user_buf, count);
	if (ret)
		goto p_err;

	mutex_lock(&npu_device->sessionmgr.mlock);

	for (i = 0; i < 12; i++) {
		if (npu_system->dhcp_table->DUMP[i].MODE == MODE_NONE) {
			npu_hw_debug_dump_mode_update(&npu_system->dhcp_table->DUMP[i], value);
			npu_system->dhcp_table->DUMP_COUNT++;
			if (npu_system->dhcp_table->DUMP[i].MODE == MODE_NPUMEM && !npu_debug_ref->npumem.copy) {
				npu_debug_ref->npumem.copy = vzalloc(SZ_2M + SZ_4M);
				npu_device->system.dump_condition = TRUE;
			} else if (npu_system->dhcp_table->DUMP[i].MODE == MODE_IMB && !npu_debug_ref->npuimb.copy) {
				npu_debug_ref->npuimb.copy = vzalloc(SZ_256M);
				npu_device->system.dump_condition = TRUE;
			}

			break;
		} else if (npu_system->dhcp_table->DUMP[i].MODE == value[0]) {
			if (npu_system->dhcp_table->DUMP[i].MODE == MODE_CMDQ) {
			  if (npu_system->dhcp_table->DUMP[i].TARGET == value[3]) {
					npu_hw_debug_dump_mode_update(&npu_system->dhcp_table->DUMP[i], value);
					break;
				}
			} else if (npu_system->dhcp_table->DUMP[i].MODE == MODE_NPUMEM) {
				npu_hw_debug_dump_mode_update(&npu_system->dhcp_table->DUMP[i], value);
				npu_debug_ref->npumem.index = i;
				break;
			} else if (npu_system->dhcp_table->DUMP[i].MODE == MODE_IMB) {
				npu_hw_debug_dump_mode_update(&npu_system->dhcp_table->DUMP[i], value);
				npu_debug_ref->npuimb.index = i;
				break;
			}
		}
	}

	mutex_unlock(&npu_device->sessionmgr.mlock);

	return count;
p_err:
	return ret;
}

static const struct file_operations npu_debug_dump_mode_fops = {
	.open		= npu_hw_debug_dump_mode_open,
	.read		= seq_read,
	.write		= npu_hw_debug_dump_mode_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

static ssize_t npu_hw_debug_dump_npumem_show(struct file *file, char __user *outbuf, size_t outlen, loff_t *loff)
{
	int ret = 0;

	char	*tmp_buf = NULL;
	struct npu_device *npu_device;
	struct npu_system *npu_system;
	u32 start, end, remained;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	start = npu_debug_ref->npumem.start;
	end = npu_debug_ref->npumem.end;
	if (start > end) {
		ret = -ERANGE;
		npu_err("start(0x%08x) is greater than end(0x%08x).\n", start, end);
		goto p_err;
	}
	remained = end - start;

	remained = min(outlen, remained);
	tmp_buf = kzalloc(remained, GFP_KERNEL);
	if (!tmp_buf) {
		ret = -ENOMEM;
		goto p_err;
	}

	if (npu_debug_ref->npumem.copy && remained != 0) {
		memcpy(tmp_buf, (char *)npu_debug_ref->npumem.copy + start, remained);
		ret = copy_to_user(outbuf, tmp_buf, remained);
		if (ret) {
			npu_err("copy_to_user failed : %d\n", ret);
			ret = -EFAULT;
			goto p_err;
		}
		ret = remained;
		npu_debug_ref->npumem.start += remained;
	} else {
		ret = 0;
	}

p_err:
	if (tmp_buf)
		kfree(tmp_buf);
	if (npu_debug_ref->npumem.copy && ret <= 0) {
		vfree(npu_debug_ref->npumem.copy);
		npu_debug_ref->npumem.copy = NULL;
	}
	return ret;
}

static int npu_hw_debug_dump_npumem_open(struct inode *inode, struct file *file)
{
	return 0;
}

static int npu_hw_debug_dump_npumem_close(struct inode *inode, struct file *file)
{
	return 0;
}

const struct file_operations npu_debug_dump_npumem_fops = {
	.owner = THIS_MODULE,
	.open		= npu_hw_debug_dump_npumem_open,
	.release	= npu_hw_debug_dump_npumem_close,
	.read		= npu_hw_debug_dump_npumem_show,
};

static ssize_t npu_hw_debug_dump_imb_show(struct file *file, char __user *outbuf, size_t outlen, loff_t *loff)
{
	int ret = 0;

	char	*tmp_buf = NULL;
	struct npu_device *npu_device;
	struct npu_system *npu_system;
	u32 start, end, remained;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	start = npu_debug_ref->npuimb.start;
	end = npu_debug_ref->npuimb.end;
	if (start > end) {
		ret = -ERANGE;
		npu_err("start(0x%08x) is greater than end(0x%08x).\n", start, end);
		goto p_err;
	}
	remained = end - start;

	remained = min(outlen, remained);
	tmp_buf = kzalloc(remained, GFP_KERNEL);
	if (!tmp_buf) {
		ret = -ENOMEM;
		goto p_err;
	}

	if (npu_debug_ref->npuimb.copy && remained != 0) {
		memcpy(tmp_buf, npu_debug_ref->npuimb.copy + start, remained);
		ret = copy_to_user(outbuf, tmp_buf, remained);
		if (ret) {
			npu_err("copy_to_user failed : %d\n", ret);
			ret = -EFAULT;
			goto p_err;
		}
		ret = remained;
		npu_debug_ref->npuimb.start += remained;
	} else {
		ret = 0;
	}

p_err:
	if (tmp_buf)
		kfree(tmp_buf);
	if (npu_debug_ref->npuimb.copy && ret <= 0) {
		vfree(npu_debug_ref->npuimb.copy);
		npu_debug_ref->npuimb.copy = NULL;
	}
	return ret;
}

static int npu_hw_debug_dump_imb_open(struct inode *inode, struct file *file)
{
	return 0;
}

static int npu_hw_debug_dump_imb_close(struct inode *inode, struct file *file)
{
	return 0;
}

const struct file_operations npu_debug_dump_imb_fops = {
	.owner = THIS_MODULE,
	.open		= npu_hw_debug_dump_imb_open,
	.release	= npu_hw_debug_dump_imb_close,
	.read		= npu_hw_debug_dump_imb_show,
};
#endif

int npu_debug_register_arg(
	const char *name, void *private_arg,
	const struct file_operations *ops)
{
	int			ret	    = 0;
	struct npu_device	*npu_device;
	struct device		*dev;
	mode_t			mode = 0;
	struct dentry		*dbgfs_entry;

	/* Check whether the debugfs is properly initialized */
	if (!check_state_bit(FS_READY)) {
		probe_warn("DebugFS not initialized or disabled. Skip creation [%s]\n", name);
		ret = 0;
		goto err_exit;
	}

	/* Default parameter is npu_debug object */
	if (private_arg == NULL)
		private_arg = (void *)npu_debug_ref;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	/* Retrieve struct device to use devm_XX api */
	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	dev = npu_device->dev;
	if (unlikely(!dev)) {
		npu_err("Failed to get dev\n");
		ret = -ENODEV;
		goto err_exit;
	}

	if (name == NULL) {
		npu_err("name is null\n");
		ret = -EINVAL;
		goto err_exit;
	}
	if (ops == NULL) {
		npu_err("ops is null\n");
		ret = -EINVAL;
		goto err_exit;
	}

	/* Setting file permission based on file_operation member */
	if (ops->read || ops->compat_ioctl || ops->unlocked_ioctl)
		mode |= S_IRUSR;	/* Read permission to owner */

	if (ops->write)
		mode |= S_IWUSR;	/* Write permission to owner */

	/* Register */
	dbgfs_entry = debugfs_create_file(name, mode,
			npu_debug_ref->dfile_root, private_arg, ops);
	if (IS_ERR(dbgfs_entry)) {
		npu_err("fail in DebugFS registration (%s)\n", name);
		ret = PTR_ERR(dbgfs_entry);
		goto err_exit;
	}
	probe_info("success in DebugFS registration (%s) : Mode %04o\n"
		 , name, mode);
	return 0;

err_exit:
	return ret;
}

int npu_debug_register(const char *name, const struct file_operations *ops)
{
	int ret = 0, debugfs_enable = 0;
#if IS_ENABLED(CONFIG_DEBUG_FS)
	debugfs_enable = 1;
	ret = npu_debug_register_arg(name, NULL, ops);
	if (ret)
		probe_err("failed (%d)", ret);
#endif
	probe_info("register %s debugfs_state %s", name,
		   debugfs_enable ? "enabled" : "disabled");
	return ret;
}

static int npu_clock_npucon_min_show(struct seq_file *file, void *unused)
{
	int ret = 0;

	struct npu_device *npu_device = NULL;
	struct npu_system *npu_system = NULL;
	struct npu_scheduler_info *info = NULL;
	// struct npu_scheduler_dvfs_info *d = NULL;

	struct npu_qos_setting *qos_setting = NULL;

	int value = 0;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	info = npu_device->sched;

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	qos_setting = &npu_system->qos_setting;
	value = exynos_pm_qos_request(NPU_PM_QOS_NPUCON_THROUGHPUT);

	seq_printf(file, "NPUCON MIN : %d\n", value);
	seq_printf(file, "echo [clock] > /d/npu/clock/npucon_min \n");

	return 0;
p_err:
	return ret;
}

static int npu_clock_npucon_max_show(struct seq_file *file, void *unused)
{
	int ret = 0;

	struct npu_device *npu_device = NULL;
	struct npu_system *npu_system = NULL;
	struct npu_scheduler_info *info = NULL;
	// struct npu_scheduler_dvfs_info *d = NULL;

	struct npu_qos_setting *qos_setting = NULL;

	int value = 0;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	info = npu_device->sched;

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	qos_setting = &npu_system->qos_setting;
	value = exynos_pm_qos_request(NPU_PM_QOS_NPUCON_THROUGHPUT_MAX);

	seq_printf(file, "NPUCON MAX : %d\n", value);
	seq_printf(file, "echo [clock] > /d/npu/clock/npucon_max \n");

	return 0;
p_err:
	return ret;
}

static int npu_clock_npu0_min_show(struct seq_file *file, void *unused)
{
	int ret = 0;

	struct npu_device *npu_device = NULL;
	struct npu_system *npu_system = NULL;
	struct npu_scheduler_info *info = NULL;
	// struct npu_scheduler_dvfs_info *d = NULL;

	struct npu_qos_setting *qos_setting = NULL;

	int value = 0;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	info = npu_device->sched;

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	qos_setting = &npu_system->qos_setting;
	value = exynos_pm_qos_request(NPU_PM_QOS_NPU0_THROUGHPUT);

	seq_printf(file, "NPU0 MIN : %d\n", value);
	seq_printf(file, "echo [clock] > /d/npu/clock/npu0_min \n");

	return 0;
p_err:
	return ret;
}

static int npu_clock_npu0_max_show(struct seq_file *file, void *unused)
{
	int ret = 0;

	struct npu_device *npu_device = NULL;
	struct npu_system *npu_system = NULL;
	struct npu_scheduler_info *info = NULL;
	// struct npu_scheduler_dvfs_info *d = NULL;

	struct npu_qos_setting *qos_setting = NULL;

	int value = 0;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	info = npu_device->sched;

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	qos_setting = &npu_system->qos_setting;
	value = exynos_pm_qos_request(NPU_PM_QOS_NPU0_THROUGHPUT_MAX);

	seq_printf(file, "NPU0 MAX : %d\n", value);
	seq_printf(file, "echo [clock] > /d/npu/clock/npu0_max \n");

	return 0;
p_err:
	return ret;
}

static int npu_clock_npu1_min_show(struct seq_file *file, void *unused)
{
	int ret = 0;

	struct npu_device *npu_device = NULL;
	struct npu_system *npu_system = NULL;
	struct npu_scheduler_info *info = NULL;
	// struct npu_scheduler_dvfs_info *d = NULL;

	struct npu_qos_setting *qos_setting = NULL;

	int value = 0;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	info = npu_device->sched;

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	qos_setting = &npu_system->qos_setting;
	value = exynos_pm_qos_request(PM_QOS_NPU1_THROUGHPUT);

	seq_printf(file, "NPU1 MIN : %d\n", value);
	seq_printf(file, "echo [clock] > /d/npu/clock/NPU1_min \n");

	return 0;
p_err:
	return ret;
}

static int npu_clock_npu1_max_show(struct seq_file *file, void *unused)
{
	int ret = 0;

	struct npu_device *npu_device = NULL;
	struct npu_system *npu_system = NULL;
	struct npu_scheduler_info *info = NULL;
	// struct npu_scheduler_dvfs_info *d = NULL;

	struct npu_qos_setting *qos_setting = NULL;

	int value = 0;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	info = npu_device->sched;

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	qos_setting = &npu_system->qos_setting;
	value = exynos_pm_qos_request(PM_QOS_NPU1_THROUGHPUT_MAX);

	seq_printf(file, "NPU1 MAX : %d\n", value);
	seq_printf(file, "echo [clock] > /d/npu/clock/dsp1_max \n");

	return 0;
p_err:
	return ret;
}

static int npu_clock_npucon_min_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_clock_npucon_min_show, inode->i_private);
}

static int npu_clock_npucon_max_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_clock_npucon_max_show, inode->i_private);
}

static int npu_clock_npu0_min_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_clock_npu0_min_show, inode->i_private);
}

static int npu_clock_npu0_max_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_clock_npu0_max_show, inode->i_private);
}

static int npu_clock_npu1_min_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_clock_npu1_min_show, inode->i_private);
}

static int npu_clock_npu1_max_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_clock_npu1_max_show, inode->i_private);
}

static ssize_t npu_clock_npucon_min_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;

	struct npu_device *npu_device = NULL;
	struct npu_system *npu_system = NULL;
	struct npu_scheduler_info *info = NULL;
	// struct npu_scheduler_dvfs_info *d = NULL;

	struct npu_qos_setting *qos_setting = NULL;

	char buf[30];
	ssize_t size;

	int value = 0;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	info = npu_device->sched;

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EFAULT;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtoint(buf, 10, &value);
	if (ret) {
		npu_err("Failed to get npucon_min parameter(%d)\n", ret);
		ret = -EFAULT;
		goto p_err;
	}

	qos_setting = &npu_system->qos_setting;
	npu_dvfs_pm_qos_update_request(&qos_setting->npu_qos_req_npucon, value);

	return size;
p_err:
	return ret;
}

static ssize_t npu_clock_npucon_max_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;

	struct npu_device *npu_device = NULL;
	struct npu_system *npu_system = NULL;
	struct npu_scheduler_info *info = NULL;
	// struct npu_scheduler_dvfs_info *d = NULL;

	struct npu_qos_setting *qos_setting = NULL;

	char buf[30];
	ssize_t size;

	int value = 0;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	info = npu_device->sched;

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EFAULT;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtoint(buf, 10, &value);
	if (ret) {
		npu_err("Failed to get npucon_max parameter(%d)\n", ret);
		ret = -EFAULT;
		goto p_err;
	}

	qos_setting = &npu_system->qos_setting;
	npu_dvfs_pm_qos_update_request(&qos_setting->npu_qos_req_npucon_max, value);

	return size;
p_err:
	return ret;
}

static ssize_t npu_clock_npu0_min_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;

	struct npu_device *npu_device = NULL;
	struct npu_system *npu_system = NULL;
	struct npu_scheduler_info *info = NULL;
	// struct npu_scheduler_dvfs_info *d = NULL;

	struct npu_qos_setting *qos_setting = NULL;

	char buf[30];
	ssize_t size;

	int value = 0;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	info = npu_device->sched;

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}
#if IS_ENABLED(CONFIG_SOC_S5E9965) || IS_ENABLED(CONFIG_SOC_S5E9955)
	dhcp_table *dhcp_table = npu_system->dhcp_table;
	if (!dhcp_table) {
		ret = -EINVAL;
		npu_err("Failed to get dhcp_table\n");
		goto p_err;
	}
#endif
	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EFAULT;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtoint(buf, 10, &value);
	if (ret) {
		npu_err("Failed to get npu0_min parameter(%d)\n", ret);
		ret = -EFAULT;
		goto p_err;
	}

	qos_setting = &npu_system->qos_setting;
	npu_dvfs_pm_qos_update_request(&qos_setting->npu_qos_req_npu0, value);
#if IS_ENABLED(CONFIG_SOC_S5E9965) || IS_ENABLED(CONFIG_SOC_S5E9955)
	dhcp_table->PRESET_NPU_FREQ = value;
#endif
	return size;
p_err:
	return ret;
}

static ssize_t npu_clock_npu0_max_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;

	struct npu_device *npu_device = NULL;
	struct npu_system *npu_system = NULL;
	struct npu_scheduler_info *info = NULL;
	// struct npu_scheduler_dvfs_info *d = NULL;

	struct npu_qos_setting *qos_setting = NULL;

	char buf[30];
	ssize_t size;

	int value = 0;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	info = npu_device->sched;

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EFAULT;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtoint(buf, 10, &value);
	if (ret) {
		npu_err("Failed to get npu0_max parameter(%d)\n", ret);
		ret = -EFAULT;
		goto p_err;
	}

	qos_setting = &npu_system->qos_setting;
	npu_dvfs_pm_qos_update_request(&qos_setting->npu_qos_req_npu0_max, value);

	return size;
p_err:
	return ret;
}

static ssize_t npu_clock_npu1_min_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;

	struct npu_device *npu_device = NULL;
	struct npu_system *npu_system = NULL;
	struct npu_scheduler_info *info = NULL;
	// struct npu_scheduler_dvfs_info *d = NULL;

	struct npu_qos_setting *qos_setting = NULL;

	char buf[30];
	ssize_t size;

	int value = 0;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	info = npu_device->sched;

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EFAULT;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtoint(buf, 10, &value);
	if (ret) {
		npu_err("Failed to get npu1_min parameter(%d)\n", ret);
		ret = -EFAULT;
		goto p_err;
	}

	qos_setting = &npu_system->qos_setting;
	npu_dvfs_pm_qos_update_request(&qos_setting->npu_qos_req_npu1, value);

	return size;
p_err:
	return ret;
}

static ssize_t npu_clock_npu1_max_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;

	struct npu_device *npu_device = NULL;
	struct npu_system *npu_system = NULL;
	struct npu_scheduler_info *info = NULL;
	// struct npu_scheduler_dvfs_info *d = NULL;

	struct npu_qos_setting *qos_setting = NULL;

	char buf[30];
	ssize_t size;

	int value = 0;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	info = npu_device->sched;

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EFAULT;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtoint(buf, 10, &value);
	if (ret) {
		npu_err("Failed to get npu1_max parameter(%d)\n", ret);
		ret = -EFAULT;
		goto p_err;
	}

	qos_setting = &npu_system->qos_setting;
	npu_dvfs_pm_qos_update_request(&qos_setting->npu_qos_req_npu1_max, value);

	return size;
p_err:
	return ret;
}

static const struct file_operations npu_debug_clock_npucon_min_fops = {
	.open		= npu_clock_npucon_min_open,
	.read		= seq_read,
	.write		= npu_clock_npucon_min_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

static const struct file_operations npu_debug_clock_npucon_max_fops = {
	.open		= npu_clock_npucon_max_open,
	.read		= seq_read,
	.write		= npu_clock_npucon_max_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

static const struct file_operations npu_debug_clock_npu0_min_fops = {
	.open		= npu_clock_npu0_min_open,
	.read		= seq_read,
	.write		= npu_clock_npu0_min_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

static const struct file_operations npu_debug_clock_npu0_max_fops = {
	.open		= npu_clock_npu0_max_open,
	.read		= seq_read,
	.write		= npu_clock_npu0_max_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

static const struct file_operations npu_debug_clock_npu1_min_fops = {
	.open		= npu_clock_npu1_min_open,
	.read		= seq_read,
	.write		= npu_clock_npu1_min_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

static const struct file_operations npu_debug_clock_npu1_max_fops = {
	.open		= npu_clock_npu1_max_open,
	.read		= seq_read,
	.write		= npu_clock_npu1_max_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

#if IS_ENABLED(CONFIG_SOC_S5E9955)
static int npu_cidle_show(struct seq_file *file, void *unused)
{
	int ret = 0;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	u32 cidle;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	cidle = npu_system->dhcp_table->CIDLE;

	seq_printf(file, "CIDLE (0x%8x)\n", cidle);

	return 0;
p_err:
	return ret;
}

static int npu_cidle_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_cidle_show, inode->i_private);
}

static ssize_t npu_cidle_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	char buf[30];
	ssize_t size;
	u32 cidle = 0;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EFAULT;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtouint(buf, 10, &cidle);
	if (ret) {
		npu_err("Failed to get fw_cold_boot parameter(%d)\n", ret);
		ret = -EFAULT;
		goto p_err;
	}

	mutex_lock(&npu_device->sessionmgr.mlock);
	npu_system->dhcp_table->CIDLE = cidle;
	mutex_unlock(&npu_device->sessionmgr.mlock);

	return size;
p_err:
	return ret;


}

static const struct file_operations npu_debug_cidle_fops = {
	.open		= npu_cidle_open,
	.read		= seq_read,
	.write		= npu_cidle_write,
	.llseek		= seq_lseek,
	.release	= single_release
};
#endif

static int npu_debug_expand_dva_show(struct seq_file *file, void *unused)
{
	bool iova_36bit = get_iova_36bit();
	seq_printf(file, "IOVA %s\n", iova_36bit ? "36BIT" : "32BIT");
	return 0;
}

static int npu_debug_expand_dva_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_debug_expand_dva_show, inode->i_private);
}

static ssize_t npu_debug_expand_dva_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;
	struct npu_device *npu_device;
	struct npu_system *npu_system;

	char buf[30];
	ssize_t size;
	int iova_36bit;

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EFAULT;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtouint(buf, 10, &iova_36bit);
	if (ret) {
		npu_err("Failed to get expand_dva parameter(%d)\n", ret);
		ret = -EFAULT;
		goto p_err;
	}

	set_iova_36bit(iova_36bit);
	npu_memory_manual_switch(npu_system, npu_device->dev);

	return size;
p_err:
	return ret;
}

static const struct file_operations npu_debug_expand_dva_fops = {
	.open		= npu_debug_expand_dva_open,
	.read		= seq_read,
	.write		= npu_debug_expand_dva_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

#if IS_ENABLED(CONFIG_SOC_S5E9965)
static int npu_debug_apg_state_show(struct seq_file *file, void *unused)
{
	int ret = 0;
	volatile u32 apg_state, apg_count, apg_total_time;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);
	if (!npu_device) {
		ret = -EINVAL;
		npu_err("Failed to get npu_device\n");
		goto p_err;
	}
	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	apg_state = npu_system->dhcp_table->APG_STATE;
	apg_count = npu_system->dhcp_table->APG_COUNT;
	apg_total_time = npu_system->dhcp_table->APG_TIME;

	seq_printf(file, "IFPO state (0x%8x), IFPO count (0x%8x), IFPO total time (%8u ms)\n", apg_state, apg_count, apg_total_time);

	return 0;
p_err:
	return ret;
}

static int npu_debug_apg_state_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_debug_apg_state_show,
			inode->i_private);
}

static ssize_t npu_debug_apg_state_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	char buf[30];
	ssize_t size;
	u32 apg_state_reset = 0;

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);
	if (!npu_device) {
		ret = -EINVAL;
		npu_err("Failed to get npu_device\n");
		goto p_err;
	}
	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EINVAL;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtouint(buf, 10, &apg_state_reset);
	if (ret) {
		npu_err("Failed to set ifpo_state reset(%d)\n", ret);
		ret = -EINVAL;
		goto p_err;
	}

	if (!test_bit(NPU_DEVICE_STATE_OPEN, &npu_device->state)) {
		npu_system->dhcp_table->APG_COUNT = 0;
		npu_system->dhcp_table->APG_TIME = 0;
	}

	return size;
p_err:
	return ret;
}

static const struct file_operations npu_debug_apg_state_fops = {
	.open		= npu_debug_apg_state_open,
	.read		= seq_read,
	.write		= npu_debug_apg_state_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

static int npu_debug_apg_dump_on_show(struct seq_file *file, void *unused)
{
	int ret = 0;
	volatile u32 apg_dump_on;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);
	if (!npu_device) {
		ret = -EINVAL;
		npu_err("Failed to get npu_device\n");
		goto p_err;
	}
	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	apg_dump_on = npu_system->dhcp_table->ENABLE_DUMP_APG;

	seq_printf(file, "IFPO_dump_on : %s\n", apg_dump_on ? "on" : "off");

	return 0;
p_err:
	return ret;
}

static int npu_debug_apg_dump_on_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_debug_apg_dump_on_show,
			inode->i_private);
}

static ssize_t npu_debug_apg_dump_on_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	char buf[30];
	ssize_t size;
	u32 apg_dump_on = 0;

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);
	if (!npu_device) {
		ret = -EINVAL;
		npu_err("Failed to get npu_device\n");
		goto p_err;
	}
	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EINVAL;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtouint(buf, 10, &apg_dump_on);
	if (ret) {
		npu_err("Failed to set ifpo_state reset(%d)\n", ret);
		ret = -EINVAL;
		goto p_err;
	}

	if (!test_bit(NPU_DEVICE_STATE_OPEN, &npu_device->state)) {
		npu_system->dhcp_table->ENABLE_DUMP_APG = apg_dump_on;
	}

	return size;
p_err:
	return ret;
}

static const struct file_operations npu_debug_apg_dump_on_fops = {
	.open		= npu_debug_apg_dump_on_open,
	.read		= seq_read,
	.write		= npu_debug_apg_dump_on_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

static int npu_debug_force_stuck_show(struct seq_file *file, void *unused)
{
	int ret = 0;
	volatile u32 force_stuck;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);
	if (!npu_device) {
		ret = -EINVAL;
		npu_err("Failed to get npu_device\n");
		goto p_err;
	}
	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	force_stuck = npu_system->dhcp_table->FORCE_STUCK;

	seq_printf(file, "force_stuck : %u\n", force_stuck);

	return 0;
p_err:
	return ret;
}

static int npu_debug_force_stuck_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_debug_force_stuck_show,
			inode->i_private);
}

static ssize_t npu_debug_force_stuck_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	char buf[30];
	ssize_t size;
	u32 force_stuck = 0;

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);
	if (!npu_device) {
		ret = -EINVAL;
		npu_err("Failed to get npu_device\n");
		goto p_err;
	}
	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EINVAL;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtouint(buf, 10, &force_stuck);
	if (ret) {
		npu_err("Failed to set force_stuck reset(%d)\n", ret);
		ret = -EINVAL;
		goto p_err;
	}

	if (force_stuck)
		npu_system->dhcp_table->FORCE_STUCK = 0xDEADC0DE;

	return size;
p_err:
	return ret;
}

static const struct file_operations npu_debug_force_stuck_fops = {
	.open		= npu_debug_force_stuck_open,
	.read		= seq_read,
	.write		= npu_debug_force_stuck_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

static int npu_debug_recovery_disable_show(struct seq_file *file, void *unused)
{
	int ret = 0;
	volatile u32 recovery_disable;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);
	if (!npu_device) {
		ret = -EINVAL;
		npu_err("Failed to get npu_device\n");
		goto p_err;
	}
	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	recovery_disable = npu_system->dhcp_table->RECOVERY_DISABLE;

	seq_printf(file, "recovery_disable : %u\n", recovery_disable);

	return 0;
p_err:
	return ret;
}

static int npu_debug_recovery_disable_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_debug_recovery_disable_show,
			inode->i_private);
}

static ssize_t npu_debug_recovery_disable_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	char buf[30];
	ssize_t size;
	u32 recovery_disable = 0;

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);
	if (!npu_device) {
		ret = -EINVAL;
		npu_err("Failed to get npu_device\n");
		goto p_err;
	}
	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EINVAL;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtouint(buf, 10, &recovery_disable);
	if (ret) {
		npu_err("Failed to set recovery_disable reset(%d)\n", ret);
		ret = -EINVAL;
		goto p_err;
	}

	npu_system->dhcp_table->RECOVERY_DISABLE = recovery_disable;

	return size;
p_err:
	return ret;
}

static const struct file_operations npu_debug_recovery_disable_fops = {
	.open		= npu_debug_recovery_disable_open,
	.read		= seq_read,
	.write		= npu_debug_recovery_disable_write,
	.llseek		= seq_lseek,
	.release	= single_release
};

static u32 coresight_probe_cnt;

static int npu_debug_coresight_probe_show(struct seq_file *file, void *unused)
{
	int ret = 0;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);
	if (!npu_device) {
		ret = -EINVAL;
		npu_err("Failed to get npu_device\n");
		goto p_err;
	}
	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	seq_printf(file, "coresight_probe is %s\n", coresight_probe_cnt ? "done" : "not yet");

	return 0;
p_err:
	return ret;
}

static int npu_debug_coresight_probe_open(struct inode *inode, struct file *file)
{
	return single_open(file, npu_debug_coresight_probe_show,
			inode->i_private);
}

static ssize_t npu_debug_coresight_probe_write(struct file *filp,
		const char __user *user_buf, size_t count, loff_t *ppos)
{
	int ret = 0;

	struct npu_device *npu_device;
	struct npu_system *npu_system;

	char buf[30];
	ssize_t size;
	u32 value = 0;

	npu_device = container_of(npu_debug_ref, struct npu_device, debug);
	if (!npu_device) {
		ret = -EINVAL;
		npu_err("Failed to get npu_device\n");
		goto p_err;
	}

	npu_system = &npu_device->system;
	if (!npu_system) {
		ret = -EINVAL;
		npu_err("Failed to get npu_system\n");
		goto p_err;
	}

	if (count > sizeof(buf) - 1) {
		ret = -EFAULT;
		npu_err("Count(%zd) is larger than buf size\n", count);
		goto p_err;
	}

	size = simple_write_to_buffer(buf, sizeof(buf), ppos, user_buf, count);
	if (size <= 0) {
		ret = -EINVAL;
		npu_err("Failed to get user parameter(%zd)\n", size);
		goto p_err;
	}
	buf[size - 1] = '\0';

	ret = kstrtouint(buf, 10, &value);
	if (ret) {
		npu_err("Failed to set force_stuck reset(%d)\n", ret);
		ret = -EINVAL;
		goto p_err;
	}

	if (!coresight_probe_cnt && value == 1) {
		struct npu_hw_device *hdev;

		npu_hwdev_register_hwdevs(npu_device, npu_system);
		hdev = npu_system->hwdev_list[NPU_HWDEV_ID_DNC];

		if (hdev) {
			ret = pm_runtime_get_sync(hdev->dev);
			if (ret) {
				npu_err("fail in runtime resume(%d)\n", ret);
				ret = -EINVAL;
				goto p_err;
			}
		}

		ret = funnel_start_probe();
		if (ret) {
			npu_err("fail in funnel_start_probe(%d)\n", ret);
			ret = -EINVAL;
			goto p_err;
		}

		ret = stm_start_probe();
		if (ret) {
			npu_err("fail in stm_start_probe(%d)\n", ret);
			ret = -EINVAL;
			goto p_err;
		}

		ret = tmc_start_probe();
		if (ret) {
			npu_err("fail in tmc_start_probe(%d)\n", ret);
			ret = -EINVAL;
			goto p_err;
		}

		if (hdev) {
			ret = pm_runtime_put_sync(hdev->dev);
			if (ret) {
				npu_err("fail in runtime suspend(%d)\n", ret);
				ret = -EINVAL;
				goto p_err;
			}
		}

		coresight_probe_cnt = 0xD02E;
	}

	return size;
p_err:
	return ret;
}

static const struct file_operations npu_debug_coresight_probe_fops = {
	.open		= npu_debug_coresight_probe_open,
	.read		= seq_read,
	.write		= npu_debug_coresight_probe_write,
	.llseek		= seq_lseek,
	.release	= single_release
};
#endif

int npu_debug_probe(struct npu_device *npu_device)
{
	int ret = 0;

	/* Save reference */
	npu_debug_ref = &npu_device->debug;
	memset(npu_debug_ref, 0, sizeof(*npu_debug_ref));

	probe_info("Loading npu_debug : starting\n");
	npu_debug_ref->npumem.copy = NULL;
	npu_debug_ref->npuimb.copy = NULL;
	npu_debug_ref->dfile_root = debugfs_create_dir(DEBUG_FS_ROOT_NAME, NULL);

	if (!npu_debug_ref->dfile_root) {
		probe_err("Loading npu_debug : debugfs root [%s] can not be created\n",
			  DEBUG_FS_ROOT_NAME);

		npu_debug_ref->dfile_root = NULL;
		ret = -ENOENT;
		goto err_exit;
	}
	probe_info("Loading npu_debug : debugfs root [%s] created\n"
		   , DEBUG_FS_ROOT_NAME);
	set_state_bit(FS_READY);

	ret = npu_debug_register(DEBUG_FS_LAYER_INFO_NAME
				 , &npu_hw_debug_layer_range_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for layer range can not be created(%d)\n", ret);
		goto err_exit;
	}

	ret = npu_debug_register(DEBUG_FS_COLD_BOOT_NAME
				 , &npu_debug_cold_boot_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for cold_boot can not be created(%d)\n", ret);
		goto err_exit;
	}

	ret = npu_debug_register(DEBUG_FS_S2D_MODE_NAME
				 , &npu_debug_s2d_mode_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for s2d_mode can not be created(%d)\n", ret);
		goto err_exit;
	}
#if NPU_DD_SYNC_VERSION > 5
	ret = npu_debug_register(DEBUG_FS_DUMP_MODE_NAME
				 , &npu_debug_dump_mode_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for dump_mode can not be created(%d)\n", ret);
		goto err_exit;
	}

	ret = npu_debug_register(DEBUG_FS_DUMP_NPUMEM_NAME
				 , &npu_debug_dump_npumem_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for npumem can not be created(%d)\n", ret);
		goto err_exit;
	}

	ret = npu_debug_register(DEBUG_FS_DUMP_IMB_NAME
				 , &npu_debug_dump_imb_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for npuimb can not be created(%d)\n", ret);
		goto err_exit;
	}
#endif

	ret = npu_debug_register(DEBUG_FS_CLOCK_NPUCON_MIN_NAME
				 , &npu_debug_clock_npucon_min_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for clock_npucon_min can not be created(%d)\n", ret);
		goto err_exit;
	}

	ret = npu_debug_register(DEBUG_FS_CLOCK_NPUCON_MAX_NAME
				 , &npu_debug_clock_npucon_max_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for clock_npucon_max can not be created(%d)\n", ret);
		goto err_exit;
	}

	ret = npu_debug_register(DEBUG_FS_CLOCK_NPU0_MIN_NAME
				 , &npu_debug_clock_npu0_min_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for clock_npu0_min can not be created(%d)\n", ret);
		goto err_exit;
	}

	ret = npu_debug_register(DEBUG_FS_CLOCK_NPU0_MAX_NAME
				 , &npu_debug_clock_npu0_max_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for clock_npu0_max can not be created(%d)\n", ret);
		goto err_exit;
	}

	ret = npu_debug_register(DEBUG_FS_CLOCK_NPU1_MIN_NAME
				 , &npu_debug_clock_npu1_min_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for clock_npu1_min can not be created(%d)\n", ret);
		goto err_exit;
	}

	ret = npu_debug_register(DEBUG_FS_CLOCK_NPU1_MAX_NAME
				 , &npu_debug_clock_npu1_max_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for clock_npu1_max can not be created(%d)\n", ret);
		goto err_exit;
	}

#if IS_ENABLED(CONFIG_SOC_S5E9955)
	ret = npu_debug_register(DEBUG_FS_CIDLE_NAME, &npu_debug_cidle_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for cilde can not be created(%d)\n", ret);
		goto err_exit;
	}
#endif

	ret = npu_debug_register(DEBUG_FS_EXPAND_DVA, &npu_debug_expand_dva_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for expand_dva can not be created(%d)\n", ret);
		goto err_exit;
	}

#if IS_ENABLED(CONFIG_SOC_S5E9965)
	ret = npu_debug_register(DEBUG_FS_IFPO_STATE_NAME, &npu_debug_apg_state_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for apg state can not be created(%d)\n", ret);
		goto err_exit;
	}

	ret = npu_debug_register(DEBUG_FS_IFPO_DUMP_ON_NAME, &npu_debug_apg_dump_on_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for apg dump on can not be created(%d)\n", ret);
		goto err_exit;
	}

	ret = npu_debug_register(DEBUG_FS_FORCE_STUCK, &npu_debug_force_stuck_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for force stuck can not be created(%d)\n", ret);
		goto err_exit;
	}

	ret = npu_debug_register(DEBUG_FS_RECOVERY_DISABLE, &npu_debug_recovery_disable_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for force stuck can not be created(%d)\n", ret);
		goto err_exit;
	}

	ret = npu_debug_register(DEBUG_FS_CORESIGHT_PROBE, &npu_debug_coresight_probe_fops);
	if (ret) {
		probe_err("loading npu_debug : debugfs for force stuck can not be created(%d)\n", ret);
		goto err_exit;
	}

	coresight_probe_cnt = 0;
#endif
	ret = npu_ver_probe(npu_device);
	if (ret) {
		probe_err("loading npu_debug : npu_ver_probe failed(%d).\n", ret);
		goto err_exit;
	}

	return 0;

err_exit:
	return ret;
}

int npu_debug_release(void)
{
	int ret = 0;
	struct npu_device	*npu_device;
	struct device		*dev;

	if (!check_state_bit(FS_READY)) {
		/* No need to clean-up */
		probe_err("not ready in npu_debug\n");
		return -EPERM;
	}

	if (unlikely(!npu_debug_ref)) {
		npu_err("Failed to get npu_debug_ref\n");
		return -EINVAL;
	}

	/* Retrieve struct device to use devm_XX api */
	npu_device = container_of(npu_debug_ref, struct npu_device, debug);
	dev = npu_device->dev;

	/* remove version info */
	ret = npu_ver_release(npu_device);
	if (ret) {
		probe_err("npu_ver_release error : ret = %d\n", ret);
		return ret;
	}

	/* Remove debug fs entries */
	debugfs_remove_recursive(npu_debug_ref->dfile_root);
	probe_info("unloading npu_debug: root node is removed.\n");

	clear_state_bit(FS_READY);
	return ret;
}

int npu_debug_open(struct npu_device *npu_device)
{
	return 0;
}

int npu_debug_close(struct npu_device *npu_device)
{
	return 0;
}

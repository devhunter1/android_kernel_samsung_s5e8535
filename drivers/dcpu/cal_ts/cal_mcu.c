// SPDX-License-Identifier: GPL-2.0-only
/* cal_mcu.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 * Authors:
 *	Sung Yun Kim <ksy0584.kim@samsung.com>
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */
#include <linux/firmware.h>
#include <linux/debugfs.h>
#include <linux/kthread.h>
#include <linux/err.h>
#include <linux/sched.h>

#include "dcpu_interface.h"
#include "cal_common.h"

/*******************************************************
 ******************* Global variable *******************
 *******************************************************/
static struct cal_info mcu_info;
static struct cal_debug mcu_dbg;
static struct cal_logbuf mcu_logbuf;
int cal_mcu_log_level;

/*******************************************************
 ******************* Static Functions ******************
 *******************************************************/

/*******************************************************
 ********************** Functions **********************
 *******************************************************/
int cal_logbuf_print(void)
{
	int ret = 0;
	int tail, length;
	char print;

	tail = mcu_logbuf.tail;
	ret = cal_sram_read(&mcu_logbuf, sizeof(struct cal_logbuf), DCPU_LOGBUF_BASE);
	if (ret < 0) {
		dcpu_err("%s, sram read fail", __func__);
		return -1;
	}

	if (mcu_logbuf.head == tail) {
		mcu_logbuf.tail = tail;
		return ret;
	} else if (mcu_logbuf.head > tail) {
		length = mcu_logbuf.head - tail;
	} else {
		length = (mcu_logbuf.capacity - tail) + mcu_logbuf.head;
	}

	dcpu_info("FW log:");
	for (int i = 0; i < length; i++) {
		print = (char)cal_sram_logbuf_read(DCPU_LOGBUF_BASE + sizeof(struct cal_logbuf), tail++);
		tail = tail % mcu_logbuf.capacity;

		if (print == '\n' && ((i + 1) != length)) {
			dcpu_info("FW log:");
			continue;
		}

		if (print >= ' ' && print <= '~')
			printk(KERN_CONT "%c", print);
		else
			printk(KERN_CONT " ");

	}
	mcu_logbuf.tail = tail;

	return ret;
}

int cal_check_and_get_info(struct device *dev)
{
	const struct firmware *entry;
	int ret;

	ret = request_firmware(&entry, "dcpu.mcu.bin", dev);

	if (ret)
		dcpu_err("cannot find dcpu firmware\n");

	release_firmware(entry);

	return 0;
}

int cal_get_display_info(void)
{
	struct cal_info runtime_info;
	int ret;

	ret = cal_sram_read((void *)&runtime_info, sizeof(struct cal_info), DCPU_INFO_BASE);
	if (ret < 0)
		return -EINVAL;

	mcu_info.display.xres = runtime_info.display.xres;
	mcu_info.display.yres = runtime_info.display.yres;
	mcu_info.display.addr_fb = runtime_info.display.addr_fb;

	dcpu_dbg("%s, xres:%d, yres:%d, addr_fb:0x%08x\n", __func__,
		mcu_info.display.xres, mcu_info.display.yres,
		mcu_info.display.addr_fb);

	return 0;
}

static void cal_mcu_remap(void)
{
	dcpu_write_io(DCPU_REG_MCU, REMAP_OFFSET, DCPU_REMAP_BASE_DPU);
	dcpu_write_io(DCPU_REG_MCU, REMAP_OFFSET + 0x4, DCPU_REMAP_BASE_SYSREG);
	dcpu_write_io(DCPU_REG_MCU, REMAP_OFFSET + 0x8, DCPU_REMAP_BASE_MBOX_AP);
	dcpu_write_io(DCPU_REG_MCU, REMAP_OFFSET + 0xC, DCPU_REMAP_BASE_MBOX_APM);
	dcpu_write_io(DCPU_REG_MCU, REMAP_OFFSET + 0x10, DCPU_REMAP_BASE_MBOX_CHUB);
}


void cal_mcu_boot_on(void)
{
	dcpu_write_io(DCPU_REG_MCU, DCPU_CTRL0_OFFSET, DCPU_IRQ_EABLE_MASK);
	dcpu_write_io(DCPU_REG_MCU, 0, DCPU_BOOT_ON);
}

int cal_mcu_fw_download(struct device *dev)
{
	const struct firmware *entry;
	int ret = 0;

	dcpu_dbg("Firmware download...\n");

	ret = request_firmware(&entry, "dcpu.mcu.bin", dev);
	if (ret) {
		dcpu_err("cannot find dcpu firmware\n");
	} else {
		cal_sram_write((void *)entry->data, entry->size, 0);
		cal_mcu_remap();
		cal_mcu_boot_on();
		dcpu_dbg("DCPU FW download done.\n");
	}

	release_firmware(entry);

	return ret;
}

int cal_dbg_init(struct device *dev)
{
	mcu_dbg.root = debugfs_create_dir("dcpu", NULL);
	dcpu_info("dbg init done\n");
	mcu_logbuf.tail = 0;

	return 0;
}

int cal_dbg_register_logbuf_fops(void *dcpu, const struct file_operations *fops)
{
	mcu_dbg.logbuf_enable =
		debugfs_create_file("logbuf_enable", 0666, mcu_dbg.root,
					dcpu, fops);
	mcu_dbg.logbuf_thread = NULL;

	return 0;
}

int cal_dbg_release(void)
{
	debugfs_remove(mcu_dbg.logbuf_enable);
	debugfs_remove(mcu_dbg.root);

	return 0;
}

int cal_set_thread(int(*func)(void *), void *arg)
{
	struct task_struct *thread = mcu_dbg.logbuf_thread;

	if (thread == NULL) {
		mcu_dbg.logbuf_thread = kthread_run(func, arg, "dcpu_logbuf_thread");
		if (IS_ERR(thread)) {
			dcpu_err("Failed to create thread: %ld\n", PTR_ERR(thread));
			return PTR_ERR(thread);
		}
		dcpu_info("FW logbuf thread start!!");
	} else if (func == NULL) {
		kthread_stop(mcu_dbg.logbuf_thread);
		mcu_dbg.logbuf_thread = NULL;
		dcpu_info("FW logbuf thread stop!!");
	} else if (thread != NULL) {
		dcpu_info("FW logbuf thread is already runnig...");
	}

	return 0;
}

int cal_set_mcu_log_level(int val)
{
	cal_mcu_log_level = val;

	return 0;
}

int cal_reset_assert(void)
{
	dcpu_write_io(DCPU_REG_MCU, 0, true);
	return 0;
}

int cal_reset_release(void)
{
	dcpu_write_io(DCPU_REG_MCU, 0, false);
	return 0;
}

static struct cal_mcu_dbg cal_mcu_dbg_ops = {
	.print = cal_logbuf_print,
	.init = cal_dbg_init,
	.release = cal_dbg_release,
	.set_thread = cal_set_thread,
	.set_mcu_log_level = cal_set_mcu_log_level,
	.register_logbuf_fops = cal_dbg_register_logbuf_fops,
	.reset_assert = cal_reset_assert,
	.reset_release = cal_reset_release,
};

static struct cal_mcu_info cal_mcu_info_ops = {
	.check_and_get_info = cal_check_and_get_info,
	.get_display_info = cal_get_display_info,
	.fw_download = cal_mcu_fw_download,
};

struct cal_mcu_dbg *get_cal_mcu_dbg(void)
{
	dcpu_info("%s, call\n", __func__);
	return &cal_mcu_dbg_ops;
}

struct cal_mcu_info *get_cal_mcu_info(void)
{
	dcpu_info("%s, call\n", __func__);
	return &cal_mcu_info_ops;
}

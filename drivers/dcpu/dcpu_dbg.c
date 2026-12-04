// SPDX-License-Identifier: GPL-2.0-only
/* dcpu_dbg.c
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
#include <linux/kthread.h>
#include <linux/debugfs.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/uaccess.h>
#include <linux/iommu.h>

#include "dcpu_drv.h"
#include "dcpu_proc.h"
#include "dcpu_interface.h"

/*******************************************************
 *********************** Defines ***********************
 *******************************************************/
#define BUF_SIZE_LOOPBACK 50

/*******************************************************
 ******************* Global variable *******************
 *******************************************************/
int dcpu_log_level = 7;
char tx_buf[BUF_SIZE_LOOPBACK] = "KORU PIPE loopback test";
char rx_buf[BUF_SIZE_LOOPBACK];

/*******************************************************
 ******************* Static Functions ******************
 *******************************************************/
static int dcpu_logbuf_thread(void *arg)
{
	struct dcpu_device *dcpu = (struct dcpu_device *)arg;

	NULL_CHECK(dcpu);

	//SAFE_CAL_INFO(dcpu, check_and_get_info, dcpu->dev);

	while (!kthread_should_stop()) {
		mutex_lock(&dcpu->dcpu_lock);
		if (dcpu->state != DCPU_STATE_OFF)
			SAFE_CAL_DBG(dcpu, print);

		mutex_unlock(&dcpu->dcpu_lock);
		msleep(1000);
	}

	return 0;
}

static int dcpu_logbuf_start(struct dcpu_device *dcpu)
{
	int ret = 0;

	NULL_CHECK(dcpu);

	ret = SAFE_CAL_DBG(dcpu, set_thread, dcpu_logbuf_thread, (void *)dcpu);
	if (ret < 0) {
		dcpu_info("set_thread fail. ret : %d\n", ret);
		return -1;
	}

	return 0;
}

static int dcpu_logbuf_stop(struct dcpu_device *dcpu)
{
	int ret = 0;

	NULL_CHECK(dcpu);

	SAFE_CAL_DBG(dcpu, set_thread, NULL, (void *)dcpu);
	if (ret < 0) {
		dcpu_info("set_thread fail. ret : %d\n", ret);
		return -1;
	}

	return 0;
}

static int dcpu_logbuf_enable_show(struct seq_file *s, void *unused)
{
	return 0;
}

static int dcpu_logbuf_enable_open(struct inode *inode, struct file *file)
{
	return single_open(file, dcpu_logbuf_enable_show, inode->i_private);
}

static ssize_t dcpu_logbuf_enable_write(struct file *file,
						const char __user *buf, size_t count,
						loff_t *f_ops)
{
	struct seq_file *m = file->private_data;
	struct dcpu_device *dcpu = m->private;
	char *buf_data;
	int ret;
	int enable;

	NULL_CHECK(dcpu);
	if (!count)
		return count;

	buf_data = kmalloc(count, GFP_KERNEL);
	if (buf_data == NULL)
		return count;

	ret = copy_from_user(buf_data, buf, count);
	if (ret < 0)
		goto out;

	buf_data[count - 1] = '\0';
	ret = kstrtoint(buf_data, 0, &enable);
	if (ret)
		goto out;

	if (enable)
		dcpu_logbuf_start(dcpu);
	else
		dcpu_logbuf_stop(dcpu);

out:
	kfree(buf_data);
	return count;
}

static const struct file_operations dcpu_logbuf_enable_fops = {
	.owner = THIS_MODULE,
	.open = dcpu_logbuf_enable_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
	.write = dcpu_logbuf_enable_write,
};

/*******************************************************
 ********************** Functions **********************
 *******************************************************/
int dcpu_sysmmu_fault_handler(struct iommu_fault *fault, void *data)
{

	dcpu_info("%s +\n", __func__);

	return 0;
}

void dcpu_dbg_uninit(void *data)
{
	struct dcpu_device *dcpu = data;

	SAFE_CAL_DBG(dcpu, release);
}

int dcpu_dbg_init(struct dcpu_device *dcpu)
{
	NULL_CHECK(dcpu);

	SAFE_CAL_DBG(dcpu, init, dcpu->dev);
	dcpu_memlog_init(dcpu);
	SAFE_CAL_DBG(dcpu, register_logbuf_fops, dcpu, &dcpu_logbuf_enable_fops);

	return devm_add_action_or_reset(dcpu->dev, dcpu_dbg_uninit, dcpu);
}

// SPDX-License-Identifier: GPL-2.0-only
/* dcpu_dev.c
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
#include <linux/mm.h>
#include <linux/uaccess.h>
#include <linux/compat.h>
#include <linux/delay.h>
#include <linux/firmware.h>

#include "dcpu_drv.h"
#include "dcpu_dev.h"
#include "dcpu_proc.h"
#include "dcpu_interface.h"

/*******************************************************
 ******************* Static Functions ******************
 *******************************************************/
long dcpu_dev_ioctl(struct file *file, unsigned int cmd, unsigned long arg_)
{
	int ret = 0;
	void __user *argp = (void __user *)arg_;
	struct dcpu_device *dcpu;
	struct device *dev;
	uint8_t *buf = 0;
	uint32_t size = 0;
	unsigned int nr = DCPU_IOCTL_NR(cmd);

	NULL_CHECK(file);
	dcpu = file->private_data;
	ERR_OR_NULL_CHECK_MSG(dcpu, "dcpu device is NULL\n");

	dev = dcpu->dev;

	get_dcpu_ioctl_table(nr).func(dcpu, argp, buf, size);

	return ret;
}

static int dcpu_dev_open(struct inode *inode, struct file *file)
{
	struct dcpu_device *dcpu;

	dcpu_dbg("%s call\n", __func__);

	NULL_CHECK(inode);
	NULL_CHECK(file);

	dcpu = container_of(inode->i_cdev, struct dcpu_device, chardev.cdev);
	if (!dcpu) {
		dcpu_err("container_of failed: dcpu is null");
		return -1;
	}

	file->private_data = dcpu;
	return 0;
}

static ssize_t dcpu_dev_read(struct file *file, char *buffer, size_t length,
				loff_t *offset)
{
	dcpu_dbg("\n%s call\n", __func__);
	return length;
}

static ssize_t dcpu_dev_write(struct file *file, const char *buffer,
				 size_t length, loff_t *offset)
{
	struct dcpu_device *dcpu;
	char *data = 0;
	size_t count = length;

	NULL_CHECK(file);
	dcpu = file->private_data;
	NULL_CHECK(dcpu);

	if (copy_from_user(data, buffer, count)) {
		dcpu_err("copy_from_user failed\n");
		return -EFAULT;
	}

	dcpu_dbg("\n%s call\n", __func__);
	return 0;
}

static const struct file_operations dcpu_dev_fileops = {
	.owner = THIS_MODULE,
	.open = dcpu_dev_open,
	.read = dcpu_dev_read,
	.write = dcpu_dev_write,
	.unlocked_ioctl = dcpu_dev_ioctl,
	//.poll = dcpu_dev_poll,
	//.mmap = dcpu_dev_mmap,
};

static void dcpu_dev_uninit(void *data)
{
	struct dcpu_device *dcpu = data;
	struct dcpu_chardev_info *chardev;

	dcpu_dbg("%s call\n", __func__);

	chardev = &dcpu->chardev;

	device_destroy(chardev->class, chardev->devid);
	class_destroy(chardev->class);
	cdev_del(&dcpu->chardev.cdev);
	unregister_chrdev_region(chardev->devid, 1);
}

/*******************************************************
 ********************** Functions **********************
 *******************************************************/
int dcpu_dev_init(struct dcpu_device *dcpu)
{
	int ret = 0;
	struct dcpu_chardev_info *chardev;

	dcpu_dbg("%s call\n", __func__);

	NULL_CHECK(dcpu);
	chardev = &dcpu->chardev;

	ret = alloc_chrdev_region(&chardev->devid, 0, 1, CDEV_NAME);
	if (ret < 0) {
		dcpu_err("failed to alloc dcpu dev: %d\n", ret);
		goto err;
	}
	cdev_init(&dcpu->chardev.cdev, &dcpu_dev_fileops);
	cdev_add(&dcpu->chardev.cdev, chardev->devid, 1);

	chardev->class = class_create(CDEV_NAME);

	if (IS_ERR(chardev->class)) {
		ret = PTR_ERR(chardev->class);
		dcpu_err("failed to create dcpu class: %d\n", ret);
		goto err;
	}

	chardev->csdev = device_create(chardev->class, NULL, chardev->devid, dcpu, CDEV_NAME);
	if (IS_ERR(chardev->csdev)) {
		ret = PTR_ERR(chardev->csdev);
		dcpu_err("failed to create dcpu device: %d\n", ret);
		goto err;
	}

	dcpu_dbg("character device init\n");
	return devm_add_action_or_reset(dcpu->dev, dcpu_dev_uninit, dcpu);

err:
	if (chardev->class)
		class_destroy(chardev->class);
	if (chardev->devid) {
		cdev_del(&dcpu->chardev.cdev);
		unregister_chrdev_region(chardev->devid, 1);
	}

	return ret;
}

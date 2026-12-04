/****************************************************************************
 *
 * Copyright (c) 2014 - 2025 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/
#include <linux/version.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/mm.h>
#include <linux/vmalloc.h>
#include "wlbtd_kernellog.h"

#define N_MINORS	1

static struct class *wlbtd_kernellog_class;
static struct cdev wlbtd_kernellog_dev[N_MINORS];
static dev_t dev_num;
static unsigned long kernellog_start_address = 0;

static int wlbtd_kernellog_open(struct inode *inode, struct file *filp)
{
	pr_info("wlbtd_kernellog_open\n");
	return 0;
}

static int wlbtd_kernellog_release(struct inode *inode, struct file *filp)
{
	pr_info("wlbtd_kernellog_release\n");
	return 0;
}

static int wlbtd_kernellog_mmap(struct file *filp, struct vm_area_struct *vma)
{
	unsigned long start = vma->vm_start;
	unsigned long size = vma->vm_end - vma->vm_start;
	unsigned long pos = kernellog_start_address;
	unsigned long page;
	int ret;

	if (!pos) {
		pr_err("kernellog base address is NULL\n");
		return -1;
	}

	while (size > 0) {
		page = PHYS_PFN(pos);
		ret = remap_pfn_range(vma, start, page, PAGE_SIZE, PAGE_SHARED);
		if (ret) {
			pr_err("remap failed, ret = %d\n", ret);
			return -EAGAIN;
		}
		start += PAGE_SIZE;
		pos += PAGE_SIZE;
		if (size > PAGE_SIZE)
			size -= PAGE_SIZE;
		else
			size = 0;
	}

	return 0;
}

static const struct file_operations wlbtd_kernellog_fops = {
	.owner          = THIS_MODULE,
	.open           = wlbtd_kernellog_open,
	.mmap           = wlbtd_kernellog_mmap,
	.release        = wlbtd_kernellog_release,
};

void wlbtd_kernellog_set_region(unsigned long mem_start)
{
	kernellog_start_address = mem_start;
}

int wlbtd_kernellog_create(void)
{
	struct device *dev;
	int i;
	int ret;
	dev_t curr_dev;

	/* Request the kernel for N_MINOR devices */
	ret = alloc_chrdev_region(&dev_num, 0, N_MINORS, "wlbtd_kernellog");
	if (ret) {
		pr_err("alloc_chrdev_region failed");
		goto error;
	}

	/* Create a class : appears at /sys/class */
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 6, 0))
	wlbtd_kernellog_class = class_create("wlbtd_kernellog_class");
#else
	wlbtd_kernellog_class = class_create(THIS_MODULE, "wlbtd_kernellog_class");
#endif
	if (IS_ERR(wlbtd_kernellog_class)) {
		ret = PTR_ERR(wlbtd_kernellog_class);
		goto error_class;
	}

	/* Initialize and create each of the device(cdev) */
	for (i = 0; i < N_MINORS; i++) {
		/* Associate the cdev with a set of file_operations */
		cdev_init(&wlbtd_kernellog_dev[i], &wlbtd_kernellog_fops);

		ret = cdev_add(&wlbtd_kernellog_dev[i], dev_num, 1);
		if (ret)
			pr_err("cdev_add failed");

		wlbtd_kernellog_dev[i].owner = THIS_MODULE;
		/* Build up the current device number. To be used further */
		dev = device_create(wlbtd_kernellog_class, NULL, dev_num, NULL, "wlbtd_kernellog_%d", i);
		if (IS_ERR(dev)) {
			pr_err("device_create failed");
			ret = PTR_ERR(dev);
			cdev_del(&wlbtd_kernellog_dev[i]);
			continue;
		}
		curr_dev = MKDEV(MAJOR(dev_num), MINOR(dev_num) + i);
	}
	return 0;

error_class:
	unregister_chrdev_region(dev_num, N_MINORS);
error:
	return 0;
}

int wlbtd_kernellog_destroy(void)
{
	int i;

	device_destroy(wlbtd_kernellog_class, dev_num);
	for (i = 0; i < N_MINORS; i++)
		cdev_del(&wlbtd_kernellog_dev[i]);
	class_destroy(wlbtd_kernellog_class);
	unregister_chrdev_region(dev_num, N_MINORS);
	return 0;
}

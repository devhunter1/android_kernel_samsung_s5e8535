// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung EXYNOS CAMERA PostProcessing vps driver
 *
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/sched/clock.h>

#include "pablo-vps-stm.h"

struct vps_stm_ts_stat {
	unsigned long long kmsg_time_ns;
	int trace_set;
};

static struct vps_stm_ts_stat vps_stm_ts_stat = {
	.kmsg_time_ns = 0,
	.trace_set = 0,
};


static int vps_stm_enable;

static ssize_t stm_enable_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d", vps_stm_enable);
}

static ssize_t stm_enable_store(struct device *dev, struct device_attribute *attr,
		const char *buf, size_t len)
{
	int ret;

	ret = kstrtoint(buf, 0, &vps_stm_enable);
	if (ret) {
		vps_err("Failed to convert(err:%d)\n", ret);
		return ret;
	}

	return len;
}

static int vps_stm_enable_capture(struct vps_dev *vps)
{
	int ret = 0;

	if (!vps_stm_enable)
		return ret;

	ret = vps_enable_casip_npe_stm(vps);
	if (ret) {
		vps_err("Failed to Enable casip and npe stm events\n");
		goto out;
	}

out:
	return ret;
}

static int vps_stm_disable_capture(struct vps_dev *vps)
{
	return 0;
}

static void update_stm_ts_stat(void)
{
	vps_stm_ts_stat.kmsg_time_ns = sched_clock();
}

static int vps_stm_link(struct stm_source_data *data)
{
	int ret = 0;

	struct vps_stm *pvps_stm
		= container_of(data, struct vps_stm, data);
	vps_dbg("%s data = %p, system = %p\n", __func__, data, pvps_stm->vps);

	ret = vps_stm_unlock_access();
	if (ret) {
		vps_err("Failed to unlock vps stm access registers\n");
		goto out;
	}

	ret = vps_cssys_config_enable();
	if (ret) {
		vps_err("Failed to set cssys config\n");
		goto out_err;
	}

	ret = vps_set_stm_enable();
	if (ret) {
		vps_err("Failed to set STM enable config\n");
		goto out_err;
	}

	update_stm_ts_stat();

out_err:
	ret = vps_stm_lock_access();
	if (ret)
		vps_err("Failed to lock vps stm access registers\n");

out:
	return ret;
}

static void vps_stm_unlink(struct stm_source_data *data)
{
	vps_dbg("Top\n");
}

/*
 * sysfs attribute for STM enable
 *   name = dev_attr_stm_enable
 *   show = stm_enable_show
 *   store = stm_enable_store
 */
static DEVICE_ATTR_RW(stm_enable);

static int register_stm_sysfs(struct vps_dev *vps)
{
	int ret = 0;

	ret = device_create_file(vps->dev, &dev_attr_stm_enable);
	if (ret)
		vps_err("Failed to create sysfs file for vps_stm_enable,ret:%d\n", ret);

	return ret;
}

static ssize_t stm_ts_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	int ret;
	unsigned long long kmsg_time_us;

	/* Calculate rounded value to micro seconds */
	kmsg_time_us = (vps_stm_ts_stat.kmsg_time_ns + 500) / 1000;
	ret = scnprintf(buf, PAGE_SIZE,
		"STM timestamp status :\n"
		" - kmsg_time : %llu us\n"
		" - kmsg_raw_time : %llu\n"
		" - Trace set : %02x\n",
		kmsg_time_us, vps_stm_ts_stat.kmsg_time_ns,
		vps_stm_ts_stat.trace_set);

	return ret;
}

static ssize_t stm_ts_store(
		struct device *dev, struct device_attribute *attr,
		const char *buf, size_t len)
{
	int ret;

	ret = kstrtoint(buf, 0, &vps_stm_ts_stat.trace_set);
	if (ret) {
		vps_err("Failed to convert(err:%d)\n", ret);
		return ret;
	}

	return len;
}

/*
 * sysfs attribute for STM Timestamp stat
 *   name = dev_attr_stm_ts
 *   show = stm_ts_show
 *   store = stm_ts_store
 */
static DEVICE_ATTR_RW(stm_ts);

static int register_stm_ts_sysfs(struct vps_dev *vps)
{
	int ret = 0;

	ret = device_create_file(vps->dev, &dev_attr_stm_ts);
	if (ret)
		vps_err("Failed to create sysfs file for vps_stm_ts,ret:%d\n", ret);

	return ret;

}

static struct vps_stm vps_stm_data = {
	.data = {
		.nr_chans = 1,
		.name = "Exynos-VPS",
		.link = vps_stm_link,
		.unlink = vps_stm_unlink,
	},
	.vps = NULL,
	.enabled = ATOMIC_INIT(VPS_STM_DISABLED),
	.probed = ATOMIC_INIT(0),
};

static int vps_stm_probe(struct vps_dev *vps)
{
	int ret = 0;

	vps_dbg("TOP\n");

	vps_stm_data.vps = vps;
	ret = stm_source_register_device(NULL, &vps_stm_data.data);
	if (ret) {
		vps_err("error:Failed(%d) in stm_source_register_device()\n", ret);
		goto out;
	}

	ret = register_stm_sysfs(vps);
	if (ret) {
		vps_err("error:Failed(%d) in register_stm_sysfs()\n", ret);
		goto err_register_stm_sysfs;
	}

	ret = register_stm_ts_sysfs(vps);
	if (ret) {
		vps_err("error:Failed(%d) in register_stm_ts_sysfs()\n", ret);
		goto err_register_stm_sysfs;
	}

	atomic_set(&vps_stm_data.probed, 1);
	vps_info("VPS STM probed successfully\n");

	return ret;

err_register_stm_sysfs:
	stm_source_unregister_device(&vps_stm_data.data);
out:
	return ret;
}

static int vps_stm_release(struct vps_dev *vps)
{
	int ret = 0;

	if (!atomic_read(&vps_stm_data.probed))
		return ret;

	stm_source_unregister_device(&vps_stm_data.data);

	atomic_set(&vps_stm_data.probed, 0);

	return ret;
}

static struct vps_stm_ops stm_ops = {
	.stm_probe = vps_stm_probe,
	.stm_enable_capture = vps_stm_enable_capture,
	.stm_disable_capture = vps_stm_disable_capture,
	.stm_release = vps_stm_release,
};

struct vps_stm_ops *vps_stm_get_ops(void)
{
	return &stm_ops;
}

MODULE_AUTHOR("S.LSI VPS SDK");
MODULE_DESCRIPTION("STM for measuring performace VPS");
MODULE_LICENSE("GPL");


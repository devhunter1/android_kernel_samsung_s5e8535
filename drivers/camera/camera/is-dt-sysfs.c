// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2026 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/sched.h>
#include <linux/string.h>
#include <exynos-is.h>
#include "pablo-mem.h"
#include "is-dt-sysfs.h"

#define SYSFS_BUFFER_MARGIN 128

struct sensor_sysfs {
	struct kobject kobj;
	struct exynos_platform_is_module *pdata;
};

static void sensor_sysfs_release(struct kobject *kobj)
{
	struct sensor_sysfs *sensor = container_of(kobj, struct sensor_sysfs, kobj);

	pablo_free(sensor);
}

static ssize_t name_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	struct sensor_sysfs *sensor = container_of(kobj, struct sensor_sysfs, kobj);

	return scnprintf(buf, PAGE_SIZE, "%s\n", sensor->pdata->sensor_name);
}
static struct kobj_attribute name_attr = __ATTR_RO(name);

static ssize_t mode_count_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	struct sensor_sysfs *sensor = container_of(kobj, struct sensor_sysfs, kobj);

	return scnprintf(buf, PAGE_SIZE, "%d\n", sensor->pdata->cfgs);
}
static struct kobj_attribute mode_count_attr = __ATTR_RO(mode_count);

static ssize_t modes_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	ssize_t len = 0;
	size_t buf_size = PAGE_SIZE;
	u32 mode_idx, bit;
	struct is_sensor_cfg *cfg;
	struct sensor_sysfs *sensor = container_of(kobj, struct sensor_sysfs, kobj);
	struct exynos_platform_is_module *pdata = sensor->pdata;
	char size_info[32];

	len += scnprintf(buf + len, buf_size - len, "%-23s %14s %3s %7s %7s %13s\n", "MODE_NAME",
			 "WIDTH x HEIGHT", "FPS", "RAW_BIT", "EX_MODE", "EX_MODE_EXTRA");
	for (mode_idx = 0; mode_idx < pdata->cfgs; mode_idx++) {
		/* Stop printing if buf is clsoe to being full. */
		if (len >= buf_size - SYSFS_BUFFER_MARGIN) {
			len += scnprintf(buf + len, buf_size - len, "truncated\n");
			break;
		}

		cfg = &pdata->cfg[mode_idx];
		scnprintf(size_info, sizeof(size_info), "%ux%u", cfg->width, cfg->height);
		bit = (cfg->input[CSI_VIRTUAL_CH_0].hwformat == HW_FORMAT_RAW10) ? 10 : 12;
		len += scnprintf(buf + len, buf_size - len, "%-23s %14s %3d %7d %7d %13d\n",
				 cfg->mode_name, size_info, cfg->framerate, bit, cfg->ex_mode,
				 cfg->ex_mode_extra);
	}
	return len;
}
static struct kobj_attribute modes_attr = __ATTR_RO(modes);

static struct attribute *sensor_sysfs_attrs[] = {
	&name_attr.attr,
	&mode_count_attr.attr,
	&modes_attr.attr,
	NULL,
};

static const struct attribute_group sensor_sysfs_group = {
	.attrs = sensor_sysfs_attrs,
};

static const struct attribute_group *sensor_sysfs_groups[] = {
	&sensor_sysfs_group,
	NULL,
};

static const struct kobj_type sensor_sysfs_ktype = {
	.release = sensor_sysfs_release,
	.sysfs_ops = &kobj_sysfs_ops,
	.default_groups = sensor_sysfs_groups,
};

int sensor_sysfs_create(struct exynos_platform_is_module *pdata)
{
	struct sensor_sysfs *s;
	int ret;

	s = pablo_zalloc(sizeof(*s), GFP_KERNEL);
	if (!s)
		return -ENOMEM;

	s->pdata = pdata;
	kobject_init(&s->kobj, &sensor_sysfs_ktype);
	ret = kobject_add(&s->kobj, &THIS_MODULE->mkobj.kobj, "%s", s->pdata->sensor_name);
	if (ret) {
		kobject_put(&s->kobj);
		return ret;
	}

	return 0;
}

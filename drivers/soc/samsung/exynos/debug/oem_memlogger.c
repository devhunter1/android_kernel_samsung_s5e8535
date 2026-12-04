/*
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 */

#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/sysfs.h>
#include <linux/kobject.h>
#include <linux/string.h>
#include <linux/slab.h>
#include <linux/of.h>

#include <soc/samsung/exynos/memlogger.h>

#define DRIVER_NAME "oem_memlog"
#define DEFAULT_LOG_BUFFER_SIZE (80 * 1024)

struct memlog *oem_memlog_desc;

struct oem_memlog_data {
	struct kobject *kobj;
	struct memlog_obj *log;
	size_t log_size;
	size_t log_buffer_size;
	char log_name[32];
	struct bin_attribute *bin_attr;
};

static ssize_t log_input_read(struct file *filp, struct kobject *kobj,
				  struct bin_attribute *attr, char *buf,
				  loff_t offset, size_t count)
{
	struct oem_memlog_data *data = attr->private;

	if (offset >= data->log_size)
		return 0;

	if (offset + count > data->log_size)
		count = data->log_size - offset;

	memcpy(buf, (char *)data->log->vaddr + offset, count);
	return count;
}

static ssize_t log_input_write(struct file *filp, struct kobject *kobj,
				   struct bin_attribute *attr,
				   char *buf, loff_t offset, size_t count)
{
	struct oem_memlog_data *data = attr->private;

	if (offset >= data->log_buffer_size)
		return -EINVAL;

	if (offset + count > data->log_buffer_size)
		count = data->log_buffer_size - offset;

	memlog_set_curr_ptr(data->log, offset);
	memlog_write(data->log, MEMLOG_LEVEL_CAUTION, (void *)buf, count);

	if (data->log_size < (offset + count))
		data->log_size = offset + count;

	pr_info("%s: Received log data (size: %zu)", DRIVER_NAME, data->log_size);
	return count;
}

static int oem_memlog_probe(struct platform_device *pdev)
{
	int ret;
	struct oem_memlog_data *data;
	const char *log_name;
	struct bin_attribute *bin_attr;
	u32 size = DEFAULT_LOG_BUFFER_SIZE;

	pr_info("%s: Probe called\n", DRIVER_NAME);

	if (!oem_memlog_desc) {
		if (memlog_register("OEM", &pdev->dev, &oem_memlog_desc))
			return -ENODEV;
	}

	data = devm_kzalloc(&pdev->dev, sizeof(*data), GFP_KERNEL);
	if (!data)
		return -ENOMEM;

	if (of_property_read_u32(pdev->dev.of_node,
				"log-buffer-size", &size)) {
		pr_info("%s: Using default log buffer size: %u bytes\n",
			DRIVER_NAME, DEFAULT_LOG_BUFFER_SIZE);
	} else {
		pr_info("%s: Using DT specified log buffer size: %u bytes\n",
			DRIVER_NAME, size);
	}
	data->log_buffer_size = size;

	if (of_property_read_string(pdev->dev.of_node, "log-name", &log_name)) {
		snprintf(data->log_name, sizeof(data->log_name), "%s", "log_input");
		pr_info("%s: Using default log name: %s\n", DRIVER_NAME, data->log_name);
	} else {
		snprintf(data->log_name, sizeof(data->log_name), "%s", log_name);
		pr_info("%s: Using DT specified log name: %s\n", DRIVER_NAME, data->log_name);
	}

	data->kobj = kobject_create_and_add("oem_memlog", kernel_kobj);
	if (!data->kobj)
		return -ENOMEM;

	bin_attr = devm_kzalloc(&pdev->dev, sizeof(*bin_attr), GFP_KERNEL);
	if (!bin_attr)
		return -ENOMEM;

	sysfs_attr_init(&bin_attr->attr);
	bin_attr->attr.name = (const char *)data->log_name;
	bin_attr->attr.mode = 0664;
	bin_attr->read = log_input_read;
	bin_attr->write = log_input_write;
	bin_attr->size = data->log_buffer_size;
	bin_attr->private = data;

	data->bin_attr = bin_attr;

	data->log = memlog_alloc(oem_memlog_desc, data->log_buffer_size,
				 NULL, (const char *)data->log_name, 0);
	if (!data->log)
		return -ENODEV;

	ret = sysfs_create_bin_file(data->kobj, data->bin_attr);

	if (ret) {
		memlog_free(data->log);
		kobject_put(data->kobj);
		return ret;
	}

	platform_set_drvdata(pdev, data);
	pr_info("%s: sysfs binary interface created: %s\n",
		DRIVER_NAME, data->log_name);
	return 0;
}

static void oem_memlog_remove(struct platform_device *pdev)
{
	struct oem_memlog_data *data = platform_get_drvdata(pdev);

	sysfs_remove_bin_file(data->kobj, data->bin_attr);
	kobject_put(data->kobj);
	memlog_free(data->log);
	pr_info("%s: Remove called\n", DRIVER_NAME);
}

static const struct of_device_id oem_memlog_of_match[] = {
	{ .compatible = "samsung,oem-memlog" },
	{},
};
MODULE_DEVICE_TABLE(of, oem_memlog_of_match);

static struct platform_driver oem_memlog_driver = {
	.driver = {
		.name = DRIVER_NAME,
		.of_match_table = oem_memlog_of_match,
	},
	.probe = oem_memlog_probe,
	.remove = oem_memlog_remove,
};

module_platform_driver(oem_memlog_driver);

MODULE_LICENSE("GPL v2");
MODULE_AUTHOR("Donghyeok Choe <d7271.choe@samsung.com>");
MODULE_DESCRIPTION("OEM Memlog Platform Driver");


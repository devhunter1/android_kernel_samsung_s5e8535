// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Exynos Booting Time support
 */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/device.h>
#include <linux/of_reserved_mem.h>
#include <linux/timekeeping.h>
#include <linux/io.h>
#include <exynos_boottime.h>
#include <linux/mm.h>

static struct boottime_data bdata;

static int exynos_boottime_init_bdata(struct device *dev)
{
	struct device_node *np;
	struct reserved_mem *rmem;
	void __iomem *virt_base;

	np = of_parse_phandle(dev->of_node, "memory-region", 0);
	if (!np) {
		dev_err(dev, "there is no memory-region node\n");
		return -ENOMEM;
	}

	rmem = of_reserved_mem_lookup(np);
	if (!rmem) {
		dev_err(dev, "no such reserved mem of node name %s\n",
				dev->of_node->name);
		return -ENOMEM;
	}

	virt_base = phys_to_virt(rmem->base);

	bdata.magic = ((struct boottime_data *)virt_base)->magic;

	if (bdata.magic != BOOTTIME_MAGIC) {
		dev_err(dev, "Bootloader did not support boottime.\n");
		return -EINVAL;
	}

	bdata.bl_sec = ((struct boottime_data *)virt_base)->bl_sec;
	bdata.bl_usec = ((struct boottime_data *)virt_base)->bl_usec;
	bdata.boot_complete_sec = 0;
	bdata.boot_complete_usec = 0;

	dev_info(dev, "Bootloader execution finished at [%5llu.%06llu]", bdata.bl_sec, bdata.bl_usec);

	free_reserved_page(phys_to_page(rmem->base));

	return 0;
}

static void exynos_boottime_cal_boottime(void)
{
	struct timespec64 ts;

	ktime_get_ts64(&ts);

	timespec64_add_ns(&ts, bdata.bl_usec * 1000ULL);
	bdata.boot_complete_usec = ts.tv_nsec / 1000UL;
	bdata.boot_complete_sec = ts.tv_sec + bdata.bl_sec;

	return;
}
static ssize_t cal_boottime_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t size)
{
	if (sysfs_streq(buf, "1")) {
		exynos_boottime_cal_boottime();
		return size;
	}

	return -EINVAL;
}

static ssize_t cal_boottime_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%5llu.%06llu\n",
		bdata.boot_complete_sec, bdata.boot_complete_usec);
}

static DEVICE_ATTR_RW(cal_boottime);

static int exynos_boottime_probe(struct platform_device *pdev)
{
	int ret = 0;
	struct device *dev = &pdev->dev;

	ret = exynos_boottime_init_bdata(dev);

	if (ret) {
		dev_err(dev, "Failed to initialize bootloader data\n");
		return ret;
	}

	ret = device_create_file(dev, &dev_attr_cal_boottime);

	if (ret) {
		dev_err(dev, "Failed to create cal_boottime sysfs\n");
		return ret;
	}

	return ret;
}

static void exynos_boottime_remove(struct platform_device *pdev)
{
	device_remove_file(&pdev->dev, &dev_attr_cal_boottime);
}

static const struct of_device_id boottime_dt_match[] = {
	{
		.compatible = "samsung,exynos-boottime-v1",
		.data = NULL,
	},
	{},
};
MODULE_DEVICE_TABLE(of, boottime_dt_match);

static struct platform_driver exynos_boottime_v1_driver = {
	.probe = exynos_boottime_probe,
	.remove = exynos_boottime_remove,
	.driver = {
		.name = "exynos-boottime-v1",
		.of_match_table = boottime_dt_match,
	},
};
module_platform_driver(exynos_boottime_v1_driver);

MODULE_DESCRIPTION("Samsung Exynos Boot Time V1 DRIVER");
MODULE_AUTHOR("Jaehyoung Choi <jkkkkk.choi@samsung.com>");
MODULE_LICENSE("GPL v2");
MODULE_ALIAS("platform:exynos-boottime");

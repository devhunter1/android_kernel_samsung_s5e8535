// SPDX-License-Identifier: GPL-2.0-only
/**
 * exynos-irq-gic-v3-its.c - Exynos vendor module driver for GICv3 ITS
 *
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
*/

#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/irqchip/arm-gic-v3.h>
#include <soc/samsung/exynos-s2i.h>


static int exynos_its_save_disable(void) {
	pr_info("%s start\n", __func__);
	its_save_disable();
	pr_info("%s end\n", __func__);
	return 0;
}

static void exynos_its_restore_enable(void) {
	pr_info("%s start\n", __func__);
	its_restore_enable();
	pr_info("%s end\n", __func__);
}

static struct exynos_s2i_ops gic_v3_its_s2i_ops = {
	.suspend	= exynos_its_save_disable,
	.resume		= exynos_its_restore_enable,
};

static int gic_v3_its_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;

	dev_info(dev, "Exynos gic-v3-its probe\n");

	register_exynos_s2i_ops(&gic_v3_its_s2i_ops);

	return 0;
}

static const struct of_device_id gic_v3_its_match_table[] = {
	{ .compatible = "arm,exynos-gic-v3-its" },
	{ },
};
MODULE_DEVICE_TABLE(of, gic_v3_its_match_table);

static struct platform_driver gic_v3_its_driver = {
	.probe		= gic_v3_its_probe,
	.driver		= {
		.name	= "exynos-gic-v3-its",
		.of_match_table = gic_v3_its_match_table,
	},
};

static int __init gic_v3_its_init(void)
{
	return platform_driver_register(&gic_v3_its_driver);
}
module_init(gic_v3_its_init);

MODULE_DESCRIPTION("Vendor driver for GIC v3 ITS");
MODULE_AUTHOR("Youngmin Nam <youngmin.nam@samsung.com>");
MODULE_LICENSE("GPL v2");

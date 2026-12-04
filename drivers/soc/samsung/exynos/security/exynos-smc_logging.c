/*
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *	      http://www.samsung.com/
 *
 * EXYNOS - Security Dump Manager support
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <soc/samsung/exynos-smc.h>
#include <soc/samsung/exynos/debug-snapshot.h>
#include <linux/device.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/platform_device.h>
#include <linux/panic_notifier.h>
#include <linux/of.h>
#include <linux/of_reserved_mem.h>
#include <linux/printk.h>

#define LOG_SMC_NAME		"log_smc_log"

static int exynos_smc_logging_probe(struct platform_device *pdev)
{
	struct reserved_mem *rmem;
	struct device_node *rmem_np;

	unsigned long phys_addr;
	unsigned long size;

	int err;

	pr_info("SMC_LOGGING: probe()+++ \n");

	rmem_np = of_parse_phandle(pdev->dev.of_node, "memory-region", 0);
	rmem = of_reserved_mem_lookup(rmem_np);
	if (!rmem) {
		dev_err(&pdev->dev, "failed to acquire memory region\n");
		return 0;
	}

	phys_addr = rmem->base;
	size = rmem->size;

	/* Send message buffer information to EL3 Monitor */
	pr_info("SMC arguments(%#x, %#lx, %#lx)\n",
		SMC_CMD_SMC_LOGGING_MEM, phys_addr, size);

	err = exynos_smc(SMC_CMD_SMC_LOGGING_MEM, phys_addr, size, 0x0);
	if (err) {
		dev_err(&pdev->dev,
			"[ERROR] Unknown error value [err = %#x]\n", err);
	}

	err = dbg_snapshot_add_bl_item_info(LOG_SMC_NAME, phys_addr, size);
	if (err) {
		dev_err(&pdev->dev, "[ERROR] registering SMC LOGGING info "
					"to LK is failed 0x%x\n", err);
		return err;
	}

	dev_info(&pdev->dev, "Exynos Secure Log driver probe done!\n");

	return 0;
}

static const struct of_device_id exynos_smc_logging_of_match_table[] = {
	{ .compatible = "samsung,exynos-smc_logging", },
	{ },
};
MODULE_DEVICE_TABLE(of, exynos_smc_logging_of_match_table);

static struct platform_driver exynos_smc_logging_driver = {
	.probe = exynos_smc_logging_probe,
	.driver = {
		.name = "exynos-smc_logging",
		.owner = THIS_MODULE,
		.of_match_table = of_match_ptr(exynos_smc_logging_of_match_table),
	}
};

static int __init exynos_smc_logging_init(void)
{
	pr_info("SMC_LOGGING: SMC logging driver init success.\n");

	return platform_driver_register(&exynos_smc_logging_driver);
}

static void __exit exynos_smc_logging_exit(void)
{
	platform_driver_unregister(&exynos_smc_logging_driver);
}

module_init(exynos_smc_logging_init);
module_exit(exynos_smc_logging_exit);

MODULE_DESCRIPTION("Exynos SMC logging driver");
MODULE_LICENSE("GPL");

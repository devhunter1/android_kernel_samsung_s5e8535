/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/module.h>
#include <linux/of_platform.h>
#include <linux/slab.h>
#include <linux/platform_device.h>

#include "pablo-init.h"
#include "pablo-smc.h"
#include "exynos-is-sensor.h"

static struct pablo_init_persistent pip;

struct pablo_init_persistent *get_pip(void)
{
	return &pip;
}
KUNIT_EXPORT_SYMBOL(get_pip);

struct pablo_memlog *get_pablo_init_memlog(void)
{
	return &pip.pablo_init_memlog;
}
EXPORT_SYMBOL_GPL(get_pablo_init_memlog);

struct list_head *get_pablo_retention_regulator_list(void)
{
	return &pip.pablo_retention_regulator_list;
}
EXPORT_SYMBOL_GPL(get_pablo_retention_regulator_list);

void set_pablo_module_unloaded(void)
{
	pip.pablo_modules_unloaded = true;
}
EXPORT_SYMBOL_GPL(set_pablo_module_unloaded);

bool get_pablo_module_unloaded(void)
{
	return pip.pablo_modules_unloaded;
}
EXPORT_SYMBOL_GPL(get_pablo_module_unloaded);

static void pablo_init_parse_dt(struct device *dev)
{
	int ret;
	u32 mem_info[2];
	struct device_node *np;

	np = dev->of_node;
	ret = of_property_read_u32_array(np, "secure_mem_info", mem_info, 2);
	if (ret) {
		pip.secure_mem_info[0] = 0;
		pip.secure_mem_info[1] = 0;
	} else {
		pip.secure_mem_info[0] = mem_info[0];
		pip.secure_mem_info[1] = mem_info[1];
	}
	probe_info("ret(%d) secure_mem_info(%#08lx, %#08lx)", ret,
		pip.secure_mem_info[0], pip.secure_mem_info[1]);

	ret = of_property_read_u32_array(np, "non_secure_mem_info", mem_info, 2);
	if (ret) {
		pip.non_secure_mem_info[0] = 0;
		pip.non_secure_mem_info[1] = 0;
	} else {
		pip.non_secure_mem_info[0] = mem_info[0];
		pip.non_secure_mem_info[1] = mem_info[1];
	}
	probe_info("ret(%d) non_secure_mem_info(%#08lx, %#08lx)", ret,
		pip.non_secure_mem_info[0], pip.non_secure_mem_info[1]);
}

static int pablo_init_set_securecam_env(void)
{
	int ret = 0;
	ulong mem_info_addr, mem_info_size;

	if (IS_ENABLED(SECURE_CAMERA_IRIS) || IS_ENABLED(SECURE_CAMERA_FACE)) {
		struct pablo_smc_ops *psmc_ops = pablo_get_smc_ops();

		probe_info("%s: call SMC_SECCAM_SETENV, SECURE_CAMERA_CH(%#x), SECURE_CAMERA_HEAP_ID(%d)\n",
			__func__, SECURE_CAMERA_CH, SECURE_CAMERA_HEAP_ID);

		if (IS_ENABLED(SECURE_CAMERA_FACE_SEQ_CHK))
			ret = 0;
		else
			ret = CALL_PSMC_OPS(psmc_ops, call,
					SMC_SECCAM_SETENV, SECURE_CAMERA_CH, SECURE_CAMERA_HEAP_ID, 0);

		if (ret) {
			probe_err("[SMC] SMC_SECCAM_SETENV fail(%d)\n", ret);
			return ret;
		}

		mem_info_addr = pip.secure_mem_info[0]
			? pip.secure_mem_info[0] : SECURE_CAMERA_MEM_ADDR;
		mem_info_size = pip.secure_mem_info[1]
			? pip.secure_mem_info[1] : SECURE_CAMERA_MEM_SIZE;

		probe_info("%s: call SMC_SECCAM_INIT, mem_info(%#08lx, %#08lx)\n",
				__func__, mem_info_addr, mem_info_size);

		if (IS_ENABLED(SECURE_CAMERA_FACE_SEQ_CHK))
			ret = 0;
		else
			ret = CALL_PSMC_OPS(psmc_ops, call,
					SMC_SECCAM_INIT, mem_info_addr, mem_info_size, 0);

		if (ret) {
			probe_err("[SMC] SMC_SECCAM_INIT fail(%d)\n", ret);
			return ret;
		}
		mem_info_addr = pip.non_secure_mem_info[0]
			? pip.non_secure_mem_info[0] : NON_SECURE_CAMERA_MEM_ADDR;
		mem_info_size = pip.non_secure_mem_info[1]
			? pip.non_secure_mem_info[1] : NON_SECURE_CAMERA_MEM_SIZE;

		probe_info("%s: call SMC_SECCAM_INIT_NSBUF, mem_info(%#08lx, %#08lx)\n",
				__func__, mem_info_addr, mem_info_size);

		if (IS_ENABLED(SECURE_CAMERA_FACE_SEQ_CHK))
			ret = 0;
		else
			ret = CALL_PSMC_OPS(psmc_ops, call,
					SMC_SECCAM_INIT_NSBUF, mem_info_addr, mem_info_size, 0);

		if (ret) {
			probe_err("[SMC] SMC_SECCAM_INIT_NSBUF fail(%d)\n", ret);
			return ret;
		}
	}

	return ret;
}

static const struct of_device_id pablo_init_of_table[] = {
	{
		.name = "pablo-init",
		.compatible = "samsung,pablo-init",
	},
	{},
};
MODULE_DEVICE_TABLE(of, pablo_init_of_table);

static int __init pablo_init_probe(struct platform_device *pdev)
{
	int ret;
	struct device *dev = &pdev->dev;

	printk("%s:start\n", __func__);

	pablo_init_parse_dt(dev);
	ret = pablo_init_set_securecam_env();
	if (ret) {
		probe_err("securecam env set is failed");
		return ret;
	}
#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
	if (memlog_register("IS", dev, &pip.pablo_init_memlog.desc))
		probe_err("failed to memlog_register for CAM");
#endif

	INIT_LIST_HEAD(&pip.pablo_retention_regulator_list);

	return 0;
}

static struct platform_driver pablo_init_driver = {
	.driver = {
		.name = "pablo-init",
		.owner = THIS_MODULE,
		.of_match_table = pablo_init_of_table,
	}
};

#ifdef MODULE
builtin_platform_driver_probe(pablo_init_driver, pablo_init_probe);
#else
static int __init pablo_init_initalize(void)
{
	int ret;

	ret = platform_driver_probe(&pablo_init_driver, pablo_init_probe);
	if (ret)
		pr_err("%s: platform_driver_probe is failed(%d)", __func__, ret);

	return ret;
}
device_initcall_sync(pablo_init_initalize);
#endif

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
static struct pkt_init_ops pablo_kunit_pablo_init_test = {
	.pablo_init_parse_dt = pablo_init_parse_dt,
};

struct pkt_init_ops *pablo_kunit_get_pablo_init_test(void)
{
	return &pablo_kunit_pablo_init_test;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_pablo_init_test);
#endif

MODULE_DESCRIPTION("Samsung EXYNOS SoC Pablo Init driver");
MODULE_ALIAS("platform:samsung-pablo-init");
MODULE_LICENSE("GPL v2");

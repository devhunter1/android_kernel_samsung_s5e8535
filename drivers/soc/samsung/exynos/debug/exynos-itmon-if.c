/*
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * IPs Traffic Monitor(ITMON) Interface Driver for Samsung Exynos SOC
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/kernel.h>
#include <linux/device.h>
#include <linux/module.h>
#include <linux/of_device.h>
#include <soc/samsung/exynos/exynos-itmon.h>
#include <exynos-itmon-if-local.h>
#include <kunit/visibility.h>

static ATOMIC_NOTIFIER_HEAD(itmon_notifier_list);
static struct itmon_interface_ops itmon_if_ops;

struct itmon_history *p_itmon_history;
EXPORT_SYMBOL_GPL(p_itmon_history);

void register_itmon_if_ops(struct itmon_interface_ops *ops)
{
	itmon_if_ops.enable = ops->enable;
	itmon_if_ops.enable_by_name = ops->enable_by_name;
	itmon_if_ops.pd_sync = ops->pd_sync;

	pr_info("%s: registered\n", __func__);
}
EXPORT_SYMBOL_GPL(register_itmon_if_ops);

void itmon_en(bool en)
{
	if (!itmon_if_ops.enable) {
		pr_warn("%s: not registered\n", __func__);
		return;
	}
	return itmon_if_ops.enable(en);
}
EXPORT_SYMBOL_GPL(itmon_en);

int itmon_en_by_name(const char *name, bool en)
{
	if (!itmon_if_ops.enable_by_name) {
		pr_warn("%s: not registered\n", __func__);
		return -ENODEV;
	}
	return itmon_if_ops.enable_by_name(name, en);
}
EXPORT_SYMBOL_GPL(itmon_en_by_name);

void itmon_pd_sync(const char *pd_name, bool en)
{
	if (!itmon_if_ops.pd_sync) {
		pr_warn("%s: not registered\n", __func__);
		return;
	}
	return itmon_if_ops.pd_sync(pd_name, en);
}
EXPORT_SYMBOL_GPL(itmon_pd_sync);

void itmon_print_history(void)
{
	int idx;

	pr_info("Too many ITMONs\n");
	if (p_itmon_history) {
		for (idx = p_itmon_history->idx; idx < p_itmon_history->nr_entry; idx++) {
			if (strlen(p_itmon_history->data[idx]) == 0)
				break;
			pr_info("%s/", p_itmon_history->data[idx]);
		}
		for (idx = 0; idx < p_itmon_history->idx; idx++) {
			if (strlen(p_itmon_history->data[idx]) == 0)
				break;
			pr_info("%s/", p_itmon_history->data[idx]);
		}
	}
}
EXPORT_SYMBOL_GPL(itmon_print_history);

int itmon_notifier_call_chain(struct itmon_notifier *info)
{
	return atomic_notifier_call_chain(&itmon_notifier_list, 0, info);
}
EXPORT_SYMBOL_GPL(itmon_notifier_call_chain);

void itmon_notifier_chain_register(struct notifier_block *block)
{
	atomic_notifier_chain_register(&itmon_notifier_list, block);
}
EXPORT_SYMBOL_GPL(itmon_notifier_chain_register);

void itmon_notifier_chain_unregister(struct notifier_block *block)
{
	atomic_notifier_chain_unregister(&itmon_notifier_list, block);
}
EXPORT_SYMBOL_GPL(itmon_notifier_chain_unregister);

VISIBLE_IF_KUNIT int itmon_if_probe(struct platform_device *pdev)
{
	return 0;
}
EXPORT_SYMBOL_IF_KUNIT(itmon_if_probe);

static const struct of_device_id itmon_if_dt_match[] = {
	{ .compatible = "samsung,exynos-itmon-if" },
	{},
};
MODULE_DEVICE_TABLE(of, itmon_if_dt_match);

static struct platform_driver exynos_itmon_if_driver = {
	.probe = itmon_if_probe,
	.driver = {
		.name = "exynos-itmon-if",
		.of_match_table = of_match_ptr(itmon_if_dt_match),
	},
};
module_platform_driver(exynos_itmon_if_driver);

MODULE_DESCRIPTION("Samsung Exynos ITMON Interface DRIVER");
MODULE_LICENSE("GPL v2");
MODULE_ALIAS("platform:exynos-itmon");

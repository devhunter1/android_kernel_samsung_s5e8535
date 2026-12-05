// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * gpio and clock configurations
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/gpio.h>
#include <linux/clk.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/regulator/consumer.h>
#include <linux/delay.h>
#include <linux/clk-provider.h>
#include <linux/clkdev.h>
#ifdef CONFIG_OF
#include <linux/of_gpio.h>
#endif

#include <exynos-is.h>
#include <exynos-is-sensor.h>
#include <exynos-is-module.h>
#include "is-common-config.h"

#define MAX_CSIS_LINK_COUNT 4

static int exynos8365_is_csi_gate(struct device *dev, u32 instance, bool mask)
{
	int ret = 0;
	char *clk_name;

	pr_debug("%s(instance : %d / mask : %d)\n", __func__, instance, mask);

	if (instance >= MAX_CSIS_LINK_COUNT) {
		pr_err("(%s) instance is invalid(%d)\n", __func__, instance);
		return -EINVAL;
	}

	clk_name = __getname();
	if (unlikely(!clk_name))
		return -ENOMEM;

	snprintf(clk_name, NAME_MAX, "GATE_MIPI_DCPHY_LINK_WRAP_QCH_CSIS%u", instance);

	if (mask)
		ret = is_disable(dev, clk_name);
	else
		ret = is_enable(dev, clk_name);

	__putname(clk_name);

	return ret;
}

int exynos8365_is_sensor_iclk_cfg(struct device *dev,
	u32 scenario,
	u32 channel)
{
	u32 i;
	char *clk_name;

	clk_name = __getname();
	if (unlikely(!clk_name))
		return -ENOMEM;

	for (i = 0; i < MAX_CSIS_LINK_COUNT; i++) {
		snprintf(clk_name, NAME_MAX, "GATE_MIPI_DCPHY_LINK_WRAP_QCH_CSIS%u", i);
		is_enable(dev, clk_name);
	}

	__putname(clk_name);

	is_enable(dev, "MOUT_CLKCMU_IS_NOC_USER");

	return  0;
}

int exynos8365_is_sensor_iclk_on(struct device *dev,
	u32 scenario,
	u32 channel)
{
	u32 i;

	for (i = 0; i < MAX_CSIS_LINK_COUNT; i++)
		exynos8365_is_csi_gate(dev, i, true);

	if (channel >= MAX_CSIS_LINK_COUNT) {
		pr_err("channel is invalid(%d)\n", channel);
		return -EINVAL;
	}

	exynos8365_is_csi_gate(dev, channel, false);

	return 0;
}

int exynos8365_is_sensor_iclk_off(struct device *dev,
	u32 scenario,
	u32 channel)
{
	exynos8365_is_csi_gate(dev, channel, true);

	is_disable(dev, "MOUT_CLKCMU_IS_NOC_USER");

	return 0;
}

int exynos8365_is_sensor_mclk_on(struct device *dev,
	u32 scenario,
	u32 channel,
	u32 freq)
{
	char clk_name[30];

	pr_debug("%s(scenario : %d / ch : %d / freq: %d)\n", __func__, scenario, channel, freq);

	snprintf(clk_name, sizeof(clk_name), "DOUT_DIV_CLKCMU_CIS_CLK%d", channel);
	is_enable(dev, clk_name);
	is_set_rate(dev, clk_name, freq * 1000); /* freq unit: khz */

	snprintf(clk_name, sizeof(clk_name), "GATE_DFTMUX_CMU_QCH_CIS_CLK%d", channel);
	is_enable(dev, clk_name);

	return 0;
}

int exynos8365_is_sensor_mclk_off(struct device *dev,
		u32 scenario,
		u32 channel)
{
	char clk_name[30];

	pr_debug("%s(scenario : %d / ch : %d)\n", __func__, scenario, channel);

	snprintf(clk_name, sizeof(clk_name), "GATE_DFTMUX_CMU_QCH_CIS_CLK%d", channel);
	is_disable(dev, clk_name);

	snprintf(clk_name, sizeof(clk_name), "DOUT_DIV_CLKCMU_CIS_CLK%d", channel);
	is_disable(dev, clk_name);

	return 0;
}

int exynos_is_sensor_iclk_cfg(struct device *dev,
	u32 scenario,
	u32 channel)
{
	exynos8365_is_sensor_iclk_cfg(dev, scenario, channel);
	return 0;
}

int exynos_is_sensor_iclk_on(struct device *dev,
	u32 scenario,
	u32 channel)
{
	exynos8365_is_sensor_iclk_on(dev, scenario, channel);
	return 0;
}

int exynos_is_sensor_iclk_off(struct device *dev,
	u32 scenario,
	u32 channel)
{
	exynos8365_is_sensor_iclk_off(dev, scenario, channel);
	return 0;
}

int exynos_is_sensor_mclk_on(struct device *dev,
	u32 scenario,
	u32 channel,
	u32 freq)
{
	exynos8365_is_sensor_mclk_on(dev, scenario, channel, freq);
	return 0;
}

int exynos_is_sensor_mclk_off(struct device *dev,
	u32 scenario,
	u32 channel)
{
	exynos8365_is_sensor_mclk_off(dev, scenario, channel);
	return 0;
}

int is_sensor_mclk_force_off(struct device *dev, u32 channel)
{
	return 0;
}

void is_sensor_get_clk_ops(struct exynos_platform_is_sensor *pdata)
{
	pdata->iclk_cfg = exynos_is_sensor_iclk_cfg;
	pdata->iclk_on = exynos_is_sensor_iclk_on;
	pdata->iclk_off = exynos_is_sensor_iclk_off;
	pdata->mclk_on = exynos_is_sensor_mclk_on;
	pdata->mclk_off = exynos_is_sensor_mclk_off;
	pdata->mclk_force_off = is_sensor_mclk_force_off;
}
KUNIT_EXPORT_SYMBOL(is_sensor_get_clk_ops);

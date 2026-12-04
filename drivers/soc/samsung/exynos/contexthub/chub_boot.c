/*
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */

#include <linux/types.h>
#include <linux/device.h>
#include <linux/platform_device.h>
#include <linux/of_irq.h>
#include <linux/interrupt.h>
#include <linux/smc.h>
#include <linux/firmware.h>
#include <linux/of_reserved_mem.h>
#include <linux/clocksource.h>
#include <linux/clk.h>
#include <soc/samsung/cal-if.h>
#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
#include <soc/samsung/exynos/exynos-s2mpu.h>
#endif
#if IS_ENABLED(CONFIG_SHUB)
#include "chub_shub.h"
#endif

#include "chub.h"
#include "main.h"
#include "mailbox_chub.h"
#include "ipc.h"
#include "log.h"
#include "debug.h"
#include "soc.h"
#include "barac.h"
#include "barac_v2.h"
#include "baaw.h"

#define EXYNOS_CHUB 2ull
#ifndef EXYNOS_SET_CONN_TZPC
#define EXYNOS_SET_CONN_TZPC (0)
#endif

static DEFINE_MUTEX(chub_power_mutex);

#define OS_BINARY_NAME	"chub.checked.bin"
const char *os_image[SENSOR_VARIATION] = {
	"chub.checked_0.bin",
	"chub.checked_1.bin",
	"chub.checked_2.bin",
	"chub.checked_3.bin",
	"chub.checked_4.bin",
	"chub.checked_5.bin",
	"chub.checked_6.bin",
	"chub.checked_7.bin",
	"chub.checked_8.bin",
	"chub.checked_9.bin",
};
static uint8_t multi_os_num;

void contexthub_set_os_num(uint8_t num)
{
	if (num > 0 && num < SENSOR_VARIATION)
		multi_os_num = num;
}

uint8_t contexthub_get_os_num(void)
{
	return multi_os_num;
}

void chub_power_lock(void)
{
	mutex_lock(&chub_power_mutex);
}
EXPORT_SYMBOL(chub_power_lock);

void chub_power_unlock(void)
{
	mutex_unlock(&chub_power_mutex);
}
EXPORT_SYMBOL(chub_power_unlock);

static ssize_t chub_poweron(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	int ret;

	ret = contexthub_poweron(dev);

	return ret < 0 ? ret : count;
}

static ssize_t chub_reset(struct device *dev,
        struct device_attribute *attr,
        const char *buf, size_t count)
{
	contexthub_hw_reset(dev, RESET_USER);

	return count;
}

static struct device_attribute attributes[] = {
	__ATTR(poweron, 0220, NULL, chub_poweron),
	__ATTR(reset, 0220, NULL, chub_reset),
};

static int contexthub_dt_mailbox_irq(struct platform_device *pdev)
{
	struct nanohub_ipc_data *ipc_data;
	struct nanohub_data *data;
	struct device_node *node;
	int ret;

	ipc_data = dev_get_drvdata(&pdev->dev);
	data = &ipc_data->data;
	node = pdev->dev.of_node;

	data->irq1 = irq_of_parse_and_map(node, 0);
	if (data->irq1 < 0)
		return -EINVAL;

	ret = devm_request_threaded_irq(&pdev->dev, data->irq1, NULL, mailbox_irq_handler,
			IRQF_ONESHOT, "nanohub-irq1", ipc_data);

	if (ret < 0)
		data->irq1 = 0;
	else
		disable_irq(data->irq1);

	data->irq2 = 0;

	return ret;
}

static irqreturn_t contexthub_wdt_irq_handler(int irq, void *data)
{
	struct nanohub_ipc_data *ipc_data = data;

	nanohub_info("%s called\n", __func__);
	disable_irq_nosync(ipc_data->irq.wdt_irq);
	atomic_or(1 << RESET_CHUB_WDT, &ipc_data->debug.reason);
	schedule_work(&ipc_data->debug.debug_work);

	return IRQ_HANDLED;
}

static int contexthub_dt_wdt_irq(struct platform_device *pdev)
{
	struct nanohub_ipc_data *ipc_data;
	struct device_node *node;
	int ret;

	ipc_data = dev_get_drvdata(&pdev->dev);
	node = pdev->dev.of_node;

	ipc_data->irq.wdt_irq = irq_of_parse_and_map(node, 1);
	if (!ipc_data->irq.wdt_irq) {
		nanohub_err("failed to parse wdt irq, ret = %d\n", ipc_data->irq.wdt_irq);
		return -EINVAL;
	}

	ret = devm_request_threaded_irq(&pdev->dev, ipc_data->irq.wdt_irq, NULL, contexthub_wdt_irq_handler,
						IRQF_ONESHOT, "nanohub-wdt-irq", ipc_data);
	if (ret) {
		nanohub_err("failed to request wdt irq, ret = %d\n", ret);
		ipc_data->irq.wdt_irq = 0;
	}

	return ret;
}

static int contexthub_parse_sram(struct platform_device *pdev)
{
	struct nanohub_ipc_data *ipc_data;
	struct resource *res;
	int ret = 0;

	ipc_data = dev_get_drvdata(&pdev->dev);

	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "sram");
	ipc_data->iomem.sram = devm_ioremap_resource(&pdev->dev, res);
	if (IS_ERR(ipc_data->iomem.sram)) {
		nanohub_err("%s fail to get sram iomem\n", __func__);
		return -EINVAL;
	}
	ipc_data->iomem.sram_phys = res->start;
	ipc_data->iomem.sram_size = resource_size(res);

	return ret;
}

static int contexthub_parse_mailbox(struct platform_device *pdev)
{
	struct nanohub_ipc_data *ipc_data;
	struct resource *res;
	int ret = 0;

	ipc_data = dev_get_drvdata(&pdev->dev);

	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "mailbox");
	ipc_data->iomem.mailbox = devm_ioremap_resource(&pdev->dev, res);

	return ret;
}

static int contexthub_parse_baaw(struct platform_device *pdev)
{
	struct nanohub_ipc_data *ipc_data;
	struct device_node *node;
	struct resource *res;
	int baaw_num, baaw_window_num[REMAPPER_MAX];
	int value_index = 0;
	int i, j, ret = 0;
	bool dram_support;
	unsigned int dram_baaw_offset;
	unsigned int baaw_dram_start_addr;
	unsigned int baaw_dram_end_addr;
	unsigned int baaw_dram_remap_addr;

	ipc_data = dev_get_drvdata(&pdev->dev);
	node = pdev->dev.of_node;

	baaw_num = of_property_count_strings(node, "baaw,names");
	if (baaw_num < 0) {
		nanohub_err("%s: parse baaw,names failed\n", __func__);
		return -ENODEV;
	}

	ret = of_property_read_u32_array(node, "baaw,sizes", baaw_window_num, baaw_num);
	if (ret < 0) {
		nanohub_err("%s: parse baaw,sizes failed\n", __func__);
		return -ENODEV;
	}
	dram_support = of_get_property(node, "dram-support", NULL);

	for (i = 0; i < baaw_num; i++) {
		ret = of_property_read_string_index(node, "baaw,names", i, &ipc_data->iomem.chub_remapper[i].name);
		if (ret < 0  || strlen(ipc_data->iomem.chub_remapper[i].name) == 0) {
			nanohub_err("%s: failed to get baaw names at idx %d\n", __func__, i);
			return -ENODEV;
		}

		res = platform_get_resource_byname(pdev, IORESOURCE_MEM, ipc_data->iomem.chub_remapper[i].name);
		if (IS_ERR_OR_NULL(res)) {
			nanohub_err("%s: failed to get resource for %s\n",
				__func__, ipc_data->iomem.chub_remapper[i].name);
			return -EINVAL;
		}

		ipc_data->iomem.chub_remapper[i].addr = devm_ioremap_resource(&pdev->dev, res);
		if (IS_ERR(ipc_data->iomem.chub_remapper[i].addr)) {
			nanohub_err("%s: failed to ioremap resource for %s\n",
				__func__, ipc_data->iomem.chub_remapper[i].name);
			return PTR_ERR(ipc_data->iomem.chub_remapper[i].addr);
		}
		ipc_data->iomem.chub_remapper[i].size = baaw_window_num[i];

		for (j = 0; j < baaw_window_num[i]; j++) {
			ret |= of_property_read_u32_index(node, "baaw,values", value_index++,
					&ipc_data->iomem.chub_remapper[i].baaw[j].offset);
			ret |= of_property_read_u32_index(node, "baaw,values", value_index++,
					&ipc_data->iomem.chub_remapper[i].baaw[j].start_addr);
			ret |= of_property_read_u32_index(node, "baaw,values", value_index++,
					&ipc_data->iomem.chub_remapper[i].baaw[j].end_addr);
			ret |= of_property_read_u32_index(node, "baaw,values", value_index++,
					&ipc_data->iomem.chub_remapper[i].baaw[j].remap_addr);
			ret |= of_property_read_u32_index(node, "baaw,values", value_index++,
					&ipc_data->iomem.chub_remapper[i].baaw[j].enable);
			if (ret) {
				nanohub_err("%s: parse baaw,values failed at idx (%d, %d)\n",
					__func__, i, j);
				return -ENODEV;
			}
		}
		if (dram_support && i == REMAPPER_CHUB_INDEX) {
			/*
			 * [rmem map]                     [CHUB addr]             [AP addr (phy)]
			 *
			 * +-------------------------+ <-                         ipc_data->iomem.dram_phys
			 * | SRAM DUMP AREA          |
			 * +-------------------------+ <- baaw_dram_start_addr    baaw_dram_remap_addr
			 * | DRAM USAGE AREA of CHUB |
			 * +-------------------------+ <- baaw_dram_end_addr
			 */
			ret = of_property_read_u32(node, "dram-win-remapper-offset", &dram_baaw_offset);
			if (ret < 0) {
				nanohub_err("%s: failed to get barac offset of dram\n", __func__);
				return -ENODEV;
			}

			if (ipc_data->iomem.dram_size < ipc_data->iomem.sram_size)
				return -ENODEV;

			baaw_dram_start_addr = ipc_data->requirement.remapper_dram_start_addr;
			baaw_dram_end_addr = baaw_dram_start_addr
						+ (unsigned int) ipc_data->iomem.dram_size
						- (unsigned int) ipc_data->iomem.sram_size - 1;

			baaw_dram_remap_addr = (unsigned int) ipc_data->iomem.dram_phys
						+ (unsigned int) ipc_data->iomem.sram_size;

			ipc_data->iomem.chub_remapper[i].size++;
			ipc_data->iomem.chub_remapper[i].baaw[j].offset = dram_baaw_offset;
			ipc_data->iomem.chub_remapper[i].baaw[j].start_addr = baaw_dram_start_addr >> BAAW_ADDR_SHIFT;
			ipc_data->iomem.chub_remapper[i].baaw[j].end_addr = baaw_dram_end_addr >> BAAW_ADDR_SHIFT;
			ipc_data->iomem.chub_remapper[i].baaw[j].remap_addr = baaw_dram_remap_addr >> BAAW_ADDR_SHIFT;
			ipc_data->iomem.chub_remapper[i].baaw[j].enable = BAAW_INIT_DONE | BAAW_EN_ARW;
		}
	}

	return 0;
}

static int contexthub_parse_barac(struct platform_device *pdev)
{
	struct nanohub_ipc_data *ipc_data;
	struct device_node *node;
	struct resource *res;
	int barac_num, barac_window_num[REMAPPER_MAX];
	int value_index = 0;
	int i, j, ret = 0;
	bool dram_support;
	unsigned int dram_barac_offset;
	unsigned int barac_dram_start_addr;
	unsigned int barac_dram_end_addr;
	unsigned int barac_dram_remap_addr;

	ipc_data = dev_get_drvdata(&pdev->dev);
	node = pdev->dev.of_node;

	barac_num = of_property_count_strings(node, "barac,names");
	if (barac_num < 0) {
		nanohub_err("%s: parse barac,names failed\n", __func__);
		return -ENODEV;
	}

	ret = of_property_read_u32_array(node, "barac,sizes", barac_window_num, barac_num);
	if (ret < 0) {
		nanohub_err("%s: parse barac,sizes failed\n", __func__);
		return -ENODEV;
	}
	dram_support = of_get_property(node, "dram-support", NULL);

	for (i = 0; i < barac_num; i++) {
		ret = of_property_read_string_index(node, "barac,names", i, &ipc_data->iomem.chub_remapper[i].name);
		if (ret < 0  || strlen(ipc_data->iomem.chub_remapper[i].name) == 0) {
			nanohub_err("%s: failed to get barac names at idx %d\n", __func__, i);
			return -ENODEV;
		}

		res = platform_get_resource_byname(pdev, IORESOURCE_MEM, ipc_data->iomem.chub_remapper[i].name);
		if (IS_ERR_OR_NULL(res)) {
			nanohub_err("%s: failed to get resource for %s\n",
				__func__, ipc_data->iomem.chub_remapper[i].name);
			return -EINVAL;
		}

		ipc_data->iomem.chub_remapper[i].addr = devm_ioremap_resource(&pdev->dev, res);
		if (IS_ERR(ipc_data->iomem.chub_remapper[i].addr)) {
			nanohub_err("%s: failed to ioremap resource for %s\n",
				__func__, ipc_data->iomem.chub_remapper[i].name);
			return PTR_ERR(ipc_data->iomem.chub_remapper[i].addr);
		}
		ipc_data->iomem.chub_remapper[i].size = barac_window_num[i];

		for (j = 0; j < barac_window_num[i]; j++) {
			ret |= of_property_read_u32_index(node, "barac,values", value_index++,
					&ipc_data->iomem.chub_remapper[i].barac[j].offset);
			ret |= of_property_read_u32_index(node, "barac,values", value_index++,
					&ipc_data->iomem.chub_remapper[i].barac[j].ctrl);
			if (ipc_data->requirement.remapper == CHUB_REMAPPER_BARAC) {
				ret |= of_property_read_u32_index(node, "barac,values", value_index++,
					&ipc_data->iomem.chub_remapper[i].barac[j].base_addr);
			}
			ret |= of_property_read_u32_index(node, "barac,values", value_index++,
					&ipc_data->iomem.chub_remapper[i].barac[j].end_addr);
			ret |= of_property_read_u32_index(node, "barac,values", value_index++,
					&ipc_data->iomem.chub_remapper[i].barac[j].remap_addr);
			if (ret) {
				nanohub_err("%s: parse barac,values failed at idx (%d, %d)\n",
					__func__, i, j);
				return -ENODEV;
			}
		}
		if (dram_support && i == REMAPPER_CHUB_INDEX) {
			/*
			 * [rmem map]                     [CHUB addr]             [AP addr (phy)]
			 *
			 * +-------------------------+ <-                         ipc_data->iomem.dram_phys
			 * | SRAM DUMP AREA          |
			 * +-------------------------+ <- barac_dram_start_addr   barac_dram_remap_addr
			 * | DRAM USAGE AREA of CHUB |
			 * +-------------------------+ <- barac_dram_end_addr
			 */
			ret = of_property_read_u32(node, "dram-win-remapper-offset", &dram_barac_offset);
			if (ret < 0) {
				nanohub_err("%s: failed to get barac offset of dram\n", __func__);
				return -ENODEV;
			}

			if (ipc_data->iomem.dram_size < ipc_data->iomem.sram_size)
				return -ENODEV;

			barac_dram_start_addr = ipc_data->requirement.remapper_dram_start_addr;
			barac_dram_end_addr = barac_dram_start_addr
						+ (unsigned int) ipc_data->iomem.dram_size
						- (unsigned int) ipc_data->iomem.sram_size - 1;

			barac_dram_remap_addr = (unsigned int) ipc_data->iomem.dram_phys
						+ (unsigned int) ipc_data->iomem.sram_size;

			ipc_data->iomem.chub_remapper[i].size++;
			ipc_data->iomem.chub_remapper[i].barac[j].offset = dram_barac_offset;
			ipc_data->iomem.chub_remapper[i].barac[j].end_addr = barac_dram_end_addr >> BARAC_ADDR_SHIFT;
			ipc_data->iomem.chub_remapper[i].barac[j].remap_addr = barac_dram_remap_addr >> BARAC_ADDR_SHIFT;
			if (ipc_data->requirement.remapper == CHUB_REMAPPER_BARAC) {
				ipc_data->iomem.chub_remapper[i].barac[j].ctrl = BARAC_ARW_WIN_EN;
				ipc_data->iomem.chub_remapper[i].barac[j].base_addr = barac_dram_start_addr >> BARAC_ADDR_SHIFT;
			} else if (ipc_data->requirement.remapper == CHUB_REMAPPER_BARAC_V2) {
				ipc_data->iomem.chub_remapper[i].barac[j].ctrl = BARAC2_ARW_WIN_EN + (barac_dram_start_addr >> BARAC_ADDR_SHIFT);
			}
		}
	}

	return 0;
}

static int contexthub_parse_remapper(struct platform_device *pdev)
{
	struct nanohub_ipc_data *ipc_data;
	int ret = 0;

	ipc_data = dev_get_drvdata(&pdev->dev);

	if (ipc_data->requirement.remapper == CHUB_REMAPPER_BAAW)
		ret = contexthub_parse_baaw(pdev);
	else if (ipc_data->requirement.remapper == CHUB_REMAPPER_BARAC ||
		ipc_data->requirement.remapper == CHUB_REMAPPER_BARAC_V2)
		ret = contexthub_parse_barac(pdev);

	return ret;
}

static int contexthub_parse_dram(struct platform_device *pdev)
{
	struct nanohub_ipc_data *ipc_data;
	struct device_node *node, *np;
	struct reserved_mem *chub_rmem;

	ipc_data = dev_get_drvdata(&pdev->dev);
	node = pdev->dev.of_node;

	np = of_parse_phandle(node, "memory-region", 0);
	chub_rmem = NULL;

	if (np == NULL)
		nanohub_err("%s memory region not parsed!!\n", __func__);
	else
		chub_rmem = of_reserved_mem_lookup(np);

	if (chub_rmem == NULL) {
		nanohub_err("%s: rmem not available, kmalloc instead\n", __func__);
		ipc_data->iomem.dram = kmalloc(SZ_2M, GFP_KERNEL);
	} else {
		ipc_data->iomem.dram_phys = chub_rmem->base;
		ipc_data->iomem.dram = phys_to_virt(chub_rmem->base);
		ipc_data->iomem.dram_size = chub_rmem->size;
		nanohub_info("chub_dram info base : 0x%llX, size : 0x%llX\n", chub_rmem->base, chub_rmem->size);
	}

	return 0;
}

static int contexthub_parse_requirement(struct platform_device *pdev)
{
	struct nanohub_ipc_data *ipc_data;
	struct device_node *node;
	struct resource *res;
	const char *tmp;

	ipc_data = dev_get_drvdata(&pdev->dev);
	node = pdev->dev.of_node;

	//mct
	ipc_data->requirement.mct = of_property_read_bool(node, "use_alive_mct");
	nanohub_info("mct required %s\n", ipc_data->requirement.mct?"true":"false");

	//grp_dump
	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "dumpgpr");
	ipc_data->iomem.chub_dumpgpr = devm_ioremap_resource(&pdev->dev, res);

	//smc
	ipc_data->requirement.smc = of_get_property(node, "smc-required", NULL);

	//multi-os
	tmp = of_get_property(node, "multi-os", NULL);
	if (tmp && !strcmp(tmp, "enabled")) {
		ipc_data->requirement.multi_os = true;
		multi_os_num = 0;
	} else {
		ipc_data->requirement.multi_os = false;
	}

	//remapper
	tmp = of_get_property(node, "chub-remapper", NULL);
	if (tmp && !strcmp(tmp, "baaw")) {
		ipc_data->requirement.remapper = CHUB_REMAPPER_BAAW;
		nanohub_info("remapper BAAW\n");
	} else if (tmp && !strcmp(tmp, "barac")) {
		ipc_data->requirement.remapper = CHUB_REMAPPER_BARAC;
		nanohub_info("remapper BARAC\n");
	} else if (tmp && !strcmp(tmp, "barac_v2")) {
		ipc_data->requirement.remapper = CHUB_REMAPPER_BARAC_V2;
		nanohub_info("remapper BARAC V2\n");
	} else {
		nanohub_info("no remapper\n");
	}

	/* remapper dram start address */
	if (of_property_read_u32(node, "remapper_dram_start_addr", &ipc_data->requirement.remapper_dram_start_addr)) {
		ipc_data->requirement.remapper_dram_start_addr = 0x80000000;
	}

	/* memlogger dump */
	if (of_property_read_u32(node, "use_memlogger_dump", &ipc_data->requirement.memlogger_dump)) {
		ipc_data->requirement.memlogger_dump = 1;
	}

	return 0;
}

/* TODO: need to add error handling */
static int contexthub_parse_dt(struct platform_device *pdev)
{
	int ret;

	nanohub_info("%s\n", __func__);

	//requirements
	ret = contexthub_parse_requirement(pdev);

	// mailbox irq
	ret = contexthub_dt_mailbox_irq(pdev);

	// wdt irq
	ret = contexthub_dt_wdt_irq(pdev);
	if (ret)
		return ret;

	//sram
	ret = contexthub_parse_sram(pdev);

	//mailbox
	ret = contexthub_parse_mailbox(pdev);

	//dram
	ret = contexthub_parse_dram(pdev);

	//remapper
	ret = contexthub_parse_remapper(pdev);

	return ret;
}

static int contexthub_set_smc(struct platform_device *pdev)
{
	int ret = 0;

	if (of_get_property(pdev->dev.of_node, "smc-required", NULL)) {
		ret = exynos_smc(SMC_CMD_CONN_IF,
				(EXYNOS_CHUB << 32) | EXYNOS_SET_CONN_TZPC, 0, 0);
	}

	return ret;
}

static int contexthub_set_baaw(struct platform_device *pdev)
{
	struct nanohub_ipc_data *ipc_data;
	struct baaw_value *baaw;
	void __iomem *addr;
	int i, j, baaw_window_num;
	int ret = 0;

	ipc_data = dev_get_drvdata(&pdev->dev);

	for (i = 0; i < REMAPPER_MAX; i++) {
		baaw_window_num = ipc_data->iomem.chub_remapper[i].size;

		if (baaw_window_num == 0)
			continue;

		addr = ipc_data->iomem.chub_remapper[i].addr;

		for (j = 0; j < baaw_window_num; j++) {
			baaw = ipc_data->iomem.chub_remapper[i].baaw + j;
			__raw_writel(baaw->start_addr, addr + baaw->offset);
			__raw_writel(baaw->end_addr,   addr + baaw->offset + 0x4);
			__raw_writel(baaw->remap_addr, addr + baaw->offset + 0x8);
			__raw_writel(baaw->enable,	   addr + baaw->offset + 0xC);
		}
	}

	return ret;
}

static int contexthub_set_barac(struct platform_device *pdev)
{
	struct nanohub_ipc_data *ipc_data;
	struct barac_value *barac;
	void __iomem *addr;
	int i, j, barac_window_num;
	unsigned int offset;
	int ret = 0;

	ipc_data = dev_get_drvdata(&pdev->dev);

	for (i = 0; i < REMAPPER_MAX; i++) {
		barac_window_num = ipc_data->iomem.chub_remapper[i].size;

		if (barac_window_num == 0)
			continue;

		addr = ipc_data->iomem.chub_remapper[i].addr;

		for (j = 0; j < barac_window_num; j++) {
			barac = ipc_data->iomem.chub_remapper[i].barac + j;
			offset = barac->offset;

			if (ipc_data->requirement.remapper == CHUB_REMAPPER_BARAC) {
				__raw_writel(barac->ctrl,       addr + offset + BA_WINDOW_CTRL);
				__raw_writel(barac->base_addr,  addr + offset + BA_WINDOW_BASE_ADDR);
				__raw_writel(barac->end_addr,   addr + offset + BA_WINDOW_END_ADDR);
				__raw_writel(barac->remap_addr, addr + offset + BA_WINDOW_REMAP_ADDR);
			} else if (ipc_data->requirement.remapper == CHUB_REMAPPER_BARAC_V2) {
				__raw_writel(barac->ctrl,       addr + offset + BA2_WINDOW_CTRL);
				__raw_writel(barac->end_addr,   addr + offset + BA2_WINDOW_END_ADDR);
				__raw_writel(barac->remap_addr, addr + offset + BA2_WINDOW_REMAP_ADDR);

			}
		}
		__raw_writel(BA_CTRL_UNMAP_BLOCK_ENABLE, addr + REG_BARAC_BA_CTRL_OFFSET);
		__raw_writel(BA_IRQ_MASK_IRQ_MASK, addr + REG_BARAC_BA_IRQ_MASK_OFFSET);
		__raw_writel(BA_LOG_CTRL_AW_CAPT_MODE_FIRST |
				BA_LOG_CTRL_AW_CAPT_EN_ENABLE |
				BA_LOG_CTRL_AR_CAPT_MODE_FIRST|
				BA_LOG_CTRL_AR_CAPT_EN_ENABLE,
				addr + REG_BARAC_BA_LOG_CTRL_OFFSET);
	}

	return ret;
}

static int contexthub_set_remapper(struct platform_device *pdev)
{
	struct nanohub_ipc_data *ipc_data;
	int ret = 0;

	ipc_data = dev_get_drvdata(&pdev->dev);

	if (ipc_data->requirement.remapper == CHUB_REMAPPER_BAAW)
		ret = contexthub_set_baaw(pdev);
	else if (ipc_data->requirement.remapper == CHUB_REMAPPER_BARAC ||
		ipc_data->requirement.remapper == CHUB_REMAPPER_BARAC_V2)
		ret = contexthub_set_barac(pdev);

	return ret;
}

#define SYM_MAGIC 0x626d7973
struct symbol_info {
	u32 size;
	u32 magic;
};

static int contexthub_get_symtable(struct nanohub_ipc_data *ipc_data, void *data, size_t size)
{
	struct symbol_info *info;
	int symbol_size;

	if (!ipc_data || !data)
		return -EINVAL;

	if (ipc_data->symbol_table) {
		nanohub_info("%s: symtable alread loaded. Reloading...\n", __func__);
		kfree(ipc_data->symbol_table);
		ipc_data->symbol_table = NULL;
	}

	info = (struct symbol_info *)(data + size - sizeof(struct symbol_info));

	nanohub_info("%s: read magic 0x%x\n", __func__,  info->magic);
	if (info->magic == SYM_MAGIC) {
		symbol_size = info->size + sizeof(struct symbol_info);
		nanohub_info("%s: symbol table size %d\n", __func__, symbol_size);

		if (symbol_size < size) {
			ipc_data->symbol_table = kmalloc(info->size, GFP_KERNEL);
			if (ipc_data->symbol_table) {
				memcpy(ipc_data->symbol_table,
						data + size - symbol_size,
						info->size);
				nanohub_info("%s: Load symbol table Done!!!\n", __func__);
			}
		} else {
			nanohub_err("%s: symbol table exceed binary size!!\n", __func__);
			return -EINVAL;
		}
	} else {
		symbol_size = 0;
	}

	return symbol_size;
}

static int contexthub_blk_reset_assert(void)
{
	return cal_chub_reset_assert();
}

static int contexthub_blk_reset_release(void)
{
	return cal_chub_reset_release_config();
}

static int contexthub_blk_on(void)
{
	return cal_chub_on();
}

static int contexthub_cpu_reset_release(void)
{
	return cal_chub_reset_release();
}

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
static void contexthub_verify_firmware_bin(const struct firmware *entry, void __iomem *sram, int size)
{
	const u8 *fw_data = entry->data;
	int fw_size = min(entry->size, (size_t)size);
	bool same = true;

	nanohub_info("======== compare SRAM and F/W bianry ========\n");

	for (int i = 0; i < fw_size; i++) {
		u8 sram_val = ioread8(sram + i);
		u8 fw_val = fw_data[i];

		if (sram_val != fw_val) {
			nanohub_info("Mismatch at offset 0x%04X: SRAM=0x%02X, FW=0x%02X\n",
					i, sram_val, fw_val);
			same = false;
		}
	}

	if (!same) {
		nanohub_info("Result: Firmware and SRAM are different!!\n");
	} else {
		nanohub_info("Result: Firmware and SRAM are identical!!\n");
	}
}
#endif

static int contexthub_download_image(struct device *dev, u32 num_os)
{
	const struct firmware *entry;
	struct nanohub_ipc_data *ipc_data;
	int firmware_size, symbol_size;
	int ret;

	ipc_data = dev_get_drvdata(dev);

	memset_io(ipc_data->iomem.sram, 0, ipc_data->iomem.sram_size);

	if (ipc_data->requirement.multi_os) {
		if (num_os < SENSOR_VARIATION) {
			nanohub_info("%s: download %s\n", __func__, os_image[num_os]);
			ret = request_firmware(&entry, os_image[num_os], dev);
		} else {
			nanohub_err("%s: num_os out of bound %d\n", __func__, num_os);
			contexthub_dump_sram(ipc_data);
			ret = -EINVAL;
		}
	} else {
		nanohub_info("%s: download %s\n", __func__, OS_BINARY_NAME);
		ret = request_firmware(&entry, OS_BINARY_NAME, dev);
	}
	if (ret) {
		nanohub_err("request_firmware faild, ret=%d\n", ret);
		return ret;
	}

	symbol_size = contexthub_get_symtable(ipc_data, (void *)entry->data, entry->size);
	if (symbol_size < 0) {
		nanohub_err("symbol table verification failed\n");
		symbol_size = 0;
	}

	firmware_size = entry->size - symbol_size;
	if (firmware_size > ipc_data->iomem.sram_size) {
		nanohub_err("firmware size exceeds SRAM size\n");
		release_firmware(entry);
		return -EINVAL;
	}

	memcpy_toio(ipc_data->iomem.sram, entry->data, firmware_size);
#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
	ret = exynos_verify_subsystem_fw("CHUB", 0,
						 ipc_data->iomem.sram_phys,
						 firmware_size, ipc_data->iomem.sram_size);
	if (ret) {
		nanohub_err("Failed F/W verification, ret=%d\n", ret);
		contexthub_verify_firmware_bin(entry, ipc_data->iomem.sram, firmware_size);
	}

	ret = exynos_request_fw_stage2_ap("CHUB");
	if (ret)
		nanohub_err("%s fw stage2 fail %d\n", __func__, ret);
#endif

	release_firmware(entry);
	return ret;
}

#define DEFAULT_TIMER_RATE 25600000
#define DEFAULT_CLK_DIV 3
static void contexthub_set_boottime_offset(struct nanohub_ipc_data *ipc_data)
{
	static u64 time_gap = 0;
	u64 ap_tick, ktime_tick;
	u32 mult, shift, rate = 0;
	ktime_t ts;
	struct device_node *device_node;
	struct chub_bootargs *map;

	map = (struct chub_bootargs *)(ipc_data->iomem.sram + BOOTARGS_OFFSET);

	if (ipc_data->requirement.mct == false) {
		map->boottime = ktime_get_boottime();
		return;
	}

	if (time_gap == 0) {
		ap_tick = arch_timer_read_counter();
		ts = ktime_get_boottime();
		device_node = of_find_node_by_name(NULL, "timer");
		if (device_node)
			of_property_read_u32(device_node, "clock-frequency", &rate);
		else {
			device_node = of_find_node_by_name(NULL, "mct_alive");
			if (device_node) {
				struct clk *tick_clk;
				int div, ret;

				ret = of_property_read_u32(device_node, "div", &div);
				if (ret || !div) {
					nanohub_info("MCT: Fail to get the div value. set div to the default\n");
					div = DEFAULT_CLK_DIV;
				}
				tick_clk = of_clk_get_by_name(device_node, "fin_pll");
				if (!IS_ERR(tick_clk)) {
					rate = clk_get_rate(tick_clk);
					nanohub_info("MCT: clk_get_rate = %u div = %d\n", rate, div);
					rate = rate / div;
				} else {
					nanohub_info("MCT: Fail to get clock info\n");
				}
			}
		}

		if (!rate) {
			rate = DEFAULT_TIMER_RATE;
			nanohub_info("Fail to get clock-freq from dts. Set rate as default value (%u)\n", rate);
		}

		clocks_calc_mult_shift(&mult, &shift, rate, NSEC_PER_SEC, 3600);
		ktime_tick = (ts << shift) / mult;

		time_gap = ap_tick - ktime_tick;
	}

	map->boottime = time_gap;

	nanohub_info("Calculated time gap(tick) : %llu\n", time_gap);
}

int contexthub_boot_prepare(struct platform_device *pdev)
{
	int ret = 0;
	int i;

	/*TODO: error handling */

	//parse dt
	ret = contexthub_parse_dt(pdev);

	//blk power on
	ret = contexthub_blk_on();

	//smc call
	ret = contexthub_set_smc(pdev);

	//set remapper
	ret = contexthub_set_remapper(pdev);

	//register attribute
	for (i = 0; i < ARRAY_SIZE(attributes); i++) {
		ret = device_create_file(&pdev->dev, &attributes[i]);
	}

	return ret;
}

int contexthub_poweron(struct device *dev)
{
	struct nanohub_ipc_data *ipc_data;
	struct nanohub_data *data;
	int ret = 0;

	ipc_data = dev_get_drvdata(dev);
	data = &ipc_data->data;

	if (atomic_read(&ipc_data->atomic.chub_status) == CHUB_ST_NO_POWER) {

		//download bin
		ret = contexthub_download_image(dev, multi_os_num);
		if (ret)
			return ret;

#ifdef CONFIG_SENSOR_DRV
		ipcOpen(ipc_data);
		ipcRegisterHandle(IPC_EVT_DATA, ipc_callback, ipc_data);
		nanohub_irq1_init();
#elif IS_ENABLED(CONFIG_SHUB)
		ipcOpen(ipc_data);
		ipcRegisterHandle(IPC_EVT_DATA, contexthub_ipc_notifier_call, ipc_data);
#endif

		// log init
		log_init(ipc_data);

		//send initial data before ipc starts
		contexthub_set_boottime_offset(ipc_data);

		// chub alive wait queue init
		init_waitqueue_head(&ipc_data->chub_alive.wq);

		//chub cpu reset release
		ret = contexthub_cpu_reset_release();

		enable_irq(data->irq1);
		contexthub_alive_check(dev);

#ifdef CONFIG_SENSOR_DRV
		nanohub_ipc_comms_init(ipc_data);
		disable_irq(data->irq1);
		ret = nanohub_reset(data);
#endif
		contexthub_notifier_call(ipc_data, CHUB_FW_ST_POWERON);
		nanohub_info("%s done!\n", __func__);

		atomic_set(&ipc_data->atomic.chub_status, CHUB_ST_POWER_ON);
		wake_up_interruptible_sync(&ipc_data->chub_alive.wq);
	}

	return ret;
}

int contexthub_power_reset(struct platform_device *pdev)
{
	struct nanohub_ipc_data *ipc_data;
	struct nanohub_data *data;
	struct irq_desc *desc;
	int ret, alive;

	ipc_data = dev_get_drvdata(&pdev->dev);
	data = &ipc_data->data;

	if (!atomic_read(&ipc_data->debug.reset_ctrl)) {
		nanohub_info("reset is disabled. skip this.\n");
		return 0;
	}

	// flush latest fw log before reset
	log_notify_thread(ipc_data);

	// do not reset again when in reset
	if (!atomic_read(&ipc_data->chub_alive.flag)) {
		 return -EBUSY;
	}
	atomic_set(&ipc_data->chub_alive.flag, 0);

	ret = log_suspend(ipc_data);
	if (ret) {
		atomic_set(&ipc_data->chub_alive.flag, 1);
		return ret;
	}

#ifdef CONFIG_SENSOR_DRV
	ret = nanohub_wakeup_lock(data, LOCK_MODE_RESET);
	if (ret) {
		nanohub_err("%s: nanohub_wakeup_lock fail\n", __func__);
		atomic_set(&ipc_data->chub_alive.flag, 1);
		return ret;
	}
#else
	disable_irq(data->irq1);
#endif

	wake_lock_timeout(&ipc_data->debug.wakelock_reset, 200);
	contexthub_notifier_call(ipc_data, CHUB_FW_ST_OFF);
	ipcClose();

	//chub blk reset assert
	ret = contexthub_blk_reset_assert();
	if (ret) {
		nanohub_err("contexthub_blk_reset_assert fail\n");
		return ret;
	}

	//chub blk reset release
	ret = contexthub_blk_reset_release();
	if (ret) {
		nanohub_err("contexthub_blk_reset_release fail\n");
		return ret;
	}

	//smc call
	ret = contexthub_set_smc(pdev);

	//set remapper
	ret = contexthub_set_remapper(pdev);

	//download bin
	ret = contexthub_download_image(&pdev->dev, multi_os_num);

#ifdef CONFIG_SENSOR_DRV
	ipcOpen(ipc_data);
	ipcRegisterHandle(IPC_EVT_DATA, ipc_callback, ipc_data);
	nanohub_irq1_init();
#elif IS_ENABLED(CONFIG_SHUB)
 	ipcOpen(ipc_data);
	ipcRegisterHandle(IPC_EVT_DATA, contexthub_ipc_notifier_call, ipc_data);
#endif
	log_init(ipc_data);

	//send initial data before ipc starts
	contexthub_set_boottime_offset(ipc_data);

	//chub cpu reset release
	ret = contexthub_cpu_reset_release();

	//to ensure enable wdt irq again if disabled
	desc = irq_to_desc(ipc_data->irq.wdt_irq);
	if (desc && desc->depth > 0) {
		enable_irq(ipc_data->irq.wdt_irq);
	}

	wake_unlock(&ipc_data->debug.wakelock_reset);
	enable_irq(data->irq1);

	alive = contexthub_alive_check(&pdev->dev);
#ifdef CONFIG_SENSOR_DRV
	disable_irq(data->irq1);
	nanohub_wakeup_unlock(data);
#endif
	if (alive) {
		contexthub_notifier_call(ipc_data, CHUB_FW_ST_ON);
		return 0;
	} else {
		return -EINVAL;
	}
}

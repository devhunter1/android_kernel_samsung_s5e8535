// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * ALSA SoC - Samsung ABOX AUDSP driver
 *
 * Copyright (c) 2024 Samsung Electronics Co. Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/clk.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/delay.h>
#include <linux/firmware.h>
#include <linux/iommu.h>
#include <linux/dma-mapping.h>
#include <linux/sched/clock.h>

#include <soc/samsung/exynos-pmu-if.h>

#include "abox_audsp.h"
#include "abox_util.h"
#include "abox_memlog.h"
#include "abox_audsp_hifi5.h"
#include "abox_ipc.h"

struct audsp_data *p_audsp_data;
static struct reserved_mem *audsp_rmem;
static int __init audsp_rmem_setup(struct reserved_mem *rmem)
{
	pr_info("%s: size=%pa\n", __func__, &rmem->size);
	audsp_rmem = rmem;
	return 0;
}
RESERVEDMEM_OF_DECLARE(audsp_rmem, "exynos,audsp_rmem", audsp_rmem_setup);

static int audsp_iommu_map(struct audsp_data *data, unsigned long iova,
	phys_addr_t addr, size_t bytes)
{
	int ret = 0;

	ret = iommu_map(data->iommu_domain, iova, addr, bytes, 0, GFP_KERNEL);
	if (ret < 0)
		dev_info(data->dev, "%s(%#lx) fail: %d\n", __func__, iova, ret);

	return ret;
}

static int audsp_iommu_unmap(struct audsp_data *data, unsigned long iova,
	size_t bytes)
{
	int ret = 0;

	ret = iommu_unmap(data->iommu_domain, iova, bytes);
	if (ret < 0)
		dev_info(data->dev, "%s(%#lx) fail: %d\n", __func__, iova, ret);

	return ret;
}

void audsp_change_firmware(void)
{
	struct audsp_data *data = p_audsp_data;
	struct abox_core_firmware *fw;
	int ret;
	int fw_cnt = 0;
	size_t len;

	if (!data)
		return;

	dev_info(data->dev, "%s\n", __func__);

	len = ARRAY_SIZE(data->fw);
	for (fw = data->fw; fw_cnt < len; fw++) {
		fw_cnt++;
		if (!fw->name)
			return;

		if (fw->firmware) {
			dev_info(data->dev, "%s, release firmware: %s\n",
					__func__, fw->name);
			release_firmware(fw->firmware);
		}

		dev_info(data->dev, "%s, load firmware: %s\n",
				__func__, fw->name);
		ret = request_firmware_direct(&fw->firmware, fw->name, data->dev);
		if (ret < 0) {
			dev_err(data->dev, "%s, Failed to load firmware: %s\n",
					__func__, fw->name);
			return;
		}
	}

	dev_info(data->dev, "%s, finish\n", __func__);
}

static int audsp_download_firmware(struct audsp_data *data)
{
	struct abox_core_firmware *fw;
	int ret = 0;
	int fw_cnt = 0;
	size_t len = ARRAY_SIZE(data->fw);

	dev_info(data->dev, "%s\n", __func__);

	memset(data->dram_model_base, 0, AUDSP_MODEL_SIZE);
	memset_io(data->tcm_base, 0, AUDSP_TCM_SIZE);

	for (fw = data->fw; fw_cnt < len; fw++) {
		fw_cnt++;
		if (!fw->name)
			break;

		if (!fw->firmware) {
			ret = request_firmware_direct(&fw->firmware, fw->name, data->dev);
			if (ret < 0) {
				dev_info(data->dev, "%s isn't loaded yet\n", fw->name);
				return ret;
			}
		}

		switch (fw->area) {
		default:
			dev_err(data->dev, "%s: unknown area(%d)\n", __func__,	fw->area);
			fallthrough;
		case SRAM:
			memcpy_toio(data->tcm_base + fw->offset,
					fw->firmware->data,
					fw->firmware->size);
			break;
		case DRAM:
			memcpy(data->dram_base + fw->offset,
					fw->firmware->data,
					fw->firmware->size);
			break;
		case AUDSP_DRAM:
			memcpy(data->dram_model_base + fw->offset,
					fw->firmware->data,
					fw->firmware->size);
			break;
		}

		if (fw->code_signed) {
			phys_addr_t fw_phys_base = data->tcm_phys + fw->offset;
			size_t fw_bin_size = fw->firmware->size;
			size_t fw_mem_size = fw->firmware->size;

			dev_info(data->dev, "Loaded AUDSP Signed Firmware : %s\n", fw->name);

			ret = abox_core_verify_fw(data->dev, fw, fw_phys_base,
				fw_bin_size, fw_mem_size, "HIFI");
			if (ret < 0) {
				dev_err(data->dev, "verification fail : %s\n", fw->name);
				return ret;
			}
		}
	}

	return ret;
}

static void audsp_power(struct audsp_data *data, int on)
{
	unsigned int offset, mask;
	dev_info(data->dev, "%s(%d)\n", __func__, on);
	offset = data->pmu_power[OFFSET];
	mask = data->pmu_power[MASK];
	if (mask)
		exynos_pmu_update(offset, mask, on ? mask : 0);
}

static void audsp_cpu_reset(struct audsp_data *data, bool reset)
{
	dev_info(data->dev, "%s(%d)\n", __func__, reset);

	if (reset) {
		updatel_phys(data->pmu_audsp_gresetn_cpu[MASK],
				data->pmu_audsp_gresetn_cpu[OFFSET]);
		updatel_phys(data->pmu_audsp_mask[MASK],
				data->pmu_audsp_mask[OFFSET]);
		updatel_phys(data->pmu_audsp_cnt_en_wdt[MASK],
				data->pmu_audsp_cnt_en_wdt[OFFSET]);
	} else {
		updatel_phys(0x0, data->pmu_audsp_cnt_en_wdt[OFFSET]);
		updatel_phys(0x0, data->pmu_audsp_gresetn_cpu[OFFSET]);
	}
}

static void audsp_request_enable_ipc(struct audsp_data *data, bool en)
{
	ABOX_IPC_MSG msg;
	struct IPC_SYSTEM_MSG *system_msg = &msg.msg.system;

	msg.ipcid = IPC_SYSTEM;
	system_msg->msgtype = ABOX_AUDSP_ENABLE;
	system_msg->param1 = en;
	abox_request_ipc(data->abox_data->dev, msg.ipcid, &msg, sizeof(msg), 1, 1);
}

static void audsp_check_suspend_complete(struct audsp_data *data)
{
	u64 limit;

	limit = local_clock() + 200000000UL; // 200ms

	while (!readl(data->mailbox_base + AUDSP_MAILBOX_ISSR1)) {
		if (local_clock() > limit) {
			dev_err(data->dev, "%s: timeout\n", __func__);
			break;
		}
		dev_dbg(data->dev, "waiting for audsp sleep\n");
		mdelay(1);
	}
}

static void audsp_clk_disable(struct audsp_data *data, bool disable)
{
	if (disable)
		writel(AUDSP_CLK_DISABLE_MASK, data->sfr_base + AUDSP_CLK_DISABLE);
	else
		writel(0x0, data->sfr_base + AUDSP_CLK_DISABLE);
}

static void audsp_cleanup(struct audsp_data *data)
{
	struct abox_data *abox_data = p_audsp_data->abox_data;

	flush_work(&abox_data->audsp_boot_done_work);
	audsp_clk_disable(data, true);
}

static int audsp_runtime_suspend(struct device *dev)
{
	struct audsp_data *data = dev_get_drvdata(dev);
	dev_info(dev, "%s\n", __func__);

	audsp_check_suspend_complete(data);
	audsp_cleanup(data);
	data->enabled = false;
	abox_request_cpu_gear(dev, p_audsp_data->abox_data, AUDSP_CPU_GEAR_POWER,
					0, "audsp power");

	return 0;
}

static bool audsp_check_early_wakeup(struct audsp_data *data)
{
	return (!!readl(data->mailbox_base + AUDSP_MAILBOX_ISSR0));
}


static void audsp_disable_qchannel(struct audsp_data *data, enum audsp_qchannel qch,
	bool disable)
{
	writel(disable << AUDSP_QCHANNEL_DISABLE_L(qch),
		data->sfr_base + AUDSP_QCHANNEL_DISABLE);
}

static int audsp_runtime_resume(struct device *dev)
{
	struct audsp_data *data = dev_get_drvdata(dev);
	struct abox_data *abox_data = p_audsp_data->abox_data;
	unsigned int val;
	int ret;

	dev_info(data->dev, "%s\n", __func__);

	audsp_silent_reset(false);
	audsp_clk_disable(data, false);

	if (audsp_check_early_wakeup(data))
		goto early_wakeup;

	val = (1 << AUDSP_HIFI5_CORE0_STATVECTSEL_L) | (1 << AUDSP_HIFI5_CORE0_RUNSTALL_L);
	writel(val, data->hifi_base + AUDSP_HIFI5_CORE0_CTRL0);
	val = data->tcm_phys;
	writel(val, data->hifi_base + AUDSP_HIFI5_CORE0_CTRL3);

	audsp_power(data, true);
	audsp_cpu_reset(data, true);

	ret = audsp_download_firmware(data);
	if (ret < 0) {
		dev_err(data->dev, "Failed to download firmware: %d\n", ret);
		goto out;
	}

	val = (1 << AUDSP_HIFI5_CORE0_STATVECTSEL_L) | (0 << AUDSP_HIFI5_CORE0_RUNSTALL_L);
	writel(val, data->hifi_base + AUDSP_HIFI5_CORE0_CTRL0);
	data->enabled = true;

	abox_request_cpu_gear(dev, p_audsp_data->abox_data, AUDSP_CPU_GEAR_POWER,
				p_audsp_data->abox_data->cpu_gear_min, "audsp power");

	return 0;

early_wakeup:
	dev_info(dev, "early wakeup from WFI\n");
	schedule_work(&abox_data->audsp_boot_done_work);
	audsp_disable_qchannel(data, AUDSP_CCLK_HIFI5, true);
	writel(0x0, data->mailbox_base + AUDSP_MAILBOX_ISSR0);
	audsp_request_enable_ipc(data, true);
out:
	data->enabled = true;
	return 0;
}

static int audsp_suspend(struct device *dev)
{
	dev_dbg(dev, "%s\n", __func__);
	device_set_wakeup_path(dev);

	return 0;
}

static int audsp_resume(struct device *dev)
{
	dev_dbg(dev, "%s\n", __func__);

	return 0;
}
bool audsp_is_on(void)
{
	return p_audsp_data && p_audsp_data->enabled;
}
EXPORT_SYMBOL(audsp_is_on);

static void audsp_check_poweroff_complete(struct audsp_data *data)
{
	u64 limit;
	unsigned int reg;

	limit = local_clock() + 500000000UL; // 500ms

	while (1) {
		exynos_pmu_read(data->pmu_audsp_status, &reg);
		if (!reg) {
			dev_info(data->dev, "%s: reg=0x%x, AUDSP local power down\n", __func__, reg);
			break;
		}

		if (local_clock() > limit) {
			dev_err(data->dev, "%s: timeout\n", __func__);
			break;
		}
		dev_dbg(data->dev, "waiting for audsp power off\n");
		mdelay(1);
	}
}

void audsp_enable(bool en)
{
	if (!p_audsp_data)
		return;

	struct device *dev = p_audsp_data->dev;
	static DEFINE_MUTEX(lock);
	mutex_lock(&lock);

	dev_info(p_audsp_data->dev, "usage_count = %d(pre)\n", atomic_read(&dev->power.usage_count));
	if (en) {
		if (audsp_is_on() || atomic_read(&dev->power.usage_count)) {
			dev_info(p_audsp_data->dev, "%s(%d) skip: already enabled\n", __func__, en);
			mutex_unlock(&lock);
			return;
		}
		abox_request_cpu_gear(dev, p_audsp_data->abox_data, AUDSP_CPU_GEAR_BOOT,
				ABOX_CPU_GEAR_MAX, "audsp boot");
		pm_runtime_get_sync(p_audsp_data->dev);
	}
	else {
		audsp_request_enable_ipc(p_audsp_data, en);
		abox_request_cpu_gear(dev, p_audsp_data->abox_data, AUDSP_CPU_GEAR_LOCK,
				ABOX_CPU_GEAR_MAX, "audsp lock");
		abox_cpu_gear_barrier();
		pm_runtime_put_sync(p_audsp_data->dev);
		audsp_check_poweroff_complete(p_audsp_data);
		abox_request_cpu_gear(dev, p_audsp_data->abox_data, AUDSP_CPU_GEAR_LOCK,
				0, "audsp lock");
	}
	dev_info(p_audsp_data->dev, "usage_count = %d\n", atomic_read(&dev->power.usage_count));

	mutex_unlock(&lock);

}
EXPORT_SYMBOL(audsp_enable);

void audsp_print_hifi5_dump_structure(void)
{
	struct hifi5_regdump regdump;
	struct abox_data *abox_data;
	void __iomem *dump_area;
	char *ver;
	int i;

	if (!p_audsp_data)
		return;
	abox_data = p_audsp_data->abox_data;
	dump_area = abox_data->sram_base + p_audsp_data->hifi5_reg_offset;
	ver = (char *)(&abox_data->audsp_version);

	memcpy_fromio(&regdump, dump_area, sizeof(regdump));

	dev_info(p_audsp_data->dev, "================================================================\n");
	dev_info(p_audsp_data->dev, "AUDSP HIFI5 Exception Register Dump (%c%c%c%c)\n",
					ver[3], ver[2], ver[1], ver[0]);
	for(i = 0; i < 64; i += 4) {
			dev_info(p_audsp_data->dev, "ar[%2d-%2d]\t 0x%08x  0x%08x  0x%08x  0x%08x\n",
					i, i + 3,
					regdump.ar[i],
					regdump.ar[i + 1],
					regdump.ar[i + 2],
					regdump.ar[i + 3]);
	}
	for(i = 0; i < 16; i += 4) {
			dev_info(p_audsp_data->dev, "a[%2d-%2d]\t 0x%08x  0x%08x  0x%08x  0x%08x\n",
					i, i + 3,
					regdump.a[i],
					regdump.a[i + 1],
					regdump.a[i + 2],
					regdump.a[i + 3]);
	}

	dev_info(p_audsp_data->dev, "ps\t 0x%x\n", regdump.ps);
	dev_info(p_audsp_data->dev, "windowbase\t 0x%x\n", regdump.windowbase);
	dev_info(p_audsp_data->dev, "windowstart\t 0x%x\n", regdump.windowstart);
	dev_info(p_audsp_data->dev, "epc\t 0x%x\n", regdump.epc);
	dev_info(p_audsp_data->dev, "exccause\t 0x%x\n", regdump.exccause);
	dev_info(p_audsp_data->dev, "excvaddr\t 0x%x\n", regdump.excvaddr);
	dev_info(p_audsp_data->dev, "exctype\t 0x%x\n", regdump.exctype);
	dev_info(p_audsp_data->dev, "interrupt\t 0x%x\n", regdump.interrupt);
	dev_info(p_audsp_data->dev, "intenable\t 0x%x\n", regdump.intenable);

	dev_info(p_audsp_data->dev, "status_0:0x%x, status_1:0x%x\n",
		readl(p_audsp_data->hifi_base + AUDSP_HIFI5_CORE0_STAT0),
		readl(p_audsp_data->hifi_base + AUDSP_HIFI5_CORE0_STAT1));

	dev_info(p_audsp_data->dev, "================================================================\n");
}
EXPORT_SYMBOL(audsp_print_hifi5_dump_structure);

void audsp_print_hifi5_pdbg_sfr(void)
{
	int i;
	unsigned int pdbg_out[PDEBUG_COUNT];
	unsigned int val;

	if (!p_audsp_data)
		return;

	val = (1 << AUDSP_HIFI5_CORE0_STATVECTSEL_L) | (1 << AUDSP_HIFI5_CORE0_PDEBUGENABLE_L);
	writel(val, p_audsp_data->hifi_base + AUDSP_HIFI5_CORE0_CTRL0);
	mdelay(1);

	val = (1 << AUDSP_HIFI5_CORE0_OCDHALT_ONRESET_L);
	writel(val, p_audsp_data->hifi_base + AUDSP_HIFI5_CORE0_PDEBUG_TRIGGER);
	mdelay(1);

	dev_info(p_audsp_data->dev, "========================================\n");
	dev_info(p_audsp_data->dev, "AUDSP HIFI5 PDEBUG Register Dump\n");
	for(i = 0; i < PDEBUG_COUNT; i++){
		pdbg_out[i] = readl(p_audsp_data->hifi_base + AUDSP_HIFI5_CORE0_PDEBUG_DATA + i * 4);
		dev_info(p_audsp_data->dev, "%s(0x%x)\n", pdbg_table[i], pdbg_out[i]);
	}
	dev_info(p_audsp_data->dev, "========================================\n");
}
EXPORT_SYMBOL(audsp_print_hifi5_pdbg_sfr);

void audsp_silent_reset(bool reset)
{
	struct audsp_data *data = p_audsp_data;
	static bool last;

	if (last == reset)
		return;

	if (data->pmu_silent_rst[OFFSET] && data->pmu_silent_rst[MASK]) {
		last = reset;
		if (reset) {
			dev_info(data->dev, "silent reset\n");
			exynos_pmu_write(data->pmu_silent_rst[OFFSET], data->pmu_silent_rst[MASK]);
		} else {
			exynos_pmu_write(data->pmu_silent_rst[OFFSET], 0x0);
		}
	} else {
		dev_warn(data->dev, "not support silent reset\n");
	}
}
EXPORT_SYMBOL(audsp_silent_reset);

struct audsp_data *audsp_get_data(void)
{
	return p_audsp_data ? p_audsp_data : NULL;
}
EXPORT_SYMBOL(audsp_get_data);

static int samsung_audsp_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *np = dev->of_node;
	struct device_node *child;
	struct device_node *np_tmp;
	struct audsp_data *data;
	struct abox_core_firmware *fw;
	int i, ret;

	dev_info(dev, "%s\n", __func__);

	data = devm_kzalloc(dev, sizeof(struct audsp_data), GFP_KERNEL);
	if (!data)
		return -ENOMEM;

	platform_set_drvdata(pdev, data);
	p_audsp_data = data;
	data->dev = &pdev->dev;

	data->sfr_base = devm_get_request_ioremap(pdev, "sfr",
			&data->sfr_phys, &data->sfr_size);
	if (IS_ERR(data->sfr_base))
		return PTR_ERR(data->sfr_base);

	data->hifi_base = devm_get_request_ioremap(pdev, "hifi",
			&data->hifi_phys, &data->hifi_size);
	if (IS_ERR(data->hifi_base))
		return PTR_ERR(data->hifi_base);

	data->tcm_base = devm_get_request_ioremap(pdev, "tcm",
			&data->tcm_phys, NULL);
	if (IS_ERR(data->tcm_base))
		return PTR_ERR(data->tcm_base);

	data->mailbox_base = devm_get_request_ioremap(pdev, "mailbox",
			NULL, &data->mailbox_size);
	if (IS_ERR(data->mailbox_base))
		return PTR_ERR(data->mailbox_base);

	for (i = 10; i; i--) {
		data->iommu_domain = iommu_get_domain_for_dev(dev);
		if (data->iommu_domain)
			break;
		dev_warn(dev, "Unable to get iommu domain\n");
		msleep(100);
	}
	if (!data->iommu_domain) {
		dev_err(dev, "Unable to get iommu domain\n");
		return -EPROBE_DEFER;
	}

	data->abox_data = abox_get_data(dev);
	if (!data->abox_data) {
		dev_err(dev, "audsp_get_abox_data failed\n");
		return -EPROBE_DEFER;
	}

	data->dram_base = data->abox_data->dram_base;
	data->dram_phys = data->abox_data->dram_phys;
	audsp_iommu_map(data, IOVA_DRAM_FIRMWARE_AUDSP, data->dram_phys, DRAM_FIRMWARE_SIZE);

	if (CONFIG_SND_SOC_SAMSUNG_ABOX_PARAM_SIZE) {
		data->dram_para_phys = data->dram_phys + DRAM_FIRMWARE_SIZE;
		data->dram_para_base = data->dram_base + DRAM_FIRMWARE_SIZE;
		dev_info(dev, "%s(%#x) alloc\n", "dram parameter", DRAM_PARAMETER_SIZE);
		audsp_iommu_map(data, IOVA_DRAM_FIRMWARE_PARA_AUDSP, data->dram_para_phys,
			DRAM_PARAMETER_SIZE);
	}

	if (!audsp_rmem) {
		np_tmp = of_parse_phandle(np, "memory-region", 0);
		if (np_tmp)
			audsp_rmem = of_reserved_mem_lookup(np_tmp);
	}

	if (audsp_rmem) {
		data->dram_model_phys = audsp_rmem->base;
		data->dram_model_base = rmem_vmap(audsp_rmem);
		dev_info(dev, "%s(%#x) alloc: rmem\n", "dram firmware", AUDSP_MODEL_SIZE);
	} else {
		data->dram_model_base = dmam_alloc_coherent(dev, AUDSP_MODEL_SIZE,
				&data->dram_model_phys, GFP_KERNEL);
		if (!data->dram_model_base) {
			dev_err(dev, "%s: no memory\n", "audsp dram model firmware");
			return -ENOMEM;
		}
		abox_info(dev, "%s(%#x) alloc: dmam_alloc_coherent\n", "dram firmware", AUDSP_MODEL_SIZE);
	}
	audsp_iommu_map(data, IOVA_DRAM_FIRMWARE_AUDSP_MODEL, data->dram_model_phys, AUDSP_MODEL_SIZE);

	of_samsung_property_read_u32_array(dev, np, "pmu-audsp-mask",
			data->pmu_audsp_mask, ARRAY_SIZE(data->pmu_audsp_mask));
	of_samsung_property_read_u32_array(dev, np, "pmu-audsp-gresetn-cpu",
			data->pmu_audsp_gresetn_cpu, ARRAY_SIZE(data->pmu_audsp_gresetn_cpu));
	of_samsung_property_read_u32_array(dev, np, "pmu-audsp-cnt-en-wdt",
			data->pmu_audsp_cnt_en_wdt, ARRAY_SIZE(data->pmu_audsp_cnt_en_wdt));
	of_samsung_property_read_u32_array(dev, np, "pmu-silent-rst",
			data->pmu_silent_rst, ARRAY_SIZE(data->pmu_silent_rst));
	of_samsung_property_read_u32(dev, np, "pmu-audsp-status",
				&data->pmu_audsp_status);

	of_samsung_property_read_u32(dev, np, "audsp-hifi5-reg-offset",
			&data->hifi5_reg_offset);

	fw = data->fw;
	for_each_child_of_node(np, child) {
		ret = abox_core_of_parse_firmware(child, fw);
		if (ret < 0)
			dev_err(dev, "audsp firmware parsing error\n");
		fw++;
	}

	pm_runtime_enable(dev);

	dev_info(dev, "%s: probe complete\n", __func__);

	return 0;
}


static void samsung_audsp_remove(struct platform_device *pdev)
{
	struct audsp_data *data = platform_get_drvdata(pdev);

	dev_dbg(&pdev->dev, "%s\n", __func__);

	audsp_iommu_unmap(data, IOVA_DRAM_FIRMWARE_AUDSP, DRAM_FIRMWARE_SIZE);
}

static void samsung_audsp_shutdown(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;

	dev_dbg(dev, "%s\n", __func__);
	pm_runtime_disable(dev);
}


static const struct of_device_id samsung_audsp_of_match[] = {
	{
		.compatible = "samsung,abox-audsp",
	},
	{},
};
MODULE_DEVICE_TABLE(of, samsung_audsp_of_match);

static const struct dev_pm_ops samsung_abox_pm = {
	SET_SYSTEM_SLEEP_PM_OPS(audsp_suspend, audsp_resume)
	SET_RUNTIME_PM_OPS(audsp_runtime_suspend, audsp_runtime_resume, NULL)
};

struct platform_driver samsung_audsp_driver = {
	.probe  = samsung_audsp_probe,
	.remove = samsung_audsp_remove,
	.shutdown = samsung_audsp_shutdown,
	.driver = {
		.name = "abox-audsp",
		.owner = THIS_MODULE,
		.of_match_table = of_match_ptr(samsung_audsp_of_match),
		.pm = &samsung_abox_pm,
	},
};


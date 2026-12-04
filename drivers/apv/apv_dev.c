// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/apv_dev.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/platform_device.h>
#include <linux/resource.h>
#include <linux/of_address.h>
#include <linux/of_reserved_mem.h>
#include <linux/iommu.h>

#include "apv_dev.h"
#include "apv_v4l2.h"

#include "hal/apv_pm.h"
#include "helper/apv_debug.h"
#include "helper/apv_memlog.h"
#include "helper/apv_perf_measure.h"

#define APV_DEC_NAME "s5p-apv-dec"
#define APV_ENC_NAME "s5p-apv-enc"

#define EXYNOS_VIDEONODE_APV_DEC 16
#define EXYNOS_VIDEONODE_APV_ENC 17

/* node check */
#define IS_DEC_NODE(n)		(n == EXYNOS_VIDEONODE_APV_DEC)
#define IS_ENC_NODE(n)		(n == EXYNOS_VIDEONODE_APV_ENC)

static int __apv_register_resource(struct platform_device *pdev, apv_dev *dev)
{
	int ret;
	struct device_node *iommu;
	struct resource res;
	struct device *device = &pdev->dev;

	dev->apv_mem = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (dev->apv_mem == NULL) {
		dev_err(device, "failed to get regs_base resource\n");
		return -ENOENT;
	}

	dev->regs_base = devm_ioremap_resource(device, dev->apv_mem);
	if (IS_ERR_OR_NULL(dev->regs_base)) {
		dev_err(device, "failed to ioremap regs_base\n");
		return -ENOENT;
	}

	dev->apv_drm_mem = platform_get_resource(pdev, IORESOURCE_MEM, 1);
	if (dev->apv_drm_mem == NULL) {
		dev_err(device, "failed to get drm_regs_base resource\n");
		return -ENOENT;
	}

	dev->drm_regs_base = devm_ioremap_resource(device, dev->apv_drm_mem);
	if (IS_ERR_OR_NULL(dev->drm_regs_base)) {
		dev_err(device, "failed to ioremap drm_regs_base\n");
		return -ENOENT;
	}

	iommu = of_get_child_by_name(dev->device->of_node, "iommu");
	if (iommu) {
		ret = of_address_to_resource(iommu, 0, &res);
		if (ret) {
			dev_err(device, "failed to get iommu resource\n");
			return -ENOENT;
		}
		dev->sysmmu_base = devm_ioremap(device, res.start, resource_size(&res));
		if (IS_ERR_OR_NULL(dev->sysmmu_base)) {
			dev_err(device, "failed to ioremap sysmmu_base (dev->sysmmu_base = 0x%p)\n",
					dev->sysmmu_base);
			return -ENOENT;
		}
	}

	dev->irq = platform_get_irq(pdev, 0);
	if (dev->irq < 0) {
		dev_err(device, "failed to get irq\n");
		return -ENOENT;
	}

	ret = devm_request_threaded_irq(&pdev->dev, dev->irq, apv_top_half_irq, apv_irq,
			IRQF_ONESHOT, pdev->name, &dev->isr);
	if (ret) {
		dev_err(device, "failed to set irq (ret: %d)\n", ret);
		return ret;
	}

	return 0;
}

static struct video_device *__apv_video_device_register(apv_dev *dev,
	char *name, int node_num, const struct v4l2_file_operations *op)
{
	struct video_device *vfd;
	int ret = 0;

	vfd = video_device_alloc();
	if (!vfd) {
		v4l2_err(&dev->v4l2_dev, "Failed to allocate video device\n");
		return NULL;
	}

	strncpy(vfd->name, name, sizeof(vfd->name) - 1);
	vfd->fops = op;
	vfd->minor = -1;
	vfd->release = video_device_release;

	if (IS_DEC_NODE(node_num))
		vfd->ioctl_ops = apv_get_dec_v4l2_ioctl_ops();
	else if(IS_ENC_NODE(node_num))
		vfd->ioctl_ops = apv_get_enc_v4l2_ioctl_ops();

	vfd->lock = &dev->dev_mutex;
	vfd->v4l2_dev = &dev->v4l2_dev;
	vfd->vfl_dir = VFL_DIR_M2M;
	set_bit(V4L2_FL_QUIRK_INVERTED_CROP, &vfd->flags);
	vfd->device_caps = V4L2_CAP_VIDEO_CAPTURE
					| V4L2_CAP_VIDEO_OUTPUT
					| V4L2_CAP_VIDEO_CAPTURE_MPLANE
					| V4L2_CAP_VIDEO_OUTPUT_MPLANE
					| V4L2_CAP_STREAMING;

	ret = video_register_device(vfd, VFL_TYPE_VIDEO, node_num);
	if (ret) {
		v4l2_err(&dev->v4l2_dev, "Failed to register video device /dev/video%d\n", node_num);
		video_device_release(vfd);
		return NULL;
	}

	v4l2_info(&dev->v4l2_dev, "video device registered as /dev/video%d\n", vfd->num);
	video_set_drvdata(vfd, dev);

	return vfd;
}

int apv_dev_probe(apv_dev *dev, struct platform_device *pdev, const struct v4l2_file_operations *op)
{
	struct device *device = &pdev->dev;
	apv_pm *pm;
	int ret = -ENOENT;

	dev_info(device, "%s started\n", __func__);

	dev->device = device;
	platform_set_drvdata(pdev, dev); /* pdev->dev.driver_data = dev */

	dev->pdata = devm_kzalloc(device, sizeof(struct apv_platdata), GFP_KERNEL);
	if (!dev->pdata) {
		dev_err(device, "no memory for apv_platdata\n");
		ret = -ENOMEM;
		goto err_alloc_mem;
	}

	apv_platdata_parse_dt(dev->pdata, device->of_node, device);
	apv_qm_probe(&dev->qos_manager, apv_platdata_get_qos_table(dev->pdata));

	/* get register_base and sysmmu_base, register irq functions */
	ret = __apv_register_resource(pdev, dev);
	if (ret) {
		dev_err(device, "register_resource: failed to get resource\n");
		goto err_alloc_mem;
	}

	/* debugfs should be used after this function call */
	ret = apv_debugfs_probe(&dev->debugfs, (void *)dev, dev->regs_base, dev->device);
	if (ret) {
		dev_err(device, "debugfs: failed to create root directory\n");
		goto err_alloc_mem;
	}

	apv_memlog_probe(&dev->memlog, &dev->debugfs, pdev, dev->apv_mem,
		dev->pdata->mem_mgnt_table.memlog_size, dev->pdata->mem_mgnt_table.memlog_sfr_size);

	dma_set_mask(device, DMA_BIT_MASK(dev->pdata->mem_mgnt_table.dma_bit_mask));

	mutex_init(&dev->dev_mutex);

	ret = v4l2_device_register(device, &dev->v4l2_dev);
	if (ret) {
		dev_err(device, "v4l2_device_register: failed to register v4l2 device\n");
		goto err_v4l2_dev;
	}

	dev->vfd_dec = __apv_video_device_register(dev, APV_DEC_NAME, EXYNOS_VIDEONODE_APV_DEC, op);
	if (!dev->vfd_dec) {
		ret = -ENOMEM;
		goto alloc_vdev_dec;
	}

	dev->vfd_enc = __apv_video_device_register(dev, APV_ENC_NAME, EXYNOS_VIDEONODE_APV_ENC, op);
	if (!dev->vfd_enc) {
		ret = -ENOMEM;
		goto alloc_vdev_enc;
	}

	if (dev->pdata->mem_mgnt_table.reserved_start) {
		ret = apv_mem_manager_probe(&dev->mem_manager, device,
			iommu_get_domain_for_dev(device), apv_platdata_get_mem_table(dev->pdata));
		if (ret != 0) {
			dev_err(device, "Failed to reserve memory (%d)\n", ret);
			goto err_iova_reserve;
		}
	}

	ret = of_reserved_mem_device_init(device);
	if (ret)
		dev_err(device, "Failed to get reserved memory region (%d)\n", ret);

	apv_api_probe(&dev->api, dev->regs_base, dev->drm_regs_base, device, dev->pdata,
		&dev->debugfs, &dev->memlog);

	pm = apv_api_get_pm(&dev->api);

	apv_butler_probe(&dev->butler, dev->pdata, &dev->debugfs, pm);
	apv_scheduler_probe(&dev->scheduler, &dev->butler, dev->pdata, &dev->debugfs, pm);
	apv_host_probe(&dev->host, device, dev->regs_base, dev->drm_regs_base, &dev->scheduler,
		&dev->api, &dev->dev_mutex, dev->vfd_dec, dev->vfd_enc, &dev->mem_manager, &dev->qos_manager,
		dev->pdata, &dev->debugfs, pm);
	apv_isr_probe(&dev->isr, &dev->butler, &dev->scheduler, dev->regs_base,
		dev->pdata, &dev->debugfs, pm);

	dev_info(device, "%s completed\n", __func__);

	return 0;

err_iova_reserve:
	video_unregister_device(dev->vfd_enc);
alloc_vdev_enc:
	video_unregister_device(dev->vfd_dec);
alloc_vdev_dec:
	v4l2_device_unregister(&dev->v4l2_dev);
err_v4l2_dev:
	mutex_destroy(&dev->dev_mutex);
	apv_memlog_remove(&dev->memlog);
	apv_debugfs_remove(&dev->debugfs);
err_alloc_mem:
	return ret;
}

void apv_dev_remove(apv_dev *dev)
{
	apv_info("%s started\n", __func__);

	apv_isr_remove(&dev->isr);
	apv_host_remove(&dev->host);
	apv_api_remove(&dev->api);
	apv_scheduler_remove(&dev->scheduler);
	apv_butler_remove(&dev->butler);

	apv_qm_remove(&dev->qos_manager);

	of_reserved_mem_device_release(dev->device);

	apv_mem_manager_remove(&dev->mem_manager);

	video_unregister_device(dev->vfd_enc);
	video_unregister_device(dev->vfd_dec);

	v4l2_device_unregister(&dev->v4l2_dev);

	mutex_destroy(&dev->dev_mutex);

	apv_memlog_remove(&dev->memlog);

	apv_debugfs_remove(&dev->debugfs);

	apv_info("%s completed\n", __func__);
}

int apv_dev_init(apv_dev *dev)
{
	int ret = 0;

	apv_debug_enter();

	apv_api_init(&dev->api);
	ret = apv_host_init(&dev->host);
	if (ret) {
		apv_err("Failed host init(%d)\n", ret);
		return ret;
	}
	ret = apv_butler_init(&dev->butler);
	if (ret) {
		apv_err("Failed butler init(%d)\n", ret);
		return ret;
	}
	apv_isr_init(&dev->isr);
	apv_scheduler_init(&dev->scheduler);
	apv_qm_init(&dev->qos_manager);

	apv_debugfs_init(&dev->debugfs);

	if (*g_perf_measure)
		apv_perf_init();

	apv_debug_leave();

	return ret;
}

void apv_dev_deinit(apv_dev *dev)
{
	apv_debug_enter();

	if (*g_perf_measure)
		apv_perf_deinit();

	apv_qm_deinit(&dev->qos_manager);
	apv_scheduler_deinit(&dev->scheduler);
	apv_isr_deinit(&dev->isr);
	apv_butler_deinit(&dev->butler);
	apv_host_deinit(&dev->host);
	apv_api_deinit(&dev->api);

	apv_debugfs_deinit(&dev->debugfs);

	apv_debug_leave();
}

int apv_dev_suspend(apv_dev *dev)
{
	apv_api *api = &dev->api;
	apv_host *host = &dev->host;

	apv_debug_enter();

	if (apv_pm_get_pwr_ref_cnt(&api->pm) == 0) {
		apv_info("APV power hasn't been turned on yet\n");
		apv_debug_leave();
		return 0;
	}

	if ((host->dec_num_inst + host->enc_num_inst) == 0) {
		apv_info("There is no APV instance in operation\n");
		apv_debug_leave();
		return 0;
	}

	apv_info("Suspend start\n");

	apv_host_cflush_b(&dev->host);
	apv_info("cflush done\n");

	apv_api_deinit(&dev->api);
	apv_info("api-deinit done\n");

	apv_info("Suspend end\n");

	apv_debug_leave();
	return 0;
}

int apv_dev_resume(apv_dev *dev)
{
	apv_host *host = &dev->host;

	apv_debug_enter();

	if ((host->dec_num_inst + host->enc_num_inst) == 0) {
		apv_info("There is no APV instance in operation\n");
		apv_debug_leave();
		return 0;
	}

	apv_info("Resume start\n");

	apv_api_init(&dev->api);
	apv_info("api-init done\n");

	apv_host_hw_init_only_b(&dev->host);
	apv_info("risc-on done\n");

	apv_info("Resume end\n");

	apv_debug_leave();
	return 0;
}

// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/apv_drv.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/device.h>
#include <linux/platform_device.h>
#include <linux/of_platform.h>
#include <linux/interrupt.h>
#include <linux/poll.h>
#include <media/v4l2-ioctl.h>

#include "apv_dev.h"
#include "apv_handler.h"
#include "apv_v4l2.h"
#include "apv_vb2_dec.h"
#include "apv_vb2_enc.h"

#include "control/apv_isr.h"
#include "hal/apv_regs_api.h"
#include "base/apv_mem_manager.h"
#include "base/apv_regs.h"

#define APV_NAME "s5p-apv"

typedef enum apv_node_type {
	APVNODE_INVALID = -1,
	APVNODE_DECODER = 0,
	APVNODE_ENCODER = 1,
} apv_node_type;

static inline apv_node_type __apv_get_node_type(struct file *file)
{
	struct video_device *vdev = video_devdata(file);
	apv_node_type node_type;

	if (!vdev) {
		return APVNODE_INVALID;
	}

	switch (vdev->index) {
	case 0:
		node_type = APVNODE_DECODER;
		break;
	case 1:
		node_type = APVNODE_ENCODER;
		break;
	default:
		node_type = APVNODE_INVALID;
		break;
	}

	return node_type;
}

/* Open an APV node */
static int apv_open(struct file *file)
{
	apv_dev *dev = NULL;
	apv_host *host = NULL;
	apv_ctx *ctx = NULL;
	apv_ctx_dec *ctx_dec = NULL;
	apv_ctx_enc *ctx_enc = NULL;
	apv_node_type node;
	int ret = 0;

	apv_debug_enter();

	apv_info("APV driver open is called\n");
	APV_TRACE_DEV("open is called\n");

	dev = video_drvdata(file);
	if (!dev) {
		apv_debug_leave();
		return ret;
	}

	apv_debug(8, "lock: dev->dev_mutex\n");
	mutex_lock(&dev->dev_mutex);

	host = &dev->host;

	if ((host->dec_num_inst + host->enc_num_inst) == 0) {
		apv_debug(2, "APV opens for the first time\n");
		ret = apv_dev_init(dev);
		if (ret) {
			apv_err("Failed dev init(%d)\n", ret);
			goto err_open;
		}
	}

	node = __apv_get_node_type(file);
	if (node == APVNODE_INVALID) {
		ret = -ENOENT;
		goto err_open;
	}

	switch (node) {
	case APVNODE_DECODER:
		ctx_dec = apv_host_get_dctx(host, apv_get_vb2_dec_ops());
		if (ctx_dec == NULL) {
			apv_err("Cannot alloc decoder ctx\n");
			ret = -EBUSY;
			goto err_open;
		}
		ctx = (apv_ctx *)ctx_dec;
		break;
	case APVNODE_ENCODER:
		ctx_enc = apv_host_get_ectx(host, apv_get_vb2_enc_ops(), dev->pdata);
		if (ctx_enc == NULL) {
			apv_err("Cannot alloc encoder ctx\n");
			ret = -EBUSY;
			goto err_open;
		}
		ctx = (apv_ctx *)ctx_enc;
		break;
	default:
		break;
	}

	file->private_data = &ctx->fh;

	if ((host->dec_num_inst + host->enc_num_inst) == 1) {
		ret = apv_host_hw_sys_init_b(host);
		if (ret) {
			goto err_open;
		}
		apv_info("APV FW version: %d, HW version: v%x\n",
			host->fw.fw_date, host->apv_version);
	}

	apv_info_ctx("APV %s open complete (ctx_id: %d, total: %d)\n",
		node == APVNODE_DECODER ? "decoder" : "encoder",
		apv_ctx_get_ctx_id(ctx), host->dec_num_inst + host->enc_num_inst);
	APV_TRACE_CTX("%s open complete (ctx_id:%d, total:%d)\n",
		node == APVNODE_DECODER ? "dec" : "enc",
		apv_ctx_get_ctx_id(ctx), host->dec_num_inst + host->enc_num_inst);

err_open:
	mutex_unlock(&dev->dev_mutex);
	apv_debug(8, "unlock: dev->dev_mutex\n");

	apv_debug_leave();
	return ret;
}

/* Release APV context */
static int apv_release(struct file *file)
{
	apv_dev *dev = NULL;
	apv_ctx *ctx = NULL;
	apv_host *host = NULL;
	apv_node_type node;
	int ret = 0;

	apv_debug_enter();

	dev = video_drvdata(file);
	if (!dev) {
		apv_debug_leave();
		return ret;
	}

	apv_debug(8, "lock: dev->dev_mutex\n");
	mutex_lock(&dev->dev_mutex);

	host = &dev->host;

	ctx = fh_to_apv_ctx(file->private_data);

	if (apv_ctx_equal_state(ctx, APVINST_FREE)) {
		mutex_unlock(&dev->dev_mutex);
		apv_debug(8, "unlock: dev->dev_mutex\n");
		apv_err_ctx("Not opened yet\n");
		apv_debug_leave();
		return -EINVAL;
	}

	/* If instance was initialized then
	 * return instance and free reosurces */

	node = __apv_get_node_type(file);
	if (node == APVNODE_INVALID) {
		ret = -ENOENT;
		goto err_release_try;
	}

	apv_info_ctx("APV %s release is called(inst_id: %d)\n",
		node == APVNODE_DECODER ? "decoder" : "encoder",
		apv_ctx_get_instance_id(ctx));
	APV_TRACE_CTX("%s release is called (inst_id: %d)\n",
		node == APVNODE_DECODER ? "decoder" : "encoder",
		apv_ctx_get_instance_id(ctx));

	switch (node) {
	case APVNODE_DECODER:
		apv_host_release_dctx(host, (apv_ctx_dec *)ctx);
		break;
	case APVNODE_ENCODER:
		apv_host_release_ectx(host, (apv_ctx_enc *)ctx);
		break;
	default:
		break;
	}

	if ((host->dec_num_inst + host->enc_num_inst) == 0) {
		apv_debug(2, "APV last closed\n");
		apv_dev_deinit(dev);
	}

	apv_info("APV release complete (total: %d)\n",
		host->dec_num_inst + host->enc_num_inst);
	APV_TRACE_DEV("release (total:%d)\n",
		host->dec_num_inst + host->enc_num_inst);

err_release_try:
	mutex_unlock(&dev->dev_mutex);
	apv_debug(8, "unlock: dev->dev_mutex\n");

	apv_debug_leave();
	return ret;
}

/* Poll */
static __poll_t apv_poll(struct file *file, struct poll_table_struct *wait)
{
	apv_ctx *ctx = fh_to_apv_ctx(file->private_data);
	unsigned long req_events = poll_requested_events(wait);
	__poll_t ret = 0;

	apv_debug_enter();

	if (apv_ctx_gt_or_e_state(ctx, APVINST_ERROR)) {
		if (req_events & (POLLOUT | POLLWRNORM))
			apv_err("SRC: Call on POLL after unrecoverable error\n");
		else
			apv_err("DST: Call on POLL after unrecoverable error\n");

		apv_debug_leave();
		return EPOLLERR;
	}

	if (req_events & (POLLOUT | POLLWRNORM)) {
		apv_debug(3, "wait source buffer\n");
		ret = vb2_poll(&ctx->srcq.vq, file, wait);
	} else if (req_events & (POLLIN | POLLRDNORM)) {
		apv_debug(3, "wait destination buffer\n");
		ret = vb2_poll(&ctx->dstq.vq, file, wait);
	}

	apv_debug_leave();
	return ret;
 }

/* v4l2 ops */
static const struct v4l2_file_operations apv_fops = {
	.owner = THIS_MODULE,
	.open = apv_open,
	.release = apv_release,
	.poll = apv_poll,
	.unlocked_ioctl = video_ioctl2,
};

/* APV probe function */
static int apv_probe(struct platform_device *pdev)
{
	struct device *device = &pdev->dev;
	struct device_node *np = device->of_node;
	apv_dev *dev;
	int ret = -ENOENT;

	dev_info(device, "%s started\n", __func__);

	dev = devm_kzalloc(device, sizeof(apv_dev), GFP_KERNEL);
	if (!dev) {
		ret = -ENOMEM;
		goto err_res_mem;
	}

	ret = apv_dev_probe(dev, pdev, &apv_fops);
	if (ret) {
		dev_err(device, "failed to probe apv_dev %d\n", ret);
		ret = -EPROBE_DEFER;
		goto err_probe_apv_dev;
	}

	apv_debugfs_set_apv_info_cb(&dev->debugfs, apv_handler_print_apv_info, (unsigned long)dev);

	apv_api_set_cb(&dev->api, apv_handler_meerkat, (unsigned long)dev,
		apv_handler_idle_checker, (unsigned long)dev, apv_handler_pm_error, (unsigned long)dev);

	ret = samsung_iommu_register_fault_handler(device, apv_handler_sysmmu_fault, dev);
	if (ret) {
		dev_err(device, "failed to register sysmmu fault handler %d\n", ret);
		ret = -EPROBE_DEFER;
		goto err_sysmmu_fault_handler;
	}

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
	dev->apv_s2mpu_nb.subsystem = APV_FW_BUF_NAME;
	dev->apv_s2mpu_nb.notifier_call = apv_handler_s2mpu_fault;
	exynos_s2mpu_notifier_call_register(&dev->apv_s2mpu_nb);
#endif

#if IS_ENABLED(CONFIG_EXYNOS_ITMON) || IS_ENABLED(CONFIG_EXYNOS_ITMON_V2)
	dev->itmon_nb.notifier_call = apv_handler_itmon_error;
	itmon_notifier_chain_register(&dev->itmon_nb);
#endif

	of_platform_populate(np, NULL, NULL, device);

	dev_info(device, "%s completed\n", __func__);

	return 0;

err_sysmmu_fault_handler:
	apv_dev_remove(dev);

err_probe_apv_dev:
err_res_mem:
	return ret;
}

/* Remove the driver */
static void apv_remove(struct platform_device *pdev)
{
	apv_dev *dev = platform_get_drvdata(pdev);
	struct device *device = &pdev->dev;

	apv_info("%s started\n", __func__);

	v4l2_info(&dev->v4l2_dev, "Removing %s\n", pdev->name);

#if IS_ENABLED(CONFIG_EXYNOS_ITMON) || IS_ENABLED(CONFIG_EXYNOS_ITMON_V2)
	itmon_notifier_chain_unregister(&dev->itmon_nb);
#endif

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
	/* TO-DO: do we need to unregister &dev->apv_s2mpu_nb? */
#endif

	samsung_iommu_unregister_fault_handler(device);

	apv_dev_remove(dev);

	apv_info("%s completed\n", __func__);

	return;
}

static void apv_shutdown(struct platform_device *pdev)
{
	apv_dev *dev = platform_get_drvdata(pdev);

	apv_info("APV shutdown is called\n");
	if (dev->check_shutdown) {
		apv_info("APV shutdown was already performed\n");
		return;
	}

	dev->check_shutdown = 1;

	apv_debug(8, "lock: dev->dev_mutex\n");
	mutex_lock(&dev->dev_mutex);

	apv_dev_suspend(dev);

	mutex_unlock(&dev->dev_mutex);
	apv_debug(8, "unlock: dev->dev_mutex\n");

	apv_info("APV shutdown completed\n");
}

#if IS_ENABLED(CONFIG_PM_SLEEP)
static int apv_suspend(struct device *device)
{
	apv_dev *dev = platform_get_drvdata(to_platform_device(device));
	int ret = 0;

	apv_debug(8, "lock: dev->dev_mutex\n");
	mutex_lock(&dev->dev_mutex);

	ret = apv_dev_suspend(dev);

	mutex_unlock(&dev->dev_mutex);
	apv_debug(8, "unlock: dev->dev_mutex\n");

	return ret;
}

static int apv_resume(struct device *device)
{
	apv_dev *dev = platform_get_drvdata(to_platform_device(device));
	int ret = 0;

	apv_debug(8, "lock: dev->dev_mutex\n");
	mutex_lock(&dev->dev_mutex);

	ret = apv_dev_resume(dev);

	mutex_unlock(&dev->dev_mutex);
	apv_debug(8, "unlock: dev->dev_mutex\n");

	return ret;
}
#endif

/* Power management */
static const struct dev_pm_ops apv_pm_ops = {
	SET_SYSTEM_SLEEP_PM_OPS(apv_suspend, apv_resume)
};

static const struct of_device_id exynos_apv_match[] = {
	{
		.compatible = "samsung,exynos-apv",
	},
	{},
};
MODULE_DEVICE_TABLE(of, exynos_apv_match);

static struct platform_driver apv_driver = {
	.probe		= apv_probe,
	.remove		= apv_remove,
	.shutdown	= apv_shutdown,
	.driver	= {
		.name	= APV_NAME,
		.owner	= THIS_MODULE,
		.pm	= &apv_pm_ops,
		.of_match_table = exynos_apv_match,
		.suppress_bind_attrs = true,
	},
};

module_platform_driver(apv_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Jeonghee Kim <jhhhh.kim@samsung.com>, Ji-Ho Chang <jiho04.chang@samsung.com>");

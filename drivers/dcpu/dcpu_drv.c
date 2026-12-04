// SPDX-License-Identifier: GPL-2.0-only
/* dcpu_drv.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 * Authors:
 *	Sung Yun Kim <ksy0584.kim@samsung.com>
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/delay.h>
#include <linux/of.h>
#include <linux/debugfs.h>
#include <linux/interrupt.h>
#include <linux/of_irq.h>
#include <linux/irq.h>
#include <linux/pinctrl/consumer.h>

#include <soc/samsung/cal-if.h>

#include "dcpu_drv.h"
#include "dcpu_dev.h"
#include "dcpu_proc.h"
#include "dcpu_interface.h"

/*******************************************************
 ******************* Static Functions ******************
 *******************************************************/
static irqreturn_t dcpu_irq_handler(int irq, void *data)
{
	struct dcpu_device *dcpu = data;

	dcpu_msg_proc(dcpu);

	return IRQ_HANDLED;
}

static int dcpu_register_irqs(struct dcpu_device *dcpu)
{
	struct device *dev;
	struct device_node *np;
	int ret = 0;

	dev = dcpu->dev;
	if (!dev->of_node) {
		dcpu_err("driver doesn't support non-dt\n");
		return -ENODEV;
	}
	np = dev->of_node;

	dcpu->irqs.mbox_dcpu2ap = of_irq_get_byname(np, "mbox_dcpu2ap");
	ret = devm_request_irq(dev, dcpu->irqs.mbox_dcpu2ap,
					dcpu_irq_handler, IRQ_TYPE_LEVEL_HIGH,
					dev_name(dev), dcpu);
	if (ret) {
		dcpu_err("failed to request mbox_dcpu2ap irq\n");
		return ret;
	}
	disable_irq(dcpu->irqs.mbox_dcpu2ap);


	dcpu_info("register irq success\n");

	return ret;
}

static int dcpu_parse_dt(struct dcpu_device *dcpu)
{
	int ret = 0;
	struct device *dev;

	dev = dcpu->dev;
	ERR_OR_NULL_CHECK_MSG(dev->of_node, "driver doesn't support non-dt\n");

	if (ret < 0) {
		dcpu_err("driver failed to get reserved memory info\n");
		return -EINVAL;
	}

	ret = SAFE_CAL_COMMON(dcpu, regs_init, dcpu->dev);
	ERR_CHECK_MSG(ret, "driver failed to remap registers\n");

	ret = dcpu_register_irqs(dcpu);
	ERR_CHECK_MSG(ret, "driver failed to register irqs\n");

	ret = SAFE_CAL_SRAM(dcpu, acquire, dev);
	ERR_CHECK_MSG(ret, "driver failed to get sram info\n");

	return 0;
}

static int dcpu_probe(struct platform_device *pdev)
{
	struct device *dev;
	struct dcpu_device *dcpu;
	int ret = 0;

	dcpu_dbg("%s call\n", __func__);

	dev = &pdev->dev;
	dcpu = devm_kzalloc(dev, sizeof(struct dcpu_device), GFP_KERNEL);
	NULL_CHECK(dcpu);
	dcpu->dev = dev;

	dcpu->cal_ops = cal_mapping();

	ret = SAFE_CAL_COMMON(dcpu, check_ops, dcpu->cal_ops);
	ERR_CHECK_MSG(ret, "dcpu_cal_ops is null!! %d\n", ret);

	ret = dcpu_parse_dt(dcpu);
	if (ret < 0) {
		dcpu_err("driver failed to parse dt\n");
		return ret;
	}

	ret = dcpu_dbg_init(dcpu);
	ERR_CHECK_MSG(ret, "dcpu_dbg_init failed with ret %d\n", ret);

	ret = dcpu_dev_init(dcpu);
	ERR_CHECK_MSG(ret, "dcpu_dev_init failed with ret %d\n", ret);

	init_completion(&dcpu->boot_complete);
	init_completion(&dcpu->start_complete);
	init_completion(&dcpu->stop_complete);

	mutex_init(&dcpu->dcpu_lock);

	SAFE_CAL_PWR(dcpu, acquire, dcpu->dev);

	dcpu->state = DCPU_STATE_OFF;
	dcpu_info("%s is done. ret:%d\n", __func__, ret);

	platform_set_drvdata(pdev, dcpu);

	return 0;
}

static void dcpu_remove(struct platform_device *pdev)
{
	struct dcpu_device *dcpu = platform_get_drvdata(pdev);

	if (dcpu == NULL)
		return;

	SAFE_CAL_COMMON(dcpu, regs_deinit);

	dcpu_dbg("%s call\n", __func__);
}

static void dcpu_shutdown(struct platform_device *pdev)
{
	struct dcpu_device *dcpu = platform_get_drvdata(pdev);

	if (dcpu == NULL)
		return;

	SAFE_CAL_COMMON(dcpu, regs_deinit);
}

static int dcpu_suspend(struct device *dev)
{
	struct dcpu_device *dcpu = dev_get_drvdata(dev);

	dcpu_info("%s\n", __func__);
	NULL_CHECK(dcpu);
	device_set_wakeup_path(dev);

	return 0;
}

static int dcpu_resume(struct device *dev)
{
	struct dcpu_device *dcpu = dev_get_drvdata(dev);

	dcpu_info("%s\n", __func__);
	NULL_CHECK(dcpu);

	return 0;
}

static int dcpu_runtime_suspend(struct device *dev)
{
	struct dcpu_device *dcpu = dev_get_drvdata(dev);

	dcpu_info("%s\n", __func__);
	NULL_CHECK(dcpu);
	return 0;
}

static int dcpu_runtime_resume(struct device *dev)
{
	struct dcpu_device *dcpu = dev_get_drvdata(dev);

	dcpu_info("%s\n", __func__);
	NULL_CHECK(dcpu);
	return 0;
}

static const struct dev_pm_ops dcpu_pm_ops = {
	.runtime_suspend = dcpu_runtime_suspend,
	.runtime_resume = dcpu_runtime_resume,
	.suspend = dcpu_suspend,
	.resume = dcpu_resume,
};

static const struct of_device_id dcpu_of_match[] = {
	{ .compatible = "samsung,exynos-dcpu" },
	{},
};
MODULE_DEVICE_TABLE(of, dcpu_of_match);

static struct platform_driver dcpu_driver = {
	.probe		= dcpu_probe,
	.remove		= dcpu_remove,
	.shutdown	= dcpu_shutdown,
	/* TO DO */
	.driver = {
			.name = "exynos-dcpu",
			.of_match_table = dcpu_of_match,
			.pm = &dcpu_pm_ops,
	},
};

static int __init dcpu_init(void)
{
	int ret;

	dcpu_dbg("%s call\n", __func__);

	ret = platform_driver_register(&dcpu_driver);
	if (ret) {
		dcpu_err("failed to register dcpu driver\n");
		return ret;
	}

	dcpu_dbg("dcpu driver is registered\n");

	return 0;
}

static void __exit dcpu_exit(void)
{
	dcpu_dbg("%s call\n", __func__);

	platform_driver_unregister(&dcpu_driver);
	dcpu_info("dcpu driver is unregistered\n");
}

static int dcpu_start_ioctl(struct dcpu_device *dcpu, void __user *argp, uint8_t *buf, uint32_t size)
{
	return dcpu_start_proc(dcpu);
}

static int dcpu_stop_ioctl(struct dcpu_device *dcpu, void __user *argp, uint8_t *buf, uint32_t size)
{
	return dcpu_stop_proc(dcpu);
}

static int dcpu_power_on_ioctl(struct dcpu_device *dcpu, void __user *argp, uint8_t *buf, uint32_t size)
{
	return dcpu_power_on_proc(dcpu);
}

static int dcpu_power_off_ioctl(struct dcpu_device *dcpu, void __user *argp, uint8_t *buf, uint32_t size)
{
	return dcpu_power_off_proc(dcpu);
}

/*******************************************************
 ********************** Functions **********************
 *******************************************************/
static struct dcpu_ioctl_desc dcpu_ioctl_table[] = {
	DCPU_IOCTL_DEF(DCPU_IOCTL_PWR_ON, dcpu_power_on_ioctl, 0),
	DCPU_IOCTL_DEF(DCPU_IOCTL_PWR_OFF, dcpu_power_off_ioctl, 0),
	DCPU_IOCTL_DEF(DCPU_IOCTL_START, dcpu_start_ioctl, 0),
	DCPU_IOCTL_DEF(DCPU_IOCTL_STOP, dcpu_stop_ioctl, 0),
};

struct dcpu_ioctl_desc get_dcpu_ioctl_table(unsigned int nr)
{
	return dcpu_ioctl_table[nr];
}

module_init(dcpu_init);
module_exit(dcpu_exit);

MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("Exynos DCPU Driver");

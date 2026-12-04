/*
 * s2p-irq.c - Interrupt controller support for PMIC
 *
 * Copyright (C) 2024 Samsung Electronics Co.Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 *
 */

#include <linux/err.h>
#include <linux/irq.h>
#include <linux/interrupt.h>
#include <linux/of_irq.h>
#include <linux/gpio.h>
#include <linux/pmic/s2p.h>
#include <linux/input.h>

static struct s2p_irq_handler_ops irq_handler_ops[S2P_PMIC_NUM];

static void s2p_read_vgpio_rx_monitor(struct s2p_irq_dev *idev)
{
	uint32_t val = 0, i = 0;

	for (i = 0; i < idev->vgi_cnt; i++) {
		if (i % 4 == 0)
			val = readl(idev->vgi_rx[i >> 2]);

		*(idev->vgi_src + i) = val & 0x0F;
		val = (val >> 8);
	}
}

static void s2p_enable_irq(struct s2p_irq_dev *idev, bool en)
{
	if (en) {
		if (idev->intc0_ien_set >= 0)
			writel(idev->intc0_ien_set_val, idev->sysreg_vgpio2ap_intc0_ien_set);

		if (idev->intc1_ien_set >= 0)
			writel(idev->intc1_ien_set_val, idev->sysreg_vgpio2ap_intc1_ien_set);
	} else {
		if (idev->intc0_ien_clr >= 0)
			writel(idev->intc0_ien_set_val, idev->sysreg_vgpio2ap_intc0_ien_clr);

		if (idev->intc1_ien_clr >= 0)
			writel(idev->intc1_ien_set_val, idev->sysreg_vgpio2ap_intc1_ien_clr);
	}
}

static void s2p_clear_sysreg(struct s2p_irq_dev *idev)
{
	uint32_t val = 0;

	if (idev->intc0_ipend >= 0) {
		/* Clear interrupt pending bit (to AP GRP0) */
		val = readl(idev->sysreg_vgpio2ap_intc0_ipend);
		writel(val, idev->sysreg_vgpio2ap_intc0_ipend);

		/* Clear interrupt pending bit (to PMU GRP0) */
		val = readl(idev->sysreg_vgpio2pmu_intc0_ipend);
		writel(val, idev->sysreg_vgpio2pmu_intc0_ipend);
	}

	if (idev->intc1_ipend >= 0) {
		/* Clear interrupt pending bit (to AP GRP1) */
		val = readl(idev->sysreg_vgpio2ap_intc1_ipend);
		writel(val, idev->sysreg_vgpio2ap_intc1_ipend);

		/* Clear interrupt pending bit (to PMU GRP1) */
		val = readl(idev->sysreg_vgpio2pmu_intc1_ipend);
		writel(val, idev->sysreg_vgpio2pmu_intc1_ipend);
	}
}

static irqreturn_t s2p_irq_thread(int irq, void *data)
{
	struct s2p_irq_dev *idev = data;
	uint32_t i = 0;

	s2p_read_vgpio_rx_monitor(idev);
	s2p_enable_irq(idev, false);

	while (irq_handler_ops[i].dev) {
		if (irq_handler_ops[i].handler(irq_handler_ops[i].dev, idev->vgi_src))
			break;

		i++;
	}

	s2p_clear_sysreg(idev);
	s2p_enable_irq(idev, true);

	return IRQ_HANDLED;
}

static int s2p_set_vgpio_rx_monitor(struct s2p_irq_dev *idev)
{
	uint32_t i = 0;

	idev->vgi_rx_num = idev->vgi_cnt / 4 + 1;

	idev->vgi_rx = devm_kzalloc(idev->dev, sizeof(void __iomem *) * idev->vgi_rx_num, GFP_KERNEL);
	if (!idev->vgi_rx) {
		dev_err(idev->dev, "%s: fail to allocate vgi_rx\n", __func__);
		return -ENODEV;
	}

	for (i = 0; i < idev->vgi_rx_num; i++) {
		idev->vgi_rx[i] = ioremap(idev->spmi_master_pmic + idev->vgi_rx_0 + (i << 2), SZ_32);
		if (!idev->vgi_rx[i]) {
			dev_err(idev->dev, "%s: fail to allocate vgi_rx[%d]\n", __func__, i);
			return -EINVAL;
		}
	}

	return 0;
}

static int s2p_set_sysreg(struct s2p_irq_dev *idev)
{
	int ret = 0;

	if (idev->intc0_ipend >= 0) {
		idev->sysreg_vgpio2ap_intc0_ipend = ioremap(idev->intcomb_vgpio2ap + idev->intc0_ipend, SZ_32);
		if (!idev->sysreg_vgpio2ap_intc0_ipend) {
			dev_err(idev->dev, "%s: fail to allocate sysreg_vgpio2ap_intc0_ipend\n", __func__);
			ret = -EINVAL;
		}

		idev->sysreg_vgpio2pmu_intc0_ipend = ioremap(idev->intcomb_vgpio2pmu + idev->intc0_ipend, SZ_32);
		if (!idev->sysreg_vgpio2pmu_intc0_ipend) {
			dev_err(idev->dev, "%s: fail to allocate sysreg_vgpio2pmu_intc0_ipend\n", __func__);
			ret = -EINVAL;
		}
	}

	if (idev->intc0_ien_set >= 0) {
		idev->sysreg_vgpio2ap_intc0_ien_set = ioremap(idev->intcomb_vgpio2ap + idev->intc0_ien_set, SZ_32);
		if (!idev->sysreg_vgpio2ap_intc0_ien_set) {
			dev_err(idev->dev, "%s: fail to allocate sysreg_vgpio2ap_intc0_ien_set\n", __func__);
			ret = -EINVAL;
		}
	}

	if (idev->intc0_ien_clr >= 0) {
		idev->sysreg_vgpio2ap_intc0_ien_clr = ioremap(idev->intcomb_vgpio2ap + idev->intc0_ien_clr, SZ_32);
		if (!idev->sysreg_vgpio2ap_intc0_ien_clr) {
			dev_err(idev->dev, "%s: fail to allocate sysreg_vgpio2ap_intc0_ien_clr\n", __func__);
			ret = -EINVAL;
		}
	}

	if (idev->intc1_ipend >= 0) {
		idev->sysreg_vgpio2ap_intc1_ipend = ioremap(idev->intcomb_vgpio2ap + idev->intc1_ipend, SZ_32);
		if (!idev->sysreg_vgpio2ap_intc1_ipend) {
			dev_err(idev->dev, "%s: fail to allocate sysreg_vgpio2ap_intc1_ipend\n", __func__);
			ret = -EINVAL;
		}

		idev->sysreg_vgpio2pmu_intc1_ipend = ioremap(idev->intcomb_vgpio2pmu + idev->intc1_ipend, SZ_32);
		if (!idev->sysreg_vgpio2pmu_intc1_ipend) {
			dev_err(idev->dev, "%s: fail to allocate sysreg_vgpio2pmu_intc1_ipend\n", __func__);
			ret = -EINVAL;
		}
	}

	if (idev->intc1_ien_set >= 0) {
		idev->sysreg_vgpio2ap_intc1_ien_set = ioremap(idev->intcomb_vgpio2ap + idev->intc1_ien_set, SZ_32);
		if (!idev->sysreg_vgpio2ap_intc1_ien_set) {
			dev_err(idev->dev, "%s: fail to allocate sysreg_vgpio2ap_intc1_ien_set\n", __func__);
			ret = -EINVAL;
		}
	}

	if (idev->intc1_ien_clr >= 0) {
		idev->sysreg_vgpio2ap_intc1_ien_clr = ioremap(idev->intcomb_vgpio2ap + idev->intc1_ien_clr, SZ_32);
		if (!idev->sysreg_vgpio2ap_intc1_ien_clr) {
			dev_err(idev->dev, "%s: fail to allocate sysreg_vgpio2ap_intc1_ien_clr\n", __func__);
			ret = -EINVAL;
		}
	}

	return ret;
}

static int s2p_set_interrupt(struct s2p_irq_dev *idev)
{
	static char irq_name[32] = {0, };
	int ret = 0;

	if (idev->intc0_ien_set >= 0)
		writel(idev->intc0_ien_set_val, idev->sysreg_vgpio2ap_intc0_ien_set);

	if (idev->intc1_ien_set >= 0)
		writel(idev->intc1_ien_set_val, idev->sysreg_vgpio2ap_intc1_ien_set);

	/* Dynamic allocation for device name */
	snprintf(irq_name, sizeof(irq_name) - 1, "%s-irq@%s",
		 dev_driver_string(idev->dev), dev_name(idev->dev));

	ret = devm_request_threaded_irq(idev->dev, idev->irq, NULL, s2p_irq_thread,
					IRQF_ONESHOT, irq_name, idev);
	if (ret) {
		dev_err(idev->dev, "%s: Failed to request IRQ %d: %d\n", __func__, idev->irq, ret);
		return ret;
	}

	return 0;
}

int s2p_register_irq_handler(struct device *dev, void *handler)
{
	static uint32_t size = 0;

	if (!dev || !handler) {
		pr_err("[PMIC] %s: Check %s %s\n", __func__,
				dev ? "" : "dev", handler ? "" : "handler");
		return -ENODEV;
	}

	if (size >= S2P_PMIC_NUM) {
		dev_err(dev, "[PMIC] %s: Check irq_handler_ops size\n", __func__);
		return -ERANGE;
	}

	irq_handler_ops[size].dev = dev;
	irq_handler_ops[size++].handler = handler;

	dev_info(dev, "[PMIC] %s: Add %s irq handler (%d)\n", __func__, dev_name(dev), size);

	return size;
}
EXPORT_SYMBOL(s2p_register_irq_handler);

#if IS_ENABLED(CONFIG_OF)
static int of_s2p_irq_parse_dt(struct device *dev, struct s2p_irq_dev *idev)
{
	struct device_node *par_np = dev->parent->of_node;
	struct device_node *irq_np = NULL;
	uint32_t val = 0;
	int ret = 0;

	if (!par_np)
		return -ENODEV;

	ret = of_property_read_u32(par_np, "s2p,wakeup", &val);
	if (ret)
		return ret;
	idev->wakeup = !!val;

	irq_np = of_find_node_by_name(par_np, "s2p_irq");
	if (!irq_np) {
		dev_err(dev, "%s: could not find s2p_irq sub-node\n", __func__);
		return -EINVAL;
	};
	dev->of_node = irq_np;

	ret = of_property_read_u32(irq_np, "s2p,vgi_cnt", &val);
	if (ret)
		return -EINVAL;
	idev->vgi_cnt = val;

	ret = of_property_read_u32(irq_np, "sysreg,spmi_master_pmic", &val);
	if (ret)
		return -EINVAL;
	idev->spmi_master_pmic = val;

	ret = of_property_read_u32(irq_np, "sysreg,vgi_rx_0", &val);
	if (ret)
		return -EINVAL;
	idev->vgi_rx_0 = val;

	ret = of_property_read_u32(irq_np, "sysreg,intcomb_vgpio2ap", &val);
	if (ret)
		return -EINVAL;
	idev->intcomb_vgpio2ap = val;

	ret = of_property_read_u32(irq_np, "sysreg,intcomb_vgpio2pmu", &val);
	if (ret)
		return -EINVAL;
	idev->intcomb_vgpio2pmu = val;

	ret = of_property_read_u32(irq_np, "sysreg,intc0_ipend", &val);
	if (ret)
		return -EINVAL;
	idev->intc0_ipend = val;

	ret = of_property_read_s32(irq_np, "sysreg,intc0_ien_set", &val);
	if (ret)
		return -EINVAL;
	idev->intc0_ien_set = val;

	if (idev->intc0_ien_set >= 0) {
		ret = of_property_read_u32(irq_np, "intc0_ien_set_val", &val);
		if (ret)
			return -EINVAL;
		idev->intc0_ien_set_val = val;

		dev_info(dev, "[PMIC] %s: INTC0_IEN_SET(%#x) intc0_ien_set_val(%#x)\n",
				__func__, idev->intc0_ien_set, idev->intc0_ien_set_val);
	}

	ret = of_property_read_u32(irq_np, "sysreg,intc0_ien_clr", &val);
	if (ret)
		return -EINVAL;
	idev->intc0_ien_clr = val;

	if (idev->intc0_ien_clr >= 0)
		dev_info(dev, "[PMIC] %s: INTC0_IEN_CLR(%#x)\n", __func__, idev->intc0_ien_clr);

	ret = of_property_read_s32(irq_np, "sysreg,intc1_ien_set", &val);
	if (ret)
		return -EINVAL;
	idev->intc1_ien_set = val;

	if (idev->intc1_ien_set >= 0) {
		ret = of_property_read_u32(irq_np, "intc1_ien_set_val", &val);
		if (ret)
			return -EINVAL;
		idev->intc1_ien_set_val = val;

		dev_info(dev, "[PMIC] %s: INTC1_IEN_SET(%#x) intc1_ien_set_val(%#x)\n",
				__func__, idev->intc1_ien_set, idev->intc1_ien_set_val);
	}

	ret = of_property_read_u32(irq_np, "sysreg,intc1_ipend", &val);
	if (ret)
		return -EINVAL;
	idev->intc1_ipend = val;

	if (idev->intc1_ipend >= 0)
		dev_info(dev, "[PMIC] %s: INTC1_IPEND(%#x)\n", __func__, idev->intc1_ipend);

	ret = of_property_read_u32(irq_np, "sysreg,intc1_ien_clr", &val);
	if (ret)
		return -EINVAL;
	idev->intc1_ien_clr = val;

	if (idev->intc1_ien_clr >= 0)
		dev_info(dev, "[PMIC] %s: INTC1_IEN_CLR(%#x)\n", __func__, idev->intc1_ien_clr);

	dev_info(dev, "[PMIC] %s: vgi_cnt(%d) SPMI_MASTER_PMIC_AP(%#x) VGI_RX_0(%#x) VGPIO2AP(%#x) VGPIO2PMU(%#x) INTC0_IPEND(%#x)\n",
			__func__, idev->vgi_cnt,
			idev->spmi_master_pmic, idev->vgi_rx_0,
			idev->intcomb_vgpio2ap, idev->intcomb_vgpio2pmu, idev->intc0_ipend);

	return 0;
}
#else
static int of_s2p_irq_parse_dt(struct device *dev, struct s2p_irq_dev *idev)
{
	return 0;
}
#endif /* CONFIG_OF */

static int s2p_irq_probe(struct platform_device *pdev)
{
	struct s2p_irq_dev *idev = NULL;
	int ret = 0;

	dev_info(&pdev->dev, "[PMIC] %s: start\n", __func__);

	idev = devm_kzalloc(&pdev->dev, sizeof(struct s2p_irq_dev), GFP_KERNEL);
	if (!idev)
		return -ENODEV;

	ret = of_s2p_irq_parse_dt(&pdev->dev, idev);
	if (ret < 0) {
		dev_err(&pdev->dev, "%s: Failed to get device of node\n", __func__);
		return ret;
	}

	idev->vgi_src = devm_kzalloc(&pdev->dev, sizeof(uint8_t) * idev->vgi_cnt, GFP_KERNEL);
	if (!idev->vgi_src)
		return -ENODEV;

	idev->dev = &pdev->dev;
	idev->irq = irq_of_parse_and_map(idev->dev->of_node, 0);

	platform_set_drvdata(pdev, idev);

	ret = s2p_set_vgpio_rx_monitor(idev);
	if (ret < 0)
		return ret;

	ret = s2p_set_sysreg(idev);
	if (ret < 0)
		return ret;

	ret = s2p_set_interrupt(idev);
	if (ret)
		return ret;

	ret = device_init_wakeup(&pdev->dev, idev->wakeup);
	if (ret < 0) {
		dev_err(&pdev->dev, "%s: device_init_wakeup fail(%d)\n", __func__, ret);
	}

	dev_info(&pdev->dev, "[PMIC] %s: end\n", __func__);

	return 0;
}

static void s2p_irq_remove(struct platform_device *pdev)
{
	struct s2p_irq_dev *idev = platform_get_drvdata(pdev);
	uint32_t i = 0;

	if (idev->irq)
		free_irq(idev->irq, idev);

	for (i = 0; i < idev->vgi_rx_num; i++)
		iounmap(idev->vgi_rx[i]);

	if (idev->intc0_ipend >= 0) {
		iounmap(idev->sysreg_vgpio2ap_intc0_ipend);
		iounmap(idev->sysreg_vgpio2pmu_intc0_ipend);
	}

	if (idev->intc0_ien_set >= 0)
		iounmap(idev->sysreg_vgpio2ap_intc0_ien_set);

	if (idev->intc0_ien_clr >= 0)
		iounmap(idev->sysreg_vgpio2ap_intc0_ien_clr);

	if (idev->intc1_ipend >= 0) {
		iounmap(idev->sysreg_vgpio2ap_intc1_ipend);
		iounmap(idev->sysreg_vgpio2pmu_intc1_ipend);
	}

	if (idev->intc1_ien_set >= 0)
		iounmap(idev->sysreg_vgpio2ap_intc1_ien_set);

	if (idev->intc1_ien_clr >= 0)
		iounmap(idev->sysreg_vgpio2ap_intc1_ien_clr);
}

static const struct platform_device_id s2p_irq_device_id[] = {
	{ "s2p-irq", 0},
	{ },
};
MODULE_DEVICE_TABLE(platform, s2p_irq_device_id);

#if IS_ENABLED(CONFIG_PM)
static int s2p_irq_suspend(struct device *dev)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct s2p_irq_dev *idev = platform_get_drvdata(pdev);

	dev->power.must_resume = true;

	if (device_may_wakeup(dev))
		enable_irq_wake(idev->irq);

	disable_irq(idev->irq);

	return 0;
}

static int s2p_irq_resume(struct device *dev)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct s2p_irq_dev *idev = platform_get_drvdata(pdev);

	if (device_may_wakeup(dev))
		disable_irq_wake(idev->irq);

	enable_irq(idev->irq);

	return 0;
}
#else
#define s2p_irq_suspend	NULL
#define s2p_irq_resume NULL
#endif /* CONFIG_PM */

static const struct dev_pm_ops s2p_irq_pm = {
	.suspend_late = s2p_irq_suspend,
	.resume_early = s2p_irq_resume,
};

static struct platform_driver s2p_irq_driver = {
	.driver = {
		.name = "s2p-irq",
		.owner = THIS_MODULE,
#if IS_ENABLED(CONFIG_PM)
		.pm	= &s2p_irq_pm,
#endif /* CONFIG_PM */
		.suppress_bind_attrs = true,
	},
	.probe = s2p_irq_probe,
	.remove = s2p_irq_remove,
	.id_table = s2p_irq_device_id,
};
module_platform_driver(s2p_irq_driver);

/* Module information */
MODULE_AUTHOR("Samsung Electronics");
MODULE_DESCRIPTION("SAMSUNG S2P Irq Driver");
MODULE_LICENSE("GPL");

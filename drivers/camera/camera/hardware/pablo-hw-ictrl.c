// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/module.h>
#include <linux/of_platform.h>
#include <linux/of_irq.h>

#include "pablo-hw-ictrl.h"
#include "pablo-hw-api-ictrl.h"
#include "is-common-config.h"
#include "pablo-irq.h"

static struct pablo_ictrl_hw *ictrl_hw;

int pablo_ictrl_hw_open(struct is_hardware *hw)
{
	u32 i;

	if (IS_ERR_OR_NULL(ictrl_hw))
		return -ENODEV;

	ictrl_hw->hardware = hw;

	set_bit(HW_OPEN, &ictrl_hw->state);

	for (i = 0; i < ictrl_hw->irq_num; i++)
		pablo_set_affinity_irq(ictrl_hw->irq[i], true);

	return ictrl_hw_init(ictrl_hw);
}
EXPORT_SYMBOL_GPL(pablo_ictrl_hw_open);

int pablo_ictrl_hw_close(void)
{
	if (IS_ERR_OR_NULL(ictrl_hw))
		return -ENODEV;

	clear_bit(HW_OPEN, &ictrl_hw->state);

	return ictrl_hw_deinit(ictrl_hw);
}
EXPORT_SYMBOL_GPL(pablo_ictrl_hw_close);

static int pablo_ictrl_csub_add(struct device_node *np, struct pablo_ictrl_csub *ictrl)
{
	struct device *dev;
	struct platform_device *pdev;
	struct resource *res;
	const char *node_name;
	struct device_node *pcc_node;
	struct platform_device *pdev_pcc;
	struct resource *pcc_res;
	int ret = 0;

	if (!np || !ictrl)
		return -ENODEV;

	pdev = of_find_device_by_node(np);
	if (!pdev)
		return -ENODEV;

	dev = &pdev->dev;
	node_name = of_get_property(np, "ictrl-name", NULL);
	if (!node_name) {
		dev_err(dev, "node name not found\n");
		return -ENODEV;
	}

	ictrl->name = kstrdup_const(node_name, GFP_KERNEL);
	if (!ictrl->name)
		return -ENOMEM;

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res) {
		dev_err(dev, "failed to get base_addr\n");
		ret = -ENODEV;
		goto err_get_resource;
	}

	ictrl->phys_addr = res->start;
	ictrl->base = devm_ioremap(dev, res->start, resource_size(res));
	if (!ictrl->base) {
		dev_err(dev, "failed to get & ioremap for ictrl control %pR\n", res);
		ret = PTR_ERR(ictrl->base);
		goto err_ioremap;
	}

	pcc_node = of_parse_phandle(np, "pcc", 0);
	if (!pcc_node) {
		dev_err(dev, "pcc_node not found\n");
		goto err_find_pcc;
	}

	pdev_pcc = of_find_device_by_node(pcc_node);
	if (!pdev_pcc) {
		dev_err(dev, "pdev_pcc not found\n");
		goto err_find_pcc;
	}

	pcc_res = platform_get_resource(pdev_pcc, IORESOURCE_MEM, 0);
	if (!pcc_res) {
		dev_err(dev, "failed to get pcc base_addr\n");
		goto err_find_pcc;
	}

	ictrl->pcc_addr = pcc_res->start;
	ictrl->dev = dev;
	ictrl->ops = ictrl_csub_get_ops();

	ret = of_property_read_u32(np, "csub-num", &ictrl->csub_num);
	if (ret)
		probe_warn(
			"csub-num read is fail(%d). Interrupt may not work depending on ictrl version.",
			ret);

	dev_info(dev, "registered %s - %s\n", pdev->name, node_name);

	return 0;

err_find_pcc:
	if (ictrl->base)
		devm_iounmap(ictrl->dev, ictrl->base);
err_ioremap:
err_get_resource:
	kfree_const(ictrl->name);

	return ret;
}

static void pablo_ictrl_csub_remove(struct pablo_ictrl_csub *ictrl)
{
	if (ictrl->base)
		devm_iounmap(ictrl->dev, ictrl->base);

	kfree_const(ictrl->name);
}

static int pablo_ictrl_all_csub_add(struct pablo_ictrl_hw *hw)
{
	int i = 0, ret;
	struct of_phandle_iterator iter;
	struct device_node *node;

	node = hw->dev->of_node;
	of_for_each_phandle(&iter, ret, node, "ictrls", NULL, 0) {
		ret = pablo_ictrl_csub_add(iter.node, &hw->ictrls[i++]);
		if (ret)
			goto err_csub_add;
	}

	return 0;

err_csub_add:
	while (--i >= 0)
		pablo_ictrl_csub_remove(&hw->ictrls[i]);

	return ret;
}

static void pablo_ictrl_all_csub_remove(struct pablo_ictrl_hw *hw)
{
	int i;

	for (i = 0; i < hw->ictrl_num; i++)
		pablo_ictrl_csub_remove(&hw->ictrls[i]);
}

static void fs_handler(struct is_hw_ip *hw_ip, u32 instance, u32 fcount, u32 status)
{
	atomic_add(hw_ip->num_buffers, &hw_ip->count.fs);
	CALL_HW_OPS(hw_ip, frame_start, hw_ip, instance);

	CALL_HWIP_OPS(hw_ip, ictrl_isr_handler, PABLO_INT_FRAME_START);
}

static void fe_handler(struct is_hw_ip *hw_ip, u32 instance, u32 fcount, u32 status)
{
	atomic_add(1, &hw_ip->count.fe);
	CALL_HW_OPS(hw_ip, frame_done, hw_ip, NULL, -1, IS_HW_CORE_END, IS_SHOT_SUCCESS, true);

	atomic_set(&hw_ip->status.Vvalid, V_BLANK);
	if (atomic_read(&hw_ip->count.fs) < atomic_read(&hw_ip->count.fe))
		mswarn_hw("fs(%d), fe(%d), status(0x%x)", instance, hw_ip,
			  atomic_read(&hw_ip->count.fs), atomic_read(&hw_ip->count.fe), status);

	wake_up(&hw_ip->status.wait_queue);

	CALL_HWIP_OPS(hw_ip, ictrl_isr_handler, PABLO_INT_FRAME_END);
}

static void sd_handler(struct is_hw_ip *hw_ip, u32 instance, u32 fcount, u32 status)
{
	CALL_HWIP_OPS(hw_ip, ictrl_isr_handler, PABLO_INT_SETTING_DONE);
}

static void err0_handler(struct is_hw_ip *hw_ip, u32 instance, u32 fcount, u32 status)
{
	msinfo_hw("[F:%d] Ocurred error interrupt0 status(0x%x)\n", instance, hw_ip, fcount,
		  status);
	CALL_HWIP_OPS(hw_ip, dump_regs, instance, fcount, NULL, 0, IS_REG_DUMP_CR);
}

static void err1_handler(struct is_hw_ip *hw_ip, u32 instance, u32 fcount, u32 status)
{
	msinfo_hw("[F:%d] Ocurred error interrupt1 status(0x%x)\n", instance, hw_ip, fcount,
		  status);
	CALL_HWIP_OPS(hw_ip, dump_regs, instance, fcount, NULL, 0, IS_REG_DUMP_CR);
}

static struct is_hw_ip *ictrl_get_hw_ip(struct pablo_ictrl_csub *ictrl_csub, u32 *instance,
					u32 *fcount, u32 id, u32 status)
{
	struct is_hw_ip *hw_ip;

	if (!ictrl_csub) {
		err_hw("ictrl_csub is null\n");
		return NULL;
	}

	hw_ip = ictrl_csub->hw_ip;

	if (!hw_ip) {
		err_hw("%s hw_ip is null\n", ictrl_csub->name);
		return NULL;
	}

	*instance = atomic_read(&hw_ip->instance);
	*fcount = atomic_read(&hw_ip->fcount);

	if (!test_bit(HW_OPEN, &hw_ip->state)) {
		mserr_hw("invalid interrupt%d: 0x%x", *instance, hw_ip, id, status);
		return NULL;
	}

	if (test_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag)) {
		mserr_hw("During recovery : invalid interrupt%d", *instance, hw_ip, id);
		return NULL;
	}

	if (!test_bit(HW_RUN, &hw_ip->state)) {
		mserr_hw("HW disabled!! interrupt%d(0x%x)", *instance, hw_ip, id, status);
		return NULL;
	}

	return hw_ip;
}

static void check_and_int(u32 id, u32 grp_enable, u32 status)
{
	struct is_hw_ip *hw_ip;
	struct pablo_ictrl_csub *ictrl_csub;
	u32 csub_num, instance, fcount;
	bool first_iteration;

	if (IS_INT0(id)) {
		if (ictrl_hw_is_occurred(status, INT_FRAME_START)) {
			first_iteration = true;
			for_each_set_bit(csub_num, (const ulong *)&grp_enable, ICTRL_CSUB_IP_MAX) {
				ictrl_csub = ictrl_get_csub_with_csub_num(ictrl_hw, csub_num);
				hw_ip = ictrl_get_hw_ip(ictrl_csub, &instance, &fcount, id, status);
				if (hw_ip) {
					if (first_iteration) {
						CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, fcount,
							    DEBUG_POINT_FRAME_START);
						mdbg_hw(2, "[ICTRL][F%d] GRP F.S\n", instance,
							fcount);
						first_iteration = false;
					}
					fs_handler(hw_ip, instance, fcount, status);
				}
			}
		}

		if (ictrl_hw_is_occurred(status, INT_FRAME_END)) {
			first_iteration = true;
			for_each_set_bit(csub_num, (const ulong *)&grp_enable, ICTRL_CSUB_IP_MAX) {
				ictrl_csub = ictrl_get_csub_with_csub_num(ictrl_hw, csub_num);
				hw_ip = ictrl_get_hw_ip(ictrl_csub, &instance, &fcount, id, status);
				if (hw_ip) {
					if (first_iteration) {
						CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, fcount,
							    DEBUG_POINT_FRAME_END);
						mdbg_hw(2, "[ICTRL][F%d] GRP F.E\n", instance,
							fcount);
						first_iteration = false;
					}
					fe_handler(hw_ip, instance, fcount, status);
				}
			}
		}

		if (ictrl_hw_is_occurred(status, INT_SETTING_DONE)) {
			first_iteration = true;
			for_each_set_bit(csub_num, (const ulong *)&grp_enable, ICTRL_CSUB_IP_MAX) {
				ictrl_csub = ictrl_get_csub_with_csub_num(ictrl_hw, csub_num);
				hw_ip = ictrl_get_hw_ip(ictrl_csub, &instance, &fcount, id, status);
				if (hw_ip) {
					if (first_iteration) {
						CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, fcount,
							    DEBUG_POINT_SETTING_DONE);
						first_iteration = false;
					}
					sd_handler(hw_ip, instance, fcount, status);
				}
			}
		}
	}
}

static void check_or_int(u32 id, u32 grp_enable, u32 status)
{
	struct is_hw_ip *hw_ip;
	struct pablo_ictrl_csub *ictrl_csub;
	u32 csub_num, csub_int_id, csub_status, instance, fcount;

	for_each_set_bit(csub_num, (const ulong *)&grp_enable, ICTRL_CSUB_IP_MAX) {
		ictrl_csub = ictrl_get_csub_with_csub_num(ictrl_hw, csub_num);
		/* check csub int status and clear */
		csub_int_id = IS_INT0(id) ? ICTRL_GRP_INT_0 : ICTRL_GRP_INT_1;
		csub_status = ictrl_get_csub_int_status(ictrl_csub, csub_int_id, true, status);

		if (IS_INT0(id)) {
			if (ictrl_hw_is_occurred(csub_status, INT_FRAME_START)) {
				hw_ip = ictrl_get_hw_ip(ictrl_csub, &instance, &fcount, id, status);
				if (hw_ip) {
					CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, fcount,
						    DEBUG_POINT_FRAME_START);
					msdbg_hw(2, "[F%d]F.S\n", instance, hw_ip, fcount);
					fs_handler(hw_ip, instance, fcount, status);
				}
			}

			if (ictrl_hw_is_occurred(csub_status, INT_FRAME_END)) {
				hw_ip = ictrl_get_hw_ip(ictrl_csub, &instance, &fcount, id, status);
				if (hw_ip) {
					CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, fcount,
						    DEBUG_POINT_FRAME_END);
					msdbg_hw(2, "[F%d]F.E\n", instance, hw_ip, fcount);
					fe_handler(hw_ip, instance, fcount, status);
				}
			}

			if (ictrl_hw_is_occurred(csub_status, INT_SETTING_DONE)) {
				hw_ip = ictrl_get_hw_ip(ictrl_csub, &instance, &fcount, id, status);
				if (hw_ip) {
					CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, fcount,
						    DEBUG_POINT_SETTING_DONE);
					sd_handler(hw_ip, instance, fcount, status);
				}
			}

			if (ictrl_hw_is_occurred(csub_status, INT_ERR0)) {
				hw_ip = ictrl_get_hw_ip(ictrl_csub, &instance, &fcount, id, status);
				if (hw_ip)
					err0_handler(hw_ip, instance, fcount, status);
			}
		} else {
			if (ictrl_hw_is_occurred(csub_status, INT_ERR1)) {
				hw_ip = ictrl_get_hw_ip(ictrl_csub, &instance, &fcount, id, status);
				if (hw_ip)
					err1_handler(hw_ip, instance, fcount, status);
			}
		}
	}
}

static irqreturn_t pablo_ictrl_isr(int irq, void *ctx)
{
	u32 status, grp_enable, grp_type, and_status, or_status;
	u32 irq_id = ICTRL_IRQ_GROUP_A_0;

	while (irq_id < ICTRL_IRQ_SRC_MAX) {
		if (ictrl_hw->irq[irq_id] == irq)
			break;
		irq_id++;
	}

	if (irq_id >= ICTRL_IRQ_SRC_MAX) {
		warn_hw("[ICTRL] unknown irq %d\n", irq);
		return IRQ_HANDLED;
	}

	if (!test_bit(HW_OPEN, &ictrl_hw->state)) {
		warn_hw("[ICTRL] invalid interrupt%d after ictrl close", irq);
		return IRQ_HANDLED;
	}

	status = ictrl_get_grp_int_status(ictrl_hw, irq_id, &grp_enable, &grp_type);

	and_status = status & grp_type;
	or_status = status & ~grp_type;

	dbg_hw(2,
	       "[ICTRL] interrupt GRP_%c_INT%d status(0x%x) and_status(0x%x) or_status(0x%x) grp_enable(0x%x)\n",
	       'A' + irq_id / 2, irq_id % 2, status, and_status, or_status, grp_enable);

	if (and_status)
		check_and_int(irq_id, grp_enable, and_status);

	if (or_status)
		check_or_int(irq_id, grp_enable, or_status);

	ictrl_set_grp_int_clear(ictrl_hw, irq_id, status);

	return IRQ_HANDLED;
}

static int of_get_irq_count(struct device_node *dev)
{
	struct of_phandle_args irq;
	int nr = 0;

	while (of_irq_parse_one(dev, nr, &irq) == 0)
		nr++;

	return nr;
}

static int pablo_ictrl_hw_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *node;
	struct pablo_ictrl_hw *hw;
	struct resource *res;
	const char *node_name;
	int ictrl_num, ret, i = 0;
	size_t name_len;

	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "ictrl_core");
	if (!res)
		return -ENODEV;

	node = dev->of_node;
	ictrl_num = of_count_phandle_with_args(node, "ictrls", NULL);
	if (ictrl_num <= 0) {
		dev_err(dev, "there are no ictrls, ret(%d)\n", ictrl_num);
		return -ENODEV;
	}

	hw = devm_kzalloc(
		dev, sizeof(struct pablo_ictrl_hw) + sizeof(struct pablo_ictrl_csub) * ictrl_num,
		GFP_KERNEL);
	if (!hw)
		return -ENOMEM;

	hw->dev = dev;
	hw->ictrl_num = ictrl_num;

	hw->base = devm_ioremap(dev, res->start, resource_size(res));
	if (!hw->base) {
		dev_err(dev, "failed to get & ioremap for ictrl control %pR\n", res);
		ret = PTR_ERR(hw->base);
		goto err_get_resource;
	}

	hw->irq_num = of_get_irq_count(pdev->dev.of_node);

	if (hw->irq_num > ICTRL_IRQ_SRC_MAX) {
		dev_err(dev, "the ICTRL IRQ num(%d) from the DTS exceeds the max(%d).", hw->irq_num,
			ICTRL_IRQ_SRC_MAX);
		ret = -EINVAL;
		goto err_req_int;
	}

	for (i = 0; i < hw->irq_num; i++) {
		hw->irq[i] = platform_get_irq(pdev, i);
		if (hw->irq[i] < 0) {
			dev_err(dev, "fail(%d) in platform_get_irq(%d)\n", hw->irq[i], i);
			ret = hw->irq[i];
			goto err_req_int;
		}

		name_len = sizeof(hw->irq_name[i]);
		snprintf(hw->irq_name[i], name_len, "%s-%d", "ictrl", i);
		ret = pablo_request_irq(hw->irq[i], pablo_ictrl_isr, hw->irq_name[i], IRQF_SHARED,
					hw);

		if (ret) {
			dev_err(dev, "failed to request INT1(%d): %d\n", hw->irq[i], ret);
			goto err_req_int;
		}
	}

	/* sysreg */
	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "ictrl_sysreg");
	if (res) {
		hw->sysreg_base = devm_ioremap(dev, res->start, resource_size(res));
		if (!hw->sysreg_base) {
			dev_err(dev, "failed to get & ioremap for ictrl control %pR\n", res);
			ret = PTR_ERR(hw->sysreg_base);
			goto err_get_resource_sysreg;
		};
	}

	node_name = of_get_property(node, "ictrl-name", NULL);
	if (!node_name) {
		ret = -ENODEV;
		goto err_get_property;
	}
	hw->name = kstrdup_const(node_name, GFP_KERNEL);
	if (!hw->name) {
		ret = -ENOMEM;
		goto err_dup_str;
	}

	ret = pablo_ictrl_all_csub_add(hw);
	if (ret)
		goto err_all_csub_add;

	ictrl_hw = hw;
	platform_set_drvdata(pdev, ictrl_hw);

	ret = ictrl_init_debug_info();
	if (ret)
		goto err_init_debug_info;

	dev_info(dev, "done\n");

	return 0;

err_init_debug_info:
	platform_set_drvdata(pdev, NULL);
err_all_csub_add:
err_dup_str:
	kfree_const(hw->name);
err_get_property:
	devm_iounmap(dev, hw->sysreg_base);
err_get_resource_sysreg:
	devm_iounmap(dev, hw->base);
err_req_int:
	while (i-- > 0)
		pablo_free_irq(hw->irq[i], hw);
err_get_resource:
	devm_kfree(dev, hw);
	dev_err(dev, "%s error %d\n", __func__, ret);

	return ret;
}

PKV_DEFINE_PLATFORM_DRIVER_REMOVE(pablo_ictrl_hw_remove)
{
	struct device *dev = &pdev->dev;
	struct pablo_ictrl_hw *hw;
	u32 i;

	hw = (struct pablo_ictrl_hw *)platform_get_drvdata(pdev);
	if (hw) {
		for (i = 0; i < hw->irq_num; i++)
			pablo_free_irq(hw->irq[i], hw);

		pablo_ictrl_all_csub_remove(hw);
		kfree_const(hw->name);
		if (hw->sysreg_base)
			devm_iounmap(dev, hw->sysreg_base);

		devm_iounmap(dev, hw->base);
		devm_kfree(dev, hw);
		platform_set_drvdata(pdev, NULL);
	} else {
		dev_err(dev, "failed to get ictrl hw\n");
	}

	pkv_platform_driver_remove_return;
}

struct pablo_ictrl_csub *pablo_ictrl_csub_get(struct pmio_config *cfg)
{
	struct pablo_ictrl_csub *ictrl;
	u32 i, hw_slot;
	struct is_hw_ip *hw_ip;

	if (IS_ERR_OR_NULL(ictrl_hw)) {
		pr_err("%s ictrl_hw is NULL!\n", __func__);
		return NULL;
	}

	if (!cfg || !cfg->phys_base) {
		pr_err("%s pcc_cfg is invalid\n", __func__);
		return NULL;
	}

	for (i = 0; i < ictrl_hw->ictrl_num; i++) {
		ictrl = &ictrl_hw->ictrls[i];

		if (ictrl->pcc_addr == cfg->phys_base) {
			ictrl->ictrl_hw = ictrl_hw;

			for (hw_slot = 0; hw_slot < HW_SLOT_MAX; hw_slot++) {
				hw_ip = &(ictrl_hw->hardware->hw_ip[hw_slot]);
				if (hw_ip->regs_start[REG_SETA] == ictrl->pcc_addr) {
					ictrl->hw_ip = hw_ip;
					return ictrl;
				}
			}
		}
	}

	pr_warn("failed to find ictrl csub for 0x%08x\n", (u32)cfg->phys_base);

	return NULL;
}

int pablo_ictrl_csub_init(struct pablo_ictrl_csub *ictrl)
{
	return ictrl_csub_init(ictrl);
}
KUNIT_EXPORT_SYMBOL(pablo_ictrl_csub_init);

void pablo_ictrl_csub_deinit(struct pablo_ictrl_csub *ictrl)
{
	ictrl_csub_deinit(ictrl);
}
KUNIT_EXPORT_SYMBOL(pablo_ictrl_csub_deinit);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
static void pablo_ictrl_hw_set(struct pablo_ictrl_hw *hw)
{
	ictrl_hw = hw;
}

static struct pablo_ictrl_hw *pablo_ictrl_hw_get(void)
{
	return ictrl_hw;
}

static struct pablo_kunit_ictrl_func pablo_kunit_ictrl_test = {
	.pablo_ictrl_hw_set = pablo_ictrl_hw_set,
	.pablo_ictrl_hw_get = pablo_ictrl_hw_get,
	.check_and_int = check_and_int,
	.check_or_int = check_or_int,
};

struct pablo_kunit_ictrl_func *pablo_kunit_get_ictrl_test(void)
{
	return &pablo_kunit_ictrl_test;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_ictrl_test);

#endif

static const struct of_device_id pablo_ictrl_hw_of_table[] = {
	{
		.name = "pablo_ictrl",
		.compatible = "samsung,pablo-ictrl",
	},
	{},
};
MODULE_DEVICE_TABLE(of, pablo_ictrl_hw_of_table);

static struct platform_driver pablo_ictrl_hw_driver = {
	.probe = pablo_ictrl_hw_probe,
	.remove = pablo_ictrl_hw_remove,
	.driver = {
		.name = "pablo_ictrl",
		.owner = THIS_MODULE,
		.of_match_table = pablo_ictrl_hw_of_table,
	},
};

struct platform_driver *pablo_ictrl_hw_get_driver(void)
{
	return &pablo_ictrl_hw_driver;
}
KUNIT_EXPORT_SYMBOL(pablo_ictrl_hw_get_driver);

#ifndef MODULE
static int __init pablo_ictrl_hw_init(void)
{
	int ret;

	ret = platform_driver_probe(&pablo_ictrl_hw_driver, pablo_ictrl_hw_probe);
	if (ret)
		pr_err("%s: platform_driver_probe failed(%d)", __func__, ret);

	return ret;
}
device_initcall_sync(pablo_ictrl_hw_init);
#endif

// SPDX-License-Identifier: GPL-2.0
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

#include <linux/pci.h>
#include <linux/slab.h>
#include "pablo-kunit-test-env.h"
#include "pablo-device-test.h"
#include "is-core.h"

static void _qemu_init(struct kunit *test)
{
	struct pablo_hw_kunit_test_ctx *tctx = (struct pablo_hw_kunit_test_ctx *)test->priv;

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, tctx);
	kunit_info(test, "Running QEMU-specific initialization.");

	tctx->on_device = false;
	tctx->test_addr = kunit_kzalloc(test, 0x10000, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, tctx->test_addr);
}

static void _real_device_init(struct kunit *test)
{
	struct pablo_hw_kunit_test_ctx *tctx = (struct pablo_hw_kunit_test_ctx *)test->priv;

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, tctx);
	kunit_info(test, "Running real device-specific initialization.");

	tctx->on_device = true;
	pablo_device_power_on();
}

static void _real_device_deinit(struct kunit *test)
{
	struct pablo_hw_kunit_test_ctx *tctx = (struct pablo_hw_kunit_test_ctx *)test->priv;

	if (tctx->hw_remove)
		tctx->hw_remove(&tctx->hw_ip);

	pablo_device_power_off();
}

static bool _is_running_in_qemu(void)
{
	const u32 qemu_pci_vendor_id = 0x1B36;
	struct pci_dev *dev = pci_get_device(PCI_ANY_ID, PCI_ANY_ID, NULL);

	while (dev != NULL) {
		if (dev->vendor == qemu_pci_vendor_id) {
			pr_info("Running in QEMU\n");
			return true;
		}

		dev = pci_get_device(PCI_ANY_ID, PCI_ANY_ID, dev);
	}
	pr_info("Not running in QEMU\n");
	return false;
}

static void __setup_hw_ip(struct kunit *test)
{
	int ret;
	struct is_interface *itf = NULL;
	struct is_hw_ip *hw_ip;
	struct is_hw_ip *org_hw_ip;
	struct pablo_hw_kunit_test_ctx *tctx = (struct pablo_hw_kunit_test_ctx *)test->priv;

	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, tctx);

	hw_ip = &tctx->hw_ip;
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, hw_ip);

	if (!hw_ip->id)
		return;

	hw_ip->hardware = &is_get_is_core()->hardware;

	org_hw_ip = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_ip, hw_ip->id);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, org_hw_ip);

	hw_ip->regs[REG_SETA] = (tctx->on_device) ? org_hw_ip->regs[REG_SETA] : tctx->test_addr;
	hw_ip->regs_start[REG_SETA] = org_hw_ip->regs_start[REG_SETA];
	hw_ip->regs_end[REG_SETA] = org_hw_ip->regs_end[REG_SETA];

	hw_ip->itfc = &tctx->itfc;
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, tctx->hw_probe);
	ret = tctx->hw_probe(hw_ip, itf, hw_ip->itfc, hw_ip->id, "");

	KUNIT_ASSERT_EQ(test, ret, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, tctx->hw_ip.pmio);

	snprintf(hw_ip->name, sizeof(hw_ip->pmio->name), hw_ip->pmio->name);
	hw_ip->state = 0;
}

void pablo_kunit_env_init(struct kunit *test)
{
	if (_is_running_in_qemu())
		_qemu_init(test);
	else
		_real_device_init(test);

	__setup_hw_ip(test);
}

void pablo_kunit_env_exit(struct kunit *test)
{
	struct pablo_hw_kunit_test_ctx *tctx = (struct pablo_hw_kunit_test_ctx *)test->priv;

	if (tctx->on_device)
		_real_device_deinit(test);

	kunit_kfree(test, tctx->test_addr);
	memset(tctx, 0, sizeof(*tctx));
}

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

#include <kunit/device.h>

#include "pablo-kunit-test.h"
#include "pablo-vps.h"
#include "pablo-hw-api-vps.h"
#include "pablo-hw-reg-vps-v1_0_0.h"

static struct camerapp_hw_api_vps_kunit_pkt_ctx {
	struct vps_dev vps;
	struct vps_ctx ctx;
	struct vps_mem vps_mem;
	struct resource rsc;
	struct is_priv_buf payload;
} pkt_ctx;

static void vps_hw_sfr_setting_kunit_test(struct kunit *test)
{
	int test_result;
	static struct iomem_info kunit_setting_list[] = {};

	test_result = vps_hw_sfr_setting(kunit_setting_list, 0);

	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void vps_hw_get_ver_kunit_test(struct kunit *test)
{
	int test_result;

	test_result = vps_hw_get_ver();

	KUNIT_EXPECT_EQ(test, test_result, IP_VERSION);
}

static void vps_hw_boot_kunit_test(struct kunit *test)
{
	int test_result;
	struct vps_dev *vps = &pkt_ctx.vps;

	vps_hw_boot(vps->pmio, 1);

	test_result = VPS_GET_R(vps->pmio, VPS_R_VCPU_BOOT);
	KUNIT_EXPECT_EQ(test, test_result, true);

	vps_hw_boot(vps->pmio, 0);

	test_result = VPS_GET_R(vps->pmio, VPS_R_VCPU_BOOT);
	KUNIT_EXPECT_EQ(test, test_result, false);
}

static void vps_hw_qch_enable_kunit_test(struct kunit *test)
{
	int test_result;
	struct vps_dev *vps = &pkt_ctx.vps;

	vps_hw_qch_enable(vps->pmio, false);

	test_result = VPS_GET_F(vps->pmio, VPS_R_VCPU_CTRL0, VPS_F_VCPU_IPCLKREQ_ON);
	test_result |= VPS_GET_F(vps->pmio, VPS_R_VCPU_CTRL0, VPS_F_VCPU_IPCLKREQ_ENABLE);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void vps_hw_disable_irq_kunit_test(struct kunit *test)
{
	int test_result;
	struct vps_dev *vps = &pkt_ctx.vps;

	vps_hw_disable_irq(vps->pmio, false);

	test_result = VPS_GET_F(vps->pmio, VPS_R_VCPU_CTRL0, VPS_F_VCPU_IPCLKREQ_ON);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void vps_hw_sfr_dump_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;

	vps_hw_dump_all_regs(vps->regs_base);
}

static void vps_hw_init_pmio_config_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct pmio_config *cfg = &vps->pmio_config;

	vps_hw_init_pmio_config(cfg);
	KUNIT_EXPECT_EQ(test, strncmp(cfg->name, "vps", strlen("vps")), 0);
}

static void vps_hw_get_mbox_hdr_kunit_test(struct kunit *test)
{
	int test_result;

	test_result = vps_hw_get_mbox_hdr();
	KUNIT_EXPECT_EQ(test, test_result, VPS_R_MBOX__FROM_HOST__TO_VCPU_0);
}

static void vps_hw_get_mbox_sfr_kunit_test(struct kunit *test)
{
	int test_result;

	test_result = vps_hw_get_mbox_sfr();
	KUNIT_EXPECT_EQ(test, test_result, VPS_R_INTREQ_MBOX_ENABLE__FROM_HOST);
}

static void vps_hw_get_fw_debug_kunit_test(struct kunit *test)
{
	int test_result;

	test_result = vps_hw_get_fw_debug();
	KUNIT_EXPECT_EQ(test, test_result, VPS_R_MBOX__FROM_HOST__TO_VCPU_32);
}

static void vps_hw_post_load_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_hw *vps_hw = vps->vps_hw;
	int test_result;

	test_result = vps_hw_post_load(vps_hw);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	test_result = VPS_GET_R(vps->pmio, VPS_R_VCPU_BOOT);
	KUNIT_EXPECT_EQ(test, test_result, 1);
}

static void vps_hw_load_vcpu_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_hw *vps_hw = vps->vps_hw;
	int test_result;

	test_result = vps_hw_load_vcpu(vps_hw);
	KUNIT_EXPECT_EQ(test, test_result, -ENOENT);
}

static void vps_hw_load_casip_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_hw *vps_hw = vps->vps_hw;
	int test_result;

	test_result = vps_hw_load_casip(vps_hw);
	KUNIT_EXPECT_EQ(test, test_result, -ENOENT);
}

static void vps_hw_power_down_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_hw *vps_hw = vps->vps_hw;
	int test_result;

	vps_hw_power_down(vps_hw);

	test_result = VPS_GET_R(vps->pmio, VPS_R_VCPU_BOOT);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void vps_hw_init_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct device *dev = vps->dev;
	struct vps_hw *vps_hw;

	vps_hw = vps_hw_init(dev);
	KUNIT_EXPECT_NOT_NULL(test, vps_hw);

	vps_hw_deinit(vps_hw);
}

static struct kunit_case camerapp_hw_api_vps_kunit_test_cases[] = {
	KUNIT_CASE(vps_hw_sfr_setting_kunit_test),
	KUNIT_CASE(vps_hw_get_ver_kunit_test),
	KUNIT_CASE(vps_hw_boot_kunit_test),
	KUNIT_CASE(vps_hw_qch_enable_kunit_test),
	KUNIT_CASE(vps_hw_disable_irq_kunit_test),
	KUNIT_CASE(vps_hw_sfr_dump_kunit_test),
	KUNIT_CASE(vps_hw_init_pmio_config_kunit_test),
	KUNIT_CASE(vps_hw_get_mbox_hdr_kunit_test),
	KUNIT_CASE(vps_hw_get_mbox_sfr_kunit_test),
	KUNIT_CASE(vps_hw_get_fw_debug_kunit_test),
	KUNIT_CASE(vps_hw_post_load_kunit_test),
	KUNIT_CASE(vps_hw_load_vcpu_kunit_test),
	KUNIT_CASE(vps_hw_load_casip_kunit_test),
	KUNIT_CASE(vps_hw_power_down_kunit_test),
	KUNIT_CASE(vps_hw_init_kunit_test),
	{},
};

static struct is_mem_ops pkt_mem_ops_ion = {
	.alloc = NULL,
};

static ulong pkt_kvaddr(struct is_priv_buf *pbuf)
{
	return 0;
}

static dma_addr_t pkt_dvaddr(struct is_priv_buf *pbuf)
{
	return 0;
}

static struct is_priv_buf_ops pkt_buf_ops = {
	.kvaddr = pkt_kvaddr,
	.dvaddr = pkt_dvaddr,
	.sync_for_device = NULL,
	.free = NULL,
};

static struct is_priv_buf *pkt_ion_alloc(void *ctx, size_t size, const char *heapname,
					 unsigned int flags)
{
	struct is_priv_buf *payload = &pkt_ctx.payload;

	payload->ops = &pkt_buf_ops;

	return payload;
}

static u32 __io_mem;
static void __io_write(u32 val, void __iomem *addr)
{
	__io_mem = val;
}

static u32 __io_read(void __iomem *addr)
{
	return __io_mem;
}

static inline void __iomem *__ioremap(phys_addr_t offset, size_t size)
{
	return &__io_mem;
}

static inline void __iounmap(void __iomem *addr)
{
}

static int camerapp_hw_api_vps_kunit_test_init(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct device *dev;
	struct vps_mem *vps_mem = &pkt_ctx.vps_mem;
	struct pablo_mmio *pmio;
	struct vps_hw *vps_hw;
	struct pmio_config *cfg = &vps->pmio_config;

	dev = kunit_device_register(test, "vps_hw_api_test_device");
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, dev);

	for (int i = 0; i < MBOX_MAX; i++) {
		vps->regs_base[i] = kunit_kzalloc(test, 0x10000, 0);
		KUNIT_ASSERT_NOT_ERR_OR_NULL(test, vps->regs_base[i]);
	}

	dev_set_drvdata(dev, vps);

	vps->dev = dev;
	vps->vps_mem = vps_mem;
	pkt_mem_ops_ion.alloc = pkt_ion_alloc;
	vps->vps_mem->mem.is_mem_ops = &pkt_mem_ops_ion;
	vps->vps_mem = vps_mem;

	vps->regs_rsc = &pkt_ctx.rsc;

	cfg->mmio_base = vps->regs_base[VCPU_REG_BASE];
	cfg->phys_base = vps->regs_rsc->start;

	vps_hw_init_pmio_config(cfg);

	pmio = pmio_init(NULL, NULL, cfg);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, pmio);

	vps->pmio = pmio;

	vps_set_sign_verify(false);
	vps_hw = vps_hw_init(vps->dev);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, vps_hw);

	vps_set_io_ops(__io_write, __io_read, __ioremap, __iounmap);

	vps_hw->vps_mem = vps->vps_mem;
	vps_hw->pmio = vps->pmio;
	vps_hw->regs_base = vps->regs_base[VCPU_REG_BASE];

	vps->vps_hw = vps_hw;

	return 0;
}

static void camerapp_hw_api_vps_kunit_test_exit(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_hw *vps_hw = vps->vps_hw;

	pmio_exit(vps->pmio);
	for (int i = 0; i < MBOX_MAX; i++)
		kunit_kfree(test, vps->regs_base[i]);

	vps_set_sign_verify(true);

	vps_hw_deinit(vps_hw);

	kunit_device_unregister(test, vps->dev);

	memset(&pkt_ctx, 0, sizeof(struct camerapp_hw_api_vps_kunit_pkt_ctx));
}

struct kunit_suite camerapp_hw_api_vps_kunit_test_suite = {
	.name = "pablo-hw-api-vps-v100-kunit-test",
	.init = camerapp_hw_api_vps_kunit_test_init,
	.exit = camerapp_hw_api_vps_kunit_test_exit,
	.test_cases = camerapp_hw_api_vps_kunit_test_cases,
};
define_pablo_kunit_test_suites(&camerapp_hw_api_vps_kunit_test_suite);

MODULE_LICENSE("GPL");

// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-kunit-test.h"
#include "pablo-hw-api-ictrl.h"
#include "pablo-hw-api-common-ctrl.h"
#include "sfr/pablo-sfr-ictrl-csub-v2_1.h"
#include "sfr/pablo-sfr-common-ctrl-v2_1.h"
#include "sfr/pablo-sfr-ictrl-v2_1.h"

#define ICTRL_TEST_PHYS_ADDRESS 0xA000
#define INTR0_FRAME_START_INT 0
#define INTR0_FRAME_END_INT 1
#define INT0_ID 0
#define INT1_ID 1

static struct pablo_hw_ictrl_test_ctx {
	struct pablo_ictrl_hw *ictrl_hw;
	struct pablo_ictrl_hw *ictrl_hw_orig;
	struct platform_device pdev;
	struct pablo_common_ctrl *hw_ip_pcc;
	struct pablo_common_ctrl hw_ip_pcc_mock;
	struct pablo_mmio *hw_ip_pcc_pmio;
	struct pmio_field *hw_ip_pcc_pmio_fields;
	struct pablo_common_ctrl_dbg_param_info dbg_param_info;
	struct is_hardware hw;
} test_ctx;

#define SET_CR(pmio, R, value)                                                                     \
	do {                                                                                       \
		u32 *addr = (u32 *)(pmio->mmio_base + R);                                          \
		*addr = value;                                                                     \
	} while (0)
#define GET_CR(pmio, R) (*(u32 *)(pmio->mmio_base + R))

/* Define testcases */
static void pablo_hw_api_ictrl_csub_init_kunit_test(struct kunit *test)
{
	int ret;

	ret = ictrl_csub_init(test_ctx.ictrl_hw->ictrls);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ictrl_csub_deinit(test_ctx.ictrl_hw->ictrls);
}

static void pablo_hw_api_ictrl_csub_enable_kunit_test(struct kunit *test)
{
	int ret;
	struct pablo_ictrl_csub *ictrl_csub = &test_ctx.ictrl_hw->ictrls[0];
	struct pablo_common_ctrl *pcc = test_ctx.hw_ip_pcc;
	struct pablo_common_ctrl_cfg cfg;

	cfg.int_en[0] = (1 << INTR0_FRAME_START_INT) | (1 << INTR0_FRAME_END_INT);
	cfg.int_en[1] = 0xff;
	cfg.int_en[2] = 0x1f;

	ret = CALL_PCC_OPS(pcc, enable, pcc, &cfg);
	KUNIT_EXPECT_EQ(test, ret, 0);

	KUNIT_EXPECT_EQ(test, GET_CR(pcc->pmio, CMN_CTRL_R_CMDQ_VHD_CONTROL), BIT_MASK(24));
	KUNIT_EXPECT_EQ(test, GET_CR(pcc->pmio, CMN_CTRL_R_C_LOADER_ENABLE), 1);
	KUNIT_EXPECT_EQ(test, GET_CR(pcc->pmio, CMN_CTRL_R_IP_APG_MODE), 3);

	KUNIT_EXPECT_EQ(test, GET_CR(ictrl_csub->pmio, ICTRL_R_CMDQ_ENABLE_OFFSET), 1);
	KUNIT_EXPECT_EQ(test, GET_CR(ictrl_csub->pmio, ICTRL_R_INT_REQ_INT0_ENABLE_OFFSET),
			cfg.int_en[0]);
	KUNIT_EXPECT_EQ(test, GET_CR(ictrl_csub->pmio, ICTRL_R_INT_REQ_INT1_ENABLE_OFFSET),
			cfg.int_en[1]);
	KUNIT_EXPECT_EQ(test, GET_CR(ictrl_csub->pmio, ICTRL_R_CMDQ_INT_ENABLE_OFFSET),
			cfg.int_en[2]);
	KUNIT_EXPECT_EQ(test, GET_CR(ictrl_csub->pmio, ICTRL_R_CMDQ_ENABLE_OFFSET), 1);

	CALL_PCC_OPS(pcc, disable, pcc);

	KUNIT_EXPECT_EQ(test, GET_CR(ictrl_csub->pmio, ICTRL_R_CMDQ_ENABLE_OFFSET), 0);
	KUNIT_EXPECT_EQ(test, GET_CR(pcc->pmio, CMN_CTRL_R_C_LOADER_ENABLE), 0);
	KUNIT_EXPECT_EQ(test, GET_CR(pcc->pmio, CMN_CTRL_R_CMDQ_VHD_CONTROL), 0);
}

static void pablo_hw_api_ictrl_reset_kunit_test(struct kunit *test)
{
	int ret;
	struct pablo_common_ctrl *pcc = test_ctx.hw_ip_pcc;

	ret = CALL_PCC_OPS(pcc, reset, pcc);
	KUNIT_ASSERT_EQ(test, ret, -ETIMEDOUT);
}

static void pablo_hw_api_ictrl_shot_cmd_kunit_test(struct kunit *test)
{
	int ret;
	struct pablo_ictrl_csub *ictrl_csub = &test_ctx.ictrl_hw->ictrls[0];
	struct pablo_common_ctrl *pcc = test_ctx.hw_ip_pcc;
	struct pablo_common_ctrl_cfg cfg = {0,};
	struct pablo_common_ctrl_frame_cfg frame_cfg = {0,};

	ret = CALL_PCC_OPS(pcc, enable, pcc, &cfg);
	KUNIT_EXPECT_EQ(test, ret, 0);

	frame_cfg.cmd.cl.base_addr = 0xffffffff0; /* 36bit */
	frame_cfg.cmd.cl.header_num = 0xfff;
	frame_cfg.cmd.set_mode = PCC_DMA_DIRECT;
	frame_cfg.cmd.fcount = 0xffff;
	frame_cfg.cmd.int_grp_en = 0xff;

	SET_CR(pcc->pmio, CMN_CTRL_R_CMDQ_ENABLE, 1);
	SET_CR(ictrl_csub->pmio, ICTRL_R_CMDQ_ENABLE_OFFSET, 1);

	ret = CALL_PCC_OPS(pcc, shot, pcc, &frame_cfg);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, GET_CR(ictrl_csub->pmio, ICTRL_R_QUE_CMD_H_OFFSET), 0xffffffff);
	KUNIT_EXPECT_EQ(test, GET_CR(ictrl_csub->pmio, ICTRL_R_QUE_CMD_M_OFFSET), 0x7fff1fff);
	KUNIT_EXPECT_EQ(test, GET_CR(ictrl_csub->pmio, ICTRL_R_QUE_CMD_L_OFFSET), 0x0ff);
	KUNIT_EXPECT_EQ(test, GET_CR(ictrl_csub->pmio, ICTRL_R_ADD_TO_QUEUE_0_OFFSET), 1);

	SET_CR(ictrl_csub->pmio, CMN_CTRL_R_CMDQ_QUE_CMD_H, 0);
	SET_CR(ictrl_csub->pmio, CMN_CTRL_R_CMDQ_QUE_CMD_M, 0);
	SET_CR(ictrl_csub->pmio, CMN_CTRL_R_CMDQ_QUE_CMD_L, 0);
	SET_CR(ictrl_csub->pmio, CMN_CTRL_R_CMDQ_ADD_TO_QUEUE_0, 0);

	CALL_PCC_OPS(pcc, disable, pcc);
}

static void pablo_hw_api_ictrl_get_int_status_kunit_test(struct kunit *test)
{
	u32 status;
	struct pablo_common_ctrl *pcc = test_ctx.hw_ip_pcc;

	status = CALL_PCC_OPS(pcc, get_int_status, pcc, INT0_ID, true);
	KUNIT_EXPECT_EQ(test, status, 0);

	status = CALL_PCC_OPS(pcc, get_int_status, pcc, INT1_ID, true);
	KUNIT_EXPECT_EQ(test, status, 0);
}

struct grp_int_cr_offset_map {
	u32 enable_cr;
	u32 status_cr;
	u32 clear_cr;

	u32 grp_enable_cr;
	u32 grp_type_cr;
};

#define DEFINE_INT_CR_MAP(group, irq_num)                                                          \
	[ICTRL_IRQ_GROUP_##group##_##irq_num] = {                                                  \
		.enable_cr = ICTRL_R_GROUP_##group##_INT_REQ_INT##irq_num##_ENABLE,                \
		.status_cr = ICTRL_R_GROUP_##group##_INT_REQ_INT##irq_num##_STATUS,                \
		.clear_cr = ICTRL_R_GROUP_##group##_INT_REQ_INT##irq_num##_CLEAR,                  \
		.grp_enable_cr = ICTRL_R_GROUP_##group##_INT_REQ_INT##irq_num##_GROUP_ENABLE,      \
		.grp_type_cr = ICTRL_R_GROUP_##group##_INT_REQ_INT##irq_num##_GROUP_TYPE,          \
	}

static const struct grp_int_cr_offset_map int_cr_offset_maps[ICTRL_IRQ_SRC_MAX] = {
	DEFINE_INT_CR_MAP(A, 0), DEFINE_INT_CR_MAP(A, 1), DEFINE_INT_CR_MAP(B, 0),
	DEFINE_INT_CR_MAP(B, 1), DEFINE_INT_CR_MAP(C, 0), DEFINE_INT_CR_MAP(C, 1),
	DEFINE_INT_CR_MAP(D, 0), DEFINE_INT_CR_MAP(D, 1), DEFINE_INT_CR_MAP(E, 0),
	DEFINE_INT_CR_MAP(E, 1),
};

static const unsigned long grouping_info[ICTRL_IRQ_SRC_MAX] = {
	[ICTRL_IRQ_GROUP_A_0] = BIT_MASK(ICTRL_CSUB_IP_MTNR0) | BIT_MASK(ICTRL_CSUB_IP_MTNR1) |
				BIT_MASK(ICTRL_CSUB_IP_MSNR) | BIT_MASK(ICTRL_CSUB_IP_YUVP) |
				BIT_MASK(ICTRL_CSUB_IP_MCSC),
	[ICTRL_IRQ_GROUP_A_1] = BIT_MASK(ICTRL_CSUB_IP_MTNR0) | BIT_MASK(ICTRL_CSUB_IP_MTNR1) |
				BIT_MASK(ICTRL_CSUB_IP_MSNR) | BIT_MASK(ICTRL_CSUB_IP_YUVP) |
				BIT_MASK(ICTRL_CSUB_IP_MCSC),
	[ICTRL_IRQ_GROUP_B_0] = 0,
	[ICTRL_IRQ_GROUP_B_1] = 0,
	[ICTRL_IRQ_GROUP_C_0] = 0,
	[ICTRL_IRQ_GROUP_C_1] = 0,
	[ICTRL_IRQ_GROUP_D_0] = 0,
	[ICTRL_IRQ_GROUP_D_1] = 0,
	[ICTRL_IRQ_GROUP_E_0] = 0,
	[ICTRL_IRQ_GROUP_E_1] = 0,
};

static void pablo_hw_api_ictrl_int_grp_enable(struct kunit *test)
{
	struct pablo_kunit_ictrl_api_func *fp = pablo_kunit_get_ictrl_api_test();
	struct pablo_mmio *pmio;
	u32 int_id, int_en, clear_mask, grp_type;

	pmio = test_ctx.ictrl_hw->pmio;

	int_en = 0x1F;

	test_ctx.ictrl_hw->ictrls[0].csub_num = ICTRL_CSUB_IP_MTNR0;
	test_ctx.ictrl_hw->ictrls[0].int_en[ICTRL_GRP_INT_0] = int_en;
	test_ctx.ictrl_hw->ictrls[0].int_en[ICTRL_GRP_INT_1] = int_en;


	fp->ictrl_int_grp_enable(test_ctx.ictrl_hw);

	/* INT0 */
	int_id = ICTRL_IRQ_GROUP_A_0;

	KUNIT_EXPECT_EQ(test, GET_CR(pmio, int_cr_offset_maps[int_id].grp_enable_cr), grouping_info[int_id]);
	KUNIT_EXPECT_EQ(test, GET_CR(pmio, int_cr_offset_maps[int_id].enable_cr), int_en);

	clear_mask = int_en ^ ICTRL_INT0_GRP_TYPE;
	grp_type = ICTRL_INT0_GRP_TYPE & (~clear_mask);
	KUNIT_EXPECT_EQ(test, GET_CR(pmio, int_cr_offset_maps[int_id].grp_type_cr), grp_type);

	/* INT1 */
	int_id = ICTRL_IRQ_GROUP_A_1;

	KUNIT_EXPECT_EQ(test, GET_CR(pmio, int_cr_offset_maps[int_id].grp_enable_cr), grouping_info[int_id]);
	KUNIT_EXPECT_EQ(test, GET_CR(pmio, int_cr_offset_maps[int_id].enable_cr), int_en);

	clear_mask = int_en ^ ICTRL_INT1_GRP_TYPE;
	grp_type = ICTRL_INT1_GRP_TYPE & (~clear_mask);
	KUNIT_EXPECT_EQ(test, GET_CR(pmio, int_cr_offset_maps[int_id].grp_type_cr), grp_type);

}

static struct kunit_case skip_pcc_setup_test_cases[] = {
	KUNIT_CASE(pablo_hw_api_ictrl_csub_init_kunit_test),
};

static struct kunit_case pablo_hw_api_ictrl_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_api_ictrl_csub_init_kunit_test),
	KUNIT_CASE(pablo_hw_api_ictrl_csub_enable_kunit_test),
	KUNIT_CASE(pablo_hw_api_ictrl_reset_kunit_test),
	KUNIT_CASE(pablo_hw_api_ictrl_shot_cmd_kunit_test),
	KUNIT_CASE(pablo_hw_api_ictrl_get_int_status_kunit_test),
	KUNIT_CASE(pablo_hw_api_ictrl_int_grp_enable),
	{},
};

static void pablo_hw_api_hw_ip_pcc_mock_setup(struct kunit *test)
{
	int ret;
	struct pmio_config pcfg;
	struct pablo_mmio *pmio;
	struct platform_driver *pdrv;
	struct platform_device *pdev = &test_ctx.pdev;
	struct pablo_common_ctrl *pcc;

	memset(&pcfg, 0, sizeof(struct pmio_config));

	pcfg.name = "PCC-MOCK";
	pcfg.mmio_base = kunit_kzalloc(test, 0x1000, 0);
	pcfg.cache_type = PMIO_CACHE_NONE;

	pcfg.max_register = CMN_CTRL_R_FREEZE_CORRUPTED_ENABLE;
	pcfg.num_reg_defaults_raw = (pcfg.max_register / PMIO_REG_STRIDE) + 1;
	pcfg.fields = cmn_ctrl_field_descs;
	pcfg.num_fields = ARRAY_SIZE(cmn_ctrl_field_descs);
	pcfg.phys_base = ICTRL_TEST_PHYS_ADDRESS;
	pmio = pmio_init(NULL, NULL, &pcfg);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, pmio);

	test_ctx.hw_ip_pcc_pmio = pmio;

	pdrv = pablo_common_ctrl_api_get_platform_driver_v2_1();
	pcc = &test_ctx.hw_ip_pcc_mock;
	pcc->dbg_param_info = &test_ctx.dbg_param_info;
	platform_set_drvdata(pdev, pcc);
	pdrv->probe(pdev);

	test_ctx.hw_ip_pcc = pcc;
	ret = CALL_PCC_HW_OPS(pcc, init, pcc, test_ctx.hw_ip_pcc_pmio, "PCC-KUNIT", PCC_M2M_APG,
			      NULL);
	KUNIT_ASSERT_EQ(test, ret, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, pcc->ictrl);
}

static void pablo_hw_api_hw_ip_pcc_mock_cleanup(struct kunit *test)
{
	struct pablo_common_ctrl *pcc = test_ctx.hw_ip_pcc;

	CALL_PCC_HW_OPS(pcc, deinit, pcc);

	if (test_ctx.hw_ip_pcc_pmio->mmio_base)
		kunit_kfree(test, test_ctx.hw_ip_pcc_pmio->mmio_base);

	if (test_ctx.hw_ip_pcc_pmio)
		pmio_exit(test_ctx.hw_ip_pcc_pmio);
}

static int pablo_hw_ictrl_skip_pcc_setup(struct kunit *test)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(skip_pcc_setup_test_cases); i++)
		if (!strcmp(test->name, skip_pcc_setup_test_cases[i].name))
			return 1;

	return 0;
}

static void pablo_hw_api_ictrl_mock_setup(struct kunit *test)
{
	int ret;
	struct pablo_kunit_ictrl_func *fp = pablo_kunit_get_ictrl_test();

	test_ctx.ictrl_hw = kunit_kzalloc(
		test, sizeof(struct pablo_ictrl_hw) + sizeof(struct pablo_ictrl_csub), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_ctx.ictrl_hw);

	test_ctx.ictrl_hw_orig = fp->pablo_ictrl_hw_get();
	test_ctx.ictrl_hw->name = "ICTRL_TOP";
	test_ctx.ictrl_hw->base = kunit_kzalloc(test, 0x800, GFP_KERNEL);
	test_ctx.ictrl_hw->sysreg_base = kunit_kzalloc(test, 0x4, GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_ctx.ictrl_hw->base);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_ctx.ictrl_hw->sysreg_base);
	test_ctx.ictrl_hw->ictrl_num = 1;
	test_ctx.ictrl_hw->ictrls[0].name = "ICTRL_CSUB1";
	test_ctx.ictrl_hw->ictrls[0].base = kunit_kzalloc(test, 0x800, GFP_KERNEL);
	test_ctx.ictrl_hw->ictrls[0].pcc_addr = ICTRL_TEST_PHYS_ADDRESS;
	test_ctx.ictrl_hw->ictrls[0].ops = ictrl_csub_get_ops();
	test_ctx.hw.hw_ip[0].regs_start[REG_SETA] = ICTRL_TEST_PHYS_ADDRESS;
	test_ctx.ictrl_hw->hardware = &test_ctx.hw;
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, test_ctx.ictrl_hw->ictrls[0].base);
	fp->pablo_ictrl_hw_set(test_ctx.ictrl_hw);

	ret = ictrl_hw_init(test_ctx.ictrl_hw);
	KUNIT_EXPECT_EQ(test, ret, 0);

	if (!pablo_hw_ictrl_skip_pcc_setup(test))
		pablo_hw_api_hw_ip_pcc_mock_setup(test);
}

static void pablo_hw_api_ictrl_mock_cleanup(struct kunit *test)
{
	int ret, i;
	struct pablo_kunit_ictrl_func *fp = pablo_kunit_get_ictrl_test();

	if (!pablo_hw_ictrl_skip_pcc_setup(test))
		pablo_hw_api_hw_ip_pcc_mock_cleanup(test);

	ret = ictrl_hw_deinit(test_ctx.ictrl_hw);
	KUNIT_EXPECT_EQ(test, ret, 0);

	for (i = 0; i < test_ctx.ictrl_hw->ictrl_num; i++)
		kunit_kfree(test, test_ctx.ictrl_hw->ictrls[i].base);

	kunit_kfree(test, test_ctx.ictrl_hw->sysreg_base);
	kunit_kfree(test, test_ctx.ictrl_hw->base);
	kunit_kfree(test, test_ctx.ictrl_hw);

	fp->pablo_ictrl_hw_set(test_ctx.ictrl_hw_orig);
}

static int pablo_hw_api_ictrl_kunit_test_init(struct kunit *test)
{
	memset(&test_ctx, 0, sizeof(test_ctx));

	pablo_hw_api_ictrl_mock_setup(test);

	return 0;
}

static void pablo_hw_api_ictrl_kunit_test_exit(struct kunit *test)
{
	pablo_hw_api_ictrl_mock_cleanup(test);
}

static struct kunit_suite pablo_hw_api_ictrl_kunit_test_suite = {
	.name = "pablo-hw-api-ictrl-v2_1-kunit-test",
	.init = pablo_hw_api_ictrl_kunit_test_init,
	.exit = pablo_hw_api_ictrl_kunit_test_exit,
	.test_cases = pablo_hw_api_ictrl_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_api_ictrl_kunit_test_suite);

MODULE_LICENSE("GPL");

// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#define pr_fmt(fmt) "[" KBUILD_MODNAME "] pablo-ictrl: " fmt

#include "pablo-hw-api-ictrl.h"
#include "is-hw-common-dma.h"
#include "pablo-hw-api-common-ctrl.h"
#include "sfr/pablo-sfr-ictrl-v2_1.h"
#include "sfr/pablo-sfr-ictrl-csub-v2_1.h"
#include "pablo-hw-debug.h"

#define ICTRL_TIMEOUT_USEC    1000000
#define ICTRL_CMDQ_BUSY_STATE (ICTRL_CMDQ_ACTIVE_CMD_POPPED | ICTRL_CMDQ_PRE_CONFIG)
#define ICTRL_INT_HIST_NUM    8

static const unsigned long grouping_info_multi[ICTRL_IRQ_SRC_MAX] = {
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

static const unsigned long grouping_info_single[ICTRL_IRQ_SRC_MAX] = {
	[ICTRL_IRQ_GROUP_A_0] = BIT_MASK(ICTRL_CSUB_IP_MTNR0),
	[ICTRL_IRQ_GROUP_A_1] = BIT_MASK(ICTRL_CSUB_IP_MTNR0),
	[ICTRL_IRQ_GROUP_B_0] = BIT_MASK(ICTRL_CSUB_IP_MTNR1),
	[ICTRL_IRQ_GROUP_B_1] = BIT_MASK(ICTRL_CSUB_IP_MTNR1),
	[ICTRL_IRQ_GROUP_C_0] = BIT_MASK(ICTRL_CSUB_IP_MSNR),
	[ICTRL_IRQ_GROUP_C_1] = BIT_MASK(ICTRL_CSUB_IP_MSNR),
	[ICTRL_IRQ_GROUP_D_0] = BIT_MASK(ICTRL_CSUB_IP_YUVP),
	[ICTRL_IRQ_GROUP_D_1] = BIT_MASK(ICTRL_CSUB_IP_YUVP),
	[ICTRL_IRQ_GROUP_E_0] = BIT_MASK(ICTRL_CSUB_IP_MCSC),
	[ICTRL_IRQ_GROUP_E_1] = BIT_MASK(ICTRL_CSUB_IP_MCSC),
};

static u32 group_types[ICTRL_IRQ_SRC_MAX];

struct int_cr_map {
	u32 int_cr_offset;
	u32 clr_cr_offset;
};

enum pablo_ictrl_int_id {
	ICTRL_INT_0 = PCC_INT_0,
	ICTRL_INT_1 = PCC_INT_1,
	ICTRL_CMDQ_INT = PCC_CMDQ_INT,
	ICTRL_INT_ID_NUM,
};

static const struct int_cr_map int_cr_maps[ICTRL_INT_ID_NUM] = {
	 [ICTRL_INT_0] = {
			 .int_cr_offset = ICTRL_R_INT_REQ_INT0_OFFSET,
			 .clr_cr_offset = ICTRL_R_INT_REQ_INT0_CLEAR_OFFSET,
		 },
	 [ICTRL_INT_1] = {
			 .int_cr_offset = ICTRL_R_INT_REQ_INT1_OFFSET,
			 .clr_cr_offset = ICTRL_R_INT_REQ_INT1_CLEAR_OFFSET,
		 },
	 [ICTRL_CMDQ_INT] = {
			 .int_cr_offset = ICTRL_R_CMDQ_INT_OFFSET,
			 .clr_cr_offset = ICTRL_R_CMDQ_INT_CLEAR_OFFSET,
		 },
};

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

struct ictrl_int_info {
	ulong bitmask;
	bool partial;
};

static struct ictrl_int_info int_mask[INT_TYPE_NUM] = {
	[INT_FRAME_START] = { BIT_MASK(ICTRL_INT0_FRAME_START_INT), false },
	[INT_FRAME_END] = { BIT_MASK(ICTRL_INT0_FRAME_END_INT), false },
	[INT_SETTING_DONE] = { BIT_MASK(ICTRL_INT0_SETTING_DONE_INT), false },
	[INT_ERR0] = { ICTRL_CSUB_INT0_ERR_MASK, true },
	[INT_ERR1] = { ICTRL_CSUB_INT1_ERR_MASK, true },
};

/* Performance monitor */
enum ictrl_perf_mon_map {
	ICTRL_PERF_MON_INT_DELAY_START = 0,
	ICTRL_PERF_MON_INT_DELAY_END = 1,
	ICTRL_PERF_MON_INT_DELAY_USER = 2,
	ICTRL_PERF_MON_PROCESS_PRE_CONFIG = 3,
	ICTRL_PERF_MON_PROCESS_FRAME = 4,
};

#define ICTRL_PERF_MON_MASK                                                                        \
	(BIT_MASK(ICTRL_PERF_MON_INT_DELAY_START) | BIT_MASK(ICTRL_PERF_MON_INT_DELAY_END) |       \
	 BIT_MASK(ICTRL_PERF_MON_PROCESS_PRE_CONFIG) | BIT_MASK(ICTRL_PERF_MON_PROCESS_FRAME))

#define CMDQ_IDLE	       0
#define CMDQ_ACTIVE_CMD_POPPED BIT_MASK(0)
#define CMDQ_PRE_CONFIG	       BIT_MASK(1)
#define CMDQ_PRE_START	       BIT_MASK(2)
#define CMDQ_FRAME	       BIT_MASK(3)
#define CMDQ_POST_FRAME	       BIT_MASK(4)
#define CMDQ_TURN_OFF	       BIT_MASK(5)

#define CMDQ_STATE_MATCH_STR(current, cmdq_state) (((current) & (cmdq_state)) ? #cmdq_state : "")

static struct pablo_hw_dbg_info *dbg_info;

static struct dbg_parser_info ictrl_dbg_parsers[ICTRL_DBG_TYPE_NUM] = {
	[ICTRL_DBG_DISABLE_HWAPG] = {
		"DISABLE_HWAPG",
		"",
		NULL,
	},
	[ICTRL_DBG_DISABLE_INT_GROUPING] = {
		"DISABLE_INT_GROUPING",
		"",
		NULL,
	},
};

static int ictrl_dbg_set(const char *val)
{
	return hw_dbg_set(val, dbg_info, ictrl_dbg_parsers, ICTRL_DBG_TYPE_NUM, "ICTRL");
}

static int ictrl_dbg_get(char *buffer, const size_t buf_size)
{
	return hw_dbg_get(buffer, buf_size, dbg_info, ictrl_dbg_parsers, ICTRL_DBG_TYPE_NUM,
			  "ICTRL");
}

static int ictrl_dbg_usage(char *buffer, const size_t buf_size)
{
	return hw_dbg_usage(buffer, buf_size, ictrl_dbg_parsers, ICTRL_DBG_TYPE_NUM,
			    "ictrl"); /*hw_name : Enter Small Character for Convenience*/
}

static int ictrl_dbg_is_enabled(int dbg_type)
{
	int ret;

	ret = hw_dbg_is_enabled(dbg_info, ICTRL_DBG_TYPE_NUM, dbg_type);

	if (ret == -EINVAL) {
		warn("[ICTRL] Try to Use Invalid DBG Type. DBG Type : %d.", dbg_type);
		return 0;
	}

	return ret;
}

static struct pablo_debug_param debug_ictrl = {
	.type = IS_DEBUG_PARAM_TYPE_STR,
	.ops.set = ictrl_dbg_set,
	.ops.get = ictrl_dbg_get,
	.ops.usage = ictrl_dbg_usage,
};

module_param_cb(debug_ictrl, &pablo_debug_param_ops, &debug_ictrl, 0644);

static void ictrl_hw_pmio_config(struct pablo_ictrl_hw *ictrl_hw, struct pmio_config *cfg)
{
	cfg->name = ictrl_hw->name;
	cfg->mmio_base = ictrl_hw->base;
	cfg->cache_type = PMIO_CACHE_FLAT;
	cfg->dma_addr_shift = LSB_BIT;
	cfg->volatile_table = &ictrl_volatile_ranges_table;

	cfg->max_register = ICTRL_R_GRAPH_C_OR_D_PERIODIC_CYCLE;
	cfg->num_reg_defaults_raw = (cfg->max_register / PMIO_REG_STRIDE) + 1;

	cfg->fields = ictrl_field_descs;
	cfg->num_fields = ARRAY_SIZE(ictrl_field_descs);
}

static int ictrl_hw_pmio_init(struct pablo_ictrl_hw *ictrl_hw)
{
	struct pmio_config pcfg = {
		0,
	};

	ictrl_hw_pmio_config(ictrl_hw, &pcfg);

	ictrl_hw->pmio = pmio_init(NULL, NULL, &pcfg);
	if (IS_ERR(ictrl_hw->pmio)) {
		pr_err("Failed to init PMIO. ret(%ld)\n", PTR_ERR(ictrl_hw->pmio));
		goto err_init;
	}

	pmio_cache_set_bypass(ictrl_hw->pmio, true);

	return 0;

err_init:
	return -EINVAL;
}

static int ictrl_hw_pmio_deinit(struct pablo_ictrl_hw *ictrl_hw)
{
	if (!IS_ERR_OR_NULL(ictrl_hw->pmio)) {
		pmio_exit(ictrl_hw->pmio);
		ictrl_hw->pmio = NULL;
	}

	return 0;
}

static int ictrl_hw_reset(struct pablo_ictrl_hw *ictrl_hw)
{
	u32 val;

	pmio_write(ictrl_hw->pmio, ICTRL_R_SW_RESET, 1);

	return pmio_read_poll_timeout(ictrl_hw->pmio, ICTRL_R_SW_RESET, val, !val, 10,
				      ICTRL_TIMEOUT_USEC);
}

struct pablo_ictrl_csub *ictrl_get_csub_with_csub_num(struct pablo_ictrl_hw *ictrl_hw, u32 csub_num)
{
	u32 i;

	for (i = 0; i < ictrl_hw->ictrl_num; i++) {
		if (ictrl_hw->ictrls[i].csub_num == csub_num)
			return &ictrl_hw->ictrls[i];
	}

	return NULL;
}

static void ictrl_int_grp_enable(struct pablo_ictrl_hw *ictrl_hw)
{
	u32 irq_id, csub_num, int_id;
	u32 int_en_mask, end_int_en_mask, clear_mask, grp_type;
	struct pablo_ictrl_csub *ictrl_csub;
	struct pablo_mmio *pmio = ictrl_hw->pmio;
	char grp_info[50];
	const unsigned long *grouping_info = grouping_info_multi;

	if (ictrl_dbg_is_enabled(ICTRL_DBG_DISABLE_INT_GROUPING))
		grouping_info = grouping_info_single;

	memset(group_types, 0, sizeof(group_types));

	for (irq_id = ICTRL_IRQ_GROUP_A_0; irq_id < ICTRL_IRQ_SRC_MAX; irq_id++) {
		int_id = IS_INT0(irq_id) ? ICTRL_GRP_INT_0 : ICTRL_GRP_INT_1;
		grp_type = IS_INT0(irq_id) ? ICTRL_INT0_GRP_TYPE : ICTRL_INT1_GRP_TYPE;

		if (grouping_info[irq_id]) {
			pmio_write(pmio, int_cr_offset_maps[irq_id].grp_enable_cr,
				   grouping_info[irq_id]);

			int_en_mask = clear_mask = 0;
			grp_info[0] = '\0';
			for_each_set_bit(csub_num, &grouping_info[irq_id], ICTRL_CSUB_IP_MAX) {
				ictrl_csub = ictrl_get_csub_with_csub_num(ictrl_hw, csub_num);
				if (!ictrl_csub)
					continue;

				if (grp_info[0] != '\0')
					strcat(grp_info, " + ");
				strcat(grp_info, ictrl_csub->name);

				int_en_mask |= ictrl_csub->int_en[int_id];

				end_int_en_mask = ictrl_csub->int_en[int_id] & grp_type;
				if (end_int_en_mask != grp_type) {
					pr_warn("[%s][%s] AND type INT%d bit is not enabled. end_int_en_mask(0x%x)",
						__func__, ictrl_csub->name, int_id,
						end_int_en_mask);
					clear_mask |= end_int_en_mask ^ grp_type;
				}

				set_bit(csub_num, &ictrl_hw->enable_flag);
			}
			grp_type &= ~clear_mask;

			group_types[irq_id] = grp_type;

			pmio_write(pmio, int_cr_offset_maps[irq_id].enable_cr, int_en_mask);
			pmio_write(pmio, int_cr_offset_maps[irq_id].grp_type_cr, grp_type);

			pr_info("[%s] GRP_%c_INT%d, grp_info(%s) enable(0x%x) grp_type(0x%x)\n",
				__func__, 'A' + irq_id / 2, int_id, grp_info, int_en_mask,
				grp_type);
		}
	}

	if (is_get_debug_param(IS_DEBUG_PARAM_HW) >= 2)
		is_hw_dump_regs(pmio->mmio_base, "ICTRL_HW", ictrl_regs, ARRAY_SIZE(ictrl_regs),
				IS_REG_DUMP_TO_KLOG);
}

#if IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
struct iomem_info {
	resource_size_t phys_addr;
	unsigned long value;
	void __iomem *virt_addr;
};

static struct iomem_info tzpc_setting_list[] = {
	/* D_TZPC_ICPU	0x2481_0000 */
	{ 0x24810204, 0xffffffff },
	{ 0x24810214, 0xffffffff },
};

static int ictrl_hw_sfr_setting(struct iomem_info *setting_list, int num_setting)
{
	int i;

	for (i = 0; i < num_setting; i++) {
		setting_list[i].virt_addr = ioremap(setting_list[i].phys_addr, 0x4);
		if (!setting_list[i].virt_addr)
			goto map_err;
	}

	for (i = 0; i < num_setting; i++) {
		writel(setting_list[i].value, setting_list[i].virt_addr);
		iounmap(setting_list[i].virt_addr);
	}

	return 0;

map_err:
	pr_info("failed to remap I/O memory(%d)\n", i);

	while (--i >= 0)
		iounmap(setting_list[i].virt_addr);

	return -ENOMEM;
}
#endif

static void ictrl_hw_set_instruction_sfr(struct pablo_ictrl_hw *ictrl_hw)
{
	struct pablo_mmio *pmio = ictrl_hw->pmio;

	pmio_write(pmio, ICTRL_R_INST_00, 0x03008008);
	pmio_write(pmio, ICTRL_R_INST_08, 0x20000091);
	pmio_write(pmio, ICTRL_R_INST_09, 0x280717d0);
	pmio_write(pmio, ICTRL_R_DATA_07, 0x00000002);
}

static int ictrl_hw_enable(struct pablo_ictrl_hw *ictrl_hw)
{
	struct pablo_mmio *pmio = ictrl_hw->pmio;

	if (IS_ERR_OR_NULL(pmio))
		return -EINVAL;

#if IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
	ictrl_hw_sfr_setting(tzpc_setting_list, ARRAY_SIZE(tzpc_setting_list));
#endif

	/* Set hidden SFR about ICTRL control for HWAPG ISSUE */
	if (IS_ENABLED(CONFIG_PABLO_ICTRL) && IS_ENABLED(DMA_MASTER_AXCACHE_DIRECT_SET))
		ictrl_hw_set_instruction_sfr(ictrl_hw);

	/* Enable QCH to get IP clock. */
	pmio_write(pmio, ICTRL_R_IP_PROCESSING, 1);

	/* Block connection test in sw_reset. Guide by HW */
	pmio_write(pmio, ICTRL_R_BLOCK_CONNECTION_TEST, 0x5004625);

	/* Block ip_processing control by ICTRL */
	if (ictrl_dbg_is_enabled(ICTRL_DBG_DISABLE_HWAPG)) {
		pmio_write(pmio, ICTRL_R_RF_15, 0x20000091);
		pmio_write(pmio, ICTRL_R_RF_37, 0x20000091);
	}

	/* Enable interrupts */
	pmio_write(pmio, ICTRL_R_INT_REQ_INT0_ENABLE, INT0_EN_MASK);
	pmio_write(pmio, ICTRL_R_INT_REQ_INT1_ENABLE, INT1_EN_MASK);

	/* Enable Debugging features */
	pmio_write(pmio, ICTRL_R_DEBUG_CLOCK_ENABLE, 1);

	/* Enable csub */
	pmio_write(pmio, ICTRL_R_CSUB_MTNR0_ENABLE, 1);
	set_bit(ICTRL_CSUB_IP_MTNR0, &ictrl_hw->enable_flag);

	pmio_write(pmio, ICTRL_R_CSUB_MTNR1_ENABLE, 1);
	set_bit(ICTRL_CSUB_IP_MTNR1, &ictrl_hw->enable_flag);

	pmio_write(pmio, ICTRL_R_CSUB_MSNR_ENABLE, 1);
	set_bit(ICTRL_CSUB_IP_MSNR, &ictrl_hw->enable_flag);

	pmio_write(pmio, ICTRL_R_CSUB_YUVP_ENABLE, 1);
	set_bit(ICTRL_CSUB_IP_YUVP, &ictrl_hw->enable_flag);

	pmio_write(pmio, ICTRL_R_CSUB_MCSC_ENABLE, 1);
	set_bit(ICTRL_CSUB_IP_MCSC, &ictrl_hw->enable_flag);

	return 0;
}

static int ictrl_hw_disable(struct pablo_ictrl_hw *ictrl_hw)
{
	struct pablo_mmio *pmio = ictrl_hw->pmio;

	if (IS_ERR_OR_NULL(pmio))
		return -EINVAL;

	/* Disable interrupts */
	pmio_write(pmio, ICTRL_R_INT_REQ_INT0_ENABLE, 0x0);
	pmio_write(pmio, ICTRL_R_INT_REQ_INT1_ENABLE, 0x0);

	/* Disable csub */
	pmio_write(pmio, ICTRL_R_CSUB_MTNR0_ENABLE, 0);
	pmio_write(pmio, ICTRL_R_CSUB_MTNR1_ENABLE, 0);
	pmio_write(pmio, ICTRL_R_CSUB_MSNR_ENABLE, 0);
	pmio_write(pmio, ICTRL_R_CSUB_YUVP_ENABLE, 0);
	pmio_write(pmio, ICTRL_R_CSUB_MCSC_ENABLE, 0);
	ictrl_hw->enable_flag = 0;

	/* Disable QCH to get IP clock. */
	pmio_write(pmio, ICTRL_R_IP_PROCESSING, 0);

	return 0;
}

int ictrl_hw_init(struct pablo_ictrl_hw *ictrl_hw)
{
	int ret;

	ret = ictrl_hw_pmio_init(ictrl_hw);
	if (ret)
		return ret;

	return ictrl_hw_enable(ictrl_hw);
}
KUNIT_EXPORT_SYMBOL(ictrl_hw_init);

int ictrl_hw_deinit(struct pablo_ictrl_hw *ictrl_hw)
{
	int ret;

	ret = ictrl_hw_reset(ictrl_hw);
	if (ret)
		pr_err("ictrl hw reset is failed\n");

	ret = ictrl_hw_disable(ictrl_hw);
	if (ret)
		return ret;

	return ictrl_hw_pmio_deinit(ictrl_hw);
}
KUNIT_EXPORT_SYMBOL(ictrl_hw_deinit);

static void ictrl_csub_pmio_config(struct pablo_ictrl_csub *ictrl_csub, struct pmio_config *cfg)
{
	cfg->name = ictrl_csub->name;
	cfg->mmio_base = ictrl_csub->base;
	cfg->cache_type = PMIO_CACHE_FLAT;
	cfg->dma_addr_shift = LSB_BIT;
	cfg->volatile_table = &ictrl_csub_volatile_ranges_table;

	cfg->max_register = ICTRL_R_CMDQ_INT_CLEAR_OFFSET;
	cfg->num_reg_defaults_raw = (cfg->max_register / PMIO_REG_STRIDE) + 1;

	cfg->fields = ictrl_csub_field_descs;
	cfg->num_fields = ARRAY_SIZE(ictrl_csub_field_descs);
}

int ictrl_csub_init(struct pablo_ictrl_csub *ictrl_csub)
{
	struct pmio_config pcfg = {
		0,
	};

	ictrl_csub_pmio_config(ictrl_csub, &pcfg);

	ictrl_csub->pmio = pmio_init(NULL, NULL, &pcfg);
	if (IS_ERR(ictrl_csub->pmio)) {
		pr_err("Failed to init PMIO. ret(%ld)\n", PTR_ERR(ictrl_csub->pmio));
		goto err_init;
	}

	pmio_cache_set_bypass(ictrl_csub->pmio, true);

	spin_lock_init(&ictrl_csub->cmdq_lock);

	return 0;

err_init:
	return -EINVAL;
}
KUNIT_EXPORT_SYMBOL(ictrl_csub_init);

void ictrl_csub_deinit(struct pablo_ictrl_csub *ictrl_csub)
{
	if (!IS_ERR_OR_NULL(ictrl_csub->pmio)) {
		pmio_exit(ictrl_csub->pmio);
		ictrl_csub->pmio = NULL;
	}
}
KUNIT_EXPORT_SYMBOL(ictrl_csub_deinit);

static int ictrl_csub_enable(struct pablo_ictrl_csub *ictrl_csub, const u32 *int_en)
{
	struct pablo_mmio *pmio = ictrl_csub->pmio;

	/* setting csub control */
	pmio_write(pmio, ICTRL_R_SW_MSG_RECV_ENABLE_OFFSET, 0x1);
	pmio_write(pmio, ICTRL_R_IP_BASE_ADDR_00_OFFSET, (ictrl_csub->pcc_addr >> 16) & 0xFFFF);

	/* Enable interrupts */
	pmio_write(pmio, ICTRL_R_INT_REQ_INT0_ENABLE_OFFSET, int_en[ICTRL_INT_0]);
	pmio_write(pmio, ICTRL_R_INT_REQ_INT1_ENABLE_OFFSET, int_en[ICTRL_INT_1]);
	pmio_write(pmio, ICTRL_R_CMDQ_INT_ENABLE_OFFSET, int_en[ICTRL_CMDQ_INT]);
	pmio_write(pmio, ICTRL_R_INT_HIST_CURINT0_ENABLE_OFFSET, 0xffffffff);
	pmio_write(pmio, ICTRL_R_INT_HIST_CURINT1_ENABLE_OFFSET, 0xffffffff);
	pmio_write(pmio, ICTRL_R_PERF_MONITOR_ENABLE_OFFSET, ICTRL_PERF_MON_MASK);

	/* For set group interrupt enable */
	ictrl_csub->int_en[ICTRL_GRP_INT_0] = int_en[ICTRL_INT_0];
	ictrl_csub->int_en[ICTRL_GRP_INT_1] = int_en[ICTRL_INT_1];

	clear_bit(ictrl_csub->csub_num, &ictrl_csub->ictrl_hw->enable_flag);

	/* Enable group interrupt */
	if (!ictrl_csub->ictrl_hw->enable_flag)
		ictrl_int_grp_enable(ictrl_csub->ictrl_hw);

	/* setting cmdq control */
	pmio_write(pmio, ICTRL_R_CMDQ_ENABLE_OFFSET, 0x1);

	return 0;
}

static inline u32 _get_cmdq_state(struct pablo_mmio *pmio)
{
	u32 status;
	struct pmio_field field;

	pmio_get_field(pmio, &field, ICTRL_F_CSUB_CMDQ_DEBUG_PROCESS);
	pmio_field_read(pmio, ICTRL_R_CMDQ_DEBUG_STATUS_OFFSET, &field, &status);

	return status;
}

static int _wait_cmdq_idle(struct pablo_mmio *pmio)
{
	u32 timeout_usec = ICTRL_TIMEOUT_USEC;
	u32 elapsed_usec = 0;
	u32 state;
	bool busy;

	do {
		state = _get_cmdq_state(pmio);
		busy = state & ICTRL_CMDQ_BUSY_STATE;
		if (busy) {
			udelay(1);
			elapsed_usec++;
		} else {
			break;
		}
	} while (elapsed_usec < timeout_usec);

	if (elapsed_usec >= timeout_usec) {
		pr_err("CMDQ timeout(state:0x%x)\n", state);
		return -ETIME;
	}

	return 0;
}

static inline void set_cmdq_lock(struct pablo_mmio *pmio)
{
	u32 val = 0;

	val = PMIO_SET_V(pmio, val, ICTRL_F_CSUB_POP_LOCK, 1);
	val = PMIO_SET_V(pmio, val, ICTRL_F_CSUB_RELOAD_LOCK, 1);

	pmio_write(pmio, ICTRL_R_LOCK_OFFSET, val);
}

static inline void acquire_cmdq_lock(struct pablo_ictrl_csub *ictrl_csub)
{
	spin_lock_irqsave(&ictrl_csub->cmdq_lock, ictrl_csub->irq_flags);

	set_cmdq_lock(ictrl_csub->pmio);
	_wait_cmdq_idle(ictrl_csub->pmio);
}

static inline void release_cmdq_lock(struct pablo_ictrl_csub *ictrl_csub)
{
	pmio_write(ictrl_csub->pmio, ICTRL_R_LOCK_OFFSET, 0);

	spin_unlock_irqrestore(&ictrl_csub->cmdq_lock, ictrl_csub->irq_flags);
}

static u32 _get_cmdq_queue_fullness(struct pablo_mmio *pmio)
{
	u32 val;
	struct pmio_field field;

	pmio_get_field(pmio, &field, ICTRL_F_CSUB_QUEUE_0_FULLNESS);
	return pmio_field_read(pmio, ICTRL_R_QUEUE_0_INFO_OFFSET, &field, &val);
}

static void _flush_cmdq_queue(struct pablo_mmio *pmio)
{
	if (!_get_cmdq_queue_fullness(pmio))
		return;

	pmio_field_write(pmio, ICTRL_R_FLUSH_QUEUE_0_OFFSET, ICTRL_F_CSUB_FLUSH_QUEUE_0, 1);
}

static void ictrl_csub_disable(struct pablo_ictrl_csub *ictrl_csub)
{
	struct pablo_mmio *pmio = ictrl_csub->pmio;

	/* Flush CMDQ */
	acquire_cmdq_lock(ictrl_csub);
	_flush_cmdq_queue(pmio);

	pmio_write(pmio, ICTRL_R_CMDQ_ENABLE_OFFSET, 0x0);
	release_cmdq_lock(ictrl_csub);

	/* Disable interrupts */
	pmio_write(pmio, ICTRL_R_INT_REQ_INT0_ENABLE_OFFSET, 0x0);
	pmio_write(pmio, ICTRL_R_INT_REQ_INT0_ENABLE_OFFSET, 0x0);
	pmio_write(pmio, ICTRL_R_CMDQ_INT_ENABLE_OFFSET, 0x0);
	pmio_write(pmio, ICTRL_R_INT_HIST_CURINT0_ENABLE_OFFSET, 0x0);
	pmio_write(pmio, ICTRL_R_INT_HIST_CURINT1_ENABLE_OFFSET, 0x0);
}

static int ictrl_csub_reset(struct pablo_ictrl_csub *ictrl_csub)
{
	u32 val;

	pmio_write(ictrl_csub->pmio, ICTRL_R_SW_CSUB_RESET_OFFSET, 1);

	return pmio_read_poll_timeout(ictrl_csub->pmio, ICTRL_R_SW_CSUB_RESET_OFFSET, val, !val, 10,
				      ICTRL_TIMEOUT_USEC);
}

static int ictrl_csub_shot(struct pablo_ictrl_csub *ictrl_csub, u32 cmd_h, u32 cmd_m, u32 cmd_l)
{
	int ret;
	u32 status;
	struct pablo_mmio *pmio = ictrl_csub->pmio;

	ret = pmio_read(pmio, ICTRL_R_CMDQ_ENABLE_OFFSET, &status);
	if (ret)
		return ret;

	if (!status) {
		pr_err("CMDQ is being disabled!(status:0x%x)\n", status);
		return -EPERM;
	}

	acquire_cmdq_lock(ictrl_csub);
	_flush_cmdq_queue(pmio);

	pmio_write(pmio, ICTRL_R_QUE_CMD_H_OFFSET, cmd_h);
	pmio_write(pmio, ICTRL_R_QUE_CMD_M_OFFSET, cmd_m);
	pmio_write(pmio, ICTRL_R_QUE_CMD_L_OFFSET, cmd_l);

	/* This triggers HW frame processing. */
	pmio_write(pmio, ICTRL_R_ADD_TO_QUEUE_0_OFFSET, 1);
	release_cmdq_lock(ictrl_csub);

	return 0;
}

static u32 _get_grp_int_status(struct pablo_mmio *pmio, u32 int_id)
{
	u32 status;

	pmio_read(pmio, int_cr_offset_maps[int_id].status_cr, &status);

	return status;
}

u32 ictrl_get_grp_int_status(struct pablo_ictrl_hw *ictrl_hw, u32 int_id, u32 *enable, u32 *type)
{
	ulong status;
	const unsigned long *grouping_info = grouping_info_multi;

	if (ictrl_dbg_is_enabled(ICTRL_DBG_DISABLE_INT_GROUPING))
		grouping_info = grouping_info_single;

	if (int_id >= ICTRL_IRQ_SRC_MAX) {
		pr_err("Not support INT_ID(%d)\n", int_id);
		return 0;
	}

	status = _get_grp_int_status(ictrl_hw->pmio, int_id);
	*enable = (u32)grouping_info[int_id];
	*type = group_types[int_id];

	if (test_bit(ICTRL_INT0_FRAME_START_INT, &status) &&
	    test_bit(ICTRL_INT0_FRAME_END_INT, &status)) {
		pr_warn("[C%d][%s(%d)] FS & FE overlap", raw_smp_processor_id(), current->comm,
			current->pid);
	}

	return status;
}

void ictrl_set_grp_int_clear(struct pablo_ictrl_hw *ictrl_hw, u32 int_id, u32 status)
{
	pmio_write(ictrl_hw->pmio, int_cr_offset_maps[int_id].clear_cr, status);
}

static u32 _get_int_status(struct pablo_mmio *pmio, u32 int_id, bool clear, ulong grp_status)
{
	u32 status;

	pmio_read(pmio, int_cr_maps[int_id].int_cr_offset, &status);
	status &= grp_status;

	if (clear)
		pmio_write(pmio, int_cr_maps[int_id].clr_cr_offset, status);

	return status;
}

u32 ictrl_get_csub_int_status(struct pablo_ictrl_csub *ictrl_csub, u32 int_id, bool clear,
			      ulong grp_status)
{
	ulong status;

	if (int_id >= ICTRL_INT_ID_NUM) {
		pr_err("Not support INT_ID(%d)\n", int_id);
		return 0;
	}

	status = _get_int_status(ictrl_csub->pmio, int_id, clear, grp_status);

	if (test_bit(ICTRL_INT0_FRAME_START_INT, &status) &&
	    test_bit(ICTRL_INT0_FRAME_END_INT, &status)) {
		pr_warn("[C%d][%s(%d)] FS & FE overlap", raw_smp_processor_id(), current->comm,
			current->pid);
	}

	return status;
}

bool ictrl_hw_is_occurred(u32 status, ulong type)
{
	u32 bitmask = 0, partial_mask = 0;
	bool occur = true;

	if (type >= INT_TYPE_NUM)
		return false;

	if (int_mask[type].partial)
		partial_mask |= int_mask[type].bitmask;
	else
		bitmask |= int_mask[type].bitmask;

	if (bitmask)
		occur = occur && ((status & bitmask) == bitmask);

	if (partial_mask)
		occur = occur && (status & partial_mask);

	return occur;
}
KUNIT_EXPORT_SYMBOL(ictrl_hw_is_occurred);

static void _dump_cmdq(struct pablo_ictrl_csub *ictrl_csub)
{
	struct pablo_mmio *pmio = ictrl_csub->pmio;
	struct pmio_field field;
	u32 state;
	u32 cmd_cnt;
	u32 fullness;
	u32 wptr, rptr;
	u32 pre_frame_id, cur_frame_id;
	u32 val;

	acquire_cmdq_lock(ictrl_csub);

	state = _get_cmdq_state(pmio);
	pmio_get_field(pmio, &field, ICTRL_F_CSUB_FRAME_COUNTER);
	pmio_field_read(pmio, ICTRL_R_FRAME_COUNTER_OFFSET, &field, &cmd_cnt);

	pmio_read(pmio, ICTRL_R_QUEUE_0_INFO_OFFSET, &val);
	fullness = PMIO_GET_V(pmio, ICTRL_F_CSUB_QUEUE_0_FULLNESS, val);
	wptr = PMIO_GET_V(pmio, ICTRL_F_CSUB_QUEUE_0_WPTR, val);
	rptr = PMIO_GET_V(pmio, ICTRL_F_CSUB_QUEUE_0_RPTR, val);

	pmio_read(pmio, ICTRL_R_FRAME_ID_OFFSET, &val);
	pre_frame_id = PMIO_GET_V(pmio, ICTRL_F_CSUB_PRE_FRAME_ID, val);
	cur_frame_id = PMIO_GET_V(pmio, ICTRL_F_CSUB_CURRENT_FRAME_ID, val);

	release_cmdq_lock(ictrl_csub);

	info("[%s][DUMP] CMDQ ************************\n", ictrl_csub->name);
	if (state == CMDQ_IDLE)
		info("[%s][DUMP] STATE(0x%x) : CMDQ_IDLE\n", ictrl_csub->name, state);
	else
		info("[%s][DUMP] STATE(0x%x) : %s %s %s %s %s %s\n", ictrl_csub->name, state,
		     CMDQ_STATE_MATCH_STR(state, CMDQ_ACTIVE_CMD_POPPED),
		     CMDQ_STATE_MATCH_STR(state, CMDQ_PRE_CONFIG),
		     CMDQ_STATE_MATCH_STR(state, CMDQ_PRE_START),
		     CMDQ_STATE_MATCH_STR(state, CMDQ_FRAME),
		     CMDQ_STATE_MATCH_STR(state, CMDQ_POST_FRAME),
		     CMDQ_STATE_MATCH_STR(state, CMDQ_TURN_OFF));
	info("[%s][DUMP] CMD_CNT: %d\n", ictrl_csub->name, cmd_cnt);
	info("[%s][DUMP] QUEUE: fullness %d rptr %d wptr %d\n", ictrl_csub->name, fullness, rptr,
	     wptr);
	info("[%s][DUMP] FRAME_ID: PRE[F%d] -> CUR[F%d]\n", ictrl_csub->name, pre_frame_id,
	     cur_frame_id);
}

static void _dump_int_hist(struct pablo_ictrl_csub *ictrl_csub)
{
	struct pablo_mmio *pmio = ictrl_csub->pmio;
	u32 i, offset, reg;
	u32 int0_val, int1_val, frame_id;
	u32 cur_int0, cur_int1;
	struct pmio_field field;

	pmio_read(pmio, ICTRL_R_INT_HIST_CURINT0_OFFSET, &cur_int0);
	pmio_read(pmio, ICTRL_R_INT_HIST_CURINT1_OFFSET, &cur_int1);

	info("[%s][DUMP] INT_HIST ********************\n", ictrl_csub->name);
	info("[%s][DUMP][CUR] 0x%08x 0x%08x\n", ictrl_csub->name, cur_int0, cur_int1);

	for (i = 0, offset = 0; i < ICTRL_INT_HIST_NUM; i++, offset += (PMIO_REG_STRIDE * 2)) {
		reg = ICTRL_R_INT_HIST_00_01_FRAME_ID_OFFSET + (i / 2) * PMIO_REG_STRIDE;
		if (!(i & 1)) {
			pmio_get_field(pmio, &field, ICTRL_F_CSUB_INT_HIST_00_FRAME_ID);
			pmio_field_read(pmio, reg, &field, &frame_id);

		} else {
			pmio_get_field(pmio, &field, ICTRL_F_CSUB_INT_HIST_01_FRAME_ID);
			pmio_field_read(pmio, reg, &field, &frame_id);
		}

		pmio_read(pmio, ICTRL_R_INT_HIST_00_INT0_OFFSET + offset, &int0_val);
		pmio_read(pmio, ICTRL_R_INT_HIST_00_INT1_OFFSET + offset, &int1_val);

		info("[%s][DUMP][F%d] 0x%08x 0x%08x\n", ictrl_csub->name, frame_id, int0_val,
		     int1_val);
	}
}

static void _dump_perf_mon(struct pablo_ictrl_csub *ictrl_csub)
{
	struct pablo_mmio *pmio = ictrl_csub->pmio;
	u32 enable;
	u32 int_user_sel;
	u32 int_start_cycle, int_end_cycle, int_user_cycle, pre_config_cycle, process_frame_cycle;

	pmio_read(pmio, ICTRL_R_PERF_MONITOR_ENABLE_OFFSET, &enable);
	if (!enable)
		return;

	pmio_read(pmio, ICTRL_R_PERF_MONITOR_INT_USER_SEL_OFFSET, &int_user_sel);
	pmio_read(pmio, ICTRL_R_PERF_MONITOR_INT_START_OFFSET, &int_start_cycle);
	pmio_read(pmio, ICTRL_R_PERF_MONITOR_INT_END_OFFSET, &int_end_cycle);
	pmio_read(pmio, ICTRL_R_PERF_MONITOR_INT_USER_OFFSET, &int_user_cycle);
	pmio_read(pmio, ICTRL_R_PERF_MONITOR_PROCESS_PRE_CONFIG_OFFSET, &pre_config_cycle);
	pmio_read(pmio, ICTRL_R_PERF_MONITOR_PROCESS_FRAME_OFFSET, &process_frame_cycle);

	info("[%s][DUMP] PERF_MONITOR ****************\n", ictrl_csub->name);
	info("[%s][DUMP] USER_SEL: 0x%08x\n", ictrl_csub->name, int_user_sel);
	info("[%s][DUMP] INT_START 0x%08x\n", ictrl_csub->name, int_start_cycle);
	info("[%s][DUMP] INT_END 0x%08x\n", ictrl_csub->name, int_end_cycle);
	info("[%s][DUMP] INT_USER 0x%08x\n", ictrl_csub->name, int_user_cycle);
	info("[%s][DUMP] PRE_CONFIG 0x%08x\n", ictrl_csub->name, pre_config_cycle);
	info("[%s][DUMP] FRAME 0x%08x\n", ictrl_csub->name, process_frame_cycle);

	pmio_write(pmio, ICTRL_R_PERF_MONITOR_CLEAR_OFFSET, ICTRL_PERF_MON_MASK);
}

static void ictrl_csub_dump(struct pablo_ictrl_csub *ictrl_csub,
			    enum pablo_ictrl_dump_mode dump_mode)
{
	switch (dump_mode) {
	case ICTRL_DUMP_CMDQ:
		return _dump_cmdq(ictrl_csub);
	case ICTRL_DUMP_INT_HIST:
		return _dump_int_hist(ictrl_csub);
	case ICTRL_DUMP_PERF_MON:
		return _dump_perf_mon(ictrl_csub);
	case ICTRL_DUMP_SFR:
		return is_hw_dump_regs(ictrl_csub->base, ictrl_csub->name, ictrl_csub_regs,
				       ARRAY_SIZE(ictrl_csub_regs), IS_REG_DUMP_TO_MLOG);
	default:
		pr_warn("[%s][DUMP] invalid dump mode(%d)\n", ictrl_csub->name, dump_mode);
		break;
	}
}

const struct pablo_ictrl_csub_ops ictrl_csub_ops = {
	.enable = ictrl_csub_enable,
	.disable = ictrl_csub_disable,
	.reset = ictrl_csub_reset,
	.shot = ictrl_csub_shot,
	.dump = ictrl_csub_dump,
	.dbg_is_enable = ictrl_dbg_is_enabled,
};

const struct pablo_ictrl_csub_ops *ictrl_csub_get_ops(void)
{
	return &ictrl_csub_ops;
}
KUNIT_EXPORT_SYMBOL(ictrl_csub_get_ops);

int ictrl_init_debug_info(void)
{
	hw_dbg_info_init(&dbg_info, ICTRL_DBG_TYPE_NUM);

	if (!dbg_info) {
		pr_err("Failed to alloc dbg_info");
		return -ENOMEM;
	}

	return 0;
}
KUNIT_EXPORT_SYMBOL(ictrl_init_debug_info);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
static struct pablo_kunit_ictrl_api_func pablo_kunit_ictrl_api_test = {
	.ictrl_int_grp_enable = ictrl_int_grp_enable,
};

struct pablo_kunit_ictrl_api_func *pablo_kunit_get_ictrl_api_test(void)
{
	return &pablo_kunit_ictrl_api_test;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_ictrl_api_test);
#endif

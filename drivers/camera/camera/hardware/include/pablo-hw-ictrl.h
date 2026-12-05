/* SPDX-License-Identifier: GPL-2.0 */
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

#ifndef PABLO_HW_ICTRL_H
#define PABLO_HW_ICTRL_H

#include "pablo-mmio.h"
#include "pablo-hw-api-common.h"

#if IS_ENABLED(CONFIG_PABLO_ICTRL)
#define CALL_ICTRL_CSUB_OPS(ictrl, op, args...)                                                    \
	(((ictrl) && (ictrl)->ops && (ictrl)->ops->op) ? ((ictrl)->ops->op(args)) : 0)
#else
#define CALL_ICTRL_CSUB_OPS(...) 0
#endif

enum pablo_ictrl_dump_mode {
	ICTRL_DUMP_CMDQ = 0,
	ICTRL_DUMP_INT_HIST,
	ICTRL_DUMP_PERF_MON,
	ICTRL_DUMP_SFR,
	ICTRL_DUMP_MODE_NUM,
};

#define IRQ_NAME_LENGTH 16

enum pablo_ictrl_grp_int_id {
	ICTRL_GRP_INT_0 = 0,
	ICTRL_GRP_INT_1,
	ICTRL_GRP_INT_NUM,
};

enum pablo_ictrl_irq_src_id {
	ICTRL_IRQ_GROUP_A_0 = 0,
	ICTRL_IRQ_GROUP_A_1,
	ICTRL_IRQ_GROUP_B_0,
	ICTRL_IRQ_GROUP_B_1,
	ICTRL_IRQ_GROUP_C_0,
	ICTRL_IRQ_GROUP_C_1,
	ICTRL_IRQ_GROUP_D_0,
	ICTRL_IRQ_GROUP_D_1,
	ICTRL_IRQ_GROUP_E_0,
	ICTRL_IRQ_GROUP_E_1,
	ICTRL_IRQ_SRC_MAX,
};

enum pablo_hw_ictrl_dbg_type {
	ICTRL_DBG_NONE = 0,
	ICTRL_DBG_DISABLE_HWAPG,
	ICTRL_DBG_DISABLE_INT_GROUPING,
	ICTRL_DBG_TYPE_NUM,
};

struct pablo_ictrl_csub {
	const char *name;
	struct device *dev;
	void __iomem *base;
	phys_addr_t phys_addr;
	phys_addr_t pcc_addr;
	struct pablo_mmio *pmio;
	spinlock_t cmdq_lock;
	unsigned long irq_flags;
	const struct pablo_ictrl_csub_ops *ops;
	u32 int_en[ICTRL_GRP_INT_NUM];
	struct pablo_ictrl_hw *ictrl_hw;
	u32 csub_num;
	struct is_hw_ip *hw_ip;
};

struct pablo_ictrl_hw {
	const char *name;
	struct device *dev;
	void __iomem *base;
	void __iomem *sysreg_base;
	struct pablo_mmio *pmio;

	struct is_hardware *hardware;

	/* interrupt */
	int irq[ICTRL_IRQ_SRC_MAX];
	int irq_num;
	char irq_name[ICTRL_IRQ_SRC_MAX][IRQ_NAME_LENGTH];

	unsigned long enable_flag;
	ulong state;

	u32 ictrl_num;
	struct pablo_ictrl_csub ictrls[];
};

struct pablo_ictrl_csub_ops {
	int (*reset)(struct pablo_ictrl_csub *ictrl);
	int (*shot)(struct pablo_ictrl_csub *ictrl, u32 cmd_h, u32 cmd_m, u32 cmd_l);
	int (*enable)(struct pablo_ictrl_csub *ictrl, const u32 *int_en);
	void (*disable)(struct pablo_ictrl_csub *ictrl);
	u32 (*get_int_status)(struct pablo_ictrl_csub *ictrl, u32 int_id, bool clear);
	void (*dump)(struct pablo_ictrl_csub *ictrl, enum pablo_ictrl_dump_mode dump_mode);
	int (*dbg_is_enable)(int dbg_type);
};

#if IS_ENABLED(CONFIG_PABLO_ICTRL)
struct platform_driver *pablo_ictrl_hw_get_driver(void);
struct pablo_ictrl_csub *pablo_ictrl_csub_get(struct pmio_config *cfg);
int pablo_ictrl_hw_open(struct is_hardware *hw);
int pablo_ictrl_hw_close(void);
int pablo_ictrl_csub_init(struct pablo_ictrl_csub *ictrl);
void pablo_ictrl_csub_deinit(struct pablo_ictrl_csub *ictrl);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
struct pablo_kunit_ictrl_func {
	void (*pablo_ictrl_hw_set)(struct pablo_ictrl_hw *hw);
	struct pablo_ictrl_hw *(*pablo_ictrl_hw_get)(void);
	void (*check_and_int)(u32 id, u32 grp_enable, u32 status);
	void (*check_or_int)(u32 id, u32 grp_enable, u32 status);
};
struct pablo_kunit_ictrl_func *pablo_kunit_get_ictrl_test(void);
#endif

#else
#define pablo_ictrl_hw_get_driver() NULL
#define pablo_ictrl_csub_get(cfg) ((void)(cfg), NULL)
#define pablo_ictrl_hw_open(hw) ((void)hw, 0)
#define pablo_ictrl_hw_close() 0
#define pablo_ictrl_csub_init(ictrl) ((void)(ictrl), 0)
#define pablo_ictrl_csub_deinit(ictrl)	  ((void)(ictrl))
#endif

#endif /* PABLO_HW_ICTRL_H */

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

#define pr_fmt(fmt) "[" KBUILD_MODNAME "] pablo-ictrl: " fmt

#include "pablo-hw-api-ictrl.h"
#include "is-hw-common-dma.h"
#include "pablo-hw-api-common-ctrl.h"
#include "sfr/pablo-sfr-ictrl-v2_0.h"
#include "sfr/pablo-sfr-ictrl-csub-v2_0.h"

#define ICTRL_TIMEOUT_USEC 1000000
#define ICTRL_CMDQ_BUSY_STATE (ICTRL_CMDQ_ACTIVE_CMD_POPPED | ICTRL_CMDQ_PRE_CONFIG)
#define ICTRL_INT_HIST_NUM 8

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

/* Performance monitor */
enum ictrl_perf_mon_map {
	ICTRL_PERF_MON_INT_DELAY_START = 0,
	ICTRL_PERF_MON_INT_DELAY_END = 1,
	ICTRL_PERF_MON_INT_DELAY_USER = 2,
	ICTRL_PERF_MON_PROCESS_PRE_CONFIG = 3,
	ICTRL_PERF_MON_PROCESS_FRAME = 4,
};

#define ICTRL_PERF_MON_MASK                                                                        \
	(BIT_MASK(ICTRL_PERF_MON_INT_DELAY_START) |                                                \
	 BIT_MASK(ICTRL_PERF_MON_INT_DELAY_END) |                                                  \
	 BIT_MASK(ICTRL_PERF_MON_PROCESS_PRE_CONFIG) |                                             \
	 BIT_MASK(ICTRL_PERF_MON_PROCESS_FRAME))

enum intreq_ictrl_map {
	INTREQ0_MTNR0_INTR0,
	INTREQ1_MTNR1_INTR0,
	INTREQ2_DLFE_INTR0,
	INTREQ3_MSNR_INTR0,
	INTREQ4_YUVP_INTR0,
	INTREQ5_MCSC_INTR0,
	INTREQ6_GDC_M_INTR0,
	INTREQ7_GDC_O_INTR0,
	INTREQ8_LME_INTR0,
	INTREQ9_DOF_INTR0,
	INTREQ10_MTNR0_INTR1,
	INTREQ11_MTNR1_INTR1,
	INTREQ12_DLFE_INTR1,
	INTREQ13_MSNR_INTR1,
	INTREQ14_YUVP_INTR1,
	INTREQ15_MCSC_INTR1,
	INTREQ16_GDC_M_INTR1,
	INTREQ17_GDC_O_INTR1,
	INTREQ18_LME_INTR1,
	INTREQ19_DOF_INTR1,
	INTREQ_ICTRL_MAX,
};

#define SYSREG_ICTRL_SEL_VAL							\
	((0) | (1 << INTREQ0_MTNR0_INTR0) | (1 << INTREQ10_MTNR0_INTR1) |	\
	 (1 << INTREQ1_MTNR1_INTR0) | (1 << INTREQ11_MTNR1_INTR1) |		\
	 (1 << INTREQ3_MSNR_INTR0) |  (1 << INTREQ13_MSNR_INTR1) |		\
	 (1 << INTREQ4_YUVP_INTR0) | (1 << INTREQ14_YUVP_INTR1) |		\
	 (1 << INTREQ5_MCSC_INTR0) | (1 << INTREQ15_MCSC_INTR1))

static struct is_reg ictrl_sysreg[] = {
	{ 0x0, "INTREQ_ICPU_SEL" },
};

#define CMDQ_IDLE		0
#define CMDQ_ACTIVE_CMD_POPPED	BIT_MASK(0)
#define CMDQ_PRE_CONFIG		BIT_MASK(1)
#define CMDQ_PRE_START		BIT_MASK(2)
#define CMDQ_FRAME		BIT_MASK(3)
#define CMDQ_POST_FRAME		BIT_MASK(4)
#define CMDQ_TURN_OFF		BIT_MASK(5)

#define CMDQ_STATE_MATCH_STR(current, cmdq_state) (((current) & (cmdq_state)) ? #cmdq_state : "")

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
	int ret;
	struct pmio_config pcfg = {0,};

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
	if (!IS_ERR_OR_NULL(ictrl_hw->fields))
		ictrl_hw->fields = NULL;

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

static int ictrl_hw_enable(struct pablo_ictrl_hw *ictrl_hw)
{
	struct pablo_mmio *pmio = ictrl_hw->pmio;

	if (IS_ERR_OR_NULL(pmio))
		return -EINVAL;

	/* Enable QCH to get IP clock. */
	pmio_write(pmio, ICTRL_R_IP_PROCESSING, 1);

	/* Enable interrupts */
	pmio_write(pmio, ICTRL_R_INT_REQ_INT0_ENABLE, INT0_EN_MASK);
	pmio_write(pmio, ICTRL_R_INT_REQ_INT1_ENABLE, INT1_EN_MASK);

	/* Enable Debugging features */
	pmio_write(pmio, ICTRL_R_DEBUG_CLOCK_ENABLE, 1);

	/**
	 * Setting hidden debug SFR for HW's SubIP CMDQ control sequence
	 *
	 * For SubIP CMDQ to operate normally, this configuration is required.
	 * The settings value is the one guided by the hardware design owner.
	 * From next version, this control is enhanced in the ISP HW, so it needs to be removed.
	 */
	pmio_write(pmio, ICTRL_R_CSUB_DEBUG_CONTROL, 0xc0d3c191);

	/* Enable csub */
	pmio_write(pmio, ICTRL_R_CSUB_MTNR0_ENABLE, 1);
	pmio_write(pmio, ICTRL_R_CSUB_MTNR1_ENABLE, 1);
	pmio_write(pmio, ICTRL_R_CSUB_MSNR_ENABLE, 1);
	pmio_write(pmio, ICTRL_R_CSUB_YUVP_ENABLE, 1);
	pmio_write(pmio, ICTRL_R_CSUB_MCSC_ENABLE, 1);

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

	/* Disable QCH to get IP clock. */
	pmio_write(pmio, ICTRL_R_IP_PROCESSING, 0);

	return 0;
}

static int ictrl_hw_sysreg_set(struct pablo_ictrl_hw *ictrl_hw)
{
	if (!ictrl_hw->sysreg_base) {
		pr_err("ictrl sysreg_base is NULL\n");
		return -EINVAL;
	}

	is_hw_set_reg(ictrl_hw->sysreg_base, &ictrl_sysreg[0], SYSREG_ICTRL_SEL_VAL);

	return 0;
}

int ictrl_hw_init(struct pablo_ictrl_hw *ictrl_hw)
{
	int ret;

	ret = ictrl_hw_pmio_init(ictrl_hw);
	if (ret)
		return ret;

	ret = ictrl_hw_sysreg_set(ictrl_hw);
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
	int ret;
	struct pmio_config pcfg = {0,};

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
	if (!IS_ERR_OR_NULL(ictrl_csub->fields))
		ictrl_csub->fields = NULL;

	if (!IS_ERR_OR_NULL(ictrl_csub->pmio)) {
		pmio_exit(ictrl_csub->pmio);
		ictrl_csub->pmio = NULL;
	}
}
KUNIT_EXPORT_SYMBOL(ictrl_csub_deinit);

int ictrl_csub_enable(struct pablo_ictrl_csub *ictrl_csub, const u32 *int_en)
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

	pmio_field_update_to(pmio->fields[ICTRL_F_CSUB_POP_LOCK], 1, val, &val);
	pmio_field_update_to(pmio->fields[ICTRL_F_CSUB_RELOAD_LOCK], 1, val, &val);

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

	pmio_field_write(pmio, ICTRL_R_FLUSH_QUEUE_0_OFFSET,
			 pmio->fields[ICTRL_F_CSUB_FLUSH_QUEUE_0], 1);
}

void ictrl_csub_disable(struct pablo_ictrl_csub *ictrl_csub)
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

int ictrl_csub_reset(struct pablo_ictrl_csub *ictrl_csub)
{
	u32 val;

	pmio_write(ictrl_csub->pmio, ICTRL_R_SW_CSUB_RESET_OFFSET, 1);

	return pmio_read_poll_timeout(ictrl_csub->pmio, ICTRL_R_SW_CSUB_RESET_OFFSET, val, !val, 10,
				      ICTRL_TIMEOUT_USEC);
}

int ictrl_csub_shot(struct pablo_ictrl_csub *ictrl_csub, u32 cmd_h, u32 cmd_m, u32 cmd_l)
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

static u32 _get_int_status(struct pablo_mmio *pmio, u32 int_id, bool clear)
{
	int ret;
	u32 status;

	ret = pmio_read(pmio, int_cr_maps[int_id].int_cr_offset, &status);
	if (ret)
		return ret;

	if (clear)
		pmio_write(pmio, int_cr_maps[int_id].clr_cr_offset, status);

	return status;
}

u32 ictrl_csub_get_int_status(struct pablo_ictrl_csub *ictrl_csub, u32 int_id, bool clear)
{
	ulong status;

	if (int_id >= ICTRL_INT_ID_NUM) {
		pr_err("Not support INT_ID(%d)\n", int_id);
		return 0;
	}

	status = _get_int_status(ictrl_csub->pmio, int_id, clear);

	if (test_bit(ICTRL_INT0_FRAME_START_INT, &status) &&
	    test_bit(ICTRL_INT0_FRAME_END_INT, &status)) {
		pr_warn("[C%d][%s(%d)] FS & FE overlap", raw_smp_processor_id(), current->comm,
			current->pid);
	}

	return status;
}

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

	pr_info("[%s][DUMP] CMDQ ************************\n", ictrl_csub->name);
	if (state == CMDQ_IDLE)
		pr_info("[%s][DUMP] STATE(0x%x) : CMDQ_IDLE\n", ictrl_csub->name, state);
	else
		pr_info("[%s][DUMP] STATE(0x%x) : %s %s %s %s %s %s\n", ictrl_csub->name, state,
			CMDQ_STATE_MATCH_STR(state, CMDQ_ACTIVE_CMD_POPPED),
			CMDQ_STATE_MATCH_STR(state, CMDQ_PRE_CONFIG),
			CMDQ_STATE_MATCH_STR(state, CMDQ_PRE_START),
			CMDQ_STATE_MATCH_STR(state, CMDQ_FRAME),
			CMDQ_STATE_MATCH_STR(state, CMDQ_POST_FRAME),
			CMDQ_STATE_MATCH_STR(state, CMDQ_TURN_OFF));
	pr_info("[%s][DUMP] CMD_CNT: %d\n", ictrl_csub->name, cmd_cnt);
	pr_info("[%s][DUMP] QUEUE: fullness %d rptr %d wptr %d\n", ictrl_csub->name, fullness, rptr,
		wptr);
	pr_info("[%s][DUMP] FRAME_ID: PRE[F%d] -> CUR[F%d]\n", ictrl_csub->name, pre_frame_id,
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

	pr_info("[%s][DUMP] INT_HIST ********************\n", ictrl_csub->name);
	pr_info("[%s][DUMP][CUR] 0x%08x 0x%08x\n", ictrl_csub->name, cur_int0, cur_int1);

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

		pr_info("[%s][DUMP][F%d] 0x%08x 0x%08x\n", ictrl_csub->name, frame_id, int0_val,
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

	pr_info("[%s][DUMP] PERF_MONITOR ****************\n", ictrl_csub->name);
	pr_info("[%s][DUMP] USER_SEL: 0x%08x\n", ictrl_csub->name, int_user_sel);
	pr_info("[%s][DUMP] INT_START 0x%08x\n", ictrl_csub->name, int_start_cycle);
	pr_info("[%s][DUMP] INT_END 0x%08x\n", ictrl_csub->name, int_end_cycle);
	pr_info("[%s][DUMP] INT_USER 0x%08x\n", ictrl_csub->name, int_user_cycle);
	pr_info("[%s][DUMP] PRE_CONFIG 0x%08x\n", ictrl_csub->name, pre_config_cycle);
	pr_info("[%s][DUMP] FRAME 0x%08x\n", ictrl_csub->name, process_frame_cycle);

	pmio_write(pmio, ICTRL_R_PERF_MONITOR_CLEAR_OFFSET, ICTRL_PERF_MON_MASK);
}

void ictrl_csub_dump(struct pablo_ictrl_csub *ictrl_csub, enum pablo_ictrl_dump_mode dump_mode)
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
				       ARRAY_SIZE(ictrl_csub_regs), IS_REG_DUMP_TO_KLOG);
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
	.get_int_status = ictrl_csub_get_int_status,
	.dump = ictrl_csub_dump,
};

const struct pablo_ictrl_csub_ops *ictrl_csub_get_ops(void)
{
	return &ictrl_csub_ops;
}
KUNIT_EXPORT_SYMBOL(ictrl_csub_get_ops);

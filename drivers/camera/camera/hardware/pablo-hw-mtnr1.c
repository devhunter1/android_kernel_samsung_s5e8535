// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2023 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-hw-helper.h"
#include "is-err.h"
#include "is-stripe.h"
#include "pablo-hw-mtnr1.h"
#include "is-hw-api-mtnr1-v13.h"
#include "pablo-hw-common-ctrl.h"
#include "pablo-debug.h"
#include "pablo-hw-debug.h"
#include "pablo-json.h"
#include "is-hw-param-debug.h"
#include "is-hw-ip.h"

#define GET_HW(hw_ip) ((struct is_hw_mtnr1 *)hw_ip->priv_info)

static inline struct is_mtnr1_config *
__get_mtnr1_config(struct is_hw_ip *hw_ip, struct mtnr_param_set *param_set, u32 instance);
static inline void *get_base(struct is_hw_ip *hw_ip)
{
	return hw_ip->pmio;
}

/* MTNR1 HW DEBUG */
static struct dbg_parser_info mtnr1_dbg_parsers[MTNR1_DBG_TYPE_NUM] = {
	[MTNR1_DBG_DUMP_REG] = DBG_CR_DUMP_PARSER,
	[MTNR1_DBG_DUMP_REG_ONCE] = DBG_CR_DUMP_ONCE_PARSER,
	[MTNR1_DBG_S2D] = DBG_S2D_PARSER,
	[MTNR1_DBG_SKIP_DDK] = DBG_SKIP_DDK_PARSER,
	[MTNR1_DBG_BYPASS] = DBG_BYPASS_PARSER,
	[MTNR1_DBG_DTP] = DBG_DTP_PARSER,
	[MTNR1_DBG_TNR] = DBG_TNR_PARSER,
};

static struct pablo_hw_dbg_info *dbg_info;

static int hw_mtnr1_dbg_set(const char *val)
{
	return hw_dbg_set(val, dbg_info, mtnr1_dbg_parsers, MTNR1_DBG_TYPE_NUM, "MTNR1");
}

static int hw_mtnr1_dbg_get(char *buffer, const size_t buf_size)
{
	return hw_dbg_get(buffer, buf_size, dbg_info, mtnr1_dbg_parsers, MTNR1_DBG_TYPE_NUM,
			  "MTNR1");
}

static int hw_mtnr1_dbg_usage(char *buffer, const size_t buf_size)
{
	return hw_dbg_usage(buffer, buf_size, mtnr1_dbg_parsers, MTNR1_DBG_TYPE_NUM,
			    "mtnr1"); /*hw_name : Enter Small Character for Convenience*/
}

static int hw_mtnr1_dbg_is_enabled(int dbg_type)
{
	int ret;

	ret = hw_dbg_is_enabled(dbg_info, MTNR1_DBG_TYPE_NUM, dbg_type);

	if (ret == -EINVAL) {
		warn("[MTNR1] Try to Use Invalid DBG Type. DBG Type : %d.", dbg_type);
		return 0;
	}

	return ret;
}

struct pablo_hw_dbg_info *get_mtnr1_dbg_info(void)
{
	return dbg_info;
}
KUNIT_EXPORT_SYMBOL(get_mtnr1_dbg_info);

static struct pablo_debug_param debug_mtnr1 = {
	.type = IS_DEBUG_PARAM_TYPE_STR,
	.ops.get = hw_mtnr1_dbg_get,
	.ops.set = hw_mtnr1_dbg_set,
	.ops.usage = hw_mtnr1_dbg_usage,
};

module_param_cb(debug_mtnr1, &pablo_debug_param_ops, &debug_mtnr1, 0644);

/* MTNR1 HW OPS */
static enum is_param __get_param_id(enum is_hw_mtnr1_subdev sd_idx)
{
	enum is_param pid;

	switch (sd_idx) {
	case MTNR1_SD_IN_L1_YUV:
	case MTNR1_SD_IN_L1_YUV_2NR:
		pid = PARAM_MTNR_RDMA_PREV_L1;
		break;
	case MTNR1_SD_IN_L2_YUV:
	case MTNR1_SD_IN_L2_YUV_2NR:
		pid = PARAM_MTNR_RDMA_PREV_L2;
		break;
	case MTNR1_SD_IN_L3_YUV:
	case MTNR1_SD_IN_L3_YUV_2NR:
		pid = PARAM_MTNR_RDMA_PREV_L3;
		break;
	case MTNR1_SD_IN_L4_YUV:
	case MTNR1_SD_IN_L4_YUV_2NR:
		pid = PARAM_MTNR_RDMA_PREV_L4;
		break;
	case MTNR1_SD_IN_L1_WGT:
	case MTNR1_SD_IN_L1_WGT_2NR:
		pid = PARAM_MTNR_RDMA_PREV_L1_WGT;
		break;
	case MTNR1_SD_OUT_L1_YUV:
	case MTNR1_SD_OUT_L1_YUV_2NR:
		pid = PARAM_MTNR_WDMA_PREV_L1;
		break;
	case MTNR1_SD_OUT_L2_YUV:
	case MTNR1_SD_OUT_L2_YUV_2NR:
		pid = PARAM_MTNR_WDMA_PREV_L2;
		break;
	case MTNR1_SD_OUT_L3_YUV:
	case MTNR1_SD_OUT_L3_YUV_2NR:
		pid = PARAM_MTNR_WDMA_PREV_L3;
		break;
	case MTNR1_SD_OUT_L4_YUV:
	case MTNR1_SD_OUT_L4_YUV_2NR:
		pid = PARAM_MTNR_WDMA_PREV_L4;
		break;
	case MTNR1_SD_OUT_L1_WGT_2NR:
	case MTNR1_SD_OUT_L1_WGT:
		pid = PARAM_MTNR_WDMA_PREV_L1_WGT;
		break;
	default:
		pid = IS_PARAM_NUM;
	}

	return pid;
}

static void *__get_param(struct mtnr_param_set *param_set, enum is_param param_id)
{
	void *p_param;

	switch (param_id) {
	case PARAM_MTNR_STRIPE_INPUT:
		p_param = &param_set->stripe_input;
		break;
	/* MTNR0 */
	case PARAM_MTNR_CIN_MTNR1_WGT:
		p_param = &param_set->cin_mtnr1_wgt;
		break;
	case PARAM_MTNR_COUT_MSNR_L0:
		p_param = &param_set->cout_msnr_l0;
		break;
	case PARAM_MTNR_RDMA_CUR_L0:
		p_param = &param_set->rdma_cur_l0;
		break;
	case PARAM_MTNR_RDMA_CUR_L4:
		p_param = &param_set->rdma_cur_l4;
		break;
	case PARAM_MTNR_RDMA_PREV_L0:
		p_param = &param_set->rdma_prev_l0;
		break;
	case PARAM_MTNR_RDMA_PREV_L0_WGT:
		p_param = &param_set->rdma_prev_l0_wgt;
		break;
	case PARAM_MTNR_RDMA_MV_GEOMATCH:
		p_param = &param_set->rdma_mv_geomatch;
		break;
	case PARAM_MTNR_RDMA_SEG_L0:
		p_param = &param_set->rdma_seg_l0;
		break;
	case PARAM_MTNR_WDMA_PREV_L0:
		p_param = &param_set->wdma_prev_l0;
		break;
	case PARAM_MTNR_WDMA_PREV_L0_WGT:
		p_param = &param_set->wdma_prev_l0_wgt;
		break;
	/* MTNR1 */
	case PARAM_MTNR_CIN_DLFE_WGT:
		p_param = &param_set->cin_dlfe_wgt;
		break;
	case PARAM_MTNR_COUT_MSNR_L1:
		p_param = &param_set->cout_msnr_l1;
		break;
	case PARAM_MTNR_COUT_MSNR_L2:
		p_param = &param_set->cout_msnr_l2;
		break;
	case PARAM_MTNR_COUT_MSNR_L3:
		p_param = &param_set->cout_msnr_l3;
		break;
	case PARAM_MTNR_COUT_MSNR_L4:
		p_param = &param_set->cout_msnr_l4;
		break;
	case PARAM_MTNR_COUT_MTNR0_WGT:
		p_param = &param_set->cout_mtnr0_wgt;
		break;
	case PARAM_MTNR_COUT_DLFE_CUR:
		p_param = &param_set->cout_dlfe_cur;
		break;
	case PARAM_MTNR_COUT_DLFE_PREV:
		p_param = &param_set->cout_dlfe_prev;
		break;
	case PARAM_MTNR_RDMA_CUR_L1:
		p_param = &param_set->rdma_cur_l1;
		break;
	case PARAM_MTNR_RDMA_CUR_L2:
		p_param = &param_set->rdma_cur_l2;
		break;
	case PARAM_MTNR_RDMA_CUR_L3:
		p_param = &param_set->rdma_cur_l3;
		break;
	case PARAM_MTNR_RDMA_PREV_L1:
		p_param = &param_set->rdma_prev_l1;
		break;
	case PARAM_MTNR_RDMA_PREV_L2:
		p_param = &param_set->rdma_prev_l2;
		break;
	case PARAM_MTNR_RDMA_PREV_L3:
		p_param = &param_set->rdma_prev_l3;
		break;
	case PARAM_MTNR_RDMA_PREV_L4:
		p_param = &param_set->rdma_prev_l4;
		break;
	case PARAM_MTNR_RDMA_PREV_L1_WGT:
		p_param = &param_set->rdma_prev_l1_wgt;
		break;
	case PARAM_MTNR_RDMA_SEG_L1:
		p_param = &param_set->rdma_seg_l1;
		break;
	case PARAM_MTNR_RDMA_SEG_L2:
		p_param = &param_set->rdma_seg_l2;
		break;
	case PARAM_MTNR_RDMA_SEG_L3:
		p_param = &param_set->rdma_seg_l3;
		break;
	case PARAM_MTNR_RDMA_SEG_L4:
		p_param = &param_set->rdma_seg_l4;
		break;
	case PARAM_MTNR_WDMA_PREV_L1:
		p_param = &param_set->wdma_prev_l1;
		break;
	case PARAM_MTNR_WDMA_PREV_L2:
		p_param = &param_set->wdma_prev_l2;
		break;
	case PARAM_MTNR_WDMA_PREV_L3:
		p_param = &param_set->wdma_prev_l3;
		break;
	case PARAM_MTNR_WDMA_PREV_L4:
		p_param = &param_set->wdma_prev_l4;
		break;
	case PARAM_MTNR_WDMA_PREV_L1_WGT:
		p_param = &param_set->wdma_prev_l1_wgt;
		break;
	default:
		p_param = NULL;
		break;
	}

	return p_param;
}

static dma_addr_t *__get_param_dva(struct mtnr_param_set *param_set, enum is_param param_id)
{
	dma_addr_t *p_dva;

	switch (param_id) {
	/* MTNR0 */
	case PARAM_MTNR_RDMA_CUR_L0:
		p_dva = param_set->input_dva_cur_l0;
		break;
	case PARAM_MTNR_RDMA_CUR_L4:
		p_dva = param_set->input_dva_cur_l4;
		break;
	case PARAM_MTNR_RDMA_PREV_L0:
		p_dva = param_set->input_dva_prev_l0;
		break;
	case PARAM_MTNR_RDMA_PREV_L0_WGT:
		p_dva = param_set->input_dva_prev_l0_wgt;
		break;
	case PARAM_MTNR_RDMA_MV_GEOMATCH:
		p_dva = param_set->input_dva_mv_geomatch;
		break;
	case PARAM_MTNR_RDMA_SEG_L0:
		p_dva = param_set->input_dva_seg_l0;
		break;
	case PARAM_MTNR_WDMA_PREV_L0:
		p_dva = param_set->output_dva_prev_l0;
		break;
	case PARAM_MTNR_WDMA_PREV_L0_WGT:
		p_dva = param_set->output_dva_prev_l0_wgt;
		break;
	/* MTNR1 */
	case PARAM_MTNR_RDMA_CUR_L1:
		p_dva = param_set->input_dva_cur_l1;
		break;
	case PARAM_MTNR_RDMA_CUR_L2:
		p_dva = param_set->input_dva_cur_l2;
		break;
	case PARAM_MTNR_RDMA_CUR_L3:
		p_dva = param_set->input_dva_cur_l3;
		break;
	case PARAM_MTNR_RDMA_PREV_L1:
		p_dva = param_set->input_dva_prev_l1;
		break;
	case PARAM_MTNR_RDMA_PREV_L2:
		p_dva = param_set->input_dva_prev_l2;
		break;
	case PARAM_MTNR_RDMA_PREV_L3:
		p_dva = param_set->input_dva_prev_l3;
		break;
	case PARAM_MTNR_RDMA_PREV_L4:
		p_dva = param_set->input_dva_prev_l4;
		break;
	case PARAM_MTNR_RDMA_PREV_L1_WGT:
		p_dva = param_set->input_dva_prev_l1_wgt;
		break;
	case PARAM_MTNR_RDMA_SEG_L1:
		p_dva = param_set->input_dva_seg_l1;
		break;
	case PARAM_MTNR_RDMA_SEG_L2:
		p_dva = param_set->input_dva_seg_l2;
		break;
	case PARAM_MTNR_RDMA_SEG_L3:
		p_dva = param_set->input_dva_seg_l3;
		break;
	case PARAM_MTNR_RDMA_SEG_L4:
		p_dva = param_set->input_dva_seg_l4;
		break;
	case PARAM_MTNR_WDMA_PREV_L1:
		p_dva = param_set->output_dva_prev_l1;
		break;
	case PARAM_MTNR_WDMA_PREV_L2:
		p_dva = param_set->output_dva_prev_l2;
		break;
	case PARAM_MTNR_WDMA_PREV_L3:
		p_dva = param_set->output_dva_prev_l3;
		break;
	case PARAM_MTNR_WDMA_PREV_L4:
		p_dva = param_set->output_dva_prev_l4;
		break;
	case PARAM_MTNR_WDMA_PREV_L1_WGT:
		p_dva = param_set->output_dva_prev_l1_wgt;
		break;
	case PARAM_MTNR_STRIPE_INPUT:
	case PARAM_MTNR_CIN_MTNR1_WGT:
	case PARAM_MTNR_COUT_MSNR_L0:
	case PARAM_MTNR_CIN_DLFE_WGT:
	case PARAM_MTNR_COUT_MSNR_L1:
	case PARAM_MTNR_COUT_MSNR_L2:
	case PARAM_MTNR_COUT_MSNR_L3:
	case PARAM_MTNR_COUT_MSNR_L4:
	case PARAM_MTNR_COUT_MTNR0_WGT:
	case PARAM_MTNR_COUT_DLFE_CUR:
	case PARAM_MTNR_COUT_DLFE_PREV:
	default:
		p_dva = NULL;
		break;
	}

	return p_dva;
}

static int is_hw_mtnr1_handle_interrupt0(u32 id, void *context)
{
	struct is_hardware *hardware;
	struct is_hw_ip *hw_ip;
	struct is_hw_mtnr1 *hw_mtnr;
	struct pablo_common_ctrl *pcc;
	u32 status, instance, hw_fcount, hl = 0, vl = 0;
	u32 f_err;

	hw_ip = (struct is_hw_ip *)context;

	hw_mtnr = GET_HW(hw_ip);
	hardware = hw_ip->hardware;
	hw_fcount = atomic_read(&hw_ip->fcount);
	instance = atomic_read(&hw_ip->instance);

	if (!test_bit(HW_OPEN, &hw_ip->state)) {
		mserr_hw("invalid interrupt, hw_ip state(0x%lx)", instance, hw_ip, hw_ip->state);
		return 0;
	}

	pcc = hw_mtnr->pcc;

	CALL_PCC_OPS(pcc, set_qch, pcc, true);

	hw_mtnr->irq_state[id] = status = CALL_PCC_OPS(pcc, get_int_status, pcc, id, true);

	msdbg_hw(2, "MTNR1 interrupt%d status(0x%x)\n", instance, hw_ip, id, status);

	if (!test_bit(HW_OPEN, &hw_ip->state)) {
		mserr_hw("invalid interrupt%d: 0x%x", instance, hw_ip, id, status);
		goto exit;
	}

	if (test_bit(HW_OVERFLOW_RECOVERY, &hardware->hw_recovery_flag)) {
		mserr_hw("During recovery : invalid interrupt%d", instance, hw_ip, id);
		goto exit;
	}

	if (!test_bit(HW_RUN, &hw_ip->state)) {
		mserr_hw("HW disabled!! interrupt%d(0x%x)", instance, hw_ip, id, status);
		goto exit;
	}

	if (mtnr1_hw_is_occurred(status, INTR_SETTING_DONE)) {
		CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, hw_fcount, DEBUG_POINT_SETTING_DONE);

		if (unlikely(hw_mtnr1_dbg_is_enabled(MTNR1_DBG_DUMP_REG) ||
		    hw_mtnr1_dbg_is_enabled(MTNR1_DBG_DUMP_REG_ONCE))) {
			mtnr1_hw_dump(hw_ip->pmio, IS_REG_DUMP_CR, IS_REG_DUMP_TO_KLOG);

			if (hw_mtnr1_dbg_is_enabled(MTNR1_DBG_DUMP_REG_ONCE))
				dbg_info->en[MTNR1_DBG_DUMP_REG_ONCE] = 0;
		}
	}

	if (mtnr1_hw_is_occurred(status, INTR_FRAME_START) &&
		mtnr1_hw_is_occurred(status, INTR_FRAME_END))
		mswarn_hw("start/end overlapped!! (0x%x)", instance, hw_ip, status);

	if (mtnr1_hw_is_occurred(status, INTR_FRAME_START)) {
		atomic_add(hw_ip->num_buffers, &hw_ip->count.fs);
		CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, hw_fcount, DEBUG_POINT_FRAME_START);
		if (!atomic_read(&hardware->streaming[hardware->sensor_position[instance]]))
			msinfo_hw("[F:%d]F.S\n", instance, hw_ip, hw_fcount);

		CALL_HW_OPS(hw_ip, frame_start, hw_ip, instance);
	}

	if (mtnr1_hw_is_occurred(status, INTR_FRAME_END)) {
		CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, hw_fcount, DEBUG_POINT_FRAME_END);
		atomic_add(hw_ip->num_buffers, &hw_ip->count.fe);

		CALL_HW_OPS(
			hw_ip, frame_done, hw_ip, NULL, -1, IS_HW_CORE_END, IS_SHOT_SUCCESS, true);

		if (!atomic_read(&hardware->streaming[hardware->sensor_position[instance]]))
			msinfo_hw("[F:%d]F.E\n", instance, hw_ip, hw_fcount);

		atomic_set(&hw_ip->status.Vvalid, V_BLANK);
		if (atomic_read(&hw_ip->count.fs) < atomic_read(&hw_ip->count.fe))
			mserr_hw("fs(%d), fe(%d), status(0x%x)", instance, hw_ip,
				 atomic_read(&hw_ip->count.fs), atomic_read(&hw_ip->count.fe),
				 status);

		wake_up(&hw_ip->status.wait_queue);

		if (unlikely(hw_mtnr1_dbg_is_enabled(MTNR1_DBG_S2D)))
			is_debug_s2d(true, "MTNR1_DBG_S2D");
	}

	f_err = mtnr1_hw_is_occurred(status, INTR_ERR);
	if (f_err) {
		msinfo_hw("[F:%d] Ocurred error interrupt%d (%d,%d) status(0x%x)\n", instance,
			hw_ip, hw_fcount, id, hl, vl, status);

		mtnr1_hw_dump(hw_ip->pmio, IS_REG_DUMP_DBG_STATE, IS_REG_DUMP_TO_MLOG);
		mtnr1_hw_dump(hw_ip->pmio, IS_REG_DUMP_CR, IS_REG_DUMP_TO_MLOG);
	}

exit:
	CALL_PCC_OPS(pcc, set_qch, pcc, false);

	return 0;
}

static int is_hw_mtnr1_handle_interrupt1(u32 id, void *context)
{
	struct is_hardware *hardware;
	struct is_hw_ip *hw_ip;
	struct is_hw_mtnr1 *hw_mtnr;
	struct pablo_common_ctrl *pcc;
	u32 status, instance, hw_fcount, hl = 0, vl = 0;
	u32 f_err, f_wrn;

	hw_ip = (struct is_hw_ip *)context;

	hw_mtnr = GET_HW(hw_ip);
	hardware = hw_ip->hardware;
	hw_fcount = atomic_read(&hw_ip->fcount);
	instance = atomic_read(&hw_ip->instance);

	if (!test_bit(HW_OPEN, &hw_ip->state)) {
		mserr_hw("invalid interrupt, hw_ip state(0x%lx)", instance, hw_ip, hw_ip->state);
		return 0;
	}

	pcc = hw_mtnr->pcc;

	CALL_PCC_OPS(pcc, set_qch, pcc, true);

	hw_mtnr->irq_state[id] = status = CALL_PCC_OPS(pcc, get_int_status, pcc, id, true);

	msdbg_hw(2, "MTNR1 interrupt%d status(0x%x)\n", instance, hw_ip, id, status);

	if (!test_bit(HW_OPEN, &hw_ip->state)) {
		mserr_hw("invalid interrupt%d: 0x%x", instance, hw_ip, id, status);
		goto exit;
	}

	if (test_bit(HW_OVERFLOW_RECOVERY, &hardware->hw_recovery_flag)) {
		mserr_hw("During recovery : invalid interrupt%d", instance, hw_ip, id);
		goto exit;
	}

	if (!test_bit(HW_RUN, &hw_ip->state)) {
		mserr_hw("HW disabled!! interrupt%d(0x%x)", instance, hw_ip, id, status);
		goto exit;
	}

	f_err = mtnr1_hw_is_occurred1(status, INTR_ERR);
	if (f_err)
		msinfo_hw("[F:%d] Ocurred error interrupt%d (%d,%d) status(0x%x)\n", instance,
			hw_ip, hw_fcount, id, hl, vl, status);

	f_wrn = mtnr1_hw_is_occurred1(status, INTR_WRN);
	if (f_wrn)
		msdbg_hw(1, "[F:%d] Ocurred error interrupt%d (%d,%d) status(0x%x)\n", instance,
			hw_ip, hw_fcount, id, hl, vl, status);
exit:
	CALL_PCC_OPS(pcc, set_qch, pcc, false);

	return 0;
}

static int is_hw_mtnr1_reset(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_mtnr1 *hw;
	struct pablo_common_ctrl *pcc;
	int i;

	for (i = 0; i < COREX_MAX; i++)
		hw_ip->cur_hw_iq_set[i].size = 0;

	hw = GET_HW(hw_ip);
	pcc = hw->pcc;

	return CALL_PCC_OPS(pcc, reset, pcc);
}

static int is_hw_mtnr1_wait_idle(struct is_hw_ip *hw_ip, u32 instance)
{
	return mtnr1_hw_wait_idle(get_base(hw_ip));
}

static int __is_hw_mtnr1_s_common_reg(struct is_hw_ip *hw_ip, u32 instance)
{
	u32 seed;

	if (!hw_ip) {
		err("hw_ip is NULL");
		return -ENODEV;
	}

	msinfo_hw("reset\n", instance, hw_ip);
	if (CALL_HWIP_OPS(hw_ip, reset, instance)) {
		mserr_hw("sw reset fail", instance, hw_ip);
		return -ENODEV;
	}

	seed = is_get_debug_param(IS_DEBUG_PARAM_CRC_SEED);
	if (unlikely(seed))
		mtnr1_hw_s_crc(get_base(hw_ip), seed);

	msinfo_hw("clear interrupt\n", instance, hw_ip);

	return 0;
}

static int __is_hw_mtnr1_clear_common(struct is_hw_ip *hw_ip, u32 instance)
{
	int res;
	struct is_hw_mtnr1 *hw_mtnr;

	hw_mtnr = GET_HW(hw_ip);

	if (CALL_HWIP_OPS(hw_ip, reset, instance)) {
		mserr_hw("sw reset fail", instance, hw_ip);
		return -ENODEV;
	}

	res = CALL_HWIP_OPS(hw_ip, wait_idle, instance);
	if (res)
		mserr_hw("failed to mtnr1_hw_wait_idle", instance, hw_ip);

	msinfo_hw("final finished mtnr\n", instance, hw_ip);

	return res;
}

static int is_hw_mtnr1_get_y_sbwc_type(u32 sbwc_type)
{
	if (sbwc_type == DMA_INPUT_SBWC_LOSSY_CUSTOM_32B)
		return DMA_INPUT_SBWC_LOSSY_32B;
	else if (sbwc_type == DMA_INPUT_SBWC_LOSSY_CUSTOM_64B)
		return DMA_INPUT_SBWC_LOSSY_64B;
	else
		return sbwc_type;
}

static int is_hw_mtnr1_get_uv_sbwc_type(u32 sbwc_type)
{
	if (sbwc_type == DMA_INPUT_SBWC_LOSSY_CUSTOM_32B)
		return DMA_INPUT_SBWC_LOSSYLESS_32B;
	else if (sbwc_type == DMA_INPUT_SBWC_LOSSY_CUSTOM_64B)
		return DMA_INPUT_SBWC_LOSSYLESS_64B;
	else
		return sbwc_type;
}

static int is_hw_mtnr1_get_i_buf_info(enum is_hw_mtnr1_subdev buf_id,
	struct pablo_internal_subdev *sd, struct mtnr_param_set *param_set,
	struct is_mtnr1_config *config, u32 scenario)
{
	u32 width = param_set->wdma_prev_l1.width;
	u32 height = param_set->wdma_prev_l1.height;
	u32 sbwc_type = param_set->wdma_prev_l1.sbwc_type;
	u32 i, sbwc_t, sbwc_en, comp_64b_align = 1, quality_control = 0;
	u32 payload_size, header_size;

	switch (buf_id) {
	case MTNR1_SD_IN_L2_YUV:
	case MTNR1_SD_OUT_L2_YUV:
	case MTNR1_SD_IN_L2_YUV_2NR:
	case MTNR1_SD_OUT_L2_YUV_2NR:
		width = param_set->wdma_prev_l2.width;
		height = param_set->wdma_prev_l2.height;
		sbwc_type = param_set->wdma_prev_l2.sbwc_type;
		break;
	case MTNR1_SD_IN_L3_YUV:
	case MTNR1_SD_OUT_L3_YUV:
	case MTNR1_SD_IN_L3_YUV_2NR:
	case MTNR1_SD_OUT_L3_YUV_2NR:
		width = param_set->wdma_prev_l3.width;
		height = param_set->wdma_prev_l3.height;
		sbwc_type = param_set->wdma_prev_l3.sbwc_type;
		break;
	case MTNR1_SD_IN_L4_YUV:
	case MTNR1_SD_OUT_L4_YUV:
	case MTNR1_SD_IN_L4_YUV_2NR:
	case MTNR1_SD_OUT_L4_YUV_2NR:
		width = param_set->wdma_prev_l4.width;
		height = param_set->wdma_prev_l4.height;
		sbwc_type = param_set->wdma_prev_l4.sbwc_type;
		break;
	default:
		break;
	}

	switch (buf_id) {
	case MTNR1_SD_IN_L1_YUV:
	case MTNR1_SD_OUT_L1_YUV:
	case MTNR1_SD_IN_L1_YUV_2NR:
	case MTNR1_SD_OUT_L1_YUV_2NR:
		if (config->mixerL1_still_en)
			return -EINVAL;

		sd->width = width;
		sd->height = height;
		sd->num_planes = 3;
		sd->num_batch = 1;
		sd->num_buffers = 1;
		sd->bits_per_pixel = config->imgL1_bit;
		sd->memory_bitwidth = param_set->wdma_prev_l1.bitwidth;

		for (i = 0; i < sd->num_planes; i++) {
			sbwc_t = (i == 0) ? is_hw_mtnr1_get_y_sbwc_type(sbwc_type) :
					    is_hw_mtnr1_get_uv_sbwc_type(sbwc_type);

			sbwc_en = is_hw_dma_get_comp_sbwc_en(sbwc_t, &comp_64b_align);

			if (IS_ENABLED(CONFIG_MTNR_32B_PA_ENABLE) && sbwc_en)
				comp_64b_align = 1;

			if (sbwc_en == COMP_LOSS)
				quality_control = param_set->wdma_prev_l1.sbwc_quality_control;

			if (sbwc_en == NONE) {
				payload_size =
					is_hw_dma_get_img_stride(sd->memory_bitwidth,
						sd->bits_per_pixel, DMA_INOUT_FORMAT_YUV444,
						ALIGN(width, MTNR1_COMP_BLOCK_WIDTH), 16, true) *
					ALIGN(height, MTNR1_COMP_BLOCK_HEIGHT);
				header_size = 0;
			} else {
				payload_size =
					is_hw_dma_get_payload_stride(sbwc_en, sd->bits_per_pixel,
						width, comp_64b_align, quality_control,
						MTNR1_COMP_BLOCK_WIDTH, MTNR1_COMP_BLOCK_HEIGHT) *
					DIV_ROUND_UP(height, MTNR1_COMP_BLOCK_HEIGHT);

				header_size = is_hw_dma_get_header_stride(width,
								  MTNR1_COMP_BLOCK_WIDTH, 16) *
								  DIV_ROUND_UP(height,
									  MTNR1_COMP_BLOCK_HEIGHT);
			}

			sd->size[i] = payload_size + header_size;
		}

		sd->secure = (scenario == IS_SCENARIO_SECURE) ? true : false;
		break;
	case MTNR1_SD_IN_L2_YUV:
	case MTNR1_SD_IN_L3_YUV:
	case MTNR1_SD_IN_L4_YUV:
	case MTNR1_SD_OUT_L2_YUV:
	case MTNR1_SD_OUT_L3_YUV:
	case MTNR1_SD_OUT_L4_YUV:
	case MTNR1_SD_IN_L2_YUV_2NR:
	case MTNR1_SD_IN_L3_YUV_2NR:
	case MTNR1_SD_IN_L4_YUV_2NR:
	case MTNR1_SD_OUT_L2_YUV_2NR:
	case MTNR1_SD_OUT_L3_YUV_2NR:
	case MTNR1_SD_OUT_L4_YUV_2NR:
		if (config->mixerL1_still_en)
			return -EINVAL;

		sd->width = width;
		sd->height = height;
		sd->num_planes = 3;
		sd->num_batch = 1;
		sd->num_buffers = 1;
		sd->bits_per_pixel = config->imgL2_bit;

		for (i = 0; i < sd->num_planes; i++) {
			/* SBWC not supported */
			sbwc_en = 0;

			if (i == 0) { /* Y, it could be combined 12bit img and 4bit wgt */
				sd->memory_bitwidth = DMA_INOUT_BIT_WIDTH_16BIT;
				payload_size = is_hw_dma_get_img_stride(sd->memory_bitwidth,
						sd->bits_per_pixel, DMA_INOUT_FORMAT_YUV444,
						ALIGN(width, MTNR1_COMP_BLOCK_WIDTH), 16, true) *
						ALIGN(height, MTNR1_COMP_BLOCK_HEIGHT);
			} else { /* UV */
				sd->memory_bitwidth = param_set->wdma_prev_l2.bitwidth;
				payload_size = is_hw_dma_get_img_stride(sd->memory_bitwidth,
						sd->bits_per_pixel, DMA_INOUT_FORMAT_YUV444,
						ALIGN(width, MTNR1_COMP_BLOCK_WIDTH), 16, true) *
						ALIGN(height, MTNR1_COMP_BLOCK_HEIGHT);
			}
			header_size = 0;

			sd->size[i] = payload_size + header_size;
		}

		sd->secure = (scenario == IS_SCENARIO_SECURE) ? true : false;
		break;
	case MTNR1_SD_IN_L1_WGT:
	case MTNR1_SD_OUT_L1_WGT:
	case MTNR1_SD_IN_L1_WGT_2NR:
	case MTNR1_SD_OUT_L1_WGT_2NR:
		sd->width = width;
		sd->height = height;
		sd->num_planes = 1;
		sd->num_batch = 1;
		sd->num_buffers = 1;
		sd->bits_per_pixel = 8;
		sd->memory_bitwidth = 8;
		sd->size[0] = ALIGN(width / 2, 16) * ((height / 2) + 4);
		break;
	default:
		mserr("invalid buf_id(%d)", sd, sd, buf_id);
		return -EINVAL;
	}

	return 0;
}

static void __is_hw_mtnr1_free_buffer(u32 instance, struct is_hw_ip *hw_ip)
{
	enum is_hw_mtnr1_subdev buf_id;
	struct is_hw_mtnr1 *hw_mtnr = GET_HW(hw_ip);
	struct pablo_internal_subdev *sd;

	for (buf_id = 0; buf_id < MTNR1_SD_END; buf_id++) {
		sd = &hw_mtnr->subdev[instance][buf_id];

		if (!test_bit(PABLO_SUBDEV_ALLOC, &sd->state))
			continue;

		if (CALL_I_SUBDEV_OPS(sd, free, sd))
			mserr_hw("[%s] failed to free", instance, hw_ip, sd->name);
	}
}

static int __is_hw_mtnr1_alloc_buffer(u32 instance, struct is_hw_ip *hw_ip,
	struct mtnr_param_set *param_set, struct is_mtnr1_config *config)
{
	int ret;
	int buf_id;
	struct pablo_internal_subdev *sd;
	struct is_hw_mtnr1 *hw = GET_HW(hw_ip);
	u32 scenario = hw_ip->region[instance]->parameter.sensor.config.scenario;
	u32 buf_id_st = param_set->tnr_op_mode ?
			MTNR1_SD_IN_L1_WGT : MTNR1_SD_IN_L1_YUV;

	for (buf_id = buf_id_st; buf_id < MTNR1_SD_END; buf_id++) {
		sd = &hw->subdev[instance][buf_id];

		if (test_bit(PABLO_SUBDEV_ALLOC, &sd->state))
			continue;

		if (is_hw_mtnr1_get_i_buf_info(buf_id, sd, param_set, config, scenario))
			continue;

		ret = CALL_I_SUBDEV_OPS(sd, alloc, sd);
		if (ret) {
			mserr_hw("[%s] failed to alloc(%d)", instance, hw_ip, sd->name, ret);
			goto err_sd;
		}
	}

	return 0;

err_sd:
	while (buf_id-- > MTNR1_SD_IN_L1_YUV) {
		sd = &hw->subdev[instance][buf_id];
		if (CALL_I_SUBDEV_OPS(sd, free, sd))
			mserr_hw("[%s] failed to free", instance, hw_ip, sd->name);
	}

	return ret;
}

static void __is_hw_mtnr1_free_buffer_2nr(u32 instance, struct is_hw_ip *hw_ip)
{
	enum is_hw_mtnr1_subdev buf_id;
	struct is_hw_mtnr1 *hw_mtnr = GET_HW(hw_ip);
	struct pablo_internal_subdev *sd;

	for (buf_id = MTNR1_SD_IN_L1_YUV_2NR; buf_id < MTNR1_SD_MAX; buf_id++) {
		sd = &hw_mtnr->subdev[instance][buf_id];

		if (!test_bit(PABLO_SUBDEV_ALLOC, &sd->state))
			continue;

		if (CALL_I_SUBDEV_OPS(sd, free, sd))
			mserr_hw("[%s] failed to free", instance, hw_ip, sd->name);
	}
}

static int __is_hw_mtnr1_alloc_buffer_2nr(u32 instance, struct is_hw_ip *hw_ip,
	struct mtnr_param_set *param_set, struct is_mtnr1_config *config)
{
	int ret;
	enum is_hw_mtnr1_subdev buf_id;
	struct pablo_internal_subdev *sd;
	struct is_hw_mtnr1 *hw = GET_HW(hw_ip);
	u32 scenario = hw_ip->region[instance]->parameter.sensor.config.scenario;
	u32 buf_id_st = param_set->tnr_op_mode ?
			MTNR1_SD_IN_L1_WGT_2NR : MTNR1_SD_IN_L1_YUV_2NR;

	for (buf_id = buf_id_st; buf_id < MTNR1_SD_MAX; buf_id++) {
		sd = &hw->subdev[instance][buf_id];

		if (test_bit(PABLO_SUBDEV_ALLOC, &sd->state))
			continue;

		if (is_hw_mtnr1_get_i_buf_info(buf_id, sd, param_set, config, scenario))
			continue;

		ret = CALL_I_SUBDEV_OPS(sd, alloc, sd);
		if (ret) {
			mserr_hw("[%s] failed to alloc(%d)", instance, hw_ip, sd->name, ret);
			goto err_sd;
		}
	}

	return 0;

err_sd:
	__is_hw_mtnr1_free_buffer_2nr(instance, hw_ip);

	return ret;
}

static int __nocfi is_hw_mtnr1_open(struct is_hw_ip *hw_ip, u32 instance)
{
	int ret = 0;
	struct is_hw_mtnr1 *hw_mtnr;
	struct is_mem *mem;
	enum pablo_common_ctrl_mode pcc_mode =
		IS_ENABLED(CONFIG_PABLO_ICTRL) ? PCC_M2M_APG : PCC_M2M;

	if (test_bit(HW_OPEN, &hw_ip->state))
		return 0;

	frame_manager_probe(hw_ip->framemgr, "HWMTNR");
	frame_manager_open(hw_ip->framemgr, IS_MAX_HW_FRAME, false);

	hw_ip->priv_info = pablo_zalloc(sizeof(struct is_hw_mtnr1), GFP_KERNEL);
	if (!hw_ip->priv_info) {
		mserr_hw("hw_ip->priv_info(null)", instance, hw_ip);
		ret = -ENOMEM;
		goto err_alloc;
	}

	hw_mtnr = GET_HW(hw_ip);
	hw_mtnr->instance = instance;
	hw_mtnr->pcc = pablo_common_ctrl_hw_get_pcc(&hw_ip->pmio_config);

	ret = CALL_PCC_HW_OPS(
		hw_mtnr->pcc, init, hw_mtnr->pcc, hw_ip->pmio, hw_ip->name, pcc_mode, NULL);
	if (ret) {
		mserr_hw("failed to pcc init. ret %d", instance, hw_ip, ret);
		goto err_pcc_init;
	}

	atomic_set(&hw_ip->status.Vvalid, V_BLANK);

	mem = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_iommu_mem, GROUP_ID_MTNR, true);

	hw_mtnr->pb_c_loader_payload = CALL_PTR_MEMOP(mem, alloc, mem->priv, 0x8000, NULL, 0);
	if (IS_ERR_OR_NULL(hw_mtnr->pb_c_loader_payload)) {
		hw_mtnr->pb_c_loader_payload = NULL;
		err("failed to allocate buffer for c-loader payload");
		ret = -ENOMEM;
		goto err_chain_create;
	}
	hw_mtnr->kva_c_loader_payload =
		CALL_BUFOP(hw_mtnr->pb_c_loader_payload, kvaddr, hw_mtnr->pb_c_loader_payload);
	hw_mtnr->dva_c_loader_payload =
		CALL_BUFOP(hw_mtnr->pb_c_loader_payload, dvaddr, hw_mtnr->pb_c_loader_payload);

	hw_mtnr->pb_c_loader_header = CALL_PTR_MEMOP(mem, alloc, mem->priv, 0x2000, NULL, 0);
	if (IS_ERR_OR_NULL(hw_mtnr->pb_c_loader_header)) {
		hw_mtnr->pb_c_loader_header = NULL;
		err("failed to allocate buffer for c-loader header");
		ret = -ENOMEM;
		goto err_chain_create;
	}
	hw_mtnr->kva_c_loader_header =
		CALL_BUFOP(hw_mtnr->pb_c_loader_header, kvaddr, hw_mtnr->pb_c_loader_header);
	hw_mtnr->dva_c_loader_header =
		CALL_BUFOP(hw_mtnr->pb_c_loader_header, dvaddr, hw_mtnr->pb_c_loader_header);

	set_bit(HW_OPEN, &hw_ip->state);

	msdbg_hw(2, "open: framemgr[%s]", instance, hw_ip, hw_ip->framemgr->name);

	return 0;

err_chain_create:
	CALL_PCC_HW_OPS(hw_mtnr->pcc, deinit, hw_mtnr->pcc);
err_pcc_init:
	pablo_free(hw_ip->priv_info);
	hw_ip->priv_info = NULL;
err_alloc:
	frame_manager_close(hw_ip->framemgr);
	return ret;
}

static int is_hw_mtnr1_init(struct is_hw_ip *hw_ip, u32 instance, bool flag, u32 f_type)
{
	int ret;
	struct is_hw_mtnr1 *hw_mtnr;
	u32 input_id;
	enum is_hw_mtnr1_subdev buf_id;
	struct is_mem *mem;

	hw_mtnr = GET_HW(hw_ip);
	if (!hw_mtnr) {
		mserr_hw("hw_mtnr is null ", instance, hw_ip);
		ret = -ENODATA;
		goto err;
	}

	for (input_id = MTNR1_RDMA_CUR_L1_Y; input_id < MTNR1_RDMA_MAX; input_id++) {
		ret = mtnr1_hw_rdma_create(&hw_mtnr->rdma[input_id], get_base(hw_ip), input_id);
		if (ret) {
			mserr_hw("mtnr1_hw_rdma_create error[%d]", instance, hw_ip, input_id);
			ret = -ENODATA;
			goto err;
		}
	}

	for (input_id = MTNR1_WDMA_PREV_L1_Y; input_id < MTNR1_WDMA_MAX; input_id++) {
		ret = mtnr1_hw_wdma_create(&hw_mtnr->wdma[input_id], get_base(hw_ip), input_id);
		if (ret) {
			mserr_hw("mtnr1_hw_wdma_create error[%d]", instance, hw_ip, input_id);
			ret = -ENODATA;
			goto err;
		}
	}

	mem = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_iommu_mem, GROUP_ID_MTNR, false);
	for (buf_id = 0; buf_id < MTNR1_SD_MAX; buf_id++)
		pablo_internal_subdev_probe(&hw_mtnr->subdev[instance][buf_id], instance, mem,
			mtnr1_internal_buf_name[buf_id]);

	set_bit(HW_INIT, &hw_ip->state);
	return 0;

err:
	return ret;
}

static int is_hw_mtnr1_deinit(struct is_hw_ip *hw_ip, u32 instance)
{
	return 0;
}

static int is_hw_mtnr1_close(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_mtnr1 *hw_mtnr = NULL;

	if (!test_bit(HW_OPEN, &hw_ip->state))
		return 0;

	hw_mtnr = GET_HW(hw_ip);

	__is_hw_mtnr1_clear_common(hw_ip, instance);

	CALL_BUFOP(hw_mtnr->pb_c_loader_payload, free, hw_mtnr->pb_c_loader_payload);
	CALL_BUFOP(hw_mtnr->pb_c_loader_header, free, hw_mtnr->pb_c_loader_header);

	CALL_PCC_HW_OPS(hw_mtnr->pcc, deinit, hw_mtnr->pcc);

	pablo_free(hw_ip->priv_info);
	hw_ip->priv_info = NULL;

	frame_manager_close(hw_ip->framemgr);
	clear_bit(HW_OPEN, &hw_ip->state);

	return 0;
}

static int is_hw_mtnr1_enable(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map)
{
	struct pablo_mmio *pmio;
	struct is_hw_mtnr1 *hw_mtnr;
	struct pablo_common_ctrl *pcc;
	struct pablo_common_ctrl_cfg cfg = {
		0,
	};

	if (!test_bit_variables(hw_ip->id, &hw_map)) {
		msdbg_hw(2, "enable: hw_map is not set!\n", instance, hw_ip);
		return 0;
	}

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	if (test_bit(HW_RUN, &hw_ip->state))
		return 0;

	msdbg_hw(2, "enable: start\n", instance, hw_ip);

	hw_mtnr = GET_HW(hw_ip);
	pcc = hw_mtnr->pcc;
	pmio = hw_ip->pmio;

	hw_ip->pmio_config.cache_type = PMIO_CACHE_FLAT;
	if (pmio_reinit_cache(pmio, &hw_ip->pmio_config)) {
		pmio_cache_set_bypass(pmio, true);
		err("failed to reinit PMIO cache, set bypass");
		return -EINVAL;
	}
	__is_hw_mtnr1_s_common_reg(hw_ip, instance);

	cfg.fs_mode = PCC_ASAP;
	mtnr1_hw_g_int_en(cfg.int_en);
	CALL_PCC_OPS(pcc, enable, pcc, &cfg);

	pmio_cache_set_only(pmio, true);

	set_bit(HW_RUN, &hw_ip->state);
	msdbg_hw(2, "enable: done\n", instance, hw_ip);

	return 0;
}

static int is_hw_mtnr1_disable(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map)
{
	int ret = 0;
	int i;
	long timetowait;
	struct is_hw_mtnr1 *hw_mtnr;
	struct pablo_common_ctrl *pcc;

	if (!test_bit_variables(hw_ip->id, &hw_map))
		return 0;

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	msinfo_hw(
		"mtnr1_disable: Vvalid(%d)\n", instance, hw_ip, atomic_read(&hw_ip->status.Vvalid));

	hw_mtnr = GET_HW(hw_ip);

	timetowait = wait_event_timeout(
		hw_ip->status.wait_queue, !atomic_read(&hw_ip->status.Vvalid), IS_HW_STOP_TIMEOUT);

	if (!timetowait)
		mserr_hw("wait FRAME_END timeout (%ld)", instance, hw_ip, timetowait);

	__is_hw_mtnr1_free_buffer(instance, hw_ip);
	__is_hw_mtnr1_free_buffer_2nr(instance, hw_ip);

	for (i = MTNR1_MODE_NORMAL; i < MTNR1_MODE_MAX; ++i)
		memset(&hw_mtnr->config[instance][i], 0x0, sizeof(struct is_mtnr1_config));
	memset(&hw_mtnr->param_set[instance], 0x0, sizeof(struct mtnr_param_set));
	hw_mtnr->tnr_mode[instance] = 0x0;

	if (hw_ip->run_rsc_state)
		return 0;

	pcc = hw_mtnr->pcc;
	CALL_PCC_OPS(pcc, disable, pcc);

	clear_bit(HW_RUN, &hw_ip->state);
	clear_bit(HW_CONFIG, &hw_ip->state);

	return ret;
}

static void __is_hw_mtnr1_set_dma_cmd(
	struct mtnr_param_set *param_set, u32 instance, struct is_mtnr1_config *conf, bool dvnr_1st_mode)
{
	/* DVNR */
	if (dvnr_1st_mode) {
		param_set->rdma_prev_l1_wgt.cmd = DMA_INPUT_COMMAND_DISABLE;
		param_set->wdma_prev_l1_wgt.cmd = DMA_OUTPUT_COMMAND_DISABLE;
		return;
	}

	if (conf->mixerL1_en) {
		if (conf->mixerL1_still_en) {
			/* MF-Still */
			param_set->rdma_prev_l1_wgt.cmd = DMA_INPUT_COMMAND_ENABLE;
			param_set->wdma_prev_l1_wgt.cmd = DMA_OUTPUT_COMMAND_ENABLE;
		} else {
			/* Video TNR */
			param_set->wdma_prev_l1.cmd = DMA_OUTPUT_COMMAND_ENABLE;
			param_set->wdma_prev_l2.cmd = DMA_OUTPUT_COMMAND_ENABLE;
			param_set->wdma_prev_l3.cmd = DMA_OUTPUT_COMMAND_ENABLE;
			param_set->wdma_prev_l4.cmd = DMA_OUTPUT_COMMAND_ENABLE;
			switch (conf->mixerL1_mode) {
			case MTNR1_TNR_MODE_PREPARE:
				param_set->rdma_mv_geomatch.cmd = DMA_INPUT_COMMAND_DISABLE;
				param_set->rdma_prev_l1.cmd = DMA_INPUT_COMMAND_DISABLE;
				param_set->rdma_prev_l2.cmd = DMA_INPUT_COMMAND_DISABLE;
				param_set->rdma_prev_l3.cmd = DMA_INPUT_COMMAND_DISABLE;
				param_set->rdma_prev_l4.cmd = DMA_INPUT_COMMAND_DISABLE;
				param_set->rdma_prev_l1_wgt.cmd = DMA_INPUT_COMMAND_DISABLE;
				param_set->wdma_prev_l1_wgt.cmd = DMA_OUTPUT_COMMAND_DISABLE;
				break;
			case MTNR1_TNR_MODE_FIRST:
				param_set->rdma_prev_l1.cmd = DMA_INPUT_COMMAND_ENABLE;
				param_set->rdma_prev_l2.cmd = DMA_INPUT_COMMAND_ENABLE;
				param_set->rdma_prev_l3.cmd = DMA_INPUT_COMMAND_ENABLE;
				param_set->rdma_prev_l4.cmd = DMA_INPUT_COMMAND_ENABLE;
				param_set->rdma_prev_l1_wgt.cmd = DMA_INPUT_COMMAND_DISABLE;
				param_set->wdma_prev_l1_wgt.cmd = DMA_OUTPUT_COMMAND_ENABLE;
				break;
			case MTNR1_TNR_MODE_NORMAL:
				param_set->rdma_prev_l1.cmd = DMA_INPUT_COMMAND_ENABLE;
				param_set->rdma_prev_l2.cmd = DMA_INPUT_COMMAND_ENABLE;
				param_set->rdma_prev_l3.cmd = DMA_INPUT_COMMAND_ENABLE;
				param_set->rdma_prev_l4.cmd = DMA_INPUT_COMMAND_ENABLE;
				param_set->rdma_prev_l1_wgt.cmd = DMA_INPUT_COMMAND_ENABLE;
				param_set->wdma_prev_l1_wgt.cmd = DMA_OUTPUT_COMMAND_ENABLE;
				break;
			default:
				break;
			}

			/* 1/2 dma */
			if (conf->skip_wdma && (conf->mixerL1_mode == MTNR1_TNR_MODE_NORMAL)) {
				param_set->wdma_prev_l1.cmd = DMA_OUTPUT_COMMAND_DISABLE;
				param_set->wdma_prev_l2.cmd = DMA_OUTPUT_COMMAND_DISABLE;
				param_set->wdma_prev_l3.cmd = DMA_OUTPUT_COMMAND_DISABLE;
				param_set->wdma_prev_l4.cmd = DMA_OUTPUT_COMMAND_DISABLE;
				param_set->wdma_prev_l1_wgt.cmd = DMA_OUTPUT_COMMAND_DISABLE;
			}
		}
	} else {
		param_set->rdma_prev_l1.cmd = DMA_INPUT_COMMAND_DISABLE;
		param_set->rdma_prev_l2.cmd = DMA_INPUT_COMMAND_DISABLE;
		param_set->rdma_prev_l3.cmd = DMA_INPUT_COMMAND_DISABLE;
		param_set->rdma_prev_l4.cmd = DMA_INPUT_COMMAND_DISABLE;
		param_set->rdma_prev_l1_wgt.cmd = DMA_INPUT_COMMAND_DISABLE;
		param_set->rdma_mv_geomatch.cmd = DMA_INPUT_COMMAND_DISABLE;
		param_set->wdma_prev_l1.cmd = DMA_OUTPUT_COMMAND_DISABLE;
		param_set->wdma_prev_l2.cmd = DMA_OUTPUT_COMMAND_DISABLE;
		param_set->wdma_prev_l3.cmd = DMA_OUTPUT_COMMAND_DISABLE;
		param_set->wdma_prev_l4.cmd = DMA_OUTPUT_COMMAND_DISABLE;
		param_set->wdma_prev_l1_wgt.cmd = DMA_OUTPUT_COMMAND_DISABLE;
	}
}

static void __is_hw_mtnr1_set_otf_cmd(struct mtnr_param_set *param_set,
		u32 instance, struct is_mtnr1_config *conf, u32 l0_bypass, u32 mixerl0_mode, bool dvnr_1st_mode)
{
	if (l0_bypass || !mixerl0_mode || dvnr_1st_mode) {
		param_set->cout_mtnr0_wgt.cmd = OTF_OUTPUT_COMMAND_DISABLE;
		return;
	}

	if (conf->mixerL1_en) {
		if (conf->mixerL1_still_en) {
			/* MF-Still */
			param_set->cout_mtnr0_wgt.cmd = OTF_OUTPUT_COMMAND_ENABLE;
		} else {
			/* Video TNR */
			switch (conf->mixerL1_mode) {
			case MTNR1_TNR_MODE_PREPARE:
				param_set->cout_mtnr0_wgt.cmd = OTF_OUTPUT_COMMAND_DISABLE;
				break;
			case MTNR1_TNR_MODE_FIRST:
				param_set->cout_mtnr0_wgt.cmd = OTF_OUTPUT_COMMAND_ENABLE;
				break;
			case MTNR1_TNR_MODE_NORMAL:
				param_set->cout_mtnr0_wgt.cmd = OTF_OUTPUT_COMMAND_ENABLE;
				break;
			default:
				break;
			}
		}
	} else {
		param_set->cout_mtnr0_wgt.cmd = OTF_OUTPUT_COMMAND_DISABLE;
	}
}

static int __is_hw_mtnr1_set_rdma(struct is_hw_ip *hw_ip, struct is_hw_mtnr1 *hw_mtnr,
	struct mtnr_param_set *param_set, u32 instance, u32 id, u32 set_id)
{
	dma_addr_t *input_dva;
	u32 comp_sbwc_en, payload_size, strip_offset = 0, header_offset = 0;
	struct param_dma_input *dma_input;
	struct param_dma_input *cur_dma_input;
	struct is_mtnr1_config *mtnr1_config = __get_mtnr1_config(hw_ip, param_set, instance);
	int ret;

	switch (id) {
	case MTNR1_RDMA_CUR_L1_Y:
	case MTNR1_RDMA_CUR_L1_U:
	case MTNR1_RDMA_CUR_L1_V:
		cur_dma_input = &param_set->rdma_cur_l1;
		input_dva = param_set->input_dva_cur_l1;
		dma_input = &param_set->rdma_cur_l1;
		break;
	case MTNR1_RDMA_CUR_L2_Y:
	case MTNR1_RDMA_CUR_L2_U:
	case MTNR1_RDMA_CUR_L2_V:
		cur_dma_input = &param_set->rdma_cur_l2;
		input_dva = param_set->input_dva_cur_l2;
		dma_input = &param_set->rdma_cur_l2;
		break;
	case MTNR1_RDMA_CUR_L3_Y:
	case MTNR1_RDMA_CUR_L3_U:
	case MTNR1_RDMA_CUR_L3_V:
		cur_dma_input = &param_set->rdma_cur_l3;
		input_dva = param_set->input_dva_cur_l3;
		dma_input = &param_set->rdma_cur_l3;
		break;
	case MTNR1_RDMA_CUR_L4_Y:
	case MTNR1_RDMA_CUR_L4_U:
	case MTNR1_RDMA_CUR_L4_V:
		cur_dma_input = &param_set->rdma_cur_l4;
		input_dva = param_set->input_dva_cur_l4;
		dma_input = &param_set->rdma_cur_l4;
		break;
	case MTNR1_RDMA_PREV_L1_Y:
	case MTNR1_RDMA_PREV_L1_U:
	case MTNR1_RDMA_PREV_L1_V:
		cur_dma_input = &param_set->rdma_cur_l1;
		input_dva = param_set->input_dva_prev_l1;
		dma_input = &param_set->rdma_prev_l1;
		break;
	case MTNR1_RDMA_PREV_L2_Y:
	case MTNR1_RDMA_PREV_L2_U:
	case MTNR1_RDMA_PREV_L2_V:
		cur_dma_input = &param_set->rdma_cur_l2;
		input_dva = param_set->input_dva_prev_l2;
		dma_input = &param_set->rdma_prev_l2;
		break;
	case MTNR1_RDMA_PREV_L3_Y:
	case MTNR1_RDMA_PREV_L3_U:
	case MTNR1_RDMA_PREV_L3_V:
		cur_dma_input = &param_set->rdma_cur_l3;
		input_dva = param_set->input_dva_prev_l3;
		dma_input = &param_set->rdma_prev_l3;
		break;
	case MTNR1_RDMA_PREV_L4_Y:
	case MTNR1_RDMA_PREV_L4_U:
	case MTNR1_RDMA_PREV_L4_V:
		cur_dma_input = &param_set->rdma_cur_l4;
		input_dva = param_set->input_dva_prev_l4;
		dma_input = &param_set->rdma_prev_l4;
		break;
	case MTNR1_RDMA_PREV_L1_WGT:
		cur_dma_input = &param_set->rdma_cur_l1;
		input_dva = param_set->input_dva_prev_l1_wgt;
		dma_input = &param_set->rdma_prev_l1_wgt;
		break;
	case MTNR1_RDMA_MV_GEOMATCH:
		cur_dma_input = &param_set->rdma_cur_l1;
		input_dva = param_set->input_dva_mv_geomatch;
		dma_input = &param_set->rdma_mv_geomatch;
		break;
	case MTNR1_RDMA_SEG_L1:
		cur_dma_input = &param_set->rdma_cur_l1;
		input_dva = param_set->input_dva_seg_l1;
		dma_input = &param_set->rdma_seg_l1;
		break;
	case MTNR1_RDMA_SEG_L2:
		cur_dma_input = &param_set->rdma_cur_l2;
		input_dva = param_set->input_dva_seg_l2;
		dma_input = &param_set->rdma_seg_l2;
		break;
	case MTNR1_RDMA_SEG_L3:
		cur_dma_input = &param_set->rdma_cur_l3;
		input_dva = param_set->input_dva_seg_l3;
		dma_input = &param_set->rdma_seg_l3;
		break;
	case MTNR1_RDMA_SEG_L4:
		cur_dma_input = &param_set->rdma_cur_l4;
		input_dva = param_set->input_dva_seg_l4;
		dma_input = &param_set->rdma_seg_l4;
		break;
	default:
		merr_hw("invalid ID (%d)", instance, id);
		return -EINVAL;
	}

	msdbg_hw(2, "%s: %d\n", instance, hw_ip, hw_mtnr->rdma[id].name, dma_input->cmd);

	mtnr1_hw_s_dma_corex_id(&hw_mtnr->rdma[id], set_id);

	ret = mtnr1_hw_s_rdma_init(&hw_mtnr->rdma[id], dma_input, &param_set->stripe_input,
				   cur_dma_input, &comp_sbwc_en, &payload_size, &strip_offset,
				   &header_offset, mtnr1_config,
				   CHK_DVNR_1ST_MODE(param_set->tnr_mode));
	if (ret) {
		mserr_hw("failed to initialize MTNR1_RDMA(%d)", instance, hw_ip, id);
		return -EINVAL;
	}

	if (dma_input->cmd == DMA_INPUT_COMMAND_ENABLE) {
		ret = mtnr1_hw_s_rdma_addr(&hw_mtnr->rdma[id], input_dva, 0, hw_ip->num_buffers, 0,
			comp_sbwc_en, payload_size, strip_offset, header_offset);
		if (ret) {
			mserr_hw("failed to set MTNR1_RDMA(%d) address", instance, hw_ip, id);
			return -EINVAL;
		}
	}

	return 0;
}

static int __is_hw_mtnr1_set_wdma(struct is_hw_ip *hw_ip, struct is_hw_mtnr1 *hw_mtnr,
	struct mtnr_param_set *param_set, u32 instance, u32 id, u32 set_id)
{
	dma_addr_t *output_dva;
	u32 comp_sbwc_en, payload_size, strip_offset = 0, header_offset = 0;
	struct param_dma_output *dma_output;
	struct param_dma_input *cur_dma_input;
	struct is_mtnr1_config *mtnr1_config = __get_mtnr1_config(hw_ip, param_set, instance);
	int ret;

	switch (id) {
	case MTNR1_WDMA_PREV_L1_Y:
	case MTNR1_WDMA_PREV_L1_U:
	case MTNR1_WDMA_PREV_L1_V:
		cur_dma_input = &param_set->rdma_cur_l1;
		output_dva = param_set->output_dva_prev_l1;
		dma_output = &param_set->wdma_prev_l1;
		break;
	case MTNR1_WDMA_PREV_L2_Y:
	case MTNR1_WDMA_PREV_L2_U:
	case MTNR1_WDMA_PREV_L2_V:
		cur_dma_input = &param_set->rdma_cur_l2;
		output_dva = param_set->output_dva_prev_l2;
		dma_output = &param_set->wdma_prev_l2;
		break;
	case MTNR1_WDMA_PREV_L3_Y:
	case MTNR1_WDMA_PREV_L3_U:
	case MTNR1_WDMA_PREV_L3_V:
		cur_dma_input = &param_set->rdma_cur_l3;
		output_dva = param_set->output_dva_prev_l3;
		dma_output = &param_set->wdma_prev_l3;
		break;
	case MTNR1_WDMA_PREV_L4_Y:
	case MTNR1_WDMA_PREV_L4_U:
	case MTNR1_WDMA_PREV_L4_V:
		cur_dma_input = &param_set->rdma_cur_l4;
		output_dva = param_set->output_dva_prev_l4;
		dma_output = &param_set->wdma_prev_l4;
		break;
	case MTNR1_WDMA_PREV_L1_WGT:
		cur_dma_input = &param_set->rdma_cur_l1;
		output_dva = param_set->output_dva_prev_l1_wgt;
		dma_output = &param_set->wdma_prev_l1_wgt;
		break;
	default:
		merr_hw("invalid ID (%d)", instance, id);
		return -EINVAL;
	}

	msdbg_hw(2, "%s: %d\n", instance, hw_ip, hw_mtnr->wdma[id].name, dma_output->cmd);

	mtnr1_hw_s_dma_corex_id(&hw_mtnr->wdma[id], set_id);

	ret = mtnr1_hw_s_wdma_init(&hw_mtnr->wdma[id], dma_output, &param_set->stripe_input,
				   cur_dma_input, &comp_sbwc_en, &payload_size, &strip_offset,
				   &header_offset, mtnr1_config,
				   CHK_DVNR_1ST_MODE(param_set->tnr_mode));
	if (ret) {
		mserr_hw("failed to initialize MTNR1_WDMA(%d)", instance, hw_ip, id);
		return -EINVAL;
	}

	if (dma_output->cmd == DMA_INPUT_COMMAND_ENABLE) {
		ret = mtnr1_hw_s_wdma_addr(&hw_mtnr->wdma[id], output_dva, 0, hw_ip->num_buffers, 0,
			comp_sbwc_en, payload_size, strip_offset, header_offset);
		if (ret) {
			mserr_hw("failed to set MTNR1_WDMA(%d) address", instance, hw_ip, id);
			return -EINVAL;
		}
	}

	return 0;
}

static int __is_hw_mtnr1_bypass(struct is_hw_ip *hw_ip, u32 set_id)
{
	mtnr1_hw_s_block_bypass(get_base(hw_ip), set_id);

	return 0;
}

static int __is_hw_mtnr1_update_block_reg(
	struct is_hw_ip *hw_ip, struct mtnr_param_set *param_set, u32 instance, u32 set_id)
{
	struct is_hw_mtnr1 *hw_mtnr;
	struct is_mtnr1_config *mtnr1_config = __get_mtnr1_config(hw_ip, param_set, instance);

	msdbg_hw(4, "%s\n", instance, hw_ip, __func__);

	hw_mtnr = GET_HW(hw_ip);

	if (hw_mtnr->instance != instance) {
		msdbg_hw(2, "update_param: hw_ip->instance(%d)\n", instance, hw_ip,
			hw_mtnr->instance);
		hw_mtnr->instance = instance;
	}

	__is_hw_mtnr1_bypass(hw_ip, set_id);

	if (unlikely(hw_mtnr1_dbg_is_enabled(MTNR1_DBG_TNR))) {
		mtnr1_hw_debug_s_geomatch_mode(get_base(hw_ip), set_id, mtnr1_config->mixerL1_mode);
		mtnr1_hw_debug_s_mixer_mode(get_base(hw_ip), set_id, mtnr1_config->mixerL1_mode);
		info("[TNR] set geomatch & mixer\n");
	}

	return 0;
}

static void __is_hw_mtnr1_update_param(struct is_hw_ip *hw_ip, struct is_param_region *p_region,
	struct mtnr_param_set *param_set, IS_DECLARE_PMAP(pmap), u32 instance)
{
	struct mtnr_param *param;

	param = &p_region->mtnr;
	param_set->instance_id = instance;

	param_set->mono_mode = hw_ip->region[instance]->parameter.sensor.config.mono_mode;

	if (test_bit(PARAM_MTNR_CIN_DLFE_WGT, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_CIN_DLFE_WGT\n", instance, hw_ip);
		memcpy(&param_set->cin_dlfe_wgt, &param->cin_dlfe_wgt,
			sizeof(struct param_otf_input));
	}

	if (test_bit(PARAM_MTNR_COUT_MSNR_L1, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_COUT_MSNR_L1\n", instance, hw_ip);
		memcpy(&param_set->cout_msnr_l1, &param->cout_msnr_l1,
			sizeof(struct param_otf_output));
	}
	if (test_bit(PARAM_MTNR_COUT_MSNR_L2, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_COUT_MSNR_L2\n", instance, hw_ip);
		memcpy(&param_set->cout_msnr_l2, &param->cout_msnr_l2,
			sizeof(struct param_otf_output));
	}
	if (test_bit(PARAM_MTNR_COUT_MSNR_L3, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_COUT_MSNR_L3\n", instance, hw_ip);
		memcpy(&param_set->cout_msnr_l3, &param->cout_msnr_l3,
			sizeof(struct param_otf_output));
	}
	if (test_bit(PARAM_MTNR_COUT_MSNR_L4, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_COUT_MSNR_L4\n", instance, hw_ip);
		memcpy(&param_set->cout_msnr_l4, &param->cout_msnr_l4,
			sizeof(struct param_otf_output));
	}

	if (test_bit(PARAM_MTNR_COUT_MTNR0_WGT, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_COUT_MTNR0_WGT\n", instance, hw_ip);
		memcpy(&param_set->cout_mtnr0_wgt, &param->cout_mtnr0_wgt,
			sizeof(struct param_otf_output));
	}

	if (test_bit(PARAM_MTNR_COUT_DLFE_CUR, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_COUT_DLFE_CUR\n", instance, hw_ip);
		memcpy(&param_set->cout_dlfe_cur, &param->cout_dlfe_cur,
			sizeof(struct param_otf_output));
	}
	if (test_bit(PARAM_MTNR_COUT_DLFE_PREV, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_COUT_DLFE_PREV\n", instance, hw_ip);
		memcpy(&param_set->cout_dlfe_prev, &param->cout_dlfe_prev,
			sizeof(struct param_otf_output));
	}

	if (test_bit(PARAM_MTNR_RDMA_CUR_L0, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_CUR_L0\n", instance, hw_ip);
		memcpy(&param_set->rdma_cur_l0, &param->rdma_cur_l0,
			sizeof(struct param_dma_input));
	}
	if (test_bit(PARAM_MTNR_RDMA_CUR_L1, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_CUR_L1\n", instance, hw_ip);
		memcpy(&param_set->rdma_cur_l1, &param->rdma_cur_l1,
			sizeof(struct param_dma_input));
	}
	if (test_bit(PARAM_MTNR_RDMA_CUR_L2, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_CUR_L2\n", instance, hw_ip);
		memcpy(&param_set->rdma_cur_l2, &param->rdma_cur_l2,
			sizeof(struct param_dma_input));
	}
	if (test_bit(PARAM_MTNR_RDMA_CUR_L3, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_CUR_L3\n", instance, hw_ip);
		memcpy(&param_set->rdma_cur_l3, &param->rdma_cur_l3,
			sizeof(struct param_dma_input));
	}
	if (test_bit(PARAM_MTNR_RDMA_CUR_L4, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_CUR_L4\n", instance, hw_ip);
		memcpy(&param_set->rdma_cur_l4, &param->rdma_cur_l4,
			sizeof(struct param_dma_input));
	}

	if (test_bit(PARAM_MTNR_RDMA_PREV_L1, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_PREV_L1\n", instance, hw_ip);
		memcpy(&param_set->rdma_prev_l1, &param->rdma_prev_l1,
			sizeof(struct param_dma_input));
	}
	if (test_bit(PARAM_MTNR_RDMA_PREV_L2, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_PREV_L2\n", instance, hw_ip);
		memcpy(&param_set->rdma_prev_l2, &param->rdma_prev_l2,
			sizeof(struct param_dma_input));
	}
	if (test_bit(PARAM_MTNR_RDMA_PREV_L3, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_PREV_L3\n", instance, hw_ip);
		memcpy(&param_set->rdma_prev_l3, &param->rdma_prev_l3,
			sizeof(struct param_dma_input));
	}
	if (test_bit(PARAM_MTNR_RDMA_PREV_L4, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_PREV_L4\n", instance, hw_ip);
		memcpy(&param_set->rdma_prev_l4, &param->rdma_prev_l4,
			sizeof(struct param_dma_input));
	}

	if (test_bit(PARAM_MTNR_RDMA_PREV_L1_WGT, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_PREV_L1_WGT\n", instance, hw_ip);
		memcpy(&param_set->rdma_prev_l1_wgt, &param->rdma_prev_l1_wgt,
			sizeof(struct param_dma_input));
	}

	if (test_bit(PARAM_MTNR_RDMA_MV_GEOMATCH, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_MV_GEOMATCH\n", instance, hw_ip);
		memcpy(&param_set->rdma_mv_geomatch, &param->rdma_mv_geomatch,
			sizeof(struct param_dma_input));
	}

	if (test_bit(PARAM_MTNR_RDMA_SEG_L1, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_SEG_L1\n", instance, hw_ip);
		memcpy(&param_set->rdma_seg_l1, &param->rdma_seg_l1,
			sizeof(struct param_dma_input));
	}
	if (test_bit(PARAM_MTNR_RDMA_SEG_L2, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_SEG_L2\n", instance, hw_ip);
		memcpy(&param_set->rdma_seg_l2, &param->rdma_seg_l2,
			sizeof(struct param_dma_input));
	}
	if (test_bit(PARAM_MTNR_RDMA_SEG_L3, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_SEG_L3\n", instance, hw_ip);
		memcpy(&param_set->rdma_seg_l3, &param->rdma_seg_l3,
			sizeof(struct param_dma_input));
	}
	if (test_bit(PARAM_MTNR_RDMA_SEG_L4, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_RDMA_SEG_L4\n", instance, hw_ip);
		memcpy(&param_set->rdma_seg_l4, &param->rdma_seg_l4,
			sizeof(struct param_dma_input));
	}

	if (test_bit(PARAM_MTNR_WDMA_PREV_L1, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_WDMA_PREV_L1\n", instance, hw_ip);
		memcpy(&param_set->wdma_prev_l1, &param->wdma_prev_l1,
			sizeof(struct param_dma_output));
	}
	if (test_bit(PARAM_MTNR_WDMA_PREV_L2, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_WDMA_PREV_L2\n", instance, hw_ip);
		memcpy(&param_set->wdma_prev_l2, &param->wdma_prev_l2,
			sizeof(struct param_dma_output));
	}
	if (test_bit(PARAM_MTNR_WDMA_PREV_L3, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_WDMA_PREV_L3\n", instance, hw_ip);
		memcpy(&param_set->wdma_prev_l3, &param->wdma_prev_l3,
			sizeof(struct param_dma_output));
	}
	if (test_bit(PARAM_MTNR_WDMA_PREV_L4, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_WDMA_PREV_L4\n", instance, hw_ip);
		memcpy(&param_set->wdma_prev_l4, &param->wdma_prev_l4,
			sizeof(struct param_dma_output));
	}

	if (test_bit(PARAM_MTNR_WDMA_PREV_L1_WGT, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_WDMA_PREV_L1_WGT\n", instance, hw_ip);
		memcpy(&param_set->wdma_prev_l1_wgt, &param->wdma_prev_l1_wgt,
			sizeof(struct param_dma_output));
	}

	if (IS_ENABLED(CONFIG_CHAIN_STRIPE_PROCESSING) && test_bit(PARAM_MTNR_STRIPE_INPUT, pmap)) {
		msdbg_hw(2, "PARAM_MTNR_STRIPE_INPUT\n", instance, hw_ip);
		memcpy(&param_set->stripe_input, &param->stripe_input,
			sizeof(struct param_stripe_input));
	}
}

static int is_hw_mtnr1_set_param(struct is_hw_ip *hw_ip, struct is_region *region,
	IS_DECLARE_PMAP(pmap), u32 instance, ulong hw_map)
{
	struct is_hw_mtnr1 *hw_mtnr;

	if (!test_bit_variables(hw_ip->id, &hw_map))
		return 0;

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	hw_ip->region[instance] = region;

	hw_mtnr = GET_HW(hw_ip);
	hw_mtnr->instance = IS_STREAM_COUNT;

	return 0;
}

#define DIV_ALIGN_UP(_n, _d) ALIGN(DIV_ROUND_UP(_n, _d), _d)
#define __is_hw_mtnr1_verify_size(_p, _c)                                                          \
	({                                                                                         \
		u32 _ew = DIV_ALIGN_UP(_p.w, 2);                                                   \
		u32 _eh = DIV_ALIGN_UP(_p.h, 2);                                                   \
		int _ret = 0;                                                                      \
		do {                                                                               \
			if (_ew != _c.w || _eh != _c.h) {                                          \
				mserr_hw("invalid size: " #_p "(%dx%d), " #_c                      \
					 "(%dx%d) vs expected (%dx%d)",                            \
					instance, hw_ip, _p.w, _p.h, _c.w, _c.h, _ew, _eh);        \
				_ret = -EINVAL;                                                    \
			}                                                                          \
		} while (0);                                                                       \
		_ret;                                                                              \
	})

static int __is_hw_mtnr1_set_size_regs(struct is_hw_ip *hw_ip, struct mtnr_param_set *param_set,
	u32 instance, const struct is_frame *frame, u32 set_id,
	struct pablo_common_ctrl_frame_cfg *frame_cfg)

{
	struct is_hw_mtnr1 *hw_mtnr;
	struct is_mtnr1_config *mtnr_config;
	u32 strip_enable;
	u32 crop_img_width, crop_wgt_width;
	u32 crop_img_x, crop_wgt_x;
	u32 crop_img_start_x;
	u32 crop_margin_for_align;
	struct {
		struct is_rectangle l0;
		struct is_rectangle l1;
		struct is_rectangle l2;
		struct is_rectangle l3;
		struct is_rectangle l4;
	} dma_size = {
		0,
	};
	struct is_multi_layer frame_width = { 0,};
	struct is_multi_layer strip_start_pos = { 0,};
	struct is_crop otf_crop[4] = { 0,};

	u32 stripe_index;
	u32 region_id;
	u32 img_shift_bit;
	u32 wgt_shift_bit;
	struct mtnr1_radial_cfg radial_cfg;
	bool mono_mode_en;
	u32 otf_crop_bypass = 1;

	hw_mtnr = GET_HW(hw_ip);
	mtnr_config = __get_mtnr1_config(hw_ip, param_set, instance);

	strip_enable = (param_set->stripe_input.total_count < 2) ? 0 : 1;
	mono_mode_en = param_set->mono_mode;

	region_id = param_set->stripe_input.index;
	dma_size.l0.w = param_set->rdma_cur_l0.width;
	dma_size.l0.h = param_set->rdma_cur_l0.height;
	dma_size.l1.w = param_set->rdma_cur_l1.width;
	dma_size.l1.h = param_set->rdma_cur_l1.height;
	dma_size.l2.w = param_set->rdma_cur_l2.width;
	dma_size.l2.h = param_set->rdma_cur_l2.height;
	dma_size.l3.w = param_set->rdma_cur_l3.width;
	dma_size.l3.h = param_set->rdma_cur_l3.height;
	dma_size.l4.w = param_set->rdma_cur_l4.width;
	dma_size.l4.h = param_set->rdma_cur_l4.height;
	/* TODO: FIXME: consider strip input... */
	frame_width.l0 = (strip_enable) ? param_set->stripe_input.full_width : dma_size.l0.w;
	frame_width.l1 = (strip_enable) ? ALIGN(frame_width.l0 / 2, 2) : dma_size.l1.w;
	frame_width.l2 = (strip_enable) ? ALIGN(frame_width.l1 / 2, 2) : dma_size.l2.w;
	frame_width.l3 = (strip_enable) ? ALIGN(frame_width.l2 / 2, 2) : dma_size.l3.w;
	frame_width.l4 = (strip_enable) ? ALIGN(frame_width.l3 / 2, 2) : dma_size.l4.w;

	stripe_index = param_set->stripe_input.index;
	strip_start_pos.l0 = (stripe_index) ? param_set->stripe_input.start_pos_x : 0;
	strip_start_pos.l1 = (stripe_index) ? ALIGN(param_set->stripe_input.start_pos_x / 2, 2) : 0;
	strip_start_pos.l2 = (stripe_index) ? ALIGN(strip_start_pos.l1 / 2, 2) : 0;
	strip_start_pos.l3 = (stripe_index) ? ALIGN(strip_start_pos.l2 / 2, 2) : 0;
	strip_start_pos.l4 = (stripe_index) ? ALIGN(strip_start_pos.l3 / 2, 2) : 0;

	radial_cfg.sensor_full_width = frame->shot->udm.frame_info.sensor_size[0];
	radial_cfg.sensor_full_height = frame->shot->udm.frame_info.sensor_size[1];
	radial_cfg.sensor_crop_x = frame->shot->udm.frame_info.sensor_crop_region[0];
	radial_cfg.sensor_crop_y = frame->shot->udm.frame_info.sensor_crop_region[1];
	radial_cfg.rgbp_crop_offset_x = frame->shot->udm.frame_info.taa_in_crop_region[0];
	radial_cfg.rgbp_crop_offset_y = frame->shot->udm.frame_info.taa_in_crop_region[1];
	radial_cfg.rgbp_crop_w = frame->shot->udm.frame_info.taa_in_crop_region[2];
	radial_cfg.rgbp_crop_h = frame->shot->udm.frame_info.taa_in_crop_region[3];
	radial_cfg.sensor_binning_x = frame->shot->udm.frame_info.sensor_binning[0];
	radial_cfg.sensor_binning_y = frame->shot->udm.frame_info.sensor_binning[1];
	radial_cfg.bns_binning_x = frame->shot->udm.frame_info.bns_binning[0];
	radial_cfg.bns_binning_y = frame->shot->udm.frame_info.bns_binning[1];
	if (frame->shot_ext) {
		radial_cfg.sw_binning_x =
			frame->shot_ext->binning_ratio_x ? frame->shot_ext->binning_ratio_x : 1000;
		radial_cfg.sw_binning_y =
			frame->shot_ext->binning_ratio_y ? frame->shot_ext->binning_ratio_y : 1000;
	} else {
		radial_cfg.sw_binning_x = 1000;
		radial_cfg.sw_binning_y = 1000;
	}

	mtnr1_hw_s_otf_input_dlfe_wgt(get_base(hw_ip), set_id, 0);
	mtnr1_hw_s_otf_output_mtnr0_wgt(get_base(hw_ip), set_id, param_set->cout_mtnr0_wgt.cmd);
	mtnr1_hw_s_otf_output_msnr_ls(get_base(hw_ip), set_id, param_set->cout_msnr_l1.cmd);

	mtnr1_hw_s_input_size_l1(get_base(hw_ip), set_id, dma_size.l1.w, dma_size.l1.h);
	if (__is_hw_mtnr1_verify_size(dma_size.l1, dma_size.l2))
		return -EINVAL;
	mtnr1_hw_s_input_size_l2(get_base(hw_ip), set_id, dma_size.l2.w, dma_size.l2.h);
	if (__is_hw_mtnr1_verify_size(dma_size.l2, dma_size.l3))
		return -EINVAL;
	mtnr1_hw_s_input_size_l3(get_base(hw_ip), set_id, dma_size.l3.w, dma_size.l3.h);
	if (__is_hw_mtnr1_verify_size(dma_size.l3, dma_size.l4))
		return -EINVAL;
	mtnr1_hw_s_input_size_l4(get_base(hw_ip), set_id, dma_size.l4.w, dma_size.l4.h);

	mtnr1_hw_s_geomatch_size_l1(get_base(hw_ip), set_id, frame_width.l1, dma_size.l1.w,
		dma_size.l1.h, strip_enable, strip_start_pos.l1, mtnr_config);
	mtnr1_hw_s_geomatch_size_l2(get_base(hw_ip), set_id, frame_width.l2, dma_size.l2.w,
		dma_size.l2.h, strip_enable, strip_start_pos.l2, mtnr_config);
	mtnr1_hw_s_geomatch_size_l3(get_base(hw_ip), set_id, frame_width.l3, dma_size.l3.w,
		dma_size.l3.h, strip_enable, strip_start_pos.l3, mtnr_config);
	mtnr1_hw_s_geomatch_size_l4(get_base(hw_ip), set_id, frame_width.l4, dma_size.l4.w,
		dma_size.l4.h, strip_enable, strip_start_pos.l4, mtnr_config);
	mtnr1_hw_s_mixer_size(get_base(hw_ip), set_id, frame_width.l0, dma_size.l0.w,
		dma_size.l0.h, strip_enable, strip_start_pos.l0, &radial_cfg, mtnr_config);

	/* set crop info for non-strip processing case */
	otf_crop[0] = (struct is_crop){0, 0, param_set->cout_msnr_l1.width, param_set->cout_msnr_l1.height};
	otf_crop[1] = (struct is_crop){0, 0, param_set->cout_msnr_l2.width, param_set->cout_msnr_l2.height};
	otf_crop[2] = (struct is_crop){0, 0, param_set->cout_msnr_l3.width, param_set->cout_msnr_l3.height};
	otf_crop[3] = (struct is_crop){0, 0, param_set->cout_msnr_l4.width, param_set->cout_msnr_l4.height};
	crop_img_start_x = 0;
	crop_img_x = 0;
	crop_img_width = dma_size.l1.w;
	crop_wgt_x = 0;
	crop_wgt_width = crop_img_width >> 1;

#if defined(MTNR1_STRIP_OTF_MARGIN_CROP)
	if (strip_enable) {
		otf_crop_bypass = 0;

		if (param_set->stripe_input.left_margin > 0 &&
			otf_crop[0].w > MTNR1_STRIP_OTF_MARGIN_CROP) {
			otf_crop[0].x = MTNR1_STRIP_OTF_MARGIN_CROP;
			otf_crop[0].w -= MTNR1_STRIP_OTF_MARGIN_CROP;
		}

		if (param_set->stripe_input.right_margin > 0 &&
			otf_crop[0].w > MTNR1_STRIP_OTF_MARGIN_CROP)
			otf_crop[0].w -= MTNR1_STRIP_OTF_MARGIN_CROP;

		crop_img_x = otf_crop[0].x;
		crop_img_image = otf_crop[0].w;
		crop_wgt_x = crop_img_x >> 1;
		crop_wgt_width = crop_img_width >> 1;
	}

	msdbgs_hw(3, "[otf] in_crop_width %d, crop_img_x %d, crop_img_width %d\n", instance, hw_ip,
		param_set->rdma_cur.l1.dma_crop_width, crop_img_x, crop_img_width);
#endif

	otf_crop_bypass = 0;
	mtnr1_hw_s_crop_clean_img_otf(get_base(hw_ip), set_id, otf_crop, otf_crop_bypass);
	mtnr1_hw_s_crop_wgt_otf(get_base(hw_ip), set_id, crop_wgt_x, crop_wgt_width,
		dma_size.l1.h >> 1, otf_crop_bypass);

	if (strip_enable) {
		crop_img_start_x = ALIGN_DOWN(strip_start_pos.l1 + (param_set->stripe_input.left_margin >> 1),
			MTNR1_COMP_BLOCK_WIDTH * 2);
		crop_margin_for_align = ZERO_IF_NEG(strip_start_pos.l1 +
				(param_set->stripe_input.left_margin >> 1) - crop_img_start_x);
		crop_img_x = ZERO_IF_NEG((param_set->stripe_input.left_margin >> 1) - crop_margin_for_align);
		crop_img_width = ZERO_IF_NEG(dma_size.l1.w - (param_set->stripe_input.left_margin >> 1) -
				 (param_set->stripe_input.right_margin >> 1) + crop_margin_for_align);

		crop_wgt_x = crop_img_x >> 1;
		crop_wgt_width = crop_img_width >> 1;
	}

	param_set->wdma_prev_l1.dma_crop_offset_x = crop_img_start_x;
	param_set->wdma_prev_l1.dma_crop_width = crop_img_width;
	param_set->wdma_prev_l2.dma_crop_offset_x =
			ALIGN(param_set->wdma_prev_l1.dma_crop_offset_x >> 1, 2);
	param_set->wdma_prev_l2.dma_crop_width =
			ALIGN(param_set->wdma_prev_l1.dma_crop_width >> 1, 2);
	param_set->wdma_prev_l3.dma_crop_offset_x =
			ALIGN(param_set->wdma_prev_l2.dma_crop_offset_x >> 1, 2);
	param_set->wdma_prev_l3.dma_crop_width =
			ALIGN(param_set->wdma_prev_l2.dma_crop_width >> 1, 2);
	param_set->wdma_prev_l4.dma_crop_offset_x =
			ALIGN(param_set->wdma_prev_l3.dma_crop_offset_x >> 1, 2);
	param_set->wdma_prev_l4.dma_crop_width =
			ALIGN(param_set->wdma_prev_l3.dma_crop_width >> 1, 2);

	param_set->wdma_prev_l1_wgt.dma_crop_offset_x = crop_img_start_x;
	param_set->wdma_prev_l1_wgt.dma_crop_width = crop_img_width;

	param_set->rdma_cur_l1.dma_crop_offset = strip_start_pos.l1;
	param_set->rdma_cur_l1.dma_crop_width = crop_img_width +
						param_set->stripe_input.left_margin +
						param_set->stripe_input.right_margin;
	param_set->rdma_cur_l2.dma_crop_offset = strip_start_pos.l2;
	param_set->rdma_cur_l3.dma_crop_offset = strip_start_pos.l3;
	param_set->rdma_cur_l4.dma_crop_offset = strip_start_pos.l4;

	param_set->wdma_prev_l2.dma_crop_offset_x = strip_start_pos.l2;
	param_set->wdma_prev_l3.dma_crop_offset_x = strip_start_pos.l3;
	param_set->wdma_prev_l4.dma_crop_offset_x = strip_start_pos.l4;


	msdbgs_hw(3, "in_crop(ofs:%d, width:%d), out_crop(ofs:%d,%d, width:%d), margin(%d, %d)\n",
		instance, hw_ip, strip_start_pos.l1, param_set->rdma_cur_l1.dma_crop_width, crop_img_x,
		crop_img_start_x, crop_img_width, param_set->stripe_input.left_margin,
		param_set->stripe_input.right_margin);

	mtnr1_hw_s_crop_clean_img_dma(
		get_base(hw_ip), set_id, param_set, dma_size.l1.h, !(strip_enable && mtnr_config->mixerL1_en));
	mtnr1_hw_s_crop_wgt_dma(get_base(hw_ip), set_id, crop_wgt_x, crop_wgt_width,
		dma_size.l1.h >> 1, !(strip_enable && mtnr_config->mixerL1_en));

	img_shift_bit = ZERO_IF_NEG(DMA_INOUT_BIT_WIDTH_12BIT - mtnr_config->imgL1_bit);
	wgt_shift_bit = ZERO_IF_NEG(DMA_INOUT_BIT_WIDTH_8BIT - mtnr_config->wgtL1_bit);
	mtnr1_hw_s_img_bitshift(get_base(hw_ip), set_id, img_shift_bit);
	mtnr1_hw_s_wgt_bitshift(get_base(hw_ip), set_id, wgt_shift_bit);
	mtnr1_hw_s_mono_mode(get_base(hw_ip), set_id, mono_mode_en);

	mtnr1_hw_s_mvf_resize_offset(get_base(hw_ip), set_id,
			mtnr_config->mvc_in_w, mtnr_config->mvc_in_h,
			mtnr_config->mvc_out_w, mtnr_config->mvc_out_h, strip_start_pos.l0);

	mtnr1_hw_s_mv_size(get_base(hw_ip), dma_size.l1.w, &param_set->stripe_input, mtnr_config);

	return 0;
}

static void is_hw_mtnr1_set_wgt_buffer(struct is_hw_ip *hw_ip, struct is_frame *frame)
{
	u32 instance = frame->instance;
	struct is_hw_mtnr1 *hw_mtnr = GET_HW(hw_ip);
	struct mtnr_param_set *param_set = &hw_mtnr->param_set[instance];
	u32 cur_idx = frame->cur_buf_index;

	CALL_HW_OPS(hw_ip, dma_cfg, "prev_wgt_l1", hw_ip, frame, cur_idx,
			frame->num_buffers, &param_set->rdma_prev_l1_wgt.cmd,
			param_set->rdma_prev_l1_wgt.plane, param_set->input_dva_prev_l1_wgt,
			frame->dva_mtnr1_out_prev_l1_wgt);
	CALL_HW_OPS(hw_ip, dma_cfg, "wgt_out_l1", hw_ip, frame, cur_idx,
			frame->num_buffers, &param_set->wdma_prev_l1_wgt.cmd,
			param_set->wdma_prev_l1_wgt.plane,
			param_set->output_dva_prev_l1_wgt, frame->dva_mtnr1_cap_l1_wgt);
}

static void is_hw_mtnr1_set_yuv_buffer(struct is_hw_ip *hw_ip, struct is_frame *frame)
{
	u32 instance = frame->instance;
	struct is_hw_mtnr1 *hw_mtnr = GET_HW(hw_ip);
	struct mtnr_param_set *param_set = &hw_mtnr->param_set[instance];
	u32 cur_idx = frame->cur_buf_index;

	msdbgs_hw(4, "[F:%d] %s: cur_idx(%d)",
		instance, hw_ip, frame->fcount, __func__, cur_idx);

	CALL_HW_OPS(hw_ip, dma_cfg, "prev_yuv_l1", hw_ip, frame, cur_idx,
			frame->num_buffers, &param_set->rdma_prev_l1.cmd,
			param_set->rdma_prev_l1.plane, param_set->input_dva_prev_l1,
			frame->dva_mtnr1_out_prev_l1_yuv);
	CALL_HW_OPS(hw_ip, dma_cfg, "yuv_out_l1", hw_ip, frame, cur_idx,
			frame->num_buffers, &param_set->wdma_prev_l1.cmd,
			param_set->wdma_prev_l1.plane, param_set->output_dva_prev_l1,
			frame->dva_mtnr1_cap_l1_yuv);
	CALL_HW_OPS(hw_ip, dma_cfg, "prev_yuv_l2", hw_ip, frame, cur_idx,
			frame->num_buffers, &param_set->rdma_prev_l2.cmd,
			param_set->rdma_prev_l2.plane, param_set->input_dva_prev_l2,
			frame->dva_mtnr1_out_prev_l2_yuv);
	CALL_HW_OPS(hw_ip, dma_cfg, "yuv_out_l2", hw_ip, frame, cur_idx,
			frame->num_buffers, &param_set->wdma_prev_l2.cmd,
			param_set->wdma_prev_l2.plane, param_set->output_dva_prev_l2,
			frame->dva_mtnr1_cap_l2_yuv);
	CALL_HW_OPS(hw_ip, dma_cfg, "prev_yuv_l3", hw_ip, frame, cur_idx,
			frame->num_buffers, &param_set->rdma_prev_l3.cmd,
			param_set->rdma_prev_l3.plane, param_set->input_dva_prev_l3,
			frame->dva_mtnr1_out_prev_l3_yuv);
	CALL_HW_OPS(hw_ip, dma_cfg, "yuv_out_l3", hw_ip, frame, cur_idx,
			frame->num_buffers, &param_set->wdma_prev_l3.cmd,
			param_set->wdma_prev_l3.plane, param_set->output_dva_prev_l3,
			frame->dva_mtnr1_cap_l3_yuv);
	CALL_HW_OPS(hw_ip, dma_cfg, "prev_yuv_l4", hw_ip, frame, cur_idx,
			frame->num_buffers, &param_set->rdma_prev_l4.cmd,
			param_set->rdma_prev_l4.plane, param_set->input_dva_prev_l4,
			frame->dva_mtnr1_out_prev_l4_yuv);
	CALL_HW_OPS(hw_ip, dma_cfg, "yuv_out_l4", hw_ip, frame, cur_idx,
			frame->num_buffers, &param_set->wdma_prev_l4.cmd,
			param_set->wdma_prev_l4.plane, param_set->output_dva_prev_l4,
			frame->dva_mtnr1_cap_l4_yuv);
}

static void is_hw_mtnr1_set_i_buffer(struct is_hw_ip *hw_ip, struct is_frame *frame,
	struct is_mtnr1_config *config, u32 p_idx, u32 c_idx)
{
	u32 instance = frame->instance;
	struct is_hw_mtnr1 *hw_mtnr = GET_HW(hw_ip);
	struct is_frame *i_frame_p, *i_frame_c;
	struct is_framemgr *i_fmgr_p, *i_fmgr_c;
	struct pablo_internal_subdev *sd_p = &hw_mtnr->subdev[instance][p_idx];
	struct pablo_internal_subdev *sd_c = &hw_mtnr->subdev[instance][c_idx];
	struct mtnr_param_set *param_set = &hw_mtnr->param_set[instance];
	struct param_dma_input *in = __get_param(param_set, __get_param_id(p_idx));
	struct param_dma_output *out = __get_param(param_set, __get_param_id(c_idx));
	dma_addr_t *in_dva = __get_param_dva(param_set, __get_param_id(p_idx));
	dma_addr_t *out_dva = __get_param_dva(param_set, __get_param_id(c_idx));
	bool swap_frame, swap_fro;
	struct param_stripe_input *stripe_input = &param_set->stripe_input;

	msdbgs_hw(4, "[F:%d] %s: p_idx(%d), c_idx(%d)",
		instance, hw_ip, frame->fcount, __func__, p_idx, c_idx);

	swap_frame = (SKIP_MIX(config) || PARTIAL(stripe_input) || EVEN_BATCH(frame)) ?
			false : true;
	swap_fro = (SKIP_MIX(config) || PARTIAL(stripe_input)) ? false : true;

	i_fmgr_p = GET_SUBDEV_I_FRAMEMGR(sd_p);
	i_fmgr_c = GET_SUBDEV_I_FRAMEMGR(sd_c);

	i_frame_p = get_frame(i_fmgr_p, FS_FREE);
	i_frame_c = get_frame(i_fmgr_c, FS_FREE);
	if (!i_frame_p || !i_frame_c) {
		mswarn_hw("There is no FREE frames. pre(%d), cur(%d)\n", instance, hw_ip,
			i_fmgr_p->queued_count[FS_FREE], i_fmgr_c->queued_count[FS_FREE]);
		return;
	}

	if (swap_frame) {
		put_frame(i_fmgr_c, i_frame_p, FS_FREE);
		put_frame(i_fmgr_p, i_frame_c, FS_FREE);
	} else {
		put_frame(i_fmgr_p, i_frame_p, FS_FREE);
		put_frame(i_fmgr_c, i_frame_c, FS_FREE);
	}

	if (swap_fro) {
		/* HW FRO */
		SET_MTNR1_MUTLI_BUFFER_ADDR_SWAP(frame->num_buffers, i_frame_p->planes,
			i_frame_p->dvaddr_buffer, i_frame_c->dvaddr_buffer);
	} else {
		SET_MTNR1_MUTLI_BUFFER_ADDR(
			frame->num_buffers, i_frame_p->planes, i_frame_p->dvaddr_buffer);
		SET_MTNR1_MUTLI_BUFFER_ADDR(
			frame->num_buffers, i_frame_c->planes, i_frame_c->dvaddr_buffer);
	}

	in->sbwc_type = out->sbwc_type;
	in->sbwc_quality_control = out->sbwc_quality_control;

	/* prev yuv */
	in->plane = i_frame_p->planes;
	CALL_HW_OPS(hw_ip, dma_cfg, sd_p->name, hw_ip, frame, 0, frame->num_buffers, &in->cmd,
		in->plane, in_dva, i_frame_p->dvaddr_buffer);

	/* output yuv */
	out->plane = i_frame_c->planes;
	CALL_HW_OPS(hw_ip, dma_cfg, sd_c->name, hw_ip, frame, 0, frame->num_buffers, &out->cmd,
		out->plane, out_dva, i_frame_c->dvaddr_buffer);
}

static inline int __check_recursive_nr_2nd_iter(struct is_frame *frame)
{
	if (!frame->node_group)
		return 0;

#if IS_ENABLED(ENABLE_RECURSIVE_NR)
	return frame->node_group->leader.recursiveNrType == NODE_RECURSIVE_NR_TYPE_2ND;
#else
	return 0;
#endif
}

static int __config_mixer_buffers(struct is_hw_ip *hw_ip, struct is_frame *frame,
	struct is_mtnr1_config *config, u32 cmd_prev_in, u32 cmd_prev_wgt_in, u32 cmd_prev_out,
	u32 cmd_prev_wgt_out, bool dvnr_1st_mode)
{
	int ret;
	u32 instance = frame->instance;
	struct is_hw_mtnr1 *hw_mtnr = GET_HW(hw_ip);
	struct mtnr_param_set *param_set = &hw_mtnr->param_set[instance];

	if (config->mixerL1_en) {
		ret = __is_hw_mtnr1_alloc_buffer(instance, hw_ip, param_set, config);
		if (ret) {
			mserr_hw("__is_hw_mtnr1_alloc_buffer is fail", instance, hw_ip);
			return ret;
		}

		if (param_set->tnr_op_mode || (cmd_prev_in && cmd_prev_out) || dvnr_1st_mode) {
			is_hw_mtnr1_set_yuv_buffer(hw_ip, frame);
		} else {
			is_hw_mtnr1_set_i_buffer(hw_ip, frame, config,
				MTNR1_SD_IN_L1_YUV, MTNR1_SD_OUT_L1_YUV);
			is_hw_mtnr1_set_i_buffer(hw_ip, frame, config,
				MTNR1_SD_IN_L2_YUV, MTNR1_SD_OUT_L2_YUV);
			is_hw_mtnr1_set_i_buffer(hw_ip, frame, config,
				MTNR1_SD_IN_L3_YUV, MTNR1_SD_OUT_L3_YUV);
			is_hw_mtnr1_set_i_buffer(hw_ip, frame, config,
				MTNR1_SD_IN_L4_YUV, MTNR1_SD_OUT_L4_YUV);
		}

		if (cmd_prev_wgt_in && cmd_prev_wgt_out)
			is_hw_mtnr1_set_wgt_buffer(hw_ip, frame);
		else if (!dvnr_1st_mode)
			is_hw_mtnr1_set_i_buffer(hw_ip, frame, config,
				MTNR1_SD_IN_L1_WGT, MTNR1_SD_OUT_L1_WGT);
	} else {
		__is_hw_mtnr1_free_buffer(instance, hw_ip);
	}

	return 0;
}

static int __config_mixer_buffers_2nr(
	struct is_hw_ip *hw_ip, struct is_frame *frame, struct is_mtnr1_config *config,
	u32 cmd_prev_in, u32 cmd_prev_out)
{
	int ret;
	u32 instance = frame->instance;
	struct is_hw_mtnr1 *hw_mtnr = GET_HW(hw_ip);
	struct mtnr_param_set *param_set = &hw_mtnr->param_set[instance];

	if (config->mixerL1_en) {
		ret = __is_hw_mtnr1_alloc_buffer_2nr(instance, hw_ip, param_set, config);
		if (ret)
			return ret;

		if (param_set->tnr_op_mode || (cmd_prev_in && cmd_prev_out)) {
			is_hw_mtnr1_set_yuv_buffer(hw_ip, frame);
		} else {
			is_hw_mtnr1_set_i_buffer(hw_ip, frame, config, MTNR1_SD_IN_L1_YUV_2NR,
					MTNR1_SD_OUT_L1_YUV_2NR);
			is_hw_mtnr1_set_i_buffer(hw_ip, frame, config, MTNR1_SD_IN_L2_YUV_2NR,
					MTNR1_SD_OUT_L2_YUV_2NR);
			is_hw_mtnr1_set_i_buffer(hw_ip, frame, config, MTNR1_SD_IN_L3_YUV_2NR,
					MTNR1_SD_OUT_L3_YUV_2NR);
			is_hw_mtnr1_set_i_buffer(hw_ip, frame, config, MTNR1_SD_IN_L4_YUV_2NR,
					MTNR1_SD_OUT_L4_YUV_2NR);
		}

		is_hw_mtnr1_set_i_buffer(hw_ip, frame, config, MTNR1_SD_IN_L1_WGT_2NR,
			MTNR1_SD_OUT_L1_WGT_2NR);
	} else {
		__is_hw_mtnr1_free_buffer_2nr(instance, hw_ip);
	}

	return 0;
}

static void _is_hw_mtnr1_s_cmd(struct is_hw_mtnr1 *hw, struct c_loader_buffer *clb, u32 fcount,
	struct pablo_common_ctrl_cmd *cmd)
{
	cmd->set_mode = PCC_APB_DIRECT;
	cmd->fcount = fcount;
	cmd->int_grp_en = mtnr1_hw_g_int_grp_en();

	if (!clb)
		return;

	cmd->cl.base_addr = clb->header_dva;
	cmd->cl.header_num = clb->num_of_headers;
	cmd->set_mode = PCC_DMA_DIRECT;
}

static inline u32 is_l0_bypass(struct is_hw_ip *hw_ip, struct is_frame *frame)
{
	u32 bypass = 0;
	void *addr = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_config, DEV_HW_MTNR0, frame);

	if (addr)
		bypass = ((struct is_mtnr0_config *)(addr + sizeof(u32)))->L0_bypass;

	return bypass;
}

static inline u32 is_mixerl0_mode(struct is_hw_ip *hw_ip, struct is_frame *frame)
{
	u32 mixerl0_mode = 0;
	void *addr = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_config, DEV_HW_MTNR0, frame);

	if (addr)
		mixerl0_mode = ((struct is_mtnr0_config *)(addr + sizeof(u32)))->mixerL0_mode;

	return mixerl0_mode;
}

static inline struct is_mtnr1_config *
__get_mtnr1_config(struct is_hw_ip *hw_ip, struct mtnr_param_set *param_set, u32 instance)
{
	struct is_hw_mtnr1 *hw_mtnr = GET_HW(hw_ip);

	return (!CHK_DVNR_1ST_MODE(param_set->tnr_mode) ?
			&hw_mtnr->config[instance][MTNR1_MODE_NORMAL] :
			&hw_mtnr->config[instance][MTNR1_MODE_GEOMATCH]);
}

static inline int __mtnr1_valid_check_tnr_op_mode(u32 instance, struct is_hw_ip *hw_ip,
		u32 fcnt, u32 tnr_op_mode,
		struct is_multi_layer cmd_prev_in, struct is_multi_layer cmd_prev_out,
		struct mtnr_param_set *param_set)
{
	if (!tnr_op_mode)
		return 0;

	if (param_set->rdma_prev_l1.cmd && !cmd_prev_in.l1)
		goto err;

	if (param_set->rdma_prev_l2.cmd && !cmd_prev_in.l2)
		goto err;

	if (param_set->rdma_prev_l3.cmd && !cmd_prev_in.l3)
		goto err;

	if (param_set->rdma_prev_l4.cmd && !cmd_prev_in.l4)
		goto err;

	if (param_set->wdma_prev_l1.cmd && !cmd_prev_out.l1)
		goto err;

	if (param_set->wdma_prev_l2.cmd && !cmd_prev_out.l2)
		goto err;

	if (param_set->wdma_prev_l3.cmd && !cmd_prev_out.l3)
		goto err;

	if (param_set->wdma_prev_l4.cmd && !cmd_prev_out.l4)
		goto err;

	return 0;

err:
	mserr_hw("[F:%d] prev in(%d,%d,%d,%d), out(%d,%d,%d,%d), rdma(%d,%d,%d,%d), wdma(%d,%d,%d,%d)",
			instance, hw_ip, fcnt,
			cmd_prev_in.l1, cmd_prev_in.l2, cmd_prev_in.l3, cmd_prev_in.l4,
			cmd_prev_out.l1, cmd_prev_out.l2, cmd_prev_out.l3, cmd_prev_out.l4,
			param_set->rdma_prev_l1.cmd,
			param_set->rdma_prev_l2.cmd,
			param_set->rdma_prev_l3.cmd,
			param_set->rdma_prev_l4.cmd,
			param_set->wdma_prev_l1.cmd,
			param_set->wdma_prev_l2.cmd,
			param_set->wdma_prev_l3.cmd,
			param_set->wdma_prev_l4.cmd);
	return -EINVAL;
}

static void _is_hw_mtnr1_s_delay(struct is_hw_ip *hw_ip, struct pablo_common_ctrl *pcc,
				 struct is_frame *frame)
{
	struct pablo_common_ctrl_time_cfg time_cfg;

	time_cfg.vvalid = frame->shot_timeout * 1000; /* ms -> us */
	time_cfg.post_frame_gap = 0;
	time_cfg.freq = hw_ip->hardware->dvfs_freq[IS_DVFS_ISP];

	CALL_PCC_OPS(pcc, set_delay, pcc, &time_cfg);
}

static int is_hw_mtnr1_shot(struct is_hw_ip *hw_ip, struct is_frame *frame, ulong hw_map)
{
	struct is_hw_mtnr1 *hw_mtnr;
	struct is_param_region *param_region;
	struct mtnr_param_set *param_set;
	u32 fcount, instance;
	u32 cur_idx;
	u32 set_id;
	int ret, i;
	struct is_multi_layer cmd_input = { 0, }, cmd_segconf = { 0, }, cmd_prev_in = { 0, }, cmd_prev_out = { 0, };
	u32 cmd_mv_geomatch_in;
	u32 cmd_prev_wgt_in_l1;
	u32 cmd_prev_wgt_out_l1;
	u32 strip_index, strip_total_count, strip_repeat_num, strip_repeat_idx;
	struct is_mtnr1_config *config;
	bool do_blk_cfg;
	bool skip = false;
	struct c_loader_buffer clb;
	struct pablo_common_ctrl_frame_cfg frame_cfg = {
		0,
	};
	struct pablo_common_ctrl *pcc;
	bool dvnr_1st_mode = false;

	instance = frame->instance;
	msdbgs_hw(2, "[F:%d]shot(%d)\n", instance, hw_ip, frame->fcount, frame->cur_buf_index);

	if (!test_bit_variables(hw_ip->id, &hw_map))
		return 0;

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	if (!hw_ip->hardware) {
		mserr_hw("failed to get hardware", instance, hw_ip);
		return -EINVAL;
	}

	hw_mtnr = GET_HW(hw_ip);
	pcc = hw_mtnr->pcc;
	param_set = &hw_mtnr->param_set[instance];
	param_region = frame->parameter;
	fcount = frame->fcount;

	if (hw_ip->internal_fcount[instance] != 0)
		hw_ip->internal_fcount[instance] = 0;

	if (frame->shot_ext) {
		if ((param_set->tnr_mode != frame->shot_ext->tnr_mode) &&
			(!CHK_DVNR_2ND_MODE(hw_mtnr->tnr_mode[instance]) ||
			!CHK_DVNR_MODE(frame->shot_ext->tnr_mode)))
			msinfo_hw("[F:%d] TNR mode is changed (%d -> %d)\n", instance, hw_ip,
				frame->fcount, param_set->tnr_mode, frame->shot_ext->tnr_mode);

		if (!CHK_DVNR_1ST_MODE(frame->shot_ext->tnr_mode))
			hw_mtnr->tnr_mode[instance] = frame->shot_ext->tnr_mode;
		param_set->tnr_mode = frame->shot_ext->tnr_mode;

		if (is_get_debug_param(IS_DEBUG_PARAM_HW) >= 2 ||
			param_set->tnr_op_mode != frame->shot_ext->tnr_op_mode)
			msinfo_hw("[F:%d] TNR op mode is changed (%d -> %d)\n", instance, hw_ip,
				frame->fcount, param_set->tnr_op_mode, frame->shot_ext->tnr_op_mode);
		param_set->tnr_op_mode = frame->shot_ext->tnr_op_mode;
	} else {
		mswarn_hw("frame->shot_ext is null", instance, hw_ip);
		hw_mtnr->tnr_mode[instance] = TNR_PROCESSING_PREVIEW_POST_ON;
		param_set->tnr_mode = TNR_PROCESSING_PREVIEW_POST_ON;
		param_set->tnr_op_mode = 0;
	}

	__is_hw_mtnr1_update_param(hw_ip, param_region, param_set, frame->pmap, instance);

	/* DMA settings */
	cur_idx = frame->cur_buf_index;

	cmd_input.l1 = CALL_HW_OPS(hw_ip, dma_cfg, "mtnr1_l1", hw_ip, frame, cur_idx,
		frame->num_buffers, &param_set->rdma_cur_l1.cmd, param_set->rdma_cur_l1.plane,
		param_set->input_dva_cur_l1, frame->dva_mtnr1_out_cur_l1_yuv);
	cmd_input.l2 = CALL_HW_OPS(hw_ip, dma_cfg, "mtnr1_l2", hw_ip, frame, cur_idx,
		frame->num_buffers, &param_set->rdma_cur_l2.cmd, param_set->rdma_cur_l2.plane,
		param_set->input_dva_cur_l2, frame->dva_mtnr1_out_cur_l2_yuv);
	cmd_input.l3 = CALL_HW_OPS(hw_ip, dma_cfg, "mtnr1_l3", hw_ip, frame, cur_idx,
		frame->num_buffers, &param_set->rdma_cur_l3.cmd, param_set->rdma_cur_l3.plane,
		param_set->input_dva_cur_l3, frame->dva_mtnr1_out_cur_l3_yuv);
	cmd_input.l4 = CALL_HW_OPS(hw_ip, dma_cfg, "mtnr1_l4", hw_ip, frame, cur_idx,
		frame->num_buffers, &param_set->rdma_cur_l4.cmd, param_set->rdma_cur_l4.plane,
		param_set->input_dva_cur_l4, frame->dva_mtnr1_out_cur_l4_yuv);

	if (!cmd_input.l1 || !cmd_input.l2 || !cmd_input.l3 || !cmd_input.l4) {
		mserr_hw("invalid input cmd[%d,%d,%d,%d]", instance, hw_ip, cmd_input.l1,
			cmd_input.l2, cmd_input.l3, cmd_input.l4);
		return -EINVAL;
	}

	cmd_mv_geomatch_in = CALL_HW_OPS(hw_ip, dma_cfg, "mtnr1_mv_geomatch", hw_ip, frame, cur_idx,
		frame->num_buffers, &param_set->rdma_mv_geomatch.cmd,
		param_set->rdma_mv_geomatch.plane, param_set->input_dva_mv_geomatch,
		frame->dva_mtnr0_out_mv_geomatch);

	cmd_segconf.l1 = CALL_HW_OPS(hw_ip, dma_cfg, "seg_l1", hw_ip, frame, cur_idx,
		frame->num_buffers, &param_set->rdma_seg_l1.cmd, param_set->rdma_seg_l1.plane,
		param_set->input_dva_seg_l1, frame->dva_mtnr1_out_seg_l1);
	cmd_segconf.l2 = CALL_HW_OPS(hw_ip, dma_cfg, "seg_l2", hw_ip, frame, cur_idx,
		frame->num_buffers, &param_set->rdma_seg_l2.cmd, param_set->rdma_seg_l2.plane,
		param_set->input_dva_seg_l2, frame->dva_mtnr1_out_seg_l2);
	cmd_segconf.l3 = CALL_HW_OPS(hw_ip, dma_cfg, "seg_l3", hw_ip, frame, cur_idx,
		frame->num_buffers, &param_set->rdma_seg_l3.cmd, param_set->rdma_seg_l3.plane,
		param_set->input_dva_seg_l3, frame->dva_mtnr1_out_seg_l3);
	cmd_segconf.l4 = CALL_HW_OPS(hw_ip, dma_cfg, "seg_l4", hw_ip, frame, cur_idx,
		frame->num_buffers, &param_set->rdma_seg_l4.cmd, param_set->rdma_seg_l4.plane,
		param_set->input_dva_seg_l4, frame->dva_mtnr1_out_seg_l4);

	cmd_prev_in.l1 = param_set->rdma_prev_l1.cmd;
	cmd_prev_in.l2 = param_set->rdma_prev_l2.cmd;
	cmd_prev_in.l3 = param_set->rdma_prev_l3.cmd;
	cmd_prev_in.l4 = param_set->rdma_prev_l4.cmd;
	cmd_prev_wgt_in_l1 = param_set->rdma_prev_l1_wgt.cmd;

	cmd_prev_out.l1 = param_set->wdma_prev_l1.cmd;
	cmd_prev_out.l2 = param_set->wdma_prev_l2.cmd;
	cmd_prev_out.l3 = param_set->wdma_prev_l3.cmd;
	cmd_prev_out.l4 = param_set->wdma_prev_l4.cmd;
	cmd_prev_wgt_out_l1 = param_set->wdma_prev_l1_wgt.cmd;

	param_set->instance_id = instance;
	param_set->fcount = fcount;

	/* FRO */
	hw_ip->num_buffers = frame->num_buffers;
	frame_cfg.num_buffers = frame->num_buffers;

	strip_index = param_set->stripe_input.index;
	strip_total_count = param_set->stripe_input.total_count;
	strip_repeat_num = param_set->stripe_input.repeat_num;
	strip_repeat_idx = param_set->stripe_input.repeat_idx;

	if (IS_ENABLED(SKIP_ISP_SHOT_FOR_MULTI_SHOT)) {
		if (hw_mtnr->repeat_instance != instance)
			hw_mtnr->repeat_state = 0;

		if (frame_cfg.num_buffers > 1 || strip_total_count > 1 || strip_repeat_num > 1)
			hw_mtnr->repeat_state++;
		else
			hw_mtnr->repeat_state = 0;

		if (hw_mtnr->repeat_state > 1 &&
			(!pablo_is_first_shot(frame_cfg.num_buffers, cur_idx) ||
				!pablo_is_first_shot(strip_total_count, strip_index) ||
				!pablo_is_first_shot(strip_repeat_num, strip_repeat_idx)))
			skip = true;

		hw_mtnr->repeat_instance = instance;
	}

	msdbgs_hw(2,
		"[F:%d] repeat_state(%d), batch(%d, %d), strip(%d, %d), repeat(%d, %d), skip(%d)",
		instance, hw_ip, frame->fcount, hw_mtnr->repeat_state, frame_cfg.num_buffers,
		cur_idx, strip_total_count, strip_index, strip_repeat_num, strip_repeat_idx, skip);

	config = __get_mtnr1_config(hw_ip, param_set, instance);
	if (!IS_ENABLED(IRTA_CALL)) {
		config->imgL1_bit = 12;
		config->wgtL1_bit = 8;
	}

	if (unlikely(hw_mtnr1_dbg_is_enabled(MTNR1_DBG_TNR))) {
		config->mixerL1_still_en = 0;
		info("[TNR] mixerL1_mode %d\n", config->mixerL1_mode);
		config->mixerL1_en = 1;

		param_set->wdma_prev_l1.width = param_set->rdma_cur_l1.width;
		param_set->wdma_prev_l1.dma_crop_width = param_set->rdma_cur_l1.dma_crop_width;
		param_set->wdma_prev_l1.height = param_set->rdma_cur_l1.height;
		param_set->wdma_prev_l1.sbwc_type = param_set->rdma_cur_l1.sbwc_type;
		param_set->wdma_prev_l2.width = param_set->rdma_cur_l2.width;
		param_set->wdma_prev_l2.dma_crop_width = param_set->rdma_cur_l2.dma_crop_width;
		param_set->wdma_prev_l2.height = param_set->rdma_cur_l2.height;
		param_set->wdma_prev_l2.sbwc_type = param_set->rdma_cur_l2.sbwc_type;
		param_set->wdma_prev_l3.width = param_set->rdma_cur_l3.width;
		param_set->wdma_prev_l3.dma_crop_width = param_set->rdma_cur_l3.dma_crop_width;
		param_set->wdma_prev_l3.height = param_set->rdma_cur_l3.height;
		param_set->wdma_prev_l3.sbwc_type = param_set->rdma_cur_l3.sbwc_type;
		param_set->wdma_prev_l4.width = param_set->rdma_cur_l4.width;
		param_set->wdma_prev_l4.dma_crop_width = param_set->rdma_cur_l4.dma_crop_width;
		param_set->wdma_prev_l4.height = param_set->rdma_cur_l4.height;
		param_set->wdma_prev_l4.sbwc_type = param_set->rdma_cur_l4.sbwc_type;
	}

	/* temp direct set */
	set_id = COREX_DIRECT;

	/* reset CLD buffer */
	clb.num_of_headers = 0;
	clb.num_of_values = 0;
	clb.num_of_pairs = 0;

	clb.header_dva = hw_mtnr->dva_c_loader_header;
	clb.payload_dva = hw_mtnr->dva_c_loader_payload;

	clb.clh = (struct c_loader_header *)hw_mtnr->kva_c_loader_header;
	clb.clp = (struct c_loader_payload *)hw_mtnr->kva_c_loader_payload;

	CALL_PCC_OPS(pcc, set_qch, pcc, true);

	mtnr1_hw_s_core(get_base(hw_ip), set_id);

	do_blk_cfg = CALL_HW_HELPER_OPS(
		hw_ip, set_rta_regs, instance, set_id, skip, frame, (void *)&clb);
	if (unlikely(do_blk_cfg))
		__is_hw_mtnr1_update_block_reg(hw_ip, param_set, instance, set_id);

	dvnr_1st_mode = CHK_DVNR_1ST_MODE(param_set->tnr_mode);
	__is_hw_mtnr1_set_dma_cmd(param_set, instance, config, dvnr_1st_mode);

	__is_hw_mtnr1_set_otf_cmd(param_set, instance, config, is_l0_bypass(hw_ip, frame),
		is_mixerl0_mode(hw_ip, frame), dvnr_1st_mode);

	if (config->mvc_en && !cmd_mv_geomatch_in) {
		mswarn_hw("MVC is enabled, but mv buffer is disabled", instance, hw_ip);
		ret = -EINVAL;
		goto shot_fail_recovery;
	}

	ret = __is_hw_mtnr1_set_size_regs(hw_ip, param_set, instance, frame, set_id, &frame_cfg);
	if (ret) {
		mserr_hw("__is_hw_mtnr1_set_size_regs is fail", instance, hw_ip);
		goto shot_fail_recovery;
	}

	if (unlikely(hw_mtnr1_dbg_is_enabled(MTNR1_DBG_DTP)))
		mtnr1_hw_s_dtp(get_base(hw_ip), 1, MTNR1_DTP_COLOR_BAR, 0, 0, 0,
			MTNR1_DTP_COLOR_BAR_BT601);

	ret = __mtnr1_valid_check_tnr_op_mode(instance, hw_ip, fcount,
				param_set->tnr_op_mode,
				cmd_prev_in, cmd_prev_out, param_set);
	if (ret)
		goto shot_fail_recovery;

	if (__check_recursive_nr_2nd_iter(frame)) {
		ret = __config_mixer_buffers_2nr(hw_ip, frame, config,
			(cmd_prev_in.l1 && cmd_prev_in.l2 && cmd_prev_in.l3 && cmd_prev_in.l4),
			(cmd_prev_out.l1 && cmd_prev_out.l2 && cmd_prev_out.l3 && cmd_prev_out.l4));
		if (ret)
			goto shot_fail_recovery;
	} else {
		ret = __config_mixer_buffers(hw_ip, frame, config,
			(cmd_prev_in.l1 && cmd_prev_in.l2 && cmd_prev_in.l3 && cmd_prev_in.l4),
			cmd_prev_wgt_in_l1,
			(cmd_prev_out.l1 && cmd_prev_out.l2 && cmd_prev_out.l3 && cmd_prev_out.l4),
			cmd_prev_wgt_out_l1, dvnr_1st_mode);
		if (ret)
			goto shot_fail_recovery;
	}

	mtnr1_hw_s_seg_otf_to_msnr(get_base(hw_ip), param_set->rdma_seg_l1.cmd);

	mtnr1_hw_s_still_last_frame_en(get_base(hw_ip), config->still_last_frame_en);

	for (i = MTNR1_RDMA_CUR_L1_Y; i < MTNR1_RDMA_MAX; i++) {
		ret = __is_hw_mtnr1_set_rdma(hw_ip, hw_mtnr, param_set, instance, i, set_id);
		if (ret) {
			mserr_hw("__is_hw_mtnr1_set_rdma is fail", instance, hw_ip);
			goto shot_fail_recovery;
		}
	}

	for (i = MTNR1_WDMA_PREV_L1_Y; i < MTNR1_WDMA_MAX; i++) {
		ret = __is_hw_mtnr1_set_wdma(hw_ip, hw_mtnr, param_set, instance, i, set_id);
		if (ret) {
			mserr_hw("__is_hw_mtnr1_set_wdma is fail", instance, hw_ip);
			goto shot_fail_recovery;
		}
	}

	if (param_region->mtnr.control.strgen == CONTROL_COMMAND_START) {
		msdbg_hw(2, "STRGEN input\n", instance, hw_ip);
		mtnr1_hw_s_strgen(get_base(hw_ip), set_id);
	}

	pmio_cache_fsync(hw_ip->pmio, (void *)&clb, PMIO_FORMATTER_PAIR);

	if (clb.num_of_pairs > 0)
		clb.num_of_headers++;

	CALL_BUFOP(hw_mtnr->pb_c_loader_payload, sync_for_device, hw_mtnr->pb_c_loader_payload, 0,
		hw_mtnr->pb_c_loader_payload->size, DMA_TO_DEVICE);
	CALL_BUFOP(hw_mtnr->pb_c_loader_header, sync_for_device, hw_mtnr->pb_c_loader_header, 0,
		hw_mtnr->pb_c_loader_header->size, DMA_TO_DEVICE);

	CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, fcount, DEBUG_POINT_ADD_TO_CMDQ);

	_is_hw_mtnr1_s_cmd(hw_mtnr, &clb, fcount, &frame_cfg.cmd);

	if (unlikely(hw_mtnr1_dbg_is_enabled(MTNR1_DBG_TNR))) {
		config->mixerL1_mode++;
		config->mixerL1_mode %= 3;
	}

	set_bit(HW_CONFIG, &hw_ip->state);

shot_fail_recovery:
	/* Restore CMDs in param_set. */
	param_set->rdma_prev_l1.cmd = cmd_prev_in.l1;
	param_set->rdma_prev_l2.cmd = cmd_prev_in.l2;
	param_set->rdma_prev_l3.cmd = cmd_prev_in.l3;
	param_set->rdma_prev_l4.cmd = cmd_prev_in.l4;
	param_set->rdma_prev_l1_wgt.cmd = cmd_prev_wgt_in_l1;
	param_set->wdma_prev_l1.cmd = cmd_prev_out.l1;
	param_set->wdma_prev_l2.cmd = cmd_prev_out.l2;
	param_set->wdma_prev_l3.cmd = cmd_prev_out.l3;
	param_set->wdma_prev_l4.cmd = cmd_prev_out.l4;
	param_set->wdma_prev_l1_wgt.cmd = cmd_prev_wgt_out_l1;
	param_set->rdma_mv_geomatch.cmd = cmd_mv_geomatch_in;

	if (!ret) {
		_is_hw_mtnr1_s_delay(hw_ip, pcc, frame);

		ret = CALL_PCC_OPS(pcc, shot, pcc, &frame_cfg);
		if (ret)
			mserr_hw("[F:%d] pcc shot fail", instance, hw_ip, frame->fcount);
	}

	CALL_PCC_OPS(pcc, set_qch, pcc, false);

	return ret;
}

static int is_hw_mtnr1_get_meta(struct is_hw_ip *hw_ip, struct is_frame *frame, ulong hw_map)
{
	return 0;
}

static int is_hw_mtnr1_get_cap_meta(
	struct is_hw_ip *hw_ip, ulong hw_map, u32 instance, u32 fcount, u32 size, ulong addr)
{
	return 0;
}

static int is_hw_mtnr1_frame_ndone(
	struct is_hw_ip *hw_ip, struct is_frame *frame, enum ShotErrorType done_type)
{
	int ret = 0;
	int output_id;

	output_id = IS_HW_CORE_END;
	if (test_bit(hw_ip->id, &frame->core_flag))
		ret = CALL_HW_OPS(hw_ip, frame_done, hw_ip, frame, -1, output_id, done_type, false);

	return ret;
}

static int is_hw_mtnr1_load_setfile(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map)
{
	return 0;
}

static int is_hw_mtnr1_apply_setfile(
	struct is_hw_ip *hw_ip, u32 scenario, u32 instance, ulong hw_map)
{
	return 0;
}

static int is_hw_mtnr1_delete_setfile(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map)
{
	return 0;
}

static int is_hw_mtnr1_restore(struct is_hw_ip *hw_ip, u32 fcount)
{
	struct is_hw_mtnr1 *hw_mtnr;
	struct pablo_common_ctrl *pcc;
	struct pablo_common_ctrl_cfg cfg = {
		0,
	};
	u32 instance = atomic_read(&hw_ip->instance);

	msinfo_hw("[F%d]%s:\n", instance, hw_ip, fcount, __func__);

	if (!test_bit(HW_OPEN, &hw_ip->state))
		return -EINVAL;

	if (__is_hw_mtnr1_s_common_reg(hw_ip, instance)) {
		mserr_hw("[F%d]s_common_reg fail", instance, hw_ip, fcount);
		return -ENODEV;
	}

	if (pmio_reinit_cache(hw_ip->pmio, &hw_ip->pmio_config)) {
		pmio_cache_set_bypass(hw_ip->pmio, true);
		mserr_hw("[F%d]failed to reinit PMIO cache, set bypass", instance, hw_ip, fcount);
		return -EINVAL;
	}

	hw_mtnr = GET_HW(hw_ip);
	pcc = hw_mtnr->pcc;

	cfg.fs_mode = PCC_ASAP;
	mtnr1_hw_g_int_en(cfg.int_en);
	CALL_PCC_OPS(pcc, enable, pcc, &cfg);

	return 0;
}

static int is_hw_mtnr1_set_regs(struct is_hw_ip *hw_ip, u32 chain_id, u32 instance, u32 fcount,
	struct cr_set *regs, u32 regs_size)
{
	return 0;
}

static int is_hw_mtnr1_dump_regs(struct is_hw_ip *hw_ip, u32 instance, u32 fcount, struct cr_set *regs,
			  u32 regs_size, u32 mode)
{
	struct is_common_dma *dma;
	struct is_hw_mtnr1 *hw_mtnr = GET_HW(hw_ip);
	struct pablo_common_ctrl *pcc = hw_mtnr->pcc;
	u32 i;
	int ret = 0;

	CALL_PCC_OPS(pcc, set_qch, pcc, true);

	switch (mode) {
	case IS_REG_DUMP_CR:
		mtnr1_hw_dump(hw_ip->pmio, IS_REG_DUMP_DBG_STATE, IS_REG_DUMP_TO_MLOG);
		mtnr1_hw_dump(hw_ip->pmio, mode, IS_REG_DUMP_TO_MLOG);
		break;
	case IS_REG_DUMP_DMA:
		for (i = MTNR1_RDMA_CUR_L1_Y; i < MTNR1_RDMA_MAX; i++) {
			dma = &hw_mtnr->rdma[i];
			CALL_DMA_OPS(dma, dma_print_info, 0);
		}

		for (i = MTNR1_WDMA_PREV_L1_Y; i < MTNR1_WDMA_MAX; i++) {
			dma = &hw_mtnr->wdma[i];
			CALL_DMA_OPS(dma, dma_print_info, 0);
		}
		break;
	default:
		ret = -EINVAL;
	}

	CALL_PCC_OPS(pcc, set_qch, pcc, false);
	return ret;
}

#define CMP_CONFIG(old, new, f)                                                                    \
	{                                                                                          \
		if (old->f != new->f || is_get_debug_param(IS_DEBUG_PARAM_HW) >= 2)                \
			msinfo_hw("[F:%d] MTNR1 " #f ": %d -> %d", instance, hw_ip, fcount,        \
				  old->f, new->f);                                                 \
	}

#define CMP_CONFIG_SIZE(old, new, f1, f2)                                                          \
	{                                                                                          \
		if (old->f1 != new->f1 || old->f2 != new->f2 ||                                    \
		    is_get_debug_param(IS_DEBUG_PARAM_HW) >= 2)                                    \
			msinfo_hw("[F:%d] MTNR1 " #f1 " x " #f2 ": %dx%d -> %dx%d", instance,      \
				  hw_ip, fcount, old->f1, old->f2, new->f1, new->f2);              \
	}

static int is_hw_mtnr1_set_config(
	struct is_hw_ip *hw_ip, u32 chain_id, u32 instance, u32 fcount, void *conf)
{
	struct is_hw_mtnr1 *hw_mtnr = GET_HW(hw_ip);
	struct is_mtnr1_config *config = (struct is_mtnr1_config *)conf;
	struct is_mtnr1_config *mtnr1_config =
		__get_mtnr1_config(hw_ip, &hw_mtnr->param_set[instance], instance);

	FIMC_BUG(!conf);

	CMP_CONFIG(mtnr1_config, config, still_last_frame_en);

	CMP_CONFIG(mtnr1_config, config, mvc_en);
	CMP_CONFIG_SIZE(mtnr1_config, config, mvc_in_w, mvc_in_h);
	CMP_CONFIG_SIZE(mtnr1_config, config, mvc_out_w, mvc_out_h);

	CMP_CONFIG(mtnr1_config, config, geomatchL1_en);
	CMP_CONFIG(mtnr1_config, config, mixerL1_en);
	CMP_CONFIG(mtnr1_config, config, mixerL1_mode);
	CMP_CONFIG(mtnr1_config, config, mixerL1_still_en);

	CMP_CONFIG(mtnr1_config, config, geomatchL2_en);
	CMP_CONFIG(mtnr1_config, config, mixerL2_en);
	CMP_CONFIG(mtnr1_config, config, mixerL2_mode);
	CMP_CONFIG(mtnr1_config, config, mixerL2_still_en);

	CMP_CONFIG(mtnr1_config, config, geomatchL3_en);
	CMP_CONFIG(mtnr1_config, config, mixerL3_en);
	CMP_CONFIG(mtnr1_config, config, mixerL3_mode);
	CMP_CONFIG(mtnr1_config, config, mixerL3_still_en);

	CMP_CONFIG(mtnr1_config, config, geomatchL4_en);
	CMP_CONFIG(mtnr1_config, config, mixerL4_en);
	CMP_CONFIG(mtnr1_config, config, mixerL4_mode);
	CMP_CONFIG(mtnr1_config, config, mixerL4_still_en);

	CMP_CONFIG(mtnr1_config, config, mixerL1_contents_aware_isp_en);
	CMP_CONFIG(mtnr1_config, config, mixerL2_contents_aware_isp_en);
	CMP_CONFIG(mtnr1_config, config, mixerL3_contents_aware_isp_en);
	CMP_CONFIG(mtnr1_config, config, mixerL4_contents_aware_isp_en);

	if (config->mixerL1_still_en)
		config->imgL1_bit = 12;
	else
		CMP_CONFIG(mtnr1_config, config, imgL1_bit);

	if (config->mixerL2_still_en)
		config->imgL2_bit = 12;
	else
		CMP_CONFIG(mtnr1_config, config, imgL2_bit);

	if (config->mixerL3_still_en)
		config->imgL3_bit = 12;
	else
		CMP_CONFIG(mtnr1_config, config, imgL3_bit);

	if (config->mixerL4_still_en)
		config->imgL4_bit = 12;
	else
		CMP_CONFIG(mtnr1_config, config, imgL4_bit);

	if (config->imgL1_bit != 8 && config->imgL1_bit != 10 && config->imgL1_bit != 12) {
		mswarn_hw("[F:%d] imgL1_bit(%d) is not valid", instance, hw_ip, fcount,
			  config->imgL1_bit);
		config->imgL1_bit = 12;
	}
	if (config->imgL2_bit != 8 && config->imgL2_bit != 10 && config->imgL2_bit != 12) {
		mswarn_hw("[F:%d] imgL2_bit(%d) is not valid", instance, hw_ip, fcount,
			  config->imgL2_bit);
		config->imgL2_bit = 12;
	}
	if (config->imgL3_bit != 8 && config->imgL3_bit != 10 && config->imgL3_bit != 12) {
		mswarn_hw("[F:%d] imgL3_bit(%d) is not valid", instance, hw_ip, fcount,
			  config->imgL3_bit);
		config->imgL3_bit = 12;
	}
	if (config->imgL4_bit != 8 && config->imgL4_bit != 10 && config->imgL4_bit != 12) {
		mswarn_hw("[F:%d] imgL4_bit(%d) is not valid", instance, hw_ip, fcount,
			  config->imgL4_bit);
		config->imgL4_bit = 12;
	}

	if (config->mixerL1_still_en)
		config->wgtL1_bit = 8;
	else
		CMP_CONFIG(mtnr1_config, config, wgtL1_bit);

	if (config->mixerL2_still_en)
		config->wgtL2_bit = 8;
	else
		CMP_CONFIG(mtnr1_config, config, wgtL2_bit);

	if (config->mixerL3_still_en)
		config->wgtL3_bit = 8;
	else
		CMP_CONFIG(mtnr1_config, config, wgtL3_bit);

	if (config->mixerL4_still_en)
		config->wgtL4_bit = 8;
	else
		CMP_CONFIG(mtnr1_config, config, wgtL4_bit);

	if (config->wgtL1_bit != 4 && config->wgtL1_bit != 8) {
		mswarn_hw("[F:%d] wgtL1_bit(%d) is not valid", instance, hw_ip, fcount,
			  config->wgtL1_bit);
		config->wgtL1_bit = 8;
	}
	if (config->wgtL2_bit != 4 && config->wgtL2_bit != 8) {
		mswarn_hw("[F:%d] wgtL2_bit(%d) is not valid", instance, hw_ip, fcount,
			  config->wgtL2_bit);
		config->wgtL2_bit = 8;
	}
	if (config->wgtL3_bit != 4 && config->wgtL3_bit != 8) {
		mswarn_hw("[F:%d] wgtL3_bit(%d) is not valid", instance, hw_ip, fcount,
			  config->wgtL3_bit);
		config->wgtL3_bit = 8;
	}
	if (config->wgtL4_bit != 4 && config->wgtL4_bit != 8) {
		mswarn_hw("[F:%d] wgtL4_bit(%d) is not valid", instance, hw_ip, fcount,
			  config->wgtL4_bit);
		config->wgtL4_bit = 8;
	}

	msdbg_hw(2, "[F:%d] skip_wdma(%d)\n", instance, hw_ip, fcount, config->skip_wdma);

	memcpy(mtnr1_config, conf, sizeof(struct is_mtnr1_config));

	return 0;
}

static int is_hw_mtnr1_notify_timeout(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_mtnr1 *hw_mtnr;
	struct pablo_common_ctrl *pcc;

	hw_mtnr = GET_HW(hw_ip);
	if (!hw_mtnr) {
		mserr_hw("failed to get HW MTNR", instance, hw_ip);
		return -ENODEV;
	}

	pcc = hw_mtnr->pcc;

	CALL_PCC_OPS(pcc, set_qch, pcc, true);

	CALL_PCC_OPS(pcc, dump, pcc, PCC_DUMP_FULL);
	mtnr1_hw_dump(hw_ip->pmio, IS_REG_DUMP_DBG_STATE, IS_REG_DUMP_TO_MLOG);

	CALL_PCC_OPS(pcc, set_qch, pcc, false);

	return 0;
}

static size_t is_hw_mtnr1_dump_params(struct is_hw_ip *hw_ip, u32 instance, char *buf, size_t *rem)
{
	struct is_hw_mtnr1 *hw_mtnr = GET_HW(hw_ip);
	struct mtnr_param_set *param;
	size_t buf_size = *rem;
	char *p = buf;

	param = &hw_mtnr->param_set[instance];

	p = pablo_json_nstr(p, "hw name", hw_ip->name, strlen(hw_ip->name), rem);
	p = pablo_json_uint(p, "hw id", hw_ip->id, rem);

	p = dump_param_stripe_input(p, "stripe_input", &param->stripe_input, rem);
	p = dump_param_otf_input(p, "cin_dlfe_wgt", &param->cin_dlfe_wgt, rem);
	p = dump_param_otf_output(p, "cout_msnr_l1", &param->cout_msnr_l1, rem);
	p = dump_param_otf_output(p, "cout_msnr_l2", &param->cout_msnr_l2, rem);
	p = dump_param_otf_output(p, "cout_msnr_l3", &param->cout_msnr_l3, rem);
	p = dump_param_otf_output(p, "cout_msnr_l4", &param->cout_msnr_l4, rem);
	p = dump_param_otf_output(p, "cout_mtnr0_wgt", &param->cout_mtnr0_wgt, rem);
	p = dump_param_otf_output(p, "cout_dlfe_cur", &param->cout_dlfe_cur, rem);
	p = dump_param_otf_output(p, "cout_dlfe_prev", &param->cout_dlfe_prev, rem);
	p = dump_param_dma_input(p, "rdma_cur_l1", &param->rdma_cur_l1, rem);
	p = dump_param_dma_input(p, "rdma_cur_l2", &param->rdma_cur_l2, rem);
	p = dump_param_dma_input(p, "rdma_cur_l3", &param->rdma_cur_l3, rem);
	p = dump_param_dma_input(p, "rdma_prev_l1", &param->rdma_prev_l1, rem);
	p = dump_param_dma_input(p, "rdma_prev_l2", &param->rdma_prev_l2, rem);
	p = dump_param_dma_input(p, "rdma_prev_l3", &param->rdma_prev_l3, rem);
	p = dump_param_dma_input(p, "rdma_prev_l4", &param->rdma_prev_l4, rem);
	p = dump_param_dma_input(p, "rdma_prev_l1_wgt", &param->rdma_prev_l1_wgt, rem);
	p = dump_param_dma_input(p, "rdma_seg_l1", &param->rdma_seg_l1, rem);
	p = dump_param_dma_input(p, "rdma_seg_l2", &param->rdma_seg_l2, rem);
	p = dump_param_dma_input(p, "rdma_seg_l3", &param->rdma_seg_l3, rem);
	p = dump_param_dma_input(p, "rdma_seg_l4", &param->rdma_seg_l4, rem);
	p = dump_param_dma_output(p, "wdma_prev_l1", &param->wdma_prev_l1, rem);
	p = dump_param_dma_output(p, "wdma_prev_l2", &param->wdma_prev_l2, rem);
	p = dump_param_dma_output(p, "wdma_prev_l3", &param->wdma_prev_l3, rem);
	p = dump_param_dma_output(p, "wdma_prev_l4", &param->wdma_prev_l4, rem);
	p = dump_param_dma_output(p, "wdma_prev_l1_wgt", &param->wdma_prev_l1_wgt, rem);

	p = pablo_json_uint(p, "instance_id", param->instance_id, rem);
	p = pablo_json_uint(p, "fcount", param->fcount, rem);
	p = pablo_json_uint(p, "tnr_mode", param->tnr_mode, rem);
	p = pablo_json_uint(p, "tnr_op_mode", param->tnr_op_mode, rem);
	p = pablo_json_uint(p, "mono_mode", param->mono_mode, rem);
	p = pablo_json_bool(p, "reprocessing", param->reprocessing, rem);

	return WRITTEN(buf_size, *rem);
}

static void is_hw_mtnr1_ictrl_isr_handler(struct is_hw_ip *hw_ip, u32 type)
{
	switch (type) {
	case PABLO_INT_FRAME_END:
		if (unlikely(hw_mtnr1_dbg_is_enabled(MTNR1_DBG_S2D)))
			is_debug_s2d(true, "MTNR1_DBG_S2D");
		break;
	case PABLO_INT_SETTING_DONE:
		if (unlikely(hw_mtnr1_dbg_is_enabled(MTNR1_DBG_DUMP_REG) ||
			     hw_mtnr1_dbg_is_enabled(MTNR1_DBG_DUMP_REG_ONCE))) {
			mtnr1_hw_dump(hw_ip->pmio, IS_REG_DUMP_CR, IS_REG_DUMP_TO_KLOG);

			if (hw_mtnr1_dbg_is_enabled(MTNR1_DBG_DUMP_REG_ONCE))
				dbg_info->en[MTNR1_DBG_DUMP_REG_ONCE] = 0;
		}
		break;
	default:
		break;
	}
}

const struct is_hw_ip_ops is_hw_mtnr1_ops = {
	.open = is_hw_mtnr1_open,
	.init = is_hw_mtnr1_init,
	.deinit = is_hw_mtnr1_deinit,
	.close = is_hw_mtnr1_close,
	.enable = is_hw_mtnr1_enable,
	.disable = is_hw_mtnr1_disable,
	.shot = is_hw_mtnr1_shot,
	.set_param = is_hw_mtnr1_set_param,
	.get_meta = is_hw_mtnr1_get_meta,
	.get_cap_meta = is_hw_mtnr1_get_cap_meta,
	.frame_ndone = is_hw_mtnr1_frame_ndone,
	.load_setfile = is_hw_mtnr1_load_setfile,
	.apply_setfile = is_hw_mtnr1_apply_setfile,
	.delete_setfile = is_hw_mtnr1_delete_setfile,
	.restore = is_hw_mtnr1_restore,
	.set_regs = is_hw_mtnr1_set_regs,
	.dump_regs = is_hw_mtnr1_dump_regs,
	.set_config = is_hw_mtnr1_set_config,
	.notify_timeout = is_hw_mtnr1_notify_timeout,
	.reset = is_hw_mtnr1_reset,
	.wait_idle = is_hw_mtnr1_wait_idle,
	.dump_params = is_hw_mtnr1_dump_params,
	.ictrl_isr_handler = is_hw_mtnr1_ictrl_isr_handler,
};

int pablo_hw_mtnr1_probe(struct is_hw_ip *hw_ip, struct is_interface *itf,
	struct is_interface_ischain *itfc, int id, const char *name)
{
	int hw_slot;
	int ret = 0;

	hw_ip->ops = &is_hw_mtnr1_ops;

	hw_slot = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_slot_id, id);
	if (!valid_hw_slot_id(hw_slot)) {
		serr_hw("invalid hw_slot (%d)", hw_ip, hw_slot);
		return -EINVAL;
	}

	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler = &is_hw_mtnr1_handle_interrupt0;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].id = INTR_HWIP1;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].valid = true;

	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].handler = &is_hw_mtnr1_handle_interrupt1;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].id = INTR_HWIP2;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].valid = true;

	hw_ip->mmio_base = hw_ip->regs[REG_SETA];

	hw_dbg_info_init(&dbg_info, MTNR1_DBG_TYPE_NUM);

	if (!dbg_info) {
		serr_hw("Failed to alloc dbg_info", hw_ip);
		return -ENOMEM;
	}

	hw_ip->pmio_config.name = "mtnr1";

	hw_ip->pmio_config.mmio_base = hw_ip->regs[REG_SETA];
	hw_ip->pmio_config.phys_base = hw_ip->regs_start[REG_SETA];

	hw_ip->pmio_config.cache_type = PMIO_CACHE_NONE;

	mtnr1_hw_init_pmio_config(&hw_ip->pmio_config);

	hw_ip->pmio = pmio_init(NULL, NULL, &hw_ip->pmio_config);
	if (IS_ERR(hw_ip->pmio)) {
		err("failed to init mtnr1 PMIO: %ld", PTR_ERR(hw_ip->pmio));
		return -ENOMEM;
	}

	return ret;
}
EXPORT_SYMBOL_GPL(pablo_hw_mtnr1_probe);

void pablo_hw_mtnr1_remove(struct is_hw_ip *hw_ip)
{
	struct is_interface_ischain *itfc = hw_ip->itfc;
	int id = hw_ip->id;
	int hw_slot = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_slot_id, id);

	hw_dbg_info_free(&dbg_info);

	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].valid = false;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].valid = false;

	pmio_exit(hw_ip->pmio);
}
EXPORT_SYMBOL_GPL(pablo_hw_mtnr1_remove);

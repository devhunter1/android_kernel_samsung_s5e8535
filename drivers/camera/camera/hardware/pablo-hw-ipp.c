// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo Image Subsystem functions
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/moduleparam.h>

#include "exynos-is.h"
#include "pablo-hw-ipp.h"
#include "is-err.h"
#include "pablo-hw-api-ipp.h"
#include "is-hw.h"
#include "is-votfmgr.h"
#include "pablo-dvfs.h"
#include "pablo-obte.h"
#include "pablo-icpu-adapter.h"
#include "pablo-crta-bufmgr.h"
#include "is-interface-sensor.h"
#include "is-hw-param-debug.h"
#include "is-devicemgr.h"
#include "pablo-json.h"
#if (defined(SECURE_CAMERA_STAT_SECMAP) && SECURE_CAMERA_FACE)
#include "pablo-smc.h"
#endif

#define FAST_FPS 120 /* 120 fps */
#define REQ_CINROW_RATIO_AT_FAST_FPS 30    /* 30% */

static DEFINE_MUTEX(cmn_reg_lock);

enum is_hw_ipp_dbg_type {
	IPP_DBG_NONE = 0,
	IPP_DBG_REG_DUMP,
	IPP_DBG_S2D,
	IPP_DBG_WDMA_OFF,
	IPP_DBG_REG_DUMP_ON_START,
	IPP_DBG_REG_DUMP_ON_SHOT,
	IPP_DBG_TYPE_NUM
};

struct is_hw_ipp_dbg_info {
	u32 type;
	u32 instance;
	u32 fcount;
	u32 src1;
	u32 src2;
	ulong dma_id;
};

static struct is_hw_ipp_dbg_info dbg_info = {
	.type = IPP_DBG_NONE,
	.instance = 0,
	.fcount = 0,
	.src1 = 0,
	.src2 = 0,
	.dma_id = 0,
};

static struct is_ipp_config conf_default = {
	.bitmask_bypass = true,
	.dtp_bypass = true,
	.blc_bypass = true,
	.cgras_bypass = true,
	.despeckle_bypass = true,
	.rgbyhist_bypass = true,
	.thstat_bypass = true,
	.wbg_bypass = true,
	.gamma_bayer_bypass = true,
	.drcclct_bypass = true,
};

static const enum pablo_crta_buf_type data_to_buf[PABLO_CRTA_IPP_END_MAX] = {
	PABLO_CRTA_BUF_PRE_THUMB,
	PABLO_CRTA_BUF_RGBY_HIST,
};

static const enum pablo_crta_buf_type subdev_to_buf[IS_IPP_SUBDEV_NUM] = {
	PABLO_CRTA_BUF_CDAF,
	PABLO_CRTA_BUF_RGBY_HIST,
};

static void is_hw_ipp_s_crc(struct is_hw_ip *hw_ip)
{
	u32 seed;

	seed = is_get_debug_param(IS_DEBUG_PARAM_CRC_SEED);
	if (unlikely(seed))
		ipp_hw_s_crc(hw_ip->regs[REG_SETA], seed);
}

static void is_hw_ipp_print_stall_status(struct is_hw_ip *hw_ip)
{
	struct is_hardware *hardware = hw_ip->hardware;
	struct is_hw_ip *hw_ip_ctx;
	int hw_id;
	void __iomem *base;

	for (hw_id = DEV_HW_3AA0; hw_id <= DEV_HW_3AA3; hw_id++) {
		hw_ip_ctx = CALL_HW_CHAIN_INFO_OPS(hardware, get_hw_ip, hw_id);
		if (!hw_ip_ctx) {
			serr_hw("invalid hw_id (%d)", hw_ip, hw_id);
			continue;
		}

		base = hw_ip_ctx->regs[REG_SETA];

		ipp_hw_print_stall_status(base, hw_ip->ch);
		ipp_hw_dump(hw_ip->regs[REG_SETA]);
	}
}

static inline void is_hw_ipp_check_dbg_info(struct is_hw_ip *hw_ip,
		u32 int_src1, u32 int_src2, u32 instance, u32 fcount)
{
	bool is_int;
	bool is_ins;
	bool is_fcount;

	is_int = ((int_src1 & dbg_info.src1) || (int_src2 & dbg_info.src2));
	is_ins = (instance == dbg_info.instance);
	is_fcount = (!dbg_info.fcount || !(fcount % dbg_info.fcount));

	if (!is_int || !is_ins || !is_fcount)
		return;

	msinfo_hw("check_dbg_info: 0x%x(0x%x) 0x%x(0x%x) fcount %d(%d)\n", instance, hw_ip,
			int_src1, dbg_info.src1,
			int_src2, dbg_info.src2,
			fcount, dbg_info.fcount);

	switch (dbg_info.type) {
	case IPP_DBG_REG_DUMP:
		ipp_hw_dump(hw_ip->regs[REG_SETA]);
		break;
	case IPP_DBG_S2D:
		is_hw_ipp_print_stall_status(hw_ip);
		is_debug_s2d(true, "IPP_DBG_S2D");
		break;
	default:
		/* Do nothing */
		break;
	};
};

static int is_hw_ipp_dbg_set(const char *val)
{
	int ret, argc;
	char **argv;
	u32 dbg_type;
	u32 instance, fcount, src1, src2;

	argv = argv_split(GFP_KERNEL, val, &argc);
	if (!argv) {
		err("No argument!");
		return -EINVAL;
	}

	ret = kstrtouint(argv[0], 0, &dbg_type);
	if (ret || dbg_type >= IPP_DBG_TYPE_NUM) {
		err("Invalid dbg_type %u ret %d", dbg_type, ret);
		goto func_exit;
	}

	switch (dbg_type) {
	case IPP_DBG_REG_DUMP:
	case IPP_DBG_S2D:
		if (argc < 5) {
			err("Not enough parameters. %d < 5", argc);
			goto func_exit;
		}

		ret = kstrtouint(argv[1], 0, &instance);
		if (ret) {
			err("Invalid instance %d ret %d", instance, ret);
			goto func_exit;
		}

		ret = kstrtouint(argv[2], 0, &fcount);
		if (ret) {
			err("Invalid fcount %d ret %d", fcount, ret);
			goto func_exit;
		}

		ret = kstrtouint(argv[3], 0, &src1);
		if (ret) {
			err("Invalid src1 %d ret %d", src1, ret);
			goto func_exit;
		}

		ret = kstrtouint(argv[4], 0, &src2);
		if (ret) {
			err("Invalid src2 %d ret %d", src2, ret);
			goto func_exit;
		}

		dbg_info.type = dbg_type;
		dbg_info.instance = instance;
		dbg_info.fcount = fcount;
		dbg_info.src1 = src1;
		dbg_info.src2 = src2;

		info("Set regdump/scandump trigger:[T%d][I%d][F%d] 0x%x 0x%x\n",
				dbg_type, instance, fcount, src1, src2);

		break;
	case IPP_DBG_WDMA_OFF:
		if (argc < 2) {
			err("Not enough parameters. %d < 2", argc);
			goto func_exit;
		}

		ret = kstrtoul(argv[1], 0, &dbg_info.dma_id);
		if (ret) {
			err("Invalid dma_id %ld ret %d", dbg_info.dma_id, ret);
			goto func_exit;
		}

		info("Disable WDMA: 0x%lx\n", dbg_info.dma_id);

		break;
	case IPP_DBG_REG_DUMP_ON_START:
		dbg_info.type = dbg_type;
		info("Set regdump on start");
		break;
	case IPP_DBG_REG_DUMP_ON_SHOT:
		dbg_info.type = dbg_type;
		info("Set regdump on shot");
		break;
	default:
		err("NOT supported dbg_type %u", dbg_type);
		goto func_exit;
	}

func_exit:
	argv_free(argv);
	return ret;
}

static int is_hw_ipp_dbg_usage(char *buffer, const size_t buf_size)
{
	const char *usage_msg =
		"> Set regdump/scandump trigger\n"
		"  # echo <type> <instance> <fcount> <int1_msk> <int2_msk> > debug_ipp\n"
		"    - type: 1=REG_DUMP, 2=S2D\n"
		"    - fcount 0: Trigger for every interrupt.\n"
		"    - int1/2_msk: Trigger when the specific bit is set.\n"
		"================================================================\n"
		"> Disable specific WDMA\n"
		"  # echo 3 <dma_id> > debug_ipp\n"
		"    - dma_id: 1 << Actual WDMA ID\n"
		"================================================================\n";

	return scnprintf(buffer, buf_size, usage_msg);
}

static int is_hw_ipp_dbg_get(char *buffer, const size_t buf_size)
{
	return scnprintf(buffer, buf_size,
		"type %d instance %d fcount %d int1_msk 0x%x int2_msk 0x%x dma_id 0x%lx\n",
		dbg_info.type, dbg_info.instance, dbg_info.fcount, dbg_info.src1, dbg_info.src2,
		dbg_info.dma_id);
}

static struct pablo_debug_param debug_ipp = {
	.type = IS_DEBUG_PARAM_TYPE_STR,
	.ops.set = is_hw_ipp_dbg_set,
	.ops.get = is_hw_ipp_dbg_get,
	.ops.usage = is_hw_ipp_dbg_usage,
};
module_param_cb(debug_ipp, &pablo_debug_param_ops, &debug_ipp, 0644);

static void is_hw_ipp_s_global_enable(struct is_hw_ip *hw_ip, bool enable)
{
	msinfo_hw("%s: enable(%d)\n", atomic_read(&hw_ip->instance), hw_ip,
			__func__, enable);

	ipp_hw_s_global_enable(hw_ip->regs[REG_SETA], enable);
}

#if (defined(SECURE_CAMERA_STAT_SECMAP) && SECURE_CAMERA_FACE)
/* Secure map/unmap secure-sysmmu */
static void is_hw_ipp_stat_secmap(dma_addr_t dva, size_t size, phys_addr_t paddr, ulong smc_cmd)
{
	unsigned long ret = 0;
	struct pablo_smc_ops *psmc_ops = pablo_get_smc_ops();

	switch (smc_cmd) {
	case SMC_SECCAM_STAT_MAP:
		ret = CALL_PSMC_OPS(psmc_ops, call, SMC_SECCAM_STAT_MAP, dva, size, paddr);
		if (ret)
			err("[SMC] SMC_SECCAM_STAT_MAP fail(%lu)\n",  ret);
		break;
	case SMC_SECCAM_STAT_UNMAP:
		ret = CALL_PSMC_OPS(psmc_ops, call, SMC_SECCAM_STAT_UNMAP, dva, size, paddr);
		if (ret)
			err("[SMC] SMC_SECCAM_STAT_UNMAP fail(%lu)\n", ret);
		break;
	default:
		break;
	}
}
#endif

static inline void is_hw_ipp_put_vc_buf(enum itf_vc_buf_data_type data_type,
					  struct is_hw_ip *hw_ip, u32 instance, u32 fcount)
{
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;
	struct is_sensor_interface *sensor_itf = hw->sensor_itf[instance];
	struct vc_buf_info_t vc_buf_info;
	int ret;

	if (!sensor_itf) {
		mswarn_hw("[F%d] sensor_interface is NULL", instance, hw_ip, fcount);
		return;
	}

	ret = sensor_itf->csi_itf_ops.get_vc_dma_buf_info(sensor_itf, data_type, &vc_buf_info);
	if (!ret)
		put_vc_dma_buf_by_fcount(sensor_itf, data_type, fcount);
}

static inline void is_hw_ipp_frame_start(struct is_hw_ip *hw_ip, u32 instance)
{
	int ret;
	struct is_hardware *hardware = hw_ip->hardware;
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;
	u32 hw_fcount;
	struct lib_callback_result cb_result;
	struct pablo_crta_buf_info pcsi_buf = { 0, };
	struct pablo_crta_bufmgr *bufmgr;

	/* shot_fcount -> start_fcount */
	hw_fcount = atomic_read(&hw_ip->fcount);
	atomic_set(&hw->start_fcount, hw_fcount);

	_is_hw_frame_dbg_ext_trace(hw_ip, hw_fcount, DEBUG_POINT_FRAME_START, 0);
	msdbg_hw(1, "[F%d]%s", instance, hw_ip, hw_fcount, __func__);

	if (is_debug_support_crta()) {
		bufmgr = pablo_get_crta_bufmgr(PABLO_CRTA_BUF_PCSI, instance, hw_ip->ch);
		ret = CALL_CRTA_BUFMGR_OPS(bufmgr, get_free_buf,
				hw_fcount, true, &pcsi_buf);
		if (ret)
			mserr_hw("[PCFI]icpu_adt get_free_buf fail", instance, hw_ip);

		ret = CALL_ADT_MSG_OPS(hw->icpu_adt, send_msg_ipp_frame_start, instance,
			(void *)hw_ip, NULL, hw_fcount, &pcsi_buf);
		if (ret)
			mserr_hw("icpu_adt send_msg_3aa_frame_start fail", instance, hw_ip);

		cb_result.fcount = hw_fcount;
	}

	CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, hw_fcount, DEBUG_POINT_FRAME_START);
	atomic_add(hw_ip->num_buffers, &hw_ip->count.fs);

	if (!atomic_read(&hardware->streaming[hardware->sensor_position[instance]]))
		msinfo_hw("[F%d]F.S\n", instance, hw_ip, hw_fcount);

	CALL_HW_OPS(hw_ip, frame_start, hw_ip, instance);

	clear_bit(HW_SUSPEND, &hw_ip->state);
}

static int is_hw_ipp_frame_start_callback(void *caller, void *ctx, void *rsp_msg)
{
	int ret;
	u32 instance, fcount;
	struct is_hw_ip *hw_ip;
	struct is_hw_ipp *hw;
	struct pablo_icpu_adt_rsp_msg *msg;
	struct pablo_crta_buf_info pcsi_buf = { 0, };
	struct pablo_crta_bufmgr *bufmgr;

	if (!caller || !rsp_msg) {
		err_hw("invalid callback: caller(%p), msg(%p)", caller, rsp_msg);
		return -EINVAL;
	}

	hw_ip = (struct is_hw_ip *)caller;
	hw = (struct is_hw_ipp *)hw_ip->priv_info;
	msg = (struct pablo_icpu_adt_rsp_msg *)rsp_msg;
	instance = msg->instance;
	fcount = msg->fcount;

	if (!test_bit(HW_CONFIG, &hw_ip->state)) {
		msinfo_hw("[F%d]Ignore start callback before HW config\n", instance, hw_ip, fcount);
		return 0;
	}

	if (!test_bit(HW_OPEN, &hw_ip->state) || !test_bit(HW_RUN, &hw_ip->state)) {
		mserr_hw("[F%d]Ignore start callback invalid HW state(0x%lx)", instance, hw_ip,
				fcount, hw_ip->state);
		return 0;
	}

	msdbg_hw(1, "[F%d]%s", instance, hw_ip, fcount, __func__);

	if (msg->rsp)
		mserr_hw("frame_start fail from icpu: msg_ret(%d)", instance, hw_ip, msg->rsp);

	bufmgr = pablo_get_crta_bufmgr(PABLO_CRTA_BUF_PCSI, instance, hw_ip->ch);
	ret = CALL_CRTA_BUFMGR_OPS(bufmgr, get_process_buf, fcount, &pcsi_buf);
	if (!ret)
		CALL_CRTA_BUFMGR_OPS(bufmgr, put_buf, &pcsi_buf);

	return 0;
}

static inline void is_hw_ipp_frame_end(struct is_hw_ip *hw_ip, u32 instance)
{
	int ret;
	struct is_hardware *hardware = hw_ip->hardware;
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;
	void __iomem *base;
	u32 start_fcount;
	struct is_framemgr *framemgr;
	struct is_frame *frame;
	unsigned long flags;
	struct pablo_crta_buf_info stat_buf[PABLO_CRTA_IPP_END_MAX] = { 0, };
	struct pablo_crta_bufmgr *bufmgr;
	struct pablo_crta_buf_info shot_buf = { 0, };

	start_fcount = atomic_read(&hw->start_fcount);

	_is_hw_frame_dbg_ext_trace(hw_ip, start_fcount, DEBUG_POINT_FRAME_END, 0);
	msdbg_hw(1, "[F%d]%s", instance, hw_ip, start_fcount, __func__);

	base = hw_ip->regs[REG_SETA];

	CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, start_fcount, DEBUG_POINT_FRAME_END);
	atomic_add(hw_ip->num_buffers, &hw_ip->count.fe);

	if (is_debug_support_crta()) {
		framemgr = hw_ip->framemgr;
		framemgr_e_barrier_common(framemgr, 0, flags);
		frame = find_frame(framemgr, FS_HW_WAIT_DONE, frame_fcount, (void *)(ulong)start_fcount);
		framemgr_x_barrier_common(framemgr, 0, flags);

		if (frame) {
			shot_buf.kva = frame->shot;
			shot_buf.dva = frame->shot_dva;
		} else {
			shot_buf.kva = NULL;
			shot_buf.dva = 0;
		}

		/* Drop Current frame and Skip stat data */
		if (test_and_clear_bit(HW_OVERFLOW_RECOVERY, &hw_ip->state)) {
			if (frame)
				frame->result = IS_SHOT_DROP;
		} else {
			bufmgr = pablo_get_crta_bufmgr(data_to_buf[PABLO_CRTA_IPP_END_RGBY_HIST],
					instance, hw_ip->ch);
			CALL_CRTA_BUFMGR_OPS(bufmgr, get_process_buf,
					start_fcount, &stat_buf[PABLO_CRTA_IPP_END_RGBY_HIST]);
		}

		if (frame && frame->shot && hw_ip->frame_type < LIB_FRAME_HDR_SHORT)
			copy_ctrl_to_dm(frame->shot);

		ret = CALL_ADT_MSG_OPS(hw->icpu_adt, send_msg_ipp_frame_end, instance,
					(void *)hw_ip, NULL,
					start_fcount, &shot_buf,
					stat_buf);
		if (ret)
			mserr_hw("icpu_adt send_msg_3aa_frame_end fail", instance, hw_ip);
	} else {
		if (!atomic_read(&hardware->streaming[hardware->sensor_position[instance]]))
			msinfo_hw("[F%d]F.E\n", instance, hw_ip, start_fcount);

		CALL_HW_OPS(hw_ip, frame_done, hw_ip, NULL, -1, IS_HW_CORE_END,
				IS_SHOT_SUCCESS, true);

		if (atomic_read(&hw_ip->count.fs) < atomic_read(&hw_ip->count.fe))
			mserr_hw("[F%d]fs %d fe %d", instance, hw_ip,
					start_fcount,
					atomic_read(&hw_ip->count.fs),
					atomic_read(&hw_ip->count.fe));

		wake_up(&hw_ip->status.wait_queue);

		if (test_bit(HW_SUSPEND, &hw_ip->state)) {
			is_hw_ipp_s_global_enable(hw_ip, false);
			clear_bit(HW_CONFIG, &hw_ip->state);
		}
	}
}

static int is_hw_ipp_frame_end_callback(void *caller, void *ctx, void *rsp_msg)
{
	int ret;
	u32 instance, fcount;
	struct is_hw_ip *hw_ip;
	struct is_hw_ipp *hw;
	struct pablo_icpu_adt_rsp_msg *msg;
	struct pablo_crta_buf_info buf_info;
	struct pablo_crta_bufmgr *bufmgr;

	if (!caller || !rsp_msg) {
		err_hw("invalid callback: caller(%p), msg(%p)", caller, rsp_msg);
		return -EINVAL;
	}

	hw_ip = (struct is_hw_ip *)caller;
	hw = (struct is_hw_ipp *)hw_ip->priv_info;
	msg = (struct pablo_icpu_adt_rsp_msg *)rsp_msg;
	instance = msg->instance;
	fcount = msg->fcount;

	if (!test_bit(HW_CONFIG, &hw_ip->state)) {
		msinfo_hw("[F%d]Ignore end callback before HW config\n", instance, hw_ip, fcount);
		return 0;
	}

	if (!test_bit(HW_OPEN, &hw_ip->state) || !test_bit(HW_RUN, &hw_ip->state)) {
		mserr_hw("[F%d]Ignore end callback invalid HW state(0x%lx)", instance, hw_ip,
				fcount, hw_ip->state);
		return 0;
	}

	msdbg_hw(1, "[F%d]%s", instance, hw_ip, fcount, __func__);

	if (msg->rsp)
		mserr_hw("frame_end fail from icpu: msg_ret(%d)", instance, hw_ip, msg->rsp);

	bufmgr = pablo_get_crta_bufmgr(data_to_buf[PABLO_CRTA_IPP_END_RGBY_HIST], instance, hw_ip->ch);
	ret = CALL_CRTA_BUFMGR_OPS(bufmgr, get_process_buf, fcount, &buf_info);
	if (!ret)
		CALL_CRTA_BUFMGR_OPS(bufmgr, put_buf, &buf_info);

	is_hw_ipp_put_vc_buf(VC_BUF_DATA_TYPE_SENSOR_STAT3, hw_ip, instance, fcount);

	CALL_HW_OPS(hw_ip, frame_done, hw_ip, NULL, fcount, IS_HW_CORE_END, IS_SHOT_SUCCESS, true);

	if (test_bit(HW_SUSPEND, &hw_ip->state)) {
		is_hw_ipp_s_global_enable(hw_ip, false);
		clear_bit(HW_CONFIG, &hw_ip->state);
	}

	return 0;
}

static void is_hw_ipp_set_config_lock_delay(struct is_hw_ip *hw_ip, u32 instance, u32 hw_fcount)
{
	struct is_framemgr *framemgr;
	struct is_frame *frame;
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;

	mserr_hw("[F%d] config_lock isr is delayed", instance, hw_ip, hw_fcount);
	framemgr = hw_ip->framemgr;
	if (framemgr) {
		framemgr_e_barrier(framemgr, 0);
		/* Drop Current frame */
		frame = peek_frame(framemgr, FS_HW_WAIT_DONE);
		if (frame)
			frame->result = IS_SHOT_CONFIG_LOCK_DELAY;
		/* Drop Next frame */
		frame = peek_frame(framemgr, FS_HW_CONFIGURE);
		if (frame)
			frame->result = IS_SHOT_CONFIG_LOCK_DELAY;

		framemgr_x_barrier(framemgr, 0);
		ipp_hw_config_lock_delay_handler(hw_ip->regs[REG_SETA], hw_ip->ch,
						 hw->pb_camera_pool,
						 (hw_ip->num_buffers & 0xffff));
	}
}

static int is_hw_ipp_isr1(u32 hw_id, void *data)
{
	struct is_hw_ip *hw_ip = (struct is_hw_ip *)data;
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;
	struct is_hardware *hardware = hw_ip->hardware;
	ulong int1, int2;
	u32 instance, hw_fcount;
	u32 fs, line, fe, corex_end;
	u32 int_status;

	hw_fcount = atomic_read(&hw_ip->fcount);
	instance = atomic_read(&hw_ip->instance);

	if (!hw) {
		msinfo_hw("[INT1][F%d] Ignore ISR not in open state", instance, hw_ip, hw_fcount);
		return 0;
	}

	atomic_inc(&hw->isr_run_count);

	int1 = (ulong)ipp_hw_g_int1_status(hw_ip->regs[REG_SETA], true);
	int2 = (ulong)ipp_hw_g_int2_status(hw_ip->regs[REG_SETA], false);
	hw->irq_state[IPP_INT1] = int1;
	hw->irq_state[IPP_INT2] = int2;

	msdbg_hw(2, "[INT1][F%d] src 0x%lx 0x%lx\n", instance, hw_ip, hw_fcount,
			int1, int2);

	if (!test_bit(HW_CONFIG, &hw_ip->state)) {
		msinfo_hw("[INT1] Ignore ISR before HW config 0x%lx 0x%lx\n",
				instance, hw_ip, int1, int2);
		atomic_dec(&hw->isr_run_count);
		wake_up(&hw->isr_wait_queue);

		return 0;
	}

	if (!test_bit(HW_OPEN, &hw_ip->state) || !test_bit(HW_RUN, &hw_ip->state)) {
		mserr_hw("[INT1][F%d] invalid HW state 0x%lx src 0x%lx 0x%lx", instance, hw_ip,
				hw_fcount, hw_ip->state, int1, int2);
		atomic_dec(&hw->isr_run_count);
		wake_up(&hw->isr_wait_queue);

		return 0;
	}

	if (test_bit(HW_OVERFLOW_RECOVERY, &hardware->hw_recovery_flag)) {
		mserr_hw("[INT1][F%d] during recovery. src 0x%lx 0x%lx", instance, hw_ip,
				hw_fcount, int1, int2);
		atomic_dec(&hw->isr_run_count);
		wake_up(&hw->isr_wait_queue);

		return 0;
	}

	/* Handle FS/LINE/FE interrupts */
	fs = ipp_hw_is_occurred(int1, IPP_FS);
	line = ipp_hw_is_occurred(int1, IPP_LINE);
	corex_end = ipp_hw_is_occurred(int1, IPP_COREX_END);
	fe = ipp_hw_is_occurred(int1, IPP_FE);

	if (fs && fe)
		mswarn_hw("[INT1][F%d] start/end overlapped!! src 0x%lx 0x%lx", instance, hw_ip,
				hw_fcount, int1, int2);

	if ((fs && line) || (line && fe))
		mswarn_hw("[INT1][F%d] line overlapped!! src 0x%lx 0x%lx", instance, hw_ip,
				hw_fcount, int1, int2);

	msdbg_hw(1, "[F%d] int_status: fs(%d), line(%d), corex_end(%d), fe(%d)\n", instance, hw_ip,
		hw_fcount, (fs > 0), (line > 0), (corex_end > 0), (fe > 0));

	if (corex_end)
		ipp_hw_s_corex_type(hw_ip->regs[REG_SETA], COREX_IGNORE);

	int_status = fs | line | corex_end | fe;

	while (int_status) {
		switch (hw->event_state) {
		case IPP_FS:
			if (line) {
				CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, hw_fcount,
					DEBUG_POINT_CONFIG_LOCK_E);
				atomic_add(1, &hw_ip->count.cl);
				if (corex_end) {
					mswarn_hw("[INT1][F%d] clear invalid corex_end event",
							instance, hw_ip, hw_fcount);
					int_status &= ~corex_end;
					corex_end = 0;
				}

				CALL_HW_OPS(hw_ip, config_lock, hw_ip, instance, hw_fcount);

				hw->event_state = IPP_LINE;
				int_status &= ~line;
				line = 0;
				CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, hw_fcount,
					DEBUG_POINT_CONFIG_LOCK_X);
			} else {
				goto skip_isr_event;
			}
			break;
		case IPP_LINE:
			if (corex_end) {
				hw->event_state = IPP_COREX_END;
				int_status &= ~corex_end;
				corex_end = 0;
			} else if (fe) {
				hw->event_state = IPP_FE;
				if (!test_bit(HW_SUSPEND, &hw_ip->state))
					is_hw_ipp_set_config_lock_delay(
						hw_ip, instance, hw_fcount);

				is_hw_ipp_frame_end(hw_ip, instance);
				int_status &= ~fe;
				fe = 0;
			} else {
				goto skip_isr_event;
			}
			break;
		case IPP_COREX_END:
			if (fe) {
				hw->event_state = IPP_FE;
				is_hw_ipp_frame_end(hw_ip, instance);
				int_status &= ~fe;
				fe = 0;
			} else {
				goto skip_isr_event;
			}
			break;
		case IPP_FE:
			if (fs) {
				hw->event_state = IPP_FS;
				is_hw_ipp_frame_start(hw_ip, instance);
				int_status &= ~fs;
				fs = 0;
			} else {
				goto skip_isr_event;
			}
			break;
		case IPP_INIT:
			if (corex_end) {
				int_status &= ~corex_end;
				corex_end = 0;
			}
			if (fs) {
				hw->event_state = IPP_FS;
				is_hw_ipp_frame_start(hw_ip, instance);
				int_status &= ~fs;
				fs = 0;
			} else {
				goto skip_isr_event;
			}
			break;
		}

		/* Skip IPP, IPP_COREX_END event for DMA input */
		if (hw->input == DMA && hw->event_state == IPP_FS)
			hw->event_state = IPP_COREX_END;
	}
skip_isr_event:
	if (int_status)
		mswarn_hw("[F%d] invalid interrupt: event_state(%ld), int_status(%x)",
				instance, hw_ip, hw_fcount, hw->event_state, int_status);


	if (ipp_hw_is_occurred(int1, IPP_ERR)) {
		ipp_hw_print_err(hw_ip->name, instance, hw_fcount, int1, int2);
		is_hw_ipp_print_stall_status(hw_ip);
		print_all_hw_frame_count(hw_ip->hardware);
	}

	atomic_dec(&hw->isr_run_count);
	wake_up(&hw->isr_wait_queue);

	is_hw_ipp_check_dbg_info(hw_ip, int1, 0, instance, hw_fcount);

	return 0;
}


static inline void is_hw_ipp_cdaf(struct is_hw_ip *hw_ip, u32 instance)
{
	/* Skip cdaf data*/
	if (test_bit(HW_OVERFLOW_RECOVERY, &hw_ip->state))
		return;

	CALL_HW_OPS(hw_ip, notify_icpu_cdaf, hw_ip, instance);
}

static int is_hw_ipp_cdaf_callback(void *caller, void *ctx, void *rsp_msg)
{
	int ret;
	u32 instance, fcount;
	struct is_hw_ip *hw_ip;
	struct is_hw_ipp *hw;
	struct pablo_icpu_adt_rsp_msg *msg;
	struct pablo_crta_buf_info buf_info;
	struct pablo_crta_bufmgr *bufmgr;
	struct is_sensor_interface *sensor_itf;

	if (!caller || !rsp_msg) {
		err_hw("invalid callback: caller(%p), msg(%p)", caller, rsp_msg);
		return -EINVAL;
	}

	hw_ip = (struct is_hw_ip *)caller;
	hw = (struct is_hw_ipp *)hw_ip->priv_info;
	msg = (struct pablo_icpu_adt_rsp_msg *)rsp_msg;
	instance = msg->instance;
	fcount = msg->fcount;

	if (!test_bit(HW_CONFIG, &hw_ip->state)) {
		msinfo_hw("[F%d]Ignore cdaf callback before HW config\n", instance, hw_ip, fcount);
		return 0;
	}

	if (!test_bit(HW_OPEN, &hw_ip->state) || !test_bit(HW_RUN, &hw_ip->state)) {
		mserr_hw("[F%d]Ignore cdaf callback invalid HW state(0x%lx)", instance, hw_ip,
				fcount, hw_ip->state);
		return 0;
	}

	msdbg_hw(1, "[F%d]%s", instance, hw_ip, fcount, __func__);

	if (msg->rsp)
		mserr_hw("frame_end fail from icpu: msg_ret(%d)", instance, hw_ip, msg->rsp);


	bufmgr = pablo_get_crta_bufmgr(PABLO_CRTA_BUF_CDAF, instance, hw_ip->ch);
	ret = CALL_CRTA_BUFMGR_OPS(bufmgr, get_process_buf, fcount,
					&buf_info);
	if (!ret)
		CALL_CRTA_BUFMGR_OPS(bufmgr, put_buf, &buf_info);

	sensor_itf = hw->sensor_itf[instance];
	if (!sensor_itf) {
		mserr_hw("[F%d] sensor_interface is NULL", instance, hw_ip, fcount);
		return -EINVAL;
	}

	is_hw_ipp_put_vc_buf(VC_BUF_DATA_TYPE_SENSOR_STAT1, hw_ip, instance, fcount);

	return 0;
}

static int is_hw_ipp_isr2(u32 hw_id, void *data)
{
	struct is_hw_ip *hw_ip;
	struct is_hw_ipp *hw;
	u32 src, instance, hw_fcount;

	hw_ip = (struct is_hw_ip *)data;
	hw = (struct is_hw_ipp *)hw_ip->priv_info;
	hw_fcount = atomic_read(&hw_ip->fcount);
	instance = atomic_read(&hw_ip->instance);

	if (!hw) {
		mserr_hw("[INT2][F%d] Ignore ISR not in open state", instance, hw_ip, hw_fcount);
		return 0;
	}

	atomic_inc(&hw->isr_run_count);

	src = ipp_hw_g_int2_status(hw_ip->regs[REG_SETA], true);

	msdbg_hw(2, "[INT2][F%d] src 0x%x\n", instance, hw_ip, hw_fcount, src);

	if (!test_bit(HW_CONFIG, &hw_ip->state)) {
		msinfo_hw("[INT2] Ignore ISR before HW config 0x%x\n",
				instance, hw_ip, src);
		atomic_dec(&hw->isr_run_count);
		wake_up(&hw->isr_wait_queue);

		return 0;
	}

	if (!test_bit(HW_OPEN, &hw_ip->state) || !test_bit(HW_RUN, &hw_ip->state)) {
		mserr_hw("[INT2][F%d] invalid HW state 0x%lx src 0x%x", instance, hw_ip,
				hw_fcount, hw_ip->state, src);
		atomic_dec(&hw->isr_run_count);
		wake_up(&hw->isr_wait_queue);

		return 0;
	}

	if (test_bit(HW_OVERFLOW_RECOVERY, &hw_ip->hardware->hw_recovery_flag)) {
		mserr_hw("[INT2][F%d] during recovery. src 0x%x", instance, hw_ip,
				hw_fcount, src);
		atomic_dec(&hw->isr_run_count);
		wake_up(&hw->isr_wait_queue);

		return 0;
	}

	if (ipp_hw_is_occurred(src, IPP_CDAF))
		is_hw_ipp_cdaf(hw_ip, instance);

	atomic_dec(&hw->isr_run_count);
	wake_up(&hw->isr_wait_queue);

	is_hw_ipp_check_dbg_info(hw_ip, 0, src, instance, hw_fcount);

	return 0;
}

void __is_hw_ipp_internal_buf_alloc(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_ipp *hw_ipp;
	struct is_mem *mem;
	struct ipp_stat_buf_info info;
	size_t size;
	struct is_core *core = is_get_is_core();

	hw_ipp = (struct is_hw_ipp *)hw_ip->priv_info;
	mem = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_iommu_mem, GROUP_ID_3AA0, true);

	/* Skip internal buffer allocation for secure scenario */
	if (core->resourcemgr.scenario == IS_SCENARIO_SECURE) {
		hw_ipp->pb_camera_pool = NULL;
		return;
	}

	ipp_hw_g_stat_size(IS_IPP_DUMMY, &info);
	size = ALIGN(DIV_ROUND_UP(info.w * info.bpp, BITS_PER_BYTE), 32)
			* info.h;
	hw_ipp->pb_camera_pool = CALL_PTR_MEMOP(mem, alloc, mem->priv, size, NULL, 0);
	if (IS_ERR_OR_NULL(hw_ipp->pb_camera_pool)) {
		hw_ipp->pb_camera_pool = NULL;
		err("failed to allocate buffer for camera pool dummy\n");
	}
	msinfo_hw("%s done\n", instance, hw_ip, __func__);
}

void __is_hw_ipp_internal_buf_free(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_ipp *hw_ipp;
	struct is_mem *mem;

	hw_ipp = (struct is_hw_ipp *)hw_ip->priv_info;
	mem = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_iommu_mem, GROUP_ID_3AA0, true);
	if (hw_ipp->pb_camera_pool) {
		CALL_VOID_BUFOP(hw_ipp->pb_camera_pool, free, hw_ipp->pb_camera_pool);
		hw_ipp->pb_camera_pool = NULL;
	}
	msinfo_hw("%s done\n", instance, hw_ip, __func__);
}

static int is_hw_ipp_open(struct is_hw_ip *hw_ip, u32 instance)
{
	int ret;
	struct is_hw_ipp *hw;
	u32 reg_cnt = IPP_CR_NUM;

	if (test_bit(HW_OPEN, &hw_ip->state))
		return 0;

	hw_ip->ch = hw_ip->id - DEV_HW_3AA0;

	frame_manager_probe(hw_ip->framemgr, "HWIPP");
	frame_manager_open(hw_ip->framemgr, IS_MAX_HW_FRAME, false);

	hw = pablo_zalloc(sizeof(struct is_hw_ipp), GFP_KERNEL);
	if (!hw) {
		mserr_hw("failed to alloc is_hw_ipp", instance, hw_ip);
		ret = -ENOMEM;
		goto err_hw_alloc;
	}

	hw_ip->priv_info = (void *)hw;
	hw->icpu_adt = pablo_get_icpu_adt();

	__is_hw_ipp_internal_buf_alloc(hw_ip, instance);
	hw->iq_set.regs = pablo_zalloc(sizeof(struct cr_set) * reg_cnt, GFP_KERNEL);
	if (!hw->iq_set.regs) {
		mserr_hw("failed to alloc iq_set.regs", instance, hw_ip);
		ret = -ENOMEM;
		goto err_regs_alloc;
	}

	hw->cur_iq_set.regs = pablo_zalloc(sizeof(struct cr_set) * reg_cnt, GFP_KERNEL);
	if (!hw->cur_iq_set.regs) {
		mserr_hw("failed to alloc cur_iq_set.regs", instance, hw_ip);
		ret = -ENOMEM;
		goto err_cur_regs_alloc;
	}

	clear_bit(CR_SET_CONFIG, &hw->iq_set.state);
	set_bit(CR_SET_EMPTY, &hw->iq_set.state);
	spin_lock_init(&hw->iq_set.slock);
	spin_lock_init(&hw->slock_shot);

	hw->hw_fro_en = false;
	hw->input = IPP_INPUT_PATH_NUM;

	hw->is_sfr_dumped = false;

	atomic_set(&hw_ip->status.Vvalid, V_BLANK);
	set_bit(HW_OPEN, &hw_ip->state);

	atomic_set(&hw->isr_run_count, 0);
	init_waitqueue_head(&hw->isr_wait_queue);

	msdbg_hw(2, "open: framemgr[%s]", instance, hw_ip, hw_ip->framemgr->name);

	return 0;

err_cur_regs_alloc:
	pablo_free(hw->iq_set.regs);
	hw->iq_set.regs = NULL;

err_regs_alloc:
	pablo_free(hw);
	hw_ip->priv_info = NULL;

err_hw_alloc:
	frame_manager_close(hw_ip->framemgr);
	return ret;

}


static int is_hw_ipp_register_icpu_msg_cb(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;
	struct pablo_icpu_adt *icpu_adt = hw->icpu_adt;
	enum pablo_hic_cmd_id cmd_id;
	int ret;

	cmd_id = PABLO_HIC_CSTAT_FRAME_START;
	ret = CALL_ADT_MSG_OPS(icpu_adt, register_response_msg_cb, instance,
			cmd_id, is_hw_ipp_frame_start_callback);
	if (ret)
		goto exit;

	cmd_id = PABLO_HIC_CSTAT_FRAME_END;
	ret = CALL_ADT_MSG_OPS(icpu_adt, register_response_msg_cb, instance,
			cmd_id, is_hw_ipp_frame_end_callback);
	if (ret)
		goto exit;

	cmd_id = PABLO_HIC_CSTAT_CDAF_END;
	ret = CALL_ADT_MSG_OPS(icpu_adt, register_response_msg_cb, instance,
			cmd_id, is_hw_ipp_cdaf_callback);
	if (ret)
		goto exit;

exit:
	if (ret)
		mserr_hw("icpu_adt register_response_msg_cb fail. cmd_id %d", instance, hw_ip, cmd_id);

	return ret;
}

static void is_hw_ipp_unregister_icpu_msg_cb(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;
	struct pablo_icpu_adt *icpu_adt = hw->icpu_adt;

	CALL_ADT_MSG_OPS(icpu_adt, register_response_msg_cb, instance,
			PABLO_HIC_CSTAT_CDAF_END, NULL);
	CALL_ADT_MSG_OPS(icpu_adt, register_response_msg_cb, instance,
			PABLO_HIC_CSTAT_FRAME_END, NULL);
	CALL_ADT_MSG_OPS(icpu_adt, register_response_msg_cb, instance,
			PABLO_HIC_CSTAT_FRAME_START, NULL);
}

static int is_hw_ipp_init(struct is_hw_ip *hw_ip, u32 instance,
			bool flag, u32 f_type)
{
	int ret;
	struct is_hw_ipp *hw;
	u32 dma_id;

	hw_ip->frame_type = f_type;

	hw = (struct is_hw_ipp *)hw_ip->priv_info;
	if (!hw) {
		mserr_hw("is_hw_ipp is null", instance, hw_ip);
		return -ENODATA;
	}

	for (dma_id = IPP_R_BYR; dma_id < IPP_DMA_NUM; dma_id++) {
		if (ipp_hw_create_dma(hw_ip->regs[REG_SETA], dma_id,
				&hw->dma[dma_id])) {
			mserr_hw("[D%d] create_dma error", instance, hw_ip,
					dma_id);
			ret = -ENODATA;
			goto err_dma_create;
		}
	}

	ret = is_hw_ipp_register_icpu_msg_cb(hw_ip, instance);
	if (ret)
		goto err_register_icpu_msg_cb;

	if (hw_ip->group[instance] && hw_ip->group[instance]->device)
		hw->sensor_itf[instance] = is_sensor_get_sensor_interface(hw_ip->group[instance]->device->sensor);
	else
		hw->sensor_itf[instance] = NULL;

	set_bit(HW_INIT, &hw_ip->state);

	return 0;

err_register_icpu_msg_cb:
	is_hw_ipp_unregister_icpu_msg_cb(hw_ip, instance);

err_dma_create:
	return ret;

}

static int is_hw_ipp_deinit(struct is_hw_ip *hw_ip, u32 instance)
{
	is_hw_ipp_unregister_icpu_msg_cb(hw_ip, instance);

	return 0;
}

static int is_hw_ipp_close(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_ipp *hw;
	struct is_hardware *hardware;
	struct exynos_platform_is *pdata;
	int i, max_num;

	if (!test_bit(HW_OPEN, &hw_ip->state))
		return 0;

	hw = (struct is_hw_ipp *)hw_ip->priv_info;

	__is_hw_ipp_internal_buf_free(hw_ip, instance);
	pablo_free(hw->iq_set.regs);
	hw->iq_set.regs = NULL;
	pablo_free(hw->cur_iq_set.regs);
	hw->cur_iq_set.regs = NULL;

	pablo_free(hw);
	hw_ip->priv_info = NULL;

	frame_manager_close(hw_ip->framemgr);
	clear_bit(HW_OPEN, &hw_ip->state);

	hardware = hw_ip->hardware;
	if (!hardware) {
		mserr_hw("hardware is null", instance, hw_ip);
		return -EINVAL;
	}

	pdata = dev_get_platdata(is_get_is_dev());
	max_num = pdata->num_of_ip.taa;

	/*
	 * For safe power off
	 * This is common register for all ipp channel.
	 * So, it should be set one time in final instance.
	 */
	mutex_lock(&cmn_reg_lock);
	for (i = 0; i < max_num; i++) {
		struct is_hw_ip *hw_ip_phys = CALL_HW_CHAIN_INFO_OPS(hardware, get_hw_ip,
								DEV_HW_3AA0 + i);

		if (hw_ip_phys && test_bit(HW_OPEN, &hw_ip_phys->state))
			break;
	}

	if (i == max_num)
		CALL_HWIP_OPS(hw_ip, reset, instance);

	mutex_unlock(&cmn_reg_lock);

	return 0;
}

static int is_hw_ipp_core_init(struct is_hw_ip *hw_ip, u32 instance)
{
	int ret;

	ret = CALL_HWIP_OPS(hw_ip, reset, instance);
	if (ret)
		return ret;

	ipp_hw_core_init(hw_ip->locomotive->regs[REG_SETA]);

	return 0;
}

static void is_hw_ipp_ctx_init(struct is_hw_ip *hw_ip)
{
	ipp_hw_ctx_init(hw_ip->regs[REG_SETA]);

	/* Put COREX in the disabled state */
	ipp_hw_s_corex_enable(hw_ip->regs[REG_SETA], false);
}

static void is_hw_ipp_wait_isr_done(struct is_hw_ip *hw_ip)
{
	long timetowait;
	struct is_hw_ipp *hw;

	hw = (struct is_hw_ipp *)hw_ip->priv_info;

	ipp_hw_wait_isr_clear(hw_ip->regs[REG_SETA]);

	timetowait = wait_event_timeout(hw->isr_wait_queue,
					!atomic_read(&hw->isr_run_count),
					IS_HW_STOP_TIMEOUT);
	if (!timetowait)
		mserr_hw("wait isr done timeout (%ld)", atomic_read(&hw_ip->instance),
							hw_ip, timetowait);
}


static int is_hw_ipp_enable(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map)
{
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;
	struct is_hardware *hardware;
	struct is_hw_ip *hw_ip_phys;
	struct exynos_platform_is *pdata;
	int i, max_num;

	if (!test_bit_variables(hw_ip->id, &hw_map)) {
		mswarn_hw("Not mapped. hw_map 0x%lx", instance, hw_ip, hw_map);
		return 0;
	}

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	if (test_bit(HW_RUN, &hw_ip->state))
		return 0;

	hw->event_state = IPP_INIT;

	msdbg_hw(2, "enable: start\n", instance, hw_ip);

	hardware = hw_ip->hardware;
	if (!hardware) {
		mserr_hw("hardware is null", instance, hw_ip);
		return -EINVAL;
	}

	pdata = dev_get_platdata(is_get_is_dev());
	max_num = pdata->num_of_ip.taa;

	/*
	 * This is common register for all ipp channel.
	 * So, it should be set one time in first instance.
	 */
	mutex_lock(&cmn_reg_lock);
	for (i = 0; i < max_num; i++) {
		hw_ip_phys = CALL_HW_CHAIN_INFO_OPS(hardware, get_hw_ip, DEV_HW_3AA0 + i);

		if (hw_ip_phys && test_bit(HW_RUN, &hw_ip_phys->state))
			break;
	}

	if (i == max_num)
		is_hw_ipp_core_init(hw_ip, instance);

	mutex_unlock(&cmn_reg_lock);

	for (i = 0; i < max_num; i++) {
		hw_ip_phys = CALL_HW_CHAIN_INFO_OPS(hardware, get_hw_ip, DEV_HW_3AA0 + i);

		ipp_hw_init_read_access_pointer(hw_ip_phys->regs[REG_SETA]);
	}

	set_bit(HW_RUN, &hw_ip->state);
	msdbg_hw(2, "enable: done\n", instance, hw_ip);

	return 0;
}

static void is_hw_ipp_cleanup_stat_buf(struct is_hw_ip *hw_ip, u32 instance)
{
	struct pablo_crta_bufmgr *bufmgr;
	u32 buf_id;

	for (buf_id = PABLO_CRTA_BUF_BASE; buf_id < PABLO_CRTA_BUF_CDAF_MW; buf_id++) {
		bufmgr = pablo_get_crta_bufmgr(buf_id, instance, hw_ip->ch);
		CALL_CRTA_BUFMGR_OPS(bufmgr, flush_buf, 0);
	}
}


static int is_hw_ipp_stop(struct is_hw_ip *hw_ip, u32 instance)
{
	int ret = 0;
	long timetowait;
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;

	if (!hw->hw_fro_en) {
		timetowait = wait_event_timeout(hw_ip->status.wait_queue,
			!atomic_read(&hw_ip->status.Vvalid), IS_HW_STOP_TIMEOUT);

		if (!timetowait) {
			mserr_hw("wait FRAME_END timeout (%ld)", instance, hw_ip, timetowait);
			ret = -ETIME;
		}
	}
	if (-ETIME != ret)
		is_hw_ipp_s_global_enable(hw_ip, false);

	is_hw_ipp_wait_isr_done(hw_ip);

	return ret;
}

static void is_hw_ipp_clear(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;

	is_hw_ipp_cleanup_stat_buf(hw_ip, instance);
	memset(&hw->config, 0x00, sizeof(hw->config));
	hw->cur_iq_set.size = 0;
	hw->event_state = IPP_INIT;
	hw->ignore_corex_delay = 0;
	clear_bit(HW_CONFIG, &hw_ip->state);
}

static int is_hw_ipp_disable(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map)
{
	int ret = 0;
	struct is_hw_ipp *hw;
	unsigned long flag;
#if (defined(SECURE_CAMERA_STAT_SECMAP) && SECURE_CAMERA_FACE)
	struct pablo_crta_bufmgr *bufmgr = pablo_get_crta_bufmgr(subdev_to_buf[IS_IPP_STAT], instance, hw_ip->ch);
	struct pablo_internal_subdev *sd = (struct pablo_internal_subdev *)bufmgr->priv;
	u32 scenario = hw_ip->region[instance]->parameter.sensor.config.scenario;
#endif

	if (!test_bit_variables(hw_ip->id, &hw_map)) {
		mswarn_hw("Not mapped. hw_map 0x%lx", instance, hw_ip, hw_map);
		return 0;
	}

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	msinfo_hw("%s: Vvalid(%d)\n", instance, hw_ip, __func__,
		atomic_read(&hw_ip->status.Vvalid));

	hw = (struct is_hw_ipp *)hw_ip->priv_info;

#if (defined(SECURE_CAMERA_STAT_SECMAP) && SECURE_CAMERA_FACE)
	if (scenario == IS_SCENARIO_SECURE && sd->secure_maped) {
		for (int i = 0; i < sd->num_buffers; i++) {
			is_hw_ipp_stat_secmap((dma_addr_t)sg_dma_address(sd->pb[i]->sgt->sgl), sd->width * sd->height,
				sg_phys(sd->pb[i]->sgt->sgl), SMC_SECCAM_STAT_UNMAP);
		}
		sd->secure_maped = false;
	}
#endif
	if (hw_ip->run_rsc_state) {
		if ((atomic_read(&hw_ip->instance) == instance) &&
			(test_bit(HW_CONFIG, &hw_ip->state))) {
			ret = is_hw_ipp_stop(hw_ip, instance);

			spin_lock_irqsave(&hw->slock_shot, flag);
			is_hw_ipp_clear(hw_ip, instance);
			spin_unlock_irqrestore(&hw->slock_shot, flag);

			return ret;
		}
		mswarn_hw("Occupied by S%d", instance, hw_ip, atomic_read(&hw_ip->instance));
		return -EWOULDBLOCK;
	}

	ret = is_hw_ipp_stop(hw_ip, instance);

	spin_lock_irqsave(&hw->slock_shot, flag);
	is_hw_ipp_clear(hw_ip, instance);
	spin_unlock_irqrestore(&hw->slock_shot, flag);

	clear_bit(HW_RUN, &hw_ip->state);

	return ret;
}

static void is_hw_ipp_update_param(struct is_hw_ip *hw_ip,
		struct is_param_region *p_region, struct taa_param_set *p_set,
		IS_DECLARE_PMAP(pmap), u32 instance)
{
	struct taa_param *param;
	u32 pindex;

	param = &p_region->taa;
	p_set->instance_id = instance;

	/* Sensor CFG */
	if (test_bit(PARAM_SENSOR_CONFIG, pmap))
		memcpy(&p_set->sensor_config, &p_region->sensor.config,
			sizeof(struct param_sensor_config));

	/* Input CFG */
	pindex = PARAM_3AA_OTF_INPUT;
	if (test_bit(pindex, pmap))
		memcpy(&p_set->otf_input, &param->otf_input,
			sizeof(struct param_otf_input));

	pindex = PARAM_3AA_DMA_INPUT;
	if (test_bit(pindex, pmap))
		memcpy(&p_set->dma_input, &param->dma_input,
			sizeof(struct param_dma_input));

	/* Output CFG */
	pindex = PARAM_3AA_OTF_OUTPUT;
	if (test_bit(pindex, pmap))
		memcpy(&p_set->otf_output, &param->otf_output,
			sizeof(struct param_otf_output));

	pindex = PARAM_3AA_WDMA_ZSL;
	if (test_bit(pindex, pmap))
		memcpy(&p_set->dma_output_zsl, &param->zsl_output,
			sizeof(struct param_dma_output));

	pindex = PARAM_3AA_WDMA_STRP;
	if (test_bit(pindex, pmap))
		memcpy(&p_set->dma_output_strp, &param->strp_output,
			sizeof(struct param_dma_output));

	pindex = PARAM_3AA_WDMA_STAT;
	if (test_bit(pindex, pmap))
		memcpy(&p_set->dma_output_stat, &param->stat_output,
			sizeof(struct param_dma_output));

	pindex = PARAM_3AA_WDMA_DRC_ZSL;
	if (test_bit(pindex, pmap))
		memcpy(&p_set->dma_output_drc_zsl, &param->drc_zsl_output,
			sizeof(struct param_dma_output));

	pindex = PARAM_3AA_WDMA_DRC_STRP;
	if (test_bit(pindex, pmap))
		memcpy(&p_set->dma_output_drc_strp, &param->drc_strp_output,
			sizeof(struct param_dma_output));

	pindex = PARAM_3AA_STRIPE_INPUT;
	if (test_bit(pindex, pmap))
		memcpy(&p_set->stripe_input, &param->stripe_input,
			sizeof(struct param_stripe_input));
}

static void is_hw_ipp_internal_shot(struct is_hw_ip *hw_ip, struct is_frame *frame,
		struct taa_param_set *p_set)
{
	u32 instance = atomic_read(&hw_ip->instance);

	hw_ip->internal_fcount[instance] = frame->fcount;

	/* Disable ALL WDMAs */
	p_set->dma_output_zsl.cmd = DMA_OUTPUT_COMMAND_DISABLE;
	p_set->dma_output_strp.cmd = DMA_OUTPUT_COMMAND_DISABLE;
	p_set->dma_output_stat.cmd = DMA_OUTPUT_COMMAND_DISABLE;
	p_set->dma_output_drc_zsl.cmd = DMA_OUTPUT_COMMAND_DISABLE;
	p_set->dma_output_drc_strp.cmd = DMA_OUTPUT_COMMAND_DISABLE;
}

static void is_hw_ipp_external_shot(struct is_hw_ip *hw_ip, struct is_frame *frame,
		struct taa_param_set *p_set)
{
	struct is_param_region *p_region;
	u32 b_idx = frame->cur_buf_index;
	u32 instance = atomic_read(&hw_ip->instance);

	if (!frame->shot) {
		err("frame->shot is NULL");
		return;
	}

	hw_ip->internal_fcount[instance] = 0;

	/*
	 * Due to async shot,
	 * it should refer the param_region from the current frame,
	 * not from the device region.
	 */
	p_region = frame->parameter;

	is_hw_ipp_update_param(hw_ip, p_region, p_set, frame->pmap, instance);

	/* DMA settings */
	CALL_HW_OPS(hw_ip, dma_cfg, "ipp_dma_input",
			hw_ip, frame, b_idx, frame->num_buffers,
			&p_set->dma_input.cmd,
			p_set->dma_input.plane,
			p_set->input_dva,
			frame->dvaddr_buffer);

	CALL_HW_OPS(hw_ip, dma_cfg, "ipp_zsl",
			hw_ip, frame, b_idx, frame->num_buffers,
			&p_set->dma_output_zsl.cmd,
			p_set->dma_output_zsl.plane,
			p_set->output_dva_zsl,
			frame->dva_ipp_zsl);

	CALL_HW_OPS(hw_ip, dma_cfg, "ipp_strp",
			hw_ip, frame, b_idx, frame->num_buffers,
			&p_set->dma_output_strp.cmd,
			p_set->dma_output_strp.plane,
			p_set->output_dva_strp,
			frame->dva_ipp_strp);

	CALL_HW_OPS(hw_ip, dma_cfg, "ipp_drc_zsl",
			hw_ip, frame, b_idx, frame->num_buffers,
			&p_set->dma_output_drc_zsl.cmd,
			p_set->dma_output_drc_zsl.plane,
			p_set->output_dva_drc_zsl,
			frame->dva_ipp_drc_zsl);

	CALL_HW_OPS(hw_ip, dma_cfg, "ipp_drc_strp",
			hw_ip, frame, b_idx, frame->num_buffers,
			&p_set->dma_output_drc_strp.cmd,
			p_set->dma_output_drc_strp.plane,
			p_set->output_dva_drc_strp,
			frame->dva_ipp_drc_strp);
}

static int is_hw_ipp_set_config(struct is_hw_ip *hw_ip, u32 chain_id,
		u32 instance, u32 fcount, void *conf)
{
	struct is_hw_ipp *hw;
	struct is_ipp_config *ipp_config = (struct is_ipp_config *)conf;

	if (!hw_ip->priv_info) {
		err("hw_ip->priv_info is NULL");
		return 0;
	}

	if (!conf) {
		err("conf is NULL");
		return 0;
	}

	msdbg_hw(2, "[F%d] set_config\n", instance, hw_ip, fcount);

	hw = (struct is_hw_ipp *)hw_ip->priv_info;

	if (hw->config.sensor_center_x != ipp_config->sensor_center_x ||
	    hw->config.sensor_center_y != ipp_config->sensor_center_y)
		msinfo_hw("[F:%d] IPP cgras/luma_shading sensor_center(%d x %d)\n",
				instance, hw_ip, fcount,
				ipp_config->sensor_center_x,
				ipp_config->sensor_center_y);

	if (hw->config.bitmask_bypass != ipp_config->bitmask_bypass)
		msinfo_hw("[F:%d] IPP bitmask_bypass(%d)\n",
				instance, hw_ip, fcount,
				ipp_config->bitmask_bypass);

	if (hw->config.dtp_bypass != ipp_config->dtp_bypass)
		msinfo_hw("[F:%d] IPP dtp_bypass(%d)\n",
				instance, hw_ip, fcount,
				ipp_config->dtp_bypass);

	if (hw->config.blc_bypass != ipp_config->blc_bypass)
		msinfo_hw("[F:%d] IPP blc_bypass(%d)\n",
				instance, hw_ip, fcount,
				ipp_config->blc_bypass);

	if (hw->config.cgras_bypass != ipp_config->cgras_bypass)
		msinfo_hw("[F:%d] IPP cgras_bypass(%d)\n",
				instance, hw_ip, fcount,
				ipp_config->cgras_bypass);

	if (hw->config.despeckle_bypass != ipp_config->despeckle_bypass)
		msinfo_hw("[F:%d] IPP despeckle_bypass(%d)\n",
				instance, hw_ip, fcount,
				ipp_config->despeckle_bypass);

	if (hw->config.thstat_bypass != ipp_config->thstat_bypass ||
	    hw->config.grid_w != ipp_config->grid_w ||
	    hw->config.grid_w != ipp_config->grid_w)
		msinfo_hw("[F:%d] IPP thstat_bypass(%d), grid(%d x %d)\n",
				instance, hw_ip, fcount,
				ipp_config->thstat_bypass,
				ipp_config->grid_w, ipp_config->grid_h);

	if (hw->config.rgbyhist_bypass != ipp_config->rgbyhist_bypass ||
	    hw->config.rgby_bin_num != ipp_config->rgby_bin_num ||
	    hw->config.rgby_hist_num != ipp_config->rgby_hist_num)
		msinfo_hw("[F:%d] IPP rgbyhist_bypass(%d), bin(%d), hist(%d)\n",
				instance, hw_ip, fcount,
				ipp_config->rgbyhist_bypass,
				ipp_config->rgby_bin_num, ipp_config->rgby_hist_num);

	if (hw->config.wbg_bypass != ipp_config->wbg_bypass)
		msinfo_hw("[F:%d] IPP wbg_bypass(%d)\n",
				instance, hw_ip, fcount,
				ipp_config->wbg_bypass);

	if (hw->config.gamma_bayer_bypass != ipp_config->gamma_bayer_bypass)
		msinfo_hw("[F:%d] IPP gamma_bayer_bypass(%d)\n", instance, hw_ip, fcount,
			  ipp_config->gamma_bayer_bypass);

	if (hw->config.cdaf_bypass != ipp_config->cdaf_bypass)
		msinfo_hw("[F:%d] IPP cdaf_bypass(%d)\n",
				instance, hw_ip, fcount,
				ipp_config->cdaf_bypass);

	if (hw->config.drcclct_bypass != ipp_config->drcclct_bypass)
		msinfo_hw("[F:%d] IPP drcclct_bypass(%d)\n", instance, hw_ip, fcount,
			  ipp_config->drcclct_bypass);

	memcpy(&hw->config, conf, sizeof(hw->config));

	return 0;
}

static int is_hw_ipp_g_bitwidth(u32 bitwidth)
{
	switch (bitwidth) {
	case 10:
		return INPUT_10B;
	case 12:
		return INPUT_12B;
	case 14:
		return INPUT_14B;
	default:
		return -EINVAL;
	}
}

static int is_hw_ipp_init_config(struct is_hw_ip *hw_ip, u32 instance, struct is_frame *frame)
{
	struct is_hw_ipp *hw;
	void __iomem *base;
	struct taa_param_set *p_set;
	struct param_otf_input *otf_in;
	struct param_dma_input *dma_in;
	struct ipp_lic_cfg lic_cfg;
	enum ipp_lic_mode lic_mode = IPP_LIC_DYNAMIC;
	u32 width, height;
	u32 pixel_order;
	enum ipp_input_bitwidth bitwidth;

	hw = (struct is_hw_ipp *)hw_ip->priv_info;
	base = hw_ip->regs[REG_SETA];
	p_set = &hw->param_set[instance];

	otf_in = &p_set->otf_input;
	dma_in = &p_set->dma_input;

	if (otf_in->cmd == OTF_INPUT_COMMAND_ENABLE) {
		hw->input = OTF;
		width = otf_in->width;
		height = otf_in->height;
		pixel_order = otf_in->order;
		bitwidth = is_hw_ipp_g_bitwidth(otf_in->bitwidth);
	} else if (dma_in->cmd == DMA_INPUT_COMMAND_ENABLE) {
		hw->input = DMA;
		width = dma_in->width;
		height = dma_in->height;
		pixel_order = dma_in->order;
		bitwidth = is_hw_ipp_g_bitwidth(dma_in->msb + 1);
	} else {
		mserr_hw("No input", instance, hw_ip);
		return -EINVAL;
	}

	is_hw_ipp_ctx_init(hw_ip);

	ipp_hw_s_post_frame_gap(base, 0);
	ipp_hw_s_input(base, hw->input, width, height);
	ipp_hw_s_int_enable(base);

	lic_cfg.bypass = false;
	lic_cfg.input_path = hw->input;
	lic_cfg.input_bitwidth = bitwidth;
	lic_cfg.input_width = width;
	lic_cfg.input_height = height;
	lic_cfg.mode = lic_mode;

	/*
	 *  Base of channel 1. Multiple of 32.
	 *                                 offset                7487
	 *  -------------------------------------------------------
	 *  |CH0 width                       |           CH1 width |
	 *  -------------------------------------------------------
	 */
	 /* IPP0 for preview */
	if (hw_ip->id == DEV_HW_3AA0) {
		lic_cfg.buffer_offset = MIN(ALIGN(width, 32), IPP_LINE_BUFFER_MAX);
	} else {
		/* IPP1 for Remosaic */
		if (width > IPP_LINE_BUFFER_MAX)
			lic_cfg.buffer_offset = 0;
		/* IPP1(RDMA path) for DNG capture */
		else if (hw->input == DMA)
			lic_cfg.buffer_offset = MIN(ALIGN(width, 32), IPP_LINE_BUFFER_MAX);
		/* IPP1(OTF path) for dual camera */
		else
			lic_cfg.buffer_offset = ALIGN(IPP_LINE_BUFFER_MAX - (width + 32), 32);
	}
	ipp_hw_s_lic_cfg(hw_ip->locomotive->regs[REG_SETA], &lic_cfg, hw->input);
	ipp_hw_s_lic_size(base, &lic_cfg);

	atomic_set(&hw->start_fcount, 0);

	msinfo_hw("init_config: %s_IN size %dx%d lic_mode %d offset %d\n",
			atomic_read(&hw_ip->instance), hw_ip,
			(hw->input == OTF) ? "OTF" : "DMA",
			width, height, lic_mode, lic_cfg.buffer_offset);

	return 0;
}

static void is_hw_ipp_s_stat_cfg(struct is_hw_ip *hw_ip, u32 instance,
		struct taa_param_set *p_set)
{
	int ret;
	struct pablo_crta_buf_info buf_info = { 0, };
	struct pablo_crta_bufmgr *bufmgr;
#if (defined(SECURE_CAMERA_STAT_SECMAP) && SECURE_CAMERA_FACE)
	struct pablo_internal_subdev *sd;
	u32 scenario = hw_ip->region[instance]->parameter.sensor.config.scenario;
#endif
	bufmgr = pablo_get_crta_bufmgr(subdev_to_buf[IS_IPP_STAT], instance, hw_ip->ch);
	ret = CALL_CRTA_BUFMGR_OPS(bufmgr, get_free_buf, p_set->fcount, true, &buf_info);

#if (defined(SECURE_CAMERA_STAT_SECMAP) && SECURE_CAMERA_FACE)
	sd = (struct pablo_internal_subdev *)bufmgr->priv;
	if (scenario == IS_SCENARIO_SECURE && (!sd->secure_maped)) {
		for (int i = 0; i < sd->num_buffers; i++) {
			is_hw_ipp_stat_secmap((dma_addr_t)sg_dma_address(sd->pb[i]->sgt->sgl), sd->width * sd->height,
				sg_phys(sd->pb[i]->sgt->sgl), SMC_SECCAM_STAT_MAP);
		}
		sd->secure_maped = true;
	}
#endif

	if (ret || !buf_info.dva_cstat)
		msdbg_hw(2, "Not enough frame(%d)", instance, hw_ip, IS_IPP_STAT);

	ipp_hw_s_stat_cfg(IS_IPP_STAT, buf_info.dva_cstat, p_set);
}

static int is_hw_ipp_s_iq_regs(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_ipp *hw = hw_ip->priv_info;
	void __iomem *corex_base;
	struct is_hw_ipp_iq *iq_set = NULL;
	struct cr_set *regs;
	unsigned long flag;
	u32 regs_size, i;
	bool configured = false;

	iq_set = &hw->iq_set;

	corex_base = hw_ip->regs[REG_SETA] + IPP_COREX_SDW_OFFSET;

	spin_lock_irqsave(&iq_set->slock, flag);

	if (test_and_clear_bit(CR_SET_CONFIG, &iq_set->state)) {
		regs = iq_set->regs;
		regs_size = iq_set->size;

		if (!test_bit(HW_CONFIG, &hw_ip->state) ||
		    hw->cur_iq_set.size != regs_size ||
		    memcmp(hw->cur_iq_set.regs, regs, sizeof(struct cr_set) * regs_size) != 0) {
			for (i = 0; i < regs_size; i++) {
				writel_relaxed(regs[i].reg_data, corex_base + regs[i].reg_addr);

				if (regs[i].reg_addr == 0) {
					mserr_hw("regs[%d].reg_addr (%d, %d) is not valid, regs_size(%d)\n",
							instance, hw_ip, i, regs[i].reg_addr, regs[i].reg_data,
							regs_size);
					return -EINVAL;
				}
			}
			memcpy(hw->cur_iq_set.regs, regs, sizeof(struct cr_set) * regs_size);
			hw->cur_iq_set.size = regs_size;
		}

		set_bit(CR_SET_EMPTY, &iq_set->state);
		configured = true;
	}

	spin_unlock_irqrestore(&iq_set->slock, flag);

	if (!configured) {
		mswarn_hw("[F%d]iq_set is NOT configured. iq_set (%d/0x%lx) cur_iq_set %d",
				instance, hw_ip,
				atomic_read(&hw_ip->fcount),
				iq_set->fcount, iq_set->state, hw->cur_iq_set.fcount);
		return -EINVAL;
	}

	return 0;
}

static void is_hw_ipp_s_block_reg(struct is_hw_ip *hw_ip, struct taa_param_set *p_set)
{
	msdbg_hw(4, "%s\n", p_set->instance_id, hw_ip, __func__);

	ipp_hw_s_default_blk_cfg(hw_ip->regs[REG_SETA]);
}

static int calc_prev_strip_crop_width_sum(const struct param_stripe_input *stripe_input,
	u32 crop_offset, u32 *sum_width)
{
	u32 i, sum = 0;

	if (stripe_input->index == 0) {
		*sum_width = 0;
		return 0;
	}

	for (i = 0; i < stripe_input->index; i++)
		sum += ZERO_IF_NEG((s32)stripe_input->stripe_roi_start_pos_x[i + 1] -
			(s32)stripe_input->stripe_roi_start_pos_x[i]);

	*sum_width = (sum > crop_offset) ? (sum - crop_offset) : 0;

	return 0;
}

static u32 calc_strip_input_width(const struct param_stripe_input *stripe_input)
{
	u32 index = stripe_input->index;
	u32 width;

	width = ZERO_IF_NEG((s32)stripe_input->stripe_roi_start_pos_x[index + 1] -
		(s32)stripe_input->stripe_roi_start_pos_x[index]);

	if (index == 0)
		width += stripe_input->right_margin;
	else if (index == stripe_input->total_count - 1)
		width += stripe_input->left_margin;
	else
		width += stripe_input->left_margin + stripe_input->right_margin;

	return width;
}

static void calc_bcrop0_cfg(u32 hw_input,
	struct taa_param_set *p_set, struct is_crop *bcrop0)
{
	struct param_stripe_input *stripe_input;

	if (hw_input == OTF) {
		bcrop0->x = p_set->otf_input.bayer_crop_offset_x;
		bcrop0->y = p_set->otf_input.bayer_crop_offset_y;
		bcrop0->w = p_set->otf_input.bayer_crop_width;
		bcrop0->h = p_set->otf_input.bayer_crop_height;
		return;
	}

	stripe_input = &p_set->stripe_input;
	if (stripe_input->total_count) {
		bcrop0->x = 0;
		bcrop0->y = 0;
		bcrop0->w = calc_strip_input_width(stripe_input);
		bcrop0->h = stripe_input->full_height;
		return;
	}

	bcrop0->x = p_set->dma_input.bayer_crop_offset_x;
	bcrop0->y = p_set->dma_input.bayer_crop_offset_y;
	bcrop0->w = p_set->dma_input.bayer_crop_width;
	bcrop0->h = p_set->dma_input.bayer_crop_height;
}

static void calc_bcrop2_cfg(u32 hw_input,
	struct taa_param_set *p_set, struct is_crop *bcrop2)
{
	u32 roi_width;
	u32 prev_sum_width;
	u32 remain_width;
	struct param_stripe_input *stripe_input = &p_set->stripe_input;
	struct param_dma_input *dma_input = &p_set->dma_input;

	if (!stripe_input->total_count) {
		bcrop2->x = 0;
		bcrop2->y = 0;
		bcrop2->w = 0;
		bcrop2->h = 0;
		return;
	}

	roi_width = ZERO_IF_NEG(stripe_input->stripe_roi_start_pos_x[stripe_input->index + 1] -
		stripe_input->stripe_roi_start_pos_x[stripe_input->index]);

	if (stripe_input->index == 0)
		bcrop2->x = dma_input->bayer_crop_offset_x;
	else
		bcrop2->x = stripe_input->left_margin;

	bcrop2->y = dma_input->bayer_crop_offset_y;

	if (stripe_input->index == 0) {
		bcrop2->w = roi_width - dma_input->bayer_crop_offset_x;
	} else {
		calc_prev_strip_crop_width_sum(stripe_input,
			dma_input->bayer_crop_offset_x, &prev_sum_width);
		remain_width = ZERO_IF_NEG((s32)dma_input->bayer_crop_width -
			(s32)prev_sum_width);
		bcrop2->w = min(roi_width, remain_width);
	}

	bcrop2->h = dma_input->bayer_crop_height;
}

static int is_hw_ipp_s_size_regs(struct is_hw_ip *hw_ip, struct taa_param_set *p_set,
				 struct is_frame *frame, struct ipp_size_cfg *config)
{
	struct is_hw_ipp *hw;
	void __iomem *base;
	struct is_ipp_config *iq_config;
	u32 calibrated_width, calibrated_height;
	u32 sensor_binning_ratio_x, sensor_binning_ratio_y;
	u32 binned_sensor_width, binned_sensor_height;
	u32 sensor_crop_width, sensor_crop_height;
	struct param_stripe_input *stripe_input;

	hw = (struct is_hw_ipp *)hw_ip->priv_info;
	base = hw_ip->regs[REG_SETA];
	iq_config = &hw->config;

	stripe_input = &p_set->stripe_input;
	calibrated_width = p_set->sensor_config.calibrated_width;
	calibrated_height = p_set->sensor_config.calibrated_height;
	sensor_binning_ratio_x = p_set->sensor_config.sensor_binning_ratio_x;
	sensor_binning_ratio_y = p_set->sensor_config.sensor_binning_ratio_y;
	binned_sensor_width = calibrated_width * 1000 / sensor_binning_ratio_x;
	binned_sensor_height = calibrated_height * 1000 / sensor_binning_ratio_y;
	sensor_crop_width = p_set->sensor_config.width;
	sensor_crop_height = p_set->sensor_config.height;

	config->sensor_calibrated.w = calibrated_width;
	config->sensor_calibrated.h = calibrated_height;

	if ((iq_config->sensor_center_x < calibrated_width) && iq_config->sensor_center_x)
		config->sensor_center_x = iq_config->sensor_center_x;
	else
		config->sensor_center_x = calibrated_width / 2;

	if ((iq_config->sensor_center_y < calibrated_height) && iq_config->sensor_center_y)
		config->sensor_center_y = iq_config->sensor_center_y;
	else
		config->sensor_center_y = calibrated_height / 2;

	config->sensor_binning_x = sensor_binning_ratio_x;
	config->sensor_binning_y = sensor_binning_ratio_y;
	config->sensor_crop.x = ((binned_sensor_width - sensor_crop_width) >> 1) & (~0x1);
	config->sensor_crop.y = ((binned_sensor_height - sensor_crop_height) >> 1) & (~0x1);
	config->sensor_crop.w = sensor_crop_width;
	config->sensor_crop.h = sensor_crop_height;

	/* BCROP 0 */
	calc_bcrop0_cfg(hw->input, p_set, &config->bcrop0);
	/* BCROP 2 */
	calc_bcrop2_cfg(hw->input, p_set, &config->bcrop2);

	/* BDS */
	if (p_set->dma_output_strp.cmd == DMA_OUTPUT_COMMAND_ENABLE) {
		config->bds.w = stripe_input->total_count ? config->bcrop0.w : p_set->dma_output_strp.width;
		config->bds.h = stripe_input->total_count ? config->bcrop0.h : p_set->dma_output_strp.height;
	} else {
		config->bds.w = config->bcrop0.w;
		config->bds.h = config->bcrop0.h;
	}

	config->lsc_step_x = iq_config->lsc_step_x;
	config->lsc_step_y = iq_config->lsc_step_y;

	msdbg_hw(2, "[SENSOR] calibrated: %dx%d (center %d, %d) -> binning %dx%d ->\n",
		 p_set->instance_id, hw_ip, config->sensor_calibrated.w,
		 config->sensor_calibrated.h, config->sensor_center_x, config->sensor_center_y,
		 config->sensor_binning_x, config->sensor_binning_y);
	msdbg_hw(2, "[SENSOR] crop %d, %d, %dx%d", p_set->instance_id, hw_ip, config->sensor_crop.x,
		 config->sensor_crop.y, config->sensor_crop.w, config->sensor_crop.h);
	msdbg_hw(2, "[BCROP0] %d, %d, %dx%d\n", p_set->instance_id, hw_ip, config->bcrop0.x,
		 config->bcrop0.y, config->bcrop0.w, config->bcrop0.h);
	msdbg_hw(2, "[BCROP2] %d, %d, %dx%d\n", p_set->instance_id, hw_ip, config->bcrop2.x,
		 config->bcrop2.y, config->bcrop2.w, config->bcrop2.h);
	msdbg_hw(2, "[BDS] %dx%d\n", p_set->instance_id, hw_ip, config->bds.w, config->bds.h);

	ipp_hw_update_lic_width(base, &p_set->stripe_input);

	ipp_hw_s_crop(base, config);
	ipp_hw_s_bds(base, config, &p_set->stripe_input);

	if (!iq_config->cgras_bypass)
		ipp_hw_s_cgras(base, config, &p_set->stripe_input);

	if (!iq_config->despeckle_bypass)
		ipp_hw_s_despeckle(base, config, &p_set->stripe_input);

	if (!iq_config->dtp_bypass)
		ipp_hw_s_dtp(base, config);

	if (!iq_config->drcclct_bypass
		&& (p_set->dma_output_drc_zsl.cmd == DMA_OUTPUT_COMMAND_ENABLE
		|| p_set->dma_output_drc_strp.cmd == DMA_OUTPUT_COMMAND_ENABLE)) {
		config->drc_expected_grid_step_bit[IPP_DRC_ZSL] =
			iq_config->drc_expected_grid_step_bit[IPP_DRC_ZSL];
		config->drc_expected_grid_step_bit[IPP_DRC_STRP] =
			iq_config->drc_expected_grid_step_bit[IPP_DRC_STRP];
		ipp_hw_s_drc(base, config, &p_set->stripe_input);
	}

	return 0;

}

static int is_hw_ipp_s_dma(struct is_hw_ip *hw_ip, struct taa_param_set *p_set,
	struct ipp_size_cfg *size_config)
{
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;
	u32 dma_id;
	u32 prev_sum_width;
	u32 ret = 0;

	/* RDMA cfg */
	for (dma_id = IPP_R_BYR; dma_id < IPP_RDMA_NUM; dma_id++) {
		ret |= ipp_hw_s_rdma_cluster(hw_ip->locomotive->regs[REG_SETA], hw_ip->id, p_set);
		ret |= ipp_hw_s_rdma_client(&hw->dma[dma_id], p_set);
	}

	/* WDMA cfg */
	calc_prev_strip_crop_width_sum(&p_set->stripe_input, p_set->dma_input.bayer_crop_offset_x, &prev_sum_width);
	for (dma_id = IPP_W_ZSL; dma_id < IPP_DMA_NUM; dma_id++) {
		ret |= ipp_hw_s_wdma_cluster(hw_ip->locomotive->regs[REG_SETA], hw_ip->id, dma_id, p_set);
		ret |= ipp_hw_s_wdma_client(&hw->dma[dma_id], p_set, prev_sum_width, size_config->bcrop2.w);
	}

	return ret;
}

void is_hw_ipp_s_dma_cfg(struct taa_param_set *p_set, struct is_ipp_config *conf,
			 struct ipp_size_cfg *size_config)
{
	u32 byte_per_bin = sizeof(u32);

	/* Each formula follows the guide from IQ */
	if (conf->thstat_bypass) {
		p_set->dma_output_stat.cmd = DMA_OUTPUT_COMMAND_DISABLE;
	} else {
		p_set->dma_output_stat.cmd = DMA_OUTPUT_COMMAND_ENABLE;
		p_set->dma_output_stat.width =
			(28 * UTL_ALIGN_UP(conf->grid_w, 4) * conf->grid_h +
			 conf->rgby_hist_num * conf->rgby_bin_num * byte_per_bin);
		p_set->dma_output_stat.height = 1;

		if (!p_set->dma_output_stat.width || !p_set->dma_output_stat.height) {
			p_set->dma_output_stat.cmd = DMA_OUTPUT_COMMAND_DISABLE;
			warn_hw("[%d][IPP][F%d] Invalid PRE size %dx%d", p_set->instance_id, p_set->fcount,
					p_set->dma_output_stat.width, p_set->dma_output_stat.height);
		}

		dbg_hw(3, "[%d][IPP]set_config-%s:[F%d] pre %dx%d\n",
				p_set->instance_id,
				__func__,
				p_set->fcount,
				conf->grid_w,
				conf->grid_h);
	}

	if (conf->drcclct_bypass) {
		p_set->dma_output_drc_zsl.cmd = DMA_OUTPUT_COMMAND_DISABLE;
		p_set->dma_output_drc_strp.cmd = DMA_OUTPUT_COMMAND_DISABLE;
	} else {
		p_set->dma_output_drc_zsl.width = size_config->drc_zsl.w;
		p_set->dma_output_drc_zsl.height = size_config->drc_zsl.h;
		p_set->dma_output_drc_zsl.bitwidth = DMA_INOUT_BIT_WIDTH_8BIT;

		if (!p_set->dma_output_drc_zsl.width || !p_set->dma_output_drc_zsl.height) {
			p_set->dma_output_drc_zsl.cmd = DMA_OUTPUT_COMMAND_DISABLE;
			warn_hw("[%d][IPP][F%d] Invalid DRCCLT size %dx%d", p_set->instance_id, p_set->fcount,
					p_set->dma_output_drc_zsl.width,
					p_set->dma_output_drc_zsl.height);
		}

		p_set->dma_output_drc_strp.width = size_config->drc_strp.w;
		p_set->dma_output_drc_strp.height = size_config->drc_strp.h;
		p_set->dma_output_drc_strp.bitwidth = DMA_INOUT_BIT_WIDTH_8BIT;

		if (!p_set->dma_output_drc_strp.width || !p_set->dma_output_drc_strp.height) {
			p_set->dma_output_drc_strp.cmd = DMA_OUTPUT_COMMAND_DISABLE;
			warn_hw("[%d][IPP][F%d] Invalid DRCCLT size %dx%d", p_set->instance_id,
				p_set->fcount, p_set->dma_output_drc_strp.width,
				p_set->dma_output_drc_strp.height);
		}
	}
}

static int is_hw_ipp_trigger(struct is_hw_ip *hw_ip, u32 instance, u32 fcount)
{
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;
	void __iomem *base = hw_ip->regs[REG_SETA];

	u32 row = hw->param_set[instance].otf_input.height;

	if (hw->param_set[instance].sensor_config.max_target_fps < FAST_FPS)
		row = row / 2;
	else
		row = row * REQ_CINROW_RATIO_AT_FAST_FPS / 100;

	switch (hw->input) {
	case OTF:
		ipp_hw_s_int_on_col_row(base, true, IPP_CINFIFO, 0, row);
		if (!test_bit(HW_CONFIG, &hw_ip->state)) {
			if (dbg_info.type == IPP_DBG_REG_DUMP_ON_START)
				ipp_hw_dump(hw_ip->regs[REG_SETA]);
			/* SW trigger & enable hw before sensor on */
			is_hw_ipp_s_global_enable(hw_ip, true);
		} else if (test_bit(HW_SUSPEND, &hw_ip->state)) {
			/* Resume corex with latest CR setting */
			ipp_hw_corex_resume(base);
		} else {
			/* HW trigger after next configuration */
			ipp_hw_s_corex_type(base, COREX_COPY);
			if (dbg_info.type == IPP_DBG_REG_DUMP_ON_SHOT)
				ipp_hw_dump(hw_ip->regs[REG_SETA]);
		}
		break;
	case DMA:
		ipp_hw_s_int_on_col_row(base, false, 0, 0, 0);
		return ipp_hw_s_one_shot_enable(base);
	default:
		mserr_hw("Not supported input %d", instance, hw_ip, hw->input);
		return -EINVAL;
	}

	return 0;
}

static int _is_hw_ipp_shot(struct is_hw_ip *hw_ip, struct is_frame *frame, ulong hw_map)
{
	int ret;
	struct is_hw_ipp *hw;
	struct taa_param_set *p_set;
	u32 instance = atomic_read(&hw_ip->instance);
	u32 b_idx, batch_num;
	ulong debug_iq = (unsigned long) is_get_debug_param(IS_DEBUG_PARAM_IQ);
	struct ipp_size_cfg size_config;

	msdbgs_hw(2, "[F%d][T%d]shot\n", instance, hw_ip, frame->fcount, frame->type);

	if (!test_bit_variables(hw_ip->id, &hw_map))
		return 0;

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	hw = (struct is_hw_ipp *)hw_ip->priv_info;
	if (!test_bit(instance, &hw_ip->run_rsc_state)) {
		mserr_hw("not run!!", instance, hw_ip);
		clear_bit(CR_SET_CONFIG, &hw->iq_set.state);
		set_bit(CR_SET_EMPTY, &hw->iq_set.state);
		return -EINVAL;
	}

	p_set = &hw->param_set[instance];
	b_idx = frame->cur_buf_index;

	if (frame->type == SHOT_TYPE_INTERNAL)
		is_hw_ipp_internal_shot(hw_ip, frame, p_set);
	else
		is_hw_ipp_external_shot(hw_ip, frame, p_set);

	p_set->instance_id = instance;
	p_set->fcount = frame->fcount;

	/* multi-buffer */
	hw_ip->num_buffers = frame->num_buffers;
	hw->hw_fro_en = (hw_ip->num_buffers & 0xffff) > 1 ? true : false;
	batch_num = hw_ip->framemgr->batch_num;

	if (!test_bit(HW_CONFIG, &hw_ip->state)) {
		ret = is_hw_ipp_init_config(hw_ip, instance, frame);
		if (ret) {
			mserr_hw("init_config fail", instance, hw_ip);
			return ret;
		}

		if (hw_ip->frame_type == LIB_FRAME_HDR_SHORT)
			is_hw_ipp_internal_shot(hw_ip, frame, p_set);
	}

	/* Shot */
	ipp_hw_s_corex_type(hw_ip->regs[REG_SETA], COREX_IGNORE);

	if (is_debug_support_crta()) {
		if (likely(!test_bit(hw_ip->id, &debug_iq))) {
			CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, frame->fcount, DEBUG_POINT_RTA_REGS_E);
			ret = is_hw_ipp_s_iq_regs(hw_ip, instance);
			CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, frame->fcount, DEBUG_POINT_RTA_REGS_X);
			if (ret)
				mserr_hw("is_hw_ipp_s_iq_regs is fail", instance, hw_ip);
		} else {
			msdbg_hw(1, "bypass s_iq_regs\n", instance, hw_ip);
		}
	}

	if (unlikely(!hw->cur_iq_set.size)) {
		is_hw_ipp_s_block_reg(hw_ip, p_set);
		is_hw_ipp_set_config(hw_ip, 0, instance, frame->fcount, &conf_default);
	}

	ret = is_hw_ipp_s_size_regs(hw_ip, p_set, frame, &size_config);
	if (ret) {
		mserr_hw("s_size_regs is fail", instance, hw_ip);
		goto shot_fail_recovery;
	}

	/* update crc seed param */
	is_hw_ipp_s_crc(hw_ip);

	/* update stat param */
	is_hw_ipp_s_dma_cfg(&hw->param_set[instance], &hw->config, &size_config);
	is_hw_ipp_s_stat_cfg(hw_ip, instance, p_set);

	if (frame->type == SHOT_TYPE_EXTERNAL) {
		frame->shot_ext->shot.udm.drcGridInfo[0] = size_config.drc_grid_step[0][0];
		frame->shot_ext->shot.udm.drcGridInfo[1] = size_config.drc_grid_step[0][1];
		frame->shot_ext->shot.udm.drcGridInfo[2] = size_config.drc_grid_step[1][0];
		frame->shot_ext->shot.udm.drcGridInfo[3] = size_config.drc_grid_step[1][1];
		frame->shot_ext->shot.udm.drcGridInfo[4] =
			(size_config.drc_zsl.w & 0xFFFF) | ((size_config.drc_zsl.h & 0xFFFF) << 16);
		frame->shot_ext->shot.udm.drcGridInfo[5] =
			(size_config.drc_strp.w & 0xFFFF) | ((size_config.drc_strp.h & 0xFFFF) << 16);
	}

	ret = is_hw_ipp_s_dma(hw_ip, p_set, &size_config);
	if (ret) {
		mserr_hw("s_dma fail", instance, hw_ip);
		goto shot_fail_recovery;
	}

	if (frame->result == IS_SHOT_CONFIG_LOCK_DELAY)
		ipp_hw_config_lock_delay_handler(hw_ip->regs[REG_SETA], hw_ip->ch,
						 hw->pb_camera_pool,
						 (hw_ip->num_buffers & 0xffff));

	ret = is_hw_ipp_trigger(hw_ip, instance, frame->fcount);
	if (ret) {
		mserr_hw("trigger fail", instance, hw_ip);
		goto shot_fail_recovery;
	}

	set_bit(HW_CONFIG, &hw_ip->state);

	return 0;

shot_fail_recovery:
	return ret;
}

static int is_hw_ipp_shot(struct is_hw_ip *hw_ip, struct is_frame *frame, ulong hw_map)
{
	int ret;
	unsigned long flag;
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;

	spin_lock_irqsave(&hw->slock_shot, flag);
	ret = _is_hw_ipp_shot(hw_ip, frame, hw_map);
	spin_unlock_irqrestore(&hw->slock_shot, flag);

	return ret;
}

static int is_hw_ipp_set_param(struct is_hw_ip *hw_ip, struct is_region *region,
		IS_DECLARE_PMAP(pmap), u32 instance, ulong hw_map)
{
	struct is_hw_ipp *hw;
	struct taa_param_set *p_set;

	if (!test_bit_variables(hw_ip->id, &hw_map))
		return 0;

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	hw_ip->region[instance] = region;

	hw = (struct is_hw_ipp *)hw_ip->priv_info;
	p_set = &hw->param_set[instance];

	is_hw_ipp_update_param(hw_ip, &region->parameter, p_set, pmap, instance);

	return 0;
}

static int is_hw_ipp_frame_ndone(struct is_hw_ip *hw_ip, struct is_frame *frame,
		enum ShotErrorType done_type)
{
	int ret = 0;

	if (done_type == IS_SHOT_TIMEOUT)
		is_hw_ipp_print_stall_status(hw_ip);

	if (test_bit(hw_ip->id, &frame->core_flag))
		ret = CALL_HW_OPS(hw_ip, frame_done, hw_ip, frame, -1,
				IS_HW_CORE_END, done_type, false);

	return ret;
}

static int is_hw_ipp_change_chain(struct is_hw_ip *hw_ip, u32 instance,
	u32 next_id, struct is_hardware *hardware)
{
	int ret = 0;
	struct is_hw_ipp *hw, *next_hw;
	u32 curr_id;
	u32 next_hw_id = DEV_HW_3AA0 + next_id;
	struct is_hw_ip *next_hw_ip;
	enum exynos_sensor_position sensor_position;

	curr_id = hw_ip->ch;
	if (curr_id == next_id) {
		mswarn_hw("Same chain (curr:%d, next:%d)", instance, hw_ip,
			curr_id, next_id);
		goto p_err;
	}

	hw = (struct is_hw_ipp *)hw_ip->priv_info;
	if (!hw) {
		mserr_hw("failed to get HW IPP", instance, hw_ip);
		return -ENODEV;
	}

	next_hw_ip = CALL_HW_CHAIN_INFO_OPS(hardware, get_hw_ip, next_hw_id);
	if (!next_hw_ip) {
		merr_hw("[ID:%d]invalid next next_hw_id", instance, next_hw_id);
		return -EINVAL;
	}

	next_hw = (struct is_hw_ipp *)next_hw_ip->priv_info;
	if (!next_hw) {
		mserr_hw("failed to get next HW IPP", instance, next_hw_ip);
		return -ENODEV;
	}

	if (!test_and_clear_bit(instance, &hw_ip->run_rsc_state))
		mswarn_hw("try to disable disabled instance", instance, hw_ip);

	ret = is_hw_ipp_disable(hw_ip, instance, hardware->hw_map[instance]);
	if (ret) {
		msinfo_hw("is_hw_ipp_disable is fail", instance, hw_ip);
		return -EINVAL;
	}

	/*
	 * Copy instance information.
	 * But do not clear current hw_ip,
	 * because logical(initial) HW must be referred at close time.
	 */
	next_hw->lib[instance] = hw->lib[instance];
	next_hw->param_set[instance] = hw->param_set[instance];
	next_hw->prfi[instance] = hw->prfi[instance];
	next_hw->sensor_itf[instance] = hw->sensor_itf[instance];

	next_hw_ip->group[instance] = hw_ip->group[instance];
	next_hw_ip->region[instance] = hw_ip->region[instance];

	sensor_position = hardware->sensor_position[instance];
	next_hw_ip->setfile[sensor_position] = hw_ip->setfile[sensor_position];

	/* set & clear physical HW */
	set_bit(next_hw_id, &hardware->hw_map[instance]);
	clear_bit(hw_ip->id, &hardware->hw_map[instance]);

	if (test_and_set_bit(instance, &next_hw_ip->run_rsc_state))
		mswarn_hw("try to enable enabled instance", instance, next_hw_ip);

	ret = is_hw_ipp_enable(next_hw_ip, instance, hardware->hw_map[instance]);
	if (ret) {
		msinfo_hw("is_hw_ipp_enable is fail", instance, next_hw_ip);
		return -EINVAL;
	}

	/*
	 * There is no change about rsccount when change_chain processed
	 * because there is no open/close operation.
	 * But if it isn't increased, abnormal situation can be occurred
	 * according to hw close order among instances.
	 */
	if (!test_bit(hw_ip->id, &hardware->logical_hw_map[instance])) {
		atomic_dec(&hw_ip->rsccount);
		msinfo_hw("decrease hw_ip rsccount(%d)", instance, hw_ip, atomic_read(&hw_ip->rsccount));
	}

	if (!test_bit(next_hw_ip->id, &hardware->logical_hw_map[instance])) {
		atomic_inc(&next_hw_ip->rsccount);
		msinfo_hw("increase next_hw_ip rsccount(%d)", instance, next_hw_ip, atomic_read(&next_hw_ip->rsccount));
	}

	msinfo_hw("change_chain done (state: curr(0x%lx) next(0x%lx))", instance, hw_ip,
		hw_ip->state, next_hw_ip->state);
p_err:
	return ret;
}

static int is_hw_ipp_set_regs(struct is_hw_ip *hw_ip, u32 chain_id,
	u32 instance, u32 fcount, struct cr_set *regs, u32 regs_size)
{
	struct is_hw_ipp *hw;
	struct is_hw_ipp_iq *iq_set;
	ulong flag = 0;

	if (!hw_ip->priv_info) {
		mserr_hw("hw_ip->priv_info(null)", instance, hw_ip);
		return -ENOMEM;
	}

	if (!regs) {
		mserr_hw("regs(null)", instance, hw_ip);
		return -ENOMEM;
	}

	hw = (struct is_hw_ipp *)hw_ip->priv_info;
	iq_set = &hw->iq_set;

	if (!test_and_clear_bit(CR_SET_EMPTY, &iq_set->state))
		return -EBUSY;

	msdbg_hw(2, "[F%d]Store IQ regs set: %p, size(%d)\n", instance, hw_ip,
			fcount, regs, regs_size);

	spin_lock_irqsave(&iq_set->slock, flag);

	iq_set->size = regs_size;
	iq_set->fcount = fcount;
	memcpy((void *)iq_set->regs, (void *)regs, (sizeof(struct cr_set) * regs_size));

	set_bit(CR_SET_CONFIG, &iq_set->state);

	spin_unlock_irqrestore(&iq_set->slock, flag);

	return 0;
}

static int is_hw_ipp_sensor_start(struct is_hw_ip *hw_ip, u32 instance)
{
#if IS_ENABLED(CONFIG_ENABLE_MODECHANGE_CAPTURE)
	int ret;
	u32 fcount;
	struct pablo_icpu_adt *icpu_adt;
	struct camera2_shot *shot;
	struct pablo_crta_bufmgr *crta_bufmgr;
	struct pablo_crta_buf_info shot_buf = { 0, }, pcfi_buf = { 0, };
	struct pablo_crta_frame_info *pcfi;
	struct is_group *head;
	struct is_hw_ip *head_hw_ip;
	struct is_device_sensor *sensor;
	struct is_sensor_interface *sensor_itf;

	struct is_frame *frame = NULL;
	struct is_group *group = hw_ip->group[instance];

	sensor = group->device->sensor;
	if (!sensor) {
		mswarn_hw("fail to get sensor", instance, hw_ip);
		return 0;
	}
	/* Shot msg before stream on for remosaic preview skip */
	if (!test_bit(IS_SENSOR_OTF_OUTPUT, &sensor->state)) {
		frame = sensor->mode_chg_frame;
		if (!frame) {
			mswarn_hw("fail to get frame for mode change", instance, hw_ip);
			return 0;
		}

		icpu_adt = hw_ip->hardware->icpu_adt;
		shot = frame->shot;
		instance = group->instance;
		fcount = frame->fcount;

		head = GET_HEAD_GROUP_IN_DEVICE(IS_DEVICE_ISCHAIN, group);
		if (!head) {
			err_hw("failed to get head group");
			return -EINVAL;
		}

		head_hw_ip = is_get_hw_ip(head->id, hw_ip->hardware);
		if (!head_hw_ip) {
			mgerr("invalid head_hw_ip", head, head);
			return -EINVAL;
		}

		crta_bufmgr = pablo_get_crta_bufmgr(PABLO_CRTA_BUF_PCFI, instance, hw_ip->ch);
		ret = CALL_CRTA_BUFMGR_OPS(crta_bufmgr, get_free_buf, fcount, true, &pcfi_buf);
		if (!ret) {
			sensor_itf = is_sensor_get_sensor_interface(sensor);
			pcfi = (struct pablo_crta_frame_info *)pcfi_buf.kva;
			if (!pcfi) {
				merr_adt("[F%d][PCFI]null pcfi buffer", instance, fcount);
				return -EINVAL;
			}

			if (sensor_itf)
				sensor_itf->cis_ext2_itf_ops.get_sensor_applied_seamless_mode(sensor_itf,
					&pcfi->prfi.applied_seamless_mode, frame->fcount);
			pcfi->prfi.bayer_pattern = (pcfi->prfi.applied_seamless_mode.mode & SENSOR_MODE_CROPPED_RMS) ?
					pcfi->prfi.applied_seamless_mode.remosaic_crop_zoom_ratio & 0x03 :
					is_sensor_get_bayer_pattern(sensor);
			pcfi->prfi.applied_nfi_sensor_mode = sensor->nfi_toggle;
			pcfi->prfi.magic = PABLO_CRTA_MAGIC_NUMBER;
		} else {
			merr_adt("[F%d][PCFI]failed to get_free_buf, ret(%d)",
					instance, fcount, ret);
			return ret;
		}

		minfo_adt("[F%d][G:%s][S:%s]shot_prepare_once for mode change [C:0x%lx]\n", instance,
				frame->fcount, group_id_name[group->id],
				hw_frame_state_name[frame->state],
				frame->core_flag);

		/* get shot va */
		shot_buf.kva = shot;
		shot_buf.dva = frame->shot_dva;

		CALL_ADT_MSG_OPS(icpu_adt, send_msg_shot, instance, (void *)group, (void *)frame,
			fcount, &shot_buf, &pcfi_buf);
	}
#endif
	return 0;
}

int is_hw_ipp_dump_regs(struct is_hw_ip *hw_ip, u32 instance, u32 fcount, struct cr_set *regs,
			  u32 regs_size, u32 mode)
{
	void __iomem *base;

	switch (mode) {
	case IS_REG_DUMP_CR:
		base = hw_ip->regs[REG_SETA];
		ipp_hw_dump(base);
		break;
	default:
		return -EINVAL;
	}

	return 0;
}

static int is_hw_ipp_notify_timeout(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;

	if (!hw->is_sfr_dumped) {
		ipp_hw_dump(hw_ip->regs[REG_SETA]);
		hw->is_sfr_dumped = true;
	}

	return 0;
}

static void is_hw_ipp_suspend(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;
	int ret;

	if (!is_debug_support_crta())
		return;

	if (!test_bit(HW_CONFIG, &hw_ip->state)) {
		mswarn_hw("Not configured. Skip suspend.", instance, hw_ip);
		return;
	}

	msinfo_hw("suspend\n", instance, hw_ip);

	ret = CALL_ADT_MSG_OPS(hw->icpu_adt, send_msg_stop, instance, PABLO_STOP_SUSPEND);
	if (ret)
		mswarn_hw("icpu_adt send_msg_stop fail. ret %d", instance, hw_ip, ret);

	is_hw_ipp_set_config(hw_ip, 0, instance, 0, &conf_default);

	set_bit(HW_SUSPEND, &hw_ip->state);
}

static int is_hw_ipp_reset(struct is_hw_ip *hw_ip, u32 instance)
{
	msinfo_hw("reset\n", instance, hw_ip);

	if (ipp_hw_s_reset(hw_ip->locomotive->regs[REG_SETA])) {
		mserr_hw("sw reset fail", instance, hw_ip);
		return -ENODEV;
	}

	return 0;
}

static void ipp_hw_g_pcfi(struct is_hw_ip *hw_ip, u32 instance, struct is_frame *frame,
				struct pablo_rta_frame_info *prfi)
{
	struct is_hw_ipp *hw;
	struct taa_param *taa_p;
	struct is_crop in_crop;
	struct is_sensor_interface *sensor_itf;
	struct is_device_sensor *sensor;
	struct param_stripe_input *stripe_input;

	hw = (struct is_hw_ipp *)hw_ip->priv_info;

	/* handle internal shot prfi */
	if (frame->type == SHOT_TYPE_INTERNAL) {
		memcpy(prfi, &hw->prfi[instance], sizeof(struct pablo_rta_frame_info));
		return;
	}

	taa_p = &frame->parameter->taa;
	stripe_input = &taa_p->stripe_input;

	prfi->sensor_calibration_size.width = frame->shot->udm.frame_info.sensor_size[0];
	prfi->sensor_calibration_size.height = frame->shot->udm.frame_info.sensor_size[1];
	prfi->sensor_binning.x = frame->shot->udm.frame_info.sensor_binning[0];
	prfi->sensor_binning.y = frame->shot->udm.frame_info.sensor_binning[1];
	prfi->sensor_crop.offset.x = frame->shot->udm.frame_info.sensor_crop_region[0];
	prfi->sensor_crop.offset.y = frame->shot->udm.frame_info.sensor_crop_region[1];
	prfi->sensor_crop.size.width = frame->shot->udm.frame_info.sensor_crop_region[2];
	prfi->sensor_crop.size.height = frame->shot->udm.frame_info.sensor_crop_region[3];

	prfi->csis_bns_binning.x = frame->shot->udm.frame_info.bns_binning[0];
	prfi->csis_bns_binning.y = frame->shot->udm.frame_info.bns_binning[1];
	prfi->csis_mcb_binning.x = 1000;
	prfi->csis_mcb_binning.y = 1000;

	if (taa_p->otf_input.cmd == OTF_INPUT_COMMAND_ENABLE) {
		prfi->ipp_input_bit = taa_p->otf_input.bitwidth;
		prfi->ipp_input_size.width = taa_p->otf_input.width;
		prfi->ipp_input_size.height = taa_p->otf_input.height;
		prfi->bayer_pattern = taa_p->otf_input.bayer_pattern;
	} else {
		prfi->ipp_input_bit = taa_p->dma_input.msb + 1;
		if (stripe_input->total_count)
			prfi->ipp_input_size.width = stripe_input->stripe_roi_start_pos_x[stripe_input->index + 1]
				- stripe_input->stripe_roi_start_pos_x[stripe_input->index]
				+ stripe_input->left_margin + stripe_input->right_margin;
		else
			prfi->ipp_input_size.width = taa_p->dma_input.width;
		prfi->ipp_input_size.height = taa_p->dma_input.height;
		prfi->bayer_pattern = taa_p->dma_input.bayer_pattern;
	}

	if (taa_p->otf_input.cmd == OTF_INPUT_COMMAND_ENABLE) {
		in_crop.x = taa_p->otf_input.bayer_crop_offset_x;
		in_crop.y = taa_p->otf_input.bayer_crop_offset_y;
		in_crop.w = taa_p->otf_input.bayer_crop_width;
		in_crop.h = taa_p->otf_input.bayer_crop_height;
	} else {
		in_crop.x = taa_p->dma_input.bayer_crop_offset_x;
		in_crop.y = taa_p->dma_input.bayer_crop_offset_y;
		if (stripe_input->total_count)
			in_crop.w = prfi->ipp_input_size.width;
		else
			in_crop.w = taa_p->dma_input.bayer_crop_width;
		in_crop.h = taa_p->dma_input.bayer_crop_height;
	}

	prfi->ipp_bcrop0.offset.x = in_crop.x;
	prfi->ipp_bcrop0.offset.y = in_crop.y;
	prfi->ipp_bcrop0.size.width = in_crop.w;
	prfi->ipp_bcrop0.size.height = in_crop.h;

	if (taa_p->strp_output.cmd == DMA_OUTPUT_COMMAND_ENABLE) {
		prfi->ipp_bds_output_size.width = taa_p->strp_output.width;
		prfi->ipp_bds_output_size.height = taa_p->strp_output.height;
	} else {
		prfi->ipp_bds_output_size.width = in_crop.w;
		prfi->ipp_bds_output_size.height = in_crop.h;
	}

	if (stripe_input->total_count)
		prfi->ipp_bds_output_size.width = prfi->ipp_input_size.width;

	prfi->batch_num = frame->num_buffers;
	prfi->ipp_out_drcclct_buffer = taa_p->drc_strp_output.cmd ?
		taa_p->drc_strp_output.cmd : taa_p->drc_zsl_output.cmd;

	sensor_itf = hw->sensor_itf[instance];
	if (sensor_itf)
		sensor_itf->cis_ext2_itf_ops.get_sensor_applied_seamless_mode(
			sensor_itf, &prfi->applied_seamless_mode, frame->fcount);

	sensor = hw_ip->group[instance]->device->sensor;

	prfi->applied_nfi_sensor_mode = sensor->nfi_toggle;

	prfi->magic = PABLO_CRTA_MAGIC_NUMBER;

	memcpy(&hw->prfi[instance], prfi, sizeof(struct pablo_rta_frame_info));

	msdbg_hw(2, "[F%d]\n", instance, hw_ip, frame->fcount);
}

static void is_hw_ipp_query(struct is_hw_ip *ip, u32 instance, u32 type, void *in, void *out)
{
	switch (type) {
	case PABLO_QUERY_GET_PCFI:
		ipp_hw_g_pcfi(ip, instance, (struct is_frame *)in, (struct pablo_rta_frame_info *)out);
		break;
	case PABLO_QUERY_GET_CDAF_DATA:
		ipp_hw_g_stat_data(ip->regs[REG_SETA], IPP_STAT_CDAF, out);
		break;
	default:
		break;
	}
}
static size_t is_hw_ipp_dump_params(struct is_hw_ip *hw_ip, u32 instance, char *buf, size_t *rem)
{
	struct is_hw_ipp *hw = (struct is_hw_ipp *)hw_ip->priv_info;
	struct taa_param_set *param;
	size_t buf_size = *rem;
	char *p = buf;

	param = &hw->param_set[instance];

	p = pablo_json_nstr(p, "hw name", hw_ip->name, strlen(hw_ip->name), rem);
	p = pablo_json_uint(p, "hw id", hw_ip->id, rem);

	p = dump_param_sensor_config(p, "sensor_config", &param->sensor_config, rem);
	p = dump_param_otf_input(p, "otf_input", &param->otf_input, rem);
	p = dump_param_otf_output(p, "otf_output", &param->otf_output, rem);
	p = dump_param_dma_input(p, "dma_input", &param->dma_input, rem);
	p = dump_param_dma_output(p, "dma_output_zsl", &param->dma_output_zsl, rem);
	p = dump_param_dma_output(p, "dma_output_strp", &param->dma_output_strp, rem);
	p = dump_param_dma_output(p, "dma_output_stat", &param->dma_output_stat, rem);
	p = dump_param_dma_output(p, "dma_output_drc_zsl", &param->dma_output_drc_zsl, rem);
	p = dump_param_dma_output(p, "dma_output_drc_strp", &param->dma_output_drc_strp, rem);

	return WRITTEN(buf_size, *rem);
}

static const struct is_hw_ip_ops is_hw_ipp_ops = {
	.open = is_hw_ipp_open,
	.init = is_hw_ipp_init,
	.deinit = is_hw_ipp_deinit,
	.close = is_hw_ipp_close,
	.enable = is_hw_ipp_enable,
	.disable = is_hw_ipp_disable,
	.shot = is_hw_ipp_shot,
	.set_param = is_hw_ipp_set_param,
	.frame_ndone = is_hw_ipp_frame_ndone,
	.change_chain = is_hw_ipp_change_chain,
	.set_regs = is_hw_ipp_set_regs,
	.sensor_start = is_hw_ipp_sensor_start,
	.dump_regs = is_hw_ipp_dump_regs,
	.set_config = is_hw_ipp_set_config,
	.notify_timeout = is_hw_ipp_notify_timeout,
	.reset = is_hw_ipp_reset,
	.suspend = is_hw_ipp_suspend,
	.query = is_hw_ipp_query,
	.dump_params = is_hw_ipp_dump_params,
};

int is_hw_3aa_probe(struct is_hw_ip *hw_ip, struct is_interface *itf,
	struct is_interface_ischain *itfc, int id, const char *name)
{
	int hw_slot;

	/* initialize device hardware */
	hw_ip->ops = &is_hw_ipp_ops;

	hw_slot = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_slot_id, id);
	if (!valid_hw_slot_id(hw_slot)) {
		serr_hw("invalid hw_slot (%d)", hw_ip, hw_slot);
		return -EINVAL;
	}

	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler = &is_hw_ipp_isr1;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].id = INTR_HWIP1;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].valid = true;

	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].handler = &is_hw_ipp_isr2;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].id = INTR_HWIP2;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].valid = true;

	return 0;
}
EXPORT_SYMBOL_GPL(is_hw_3aa_probe);

void is_hw_3aa_remove(struct is_hw_ip *hw_ip)
{
	struct is_interface_ischain *itfc = hw_ip->itfc;
	int id = hw_ip->id;
	int hw_slot = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_slot_id, id);

	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].valid = false;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].valid = false;
}
EXPORT_SYMBOL_GPL(is_hw_3aa_remove);

void is_ipp_hw_s_int1_status(struct is_hw_ip *hw_ip, enum ipp_event_type type)
{
	ipp_hw_s_int1_status(hw_ip->regs[REG_SETA], type);
}

void is_ipp_hw_s_int2_status(struct is_hw_ip *hw_ip, enum ipp_event_type type)
{
	ipp_hw_s_int2_status(hw_ip->regs[REG_SETA], type);
}

void is_ipp_hw_c_int1(struct is_hw_ip *hw_ip)
{
	ipp_hw_c_int1(hw_ip->regs[REG_SETA]);
}

void is_ipp_hw_c_int2(struct is_hw_ip *hw_ip)
{
	ipp_hw_c_int2(hw_ip->regs[REG_SETA]);
}

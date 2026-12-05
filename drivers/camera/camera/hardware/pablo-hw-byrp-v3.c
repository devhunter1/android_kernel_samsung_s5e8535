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

#include <linux/vmalloc.h>

#include "exynos-is.h"
#include "pablo-hw-byrp-v3.h"
#include "is-err.h"
#include "pablo-icpu-adapter.h"
#include "pablo-crta-bufmgr.h"
#include "pablo-hw-common-ctrl.h"
#include "pablo-debug.h"
#include "pablo-hw-debug.h"
#include "pablo-json.h"
#include "is-hw-param-debug.h"
#include "is-devicemgr.h"
#include "pablo-icpu-itf.h"
#include "is-hw-ip.h"

static DEFINE_MUTEX(cmn_reg_lock);

static const enum pablo_crta_buf_type dma_to_crta_buf[BYRP_WDMA_MAX] = {
	PABLO_CRTA_BUF_MAX,
	PABLO_CRTA_BUF_PRE_THUMB,
	PABLO_CRTA_BUF_CDAF_MW,
	PABLO_CRTA_BUF_RGBY_HIST,
	PABLO_CRTA_BUF_AE_THUMB,
	PABLO_CRTA_BUF_AWB_THUMB,
};

static struct is_byrp_config conf_default = {
	.thstat_pre_bypass = true,
	.thstat_awb_bypass = true,
	.thstat_ae_bypass = true,
	.rgbyhist_bypass = true,
	.cdaf_bypass = true,
	.cdaf_mw_bypass = true,
};

static inline void *get_base(struct is_hw_ip *hw_ip)
{
	return hw_ip->pmio;
}

/* BYRP HW DEBUG */
static struct dbg_parser_info byrp_dbg_parsers[BYRP_DBG_TYPE_NUM] = {
	[BYRP_DBG_DUMP_REG] = DBG_CR_DUMP_PARSER,
	[BYRP_DBG_DTP] = DBG_DTP_PARSER,
	[BYRP_DBG_DUMP_PMIO] = DBG_DUMP_PMIO_PARSER,
	[BYRP_DBG_DUMP_RTA] = DBG_RTA_DUMP_PARSER,
};

static struct pablo_hw_dbg_info *dbg_info;

static int hw_byrp_dbg_set(const char *val)
{
	return hw_dbg_set(val, dbg_info, byrp_dbg_parsers, BYRP_DBG_TYPE_NUM, "BYRP");
}

static int hw_byrp_dbg_get(char *buffer, const size_t buf_size)
{
	return hw_dbg_get(buffer, buf_size, dbg_info, byrp_dbg_parsers, BYRP_DBG_TYPE_NUM, "BYRP");
}

static int hw_byrp_dbg_usage(char *buffer, const size_t buf_size)
{
	return hw_dbg_usage(buffer, buf_size, byrp_dbg_parsers, BYRP_DBG_TYPE_NUM,
			    "byrp"); /*hw_name : Enter Small Character for Convenience*/
}

static int hw_byrp_dbg_is_enabled(int dbg_type)
{
	int ret;

	ret = hw_dbg_is_enabled(dbg_info, BYRP_DBG_TYPE_NUM, dbg_type);

	if (ret == -EINVAL) {
		warn("[BYRP] Try to Use Invalid DBG Type. DBG Type : %d.", dbg_type);
		return 0;
	}

	return ret;
}

struct pablo_hw_dbg_info *get_byrp_dbg_info(void)
{
	return dbg_info;
}
KUNIT_EXPORT_SYMBOL(get_byrp_dbg_info);

static struct pablo_debug_param debug_byrp = {
	.type = IS_DEBUG_PARAM_TYPE_STR,
	.ops.get = hw_byrp_dbg_get,
	.ops.set = hw_byrp_dbg_set,
	.ops.usage = hw_byrp_dbg_usage,
};

module_param_cb(debug_byrp, &pablo_debug_param_ops, &debug_byrp, 0644);

static void is_hw_byrp_set_delay(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_device_sensor *ids;
	struct is_hw_byrp *hw = (struct is_hw_byrp *)hw_ip->priv_info;
	struct pablo_common_ctrl *pcc = hw->pcc;
	struct is_hardware *hardware = hw_ip->hardware;
	struct pablo_common_ctrl_time_cfg time_cfg;

	ids = (hw_ip->group[instance] && hw_ip->group[instance]->device) ?
		hw_ip->group[instance]->device->sensor :
		NULL;

	if (!ids || test_bit(IS_SENSOR_AEB_SWITCHING, &ids->aeb_state) || ids->nfi_state)
		time_cfg.post_frame_gap = 0;
	else
		time_cfg.post_frame_gap = ids->time_cfg.post_frame_gap;

#if IS_ENABLED(CONFIG_CAMERA_CIS_CSIT_OBJ)
	time_cfg.vvalid = ids ? ids->time_cfg.vvalid : SHOT_TIMEOUT * 1000; /* ms -> us */
#else
	time_cfg.vvalid = ids ? ids->time_cfg.vvalid : 0;
#endif

	time_cfg.freq = hardware->dvfs_freq[IS_DVFS_CAM];

	CALL_PCC_OPS(pcc, set_delay, pcc, &time_cfg);
}

/* BYRP HW OPS */
static void fs_handler(struct is_hw_ip *hw_ip, u32 instance, u32 fcount, u32 status)
{
	struct is_hardware *hardware = hw_ip->hardware;
	struct is_hw_byrp *hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	u32 dbg_hw_lv =
		atomic_read(&hardware->streaming[hardware->sensor_position[instance]]) ? 2 : 0;
	struct is_sensor_interface *sensor_itf = hw_byrp->sensor_itf[instance];
	struct vc_buf_info_t vc_buf_info;
	int ret;

	msdbg_hw(dbg_hw_lv, "[F%d]F.S\n", instance, hw_ip, fcount);

	if (IS_ENABLED(CONFIG_SW_INTERRUPT_GROUPING) &&
	    test_bit(IS_GROUP_OTF_OUTPUT, &hw_ip->group[instance]->state))
		CALL_PCC_OPS(hw_byrp->pcc, get_int_status, hw_byrp->pcc, PCC_INT_0, true);

	atomic_add(1, &hw_ip->count.fs);
	CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, fcount, DEBUG_POINT_FRAME_START);
	CALL_HW_OPS(hw_ip, frame_start, hw_ip, instance);

	is_hw_byrp_set_delay(hw_ip, instance);

	if (!sensor_itf) {
		mswarn_hw("[F%d] sensor_interface is NULL", instance, hw_ip, fcount);
		return;
	}

	ret = sensor_itf->csi_itf_ops.get_vc_dma_buf_info(sensor_itf, VC_BUF_DATA_TYPE_SENSOR_STAT1,
							  &vc_buf_info);
}

static void fe_handler(struct is_hw_ip *hw_ip, u32 instance, u32 fcount, u32 status)
{
	struct is_hw_byrp *hw = (struct is_hw_byrp *)hw_ip->priv_info;
	struct is_hardware *hardware = hw_ip->hardware;
	u32 dbg_lv = atomic_read(&hardware->streaming[hardware->sensor_position[instance]]) ? 2 : 0;

	msdbg_hw(dbg_lv, "[F%d]F.E\n", instance, hw_ip, fcount);

	if (IS_ENABLED(CONFIG_SW_INTERRUPT_GROUPING) &&
	    test_bit(IS_GROUP_OTF_OUTPUT, &hw_ip->group[instance]->state))
		CALL_PCC_OPS(hw->pcc, get_int_status, hw->pcc, PCC_INT_0, true);

	if (hw->param_set[instance].dma_input.cmd)
		byrp_hw_s_sr(get_base(hw_ip), false, hw_ip->ch);

	atomic_add(1, &hw_ip->count.fe);

	is_hw_byrp_set_delay(hw_ip, instance);

	CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, fcount, DEBUG_POINT_FRAME_END);
	CALL_HW_OPS(hw_ip, frame_done, hw_ip, NULL, -1, IS_HW_CORE_END, IS_SHOT_SUCCESS, true);

	if (atomic_read(&hw_ip->count.fs) < atomic_read(&hw_ip->count.fe))
		mserr_hw("fs(%d), fe(%d), status(0x%x)", instance, hw_ip,
			 atomic_read(&hw_ip->count.fs), atomic_read(&hw_ip->count.fe), status);

	wake_up(&hw_ip->status.wait_queue);
}

static int pablo_hw_byrp_check_int(struct is_hw_ip *hw_ip, u32 status)
{
	struct is_hw_byrp *hw = (struct is_hw_byrp *)hw_ip->priv_info;
	u32 hw_fcount = atomic_read(&hw_ip->fcount);
	u32 instance = atomic_read(&hw_ip->instance);
	u32 fs, fe, setting_done;
	u32 int_status;

	fs = byrp_hw_is_occurred(status, INTR_FRAME_START);
	fe = byrp_hw_is_occurred(status, INTR_FRAME_END);
	setting_done = byrp_hw_is_occurred(status, INTR_SETTING_DONE);

	if (fs && fe)
		mswarn_hw("[F%d] start/end overlapped!!", instance, hw_ip, hw_fcount);

	int_status = fs | fe;

	if (IS_ENABLED(CONFIG_SW_INTERRUPT_GROUPING)) {
		if (!test_bit(IS_GROUP_OTF_OUTPUT, &hw_ip->group[instance]->state))
			CALL_HW_OPS(hw_ip, int_grouping_isr, hw_ip, instance, hw_fcount, status);

		return 0;
	}

	msdbg_hw(4, "[F%d] int_status 0x%08x fs 0x%08x fe 0x%08x setting_done 0x%08x\n", instance,
		hw_ip, hw_fcount, int_status, fs, fe, setting_done);

	while (int_status) {
		switch (hw->event_state) {
		case BYRP_FS:
			if (fe) {
				hw->event_state = BYRP_FE;
				fe_handler(hw_ip, instance, hw_fcount, status);
				int_status &= ~fe;
				fe = 0;
			} else {
				goto skip_isr_event;
			}
			break;
		case BYRP_FE:
			if (fs) {
				hw->event_state = BYRP_FS;
				fs_handler(hw_ip, instance, hw_fcount, status);
				int_status &= ~fs;
				fs = 0;
			} else {
				goto skip_isr_event;
			}
			break;
		case BYRP_INIT:
			if (fs) {
				hw->event_state = BYRP_FS;
				fs_handler(hw_ip, instance, hw_fcount, status);
				int_status &= ~fs;
				fs = 0;
			} else {
				goto skip_isr_event;
			}
			break;
		}
	}
skip_isr_event:

	return int_status;
}

static int is_hw_byrp_handle_interrupt0(u32 id, void *context)
{
	struct is_hw_ip *hw_ip;
	struct is_hw_byrp *hw_byrp;
	struct pablo_common_ctrl *pcc;
	u32 status, instance, hw_fcount;
	u32 int_status;

	hw_ip = (struct is_hw_ip *)context;
	hw_fcount = atomic_read(&hw_ip->fcount);
	instance = atomic_read(&hw_ip->instance);

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	if (!hw_byrp) {
		msinfo_hw("[F%d][INT0] Ignore ISR not in open state", instance, hw_ip, hw_fcount);
		return 0;
	}

	atomic_inc(&hw_byrp->isr_run_count);

	pcc = hw_byrp->pcc;
	hw_byrp->irq_state[BYRP_INT0] = status = CALL_PCC_OPS(pcc, get_int_status, pcc, id, true);

	msdbg_hw(2, "[F%d][INT0] status 0x%08x\n", instance, hw_ip, hw_fcount, status);

	if (!test_bit(HW_OPEN, &hw_ip->state) || !test_bit(HW_RUN, &hw_ip->state) ||
		!test_bit(HW_CONFIG, &hw_ip->state)) {
		mserr_hw("[F%d][INT0] invalid HW state 0x%lx status 0x%x", instance, hw_ip,
			 hw_fcount, hw_ip->state, status);
		atomic_dec(&hw_byrp->isr_run_count);
		wake_up(&hw_byrp->isr_wait_queue);
		return 0;
	}

	int_status = pablo_hw_byrp_check_int(hw_ip, status);
	if (int_status)
		mswarn_hw("[F%d][INT0] invalid: event_state(%ld), int_status(%x)", instance, hw_ip,
			  hw_fcount, hw_byrp->event_state, int_status);

	if (byrp_hw_is_occurred(status, INTR_SETTING_DONE)) {
		CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, hw_fcount, DEBUG_POINT_SETTING_DONE);

		if (unlikely(hw_byrp_dbg_is_enabled(BYRP_DBG_DUMP_REG))) {
			byrp_hw_dump(hw_ip->pmio, IS_REG_DUMP_CR, IS_REG_DUMP_TO_KLOG);
			CALL_PCC_OPS(pcc, dump, pcc, PCC_DUMP_FULL);
		}
	}

	if (byrp_hw_is_occurred(status, INTR_ERR0)) {
		is_debug_lock();
		mserr_hw("[F%d][INT0] HW Error!! status 0x%08x\n", instance, hw_ip, hw_fcount,
			 status);
		CALL_PCC_OPS(pcc, dump, pcc, PCC_DUMP_FULL);
		byrp_hw_dump(hw_ip->pmio, IS_REG_DUMP_DBG_STATE, IS_REG_DUMP_TO_MLOG);
		is_debug_unlock();

		if (IS_ENABLED(USE_SKIP_DUMP_LIC_OVERFLOW) &&
		    CALL_HW_OPS(hw_ip, clear_crc_status, instance, hw_ip) > 0) {
			set_bit(IS_SENSOR_ESD_RECOVERY,
				&hw_ip->group[instance]->device->sensor->state);
			mswarn_hw("skip to s2d dump", instance, hw_ip);
		} else {
			/* how to handle interrupt without seq_id in strgen mode */
			struct byrp_param_set *param_set = &hw_byrp->param_set[instance];

			if ((param_set->control.strgen == CONTROL_COMMAND_START) &&
			    byrp_hw_is_occurred(status, INTR_SEQ_ID))
				msinfo_hw("[F:%d][INT0] STRGEN interrupt status(0x%x)\n", instance,
					  hw_ip, hw_fcount, status);
			else
				is_debug_s2d(true, "BYRP HW Error");
		}
	}

	if (byrp_hw_is_occurred(status, INTR_WARN0)) {
		mswarn_hw("[F%d][INT0] HW Warning!! status 0x%08x", instance, hw_ip, hw_fcount,
			  status);
		is_debug_lock();

		if (test_bit(IS_SENSOR_WAIT_STREAMOFF,
			     &hw_ip->group[instance]->device->sensor->state)) {
			CALL_PCC_OPS(pcc, dump, pcc, PCC_DUMP_LIGHT);

		} else {
			CALL_PCC_OPS(pcc, dump, pcc, PCC_DUMP_FULL);
			byrp_hw_dump(hw_ip->pmio, IS_REG_DUMP_DBG_STATE, IS_REG_DUMP_TO_MLOG);
		}
		is_debug_unlock();

		byrp_hw_cotf_error_handle(get_base(hw_ip));
	}

	atomic_dec(&hw_byrp->isr_run_count);
	wake_up(&hw_byrp->isr_wait_queue);

	return 0;
}

static inline void __is_hw_byrp_cdaf(struct is_hw_ip *hw_ip, u32 instance)
{
	/* Skip cdaf data*/
	if (test_bit(HW_OVERFLOW_RECOVERY, &hw_ip->state))
		return;

	CALL_HW_OPS(hw_ip, notify_icpu_cdaf, hw_ip, instance);
}

static int is_hw_byrp_handle_interrupt1(u32 id, void *context)
{
	struct is_hw_ip *hw_ip;
	struct is_hw_byrp *hw_byrp;
	struct pablo_common_ctrl *pcc;
	u32 status, instance, hw_fcount;

	hw_ip = (struct is_hw_ip *)context;
	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	hw_fcount = atomic_read(&hw_ip->fcount);
	instance = atomic_read(&hw_ip->instance);

	if (!hw_byrp) {
		mserr_hw("[F%d][INT1] Ignore ISR not in open state", instance, hw_ip, hw_fcount);
		return 0;
	}

	atomic_inc(&hw_byrp->isr_run_count);

	pcc = hw_byrp->pcc;
	hw_byrp->irq_state[BYRP_INT1] = status = CALL_PCC_OPS(pcc, get_int_status, pcc, id, true);

	msdbg_hw(2, "[F%d][INT1] status 0x%08x\n", instance, hw_ip, hw_fcount, status);

	if (!test_bit(HW_OPEN, &hw_ip->state) || !test_bit(HW_RUN, &hw_ip->state) ||
		!test_bit(HW_CONFIG, &hw_ip->state)) {
		mserr_hw("[F%d][INT1] invalid HW state 0x%lx status 0x%x", instance, hw_ip,
			 hw_fcount, hw_ip->state, status);
		atomic_dec(&hw_byrp->isr_run_count);
		wake_up(&hw_byrp->isr_wait_queue);
		return 0;
	}

	if (byrp_hw_is_occurred(status, INTR_FRAME_CDAF))
		__is_hw_byrp_cdaf(hw_ip, instance);

	if (byrp_hw_is_occurred(status, INTR_ERR1)) {
		is_debug_lock();
		msinfo_hw("[F:%d][INT1] HW Error!! status 0x%08x\n", instance, hw_ip, hw_fcount,
			  status);

		CALL_PCC_OPS(pcc, dump, pcc, PCC_DUMP_FULL);
		byrp_hw_dump(hw_ip->pmio, IS_REG_DUMP_DBG_STATE, IS_REG_DUMP_TO_MLOG);

		if (byrp_hw_is_occurred(status, INTR_LIC_OVF))
			CALL_HW_OPS(hw_ip, lic_ovf_ctrl, hw_ip, instance);

		is_debug_unlock();
	}

	atomic_dec(&hw_byrp->isr_run_count);
	wake_up(&hw_byrp->isr_wait_queue);

	return 0;
}

static int is_hw_byrp_reset(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_byrp *hw_byrp;
	struct pablo_common_ctrl *pcc;

	msinfo_hw("reset\n", instance, hw_ip);

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	pcc = hw_byrp->pcc;

	return CALL_PCC_OPS(pcc, reset, pcc);
}

static int is_hw_byrp_wait_idle(struct is_hw_ip *hw_ip, u32 instance)
{
	return byrp_hw_wait_idle(get_base(hw_ip));
}

static int is_hw_byrp_prepare(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_byrp *hw_byrp;
	struct pablo_common_ctrl *pcc;
	struct is_core *core = is_get_is_core();

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	pcc = hw_byrp->pcc;

	byrp_hw_g_int_en(hw_byrp->pcc_cfg.int_en);

	if (IS_ENABLED(CONFIG_SW_INTERRUPT_GROUPING) &&
	    test_bit(IS_GROUP_OTF_OUTPUT, &hw_ip->group[instance]->state))
		hw_byrp->pcc_cfg.int_en[PCC_INT_0] &=
			~(BIT_MASK(PABLO_INT0_FRAME_START) | BIT_MASK(PABLO_INT0_FRAME_END));

	if (CALL_PCC_OPS(pcc, enable, pcc, &hw_byrp->pcc_cfg)) {
		mserr_hw("failed to PCC enable", instance, hw_ip);
		return -EINVAL;
	}

	byrp_hw_s_output_select(hw_ip->pmio, core->vendor.bayer_nr_scenario);

	byrp_hw_s_init(get_base(hw_ip), hw_ip->ch);

	return 0;
}

static inline int __is_hw_byrp_init_pcc(struct is_hw_ip *hw_ip)
{
	struct is_hw_byrp *hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	struct is_mem *mem;
	enum pablo_common_ctrl_mode pcc_mode;

	if (!test_bit(HW_OTF, &hw_ip->state))
		pcc_mode = PCC_M2M;
	else
		pcc_mode = PCC_OTF;
	hw_byrp->pcc_cfg.fs_mode = PCC_VVALID_RISE;

	hw_byrp->pcc = pablo_common_ctrl_hw_get_pcc(&hw_ip->pmio_config);
	mem = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_iommu_mem, GROUP_ID_BYRP, true);

	return CALL_PCC_HW_OPS(
		hw_byrp->pcc, init, hw_byrp->pcc, hw_ip->pmio, hw_ip->name, pcc_mode, mem);
}

static int _pablo_hw_byrp_cloader_init(struct is_hw_ip *hw_ip, u32 instance)
{
	int ret;
	struct is_hw_byrp *hw;
	struct is_mem *mem;
	struct pablo_internal_subdev *pis;
	enum base_reg_index reg_id;
	resource_size_t reg_size;
	u32 reg_num, header_size;

	hw = (struct is_hw_byrp *)hw_ip->priv_info;
	mem = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_iommu_mem, GROUP_ID_BYRP, true);
	pis = &hw->subdev_cloader;

	ret = pablo_internal_subdev_probe(pis, instance, mem, "CLOADER");
	if (ret) {
		mserr_hw("failed to probe internal sub-device for %s: %d", instance, hw_ip,
			pis->name, ret);
		return ret;
	}

	reg_id = REG_SETA;
	reg_size = hw_ip->regs_end[reg_id] - hw_ip->regs_start[reg_id] + 1;
	reg_num = DIV_ROUND_UP(reg_size, 4); /* 4 Bytes per 1 CR. */
	hw->header_size = header_size = ALIGN(reg_num, 16); /* Header: 16 Bytes per 16 CRs. */

	pis->width = header_size + reg_size;
	pis->height = 1;
	pis->num_planes = 1;
	pis->num_batch = 1;
	pis->num_buffers = 2;
	pis->bits_per_pixel = BITS_PER_BYTE;
	pis->memory_bitwidth = BITS_PER_BYTE;
	pis->size[0] = ALIGN(DIV_ROUND_UP(pis->width * pis->memory_bitwidth, BITS_PER_BYTE), 32) *
		       pis->height;
	ret = CALL_I_SUBDEV_OPS(pis, alloc, pis);
	if (ret) {
		mserr_hw("failed to alloc internal sub-device for %s: %d", instance, hw_ip,
			pis->name, ret);
		return ret;
	}

	return ret;
}

static inline int __is_hw_byrp_init_dma(struct is_hw_ip *hw_ip)
{
	int ret = 0;
	u32 i;
	struct is_hw_byrp *hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;

	hw_byrp->rdma_max_cnt = byrp_hw_g_rdma_max_cnt();
	hw_byrp->wdma_max_cnt = byrp_hw_g_wdma_max_cnt();
	hw_byrp->rdma_param_max_cnt = byrp_hw_g_rdma_cfg_max_cnt();
	hw_byrp->wdma_param_max_cnt = byrp_hw_g_wdma_cfg_max_cnt();
	hw_byrp->rdma = pablo_zalloc(sizeof(struct is_common_dma) * hw_byrp->rdma_max_cnt,
			GFP_KERNEL);
	if (!hw_byrp->rdma) {
		serr_hw("hw_ip->rdma(null)", hw_ip);
		ret = -ENOMEM;
		goto err_dma_alloc;
	}
	hw_byrp->wdma = pablo_zalloc(sizeof(struct is_common_dma) * hw_byrp->wdma_max_cnt,
			GFP_KERNEL);
	if (!hw_byrp->wdma) {
		serr_hw("hw_ip->wdma(null)", hw_ip);
		ret = -ENOMEM;
		goto err_dma_alloc;
	}

	for (i = 0; i < hw_byrp->rdma_max_cnt; i++) {
		ret = byrp_hw_rdma_create(&hw_byrp->rdma[i], get_base(hw_ip), i);
		if (ret) {
			serr_hw("byrp_hw_rdma_create error[%d]", hw_ip, i);
			ret = -ENODATA;
			goto err_dma_alloc;
		}
	}

	for (i = 0; i < hw_byrp->wdma_max_cnt; i++) {
		ret = byrp_hw_wdma_create(&hw_byrp->wdma[i], get_base(hw_ip), i);
		if (ret) {
			serr_hw("byrp_hw_wdma_create error[%d]", hw_ip, i);
			ret = -ENODATA;
			goto err_dma_alloc;
		}
	}

	return ret;

err_dma_alloc:
	pablo_free(hw_byrp->rdma);
	hw_byrp->rdma = NULL;
	pablo_free(hw_byrp->wdma);
	hw_byrp->wdma = NULL;

	return ret;
}

static int __nocfi is_hw_byrp_open(struct is_hw_ip *hw_ip, u32 instance)
{
	int ret = 0;
	struct is_hw_byrp *hw_byrp = NULL;
	u32 reg_cnt = byrp_hw_g_reg_cnt();

	if (test_bit(HW_OPEN, &hw_ip->state))
		return 0;

	hw_ip->ch = hw_ip->id - DEV_HW_BYRP0;

	frame_manager_probe(hw_ip->framemgr, "HWBYRP");
	frame_manager_open(hw_ip->framemgr, IS_MAX_HW_FRAME, false);

	hw_ip->priv_info = pablo_zalloc(sizeof(struct is_hw_byrp), GFP_KERNEL);
	if (!hw_ip->priv_info) {
		mserr_hw("hw_ip->priv_info(null)", instance, hw_ip);
		ret = -ENOMEM;
		goto err_alloc;
	}

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;

	hw_byrp->icpu_adt = pablo_get_icpu_adt();

	hw_byrp->iq_set.regs = pablo_zalloc(sizeof(struct cr_set) * reg_cnt, GFP_KERNEL);
	if (!hw_byrp->iq_set.regs) {
		mserr_hw("failed to alloc iq_set.regs", instance, hw_ip);
		ret = -ENOMEM;
		goto err_regs_alloc;
	}

	hw_byrp->cur_iq_set.regs = pablo_zalloc(sizeof(struct cr_set) * reg_cnt, GFP_KERNEL);
	if (!hw_byrp->cur_iq_set.regs) {
		mserr_hw("failed to alloc cur_iq_set.regs", instance, hw_ip);
		ret = -ENOMEM;
		goto err_cur_regs_alloc;
	}

	clear_bit(CR_SET_CONFIG, &hw_byrp->iq_set.state);
	set_bit(CR_SET_EMPTY, &hw_byrp->iq_set.state);
	spin_lock_init(&hw_byrp->iq_set.slock);

	ret = __is_hw_byrp_init_pcc(hw_ip);
	if (ret) {
		mserr_hw("failed to__is_hw_byrp_init_pcc: %d", instance, hw_ip, ret);
		goto err_pcc_init;
	}

	ret = _pablo_hw_byrp_cloader_init(hw_ip, instance);
	if (ret) {
		mserr_hw("failed _pablo_hw_byrp_cloader_init: %d", instance, hw_ip, ret);
		goto err_cloader_init;
	}

	ret = __is_hw_byrp_init_dma(hw_ip);
	if (ret) {
		mserr_hw("failed __is_hw_byrp_init_dma: %d", instance, hw_ip, ret);
		goto err_dma_alloc;
	}

	atomic_set(&hw_ip->status.Vvalid, V_BLANK);

	atomic_set(&hw_byrp->isr_run_count, 0);
	init_waitqueue_head(&hw_byrp->isr_wait_queue);

	set_bit(HW_OPEN, &hw_ip->state);

	msdbg_hw(2, "open: framemgr[%s]", instance, hw_ip, hw_ip->framemgr->name);

	return 0;

err_dma_alloc:
	CALL_I_SUBDEV_OPS(&hw_byrp->subdev_cloader, free, &hw_byrp->subdev_cloader);

err_cloader_init:
	CALL_PCC_HW_OPS(hw_byrp->pcc, deinit, hw_byrp->pcc);

err_pcc_init:
	pablo_free(hw_byrp->cur_iq_set.regs);
	hw_byrp->cur_iq_set.regs = NULL;

err_cur_regs_alloc:
	pablo_free(hw_byrp->iq_set.regs);
	hw_byrp->iq_set.regs = NULL;

err_regs_alloc:
	pablo_free(hw_ip->priv_info);
	hw_ip->priv_info = NULL;

err_alloc:
	frame_manager_close(hw_ip->framemgr);
	return ret;
}

static int is_hw_byrp_init(struct is_hw_ip *hw_ip, u32 instance, bool flag, u32 f_type)
{
	int ret = 0;
	struct is_hw_byrp *hw_byrp = NULL;

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;

	hw_byrp->param_set[instance].reprocessing = flag;

	if (IS_RUNNING_TUNING_SYSTEM())
		pablo_obte_init_3aa(instance, flag);

	if (hw_ip->group[instance] && hw_ip->group[instance]->device)
		hw_byrp->sensor_itf[instance] =
			is_sensor_get_sensor_interface(hw_ip->group[instance]->device->sensor);
	else
		hw_byrp->sensor_itf[instance] = NULL;

	set_bit(HW_INIT, &hw_ip->state);

	return ret;
}

static int is_hw_byrp_deinit(struct is_hw_ip *hw_ip, u32 instance)
{
	if (IS_RUNNING_TUNING_SYSTEM())
		pablo_obte_deinit_3aa(instance);

	return 0;
}

static int is_hw_byrp_close(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_byrp *hw_byrp;
	struct is_hardware *hardware;
	int i, max_num;
	int ret = 0;
	struct is_hw_ip *hw_ip_phys;

	if (!test_bit(HW_OPEN, &hw_ip->state))
		return 0;

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;

	hardware = hw_ip->hardware;
	if (!hardware) {
		mserr_hw("hardware is null", instance, hw_ip);
		return -EINVAL;
	}

	max_num = hw_ip->ip_num;

	mutex_lock(&cmn_reg_lock);
	for (i = 0; i < max_num; i++) {
		hw_ip_phys = CALL_HW_CHAIN_INFO_OPS(hardware, get_hw_ip, DEV_HW_BYRP + i);

		if (hw_ip_phys && test_bit(HW_RUN, &hw_ip_phys->state))
			break;
	}

	if (i == max_num) {
		for (i = max_num - 1; i >= 0; i--) {
			hw_ip_phys = CALL_HW_CHAIN_INFO_OPS(hardware, get_hw_ip, DEV_HW_BYRP + i);
			if (hw_ip_phys->pmio)
				byrp_hw_s_reset(hw_ip_phys->pmio, hw_ip_phys->ch);
		}
	}

	mutex_unlock(&cmn_reg_lock);

	CALL_PCC_HW_OPS(hw_byrp->pcc, deinit, hw_byrp->pcc);

	CALL_I_SUBDEV_OPS(&hw_byrp->subdev_cloader, free, &hw_byrp->subdev_cloader);

	pablo_free(hw_byrp->rdma);
	hw_byrp->rdma = NULL;
	pablo_free(hw_byrp->wdma);
	hw_byrp->wdma = NULL;

	pablo_free(hw_byrp->iq_set.regs);
	hw_byrp->iq_set.regs = NULL;
	pablo_free(hw_byrp->cur_iq_set.regs);
	hw_byrp->cur_iq_set.regs = NULL;

	pablo_free(hw_ip->priv_info);
	hw_ip->priv_info = NULL;

	frame_manager_close(hw_ip->framemgr);
	clear_bit(HW_OPEN, &hw_ip->state);

	return ret;
}

static int is_hw_byrp_enable(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map)
{
	struct pablo_mmio *pmio;
	struct is_hw_byrp *hw_byrp;
	struct exynos_platform_is *pdata;
	u32 i, j, max_num, dma_id;
	bool all_ip_idle = true;

	if (!test_bit_variables(hw_ip->id, &hw_map))
		return 0;

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	if (test_bit(HW_RUN, &hw_ip->state))
		return 0;

	msdbg_hw(2, "enable: start\n", instance, hw_ip);

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	pmio = hw_ip->pmio;
	hw_byrp->event_state = BYRP_INIT;
	pdata = dev_get_platdata(is_get_is_dev());
	max_num = pdata->num_of_ip.byrp;

	mutex_lock(&cmn_reg_lock);
	for (i = 0; i < max_num; i++) {
		struct is_hw_ip *hw_ip_phys =
			CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_ip, DEV_HW_BYRP0 + i);

		if (hw_ip_phys && test_bit(HW_RUN, &hw_ip_phys->state)) {
			all_ip_idle = false;
			break;
		}
	}

	if (all_ip_idle) {
		for (j = 0; j < max_num; j++) {
			struct is_hw_ip *hw_ip_phys = CALL_HW_CHAIN_INFO_OPS(
				hw_ip->hardware, get_hw_ip, DEV_HW_BYRP0 + j);
			if (!hw_ip_phys->pmio)
				continue;
			byrp_hw_s_qspc_detour(hw_ip_phys->pmio, false);
			if (unlikely(hw_byrp_dbg_is_enabled(BYRP_DBG_DTP)))
				byrp_hw_s_dtp_detour(hw_ip_phys->pmio, false);
		}
		for (dma_id = 0; dma_id < hw_byrp->wdma_max_cnt; dma_id++)
			byrp_dma_dbg_enable(hw_ip->locomotive->pmio, &hw_byrp->wdma[dma_id]);
	}

	if (IS_ENABLED(CONFIG_LB_CTRL_IN_MASTER) && all_ip_idle)
		byrp_hw_s_init_common(get_base(hw_ip->locomotive), hw_ip->ch);
	else
		byrp_hw_s_init_common(pmio, hw_ip->ch);

	mutex_unlock(&cmn_reg_lock);

	if (hw_ip->pmio_config.reg_defaults_raw) {
		pmio_cache_set_only(pmio, false);
		pmio_cache_set_bypass(pmio, true);

		if (pmio_raw_read_readable(hw_ip->pmio, 0,
					   (void *)hw_ip->pmio_config.reg_defaults_raw,
					   hw_ip->pmio_config.num_reg_defaults_raw << 2))
			return -EINVAL;
	}

	hw_ip->pmio_config.cache_type = PMIO_CACHE_FLAT;
	if (pmio_reinit_cache(pmio, &hw_ip->pmio_config)) {
		pmio_cache_set_bypass(pmio, true);
		err("failed to reinit PMIO cache, set bypass");
		return -EINVAL;
	}

	pmio_cache_set_only(pmio, true);

	set_bit(HW_RUN, &hw_ip->state);
	msdbg_hw(2, "enable: done\n", instance, hw_ip);

	return 0;
}

static void is_hw_byrp_wait_isr_clear(struct is_hw_byrp *hw_byrp, u32 int_id)
{
	u32 try_cnt;
	u32 status;
	struct pablo_common_ctrl *pcc;

	pcc = hw_byrp->pcc;

	try_cnt = 0;
	while (hw_byrp->pcc_cfg.int_en[int_id] &
		(status = CALL_PCC_OPS(pcc, get_int_status, pcc, int_id, true))) {
		mdelay(1);

		if (++try_cnt >= 1000) {
			err_hw("[BYRP] Failed to wait int%d clear. 0x%x", int_id, status);
			break;
		}

		dbg_hw(2, "[BYRP]%s: try_cnt %d, status 0x%x\n", __func__, try_cnt, status);
	}
}

static void is_hw_byrp_wait_isr_done(struct is_hw_ip *hw_ip)
{
	long timetowait;
	struct is_hw_byrp *hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;

	is_hw_byrp_wait_isr_clear(hw_byrp, PCC_INT_0);
	is_hw_byrp_wait_isr_clear(hw_byrp, PCC_INT_1);

	timetowait = wait_event_timeout(
		hw_byrp->isr_wait_queue, !atomic_read(&hw_byrp->isr_run_count), IS_HW_STOP_TIMEOUT);
	if (!timetowait)
		mserr_hw("wait isr done timeout (%ld)", atomic_read(&hw_ip->instance), hw_ip,
			timetowait);
}

static int is_hw_byrp_stop(struct is_hw_ip *hw_ip, u32 instance)
{
	int ret = 0;
	long timetowait;

	timetowait = wait_event_timeout(
		hw_ip->status.wait_queue, !atomic_read(&hw_ip->status.Vvalid), IS_HW_STOP_TIMEOUT);

	if (!timetowait) {
		mserr_hw("wait FRAME_END timeout (%ld)", instance, hw_ip, timetowait);
		ret = -ETIME;
	}

	is_hw_byrp_wait_isr_done(hw_ip);

	return ret;
}

static void is_hw_byrp_cleanup_stat_buf(struct is_hw_ip *hw_ip, u32 instance)
{
	struct pablo_crta_bufmgr *bufmgr;
	u32 buf_id;

	for (buf_id = PABLO_CRTA_BUF_BASE; buf_id < PABLO_CRTA_BUF_CDAF_MW; buf_id++) {
		bufmgr = pablo_get_crta_bufmgr(buf_id, instance, hw_ip->ch);
		CALL_CRTA_BUFMGR_OPS(bufmgr, flush_buf, 0);
	}
}

static void is_hw_byrp_clear(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_byrp *hw = (struct is_hw_byrp *)hw_ip->priv_info;

	is_hw_byrp_cleanup_stat_buf(hw_ip, instance);
	frame_manager_flush(GET_SUBDEV_I_FRAMEMGR(&hw->subdev_cloader));
	clear_bit(HW_CONFIG, &hw_ip->state);
	hw->event_state = BYRP_INIT;
}

static int is_hw_byrp_disable(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map)
{
	int ret = 0;
	struct is_hw_byrp *hw_byrp;
	struct pablo_mmio *pmio;
	struct pablo_common_ctrl *pcc;
	u32 hw_ip_instance;

	if (!test_bit_variables(hw_ip->id, &hw_map))
		return 0;

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	msinfo_hw(
		"byrp_disable: Vvalid(%d)\n", instance, hw_ip, atomic_read(&hw_ip->status.Vvalid));

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	pcc = hw_byrp->pcc;
	pmio = hw_ip->pmio;
	hw_ip_instance = atomic_read(&hw_ip->instance);

	if (hw_ip->run_rsc_state) {
		if (hw_byrp->param_set[instance].reprocessing == false) {
			if ((hw_ip_instance == instance) && (test_bit(HW_CONFIG, &hw_ip->state))) {
				goto out;
			} else if (test_bit(hw_ip_instance, &hw_ip->run_rsc_state) &&
				   hw_byrp->param_set[hw_ip_instance].reprocessing == false) {
				mswarn_hw("Occupied by S%d", instance, hw_ip,
					atomic_read(&hw_ip->instance));
				return -EWOULDBLOCK;
			}
		}
		return ret;
	}

	clear_bit(HW_RUN, &hw_ip->state);
out:
	is_hw_byrp_stop(hw_ip, instance);

	is_hw_byrp_clear(hw_ip, instance);

	/* Disable PMIO Cache */
	pmio_cache_set_only(pmio, false);
	pmio_cache_set_bypass(pmio, true);

	CALL_PCC_OPS(pcc, disable, pcc);

	return ret;
}

static int is_hw_byrp_set_config(
	struct is_hw_ip *hw_ip, u32 chain_id, u32 instance, u32 fcount, void *config)
{
	struct is_hw_byrp *hw_byrp;
	struct is_byrp_config *conf = (struct is_byrp_config *)config;

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;

	if (hw_byrp->config[instance].sensor_center_x != conf->sensor_center_x ||
	    hw_byrp->config[instance].sensor_center_y != conf->sensor_center_y)
		msinfo_hw("[F:%d] BYRP sensor_center(%d x %d)\n", instance, hw_ip, fcount,
			conf->sensor_center_x, conf->sensor_center_y);

	if (hw_byrp->config[instance].thstat_pre_bypass != conf->thstat_pre_bypass ||
	    hw_byrp->config[instance].thstat_pre_grid_w != conf->thstat_pre_grid_w ||
	    hw_byrp->config[instance].thstat_pre_grid_h != conf->thstat_pre_grid_h)
		msinfo_hw("[F:%d] BYRP thstatpre bypass(%d), grid(%d x %d)\n", instance, hw_ip,
			fcount, conf->thstat_pre_bypass, conf->thstat_pre_grid_w,
			conf->thstat_pre_grid_h);

	if (hw_byrp->config[instance].thstat_awb_bypass != conf->thstat_awb_bypass ||
	    hw_byrp->config[instance].thstat_awb_grid_w != conf->thstat_awb_grid_w ||
	    hw_byrp->config[instance].thstat_awb_grid_h != conf->thstat_awb_grid_h)
		msinfo_hw("[F:%d] BYRP thstatawb bypass(%d), grid(%d x %d)\n", instance, hw_ip,
			fcount, conf->thstat_awb_bypass, conf->thstat_awb_grid_w,
			conf->thstat_awb_grid_h);

	if (hw_byrp->config[instance].thstat_ae_bypass != conf->thstat_ae_bypass ||
	    hw_byrp->config[instance].thstat_ae_grid_w != conf->thstat_ae_grid_w ||
	    hw_byrp->config[instance].thstat_ae_grid_h != conf->thstat_ae_grid_h)
		msinfo_hw("[F:%d] BYRP thstatae bypass(%d), grid(%d x %d)\n", instance, hw_ip,
			fcount, conf->thstat_ae_bypass, conf->thstat_ae_grid_w,
			conf->thstat_ae_grid_h);

	if (hw_byrp->config[instance].rgbyhist_bypass != conf->rgbyhist_bypass ||
	    hw_byrp->config[instance].rgbyhist_bin_num != conf->rgbyhist_bin_num ||
	    hw_byrp->config[instance].rgbyhist_hist_num != conf->rgbyhist_hist_num)
		msinfo_hw("[F:%d] BYRP rgbyhist bypass(%d), bin(%d), hist(%d)\n", instance, hw_ip,
			fcount, conf->rgbyhist_bypass, conf->rgbyhist_bin_num,
			conf->rgbyhist_hist_num);

	if (hw_byrp->config[instance].cdaf_bypass != conf->cdaf_bypass)
		msinfo_hw("[F:%d] BYRP cdaf bypass(%d)\n", instance, hw_ip, fcount,
			conf->cdaf_bypass);

	if (hw_byrp->config[instance].cdaf_mw_bypass != conf->cdaf_mw_bypass ||
	    hw_byrp->config[instance].cdaf_mw_x != conf->cdaf_mw_x ||
	    hw_byrp->config[instance].cdaf_mw_y != conf->cdaf_mw_y)
		msinfo_hw("[F:%d] BYRP cdafmw bypass(%d), grid(%d x %d)\n", instance, hw_ip, fcount,
			conf->cdaf_mw_bypass, conf->cdaf_mw_x, conf->cdaf_mw_y);

	if (hw_byrp->config[instance].bayer_pattern != conf->bayer_pattern)
		msinfo_hw("[F:%d] BYRP bayer_pattern(%d)\n", instance, hw_ip, fcount,
			conf->bayer_pattern);

	hw_byrp->config[instance] = *conf;

	return 0;
}

static int __is_hw_byrp_bypass(struct is_hw_ip *hw_ip)
{
	byrp_hw_s_block_bypass(get_base(hw_ip));

	return 0;
}

static int __is_hw_byrp_update_block_reg(
	struct is_hw_ip *hw_ip, struct byrp_param_set *param_set, u32 instance)
{
	u32 bit_in, bit_out;
	int ret = 0;

	msdbg_hw(4, "%s\n", instance, hw_ip, __func__);

	if (param_set->dma_input.cmd)
		bit_in = param_set->dma_input.msb + 1;
	else
		bit_in = param_set->otf_input.bitwidth;
	bit_out = 14;
	byrp_hw_s_bitmask(get_base(hw_ip), bit_in, bit_out);

	ret = __is_hw_byrp_bypass(hw_ip);

	return ret;
}

static void __is_hw_byrp_update_param(struct is_hw_ip *hw_ip, u32 instance, struct is_frame *frame,
	struct byrp_param_set *param_set)
{
	param_set->instance_id = instance;
	param_set->mono_mode = param_set->sensor_config.mono_mode;

	if (frame->type == SHOT_TYPE_INTERNAL) {
		hw_ip->internal_fcount[instance] = frame->fcount;

		if (!IS_EMPTY_PMAP(frame->pmap))
			byrp_hw_s_external_shot(frame->parameter, frame->pmap, param_set);

		byrp_hw_s_internal_shot(param_set);
	} else {
		byrp_hw_s_external_shot(frame->parameter, frame->pmap, param_set);
		param_set->dng_in = (frame->shot->ctl.aa.vendor_aiNightTrigger) ? true : false;
	}
}

static void __is_hw_byrp_s_stat_param(
	struct is_hw_ip *hw_ip, u32 instance, struct byrp_param_set *p_set)
{
	int ret;
	struct pablo_crta_buf_info buf_info = {
		0,
	};
	struct pablo_crta_bufmgr *bufmgr;
	u32 dma_id;

	for (dma_id = 0; dma_id < BYRP_WDMA_MAX; dma_id++) {
		bufmgr = pablo_get_crta_bufmgr(dma_to_crta_buf[dma_id], instance, hw_ip->ch);

		if (!bufmgr)
			continue;

		buf_info.dva_cstat = 0;
		ret = CALL_CRTA_BUFMGR_OPS(bufmgr, get_free_buf, p_set->fcount, true, &buf_info);

		if (ret || !buf_info.dva_cstat) {
			msdbg_hw(2, "Not enough frame(%d)", instance, hw_ip, dma_id);
			continue;
		}

		if (!byrp_hw_s_stat_cfg(dma_id, buf_info.dva_cstat, p_set))
			CALL_CRTA_BUFMGR_OPS(bufmgr, put_buf, &buf_info);
	}
}

static int __is_hw_byrp_s_iq_regs(struct is_hw_ip *hw_ip, u32 instance, struct c_loader_buffer *clb)
{
	struct is_hw_byrp *hw_byrp = hw_ip->priv_info;
	struct is_hw_byrp_iq *iq_set = NULL;
	struct cr_set *regs;
	unsigned long flag;
	u32 regs_size, i;
	bool configured = false;

	iq_set = &hw_byrp->iq_set;

	spin_lock_irqsave(&iq_set->slock, flag);

	if (test_and_clear_bit(CR_SET_CONFIG, &iq_set->state)) {
		regs = iq_set->regs;
		regs_size = iq_set->size;

		if (unlikely(hw_byrp_dbg_is_enabled(BYRP_DBG_DUMP_RTA))) {
			msinfo_hw("RTA CR DUMP\n", instance, hw_ip);
			for (i = 0; i < regs_size; i++)
				msinfo_hw("reg:[0x%04X], value:[0x%08X]\n", instance, hw_ip,
					regs[i].reg_addr, regs[i].reg_data);
		}

		if (clb) {
			pmio_cache_fsync_ext(hw_ip->pmio, clb, regs, regs_size);
			if (clb->num_of_pairs > 0)
				clb->num_of_headers++;
		} else {
			for (i = 0; i < regs_size; i++)
				PMIO_SET_R(hw_ip->pmio, regs[i].reg_addr, regs[i].reg_data);
		}

		memcpy(hw_byrp->cur_iq_set.regs, regs, sizeof(struct cr_set) * regs_size);
		hw_byrp->cur_iq_set.size = regs_size;

		set_bit(CR_SET_EMPTY, &iq_set->state);
		configured = true;
	}

	spin_unlock_irqrestore(&iq_set->slock, flag);

	if (!configured) {
		mswarn_hw("[F%d]iq_set is NOT configured. iq_set (%d/0x%lx) cur_iq_set %d",
			instance, hw_ip, atomic_read(&hw_ip->fcount), iq_set->fcount, iq_set->state,
			hw_byrp->cur_iq_set.fcount);
		return -EINVAL;
	}

	return 0;
}

static void is_hw_byrp_s_grid(struct is_hw_ip *hw_ip, struct byrp_param_set *param_set,
	u32 instance, const struct is_frame *frame)
{
	struct is_hw_byrp *hw_byrp;
	struct pablo_mmio *base;
	struct byrp_grid_cfg grid_cfg;
	struct is_byrp_config *cfg;
	u32 total_binn_x, total_binn_y;
	u32 bns_binn_x, bns_binn_y;
	u32 sen_binn_x, sen_binn_y;
	u32 start_pos_x, start_pos_y;
	u32 sensor_crop_x, sensor_crop_y, sensor_center_x, sensor_center_y;
	u32 sen_cal_w = param_set->sensor_config.calibrated_width;
	u32 sen_cal_h = param_set->sensor_config.calibrated_height;
	u32 byrp_w, byrp_h;

	if (frame->type == SHOT_TYPE_INTERNAL)
		return;

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	base = get_base(hw_ip);
	cfg = &hw_byrp->config[instance];

	/* GRID configuration for CGRAS */
	sensor_center_x = cfg->sensor_center_x;
	sensor_center_y = cfg->sensor_center_y;
	if (sensor_center_x == 0 || sensor_center_y == 0) {
		sensor_center_x = (sen_cal_w >> 1);
		sensor_center_y = (sen_cal_h >> 1);
		msdbg_hw(2, "%s: cal_center(0,0) from DDK. Fix to (%d,%d)", instance, hw_ip,
			 __func__, sensor_center_x, sensor_center_y);
	}

	/* Total_binning = sensor_binning * csis_bns_binning */
	bns_binn_x = frame->shot->udm.frame_info.bns_binning[0];
	bns_binn_y = frame->shot->udm.frame_info.bns_binning[1];
	sen_binn_x = frame->shot->udm.frame_info.sensor_binning[0];
	sen_binn_y = frame->shot->udm.frame_info.sensor_binning[1];
	param_set->sensor_config.sensor_binning_ratio_x = sen_binn_x;
	param_set->sensor_config.sensor_binning_ratio_y = sen_binn_x;
	grid_cfg.binning_x = 1024ULL * sen_binn_x / 1000 * bns_binn_x / 1000;
	grid_cfg.binning_y = 1024ULL * sen_binn_y / 1000 * bns_binn_y / 1000;

	/* Step */
	grid_cfg.step_x = cfg->lsc_step_x;
	grid_cfg.step_y = cfg->lsc_step_y;

	/* Total_crop = unbinned_sensor_crop */
	if (param_set->sensor_config.freeform_sensor_crop_enable == 1) {
		sensor_crop_x = param_set->sensor_config.freeform_sensor_crop_offset_x;
		sensor_crop_y = param_set->sensor_config.freeform_sensor_crop_offset_y;
	} else {
		sensor_crop_x = frame->shot->udm.frame_info.sensor_crop_region[0];
		sensor_crop_y = frame->shot->udm.frame_info.sensor_crop_region[1];
	}

	start_pos_x = (sensor_crop_x * sen_binn_x) / 1000;
	start_pos_y = (sensor_crop_y * sen_binn_y) / 1000;

	grid_cfg.crop_x = start_pos_x * grid_cfg.step_x;
	grid_cfg.crop_y = start_pos_y * grid_cfg.step_y;
	grid_cfg.crop_radial_x = (u16)((-1) * (sensor_center_x - start_pos_x));
	grid_cfg.crop_radial_y = (u16)((-1) * (sensor_center_y - start_pos_y));

	/* check size constraint */
	if (param_set->otf_input.cmd == OTF_INPUT_COMMAND_ENABLE) {
		byrp_w = param_set->otf_input.width;
		byrp_h = param_set->otf_input.height;
	} else {
		byrp_w = param_set->dma_input.width;
		byrp_h = param_set->dma_input.height;
	}

	total_binn_x = CALC_TOTAL_BINN(start_pos_x, sen_cal_w, byrp_w);
	if (correct_sensor_bns_binn(&sen_binn_x, &bns_binn_x, total_binn_x)) {
		grid_cfg.binning_x = 1024ULL * total_binn_x / 1000;
		if (hw_byrp->byrp_w != byrp_w)
			mswarn_hw("[F%d]sen x,w(%u,%u) byrp w(%u)", instance, hw_ip, frame->fcount,
				  start_pos_x, sen_cal_w, byrp_w);
	}
	hw_byrp->byrp_w = byrp_w;

	total_binn_y = CALC_TOTAL_BINN(start_pos_y, sen_cal_h, byrp_h);
	if (correct_sensor_bns_binn(&sen_binn_y, &bns_binn_y, total_binn_y)) {
		grid_cfg.binning_y = 1024ULL * total_binn_y / 1000;
		if (hw_byrp->byrp_h != byrp_h)
			mswarn_hw("[F%d]sen y,h(%u,%u) byrp h(%u)", instance, hw_ip, frame->fcount,
				  start_pos_y, sen_cal_h, byrp_h);
	}
	hw_byrp->byrp_h = byrp_h;

	byrp_hw_s_grid_cfg(base, &grid_cfg);

	msdbg_hw(2,
		"%s:[CGR] dbg: calibrated_size(%dx%d), cal_center(%d,%d), sensor_crop(%d,%d), start_pos(%d,%d)\n",
		instance, hw_ip, __func__, sen_cal_w, sen_cal_h, cfg->sensor_center_x,
		cfg->sensor_center_y, sensor_crop_x, sensor_crop_y, start_pos_x, start_pos_y);

	msdbg_hw(2, "%s:[CGR] sfr: binning(%dx%d), step(%dx%d), crop(%d,%d), crop_radial(%d,%d)\n",
		instance, hw_ip, __func__, grid_cfg.binning_x, grid_cfg.binning_y, grid_cfg.step_x,
		grid_cfg.step_y, grid_cfg.crop_x, grid_cfg.crop_y, grid_cfg.crop_radial_x,
		grid_cfg.crop_radial_y);
}

static void __is_hw_byrp_set_size_regs(struct is_hw_ip *hw_ip, struct byrp_param_set *param_set,
	u32 instance, const struct is_frame *frame, struct is_rectangle *chain_size)
{
	struct param_sensor_config *sensor_config = &param_set->sensor_config;
	struct is_hw_size_config size_config;
	u32 binned_sensor_width, binned_sensor_height;
	struct is_hw_byrp *hw_byrp;
	struct is_byrp_config *cfg;

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	cfg = &hw_byrp->config[instance];

	if (param_set->dma_input.cmd == DMA_INPUT_COMMAND_ENABLE) {
		chain_size->w = param_set->dma_input.width;
		chain_size->h = param_set->dma_input.height;
	} else {
		chain_size->w = param_set->otf_input.width;
		chain_size->h = param_set->otf_input.height;
	}

	size_config.sensor_calibrated_width = sensor_config->calibrated_width;
	size_config.sensor_calibrated_height = sensor_config->calibrated_height;
	size_config.sensor_binning_x = sensor_config->sensor_binning_ratio_x;
	size_config.sensor_binning_y = sensor_config->sensor_binning_ratio_y;
	binned_sensor_width =
		size_config.sensor_calibrated_width * 1000 / size_config.sensor_binning_x;
	binned_sensor_height =
		size_config.sensor_calibrated_height * 1000 / size_config.sensor_binning_y;
	if (sensor_config->freeform_sensor_crop_enable == true) {
		size_config.sensor_crop_x = (sensor_config->freeform_sensor_crop_offset_x) & (~0x1);
		size_config.sensor_crop_y = (sensor_config->freeform_sensor_crop_offset_y) & (~0x1);
	} else { /* center-aglign - use logical sensor crop offset */
		size_config.sensor_crop_x =
			((binned_sensor_width - sensor_config->width) >> 1) & (~0x1);
		size_config.sensor_crop_y =
			((binned_sensor_height - sensor_config->height) >> 1) & (~0x1);
	}
	size_config.sensor_crop_width = sensor_config->width;
	size_config.sensor_crop_height = sensor_config->height;

	byrp_hw_s_chain_size(get_base(hw_ip), chain_size->w, chain_size->h);

	byrp_hw_s_bcrop_size(get_base(hw_ip), BYRP_BCROP_BYR, 0, 0, chain_size->w, chain_size->h);
	byrp_hw_s_bcrop_size(get_base(hw_ip), BYRP_BCROP_DNG, 0, 0, chain_size->w, chain_size->h);

	if (cfg->bayer_pattern == BAYER_PATTERN_BAYER)
		byrp_hw_s_mcb_size(get_base(hw_ip), chain_size->w, chain_size->h, false);
	else
		byrp_hw_s_mcb_size(get_base(hw_ip), chain_size->w, chain_size->h, true);

	byrp_hw_s_disparity_size(get_base(hw_ip), &size_config);
	is_hw_byrp_s_grid(hw_ip, param_set, instance, frame);
}

static int __is_hw_byrp_pmio_config(struct is_hw_ip *hw_ip, u32 instance,
	enum cmdq_setting_mode setting_mode, struct c_loader_buffer *clb)
{
	if (unlikely(!clb))
		setting_mode = CTRL_MODE_APB_DIRECT;

	switch (setting_mode) {
	case CTRL_MODE_DMA_DIRECT:
		pmio_cache_fsync(hw_ip->pmio, (void *)clb, PMIO_FORMATTER_PAIR);

		if (clb->num_of_pairs > 0)
			clb->num_of_headers++;

		if (unlikely(hw_byrp_dbg_is_enabled(BYRP_DBG_DUMP_PMIO))) {
			pr_info("header dva: 0x%08llx\n", ((dma_addr_t)clb->header_dva) >> 4);
			pr_info("number of headers: %d\n", clb->num_of_headers);
			pr_info("number of pairs: %d\n", clb->num_of_pairs);

			print_hex_dump(KERN_INFO, "header  ", DUMP_PREFIX_OFFSET, 16, 4, clb->clh,
				clb->num_of_headers * 16, false);
			print_hex_dump(KERN_INFO, "payload ", DUMP_PREFIX_OFFSET, 16, 4, clb->clp,
				clb->num_of_headers * 64, false);
		}
		break;
	case CTRL_MODE_APB_DIRECT:
		pmio_cache_sync(hw_ip->pmio);
		break;
	default:
		merr_hw("unsupport setting mode (%d)", instance, setting_mode);
		return -EINVAL;
	}

	return 0;
}

static void _is_hw_byrp_s_cmd(struct is_hw_byrp *hw, struct c_loader_buffer *clb, u32 fcount,
	struct pablo_common_ctrl_cmd *cmd)
{
	cmd->set_mode = PCC_APB_DIRECT;
	cmd->fcount = fcount;
	cmd->int_grp_en = byrp_hw_g_int_grp_en();

	if (!clb)
		return;

	cmd->cl.base_addr = clb->header_dva;
	cmd->cl.header_num = clb->num_of_headers;
	cmd->set_mode = PCC_DMA_PRELOADING;
}

static int is_hw_byrp_shot(struct is_hw_ip *hw_ip, struct is_frame *frame, ulong hw_map)
{
	struct is_hw_byrp *hw_byrp = NULL;
	struct pablo_mmio *pmio;
	struct byrp_param_set *param_set = NULL;
	struct is_frame *dma_frame;
	struct param_dma_input *pdi;
	struct param_dma_output *pdo;
	struct pablo_common_ctrl *pcc;
	struct pablo_common_ctrl_frame_cfg frame_cfg = {
		0,
	};
	u32 fcount, instance;
	u32 cur_idx;
	int ret = 0, i = 0;
	struct is_rectangle chain_size;
	struct is_framemgr *framemgr;
	struct is_frame *cl_frame;
	struct c_loader_buffer clb = {
		0,
	};
	struct c_loader_buffer *p_clb = NULL;
	enum cmdq_setting_mode setting_mode;
	dma_addr_t *param_set_dva;
	dma_addr_t *dma_frame_dva;
	char *name = NULL;
	ulong debug_iq = (unsigned long)is_get_debug_param(IS_DEBUG_PARAM_IQ);
	enum pablo_common_ctrl_mode pcc_mode;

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

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	pmio = hw_ip->pmio;
	pcc = hw_byrp->pcc;
	param_set = &hw_byrp->param_set[instance];

	if (!test_bit(HW_CONFIG, &hw_ip->state)) {
		pmio_cache_set_bypass(pmio, false);
		pmio_cache_set_only(pmio, true);
		is_hw_byrp_prepare(hw_ip, instance);
	}

	if (!test_bit(HW_OTF, &hw_ip->state))
		pcc_mode = PCC_M2M;
	else
		pcc_mode = PCC_OTF;
	CALL_PCC_HW_OPS(pcc, set_mode, pcc, pcc_mode);

	fcount = frame->fcount;
	dma_frame = frame;

	/* Prepare C_Loader buffer */
	framemgr = GET_SUBDEV_I_FRAMEMGR(&hw_byrp->subdev_cloader);
	cl_frame = peek_frame(framemgr, FS_FREE);
	if (likely(cl_frame)) {
		clb.header_dva = cl_frame->dvaddr_buffer[0];
		clb.payload_dva = cl_frame->dvaddr_buffer[0] + hw_byrp->header_size;
		clb.clh = (struct c_loader_header *)cl_frame->kvaddr_buffer[0];
		clb.clp = (struct c_loader_payload *)(cl_frame->kvaddr_buffer[0] +
						      hw_byrp->header_size);

		p_clb = &clb;
		trans_frame(framemgr, cl_frame, FS_PROCESS);
	} else {
		mswarn_hw("[F%d]Failed to get cl_frame", instance, hw_ip, frame->fcount);
		frame_manager_print_queues(framemgr);
	}

	__is_hw_byrp_update_param(hw_ip, instance, frame, param_set);

	if (param_set->dma_input.cmd)
		byrp_hw_s_sr(get_base(hw_ip), true, hw_ip->ch);

	/* DMA settings */
	cur_idx = frame->cur_buf_index;
	setting_mode = CTRL_MODE_DMA_DIRECT;

	for (i = 0; i < hw_byrp->rdma_param_max_cnt; i++) {
		if (byrp_hw_g_rdma_param_ptr(i, dma_frame, param_set, &name, &dma_frame_dva, &pdi,
					     &param_set_dva))
			continue;

		CALL_HW_OPS(hw_ip, dma_cfg, name, hw_ip, frame, cur_idx, frame->num_buffers,
			&pdi->cmd, pdi->plane, param_set_dva, dma_frame_dva);
	}

	for (i = 0; i < hw_byrp->wdma_param_max_cnt; i++) {
		if (byrp_hw_g_wdma_param_ptr(i, dma_frame, param_set, &name, &dma_frame_dva, &pdo,
					     &param_set_dva))
			continue;

		CALL_HW_OPS(hw_ip, dma_cfg, name, hw_ip, frame, cur_idx, frame->num_buffers,
			&pdo->cmd, pdo->plane, param_set_dva, dma_frame_dva);
	}

	param_set->instance_id = instance;
	param_set->fcount = fcount;

	/* FRO */
	hw_ip->num_buffers = frame->num_buffers;
	frame_cfg.num_buffers = frame->num_buffers;

	msdbgs_hw(2, "[F%d] batch(%d, %d)", instance, hw_ip, frame->fcount, frame_cfg.num_buffers,
		cur_idx);

	if (is_debug_support_crta()) {
		if (likely(!test_bit(hw_ip->id, &debug_iq))) {
			CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, frame->fcount, DEBUG_POINT_RTA_REGS_E);
			ret = __is_hw_byrp_s_iq_regs(hw_ip, instance, p_clb);
			CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, frame->fcount, DEBUG_POINT_RTA_REGS_X);
			if (ret)
				mserr_hw("__is_hw_byrp_s_iq_regs is fail", instance, hw_ip);
		} else {
			msdbg_hw(1, "bypass s_iq_regs\n", instance, hw_ip);
		}
	}

	if (unlikely(!hw_byrp->cur_iq_set.size)) {
		__is_hw_byrp_update_block_reg(hw_ip, param_set, instance);
		is_hw_byrp_set_config(hw_ip, 0, instance, frame->fcount, &conf_default);
	}

	byrp_hw_s_dma_cfg(param_set, &hw_byrp->config[instance]);
	__is_hw_byrp_s_stat_param(hw_ip, instance, param_set);

	byrp_hw_s_core(get_base(hw_ip), frame->num_buffers, param_set);

	byrp_hw_s_path(get_base(hw_ip), param_set, &frame_cfg);

	__is_hw_byrp_set_size_regs(hw_ip, param_set, instance, frame, &chain_size);

	for (i = 0; i < hw_byrp->rdma_max_cnt; i++)
		byrp_hw_s_rdma_init(&hw_byrp->rdma[i], param_set, hw_ip->num_buffers);

	for (i = 0; i < hw_byrp->wdma_max_cnt; i++)
		byrp_hw_s_wdma_init(&hw_byrp->wdma[i], param_set, hw_ip->num_buffers);

	if (unlikely(hw_byrp_dbg_is_enabled(BYRP_DBG_DTP)))
		byrp_hw_s_dtp(get_base(hw_ip), true, chain_size.w, chain_size.h);

	if (param_set->control.strgen == CONTROL_COMMAND_START) {
		msdbg_hw(2, "STRGEN input\n", instance, hw_ip);
		byrp_hw_s_strgen(get_base(hw_ip));
	}

	__is_hw_byrp_pmio_config(hw_ip, instance, setting_mode, p_clb);

	/* Flush Host CPU cache */
	if (likely(cl_frame)) {
		struct is_priv_buf *pb = cl_frame->pb_output;

		CALL_BUFOP(pb, sync_for_device, pb, 0, pb->size, DMA_TO_DEVICE);
		trans_frame(framemgr, cl_frame, FS_FREE);
	}

	_is_hw_byrp_s_cmd(hw_byrp, p_clb, fcount, &frame_cfg.cmd);

	/* Skip add to q when LATE_SHOT_CALLBACK */
	if (frame->result == IS_SHOT_CONFIG_LOCK_DELAY) {
		msinfo_hw("[F:%d] Skip add_to_q [C:0x%lx]\n", instance, hw_ip, frame->fcount,
			  frame->core_flag);
		return 0;
	}

	CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, fcount, DEBUG_POINT_ADD_TO_CMDQ);

	set_bit(HW_CONFIG, &hw_ip->state);

	CALL_PCC_OPS(pcc, shot, pcc, &frame_cfg);

	return 0;
}

static int is_hw_byrp_set_param(struct is_hw_ip *hw_ip, struct is_region *region,
				IS_DECLARE_PMAP(pmap), u32 instance, ulong hw_map)
{
	struct is_hw_byrp *hw_byrp;
	struct byrp_param_set *param_set;

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	hw_ip->region[instance] = region;

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	param_set = &hw_byrp->param_set[instance];

	byrp_hw_s_external_shot(&region->parameter, pmap, param_set);

	return 0;
}

static int is_hw_byrp_frame_ndone(
	struct is_hw_ip *hw_ip, struct is_frame *frame, enum ShotErrorType done_type)
{
	int ret = 0;
	int output_id;

	output_id = IS_HW_CORE_END;
	if (test_bit(hw_ip->id, &frame->core_flag))
		ret = CALL_HW_OPS(hw_ip, frame_done, hw_ip, frame, -1, output_id, done_type, false);

	return ret;
}

static int is_hw_byrp_restore(struct is_hw_ip *hw_ip, u32 fcount)
{
	struct is_hw_byrp *hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	struct pablo_common_ctrl *pcc;

	if (!hw_byrp)
		return 0;

	pcc = hw_byrp->pcc;
	return CALL_PCC_OPS(pcc, recover, pcc, fcount);
}

static int is_hw_byrp_sensor_start(struct is_hw_ip *hw_ip, u32 instance)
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

static int is_hw_byrp_dump_regs(struct is_hw_ip *hw_ip, u32 instance, u32 fcount, struct cr_set *regs,
			 u32 regs_size, u32 mode)
{
	struct is_common_dma *dma;
	struct is_hw_byrp *hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	u32 i;

	switch (mode) {
	case IS_REG_DUMP_DBG_STATE:
		CALL_PCC_OPS(hw_byrp->pcc, dump, hw_byrp->pcc, PCC_DUMP_DBG_STATUS);
		fallthrough;
	case IS_REG_DUMP_CR:
		byrp_hw_dump(hw_ip->pmio, mode, IS_REG_DUMP_TO_MLOG);
		break;
	case IS_REG_DUMP_DMA:
		for (i = 0; i < hw_byrp->rdma_max_cnt; i++) {
			dma = &hw_byrp->rdma[i];
			CALL_DMA_OPS(dma, dma_print_info, 0);
		}

		for (i = 0; i < hw_byrp->wdma_max_cnt; i++) {
			dma = &hw_byrp->wdma[i];
			CALL_DMA_OPS(dma, dma_print_info, 0);
		}
		break;
	default:
		return -EINVAL;
	}

	return 0;
}

static int is_hw_byrp_set_regs(struct is_hw_ip *hw_ip, u32 chain_id, u32 instance, u32 fcount,
	struct cr_set *regs, u32 regs_size)
{
	struct is_hw_byrp *hw_byrp;
	struct is_hw_byrp_iq *iq_set;
	ulong flag = 0;

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	iq_set = &hw_byrp->iq_set;

	if (!test_and_clear_bit(CR_SET_EMPTY, &iq_set->state))
		return -EBUSY;

	msdbg_hw(2, "[F%d]Store IQ regs set: %p, size(%d)\n", instance, hw_ip, fcount, regs,
		regs_size);

	spin_lock_irqsave(&iq_set->slock, flag);

	iq_set->size = regs_size;
	iq_set->fcount = fcount;
	memcpy((void *)iq_set->regs, (void *)regs, (sizeof(struct cr_set) * regs_size));

	set_bit(CR_SET_CONFIG, &iq_set->state);

	spin_unlock_irqrestore(&iq_set->slock, flag);

	return 0;
}

static int is_hw_byrp_change_chain(
	struct is_hw_ip *hw_ip, u32 instance, u32 next_id, struct is_hardware *hardware)
{
	int ret = 0;
	struct is_hw_byrp *hw, *next_hw;
	u32 curr_id;
	u32 next_hw_id = DEV_HW_BYRP0 + next_id;
	struct is_hw_ip *next_hw_ip;

	curr_id = hw_ip->ch;
	if (curr_id == next_id) {
		mswarn_hw("Same chain (curr:%d (state: 0x%lx), next:%d )", instance, hw_ip, curr_id,
			  hw_ip->state, next_id);
		goto p_err;
	}

	hw = (struct is_hw_byrp *)hw_ip->priv_info;
	if (!hw) {
		mserr_hw("failed to get HW BYRP", instance, hw_ip);
		return -ENODEV;
	}

	next_hw_ip = CALL_HW_CHAIN_INFO_OPS(hardware, get_hw_ip, next_hw_id);
	if (!next_hw_ip) {
		merr_hw("[ID:%d]invalid next next_hw_id", instance, next_hw_id);
		return -EINVAL;
	}

	next_hw = (struct is_hw_byrp *)next_hw_ip->priv_info;
	if (!next_hw) {
		mserr_hw("failed to get next HW CSTAT", instance, next_hw_ip);
		return -ENODEV;
	}

	if (!test_and_clear_bit(instance, &hw_ip->run_rsc_state))
		mswarn_hw("try to disable disabled instance", instance, hw_ip);

	ret = is_hw_byrp_disable(hw_ip, instance, hardware->hw_map[instance]);
	if (ret) {
		msinfo_hw("is_hw_cstat_disable is fail ret(%d)", instance, hw_ip, ret);
		if (ret != -EWOULDBLOCK)
			return -EINVAL;
	}

	/*
	 * Copy instance information.
	 * But do not clear current hw_ip,
	 * because logical(initial) HW must be referred at close time.
	 */
	next_hw->param_set[instance] = hw->param_set[instance];
	next_hw->sensor_itf[instance] = hw->sensor_itf[instance];
	memcpy(&next_hw->config[instance], &hw->config[instance], sizeof(struct is_byrp_config));

	next_hw_ip->group[instance] = hw_ip->group[instance];
	next_hw_ip->region[instance] = hw_ip->region[instance];
	next_hw_ip->stm[instance] = hw_ip->stm[instance];

	/* set & clear physical HW */
	set_bit(next_hw_id, &hardware->hw_map[instance]);
	clear_bit(hw_ip->id, &hardware->hw_map[instance]);

	if (test_and_set_bit(instance, &next_hw_ip->run_rsc_state))
		mswarn_hw("try to enable enabled instance", instance, next_hw_ip);

	ret = is_hw_byrp_enable(next_hw_ip, instance, hardware->hw_map[instance]);
	if (ret) {
		msinfo_hw("is_hw_byrp_enable is fail", instance, next_hw_ip);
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
		msinfo_hw("decrease hw_ip rsccount(%d)", instance, hw_ip,
			atomic_read(&hw_ip->rsccount));
	}

	if (!test_bit(next_hw_ip->id, &hardware->logical_hw_map[instance])) {
		atomic_inc(&next_hw_ip->rsccount);
		msinfo_hw("increase next_hw_ip rsccount(%d)", instance, next_hw_ip,
			atomic_read(&next_hw_ip->rsccount));
	}

	msinfo_hw("change_chain done (state: curr(0x%lx) next(0x%lx))", instance, hw_ip,
		hw_ip->state, next_hw_ip->state);
p_err:
	return ret;
}

static int is_hw_byrp_notify_timeout(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_hw_byrp *hw_byrp;
	struct pablo_common_ctrl *pcc;

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	if (!hw_byrp) {
		mserr_hw("failed to get HW BYRP", instance, hw_ip);
		return -ENODEV;
	}

	pcc = hw_byrp->pcc;

	CALL_PCC_OPS(pcc, dump, pcc, PCC_DUMP_LIGHT);
	byrp_hw_dump(hw_ip->pmio, IS_REG_DUMP_DBG_STATE, IS_REG_DUMP_TO_MLOG);

	return 0;
}

static inline int check_rta_size_constraint(struct pablo_rta_frame_info *prfi)
{
	int ret = 0;
	const size_t NORM = 1000;
	size_t binn_x = prfi->sensor_binning.x * prfi->csis_bns_binning.x;
	size_t binn_y = prfi->sensor_binning.y * prfi->csis_bns_binning.y;
	size_t sens_w = prfi->sensor_calibration_size.width;
	size_t sens_h = prfi->sensor_calibration_size.height;
	size_t byrp_w = prfi->byrp_input_size.width;
	size_t byrp_h = prfi->byrp_input_size.height;
	size_t changed_binn_x, changed_binn_y;

	if (byrp_w > NORM * NORM * sens_w / binn_x) {
		ret = -ERANGE;
		changed_binn_x = NORM * NORM * sens_w / byrp_w;
		prfi->sensor_binning.x = changed_binn_x / NORM;
		prfi->csis_bns_binning.x = NORM;
		prfi->sensor_crop.offset.x = 0;
		prfi->sensor_crop.size.width = byrp_w;
		warn("binn_x has been changed.(%zu -> %zu)", binn_x, changed_binn_x);
	}

	if (byrp_h > NORM * NORM * sens_h / binn_y) {
		ret = -ERANGE;
		changed_binn_y = NORM * NORM * sens_h / byrp_h;
		prfi->sensor_binning.y = changed_binn_y / NORM;
		prfi->csis_bns_binning.y = NORM;
		prfi->sensor_crop.offset.y = 0;
		prfi->sensor_crop.size.height = byrp_h;
		warn("binn_y has been changed.(%zu -> %zu)", binn_y, changed_binn_y);
	}

	return ret;
}

static void __is_hw_byrp_hw_g_pcfi(struct is_hw_ip *hw_ip, u32 instance, struct is_frame *frame,
	struct pablo_rta_frame_info *prfi)
{
	struct is_hw_byrp *hw_byrp;
	struct byrp_param *byrp_p;
	struct is_sensor_interface *sensor_itf;
	struct is_device_sensor *sensor;

	hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	byrp_p = &frame->parameter->byrp;

	prfi->sensor_calibration_size.width = frame->parameter->sensor.config.calibrated_width;
	prfi->sensor_calibration_size.height = frame->parameter->sensor.config.calibrated_height;
	prfi->sensor_binning.x = frame->parameter->sensor.config.sensor_binning_ratio_x;
	prfi->sensor_binning.y = frame->parameter->sensor.config.sensor_binning_ratio_y;
	prfi->sensor_crop.offset.x = frame->parameter->sensor.config.sensor_crop_region_x;
	prfi->sensor_crop.offset.y = frame->parameter->sensor.config.sensor_crop_region_y;
	prfi->sensor_crop.size.width = frame->parameter->sensor.config.width;
	prfi->sensor_crop.size.height = frame->parameter->sensor.config.height;

	prfi->csis_bns_binning.x = frame->parameter->sensor.config.bns_binning_ratio_x;
	prfi->csis_bns_binning.y = frame->parameter->sensor.config.bns_binning_ratio_y;
	prfi->csis_mcb_binning.x = 1000;
	prfi->csis_mcb_binning.y = 1000;
	prfi->batch_num = frame->num_buffers;

	if (byrp_p->otf_input.cmd == OTF_INPUT_COMMAND_ENABLE) {
		prfi->byrp_input_bit = byrp_p->otf_input.bitwidth;
		prfi->byrp_input_size.width = byrp_p->otf_input.width;
		prfi->byrp_input_size.height = byrp_p->otf_input.height;
		prfi->bayer_pattern = byrp_p->otf_input.bayer_pattern;
	} else {
		prfi->byrp_input_bit = byrp_p->dma_input.msb + 1;
		prfi->byrp_input_size.width = byrp_p->dma_input.width;
		prfi->byrp_input_size.height = byrp_p->dma_input.height;
		prfi->bayer_pattern = byrp_p->dma_input.bayer_pattern;
	}

	if (check_rta_size_constraint(prfi) == -ERANGE)
		mswarn_hw("[F%d]check_rta_size_constraint has been detected.", instance, hw_ip,
			  frame->fcount);

	if (byrp_p->dma_output_byr.cmd)
		prfi->byrpZslBit = byrp_p->dma_output_byr.msb + 1;

	prfi->byrp_crop_in.offset.x = 0;
	prfi->byrp_crop_in.offset.y = 0;
	prfi->byrp_crop_in.size.width = prfi->byrp_input_size.width;
	prfi->byrp_crop_in.size.height = prfi->byrp_input_size.height;

	sensor_itf = hw_byrp->sensor_itf[instance];
	if (sensor_itf)
		sensor_itf->cis_ext2_itf_ops.get_sensor_applied_seamless_mode(sensor_itf,
			&prfi->applied_seamless_mode, frame->fcount);

	sensor = hw_ip->group[instance]->device->sensor;
	prfi->applied_nfi_sensor_mode = sensor->nfi_toggle;

	prfi->magic = PABLO_CRTA_MAGIC_NUMBER;
}

static void is_hw_byrp_query(struct is_hw_ip *ip, u32 instance, u32 type, void *in, void *out)
{
	switch (type) {
	case PABLO_QUERY_GET_PCFI:
		__is_hw_byrp_hw_g_pcfi(
			ip, instance, (struct is_frame *)in, (struct pablo_rta_frame_info *)out);
		break;
	case PABLO_QUERY_GET_CDAF_DATA:
		byrp_hw_g_cdaf_data(ip->pmio, out);
		break;
	default:
		break;
	}
}

static int is_hw_byrp_cmp_fcount(struct is_hw_ip *hw_ip, u32 fcount)
{
	struct is_hw_byrp *hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	struct pablo_common_ctrl *pcc;

	if (!hw_byrp)
		return 0;

	pcc = hw_byrp->pcc;
	return CALL_PCC_OPS(pcc, cmp_fcount, pcc, fcount);
}

static size_t is_hw_byrp_dump_params(struct is_hw_ip *hw_ip, u32 instance, char *buf, size_t *rem)
{
	struct is_hw_byrp *hw_byrp = (struct is_hw_byrp *)hw_ip->priv_info;
	struct byrp_param_set *param;
	size_t buf_size = *rem;
	char *p = buf;

	param = &hw_byrp->param_set[instance];

	p = pablo_json_nstr(p, "hw name", hw_ip->name, strlen(hw_ip->name), rem);
	p = pablo_json_uint(p, "hw id", hw_ip->id, rem);

	p = dump_param_sensor_config(p, "sensor_config", &param->sensor_config, rem);
	p = dump_param_otf_input(p, "otf_input", &param->otf_input, rem);
	p = dump_param_dma_input(p, "dma_input", &param->dma_input, rem);
	p = dump_param_otf_output(p, "otf_output", &param->otf_output, rem);
	p = dump_param_dma_output(p, "dma_output_byr", &param->dma_output_byr, rem);
	p = dump_param_dma_output(p, "dma_output_pre", &param->dma_output_pre, rem);
	p = dump_param_dma_output(p, "dma_output_cdaf", &param->dma_output_cdaf, rem);
	p = dump_param_dma_output(p, "dma_output_rgby", &param->dma_output_rgby, rem);
	p = dump_param_dma_output(p, "dma_output_ae", &param->dma_output_ae, rem);
	p = dump_param_dma_output(p, "dma_output_awb", &param->dma_output_awb, rem);

	p = pablo_json_uint(p, "instance_id", param->instance_id, rem);
	p = pablo_json_uint(p, "fcount", param->fcount, rem);
	p = pablo_json_uint(p, "mono_mode", param->mono_mode, rem);
	p = pablo_json_bool(p, "reprocessing", param->reprocessing, rem);

	return WRITTEN(buf_size, *rem);
}

const struct is_hw_ip_ops is_hw_byrp_ops = {
	.open = is_hw_byrp_open,
	.init = is_hw_byrp_init,
	.deinit = is_hw_byrp_deinit,
	.close = is_hw_byrp_close,
	.enable = is_hw_byrp_enable,
	.disable = is_hw_byrp_disable,
	.shot = is_hw_byrp_shot,
	.set_param = is_hw_byrp_set_param,
	.frame_ndone = is_hw_byrp_frame_ndone,
	.restore = is_hw_byrp_restore,
	.sensor_start = is_hw_byrp_sensor_start,
	.dump_regs = is_hw_byrp_dump_regs,
	.set_regs = is_hw_byrp_set_regs,
	.set_config = is_hw_byrp_set_config,
	.change_chain = is_hw_byrp_change_chain,
	.notify_timeout = is_hw_byrp_notify_timeout,
	.reset = is_hw_byrp_reset,
	.wait_idle = is_hw_byrp_wait_idle,
	.query = is_hw_byrp_query,
	.cmp_fcount = is_hw_byrp_cmp_fcount,
	.dump_params = is_hw_byrp_dump_params,
	.fs_handler = fs_handler,
	.fe_handler = fe_handler,
};

int is_hw_byrp_probe(struct is_hw_ip *hw_ip, struct is_interface *itf,
	struct is_interface_ischain *itfc, int id, const char *name)
{
	int hw_slot;
	int ret = 0;

	hw_ip->ops = &is_hw_byrp_ops;

	hw_slot = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_slot_id, id);
	if (!valid_hw_slot_id(hw_slot)) {
		serr_hw("invalid hw_slot (%d)", hw_ip, hw_slot);
		return -EINVAL;
	}

	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler = &is_hw_byrp_handle_interrupt0;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].id = INTR_HWIP1;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].valid = true;

	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].handler = &is_hw_byrp_handle_interrupt1;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].id = INTR_HWIP2;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].valid = true;

	hw_ip->mmio_base = hw_ip->regs[REG_SETA];

	hw_dbg_info_init(&dbg_info, BYRP_DBG_TYPE_NUM);

	if (!dbg_info) {
		serr_hw("Failed to alloc dbg_info", hw_ip);
		return -ENOMEM;
	}

	hw_ip->pmio_config.name = "byrp";

	hw_ip->pmio_config.mmio_base = hw_ip->regs[REG_SETA];
	hw_ip->pmio_config.phys_base = hw_ip->regs_start[REG_SETA];

	hw_ip->pmio_config.cache_type = PMIO_CACHE_NONE;
	hw_ip->pmio_config.ignore_phys_base = true;

	ret = byrp_hw_init_pmio_config(&hw_ip->pmio_config);
	if (ret)
		return ret;

	hw_ip->pmio = pmio_init(NULL, NULL, &hw_ip->pmio_config);
	if (IS_ERR(hw_ip->pmio)) {
		err("failed to init byrp PMIO: %ld", PTR_ERR(hw_ip->pmio));
		return -ENOMEM;
	}

	return ret;
}
EXPORT_SYMBOL_GPL(is_hw_byrp_probe);

void is_hw_byrp_remove(struct is_hw_ip *hw_ip)
{
	struct is_interface_ischain *itfc = hw_ip->itfc;
	int id = hw_ip->id;
	int hw_slot = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_slot_id, id);

	hw_dbg_info_free(&dbg_info);

	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].valid = false;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].valid = false;

	pablo_free(hw_ip->pmio_config.reg_defaults_raw);
	pmio_exit(hw_ip->pmio);
}
EXPORT_SYMBOL_GPL(is_hw_byrp_remove);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
static struct pablo_kunit_hw_byrp_func pablo_kunit_hw_byrp = {
	.check_rta_size_constraint = check_rta_size_constraint,
};

struct pablo_kunit_hw_byrp_func *pablo_kunit_get_hw_byrp_test(void)
{
	return &pablo_kunit_hw_byrp;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_hw_byrp_test);
#endif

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

#include "exynos-is.h"
#include "is-hw.h"
#include "pablo-icpu-adapter.h"
#include "pablo-crta-bufmgr.h"
#include "pablo-hw-api-rgbp.h"
#include "pablo-hw-rgbp.h"
#include "pablo-hw-common-ctrl.h"
#include "pablo-debug.h"
#include "pablo-hw-debug.h"
#include "pablo-json.h"
#include "is-hw-param-debug.h"
#include "is-hw-ip.h"

#define GET_HW(hw_ip) ((struct pablo_hw_rgbp *)hw_ip->priv_info)
#define CALL_HW_RGBP_OPS(hw, op, args...) ((hw && hw->ops) ? hw->ops->op(args) : 0)

static DEFINE_MUTEX(cmn_reg_lock);

static struct is_rgbp_config default_config = {
	.luma_shading_bypass = 1,
	.drcclct_bypass = 1,
	.thstat_awb_hdr_bypass = 1,
	.rgbyhist_hdr_bypass = 1,
};

static int pablo_hw_rgbp_set_config(struct is_hw_ip *hw_ip, u32 chain_id, u32 instance,
	u32 fcount, void *conf);

/* RGBP HW DEBUG */
static struct dbg_parser_info rgbp_dbg_parsers[RGBP_DBG_TYPE_NUM] = {
	[RGBP_DBG_S_TRIGGER] = DBG_S_TRIGGER_PARSER,
	[RGBP_DBG_CR_DUMP] = DBG_CR_DUMP_PARSER,
	[RGBP_DBG_STATE_DUMP] = DBG_STATE_DUMP_PARSER,
	[RGBP_DBG_RTA_DUMP] = DBG_RTA_DUMP_PARSER,
	[RGBP_DBG_S2D] = DBG_S2D_PARSER,
	[RGBP_DBG_APB_DIRECT] = DBG_APB_DIRECT_PARSER,
	[RGBP_DBG_EN_DTP] = DBG_EN_DTP_PARSER,
};

static struct pablo_hw_dbg_info *dbg_info;

static inline void is_hw_rgbp_frame_start(struct is_hw_ip *hw_ip, u32 instance, u32 fcount,
					  u32 status);
static inline void is_hw_rgbp_frame_end(struct is_hw_ip *hw_ip, u32 instance, u32 fcount,
					u32 status);
static void is_hw_rgbp_frame_config_lock(struct is_hw_ip *hw_ip, u32 instance, u32 fcount,
					 u32 status);

static int hw_rgbp_dbg_set(const char *val)
{
	return hw_dbg_set(val, dbg_info, rgbp_dbg_parsers, RGBP_DBG_TYPE_NUM, "RGBP");
}

static int hw_rgbp_dbg_get(char *buffer, const size_t buf_size)
{
	return hw_dbg_get(buffer, buf_size, dbg_info, rgbp_dbg_parsers, RGBP_DBG_TYPE_NUM, "RGBP");
}

static int hw_rgbp_dbg_usage(char *buffer, const size_t buf_size)
{
	return hw_dbg_usage(buffer, buf_size, rgbp_dbg_parsers, RGBP_DBG_TYPE_NUM,
			    "rgbp"); /*hw_name : Enter Small Character for Convenience*/
}

static int hw_rgbp_dbg_is_enabled(int dbg_type)
{
	int ret;

	ret = hw_dbg_is_enabled(dbg_info, RGBP_DBG_TYPE_NUM, dbg_type);

	if (ret == -EINVAL) {
		warn("[RGBP] Try to Use Invalid DBG Type. DBG Type : %d.", dbg_type);
		return 0;
	}

	return ret;
}

static struct pablo_debug_param debug_rgbp = {
	.type = IS_DEBUG_PARAM_TYPE_STR,
	.ops.get = hw_rgbp_dbg_get,
	.ops.set = hw_rgbp_dbg_set,
	.ops.usage = hw_rgbp_dbg_usage,
};

module_param_cb(debug_rgbp, &pablo_debug_param_ops, &debug_rgbp, 0644);

static void _dbg_handler(struct is_hw_ip *hw_ip, u32 irq_id, u32 status)
{
	struct pablo_hw_rgbp *hw;
	struct pablo_common_ctrl *pcc;
	u32 instance, fcount;

	hw = GET_HW(hw_ip);
	pcc = hw->pcc;
	instance = atomic_read(&hw_ip->instance);
	fcount = atomic_read(&hw_ip->fcount);

	if (dbg_info->instance && dbg_info->instance != instance)
		return;

	if (dbg_info->fcount && dbg_info->fcount != fcount)
		return;

	if (dbg_info->int_msk[irq_id] && !(dbg_info->int_msk[irq_id] & status))
		return;

	info("[DBG_RGBP] %s:[I%d][F%d] INT%d 0x%08x\n", __func__,
		instance, fcount, irq_id, status);

	if (hw_rgbp_dbg_is_enabled(RGBP_DBG_CR_DUMP))
		CALL_HW_RGBP_OPS(hw, dump, hw_ip->pmio, IS_REG_DUMP_CR, IS_REG_DUMP_TO_KLOG);

	if (hw_rgbp_dbg_is_enabled(RGBP_DBG_STATE_DUMP)) {
		CALL_PCC_OPS(pcc, dump, pcc, PCC_DUMP_FULL);
		CALL_HW_RGBP_OPS(hw, dump, hw_ip->pmio, IS_REG_DUMP_DBG_STATE, IS_REG_DUMP_TO_KLOG);
	}

	if (hw_rgbp_dbg_is_enabled(RGBP_DBG_S2D))
		is_debug_s2d(true, "RGBP_DBG_S2D");
}

/* RGBP HW OPS */
static int _pablo_hw_rgbp_cloader_init(struct is_hw_ip *hw_ip, u32 instance)
{
	struct pablo_hw_rgbp *hw;
	struct is_mem *mem;
	struct pablo_internal_subdev *pis;
	int ret;
	enum base_reg_index reg_id;
	resource_size_t reg_size;
	u32 reg_num, hdr_size;

	hw = GET_HW(hw_ip);
	mem = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_iommu_mem, GROUP_ID_RGBP, true);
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
	hw->header_size = hdr_size = ALIGN(reg_num, 16); /* Header: 16 Bytes per 16 CRs. */
	pis->width = hdr_size + reg_size;
	pis->height = 1;
	pis->num_planes = 1;
	pis->num_batch = 1;
	pis->num_buffers = 2;
	pis->bits_per_pixel = BITS_PER_BYTE;
	pis->memory_bitwidth = BITS_PER_BYTE;
	pis->size[0] = ALIGN(DIV_ROUND_UP(pis->width * pis->memory_bitwidth, BITS_PER_BYTE), 32) * pis->height;
	ret = CALL_I_SUBDEV_OPS(pis, alloc, pis);
	if (ret) {
		mserr_hw("failed to alloc internal sub-device for %s: %d", instance, hw_ip,
			 pis->name, ret);
		return ret;
	}

	if (!IS_ENABLED(USE_RGBP_DRCCLCT_MANUAL_FRO))
		return ret;

	/**
	 * SW_WA: Support DRCCLCT DMA FRO
	 *
	 * RGBP v13.0 only supports single DRCCLCT DMA operation within FRO cmd set.
	 * By adding per-cmd FRO index configuration of DRCCLCT DMA,
	 * it can make do DMA FRO operation.
	 * So, allocate additional cloader buffers for each FRO cmd.
	 */
	pis = &hw->subdev_cloader_fro;
	ret = pablo_internal_subdev_probe(pis, instance, mem, "CLOADER_FRO");
	if (ret) {
		mserr_hw("failed to probe internal sub-device for %s: %d", instance, hw_ip,
			 pis->name, ret);
		return ret;
	}

	reg_size = 4; /* RGBP_R_FRO_FRAME_NUM */
	reg_num = DIV_ROUND_UP(reg_size, 4);
	hw->fro_header_size = hdr_size = ALIGN(reg_num, 16); /* Header: 16 Bytes per 16 CRs. */
	pis->width = hdr_size + reg_size;
	pis->height = 1;
	pis->num_planes = 1;
	pis->num_batch = 1;
	pis->num_buffers = IS_MAX_FRO;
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

static void _pablo_hw_rgbp_cloader_deinit(struct is_hw_ip *hw_ip)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct pablo_internal_subdev *pis;

	pis = &hw->subdev_cloader;
	if (test_bit(PABLO_SUBDEV_ALLOC, &pis->state))
		CALL_I_SUBDEV_OPS(pis, free, pis);

	pis = &hw->subdev_cloader_fro;
	if (test_bit(PABLO_SUBDEV_ALLOC, &pis->state))
		CALL_I_SUBDEV_OPS(pis, free, pis);
}

static int _pablo_hw_rgbp_pcc_init(struct is_hw_ip *hw_ip)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct is_mem *mem;
	enum pablo_common_ctrl_mode pcc_mode;

	if (!test_bit(HW_OTF, &hw_ip->state))
		pcc_mode = PCC_M2M;
	else
		pcc_mode = PCC_OTF;

	hw->pcc = pablo_common_ctrl_hw_get_pcc(&hw_ip->pmio_config);
	mem = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_iommu_mem, GROUP_ID_RGBP, true);

	return CALL_PCC_HW_OPS(hw->pcc, init, hw->pcc, hw_ip->pmio, hw_ip->name, pcc_mode, mem);
}

static int _pablo_hw_rgbp_dma_init(struct is_hw_ip *hw_ip, u32 instance)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct pablo_mmio *pmio = hw_ip->pmio;
	int ret, idx;

	rgbp_hw_g_dma_cnt(&hw->rdma_cnt, &hw->rdma_cfg_cnt, RGBP_RDMA);
	hw->rdma = pablo_zalloc(sizeof(struct is_common_dma) * hw->rdma_cnt, GFP_KERNEL);
	if (!hw->rdma) {
		mserr_hw("Failed to alloc rdma", instance, hw_ip);
		return -ENOMEM;
	}

	for (idx = 0; idx < hw->rdma_cnt; idx++) {
		ret = rgbp_hw_create_dma(&hw->rdma[idx], pmio, idx, RGBP_RDMA);
		if (ret) {
			mserr_hw("Failed to create rdma[%d]", instance, hw_ip, idx);
			goto err_create_rdma;
		}
	}

	rgbp_hw_g_dma_cnt(&hw->wdma_cnt, &hw->wdma_cfg_cnt, RGBP_WDMA);
	hw->wdma = pablo_zalloc(sizeof(struct is_common_dma) * hw->wdma_cnt, GFP_KERNEL);
	if (!hw->wdma) {
		mserr_hw("Failed to alloc wdma", instance, hw_ip);
		ret = -ENOMEM;
		goto err_create_rdma;
	}

	for (idx = 0; idx < hw->wdma_cnt; idx++) {
		ret = rgbp_hw_create_dma(&hw->wdma[idx], pmio, idx, RGBP_WDMA);
		if (ret) {
			mserr_hw("Failed to create wdma[%d]", instance, hw_ip, idx);
			goto err_create_wdma;
		}
	}

	return 0;

err_create_wdma:
	pablo_free(hw->wdma);
	hw->wdma = NULL;

err_create_rdma:
	pablo_free(hw->rdma);
	hw->rdma = NULL;

	return ret;
}

static int is_hw_rgbp_prepare(struct is_hw_ip *hw_ip, u32 instance)
{
	struct pablo_hw_rgbp *hw;
	struct pablo_mmio *pmio;
	struct pablo_common_ctrl *pcc;
	struct pablo_common_ctrl_cfg cfg = {
		0,
	};

	hw = GET_HW(hw_ip);
	pcc = hw->pcc;
	pmio = hw_ip->pmio;

	if (rgbp_hw_check_ip_busy(pmio, hw_ip->ch)) {
		mserr_hw("failed to IP prepare", instance, hw_ip);
		is_debug_s2d(true, "RGBP IP BUSY");
	}

	cfg.fs_mode = PCC_VVALID_RISE;
	CALL_HW_RGBP_OPS(hw, g_int_en, cfg.int_en);

	if (IS_ENABLED(CONFIG_SW_INTERRUPT_GROUPING) &&
	    test_bit(IS_GROUP_OTF_OUTPUT, &hw_ip->group[instance]->state))
		cfg.int_en[PCC_INT_0] &=
			~(BIT_MASK(PABLO_INT0_FRAME_START) | BIT_MASK(PABLO_INT0_FRAME_END));

	if (CALL_PCC_OPS(pcc, enable, pcc, &cfg)) {
		mserr_hw("failed to PCC enable", instance, hw_ip);
		return -EINVAL;
	}

	CALL_HW_RGBP_OPS(hw, init, pmio, hw_ip->ch);

	return 0;
}

static int pablo_hw_rgbp_open(struct is_hw_ip *hw_ip, u32 instance)
{
	struct pablo_hw_rgbp *hw;
	int ret;
	u32 reg_cnt = rgbp_hw_g_reg_cnt();

	if (test_bit(HW_OPEN, &hw_ip->state))
		return 0;

	frame_manager_probe(hw_ip->framemgr, "HWRGBP");

	hw_ip->priv_info = pablo_zalloc(sizeof(struct pablo_hw_rgbp), GFP_KERNEL);
	if (!hw_ip->priv_info) {
		mserr_hw("Failed to alloc pablo_hw_rgbp", instance, hw_ip);
		return -ENOMEM;
	}

	hw = GET_HW(hw_ip);
	hw->ops = rgbp_hw_g_ops();
	hw_ip->ch = hw_ip->id - DEV_HW_RGBP0;

	hw->icpu_adt = pablo_get_icpu_adt();

	/* Setup C-loader */
	ret = _pablo_hw_rgbp_cloader_init(hw_ip, instance);
	if (ret)
		goto err_cloader_init;

	/* Setup Common-CTRL */
	ret = _pablo_hw_rgbp_pcc_init(hw_ip);
	if (ret)
		goto err_pcc_init;

	ret = _pablo_hw_rgbp_dma_init(hw_ip, instance);
	if (ret)
		goto err_dma_init;

	hw->iq_set.regs = pablo_zalloc(sizeof(struct cr_set) * reg_cnt, GFP_KERNEL);
	hw->cur_iq_set.regs = pablo_zalloc(sizeof(struct cr_set) * reg_cnt, GFP_KERNEL);
	if (!hw->iq_set.regs || !hw->cur_iq_set.regs) {
		mserr_hw("Failed to alloc iq_set regs", instance, hw_ip);
		ret = -ENOMEM;

		goto err_alloc_iq_set;
	}

	clear_bit(CR_SET_CONFIG, &hw->iq_set.state);
	set_bit(CR_SET_EMPTY, &hw->iq_set.state);
	spin_lock_init(&hw->iq_set.slock);

	set_bit(HW_OPEN, &hw_ip->state);

	msdbg_hw(2, "open\n", instance, hw_ip);

	return 0;

err_alloc_iq_set:
	if (hw->iq_set.regs) {
		pablo_free(hw->iq_set.regs);
		hw->iq_set.regs = NULL;
	}

	if (hw->cur_iq_set.regs) {
		pablo_free(hw->cur_iq_set.regs);
		hw->cur_iq_set.regs = NULL;
	}

	if (hw->wdma) {
		pablo_free(hw->wdma);
		hw->wdma = NULL;
	}

	if (hw->rdma) {
		pablo_free(hw->rdma);
		hw->rdma = NULL;
	}

err_dma_init:
	CALL_PCC_HW_OPS(hw->pcc, deinit, hw->pcc);

err_pcc_init:
	_pablo_hw_rgbp_cloader_deinit(hw_ip);

err_cloader_init:
	pablo_free(hw_ip->priv_info);
	hw_ip->priv_info = NULL;

	return ret;
}

static int pablo_hw_rgbp_init(struct is_hw_ip *hw_ip, u32 instance, bool flag, u32 f_type)
{
	int ret = 0;
	struct pablo_hw_rgbp *hw_rgbp = NULL;

	hw_rgbp = (struct pablo_hw_rgbp *)hw_ip->priv_info;

	hw_rgbp->param_set[instance].reprocessing = flag;

	if (hw_ip->group[instance] && hw_ip->group[instance]->device)
		hw_rgbp->sensor_itf[instance] =
			is_sensor_get_sensor_interface(hw_ip->group[instance]->device->sensor);
	else
		hw_rgbp->sensor_itf[instance] = NULL;

	set_bit(HW_INIT, &hw_ip->state);

	msdbg_hw(2, "init\n", instance, hw_ip);

	return ret;
}

static int pablo_hw_rgbp_close(struct is_hw_ip *hw_ip, u32 instance)
{
	struct pablo_hw_rgbp *hw;
	struct is_hardware *hardware;
	int ret;
	struct is_hw_ip *hw_ip_phys;
	int i, max_num;

	if (!test_bit(HW_OPEN, &hw_ip->state))
		return 0;

	hw = GET_HW(hw_ip);

	hardware = hw_ip->hardware;
	if (!hardware) {
		mserr_hw("hardware is null", instance, hw_ip);
		return -EINVAL;
	}

	ret = CALL_HW_RGBP_OPS(hw, wait_idle, hw_ip->pmio);
	if (ret)
		mserr_hw("failed to wait_idle. ret %d", instance, hw_ip, ret);

	max_num = hw_ip->ip_num;

	mutex_lock(&cmn_reg_lock);
	for (i = 0; i < max_num; i++) {
		hw_ip_phys = CALL_HW_CHAIN_INFO_OPS(hardware, get_hw_ip, DEV_HW_RGBP + i);

		if (hw_ip_phys && test_bit(HW_RUN, &hw_ip_phys->state))
			break;
	}

	if (i == max_num) {
		for (i = max_num - 1; i >= 0; i--) {
			hw_ip_phys = CALL_HW_CHAIN_INFO_OPS(hardware, get_hw_ip, DEV_HW_RGBP + i);
			if (hw_ip_phys->pmio)
				CALL_HW_RGBP_OPS(hw, reset, hw_ip_phys->pmio, hw_ip_phys->ch);
		}
	}

	mutex_unlock(&cmn_reg_lock);

	if (hw->iq_set.regs) {
		pablo_free(hw->iq_set.regs);
		hw->iq_set.regs = NULL;
	}

	if (hw->cur_iq_set.regs) {
		pablo_free(hw->cur_iq_set.regs);
		hw->cur_iq_set.regs = NULL;
	}

	CALL_PCC_HW_OPS(hw->pcc, deinit, hw->pcc);

	_pablo_hw_rgbp_cloader_deinit(hw_ip);

	if (hw->rdma) {
		pablo_free(hw->rdma);
		hw->rdma = NULL;
	}

	if (hw->wdma) {
		pablo_free(hw->wdma);
		hw->wdma = NULL;
	}

	pablo_free(hw_ip->priv_info);
	hw_ip->priv_info = NULL;

	clear_bit(HW_OPEN, &hw_ip->state);

	return ret;
}

static void _pablo_hw_rgbp_prepare_fro_cl(struct is_hw_ip *hw_ip)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct pablo_mmio *pmio = hw_ip->pmio;
	struct pablo_internal_subdev *pis = &hw->subdev_cloader_fro;
	struct is_framemgr *framemgr = GET_SUBDEV_I_FRAMEMGR(pis);
	struct is_frame *frame;
	struct c_loader_buffer clb;
	u32 fro_id;

	if (!test_bit(PABLO_SUBDEV_ALLOC, &pis->state))
		return;

	for (fro_id = 0; fro_id < framemgr->num_frames; fro_id++) {
		frame = &framemgr->frames[fro_id];

		memset(&clb, 0, sizeof(clb));

		clb.header_dva = frame->dvaddr_buffer[0];
		clb.payload_dva = frame->dvaddr_buffer[0] + hw->fro_header_size;
		clb.clh = (struct c_loader_header *)frame->kvaddr_buffer[0];
		clb.clp =
			(struct c_loader_payload *)(frame->kvaddr_buffer[0] + hw->fro_header_size);

		CALL_HW_RGBP_OPS(hw, s_fro_frame_num_drcclct, pmio, fro_id);

		pmio_cache_fsync(pmio, (void *)&clb, PMIO_FORMATTER_PAIR);

		if (clb.num_of_pairs > 0)
			clb.num_of_headers++;
	}
}

static int pablo_hw_rgbp_enable(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map)
{
	struct pablo_mmio *pmio;
	struct pablo_hw_rgbp *hw;
	u32 i, max_num, dma_id;

	if (!test_bit_variables(hw_ip->id, &hw_map))
		return 0;

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	if (test_bit(HW_RUN, &hw_ip->state))
		return 0;

	msdbg_hw(2, "enable: start\n", instance, hw_ip);

	hw = GET_HW(hw_ip);
	pmio = hw_ip->pmio;
	hw->event_state = RGBP_INIT;
	max_num = hw_ip->ip_num;

	mutex_lock(&cmn_reg_lock);
	for (i = 0; i < max_num; i++) {
		struct is_hw_ip *hw_ip_phys =
			CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_ip, DEV_HW_RGBP + i);

		if (hw_ip_phys && test_bit(HW_RUN, &hw_ip_phys->state))
			break;
	}

	if (i == max_num)
		for (dma_id = 0; dma_id < hw->wdma_cnt; dma_id++)
			rgbp_hw_s_dma_dbg(hw_ip->locomotive->pmio, &hw->wdma[dma_id]);

	if (IS_ENABLED(CONFIG_LB_CTRL_IN_MASTER) && i == max_num)
		CALL_HW_RGBP_OPS(hw, s_lbctrl, hw_ip->locomotive->pmio, 0);
	else
		CALL_HW_RGBP_OPS(hw, s_lbctrl, pmio, hw_ip->ch);

	mutex_unlock(&cmn_reg_lock);

	if (hw_ip->pmio_config.reg_defaults_raw) {
		pmio_cache_set_only(pmio, false);
		pmio_cache_set_bypass(pmio, true);

		if (pmio_raw_read_readable(pmio, 0, (void *)hw_ip->pmio_config.reg_defaults_raw,
					   hw_ip->pmio_config.num_reg_defaults_raw << 2))
			return -EINVAL;
	}

	hw_ip->pmio_config.cache_type = PMIO_CACHE_FLAT;
	if (pmio_reinit_cache(pmio, &hw_ip->pmio_config)) {
		mserr_hw("failed to reinit PMIO cache", instance, hw_ip);
		return -EINVAL;
	}

	if (unlikely(hw_rgbp_dbg_is_enabled(RGBP_DBG_APB_DIRECT))) {
		pmio_cache_set_only(pmio, false);
		pmio_cache_set_bypass(pmio, true);
	} else {
		pmio_cache_set_only(pmio, true);
		_pablo_hw_rgbp_prepare_fro_cl(hw_ip);
	}

	set_bit(HW_RUN, &hw_ip->state);
	msdbg_hw(2, "enable: done\n", instance, hw_ip);

	return 0;
}

static void pablo_hw_rgbp_clear(struct is_hw_ip *hw_ip, u32 instance)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);

	memset(&hw->config[instance], 0x00, sizeof(struct is_rgbp_config));
	hw->cur_iq_set.size = 0;
	hw->event_state = RGBP_INIT;
	frame_manager_flush(GET_SUBDEV_I_FRAMEMGR(&hw->subdev_cloader));
	clear_bit(HW_CONFIG, &hw_ip->state);
}


static int pablo_hw_rgbp_disable(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map)
{
	struct pablo_hw_rgbp *hw;
	struct pablo_mmio *pmio;
	struct pablo_common_ctrl *pcc;
	int ret = 0;
	long timetowait;
	u32 hw_ip_instance;

	if (!test_bit_variables(hw_ip->id, &hw_map))
		return 0;

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	msinfo_hw("disable: %s\n", instance, hw_ip,
			atomic_read(&hw_ip->status.Vvalid) == V_VALID ? "V_VALID" : "V_BLANK");

	hw = GET_HW(hw_ip);
	pcc = hw->pcc;
	pmio = hw_ip->pmio;
	hw_ip_instance = atomic_read(&hw_ip->instance);

	if (hw_ip->run_rsc_state) {
		if (hw->param_set[instance].reprocessing == false) {
			if ((hw_ip_instance == instance) && (test_bit(HW_CONFIG, &hw_ip->state))) {
				goto out;
			} else if (test_bit(hw_ip_instance, &hw_ip->run_rsc_state) &&
				   hw->param_set[hw_ip_instance].reprocessing == false) {
				mswarn_hw("Occupied by S%d", instance, hw_ip,
					atomic_read(&hw_ip->instance));
				return -EWOULDBLOCK;
			}
		}
		return ret;
	}

	clear_bit(HW_RUN, &hw_ip->state);
out:
	timetowait = wait_event_timeout(
		hw_ip->status.wait_queue, !atomic_read(&hw_ip->status.Vvalid), IS_HW_STOP_TIMEOUT);

	if (!timetowait) {
		mserr_hw("wait FRAME_END timeout. timetowait %uus", instance, hw_ip,
			jiffies_to_usecs(IS_HW_STOP_TIMEOUT));
		CALL_PCC_OPS(pcc, dump, pcc, PCC_DUMP_FULL);
		CALL_HW_RGBP_OPS(hw, dump, pmio, IS_REG_DUMP_DBG_STATE, IS_REG_DUMP_TO_MLOG);
		ret = -ETIME;
	}

	pablo_hw_rgbp_clear(hw_ip, instance);

	/* Disable PMIO Cache */
	pmio_cache_set_only(pmio, false);
	pmio_cache_set_bypass(pmio, true);

	CALL_PCC_OPS(pcc, disable, pcc);

	return ret;
}

static int pablo_hw_rgbp_set_param(struct is_hw_ip *hw_ip, struct is_region *region,
		IS_DECLARE_PMAP(pmap), u32 instance, ulong hw_map)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct rgbp_param_set *param_set;

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	hw_ip->region[instance] = region;
	param_set = &hw->param_set[instance];

	rgbp_hw_s_external_shot(&region->parameter, param_set, pmap);

	return 0;
}

static void _pablo_hw_rgbp_update_param(struct is_hw_ip *hw_ip, u32 instance,
	struct is_frame *frame, struct rgbp_param_set *param_set)
{
	if (frame->type == SHOT_TYPE_INTERNAL) {
		hw_ip->internal_fcount[instance] = frame->fcount;

		if (!IS_EMPTY_PMAP(frame->pmap))
			rgbp_hw_s_external_shot(frame->parameter, param_set, frame->pmap);

		rgbp_hw_s_internal_shot(param_set);
	} else {
		rgbp_hw_s_external_shot(frame->parameter, param_set, frame->pmap);
	}
}

static int _pablo_hw_rgbp_s_iq_regs(struct is_hw_ip *hw_ip, u32 instance, struct c_loader_buffer *clb)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct pablo_mmio *pmio;
	struct pablo_hw_rgbp_iq *iq_set;
	struct cr_set *regs;
	unsigned long flag;
	u32 regs_size, i;
	bool configured = false;

	pmio = hw_ip->pmio;
	iq_set = &hw->iq_set;

	spin_lock_irqsave(&iq_set->slock, flag);

	if (test_and_clear_bit(CR_SET_CONFIG, &iq_set->state)) {
		regs = iq_set->regs;
		regs_size = iq_set->size;

		if (unlikely(hw_rgbp_dbg_is_enabled(RGBP_DBG_RTA_DUMP))) {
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
				PMIO_SET_R(pmio, regs[i].reg_addr, regs[i].reg_data);
		}

		memcpy(hw->cur_iq_set.regs, regs, sizeof(struct cr_set) * regs_size);
		hw->cur_iq_set.size = iq_set->size;

		set_bit(CR_SET_EMPTY, &iq_set->state);
		configured = true;
	}

	spin_unlock_irqrestore(&iq_set->slock, flag);

	if (!configured) {
		mswarn_hw("[F%d]iq_set is NOT configured. iq_set (%d/0x%lx) cur_iq_set %d",
			instance, hw_ip, atomic_read(&hw_ip->fcount), iq_set->fcount, iq_set->state,
			hw->cur_iq_set.fcount);
		return -EINVAL;
	}

	return 0;
}

static void _pablo_hw_rgbp_s_grid(struct is_hw_ip *hw_ip, struct rgbp_param_set *param_set,
				  struct is_frame *frame)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct pablo_mmio *pmio;
	struct rgbp_grid_cfg grid_cfg;
	struct is_rgbp_config *cfg;
	u32 total_binn_x, total_binn_y;
	u32 bns_binn_x, bns_binn_y;
	u32 sen_binn_x, sen_binn_y;
	u32 start_pos_x, start_pos_y;
	u32 sensor_crop_x, sensor_crop_y, sensor_center_x, sensor_center_y;
	int instance;
	u32 sen_cal_w = param_set->sensor_config.calibrated_width;
	u32 sen_cal_h = param_set->sensor_config.calibrated_height;
	u32 rgbp_w = param_set->otf_input.width;
	u32 rgbp_h = param_set->otf_input.height;

	if (frame->type == SHOT_TYPE_INTERNAL)
		return;

	instance = param_set->instance;
	pmio = hw_ip->pmio;
	cfg = &hw->config[instance];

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
	total_binn_x = CALC_TOTAL_BINN(start_pos_x, sen_cal_w, rgbp_w);
	if (correct_sensor_bns_binn(&sen_binn_x, &bns_binn_x, total_binn_x)) {
		grid_cfg.binning_x = 1024ULL * total_binn_x / 1000;
		if (hw->rgbp_w != rgbp_w)
			mswarn_hw("[F%d]sen x,w(%u,%u) rgbp w(%u)", instance, hw_ip, frame->fcount,
				  start_pos_x, sen_cal_w, rgbp_w);
	}
	hw->rgbp_w = rgbp_w;

	total_binn_y = CALC_TOTAL_BINN(start_pos_y, sen_cal_h, rgbp_h);
	if (correct_sensor_bns_binn(&sen_binn_y, &bns_binn_y, total_binn_y)) {
		grid_cfg.binning_y = 1024ULL * total_binn_y / 1000;
		if (hw->rgbp_h != rgbp_h)
			mswarn_hw("[F%d]sen y,h(%u,%u) rgbp h(%u)", instance, hw_ip, frame->fcount,
				  start_pos_y, sen_cal_h, rgbp_h);
	}
	hw->rgbp_h = rgbp_h;

	CALL_HW_RGBP_OPS(hw, s_grid_size, pmio, RGBP_GRID_CGRAS, &grid_cfg);

	msdbg_hw(
		2,
		"%s:[CGR] dbg: calibrated_size(%dx%d), cal_center(%d,%d), sensor_crop(%d,%d), start_pos(%d,%d)\n",
		instance, hw_ip, __func__, sen_cal_w, sen_cal_h, cfg->sensor_center_x,
		cfg->sensor_center_y, sensor_crop_x, sensor_crop_y, start_pos_x, start_pos_y);

	msdbg_hw(2, "%s:[CGR] sfr: binning(%dx%d), step(%dx%d), crop(%d,%d), crop_radial(%d,%d)\n",
		 instance, hw_ip, __func__, grid_cfg.binning_x, grid_cfg.binning_y, grid_cfg.step_x,
		 grid_cfg.step_y, grid_cfg.crop_x, grid_cfg.crop_y, grid_cfg.crop_radial_x,
		 grid_cfg.crop_radial_y);

	/* GRID configuration for LSC */
	start_pos_x = ((sensor_crop_x + param_set->otf_input.bayer_crop_offset_x * bns_binn_x) *
		       sen_binn_x) / 1000;
	start_pos_y = ((sensor_crop_y + param_set->otf_input.bayer_crop_offset_y * bns_binn_y) *
		       sen_binn_y) / 1000;

	grid_cfg.crop_x = start_pos_x * grid_cfg.step_x;
	grid_cfg.crop_y = start_pos_y * grid_cfg.step_y;
	grid_cfg.crop_radial_x = (u16)((-1) * (sensor_center_x - start_pos_x));
	grid_cfg.crop_radial_y = (u16)((-1) * (sensor_center_y - start_pos_y));

	CALL_HW_RGBP_OPS(hw, s_grid_size, pmio, RGBP_GRID_LSC, &grid_cfg);

	msdbg_hw(
		2,
		"%s:[LSC] dbg: calibrated_size(%dx%d), cal_center(%d,%d), sensor_crop(%d,%d), start_pos(%d,%d)\n",
		instance, hw_ip, __func__, sen_cal_w, sen_cal_h, sensor_center_x,
		sensor_center_y, sensor_crop_x, sensor_crop_y, start_pos_x, start_pos_y);

	msdbg_hw(2, "%s:[LSC] sfr: binning(%dx%d), step(%dx%d), crop(%d,%d), crop_radial(%d,%d)\n",
		 instance, hw_ip, __func__, grid_cfg.binning_x, grid_cfg.binning_y, grid_cfg.step_x,
		 grid_cfg.step_y, grid_cfg.crop_x, grid_cfg.crop_y, grid_cfg.crop_radial_x,
		 grid_cfg.crop_radial_y);
}

static void _pablo_hw_rgbp_s_cmd(struct pablo_hw_rgbp *hw, struct c_loader_buffer *clb, u32 fcount,
				 struct pablo_common_ctrl_cmd *cmd)
{
	cmd->set_mode = PCC_APB_DIRECT;
	cmd->fcount = fcount;
	cmd->int_grp_en = CALL_HW_RGBP_OPS(hw, g_int_grp_en);

	if (!clb || unlikely(hw_rgbp_dbg_is_enabled(RGBP_DBG_APB_DIRECT)))
		return;

	cmd->cl.base_addr = clb->header_dva;
	cmd->cl.header_num = clb->num_of_headers;
	cmd->set_mode = PCC_DMA_PRELOADING;
}

static int _pablo_hw_rgbp_set_rdma(struct is_hw_ip *hw_ip, struct pablo_hw_rgbp *hw, struct rgbp_param_set *param_set,
		u32 instance, u32 dma_id)
{
	dma_addr_t *input_dva = NULL;
	u32 cmd, comp_sbwc_en, payload_size;
	u32 cache_hint = IS_LLC_CACHE_HINT_LAST_ACCESS;
	int ret = 0;

	input_dva = rgbp_hw_g_input_dva(param_set, instance, dma_id, &cmd);

	msdbg_hw(2, "%s: %d\n", instance, hw_ip, hw->rdma[dma_id].name, cmd);

	ret = rgbp_hw_s_rdma_cfg(&hw->rdma[dma_id], param_set, cmd, cache_hint,
		&comp_sbwc_en, &payload_size);
	if (ret) {
		mserr_hw("Failed to initialize RGBP_DMA(%d)", instance, hw_ip, dma_id);
		return -EINVAL;
	}

	if (cmd == DMA_INPUT_COMMAND_ENABLE) {
		ret = rgbp_hw_s_rdma_addr(&hw->rdma[dma_id], input_dva, 0, (hw_ip->num_buffers & 0xffff),
			0, comp_sbwc_en, payload_size);
		if (ret) {
			mserr_hw("Failed to set RGBP_RDMA(%d) address", instance, hw_ip, dma_id);
			return -EINVAL;
		}
	}

	return 0;
}

static int _pablo_hw_rgbp_set_wdma(struct is_hw_ip *hw_ip, struct pablo_hw_rgbp *hw, struct rgbp_param_set *param_set,
		u32 instance, u32 dma_id)
{
	dma_addr_t *output_dva = NULL;
	u32 cmd;
	u32 cache_hint = IS_LLC_CACHE_HINT_VOTF_TYPE;
	int ret = 0;
	struct rgbp_dma_cfg dma_cfg;

	output_dva = rgbp_hw_g_output_dva(param_set, instance, dma_id, &cmd);

	msdbg_hw(2, "%s: %d\n", instance, hw_ip, hw->wdma[dma_id].name, cmd);

	dma_cfg.enable = cmd;
	dma_cfg.cache_hint = cache_hint;
	dma_cfg.num_buffers = hw_ip->num_buffers & 0xffff;

	ret = rgbp_hw_s_wdma_cfg(&hw->wdma[dma_id], hw_ip->pmio, param_set, output_dva, &dma_cfg);
	if (ret) {
		mserr_hw("Failed to initialize RGBP_DMA(%d)", instance, hw_ip, dma_id);
		return -EINVAL;
	}

	return 0;
}

static int _pablo_hw_rgbp_s_dma(struct is_hw_ip *hw_ip, struct is_frame *frame,
	struct rgbp_param_set *param_set, struct is_rgbp_config *cfg)
{
	struct pablo_hw_rgbp *hw;
	struct param_dma_input *pdi;
	struct param_dma_output *pdo;
	dma_addr_t *param_set_dva;
	dma_addr_t *frame_dva;
	char *name = NULL;
	u32 cur_idx, id;
	int ret;

	hw = GET_HW(hw_ip);
	cur_idx = frame->cur_buf_index;

	for (id = 0; id < hw->rdma_cfg_cnt; id++) {
		if (rgbp_hw_g_rdma_param(frame, &frame_dva, param_set, &param_set_dva, &pdi, &name,
					 id))
			continue;

		CALL_HW_OPS(hw_ip, dma_cfg, name, hw_ip, frame, cur_idx, frame->num_buffers,
			    &pdi->cmd, pdi->plane, param_set_dva, frame_dva);
	}

	for (id = 0; id < hw->wdma_cfg_cnt; id++) {
		if (rgbp_hw_g_wdma_param(frame, &frame_dva, param_set, &param_set_dva, &pdo, &name,
					 id))
			continue;

		CALL_HW_OPS(hw_ip, dma_cfg, name, hw_ip, frame, cur_idx, frame->num_buffers,
			    &pdo->cmd, pdo->plane, param_set_dva, frame_dva);
	}

	rgbp_hw_s_dma_cfg(param_set, cfg);

	for (id = 0; id < hw->rdma_cnt; id++) {
		ret = _pablo_hw_rgbp_set_rdma(hw_ip, hw, param_set, frame->instance, id);
		if (ret) {
			mserr_hw("_pablo_hw_rgbp_set_rdma is fail", frame->instance, hw_ip);
			return -EINVAL;
		}
	}

	for (id = 0; id < hw->wdma_cnt; id++) {
		ret = _pablo_hw_rgbp_set_wdma(hw_ip, hw, param_set, frame->instance, id);
		if (ret) {
			mserr_hw("_pablo_hw_rgbp_set_wdma is fail", frame->instance, hw_ip);
			return -EINVAL;
		}
	}

	return 0;
}

static void _pablo_hw_rgbp_s_fro_cl(struct is_hw_ip *hw_ip,
				    struct pablo_common_ctrl_frame_cfg *frame_cfg)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct pablo_internal_subdev *pis = &hw->subdev_cloader_fro;
	struct is_framemgr *framemgr = GET_SUBDEV_I_FRAMEMGR(pis);
	struct pablo_common_ctrl_cloader_list *cl_list = &frame_cfg->fro_cl;
	struct is_frame *frame;
	struct pablo_common_ctrl_cloader *cl;
	u32 fro_id;

	if (!test_bit(PABLO_SUBDEV_ALLOC, &pis->state))
		return;

	/* Reset fro_frame_num_drcclct for the 1st cmd */
	CALL_HW_RGBP_OPS(hw, s_fro_frame_num_drcclct, hw_ip->pmio, 0);

	cl_list->num = frame_cfg->num_buffers;
	for (fro_id = 1; fro_id < cl_list->num; fro_id++) {
		frame = &framemgr->frames[fro_id];
		cl = &cl_list->cl[fro_id];

		cl->base_addr = frame->dvaddr_buffer[0];
		cl->header_num = 1;
	}
}

static void _pablo_hw_rgbp_s_col_row(
	struct is_hw_ip *hw_ip, struct is_frame *frame, bool en, u32 height)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	u32 line_ratio = 0, row;
	struct is_device_sensor *ids;

	if (!en) {
		CALL_HW_RGBP_OPS(hw, s_int_on_col_row, hw_ip->pmio, false, 0, 0);
		return;
	}

	ids = (hw_ip->group[frame->instance] && hw_ip->group[frame->instance]->device) ?
		      hw_ip->group[frame->instance]->device->sensor :
		      NULL;
	if (ids)
		line_ratio = ids->time_cfg.line_ratio;

	if (!line_ratio)
		line_ratio = 50;

	row = height * line_ratio / 100;

	/* row cannot exceed the rgbp input IMG height */
	if (row >= height)
		row = ZERO_IF_NEG(height - 1);

	msdbg_hw(2, "s_col_row: %d@%d (%d%%)\n", frame->instance, hw_ip, row, height, line_ratio);

	CALL_HW_RGBP_OPS(hw, s_int_on_col_row, hw_ip->pmio, true, 0, row);
}

static int pablo_hw_rgbp_shot(struct is_hw_ip *hw_ip, struct is_frame *frame, ulong hw_map)
{
	struct pablo_hw_rgbp *hw;
	struct pablo_mmio *pmio;
	struct rgbp_param_set *param_set = NULL;
	u32 instance, fcount, cur_idx;
	struct is_framemgr *framemgr;
	struct is_frame *cl_frame;
	struct is_priv_buf *pb;
	struct c_loader_buffer clb, *p_clb = NULL;
	struct is_rgbp_config *cfg;
	struct pablo_common_ctrl *pcc;
	struct pablo_common_ctrl_frame_cfg frame_cfg = {
		0,
	};
	int ret;
	ulong debug_iq = (unsigned long)is_get_debug_param(IS_DEBUG_PARAM_IQ);
	enum pablo_common_ctrl_mode pcc_mode;

	instance = frame->instance;
	fcount = frame->fcount;
	cur_idx = frame->cur_buf_index;

	msdbgs_hw(2, "[F:%d]shot(%d)\n", instance, hw_ip, fcount, cur_idx);

	if (!test_bit_variables(hw_ip->id, &hw_map))
		return 0;

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	hw = GET_HW(hw_ip);
	pmio = hw_ip->pmio;
	pcc = hw->pcc;
	cfg = &hw->config[instance];

	/* HW parameter */
	param_set = &hw->param_set[instance];
	param_set->instance = instance;
	param_set->fcount = fcount;
	param_set->mono_mode = hw_ip->region[instance]->parameter.sensor.config.mono_mode;

	if (!test_bit(HW_CONFIG, &hw_ip->state)) {
		if (likely(!hw_rgbp_dbg_is_enabled(RGBP_DBG_APB_DIRECT))) {
			pmio_cache_set_bypass(pmio, false);
			pmio_cache_set_only(pmio, true);
		}
		is_hw_rgbp_prepare(hw_ip, instance);
	}

	if (!test_bit(HW_OTF, &hw_ip->state))
		pcc_mode = PCC_M2M;
	else
		pcc_mode = PCC_OTF;
	CALL_PCC_HW_OPS(pcc, set_mode, pcc, pcc_mode);

	/* Prepare C-Loader buffer */
	framemgr = GET_SUBDEV_I_FRAMEMGR(&hw->subdev_cloader);
	cl_frame = peek_frame(framemgr, FS_FREE);
	if (likely(!hw_rgbp_dbg_is_enabled(RGBP_DBG_APB_DIRECT) && cl_frame)) {
		memset(&clb, 0x00, sizeof(clb));
		clb.header_dva = cl_frame->dvaddr_buffer[0];
		clb.payload_dva = cl_frame->dvaddr_buffer[0] + hw->header_size;
		clb.clh = (struct c_loader_header *)cl_frame->kvaddr_buffer[0];
		clb.clp = (struct c_loader_payload *)(cl_frame->kvaddr_buffer[0] + hw->header_size);

		p_clb = &clb;
		trans_frame(framemgr, cl_frame, FS_PROCESS);
	} else {
		mswarn_hw("[F%d]Failed to get cl_frame", instance, hw_ip, frame->fcount);
		frame_manager_print_queues(framemgr);
	}

	_pablo_hw_rgbp_update_param(hw_ip, instance, frame, param_set);

	if (is_debug_support_crta()) {
		if (likely(!test_bit(hw_ip->id, &debug_iq))) {
			CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, frame->fcount, DEBUG_POINT_RTA_REGS_E);
			ret = _pablo_hw_rgbp_s_iq_regs(hw_ip, instance, p_clb);
			CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, frame->fcount, DEBUG_POINT_RTA_REGS_X);
			if (ret)
				mserr_hw("Failed to set iq regs", instance, hw_ip);
		} else {
			msdbg_hw(1, "bypass s_iq_regs\n", instance, hw_ip);
		}
	}

	if (unlikely(!hw->cur_iq_set.size)) {
		pablo_hw_rgbp_set_config(hw_ip, 0, instance, frame->fcount, &default_config);
		CALL_HW_RGBP_OPS(hw, s_bypass, pmio);
	}

	/* FRO */
	hw_ip->num_buffers = frame->num_buffers;
	frame_cfg.num_buffers = frame->num_buffers;

	CALL_HW_RGBP_OPS(hw, s_core, pmio, param_set, cfg);
	CALL_HW_RGBP_OPS(hw, s_path, pmio, param_set, &frame_cfg, cfg);

	_pablo_hw_rgbp_s_grid(hw_ip, param_set, frame);
	_pablo_hw_rgbp_s_dma(hw_ip, frame, param_set, cfg);
	_pablo_hw_rgbp_s_fro_cl(hw_ip, &frame_cfg);

	if (frame->shot_ext) {
		if (param_set->tnr_mode != frame->shot_ext->tnr_mode)
			msinfo_hw("[F:%d] TNR mode is changed (%d -> %d)\n",
					instance, hw_ip, fcount,
					param_set->tnr_mode, frame->shot_ext->tnr_mode);
		param_set->tnr_mode = frame->shot_ext->tnr_mode;
	} else {
		mswarn_hw("[F%d]frame->shot_ext is null", instance, hw_ip, fcount);
		param_set->tnr_mode = TNR_PROCESSING_PREVIEW_POST_ON;
	}

	msdbgs_hw(2, "[F:%d] batch(%d, %d)", instance, hw_ip, frame->fcount, frame_cfg.num_buffers,
		cur_idx);

	if (param_set->control.strgen == CONTROL_COMMAND_START)
		CALL_HW_RGBP_OPS(hw, s_strgen, pmio);

	CALL_HW_RGBP_OPS(hw, s_dtp, pmio, param_set, dbg_info->en[RGBP_DBG_EN_DTP]);

	if (param_set->otf_input.cmd == OTF_INPUT_COMMAND_ENABLE)
		_pablo_hw_rgbp_s_col_row(hw_ip, frame, true, param_set->otf_input.height);
	else
		_pablo_hw_rgbp_s_col_row(hw_ip, frame, false, 0);

	if (likely(p_clb)) {
		/* Sync PMIO cache */
		pmio_cache_fsync(pmio, (void *)&clb, PMIO_FORMATTER_PAIR);

		/* Flush Host CPU cache */
		pb = cl_frame->pb_output;
		CALL_BUFOP(pb, sync_for_device, pb, 0, pb->size, DMA_TO_DEVICE);

		if (clb.num_of_pairs > 0)
			clb.num_of_headers++;

		trans_frame(framemgr, cl_frame, FS_FREE);
	}

	/* Prepare CMD for CMDQ */
	_pablo_hw_rgbp_s_cmd(hw, p_clb, fcount, &frame_cfg.cmd);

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

static int pablo_hw_rgbp_frame_ndone(struct is_hw_ip *hw_ip, struct is_frame *frame,
		enum ShotErrorType done_type)
{
	if (test_bit(hw_ip->id, &frame->core_flag)) {
		return CALL_HW_OPS(hw_ip, frame_done, hw_ip, frame, -1,
			IS_HW_CORE_END, done_type, false);
	}

	return 0;
}

static int pablo_hw_rgbp_reset(struct is_hw_ip *hw_ip, u32 instance)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct pablo_common_ctrl *pcc = hw->pcc;

	msinfo_hw("reset\n", instance, hw_ip);

	return CALL_PCC_OPS(pcc, reset, pcc);
}

static int pablo_hw_rgbp_restore(struct is_hw_ip *hw_ip, u32 fcount)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct pablo_common_ctrl *pcc;

	if (!hw)
		return 0;

	pcc = hw->pcc;
	return CALL_PCC_OPS(pcc, recover, pcc, fcount);
}

static int pablo_hw_rgbp_change_chain(struct is_hw_ip *hw_ip, u32 instance, u32 next_id,
	struct is_hardware *hardware)
{
	struct is_hw_ip *next_hw_ip;
	struct pablo_hw_rgbp *hw, *next_hw;
	u32 next_hw_id = DEV_HW_RGBP0 + next_id;
	u32 curr_id;
	int ret = 0;

	curr_id = hw_ip->ch;
	if (curr_id == next_id) {
		mswarn_hw("Same chain (curr:%d (state: 0x%lx), next:%d )", instance, hw_ip, curr_id,
			  hw_ip->state, next_id);
		goto out;
	}

	hw = GET_HW(hw_ip);
	if (!hw) {
		mserr_hw("failed to get HW RGBP%d", instance, hw_ip, hw_ip->ch);
		return -ENODEV;
	}

	next_hw_ip = CALL_HW_CHAIN_INFO_OPS(hardware, get_hw_ip, next_hw_id);
	if (!next_hw_ip) {
		merr_hw("[ID:%d]invalid next next_hw_id", instance, next_hw_id);
		return -EINVAL;
	}

	next_hw = GET_HW(next_hw_ip);
	if (!next_hw) {
		mserr_hw("failed to get next HW RGBP%d", instance, next_hw_ip, next_hw_id);
		return -ENODEV;
	}

	if (!test_and_clear_bit(instance, &hw_ip->run_rsc_state))
		mswarn_hw("try to disable disabled instance", instance, hw_ip);

	ret = pablo_hw_rgbp_disable(hw_ip, instance, hardware->hw_map[instance]);
	if (ret) {
		msinfo_hw("failed to pablo_hw_rgbp_disable ret(%d)", instance, hw_ip, ret);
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
	memcpy(&next_hw->config[instance], &hw->config[instance], sizeof(struct is_rgbp_config));

	next_hw_ip->group[instance] = hw_ip->group[instance];
	next_hw_ip->region[instance] = hw_ip->region[instance];
	next_hw_ip->stm[instance] = hw_ip->stm[instance];

	/* set & clear physical HW */
	set_bit(next_hw_id, &hardware->hw_map[instance]);
	clear_bit(hw_ip->id, &hardware->hw_map[instance]);

	if (test_and_set_bit(instance, &next_hw_ip->run_rsc_state))
		mswarn_hw("try to enable enabled instance", instance, next_hw_ip);

	ret = pablo_hw_rgbp_enable(next_hw_ip, instance, hardware->hw_map[instance]);
	if (ret) {
		msinfo_hw("failed to pablo_hw_rgbp_enable", instance, next_hw_ip);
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
out:
	return ret;
}

static int pablo_hw_rgbp_set_regs(struct is_hw_ip *hw_ip, u32 chain_id,
	u32 instance, u32 fcount, struct cr_set *regs, u32 regs_size)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct pablo_hw_rgbp_iq *iq_set;
	ulong flag = 0;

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

static int pablo_hw_rgbp_dump_regs(struct is_hw_ip *hw_ip, u32 instance, u32 fcount,
				   struct cr_set *regs, u32 regs_size, u32 mode)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct is_common_dma *dma;
	u32 idx;

	switch (mode) {
	case IS_REG_DUMP_DBG_STATE:
		CALL_PCC_OPS(hw->pcc, dump, hw->pcc, PCC_DUMP_DBG_STATUS);
		fallthrough;
	case IS_REG_DUMP_CR:
		CALL_HW_RGBP_OPS(hw, dump, hw_ip->pmio, mode, IS_REG_DUMP_TO_MLOG);
		break;
	case IS_REG_DUMP_DMA:
		for (idx = 0; idx < hw->rdma_cnt; idx++) {
			dma = &hw->rdma[idx];
			CALL_DMA_OPS(dma, dma_print_info, 0);
		}

		for (idx = 0; idx < hw->wdma_cnt; idx++) {
			dma = &hw->wdma[idx];
			CALL_DMA_OPS(dma, dma_print_info, 0);
		}
		break;
	default:
		break;
	}

	return 0;
}

static int pablo_hw_rgbp_set_config(struct is_hw_ip *hw_ip, u32 chain_id, u32 instance,
	u32 fcount, void *conf)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct is_rgbp_config *org_cfg = &hw->config[instance];
	struct is_rgbp_config *new_cfg = (struct is_rgbp_config *)conf;

	if (org_cfg->sensor_center_x != new_cfg->sensor_center_x ||
	    org_cfg->sensor_center_y != new_cfg->sensor_center_y)
		msinfo_hw("[F:%d] RGBP sensor center(%d x %d)\n", instance, hw_ip, fcount,
			new_cfg->sensor_center_x, new_cfg->sensor_center_y);

	if (org_cfg->lsc_step_x != new_cfg->lsc_step_x ||
	    org_cfg->lsc_step_y != new_cfg->lsc_step_y)
		msinfo_hw("[F:%d] RGBP lsc step(%d x %d)\n", instance, hw_ip, fcount,
			new_cfg->lsc_step_x, new_cfg->lsc_step_y);

	if (org_cfg->luma_shading_bypass != new_cfg->luma_shading_bypass)
		msinfo_hw("[F:%d] RGBP luma shading bypass(%d)\n", instance, hw_ip, fcount,
			new_cfg->luma_shading_bypass);

	if (org_cfg->drcclct_bypass != new_cfg->drcclct_bypass ||
	    org_cfg->drc_grid_w != new_cfg->drc_grid_w ||
	    org_cfg->drc_grid_h != new_cfg->drc_grid_h)
		msinfo_hw("[F:%d] RGBP drcclct bypass(%d), grid(%d x %d)\n", instance, hw_ip,
			fcount, new_cfg->drcclct_bypass, new_cfg->drc_grid_w,
			new_cfg->drc_grid_h);

	if (org_cfg->thstat_awb_hdr_bypass != new_cfg->thstat_awb_hdr_bypass ||
	    org_cfg->thstat_awb_hdr_grid_w != new_cfg->thstat_awb_hdr_grid_w ||
	    org_cfg->thstat_awb_hdr_grid_h != new_cfg->thstat_awb_hdr_grid_h)
		msinfo_hw("[F:%d] RGBP thstat awb hdr bypass(%d), grid(%d x %d)\n", instance, hw_ip,
			fcount, new_cfg->thstat_awb_hdr_bypass,
			new_cfg->thstat_awb_hdr_grid_w,	new_cfg->thstat_awb_hdr_grid_h);

	if (org_cfg->rgbyhist_hdr_bypass != new_cfg->rgbyhist_hdr_bypass ||
	    org_cfg->rgbyhist_hdr_bin_num != new_cfg->rgbyhist_hdr_bin_num ||
	    org_cfg->rgbyhist_hdr_hist_num != new_cfg->rgbyhist_hdr_hist_num)
		msinfo_hw("[F:%d] RGBP rgbyhist hdr bypass(%d), num(%d, %d)\n", instance, hw_ip,
			fcount, new_cfg->rgbyhist_hdr_bypass,
			new_cfg->rgbyhist_hdr_bin_num,	new_cfg->rgbyhist_hdr_hist_num);

	memcpy(org_cfg, new_cfg, sizeof(struct is_rgbp_config));

	return 0;
}

static int pablo_hw_rgbp_notify_timeout(struct is_hw_ip *hw_ip, u32 instance)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct pablo_common_ctrl *pcc = hw->pcc;

	CALL_PCC_OPS(pcc, dump, pcc, PCC_DUMP_LIGHT);
	CALL_HW_RGBP_OPS(hw, dump, hw_ip->pmio, IS_REG_DUMP_DBG_STATE, IS_REG_DUMP_TO_MLOG);

	return 0;
}

static void _pablo_hw_rgbp_g_pcfi(struct is_hw_ip *hw_ip, u32 instance, struct is_frame *frame,
	struct pablo_rta_frame_info *prfi)
{
	struct pablo_area *sensor_crop = &prfi->sensor_crop;
	struct rgbp_param *rgbp_p = &frame->parameter->rgbp;
	struct byrp_param *byrp_p = &frame->parameter->byrp;

	if (frame->sensor_rms_crop_ratio && byrp_p->otf_input.cmd) {
		struct pablo_size sensor_size;

		sensor_size.width =
			prfi->sensor_calibration_size.width * 1000 / prfi->sensor_binning.x;
		sensor_size.height =
			prfi->sensor_calibration_size.height * 1000 / prfi->sensor_binning.y;

		CALL_HW_RGBP_OPS(GET_HW(hw_ip), s_rms_crop, &sensor_size, sensor_crop, rgbp_p,
				 frame->sensor_rms_crop_ratio);
	}

	if (rgbp_p->otf_input.cmd == OTF_INPUT_COMMAND_ENABLE) {
		prfi->rgbp_input_size.width = rgbp_p->otf_input.width;
		prfi->rgbp_input_size.height = rgbp_p->otf_input.height;
		prfi->rgbp_crop_dmsc.offset.x = rgbp_p->otf_input.bayer_crop_offset_x;
		prfi->rgbp_crop_dmsc.offset.y = rgbp_p->otf_input.bayer_crop_offset_y;
		prfi->rgbp_crop_dmsc.size.width = rgbp_p->otf_input.bayer_crop_width;
		prfi->rgbp_crop_dmsc.size.height = rgbp_p->otf_input.bayer_crop_height;
	} else {
		prfi->rgbp_input_size.width = rgbp_p->dma_input.width;
		prfi->rgbp_input_size.height = rgbp_p->dma_input.height;
		prfi->rgbp_crop_dmsc.offset.x = rgbp_p->dma_input.bayer_crop_offset_x;
		prfi->rgbp_crop_dmsc.offset.y = rgbp_p->dma_input.bayer_crop_offset_y;
		prfi->rgbp_crop_dmsc.size.width = rgbp_p->dma_input.bayer_crop_width;
		prfi->rgbp_crop_dmsc.size.height = rgbp_p->dma_input.bayer_crop_height;
	}

	prfi->rgbp_out_drcclct_buffer = rgbp_p->drc.cmd;
}

static void pablo_hw_rgbp_query(struct is_hw_ip *ip, u32 instance, u32 type, void *in, void *out)
{
	switch (type) {
	case PABLO_QUERY_GET_PCFI:
		_pablo_hw_rgbp_g_pcfi(
			ip, instance, (struct is_frame *)in, (struct pablo_rta_frame_info *)out);
		break;
	default:
		break;
	}
}

static int pablo_hw_rgbp_cmp_fcount(struct is_hw_ip *hw_ip, u32 fcount)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct pablo_common_ctrl *pcc;

	if (!hw)
		return 0;

	pcc = hw->pcc;
	return CALL_PCC_OPS(pcc, cmp_fcount, pcc, fcount);
}

static size_t pablo_hw_rgbp_dump_params(struct is_hw_ip *hw_ip, u32 instance, char *buf,
					size_t *rem)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	struct rgbp_param_set *param;
	size_t buf_size = *rem;
	char *p = buf;

	param = &hw->param_set[instance];

	p = pablo_json_nstr(p, "hw name", hw_ip->name, strlen(hw_ip->name), rem);
	p = pablo_json_uint(p, "hw id", hw_ip->id, rem);

	p = dump_param_sensor_config(p, "sensor_config", &param->sensor_config, rem);
	p = dump_param_control(p, "control", &param->control, rem);
	p = dump_param_otf_input(p, "otf_input", &param->otf_input, rem);
	p = dump_param_otf_output(p, "otf_output", &param->otf_output, rem);
	p = dump_param_dma_input(p, "dma_input", &param->dma_input, rem);
	p = dump_param_dma_output(p, "dma_output_hist", &param->dma_output_hist, rem);
	p = dump_param_dma_output(p, "dma_output_awb", &param->dma_output_awb, rem);
	p = dump_param_dma_output(p, "dma_output_drc", &param->dma_output_drc, rem);
	p = dump_param_dma_output(p, "dma_output_sat", &param->dma_output_sat, rem);

	p = pablo_json_uint(p, "instance", param->instance, rem);
	p = pablo_json_uint(p, "fcount", param->fcount, rem);
	p = pablo_json_uint(p, "tnr_mode", param->tnr_mode, rem);
	p = pablo_json_bool(p, "reprocessing", param->reprocessing, rem);

	return WRITTEN(buf_size, *rem);
}

const struct is_hw_ip_ops pablo_hw_rgbp_ops = {
	.open = pablo_hw_rgbp_open,
	.init = pablo_hw_rgbp_init,
	.close = pablo_hw_rgbp_close,
	.enable = pablo_hw_rgbp_enable,
	.disable = pablo_hw_rgbp_disable,
	.shot = pablo_hw_rgbp_shot,
	.set_param = pablo_hw_rgbp_set_param,
	.frame_ndone = pablo_hw_rgbp_frame_ndone,
	.reset = pablo_hw_rgbp_reset,
	.restore = pablo_hw_rgbp_restore,
	.change_chain = pablo_hw_rgbp_change_chain,
	.set_regs = pablo_hw_rgbp_set_regs,
	.dump_regs = pablo_hw_rgbp_dump_regs,
	.set_config = pablo_hw_rgbp_set_config,
	.notify_timeout = pablo_hw_rgbp_notify_timeout,
	.query = pablo_hw_rgbp_query,
	.cmp_fcount = pablo_hw_rgbp_cmp_fcount,
	.dump_params = pablo_hw_rgbp_dump_params,
	.fs_handler = is_hw_rgbp_frame_start,
	.fe_handler = is_hw_rgbp_frame_end,
	.config_lock = is_hw_rgbp_frame_config_lock,
};

static void is_hw_rgbp_set_delay(struct is_hw_ip *hw_ip, u32 instance)
{
	struct is_device_sensor *ids;
	struct is_hardware *hardware = hw_ip->hardware;
	struct pablo_hw_rgbp *hw_rgbp = (struct pablo_hw_rgbp *)hw_ip->priv_info;
	struct pablo_common_ctrl *pcc = hw_rgbp->pcc;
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

static void is_hw_rgbp_frame_config_lock(struct is_hw_ip *hw_ip, u32 instance, u32 fcount,
					 u32 status)
{
	struct is_hardware *hardware = hw_ip->hardware;

	u32 dbg_hw_lv =
		atomic_read(&hardware->streaming[hardware->sensor_position[instance]]) ? 2 : 0;

	msdbg_hw(dbg_hw_lv, "[F%d]FR\n", instance, hw_ip, fcount);

	CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, fcount, DEBUG_POINT_CONFIG_LOCK_E);
	atomic_add(1, &hw_ip->count.cl);
	CALL_HW_OPS(hw_ip, config_lock, hw_ip, instance, fcount);
	CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, fcount, DEBUG_POINT_CONFIG_LOCK_X);
}

static inline void is_hw_rgbp_frame_start(
	struct is_hw_ip *hw_ip, u32 instance, u32 fcount, u32 status)
{
	struct is_hardware *hardware = hw_ip->hardware;
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	u32 hw_fcount;

	/* shot_fcount -> start_fcount */
	hw_fcount = atomic_read(&hw_ip->fcount);

	CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, hw_fcount, DEBUG_POINT_FRAME_START);
	atomic_add(1, &hw_ip->count.fs);

	msdbg_hw(1, "[F%d]%s", instance, hw_ip, hw_fcount, __func__);

	if (unlikely(!atomic_read(&hardware->streaming[hardware->sensor_position[instance]])))
		msinfo_hw("[F%d]F.S\n", instance, hw_ip, hw_fcount);

	if (IS_ENABLED(CONFIG_SW_INTERRUPT_GROUPING) &&
	    test_bit(IS_GROUP_OTF_OUTPUT, &hw_ip->group[instance]->state))
		CALL_PCC_OPS(hw->pcc, get_int_status, hw->pcc, PCC_INT_0, true);

	if (is_debug_support_crta())
		CALL_HW_OPS(hw_ip, notify_icpu_frame_start, hw_ip, instance, hw_fcount);

	CALL_HW_OPS(hw_ip, frame_start, hw_ip, instance);

	is_hw_rgbp_set_delay(hw_ip, instance);
}

static inline void is_hw_rgbp_frame_end(
	struct is_hw_ip *hw_ip, u32 instance, u32 fcount, u32 status)
{
	struct is_hardware *hardware = hw_ip->hardware;
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	u32 start_fcount;

	start_fcount = atomic_read(&hw_ip->start_fcount);

	CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, start_fcount, DEBUG_POINT_FRAME_END);
	atomic_add(1, &hw_ip->count.fe);

	msdbg_hw(1, "[F%d]%s", instance, hw_ip, start_fcount, __func__);

	if (!atomic_read(&hardware->streaming[hardware->sensor_position[instance]]))
		msinfo_hw("[F%d]F.E\n", instance, hw_ip, start_fcount);

	if (IS_ENABLED(CONFIG_SW_INTERRUPT_GROUPING) &&
	    test_bit(IS_GROUP_OTF_OUTPUT, &hw_ip->group[instance]->state))
		CALL_PCC_OPS(hw->pcc, get_int_status, hw->pcc, PCC_INT_0, true);

	is_hw_rgbp_set_delay(hw_ip, instance);

	if (is_debug_support_crta()) {
		CALL_HW_OPS(hw_ip, notify_icpu_frame_end, hw_ip, instance, start_fcount);
	} else {
		CALL_HW_OPS(
			hw_ip, frame_done, hw_ip, NULL, -1, IS_HW_CORE_END, IS_SHOT_SUCCESS, true);

		if (atomic_read(&hw_ip->count.fs) < atomic_read(&hw_ip->count.fe))
			mserr_hw("[F%d]fs %d fe %d", instance, hw_ip, start_fcount,
				atomic_read(&hw_ip->count.fs), atomic_read(&hw_ip->count.fe));

		wake_up(&hw_ip->status.wait_queue);
	}
}

static void int0_err_handler(struct is_hw_ip *hw_ip, u32 instance, u32 fcount, u32 status)
{
	struct pablo_hw_rgbp *hw;
	struct pablo_common_ctrl *pcc;

	is_debug_lock();

	mserr_hw("[F%d][INT0] HW Error!! status 0x%08x", instance, hw_ip, fcount, status);

	hw = GET_HW(hw_ip);
	pcc = hw->pcc;

	CALL_PCC_OPS(pcc, dump, pcc, PCC_DUMP_FULL);
	CALL_HW_RGBP_OPS(hw, dump, hw_ip->pmio, IS_REG_DUMP_DBG_STATE, IS_REG_DUMP_TO_MLOG);
	is_debug_unlock();
}

static void int0_warn_handler(struct is_hw_ip *hw_ip, u32 instance, u32 fcount, u32 status)
{
	struct pablo_hw_rgbp *hw;
	struct pablo_common_ctrl *pcc;

	is_debug_lock();

	mserr_hw("[F%d][INT0] HW Warning!! status 0x%08x", instance, hw_ip, fcount, status);

	hw = GET_HW(hw_ip);
	pcc = hw->pcc;

	CALL_PCC_OPS(pcc, dump, pcc, PCC_DUMP_FULL);
	CALL_HW_RGBP_OPS(hw, dump, hw_ip->pmio, IS_REG_DUMP_DBG_STATE, IS_REG_DUMP_TO_MLOG);
	is_debug_unlock();

	CALL_HW_RGBP_OPS(hw, clr_cotf_err, hw_ip->pmio);
}

static void int1_err_handler(struct is_hw_ip *hw_ip, u32 instance, u32 fcount, u32 status)
{
	struct pablo_hw_rgbp *hw;
	struct pablo_common_ctrl *pcc;

	is_debug_lock();

	mserr_hw("[F%d][INT1] HW Error!! status 0x%08x", instance, hw_ip, fcount, status);

	hw = GET_HW(hw_ip);
	pcc = hw->pcc;

	CALL_PCC_OPS(pcc, dump, pcc, PCC_DUMP_FULL);
	CALL_HW_RGBP_OPS(hw, dump, hw_ip->pmio, IS_REG_DUMP_DBG_STATE, IS_REG_DUMP_TO_MLOG);

	if (CALL_HW_RGBP_OPS(hw, is_occurred, status, BIT_MASK(INT_LIC_OVF)))
		CALL_HW_OPS(hw_ip, lic_ovf_ctrl, hw_ip, instance);

	is_debug_unlock();
}

static int pablo_hw_rgbp_check_int(struct is_hw_ip *hw_ip, u32 status)
{
	struct pablo_hw_rgbp *hw = GET_HW(hw_ip);
	u32 hw_fcount = atomic_read(&hw_ip->fcount);
	u32 instance = atomic_read(&hw_ip->instance);
	u32 fs, fr, fe;
	u32 int_status;

	fs = CALL_HW_RGBP_OPS(hw, is_occurred, status, BIT_MASK(INT_FRAME_START)) ?
		     BIT_MASK(INT_FRAME_START) :
		     0;
	fr = CALL_HW_RGBP_OPS(hw, is_occurred, status, BIT_MASK(INT_FRAME_ROW)) ?
		     BIT_MASK(INT_FRAME_ROW) :
		     0;
	fe = CALL_HW_RGBP_OPS(hw, is_occurred, status, BIT_MASK(INT_FRAME_END)) ?
		     BIT_MASK(INT_FRAME_END) :
		     0;

	if (fs && fe)
		mswarn_hw("[F%d] start/end overlapped!!", instance, hw_ip, hw_fcount);

	if ((fs && fr) || (fr && fe))
		mswarn_hw("[F%d] line overlapped!!", instance, hw_ip, hw_fcount);

	int_status = fs | fr | fe;

	if (IS_ENABLED(CONFIG_SW_INTERRUPT_GROUPING)) {
		if (!test_bit(IS_GROUP_OTF_OUTPUT, &hw_ip->group[instance]->state) || fr)
			CALL_HW_OPS(hw_ip, int_grouping_isr, hw_ip, instance, hw_fcount, status);

		return 0;
	}

	msdbg_hw(4, "[F%d] int_status 0x%08x fs 0x%08x fr 0x%08x fe 0x%08x\n", instance, hw_ip,
		hw_fcount, int_status, fs, fr, fe);

	while (int_status) {
		switch (hw->event_state) {
		case RGBP_FS:
			if (fr) {
				is_hw_rgbp_frame_config_lock(hw_ip, instance, hw_fcount, status);
				hw->event_state = RGBP_FR;
				int_status &= ~fr;
				fr = 0;
			} else {
				goto skip_isr_event;
			}
			break;
		case RGBP_FR:
			if (fe) {
				hw->event_state = RGBP_FE;
				is_hw_rgbp_frame_end(hw_ip, instance, hw_fcount, status);
				int_status &= ~fe;
				fe = 0;
			} else {
				goto skip_isr_event;
			}
			break;
		case RGBP_FE:
			if (fs) {
				hw->event_state = RGBP_FS;
				is_hw_rgbp_frame_start(hw_ip, instance, hw_fcount, status);
				int_status &= ~fs;
				fs = 0;
			} else {
				goto skip_isr_event;
			}
			break;
		case RGBP_INIT:
			if (fs) {
				hw->event_state = RGBP_FS;
				is_hw_rgbp_frame_start(hw_ip, instance, hw_fcount, status);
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

static int pablo_hw_rgbp_handler_int(u32 id, void *ctx)
{
	struct is_hw_ip *hw_ip;
	struct pablo_hw_rgbp *hw;
	struct pablo_common_ctrl *pcc;
	u32 instance, hw_fcount, status;
	u32 int_status;

	hw_ip = (struct is_hw_ip *)ctx;
	instance = atomic_read(&hw_ip->instance);
	if (!test_bit(HW_OPEN, &hw_ip->state)) {
		mserr_hw("Invalid INT%d. hw_state 0x%lx", instance, hw_ip, id, hw_ip->state);
		wake_up(&hw_ip->status.wait_queue);
		return 0;
	}

	hw = GET_HW(hw_ip);
	pcc = hw->pcc;
	hw_fcount = atomic_read(&hw_ip->fcount);

	status = CALL_PCC_OPS(pcc, get_int_status, pcc, id, true);

	if (!test_bit(HW_RUN, &hw_ip->state)) {
		mserr_hw("Invalid INT%d. int_status 0x%08x hw_state 0x%lx", instance, hw_ip, id,
				status, hw_ip->state);
		return 0;
	}

	if (!test_bit(HW_CONFIG, &hw_ip->state)) {
		msinfo_hw("Ignore ISR before HW config interrupt status(0x%x)\n", instance, hw_ip,
			status);
		return 0;
	}

	msdbg_hw(2, "[F%d][INT%d] status 0x%08x\n", instance, hw_ip, hw_fcount, id, status);

	if (id == INTR_HWIP1) {
		int_status = pablo_hw_rgbp_check_int(hw_ip, status);
		if (int_status)
			mswarn_hw("[F%d] invalid interrupt: event_state(%ld), int_status(%x)",
				instance, hw_ip, hw_fcount, hw->event_state, int_status);

		if (CALL_HW_RGBP_OPS(hw, is_occurred, status, BIT_MASK(INT_SETTING_DONE)))
			CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, hw_fcount, DEBUG_POINT_SETTING_DONE);

		if (CALL_HW_RGBP_OPS(hw, is_occurred, status, BIT_MASK(INT_ERR0))) {
			int0_err_handler(hw_ip, instance, hw_fcount, status);

			if (CALL_HW_OPS(hw_ip, clear_crc_status, instance, hw_ip) > 0)
				set_bit(IS_SENSOR_ESD_RECOVERY,
					&hw_ip->group[instance]->device->sensor->state);
		}

		if (CALL_HW_RGBP_OPS(hw, is_occurred, status, BIT_MASK(INT_WARN0)))
			int0_warn_handler(hw_ip, instance, hw_fcount, status);

	} else {
		if (CALL_HW_RGBP_OPS(hw, is_occurred, status, BIT_MASK(INT_ERR1))) {
			int1_err_handler(hw_ip, instance, hw_fcount, status);

			if (CALL_HW_OPS(hw_ip, clear_crc_status, instance, hw_ip) > 0)
				set_bit(IS_SENSOR_ESD_RECOVERY,
					&hw_ip->group[instance]->device->sensor->state);
		}
	}

	if (unlikely(hw_rgbp_dbg_is_enabled(RGBP_DBG_S_TRIGGER)))
		_dbg_handler(hw_ip, id, status);

	return 0;
}

static struct pablo_mmio *_pablo_hw_rgbp_pmio_init(struct is_hw_ip *hw_ip)
{
	int ret;
	struct pablo_mmio *pmio;
	struct pmio_config *pcfg;

	pcfg = &hw_ip->pmio_config;

	pcfg->name = "RGBP";
	pcfg->mmio_base = hw_ip->mmio_base;
	pcfg->cache_type = PMIO_CACHE_NONE;
	pcfg->phys_base = hw_ip->regs_start[REG_SETA];

	ret = rgbp_hw_g_pmio_cfg(pcfg);
	if (ret)
		return ERR_PTR(ret);

	pmio = pmio_init(NULL, NULL, pcfg);
	if (IS_ERR(pmio))
		goto err_init;

	return pmio;

err_init:
	return pmio;
}

static void _pablo_hw_rgbp_pmio_deinit(struct is_hw_ip *hw_ip)
{
	struct pablo_mmio *pmio = hw_ip->pmio;

	pablo_free(hw_ip->pmio_config.reg_defaults_raw);
	pmio_exit(pmio);
}

int pablo_hw_rgbp_probe(struct is_hw_ip *hw_ip, struct is_interface *itf,
	struct is_interface_ischain *itfc, int id, const char *name)
{
	struct pablo_mmio *pmio;
	int hw_slot;

	hw_ip->ops  = &pablo_hw_rgbp_ops;

	hw_slot = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_slot_id, id);
	if (!valid_hw_slot_id(hw_slot)) {
		serr_hw("invalid hw_slot (%d)", hw_ip, hw_slot);
		return -EINVAL;
	}

	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler = &pablo_hw_rgbp_handler_int;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].id = INTR_HWIP1;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].valid = true;

	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].handler = &pablo_hw_rgbp_handler_int;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].id = INTR_HWIP2;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].valid = true;

	hw_ip->mmio_base = hw_ip->regs[REG_SETA];

	hw_dbg_info_init(&dbg_info, RGBP_DBG_TYPE_NUM);

	if (!dbg_info) {
		serr_hw("Failed to alloc dbg_info", hw_ip);
		return -ENOMEM;
	}

	pmio = _pablo_hw_rgbp_pmio_init(hw_ip);
	if (IS_ERR(pmio)) {
		serr_hw("Failed to rgbp pmio_init.", hw_ip);
		return -EINVAL;
	}

	hw_ip->pmio = pmio;

	return 0;
}
EXPORT_SYMBOL_GPL(pablo_hw_rgbp_probe);

void pablo_hw_rgbp_remove(struct is_hw_ip *hw_ip)
{
	struct is_interface_ischain *itfc = hw_ip->itfc;
	int id = hw_ip->id;
	int hw_slot = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_slot_id, id);

	hw_dbg_info_free(&dbg_info);

	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].valid = false;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].valid = false;

	_pablo_hw_rgbp_pmio_deinit(hw_ip);
}
EXPORT_SYMBOL_GPL(pablo_hw_rgbp_remove);

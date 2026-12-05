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
#include "pablo-hw-helper.h"
#include "is-err.h"
#include "is-stripe.h"
#include "pablo-hw-itp.h"
#include "pablo-hw-api-itp.h"
#include "pablo-debug.h"
#include "pablo-hw-debug.h"
#include "pablo-json.h"
#include "is-hw-param-debug.h"

#define GET_HW(hw_ip) ((struct pablo_hw_itp *)hw_ip->priv_info)
#define CMP_CONFIG(old, new, f)                                           \
	{                                                                     \
		if (old.f != new->f || is_get_debug_param(IS_DEBUG_PARAM_HW) >= 2)    \
			msinfo_hw("[F:%d] ITP " #f ": %d -> %d", instance, hw_ip, fcount, old.f, \
				new->f);                                                   \
	}

static inline void *get_base(struct is_hw_ip *hw_ip)
{
	return hw_ip->mmio_base;
}

static void is_hw_itp_s_crc(struct is_hw_ip *hw_ip)
{
	u32 seed;

	seed = is_get_debug_param(IS_DEBUG_PARAM_CRC_SEED);
	if (unlikely(seed))
		itp_hw_s_crc(get_base(hw_ip), seed);
}

/* ITP HW DEBUG */
static struct dbg_parser_info itp_dbg_parsers[ITP_DBG_TYPE_NUM] = {
	[ITP_DBG_DUMP_REG] = DBG_CR_DUMP_PARSER,
	[ITP_DBG_DUMP_REG_ONCE] = DBG_CR_DUMP_ONCE_PARSER,
	[ITP_DBG_S2D] = DBG_S2D_PARSER,
	[ITP_DBG_SKIP_DDK] = DBG_SKIP_DDK_PARSER,
	[ITP_DBG_BYPASS] = DBG_BYPASS_PARSER,
};

static struct pablo_hw_dbg_info *dbg_info;

static struct pablo_itp_config conf_default = {
	.drc_bypass = true,
	.magic = SET_CONFIG_MAGIC,
};

static int hw_itp_dbg_set(const char *val)
{
	return hw_dbg_set(val, dbg_info, itp_dbg_parsers, ITP_DBG_TYPE_NUM, "ITP");
}

static int hw_itp_dbg_get(char *buffer, const size_t buf_size)
{
	return hw_dbg_get(buffer, buf_size, dbg_info, itp_dbg_parsers, ITP_DBG_TYPE_NUM, "ITP");
}

static int hw_itp_dbg_usage(char *buffer, const size_t buf_size)
{
	return hw_dbg_usage(buffer, buf_size, itp_dbg_parsers, ITP_DBG_TYPE_NUM,
			    "itp"); /*hw_name : Enter Small Character for Convenience*/
}

static int hw_itp_dbg_is_enabled(int dbg_type)
{
	int ret;

	ret = hw_dbg_is_enabled(dbg_info, ITP_DBG_TYPE_NUM, dbg_type);
	if (ret == -EINVAL) {
		warn("[ITP] Try to Use Invalid DBG Type. DBG Type : %d.", dbg_type);
		return 0;
	}

	return ret;
}

static struct pablo_debug_param debug_itp = {
	.type = IS_DEBUG_PARAM_TYPE_STR,
	.ops.get = hw_itp_dbg_get,
	.ops.set = hw_itp_dbg_set,
	.ops.usage = hw_itp_dbg_usage,
};

module_param_cb(debug_itp, &pablo_debug_param_ops, &debug_itp, 0644);

/* ITP HW OPS */
static int pablo_hw_itp_handler_int0(u32 id, void *context)
{
	struct is_hardware *hardware;
	struct is_hw_ip *hw_ip;
	struct pablo_hw_itp *hw_itp;

	u32 status, instance, hw_fcount, hl = 0, vl = 0;
	u32 f_err;

	hw_ip = (struct is_hw_ip *)context;

	hw_itp = GET_HW(hw_ip);
	hardware = hw_ip->hardware;
	hw_fcount = atomic_read(&hw_ip->fcount);
	instance = atomic_read(&hw_ip->instance);

	if (!test_bit(HW_OPEN, &hw_ip->state)) {
		mserr_hw("invalid interrupt, hw_ip state(0x%lx)", instance, hw_ip, hw_ip->state);
		return 0;
	}

	status = itp_hw_g_int_status(hw_ip->regs[REG_SETA], id, true);
	hw_itp->irq_state[id] = status;

	msdbg_hw(2, "ITP interrupt%d status(0x%x)\n", instance, hw_ip, id, status);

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

	if (itp_hw_is_occurred0(status, INTR0_FRAME_START) &&
		itp_hw_is_occurred0(status, INTR0_FRAME_END))
		mswarn_hw("start/end overlapped!! (0x%x)", instance, hw_ip, status);

	if (itp_hw_is_occurred0(status, INTR0_FRAME_START)) {
		atomic_add(hw_ip->num_buffers, &hw_ip->count.fs);
		CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, hw_fcount, DEBUG_POINT_FRAME_START);
		if (!atomic_read(&hardware->streaming[hardware->sensor_position[instance]]))
			msinfo_hw("[F:%d]F.S\n", instance, hw_ip, hw_fcount);

		CALL_HW_OPS(hw_ip, frame_start, hw_ip, instance);
	}

	if (itp_hw_is_occurred0(status, INTR0_FRAME_END)) {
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

		if (unlikely(hw_itp_dbg_is_enabled(ITP_DBG_S2D)))
			is_debug_s2d(true, "ITP_DBG_S2D");
	}

	f_err = itp_hw_is_occurred0(status, INTR0_ERR);
	if (f_err) {
		msinfo_hw("[F:%d] Ocurred error interrupt%d (%d,%d) status(0x%x)\n", instance,
			hw_ip, hw_fcount, id, hl, vl, status);

		itp_hw_dump(hw_ip->regs[REG_SETA]);
	}

exit:
	return 0;
}

static int pablo_hw_itp_reset(struct is_hw_ip *hw_ip, u32 instance)
{
	msinfo_hw("reset\n", instance, hw_ip);

	if (itp_hw_s_reset(get_base(hw_ip))) {
		mserr_hw("sw reset fail", instance, hw_ip);
		return -ENODEV;
	}

	return 0;
}

static int pablo_hw_itp_wait_idle(struct is_hw_ip *hw_ip, u32 instance)
{
	return itp_hw_wait_idle(get_base(hw_ip));
}

static int __is_hw_itp_reset(struct is_hw_ip *hw_ip, u32 instance)
{
	if (CALL_HWIP_OPS(hw_ip, reset, instance)) {
		mserr_hw("sw reset fail", instance, hw_ip);
		return -ENODEV;
	}

	if (CALL_HWIP_OPS(hw_ip, wait_idle, instance)) {
		mserr_hw("failed to itp_hw_wait_idle", instance, hw_ip);
		return -ENODEV;
	}

	return 0;
}

static void __is_hw_itp_s_common_reg(struct is_hw_ip *hw_ip, u32 instance)
{
	if (!hw_ip) {
		err("hw_ip is NULL");
		return;
	}

	__is_hw_itp_reset(hw_ip, instance);

	itp_hw_s_corex_init(hw_ip->regs[REG_SETA], false);
	itp_hw_s_init(hw_ip->regs[REG_SETA]);
}

static int __nocfi pablo_hw_itp_open(struct is_hw_ip *hw_ip, u32 instance)
{
	int ret = 0;
	struct pablo_hw_itp *hw_itp;

	if (test_bit(HW_OPEN, &hw_ip->state))
		return 0;

	frame_manager_probe(hw_ip->framemgr, "HWITP");
	frame_manager_open(hw_ip->framemgr, IS_MAX_HW_FRAME, false);

	hw_ip->priv_info = pablo_zalloc(sizeof(struct pablo_hw_itp), GFP_KERNEL);
	if (!hw_ip->priv_info) {
		mserr_hw("hw_ip->priv_info(null)", instance, hw_ip);
		ret = -ENOMEM;
		goto err_alloc;
	}

	hw_itp = GET_HW(hw_ip);
	hw_itp->instance = instance;

	hw_itp->rdma_max_cnt = itp_hw_g_rdma_max_cnt();
	hw_itp->wdma_max_cnt = itp_hw_g_wdma_max_cnt();

	hw_itp->rdma = pablo_zalloc(sizeof(struct pablo_common_dma_client) * hw_itp->rdma_max_cnt,
			GFP_KERNEL);
	if (!hw_itp->rdma) {
		mserr_hw("hw_ip->rdma(null)", instance, hw_ip);
		ret = -ENOMEM;
		goto err_dma_alloc;
	}
	hw_itp->wdma = pablo_zalloc(sizeof(struct pablo_common_dma_client) * hw_itp->wdma_max_cnt,
			GFP_KERNEL);
	if (!hw_itp->wdma) {
		mserr_hw("hw_ip->wdma(null)", instance, hw_ip);
		ret = -ENOMEM;
		goto err_dma_alloc;
	}

	atomic_set(&hw_ip->status.Vvalid, V_BLANK);

	set_bit(HW_OPEN, &hw_ip->state);

	msdbg_hw(2, "open: framemgr[%s]", instance, hw_ip, hw_ip->framemgr->name);

	return 0;

err_dma_alloc:
	if (hw_itp->rdma)
		pablo_free(hw_itp->rdma);
	if (hw_itp->wdma)
		pablo_free(hw_itp->rdma);
	pablo_free(hw_ip->priv_info);
	hw_ip->priv_info = NULL;

err_alloc:
	frame_manager_close(hw_ip->framemgr);
	return ret;
}

static int pablo_hw_itp_init(struct is_hw_ip *hw_ip, u32 instance, bool flag, u32 f_type)
{
	int ret;
	struct pablo_hw_itp *hw_itp;
	u32 i;

	hw_itp = GET_HW(hw_ip);
	if (!hw_itp) {
		mserr_hw("hw_itp is null ", instance, hw_ip);
		ret = -ENODATA;
		goto err;
	}

	for (i = 0; i < hw_itp->rdma_max_cnt; i++) {
		ret = itp_hw_rdma_create(&hw_itp->rdma[i], get_base(hw_ip), i);
		if (ret) {
			mserr_hw("itp_hw_rdma_create error[%d]", instance, hw_ip, i);
			return -ENODATA;
		}
	}

	for (i = 0; i < hw_itp->wdma_max_cnt; i++) {
		ret = itp_hw_wdma_create(&hw_itp->wdma[i], get_base(hw_ip), i);
		if (ret) {
			mserr_hw("itp_hw_wdma_create error[%d]", instance, hw_ip, i);
			return -ENODATA;
		}
	}

	set_bit(HW_INIT, &hw_ip->state);
	return 0;

err:
	return ret;
}

static int pablo_hw_itp_deinit(struct is_hw_ip *hw_ip, u32 instance)
{
	return 0;
}

static int pablo_hw_itp_close(struct is_hw_ip *hw_ip, u32 instance)
{
	struct pablo_hw_itp *hw_itp = NULL;

	if (!test_bit(HW_OPEN, &hw_ip->state))
		return 0;

	hw_itp = GET_HW(hw_ip);

	__is_hw_itp_reset(hw_ip, instance);

	pablo_free(hw_itp->rdma);
	pablo_free(hw_itp->wdma);
	pablo_free(hw_ip->priv_info);
	hw_ip->priv_info = NULL;

	frame_manager_close(hw_ip->framemgr);
	clear_bit(HW_OPEN, &hw_ip->state);

	return 0;
}

static int pablo_hw_itp_enable(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map)
{
	struct pablo_hw_itp *hw_itp;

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

	__is_hw_itp_s_common_reg(hw_ip, instance);

	hw_itp = GET_HW(hw_ip);
	memset(&hw_itp->config[instance], 0x0, sizeof(struct pablo_itp_config));
	memset(&hw_itp->param_set[instance], 0x0, sizeof(struct isp_param_set));

	set_bit(HW_RUN, &hw_ip->state);
	msdbg_hw(2, "enable: done\n", instance, hw_ip);

	return 0;
}

static int pablo_hw_itp_disable(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map)
{
	int ret = 0;
	long timetowait;
	struct pablo_hw_itp *hw_itp;
	struct isp_param_set *param_set;

	if (!test_bit_variables(hw_ip->id, &hw_map))
		return 0;

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	msinfo_hw("itp_disable: Vvalid(%d)\n", instance, hw_ip, atomic_read(&hw_ip->status.Vvalid));

	hw_itp = GET_HW(hw_ip);

	timetowait = wait_event_timeout(
		hw_ip->status.wait_queue, !atomic_read(&hw_ip->status.Vvalid), IS_HW_STOP_TIMEOUT);

	if (!timetowait)
		mserr_hw("wait FRAME_END timeout (%ld)", instance, hw_ip, timetowait);

	if (hw_ip->run_rsc_state)
		return 0;

	param_set = &hw_itp->param_set[instance];
	param_set->fcount = 0;

	clear_bit(HW_RUN, &hw_ip->state);
	clear_bit(HW_CONFIG, &hw_ip->state);

	return ret;
}

static int pablo_hw_itp_bypass(struct is_hw_ip *hw_ip, u32 set_id)
{
	itp_hw_s_block_bypass(get_base(hw_ip), set_id);

	return 0;
}

static int pablo_hw_itp_update_block_reg(
	struct is_hw_ip *hw_ip, struct isp_param_set *param_set, u32 instance, u32 set_id)
{
	struct pablo_hw_itp *hw_itp;

	msdbg_hw(4, "%s\n", instance, hw_ip, __func__);

	hw_itp = GET_HW(hw_ip);

	if (hw_itp->instance != instance) {
		msdbg_hw(2, "update_param: hw_ip->instance(%d)\n", instance, hw_ip,
			hw_itp->instance);
		hw_itp->instance = instance;
	}

	pablo_hw_itp_bypass(hw_ip, set_id);

	return 0;
}

static void pablo_hw_itp_update_param(struct is_hw_ip *hw_ip, struct is_param_region *p_region,
	struct isp_param_set *param_set, IS_DECLARE_PMAP(pmap), u32 instance)
{
	struct isp_param *param;

	param = &p_region->isp;
	param_set->instance_id = instance;

	itp_hw_update_param(param, pmap, param_set);
}

static int pablo_hw_itp_set_param(struct is_hw_ip *hw_ip, struct is_region *region,
	IS_DECLARE_PMAP(pmap), u32 instance, ulong hw_map)
{
	struct pablo_hw_itp *hw_itp;

	if (!test_bit_variables(hw_ip->id, &hw_map))
		return 0;

	if (!test_bit(HW_INIT, &hw_ip->state)) {
		mserr_hw("not initialized!!", instance, hw_ip);
		return -EINVAL;
	}

	hw_ip->region[instance] = region;

	hw_itp = GET_HW(hw_ip);
	hw_itp->instance = IS_STREAM_COUNT;

	return 0;
}

static int _pablo_hw_itp_set_rdma(struct is_hw_ip *hw_ip, struct pablo_hw_itp *hw_itp,
	struct isp_param_set *param_set, u32 instance, u32 id, struct is_crop *dma_crop_cfg, u32 set_id)
{
	struct param_dma_input *dma_input;
	dma_addr_t *input_dva;
	u32 cmd;
	int ret;

	if (PABLO_WARN(!hw_ip))
		return -EINVAL;

	if (PABLO_WARN(!hw_itp))
		return -EINVAL;

	if (PABLO_WARN(!param_set))
		return -EINVAL;

	if (itp_hw_g_input_param(param_set, instance, id, &dma_input, &input_dva))
		return -EINVAL;

	if (!input_dva) {
		mserr_hw("failed to get %s address", instance, hw_ip, hw_itp->rdma[id].name);
		return -EINVAL;
	}
	if (!dma_input) {
		mserr_hw("failed to get %s param", instance, hw_ip, hw_itp->rdma[id].name);
		return -EINVAL;
	}

	cmd = dma_input->cmd;

	msdbg_hw(2, "[%s] %s cmd: %d\n", instance, hw_ip,
		__func__, hw_itp->rdma[id].name, cmd);

	itp_hw_s_dma_corex_id(&hw_itp->rdma[id], set_id);

	ret = itp_hw_s_rdma_init(get_base(hw_ip), set_id, &hw_itp->rdma[id],
		dma_input, &param_set->stripe_input, cmd, dma_crop_cfg);
	if (ret) {
		mserr_hw("failed to initialize ITP_RDMA(%d)", instance, hw_ip, id);
		return -EINVAL;
	}

	if (cmd == DMA_INPUT_COMMAND_ENABLE) {
		ret = itp_hw_s_rdma_addr(get_base(hw_ip), &hw_itp->rdma[id], set_id, id, param_set, input_dva);
		if (ret) {
			mserr_hw("failed to set ITP_RDMA[%s] addr", instance, hw_ip, hw_itp->rdma[id].name);
			return -EINVAL;
		}

		ret = itp_hw_s_rdma_act_clnt(get_base(hw_ip), set_id, id);
		if (ret) {
			mserr_hw("failed to set ITP_RDMA[%s] act clnt", instance, hw_ip, hw_itp->rdma[id].name);
			return -EINVAL;
		}
		ret = itp_hw_s_rdma_cluster_enable(get_base(hw_ip), set_id, id);
		if (ret) {
			mserr_hw("failed to set ITP_RDMA[%s] cluster", instance, hw_ip, hw_itp->rdma[id].name);
			return -EINVAL;
		}
	}

	return 0;
}

static int _pablo_hw_itp_set_wdma(struct is_hw_ip *hw_ip, struct pablo_hw_itp *hw_itp,
	struct isp_param_set *param_set, u32 instance, u32 id, u32 set_id)
{
	struct param_dma_output *dma_output;
	struct param_stripe_input *stripe_input;
	dma_addr_t dva_off;
	dma_addr_t *output_dva;
	u32 cmd = 0;
	int ret;

	if (PABLO_WARN(!hw_ip))
		return -EINVAL;

	if (PABLO_WARN(!hw_itp))
		return -EINVAL;

	if (PABLO_WARN(!param_set))
		return -EINVAL;


	if (itp_hw_g_output_param(param_set, instance, id, &dma_output, &output_dva))
		return -EINVAL;

	if (!output_dva) {
		mserr_hw("failed to get %s address", instance, hw_ip, hw_itp->wdma[id].name);
		return -EINVAL;
	}
	if (!dma_output) {
		mserr_hw("failed to get %s param", instance, hw_ip, hw_itp->wdma[id].name);
		return -EINVAL;
	}

	cmd = dma_output->cmd;

	msdbg_hw(2, "[%s] %s cmd: %d\n", instance, hw_ip,
		__func__, hw_itp->wdma[id].name, cmd);

	itp_hw_s_dma_corex_id(&hw_itp->wdma[id], set_id);

	ret = itp_hw_s_wdma_init(&hw_itp->wdma[id], param_set,
					get_base(hw_ip), set_id, cmd);
	if (ret) {
		mserr_hw("failed to initialize ITP_WDMA(%d)", instance, hw_ip, id);
		return -EINVAL;
	}

	if (cmd == DMA_OUTPUT_COMMAND_ENABLE) {
		stripe_input = &param_set->stripe_input;
		if (stripe_input->total_count > 0) {
			dva_off = output_dva[0] +
				PIXELS_TO_BYTES(stripe_input->stripe_roi_start_pos_x[stripe_input->index], 16);
			ret = itp_hw_s_wdma_addr(&hw_itp->wdma[id], &dva_off);
		} else {
			ret = itp_hw_s_wdma_addr(&hw_itp->wdma[id], output_dva);
		}

		if (ret) {
			mserr_hw("failed to set ITP_WDMA[%s] addr", instance, hw_ip, hw_itp->wdma[id].name);
			return -EINVAL;
		}
		itp_hw_s_wdma_act_clnt(get_base(hw_ip), set_id);
		ret = itp_hw_s_wdma_cluster_enable(get_base(hw_ip), set_id, id);
		if (ret) {
			mserr_hw("failed to set ITP_WDMA[%s] cluster", instance, hw_ip, hw_itp->wdma[id].name);
			return -EINVAL;
		}
	}

	return 0;
}

static int pablo_hw_itp_s_modules_regs(struct is_hw_ip *hw_ip, struct isp_param_set *param_set,
		u32 instance, const struct is_frame *frame, u32 set_id,
		struct is_crop *dma_crop_cfg, struct is_crop *bcrop_cfg)
{
	struct pablo_hw_itp *hw_itp;
	struct is_crop byr_crop, yuv_crop;
	struct pablo_itp_config *conf;
	struct itp_cfg cfg;
	u32 grid_step_idx, grid_size_idx;

	msdbg_hw(4, "%s\n", instance, hw_ip, __func__);

	hw_itp = GET_HW(hw_ip);
	if (hw_itp->instance != instance) {
		msdbg_hw(2, "update_param: hw_ip->instance(%d)\n", instance, hw_ip,
			hw_itp->instance);
		hw_itp->instance = instance;
	}

	conf = &hw_itp->config[instance];

	cfg.sensor_calibrated_width = frame->shot->udm.frame_info.sensor_size[0];
	cfg.sensor_calibrated_height = frame->shot->udm.frame_info.sensor_size[1];
	cfg.sensor_crop_x = frame->shot->udm.frame_info.sensor_crop_region[0];
	cfg.sensor_crop_y = frame->shot->udm.frame_info.sensor_crop_region[1];
	cfg.sensor_binning_x = frame->shot->udm.frame_info.sensor_binning[0];
	cfg.sensor_binning_y = frame->shot->udm.frame_info.sensor_binning[1];
	cfg.bcrop_x = frame->shot->udm.frame_info.taa_in_crop_region[0];
	cfg.bcrop_y = frame->shot->udm.frame_info.taa_in_crop_region[1];
	cfg.bcrop_w = frame->shot->udm.frame_info.taa_in_crop_region[2];
	cfg.bcrop_h = frame->shot->udm.frame_info.taa_in_crop_region[3];

	grid_step_idx = conf->drc_idx ? GRID1_STEP_W : GRID0_STEP_W;
	grid_size_idx = conf->drc_idx ? GRID1_SIZE : GRID0_SIZE;
	cfg.grid_step_w = frame->shot->udm.drcGridInfo[grid_step_idx];
	cfg.grid_step_h = frame->shot->udm.drcGridInfo[grid_step_idx + 1];
	cfg.grid_size_w = GRID_SIZE_W(frame->shot->udm.drcGridInfo[grid_size_idx]);
	cfg.grid_size_h = GRID_SIZE_H(frame->shot->udm.drcGridInfo[grid_size_idx]);

	byr_crop.x = param_set->dma_input.bayer_crop_offset_x;
	byr_crop.y = param_set->dma_input.bayer_crop_offset_y;
	byr_crop.w = param_set->dma_input.bayer_crop_width;
	byr_crop.h = param_set->dma_input.bayer_crop_height;

	yuv_crop.x = param_set->dma_output_yuv.dma_crop_offset_x;
	yuv_crop.y = param_set->dma_output_yuv.dma_crop_offset_y;
	yuv_crop.w = param_set->dma_output_yuv.dma_crop_width;
	yuv_crop.h = param_set->dma_output_yuv.dma_crop_height;

	if (param_set->dma_input.cmd)
		itp_hw_s_crop_size(get_base(hw_ip), set_id, ITP_BYR_CROP, param_set,
			byr_crop.x, byr_crop.y, byr_crop.w, byr_crop.h);

	if (param_set->dma_output_yuv.cmd)
		itp_hw_s_crop_size(get_base(hw_ip), set_id, ITP_YUV_CROP, param_set,
			yuv_crop.x, yuv_crop.y, yuv_crop.w, yuv_crop.h);

	itp_hw_s_module_size(get_base(hw_ip), set_id, conf, param_set, &cfg);
	itp_hw_s_drc(get_base(hw_ip), set_id, instance, frame->fcount, conf, param_set, &cfg);
	itp_hw_s_face_region(get_base(hw_ip), set_id, conf, param_set);

	return 0;
}

static int pablo_hw_itp_set_config(struct is_hw_ip *hw_ip, u32 chain_id, u32 instance, u32 fcount, void *conf)
{
	struct pablo_hw_itp *hw_itp;
	struct pablo_itp_config *itp_config = (struct pablo_itp_config *)conf;
	int i;

	if (PABLO_WARN(!conf))
		return -EINVAL;

	hw_itp = GET_HW(hw_ip);

	if (itp_config->magic != SET_CONFIG_MAGIC) {
		mserr_hw("[F:%d] magic error(%d) expected(%d)",
			instance, hw_ip, fcount, itp_config->magic, SET_CONFIG_MAGIC);
		return -EINVAL;
	}

	if (itp_config->drc_idx > MAX_DRC_IDX) {
		mserr_hw("[F:%d] drc index must be %d <= %d",
			instance, hw_ip, fcount, itp_config->drc_idx, MAX_DRC_IDX);
		return -EINVAL;
	}

	if (itp_config->snadd_face_count > SHARP_MAX_FACE_COUNT) {
		mserr_hw("[F:%d] max face count must be %d <= 10",
			instance, hw_ip, fcount, itp_config->snadd_face_count);
		return -EINVAL;
	}

	CMP_CONFIG(hw_itp->config[instance], itp_config, drc_bypass);
	CMP_CONFIG(hw_itp->config[instance], itp_config, drc_idx);
	CMP_CONFIG(hw_itp->config[instance], itp_config, snadd_face_count);
	for (i = 0; i < itp_config->snadd_face_count; i++) {
		CMP_CONFIG(hw_itp->config[instance], itp_config, snadd_face_region_start_x[i]);
		CMP_CONFIG(hw_itp->config[instance], itp_config, snadd_face_region_start_y[i]);
		CMP_CONFIG(hw_itp->config[instance], itp_config, snadd_face_region_end_x[i]);
		CMP_CONFIG(hw_itp->config[instance], itp_config, snadd_face_region_end_y[i]);
	}
	CMP_CONFIG(hw_itp->config[instance], itp_config, stainkiller_radialgain_en);

	memcpy(&hw_itp->config[instance], conf, sizeof(struct pablo_itp_config));
	return 0;
}

static int pablo_hw_itp_shot(struct is_hw_ip *hw_ip, struct is_frame *frame, ulong hw_map)
{
	struct pablo_hw_itp *hw_itp;
	struct is_param_region *param_region;
	struct isp_param_set *param_set;
	struct is_frame *dma_frame;
	struct is_crop dma_crop_cfg, bcrop_cfg;
	struct param_dma_input *pdi;
	struct param_dma_output *pdo;
	dma_addr_t *param_set_dva;
	dma_addr_t *dma_frame_dva;
	u32 fcount, instance;
	u32 cur_idx;
	u32 set_id;
	int ret, i, batch_num;
	struct pablo_itp_config *conf;
	bool do_blk_cfg;
	bool skip = false;
	char *name;
	u32 strip_region_id, strip_region_count;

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

	hw_itp = GET_HW(hw_ip);
	param_set = &hw_itp->param_set[instance];
	param_region = frame->parameter;

	fcount = frame->fcount;
	dma_frame = frame;

	if (hw_ip->internal_fcount[instance] != 0)
		hw_ip->internal_fcount[instance] = 0;

	pablo_hw_itp_update_param(hw_ip, param_region, param_set, frame->pmap, instance);

	/* update crc seed*/
	is_hw_itp_s_crc(hw_ip);

	/* DMA settings */
	cur_idx = frame->cur_buf_index;

	name = __getname();
	if (!name) {
		mserr_hw("Failed to get name buffer", instance, hw_ip);
		return -ENOMEM;
	}

	for (i = 0; i < hw_itp->rdma_max_cnt ; i++) {
		if (itp_hw_g_rdma_param_ptr(i, dma_frame, param_set,
			name, &dma_frame_dva, &pdi, &param_set_dva))
			continue;

		CALL_HW_OPS(hw_ip, dma_cfg, name, hw_ip,
			frame, cur_idx, frame->num_buffers,
			&pdi->cmd, pdi->plane, param_set_dva, dma_frame_dva);
	}

	for (i = 0; i < hw_itp->wdma_max_cnt ; i++) {
		if (itp_hw_g_wdma_param_ptr(i, dma_frame, param_set,
			name, &dma_frame_dva, &pdo, &param_set_dva))
			continue;

		CALL_HW_OPS(hw_ip, dma_cfg, name, hw_ip,
			frame, cur_idx, frame->num_buffers,
			&pdo->cmd, pdo->plane, param_set_dva, dma_frame_dva);
	}
	__putname(name);

	param_set->instance_id = instance;
	param_set->fcount = fcount;
	/* multi-buffer */
	hw_ip->num_buffers = dma_frame->num_buffers;
	batch_num = hw_ip->framemgr->batch_num;
	/* Update only for SW_FRO scenario */
	if (batch_num > 1 && hw_ip->num_buffers == 1) {
		hw_ip->num_buffers |= batch_num << SW_FRO_NUM_SHIFT;
		hw_ip->num_buffers |= cur_idx << CURR_INDEX_SHIFT;
	} else {
		batch_num = 0;
	}

	strip_region_id = param_set->stripe_input.index;
	strip_region_count = param_set->stripe_input.total_count;

	if (IS_ENABLED(CONFIG_SKIP_ISP_SHOT_FOR_MULTI_SHOT)) {
		if (!pablo_is_first_shot(batch_num, cur_idx))
			skip = true;
		if (!pablo_is_first_shot(strip_region_count, strip_region_id))
			skip = true;
		if (!pablo_is_first_shot(param_set->stripe_input.repeat_num, param_set->stripe_input.repeat_idx))
			skip = true;
	}

	set_id = COREX_DIRECT;

	itp_hw_s_core(get_base(hw_ip), set_id, param_set);

	conf = &hw_itp->config[instance];

	do_blk_cfg = CALL_HW_HELPER_OPS(
		hw_ip, set_rta_regs, instance, set_id, skip, frame, NULL);
	if (unlikely(do_blk_cfg)) {
		pablo_hw_itp_update_block_reg(hw_ip, param_set, instance, set_id);
		pablo_hw_itp_set_config(hw_ip, 0, instance, frame->fcount, &conf_default);
	}

	ret = pablo_hw_itp_s_modules_regs(hw_ip, param_set, instance, frame, set_id, &dma_crop_cfg, &bcrop_cfg);
	if (ret) {
		mserr_hw("pablo_hw_itp_s_sub_moudle_regs is fail", instance, hw_ip);
		return ret;
	}

	for (i = 0; i < hw_itp->rdma_max_cnt; i++) {
		ret = _pablo_hw_itp_set_rdma(hw_ip, hw_itp, param_set, instance, i, &dma_crop_cfg, set_id);
		if (ret) {
			mserr_hw("_pablo_hw_itp_set_rdma is fail", instance, hw_ip);
			return ret;
		}
	}

	for (i = 0; i < hw_itp->wdma_max_cnt; i++) {
		ret = _pablo_hw_itp_set_wdma(hw_ip, hw_itp, param_set, instance, i, set_id);
		if (ret) {
			mserr_hw("_pablo_hw_itp_set_wdma is fail", instance, hw_ip);
			return ret;
		}
	}

	CALL_HW_OPS(hw_ip, dbg_trace, hw_ip, fcount, DEBUG_POINT_ADD_TO_CMDQ);

	itp_hw_s_one_shot_enable(get_base(hw_ip));

	if (unlikely(hw_itp_dbg_is_enabled(ITP_DBG_DUMP_REG) ||
		     hw_itp_dbg_is_enabled(ITP_DBG_DUMP_REG_ONCE))) {
		itp_hw_dump(get_base(hw_ip));

		if (hw_itp_dbg_is_enabled(ITP_DBG_DUMP_REG_ONCE))
			dbg_info->en[ITP_DBG_DUMP_REG_ONCE] = 0;
	}

	set_bit(HW_CONFIG, &hw_ip->state);

	return ret;
}

static int pablo_hw_itp_get_meta(struct is_hw_ip *hw_ip, struct is_frame *frame, ulong hw_map)
{
	return 0;
}

static int pablo_hw_itp_get_cap_meta(struct is_hw_ip *hw_ip, ulong hw_map,
	u32 instance, u32 fcount, u32 size, ulong addr)
{
	return 0;
}

static int pablo_hw_itp_frame_ndone(struct is_hw_ip *hw_ip, struct is_frame *frame,
		enum ShotErrorType done_type)
{
	int ret = 0;
	int output_id;

	output_id = IS_HW_CORE_END;
	if (test_bit(hw_ip->id, &frame->core_flag))
		ret = CALL_HW_OPS(hw_ip, frame_done, hw_ip, frame, -1, output_id, done_type, false);

	return ret;
}

static int pablo_hw_itp_load_setfile(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map)
{
	return 0;
}

static int pablo_hw_itp_apply_setfile(struct is_hw_ip *hw_ip, u32 scenario,
	u32 instance, ulong hw_map)
{
	return 0;
}

static int pablo_hw_itp_delete_setfile(struct is_hw_ip *hw_ip, u32 instance, ulong hw_map)
{
	return 0;
}

static int pablo_hw_itp_restore(struct is_hw_ip *hw_ip, u32 fcount)
{
	u32 instance = atomic_read(&hw_ip->instance);

	if (!test_bit(HW_OPEN, &hw_ip->state))
		return -EINVAL;

	__is_hw_itp_s_common_reg(hw_ip, instance);

	return 0;
}

static int pablo_hw_itp_set_regs(struct is_hw_ip *hw_ip, u32 chain_id, u32 instance, u32 fcount,
	struct cr_set *regs, u32 regs_size)
{
	return 0;
}

static int pablo_hw_itp_dump_regs(struct is_hw_ip *hw_ip, u32 instance, u32 fcount, struct cr_set *regs,
			  u32 regs_size, u32 mode)
{
	int ret = 0;

	switch (mode) {
	case IS_REG_DUMP_CR:
		itp_hw_dump(hw_ip->mmio_base);
		break;
	case IS_REG_DUMP_DMA:
		break;
	default:
		ret = -EINVAL;
	}

	return ret;
}

static int pablo_hw_itp_notify_timeout(struct is_hw_ip *hw_ip, u32 instance)
{
	struct pablo_hw_itp *hw_itp = GET_HW(hw_ip);

	if (!hw_itp) {
		mserr_hw("failed to get HW ITP", instance, hw_ip);
		return -ENODEV;
	}

	pablo_hw_itp_dump_regs(hw_ip, instance, 0, NULL, 0, IS_REG_DUMP_CR);

	return 0;
}

static size_t pablo_hw_itp_dump_params(struct is_hw_ip *hw_ip, u32 instance, char *buf, size_t *rem)
{
	struct pablo_hw_itp *hw_itp = GET_HW(hw_ip);
	struct isp_param_set *param;
	size_t buf_size = *rem;
	char *p = buf;

	param = &hw_itp->param_set[instance];

	p = pablo_json_nstr(p, "hw name", hw_ip->name, strlen(hw_ip->name), rem);
	p = pablo_json_uint(p, "hw id", hw_ip->id, rem);

	p = dump_param_otf_input(p, "otf_input", &param->otf_input, rem);
	p = dump_param_otf_output(p, "otf_output", &param->otf_output, rem);
	p = dump_param_dma_input(p, "dma_input", &param->dma_input, rem);
	p = dump_param_dma_input(p, "dma_input_drc", &param->dma_input_drc, rem);
	p = dump_param_dma_output(p, "dma_output_yuv", &param->dma_output_yuv, rem);
	p = dump_param_stripe_input(p, "stripe_input", &param->stripe_input, rem);

	p = pablo_json_uint(p, "instance_id", param->instance_id, rem);
	p = pablo_json_uint(p, "fcount", param->fcount, rem);
	p = pablo_json_bool(p, "reprocessing", param->reprocessing, rem);

	return WRITTEN(buf_size, *rem);
}

const struct is_hw_ip_ops pablo_hw_itp_ops = {
	.open = pablo_hw_itp_open,
	.init = pablo_hw_itp_init,
	.deinit = pablo_hw_itp_deinit,
	.close = pablo_hw_itp_close,
	.enable = pablo_hw_itp_enable,
	.disable = pablo_hw_itp_disable,
	.shot = pablo_hw_itp_shot,
	.set_param = pablo_hw_itp_set_param,
	.get_meta = pablo_hw_itp_get_meta,
	.get_cap_meta = pablo_hw_itp_get_cap_meta,
	.frame_ndone = pablo_hw_itp_frame_ndone,
	.load_setfile = pablo_hw_itp_load_setfile,
	.apply_setfile = pablo_hw_itp_apply_setfile,
	.delete_setfile = pablo_hw_itp_delete_setfile,
	.restore = pablo_hw_itp_restore,
	.set_regs = pablo_hw_itp_set_regs,
	.dump_regs = pablo_hw_itp_dump_regs,
	.set_config = pablo_hw_itp_set_config,
	.notify_timeout = pablo_hw_itp_notify_timeout,
	.reset = pablo_hw_itp_reset,
	.wait_idle = pablo_hw_itp_wait_idle,
	.dump_params = pablo_hw_itp_dump_params,
};

int is_hw_isp_probe(struct is_hw_ip *hw_ip, struct is_interface *itf,
	struct is_interface_ischain *itfc, int id, const char *name)
{
	int hw_slot;

	hw_ip->ops  = &pablo_hw_itp_ops;

	hw_slot = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_slot_id, id);
	if (!valid_hw_slot_id(hw_slot)) {
		serr_hw("invalid hw_slot (%d)", hw_ip, hw_slot);
		return -EINVAL;
	}

	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].handler = &pablo_hw_itp_handler_int0;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].id = INTR_HWIP1;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].valid = true;

/*
 *	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].handler = &pablo_hw_itp_handler_int1;
 *	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].id = INTR_HWIP2;
 *	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].valid = true;
 */
	hw_ip->mmio_base = hw_ip->regs[REG_SETA];

	hw_dbg_info_init(&dbg_info, ITP_DBG_TYPE_NUM);

	if (!dbg_info) {
		serr_hw("Failed to alloc dbg_info", hw_ip);
		return -ENOMEM;
	}

	return 0;
}
EXPORT_SYMBOL_GPL(is_hw_isp_probe);

void is_hw_isp_remove(struct is_hw_ip *hw_ip)
{
	struct is_interface_ischain *itfc = hw_ip->itfc;
	int id = hw_ip->id;
	int hw_slot = CALL_HW_CHAIN_INFO_OPS(hw_ip->hardware, get_hw_slot_id, id);

	hw_dbg_info_free(&dbg_info);

	itfc->itf_ip[hw_slot].handler[INTR_HWIP1].valid = false;
	itfc->itf_ip[hw_slot].handler[INTR_HWIP2].valid = false;
}
EXPORT_SYMBOL_GPL(is_hw_isp_remove);

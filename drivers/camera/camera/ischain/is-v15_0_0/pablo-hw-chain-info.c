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

#include "pablo-hw-chain-info.h"
#include "is-votf-id-table.h"
#include "votf/pablo-votf.h"
#include "is-core.h"
#include "pablo-device-iommu-group.h"

static void *get_rta_info_addr(u32 hw_id, struct is_frame *frame, u32 index)
{
	void *addr;

	switch (hw_id) {
	case DEV_HW_MTNR0:
		addr = (void *)frame->kva_mtnr0_rta_info[index];
		break;
	case DEV_HW_MTNR1:
		addr = (void *)frame->kva_mtnr1_rta_info[index];
		break;
	case DEV_HW_MSNR:
		addr = (void *)frame->kva_msnr_rta_info[index];
		break;
	case DEV_HW_DLFE:
		addr = (void *)frame->kva_mtnr1_rta_info[index];

		/**
		 * DLFE CR_SET layout
		 *
		 * DLFE uses the same buffer of RTA_INFO with MCFP's.
		 * Refer below buffer layout for DLFE.
		 *
		 * MCFP CR_SET buffer {
		 *     struct size_cr_set mtnr;
		 *     struct size_cr_set dlfe;
		 * }
		 */
		if (index == PLANE_INDEX_CR_SET)
			addr += sizeof(struct size_cr_set);
		break;
	case DEV_HW_YPP:
		addr = (void *)frame->kva_yuvp_rta_info[index];
		break;
	case DEV_HW_LME0:
		addr = (void *)frame->kva_lme_rta_info[index];
		break;
	case DEV_HW_MCSC0:
		addr = (void *)frame->kva_mcsc_rta_info[index];
		break;
	case DEV_HW_MLSC0:
	case DEV_HW_MLSC1:
	case DEV_HW_MLSC2:
	case DEV_HW_MLSC3:
		addr = (void *)frame->kva_mlsc_rta_info[index];
		break;
	default:
		err("Invalid hw_id(%d)", hw_id);
		addr = NULL;
		break;
	}

	return addr;
}

static struct size_cr_set *pablo_hw_chain_info_get_cr_set(struct is_hardware *hw, u32 hw_id,
							struct is_frame *frame)
{
	return get_rta_info_addr(hw_id, frame, PLANE_INDEX_CR_SET);
}

static void *pablo_hw_chain_info_get_config(struct is_hardware *hw, u32 hw_id, struct is_frame *frame)
{
	return get_rta_info_addr(hw_id, frame, PLANE_INDEX_CONFIG);
}

static int pablo_hw_chain_info_get_hw_slot_id(struct is_hardware *hw, u32 hw_id)
{
	int slot_id = -1;

	switch (hw_id) {
	case DEV_HW_PAF0:
		slot_id = 0;
		break;
	case DEV_HW_PAF1:
		slot_id = 1;
		break;
	case DEV_HW_PAF2:
		slot_id = 2;
		break;
	case DEV_HW_PAF3:
		slot_id = 3;
		break;
	case DEV_HW_BYRP0:
		slot_id = 4;
		break;
	case DEV_HW_BYRP1:
		slot_id = 5;
		break;
	case DEV_HW_BYRP2:
		slot_id = 6;
		break;
	case DEV_HW_BYRP3:
		slot_id = 7;
		break;
	case DEV_HW_BYRP4:
		slot_id = 8;
		break;
	case DEV_HW_RGBP0:
		slot_id = 9;
		break;
	case DEV_HW_RGBP1:
		slot_id = 10;
		break;
	case DEV_HW_RGBP2:
		slot_id = 11;
		break;
	case DEV_HW_RGBP3:
		slot_id = 12;
		break;
	case DEV_HW_YUVSC0:
		slot_id = 13;
		break;
	case DEV_HW_YUVSC1:
		slot_id = 14;
		break;
	case DEV_HW_YUVSC2:
		slot_id = 15;
		break;
	case DEV_HW_YUVSC3:
		slot_id = 16;
		break;
	case DEV_HW_MLSC0:
		slot_id = 17;
		break;
	case DEV_HW_MLSC1:
		slot_id = 18;
		break;
	case DEV_HW_MLSC2:
		slot_id = 19;
		break;
	case DEV_HW_MLSC3:
		slot_id = 20;
		break;
	case DEV_HW_MTNR0:
		slot_id = 21;
		break;
	case DEV_HW_MTNR1:
		slot_id = 22;
		break;
	case DEV_HW_MSNR:
		slot_id = 23;
		break;
	case DEV_HW_YPP:
		slot_id = 24;
		break;
	case DEV_HW_MCSC0:
		slot_id = 25;
		break;
	default:
		dbg_hw(2, "Invalid hw id(%d)", hw_id);
		break;
	}

	return slot_id;
}

static int pablo_hw_chain_info_get_dynamic_hw_slot(struct is_hardware *hw, u32 hw_id, u32 scenario)
{
	int slot_id;

	slot_id = pablo_hw_chain_info_get_hw_slot_id(hw, hw_id);

	if (scenario == HW_SLOT_SCENARIO_NORMAL)
		return slot_id;

	switch (hw_id) {
	case DEV_HW_BYRP:
	case DEV_HW_RGBP:
		slot_id = HW_SLOT_MAX;
		break;
	default:
		break;
	}

	return slot_id;
}

static struct is_hw_ip *pablo_hw_chain_info_get_hw_ip(struct is_hardware *hw, u32 hw_id)
{
	int hw_slot = pablo_hw_chain_info_get_hw_slot_id(hw, hw_id);

	if (!valid_hw_slot_id(hw_slot)) {
		err("invalid slot (id:%d, slot:%d)", hw_id, hw_slot);
		return NULL;
	}

	return &hw->hw_ip[hw_slot];
}

static void pablo_hw_chain_info_query_cap(struct is_hardware *hw, u32 hw_id, void *cap_data)
{
	switch (hw_id) {
	case DEV_HW_MCSC0:
		{
			struct is_hw_mcsc_cap *cap = (struct is_hw_mcsc_cap *)cap_data;

			cap->hw_ver = HW_SET_VERSION(11, 0, 0, 0);
			cap->max_output = 7;
			cap->max_djag = 1;
			cap->max_cac = 1;
			cap->hwfc = MCSC_CAP_SUPPORT;
			cap->in_otf = MCSC_CAP_SUPPORT;
			cap->in_dma = MCSC_CAP_NOT_SUPPORT;
			cap->out_dma[0] = MCSC_CAP_SUPPORT;
			cap->out_dma[1] = MCSC_CAP_SUPPORT;
			cap->out_dma[2] = MCSC_CAP_SUPPORT;
			cap->out_dma[3] = MCSC_CAP_SUPPORT;
			cap->out_dma[4] = MCSC_CAP_SUPPORT;
			cap->out_dma[5] = MCSC_CAP_NOT_SUPPORT;
			cap->out_dma[6] = MCSC_CAP_SUPPORT;
			cap->out_otf[0] = MCSC_CAP_NOT_SUPPORT;
			cap->out_otf[1] = MCSC_CAP_NOT_SUPPORT;
			cap->out_otf[2] = MCSC_CAP_NOT_SUPPORT;
			cap->out_otf[3] = MCSC_CAP_NOT_SUPPORT;
			cap->out_otf[4] = MCSC_CAP_NOT_SUPPORT;
			cap->out_otf[5] = MCSC_CAP_NOT_SUPPORT;
			cap->out_hwfc[3] = MCSC_CAP_SUPPORT;
			cap->out_hwfc[4] = MCSC_CAP_SUPPORT;
			cap->out_post[0] = MCSC_CAP_SUPPORT;
			cap->out_post[1] = MCSC_CAP_SUPPORT;
			cap->out_post[2] = MCSC_CAP_SUPPORT;
			cap->out_post[3] = MCSC_CAP_NOT_SUPPORT;
			cap->out_post[4] = MCSC_CAP_NOT_SUPPORT;
			cap->out_post[5] = MCSC_CAP_NOT_SUPPORT;
			cap->enable_shared_output = false;
			cap->djag = MCSC_CAP_SUPPORT;
			cap->cac = MCSC_CAP_NOT_SUPPORT;
			cap->ysum = MCSC_CAP_NOT_SUPPORT;
			cap->ds_vra = MCSC_CAP_NOT_SUPPORT;
			cap->smartsc = MCSC_CAP_SUPPORT;
			cap->share_sram = MCSC_CAP_SUPPORT;
		}
		break;
	default:
		break;
	}
}

static struct is_mem *pablo_hw_get_iommu_mem(struct is_hardware *hw, u32 gid, bool cloader)
{
	struct is_core *core = is_get_is_core();
	struct pablo_device_iommu_group *iommu_group;

	if (cloader == true) {
		iommu_group = pablo_iommu_group_get(0);
		return &iommu_group->mem;

	} else {
		return &core->resourcemgr.mem;
	}
}

static bool pablo_hw_check_crta_hw(struct is_hardware *hw, u32 hw_id)
{
	if (!is_debug_support_crta())
		return false;

	switch (hw_id) {
	case DEV_HW_PAF0:
	case DEV_HW_PAF1:
	case DEV_HW_PAF2:
	case DEV_HW_PAF3:
	case DEV_HW_BYRP0:
	case DEV_HW_BYRP1:
	case DEV_HW_BYRP2:
	case DEV_HW_BYRP3:
	case DEV_HW_BYRP4:
		return true;
	default:
		return false;
	}
}

static bool pablo_hw_skip_setfile_load(struct is_hardware *hw, int hw_id)
{

	switch (hw_id) {
	case DEV_HW_MCSC0:
		return 0;
	default:
		return 1;
	}
}

static int pablo_hw_get_pdaf_buf_num(struct is_hardware *hw, int max_target_fps)
{
	if (max_target_fps > 45)
		return 8;
	else
		return 3;
}

static bool pablo_hw_check_mlsc_group(struct is_hardware *hw, int group_id)
{
	switch (group_id) {
	case GROUP_ID_MLSC0:
	case GROUP_ID_MLSC1:
	case GROUP_ID_MLSC2:
	case GROUP_ID_MLSC3:
		return true;
	default:
		return false;
	}
}

static void pablo_hw_make_node_group_size(struct is_hardware *hw,
					  struct camera2_node_group *node_group, u32 curr_w,
					  u32 curr_h, u32 next_w, u32 next_h)
{
	int i;
	struct camera2_node *ldr_node = &node_group->leader;
	struct camera2_node *cap_node;
	struct is_crop *incrop, *otcrop;

	/* Set MAX OTF input size */
	ldr_node->width = next_w;
	ldr_node->height = next_h;

	for (i = 0; i < CAPTURE_NODE_MAX; i++) {
		cap_node = &node_group->capture[i];
		if (!cap_node->request)
			continue;

		cap_node->request = 0;
	}

	if (curr_w == next_w && curr_h == next_h)
		return;

	/* Bcrop size */
	incrop = (struct is_crop *)ldr_node->input.cropRegion;
	incrop->x = incrop->y = 0;
	incrop->w = next_w;
	incrop->h = next_h;

	/* YUVSC output size */
	otcrop = (struct is_crop *)ldr_node->output.cropRegion;
	otcrop->x = otcrop->y = 0;
	otcrop->w = next_w;
	otcrop->h = next_h;
}

static unsigned long pablo_hw_check_shot_hw(struct is_hardware *hw, struct is_frame *frame)
{
	unsigned long shot_hw = 0;

	if (CHK_DVNR_1ST_MODE(frame->shot_ext->tnr_mode))
		set_bit(DEV_HW_MTNR1, &shot_hw);

	return shot_hw;
}

static const struct pablo_hw_chain_info_ops phci_ops = {
	.get_cr_set = pablo_hw_chain_info_get_cr_set,
	.get_config = pablo_hw_chain_info_get_config,
	.get_hw_slot_id = pablo_hw_chain_info_get_hw_slot_id,
	.get_hw_ip = pablo_hw_chain_info_get_hw_ip,
	.query_cap = pablo_hw_chain_info_query_cap,
	.get_ctrl = pablo_hw_cmn_get_ctrl,
	.set_votf_hwfc = NULL,
	.set_votf_reset = NULL,
	.get_iommu_mem = pablo_hw_get_iommu_mem,
	.check_crta_hw = pablo_hw_check_crta_hw,
	.skip_setfile_load = pablo_hw_skip_setfile_load,
	.get_pdaf_buf_num = pablo_hw_get_pdaf_buf_num,
	.get_dynamic_hw_slot = pablo_hw_chain_info_get_dynamic_hw_slot,
	.check_mlsc_group = pablo_hw_check_mlsc_group,
	.make_node_group_size = pablo_hw_make_node_group_size,
	.check_shot_hw = pablo_hw_check_shot_hw,
};

int pablo_hw_chain_info_probe(struct is_hardware *hw)
{
	hw->chain_info_ops = &phci_ops;

	return 0;
}
EXPORT_SYMBOL_GPL(pablo_hw_chain_info_probe);

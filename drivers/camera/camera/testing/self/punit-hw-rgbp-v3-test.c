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

#include <linux/module.h>

#include "punit-test-hw-ip.h"
#include "punit-test-file-io.h"
#include "pablo-framemgr.h"
#include "is-hw.h"
#include "is-core.h"
#include "is-device-ischain.h"

static int pst_set_hw_rgbp(const char *val, const struct kernel_param *kp);
static int pst_get_hw_rgbp(char *buffer, const struct kernel_param *kp);
static const struct kernel_param_ops pablo_param_ops_hw_rgbp = {
	.set = pst_set_hw_rgbp,
	.get = pst_get_hw_rgbp,
};
module_param_cb(test_hw_rgbp, &pablo_param_ops_hw_rgbp, NULL, 0644);

#define NUM_OF_RGBP_PARAM (PARAM_RGBP_SAT - PARAM_RGBP_CONTROL + 1)

static struct is_frame *frame_rgbp;
static u32 rgbp_param[NUM_OF_RGBP_PARAM][PARAMETER_MAX_MEMBER];
static struct is_priv_buf *pb[NUM_OF_RGBP_PARAM];
static struct size_cr_set rgbp_cr_set;

static const struct rgbp_param rgbp_param_preset_grp[] = {
	/* Param set[0]: Default */
	[0].control.cmd = CONTROL_COMMAND_START,
	[0].control.bypass = 0,
	[0].control.strgen = CONTROL_COMMAND_STOP,

	[0].otf_input.cmd = OTF_INPUT_COMMAND_ENABLE,
	[0].otf_input.format = OTF_INPUT_FORMAT_BAYER,
	[0].otf_input.bitwidth = OTF_INPUT_BIT_WIDTH_14BIT,
	[0].otf_input.order = 0,
	[0].otf_input.width = 4032,
	[0].otf_input.height = 3024,
	[0].otf_input.bayer_crop_offset_x = 0,
	[0].otf_input.bayer_crop_offset_y = 0,
	[0].otf_input.bayer_crop_width = 4032,
	[0].otf_input.bayer_crop_height = 3024,
	[0].otf_input.source = 0,
	[0].otf_input.physical_width = 0,
	[0].otf_input.physical_height = 0,
	[0].otf_input.offset_x = 0,
	[0].otf_input.offset_y = 0,

	[0].otf_output.cmd = OTF_OUTPUT_COMMAND_ENABLE,
	[0].otf_output.format = OTF_OUTPUT_FORMAT_YUV422,
	[0].otf_output.bitwidth = OTF_OUTPUT_BIT_WIDTH_12BIT,
	[0].otf_output.order = 0,
	[0].otf_output.width = 4032,
	[0].otf_output.height = 3024,
	[0].otf_output.crop_offset_x = 0,
	[0].otf_output.crop_offset_y = 0,
	[0].otf_output.crop_width = 0,
	[0].otf_output.crop_height = 0,
	[0].otf_output.crop_enable = 0,

	[0].dma_input.cmd = DMA_INPUT_COMMAND_DISABLE,

	[0].hist.cmd = DMA_OUTPUT_COMMAND_DISABLE,

	[0].awb.cmd = DMA_OUTPUT_COMMAND_DISABLE,

	[0].drc.cmd = DMA_OUTPUT_COMMAND_DISABLE,

	[0].sat.cmd = DMA_OUTPUT_COMMAND_DISABLE,
};

static const struct rgbp_param rgbp_param_preset[] = {
	/* Param set: STRGEN */
	[0].control.cmd = CONTROL_COMMAND_START,
	[0].control.bypass = 0,
	[0].control.strgen = CONTROL_COMMAND_START,

	[0].otf_input.cmd = OTF_INPUT_COMMAND_DISABLE,
	[0].otf_input.format = 0,
	[0].otf_input.bitwidth = 0,
	[0].otf_input.order = 0,
	[0].otf_input.width = 4032,
	[0].otf_input.height = 3024,
	[0].otf_input.bayer_crop_offset_x = 0,
	[0].otf_input.bayer_crop_offset_y = 0,
	[0].otf_input.bayer_crop_width = 4032,
	[0].otf_input.bayer_crop_height = 3024,
	[0].otf_input.source = 0,
	[0].otf_input.physical_width = 0,
	[0].otf_input.physical_height = 0,
	[0].otf_input.offset_x = 0,
	[0].otf_input.offset_y = 0,

	[0].otf_output.cmd = OTF_OUTPUT_COMMAND_DISABLE,
	[0].otf_output.format = 0,
	[0].otf_output.bitwidth = 0,
	[0].otf_output.order = 0,
	[0].otf_output.width = 1920,
	[0].otf_output.height = 1080,
	[0].otf_output.crop_offset_x = 0,
	[0].otf_output.crop_offset_y = 0,
	[0].otf_output.crop_width = 0,
	[0].otf_output.crop_height = 0,
	[0].otf_output.crop_enable = 0,

	[0].dma_input.cmd = DMA_INPUT_COMMAND_DISABLE,

	[0].hist.cmd = DMA_OUTPUT_COMMAND_DISABLE,

	[0].awb.cmd = DMA_OUTPUT_COMMAND_DISABLE,

	[0].drc.cmd = DMA_OUTPUT_COMMAND_DISABLE,

	[0].sat.cmd = DMA_OUTPUT_COMMAND_DISABLE,
};

static DECLARE_BITMAP(result, ARRAY_SIZE(rgbp_param_preset));

static void pst_set_size_rgbp(void *in_param, void *out_param)
{
	struct rgbp_param *p = (struct rgbp_param *)rgbp_param;
	struct param_size_byrp2yuvp *in = (struct param_size_byrp2yuvp *)in_param;
	struct param_size_byrp2yuvp *out = (struct param_size_byrp2yuvp *)out_param;

	if (!in || !out)
		return;

	p->otf_input.width = in->w_byrp;
	p->otf_input.height = in->h_byrp;

	p->otf_output.width = out->w_rgbp;
	p->otf_output.height = out->h_rgbp;

	p->dma_input.width = in->w_byrp;
	p->dma_input.height = in->h_byrp;
}

static void pst_set_size_byrp2mlsc(void *in_param, void *out_param)
{
	struct rgbp_param *p = (struct rgbp_param *)rgbp_param;
	struct param_size_byrp2mlsc *in = (struct param_size_byrp2mlsc *)in_param;
	struct param_size_byrp2mlsc *out = (struct param_size_byrp2mlsc *)out_param;

	if (!in || !out)
		return;

	p->otf_input.width = in->w_byrp;
	p->otf_input.height = in->h_byrp;

	p->otf_output.width = out->w_rgbp;
	p->otf_output.height = out->h_rgbp;
}

static enum pst_blob_node pst_get_blob_node_rgbp(u32 idx)
{
	return PST_BLOB_NODE_MAX;
}

static void pst_set_buf_rgbp(struct is_frame *frame, u32 param_idx)
{
	size_t size[IS_MAX_PLANES];
	u32 align = 32;
	u32 block_w = RGBP_COMP_BLOCK_WIDTH;
	u32 block_h = RGBP_COMP_BLOCK_HEIGHT;
	dma_addr_t *dva;

	memset(size, 0x0, sizeof(size));

	switch (PARAM_RGBP_CONTROL + param_idx) {
	case PARAM_RGBP_DMA_INPUT:
		dva = frame->dvaddr_buffer;
		pst_get_size_of_dma_input(&rgbp_param[param_idx], align, block_w, block_h, size);
		break;
	case PARAM_RGBP_HIST:
		dva = frame->dva_rgbp_hist;
		pst_get_size_of_dma_output(&rgbp_param[param_idx], align, size);
		break;
	case PARAM_RGBP_AWB:
		dva = frame->dva_rgbp_awb;
		pst_get_size_of_dma_output(&rgbp_param[param_idx], align, size);
		break;
	case PARAM_RGBP_DRC:
		dva = frame->dva_rgbp_drc;
		pst_get_size_of_dma_output(&rgbp_param[param_idx], align, size);
		break;
	case PARAM_RGBP_SAT:
		dva = frame->dva_rgbp_sat;
		pst_get_size_of_dma_output(&rgbp_param[param_idx], align, size);
		break;
	case PARAM_RGBP_CONTROL:
	case PARAM_RGBP_OTF_INPUT:
	case PARAM_RGBP_OTF_OUTPUT:
		return;
	default:
		pr_err("%s: invalid param_idx(%d)", __func__, param_idx);
		return;
	}

	if (size[0]) {
		pb[param_idx] = pst_set_dva(frame, dva, size, GROUP_ID_RGBP);
		pst_blob_inject(pst_get_blob_node_rgbp(param_idx), pb[param_idx]);
	}
}

static void pst_init_param_rgbp(unsigned int index, enum pst_hw_ip_type type)
{
	int i = 0;
	const struct rgbp_param *preset;

	if (type == PST_HW_IP_SINGLE)
		preset = rgbp_param_preset;
	else
		preset = rgbp_param_preset_grp;

	memcpy(rgbp_param[i++], (u32 *)&preset[index].control, PARAMETER_MAX_SIZE);
	memcpy(rgbp_param[i++], (u32 *)&preset[index].otf_input, PARAMETER_MAX_SIZE);
	memcpy(rgbp_param[i++], (u32 *)&preset[index].otf_output, PARAMETER_MAX_SIZE);
	memcpy(rgbp_param[i++], (u32 *)&preset[index].dma_input, PARAMETER_MAX_SIZE);
	memcpy(rgbp_param[i++], (u32 *)&preset[index].hist, PARAMETER_MAX_SIZE);
	memcpy(rgbp_param[i++], (u32 *)&preset[index].awb, PARAMETER_MAX_SIZE);
	memcpy(rgbp_param[i++], (u32 *)&preset[index].drc, PARAMETER_MAX_SIZE);
	memcpy(rgbp_param[i++], (u32 *)&preset[index].sat, PARAMETER_MAX_SIZE);
}

static void pst_set_param_rgbp(struct is_frame *frame)
{
	int i = 0;

	for (i = 0; i < NUM_OF_RGBP_PARAM; i++) {
		pst_set_param(frame, rgbp_param[i], PARAM_RGBP_CONTROL + i);
		pst_set_buf_rgbp(frame, i);
	}
}

static void pst_clr_param_rgbp(struct is_frame *frame)
{
	int i;

	for (i = 0; i < NUM_OF_RGBP_PARAM; i++) {
		if (!pb[i])
			continue;

		pst_blob_dump(pst_get_blob_node_rgbp(i), pb[i]);

		pst_clr_dva(pb[i]);
		pb[i] = NULL;
	}
}

static const struct pst_callback_ops pst_cb_rgbp = {
	.init_param = pst_init_param_rgbp,
	.set_param = pst_set_param_rgbp,
	.clr_param = pst_clr_param_rgbp,
	.set_size = pst_set_size_rgbp,
	.set_byrp2mlsc = pst_set_size_byrp2mlsc,
};

const struct pst_callback_ops *pst_get_hw_rgbp_cb(void)
{
	return &pst_cb_rgbp;
}

static int pst_set_hw_rgbp(const char *val, const struct kernel_param *kp)
{
	return pst_set_hw_ip(val, DEV_HW_RGBP, frame_rgbp, rgbp_param, &rgbp_cr_set,
			     ARRAY_SIZE(rgbp_param_preset), result, &pst_cb_rgbp);
}

static int pst_get_hw_rgbp(char *buffer, const struct kernel_param *kp)
{
	int ret;

	ret = pst_get_hw_ip(buffer, "RGBP", ARRAY_SIZE(rgbp_param_preset), result);

	return ret;
}

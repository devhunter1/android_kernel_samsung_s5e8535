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

#include <linux/module.h>

#include "punit-test-hw-ip.h"
#include "punit-test-file-io.h"
#include "pablo-framemgr.h"
#include "is-hw.h"

static int pst_set_hw_yuvsc(const char *val, const struct kernel_param *kp);
static int pst_get_hw_yuvsc(char *buffer, const struct kernel_param *kp);
static const struct kernel_param_ops pablo_param_ops_hw_yuvsc = {
	.set = pst_set_hw_yuvsc,
	.get = pst_get_hw_yuvsc,
};
module_param_cb(test_hw_yuvsc, &pablo_param_ops_hw_yuvsc, NULL, 0644);

#if IS_ENABLED(CONFIG_PABLO_V15_0_0)
#define NUM_OF_YUVSC_PARAM (PARAM_YUVSC_DMA_OUTPUT - PARAM_YUVSC_CONTROL + 1)
#else
#define NUM_OF_YUVSC_PARAM (PARAM_YUVSC_OTF_OUTPUT - PARAM_YUVSC_CONTROL + 1)
#endif

static struct is_frame *frame_yuvsc;
static u32 yuvsc_param[NUM_OF_YUVSC_PARAM][PARAMETER_MAX_MEMBER];
static struct is_priv_buf *pb[NUM_OF_YUVSC_PARAM];
static struct size_cr_set yuvsc_cr_set;

static const struct yuvsc_param yuvsc_param_preset_grp[] = {
	/* Param set[0]: Default */
	[0].control.cmd = CONTROL_COMMAND_START,
	[0].control.bypass = 0,
	[0].control.strgen = CONTROL_COMMAND_STOP,

	[0].otf_input.cmd = OTF_INPUT_COMMAND_ENABLE,
	[0].otf_input.format = OTF_INPUT_FORMAT_YUV422,
	[0].otf_input.bitwidth = OTF_INPUT_BIT_WIDTH_12BIT,
	[0].otf_input.order = 0,
#if !IS_ENABLED(CONFIG_PABLO_PRE_DEVELOP)
	[0].otf_input.width = 4032,
	[0].otf_input.height = 3024,
#else
	[0].otf_input.width = 320,
	[0].otf_input.height = 240,
#endif
	[0].otf_input.bayer_crop_offset_x = 0,
	[0].otf_input.bayer_crop_offset_y = 0,
	[0].otf_input.bayer_crop_width = 0,
	[0].otf_input.bayer_crop_height = 0,
	[0].otf_input.source = 0,
	[0].otf_input.physical_width = 0,
	[0].otf_input.physical_height = 0,
	[0].otf_input.offset_x = 0,
	[0].otf_input.offset_y = 0,

	[0].otf_output.cmd = OTF_OUTPUT_COMMAND_ENABLE,
	[0].otf_output.format = OTF_OUTPUT_FORMAT_YUV422,
	[0].otf_output.bitwidth = OTF_OUTPUT_BIT_WIDTH_12BIT,
	[0].otf_output.order = 0,
#if !IS_ENABLED(CONFIG_PABLO_PRE_DEVELOP)
	[0].otf_output.width = 4032,
	[0].otf_output.height = 3024,
#else
	[0].otf_output.width = 320,
	[0].otf_output.height = 240,
#endif
	[0].otf_output.crop_offset_x = 0,
	[0].otf_output.crop_offset_y = 0,
	[0].otf_output.crop_width = 0,
	[0].otf_output.crop_height = 0,
	[0].otf_output.crop_enable = 0,

#if IS_ENABLED(CONFIG_PABLO_V15_0_0)
	[0].dma_input_cmap.cmd = DMA_INPUT_COMMAND_DISABLE,
	[0].dma_input_cmap.format = DMA_INOUT_FORMAT_YUV420,
	[0].dma_input_cmap.bitwidth = DMA_INOUT_FORMAT_YUV420,
	[0].dma_input_cmap.order = DMA_INOUT_ORDER_CbCr,
	[0].dma_input_cmap.plane = DMA_INOUT_PLANE_2,
	[0].dma_input_cmap.width = 4032,
	[0].dma_input_cmap.height = 3024,
	[0].dma_input_cmap.dma_crop_offset = 0,
	[0].dma_input_cmap.dma_crop_width = 4032,
	[0].dma_input_cmap.dma_crop_height = 3024,
	[0].dma_input_cmap.msb = DMA_INOUT_BIT_WIDTH_10BIT-1,
	[0].dma_input_cmap.sbwc_type = DMA_INPUT_SBWC_DISABLE,
	[0].dma_input_cmap.sbwc_quality_control = 0,
	[0].dma_input_cmap.lossy_quality_factor = { 0, 0, 0 },

	[0].dma_output_dirty.cmd = DMA_OUTPUT_COMMAND_DISABLE,
	[0].dma_output_dirty.format = DMA_INOUT_FORMAT_YUV420,
	[0].dma_output_dirty.bitwidth = DMA_INOUT_FORMAT_YUV420,
	[0].dma_output_dirty.order = DMA_INOUT_ORDER_CbCr,
	[0].dma_output_dirty.plane = DMA_INOUT_PLANE_2,
	[0].dma_output_dirty.width = 4032,
	[0].dma_output_dirty.height = 3024,
	[0].dma_output_dirty.dma_crop_offset_x = 0,
	[0].dma_output_dirty.dma_crop_offset_y = 0,
	[0].dma_output_dirty.dma_crop_width = 4032,
	[0].dma_output_dirty.dma_crop_height = 3024,
	[0].dma_output_dirty.crop_enable = 0,
	[0].dma_output_dirty.msb = DMA_INOUT_BIT_WIDTH_10BIT-1,
	[0].dma_output_dirty.sbwc_type = DMA_OUTPUT_SBWC_DISABLE,
	[0].dma_output_dirty.sbwc_quality_control = 0,
	[0].dma_output_dirty.lossy_quality_factor = { 0, 0, 0 },
#endif
};

static const struct yuvsc_param yuvsc_param_preset[] = {
	[0].control.cmd = CONTROL_COMMAND_START,
	[0].control.bypass = 0,
	[0].control.strgen = CONTROL_COMMAND_START,

	[0].otf_input.cmd = OTF_INPUT_COMMAND_DISABLE,
	[0].otf_input.format = 0,
	[0].otf_input.bitwidth = 0,
	[0].otf_input.order = 0,
#if !IS_ENABLED(CONFIG_PABLO_PRE_DEVELOP)
	[0].otf_input.width = 1920,
	[0].otf_input.height = 1440,
#else
	[0].otf_input.width = 320,
	[0].otf_input.height = 240,
#endif
	[0].otf_input.bayer_crop_offset_x = 0,
	[0].otf_input.bayer_crop_offset_y = 0,
	[0].otf_input.bayer_crop_width = 0,
	[0].otf_input.bayer_crop_height = 0,
	[0].otf_input.source = 0,
	[0].otf_input.physical_width = 0,
	[0].otf_input.physical_height = 0,
	[0].otf_input.offset_x = 0,
	[0].otf_input.offset_y = 0,

	[0].otf_output.cmd = OTF_OUTPUT_COMMAND_DISABLE,
	[0].otf_output.format = 0,
	[0].otf_output.bitwidth = 0,
	[0].otf_output.order = 0,
#if !IS_ENABLED(CONFIG_PABLO_PRE_DEVELOP)
	[0].otf_output.width = 1920,
	[0].otf_output.height = 1440,
#else
	[0].otf_output.width = 320,
	[0].otf_output.height = 240,
#endif
	[0].otf_output.crop_offset_x = 0,
	[0].otf_output.crop_offset_y = 0,
	[0].otf_output.crop_width = 0,
	[0].otf_output.crop_height = 0,
	[0].otf_output.crop_enable = 0,

#if IS_ENABLED(CONFIG_PABLO_V15_0_0)
	[0].dma_input_cmap.cmd = DMA_INPUT_COMMAND_DISABLE,
	[0].dma_input_cmap.format = DMA_INOUT_FORMAT_YUV420,
	[0].dma_input_cmap.bitwidth = DMA_INOUT_FORMAT_YUV420,
	[0].dma_input_cmap.order = DMA_INOUT_ORDER_CbCr,
	[0].dma_input_cmap.plane = DMA_INOUT_PLANE_2,
	[0].dma_input_cmap.width = 4032,
	[0].dma_input_cmap.height = 3024,
	[0].dma_input_cmap.dma_crop_offset = 0,
	[0].dma_input_cmap.dma_crop_width = 4032,
	[0].dma_input_cmap.dma_crop_height = 3024,
	[0].dma_input_cmap.msb = DMA_INOUT_BIT_WIDTH_10BIT-1,
	[0].dma_input_cmap.sbwc_type = DMA_INPUT_SBWC_DISABLE,
	[0].dma_input_cmap.sbwc_quality_control = 0,
	[0].dma_input_cmap.lossy_quality_factor = { 0, 0, 0 },

	[0].dma_output_dirty.cmd = DMA_OUTPUT_COMMAND_DISABLE,
	[0].dma_output_dirty.format = DMA_INOUT_FORMAT_YUV420,
	[0].dma_output_dirty.bitwidth = DMA_INOUT_FORMAT_YUV420,
	[0].dma_output_dirty.order = DMA_INOUT_ORDER_CbCr,
	[0].dma_output_dirty.plane = DMA_INOUT_PLANE_2,
	[0].dma_output_dirty.width = 4032,
	[0].dma_output_dirty.height = 3024,
	[0].dma_output_dirty.dma_crop_offset_x = 0,
	[0].dma_output_dirty.dma_crop_offset_y = 0,
	[0].dma_output_dirty.dma_crop_width = 4032,
	[0].dma_output_dirty.dma_crop_height = 3024,
	[0].dma_output_dirty.crop_enable = 0,
	[0].dma_output_dirty.msb = DMA_INOUT_BIT_WIDTH_10BIT-1,
	[0].dma_output_dirty.sbwc_type = DMA_OUTPUT_SBWC_DISABLE,
	[0].dma_output_dirty.sbwc_quality_control = 0,
	[0].dma_output_dirty.lossy_quality_factor = { 0, 0, 0 },
#endif

	[1].control.cmd = CONTROL_COMMAND_START,
	[1].control.bypass = 0,
	[1].control.strgen = CONTROL_COMMAND_START,

	[1].otf_input.cmd = OTF_INPUT_COMMAND_DISABLE,
	[1].otf_input.format = 0,
	[1].otf_input.bitwidth = 0,
	[1].otf_input.order = 0,
#if !IS_ENABLED(CONFIG_PABLO_PRE_DEVELOP)
	[1].otf_input.width = 2880,
	[1].otf_input.height = 2160,
#else
	[1].otf_input.width = 480,
	[1].otf_input.height = 360,
#endif
	[1].otf_input.bayer_crop_offset_x = 0,
	[1].otf_input.bayer_crop_offset_y = 0,
	[1].otf_input.bayer_crop_width = 0,
	[1].otf_input.bayer_crop_height = 0,
	[1].otf_input.source = 0,
	[1].otf_input.physical_width = 0,
	[1].otf_input.physical_height = 0,
	[1].otf_input.offset_x = 0,
	[1].otf_input.offset_y = 0,

	[1].otf_output.cmd = OTF_OUTPUT_COMMAND_DISABLE,
	[1].otf_output.format = 0,
	[1].otf_output.bitwidth = 0,
	[1].otf_output.order = 0,
#if !IS_ENABLED(CONFIG_PABLO_PRE_DEVELOP)
	[1].otf_output.width = 1920,
	[1].otf_output.height = 1440,
#else
	[1].otf_output.width = 320,
	[1].otf_output.height = 240,
#endif
	[1].otf_output.crop_offset_x = 0,
	[1].otf_output.crop_offset_y = 0,
	[1].otf_output.crop_width = 0,
	[1].otf_output.crop_height = 0,
	[1].otf_output.crop_enable = 0,

#if IS_ENABLED(CONFIG_PABLO_V15_0_0)
	[1].dma_input_cmap.cmd = DMA_INPUT_COMMAND_DISABLE,
	[1].dma_input_cmap.format = DMA_INOUT_FORMAT_YUV420,
	[1].dma_input_cmap.bitwidth = DMA_INOUT_FORMAT_YUV420,
	[1].dma_input_cmap.order = DMA_INOUT_ORDER_CbCr,
	[1].dma_input_cmap.plane = DMA_INOUT_PLANE_2,
	[1].dma_input_cmap.width = 4032,
	[1].dma_input_cmap.height = 3024,
	[1].dma_input_cmap.dma_crop_offset = 0,
	[1].dma_input_cmap.dma_crop_width = 4032,
	[1].dma_input_cmap.dma_crop_height = 3024,
	[1].dma_input_cmap.msb = DMA_INOUT_BIT_WIDTH_10BIT-1,
	[1].dma_input_cmap.sbwc_type = DMA_INPUT_SBWC_DISABLE,
	[1].dma_input_cmap.sbwc_quality_control = 0,
	[1].dma_input_cmap.lossy_quality_factor = { 0, 0, 0 },

	[1].dma_output_dirty.cmd = DMA_OUTPUT_COMMAND_DISABLE,
	[1].dma_output_dirty.format = DMA_INOUT_FORMAT_YUV420,
	[1].dma_output_dirty.bitwidth = DMA_INOUT_FORMAT_YUV420,
	[1].dma_output_dirty.order = DMA_INOUT_ORDER_CbCr,
	[1].dma_output_dirty.plane = DMA_INOUT_PLANE_2,
	[1].dma_output_dirty.width = 4032,
	[1].dma_output_dirty.height = 3024,
	[1].dma_output_dirty.dma_crop_offset_x = 0,
	[1].dma_output_dirty.dma_crop_offset_y = 0,
	[1].dma_output_dirty.dma_crop_width = 4032,
	[1].dma_output_dirty.dma_crop_height = 3024,
	[1].dma_output_dirty.crop_enable = 0,
	[1].dma_output_dirty.msb = DMA_INOUT_BIT_WIDTH_10BIT-1,
	[1].dma_output_dirty.sbwc_type = DMA_OUTPUT_SBWC_DISABLE,
	[1].dma_output_dirty.sbwc_quality_control = 0,
	[1].dma_output_dirty.lossy_quality_factor = { 0, 0, 0 },
#endif

	[2].control.cmd = CONTROL_COMMAND_START,
	[2].control.bypass = 0,
	[2].control.strgen = CONTROL_COMMAND_START,

	[2].otf_input.cmd = OTF_INPUT_COMMAND_DISABLE,
	[2].otf_input.format = 0,
	[2].otf_input.bitwidth = 0,
	[2].otf_input.order = 0,
#if !IS_ENABLED(CONFIG_PABLO_PRE_DEVELOP)
	[2].otf_input.width = 1920,
	[2].otf_input.height = 1440,
#else
	[2].otf_input.width = 320,
	[2].otf_input.height = 240,
#endif
	[2].otf_input.bayer_crop_offset_x = 0,
	[2].otf_input.bayer_crop_offset_y = 0,
	[2].otf_input.bayer_crop_width = 0,
	[2].otf_input.bayer_crop_height = 0,
	[2].otf_input.source = 0,
	[2].otf_input.physical_width = 0,
	[2].otf_input.physical_height = 0,
	[2].otf_input.offset_x = 0,
	[2].otf_input.offset_y = 0,

	[2].otf_output.cmd = OTF_OUTPUT_COMMAND_DISABLE,
	[2].otf_output.format = 0,
	[2].otf_output.bitwidth = 0,
	[2].otf_output.order = 0,
#if !IS_ENABLED(CONFIG_PABLO_PRE_DEVELOP)
	[2].otf_output.width = 2880,
	[2].otf_output.height = 2160,
#else
	[2].otf_output.width = 480,
	[2].otf_output.height = 360,
#endif
	[2].otf_output.crop_offset_x = 0,
	[2].otf_output.crop_offset_y = 0,
	[2].otf_output.crop_width = 0,
	[2].otf_output.crop_height = 0,
	[2].otf_output.crop_enable = 0,

#if IS_ENABLED(CONFIG_PABLO_V15_0_0)
	[2].dma_input_cmap.cmd = DMA_INPUT_COMMAND_DISABLE,
	[2].dma_input_cmap.format = DMA_INOUT_FORMAT_YUV420,
	[2].dma_input_cmap.bitwidth = DMA_INOUT_FORMAT_YUV420,
	[2].dma_input_cmap.order = DMA_INOUT_ORDER_CbCr,
	[2].dma_input_cmap.plane = DMA_INOUT_PLANE_2,
	[2].dma_input_cmap.width = 4032,
	[2].dma_input_cmap.height = 3024,
	[2].dma_input_cmap.dma_crop_offset = 0,
	[2].dma_input_cmap.dma_crop_width = 4032,
	[2].dma_input_cmap.dma_crop_height = 3024,
	[2].dma_input_cmap.msb = DMA_INOUT_BIT_WIDTH_10BIT-1,
	[2].dma_input_cmap.sbwc_type = DMA_INPUT_SBWC_DISABLE,
	[2].dma_input_cmap.sbwc_quality_control = 0,
	[2].dma_input_cmap.lossy_quality_factor = { 0, 0, 0 },

	[2].dma_output_dirty.cmd = DMA_OUTPUT_COMMAND_DISABLE,
	[2].dma_output_dirty.format = DMA_INOUT_FORMAT_YUV420,
	[2].dma_output_dirty.bitwidth = DMA_INOUT_FORMAT_YUV420,
	[2].dma_output_dirty.order = DMA_INOUT_ORDER_CbCr,
	[2].dma_output_dirty.plane = DMA_INOUT_PLANE_2,
	[2].dma_output_dirty.width = 4032,
	[2].dma_output_dirty.height = 3024,
	[2].dma_output_dirty.dma_crop_offset_x = 0,
	[2].dma_output_dirty.dma_crop_offset_y = 0,
	[2].dma_output_dirty.dma_crop_width = 4032,
	[2].dma_output_dirty.dma_crop_height = 3024,
	[2].dma_output_dirty.crop_enable = 0,
	[2].dma_output_dirty.msb = DMA_INOUT_BIT_WIDTH_10BIT-1,
	[2].dma_output_dirty.sbwc_type = DMA_OUTPUT_SBWC_DISABLE,
	[2].dma_output_dirty.sbwc_quality_control = 0,
	[2].dma_output_dirty.lossy_quality_factor = { 0, 0, 0 },
#endif

	[3].control.cmd = CONTROL_COMMAND_START,
	[3].control.bypass = 0,
	[3].control.strgen = CONTROL_COMMAND_START,

	[3].otf_input.cmd = OTF_INPUT_COMMAND_DISABLE,
	[3].otf_input.format = 0,
	[3].otf_input.bitwidth = 0,
	[3].otf_input.order = 0,
#if !IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
	[3].otf_input.width = 1920,
	[3].otf_input.height = 1440,
#else
	[3].otf_input.width = 320,
	[3].otf_input.height = 240,
#endif
	[3].otf_input.bayer_crop_offset_x = 0,
	[3].otf_input.bayer_crop_offset_y = 0,
	[3].otf_input.bayer_crop_width = 0,
	[3].otf_input.bayer_crop_height = 0,
	[3].otf_input.source = 0,
	[3].otf_input.physical_width = 0,
	[3].otf_input.physical_height = 0,
	[3].otf_input.offset_x = 0,
	[3].otf_input.offset_y = 0,

	[3].otf_output.cmd = OTF_OUTPUT_COMMAND_DISABLE,
	[3].otf_output.format = 0,
	[3].otf_output.bitwidth = 0,
	[3].otf_output.order = 0,
#if !IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
	[3].otf_output.width = 2880,
	[3].otf_output.height = 2160,
#else
	[3].otf_output.width = 480,
	[3].otf_output.height = 360,
#endif
	[3].otf_output.crop_offset_x = 0,
	[3].otf_output.crop_offset_y = 0,
	[3].otf_output.crop_width = 0,
	[3].otf_output.crop_height = 0,
	[3].otf_output.crop_enable = 0,

#if IS_ENABLED(CONFIG_PABLO_V15_0_0)
	[3].dma_input_cmap.cmd = DMA_INPUT_COMMAND_DISABLE,
	[3].dma_input_cmap.format = DMA_INOUT_FORMAT_YUV420,
	[3].dma_input_cmap.bitwidth = DMA_INOUT_FORMAT_YUV420,
	[3].dma_input_cmap.order = DMA_INOUT_ORDER_CbCr,
	[3].dma_input_cmap.plane = DMA_INOUT_PLANE_2,
	[3].dma_input_cmap.width = 4032,
	[3].dma_input_cmap.height = 3024,
	[3].dma_input_cmap.dma_crop_offset = 0,
	[3].dma_input_cmap.dma_crop_width = 4032,
	[3].dma_input_cmap.dma_crop_height = 3024,
	[3].dma_input_cmap.msb = DMA_INOUT_BIT_WIDTH_10BIT-1,
	[3].dma_input_cmap.sbwc_type = DMA_INPUT_SBWC_DISABLE,
	[3].dma_input_cmap.sbwc_quality_control = 0,
	[3].dma_input_cmap.lossy_quality_factor = { 0, 0, 0 },

	[3].dma_output_dirty.cmd = DMA_OUTPUT_COMMAND_DISABLE,
	[3].dma_output_dirty.format = DMA_INOUT_FORMAT_YUV420,
	[3].dma_output_dirty.bitwidth = DMA_INOUT_FORMAT_YUV420,
	[3].dma_output_dirty.order = DMA_INOUT_ORDER_CbCr,
	[3].dma_output_dirty.plane = DMA_INOUT_PLANE_2,
	[3].dma_output_dirty.width = 4032,
	[3].dma_output_dirty.height = 3024,
	[3].dma_output_dirty.dma_crop_offset_x = 0,
	[3].dma_output_dirty.dma_crop_offset_y = 0,
	[3].dma_output_dirty.dma_crop_width = 4032,
	[3].dma_output_dirty.dma_crop_height = 3024,
	[3].dma_output_dirty.crop_enable = 0,
	[3].dma_output_dirty.msb = DMA_INOUT_BIT_WIDTH_10BIT-1,
	[3].dma_output_dirty.sbwc_type = DMA_OUTPUT_SBWC_DISABLE,
	[3].dma_output_dirty.sbwc_quality_control = 0,
	[3].dma_output_dirty.lossy_quality_factor = { 0, 0, 0 },
#endif

	[4].control.cmd = CONTROL_COMMAND_START,
	[4].control.bypass = 0,
	[4].control.strgen = CONTROL_COMMAND_START,

	[4].otf_input.cmd = OTF_INPUT_COMMAND_DISABLE,
	[4].otf_input.format = 0,
	[4].otf_input.bitwidth = 0,
	[4].otf_input.order = 0,
#if !IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
	[4].otf_input.width = 1920,
	[4].otf_input.height = 1440,
#else
	[4].otf_input.width = 320,
	[4].otf_input.height = 240,
#endif
	[4].otf_input.bayer_crop_offset_x = 0,
	[4].otf_input.bayer_crop_offset_y = 0,
	[4].otf_input.bayer_crop_width = 0,
	[4].otf_input.bayer_crop_height = 0,
	[4].otf_input.source = 0,
	[4].otf_input.physical_width = 0,
	[4].otf_input.physical_height = 0,
	[4].otf_input.offset_x = 0,
	[4].otf_input.offset_y = 0,

	[4].otf_output.cmd = OTF_OUTPUT_COMMAND_DISABLE,
	[4].otf_output.format = 0,
	[4].otf_output.bitwidth = 0,
	[4].otf_output.order = 0,
#if !IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
	[4].otf_output.width = 2880,
	[4].otf_output.height = 2160,
#else
	[4].otf_output.width = 480,
	[4].otf_output.height = 360,
#endif
	[4].otf_output.crop_offset_x = 0,
	[4].otf_output.crop_offset_y = 0,
	[4].otf_output.crop_width = 0,
	[4].otf_output.crop_height = 0,
	[4].otf_output.crop_enable = 0,

#if IS_ENABLED(CONFIG_PABLO_V15_0_0)
	[4].dma_input_cmap.cmd = DMA_INPUT_COMMAND_DISABLE,
	[4].dma_input_cmap.format = DMA_INOUT_FORMAT_YUV420,
	[4].dma_input_cmap.bitwidth = DMA_INOUT_FORMAT_YUV420,
	[4].dma_input_cmap.order = DMA_INOUT_ORDER_CbCr,
	[4].dma_input_cmap.plane = DMA_INOUT_PLANE_2,
	[4].dma_input_cmap.width = 4032,
	[4].dma_input_cmap.height = 3024,
	[4].dma_input_cmap.dma_crop_offset = 0,
	[4].dma_input_cmap.dma_crop_width = 4032,
	[4].dma_input_cmap.dma_crop_height = 3024,
	[4].dma_input_cmap.msb = DMA_INOUT_BIT_WIDTH_10BIT-1,
	[4].dma_input_cmap.sbwc_type = DMA_INPUT_SBWC_DISABLE,
	[4].dma_input_cmap.sbwc_quality_control = 0,
	[4].dma_input_cmap.lossy_quality_factor = { 0, 0, 0 },

	[4].dma_output_dirty.cmd = DMA_OUTPUT_COMMAND_DISABLE,
	[4].dma_output_dirty.format = DMA_INOUT_FORMAT_YUV420,
	[4].dma_output_dirty.bitwidth = DMA_INOUT_FORMAT_YUV420,
	[4].dma_output_dirty.order = DMA_INOUT_ORDER_CbCr,
	[4].dma_output_dirty.plane = DMA_INOUT_PLANE_2,
	[4].dma_output_dirty.width = 4032,
	[4].dma_output_dirty.height = 3024,
	[4].dma_output_dirty.dma_crop_offset_x = 0,
	[4].dma_output_dirty.dma_crop_offset_y = 0,
	[4].dma_output_dirty.dma_crop_width = 4032,
	[4].dma_output_dirty.dma_crop_height = 3024,
	[4].dma_output_dirty.crop_enable = 0,
	[4].dma_output_dirty.msb = DMA_INOUT_BIT_WIDTH_10BIT-1,
	[4].dma_output_dirty.sbwc_type = DMA_OUTPUT_SBWC_DISABLE,
	[4].dma_output_dirty.sbwc_quality_control = 0,
	[4].dma_output_dirty.lossy_quality_factor = { 0, 0, 0 },
#endif
};

static DECLARE_BITMAP(result, ARRAY_SIZE(yuvsc_param_preset));

static void pst_set_size_byrp2mlsc(void *in_param, void *out_param)
{
	struct yuvsc_param *p = (struct yuvsc_param *)yuvsc_param;
	struct param_size_byrp2mlsc *in = (struct param_size_byrp2mlsc *)in_param;
	struct param_size_byrp2mlsc *out = (struct param_size_byrp2mlsc *)out_param;

	if (!in || !out)
		return;

	p->otf_input.width = in->w_rgbp;
	p->otf_input.height = in->h_rgbp;

	p->otf_output.width = out->w_yuvsc;
	p->otf_output.height = out->h_yuvsc;
}

static enum pst_blob_node pst_get_blob_node_yuvsc(u32 idx)
{
	enum pst_blob_node bn;

	switch (PARAM_YUVSC_CONTROL + idx) {
#if IS_ENABLED(CONFIG_PABLO_V15_0_0)
	case PARAM_YUVSC_DMA_INPUT:
		bn = PST_BLOB_YUVSC_DMA_INPUT;
		break;
	case PARAM_YUVSC_DMA_OUTPUT:
		bn = PST_BLOB_YUVSC_DIRTY;
		break;
#endif
	default:
		bn = PST_BLOB_NODE_MAX;
		break;
	}

	return bn;
}

#if IS_ENABLED(CONFIG_PABLO_V15_0_0)
static void pst_set_buf_yuvsc(struct is_frame *frame, u32 param_idx)
{

	size_t size[IS_MAX_PLANES];
	dma_addr_t *dva;
	u32 align = 32;
	u32 block_w = YUVSC_COMP_BLOCK_WIDTH;
	u32 block_h = YUVSC_COMP_BLOCK_HEIGHT;

	memset(size, 0x0, sizeof(size));

	switch (PARAM_YUVSC_CONTROL + param_idx) {
	case PARAM_YUVSC_DMA_INPUT:
		dva = frame->dva_yuvsc_cmap;
		pst_get_size_of_dma_input(&yuvsc_param[param_idx], align, block_w, block_h, size);
		break;
	case PARAM_YUVSC_DMA_OUTPUT:
		dva = frame->dva_yuvsc_dirty;
		pst_get_size_of_dma_output(&yuvsc_param[param_idx], align, size);
		break;
	case PARAM_YUVSC_CONTROL:
	case PARAM_YUVSC_OTF_INPUT:
	case PARAM_YUVSC_OTF_OUTPUT:
		break;
	default:
		pr_err("%s: Invalid param_idx(%d)", __func__, param_idx);
		return;
	}

	if (size[0]) {
		pb[param_idx] = pst_set_dva(frame, dva, size, GROUP_ID_YUVSC0);
		pst_blob_inject(pst_get_blob_node_yuvsc(param_idx), pb[param_idx]);
	}
}
#endif

static void pst_init_param_yuvsc(unsigned int index, enum pst_hw_ip_type type)
{
	const struct yuvsc_param *preset;
	int i = 0;

	if (type == PST_HW_IP_SINGLE)
		preset = yuvsc_param_preset;
	else
		preset = yuvsc_param_preset_grp;

	memcpy(yuvsc_param[i++], (u32 *)&preset[index].control, PARAMETER_MAX_SIZE);
	memcpy(yuvsc_param[i++], (u32 *)&preset[index].otf_input, PARAMETER_MAX_SIZE);
	memcpy(yuvsc_param[i++], (u32 *)&preset[index].otf_output, PARAMETER_MAX_SIZE);
#if IS_ENABLED(CONFIG_PABLO_V15_0_0)
	memcpy(yuvsc_param[i++], (u32 *)&preset[index].dma_input_cmap, PARAMETER_MAX_SIZE);
	memcpy(yuvsc_param[i++], (u32 *)&preset[index].dma_output_dirty, PARAMETER_MAX_SIZE);
#endif
}

static void pst_set_param_yuvsc(struct is_frame *frame)
{
	int i;

	for (i = 0; i < NUM_OF_YUVSC_PARAM; i++) {
		pst_set_param(frame, yuvsc_param[i], PARAM_YUVSC_CONTROL + i);
#if IS_ENABLED(CONFIG_PABLO_V15_0_0)
		pst_set_buf_yuvsc(frame, i);
#endif
	}
}

static void pst_clr_param_yuvsc(struct is_frame *frame)
{
	int i;

	for (i = 0; i < NUM_OF_YUVSC_PARAM; i++) {
		if (!pb[i])
			continue;

		pst_blob_dump(pst_get_blob_node_yuvsc(i), pb[i]);

		pst_clr_dva(pb[i]);
		pb[i] = NULL;
	}
}

static const struct pst_callback_ops pst_cb_yuvsc = {
	.init_param = pst_init_param_yuvsc,
	.set_param = pst_set_param_yuvsc,
	.clr_param = pst_clr_param_yuvsc,
	.set_byrp2mlsc = pst_set_size_byrp2mlsc,
};

const struct pst_callback_ops *pst_get_hw_yuvsc_cb(void)
{
	return &pst_cb_yuvsc;
}

static int pst_set_hw_yuvsc(const char *val, const struct kernel_param *kp)
{
	return pst_set_hw_ip(val,
			DEV_HW_YUVSC0,
			frame_yuvsc,
			yuvsc_param,
			&yuvsc_cr_set,
			ARRAY_SIZE(yuvsc_param_preset),
			result,
			&pst_cb_yuvsc);
}

static int pst_get_hw_yuvsc(char *buffer, const struct kernel_param *kp)
{
	return pst_get_hw_ip(buffer, "YUVSC", ARRAY_SIZE(yuvsc_param_preset), result);
}

// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-dvfs.h"
#include "pablo-kernel-variant.h"
#include "is-device-ischain.h"
#include "is-subdev-ctrl.h"
#include "is-config.h"
#include "is-param.h"
#include "is-video.h"
#include "is-type.h"
#include "is-core.h"
#include "is-hw-dvfs.h"
#include "is-interface-ddk.h"
#include "is-stripe.h"
#include "is-dvfs-config.h"

#define MXP_RATIO_UP		(MCSC_POLY_RATIO_UP)
#define MXP_RATIO_DOWN		(256)
static void is_ischain_mxp_check_align(struct is_device_ischain *device,
	struct is_crop *incrop,
	struct is_crop *otcrop)
{
	if (incrop->x % MCSC_OFFSET_X_ALIGN) {
		mwarn("Input crop offset x should be multiple of %d, change size(%d -> %d)",
			device, MCSC_OFFSET_X_ALIGN, incrop->x, ALIGN_DOWN(incrop->x, MCSC_OFFSET_X_ALIGN));
		incrop->x = ALIGN_DOWN(incrop->x, MCSC_OFFSET_X_ALIGN);
	}
	if (incrop->w % MCSC_WIDTH_ALIGN) {
		mwarn("Input crop width should be multiple of %d, change size(%d -> %d)",
			device, MCSC_WIDTH_ALIGN, incrop->w, ALIGN_DOWN(incrop->w, MCSC_WIDTH_ALIGN));
		incrop->w = ALIGN_DOWN(incrop->w, MCSC_WIDTH_ALIGN);
	}
	if (incrop->h % MCSC_HEIGHT_ALIGN) {
		mwarn("Input crop height should be multiple of %d, change size(%d -> %d)",
			device, MCSC_HEIGHT_ALIGN, incrop->h, ALIGN_DOWN(incrop->h, MCSC_HEIGHT_ALIGN));
		incrop->h = ALIGN_DOWN(incrop->h, MCSC_HEIGHT_ALIGN);
	}

	if (otcrop->x % MCSC_OFFSET_X_ALIGN) {
		mwarn("Output crop offset x should be multiple of %d, change size(%d -> %d)",
			device, MCSC_OFFSET_X_ALIGN, otcrop->x, ALIGN_DOWN(otcrop->x, MCSC_OFFSET_X_ALIGN));
		otcrop->x = ALIGN_DOWN(otcrop->x, MCSC_OFFSET_X_ALIGN);
	}
	if (otcrop->w % MCSC_WIDTH_ALIGN) {
		mwarn("Output crop width should be multiple of %d, change size(%d -> %d)",
			device, MCSC_WIDTH_ALIGN, otcrop->w, ALIGN_DOWN(otcrop->w, MCSC_WIDTH_ALIGN));
		otcrop->w = ALIGN_DOWN(otcrop->w, MCSC_WIDTH_ALIGN);
	}
	if (otcrop->h % MCSC_HEIGHT_ALIGN) {
		mwarn("Output crop height should be multiple of %d, change size(%d -> %d)",
			device, MCSC_HEIGHT_ALIGN, otcrop->h, ALIGN_DOWN(otcrop->h, MCSC_HEIGHT_ALIGN));
		otcrop->h = ALIGN_DOWN(otcrop->h, MCSC_HEIGHT_ALIGN);
	}
}

static int is_ischain_mxp_adjust_crop(struct is_device_ischain *device,
	u32 input_crop_w, u32 input_crop_h,
	u32 *output_crop_w, u32 *output_crop_h)
{
	int changed = 0;

	if (*output_crop_w > input_crop_w * MXP_RATIO_UP) {
		mwarn("Cannot be scaled up beyond %d times(%d -> %d)",
			device, MXP_RATIO_UP, input_crop_w, *output_crop_w);
		*output_crop_w = input_crop_w * MXP_RATIO_UP;
		changed |= 0x01;
	}

	if (*output_crop_h > input_crop_h * MXP_RATIO_UP) {
		mwarn("Cannot be scaled up beyond %d times(%d -> %d)",
			device, MXP_RATIO_UP, input_crop_h, *output_crop_h);
		*output_crop_h = input_crop_h * MXP_RATIO_UP;
		changed |= 0x02;
	}

	if (*output_crop_w < (input_crop_w + (MXP_RATIO_DOWN - 1)) / MXP_RATIO_DOWN) {
		mwarn("Cannot be scaled down beyond 1/%d times(%d -> %d)",
			device, MXP_RATIO_DOWN, input_crop_w, *output_crop_w);
		*output_crop_w = ALIGN((input_crop_w + (MXP_RATIO_DOWN - 1)) / MXP_RATIO_DOWN, MCSC_WIDTH_ALIGN);
		changed |= 0x10;
	}

	if (*output_crop_h < (input_crop_h + (MXP_RATIO_DOWN - 1)) / MXP_RATIO_DOWN) {
		mwarn("Cannot be scaled down beyond 1/%d times(%d -> %d)",
			device, MXP_RATIO_DOWN, input_crop_h, *output_crop_h);
		*output_crop_h = ALIGN((input_crop_h + (MXP_RATIO_DOWN - 1)) / MXP_RATIO_DOWN, MCSC_HEIGHT_ALIGN);
		changed |= 0x20;
	}

	return changed;
}

inline int __calc_mcsc_ratio(struct is_device_ischain *device, struct is_frame *frame,
			     struct camera2_node *node, struct is_crop incrop,
			     struct is_crop otcrop, struct camera2_crop_info crop_info, u32 *hratio,
			     u32 *vratio)
{
	u64 ratio_divider, zoom_ratio;

	if (!crop_info.zoom_ratio || !crop_info.ratio_divider) {
		mlverr("[F%d] %s: zoom ratio(%d) or ratio divider(%d) is zero\n", device, node->vid,
		       frame->fcount, __func__, crop_info.zoom_ratio, crop_info.ratio_divider);
		return -EINVAL;
	}

	ratio_divider = (u64)crop_info.ratio_divider;
	zoom_ratio = (u64)crop_info.zoom_ratio;
	*hratio = ((u64)incrop.w * PRECISION * ratio_divider) / zoom_ratio / (u64)otcrop.w;
	*vratio = ((u64)incrop.h * PRECISION * ratio_divider) / zoom_ratio / (u64)otcrop.h;

	return 0;
}

static int __calc_mcsc_crop_region(struct is_device_ischain *device, struct is_frame *frame,
				   struct camera2_node *node, struct is_crop input,
				   struct is_crop *incrop, struct camera2_crop_info crop_info,
				   u32 crop_type)
{
	int input_center_x, input_center_y;
	int crop_center_x, crop_center_y;
	int shift_x, shift_y;
	int crop_x, crop_y;
	int crop_w, crop_h;
	u64 ratio_divider, zoom_ratio;

	if (!crop_info.zoom_ratio || !crop_info.ratio_divider) {
		mlverr("[F%d] %s: zoom ratio(%d) or ratio divider(%d) is zero\n", device, node->vid,
		       frame->fcount, __func__, crop_info.zoom_ratio, crop_info.ratio_divider);
		return -EINVAL;
	}

	/* Check if zoom ratio is less than x1.0 */
	if ((crop_info.zoom_ratio / crop_info.ratio_divider) == 0) {
		mlverr("[F%d] %s: zoom ratio must be at least x1.0. zoom ratio(%d), ratio divider(%d)\n",
		       device, node->vid, frame->fcount, __func__, crop_info.zoom_ratio, crop_info.ratio_divider);
		return -EINVAL;
	}

	ratio_divider = (u64)crop_info.ratio_divider;
	zoom_ratio = (u64)crop_info.zoom_ratio;
	crop_w = DIV_AND_CEIL(incrop->w * ratio_divider, zoom_ratio, MCSC_OFFSET_X_ALIGN * 2);
	crop_w = MIN(crop_w, incrop->w);
	crop_h = DIV_AND_CEIL(incrop->h * ratio_divider, zoom_ratio, MCSC_OFFSET_Y_ALIGN * 2);
	crop_h = MIN(crop_h, incrop->h);

	input_center_x = input.w / 2;
	input_center_y = input.h / 2;
	crop_center_x = crop_w / 2;
	crop_center_y = crop_h / 2;
	shift_x = crop_type == SCALER_CROPPING_TYPE_CENTER_ONLY ? 0 : (-1) * crop_info.shift_x;
	shift_y = crop_type == SCALER_CROPPING_TYPE_CENTER_ONLY ? 0 : (-1) * crop_info.shift_y;
	crop_x = ALIGN(input_center_x - crop_center_x + ALIGN_DOWN(shift_x, 2), 2);
	crop_y = input_center_y - crop_center_y + shift_y;
	if (crop_x < 0 || crop_x + crop_w > input.w) {
		mlvwarn("[F%d] %s: crop_x(%d) crop_w(%d) is out of input(%dx%d). shift_x(%d)\n",
			device, node->vid, frame->fcount, __func__, crop_x, crop_w, input.w,
			input.h, shift_x);
		crop_x = crop_x + crop_w > input.w ?
				 ALIGN_DOWN(crop_x + ((int)input.w - crop_w - crop_x), 2) :
				 0;
	}
	if (crop_y < 0 || crop_y + crop_h > input.h) {
		mlvwarn("[F%d] %s: crop_y(%d) crop_h(%d) is out of input(%dx%d). shift_y(%d)\n",
			device, node->vid, frame->fcount, __func__, crop_y, crop_h, input.w,
			input.h, shift_y);
		crop_y = crop_y + crop_h > input.h ? crop_y + ((int)input.h - crop_h - crop_y) : 0;
	}

	*incrop = (struct is_crop){ crop_x, crop_y, crop_w, crop_h };

	return 0;
}

static void update_result_crop_region(struct is_frame *frame, u32 output_id, struct is_crop incrop)
{
	frame->shot->udm.scaler.mcsc_crop_region[output_id][0] = incrop.x;
	frame->shot->udm.scaler.mcsc_crop_region[output_id][1] = incrop.y;
	frame->shot->udm.scaler.mcsc_crop_region[output_id][2] = incrop.w;
	frame->shot->udm.scaler.mcsc_crop_region[output_id][3] = incrop.h;
}

static u32 is_ischain_mxp_get_sbwc_type(struct is_fmt *fmt, u32 flags)
{
	u32 hw_sbwc = (flags & PIXEL_TYPE_EXTRA_MASK) >> PIXEL_TYPE_EXTRA_SHIFT;

	switch (hw_sbwc) {
	case COMP:
		hw_sbwc |= SBWC_STRIDE_64B_ALIGN;
		break;
	case COMP_LOSS:
		if (fmt->sbwc_align == 64)
			hw_sbwc |= SBWC_STRIDE_64B_ALIGN;
		break;
	default:
		hw_sbwc = 0;
		break;
	}

	/* for sbwc v2.8 */
	if (fmt->sbwc_lossy_fr)
		hw_sbwc |= 1 << SBWC_LOSSY_FR_SHIFT;

	return hw_sbwc;
}

int __mcsc_dma_out_cfg(struct is_device_ischain *device,
	struct is_frame *ldr_frame,
	struct camera2_node *node,
	u32 pindex,
	IS_DECLARE_PMAP(pmap),
	int index)
{
	int ret = 0;
	struct param_mcs_output *mcs_output;
	struct is_crop *input, *incrop, *otcrop;
	struct is_crop incrop_cfg, otcrop_cfg;
	struct is_fmt *fmt;
	u32 flip;
	u32 crange;
	u32 stripe_in_start_pos_x = 0;
	u32 stripe_roi_start_pos_x = 0, stripe_roi_end_pos_x = 0;
	u32 use_out_crop = 0;
	u32 hw_sbwc;
	u32 hratio = 0, vratio = 0;
	u32 crop_type;

	FIMC_BUG(!device);
	FIMC_BUG(!ldr_frame);
	FIMC_BUG(!node);

	input = (struct is_crop *)ldr_frame->node_group->leader.output.cropRegion;
	incrop = (struct is_crop *)node->input.cropRegion;
	/* TODO: prevent null crop info */

	otcrop = (struct is_crop *)node->output.cropRegion;
	/* TODO: prevent null crop info */

	mcs_output = is_itf_g_param(device, ldr_frame, pindex);

	if (mcs_output->dma_cmd != (node->request & BIT(0))) {
		mlvinfo("[F%d] WDMA enable: %d -> %d\n", device,
			node->vid, ldr_frame->fcount,
			mcs_output->dma_cmd, node->request);

		/* HF on/off */
		if (pindex == PARAM_MCS_OUTPUT5) {
			int scenario_id;
			bool reprocessing_mode;
			struct param_mcs_output *mcs_output_region;

			mcs_output_region = is_itf_g_param(device, NULL, pindex);
			mcs_output_region->dma_cmd = node->request & BIT(0);

			scenario_id = is_hw_dvfs_get_scenario(device, IS_DVFS_STATIC);
			reprocessing_mode = test_bit(IS_ISCHAIN_REPROCESSING, &device->state);
			pablo_set_static_dvfs(&device->resourcemgr->dvfs_ctrl, scenario_id,
					      IS_DVFS_PATH_M2M, reprocessing_mode);
		}
	}

	mcs_output->otf_cmd = OTF_OUTPUT_COMMAND_DISABLE;
	mcs_output->dma_cmd = DMA_OUTPUT_COMMAND_DISABLE;
	mcs_output->cmd = 0;

	set_bit(pindex, pmap);

	if (!node->request)
		return ret;

	/* Check MCSC in/out crop size alignment */
	is_ischain_mxp_check_align(device, incrop, otcrop);

	/* if output 5, port for high frequency */
	if (((pindex - PARAM_MCS_OUTPUT0) != MCSC_INPUT_HF) && (otcrop->w % 16)) {
		/*
		* For compatibility with post processing IP,
		* width & stride should be aligned by 16.
		* Just check it because it is not MCSC HW spec
		*/
		mlvwarn("[F%d] Output crop width(%d) should be multiple of %d", device, node->vid,
			ldr_frame->fcount, otcrop->w, 16);
	}

	fmt = is_find_format(node->pixelformat, node->flags);
	if (!fmt) {
		mlverr("pixelformat(%c%c%c%c) is not found", device, node->vid,
			(char)((node->pixelformat >> 0) & 0xFF),
			(char)((node->pixelformat >> 8) & 0xFF),
			(char)((node->pixelformat >> 16) & 0xFF),
			(char)((node->pixelformat >> 24) & 0xFF));
		return -EINVAL;
	}
	flip = mcs_output->flip;
	if ((pindex >= PARAM_MCS_OUTPUT0 && pindex < PARAM_MCS_OUTPUT5) &&
		ldr_frame->shot_ext->mcsc_flip[pindex - PARAM_MCS_OUTPUT0] != mcs_output->flip) {
		flip = ldr_frame->shot_ext->mcsc_flip[pindex - PARAM_MCS_OUTPUT0];
		node->flip = flip << 1;
		mlvinfo("[F%d]flip is changed(%d->%d)\n", device,
				node->vid, ldr_frame->fcount,
				mcs_output->flip, flip);
	}

	if (IS_ENABLED(CONFIG_CHAIN_STRIPE_PROCESSING) && ldr_frame->stripe_info.region_num
		&& (pindex - PARAM_MCS_OUTPUT0) != MCSC_INPUT_HF)
		use_out_crop = 1;

	incrop_cfg = *incrop;
	otcrop_cfg = *otcrop;
	crop_type = (node->request & BIT(MCSC_CROP_TYPE)) >> MCSC_CROP_TYPE;
	if (node->crop_info.mode == CROP_MODE_RATIO) {
		ret |= __calc_mcsc_crop_region(device, ldr_frame, node, *input, &incrop_cfg,
							  node->crop_info, crop_type);
		ret |= __calc_mcsc_ratio(device, ldr_frame, node, *incrop, *otcrop, node->crop_info,
						&hratio, &vratio);
		if (ret) {
			mlverr("[F%d] %s failed\n", device, node->vid, ldr_frame->fcount, __func__);
			return ret;
		}
		if ((mcs_output->scale_ratio_h != hratio) ||
			(mcs_output->scale_ratio_v != vratio) ||
			(mcs_output->crop_offset_y != incrop_cfg.y)) {
			mlvinfo("[F%d] crop(ratio): zoom_ratio %d divider %d shift(%d, %d) crop[%d, %d, %d, %d]\n",
				device, node->vid, ldr_frame->fcount, node->crop_info.zoom_ratio,
				node->crop_info.ratio_divider, node->crop_info.shift_x,
				node->crop_info.shift_y, incrop->x, incrop->y, incrop->w,
				incrop->h);
		}
	}

	is_ischain_mxp_adjust_crop(device, incrop_cfg.w, incrop_cfg.h, &otcrop_cfg.w,
					  &otcrop_cfg.h);
	if (otcrop->w != otcrop_cfg.w || otcrop->h != otcrop_cfg.h) {
		if (node->crop_info.mode == CROP_MODE_RATIO) {
			ret = __calc_mcsc_ratio(device, ldr_frame, node, *incrop, otcrop_cfg,
						node->crop_info, &hratio, &vratio);
			if (ret) {
				mlverr("[F%d] %s failed\n", device, node->vid, ldr_frame->fcount, __func__);
				return ret;
			}
		}
		otcrop->w = otcrop_cfg.w;
		otcrop->h = otcrop_cfg.h;
	}

	if ((mcs_output->crop_width != incrop_cfg.w) ||
		(mcs_output->crop_height != incrop_cfg.h) ||
		(mcs_output->width != otcrop->w) ||
		(mcs_output->height != otcrop->h)) {
		mlvinfo("[F%d] crop(%s): WDMA incrop[%d, %d, %d, %d] otcrop[%d, %d, %d, %d] ratio(%d,%d)\n",
			device, node->vid, ldr_frame->fcount,
			node->crop_info.mode == CROP_MODE_RATIO ? "ratio" : "size",
			incrop_cfg.x, incrop_cfg.y,	incrop_cfg.w, incrop_cfg.h, otcrop->x,
			otcrop->y, otcrop->w, otcrop->h, hratio, vratio);
	}

	if (node->quantization == V4L2_QUANTIZATION_FULL_RANGE)
		crange = SCALER_OUTPUT_YUV_RANGE_FULL;
	else
		crange = SCALER_OUTPUT_YUV_RANGE_NARROW;

	if ((mcs_output->yuv_range != crange) &&
		!IS_VIDEO_HDR_SCENARIO(device->setfile & IS_SETFILE_MASK))
		mlvinfo("[F%d] CRange: %d -> %d\n", device, node->vid,
			ldr_frame->fcount, mcs_output->yuv_range, crange);

	if (mcs_output->dma_format != fmt->hw_format)
		mlvinfo("[F%d]WDMA format: %d -> %d\n", device,
			node->vid, ldr_frame->fcount,
			mcs_output->dma_format, fmt->hw_format);
	if (mcs_output->dma_bitwidth != fmt->hw_bitwidth)
		mlvinfo("[F%d]WDMA bitwidth: %d -> %d\n", device,
			node->vid, ldr_frame->fcount,
			mcs_output->dma_bitwidth, fmt->hw_bitwidth);

	/* SBWC Check */
	if (node->vid == MCSC_HF_ID && CHECK_HF_SBWC_DISABLE(exynos_soc_info))
		hw_sbwc = 0;
	else
		hw_sbwc = is_ischain_mxp_get_sbwc_type(fmt, node->flags);

	if (mcs_output->sbwc_type != hw_sbwc)
		mlvinfo("[F%d]WDMA sbwc_type: %d -> %d\n", device,
			node->vid, ldr_frame->fcount,
			mcs_output->sbwc_type, hw_sbwc);

	if (node->crop_info.mode == CROP_MODE_RATIO &&
		(pindex >= PARAM_MCS_OUTPUT0 && pindex < PARAM_MCS_OUTPUT5))
		update_result_crop_region(ldr_frame, pindex - PARAM_MCS_OUTPUT0, incrop_cfg);

	mcs_output->dma_cmd = DMA_OUTPUT_COMMAND_ENABLE;
	mcs_output->dma_bitwidth = fmt->hw_bitwidth;
	mcs_output->dma_format = fmt->hw_format;
	mcs_output->sbwc_type = hw_sbwc;
	mcs_output->dma_order = fmt->hw_order;
	mcs_output->plane = fmt->hw_plane;
	mcs_output->bitsperpixel = fmt->bitsperpixel[0] | fmt->bitsperpixel[1] << 8 | fmt->bitsperpixel[2] << 16;

	mcs_output->crop_offset_x = incrop_cfg.x;
	mcs_output->crop_offset_y = incrop_cfg.y;
	mcs_output->crop_width = incrop_cfg.w;
	mcs_output->crop_height = incrop_cfg.h;
	mcs_output->scale_ratio_h = hratio;
	mcs_output->scale_ratio_v = vratio;
	mcs_output->width = otcrop_cfg.w;
	mcs_output->height = otcrop_cfg.h;

	mcs_output->full_input_width = incrop_cfg.w; /* for stripe */
	mcs_output->full_output_width = otcrop_cfg.w; /* for stripe */

	mcs_output->stripe_in_start_pos_x = stripe_in_start_pos_x; /* for stripe */
	mcs_output->stripe_roi_start_pos_x = stripe_roi_start_pos_x; /* for stripe */
	mcs_output->stripe_roi_end_pos_x = stripe_roi_end_pos_x; /* for stripe */
	mcs_output->cmd = (use_out_crop & BIT(MCSC_OUT_CROP)); /* for stripe */
	mcs_output->cmd |= (node->request & BIT(MCSC_CROP_TYPE)); /* 0: ceter crop, 1: freeform crop */

	mcs_output->dma_stride_y =
		max(node->bytesperline[0], (otcrop_cfg.w * fmt->bitsperpixel[0]) / BITS_PER_BYTE);
	mcs_output->dma_stride_c =
		max(node->bytesperline[1], (otcrop_cfg.w * fmt->bitsperpixel[1]) / BITS_PER_BYTE);

	if ((pindex - PARAM_MCS_OUTPUT0) == MCSC_INPUT_HF && !node->bytesperline[0]) {
		mcs_output->dma_stride_y = ALIGN(mcs_output->dma_stride_y, 16);
		mcs_output->dma_stride_c = ALIGN(mcs_output->dma_stride_c, 16);
	} else {
		if (!IS_ALIGNED(mcs_output->dma_stride_y, 16) ||
		    !IS_ALIGNED(mcs_output->dma_stride_c, 16))
			mlvwarn("WDMA stride(y:%d uv:%d) should be %d aligned", device, node->vid,
				mcs_output->dma_stride_y, mcs_output->dma_stride_c, 16);
	}

	mcs_output->yuv_range = crange;
	mcs_output->flip = flip;

#ifdef ENABLE_HWFC
	if (test_bit(IS_ISCHAIN_REPROCESSING, &device->state))
		mcs_output->hwfc = 1; /* TODO: enum */
	else
		mcs_output->hwfc = 0; /* TODO: enum */
#endif

	return ret;
}

static int is_ischain_mxp_get(struct is_subdev *subdev,
			      struct is_frame *frame,
			      enum pablo_subdev_get_type type,
			      void *result)
{
	struct camera2_node *node;
	struct is_crop *incrop, *outcrop;

	msrdbgs(1, "GET type: %d\n", subdev, subdev, frame, type);

	switch (type) {
	case PSGT_REGION_NUM:
		node = &frame->shot_ext->node_group.leader;
		incrop = (struct is_crop *)node->input.cropRegion;
		outcrop = (struct is_crop *)node->output.cropRegion;

		*(int *)result = is_calc_region_num(incrop, outcrop, subdev);
		break;
	default:
		break;
	}

	return 0;
}

static const struct is_subdev_ops is_subdev_mcsp_ops = {
	.bypass	= NULL,
	.cfg	= NULL,
	.tag	= NULL,
	.get	= is_ischain_mxp_get,
};

const struct is_subdev_ops *pablo_get_is_subdev_mcsp_ops(void)
{
	return &is_subdev_mcsp_ops;
}
KUNIT_EXPORT_SYMBOL(pablo_get_is_subdev_mcsp_ops);

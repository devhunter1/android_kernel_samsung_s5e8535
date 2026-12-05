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

#include "is-device-ischain.h"
#include "is-device-sensor.h"
#include "is-subdev-ctrl.h"
#include "is-config.h"
#include "is-param.h"
#include "is-video.h"
#include "is-type.h"
#include "is-vendor.h"
#include "is-stripe.h"


#define MXP_RATIO_UP	(14)

static void __is_ischain_mxp_check_align(struct is_device_ischain *device,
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

static int __is_ischain_mxp_adjust_crop(struct is_device_ischain *device,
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

	if (*output_crop_w < (input_crop_w + 23) / 24) {
		mwarn("Cannot be scaled down beyond 1/16 times(%d -> %d)",
			device, input_crop_w, *output_crop_w);
		*output_crop_w = ALIGN((input_crop_w + 23) / 24, 2);
		changed |= 0x10;
	}

	if (*output_crop_h < (input_crop_h + 23) / 24) {
		mwarn("Cannot be scaled down beyond 1/16 times(%d -> %d)",
			device, input_crop_h, *output_crop_h);
		*output_crop_h = ALIGN((input_crop_h + 23) / 24, 2);
		changed |= 0x20;
	}

	return changed;
}

static int __is_ischain_mxp_compare_size(struct is_device_ischain *device, struct is_frame *frame,
	struct is_crop input, struct is_crop *incrop)
{
	int crop_x, crop_y;
	int crop_w, crop_h;

	crop_x = incrop->x;
	crop_y = incrop->y;
	crop_w = incrop->w;
	crop_h = incrop->h;

	if (crop_x < 0 || (crop_x + crop_w > input.w)) {
		mwarn("[F%d]: crop_x(%d) crop_w(%d) is out of input(%dx%d).",
			device, frame->fcount, crop_x, crop_w, input.w, input.h);
		crop_x = 0;
		crop_w = input.w;
	}
	if (crop_y < 0 || (crop_y + crop_h > input.h)) {
		mwarn("[F%d]: crop_y(%d) crop_h(%d) is out of input(%dx%d).",
			device, frame->fcount, crop_y, crop_h, input.w, input.h);
		crop_y = 0;
		crop_h = input.h;
	}

	*incrop = (struct is_crop){ crop_x, crop_y, crop_w, crop_h };

	return 0;
}

static void __mcs_in_stripe_cfg(struct param_stripe_input *stripe_input,
				struct is_frame *frame,
				struct camera2_node *node,
				struct is_crop *incrop,
				struct is_crop *otcrop)
{
	int i;
	const u32 full_ot_w = otcrop->w;
	const u32 full_ot_h = otcrop->h;

	/* Stripe off: clear to safe values */
	if (!IS_ENABLED(CONFIG_CHAIN_STRIPE_PROCESSING) ||
	    !frame->stripe_info.region_num) {
		stripe_input->index = 0;
		stripe_input->total_count = 0;
		stripe_input->start_pos_x = 0;
		stripe_input->left_margin = 0;
		stripe_input->right_margin = 0;
		stripe_input->full_width = 0;
		stripe_input->full_height = 0;
		stripe_input->stripe_roi_start_pos_x[0] = 0;
		stripe_input->stripe_roi_start_pos_x[1] = 0;
		return;
	}

	/* Stripe case */
	{
		const typeof(frame->stripe_info) *s = &frame->stripe_info;

		if (incrop->h != otcrop->h) {
			incrop->x = ALIGN_DOWN(
				GET_SCALED_SIZE(incrop->x,
					GET_ZOOM_RATIO(incrop->w, otcrop->w)),
				2);
		}

		incrop->w = s->in.crop_width;

		/* Output crop: no crop & scale */
		otcrop->x = 0;
		otcrop->y = 0;
		otcrop->w = incrop->w;
		otcrop->h = incrop->h;

		mlvdbgs(3, "%s() [MCS][F%d] stripe[%u/%u] st=%u w=%u full(%ux%u)",
			frame, node->vid, __func__, frame->fcount,
			s->region_id + 1, s->region_num, s->start_pos_x, s->stripe_width,
			full_ot_w, full_ot_h);
		mlvdbgs(3, "[MCS][F%d] crop in(%d,%d %dx%d) out(%d,%d %dx%d)",
			frame, node->vid, frame->fcount,
			incrop->x, incrop->y, incrop->w, incrop->h,
			otcrop->x, otcrop->y, otcrop->w, otcrop->h);

		stripe_input->index = s->region_id;
		stripe_input->total_count = s->region_num;
		stripe_input->start_pos_x = s->start_pos_x;

		/*
		 * Only region_id == 0 fills the whole roi table in original logic.
		 * Ensure at least boundaries are valid for safety/debug.
		 */
		if (!s->region_id) {
			stripe_input->stripe_roi_start_pos_x[0] = 0;

			for (i = 1; i < s->region_num; ++i) {
				stripe_input->stripe_roi_start_pos_x[i] =
					s->h_pix_num[i - 1] - incrop->x;
			}

			stripe_input->stripe_roi_start_pos_x[i] = full_ot_w;
		} else {
			stripe_input->stripe_roi_start_pos_x[0] = 0;
			stripe_input->stripe_roi_start_pos_x[s->region_num] = full_ot_w;
		}

		stripe_input->left_margin = s->out.left_margin;
		stripe_input->right_margin = s->out.right_margin;
		stripe_input->full_width = full_ot_w;
		stripe_input->full_height = full_ot_h;
	}
}

static int __ischain_mcsc_slot(struct camera2_node *node, u32 *pindex)
{
	int ret = 0;

	switch (node->vid) {
	case IS_VIDEO_MCSC0:
	case IS_VIDEO_MCSC1:
		*pindex = PARAM_MCS_INPUT;
		ret = 1;
		break;
	case IS_LVN_MCSC0_P0:
	case IS_LVN_MCSC1_P0:
		*pindex = PARAM_MCS_OUTPUT0;
		ret = 2;
		break;

	default:
		ret = 0;
		break;
	}

	return ret;
}

static int __mcsc_in_cfg(struct is_device_ischain *device,
	struct is_subdev *leader,
	struct is_frame *ldr_frame,
	struct camera2_node *node,
	IS_DECLARE_PMAP(pmap))
{
	struct is_group *group;
	struct param_control *control;
	struct param_mcs_input *mcs_input;
	struct param_stripe_input *stripe_input;
	struct is_crop *incrop, *otcrop;
	struct is_crop incrop_cfg, otcrop_cfg;
	struct is_fmt *fmt;
	u32 scn_check_remosaic = 0;

	if (PABLO_WARN(!device))
		return -EINVAL;
	if (PABLO_WARN(!ldr_frame))
		return -EINVAL;
	if (PABLO_WARN(!node))
		return -EINVAL;

	group = container_of(leader, struct is_group, leader);
	incrop = (struct is_crop *)node->input.cropRegion;
	if (IS_NULL_CROP(incrop)) {
		mlverr("incrop is NULL", device, node->vid);
		return -EINVAL;
	}

	otcrop = (struct is_crop *)node->output.cropRegion;
	if (IS_NULL_CROP(otcrop)) {
		mlverr("otcrop is NULL", device, node->vid);
		return -EINVAL;
	}

	incrop_cfg = *incrop;
	otcrop_cfg = *otcrop;

	fmt = is_find_format(node->pixelformat, node->flags);
	if (!fmt) {
		mlverr("Invalid pixelformat 0x%x flags 0x%x", device, node->vid,
				node->pixelformat, node->flags);
		return -EINVAL;
	}

	/* strip input config */
	stripe_input = is_itf_g_param(device, ldr_frame, PARAM_MCS_STRIPE_INPUT);
	__mcs_in_stripe_cfg(stripe_input, ldr_frame, node, &incrop_cfg, &otcrop_cfg);
	pablo_update_repeat_param(ldr_frame, stripe_input);
	set_bit(PARAM_MCS_STRIPE_INPUT, pmap);

	mcs_input = is_itf_g_param(device, ldr_frame, PARAM_MCS_INPUT);
	if (mcs_input->dma_cmd != node->request) {
		mlvdbgs(3, "[F%d] RDMA enable: %d -> %d\n", device, node->vid, ldr_frame->fcount,
			mcs_input->dma_cmd, node->request);

		mlvdbgs(3, "[F%d] incrop(%d, %d, %dx%d), otcrop(%d, %d, %dx%d)",
			device, node->vid, ldr_frame->fcount,
			incrop_cfg.x, incrop_cfg.y, incrop_cfg.w, incrop_cfg.h,
			otcrop_cfg.x, otcrop_cfg.y, otcrop_cfg.w, otcrop_cfg.h);

		mlvdbgs(3, "[F%d] pixelformat: %s",
			device, node->vid, ldr_frame->fcount, fmt->name);
	}

	if (test_bit(IS_GROUP_OTF_INPUT, &group->state)) {
		mcs_input->otf_cmd = OTF_INPUT_COMMAND_ENABLE;
		mcs_input->dma_cmd = DMA_INPUT_COMMAND_DISABLE;
		mcs_input->width = incrop_cfg.w;
		mcs_input->height = incrop_cfg.h;
	} else {
		mcs_input->otf_cmd = OTF_INPUT_COMMAND_DISABLE;
		mcs_input->dma_cmd = DMA_INPUT_COMMAND_ENABLE;
		mcs_input->width = leader->input.canv.w;
		mcs_input->height = leader->input.canv.h;
		mcs_input->dma_crop_offset_x = leader->input.canv.x + incrop_cfg.x;
		mcs_input->dma_crop_offset_y = leader->input.canv.y + incrop_cfg.y;
		mcs_input->dma_crop_width = incrop_cfg.w;
		mcs_input->dma_crop_height = incrop_cfg.h;

		mcs_input->dma_format = fmt->hw_format;
		mcs_input->dma_bitwidth = fmt->hw_bitwidth;
		mcs_input->dma_order = fmt->hw_order;
		mcs_input->plane = fmt->hw_plane;

		/*
		 * HW spec: DMA stride should be aligned by 16 byte.
		 */
		if (scn_check_remosaic) {
			mcs_input->dma_stride_y =
				ALIGN(max(mcs_input->width * fmt->bitsperpixel[0] / BITS_PER_BYTE,
						node->bytesperline[0]), 16);
			mcs_input->dma_stride_c =
				ALIGN(max(mcs_input->width * fmt->bitsperpixel[1] / BITS_PER_BYTE,
						node->bytesperline[1]), 16);
		} else {
			mcs_input->dma_stride_y =
				ALIGN(max(mcs_input->dma_crop_width * fmt->bitsperpixel[0] / BITS_PER_BYTE,
						node->bytesperline[0]), 16);
			mcs_input->dma_stride_c =
				ALIGN(max(mcs_input->dma_crop_width * fmt->bitsperpixel[1] / BITS_PER_BYTE,
						node->bytesperline[1]), 16);
		}
	}

	mcs_input->otf_format = OTF_INPUT_FORMAT_YUV422;
	mcs_input->otf_bitwidth = OTF_INPUT_BIT_WIDTH_8BIT;
	mcs_input->otf_order = OTF_INPUT_ORDER_BAYER_GR_BG;

	mcs_input->stripe_in_start_pos_x = stripe_input->stripe_roi_start_pos_x[stripe_input->index]
									- stripe_input->left_margin;
	mcs_input->stripe_roi_start_pos_x = stripe_input->stripe_roi_start_pos_x[stripe_input->index];
	mcs_input->stripe_roi_end_pos_x = stripe_input->stripe_roi_start_pos_x[stripe_input->index + 1];
	mcs_input->stripe_in_end_pos_x = stripe_input->stripe_roi_start_pos_x[stripe_input->index + 1]
									+ stripe_input->right_margin;

	set_bit(PARAM_MCS_INPUT, pmap);

	/* Configure Control */
	control = is_itf_g_param(device, ldr_frame, PARAM_MCS_CONTROL);
	control->cmd = CONTROL_COMMAND_START;

	set_bit(PARAM_MCS_CONTROL, pmap);

	return 0;
}

int __mcsc_dma_out_cfg(struct is_device_ischain *device,
	struct is_frame *ldr_frame, struct camera2_node *node, u32 pindex, IS_DECLARE_PMAP(pmap), int index)
{
	int ret = 0;
	struct param_mcs_output *mcs_output;
	struct is_crop *input, *incrop, *otcrop;
	struct is_fmt *fmt;
	struct is_crop incrop_cfg, otcrop_cfg;
	u32 flip;
	u32 crange;
	u32 use_out_crop = 0;
	u32 hw_sbwc = 0;

	if (PABLO_WARN(!device))
		return -EINVAL;
	if (PABLO_WARN(!ldr_frame))
		return -EINVAL;
	if (PABLO_WARN(!node))
		return -EINVAL;

	input = (struct is_crop *)ldr_frame->node_group->leader.output.cropRegion;
	incrop = (struct is_crop *)node->input.cropRegion;
	/* TODO: prevent null crop info */

	otcrop = (struct is_crop *)node->output.cropRegion;
	/* TODO: prevent null crop info */

	incrop_cfg = *incrop;
	otcrop_cfg = *otcrop;

	/* Check MCSC in/out crop size alignment */
	__is_ischain_mxp_check_align(device, incrop, otcrop);

	mcs_output = is_itf_g_param(device, ldr_frame, pindex);

	if (mcs_output->dma_cmd != (node->request & BIT(0))) {
		mlvinfo("[F%d] WDMA enable: %d -> %d\n", device,
			node->vid, ldr_frame->fcount,
			mcs_output->dma_cmd, node->request);
	}

	mcs_output->otf_cmd = OTF_OUTPUT_COMMAND_DISABLE;
	mcs_output->dma_cmd = DMA_OUTPUT_COMMAND_DISABLE;
	mcs_output->cmd = 0;

	set_bit(pindex, pmap);

	if (!node->request)
		return ret;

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

	__is_ischain_mxp_compare_size(device, ldr_frame, *input, &incrop_cfg);
	__is_ischain_mxp_adjust_crop(device, incrop_cfg.w, incrop_cfg.h, &otcrop_cfg.w, &otcrop_cfg.h);

	if ((mcs_output->crop_width != incrop_cfg.w) ||
		(mcs_output->crop_height != incrop_cfg.h) ||
		(mcs_output->width != ((use_out_crop == 1) ? (ldr_frame->stripe_info.stripe_width):(otcrop_cfg.w))) ||
		(mcs_output->height != otcrop_cfg.h))
		mlvinfo("[F%d]WDMA incrop[%d, %d, %d, %d] otcrop[%d, %d, %d, %d], mcs_output:%d,%d,%d,%d\n",
			device, node->vid, ldr_frame->fcount,
			incrop_cfg.x, incrop_cfg.y, incrop_cfg.w, incrop_cfg.h,
			otcrop_cfg.x, otcrop_cfg.y, otcrop_cfg.w, otcrop_cfg.h,
			mcs_output->crop_width, mcs_output->crop_height,
			mcs_output->width, mcs_output->height);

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

	mcs_output->width = otcrop_cfg.w;
	mcs_output->height = otcrop_cfg.h;

	mcs_output->cmd = (use_out_crop & BIT(MCSC_OUT_CROP)); /* for stripe */
	mcs_output->cmd |= (node->request & BIT(MCSC_CROP_TYPE)); /* 0: center crop, 1: freeform crop */

	if (ldr_frame->stripe_info.region_num > 0) {
		struct is_stripe_info *strip_info = &ldr_frame->stripe_info;

		mcs_output->width = strip_info->stripe_width;
#ifdef USE_MCSC_STRIP_OUT_CROP
		mcs_output->full_input_width = incrop_cfg.w; /* for strip */
		mcs_output->full_output_width = otcrop_cfg.w; /* for strip */
#else
		mcs_output->full_input_width = strip_info->stripe_width; /* for strip */
		mcs_output->full_output_width = strip_info->stripe_width; /* for strip */
#endif
		mcs_output->stripe_in_start_pos_x = strip_info->start_pos_x;

		if (strip_info->region_id == 0) {
			mcs_output->stripe_roi_start_pos_x = 0;
			mcs_output->stripe_roi_end_pos_x = mcs_output->stripe_roi_start_pos_x +
				strip_info->stripe_width - STRIPE_MARGIN_WIDTH;
		} else if (strip_info->region_id < strip_info->region_num - 1) {
			/* Middle region */
			mcs_output->stripe_roi_start_pos_x = strip_info->h_pix_num[strip_info->region_id - 1];
			mcs_output->stripe_roi_end_pos_x = mcs_output->stripe_roi_start_pos_x +
				strip_info->stripe_width - STRIPE_MARGIN_WIDTH * 2;
		} else {
			/* Right region */
			mcs_output->stripe_roi_start_pos_x = strip_info->h_pix_num[strip_info->region_id - 1];
			mcs_output->stripe_roi_end_pos_x = mcs_output->stripe_roi_start_pos_x +
				strip_info->stripe_width - STRIPE_MARGIN_WIDTH;
		}
	}

	if (ldr_frame->stripe_info.region_num > 0) {
		mcs_output->dma_stride_y =
			ALIGN(max(node->bytesperline[0],
				(mcs_output->full_output_width * fmt->bitsperpixel[0]) / BITS_PER_BYTE), 16);
		mcs_output->dma_stride_c =
			ALIGN(max(node->bytesperline[1],
				(mcs_output->full_output_width * fmt->bitsperpixel[1]) / BITS_PER_BYTE), 16);
	} else {
		mcs_output->dma_stride_y =
			ALIGN(max(node->bytesperline[0], (otcrop_cfg.w * fmt->bitsperpixel[0]) / BITS_PER_BYTE), 16);
		mcs_output->dma_stride_c =
			ALIGN(max(node->bytesperline[1], (otcrop_cfg.w * fmt->bitsperpixel[1]) / BITS_PER_BYTE), 16);
	}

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


static int is_ischain_mcs_tag(struct is_subdev *subdev,
	void *device_data,
	struct is_frame *frame,
	struct camera2_node *node)
{
	int ret = 0;
	struct is_device_ischain *device;
	IS_DECLARE_PMAP(pmap);

	struct camera2_node *out_node = NULL;
	struct camera2_node *cap_node = NULL;
	u32 pindex = 0;
	int i, dma_type;

	device = (struct is_device_ischain *)device_data;

	if (PABLO_WARN(!subdev))
		return -EINVAL;
	if (PABLO_WARN(!device))
		return -EINVAL;
	if (PABLO_WARN(!device->is_region))
		return -EINVAL;
	if (PABLO_WARN(!frame))
		return -EINVAL;

	mdbgs_ischain(4, "MCSC TAG\n", device);

	IS_INIT_PMAP(pmap);
	out_node = &frame->node_group->leader;

	ret = __mcsc_in_cfg(device, subdev, frame, out_node, pmap);
	if (ret) {
		mlverr("[F%d] mcsc_in_cfg fail. ret %d", device, node->vid,
				frame->fcount, ret);
		return ret;
	}

	out_node->result = 1;

	for (i = 0; i < CAPTURE_NODE_MAX; i++) {
		cap_node = &frame->node_group->capture[i];
		if (!cap_node->vid)
			continue;

		dma_type = __ischain_mcsc_slot(cap_node, &pindex);
		if (dma_type == 2)
			ret = __mcsc_dma_out_cfg(device, frame, cap_node, pindex, pmap, i);

		if (ret) {
			mlverr("[F%d] dma_%s_cfg error\n", device, cap_node->vid,
					frame->fcount,
					(dma_type == 1) ? "in" : "out");
			return ret;
		}

		cap_node->result = 1;
	}

	ret = is_itf_s_param(device, frame, pmap);
	if (ret) {
		mrerr("is_itf_s_param is fail(%d)", device, frame, ret);
		goto p_err;
	}

	return 0;

p_err:
	return ret;
}

static int is_ischain_mcs_get(struct is_subdev *subdev,
	struct is_frame *frame, enum pablo_subdev_get_type type, void *result)
{
	struct camera2_node *node;
	struct is_crop *incrop, *outcrop;

	msrdbgs(1, "GET type: %d\n", subdev, subdev, frame, type);

	switch (type) {
	case PSGT_REGION_NUM:
		node = &frame->node_group->leader;
		incrop = (struct is_crop *)node->input.cropRegion;
		outcrop = (struct is_crop *)node->output.cropRegion;

		*(int *)result = is_calc_region_num(incrop, outcrop, subdev);
		break;
	default:
		break;
	}

	return 0;
}


static const struct is_subdev_ops is_subdev_mcs_ops = {
	.bypass	= NULL,
	.cfg	= NULL,
	.tag	= is_ischain_mcs_tag,
	.get	= is_ischain_mcs_get,
};

const struct is_subdev_ops *pablo_get_is_subdev_mcs_ops(void)
{
	return &is_subdev_mcs_ops;
}
KUNIT_EXPORT_SYMBOL(pablo_get_is_subdev_mcs_ops);

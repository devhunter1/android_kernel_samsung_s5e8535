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

#include <linux/videodev2_exynos_media.h>
#include "is-device-ischain.h"
#include "is-device-sensor.h"
#include "is-subdev-ctrl.h"
#include "is-config.h"
#include "is-param.h"
#include "is-video.h"
#include "is-type.h"
#include "pablo-hw-itp.h"
#include "is-stripe.h"

static int __ischain_itp_slot(struct camera2_node *node, u32 *pindex)
{
	int ret = 0;

	switch (node->vid) {
	case IS_VIDEO_ISP0:
		*pindex = PARAM_ISP_DMA_INPUT;
		ret = 1;
		break;
	case IS_LVN_ITP_DRC:
		*pindex = PARAM_ISP_RDMA_DRC;
		ret = 1;
		break;
	case IS_LVN_ITP_YUV:
		*pindex = PARAM_ISP_WDMA_OUTPUT;
		ret = 2;
		break;
	case IS_LVN_ITP_CR:
		ret = 0;
		break;
	default:
		ret = 0;
		break;
	}

	return ret;
}

static int __itp_otf_out_cfg(struct is_device_ischain *device, struct is_subdev *leader,
	struct is_frame *ldr_frame, struct camera2_node *node, u32 pindex, IS_DECLARE_PMAP(pmap))
{
	struct param_otf_output *otf_out;
	struct is_crop *incrop;
	struct is_group *group;

	if (PABLO_WARN(!device))
		return -EINVAL;

	if (PABLO_WARN(!ldr_frame))
		return -EINVAL;

	if (PABLO_WARN(!node))
		return -EINVAL;

	set_bit(pindex, pmap);

	group = container_of(leader, struct is_group, leader);
	otf_out = is_itf_g_param(device, ldr_frame, pindex);

	if (test_bit(IS_GROUP_OTF_OUTPUT, &group->state) &&
		!test_bit(IS_GROUP_VOTF_OUTPUT, &group->state))
		otf_out->cmd = OTF_OUTPUT_COMMAND_ENABLE;
	else
		otf_out->cmd = OTF_OUTPUT_COMMAND_DISABLE;

	if (!otf_out->cmd)
		return 0;

	incrop = (struct is_crop *)node->input.cropRegion;
	if (IS_NULL_CROP(incrop)) {
		mlverr("incrop is NULL", device, node->vid);
		return -EINVAL;
	}

	if (IS_ENABLED(CONFIG_CHAIN_STRIPE_PROCESSING) && ldr_frame->stripe_info.region_num)
		otf_out->width = ldr_frame->stripe_info.out.crop_width;
	else
		otf_out->width = incrop->w;

	otf_out->height = incrop->h;
	otf_out->format = OTF_YUV_FORMAT;
	otf_out->bitwidth = OTF_OUTPUT_BIT_WIDTH_8BIT;
	otf_out->order = OTF_INPUT_ORDER_BAYER_GR_BG;

	return 0;
}

static int __itp_dma_in_cfg(struct is_device_ischain *device,
	struct is_subdev *leader,
	struct is_frame *ldr_frame,
	struct camera2_node *node,
	u32 pindex,
	IS_DECLARE_PMAP(pmap))
{
	struct is_fmt *fmt;
	struct param_dma_input *dma_input;
	struct param_stripe_input *stripe_input = NULL;
	struct is_crop *incrop, *otcrop;
	struct is_param_region *param_region;
	struct is_crop in_cfg, incrop_cfg, otcrop_cfg;
	u32 hw_format = DMA_INOUT_FORMAT_BAYER;
	u32 hw_bitwidth = DMA_INOUT_BIT_WIDTH_16BIT;
	u32 hw_sbwc = DMA_INPUT_SBWC_DISABLE;
	u32 hw_msb;
	u32 hw_order, flag_extra, flag_pixel_size;
	u32 crop_width, crop_x;
	u32 offset_x, crop_x_align;
	int i;
	int ret = 0;
	bool stripe_enabled;

	if (PABLO_WARN(!device) || PABLO_WARN(!ldr_frame) || PABLO_WARN(!node))
		return -EINVAL;

	dma_input = is_itf_g_param(device, ldr_frame, pindex);
	if (PABLO_WARN(!dma_input))
		return -EINVAL;

	if (dma_input->cmd != node->request)
		mlvinfo("[F%d] RDMA enable: %d -> %d\n", device,
			node->vid, ldr_frame->fcount,
			dma_input->cmd, node->request);

	dma_input->cmd = DMA_INPUT_COMMAND_DISABLE;
	set_bit(pindex, pmap);

	if (!node->request)
		return 0;

	/* Crop regions */
	incrop = (struct is_crop *)node->input.cropRegion;
	if (!incrop) {
		mlverr("incrop ptr is NULL", device, node->vid);
		return -EINVAL;
	} else if (IS_NULL_CROP(incrop)) {
		incrop->x = 0;
		incrop->y = 0;
		incrop->w = leader->input.width;
		incrop->h = leader->input.height;
		mlverr("incrop is NULL (forcely set: %d, %d)", device, node->vid,
			incrop->w, incrop->h);
	}

	otcrop = (struct is_crop *)node->output.cropRegion;
	if (!otcrop || IS_NULL_CROP(otcrop)) {
		mlvwarn("otcrop is NULL", device, node->vid);
		otcrop = incrop;
	}

	incrop_cfg = *incrop;
	otcrop_cfg = *otcrop;

	/* Format */
	fmt = is_find_format(node->pixelformat, node->flags);
	if (!fmt) {
		merr("pixel format(0x%x) is not found", device, node->pixelformat);
		return -EINVAL;
	}

	hw_format = fmt->hw_format;
	hw_bitwidth = fmt->hw_bitwidth;
	hw_msb = fmt->bitsperpixel[0] - 1;

	param_region = &device->is_region->parameter;
	hw_order = param_region->sensor.config.pixel_order;

	flag_pixel_size = node->flags & PIXEL_TYPE_SIZE_MASK;
	flag_extra = (node->flags & PIXEL_TYPE_EXTRA_MASK) >> PIXEL_TYPE_EXTRA_SHIFT;

	if (flag_extra)
		hw_sbwc = (SBWC_BASE_ALIGN_MASK_LLC_OFF | flag_extra);

	if (dma_input->format != hw_format)
		mlvinfo("[F%d]RDMA format: %d -> %d\n", device,
			node->vid, ldr_frame->fcount, dma_input->format, hw_format);
	if (dma_input->bitwidth != hw_bitwidth)
		mlvinfo("[F%d]RDMA bitwidth: %d -> %d\n", device,
			node->vid, ldr_frame->fcount, dma_input->bitwidth, hw_bitwidth);
	if (dma_input->sbwc_type != hw_sbwc)
		mlvinfo("[F%d]RDMA sbwc_type: %d -> %d\n", device,
			node->vid, ldr_frame->fcount, dma_input->sbwc_type, hw_sbwc);

	/* Input size */
	in_cfg.x = 0;
	in_cfg.y = 0;
	if (node->width && node->height) {
		in_cfg.w = node->width;
		in_cfg.h = node->height;
	} else {
		in_cfg.w = incrop_cfg.w;
		in_cfg.h = incrop_cfg.h;
	}

	stripe_enabled = IS_ENABLED(CONFIG_CHAIN_STRIPE_PROCESSING) &&
			 ldr_frame->stripe_info.region_num &&
			 node->vid == IS_VIDEO_ISP0;

	/* Stripe cfg (only when stripe is enabled for this path) */
	if (stripe_enabled)
		is_ischain_g_stripe_cfg(ldr_frame, node, &in_cfg, &incrop_cfg, &otcrop_cfg);

	/*
	 * Compute crop_x/crop_width.
	 * IMPORTANT: do not mutate ldr_frame->stripe_info here.
	 */
	if (stripe_enabled) {
		const struct is_stripe_info *si = &ldr_frame->stripe_info;
		u32 out_offset_x = si->out.offset_x;
		u32 out_crop_x = si->out.crop_x;
		u32 out_crop_w = si->out.crop_width;

		offset_x = ALIGN(out_offset_x, STRIPE_WIDTH_ALIGN);
		crop_x_align = offset_x - out_offset_x;

		out_crop_x += crop_x_align;
		out_crop_w -= crop_x_align;

		crop_x = out_crop_x;
		crop_width = out_crop_w;

		if (incrop_cfg.w != otcrop_cfg.w) {
			u32 ratio = GET_ZOOM_RATIO(otcrop_cfg.w, incrop_cfg.w);
			u32 in_crop_x = si->in.crop_x;
			u32 in_crop_w = si->in.crop_width;
			u32 in_align = ALIGN(GET_SCALED_SIZE(crop_x_align, ratio), 2);

			if (si->region_id) {
				in_crop_x += in_align;
				in_crop_w -= in_align;
			}

			crop_x = in_crop_x;
			crop_width = in_crop_w;
		}
	} else {
		crop_x = incrop_cfg.x;
		crop_width = incrop_cfg.w;
	}

	/* DMA input param */
	dma_input->cmd = DMA_INPUT_COMMAND_ENABLE;
	dma_input->format = hw_format;
	dma_input->bitwidth = hw_bitwidth;
	dma_input->msb = hw_msb;
	dma_input->sbwc_type = hw_sbwc;
	dma_input->order = hw_order;
	dma_input->plane = fmt->hw_plane;
	dma_input->width = in_cfg.w;
	dma_input->height = in_cfg.h;
	dma_input->dma_crop_offset = (incrop_cfg.x << 16) | (incrop_cfg.y << 0);
	dma_input->dma_crop_width = incrop_cfg.w;
	dma_input->dma_crop_height = incrop_cfg.h;
	dma_input->bayer_crop_offset_x = crop_x;
	dma_input->bayer_crop_offset_y = incrop_cfg.y;
	dma_input->bayer_crop_width = crop_width;
	dma_input->bayer_crop_height = incrop_cfg.h;

	/* Keep current behavior (as-is): stride uses width */
	dma_input->stride_plane0 = incrop_cfg.w;
	dma_input->stride_plane1 = incrop_cfg.w;
	dma_input->stride_plane2 = incrop_cfg.w;

	/* VOTF of slave in is always disabled */
	dma_input->v_otf_enable = OTF_INPUT_COMMAND_DISABLE;

	/* Update stripe_input */
	if (node->vid == IS_VIDEO_ISP0 && IS_ENABLED(CONFIG_CHAIN_STRIPE_PROCESSING)) {
		stripe_input = is_itf_g_param(device, ldr_frame, PARAM_ISP_STRIPE_INPUT);
		if (PABLO_WARN(!stripe_input))
			return -EINVAL;

		if (ldr_frame->stripe_info.region_num) {
			stripe_input->index = ldr_frame->stripe_info.region_id;
			stripe_input->total_count = ldr_frame->stripe_info.region_num;

			if (!ldr_frame->stripe_info.region_id) {
				stripe_input->stripe_roi_start_pos_x[0] = 0;
				for (i = 1; i < ldr_frame->stripe_info.region_num; ++i)
					stripe_input->stripe_roi_start_pos_x[i] =
						ldr_frame->stripe_info.h_pix_num[i - 1];
				stripe_input->stripe_roi_start_pos_x[i] = otcrop_cfg.w;
			}

			stripe_input->left_margin = ldr_frame->stripe_info.in.left_margin;
			stripe_input->right_margin = ldr_frame->stripe_info.in.right_margin;
			stripe_input->start_pos_x = ldr_frame->stripe_info.start_pos_x;
			stripe_input->full_width = in_cfg.w;
			stripe_input->full_height = in_cfg.h;
			stripe_input->full_incrop_width = incrop_cfg.w;
			stripe_input->full_incrop_height = incrop_cfg.h;
		} else {
			/* Non-stripe frame: clear stale values explicitly */
			stripe_input->index = 0;
			stripe_input->total_count = 0;
			stripe_input->left_margin = 0;
			stripe_input->right_margin = 0;
			stripe_input->start_pos_x = 0;
			stripe_input->full_width = 0;
			stripe_input->full_height = 0;
			stripe_input->full_incrop_width = 0;
			stripe_input->full_incrop_height = 0;
			for (i = 0; i <= MAX_STRIPE_REGION_NUM; i++)
				stripe_input->stripe_roi_start_pos_x[i] = 0;
		}

		pablo_update_repeat_param(ldr_frame, stripe_input);
		set_bit(PARAM_ISP_STRIPE_INPUT, pmap);
	}

	return ret;
}

static int __itp_dma_out_cfg(struct is_device_ischain *device,
	struct is_subdev *leader,
	struct is_frame *frame,
	struct camera2_node *node,
	struct is_stripe_info *stripe_info,
	u32 pindex,
	IS_DECLARE_PMAP(pmap),
	int index)
{
	struct is_fmt *fmt;
	struct param_dma_output *dma_output;
	struct is_crop *incrop, *otcrop;
	struct is_group *group;
	struct is_crop otcrop_cfg;
	u32 hw_format = DMA_INOUT_FORMAT_BAYER;
	u32 hw_bitwidth = DMA_INOUT_BIT_WIDTH_16BIT;
	u32 hw_sbwc = DMA_INPUT_SBWC_DISABLE;
	u32 hw_plane, hw_msb, hw_order, flag_extra;
	u32 width;
	int ret = 0;

	if (PABLO_WARN(!frame))
		return -EINVAL;

	if (PABLO_WARN(!node))
		return -EINVAL;

	dma_output = is_itf_g_param(device, frame, pindex);
	if (dma_output->cmd != node->request)
		mlvinfo("[F%d] WDMA enable: %d -> %d\n", device,
			node->vid, frame->fcount,
			dma_output->cmd, node->request);
	dma_output->cmd = DMA_OUTPUT_COMMAND_DISABLE;

	set_bit(pindex, pmap);

	if (!node->request)
		return 0;

	incrop = (struct is_crop *)node->input.cropRegion;
	otcrop = (struct is_crop *)node->output.cropRegion;
	if (IS_NULL_CROP(otcrop)) {
		mlverr("[F%d][%d] otcrop is NULL (%d, %d, %d, %d), disable DMA",
			device, node->vid, frame->fcount, pindex,
			otcrop->x, otcrop->y, otcrop->w, otcrop->h);
		otcrop->x = otcrop->y = 0;
		otcrop->w = leader->input.width;
		otcrop->h = leader->input.height;
		dma_output->cmd = DMA_OUTPUT_COMMAND_DISABLE;
	}
	otcrop_cfg = *otcrop;
	width = otcrop_cfg.w;
	if (IS_NULL_CROP(incrop)) {
		mlverr("[F%d][%d] incrop is NULL (%d, %d, %d, %d), disable DMA",
			device, node->vid, frame->fcount, pindex,
			incrop->x, incrop->y, incrop->w, incrop->h);
		incrop->x = 0;
		incrop->y = 0;
		incrop->w = leader->input.width;
		incrop->h = leader->input.height;
		dma_output->cmd = DMA_OUTPUT_COMMAND_DISABLE;
	}

	fmt = is_find_format(node->pixelformat, node->flags);

	if (!fmt) {
		merr("pixelformat(%c%c%c%c) is not found", device,
			(char)((node->pixelformat >> 0) & 0xFF),
			(char)((node->pixelformat >> 8) & 0xFF),
			(char)((node->pixelformat >> 16) & 0xFF),
			(char)((node->pixelformat >> 24) & 0xFF));
		return -EINVAL;
	}
	hw_format = fmt->hw_format;
	hw_bitwidth = fmt->hw_bitwidth;
	hw_msb = fmt->bitsperpixel[0] - 1;
	hw_order = fmt->hw_order;
	hw_plane = fmt->hw_plane;
	/* pixel type [0:5] : pixel size, [6:7] : extra */
	flag_extra = (node->flags & PIXEL_TYPE_EXTRA_MASK) >> PIXEL_TYPE_EXTRA_SHIFT;

	if (flag_extra)
		hw_sbwc = (SBWC_BASE_ALIGN_MASK_LLC_OFF | flag_extra);

	if (dma_output->format != hw_format)
		mlvinfo("[F%d]WDMA format: %d -> %d\n", device,
			node->vid, frame->fcount,
			dma_output->format, hw_format);
	if (dma_output->bitwidth != hw_bitwidth)
		mlvinfo("[F%d]WDMA bitwidth: %d -> %d\n", device,
			node->vid, frame->fcount,
			dma_output->bitwidth, hw_bitwidth);
	if (dma_output->sbwc_type != hw_sbwc)
		mlvinfo("[F%d]WDMA sbwc_type: %d -> %d\n", device,
				node->vid, frame->fcount,
				dma_output->sbwc_type, hw_sbwc);
	if (!stripe_info->region_num && ((dma_output->width != otcrop->w) ||
	    (dma_output->height != otcrop->h)))
		mlvinfo("[F%d]WDMA otcrop[%d, %d, %d, %d]\n", device,
			node->vid, frame->fcount,
			otcrop->x, otcrop->y, otcrop->w, otcrop->h);

	dma_output->cmd = DMA_OUTPUT_COMMAND_ENABLE;

	group = container_of(leader, struct is_group, leader);
	if (test_bit(IS_GROUP_OTF_OUTPUT, &group->state)) {
		if (test_bit(IS_GROUP_VOTF_OUTPUT, &group->state))
			dma_output->v_otf_enable = OTF_OUTPUT_COMMAND_ENABLE;
		else
			dma_output->v_otf_enable = OTF_OUTPUT_COMMAND_DISABLE;
	} else {
		dma_output->v_otf_enable = OTF_OUTPUT_COMMAND_DISABLE;
	}

	dma_output->format = hw_format;
	dma_output->bitwidth = hw_bitwidth;
	dma_output->msb = hw_msb;
	dma_output->sbwc_type = hw_sbwc;
	dma_output->order = hw_order;
	dma_output->plane = hw_plane;
	dma_output->width = otcrop_cfg.w;
	dma_output->height = otcrop_cfg.h;
	dma_output->dma_crop_offset_x = 0;
	dma_output->dma_crop_offset_y = 0;
	dma_output->dma_crop_width = otcrop_cfg.w;
	dma_output->dma_crop_height = otcrop_cfg.h;

	/* HW Constraint Check */
	if (dma_output->format != DMA_INOUT_FORMAT_YUV422 ||
			dma_output->bitwidth != DMA_INOUT_BIT_WIDTH_8BIT) {
		mlverr("[F%d] Invalid PixelFormat(%c%c%c%c) (%d)bit\n", device,
			node->vid, frame->fcount,
			(char)((node->pixelformat >> 0) & 0xFF),
			(char)((node->pixelformat >> 8) & 0xFF),
			(char)((node->pixelformat >> 16) & 0xFF),
			(char)((node->pixelformat >> 24) & 0xFF),
			dma_output->bitwidth);
		ret = -EINVAL;
	}

	return ret;
}

static int is_ischain_isp_tag(struct is_subdev *subdev,
	void *device_data,
	struct is_frame *frame,
	struct camera2_node *node)
{
	int ret = 0;
	struct is_group *group;
	/* struct is_crop *incrop; */
	struct is_device_ischain *device;
	IS_DECLARE_PMAP(pmap);
	struct camera2_node *out_node = NULL;
	struct camera2_node *cap_node = NULL;
	u32 pindex = 0;
	int i, dma_type;
	struct param_control *control;

	device = (struct is_device_ischain *)device_data;

	if (PABLO_WARN(!subdev))
		return -EINVAL;

	if (PABLO_WARN(!device))
		return -EINVAL;

	if (PABLO_WARN(!device->is_region))
		return -EINVAL;

	if (PABLO_WARN(!frame))
		return -EINVAL;

	mdbgs_ischain(4, "ITP TAG\n", device);

	group = container_of(subdev, struct is_group, leader);
	IS_INIT_PMAP(pmap);

	control = is_itf_g_param(device, frame, PARAM_ISP_CONTROL);
	if (test_bit(IS_GROUP_STRGEN_INPUT, &group->state))
		control->strgen = CONTROL_COMMAND_START;
	else
		control->strgen = CONTROL_COMMAND_STOP;

	set_bit(PARAM_ISP_CONTROL, pmap);

	out_node = &frame->node_group->leader;

	ret = __itp_otf_out_cfg(device, subdev, frame, out_node, PARAM_ISP_OTF_OUTPUT, pmap);
	if (ret) {
		mlverr("[F%d] otf_out_cfg error\n", device, subdev->vid, frame->fcount);
		goto p_err;
	}

	ret = __itp_dma_in_cfg(device, subdev, frame, out_node, PARAM_ISP_DMA_INPUT, pmap);
	if (ret) {
		mlverr("[F%d] dma_in_cfg error\n", device, subdev->vid, frame->fcount);
		goto p_err;
	}

	out_node->result = 1;

	for (i = 0; i < CAPTURE_NODE_MAX; i++) {
		cap_node = &frame->node_group->capture[i];

		if (!cap_node->vid)
			continue;

		dma_type = __ischain_itp_slot(cap_node, &pindex);
		if (dma_type == 1) {
			ret = __itp_dma_in_cfg(device, subdev, frame, cap_node, pindex, pmap);
		} else if (dma_type == 2) {
			ret = __itp_dma_out_cfg(device, subdev, frame, cap_node,
				&frame->stripe_info, pindex, pmap, i);
		} else {
			if (IRTA_CALL && cap_node->vid == IS_LVN_ITP_CR &&
				!cap_node->request) {
				mlverr("[F%d] rta info node is disabled", device, cap_node->vid,
					frame->fcount);
				ret = -EINVAL;
				goto p_err;
			}
		}

		if (ret) {
			mlverr("[F%d] dma_%s_cfg error\n", device, cap_node->vid, frame->fcount,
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

static int is_ischain_isp_get(struct is_subdev *subdev,
			       struct is_frame *frame,
			       enum pablo_subdev_get_type type,
			       void *result)
{
	struct camera2_node *node;
	struct is_crop *incrop, *outcrop;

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

const struct is_subdev_ops is_subdev_isp_ops = {
	.bypass	= NULL,
	.cfg = NULL,
	.tag = is_ischain_isp_tag,
	.get = is_ischain_isp_get,
};

const struct is_subdev_ops *pablo_get_is_subdev_isp_ops(void)
{
	return &is_subdev_isp_ops;
}
KUNIT_EXPORT_SYMBOL(pablo_get_is_subdev_isp_ops);

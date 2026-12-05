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

#include "is-devicemgr.h"
#include "is-device-sensor.h"
#include "is-subdev-ctrl.h"
#include "is-config.h"
#include "is-param.h"
#include "is-video.h"
#include "is-type.h"
#include "is-hw.h"
#include "is-stripe.h"
#include "is-vendor.h"
#define IPP_LINE_BUFFER_MAX	7487

static void ipp_ctl_cfg(struct is_device_ischain *device,
		struct is_group *group,
		enum is_param pindex,
		IS_DECLARE_PMAP(pmap))
{
	struct param_control *control = is_itf_g_param(device, NULL, pindex);

	if (test_bit(IS_GROUP_START, &group->state)) {
		control->cmd = CONTROL_COMMAND_START;
		control->bypass = CONTROL_BYPASS_DISABLE;
	} else {
		control->cmd = CONTROL_COMMAND_STOP;
		control->bypass = CONTROL_BYPASS_DISABLE;
	}

	set_bit(pindex, pmap);
}

static int ipp_otf_in_cfg(struct is_device_ischain *device,
		struct is_group *group,
		struct is_frame *ldr_frame,
		struct camera2_node *node,
		enum is_param pindex,
		IS_DECLARE_PMAP(pmap))
{
	struct is_device_sensor *sensor;
	struct param_sensor_config *ss_cfg;
	struct param_otf_input *otf_in;
	struct is_crop *incrop;

	if (PABLO_WARN(!node))
		return -EINVAL;

	sensor = device->sensor;
	ss_cfg = is_itf_g_param(device, NULL, PARAM_SENSOR_CONFIG);
	otf_in = is_itf_g_param(device, ldr_frame, pindex);

	if (!test_bit(IS_GROUP_OTF_INPUT, &group->state) ||
			test_bit(IS_GROUP_VOTF_INPUT, &group->state))
		otf_in->cmd = OTF_INPUT_COMMAND_DISABLE;
	else
		otf_in->cmd = OTF_INPUT_COMMAND_ENABLE;

	set_bit(pindex, pmap);

	if (!otf_in->cmd)
		return 0;

	incrop = (struct is_crop *)node->input.cropRegion;
	if (IS_NULL_CROP(incrop)) {
		mlverr("[F%d] incrop is NULL", device, node->vid, ldr_frame->fcount);
		return -EINVAL;
	}

	if ((otf_in->bayer_crop_width != incrop->w) ||
			(otf_in->bayer_crop_height != incrop->h))
		mlvinfo("[F%d] OTF in bcrop[%d, %d, %d, %d]\n",
				device, node->vid, ldr_frame->fcount,
				incrop->x, incrop->y,
				incrop->w, incrop->h);

	otf_in->width = is_sensor_g_bns_width(sensor);
	otf_in->height = is_sensor_g_bns_height(sensor);
	otf_in->offset_x = 0;
	otf_in->offset_y = 0;
	otf_in->physical_width = otf_in->width;
	otf_in->physical_height = otf_in->height;
	otf_in->format = OTF_INPUT_FORMAT_BAYER;
	otf_in->order = ss_cfg->pixel_order;
	otf_in->bayer_crop_offset_x = incrop->x;
	otf_in->bayer_crop_offset_y = incrop->y;
	otf_in->bayer_crop_width = incrop->w;
	otf_in->bayer_crop_height = incrop->h;

	if (sensor->cfg[sensor->nfi_toggle] &&
		sensor->cfg[sensor->nfi_toggle]->input[CSI_VIRTUAL_CH_0].hwformat ==
			HW_FORMAT_RAW12)
		otf_in->bitwidth = OTF_INPUT_BIT_WIDTH_12BIT;
	else
		otf_in->bitwidth = OTF_INPUT_BIT_WIDTH_10BIT;

	return 0;
}

static int ipp_dma_in_cfg(struct is_device_ischain *device,
		struct is_group *group,
		struct is_subdev *leader,
		struct is_frame *ldr_frame,
		struct camera2_node *node,
		enum is_param pindex,
		IS_DECLARE_PMAP(pmap))
{
	struct param_sensor_config *ss_cfg;
	struct param_dma_input *dma_in;
	struct is_crop *incrop;
	struct param_stripe_input *stripe_input;
	struct is_crop *otcrop;
	struct is_crop in_cfg, incrop_cfg, otcrop_cfg;
	bool stripe_enabled;
	int i;

	struct is_fmt *fmt;
	u32 hw_bitwidth;

	ss_cfg = is_itf_g_param(device, NULL, PARAM_SENSOR_CONFIG);
	dma_in = is_itf_g_param(device, ldr_frame, pindex);

	if (test_bit(IS_GROUP_VOTF_INPUT, &group->state)) {
		dma_in->cmd = DMA_INPUT_COMMAND_ENABLE;
		dma_in->v_otf_enable = DMA_INPUT_VOTF_ENABLE;
	} else if (test_bit(IS_GROUP_OTF_INPUT, &group->state)) {
		dma_in->cmd = DMA_INPUT_COMMAND_DISABLE;
		dma_in->v_otf_enable = DMA_INPUT_VOTF_DISABLE;
	} else {
		if (dma_in->cmd != node->request)
			mlvinfo("[F%d] RDMA enable: %d -> %d\n", device, node->vid,
					ldr_frame ? ldr_frame->fcount : -1,
					dma_in->cmd, node->request);

		dma_in->cmd = node->request;
		dma_in->v_otf_enable = DMA_INPUT_VOTF_DISABLE;
	}

	set_bit(pindex, pmap);

	if (!dma_in->cmd)
		return 0;

	incrop = (struct is_crop *)node->input.cropRegion;
	if (IS_NULL_CROP(incrop)) {
		mlverr("[F%d] incrop is NULL", device, node->vid,
					ldr_frame ? ldr_frame->fcount : -1);
		return -EINVAL;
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
		mlverr("[F%d] pixelformat(%c%c%c%c) is not found", device, node->vid,
				ldr_frame ? ldr_frame->fcount : -1,
				(char)((node->pixelformat >> 0) & 0xFF),
				(char)((node->pixelformat >> 8) & 0xFF),
				(char)((node->pixelformat >> 16) & 0xFF),
				(char)((node->pixelformat >> 24) & 0xFF));
		return -EINVAL;
	}

	hw_bitwidth = fmt->hw_bitwidth;

	if (dma_in->format != fmt->hw_format)
		mlvinfo("[F%d] RDMA format: %d -> %d\n", device, node->vid,
				ldr_frame ? ldr_frame->fcount : -1,
				dma_in->format, fmt->hw_format);
	if (dma_in->bitwidth != hw_bitwidth)
		mlvinfo("[F%d] RDMA bitwidth: %d -> %d\n", device, node->vid,
				ldr_frame ? ldr_frame->fcount : -1,
				dma_in->bitwidth, hw_bitwidth);
	if ((dma_in->dma_crop_width != incrop->w) ||
			(dma_in->dma_crop_height != incrop->h))
		mlvinfo("[F%d] RDMA bcrop[%d, %d, %d, %d]\n", device, node->vid,
				ldr_frame ? ldr_frame->fcount : -1,
				incrop->x, incrop->y, incrop->w, incrop->h);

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
			 ldr_frame->stripe_info.region_num && (node->vid == IS_VIDEO_3AA0 ||
			 node->vid == IS_VIDEO_3AA1);

	if (IS_ENABLED(CONFIG_CHAIN_STRIPE_PROCESSING) &&
		(node->vid == IS_VIDEO_3AA0 || node->vid == IS_VIDEO_3AA1)) {
		is_ischain_g_stripe_cfg(ldr_frame, node, &in_cfg, &incrop_cfg, &otcrop_cfg);
		stripe_input = is_itf_g_param(device, ldr_frame, PARAM_3AA_STRIPE_INPUT);
		if (PABLO_WARN(!stripe_input))
			return -EINVAL;

		if (ldr_frame->stripe_info.region_num) {
			stripe_input->index = ldr_frame->stripe_info.region_id;
			stripe_input->total_count = ldr_frame->stripe_info.region_num;

			if (ldr_frame->stripe_info.region_id == 0) {
				stripe_input->stripe_roi_start_pos_x[0] = 0;
				for (i = 1; i < ldr_frame->stripe_info.region_num; ++i) {
					stripe_input->stripe_roi_start_pos_x[i] =
						ldr_frame->stripe_info.h_pix_num[i - 1];
				}
				stripe_input->stripe_roi_start_pos_x[i] = in_cfg.w;
			}

			stripe_input->left_margin = ldr_frame->stripe_info.in.left_margin;
			stripe_input->right_margin = ldr_frame->stripe_info.in.right_margin;
			stripe_input->start_pos_x  = ldr_frame->stripe_info.start_pos_x;
			stripe_input->full_width = in_cfg.w;
			stripe_input->full_height = in_cfg.h;
			stripe_input->full_incrop_width = incrop_cfg.w;
			stripe_input->full_incrop_height = incrop_cfg.h;
		} else {
			memset(stripe_input, 0, sizeof(*stripe_input));
		}

		pablo_update_repeat_param(ldr_frame, stripe_input);
		set_bit(PARAM_3AA_STRIPE_INPUT, pmap);
	}

	/* DMA input param */
	dma_in->format = fmt->hw_format;
	dma_in->bitwidth = hw_bitwidth;
	dma_in->msb = fmt->bitsperpixel[0] - 1;
	dma_in->order = ss_cfg->pixel_order;
	dma_in->plane = 1;

	dma_in->width = leader->input.width;
	dma_in->height = leader->input.height;
	dma_in->dma_crop_offset = 0;
	dma_in->dma_crop_width = leader->input.width;
	dma_in->dma_crop_height = leader->input.height;
	dma_in->bayer_crop_offset_x = incrop->x;
	dma_in->bayer_crop_offset_y = incrop->y;
	dma_in->bayer_crop_width = incrop->w;
	dma_in->bayer_crop_height = incrop->h;

	return 0;
}

static int ipp_dma_out_cfg(struct is_device_ischain *device,
		struct is_subdev *leader,
		struct is_frame *ldr_frame,
		struct camera2_node *node,
		enum is_param pindex,
		IS_DECLARE_PMAP(pmap))
{
	struct param_dma_output *dma_out;
	struct is_crop *incrop, *otcrop;
	struct is_fmt *fmt;

	dma_out = is_itf_g_param(device, ldr_frame, pindex);
	if (dma_out->cmd != node->request)
		mlvinfo("[F%d] WDMA enable: %d -> %d\n", device, node->vid,
				ldr_frame->fcount, dma_out->cmd, node->request);

	dma_out->cmd = node->request;

	set_bit(pindex, pmap);

	incrop = (struct is_crop *)node->input.cropRegion;
	if (IS_NULL_CROP(incrop)) {
		mlverr("[F%d] incrop is NULL", device, node->vid, ldr_frame->fcount);
		incrop->x = incrop->y = 0;
		incrop->w = leader->input.width;
		incrop->h = leader->input.height;
		dma_out->cmd = DMA_OUTPUT_COMMAND_DISABLE;
		return -EINVAL;
	}

	otcrop = (struct is_crop *)node->output.cropRegion;
	if (IS_NULL_CROP(otcrop)) {
		mlverr("[F%d] otcrop is NULL", device, node->vid, ldr_frame->fcount);
		otcrop->x = otcrop->y = 0;
		otcrop->w = leader->input.width;
		otcrop->h = leader->input.height;
		dma_out->cmd = DMA_OUTPUT_COMMAND_DISABLE;
		return -EINVAL;
	}

	fmt = is_find_format(node->pixelformat, node->flags);
	if (!fmt) {
		mlverr("[F%d] pixelformat(%c%c%c%c) is not found", device, node->vid,
				ldr_frame->fcount,
				(char)((node->pixelformat >> 0) & 0xFF),
				(char)((node->pixelformat >> 8) & 0xFF),
				(char)((node->pixelformat >> 16) & 0xFF),
				(char)((node->pixelformat >> 24) & 0xFF));
		dma_out->cmd = DMA_OUTPUT_COMMAND_DISABLE;
		return -EINVAL;
	}

	if (dma_out->format != fmt->hw_format)
		mlvinfo("[F%d] WDMA format: %d -> %d\n", device, node->vid,
				ldr_frame->fcount, dma_out->format, fmt->hw_format);
	if (dma_out->bitwidth != fmt->hw_bitwidth)
		mlvinfo("[F%d] WDMA bitwidth: %d -> %d\n", device, node->vid,
				ldr_frame->fcount, dma_out->bitwidth, fmt->hw_bitwidth);
	if ((dma_out->dma_crop_width != incrop->w) || (dma_out->dma_crop_height != incrop->h))
		mlvinfo("[F%d] WDMA incrop[%d, %d, %d, %d]\n", device, node->vid,
				ldr_frame->fcount, incrop->x, incrop->y, incrop->w, incrop->h);
	if ((dma_out->width != otcrop->w) || (dma_out->height != otcrop->h))
		mlvinfo("[F%d] WDMA otcrop[%d, %d, %d, %d]\n", device, node->vid,
				ldr_frame->fcount, otcrop->x, otcrop->y, otcrop->w, otcrop->h);


	dma_out->format = fmt->hw_format;
	dma_out->bitwidth = fmt->hw_bitwidth;
	dma_out->msb = fmt->bitsperpixel[0] - 1;
	dma_out->order = fmt->hw_order;
	dma_out->plane = fmt->hw_plane;
	dma_out->dma_crop_offset_x = incrop->x;
	dma_out->dma_crop_offset_y = incrop->y;
	dma_out->dma_crop_width = incrop->w;
	dma_out->dma_crop_height = incrop->h;
	dma_out->width = otcrop->w;
	dma_out->height = otcrop->h;
	dma_out->stride_plane0 = node->width;
	dma_out->stride_plane1 = node->width;
	dma_out->stride_plane2 = node->width;
	dma_out->crop_enable = 0;

	return 0;
}

static int is_ischain_ipp_is_valid_vid(u32 l_vid, u32 c_vid)
{
	u32 min_vid, max_vid;

	switch (l_vid) {
	case IS_VIDEO_3AA0:
		min_vid = IS_LVN_IPP0_ZSL;
		max_vid = IS_LVN_IPP0_DRC_STRP;
		break;
	case IS_VIDEO_3AA1:
		min_vid = IS_LVN_IPP1_ZSL;
		max_vid = IS_LVN_IPP1_DRC_STRP;
		break;
	default:
		return 0;
	}

	return (c_vid >= min_vid && c_vid <= max_vid);
}

static int is_ischain_ipp_g_pindex(u32 vid, u32 *pindex)
{
	switch (vid) {
	case IS_LVN_IPP0_ZSL:
	case IS_LVN_IPP1_ZSL:
		*pindex = PARAM_3AA_WDMA_ZSL;
		return 2;
	case IS_LVN_IPP0_STRP:
	case IS_LVN_IPP1_STRP:
		*pindex = PARAM_3AA_WDMA_STRP;
		return 2;
	case IS_LVN_IPP0_STAT:
	case IS_LVN_IPP1_STAT:
		*pindex = PARAM_3AA_WDMA_STAT;
		return 2;
	case IS_LVN_IPP0_DRC_ZSL:
	case IS_LVN_IPP1_DRC_ZSL:
		*pindex = PARAM_3AA_WDMA_DRC_ZSL;
		return 2;
	case IS_LVN_IPP0_DRC_STRP:
	case IS_LVN_IPP1_DRC_STRP:
		*pindex = PARAM_3AA_WDMA_DRC_STRP;
		return 2;
	default:
		*pindex = 0;
		return 0;
	};
}

static int is_ischain_ipp_tag(struct is_subdev *subdev,
		void *device_data,
		struct is_frame *frame,
		struct camera2_node *l_node)
{
	int ret;
	struct is_device_ischain *device = (struct is_device_ischain *)device_data;
	struct is_group *group;
	struct camera2_node *node;
	enum is_param pindex;
	struct is_param_region *param_region;
	struct is_sub_frame *sframe;
	struct is_crop *incrop;
	dma_addr_t *dva;
	u32 calibrated_width, calibrated_height;
	u32 sensor_binning_ratio_x, sensor_binning_ratio_y;
	u32 bns_binning_ratio_x, bns_binning_ratio_y;
	u32 binned_sensor_width, binned_sensor_height;
	u32 cap_i;
	IS_DECLARE_PMAP(pmap);

	group = container_of(subdev, struct is_group, leader);
	IS_INIT_PMAP(pmap);

	mdbgs_ischain(4, "IPP TAG\n", device);

	/* control cfg */
	pindex = PARAM_3AA_CONTROL;
	ipp_ctl_cfg(device, group, pindex, pmap);

	/* OTF in cfg */
	node = &frame->shot_ext->node_group.leader;
	incrop = (struct is_crop *)node->input.cropRegion;

	pindex = PARAM_3AA_OTF_INPUT;
	ret = ipp_otf_in_cfg(device, group, frame, node, pindex, pmap);
	if (ret) {
		mlverr("[F%d] dma_in_cfg fail. ret %d", device, node->vid,
				frame->fcount, ret);
		return ret;
	}

	/* DMA in cfg */
	pindex = PARAM_3AA_DMA_INPUT;
	ret = ipp_dma_in_cfg(device, group, subdev, frame, node, pindex, pmap);
	if (ret) {
		mlverr("[F%d] dma_in_cfg fail. ret %d", device, node->vid,
				frame->fcount, ret);
		return ret;
	}

	node->result = 1;

	/* DMA out cfg */
	for (cap_i = 0; cap_i < CAPTURE_NODE_MAX; cap_i++) {
		node = &frame->shot_ext->node_group.capture[cap_i];
		if (!is_ischain_ipp_is_valid_vid(subdev->vid, node->vid) ||
				!is_ischain_ipp_g_pindex(node->vid, &pindex))
			continue;

		if (ipp_dma_out_cfg(device, subdev, frame, node, pindex, pmap))
			continue;

		if (!node->request)
			continue;

		node->result = 1;

		sframe = &frame->cap_node.sframe[cap_i];
		ret = is_hw_get_capture_slot(frame, &dva, NULL, sframe->id);
		if (ret) {
			mrerr("Invalid capture slot(%d)", group, frame, sframe->id);
			continue;
		}

		if (dva)
			memcpy(dva, sframe->dva, sizeof(dma_addr_t) * sframe->num_planes);
	}

	ret = is_itf_s_param(device, frame, pmap);
	if (ret) {
		mrerr("is_itf_s_param fail. ret %d", device, frame, ret);
		return ret;
	}

	/* Update Sensor Size meta */
	param_region = &device->is_region->parameter;
	calibrated_width = param_region->sensor.config.calibrated_width;
	calibrated_height = param_region->sensor.config.calibrated_height;
	sensor_binning_ratio_x = param_region->sensor.config.sensor_binning_ratio_x;
	sensor_binning_ratio_y = param_region->sensor.config.sensor_binning_ratio_y;
	binned_sensor_width = calibrated_width * 1000 / sensor_binning_ratio_x;
	binned_sensor_height = calibrated_height * 1000 / sensor_binning_ratio_y;
	bns_binning_ratio_x = param_region->sensor.config.bns_binning_ratio_x;
	bns_binning_ratio_y = param_region->sensor.config.bns_binning_ratio_y;

	frame->shot->udm.frame_info.sensor_size[0] = calibrated_width;
	frame->shot->udm.frame_info.sensor_size[1] = calibrated_height;
	frame->shot->udm.frame_info.sensor_binning[0] = sensor_binning_ratio_x;
	frame->shot->udm.frame_info.sensor_binning[1] = sensor_binning_ratio_y;
	frame->shot->udm.frame_info.bns_binning[0] = bns_binning_ratio_x;
	frame->shot->udm.frame_info.bns_binning[1] = bns_binning_ratio_y;

	/* freeform - use physical sensor crop offset */
	if (param_region->sensor.config.freeform_sensor_crop_enable == true) {
		frame->shot->udm.frame_info.sensor_crop_region[0] =
			(param_region->sensor.config.freeform_sensor_crop_offset_x) & (~0x1);
		frame->shot->udm.frame_info.sensor_crop_region[1] =
			(param_region->sensor.config.freeform_sensor_crop_offset_y) & (~0x1);
	} else { /* center-aglign - use logical sensor crop offset */
		frame->shot->udm.frame_info.sensor_crop_region[0] =
			((binned_sensor_width - param_region->sensor.config.width) >> 1) & (~0x1);
		frame->shot->udm.frame_info.sensor_crop_region[1] =
			((binned_sensor_height - param_region->sensor.config.height) >> 1) & (~0x1);
	}
	frame->shot->udm.frame_info.sensor_crop_region[2] = param_region->sensor.config.width;
	frame->shot->udm.frame_info.sensor_crop_region[3] = param_region->sensor.config.height;

	frame->shot->udm.frame_info.taa_in_crop_region[0] = incrop->x;
	frame->shot->udm.frame_info.taa_in_crop_region[1] = incrop->y;
	frame->shot->udm.frame_info.taa_in_crop_region[2] = incrop->w;
	frame->shot->udm.frame_info.taa_in_crop_region[3] = incrop->h;

	return 0;
}


static int is_ischain_ipp_get(struct is_subdev *subdev, struct is_frame *frame,
			       enum pablo_subdev_get_type type, void *result)
{
	struct camera2_node *node;
	struct is_crop *incrop, *outcrop;

	switch (type) {
	case PSGT_REGION_NUM:
		node = &frame->node_group->leader;
		incrop = (struct is_crop *)node->input.cropRegion;
		outcrop = (struct is_crop *)node->output.cropRegion;

		if (node->vid == IS_VIDEO_3AA1 && incrop->w < IPP_LINE_BUFFER_MAX &&
				!is_vendor_check_remosaic_mode_change(frame))
			subdev->constraints_width = IPP_LINE_BUFFER_MAX - incrop->w;

		*(int *)result = is_calc_region_num(incrop, outcrop, subdev);
		break;
	default:
		break;
	}

	return 0;
}


const struct is_subdev_ops is_subdev_ipp_ops = {
	.bypass	= NULL,
	.cfg	= NULL,
	.tag	= is_ischain_ipp_tag,
	.get	= is_ischain_ipp_get,
};

const struct is_subdev_ops *pablo_get_is_subdev_ipp_ops(void)
{
	return &is_subdev_ipp_ops;
}
KUNIT_EXPORT_SYMBOL(pablo_get_is_subdev_ipp_ops);

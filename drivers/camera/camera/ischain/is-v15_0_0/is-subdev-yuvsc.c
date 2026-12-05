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
#include "is-hw.h"

static inline int _check_cropRegion(struct is_device_ischain *device, struct camera2_node *node)
{
	if (IS_NULL_CROP((struct is_crop *)node->input.cropRegion)) {
		mlverr("incrop is NULL", device, node->vid);
		return -EINVAL;
	}

	if (IS_NULL_CROP((struct is_crop *)node->output.cropRegion)) {
		mlverr("otcrop is NULL", device, node->vid);
		return -EINVAL;
	}

	return 0;
}
/* LVNs for preMLNRFilter */
static int __ischain_yuvsc_slot(struct camera2_node *node, u32 *pindex)
{
	int ret = 0;

	switch (node->vid) {
	case IS_LVN_YUVSC0_DIRTY:
	case IS_LVN_YUVSC1_DIRTY:
	case IS_LVN_YUVSC2_DIRTY:
	case IS_LVN_YUVSC3_DIRTY:
		*pindex = PARAM_YUVSC_DMA_OUTPUT;
		ret = 2;
		break;
	case IS_LVN_YUVSC0_CMAP:
	case IS_LVN_YUVSC1_CMAP:
	case IS_LVN_YUVSC2_CMAP:
	case IS_LVN_YUVSC3_CMAP:
		*pindex = PARAM_YUVSC_DMA_INPUT;
		ret = 1;
		break;
	default:
		ret = 0;
		break;
	}

	return ret;
}

static int _yuvsc_otf_out_cfg(struct is_device_ischain *device,
	struct is_group *group,
	struct is_frame *ldr_frame,
	struct camera2_node *node,
	IS_DECLARE_PMAP(pmap))
{
	struct param_otf_output *otf_output;
	struct is_crop *otcrop;
	int ret;

	set_bit(PARAM_YUVSC_OTF_OUTPUT, pmap);

	otf_output = is_itf_g_param(device, ldr_frame, PARAM_YUVSC_OTF_OUTPUT);
	if (test_bit(IS_GROUP_OTF_OUTPUT, &group->state))
		otf_output->cmd = OTF_OUTPUT_COMMAND_ENABLE;
	else
		otf_output->cmd = OTF_OUTPUT_COMMAND_DISABLE;

	if (!otf_output->cmd)
		return 0;

	ret = _check_cropRegion(device, node);
	if (ret)
		return ret;

	otcrop = (struct is_crop *)node->output.cropRegion;

	if ((otf_output->width != otcrop->w) || (otf_output->height != otcrop->h))
		mlvinfo("[F%d]OTF otcrop[%d, %d, %d, %d]\n", device,
			node->vid, ldr_frame->fcount,
			otcrop->x, otcrop->y, otcrop->w, otcrop->h);

	otf_output->width = otcrop->w;
	otf_output->height = otcrop->h;

	return 0;
}

static int _yuvsc_otf_in_cfg(struct is_device_ischain *device,
	struct is_group *group,
	struct is_frame *ldr_frame,
	struct camera2_node *node,
	IS_DECLARE_PMAP(pmap))
{
	struct param_otf_input *otf_input;
	struct is_crop *incrop;
	int ret;
	struct param_otf_output *rgbp_output =
		is_itf_g_param(device, ldr_frame, PARAM_RGBP_OTF_OUTPUT);

	set_bit(PARAM_YUVSC_OTF_INPUT, pmap);

	otf_input = is_itf_g_param(device, ldr_frame, PARAM_YUVSC_OTF_INPUT);
	if (test_bit(IS_GROUP_OTF_INPUT, &group->state))
		otf_input->cmd = OTF_INPUT_COMMAND_ENABLE;
	else
		otf_input->cmd = OTF_INPUT_COMMAND_DISABLE;

	if (!otf_input->cmd)
		return 0;

	ret = _check_cropRegion(device, node);
	if (ret)
		return ret;

	incrop = (struct is_crop *)node->input.cropRegion;

	if (rgbp_output->width != incrop->w || rgbp_output->height != incrop->h) {
		mlvwarn("[F%d]change YUVSC OTF in size(%d, %d)->(%d, %d)", device, node->vid,
			ldr_frame->fcount, incrop->w, incrop->h, rgbp_output->width,
			rgbp_output->height);
		incrop->w = rgbp_output->width;
		incrop->h = rgbp_output->height;
	}

	otf_input->width = incrop->w;
	otf_input->height = incrop->h;

	return 0;
}

/* RDMA for cal map of preMLNRfilter */
static int _yuvsc_dma_in_cfg(struct is_device_ischain *device, struct is_group *group,
			     struct is_subdev *leader, struct is_frame *ldr_frame,
			     struct camera2_node *node, enum is_param pindex, IS_DECLARE_PMAP(pmap))
{
	struct param_dma_input *dma_input;
	struct is_crop in_cfg;
	struct is_crop *out_crop; /* size of CROP */
	struct is_crop *in_crop; /* size of RDMA */
	struct is_fmt *fmt;
	u32 hw_sbwc = DMA_INPUT_SBWC_DISABLE;
	u32 sbwc_quality_control = LOSSY_COMP_QUALITY_TYPE_MAX;
	u32 flag_extra;

	dma_input = is_itf_g_param(device, ldr_frame, pindex);

	if (dma_input->cmd != node->request)
		mlvinfo("[F%d] RDMA enable: %d -> %d\n", device, node->vid, ldr_frame->fcount,
			dma_input->cmd, node->request);

	dma_input->cmd = node->request;

	set_bit(pindex,
		pmap); /* one bit set on pindex position. pindex = e.g. PARAM_YUVSC_DMA_INPUT */

	if (!dma_input->cmd)
		return 0;

	fmt = is_find_format(node->pixelformat, node->flags); /* or fixed */

	/* Data format in is-common-enum.h, Format : DMA_INOUT_FORMAT_YUV420 (3) or
	 * DMA_INOUT_FORMAT_YUV422 (2). 3 is fixed on Spec.
	 */
	if (!fmt) {
		mlverr("[F%d] RDMA pixelformat(%c%c%c%c) is not found", device, node->vid,
		       ldr_frame ? ldr_frame->fcount : -1, (char)((node->pixelformat >> 0) & 0xFF),
		       (char)((node->pixelformat >> 8) & 0xFF),
		       (char)((node->pixelformat >> 16) & 0xFF),
		       (char)((node->pixelformat >> 24) & 0xFF));
		return -EINVAL;
	}

	/* If SBWC format and mode is fixed, following things are not needed. */
	flag_extra = (node->flags & PIXEL_TYPE_EXTRA_MASK) >> PIXEL_TYPE_EXTRA_SHIFT;
	if (flag_extra)
		hw_sbwc = (SBWC_STRIDE_64B_ALIGN | flag_extra);

	if (hw_sbwc & DMA_INPUT_SBWC_LOSSY_32B)
		sbwc_quality_control =
			(node->flags & PIXEL_TYPE_QUALITY_CTR_MASK) >> PIXEL_TYPE_QUALITY_CTR_SHIFT;

	mlvdbgs(4, "[F%d] RDMA flag %d, flag_extra %d, hw_sbwc %d\n", device, node->vid,
		ldr_frame->fcount, node->flags, flag_extra, hw_sbwc);

	in_crop = (struct is_crop *)node->input.cropRegion;
	out_crop = (struct is_crop *)node->output.cropRegion;

	if (IS_NULL_CROP(out_crop)) {
		mlvinfo("[F%d] RDMA out crop is NULL", device, node->vid, ldr_frame->fcount);
		out_crop->x = out_crop->y = 0;
		out_crop->w = in_crop->w;
		out_crop->h = in_crop->h;
	}

	in_cfg.x = 0;
	in_cfg.y = 0;

	if (in_crop->w && in_crop->h) {
		in_cfg.w = in_crop->w;
		in_cfg.h = in_crop->h;
	} else {
		in_cfg.w = leader->input.width;
		in_cfg.h = leader->input.height;
	}

	if (dma_input->format != fmt->hw_format)
		mlvinfo("[F%d] RDMA format: %d -> %d\n", device, node->vid,
			ldr_frame ? ldr_frame->fcount : -1, dma_input->format, fmt->hw_format);

	if (dma_input->bitwidth != fmt->hw_bitwidth)
		mlvinfo("[F%d] RDMA bitwidth: %d -> %d\n", device, node->vid,
			ldr_frame ? ldr_frame->fcount : -1, dma_input->bitwidth, fmt->hw_bitwidth);

	if (dma_input->sbwc_type != hw_sbwc)
		mlvinfo("[F%d] RDMA sbwc_type: %d -> %d\n", device, node->vid,
			ldr_frame ? ldr_frame->fcount : -1, dma_input->sbwc_type, hw_sbwc);

	if ((hw_sbwc & DMA_INPUT_SBWC_LOSSY_32B) &&
	    (dma_input->sbwc_quality_control != sbwc_quality_control))
		mlvinfo("[F%d] RDMA sbwc_quality_control: %d -> %d\n", device, node->vid,
			ldr_frame->fcount, dma_input->sbwc_quality_control, sbwc_quality_control);

	dma_input->format = fmt->hw_format;
	dma_input->bitwidth = fmt->hw_bitwidth;
	dma_input->msb = fmt->bitsperpixel[0] - 1;
	dma_input->sbwc_type = hw_sbwc;
	dma_input->sbwc_quality_control = sbwc_quality_control;
	dma_input->order = fmt->hw_order;
	dma_input->plane = fmt->hw_plane;

	dma_input->width = in_cfg.w;
	dma_input->height = in_cfg.h;

	dma_input->dma_crop_offset = (out_crop->x << 16) + out_crop->y;
	dma_input->dma_crop_width = out_crop->w;
	dma_input->dma_crop_height = out_crop->h;

	if ((out_crop->x + out_crop->w) > in_cfg.w || (out_crop->y + out_crop->h) > in_cfg.h)
		mlvwarn("[F%d] Crop size is larger than input image. pos(%d, %d), size (%d, %d)",
			device, node->vid, ldr_frame->fcount, out_crop->x, out_crop->y, out_crop->w,
			out_crop->h);

	dma_input->stride_plane0 =
		max(node->bytesperline[0], (in_cfg.w * fmt->bitsperpixel[0]) / BITS_PER_BYTE);
	dma_input->stride_plane1 =
		max(node->bytesperline[1], (in_cfg.h * fmt->bitsperpixel[1]) / BITS_PER_BYTE);

	/* Align is implemented in API referring SBWC type and stride */

	return 0;
}

/* WDMA for dirty image of preMLNRfilter */
static int _yuvsc_dma_out_cfg(struct is_device_ischain *device, struct is_group *group,
			      struct is_subdev *leader, struct is_frame *ldr_frame,
			      struct camera2_node *node, enum is_param pindex,
			      IS_DECLARE_PMAP(pmap))
{
	struct param_dma_output *dma_output;
	struct is_crop out_cfg;
	struct is_crop *out_crop;
	struct is_fmt *fmt;
	u32 hw_sbwc = DMA_OUTPUT_SBWC_DISABLE;
	u32 sbwc_quality_control = LOSSY_COMP_QUALITY_TYPE_MAX;
	u32 flag_extra;

	dma_output = is_itf_g_param(device, ldr_frame, pindex);

	if (dma_output->cmd != node->request)
		mlvinfo("[F%d] WDMA enable: %d -> %d\n", device, node->vid, ldr_frame->fcount,
			dma_output->cmd, node->request);

	dma_output->cmd = node->request;

	set_bit(pindex,
		pmap); /* one bit set on pindex position. pindex = e.g. PARAM_YUVSC_DMA_INPUT */

	if (!dma_output->cmd)
		return 0;

	fmt = is_find_format(node->pixelformat, node->flags); /* will fix it, if it is possible. */

	/* Data format in is-common-enum.h, Format : DMA_INOUT_FORMAT_YUV420 (3) or
	 * DMA_INOUT_FORMAT_YUV422 (2). 3 is fixed on Spec.
	 */
	if (!fmt) {
		mlverr("[F%d] WDMA pixelformat(%c%c%c%c) is not found", device, node->vid,
		       ldr_frame ? ldr_frame->fcount : -1, (char)((node->pixelformat >> 0) & 0xFF),
		       (char)((node->pixelformat >> 8) & 0xFF),
		       (char)((node->pixelformat >> 16) & 0xFF),
		       (char)((node->pixelformat >> 24) & 0xFF));
		return -EINVAL;
	}

	/* If SBWC format and mode is fixed, following things. SBWC mode should be checked.*/
	flag_extra = (node->flags & PIXEL_TYPE_EXTRA_MASK) >> PIXEL_TYPE_EXTRA_SHIFT;

	if (flag_extra)
		hw_sbwc = (SBWC_STRIDE_64B_ALIGN | flag_extra);

	if (hw_sbwc & DMA_OUTPUT_SBWC_LOSSY_32B)
		sbwc_quality_control =
			(node->flags & PIXEL_TYPE_QUALITY_CTR_MASK) >> PIXEL_TYPE_QUALITY_CTR_SHIFT;

	mlvdbgs(4, "[F%d] WDMA flag %d, flag_extra %d, hw_sbwc %d\n", device, node->vid,
		ldr_frame->fcount, node->flags, flag_extra, hw_sbwc);

	out_crop = (struct is_crop *)node->output.cropRegion;

	if (out_crop->w && out_crop->h) {
		out_cfg.w = out_crop->w;
		out_cfg.h = out_crop->h;
	} else {
		out_cfg.w = leader->input.width;
		out_cfg.h = leader->input.height;
	}

	if (dma_output->format != fmt->hw_format)
		mlvinfo("[F%d] WDMA format: %d -> %d\n", device, node->vid,
			ldr_frame ? ldr_frame->fcount : -1, dma_output->format, fmt->hw_format);

	if (dma_output->bitwidth != fmt->hw_bitwidth)
		mlvinfo("[F%d] WDMA bitwidth: %d -> %d\n", device, node->vid,
			ldr_frame ? ldr_frame->fcount : -1, dma_output->bitwidth, fmt->hw_bitwidth);

	if (dma_output->sbwc_type != hw_sbwc)
		mlvinfo("[F%d] WDMA sbwc_type: %d -> %d\n", device, node->vid,
			ldr_frame ? ldr_frame->fcount : -1, dma_output->sbwc_type, hw_sbwc);

	if ((hw_sbwc & DMA_OUTPUT_SBWC_LOSSY_32B) &&
	    (dma_output->sbwc_quality_control != sbwc_quality_control))
		mlvinfo("[F%d] WDMA sbwc_quality_control: %d -> %d\n", device, node->vid,
			ldr_frame->fcount, dma_output->sbwc_quality_control, sbwc_quality_control);

	dma_output->format = fmt->hw_format;
	dma_output->bitwidth = fmt->hw_bitwidth;
	dma_output->msb = fmt->bitsperpixel[0] - 1;
	dma_output->sbwc_type = hw_sbwc;
	dma_output->sbwc_quality_control = sbwc_quality_control;
	dma_output->order = fmt->hw_order;
	dma_output->plane = fmt->hw_plane;

	dma_output->width = out_cfg.w;
	dma_output->height = out_cfg.h;

	dma_output->stride_plane0 =
		max(node->bytesperline[0], (out_cfg.w * fmt->bitsperpixel[0]) / BITS_PER_BYTE);
	dma_output->stride_plane1 =
		max(node->bytesperline[1], (out_cfg.h * fmt->bitsperpixel[1]) / BITS_PER_BYTE);

	return 0;
}

static void _yuvsc_control_cfg(struct is_device_ischain *device,
	struct is_group *group,
	struct is_frame *frame,
	IS_DECLARE_PMAP(pmap))
{
	struct param_control *control;

	set_bit(PARAM_YUVSC_CONTROL, pmap);

	control = is_itf_g_param(device, frame, PARAM_YUVSC_CONTROL);
	if (test_bit(IS_GROUP_STRGEN_INPUT, &group->state))
		control->strgen = CONTROL_COMMAND_START;
	else
		control->strgen = CONTROL_COMMAND_STOP;
}

static int is_ischain_yuvsc_tag(struct is_subdev *subdev,
	void *device_data,
	struct is_frame *frame,
	struct camera2_node *node)
{
	struct is_device_ischain *device;
	struct camera2_node *out_node = NULL;
	struct camera2_node *cap_node = NULL;
	struct is_group *group;
	u32 pindex = 0;
	int dma_type;
	IS_DECLARE_PMAP(pmap);
	int ret;
	dma_addr_t *dva;
	struct is_sub_frame *sframe;

	device = (struct is_device_ischain *)device_data;

	mdbgs_ischain(4, "YUVSC TAG\n", device);

	group = container_of(subdev, struct is_group, leader);

	IS_INIT_PMAP(pmap);

	_yuvsc_control_cfg(device, group, frame, pmap);

	out_node = &frame->node_group->leader;

	ret = _yuvsc_otf_in_cfg(device, group, frame, out_node, pmap);
	if (ret) {
		mlverr("[F%d] otf_in_cfg fail. ret %d", device, out_node->vid, frame->fcount, ret);
		return ret;
	}

	ret = _yuvsc_otf_out_cfg(device, group, frame, out_node, pmap);
	if (ret) {
		mlverr("[F%d] otf_out_cfg fail. ret %d", device, out_node->vid, frame->fcount, ret);
		return ret;
	}

	out_node->result = 1;

	for (int i = 0; i < CAPTURE_NODE_MAX; ++i) {
		cap_node = &frame->node_group->capture[i];

		if (!cap_node->vid)
			continue;

		dma_type = __ischain_yuvsc_slot(cap_node, &pindex);

		if (dma_type == 1) {
			/*  DMA input cfg */
			ret = _yuvsc_dma_in_cfg(device, group, subdev, frame, cap_node,
						PARAM_YUVSC_DMA_INPUT, pmap);
			if (ret) {
				mlverr("[F%d] dma_in_cfg fail. ret %d", device, node->vid,
				       frame->fcount, ret);
				return ret;
			}
		} else if (dma_type == 2) {
			/*  DMA output cfg */
			ret = _yuvsc_dma_out_cfg(device, group, subdev, frame, cap_node,
						 PARAM_YUVSC_DMA_OUTPUT, pmap);
			if (ret) {
				mlverr("[F%d] dma_out_cfg fail. ret %d", device, node->vid,
				       frame->fcount, ret);
				return ret;
			}
		} else {
			continue;
		}

		if (!cap_node->request)
			continue;

		cap_node->result = 1;

		sframe = &frame->cap_node.sframe[i];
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
		mlverr("[F%d] is_itf_s_param is fail(%d)", device, out_node->vid, frame->fcount,
		       ret);
		return ret;
	}

	return 0;
}

static const struct is_subdev_ops is_subdev_yuvsc_ops = {
	.tag	= is_ischain_yuvsc_tag,
};

const struct is_subdev_ops *pablo_get_is_subdev_yuvsc_ops(void)
{
	return &is_subdev_yuvsc_ops;
}
KUNIT_EXPORT_SYMBOL(pablo_get_is_subdev_yuvsc_ops);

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

#include "pablo-subdev-mcsc-api.h"
#include "is-hw-chain.h"

#define CALC_ZOOM_RATIO(input, output, ratio_divider, zoom_ratio)                                  \
	(((u64)(input) * PRECISION * (u64)(ratio_divider)) / (u64)(zoom_ratio) / (u64)(output))
#define ZOOM_RATIO_X1 GET_ZOOM_RATIO(10, 10)

int pablo_calc_mcsc_incrop_region(struct is_device_ischain *device, struct is_frame *frame,
				  struct camera2_node *node, struct is_crop input,
				  struct is_crop *incrop, u32 ratio_divider, u32 zoom_ratio,
				  int shift_x, int shift_y, u32 crop_type)
{
	int input_center_x, input_center_y;
	int crop_center_x, crop_center_y;
	int crop_x, crop_y;
	int crop_w, crop_h;

	if (!zoom_ratio || !ratio_divider) {
		mlverr("[F%d] %s: zoom ratio(%d) or ratio divider(%d) is zero\n", device, node->vid,
		       frame->fcount, __func__, zoom_ratio, ratio_divider);
		return -EINVAL;
	}

	/* Check if zoom ratio is less than x1.0 */
	if ((zoom_ratio / ratio_divider) == 0) {
		mlverr("[F%d] %s: zoom ratio must be at least x1.0. zoom ratio(%d), ratio divider(%d)\n",
		       device, node->vid, frame->fcount, __func__, zoom_ratio, ratio_divider);
		return -EINVAL;
	}

	crop_w = DIV_AND_CEIL(incrop->w * (u64)ratio_divider, (u64)zoom_ratio,
			      MCSC_OFFSET_X_ALIGN * 2);
	crop_w = MIN(crop_w, incrop->w);
	crop_h = DIV_AND_CEIL(incrop->h * (u64)ratio_divider, (u64)zoom_ratio,
			      MCSC_OFFSET_Y_ALIGN * 2);
	crop_h = MIN(crop_h, incrop->h);

	input_center_x = input.w / 2;
	input_center_y = input.h / 2;
	crop_center_x = crop_w / 2;
	crop_center_y = crop_h / 2;
	shift_x = crop_type == SCALER_CROPPING_TYPE_CENTER_ONLY ? 0 : (-1) * shift_x;
	shift_y = crop_type == SCALER_CROPPING_TYPE_CENTER_ONLY ? 0 : (-1) * shift_y;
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
KUNIT_EXPORT_SYMBOL(pablo_calc_mcsc_incrop_region);

static bool _is_mcsc_slot(u32 vid)
{
	switch (vid) {
	case IS_LVN_MCSC_P0:
	case IS_LVN_MCSC_P1:
	case IS_LVN_MCSC_P2:
	case IS_LVN_MCSC_P3:
	case IS_LVN_MCSC_P4:
	case IS_LVN_MCSC_P5:
#if IS_ENABLED(CONFIG_MCSC_HDR_PATH)
	case IS_LVN_MCSC_HDR:
#endif
		return true;
	default:
		break;
	}

	return false;
}

u32 pablo_find_mcsc_node_with_max_height(struct is_frame *frame)
{
	struct camera2_node *max_node, *cap_node;
	struct is_crop *max_crop, *cur_crop;
	u32 i, id = CAPTURE_NODE_MAX;

	for (i = 0; i < CAPTURE_NODE_MAX; i++) {
		cap_node = &frame->node_group->capture[i];
		if (!cap_node->vid)
			continue;

		if (!_is_mcsc_slot(cap_node->vid))
			continue;

		if (!(cap_node->request & BIT(0)))
			continue;

		if (id == CAPTURE_NODE_MAX) {
			id = i;
			continue;
		}

		max_node = &frame->node_group->capture[id];
		max_crop = (struct is_crop *)max_node->output.cropRegion;
		cur_crop = (struct is_crop *)cap_node->output.cropRegion;

		if (max_crop->h < cur_crop->h)
			id = i;
	}

	return id;
}
KUNIT_EXPORT_SYMBOL(pablo_find_mcsc_node_with_max_height);

/**
 * This function calculates the appropriate crop regions (crop_base, crop_src) based on
 * the input, desired crop, and output dimensions after MCSC DJag processing.
 */
static void _calc_mcsc_crop_region_with_size(struct is_crop *input, struct is_crop *incrop,
					     struct is_crop *output, struct is_crop *crop_base,
					     struct is_crop *crop_src)
{
	const u32 djag_max_scale_ratio = 30;
	u32 djag_out_w, djag_out_h;
	u32 djag_ratio;

	if (input->w >= output->w && input->h >= output->h) {
		djag_out_w = input->w;
		djag_out_h = input->h;
	} else {
		djag_out_w = output->w;
		djag_out_h = output->h;
	}

	/* Calculate output dimensions based on maximum scale ratio */
	if (djag_out_w * 10 > input->w * djag_max_scale_ratio)
		djag_out_w = round_down(input->w * djag_max_scale_ratio / 10, MCSC_WIDTH_ALIGN);

	if (djag_out_h * 10 > input->h * djag_max_scale_ratio)
		djag_out_h = round_down(input->h * djag_max_scale_ratio / 10, MCSC_HEIGHT_ALIGN);

	/* Determine the scaling ratio */
	djag_ratio =
		min(GET_ZOOM_RATIO(input->w, djag_out_w), GET_ZOOM_RATIO(input->h, djag_out_h));

	/* Adjust output dimensions based on the scaling ratio */
	crop_base->w = ALIGN_DOWN(GET_SCALED_SIZE(input->w, djag_ratio), MCSC_WIDTH_ALIGN);
	crop_base->h = ALIGN_DOWN(GET_SCALED_SIZE(input->h, djag_ratio), MCSC_HEIGHT_ALIGN);

	/* Interpolate the source crop dimensions with djag_out */
	crop_src->x = ALIGN_DOWN(CONVRES(incrop->x, input->w, crop_base->w), MCSC_OFFSET_X_ALIGN);
	crop_src->y = ALIGN_DOWN(CONVRES(incrop->y, input->h, crop_base->h), MCSC_OFFSET_Y_ALIGN);
	crop_src->w = ALIGN_DOWN(CONVRES(incrop->w, input->w, crop_base->w), MCSC_WIDTH_ALIGN);
	crop_src->h = ALIGN_DOWN(CONVRES(incrop->h, input->h, crop_base->h), MCSC_HEIGHT_ALIGN);
}

int pablo_get_mcsc_crop_region(struct is_device_ischain *device, struct is_frame *frame,
			       int node_id, struct pablo_crop_region *crop_region)
{
	struct camera2_node *ldr_node, *cap_node;

	if (node_id >= CAPTURE_NODE_MAX) {
		merr("failed to find node with max height", device);
		return -EINVAL;
	}

	ldr_node = &frame->node_group->leader;
	cap_node = &frame->node_group->capture[node_id];

	crop_region->input = *(struct is_crop *)ldr_node->input.cropRegion;
	crop_region->incrop = *(struct is_crop *)cap_node->input.cropRegion;
	crop_region->output = *(struct is_crop *)cap_node->output.cropRegion;

	_calc_mcsc_crop_region_with_size(&crop_region->input, &crop_region->incrop,
					 &crop_region->output, &crop_region->crop_base,
					 &crop_region->crop_src);

	return 0;
}
KUNIT_EXPORT_SYMBOL(pablo_get_mcsc_crop_region);

static void _calc_mcsc_crop_region_with_ratio(struct is_crop *input, struct is_crop *incrop,
					      struct is_crop *output, struct is_crop *crop_base,
					      struct is_crop *crop_src, u32 ratio_divider,
					      u32 zoom_ratio)
{
	const u32 djag_max_scale_ratio = 30;
	u64 scale_ratio_h, scale_ratio_v;
	u32 hratio, vratio;
	u32 djag_out_w, djag_out_h;
	u32 out_width, src_pos_x, src_pos_y, src_width, src_height;

	if (input->w >= output->w && input->h >= output->h) {
		djag_out_w = input->w;
		djag_out_h = input->h;
	} else {
		djag_out_w = output->w;
		djag_out_h = output->h;
	}

	hratio = GET_ZOOM_RATIO(input->w, djag_out_w);
	vratio = GET_ZOOM_RATIO(input->h, djag_out_h);
	hratio = vratio = max(hratio, vratio);

	if (hratio > ZOOM_RATIO_X1 || vratio > ZOOM_RATIO_X1)
		hratio = vratio = ZOOM_RATIO_X1;

	scale_ratio_h = max(hratio, GET_ZOOM_RATIO(10, djag_max_scale_ratio));
	scale_ratio_v = max(vratio, GET_ZOOM_RATIO(10, djag_max_scale_ratio));

	out_width = scale_ratio_h == ZOOM_RATIO_X1 ?
			    input->w :
			    min_t(u64, input->w * djag_max_scale_ratio / 10,
				  DIV_AND_CEIL((u64)input->w * PRECISION, scale_ratio_h,
					       MCSC_OFFSET_X_ALIGN * 2));

	/* Poly input size should be equal and less than line buffer size */
	if (out_width > MCSC_LINE_BUF_SIZE)
		scale_ratio_h = scale_ratio_v = GET_ZOOM_RATIO(input->w, MCSC_LINE_BUF_SIZE);

	/* djag image size setting */
	crop_base->w = (scale_ratio_h == ZOOM_RATIO_X1) ?
			       input->w :
			       min_t(u64, input->w * djag_max_scale_ratio / 10,
				     DIV_AND_CEIL((u64)input->w * PRECISION, scale_ratio_h,
						  MCSC_OFFSET_X_ALIGN * 2));
	crop_base->h = (scale_ratio_v == ZOOM_RATIO_X1) ?
			       input->h :
			       min_t(u64, input->h * djag_max_scale_ratio / 10,
				     DIV_AND_CEIL((u64)input->h * PRECISION, scale_ratio_v,
						  MCSC_OFFSET_Y_ALIGN * 2));

	scale_ratio_h = GET_ZOOM_RATIO(input->w, crop_base->w);
	scale_ratio_v = GET_ZOOM_RATIO(input->h, crop_base->h);

	src_pos_x = DIV_AND_FLOOR((u64)incrop->x * PRECISION, scale_ratio_h, MCSC_OFFSET_X_ALIGN);
	src_pos_y = DIV_AND_FLOOR((u64)incrop->y * PRECISION, scale_ratio_v, MCSC_OFFSET_Y_ALIGN);
	src_width = min_t(u64,
			  DIV_AND_CEIL((u64)incrop->w * PRECISION, scale_ratio_h,
				       MCSC_OFFSET_X_ALIGN * 2),
			  ALIGN(crop_base->w - src_pos_x, MCSC_WIDTH_ALIGN));
	src_height = min_t(u64,
			   DIV_AND_CEIL((u64)incrop->h * PRECISION, scale_ratio_v,
					MCSC_OFFSET_Y_ALIGN * 2),
			   ALIGN(crop_base->h - src_pos_y, MCSC_HEIGHT_ALIGN));

	crop_src->x = src_pos_x;
	crop_src->y = src_pos_y;
	crop_src->w = src_width;
	crop_src->h = src_height;
}

int pablo_get_mcsc_crop_region_with_ratio(struct is_device_ischain *device, struct is_frame *frame,
					  u32 node_id, u32 ratio_divider, u32 zoom_ratio,
					  int shift_x, int shift_y, u32 crop_type,
					  struct pablo_crop_region *crop_region)
{
	struct camera2_node *ldr_node, *cap_node;
	int ret;

	if (node_id >= CAPTURE_NODE_MAX) {
		merr("failed to find node with max height", device);
		return -EINVAL;
	}

	ldr_node = &frame->node_group->leader;
	cap_node = &frame->node_group->capture[node_id];

	crop_region->input = *(struct is_crop *)ldr_node->output.cropRegion;
	crop_region->incrop = *(struct is_crop *)cap_node->input.cropRegion;
	crop_region->output = *(struct is_crop *)cap_node->output.cropRegion;

	/* find incrop region from driver calc */
	ret = pablo_calc_mcsc_incrop_region(device, frame, cap_node, crop_region->input,
					    &crop_region->incrop, ratio_divider, zoom_ratio,
					    shift_x, shift_y, crop_type);
	if (ret)
		return ret;

	/* find crop region with new incrop */
	_calc_mcsc_crop_region_with_ratio(&crop_region->input, &crop_region->incrop,
					  &crop_region->output, &crop_region->crop_base,
					  &crop_region->crop_src, ratio_divider, zoom_ratio);

	return 0;
}
KUNIT_EXPORT_SYMBOL(pablo_get_mcsc_crop_region_with_ratio);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
static struct pablo_kunit_subdev_mcsc_api_ops pablo_subdev_mcsc_api_ops = {
	.is_mcsc_slot = _is_mcsc_slot,
	.calc_mcsc_crop_region_with_size = _calc_mcsc_crop_region_with_size,
	.calc_mcsc_crop_region_with_ratio = _calc_mcsc_crop_region_with_ratio,
};

struct pablo_kunit_subdev_mcsc_api_ops *pablo_kunit_get_subdev_mcsc_api_ops(void)
{
	return &pablo_subdev_mcsc_api_ops;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_subdev_mcsc_api_ops);
#endif

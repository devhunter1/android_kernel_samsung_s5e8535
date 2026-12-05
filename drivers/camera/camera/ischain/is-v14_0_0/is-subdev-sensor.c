// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2022 Samsung Electronics Co., Ltd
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
#include "pablo-debug.h"

static inline bool is_sensor_sub_vc_skip(struct is_device_sensor *sensor,
		struct is_subdev *subdev, int vc)
{
	ulong seamless_mode = sensor->aeb_state & IS_SENSOR_AEB_MODE_MASK;
	unsigned long mask;

	/*
	 * HACK: The condition is redundant and can be removed
	 * after correcting the img_vc info of short.
	 */
	if (sensor->cfg[sensor->nfi_toggle]->ex_mode != EX_AEB)
		return false;

	mask = BIT_MASK(sensor->cfg[sensor->nfi_toggle]->img_vc[CSI_OTF_OUT_SHORT]);
	if (sensor->cfg[sensor->nfi_toggle]->pd_mode != PD_NONE)
		mask |= BIT_MASK(sensor->cfg[sensor->nfi_toggle]->hpd_vc[CSI_OTF_OUT_SHORT]);

	if (!test_bit(vc, &mask))
		return false;
	else if (test_bit(IS_SENSOR_SINGLE_MODE, &seamless_mode) &&
			!test_bit(IS_SENSOR_AEB_SWITCHING, &seamless_mode))
		return true;
	else if (test_bit(IS_SENSOR_2EXP_MODE, &seamless_mode) &&
			test_bit(IS_SENSOR_AEB_SWITCHING, &seamless_mode))
		return true;

	return false;
}

static inline void update_user_data(struct is_device_sensor *ids,
				    struct sensor_dma_output *dma_output)
{
	ids->cfg[ids->nfi_toggle]->sbwc_type = dma_output->sbwc_type;
}

static inline void update_frame_info(struct is_device_sensor *device,
	struct is_frame *frame)
{
	struct is_param_region *param_region;
	u32 calibrated_width, calibrated_height;
	u32 sensor_binning_ratio_x, sensor_binning_ratio_y;
	u32 bns_binning_ratio_x, bns_binning_ratio_y;
	u32 binned_sensor_width, binned_sensor_height;

	param_region = &device->ischain->is_region->parameter;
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
			(param_region->sensor.config.freeform_sensor_crop_offset_x) &
			(~0x1);
		frame->shot->udm.frame_info.sensor_crop_region[1] =
			(param_region->sensor.config.freeform_sensor_crop_offset_y) &
			(~0x1);
	} else { /* center-aglign - use logical sensor crop offset */
		frame->shot->udm.frame_info.sensor_crop_region[0] =
			((binned_sensor_width - param_region->sensor.config.width) >> 1) &
			(~0x1);
		frame->shot->udm.frame_info.sensor_crop_region[1] =
			((binned_sensor_height - param_region->sensor.config.height) >> 1) &
			(~0x1);
	}
	frame->shot->udm.frame_info.sensor_crop_region[2] =
		param_region->sensor.config.width;
	frame->shot->udm.frame_info.sensor_crop_region[3] =
		param_region->sensor.config.height;

	mdbgs_sensor(3, "[F%d] (%dx%d) -> binning (%dx%d) -> crop (%d,%d,%dx%d)\n", device, frame->fcount,
		calibrated_width, calibrated_height,
		sensor_binning_ratio_x, sensor_binning_ratio_y,
		frame->shot->udm.frame_info.sensor_crop_region[0], frame->shot->udm.frame_info.sensor_crop_region[1],
		frame->shot->udm.frame_info.sensor_crop_region[2], frame->shot->udm.frame_info.sensor_crop_region[3]);
}

static int __sensor_dma_out_cfg(struct is_device_sensor *device,
	struct is_frame *frame,
	struct camera2_node *node,
	u32 async)
{
	struct is_fmt *fmt;
	struct sensor_dma_output *dma_output;
	struct is_crop *otcrop;
	struct is_crop otcrop_cfg;
	u32 hw_sbwc = DMA_INPUT_SBWC_DISABLE;
	u32 flag_extra;
	u32 vc = GET_LVN_VC_OFFSET(node->vid);

	if (vc >= CSI_VIRTUAL_CH_MAX) {
		mrerr("Invalid vid(%d)", device, frame, node->vid);
		return -EINVAL;
	}

	dma_output = &device->dma_output[vc];

	if (dma_output->cmd != node->request && !dma_output->hint)
		mlvinfo("[F%d] WDMA enable: %d -> %d\n", device, node->vid, frame->fcount,
			dma_output->cmd, node->request);

	if (!node->request) {
		dma_output->cmd = DMA_OUTPUT_COMMAND_DISABLE;
		if (!async)
			return 0;
	} else {
		dma_output->cmd = DMA_OUTPUT_COMMAND_ENABLE;
	}

	otcrop = (struct is_crop *)node->output.cropRegion;
	if (IS_NULL_CROP(otcrop)) {
		mlverr("otcrop is NULL", device, node->vid);
		return -EINVAL;
	}
	otcrop_cfg = *otcrop;

	fmt = is_find_format(node->pixelformat, node->flags);
	if (!fmt) {
		merr("pixelformat(%c%c%c%c) is not found", device,
			(char)((node->pixelformat >> 0) & 0xFF),
			(char)((node->pixelformat >> 8) & 0xFF),
			(char)((node->pixelformat >> 16) & 0xFF),
			(char)((node->pixelformat >> 24) & 0xFF));
		return -EINVAL;
	}

	memcpy(&dma_output->fmt, fmt, sizeof(struct is_fmt));
	flag_extra = (node->flags & PIXEL_TYPE_EXTRA_MASK) >> PIXEL_TYPE_EXTRA_SHIFT;
	if (flag_extra)
		hw_sbwc = (SBWC_BASE_ALIGN_MASK_LLC_OFF | flag_extra);

	if (dma_output->sbwc_type != hw_sbwc)
		mlvinfo("[F%d]WDMA sbwc_type: %d -> %d\n", device,
				node->vid, frame->fcount,
				dma_output->sbwc_type, hw_sbwc);
	dma_output->sbwc_type = hw_sbwc;
	dma_output->width = otcrop_cfg.w;
	dma_output->height = otcrop_cfg.h;

	if (async && vc == CSI_VIRTUAL_CH_0)
		update_user_data(device, dma_output);

	mdbgs_sensor(2, "[F%d] , width: %d, height: %d, sbwc : %d, cmd : %d\n", device,
		frame->fcount, dma_output->width, dma_output->height, dma_output->sbwc_type, dma_output->cmd);

	return 0;
}

static int is_sensor_subdev_tag(struct is_subdev *subdev,
	void *device_data,
	struct is_frame *frame,
	struct camera2_node *node)
{
	int ret;
	struct is_device_sensor *device;
	struct sensor_dma_output *dma_output;
	struct camera2_node *cap_node;
	struct is_sub_frame *sframe;
	struct v4l2_subdev *subdev_csi;
	struct is_group *group;
	dma_addr_t *target_addr;
	u32 vc;
	u32 async;
	int i, j;

	device = (struct is_device_sensor *)device_data;
	subdev_csi = device->subdev_csi;
	group = &device->group_sensor;

	if (!frame) {
		merr("[SEN] process is empty", device);
		return -EINVAL;
	}

	if (!test_bit(IS_SENSOR_OTF_OUTPUT, &device->state))
		update_frame_info(device, frame);

	async = !atomic_read(&group->scount);
	for (i = 0; i < CAPTURE_NODE_MAX; i++) {
		cap_node = &frame->node_group->capture[i];

		if (!IS_SENSOR_LVN_VID(cap_node->vid) || cap_node->result)
			continue;

		ret = __sensor_dma_out_cfg(device, frame, cap_node, async);
		if (ret) {
			mlverr("[F%d] dma_out_cfg error\n", device, cap_node->vid,
					frame->fcount);
			return ret;
		}

		sframe = &frame->cap_node.sframe[i];
		if (!sframe->id || !IS_SENSOR_LVN_VID(sframe->id))
			continue;

		target_addr = NULL;
		ret = is_sensor_get_capture_slot(frame, &target_addr, sframe->id);
		if (ret) {
			mrerr("Invalid capture slot(%d)", device, frame, sframe->id);
			return ret;
		}

		if (target_addr) {
			for (j = 0; j < sframe->num_planes; j++)
				target_addr[j] = sframe->dva[j];
		}

		vc = GET_LVN_VC_OFFSET(cap_node->vid);

		if (vc >= CSI_VIRTUAL_CH_MAX) {
			mrerr("Invalid vid(%d)", device, frame, cap_node->vid);
			return -EINVAL;
		}

		dma_output = &device->dma_output[vc];

		if (dma_output->size && dma_output->size != sframe->size[0])
			mlvinfo("[I%d][F%d] dma_out size changed! 0x%zx -> 0x%zx\n", device,
				cap_node->vid, frame->index, frame->fcount, dma_output->size,
				sframe->size[0]);

		dma_output->size = sframe->size[0];

		/* When it's on 2EXP single mode, only VC0/2 could be enabled. */
		if (!is_sensor_sub_vc_skip(device, subdev, vc)) {
			cap_node->result = 1;
			ret = is_sensor_sbuf_tag(device, subdev, subdev_csi, frame, vc);
		}

		if (ret) {
			mswarn("%d frame is drop", device, subdev, frame->fcount);
			cap_node->request = 0;
			cap_node->result = 0;
		}
	}

	return 0;
}

static const struct is_subdev_ops is_subdev_sensor_ops = {
	.bypass	= NULL,
	.cfg	= NULL,
	.tag	= is_sensor_subdev_tag,
};

const struct is_subdev_ops *pablo_get_is_subdev_sensor_ops(void);
const struct is_subdev_ops *pablo_get_is_subdev_sensor_ops(void)
{
	return &is_subdev_sensor_ops;
}
KUNIT_EXPORT_SYMBOL(pablo_get_is_subdev_sensor_ops);

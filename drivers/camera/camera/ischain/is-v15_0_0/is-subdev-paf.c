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
#include "is-subdev-ctrl.h"
#include "is-config.h"
#include "is-param.h"
#include "is-video.h"
#include "is-type.h"
#include "pablo-debug.h"

static int _paf_slot(u32 vid, u32 *pindex)
{
	int ret;

	switch (vid) {
	case IS_LVN_PDP0_STAT:
	case IS_LVN_PDP1_STAT:
	case IS_LVN_PDP2_STAT:
	case IS_LVN_PDP3_STAT:
		ret = 1;
		*pindex = PARAM_PAF_DMA_OUTPUT;
		break;
	case IS_LVN_PDP0_STAT_HPD:
	case IS_LVN_PDP1_STAT_HPD:
	case IS_LVN_PDP2_STAT_HPD:
	case IS_LVN_PDP3_STAT_HPD:
		ret = 1;
		*pindex = PARAM_PAF_DMA_HPD_OUTPUT;
		break;
	case IS_LVN_PDP0_STAT_VPD:
	case IS_LVN_PDP1_STAT_VPD:
	case IS_LVN_PDP2_STAT_VPD:
	case IS_LVN_PDP3_STAT_VPD:
		ret = 1;
		*pindex = PARAM_PAF_DMA_VPD_OUTPUT;
		break;
	default:
		ret = 0;
		break;
	}

	return ret;
}

static void _paf_dma_out_cfg(struct is_device_ischain *device, struct is_subdev *leader,
			     struct is_frame *frame, struct camera2_node *node, u32 pindex,
			     IS_DECLARE_PMAP(pmap))
{
	struct param_dma_output *dma_output;

	dma_output = is_itf_g_param(device, frame, pindex);

	if (dma_output->cmd != node->request)
		mlvinfo("[F%d] WDMA enable: %d -> %d\n", device, node->vid, frame->fcount,
			dma_output->cmd, node->request);

	dma_output->cmd = DMA_OUTPUT_COMMAND_DISABLE;

	set_bit(pindex, pmap);

	if (!node->request)
		return;

	dma_output->cmd = DMA_OUTPUT_COMMAND_ENABLE;
}

static int is_ischain_paf_tag(struct is_subdev *subdev, void *device_data, struct is_frame *frame,
			      struct camera2_node *node)
{
	struct vb2_buffer *vb;
	struct is_video_ctx *vctx;
	struct is_queue *queue;
	struct is_sub_buf *sbuf;
	struct is_device_ischain *device;
	struct camera2_node *cap_node;
	int ret, i;
	u32 pindex;
	IS_DECLARE_PMAP(pmap);

	device = (struct is_device_ischain *)device_data;

	IS_INIT_PMAP(pmap);

	if (!frame->vbuf) {
		mwarn("skip paf tag", device);
		return 0;
	}

	vb = &frame->vbuf->vb.vb2_buf;
	vctx = vb->vb2_queue->drv_priv;
	queue = GET_QUEUE(vctx);
	sbuf = &queue->out_buf[vb->index];

	for (i = 0; i < CAPTURE_NODE_MAX; i++) {
		cap_node = &frame->node_group->capture[i];
		if (!_paf_slot(cap_node->vid, &pindex))
			continue;

		_paf_dma_out_cfg(device, subdev, frame, cap_node, pindex, pmap);

		if (cap_node->request)
			frame->dbuf_pdp_stat[0] = sbuf->sub[i].dbuf[0];

		cap_node->result = 1;
	}

	ret = is_itf_s_param(device, frame, pmap);
	if (ret) {
		mrerr("is_itf_s_param is fail(%d)", device, frame, ret);
		goto p_err;
	}

p_err:
	return ret;
}

static const struct is_subdev_ops is_subdev_paf_ops = {
	.tag = is_ischain_paf_tag,
};

const struct is_subdev_ops *pablo_get_is_subdev_paf_ops(void);
const struct is_subdev_ops *pablo_get_is_subdev_paf_ops(void)
{
	return &is_subdev_paf_ops;
}
KUNIT_EXPORT_SYMBOL(pablo_get_is_subdev_paf_ops);

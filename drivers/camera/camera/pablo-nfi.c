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

#include "is-device-sensor.h"
#include "is-device-sensor-peri.h"
#include "is-device-csi.h"
#include "is-hw-dvfs.h"
#include "is-hw-api-csis_pdp_top.h"
#include "pablo-kernel-api-wrap.h"

static int pablo_nfi_set_size(struct is_device_sensor *ids, struct is_frame *dummy_frame,
			      struct is_frame *real_frame, u32 nfi_toggle)
{
	int ret;
	struct is_group *group, *child;
	struct camera2_node_group *node_group;
	struct camera2_node ldr_node = { 0 };
	u32 curr_w, curr_h, next_w, next_h;
	IS_DECLARE_PMAP(pmap);
	struct is_sensor_cfg *sensor_cfg = ids->cfg[nfi_toggle];

	node_group = dummy_frame->node_group;
	memcpy(node_group, real_frame->node_group, sizeof(struct camera2_node_group));

	is_sensor_calc_otf_size(ids, sensor_cfg, &next_w, &next_h);
	curr_w = is_sensor_g_bns_width(ids);
	curr_h = is_sensor_g_bns_height(ids);

	minfo("[NFI][set%s] Generate Next Size (%dx%d -> %dx%d)\n", ids,
	      nfi_toggle == NFI_TOGGLE_0 ? "A" : "B", curr_w, curr_h, next_w, next_h);

	CALL_HW_CHAIN_INFO_OPS(&is_get_is_core()->hardware, make_node_group_size, node_group,
			       curr_w, curr_h, next_w, next_h);

	IS_INIT_PMAP(pmap);
	is_ischain_s_sensor_size(ids->ischain, pmap, sensor_cfg, dummy_frame);

	group = &ids->group_sensor;
	child = group->child;
	while (child) {
		if (child->slot == GROUP_SLOT_PAF) {
			child = child->child;
			continue;
		}
		ret = CALL_SOPS(&child->leader, tag, ids->ischain, dummy_frame, &ldr_node);
		if (ret) {
			mgerr("[NFI] leader tag ops is fail(%d)", child, child, ret);
			return ret;
		}

		child = child->child;
	}

	return 0;
}

static int pablo_nfi_trigger(struct is_device_sensor *ids, bool en)
{
	bool curr_toggle = ids->nfi_toggle;
	bool next_toggle = !curr_toggle;
	struct is_sensor_cfg *next_sensor_cfg = ids->cfg[next_toggle];
	struct is_device_csi *csi;
	int ret;

	if (!next_sensor_cfg) {
		merr("[NFI] next_sensor_cfg is NULL", ids);
		return -EINVAL;
	}

	csi = v4l2_get_subdevdata(ids->subdev_csi);
	if (!csi) {
		merr("[NFI] CSI is NULL", ids);
		return -EINVAL;
	}

	ret = csis_pdp_top_nfi_en(csi, en, &ids->cfg[curr_toggle]->fid_loc);
	if (ret) {
		merr("[NFI] failed to call csis_pdp_top_nfi_en()", ids);
		return ret;
	}

	if (en) {
		csi->sensor_cfg[next_toggle] = next_sensor_cfg;
		csi_set_nfi(csi, next_sensor_cfg, next_toggle);
	} else {
		csi_unset_nfi(csi);
		ids->cfg[next_toggle] = csi->sensor_cfg[next_toggle] = NULL;
	}

	minfo("[NFI] %s done\n", ids, __func__);

	return 0;
}

static struct is_frame *pablo_nfi_get_latest_frame(struct is_device_sensor *ids,
						   struct is_framemgr *framemgr)
{
	struct is_frame *frame = NULL;
	enum is_frame_state state;

	state = FS_REQUEST;
	while (state <= FS_COMPLETE) {
		frame = peek_frame(framemgr, state);
		if (frame)
			break;
		state++;
	}

	if (unlikely(!frame)) {
		merr("[NFI] frame is NULL", ids);
		return NULL;
	}

	if (!frame->node_group) {
		merr("[NFI] node_group of frame is NULL", ids);
		return NULL;
	}

	return frame;
}

static int pablo_nfi_destroy_dummy_frame(struct is_device_sensor *ids)
{
	struct is_framemgr *framemgr;
	struct is_group *group = &ids->group_sensor;

	if (!ids->nfi_frame_set) {
		mwarn("[NFI] dummy frame is already destroyed.", ids);
		return 0;
	}

	framemgr = GET_HEAD_GROUP_FRAMEMGR(group);
	if (!framemgr) {
		merr("[NFI] framemgr is NULL", ids);
		return -EINVAL;
	}

	framemgr->queued_count[FS_DUMMY] = 0;
	INIT_LIST_HEAD(&framemgr->queued_list[FS_DUMMY]);
	pablo_free(ids->nfi_frame_set);
	ids->nfi_frame_set = NULL;

	return 0;
}

static int pablo_nfi_create_dummy_frame(struct is_device_sensor *ids)
{
	struct pablo_frame_set *frame_set;
	struct is_framemgr *framemgr;
	struct is_group *group = &ids->group_sensor;
	struct is_frame *dummy_frame, *real_frame;
	int ret, i;
	bool is_diff = false;

	if (ids->nfi_frame_set) {
		for (i = 0; i < NFI_TOGGLE_MAX && !is_diff; ++i) {
			if (ids->nfi_frame_set[i].sensor_mode != ids->cfg[i]->mode)
				is_diff = true;
		}
		if (!is_diff) {
			minfo("[NFI] dummy frame is already created.\n", ids);
			return 0;
		}
		minfo("[NFI] dummy frame is destroyed because sensor mode is changed.\n", ids);
		pablo_nfi_destroy_dummy_frame(ids);
	}

	framemgr = GET_HEAD_GROUP_FRAMEMGR(group);
	if (!framemgr) {
		merr("[NFI] framemgr is NULL", ids);
		return -EINVAL;
	}

	real_frame = pablo_nfi_get_latest_frame(ids, framemgr);
	if (!real_frame) {
		merr("[NFI] failed to pablo_nfi_get_latest_frame", ids);
		return -EINVAL;
	}

	frame_set = pablo_malloc(sizeof(struct pablo_frame_set) * NFI_TOGGLE_MAX, GFP_KERNEL);
	if (!frame_set) {
		merr("[NFI] failed to alloc frame_set", ids);
		return -EINVAL;
	}
	ids->nfi_frame_set = frame_set;

	for (i = 0; i < NFI_TOGGLE_MAX; ++i) {
		frame_set[i].sensor_mode = ids->cfg[i]->mode;
		frame_set[i].frame.index = i;
		frame_set[i].frame.parameter = &frame_set[i].parameter;
		frame_set[i].frame.shot_ext = &frame_set[i].shot_ext;
		frame_set[i].frame.shot = &frame_set[i].shot_ext.shot;
		frame_set[i].frame.node_group = &frame_set[i].shot_ext.node_group;
		dummy_frame = &frame_set[i].frame;
		put_frame(framemgr, dummy_frame, FS_DUMMY);

		ret = pablo_nfi_set_size(ids, dummy_frame, real_frame, i);
		if (ret) {
			pablo_nfi_destroy_dummy_frame(ids);
			return ret;
		}
	}

	return 0;
}

static void pablo_nfi_dvfs_control(struct is_device_sensor *ids, bool enable)
{
	struct is_dvfs_ctrl *dvfs_ctrl;

	if (!ids->resourcemgr)
		return;

	dvfs_ctrl = &ids->resourcemgr->dvfs_ctrl;

	if (enable) {
		/*
		 * Raise MIF to maximum and set NFI‑specific OTF scenario
		 * MIF: It needs MAX level to increase ICPU performance to reduce frame drop.
		 * OTF: It needs upper level if sensor speed is higher than previous mode.
		 */
		is_set_mif_max(dvfs_ctrl, true);
		/* TODO: It should be changed to the proper level. */
		is_set_dvfs_otf(dvfs_ctrl, IS_SN_MAX);
	} else {
		/* Restore the original DVFS settings */
		is_set_mif_max(dvfs_ctrl, false);
		is_set_dvfs_otf(dvfs_ctrl, dvfs_ctrl->static_ctrl->cur_scenario_id);
	}
}

void pablo_nfi_set(struct work_struct *data)
{
	struct is_device_sensor *ids = container_of(data, struct is_device_sensor, nfi_work);
	bool en;
	int ret;

	if (ids->nfi_state == NFI_OFF) {
		ret = pablo_nfi_create_dummy_frame(ids);
		if (ret) {
			merr("[NFI] failed to pablo_nfi_create_dummy_frame(%d)", ids, ret);
			return;
		}

		pablo_nfi_dvfs_control(ids, true);

		ids->nfi_state = NFI_TRIGGER_1ST;
		en = true;
	} else if (ids->nfi_state == NFI_TRIGGER_1ST_DONE) {
		ids->nfi_state = NFI_TRIGGER_2ND;
		en = true;
	} else if (ids->nfi_state >= NFI_DONE_FRAME_END) {
		en = false;
		fsleep(500);
	} else {
		mwarn("[NFI] invalid nfi_state(%d)", ids, ids->nfi_state);
		goto err;
	}

	ret = pablo_nfi_trigger(ids, en);
	if (ret)
		goto err;

	if (ids->nfi_state == NFI_TRIGGER_1ST) {
		ids->nfi_state = NFI_TRIGGER_1ST_DONE;
	} else if (ids->nfi_state == NFI_TRIGGER_2ND) {
		ids->nfi_state = NFI_TRIGGER_2ND_DONE;
	} else if (ids->nfi_state >= NFI_DONE_FRAME_END) {
		ids->nfi_state = NFI_OFF;

		pablo_nfi_dvfs_control(ids, false);
	}

	return;

err:
	ids->nfi_state = NFI_OFF;
}

void pablo_nfi_reset(struct is_device_sensor *ids)
{
	pablo_nfi_destroy_dummy_frame(ids);

	if (ids->nfi_state)
		pablo_nfi_trigger(ids, false);
}

int pablo_nfi_set_module(struct is_device_sensor *device, struct v4l2_ext_control *ext_ctrl)
{
	int ret;
	struct is_sensor_mode mode;
	bool next_mode = true;
	struct is_sensor_cfg *next_sensor_cfg;
	int try_cnt = 10;
	const int time_10ms = 10000;
	struct is_device_csi *csi;

	csi = v4l2_get_subdevdata(device->subdev_csi);
	if (!csi) {
		merr("[NFI] CSI is NULL", device);
		return -ENODEV;
	}

	while (--try_cnt > 0) {
		if (device->nfi_state == NFI_OFF)
			break;

		mwarn("[NFI] Previous NFI capture is in progress. Waiting...", device);
		fsleep(time_10ms);
	}

	if (device->nfi_state != NFI_OFF) {
		merr("[NFI] Timeout waiting for NFI state to become NFI_OFF (Previous state: %d)",
		     device, device->nfi_state);
		return -EBUSY;
	}

	ret = pkaw_copy_from_user(&mode, ext_ctrl->ptr, sizeof(struct is_sensor_mode));
	if (ret) {
		err("[NFI] pkaw_copy_from_user of V4L2_CID_SENSOR_SET_NFI is fail(%d)", ret);
		return ret;
	}

	next_sensor_cfg = is_sensor_select_mode(device, &mode);
	if (!next_sensor_cfg)
		return -EINVAL;

	ret = csi_prepare_nfi(csi, next_sensor_cfg, next_mode);
	if (ret)
		return ret;

	device->cfg[next_mode] = next_sensor_cfg;
	is_sensor_set_dynamic_sensor_cfg(device->cfg[next_mode], mode.ex_mode_dynamic);
#if IS_ENABLED(CONFIG_NFI_SUPPORT)
	device->group_sensor.intent_ctl.vendor_nfiSensorMode = next_mode;
	minfo("[SS%d:D][NFI] vendor_nfiSensorMode:%d\n", device, device->device_id,
	      device->group_sensor.intent_ctl.vendor_nfiSensorMode);

	is_sensor_peri_set_nfi_sensor_mode_info(device);
#endif

	return 0;
}

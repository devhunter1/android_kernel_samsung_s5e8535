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

#include "pablo-subdev-api.h"
#include "is-hw-dvfs.h"
#include "is-common-config.h"
#include "is-hw-chain.h"
#include "is-core.h"

static bool _is_crop_zoom(struct is_crop *input, struct is_crop *incrop, struct is_crop *output)
{
	/* crop condition(except crop for aspect ratio) */
	if (input->w > incrop->w && input->h > incrop->h) {
		/* scale-up condition */
		if (incrop->w < output->w || incrop->h < output->h)
			return true;
	}

	return false;
}

#define REAR_MASK  (BIT(SP_REAR) | BIT(SP_REAR2) | BIT(SP_REAR3) | BIT(SP_REAR4))
#define FRONT_MASK (BIT(SP_FRONT) | BIT(SP_FRONT2) | BIT(SP_FRONT4))

static bool _is_dual_recording(struct is_device_ischain *device)
{
	struct is_device_sensor *ids;
	u32 device_id, sensor_num, rear_mask, front_mask;
	u32 sensor_active_map = 0;

	for (device_id = 0; device_id < IS_SENSOR_COUNT; device_id++) {
		ids = is_get_sensor_device(device_id);
		if (!ids || !test_bit(IS_SENSOR_START, &ids->state) ||
		    (ids->position > SENSOR_POSITION_MAX))
			continue;
		sensor_active_map |= BIT(ids->position);
	}

	sensor_num = is_get_bit_count(sensor_active_map);
	rear_mask = sensor_active_map & REAR_MASK;
	front_mask = sensor_active_map & FRONT_MASK;

	if (sensor_num >= 2 && rear_mask && front_mask) {
		mdbg_dvfs(
			1,
			"[DVFS] %s() dual_rec, sensor_num: %d, rear mask: 0x%x, front mask: 0x%x\n",
			device, __func__, sensor_num, rear_mask, front_mask);
		return true;
	}

	return false;
}

int pablo_update_dvfs_for_zoom(struct is_device_ischain *device, struct is_frame *frame,
			       struct pablo_crop_region *region)
{
	struct camera2_node *node;
	struct is_dvfs_ctrl *dvfs_ctrl;
	bool crop_zoom = false, crop_zoom_adj = false;
	int crop_outside_clk, crop_process_clk;
	u32 scen_lv, find_lv, adj_lv, cur_scenario_id;

	if (!device->resourcemgr) {
		merr("failed to get resourcemgr", device);
		return -EINVAL;
	}

	node = &frame->node_group->leader;
	dvfs_ctrl = &device->resourcemgr->dvfs_ctrl;
	cur_scenario_id = dvfs_ctrl->static_ctrl->cur_scenario_id;

	if (!dvfs_ctrl->dvfs_info.dvfs_data) {
		merr("failed to get dvfs data", device);
		return -EINVAL;
	}
	adj_lv = scen_lv = dvfs_ctrl->dvfs_info.dvfs_data[cur_scenario_id][IS_DVFS_ISP];

	crop_zoom = _is_crop_zoom(&region->input, &region->incrop, &region->output);
	if (crop_zoom) {
		if (dvfs_ctrl->rnr_mode.rnr || _is_dual_recording(device))
			crop_process_clk = dvfs_ctrl->dvfs_info.qos_tb[IS_DVFS_ISP][scen_lv].frq;
		else
			crop_process_clk = is_hw_dvfs_get_m2m_clock(
				device,
				region->output.w + (region->crop_base.w - region->crop_src.w),
				region->output.h);

		crop_outside_clk = is_hw_dvfs_get_m2m_clock(
			device, region->crop_base.w, (region->crop_base.h - region->crop_src.h));

		if (crop_process_clk < 0 || crop_outside_clk < 0)
			goto set_dvfs_zoom;

		find_lv = pablo_get_dvfs_level_from_clock(dvfs_ctrl, IS_DVFS_ISP,
							  (crop_process_clk + crop_outside_clk));

		mlvdbgs(4,
			"[F%d] in[%d,%d]->scale up[%d, %d]->incrop[%d,%d,%d,%d]=>crop[%d,%d,%d,%d]->out[%d,%d] => (%d)x(%d)(clk:%d+%d=%d)(lv: %d)\n",
			frame, node->vid, frame->fcount, region->input.w, region->input.h,
			region->crop_base.w, region->crop_base.h, region->incrop.x,
			region->incrop.y, region->incrop.w, region->incrop.h, region->crop_src.x,
			region->crop_src.y, region->crop_src.w, region->crop_src.h,
			region->output.w, region->output.h, region->crop_base.w,
			(region->crop_base.h - region->crop_src.h), crop_process_clk,
			crop_outside_clk, (crop_process_clk + crop_outside_clk), find_lv);

		if (scen_lv <= find_lv)
			goto set_dvfs_zoom;

		crop_zoom_adj = true;
		adj_lv = find_lv;
	}

set_dvfs_zoom:
	mlvdbgs(3, "[F%d] zoom_in (%d), crop_zoom_adj(%d), dvfs lv(scen %d->adj %d)\n", frame,
		node->vid, frame->fcount, crop_zoom, crop_zoom_adj, scen_lv, adj_lv);

	/* set dvfs boost lv */
	is_set_dvfs_zoom(dvfs_ctrl, crop_zoom_adj, adj_lv);

	return 0;
}

int pablo_update_dvfs_for_rnr(struct is_device_ischain *device, bool next_rnr)
{
	struct is_dvfs_ctrl *dvfs_ctrl;
	struct is_dvfs_rnr_mode *rnr_mode;
	int scenario_id;

	if (!device->resourcemgr) {
		mwarn("resourcemgr is NULL", device);
		return 0;
	}

	dvfs_ctrl = &device->resourcemgr->dvfs_ctrl;
	rnr_mode = &dvfs_ctrl->rnr_mode;

	if (BOOL(rnr_mode->rnr) == next_rnr)
		return 0;

	minfo("[DVFS] recursiveNR %s\n", device, next_rnr ? "ON" : "OFF");
	rnr_mode->rnr = next_rnr;
	scenario_id = is_hw_dvfs_get_scenario(device, IS_DVFS_STATIC);
	pablo_set_static_dvfs(dvfs_ctrl, scenario_id, IS_DVFS_PATH_M2M, false);

	return 0;
}

int pablo_update_dvfs_for_dvnr(struct is_device_ischain *device, bool next_dvnr)
{
	struct is_dvfs_ctrl *dvfs_ctrl;
	struct is_dvfs_dvnr_mode *dvnr_mode;
	int scenario_id;

	if (!device->resourcemgr) {
		mwarn("resourcemgr is NULL", device);
		return 0;
	}

	dvfs_ctrl = &device->resourcemgr->dvfs_ctrl;
	dvnr_mode = &dvfs_ctrl->dvnr_mode;

	if (BOOL(dvnr_mode->dvnr) == next_dvnr)
		return 0;

	minfo("[DVFS] DVNR %s\n", device, next_dvnr ? "ON" : "OFF");
	dvnr_mode->dvnr = next_dvnr;
	scenario_id = is_hw_dvfs_get_scenario(device, IS_DVFS_STATIC);
	pablo_set_static_dvfs(dvfs_ctrl, scenario_id, IS_DVFS_PATH_M2M, false);

	return 0;
}

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
static struct pablo_kunit_subdev_api_ops pablo_subdev_api_ops = {
	.is_crop_zoom = _is_crop_zoom,
	.update_dvfs_for_zoom = pablo_update_dvfs_for_zoom,
	.update_dvfs_for_rnr = pablo_update_dvfs_for_rnr,
	.update_dvfs_for_dvnr = pablo_update_dvfs_for_dvnr,
};

struct pablo_kunit_subdev_api_ops *pablo_kunit_get_subdev_api_ops(void)
{
	return &pablo_subdev_api_ops;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_subdev_api_ops);
#endif

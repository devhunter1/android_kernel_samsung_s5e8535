// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2021 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/module.h>
#include <linux/delay.h>
#include <videodev2_exynos_camera.h>
#include <linux/vmalloc.h>

#include "pablo-self-test-result.h"
#include "is-core.h"
#include "pablo-framemgr.h"
#include "is-resourcemgr.h"
#include "is-device-sensor.h"
#include "is-video.h"
#include "is-hw.h"
#include "pablo-phy-tune.h"
#include "pablo-utc.h"

/*
 * @sensor self test
 */

DEFINE_MUTEX(open_lock);

static int pablo_test_get_sensor_run(char *buffer, const struct kernel_param *kp);
static const struct kernel_param_ops pablo_param_ops_sensor_run = {
	.set = pablo_test_set_sensor_run,
	.get = pablo_test_get_sensor_run,
};

module_param_cb(test_sensor_run, &pablo_param_ops_sensor_run, NULL, 0644);

enum pablo_type_sensor_run {
	PABLO_SENSOR_RUN_STOP = 0,
	PABLO_SENSOR_RUN_START,
};

enum pst_csi_status {
	PST_CSI_SIZE,
	PST_CSI_MAX,
};

static DECLARE_BITMAP(result_sensor, sizeof(unsigned long) * 8);
static const u32 pst_csi_camdev_id[PST_CSI_MAX] = {
	1225, /* csi s_fmt */
};

struct pablo_info_sensor_run {
	u32 width;
	u32 height;
	u32 fps;
	u32 ex_mode;
	u32 ex_mode_format;
};

static struct pablo_info_sensor_run sr_info[SENSOR_POSITION_MAX];

static u32 sr_act[SENSOR_POSITION_MAX];

static struct is_fmt fmt = {
	.name		= "BAYER 12bit packed single plane",
	.pixelformat	= V4L2_PIX_FMT_SRGB36P_SP,
	.num_planes	= 1 + NUM_OF_META_PLANE,
	.bitsperpixel	= { 12 },
	.hw_format	= DMA_INOUT_FORMAT_RGB,
	.hw_order	= DMA_INOUT_ORDER_NO,
	.hw_bitwidth	= DMA_INOUT_BIT_WIDTH_12BIT,
	.hw_plane	= DMA_INOUT_PLANE_3,
};

struct is_device_sensor *sensor[SENSOR_POSITION_MAX];
static int sensor_self_stop(u32 position)
{
	int ret;
	struct is_device_csi *csi;
	struct is_video_ctx *vctx;
	struct is_queue *queue;

	if (!sensor[position]) {
		err("sensor is NULL");
		return -ENODEV;
	}

	vctx = sensor[position]->group_sensor.leader.vctx;
	queue = vctx->queue;

	csi = v4l2_get_subdevdata(sensor[position]->subdev_csi);
	pst_result_csi_irq(csi);

	ret = is_sensor_close(sensor[position]);
	if (ret) {
		err("fail is_sensor_close(%d)", ret);
		return ret;
	}

	/* HACK */
	ret = phy_power_off(csi->phy);
	if (ret)
		err("failed to csi%d power off", csi->otf_info.csi_ch);

	pablo_free(queue);
	pablo_free(vctx);

	sensor[position] = NULL;

	return 0;
}

static void pst_check_csi_input_size(u32 position)
{
	bool cond;
	struct is_device_csi *csi;
	u32 width, height;

	csi = (struct is_device_csi *)v4l2_get_subdevdata(sensor[position]->subdev_csi);
	width = csi->sensor_cfg[csi->nfi_toggle]->input[0].width;
	height = csi->sensor_cfg[csi->nfi_toggle]->input[0].height;

	cond = (width == sensor[position]->sensor_width) && (height == sensor[position]->sensor_height);
	UTC_UPDATE_BIT(PST_CSI_SIZE, result_sensor, cond);
}

static int sensor_self_start(u32 position)
{
	int ret;
	u32 i, device_id, rsc_type, video_id;
	u32 scenario = SENSOR_SCENARIO_VISION;
	u32 stream_ldr = 1;
	struct is_video_ctx *vctx;
	struct v4l2_streamparm param;
	struct is_core *core;
	struct is_queue *queue;
	struct is_video *video;
	struct is_module_enum *module;
	struct is_device_csi *csi;
	struct is_device_ischain *ischain;

	core = is_get_is_core();

	for (i = 0; i < IS_SENSOR_COUNT; i++) {
		ret = is_search_sensor_module_with_position(&core->sensor[i],
							position, &module);
		if (!ret) {
			device_id = i;
			info("%s: pos(%d) dev(%d)", __func__, position, device_id);
			break;
		}
	}

	if (ret) {
		err("position(%d) is not supported.", position);
		return -ENODEV;
	}

	rsc_type = device_id + RESOURCE_TYPE_SENSOR0;
	video_id = device_id + IS_VIDEO_SS0_NUM;

	ret = is_resource_open(&core->resourcemgr, rsc_type, (void **)(&sensor[position]));
	if (ret) {
		err("fail is_resource_open(%d)", ret);
		return ret;
	}

	video = &sensor[position]->video;
	vctx = pablo_zalloc(sizeof(struct is_video_ctx), GFP_KERNEL);
	if (!vctx) {
		err("is_video_ctx alloc fail");
		return -ENOMEM;
	}
	vctx->instance = 0;
	vctx->device = &sensor[position];
	vctx->video = video;
	vctx->queue = pablo_zalloc(sizeof(struct is_queue), GFP_KERNEL);
	if (!vctx->queue) {
		err("is_queue alloc fail");
		ret = -ENOMEM;
		goto p_queue_err;
	}

	queue = vctx->queue;
	snprintf(queue->name, sizeof(queue->name), "%s", vn_name[video_id]);
	frame_manager_probe(&queue->framemgr, queue->name);

	mutex_lock(&open_lock);
	ret = is_sensor_open(sensor[position], vctx);
	if (ret) {
		err("fail is_sensor_open(%d)", ret);
		mutex_unlock(&open_lock);
		goto p_open_err;
	}

	for (i = 0; i < IS_STREAM_COUNT; ++i) {
		ischain = &core->ischain[i];
		if (!test_bit(IS_ISCHAIN_OPEN, &ischain->state)) {
			set_bit(IS_ISCHAIN_OPEN, &ischain->state);
			break;
		}
	}
	mutex_unlock(&open_lock);

	ret = is_sensor_s_input(sensor[position], position, scenario, stream_ldr);
	if (ret) {
		err("fail is_sensor_s_input(%d)", ret);
		goto p_err;
	}

	param.parm.capture.timeperframe.denominator = sr_info[position].fps;
	param.parm.capture.timeperframe.numerator = 1;
	param.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;

	ret = is_sensor_s_framerate(sensor[position], &param);
	if (ret) {
		err("fail is_sensor_s_framerate(%d)", ret);
		goto p_err;
	}

	queue->qops = is_get_sensor_device_qops();
	queue->framecfg.format = &fmt;
	sensor[position]->sensor_width = sr_info[position].width;
	sensor[position]->sensor_height = sr_info[position].height;
	sensor[position]->ex_mode = sr_info[position].ex_mode;
	sensor[position]->ex_mode_format = sr_info[position].ex_mode_format;

	ret = CALL_QOPS(queue, s_fmt, sensor[position], queue);
	if (ret) {
		err("fail sensor s_fmt(%d)", ret);
		goto p_err;
	}

	ret = CALL_QOPS(queue, start_streaming, sensor[position], queue);
	if (ret) {
		err("fail sensor start_streaming(%d)", ret);
		goto p_err;
	}

	ret = is_sensor_front_start(sensor[position], 0, 0);
	if (ret) {
		err("fail is_sensor_front_start(%d)", ret);
		goto p_err;
	}

	pst_check_csi_input_size(position);

	/* HACK */
	csi = v4l2_get_subdevdata(sensor[position]->subdev_csi);
	ret = phy_power_on(csi->phy);
	if (ret) {
		err("failed to csi%d power on", csi->otf_info.csi_ch);
		goto p_err;
	}

	return ret;

p_err:
	is_sensor_close(sensor[position]);
p_open_err:
	pablo_free(vctx->queue);
p_queue_err:
	pablo_free(vctx);

	return ret;
}

int pablo_test_set_sensor_run(const char *val, const struct kernel_param *kp)
{
	int ret, argc;
	u32 position, act;
	char **argv;

	argv = argv_split(GFP_KERNEL, val, &argc);
	if (!argv) {
		err("No argument!");
		return -EINVAL;
	}

	if (argc < 2) {
		err("Not enough parameters. %d < 2", argc);
		return -EINVAL;
	}

	ret = kstrtouint(argv[0], 0, &act);
	if (ret) {
		err("Invalid act %d ret %d", act, ret);
		goto func_exit;
	}

	ret = kstrtouint(argv[1], 0, &position);
	if (position >= SENSOR_POSITION_MAX) {
		err("Invalid position %u", position);
		goto func_exit;
	}

	sr_act[position] = act;

	switch (act) {
	case PABLO_SENSOR_RUN_STOP:
		sensor_self_stop(position);

		info("stop sensor\n");
		break;
	case PABLO_SENSOR_RUN_START:
		if (argc < 5) {
			err("Not enough parameters. %d < 5", argc);
			err("ex) echo 1 0 4032 3024 30");
			goto func_exit;
		}

		memset(&sr_info[position], 0x00, sizeof(struct pablo_info_sensor_run));
		ret |= kstrtouint(argv[2], 0, &sr_info[position].width);
		ret |= kstrtouint(argv[3], 0, &sr_info[position].height);
		ret |= kstrtouint(argv[4], 0, &sr_info[position].fps);
		if (argc > 5)
			ret |= kstrtouint(argv[5], 0, &sr_info[position].ex_mode);
		if (argc > 6)
			ret |= kstrtouint(argv[6], 0, &sr_info[position].ex_mode_format);

		if (ret) {
			err("Invalid parameters(ret %d)", ret);
			goto func_exit;
		}

		info("start sensor(position %d: %d x %d @ %d fps, ex(%d) ex_format(%d))\n",
			position, sr_info[position].width, sr_info[position].height,
			sr_info[position].fps, sr_info[position].ex_mode, sr_info[position].ex_mode_format);

		ret = sensor_self_start(position);
		break;
	default:
		err("NOT supported act %u", act);
		goto func_exit;
	}

func_exit:
	argv_free(argv);
	return ret;
}

static int pablo_test_get_sensor_run(char *buffer, const struct kernel_param *kp)
{
	int ret;
	int i, position;

	ret = sprintf(buffer, "> Set\n");
	ret += sprintf(buffer + ret, "# echo <act> <position> <width> <height> <fps> > sensor_run\n");
	ret += sprintf(buffer + ret, " - act: 0=PABLO_SENSOR_RUN_STOP, 1=PABLO_SENSOR_RUN_START\n");
	ret += sprintf(buffer + ret, " - position: 0=REAR 1=FRONT 2=REAR2 3=FRONT2 ...\n");

	for (position = 0; position < SENSOR_POSITION_MAX; ++position) {
		if (!sensor[position])
			continue;
		ret += sprintf(buffer + ret, "act %d position %d width %d height %d fps %d ex %d\n",
				sr_act[position],
				position,
				sr_info[position].width,
				sr_info[position].height,
				sr_info[position].fps,
				sr_info[position].ex_mode);
	}

	ret += sprintf(buffer + ret, "[UTC]\n");
	for (i = 0; i < PST_CSI_MAX; i++)
		ret += sprintf(buffer + ret, "%d:%d\n", pst_csi_camdev_id[i],
			       test_bit(i, result_sensor) ? P_PASS : P_FAIL);

	return ret;
}

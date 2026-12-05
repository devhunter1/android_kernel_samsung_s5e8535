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

#define pr_fmt(fmt) "[@][" KBUILD_MODNAME "] Pablo-Stream-Info: " fmt

#include <linux/types.h>
#include <linux/kernel.h>
#include <linux/ctype.h>
#include <linux/string.h>
#include <linux/mm.h>
#include <linux/slab.h>
#include <linux/module.h>

#include "pablo-debug.h"
#include "pablo-json.h"
#include "pablo-sock.h"
#include "is-core.h"
#include "pablo-kernel-variant.h"
#include "pablo-stream-info.h"

#define INPUT_MAX CSI_VIRTUAL_CH_MAX
#define OUTPUT_MAX MCSC_OUTPUT_MAX
#define SENSOR_ID GROUP_ID_MAX
#define JSON_SUFFIX_SIZE 3

static const char *pablo_stream_name_repro = "REPROCESSING";
static const char *pablo_stream_name_multich = "MULTI CHANNEL";
static const char *pablo_stream_name_preview = "PREVIEW";

static const char *const pablo_stream_edge_io_names[] = {
	"OTF",
	"M2M",
};

enum pablo_stream_info_mode {
	PABLO_STREAM_INFO_MODE_DEFAULT,
	PABLO_STREAM_INFO_MODE_STREAM = PABLO_STREAM_INFO_MODE_DEFAULT,
	PABLO_STREAM_INFO_MODE_IP,
	PABLO_STREAM_INFO_MODE_GET_REMAINED,
	PABLO_STREAM_INFO_MODE_IP_ALL,
	PABLO_STREAM_INFO_MODE_MAX,
};

enum pablo_stream_edge_io {
	PABLO_STREAM_EDGE_IO_OTF,
	PABLO_STREAM_EDGE_IO_M2M,
};

struct pablo_stream_edge {
	bool has;
	enum pablo_stream_edge_io io;
	u32 id;
	u32 connected_node;
	u32 width;
	u32 height;
	u32 format;
};

struct pablo_stream_node {
	u32 id;
	const char *name;
	u32 in_count;
	struct pablo_stream_edge in[INPUT_MAX];
	u32 out_count;
	struct pablo_stream_edge out[OUTPUT_MAX];
};

struct pablo_stream {
	u32 id;
	const char *name;
	const char *sensor;
	u32 node_count;
	struct pablo_stream_node node[];
};

static const char *get_stream_name(unsigned long state)
{
	if (test_bit(IS_GROUP_REPROCESSING, &state))
		return pablo_stream_name_repro;
	else if (test_bit(IS_GROUP_USE_MULTI_CH, &state))
		return pablo_stream_name_multich;
	else
		return pablo_stream_name_preview;
}

static char *add_stream_open_json(char *dst, size_t *rem)
{
	dst = pablo_json_object_open(dst, NULL, rem);
	dst = pablo_json_array_open(dst, "stream", rem);
	return dst;
}

static char *add_stream_close_json(char *dst, size_t *rem)
{
	dst = pablo_json_array_close(dst, rem);
	dst = pablo_json_object_close(dst, rem);
	dst = pablo_json_end(dst, rem);

	/* indicate EOD with new line */
	*(dst++) = '\n';
	--(*rem);

	return dst;
}

static char *make_node_info_json(struct pablo_stream_edge *inout, char *buffer, size_t *rem)
{
	char *p;
	char format_hex[10];

	if (!inout->has)
		return buffer;

	p = pablo_json_object_open(buffer, NULL, rem);
	p = pablo_json_nstr(p, "io", pablo_stream_edge_io_names[inout->io],
			    strlen(pablo_stream_edge_io_names[inout->io]), rem);
	p = pablo_json_uint(p, "id", inout->id, rem);
	p = pablo_json_uint(p, "width", inout->width, rem);
	p = pablo_json_uint(p, "height", inout->height, rem);
	p = pablo_json_uint(p, "connected_node", inout->connected_node, rem);
	p = pablo_json_nstr(p, "format", format_hex,
			    scnprintf(format_hex, sizeof(format_hex), "0x%2x", inout->format), rem);

	p = pablo_json_object_close(p, rem);

	return p;
}

static char *make_stream_info_json(struct pablo_stream *stream, char *buffer, size_t *rem,
				   struct is_param_region *param, bool with_ip_info)
{
	int i, j;
	char *p;
	size_t wr_size;

	p = pablo_json_object_open(buffer, NULL, rem);
	p = pablo_json_uint(p, "id", stream->id, rem);
	p = pablo_json_nstr(p, "name", stream->name, strlen(stream->name), rem);
	p = pablo_json_nstr(p, "sensor", stream->sensor, strlen(stream->sensor), rem);
	p = pablo_json_uint(p, "sensor_id", SENSOR_ID, rem);
	p = pablo_json_array_open(p, "nodes", rem);

	for (i = 0; i < stream->node_count; i++) {
		p = pablo_json_object_open(p, NULL, rem);
		p = pablo_json_nstr(p, "name", stream->node[i].name, strlen(stream->node[i].name),
				    rem);
		p = pablo_json_uint(p, "id", stream->node[i].id, rem);

		if (stream->node[i].in_count) {
			p = pablo_json_array_open(p, "input", rem);
			for (j = 0; j < stream->node[i].in_count; j++)
				p = make_node_info_json(&stream->node[i].in[j], p, rem);
			p = pablo_json_array_close(p, rem);
		}

		if (stream->node[i].out_count) {
			p = pablo_json_array_open(p, "output", rem);
			for (j = 0; j < stream->node[i].out_count; j++)
				p = make_node_info_json(&stream->node[i].out[j], p, rem);
			p = pablo_json_array_close(p, rem);
		}

		if (with_ip_info && param) {
			p = pablo_json_array_open(p, "params", rem);
			wr_size = is_hw_get_param_dump(p, *rem, param, stream->id,
						       stream->node[i].id);
			*rem = (*rem > wr_size) ? *rem - wr_size : 0;
			p += wr_size;
			p = pablo_json_array_close(p, rem);
		}

		p = pablo_json_object_close(p, rem);
	}

	p = pablo_json_array_close(p, rem);
	p = pablo_json_object_close(p, rem);

	return p;
}

static struct is_frame *get_last_frame(u32 stream_id, u32 group_id)
{
	struct is_group *group;
	struct is_framemgr *framemgr;
	struct is_frame *frame = NULL;
	struct is_groupmgr *grpmgr = is_get_groupmgr();
	enum is_frame_state peek_state[] = { FS_COMPLETE, FS_PROCESS, FS_FREE };
	int i;

	group = grpmgr->leader[stream_id];
	while (group) {
		if (group_id == group->id)
			break;
		group = group->next;
	}

	if (!group)
		return NULL;

	framemgr = GET_HEAD_GROUP_FRAMEMGR(group);
	if (!framemgr)
		return NULL;

	for (i = 0; i < ARRAY_SIZE(peek_state); i++) {
		frame = peek_frame_tail(framemgr, peek_state[i]);
		if (frame)
			return frame;
	}

	return NULL;
}

static int fill_csi_node_in_info(struct is_device_ischain *device, u32 group_id,
				 struct pablo_stream_node *node)
{
	u32 link_vc;
	struct is_device_csi *csi;
	struct is_sensor_cfg *sensor_cfg;
	struct is_vci_config *input;
	u32 index = 0;

	csi = v4l2_get_subdevdata(device->sensor->subdev_csi);
	if (!csi) {
		err_hw("CSI is NULL");
		return -EINVAL;
	}

	sensor_cfg = csi->sensor_cfg[0];
	for (link_vc = 0; link_vc < CSI_VIRTUAL_CH_MAX; link_vc++) {
		input = &sensor_cfg->input[link_vc];
		if (input->hwformat == HW_FORMAT_UNKNOWN)
			continue;

		node->in[index].io = PABLO_STREAM_EDGE_IO_OTF;
		node->in[index].id = link_vc;
		node->in[index].connected_node = SENSOR_ID;
		node->in[index].width = input->width;
		node->in[index].height = input->height;
		node->in[index].format = input->extformat;
		node->in[index].has = true;
		index++;
	}
	node->in_count = index;

	return 0;
}

static int fill_mcsc_node_out_info(struct is_device_ischain *device, u32 group_id,
				   struct pablo_stream_node *node)
{
	struct param_mcs_output *dma_output;
	int i;
	int index = 0;
	struct is_frame *frame = get_last_frame(device->instance, group_id);

	if (!frame || frame->fcount == 0)
		return 0;

	for (i = 0; i < MCSC_OUTPUT_MAX; i++) {
		dma_output = is_itf_g_param(device, NULL, PARAM_MCS_OUTPUT0 + i);
		if (dma_output && dma_output->dma_cmd) {
			node->out[index].io = PABLO_STREAM_EDGE_IO_M2M;
			node->out[index].id = i;
			node->out[index].connected_node = node->id;
			node->out[index].width = dma_output->width;
			node->out[index].height = dma_output->height;
			node->out[index].has = true;
			index++;
		}
	}
	node->out_count = index;

	return 0;
}

static int fill_stream_node_info(struct is_device_ischain *device, struct pablo_stream_node *node,
				 struct is_group *group)
{
	if (!node) {
		pr_err("stream node is invalid\n");
		return -EINVAL;
	}

	if (group->id == GROUP_ID_MAX) {
		pr_err("The group is no longer valid because stream has changed\n");
		return -EAGAIN;
	}

	node->id = group->id;
	node->name = group_id_name[group->id];

	if (group->prev) {
		node->in[0].io = test_bit(IS_GROUP_OTF_INPUT, &group->state) ?
					 PABLO_STREAM_EDGE_IO_OTF :
					 PABLO_STREAM_EDGE_IO_M2M;
		node->in[0].connected_node = group->prev->id;
		node->in[0].width = group->leader.input.width;
		node->in[0].height = group->leader.input.height;
		node->in[0].has = true;
		++node->in_count;
	}

	if (IS_SENSOR_GROUP(node->id))
		fill_csi_node_in_info(device, group->id, node);

	if (node->id == GROUP_ID_MCS0)
		return fill_mcsc_node_out_info(device, group->id, node);

	if (group->next) {
		node->out[0].io = test_bit(IS_GROUP_OTF_OUTPUT, &group->state) ?
					  PABLO_STREAM_EDGE_IO_OTF :
					  PABLO_STREAM_EDGE_IO_M2M;
		node->out[0].connected_node = group->next->id;
		node->out[0].width = group->leader.output.width;
		node->out[0].height = group->leader.output.height;
		node->out[0].has = true;
		++node->out_count;
	}

	return 0;
}

int pablo_make_stream_info_json(char *buffer, size_t buf_size, u32 stream_id, bool with_ip_info)
{
	int i, idx, ret;
	u32 group_count;
	char *p = buffer;
	size_t rem, available_size;
	struct is_core *core;
	struct is_groupmgr *grpmgr;
	struct is_group *group;
	struct pablo_stream *stream;
	struct is_device_ischain *device;
	bool is_all = (stream_id == IS_STREAM_COUNT);

	core = is_get_is_core();
	grpmgr = is_get_groupmgr();

	available_size = rem = buf_size;

	/* make stream info json */
	p = add_stream_open_json(p, &rem);

	for (i = 0; i < IS_STREAM_COUNT; i++) {
		if (!is_all && stream_id != i)
			continue;

		if (!test_bit(IS_ISCHAIN_OPEN, &core->ischain[i].state) ||
		    test_bit(IS_ISCHAIN_CLOSING, &core->ischain[i].state))
			continue;

		/* get the number of valid group */
		for (group = grpmgr->leader[i], group_count = 0; group; group = group->next)
			++group_count;

		/* fill stream info */
		stream = pablo_zalloc(struct_size(stream, node, group_count), GFP_KERNEL);
		if (!stream)
			return -ENOMEM;

		group = grpmgr->leader[i];
		if (!group) {
			pablo_free(stream);
			continue;
		}

		stream->id = i;
		stream->sensor = pablo_lib_get_stream_prefix(i);
		stream->node_count = group_count;
		stream->name = get_stream_name(group->state);
		device = is_get_ischain_device(i);
		ret = -1;
		for (group = grpmgr->leader[i], idx = 0; group; group = group->next, idx++) {
			ret = fill_stream_node_info(device, &stream->node[idx], group);
			if (ret)
				break;
		}

		if (!ret)
			p = make_stream_info_json(stream, p, &rem, &device->is_region->parameter,
						  with_ip_info);

		pablo_free(stream);
	}

	if (rem < JSON_SUFFIX_SIZE)
		return -ENOMEM;

	p = add_stream_close_json(p, &rem);

	return (available_size - rem);
}
EXPORT_SYMBOL(pablo_make_stream_info_json);

static int make_ip_info_json(char *buffer, size_t buf_size, struct is_param_region *param,
			     u32 instance, u32 group_id)
{
	size_t wr_size;
	size_t rem = buf_size, available_size = buf_size;
	char *p = buffer;

	p = buffer;
	rem = buf_size;

	p = pablo_json_object_open(p, NULL, &rem);
	p = pablo_json_array_open(p, group_id_name[group_id], &rem);

	wr_size = is_hw_get_param_dump(p, rem, param, instance, group_id);
	rem = (rem > wr_size) ? rem - wr_size : 0;
	if (rem <= JSON_SUFFIX_SIZE) {
		pr_err("%s: buffer overflow rem :%lu, wr_size :%lu\n", __func__, rem, wr_size);
		return -ENOMEM;
	}

	p += wr_size;
	p = pablo_json_array_close(p, &rem);
	p = pablo_json_object_close(p, &rem);
	p = pablo_json_end(p, &rem);

	/* indicate EOD with new line */
	*(p++) = '\n';
	rem--;

	return (available_size - rem);
}

int pablo_make_hw_ip_info_json(char *buffer, size_t buf_size, u32 stream_id, u32 group_id)
{
	struct is_device_ischain *ischain;
	struct is_frame *frame;
	struct is_core *core = is_get_is_core();

	ischain = &core->ischain[stream_id];
	if (!test_bit(IS_ISCHAIN_OPEN, &ischain->state)) {
		pr_err("Not opened stream %d\n", stream_id);
		return -EINVAL;
	}

	frame = get_last_frame(stream_id, group_id);
	if (frame && frame->fcount > 0)
		return make_ip_info_json(buffer, buf_size, &ischain->is_region->parameter,
					 stream_id, group_id);

	pr_warn("Can't find available group info(%d)\n", group_id);

	return -ENODEV;
}
EXPORT_SYMBOL(pablo_make_hw_ip_info_json);

MODULE_LICENSE("GPL");

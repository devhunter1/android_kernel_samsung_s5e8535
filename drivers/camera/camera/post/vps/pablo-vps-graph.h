/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung EXYNOS CAMERA PostProcessing vps driver
 *
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */


#ifndef _VPS_GRAPH_H_
#define _VPS_GRAPH_H_

#include <linux/types.h>

#include "pablo-vps-debug.h"
#include "pablo-hw-api-vps.h"
#include "pablo-vps-mem.h"

#define get_graph_cfg(x)	(&(x->graphmgr.graph_cfg))

#if IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
#define VPS_DEFAULT_GRAPH_TIMEOUT 600000
#else
#define VPS_DEFAULT_GRAPH_TIMEOUT 10000
#endif

#if IS_ENABLED(CONFIG_CAMERA_PP_VPS_V1_0_0_OBJ)
#define VPS_GRAPH_MAX 20
#else
#define VPS_GRAPH_MAX 40
#endif

/*
 * struct vps_graph_fmt - the driver's internal format data
 * @name: format description
 * @pixelformat: the fourcc code for this format, 0 if not applicable
 * @num_planes: number of physically non-contiguous data planes
 */
struct vps_graph_fmt {
	char	*name;
	u32	pixelformat;
	u8	bitperpixel[VPS_MAX_PLANES];
	u8	num_planes:1;	/* num of buffer */
};

/*
 * struct vps_graph_cfg - source/target graph properties
 * @vps_graph_fmt:	buffer format(like virtual screen)
 * @bytesused:	image size in bytes (w x h x bpp)
 */
struct vps_graph_cfg {
	const struct vps_graph_fmt	*graph_fmt;
	unsigned short	width;
	unsigned short	height;
	__u32	pixelformat;
	__u32	bytesused[VPS_MAX_PLANES];
	__u32	num_planes;
};

struct vps_graph {
	u32 id; /* graph id from framework */
	u32 index; /* graph index for graphs array */
	u32 n_loaded_param; /* number of parameters successfully loaded */
	u32 timeout; /* graph timeout from framework */
	atomic_t occupied;
	struct pb_set pb_payload; /* for mapping dma buf at load */
	struct vps_dma_buf *vps_dbuf_load;
	void *private_data;
};

struct vps_graphmgr {
	u32	num_graphs;
	/* for using timer, graphs have to be array, not list node */
	struct vps_graph	graphs[VPS_GRAPH_MAX];
	struct vps_graph_cfg	graph_cfg;
	/* vbq and graphmgr are a 1:1 releation ship */
};

struct vps_graph *vps_graph_add(struct vps_graphmgr *graphmgr, int graph_id,
				int timeout, int *ret);
void vps_graph_del(struct vps_graphmgr *graphmgr, int graph_id);
struct vps_graph *vps_graph_find(struct vps_graphmgr *graphmgr, int graph_id);
struct vps_graph *vps_graph_peek(struct vps_graphmgr *graphmgr);
int vps_graph_count(struct vps_graphmgr *graphmgr);
void vps_graph_clear(struct vps_graphmgr *graphmgr);
#endif

// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series VPS driver
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *	http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "pablo-vps-graph.h"
#include "pablo-vps.h"
#include "pablo-vps-mem.h"

struct vps_graph *vps_graph_add(struct vps_graphmgr *graphmgr, int graph_id,
				int timeout, int *ret)
{
	struct vps_graph *graph = NULL;

	if (check_null(graphmgr))
		return NULL;

	*ret = 0;

	if (vps_graph_find(graphmgr, graph_id)) {
		vps_err("failed to add graph(%d). the graph was already added\n", graph_id);
		*ret = -ERR_DD_LOAD_DUPLICATED_GRAPH_ID;
		return graph;
	}

	for (int i = 0; i < VPS_GRAPH_MAX; i++) {
		/* Find unused */
		if (atomic_cmpxchg(&graphmgr->graphs[i].occupied, 0, 1) == 0) {
			graph = &graphmgr->graphs[i];
			graph->index = i;
			graph->id = graph_id;
			graph->timeout = timeout ? timeout : VPS_DEFAULT_GRAPH_TIMEOUT;
			graph->vps_dbuf_load =
				kzalloc(sizeof(struct vps_dma_buf) * VPS_LOAD_BUF_MAX, GFP_KERNEL);
			if (!graph->vps_dbuf_load)
				vps_err("failed to alloc vps_dbuf_load\n");

			graphmgr->num_graphs++;

			vps_info("graph_id(%x) timeout(%d) num_graphs(%d)\n", graph->id,
				 graph->timeout, graphmgr->num_graphs);
			break;
		}
	}

	if (!graph) {
		vps_err("failed to find unoccupied graph\n");
		*ret = -EAGAIN;
	}

	return graph;
}
EXPORT_SYMBOL_GPL(vps_graph_add);

struct vps_graph *vps_graph_find(struct vps_graphmgr *graphmgr, int graph_id)
{
	struct vps_graph *graph = NULL;

	if (check_null(graphmgr))
		return NULL;

	for (int i = 0; i < VPS_GRAPH_MAX; i++) {
		if (atomic_read(&graphmgr->graphs[i].occupied) &&
			graphmgr->graphs[i].id == graph_id) {
			graph = &graphmgr->graphs[i];
			break;
		}
	}

	return graph;
}
EXPORT_SYMBOL_GPL(vps_graph_find);

struct vps_graph *vps_graph_peek(struct vps_graphmgr *graphmgr)
{
	struct vps_graph *graph = NULL;

	if (check_null(graphmgr))
		return NULL;

	for (int i = 0; i < VPS_GRAPH_MAX; i++) {
		if (atomic_read(&graphmgr->graphs[i].occupied)) {
			graph = &graphmgr->graphs[i];
			break;
		}
	}

	return graph;
}
EXPORT_SYMBOL_GPL(vps_graph_peek);

int vps_graph_count(struct vps_graphmgr *graphmgr)
{
	if (check_null(graphmgr))
		return 0;

	return graphmgr->num_graphs;
}
EXPORT_SYMBOL_GPL(vps_graph_count);

void vps_graph_del(struct vps_graphmgr *graphmgr, int graph_id)
{
	struct vps_graph *graph;
	int index;

	if (check_null(graphmgr))
		return;

	for (index = 0; index < VPS_GRAPH_MAX; index++) {
		if (atomic_read(&graphmgr->graphs[index].occupied) &&
		    graphmgr->graphs[index].id == graph_id) {
			graph = &graphmgr->graphs[index];
			atomic_set(&graph->occupied, 0);
			vps_free_heap(&graph->pb_payload);
			kfree(graph->vps_dbuf_load);

			memset(graph, 0x00, sizeof(struct vps_graph));

			graphmgr->num_graphs--;
			vps_info("graph_id(%x) num_graphs(%d)\n", graph->id, graphmgr->num_graphs);
			break;
		}
	}
}
EXPORT_SYMBOL_GPL(vps_graph_del);

void vps_graph_clear(struct vps_graphmgr *graphmgr)
{
	struct vps_graph *graph;
	int index;

	if (check_null(graphmgr))
		return;

	if (!graphmgr->num_graphs)
		return;

	for (index = 0; index < VPS_GRAPH_MAX; index++) {
		if (atomic_cmpxchg(&graphmgr->graphs[index].occupied, 1, 0) == 1) {
			graph = &graphmgr->graphs[index];
			vps_free_heap(&graph->pb_payload);
			kfree(graph->vps_dbuf_load);

			memset(graph, 0x00, sizeof(struct vps_graph));
		}
	}

	graphmgr->num_graphs = 0;
}
EXPORT_SYMBOL_GPL(vps_graph_clear);

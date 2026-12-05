// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-kunit-test.h"
#include "pablo-vps-graph.h"
#include "pablo-vps.h"
#include "pablo-vps-mem.h"

#define GRAPH_ID 1
static struct pablo_vps_test_ctx {
	struct vps_dev vps;
	struct vps_ctx ctx;
	struct vps_mem vps_mem;
	struct is_priv_buf payload;
} pkt_ctx;

static struct is_mem_ops pkt_mem_ops_ion = {
	.alloc = NULL,
};

static struct is_priv_buf_ops pkt_buf_ops = {
	.sync_for_device = NULL,
	.free = NULL,
};

static struct is_priv_buf *pkt_ion_alloc(
	void *ctx, size_t size, const char *heapname, unsigned int flags)
{
	struct is_priv_buf *payload = &pkt_ctx.payload;

	payload->ops = &pkt_buf_ops;

	return payload;
}

static void pablo_vps_graph_add_kunit_test(struct kunit *test)
{
	struct vps_ctx *ctx = &pkt_ctx.ctx;
	struct vps_graphmgr *graphmgr = &ctx->graphmgr;
	struct vps_graph *graph;
	int test_result = 0;
	int i;

	graph = vps_graph_add(NULL, GRAPH_ID, 0, &test_result);
	KUNIT_EXPECT_NULL(test, graph);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	graph = vps_graph_add(graphmgr, GRAPH_ID, 0, &test_result);
	KUNIT_EXPECT_EQ(test, test_result, 0);
	KUNIT_EXPECT_EQ(test, graphmgr->num_graphs, 1);
	KUNIT_EXPECT_EQ(test, graph->id, GRAPH_ID);

	/* the graph was already added */
	vps_graph_add(graphmgr, GRAPH_ID, 0, &test_result);
	KUNIT_EXPECT_EQ(test, test_result, -ERR_DD_LOAD_DUPLICATED_GRAPH_ID);
	KUNIT_EXPECT_EQ(test, graphmgr->num_graphs, 1);

	for (i = 0; i < VPS_GRAPH_MAX; i++)
		vps_graph_add(graphmgr, GRAPH_ID + i, 0, &test_result);

	vps_graph_add(graphmgr, GRAPH_ID + i, 0, &test_result);
	KUNIT_EXPECT_EQ(test, test_result, -EAGAIN);
}

static void pablo_vps_graph_find_kunit_test(struct kunit *test)
{
	struct vps_ctx *ctx = &pkt_ctx.ctx;
	struct vps_graphmgr *graphmgr = &ctx->graphmgr;
	struct vps_graph *graph;
	int test_result;

	vps_graph_add(graphmgr, GRAPH_ID, 0, &test_result);

	graph = vps_graph_find(NULL, GRAPH_ID);
	KUNIT_EXPECT_NULL(test, graph);

	graph = vps_graph_find(graphmgr, GRAPH_ID);
	KUNIT_EXPECT_EQ(test, graph->id, GRAPH_ID);
}

static void pablo_vps_graph_peek_kunit_test(struct kunit *test)
{
	struct vps_ctx *ctx = &pkt_ctx.ctx;
	struct vps_graphmgr *graphmgr = &ctx->graphmgr;
	struct vps_graph *graph;
	int test_result;

	vps_graph_add(graphmgr, GRAPH_ID, 0, &test_result);

	graph = vps_graph_peek(NULL);
	KUNIT_EXPECT_NULL(test, graph);

	graph = vps_graph_peek(graphmgr);
	KUNIT_EXPECT_EQ(test, graph->id, GRAPH_ID);
}

static void pablo_vps_graph_del_kunit_test(struct kunit *test)
{
	struct vps_ctx *ctx = &pkt_ctx.ctx;
	struct vps_graphmgr *graphmgr = &ctx->graphmgr;
	struct vps_graph *graph_first;
	struct vps_graph *graph_second;
	int test_result;

	graph_first = vps_graph_add(graphmgr, GRAPH_ID, 0, &test_result);
	KUNIT_EXPECT_EQ(test, test_result, 0);
	graph_second = vps_graph_add(graphmgr, GRAPH_ID + 1, 0, &test_result);
	KUNIT_EXPECT_EQ(test, test_result, 0);
	KUNIT_EXPECT_EQ(test, graphmgr->num_graphs, 2);

	vps_graph_del(graphmgr, GRAPH_ID);
	KUNIT_EXPECT_EQ(test, graphmgr->num_graphs, 1);

	/* failed to delete. it already was deleted */
	vps_graph_del(graphmgr, GRAPH_ID);
	test_result = vps_graph_count(graphmgr);
	KUNIT_EXPECT_EQ(test, test_result, 1);

	vps_graph_del(graphmgr, GRAPH_ID + 1);
	test_result = vps_graph_count(graphmgr);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	vps_graph_del(NULL, GRAPH_ID);

	test_result = vps_graph_count(NULL);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_graph_clear_kunit_test(struct kunit *test)
{
	struct vps_ctx *ctx = &pkt_ctx.ctx;
	struct vps_graphmgr *graphmgr = &ctx->graphmgr;
	struct vps_graph *graph;
	int test_result;

	graph = vps_graph_add(graphmgr, GRAPH_ID, 0, &test_result);
	graph = vps_graph_add(graphmgr, GRAPH_ID + 1, 0, &test_result);
	KUNIT_EXPECT_EQ(test, test_result, 0);
	KUNIT_EXPECT_EQ(test, graphmgr->num_graphs, 2);

	vps_graph_clear(graphmgr);
	KUNIT_EXPECT_EQ(test, graphmgr->num_graphs, 0);

	vps_graph_clear(NULL);
}

static int pablo_vps_graph_kunit_test_init(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_ctx *ctx = &pkt_ctx.ctx;
	struct vps_mem *vps_mem = &pkt_ctx.vps_mem;
	struct vps_graphmgr *graphmgr = &ctx->graphmgr;
	struct is_priv_buf *payload = &pkt_ctx.payload;
	struct vps_graph *graph;

	payload->ops = &pkt_buf_ops;

	pkt_mem_ops_ion.alloc = pkt_ion_alloc;
	vps_mem->mem.is_mem_ops = &pkt_mem_ops_ion;
	vps->vps_mem = vps_mem;

	ctx->vps_dev = vps;

	for (int i = 0; i < VPS_GRAPH_MAX; i++) {
		graph = &graphmgr->graphs[i];
		graph->id = 0;
		graph->private_data = ctx;
		graph->pb_payload.pb = payload;
	}

	return 0;
}

static void pablo_vps_graph_kunit_test_exit(struct kunit *test)
{
	struct vps_ctx *ctx = &pkt_ctx.ctx;
	struct vps_graphmgr *graphmgr = &ctx->graphmgr;

	vps_graph_clear(graphmgr);
}

static struct kunit_case pablo_vps_graph_kunit_test_cases[] = {
	KUNIT_CASE(pablo_vps_graph_add_kunit_test),   KUNIT_CASE(pablo_vps_graph_find_kunit_test),
	KUNIT_CASE(pablo_vps_graph_peek_kunit_test),  KUNIT_CASE(pablo_vps_graph_del_kunit_test),
	KUNIT_CASE(pablo_vps_graph_clear_kunit_test), {},
};

struct kunit_suite pablo_vps_graph_kunit_test_suite = {
	.name = "pablo-vps-graph-kunit-test",
	.init = pablo_vps_graph_kunit_test_init,
	.exit = pablo_vps_graph_kunit_test_exit,
	.test_cases = pablo_vps_graph_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_vps_graph_kunit_test_suite);

MODULE_LICENSE("GPL");

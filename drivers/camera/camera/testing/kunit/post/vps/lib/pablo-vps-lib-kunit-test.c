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
#include <linux/cma.h>
#include <linux/of.h>
#include <linux/byteorder/generic.h>

#include "pablo-kunit-test.h"
#include "pablo-vps-debug.h"
#include "pablo-vps-dvfs.h"
#include "pablo-vps-profile.h"
#include "pablo-vps-mem.h"

#define ALLOC_SIZE	 1024
#define VPS_BOOT_FREQ	 800
#define NPE_BOOT_FREQ	 166
#define PROFILE_GRAPH_ID 1
#define PROFILE_INDEX	 PROFILE_TYPE_DRIVER_LOAD_CMD
#define BUF_SIZE	 PAGE_SIZE
#define TEST_FD		 1
#define TEST_DVA	 0xFFFF0000

static struct pablo_vps_mem_ctx {
	struct vps_mem vps_mem;
	struct dma_buf dmabuf;
	struct dma_buf_attachment attachment;
	struct sg_table sgt;
	struct page pg;
	dma_addr_t dva;
	struct is_priv_buf payload;
	u8 test_buf[BUF_SIZE];
} pkt_ctx;

/* Global lists – all objects are released by cleanup_tree() */
static LIST_HEAD(node_list); /* struct my_node */
static LIST_HEAD(prop_list); /* struct my_prop */

/* Wrapper objects – they embed a list_head into the kernel structures. */
struct my_prop {
	struct property prop;
	struct list_head list;
};

struct my_node {
	struct device_node node;
	struct list_head list;
};

/* Release every allocation created for the fake DT. */
static void cleanup_tree(void)
{
	struct my_prop *p, *tmp_p;
	struct my_node *n, *tmp_n;

	list_for_each_entry_safe(p, tmp_p, &prop_list, list)
		kfree(p);
	list_for_each_entry_safe(n, tmp_n, &node_list, list)
		kfree(n);
}

/* Helper: allocate a property (value may be NULL for boolean) */
static struct property *prop_create(const char *name, const __be32 *val, size_t n)
{
	struct my_prop *mp;
	__be32 *buf = NULL;

	mp = kzalloc(sizeof(*mp), GFP_KERNEL);
	if (!mp)
		return NULL;

	if (val) {
		buf = kmemdup(val, n * sizeof(*val), GFP_KERNEL);
		if (!buf) {
			kfree(mp);
			return NULL;
		}
	}

	mp->prop.name = kstrdup(name, GFP_KERNEL);
	mp->prop.length = n * sizeof(*val);
	mp->prop.value = buf;
	mp->prop.next = NULL;

	list_add(&mp->list, &prop_list);
	return &mp->prop;
}

/* Boolean property – just a thin wrapper */
static inline struct property *prop_bool(const char *name)
{
	return prop_create(name, NULL, 0);
}

/* Helper: allocate a device_node */
static struct device_node *mk_node(const char *name, u32 phandle)
{
	struct my_node *mn;

	mn = kzalloc(sizeof(*mn), GFP_KERNEL);
	if (!mn)
		return NULL;

	mn->node.name = kstrdup(name, GFP_KERNEL);
	mn->node.phandle = phandle;
	mn->node.parent = NULL;
	mn->node.child = NULL;
	mn->node.sibling = NULL;
	mn->node.properties = NULL;

	list_add(&mn->list, &node_list);
	return &mn->node;
}

/* Remove a property from a node and free its memory. */
static int remove_property(struct device_node *node, const char *name)
{
	struct property **pp = &node->properties;
	struct my_prop *mp;

	if (!node || !name)
		return -EINVAL;

	while (*pp) {
		if (strcmp((*pp)->name, name) == 0) {
			struct property *prop = *pp;

			*pp = prop->next; /* unlink */
			mp = container_of(prop, struct my_prop, prop);
			list_del(&mp->list); /* global list */
			kfree(prop->value);
			kfree(mp);
			return 0;
		}
		pp = &(*pp)->next;
	}
	return -ENOENT;
}

/* Build the fake DT tree. */
static struct device_node *make_fake_vps_node(void)
{
	struct device_node *root, *vps;
	struct property *p_iommu, *p_fw;

	/* 1) root node */
	root = mk_node("/", 0);
	if (!root)
		return NULL;

	/* 2) vps@291C0000 node (child of root) */
	vps = mk_node("vps@291C0000", 0);
	if (!vps)
		goto err;
	vps->parent = root;
	root->child = vps;

	/* fw_bin-cma-alloc (boolean) */
	p_fw = prop_bool("fw_bin-cma-alloc");
	if (!p_fw) {
		kfree(p_iommu);
		goto err;
	}

	vps->properties = p_fw;

	return vps; /* node to be handed to the platform driver */

err:
	cleanup_tree();
	return NULL;
}

static void kunit_pm_qos_add_request(struct vps_pm_qos_request *req, int exynos_pm_qos_class,
				     s32 value)
{
	/* Do nothing */
};

static void kunit_pm_qos_update_request(struct vps_pm_qos_request *req, s32 new_value)
{
	/* Do nothing */
};

static void kunit_pm_qos_remove_request(struct vps_pm_qos_request *req)
{
	/* Do nothing */
};

static int kunit_pm_qos_request_active(struct vps_pm_qos_request *req)
{
	return 0;
};

static struct is_mem_ops pkt_mem_ops_ion = {
	.alloc = NULL,
};

static struct is_priv_buf_ops pkt_buf_ops = {
	.kvaddr = NULL,
	.dvaddr = NULL,
	.sync_for_device = NULL,
};

static struct is_priv_buf *pkt_ion_alloc(void *ctx, size_t size, const char *heapname,
					 unsigned int flags)
{
	struct is_priv_buf *payload = &pkt_ctx.payload;

	payload->ops = &pkt_buf_ops;

	return payload;
}

static struct is_priv_buf *pkt_ion_alloc_null(void *ctx, size_t size, const char *heapname,
					      unsigned int flags)
{
	return NULL;
}

static struct dma_buf_attachment *pkt_dma_buf_attach(struct dma_buf *dma_buf, struct device *dev)
{
	return &pkt_ctx.attachment;
}

static struct dma_buf_attachment *pkt_dma_buf_attach_err(struct dma_buf *dma_buf,
							 struct device *dev)
{
	return ERR_PTR(-EINVAL);
}

static void pkt_dma_buf_detach(struct dma_buf *dma_buf, struct dma_buf_attachment *db_attach)
{
}

static struct dma_buf *pkt_dma_buf_get(int fd)
{
	return &pkt_ctx.dmabuf;
}

static struct dma_buf *pkt_dma_buf_get_err(int fd)
{
	return ERR_PTR(-EINVAL);
}

static void pkt_dma_buf_put(struct dma_buf *dma_buf)
{
}

static struct sg_table *pkt_dma_buf_map_attachment(struct dma_buf_attachment *db_attach,
						   enum dma_data_direction dir)
{
	return &pkt_ctx.sgt;
}

static struct sg_table *pkt_dma_buf_map_attachment_err(struct dma_buf_attachment *db_attach,
						       enum dma_data_direction dir)
{
	return ERR_PTR(-EINVAL);
}

static void pkt_dma_buf_unmap_attachment(struct dma_buf_attachment *db_attach, struct sg_table *sgt,
					 enum dma_data_direction dir)
{
}

static int pkt_dma_buf_begin_cpu_access(struct dma_buf *dma_buf, enum dma_data_direction dir)
{
	return 0;
}

static int pkt_dma_buf_end_cpu_access(struct dma_buf *dma_buf, enum dma_data_direction dir)
{
	return 0;
}

static void *pkt_dma_buf_vmap(struct dma_buf *dma_buf)
{
	return (void *)&pkt_ctx.test_buf;
}

static void *pkt_dma_buf_vmap_null(struct dma_buf *dma_buf)
{
	return NULL;
}

static void pkt_dma_buf_vunmap(struct dma_buf *dbuf, void *kva)
{
}

static dma_addr_t pkt_get_dva(struct scatterlist *sg)
{
	return TEST_DVA;
}

static dma_addr_t pkt_get_dva_null(struct scatterlist *sg)
{
	return 0;
}

static struct vps_dma_ops pkt_dma_ops = {
	.attach = pkt_dma_buf_attach,
	.detach = pkt_dma_buf_detach,
	.get = pkt_dma_buf_get,
	.put = pkt_dma_buf_put,
	.map_attachment = pkt_dma_buf_map_attachment,
	.unmap_attachment = pkt_dma_buf_unmap_attachment,
	.begin_cpu_access = pkt_dma_buf_begin_cpu_access,
	.end_cpu_access = pkt_dma_buf_end_cpu_access,
	.vmap = pkt_dma_buf_vmap,
	.vunmap = pkt_dma_buf_vunmap,
	.get_dva = pkt_get_dva,
};

static struct page *pkt_cma_alloc(struct cma *cma, unsigned long count, unsigned int align,
				  bool no_warn)
{
	return &pkt_ctx.pg;
}

static struct page *pkt_cma_alloc_failed(struct cma *cma, unsigned long count, unsigned int align,
					 bool no_warn)
{
	return NULL;
}

static dma_addr_t pkt_map_page(struct device *dev, struct page *page, size_t offset, size_t size,
			       enum dma_data_direction dir)
{
	return BUF_SIZE;
}

static dma_addr_t pkt_map_page_failed(struct device *dev, struct page *page, size_t offset,
				      size_t size, enum dma_data_direction dir)
{
	return DMA_MAPPING_ERROR;
}

static void pkt_unmap_page(struct device *dev, dma_addr_t addr, size_t size,
			   enum dma_data_direction dir)
{
}

static bool pkt_cma_release(struct cma *cma, const struct page *pages, unsigned long count)
{
	return true;
}

static phys_addr_t pkt_get_paddr(struct pb_set *pb_set)
{
	return 0;
}

static ulong pkt_get_kva(struct pb_set *pb_set)
{
	return 0;
}

static struct vps_cma_ops pkt_cma_ops = {
	.cma_alloc = pkt_cma_alloc,
	.map_page = pkt_map_page,
	.unmap_page = pkt_unmap_page,
	.cma_release = pkt_cma_release,
	.get_paddr = pkt_get_paddr,
	.get_kva = pkt_get_kva,
};

static struct vps_pm_qos_ops kunit_pm_qos_ops = {
#if IS_ENABLED(CONFIG_EXYNOS_PM_QOS)
	.add_request = kunit_pm_qos_add_request,
	.update_request = kunit_pm_qos_update_request,
	.remove_request = kunit_pm_qos_remove_request,
	.request_active = kunit_pm_qos_request_active,
#endif
};

/* === Raw input values (u32) === */
static u32 typ_vals_raw[2] = { 0, 1 };
static u32 lev_vals_raw[10] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
static u32 frq_vals_raw[10] = { 800, 745, 663, 533, 467, 400, 332, 267, 200, 166 };
static u32 qos_vals_raw[10] = { 800000, 745000, 663000, 533000, 467000,
				400000, 332000, 267000, 200000, 166000 };

static u32 dvfs_default_raw[2] = { 9, 9 };
static u32 dvfs_kpi_raw[2] = { 6, 6 };
static u32 dvfs_30fps_raw[2] = { 6, 6 };
static u32 dvfs_60fps_raw[2] = { 2, 3 };
static u32 dvfs_capture_raw[2] = { 0, 0 };
static u32 dvfs_boot_raw[2] = { 0, 9 };
static u32 dvfs_load_graph_raw[2] = { 0, 9 };

/* === Converted BE buffers === */
static __be32 typ_vals[2];
static __be32 lev_vals[2][10];
static __be32 frq_vals[2][10];
static __be32 qos_vals[2][10];

static __be32 dvfs_default[2];
static __be32 dvfs_kpi[2];
static __be32 dvfs_30fps[2];
static __be32 dvfs_60fps[2];
static __be32 dvfs_capture[2];
static __be32 dvfs_boot[2];
static __be32 dvfs_load_graph[2];

static struct property vps_props[4];
static struct property npe_props[4];
static struct property table0_props[8];

/* === Node definitions === */
static struct device_node vps_node = {
	.name = "VPS",
	.full_name = "/vps_qos/VPS",
	.properties = &vps_props[0],
};

static struct device_node npe_node = {
	.name = "NPE",
	.full_name = "/vps_qos/NPE",
	.properties = &npe_props[0],
};

static struct device_node vps_qos_node = {
	.name = "vps_qos",
	.full_name = "/vps_qos",
	.child = &vps_node,
};

static struct device_node table0_node = {
	.name = "table0",
	.full_name = "/vps_dvfs/table0",
	.properties = &table0_props[0],
};

static struct device_node vps_dvfs_node = {
	.name = "vps_dvfs",
	.full_name = "/vps_dvfs",
	.child = &table0_node,
};

static struct device_node np_node = {
	.name = "mock_root",
	.full_name = "/",
	.child = &vps_qos_node,
};

/* === Helper === */
static void convert_u32_array_to_be32(__be32 *dst, const u32 *src, int count)
{
	int i;

	for (i = 0; i < count; i++)
		dst[i] = cpu_to_be32(src[i]);
}

static void convert_all_value(void)
{
	convert_u32_array_to_be32(typ_vals, typ_vals_raw, 2);

	for (int i = 0; i < 2; i++) {
		convert_u32_array_to_be32(lev_vals[i], lev_vals_raw, 10);
		convert_u32_array_to_be32(frq_vals[i], frq_vals_raw, 10);
		convert_u32_array_to_be32(qos_vals[i], qos_vals_raw, 10);
	}

	convert_u32_array_to_be32(dvfs_default, dvfs_default_raw, 2);
	convert_u32_array_to_be32(dvfs_kpi, dvfs_kpi_raw, 2);
	convert_u32_array_to_be32(dvfs_30fps, dvfs_30fps_raw, 2);
	convert_u32_array_to_be32(dvfs_60fps, dvfs_60fps_raw, 2);
	convert_u32_array_to_be32(dvfs_capture, dvfs_capture_raw, 2);
	convert_u32_array_to_be32(dvfs_boot, dvfs_boot_raw, 2);
	convert_u32_array_to_be32(dvfs_load_graph, dvfs_load_graph_raw, 2);
}

/* === Init conversion and node relationships === */
static void init_mock_be_data(void)
{
	convert_all_value();

	/* === Set up node hierarchy === */
	vps_qos_node.parent = &np_node;
	vps_dvfs_node.parent = &np_node;
	vps_qos_node.sibling = &vps_dvfs_node;

	vps_node.parent = &vps_qos_node;
	vps_node.sibling = &npe_node;
	npe_node.parent = &vps_qos_node;

	table0_node.parent = &vps_dvfs_node;

	/* === Assign properties after value conversion === */
	vps_props[0] = (struct property){ .name = "typ",
					  .length = sizeof(__be32),
					  .value = &typ_vals[0],
					  .next = &vps_props[1] };
	vps_props[1] = (struct property){ .name = "lev",
					  .length = sizeof(lev_vals[0]),
					  .value = lev_vals[0],
					  .next = &vps_props[2] };
	vps_props[2] = (struct property){ .name = "frq",
					  .length = sizeof(frq_vals[0]),
					  .value = frq_vals[0],
					  .next = &vps_props[3] };
	vps_props[3] = (struct property){
		.name = "qos", .length = sizeof(qos_vals[0]), .value = qos_vals[0], .next = NULL
	};
	vps_node.properties = &vps_props[0];

	npe_props[0] = (struct property){ .name = "typ",
					  .length = sizeof(__be32),
					  .value = &typ_vals[1],
					  .next = &npe_props[1] };
	npe_props[1] = (struct property){ .name = "lev",
					  .length = sizeof(lev_vals[1]),
					  .value = lev_vals[1],
					  .next = &npe_props[2] };
	npe_props[2] = (struct property){ .name = "frq",
					  .length = sizeof(frq_vals[1]),
					  .value = frq_vals[1],
					  .next = &npe_props[3] };
	npe_props[3] = (struct property){
		.name = "qos", .length = sizeof(qos_vals[1]), .value = qos_vals[1], .next = NULL
	};
	npe_node.properties = &npe_props[0];

	table0_props[0] = (struct property){ .name = "desc",
					     .length = sizeof("VPS dvfs table v0.0"),
					     .value = "VPS dvfs table v0.0",
					     .next = &table0_props[1] };
	table0_props[1] = (struct property){ .name = "vps_dvfs_default",
					     .length = sizeof(dvfs_default),
					     .value = dvfs_default,
					     .next = &table0_props[2] };
	table0_props[2] = (struct property){ .name = "vps_dvfs_kpi",
					     .length = sizeof(dvfs_kpi),
					     .value = dvfs_kpi,
					     .next = &table0_props[3] };
	table0_props[3] = (struct property){ .name = "vps_dvfs_30fps",
					     .length = sizeof(dvfs_30fps),
					     .value = dvfs_30fps,
					     .next = &table0_props[4] };
	table0_props[4] = (struct property){ .name = "vps_dvfs_60fps",
					     .length = sizeof(dvfs_60fps),
					     .value = dvfs_60fps,
					     .next = &table0_props[5] };
	table0_props[5] = (struct property){ .name = "vps_dvfs_capture",
					     .length = sizeof(dvfs_capture),
					     .value = dvfs_capture,
					     .next = &table0_props[6] };
	table0_props[6] = (struct property){ .name = "vps_dvfs_boot",
					     .length = sizeof(dvfs_boot),
					     .value = dvfs_boot,
					     .next = &table0_props[7] };
	table0_props[7] = (struct property){ .name = "vps_dvfs_load_graph",
					     .length = sizeof(dvfs_load_graph),
					     .value = dvfs_load_graph,
					     .next = NULL };
	table0_node.properties = &table0_props[0];
}

static void pablo_vps_lib_debug_kunit_test(struct kunit *test)
{
	static struct pkt_vps_debug_ops *debug_ops;
	void __iomem *iomem;
	int test_result;
	int tmp_log_level, tmp_en_dvfs;
	const char *val = "5 7";
	const char *false_val = "5";
	char *buf;

	debug_ops = pkt_vps_debug_get_ops();
	KUNIT_ASSERT_NOT_NULL(test, debug_ops);

	test_result = debug_ops->dvfs_lvs_set(val, NULL);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	test_result = debug_ops->dvfs_lvs_set(false_val, NULL);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	tmp_en_dvfs = vps_debug_get_en_dvfs();
	vps_debug_set_en_dvfs(0);

	test_result = vps_debug_get_en_dvfs();
	KUNIT_EXPECT_EQ(test, test_result, 0);

	buf = kunit_kzalloc(test, BUF_SIZE, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, buf);

	test_result = debug_ops->dvfs_lvs_get(buf, NULL);
	KUNIT_EXPECT_EQ(test, test_result, 34);

	vps_debug_set_en_dvfs(tmp_en_dvfs);

	tmp_en_dvfs = vps_debug_get_en_dvfs();
	vps_debug_set_en_dvfs(1);

	test_result = debug_ops->dvfs_lvs_get(buf, NULL);
	KUNIT_EXPECT_EQ(test, test_result, 76);

	vps_debug_set_en_dvfs(tmp_en_dvfs);

	tmp_log_level = vps_debug_get_level();
	vps_debug_set_level(VPS_LOG_DBG);

	test_result = vps_debug_get_level();
	KUNIT_EXPECT_EQ(test, test_result, VPS_LOG_DBG);

	vps_debug_set_level(tmp_log_level);

	iomem = kunit_kzalloc(test, ALLOC_SIZE, 0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, iomem);

	memset(iomem, 0xAF, ALLOC_SIZE);
	vps_debug_dump_regs(iomem, ALLOC_SIZE);

	test_result = vps_debug_get_vps_lv();
	KUNIT_EXPECT_EQ(test, test_result, 5);

	test_result = vps_debug_get_npe_lv();
	KUNIT_EXPECT_EQ(test, test_result, 7);

	test_result = vps_debug_get_fw_level();
	KUNIT_EXPECT_EQ(test, test_result, LOG_TYPE_INF);

	kunit_kfree(test, buf);
	kunit_kfree(test, iomem);
}

static void tmp_callback_fn(u32 freq)
{
	pr_info("freq : %u\n", freq);
}

static void pablo_vps_lib_dvfs_kunit_test(struct kunit *test)
{
	struct vps_dvfs_ctrl dvfs_ctrl;
	int test_result, freq;
	int tmp_en_dvfs;

	init_mock_be_data();

	test_result = vps_dvfs_init(&dvfs_ctrl, &np_node, tmp_callback_fn);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	dvfs_ctrl.pm_qos_ops = &kunit_pm_qos_ops;

	tmp_en_dvfs = vps_debug_get_en_dvfs();
	vps_debug_set_en_dvfs(0);

	test_result = vps_dvfs_get_freq(NULL, VPS_DVFS_VPS, VPS_DVFS_SN_BOOT);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	vps_debug_set_en_dvfs(tmp_en_dvfs);

	freq = vps_dvfs_get_freq(&dvfs_ctrl, VPS_DVFS_VPS, VPS_DVFS_SN_BOOT);
	KUNIT_EXPECT_EQ(test, freq, VPS_BOOT_FREQ);

	freq = vps_dvfs_get_freq(&dvfs_ctrl, VPS_DVFS_NPE, VPS_DVFS_SN_BOOT);
	KUNIT_EXPECT_EQ(test, freq, NPE_BOOT_FREQ);

	test_result = vps_dvfs_add(NULL, VPS_DVFS_SN_BOOT);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	test_result = vps_dvfs_add(&dvfs_ctrl, VPS_DVFS_SN_BOOT);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	test_result = vps_dvfs_remove(NULL, VPS_DVFS_SN_BOOT);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	test_result = vps_dvfs_remove(&dvfs_ctrl, VPS_DVFS_SN_BOOT);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	/* Run vps_dvfs_start with en_dvfs enabled */
	tmp_en_dvfs = vps_debug_get_en_dvfs();
	vps_debug_set_en_dvfs(1);
	test_result = vps_dvfs_start(&dvfs_ctrl);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	vps_dvfs_set_queue(&dvfs_ctrl, VPS_DVFS_SN_BOOT);
	KUNIT_EXPECT_EQ(test, dvfs_ctrl.cur_scn, VPS_DVFS_SN_BOOT);

	/* Check whether the dwork is queued */
	vps_dvfs_queue_dwork(&dvfs_ctrl);
	KUNIT_EXPECT_TRUE(test, timer_pending(&dvfs_ctrl.dvfs_set_dwork.timer));

	/* Check whether the dwork is queued by mod_delayed_work */
	vps_dvfs_mod_dwork(&dvfs_ctrl);
	KUNIT_EXPECT_TRUE(test, timer_pending(&dvfs_ctrl.dvfs_set_dwork.timer));

	/* Check whether the dwork is canceld */
	vps_dvfs_queue_dwork(&dvfs_ctrl);
	vps_dvfs_cancel_dwork(&dvfs_ctrl);
	KUNIT_EXPECT_FALSE(test, timer_pending(&dvfs_ctrl.dvfs_set_dwork.timer));

	vps_dvfs_stop(&dvfs_ctrl);
	KUNIT_EXPECT_NULL(test, dvfs_ctrl.wq);

	/* Run vps_dvfs_start with en_dvfs disabled */
	vps_debug_set_en_dvfs(0);
	test_result = vps_dvfs_start(&dvfs_ctrl);
	KUNIT_EXPECT_EQ(test, test_result, 1);

	vps_debug_set_en_dvfs(tmp_en_dvfs);

	vps_dvfs_stop(&dvfs_ctrl);

	/* Run with dvfs_ctrl.wq set to NULL */
	vps_dvfs_queue_dwork(&dvfs_ctrl);
	KUNIT_EXPECT_FALSE(test, timer_pending(&dvfs_ctrl.dvfs_set_dwork.timer));
	vps_dvfs_mod_dwork(&dvfs_ctrl);
	KUNIT_EXPECT_FALSE(test, timer_pending(&dvfs_ctrl.dvfs_set_dwork.timer));
	vps_dvfs_cancel_dwork(&dvfs_ctrl);
}

static void pablo_vps_lib_dma_buf_kunit_test(struct kunit *test)
{
	struct vps_mem *vps_mem = &pkt_ctx.vps_mem;
	struct vps_dma_buf vps_dbuf;
	static struct scatterlist test_sg;
	int test_result;

	vps_mem->dma_ops = &pkt_dma_ops;

	test_result = vps_dma_buf_map(vps_mem, &vps_dbuf, 0, true, NULL);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	test_result = vps_dma_buf_map(vps_mem, &vps_dbuf, TEST_FD, true, NULL);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	test_sg.dma_address = TEST_DVA;

	test_result = vps_get_dva_from_sg(&test_sg);
	KUNIT_EXPECT_EQ(test, test_result, TEST_DVA);

	vps_dma_buf_unmap(vps_mem, &vps_dbuf);
	KUNIT_EXPECT_NULL(test, vps_dbuf.dmabuf);

	pkt_dma_ops.get_dva = pkt_get_dva_null;

	test_result = vps_dma_buf_map(vps_mem, &vps_dbuf, TEST_FD, true, NULL);
	KUNIT_EXPECT_EQ(test, test_result, -ENOMEM);

	pkt_dma_ops.vmap = pkt_dma_buf_vmap_null;

	test_result = vps_dma_buf_map(vps_mem, &vps_dbuf, TEST_FD, true, NULL);
	KUNIT_EXPECT_EQ(test, test_result, -ENOMEM);

	pkt_dma_ops.map_attachment = pkt_dma_buf_map_attachment_err;

	test_result = vps_dma_buf_map(vps_mem, &vps_dbuf, TEST_FD, true, NULL);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	pkt_dma_ops.attach = pkt_dma_buf_attach_err;

	test_result = vps_dma_buf_map(vps_mem, &vps_dbuf, TEST_FD, true, NULL);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	pkt_dma_ops.get = pkt_dma_buf_get_err;

	test_result = vps_dma_buf_map(vps_mem, &vps_dbuf, TEST_FD, true, NULL);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);
}

static void pablo_vps_lib_dma_heap_kunit_test(struct kunit *test)
{
	struct vps_mem *vps_mem = &pkt_ctx.vps_mem;
	struct pb_set pb_set;
	int test_result;

	pkt_mem_ops_ion.alloc = pkt_ion_alloc;
	vps_mem->mem.is_mem_ops = &pkt_mem_ops_ion;

	test_result = vps_alloc_heap(vps_mem, &pb_set, BUF_SIZE, true);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	test_result = vps_dma_sync(&pb_set);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	vps_free_heap(&pb_set);
	KUNIT_EXPECT_NULL(test, pb_set.pb);

	/* check pb_set->pb is NULL or not */
	vps_free_heap(&pb_set);

	pkt_mem_ops_ion.alloc = pkt_ion_alloc_null;
	test_result = vps_alloc_heap(vps_mem, &pb_set, BUF_SIZE, false);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_lib_cma_kunit_test(struct kunit *test)
{
	struct platform_device *pdev;
	struct device_node *of_node;
	struct vps_mem *vps_mem = NULL;
	struct pb_set pb_set;
	int test_result;

	of_node = make_fake_vps_node();
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, of_node);

	pdev = platform_device_alloc("exynos-vps", -1);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, pdev);

	pdev->dev.of_node = of_node;

	/* fw_bin-cma-alloc is enabled and struct cma is NULL */
	vps_mem = vps_mem_init(pdev);
	KUNIT_EXPECT_EQ(test, PTR_ERR(vps_mem), -ENODEV);

	test_result = remove_property(of_node, "fw_bin-cma-alloc");
	KUNIT_EXPECT_EQ(test, test_result, 0);

	/* fw_bin-cma-alloc is enabled and struct cma is NULL */
	vps_mem = vps_mem_init(pdev);
	KUNIT_EXPECT_FALSE(test, IS_ERR(vps_mem));

	vps_mem->cma_ops = &pkt_cma_ops;
	pkt_cma_ops.cma_alloc = pkt_cma_alloc_failed;
	/* cma_alloc_failed */
	test_result = vps_alloc_cma(vps_mem, &pb_set, BUF_SIZE);
	KUNIT_EXPECT_EQ(test, test_result, -ENOMEM);

	pkt_cma_ops.cma_alloc = pkt_cma_alloc;

	/* dma_map_page has error */
	pkt_cma_ops.map_page = pkt_map_page_failed;
	test_result = vps_alloc_cma(vps_mem, &pb_set, BUF_SIZE);
	KUNIT_EXPECT_EQ(test, test_result, -ENOMEM);

	/* normal case */
	pkt_cma_ops.map_page = pkt_map_page;
	test_result = vps_alloc_cma(vps_mem, &pb_set, BUF_SIZE);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	vps_free_cma(vps_mem, &pb_set, BUF_SIZE);
	KUNIT_EXPECT_NULL(test, pb_set.pb);

	vps_mem_deinit(vps_mem);

	platform_device_put(pdev);
	cleanup_tree();
}

static void pablo_vps_lib_profile_kunit_test(struct kunit *test)
{
	void *data_addr;
	ktime_t start_time;

	int test_result;

	vps_profile_init();

	vps_profile_enable(PROFILE_GRAPH_ID);

	test_result = vps_profile_get_enable(PROFILE_GRAPH_ID);
	KUNIT_EXPECT_EQ(test, test_result, 1);

	start_time = ktime_get();

	vps_profile_start(PROFILE_GRAPH_ID, PROFILE_INDEX);
	vps_profile_end(PROFILE_GRAPH_ID, PROFILE_INDEX);

	vps_profile_late_start(PROFILE_GRAPH_ID, start_time, PROFILE_INDEX);
	vps_profile_end(PROFILE_GRAPH_ID, PROFILE_INDEX);

	data_addr = kunit_kzalloc(test,
				  sizeof(struct vps_profile_data) * PROF_DRV_START +
					  sizeof(struct vps_profile_data) * PROF_DRV_MAX,
				  0);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, data_addr);
	vps_profile_disable(PROFILE_GRAPH_ID, (ulong)data_addr);

	test_result = vps_profile_get_enable(PROFILE_GRAPH_ID);
	KUNIT_EXPECT_EQ(test, test_result, 0);
	kunit_kfree(test, data_addr);
}

static int pablo_vps_lib_kunit_test_init(struct kunit *test)
{
	return 0;
}

static void pablo_vps_lib_kunit_test_exit(struct kunit *test)
{
}

static struct kunit_case pablo_vps_lib_kunit_test_cases[] = {
	KUNIT_CASE(pablo_vps_lib_debug_kunit_test),
	KUNIT_CASE(pablo_vps_lib_dvfs_kunit_test),
	KUNIT_CASE(pablo_vps_lib_dma_buf_kunit_test),
	KUNIT_CASE(pablo_vps_lib_dma_heap_kunit_test),
	KUNIT_CASE(pablo_vps_lib_cma_kunit_test),
	KUNIT_CASE(pablo_vps_lib_profile_kunit_test),
	{},
};

struct kunit_suite pablo_vps_lib_kunit_test_suite = {
	.name = "pablo-vps-lib-kunit-test",
	.init = pablo_vps_lib_kunit_test_init,
	.exit = pablo_vps_lib_kunit_test_exit,
	.test_cases = pablo_vps_lib_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_vps_lib_kunit_test_suite);

MODULE_LICENSE("GPL");

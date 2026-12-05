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

#include <linux/dma-heap.h>
#include <kunit/device.h>

#include "pablo-kunit-test.h"
#include "pablo-vps.h"
#include "pablo-hw-api-vps.h"
#include "pmio.h"
#include "pablo-mem.h"

#define NUM_PLANES    1
#define NUM_PARAMS    1
#define GRAPH_ID      1
#define BUF_INDEX     0
#define DMA_FD	      1
#define JOB_ID	      0
#define BUF_COUNT     1
#define TEST_BUF_SIZE 0x100
#define TEST_DMA_BUF_SIZE 0x1000
#define TEST_IOBUF_SIZE 0x5000
#define TEST_DVA      0xFFFF0000
#define PLANES_LENGTH 0x1000

struct pablo_vb2_fileio_buf {
	void *vaddr;
	unsigned int size;
	unsigned int pos;
	unsigned int queued : 1;
};

struct pablo_vb2_fileio_data {
	unsigned int count;
	unsigned int type;
	unsigned int memory;
	struct pablo_vb2_fileio_buf bufs[VB2_MAX_FRAME];
	unsigned int cur_index;
	unsigned int initial_index;
	unsigned int q_count;
	unsigned int dq_count;
	unsigned read_once : 1;
	unsigned write_immediately : 1;
};

static struct pablo_vps_test_ctx {
	struct vps_dev vps;
	struct vps_mem vps_mem;
	struct file file;
	struct is_priv_buf payload;
	struct platform_device pdev;
	struct resource rsc;
} pkt_ctx;

static struct pablo_vps_test_dma_buf {
	struct dma_buf dmabuf;
	struct dma_buf_attachment attachment;
	struct sg_table sgt;
	struct vps_execute_params execute_params;
	u8 test_buf[VPS_SRAM_SIZE];
	ulong kva;
	dma_addr_t dva;
} pkt_dbuf;

static struct pkt_vps_ops *pkt_ops;

static struct is_mem_ops pkt_mem_ops_ion = {
	.alloc = NULL,
};

static ulong pkt_kvaddr(struct is_priv_buf *pbuf)
{
	return (ulong)&pkt_dbuf.test_buf;
}

static dma_addr_t pkt_dvaddr(struct is_priv_buf *pbuf)
{
	return 0;
}

static struct is_priv_buf_ops pkt_buf_ops = {
	.kvaddr = pkt_kvaddr,
	.dvaddr = pkt_dvaddr,
	.sync_for_device = NULL,
};

static struct is_priv_buf *pkt_ion_alloc(
	void *ctx, size_t size, const char *heapname, unsigned int flags)
{
	struct is_priv_buf *payload = &pkt_ctx.payload;

	payload->ops = &pkt_buf_ops;

	return payload;
}

static int vps_interface_send_cmd(struct vps_dev *vps, struct message *msg, struct command *cmd)
{
	return 0;
}

static int vps_interface_send_cmd_nok(struct vps_dev *vps, struct message *msg, struct command *cmd)
{
	return -EINVAL;
}

static int vps_interface_send_process(struct vps_dev *vps, struct vps_job *job,
				      struct vps_msgid_info *msgid_info)
{
	return 0;
}

static int vps_interface_resend_cmd(struct vps_ctx *ctx)
{
	return 0;
}

static struct vps_interface_ops pkt_vps_interface_ops = {
	.send_cmd = vps_interface_send_cmd,
	.send_process = vps_interface_send_process,
	.resend_cmd = vps_interface_resend_cmd,
};

static unsigned long pkt_copy_from_user(void *dst, const void *src, unsigned long size)
{
	memcpy(dst, src, size);

	return 0;
}

static struct pablo_vps_sys_ops pkt_vps_sys_ops = {
	.copy_from_user = pkt_copy_from_user,
};

static struct dma_buf_attachment *pkt_dma_buf_attach(struct dma_buf *dma_buf, struct device *dev)
{
	return &pkt_dbuf.attachment;
}

static struct dma_buf_attachment *pkt_dma_buf_attach_err(struct dma_buf *dma_buf,
							 struct device *dev)
{
	return ERR_PTR(-ENOMEM);
}

static void pkt_dma_buf_detach(struct dma_buf *dma_buf, struct dma_buf_attachment *db_attach)
{
}

static struct dma_buf *pkt_dma_buf_get(int fd)
{
	/* this size will be planes[plane].length in vps_check_vb2_qbuf() */
	pkt_dbuf.dmabuf.size = TEST_DMA_BUF_SIZE;
	return &pkt_dbuf.dmabuf;
}

static struct dma_buf *pkt_dma_buf_get_null(int fd)
{
	return NULL;
}

static void pkt_dma_buf_put(struct dma_buf *dma_buf)
{
}

static struct sg_table *pkt_dma_buf_map_attachment(struct dma_buf_attachment *db_attach,
						   enum dma_data_direction dir)
{
	return &pkt_dbuf.sgt;
}

static struct sg_table *pkt_dma_buf_map_attachment_err(struct dma_buf_attachment *db_attach,
						       enum dma_data_direction dir)
{
	return ERR_PTR(-ENOMEM);
}

static void pkt_dma_buf_unmap_attachment(
	struct dma_buf_attachment *db_attach, struct sg_table *sgt, enum dma_data_direction dir)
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
	return (void *)pkt_dbuf.kva;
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

static struct vps_dma_ops pkt_vps_dma_ops = {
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

static void pablo_vps_core_set_debug_kunit_test(struct kunit *test)
{
	int test_result;
	int tmp_log_level;

	tmp_log_level = vps_debug_get_level();

	vps_debug_set_level(VPS_LOG_DBG);

	test_result = vps_debug_get_level();
	KUNIT_EXPECT_EQ(test, test_result, VPS_LOG_DBG);

	vps_debug_set_level(tmp_log_level);

	test_result = vps_debug_get_fw_level();
	KUNIT_EXPECT_EQ(test, test_result, LOG_TYPE_INF);
}

static void pablo_vps_core_find_format_kunit_test(struct kunit *test)
{
	const struct vps_graph_fmt *fmt;
	u32 pixelformat = V4L2_PIX_FMT_GREY;

	fmt = pkt_ops->find_format(pixelformat);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, fmt);
	KUNIT_EXPECT_EQ(test, fmt->bitperpixel[0], (u8)8);
	KUNIT_EXPECT_EQ(test, fmt->pixelformat, pixelformat);
}

static void pablo_vps_core_v4l2_querycap_kunit_test(struct kunit *test)
{
	struct v4l2_capability cap;
	u32 capabilities = V4L2_CAP_STREAMING | V4L2_CAP_VIDEO_CAPTURE_MPLANE |
			   V4L2_CAP_VIDEO_OUTPUT_MPLANE | V4L2_CAP_DEVICE_CAPS;
	int test_result;

	test_result = pkt_ops->v4l2_querycap(NULL, NULL, &cap);

	KUNIT_EXPECT_EQ(test, test_result, 0);
	KUNIT_EXPECT_EQ(test, cap.capabilities, capabilities);
	KUNIT_EXPECT_EQ(test, strcmp(cap.driver, VPS_MODULE_NAME), 0);
	KUNIT_EXPECT_EQ(test, strcmp(cap.card, VPS_MODULE_NAME), 0);
}

static void pablo_vps_core_v4l2_g_fmt_mplane_kunit_test(struct kunit *test)
{
	struct v4l2_format v_fmt;
	int test_result;
	struct file *file = &pkt_ctx.file;

	test_result = pkt_ops->v4l2_g_fmt_mplane(file, file_to_v4l2_fh(file), &v_fmt);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_core_v4l2_try_fmt_mplane_kunit_test(struct kunit *test)
{
	struct v4l2_format v_fmt;
	struct file *file = &pkt_ctx.file;
	int test_result;

	/* TC : Check v4l2 fmt error */
	test_result = pkt_ops->v4l2_try_fmt_mplane(file, file_to_v4l2_fh(file), &v_fmt);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	/* TC : Check not support vps_graph_fmt */
	v_fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	test_result = pkt_ops->v4l2_try_fmt_mplane(file, file_to_v4l2_fh(file), &v_fmt);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	/* TC : Check not vps_graph_fmt */
	v_fmt.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_GREY;
	test_result = pkt_ops->v4l2_try_fmt_mplane(file, file_to_v4l2_fh(file), &v_fmt);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_core_v4l2_s_fmt_mplane_kunit_test(struct kunit *test)
{
	struct v4l2_format v_fmt;
	struct file *file = &pkt_ctx.file;
	int test_result;

	v_fmt.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;

	test_result = pkt_ops->v4l2_s_fmt_mplane(file, file_to_v4l2_fh(file), &v_fmt);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	/* TC : Check normal process */
	v_fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	v_fmt.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_GREY;
	v_fmt.fmt.pix_mp.num_planes = 1;
	v_fmt.fmt.pix_mp.width = 1080;
	v_fmt.fmt.pix_mp.height = 1;
	test_result = pkt_ops->v4l2_s_fmt_mplane(file, file_to_v4l2_fh(file), &v_fmt);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_core_v4l2_reqbufs_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct v4l2_requestbuffers reqbufs = { 0 };
	int test_result;

	test_result = pkt_ops->v4l2_reqbufs(file, file_to_v4l2_fh(file), &reqbufs);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	reqbufs.count = 1;
	reqbufs.memory = VB2_MEMORY_DMABUF;
	reqbufs.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;

	test_result = pkt_ops->v4l2_reqbufs(file, file_to_v4l2_fh(file), &reqbufs);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_core_v4l2_querybuf_kunit_test(struct kunit *test)
{
	struct v4l2_buffer buf;
	struct file *file = &pkt_ctx.file;
	int test_result;

	test_result = pkt_ops->v4l2_querybuf(file, file_to_v4l2_fh(file), &buf);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);
}

static void pablo_vps_core_vb2_qbuf_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vb2_queue *q = ctx->vbq;
	struct vb2_buffer *tmp_vb;
	struct v4l2_buffer buf;
	int test_result;

	/* TC : file io in progress */
	q->fileio = kunit_kzalloc(test, sizeof(struct pablo_vb2_fileio_data), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, q->fileio);

	test_result = pkt_ops->vb2_qbuf(q, &buf);
	KUNIT_EXPECT_EQ(test, test_result, -EBUSY);

	/* TC : buf type is invalid */
	kunit_kfree(test, q->fileio);
	q->fileio = NULL;
	q->type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	test_result = pkt_ops->vb2_qbuf(q, &buf);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	/* TC : buffer index out of range */
	buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	buf.index = 2;
	PKV_VB2_SET_NUM_BUF(1, q);
	test_result = pkt_ops->vb2_qbuf(q, &buf);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	/* TC : Check vb NULL */
	tmp_vb = q->bufs[buf.index];
	q->bufs[buf.index] = NULL;
	buf.length = VPS_MAX_PLANES;
	test_result = pkt_ops->vb2_qbuf(q, &buf);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	q->bufs[buf.index] = tmp_vb;

	/* TC : invalid memory type */
	buf.index = 0;
	PKV_VB2_SET_NUM_BUF(1, q);
	buf.memory = VB2_MEMORY_DMABUF;
	q->memory = VB2_MEMORY_UNKNOWN;
	test_result = pkt_ops->vb2_qbuf(q, &buf);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	/* TC : planes array not provided */
	q->memory = VB2_MEMORY_DMABUF;
	buf.m.planes = NULL;
	test_result = pkt_ops->vb2_qbuf(q, &buf);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	/* TC : incorrect planes array length */
	buf.m.planes = kunit_kzalloc(test, sizeof(struct v4l2_plane), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, buf.m.planes);
	buf.length = VB2_MAX_PLANES + 1;
	test_result = pkt_ops->vb2_qbuf(q, &buf);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	/* TC : buffer is not in dequeued state */
	buf.length = VPS_MAX_PLANES;
	buf.flags = V4L2_BUF_FLAG_REQUEST_FD;
	q->bufs[buf.index]->state = VB2_BUF_STATE_IN_REQUEST;
	test_result = pkt_ops->vb2_qbuf(q, &buf);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	/* TC : Check normal process */
	buf.length = VPS_MAX_PLANES;
	buf.flags = V4L2_BUF_FLAG_REQUEST_FD;
	q->bufs[buf.index]->state = VB2_BUF_STATE_DEQUEUED;
	q->bufs[buf.index]->planes[0].min_length = PLANES_LENGTH + 1;
	test_result = pkt_ops->vb2_qbuf(q, &buf);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	/* TC : Check normal process */
	buf.length = VPS_MAX_PLANES;
	buf.flags = V4L2_BUF_FLAG_REQUEST_FD;
	q->bufs[buf.index]->state = VB2_BUF_STATE_DEQUEUED;
	q->bufs[buf.index]->planes[0].min_length = PLANES_LENGTH;
	test_result = pkt_ops->vb2_qbuf(q, &buf);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_core_buffer_done_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vb2_queue *vbq = ctx->vbq;

	vbq->bufs[0] = NULL;

	vps_buffer_done(ctx, 0, VB2_BUF_STATE_DONE);

	vps_buffer_done(ctx, 0, VPS_BUF_FLAG_JOB_TIMEOUT);
}

static void pablo_vps_core_v4l2_qbuf_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct v4l2_buffer buf;
	int test_result;

	test_result = pkt_ops->v4l2_qbuf(file, file_to_v4l2_fh(file), &buf);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);
}

static void pablo_vps_core_v4l2_dqbuf_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct v4l2_buffer buf;
	int test_result;

	test_result = pkt_ops->v4l2_dqbuf(file, file_to_v4l2_fh(file), &buf);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);
}

static void pablo_vps_core_power_clk_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct device *dev = vps->dev;
	int test_result;

	test_result = pkt_ops->clk_enable(vps);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	pkt_ops->clk_disable(vps);

	test_result = pkt_ops->power(vps, true);
	KUNIT_EXPECT_EQ(test, test_result, -EACCES);

	atomic_set(&dev->power.usage_count, 0);

	test_result = pkt_ops->power(vps, false);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);
}

static void pablo_vps_core_v4l2_stream_on_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	int test_result;

	test_result = pkt_ops->v4l2_streamon(file, file_to_v4l2_fh(file),
					     V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	/* TC : successful TC */
	test_result = pkt_ops->v4l2_streamon(file, file_to_v4l2_fh(file),
					     V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_core_v4l2_stream_off_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	int test_result;

	test_result = pkt_ops->v4l2_streamoff(file, file_to_v4l2_fh(file),
					      V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	test_result = pkt_ops->v4l2_streamoff(file, file_to_v4l2_fh(file),
					      V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_v4l2_s_ext_ctrls_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct is_priv_buf *payload = &pkt_ctx.payload;
	struct v4l2_ext_control *ext_ctrl;
	struct v4l2_ext_controls *ctrls;
	struct vps_load_params load_params = { 0 };
	struct vps_purge_params purge_params = { 0 };
	struct dev_buffer *dbuf;
	int test_result;

	ctrls = kunit_kzalloc(test, sizeof(struct v4l2_ext_controls), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, ctrls);
	ctrls->count = 1;

	ext_ctrl = kunit_kzalloc(test, sizeof(struct v4l2_ext_control), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, ext_ctrl);

	load_params.graph_id = GRAPH_ID;
	dbuf = &load_params.npe_load_buf;

	dbuf->buffer.size = TEST_BUF_SIZE;
	dbuf->buffer.fd = DMA_FD;

	dbuf = &load_params.casip_load_buf;
	dbuf->buffer.size = TEST_BUF_SIZE;
	dbuf->buffer.fd = DMA_FD;

	dbuf = &load_params.profile_buf;
	dbuf->buffer.size = TEST_BUF_SIZE;
	dbuf->buffer.fd = DMA_FD;

	payload->ops = &pkt_buf_ops;

	ext_ctrl->ptr = &load_params;
	ctrls->controls = ext_ctrl;

	/* TC : case V4L2_CID_CAMERAPP_VPS_LOAD_CONTROL. normal*/
	ctrls->controls->id = V4L2_CID_CAMERAPP_VPS_LOAD_CONTROL;
	test_result = pkt_ops->v4l2_s_ext_ctrls(file, file_to_v4l2_fh(file), ctrls);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	/* TC : case V4L2_CID_CAMERAPP_VPS_UNLOAD_CONTROL normal */
	ctrls->controls->id = V4L2_CID_CAMERAPP_VPS_UNLOAD_CONTROL;
	test_result = pkt_ops->v4l2_s_ext_ctrls(file, file_to_v4l2_fh(file), ctrls);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	/* TC : case V4L2_CID_CAMERAPP_VPS_UNLOAD_CONTROL failed to find graph */
	load_params.graph_id = 0;
	ctrls->controls->id = V4L2_CID_CAMERAPP_VPS_UNLOAD_CONTROL;
	test_result = pkt_ops->v4l2_s_ext_ctrls(file, file_to_v4l2_fh(file), ctrls);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	/* TC : case default : vps_v4l2_s_ext_ctrls is fail */
	ctrls->controls->id = 0;
	test_result = pkt_ops->v4l2_s_ext_ctrls(file, file_to_v4l2_fh(file), ctrls);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	purge_params.id_size = 1;
	purge_params.ids[0] = GRAPH_ID;

	ext_ctrl->ptr = &purge_params;
	ctrls->controls = ext_ctrl;

	/* TC : case V4L2_CID_CAMERAPP_VPS_PURGE_CONTROL */
	ctrls->controls->id = V4L2_CID_CAMERAPP_VPS_PURGE_CONTROL;
	test_result = pkt_ops->v4l2_s_ext_ctrls(file, file_to_v4l2_fh(file), ctrls);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	kunit_kfree(test, ctrls->controls);
	kunit_kfree(test, ctrls);
}

static void pablo_vps_core_ctx_stop_req_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	int test_result;

	test_result = pkt_ops->ctx_stop_req(ctx);
	KUNIT_EXPECT_GT(test, test_result, 0);
}

static void pablo_vps_core_vb2_queue_setup_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vps_dev *vps = ctx->vps_dev;
	struct vb2_queue *q = ctx->vbq;
	struct vps_graph_cfg *graph_cfg = get_graph_cfg(ctx);
	unsigned int num_buffers;
	unsigned int num_planes = NUM_PLANES;
	unsigned int sizes[NUM_PLANES];
	struct device *alloc_devs[NUM_PLANES];
	int i;
	int test_result;

	for (i = 0; i < num_planes; i++)
		alloc_devs[i] = vps->dev;
	q->drv_priv = ctx;

	/* TC : check normal process */
	q->type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
	test_result = pkt_ops->vb2_queue_setup(q, &num_buffers, &num_planes, sizes, alloc_devs);
	KUNIT_EXPECT_EQ(test, num_planes, graph_cfg->num_planes);
	KUNIT_EXPECT_EQ(test, sizes[0], graph_cfg->bytesused[0]);
	KUNIT_EXPECT_EQ(test, (u64)alloc_devs[0], (u64)ctx->vps_dev->dev);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_core_vb2_buf_prepare_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vb2_queue *vbq = ctx->vbq;
	struct vps_vb2_buf *vbuf;
	struct vb2_v4l2_buffer *vb2_v4l2_buf;
	struct vb2_buffer *vb;
	struct is_priv_buf *payload = &pkt_ctx.payload;
	struct vps_execute_params *execute_params;
	struct dma_buf *dbuf;
	struct dev_buffer *exec_buf;
	struct vps_param *vps_param;
	struct vps_dma_buf *vps_dbuf;
	ulong temp_kva = pkt_dbuf.kva;
	int i, test_result;

	execute_params = kunit_kzalloc(test, sizeof(struct vps_execute_params), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, execute_params);

	vps_param = kunit_kzalloc(test, sizeof(struct vps_param) * NUM_EXEC_DEV_BUFFER, GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, vps_param);

	dbuf = kunit_kzalloc(test, sizeof(struct dma_buf), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, dbuf);

	vb = vbq->bufs[BUF_INDEX];
	vb2_v4l2_buf = to_vb2_v4l2_buffer(vb);
	vbuf = vb_to_vps_vb2_buf(vb2_v4l2_buf);

	vb->planes[VPS_META_PLANE].m.fd = DMA_FD;

	payload->ops = &pkt_buf_ops;
	ctx->pb_payload[BUF_INDEX].pb = payload;
	ctx->pb_payload[BUF_INDEX].kva = (ulong)vps_param;

	exec_buf = &execute_params->buffers[BUF_INDEX];
	exec_buf->buffer.size = TEST_BUF_SIZE;
	exec_buf->buffer.fd = DMA_FD;

	execute_params->dev_buf_size = NUM_PARAMS;
	execute_params->graph_id = GRAPH_ID;

	pkt_dbuf.kva = (ulong)execute_params;

	/* normal buf_prepare with DMA_FROM_DEVICE */
	exec_buf->buffer_type = DEV_BUFFER_TYPE_OUTPUT;
	test_result = pkt_ops->vb2_buf_prepare(vb);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	kvfree(vbuf->vps_dbuf_exec_param);
	vbuf->vps_dbuf_exec_param = NULL;
	kvfree(vbuf->vps_dbuf_exec);
	vbuf->vps_dbuf_exec = NULL;

	/* normal buf_prepare with DMA_BIDIRECTIONAL */
	exec_buf->buffer_type = DEV_BUFFER_TYPE_INTERNAL;
	test_result = pkt_ops->vb2_buf_prepare(vb);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	kvfree(vbuf->vps_dbuf_exec_param);
	vbuf->vps_dbuf_exec_param = NULL;
	kvfree(vbuf->vps_dbuf_exec);
	vbuf->vps_dbuf_exec = NULL;

	/* normal buf_prepare with DMA_TO_DEVICE */
	exec_buf->buffer_type = DEV_BUFFER_TYPE_INPUT;
	test_result = pkt_ops->vb2_buf_prepare(vb);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	for (i = 0; i < vbuf->num_exec_params; i++) {
		vps_dbuf = &vbuf->vps_dbuf_exec[i];
		vps_dbuf->dmabuf = NULL;
	}

	/* check dma_buf_get error */
	pkt_vps_dma_ops.get = pkt_dma_buf_get_null;
	test_result = pkt_ops->vb2_buf_prepare(vb);
	KUNIT_EXPECT_EQ(test, test_result, 0);
	pkt_vps_dma_ops.get = pkt_dma_buf_get;

	/* check dma_buf_attach error */
	pkt_vps_dma_ops.attach = pkt_dma_buf_attach_err;
	test_result = pkt_ops->vb2_buf_prepare(vb);
	KUNIT_EXPECT_EQ(test, test_result, -ENOMEM);
	pkt_vps_dma_ops.attach = pkt_dma_buf_attach;

	/* check dma_buf_map_attachment error */
	pkt_vps_dma_ops.map_attachment = pkt_dma_buf_map_attachment_err;
	test_result = pkt_ops->vb2_buf_prepare(vb);
	KUNIT_EXPECT_EQ(test, test_result, -ENOMEM);
	pkt_vps_dma_ops.map_attachment = pkt_dma_buf_map_attachment;

	/* check dma_buf_get_dva error */
	pkt_vps_dma_ops.get_dva = pkt_get_dva_null;
	test_result = pkt_ops->vb2_buf_prepare(vb);
	KUNIT_EXPECT_EQ(test, test_result, -ENOMEM);
	pkt_vps_dma_ops.get_dva = pkt_get_dva;

	kunit_kfree(test, execute_params);
	kunit_kfree(test, vps_param);
	kunit_kfree(test, dbuf);

	pkt_dbuf.kva = temp_kva;
}

static void pablo_vps_core_vb2_buf_finish_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vb2_queue *vbq = ctx->vbq;
	struct vps_vb2_buf *vbuf;
	struct vb2_v4l2_buffer *vb2_v4l2_buf;
	struct vb2_buffer *vb;

	vb = vbq->bufs[BUF_INDEX];
	vb2_v4l2_buf = to_vb2_v4l2_buffer(vb);
	vbuf = vb_to_vps_vb2_buf(vb2_v4l2_buf);

	vbuf->num_exec_params = NUM_PARAMS;
	vbuf->vps_dbuf_exec_param = kunit_kzalloc(test, sizeof(struct vps_dma_buf), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, vbuf->vps_dbuf_exec_param);
	vbuf->vps_dbuf_exec =
		kunit_kzalloc(test, sizeof(struct vps_dma_buf) * NUM_EXEC_DEV_BUFFER, GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, vbuf->vps_dbuf_exec);
	clear_bit(VPS_CTX_CLOSE, &ctx->flags);

	vb->state = VB2_BUF_STATE_DONE;
	pkt_ops->vb2_buf_finish(vb);

	vb->state = VB2_BUF_STATE_ERROR;
	pkt_ops->vb2_buf_finish(vb);

	kunit_kfree(test, vbuf->vps_dbuf_exec);
	kunit_kfree(test, vbuf->vps_dbuf_exec_param);
}

static void tmp_callback_fn(u32 freq)
{
	pr_info("freq : %u\n", freq);
}

static void pablo_vps_core_vb2_buf_queue_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vb2_queue *vbq = ctx->vbq;
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_jobmgr *jobmgr = &vps->jobmgr;
	struct vps_job *job, *tmp;
	struct is_priv_buf *payload = &pkt_ctx.payload;
	struct vps_vb2_buf *vbuf;
	struct vb2_v4l2_buffer *vb2_v4l2_buf;
	struct vb2_buffer *vb;
	struct vps_execute_params *execute_params;
	struct dev_buffer *dbuf;
	struct vps_param *vps_param;
	struct vps_graph *graph;
	struct vps_dvfs_ctrl *dvfs_ctrl = &vps->dvfs_ctrl;
	struct vps_dma_buf *vps_dbuf;
	struct device_node *of_node;
	int test_result;

	execute_params = kunit_kzalloc(test, sizeof(struct vps_execute_params), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, execute_params);

	vps_dbuf = kunit_kzalloc(test, sizeof(struct vps_dma_buf), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, vps_dbuf);

	vps_param = kunit_kzalloc(test, sizeof(struct vps_param) * NUM_EXEC_DEV_BUFFER, GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, vps_param);

	vb = vbq->bufs[BUF_INDEX];
	vb2_v4l2_buf = to_vb2_v4l2_buffer(vb);
	vbuf = vb_to_vps_vb2_buf(vb2_v4l2_buf);
	vbuf->vps_dbuf_exec_param = vps_dbuf;

	execute_params->dev_buf_size = NUM_PARAMS;
	execute_params->graph_id = 1;
	vbuf->vps_dbuf_exec_param->kva = (ulong)execute_params;

	dbuf = &execute_params->buffers[BUF_INDEX];
	dbuf->buffer.size = TEST_BUF_SIZE;
	dbuf->buffer.fd = 0;

	payload->ops = &pkt_buf_ops;
	ctx->pb_payload[BUF_INDEX].pb = payload;
	ctx->pb_payload[BUF_INDEX].kva = (ulong)vps_param;

	graph = vps_graph_add(&ctx->graphmgr, execute_params->graph_id, 0, &test_result);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, graph);

	of_node = kunit_kzalloc(test, sizeof(*of_node), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, of_node);

	test_result = vps_dvfs_init(dvfs_ctrl, of_node, tmp_callback_fn);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	test_result = vps_dvfs_start(dvfs_ctrl);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	pkt_ops->vb2_buf_queue(vb);
	KUNIT_EXPECT_EQ(test, vps_job_count(&vps->jobmgr, JOB_STATE_QUEUED), 1);

	list_for_each_entry_safe(job, tmp, &jobmgr->queues[JOB_STATE_QUEUED], list)
		cancel_delayed_work_sync(&job->dwork);

	vps_dvfs_stop(dvfs_ctrl);

	vps_graph_del(&ctx->graphmgr, execute_params->graph_id);

	kunit_kfree(test, of_node);
	kunit_kfree(test, execute_params);
	kunit_kfree(test, vps_dbuf);
	kunit_kfree(test, vps_param);
}

static void pablo_vps_core_vb2_lock_unlock_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vps_dev *vps = ctx->vps_dev;
	struct vb2_queue *q = ctx->vbq;

	mutex_init(&vps->lock);

	q->drv_priv = ctx;

	pkt_ops->vb2_lock(q);
	pkt_ops->vb2_unlock(q);
}

static void pablo_vps_core_vb2_streaming_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vb2_queue *q = ctx->vbq;
	int test_result;

	q->drv_priv = ctx;

	clear_bit(VPS_CTX_STREAMING, &ctx->flags);
	test_result = pkt_ops->vb2_start_streaming(q, 0);
	KUNIT_EXPECT_EQ(test, test_bit(VPS_CTX_STREAMING, &ctx->flags), 1);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	pkt_ops->vb2_stop_streaming(q);
	KUNIT_EXPECT_EQ(test, test_bit(VPS_CTX_STREAMING, &ctx->flags), 0);
}

static void pablo_vps_core_poewr_down_cmd_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	int test_result;

	vps->version = 0x1000000;
	test_result = pkt_ops->power_down_cmd();
	KUNIT_EXPECT_EQ(test, test_result, 0);

	vps->version = 0x2000000;
	test_result = pkt_ops->power_down_cmd();
	KUNIT_EXPECT_EQ(test, test_result, 0);

	pkt_vps_interface_ops.send_cmd = vps_interface_send_cmd_nok;

	test_result = pkt_ops->power_down_cmd();
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	pkt_vps_interface_ops.send_cmd = vps_interface_send_cmd;
}

static void pablo_vps_core_dma_buf_unmap_all_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));

	pkt_ops->dma_buf_unmap_all(ctx);
}

static void pablo_vps_core_dma_buf_set_params_kunit_test(struct kunit *test)
{
	struct vps_param vps_param;
	struct dev_buffer dbuf = { 0 };

	pkt_ops->set_params(&vps_param, dbuf.index, dbuf.buffer_type, dbuf.buffer.size, TEST_DVA);
	KUNIT_EXPECT_EQ(test, vps_param.param.mem.type.iova, TEST_DVA);
}

static void pablo_vps_core_print_param_kunit_test(struct kunit *test)
{
	struct vps_param param[1] = {
		{
			.param.mem = {
				.size = 0x1000,
				.type.iova = 0x12340000,
			},
			.param_type = 1,
			.param_index = 0,
		}
	};

	pkt_ops->print_param(&param[0], 1);
}

static void pablo_vps_core_map_npe_body_kunit_test(struct kunit *test)
{
	struct file *file = &pkt_ctx.file;
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vps_dma_buf *vps_dbuf_load;
	struct vps_npe_body body = { 0 };
	int test_result;

	vps_dbuf_load =
		kunit_kzalloc(test, sizeof(struct vps_dma_buf) * VPS_LOAD_BUF_MAX, GFP_KERNEL);

	body.const_buf.type.iova = DMA_FD;
	body.instr.type.iova = DMA_FD + 1;

	/* normal case */
	test_result = pkt_ops->map_npe_body(ctx, vps_dbuf_load, &body);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	/* const_buf error case */
	body.const_buf.type.iova = 0;
	test_result = pkt_ops->map_npe_body(ctx, vps_dbuf_load, &body);
	KUNIT_EXPECT_EQ(test, test_result, -EINVAL);

	/* instr error case */
	body.const_buf.type.iova = DMA_FD;
	body.instr.type.iova = 0;
	test_result = pkt_ops->map_npe_body(ctx, vps_dbuf_load, &body);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	kunit_kfree(test, vps_dbuf_load);
}

static void pablo_vps_core_sysmmu_fault_handler_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_ctx *ctx = pkt_ops->get_global_ctx();
	struct vb2_queue *vbq = ctx->vbq;
	struct vb2_buffer *vb;
	struct vb2_v4l2_buffer *vb2_v4l2_buf;
	struct vps_vb2_buf *vbuf;
	struct iommu_domain *domain;
	struct vps_graph *graph;
	struct vps_dma_buf *vps_dbuf_load, *vps_dbuf_exec;
	struct dma_buf *dmabuf_load, *dmabuf_exec;
	int test_result;
	struct vps_param execute_param[NUM_EXEC_DEV_BUFFER] = {
		[0] = {
			.param.mem = {
				.size = 0x1000,
				.type.iova = 0x12340000,
			},
			.param_type = DEV_BUFFER_TYPE_OUTPUT,
			.param_index = 0,
		}
	};

	struct vps_param load_param[LOAD_BUFFER_NUM] = {
		[0] = {
			.param.mem = {
				.size = 0x2000,
				.type.iova = 0x43210000,
			},
			.param_type = DEV_BUFFER_TYPE_NPE_MODEL_INFO,
			.param_index = 0,
		}
	};

	domain = kunit_kzalloc(test, sizeof(struct iommu_domain), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, domain);

	dmabuf_load = kunit_kzalloc(test, sizeof(struct dma_buf), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, dmabuf_load);

	dmabuf_exec = kunit_kzalloc(test, sizeof(struct dma_buf), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, dmabuf_exec);

	vb = vbq->bufs[BUF_INDEX];
	vb2_v4l2_buf = to_vb2_v4l2_buffer(vb);
	vbuf = vb_to_vps_vb2_buf(vb2_v4l2_buf);

	vbuf->vps_dbuf_exec =
		kunit_kzalloc(test, sizeof(struct vps_dma_buf) * NUM_EXEC_DEV_BUFFER, GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, vbuf->vps_dbuf_exec);

	ctx->buf_count = BUF_COUNT;

	ctx->pb_payload[0].kva = (ulong)&execute_param;

	graph = vps_graph_add(&ctx->graphmgr, GRAPH_ID, 0, &test_result);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	graph->pb_payload.kva = (ulong)&load_param;
	graph->n_loaded_param = BUF_COUNT;
	vps_dbuf_load = &graph->vps_dbuf_load[BUF_INDEX];
	dmabuf_load->size = 0x2000;
	vps_dbuf_load->dmabuf = dmabuf_load;
	vps_dbuf_load->dva = 0x43210000;

	vps_dbuf_exec = &vbuf->vps_dbuf_exec[BUF_INDEX];
	dmabuf_load->size = 0x2000;
	vps_dbuf_exec->dmabuf = dmabuf_exec;
	vps_dbuf_exec->dva = 0x43210000;

	test_result = pkt_ops->sysmmu_fault_handler(domain, vps->dev, 0, 0, NULL);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	vps_graph_del(&ctx->graphmgr, GRAPH_ID);

	kunit_kfree(test, vbuf->vps_dbuf_exec);
	kunit_kfree(test, dmabuf_exec);
	kunit_kfree(test, dmabuf_load);
	kunit_kfree(test, domain);
}

static void pablo_vps_core_shutdown_suspend_resume_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct device *dev = vps->dev;
	int test_result;

	test_result = pkt_ops->runtime_suspend(dev);
	KUNIT_EXPECT_EQ(test, test_result, 0);

	test_result = pkt_ops->runtime_resume(dev);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_core_runtime_suspend_resume_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct platform_device *pdev = &pkt_ctx.pdev;

	pkt_ops->shutdown(pdev);
	KUNIT_EXPECT_EQ(test, (int)test_bit(VPS_DEV_SUSPEND, &vps->state), 1);

	pkt_ops->suspend(vps->dev);
	KUNIT_EXPECT_EQ(test, (int)test_bit(VPS_DEV_SUSPEND, &vps->state), 1);

	pkt_ops->resume(vps->dev);
	KUNIT_EXPECT_EQ(test, (int)test_bit(VPS_DEV_SUSPEND, &vps->state), 0);
}

static void pablo_vps_core_cancel_job_work_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct file *file = &pkt_ctx.file;
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vps_jobmgr *jobmgr = &vps->jobmgr;
	struct vps_job *job = NULL;
	struct vps_graph *graph = NULL;
	int test_result;

	graph = vps_graph_add(&ctx->graphmgr, GRAPH_ID, 0, &test_result);
	KUNIT_ASSERT_NOT_NULL(test, graph);
	graph->private_data = ctx;

	job = vps_job_get(jobmgr, JOB_STATE_FREE);
	KUNIT_ASSERT_NOT_NULL(test, job);
	job->graph = graph;

	pkt_ops->cancel_job_work(&job->dwork.work);
	KUNIT_EXPECT_TRUE(test, job->is_expired);

	vps_graph_del(&ctx->graphmgr, GRAPH_ID);
}

static void pablo_vps_core_clk_get_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	int test_result;

	test_result = pkt_ops->clk_get(vps);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_core_platform_get_irq_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct platform_device *pdev = &pkt_ctx.pdev;
	int test_result;

	test_result = pkt_ops->platform_get_irq(pdev, vps);
	KUNIT_EXPECT_EQ(test, test_result, 0);
}

static void pablo_vps_core_watchdog_kunit_test(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;

	pkt_ops->watchdog(&vps->timer);

	set_bit(VPS_DEV_RUN, &vps->state);
	pkt_ops->watchdog(&vps->timer);
}

static void pablo_vps_core_dummy_func(struct work_struct *work)
{
}

static int pablo_vps_core_kunit_test_init(struct kunit *test)
{
	struct platform_device *pdev = &pkt_ctx.pdev;
	struct device *dev = &pdev->dev;
	struct vps_dev *vps = &pkt_ctx.vps;
	struct vps_mem *vps_mem = &pkt_ctx.vps_mem;
	struct file *file = &pkt_ctx.file;
	struct vps_ctx *ctx;
	struct vps_interface *interface;
	struct v4l2_format v_fmt;
	struct v4l2_requestbuffers reqbufs;
	int ret;

	vps_debug_set_level(VPS_LOG_DBG);

	memset(&pkt_ctx, 0, sizeof(pkt_ctx));

	pkt_ops = pablo_kunit_get_vps();
	pkt_dbuf.kva = (ulong)&pkt_dbuf.test_buf;

	dev = kunit_device_register(test, "vps_core_test_device");
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, dev);

	vps->dev = dev;

	dev_set_drvdata(dev, vps);
	platform_set_drvdata(pdev, vps);

	interface = kunit_kzalloc(test, sizeof(struct vps_interface), GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, interface);

	vps->interface = interface;

	for (int i = 0; i < MBOX_MAX; i++) {
		vps->regs_base[i] = kunit_kmalloc(test, TEST_IOBUF_SIZE, GFP_KERNEL);
		KUNIT_ASSERT_NOT_ERR_OR_NULL(test, vps->regs_base[i]);
	}

	vps->regs_rsc = &pkt_ctx.rsc;

	ret = pkt_ops->pmio_init(vps);
	KUNIT_EXPECT_EQ(test, ret, 0);

	pkt_mem_ops_ion.alloc = pkt_ion_alloc;
	vps_mem->mem.is_mem_ops = &pkt_mem_ops_ion;
	vps_mem->dma_ops = &pkt_vps_dma_ops;

	vps->sys_ops = &pkt_vps_sys_ops;
	vps->interface_ops = &pkt_vps_interface_ops;
	vps->vps_mem = vps_mem;

	vps_job_init(&vps->jobmgr, pablo_vps_core_dummy_func);

	ret = pkt_ops->register_device(vps);
	KUNIT_EXPECT_EQ(test, ret, 0);

	ctx = pkt_ops->ctx_open(file, vps);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, ctx);

	ctx->pb_payload = kunit_kzalloc(test, sizeof(struct pb_set) * BUF_COUNT, GFP_KERNEL);
	KUNIT_ASSERT_NOT_ERR_OR_NULL(test, ctx->pb_payload);

	pkt_ops->set_global_ctx(ctx);

	v_fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	v_fmt.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_GREY;
	v_fmt.fmt.pix_mp.num_planes = 1;
	v_fmt.fmt.pix_mp.width = 1080;
	v_fmt.fmt.pix_mp.height = 1;
	ret = pkt_ops->v4l2_s_fmt_mplane(file, file_to_v4l2_fh(file), &v_fmt);
	KUNIT_EXPECT_EQ(test, ret, 0);

	reqbufs.count = BUF_COUNT;
	reqbufs.memory = VB2_MEMORY_DMABUF;
	reqbufs.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;

	ret = pkt_ops->v4l2_reqbufs(file, file_to_v4l2_fh(file), &reqbufs);
	KUNIT_EXPECT_EQ(test, ret, 0);

	return 0;
}

static void pablo_vps_core_kunit_test_exit(struct kunit *test)
{
	struct vps_dev *vps = &pkt_ctx.vps;
	struct file *file = &pkt_ctx.file;
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));

	destroy_workqueue(vps->jobmgr.wq);

	if (ctx) {
		kunit_kfree(test, ctx->pb_payload);
		pkt_ops->ctx_close(file, ctx);
	}

	pkt_ops->unregister_device(vps);

	kunit_kfree(test, vps->interface);

	for (int i = 0; i < MBOX_MAX; i++)
		kunit_kfree(test, vps->regs_base[i]);

	kunit_device_unregister(test, vps->dev);
}

static struct kunit_case pablo_vps_core_kunit_test_cases[] = {
	KUNIT_CASE(pablo_vps_core_v4l2_querycap_kunit_test),
	KUNIT_CASE(pablo_vps_core_v4l2_g_fmt_mplane_kunit_test),
	KUNIT_CASE(pablo_vps_core_v4l2_try_fmt_mplane_kunit_test),
	KUNIT_CASE(pablo_vps_core_v4l2_s_fmt_mplane_kunit_test),
	KUNIT_CASE(pablo_vps_core_v4l2_reqbufs_kunit_test),
	KUNIT_CASE(pablo_vps_core_v4l2_querybuf_kunit_test),
	KUNIT_CASE(pablo_vps_core_vb2_qbuf_kunit_test),
	KUNIT_CASE(pablo_vps_core_buffer_done_kunit_test),
	KUNIT_CASE(pablo_vps_core_v4l2_qbuf_kunit_test),
	KUNIT_CASE(pablo_vps_core_v4l2_dqbuf_kunit_test),
	KUNIT_CASE(pablo_vps_core_v4l2_stream_on_kunit_test),
	KUNIT_CASE(pablo_vps_core_v4l2_stream_off_kunit_test),
	KUNIT_CASE(pablo_vps_v4l2_s_ext_ctrls_kunit_test),
	KUNIT_CASE(pablo_vps_core_vb2_queue_setup_kunit_test),
	KUNIT_CASE(pablo_vps_core_vb2_buf_prepare_kunit_test),
	KUNIT_CASE(pablo_vps_core_vb2_buf_finish_kunit_test),
	KUNIT_CASE(pablo_vps_core_vb2_buf_queue_kunit_test),
	KUNIT_CASE(pablo_vps_core_vb2_lock_unlock_kunit_test),
	KUNIT_CASE(pablo_vps_core_vb2_streaming_kunit_test),
	KUNIT_CASE(pablo_vps_core_poewr_down_cmd_kunit_test),
	KUNIT_CASE(pablo_vps_core_set_debug_kunit_test),
	KUNIT_CASE(pablo_vps_core_find_format_kunit_test),
	KUNIT_CASE(pablo_vps_core_ctx_stop_req_kunit_test),
	KUNIT_CASE(pablo_vps_core_power_clk_kunit_test),
	KUNIT_CASE(pablo_vps_core_dma_buf_unmap_all_kunit_test),
	KUNIT_CASE(pablo_vps_core_dma_buf_set_params_kunit_test),
	KUNIT_CASE(pablo_vps_core_print_param_kunit_test),
	KUNIT_CASE(pablo_vps_core_map_npe_body_kunit_test),
	KUNIT_CASE(pablo_vps_core_sysmmu_fault_handler_kunit_test),
	KUNIT_CASE(pablo_vps_core_shutdown_suspend_resume_kunit_test),
	KUNIT_CASE(pablo_vps_core_runtime_suspend_resume_kunit_test),
	KUNIT_CASE(pablo_vps_core_cancel_job_work_kunit_test),
	KUNIT_CASE(pablo_vps_core_clk_get_kunit_test),
	KUNIT_CASE(pablo_vps_core_platform_get_irq_kunit_test),
	KUNIT_CASE(pablo_vps_core_watchdog_kunit_test),
	{},
};

struct kunit_suite pablo_vps_core_kunit_test_suite = {
	.name = "pablo-vps-core-kunit-test",
	.init = pablo_vps_core_kunit_test_init,
	.exit = pablo_vps_core_kunit_test_exit,
	.test_cases = pablo_vps_core_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_vps_core_kunit_test_suite);

MODULE_LICENSE("GPL");

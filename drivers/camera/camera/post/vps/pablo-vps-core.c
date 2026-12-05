// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung EXYNOS CAMERA PostProcessing vps driver
 *
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/of_irq.h>
#include <linux/clk.h>
#include <linux/pm_runtime.h>
#include <linux/vmalloc.h>

#include "pablo-kernel-variant.h"
#include "is-video.h"
#include "pmio.h"

#include "pablo-vps.h"
#include "pablo-mailbox-ipc.h"
#include "pablo-vps-interface.h"
#include "pablo-vps-graph.h"
#include "pablo-hw-api-common.h"
#include "pablo-vps-debug.h"
#include "pablo-vps-mem.h"
#include "pablo-vps-profile.h"
#include "pablo-vps-stm.h"

static int vps_suspend(struct device *dev);
static int vps_resume(struct device *dev);
static void vps_clear_jobs_by_gid(struct vps_ctx *ctx, u32 graph_id, int state);

static struct vps_ctx *global_ctx;

static void vps_set_global_ctx(struct vps_ctx *ctx)
{
	global_ctx = ctx;
}

static struct vps_ctx *vps_get_global_ctx(void)
{
	return global_ctx;
}

/* Find the matches format */
static const struct vps_graph_fmt *vps_find_format(u32 pixfmt)
{
	const struct vps_graph_fmt *iter;
	unsigned long i;

	for (i = 0; i < ARRAY_SIZE(graph_fmt); ++i) {
		iter = &graph_fmt[i];
		if (iter->pixelformat == pixfmt)
			return &graph_fmt[i];
	}

	return NULL;
}

static int vps_v4l2_querycap(struct file *file, void *fh, struct v4l2_capability *cap)
{
	vps_dbg("\n");

	strscpy(cap->driver, VPS_MODULE_NAME, sizeof(VPS_MODULE_NAME));
	strscpy(cap->card, VPS_MODULE_NAME, sizeof(VPS_MODULE_NAME));

	cap->capabilities =
		V4L2_CAP_STREAMING | V4L2_CAP_VIDEO_CAPTURE_MPLANE | V4L2_CAP_VIDEO_OUTPUT_MPLANE;
	cap->capabilities |= V4L2_CAP_DEVICE_CAPS;

	return 0;
}

static int vps_v4l2_g_fmt_mplane(struct file *file, void *fh, struct v4l2_format *f)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vps_graph_cfg *graph_cfg;
	const struct vps_graph_fmt *graph_fmt;
	struct v4l2_pix_format_mplane *pixm = &f->fmt.pix_mp;
	int i;

	graph_cfg = get_graph_cfg(ctx);
	graph_fmt = graph_cfg->graph_fmt;

	pixm->width = graph_cfg->width;
	pixm->height = graph_cfg->height;
	pixm->pixelformat = graph_cfg->pixelformat;
	pixm->field = V4L2_FIELD_NONE;
	pixm->num_planes = graph_fmt->num_planes;
	pixm->colorspace = 0;

	for (i = 0; i < pixm->num_planes; ++i) {
		pixm->plane_fmt[i].bytesperline = (pixm->width * graph_fmt->bitperpixel[i]) >> 3;
		pixm->plane_fmt[i].sizeimage = pixm->plane_fmt[i].bytesperline * pixm->height;

		vps_dbg("[%d] plane: bytesperline %d, sizeimage %d\n", i,
			pixm->plane_fmt[i].bytesperline, pixm->plane_fmt[i].sizeimage);
	}

	return 0;
}

static int vps_v4l2_try_fmt_mplane(struct file *file, void *fh, struct v4l2_format *f)
{
	const struct vps_graph_fmt *graph_fmt;
	struct v4l2_pix_format_mplane *pixm = &f->fmt.pix_mp;
	int i;

	if (!V4L2_TYPE_IS_MULTIPLANAR(f->type)) {
		vps_err("not supported v4l2 type\n");
		return -EINVAL;
	}

	graph_fmt = vps_find_format(f->fmt.pix_mp.pixelformat);
	if (!graph_fmt) {
		vps_err("not supported format type, pixelformat(%c%c%c%c)\n",
			(char)((f->fmt.pix_mp.pixelformat >> 0) & 0xFF),
			(char)((f->fmt.pix_mp.pixelformat >> 8) & 0xFF),
			(char)((f->fmt.pix_mp.pixelformat >> 16) & 0xFF),
			(char)((f->fmt.pix_mp.pixelformat >> 24) & 0xFF));
		return -EINVAL;
	}

	vps_dbg("num_planes:%d", graph_fmt->num_planes);
	for (i = 0; i < graph_fmt->num_planes; ++i) {
		/* The pixm->plane_fmt[i].sizeimage for the plane which
		 * contains the src blend data has to be calculated as per the
		 * size of the actual width and actual height of the src blend
		 * buffer
		 */
		pixm->plane_fmt[i].bytesperline = (pixm->width * graph_fmt->bitperpixel[i]) >> 3;
		pixm->plane_fmt[i].sizeimage = pixm->plane_fmt[i].bytesperline * pixm->height;

		vps_dbg("type:(%d) %s [%d] plane: bytesperline %d, sizeimage %d\n", f->type,
			(V4L2_TYPE_IS_OUTPUT(f->type) ? "input" : "output"), i,
			pixm->plane_fmt[i].bytesperline, pixm->plane_fmt[i].sizeimage);
	}

	return 0;
}

static int vps_v4l2_s_fmt_mplane(struct file *file, void *fh, struct v4l2_format *f)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vb2_queue *vbq = ctx->vbq;
	struct vps_graph_cfg *graph_cfg = get_graph_cfg(ctx);
	struct v4l2_pix_format_mplane *pixm = &f->fmt.pix_mp;
	int ret = 0;

	if (vb2_is_streaming(vbq)) {
		vps_err("device is busy\n");
		return -EBUSY;
	}

	ret = vps_v4l2_try_fmt_mplane(file, fh, f);
	if (ret < 0)
		return ret;

	graph_cfg->num_planes =
		(pixm->num_planes < VPS_MAX_PLANES) ? pixm->num_planes : VPS_MAX_PLANES;

	for (int i = 0; i < graph_cfg->num_planes; i++)
		graph_cfg->bytesused[i] = pixm->plane_fmt[i].sizeimage;

	graph_cfg->width = pixm->width;
	graph_cfg->height = pixm->height;
	graph_cfg->pixelformat = pixm->pixelformat;

	/* vps dosn't have width, height info for s_fmt. so this is vps_dbg */
	vps_dbg("[%s] pixelformat(%c%c%c%c) size(%dx%d)\n",
		(V4L2_TYPE_IS_OUTPUT(f->type) ? "input" : "output"),
		(char)((graph_cfg->graph_fmt->pixelformat >> 0) & 0xFF),
		(char)((graph_cfg->graph_fmt->pixelformat >> 8) & 0xFF),
		(char)((graph_cfg->graph_fmt->pixelformat >> 16) & 0xFF),
		(char)((graph_cfg->graph_fmt->pixelformat >> 24) & 0xFF), graph_cfg->width,
		graph_cfg->height);

	vps_dbg("num_planes(%d)\n", graph_cfg->num_planes);
	for (int i = 0; i < graph_cfg->num_planes; i++)
		vps_dbg("bytesused[%d] = %d\n", i, graph_cfg->bytesused[i]);

	return 0;
}

static int vps_v4l2_reqbufs(struct file *file, void *fh, struct v4l2_requestbuffers *reqbufs)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vps_dev *vps = ctx->vps_dev;
	struct vb2_queue *vbq = ctx->vbq;
	int ret = 0, i;

	vps_info("count(%d), type(%d), memory(%d)\n", reqbufs->count, reqbufs->type,
		 reqbufs->memory);

	ret = vb2_reqbufs(vbq, reqbufs);
	if (ret) {
		vps_err("failure in vb2_reqbufs(): %d", ret);
		return ret;
	}

	ctx->buf_count = reqbufs->count;
	ctx->pb_payload = vzalloc(sizeof(struct pb_set) * reqbufs->count);
	if (!ctx->pb_payload)
		return -ENOMEM;

	for (i = 0; i < ctx->buf_count; i++) {
		ret = vps_alloc_heap(vps->vps_mem, &ctx->pb_payload[i],
				     sizeof(struct vps_param) * NUM_EXEC_DEV_BUFFER, false);
		if (ret) {
			vps_err("failed to alloc ctx payload(%d) index(%d)\n", ret, i);
			goto err_alloc;
		}
	}

	set_bit(VPS_CTX_REQBUFS, &ctx->flags);

	return ret;

err_alloc:
	while (i-- > 0)
		vps_free_heap(&ctx->pb_payload[i]);
	vfree(ctx->pb_payload);

	return ret;
}

static int vps_v4l2_querybuf(struct file *file, void *fh, struct v4l2_buffer *buf)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vb2_queue *vbq = ctx->vbq;
	int ret;

	vps_dbg("index(%d), type(%d), memory(%d), m.planes(%p), length(%d)\n", buf->index,
		buf->type, buf->memory, buf->m.planes, buf->length);

	ret = vb2_querybuf(vbq, buf);
	if (ret)
		vps_err("failure in vb2_querybuf(): %d", ret);

	return ret;
}

static int vps_check_vb2_qbuf(struct vb2_queue *q, struct v4l2_buffer *b)
{
	struct vps_ctx *ctx = vb2_get_drv_priv(q);
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_mem *vps_mem = vps->vps_mem;
	const struct vps_dma_ops *dma_ops = vps_mem->dma_ops;
	struct vb2_buffer *vb;
	struct vb2_plane planes[VPS_MAX_PLANES];
	struct dma_buf *dbuf;
	int plane;
	int ret = 0;

	if (q->fileio) {
		vps_err("file io in progress\n");
		ret = -EBUSY;
		goto q_err;
	}

	if (b->type != q->type) {
		vps_err("buf type is invalid(%d != %d)\n", b->type, q->type);
		ret = -EINVAL;
		goto q_err;
	}

	if (!PKV_VB2_BUF_IN_Q(b->index, q)) {
		vps_err("buffer index out of range b_index(%d) q_num_buffers(%d)\n", b->index,
			PKV_VB2_GET_NUM_BUF(q));
		ret = -EINVAL;
		goto q_err;
	}

	if (q->bufs[b->index] == NULL) {
		/* Should never happen */
		vps_err("buffer is NULL\n");
		ret = -EINVAL;
		goto q_err;
	}

	if (b->memory != q->memory) {
		vps_err("invalid memory type b_mem(%d) q_mem(%d)\n", b->memory, q->memory);
		ret = -EINVAL;
		goto q_err;
	}

	vb = q->bufs[b->index];
	if (!vb) {
		vps_err("vb is NULL");
		ret = -EINVAL;
		goto q_err;
	}

	if (V4L2_TYPE_IS_MULTIPLANAR(b->type)) {
		/* Is memory for copying plane information present? */
		if (b->m.planes == NULL) {
			vps_err("multi-planar buffer passed but planes array not provided\n");
			ret = -EINVAL;
			goto q_err;
		}

		if (b->length < vb->num_planes || b->length > VPS_MAX_PLANES) {
			vps_err("incorrect planes array length, expected %d, got %d\n",
				vb->num_planes, b->length);
			ret = -EINVAL;
			goto q_err;
		}
	}

	if ((b->flags & V4L2_BUF_FLAG_REQUEST_FD) && vb->state != VB2_BUF_STATE_DEQUEUED) {
		vps_err("buffer is not in dequeued state\n");
		ret = -EINVAL;
		goto q_err;
	}

	/* For detect vb2 framework err, operate some vb2 functions */
	memset(planes, 0, sizeof(planes[0]) * vb->num_planes);
	/* Copy relevant information provided by the userspace */
	ret = call_bufop(vb->vb2_queue, fill_vb2_buffer, vb, planes);
	if (ret) {
		vps_err("vb2_fill_vb2_v4l2_buffer failed (%d)\n", ret);
		goto q_err;
	}

	for (plane = 0; plane < vb->num_planes; ++plane) {
		dbuf = dma_ops->get(planes[plane].m.fd);
		if (IS_ERR_OR_NULL(dbuf)) {
			vps_err("invalid dmabuf fd(%d) for plane %d\n", planes[plane].m.fd, plane);
			ret = -EINVAL;
			goto q_err;
		}

		if (planes[plane].length == 0)
			planes[plane].length = (unsigned int)dbuf->size;

		if (planes[plane].length < vb->planes[plane].min_length) {
			vps_err("invalid dmabuf length %u for plane %d, min_length %u length %u\n",
				planes[plane].length, plane, vb->planes[plane].min_length,
				vb->planes[plane].length);
			ret = -EINVAL;
			dma_ops->put(dbuf);
			goto q_err;
		}
		dma_ops->put(dbuf);
	}
q_err:
	return ret;
}

static void __vps_set_vb2_flags(struct vps_ctx *ctx, u32 index, u32 flags)
{
	struct vb2_queue *vbq = ctx->vbq;
	struct vb2_v4l2_buffer *vbuf = to_vb2_v4l2_buffer(vbq->bufs[index]);

	vbuf->flags |= flags;
}

void vps_buffer_done(struct vps_ctx *ctx, u32 index, u32 state)
{
	struct vb2_queue *vbq = ctx->vbq;

	vps_dbg("buf_index(%d), state(0x%X)\n", index, state);

	if (check_null(vbq->bufs[index]))
		return;

	if (state == VB2_BUF_STATE_DONE || state == VB2_BUF_STATE_ERROR)
		vb2_buffer_done(vbq->bufs[index], state);
	else {
		__vps_set_vb2_flags(ctx, index, state);
		vb2_buffer_done(vbq->bufs[index], VB2_BUF_STATE_ERROR);
	}
}
KUNIT_EXPORT_SYMBOL(vps_buffer_done);

static int vps_v4l2_qbuf(struct file *file, void *fh, struct v4l2_buffer *buf)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vb2_queue *vbq = ctx->vbq;
	struct vb2_v4l2_buffer *vb2_v4l2_buf;
	struct vps_vb2_buf *vbuf;
	ktime_t start_qbuf_time;
	int ret;

	start_qbuf_time = ktime_get();

	vps_dbg("buf->type:%d, buf->index:%d %s\n", buf->type, buf->index,
		V4L2_TYPE_IS_OUTPUT(buf->type) ? "input" : "output");

	ret = vb2_qbuf(vbq, NULL, buf);
	if (ret) {
		vps_err("vb2_qbuf failed ret(%d) check(%d)\n", ret, vps_check_vb2_qbuf(vbq, buf));
		return ret;
	}

	vb2_v4l2_buf = to_vb2_v4l2_buffer(vbq->bufs[buf->index]);
	vbuf = vb_to_vps_vb2_buf(vb2_v4l2_buf);

	vps_profile_late_start(vbuf->graph_id, start_qbuf_time, PROFILE_TYPE_DRIVER_EXECUTE_GRAPH);
	vps_profile_late_start(vbuf->graph_id, start_qbuf_time, PROFILE_TYPE_DRIVER_QBUF);
	vps_profile_end(vbuf->graph_id, PROFILE_TYPE_DRIVER_QBUF);

	return ret;
}

static int vps_v4l2_dqbuf(struct file *file, void *fh, struct v4l2_buffer *buf)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vb2_queue *vbq = ctx->vbq;
	struct vb2_v4l2_buffer *vb2_v4l2_buf;
	struct vps_vb2_buf *vbuf;
	ktime_t start_dqbuf_time;
	bool nonblocking = file->f_flags & O_NONBLOCK;
	int ret;

	start_dqbuf_time = ktime_get();

	vps_dbg("buf->type:%d, buf->index:%d %s\n", buf->type, buf->index,
		V4L2_TYPE_IS_OUTPUT(buf->type) ? "input" : "output");

	ret = vb2_dqbuf(vbq, buf, nonblocking);
	if (ret) {
		vps_err("vb2_dqbuf is fail(%d)", ret);
		return ret;
	}

	vb2_v4l2_buf = to_vb2_v4l2_buffer(vbq->bufs[buf->index]);
	vbuf = vb_to_vps_vb2_buf(vb2_v4l2_buf);

	vps_profile_late_start(vbuf->graph_id, start_dqbuf_time, PROFILE_TYPE_DRIVER_DQBUF);
	vps_profile_end(vbuf->graph_id, PROFILE_TYPE_DRIVER_DQBUF);
	vps_profile_end(vbuf->graph_id, PROFILE_TYPE_DRIVER_EXECUTE_GRAPH);

	return ret;
}

static int vps_clk_enable(struct vps_dev *vps)
{
	int ret;

	vps_dbg("\n");

	if (!IS_ERR_OR_NULL(vps->vps_clk)) {
		ret = clk_prepare_enable(vps->vps_clk);
		if (ret) {
			vps_err("failed to enable VPS block clk (ret:%d)\n", ret);
			return ret;
		}
	}

	if (!IS_ERR_OR_NULL(vps->npe_clk)) {
		ret = clk_prepare_enable(vps->npe_clk);
		if (ret) {
			vps_err("failed to enable NPE block clk (ret:%d)\n", ret);
			return ret;
		}
	}

	return 0;
}

static void vps_clk_disable(struct vps_dev *vps)
{
	vps_dbg("\n");

	if (!IS_ERR_OR_NULL(vps->vps_clk))
		clk_disable_unprepare(vps->vps_clk);

	if (!IS_ERR_OR_NULL(vps->npe_clk))
		clk_disable_unprepare(vps->npe_clk);
}

static int vps_power(struct vps_dev *vps, bool on)
{
	int ret = 0;

	vps_dbg("%s\n", on ? "power on" : "power off");

	if (on) {
		pm_stay_awake(vps->dev);
#if defined(CONFIG_PM)
		ret = pm_runtime_get_sync(vps->dev);
		if (ret)
			vps_err("failed to enable local power(ret:%d)\n", ret);
#else
		ret = vps_runtime_resume(vps);
		if (ret)
			vps_err("failed to vps_runtime_resume(ret:%d)\n", ret);
#endif
	} else {
#if defined(CONFIG_PM)
		ret = pm_runtime_put_sync(vps->dev);
		if (ret)
			vps_err("failed to pm_runtime_put_sync(ret:%d)\n", ret);
#else
		ret = vps_runtime_suspend(vps);
		if (ret)
			vps_err("failed to vps_runtime_suspend(ret:%d)\n", ret);
#endif
		pm_relax(vps->dev);
	}

	return ret;
}

static int vps_v4l2_streamon(struct file *file, void *fh, enum v4l2_buf_type type)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vb2_queue *vbq = ctx->vbq;
	int ret = 0;

	vps_dbg("type:%d, %s\n", type, V4L2_TYPE_IS_OUTPUT(type) ? "input" : "output");

	ret = vb2_streamon(vbq, type);
	if (ret)
		vps_err("failure in vb2_streamon(): %d", ret);

	return ret;
}

static int vps_v4l2_streamoff(struct file *file, void *fh, enum v4l2_buf_type type)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vb2_queue *vbq = ctx->vbq;
	int ret = 0;

	vps_dbg("type:%d, %s\n", type, V4L2_TYPE_IS_OUTPUT(type) ? "input" : "output");

	ret = vb2_streamoff(vbq, type);
	if (ret) {
		vps_err("failure in vb2_streamoff(): %d", ret);
		return ret;
	}

	return ret;
}

static void vps_dma_buf_unmap_all(struct vps_ctx *ctx)
{
	struct vps_dev *vps = ctx->vps_dev;
	struct vb2_queue *vbq = ctx->vbq;
	struct vb2_buffer *vb;
	struct vb2_v4l2_buffer *vb2_v4l2_buf;
	struct vps_vb2_buf *vbuf;
	struct vps_dma_buf *vps_dbuf;
	struct vps_graphmgr *graphmgr = &ctx->graphmgr;
	struct vps_graph *graph;
	int i, j, num_buffers = PKV_VB2_GET_NUM_BUF(vbq);

	vps_info("num_buffers(%d) graph_num(%d)\n", num_buffers, graphmgr->num_graphs);

	/* execute params buffer unmap */
	for (i = 0; i < num_buffers; i++) {
		if (vbq->bufs[i]) {
			vb = vbq->bufs[i];
			vb2_v4l2_buf = to_vb2_v4l2_buffer(vb);
			vbuf = vb_to_vps_vb2_buf(vb2_v4l2_buf);

			if (!vbuf->vps_dbuf_exec)
				continue;

			vps_dbg("buf->index(%d) num_exec_params(%d)\n", i, vbuf->num_exec_params);

			for (j = 0; j < NUM_EXEC_DEV_BUFFER; j++)
				vps_dma_buf_unmap(vps->vps_mem, &vbuf->vps_dbuf_exec[j]);

			vps_dma_buf_unmap(vps->vps_mem, vbuf->vps_dbuf_exec_param);

			kvfree(vbuf->vps_dbuf_exec_param);
			vbuf->vps_dbuf_exec_param = NULL;

			kvfree(vbuf->vps_dbuf_exec);
			vbuf->vps_dbuf_exec = NULL;
		}
	}

	/* VPS terminated by SIGTERM. graph is not unloaded, so run cleanup below */
	for (i = 0; i < VPS_GRAPH_MAX; i++) {
		if (atomic_read(&graphmgr->graphs[i].occupied)) {
			graph = &graphmgr->graphs[i];
			vps_clear_jobs_by_gid(ctx, graph->id, VB2_BUF_STATE_ERROR);
			for (j = 0; j < VPS_LOAD_BUF_MAX; j++) {
				vps_dbuf = &graph->vps_dbuf_load[j];
				vps_dma_buf_unmap(vps->vps_mem, vps_dbuf);
			}
		}
	}
}

static __always_inline void vps_set_params(struct vps_param *vps_param, u32 index, u32 type,
					   u32 size, u32 dva)
{
	vps_param->param_index = index;
	vps_param->param_type = type;
	vps_param->param.mem.size = size;
	vps_param->param.mem.type.iova = dva;
	vps_param->param.is_mandatory = 1;
}

static void vps_print_param(struct vps_param *param, int size)
{
	for (int i = 0; i < size; i++) {
		if (!param[i].param.mem.size)
			continue;
		vps_dump("[%d] dva(0x%016x) size(0x%x) type(%s) index(%d)\n", i,
			 param[i].param.mem.type.iova, param[i].param.mem.size,
			 buffer_type_str[param[i].param_type], param[i].param_index);
	}
}

static int vps_map_npe_body(struct vps_ctx *ctx, struct vps_dma_buf *vps_dbuf_arr,
			    struct vps_npe_body *body)
{
	struct vps_dev *vps = ctx->vps_dev;
	struct device *dev = vps->dev;
	struct vps_dma_buf *vps_dbuf;
	int fd, ret = 0;

	fd = body->const_buf.type.iova;
	vps_dbuf = &vps_dbuf_arr[VPS_LOAD_BUF_NPE_CONST];
	vps_dbuf->dir = DMA_TO_DEVICE;
	ret = vps_dma_buf_map(vps->vps_mem, vps_dbuf, fd, false, dev);
	if (ret) {
		vps_err("failed to map dma buf for npe const (ret:%d)\n", ret);
		return ret;
	}
	body->const_buf.type.iova = vps_dbuf->dva;

	fd = body->instr.type.iova;
	vps_dbuf = &vps_dbuf_arr[VPS_LOAD_BUF_NPE_INST];
	vps_dbuf->dir = DMA_TO_DEVICE;
	ret = vps_dma_buf_map(vps->vps_mem, vps_dbuf, fd, false, dev);
	if (ret) {
		vps_err("failed to map dma buf for npe inst (ret:%d)\n", ret);
		return ret;
	}
	body->instr.type.iova = vps_dbuf->dva;

	return ret;
}

static int vps_profile_ctl_cmd(struct file *file, int graph_id, bool enable)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_interface *interface = vps->interface;
	struct command profile_cmd = { 0 };
	struct vps_msgid_info msgid_info = { 0 };
	struct vps_graph *graph;
	struct message msg;
	int ret = 0, mid = 0;

	graph = vps_graph_find(&ctx->graphmgr, graph_id);
	if (!graph) {
		vps_err("failed to find graph(%d)\n", graph_id);
		return -EINVAL;
	}

	profile_cmd.c.profile_ctl.oid = graph_id;
	profile_cmd.c.profile_ctl.ctl = enable ? 1 : 0;
	profile_cmd.payload = (u32)graph->vps_dbuf_load[VPS_LOAD_BUF_PROFILE].dva;
	profile_cmd.length = sizeof(struct vps_profile_data) * PROFILE_TYPE_FIRMWARE_END;

	msgid_info.cmd = COMMAND_PROFILE_CTL;
	msgid_info.gid = graph_id;
	msgid_info.data = (void *)ctx;
	mid = vps_msgid_issue(&interface->msgid_pool, &msgid_info);
	if (mid < 0) {
		vps_err("failed to get msg id\n");
		return -EAGAIN;
	}
	msg.mid = mid;
	msg.command = msgid_info.cmd;
	msg.length = (u32)sizeof(struct command);

	vps_info("oid(0x%x) ctl(%d) payload(0x%x) mid(%d) command(%d) enable(%s)\n",
		 profile_cmd.c.profile_ctl.oid, profile_cmd.c.profile_ctl.ctl, profile_cmd.payload,
		 msg.mid, msg.command, enable ? "true" : "false");
	ret = vps->interface_ops->send_cmd(vps, &msg, &profile_cmd);
	if (ret)
		vps_err("failed to send cmd(ret:%d)\n", ret);

	return ret;
}

static int setup_profile_params(struct file *file, struct vps_load_params *params,
				struct vps_graph *graph)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vps_dev *vps = ctx->vps_dev;
	struct device *dev = vps->dev;
	struct vps_dma_buf *vps_dbuf;
	int ret = 0;

	vps_profile_enable(graph->id);

	vps_dbuf = &graph->vps_dbuf_load[VPS_LOAD_BUF_PROFILE];
	vps_dbuf->dir = DMA_TO_DEVICE;
	ret = vps_dma_buf_map(vps->vps_mem, vps_dbuf, params->profile_buf.buffer.fd, true, dev);
	if (ret) {
		vps_err("failed to map dma buf(ret:%d)\n", ret);
		return ret;
	}

	vps_profile_ctl_cmd(file, graph->id, true);

	return ret;
}

static int setup_npe_params(struct vps_ctx *ctx, struct vps_load_params *params,
			    struct vps_graph *graph)
{
	struct vps_dev *vps = ctx->vps_dev;
	struct device *dev = vps->dev;
	struct vps_npe_bin *npe_bin;
	struct dev_buffer *load_buf;
	struct vps_dma_buf *vps_dbuf;
	struct vps_param *vps_param;
	int dmafd, ret = 0;

#if !IS_ENABLED(CONFIG_CAMERA_PP_VPS_V1_0_0_OBJ)
	vps_info("NPE use count: %d\n", params->npe_use_count);

	if (params->npe_use_count > 0) {
		params->npe_use_count++;

		return ret;
	}
#endif
	dmafd = params->npe_load_buf.buffer.fd;
	vps_dbuf = &graph->vps_dbuf_load[VPS_LOAD_BUF_NPE_VMAP];
	vps_dbuf->dir = DMA_TO_DEVICE;
	ret = vps_dma_buf_map(vps->vps_mem, vps_dbuf, dmafd, true, dev);
	if (ret) {
		vps_err("failed to map dma buf(ret:%d)\n", ret);
		return ret;
	}
	npe_bin = (void *)vps_dbuf->kva;

	ret = vps_map_npe_body(ctx, graph->vps_dbuf_load, &npe_bin->body);
	if (ret) {
		vps_err("failed to map npe bopy\n");
		goto err_npe_body;
	}

	vps_dma_buf_unmap(vps->vps_mem, &graph->vps_dbuf_load[VPS_LOAD_BUF_NPE_VMAP]);

	load_buf = &params->npe_load_buf;
	vps_dbuf = &graph->vps_dbuf_load[VPS_LOAD_BUF_NPE_MODEL_INFO];
	vps_dbuf->dir = DMA_TO_DEVICE;
	ret = vps_dma_buf_map(vps->vps_mem, vps_dbuf, load_buf->buffer.fd, false, dev);
	if (ret) {
		vps_err("failed to map dma buf(ret:%d)\n", ret);
		goto err_npe_model;
	}

	vps_param = (struct vps_param *)graph->pb_payload.kva;
	vps_set_params(&vps_param[graph->n_loaded_param], load_buf->index, load_buf->buffer_type,
		       load_buf->buffer.size, vps_dbuf->dva);

	graph->n_loaded_param++;

	return ret;

err_npe_model:
	vps_dma_buf_unmap(vps->vps_mem, &graph->vps_dbuf_load[VPS_LOAD_BUF_NPE_INST]);
	vps_dma_buf_unmap(vps->vps_mem, &graph->vps_dbuf_load[VPS_LOAD_BUF_NPE_CONST]);

	return ret;
err_npe_body:
	vps_dma_buf_unmap(vps->vps_mem, &graph->vps_dbuf_load[VPS_LOAD_BUF_NPE_VMAP]);

	return ret;
}

static int setup_casip_params(struct vps_ctx *ctx, struct vps_load_params *params,
			      struct vps_graph *graph)
{
	struct vps_dev *vps = ctx->vps_dev;
	struct device *dev = vps->dev;
	struct vps_dma_buf *vps_dbuf;
	struct vps_param *vps_param;
	struct dev_buffer *load_buf;
	int ret = 0;

	vps_info("\n");

	load_buf = &params->casip_load_buf;
	vps_dbuf = &graph->vps_dbuf_load[VPS_LOAD_BUF_CASIP_HLI];
	vps_dbuf->dir = DMA_TO_DEVICE;
	ret = vps_dma_buf_map(vps->vps_mem, vps_dbuf, load_buf->buffer.fd, false, dev);
	if (ret) {
		vps_err("failed to map dma buf(ret:%d)\n", ret);
		return ret;
	}

	vps_param = (struct vps_param *)graph->pb_payload.kva;
	vps_set_params(&vps_param[graph->n_loaded_param], load_buf->index, load_buf->buffer_type,
		       load_buf->buffer.size, vps_dbuf->dva);

	graph->n_loaded_param++;

	return ret;
}

static int vps_load_cmd(struct file *file, struct vps_load_params *params, ktime_t start_load_time)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_interface *interface = vps->interface;
	struct vps_graph *graph = NULL;
	struct command load_cmd = { 0 };
	struct vps_msgid_info msgid_info = { 0 };
	struct message msg;
	int ret = 0, mid = 0;

	graph = vps_graph_add(&ctx->graphmgr, params->graph_id, params->timeout_ms, &ret);
	if (ret) {
		vps_err("failed to add graph\n");
		return ret;
	}
	graph->private_data = ctx;

	ret = vps_alloc_heap(vps->vps_mem, &graph->pb_payload,
			     sizeof(struct vps_param) * LOAD_BUFFER_NUM, false);
	if (ret) {
		goto err_alloc;
	}

	if (params->profile_buf.buffer.fd > 0) {
		ret = setup_profile_params(file, params, graph);
		if (ret)
			goto err_profile_setup;
	}

	vps_profile_late_start(graph->id, start_load_time, PROFILE_TYPE_DRIVER_LOAD_CMD);

	if (check_hw_type(params->type, VPS_GRAPH_NPE)) {
		ret = setup_npe_params(ctx, params, graph);
		if (ret)
			goto err_npe_setup;
	}

	if (check_hw_type(params->type, VPS_GRAPH_CASIP)) {
		ret = setup_casip_params(ctx, params, graph);
		if (ret)
			goto err_casip_setup;
	}

	load_cmd.c.load.oid = params->graph_id;
	load_cmd.c.load.n_param = graph->n_loaded_param;
	load_cmd.payload = (u32)graph->pb_payload.dva;
	load_cmd.length = sizeof(struct vps_param) * load_cmd.c.load.n_param;

#if !IS_ENABLED(CONFIG_CAMERA_PP_VPS_V1_0_0_OBJ)
	vps_info("VGO name: %s\n", params->vgo_name);
#endif
	vps_print_param((struct vps_param *)graph->pb_payload.kva, graph->n_loaded_param);

	msgid_info.cmd = COMMAND_LOAD;
	msgid_info.gid = params->graph_id;
	msgid_info.data = (void *)ctx;

	mid = vps_msgid_issue(&interface->msgid_pool, &msgid_info);
	if (mid < 0) {
		vps_err("failed to get msg id\n");
		goto err_msgid;
	}

	msg.mid = mid;
	msg.command = msgid_info.cmd;
	msg.length = (u32)sizeof(struct command);

	vps_info("oid(0x%x) type(%d) n_param(%d) payload(0x%x) mid(%d) timeout(%d)\n",
		 load_cmd.c.load.oid, params->type, load_cmd.c.load.n_param, load_cmd.payload,
		 msg.mid, params->timeout_ms);

	if (!IS_ERR_OR_NULL(&graph->pb_payload))
		vps_dma_sync(&graph->pb_payload);

	ret = vps->interface_ops->send_cmd(vps, &msg, &load_cmd);
	if (ret)
		vps_err("failed to send cmd(ret:%d)\n", ret);

	vps_profile_end(graph->id, PROFILE_TYPE_DRIVER_LOAD_CMD);

	return ret;

err_msgid:
	if (check_hw_type(params->type, VPS_GRAPH_CASIP))
		vps_dma_buf_unmap(vps->vps_mem, &graph->vps_dbuf_load[VPS_LOAD_BUF_CASIP_HLI]);
err_casip_setup:
	vps_dma_buf_unmap(vps->vps_mem, &graph->vps_dbuf_load[VPS_LOAD_BUF_NPE_MODEL_INFO]);
	vps_dma_buf_unmap(vps->vps_mem, &graph->vps_dbuf_load[VPS_LOAD_BUF_NPE_CONST]);
	vps_dma_buf_unmap(vps->vps_mem, &graph->vps_dbuf_load[VPS_LOAD_BUF_NPE_INST]);
err_npe_setup:
	if (params->profile_buf.buffer.fd > 0)
		vps_dma_buf_unmap(vps->vps_mem, &graph->vps_dbuf_load[VPS_LOAD_BUF_PROFILE]);
err_profile_setup:
	vps_free_heap(&graph->pb_payload);
err_alloc:
	vps_graph_del(&ctx->graphmgr, graph->id);

	return ret;
}

static void vps_clear_jobs_by_gid(struct vps_ctx *ctx, u32 graph_id, int state)
{
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_interface *interface = vps->interface;
	struct vps_jobmgr *jobmgr = &vps->jobmgr;
	struct vps_job *job;
	int ret;

	vps_info("graph_id(%d)\n", graph_id);

	vps_job_lock(jobmgr);
	while ((job = vps_job_peek_by_gid(jobmgr, graph_id, JOB_STATE_QUEUED)) != NULL) {
		ret = cancel_delayed_work_sync(&job->dwork);
		if (!ret)
			vps_warn("job(%d) delayed work was already expired\n", job->id);

		vps_msgid_destroy(&interface->msgid_pool, job->msg.mid);

		vps_buffer_done(ctx, job->buf_index, state);
		ret = vps_job_trans(jobmgr, job, JOB_STATE_FREE);
		if (ret)
			break;
	}

	while ((job = vps_job_peek_by_gid(jobmgr, graph_id, JOB_STATE_WAIT)) != NULL) {
		vps_buffer_done(ctx, job->buf_index, state);
		ret = vps_job_trans(jobmgr, job, JOB_STATE_FREE);
		if (ret)
			break;
	}

	if (!vps_job_count(&vps->jobmgr, JOB_STATE_QUEUED))
		clear_bit(VPS_DEV_RUN, &vps->state);

	vps_job_unlock(jobmgr);
}

static int vps_unload_cmd(struct file *file, struct vps_load_params *params,
			  ktime_t start_unload_time)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_interface *interface = vps->interface;
	struct command unload_cmd = { 0 };
	struct vps_msgid_info msgid_info = { 0 };
	struct vps_graph *graph;
	struct message msg;
	int ret = 0, mid = 0, i;

	vps_profile_late_start(params->graph_id, start_unload_time, PROFILE_TYPE_DRIVER_UNLOAD_CMD);

	graph = vps_graph_find(&ctx->graphmgr, params->graph_id);
	if (!graph) {
		vps_err("failed to find graph(%d)\n", params->graph_id);
		return -EINVAL;
	}

	unload_cmd.c.unload.oid = params->graph_id;

	msgid_info.cmd = COMMAND_UNLOAD;
	msgid_info.gid = params->graph_id;
	msgid_info.data = (void *)ctx;
	mid = vps_msgid_issue(&interface->msgid_pool, &msgid_info);
	if (mid < 0) {
		vps_err("failed to get msg id\n");
		return -EAGAIN;
	}

	msg.mid = mid;
	msg.command = msgid_info.cmd;
	msg.length = (u32)sizeof(struct command);

	vps_info("oid(0x%x) mid(%d) command(%d)\n", unload_cmd.c.unload.oid, msg.mid, msg.command);

	ret = vps->interface_ops->send_cmd(vps, &msg, &unload_cmd);
	if (ret)
		vps_err("failed to send cmd(ret:%d)\n", ret);

	vps_clear_jobs_by_gid(ctx, params->graph_id, VPS_BUF_FLAG_JOB_UNLOADED);

	for (i = 0; i < VPS_LOAD_BUF_PROFILE; i++) {
#if !IS_ENABLED(CONFIG_CAMERA_PP_VPS_V1_0_0_OBJ)
		if (params->npe_use_count > 1) {
			params->npe_use_count--;

			if (i != VPS_LOAD_BUF_CASIP_HLI)
				continue;
		}
#endif
		vps_dma_buf_unmap(vps->vps_mem, &graph->vps_dbuf_load[i]);
	}

	vps_profile_end(params->graph_id, PROFILE_TYPE_DRIVER_UNLOAD_CMD);

	if (vps_profile_get_enable(params->graph_id)) {
		vps_profile_ctl_cmd(file, params->graph_id, false);
		vps_profile_disable(graph->id, graph->vps_dbuf_load[VPS_LOAD_BUF_PROFILE].kva);
		vps_dma_buf_unmap(vps->vps_mem, &graph->vps_dbuf_load[VPS_LOAD_BUF_PROFILE]);
	}

	vps_graph_del(&ctx->graphmgr, graph->id);

	return ret;
}

static int __vps_send_purge_cmd(struct vps_ctx *ctx, u32 graph_id)
{
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_interface *interface = vps->interface;
	struct command purge_cmd = { 0 };
	struct vps_msgid_info msgid_info = { 0 };
	struct message msg;
	int ret = 0, mid = 0;

	vps_profile_start(graph_id, PROFILE_TYPE_DRIVER_PURGE_CMD);

	purge_cmd.c.purge.oid = graph_id;

	msgid_info.cmd = COMMAND_PURGE;
	msgid_info.gid = graph_id;
	msgid_info.data = (void *)ctx;
	mid = vps_msgid_issue(&interface->msgid_pool, &msgid_info);
	if (mid < 0) {
		vps_err("failed to get msg id\n");
		ret = -EAGAIN;
		goto msgid_err;
	}

	msg.mid = mid;
	msg.command = msgid_info.cmd;
	msg.length = (u32)sizeof(struct command);
	vps_info("oid(0x%x) mid(%d) command(%d)\n", purge_cmd.c.purge.oid, msg.mid, msg.command);

	ret = vps->interface_ops->send_cmd(vps, &msg, &purge_cmd);
	if (ret)
		vps_err("failed to send cmd(ret:%d)\n", ret);

	vps_clear_jobs_by_gid(ctx, graph_id, VPS_BUF_FLAG_JOB_PURGED);

msgid_err:
	vps_profile_end(graph_id, PROFILE_TYPE_DRIVER_PURGE_CMD);

	return ret;
}

static int vps_purge_cmd(struct file *file, struct vps_purge_params *params,
			 ktime_t start_purge_time)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vps_graphmgr *graphmgr = &ctx->graphmgr;
	struct vps_graph *graph;
	int i, ret = 0;

	vps_dbg("id_size(%d)\n", params->id_size);

	if (params->id_size == -1) {
		/* purge all graphs */
		for (i = 0; i < VPS_GRAPH_MAX; i++) {
			if (atomic_read(&graphmgr->graphs[i].occupied)) {
				graph = &graphmgr->graphs[i];
				ret = __vps_send_purge_cmd(ctx, graph->id);
				if (ret)
					goto send_err;
			}
		}
	} else if (params->id_size > 0) {
		for (i = 0; i < params->id_size; i++) {
			ret = __vps_send_purge_cmd(ctx, params->ids[i]);
			if (ret)
				goto send_err;
		}
	} else {
		vps_err("invalid purge cmd param. id_size is %d\n", params->id_size);
		ret = -EINVAL;
	}

	return ret;

send_err:
	vps_err("failed to send purge cmd(id_size:%d)\n", params->id_size);

	return ret;
}

static struct pablo_vps_sys_ops vps_sys_ops = {
	.copy_from_user = copy_from_user,
};

static int vps_v4l2_s_ext_ctrls(struct file *file, void *priv, struct v4l2_ext_controls *ctrls)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vps_dev *vps = ctx->vps_dev;
	struct v4l2_ext_control *ext_ctrl;
	struct vps_load_params load_params = { 0 };
	struct vps_purge_params purge_params = { 0 };
	int ret = 0;
	ktime_t start_time;

	start_time = ktime_get();

	for (int i = 0; i < ctrls->count; i++) {
		ext_ctrl = (ctrls->controls + i);

		switch (ext_ctrl->id) {
		/* videodev2_exynos_camera.h */
		case V4L2_CID_CAMERAPP_VPS_LOAD_CONTROL:
			ret = vps->sys_ops->copy_from_user(&load_params, ext_ctrl->ptr,
							   sizeof(struct vps_load_params));
			if (ret) {
				vps_err("failed to copy from user(%d)\n", ret);
				return ret;
			}
			ret = vps_load_cmd(file, &load_params, start_time);
			break;
		case V4L2_CID_CAMERAPP_VPS_UNLOAD_CONTROL:
			ret = vps->sys_ops->copy_from_user(&load_params, ext_ctrl->ptr,
							   sizeof(struct vps_load_params));
			if (ret) {
				vps_err("failed to copy from user(%d)\n", ret);
				return ret;
			}
			ret = vps_unload_cmd(file, &load_params, start_time);
			break;
		case V4L2_CID_CAMERAPP_VPS_PURGE_CONTROL:
			ret = vps->sys_ops->copy_from_user(&purge_params, ext_ctrl->ptr,
							   sizeof(struct vps_purge_params));
			if (ret) {
				vps_err("failed to copy from user(%d)\n", ret);
				return ret;
			}
			ret = vps_purge_cmd(file, &purge_params, start_time);
			break;
		default:
			ret = -EINVAL;
			vps_dbg("invalid ioctl id(%d)\n", ext_ctrl->id);
			break;
		}
	}

	return ret;
}

static const struct v4l2_ioctl_ops vps_v4l2_ioctl_ops = {
	.vidioc_querycap = vps_v4l2_querycap,

	.vidioc_g_fmt_vid_cap_mplane = vps_v4l2_g_fmt_mplane,
	.vidioc_g_fmt_vid_out_mplane = vps_v4l2_g_fmt_mplane,

	.vidioc_try_fmt_vid_cap_mplane = vps_v4l2_try_fmt_mplane,
	.vidioc_try_fmt_vid_out_mplane = vps_v4l2_try_fmt_mplane,

	.vidioc_s_fmt_vid_cap_mplane = vps_v4l2_s_fmt_mplane,
	.vidioc_s_fmt_vid_out_mplane = vps_v4l2_s_fmt_mplane,

	.vidioc_reqbufs = vps_v4l2_reqbufs,
	.vidioc_querybuf = vps_v4l2_querybuf,

	.vidioc_qbuf = vps_v4l2_qbuf,
	.vidioc_dqbuf = vps_v4l2_dqbuf,

	.vidioc_streamon = vps_v4l2_streamon,
	.vidioc_streamoff = vps_v4l2_streamoff,

	.vidioc_s_ext_ctrls = vps_v4l2_s_ext_ctrls,
};

static int vps_ctx_stop_req(struct vps_ctx *ctx)
{
	struct vps_dev *vps = ctx->vps_dev;
	int ret = 0;

	vps_dbg("\n");

	ret = wait_event_timeout(ctx->wait, !vps_job_count(&vps->jobmgr, JOB_STATE_QUEUED),
				 VPS_TIMEOUT);
	if (ret == 0) {
		dev_err(vps->dev, "device failed to stop request\n");
		ret = -EBUSY;
	}

	return ret;
}

static int vps_vb2_queue_setup(struct vb2_queue *vq, unsigned int *num_buffers,
			       unsigned int *num_planes, unsigned int sizes[],
			       struct device *alloc_devs[])
{
	struct vps_ctx *ctx = vb2_get_drv_priv(vq);
	struct vps_graph_cfg *graph_cfg = get_graph_cfg(ctx);
	int i;

	/* Get number of planes from format_list in driver */
	*num_planes = graph_cfg->num_planes;
	vps_dbg("num_planes:%d\n", *num_planes);
	for (i = 0; i < *num_planes; i++) {
		sizes[i] = graph_cfg->bytesused[i];
		alloc_devs[i] = ctx->vps_dev->dev;
	}

	return 0;
}

static inline enum dma_data_direction vps_dma_buf_get_dir(enum dev_buffer_type buffer_type)
{
	enum dma_data_direction dir;

	if (buffer_type == DEV_BUFFER_TYPE_OUTPUT)
		dir = DMA_FROM_DEVICE;
	else if (buffer_type == DEV_BUFFER_TYPE_INTERNAL)
		dir = DMA_BIDIRECTIONAL;
	else
		dir = DMA_TO_DEVICE;

	return dir;
}

static int __vps_prepare_exec_param(struct vps_mem *vps_mem, struct vps_vb2_buf *vbuf, int dmafd)
{
	const struct vps_dma_ops *dbuf_ops = vps_mem->dma_ops;
	int ret = 0;

	if (!vbuf->vps_dbuf_exec_param) {
		vbuf->vps_dbuf_exec_param = kvzalloc(sizeof(struct vps_dma_buf), GFP_KERNEL);
		if (!vbuf->vps_dbuf_exec_param)
			return -ENOMEM;

		vbuf->vps_dbuf_exec_param->dir = DMA_TO_DEVICE;
		ret = vps_dma_buf_map(vps_mem, vbuf->vps_dbuf_exec_param, dmafd, true,
				      vps_mem->dev);
		if (ret) {
			vps_err("failed to map dma buf(ret:%d fd:%d)\n", ret, dmafd);
			kvfree(vbuf->vps_dbuf_exec_param);
			vbuf->vps_dbuf_exec_param = NULL;
			return -ENOMEM;
		}
	} else {
		if (vbuf->vps_dbuf_exec_param->dmabuf)
			dbuf_ops->end_cpu_access(vbuf->vps_dbuf_exec_param->dmabuf,
						 vbuf->vps_dbuf_exec_param->dir);
	}

	return ret;
}

static int __vps_prepare_exec_bufs_pre(struct vps_mem *vps_mem, struct vps_vb2_buf *vbuf)
{
	const struct vps_dma_ops *dbuf_ops = vps_mem->dma_ops;
	struct vps_dma_buf *vps_dbuf = vbuf->vps_dbuf_exec;
	int i, ret = 0;

	if (!vbuf->vps_dbuf_exec) {
		vbuf->vps_dbuf_exec =
			kvzalloc(sizeof(struct vps_dma_buf) * NUM_EXEC_DEV_BUFFER, GFP_KERNEL);
		if (!vbuf->vps_dbuf_exec)
			return -ENOMEM;
	} else {
		for (i = 0; i < vbuf->num_exec_params; i++, vps_dbuf++) {
			if (vps_dbuf->dmabuf)
				dbuf_ops->end_cpu_access(vps_dbuf->dmabuf, vps_dbuf->dir);
		}
	}

	return ret;
}

static int __vps_dma_map_attach(struct vps_mem *vps_mem, struct vps_dma_buf *vps_dbuf)
{
	const struct vps_dma_ops *dbuf_ops = vps_mem->dma_ops;
	int ret = 0;

	vps_dbuf->attachment = dbuf_ops->attach(vps_dbuf->dmabuf, vps_mem->dev);
	if (IS_ERR_OR_NULL(vps_dbuf->attachment)) {
		ret = PTR_ERR(vps_dbuf->attachment);
		vps_err("failed to attach %d\n", ret);
		dbuf_ops->put(vps_dbuf->dmabuf);
		return ret;
	}

	vps_dbuf->sgt = dbuf_ops->map_attachment(vps_dbuf->attachment, vps_dbuf->dir);
	if (IS_ERR_OR_NULL(vps_dbuf->sgt)) {
		ret = PTR_ERR(vps_dbuf->sgt);
		vps_err("failed to map attachment %d\n", ret);
		dbuf_ops->detach(vps_dbuf->dmabuf, vps_dbuf->attachment);
		dbuf_ops->put(vps_dbuf->dmabuf);
		return ret;
	}

	vps_dbuf->dva = (dma_addr_t)dbuf_ops->get_dva(vps_dbuf->sgt->sgl);
	if (!vps_dbuf->dva) {
		vps_err("failed to get sg_dma_address\n");
		dbuf_ops->unmap_attachment(vps_dbuf->attachment, vps_dbuf->sgt, vps_dbuf->dir);
		dbuf_ops->detach(vps_dbuf->dmabuf, vps_dbuf->attachment);
		dbuf_ops->put(vps_dbuf->dmabuf);
		return -ENOMEM;
	}

	return ret;
}

static int __vps_prepare_exec_bufs(struct vps_ctx *ctx, struct vps_vb2_buf *vbuf,
				   struct vps_execute_params *execute_params, u32 buf_index)
{
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_mem *vps_mem = vps->vps_mem;
	const struct vps_dma_ops *dbuf_ops = vps_mem->dma_ops;
	struct vps_param *vps_param_arr = (struct vps_param *)ctx->pb_payload[buf_index].kva;
	struct vps_dma_buf *vps_dbuf = vbuf->vps_dbuf_exec;
	int i, ret = 0;

	for (i = 0; i < vbuf->num_exec_params; i++, vps_dbuf++) {
		struct vps_param *vps_param = &vps_param_arr[i];
		struct dev_buffer *exec_buf = &execute_params->buffers[i];
		enum dma_data_direction dir = vps_dma_buf_get_dir(exec_buf->buffer_type);
		struct dma_buf *dbuf;
		int dma_fd;
		bool is_same_buf = false;

		if (unlikely(!exec_buf->buffer.size)) {
			vps_err("buffer size is zero in execute_params(param index:%d)\n", i);
			goto map_err;
		}

		dma_fd = exec_buf->buffer.fd;

		/* current dma buffer */
		dbuf = dbuf_ops->get(dma_fd);
		if (IS_ERR_OR_NULL(dbuf)) {
			ret = PTR_ERR(dbuf);
			vps_err("failed to get dma_buf %d (fd: %d)\n", ret, dma_fd);
			goto map_err;
		}

		/*
		 * This is an optimization to reduce dma_buf attachment/mapping.
		 * When the same dma_buf is used for execute params, there is no need
		 * to create duplicated attachments.
		 */
		is_same_buf = vps_dbuf->dmabuf && (dbuf == vps_dbuf->dmabuf) &&
			      (dbuf->size == vps_dbuf->dmabuf->size);

		if (!is_same_buf) {
			vps_dma_buf_unmap(vps_mem, vps_dbuf);

			vps_dbuf->dmabuf = dbuf;
			vps_dbuf->dir = dir;

			/* dma attach, map_attachment, get_dva */
			ret = __vps_dma_map_attach(vps_mem, vps_dbuf);
			if (ret)
				goto map_err;

		} else {
			/* put current dma_buf to reuse already‑mapped buffer */
			dbuf_ops->put(dbuf);
		}

		vps_dbg("[%s] fd(%d) dva(%pad) kva(0x%pK) size(0x%zx) dir(%d)\n",
			is_same_buf ? "reuse" : "new", dma_fd, &vps_dbuf->dva,
			(void *)vps_dbuf->kva, vps_dbuf->dmabuf->size, dir);

		vps_set_params(vps_param, exec_buf->index, exec_buf->buffer_type,
			       exec_buf->buffer.size, vps_dbuf->dva);
	}

	return ret;

map_err:
	while (--i >= 0)
		vps_dma_buf_unmap(vps_mem, &vbuf->vps_dbuf_exec[i]);

	return ret;
}

static int vps_vb2_buf_prepare(struct vb2_buffer *vb)
{
	struct vb2_v4l2_buffer *vb2_v4l2_buf = to_vb2_v4l2_buffer(vb);
	struct vps_vb2_buf *vbuf = vb_to_vps_vb2_buf(vb2_v4l2_buf);
	struct vps_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_execute_params *execute_params;
	ktime_t start_buf_pre_time;
	int ret = 0;

	start_buf_pre_time = ktime_get();

	/* Allocate and map if exec_param is NULL */
	ret = __vps_prepare_exec_param(vps->vps_mem, vbuf, vb->planes[VPS_META_PLANE].m.fd);
	if (ret)
		goto err_exec_params;

	execute_params = (void *)vbuf->vps_dbuf_exec_param->kva;
	vbuf->num_exec_params = execute_params->dev_buf_size;

	vps_dbg("num_exec_params(%d)\n", vbuf->num_exec_params);

	/* Allocate if exec buffers is NULL */
	ret = __vps_prepare_exec_bufs_pre(vps->vps_mem, vbuf);
	if (ret)
		goto err_exec_bufs_pre;

	vps_profile_start(execute_params->graph_id, PROFILE_TYPE_DRIVER_DMA_MAP);
	ret = __vps_prepare_exec_bufs(ctx, vbuf, execute_params, vb->index);
	vps_profile_end(execute_params->graph_id, PROFILE_TYPE_DRIVER_DMA_MAP);
	if (ret)
		goto err_exec_bufs;

	vbuf->graph_id = execute_params->graph_id;
	vps_profile_late_start(execute_params->graph_id, start_buf_pre_time,
			       PROFILE_TYPE_DRIVER_BUF_PREPARE);
	vps_profile_end(execute_params->graph_id, PROFILE_TYPE_DRIVER_BUF_PREPARE);

	return ret;

err_exec_bufs:
	kvfree(vbuf->vps_dbuf_exec);
	vbuf->vps_dbuf_exec = NULL;
err_exec_bufs_pre:
	vps_dma_buf_unmap(vps->vps_mem, vbuf->vps_dbuf_exec_param);
	kvfree(vbuf->vps_dbuf_exec_param);
	vbuf->vps_dbuf_exec_param = NULL;
err_exec_params:

	return ret;
}

static void vps_vb2_buf_finish(struct vb2_buffer *vb)
{
	struct vb2_v4l2_buffer *vb2_v4l2_buf = to_vb2_v4l2_buffer(vb);
	struct vps_vb2_buf *vbuf = vb_to_vps_vb2_buf(vb2_v4l2_buf);
	struct vps_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_mem *vps_mem = vps->vps_mem;
	const struct vps_dma_ops *dbuf_ops = vps_mem->dma_ops;
	struct vps_dma_buf *vps_dbuf = vbuf->vps_dbuf_exec;
	int i;

	if (test_bit(VPS_CTX_CLOSE, &ctx->flags))
		return;

	vps_profile_start(vbuf->graph_id, PROFILE_TYPE_DRIVER_BUF_FINISH);

	vps_dbg("num_exec_params(%d)\n", vbuf->num_exec_params);

	if (vb->state == VB2_BUF_STATE_DONE) {
		/* Invalidate CPU cache for all execution parameter buffers
		 * to ensure the CPU reads the latest data written by the device.
		 * This must be done before signaling buffer completion to user-space.
		 */
		for (i = 0; i < vbuf->num_exec_params; i++, vps_dbuf++)
			dbuf_ops->begin_cpu_access(vps_dbuf->dmabuf, vps_dbuf->dir);
	} else {
		for (i = 0; i < vbuf->num_exec_params; i++, vps_dbuf++)
			vps_dma_buf_unmap(vps->vps_mem, vps_dbuf);
	}

	dbuf_ops->begin_cpu_access(vbuf->vps_dbuf_exec_param->dmabuf,
				   vbuf->vps_dbuf_exec_param->dir);

	vps_profile_end(vbuf->graph_id, PROFILE_TYPE_DRIVER_BUF_FINISH);
}

static void vps_cancel_job_work(struct work_struct *work)
{
	struct vps_job *job = container_of(work, typeof(*job), dwork.work);
	struct vps_graph *graph = job->graph;
	struct vps_ctx *ctx = graph->private_data;
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_interface *interface = vps->interface;
	struct vps_msgid_info msgid_info = { 0 };
	struct command cancel_cmd;
	struct message msg;
	int mid, ret;

	vps_info("\n");

	cancel_cmd.c.cancel.oid = graph->id;
	cancel_cmd.c.cancel.fid = job->id;

	msgid_info.cmd = COMMAND_CANCEL;
	msgid_info.gid = graph->id;
	msgid_info.jid = job->id;
	msgid_info.data = (void *)ctx;
	mid = vps_msgid_issue(&interface->msgid_pool, &msgid_info);
	if (mid < 0) {
		vps_err("failed to get msg id\n");
		return;
	}
	msg.mid = mid;
	msg.command = msgid_info.cmd;
	msg.length = (u32)sizeof(struct command);
	vps_info("oid(%d) fid(%d) mid(%d) command(%d)\n", cancel_cmd.c.cancel.oid,
		 cancel_cmd.c.cancel.fid, msg.mid, msg.command);

	ret = vps->interface_ops->send_cmd(vps, &msg, &cancel_cmd);
	if (ret)
		vps_err("failed to set command(%d)\n", ret);

	job->is_expired = true;
}

static int vps_power_down_cmd(void)
{
	struct vps_ctx *ctx = vps_get_global_ctx();
	struct vps_dev *vps = ctx->vps_dev;
	struct command pwr_dn_cmd = { 0 };
	struct message msg = { 0 };
	int ret = 0;

	if (vps->version < VCPU_BOOT_FROM_DRAM_MIN_VER)
		return 0;

	msg.mid = 0;
	msg.command = COMMAND_PWR_DN;
	msg.length = (u32)sizeof(struct command);
	vps_info("mid(%d) command(%d)\n", msg.mid, msg.command);

	ret = vps->interface_ops->send_cmd(vps, &msg, &pwr_dn_cmd);
	if (ret)
		vps_err("failed to send cmd(ret:%d)\n", ret);

	return ret;
}

static void vps_vb2_buf_queue(struct vb2_buffer *vb)
{
	struct vb2_v4l2_buffer *vb2_v4l2_buf = to_vb2_v4l2_buffer(vb);
	struct vps_vb2_buf *vbuf = vb_to_vps_vb2_buf(vb2_v4l2_buf);
	struct vps_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_jobmgr *jobmgr = &vps->jobmgr;
	struct vps_msgid_info msgid_info = { 0 };
	struct vps_graph *graph;
	struct vps_execute_params *execute_params;
	struct command process_cmd;
	struct vps_job *job;
	int ret = 0, queued_job_cnt;

	execute_params = (void *)vbuf->vps_dbuf_exec_param->kva;
	vps_profile_start(execute_params->graph_id, PROFILE_TYPE_DRIVER_BUF_QUEUE);

	graph = vps_graph_find(&ctx->graphmgr, execute_params->graph_id);
	if (IS_ERR_OR_NULL(graph)) {
		vps_err("failed to find graph by graph_id(%d). the graph does not exist\n",
			execute_params->graph_id);
		goto graph_err;
	}

	vps_job_lock(jobmgr);
	job = vps_job_peek(jobmgr, JOB_STATE_FREE);
	if (!job) {
		vps_err("failed to get job(cnt:%d)\n", vps_job_count(jobmgr, JOB_STATE_FREE));
		goto err;
	}

	job->graph = graph;
	job->timeout = graph->timeout;
	job->buf_index = vb->index;
	job->scenario = execute_params->dvfs_infos.scenario;

	process_cmd.c.process.oid = graph->id;
	process_cmd.c.process.fid = job->id;
	process_cmd.c.process.n_param = execute_params->dev_buf_size;
	process_cmd.c.process.priority = execute_params->priority;
	process_cmd.payload = (u32)ctx->pb_payload[vb->index].dva;
	process_cmd.length = sizeof(struct vps_param) * process_cmd.c.process.n_param;

	if (vps_debug_get_level() == VPS_LOG_DBG)
		vps_print_param((struct vps_param *)ctx->pb_payload[vb->index].kva,
				execute_params->dev_buf_size);

	msgid_info.cmd = COMMAND_PROCESS;
	msgid_info.gid = execute_params->graph_id;
	msgid_info.jid = job->id;
	msgid_info.data = (void *)ctx;

	if (!IS_ERR_OR_NULL(&ctx->pb_payload[vb->index]))
		vps_dma_sync(&ctx->pb_payload[vb->index]);

	memcpy(&job->cmd, &process_cmd, sizeof(struct command));

	queued_job_cnt = vps_job_count(jobmgr, JOB_STATE_QUEUED);

	vps_dbg("oid(0x%x) jid(%d) priority(%d) n_param(%d) timeout(%d) queued_job(%d)\n",
		process_cmd.c.process.oid, process_cmd.c.process.fid, execute_params->priority,
		process_cmd.c.process.n_param, job->timeout, queued_job_cnt);

	if (queued_job_cnt < VPS_FW_QUEUE_MAX) {
		ret = vps->interface_ops->send_process(vps, job, &msgid_info);
		if (ret)
			goto err;

		vps_job_trans(jobmgr, job, JOB_STATE_QUEUED);
	} else {
		vps_warn("job queue is full(max:%d). putting job into the wait queue\n",
			 VPS_FW_QUEUE_MAX);
		vps_job_trans(jobmgr, job, JOB_STATE_WAIT);
	}

	vps_job_unlock(jobmgr);

	vps_profile_end(execute_params->graph_id, PROFILE_TYPE_DRIVER_BUF_QUEUE);

	return;

err:
	vps_job_unlock(jobmgr);
graph_err:
	vps_buffer_done(ctx, vb->index, VB2_BUF_STATE_ERROR);
	vps_profile_end(execute_params->graph_id, PROFILE_TYPE_DRIVER_BUF_QUEUE);
}

static void vps_vb2_lock(struct vb2_queue *vq)
{
	struct vps_ctx *ctx = vb2_get_drv_priv(vq);

	vps_dbg("\n");
	mutex_lock(&ctx->vps_dev->lock);
}

static void vps_vb2_unlock(struct vb2_queue *vq)
{
	struct vps_ctx *ctx = vb2_get_drv_priv(vq);

	vps_dbg("\n");
	mutex_unlock(&ctx->vps_dev->lock);
}

static int vps_vb2_start_streaming(struct vb2_queue *vq, unsigned int count)
{
	struct vps_ctx *ctx = vb2_get_drv_priv(vq);

	vps_dbg("\n");
	set_bit(VPS_CTX_STREAMING, &ctx->flags);

	return 0;
}

static void vps_vb2_stop_streaming(struct vb2_queue *vq)
{
	struct vps_ctx *ctx = vb2_get_drv_priv(vq);
	int ret;

	vps_dbg("\n");
	ret = vps_ctx_stop_req(ctx);
	if (ret < 0)
		dev_err(ctx->vps_dev->dev, "wait timeout\n");

	clear_bit(VPS_CTX_STREAMING, &ctx->flags);
}

static const struct vb2_ops vps_vb2_ops = {
	.queue_setup = vps_vb2_queue_setup,
	.buf_prepare = vps_vb2_buf_prepare,
	.buf_finish = vps_vb2_buf_finish,
	.buf_queue = vps_vb2_buf_queue,
	.wait_finish = vps_vb2_lock,
	.wait_prepare = vps_vb2_unlock,
	.start_streaming = vps_vb2_start_streaming,
	.stop_streaming = vps_vb2_stop_streaming,
};

static int vps_queue_init(void *priv, struct vb2_queue *vbq)
{
	struct vps_ctx *ctx = priv;
	int ret;

	vbq->type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	vbq->io_modes = VB2_MMAP | VB2_USERPTR | VB2_DMABUF;
	vbq->ops = &vps_vb2_ops;
	vbq->mem_ops = &vb2_dma_sg_memops;
	vbq->drv_priv = ctx;
	vbq->buf_struct_size = (unsigned int)sizeof(struct vps_vb2_buf);
	vbq->timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_COPY;

	ret = vb2_queue_init(vbq);
	if (ret)
		vps_err("%s failed(%d)\n", __func__, ret);

	return ret;
}

static struct vps_ctx *vps_ctx_open(struct file *file, struct vps_dev *vps)
{
	struct vps_ctx *ctx;
	struct vb2_queue *vbq;
	int ret = 0;

	ctx = vzalloc(sizeof(struct vps_ctx));
	if (!ctx)
		goto err_ctx_alloc;

	vbq = vzalloc(sizeof(struct vb2_queue));
	if (!vbq)
		goto err_vbq_alloc;

	ret = vps_queue_init(ctx, vbq);
	if (ret) {
		vps_err("failed to init queue\n");
		goto err_queue_alloc;
	}

	/* Default format */
	ctx->graphmgr.graph_cfg.graph_fmt = &graph_fmt[0];
	ctx->vps_dev = vps;
	ctx->vbq = vbq;

	v4l2_fh_init(&ctx->fh, vps->vfd);
	pkv_v4l2_fh_add(&ctx->fh, file);

	return ctx;

err_queue_alloc:
	vfree(vbq);
err_vbq_alloc:
	vfree(ctx);
err_ctx_alloc:
	return NULL;
}

static void vps_ctx_close(struct file *file, struct vps_ctx *ctx)
{
	vb2_queue_release(ctx->vbq);

	pkv_v4l2_fh_del(&ctx->fh, file);
	v4l2_fh_exit(&ctx->fh);

	vfree(ctx->vbq);
	ctx->vbq = NULL;

	vfree(ctx);
}

static int vps_wait_boot_completion(void __iomem *addr, const u32 expected)
{
	u32 val;
	int ret;

	/* readl_poll_timeout returns 0 on success, -ETIMEDOUT on timeout */
	ret = readl_poll_timeout(addr, val, val == expected, WAIT_DELAY_US,
				 USEC_PER_MSEC * VCPU_BOOT_TIMEOUT_MS);
	if (ret)
		vps_err("VCPU boot timeout, current boot status=0x%X\n", val);

	vps_info("VCPU boot done\n");

	return ret;
}

static int vps_open(struct file *file)
{
	struct vps_dev *vps = video_drvdata(file);
	struct vps_ctx *ctx = NULL;
	struct vps_hw *vps_hw;
	int ret = 0;

	if (atomic_cmpxchg(&vps->refcount, 0, 1)) {
		vps_err("failed to open vps device. device is already in use\n");
		return -EBUSY;
	}

	vps_info("\n");

	ret = vps_power(vps, true);
	if (ret) {
		vps_err("failed to enable vps power(ret:%d)\n", ret);
		goto err_vps_power;
	}

#if IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
	vps_info("VPS_BUILD_TIME: %s\n", VPS_BUILD_TIME);
#endif
	ctx = vps_ctx_open(file, vps);
	if (!ctx) {
		dev_err(vps->dev, "no memory for open context\n");
		goto err_ctx_open;
	}

	vps_set_global_ctx(ctx);

	init_waitqueue_head(&ctx->wait);

	vps_hw = vps_hw_init(vps->dev);
	if (!vps_hw) {
		vps_err("failed to init vps hw(%d)", ret);
		goto err_vps_hw_init;
	}

	vps_hw->vps_mem = vps->vps_mem;
	vps_hw->pmio = vps->pmio;
	vps_hw->regs_base = vps->regs_base[VCPU_REG_BASE];

	vps->vps_hw = vps_hw;

	ret = vps_hw_power_up(vps->vps_hw);
	if (ret) {
		vps_err("failed to power up vps hw(%d)", ret);
		goto err_vps_hw_power_up;
	}

	vps->state = 0UL;

	ret = vps->interface_ops->open(vps, ctx);
	if (ret) {
		vps_err("Failed to open interface(ret:%d)\n", ret);
		vps_debug_dump_regs(vps->regs_base[MBOX_HEADER], MAILBOX_DUMP_SIZE);
		vps_dump("FW debug status\n");
		vps_debug_dump_regs(vps->regs_base[FW_DEBUG], MAILBOX_DUMP_SIZE);
		vps_hw_dump_all_regs(vps->regs_base);
		VPS_EXPIRE_WATCHDOG("Failed to open VPS interface\n");
	}

	ret = vps_wait_boot_completion(vps->regs_base[FW_DEBUG], VCPU_BOOT_DONE);
	if (ret) {
		vps_err("Failed to wait for VCPU boot completion(ret:%d)", ret);
		vps_debug_dump_regs(vps->regs_base[MBOX_HEADER], MAILBOX_DUMP_SIZE);
		vps_dump("FW debug status\n");
		vps_debug_dump_regs(vps->regs_base[FW_DEBUG], MAILBOX_DUMP_SIZE);
		vps_hw_dump_all_regs(vps->regs_base);
		VPS_EXPIRE_WATCHDOG("Failed to boot VCPU\n");
	}

	vps_profile_init();

	vps_dvfs_start(&vps->dvfs_ctrl);
	vps_dvfs_queue_dwork(&vps->dvfs_ctrl);

	if (vps->stm_ops)
		vps->stm_ops->stm_enable_capture(vps);

	vps_info("open ref count = %d\n", atomic_read(&vps->refcount));

	return 0;

err_vps_hw_power_up:
	vps_hw_power_down(vps->vps_hw);
err_vps_hw_init:
	vps_ctx_close(file, ctx);
err_ctx_open:
err_vps_power:
	vps_power(vps, false);

	atomic_set(&vps->refcount, 0);

	return ret;
}

static void vps_clear_boot_status(void __iomem *addr)
{
	writel(0x0, addr);
}

static int vps_release(struct file *file)
{
	struct vps_ctx *ctx = fh_to_vps_ctx(file_to_v4l2_fh(file));
	struct vps_dev *vps = ctx->vps_dev;
	struct vps_graphmgr *graphmgr = &ctx->graphmgr;
	struct vps_dvfs_ctrl *dvfs_ctrl;
	int count, ret = 0;

	vps_info("\n");

	if (check_null(graphmgr))
		return -EINVAL;

	count = ctx->buf_count;
	dvfs_ctrl = &vps->dvfs_ctrl;

	if (test_bit(VPS_DEV_RUN, &vps->state)) {
		dev_err(vps->dev, "%s, vps is still DEV_RUN\n", __func__);
		vps_suspend(vps->dev);
	}

	set_bit(VPS_CTX_CLOSE, &ctx->flags);

	del_timer_sync(&vps->timer);

	vps_dvfs_stop(&vps->dvfs_ctrl);

	ret = vps->interface_ops->close(vps, ctx);
	if (ret)
		vps_err("fail(%d) in vps_interface_close\n", ret);

	if (vps->stm_ops)
		vps->stm_ops->stm_disable_capture(vps);

	set_bit(VPS_DEV_OFF, &vps->state);

	ret = vps_power_down_cmd();
	if (ret)
		vps_err("failed to send power down cmd to vCPU(%d)\n", ret);

	vps_clear_boot_status(vps->regs_base[FW_DEBUG]);

	vps_hw_power_down(vps->vps_hw);

	vps_hw_unload_casip(vps->vps_hw);
	vps_hw_unload_vcpu(vps->vps_hw);

	vps_hw_deinit(vps->vps_hw);
	vps->vps_hw = NULL;

	if (test_bit(VPS_CTX_REQBUFS, &ctx->flags))
		vps_dma_buf_unmap_all(ctx);

	clear_bit(VPS_CTX_REQBUFS, &ctx->flags);

	vps_graph_clear(graphmgr);

	for (int i = 0; i < count; i++)
		vps_free_heap(&ctx->pb_payload[i]);

	vfree(ctx->pb_payload);

	vps_ctx_close(file, ctx);

	atomic_set(&vps->refcount, 0);

	ret = vps_power(vps, false);
	if (ret) {
		vps_err("failed to enable vps power(ret:%d)\n", ret);
		return ret;
	}

	return 0;
}

static const struct v4l2_file_operations vps_v4l2_fops = {
	.owner = THIS_MODULE,
	.open		= vps_open,
	.release	= vps_release,
	.unlocked_ioctl = video_ioctl2,
};

IS_TIMER_FUNC(vps_watchdog)
{
	struct vps_dev *vps = from_timer(vps, (struct timer_list *)data, timer);

	vps_info("\n");

	if (!test_bit(VPS_DEV_RUN, &vps->state)) {
		vps_err("vps is not running\n");
		return;
	}

	vps_debug_dump_regs(vps->regs_base[MBOX_HEADER], MAILBOX_DUMP_SIZE);
	vps_dump("fw debug status\n");
	vps_debug_dump_regs(vps->regs_base[FW_DEBUG], MAILBOX_DUMP_SIZE);
	vps_hw_dump_all_regs(vps->regs_base);

	VPS_EXPIRE_WATCHDOG("VCPU no response for %d ms\n", VPS_TIMEOUT);
}

static void vps_unregister_device(struct vps_dev *vps)
{
	vps_dbg("\n");
	video_unregister_device(vps->vfd);
	v4l2_device_unregister(&vps->v4l2_dev);
}

static int vps_register_device(struct vps_dev *vps)
{
	struct v4l2_device *v4l2_dev = &vps->v4l2_dev;
	struct device *dev = vps->dev;
	struct video_device *vfd;
	int ret = 0;

	scnprintf(v4l2_dev->name, sizeof(v4l2_dev->name), "%s", VPS_MODULE_NAME);

	ret = v4l2_device_register(dev, v4l2_dev);
	if (ret) {
		dev_err(vps->dev, "failed to register v4l2 device\n");
		return ret;
	}

	vfd = video_device_alloc();
	if (!vfd) {
		dev_err(vps->dev, "failed to allocate video device\n");
		goto err_dev_alloc;
	}

	vfd->fops	= &vps_v4l2_fops;
	vfd->ioctl_ops	= &vps_v4l2_ioctl_ops;
	vfd->release = video_device_release;
	vfd->lock	= &vps->lock;
	vfd->vfl_dir = VFL_DIR_M2M;
	vfd->v4l2_dev = v4l2_dev;
	vfd->device_caps = V4L2_CAP_STREAMING | V4L2_CAP_VIDEO_CAPTURE_MPLANE |
						V4L2_CAP_VIDEO_OUTPUT_MPLANE;
	scnprintf(vfd->name, sizeof(vfd->name), "%s", VPS_MODULE_NAME);

	video_set_drvdata(vfd, vps);
	vps->vfd = vfd;

	ret = video_register_device(vfd, VFL_TYPE_PABLO,
				EXYNOS_VIDEONODE_CAMERAPP(CAMERAPP_VIDEONODE_VPS));
	if (ret) {
		dev_err(vps->dev, "failed to register video device(%d)\n",
			EXYNOS_VIDEONODE_CAMERAPP(CAMERAPP_VIDEONODE_VPS));
		goto err_dev;
	}

	dev_info(vps->dev, "video node register: %d\n",
		EXYNOS_VIDEONODE_CAMERAPP(CAMERAPP_VIDEONODE_VPS));

	return 0;

err_dev:
	video_device_release(vfd);
err_dev_alloc:
	v4l2_device_unregister(v4l2_dev);

	return ret;
}

PKV_IOMMU_DEFINE_FAULT_HANDLER(vps_sysmmu_fault_handler)
{
	struct vps_dev *vps = pkv_iommu_get_drvdata();
	unsigned long addr = pkv_iommu_get_addr();
	struct vps_ctx *ctx = vps_get_global_ctx();
	struct vb2_queue *vbq = ctx->vbq;
	struct vb2_buffer *vb;
	struct vb2_v4l2_buffer *vb2_v4l2_buf;
	struct vps_vb2_buf *vbuf;
	struct vps_graphmgr *graphmgr;
	struct vps_graph *graph;
	struct vps_dma_buf *vps_dbuf;
	struct vps_param *params;
	int i, j;

	vps_dump("System MMU fault called for IOVA %#lx\n", addr);

	if (IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)) {
		vps_hw_dump_all_regs(vps->regs_base);

		return 0;
	}

	for (i = 0; i < ctx->buf_count; i++) {
		vb = vbq->bufs[i];
		vb2_v4l2_buf = to_vb2_v4l2_buffer(vb);
		vbuf = vb_to_vps_vb2_buf(vb2_v4l2_buf);
		if (!vbuf->vps_dbuf_exec)
			continue;

		vps_dump("vps_param info. buf_index(%d) buf_count(%d)\n", i, ctx->buf_count);
		params = (struct vps_param *)ctx->pb_payload[i].kva;
		vps_print_param(params, vbuf->num_exec_params);

		vps_dump("dma_buf struct info for execute params\n");
		for (j = 0; j < vbuf->num_exec_params; j++) {
			vps_dbuf = &vbuf->vps_dbuf_exec[j];
			if (!vps_dbuf->dmabuf)
				continue;
			vps_dump("[%d] dva(%pad) kva(0x%pK) size(0x%zx)\n", j, &vps_dbuf->dva,
				 (void *)vps_dbuf->kva, vps_dbuf->dmabuf->size);
		}
	}

	graphmgr = &ctx->graphmgr;
	while (vps_graph_count(graphmgr)) {
		graph = vps_graph_peek(graphmgr);

		vps_dump("vps_param info. graph_id(%d)\n", graph->id);
		vps_print_param((struct vps_param *)graph->pb_payload.kva, graph->n_loaded_param);

		vps_dump("dma_buf struct info for load params\n");
		for (i = 0; i < VPS_LOAD_BUF_MAX; i++) {
			vps_dbuf = &graph->vps_dbuf_load[i];
			if (!vps_dbuf->dmabuf)
				continue;
			vps_dump("[%d] dva(%pad) kva(0x%pK) size(0x%zx) type(%s)\n", i,
				 &vps_dbuf->dva, (void *)vps_dbuf->kva, vps_dbuf->dmabuf->size,
				 load_buf_type_str[i]);
		}
		vps_graph_del(graphmgr, graph->id);
	}

	vps_debug_dump_regs(vps->regs_base[MBOX_HEADER], MAILBOX_DUMP_SIZE);
	vps_dump("fw debug status\n");
	vps_debug_dump_regs(vps->regs_base[FW_DEBUG], MAILBOX_DUMP_SIZE);
	vps_hw_dump_all_regs(vps->regs_base);

	VPS_EXPIRE_WATCHDOG("SYSMMU FAULT\n");

	return 0;
}

static int vps_suspend(struct device *dev)
{
	struct vps_dev *vps = dev_get_drvdata(dev);
	int ret;

	vps_dbg("\n");
	set_bit(VPS_DEV_SUSPEND, &vps->state);

	ret = wait_event_timeout(vps->wait, !test_bit(VPS_DEV_RUN, &vps->state), VPS_TIMEOUT * 50);
	if (ret == 0)
		dev_err(vps->dev, "wait timeout\n");

	return 0;
}

static int vps_resume(struct device *dev)
{
	struct vps_dev *vps = dev_get_drvdata(dev);

	vps_dbg("\n");
	clear_bit(VPS_DEV_SUSPEND, &vps->state);

	return 0;
}

static int vps_runtime_resume(struct device *dev)
{
	struct vps_dev *vps = dev_get_drvdata(dev);
	int ret;

	vps_info("\n");

	ret = vps_clk_enable(vps);
	if (ret) {
		vps_err("failed to enable vps clk(ret:%d)\n", ret);
		return ret;
	}

	vps_dvfs_add(&vps->dvfs_ctrl, VPS_DVFS_SN_BOOT);

	return 0;
}

static int vps_runtime_suspend(struct device *dev)
{
	struct vps_dev *vps = dev_get_drvdata(dev);

	vps_info("\n");

	vps_dvfs_remove(&vps->dvfs_ctrl, VPS_DVFS_SN_BOOT);

	vps_clk_disable(vps);

	return 0;
}

static const struct dev_pm_ops vps_pm_ops = { SET_SYSTEM_SLEEP_PM_OPS(vps_suspend, vps_resume)
		SET_RUNTIME_PM_OPS(vps_runtime_suspend, vps_runtime_resume, NULL) };

static int vps_pmio_init(struct vps_dev *vps)
{
	struct pmio_config *cfg = &vps->pmio_config;

	vps_info("\n");

	cfg->mmio_base = vps->regs_base[VCPU_REG_BASE];
	cfg->phys_base = vps->regs_rsc->start;
	vps_hw_init_pmio_config(cfg);

	vps->pmio = pmio_init(NULL, NULL, cfg);
	if (IS_ERR(vps->pmio)) {
		dev_err(vps->dev, "failed to init VPS PMIO: %ld", PTR_ERR(vps->pmio));
		return -ENOMEM;
	}

	return 0;
}

static void vps_pmio_deinit(struct vps_dev *vps)
{
	struct pablo_mmio *pmio = vps->pmio;
	pmio_exit(pmio);
}

static int of_get_irq_count(struct device_node *dev)
{
	struct of_phandle_args irq;
	int nr = 0;

	while (of_irq_parse_one(dev, nr, &irq) == 0)
		nr++;

	return nr;
}

static int vps_platform_get_irq(struct platform_device *pdev, struct vps_dev *vps)
{
	int i, irq = 0;

	vps->irq_num = of_get_irq_count(pdev->dev.of_node);

	if (vps->irq_num > VPS_IRQ_MAX) {
		probe_err("the VPS IRQ num(%d) from the DTS exceeds the max(%d).",
				vps->irq_num,  VPS_IRQ_MAX);
		irq = -EINVAL;
		goto p_err;
	}

	for (i = 0; i < vps->irq_num; i++) {
		irq = platform_get_irq(pdev, i);
		if (irq < 0) {
			probe_err("fail(%d) in platform_get_irq(%d)\n", irq, i);
			irq = -EINVAL;
			goto p_err;
		}
		vps->irq[i] = irq;
	}

	vps_info("[VPS] irq : %u\n", vps->irq_num);

p_err:
	return irq;
}

static int vps_ioremap(struct platform_device *pdev, struct vps_dev *vps)
{
	struct resource *rsc;
	int ret = 0;

	for (int i = VCPU_REG_BASE; i < VPS_REG_MAX; i++) {
		rsc = platform_get_resource_byname(pdev, IORESOURCE_MEM, vps_regs_name[i]);
		if (i == VCPU_REG_BASE)
			vps->regs_rsc = rsc;
		vps->regs_base[i] = devm_ioremap(&pdev->dev, rsc->start, resource_size(rsc));

		if (IS_ERR_OR_NULL(vps->regs_base[i])) {
			dev_err(&pdev->dev, "Failed to ioremap for npe regs_base\n");
			ret = -ENOMEM;
			return ret;
		}

		vps_info("%s regs = %p(0x%lx), regs = %llx(size:%llx)\n", vps_regs_name[i],
			 vps->regs_base[i], vmalloc_to_pfn(vps->regs_base[i]) << PAGE_SHIFT,
			 rsc->start, resource_size(rsc));
	}

	vps->regs_base[MBOX_SFR] = vps->regs_base[VCPU_REG_BASE] + vps_hw_get_mbox_sfr();
	vps->regs_base[MBOX_HEADER] = vps->regs_base[VCPU_REG_BASE] + vps_hw_get_mbox_hdr();
	vps->regs_base[FW_DEBUG] = vps->regs_base[VCPU_REG_BASE] + vps_hw_get_fw_debug();
	if (vps->version < VCPU_BOOT_FROM_DRAM_MIN_VER)
		vps->regs_base[MBOX_BUF] = vps->regs_base[VCPU_REG_BASE] + VCPU_SRAM_MBOX_OFFSET;

	vps_info("mbox_sfr = %p, mbox_header = %p, mbox_buf = %p\n", vps->regs_base[MBOX_SFR],
		 vps->regs_base[MBOX_HEADER], vps->regs_base[MBOX_BUF]);

	return ret;
}

static void vps_iounmap(struct platform_device *pdev, struct vps_dev *vps)
{
	int i;

	for (i = 0; i < VPS_REG_MAX; i++)
		devm_iounmap(&pdev->dev, vps->regs_base[i]);
}

static int vps_clk_get(struct vps_dev *vps)
{
	vps->vps_clk = devm_clk_get(vps->dev, "GATE_VPS_QCH");
	if (IS_ERR_OR_NULL(vps->vps_clk) && !IS_ENABLED(CONFIG_PABLO_KUNIT_TEST) &&
	    !IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)) {
		vps_err("failed to get VPS block clk\n");
		return -EINVAL;
	}

	vps->npe_clk = devm_clk_get(vps->dev, "GATE_NPE_QCH");
	if (IS_ERR_OR_NULL(vps->npe_clk) && !IS_ENABLED(CONFIG_PABLO_KUNIT_TEST) &&
	    !IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)) {
		vps_err("failed to get NPE block clk\n");
		return -EINVAL;
	}

	return 0;
}

static int vps_probe(struct platform_device *pdev)
{
	struct device *dev;
	struct vps_dev *vps;
	struct device_node *np;
	int ret = 0;

	dev = &pdev->dev;

	vps_debug_init(dev);

	vps_info("\n");

	vps = devm_kzalloc(dev, sizeof(struct vps_dev), GFP_KERNEL);
	if (IS_ERR_OR_NULL(vps)) {
		vps_err("failed to alloc vps_dev\n");
		ret = -ENOMEM;
		goto err_alloc_vps;
	}

	vps->version = vps_hw_get_ver();
	vps->dev = dev;
	np = vps->dev->of_node;
	vps->interface_ops = &vps_interface_ops;

	mutex_init(&vps->lock);

	device_init_wakeup(dev, true);

	init_waitqueue_head(&vps->wait);
	init_waitqueue_head(&vps->ctrls_wait);

	dev_set_drvdata(dev, vps);
	platform_set_drvdata(pdev, vps);

	atomic_set(&vps->refcount, 0);

	ret = vps_ioremap(pdev, vps);
	if (ret) {
		dev_err(dev, "failed to map reg address (ret:%d)\n", ret);
		goto err_ioremap;
	}

	ret = vps_platform_get_irq(pdev, vps);
	if (!ret) {
		dev_err(dev, "failed to get VPS IRQ (count:%d)\n", ret);
		ret = ENOMEM;
		goto err_get_irq_res;
	}

	ret = vps_dvfs_init(&vps->dvfs_ctrl, np, mbx_ipc_put_freq);
	if (ret) {
		dev_err(dev, "failed to init dvfs (ret:%d)\n", ret);
		ret = ENOMEM;
		goto err_dvfs_init;
	}

	timer_setup(&vps->timer, (void (*)(struct timer_list *))vps_watchdog, 0);

	pm_runtime_enable(&pdev->dev);

	ret = vps_clk_get(vps);
	if (ret) {
		dev_err(&pdev->dev, "failed to get clk(ret:%d)\n", ret);
		goto err_clk_get;
	}

	ret = vps->interface_ops->probe(vps);
	if (ret) {
		dev_err(dev, "fail(%d) in vps_interface_probe\n", ret);
		goto err_vps_probe_interface;
	}

	ret = vps_register_device(vps);
	if (ret) {
		dev_err(dev, "failed to register device\n");
		goto err_reg_dev;
	}

	ret = pkv_iommu_register_fault_handler(dev, vps_sysmmu_fault_handler, vps);

	if (ret)
		dev_err(dev, "failed to register sysmmu fault handler(%d)\n", ret);

	vps->vps_mem = vps_mem_init(pdev);
	if (IS_ERR(vps->vps_mem)) {
		ret = PTR_ERR(vps->vps_mem);
		vps_err("failed to init vps_mem(%d)", ret);
		goto err_mem_init;
	}

	ret = vps_pmio_init(vps);
	if (ret) {
		dev_err(dev, "%s: vps pmio initialization failed", __func__);
		goto err_pmio_init;
	}

	ret = vps_job_init(&vps->jobmgr, vps_cancel_job_work);
	if (ret) {
		dev_err(dev, "%s: vps job initialization failed", __func__);
		goto err_job_init;
	}

	/* TODO: adding warm boot from warm booting scenario */
	vps->fw_cold_boot = true;
	vps->sys_ops = &vps_sys_ops;

	vps_stm_init(vps);
	if (vps->stm_ops)
		vps->stm_ops->stm_probe(vps);

	dev_info(dev, "Driver probed successfully(version: %08x)\n", vps->version);

	return 0;

err_job_init:
err_pmio_init:
	vps_pmio_deinit(vps);
err_mem_init:
	vps_unregister_device(vps);
err_reg_dev:
	vps->interface_ops->remove(vps);
err_vps_probe_interface:
err_clk_get:
	pm_runtime_disable(dev);
	del_timer_sync(&vps->timer);
err_dvfs_init:
err_get_irq_res:
err_ioremap:
	vps_iounmap(pdev, vps);
err_alloc_vps:
	devm_kfree(dev, vps);

	return ret;
}

PKV_DEFINE_PLATFORM_DRIVER_REMOVE(vps_remove)
{
	struct vps_dev *vps = platform_get_drvdata(pdev);
	struct device *dev = &pdev->dev;
	int ret;

	vps_dbg("\n");

	vps_pmio_deinit(vps);

	vps_mem_deinit(vps->vps_mem);
	vps->vps_mem = NULL;

	pkv_iommu_unregister_fault_handler(dev, vps);

	vps_job_deinit(&vps->jobmgr);

	pm_runtime_disable(vps->dev);

	del_timer_sync(&vps->timer);

	vps_unregister_device(vps);

	ret = vps->interface_ops->remove(vps);
	if (ret)
		dev_err(dev, "fail(%d) in vps_interface_remove\n", ret);

	vps_iounmap(pdev, vps);

	device_init_wakeup(vps->dev, false);

	if (vps->stm_ops)
		vps->stm_ops->stm_release(vps);

	devm_kfree(dev, vps);

	pkv_platform_driver_remove_return;
}

static void vps_shutdown(struct platform_device *pdev)
{
	struct vps_dev *vps = platform_get_drvdata(pdev);

	vps_dbg("\n");
	set_bit(VPS_DEV_SUSPEND, &vps->state);

	wait_event(vps->wait, !test_bit(VPS_DEV_RUN, &vps->state));
}

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
static struct pkt_vps_ops vps_ops = {
	.v4l2_querycap = vps_v4l2_querycap,
	.v4l2_g_fmt_mplane = vps_v4l2_g_fmt_mplane,
	.v4l2_try_fmt_mplane = vps_v4l2_try_fmt_mplane,
	.v4l2_s_fmt_mplane = vps_v4l2_s_fmt_mplane,
	.v4l2_reqbufs = vps_v4l2_reqbufs,
	.v4l2_querybuf = vps_v4l2_querybuf,
	.vb2_qbuf = vps_check_vb2_qbuf,
	.v4l2_qbuf = vps_v4l2_qbuf,
	.v4l2_dqbuf = vps_v4l2_dqbuf,
	.v4l2_streamon = vps_v4l2_streamon,
	.v4l2_streamoff = vps_v4l2_streamoff,
	.v4l2_s_ext_ctrls = vps_v4l2_s_ext_ctrls,
	.vb2_queue_setup = vps_vb2_queue_setup,
	.vb2_buf_prepare = vps_vb2_buf_prepare,
	.vb2_buf_finish = vps_vb2_buf_finish,
	.vb2_buf_queue = vps_vb2_buf_queue,
	.vb2_lock = vps_vb2_lock,
	.vb2_unlock = vps_vb2_unlock,
	.vb2_start_streaming = vps_vb2_start_streaming,
	.vb2_stop_streaming = vps_vb2_stop_streaming,
	.power_down_cmd = vps_power_down_cmd,
	.set_global_ctx = vps_set_global_ctx,
	.get_global_ctx = vps_get_global_ctx,
	.find_format = vps_find_format,
	.ctx_stop_req = vps_ctx_stop_req,
	.pmio_init = vps_pmio_init,
	.pmio_deinit = vps_pmio_deinit,
	.clk_enable = vps_clk_enable,
	.clk_disable = vps_clk_disable,
	.power = vps_power,
	.dma_buf_unmap_all = vps_dma_buf_unmap_all,
	.set_params = vps_set_params,
	.print_param = vps_print_param,
	.map_npe_body = vps_map_npe_body,
	.sysmmu_fault_handler = vps_sysmmu_fault_handler,
	.shutdown = vps_shutdown,
	.suspend = vps_suspend,
	.resume = vps_resume,
	.runtime_resume = vps_runtime_resume,
	.runtime_suspend = vps_runtime_suspend,
	.cancel_job_work = vps_cancel_job_work,
	.clk_get = vps_clk_get,
	.platform_get_irq = vps_platform_get_irq,
	.watchdog = vps_watchdog,
	.ctx_open = vps_ctx_open,
	.ctx_close = vps_ctx_close,
	.register_device = vps_register_device,
	.unregister_device = vps_unregister_device,
};

struct pkt_vps_ops *pablo_kunit_get_vps(void)
{
	return &vps_ops;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_vps);
#endif

static const struct of_device_id exynos_vps_match[] = {
	{
		.compatible = "samsung,exynos-vps",
	},
	{},
};
MODULE_DEVICE_TABLE(of, exynos_vps_match);

static struct platform_driver vps_driver = {
	.probe		= vps_probe,
	.remove		= vps_remove,
	.shutdown	= vps_shutdown,
	.driver = {
		.name	= VPS_MODULE_NAME,
		.owner	= THIS_MODULE,
		.pm	= &vps_pm_ops,
		.of_match_table = of_match_ptr(exynos_vps_match),
	}
};
builtin_platform_driver(vps_driver);

MODULE_AUTHOR("SamsungLSI Camera");
MODULE_DESCRIPTION("EXYNOS CameraPP VPS driver");
PKV_MODULE_IMPORT_NS(DMA_BUF);
MODULE_LICENSE("GPL");

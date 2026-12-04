/*
 * drivers/media/platform/exynos/mfc/mfc_core_reg_api_otf.c
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/delay.h>

#include "mfc_core_reg_api.h"

void mfc_core_otf_set_frame_addr(struct mfc_core *core, struct mfc_ctx *ctx,
		int num_planes, int last_frame)
{
	struct _otf_handle *handle = ctx->otf_handle;
	struct _otf_buf_addr *buf_addr = &handle->otf_buf_addr;
	int index = handle->otf_buf_index;
	dma_addr_t addr = 0;
	int i;

	for (i = 0; i < num_planes; i++) {
		if (last_frame == 0)
			addr = buf_addr->otf_daddr[index][i];
		mfc_ctx_debug(2, "[OTF][FRAME] set frame buffer[%d], 0x%08llx)\n",
				i, addr);
		MFC_CORE_DMA_WRITEL(addr, MFC_REG_E_SOURCE_FIRST_ADDR + (i * 4));
	}
}

void mfc_core_otf_set_stream_size(struct mfc_core *core, struct mfc_ctx *ctx,
		unsigned int size)
{
	struct _otf_handle *handle = ctx->otf_handle;
	struct _otf_debug *debug = &handle->otf_debug;
	struct mfc_special_buf *buf;

	mfc_ctx_debug(2, "[OTF] set stream buffer full size, %u\n", size);
	MFC_CORE_WRITEL(size, MFC_REG_E_STREAM_BUFFER_SIZE);

	if (core->dev->debugfs.otf_dump && !ctx->is_drm) {
		buf = &debug->stream_buf[debug->frame_cnt];
		mfc_ctx_debug(2, "[OTF] set stream addr for debugging\n");
		mfc_ctx_debug(2, "[OTF][STREAM] buf[%d] daddr: 0x%08llx\n",
				debug->frame_cnt, buf->daddr);
		MFC_CORE_DMA_WRITEL(buf->daddr, MFC_REG_E_STREAM_BUFFER_ADDR);
	}
}

void mfc_core_otf_set_hwfc_index(struct mfc_core *core, struct mfc_ctx *ctx,
		int index)
{
	mfc_ctx_debug(2, "[OTF] set hwfc index, %d\n", index);
	HWFC_WRITEL(index);
}

void mfc_core_otf_set_votf_index(struct mfc_core *core, struct mfc_ctx *ctx,
		int index)
{
	mfc_ctx_debug(2, "[OTF] set vOTF index, %d\n", index);
	MFC_CORE_WRITEL(index, MFC_REG_E_SOURCE_VOTF_BUF_INDEX);
}



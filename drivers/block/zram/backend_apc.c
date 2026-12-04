// SPDX-License-Identifier: GPL-2.0-or-later

#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/bio.h>
#include <linux/blkdev.h>

#include "backend_apc.h"
#include "zram_drv.h"
#include "../../soc/samsung/apc/apc_drv.h"

static int apc_compress_async(struct page *page, u32 index, void *priv)
{
	return apc_encode(page, index, priv);
}

static int apc_decompress(struct zcomp_params *params, struct zcomp_ctx *ctx,
				struct zcomp_req *req)
{
	return apc_decode((void *)req->src, req->dst, req->src_len);
}

static int apc_create_ctx(struct zcomp_params *params, struct zcomp_ctx *ctx)
{
	return 0;
}

static void apc_destroy_ctx(struct zcomp_ctx *ctx)
{
}

static int apc_setup_params(struct zcomp_params *params)
{
	struct zram *zram = params->drv_data;

	if (apc_register_callback(params->cb_fn))
		return -EINVAL;

	/* Remove BLK_FEAT_SYNCHRONOUS for asynchronous swap operations. */
	zram->disk->queue->limits.features &= ~BLK_FEAT_SYNCHRONOUS;
	return 0;
}

static void apc_release_params(struct zcomp_params *params)
{
	struct zram *zram = params->drv_data;

	/* Restore BLK_FEAT_SYNCHRONOUS. */
	zram->disk->queue->limits.features |= BLK_FEAT_SYNCHRONOUS;
}

const struct zcomp_ops backend_apc = {
	.compress_async	= apc_compress_async,
	.decompress	= apc_decompress,
	.create_ctx	= apc_create_ctx,
	.destroy_ctx	= apc_destroy_ctx,
	.setup_params	= apc_setup_params,
	.release_params	= apc_release_params,
	.name		= "apc",
};

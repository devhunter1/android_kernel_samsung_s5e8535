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

#include <linux/mutex.h>

#include "pablo-dummy-buf-ctrl.h"
#include "pablo-internal-subdev-ctrl.h"
#include "pablo-debug.h"

static struct pablo_dummy_buf pdb;

static int pablo_dummy_buf_alloc(struct pablo_dummy_buf *db)
{
	struct pablo_internal_subdev *sd = &db->sd;
	int ret = 0;

	mutex_lock(&db->lock);

	if (test_bit(PABLO_SUBDEV_ALLOC, &sd->state))
		goto exit;

	sd->num_planes = 1;
	sd->num_batch = 1;
	sd->num_buffers = 1;
	sd->bits_per_pixel = 16;
	sd->memory_bitwidth = 16;
	sd->size[0] = ALIGN(DIV_ROUND_UP(sd->width * sd->memory_bitwidth, BITS_PER_BYTE), 32) *
		      sd->height;

	ret = CALL_I_SUBDEV_OPS(sd, alloc, sd);
	if (ret) {
		mserr("failed to alloc(%d)", sd, sd, ret);
		goto err_alloc;
	}

err_alloc:
exit:
	mutex_unlock(&db->lock);
	return ret;
}

static int pablo_dummy_buf_free(struct pablo_dummy_buf *db)
{
	struct pablo_internal_subdev *sd = &db->sd;
	int ret = 0;

	mutex_lock(&db->lock);

	if (!test_bit(PABLO_SUBDEV_ALLOC, &sd->state))
		goto exit;

	ret = CALL_I_SUBDEV_OPS(sd, free, sd);
	if (ret) {
		mserr("failed to free(%d)", sd, sd, ret);
		goto err_free;
	}

err_free:
exit:
	mutex_unlock(&db->lock);
	return ret;
}

static void pablo_dummy_buf_update_size(struct pablo_dummy_buf *db, u32 width, u32 height)
{
	struct pablo_internal_subdev *sd = &db->sd;

	mutex_lock(&db->lock);
	if (width > sd->width)
		sd->width = width;
	if (height > sd->height)
		sd->height = height;
	mutex_unlock(&db->lock);
}

static const struct pablo_dummy_buf_ops dummy_buf_ops = {
	.alloc = pablo_dummy_buf_alloc,
	.free = pablo_dummy_buf_free,
	.update_size = pablo_dummy_buf_update_size,
};

struct pablo_dummy_buf *pablo_dummy_buf_get(void)
{
	return &pdb;
}
EXPORT_SYMBOL_GPL(pablo_dummy_buf_get);

int pablo_dummy_buf_init(struct pablo_dummy_buf *db, struct is_mem *mem, char *name)
{
	mutex_init(&db->lock);
	db->ops = &dummy_buf_ops;
	pablo_internal_subdev_probe(&db->sd, 0, mem, name);

	return 0;
}
EXPORT_SYMBOL_GPL(pablo_dummy_buf_init);

void pablo_dummy_buf_deinit(struct pablo_dummy_buf *db)
{
	mutex_destroy(&db->lock);
}
EXPORT_SYMBOL_GPL(pablo_dummy_buf_deinit);

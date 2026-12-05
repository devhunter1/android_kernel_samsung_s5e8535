// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#define pr_fmt(fmt) "[" KBUILD_MODNAME "] pablo-dmabuf-user: " fmt

#include <linux/module.h>
#include <videodev2_exynos_camera.h>
#if IS_ENABLED(CONFIG_DMABUF_MERGER_CONTAINER)
#include <linux/dma-buf-container.h>
#endif

#include "pablo-dmabuf.h"
#include "is-common-config.h"
#include "pablo-kernel-variant.h"

#define MAX_MERGE_SRC_BUFS 32
int pablo_dmabuf_merge_user(void __user *ptr)
{
	struct pablo_dma_buf_merge __user *updm = ptr;
	int __user *ufds;
	int merged_fd;
	int fds[MAX_MERGE_SRC_BUFS];
	struct dma_buf *merged_dmabuf;
	int ret, count, i;
	unsigned int flags;

	ret = get_user(ufds, &updm->dma_bufs);
	ret |= get_user(flags, &updm->flags);
	ret |= get_user(count, &updm->count);
	if (ret) {
		pr_err("failed to read data from user\n");
		return -EFAULT;
	}

	if (count < 1 || count > MAX_MERGE_SRC_BUFS) {
		pr_err("invalid buffer count %u\n", count);
		return -EINVAL;
	}

	if (copy_from_user(fds, ufds, sizeof(fds[0]) * count)) {
		pr_err("failed to read %u dma_bufs from user\n", count);
		return -EFAULT;
	}

	pr_debug("DMA-BUF merge request - count: %u, flags: %u for\n",
							count, flags);
	for (i = 0; i < count; i++)
		pr_debug("fd[%d]: %d\n", i, fds[i]);

	if (IS_ENABLED(CONFIG_DMABUF_MERGER_CONTAINER)) {
		merged_dmabuf = dmabuf_container_create(fds, count);
	} else if (IS_ENABLED(CONFIG_DMABUF_MERGER_PABLO)) {
		merged_dmabuf = pablo_dmabuf_merge(fds, count, flags);
	} else {
		pr_err("there is no DMA-BUF merger\n");
		merged_dmabuf = ERR_PTR(-ENOTTY);
	}

	if (IS_ERR(merged_dmabuf)) {
		pr_err("failed to merge dmabufs\n");
		return PTR_ERR(merged_dmabuf);
	}

	merged_fd = get_unused_fd_flags(O_CLOEXEC);
	if (merged_fd < 0) {
		pr_err("failed to get merged fd\n");
		ret = merged_fd;
		goto err_get_fd;
	}

	ret = put_user(merged_fd, &updm->dma_buf);
	if (ret) {
		pr_err("failed to store merged fd to user\n");
		goto err_put_user;
	}

	fd_install(merged_fd, merged_dmabuf->file);

	return 0;

err_put_user:
	put_unused_fd(merged_fd);
err_get_fd:
	if (IS_ENABLED(CONFIG_DMABUF_MERGER_CONTAINER))
		dma_buf_put(merged_dmabuf);
	else
		pablo_dmabuf_release_dmabuf(merged_dmabuf);

	return ret;
}
KUNIT_EXPORT_SYMBOL(pablo_dmabuf_merge_user);

int pablo_dmabuf_release_user(void __user *ptr)
{
	struct pablo_dma_buf_release __user *updr = ptr;
	int fd;

	if (get_user(fd, &updr->dma_buf)) {
		pr_err("failed to read data from user\n");
		return -EFAULT;
	}

	pablo_dmabuf_release_fd(fd);

	return 0;
}
KUNIT_EXPORT_SYMBOL(pablo_dmabuf_release_user);

int pablo_dmabuf_ioctl(struct file *filp, unsigned int id, void __user *ptr)
{
	if (id == V4L2_CID_PABLO_DMABUF_MERGE)
		return pablo_dmabuf_merge_user(ptr);
	else if (id == V4L2_CID_PABLO_DMABUF_RELEASE)
		return pablo_dmabuf_release_user(ptr);

	return -ENOTTY;
}
EXPORT_SYMBOL(pablo_dmabuf_ioctl);

MODULE_DESCRIPTION("Samsung EXYNOS SoC Pablo DMA-BUF user module");
MODULE_ALIAS("platform:pablo-dmabuf-user");
PKV_MODULE_IMPORT_NS(DMA_BUF);
MODULE_LICENSE("GPL");

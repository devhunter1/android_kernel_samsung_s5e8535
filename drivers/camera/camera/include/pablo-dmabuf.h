/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef PABLO_DMABUF_H
#define PABLO_DMABUF_H

#include <linux/types.h>
#include <linux/dma-buf.h>

struct pablo_dma_buf_release {
	int dma_buf;
	__u32 reserved[3];
};

#define DMA_HEAP_FLAG_UNCACHED	BIT(0)
struct pablo_dma_buf_merge {
	int *dma_bufs;
	__s32 count;
	__u32 flags;
	__s32 dma_buf;
	__u32 reserved[2];
};

#if !IS_ENABLED(CONFIG_DMABUF_MERGER_CONTAINER)
#define dmabuf_container_create(f, c)	({ ERR_PTR(-EINVAL); })
#endif

#if IS_ENABLED(CONFIG_PABLO_DMABUF)
int pablo_dmabuf_init(struct device *dev);
void pablo_dmabuf_exit(void);
struct dma_buf *pablo_dmabuf_merge(int fds[], int count, unsigned int flags);
void pablo_dmabuf_release_dmabuf(struct dma_buf *dmabuf);
void pablo_dmabuf_release_fd(int fd);
#else
#define pablo_dmabuf_init(d)		({0; })
#define pablo_dmabuf_exit()		do { } while (0)
#define pablo_dmabuf_merge(f, c, g)	({ ERR_PTR(-EINVAL); })
#define pablo_dmabuf_release_dmabuf(d)	do { } while (0)
#define pablo_dmabuf_release_fd(f)	do { } while (0)
#endif

/* for user */
int pablo_dmabuf_ioctl(struct file *filp, unsigned int id, void __user *ptr);
/* for KUnit */
int pablo_dmabuf_merge_user(void __user *ptr);
int pablo_dmabuf_release_user(void __user *ptr);

#endif /* PABLO_DMABUF_H */

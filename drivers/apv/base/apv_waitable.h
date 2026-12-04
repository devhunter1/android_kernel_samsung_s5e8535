/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/base/apv_waitable.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_WAITABLE_H
#define __APV_WAITABLE_H __FILE__

#include <linux/list.h>
#include <asm/atomic.h>
#include <linux/wait.h>
#include <linux/mutex.h>
#include <linux/spinlock.h>

typedef struct apv_waitable {
	/* wait queue */
	wait_queue_head_t wq;
	struct mutex wq_mutex; /* for locking wait_waitable() function */
	spinlock_t wq_lock;  /* for locking wakeup operation */
	atomic_t wakeup;

	int (*wait_waitable)(struct apv_waitable *);
	int (*wakeup_waitable)(struct apv_waitable *);
} apv_waitable;

int apv_waitable_init(apv_waitable *waitable);
int apv_waitable_deinit(apv_waitable *waitable);

#endif /* __APV_WAITABLE_H */

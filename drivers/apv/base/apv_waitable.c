// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/base/apv_waitable.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/jiffies.h>
#include <linux/sched.h>

#include "apv_waitable.h"

#include "helper/apv_debug.h"

#define APV_WAITABLE_TIMEOUT      5000

static int __apv_waitable_wait(apv_waitable *waitable)
{
	unsigned long flags;
	int ret = 0;

	apv_debug_enter();

	apv_debug(8, "lock: waitable->wq_mutex\n");
	mutex_lock(&waitable->wq_mutex);

	apv_debug(2, "start waiting\n");

	/* waitable->wakeup should be checked first
	 * because wakeup function may be called
	 * earlier than wait function.
	 */
	ret = wait_event_timeout(waitable->wq,
				(atomic_read(&waitable->wakeup) == 1),
				msecs_to_jiffies(APV_WAITABLE_TIMEOUT));

	apv_debug(8, "lock: waitable->wq_lock\n");
	spin_lock_irqsave(&waitable->wq_lock, flags);

	atomic_set(&waitable->wakeup, 0);

	spin_unlock_irqrestore(&waitable->wq_lock, flags);
	apv_debug(8, "unlock: waitable->wq_lock\n");

	if (ret == 0) { /* timeout */
		apv_err("waitable waiting timeout\n");
		ret = -1;
	} else {
		ret = 0;
	}

	mutex_unlock(&waitable->wq_mutex);
	apv_debug(8, "unlock: waitable->wq_mutex\n");

	apv_debug_leave();
	return ret;
}

static int __apv_waitable_wakeup(apv_waitable *waitable)
{
	unsigned long flags;

	apv_debug_enter();

	apv_debug(8, "lock: waitable->wq_lock\n");
	spin_lock_irqsave(&waitable->wq_lock, flags);

	atomic_set(&waitable->wakeup, 1);

	wake_up(&waitable->wq);

	spin_unlock_irqrestore(&waitable->wq_lock, flags);
	apv_debug(8, "unlock: waitable->wq_lock\n");

	apv_debug_leave();
	return 0;
}

int apv_waitable_init(apv_waitable *waitable)
{
	init_waitqueue_head(&waitable->wq);
	mutex_init(&waitable->wq_mutex);
	spin_lock_init(&waitable->wq_lock);
	atomic_set(&waitable->wakeup, 0);

	waitable->wait_waitable = __apv_waitable_wait;
	waitable->wakeup_waitable = __apv_waitable_wakeup;

	return 0;
}

int apv_waitable_deinit(apv_waitable *waitable)
{
	mutex_destroy(&waitable->wq_mutex);

	return 0;
}

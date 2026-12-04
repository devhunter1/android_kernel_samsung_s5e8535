/*
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * IPs Traffic Monitor(ITMON) Interface Driver for Samsung Exynos SOC
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef _EXYNOS_ITMON_IF_LOCAL_H
#define _EXYNOS_ITMON_IF_LOCAL_H

struct itmon_interface_ops {
	void (*enable)(bool en);
	int (*enable_by_name)(const char *name, bool en);
	void (*pd_sync)(const char *pd_name, bool end);
};

extern struct itmon_history *p_itmon_history;

extern int itmon_notifier_call_chain(struct itmon_notifier *info);
extern void register_itmon_if_ops(struct itmon_interface_ops *ops);

#endif

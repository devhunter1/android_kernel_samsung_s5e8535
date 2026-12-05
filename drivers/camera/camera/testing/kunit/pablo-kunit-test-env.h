/* SPDX-License-Identifier: GPL-2.0 */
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

#ifndef PABLO_KUNIT_TEST_ENV_H
#define PABLO_KUNIT_TEST_ENV_H

#include "pablo-kunit-test.h"
#include "is-hw-ip.h"

#define IS_DEVICE(test_env)	   (test_env.on_device ? 1 : 0)
#define TVAL(test_env, real, mock) (IS_DEVICE(test_env) ? real : mock)

struct pablo_hw_kunit_test_ctx {
	struct is_hw_ip hw_ip;
	struct is_interface_ischain itfc;
	int (*hw_probe)(struct is_hw_ip *hw_ip, struct is_interface *itf,
			struct is_interface_ischain *itfc, int id, const char *name);
	void (*hw_remove)(struct is_hw_ip *hw_ip);
	void *test_addr;
	bool on_device;
};

void pablo_kunit_env_init(struct kunit *test);
void pablo_kunit_env_exit(struct kunit *test);

#endif /* PABLO_KUNIT_TEST_ENV_H */

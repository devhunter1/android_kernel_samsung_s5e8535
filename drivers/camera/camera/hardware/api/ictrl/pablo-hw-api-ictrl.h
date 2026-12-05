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

#ifndef PABLO_HW_API_ICTRL_H
#define PABLO_HW_API_ICTRL_H

#include "pablo-hw-ictrl.h"
#include "is-core.h"

#define IS_INT0(id) (id % 2 == 0)

enum ictrl_int_type {
	INT_FRAME_START,
	INT_FRAME_END,
	INT_SETTING_DONE,
	INT_ERR0,
	INT_ERR1,
	INT_TYPE_NUM,
};

/*
 * Group_*_int_req_int*_group_enable
 * [31:6] Reserved
 * [5] CSUB_MCSC
 * [4] CSUB_YUVP
 * [3] CSUB_MSNR
 * [2] Reserved
 * [1] CSUB_MTNR1
 * [0] CSUB_MTNR0
 */

enum ictrl_csub_ip {
	ICTRL_CSUB_IP_MTNR0 = 0,
	ICTRL_CSUB_IP_MTNR1 = 1,
	ICTRL_CSUB_IP_MSNR = 3,
	ICTRL_CSUB_IP_YUVP = 4,
	ICTRL_CSUB_IP_MCSC = 5,
	ICTRL_CSUB_IP_MAX = 6,
};

extern u32 csub_hw_id[ICTRL_CSUB_IP_MAX];

int ictrl_hw_init(struct pablo_ictrl_hw *ictrl_hw);
int ictrl_hw_deinit(struct pablo_ictrl_hw *ictrl_hw);
int ictrl_csub_init(struct pablo_ictrl_csub *ictrl_csub);
void ictrl_csub_deinit(struct pablo_ictrl_csub *ictrl_csub);
const struct pablo_ictrl_csub_ops *ictrl_csub_get_ops(void);
u32 ictrl_get_csub_int_status(struct pablo_ictrl_csub *ictrl_csub, u32 int_id, bool clear,
			      ulong grp_status);
u32 ictrl_get_grp_int_status(struct pablo_ictrl_hw *ictrl_hw, u32 int_id, u32 *type, u32 *enable);
void ictrl_set_grp_int_clear(struct pablo_ictrl_hw *ictrl_hw, u32 int_id, u32 status);
bool ictrl_hw_is_occurred(u32 status, ulong type);
struct pablo_ictrl_csub *ictrl_get_csub_with_csub_num(struct pablo_ictrl_hw *ictrl_hw,
						      u32 csub_num);
int ictrl_init_debug_info(void);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
struct pablo_kunit_ictrl_api_func {
	void (*ictrl_int_grp_enable)(struct pablo_ictrl_hw *ictrl_hw);
};
struct pablo_kunit_ictrl_api_func *pablo_kunit_get_ictrl_api_test(void);
#endif

#endif /* PABLO_HW_API_ICTRL_H */

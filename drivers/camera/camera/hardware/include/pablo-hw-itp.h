/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef IS_HW_ITP_H
#define IS_HW_ITP_H

#include "is-hw.h"
#include "is-param.h"
#include "pablo-hw-common-dma-client.h"
#include "is-interface-ddk.h"
#include "pablo-internal-subdev-ctrl.h"

enum pablo_hw_itp_irq_src {
	ITP_INTR_0,
	ITP_INTR_1,
	ITP_INTR_MAX,
};

enum pablo_hw_itp_dbg_type {
	ITP_DBG_NONE = 0,
	ITP_DBG_DUMP_REG,
	ITP_DBG_DUMP_REG_ONCE,
	ITP_DBG_S2D,
	ITP_DBG_SKIP_DDK,
	ITP_DBG_BYPASS,
	ITP_DBG_TYPE_NUM,
};

struct pablo_hw_itp {
	struct is_lib_isp lib[IS_STREAM_COUNT];
	struct isp_param_set param_set[IS_STREAM_COUNT];
	struct pablo_itp_config config[IS_STREAM_COUNT];
	struct pablo_common_dma_client *rdma;
	struct pablo_common_dma_client *wdma;
	u32 rdma_max_cnt;
	u32 wdma_max_cnt;
	u32 irq_state[ITP_INTR_MAX];
	u32 instance;
	u32 repeat_instance;
	u32 repeat_state;
	unsigned long state;
};
#endif

/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * YUVSC HW control APIs
 *
 * Copyright (C) 2023 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef PABLO_HW_API_YUVSC_H
#define PABLO_HW_API_YUVSC_H

#include "is-hw-api-type.h"
#include "pablo-hw-api-common-ctrl.h"
#include "pablo-hw-yuvsc.h"

enum yuvsc_int_type {
	INT_FRAME_START,
	INT_FRAME_END,
	INT_COREX_END,
	INT_SETTING_DONE,
	INT_ERR0,
	INT_WARN0,
	INT_ERR1,
	INT_TYPE_NUM,
};

enum yuvsc_rdma_index {
	YUVSC_RDMA_Y,
	YUVSC_RDMA_UV,
	YUVSC_RDMA_MAX,
};

enum yuvsc_wdma_index {
	YUVSC_WDMA_Y,
	YUVSC_WDMA_UV,
	YUVSC_WDMA_MAX,
};

enum yuvsc_rdma_cfg_index {
	YUVSC_RDMA_CFG_Y,
	YUVSC_RDMA_CFG_UV,
	YUVSC_RDMA_CFG_MAX,
};

enum yuvsc_wdma_cfg_index {
	YUVSC_WDMA_CFG_Y,
	YUVSC_WDMA_CFG_UV,
	YUVSC_WDMA_CFG_MAX,
};

enum set_status {
	SET_SUCCESS,
	SET_ERROR,
};

struct yuvsc_hw_ops {
	int (*reset)(struct pablo_mmio *pmio);
	void (*init)(struct pablo_mmio *pmio);
	void (*s_core)(struct pablo_mmio *pmio, struct yuvsc_param_set *p_set);
	void (*s_path)(struct pablo_mmio *pmio, struct yuvsc_param_set *p_set,
		       struct pablo_common_ctrl_frame_cfg *frame_cfg);
	void (*s_lbctrl)(struct pablo_mmio *pmio, u32 ch);
	void (*g_int_en)(u32 *int_en);
	u32 (*g_int_grp_en)(void);
	int (*wait_idle)(struct pablo_mmio *pmio);
	void (*dump)(struct pablo_mmio *pmio, u32 mode, u32 type);
	bool (*is_occurred)(u32 status, ulong type);
	void (*s_strgen)(struct pablo_mmio *pmio);
	void (*s_rms_crop)(struct pablo_size *in_size, struct yuvsc_param *yuvsc_p,
			   u32 rms_crop_ratio);
	void (*clr_cotf_err)(struct pablo_mmio *pmio);
};

const struct yuvsc_hw_ops *yuvsc_hw_g_ops(void);
int yuvsc_hw_g_pmio_cfg(struct pmio_config *pcfg);

u32 yuvsc_hw_g_reg_cnt(void);

u32 yuvsc_hw_g_rdma_max_cnt(void);
u32 yuvsc_hw_g_wdma_max_cnt(void);
u32 yuvsc_hw_g_rdma_cfg_max_cnt(void);
u32 yuvsc_hw_g_wdma_cfg_max_cnt(void);

void pablo_hw_yuvsc_update_dma_param(struct is_frame *frame,
		struct yuvsc_param_set *p_set, struct is_yuvsc_config *cfg);

int yuvsc_hw_rdma_create(struct is_common_dma *dma, struct pablo_mmio *pmio, u32 dma_id);
int yuvsc_hw_wdma_create(struct is_common_dma *dma, struct pablo_mmio *pmio, u32 dma_id);

void yuvsc_hw_s_sr(struct pablo_hw_yuvsc *hw, u32 instance, struct pablo_mmio *pmio, bool enable,
		   u32 ch_id, u32 num_buffers);

void pablo_hw_yuvsc_premlnrfiltercore_xcorr_ic(struct pablo_mmio *pmio, u32 *out);
void pablo_hw_yuvsc_premlnrfiltercore_xcorr_cc(struct pablo_mmio *pmio, u32 *out);

void pablo_hw_s_yuvsc_internal_shot(struct yuvsc_param_set *dst);
void pablo_hw_s_yuvsc_dma(struct pablo_hw_yuvsc *hw, struct pablo_mmio *pmio, u32 instance,
			  struct is_frame *frame, struct yuvsc_param_set *param_set);
void yuvsc_compare_cfg(struct is_hw_ip *hw_ip, u32 instance, u32 fcount,
		struct is_yuvsc_config *org_cfg, struct is_yuvsc_config *new_cfg);

#endif /* PABLO_HW_API_YUVSC_H */

/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * ITP HW control APIs
 *
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef PABLO_HW_API_ITP_H
#define PABLO_HW_API_ITP_H

#include "pablo-hw-itp.h"
#include "is-hw-api-type.h"

#define COREX_IGNORE 0
#define COREX_COPY 1
#define COREX_SWAP 2

#define HW_TRIGGER 0
#define SW_TRIGGER 1

enum set_status {
	SET_SUCCESS,
	SET_ERROR
};

enum itp_event_type {
	INTR0_FRAME_START,
	INTR0_FRAME_END,
	INTR0_ERR,
	INTR0_MAX
};

enum itp_bcrop_type {
	ITP_BYR_CROP = 0,
	ITP_YUV_CROP,
	ITP_CROP_MAX
};

struct itp_cfg {
	u32 sensor_calibrated_width;
	u32 sensor_calibrated_height;
	u32 sensor_binning_x;
	u32 sensor_binning_y;
	u32 sensor_crop_x;
	u32 sensor_crop_y;
	u32 bcrop_x;
	u32 bcrop_y;
	u32 bcrop_w;
	u32 bcrop_h;
	u16 grid_size_w;
	u16 grid_size_h;
	u32 grid_step_w;
	u32 grid_step_h;
};

u32 itp_hw_g_int_status(void __iomem *base, u32 id, bool clear);
unsigned int itp_hw_is_occurred0(unsigned int status, enum itp_event_type type);
u32 itp_hw_s_reset(void __iomem *base);
void itp_hw_dump(void __iomem *base);
void itp_hw_dma_dump(struct pablo_common_dma_client *dma);
int itp_hw_wait_idle(void __iomem *base);
void itp_hw_s_corex_init(void __iomem *base, bool enable);
void itp_hw_s_init(void __iomem *base);
int itp_hw_g_rdma_max_cnt(void);
int itp_hw_g_wdma_max_cnt(void);
int itp_hw_rdma_create(struct pablo_common_dma_client *dma, void *base, u32 dma_id);
int itp_hw_wdma_create(struct pablo_common_dma_client *dma, void *base, u32 dma_id);
void itp_hw_s_block_bypass(void __iomem *base, u32 set_id);
void itp_hw_s_crop_size(void __iomem *base, u32 set_id, enum itp_bcrop_type bcrop_num,
	struct isp_param_set *param_set, u32 x, u32 y, u32 w, u32 h);
void itp_hw_update_param(struct isp_param *src, IS_DECLARE_PMAP(pmap), struct isp_param_set *dst);
int itp_hw_g_input_param(struct isp_param_set *param_set, u32 instance, u32 id,
	struct param_dma_input **dma_input, dma_addr_t **input_dva);
int itp_hw_g_output_param(struct isp_param_set *param_set, u32 instance, u32 id,
	struct param_dma_output **dma_output, dma_addr_t **output_dva);
void itp_hw_s_dma_corex_id(struct pablo_common_dma_client *dma, u32 set_id);
int itp_hw_s_rdma_init(void __iomem *base, u32 set_id, struct pablo_common_dma_client *dma,
	struct param_dma_input *dma_input, struct param_stripe_input *stripe_input,
	u32 enable, struct is_crop *dma_crop_cfg);
int itp_hw_s_rdma_addr(void __iomem *base, struct pablo_common_dma_client *dma, u32 set_id, u32 id,
	struct isp_param_set *param_set, dma_addr_t *input_dva);
int itp_hw_s_rdma_act_clnt(void __iomem *base, u32 set_id, u32 id);
int itp_hw_s_rdma_cluster_enable(void __iomem *base, u32 set_id, u32 id);
int itp_hw_s_wdma_init(struct pablo_common_dma_client *dma, struct isp_param_set *param_set,
	void *base, u32 set_id, u32 enable);
int itp_hw_s_wdma_addr(struct pablo_common_dma_client *dma, dma_addr_t *addr);
void itp_hw_s_wdma_act_clnt(void __iomem *base, u32 set_id);
int itp_hw_s_wdma_cluster_enable(void __iomem *base, u32 set_id, u32 id);
int itp_hw_s_drc(void __iomem *base, u32 set_id, u32 instance, u32 frame,
	struct pablo_itp_config *conf, struct isp_param_set *param_set, struct itp_cfg *cfg);
int itp_hw_s_face_region(void __iomem *base, u32 set_id,
	struct pablo_itp_config *conf, struct isp_param_set *param_set);
void itp_hw_s_module_size(void __iomem *base, u32 set_id,
	struct pablo_itp_config *conf, struct isp_param_set *param_set, struct itp_cfg *cfg);
void itp_hw_s_core(struct pablo_mmio *base, u32 set_id, struct isp_param_set *param_set);
void itp_hw_s_one_shot_enable(void __iomem *base);
int itp_hw_g_rdma_param_ptr(u32 id, struct is_frame *dma_frame, struct isp_param_set *param_set,
	char *name, dma_addr_t **dma_frame_dva, struct param_dma_input **pdi,
	dma_addr_t **param_set_dva);
int itp_hw_g_wdma_param_ptr(u32 id, struct is_frame *dma_frame, struct isp_param_set *param_set,
	char *name, dma_addr_t **dma_frame_dva, struct param_dma_output **pdo,
	dma_addr_t **param_set_dva);
void itp_hw_s_crc(void *base, u32 seed);
#endif

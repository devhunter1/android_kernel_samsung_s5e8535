// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2022 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef PABLO_SELF_TEST_HW_IP_H
#define PABLO_SELF_TEST_HW_IP_H

#include "pablo-framemgr.h"
#include "is-hw.h"

#include "pablo-utc.h"

#if (IS_ENABLED(CONFIG_CAMERA_CIS_CSIT_OBJ))
#define PST_WAIT_TIME_START_ISR 200000000   /* 200 seconds */
#elif (IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON))
#define PST_WAIT_TIME_START_ISR 100000
#else
#define PST_WAIT_TIME_START_ISR 3000
#endif

struct frame_param {
	u32 num_buffers;
	u32 reserved[PARAMETER_MAX_MEMBER-1];
};

struct param_size_byrp2yuvp {
	u32 x_start;
	u32 y_start;
	u32 w_start;
	u32 h_start;

	u32 x_byrp;
	u32 y_byrp;
	u32 w_byrp;
	u32 h_byrp;

	u32 x_rgbp;
	u32 y_rgbp;
	u32 w_rgbp;
	u32 h_rgbp;

	u32 x_mcfp;
	u32 y_mcfp;
	u32 w_mcfp;
	u32 h_mcfp;

	u32 x_yuvp;
	u32 y_yuvp;
	u32 w_yuvp;
	u32 h_yuvp;

	u32 reserved[PARAMETER_MAX_MEMBER-20];
};

struct param_size_mtnr2yuvp {
	u32 x_start;
	u32 y_start;
	u32 w_start;
	u32 h_start;

	u32 x_mtnr_l0;
	u32 y_mtnr_l0;
	u32 w_mtnr_l0;
	u32 h_mtnr_l0;

	u32 x_mtnr_l1;
	u32 y_mtnr_l1;
	u32 w_mtnr_l1;
	u32 h_mtnr_l1;

	u32 x_mtnr_l2;
	u32 y_mtnr_l2;
	u32 w_mtnr_l2;
	u32 h_mtnr_l2;

	u32 x_mtnr_l3;
	u32 y_mtnr_l3;
	u32 w_mtnr_l3;
	u32 h_mtnr_l3;

	u32 x_mtnr_l4;
	u32 y_mtnr_l4;
	u32 w_mtnr_l4;
	u32 h_mtnr_l4;

	u32 x_msnr;
	u32 y_msnr;
	u32 w_msnr;
	u32 h_msnr;

	u32 x_yuvp;
	u32 y_yuvp;
	u32 w_yuvp;
	u32 h_yuvp;

	u32 reserved[PARAMETER_MAX_MEMBER-32];
};

struct param_size_mcsc {
	u32 out0_crop_x;
	u32 out0_crop_y;
	u32 out0_crop_w;
	u32 out0_crop_h;
	u32 out0_w;
	u32 out0_h;

	u32 out1_crop_x;
	u32 out1_crop_y;
	u32 out1_crop_w;
	u32 out1_crop_h;
	u32 out1_w;
	u32 out1_h;

	u32 out2_crop_x;
	u32 out2_crop_y;
	u32 out2_crop_w;
	u32 out2_crop_h;
	u32 out2_w;
	u32 out2_h;

	u32 out3_crop_x;
	u32 out3_crop_y;
	u32 out3_crop_w;
	u32 out3_crop_h;
	u32 out3_w;
	u32 out3_h;

	u32 out4_crop_x;
	u32 out4_crop_y;
	u32 out4_crop_w;
	u32 out4_crop_h;
	u32 out4_w;
	u32 out4_h;

	u32 reserved[PARAMETER_MAX_MEMBER-30];
};

struct param_size_byrp2mlsc {
	u32 x_start;
	u32 y_start;
	u32 w_start;
	u32 h_start;

	u32 x_byrp;
	u32 y_byrp;
	u32 w_byrp;
	u32 h_byrp;

	u32 x_rgbp;
	u32 y_rgbp;
	u32 w_rgbp;
	u32 h_rgbp;

	u32 x_yuvsc;
	u32 y_yuvsc;
	u32 w_yuvsc;
	u32 h_yuvsc;

	u32 x_mlsc;
	u32 y_mlsc;
	u32 w_mlsc;
	u32 h_mlsc;

	u32 reserved[PARAMETER_MAX_MEMBER - 20];
};

struct b2m_param {
	struct param_size_byrp2yuvp sz_byrp2yuvp;
	struct param_size_mcsc sz_mcsc;
};

struct m2y_param {
	struct param_size_mtnr2yuvp sz_mtnr2yuvp;
};

struct b2l_param {
	struct param_size_byrp2mlsc sz_byrp2mlsc;
};

enum pst_hw_ip_state_act {
	PST_HW_IP_STOP,
	PST_HW_IP_START,
	PST_HW_IP_PRESET,
	PST_HW_IP_UPDATE_PARAM,
	PST_HW_IP_UPDATE_FRAME,
	PST_HW_IP_UPDATE_VECTOR,
};

enum pst_hw_ip_set {
	PST_SET_ACT,
	PST_SET_TC_IDX,
};

#define PST_UPDATE_STRIDE 3
enum pst_hw_ip_update_param {
	PST_UPDATE_PARAM_NUM = 1,
	PST_UPDATE_PARAM_IDX,
	PST_UPDATE_SUBPARAM_IDX,
	PST_UPDATE_VALUE,
	PST_UPDATE_MAX,
};

enum pst_hw_ip_type {
	PST_HW_IP_SINGLE,
	PST_HW_IP_GROUP,
};

#define CALL_PST_CB(cb, op, args...)	\
	(((cb) && (cb)->op) ? ((cb)->op(args)) : 0)

struct pst_callback_ops {
	void (*init_param)(unsigned int index, enum pst_hw_ip_type type);
	void (*set_param)(struct is_frame *frame);
	void (*clr_param)(struct is_frame *frame);
	void (*set_rta_info)(struct is_frame *frame, struct size_cr_set *cr_set);
	void (*set_size)(void *in_param, void *out_param);
	void (*set_byrp2mlsc)(void *in_param, void *out_param);
};

int pst_set_hw_ip(const char *val,
		enum is_hardware_id hw_id,
		struct is_frame *frame,
		u32 param[][PARAMETER_MAX_MEMBER],
		struct size_cr_set *cr_set,
		size_t preset_size,
		unsigned long *result,
		const struct pst_callback_ops *pst_cb);
int pst_get_hw_ip(char *buffer,
		const char *name,
		const size_t preset_size,
		const unsigned long *result);

void *pst_get_param(struct is_frame *frame, u32 param_idx);
void pst_set_param(struct is_frame *frame, u32 *src_params, u32 param_idx);
int pst_cmp_param(struct is_frame *frame, void *param_dst, u32 param_idx);
struct is_priv_buf *pst_set_dva(struct is_frame *frame, dma_addr_t *dva, size_t *size, u32 vid);
void pst_clr_dva(struct is_priv_buf *pb);
void pst_get_size_by_format(
	enum dma_inout_format format, u32 plane, u32 stride, u32 height, size_t *size);
void pst_get_size_of_dma_input(void *param, u32 align, u32 block_w, u32 block_h, size_t *size);
void pst_get_size_of_dma_output(void *param, u32 align, size_t *size);
void pst_get_size_of_mcs_output(void *param, u32 align, size_t *size);

const struct pst_callback_ops *pst_get_hw_byrp_cb(void);
const struct pst_callback_ops *pst_get_hw_rgbp_cb(void);
const struct pst_callback_ops *pst_get_hw_mcfp_cb(void);
const struct pst_callback_ops *pst_get_hw_dlfe_cb(void);
const struct pst_callback_ops *pst_get_hw_yuvp_cb(void);
const struct pst_callback_ops *pst_get_hw_shrp_cb(void);
const struct pst_callback_ops *pst_get_hw_mcsc_cb(void);

const struct pst_callback_ops *pst_get_hw_mtnr0_cb(void);
const struct pst_callback_ops *pst_get_hw_mtnr1_cb(void);
const struct pst_callback_ops *pst_get_hw_msnr_cb(void);
const struct pst_callback_ops *pst_get_hw_yuvsc_cb(void);
const struct pst_callback_ops *pst_get_hw_mlsc_cb(void);

#endif

/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef IS_PARAMS_H
#define IS_PARAMS_H

#include <linux/spinlock.h>
#include <linux/bitmap.h>
#include "is-common-enum.h"

#define PARAMETER_MAX_SIZE 128 /* bytes */
#define PARAMETER_MAX_MEMBER (PARAMETER_MAX_SIZE >> 2)

#define INC_BIT(bit)			(bit<<1)
#define INC_NUM(bit)			(bit + 1)

#define MCSC_OUTPUT_DS MCSC_OUTPUT5
#define MCSC_INPUT_HF MCSC_OUTPUT5

#define MAX_STRIPE_REGION_NUM	(8)

#define MAX_DRC_IDX 1
#define SHARP_MAX_FACE_COUNT 10
#define SET_CONFIG_MAGIC 1179537219

enum is_param {
	PARAM_SENSOR_CONFIG,

	PARAM_3AA_CONTROL,
	PARAM_3AA_OTF_INPUT,
	PARAM_3AA_DMA_INPUT,
	PARAM_3AA_OTF_OUTPUT,
	PARAM_3AA_WDMA_ZSL,
	PARAM_3AA_WDMA_STRP,
	PARAM_3AA_WDMA_STAT,
	PARAM_3AA_WDMA_DRC_ZSL,
	PARAM_3AA_WDMA_DRC_STRP,
	PARAM_3AA_STRIPE_INPUT,

	PARAM_ISP_CONTROL,
	PARAM_ISP_OTF_INPUT,
	PARAM_ISP_DMA_INPUT,
	PARAM_ISP_RDMA_DRC,
	PARAM_ISP_OTF_OUTPUT,
	PARAM_ISP_WDMA_OUTPUT,
	PARAM_ISP_STRIPE_INPUT,

	PARAM_MCS_CONTROL,
	PARAM_MCS_INPUT,
	PARAM_MCS_OUTPUT0,
	PARAM_MCS_OUTPUT1,
	PARAM_MCS_OUTPUT2,
	PARAM_MCS_OUTPUT3,
	PARAM_MCS_OUTPUT4,
	PARAM_MCS_OUTPUT5,
	PARAM_MCS_STRIPE_INPUT,

	IS_PARAM_NUM,
};

#define IS_DECLARE_PMAP(name) DECLARE_BITMAP(name, IS_PARAM_NUM)
#define IS_INIT_PMAP(name) bitmap_zero(name, IS_PARAM_NUM)
#define IS_FILL_PMAP(name) bitmap_fill(name, IS_PARAM_NUM)
#define IS_COPY_PMAP(dst, src) bitmap_copy(dst, src, IS_PARAM_NUM)
#define IS_AND_PMAP(dst, src) bitmap_and(dst, dst, src, IS_PARAM_NUM)
#define IS_OR_PMAP(dst, src) bitmap_or(dst, dst, src, IS_PARAM_NUM)
#define IS_EMPTY_PMAP(name) bitmap_empty(name, IS_PARAM_NUM)

#define IS_DECLARE_TUNECNT_MAP(name) DECLARE_BITMAP(name, IS_MAX_SETFILE)

enum mcsc_output_index {
	MCSC_OUTPUT0 = 0,
	MCSC_OUTPUT1 = 1,
	MCSC_OUTPUT2 = 2,
	MCSC_OUTPUT3 = 3,
	MCSC_OUTPUT4 = 4,
	MCSC_OUTPUT5 = 5,
	MCSC_OUTPUT_MAX
};

/*
 * Pablo parameter types                                           *
 */
struct param_sensor_config {
	u32 frametime; /* max exposure time(us) */
	u32 min_target_fps;
	u32 max_target_fps;
	u32 width;
	u32 height;
	u32 sensor_binning_ratio_x;
	u32 sensor_binning_ratio_y;
	u32 bns_binning_ratio_x;
	u32 bns_binning_ratio_y;
	u32 bns_margin_left;
	u32 bns_margin_top;
	u32 bns_output_width; /* Active scaled image width */
	u32 bns_output_height; /* Active scaled image height */
	u32 calibrated_width; /* sensor cal size */
	u32 calibrated_height;
	u32 freeform_sensor_crop_enable; /* freeform sensor crop, not center aligned */
	u32 freeform_sensor_crop_offset_x;
	u32 freeform_sensor_crop_offset_y;
	u32 pixel_order;
	u32 vvalid_time; /* Actual sensor vvalid time */
	u32 req_vvalid_time; /* Required vvalid time for OTF input IPs */
	u32 scenario;
	u32 mono_mode; /* use mono sensor */
	u32 sensor_crop_region_x;
	u32 sensor_crop_region_y;
	u32 reserved[PARAMETER_MAX_MEMBER - 26];
	u32 err;
};

struct param_control {
	u32 cmd;
	u32 bypass;
	u32 strgen;
	u32 reserved[PARAMETER_MAX_MEMBER - 4];
	u32 err;
};

struct param_otf_input {
	u32 cmd;
	u32 format;
	u32 bitwidth;
	u32 order;
	u32 width; /* with margin */
	u32 height; /* with margine */
	u32 bayer_crop_offset_x;
	u32 bayer_crop_offset_y;
	u32 bayer_crop_width;
	u32 bayer_crop_height;
	u32 source;
	u32 physical_width; /* dummy + valid image */
	u32 physical_height; /* dummy + valid image */
	u32 offset_x; /* BCrop0: for removing dummy region */
	u32 offset_y; /* BCrop0: for removing dummy region */
	u32 bayer_pattern; /* normal = 0, tetra = 1 */
	u32 reserved[PARAMETER_MAX_MEMBER - 17];
	u32 err;
};

struct param_dma_input {
	u32 cmd;
	u32 format;
	u32 bitwidth;
	u32 order;
	u32 plane;
	u32 width;
	u32 height;
	u32 dma_crop_offset; /* uiDmaCropOffset[31:16] : X offset, uiDmaCropOffset[15:0] : Y offset */
	u32 dma_crop_width;
	u32 dma_crop_height;
	u32 bayer_crop_offset_x;
	u32 bayer_crop_offset_y;
	u32 bayer_crop_width;
	u32 bayer_crop_height;
	u32 scene_mode; /* for AE envelop */
	u32 msb; /* last bit of data in memory size */
	u32 stride_plane0;
	u32 stride_plane1;
	u32 stride_plane2;
	u32 v_otf_enable;
	u32 orientation;
	u32 reserved_0;
	u32 reserved_1;
	u32 reserved_2;
	u32 reserved_3;
	u32 sequence_id;
	u32 sbwc_type; /* COMP_OFF = 0, COMP_LOSSLESS = 1, COMP_LOSSY =2 */
	u32 sbwc_quality_control;
	u32 buf_max_height; /* Max height of buffer received from HAL */
	u32 bayer_pattern; /* normal = 0, tetra = 1 */
	u32 reserved[PARAMETER_MAX_MEMBER - 31];
	u32 err;
};

struct param_stripe_input {
	u32 index; /* Stripe region index */
	u32 total_count; /* Total stripe region num */
	u32 left_margin; /* Overlapped left horizontal region */
	u32 right_margin; /* Overlapped right horizontal region */
	u32 full_width; /* Original image width */
	u32 full_height; /* Original image height */
	u32 full_incrop_width; /* Original incrop image width */
	u32 full_incrop_height; /* Original incrop image height */
	u32 scaled_left_margin; /* for scaler */
	u32 scaled_right_margin; /* for scaler */
	u32 scaled_full_width; /* for scaler */
	u32 scaled_full_height; /* for scaler */
	u32 stripe_roi_start_pos_x[MAX_STRIPE_REGION_NUM + 1]; /* Start X Position w/o Margin */
	u32 start_pos_x; /* Start position with Margin */
	u32 repeat_idx;
	u32 repeat_num;
	u32 repeat_scenario;
	u32 reserved[PARAMETER_MAX_MEMBER - 26];
	u32 error; /* Error code */
};

struct param_otf_output {
	u32 cmd;
	u32 format;
	u32 bitwidth;
	u32 order;
	u32 width; /* BDS output width */
	u32 height; /* BDS output height */
	u32 crop_offset_x;
	u32 crop_offset_y;
	u32 crop_width;
	u32 crop_height;
	u32 crop_enable; /* 0: use crop before bds, 1: use crop after bds */
	u32 reserved[PARAMETER_MAX_MEMBER - 12];
	u32 err;
};

struct param_dma_output {
	u32 cmd;
	u32 format;
	u32 bitwidth;
	u32 order;
	u32 plane;
	u32 width; /* BDS output width */
	u32 height; /* BDS output height */
	u32 dma_crop_offset_x;
	u32 dma_crop_offset_y;
	u32 dma_crop_width;
	u32 dma_crop_height;
	u32 crop_enable; /* 0: use crop before bds, 1: use crop after bds */
	u32 msb; /* last bit of data in memory size */
	u32 stride_plane0;
	u32 stride_plane1;
	u32 stride_plane2;
	u32 v_otf_enable;
	u32 sbwc_type; /* COMP_OFF = 0, COMP_LOSSLESS = 1, COMP_LOSSY =2 */
	u32 sbwc_quality_control;
	u32 channel; /* 3AA channel for HF */
	u32 buf_max_height; /* Max height of buffer received from HAL */
	u32 reserved[PARAMETER_MAX_MEMBER - 22];
	u32 err;
};

struct param_mcs_input {
	u32 otf_cmd; /* DISABLE or ENABLE */
	u32 otf_format;
	u32 otf_bitwidth;
	u32 otf_order;
	u32 dma_cmd; /* DISABLE or ENABLE */
	u32 dma_format;
	u32 dma_bitwidth;
	u32 dma_order;
	u32 plane;
	u32 width;
	u32 height;
	u32 dma_stride_y;
	u32 dma_stride_c;
	u32 dma_crop_offset_x;
	u32 dma_crop_offset_y;
	u32 dma_crop_width;
	u32 dma_crop_height;
	u32 djag_out_width;
	u32 djag_out_height;
	u32 stripe_in_start_pos_x; /* Start X Position w/ Margin For STRIPE */
	u32 stripe_in_end_pos_x; /* End X Position w/ Margin For STRIPE */
	u32 stripe_roi_start_pos_x; /* Start X Position w/o Margin For STRIPE */
	u32 stripe_roi_end_pos_x; /* End X Position w/o Margin For STRIPE */
	u32 sbwc_type;
	u32 reserved[PARAMETER_MAX_MEMBER - 25];
	u32 err;
};

struct param_mcs_output {
	u32 otf_cmd; /* DISABLE or ENABLE */
	u32 otf_format;
	u32 otf_bitwidth;
	u32 otf_order;
	u32 dma_cmd; /* DISABLE or ENABLE */
	u32 dma_format;
	u32 dma_bitwidth;
	u32 dma_order;
	u32 plane;
	u32 crop_offset_x;
	u32 crop_offset_y;
	u32 crop_width;
	u32 crop_height;
	u32 width;
	u32 height;
	u32 dma_stride_y;
	u32 dma_stride_c;
	u32 yuv_range; /* FULL or NARROW */
	u32 flip; /* NORMAL(0) or X-MIRROR(1) or Y- MIRROR(2) or XY- MIRROR(3) */
	u32 hwfc; /* DISABLE or ENABLE */
	u32 offset_x;
	u32 offset_y;

	/*
	 * cmd
	 * [BIT 0]: output crop(0: disable, 1: enable)
	 * [BIT 1]: crop type(0: center, 1: freeform)
	 */
	u32 cmd;
	u32 stripe_in_start_pos_x; /* Start X Position w/ Margin For STRIPE */
	u32 stripe_roi_start_pos_x; /* Start X Position w/o Margin For STRIPE */
	u32 stripe_roi_end_pos_x; /* End X Position w/o Margin For STRIPE */
	u32 full_input_width; /* FULL WIDTH For STRIPE */
	u32 full_output_width;
	u32 sbwc_type;
	u32 bitsperpixel; /* bitsperpixel[23:16]: plane2, [15:8]: plane1,  [7:0]: plane0 */
	u32 reserved[PARAMETER_MAX_MEMBER - 31];
	u32 err;
};

/*
 * Pablo parameter definitions
 */
struct sensor_param {
	struct param_sensor_config config;
};

/* IPP */
struct taa_param {
	struct param_control control;
	struct param_otf_input otf_input;	/* otf_input */
	struct param_dma_input dma_input;	/* dma_input */
	struct param_otf_output otf_output;	/* not use */
	struct param_dma_output zsl_output;	/* before BDS */
	struct param_dma_output strp_output;	/* after BDS */
	struct param_dma_output stat_output;	/* stat_out*/
	struct param_dma_output drc_zsl_output;	/* drc0_out */
	struct param_dma_output drc_strp_output;/* drc1_out */
	struct param_stripe_input stripe_input;
};

/* ITP */
struct isp_param {
	struct param_control control;
	struct param_otf_input otf_input;	/* not use */
	struct param_dma_input dma_input;	/* dma_input */
	struct param_dma_input drc_input;	/* drc_input */
	struct param_otf_output otf_output;	/* otf_out */
	struct param_dma_output dma_output;	/* ITP image output */
	struct param_stripe_input stripe_input;
};

struct mcs_param {
	struct param_control control;
	struct param_mcs_input input;
	struct param_mcs_output output[MCSC_OUTPUT_MAX];
	struct param_stripe_input stripe_input;
};

struct is_param_region {
	struct sensor_param sensor;
	struct taa_param taa;
	struct isp_param isp;
	struct mcs_param mcs;
};

struct is_fd_rect {
	u32 offset_x;
	u32 offset_y;
	u32 width;
	u32 height;
};

#define MAX_FACE_COUNT 16

struct is_fdae_info {
	u32 id[MAX_FACE_COUNT];
	u32 score[MAX_FACE_COUNT];
	struct is_fd_rect rect[MAX_FACE_COUNT];
	u32 is_rot[MAX_FACE_COUNT];
	u32 rot[MAX_FACE_COUNT];
	u32 face_num;
	u32 frame_count;
	spinlock_t slock;
};

struct fd_rect {
	float offset_x;
	float offset_y;
	float width;
	float height;
};

struct nfd_info {
	int face_num;
	u32 id[MAX_FACE_COUNT];
	struct fd_rect rect[MAX_FACE_COUNT];
	float score[MAX_FACE_COUNT];
	u32 frame_count;
	float rot[MAX_FACE_COUNT]; /* for NFD v3.0 */
	float yaw[MAX_FACE_COUNT];
	float pitch[MAX_FACE_COUNT];
	u32 width; /* Original width size */
	u32 height; /* Original height size */
	u32 crop_x; /* crop image offset x */
	u32 crop_y; /* crop image offset y */
	u32 crop_w; /* crop width size */
	u32 crop_h; /* crop height size */
	bool ismask[MAX_FACE_COUNT];
	u32 iseye[MAX_FACE_COUNT];
	struct fd_rect eyerect[MAX_FACE_COUNT][2];
	struct fd_rect maskrect[MAX_FACE_COUNT];
};

enum vpl_object_type {
	VPL_OBJECT_BACKGROUND,
	VPL_OBJECT_FACE,
	VPL_OBJECT_TORSO,
	VPL_OBJECT_PERSON,
	VPL_OBJECT_ANIMAL,
	VPL_OBJECT_FOOD,
	VPL_OBJECT_PET_FACE,
	VPL_OBJECT_CHART,
	VPL_OBJECT_MASK,
	VPL_OBJECT_EYE,
	VPL_OBJECT_CLASS_COUNT
};

#define GRID_SIZE_W(x)   ((u16)((x) & GENMASK(15, 0)))
#define GRID_SIZE_H(x)   ((u16)(((x) & GENMASK(31, 16)) >> 16))

enum drc_grid_idx {
	GRID0_STEP_W,
	GRID0_STEP_H,
	GRID1_STEP_W,
	GRID1_STEP_H,
	GRID0_SIZE,
	GRID1_SIZE,
};

struct is_od_rect {
	float offset_x;
	float offset_y;
	float width;
	float height;
};

struct od_info {
	int od_num;
	unsigned int id[MAX_FACE_COUNT];
	struct is_od_rect rect[MAX_FACE_COUNT];
	enum vpl_object_type type[MAX_FACE_COUNT];
	float score[MAX_FACE_COUNT];
};

struct is_region {
	struct is_param_region parameter;
	struct is_fdae_info fdae_info;
	struct nfd_info fd_info;
	struct od_info od_info; /* Object Detect */
	spinlock_t fd_info_slock;
};

struct taa_param_set {
	struct param_sensor_config sensor_config;
	struct param_control control;
	struct param_otf_input otf_input;
	struct param_dma_input dma_input;
	struct param_otf_output otf_output;
	struct param_dma_output dma_output_zsl; /* before BDS */
	struct param_dma_output dma_output_strp; /* after BDS */
	struct param_dma_output dma_output_stat;
	struct param_dma_output dma_output_drc_zsl;
	struct param_dma_output dma_output_drc_strp;
	struct param_stripe_input stripe_input;

	dma_addr_t input_dva[IS_MAX_PLANES];
	dma_addr_t output_dva_zsl[IS_MAX_PLANES];
	dma_addr_t output_dva_strp[IS_MAX_PLANES];
	dma_addr_t output_dva_stat[IS_MAX_PLANES];
	dma_addr_t output_dva_drc_zsl[IS_MAX_PLANES];
	dma_addr_t output_dva_drc_strp[IS_MAX_PLANES];

	u32 instance_id;
	u32 fcount;
	bool reprocessing;
	u32 drc_offset;
};


struct isp_param_set {
	struct taa_param_set *taa_param;
	struct param_otf_input otf_input;
	struct param_dma_input dma_input;
	struct param_dma_input dma_input_drc;
	struct param_otf_output otf_output;
	struct param_dma_output dma_output_yuv;
	struct param_stripe_input stripe_input;

	dma_addr_t input_dva[IS_MAX_PLANES];
	dma_addr_t input_dva_drc[IS_MAX_PLANES];
	dma_addr_t output_dva_yuv[IS_MAX_PLANES];

	u32 instance_id;
	u32 fcount;
	bool reprocessing;
	u32 drc_offset;
};

struct pablo_itp_config {
	u32 drc_bypass;
	u32 drc_idx;
	u32 snadd_face_count;
	u16 snadd_face_region_start_x[SHARP_MAX_FACE_COUNT];
	u16 snadd_face_region_start_y[SHARP_MAX_FACE_COUNT];
	u16 snadd_face_region_end_x[SHARP_MAX_FACE_COUNT];
	u16 snadd_face_region_end_y[SHARP_MAX_FACE_COUNT];
	u32 stainkiller_radialgain_en;

	u32 magic;
};

struct ipp_cdaf {
	ulong kva;
	u32 bytes;
	struct param_dma_output dma; /* Dummy */
};

struct ipp_pre {
	ulong kva;
	u32 bytes;
	struct param_dma_output dma;
};

struct ipp_awb {
	ulong kva;
	u32 bytes;
	struct param_dma_output dma;
};

struct ipp_ae {
	ulong kva;
	u32 bytes;
	struct param_dma_output dma;
};

#if defined(CONVERT_BUFFER_SECURE_TO_NON_SECURE)
struct secure_buffer_convert_info {
	int secure_buffer_fd;
	int secure_buffer_size;
	int non_secure_buffer_fd;
	int non_secure_buffer_size;
};
#endif

#endif

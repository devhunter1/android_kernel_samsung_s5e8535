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

#ifndef PABLO_HW_COMMON_DMA_CLIENT_H
#define PABLO_HW_COMMON_DMA_CLIENT_H

#include "is-hw.h"

#define IS_MAX_COREX_SET 4
#define IS_MAX_STR_LEN 20

#define CALL_DMA_OPS(dma, op, ...)	\
	(((dma)->ops && (dma)->ops->op) ? (dma)->ops->op(dma, ##__VA_ARGS__) : 0)

#define GET_COREX_OFFSET(SET_ID) \
	((SET_ID == COREX_DIRECT) ? 0 : 0x8000)

#define dbg_dma(level, fmt, args...) \
	dbg_common((is_get_debug_param(IS_DEBUG_PARAM_HW)) >= (level), \
		"[dma]", fmt, ##args)

enum format_type {
	DMA_FMT_YUV,
	DMA_FMT_RGB,
	DMA_FMT_BAYER
};

enum dma_ops_state {
	DMA_OPS_SUCCESS,
	DMA_OPS_ERROR,
};

enum dma_set_mode {
	DMA_SET_DIRECT,
	DMA_SET_CALC,
};

enum dma_bpad_value {
	BPAD_14B_2B,
	BPAD_12B_4B,
	BPAD_10B_6B,
	BPAD_8B_8B,
	BPAD_16B_NOPAD,
	BPAD_VAL_MAX,
};

enum dma_bpad_type {
	BPAD_MSB,
	BPAD_LSB,
	BPAD_ZEROS,
	BPAD_NOPAD,
};

struct pablo_common_dma_client {
	void __iomem *base;
	void __iomem *corex_base[IS_MAX_COREX_SET];
	char name[IS_MAX_STR_LEN];
	int id;
	int set_id;
	const struct pablo_common_dma_client_ops *ops;
};

struct pablo_common_dma_client_ops {
	int (*dma_set_corex_id)(struct pablo_common_dma_client *dma, int set_id);
	int (*dma_set_size)(struct pablo_common_dma_client *dma, u32 width, u32 height);
	int (*dma_enable)(struct pablo_common_dma_client *dma, u32 enable);
	int (*dma_get_enable)(struct pablo_common_dma_client *dma, u32 *enable);
	int (*dma_set_img_addr)(struct pablo_common_dma_client *dma, dma_addr_t addr);
	int (*dma_get_img_addr)(struct pablo_common_dma_client *dma, dma_addr_t *addr);
	int (*dma_set_burst_length)(struct pablo_common_dma_client *dma, u32 value);
	int (*dma_set_total_width)(struct pablo_common_dma_client *dma, u32 width);
	int (*dma_set_fmt_lwidth)(struct pablo_common_dma_client *dma, u32 width);
	int (*dma_set_line_direction)(struct pablo_common_dma_client *dma, u32 value);
	int (*dma_set_line_gap)(struct pablo_common_dma_client *dma, u32 gap);
	int (*dma_set_pre_gap)(struct pablo_common_dma_client *dma, u32 gap);
	int (*dma_set_post_gap)(struct pablo_common_dma_client *dma, u32 gap);
	int (*dma_set_pixel_gap)(struct pablo_common_dma_client *dma, u32 gap);
	int (*dma_set_stall_gap)(struct pablo_common_dma_client *dma, u32 gap);
	int (*dma_set_fmt_packing)(struct pablo_common_dma_client *dma, u32 bitwidth);
	int (*dma_set_fmt_bpad_value)(struct pablo_common_dma_client *dma, u32 mode, u32 bitwidth, u32 value);
	int (*dma_set_fmt_bpad_type)(struct pablo_common_dma_client *dma, u32 mode, u32 bitwidth, u32 value);
	int (*dma_set_fmt_bshift)(struct pablo_common_dma_client *dma, u32 mode, u32 bitwidth, u32 value);
	int (*dma_set_fmt_ppack_set)(struct pablo_common_dma_client *dma, u32 value);
	int (*dma_set_fmt_pmix_set)(struct pablo_common_dma_client *dma, u32 value);
	int (*dma_set_fmt_ch0_mask)(struct pablo_common_dma_client *dma, u32 value);
	int (*dma_set_fmt_ch1_mask)(struct pablo_common_dma_client *dma, u32 value);
	int (*dma_set_fmt_ch2_mask)(struct pablo_common_dma_client *dma, u32 value);
	int (*dma_set_flush)(struct pablo_common_dma_client *dma, u32 value);
	int (*dma_set_outstanding_limit)(struct pablo_common_dma_client *dma, u32 value);
	int (*dma_get_status)(struct pablo_common_dma_client *dma,
		u32 *busy, u32 *error, u32 *token_err, u32 *geom_state, u32 *geom_type, u32 *fifo_fullness);
	int (*dma_get_track_status)(struct pablo_common_dma_client *dma,
		u32 *byte, u32 *line, u32 *strip);
	int (*dma_set_track_size)(struct pablo_common_dma_client *dma, u32 width, u32 height);
	int (*dma_set_track_enable)(struct pablo_common_dma_client *dma, u32 en);
	int (*dma_get_int_vector_masked)(struct pablo_common_dma_client *dma, u32 *masked);
	int (*dma_get_int_vector)(struct pablo_common_dma_client *dma, u32 *vector);
	int (*dma_set_int_vector_clear)(struct pablo_common_dma_client *dma, u32 value);
	int (*dma_set_int_mask)(struct pablo_common_dma_client *dma, u32 mask);
	int (*dma_get_stall_counter)(struct pablo_common_dma_client *dma, u32 *count);
	int (*dma_set_stall_counter_rst)(struct pablo_common_dma_client *dma);
	int (*dma_set_virtual_credit)(struct pablo_common_dma_client *dma, u32 value);
	int (*dma_set_data_fifo_depth)(struct pablo_common_dma_client *dma, u32 value);
	int (*dma_set_burst_alignment)(struct pablo_common_dma_client *dma, u32 value);
	int (*dma_get_descriptor)(struct pablo_common_dma_client *dma, u32 *des1, u32 *des2);
	int (*dma_print_info)(struct pablo_common_dma_client *dma, u32 option);
	int (*dma_get_size)(struct pablo_common_dma_client *dma, u32 *width, u32 *height);
};

int pablo_dma_client_create(struct pablo_common_dma_client *dma, void __iomem *base,
			int id, const char *name);
int pablo_hw_dma_client_set_ops(struct pablo_common_dma_client *dma);
int is_hw_dma_get_comp_sbwc_en(u32 sbwc_type, u32 *comp_align);
u32 is_hw_dma_get_payload_stride(u32 comp_sbwc_en, u32 bit_depth, u32 width,
	u32 comp_align_type, u32 quality_control,
	u32 block_width, u32 block_height);
u32 is_hw_dma_get_header_stride(u32 width, u32 block_width, u32 align);
int is_hw_dma_get_bayer_format(u32 memory_bitwidth, u32 pixel_size, u32 hw_format,
			       u32 comp_sbwc_en, bool is_msb, u32 *fmt);
#endif

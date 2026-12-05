// SPDX-License-Identifier: GPL-2.0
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

#include "pablo-hw-common-dma-client.h"
#include "pablo-hw-api-common.h"
#include "sfr/pablo-sfr-common-dma-client.h"

#define SET_F(base, R, F, val) \
	is_hw_set_field(base, &dma_regs[R], &dma_fields[F], val)
#define SET_R(base, R, val) \
	is_hw_set_reg(base, &dma_regs[R], val)
#define SET_V(reg_val, F, val) \
	is_hw_set_field_value(reg_val, &dma_fields[F], val)

#define GET_F(base, R, F) \
	is_hw_get_field(base, &dma_regs[R], &dma_fields[F])
#define GET_R(base, R) \
	is_hw_get_reg(base, &dma_regs[R])
#define GET_V(reg_val, F) \
	is_hw_get_field_value(reg_val, &dma_fields[F])

static void __iomem *__is_hw_dma_get_base_addr(struct pablo_common_dma_client *dma)
{
	void __iomem *base;

	switch (dma->set_id) {
	case COREX_SET_A:
	case COREX_SET_B:
		base = dma->corex_base[dma->set_id];
		break;
	case COREX_SET_C:
	case COREX_SET_D:
		err_hw("[CMN DMA] not support corex_id[%d]", dma->set_id);
		base = NULL;
		break;
	default:
		base = dma->base;
		break;
	}

	return base;
}

static int pablo_hw_dma_client_set_size(struct pablo_common_dma_client *dma,
	u32 width, u32 height)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_GEOM_LWIDTH, width);
	SET_R(base, DMA_R_GEOM_LINE_COUNT, height);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_get_size(struct pablo_common_dma_client *dma, u32 *width, u32 *height)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	*width = GET_R(base, DMA_R_GEOM_LWIDTH);
	*height = GET_R(base, DMA_R_GEOM_LINE_COUNT);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_enable(struct pablo_common_dma_client *dma, u32 enable)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_CLIENT_ENABLE, enable);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_get_enable(struct pablo_common_dma_client *dma, u32 *enable)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	*enable = GET_R(base, DMA_R_CLIENT_ENABLE);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_img_addr(struct pablo_common_dma_client *dma, dma_addr_t addr)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_GEOM_BASE_ADDR, (u32)addr);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_get_img_addr(struct pablo_common_dma_client *dma, dma_addr_t *addr)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	*addr = GET_R(base, DMA_R_GEOM_BASE_ADDR);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_burst_length(struct pablo_common_dma_client *dma, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_GEOM_BURST_LENGTH, value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_total_width(struct pablo_common_dma_client *dma, u32 width)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_GEOM_TOTAL_WIDTH, width);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_fmt_lwidth(struct pablo_common_dma_client *dma, u32 width)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_FRMT_LWIDTH, width);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_line_dir(struct pablo_common_dma_client *dma, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_GEOM_LINE_DIRECTION, value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_line_gap(struct pablo_common_dma_client *dma, u32 gap)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_FRMT_LINEGAP, gap);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_pre_gap(struct pablo_common_dma_client *dma, u32 gap)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_FRMT_PREGAP, gap);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_post_gap(struct pablo_common_dma_client *dma, u32 gap)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_FRMT_POSTGAP, gap);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_pixel_gap(struct pablo_common_dma_client *dma, u32 gap)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_FRMT_PIXELGAP, gap);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_stall_gap(struct pablo_common_dma_client *dma, u32 gap)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_FRMT_STALLGAP, gap);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_fmt_packing(struct pablo_common_dma_client *dma, u32 bitwidth)
{
	int ret;
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	switch (bitwidth) {
	case DMA_INOUT_BIT_WIDTH_8BIT:
	case DMA_INOUT_BIT_WIDTH_10BIT:
	case DMA_INOUT_BIT_WIDTH_12BIT:
	case DMA_INOUT_BIT_WIDTH_14BIT:
	case DMA_INOUT_BIT_WIDTH_16BIT:
		SET_R(base, DMA_R_FRMT_PACKING, bitwidth);
		ret = DMA_OPS_SUCCESS;
		break;
	default:
		err_hw("bitwidth error - (%d)", bitwidth);
		ret = DMA_OPS_ERROR;
	}

	return ret;
}

static u32 _pablo_hw_dma_client_calc_bpad(u32 bitwidth)
{
	u32 ret;

	switch (bitwidth) {
	case DMA_INOUT_BIT_WIDTH_16BIT:
		ret = BPAD_16B_NOPAD;
		break;
	case DMA_INOUT_BIT_WIDTH_14BIT:
		ret = BPAD_14B_2B;
		break;
	case DMA_INOUT_BIT_WIDTH_12BIT:
		ret = BPAD_12B_4B;
		break;
	case DMA_INOUT_BIT_WIDTH_10BIT:
		ret = BPAD_10B_6B;
		break;
	case DMA_INOUT_BIT_WIDTH_8BIT:
		ret = BPAD_8B_8B;
		break;
	default:
		err_hw("bitwidth error - (%d)", bitwidth);
		ret = BPAD_VAL_MAX;
	}

	return ret;
}

static int pablo_hw_dma_client_set_fmt_bpad_value(struct pablo_common_dma_client *dma,
	u32 mode, u32 bitwidth, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	/* for RDMA, WDMA use DIRECT mode */
	if (mode == DMA_SET_CALC) {
		value = _pablo_hw_dma_client_calc_bpad(bitwidth);
		if (value == BPAD_VAL_MAX)
			return DMA_OPS_ERROR;
	}

	SET_F(base, DMA_R_FRMT_MNM, DMA_F_FRMT_BPAD_SET,  value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_fmt_bpad_type(struct pablo_common_dma_client *dma,
	u32 mode, u32 bitwidth, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	/* for IPP RDMA, other DMAs use DIRECT mode */
	if (mode == DMA_SET_CALC) {
		switch (bitwidth) {
		case DMA_INOUT_BIT_WIDTH_12BIT:
		case DMA_INOUT_BIT_WIDTH_10BIT:
			value = BPAD_NOPAD;
			break;
		case DMA_INOUT_BIT_WIDTH_8BIT:
			value = BPAD_ZEROS;
			break;
		default:
			err_hw("bitwidth error - (%d)", bitwidth);
			return DMA_OPS_ERROR;
		}
	}

	SET_F(base, DMA_R_FRMT_MNM, DMA_F_FRMT_BPAD_TYPE,  value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_fmt_bshift(struct pablo_common_dma_client *dma,
	u32 mode, u32 bitwidth, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	/* for IPP RDMA, other DMAs use DIRECT mode */
	if (mode == DMA_SET_CALC) {
		value = _pablo_hw_dma_client_calc_bpad(bitwidth);
		if (value == BPAD_VAL_MAX)
			return DMA_OPS_ERROR;
	}

	SET_F(base, DMA_R_FRMT_MNM, DMA_F_FRMT_BSHIFT_SET, value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_fmt_ppack_set(struct pablo_common_dma_client *dma, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_F(base, DMA_R_FRMT_MNM_FULL, DMA_F_FRMT_PPACK_SET, value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_fmt_pmix_set(struct pablo_common_dma_client *dma, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_F(base, DMA_R_FRMT_MNM_FULL, DMA_F_FRMT_PMIX_SET, value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_fmt_ch0_mask(struct pablo_common_dma_client *dma, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_F(base, DMA_R_FRMT_MNM_FULL, DMA_F_FRMT_CH0_MASK, value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_fmt_ch1_mask(struct pablo_common_dma_client *dma, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_F(base, DMA_R_FRMT_MNM_FULL, DMA_F_FRMT_CH1_MASK, value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_fmt_ch2_mask(struct pablo_common_dma_client *dma, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_F(base, DMA_R_FRMT_MNM_FULL, DMA_F_FRMT_CH2_MASK, value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_flush(struct pablo_common_dma_client *dma, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_CLIENT_FLUSH, value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_outstanding_limit(struct pablo_common_dma_client *dma, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_OUTSTANDING_LIMIT, value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_get_status(struct pablo_common_dma_client *dma,
	u32 *busy, u32 *error, u32 *token_err, u32 *geom_state, u32 *geom_type, u32 *fifo_fullness)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	*busy = GET_F(base, DMA_R_STATUS, DMA_F_BUSY);
	*error = GET_F(base, DMA_R_STATUS, DMA_F_ERROR);
	*token_err = GET_F(base, DMA_R_STATUS, DMA_F_TOKEN_ERROR);
	*geom_state = GET_F(base, DMA_R_STATUS, DMA_F_GEOM_STATE);
	*geom_type = GET_F(base, DMA_R_STATUS, DMA_F_GEOM_TYPE);
	*fifo_fullness = GET_F(base, DMA_R_STATUS, DMA_F_FIFO_FULLNESS);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_get_track_status(struct pablo_common_dma_client *dma,
	u32 *byte, u32 *line, u32 *strip)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	*byte = GET_R(base, DMA_R_TRACK_STATUS_BYTE);
	*line = GET_R(base, DMA_R_TRACK_STATUS_LINE);
	*strip = GET_R(base, DMA_R_TRACK_STATUS_STRIP);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_track_size(struct pablo_common_dma_client *dma, u32 width, u32 height)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_TRACK_KEY_BYTE, width);
	SET_R(base, DMA_R_TRACK_KEY_LINE, height);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_track_enable(struct pablo_common_dma_client *dma, u32 en)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_TRACK_ENABLE, en);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_get_int_vector_masked(struct pablo_common_dma_client *dma, u32 *masked)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	*masked = GET_R(base, DMA_R_INTERRUPT_VECTOR_MASKED);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_get_int_vector(struct pablo_common_dma_client *dma, u32 *vector)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	*vector = GET_R(base, DMA_R_INTERRUPT_VECTOR);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_int_vector_clear(struct pablo_common_dma_client *dma, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_INTERRUPT_VECTOR_CLEAR, value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_int_mask(struct pablo_common_dma_client *dma, u32 mask)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_INTERRUPT_MASK, mask);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_get_stall_counter(struct pablo_common_dma_client *dma, u32 *count)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	*count = GET_R(base, DMA_R_STALL_COUNTER);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_stall_counter_rst(struct pablo_common_dma_client *dma)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_STALL_COUNTER_RESET, true);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_virtual_credit(struct pablo_common_dma_client *dma, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_VIRTUAL_CREDIT, value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_data_fifo_depth(struct pablo_common_dma_client *dma, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_DATA_FIFO_DEPTH, value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_burst_alignment(struct pablo_common_dma_client *dma, u32 value)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	SET_R(base, DMA_R_BURST_ALIGNMENT, value);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_get_descriptor(struct pablo_common_dma_client *dma, u32 *des1, u32 *des2)
{
	void __iomem *base = __is_hw_dma_get_base_addr(dma);

	*des1 = GET_R(base, DMA_R_DESCRIPTOR_1);
	*des2 = GET_R(base, DMA_R_DESCRIPTOR_2);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_print_info(struct pablo_common_dma_client *dma, u32 option)
{
	u32 enable = 0;

	CALL_DMA_OPS(dma, dma_get_enable, &enable);

	if (!enable) {
		info(" %s disabled", dma->name);
		return 0;
	}

	is_hw_dump_regs(dma->base, dma->name, dma_regs, DMA_REG_CNT, IS_REG_DUMP_TO_MLOG);

	return DMA_OPS_SUCCESS;
}

static int pablo_hw_dma_client_set_corex_id(struct pablo_common_dma_client *dma, int set_id)
{
	dma->set_id = set_id;

	return DMA_OPS_SUCCESS;
}

static const struct pablo_common_dma_client_ops pablo_hw_dma_ops = {
	.dma_set_corex_id = pablo_hw_dma_client_set_corex_id,
	.dma_set_size = pablo_hw_dma_client_set_size,
	.dma_enable = pablo_hw_dma_client_enable,
	.dma_get_enable = pablo_hw_dma_client_get_enable,
	.dma_set_img_addr = pablo_hw_dma_client_set_img_addr,
	.dma_get_img_addr = pablo_hw_dma_client_get_img_addr,
	.dma_set_burst_length = pablo_hw_dma_client_set_burst_length,
	.dma_set_total_width = pablo_hw_dma_client_set_total_width,
	.dma_set_fmt_lwidth = pablo_hw_dma_client_set_fmt_lwidth,
	.dma_set_line_direction = pablo_hw_dma_client_set_line_dir,
	.dma_set_line_gap = pablo_hw_dma_client_set_line_gap,
	.dma_set_pre_gap = pablo_hw_dma_client_set_pre_gap,
	.dma_set_post_gap = pablo_hw_dma_client_set_post_gap,
	.dma_set_pixel_gap = pablo_hw_dma_client_set_pixel_gap,
	.dma_set_stall_gap = pablo_hw_dma_client_set_stall_gap,
	.dma_set_fmt_packing = pablo_hw_dma_client_set_fmt_packing,
	.dma_set_fmt_bpad_value = pablo_hw_dma_client_set_fmt_bpad_value,
	.dma_set_fmt_bpad_type = pablo_hw_dma_client_set_fmt_bpad_type,
	.dma_set_fmt_bshift = pablo_hw_dma_client_set_fmt_bshift,
	.dma_set_fmt_ppack_set = pablo_hw_dma_client_set_fmt_ppack_set,
	.dma_set_fmt_pmix_set = pablo_hw_dma_client_set_fmt_pmix_set,
	.dma_set_fmt_ch0_mask = pablo_hw_dma_client_set_fmt_ch0_mask,
	.dma_set_fmt_ch1_mask = pablo_hw_dma_client_set_fmt_ch1_mask,
	.dma_set_fmt_ch2_mask = pablo_hw_dma_client_set_fmt_ch2_mask,
	.dma_set_flush = pablo_hw_dma_client_set_flush,
	.dma_set_outstanding_limit = pablo_hw_dma_client_set_outstanding_limit,
	.dma_get_status = pablo_hw_dma_client_get_status,
	.dma_get_track_status = pablo_hw_dma_client_get_track_status,
	.dma_set_track_size = pablo_hw_dma_client_set_track_size,
	.dma_set_track_enable = pablo_hw_dma_client_set_track_enable,
	.dma_get_int_vector_masked = pablo_hw_dma_client_get_int_vector_masked,
	.dma_get_int_vector = pablo_hw_dma_client_get_int_vector,
	.dma_set_int_vector_clear = pablo_hw_dma_client_set_int_vector_clear,
	.dma_set_int_mask = pablo_hw_dma_client_set_int_mask,
	.dma_get_stall_counter = pablo_hw_dma_client_get_stall_counter,
	.dma_set_stall_counter_rst = pablo_hw_dma_client_set_stall_counter_rst,
	.dma_set_virtual_credit = pablo_hw_dma_client_set_virtual_credit,
	.dma_set_data_fifo_depth = pablo_hw_dma_client_set_data_fifo_depth,
	.dma_set_burst_alignment = pablo_hw_dma_client_set_burst_alignment,
	.dma_get_descriptor = pablo_hw_dma_client_get_descriptor,
	.dma_print_info = pablo_hw_dma_client_print_info,
	.dma_get_size = pablo_hw_dma_client_get_size,
};

int pablo_hw_dma_client_set_ops(struct pablo_common_dma_client *dma)
{
	dma->ops = &pablo_hw_dma_ops;

	return DMA_OPS_SUCCESS;
}
EXPORT_SYMBOL_GPL(pablo_hw_dma_client_set_ops);

int pablo_dma_client_create(struct pablo_common_dma_client *dma, void __iomem *base, int id,
			const char *name)
{
	int set_id;

	dma->base = base;
	dma->id = id;

	for (set_id = COREX_SET_A; set_id < COREX_DIRECT; set_id++)
		dma->corex_base[set_id] = dma->base + GET_COREX_OFFSET(set_id);

	strscpy(dma->name, name, sizeof(dma->name));

	return DMA_OPS_SUCCESS;
}
EXPORT_SYMBOL_GPL(pablo_dma_client_create);


/* compatible with common-dma */
int is_hw_dma_get_comp_sbwc_en(u32 sbwc_type, u32 *comp_align)
{
	return 0;
}
EXPORT_SYMBOL_GPL(is_hw_dma_get_comp_sbwc_en);

u32 is_hw_dma_get_payload_stride(u32 comp_sbwc_en, u32 bit_depth, u32 width,
	u32 comp_align_type, u32 quality_control,
	u32 block_width, u32 block_height)
{
	return 0;
}
EXPORT_SYMBOL_GPL(is_hw_dma_get_payload_stride);

u32 is_hw_dma_get_header_stride(u32 width, u32 block_width, u32 align)
{
	return 0;
}
EXPORT_SYMBOL_GPL(is_hw_dma_get_header_stride);

int is_hw_dma_get_bayer_format(u32 memory_bitwidth, u32 pixel_size, u32 hw_format,
			       u32 comp_sbwc_en, bool is_msb, u32 *fmt)
{
	return 0;
}
EXPORT_SYMBOL_GPL(is_hw_dma_get_bayer_format);

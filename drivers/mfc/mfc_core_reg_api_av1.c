/*
 * drivers/media/platform/exynos/mfc/mfc_core_reg_api_av1.c
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/delay.h>

#include "mfc_core_reg_api_av1.h"


static void __mfc_core_print_av1_array(struct mfc_ctx *ctx, void *buf, int num)
{
	struct mfc_dec *dec = ctx->dec_priv;
	int i, ret, idx = 0;
	char *input = (char *)buf;
	char *pbuf_ptr = &dec->av1_film_grain_info_data[0];

	ret = snprintf(pbuf_ptr + idx, (128 - idx), "[FILMGR][Decimal]  ");
	idx += ret;

	for (i = 0; i < num; i++) {
		if (((i != 0) && ((i % 5) == 0)) || idx > 127) {
			dec->av1_film_grain_info_data[127] = 0;
			mfc_ctx_debug(5, "%s\n", dec->av1_film_grain_info_data);
			memset(dec->av1_film_grain_info_data, 0, sizeof(dec->av1_film_grain_info_data));
			pbuf_ptr = &dec->av1_film_grain_info_data[0];
			idx = 0;

			ret = snprintf(pbuf_ptr + idx, (128 - idx), "[FILMGR][Decimal]  ");
			idx += ret;
		}
		ret = snprintf(pbuf_ptr + idx, (128 - idx), "[%02d] %03d,  ", i, input[i]);
		idx += ret;
	}

	if (num != 0)
		mfc_ctx_debug(5, "%s\n", dec->av1_film_grain_info_data);
	else
		mfc_ctx_debug(5, "[FILMGR] -\n");
}

void mfc_core_print_film_grain_info(struct mfc_core *core, struct mfc_ctx *ctx,
		struct av1_film_grain_meta *sei_meta)
{
	mfc_ctx_debug(5, "[FILMGR] ================= Decoder metadata =================\n");

	mfc_ctx_debug(5, "[FILMGR] apply_grain: %d, grain_seed %d\n",
		sei_meta->apply_grain, sei_meta->grain_seed);
	mfc_ctx_debug(5, "[FILMGR] num_y_points: %d, num_cb_points: %d, num_cr_points: %d\n",
		sei_meta->num_y_points, sei_meta->num_cb_points, sei_meta->num_cr_points);
	mfc_ctx_debug(5, "[FILMGR] chroma_scaling_from_luma: %d, grain_scaling_minus_8: %d\n",
		sei_meta->chroma_scaling_from_luma, sei_meta->grain_scaling_minus_8);
	mfc_ctx_debug(5, "[FILMGR] ar_coeff_lag: %d, ar_coeff_shift_minus_6: %d\n",
		sei_meta->ar_coeff_lag, sei_meta->ar_coeff_shift_minus_6);
	mfc_ctx_debug(5, "[FILMGR] cb_mult: %d, cb_luma_mult: %d, cb_offset: %d\n",
		sei_meta->cb_mult, sei_meta->cb_luma_mult, sei_meta->cb_offset);
	mfc_ctx_debug(5, "[FILMGR] cr_mult: %d, cr_luma_mult: %d, cr_offset: %d\n",
		sei_meta->cr_mult, sei_meta->cr_luma_mult, sei_meta->cr_offset);
	mfc_ctx_debug(5, "[FILMGR] grain_scale_shift: %d, overlap_flag: %d\n",
		sei_meta->grain_scale_shift, sei_meta->overlap_flag);
	mfc_ctx_debug(5, "[FILMGR] clip_to_restricted_range: %d, mc_identity: %d\n",
		sei_meta->clip_to_restricted_range, sei_meta->mc_identity);

	mfc_ctx_debug(5, "[FILMGR] DUMP point_y_value[] ---\n");
	__mfc_core_print_av1_array(ctx, (void *)&sei_meta->point_y_value[0],
		sei_meta->num_y_points);
	mfc_ctx_debug(5, "[FILMGR] DUMP point_y_scaling[] ---\n");
	__mfc_core_print_av1_array(ctx, (void *)&sei_meta->point_y_scaling[0],
		sei_meta->num_y_points);
	mfc_ctx_debug(5, "[FILMGR] DUMP point_cb_value[] ---\n");
	__mfc_core_print_av1_array(ctx, (void *)&sei_meta->point_cb_value[0],
		sei_meta->num_cb_points);
	mfc_ctx_debug(5, "[FILMGR] DUMP point_cb_scaling[] ---\n");
	__mfc_core_print_av1_array(ctx, (void *)&sei_meta->point_cb_scaling[0],
		sei_meta->num_cb_points);
	mfc_ctx_debug(5, "[FILMGR] DUMP point_cr_value[] ---\n");
	__mfc_core_print_av1_array(ctx, (void *)&sei_meta->point_cr_value[0],
		sei_meta->num_cr_points);
	mfc_ctx_debug(5, "[FILMGR] DUMP point_cr_scaling[] ---\n");
	__mfc_core_print_av1_array(ctx, (void *)&sei_meta->point_cr_scaling[0],
		sei_meta->num_cr_points);

	mfc_ctx_debug(5, "[FILMGR] DUMP ar_coeffs_y_plus_128[] ---\n");
	__mfc_core_print_av1_array(ctx, (void *)&sei_meta->ar_coeffs_y_plus_128[0],
		AV1_FG_LUM_AR_COEF_SIZE);
	mfc_ctx_debug(5, "[FILMGR] DUMP ar_coeffs_cb_plus_128[] ---\n");
	__mfc_core_print_av1_array(ctx, (void *)&sei_meta->ar_coeffs_cb_plus_128[0],
		AV1_FG_CHR_AR_COEF_SIZE);
	mfc_ctx_debug(5, "[FILMGR] DUMP ar_coeffs_cr_plus_128[] ---\n");
	__mfc_core_print_av1_array(ctx, (void *)&sei_meta->ar_coeffs_cr_plus_128[0],
		AV1_FG_CHR_AR_COEF_SIZE);

	mfc_ctx_debug(5, "[FILMGR] ====================================================\n");
	/* Do not need to dump register */
	if (core->nal_q_handle)
		if (core->nal_q_handle->nal_q_state == NAL_Q_STATE_STARTED)
			return;

	print_hex_dump(KERN_ERR, "[FILMGR] ", DUMP_PREFIX_OFFSET, 32, 4,
			core->regs_base + MFC_REG_D_FILM_GRAIN_0, 0xB0, false);
}

/*
 *
 * D_FILM_GRAIN_1 [15:8]  = POINT_Y_VALUE_0
 * D_FILM_GRAIN_1 [23:16] = POINT_Y_VALUE_1
 * D_FILM_GRAIN_1 [24:31] = POINT_Y_VALUE_2
 * D_FILM_GRAIN_2 [7:0]   = POINT_Y_VALUE_3
 *
 * av1_bitmask_shift[] has L-shift value.
 *
 */
static void __get_av1_point_value_info(struct mfc_core *core, struct mfc_ctx *ctx,
	unsigned char *sei_meta, int num, unsigned int start_addr)
{
	int i;
	unsigned int reg = 0;

	mfc_ctx_debug(5, "[FILMGR] GET point Value info START\n");
	reg = MFC_CORE_READL(start_addr);
	mfc_ctx_debug(5, "[FILMGR] GET point value addr: %#x, val: %#x\n", start_addr, reg);
	for (i = 1; i <= num; i++) {
		if ((i % 4) == 0) {
			reg = MFC_CORE_READL(start_addr + i);
			mfc_ctx_debug(5, "[FILMGR] GET point value addr: %#x, val: %#x\n", start_addr + i, reg);
		}
		sei_meta[i - 1] = (reg >> av1_bitmask_shift[i]) & 0xFF;
	}
}

/*
 *
 * D_FILM_GRAIN_5 [7:0]   = POINT_Y_SCALING_0
 * D_FILM_GRAIN_5 [15:8]  = POINT_Y_SCALING_1
 * D_FILM_GRAIN_5 [23:16] = POINT_Y_SCALING_2
 * D_FILM_GRAIN_5 [24:31] = POINT_Y_SCALING_3
 * D_FILM_GRAIN_6 [7:0]   = POINT_Y_SCALING_4
 *
 * av1_bitmask_shift[] has L-shift value.
 *
 */
static void __get_av1_point_scaling_info(struct mfc_core *core, struct mfc_ctx *ctx,
	char *sei_meta, int num, unsigned int start_addr)
{
	int i;
	unsigned int reg = 0;

	mfc_ctx_debug(5, "[FILMGR] GET scaling Value info START\n");
	for (i = 0; i < num; i++) {
		if ((i % 4) == 0) {
			reg = MFC_CORE_READL(start_addr + i);
			mfc_ctx_debug(5, "[FILMGR] GET scaling value addr: %#x, val: %#x\n", start_addr + i, reg);
		}
		sei_meta[i] = (reg >> av1_bitmask_shift[i]) & 0xFF;
	}
}

static void __get_av1_coeffs_info(struct mfc_core *core, struct mfc_ctx *ctx,
	char *sei_meta, int num, unsigned int start_addr)
{
	int i, j;
	unsigned int reg = 0;

	mfc_ctx_debug(5, "[FILMGR] GET coeffs Value info START\n");
	for (i = 0; i < num; i++) {
		j = i % 4;
		if (j == 0) {
			reg = MFC_CORE_READL(start_addr + i);
			mfc_ctx_debug(5, "[FILMGR] GET coeffes value addr: %#x, val: %#x\n", start_addr + i, reg);
		}
		sei_meta[i] = (reg >> av1_bitmask_shift[j]) & 0xFF;
	}
}

void mfc_core_get_film_grain_info(struct mfc_core *core, struct mfc_ctx *ctx,
		struct av1_film_grain_meta *sei_meta)
{
	unsigned int reg = 0;

	/* from the SFR */
	reg = MFC_CORE_READL(MFC_REG_D_FILM_GRAIN_0);
	mfc_ctx_debug(5, "[FILMGR] D_FILM_GRAIN_[0], val: %#x\n", reg);
	sei_meta->apply_grain = reg & 0x1;
	sei_meta->grain_seed = (reg >> 1) & 0xFFFF;

	reg = MFC_CORE_READL(MFC_REG_D_FILM_GRAIN_1);
	mfc_ctx_debug(5, "[FILMGR] D_FILM_GRAIN_[1], val: %#x\n", reg);
	sei_meta->num_y_points = reg & 0xF;

	reg = MFC_CORE_READL(MFC_REG_D_FILM_GRAIN_9);
	mfc_ctx_debug(5, "[FILMGR] D_FILM_GRAIN_[9], val: %#x\n", reg);
	sei_meta->num_cb_points = reg & 0xF;

	reg = MFC_CORE_READL(MFC_REG_D_FILM_GRAIN_15);
	mfc_ctx_debug(5, "[FILMGR] D_FILM_GRAIN_[15], val: %#x\n", reg);
	sei_meta->num_cr_points = reg & 0xF;

	reg = MFC_CORE_READL(MFC_REG_D_FILM_GRAIN_8);
	mfc_ctx_debug(5, "[FILMGR] D_FILM_GRAIN_[8], val: %#x\n", reg);
	sei_meta->chroma_scaling_from_luma = (reg >> 16) & 0x1;

	reg = MFC_CORE_READL(MFC_REG_D_FILM_GRAIN_21);
	mfc_ctx_debug(5, "[FILMGR] D_FILM_GRAIN_[21], val: %#x\n", reg);
	sei_meta->grain_scaling_minus_8 = reg & 0x3;
	sei_meta->ar_coeff_lag = (reg >> 0x2) & 0x3;

	reg = MFC_CORE_READL(MFC_REG_D_FILM_GRAIN_42);
	mfc_ctx_debug(5, "[FILMGR] D_FILM_GRAIN_[42], val: %#x\n", reg);
	sei_meta->ar_coeff_shift_minus_6 = reg & 0x3;
	sei_meta->grain_scale_shift = (reg >> 2) & 0x3;
	sei_meta->cb_mult = (reg >> 4) & 0xFF;
	sei_meta->cb_luma_mult = (reg >> 12) & 0xFF;
	sei_meta->cb_offset = (reg >> 20) & 0x1FF;

	reg = MFC_CORE_READL(MFC_REG_D_FILM_GRAIN_43);
	mfc_ctx_debug(5, "[FILMGR] D_FILM_GRAIN_[43], val: %#x\n", reg);
	sei_meta->cr_mult = reg & 0xFF;
	sei_meta->cr_luma_mult = (reg >> 8) & 0xFF;
	sei_meta->cr_offset = (reg >> 16) & 0x1FF;
	sei_meta->overlap_flag = (reg >> 25) & 0x1;
	sei_meta->clip_to_restricted_range = (reg >> 26) & 0x1;
	sei_meta->mc_identity = (reg >> 27) & 0x1;


	__get_av1_point_value_info(core, ctx, &sei_meta->point_y_value[0],
		AV1_FG_LUM_POS_SIZE, MFC_REG_D_FILM_GRAIN_1);
	__get_av1_point_value_info(core, ctx, &sei_meta->point_cb_value[0],
		AV1_FG_CHR_POS_SIZE, MFC_REG_D_FILM_GRAIN_9);
	__get_av1_point_value_info(core, ctx, &sei_meta->point_cr_value[0],
		AV1_FG_CHR_POS_SIZE, MFC_REG_D_FILM_GRAIN_15);

	__get_av1_point_scaling_info(core, ctx, &sei_meta->point_y_scaling[0],
		AV1_FG_LUM_POS_SIZE, MFC_REG_D_FILM_GRAIN_5);
	__get_av1_point_scaling_info(core, ctx, &sei_meta->point_cb_scaling[0],
		AV1_FG_CHR_POS_SIZE, MFC_REG_D_FILM_GRAIN_12);
	__get_av1_point_scaling_info(core, ctx, &sei_meta->point_cr_scaling[0],
		AV1_FG_CHR_POS_SIZE, MFC_REG_D_FILM_GRAIN_18);

	__get_av1_coeffs_info(core, ctx, &sei_meta->ar_coeffs_y_plus_128[0],
		AV1_FG_LUM_AR_COEF_SIZE, MFC_REG_D_FILM_GRAIN_22);
	__get_av1_coeffs_info(core, ctx, &sei_meta->ar_coeffs_cb_plus_128[0],
		AV1_FG_CHR_AR_COEF_SIZE, MFC_REG_D_FILM_GRAIN_28);
	__get_av1_coeffs_info(core, ctx, &sei_meta->ar_coeffs_cr_plus_128[0],
		AV1_FG_CHR_AR_COEF_SIZE, MFC_REG_D_FILM_GRAIN_35);

	if (core->dev->debugfs.debug_level >= 5)
		mfc_core_print_film_grain_info(core, ctx, sei_meta);

}

void mfc_core_get_film_grain_raw(struct mfc_core *core, struct mfc_ctx *ctx, int index)
{
	struct mfc_dec *dec = ctx->dec_priv;
	int i;

	mfc_ctx_debug(2, "[FILMGR get] index %d\n", index);

	for (i = 0; i < 44; i++)
		dec->FilmGrain[index][i] = MFC_CORE_READL(MFC_REG_D_FILM_GRAIN_0 + (i * 4));

	if (ctx->dev->debugfs.debug_level >= 5)
		print_hex_dump(KERN_ERR, "[FILMGR get] ", DUMP_PREFIX_OFFSET, 32, 4,
				core->regs_base + MFC_REG_D_FILM_GRAIN_0, 0xB0, false);
}

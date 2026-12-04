/*
 * drivers/media/platform/exynos/mfc/mfc_core_nal_q_adv.c
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "mfc_rm.h"

#include "mfc_core_nal_q.h"
#include "mfc_core_pm.h"
#include "mfc_core_otf.h"
#include "mfc_core_sync.h"

#include "mfc_core_reg_api.h"
#include "mfc_core_reg_api_av1.h"
#include "mfc_core_hw_reg_api.h"

#include "base/mfc_sched.h"
#include "base/mfc_rate_calculate.h"
#include "base/mfc_qos.h"
#include "base/mfc_queue.h"
#include "base/mfc_mem.h"
#include "base/mfc_batch.h"

/*
 *
 * pOutStr->FilmGrain[1] [15:8]  = POINT_Y_VALUE_0
 * pOutStr->FilmGrain[1] [23:16] = POINT_Y_VALUE_1
 * pOutStr->FilmGrain[1] [24:31] = POINT_Y_VALUE_2
 * pOutStr->FilmGrain[2] [7:0]   = POINT_Y_VALUE_3
 *
 * av1_bitmask_shift[] has L-shift value.
 *
 */
static void __get_nal_q_av1_point_value_info(struct mfc_core *core, struct mfc_ctx *ctx,
	DecoderOutputStr *pOutStr, unsigned char *sei_meta, int num, unsigned int start_addr)
{
	int i, j = start_addr;
	unsigned int reg = 0;

	mfc_ctx_debug(5, "[NALQ][FILMGR] GET point Value info START\n");
	reg = pOutStr->FilmGrain[j];
	mfc_ctx_debug(5, "[NALQ][FILMGR] GET point value addr: [%#x], val: %#x\n", j, reg);
	for (i = 1; i <= num; i++) {
		if ((i % 4) == 0) {
			j++;
			reg = pOutStr->FilmGrain[j];
			mfc_ctx_debug(5, "[NALQ][FILMGR] GET point value addr: [%#x], val: %#x\n",
				j, reg);
		}
		sei_meta[i - 1] = (reg >> av1_bitmask_shift[i]) & 0xFF;
	}
}

/*
 *
 * pOutStr->FilmGrain[5] [7:0]   = POINT_Y_SCALING_0
 * pOutStr->FilmGrain[5] [15:8]  = POINT_Y_SCALING_1
 * pOutStr->FilmGrain[5] [23:16] = POINT_Y_SCALING_2
 * pOutStr->FilmGrain[5] [24:31] = POINT_Y_SCALING_3
 * pOutStr->FilmGrain[6] [7:0]   = POINT_Y_SCALING_4
 *
 * av1_bitmask_shift[] has L-shift value.
 *
 */
static void __get_nal_q_av1_point_scaling_info(struct mfc_core *core, struct mfc_ctx *ctx,
	DecoderOutputStr *pOutStr, char *sei_meta, int num, unsigned int start_addr)
{
	int i, j = start_addr;
	unsigned int reg = 0;

	mfc_ctx_debug(5, "[NALQ][FILMGR] GET scaling Value info START\n");
	for (i = 0; i < num; i++) {
		if ((i % 4) == 0) {
			reg = pOutStr->FilmGrain[j];
			mfc_ctx_debug(5, "[NALQ][FILMGR] GET scaling value addr: [%#x], val: %#x\n",
				j, reg);
			j++;
		}
		sei_meta[i] = (reg >> av1_bitmask_shift[i]) & 0xFF;
	}
}

static void __get_nal_q_av1_coeffs_info(struct mfc_core *core, struct mfc_ctx *ctx,
	DecoderOutputStr *pOutStr, char *sei_meta, int num, unsigned int start_addr)
{
	int i, j, k = start_addr;
	unsigned int reg = 0;

	mfc_ctx_debug(5, "[NALQ][FILMGR] GET coeffs Value info START\n");
	for (i = 0; i < num; i++) {
		j = i % 4;
		if (j == 0) {
			reg = pOutStr->FilmGrain[k];
			mfc_ctx_debug(5, "[NALQ][FILMGR] GET coeffes value addr: [%#x], val: %#x\n",
				k, reg);
			k++;
		}
		sei_meta[i] = (reg >> av1_bitmask_shift[j]) & 0xFF;
	}
}

void mfc_core_nal_q_get_film_grain_info(struct mfc_core *core, struct mfc_ctx *ctx,
			DecoderOutputStr *pOutStr, struct av1_film_grain_meta *sei_meta)
{
	unsigned int reg = 0;

	/* from the DecoderOutputStr */
	reg = pOutStr->FilmGrain[0];
	mfc_ctx_debug(5, "[NALQ][FILMGR] D_FILM_GRAIN_[0], val: %#x\n", reg);
	sei_meta->apply_grain = reg & 0x1;
	sei_meta->grain_seed = (reg >> 1) & 0xFFFF;

	sei_meta->num_y_points = pOutStr->FilmGrain[1] & 0xF;
	mfc_ctx_debug(5, "[NALQ][FILMGR] D_FILM_GRAIN_[1], val: %#x\n", pOutStr->FilmGrain[1]);
	sei_meta->num_cb_points = pOutStr->FilmGrain[9] & 0xF;
	mfc_ctx_debug(5, "[NALQ][FILMGR] D_FILM_GRAIN_[9], val: %#x\n", pOutStr->FilmGrain[9]);
	sei_meta->num_cr_points = pOutStr->FilmGrain[15] & 0xF;
	mfc_ctx_debug(5, "[NALQ][FILMGR] D_FILM_GRAIN_[15], val: %#x\n", pOutStr->FilmGrain[15]);

	reg = pOutStr->FilmGrain[8];
	mfc_ctx_debug(5, "[NALQ][FILMGR] D_FILM_GRAIN_[8], val: %#x\n", reg);
	sei_meta->chroma_scaling_from_luma = (reg >> 16) & 0x1;

	reg = pOutStr->FilmGrain[21];
	mfc_ctx_debug(5, "[NALQ][FILMGR] D_FILM_GRAIN_[21], val: %#x\n", reg);
	sei_meta->grain_scaling_minus_8 = reg & 0x3;
	sei_meta->ar_coeff_lag = (reg >> 0x2) & 0x3;

	reg = pOutStr->FilmGrain[42];
	mfc_ctx_debug(5, "[NALQ][FILMGR] D_FILM_GRAIN_[42], val: %#x\n", reg);
	sei_meta->ar_coeff_shift_minus_6 = reg & 0x3;
	sei_meta->grain_scale_shift = (reg >> 2) & 0x3;
	sei_meta->cb_mult = (reg >> 4) & 0xFF;
	sei_meta->cb_luma_mult = (reg >> 12) & 0xFF;
	sei_meta->cb_offset = (reg >> 20) & 0x1FF;

	reg = pOutStr->FilmGrain[43];
	mfc_ctx_debug(5, "[NALQ][FILMGR] D_FILM_GRAIN_[43], val: %#x\n", reg);
	sei_meta->cr_mult = reg & 0xFF;
	sei_meta->cr_luma_mult = (reg >> 8) & 0xFF;
	sei_meta->cr_offset = (reg >> 16) & 0x1FF;
	sei_meta->overlap_flag = (reg >> 25) & 0x1;
	sei_meta->clip_to_restricted_range = (reg >> 26) & 0x1;
	sei_meta->mc_identity = (reg >> 27) & 0x1;

	__get_nal_q_av1_point_value_info(core, ctx, pOutStr,
		&sei_meta->point_y_value[0], AV1_FG_LUM_POS_SIZE, 1);
	__get_nal_q_av1_point_value_info(core, ctx, pOutStr,
		&sei_meta->point_cb_value[0], AV1_FG_CHR_POS_SIZE, 9);
	__get_nal_q_av1_point_value_info(core, ctx, pOutStr,
		&sei_meta->point_cr_value[0], AV1_FG_CHR_POS_SIZE, 15);

	__get_nal_q_av1_point_scaling_info(core, ctx, pOutStr,
		&sei_meta->point_y_scaling[0], AV1_FG_LUM_POS_SIZE, 5);
	__get_nal_q_av1_point_scaling_info(core, ctx, pOutStr,
		&sei_meta->point_cb_scaling[0], AV1_FG_CHR_POS_SIZE, 12);
	__get_nal_q_av1_point_scaling_info(core, ctx, pOutStr,
		&sei_meta->point_cr_scaling[0], AV1_FG_CHR_POS_SIZE, 18);

	__get_nal_q_av1_coeffs_info(core, ctx, pOutStr,
		&sei_meta->ar_coeffs_y_plus_128[0], AV1_FG_LUM_AR_COEF_SIZE, 22);
	__get_nal_q_av1_coeffs_info(core, ctx, pOutStr,
		&sei_meta->ar_coeffs_cb_plus_128[0], AV1_FG_CHR_AR_COEF_SIZE, 28);
	__get_nal_q_av1_coeffs_info(core, ctx, pOutStr,
		&sei_meta->ar_coeffs_cr_plus_128[0], AV1_FG_CHR_AR_COEF_SIZE, 35);

	if (core->dev->debugfs.debug_level >= 5)
		mfc_core_print_film_grain_info(core, ctx, sei_meta);
}

void mfc_core_nal_q_get_film_grain_raw(DecoderOutputStr *pOutStr, struct mfc_ctx *ctx,
		int index)
{
	struct mfc_dec *dec = ctx->dec_priv;
	int i;

	for (i = 0; i < 44; i++)
		dec->FilmGrain[index][i] = pOutStr->FilmGrain[i];

	if (ctx->dev->debugfs.debug_level >= 5)
		print_hex_dump(KERN_ERR, "[FILMGR get] ", DUMP_PREFIX_OFFSET, 32, 4,
				&pOutStr->FilmGrain[i], 0xB0, false);
}

void mfc_core_nal_q_handle_plugin_buf(struct mfc_ctx *ctx, struct mfc_buf *mfc_buf)
{
	struct mfc_dec *dec = ctx->dec_priv;

	if (!mfc_buf)
		return;

	if (mfc_buf->dpb_index != -1) {
		mutex_lock(&dec->dpb_mutex);
		dec->dynamic_set &= ~(1UL << mfc_buf->dpb_index);
		dec->dpb_table_used |= (1UL << mfc_buf->dpb_index);
		mfc_ctx_debug(2, "[PLUGIN] src index: %d used %#lx, dst index %d used %#lx\n",
				mfc_buf->dpb_index, dec->dpb_table_used,
				mfc_buf->vb.vb2_buf.index, dec->plugin_used);
		mutex_unlock(&dec->dpb_mutex);

		mfc_buf = mfc_get_move_buf_index(ctx, &ctx->plugin_buf_queue,
				&ctx->dst_buf_nal_queue, mfc_buf->dpb_index,
				MFC_BUF_RESET_USED);
		if (!mfc_buf) {
			mfc_ctx_err("[PLUGIN] there is no buffer for post processing\n");
			return;
		}

		mfc_rm_request_work(ctx->dev, MFC_WORK_POST_PROCESSING, ctx);
	} else {
		mfc_ctx_debug(3, "[PLUGIN] src index for post processing is invalid\n");
	}
}

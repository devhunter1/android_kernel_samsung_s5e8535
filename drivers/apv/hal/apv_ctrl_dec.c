// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/hal/apv_ctrl_dec.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_ctrl_dec.h"

#include "helper/apv_debug.h"

static int apv_ctrl_dec_apply_ctrls_val(apv_per_buf_ctrl *pbc, void * data, unsigned int idx)
{
	int ret = 0;

	apv_debug_enter();

	ret = apv_ctrl_apply_ctrls_val(pbc, data, idx);

	apv_debug_leave();
	return ret;
}

static int apv_ctrl_dec_retrieve_ctrls_val(apv_per_buf_ctrl *pbc, void * data, unsigned int idx)
{
	int ret = 0;

	apv_debug_enter();

	ret = apv_ctrl_retrieve_ctrls_val(pbc, data, idx);

	apv_debug_leave();
	return ret;
}

apv_ctrls_ops decoder_ctrls_ops = {
	.init_ctx_ctrls			= apv_ctrl_init_ctx_ctrls,
	.cleanup_ctx_ctrls		= apv_ctrl_cleanup_ctx_ctrls,

	.init_buf_ctrls			= apv_ctrl_init_buf_ctrls,
	.reset_all_src_buf_ctrls	= apv_ctrl_reset_all_src_buf_ctrls,
	.reset_all_dst_buf_ctrls	= apv_ctrl_reset_all_dst_buf_ctrls,
	.cleanup_buf_ctrls		= apv_ctrl_cleanup_buf_ctrls,

	.set_ctx_ctrl_val		= apv_ctrl_set_ctx_ctrl_val,
	.get_ctx_ctrl_val		= apv_ctrl_get_ctx_ctrl_val,

	.to_buf_ctrls			= apv_ctrl_to_buf_ctrls,
	.to_ctx_ctrls			= apv_ctrl_to_ctx_ctrls,

	.apply_ctrls_val		= apv_ctrl_dec_apply_ctrls_val,
	.retrieve_ctrls_val		= apv_ctrl_dec_retrieve_ctrls_val,

	.set_buf_ctrl_val		= apv_ctrl_set_buf_ctrl_val,
	.get_buf_ctrl_val		= apv_ctrl_get_buf_ctrl_val,
};

apv_ctrls_ops *apv_get_dec_ctrl_ops(void)
{
	return &decoder_ctrls_ops;
}

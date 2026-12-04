// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/hal/apv_platdata.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "apv_platdata.h"

static int __apv_parse_qos_platdata(struct device_node *np, char *node_name,
	struct apv_qos_entry *qosdata)
{
	int ret = 0;
	struct device_node *np_qos;

	np_qos = of_find_node_by_name(np, node_name);
	if (!np_qos) {
		pr_err("%s: could not find apv_qos_platdata node\n", node_name);
		return -EINVAL;
	}

	of_property_read_u32(np_qos, "thrd_mb", &qosdata->threshold_mb);
	of_property_read_u32(np_qos, "freq_m2m", &qosdata->freq_m2m);
	of_property_read_u32(np_qos, "freq_int", &qosdata->freq_int);
	of_property_read_u32(np_qos, "freq_mif", &qosdata->freq_mif);
	of_property_read_u32(np_qos, "time_fw", &qosdata->time_fw);

	return ret;
}

void apv_platdata_parse_dt(apv_platdata *pdata, struct device_node *np, struct device *device)
{
	apv_mem_management_table* mem_table = &pdata->mem_mgnt_table;
	apv_qos_management_table* qos_table = &pdata->qos_mgnt_table;

	struct device_node *np_qos;
	char node_name[50];
	int i;

	if (!np)
		return;

	/* APV DVA reservation start address and DMA bit mask */
	of_property_read_u32(np, "reserved_start", &mem_table->reserved_start);
	of_property_read_u32(np, "dma_bit_mask", &mem_table->dma_bit_mask);

	/* APV registers */
	of_property_read_u32(np, "ip_ver", &pdata->ip_ver);

	/* Debug_mode */
	of_property_read_u32(np, "debug_mode", &pdata->debug_mode);

	/* HWACG */
	of_property_read_u32(np, "support_hwacg", &pdata->support_hwacg);

	/* Encoder default parameters - begin*/
	/* ENC_OPTIONS */
	of_property_read_u32(np, "strm_copy_by_fw_delay", &pdata->enc_params.enc_options.strm_copy_by_fw_delay);

	/* RC_CTRL	*/
	of_property_read_u32(np, "tile_ext_qp_enable", &pdata->enc_params.rc_ctrl.tile_ext_qp_enable);
	of_property_read_u32(np, "rc_enable", &pdata->enc_params.rc_ctrl.rc_enable);
	of_property_read_u32(np, "q_matrix_enable", &pdata->enc_params.rc_ctrl.q_matrix_enable);
	of_property_read_u32(np, "tile_cr_qp", &pdata->enc_params.rc_ctrl.tile_cr_qp);
	of_property_read_u32(np, "tile_cb_qp", &pdata->enc_params.rc_ctrl.tile_cb_qp);
	of_property_read_u32(np, "tile_qp", &pdata->enc_params.rc_ctrl.tile_qp);

	/* FRAME_RATE */
	of_property_read_u32(np, "frame_rate_resolution", &pdata->enc_params.fps.frame_rate_resolution);
	of_property_read_u32(np, "frame_delta", &pdata->enc_params.fps.frame_delta);

	/* BIT_RATE */
	of_property_read_u32(np, "bit_rate", &pdata->enc_params.bit_rate);

	/* FRAME_INFO_0 */
	of_property_read_u32(np, "band_idc", &pdata->enc_params.frame_info_0.band_idc);
	of_property_read_u32(np, "chroma_format_idc", &pdata->enc_params.frame_info_0.chroma_format_idc);
	of_property_read_u32(np, "bit_depth_minus8", &pdata->enc_params.frame_info_0.bit_depth_minus8);
	of_property_read_u32(np, "enc_level", &pdata->enc_params.frame_info_0.enc_level);
	of_property_read_u32(np, "enc_profile", &pdata->enc_params.frame_info_0.enc_profile);

	/* FRAME_INFO_1 */
	of_property_read_u32(np, "mastering_display_info_enable", &pdata->enc_params.frame_info_1.mastering_display_info_enable);
	of_property_read_u32(np, "cll_info_enable", &pdata->enc_params.frame_info_1.cll_info_enable);
	of_property_read_u32(np, "hdr10_plus_enable", &pdata->enc_params.frame_info_1.hdr10_plus_enable);
	of_property_read_u32(np, "enable_strm_copy_by_fw", &pdata->enc_params.frame_info_1.enable_strm_copy_by_fw);
	of_property_read_u32(np, "enable_tile_size_in_fh_flag", &pdata->enc_params.frame_info_1.enable_tile_size_in_fh_flag);
	of_property_read_u32(np, "disable_raw_format", &pdata->enc_params.frame_info_1.disable_raw_format);
	of_property_read_u32(np, "capture_time_distance", &pdata->enc_params.frame_info_1.capture_time_distance);
	of_property_read_u32(np, "num_row_tile_minus1", &pdata->enc_params.frame_info_1.num_row_tile_minus1);
	of_property_read_u32(np, "num_col_tile_minus1", &pdata->enc_params.frame_info_1.num_col_tile_minus1);
	/* Encoder default parameters - end*/

	/* Memlog size */
	of_property_read_u32(np, "memlog_size", &mem_table->memlog_size);
	of_property_read_u32(np, "memlog_sfr_size", &mem_table->memlog_sfr_size);

	/* APV IOVA threshold */
	of_property_read_u32(np, "iova_threshold", &mem_table->iova_threshold);

	/* APV bandwidth information */
	of_property_read_u32_array(np, "bw_enc", &qos_table->bw_info.bw_enc.peak, 3);
	of_property_read_u32_array(np, "bw_dec", &qos_table->bw_info.bw_dec.peak, 3);

	of_property_read_u32_array(np, "sbwc_bw_enc", &qos_table->bw_info_sbwc.bw_enc.peak, 3);
	of_property_read_u32_array(np, "sbwc_bw_dec", &qos_table->bw_info_sbwc.bw_dec.peak, 3);

	/* QoS */
	of_property_read_u32(np, "num_default_qos_steps", &qos_table->num_default_qos_steps);
	of_property_read_u32(np, "num_encoder_qos_steps", &qos_table->num_encoder_qos_steps);
	of_property_read_u32(np, "max_mb", &qos_table->max_mb);
	of_property_read_u32(np, "max_hw_mb", &qos_table->max_hw_mb);
	of_property_read_u32(np, "weight_non_sbwc", &qos_table->weight_non_sbwc);
	of_property_read_u32(np, "weight_tile_step", &qos_table->weight_tile_step);

	qos_table->default_qos_table = devm_kzalloc(device,
			sizeof(apv_qos_entry) * qos_table->num_default_qos_steps, GFP_KERNEL);
	for (i = 0; i < qos_table->num_default_qos_steps; i++) {
		snprintf(node_name, sizeof(node_name), "apv_d_qos_variant_%d", i);
		__apv_parse_qos_platdata(np, node_name, &qos_table->default_qos_table[i]);
	}

	qos_table->encoder_qos_table = devm_kzalloc(device,
			sizeof(apv_qos_entry) * qos_table->num_encoder_qos_steps, GFP_KERNEL);
	for (i = 0; i < qos_table->num_encoder_qos_steps; i++) {
		snprintf(node_name, sizeof(node_name), "apv_e_qos_variant_%d", i);
		__apv_parse_qos_platdata(np, node_name, &qos_table->encoder_qos_table[i]);
	}

	/* performance boost mode */
	qos_table->qos_boost_entry = devm_kzalloc(device, sizeof(apv_qos_boost_entry), GFP_KERNEL);
	np_qos = of_find_node_by_name(np, "apv_perf_boost_table");
	if (!np_qos) {
		dev_err(device, "[QoS][BOOST] could not find apv_perf_boost_table node\n");
		return;
	}

	of_property_read_u32(np_qos, "num_cluster", &qos_table->qos_boost_entry->num_cluster);
	of_property_read_u32_array(np_qos, "num_cpu",
			&qos_table->qos_boost_entry->num_cpu[0], qos_table->qos_boost_entry->num_cluster);
	of_property_read_u32_array(np_qos, "freq_cluster",
			&qos_table->qos_boost_entry->freq_cluster[0], qos_table->qos_boost_entry->num_cluster);
	of_property_read_u32(np_qos, "freq_int", &qos_table->qos_boost_entry->freq_int);
	of_property_read_u32(np_qos, "freq_mif", &qos_table->qos_boost_entry->freq_mif);
}

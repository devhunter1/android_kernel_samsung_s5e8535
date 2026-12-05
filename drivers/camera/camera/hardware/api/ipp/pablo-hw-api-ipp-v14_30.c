// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/kernel.h>
#include <linux/delay.h>
#include <dt-bindings/camera/exynos_is_dt.h>

#include "pablo-hw-api-common.h"
#include "pablo-hw-api-ipp.h"
#include "sfr/pablo-sfr-ipp-v14_30.h"
#include "is-stripe.h"
#include "pablo-debug.h"

/* COREX SRAM(shadowed) register read/write */
#define IPP_SET_R(base, R, val) \
	is_hw_set_reg((base + IPP_COREX_SDW_OFFSET), &ipp_regs[R], val)
#define IPP_GET_R_COREX(base, R) \
	is_hw_get_reg((base + IPP_COREX_SDW_OFFSET), &ipp_regs[R])
#define IPP_SET_F(base, R, F, val) \
	is_hw_set_field((base + IPP_COREX_SDW_OFFSET), &ipp_regs[R],\
			&ipp_fields[F], val)

/* IP register direct read/write */
#define IPP_SET_R_DIRECT(base, R, val) \
	is_hw_set_reg(base, &ipp_regs[R], val)
#define IPP_GET_R(base, R) \
	is_hw_get_reg(base, &ipp_regs[R])
#define IPP_SET_F_DIRECT(base, R, F, val) \
	is_hw_set_field(base, &ipp_regs[R], &ipp_fields[F], val)
#define IPP_GET_F(base, R, F) \
	is_hw_get_field(base, &ipp_regs[R], &ipp_fields[F])
#define IPP_SET_V(reg_val, F, val) \
	is_hw_set_field_value(reg_val, &ipp_fields[F], val)
#define IPP_GET_V(reg_val, F) \
	is_hw_get_field_value(reg_val, &ipp_fields[F])

#define IPP_TRY_COUNT			10000


struct ipp_hw_dma {
	enum ipp_dma_id dma_id;
	enum is_ipp_reg_name reg_id;
	char *name;
};

static const struct ipp_hw_dma ipp_dmas[IPP_DMA_NUM] = {
	{IPP_DMA_NONE,		IPP_REG_CNT,				"DMA_NONE"},
	{IPP_R_BYR,		IPP_R_BYR_RDMABYRIN_CLIENT_ENABLE,	"R_BYR"},
	{IPP_W_ZSL,		IPP_R_STAT_WDMAZSL_CLIENT_ENABLE,	"W_ZSL"},
	{IPP_W_STRP,		IPP_R_STAT_WDMASTRP_CLIENT_ENABLE,	"W_STRP"},
	{IPP_W_THSTAT,		IPP_R_STAT_WDMAMERGED_CLIENT_ENABLE,	"W_THSTAT"},
	{IPP_W_GRID_ZSL,	IPP_R_STAT_WDMADRCGRID0_CLIENT_ENABLE,	"W_GRID_ZSL"},
	{IPP_W_GRID_STRP,	IPP_R_STAT_WDMADRCGRID1_CLIENT_ENABLE,	"W_GRID_STRP"},
};

static const struct ipp_stat_buf_info stat_buf_info[IS_IPP_SUBDEV_NUM] = {
	[IS_IPP_CDAF] = { .w = 181, .h = 1, .bpp = 32, .num = 1 },
	[IS_IPP_STAT] = { .w = 118784, .h = 1, .bpp = 8, .num = 1 },
	[IS_IPP_DUMMY] = { .w = 4080, .h = 3060, .bpp = 8, .num = 1 },
};

int ipp_hw_g_stat_size(u32 sd_id, struct ipp_stat_buf_info *info)
{
	if (sd_id >= IS_IPP_SUBDEV_NUM)
		return -EINVAL;

	if (!stat_buf_info[sd_id].num)
		return -EINVAL;

	*info = stat_buf_info[sd_id];

	return 0;
}

u32 ipp_hw_g_reg_cnt(void)
{
	return IPP_REG_CNT;
}

static __always_inline int _ipp_hw_wait_idle(void __iomem *base)
{
	u32 try_cnt = 0;

	while (!IPP_GET_F(base, IPP_R_IDLENESS_STATUS, IPP_F_IDLENESS_STATUS)) {
		udelay(3); /* 3us * 10000 = 30ms */

		if (++try_cnt >= IPP_TRY_COUNT) {
			err_hw("[IPP] Failed to wait idle");

			return -EBUSY;
		}

		dbg_hw(2, "[IPP]%s: try_cnt %d\n", __func__, try_cnt);
	}

	return 0;
}

static void _ipp_hw_s_cinfifo(void __iomem *base, bool enable, u32 width, u32 height)
{
	if (!enable) {
		IPP_SET_F(base, IPP_R_BYR_CINFIFO_CINFIFO_ENABLE, IPP_F_BYR_CINFIFO_ENABLE, 0);
		return;
	}

	/*
	 * 0x0 - Start frame ASAP
	 * 0x1 - Start frame upon cinfifo detection (VVALID rise)
	 */
	IPP_SET_F(base, IPP_R_IP_USE_CINFIFO_FRAME_START_IN, IPP_F_IP_USE_CINFIFO_FRAME_START_IN, 1);

	/* vector value */
	IPP_SET_F(base, IPP_R_BYR_CINFIFO_T1_INTERVAL, IPP_F_BYR_CINFIFO_T1_INTERVAL, 100);
	IPP_SET_F(base, IPP_R_BYR_CINFIFO_T2_INTERVAL, IPP_F_BYR_CINFIFO_T2_INTERVAL, 5);
	IPP_SET_F(base, IPP_R_BYR_CINFIFO_T3_INTERVAL, IPP_F_BYR_CINFIFO_T3_INTERVAL, 36);
	IPP_SET_F(base, IPP_R_BYR_CINFIFO_T4_INTERVAL, IPP_F_BYR_CINFIFO_T4_INTERVAL, 6);
	IPP_SET_F(base, IPP_R_BYR_CINFIFO_T5_INTERVAL, IPP_F_BYR_CINFIFO_T5_INTERVAL, 9);

	/*
	 * 0x0 - t2 interval will last at least until frame_start signal will arrive
	 * 0x1 - t2 interval wait for frame_start is disabled
	 */
	IPP_SET_F(base, IPP_R_BYR_CINFIFO_T2_WAIT_FOR_FS, IPP_F_BYR_CINFIFO_T2_DISABLE_WAIT_FOR_FS, 1);

	IPP_SET_F_DIRECT(base, IPP_R_BYR_CINFIFO_ERROR_ENABLE, IPP_F_BYR_CINFIFO_COL_ERROR_EN, 1);
	IPP_SET_F_DIRECT(base, IPP_R_BYR_CINFIFO_ERROR_ENABLE, IPP_F_BYR_CINFIFO_LINE_ERROR_EN, 1);
	IPP_SET_F_DIRECT(base, IPP_R_BYR_CINFIFO_ERROR_ENABLE, IPP_F_BYR_CINFIFO_TOTAL_SIZE_ERROR_EN, 1);

	IPP_SET_F(base, IPP_R_BYR_CINFIFO_IMAGE_DIMENSIONS, IPP_F_BYR_CINFIFO_IMAGE_WIDTH, width);
	IPP_SET_F(base, IPP_R_BYR_CINFIFO_IMAGE_DIMENSIONS, IPP_F_BYR_CINFIFO_IMAGE_HEIGHT, height);

	IPP_SET_F(base, IPP_R_BYR_CINFIFO_CINFIFO_ENABLE, IPP_F_BYR_CINFIFO_ENABLE, 1);
}

/*
 * CHAIN_CONFIG
 */
int ipp_hw_s_input(void __iomem *base, enum ipp_input_path input, u32 width, u32 height)
{
	u32 cinfifo_en;

	/*
	 * 0 - CIN
	 * 1 - STRGEN
	 * 2 - DMA
	 */
	switch (input) {
	case OTF:
		cinfifo_en = 1;
		break;
	case STRGEN:
	case DMA:
		cinfifo_en = 0;
		break;
	default:
		err_hw("[IPP] Invalid s_input %d", input);
		return -ERANGE;
	}

	IPP_SET_F(base, IPP_R_IP_CHAIN_INPUT_SELECT,
			IPP_F_IP_CHAIN_INPUT_SELECT, input);

	_ipp_hw_s_cinfifo(base, cinfifo_en, width, height);

	return 0;

}

int ipp_hw_s_format(void __iomem *base, u32 width, u32 height,
		enum ipp_input_bitwidth bitwidth)
{
	return 0;
}

void ipp_hw_s_default_blk_cfg(void __iomem *base)
{
	IPP_SET_F(base, IPP_R_BYR_CROP0_BYPASS, IPP_F_BYR_CROP0_BYPASS, 1);
	IPP_SET_F(base, IPP_R_BYR_BITMASK_BYPASS, IPP_F_BYR_BITMASK_BYPASS, 1);
	IPP_SET_F(base, IPP_R_BYR_BLC_BYPASS, IPP_F_BYR_BLC_BYPASS, 1);
	IPP_SET_F(base, IPP_R_BYR_CGRAS_BYPASS, IPP_F_BYR_CGRAS_BYPASS, 1);
	IPP_SET_F(base, IPP_R_BYR_DESPECKLE_BYPASS, IPP_F_BYR_DESPECKLE_BYPASS, 1);
	IPP_SET_F(base, IPP_R_BYR_RGBYHIST_BYPASS, IPP_F_BYR_RGBYHIST_BYPASS, 1);
	IPP_SET_F(base, IPP_R_BYR_THSTAT_BYPASS, IPP_F_BYR_THSTAT_BYPASS, 1);
	IPP_SET_F(base, IPP_R_BYR_WBG_BYPASS, IPP_F_BYR_WBG_BYPASS, 1);
	IPP_SET_F(base, IPP_R_BYR_PREGAMMA_BYPASS, IPP_F_BYR_PREGAMMA_BYPASS, 1);
	IPP_SET_F(base, IPP_R_BDS_BYPASS, IPP_F_BYR_BDS_BYPASS, 1);
	IPP_SET_F(base, IPP_R_BYR_CDAF_BYPASS, IPP_F_BYR_CDAF_BYPASS, 1);
	IPP_SET_F(base, IPP_R_BYR_DRCCLCT_BYPASS, IPP_F_BYR_DRCCLCT_BYPASS, 1);
	IPP_SET_F(base, IPP_R_BYR_CROP2_BYPASS, IPP_F_BYR_CROP2_BYPASS, 1);
}

static __always_inline void _ipp_hw_wait_corex_idle(void __iomem *base)
{
	u32 try_cnt = 0;

	while (IPP_GET_F(base, IPP_R_COREX_STATUS_0, IPP_F_COREX_BUSY_0)) {
		udelay(1);

		if (++try_cnt >= IPP_TRY_COUNT) {
			err_hw("[IPP] Failed to wait COREX idle");
			break;
		}

		dbg_hw(2, "[IPP]%s: try_cnt %d\n", __func__, try_cnt);
	}
}

static void _ipp_hw_s_corex_enable(void __iomem *base, bool enable)
{
	u32 i;

	if (!enable) {
		/* Disable COREX HW trigger */
		IPP_SET_F_DIRECT(base, IPP_R_COREX_UPDATE_MODE_0,
				IPP_F_COREX_UPDATE_MODE_0, SW_TRIGGER);
		IPP_SET_F_DIRECT(base, IPP_R_COREX_UPDATE_MODE_1,
				IPP_F_COREX_UPDATE_MODE_1, SW_TRIGGER);

		_ipp_hw_wait_corex_idle(base);

		IPP_SET_F_DIRECT(base, IPP_R_COREX_ENABLE, IPP_F_COREX_ENABLE, 0);

		info_hw("[IPP] Disable COREX done\n");

		return;
	}

	IPP_SET_F_DIRECT(base, IPP_R_COREX_ENABLE, IPP_F_COREX_ENABLE, 1);
	IPP_SET_F_DIRECT(base, IPP_R_COREX_RESET, IPP_F_COREX_RESET, 1);

	/* Reset the address of register type table to write */
	IPP_SET_F_DIRECT(base, IPP_R_COREX_TYPE_WRITE_TRIGGER,
			IPP_F_COREX_TYPE_WRITE_TRIGGER, 1);

	/* Config type0 registers: Copy from SRAM & SW trigger */
	IPP_SET_F_DIRECT(base, IPP_R_COREX_UPDATE_TYPE_0,
			IPP_F_COREX_UPDATE_TYPE_0, COREX_COPY);
	IPP_SET_F_DIRECT(base, IPP_R_COREX_UPDATE_TYPE_1,
			IPP_F_COREX_UPDATE_TYPE_1, COREX_IGNORE);
	IPP_SET_F_DIRECT(base, IPP_R_COREX_UPDATE_MODE_0,
			IPP_F_COREX_UPDATE_MODE_0, SW_TRIGGER);
	IPP_SET_F_DIRECT(base, IPP_R_COREX_UPDATE_MODE_1,
			IPP_F_COREX_UPDATE_MODE_1, SW_TRIGGER);

	/* Loop per 32 regs: Set type0 for every registers */
	for (i = 0; i < DIV_ROUND_UP(ipp_regs[IPP_REG_CNT - 1].sfr_offset, (4 * 32)); i++)
		IPP_SET_F_DIRECT(base, IPP_R_COREX_TYPE_WRITE, IPP_F_COREX_TYPE_WRITE, 0);


	/* Initialize type0 SRAM registers from IP's */
	IPP_SET_F_DIRECT(base, IPP_R_COREX_COPY_FROM_IP_0, IPP_F_COREX_COPY_FROM_IP_0, 1);

	/* Finishing COREX configuration */
	_ipp_hw_wait_corex_idle(base);

	/* SW trigger to copy from SRAM */
	IPP_SET_F_DIRECT(base, IPP_R_COREX_START_0, IPP_F_COREX_START_0, 1);

	/* Finishing copy from SRAM */
	_ipp_hw_wait_corex_idle(base);

	/* Change into HW trigger mode */
	IPP_SET_F_DIRECT(base, IPP_R_COREX_UPDATE_MODE_0,
			IPP_F_COREX_UPDATE_MODE_0, HW_TRIGGER);

	info_hw("[IPP] Enable COREX done\n");
}

/*
 * TOP
 */
void ipp_hw_s_global_enable(void __iomem *base, bool enable)
{
	dbg_hw(2, "%s: enable: %d\n", __func__, enable);

	/* COREX must be enabled before global enable */
	_ipp_hw_s_corex_enable(base, enable);

	IPP_SET_R_DIRECT(base, IPP_R_GLOBAL_ENABLE, enable);
}

int ipp_hw_s_one_shot_enable(void __iomem *base)
{
	int ret;

	IPP_SET_R_DIRECT(base, IPP_R_GLOBAL_ENABLE, false);

	ret = _ipp_hw_wait_idle(base);
	if (ret) {
		err_hw("[IPP] Failed to wait idle. ret %d", ret);

		return ret;
	}

	IPP_SET_R_DIRECT(base, IPP_R_ONE_SHOT_ENABLE, 0);
	IPP_SET_R_DIRECT(base, IPP_R_ONE_SHOT_ENABLE, 1);

	return 0;
}

int ipp_hw_s_reset(void __iomem *base)
{
	int ret;

	IPP_SET_R_DIRECT(base, IPP_R_SW_RESET, 1);

	ret = _ipp_hw_wait_idle(base);

	IPP_SET_F_DIRECT(base, IPP_R_IP_PROCESSING,
			IPP_F_IP_PROCESSING, 0);

	info_hw("[IPP] SW reset\n");

	return ret;
}

void ipp_hw_s_post_frame_gap(void __iomem *base, u32 gap)
{
	IPP_SET_R(base, IPP_R_IP_POST_FRAME_GAP, gap);
}

void _ipp_hw_s_dma_cluster_slot(void __iomem *base)
{
	/* Reference Vector & Rule checker */

	/* Read Cluster 0: Slot Configuration */
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_0_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_1_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_2_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_3_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_4_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_5_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_6_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_7_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_8_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_9_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_10_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_11_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_12_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_13_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_14_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_15_CONFIGURATION, 0);

	/* Read Cluster 0: Last Slot */
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_SLOT_CONFIGURATION_2,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_LAST_SLOT, 0);

	/* Read Cluster 1: Slot Configuration */
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_0_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_1_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_2_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_3_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_4_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_5_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_6_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_7_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_8_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_9_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_10_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_11_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_12_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_13_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_14_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_15_CONFIGURATION, 0);

	/* Read Cluster 1: Last Slot */
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_SLOT_CONFIGURATION_2,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_LAST_SLOT, 0);


	/* Write Cluster 0: Slot Configuration */
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_0_SLOT_0_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_0_SLOT_1_CONFIGURATION, 1);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_0_SLOT_2_CONFIGURATION, 2);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_0_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_0_SLOT_3_CONFIGURATION, 3);

	/* Write Cluster 0: Last Slot */
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_0_SLOT_CONFIGURATION_2,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_0_LAST_SLOT, 3);

	/* Write Cluster 1: Slot Configuration */
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_1_SLOT_0_CONFIGURATION, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_1_SLOT_1_CONFIGURATION, 1);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_1_SLOT_2_CONFIGURATION, 2);
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_1_SLOT_CONFIGURATION_1,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_1_SLOT_3_CONFIGURATION, 3);

	/* Write Cluster 1: Last Slot */
	IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_1_SLOT_CONFIGURATION_2,
		IPP_F_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_1_LAST_SLOT, 3);

	/* DMA Global Settings */
	IPP_SET_R_DIRECT(base, IPP_R_DMA_SIPUIPP1P20P0_RD_SLOT_LEN_0, 2);
	IPP_SET_R_DIRECT(base, IPP_R_DMA_SIPUIPP1P20P0_WR_SLOT_LEN_0, 4);
	IPP_SET_F_DIRECT(base, IPP_R_DMA_SIPUIPP1P20P0_SLOT_REG_RD0_0,
		IPP_F_DMA_SIPUIPP1P20P0_SLOT_REG_RD0_0, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMA_SIPUIPP1P20P0_SLOT_REG_RD0_0,
		IPP_F_DMA_SIPUIPP1P20P0_SLOT_REG_RD0_1, 8);
	IPP_SET_F_DIRECT(base, IPP_R_DMA_SIPUIPP1P20P0_SLOT_REG_WR0_8,
		IPP_F_DMA_SIPUIPP1P20P0_SLOT_REG_WR0_0, 0);
	IPP_SET_F_DIRECT(base, IPP_R_DMA_SIPUIPP1P20P0_SLOT_REG_WR0_8,
		IPP_F_DMA_SIPUIPP1P20P0_SLOT_REG_WR0_1, 4);
	IPP_SET_F_DIRECT(base, IPP_R_DMA_SIPUIPP1P20P0_SLOT_REG_WR0_8,
		IPP_F_DMA_SIPUIPP1P20P0_SLOT_REG_WR0_2, 8);
	IPP_SET_F_DIRECT(base, IPP_R_DMA_SIPUIPP1P20P0_SLOT_REG_WR0_8,
		IPP_F_DMA_SIPUIPP1P20P0_SLOT_REG_WR0_3, 12);
	IPP_SET_R_DIRECT(base, IPP_R_DMA_SIPUIPP1P20P0_WR_ADDR_FIFO_DEPTH_0, 80);
	IPP_SET_R_DIRECT(base, IPP_R_DMA_SIPUIPP1P20P0_WR_DATA_FIFO_DEPTH_0, 336);
}

void ipp_hw_core_init(void __iomem *base)
{
	IPP_SET_F_DIRECT(base, IPP_R_AUTO_MASK_PREADY,
			IPP_F_AUTO_MASK_PREADY, 1);
	IPP_SET_F_DIRECT(base, IPP_R_IP_PROCESSING,
			IPP_F_IP_PROCESSING, 1);

	IPP_SET_R_DIRECT(base, IPP_R_IP_ROL_SELECT, 0x3FF);
	IPP_SET_R_DIRECT(base, IPP_R_IP_ROL_MODE, 1);

	IPP_SET_R_DIRECT(base, IPP_R_FORCE_INTERNAL_CLOCK, 1);

	_ipp_hw_s_dma_cluster_slot(base);

	info_hw("[IPP] Core init\n");
}

void ipp_hw_ctx_init(void __iomem *base)
{
	IPP_SET_F_DIRECT(base, IPP_R_INTERRUPT_AUTO_MASK,
			IPP_F_INTERRUPT_AUTO_MASK, 1);
}


/*
 * CONTINT
 */
void ipp_hw_s_int_enable(void __iomem *base)
{
	/*
	 *[1]: set output format of int2 to level
	 *[0]: set output format of int1 to level
	 */
	IPP_SET_F_DIRECT(base,
			IPP_R_CONTINT_SIPUIPP1P20P0_LEVEL_PULSE_N_SEL,
			IPP_F_CONTINT_SIPUIPP1P20P0_LEVEL_PULSE_N_SEL,
			((IPP_INT_LEVEL << 1) | IPP_INT_LEVEL));

	/*
	 * The IP_END_INTERRUPT_ENABLE makes and condition.
	 * If some bits are set,
	 * frame end interrupt is generated when all designated blocks must be finished.
	 * So, unused block must be not set.
	 * Usually all bit doesn't have to set becase we don't care about each block end.
	 * We are only interested in core end interrupt.
	 */
	IPP_SET_F(base, IPP_R_IP_USE_END_INTERRUPT_ENABLE,
			IPP_F_IP_USE_END_INTERRUPT_ENABLE, 0);
	IPP_SET_F(base, IPP_R_IP_END_INTERRUPT_ENABLE,
			IPP_F_IP_END_INTERRUPT_ENABLE, 0);

	IPP_SET_R(base, IPP_R_IP_CORRUPTED_INTERRUPT_ENABLE, INT_CRPT_EN_MASK);
	IPP_SET_R_DIRECT(base, IPP_R_CONTINT_SIPUIPP1P20P0_INT1_ENABLE, INT1_EN_MASK);
	IPP_SET_R_DIRECT(base, IPP_R_CONTINT_SIPUIPP1P20P0_INT2_ENABLE, INT2_EN_MASK);
}

u32 ipp_hw_g_int1_status(void __iomem *base, bool clear)
{
	u32 src;

	src = IPP_GET_R(base, IPP_R_CONTINT_SIPUIPP1P20P0_INT1);

	if (clear)
		IPP_SET_R_DIRECT(base, IPP_R_CONTINT_SIPUIPP1P20P0_INT1_CLEAR, src);

	return src;
}

u32 ipp_hw_g_int2_status(void __iomem *base, bool clear)
{
	u32 src;

	src = IPP_GET_R(base, IPP_R_CONTINT_SIPUIPP1P20P0_INT2);

	if (clear)
		IPP_SET_R_DIRECT(base, IPP_R_CONTINT_SIPUIPP1P20P0_INT2_CLEAR, src);

	return src;
}

void ipp_hw_s_int1_status(void __iomem *base, enum ipp_event_type type)
{
	u32 mask;
	u32 src;

	src = IPP_GET_R(base, IPP_R_CONTINT_SIPUIPP1P20P0_INT1);

	switch (type) {
	case IPP_FS:
		mask = BIT_MASK(FRAME_START);
		break;
	case IPP_LINE:
		mask = BIT_MASK(FRAME_INT_ON_ROW_COL_INFO);
		break;
	case IPP_FE:
		mask = BIT_MASK(FRAME_END_INTERRUPT);
		break;
	case IPP_COREX_END:
		mask = BIT_MASK(COREX_END_INT_0);
		break;
	default:
		mask = 0;
		break;
	};

	IPP_SET_R_DIRECT(base, IPP_R_CONTINT_SIPUIPP1P20P0_INT1, src | mask);
}

void ipp_hw_s_int2_status(void __iomem *base, enum ipp_event_type type)
{
	u32 mask;
	u32 src;

	src = IPP_GET_R(base, IPP_R_CONTINT_SIPUIPP1P20P0_INT2);

	switch (type) {
	case IPP_CDAF:
		mask = BIT_MASK(CDAF_INT);
		break;
	default:
		mask = 0;
		break;
	};

	IPP_SET_R_DIRECT(base, IPP_R_CONTINT_SIPUIPP1P20P0_INT2, src | mask);
}

void ipp_hw_c_int1(void __iomem *base)
{
	IPP_SET_R_DIRECT(base, IPP_R_CONTINT_SIPUIPP1P20P0_INT1, 0);
}

void ipp_hw_c_int2(void __iomem *base)
{
	IPP_SET_R_DIRECT(base, IPP_R_CONTINT_SIPUIPP1P20P0_INT2, 0);
}

void ipp_hw_s_int_on_col_row(void __iomem *base, bool enable,
		enum ipp_int_on_col_row_src src, u32 col, u32 row)
{
	u32 val;

	if (!enable) {
		IPP_SET_F(base, IPP_R_IP_INT_ON_COL_ROW, IPP_F_IP_INT_COL_EN, 0);
		IPP_SET_F(base, IPP_R_IP_INT_ON_COL_ROW, IPP_F_IP_INT_ROW_EN, 0);

		return;
	}

	val = 0;
	val = IPP_SET_V(val, IPP_F_IP_INT_COL_CORD, col);
	val = IPP_SET_V(val, IPP_F_IP_INT_ROW_CORD, row);
	IPP_SET_R(base, IPP_R_IP_INT_ON_COL_ROW_CORD, val);

	dbg_hw(2, "[IPP]Set LINE_INT %dx%d. input %d\n",
			col, row, src);

	val = 0;
	val = IPP_SET_V(val, IPP_F_IP_INT_SRC_SEL, (u32)src);
	val = IPP_SET_V(val, IPP_F_IP_INT_COL_EN, 1);
	val = IPP_SET_V(val, IPP_F_IP_INT_ROW_EN, 1);
	IPP_SET_R(base, IPP_R_IP_INT_ON_COL_ROW, val);
}

void ipp_hw_wait_isr_clear(void __iomem *base)
{
	u32 try_cnt;
	u32 int_status;

	try_cnt = 0;
	while (INT1_EN_MASK & (int_status = ipp_hw_g_int1_status(base, false))) {
		mdelay(1);

		if (++try_cnt >= 1000) {
			err_hw("[IPP] Failed to wait int1 clear. %x", int_status);
			break;
		}

		dbg_hw(2, "[IPP]%s: try_cnt %d\n", __func__, try_cnt);
	}

	try_cnt = 0;
	while (INT2_EN_MASK & (int_status = ipp_hw_g_int2_status(base, false))) {
		mdelay(1);

		if (++try_cnt >= 1000) {
			err_hw("[IPP] Failed to wait int2 clear. %x", int_status);
			break;
		}

		dbg_hw(2, "[IPP]%s: try_cnt %d\n", __func__, try_cnt);
	}
}

u32 ipp_hw_is_occurred(ulong state, enum ipp_event_type type)
{
	u32 mask;

	switch (type) {
	case IPP_FS:
		mask = BIT_MASK(FRAME_START);
		break;
	case IPP_LINE:
		mask = BIT_MASK(FRAME_INT_ON_ROW_COL_INFO);
		break;
	case IPP_FE:
		mask = BIT_MASK(FRAME_END_INTERRUPT);
		break;
	case IPP_COREX_END:
		mask = BIT_MASK(COREX_END_INT_0);
		break;
	case IPP_ERR:
		mask = (BIT_MASK(IRQ_CORRUPTED) |
			BIT_MASK(COREX_ERROR_INT) |
			BIT_MASK(CINFIFO_TOTAL_SIZE_ERROR_INT) |
			BIT_MASK(CINFIFO_LINES_ERROR_INT) |
			BIT_MASK(CINFIFO_COLUMNS_ERROR_INT) |
			BIT_MASK(CINFIFO_STREAM_OVERFLOW_SIG) |
			BIT_MASK(FRAME_START_BEFORE_FRAME_END_CORRUPTED) |
			BIT_MASK(DMACLIENTS_ERROR_IRQ));
		break;
	case IPP_CDAF:
		mask = BIT_MASK(CDAF_INT);
		break;
	default:
		mask = 0;
		break;
	};

	return state & mask;
}

void ipp_hw_print_err(char *name, u32 instance, u32 fcount, ulong src1, ulong src2)
{
	u32 err;

	err = find_first_bit(&src1, IPP_INT1_CNT);
	while (err < IPP_INT1_CNT) {
		switch (err) {
		case IRQ_CORRUPTED:
		case COREX_ERROR_INT:
		case CINFIFO_TOTAL_SIZE_ERROR_INT:
		case CINFIFO_LINES_ERROR_INT:
		case CINFIFO_COLUMNS_ERROR_INT:
		case CINFIFO_STREAM_OVERFLOW_SIG:
		case FRAME_START_BEFORE_FRAME_END_CORRUPTED:
		case DMACLIENTS_ERROR_IRQ:
			err_hw("[%d][%s][F%d] %s 0x%lx 0x%lx", instance, name, fcount,
					ipp_int1_str[err], src1, src2);
			break;
		default:
			/* Do nothing */
			break;
		}
		err = find_next_bit(&src1, IPP_INT1_CNT, err + 1);
	}
}


/*
 * DMA
 */
int ipp_hw_create_dma(void __iomem *base, enum ipp_dma_id dma_id,
		struct pablo_common_dma_client *dma)
{
	int ret;
	void __iomem *dma_base;

	if (dma_id >= IPP_DMA_NUM) {
		err_hw("[IPP] Invalid dma_id %d", dma_id);
		return -EINVAL;
	} else if (ipp_dmas[dma_id].dma_id == IPP_DMA_NONE) {
		/* Not existing DMA */
		return 0;
	}

	dma_base = base + ipp_regs[ipp_dmas[dma_id].reg_id].sfr_offset;

	ret = pablo_hw_dma_client_set_ops(dma);
	ret = pablo_dma_client_create(dma, dma_base, dma_id, ipp_dmas[dma_id].name);

	dbg_hw(2, "[IPP][%s] created. id %d\n",
			ipp_dmas[dma_id].name, dma_id);

	return 0;

}

int ipp_hw_s_rdma_client(struct pablo_common_dma_client *dma,
		struct taa_param_set *param)
{
	int ret = 0;
	struct param_dma_input *dma_input;
	u32 dma_width, height, bitwidth, hwformat, lwidth;
	u32 line_gap, pre_gap, post_gap, pixel_gap, stall_gap;
	u32 burst_length, burst_alignment, line_direction, outstanding_limit;
	u32 bpad_mode, bpad_value, bpad_type, bshift_mode, bshift_value;
	dma_addr_t input_addr;
	u32 fmt_lwidth_px;
	u32 lwidth_bytes, total_line_bytes;
	u32 axi_align;

	struct param_stripe_input *stripe_input = &param->stripe_input;

	/*
	 * Hard coding - 16bit (10bit data + 6bit padding) case
	 * bpad_value = 2;
	 * bpad_type = 3;
	 * bshift_value = 2;
	 */
	switch (dma->id) {
	case IPP_R_BYR:
		dma_input = &param->dma_input;
		line_gap = 30;
		pre_gap = 5;
		post_gap = 4;
		pixel_gap = 0;
		stall_gap = 1;
		burst_length = 15;
		burst_alignment = 1;
		line_direction = 0;
		outstanding_limit = 36;
		bpad_mode = DMA_SET_DIRECT;
		bpad_value = 2;
		bpad_type = 3;
		bshift_mode = DMA_SET_DIRECT;
		bshift_value = 2;
		input_addr = param->input_dva[0];
		axi_align = 16;
		break;
	default:
		warn_hw("[IPP][%s] NOT supported RDMA", dma->name);
		return 0;
	}

	if (dma_input->cmd == DMA_INPUT_COMMAND_DISABLE)
		goto skip_dma;

	dma_width = dma_input->width;
	height = dma_input->height;
	bitwidth = dma_input->bitwidth;
	hwformat = dma_input->format;

	if (stripe_input->total_count) {
		lwidth = stripe_input->stripe_roi_start_pos_x[stripe_input->index + 1]
			- stripe_input->stripe_roi_start_pos_x[stripe_input->index]
			+ stripe_input->left_margin + stripe_input->right_margin;

		fmt_lwidth_px = lwidth;
	} else {
		lwidth = dma_width;
		fmt_lwidth_px = dma_width;
	}

	lwidth_bytes = PIXELS_TO_BYTES(lwidth, bitwidth);
	total_line_bytes = ALIGN(PIXELS_TO_BYTES(dma_width, bitwidth), axi_align);

	ret = 0;
	ret |= CALL_DMA_OPS(dma, dma_set_size, lwidth_bytes, height);
	ret |= CALL_DMA_OPS(dma, dma_set_total_width, total_line_bytes);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_lwidth, fmt_lwidth_px);
	ret |= CALL_DMA_OPS(dma, dma_set_track_size, lwidth_bytes, height);

	ret |= CALL_DMA_OPS(dma, dma_set_line_gap, line_gap);
	ret |= CALL_DMA_OPS(dma, dma_set_pre_gap, pre_gap);
	ret |= CALL_DMA_OPS(dma, dma_set_post_gap, post_gap);
	ret |= CALL_DMA_OPS(dma, dma_set_pixel_gap, pixel_gap);

	/*
	 * stall mode on gaps-
	 * 1 - stop counting clock cycles on gaps
	 * 0- count clocks cycles on gaps (halt on data)
	 */
	ret |= CALL_DMA_OPS(dma, dma_set_stall_gap, stall_gap);

	/* Desired burst length 0-1word, 1-2words, 2-3words  Max- 15-16 */
	ret |= CALL_DMA_OPS(dma, dma_set_burst_length, burst_length);

	/* 1 - 16 Bytes, Valid burst length values- All.*/
	ret |= CALL_DMA_OPS(dma, dma_set_burst_alignment, burst_alignment);

	/* Address direction (for 2D, 3D, and Strip geometries only), 0 - Increment, 1 - Decrement */
	ret |= CALL_DMA_OPS(dma, dma_set_line_direction, line_direction);

	/* Outstanding Limit <= (dmacluster_SIPUIPP1P20P0_read_cluster_0_client_1_read_fifos_start_address) / 16 */
	ret |= CALL_DMA_OPS(dma, dma_set_outstanding_limit, outstanding_limit);

	ret |= CALL_DMA_OPS(dma, dma_set_fmt_packing, bitwidth);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_bpad_value, bpad_mode, bitwidth, bpad_value);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_bpad_type, bpad_mode, bitwidth, bpad_type);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_bshift, bshift_mode, bitwidth, bshift_value);

	ret |= CALL_DMA_OPS(dma, dma_set_int_mask, 0x4);

	if (ret)
		goto skip_dma;

	ret = CALL_DMA_OPS(dma, dma_set_img_addr,
		input_addr + PIXELS_TO_BYTES(stripe_input->start_pos_x, bitwidth));

	dbg_hw(2, "[IPP][%s]%s %dx%d line: %d, format: %d, bitwidth: %d\n",
		__func__, dma->name, lwidth, height, total_line_bytes, hwformat, bitwidth);

	dbg_hw(2, "[IPP][%s]dma_addr: img[0] 0x%llx\n", dma->name, input_addr);

	CALL_DMA_OPS(dma, dma_set_track_enable, 1);
	CALL_DMA_OPS(dma, dma_enable, 1);

	return 0;

skip_dma:
	dbg_hw(2, "[IPP][%s]dma_cfg: OFF\n", dma->name);

	CALL_DMA_OPS(dma, dma_enable, 0);

	return 0;
}

static int _ipp_hw_s_wdma_addr(struct pablo_common_dma_client *dma,
	struct param_stripe_input *stripe_input, u32 strip_offset, dma_addr_t *output_dva)
{
	dma_addr_t dva_off = *output_dva;

	if (stripe_input && stripe_input->total_count) {
		switch (dma->id) {
		case IPP_W_ZSL:
		case IPP_W_STRP:
		case IPP_W_GRID_ZSL:
		case IPP_W_GRID_STRP:
			dva_off = *output_dva + strip_offset;
			break;
		case IPP_W_THSTAT:
			break;
		default:
			err_hw("[IPP] Invalid dma->id %d", dma->id);
			return -EINVAL;
		}
	}

	dbg_hw(2, "[IPP][%s]dma_addr: img[0] 0x%llx\n", dma->name, dva_off);

	return CALL_DMA_OPS(dma, dma_set_img_addr, dva_off);
}

int ipp_hw_s_wdma_client(struct pablo_common_dma_client *dma,
	struct taa_param_set *param, u32 sum_of_prev_strip_width, u32 strip_width)
{
	int ret = 0;
	struct param_dma_output *dma_output;
	u32 width, height, bitwidth, hwformat, lwidth;
	u32 burst_length, burst_alignment, line_direction, outstanding_limit;
	u32 align;
	dma_addr_t output_addr;
	u32 geom_full_width, full_width;
	struct param_stripe_input *stripe_input = &param->stripe_input;

	switch (dma->id) {
	case IPP_W_ZSL:
		dma_output = &param->dma_output_zsl;
		burst_length = 15;
		burst_alignment = 1;
		line_direction = 0;
		outstanding_limit = 5;
		align = 16;
		output_addr = param->output_dva_zsl[0];
		break;
	case IPP_W_STRP:
		dma_output = &param->dma_output_strp;
		burst_length = 15;
		burst_alignment = 1;
		line_direction = 0;
		outstanding_limit = 5;
		align = 16;
		output_addr = param->output_dva_strp[0];
		break;
	case IPP_W_THSTAT:
		dma_output = &param->dma_output_stat;
		burst_length = 15;
		burst_alignment = 1;
		line_direction = 0;
		outstanding_limit = 2;
		align = 8;
		output_addr = param->output_dva_stat[0];
		ret = CALL_DMA_OPS(dma, dma_set_data_fifo_depth, 32);
		break;
	case IPP_W_GRID_ZSL:
		dma_output = &param->dma_output_drc_zsl;
		burst_length = 5;
		burst_alignment = 1;
		line_direction = 0;
		outstanding_limit = 2;
		align = 8;
		output_addr = param->output_dva_drc_zsl[0];
		break;
	case IPP_W_GRID_STRP:
		dma_output = &param->dma_output_drc_strp;
		burst_length = 5;
		burst_alignment = 1;
		line_direction = 0;
		outstanding_limit = 2;
		align = 8;
		output_addr = param->output_dva_drc_strp[0];
		break;
	default:
		warn_hw("[IPP][%s] NOT supported WDMA", dma->name);
		return 0;
	}

	if (dma_output->cmd == DMA_OUTPUT_COMMAND_DISABLE)
		goto skip_dma;

	/* IPP_W_THSTAT Doesn't Need stripe */
	if (stripe_input->total_count && (dma->id != IPP_W_THSTAT)) {
		if (dma->id == IPP_W_GRID_ZSL) {
			width = param->dma_output_drc_zsl.width;
			height = param->dma_output_drc_zsl.height;
			full_width = width;
			if (!stripe_input->index)
				param->drc_offset = 0;

			sum_of_prev_strip_width = param->drc_offset;
			param->drc_offset +=
				ALIGN(PIXELS_TO_BYTES(width, dma_output->bitwidth), align) * height;
		} else {
			width = strip_width;
			height = stripe_input->full_incrop_height;
			full_width = stripe_input->full_incrop_width;
		}
	} else {
		width = dma_output->width;
		height = dma_output->height;
		full_width = width;
	}

	bitwidth = dma_output->bitwidth;
	hwformat = dma_output->format;
	lwidth = PIXELS_TO_BYTES(width, bitwidth);
	geom_full_width = PIXELS_TO_BYTES(full_width, bitwidth);

	ret = CALL_DMA_OPS(dma, dma_set_size, lwidth, height);

	if (stripe_input->total_count)
		ret = CALL_DMA_OPS(dma, dma_set_total_width, ALIGN(geom_full_width, align));
	else
		ret = CALL_DMA_OPS(dma, dma_set_total_width, ALIGN(lwidth, align));

	ret = CALL_DMA_OPS(dma, dma_set_track_size, lwidth, height);

	/* Desired burst length 0-1word, 1-2words, 2-3words  Max- 15-16 */
	ret |= CALL_DMA_OPS(dma, dma_set_burst_length, burst_length);

	/* 1 - 16 Bytes, Valid burst length values- All.*/
	ret |= CALL_DMA_OPS(dma, dma_set_burst_alignment, burst_alignment);

	/* Address direction (for 2D, 3D, and Strip geometries only), 0 - Increment, 1 - Decrement */
	ret |= CALL_DMA_OPS(dma, dma_set_line_direction, line_direction);

	/* Outstanding Limit <= (dmacluster_SIPUIPP1P20P0_read_cluster_0_client_1_read_fifos_start_address) / 16 */
	ret |= CALL_DMA_OPS(dma, dma_set_outstanding_limit, outstanding_limit);

	ret |= CALL_DMA_OPS(dma, dma_set_fmt_ch0_mask, 4);
	ret |= CALL_DMA_OPS(dma, dma_set_int_mask, 0x4);

	if (ret)
		goto skip_dma;

	ret = _ipp_hw_s_wdma_addr(dma, stripe_input, sum_of_prev_strip_width, &output_addr);

	dbg_hw(2, "[IPP][%s]%s %dx%d, format: %d, bitwidth: %d\n",
		__func__, dma->name, width, height, hwformat, bitwidth);

	CALL_DMA_OPS(dma, dma_set_track_enable, 1);
	CALL_DMA_OPS(dma, dma_enable, 1);

	return 0;

skip_dma:
	dbg_hw(2, "[IPP][%s]dma_cfg: OFF\n", dma->name);

	CALL_DMA_OPS(dma, dma_set_track_enable, 0);
	CALL_DMA_OPS(dma, dma_enable, 0);

	return 0;
}

int ipp_hw_s_rdma_cluster(void __iomem *base, u32 hw_id, struct taa_param_set *param)
{
	struct param_dma_input *dma_input;
	u32 val;

	dma_input = &param->dma_input;
	if (dma_input->cmd == DMA_INPUT_COMMAND_DISABLE)
		return 0;

	val = IPP_GET_R(base, IPP_R_DMA_SIPUIPP1P20P0_ACT_RD_CLNT_0);

	switch (hw_id) {
	case DEV_HW_3AA0:
		IPP_SET_R_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_0_CLIENT_ENABLE, 1);
		/* IPP0 - enable bit[0] */
		val = val | BIT(0);
		break;
	case DEV_HW_3AA1:
		IPP_SET_R_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_READ_CLUSTER_1_CLIENT_ENABLE, 1);
		/* IPP1 - enable bit[1] */
		val = val | BIT(1);
		break;
	default:
		err_hw("[IPP] NOT supported HW id %d", hw_id);
		return -EINVAL;
	}

	IPP_SET_R_DIRECT(base, IPP_R_DMA_SIPUIPP1P20P0_ACT_RD_CLNT_0, val);

	return 0;
}

int ipp_hw_s_wdma_cluster(void __iomem *base, u32 hw_id, u32 dma_id, struct taa_param_set *param)
{
	struct param_dma_output *dma_output;
	u32 reg_idx;
	u32 val;

	/* Client number to be served on this slot. 0:strp, 1:drc grd0, 2:zsl, 3:drc grd1 (each LIC 0,1) */
	switch (dma_id) {
	case IPP_W_STRP:
		dma_output = &param->dma_output_strp;
		reg_idx = 0;
		break;
	case IPP_W_GRID_ZSL:
		dma_output = &param->dma_output_drc_zsl;
		reg_idx = 1;
		break;
	case IPP_W_ZSL:
		dma_output = &param->dma_output_zsl;
		reg_idx = 2;
		break;
	case IPP_W_GRID_STRP:
		dma_output = &param->dma_output_drc_strp;
		reg_idx = 3;
		break;
	case IPP_W_THSTAT:
		dma_output = &param->dma_output_stat;
		reg_idx = 4;
		break;
	default:
		err_hw("[IPP][%d] NOT supported WDMA number", dma_id);
		return -EINVAL;
	}

	if (dma_output->cmd == DMA_OUTPUT_COMMAND_DISABLE)
		return 0;

	/* IPP_W_THSTAT not use DMA cluster slot */
	if (dma_id == IPP_W_THSTAT)
		goto skip_dma_cluster_enable;

	switch (hw_id) {
	case DEV_HW_3AA0:
		IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_0_CLIENT_ENABLE,
			IPP_F_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_0_CLIENT_0_ENABLE + reg_idx, 1);
		break;
	case DEV_HW_3AA1:
		IPP_SET_F_DIRECT(base, IPP_R_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_1_CLIENT_ENABLE,
			IPP_F_DMACLUSTER_SIPUIPP1P20P0_WRITE_CLUSTER_1_CLIENT_0_ENABLE + reg_idx, 1);
		break;
	default:
		err_hw("[IPP] NOT supported HW id %d", hw_id);
		return 0;
	}

skip_dma_cluster_enable:

	val = IPP_GET_R(base, IPP_R_DMA_SIPUIPP1P20P0_ACT_WR_CLNT_0);

	/* DMA_Act_Clnt_WR_0 (0:strp, 1:drc_grd0, 2:zsl, 3:drc_grd1, 4:stat (LIC0)), (5,6,7,8,9: LIC1) */
	if (hw_id == DEV_HW_3AA0)
		val = val | BIT(reg_idx);
	else
		val = val | (BIT(reg_idx) << 5);

	IPP_SET_R_DIRECT(base, IPP_R_DMA_SIPUIPP1P20P0_ACT_WR_CLNT_0, val);

	return 0;
}

void ipp_hw_config_lock_delay_handler(void __iomem *base, u32 hw_id, struct is_priv_buf *pb_buf, u32 num_buffers)
{
	unsigned int sfr_offset_zsl;
	unsigned int sfr_offset_strp;
	unsigned int sfr_offset_grid0;
	unsigned int sfr_offset_grid1;
	u32 b;
	dma_addr_t addr;

	if (IS_ERR_OR_NULL(pb_buf)) {
		warn_hw("IPP%d] pb_buf is ERR_OR_NULL\n", hw_id);
		return;
	}

	sfr_offset_zsl = IPP_R_STAT_WDMAZSL_GEOM_BASE_ADDR;
	sfr_offset_strp = IPP_R_STAT_WDMASTRP_GEOM_BASE_ADDR;
	sfr_offset_grid0 = IPP_R_STAT_WDMADRCGRID0_GEOM_BASE_ADDR;
	sfr_offset_grid1 = IPP_R_STAT_WDMADRCGRID1_GEOM_BASE_ADDR;

	addr = pb_buf->iova;
	for (b = 0; b < num_buffers; b++) {
		IPP_SET_R_DIRECT(base, sfr_offset_zsl + b, (u32)addr);
		IPP_SET_R(base, sfr_offset_zsl + b, (u32)addr);

		IPP_SET_R_DIRECT(base, sfr_offset_strp + b, (u32)addr);
		IPP_SET_R(base, sfr_offset_strp + b, (u32)addr);

		IPP_SET_R_DIRECT(base, sfr_offset_grid0 + b, (u32)addr);
		IPP_SET_R(base, sfr_offset_grid0 + b, (u32)addr);

		IPP_SET_R_DIRECT(base, sfr_offset_grid1 + b, (u32)addr);
		IPP_SET_R(base, sfr_offset_grid1 + b, (u32)addr);

		warn_hw("[IPP%d] set DUMMY wdma addr 0x%x", hw_id, (u32)addr);
	}
}
KUNIT_EXPORT_SYMBOL(ipp_hw_config_lock_delay_handler);

/*
 * LIC
 */
void ipp_hw_s_lic_cfg(void __iomem *base, struct ipp_lic_cfg *cfg, enum ipp_input_path input)
{
	/* ip_line_buffer_offset1 : 0 ~ 7487 */
	IPP_SET_F_DIRECT(base, IPP_R_IP_LINE_BUFFER_CONFIG, IPP_F_IP_LINE_BUFFER_OFFSET1, cfg->buffer_offset);
	IPP_SET_R_DIRECT(base, IPP_R_LIC_OPERATION_MODE, IPP_LIC_DYNAMIC);

	if (input == DMA && cfg->input_width < IPP_LINE_BUFFER_MAX)
		IPP_SET_F_DIRECT(base, IPP_R_LIC_DYNAMIC_ALLOC_CONFIG, IPP_F_LIC_LIMIT_INPUT_LINE_EN_CONTEXT_1, 1);
}

void ipp_hw_s_lic_size(void __iomem *base, struct ipp_lic_cfg *cfg)
{
	IPP_SET_F(base, IPP_R_LIC_INPUT_CONFIG2, IPP_F_LIC_INPUT_IMAGE_WIDTH, cfg->input_width);
	IPP_SET_F(base, IPP_R_LIC_INPUT_CONFIG2, IPP_F_LIC_INPUT_IMAGE_HEIGHT, cfg->input_height);

	/* (lic_hblank_cycle + 2) cycle will be set for gap between each line output of LIC */
	IPP_SET_F(base, IPP_R_LIC_OUTPUT_CONFIG, IPP_F_LIC_OUTPUT_HBLANK_CYCLE, 67);
}

void ipp_hw_update_lic_width(void __iomem *base, struct param_stripe_input *stripe_input)
{
	if (stripe_input && stripe_input->total_count) {
		u32 strip_width = stripe_input->stripe_roi_start_pos_x[stripe_input->index + 1]
			- stripe_input->stripe_roi_start_pos_x[stripe_input->index]
			+ stripe_input->left_margin + stripe_input->right_margin;
		IPP_SET_F(base, IPP_R_LIC_INPUT_CONFIG2, IPP_F_LIC_INPUT_IMAGE_WIDTH, ALIGN(strip_width, 4));
	}
}

/*
 * COREX
 */
void ipp_hw_s_corex_enable(void __iomem *base, bool enable)
{
	_ipp_hw_s_corex_enable(base, enable);
}

void ipp_hw_s_corex_type(void __iomem *base, u32 type)
{
	IPP_SET_F_DIRECT(base, IPP_R_COREX_UPDATE_TYPE_0, IPP_F_COREX_UPDATE_TYPE_0, type);

	if (type == COREX_IGNORE)
		_ipp_hw_wait_corex_idle(base);
}

void ipp_hw_corex_resume(void __iomem *base)
{
	/* Put COREX into SW Trigger mode */
	IPP_SET_F_DIRECT(base, IPP_R_COREX_UPDATE_TYPE_0,
			IPP_F_COREX_UPDATE_TYPE_0, COREX_COPY);
	IPP_SET_F_DIRECT(base, IPP_R_COREX_UPDATE_MODE_0,
			IPP_F_COREX_UPDATE_MODE_0, SW_TRIGGER);

	/* SW trigger to copy from SRAM */
	IPP_SET_F_DIRECT(base, IPP_R_COREX_START_0, IPP_F_COREX_START_0, 1);

	/* Finishing copy from SRAM */
	_ipp_hw_wait_corex_idle(base);

	/* Change into HW trigger mode */
	IPP_SET_F_DIRECT(base, IPP_R_COREX_UPDATE_MODE_0,
			IPP_F_COREX_UPDATE_MODE_0, HW_TRIGGER);

	info_hw("[IPP] Resume COREX done\n");

}


/*
 * CROP
 */
void ipp_hw_s_crop(void __iomem *base, struct ipp_size_cfg *size_cfg)
{
	const struct is_crop *sensor_in = &size_cfg->sensor_crop;
	const struct is_crop *bcrop0 = &size_cfg->bcrop0;
	const struct is_crop *bcrop2 = &size_cfg->bcrop2;

	/* Calculated register values */
	u32 crop0_bypass, crop0_sx, crop0_sy, crop0_w, crop0_h;
	u32 crop2_bypass, crop2_sx, crop2_sy, crop2_w, crop2_h;

	/* bcrop0 */
	crop0_bypass = (sensor_in->w == bcrop0->w) && (sensor_in->h == bcrop0->h);
	crop0_sx = bcrop0->x;
	crop0_sy = bcrop0->y;
	crop0_w = bcrop0->w;
	crop0_h = bcrop0->h;

	/* bcrop2 */
	crop2_bypass = (crop0_sx == bcrop2->x) && (crop0_sy == bcrop2->y) &&
		(crop0_w == bcrop2->w) && (crop0_h == bcrop2->h);
	crop2_sx = bcrop2->x;
	crop2_sy = bcrop2->y;
	crop2_w = bcrop2->w;
	crop2_h = bcrop2->h;

	/* Program registers */
	IPP_SET_R(base, IPP_R_BYR_CROP0_BYPASS, crop0_bypass);
	IPP_SET_R(base, IPP_R_BYR_CROP0_START_X, crop0_sx);
	IPP_SET_R(base, IPP_R_BYR_CROP0_START_Y, crop0_sy);
	IPP_SET_R(base, IPP_R_BYR_CROP0_SIZE_X, crop0_w);
	IPP_SET_R(base, IPP_R_BYR_CROP0_SIZE_Y, crop0_h);

	IPP_SET_R(base, IPP_R_BYR_CROP2_BYPASS, crop2_bypass);
	IPP_SET_R(base, IPP_R_BYR_CROP2_START_X, crop2_sx);
	IPP_SET_R(base, IPP_R_BYR_CROP2_START_Y, crop2_sy);
	IPP_SET_R(base, IPP_R_BYR_CROP2_SIZE_X, crop2_w);
	IPP_SET_R(base, IPP_R_BYR_CROP2_SIZE_Y, crop2_h);
}

/*
 * BDS
 */
void ipp_hw_s_bds(void __iomem *base, struct ipp_size_cfg *size_cfg,
	struct param_stripe_input *stripe_input)
{
	u32 scale_x, scale_y, inv_scale_x, inv_scale_y, inv_shift_x, inv_shift_y;

	if (!stripe_input->total_count
		&& ((size_cfg->bcrop0.w != size_cfg->bds.w)
		|| (size_cfg->bcrop0.h != size_cfg->bds.h))) {
		IPP_SET_R(base, IPP_R_BDS_BYPASS, 0);

		scale_x = size_cfg->bcrop0.w * 4096 / size_cfg->bds.w;
		scale_y = size_cfg->bcrop0.h * 4096 / size_cfg->bds.h;

		if (scale_x == 4096)
			inv_shift_x = 26;
		else if (scale_x <= 8192)
			inv_shift_x = 27;
		else if (scale_x <= 16384)
			inv_shift_x = 28;
		else if (scale_x <= 32768)
			inv_shift_x = 29;
		else
			inv_shift_x = 30;

		if (scale_y == 4096)
			inv_shift_y = 26;
		else if (scale_y <= 8192)
			inv_shift_y = 27;
		else if (scale_y <= 16384)
			inv_shift_y = 28;
		else if (scale_y <= 32768)
			inv_shift_y = 29;
		else
			inv_shift_y = 30;

		inv_scale_x = (1 << inv_shift_x) / scale_x;
		inv_scale_y = (1 << inv_shift_y) / scale_y;

		IPP_SET_R(base, IPP_R_BDS_OUT_W, size_cfg->bds.w);
		IPP_SET_R(base, IPP_R_BDS_OUT_H, size_cfg->bds.h);

		IPP_SET_R(base, IPP_R_BDS_X_SCALE, scale_x);
		IPP_SET_R(base, IPP_R_BDS_Y_SCALE, scale_y);

		IPP_SET_R(base, IPP_R_BDS_INV_SCALE_X, inv_scale_x);
		IPP_SET_R(base, IPP_R_BDS_INV_SCALE_Y, inv_scale_y);

		IPP_SET_F(base, IPP_R_BDS_INV_SHIFT, IPP_F_BYR_BDS_INV_SHIFT_X, inv_shift_x);
		IPP_SET_F(base, IPP_R_BDS_INV_SHIFT, IPP_F_BYR_BDS_INV_SHIFT_Y, inv_shift_y);
	} else {
		IPP_SET_R(base, IPP_R_BDS_OUT_W, size_cfg->bds.w);
		IPP_SET_R(base, IPP_R_BDS_OUT_H, size_cfg->bds.h);
		IPP_SET_R(base, IPP_R_BDS_BYPASS, 1);
	}
}

/*
 * CGRAS
 */
void ipp_hw_s_cgras(void __iomem *base, struct ipp_size_cfg *size_cfg,
	struct param_stripe_input *stripe_input)
{
	u32 val = 0;
	u32 cgras_binning_x, cgras_binning_y;
	int cgras_grid_crop_start_x, cgras_grid_crop_start_y;
	u32 cgras_grid_step_x, cgras_grid_step_y;
	int cgras_radial_crop_start_x, cgras_radial_crop_start_y;
	u32 start_pos_x, start_pos_y;

	cgras_binning_x = ((size_cfg->sensor_binning_x) / 1000) * 1024;
	cgras_binning_y = ((size_cfg->sensor_binning_y) / 1000) * 1024;

	val = IPP_SET_V(val, IPP_F_BYR_CGRAS_BINNING_X, cgras_binning_x);
	val = IPP_SET_V(val, IPP_F_BYR_CGRAS_BINNING_Y, cgras_binning_y);
	IPP_SET_R(base, IPP_R_BYR_CGRAS_BINNING_X, val);

	cgras_grid_step_x = size_cfg->lsc_step_x;
	cgras_grid_step_y = size_cfg->lsc_step_y;

	start_pos_x = ((size_cfg->bcrop0.x + size_cfg->sensor_crop.x) * size_cfg->sensor_binning_x) / 1000;
	start_pos_y = ((size_cfg->bcrop0.y + size_cfg->sensor_crop.y) * size_cfg->sensor_binning_y) / 1000;

	cgras_grid_crop_start_x = start_pos_x * cgras_grid_step_x;
	if (stripe_input->total_count)
		cgras_grid_crop_start_x = stripe_input->start_pos_x * cgras_grid_step_x
						* ((size_cfg->sensor_binning_x) / 1000);
	cgras_grid_crop_start_y = start_pos_y * cgras_grid_step_y;

	IPP_SET_R(base, IPP_R_BYR_CGRAS_GRID_CROP_START_X, (u32)cgras_grid_crop_start_x);
	IPP_SET_R(base, IPP_R_BYR_CGRAS_GRID_CROP_START_Y, (u32)cgras_grid_crop_start_y);

	cgras_radial_crop_start_x = (u16)((-1) * (size_cfg->sensor_center_x - start_pos_x));
	if (stripe_input->total_count)
		cgras_radial_crop_start_x *= stripe_input->start_pos_x;
	cgras_radial_crop_start_y = (u16)((-1) * (size_cfg->sensor_center_y - start_pos_y));

	val = IPP_SET_V(val, IPP_F_BYR_CGRAS_RADIAL_CROP_START_X, (u32)cgras_radial_crop_start_x);
	val = IPP_SET_V(val, IPP_F_BYR_CGRAS_RADIAL_CROP_START_Y, (u32)cgras_radial_crop_start_y);
	IPP_SET_R(base, IPP_R_BYR_CGRAS_RADIAL_CROP_START, val);
}

/*
 * DESPECKLE
 */
void ipp_hw_s_despeckle(void __iomem *base, struct ipp_size_cfg *size_cfg,
	struct param_stripe_input *stripe_input)
{
	u32 val;
	u32 binning_x = 0;
	u32 binning_y = 0;
	u32 despeckle_binning_x, despeckle_binning_y;
	u32 sensor_width, sensor_height, start_x, start_y, width, height;

	despeckle_binning_x = ((size_cfg->sensor_binning_x) / 1000) * 1024;
	despeckle_binning_y = ((size_cfg->sensor_binning_y) / 1000) * 1024;

	if (despeckle_binning_x / 512 >= 8)
		binning_x = 2;
	else if (despeckle_binning_x / 512 <= 2)
		binning_x = 0;
	else
		binning_x = 1;

	if (despeckle_binning_y / 512 >= 8)
		binning_y = 2;
	else if (despeckle_binning_y / 512 <= 2)
		binning_y = 0;
	else
		binning_y = 1;

	val = 0;
	val = IPP_SET_V(val, IPP_F_BYR_DESPECKLE_DS2_BINNING_X, binning_x);
	val = IPP_SET_V(val, IPP_F_BYR_DESPECKLE_DS2_BINNING_Y, binning_y);
	IPP_SET_R(base, IPP_R_BYR_DESPECKLE_DS2_BINNING, val);

	sensor_width = size_cfg->sensor_calibrated.w;
	sensor_height = size_cfg->sensor_calibrated.h;

	val = IPP_SET_V(val, IPP_F_BYR_DESPECKLE_DS2_SENSOR_WIDTH, sensor_width);
	val = IPP_SET_V(val, IPP_F_BYR_DESPECKLE_DS2_SENSOR_HEIGHT, sensor_height);
	IPP_SET_R(base, IPP_R_BYR_DESPECKLE_DS2_SENSOR, val);

	if (stripe_input->total_count)
		start_x = stripe_input->start_pos_x;
	else
		start_x = ZERO_IF_NEG(size_cfg->sensor_crop.w - size_cfg->bcrop0.w);
	start_y = ZERO_IF_NEG(size_cfg->sensor_crop.h - size_cfg->bcrop0.h);

	val = IPP_SET_V(val, IPP_F_BYR_DESPECKLE_DS2_START_X, start_x);
	val = IPP_SET_V(val, IPP_F_BYR_DESPECKLE_DS2_START_Y, start_y);
	IPP_SET_R(base, IPP_R_BYR_DESPECKLE_DS2_START, val);

	if (stripe_input->total_count) {
		width = stripe_input->stripe_roi_start_pos_x[stripe_input->index + 1]
			- stripe_input->stripe_roi_start_pos_x[stripe_input->index]
			+ stripe_input->left_margin + stripe_input->right_margin;
	} else {
		width = size_cfg->bcrop0.w;
	}
	height = size_cfg->bcrop0.h;

	IPP_SET_R(base, IPP_R_BYR_DESPECKLE_DS2_WIDTH, width);
	IPP_SET_R(base, IPP_R_BYR_DESPECKLE_DS2_HEIGHT, height);
}

/*
 * DTP
 */
void ipp_hw_s_dtp(void __iomem *base, struct ipp_size_cfg *size_cfg)
{
	IPP_SET_R(base, IPP_R_BYR_DTP_X_OUTPUT_SIZE, size_cfg->sensor_crop.w);
	IPP_SET_R(base, IPP_R_BYR_DTP_Y_OUTPUT_SIZE, size_cfg->sensor_crop.h);
}

/*
 * DRC
 */
static void _ipp_hw_calculate_drc_grid(u32 dimension, u32 scale,
	u32 grid_frac_bit, u32 bds_scale_unit_shift, u32 char_win_size,
	u32 *out_step, u32 *out_end, u32 *out_size)
{
	u32 axis_size_no_borders;
	u32 step = scale << grid_frac_bit;
	u32 end = ((dimension << bds_scale_unit_shift) - step) % step;

	if (end < (1 << (bds_scale_unit_shift + char_win_size)))
		end += step;

	axis_size_no_borders = ZERO_IF_NEG((dimension << bds_scale_unit_shift) - step - end);

	*out_step = step;
	*out_end = end;
	*out_size = (axis_size_no_borders / step) + 3;
}

static void _ipp_hw_find_drc_grid(struct ipp_size_cfg *size_cfg,
	struct param_stripe_input *stripe_input,
	u32 *grid_frac_bit, u32 *char_win_size, u32 bds_scale_unit_shift,
	enum ipp_drc_id drc_id, u32 *grid_step, u32 *grid_end, u32 *grid_size)
{
	u32 x_scale, y_scale;
	u32 width, bds_width;

	if (stripe_input->total_count) {
		width = stripe_input->stripe_roi_start_pos_x[stripe_input->index + 1]
				- stripe_input->stripe_roi_start_pos_x[stripe_input->index]
				+ stripe_input->left_margin + stripe_input->right_margin;
		bds_width = width * size_cfg->bds.w / size_cfg->bcrop0.w;
	} else {
		width = size_cfg->bcrop0.w;
		bds_width = size_cfg->bds.w;
	}

	if (drc_id == IPP_DRC_ZSL) {
		x_scale = 1 << bds_scale_unit_shift;
		y_scale = 1 << bds_scale_unit_shift;
	} else {
		x_scale = (width << bds_scale_unit_shift) / bds_width;
		y_scale = (size_cfg->bcrop0.h << bds_scale_unit_shift) / size_cfg->bds.h;
	}

	while (1) {
		/* calculate width */
		_ipp_hw_calculate_drc_grid(
			width,
			x_scale,
			*grid_frac_bit,
			bds_scale_unit_shift,
			*char_win_size,
			&grid_step[0],
			&grid_end[0],
			&grid_size[0]
		);

		/* calculate height */
		_ipp_hw_calculate_drc_grid(
			size_cfg->bcrop0.h,
			y_scale,
			*grid_frac_bit,
			bds_scale_unit_shift,
			*char_win_size,
			&grid_step[1],
			&grid_end[1],
			&grid_size[1]
		);

		/* Grid Size Validation */
		if ((grid_size[0] > 100) || (grid_size[1] > 100)) {
			(*grid_frac_bit)++;
			(*char_win_size)++;
		} else if ((grid_size[0] < 4) || (grid_size[1] < 4)) {
			if (*char_win_size == 0)
				break;
			(*grid_frac_bit)--;
			(*char_win_size)--;
		} else {
			break;
		}
	}

	if (*char_win_size < 1)
		*char_win_size = 1;

	if (*char_win_size > 6)
		*char_win_size = 6;
}

void ipp_hw_s_drc(void __iomem *base, struct ipp_size_cfg *size_cfg,
	struct param_stripe_input *stripe_input)
{
	u32 bds_scale_unit_shift = 12;
	u32 grid_0_frac_bit = size_cfg->drc_expected_grid_step_bit[IPP_DRC_ZSL];
	u32 grid_1_frac_bit = size_cfg->drc_expected_grid_step_bit[IPP_DRC_STRP];
	u32 grid_0_char_win_size = ZERO_IF_NEG(grid_0_frac_bit - 1);
	u32 grid_1_char_win_size = ZERO_IF_NEG(grid_1_frac_bit - 1);
	/* [0] : width, [1] : height */
	u32 grid_0_step[2], grid_0_end[2], grid_0_size[2];
	u32 grid_1_step[2], grid_1_end[2], grid_1_size[2];

	IPP_SET_R(base, IPP_R_BYR_DRCCLCT_BYPASS, 0);
	IPP_SET_F(base, IPP_R_BYR_DRCCLCT_GRID_EN, IPP_F_BYR_DRCCLCT_GRID_EN_0_0, 1);
	IPP_SET_F(base, IPP_R_BYR_DRCCLCT_GRID_EN, IPP_F_BYR_DRCCLCT_GRID_EN_0_1, 1);

	/* find grid size for grid0 */
	_ipp_hw_find_drc_grid(
		size_cfg, stripe_input,
		&grid_0_frac_bit,
		&grid_0_char_win_size,
		bds_scale_unit_shift,
		IPP_DRC_ZSL,
		grid_0_step,
		grid_0_end,
		grid_0_size
	);

	if (grid_0_char_win_size == 0)
		IPP_SET_F(base, IPP_R_BYR_DRCCLCT_GRID_EN, IPP_F_BYR_DRCCLCT_GRID_EN_0_0, 0);

	/* find grid size for grid1 */
	_ipp_hw_find_drc_grid(
		size_cfg, stripe_input,
		&grid_1_frac_bit,
		&grid_1_char_win_size,
		bds_scale_unit_shift,
		IPP_DRC_STRP,
		grid_1_step,
		grid_1_end,
		grid_1_size
	);

	if (grid_1_char_win_size == 0)
		IPP_SET_F(base, IPP_R_BYR_DRCCLCT_GRID_EN, IPP_F_BYR_DRCCLCT_GRID_EN_0_1, 0);

	/* Set Register DRC grid0 (ZSL) */
	IPP_SET_R(base, IPP_R_BYR_DRCCLCT_GRID_STEP, grid_0_step[0]);
	IPP_SET_R(base, IPP_R_BYR_DRCCLCT_GRID_STEP_2, grid_0_step[1]);

	IPP_SET_R(base, IPP_R_BYR_DRCCLCT_GRID_END, grid_0_end[0]);
	IPP_SET_R(base, IPP_R_BYR_DRCCLCT_GRID_END_2, grid_0_end[1]);

	IPP_SET_F(base, IPP_R_BYR_DRCCLCT_GRID_SIZE, IPP_F_BYR_DRCCLCT_GRID_SIZE_0_0, grid_0_size[0]);
	IPP_SET_F(base, IPP_R_BYR_DRCCLCT_GRID_SIZE, IPP_F_BYR_DRCCLCT_GRID_SIZE_1_0, grid_0_size[1]);

	IPP_SET_F(base, IPP_R_BYR_DRCCLCT_CHAR_WIN_SIZE_BITS,
				IPP_F_BYR_DRCCLCT_CHAR_WIN_SIZE_BITS_0_0, grid_0_char_win_size);

	/* Set Register DRC grid1 (STRP) */
	IPP_SET_R(base, IPP_R_BYR_DRCCLCT_GRID_STEP_1, grid_1_step[0]);
	IPP_SET_R(base, IPP_R_BYR_DRCCLCT_GRID_STEP_3, grid_1_step[1]);

	IPP_SET_R(base, IPP_R_BYR_DRCCLCT_GRID_END_1, grid_1_end[0]);
	IPP_SET_R(base, IPP_R_BYR_DRCCLCT_GRID_END_3, grid_1_end[1]);

	IPP_SET_F(base, IPP_R_BYR_DRCCLCT_GRID_SIZE, IPP_F_BYR_DRCCLCT_GRID_SIZE_0_1, grid_1_size[0]);
	IPP_SET_F(base, IPP_R_BYR_DRCCLCT_GRID_SIZE, IPP_F_BYR_DRCCLCT_GRID_SIZE_1_1, grid_1_size[1]);

	IPP_SET_F(base, IPP_R_BYR_DRCCLCT_CHAR_WIN_SIZE_BITS,
				IPP_F_BYR_DRCCLCT_CHAR_WIN_SIZE_BITS_0_1, grid_1_char_win_size);

    /* Update size_cfg */
	size_cfg->drc_zsl.w = grid_0_size[0];
	size_cfg->drc_zsl.h = grid_0_size[1];
	size_cfg->drc_strp.w = grid_1_size[0];
	size_cfg->drc_strp.h = grid_1_size[1];
	size_cfg->drc_grid_step[IPP_DRC_ZSL][0] = grid_0_step[0];
	size_cfg->drc_grid_step[IPP_DRC_ZSL][1] = grid_0_step[1];
	size_cfg->drc_grid_step[IPP_DRC_STRP][0] = grid_1_step[0];
	size_cfg->drc_grid_step[IPP_DRC_STRP][1] = grid_1_step[1];
}

/*
 * HW Information APIs
 */
static void _ipp_hw_g_cdaf_stat(void __iomem *base, void *data)
{
	u32 i;
	u32 *dst = (u32 *)data;
	u32 stat_length = stat_buf_info[IS_IPP_CDAF].w;

	/* Initialize the read access pointer */
	IPP_SET_F_DIRECT(base, IPP_R_BYR_CDAF_STAT_START_ADD,
			IPP_F_BYR_CDAF_STAT_START_ADD, 0);

	for (i = 0; i < stat_length; i++)
		dst[i] = IPP_GET_R(base, IPP_R_BYR_CDAF_STAT_ACCESS);

}

int ipp_hw_g_stat_data(void __iomem *base, u32 stat_id, void *data)
{
	void (*func_g_stat)(void __iomem *base, void *stat);

	switch (stat_id) {
	case IPP_STAT_CDAF:
		func_g_stat = _ipp_hw_g_cdaf_stat;
		break;
	default:
		warn_hw("[IPP] Not supported stat_id %d",  stat_id);
		return -EINVAL;
	}

	func_g_stat(base, data);

	return 0;
}
void ipp_hw_s_stat_cfg(u32 sd_id, dma_addr_t addr, struct taa_param_set *p_set)
{
	struct param_dma_output *dma_out;

	switch (sd_id) {
	case IS_IPP_STAT:
		dma_out = &p_set->dma_output_stat;
		p_set->output_dva_stat[0] = addr;
		break;
	default:
		return;
	}

	dma_out->format = DMA_INOUT_FORMAT_BAYER;
	dma_out->order = DMA_INOUT_ORDER_NO;
	dma_out->bitwidth = DMA_INOUT_BIT_WIDTH_8BIT;
	dma_out->msb = dma_out->bitwidth - 1;
	dma_out->plane = DMA_INOUT_PLANE_1;
}

void ipp_hw_init_read_access_pointer(void __iomem *base)
{
	/* Initialize the read access pointer */
	IPP_SET_F_DIRECT(base, IPP_R_BYR_CDAF_STAT_START_ADD, IPP_F_BYR_CDAF_STAT_START_ADD, 0);
}

/*
 * DEBUG
 */
void ipp_hw_dump(void __iomem *base)
{
	/* Initialize the read access pointer */
	IPP_SET_F_DIRECT(base, IPP_R_BYR_CDAF_STAT_START_ADD, IPP_F_BYR_CDAF_STAT_START_ADD, 0);

	is_hw_dump_regs(base, "IPP_v14.30", ipp_regs, IPP_REG_CNT, IS_REG_DUMP_TO_KLOG);
}

void ipp_hw_print_stall_status(void __iomem *base, int ch)
{
	u32 val;
	u32 cin_col, cin_row;

	/* stall out status */
	val = IPP_GET_R(base, IPP_R_IP_STALL_OUT_STAT);
	info_hw("[IPP%d] STALL_OUT_STAT 0x%08x\n", ch, val);

	/* CINFIFO status */
	val = IPP_GET_R(base, IPP_R_BYR_CINFIFO_ERROR_STATE);
	info_hw("[IPP%d] ERROR_STATE 0x%08x\n", ch, val);

	cin_col = IPP_GET_R(base, IPP_F_BYR_CINFIFO_COL_CNT);
	cin_row = IPP_GET_R(base, IPP_F_BYR_CINFIFO_LINE_CNT);

	info_hw("[IPP%d] DBG_CIN in %dx%d\n", ch, cin_col, cin_row);
}

void ipp_hw_s_crc(void *base, u32 seed)
{
	IPP_SET_F(base, IPP_R_BYR_STRGEN_STREAM_CRC,
			IPP_F_BYR_STRGEN_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_BYR_CROP0_STREAM_CRC,
			IPP_F_BYR_CROP0_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_BYR_BITMASK_STREAM_CRC,
			IPP_F_BYR_BITMASK_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_BYR_BLC_STREAM_CRC,
			IPP_F_BYR_BLC_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_BYR_CGRAS_CRC,
			IPP_F_BYR_CGRAS_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_BYR_DESPECKLE_STREAM_CRC,
			IPP_F_BYR_DESPECKLE_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_BYR_THSTAT_CRC,
			IPP_F_BYR_THSTAT_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_BYR_WBG_STREAM_CRC,
			IPP_F_BYR_WBG_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_BYR_PREGAMMA_STREAM_CRC,
			IPP_F_BYR_PREGAMMA_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_BDS_STREAM_CRC,
			IPP_F_BYR_BDS_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_BYR_DRCCLCT_STREAM_CRC,
			IPP_F_BYR_DRCCLCT_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_BYR_CROP2_STREAM_CRC,
			IPP_F_BYR_CROP2_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_STAT_WDMASTRP_CRC_SEED,
			IPP_F_STAT_WDMASTRP_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_STAT_WDMADRCGRID0_CRC_SEED,
			IPP_F_STAT_WDMADRCGRID0_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_STAT_WDMAZSL_CRC_SEED,
			IPP_F_STAT_WDMAZSL_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_STAT_WDMADRCGRID1_CRC_SEED,
			IPP_F_STAT_WDMADRCGRID1_CRC_SEED, seed);
	IPP_SET_F(base, IPP_R_STAT_WDMAMERGED_CRC_SEED,
			IPP_F_STAT_WDMAMERGED_CRC_SEED, seed);
}

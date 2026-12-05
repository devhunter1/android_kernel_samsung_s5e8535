// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * ITP v1.20(14.30) HW control APIs
 *
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/delay.h>
#include "pablo-hw-api-itp.h"
#include "is-hw.h"
#include "is-hw-control.h"
#include "pablo-hw-common-dma-client.h"
#include "sfr/pablo-sfr-itp-v14_30.h"
#include "is-stripe.h"

/* IP register direct read/write */
#define ITP_SET_R_DIRECT(base, R, val) \
	is_hw_set_reg(base, &itp_regs[R], val)
#define ITP_SET_R(base, set, R, val) \
	is_hw_set_reg(base + GET_COREX_OFFSET(set), &itp_regs[R], val)
#define ITP_GET_R_DIRECT(base, R) \
	is_hw_get_reg(base, &itp_regs[R])
#define ITP_GET_R(base, set, R) \
	is_hw_get_reg(base + GET_COREX_OFFSET(set), &itp_regs[R])

#define ITP_SET_F_DIRECT(base, R, F, val) \
	is_hw_set_field(base, &itp_regs[R], &itp_fields[F], val)
#define ITP_SET_F(base, set, R, F, val) \
	is_hw_set_field(base + GET_COREX_OFFSET(set), &itp_regs[R], &itp_fields[F], val)
#define ITP_GET_F_DIRECT(base, R, F) \
	is_hw_get_field(base, &itp_regs[R], &itp_fields[F])
#define ITP_GET_F(base, set, R, F) \
	is_hw_get_field(base + GET_COREX_OFFSET(set), &itp_regs[R], &itp_fields[F])
#define ITP_SET_V(reg_val, F, val) \
		is_hw_set_field_value(reg_val, &itp_fields[F], val)

#define VBLANK_CYCLE 0xA
#define HBLANK_CYCLE 0x2E
#define PBLANK_CYCLE 0

#define info_itp(fmt, args...) info_common("[HW][ITP]", fmt, ##args)
#define info_itp_ver(fmt, args...) info_common("[HW][ITP](v14.30)", fmt, ##args)
#define err_itp(fmt, args...)                                                                     \
	err_common("[HW][ITP][ERR]%s:%d:", fmt "\n", __func__, __LINE__, ##args)
#define dbg_itp(level, fmt, args...)                                                              \
	dbg_common((is_get_debug_param(IS_DEBUG_PARAM_HW)) >= (level), "[HW][ITP]", fmt, ##args)

static const char *const is_hw_itp_rdma_name[] = {
	"ITP_RDMA_BYR",
	"ITP_RDMA_DRC_GRID",
};

static const char *const is_hw_itp_wdma_name[] = {
	"ITP_WDMA_YUV",
};

u32 itp_hw_g_int_status(void __iomem *base, u32 id, bool clear)
{
	u32 src_all;
	u32 offset = 0x10;

	src_all = ITP_GET_R_DIRECT(base, ITP_R_CONTINT_SIPUITP1P20P0_INT1 + (offset * id));

	if (clear)
		ITP_SET_R_DIRECT(base, ITP_R_CONTINT_SIPUITP1P20P0_INT1_CLEAR + (offset * id), src_all);

	return src_all;
}
KUNIT_EXPORT_SYMBOL(itp_hw_g_int_status);

unsigned int itp_hw_is_occurred0(unsigned int status, enum itp_event_type type)
{
	u32 mask;

	switch (type) {
	case INTR0_FRAME_START:
		mask = 1 << FRAME_START;
		break;
	case INTR0_FRAME_END:
		mask = 1 << FRAME_END_INTERRUPT;
		break;
	case INTR0_ERR:
		mask = INT1_ERR_MASK;
		break;
	default:
		return 0;
	}

	return status & mask;
}
KUNIT_EXPORT_SYMBOL(itp_hw_is_occurred0);

int itp_hw_rdma_create(struct pablo_common_dma_client *dma, void *base, u32 dma_id)
{
	void __iomem *dma_base;
	int ret = SET_SUCCESS;
	char *name;

	name = __getname();
	if (!name) {
		err_hw("[ITP] Failed to get name buffer");
		return -ENOMEM;
	}

	switch (dma_id) {
	case ITP_RDMA_BYR:
		dma_base = base + itp_regs[ITP_R_BYR_RDMABYRIN_CLIENT_ENABLE].sfr_offset;
		snprintf(name, PATH_MAX, "ITP_RDMA_BYR");
		break;
	case ITP_RDMA_DRC:
		dma_base = base + itp_regs[ITP_R_STAT_RDMADRCGRID0_CLIENT_ENABLE].sfr_offset;
		snprintf(name, PATH_MAX, "ITP_RDMA_DRC");
		break;
	default:
		err_hw("[ITP] NOT support DMA[%d]", dma_id);
		ret = SET_ERROR;
		goto err_dma_create;
	}

	ret = pablo_hw_dma_client_set_ops(dma);
	ret |= pablo_dma_client_create(dma, dma_base, dma_id, name);

err_dma_create:
	__putname(name);

	return ret;
}
KUNIT_EXPORT_SYMBOL(itp_hw_rdma_create);

int itp_hw_wdma_create(struct pablo_common_dma_client *dma, void *base, u32 dma_id)
{
	void __iomem *dma_base;
	int ret = SET_SUCCESS;
	char *name;

	name = __getname();
	if (!name) {
		err_hw("[ITP] Failed to get name buffer");
		return -ENOMEM;
	}

	switch (dma_id) {
	case ITP_WDMA_YUV:
		dma_base = base + itp_regs[ITP_R_YUV_WDMAYUVOUT_CLIENT_ENABLE].sfr_offset;
		snprintf(name, PATH_MAX, "ITP_WDMA_YUV");
		break;
	default:
		err_hw("[ITP] NOT support DMA[%d]", dma_id);
		ret = SET_ERROR;
		goto err_dma_create;
	}

	ret = pablo_hw_dma_client_set_ops(dma);
	ret |= pablo_dma_client_create(dma, dma_base, dma_id, name);

err_dma_create:
	__putname(name);

	return ret;
}
KUNIT_EXPORT_SYMBOL(itp_hw_wdma_create);

u32 itp_hw_s_reset(void __iomem *base)
{
	ITP_SET_R_DIRECT(base, ITP_R_SW_RESET, 1);

	return 0;
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_reset);

int itp_hw_wait_idle(void __iomem *base)
{
	u32 try_cnt = 0;

	while (!ITP_GET_F_DIRECT(base, ITP_R_IDLENESS_STATUS, ITP_F_IDLENESS_STATUS)) {
		udelay(3); /* 3us * 10000 = 30ms */

		if (++try_cnt >= ITP_TRY_COUNT) {
			err_hw("[ITP] Failed to wait idle");

			return -EBUSY;
		}

		dbg_hw(2, "[ITP]%s: try_cnt %d\n", __func__, try_cnt);
	}

	return 0;
}
KUNIT_EXPORT_SYMBOL(itp_hw_wait_idle);

void itp_hw_s_corex_init(void __iomem *base, bool enable)
{
	ITP_SET_R_DIRECT(base, ITP_R_COREX_ENABLE, enable);
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_corex_init);

static void _itp_hw_s_coutfifo_init(void __iomem *base)
{
	u32 val = 0;

	val = ITP_SET_V(val, ITP_F_YUV_COUTFIFO_T2_DISABLE_WAIT_FOR_FS, 0);
	val = ITP_SET_V(val, ITP_F_YUV_COUTFIFO_T2_RESET_COUNTER_AT_FS, 0);
	ITP_SET_R_DIRECT(base, ITP_R_YUV_COUTFIFO_T2_WAIT_FOR_FS, val);

	val = 0;
	val = ITP_SET_V(val, ITP_F_YUV_COUTFIFO_COL_ERROR_EN, 1);
	val = ITP_SET_V(val, ITP_F_YUV_COUTFIFO_LINE_ERROR_EN, 1);
	val = ITP_SET_V(val, ITP_F_YUV_COUTFIFO_TOTAL_SIZE_ERROR_EN, 1);
	ITP_SET_R_DIRECT(base, ITP_R_YUV_COUTFIFO_ERROR_ENABLE, val);

	ITP_SET_R_DIRECT(base, ITP_R_YUV_COUTFIFO_COUNT_AT_STALL, 1);
	ITP_SET_R_DIRECT(base, ITP_R_YUV_COUTFIFO_STALL_EN_THR, 9); /* max */
}

void itp_hw_s_init(void __iomem *base)
{
	ITP_SET_F_DIRECT(base, ITP_R_AUTO_MASK_PREADY, ITP_F_AUTO_MASK_PREADY, 1);
	ITP_SET_F_DIRECT(base, ITP_R_IP_PROCESSING, ITP_F_IP_PROCESSING, 0x1);

	_itp_hw_s_coutfifo_init(base);
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_init);

void itp_hw_s_one_shot_enable(void __iomem *base)
{
	ITP_SET_F_DIRECT(base, ITP_R_ONE_SHOT_ENABLE, ITP_F_ONE_SHOT_ENABLE, 0);
	ITP_SET_F_DIRECT(base, ITP_R_ONE_SHOT_ENABLE, ITP_F_ONE_SHOT_ENABLE, 1);
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_one_shot_enable);

static void _itp_hw_s_common(void __iomem *base, u32 set_id)
{
	u32 val;

	ITP_SET_F_DIRECT(base, ITP_R_INTERRUPT_AUTO_MASK, ITP_F_INTERRUPT_AUTO_MASK, 1);
	ITP_SET_F_DIRECT(base, ITP_R_IP_USE_CINFIFO_FRAME_START_IN, ITP_F_IP_USE_CINFIFO_FRAME_START_IN, 0);

	ITP_SET_F(base, set_id, ITP_R_BYR_CROP_BYPASS, ITP_F_BYR_CROP_BYPASS, 0x0);
	ITP_SET_R(base, set_id, ITP_R_IP_ROL_SELECT, 0x3FF);
	ITP_SET_R(base, set_id, ITP_R_IP_ROL_MODE, 1);

	ITP_SET_R_DIRECT(base, ITP_R_DMA_SIPUITP1P20P0_DEBUG, 1);

	/* HW GUIDE */
	ITP_SET_R(base, set_id, ITP_R_DMA_SIPUITP1P20P0_WR_SLOT_LEN_0, 0x1);
	ITP_SET_R(base, set_id, ITP_R_DMA_SIPUITP1P20P0_SLOT_REG_WR0_8, 0x0);
	ITP_SET_R(base, set_id, ITP_R_DMA_SIPUITP1P20P0_SLOT_REG_WR0_9, 0x0);

	val = 0;
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_0, 0);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_1, 1);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_2, 2);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_3, 3);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_4, 4);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_5, 5);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_6, 6);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_7, 7);
	ITP_SET_R(base, set_id, ITP_R_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_0, val);

	val = 0;
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_8, 8);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_9, 9);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_10, 10);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_11, 11);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_12, 12);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_13, 13);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_14, 14);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_15, 15);
	ITP_SET_R(base, set_id, ITP_R_DMA_SIPUITP1P20P0_QOS_LUT_RD_0_1, val);

	val = 0;
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_0, 0);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_1, 1);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_2, 2);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_3, 3);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_4, 4);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_5, 5);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_6, 6);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_7, 7);
	ITP_SET_R(base, set_id, ITP_R_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_0, val);

	val = 0;
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_8, 8);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_9, 9);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_10, 10);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_11, 11);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_12, 12);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_13, 13);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_14, 14);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_15, 15);
	ITP_SET_R(base, set_id, ITP_R_DMA_SIPUITP1P20P0_QOS_LUT_RD_1_1, val);

	val = 0;
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_0, 0);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_1, 1);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_2, 2);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_3, 3);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_4, 4);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_5, 5);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_6, 6);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_7, 7);
	ITP_SET_R(base, set_id, ITP_R_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_0, val);

	val = 0;
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_8, 8);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_9, 9);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_10, 10);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_11, 11);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_12, 12);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_13, 13);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_14, 14);
	val = ITP_SET_V(val, ITP_F_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_15, 15);
	ITP_SET_R(base, set_id, ITP_R_DMA_SIPUITP1P20P0_QOS_LUT_WR_0_1, val);

	ITP_SET_R(base, set_id, ITP_R_DMACLUSTER_SIPUITP1P20P0_WRITE_CLUSTER_1_SLOT_CONFIGURATION_1, 0xFF);

	/* 444 to 422*/
	ITP_SET_F(base, set_id, ITP_R_YUV_YUV444TO422_CONTROL, ITP_F_YUV_YUV444TO422_CH3_INV_EN, 0x1);
	ITP_SET_F(base, set_id, ITP_R_YUV_YUV444TO422_BYPASS, ITP_F_YUV_YUV444TO422_BYPASS, 0x0);

	/* CONVERTER */
	ITP_SET_R(base, set_id, ITP_R_YUV_CONVERTER_CONVREGS_FORMAT_SEL, ITP_FMT_YUV422);
	ITP_SET_R(base, set_id, ITP_R_YUV_CONVERTER_CONVREGS_CH0_SEL, ITP_R_Y);
	ITP_SET_R(base, set_id, ITP_R_YUV_CONVERTER_CONVREGS_CH1_SEL, ITP_G_U);
	ITP_SET_R(base, set_id, ITP_R_YUV_CONVERTER_CONVREGS_CH2_SEL, ITP_B_V);
	ITP_SET_R(base, set_id, ITP_R_YUV_CONVERTER_CONVREGS_POS_U, 0);
	ITP_SET_R(base, set_id, ITP_R_YUV_CONVERTER_CONVREGS_POS_V, 1); /* Cb first */
}

static void _itp_hw_s_order(void __iomem *base, u32 set_id, u32 order)
{
	ITP_SET_F(base, set_id, ITP_R_BYR_DNS_PIXEL_ORDER, ITP_F_BYR_DNS_PIXEL_ORDER, order);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_PIXEL_ORDER, ITP_F_BYR_DMSC_PIXEL_ORDER, order);
	ITP_SET_F(base, set_id, ITP_R_RGB_SHARPENING_PIXEL_ORDER, ITP_F_RGB_SHARPENING_PIXEL_ORDER, order);
	ITP_SET_F(base, set_id, ITP_R_BYR_NOISEFILTER_PIXEL_ORDER, ITP_F_BYR_NOISEFILTER_PIXEL_ORDER, order);
	ITP_SET_F(base, set_id, ITP_R_YUV_YUV444TO422_CONTROL, ITP_F_YUV_YUV444TO422_ORDER, 0);
}

static void _itp_hw_s_cinfifo(void __iomem *base, u32 set_id, bool enable)
{
	ITP_SET_R(base, set_id, ITP_R_BYR_CINFIFO_CINFIFO_ENABLE, enable);
}

static void _itp_hw_s_coutfifo(void __iomem *base, u32 set_id, struct param_otf_output *otf_output,
	struct param_stripe_input *stripe_input)
{
	u32 enable = otf_output->cmd;
	u32 height = otf_output->height;
	u32 width;

	if (!stripe_input->total_count) {
		width = otf_output->width;
	} else {
		u32 idx = stripe_input->index;
		u32 strip_w = ZERO_IF_NEG(stripe_input->stripe_roi_start_pos_x[idx + 1] -
			      stripe_input->stripe_roi_start_pos_x[idx]);
		width = strip_w + stripe_input->left_margin + stripe_input->right_margin;
	}
	dbg_hw(1, "[API][%s] enable(%d) (%dx%d)\n", __func__, enable, width, height);

	if (enable) {
		ITP_SET_F(base, set_id, ITP_R_YUV_COUTFIFO_IMAGE_DIMENSIONS,
			ITP_F_YUV_COUTFIFO_IMAGE_WIDTH, width);
		ITP_SET_F(base, set_id, ITP_R_YUV_COUTFIFO_IMAGE_DIMENSIONS,
			ITP_F_YUV_COUTFIFO_IMAGE_HEIGHT, height);

		ITP_SET_R(base, set_id, ITP_R_YUV_COUTFIFO_T1_INTERVAL, ITP_MIN_VBLANK);
		ITP_SET_R(base, set_id, ITP_R_YUV_COUTFIFO_T3_INTERVAL, ITP_MIN_HBLANK);
	}

	ITP_SET_R(base, set_id, ITP_R_YUV_COUTFIFO_CINFIFO_ENABLE, enable);
}

static void _itp_hw_s_int_mask(void __iomem *base, u32 set_id)
{
	ITP_SET_F_DIRECT(base,
			ITP_R_CONTINT_SIPUITP1P20P0_LEVEL_PULSE_N_SEL,
			ITP_F_CONTINT_SIPUITP1P20P0_LEVEL_PULSE_N_SEL,
			(BIT_MASK(ITP_INT_LEVEL) | BIT_MASK(ITP_INT_PULSE)));

	ITP_SET_F(base, set_id, ITP_R_IP_USE_END_INTERRUPT_ENABLE, ITP_F_IP_USE_END_INTERRUPT_ENABLE, 0);
	ITP_SET_F(base, set_id, ITP_R_IP_END_INTERRUPT_ENABLE, ITP_F_IP_END_INTERRUPT_ENABLE, 0);
	ITP_SET_R(base, set_id, ITP_R_IP_CORRUPTED_INTERRUPT_ENABLE, INT_CRPT_EN_MASK);

	ITP_SET_R_DIRECT(base, ITP_R_CONTINT_SIPUITP1P20P0_INT1_ENABLE, INT1_EN_MASK);
	ITP_SET_R_DIRECT(base, ITP_R_CONTINT_SIPUITP1P20P0_INT2_ENABLE, INT2_EN_MASK);
}

static void _itp_hw_s_shadow(void __iomem *base)
{
	/* shadow disable */
	ITP_SET_F_DIRECT(base, ITP_R_SELREGISTER, ITP_F_SELREGISTER, ITP_SHADOW_SET_A);
	ITP_SET_F_DIRECT(base, ITP_R_SELREGISTERMODE, ITP_F_SELREGISTERMODE, ITP_IMMEDIATE_MODE);
	ITP_SET_F_DIRECT(base, ITP_R_SHADOW_CONTROL, ITP_F_SHADOW_DISABLE, ITP_SHADOW_DIS);
	ITP_SET_F_DIRECT(base, ITP_R_SHADOW_SW_TRIGGER, ITP_F_SHADOW_SW_TRIGGER, 1);
}

static void _itp_hw_s_path(void __iomem *base)
{
	ITP_SET_F_DIRECT(base, ITP_R_IP_CHAIN_INPUT_SELECT, ITP_F_IP_CHAIN_INPUT_SELECT, RDMA);
}

void itp_hw_s_core(struct pablo_mmio *base, u32 set_id, struct isp_param_set *param_set)
{
	struct param_otf_output *otf_output;
	struct param_dma_input *dma_input;
	struct param_stripe_input *stripe_input;
	bool cinfifo_en;
	u32 order;

	dma_input = &param_set->dma_input;
	otf_output = &param_set->otf_output;
	stripe_input = &param_set->stripe_input;

	cinfifo_en = false; /* Use only RDMA input */
	order = dma_input->order;

	_itp_hw_s_cinfifo(base, set_id, cinfifo_en);
	_itp_hw_s_coutfifo(base, set_id, otf_output, stripe_input);
	_itp_hw_s_path(base);
	_itp_hw_s_common(base, set_id);
	_itp_hw_s_order(base, set_id, order);
	_itp_hw_s_int_mask(base, set_id);
	_itp_hw_s_shadow(base);
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_core);

static void itp_hw_s_dmsc_coeff(void __iomem *base, u32 set_id)
{
	ITP_SET_R(base, set_id, ITP_R_BYR_DMSC_CONFIG, 0x4A8004E);

	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_HORVERINTERP,
		ITP_F_BYR_DMSC_ENHTHRESH_VAL, 159);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_HORVERINTERP_1,
		ITP_F_BYR_DMSC_FIX_YELLOW_C, 8);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_HORVERINTERP_2,
		ITP_F_BYR_DMSC_FIX_YELLOW_SLOPE, 7);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_HORVERINTERP_2,
		ITP_F_BYR_DMSC_COLOR_GRADE_MULT, 1001);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_HORVERINTERP_3,
		ITP_F_BYR_DMSC_COLOR_GRADE_THRESH, 205);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_MTRX3BY3PARAMS,
		ITP_F_BYR_DMSC_GRADIENT_GRADE_CENT, 220);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_MTRX3BY3PARAMS,
		ITP_F_BYR_DMSC_MONOCHROM, 216);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_MTRX3BY3PARAMS,
		ITP_F_BYR_DMSC_GREEN_GRADE_THRESH, 11);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_MTRX3BY3PARAMS_1,
		ITP_F_BYR_DMSC_GREEN_GRADE_MULT, 784);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_PLUSSCROSSDETECTOR,
		ITP_F_BYR_DMSC_VARIANT_NORM_FACTOR, 942);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_PLUSSCROSSDETECTOR_1,
		ITP_F_BYR_DMSC_PLUS_FAVOR_THRESH, 11);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_PLUSSCROSSDETECTOR_2,
		ITP_F_BYR_DMSC_MONO_ALG_LOW, 79);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_PLUSSCROSSDETECTOR_3,
		ITP_F_BYR_DMSC_MONO_ALG_HIGH, 83);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_DECISIONMIXEDPIXEL,
		ITP_F_BYR_DMSC_DECISION_THRESH, 0);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_ANTISPARKLEANTIALIASING,
		ITP_F_BYR_DMSC_SATVAL, 138);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_ANTISPARKLEANTIALIASING_1,
		ITP_F_BYR_DMSC_DESAT_THRESH, 102);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_POSTPROCESSINGFALSECOLORREMOVAL,
		ITP_F_BYR_DMSC_LINE_SUPPORT, 3);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_POSTPROCESSINGFALSECOLORREMOVAL,
		ITP_F_BYR_DMSC_VERT_COL_MULT, 272);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_POSTPROCESSINGFALSECOLORREMOVAL_1,
		ITP_F_BYR_DMSC_VERT_COL_THR, 430);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_POSTPROCESSINGFALSECOLORREMOVAL_2,
		ITP_F_BYR_DMSC_VERT_COL_WEIGHT, 4);

	ITP_SET_R(base, set_id, ITP_R_BYR_DMSC_SATSHARPBLUR_CONFIG, 0x7983);

	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_NEAREDGEDESATURATION,
		ITP_F_BYR_DMSC_EDGE_DESAT, 21);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_NEAREDGEDESATURATION_1,
		ITP_F_BYR_DMSC_EDGE_DESAT_THRESH_LOW, 245);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_NEAREDGEDESATURATION_2,
		ITP_F_BYR_DMSC_EDGE_DESAT_THRESH_HIGH, 103);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_NEAREDGEDESATURATION_3,
		ITP_F_BYR_DMSC_EDGE_DESAT_LMT, 4);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_NEARGRAYDESATURATION,
		ITP_F_BYR_DMSC_NEAR_GRAY_DESAT, 33);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_NEARGRAYDESATURATION,
		ITP_F_BYR_DMSC_NEAR_GRAY_DESAT_MIX_THR, 12);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_NEARGRAYDESATURATION,
		ITP_F_BYR_DMSC_NEAR_GRAY_MULT, 1183);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_DEMNARROWSHARPENING,
		ITP_F_BYR_DMSC_SHARPEN_LOW, 12);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_DEMNARROWSHARPENING,
		ITP_F_BYR_DMSC_SHARPEN_HIGH, 25);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_DEMNARROWSHARPENING,
		ITP_F_BYR_DMSC_SHARPEN_THRESH, 24);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_DEMNARROWSHARPENING_1,
		ITP_F_BYR_DMSC_SHARP_LOW_LIMIT, 70);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_DESPECKLEFORDEMSHARPENING,
		ITP_F_BYR_DMSC_DESPCKLE4DEMSHARP, 4);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_DESPECKLEFORDEMSHARPENING,
		ITP_F_BYR_DMSC_DFD_REDUCE_COEFF, 3);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_DEMDENOISINGANDBLURRING,
		ITP_F_BYR_DMSC_GRD_NOISE_VAL, 6);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_DEMDENOISINGANDBLURRING,
		ITP_F_BYR_DMSC_GBD_NOISE_VAL, 8);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_DEMDENOISINGANDBLURRING,
		ITP_F_BYR_DMSC_BLUR_LOW, 21);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_DEMDENOISINGANDBLURRING,
		ITP_F_BYR_DMSC_BLUR_HIGH, 234);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_DEMDENOISINGANDBLURRING,
		ITP_F_BYR_DMSC_BLUR_RANGE, 3);
}

static void itp_hw_s_rgb2yuv_coeff(void __iomem *base, u32 set_id)
{
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_COEFF, 4899);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_COEFF_1, -2763);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_COEFF_2, 8192);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_COEFF_3, 9617);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_COEFF_4, -5427);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_COEFF_5, -6859);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_COEFF_6, 1868);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_COEFF_7, 8192);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_COEFF_8, -1331);

	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_OFFSET, 0);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_OFFSET_1, 512);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_OFFSET_2, 512);

	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_LIMITS, 0);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_LIMITS_1, 1023);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_LIMITS_2, 0);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_LIMITS_3, 1023);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_LIMITS_4, 0);
	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_LIMITS_5, 1023);

	ITP_SET_R(base, set_id, ITP_R_RGB_RGBTOYUV_LSHIFT, 0);
}

static void itp_hw_s_444to422_coeff(void __iomem *base, u32 set_id)
{
	ITP_SET_F(base, set_id, ITP_R_YUV_YUV444TO422_COEFFS,
		ITP_F_YUV_YUV444TO422_COEFFS_0_0, 0);
	ITP_SET_F(base, set_id, ITP_R_YUV_YUV444TO422_COEFFS,
		ITP_F_YUV_YUV444TO422_COEFFS_0_1, 32);
	ITP_SET_F(base, set_id, ITP_R_YUV_YUV444TO422_COEFFS,
		ITP_F_YUV_YUV444TO422_COEFFS_0_2, 64);
	ITP_SET_F(base, set_id, ITP_R_YUV_YUV444TO422_COEFFS,
		ITP_F_YUV_YUV444TO422_COEFFS_0_3, 32);
	ITP_SET_F(base, set_id, ITP_R_YUV_YUV444TO422_COEFFS_1,
		ITP_F_YUV_YUV444TO422_COEFFS_0_4, 0);
}

void itp_hw_s_block_bypass(void __iomem *base, u32 set_id)
{
	ITP_SET_F(base, set_id, ITP_R_BYR_CROP_BYPASS, ITP_F_BYR_CROP_BYPASS, 0x0);
	ITP_SET_F(base, set_id, ITP_R_BYR_BITMASK_BYPASS, ITP_F_BYR_BITMASK_BYPASS, 0x0);
	ITP_SET_F(base, set_id, ITP_R_BYR_DMSC_BYPASS, ITP_F_BYR_DMSC_BYPASS, 0x0);
	ITP_SET_F(base, set_id, ITP_R_RGB_RGBTOYUV_BYPASS, ITP_F_RGB_RGBTOYUV_BYPASS, 0x0);

	ITP_SET_F(base, set_id, ITP_R_RGB_POSTGAMMA_BYPASS, ITP_F_RGB_POSTGAMMA_BYPASS, 0x1);
	ITP_SET_F(base, set_id, ITP_R_RGB_CCM9_BYPASS, ITP_F_RGB_CCM9_BYPASS, 0x1);
	ITP_SET_F(base, set_id, ITP_R_YUV_CROP_BYPASS, ITP_F_YUV_CROP_BYPASS, 0x1);
	ITP_SET_F(base, set_id, ITP_F_BYR_DNS_BYPASS, ITP_F_BYR_DNS_BYPASS, 0x1);
	ITP_SET_F(base, set_id, ITP_R_RGB_SHARPENING_BYPASS, ITP_F_RGB_SHARPENING_BYPASS, 0x1);
	ITP_SET_F(base, set_id, ITP_R_RGB_DITHER_BYPASS, ITP_F_RGB_DITHER_BYPASS, 0x1);
	ITP_SET_F(base, set_id, ITP_R_RGB_STAINKILLER_BYPASS, ITP_F_RGB_STAINKILLER_BYPASS, 0x1);
	ITP_SET_F(base, set_id, ITP_R_RGB_DRCDIST_BYPASS, ITP_F_RGB_DRCDIST_BYPASS, 0x1);
	ITP_SET_F(base, set_id, ITP_R_RGB_DRCTMC_BYPASS, ITP_F_RGB_DRCTMC_BYPASS, 0x1);
	ITP_SET_F(base, set_id, ITP_R_RGB_SKIND_BYPASS_REG, ITP_F_RGB_SKIND_BYPASS, 0x1);
	ITP_SET_F(base, set_id, ITP_R_RGB_GAMMARGB_BYPASS, ITP_F_RGB_GAMMARGB_BYPASS, 0x1);
	ITP_SET_F(base, set_id, ITP_R_BYR_NOISEFILTER_BYPASS, ITP_F_BYR_NOISEFILTER_BYPASS, 0x1);
	ITP_SET_F(base, set_id, ITP_R_RGB_NSMIX_BYPASS, ITP_F_RGB_NSMIX_BYPASS, 0x1);
	ITP_SET_F(base, set_id, ITP_R_YUV_SHARPADDER_BYPASS, ITP_F_YUV_SHARPADDER_BYPASS, 0x1);

	itp_hw_s_dmsc_coeff(base, set_id);
	itp_hw_s_rgb2yuv_coeff(base, set_id);
	itp_hw_s_444to422_coeff(base, set_id);
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_block_bypass);

static u32 __itp_count_leading_zeros(u32 x)
{
	unsigned int y;
	int n;

	n = 32;
	y = x >> 16;

	if (y != 0) {
		n = n - 16;
		x = y;
	}

	y = x >> 8;

	if (y != 0) {
		n = n - 8;
		x = y;
	}

	y = x >> 4;

	if (y != 0) {
		n = n - 4;
		x = y;
	}

	y = x >> 2;

	if (y != 0) {
		n = n - 2;
		x = y;
	}

	y = x >> 1;

	if (y != 0)
		return (u32)(n - 2);

	return (u32)(n - x);
}

static u32 __itp_calc_drc_grid_step_bit(u32 instance, u32 fcount, u32 val, u32 scale)
{
	u32 step;

	if (!val)
		return 0;

	step = ZERO_IF_NEG(31 - __itp_count_leading_zeros(val / scale));

	mdbg_hw(2, "[ITP][API][F:%d] drc_grid_step_bit(%d)\n", instance, fcount, step);

	return step;
}

static u32 __itp_calc_drc_dist_right_center(u32 instance, u32 fcount, u32 step, u32 en_00, u32 col_offset)
{
	u32 ret;

	if (col_offset)
		ret = ((1 << (step + 1)) - ((2 * col_offset) % (1 << (step + 1))) +
			(1 << (step + 1 - en_00)) - 1) % (1 << (step + 1));
	else
		ret = (1 << (step + 1 - en_00)) - 1;

	mdbg_hw(2, "[ITP][API][F:%d] offset(%d) right_center(%d)\n",
		instance, fcount, col_offset, ret);

	return ret;
}

static void __itp_hw_s_drc_cmd(struct param_dma_input *input_drc,
	struct pablo_itp_config *conf, u32 instance, u32 fcount)
{
	u32 cmd, enable;

	cmd = input_drc->cmd;
	enable = (conf->drc_bypass == 0) ? 1 : 0;
	if (cmd != enable) {
		mdbg_hw(2, "[F:%d] drc rdma setting mismatched : rdma %d, bypass %d\n",
			instance, fcount, cmd, conf->drc_bypass);
		input_drc->cmd = DMA_INPUT_COMMAND_DISABLE;
		conf->drc_bypass = 1;
	}

	if (!input_drc->width || !input_drc->height) {
		err_hw("[ITP] input DRC size is invalid, W:%d, H:%d", input_drc->width,
			input_drc->height);
		input_drc->cmd = DMA_INPUT_COMMAND_DISABLE;
		conf->drc_bypass = 1;
	}

	mdbg_hw(2, "[ITP][API][F:%d] DRC_RDMA_CMD(%d) DRC_BYPASS(%d)\n",
		instance, fcount, input_drc->cmd, conf->drc_bypass);
}

static u32 __itp_hw_calc_prev_ip_stripe_region_num(const struct param_stripe_input *strip_input)
{
	u32 region_num = 1;
	u32 h_pix_num[MAX_STRIPE_REGION_NUM];
	u32 max_width;
	struct is_crop in_crop;

	if (!strip_input)
		return region_num;

	INIT_CROP(&in_crop);
	if (strip_input->full_width > GROUP_3AA_MAX_WIDTH) {
		region_num = DIV_ROUND_UP(strip_input->full_width - STRIPE_MARGIN_WIDTH * 2,
				rounddown(GROUP_3AA_MAX_WIDTH - STRIPE_MARGIN_WIDTH * 2,
				STRIPE_MARGIN_WIDTH));

		in_crop.w = strip_input->full_width;
		max_width = is_ischain_g_stripe_start_pos(&in_crop, &in_crop, region_num,
							h_pix_num);
		if (max_width > GROUP_3AA_MAX_WIDTH)
			++region_num;
	}

	return region_num;
}

static u32 __itp_hw_drc_calc_start_pos_x(const struct param_stripe_input *strip_input)
{
	u32 ipp_region_num = 1;
	u32 start_pos_x;
	u32 sub_itp_stripe_count;

	ipp_region_num = __itp_hw_calc_prev_ip_stripe_region_num(strip_input);
	sub_itp_stripe_count = strip_input->total_count / ipp_region_num;
	if (strip_input->total_count && strip_input->index >= sub_itp_stripe_count)
		start_pos_x = ZERO_IF_NEG(strip_input->start_pos_x -
			(strip_input->stripe_roi_start_pos_x[sub_itp_stripe_count] - strip_input->left_margin));
	else
		start_pos_x = strip_input->start_pos_x;

	return start_pos_x;
}

int itp_hw_s_drc(void __iomem *base, u32 set_id, u32 instance, u32 fcount,
	struct pablo_itp_config *conf, struct isp_param_set *param_set, struct itp_cfg *cfg)
{
	struct param_dma_input *input_drc;
	struct param_stripe_input *strip_input;
	u32 strip_enable;
	u32 drc_bypass;
	u32 drc_grid_step;
	u32 drc_grid_step_bit;
	u32 drc_dist_right_center;
	u32 drc_start_pos_x;
	u64 drc_dist_center_sq;
	u32 scale;
	u32 bds_scale_unit_shift = 12;

	input_drc = &param_set->dma_input_drc;
	strip_input = &param_set->stripe_input;
	strip_enable = !!strip_input->total_count;
	drc_grid_step = cfg->grid_step_w;
	input_drc->width = cfg->grid_size_w;
	input_drc->height = cfg->grid_size_h;
	if (!strip_input->index)
		param_set->drc_offset = 0;
	else if (strip_input->total_count && !(strip_input->index %
				(strip_input->total_count / __itp_hw_calc_prev_ip_stripe_region_num(strip_input))))
		param_set->drc_offset +=
			ALIGN(PIXELS_TO_BYTES(input_drc->width, input_drc->bitwidth), 8) * input_drc->height;

	__itp_hw_s_drc_cmd(input_drc, conf, instance, fcount);

	drc_bypass = conf->drc_bypass;
	ITP_SET_R(base, set_id, ITP_R_RGB_DRCDIST_BYPASS, drc_bypass);
	ITP_SET_R(base, set_id, ITP_R_RGB_DRCTMC_BYPASS, drc_bypass);
	ITP_SET_R(base, set_id, ITP_R_RGB_DRCDIST_GRID_EN, !drc_bypass);

	if (!drc_bypass) {
		ITP_SET_F(base, set_id, ITP_R_RGB_DRCDIST_CONFIG,
			ITP_F_RGB_DRCDIST_NOT_FIRST_STRIP, 0);
		ITP_SET_R(base, set_id, ITP_R_RGB_DRCDIST_COL_OFFSET_EN_FOR_STRIP, strip_enable);

		/* DRC STRP */
		if (conf->drc_idx == 1 && param_set->dma_input.width && cfg->bcrop_w)
			scale = (cfg->bcrop_w << bds_scale_unit_shift) / param_set->dma_input.width;
		/* DRC ZSL */
		else
			scale = 1 << bds_scale_unit_shift;

		drc_grid_step_bit = __itp_calc_drc_grid_step_bit(instance, fcount, drc_grid_step, scale);
		ITP_SET_F(base, set_id, ITP_R_RGB_DRCDIST_GRID_STEP_BITS,
			ITP_F_RGB_DRCDIST_GRID_STEP_BITS, drc_grid_step_bit);

		ITP_SET_F(base, set_id, ITP_R_RGB_DRCDIST_GRID_START_OFFSET_EN,
			ITP_F_RGB_DRCDIST_GRID_START_OFFSET_EN_0_0, 0);
		ITP_SET_F(base, set_id, ITP_R_RGB_DRCDIST_GRID_START_OFFSET_EN,
			ITP_F_RGB_DRCDIST_GRID_START_OFFSET_EN_1_0, 0);

		drc_start_pos_x = __itp_hw_drc_calc_start_pos_x(strip_input);
		ITP_SET_R(base, set_id, ITP_R_RGB_DRCDIST_COL_OFFSET_FOR_STRIP, drc_start_pos_x);

		drc_dist_right_center = __itp_calc_drc_dist_right_center(instance, fcount,
			drc_grid_step_bit, 0, strip_input->start_pos_x);
		ITP_SET_R(base, set_id, ITP_R_RGB_DRCDIST_DIST_RIGHT_CENTER, drc_dist_right_center);
		drc_dist_center_sq = (u64) drc_dist_right_center * drc_dist_right_center;
		ITP_SET_R(base, set_id, ITP_R_RGB_DRCDIST_DIST_RIGHT_CENTER_SQ, (u32) drc_dist_center_sq);
	}
	return 0;
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_drc);

static void __itp_re_calc_face_region(struct param_stripe_input *strip_input,
	u32 *sx, u32 *sy, u32 *ex, u32 *ey)
{
	u32 strip_index;
	u32 start_position;
	u32 strip_width;
	u32 strip_height;

	if (strip_input->total_count <= 0)
		return;

	strip_index = strip_input->index;
	start_position = strip_input->start_pos_x;
	strip_width = strip_input->stripe_roi_start_pos_x[strip_index + 1]
		- strip_input->stripe_roi_start_pos_x[strip_index]
		+ strip_input->left_margin + strip_input->right_margin;
	strip_height = strip_input->full_height;

	*sx = clamp(*sx - start_position, 0, strip_width);
	*sy = clamp(*sy, 0, strip_height);
	*ex = clamp(*ex - start_position, 0, strip_width);
	*ey = clamp(*ey, 0, strip_height);

	if ((*sx == *ex) || (*sy == *ey)) {
		*sx = 0;
		*sy = 0;
		*ex = 0;
		*ey = 0;
	}
}

int itp_hw_s_face_region(void __iomem *base, u32 set_id,
	struct pablo_itp_config *conf, struct isp_param_set *param_set)
{
	int i;
	u32 sx_reg, sy_reg, ex_reg, ey_reg;
	u32 sx_field, sy_field, ex_field, ey_field;
	u32 start_x, start_y, end_x, end_y;

	if (conf->snadd_face_count > SHARP_MAX_FACE_COUNT) {
		err_hw("[ITP] invalid snadd_face_count [%d]", conf->snadd_face_count);
		return -EINVAL;
	}

	for (i = 0; i < conf->snadd_face_count; i++) {
		sx_reg = ITP_R_YUV_SHARPADDER_FACE_REGION_X1 + (i / 2);
		sy_reg = ITP_R_YUV_SHARPADDER_FACE_REGION_Y1 + (i / 2);
		ex_reg = ITP_R_YUV_SHARPADDER_FACE_REGION_X2 + (i / 2);
		ey_reg = ITP_R_YUV_SHARPADDER_FACE_REGION_Y2 + (i / 2);

		sx_field = ITP_F_YUV_SHARPADDER_FACE_REGION_X1_0_0 + i;
		sy_field = ITP_F_YUV_SHARPADDER_FACE_REGION_Y1_0_0 + i;
		ex_field = ITP_F_YUV_SHARPADDER_FACE_REGION_X2_0_0 + i;
		ey_field = ITP_F_YUV_SHARPADDER_FACE_REGION_Y2_0_0 + i;

		start_x = conf->snadd_face_region_start_x[i];
		start_y = conf->snadd_face_region_start_y[i];
		end_x = conf->snadd_face_region_end_x[i];
		end_y = conf->snadd_face_region_end_y[i];

		/* face region re-calculation for strip */
		__itp_re_calc_face_region(&param_set->stripe_input, &start_x, &start_y, &end_x, &end_y);

		ITP_SET_F(base, set_id, sx_reg, sx_field, start_x);
		ITP_SET_F(base, set_id, sy_reg, sy_field, start_y);
		ITP_SET_F(base, set_id, ex_reg, ex_field, end_x);
		ITP_SET_F(base, set_id, ey_reg, ey_field, end_y);
	}

	return 0;
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_face_region);

void itp_hw_s_crop_size(void __iomem *base, u32 set_id, enum itp_bcrop_type bcrop_num,
	struct isp_param_set *param_set, u32 x, u32 y, u32 w, u32 h)
{
	switch (bcrop_num) {
	case ITP_BYR_CROP:
		dbg_hw(1, "[API][%s] ITP_BYR_CROP -> x(%d), y(%d), w(%d), h(%d)\n",
			__func__, x, y, w, h);
		ITP_SET_F(base, set_id, ITP_R_BYR_CROP_BYPASS, ITP_F_BYR_CROP_BYPASS, 0x0);
		ITP_SET_F(base, set_id, ITP_R_BYR_CROP_START_X, ITP_F_BYR_CROP_START_X, x);
		ITP_SET_F(base, set_id, ITP_R_BYR_CROP_START_Y, ITP_F_BYR_CROP_START_Y, y);
		ITP_SET_F(base, set_id, ITP_R_BYR_CROP_SIZE_X, ITP_F_BYR_CROP_SIZE_X, w);
		ITP_SET_F(base, set_id, ITP_R_BYR_CROP_SIZE_Y, ITP_F_BYR_CROP_SIZE_Y, h);
		break;
	case ITP_YUV_CROP:
		if (param_set->stripe_input.total_count > 0) {
			const struct param_stripe_input *stripe_input = &param_set->stripe_input;
			const u32 region_id = stripe_input->index;
			const u32 start_pos_x_with_margin = stripe_input->start_pos_x;
			u32 start_pos_x_without_margin = stripe_input->stripe_roi_start_pos_x[region_id];
			u32 stripe_width_without_margin =
				ZERO_IF_NEG(stripe_input->stripe_roi_start_pos_x[region_id + 1]
				- stripe_input->stripe_roi_start_pos_x[region_id]);

			x = ZERO_IF_NEG(start_pos_x_without_margin - start_pos_x_with_margin);
			w = stripe_width_without_margin;
		}

		dbg_hw(1, "[API][%s] ITP_YUV_CROP -> x(%d), y(%d), w(%d), h(%d)\n",
			__func__, x, y, w, h);
		ITP_SET_F(base, set_id, ITP_R_YUV_CROP_BYPASS, ITP_F_YUV_CROP_BYPASS, 0x0);
		ITP_SET_F(base, set_id, ITP_R_YUV_CROP_START_X, ITP_F_YUV_CROP_START_X, x);
		ITP_SET_F(base, set_id, ITP_R_YUV_CROP_START_Y, ITP_F_YUV_CROP_START_Y, y);
		ITP_SET_F(base, set_id, ITP_R_YUV_CROP_SIZE_X, ITP_F_YUV_CROP_SIZE_X, w);
		ITP_SET_F(base, set_id, ITP_R_YUV_CROP_SIZE_Y, ITP_F_YUV_CROP_SIZE_Y, h);
		break;
	default:
		err_hw("[ITP] invalid bcrop number[%d]", bcrop_num);
		break;
	}
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_crop_size);

void itp_hw_s_module_size(void __iomem *base, u32 set_id,
	struct pablo_itp_config *conf, struct isp_param_set *param_set,
	struct itp_cfg *cfg)
{
	u32 sensor_w, sensor_h;
	u32 crop_x, crop_y;
	u32 ratio_x, ratio_y;
	const struct param_stripe_input *stripe_input = &param_set->stripe_input;
	const u64 binning_factor_x1_256 = 256;
	const u64 binning_factor_x1_1024 = 1024;

	sensor_w = cfg->sensor_calibrated_width;
	sensor_h = cfg->sensor_calibrated_height;

	/* DNS */
	if (stripe_input->total_count > 0)
		crop_x = stripe_input->start_pos_x;
	else
		crop_x = cfg->bcrop_x;

	crop_x = crop_x * cfg->sensor_binning_x / 1000;
	crop_y = cfg->bcrop_y * cfg->sensor_binning_y / 1000;
	ratio_x = cfg->sensor_binning_x * binning_factor_x1_256 / 1000;
	ratio_y = cfg->sensor_binning_y * binning_factor_x1_256 / 1000;

	ITP_SET_R(base, set_id, ITP_R_BYR_DNS_START_X, crop_x);
	ITP_SET_R(base, set_id, ITP_R_BYR_DNS_START_Y, crop_y);
	ITP_SET_R(base, set_id, ITP_R_BYR_DNS_STEP_X, ratio_x);
	ITP_SET_R(base, set_id, ITP_R_BYR_DNS_STEP_Y, ratio_y);
	ITP_SET_R(base, set_id, ITP_R_BYR_DNS_SENSOR_WIDTH, sensor_w);
	ITP_SET_R(base, set_id, ITP_R_BYR_DNS_SENSOR_HEIGHT, sensor_h);

	dbg_hw(1, "[API][%s] dns_size(%dx%d) dns_crop(%dx%d) xstep(%d) ystep(%d)\n",
		__func__, sensor_w, sensor_h, crop_x, crop_y, ratio_x, ratio_y);

	/* STK */
	ratio_x = cfg->sensor_binning_x * binning_factor_x1_1024 / 1000;
	ratio_y = cfg->sensor_binning_y * binning_factor_x1_1024 / 1000;
	if (!conf->stainkiller_radialgain_en) {
		sensor_w = 320;
		sensor_h = 240;
		crop_x = 0;
		crop_y = 0;
	}
	ITP_SET_R(base, set_id, ITP_R_RGB_STAINKILLER_CROPX, crop_x);
	ITP_SET_R(base, set_id, ITP_R_RGB_STAINKILLER_CROPY, crop_y);
	ITP_SET_R(base, set_id, ITP_R_RGB_STAINKILLER_XBIN, ratio_x);
	ITP_SET_R(base, set_id, ITP_R_RGB_STAINKILLER_YBIN, ratio_y);
	ITP_SET_R(base, set_id, ITP_R_RGB_STAINKILLER_X_IMAGE_SIZE, sensor_w);
	ITP_SET_R(base, set_id, ITP_R_RGB_STAINKILLER_Y_IMAGE_SIZE, sensor_h);

	dbg_hw(1, "[API][%s] stk_size(%dx%d) stk_crop(%dx%d) xbin(%d) ybin(%d)\n",
		__func__, sensor_w, sensor_h, crop_x, crop_y, ratio_x, ratio_y);
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_module_size);

void itp_hw_dump(void __iomem *base)
{
	is_hw_dump_regs(base, "ITP_v14.30", itp_regs, ITP_REG_CNT, IS_REG_DUMP_TO_KLOG);
}
KUNIT_EXPORT_SYMBOL(itp_hw_dump);

void itp_hw_dma_dump(struct pablo_common_dma_client *dma)
{
	CALL_DMA_OPS(dma, dma_print_info, 0);
}
KUNIT_EXPORT_SYMBOL(itp_hw_dma_dump);

int itp_hw_g_input_param(struct isp_param_set *param_set, u32 instance, u32 id,
	struct param_dma_input **dma_input, dma_addr_t **input_dva)
{
	int ret = 0;

	switch (id) {
	case ITP_RDMA_BYR:
		*input_dva = param_set->input_dva;
		*dma_input = &param_set->dma_input;
		break;
	case ITP_RDMA_DRC:
		*input_dva = param_set->input_dva_drc;
		*dma_input = &param_set->dma_input_drc;
		break;
	default:
		merr_hw("invalid ID (%d)", instance, id);
		ret = -EINVAL;
		break;
	}

	return ret;
}
KUNIT_EXPORT_SYMBOL(itp_hw_g_input_param);

int itp_hw_g_output_param(struct isp_param_set *param_set, u32 instance, u32 id,
	struct param_dma_output **dma_output, dma_addr_t **output_dva)
{
	int ret = 0;

	switch (id) {
	case ITP_WDMA_YUV:
		*output_dva = param_set->output_dva_yuv;
		*dma_output = &param_set->dma_output_yuv;
		break;
	default:
		merr_hw("invalid ID (%d)", instance, id);
		ret = -EINVAL;
		break;
	}

	return ret;
}
KUNIT_EXPORT_SYMBOL(itp_hw_g_output_param);

void itp_hw_s_dma_corex_id(struct pablo_common_dma_client *dma, u32 set_id)
{
	CALL_DMA_OPS(dma, dma_set_corex_id, set_id);
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_dma_corex_id);

static u32 __itp_hw_g_drc_stripe_addr_offset(void __iomem *base, u32 set_id,
	const struct param_stripe_input *stripe_input)
{
	u32 grid_step_bits_x;
	u32 grid_start_offset_en_x;
	u32 first_grid_size;
	u32 start_pos_x;

	if (!stripe_input || stripe_input->total_count == 0)
		return 0;

	grid_step_bits_x = ITP_GET_F(base, set_id,
		ITP_R_RGB_DRCDIST_GRID_STEP_BITS, ITP_F_RGB_DRCDIST_GRID_STEP_BITS);
	grid_start_offset_en_x = ITP_GET_F(base, set_id,
		ITP_R_RGB_DRCDIST_GRID_START_OFFSET_EN, ITP_F_RGB_DRCDIST_GRID_START_OFFSET_EN_0_0);
	first_grid_size = (1U << (grid_step_bits_x - grid_start_offset_en_x));

	start_pos_x = __itp_hw_drc_calc_start_pos_x(stripe_input);

	if (start_pos_x <= first_grid_size)
		return 0;

	return (start_pos_x - first_grid_size) >> grid_step_bits_x;
}

int itp_hw_s_rdma_init(void __iomem *base, u32 set_id, struct pablo_common_dma_client *dma,
	struct param_dma_input *dma_input, struct param_stripe_input *stripe_input,
	u32 enable, struct is_crop *dma_crop_cfg)
{
	int ret;
	u32 dma_width, dma_height;
	u32 hwformat, bitwidth, pixelsize;
	u32 burst_length;
	u32 linegap, pregap, postgap, pixelgap, stallgap;
	u32 bpad_value;
	u32 outstanding_limit, burst_alignment;
	u32 lwidth, stride;
	u32 strip_width;
	u32 align;

	/*
	 * HW Flow : input image(bayer 8bit) -> IsItpInBittage(8bits->10bits) -> DMA processing (10bit->8bit)
	 * whether the input image is 8bit or 10bit, IsItpInBittage is always 10.
	 * this is MSG guide.
	 */
	const u32 is_itp_in_bittage = 10;

	ret = CALL_DMA_OPS(dma, dma_enable, enable);
	if (enable == 0)
		return 0;

	hwformat = dma_input->format;
	bitwidth = dma_input->bitwidth;
	pixelsize = dma_input->msb + 1;
	dma_width = dma_input->width;
	dma_height = dma_input->height;

	switch (dma->id) {
	case ITP_RDMA_BYR:
		burst_length = 9;
		linegap = 48;
		pregap = 5;
		postgap = 4;
		pixelgap = 0;
		stallgap = 1;
		bpad_value = 0;
		outstanding_limit = 3;
		burst_alignment = 0;
		align = 16;

		if (stripe_input->total_count > 0) {
			strip_width = ZERO_IF_NEG(stripe_input->stripe_roi_start_pos_x[stripe_input->index + 1]
				- stripe_input->stripe_roi_start_pos_x[stripe_input->index]);
			strip_width += stripe_input->left_margin + stripe_input->right_margin;
			lwidth = strip_width;
		} else {
			lwidth = dma_width;
		}

		break;
	case ITP_RDMA_DRC:
		burst_length = 5;
		linegap = 48;
		pregap = 5;
		postgap = 4;
		pixelgap = 0;
		stallgap = 0;
		bpad_value = 0;
		outstanding_limit = 3;
		burst_alignment = 2;
		align = 8;

		if (stripe_input->index > 0)
			lwidth = ZERO_IF_NEG(dma_width - __itp_hw_g_drc_stripe_addr_offset(base, set_id, stripe_input));
		else
			lwidth = dma_width;

		if (bitwidth != DMA_INOUT_BIT_WIDTH_8BIT) {
			err_itp("DRC input should be a 8bit");
			return -EINVAL;
		}

		break;
	default:
		err_itp("invalid dma_id[%d]", dma->id);
		return -EINVAL;
	}

	lwidth = PIXELS_TO_BYTES(lwidth, bitwidth);
	stride = ALIGN(PIXELS_TO_BYTES(dma_width, bitwidth), align);

	ret |= CALL_DMA_OPS(dma, dma_set_size, lwidth, dma_height);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_lwidth, lwidth);
	ret |= CALL_DMA_OPS(dma, dma_set_total_width, stride);
	ret |= CALL_DMA_OPS(dma, dma_set_burst_length, burst_length);
	ret |= CALL_DMA_OPS(dma, dma_set_line_gap, linegap);
	ret |= CALL_DMA_OPS(dma, dma_set_pre_gap, pregap);
	ret |= CALL_DMA_OPS(dma, dma_set_post_gap, postgap);
	ret |= CALL_DMA_OPS(dma, dma_set_pixel_gap, pixelgap);
	ret |= CALL_DMA_OPS(dma, dma_set_stall_gap, stallgap);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_packing, bitwidth);
	ret |= CALL_DMA_OPS(dma, dma_set_flush, 0);
	ret |= CALL_DMA_OPS(dma, dma_set_outstanding_limit, outstanding_limit);
	ret |= CALL_DMA_OPS(dma, dma_set_burst_alignment, burst_alignment);
	ret |= CALL_DMA_OPS(dma, dma_set_track_size, lwidth, dma_height);
	ret |= CALL_DMA_OPS(dma, dma_set_track_enable, 1);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_bpad_value, DMA_SET_CALC, is_itp_in_bittage, bpad_value);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_bpad_type, DMA_SET_DIRECT, bitwidth, bpad_value);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_bshift, DMA_SET_CALC, is_itp_in_bittage, bpad_value);

	return ret;
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_rdma_init);

int itp_hw_s_rdma_addr(void __iomem *base, struct pablo_common_dma_client *dma,
	u32 set_id, u32 id, struct isp_param_set *param_set, dma_addr_t *input_dva)
{
	dma_addr_t dva_off = *input_dva;
	struct param_stripe_input *stripe_input = &param_set->stripe_input;

	if (stripe_input && stripe_input->total_count > 0) {
		if (id == ITP_RDMA_DRC) {
			dva_off = *input_dva + param_set->drc_offset +
				__itp_hw_g_drc_stripe_addr_offset(base, set_id, stripe_input);
		}
		else
			dva_off = *input_dva + stripe_input->start_pos_x;
	}

	return CALL_DMA_OPS(dma, dma_set_img_addr, dva_off);
}

KUNIT_EXPORT_SYMBOL(itp_hw_s_rdma_addr);

int itp_hw_s_rdma_act_clnt(void __iomem *base, u32 set_id, u32 id)
{
	u32 val;

	if (id >= ITP_RDMA_MAX)
		return -EINVAL;

	val = ITP_GET_R(base, set_id, ITP_R_DMA_SIPUITP1P20P0_ACT_RD_CLNT_0);
	val = val | BIT(id);
	ITP_SET_R(base, set_id, ITP_R_DMA_SIPUITP1P20P0_ACT_RD_CLNT_0, val);

	return 0;
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_rdma_act_clnt);

int itp_hw_s_rdma_cluster_enable(void __iomem *base, u32 set_id, u32 id)
{
	u32 val;

	if (id >= ITP_RDMA_MAX)
		return -EINVAL;

	val = ITP_GET_R(base, set_id, ITP_R_DMACLUSTER_SIPUITP1P20P0_READ_CLUSTER_1_CLIENT_ENABLE);
	val = ITP_SET_V(val, ITP_F_DMACLUSTER_SIPUITP1P20P0_READ_CLUSTER_1_CLIENT_0_ENABLE + id, 1);
	ITP_SET_R(base, set_id, ITP_R_DMACLUSTER_SIPUITP1P20P0_READ_CLUSTER_1_CLIENT_ENABLE, val);

	return 0;
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_rdma_cluster_enable);

int itp_hw_s_wdma_init(struct pablo_common_dma_client *dma, struct isp_param_set *param_set,
	void *base, u32 set_id, u32 enable)
{
	struct param_dma_input *dma_input;
	struct param_dma_output *dma_output;
	struct param_stripe_input *stripe_input;
	u32 bitwidth;
	u32 width, height;
	u32 geom_full_width, full_width;
	u32 strip_enable;
	u32 burst_length;
	u32 ppack_set;
	u32 pmix_set;
	u32 bpad_shift;
	u32 outstanding_limit, burst_alignment;
	u32 lwidth;
	int ret;

	if (dma->id >= ITP_WDMA_MAX)
		return -EINVAL;

	ret = CALL_DMA_OPS(dma, dma_enable, enable);
	if (enable == 0)
		return 0;

	dma_output = &param_set->dma_output_yuv;
	dma_input = &param_set->dma_input;

	strip_enable = (param_set->stripe_input.total_count == 0) ? 0 : 1;
	if (strip_enable) {
		stripe_input = &param_set->stripe_input;
		width = ZERO_IF_NEG(stripe_input->stripe_roi_start_pos_x[stripe_input->index + 1]
				- stripe_input->stripe_roi_start_pos_x[stripe_input->index]);

		full_width = stripe_input->full_width;
	} else {
		width = dma_output->width;
		full_width = width;
	}

	/* Function Map Guide */
	height = dma_output->height;
	bitwidth = dma_output->bitwidth * 2;
	burst_length = 0;
	ppack_set = 4;
	pmix_set = 0;
	bpad_shift = 4;
	outstanding_limit = 3;
	burst_alignment = 1;
	lwidth = DIV_ROUND_UP(width * bitwidth, 8);
	geom_full_width = DIV_ROUND_UP(full_width * bitwidth, 8);

	ret |= CALL_DMA_OPS(dma, dma_set_size, lwidth, height);
	ret |= CALL_DMA_OPS(dma, dma_set_total_width, ALIGN(geom_full_width, 16));
	ret |= CALL_DMA_OPS(dma, dma_set_burst_length, burst_length);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_packing, bitwidth);
	ret |= CALL_DMA_OPS(dma, dma_set_outstanding_limit, outstanding_limit);
	ret |= CALL_DMA_OPS(dma, dma_set_burst_alignment, burst_alignment);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_bpad_value, DMA_SET_DIRECT, 0, 0);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_bpad_type, DMA_SET_DIRECT, 0, 0);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_bshift, DMA_SET_DIRECT, 0, bpad_shift);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_ppack_set, ppack_set);
	ret |= CALL_DMA_OPS(dma, dma_set_fmt_pmix_set, pmix_set);
	ret |= CALL_DMA_OPS(dma, dma_set_flush, 0);
	ret |= CALL_DMA_OPS(dma, dma_set_track_size, lwidth, height);
	ret |= CALL_DMA_OPS(dma, dma_set_track_enable, 1);

	return ret;
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_wdma_init);

int itp_hw_s_wdma_addr(struct pablo_common_dma_client *dma, dma_addr_t *addr)
{
	return CALL_DMA_OPS(dma, dma_set_img_addr, *addr);
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_wdma_addr);

void itp_hw_s_wdma_act_clnt(void __iomem *base, u32 set_id)
{
	/* ITP_WDMA_YUV only */
	ITP_SET_R(base, set_id, ITP_R_DMA_SIPUITP1P20P0_ACT_WR_CLNT_0, 0x2);
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_wdma_act_clnt);

int itp_hw_s_wdma_cluster_enable(void __iomem *base, u32 set_id, u32 id)
{
	if (id >= ITP_WDMA_MAX)
		return -EINVAL;

	ITP_SET_R(base, set_id, ITP_R_DMACLUSTER_SIPUITP1P20P0_WRITE_CLUSTER_1_CLIENT_ENABLE, 0x3);

	return 0;
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_wdma_cluster_enable);

int itp_hw_g_rdma_max_cnt(void)
{
	return ITP_RDMA_MAX;
}
KUNIT_EXPORT_SYMBOL(itp_hw_g_rdma_max_cnt);

int itp_hw_g_wdma_max_cnt(void)
{
	return ITP_WDMA_MAX;
}
KUNIT_EXPORT_SYMBOL(itp_hw_g_wdma_max_cnt);

void itp_hw_update_param(struct isp_param *src, IS_DECLARE_PMAP(pmap), struct isp_param_set *dst)
{
	/* check input */
	if (test_bit(PARAM_ISP_DMA_INPUT, pmap))
		memcpy(&dst->dma_input, &src->dma_input,
				sizeof(struct param_dma_input));

	if (test_bit(PARAM_ISP_RDMA_DRC, pmap))
		memcpy(&dst->dma_input_drc, &src->drc_input,
				sizeof(struct param_dma_input));

	/* check output */
	if (test_bit(PARAM_ISP_OTF_OUTPUT, pmap))
		memcpy(&dst->otf_output, &src->otf_output,
				sizeof(struct param_otf_output));

	if (test_bit(PARAM_ISP_WDMA_OUTPUT, pmap))
		memcpy(&dst->dma_output_yuv, &src->dma_output,
				sizeof(struct param_dma_output));

	if (test_bit(PARAM_ISP_STRIPE_INPUT, pmap))
		memcpy(&dst->stripe_input, &src->stripe_input,
				sizeof(struct param_stripe_input));
}
KUNIT_EXPORT_SYMBOL(itp_hw_update_param);

int itp_hw_g_rdma_param_ptr(u32 id, struct is_frame *dma_frame, struct isp_param_set *param_set,
	char *name, dma_addr_t **dma_frame_dva, struct param_dma_input **pdi,
	dma_addr_t **param_set_dva)
{
	int ret = 0;

	switch (id) {
	case ITP_RDMA_BYR:
		*dma_frame_dva = dma_frame->dvaddr_buffer;
		*pdi = &param_set->dma_input;
		*param_set_dva = param_set->input_dva;
		sprintf(name, "itp_img");
		break;
	case ITP_RDMA_DRC:
		*dma_frame_dva = dma_frame->dva_itp_drc;
		*pdi = &param_set->dma_input_drc;
		*param_set_dva = param_set->input_dva_drc;
		sprintf(name, "byrp_hdr");
		break;
	default:
		ret = -EINVAL;
		err_hw("[BYRP] invalid rdma param id[%d]", id);
		break;
	}

	return ret;
}
KUNIT_EXPORT_SYMBOL(itp_hw_g_rdma_param_ptr);

int itp_hw_g_wdma_param_ptr(u32 id, struct is_frame *dma_frame, struct isp_param_set *param_set,
	char *name, dma_addr_t **dma_frame_dva, struct param_dma_output **pdo,
	dma_addr_t **param_set_dva)
{
	int ret = 0;

	switch (id) {
	case ITP_WDMA_YUV:
		*dma_frame_dva = dma_frame->dva_itp_yuv;
		*pdo = &param_set->dma_output_yuv;
		*param_set_dva = param_set->output_dva_yuv;
		sprintf(name, "itp_wdma_yuv");
		break;
	default:
		ret = -EINVAL;
		err_hw("[BYRP] invalid wdma param id[%d]", id);
		break;
	}

	return ret;
}
KUNIT_EXPORT_SYMBOL(itp_hw_g_wdma_param_ptr);

void itp_hw_s_crc(void *base, u32 seed)
{
	ITP_SET_F_DIRECT(base, ITP_R_SIPUITP1P20P0_AXICRC_SEED_0,
			ITP_F_SIPUITP1P20P0_AXICRC_SEED_0, seed);
	ITP_SET_F_DIRECT(base, ITP_R_YUV_WDMAYUVOUT_CRC_SEED,
			ITP_F_YUV_WDMAYUVOUT_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_SIPUITP1P20P0_AXICRC_SEED_2,
			ITP_F_SIPUITP1P20P0_AXICRC_SEED_2, seed);
	ITP_SET_F_DIRECT(base, ITP_R_BYR_CROP_STREAM_CRC,
			ITP_F_BYR_CROP_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_BYR_BITMASK_STREAM_CRC,
			ITP_F_BYR_BITMASK_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_YUV_CROP_STREAM_CRC,
			ITP_F_YUV_CROP_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_BYR_DNS_STREAM_CRC,
			ITP_F_BYR_DNS_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_BYR_DMSC_STREAM_CRC,
			ITP_F_BYR_DMSC_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_RGB_SHARPENING_STREAM_CRC,
			ITP_F_RGB_SHARPENING_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_RGB_DITHER_STREAM_CRC,
			ITP_F_RGB_DITHER_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_RGB_STAINKILLER_STREAM_CRC,
			ITP_F_RGB_STAINKILLER_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_RGB_POSTGAMMA_STREAM_CRC,
			ITP_F_RGB_POSTGAMMA_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_RGB_DRCDIST_STREAM_CRC,
			ITP_F_RGB_DRCDIST_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_RGB_DRCTMC_STREAM_CRC,
			ITP_F_RGB_DRCTMC_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_RGB_CCM9_STREAM_CRC,
			ITP_F_RGB_CCM9_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_RGB_SKIND_STREAM_CRC,
			ITP_F_RGB_SKIND_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_RGB_GAMMARGB_STREAM_CRC,
			ITP_F_RGB_GAMMARGB_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_RGB_RGBTOYUV_STREAM_CRC,
			ITP_F_RGB_RGBTOYUV_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_BYR_NOISEFILTER_STREAM_CRC,
			ITP_F_BYR_NOISEFILTER_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_RGB_NSMIX_STREAM_CRC,
			ITP_F_RGB_NSMIX_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_YUV_SHARPADDER_STREAM_CRC,
			ITP_F_YUV_SHARPADDER_CRC_SEED, seed);
	ITP_SET_F_DIRECT(base, ITP_R_YUV_YUV444TO422_STREAM_CRC,
			ITP_F_YUV_YUV444TO422_CRC_SEED, seed);
}
KUNIT_EXPORT_SYMBOL(itp_hw_s_crc);

// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo IS driver
 *
 * Exynos Pablo IS CSI HW control functions
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/module.h>
#include <linux/delay.h>
#include <linux/kernel.h>
#include <linux/errno.h>
#include <linux/platform_device.h>
#include <linux/io.h>
#if IS_ENABLED(CONFIG_EXYNOS_OTP)
#include <linux/exynos_otp.h>
#endif

#include "pablo-hw-api-common.h"
#include "is-config.h"
#include "is-type.h"
#include "is-hw.h"
#include "is-device-csi.h"
#include "is-hw-api-csi.h"
#include "is-hw-csi-v5_4_3.h"
#include "is-device-sensor.h"
#include "pablo-hw-phy.h"

u32 csi_hw_get_version(u32 __iomem *base_reg)
{
	return is_hw_get_reg(base_reg, &csi_regs[CSIS_R_CSIS_VERSION]);
}

u32 csi_hw_s_fcount(u32 __iomem *base_reg, u32 vc, u32 count)
{
	is_hw_set_reg(base_reg, &csi_regs[CSIS_R_FRM_CNT_CH0 + vc], count);

	return is_hw_get_reg(base_reg, &csi_regs[CSIS_R_FRM_CNT_CH0 + vc]);
}

u32 csi_hw_g_fcount(u32 __iomem *base_reg, u32 vc)
{
	return is_hw_get_reg(base_reg, &csi_regs[CSIS_R_FRM_CNT_CH0 + vc]);
}

int csi_hw_reset(u32 __iomem *base_reg)
{
	int ret = 0;
	u32 retry = 10;

	is_hw_set_field(base_reg, &csi_regs[CSIS_R_CSIS_CMN_CTRL],
			&csi_fields[CSIS_F_SW_RESET], 1);

	while (--retry) {
		udelay(10);
		if (is_hw_get_field(base_reg, &csi_regs[CSIS_R_CSIS_CMN_CTRL],
			&csi_fields[CSIS_F_SW_RESET]) != 1)
			break;
	}

	/* Q-channel enable */
#ifdef ENABLE_HWACG_CONTROL
	is_hw_set_field(base_reg, &csi_regs[CSIS_R_CSIS_CMN_CTRL],
			&csi_fields[CSIS_F_QCHANNEL_EN], 1);
#endif

	if (!retry) {
		err("reset is fail(%d)", retry);
		ret = -EINVAL;
		goto p_err;
	}

p_err:
	return ret;
}

int csi_hw_s_lane(u32 __iomem *base_reg, u32 lanes, u32 use_cphy)
{
	u32 lane;

	/* lane number */
	is_hw_set_field(base_reg, &csi_regs[CSIS_R_CSIS_CMN_CTRL],
		&csi_fields[CSIS_F_LANE_NUMBER], lanes);

	if (use_cphy) {
		/* TO DO: set valid lane values for Cphy */
		switch (lanes) {
		case CSI_DATA_LANES_1:
			/* lane 0 */
			lane = (0x3);
			break;
		case CSI_DATA_LANES_2:
			/* lane 0 + lane 1 */
			lane = (0x3);
			break;
		case CSI_DATA_LANES_3:
			/* lane 0 + lane 1 + lane 2 */
			lane = (0xF);
			break;
		default:
			err("lanes is invalid(%d)", lanes);
			lane = (0xF);
			break;
		}
	} else {
		switch (lanes) {
		case CSI_DATA_LANES_1:
			/* lane 0 */
			lane = (0x1);
			break;
		case CSI_DATA_LANES_2:
			/* lane 0 + lane 1 */
			lane = (0x3);
			break;
		case CSI_DATA_LANES_3:
			/* lane 0 + lane 1 + lane 2 */
			lane = (0x7);
			break;
		case CSI_DATA_LANES_4:
			/* lane 0 + lane 1 + lane 2 + lane 3 */
			lane = (0xF);
			break;
		default:
			err("lanes is invalid(%d)", lanes);
			lane = (0xF);
			break;
		}
	}

	is_hw_set_field(base_reg, &csi_regs[CSIS_R_PHY_CMN_CTRL],
		&csi_fields[CSIS_F_ENABLE_DAT], lane);

	return 0;
}

int csi_hw_s_control(u32 __iomem *base_reg, u32 id, u32 value)
{
	switch (id) {
	case CSIS_CTRL_INTERLEAVE_MODE:
		/* interleave mode */
		is_hw_set_field(base_reg, &csi_regs[CSIS_R_CSIS_CMN_CTRL],
				&csi_fields[CSIS_F_INTERLEAVE_MODE], value);
		break;
	case CSIS_CTRL_LINE_RATIO:
		/* line irq ratio */
		is_hw_set_field(base_reg, &csi_regs[CSIS_R_LINE_INTR_CH0],
				&csi_fields[CSIS_F_LINE_INTR_CHX], value);
		break;
	case CSIS_CTRL_DMA_ABORT_REQ:
		/* dma abort req */
		is_hw_set_field(base_reg, &csi_vcdma_cmn_regs[CSIS_VCDMA_CMN_R_DMA_CMN_CTRL],
				&csi_vcdma_cmn_fields[CSIS_VCDMA_CMN_F_DMA_ABORT_REQ], value);
		break;
	case CSIS_CTRL_ENABLE_LINE_IRQ:
		if (!value) {
			is_hw_set_field(base_reg, &csi_regs[CSIS_R_CSIS_INT_MSK1],
					&csi_fields[CSIS_F_MSK_LINE_END], 0x0);
		} else {
			is_hw_set_field(base_reg, &csi_regs[CSIS_R_CSIS_INT_MSK1],
					&csi_fields[CSIS_F_MSK_LINE_END], 0x1);
			is_hw_set_field(base_reg, &csi_regs[CSIS_R_LINE_END_MSK],
					&csi_fields[CSIS_F_MSK_LINE_END_CH], value);
		}
		break;
	case CSIS_CTRL_PIXEL_ALIGN_MODE:
		is_hw_set_field(base_reg, &csi_regs[CSIS_R_DBG_OPTION_SUITE],
					&csi_fields[CSIS_F_DBG_PIXEL_ALIGN_EN], value);
		break;
	case CSIS_CTRL_LRTE:
		is_hw_set_field(base_reg, &csi_regs[CSIS_R_LRTE_CONFIG], &csi_fields[CSIS_F_EPD_EN], value);
		break;
	case CSIS_CTRL_DESCRAMBLE:
		is_hw_set_field(base_reg, &csi_regs[CSIS_R_CSIS_CMN_CTRL], &csi_fields[CSIS_F_DESCRAMBLE_EN], value);
		break;
	default:
		err("control id is invalid(%d)", id);
		break;
	}

	return 0;
}

int csi_hw_s_config(u32 __iomem *base_reg,
	u32 vc, struct is_vci_config *config, u32 width, u32 height, bool potf)
{
	int ret = 0;
	u32 val;
	u32 parallel = CSIS_PARALLEL_MODE_OFF;
	u32 pixel_mode = CSIS_PIXEL_MODE_DUAL;

	if (vc >= CSI_VIRTUAL_CH_MAX) {
		err("invalid vc(%d)", vc);
		ret = -EINVAL;
		goto p_err;
	}
	if (potf || CHECK_POTF_EN(config->extformat))
		parallel = CSIS_PARALLEL_MODE_64BIT;

	val = is_hw_get_reg(base_reg, &csi_regs[CSIS_R_ISP_CONFIG_CH0 + (vc * 3)]);
	val = is_hw_set_field_value(val, &csi_fields[CSIS_F_VIRTUAL_CHANNEL], config->map);
	val = is_hw_set_field_value(val, &csi_fields[CSIS_F_DATAFORMAT], config->hwformat);
	val = is_hw_set_field_value(val, &csi_fields[CSIS_F_DECOMP_EN], config->hwformat >> DECOMP_EN_BIT);
	val = is_hw_set_field_value(val, &csi_fields[CSIS_F_DECOMP_PREDICT],
		config->hwformat >> DECOMP_PREDICT_BIT);
	val = is_hw_set_field_value(val, &csi_fields[CSIS_F_PARALLEL_MODE], parallel);
	val = is_hw_set_field_value(val, &csi_fields[CSIS_F_PIXEL_MODE], pixel_mode);
	is_hw_set_reg(base_reg, &csi_regs[CSIS_R_ISP_CONFIG_CH0 + (vc * 3)], val);

	val = is_hw_get_reg(base_reg, &csi_regs[CSIS_R_ISP_RESOL_CH0 + (vc * 3)]);
	val = is_hw_set_field_value(val, &csi_fields[CSIS_F_VRESOL], height);
	val = is_hw_set_field_value(val, &csi_fields[CSIS_F_HRESOL], width);
	is_hw_set_reg(base_reg, &csi_regs[CSIS_R_ISP_RESOL_CH0 + (vc * 3)], val);

	if (config->hwformat & BIT(DECOMP_EN_BIT))
		is_hw_set_field(base_reg, &csi_regs[CSIS_R_ISP_SYNC_CH0 + (vc * 3)],
			&csi_fields[CSIS_F_HSYNC_LINTV], 7);

p_err:
	return ret;
}

static u32 csi_hw_g_img_stride_sbwc_off(u32 width, u32 bitwidth)
{
	return ALIGN(width * bitwidth / BITS_PER_BYTE, 16);
}

int csi_hw_s_config_dma(u32 __iomem *ctl_reg, u32 __iomem *vc_reg, u32 vc,
			struct is_vci_config *vci_config, bool pack, u32 sbwc_type)
{
	int ret = 0;
	u32 val;
	u32 dma_format;
	u32 bitwidth = 0;
	u32 width = vci_config->width;
	u32 pack12  = pack ? CSIS_REG_DMA_PACK : CSIS_REG_DMA_NORMAL;
	u32 storage_mode = pack ? CSIS_REG_DMA_CSIS_PACKET : CSIS_REG_DMA_LEGACY_OTF;
	u32 dma_dim = CSIS_REG_DMA_2D_DMA;

	if (vc >= DMA_VIRTUAL_CH_MAX) {
		err("invalid vc(%d)", vc);
		ret = -EINVAL;
		goto p_err;
	}

	switch (vci_config->hwformat) {
	case HW_FORMAT_RAW8:
		dma_format = CSIS_DMA_FMT_RESERVED;
		break;
	case HW_FORMAT_RAW10:
		dma_format = CSIS_DMA_FMT_U10BIT;
		if (pack)
			bitwidth = 10;
		else
			bitwidth = 16;
		break;
	case HW_FORMAT_RAW12:
		dma_format = CSIS_DMA_FMT_U12BIT;
		if (pack)
			bitwidth = 12;
		else
			bitwidth = 16;
		break;
	case HW_FORMAT_RAW14:
		dma_format = CSIS_DMA_FMT_U14BIT;
		break;
	case HW_FORMAT_USER:
	case HW_FORMAT_USER1:
	case HW_FORMAT_USER2:
	case HW_FORMAT_EMBEDDED_8BIT:
	case HW_FORMAT_YUV420_8BIT:
	case HW_FORMAT_YUV420_10BIT:
	case HW_FORMAT_YUV422_8BIT:
	case HW_FORMAT_YUV422_10BIT:
	case HW_FORMAT_RGB565:
	case HW_FORMAT_RGB666:
	case HW_FORMAT_RGB888:
	case HW_FORMAT_RAW6:
	case HW_FORMAT_RAW7:
		dma_format = CSIS_DMA_FMT_RESERVED;
		dma_dim = CSIS_REG_DMA_1D_DMA;
		storage_mode = CSIS_REG_DMA_CSIS_PACKET;
		break;
	default:
		warn("[VC%d] invalid data format (%02X)", vc, vci_config->hwformat);
		ret = -EINVAL;
		goto p_err;
	}

	val = is_hw_get_reg(vc_reg, &csi_vcdma_regs[CSIS_R_DMA_N_FMT]);
	val = is_hw_set_field_value(val, &csi_vcdma_fields[CSIS_F_DMA_N_DIM], dma_dim);
	val = is_hw_set_field_value(val, &csi_vcdma_fields[CSIS_F_DMA_N_STORAGE_MODE], storage_mode);
	val = is_hw_set_field_value(val, &csi_vcdma_fields[CSIS_F_DMA_N_DATAFORMAT], dma_format);
	val = is_hw_set_field_value(val, &csi_vcdma_fields[CSIS_F_DMA_N_PACK12], pack12);
	is_hw_set_reg(vc_reg, &csi_vcdma_regs[CSIS_R_DMA_N_FMT], val);

	vci_config->stride = csi_hw_g_img_stride_sbwc_off(width, bitwidth);

	is_hw_set_field(vc_reg, &csi_vcdma_regs[CSIS_R_DMA_N_RESOL],
		&csi_vcdma_fields[CSIS_F_DMA_N_HRESOL], width);

	if (vc == CSI_VIRTUAL_CH_0)
		is_hw_set_field(ctl_reg, &csi_vcdma_cmn_regs[CSIS_VCDMA_CMN_R_OTF_FORMAT],
			&csi_vcdma_cmn_fields[CSIS_VCDMA_CMN_F_OTF_FORMAT], dma_format);

p_err:
	return ret;
}

int csi_hw_s_irq_msk(u32 __iomem *base_reg, bool on, bool f_id_dec)
{
	u32 otf_msk;
	u32 otf_msk1;

	/* default setting */
	if (on) {
		/* base interrupt setting */
		if (f_id_dec) {
			/*
			 * If FRO mode is enable, start & end of CSIS link is not used.
			 * Instead of CSIS link interrupt, CSIS WDMA interrupt is used.
			 * So, only error interrupt is enable.
			 */
			otf_msk = CSIS_ERR_MASK0;
			otf_msk1 = CSIS_ERR_MASK1;
		} else {
			otf_msk = CSIS_IRQ_MASK0;
			otf_msk1 = CSIS_IRQ_MASK1;
		}
	} else {
		otf_msk = 0;
		otf_msk1 = 0;
	}

	is_hw_set_reg(base_reg, &csi_regs[CSIS_R_CSIS_INT_MSK0], otf_msk);
	is_hw_set_reg(base_reg, &csi_regs[CSIS_R_CSIS_INT_MSK1], otf_msk1);

	return 0;
}

static inline void csi_hw_g_err0_types(u32 __iomem *base_reg, u32 err_src0, ulong *err_id)
{
	int i = 0;
	u32 sot_hs_err = 0;
	u32 ovf_err = 0;
	u32 wrong_cfg_err = 0;
	u32 err_ecc_err = 0;
	u32 crc_err = 0;
	u32 err_id_err = 0;
	u32 mal_crc_err = 0;
	u32 inval_code_hs = 0;
	u32 sot_sync_hs = 0;
	u32 crc_err_cphy = 0;

	sot_hs_err    = is_hw_get_field_value(err_src0, &csi_fields[CSIS_F_ERR_SOT_HS]);
	ovf_err       = is_hw_get_field_value(err_src0, &csi_fields[CSIS_F_ERR_OVER]);
	wrong_cfg_err = is_hw_get_field_value(err_src0, &csi_fields[CSIS_F_ERR_WRONG_CFG]);
	err_ecc_err   = is_hw_get_field_value(err_src0, &csi_fields[CSIS_F_ERR_ECC]);
	crc_err       = is_hw_get_field_value(err_src0, &csi_fields[CSIS_F_ERR_CRC]);
	err_id_err    = is_hw_get_field_value(err_src0, &csi_fields[CSIS_F_ERR_ID]);

	inval_code_hs = is_hw_get_field_value(err_src0, &csi_fields[CSIS_F_RXINVALIDCODEHS]);
	sot_sync_hs   = is_hw_get_field_value(err_src0, &csi_fields[CSIS_F_ERRSOTSYNCHS]);
	mal_crc_err   = is_hw_get_field_value(err_src0, &csi_fields[CSIS_F_MAL_CRC]);
	crc_err_cphy  = is_hw_get_field_value(err_src0, &csi_fields[CSIS_F_ERR_CRC_PH]);

	for (i = 0; i < CSI_DATA_LANES_MAX; i++) {
		/* Per data lane[i] */
		err_id[i] |= (BIT(i) & sot_sync_hs)	? BIT(CSIS_ERR_SOT_SYNC_HS) : 0;
		err_id[i] |= (BIT(i) & sot_hs_err)	? BIT(CSIS_ERR_SOT_VC) : 0;
		err_id[i] |= (BIT(i) & inval_code_hs)	? BIT(CSIS_ERR_INVALID_CODE_HS) : 0;
	}

	/* All data lane */
	err_id[0] |= mal_crc_err	? BIT(CSIS_ERR_MAL_CRC) : 0;
	err_id[0] |= crc_err_cphy	? BIT(CSIS_ERR_CRC_CPHY) : 0;
	err_id[0] |= ovf_err		? BIT(CSIS_ERR_OVERFLOW_VC) : 0;
	err_id[0] |= wrong_cfg_err	? BIT(CSIS_ERR_WRONG_CFG) : 0;
	err_id[0] |= err_ecc_err	? BIT(CSIS_ERR_ECC) : 0;
	err_id[0] |= crc_err		? BIT(CSIS_ERR_CRC) : 0;
	err_id[0] |= err_id_err		? BIT(CSIS_ERR_ID) : 0;
}

static inline void csi_hw_g_err1_types(u32 __iomem *base_reg, u32 err_src1, ulong *err_id)
{
	int i = 0;
	u32 lost_fs, lost_fe;
	u32 vresol, hresol;

	lost_fs   = is_hw_get_reg(base_reg, &csi_regs[CSIS_R_ERR_LOST_FS]);
	lost_fe   = is_hw_get_reg(base_reg, &csi_regs[CSIS_R_ERR_LOST_FE]);
	vresol    = is_hw_get_reg(base_reg, &csi_regs[CSIS_R_ERR_VRESOL]);
	hresol    = is_hw_get_reg(base_reg, &csi_regs[CSIS_R_ERR_HRESOL]);

	/* clear */
	if (lost_fs)
		is_hw_set_reg(base_reg, &csi_regs[CSIS_R_ERR_LOST_FS], lost_fs);
	if (lost_fe)
		is_hw_set_reg(base_reg, &csi_regs[CSIS_R_ERR_LOST_FE], lost_fe);
	if (vresol)
		is_hw_set_reg(base_reg, &csi_regs[CSIS_R_ERR_VRESOL], vresol);
	if (hresol)
		is_hw_set_reg(base_reg, &csi_regs[CSIS_R_ERR_HRESOL], hresol);

	for (i = 0; i < CSI_VIRTUAL_CH_MAX; i++) {
		/* Per VC[i] */
		err_id[i] |= (BIT(i) & lost_fs) ? BIT(CSIS_ERR_LOST_FS_VC) : 0;
		err_id[i] |= (BIT(i) & lost_fe) ? BIT(CSIS_ERR_LOST_FE_VC) : 0;
		err_id[i] |= (BIT(i) & vresol) ? BIT(CSIS_ERR_VRESOL_MISMATCH) : 0;
		err_id[i] |= (BIT(i) & hresol) ? BIT(CSIS_ERR_HRESOL_MISMATCH) : 0;
	}
}

int csi_hw_g_irq_src(u32 __iomem *base_reg, struct csis_irq_src *src, bool clear)
{
	u32 otf_src0, otf_src1;
	u32 fs_val, fe_val, line_val;
	u32 err_src0, err_src1;

	otf_src0 = is_hw_get_reg(base_reg, &csi_regs[CSIS_R_CSIS_INT_SRC0]);
	otf_src1 = is_hw_get_reg(base_reg, &csi_regs[CSIS_R_CSIS_INT_SRC1]);

	fs_val   = is_hw_get_reg(base_reg, &csi_regs[CSIS_R_FS_INT_SRC]);
	fe_val   = is_hw_get_reg(base_reg, &csi_regs[CSIS_R_FE_INT_SRC]);
	line_val = is_hw_get_reg(base_reg, &csi_regs[CSIS_R_LINE_END]);

	if (clear) {
		if (otf_src0)
			is_hw_set_reg(base_reg, &csi_regs[CSIS_R_CSIS_INT_SRC0], otf_src0);
		if (otf_src1)
			is_hw_set_reg(base_reg, &csi_regs[CSIS_R_CSIS_INT_SRC1], otf_src1);
		if (fs_val)
			is_hw_set_reg(base_reg, &csi_regs[CSIS_R_FS_INT_SRC], fs_val);
		if (fe_val)
			is_hw_set_reg(base_reg, &csi_regs[CSIS_R_FE_INT_SRC], fe_val);
		if (line_val)
			is_hw_set_reg(base_reg, &csi_regs[CSIS_R_LINE_END], line_val);
	}

	src->otf_start = fs_val;
	src->otf_end = fe_val;
	src->line_end = line_val;

	err_src0 = (otf_src0 & CSIS_ERR_MASK0);
	if (err_src0)
		csi_hw_g_err0_types(base_reg, err_src0, src->err_id);

	err_src1 = (otf_src1 & CSIS_ERR_MASK1);
	if (err_src1)
		csi_hw_g_err1_types(base_reg, err_src1, src->err_id);

	src->err_flag = (err_src0 || err_src1) ? true : false;

	return 0;
}

void csi_hw_dma_reset(u32 __iomem *base_reg)
{
	/*
	 * Any other registers are not controlled by 2 instance as well as DMA off,
	 * because DMA cannot be shared between 1 more instance.
	 */
	is_hw_set_reg(base_reg, &csi_vcdma_regs[CSIS_R_DMA_N_CTRL], 0);
	is_hw_set_reg(base_reg, &csi_vcdma_regs[CSIS_R_DMA_N_FCNTSEQ], 0);
}

void csi_hw_s_frameptr(u32 __iomem *base_reg, u32 vc, u32 number, bool clear)
{
	u32 frame_ptr = number;
	u32 val = is_hw_get_reg(base_reg, &csi_vcdma_regs[CSIS_R_DMA_N_CTRL]);

	val = is_hw_set_field_value(val, &csi_vcdma_fields[CSIS_F_DMA_N_UPDT_PTR_EN], 1);
	val = is_hw_set_field_value(val, &csi_vcdma_fields[CSIS_F_DMA_N_UPDT_FRAMEPTR], frame_ptr);
	is_hw_set_reg(base_reg, &csi_vcdma_regs[CSIS_R_DMA_N_CTRL], val);
}

u32 csi_hw_g_frameptr(u32 __iomem *base_reg, u32 vc)
{
	u32 frame_ptr = 0;
	u32 val = is_hw_get_reg(base_reg, &csi_vcdma_regs[CSIS_R_DMA_N_ACT_CTRL]);

	frame_ptr = is_hw_get_field_value(val, &csi_vcdma_fields[CSIS_F_ACTIVE_DMA_N_FRAMEPTR]);

	return frame_ptr;
}

u32 csi_hw_g_cur_frameseq_stat(u32 __iomem *vc_reg)
{
	return is_hw_get_field(vc_reg, &csi_vcdma_regs[CSIS_R_DMA_N_FCNTSEQ_STAT],
			       &csi_vcdma_fields[CSIS_F_DMA_N_FRAMECNT_PRESENT]);
}

const char *csi_hw_g_dma_sbwc_name(u32 __iomem *ctl_reg)
{
	return NULL;
}

void csi_hw_s_dma_addr(u32 __iomem *vc_reg, u32 vc, u32 number, dma_addr_t addr)
{
	u32 val = is_hw_get_reg(vc_reg, &csi_vcdma_regs[CSIS_R_DMA_N_FCNTSEQ]);

	is_hw_set_reg(vc_reg, &csi_vcdma_regs[CSIS_R_DMA_N_ADDR1 + number], (u32)addr);

	val |= BIT(number);
	is_hw_set_reg(vc_reg, &csi_vcdma_regs[CSIS_R_DMA_N_FCNTSEQ], val);
}

void csi_hw_s_dma_addr_setb(u32 __iomem *vc_reg, dma_addr_t addr)
{
	/* Not supported */
}

u32 csi_hw_g_img_stride_sbwc_on(u32 width, u32 bpp, u32 sbwc_type)
{
	/* Not supported */
	return 0;
}

void csi_hw_s_dma_header_addr(u32 __iomem *ctl_reg, u32 buf_i, dma_addr_t dva)
{
	/* Not supported */
}

void csi_hw_s_dma_header_addr_setb(u32 __iomem *ctl_reg, dma_addr_t dva)
{
	/* Not supported */
}

void csi_hw_s_dma_dbg_cnt(u32 __iomem *vc_reg, struct csis_dma_irq_src *src, u32 vc)
{
	/* Not supported */
}

void csi_hw_s_output_dma(u32 __iomem *vc_reg, u32 vc, bool enable, bool force)
{
	is_hw_set_field(vc_reg, &csi_vcdma_regs[CSIS_R_DMA_N_CTRL],
		&csi_vcdma_fields[CSIS_F_DMA_N_ENABLE], enable);
}

bool csi_hw_g_output_dma_enable(u32 __iomem *vc_reg)
{
	/* if DMA_DISABLE field value is 1, this means dma output is disabled */
	if (is_hw_get_field(vc_reg, &csi_vcdma_regs[CSIS_R_DMA_N_CTRL],
			&csi_vcdma_fields[CSIS_F_DMA_N_ENABLE]))
		return true;
	else
		return false;
}

bool csi_hw_g_output_cur_dma_enable(u32 __iomem *vc_reg)
{
	u32 val = is_hw_get_reg(vc_reg, &csi_vcdma_regs[CSIS_R_DMA_N_ACT_CTRL]);
	/* if DMA_ENABLE field value is 1, this means dma output is enabled */
	bool dma_enable = is_hw_get_field_value(val, &csi_vcdma_fields[CSIS_F_ACTIVE_DMA_N_ENABLE]);

	return dma_enable;
}

void csi_hw_dma_common_reset(u32 __iomem *base_reg, bool on)
{
	u32 val;
	u32 retry = 10;

	if (!on) {
		/* SW Reset */
		is_hw_set_field(base_reg,
			&csi_dma_regs[CSIS_DMA_R_COMMON_DMA_CTRL],
			&csi_dma_fields[CSIS_DMA_F_SW_RESET], 1);

		while (--retry) {
			if (is_hw_get_field(base_reg,
			    &csi_dma_regs[CSIS_DMA_R_COMMON_DMA_CTRL],
			    &csi_dma_fields[CSIS_DMA_F_SW_RESET]) != 1)
				break;

			udelay(10);
		}

		if (!retry)
			err("[CSI DMA TOP] reset is fail(%d)", retry);
	}

	/*
	 * Common DMA Control register/
	 * CSIS_DMA_F_IP_PROCESSING : 1 = Q-channel clock enable
	 * CSIS_DMA_F_IP_PROCESSING : 0 = Q-channel clock disable
	 * The ip_processing should be 0 for safe power-off.
	 */
	val = is_hw_get_reg(base_reg, &csi_dma_regs[CSIS_DMA_R_COMMON_DMA_CTRL]);
	val = is_hw_set_field_value(val, &csi_dma_fields[CSIS_DMA_F_Q_CHANNEL_EN], on);
	val = is_hw_set_field_value(val, &csi_dma_fields[CSIS_DMA_F_IP_PROCESSING], on);
	is_hw_set_reg(base_reg, &csi_dma_regs[CSIS_DMA_R_COMMON_DMA_CTRL], val);

	info("[CSI DMA TOP] %s: %d\n", __func__, on);
}

int csi_hw_s_dma_common_pattern_enable(u32 __iomem *base_reg,
	u32 width, u32 height, u32 fps, u32 clk)
{
	u32 val;
	int clk_mhz;
	int vvalid;
	int vblank;
	int vblank_size;
	u32 hblank = 70;	/* This value should be guided according to 3AA HW constrain. */
	u32 v_to_hblank = 0x80;	/* This value should be guided according to 3AA HW constrain. */
	u32 h_to_vblank = 0x40;	/* This value should be guided according to 3AA HW constrain. */

	if (!width || (width % 8 != 0)) {
		err("A width(%d) is not aligned to 8", width);
		return -EINVAL;
	}

	clk_mhz = clk / 1000000;

	/*
	 * V-valid Calculation:
	 * The unit of v-valid is usec.
	 * 2 means 2ppc.
	 */
	vvalid = (width * height) / (clk_mhz * 2);

	/*
	 * V-blank Calculation:
	 * The unit of v-blank is usec.
	 * v-blank operates with 1ppc.
	 */
	vblank = ((1000000 / fps) - vvalid);
	if (vblank < 0) {
		vblank = 1000; /* 1000 us */
		info("FPS is too high. So, FPS is adjusted forcely. vvalid(%d us), vblank(%d us)\n",
			vvalid, vblank);
	}
	vblank_size = vblank * clk_mhz;

	val = is_hw_get_reg(base_reg, &csi_dma_regs[CSIS_DMA_R_TEST_PATTERN_CTRL]);
	val = is_hw_set_field_value(val, &csi_dma_fields[CSIS_DMA_F_VTOHBLANK], v_to_hblank);
	val = is_hw_set_field_value(val, &csi_dma_fields[CSIS_DMA_F_HBLANK], hblank);
	val = is_hw_set_field_value(val, &csi_dma_fields[CSIS_DMA_F_HTOVBLANK], h_to_vblank);
	is_hw_set_reg(base_reg, &csi_dma_regs[CSIS_DMA_R_TEST_PATTERN_CTRL], val);

	val = is_hw_get_reg(base_reg, &csi_dma_regs[CSIS_DMA_R_TEST_PATTERN_SIZE]);
	val = is_hw_set_field_value(val, &csi_dma_fields[CSIS_DMA_F_TP_VSIZE], height);
	val = is_hw_set_field_value(val, &csi_dma_fields[CSIS_DMA_F_TP_HSIZE], width);
	is_hw_set_reg(base_reg, &csi_dma_regs[CSIS_DMA_R_TEST_PATTERN_SIZE], val);

	val = is_hw_get_reg(base_reg, &csi_dma_regs[CSIS_DMA_R_TEST_PATTERN_ON]);
	val = is_hw_set_field_value(val, &csi_dma_fields[CSIS_DMA_F_PPC_MODE], CSIS_PIXEL_MODE_DUAL);
	val = is_hw_set_field_value(val, &csi_dma_fields[CSIS_DMA_F_VBLANK], vblank_size);
	is_hw_set_reg(base_reg, &csi_dma_regs[CSIS_DMA_R_TEST_PATTERN_ON], val);

	is_hw_set_field(base_reg, &csi_dma_regs[CSIS_DMA_R_TEST_PATTERN_ON],
			&csi_dma_fields[CSIS_DMA_F_TESTPATTERN], 1);

	info("Enable Pattern Generator: size(%d x %d), fps(%d), clk(%d Hz), vvalid(%d us), vblank(%d us)\n",
		width, height, fps, clk, vvalid, vblank);

	return 0;
}

void csi_hw_s_dma_common_pattern_disable(u32 __iomem *base_reg)
{
	is_hw_set_field(base_reg, &csi_dma_regs[CSIS_DMA_R_TEST_PATTERN_ON],
		&csi_dma_fields[CSIS_DMA_F_TESTPATTERN], 0);
}

int csi_hw_s_dma_common_votf_cfg(u32 __iomem *base_reg, u32 width, u32 dma_ch, u32 vc, bool on)
{
	return 0;
}

int csi_hw_s_dma_common_frame_id_decoder(u32 __iomem *base_reg, u32 dma_ch,
		u32 enable)
{
	return 0;
}

int csi_hw_g_dma_common_frame_id(u32 __iomem *base_reg, u32 batch_num, u32 *frame_id)
{
	return 0;
}

void csi_hw_s_dma_common_sbwc_ch(u32 __iomem *top_reg, u32 dma_ch)
{

}

int csi_hw_clear_fro_count(u32 __iomem *dma_top_reg, u32 __iomem *vc_reg)
{
	u32 seq, seq_stat;

	seq = is_hw_get_reg(vc_reg, &csi_vcdma_regs[CSIS_R_DMA_N_FCNTSEQ]);
	seq_stat = is_hw_get_reg(vc_reg, &csi_vcdma_regs[CSIS_R_DMA_N_FCNTSEQ_STAT]);

	dbg_common(is_get_debug_param(IS_DEBUG_PARAM_CSI),
		"[CSI]", " FCNTSEQ_STAT(%x, %x)\n", seq, seq_stat);

	return 0;
}

int csi_hw_s_fro_count(u32 __iomem *vc_cmn_reg, u32 batch_num, u32 vc)
{
	return 0;
}

int csi_hw_enable(u32 __iomem *base_reg, u32 use_cphy)
{
	/* update shadow */
	is_hw_set_field(base_reg, &csi_regs[CSIS_R_CSIS_UPD_SDW],
			&csi_fields[CSIS_F_UPDATE_SHADOW], 0x3F);

	/* PHY selection */
	if (use_cphy) {
		is_hw_set_field(base_reg, &csi_regs[CSIS_R_CSIS_CMN_CTRL],
				&csi_fields[CSIS_F_PHY_SEL], 1);
	} else {
		is_hw_set_field(base_reg, &csi_regs[CSIS_R_CSIS_CMN_CTRL],
				&csi_fields[CSIS_F_PHY_SEL], 0);
	}

	/* PHY on */
	is_hw_set_field(base_reg, &csi_regs[CSIS_R_PHY_CMN_CTRL],
			&csi_fields[CSIS_F_ENABLE_CLK], 1);

	/* Q-channel disable */
#ifdef ENABLE_HWACG_CONTROL
	is_hw_set_field(base_reg, &csi_regs[CSIS_R_CSIS_CMN_CTRL],
			&csi_fields[CSIS_F_QCHANNEL_EN], 0);
#endif
	/* csi enable */
	is_hw_set_field(base_reg, &csi_regs[CSIS_R_CSIS_CMN_CTRL],
			&csi_fields[CSIS_F_CSI_EN], 1);

	return 0;
}

int csi_hw_disable(u32 __iomem *base_reg)
{
	/* PHY off */
	is_hw_set_field(base_reg, &csi_regs[CSIS_R_PHY_CMN_CTRL],
			&csi_fields[CSIS_F_ENABLE_CLK], 0);
	is_hw_set_field(base_reg, &csi_regs[CSIS_R_PHY_CMN_CTRL],
			&csi_fields[CSIS_F_ENABLE_DAT], 0);

	/* csi disable */
	is_hw_set_field(base_reg, &csi_regs[CSIS_R_CSIS_CMN_CTRL],
			&csi_fields[CSIS_F_CSI_EN], 0);

	/* Q-channel enable */
#ifdef ENABLE_HWACG_CONTROL
	is_hw_set_field(base_reg, &csi_regs[CSIS_R_CSIS_CMN_CTRL],
			&csi_fields[CSIS_F_QCHANNEL_EN], 1);
#endif

	return 0;
}

void csi_hw_dma_cmn_dump_dbg_state(u32 __iomem *regs)
{
	/* Do nothing */
}

int csi_hw_dump(u32 __iomem *base_reg, u32 type)
{
	is_hw_dump_regs(base_reg, "CSIS_LINK_v5.4.3", csi_regs, CSIS_REG_CNT, type);

	return 0;
}

int csi_hw_vcdma_dump(u32 __iomem *base_reg, u32 type)
{
	is_hw_dump_regs(base_reg, "CSIS_WDMA_VC", csi_vcdma_regs, CSIS_VCDMA_REG_CNT, type);

	return 0;
}

int csi_hw_vcdma_cmn_dump(u32 __iomem *base_reg, u32 type)
{
	is_hw_dump_regs(base_reg, "CSIS_WDMA_VC_CMN", csi_vcdma_cmn_regs, CSIS_VCDMA_CMN_REG_CNT,
			type);

	return 0;
}

int csi_hw_phy_dump(u32 __iomem *base_reg, u32 instance, u32 type)
{
	char name[20];

	if (IS_ENABLED(CONFIG_CAMERA_CIS_ZEBU_OBJ))
		return 0;

	snprintf(name, sizeof(name), "MIPI_PHY_S%d", instance);

	is_hw_dump_regs(base_reg, name, phy_regs[instance], PHY_REG_CNT, type);

	return 0;
}

int csi_hw_common_dma_dump(u32 __iomem *base_reg, u32 type)
{
	is_hw_dump_regs(base_reg, "CSIS_WDMA_CMN", csi_dma_regs, CSIS_DMA_REG_CNT, type);

	return 0;
}

int csi_hw_s_dma_irq_msk(u32 __iomem *base_reg, bool on)
{
	u32 dma_msk;

	/* default setting */
	if (on) {
		/* base interrupt setting */
		dma_msk = CSIS_DMA_IRQ_MASK;
	} else {
		dma_msk = 0;
	}

	is_hw_set_reg(base_reg, &csi_vcdma_cmn_regs[CSIS_VCDMA_CMN_R_DMA_INT_MASK], dma_msk);

	return 0;
}

int csi_hw_g_dma_irq_src_vc(u32 __iomem *base_reg, struct csis_dma_irq_src *src, u32 idx_wdma,
			    u32 vc_phys, bool clear)
{
	u32 dma_src, vc;

	dma_src = is_hw_get_reg(base_reg, &csi_vcdma_cmn_regs[CSIS_VCDMA_CMN_R_DMA_INT_SRC]);

	if (clear)
		is_hw_set_reg(base_reg, &csi_vcdma_cmn_regs[CSIS_VCDMA_CMN_R_DMA_INT_SRC], dma_src);

	src->dma_start = (dma_src >> CSIS_INT_DMA_FRAME_START) & GENMASK(DMA_VIRTUAL_CH_MAX - 1, 0);
	src->dma_end = (dma_src >> CSIS_INT_DMA_FRAME_END) & GENMASK(DMA_VIRTUAL_CH_MAX - 1, 0);
	src->dma_abort = (dma_src >> CSIS_INT_DMA_ABORT_DONE) & BIT(0);

	src->err_flag = false;

	/* each VC[i] */
	for (vc = CSI_VIRTUAL_CH_0; vc < DMA_VIRTUAL_CH_MAX; vc++) {
		src->err_id[idx_wdma][vc] |= (BIT(vc) & (dma_src >> CSIS_INT_DMA_OVERLAP)) ?
			BIT(CSIS_ERR_DMA_OTF_OVERLAP_VC) : 0;

		if (src->err_id[idx_wdma][vc])
			src->err_flag = true;
	}

	/* Not each VC[i] */
	src->err_id[idx_wdma][DMA_VIRTUAL_CH_0] |=
		(dma_src & BIT(CSIS_INT_DMA_ERROR)) ? BIT(CSIS_ERR_DMA_DMAFIFO_FULL) : 0;
	src->err_id[idx_wdma][DMA_VIRTUAL_CH_0] |=
		(dma_src & BIT(CSIS_INT_DMA_ABORT_DONE)) ? BIT(CSIS_ERR_DMA_ABORT_DONE) : 0;

	if (src->err_id[idx_wdma][DMA_VIRTUAL_CH_0])
		src->err_flag = true;

	return 0;
}

int csi_hw_s_config_dma_cmn(u32 __iomem *base_reg, u32 vc, bool potf)
{
	int ret = 0;
	u32 dma_input_path = potf ? CSIS_REG_DMA_INPUT_PRL : CSIS_REG_DMA_INPUT_OTF;

	if (vc > CSI_VIRTUAL_CH_3) {
		err("invalid vc(%d)", vc);
		ret = -EINVAL;
		goto p_err;
	}

	if (vc == CSI_VIRTUAL_CH_0)
		is_hw_set_field(base_reg, &csi_vcdma_cmn_regs[CSIS_VCDMA_CMN_R_DMA_DATA_CTRL],
			&csi_vcdma_cmn_fields[CSIS_VCDMA_CMN_F_DMA_INPUT_PATH_CH0], dma_input_path);

p_err:
	return ret;
}

const struct mcb_hw_ops *mcb_hw_get_ops(unsigned int id)
{
	return NULL;
}

bool csi_hw_check_bns_bypass(struct is_sensor_cfg *sensor_cfg)
{
	/* Not supported */
	return true;
}

void csi_hw_s_bns_cfg(u32 __iomem *reg, struct is_sensor_cfg *sensor_cfg, u32 *width, u32 *height)
{
	/* Not supported */
}

void csi_hw_s_bns_ch(u32 __iomem *reg, u32 ch)
{
	/* Not supported */
}

int csi_hw_g_bns_ch(u32 __iomem *reg)
{
	/* Not supported */
	return 1;
}

void csi_hw_reset_bns(u32 __iomem *reg)
{
	/* Not supported */
}

int csi_hw_bns_dump(u32 __iomem *reg, u32 type)
{
	/* Not supported */
	return 0;
}

void csi_hw_s_dma_input_mux(void __iomem *mux_regs, struct csis_dma_mux_info *dmi)
{
	/* Not Supported */
	/* WDMA MUX same with OTF MUX, Don't need set again */
}

void csi_hw_s_init_input_mux(void __iomem *mux_regs, u32 index)
{
	/* Not Supported */
	/* WDMA MUX same with OTF MUX, Don't need set again */
}

void csi_hw_s_otf_preview_only(u32 __iomem *reg, u32 otf_ch, u32 en)
{
	/* Not supported */
}

int csi_hw_fro_dump(u32 __iomem *reg, u32 type)
{
	/* Not supported */
	return 0;
}

struct csi_hw_ops *csi_hw_get_ops(void)
{
	return NULL;
}

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
static struct pablo_kunit_hw_csi_func pablo_kunit_hw_csi = {
	.csi_hw_clear_fro_count = csi_hw_clear_fro_count,
	.csi_hw_g_irq_src = csi_hw_g_irq_src,
	.csi_hw_g_frameptr = csi_hw_g_frameptr,
	.csi_hw_g_output_cur_dma_enable = csi_hw_g_output_cur_dma_enable,
	.csi_hw_s_dma_common_pattern_enable = csi_hw_s_dma_common_pattern_enable,
	.csi_hw_s_dma_common_pattern_disable = csi_hw_s_dma_common_pattern_disable,
	.csi_hw_s_dma_input_mux = csi_hw_s_dma_input_mux,
	.csi_hw_s_init_input_mux = csi_hw_s_init_input_mux,
	.csi_hw_s_config_dma = csi_hw_s_config_dma,
};

struct pablo_kunit_hw_csi_func *pablo_kunit_get_hw_csi_test(void)
{
	return &pablo_kunit_hw_csi;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_hw_csi_test);
#endif

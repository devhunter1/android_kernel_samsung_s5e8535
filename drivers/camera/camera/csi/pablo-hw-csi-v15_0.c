// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo IS driver
 *
 * Exynos Pablo IS CSI HW control functions
 *
 * Copyright (c) 2026 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "is-config.h"
#include "is-type.h"

#include "pablo-hw-phy.h"
#include "is-hw-common-dma.h"

#include "pablo-hw-csi-v15_0.h"
#include "is-hw-api-csi.h"

/* CSIRX APIs */
u32 csi_hw_get_version(u32 __iomem *reg)
{
	return is_hw_get_reg(reg, &csirx_regs[CSIS_RX_R_VERSION]);
}

u32 csi_hw_s_fcount(u32 __iomem *reg, u32 vc, u32 count)
{
	is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_FRM_CNT_VC0 + vc], count);

	return is_hw_get_reg(reg, &csirx_regs[CSIS_RX_R_FRM_CNT_VC0 + vc]);
}

u32 csi_hw_g_fcount(u32 __iomem *reg, u32 vc)
{
	return is_hw_get_reg(reg, &csirx_regs[CSIS_RX_R_FRM_CNT_VC0 + vc]);
}

int csi_hw_reset(u32 __iomem *reg)
{
	u32 retry = 100;

	is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_CMN_CFG], &csirx_fields[CSIS_RX_F_SW_RST], 1);

	while (--retry) {
		if (is_hw_get_field(reg, &csirx_regs[CSIS_RX_R_CMN_CFG],
				    &csirx_fields[CSIS_RX_F_SW_RST]) != 1)
			break;

		udelay(1);
	}

	/* Q-channel enable */
#ifdef ENABLE_HWACG_CONTROL
	is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_CMN_CFG], &csirx_fields[CSIS_RX_F_QCH_EN], 1);
#endif

	if (!retry) {
		err("reset is fail(%d)", retry);
		return -EINVAL;
	}

	return 0;
}

int csi_hw_s_lane(u32 __iomem *reg, u32 lanes, u32 use_cphy)
{
	u32 lane;

	/* lane number */
	is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_CMN_CFG], &csirx_fields[CSIS_RX_F_LANE_NUM],
			lanes);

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

	is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_PHY_CMN_CTRL],
			&csirx_fields[CSIS_RX_F_ENABLE_DATA], lane);

	return 0;
}

int csi_hw_s_control(u32 __iomem *reg, u32 id, u32 value)
{
	switch (id) {
	case CSIS_CTRL_INTERLEAVE_MODE:
		/* interleave mode */
		is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_CMN_CFG],
				&csirx_fields[CSIS_RX_F_INTERLEAVE_MODE], value);
		break;
	case CSIS_CTRL_LINE_RATIO:
		/* line irq ratio */
		is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_LINE_INTR_VC0], value);
		break;
	case CSIS_CTRL_DMA_ABORT_REQ:
		/* dma abort req */
		is_hw_set_field(reg, &csi_dmax_regs[CSIS_DMAX_R_CMN_CTRL],
				&csi_dmax_fields[CSI_DMAX_F_DMA_ABORT_REQ], value);
		break;
	case CSIS_CTRL_ENABLE_LINE_IRQ:
		if (!value) {
			is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_INT_MSK1],
					&csirx_fields[CSIS_RX_F_MSK_LINE_END], 0x0);
		} else {
			is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_INT_MSK1],
					&csirx_fields[CSIS_RX_F_MSK_LINE_END], 0x1);
			is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_LE_INT_MSK], value);
		}
		break;
	case CSIS_CTRL_PIXEL_ALIGN_MODE:
		is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_DBG_OPT],
				&csirx_fields[CSIS_RX_F_DBG_PIXEL_ALIGN_EN], value);
		break;
	case CSIS_CTRL_LRTE:
		is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_LRTE_CFG],
				&csirx_fields[CSIS_RX_F_EPD_EN], value);
		break;
	case CSIS_CTRL_DESCRAMBLE:
		is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_CMN_CFG],
				&csirx_fields[CSIS_RX_F_DESCRAMBLE_EN], value);
		break;
	default:
		err("control id is invalid(%d)", id);
		break;
	}

	return 0;
}

int csi_hw_s_config(u32 __iomem *reg, u32 vc, struct is_vci_config *config, u32 width, u32 height,
		    bool potf)
{
	u32 val;
	u32 parallel = CSIS_PARALLEL_MODE_OFF;
	u32 pixel_mode = CSIS_PIXEL_MODE_OCTA;
	u32 vc_id_offset = vc * CSIRX_CH_IDX_OFFSET;

	if (vc >= CSI_VIRTUAL_CH_MAX) {
		err("invalid vc(%d)", vc);
		return -EINVAL;
	}

	/* The HW guided configuration for POTF */
	if (potf || CHECK_POTF_EN(config->extformat))
		parallel = CSIS_PARALLEL_MODE_128BIT;

	val = is_hw_get_reg(reg, &csirx_regs[CSIS_RX_R_ISP_CFG_VC0 + vc_id_offset]);
	val = is_hw_set_field_value(val, &csirx_fields[CSIS_RX_F_VCI], config->map);
	val = is_hw_set_field_value(val, &csirx_fields[CSIS_RX_F_DATA_FORMAT], config->hwformat);
	val = is_hw_set_field_value(val, &csirx_fields[CSIS_RX_F_DECOMP_EN],
				    config->hwformat >> DECOMP_EN_BIT);
	val = is_hw_set_field_value(val, &csirx_fields[CSIS_RX_F_DECOMP_PREDICT],
				    config->hwformat >> DECOMP_PREDICT_BIT);
	val = is_hw_set_field_value(val, &csirx_fields[CSIS_RX_F_PARALLEL_MODE], parallel);
	val = is_hw_set_field_value(val, &csirx_fields[CSIS_RX_F_PIXEL_MODE], pixel_mode);
	is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_ISP_CFG_VC0 + vc_id_offset], val);

	val = is_hw_get_reg(reg, &csirx_regs[CSIS_RX_R_ISP_RESOL_VC0 + vc_id_offset]);
	val = is_hw_set_field_value(val, &csirx_fields[CSIS_RX_F_VRESOL], height);
	val = is_hw_set_field_value(val, &csirx_fields[CSIS_RX_F_HRESOL], width);
	is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_ISP_RESOL_VC0 + vc_id_offset], val);

	if (config->hwformat & (1 << DECOMP_EN_BIT))
		is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_ISP_SYNC_VC0 + vc_id_offset],
				&csirx_fields[CSIS_RX_F_HSYNC_LINTV], 7);

	return 0;
}

int csi_hw_s_irq_msk(u32 __iomem *reg, bool on, bool f_id_dec)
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

	is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_INT_MSK0], otf_msk);
	is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_INT_MSK1], otf_msk1);

	return 0;
}

static inline void csi_hw_g_err0_types(u32 __iomem *reg, u32 err_src0, ulong *err_id)
{
	int i;
	u32 sot_hs_err;
	u32 ovf_err;
	u32 wrong_cfg_err;
	u32 err_ecc_err;
	u32 crc_err;
	u32 err_id_err;
	u32 mal_crc_err;
	u32 inval_code_hs;
	u32 sot_sync_hs;
	u32 crc_err_cphy;
	u32 err_skew, err_deskew_over;

	/* Link error info */
	sot_sync_hs = is_hw_get_field_value(err_src0, &csirx_fields[CSIS_RX_F_INT_ERR_SOT_SYNC_HS]);
	sot_hs_err = is_hw_get_field_value(err_src0, &csirx_fields[CSIS_RX_F_INT_ERR_SOT_HS]);
	inval_code_hs =
		is_hw_get_field_value(err_src0, &csirx_fields[CSIS_RX_F_INT_RX_INVALID_CODE_HS]);
	err_deskew_over =
		is_hw_get_field_value(err_src0, &csirx_fields[CSIS_RX_F_INT_ERR_DESKEW_OVER]);
	err_skew = is_hw_get_field_value(err_src0, &csirx_fields[CSIS_RX_F_INT_ERR_SKEW]);
	mal_crc_err = is_hw_get_field_value(err_src0, &csirx_fields[CSIS_RX_F_INT_MAL_CRC]);
	crc_err_cphy = is_hw_get_field_value(err_src0, &csirx_fields[CSIS_RX_F_INT_ERR_CRC_PH]);
	ovf_err = is_hw_get_field_value(err_src0, &csirx_fields[CSIS_RX_F_INT_ERR_OVER]);
	wrong_cfg_err = is_hw_get_field_value(err_src0, &csirx_fields[CSIS_RX_F_INT_ERR_WRONG_CFG]);
	err_ecc_err = is_hw_get_field_value(err_src0, &csirx_fields[CSIS_RX_F_INT_ERR_ECC]);
	crc_err = is_hw_get_field_value(err_src0, &csirx_fields[CSIS_RX_F_INT_ERR_CRC]);
	err_id_err = is_hw_get_field_value(err_src0, &csirx_fields[CSIS_RX_F_INT_ERR_ID]);

	for (i = 0; i < CSI_DATA_LANES_MAX; i++) {
		/* Per data lane[i] */
		err_id[i] |= (BIT(i) & sot_sync_hs) ? BIT(CSIS_ERR_SOT_SYNC_HS) : 0;
		err_id[i] |= (BIT(i) & sot_hs_err) ? BIT(CSIS_ERR_SOT_VC) : 0;
		err_id[i] |= (BIT(i) & inval_code_hs) ? BIT(CSIS_ERR_INVALID_CODE_HS) : 0;
	}

	/* All data lane */
	err_id[0] |= err_deskew_over ? BIT(CSIS_ERR_DESKEW_OVER) : 0;
	err_id[0] |= err_skew ? BIT(CSIS_ERR_SKEW) : 0;
	err_id[0] |= mal_crc_err ? BIT(CSIS_ERR_MAL_CRC) : 0;
	err_id[0] |= crc_err_cphy ? BIT(CSIS_ERR_CRC_CPHY) : 0;
	err_id[0] |= ovf_err ? BIT(CSIS_ERR_OVERFLOW_VC) : 0;
	err_id[0] |= wrong_cfg_err ? BIT(CSIS_ERR_WRONG_CFG) : 0;
	err_id[0] |= err_ecc_err ? BIT(CSIS_ERR_ECC) : 0;
	err_id[0] |= crc_err ? BIT(CSIS_ERR_CRC) : 0;
	err_id[0] |= err_id_err ? BIT(CSIS_ERR_ID) : 0;
}

static inline void csi_hw_g_err1_types(u32 __iomem *reg, u32 err_src1, ulong *err_id)
{
	int i;
	u32 lost_fs, lost_fe;
	u32 vresol, hresol;

	lost_fs = is_hw_get_reg(reg, &csirx_regs[CSIS_RX_R_LOSTFS_INT_SRC]);
	lost_fe = is_hw_get_reg(reg, &csirx_regs[CSIS_RX_R_LOSTFE_INT_SRC]);
	vresol = is_hw_get_reg(reg, &csirx_regs[CSIS_RX_R_VMIS_INT_SRC]);
	hresol = is_hw_get_reg(reg, &csirx_regs[CSIS_RX_R_HMIS_INT_SRC]);

	/* clear */
	is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_LOSTFS_INT_SRC], lost_fs);
	is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_LOSTFE_INT_SRC], lost_fe);
	is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_VMIS_INT_SRC], vresol);
	is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_HMIS_INT_SRC], hresol);

	for (i = 0; i < CSI_VIRTUAL_CH_MAX; i++) {
		/* Per VC[i] */
		err_id[i] |= (BIT(i) & lost_fs) ? BIT(CSIS_ERR_LOST_FS_VC) : 0;
		err_id[i] |= (BIT(i) & lost_fe) ? BIT(CSIS_ERR_LOST_FE_VC) : 0;
		err_id[i] |= (BIT(i) & vresol) ? BIT(CSIS_ERR_VRESOL_MISMATCH) : 0;
		err_id[i] |= (BIT(i) & hresol) ? BIT(CSIS_ERR_HRESOL_MISMATCH) : 0;
	}
}

int csi_hw_g_irq_src(u32 __iomem *reg, struct csis_irq_src *src, bool clear)
{
	u32 otf_src0, otf_src1;
	u32 fs_val, fe_val, line_val;
	u32 err_src0, err_src1;

	otf_src0 = is_hw_get_reg(reg, &csirx_regs[CSIS_RX_R_INT_SRC0]);
	otf_src1 = is_hw_get_reg(reg, &csirx_regs[CSIS_RX_R_INT_SRC1]);

	fs_val = is_hw_get_reg(reg, &csirx_regs[CSIS_RX_R_FS_INT_SRC]);
	fe_val = is_hw_get_reg(reg, &csirx_regs[CSIS_RX_R_FE_INT_SRC]);
	line_val = is_hw_get_reg(reg, &csirx_regs[CSIS_RX_R_LE_INT_SRC]);

	if (clear) {
		if (otf_src0)
			is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_INT_SRC0], otf_src0);
		if (otf_src1)
			is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_INT_SRC1], otf_src1);
		if (fs_val)
			is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_FS_INT_SRC], fs_val);
		if (fe_val)
			is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_FE_INT_SRC], fe_val);
		if (line_val)
			is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_LE_INT_SRC], line_val);
	}

	err_src0 = (otf_src0 & CSIS_ERR_MASK0);
	if (err_src0)
		csi_hw_g_err0_types(reg, err_src0, src->err_id);

	err_src1 = (otf_src1 & CSIS_ERR_MASK1);
	if (err_src1)
		csi_hw_g_err1_types(reg, err_src1, src->err_id);

	src->otf_start = fs_val;
	src->otf_end = fe_val;
	src->line_end = line_val;
	src->err_flag = (err_src0 || err_src1) ? true : false;

	return 0;
}

int csi_hw_enable(u32 __iomem *reg, u32 use_cphy)
{
	/* For shadow update */
	is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_REG_UPDT_CFG],
			&csirx_fields[CSIS_RX_F_REG_UPDT_LENGTH_THD], 6);
	is_hw_set_reg(reg, &csirx_regs[CSIS_RX_R_UPD_SDWREG], 0xFFFFFFFF);

	/* PHY selection */
	is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_CMN_CFG], &csirx_fields[CSIS_RX_F_PHY_SEL],
			use_cphy ? 1 : 0);

	/* PHY on */
	is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_PHY_CMN_CTRL],
			&csirx_fields[CSIS_RX_F_ENABLE_CLK], 1);

	/* Q-channel disable */
#ifdef ENABLE_HWACG_CONTROL
	is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_CMN_CFG], &csirx_fields[CSIS_RX_F_QCH_EN], 0);
#endif

	/* HW Trigger for NFI */
	is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_CMN_CFG],
			&csirx_fields[CSIS_RX_F_UPDATE_SHADOW_SEL], 1);

	/* csi enable */
	is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_CMN_CFG], &csirx_fields[CSIS_RX_F_CSI_EN], 1);

	return 0;
}

int csi_hw_disable(u32 __iomem *reg)
{
	/* PHY off */
	is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_PHY_CMN_CTRL],
			&csirx_fields[CSIS_RX_F_ENABLE_CLK], 0);
	is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_PHY_CMN_CTRL],
			&csirx_fields[CSIS_RX_F_ENABLE_DATA], 0);

	/* csi disable */
	is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_CMN_CFG], &csirx_fields[CSIS_RX_F_CSI_EN], 0);

	/* Q-channel enable */
#ifdef ENABLE_HWACG_CONTROL
	is_hw_set_field(reg, &csirx_regs[CSIS_RX_R_CMN_CFG], &csirx_fields[CSIS_RX_F_QCH_EN], 1);
#endif

	return 0;
}

int csi_hw_dump(u32 __iomem *reg, u32 type)
{
	is_hw_dump_regs(reg, "CSIS_RX_v15.0", csirx_regs, CSIS_RX_REG_CNT, type);

	return 0;
}

int csi_hw_phy_dump(u32 __iomem *reg, u32 instance, u32 type)
{
	char name[20];

	if (IS_ENABLED(CONFIG_CAMERA_CIS_ZEBU_OBJ))
		return 0;

	snprintf(name, sizeof(name), "MIPI_PHY_S%d", instance);

	is_hw_dump_regs(reg, name, phy_regs[instance], PHY_REG_CNT, type);

	return 0;
}

/* CSIS WDMA APIs */
void csi_hw_dma_reset(u32 __iomem *reg)
{
	/* Disable specific DMA VC & reset counters. */
	is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_CTRL], 0);
	is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_FCNTSEQ], 0);
	is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_FRO_FRM], 0);
}

void csi_hw_s_frameptr(u32 __iomem *reg, u32 vc, u32 frameptr, bool clear)
{
	u32 val;

	val = is_hw_get_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_CTRL]);

	val = is_hw_set_field_value(val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_UPDT_PTR_EN], 1);
	val = is_hw_set_field_value(val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_UPDT_FRAMEPTR],
				    frameptr);

	is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_CTRL], val);
}

u32 csi_hw_g_frameptr(u32 __iomem *reg, u32 vc)
{
	return is_hw_get_field(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_ACT_CTRL],
			       &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_ACTIVE_FRAMEPTR]);
}

u32 csi_hw_g_cur_frameseq_stat(u32 __iomem *reg)
{
	return is_hw_get_field(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_FCNTSEQ_STAT],
			       &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_FRAMECNT_PRESENT]);
}

static const char *const sbwc_type_names[] = { "disable", "lossless",	  "lossy",    "N/S",
					       "N/S",	  "lossless 64B", "lossy 64B" };
const char *csi_hw_g_dma_sbwc_name(u32 __iomem *reg)
{
	u32 type;

	type = is_hw_get_field(reg, &csi_dmax_regs[CSIS_DMAX_R_SBWC_CTRL],
			       &csi_dmax_fields[CSI_DMAX_F_SBWC_ENABLE]);
	if (type >= ARRAY_SIZE(sbwc_type_names))
		return NULL;

	return sbwc_type_names[type];
}

void csi_hw_s_dma_addr(u32 __iomem *reg, u32 vc, u32 frameptr, dma_addr_t addr)
{
	u32 addr_msb, fcntseq, val;

	if (frameptr >= CSIS_DMA_VC_ADDR_NUM) {
		err("[CSI][WDMA][VC%d] Invalid frameptr %d", vc, frameptr);
		csi_hw_s_output_dma(reg, vc, false, true);
		return;
	}

	/* LSB(4bits) is automatically padded to 0 */
	addr_msb = DVA_36BIT_HIGH(addr);
	fcntseq = is_hw_get_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_FCNTSEQ]);

	/* SetA */
	is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_ADDR1 + frameptr], addr_msb);

	val = is_hw_get_field_value(fcntseq,
				    &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_FRAMECNT_SEQ_SETA]);
	val |= 1 << frameptr;
	fcntseq = is_hw_set_field_value(
		fcntseq, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_FRAMECNT_SEQ_SETA], val);

	is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_FCNTSEQ], fcntseq);
}

void csi_hw_s_dma_addr_setb(u32 __iomem *reg, dma_addr_t addr)
{
	u32 addr_msb, fcntseq, val, frameptr;

	/* LSB(4bits) is automatically padded to 0 */
	addr_msb = DVA_36BIT_HIGH(addr);
	fcntseq = is_hw_get_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_FCNTSEQ]);

	/**
	 * TODO
	 * Support FRO & Double buffering as same with SetA
	 */
	frameptr = 0;

	is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_ADDR1_SET_B + frameptr], addr_msb);

	val = is_hw_get_field_value(fcntseq,
				    &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_FRAMECNT_SEQ_SETB]);
	val |= 1 << frameptr;
	fcntseq = is_hw_set_field_value(
		fcntseq, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_FRAMECNT_SEQ_SETB], val);

	is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_FCNTSEQ], fcntseq);
}

u32 csi_hw_g_img_stride_sbwc_on(u32 width, u32 bpp, u32 sbwc_type)
{
	u32 stride, sbwc_en, comp_64b_align, quality_control = 0;

	sbwc_type |= SBWC_BASE_ALIGN_MASK_LLC_OFF;
	sbwc_en = is_hw_dma_get_comp_sbwc_en(sbwc_type, &comp_64b_align);
	stride = is_hw_dma_get_payload_stride(sbwc_en, bpp, width, comp_64b_align, quality_control,
					      CSIS_COMP_BLOCK_WIDTH, CSIS_COMP_BLOCK_HEIGHT);

	return stride;
}

static void csi_hw_s_sbwc_ctrl(u32 __iomem *reg, u32 sbwc_en, u32 sbwc_type, u32 comp_64b_align)
{
	is_hw_set_field(reg, &csi_dmax_regs[CSIS_DMAX_R_SBWC_CTRL],
			&csi_dmax_fields[CSI_DMAX_F_SBWC_ENABLE], sbwc_type);
}

void csi_hw_s_dma_header_addr(u32 __iomem *reg, u32 frameptr, dma_addr_t dva)
{
	u32 addr_msb;

	if (frameptr >= CSIS_DMA_VC_ADDR_NUM) {
		err("[CSI][WDMA] Invalid frameptr %d", frameptr);
		csi_hw_s_sbwc_ctrl(reg, 0, 0, 0);
		return;
	}

	/* LSB(4bits) is automatically padded to 0 */
	addr_msb = DVA_36BIT_HIGH(dva);

	/* SetA */
	is_hw_set_reg(reg, &csi_dmax_regs[CSIS_DMAX_R_SBWC_HEADER_ADDR1 + frameptr], addr_msb);
}

void csi_hw_s_dma_header_addr_setb(u32 __iomem *reg, dma_addr_t dva)
{
	u32 addr_msb, frameptr;

	/* LSB(4bits) is automatically padded to 0 */
	addr_msb = DVA_36BIT_HIGH(dva);

	/**
	 * TODO
	 * Support FRO & Double buffering as same with SetA
	 */
	frameptr = 0;

	is_hw_set_reg(reg, &csi_dmax_regs[CSIS_DMAX_R_SBWC_HEADER_ADDR1_SET_B + frameptr],
		      addr_msb);
}

void csi_hw_s_dma_dbg_cnt(u32 __iomem *reg, struct csis_dma_irq_src *src, u32 vc)
{
	/* Deprecated */
}

void csi_hw_s_output_dma(u32 __iomem *reg, u32 vc, bool enable, bool force)
{
	u32 val;

	if (enable) {
		u32 val = is_hw_get_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_CTRL]);

		val = is_hw_set_field_value(
			val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_SBWC_OVERLAP_AUTOFLUSH_ENABLE], 1);
		val = is_hw_set_field_value(
			val,
			&csi_dmax_vcx_fields[CSI_DMAX_VCX_F_ADDRESS_VIOLATION_AUTOFLUSH_ENABLE], 1);
		val = is_hw_set_field_value(
			val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_OVERLAP_AUTOFLUSH_ENABLE], 1);

		is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_CTRL], val);
	} else if (force) {
		/* Clear both setA & setB */
		is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_FCNTSEQ], 0);
	} else {
		/* Clear the currently activated frameseq bit of both setA & setB */
		u32 act_frameseq_val, act_frameseq, frameseq_val, frameseq;

		act_frameseq_val =
			is_hw_get_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_ACT_FRAMECNT_SEQ]);
		frameseq_val = is_hw_get_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_FCNTSEQ]);

		/* Gather the activated frameseq bit from both setA & setB */
		act_frameseq = is_hw_get_field_value(
			act_frameseq_val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_ACTIVE_FRAMECNT_SEQ]);
		act_frameseq |= is_hw_get_field_value(
			act_frameseq_val,
			&csi_dmax_vcx_fields[CSI_DMAX_VCX_F_ACTIVE_FRAMECNT_SEQ_SET_B]);

		/* SetA */
		frameseq = is_hw_get_field_value(
			frameseq_val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_FRAMECNT_SEQ_SETA]);

		frameseq &= ~act_frameseq;
		frameseq_val = is_hw_set_field_value(
			frameseq_val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_FRAMECNT_SEQ_SETA],
			frameseq);

		/* SetB */
		frameseq = is_hw_get_field_value(
			frameseq_val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_FRAMECNT_SEQ_SETB]);

		frameseq &= ~act_frameseq;
		frameseq_val = is_hw_set_field_value(
			frameseq_val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_FRAMECNT_SEQ_SETB],
			frameseq);

		is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_FCNTSEQ], frameseq_val);

		if (frameseq)
			return;
	}

	dbg_common(
		is_get_debug_param(IS_DEBUG_PARAM_CSI), "[CSI][WDMA]",
		"[VC%d] en %d Act_FramePtr %d Act_FrameSeq 0x%04x/0x%04x FrameSeq 0x%04x/0x%04x\n",
		vc, enable,
		is_hw_get_field(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_ACT_CTRL],
				&csi_dmax_vcx_fields[CSI_DMAX_VCX_F_ACTIVE_FRAMEPTR]),
		is_hw_get_field(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_ACT_FRAMECNT_SEQ],
				&csi_dmax_vcx_fields[CSI_DMAX_VCX_F_ACTIVE_FRAMECNT_SEQ]),
		is_hw_get_field(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_ACT_FRAMECNT_SEQ],
				&csi_dmax_vcx_fields[CSI_DMAX_VCX_F_ACTIVE_FRAMECNT_SEQ_SET_B]),
		is_hw_get_field(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_FCNTSEQ],
				&csi_dmax_vcx_fields[CSI_DMAX_VCX_F_FRAMECNT_SEQ_SETA]),
		is_hw_get_field(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_FCNTSEQ],
				&csi_dmax_vcx_fields[CSI_DMAX_VCX_F_FRAMECNT_SEQ_SETB]));

	/* Set both SetA/SetB */
	val = is_hw_get_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_CTRL]);

	val = is_hw_set_field_value(val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_DMA_ENABLE], enable);
	val = is_hw_set_field_value(val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_DMA_ENABLE_SET_B],
				    enable);

	is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_CTRL], val);
}

bool csi_hw_g_output_dma_enable(u32 __iomem *reg)
{
	/* Just check setA since both setA & setB are set with same value. */
	return (bool)is_hw_get_field(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_ACT_CTRL],
				     &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_DMA_ENABLE]);
}

bool csi_hw_g_output_cur_dma_enable(u32 __iomem *reg)
{
	return (bool)is_hw_get_field(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_ACT_CTRL],
				     &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_ACTIVE_ENABLE]);
}

static u32 csi_hw_s_config_sbwc(u32 width, u32 __iomem *reg, u32 sbwc_type)
{
	u32 sbwc_en, h_stride;
	u32 comp_64b_align;

	if (sbwc_type)
		sbwc_type |= SBWC_BASE_ALIGN_MASK_LLC_OFF;

	sbwc_en = is_hw_dma_get_comp_sbwc_en(sbwc_type, &comp_64b_align);

	switch (sbwc_en) {
	case COMP:
		h_stride = is_hw_dma_get_header_stride(width, CSIS_COMP_BLOCK_WIDTH, 32);
		is_hw_set_reg(reg, &csi_dmax_regs[CSIS_DMAX_R_SBWC_HEADER_STRIDE], h_stride);
		break;
	case COMP_LOSS:
		/* Do nothing */
		break;
	default:
		sbwc_en = NONE;
		sbwc_type = DMA_OUTPUT_SBWC_DISABLE;
		break;
	}
	csi_hw_s_sbwc_ctrl(reg, sbwc_en, sbwc_type, comp_64b_align);

	return sbwc_type;
}

static int csi_hw_get_dma_fmt(u32 hwformat, bool pack, u32 *dma_format, u32 *bitwidth, u32 *bpp,
			      u32 *dim)
{
	int ret = 0;

	*dim = CSIS_DMA_REG_2D_DMA;

	switch (hwformat) {
	case HW_FORMAT_RAW8:
		if (pack) {
			*dma_format = CSIS_DMA_FMT_U8BIT_PACK;
			*bitwidth = 8;
			*dim = CSIS_DMA_REG_1D_DMA;
		} else {
			*dma_format = CSIS_DMA_FMT_U8BIT_UNPACK_MSB_ZERO;
			*bitwidth = 16;
		}
		*bpp = 8;
		break;
	case HW_FORMAT_RAW10:
		if (pack) {
			*dma_format = CSIS_DMA_FMT_U10BIT_PACK;
			*bitwidth = 10;
		} else {
			*dma_format = CSIS_DMA_FMT_U10BIT_UNPACK_MSB_ZERO;
			*bitwidth = 16;
		}
		*bpp = 10;
		break;
	case HW_FORMAT_RAW12:
		if (pack) {
			*dma_format = CSIS_DMA_FMT_U12BIT_PACK;
			*bitwidth = 12;
		} else {
			*dma_format = CSIS_DMA_FMT_U12BIT_UNPACK_MSB_ZERO;
			*bitwidth = 16;
		}
		*bpp = 12;
		break;
	case HW_FORMAT_RAW14:
		if (pack) {
			*dma_format = CSIS_DMA_FMT_U14BIT_PACK;
			*bitwidth = 14;
		} else {
			*dma_format = CSIS_DMA_FMT_U14BIT_UNPACK_MSB_ZERO;
			*bitwidth = 16;
		}
		*bpp = 14;
		break;
	case HW_FORMAT_USER:
	case HW_FORMAT_USER1:
	case HW_FORMAT_USER2:
	case HW_FORMAT_EMBEDDED_8BIT:
	case HW_FORMAT_EMBEDDED_8BIT_POTF:
	case HW_FORMAT_YUV420_8BIT:
	case HW_FORMAT_YUV420_10BIT:
	case HW_FORMAT_YUV422_8BIT:
	case HW_FORMAT_YUV422_10BIT:
	case HW_FORMAT_RGB565:
	case HW_FORMAT_RGB666:
	case HW_FORMAT_RGB888:
	case HW_FORMAT_RAW6:
	case HW_FORMAT_RAW7:
		*dma_format = CSIS_DMA_FMT_U8BIT_PACK;
		*bpp = *bitwidth = 8;
		*dim = CSIS_DMA_REG_1D_DMA;
		break;
	case HW_FORMAT_AND10:
		if (pack) {
			*dma_format = CSIS_DMA_FMT_ANDROID10;
			*bitwidth = 10;
		} else {
			*dma_format = CSIS_DMA_FMT_U10BIT_UNPACK_MSB_ZERO;
			*bitwidth = 16;
		}
		*bpp = 10;
		break;
	default:
		ret = -EINVAL;
	}

	return ret;
}

static u32 csi_hw_g_img_stride_sbwc_off(u32 width, u32 bpp, u32 bitwidth)
{
	u32 pack;

	if (bpp == bitwidth)
		pack = DMA_INOUT_FORMAT_BAYER_PACKED;
	else
		pack = DMA_INOUT_FORMAT_BAYER;

	return is_hw_dma_get_img_stride(bitwidth, bpp, pack, width, 32, true);
}

static void csi_hw_s_fmt_dma(u32 __iomem *reg, u32 dim, u32 dma_format, u32 width, u32 height,
			     u32 stride)
{
	u32 val;

	val = is_hw_get_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_FMT]);
	val = is_hw_set_field_value(val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_DIM], dim);
	val = is_hw_set_field_value(val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_DATAFORMAT],
				    dma_format);
	is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_FMT], val);

	val = is_hw_get_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_RESOL]);
	val = is_hw_set_field_value(val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_HRESOL],
				    ALIGN(width, 8));
	/* It indicates lines of VOTF transaction. */
	val = is_hw_set_field_value(val, &csi_dmax_vcx_fields[CSI_DMAX_VCX_F_VRESOL], height);
	is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_RESOL], val);

	is_hw_set_reg(reg, &csi_dmax_vcx_regs[CSIS_DMAX_VCX_R_STRIDE], stride);
}

int csi_hw_s_config_dma(u32 __iomem *ctl_reg, u32 __iomem *vc_reg, u32 vc,
			struct is_vci_config *vci_config, bool pack, u32 sbwc_type)
{
	int ret;
	u32 bpp, bitwidth;
	u32 dim, dma_format;
	u32 width, height;

	if (vc >= DMA_VIRTUAL_CH_MAX) {
		err("invalid vc(%d)", vc);
		return -EINVAL;
	}

	width = vci_config->width;
	height = vci_config->height;

	/* VC0 only has SBWC configuration */
	if (vc == CSI_VIRTUAL_CH_0)
		sbwc_type = csi_hw_s_config_sbwc(width, ctl_reg, sbwc_type);
	else
		sbwc_type = DMA_OUTPUT_SBWC_DISABLE;

	ret = csi_hw_get_dma_fmt(vci_config->hwformat, pack, &dma_format, &bitwidth, &bpp, &dim);
	if (ret) {
		warn("[VC%d] invalid data format (%02X)", vc, vci_config->hwformat);
		return ret;
	}

	if (sbwc_type)
		vci_config->stride = csi_hw_g_img_stride_sbwc_on(width, bpp, sbwc_type);
	else
		vci_config->stride = csi_hw_g_img_stride_sbwc_off(width, bpp, bitwidth);

	csi_hw_s_fmt_dma(vc_reg, dim, dma_format, width, height, vci_config->stride);

	return ret;
}

int csi_hw_s_config_dma_cmn(u32 __iomem *reg, u32 vc, bool potf)
{
	u32 dma_input_path, field_id;

	/* Only VC0&1 support POTF input */
	switch (vc) {
	case DMA_VIRTUAL_CH_0:
		field_id = CSI_DMAX_F_DMA_INPUT_PATH_CH0;
		break;
	case DMA_VIRTUAL_CH_1:
		field_id = CSI_DMAX_F_DMA_INPUT_PATH_CH1;
		break;
	case DMA_VIRTUAL_CH_2:
		fallthrough;
	case DMA_VIRTUAL_CH_3:
		return 0;
	default:
		err("[CSI][WDMA]invalid vc(%d)", vc);
		return -EINVAL;
	}

	if (potf)
		dma_input_path = CSIS_DMA_REG_INPUT_PRL;
	else
		dma_input_path = CSIS_DMA_REG_INPUT_OTF;

	is_hw_set_field(reg, &csi_dmax_regs[CSIS_DMAX_R_DATA_CTRL], &csi_dmax_fields[field_id],
			dma_input_path);

	return 0;
}

int csi_hw_clear_fro_count(u32 __iomem *cmn_reg, u32 __iomem *vc_reg)
{
	/* Deprecated */
	return 0;
}

int csi_hw_s_fro_count(u32 __iomem *reg, u32 fro_num, u32 vc)
{
	u32 val, field_id;

	if (!fro_num) {
		err("[CSI][WDMA][VC%d]fro_num(%d) is invalid", vc, fro_num);
		return -EINVAL;
	}

	val = is_hw_get_reg(reg, &csi_dmax_regs[CSIS_DMAX_R_FRO_INT_FRAME_NUM]);

	/* SetA */
	field_id = ZERO_IF_NEG(CSI_DMAX_F_FRO_FRAME_NUM_CH0_SETA - vc);
	val = is_hw_set_field_value(val, &csi_dmax_fields[field_id], fro_num - 1);

	/* SetB */
	field_id = ZERO_IF_NEG(CSI_DMAX_F_FRO_FRAME_NUM_CH0_SETB - vc);
	val = is_hw_set_field_value(val, &csi_dmax_fields[field_id], fro_num - 1);

	is_hw_set_reg(reg, &csi_dmax_regs[CSIS_DMAX_R_FRO_INT_FRAME_NUM], val);

	return 0;
}

int csi_hw_s_dma_irq_msk(u32 __iomem *reg, bool on)
{
	u32 dma_msk;

	if (on)
		dma_msk = CSIS_DMA_IRQ_MASK;
	else
		dma_msk = 0;

	is_hw_set_reg(reg, &csi_dmax_regs[CSIS_DMAX_R_INT_ENABLE], dma_msk);

	return 0;
}

#define CONFIG_IGNORE_CSIS_DMA_FIFO_FULL 1
int csi_hw_g_dma_irq_src_vc(u32 __iomem *reg, struct csis_dma_irq_src *src, u32 idx_wdma,
			    u32 vc_abs, bool clear)
{
	u32 dma_src, vc;

	dma_src = is_hw_get_reg(reg, &csi_dmax_regs[CSIS_DMAX_R_INT_SRC]);
	if (clear)
		is_hw_set_reg(reg, &csi_dmax_regs[CSIS_DMAX_R_INT_SRC], dma_src);

	src->dma_start = (dma_src >> CSIS_DMA_INT_FRAME_START) & GENMASK(DMA_VIRTUAL_CH_MAX - 1, 0);
	src->dma_end = (dma_src >> CSIS_DMA_INT_FRAME_END) & GENMASK(DMA_VIRTUAL_CH_MAX - 1, 0);
	src->dma_abort = (dma_src >> CSIS_DMA_INT_ABORT_DONE) & BIT(0);

	src->err_flag = false;

	/* each VC[i] */
	for (vc = DMA_VIRTUAL_CH_0; vc < DMA_VIRTUAL_CH_MAX; vc++) {
		src->err_id[idx_wdma][vc] = (BIT(vc) & (dma_src >> CSIS_DMA_INT_FRAME_DROP)) ?
						    BIT(CSIS_ERR_DMA_FRAME_DROP_VC) :
						    0;
		src->err_id[idx_wdma][vc] |= (BIT(vc) & (dma_src >> CSIS_DMA_INT_OVERLAP)) ?
						     BIT(CSIS_ERR_DMA_OTF_OVERLAP_VC) :
						     0;

		if (vc < DMA_VIRTUAL_CH_3) {
			src->err_id[idx_wdma][vc] |=
				(BIT(vc) & (dma_src >> CSIS_DMA_INT_FSTART_IN_FLUSH)) ?
					BIT(CSIS_ERR_DMA_FSTART_IN_FLUSH_VC) :
					0;
			src->err_id[idx_wdma][vc] |=
				(BIT(vc) & (dma_src >> CSIS_DMA_INT_C2COM_LOST_FLUSH)) ?
					BIT(CSIS_ERR_DMA_C2COM_LOST_FLUSH_VC) :
					0;
		}

		if (src->err_id[idx_wdma][vc])
			src->err_flag = true;
	}

	/* Not each VC[i] */
	/**
	 * Ignore CSIS DMA FIFO FULL error interrupt.
	 * CSI_PDP_TOP has large size immunity buffer in IBUF
	 * and it will still assert overflow error interrupt
	 * when it gets the stall signal from CSIS DMA
	 * until it exceeds its own immunity buffer.
	 */
	if (!IS_ENABLED(CONFIG_IGNORE_CSIS_DMA_FIFO_FULL))
		src->err_id[idx_wdma][DMA_VIRTUAL_CH_0] |= (dma_src & BIT(CSIS_DMA_INT_FIFO_FULL)) ?
								   BIT(CSIS_ERR_DMA_DMAFIFO_FULL) :
								   0;
	src->err_id[idx_wdma][DMA_VIRTUAL_CH_0] |=
		(dma_src & BIT(CSIS_DMA_INT_LASTDATA_OR_LASTADDR_ERR)) ?
			BIT(CSIS_ERR_DMA_LASTDATA_LASTADDR_ERROR) :
			0;

	if (src->err_id[idx_wdma][DMA_VIRTUAL_CH_0])
		src->err_flag = true;

	/**
	 * Not HW error
	 * Since DMA abort_done is triggered by SW,
	 * Doing additional error handling is meaningless.
	 */
	src->err_id[idx_wdma][DMA_VIRTUAL_CH_0] |=
		(dma_src & BIT(CSIS_DMA_INT_ABORT_DONE)) ? BIT(CSIS_ERR_DMA_ABORT_DONE) : 0;

	return 0;
}

int csi_hw_vcdma_dump(u32 __iomem *reg, u32 type)
{
	is_hw_dump_regs(reg, "CSIS_WDMA_VC", csi_dmax_vcx_regs, CSIS_DMAX_VCX_REG_CNT, type);

	return 0;
}

int csi_hw_vcdma_cmn_dump(u32 __iomem *reg, u32 type)
{
	is_hw_dump_regs(reg, "CSIS_WDMA", csi_dmax_regs, CSIS_DMAX_REG_CNT, type);

	return 0;
}

/* CSIS WDMA COMMON APIs */
void csi_hw_dma_common_reset(u32 __iomem *reg, bool on)
{
	u32 val;
	u32 retry = 100;

	if (!on) {
		/* SW Reset */
		is_hw_set_field(reg, &csi_dma_cmn_regs[CSIS_DMA_CMN_R_DMA_CTRL],
				&csi_dma_cmn_fields[CSI_DMA_CMN_F_SW_RESET], 1);

		while (--retry) {
			if (is_hw_get_field(reg, &csi_dma_cmn_regs[CSIS_DMA_CMN_R_DMA_CTRL],
					    &csi_dma_cmn_fields[CSI_DMA_CMN_F_SW_RESET]) != 1)
				break;

			udelay(1);
		}

		if (!retry)
			err("[CSI][WDMA][CMN] reset is failed");
	}

	/*
	 * Common DMA Control register/
	 * CSIS_DMA_F_IP_PROCESSING : 1 = Q-channel clock enable
	 * CSIS_DMA_F_IP_PROCESSING : 0 = Q-channel clock disable
	 * The ip_processing should be 0 for safe power-off.
	 */
	is_hw_set_field(reg, &csi_dma_cmn_regs[CSIS_DMA_CMN_R_DMA_CTRL],
			&csi_dma_cmn_fields[CSI_DMA_CMN_F_IP_PROCESSING], on);

	/* Common DMA debug register */
	val = is_hw_get_reg(reg, &csi_dma_cmn_regs[CSIS_DMA_CMN_R_DEBUG_EN]);
	val = is_hw_set_field_value(val, &csi_dma_cmn_fields[CSI_DMA_CMN_F_DMA_CAPTURE_ONCE], on);
	val = is_hw_set_field_value(val, &csi_dma_cmn_fields[CSI_DMA_CMN_F_DMA_DEBUG_ENABLE], on);
	is_hw_set_reg(reg, &csi_dma_cmn_regs[CSIS_DMA_CMN_R_DEBUG_EN], val);

	/* Common DMA overflow int enable [4:0] */
	is_hw_set_reg(reg, &csi_dma_cmn_regs[CSIS_DMA_CMN_R_OVERFLOW_INT_ENABLE], 0x1f);

	/* Common DMA QURGENT enable */
	is_hw_set_field(reg, &csi_dma_cmn_regs[CSIS_DMA_CMN_R_QURGENT_EN],
			&csi_dma_cmn_fields[CSI_DMA_CMN_F_DMA_QURGENT_EN], on);

	info("[CSI][WDMA][CMN]%s %s\n", __func__, on ? "ON" : "OFF");
}

int csi_hw_s_dma_common_pattern_enable(u32 __iomem *reg, u32 width, u32 height, u32 fps, u32 clk)
{
	/* Deprecated */
	return 0;
}

void csi_hw_s_dma_common_pattern_disable(u32 __iomem *reg)
{
	/* Deprecated */
}

int csi_hw_s_dma_common_votf_cfg(u32 __iomem *reg, u32 width, u32 dma_ch, u32 vc, bool on)
{
	u32 val, votf_en, cache_hint;

	if (dma_ch >= CSIS_MAX_NUM_DMA_HW || vc >= MAX_NUM_VOTF_VC) {
		err("[CSI][WDMA][CMN]invalid dma_ch(%d) or vc(%d)", dma_ch, vc);
		return -EINVAL;
	}

	val = is_hw_get_reg(reg, &csi_dma_cmn_regs[CSIS_DMA_CMN_R_DMA_CFG_DMA0 + dma_ch]);

	/* VOTF_EN */
	votf_en = is_hw_get_field_value(val, &csi_dma_cmn_fields[CSI_DMA_CMN_F_VOTF_ENABLE]);

	if (on)
		votf_en |= (1 << vc);
	else
		votf_en &= ~(1 << vc);

	val = is_hw_set_field_value(val, &csi_dma_cmn_fields[CSI_DMA_CMN_F_VOTF_ENABLE], votf_en);

	/**
	 * BUS_INFO
	 * cache_hint[7:4] vOTF-type for DRAM update mode
	 */
	cache_hint = on ? IS_LLC_CACHE_HINT_VOTF_TYPE : IS_LLC_CACHE_HINT_INVALID;
	val = is_hw_set_field_value(val, &csi_dma_cmn_fields[CSI_DMA_CMN_F_BUS_INFO],
				    (cache_hint << 4));

	is_hw_set_reg(reg, &csi_dma_cmn_regs[CSIS_DMA_CMN_R_DMA_CFG_DMA0 + dma_ch], val);

	return 0;
}

int csi_hw_s_dma_common_frame_id_decoder(u32 __iomem *reg, u32 dma_ch, u32 enable)
{
	/* Deprecated */
	return 0;
}

int csi_hw_g_dma_common_frame_id(u32 __iomem *reg, u32 batch_num, u32 *frame_id)
{
	/* Deprecated */
	return 0;
}

void csi_hw_s_dma_common_sbwc_ch(u32 __iomem *reg, u32 dma_ch)
{
	u32 val = 0, fro_id;

	/* 4-bits for each fro_id */
	for (fro_id = 0; fro_id < 8; fro_id++)
		val |= ((dma_ch & 0xF) << (4 * fro_id));

	is_hw_set_reg(reg, &csi_dma_cmn_regs[CSIS_DMA_CMN_R_SBWC_SEL], val);
}

int csi_hw_common_dma_dump(u32 __iomem *reg, u32 type)
{
	is_hw_dump_regs(reg, "CSIS_WDMA_CMN", csi_dma_cmn_regs, CSIS_DMA_CMN_REG_CNT, type);

	return 0;
}

#define CSIS_DMA_CMN_DEBUG_DMA_OFFSET                                                              \
	(CSIS_DMA_CMN_R_DEBUG_DMA1_VC0_VCNT - CSIS_DMA_CMN_R_DEBUG_DMA0_VC0_VCNT)
void csi_hw_dma_cmn_dump_dbg_state(u32 __iomem *regs)
{
	bool debug_en;
	u32 dma_id, vc, offset, val;
	u32 hcnt, vcnt, fcnt;
	u32 fr_cnt, wvalid_cnt, nwready_cnt, wdata_cnt, bresp_cnt, awvalid_cnt, nawready_cnt;

	debug_en = is_hw_get_field(regs, &csi_dma_cmn_regs[CSIS_DMA_CMN_R_DEBUG_EN],
				   &csi_dma_cmn_fields[CSI_DMA_CMN_F_DMA_DEBUG_ENABLE]);
	if (!debug_en)
		return;

	info("[DUMP] CSIS_DMA_CMN DBG ==============\n");

	for (dma_id = 0; dma_id < CSIS_MAX_NUM_DMA_HW; dma_id++) {
		offset = CSIS_DMA_CMN_DEBUG_DMA_OFFSET * dma_id;

		/* Horizontal, Vertical counter & Frame counter */
		for (vc = 0; vc < DMA_VIRTUAL_CH_MAX; vc++) {
			fcnt = is_hw_get_reg(
				regs,
				&csi_dma_cmn_regs[CSIS_DMA_CMN_R_DEBUG_DMA0_VC0_VCNT + offset + vc]);
			if (!fcnt)
				continue;

			val = is_hw_get_reg(regs,
					    &csi_dma_cmn_regs[CSIS_DMA_CMN_R_DEBUG_DMA0_VC0_HDCNT +
							      offset + vc]);
			hcnt = (val & GENMASK(15, 0)) * 8; /* 8ppc */
			vcnt = (val & GENMASK(31, 16)) >> 16;

			info("[DUMP][DMA%d][VC%d] %dx%d(%d)\n", dma_id, vc, hcnt, vcnt, fcnt);
		}
	}

	for (dma_id = 0; dma_id < CSIS_MAX_NUM_DMA_HW; dma_id++) {
		fr_cnt = is_hw_get_reg(regs,
				       &csi_dma_cmn_regs[CSIS_DMA_CMN_R_DEBUG_DMA0_FRCNT + dma_id]);

		val = is_hw_get_reg(regs,
				    &csi_dma_cmn_regs[CSIS_DMA_CMN_R_DEBUG_DMA0_BLKCNT + dma_id]);
		nwready_cnt = (val & GENMASK(15, 0));
		wvalid_cnt = (val & GENMASK(31, 16)) >> 16;
		val = is_hw_get_reg(regs,
				    &csi_dma_cmn_regs[CSIS_DMA_CMN_R_DEBUG_DMA0_MOCNT + dma_id]);
		bresp_cnt = (val & GENMASK(15, 0));
		wdata_cnt = (val & GENMASK(31, 16)) >> 16;

		val = is_hw_get_reg(regs,
				    &csi_dma_cmn_regs[CSIS_DMA_CMN_R_DEBUG_DMA0_AWBLKCNT + dma_id]);
		nawready_cnt = (val & GENMASK(15, 0));
		awvalid_cnt = (val & GENMASK(31, 16)) >> 16;

		info("[DUMP][M%d] WVALID 0x%x/0x%x WADDR 0x%x/0x%x AWVALID 0x%x/0x%x\n", dma_id,
		     wvalid_cnt, nwready_cnt, wdata_cnt, bresp_cnt, awvalid_cnt, nawready_cnt);
	}
}

/* CSIS_PDP_TOP APIs */
/**
 * [00]: OTF0 VC0~3
 * ...
 * [08]: OTF0 VC2~5
 * ...
 */
#define DMA_MUX_VAL_BASE_LC_0_3 0x0
#define DMA_MUX_VAL_BASE_LC_2_5 0x8
static void _csi_hw_s_dma_input_mux(void __iomem *regs, int otf_ch, bool mux_en, bool scaler_en,
				    enum csis_scaler_type scaler_type, u32 scaler_mux_val,
				    int otf_out_id)
{
	u32 mux_val, mux_val_base;

	if (!mux_en) {
		mux_val = 0xFFFFFFFF; /* reset value */
	} else if (scaler_en) {
		if (scaler_type == CSIS_SCALER_TYPE_BNS) {
			mux_val = scaler_mux_val;
		} else if (scaler_type == CSIS_SCALER_TYPE_MCB) {
			mux_val = scaler_mux_val + otf_ch;
		} else {
			err("[@][CSI] Invalid scaler type %d", scaler_type);
			return;
		}
	} else {
		if (otf_out_id == CSI_OTF_OUT_SINGLE || otf_out_id == CSI_OTF_OUT_SHORT)
			mux_val_base = DMA_MUX_VAL_BASE_LC_0_3;
		else /* CSI_OTF_OUT_MID */
			mux_val_base = DMA_MUX_VAL_BASE_LC_2_5;

		mux_val = mux_val_base + otf_ch;
	}

	writel(mux_val, regs);
}

void csi_hw_s_dma_input_mux(void __iomem *regs, struct csis_dma_mux_info *dmi)
{
	_csi_hw_s_dma_input_mux(regs, dmi->otf_ch, true, dmi->scaler_en, dmi->scaler_type,
				dmi->mux_val, dmi->otf_out_id);
}

void csi_hw_s_init_input_mux(void __iomem *regs, u32 index)
{
	_csi_hw_s_dma_input_mux(regs, 0, false, false, CSIS_SCALER_TYPE_NONE, 0, 0);
}

void csi_hw_s_otf_preview_only(u32 __iomem *reg, u32 otf_ch, u32 en)
{
	u32 val;

	val = en ? (u32)BIT(otf_ch) : 0;

	is_hw_set_field(reg, &csi_fro_regs[CSI_FRO_R_FRO_VOTF_VVALID_N_NORMAL_FLAG_CTRL],
			&csi_fro_fields[CSI_FRO_F_PDP_PATH_NORMAL_FLAG_EN], val);
	is_hw_set_field(reg, &csi_fro_regs[CSI_FRO_R_FRO_VOTF_VVALID_N_NORMAL_FLAG_CTRL],
			&csi_fro_fields[CSI_FRO_F_BYRP_PATH_NORMAL_FLAG_EN], val);
}

int csi_hw_fro_dump(u32 __iomem *reg, u32 type)
{
	if (!reg)
		return -EFAULT;

	is_hw_dump_regs(reg, "CSIS_FRO", csi_fro_regs, CSI_FRO_REG_CNT, type);

	return 0;
}

static void csi_hw_reset_isp_config(u32 __iomem *reg)
{
	u32 vc;

	for (vc = CSI_VIRTUAL_CH_0; vc <= CSI_VIRTUAL_CH_9; vc++)
		is_hw_set_field(reg,
				&csirx_regs[CSIS_RX_R_ISP_CFG_VC0 + (vc * CSIRX_CH_IDX_OFFSET)],
				&csirx_fields[CSIS_RX_F_VCI], 0x1f);
}

static void csi_hw_set_emb_lc(u32 __iomem *reg, u32 lc)
{
	is_hw_set_reg(reg, &emb_lc_regs[EMB_LC_R_EMB_LC_CTRL], lc);
}

static inline bool csi_hw_check_mcb_enable(u32 mcb_mode)
{
	switch (mcb_mode) {
	case MCB_MODE_TETRA:
		fallthrough;
	case MCB_MODE_NONA:
		fallthrough;
	case MCB_MODE_HEXADECA:
		return true;
	default: /* BYPASS */
		return false;
	}
}

static struct csi_hw_ops csi_hw_ops = {
	.reset_isp_config = csi_hw_reset_isp_config,
	.set_emb_lc = csi_hw_set_emb_lc,
	.check_mcb_enable = csi_hw_check_mcb_enable,
};

struct csi_hw_ops *csi_hw_get_ops(void)
{
	return &csi_hw_ops;
}

bool csi_hw_check_bns_bypass(struct is_sensor_cfg *sensor_cfg)
{
	/* Deprecated */
	return true;
}

void csi_hw_s_bns_cfg(u32 __iomem *reg, struct is_sensor_cfg *sensor_cfg, u32 *width, u32 *height)
{
	/* Deprecated */
}

void csi_hw_s_bns_ch(u32 __iomem *reg, u32 ch)
{
	/* Deprecated */
}

int csi_hw_g_bns_ch(u32 __iomem *reg)
{
	/* Deprecated */
	return 0;
}

void csi_hw_reset_bns(u32 __iomem *reg)
{
	/* Deprecated */
}

int csi_hw_bns_dump(u32 __iomem *reg, u32 type)
{
	/* Deprecated */
	return 0;
}

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
static struct pablo_kunit_hw_csi_func pablo_kunit_hw_csi = {
	.csi_hw_fro_dump = csi_hw_fro_dump,
	.csi_hw_g_irq_src = csi_hw_g_irq_src,
	.csi_hw_g_frameptr = csi_hw_g_frameptr,
	.csi_hw_g_output_cur_dma_enable = csi_hw_g_output_cur_dma_enable,
	.csi_hw_s_dma_input_mux = csi_hw_s_dma_input_mux,
	.csi_hw_s_init_input_mux = csi_hw_s_init_input_mux,
	.csi_hw_s_sbwc_ctrl = csi_hw_s_sbwc_ctrl,
	.csi_hw_s_config_sbwc = csi_hw_s_config_sbwc,
	.csi_hw_get_dma_fmt = csi_hw_get_dma_fmt,
	.csi_hw_s_fmt_dma = csi_hw_s_fmt_dma,
	.csi_hw_s_config_dma = csi_hw_s_config_dma,
};

struct pablo_kunit_hw_csi_func *pablo_kunit_get_hw_csi_test(void)
{
	return &pablo_kunit_hw_csi;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_hw_csi_test);
#endif

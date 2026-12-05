// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo IS driver
 *
 * Exynos Pablo IS CSIS_PDP TOP HW control functions
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#define pr_fmt(fmt) "[CSIS_PDP_TOP]" fmt

#include "pablo-hw-api-common.h"
#include "is-common-config.h"
#include "exynos-is-sensor.h"
#include "pablo-smc.h"
#include "sfr/pablo-sfr-csi-pdp-top-v15_0.h"
#include "is-hw-api-csis_pdp_top.h"
#include "is-device-csi.h"

#define CONFIG_IBUF_ERR_INTR_AUTO_RESET 0
#define CONFIG_IBUF_ERR_CHECK_ON	1

enum csis_ibuf_mux_type {
	CSIS_IBUF_MUX_TYPE0, /* LC 0/1/2/3/4/5 */
	CSIS_IBUF_MUX_TYPE1, /* LC 6/7/8/9 */
	CSIS_IBUF_MUX_TYPE2, /* LC 0/1/4/5/8/9 */
	CSIS_IBUF_MUX_TYPE3, /* LC 2/3/6/7 */
};

enum csis_ibuf_ptrn_pd_ratio {
	PD_RATIO_1_TO_2,
	PD_RATIO_1_TO_4,
	PD_RATIO_1_TO_8,
	PD_RATIO_1_TO_16,
	PD_RATIO_NUM,
};

static u32 pd_ratio_div[PD_RATIO_NUM] = { [PD_RATIO_1_TO_2] = 2,
	[PD_RATIO_1_TO_4] = 4,
	[PD_RATIO_1_TO_8] = 8,
	[PD_RATIO_1_TO_16] = 16 };

struct csis_ibuf_err {
	bool err;
	bool overflow;
	bool stuck;
	bool protocol;
	bool wc_err;	/* different from calc_wc and in_wc */
	bool hsize_err_short;
	bool hsize_err_long;
	u8 lc;
	u8 mem_percent;
	u8 vsize_err_short;	/* vsize short according to vc [16]:vc0, [21]:vc5 */
	u8 vsize_err_long;	/* vsize long according to vc [16]:vc0, [21]:vc5 */
	u32 hcnt;
	u32 vcnt;
	u32 input_wc;
	u32 calc_wc;
};

static u32 _csis_ibuf_get_mux_val(u32 mux_type, u32 csi_ch)
{
	u32 val;

	switch (mux_type) {
	case CSIS_IBUF_MUX_TYPE0:
		val = csi_ch;
		break;
	case CSIS_IBUF_MUX_TYPE1:
		val = csi_ch | (1 << 3);
		break;
	case CSIS_IBUF_MUX_TYPE2:
		val = (1 << 4);
		val |= (csi_ch << 1);
		break;
	case CSIS_IBUF_MUX_TYPE3:
		val = (1 << 4) | 1;
		val |= (csi_ch << 1);
		break;
	default:
		val = 0x3f;
		break;
	}

	return val;
}

static const struct is_reg csis_pdp_top_dbg_cr[] = {
	/* STALL_CNT from PDPs */
	{ 0x0254, "STALL_CNT_PDP0" },
	{ 0x0258, "STALL_CNT_PDP1" },
	{ 0x025c, "STALL_CNT_PDP2" },
	{ 0x0260, "STALL_CNT_PDP3" },
	/* STALL_CNT from BYRPs */
	{ 0x0264, "STALL_CNT_BYRP0" },
	{ 0x0268, "STALL_CNT_BYRP1" },
	{ 0x026c, "STALL_CNT_BYRP2" },
	{ 0x0270, "STALL_CNT_BYRP3" },
	/* FRAME_CNT for CSISs */
	{ 0x0274, "DBG_FRAME_CNT_CSIS0" },
	{ 0x0278, "DBG_FRAME_CNT_CSIS1" },
	{ 0x027c, "DBG_FRAME_CNT_CSIS2" },
	{ 0x0280, "DBG_FRAME_CNT_CSIS3" },
	{ 0x0284, "DBG_FRAME_CNT_CSIS4" },
	{ 0x0288, "DBG_FRAME_CNT_CSIS5" },
	/* Overflow status by byrp stall, ciss wdma stall */
	{ 0x028c, "DBG_OVF_STATUS_BY_STALL" },
};

static void _csis_pdp_top_dump_dbg_state(void __iomem *base)
{
	u32 i, val;
	const struct is_reg *cr;

	info("[DUMP] CSIS_PDP_TOP DBG ==============\n");
	for (i = 0; i < ARRAY_SIZE(csis_pdp_top_dbg_cr); i++) {
		cr = &csis_pdp_top_dbg_cr[i];
		val = is_hw_get_reg(base, cr);
		if (!val)
			continue;

		info("[DUMP] %20s %08x\n", cr->reg_name, val);
	}
}

static void _csis_pdp_top_dump(void __iomem *base, u32 type)
{
	is_hw_dump_regs(base, "CSIS_PDP_TOP_v15.0", is_csis_pdp_top_regs, CSIS_PDP_TOP_REG_CNT,
			type);
}

static void _ibuf_get_err_config(void __iomem *base, u32 otf_ch, struct csis_ibuf_err *ibuf_err)
{
	ulong err0, err1;

	err0 = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_ERR_CONFIG_0]);
	err1 = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_ERR_CONFIG_1]);

	ibuf_err->overflow =
		is_hw_get_field_value(err0, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_INTR_OVF]);
	ibuf_err->stuck =
		is_hw_get_field_value(err0, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_INTR_STUCK]);
	ibuf_err->protocol =
		is_hw_get_field_value(err0, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_INTR_PROTOCOL]);
	ibuf_err->lc = is_hw_get_field_value(err0, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_ERR_LOCH]);
	ibuf_err->mem_percent =
		is_hw_get_field_value(err0, &is_csis_ibuf_fields[CSIS_IBUF_F_MEM_PERCENT]);

	ibuf_err->hcnt = is_hw_get_field_value(err1, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_H]);
	ibuf_err->vcnt = is_hw_get_field_value(err1, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_V]);
}

static void _ibuf_get_err_status(void __iomem *base, u32 otf_ch, struct csis_ibuf_err *ibuf_err)
{
	ulong err_stat0, err_stat1;

	err_stat0 = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_ERR_STATUS_0]);
	err_stat1 = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_ERR_STATUS_1]);

	ibuf_err->wc_err =
		is_hw_get_field_value(err_stat1, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_WC_ERR]);
	ibuf_err->calc_wc =
		is_hw_get_field_value(err_stat0, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CALC_WC]);
	ibuf_err->input_wc =
		is_hw_get_field_value(err_stat0, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_IN_WC]);
	ibuf_err->hsize_err_short =
		is_hw_get_field_value(err_stat1, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_HSHORT]);
	ibuf_err->vsize_err_short =
		is_hw_get_field_value(err_stat1, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_VSHORT]);
	ibuf_err->hsize_err_long =
		is_hw_get_field_value(err_stat1, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_HLONG]);
	ibuf_err->vsize_err_long =
		is_hw_get_field_value(err_stat1, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_VLONG]);
}

static void _ibuf_dump_dbg_state(void __iomem *base, u32 otf_ch)
{
	u32 dbg, in, out, lc_a, lc_b;

	dbg = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_INPUT_CONFIG_CNTL_0]);
	if (!is_hw_get_field_value(dbg, &is_csis_ibuf_fields[CSIS_IBUF_F_DEBUG_ON]))
		return;

	lc_a = is_hw_get_field_value(dbg, &is_csis_ibuf_fields[CSIS_IBUF_F_DEBUG_LOCH_A]);
	lc_b = is_hw_get_field_value(dbg, &is_csis_ibuf_fields[CSIS_IBUF_F_DEBUG_LOCH_B]);

	info("[DUMP] IBUF%d DBG =====================\n", otf_ch);
	info("[DUMP] STALL_CNT 0x%08x\n",
	     is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_DEBUG_STALL_CNT]));

	in = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_DEBUG_IN_CNT_A0]);
	out = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_DEBUG_OUT_CNT_A0]);

	info("[DUMP][LC%d] %dx%d(%d) -> %dx%d(%d)\n", lc_a,
	     is_hw_get_field_value(in, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_H]),
	     is_hw_get_field_value(in, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_V]),
	     is_hw_get_field(base, &is_csis_ibuf_regs[CSIS_IBUF_R_DEBUG_IN_CNT_A1],
			     &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_INF]),
	     is_hw_get_field_value(out, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_H]),
	     is_hw_get_field_value(out, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_V]),
	     is_hw_get_field(base, &is_csis_ibuf_regs[CSIS_IBUF_R_DEBUG_OUT_CNT_A1],
			     &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_INF]));

	in = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_DEBUG_IN_CNT_B0]);
	out = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_DEBUG_OUT_CNT_B0]);

	info("[DUMP][LC%d] %dx%d(%d) -> %dx%d(%d)\n", lc_b,
	     is_hw_get_field_value(in, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_H]),
	     is_hw_get_field_value(in, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_V]),
	     is_hw_get_field(base, &is_csis_ibuf_regs[CSIS_IBUF_R_DEBUG_IN_CNT_B1],
			     &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_INF]),
	     is_hw_get_field_value(out, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_H]),
	     is_hw_get_field_value(out, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_V]),
	     is_hw_get_field(base, &is_csis_ibuf_regs[CSIS_IBUF_R_DEBUG_OUT_CNT_B1],
			     &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_INF]));
}

static void _ibuf_dump_cap_valid(void __iomem *base, u32 otf_ch)
{
	u32 val;
	u32 lc_vvalid[CSIS_IBUF_LC_NUM];
	u32 dvalid, hvalid;

	info("[DUMP] IBUF%d CAP =====================\n", otf_ch);

	/* Captured by initial interrupt */
	val = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_CAP_INIT_V01]);
	lc_vvalid[0] = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_V0]);
	lc_vvalid[1] = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_V1]);

	val = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_CAP_INIT_V23]);
	lc_vvalid[2] = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_V2]);
	lc_vvalid[3] = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_V3]);

	val = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_CAP_INIT_V45]);
	lc_vvalid[4] = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_V4]);
	lc_vvalid[5] = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_V5]);

	val = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_CAP_INIT_HD]);
	dvalid = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_D]);
	hvalid = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_H]);

	info("[DUMP][INIT] valid: V(%d, %d, %d, %d, %d, %d) H(%d) D(%d)\n", lc_vvalid[0],
	     lc_vvalid[1], lc_vvalid[2], lc_vvalid[3], lc_vvalid[4], lc_vvalid[5], hvalid, dvalid);

	/* Captured by last interrupt */
	val = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_CAP_LAST_V01]);
	lc_vvalid[0] = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_V0]);
	lc_vvalid[1] = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_V1]);

	val = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_CAP_LAST_V23]);
	lc_vvalid[2] = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_V2]);
	lc_vvalid[3] = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_V3]);

	val = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_CAP_LAST_V45]);
	lc_vvalid[4] = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_V4]);
	lc_vvalid[5] = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_V5]);

	val = is_hw_get_reg(base, &is_csis_ibuf_regs[CSIS_IBUF_R_CAP_LAST_HD]);
	dvalid = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_D]);
	hvalid = is_hw_get_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAP_H]);

	info("[DUMP][LAST] valid: V(%d, %d, %d, %d, %d, %d) H(%d) D(%d)\n", lc_vvalid[0],
	     lc_vvalid[1], lc_vvalid[2], lc_vvalid[3], lc_vvalid[4], lc_vvalid[5], hvalid, dvalid);
}

static int _csis_pdp_top_ibuf_dump_state(void __iomem *base, u32 otf_ch)
{
	struct csis_ibuf_err ibuf_err = {
		0,
	};

	base += (otf_ch * CSIS_IBUF_CR_OFFSET);

	_ibuf_get_err_config(base, otf_ch, &ibuf_err);
	_ibuf_get_err_status(base, otf_ch, &ibuf_err);

	pr_err("[IBUF%d][LC%d] OVF(%d) STUCK(%d) PROTOCOL(%d) CNT(%dx%d) MEM(%d)", otf_ch,
	       ibuf_err.lc, ibuf_err.overflow, ibuf_err.stuck, ibuf_err.protocol, ibuf_err.hcnt,
	       ibuf_err.vcnt, ibuf_err.mem_percent);
	pr_err("[IBUF%d] WC_ERR(%d) CALC(%d) : IN(%d), SHORT H/V(%d, %d) LONG H/V(%d, %d)", otf_ch,
	       ibuf_err.wc_err, ibuf_err.calc_wc, ibuf_err.input_wc, ibuf_err.hsize_err_short,
	       ibuf_err.vsize_err_short, ibuf_err.hsize_err_long, ibuf_err.vsize_err_long);

	_ibuf_dump_dbg_state(base, otf_ch);
	_ibuf_dump_cap_valid(base, otf_ch);

	if (ibuf_err.overflow)
		return -EIO;

	return 0;
}

static void _csis_pdp_top_ibuf_dump(void __iomem *base, u32 type)
{
	void *cr_base;
	u32 cr_offset, ibuf_ch, lc;
	char name[20];

	for (ibuf_ch = 0; ibuf_ch < CSIS_IBUF_CH_NUM; ibuf_ch++) {
		cr_offset = CSIS_IBUF_CR_OFFSET * ibuf_ch;
		cr_base = base + cr_offset;

		snprintf(name, sizeof(name), "IBUF%d (0x%04X)", ibuf_ch, cr_offset);
		is_hw_dump_regs(cr_base, name, is_csis_ibuf_regs, CSIS_IBUF_REG_CNT, type);

		for (lc = 0; lc < CSIS_IBUF_LC_NUM; lc++) {
			snprintf(name, sizeof(name), "IBUF%d-LC%d", ibuf_ch, lc);
			is_hw_dump_regs(cr_base, name, is_csis_ibuf_lc_regs, CSIS_IBUF_LC_REG_CNT,
					type);

			cr_base += CSIS_IBUF_LC_CR_OFFSET;
		}
	}

	is_hw_dump_regs(base, "IBUF_CMN", is_csis_ibuf_cmn_regs, CSIS_IBUF_CMN_REG_CNT, type);
}

static void _csis_pdp_top_coutfifo_dump_state(void __iomem *base, u32 otf_ch)
{
	u32 val;
	u32 state, cnt_w, cnt_h, size_w, size_h, stall, fullness, int_status, hw_fcount;
	void __iomem *ibuf_base;
	void __iomem *cout_base;

	/* coutfifo size */
	val = is_hw_get_reg(base, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_COUTFIFO0_SIZE] + otf_ch);
	size_w =
		is_hw_get_field_value(val, &is_csis_pdp_top_fields[CSIS_PDP_TOP_F_COUTFIFOX_WIDTH]);
	size_h = is_hw_get_field_value(val,
				       &is_csis_pdp_top_fields[CSIS_PDP_TOP_F_COUTFIFOX_HEIGHT]);

	/* coutfifo states */
	cout_base = base + (otf_ch * CSIS_COUTFIFO_CR_OFFSET);

	state = is_hw_get_field(cout_base, &is_csis_coutfifo_regs[CSIS_COUTFIFO_R_STATUS],
				&is_csis_coutfifo_fields[CSIS_COUTFIFO_F_OP_STATE_MONITOR]);

	val = is_hw_get_reg(cout_base, &is_csis_coutfifo_regs[CSIS_COUTFIFO_R_INPUT_CNT]);
	cnt_w = is_hw_get_field_value(val, &is_csis_coutfifo_fields[CSIS_COUTFIFO_F_COL_CNT]);
	cnt_h = is_hw_get_field_value(val, &is_csis_coutfifo_fields[CSIS_COUTFIFO_F_ROW_CNT]);

	stall = is_hw_get_reg(cout_base, &is_csis_coutfifo_regs[CSIS_COUTFIFO_R_STALL_CNT]);
	fullness = is_hw_get_field(cout_base, &is_csis_coutfifo_regs[CSIS_COUTFIFO_R_FIFO_FULLNESS],
				   &is_csis_coutfifo_fields[CSIS_COUTFIFO_F_FIFO_FULLNESS]);
	int_status = is_hw_get_reg(cout_base, &is_csis_coutfifo_regs[CSIS_COUTFIFO_R_INT]);

	/* Clear coutfifo int status */
	is_hw_set_reg(cout_base, &is_csis_coutfifo_regs[CSIS_COUTFIFO_R_INT_CLEAR], int_status);

	if (int_status) {
		/* hw_fcount of IBUF */
		ibuf_base = base + (otf_ch * CSIS_IBUF_CR_OFFSET);
		hw_fcount =
			is_hw_get_field(ibuf_base, &is_csis_ibuf_regs[CSIS_IBUF_R_DEBUG_IN_CNT_A1],
					&is_csis_ibuf_fields[CSIS_IBUF_F_S2D__CNT_INF]);

		pr_err("[COUT%d][HF%d] int 0x%x state 0x%x cnt %dx%d(%dx%d) stall 0x%08x fullness 0x%x\n",
		       otf_ch, hw_fcount, int_status, state, cnt_w, cnt_h, size_w, size_h, stall,
		       fullness);
	} else {
		info("[DUMP][COUT%d] int 0x%x state 0x%x cnt %dx%d(%dx%d) stall 0x%08x fullness 0x%x\n",
		     otf_ch, int_status, state, cnt_w, cnt_h, size_w, size_h, stall, fullness);
	}
}

static void _csis_pdp_top_coutfifo_dump(void __iomem *base, u32 type)
{
	void *cr_base;
	u32 otf_ch, cr_offset;
	char name[20];

	for (otf_ch = 0; otf_ch < CSIS_COUTFIFO_CH_NUM; otf_ch++) {
		cr_offset = CSIS_COUTFIFO_CR_OFFSET * otf_ch;
		cr_base = base + cr_offset;

		snprintf(name, sizeof(name), "COUT%d (0x%04X)", otf_ch, cr_offset);
		is_hw_dump_regs(cr_base, name, is_csis_coutfifo_regs, CSIS_COUTFIFO_REG_CNT, type);
	}
}

static void _csis_pdp_top_bns_dump(void __iomem *base, u32 type)
{
	is_hw_dump_regs(base + CSIS_BNS_MUX_CR_OFFSET, "CSIS_BNS_MUX", is_csis_bns_mux_regs,
			CSIS_PDP_TOP_R_BNS_MUX_CNT, type);
	is_hw_dump_regs(base + CSIS_BNS_CR_OFFSET, "CSIS_BNS", is_csis_bns_regs, CSIS_BNS_REG_CNT,
			type);
}

static void _csis_pdp_top_mcb_dump(void __iomem *base, u32 type)
{
	is_hw_dump_regs(base + CSIS_MCB_MUX_CR_OFFSET, "CSIS_MCB_MUX", is_csis_mcb_mux_regs,
			CSIS_PDP_TOP_R_MCB_MUX_CNT, type);
	is_hw_dump_regs(base + CSIS_MCB0_CR_OFFSET, "CSIS_MCB0", is_csis_mcb0_regs,
			CSIS_MCB0_REG_CNT, type);
	is_hw_dump_regs(base + CSIS_MCB1_CR_OFFSET, "CSIS_MCB1", is_csis_mcb1_regs,
			CSIS_MCB1_REG_CNT, type);
}

void csis_pdp_top_frame_id_en(struct is_device_csi *csi, struct is_fid_loc *fid_loc)
{
	struct pablo_camif_csis_pdp_top *top = csi->top;
	struct pablo_camif_otf_info *otf_info = &csi->otf_info;
	u32 val, reg_id;

	if (!top) {
		err("CSIS%d doesn't have top regs.\n", otf_info->csi_ch);
		return;
	}

	reg_id = CSIS_PDP_TOP_R_CSIS0_FRAME_ID_EN + otf_info->csi_ch;

	if (csi->f_id_dec) {
		if (!fid_loc->valid) {
			fid_loc->byte = 27;
			fid_loc->line = 0;
			warn("fid_loc is NOT properly set.\n");
		}

		val = is_hw_get_reg(top->regs, &is_csis_pdp_top_regs[reg_id]);
		val = is_hw_set_field_value(val,
			&is_csis_pdp_top_fields[CSIS_PDP_TOP_F_CSISX_FID_LOC_BYTE], fid_loc->byte);
		val = is_hw_set_field_value(val,
			&is_csis_pdp_top_fields[CSIS_PDP_TOP_F_CSISX_FID_LOC_LINE], fid_loc->line);
		val = is_hw_set_field_value(
			val, &is_csis_pdp_top_fields[CSIS_PDP_TOP_F_CSISX_FRAME_ID_EN_CSIS], 1);

		info("CSIS%d_FRAME_ID_EN:byte %d line %d\n", otf_info->csi_ch, fid_loc->byte,
			fid_loc->line);
	} else {
		val = 0;
	}

	is_hw_set_reg(top->regs, &is_csis_pdp_top_regs[reg_id], val);
}

u32 csis_pdp_top_get_frame_id_en(void __iomem *base_addr, struct is_device_csi *csi)
{
	return is_hw_get_reg(base_addr,
		&is_csis_pdp_top_regs[CSIS_PDP_TOP_R_CSIS0_FRAME_ID_EN + csi->otf_info.csi_ch]);
}

void csis_pdp_top_qch_cfg(void __iomem *base_reg, bool on)
{
	u32 val;

	val = 0;
	val = is_hw_set_field_value(val, &is_csis_pdp_top_fields[CSIS_PDP_TOP_F_QACTIVE_ON], on);
	val = is_hw_set_field_value(val, &is_csis_pdp_top_fields[CSIS_PDP_TOP_F_IP_PROCESSING], 1);
	is_hw_set_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_CSIS_CTRL], val);

	/* sw_reset */
	info("CSIS_PDP_TOP sw_reset\n");
	is_hw_set_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_SW_RESET_CORE],
		CSIS_TOP_SW_RESET_MASK);

	is_hw_set_field(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_MISC],
		&is_csis_pdp_top_fields[CSIS_PDP_TOP_F_DBG_ON], 1);
}

void csis_pdp_top_irq_msk(void __iomem *base_reg, bool on)
{
	const struct is_field *field = is_csis_pdp_top_fields;
	u32 val, msk;

	msk = on ? CSIS_TOP_IBUF_INTR_EN_MASK : 0;

	is_hw_set_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_CSIS_TOP_INT_ENABLE], msk);

	if (!IS_ENABLED(CONFIG_IBUF_ERR_INTR_AUTO_RESET)) {
		val = is_hw_get_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_MISC]);
		val = is_hw_set_field_value(
			val, &field[CSIS_PDP_TOP_F_IBUF_ERR_INTR_CLR_SW_CTRL_EN], 1);
		val = is_hw_set_field_value(
			val, &field[CSIS_PDP_TOP_F_IBUF_ERR_MODULE_SWRESET_AUTO_EN], 1);
		is_hw_set_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_MISC],
			val); /* bring up guide */
	}
}

void csis_pdp_top_s_link_vc_list(
	int *link_vc_list, u32 *mux_val_base, u32 max_vc_num, u32 otf_out_id)
{
	u32 lc, start_vc, end_vc;

	lc = start_vc = end_vc = 0;

	if (max_vc_num <= CSIS_OTF_CH_LC_NUM || otf_out_id == CSI_OTF_OUT_SINGLE) {
		*mux_val_base = CSIS_IBUF_MUX_TYPE0;
		start_vc = 0;
		end_vc = 5;
	} else if (otf_out_id == CSI_OTF_OUT_SHORT) {
		*mux_val_base = CSIS_IBUF_MUX_TYPE1;
		start_vc = 6;
		end_vc = 9;
	}

	while (start_vc <= end_vc)
		link_vc_list[lc++] = start_vc++;
}

void csis_pdp_top_s_otf_out_mux(
	void __iomem *regs, u32 csi_ch, u32 otf_ch, u32 img_vc, u32 mux_val_base, bool en)
{
	u32 mux_val;

	if (en)
		mux_val = _csis_ibuf_get_mux_val(mux_val_base, csi_ch);
	else
		mux_val = 0x3f; /* reset value */

	info("CSI%d -> OTF%d [%s] %s\n", csi_ch, otf_ch,
		(mux_val_base == CSIS_IBUF_MUX_TYPE0) ? "VC0-5" : "VC6-9", en ? "ON" : "OFF");

	is_hw_set_field(regs, &is_csis_ibuf_cmn_regs[CSIS_IBUF_CMN_R_MUX0 + otf_ch],
			&is_csis_ibuf_fields[CSIS_IBUF_F_GLUEMUX_IBUF_MUX_SELX], mux_val);
}

void csis_pdp_top_s_otf_lc(void __iomem *regs, u32 otf_ch, u32 *lc, bool byrp_otf_en)
{
	bool img_otf_out = false;
	u32 cr_offset = otf_ch * CSIS_IBUF_CR_OFFSET;
	u32 img_lc = lc[CAMIF_VC_IMG];
	u32 val = is_hw_get_reg(regs + cr_offset,
				&is_csis_ibuf_regs[CSIS_IBUF_R_INPUT_CONFIG_CNTL_0]);

	/* IMG LC */
	is_hw_set_field(regs, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_OTF_IMG_SEL],
		&is_csis_pdp_top_fields[CSIS_PDP_TOP_F_OTF0_IMG_VC_SELECT + otf_ch], img_lc);
	val = is_hw_set_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_DEBUG_LOCH_A], img_lc);

	if (lc[CAMIF_VC_IMG] < CSIS_OTF_CH_LC_NUM) {
		info("OTF%d -> IMG_LC%d\n", otf_ch, img_lc);
		img_otf_out = true;
	}

	if (lc[CAMIF_VC_HPD] < CSIS_OTF_CH_LC_NUM)
		val = is_hw_set_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_DEBUG_LOCH_B],
					    lc[CAMIF_VC_HPD]);

	val = is_hw_set_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_DEBUG_ON], img_otf_out);
	val = is_hw_set_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D_CAPTURE_ON],
				    img_otf_out);
	is_hw_set_reg(regs + cr_offset, &is_csis_ibuf_regs[CSIS_IBUF_R_INPUT_CONFIG_CNTL_0], val);
}

void csi_pdp_top_dump(void __iomem *base_reg, u32 type)
{
	u32 val;

	val = is_hw_get_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_VERSION_ID]);

	info("[DUMP] v%02u.%02u.%02u ======================================\n", (val >> 24) & 0xff,
	     (val >> 16) & 0xff, val & 0xffff);

	_csis_pdp_top_dump_dbg_state(base_reg);
	_csis_pdp_top_dump(base_reg, type);
	_csis_pdp_top_ibuf_dump(base_reg, type);
	_csis_pdp_top_mcb_dump(base_reg, type);
	_csis_pdp_top_bns_dump(base_reg, type);
	_csis_pdp_top_coutfifo_dump(base_reg, type);

	info("[DUMP] =================================================\n");
}

static bool _get_ibuf_lc_en(u32 otf_lc[CAMIF_VC_ID_NUM], u32 lc)
{
	u32 i;

	for (i = 0; i < CAMIF_VC_ID_NUM; i++) {
		if (otf_lc[i] == lc)
			return true;
	}

	return false;
}

static u32 _get_ibuf_bitmode(u32 hwformat)
{
	u32 bitmode;

	switch (hwformat) {
	case HW_FORMAT_RAW8:
	case HW_FORMAT_EMBEDDED_8BIT:
		bitmode = IBUF_BITMODE_8BIT;
		break;
	case HW_FORMAT_RAW10:
		bitmode = IBUF_BITMODE_10BIT;
		break;
	case HW_FORMAT_RAW12:
		bitmode = IBUF_BITMODE_12BIT;
		break;
	case HW_FORMAT_RAW14:
		bitmode = IBUF_BITMODE_14BIT;
		break;
	default:
		bitmode = IBUF_BITMODE_MAX;
		break;
	}

	return bitmode;
}

void csis_pdp_top_set_ibuf(void __iomem *base_reg, struct pablo_camif_otf_info *otf_info,
			   u32 otf_out_id, struct is_sensor_cfg *sensor_cfg, bool csi_potf)
{
	u32 val, cr_offset;
	u32 otf_ch = otf_info->otf_out_ch[otf_out_id];
	u32 width, height, bit_mode, lc;
	int link_vc;
	bool potf, user_emb, lc_en;
	u32 ibuf_enable = 0;

	cr_offset = otf_ch * CSIS_IBUF_CR_OFFSET;
	is_hw_set_field(base_reg + cr_offset, &is_csis_ibuf_regs[CSIS_IBUF_R_INPUT_CONFIG_CNTL_0],
			&is_csis_ibuf_fields[CSIS_IBUF_F_S2D_STUCK_DETECT], 0); /* bring up guide */

	for (lc = 0; lc < CSIS_IBUF_LC_NUM; lc++) {
		cr_offset = (otf_ch * CSIS_IBUF_CR_OFFSET) + (lc * CSIS_IBUF_LC_CR_OFFSET);

		/**
		 * Disable IBUF err_check function by default.
		 * The reset value is 1(== enable).
		 */
		is_hw_set_field(base_reg + cr_offset,
				&is_csis_ibuf_lc_regs[CSIS_IBUF_R_INPUT_CONFIG_LCX_1],
				&is_csis_ibuf_fields[CSIS_IBUF_F_S2D__ERR_CHECK_ON_LCX], 0);

		link_vc = otf_info->link_vc_list[otf_out_id][lc];
		if (link_vc < 0)
			continue;

		cr_offset = (otf_ch * CSIS_IBUF_CR_OFFSET) + (lc * CSIS_IBUF_LC_CR_OFFSET);

		width = sensor_cfg->input[link_vc].width;
		height = sensor_cfg->input[link_vc].height;
		potf = (csi_potf || CHECK_POTF_EN(sensor_cfg->input[link_vc].extformat));
		user_emb = (potf && (sensor_cfg->input[link_vc].data == DATA_EMB));
		lc_en = true;

		bit_mode = _get_ibuf_bitmode(sensor_cfg->input[link_vc].hwformat);
		if (bit_mode >= IBUF_BITMODE_MAX) {
			lc_en = false;
			warn("[IBUF%d][VC%d-LC%d] Invalid data format 0x%x", otf_ch, link_vc, lc,
			     sensor_cfg->input[link_vc].hwformat);
			bit_mode = is_hw_get_field(
				base_reg + cr_offset,
				&is_csis_ibuf_lc_regs[CSIS_IBUF_R_INPUT_CONFIG_LCX_1],
				&is_csis_ibuf_fields[CSIS_IBUF_F_BITMODE_LCX]);
		}

		if (lc_en)
			ibuf_enable |= (1 << lc);
		else
			ibuf_enable &= ~(1 << lc);

		lc_en = lc_en && _get_ibuf_lc_en(otf_info->otf_lc[otf_out_id], lc);
		info("[CSI%d][IBUF%d][LC%d] %s\n", otf_info->csi_ch,
			otf_info->otf_out_ch[otf_out_id], lc, lc_en ? "ON" : "OFF");

		val = 0;
		val = is_hw_set_field_value(
			val, &is_csis_ibuf_fields[CSIS_IBUF_F_WIDTH_LCX], width);
		val = is_hw_set_field_value(
			val, &is_csis_ibuf_fields[CSIS_IBUF_F_HEIGHT_LCX], height);
		is_hw_set_reg(base_reg + cr_offset,
			      &is_csis_ibuf_lc_regs[CSIS_IBUF_R_INPUT_CONFIG_LCX_0], val);

		val = 0;
		val = is_hw_set_field_value(
			val, &is_csis_ibuf_fields[CSIS_IBUF_F_OTF_EN_LCX], !potf);
		val = is_hw_set_field_value(
			val, &is_csis_ibuf_fields[CSIS_IBUF_F_BITMODE_LCX], bit_mode);
		val = is_hw_set_field_value(
			val, &is_csis_ibuf_fields[CSIS_IBUF_F_USER_EMB_LCX], user_emb);
		val = is_hw_set_field_value(
			val, &is_csis_ibuf_fields[CSIS_IBUF_F_OUT_BITMODE_LCX], bit_mode);

		if (IS_ENABLED(CONFIG_IBUF_ERR_CHECK_ON))
			val = is_hw_set_field_value(
				val, &is_csis_ibuf_fields[CSIS_IBUF_F_S2D__ERR_CHECK_ON_LCX],
				lc_en);

		is_hw_set_reg(base_reg + cr_offset,
			      &is_csis_ibuf_lc_regs[CSIS_IBUF_R_INPUT_CONFIG_LCX_1], val);
	}

	is_hw_set_field(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_VC_CTRL_0],
		&is_csis_pdp_top_fields[CSIS_PDP_TOP_F_IBUF0 + otf_ch], ibuf_enable);
}
KUNIT_EXPORT_SYMBOL(csis_pdp_top_set_ibuf);

static u32 get_ibuf_ptrn_gen_pd_ratio(u32 img_width, u32 img_height, u32 pd_width, u32 pd_height)
{
	u32 i, div;

	for (i = PD_RATIO_1_TO_2; i < PD_RATIO_NUM; i++) {
		div = pd_ratio_div[i];
		if (((pd_width * div) == img_width) && ((pd_height * div) == img_height))
			break;
	}

	return i;
}

static void get_ibuf_ptrn_gen_vhd_blank(
	u32 width, u32 height, u32 fps, u32 clk, u32 *vblank, u32 *hblank, u32 *dblank)
{
	const struct is_field *h2h_field = &is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_H2H_BLANK];
	const struct is_field *d2d_field = &is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_D2D_BLANK];
	const u32 dvalid = 8; /* 8 cycle fixed */
	u32 hvalid, vvalid, line_length, frame_length; /* unit: cycle */
	u32 tmp_dblank, tmp_hblank; /* unit: cycle */
	u32 vvalid_mul;

	if (fps <= 30)
		vvalid_mul = 2;
	else if (fps <= 60)
		vvalid_mul = 3;
	else
		vvalid_mul = 5;

	frame_length = (clk * 1000 * 1000) / fps;
	hvalid = ALIGN(width, 8) / 8; /* 8ppc */
	vvalid = frame_length * vvalid_mul / 6;

	line_length = vvalid / height;

	if (hvalid >= line_length) {
		tmp_dblank = 0;
		tmp_hblank = 16; /* minimum value */
	} else if ((line_length - hvalid) >> h2h_field->bit_width) {
		tmp_hblank = GENMASK(h2h_field->bit_width - 1, 0); /* maximum value */
		tmp_dblank = (line_length - hvalid - tmp_hblank) / (width / 8); /* 8ppc */
		if (tmp_dblank >> d2d_field->bit_width)
			tmp_dblank = GENMASK(d2d_field->bit_width - 1, 0); /* maximum value */
	} else {
		tmp_dblank = 0;
		tmp_hblank = ZERO_IF_NEG(line_length - hvalid);
	}

	*vblank = ZERO_IF_NEG(frame_length - vvalid);
	*hblank = tmp_hblank;
	*dblank = tmp_dblank;

	info("[IBUF-PTR_GEN] V(%d/%d) H(%d/%d) D(%d/%d)\n", vvalid, *vblank, hvalid, *hblank,
		dvalid, *dblank);
}

void csis_pdp_top_enable_ibuf_ptrn_gen(void __iomem *base_reg, struct is_sensor_cfg *sensor_cfg,
				       struct pablo_camif_otf_info *otf_info, u32 clk, u32 fps,
				       bool on)
{
	u32 val;
	u32 width = sensor_cfg->input[CSI_VIRTUAL_CH_0].width;
	u32 height = sensor_cfg->input[CSI_VIRTUAL_CH_0].height;
	u32 hwformat = sensor_cfg->input[CSI_VIRTUAL_CH_0].hwformat;
	u32 pd_width = sensor_cfg->input[CSI_VIRTUAL_CH_1].width;
	u32 pd_height = sensor_cfg->input[CSI_VIRTUAL_CH_1].height;
	u32 otf_ch = otf_info->otf_out_ch[CSI_OTF_OUT_SINGLE];
	u32 dblank = 0, hblank = 256, vblank = 512;
	u32 bitmode, pd_ratio;

	base_reg += otf_ch * CSIS_IBUF_CR_OFFSET;

	bitmode = _get_ibuf_bitmode(hwformat);
	if (bitmode >= IBUF_BITMODE_MAX) {
		warn("IBUF%d][VC0-LC0] Invalid data format 0x%x", otf_ch, hwformat);
		bitmode = IBUF_BITMODE_10BIT;
	}

	/* Pattern_Gen configuration */
	val = 0;
	val = is_hw_set_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_FRAME_CNT], 0);
	val = is_hw_set_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_SENSOR_SYNC], 0);
	val = is_hw_set_field_value(
		val, &is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_DATA_TYPE], 3); /* color bar */
	val = is_hw_set_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_BITMODE], bitmode);
	is_hw_set_reg(base_reg, &is_csis_ibuf_regs[CSIS_IBUF_R_PTRN_CONFIG_1], val);

	/* PD configuration */
	val = 0;
	pd_ratio = get_ibuf_ptrn_gen_pd_ratio(width, height, pd_width, pd_height);
	if (pd_ratio < PD_RATIO_NUM) {
		val = is_hw_set_field_value(
			val, &is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_PD_H], pd_ratio);
		val = is_hw_set_field_value(
			val, &is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_PD_V], pd_ratio);
		val = is_hw_set_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_PD_ON], 1);
	} else {
		val = is_hw_set_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_PD_ON], 0);
	}

	is_hw_set_reg(base_reg, &is_csis_ibuf_regs[CSIS_IBUF_R_PTRN_CONFIG_2], val);

	/* IMG configuration */
	val = 0;
	val = is_hw_set_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_WIDTH], width);
	val = is_hw_set_field_value(val, &is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_HEIGHT], height);
	is_hw_set_reg(base_reg, &is_csis_ibuf_regs[CSIS_IBUF_R_PTRN_CONFIG_3], val);

	if (!clk)
		clk = 533;

	/* VHD blank configuration */
	if (on)
		get_ibuf_ptrn_gen_vhd_blank(width, height, fps, clk, &vblank, &hblank, &dblank);

	is_hw_set_field(base_reg, &is_csis_ibuf_regs[CSIS_IBUF_R_PTRN_CONFIG_4],
			&is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_D2D_BLANK], dblank);
	is_hw_set_field(base_reg, &is_csis_ibuf_regs[CSIS_IBUF_R_PTRN_CONFIG_4],
			&is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_H2H_BLANK], hblank);
	is_hw_set_field(base_reg, &is_csis_ibuf_regs[CSIS_IBUF_R_PTRN_CONFIG_5],
			&is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_V2V_BLANK], vblank);

	is_hw_set_field(base_reg, &is_csis_ibuf_regs[CSIS_IBUF_R_PTRN_CONFIG_0],
			&is_csis_ibuf_fields[CSIS_IBUF_F_PTRN_GEN_ON], on);

	info("[IBUF%d] %s Pattern Generator (%dx%d@%d, %dMHz) pd_ratio(%d)\n", otf_ch,
		on ? "Enable" : "Disable", width, height, fps, clk, pd_ratio);
}
KUNIT_EXPORT_SYMBOL(csis_pdp_top_enable_ibuf_ptrn_gen);

int csis_pdp_top_irq_src(void __iomem *base_reg)
{
	int ret = 0;
	unsigned long src;
	u32 ibuf_ch;
	bool err = false;

	src = is_hw_get_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_CSIS_TOP_INTR_SOURCE]);

	for (ibuf_ch = 0; ibuf_ch < CSIS_IBUF_CH_NUM; ibuf_ch++) {
		if (test_bit(INTR_CSIS_TOP_IBUF_CH0_ERR_INT + ibuf_ch, &src)) {
			ret = _csis_pdp_top_ibuf_dump_state(base_reg, ibuf_ch);
			_csis_pdp_top_coutfifo_dump_state(base_reg, ibuf_ch);
			err = true;
		}

		if (test_bit(INTR_CSIS_TOP_COUTFIFO0_INT + ibuf_ch, &src)) {
			_csis_pdp_top_coutfifo_dump_state(base_reg, ibuf_ch);
			err = true;
		}
	}

	if (err)
		_csis_pdp_top_dump_dbg_state(base_reg);

	if (!IS_ENABLED(CONFIG_IBUF_ERR_INTR_AUTO_RESET))
		is_hw_set_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_CSIS_TOP_INTR_CLR],
			      src);

	return ret;
}

int csis_pdp_top_nfi_en(struct is_device_csi *csi, bool en, struct is_fid_loc *fid_loc)
{
	struct pablo_camif_csis_pdp_top *top = csi->top;
	struct pablo_camif_otf_info *otf_info = &csi->otf_info;
	u32 val = 0, delay = NFI_1_FRAME_DELAY;
	u32 fcount, hw_fcount;

	if (!top) {
		err("CSIS%d doesn't have top regs.", otf_info->csi_ch);
		return -EINVAL;
	}

	fcount = atomic_read(&csi->fcount);
	hw_fcount = is_hw_get_field(
		top->regs,
		&is_csis_pdp_top_regs[CSIS_PDP_TOP_R_DBG_FRAME_CNT_CSIS0 + otf_info->csi_ch],
		&is_csis_pdp_top_fields[CSIS_PDP_TOP_F_FRAME_CNT_FOR_CSISX]);

	if (!en) {
		is_hw_set_reg(top->regs,
			&is_csis_pdp_top_regs[CSIS_PDP_TOP_R_CSIS0_NFI_EN + otf_info->csi_ch], 0);
		is_hw_set_reg(top->regs, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_SW_RESET_CORE],
			      CSIS_TOP_NFI_RESET_MASK);
		mcinfo("[NFI][F%d][HF%d] OFF\n", csi, fcount, hw_fcount);
		return 0;
	}

	if (!fid_loc || !fid_loc->valid) {
		warn("fid_loc is NOT properly set.");
		return -EINVAL;
	}

	mcinfo("[NFI][F%d][HF%d] ON FID:byte %d line %d, NFI:byte %d line %d\n", csi, fcount,
	       hw_fcount, fid_loc->byte, fid_loc->line, fid_loc->nfi_byte, fid_loc->nfi_line);

	is_hw_set_field(top->regs, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_NFI_OVERR_CNT],
			&is_csis_pdp_top_fields[CSIS_PDP_TOP_F_NFI_ONE_FRAME_DELAY_ON], delay);

	val = is_hw_set_field_value(
		val, &is_csis_pdp_top_fields[CSIS_PDP_TOP_F_CSISX_FID_LOC_BYTE], fid_loc->byte);
	val = is_hw_set_field_value(
		val, &is_csis_pdp_top_fields[CSIS_PDP_TOP_F_CSISX_FID_LOC_LINE], fid_loc->line);
	is_hw_set_reg(top->regs,
		&is_csis_pdp_top_regs[CSIS_PDP_TOP_R_CSIS0_FRAME_ID_EN + otf_info->csi_ch], val);

	val = is_hw_set_field_value(
		val, &is_csis_pdp_top_fields[CSIS_PDP_TOP_F_CSISX_NFI_LOC_BYTE], fid_loc->nfi_byte);
	val = is_hw_set_field_value(
		val, &is_csis_pdp_top_fields[CSIS_PDP_TOP_F_CSISX_NFI_LOC_LINE], fid_loc->nfi_line);
	val = is_hw_set_field_value(
		val, &is_csis_pdp_top_fields[CSIS_PDP_TOP_F_CSISX_NFI_EN_CSIS], en);
	is_hw_set_reg(top->regs,
		&is_csis_pdp_top_regs[CSIS_PDP_TOP_R_CSIS0_NFI_EN + otf_info->csi_ch], val);

	return 0;
}

void csis_pdp_top_nfi_sw_trigger(struct is_device_csi *csi)
{
	struct pablo_camif_csis_pdp_top *top = csi->top;
	struct pablo_camif_otf_info *otf_info = &csi->otf_info;
	u32 val;

	if (!top) {
		err("CSIS%d doesn't have top regs.", otf_info->csi_ch);
		return;
	}

	val = 1 << otf_info->csi_ch;
	info("CSIS%d NFI SW Trigger", otf_info->csi_ch);

	is_hw_set_field(top->regs, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_NFI_CTRL_0],
		&is_csis_pdp_top_fields[CSIS_PDP_TOP_F_SW_TRIGGER], val);
}

static DEFINE_MUTEX(lock_nfi_irq_msk);
void csis_pdp_top_nfi_irq_msk(void __iomem *base_reg, u32 csi_ch, bool on)
{
	u64 l_msk, u_msk, concat_msk, ch_msk;

	mutex_lock(&lock_nfi_irq_msk);
	l_msk = is_hw_get_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_NFI_INT_ENABLE_0]);
	u_msk = is_hw_get_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_NFI_INT_ENABLE_1]);

	concat_msk = l_msk | (u_msk << 32);
	ch_msk = CSIS_NFI_INTR_EN_MASK << (csi_ch * INTR_NFI_MAX);

	if (on)
		concat_msk |= ch_msk;
	else
		concat_msk &= ~ch_msk;

	l_msk = concat_msk & 0xFFFFFFFF;
	u_msk = (concat_msk >> 32) & 0xFFFFFFFF;

	is_hw_set_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_NFI_INT_ENABLE_0], l_msk);
	is_hw_set_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_NFI_INT_ENABLE_1], u_msk);
	mutex_unlock(&lock_nfi_irq_msk);
}

void csis_pdp_top_nfi_irq_src(void __iomem *base_reg, ulong *str, ulong *end)
{
	u64 l_src, u_src, concat_src;
	u32 ch, ch_src, delay;

	l_src = is_hw_get_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_NFI_INT_SOURCE_0]);
	u_src = is_hw_get_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_NFI_INT_SOURCE_1]);
	delay = is_hw_get_field(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_NFI_OVERR_CNT],
				&is_csis_pdp_top_fields[CSIS_PDP_TOP_F_NFI_ONE_FRAME_DELAY_ON]);

	/* clear */
	is_hw_set_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_NFI_INTR0_CLR], l_src);
	is_hw_set_reg(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_NFI_INTR1_CLR], u_src);

	concat_src = l_src | (u_src << 32);

	for (ch = 0; ch < CSI_ID_MAX; ch++) {
		ch_src = (concat_src >> (ch * INTR_NFI_MAX)) & 0x7F;

		if ((ch_src & BIT(INTR_NFI_1ST_FRAME_END)) && delay == NFI_2_FRAME_DELAY)
			dbg("[NFI] CSI%d %s", ch, nfi_int_str[INTR_NFI_1ST_FRAME_END]);

		if ((ch_src & BIT(INTR_NFI_1ST_FRAME_STR)) && delay == NFI_2_FRAME_DELAY)
			dbg("[NFI] CSI%d %s", ch, nfi_int_str[INTR_NFI_1ST_FRAME_STR]);

		if (ch_src & BIT(INTR_NFI_2ND_FRAME_STR)) {
			u32 reg_id, hw_fcount, frame_id, nfi_id;

			dbg("[NFI] CSI%d %s", ch, nfi_int_str[INTR_NFI_2ND_FRAME_STR]);
			set_bit(ch, str);

			reg_id = CSIS_PDP_TOP_R_DBG_FRAME_CNT_CSIS0 + ch;
			hw_fcount = is_hw_get_field(
				base_reg, &is_csis_pdp_top_regs[reg_id],
				&is_csis_pdp_top_fields[CSIS_PDP_TOP_F_FRAME_CNT_FOR_CSISX]);
			reg_id = CSIS_PDP_TOP_R_CSIS0_NFI_FID + ch;
			frame_id = is_hw_get_field(
				base_reg, &is_csis_pdp_top_regs[reg_id],
				&is_csis_pdp_top_fields[CSIS_PDP_TOP_F_CSISX_NFI_FRAME_ID_INFO]);
			reg_id = CSIS_PDP_TOP_R_CSIS0_NFI_ID + ch;
			nfi_id = is_hw_get_field(
				base_reg, &is_csis_pdp_top_regs[reg_id],
				&is_csis_pdp_top_fields[CSIS_PDP_TOP_F_CSISX_NFI_ID_INFO]);

			info("[NFI][CSI%d][HF%d] FID %d NFI_ID %d", ch, hw_fcount, frame_id,
			     nfi_id);
		}

		if (ch_src & BIT(INTR_NFI_2ND_FRAME_END)) {
			dbg("[NFI] CSI%d %s", ch, nfi_int_str[INTR_NFI_2ND_FRAME_END]);
			set_bit(ch, end);
		}
	}
}

/* MCB MUX API */
static void set_mcb_mux(void __iomem *reg, u32 otf_ch, u32 mcb_id, bool en)
{
	u32 reg_id, field_id, val;

	if (otf_ch >= CSIS_IBUF_CH_NUM) {
		err("[MCB] Invalid otf_ch %d", otf_ch);
		return;
	}

	if (mcb_id >= CSIS_MCB_NUM) {
		err("[MCB] Invalid mcb_id %d", mcb_id);
		return;
	}

	/* OUT_MUX */
	if (en)
		val = mcb_id ? 3 : 0;
	else
		val = CSIS_IBUF_CH_NUM + otf_ch;

	reg_id = CSIS_PDP_TOP_R_MCB_OUT_MUX0 + otf_ch;
	field_id = CSIS_PDP_TOP_F_MCB_OUTPUT_MUX_SEL_0 + otf_ch;
	is_hw_set_field(reg, &is_csis_mcb_mux_regs[reg_id], &is_csis_mcb_mux_fields[field_id], val);

	/* IN_MUX */
	if (en)
		val = mcb_id ? 1 : 0;
	else
		val = CSIS_IBUF_CH_NUM + otf_ch;
	reg_id = CSIS_PDP_TOP_R_MCB_SWITCHER0 + otf_ch;
	field_id = CSIS_PDP_TOP_F_MCB_SWITCHER_SEL_0 + otf_ch;
	is_hw_set_field(reg, &is_csis_bns_mux_regs[reg_id], &is_csis_bns_mux_fields[field_id], val);
}

static inline bool check_mcb_enable(u32 mcb_mode)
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

/* MCB0 APIs */
static inline enum bmcb_mode get_bmcb_mode(u32 mcb_mode)
{
	switch (mcb_mode) {
	case MCB_MODE_TETRA:
		return BMCB_MODE_TETRA;
	case MCB_MODE_NONA:
		return BMCB_MODE_NONA;
	case MCB_MODE_HEXADECA:
		return BMCB_MODE_HEXADECA;
	default: /* BYPASS */
		return BMCB_MODE_BYPASS;
	}
}

static void set_mcb0_bittage(void __iomem *reg, u32 hwformat)
{
	u32 val, bittage;

	switch (hwformat) {
	case HW_FORMAT_RAW8:
		bittage = 0;
		break;
	case HW_FORMAT_RAW10:
		bittage = 1;
		break;
	case HW_FORMAT_RAW12:
		bittage = 2;
		break;
	case HW_FORMAT_RAW14:
		bittage = 3;
		break;
	default:
		err("Invalid hwformat 0x%x", hwformat);
		return;
	}

	val = is_hw_get_reg(reg, &is_csis_mcb0_regs[CSIS_MCB0_R_CTRL]);
	val = is_hw_set_field_value(val, &is_csis_mcb0_fields[CSIS_MCB0_F_IBITMODE], bittage);
	val = is_hw_set_field_value(val, &is_csis_mcb0_fields[CSIS_MCB0_F_OBITMODE], bittage);
	is_hw_set_reg(reg, &is_csis_mcb0_regs[CSIS_MCB0_R_CTRL], val);
}

static void set_mcb0_size(void __iomem *reg, u32 mcb_mode, u32 w_in, u32 h_in)
{
	u32 val, w_out, h_out;

	switch (mcb_mode) {
	case MCB_MODE_TETRA:
		w_out = w_in / 2;
		h_out = h_in / 2;
		break;
	case MCB_MODE_NONA:
		w_out = w_in / 3;
		h_out = h_in / 3;
		break;
	case MCB_MODE_HEXADECA:
		w_out = w_in / 4;
		h_out = h_in / 4;
		break;
	default: /* BYPASS */
		w_out = w_in;
		h_out = h_in;
		break;
	}

	is_hw_set_field(reg, &is_csis_mcb0_regs[CSIS_MCB0_R_CTRL],
			&is_csis_mcb0_fields[CSIS_MCB0_F_INPUT_WIDTH], w_in);
	is_hw_set_field(reg, &is_csis_mcb0_regs[CSIS_MCB0_R_OUT_WIDTH],
			&is_csis_mcb0_fields[CSIS_MCB0_F_OUTPUT_WIDTH], w_out);

	val = 0;
	val = is_hw_set_field_value(val, &is_csis_mcb0_fields[CSIS_MCB0_F_INPUT_HEIGHT], h_in);
	val = is_hw_set_field_value(val, &is_csis_mcb0_fields[CSIS_MCB0_F_OUTPUT_HEIGHT], h_out);
	is_hw_set_reg(reg, &is_csis_mcb0_regs[CSIS_MCB0_R_HEIGHT], val);

	info("[MCB0] %dx%d -> %dx%d mode %d\n", w_in, h_in, w_out, h_out, mcb_mode);
}

static void csis_pdp_top_s_mcb0_cfg(void __iomem *reg, void __iomem *mux_reg,
				    struct is_sensor_cfg *sensor_cfg, u32 otf_ch, bool en)
{
	u32 mcb_mode = sensor_cfg->mcb_mode;
	struct is_vci_config *img_in = &sensor_cfg->input[CSI_VIRTUAL_CH_0];

	en &= check_mcb_enable(mcb_mode);
	if (!en) {
		is_hw_set_field(reg, &is_csis_mcb0_regs[CSIS_MCB0_R_CTRL],
				&is_csis_mcb0_fields[CSIS_MCB0_F_BYPASS], 1);
		is_hw_set_field(reg, &is_csis_mcb0_regs[CSIS_MCB0_R_CTRL],
				&is_csis_mcb0_fields[CSIS_MCB0_F_BINNINGMODE],
				get_bmcb_mode(mcb_mode));

		set_mcb_mux(mux_reg, otf_ch, 0, false);

		return;
	}

	set_mcb0_bittage(reg, img_in->hwformat);
	set_mcb0_size(reg, mcb_mode, img_in->width, img_in->height);
	set_mcb_mux(mux_reg, otf_ch, 0, true);

	/*
	 * TODO: This setting is only for TETRA mode.
	 * Additional settings related to MCB mode will be updated in a future release.
	 */
	is_hw_set_reg(reg, &is_csis_mcb0_regs[CSIS_MCB0_R_GROUP_0], 0x00110011);

	is_hw_set_field(reg, &is_csis_mcb0_regs[CSIS_MCB0_R_CTRL],
			&is_csis_mcb0_fields[CSIS_MCB0_F_BINNINGMODE], get_bmcb_mode(mcb_mode));

	/* Set bypass */
	is_hw_set_field(reg, &is_csis_mcb0_regs[CSIS_MCB0_R_CTRL],
			&is_csis_mcb0_fields[CSIS_MCB0_F_BYPASS], 0);
}

/* MCB1 APIs */
static void set_mcb1_bittage(void __iomem *reg, u32 hwformat)
{
	u32 val, bittage;

	switch (hwformat) {
	case HW_FORMAT_RAW8:
		bittage = 0;
		break;
	case HW_FORMAT_RAW10:
		bittage = 1;
		break;
	case HW_FORMAT_RAW12:
		bittage = 2;
		break;
	case HW_FORMAT_RAW14:
		bittage = 3;
		break;
	default:
		err("Invalid bittage");
		return;
	}

	val = is_hw_get_reg(reg, &is_csis_mcb1_regs[CSIS_MCB1_R_CTRL]);
	val = is_hw_set_field_value(val, &is_csis_mcb1_fields[CSIS_MCB1_F_IBITMODE], bittage);
	val = is_hw_set_field_value(val, &is_csis_mcb1_fields[CSIS_MCB1_F_OBITMODE], bittage);
	is_hw_set_reg(reg, &is_csis_mcb1_regs[CSIS_MCB1_R_CTRL], val);
}

static void set_mcb1_size(void __iomem *reg, u32 mcb_mode, u32 w_in, u32 h_in)
{
	u32 val, w_out, h_out;

	switch (mcb_mode) {
	case MCB_MODE_TETRA:
		w_out = w_in / 2;
		h_out = h_in / 2;
		break;
	case MCB_MODE_NONA:
		w_out = w_in / 3;
		h_out = h_in / 3;
		break;
	case MCB_MODE_HEXADECA:
		w_out = w_in / 4;
		h_out = h_in / 4;
		break;
	default: /* BYPASS */
		w_out = w_in;
		h_out = h_in;
		break;
	}

	is_hw_set_field(reg, &is_csis_mcb1_regs[CSIS_MCB1_R_CTRL],
			&is_csis_mcb1_fields[CSIS_MCB1_F_INPUT_WIDTH], w_in);
	is_hw_set_field(reg, &is_csis_mcb1_regs[CSIS_MCB1_R_OUTPUT_WIDTH],
			&is_csis_mcb1_fields[CSIS_MCB1_F_OUTPUT_WIDTH], w_out);

	val = 0;
	val = is_hw_set_field_value(val, &is_csis_mcb1_fields[CSIS_MCB1_F_INPUT_HEIGHT], h_in);
	val = is_hw_set_field_value(val, &is_csis_mcb1_fields[CSIS_MCB1_F_OUTPUT_HEIGHT], h_out);
	is_hw_set_reg(reg, &is_csis_mcb1_regs[CSIS_MCB1_R_HEIGHT], val);

	info("[MCB1] %dx%d -> %dx%d mode %d\n", w_in, h_in, w_out, h_out, mcb_mode);
}

static void csis_pdp_top_s_mcb1_cfg(void __iomem *reg, void __iomem *mux_reg,
				    struct is_sensor_cfg *sensor_cfg, u32 otf_ch, bool en)
{
	u32 mcb_mode = sensor_cfg->mcb_mode;
	struct is_vci_config *img_in = &sensor_cfg->input[CSI_VIRTUAL_CH_0];

	en &= check_mcb_enable(mcb_mode);
	if (!en) {
		is_hw_set_field(reg, &is_csis_mcb1_regs[CSIS_MCB1_R_CTRL],
				&is_csis_mcb1_fields[CSIS_MCB1_F_BYPASS], 1);
		is_hw_set_field(reg, &is_csis_mcb1_regs[CSIS_MCB1_R_CTRL],
				&is_csis_mcb1_fields[CSIS_MCB1_F_BINNINGMODE], mcb_mode);

		set_mcb_mux(mux_reg, otf_ch, 1, false);

		return;
	}

	set_mcb1_bittage(reg, img_in->hwformat);
	set_mcb1_size(reg, mcb_mode, img_in->width, img_in->height);

	set_mcb_mux(mux_reg, otf_ch, 1, true);

	is_hw_set_field(reg, &is_csis_mcb1_regs[CSIS_MCB1_R_CTRL],
			&is_csis_mcb1_fields[CSIS_MCB1_F_BINNINGMODE], mcb_mode);

	/* Set bypass */
	is_hw_set_field(reg, &is_csis_mcb1_regs[CSIS_MCB1_R_CTRL],
			&is_csis_mcb1_fields[CSIS_MCB1_F_BYPASS], 0);
}

static const struct mcb_hw_ops mcb_hw_ops_table[] = {
	/* MCB0(Big MCB) */
	{
		.set_config_mcb = csis_pdp_top_s_mcb0_cfg,
		.crdump = NULL, /* Deprecated */
	},
	/* MCB1(Small MCB) */
	{
		.set_config_mcb = csis_pdp_top_s_mcb1_cfg,
		.crdump = NULL, /* Deprecated */
	},
};

const struct mcb_hw_ops *mcb_hw_get_ops(u32 mcb_id)
{
	if (ARRAY_SIZE(mcb_hw_ops_table) <= mcb_id)
		return NULL;

	return &mcb_hw_ops_table[mcb_id];
}

/* BNS APIs */
static const u32 bns_weight_lut[][5] = {
	{ 64, 64, 128, 128, 128 }, /* factor 0: Not used */
	{ 64, 64, 128, 128, 128 }, /* factor 1: Not used */
	{ 64, 64, 128, 128, 128 }, /* factor 2: ratio x1.0 */
	{ 64, 64, 128, 128, 128 }, /* factor 3: ratio x1.5 */
	{ 64, 64, 128, 0, 0 }, /* factor 4: ratio x2.0 */
};

void csis_pdp_top_bns_reset(void __iomem *base)
{
	is_hw_set_field(base, &is_csis_bns_regs[CSIS_BNS_R_BYPASS],
			&is_csis_bns_fields[CSIS_BNS_F_BYPASS], 1);
}

void csis_pdp_top_s_bns_cfg(void __iomem *base, struct is_sensor_cfg *sensor_cfg, u32 *width,
			    u32 *height)
{
	u32 in_width, in_height;
	u32 out_width, out_height;
	u32 link_vc;
	u32 factor_x, factor_y, bittage;
	u32 val;

	link_vc = sensor_cfg->img_vc[CAMIF_OTF_OUT_SINGLE];
	in_width = sensor_cfg->input[link_vc].width;
	in_height = sensor_cfg->input[link_vc].height;

	factor_x = factor_y = sensor_cfg->hw_bns ? sensor_cfg->hw_bns : HW_BNS_1_0;
	out_width = in_width * HW_BNS_1_0 / factor_x;
	out_height = in_height * HW_BNS_1_0 / factor_y;

	/* BNS only support down scaling */
	if (in_width <= out_width && in_height <= out_height) {
		csis_pdp_top_bns_reset(base);
		return;
	}

	switch (sensor_cfg->input[link_vc].hwformat) {
	case HW_FORMAT_RAW10:
		bittage = 10;
		break;
	case HW_FORMAT_RAW12:
		bittage = 12;
		break;
	case HW_FORMAT_RAW14:
		bittage = 14;
		break;
	default:
		warn("[BNS][VC%d] Invalid data format 0x%x", link_vc,
		     sensor_cfg->input[link_vc].hwformat);
		return;
	}

	val = 0;
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_FACTOR_X], factor_x);
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_FACTOR_Y], factor_y);
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_BITTAGE], bittage);
	is_hw_set_reg(base, &is_csis_bns_regs[CSIS_BNS_R_CONFIG], val);

	val = 0;
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_NINPUTTOTALWIDTH],
				    in_width);
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_NINPUTTOTALHEIGHT],
				    in_height);
	is_hw_set_reg(base, &is_csis_bns_regs[CSIS_BNS_R_INPUTSIZE], val);

	val = 0;
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_NOUTPUTTOTALWIDTH],
				    out_width);
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_NOUTPUTTOTALHEIGHT],
				    out_height);
	is_hw_set_reg(base, &is_csis_bns_regs[CSIS_BNS_R_OUTPUTSIZE], val);

	/* Weight X */
	val = 0;
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_WEIGHT_X_0_0],
				    bns_weight_lut[factor_x][0]);
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_WEIGHT_X_0_1],
				    bns_weight_lut[factor_x][1]);
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_WEIGHT_X_0_2],
				    bns_weight_lut[factor_x][2]);
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_WEIGHT_X_0_3],
				    bns_weight_lut[factor_x][3]);
	is_hw_set_reg(base, &is_csis_bns_regs[CSIS_BNS_R_WEIGHT_X_0], val);
	is_hw_set_field(base, &is_csis_bns_regs[CSIS_BNS_R_WEIGHT_X_4],
			&is_csis_bns_fields[CSIS_BNS_F_WEIGHT_X_0_4], bns_weight_lut[factor_x][4]);

	/* Weight Y */
	val = 0;
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_WEIGHT_Y_0_0],
				    bns_weight_lut[factor_y][0]);
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_WEIGHT_Y_0_1],
				    bns_weight_lut[factor_y][1]);
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_WEIGHT_Y_0_2],
				    bns_weight_lut[factor_y][2]);
	val = is_hw_set_field_value(val, &is_csis_bns_fields[CSIS_BNS_F_WEIGHT_Y_0_3],
				    bns_weight_lut[factor_y][3]);
	is_hw_set_reg(base, &is_csis_bns_regs[CSIS_BNS_R_WEIGHT_Y_0], val);
	is_hw_set_field(base, &is_csis_bns_regs[CSIS_BNS_R_WEIGHT_Y_4],
			&is_csis_bns_fields[CSIS_BNS_F_WEIGHT_Y_0_4], bns_weight_lut[factor_y][4]);

	info("[BNS][VC%d] %dx%d -> %dx%d %dbit factor %dx%d\n", link_vc, in_width, in_height,
	     out_width, out_height, bittage, factor_x, factor_y);

	*width = out_width;
	*height = out_height;

	is_hw_set_field(base, &is_csis_bns_regs[CSIS_BNS_R_CRC],
			&is_csis_bns_fields[CSIS_BNS_F_CRC_SEED], 55);

	is_hw_set_field(base, &is_csis_bns_regs[CSIS_BNS_R_BYPASS],
			&is_csis_bns_fields[CSIS_BNS_F_BYPASS], false);
}

void csis_pdp_top_s_bns_mux(void __iomem *base, u32 otf_ch, bool en)
{
	u32 reg_id, field_id, val;

	if (otf_ch >= CSIS_IBUF_CH_NUM) {
		err("[BNS] Invalid otf_ch %d", otf_ch);
		return;
	}

	val = en ? 0 : CSIS_IBUF_CH_NUM + otf_ch;

	/* OUT_MUX */
	reg_id = CSIS_PDP_TOP_R_BNS_OUT_MUX0 + otf_ch;
	field_id = CSIS_PDP_TOP_R_BNS_SWITCHER0 + otf_ch;
	is_hw_set_field(base, &is_csis_bns_mux_regs[reg_id], &is_csis_bns_mux_fields[field_id],
			val);

	/* IN_MUX */
	reg_id = CSIS_PDP_TOP_R_BNS_SWITCHER0 + otf_ch;
	field_id = CSIS_PDP_TOP_F_BNS_SWITCHER_SEL_0 + otf_ch;
	is_hw_set_field(base, &is_csis_bns_mux_regs[reg_id], &is_csis_bns_mux_fields[field_id],
			val);
}

/* COUTFIFO APIs */
void csis_pdp_top_s_coutfifo(void __iomem *base_reg, u32 otf_ch, u32 w, u32 h, bool en)
{
	u32 cr_offset = otf_ch * CSIS_COUTFIFO_CR_OFFSET;
	u32 val;

	if (!en)
		goto exit;

	is_hw_set_field(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_COUTFIFO0_SIZE] + otf_ch,
			&is_csis_pdp_top_fields[CSIS_PDP_TOP_F_COUTFIFOX_WIDTH], w);
	is_hw_set_field(base_reg, &is_csis_pdp_top_regs[CSIS_PDP_TOP_R_COUTFIFO0_SIZE] + otf_ch,
			&is_csis_pdp_top_fields[CSIS_PDP_TOP_F_COUTFIFOX_HEIGHT], h);

	is_hw_set_field(base_reg + cr_offset, &is_csis_coutfifo_regs[CSIS_COUTFIFO_R_INTERVALS],
			&is_csis_coutfifo_fields[CSIS_COUTFIFO_F_INTERVAL_HBLANK], HBLANK_CYCLE);
	is_hw_set_field(base_reg + cr_offset,
			&is_csis_coutfifo_regs[CSIS_COUTFIFO_R_INTERVAL_VBLANK],
			&is_csis_coutfifo_fields[CSIS_COUTFIFO_F_INTERVAL_VBLANK], VBLANK_CYCLE);
	is_hw_set_reg(base_reg + cr_offset, &is_csis_coutfifo_regs[CSIS_COUTFIFO_R_INT_ENABLE],
		      CSIS_COUTFIFO_INTR_EN_MASK);

	/* DEBUG */
	val = 0;
	val = is_hw_set_field_value(
		val, &is_csis_coutfifo_fields[CSIS_COUTFIFO_F_VVALID_RISE_AT_FIRST_DATA_EN], 0);
	val = is_hw_set_field_value(val, &is_csis_coutfifo_fields[CSIS_COUTFIFO_F_DEBUG_EN], 1);
	val = is_hw_set_field_value(val, &is_csis_coutfifo_fields[CSIS_COUTFIFO_F_BACK_STALL_EN],
				    1);
	is_hw_set_reg(base_reg + cr_offset, &is_csis_coutfifo_regs[CSIS_COUTFIFO_R_CONFIG], val);

exit:
	is_hw_set_reg(base_reg + cr_offset, &is_csis_coutfifo_regs[CSIS_COUTFIFO_R_ENABLE], en);

	info("CSIS COUTFIFO%d %s\n", otf_ch, en ? "ON" : "OFF");
}

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
struct pablo_kunit_hw_csis_pdp_top_func pablo_kunit_hw_csis_pdp_top = {
	.frame_id_en = csis_pdp_top_frame_id_en,
	.get_frame_id_en = csis_pdp_top_get_frame_id_en,
	.qch_cfg = csis_pdp_top_qch_cfg,
	.s_link_vc_list = csis_pdp_top_s_link_vc_list,
	.s_otf_out_mux = csis_pdp_top_s_otf_out_mux,
	.s_otf_lc = csis_pdp_top_s_otf_lc,
	.irq_msk = csis_pdp_top_irq_msk,
	.irq_src = csis_pdp_top_irq_src,
	.nfi_irq_msk = csis_pdp_top_nfi_irq_msk,
	.nfi_irq_src = csis_pdp_top_nfi_irq_src,
};

struct pablo_kunit_hw_csis_pdp_top_func *pablo_kunit_get_hw_csis_pdp_top_test(void)
{
	return &pablo_kunit_hw_csis_pdp_top;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_hw_csis_pdp_top_test);
#endif

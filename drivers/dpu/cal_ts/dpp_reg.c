// SPDX-License-Identifier: GPL-2.0-only
/*
 * dpp_regs.c
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Jaehoe Yang <jaehoe.yang@samsung.com>
 * Jiun Yu <jiun.yu@samsung.com>
 *
 * Register access functions for Samsung EXYNOS Display Pre-Processor driver
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published
 * by the Free Software Foundation, either version 2 of the License,
 * or (at your option) any later version.
 */

#include <linux/io.h>
#include <linux/delay.h>
#include <linux/ktime.h>
#include <linux/iopoll.h>

#include <exynos_dpp_coef.h>
#include "exynos_hdr_lut.h"
#include <cal_config.h>
#include <dpp_cal.h>
#include <sfrdma_cal.h>

#include "regs-dpp.h"
#include "regs-dpuf.h"
#include "regs-sfrdma.h"

#define DPP_SC_RATIO_MAX	((1 << 20) * 8 / 8)
#define DPP_SC_RATIO_7_8	((1 << 20) * 8 / 7)
#define DPP_SC_RATIO_6_8	((1 << 20) * 8 / 6)
#define DPP_SC_RATIO_5_8	((1 << 20) * 8 / 5)
#define DPP_SC_RATIO_4_8	((1 << 20) * 8 / 4)
#define DPP_SC_RATIO_3_8	((1 << 20) * 8 / 3)

static struct cal_regs_desc regs_dpp[REGS_DPP_TYPE_MAX][REGS_DPP_ID_MAX];
static struct dpp_cache dpp_cache[REGS_DPP_ID_MAX];

/* REGS_DPP */
#define dpp_regs_desc(id)    (&regs_dpp[REGS_DPP][id])
#define dpp_read(id, offset) cal_read(dpp_regs_desc(id), offset)
#define dpp_read_mask(id, offset, mask) \
	cal_read_mask(dpp_regs_desc(id), offset, mask)
#define dpp_write(id, offset, val) \
	do {									\
		if (dpp_reg_cache_write(id, offset, val, ~0, REGS_DPP) < 0) 	\
			cal_write(dpp_regs_desc(id), offset, val); 		\
	} while(0)
#define dpp_write_mask(id, offset, val, mask) \
	do {									\
		if (dpp_reg_cache_write(id, offset, val, mask, REGS_DPP) < 0) \
			cal_write_mask(dpp_regs_desc(id), offset, val, mask); \
	} while(0)
/* REGS_DMA */
#define dma_regs_desc(id)    (&regs_dpp[REGS_DMA][id])
#define dma_read(id, offset) cal_read(dma_regs_desc(id), offset)
#define dma_read_mask(id, offset, mask) \
	cal_read_mask(dma_regs_desc(id), offset, mask)
#define dma_write(id, offset, val)                                      \
	do {									\
		if (dpp_reg_cache_write(id, offset, val, ~0, REGS_DMA) < 0) \
			cal_write(dma_regs_desc(id), offset, val);	\
	} while(0)
#define dma_write_mask(id, offset, val, mask)                             \
	do {									\
		if (dpp_reg_cache_write(id, offset, val, mask, REGS_DMA) < 0) \
			cal_write_mask(dma_regs_desc(id), offset, val, mask);\
	} while(0)
#define dma_write_nocache(id, offset, val) \
	cal_write(dma_regs_desc(id), offset, val)
#define dma_write_mask_nocache(id, offset, val, mask) \
	cal_write_mask(dma_regs_desc(id), offset, val, mask)

/* SRAMCON_Lx */
#define srcl_regs_desc(id)    (&regs_dpp[REGS_SRAMC][id])
#define srcl_read(id, offset) cal_read(srcl_regs_desc(id), offset)
#define srcl_read_mask(id, offset, mask) \
	cal_read_mask(srcl_regs_desc(id), offset, mask)
#define srcl_write(id, offset, val) cal_write(srcl_regs_desc(id), offset, val)
#define srcl_write_mask(id, offset, val, mask) \
	cal_write_mask(srcl_regs_desc(id), offset, val, mask)

/* REGS_vOTF */
#define votf_regs_desc(id)	    (&regs_dpp[REGS_VOTF][id])
#define votf_read(id, offset)	    cal_read(votf_regs_desc(id), offset)
#define votf_write(id, offset, val) cal_write(votf_regs_desc(id), offset, val)
#define votf_read_mask(id, offset, mask) \
	cal_read_mask(votf_regs_desc(id), offset, mask)
#define votf_write_mask(id, offset, val, mask) \
	cal_write_mask(votf_regs_desc(id), offset, val, mask)

/* SCL_COEF */
#define coef_regs_desc(id)	    (&regs_dpp[REGS_SCL_COEF][id])
#define coef_read(id, offset)	    cal_read(coef_regs_desc(id), offset)
#define coef_write(id, offset, val) cal_write(coef_regs_desc(id), offset, val)

/* HDR_COMMON */
#define hdr_comm_regs_desc(id)	    (&regs_dpp[REGS_HDR_COMM][id])
#define hdr_comm_read(id, offset)   cal_read(hdr_comm_regs_desc(id), offset)
#define hdr_comm_read_mask(id, offset, mask) \
	cal_read_mask(hdr_comm_regs_desc(id), offset, mask)
#define hdr_comm_write_nocache(id, offset, val) \
	cal_write(hdr_comm_regs_desc(id), offset, val)
#define hdr_comm_write_mask_nocache(id, offset, val, mask) \
	cal_write_mask(hdr_comm_regs_desc(id), offset, val, mask)
#define hdr_comm_write(id, offset, val)                                      \
	do {									\
		if (dpp_reg_cache_write(id, offset, val, ~0, REGS_HDR_COMM) < 0) \
			cal_write(hdr_comm_regs_desc(id), offset, val);\
	} while(0)
#define hdr_comm_write_mask(id, offset, val, mask)	\
	do {									\
		if (dpp_reg_cache_write(id, offset, val, mask, REGS_HDR_COMM) < 0) \
			cal_write_mask(hdr_comm_regs_desc(id), offset, val, mask);\
	} while(0)

#define SUBIP_TO_REGS(subip) \
	((subip == SFRDMA_SUBIP_DPU_DMA) ? REGS_DMA : \
	 (subip == SFRDMA_SUBIP_DPP) ? REGS_DPP : \
	 (subip == SFRDMA_SUBIP_SCL_COEF) ? REGS_SCL_COEF : \
	 (subip == SFRDMA_SUBIP_HDR_COMM) ? REGS_HDR_COMM : \
         REGS_DPP_TYPE_MAX /* default value */)

#define REGS_TO_SUBIP(regs) \
	((regs == REGS_DMA) ? SFRDMA_SUBIP_DPU_DMA : \
	 (regs == REGS_DPP) ?  SFRDMA_SUBIP_DPP : \
	 (regs == REGS_SCL_COEF) ? SFRDMA_SUBIP_SCL_COEF : \
	 (regs == REGS_HDR_COMM) ? SFRDMA_SUBIP_HDR_COMM : \
         SFRDMA_SUBIP_MAX /* default value */)

/* DMA register setting mode */
#define cal_dma_write(id, offset, val, type)			\
	do {						\
		if (sfrdma_reg_write(id, offset, val, type) < 0) \
			cal_write(&regs_dpp[SUBIP_TO_REGS(type)][id], offset, val);\
	} while(0)

void dpp_regs_desc_init(void __iomem *regs, const char *name,
		enum dpp_regs_type type, unsigned int id)
{
	cal_regs_desc_check(type, id, REGS_DPP_TYPE_MAX, REGS_DPP_ID_MAX);
	cal_regs_desc_set(regs_dpp, regs, name, type, id);
}

/****************** CACHE SUPPORT ******************/
static int dpp_reg_cache_write(u32 id, u32 addr, u32 val, u32 mask,
			enum dpp_regs_type type)
{
	u32 reg_val;
	u32 key = (type << 16) | (addr & 0xFFFF);
	struct dpp_cache *cache = &dpp_cache[id];
	struct dpp_cache_entry* entry;
	int i;

	if (!cache->enabled)
		return -EPERM;

	cal_log_debug(id, "id:%x, addr:0x%08x, type:%x\n", id, addr, type);

	hash_for_each_possible(cache->table, entry, node, key) {
		if (entry->addr == addr && entry->type == type) {
			entry->value = (entry->value & ~mask) | (val & mask);
			return 0;
		}
	}

	if (cache->entry_cnt >= MAX_DPP_CACHE) {
		cal_log_err(id, "cache overflow\n");
		return -ENOMEM;
	}

	i = cache->entry_cnt;
	entry = &cache->entry[i];
	entry->addr = addr;
	reg_val = cal_read(&regs_dpp[type][id], addr);
	entry->value = (reg_val & ~mask) | (val & mask);
	entry->type = type;

	hash_add(cache->table, &entry->node, key);
	cache->entry_cnt++;

	cal_log_debug(
		id,
		"Insert entry, id:%d addr:0x%x, type:%d, val:0x%08x, cnt:%d\n",
		id, addr, type, entry->value, cache->entry_cnt);

	return 0;
}

static int dpp_reg_check_cached(u32 id)
{
	if (!dpp_cache[id].enabled)
		return 0;

	if (dpp_cache[id].entry_cnt > 1)
		return 1;

	return 0;
}

static int dpp_reg_cache_clean(u32 id)
{
	struct dpp_cache *cache = &dpp_cache[id];
	hash_init(cache->table);
	cache->entry_cnt = 0;

	return 0;
}

static int dpp_reg_cache_flush(u32 id, bool use_dma)
{
	struct dpp_cache *cache = &dpp_cache[id];
	int i;

	if (!cache->entry_cnt)
		return 0;

	cal_log_debug(id, "cnt: %d\n", cache->entry_cnt);
	for (i = 0; i < cache->entry_cnt; i++) {
		struct dpp_cache_entry *e = &cache->entry[i];
		if (use_dma)
			cal_dma_write(id, e->addr, e->value,
				      REGS_TO_SUBIP(e->type));
		else
			cal_write(&regs_dpp[e->type][id], e->addr, e->value);
	}

	return 0;
}

void dpp_reg_cache_begin(u32 id)
{
	struct dpp_cache *cache = &dpp_cache[id];

	if (cache->enabled) {
		cal_log_warn(id, "dpp cache contention detected\n");
		dpp_reg_cache_flush(id, false);
		dpp_reg_cache_clean(id);
		cache->enabled = false;
		return;
	}

	if (!cache->initialized) {
		dpp_reg_cache_clean(id);
		cache->initialized = true;
	}

	cache->enabled = true;
}

void dpp_reg_cache_end(u32 id, bool use_dma)
{
	struct dpp_cache *cache = &dpp_cache[id];
	cache->enabled = false;
	dpp_reg_cache_flush(id, use_dma);
}

/****************** SRAMCON_Layer CAL functions ******************/
static void sramc_reg_set_pslave_err(u32 id, u32 en)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	mask = SRAMC_PSLVERR_EN;
	srcl_write_mask(id, SRAMC_L_COM_PSLVERR_CON, val, mask);
}

static void sramc_reg_set_mode_enable(u32 id, u32 mode)
{
	srcl_write(id, SRAMC_L_COM_MODE_REG, mode);
}

static void sramc_reg_set_dst_hpos(u32 id, u32 top, u32 bottom)
{
	srcl_write(id, SRAMC_L_COM_DST_POSITION_REG,
			SRAMC_DST_BOTTOM(bottom) | SRAMC_DST_TOP(top));
}

static void sramc_reg_set_rsc_config(u32 id, struct dpp_params_info *p)
{
	u32 format = 0;
	bool scl_en = false, scl_alpha_en = false;
	bool comp_en = false, rot_en = false, fp16_en = false;
	u32 mode;
	const struct dpu_fmt *fmt = &p->fmt_info;

	sramc_reg_set_dst_hpos(id, p->dst.y, (p->dst.y + p->dst.h - 1));

	if (fmt->cs == DPU_COLORSPACE_RGB) {
		if (fmt->bpc == 8 || fmt->bpc == 10 || fmt->bpc == 16)
			format = SRAMC_FMT_RGB32BIT;
		else
			format = SRAMC_FMT_RGB16BIT;

		if (fmt->fmt == DRM_FORMAT_ABGR16161616F ||
			fmt->fmt == DRM_FORMAT_ARGB16161616F)
			fp16_en = true;
	} else {
		if (fmt->bpc == 10)
			format = SRAMC_FMT_YUV10BIT;
		else
			format = SRAMC_FMT_YUV08BIT;
	}

	/* check scaling */
	if (p->is_scale)
		scl_en = true;
	if (scl_en) {
		if (fmt->cs == DPU_COLORSPACE_RGB && fmt->len_alpha > 0)
			scl_alpha_en = true;
	}

	/* check rotation */
	if (p->rot >= DPP_ROT_90)
		rot_en = true;

	/* check buffer compression */
	if (p->comp_type != COMP_TYPE_NONE)
		comp_en = true;

	mode = SRAMC_SCL_ALPHA_ENABLE(scl_alpha_en) |
		SRAMC_SCL_ENABLE(scl_en) | SRAMC_COMP_ENABLE(comp_en) |
		SRAMC_ROT_ENABLE(rot_en) | SRAMC_FORMAT(format) |
		SRAMC_FP16_FORMAT(fp16_en);
	sramc_reg_set_mode_enable(id, mode);
}


/****************** IDMA CAL functions ******************/
static void idma_reg_set_irq_unmask(u32 id, bool unmask)
{
	u32 val = unmask ? 0 : IDMA_IRQ_MASK_ALL;

	dma_write_nocache(id, RDMA_IRQ_MASK, val);
}

static void idma_reg_enable_irq(u32 id, bool en)
{
	u32 val = en ? IDMA_IRQ_ENABLE : 0;

	dma_write_nocache(id, RDMA_IRQ_CTRL, val);
}

/* NOTE: use the reset value only */
#if 0
static void idma_reg_set_in_qos_lut(u32 id, u32 lut_id, u32 qos_t)
{
	u32 reg_id;

	if (lut_id == 0)
		reg_id = RDMA_QOS_LUT_LOW;
	else
		reg_id = RDMA_QOS_LUT_HIGH;
	dma_write(id, reg_id, qos_t);
}

static void idma_reg_set_assigned_mo(u32 id, u32 mo)
{
	dma_write_mask(id, RDMA_ENABLE, IDMA_ASSIGNED_MO(mo),
			IDMA_ASSIGNED_MO_MASK);
}

static void idma_reg_set_ic_max(u32 id, u32 ic_max)
{
	dma_write_mask(id, RDMA_IN_CTRL_0, IDMA_IC_MAX(ic_max),
			IDMA_IC_MAX_MASK);
}
#endif

static void idma_reg_set_sram_clk_gate_en(u32 id, u32 en)
{
	u32 val = en ? ~0 : 0;

	dma_write_mask(id, RDMA_DYNAMIC_GATING_EN, val, IDMA_SRAM_CG_EN);
}

static void idma_reg_set_dynamic_gating_en_all(u32 id, u32 en)
{
	u32 val = en ? ~0 : 0;

	dma_write_mask(id, RDMA_DYNAMIC_GATING_EN, val, IDMA_DG_EN_ALL);
}

static void idma_reg_clear_irq(u32 id, u32 irq)
{
	dma_write_mask_nocache(id, RDMA_IRQ_STATUS, ~0, irq);
}

static void idma_reg_set_sw_reset(u32 id)
{
	dma_write_mask_nocache(id, RDMA_ENABLE, ~0, IDMA_SRESET);
}

static int idma_reg_wait_sw_reset_status(u32 id)
{
	u32 val;
	int ret;

	ret = readl_poll_timeout_atomic(dma_regs_desc(id)->regs + RDMA_ENABLE,
			val, !(val & IDMA_SRESET), 5, 2000); /* timeout 2ms */
	if (ret) {
		cal_log_err(id, "[idma] timeout sw-reset\n");
		return ret;
	}

	return 0;
}

static void idma_reg_set_coordinates(u32 id, struct decon_frame *src, bool use_dma)
{
	if (use_dma) {
		cal_dma_write(id, RDMA_SRC_OFFSET,
			      IDMA_SRC_OFFSET_Y(src->y) | IDMA_SRC_OFFSET_X(src->x),
			      SFRDMA_SUBIP_DPU_DMA);
		cal_dma_write(id, RDMA_SRC_WIDTH, IDMA_SRC_WIDTH(src->f_w),
			      SFRDMA_SUBIP_DPU_DMA);
		cal_dma_write(id, RDMA_SRC_HEIGHT, IDMA_SRC_HEIGHT(src->f_h),
			      SFRDMA_SUBIP_DPU_DMA);
		cal_dma_write(id, RDMA_IMG_SIZE,
			      IDMA_IMG_HEIGHT(src->h) | IDMA_IMG_WIDTH(src->w),
			      SFRDMA_SUBIP_DPU_DMA);
	} else {
		dma_write(id, RDMA_SRC_OFFSET,
			      IDMA_SRC_OFFSET_Y(src->y) | IDMA_SRC_OFFSET_X(src->x));
		dma_write(id, RDMA_SRC_WIDTH, IDMA_SRC_WIDTH(src->f_w));
		dma_write(id, RDMA_SRC_HEIGHT, IDMA_SRC_HEIGHT(src->f_h));
		dma_write(id, RDMA_IMG_SIZE,
			      IDMA_IMG_HEIGHT(src->h) | IDMA_IMG_WIDTH(src->w));
	}
}

static void idma_reg_set_frame_alpha(u32 id, u32 alpha)
{
	dma_write_mask(id, RDMA_IN_CTRL_0, IDMA_ALPHA(alpha),
			IDMA_ALPHA_MASK);
}

static void idma_reg_set_rotation(u32 id, u32 rot)
{
	dma_write_mask(id, RDMA_IN_CTRL_0, IDMA_ROT(rot), IDMA_ROT_MASK);
}

static void idma_reg_set_block_mode(u32 id, bool en, int x, int y, u32 w, u32 h)
{
	if (!en) {
		dma_write_mask(id, RDMA_IN_CTRL_0, 0, IDMA_BLOCK_EN);
		return;
	}

	dma_write(id, RDMA_BLOCK_OFFSET,
			IDMA_BLK_OFFSET_Y(y) | IDMA_BLK_OFFSET_X(x));
	dma_write(id, RDMA_BLOCK_SIZE, IDMA_BLK_HEIGHT(h) | IDMA_BLK_WIDTH(w));
	dma_write_mask(id, RDMA_IN_CTRL_0, ~0, IDMA_BLOCK_EN);

	cal_log_debug(id, "block x(%d) y(%d) w(%d) h(%d)\n", x, y, w, h);
}

static void idma_reg_set_format(u32 id, u32 fmt)
{
	dma_write_mask(id, RDMA_IN_CTRL_0, IDMA_IMG_FORMAT(fmt),
			IDMA_IMG_FORMAT_MASK);
}

#if defined(DMA_BIST)
static void idma_reg_set_test_pattern(u32 id, u32 pat_id, const u32 *pat_dat)
{
	u32 map_tlb[16] = {
		0, 0, 0, 0, 4, 4, 4, 4, 8, 8, 8, 8, 12, 12, 12, 12,
	};
	u32 new_id;

	/* 0=AXI, 3=PAT */
	dma_write_mask(id, RDMA_IN_REQ_DEST, ~0, IDMA_REQ_DEST_SEL_MASK);

	new_id = map_tlb[id];
	if (pat_id == 0) {
		dma_write(new_id, GLB_TEST_PATTERN0_0, pat_dat[0]);
		dma_write(new_id, GLB_TEST_PATTERN0_1, pat_dat[1]);
		dma_write(new_id, GLB_TEST_PATTERN0_2, pat_dat[2]);
		dma_write(new_id, GLB_TEST_PATTERN0_3, pat_dat[3]);
	} else {
		dma_write(new_id, GLB_TEST_PATTERN1_0, pat_dat[4]);
		dma_write(new_id, GLB_TEST_PATTERN1_1, pat_dat[5]);
		dma_write(new_id, GLB_TEST_PATTERN1_2, pat_dat[6]);
		dma_write(new_id, GLB_TEST_PATTERN1_3, pat_dat[7]);
	}
}
#endif

static void idma_reg_set_pslave_err(u32 id, u32 en)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	mask = IDMA_PSLVERR_CTRL;
	dma_write_mask(id, RDMA_PSLV_ERR_CTRL, val, mask);
}

static void idma_reg_set_comp(u32 id, const struct dpp_params_info *p)
{
	u32 val = 0;

	switch (p->comp_type) {
	case COMP_TYPE_SBWCL:
		val = IDMA_SBWC_LOSSY;
		fallthrough;
	case COMP_TYPE_SBWC:
		val |= IDMA_SBWC_EN;
		dma_write(id, RDMA_SBWC_PARAM, IDMA_CHM_BLK_BYTENUM(p->blk_size) |
				IDMA_LUM_BLK_BYTENUM(p->blk_size));
		break;
	case COMP_TYPE_SAJC:
		val = IDMA_SAJC_EN;
		dma_write(id, RDMA_SAJC_PARAM, IDMA_INDEPENDENT_BLK(p->blk_size) |
				IDMA_SAJC_SWIZZLE_MODE(p->sajc_sw_mode) |
				IDMA_SAJC_ADDRESS_MODE(p->sajc_addr_mode));
		break;
	default:
		break;
	}
	dma_write_mask(id, RDMA_IN_CTRL_0, val, IDMA_SBWC_EN | IDMA_SAJC_EN | IDMA_SBWC_LOSSY);
	/* recovery is not needed due to hang-free */
	dma_write_mask(id, RDMA_RECOVERY_CTRL, 0, IDMA_RECOVERY_EN);
}

static void idma_reg_set_deadlock(u32 id, u32 en, u32 dl_num)
{
	u32 val = en ? ~0 : 0;

	dma_write_mask(id, RDMA_DEADLOCK_CTRL, val, IDMA_DEADLOCK_NUM_EN);
	dma_write_mask(id, RDMA_DEADLOCK_CTRL, IDMA_DEADLOCK_NUM(dl_num),
				IDMA_DEADLOCK_NUM_MASK);
}

static void idma_reg_print_irqs_msg(u32 id, u32 irqs)
{
	u32 cfg_err;

	if (irqs & IDMA_IRQ_STATUS_VOTF_ERR)
		cal_log_err(id, "IDMA votf err irq occur\n");

	if (irqs & IDMA_IRQ_STATUS_AXI_ADDR_ERR)
		cal_log_err(id, "IDMA axi addr err irq occur\n");

	if (irqs & IDMA_IRQ_STATUS_MO_CONFLICT)
		cal_log_err(id, "IDMA mo conflict irq occur\n");

	if (irqs & IDMA_IRQ_STATUS_FBCD_ERR)
		cal_log_err(id, "IDMA FBCD error irq occur\n");

	if (irqs & IDMA_IRQ_STATUS_CONFIG_ERR) {
		cfg_err = dma_read(id, RDMA_CONFIG_ERR_STATUS);
		cal_log_err(id, "IDMA cfg err irq occur(0x%x)\n", cfg_err);
	}

	if (irqs & IDMA_IRQ_STATUS_INST_OFF_DONE)
		cal_log_err(id, "IDMA inst off done irq occur\n");

	if (irqs & IDMA_IRQ_STATUS_DEADLOCK)
		cal_log_err(id, "IDMA deadlock irq occur\n");

	if (irqs & DPP_CFG_ERROR_IRQ) {
		cfg_err = dpp_read(id, DPP_COM_CFG_ERROR_STATUS);
		cal_log_err(id, "DPP cfg err irq occur(0x%x)\n", cfg_err);
	}
}

/****************** ODMA CAL functions ******************/
static void odma_reg_set_irq_unmask(u32 id, bool unmask)
{
	u32 val = unmask ? 0 : ODMA_IRQ_MASK_ALL;

	dma_write(id, WDMA_IRQ_MASK, val);
}

static void odma_reg_enable_irq(u32 id, bool en)
{
	u32 val = en ? ODMA_IRQ_ENABLE : 0;

	dma_write(id, WDMA_IRQ_CTRL, val);
}

/* NOTE: use the reset value only */
#if 0
static void odma_reg_set_in_qos_lut(u32 id, u32 lut_id, u32 qos_t)
{
	u32 reg_id;

	if (lut_id == 0)
		reg_id = WDMA_QOS_LUT_LOW;
	else
		reg_id = WDMA_QOS_LUT_HIGH;
	dma_write(id, reg_id, qos_t);
}

static void odma_reg_set_ic_max(u32 id, u32 ic_max)
{
	dma_write_mask(id, WDMA_OUT_CTRL_0, ODMA_IC_MAX(ic_max),
			ODMA_IC_MAX_MASK);
}
#endif

static void odma_reg_set_dynamic_gating_en_all(u32 id, u32 en)
{
	u32 val = en ? ~0 : 0;

	dma_write_mask(id, WDMA_DYNAMIC_GATING_EN, val, ODMA_DG_EN_ALL);
}

static void odma_reg_set_frame_alpha(u32 id, u32 alpha)
{
	dma_write_mask(id, WDMA_OUT_CTRL_0, ODMA_ALPHA(alpha),
			ODMA_ALPHA_MASK);
}

static void odma_reg_clear_irq(u32 id, u32 irq)
{
	dma_write_mask_nocache(id, WDMA_IRQ_STATUS, ~0, irq);
}

static void odma_reg_set_sw_reset(u32 id)
{
	dma_write_mask_nocache(id, WDMA_ENABLE, ~0, ODMA_SRESET);
}

static int odma_reg_wait_sw_reset_status(u32 id)
{
	u32 val;
	int ret;

	ret = readl_poll_timeout_atomic(dma_regs_desc(id)->regs + WDMA_ENABLE,
			val, !(val & ODMA_SRESET), 10, 2000); /* timeout 2ms */
	if (ret) {
		cal_log_err(id, "[odma%d] timeout sw-reset\n", id);
		return ret;
	}

	return 0;
}

static void odma_reg_set_coordinates(u32 id, struct decon_frame *dst)
{
	dma_write(id, WDMA_DST_OFFSET,
			ODMA_DST_OFFSET_Y(dst->y) | ODMA_DST_OFFSET_X(dst->x));
	dma_write(id, WDMA_DST_WIDTH, ODMA_DST_WIDTH(dst->f_w));
	dma_write(id, WDMA_DST_HEIGHT, ODMA_DST_HEIGHT(dst->f_h));
	dma_write(id, WDMA_IMG_SIZE,
			ODMA_IMG_HEIGHT(dst->h) | ODMA_IMG_WIDTH(dst->w));
}

static void odma_reg_set_format(u32 id, u32 fmt)
{
	dma_write_mask(id, WDMA_OUT_CTRL_0, ODMA_IMG_FORMAT(fmt),
			ODMA_IMG_FORMAT_MASK);
}

static void odma_reg_set_pslave_err(u32 id, u32 en)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	mask = ODMA_PSLVERR_CTRL;
	dma_write_mask(id, WDMA_PSLV_ERR_CTRL, val, mask);
}

static void odma_reg_print_irqs_msg(u32 id, u32 irqs)
{
	u32 cfg_err;

	if (irqs & ODMA_IRQ_STATUS_WRITE_SLAVE_ERR)
		cal_log_err(id, "ODMA write slave error irq occur\n");

	if (irqs & ODMA_IRQ_STATUS_DEADLOCK)
		cal_log_err(id, "ODMA deadlock error irq occur\n");

	if (irqs & ODMA_IRQ_STATUS_CONFIG_ERR) {
		cfg_err = dma_read(id, WDMA_CONFIG_ERR_STATUS);
		cal_log_err(id, "ODMA cfg err irq occur(0x%x)\n", cfg_err);
	}
}

static inline void votf_reg_set_ring_clock_enable(u32 id, u32 en)
{
	u32 val = en ? ~0 : 0;

	votf_write(id, C2S_RING_CLK_ENABLE, val);
}

static inline void votf_reg_set_ring_enable(u32 id, u32 en)
{
	u32 val = en ? ~0 : 0;

	votf_write(id, C2S_RING_ENABLE, val);
}

static inline void votf_reg_set_local_ip(u32 id, u32 ip_addr)
{
	u32 val = ip_addr >> 16;

	votf_write(id, C2S_LOCAL_IP, val);
}

static inline void votf_reg_set_immediate_mode(u32 id, u32 en)
{
	u32 val = en ? ~0 : 0;

	votf_write(id, C2S_REGISTER_MODE, val);
}

static inline void votf_reg_set_a(u32 id, u32 en)
{
	u32 val = en ? ~0 : 0;

	votf_write(id, C2S_SEL_REGISTER, val);
}

static inline void votf_reg_set_tws_enable(u32 id, u32 tws_id, u32 en)
{
	u32 val = en ? ~0 : 0;

	votf_write(id, C2S_TWS_ENABLE(tws_id), val);
}

static inline void votf_reg_set_tws_limit(u32 id, u32 tws_id, u32 limit)
{
	votf_write(id, C2S_TWS_LIMIT(tws_id), limit);
}

static inline void votf_reg_set_tsw_dest(u32 id, u32 tws_id, u32 dst_ip, u32 dst_id)
{
	votf_write(id, C2S_TWS_DEST(tws_id),
			C2S_TSW_DST_ID(dst_id) | C2S_TWS_DST_IP(dst_ip >> 16));
}

static inline void votf_reg_set_tws_lines_in_token(u32 id, u32 tws_id, u32 en)
{
	votf_write(id, C2S_TWS_LINES_IN_TOKEN(tws_id), en);
}

static void votf_reg_set_tws(u32 id, u32 tws_id, u32 dest_base_addr)
{
	votf_reg_set_tws_enable(id, tws_id, 1);
	votf_reg_set_tws_limit(id, tws_id, 0xff);
	votf_reg_set_tsw_dest(id, tws_id, dest_base_addr, 2); // DST : MFC TRS2
	votf_reg_set_tws_lines_in_token(id, tws_id, 1);
}

static void votf_reg_set_mode(u32 id, u32 tws_id, u32 mode)
{
	votf_write(id, VOTF_CONNECT_MODE + (tws_id * 4), (tws_id << 4) | mode);
}

static void odma_reg_set_votf(u32 id, u32 en, u32 votf_idx)
{
	u32 val = en ? ODMA_VOTF_ENABLE : ODMA_VOTF_DISABLE;

	dma_write_mask(id, WDMA_VOTF_EN, (votf_idx << 8) | val,
			ODMA_VOTF_MST_IDX_MASK | ODMA_VOTF_EN_MASK);
}

/****************** DPP CAL functions ******************/
static void dpp_reg_set_linecnt(u32 id, u32 en)
{
	if ((id != REGS_DPP8_ID) && (id != REGS_DPP16_ID))
		return;

	if (en)
		dpp_write_mask(id, DPP_WB_LC_CON, DPP_LC_MODE(0) | DPP_LC_EN(1),
			       DPP_LC_MODE_MASK | DPP_LC_EN_MASK);
	else
		dpp_write_mask(id, DPP_WB_LC_CON, DPP_LC_EN(0), DPP_LC_EN_MASK);

}

static void dpp_reg_set_sw_reset(u32 id)
{
	dpp_write_mask(id, DPP_COM_SWRST_CON, ~0, DPP_SRESET);
}

static int dpp_reg_wait_sw_reset_status(u32 id)
{
	u32 val;
	int ret;

	ret = readl_poll_timeout_atomic(
			dpp_regs_desc(id)->regs + DPP_COM_SWRST_CON, val,
			!(val & DPP_SRESET), 10, 2000); /* timeout 2ms */
	if (ret) {
		cal_log_err(id, "[dpp%d] timeout sw-reset\n", id);
		return ret;
	}

	return 0;
}

static void dpp_reg_set_pslave_err(u32 id, u32 en)
{
	u32 val, mask;

	val = en ? ~0 : 0;
	mask = DPP_PSLVERR_EN;
	dma_write_mask(id, DPP_COM_PSLVERR_CON, val, mask);
}

static void dpp_reg_set_uv_offset(u32 id, u32 off_x, u32 off_y)
{
	u32 val, mask;

	val = DPP_UV_OFFSET_Y(off_y) | DPP_UV_OFFSET_X(off_x);
	mask = DPP_UV_OFFSET_Y_MASK | DPP_UV_OFFSET_X_MASK;
	dpp_write_mask(id, DPP_COM_SUB_CON, val, mask);
}

static void dpp_reg_set_crop_odd_offs(u32 id, u32 odd_x, u32 odd_y)
{
	u32 val, mask;

	val = DPP_Y_ODD(odd_y % 2) | DPP_X_ODD(odd_x % 2);
	mask = DPP_Y_ODD_MASK | DPP_X_ODD_MASK;
	dpp_write_mask(id, DPP_COM_SUB_CON2, val, mask);
}

static void
dpp_reg_set_csc_coef(u32 id, u32 std, u32 range, const unsigned long attr)
{
	u32 val, mask;
	u32 csc_id = DPP_CSC_IDX_BT601_625;
	u32 c00, c01, c02;
	u32 c10, c11, c12;
	u32 c20, c21, c22;
	const u16 (*csc_arr)[3][3];

	switch (std) {
	case EXYNOS_STANDARD_BT601_625:
		csc_id = DPP_CSC_IDX_BT601_625;
		break;
	case EXYNOS_STANDARD_BT601_625_UNADJUSTED:
		csc_id = DPP_CSC_IDX_BT601_625_UNADJUSTED;
		break;
	case EXYNOS_STANDARD_BT601_525:
		csc_id = DPP_CSC_IDX_BT601_525;
		break;
	case EXYNOS_STANDARD_BT601_525_UNADJUSTED:
		csc_id = DPP_CSC_IDX_BT601_525_UNADJUSTED;
		break;
	case EXYNOS_STANDARD_BT2020_CONSTANT_LUMINANCE:
		csc_id = DPP_CSC_IDX_BT2020_CONSTANT_LUMINANCE;
		break;
	case EXYNOS_STANDARD_BT470M:
		csc_id = DPP_CSC_IDX_BT470M;
		break;
	case EXYNOS_STANDARD_FILM:
		csc_id = DPP_CSC_IDX_FILM;
		break;
	case EXYNOS_STANDARD_ADOBE_RGB:
		csc_id = DPP_CSC_IDX_ADOBE_RGB;
		break;
	case EXYNOS_STANDARD_BT709:
		csc_id = DPP_CSC_IDX_BT709;
		break;
	case EXYNOS_STANDARD_BT2020:
		csc_id = DPP_CSC_IDX_BT2020;
		break;
	case EXYNOS_STANDARD_DCI_P3:
		csc_id = DPP_CSC_IDX_DCI_P3;
		break;
	default:
		range = EXYNOS_RANGE_LIMITED;
		cal_log_err(id, "invalid CSC type\n");
		cal_log_err(id, "BT601 with limited range is set as default\n");
	}

	if (test_bit(DPP_ATTR_ODMA, &attr))
		csc_arr = csc_r2y_3x3_t;
	else
		csc_arr = csc_y2r_3x3_t;

	/*
	 * The matrices are provided only for full or limited range
	 * and limited range is used as default.
	 */
	if (range == EXYNOS_RANGE_FULL)
		csc_id += 1;

	c00 = csc_arr[csc_id][0][0];
	c01 = csc_arr[csc_id][0][1];
	c02 = csc_arr[csc_id][0][2];

	c10 = csc_arr[csc_id][1][0];
	c11 = csc_arr[csc_id][1][1];
	c12 = csc_arr[csc_id][1][2];

	c20 = csc_arr[csc_id][2][0];
	c21 = csc_arr[csc_id][2][1];
	c22 = csc_arr[csc_id][2][2];

	mask = (DPP_CSC_COEF_H_MASK | DPP_CSC_COEF_L_MASK);
	val = (DPP_CSC_COEF_H(c01) | DPP_CSC_COEF_L(c00));
	dpp_write_mask(id, DPP_COM_CSC_COEF0, val, mask);

	val = (DPP_CSC_COEF_H(c10) | DPP_CSC_COEF_L(c02));
	dpp_write_mask(id, DPP_COM_CSC_COEF1, val, mask);

	val = (DPP_CSC_COEF_H(c12) | DPP_CSC_COEF_L(c11));
	dpp_write_mask(id, DPP_COM_CSC_COEF2, val, mask);

	val = (DPP_CSC_COEF_H(c21) | DPP_CSC_COEF_L(c20));
	dpp_write_mask(id, DPP_COM_CSC_COEF3, val, mask);

	mask = DPP_CSC_COEF_L_MASK;
	val = DPP_CSC_COEF_L(c22);
	dpp_write_mask(id, DPP_COM_CSC_COEF4, val, mask);

	cal_log_debug(id, "---[%s CSC Type: std=%d, rng=%d]---\n",
		test_bit(DPP_ATTR_ODMA, &attr) ? "R2Y" : "Y2R", std, range);
	cal_log_debug(id, "0x%4x  0x%4x  0x%4x\n", c00, c01, c02);
	cal_log_debug(id, "0x%4x  0x%4x  0x%4x\n", c10, c11, c12);
	cal_log_debug(id, "0x%4x  0x%4x  0x%4x\n", c20, c21, c22);
}

static void
dpp_reg_set_csc_params(u32 id, u32 std, u32 range, const unsigned long attr)
{
	u32 type, hw_range, mode, val, mask;

	mode = DPP_CSC_MODE_HARDWIRED;

	switch (std) {
	case EXYNOS_STANDARD_UNSPECIFIED:
		type = DPP_CSC_TYPE_BT601;
		cal_log_debug(id, "unspecified CSC type! -> BT_601\n");
		break;
	case EXYNOS_STANDARD_BT709:
		type = DPP_CSC_TYPE_BT709;
		break;
	case EXYNOS_STANDARD_BT601_625:
	case EXYNOS_STANDARD_BT601_625_UNADJUSTED:
	case EXYNOS_STANDARD_BT601_525:
	case EXYNOS_STANDARD_BT601_525_UNADJUSTED:
		type = DPP_CSC_TYPE_BT601;
		break;
	case EXYNOS_STANDARD_BT2020:
		type = DPP_CSC_TYPE_BT2020;
		break;
	case EXYNOS_STANDARD_DCI_P3:
		type = DPP_CSC_TYPE_DCI_P3;
		break;
	default:
		type = DPP_CSC_TYPE_BT601;
		mode = DPP_CSC_MODE_CUSTOMIZED;
		break;
	}

	if (test_bit(DPP_ATTR_ODMA, &attr))
		mode = DPP_CSC_MODE_CUSTOMIZED;

	/*
	 * DPP hardware supports full or limited range.
	 * Limited range is used as default
	 */
	if (range == EXYNOS_RANGE_FULL)
		hw_range = DPP_CSC_RANGE_FULL;
	else if (range == EXYNOS_RANGE_LIMITED)
		hw_range = DPP_CSC_RANGE_LIMITED;
	else
		hw_range = DPP_CSC_RANGE_LIMITED;

	val = type | hw_range | mode;
	mask = (DPP_CSC_TYPE_MASK | DPP_CSC_RANGE_MASK | DPP_CSC_MODE_MASK);
	dpp_write_mask(id, DPP_COM_CSC_CON, val, mask);

	if (mode == DPP_CSC_MODE_CUSTOMIZED)
		dpp_reg_set_csc_coef(id, std, range, attr);
}

static void dpp_reg_set_h_coef(u32 id, u32 cid, u32 h_ratio, bool use_dma)
{
	int i, j, sc_ratio;

	if (h_ratio <= DPP_SC_RATIO_MAX)
		sc_ratio = 0;
	else if (h_ratio <= DPP_SC_RATIO_7_8)
		sc_ratio = 1;
	else if (h_ratio <= DPP_SC_RATIO_6_8)
		sc_ratio = 2;
	else if (h_ratio <= DPP_SC_RATIO_5_8)
		sc_ratio = 3;
	else if (h_ratio <= DPP_SC_RATIO_4_8)
		sc_ratio = 4;
	else if (h_ratio <= DPP_SC_RATIO_3_8)
		sc_ratio = 5;
	else
		sc_ratio = 6;

	for (i = 0; i < 9; i++) {
		for (j = 0; j < 8; j++) {
			if (use_dma)
				cal_dma_write(id, DPP_H_COEF(cid, i, j),
					h_coef_8t[sc_ratio][i][j], SFRDMA_SUBIP_SCL_COEF);
			else
				coef_write(id, DPP_H_COEF(cid, i, j),
					h_coef_8t[sc_ratio][i][j]);
		}
	}
}

static void dpp_reg_set_v_coef(u32 id ,u32 cid, u32 v_ratio, bool use_dma)
{
	int i, j, sc_ratio;

	if (v_ratio <= DPP_SC_RATIO_MAX)
		sc_ratio = 0;
	else if (v_ratio <= DPP_SC_RATIO_7_8)
		sc_ratio = 1;
	else if (v_ratio <= DPP_SC_RATIO_6_8)
		sc_ratio = 2;
	else if (v_ratio <= DPP_SC_RATIO_5_8)
		sc_ratio = 3;
	else if (v_ratio <= DPP_SC_RATIO_4_8)
		sc_ratio = 4;
	else if (v_ratio <= DPP_SC_RATIO_3_8)
		sc_ratio = 5;
	else
		sc_ratio = 6;

	for (i = 0; i < 9; i++) {
		for (j = 0; j < 4; j++) {
			if (use_dma)
				cal_dma_write(id, DPP_V_COEF(cid, i, j),
					v_coef_4t[sc_ratio][i][j], SFRDMA_SUBIP_SCL_COEF);
			else
				coef_write(id, DPP_V_COEF(cid, i, j),
					v_coef_4t[sc_ratio][i][j]);
		}
	}
}

static void dpp_reg_set_scale_ratio(u32 id, struct dpp_params_info *p)
{
	u32 coef_id = (id % DPP_PER_DPUF) / 2;
	u32 val = 0x0;

	val = DPP_SCL_ENABLE(p->is_scale) | DPP_SCL_COEF_SEL(coef_id);

	dpp_write(id, DPP_COM_SCL_CTRL, val);

	if (p->is_scale) {
		dpp_write(id, DPP_COM_SCL_MAIN_H_RATIO, DPP_SCL_H_RATIO(p->h_ratio));
		dpp_write(id, DPP_COM_SCL_MAIN_V_RATIO, DPP_SCL_V_RATIO(p->v_ratio));

		dpp_reg_set_h_coef(id, coef_id, p->h_ratio, p->sfr_dma_en);
		dpp_reg_set_v_coef(id, coef_id, p->v_ratio, p->sfr_dma_en);
	}

	cal_log_debug(id, "coef_id : %d h_ratio : %#x, v_ratio : %#x\n",
			coef_id, p->h_ratio, p->v_ratio);
}

static void dpp_reg_set_scl_pos(u32 id, struct dpp_params_info *p)
{
	u32 padding = 4; /* split case : padding is fixed to 4 */
	u32 scl_pos_val = 0, scl_pos_mask = 0;

	/* Initialize setting of initial phase */
	dpp_write_mask(id, DPP_COM_SCL_HPOSITION, DPP_SCL_HPOS(0),
			DPP_SCL_HPOS_MASK);
	dpp_write_mask(id, DPP_COM_SCL_VPOSITION, DPP_SCL_VPOS(0),
			DPP_SCL_VPOS_MASK);

	if (p->split) { /* except EXYNOS_SPLIT_NONE */
		if ((p->split == DPP_SPLIT_LEFT) || (p->split == DPP_SPLIT_RIGHT)) { /* landscape */
			if (p->src.w == p->dst.w) /* No scale */
				padding = 0;

			if (p->need_scaler_pos) {
				if (p->has_fraction) {
					struct dpp_original_size *orig_size = &p->original_size;
					u32 pos_f = 0;
					pos_f = (orig_size->src_w << 20);
					pos_f /= orig_size->dst_w;
					if (orig_size->dst_w >= p->dst.w)
						pos_f *= (orig_size->dst_w - p->dst.w);
					pos_f &= 0xfffff;
					scl_pos_val = DPP_POS_F(pos_f);
					scl_pos_mask = DPP_POS_F_MASK;
					cal_log_debug(id, "calculated f_pos: %u\n", pos_f);
				}
				scl_pos_val |= DPP_POS_I(padding);
				scl_pos_mask |= DPP_POS_I_MASK;
				dpp_write_mask(id, DPP_COM_SCL_HPOSITION, scl_pos_val, scl_pos_mask);
			}
		} else { /* portrait */
			if (p->src.h == p->dst.h) /* No scale */
				padding = 0;

			if (p->need_scaler_pos) {
				if (p->has_fraction) {
					struct dpp_original_size *orig_size = &p->original_size;
					u32 pos_f = 0;
					pos_f = (orig_size->src_h << 20);
					pos_f /= orig_size->dst_h;
					if (orig_size->dst_h >= p->dst.h)
						pos_f *= (orig_size->dst_h - p->dst.h);
					pos_f &= 0xfffff;
					scl_pos_val = DPP_POS_F(pos_f);
					scl_pos_mask = DPP_POS_F_MASK;
					cal_log_debug(id, "calculated f_pos: %u\n", pos_f);
				}
				scl_pos_val |= DPP_POS_I(padding);
				scl_pos_mask |= DPP_POS_I_MASK;
				dpp_write_mask(id, DPP_COM_SCL_VPOSITION, scl_pos_val, scl_pos_mask);
			}
		}

		cal_log_debug(id, "split : %d , rotation : %d\n",
				p->split, p->rot);
		cal_log_debug(id, "DPP_COM_SCL_H/VPOSITION = 0x%08x, 0x%08x)\n",
				dpp_read(id, DPP_COM_SCL_HPOSITION),
				dpp_read(id, DPP_COM_SCL_VPOSITION));
	}
}

static void dpp_reg_set_img_size(u32 id, u32 w, u32 h, bool use_dma)
{
	if (use_dma)
		cal_dma_write(id, DPP_COM_IMG_SIZE,
			      DPP_IMG_HEIGHT(h) | DPP_IMG_WIDTH(w),
			      SFRDMA_SUBIP_DPP);
	else
		dpp_write(id, DPP_COM_IMG_SIZE, DPP_IMG_HEIGHT(h) | DPP_IMG_WIDTH(w));

}

static void dpp_reg_set_scaled_img_size(u32 id, u32 w, u32 h, bool use_dma)
{
	if (use_dma)
		cal_dma_write(id, DPP_COM_SCL_SCALED_IMG_SIZE,
			      DPP_SCL_SCALED_IMG_HEIGHT(h) | DPP_SCL_SCALED_IMG_WIDTH(w),
			      SFRDMA_SUBIP_DPP);
	else
		dpp_write(id, DPP_COM_SCL_SCALED_IMG_SIZE,
			  DPP_SCL_SCALED_IMG_HEIGHT(h) | DPP_SCL_SCALED_IMG_WIDTH(w));

}

void hdrc_reg_set_mul_con(u32 id, u32 en);
void dpp_reg_set_hdr_mul_con(u32 id, u32 en)
{
	hdrc_reg_set_mul_con(id, en);
}

static void dpp_reg_set_bext_mode(u32 id, u32 mode)
{
	dpp_write_mask(id, DPP_COM_IO_CON, mode, DPP_BEXT_MODE_MASK);
}

static void dpp_reg_set_alpha_type(u32 id, u32 type)
{
	dpp_write_mask(id, DPP_COM_IO_CON, type, DPP_ALPHA_SEL_MASK);
}

static void dpp_reg_set_format(u32 id, u32 fmt)
{
	dpp_write_mask(id, DPP_COM_IO_CON, DPP_IMG_FORMAT(fmt),
			DPP_IMG_FORMAT_MASK);
}

static void dpp_reg_set_bpc_mode(u32 id, u32 bpc)
{
	u32 val = bpc > 8 ? DPP_10BPC_MODE : 0;

	dpp_write_mask(id, DPP_COM_IO_CON, val, DPP_BPC_MODE_MASK);
}

/****************** HDR_COMM CAL functions ******************/

static void hdrc_reg_set_linecnt(u32 id, u32 en)
{
	if (en)
		hdr_comm_write_mask(id, LSI_COMM_LC_CON,
				COMM_LC_MODE(0) | COMM_LC_EN(1),
				COMM_LC_MODE_MASK | COMM_LC_EN_MASK);
	else
		hdr_comm_write_mask(id, LSI_COMM_LC_CON, COMM_LC_EN(0),
				COMM_LC_EN_MASK);

}

static void hdrc_reg_set_bpc_mode(u32 id, u32 bpc)
{
	u32 val = bpc > 8 ? COMM_10BPC_MODE : 0;

	hdr_comm_write_mask(id, LSI_COMM_IO_CON, val,
			COMM_BPC_MODE_MASK);
}

static void hdrc_reg_set_format(u32 id, u32 fmt)
{
	hdr_comm_write_mask(id, LSI_COMM_IO_CON, COMM_IMG_FORMAT(fmt),
			COMM_IMG_FORMAT_MASK);
}

/*
 * 0: disable
 * 1: enable de-multiplication before HDR and re-multiplication after
 */
void hdrc_reg_set_mul_con(u32 id, u32 en)
{
	hdr_comm_write(id, LSI_COMM_HDR_CON, COMM_MULT_EN(en));
}

void hdrc_reg_set_dither_en(u32 id, u32 en)
{
	hdr_comm_write_mask(id, LSI_COMM_DITH_CON, COMM_DITH_EN(en),
			COMM_DITH_EN_MASK);
}

/* TODO: static */
void hdrc_reg_set_dither_mask_sel(u32 id, u32 sel)
{
	hdr_comm_write_mask(id, LSI_COMM_DITH_CON, COMM_DITH_MASK_SEL(sel),
			COMM_DITH_MASK_SEL_MASK);
}

/* TODO: static */
void hdrc_reg_set_dither_mask_spin(u32 id, u32 spin)
{
	hdr_comm_write_mask(id, LSI_COMM_DITH_CON, COMM_DITH_MASK_SPIN(spin),
			COMM_DITH_MASK_SPIN_MASK);
}

static void hdrc_reg_set_pslave_err(u32 id, u32 en)
{
	u32 val;

	val = en ? COMM_PSLVERR_EN : 0;
	hdr_comm_write(id, LSI_COMM_PSLVERR_CON, val);
}

/* TODO: static */
void hdrc_reg_set_aosp_en(u32 id, u32 en)
{
	hdr_comm_write_mask(id, LSI_COMM_AOSP_EN, COMM_AOSP_EN(en),
			COMM_AOSP_EN_MASK);
}

static void hdrc_reg_set_img_size(u32 id, u32 w, u32 h)
{
	hdr_comm_write(id, LSI_COMM_SIZE,
			COMM_SFR_VSIZE(h) | COMM_SFR_HSIZE(w));
}

/* AOSP COEF + OFFS */
void hdrc_reg_set_aosp_coef(u32 id, s32 coeff[3][3], s32 offs[3], bool use_dma)
{
	int i, j;

	/*
	 * |Rout| = |C00 C01 C02| |Rin| + |offset0|
	 * |Gout| = |C10 C11 C12| |Gin| + |offset1|
	 * |Bout| = |C20 C21 C22| |Bin| + |offset2|
	 */

	if (use_dma) {
		for (i = 0; i < 3; i++) {
			for (j = 0; j < 3; j++) {
				cal_dma_write(id, LSI_COMM_AOSP_COEF(i * 3 + j),
					coeff[i][j], SFRDMA_SUBIP_HDR_COMM);
			}
		}
	} else {
		for (i = 0; i < 3; i++) {
			for (j = 0; j < 3; j++) {
				hdr_comm_write(id, LSI_COMM_AOSP_COEF(i * 3 + j),
						coeff[i][j]);
			}
		}
	}

	cal_log_debug(0, "--[ L%d: AOSP COEF Matrix: 3 x 3 + offs ]--\n", id);
	cal_log_debug(0, "0x%04x  0x%04x  0x%04x, 0x%04x\n",
			coeff[0][0], coeff[0][1], coeff[0][2], offs[0]);
	cal_log_debug(0, "0x%04x  0x%04x  0x%04x, 0x%04x\n",
			coeff[1][0], coeff[1][1], coeff[1][2], offs[1]);
	cal_log_debug(0, "0x%04x  0x%04x  0x%04x, 0x%04x\n",
			coeff[2][0], coeff[2][1], coeff[2][2], offs[2]);
}

/* TODO: static */
u32 hdrc_reg_get_dither_line_cnt(u32 id)
{
	u32 val;

	val = hdr_comm_read(id, LSI_COMM_DITH_LINE_CNT);

	return COMM_SFR_LINE_CNT_GET(val);
}

/* TODO: static */
u32 hdrc_reg_get_dither_dbg_data(u32 id)
{
	u32 val;

	val = hdr_comm_read(id, LSI_COMM_DITH_DBG_DATA);

	return val;
}

static void hdrc_reg_set_hdr_bypass(u32 id, bool bypass)
{
	u32 val = bypass ? 1 : 0;

	hdr_comm_write(id, LSI_COMM_HDR_BYPASS, COMM_HDR_BYPASS(val));
}

/********** IDMA and ODMA combination CAL functions **********/
/*
 * P0_STRIDE : Y(or RGB), SAJC header, SBWC-Y header w-stride
 * P1_STRIDE : C, SAJC payload, SBWC-Y payload w-stride
 * P2_STRIDE : SBWC-C header w-stride
 * P3_STRIDE : SBWC-C payload w-stride
 */
static void dma_reg_set_stride(u32 id, struct dpp_params_info *p, const unsigned long attr)
{
	u32 val, offset, i;

	offset = DMA_SRC_STRIDE_0;
	for (i = 0; i < MAX_PLANE_ADDR_CNT; ++i) {
		val = p->stride[i] ? DMA_STRIDE(p->stride[i]) | DMA_STRIDE_SEL : 0;
		dma_write(id, offset, val);
		offset += DMA_SRC_STRIDE_OFFSET;
	}
}

/*
 * P0 : Y(or RGB), SAJC header, SBWC-Y header base address
 * P1 : C, SAJC payload, SBWC-Y payload base address
 * P2 : SBWC-C header base address
 * P3 : SBWC-C payload base address
 */
static void dma_reg_set_base_addr(u32 id, struct dpp_params_info *p,
		const unsigned long attr)
{
	dma_write(id, DMA_BASEADDR_P0, p->addr[0]);
	dma_write(id, DMA_BASEADDR_P1, p->addr[1]);
	if (p->comp_type == COMP_TYPE_SBWC || p->comp_type == COMP_TYPE_SBWCL) {
		dma_write(id, DMA_BASEADDR_P2, p->addr[2]);
		dma_write(id, DMA_BASEADDR_P3, p->addr[3]);
	}

	cal_log_debug(id, "base addr p0(%pad) p1(%pad) p2(%pad) p3(%pad)\n",
			&p->addr[0], &p->addr[1], &p->addr[2], &p->addr[3]);
}

/********** IDMA, ODMA, DPP and WB MUX combination CAL functions **********/
static void dma_dpp_reg_set_coordinates(u32 id, struct dpp_params_info *p,
		const unsigned long attr)
{
	if (test_bit(DPP_ATTR_IDMA, &attr)) {
		idma_reg_set_coordinates(id, &p->src, p->sfr_dma_en);

		if (test_bit(DPP_ATTR_DPP, &attr)) {
			dpp_reg_set_crop_odd_offs(id, p->src.x, p->src.y);
			hdrc_reg_set_img_size(id, p->dst.w, p->dst.h);
			if (p->rot > DPP_ROT_180)
				dpp_reg_set_img_size(id, p->src.h, p->src.w, p->sfr_dma_en);
			else
				dpp_reg_set_img_size(id, p->src.w, p->src.h, p->sfr_dma_en);
		}

		if (test_bit(DPP_ATTR_SCALE, &attr)) {
			dpp_reg_set_scl_pos(id, p);
			dpp_reg_set_scaled_img_size(id, p->dst.w, p->dst.h, p->sfr_dma_en);
		}
	} else if (test_bit(DPP_ATTR_ODMA, &attr)) {
		odma_reg_set_coordinates(id, &p->src);
		if (test_bit(DPP_ATTR_DPP, &attr))
			dpp_reg_set_img_size(id, p->src.w, p->src.h, false);
	}
}

static int dma_dpp_reg_set_format(u32 id, struct dpp_params_info *p,
		const unsigned long attr)
{
	const struct dpu_fmt *fmt_info = &p->fmt_info;
	u32 alpha_type = (fmt_info->len_alpha > 0) ? DPP_ALPHA_PER_PIXEL : DPP_ALPHA_PER_FRAME;

	if (test_bit(DPP_ATTR_IDMA, &attr)) {
		idma_reg_set_format(id, fmt_info->dma_fmt);
		if (test_bit(DPP_ATTR_DPP, &attr)) {
			dpp_reg_set_bpc_mode(id, p->bpc);
			hdrc_reg_set_bpc_mode(id, p->bpc);
			hdrc_reg_set_hdr_bypass(id, !p->hdr_en);
			dpp_reg_set_bext_mode(id, DPP_BEXT_ZERO_PADDING);
			dpp_reg_set_alpha_type(id, alpha_type);
			dpp_reg_set_format(id, fmt_info->dpp_fmt);
			hdrc_reg_set_format(id, fmt_info->dpp_fmt);
		}
	} else if (test_bit(DPP_ATTR_ODMA, &attr)) {
		odma_reg_set_format(id, fmt_info->dma_fmt);
		if (test_bit(DPP_ATTR_DPP, &attr)) {
			dpp_reg_set_bpc_mode(id, p->bpc);
			dpp_reg_set_uv_offset(id, 0, 0);
			dpp_reg_set_alpha_type(id, alpha_type);
			dpp_reg_set_format(id, fmt_info->dpp_fmt);
		}
	}

	return 0;
}

/* trs_idx is valid 8 ~ 15 for each VOTF in pamir. */
static void idma_reg_set_votf(u32 id, u32 en, u32 buf_idx, u32 rcv_num)
{
	u32 trs_id = id % DPP_PER_DPUF + DPP_PER_DPUF;

	if (en) {
		dma_write_mask_nocache(id, RDMA_RECOVERY_CTRL, 1, IDMA_RECOVERY_EN);
		dma_write_mask_nocache(id, RDMA_RECOVERY_CTRL, IDMA_RECOVERY_NUM(rcv_num),
				IDMA_RECOVERY_NUM_MASK);
		dma_write_mask_nocache(id, RDMA_VOTF_EN, IDMA_VOTF_TRS_IDX(trs_id),
				IDMA_VOTF_TRS_IDX_MASK);
		dma_write_mask_nocache(id, RDMA_VOTF_EN, IDMA_VOTF_RBUF_IDX(buf_idx),
				IDMA_VOTF_RBUF_IDX_MASK);
		dma_write_mask_nocache(id, RDMA_VOTF_EN, IDMA_VOTF_HALF_CONN_MODE,
				IDMA_VOTF_EN_MASK);
	} else
		idma_reg_set_votf_disable(id);

}

/******************** EXPORTED DPP CAL APIs ********************/
/*
 * When LCD is turned on in the bootloader, sometimes the hardware state of
 * DPU_DMA is not cleaned up normally while booting up the kernel.
 * At this time, the hardware may go into abnormal state, so it needs to reset
 * hardware. However, if it resets every time, it could have an overhead, so
 * it's better to reset once.
 */
void dpp_reg_init(u32 id, const unsigned long attr)
{
	if (test_bit(DPP_ATTR_SRAMC, &attr)) {
		sramc_reg_set_pslave_err(id, 1);
		sramc_reg_set_mode_enable(id, 0);
	}

	if (test_bit(DPP_ATTR_IDMA, &attr) &&
			dma_read(id, RDMA_IRQ_STATUS) & IDMA_IRQ_STATUS_DEADLOCK) {
		idma_reg_set_sw_reset(id);
		idma_reg_wait_sw_reset_status(id);
	}

	if (test_bit(DPP_ATTR_ODMA, &attr) &&
			dma_read(id, WDMA_IRQ_STATUS) & ODMA_IRQ_STATUS_DEADLOCK) {
		odma_reg_set_sw_reset(id);
		odma_reg_wait_sw_reset_status(id);
	}

	dpp_reg_enable_all_irqs(id, attr);

	if (dpp_reg_check_cached(id))
		return;

	if (test_bit(DPP_ATTR_IDMA, &attr)) {
		/* TODO: clock gating will be enabled */
		idma_reg_set_sram_clk_gate_en(id, 0);
		idma_reg_set_dynamic_gating_en_all(id, 0);
		idma_reg_set_frame_alpha(id, 0xFF);
		idma_reg_set_pslave_err(id, 1);
	}

	if (test_bit(DPP_ATTR_DPP, &attr)) {
		dpp_reg_set_linecnt(id, 1);
		dpp_reg_set_pslave_err(id, 1);
	}

	if (test_bit(DPP_ATTR_HDR_COMM, &attr)) {
		hdrc_reg_set_linecnt(id, 1);
		hdrc_reg_set_pslave_err(id, 1);
		hdrc_reg_set_hdr_bypass(id, true); /* disable if customer's HDR is used */
	}

	if (test_bit(DPP_ATTR_ODMA, &attr)) {
		odma_reg_set_dynamic_gating_en_all(id, 0);
		odma_reg_set_frame_alpha(id, 0xFF);
		odma_reg_set_pslave_err(id, 1);
	}
}

int dpp_reg_deinit(u32 id, bool reset, const unsigned long attr)
{
	if (test_bit(DPP_ATTR_SRAMC, &attr)) {
		sramc_reg_set_mode_enable(id, 0);
	}

	dpp_reg_disable_all_irqs(id, attr);

	if (reset) {
		if (test_bit(DPP_ATTR_IDMA, &attr)) {
			idma_reg_set_sw_reset(id);
			if (idma_reg_wait_sw_reset_status(id))
				return -1;
		}
		if (test_bit(DPP_ATTR_DPP, &attr)) {
			dpp_reg_set_sw_reset(id);
			if (dpp_reg_wait_sw_reset_status(id))
				return -1;
		}
		if (test_bit(DPP_ATTR_ODMA, &attr)) {
			odma_reg_set_sw_reset(id);
			if (odma_reg_wait_sw_reset_status(id))
				return -1;
		}
	}

	return 0;
}

#if defined(DMA_BIST)
static const u32 pattern_data[] = {
	0xffffffff,
	0xffffffff,
	0xffffffff,
	0xffffffff,
	0x000000ff,
	0x000000ff,
	0x000000ff,
	0x000000ff,
};
#endif

static u32 dpp_reg_get_csc_standard(struct dpp_params_info *p)
{
	if (p->csc_standard != EXYNOS_STANDARD_UNSPECIFIED)
		return p->csc_standard;
	return p->standard;
}

/* TODO: fix HDR */
void dpp_reg_configure_params(u32 id, struct dpp_params_info *p,
		const unsigned long attr)
{
	const struct dpu_fmt *fmt = &p->fmt_info;

	if (test_bit(DPP_ATTR_SRAMC, &attr))
		sramc_reg_set_rsc_config(id, p);

	if (test_bit(DPP_ATTR_CSC, &attr) && IS_YUV(fmt)) {
		u32 std = dpp_reg_get_csc_standard(p);
		dpp_reg_set_csc_params(id, std, p->range, attr);
	}

	if (test_bit(DPP_ATTR_SCALE, &attr))
		dpp_reg_set_scale_ratio(id, p);

	/* configure coordinates and size of IDMA, DPP, ODMA and WB MUX */
	dma_dpp_reg_set_coordinates(id, p, attr);

	if (test_bit(DPP_ATTR_ROT, &attr) || test_bit(DPP_ATTR_FLIP, &attr))
		idma_reg_set_rotation(id, p->rot);

	/* configure base address of IDMA and ODMA */
	if (test_bit(DPP_ATTR_IDMA, &attr) || test_bit(DPP_ATTR_ODMA, &attr))
		dma_reg_set_base_addr(id, p, attr);

	/* configure w-stride for IDMA and ODMA */
	if (test_bit(DPP_ATTR_IDMA, &attr) || test_bit(DPP_ATTR_ODMA, &attr))
		dma_reg_set_stride(id, p, attr);

	if (test_bit(DPP_ATTR_BLOCK, &attr))
		idma_reg_set_block_mode(id, p->is_block, p->block.x, p->block.y,
				p->block.w, p->block.h);

	/* configure image format of IDMA, DPP, ODMA and WB MUX */
	dma_dpp_reg_set_format(id, p, attr);

	if (test_bit(DPP_ATTR_SAJC, &attr) || test_bit(DPP_ATTR_SBWC, &attr))
		idma_reg_set_comp(id, p);

	/*
	 * To check HW stuck
	 * dead_lock min: 17ms (17ms: 1-frame time, rcv_time: 1ms)
	 * but, the worst-case DVFS switch(ex: 89 <-> 800 Mhz)
	 * and + alpha have been considered
	 */
	idma_reg_set_deadlock(id, 1, p->rcv_num * 200);

#if defined(DMA_BIST)
	idma_reg_set_test_pattern(id, 0, pattern_data);
#endif

	idma_reg_set_votf(id, p->votf_en, p->votf_buf_idx, p->rcv_num);

	/* vOTF output config */
	if (test_bit(DPP_ATTR_ODMA, &attr)) {
		if (p->votf_o_en) {
			votf_reg_set_tws(id, 0, p->votf_o_mfc_addr);
			votf_reg_set_mode(id, 0, 1); // tws0, half connection mode

			votf_reg_set_tws(id, 1, p->votf_o_mfc_addr);
			votf_reg_set_mode(id, 1, 1); // tws1, half connection mode

			votf_reg_set_tws(id, 2, p->votf_o_mfc_addr);
			votf_reg_set_mode(id, 2, 1); // tws2, half connection mode
		}
		odma_reg_set_votf(id, p->votf_o_en, p->votf_o_idx);
	}
}

u32 dpp_reg_get_irq_and_clear(u32 id)
{
	cal_log_debug(id, "no dpp irq, only dma irq\n");

	return 0;
}

/*
 * CFG_ERR is cleared when clearing pending bits
 * So, get cfg_err first, then clear pending bits
 */
u32 idma_reg_get_irq_and_clear(u32 id)
{
	u32 val;

	val = dma_read(id, RDMA_IRQ_STATUS);
	idma_reg_print_irqs_msg(id, val);
	idma_reg_clear_irq(id, val);

	return val;
}

u32 odma_reg_get_irq_and_clear(u32 id)
{
	u32 val;

	val = dma_read(id, WDMA_IRQ_STATUS);
	odma_reg_print_irqs_msg(id, val);
	odma_reg_clear_irq(id, val);

	return val;
}

void dpp_reg_enable_all_irqs(u32 id, const unsigned long attr)
{
	if (test_bit(DPP_ATTR_IDMA, &attr)) {
		idma_reg_set_irq_unmask(id, true);
		idma_reg_enable_irq(id, true);
	}
	if (test_bit(DPP_ATTR_ODMA, &attr)) {
		odma_reg_set_irq_unmask(id, true);
		odma_reg_enable_irq(id, true);
	}
}

void dpp_reg_disable_all_irqs(u32 id, const unsigned long attr)
{
	if (test_bit(DPP_ATTR_IDMA, &attr)) {
		idma_reg_enable_irq(id, false);
		idma_reg_clear_irq(id, IDMA_IRQ_STATUS_ALL_CLEAR);
		idma_reg_set_irq_unmask(id, false);
	}
	if (test_bit(DPP_ATTR_ODMA, &attr)) {
		odma_reg_enable_irq(id, false);
		odma_reg_clear_irq(id, ODMA_IRQ_STATUS_ALL_CLEAR);
		odma_reg_set_irq_unmask(id, false);
	}
}

void votf_reg_set_global_init(u32 fid, u32 votf_base_addr, bool en)
{
	u32 id = DPP_PER_DPUF * fid;

	votf_reg_set_ring_clock_enable(id, en);
	if (en) {
		votf_reg_set_ring_enable(id, 1);
		votf_reg_set_local_ip(id, votf_base_addr);
		votf_reg_set_immediate_mode(id, 1);
		votf_reg_set_a(id, 1);
	}
}

/* trs_idx is valid 8 ~ 15 for each VOTF in pamir. */
void votf_reg_init_trs(u32 fid)
{
	u32 id = DPP_PER_DPUF * fid;
	u32 trs_id, i;

	for (i = 8; i < 16; ++i) {
		trs_id = i % DPP_PER_DPUF + DPP_PER_DPUF;

		votf_write(id, C2S_TRS_ENABLE(trs_id), VOTF_TRS_EN);
		votf_write(id, C2S_CON_LOST_RECOVER_CONFIG(trs_id),
				VOTF_CON_LOST_FLUSH_EN | VOTF_CON_LOST_RECOVER_EN);
		votf_write(id, C2S_TRS_LIMIT(trs_id), VOTF_TRS_LIMIT_NUM);
		votf_write(id, C2S_TOKEN_CROP_START(trs_id), 0);
		votf_write(id, C2S_CROP_ENABLE(trs_id), 0);
		votf_write(id, C2S_LINE_IN_FIRST_TOKEN(trs_id), 0x01);
		votf_write(id, C2S_LINE_IN_TOKEN(trs_id), 0x01);
		votf_write(id, C2S_LINE_COUNT(trs_id), VOTF_LINE_CNT);
	}
}

void idma_reg_set_votf_disable(u32 id)
{
	dma_write_mask_nocache(id, RDMA_VOTF_EN, IDMA_VOTF_DISABLE, IDMA_VOTF_EN_MASK);
}

static void dpp_reg_dump_ch_data(int id, enum dpp_reg_area reg_area,
					const u32 sel[], u32 cnt)
{
	/* TODO: This will be implemented in the future */
}

static void dma_reg_dump_com_debug_regs(int id)
{
	static bool checked;
	const u32 sel_glb[99] = {
		0x0000, 0x0001, 0x0005, 0x0009, 0x000D, 0x000E, 0x0020, 0x0021,
		0x0025, 0x0029, 0x002D, 0x002E, 0x0040, 0x0041, 0x0045, 0x0049,
		0x004D, 0x004E, 0x0060, 0x0061, 0x0065, 0x0069, 0x006D, 0x006E,
		0x0080, 0x0081, 0x0082, 0x0083, 0x00C0, 0x00C1, 0x00C2, 0x00C3,
		0x0100, 0x0101, 0x0200, 0x0201, 0x0202, 0x0300, 0x0301, 0x0302,
		0x0303, 0x0304, 0x0400, 0x4000, 0x4001, 0x4005, 0x4009, 0x400D,
		0x400E, 0x4020, 0x4021, 0x4025, 0x4029, 0x402D, 0x402E, 0x4040,
		0x4041, 0x4045, 0x4049, 0x404D, 0x404E, 0x4060, 0x4061, 0x4065,
		0x4069, 0x406D, 0x406E, 0x4100, 0x4101, 0x4200, 0x4201, 0x4300,
		0x4301, 0x4302, 0x4303, 0x4304, 0x4400, 0x8080, 0x8081, 0x8082,
		0x8083, 0x80C0, 0x80C1, 0x80C2, 0x80C3, 0x8100, 0x8101, 0x8201,
		0x8202, 0x8300, 0x8301, 0x8302, 0x8303, 0x8304, 0x8400, 0xC000,
		0xC001, 0xC002, 0xC005
	};

	cal_log_info(id, "%s: checked = %d\n", __func__, checked);
	if (checked)
		return;

	cal_log_info(id, "-< DMA COMMON DEBUG SFR >-\n");
	dpp_reg_dump_ch_data(id, REG_AREA_DMA_COM, sel_glb, 99);

	checked = true;
}

static void dma_reg_dump_debug_regs(int id)
{
	/* TODO: This will be implemented in EVT1 */
}

static void dpp_reg_dump_debug_regs(int fid, void __iomem *debug_regs)
{
	cal_log_info(fid, "=== DPUF%d DEBUG SFR DUMP ===\n", fid);
	dpu_print_hex_dump(debug_regs, debug_regs + 0x0000, 0x48);
}

static void scl_coef_dump_regs(int fid, void __iomem *scl_coef_base_regs)
{
	int i;

	cal_log_info(fid, "=== DPUF%d SCALE COEF SFR DUMP ===\n", fid);
	for (i = 0; i < 4; i++)
		dpu_print_hex_dump(scl_coef_base_regs, scl_coef_base_regs +
				SCL_COEF_OFFS(i), 0x20);

	cal_log_info(fid, "=== DPUF%d SCALE COEF SHADOW SFR DUMP ===\n", fid);
	for (i = 0; i < 4; i++)
		dpu_print_hex_dump(scl_coef_base_regs, scl_coef_base_regs +
				SCL_COEF_OFFS(i) + DPP_SCL_SHD_OFFSET, 0x20);
}

static void votf_dump_regs(int fid, void __iomem *votf_base_regs)
{
	int i;

	cal_log_info(fid, "=== DPUF%d GLOBAL VOTF SFR DUMP ===\n", fid);
	dpu_print_hex_dump(votf_base_regs, votf_base_regs, 0x30);

	/* tws_idx is valid 0 ~ 2 for each VOTF in pamir. */
	for (i = 0; i < 3; ++i) {
		cal_log_info(fid, "=== TWS%d VOTF SFR DUMP ===\n", fid);
		dpu_print_hex_dump(votf_base_regs,
				votf_base_regs + 0x100 + TWS_OFFSET(i), 0x1c);
	}

	/* trs_idx is valid 8 ~ 15 for each VOTF in pamir. */
	for (i = 8; i < 16; ++i) {
		cal_log_info(fid, "=== TRS%d VOTF SFR DUMP ===\n", i);
		dpu_print_hex_dump(votf_base_regs,
				votf_base_regs + 0x300 + TRS_OFFSET(i), 0x2c);
	}
}

static void dma_dump_regs(u32 id, void __iomem *dma_regs)
{
	cal_log_info(id, "\n=== DPU_DMA%d SFR DUMP ===\n", id);

	dpu_print_hex_dump(dma_regs, dma_regs + 0x0000, 0x84);
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0100, 0x44);
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0180, 0x10);
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0200, 0x8);
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0300, 0x3C);
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0730, 0x20);

	cal_log_info(id, "=== DPU_DMA%d SHADOW SFR DUMP ===\n", id);
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0000 + DMA_SHD_OFFSET, 0x84);
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0100 + DMA_SHD_OFFSET, 0x44);
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0180 + DMA_SHD_OFFSET, 0x10);
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0200 + DMA_SHD_OFFSET, 0x8);
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0300 + DMA_SHD_OFFSET, 0x3C);
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0730 + DMA_SHD_OFFSET, 0x20);
}

void rcd_dma_dump_regs(u32 id, void __iomem *dma_regs)
{
	cal_log_info(id, "\n=== DPU_DMA(RCD) SFR DUMP ===\n");
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0000, 0x144);
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0300, 0x24);

	cal_log_info(id, "=== DPU_DMA(RCD) SHADOW SFR DUMP ===\n");
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0000 + DMA_SHD_OFFSET, 0x144);
	dpu_print_hex_dump(dma_regs, dma_regs + 0x0300 + DMA_SHD_OFFSET, 0x24);
}

static void dpp_dump_regs(u32 id, void __iomem *regs)
{
	cal_log_info(id, "=== DPP%d SFR DUMP ===\n", id);
	dpu_print_hex_dump(regs, regs + 0x0000, 0x9C);

	cal_log_info(id, "=== DPP%d SHADOW SFR DUMP ===\n", id);
	dpu_print_hex_dump(regs, regs + DPP_COM_SHD_OFFSET, 0x9C);
}

static void sramc_dump_regs(u32 id, void __iomem *regs)
{
	cal_log_info(id, "\n=== SRAMC%d SFR DUMP ===\n", id);
	dpu_print_hex_dump(regs, regs + 0x0000, 0x20);

	cal_log_info(id, "=== SRAMC%d SHADOW SFR DUMP ===\n", id);
	dpu_print_hex_dump(regs, regs + 0x0000 + SRAMC_L_COM_SHD_OFFSET, 0x20);
}

static void hdrc_dump_regs(u32 id, void __iomem *regs)
{
	cal_log_info(id, "\n=== HDR_COMM_L%d SFR DUMP ===\n", id);
	dpu_print_hex_dump(regs, regs + 0x0000, 0x60);

	cal_log_info(id, "=== HDR_COMM_L%d SHADOW SFR DUMP ===\n", id);
	dpu_print_hex_dump(regs, regs + LSI_COMM_SHD_OFFSET, 0x60);
}

bool idma_reg_check_outstanding_count(u32 id)
{
	u32 map_tlb[16] = {
		0, 0, 0, 0, 4, 4, 4, 4, 8, 8, 8, 8, 12, 12, 12, 12,
	};
	u32 wdata = (0x3 << 25) | GLB_DEBUG_EN;
	u32 new_id, rdata;

	new_id = map_tlb[id];
	dma_write(new_id, GLB_DEBUG_CTRL, wdata);
	rdata = dma_read(new_id, GLB_DEBUG_DATA);
	rdata &= GLB_OUTSTANDING_COUNT_MASK;

	if (rdata)
		pr_err("id=%d, outstanding count=0x%02x\n", id, rdata);

	return false; /* watchdog, just for log message */
}

void __dpp_common_dump(u32 fid, struct dpp_regs *regs)
{
	void __iomem *dpp_debug_base_regs = regs->dpp_debug_base_regs;
	void __iomem *scl_coef_base_regs = regs->scl_coef_base_regs;
	void __iomem *votf_base_regs = regs->votf_base_regs;

	dma_reg_dump_com_debug_regs(fid);
	dma_reg_dump_debug_regs(fid);
	if (dpp_debug_base_regs)
		dpp_reg_dump_debug_regs(fid, dpp_debug_base_regs);

	if (scl_coef_base_regs)
		scl_coef_dump_regs(fid, scl_coef_base_regs);

	if (votf_base_regs)
		votf_dump_regs(fid, votf_base_regs);
}

void __dpp_dump(u32 id, struct dpp_regs *regs)
{
	void __iomem *dpp_regs = regs->dpp_base_regs;
	void __iomem *dma_regs = regs->dma_base_regs;
	void __iomem *sramc_regs = regs->sramc_base_regs;
	void __iomem *hdr_comm_regs = regs->hdr_comm_base_regs;

	dma_dump_regs(id, dma_regs);

	dpp_dump_regs(id, dpp_regs);

	if (sramc_regs)
		sramc_dump_regs(id, sramc_regs);

	if (hdr_comm_regs)
		hdrc_dump_regs(id, hdr_comm_regs);
}

void __sfr_dma_dump(void __iomem *sfr_dma_regs)
{
	cal_log_info(0, "=== SFR_DMA SFR DUMP ===\n");
	dpu_print_hex_dump(sfr_dma_regs, sfr_dma_regs + 0x0000, 0x30c);

	cal_log_info(0, "=== SFR_DMA SHADOW SFR DUMP ===\n");
	dpu_print_hex_dump(sfr_dma_regs, sfr_dma_regs + EDMA_SHD_OFFSET + 0x0000, 0x30c);
}

void __rcd_dump(u32 id, struct dpp_regs *regs)
{
	void __iomem *dma_regs = regs->dma_base_regs;
	rcd_dma_dump_regs(id, dma_regs);
}

void dpp_reg_get_version(u32 id, struct ip_version *version)
{
	u32 val = dpp_read(id, DPP_COM_VERSION);

	version->major = HEXSTR2DEC(DPP_COM_VERSION_GET_MAJOR(val));
	version->minor = HEXSTR2DEC(DPP_COM_VERSION_GET_MINOR(val));
}

void idma_reg_get_version(u32 id, struct ip_version *version)
{
	u32 val = dma_read(id, GLB_DPU_DMA_VERSION);

	version->major = HEXSTR2DEC(GLB_DPU_DMA_VERSION_GET_MAJOR(val));
	version->minor = HEXSTR2DEC(GLB_DPU_DMA_VERSION_GET_MINOR(val));
};

/* Added for SFR_DMA feature in Quadra : dpu_dam_ */
static const u16 sfr_dma_baddr[] = {
	[REGS_DMA] 		= 0x0000,
	[REGS_DPP] 		= 0x0001,
	[REGS_SCL_COEF]		= 0x0002,
	[REGS_SRAMC] 		= 0x0003,
	[REGS_HDR_COMM]		= 0x0004,
};

static const u16 sfr_dma_laddr[REGS_DPP_TYPE_MAX][DPP_PER_DPUF * MAX_DPUF_CNT] = {
	[REGS_DMA]	= {0x0000, 0x1000, 0x2000, 0x3000,
			0x4000, 0x5000, 0x6000, 0x7000,
			0x0000, 0x1000, 0x2000, 0x3000,
			0x4000, 0x5000, 0x6000, 0x7000},
	[REGS_DPP]	= {0x0000, 0x1000, 0x2000, 0x3000,
			0x4000, 0x5000, 0x6000, 0x7000,
			0x0000, 0x1000, 0x2000, 0x3000,
			0x4000, 0x5000, 0x6000, 0x7000},
	[REGS_SCL_COEF]	= {0x0000, 0x0000, 0x0000, 0x0000,
			0x0000, 0x0000, 0x0000, 0x0000,
			0x0000, 0x0000, 0x0000, 0x0000,
			0x0000, 0x0000, 0x0000, 0x0000},
	[REGS_SRAMC]	= {0x0000, 0x1000, 0x2000, 0x3000,
			0x4000, 0x5000, 0x6000, 0x7000,
			0x0000, 0x1000, 0x2000, 0x3000,
			0x4000, 0x5000, 0x6000, 0x7000},
	[REGS_HDR_COMM]	= {0x0000, 0x1000, 0x2000, 0x3000,
			0x4000, 0x5000, 0x6000, 0x7000,
			0x0000, 0x1000, 0x2000, 0x3000,
			0x4000, 0x5000, 0x6000, 0x7000},
};

#if defined(CONFIG_SOC_S5E9965) && defined(CONFIG_BOARD_EMULATOR)
int cmu_reg_set_for_hybrid(u32 id)
{
	u32 addr;
	void __iomem *remap_reg;

	addr = 0x18000600; // CMU_DPUB
	remap_reg = ioremap(addr, 0x8);
	cal_log_info(id, "%x=0x%08x\n", (addr + 0x0), __raw_readl(remap_reg + 0x0));
	cal_log_info(id, "%x=0x%08x\n", (addr + 0x4), __raw_readl(remap_reg + 0x4));
	writel(0x10, (remap_reg + 0x0));
	usleep_range(100, 110);
	cal_log_info(id, "%x=0x%08x\n", (addr + 0x0), __raw_readl(remap_reg + 0x0));
	cal_log_info(id, "%x=0x%08x\n", (addr + 0x4), __raw_readl(remap_reg + 0x4));
	iounmap(remap_reg);

	addr = 0x18800600; // CMU_DPUF0
	remap_reg = ioremap(addr, 0x8);
	cal_log_info(id, "%x=0x%08x\n", (addr + 0x0), __raw_readl(remap_reg + 0x0));
	cal_log_info(id, "%x=0x%08x\n", (addr + 0x4), __raw_readl(remap_reg + 0x4));
	writel(0x10, (remap_reg + 0x0));
	usleep_range(100, 110);
	cal_log_info(id, "%x=0x%08x\n", (addr + 0x0), __raw_readl(remap_reg + 0x0));
	cal_log_info(id, "%x=0x%08x\n", (addr + 0x4), __raw_readl(remap_reg + 0x4));
	iounmap(remap_reg);

	addr = 0x18a00600; // CMU_DPUF1
	remap_reg = ioremap(addr, 0x8);
	cal_log_info(id, "%x=0x%08x\n", (addr + 0x0), __raw_readl(remap_reg + 0x0));
	cal_log_info(id, "%x=0x%08x\n", (addr + 0x4), __raw_readl(remap_reg + 0x4));
	writel(0x10, (remap_reg + 0x0));
	usleep_range(100, 110);
	cal_log_info(id, "%x=0x%08x\n", (addr + 0x0), __raw_readl(remap_reg + 0x0));
	cal_log_info(id, "%x=0x%08x\n", (addr + 0x4), __raw_readl(remap_reg + 0x4));
	iounmap(remap_reg);

	cal_log_info(id, "DPU CMU settings done \n");
	return 0;
}
#endif

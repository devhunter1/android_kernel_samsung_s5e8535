// SPDX-License-Identifier: GPL-2.0-only
/*
 * dpuf_reg.c
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Register access functions for DPUF block control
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

#include <soc/samsung/exynos-pmu-if.h>
#include <exynos_drm_dpuf.h>
#include <exynos_drm_format.h>
#include <cal_config.h>
#include <dpp_cal.h>
#include <dpuf_cal.h>
#include "regs-dpuf.h"

static struct cal_regs_desc regs_desc[REGS_DPUF_TYPE_MAX][MAX_DPUF_CNT];

#define dpuf_sysreg_regs_desc(id)    (&regs_desc[REGS_DPUF_SYSREG][id])
#define dpuf_sysreg_read(id, offset) cal_read(dpuf_sysreg_regs_desc(id), offset)
#define dpuf_sysreg_write(id, offset, val) \
	cal_write(dpuf_sysreg_regs_desc(id), offset, val)
#define dpuf_sysreg_read_mask(id, offset, mask) \
	cal_read_mask(dpuf_sysreg_regs_desc(id), offset, mask)
#define dpuf_sysreg_write_mask(id, offset, val, mask) \
	cal_write_mask(dpuf_sysreg_regs_desc(id), offset, val, mask)

#define dpuf_sramc_regs_desc(id)    (&regs_desc[REGS_DPUF_SRAMC][id])
#define dpuf_sramc_read(id, offset) cal_read(dpuf_sramc_regs_desc(id), offset)
#define dpuf_sramc_write(id, offset, val) \
	cal_write(dpuf_sramc_regs_desc(id), offset, val)
#define dpuf_sramc_read_mask(id, offset, mask) \
	cal_read_mask(dpuf_sramc_regs_desc(id), offset, mask)
#define dpuf_sramc_write_mask(id, offset, val, mask) \
	cal_write_mask(dpuf_sramc_regs_desc(id), offset, val, mask)

#define dpuf_pmu_regs_desc(id)	  (&regs_desc[REGS_DPUF_PMU][id])
#define dpuf_pmu_read(id, offset) cal_read(dpuf_pmu_regs_desc(id), offset)
#define dpuf_pmu_write(id, offset, val) \
	cal_write(dpuf_pmu_regs_desc(id), offset, val)
#define dpuf_pmu_write_mask(id, offset, val, mask) \
	cal_write_mask(dpuf_pmu_regs_desc(id), offset, val, mask);

#define dpuf_ecu_regs_desc(id)	  (&regs_desc[REGS_DPUF_ECU][id])
#define dpuf_ecu_read(id, offset) cal_read(dpuf_ecu_regs_desc(id), offset)
#define dpuf_ecu_write(id, offset, val) \
	cal_write(dpuf_ecu_regs_desc(id), offset, val)
#define dpuf_ecu_write_mask(id, offset, val, mask) \
	cal_write_mask(dpuf_ecu_regs_desc(id), offset, val, mask);

void dpuf_regs_desc_init(void __iomem *regs, const char *name,
			 enum dpuf_regs_type type, unsigned int id)
{
	cal_regs_desc_check(type, id, REGS_DPUF_TYPE_MAX, MAX_DPUF_CNT);
	cal_regs_desc_set(regs_desc, regs, name, type, id);
}

/******************* DPUF Resource Funcstions *************************/
#define SRAM_LB_WIDTH_512  512
#define SRAM_LB_WIDTH_1024 1024
#define SRAM_LB_WIDTH_1536 1536
#define SRAM_LB_WIDTH_2048 2048
#define SRAM_LB_WIDTH_2304 2304
#define SRAM_LB_WIDTH_2560 2560
#define SRAM_LB_WIDTH_3072 3072
#define SRAM_LB_WIDTH_4096 4096
int dpuf_reg_check_resource(int fid,
			    const struct dpp_params_info *p,
			    struct dpp_dpuf_req_rsc *req_rsc,
			    unsigned long attr)
{
	struct dpuf_block *dpuf = get_dpuf_blkdata(fid);
	const struct dpu_fmt *fmt = &p->fmt_info;
	struct dpp_dpuf_resource *dpuf_rsc;
	u32 src_w;

	if (dpuf == NULL)
		return -EINVAL;

	if (test_bit(DPP_ATTR_SRAMC, &attr) && (dpuf->resource.check)) {
		src_w = (p->rot >= DPP_ROT_90) ? p->src.h : p->src.w;

		dpuf_rsc = &dpuf->resource;

		if (p->comp_type == COMP_TYPE_SAJC) {
			req_rsc->sajc++;
			if (req_rsc->sajc > dpuf_rsc->sajc) {
				cal_log_err(fid,
					    "Total SAJC resources exceeded\n");
				goto err;
			}

			if (src_w <= SRAM_LB_WIDTH_1024)
				req_rsc->sram += 4;
			else if (src_w <= SRAM_LB_WIDTH_2304)
				req_rsc->sram += 8;
			else if (src_w <= SRAM_LB_WIDTH_4096)
				req_rsc->sram += 16;
			else
				cal_log_err(
					fid,
					"not supported source size range\n");
		}

		if ((p->comp_type == COMP_TYPE_SBWC) ||
		    (p->comp_type == COMP_TYPE_SBWCL)) {
			req_rsc->sbwc++;
			if (req_rsc->sbwc > dpuf_rsc->sbwc) {
				cal_log_err(fid,
					    "Total SBWC resources exceeded\n");
				goto err;
			}

			/* To consider sram for only rotator is enough in case of both compression & rotator */
			if (p->rot < DPP_ROT_90) {
				if (src_w <= SRAM_LB_WIDTH_2304)
					req_rsc->sram += 3;
				else if (src_w <= SRAM_LB_WIDTH_4096)
					req_rsc->sram += 4;
				else
					cal_log_err(
						fid,
						"not supported source size range\n");
			}
		}

		if (p->rot >= DPP_ROT_90) {
			req_rsc->rot++;
			if (req_rsc->rot > dpuf_rsc->rot) {
				cal_log_err(
					fid,
					"Total rotator resources exceeded\n");
				goto err;
			}

			if (src_w <= SRAM_LB_WIDTH_512)
				req_rsc->sram +=
					((fmt->bpp == 15) ? 4 : 6);
			else if (src_w <= SRAM_LB_WIDTH_1024)
				req_rsc->sram +=
					((fmt->bpp == 15) ? 6 : 12);
			else if (src_w <= SRAM_LB_WIDTH_2048)
				req_rsc->sram +=
					((fmt->bpp == 15) ? 12 : 24);
			else if (src_w <= SRAM_LB_WIDTH_4096)
				req_rsc->sram +=
					((fmt->bpp == 15) ? 15 : 28);
			else
				cal_log_err(
					fid,
					"not supported source size range\n");
		}

		if (p->is_scale) {
			req_rsc->scl++;
			if (req_rsc->scl > dpuf_rsc->scl) {
				cal_log_err(
					fid,
					"Total scaler resources exceeded\n");
				goto err;
			}

			if (fmt->cs == DPU_COLORSPACE_RGB && fmt->len_alpha > 0)
				req_rsc->sram += 16;
			else
				req_rsc->sram += 12;
		}

		if (IS_YUV(fmt)) {
			req_rsc->itp_csc++;
			if (req_rsc->itp_csc > dpuf_rsc->itp_csc) {
				cal_log_err(
					fid,
					"Total itp_csc resources exceeded\n");
				goto err;
			}

			req_rsc->sram += 2;
		}

		if (req_rsc->sram > dpuf_rsc->sram) {
			cal_log_err(fid, "Total sram resources exceeded\n");
			goto err;
		}
		//__dpp_print_rsc_cnt(id);
	}

	return 0;

err:
	cal_log_err(fid, "HW/SRAM resources exceeded!!!\n");
	return -ENOTSUPP;
}

/******************* SYSREG_DPUF CAL functions *************************/
static void sysreg_reg_set_apg_wakeup_mask(u32 id, u32 mask)
{
	dpuf_sysreg_write(id, DPUF_MERGER_WAKEUP_MASK1, mask);
}

/******************* PMU_DPUF CAL functions *************************/
/******************* DPUF_SRAMCON CAL functions *************************/
#define DPUF_APG_RETRY_CNT 3
static bool dpuf_reg_set_apg_mask_retry(u32 id, u32 dpu_id, u32 val, u32 mask)
{
	u32 retry_cnt = DPUF_APG_RETRY_CNT;
	u32 dpu_offset = DPUF_DISP_APG_MASK_CTRL_OFFSET(dpu_id);

	while (retry_cnt) {
		dpuf_sramc_write_mask(id, dpu_offset, val, mask);
		if ((dpuf_sramc_read(id, dpu_offset) & mask) == mask)
			break;
		udelay(10);
		retry_cnt--;
	}

	if (retry_cnt == DPUF_APG_RETRY_CNT)
		return true;

	pr_warn("%s, sfr was rewritten(cnt:%d)\n", __func__, retry_cnt);

	return false;
}

/******************* ECU functions *************************/
static void dpuf_reg_ecu_run(u32 id, bool en)
{
	u32 val = en ? ~0 : 0;
	dpuf_ecu_write(id, DPUF_ECU_RUN, val);
}

static void dpuf_reg_ecu_clr(u32 id)
{
	dpuf_ecu_write(id, DPUF_ECU_CLR, 0x1);
}

/**
 * dpuf_reg_ecu_set_mode - select the counter trigger mode
 * @mode: trigger mode
 * 			0: edge trigger, 1: level trigger
 */
static void dpuf_reg_ecu_set_mode(u32 id, u32 event_id, u32 mode)
{
	u32 mask;
	u32 val;

	if (event_id > DPUF_ECU_EVENT_MAX) {
		cal_log_err(id, "Invalid event ID\n");
		return;
	}
	mask = BIT(event_id);
	val = mode ? ~0 : 0;

	dpuf_ecu_write_mask(id, DPUF_ECU_COUNTER_MODE, val, mask);
}

static void dpuf_reg_ecu_enable(u32 id, u32 event_id, bool en)
{
	u32 mask;
	u32 val;

	if (event_id > DPUF_ECU_EVENT_MAX) {
		cal_log_err(id, "Invalid event ID\n");
		return;
	}

	mask = BIT(event_id);
	val = en ? ~0 : 0;

	dpuf_ecu_write_mask(id, DPUF_ECU_EN_EVENT, val, mask);
}

static void dpuf_reg_ecu_set_polarity(u32 id, u32 event_id, u32 polarity)
{
	u32 mask;
	u32 val;

	if (event_id > DPUF_ECU_EVENT_MAX) {
		cal_log_err(id, "Invalid event ID\n");
		return;
	}

	mask = BIT(event_id);
	val = (polarity == ECU_POLARITY_NEG) ? ~0 : 0;

	dpuf_ecu_write_mask(id, DPUF_ECU_POLARITY, val, mask);
}

static u32 dpuf_reg_ecu_get_counter(u32 id, u32 event_id)
{
	if (event_id > DPUF_ECU_EVENT_MAX) {
		cal_log_err(id, "Invalid event ID\n");
		return 0;
	}

	return dpuf_ecu_read(id, DPUF_ECU_COUNTER(event_id));
}

void dpuf_reg_ecu_start_apg_mon(u32 id)
{
	dpuf_reg_ecu_clr(id);
	dpuf_reg_ecu_set_mode(id, DPUF_ECU_EVENT_GRESETN, ECU_TRIG_MODE_LEVEL);
	dpuf_reg_ecu_set_polarity(id, DPUF_ECU_EVENT_GRESETN, ECU_POLARITY_NEG);
	dpuf_reg_ecu_enable(id, DPUF_ECU_EVENT_GRESETN, true);
	dpuf_reg_ecu_run(id, true);
}

u32 dpuf_reg_ecu_finish_apg_mon(u32 id)
{
	u32 cnt_apg;
	u32 cnt_total;

	dpuf_reg_ecu_run(id, false);
	if (dpuf_ecu_read(id, DPUF_ECU_OVERFLOW)) {
		cal_log_info(id, "overflow\n");
		return 0;
	}
	cnt_apg = dpuf_reg_ecu_get_counter(id, DPUF_ECU_EVENT_GRESETN);
	cnt_total = dpuf_ecu_read(id, DPUF_ECU_COUNT_REF);

	return (u32)(((u64)cnt_apg * 100) / cnt_total);
}

/******************* APG functions *************************/
u32 dpuf_reg_get_apg_mask(u32 id, u32 dpu_id)
{
	return dpuf_sramc_read(id, DPUF_DISP_APG_MASK_CTRL_OFFSET(dpu_id));
}

void dpuf_reg_set_apg_mask(u32 id, u32 dpu_id, bool enable)
{
	u32 val = enable ? ~0 : 0;
	u32 mask;

	if (enable) {
		mask = DPUF_APG_MASK | DPUF_APG_MASK_AUTO_CLR;
		dpuf_reg_set_apg_mask_retry(id, dpu_id, val, mask);
		sysreg_reg_set_apg_wakeup_mask(id, 0);
	} else {
		mask = DPUF_APG_MASK;
		sysreg_reg_set_apg_wakeup_mask(
			id, WAKEUP_SLH_AXI_MI_PMU_DPUF |
				    WAKEUP_LAYER2_ACTIVE_CMU_DPUF);
		dpuf_sramc_write_mask(
			id, DPUF_DISP_APG_MASK_CTRL_OFFSET(dpu_id), val, mask);
	}
}

void dpuf_reg_apg_reinit(u32 id)
{
	sysreg_reg_set_apg_wakeup_mask(
		id, WAKEUP_SLH_AXI_MI_PMU_DPUF | WAKEUP_LAYER2_ACTIVE_CMU_DPUF);
}

void dpuf_reg_apg_enable(u32 id, bool enable)
{
	u32 val = enable ? ~0 : 0;
	exynos_pmu_update(PMU_DPUF_OPTION(id), PMU_DPUF_APG_OPTION_MASK, val);
}

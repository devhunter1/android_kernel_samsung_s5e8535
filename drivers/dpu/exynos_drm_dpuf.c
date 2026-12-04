// SPDX-License-Identifier: GPL-2.0-only
/* exynos_drm_dpuf.c
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */

#include <drm/drm_atomic.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_blend.h>

#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/clk.h>
#include <linux/platform_device.h>
#include <linux/component.h>
#include <linux/irq.h>
#include <linux/videodev2_exynos_media.h>
#include <linux/pm_runtime.h>

#include <exynos_drm_dpp.h>
#include <exynos_drm_dpuf.h>
#include <exynos_drm_decon.h>
#include <exynos_drm_debug.h>

struct dpuf_block *dpuf_blkdata[MAX_DPUF_CNT];
struct dpp_dpuf_req_rsc cur_req_rsc[MAX_DPUF_CNT];

static int dpu_dpuf_log_level = 6;
module_param(dpu_dpuf_log_level, int, 0600);
MODULE_PARM_DESC(dpu_dpuf_log_level,
		 "log level for dpuf block control [default : 6]");

#define DPUF_DRIVER_NAME "exynos-dpuf"
#define dpuf_info(dpuf, fmt, ...)                                       \
	dpu_pr_info(DPUF_DRIVER_NAME, (dpuf)->id, dpu_dpuf_log_level, fmt, \
		    ##__VA_ARGS__)

#define dpuf_warn(dpuf, fmt, ...)                                          \
	dpu_pr_warn(DPUF_DRIVER_NAME, (dpuf)->id, dpu_dpuf_log_level, fmt, \
		    ##__VA_ARGS__)

#define dpuf_err(dpuf, fmt, ...)                                          \
	dpu_pr_err(DPUF_DRIVER_NAME, (dpuf)->id, dpu_dpuf_log_level, fmt, \
		   ##__VA_ARGS__)

#define dpuf_debug(dpuf, fmt, ...)                                          \
	dpu_pr_debug(DPUF_DRIVER_NAME, (dpuf)->id, dpu_dpuf_log_level, fmt, \
		     ##__VA_ARGS__)

static int dpuf_remap_by_name(struct device *dev, struct device_node *np,
			      void __iomem **base, const char *reg_name,
			      enum dpuf_regs_type type, struct dpuf_block *dpuf)
{
	int i, ret;
	struct resource res;

	i = of_property_match_string(np, "reg-names", reg_name);
	if (i < 0) {
		dpuf_info(dpuf, "failed to find %s SFR region\n", reg_name);
		return 0;
	}

	ret = of_address_to_resource(np, i, &res);
	if (ret)
		return ret;

	*base = devm_ioremap(dev, res.start, resource_size(&res));
	if (!(*base)) {
		dpuf_err(dpuf, "failed to remap %s SFR region\n", reg_name);
		return -EINVAL;
	}
	dpuf_regs_desc_init(*base, reg_name, type, dpuf->id);

	return 0;
}

struct dpuf_block *exynos_drm_parse_dpuf(struct device *dev,
					 struct device_node *np)
{
	struct dpp_dpuf_resource *dpuf_rsc;
	struct dpuf_block *dpuf;
	struct device_node *dpuf_np = NULL;
	struct device_node *node;
	u32 dpuf_id;
	int i, ret;

	if (of_property_read_u32(np, "dpuf,id", &dpuf_id))
		dpuf_id = 0;

	/* already dpuf block info parsed */
	if (dpuf_blkdata[dpuf_id])
		return dpuf_blkdata[dpuf_id];

	dpuf = devm_kzalloc(dev, sizeof(*dpuf), GFP_KERNEL);
	if (!dpuf)
		return NULL;

	dpuf->dev = dev;
	dpuf->id = dpuf_id;
	dpuf_blkdata[dpuf_id] = dpuf;

	for_each_compatible_node(node, NULL, "samsung,exynos-dpuf") {
		u32 id;
		ret = of_property_read_u32(node, "dpuf,blk_id", &id);
		if (!ret && id == dpuf_id) {
			dpuf_np = node;
			break;
		}
	}
	if (!dpuf_np) {
		dev_warn(dev, "failed to find dpuf%d node\n", dpuf_id);
		return dpuf;
	}

	dpuf_remap_by_name(dev, dpuf_np, &dpuf->regs.sysreg, "sysreg",
			   REGS_DPUF_SYSREG, dpuf);

	dpuf_remap_by_name(dev, dpuf_np, &dpuf->regs.sramc, "sramcon", REGS_DPUF_SRAMC,
			   dpuf);

	dpuf_remap_by_name(dev, dpuf_np, &dpuf->regs.pmu, "pmu", REGS_DPUF_PMU,
			   dpuf);

	dpuf_remap_by_name(dev, dpuf_np, &dpuf->regs.ecu, "ecu", REGS_DPUF_ECU,
			   dpuf);

	i = of_property_match_string(np, "reg-names", "votf");
	if (i >= 0) {
		struct platform_device *pdev = to_platform_device(dev);
		struct resource *res =
			platform_get_resource(pdev, IORESOURCE_MEM, i);
		struct dpuf_block_votf *votf;

		votf = devm_kzalloc(dev, sizeof(*votf), GFP_KERNEL);
		if (!votf)
			return ERR_PTR(-ENOMEM);

		votf->base_addr = (u32)res->start;
		votf->enabled = true;
		spin_lock_init(&votf->slock);
		dpuf->votf = votf;
	}

	dpuf_rsc = &dpuf->resource;
	if (of_property_read_bool(dpuf_np, "dpuf,rsc_check")) {
		dpuf_rsc->check = 1;
		of_property_read_u32(dpuf_np, "rsc_sajc", (u32 *)&dpuf_rsc->sajc);
		of_property_read_u32(dpuf_np, "rsc_sbwc", (u32 *)&dpuf_rsc->sbwc);
		of_property_read_u32(dpuf_np, "rsc_rot", (u32 *)&dpuf_rsc->rot);
		of_property_read_u32(dpuf_np, "rsc_scl", (u32 *)&dpuf_rsc->scl);
		of_property_read_u32(dpuf_np, "rsc_itp_csc",
				     (u32 *)&dpuf_rsc->itp_csc);
		of_property_read_u32(dpuf_np, "rsc_sramc", (u32 *)&dpuf_rsc->sramc);
		of_property_read_u32(dpuf_np, "rsc_sram_w",
				     (u32 *)&dpuf_rsc->sram_w);
		of_property_read_u32(dpuf_np, "rsc_sram", (u32 *)&dpuf_rsc->sram);
	} else
		dpuf_rsc->check = 0;

	if (of_property_read_bool(dpuf_np, "support-dpuf-hwapg")) {
		dpuf_info(dpuf, "%s, supports hwapg\n", __func__);
		dpuf->hwapg_ctx = exynos_drm_hwapg_register(
			dev, dpuf_to_hwapg_dst(dpuf_id));
	}

	dpuf_info(dpuf, "%s done\n", __func__);
	return dpuf;
}

void exynos_dpuf_set_ring_clk(struct dpuf_block *dpuf, bool en)
{
	struct dpuf_block_votf *votf = dpuf->votf;
	u32 dpuf_id = dpuf->id;

	if (!votf || !votf->enabled)
		return;

	spin_lock(&votf->slock);
	if (en) {
		if (votf->enable_count++ == 0) {
			votf_reg_set_global_init(dpuf_id, votf->base_addr,
						 true);
			dpuf_debug(dpuf, "[%s] dpuf(%d) ring clk enabled\n",
				   __func__, dpuf_id);
		}
	} else {
		if (--votf->enable_count == 0) {
			votf_reg_set_global_init(dpuf_id, votf->base_addr,
						 false);
			dpuf_debug(dpuf, "[%s] dpuf(%d) ring clk disabled\n",
				   __func__, dpuf_id);
		}
	}
	dpuf_debug(dpuf, "[%s] dpuf(%d) ring clk ref-cnt(%d)\n", __func__,
		   dpuf_id, votf->enable_count);
	spin_unlock(&votf->slock);
}

int exynos_dpuf_set_votf(u32 dpuf_idx, bool en)
{
	struct decon_device *decon = get_decon_drvdata(0);
	struct dpuf_block *dpuf = dpuf_blkdata[dpuf_idx];
	struct dpuf_block_votf *votf;
	int ret = 0;

	if (dpuf_idx >= MAX_DPUF_CNT) {
		dpuf_err(dpuf, "[%s] invalid dpuf_idx(%d)\n", __func__,
			 dpuf_idx);
		return -EINVAL;
	}

	dpuf = dpuf_blkdata[dpuf_idx];
	votf = dpuf->votf;
	if (!votf || !votf->enabled)
		return ret;

	dpuf_info(dpuf, "%s: dpuf[%d] en[%d]\n", __func__, dpuf_idx, en);

	if (en) {
		ret = pm_runtime_get_sync(decon->dev);

		exynos_dpuf_set_ring_clk(dpuf, true);
		votf_reg_init_trs(dpuf_idx);
	} else {
		exynos_dpuf_set_ring_clk(dpuf, false);
		ret = pm_runtime_put(decon->dev);
	}

	return ret;
}
EXPORT_SYMBOL(exynos_dpuf_set_votf);

void dpuf_print_rsc_cnt(u32 id)
{
	struct dpuf_block *dpuf = get_dpuf_blkdata(id);
	struct dpp_dpuf_resource *dpuf_rsc = &dpuf->resource;
	u32 fid;

	if (!dpuf->resource.check)
		return;

	dpuf_info(dpuf, "[hw/sram resouce for fid]\n");
	dpuf_info(
		dpuf,
		"sajc(%d) sbwc(%d) rotator(%d) scaler(%d) csc(%d) sram(%d)\n",
		dpuf_rsc->sajc, dpuf_rsc->sbwc, dpuf_rsc->rot, dpuf_rsc->scl,
		dpuf_rsc->itp_csc, dpuf_rsc->sram);

	for (fid = 0; fid < MAX_DPUF_CNT; fid++) {
		dpuf_info(dpuf, "[requested resouce for fid(%d)]\n", fid);
		dpuf_info(
			dpuf,
			"sajc(%d) sbwc(%d) rotator(%d) scaler(%d) csc(%d) sram(%d)%c\n",
			cur_req_rsc[fid].sajc, cur_req_rsc[fid].sbwc,
			cur_req_rsc[fid].rot, cur_req_rsc[fid].scl,
			cur_req_rsc[fid].itp_csc, cur_req_rsc[fid].sram,
			((fid == (MAX_DPUF_CNT - 1)) ? '\n' : '\0'));
	}
}

int dpuf_check_resource(u32 fid, const struct dpp_params_info *p,
			unsigned long attr)
{
	struct dpuf_block *dpuf = get_dpuf_blkdata(fid);
	int ret;

	if (dpuf == NULL)
		return -EINVAL;

	ret = dpuf_reg_check_resource(fid, p, &cur_req_rsc[fid], attr);
	if (ret < 0) {
		dpuf_err(dpuf, "HW/SRAM resources exceeded!!!\n");
		dpuf_print_rsc_cnt(fid);
		exynos_dpuf_reset_resource_cnt();
		return ret;
	}

	return 0;
}

void exynos_dpuf_reset_resource_cnt(void)
{
	struct dpuf_block *curr_dpuf;
	int fid;

	for (fid = 0; fid < MAX_DPUF_CNT; fid++) {
		curr_dpuf = dpuf_blkdata[fid];
		if (curr_dpuf->resource.check)
			memset(&cur_req_rsc[fid], 0,
			       sizeof(struct dpp_dpuf_req_rsc));
	}
}

/*
 * drivers/media/platform/exynos/mfc/mfc_core.c
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/module.h>
#include <linux/device.h>
#include <linux/platform_device.h>
#include <linux/of_address.h>
#include <linux/proc_fs.h>
#include <linux/of.h>
#include <soc/samsung/exynos-smc.h>
#include <linux/debugfs.h>
#include <linux/seq_file.h>
#include <linux/poll.h>
#include <linux/iommu.h>
#include <linux/samsung/samsung-iommu.h>

#include "mfc_core_ops.h"
#include "mfc_core_isr.h"
#include "mfc_dec_v4l2.h"
#include "mfc_enc_v4l2.h"
#include "mfc_debugfs.h"

#include "mfc_core_hwlock.h"
#include "mfc_core_run.h"
#include "mfc_core_otf.h"

#include "mfc_core_pm.h"
#include "mfc_core_meerkat.h"

#include "mfc_core_perf_measure.h"
#include "mfc_core_hw_reg_api.h"
#include "mfc_core_reg_api.h"

#include "base/mfc_llc.h"
#include "base/mfc_qos.h"

#include "base/mfc_sched.h"
#include "base/mfc_common.h"
#include "base/mfc_meminfo.h"
#include "base/mfc_memlog.h"

#include "base/mfc_queue.h"
#include "base/mfc_utils.h"
#include "base/mfc_buf.h"
#include "base/mfc_mem.h"

#define MFC_CORE_NAME			"mfc-core"

struct _mfc_trace_logging g_mfc_core_trace_logging[MFC_TRACE_LOG_COUNT_MAX];

void mfc_core_butler_worker(struct work_struct *work)
{
	struct mfc_core *core;

	core = container_of(work, struct mfc_core, butler_work);

	mfc_core_try_run(core);
}

static int __mfc_core_parse_mfc_qos_platdata(struct device_node *np,
		char *node_name, struct mfc_qos *qosdata, struct mfc_core *core)
{
	struct device_node *np_qos;

	np_qos = of_find_node_by_name(np, node_name);
	if (!np_qos) {
		dev_err(core->device, "%s: could not find mfc_qos_platdata node\n",
			node_name);
		return -EINVAL;
	}

	of_property_read_u32(np_qos, "thrd_mb", &qosdata->threshold_mb);
	of_property_read_u32(np_qos, "freq_mfc", &qosdata->freq_mfc);
	of_property_read_u32(np_qos, "freq_int", &qosdata->freq_int);
	of_property_read_u32(np_qos, "freq_mif", &qosdata->freq_mif);
	of_property_read_u32(np_qos, "mo_value", &qosdata->mo_value);
	of_property_read_u32(np_qos, "mo_10bit_value",
			&qosdata->mo_10bit_value);
	of_property_read_u32(np_qos, "mo_uhd_enc60_value",
			&qosdata->mo_uhd_enc60_value);
	of_property_read_u32(np_qos, "time_fw", &qosdata->time_fw);

	of_property_read_string(np_qos, "bts_scen", &qosdata->name);
	if (!qosdata->name) {
		mfc_pr_err("[QoS] bts_scen is missing in '%s' node", node_name);
		return -EINVAL;
	}

#ifdef CONFIG_MFC_USE_BTS
#ifndef CONFIG_MFC_NO_RENEWAL_BTS
	qosdata->bts_scen_idx = bts_get_scenindex(qosdata->name);
#endif
#endif

	return 0;
}

int mfc_core_sysmmu_fault_handler(struct iommu_domain *domain, struct device *dev,
				       unsigned long iova, int data, void *param)
{
	struct mfc_core *core = (struct mfc_core *)param;
	struct mfc_core_platdata *pdata = core->core_pdata;
	unsigned int fault_status, fault_info1, fault_info2 = 0;
	unsigned int fault_vid_multiplier = MFC_MMU_FAULT_VID_MULTIPLIER;

	if (mfc_core_get_pwr_ref_cnt(core) == 0) {
		mfc_core_info("This is not a MFC issue(not executed)\n");
		return 0;
	}

	/* MMU Fault Status VID size is 0x10 for legacy and 0x1000 otherwise */
	if (pdata->fault_vid_multiplier)
		fault_vid_multiplier = pdata->fault_vid_multiplier;

	/* MMU Fault Status: If no page fault has occurred, it has a value of 0 */
	if (pdata->fault_status)
		fault_status = pdata->fault_status + (data * fault_vid_multiplier);
	else
		fault_status = MFC_MMU_INTERRUPT_STATUS;
	/* MMU_FAULT_INFO1_VM[31:0]: It has AXID value. */
	if (pdata->fault_info1)
		fault_info1 = pdata->fault_info1 + (data * fault_vid_multiplier);
	else
		fault_info1 = MFC_MMU_FAULT_TRANS_INFO;
	/* MMU_FAULT_INFO2_VM[31:0]: It has PMMU ID[31:24], MASTER ID[11:7], STREAM ID[6:0] */
	if (pdata->fault_info2)
		fault_info2 = pdata->fault_info2 + (data * fault_vid_multiplier);

	if (core->has_2sysmmu) {
		if ((MFC_MMU0_READL(fault_status) == 0) && (MFC_MMU1_READL(fault_status) == 0)) {
			mfc_core_info("This is not a MFC issue(fault status is zero)\n");
			return 0;
		} else if ((core->has_hwfc || core->has_mfc_votf) && (MFC_MMU1_READL(fault_status) &&
			(mfc_get_mmu1_value(fault_info1, 0, pdata->axid_mask) == pdata->tsmux_axid))) {
				mfc_core_err("There is TS-MUX page fault. skip SFR dump\n");
				return 0;
		}
	} else {
		if (MFC_MMU0_READL(fault_status) == 0) {
			mfc_core_info("This is not a MFC issue(fault status is zero)\n");
			return 0;
		} else if ((core->has_hwfc || core->has_mfc_votf) && fault_info2 &&
			(mfc_get_mmu0_value(fault_info2, pdata->pmmuid_shift, pdata->pmmuid_mask) == pdata->tsmux_pmmuid) &&
			(mfc_get_mmu0_value(fault_info2, pdata->masterid_shift, pdata->masterid_mask) == pdata->tsmux_masterid)) {
			mfc_core_err("This is not a MFC issue(TS-MUX fault)\n");
			return 0;
		}
	}

	/* If sysmmu is used with other IPs, it should be checked whether it's an MFC fault */
	if (pdata->share_sysmmu) {
		if (mfc_get_mmu0_value(fault_info1, 0, pdata->axid_mask) != pdata->mfc_axid) {
			mfc_core_err("This is not a MFC page fault\n");
			return 0;
		}
		if(pdata->vmid_mask) {
			if (mfc_get_mmu0_value(fault_status, 0, ~(pdata->vmid_mask)) != 0) {
				mfc_core_err("This is not a MFC page fault. fault_status(0x%x):0x%x data:0x%x\n",
							 fault_status, MFC_MMU0_READL(fault_status), data);
				return 0;
			}
		}
	}

	if (MFC_MMU0_READL(fault_status)) {
		/*
		 * Since it has become complicated to distinguish
		 * read or write of page fault in IP driver,
		 * the cause of page fault in logging data is unified into
		 * the page fault.
		 */
		core->logging_data->cause |= (1 << MFC_CAUSE_0PAGE_FAULT);
		core->logging_data->fault_status = MFC_MMU0_READL(fault_status);
		core->logging_data->fault_trans_info = MFC_MMU0_READL(fault_info1);
	}

	if (core->has_2sysmmu) {
		if (MFC_MMU1_READL(fault_status)) {
			core->logging_data->cause |= (1 << MFC_CAUSE_1PAGE_FAULT);
			core->logging_data->fault_status = MFC_MMU1_READL(fault_status);
			core->logging_data->fault_trans_info = MFC_MMU1_READL(fault_info1);
		}
	}
	core->logging_data->fault_addr = iova;

	mfc_core_err("MFC-%d SysMMU PAGE FAULT at %#lx, AxID: %#x, fault_status: %#x\n",
			core->id, iova, core->logging_data->fault_trans_info,
			core->logging_data->fault_status);
	MFC_TRACE_CORE("MFC-%d SysMMU PAGE FAULT at %#lx (AxID: %#x)\n",
			core->id, iova, core->logging_data->fault_trans_info);

	call_dop(core, dump_and_stop_always, core, "MFC SysMMU PAGE FAULT");

	/*
	 * if return 0, sysmmu occurs kernel panic for debugging
	 * if -EAGAIN, sysmmu doesn't occur kernel panic (but need async-fault in dt).
	 */
	return 0;
}

static int __mfc_core_parse_llcaid_sfr(struct mfc_core *core, unsigned int llcaid_idx)
{
	struct device_node *node = core->device->of_node;
	const __be32 *prop;
	size_t num_of_member =
		sizeof(struct mfc_llcaid_sfrs)/sizeof(unsigned int);
	int i, sfr_idx, cnt;
	char *node_name;

	node_name = kasprintf(GFP_KERNEL, "sfr_llcaid_%d", llcaid_idx);
	prop = of_get_property(node, node_name, &cnt);
	if (!prop) {
		mfc_core_err("No data for llcaid_0\n");
		kfree(node_name);
		return -ENOENT;
	}

	cnt /= sizeof(unsigned int);
	if (cnt % num_of_member != 0) {
		mfc_core_err("Invalid number(%d) of values\n", cnt);
		kfree(node_name);
		return -EINVAL;
	}

	core->llcaid_info[llcaid_idx].sfrs = devm_kzalloc(core->device,
			sizeof(unsigned int) * cnt, GFP_KERNEL);
	if (!core->llcaid_info[llcaid_idx].sfrs) {
		mfc_core_err("no memory for llcaid_%d sfr\n", llcaid_idx);
		return -ENOMEM;
	}

	for (i = 0; i < cnt; i += num_of_member) {
		sfr_idx = i / num_of_member;
		core->llcaid_info[llcaid_idx].sfrs[sfr_idx].offset =
			of_read_number(prop + i, 1);
		core->llcaid_info[llcaid_idx].sfrs[sfr_idx].data =
			of_read_number(prop + i + 1, 1);
		core->llcaid_info[llcaid_idx].num_sfrs++;
	}

	kfree(node_name);
	return 0;
}

static int __mfc_core_register_llcaid_base(struct mfc_core *core)
{
	struct device_node *node = core->device->of_node;
	const __be32 *prop;
	int n_addr_cells = of_n_addr_cells(node);
	int n_size_cells = of_n_size_cells(node);
	int n_all_cells = n_addr_cells + n_size_cells;
	int i, cnt, num_sfr_bases, llcaid_idx;
	phys_addr_t sfr_base;
	size_t sfr_size;

	prop = of_get_property(node, "llcaid", &cnt);
	if (!prop) {
		mfc_core_info("No data for llcaid SFR\n");
		return 0;
	}

	cnt /= sizeof(unsigned int);
	if (cnt % n_all_cells != 0) {
		mfc_core_err("Invalid number(%d) of values\n", cnt);
		return -EINVAL;
	}

	num_sfr_bases = cnt / n_all_cells;
	core->llcaid_info = devm_kzalloc(core->device,
		sizeof(struct mfc_llcaid_info) * num_sfr_bases, GFP_KERNEL);
	if (!core->llcaid_info) {
		mfc_core_err("no memory for llcaid_info\n");
		return -ENOMEM;
	}

	for (i = 0; i < cnt; i += n_all_cells) {
		llcaid_idx = i / n_all_cells;
		sfr_base = of_read_number(prop + i, n_addr_cells);
		sfr_size = of_read_number(prop + i + n_addr_cells, n_size_cells);
		core->llcaid_info[llcaid_idx].base =
			devm_ioremap(core->device, sfr_base, sfr_size);
		if (!core->llcaid_info[llcaid_idx].base)
			return -ENOMEM;
		core->llcaid_cnt++;
	}

	return 0;
}

static int __mfc_core_update_llcaid(struct mfc_core *core)
{
	int i, ret;

	ret = __mfc_core_register_llcaid_base(core);
	if (ret) {
		mfc_core_err("failed to update llcaid SFR base\n");
		return ret;
	}

	for (i = 0; i < core->llcaid_cnt; i++) {
		ret = __mfc_core_parse_llcaid_sfr(core, i);
		if (ret) {
			mfc_core_err("failed to parse llcaid_%d dt \n", i);
			return ret;
		}
	}

	return 0;
}

static int __mfc_core_parse_dt(struct device_node *np, struct mfc_core *core)
{
	struct mfc_core_platdata *pdata = core->core_pdata;
	struct device_node *np_qos;
	char node_name[50];
	int i;

	if (!np) {
		mfc_pr_err("there is no device node\n");
		return -EINVAL;
	}

	/* MFC version */
	of_property_read_u32(np, "ip_ver", &pdata->ip_ver);

	/* Sysmmu check */
	of_property_read_u32(np, "share_sysmmu", &pdata->share_sysmmu);
	of_property_read_u32(np, "fault_status", &pdata->fault_status);
	of_property_read_u32(np, "fault_info1", &pdata->fault_info1);
	of_property_read_u32(np, "fault_vid_multiplier", &pdata->fault_vid_multiplier);
	of_property_read_u32(np, "axid_mask", &pdata->axid_mask);
	of_property_read_u32(np, "vmid_mask", &pdata->vmid_mask);
	of_property_read_u32(np, "mfc_axid", &pdata->mfc_axid);
	of_property_read_u32(np, "tsmux_axid", &pdata->tsmux_axid);
	of_property_read_u32(np, "fault_info2", &pdata->fault_info2);
	of_property_read_u32(np, "pmmuid_shift", &pdata->pmmuid_shift);
	of_property_read_u32(np, "pmmuid_mask", &pdata->pmmuid_mask);
	of_property_read_u32(np, "tsmux_pmmuid", &pdata->tsmux_pmmuid);
	of_property_read_u32(np, "masterid_shift", &pdata->masterid_shift);
	of_property_read_u32(np, "masterid_mask", &pdata->masterid_mask);
	of_property_read_u32(np, "tsmux_masterid", &pdata->tsmux_masterid);

	/* LLC(Last Level Cache) */
	of_property_read_u32(np, "llc", &core->has_llc);

	/* vOTF */
	of_property_read_u32(np, "mfc_votf_base", &pdata->mfc_votf_base);
	of_property_read_u32(np, "gdc_votf_base", &pdata->gdc_votf_base);
	of_property_read_u32(np, "dpu_votf_base", &pdata->dpu_votf_base);
	of_property_read_u32(np, "gdc_otf", &pdata->gdc_otf);

	/* QoS */
	of_property_read_u32(np, "num_default_qos_steps",
			&pdata->num_default_qos_steps);
	of_property_read_u32(np, "num_encoder_qos_steps",
			&pdata->num_encoder_qos_steps);
	of_property_read_u32(np, "max_mb", &pdata->max_mb);
	of_property_read_u32(np, "max_hw_mb", &pdata->max_hw_mb);
	of_property_read_u32(np, "mfc_freq_control", &pdata->mfc_freq_control);
	of_property_read_u32(np, "mo_control", &pdata->mo_control);
	of_property_read_u32(np, "bw_control", &pdata->bw_control);
	of_property_read_u32(np, "pm_qos_id", &pdata->pm_qos_id);

	pdata->default_qos_table = devm_kzalloc(core->device,
			sizeof(struct mfc_qos) * pdata->num_default_qos_steps,
			GFP_KERNEL);
	for (i = 0; i < pdata->num_default_qos_steps; i++) {
		snprintf(node_name, sizeof(node_name), "mfc_d_qos_variant_%d", i);
		__mfc_core_parse_mfc_qos_platdata(np, node_name,
				&pdata->default_qos_table[i], core);
	}

	pdata->encoder_qos_table = devm_kzalloc(core->device,
			sizeof(struct mfc_qos) * pdata->num_encoder_qos_steps,
			GFP_KERNEL);
	for (i = 0; i < pdata->num_encoder_qos_steps; i++) {
		snprintf(node_name, sizeof(node_name), "mfc_e_qos_variant_%d", i);
		__mfc_core_parse_mfc_qos_platdata(np, node_name,
				&pdata->encoder_qos_table[i], core);
	}

	/* performance boost mode */
	pdata->qos_boost_table = devm_kzalloc(core->device,
			sizeof(struct mfc_qos_boost), GFP_KERNEL);
	np_qos = of_find_node_by_name(np, "mfc_perf_boost_table");
	if (!np_qos) {
		dev_err(core->device, "[QoS][BOOST] could not find mfc_perf_boost_table node\n");
		return -EINVAL;
	}
	of_property_read_u32(np_qos, "num_cluster",
			&pdata->qos_boost_table->num_cluster);
	of_property_read_u32_array(np_qos, "num_cpu",
			&pdata->qos_boost_table->num_cpu[0],
			pdata->qos_boost_table->num_cluster);
	of_property_read_u32(np_qos, "freq_mfc",
			&pdata->qos_boost_table->freq_mfc);
	of_property_read_u32(np_qos, "freq_int",
			&pdata->qos_boost_table->freq_int);
	of_property_read_u32(np_qos, "freq_mif",
			&pdata->qos_boost_table->freq_mif);
	of_property_read_u32_array(np_qos, "freq_cluster",
			&pdata->qos_boost_table->freq_cluster[0],
			pdata->qos_boost_table->num_cluster);

	of_property_read_string(np_qos, "bts_scen",
			&pdata->qos_boost_table->name);
	if (!pdata->qos_boost_table->name) {
		mfc_pr_err("[QoS][BOOST] bts_scen is missing in qos_boost node");
		return -EINVAL;
	}

#ifdef CONFIG_MFC_USE_BTS
#ifndef CONFIG_MFC_NO_RENEWAL_BTS
	pdata->qos_boost_table->bts_scen_idx =
		bts_get_scenindex(pdata->qos_boost_table->name);
	pdata->mfc_bw_index = bts_get_bwindex("mfc");
#endif
#endif

	return 0;
}

static int __mfc_core_register_resource(struct platform_device *pdev,
		struct mfc_core *core)
{
	struct device *device = &pdev->dev;
	struct device_node *np = core->device->of_node;
	struct device_node *iommu;
	struct device_node *hwfc;
	struct device_node *votf;
	struct device_node *pmu;
	struct resource res;
	int ret;

	mfc_perf_register(core);

	core->mfc_mem = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (core->mfc_mem == NULL) {
		dev_err(device, "failed to get memory region resource\n");
		return -ENOENT;
	}
	core->regs_base = devm_ioremap_resource(device, core->mfc_mem);
	if (IS_ERR_OR_NULL(core->regs_base)) {
		dev_err(device, "failed to ioremap address region\n");
		return -ENOENT;
	}

	if (core->dev->pdata->drm_regs) {
		core->mfc_drm = platform_get_resource(pdev, IORESOURCE_MEM, 1);
		if (core->mfc_drm == NULL) {
			dev_err(device, "failed to get drm register resource\n");
			return -ENOENT;
		}
		core->drm_regs_base = devm_ioremap_resource(device, core->mfc_drm);
		if (IS_ERR_OR_NULL(core->drm_regs_base)) {
			dev_err(device, "failed to ioremap drm register region\n");
			return -ENOENT;
		}
	}

	iommu = of_get_child_by_name(np, "iommu");
	if (!iommu) {
		dev_err(device, "failed to get iommu node\n");
		return -ENOENT;
	}

	ret = of_address_to_resource(iommu, 0, &res);
	if (ret) {
		dev_err(device, "failed to get iommu resource\n");
		return -ENOENT;
	}
	core->sysmmu0_base = devm_ioremap(device, res.start, resource_size(&res));
	if (IS_ERR_OR_NULL(core->sysmmu0_base)) {
		dev_err(device, "failed to ioremap sysmmu0 address region\n");
		return -ENOENT;
	}

	ret = of_address_to_resource(iommu, 1, &res);
	if (ret) {
		dev_dbg(device, "there is only one MFC sysmmu\n");
	} else {
		core->sysmmu1_base = devm_ioremap(device, res.start, resource_size(&res));
		if (IS_ERR_OR_NULL(core->sysmmu1_base)) {
			dev_err(device, "failed to ioremap sysmmu1 address region\n");
			return -ENOENT;
		}
		core->has_2sysmmu = 1;
	}

	hwfc = of_get_child_by_name(np, "hwfc");
	if (hwfc) {
		ret = of_address_to_resource(hwfc, 0, &res);
		if (ret) {
			dev_err(device, "failed to get hwfc resource\n");
			return -ENOENT;
		}

		core->hwfc_base = devm_ioremap(device, res.start, resource_size(&res));
		if (core->hwfc_base == NULL) {
			core->has_hwfc = 0;
			dev_err(device, "failed to iomap hwfc address region\n");
			return -ENOENT;
		} else {
			core->has_hwfc = 1;
		}
	}

	votf = of_get_child_by_name(np, "votf");
	if (votf) {
		ret = of_address_to_resource(votf, 0, &res);
		if (ret) {
			dev_err(device, "failed to get votf resource\n");
			return -ENOENT;
		}

		core->votf_base = devm_ioremap(device, res.start, resource_size(&res));
		if (core->votf_base == NULL) {
			core->has_mfc_votf = 0;
			dev_err(device, "failed to iomap votf address region\n");
			return -ENOENT;
		} else {
			core->has_mfc_votf = 1;
		}
	}

	pmu = of_get_child_by_name(np, "pmu");
	if (pmu) {
		ret = of_address_to_resource(pmu, 0, &res);
		if (ret) {
			dev_err(device, "failed to get pmu resource\n");
			return -ENOENT;
		}

		core->pmu_base = devm_ioremap(device, res.start, resource_size(&res));
		if (core->pmu_base == NULL) {
			core->has_pmu = 0;
			dev_err(device, "failed to iomap pmu address region\n");
			return -ENOENT;
		}
		core->has_pmu = 1;
	}

	core->irq = platform_get_irq(pdev, 0);
	if (core->irq < 0) {
		dev_err(device, "failed to get irq\n");
		return -ENOENT;
	}

	ret = devm_request_threaded_irq(device, core->irq, mfc_core_top_half_irq,
			mfc_core_irq, IRQF_ONESHOT, pdev->name, core);
	if (ret) {
		dev_err(device, "failed to install irq (%d)\n", ret);
		return ret;
	}

	return 0;
}

static const struct mfc_core_ops mfc_core_ops = {
	.instance_init = mfc_core_instance_init,
	.instance_deinit = mfc_core_instance_deinit,
	.instance_open = mfc_core_instance_open,
	.instance_cache_flush = mfc_core_instance_cache_flush,
	.instance_move_to = mfc_core_instance_move_to,
	.instance_move_from = mfc_core_instance_move_from,
	.instance_dpb_flush = mfc_core_instance_dpb_flush,
	.instance_init_buf = mfc_core_instance_init_buf,
	.instance_q_flush = mfc_core_instance_q_flush,
	.instance_finishing = mfc_core_instance_finishing,
	.request_work = mfc_core_request_work,
};

#ifdef CONFIG_MFC_USE_ITMON
static int __mfc_itmon_notifier(struct notifier_block *nb, unsigned long action,
				void *nb_data)
{
	struct mfc_core *core;
	struct itmon_notifier *itmon_info = nb_data;
	int is_mfc_itmon = 0, is_master = 0;
	int ret = NOTIFY_OK;
	char name[10];
	size_t size;

	core = container_of(nb, struct mfc_core, itmon_nb);
	mfc_core_debug(2, "[MFCITMON] notifier: +\n");

	if (IS_ERR_OR_NULL(itmon_info)) {
		mfc_core_debug(2, "[MFCITMON] notifier: -\n");
		return ret;
	}

	/*
	 * Node name is defined in bootloader
	 * ex: MFC_D, MFC_D0, MFC_D1, MFD_D0, MFD_D1, MFC0_D0, MFC1_D0, MFC_P...
	 */
	if (core->id == MFC_CORE_MAIN) {
		size = strlen("MFC");
		snprintf(name, size + 1, "MFC");
	} else {
		size = strlen("MFD");
		snprintf(name, size + 1, "MFD");
	}

	/* print dump if it is an MFC ITMON error */
	if (itmon_info->port &&
			strncmp(name, itmon_info->port, size) == 0) {
		is_mfc_itmon = 1;
		is_master = 1;
	} else if (itmon_info->master &&
			strncmp(name, itmon_info->master, size) == 0) {
		is_mfc_itmon = 1;
		is_master = 1;
	} else if (itmon_info->dest &&
			strncmp(name, itmon_info->dest, size) == 0) {
		is_mfc_itmon = 1;
		is_master = 0;
	}

	if (!is_mfc_itmon) {
		mfc_core_debug(2, "[MFCITMON] It is not mfc itmon\n");
		return ret;
	}

	dev_err(core->device, "[MFCITMON] mfc_itmon_notifier: ++\n");
	dev_err(core->device, "[MFCITMON] MFC is %s\n", is_master ? "master" : "dest");
	if (!core->itmon_notified) {
		dev_err(core->device, "[MFCITMON] dump MFC information\n");
		core->itmon_notified = 1;
		call_dop(core, dump_and_broadcast, core);
	} else {
		dev_err(core->device, "[MFCITMON] MFC notifier has already been called. skip MFC information\n");
	}

	if (!core->dev->pdata->debug_mode && !core->dev->debugfs.debug_mode_en) {
		mfc_core_handle_error(core);
		if (core->dev->otf_inst_bits)
			mfc_core_otf_notify_error(core);
	} else {
		ret = NOTIFY_BAD;
	}

	dev_err(core->device, "[MFCITMON] mfc_itmon_notifier: --\n");

	return ret;
}
#endif

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
static int __mfc_core_s2mpu_fault_notifier(struct s2mpu_notifier_block *nb_block,
					struct s2mpu_notifier_info *nb_info)
{
	struct mfc_core *core;

	if ((strncmp("MFC0", nb_info->subsystem, strlen("MFC0")) == 0) ||
			(strncmp("MFC1", nb_info->subsystem, strlen("MFC1")) == 0)) {
		core = container_of(nb_block, struct mfc_core, mfc_s2mpu_nb);
	} else if ((strncmp("TZMP2_MFC0", nb_info->subsystem, strlen("TZMP2_MFC0")) == 0) ||
			(strncmp("TZMP2_MFC1", nb_info->subsystem, strlen("TZMP2_MFC1")) == 0)) {
		core = container_of(nb_block, struct mfc_core, mfc_s2mpu_nb_drm);
	} else {
		return S2MPU_NOTIFY_OK;
	}

	if (!core) {
		pr_err("There is no MFC core\n");
		return S2MPU_NOTIFY_BAD;
	}

	dev_err(core->device, "__mfc_core_s2mpu_fault_notifier: +\n");
	call_dop(core, dump_and_stop_always, core, "MFC S2MPU FAULT\n");
	dev_err(core->device, "__mfc_core_s2mpu_fault_notifier: -\n");

	return S2MPU_NOTIFY_BAD;
}
#endif

/* MFC probe function */
static int mfc_core_probe(struct platform_device *pdev)
{
	struct mfc_core *core;
	struct mfc_dev *dev;
	int ret = -ENOENT;
	int i;

	dev_info(&pdev->dev, "%s is called\n", __func__);

	core = devm_kzalloc(&pdev->dev, sizeof(struct mfc_core), GFP_KERNEL);
	if (!core) {
		dev_err(&pdev->dev, "Not enough memory for MFC device\n");
		return -ENOMEM;
	}

	core->device = &pdev->dev;

	/* set core id */
	of_property_read_u32(core->device->of_node, "id", &core->id);
	snprintf(core->name, sizeof(core->name), "MFC%d", core->id);

	/* register core to dev */
	dev = dev_get_drvdata(pdev->dev.parent);
	dev->core[core->id] = core;
	dev->num_core++;
	dev->num_subsystem++;
	core->dev = dev;
	core->core_ops = &mfc_core_ops;

	core->core_pdata = devm_kzalloc(&pdev->dev,
			sizeof(struct mfc_core_platdata), GFP_KERNEL);
	if (!core->core_pdata) {
		dev_err(&pdev->dev, "no memory for state\n");
		ret = -ENOMEM;
		goto err_pm;
	}

	ret = __mfc_core_parse_dt(core->device->of_node, core);
	if (ret)
		goto err_pm;

	atomic_set(&core->trace_ref_log, 0);
	core->mfc_trace_logging = g_mfc_core_trace_logging;

	mfc_core_pm_init(core);
	ret = __mfc_core_register_resource(pdev, core);
	if (ret)
		goto err_res_mem;

	ret = __mfc_core_update_llcaid(core);
	if (ret)
		goto err_res_mem;

	init_waitqueue_head(&core->cmd_wq);
	mfc_core_init_listable_wq_dev(core);

	platform_set_drvdata(pdev, core);
	mfc_core_init_memlog(pdev);

	mfc_core_init_hwlock(core);

	mfc_sched_init_core(core);

	/* MFC meerkat timer */
	core->meerkat_wq = create_singlethread_workqueue("mfc_core/meerkat");
	if (!core->meerkat_wq) {
		dev_err(&pdev->dev, "failed to create workqueue for meerkat\n");
		goto err_wq_meerkat;
	}
	INIT_WORK(&core->meerkat_work, mfc_core_meerkat_worker);
	atomic_set(&core->meerkat_tick_running, 0);
	atomic_set(&core->meerkat_tick_cnt, 0);
	atomic_set(&core->meerkat_run, 0);
	timer_setup(&core->meerkat_timer, mfc_core_meerkat_tick, 0);

	spin_lock_init(&core->batch_lock);

	/* MFC timer for HW idle checking */
	core->mfc_idle_wq = create_singlethread_workqueue("mfc_core/idle");
	if (!core->mfc_idle_wq) {
		dev_err(&pdev->dev, "failed to create workqueue for MFC QoS idle\n");
		goto err_wq_idle;
	}
	INIT_WORK(&core->mfc_idle_work, mfc_qos_idle_worker);
	timer_setup(&core->mfc_idle_timer, mfc_core_idle_checker, 0);
	mutex_init(&core->idle_qos_mutex);

	INIT_LIST_HEAD(&core->qos_queue);

	/* core butler worker */
	core->butler_wq = alloc_workqueue("mfc_core/butler", WQ_UNBOUND | WQ_HIGHPRI, 1);
	if (core->butler_wq == NULL) {
		dev_err(&pdev->dev, "failed to create workqueue for butler\n");
		goto err_butler_wq;
	}
	INIT_WORK(&core->butler_work, mfc_core_butler_worker);

	/* core QoS control worker */
	core->qos_ctrl_wq = alloc_workqueue("mfc_core/qos_ctrl", WQ_UNBOUND | WQ_HIGHPRI, 1);
	if (core->qos_ctrl_wq == NULL) {
		dev_err(&pdev->dev, "failed to create workqueue for QoS control\n");
		goto err_qos_ctrl_wq;
	}
#ifdef CONFIG_MFC_USE_BUS_DEVFREQ
	INIT_WORK(&core->qos_ctrl_work, mfc_qos_ctrl_worker);
#endif

	/* dump information call-back function */
	core->dump_ops = &mfc_core_dump_ops;

	atomic_set(&core->qos_req_cur, 0);
	mutex_init(&core->qos_mutex);
	mutex_init(&core->pm_qos_mutex);

	mfc_core_info("[QoS] control: mfc_freq(%d), mo(%d), bw(%d)\n",
			core->core_pdata->mfc_freq_control,
			core->core_pdata->mo_control,
			core->core_pdata->bw_control);
	mfc_core_info("[QoS]-------------------Default table\n");
	for (i = 0; i < core->core_pdata->num_default_qos_steps; i++)
		mfc_core_info("[QoS] table[%d] mfc: %d, int: %d, mif: %d, bts_scen: %s(%d)\n",
				i,
				core->core_pdata->default_qos_table[i].freq_mfc,
				core->core_pdata->default_qos_table[i].freq_int,
				core->core_pdata->default_qos_table[i].freq_mif,
				core->core_pdata->default_qos_table[i].name,
				core->core_pdata->default_qos_table[i].bts_scen_idx);
	mfc_core_info("[QoS]-------------------Encoder only table\n");
	for (i = 0; i < core->core_pdata->num_encoder_qos_steps; i++)
		mfc_core_info("[QoS] table[%d] mfc: %d, int: %d, mif: %d, bts_scen: %s(%d)\n",
				i,
				core->core_pdata->encoder_qos_table[i].freq_mfc,
				core->core_pdata->encoder_qos_table[i].freq_int,
				core->core_pdata->encoder_qos_table[i].freq_mif,
				core->core_pdata->encoder_qos_table[i].name,
				core->core_pdata->encoder_qos_table[i].bts_scen_idx);

	ret = samsung_iommu_register_fault_handler(core->device,
			mfc_core_sysmmu_fault_handler, core);
	if (ret) {
		dev_err(&pdev->dev, "failed to register sysmmu fault handler %d\n", ret);
		ret = -EPROBE_DEFER;
		goto err_sysmmu_fault_handler;
	}

	/* set async suspend/resume */
	device_enable_async_suspend(core->device);

	/* vOTF 1:1 mapping */
	core->domain = iommu_get_domain_for_dev(core->device);
	if (core->core_pdata->gdc_votf_base || core->core_pdata->dpu_votf_base) {
		ret = mfc_iommu_map_sfr(core);
		if (ret) {
			dev_err(&pdev->dev, "failed to map vOTF SFR\n");
			goto err_alloc_debug;
		}
	}

	mfc_alloc_firmware(core);

	core->logging_data = devm_kzalloc(&pdev->dev, sizeof(struct mfc_debug),
			GFP_KERNEL);
	if (!core->logging_data) {
		dev_err(&pdev->dev, "no memory for logging data\n");
		ret = -ENOMEM;
		goto err_alloc_debug;
	}

#ifdef CONFIG_MFC_USE_ITMON
	core->itmon_nb.notifier_call = __mfc_itmon_notifier;
	itmon_notifier_chain_register(&core->itmon_nb);
#endif

#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
	core->mfc_s2mpu_nb.subsystem = core->fw_buf.name;
	core->mfc_s2mpu_nb.notifier_call = __mfc_core_s2mpu_fault_notifier;
	exynos_s2mpu_notifier_call_register(&core->mfc_s2mpu_nb);

	core->mfc_s2mpu_nb_drm.subsystem = core->drm_fw_buf.name;
	core->mfc_s2mpu_nb_drm.notifier_call = __mfc_core_s2mpu_fault_notifier;
	exynos_s2mpu_notifier_call_register(&core->mfc_s2mpu_nb_drm);
#endif

#if IS_ENABLED(CONFIG_MFC_USE_COREDUMP)
	core->dbg_info.size = MFC_DUMP_BUF_SIZE;
	mfc_mem_vmem_alloc(dev, &core->dbg_info.addr, core->dbg_info.size, "dbg_info");
#endif

	mfc_core_info("%s is completed\n", core->name);

	return 0;

err_alloc_debug:
	samsung_iommu_unregister_fault_handler(&pdev->dev);
err_sysmmu_fault_handler:
	destroy_workqueue(core->qos_ctrl_wq);
err_qos_ctrl_wq:
	destroy_workqueue(core->butler_wq);
err_butler_wq:
	if (timer_pending(&core->mfc_idle_timer))
		del_timer(&core->mfc_idle_timer);
	destroy_workqueue(core->mfc_idle_wq);
err_wq_idle:
	if (timer_pending(&core->meerkat_timer))
		del_timer(&core->meerkat_timer);
	destroy_workqueue(core->meerkat_wq);
err_wq_meerkat:
	mfc_core_deinit_memlog(core);
err_res_mem:
	mfc_core_pm_final(core);
err_pm:
	return ret;
}

/* Remove the driver */
static void mfc_core_remove(struct platform_device *pdev)
{
	struct mfc_core *core = platform_get_drvdata(pdev);

	mfc_core_info("++%s remove\n", core->name);

	mfc_mem_vmem_free(core->dev, &core->dbg_info.addr, "dbg_info");
	samsung_iommu_unregister_fault_handler(&pdev->dev);
#ifdef CONFIG_MFC_USE_ITMON
	if (core->itmon_nb.notifier_call)
		itmon_notifier_chain_unregister(&core->itmon_nb);
#endif
	if (timer_pending(&core->meerkat_timer))
		del_timer(&core->meerkat_timer);
	flush_workqueue(core->meerkat_wq);
	destroy_workqueue(core->meerkat_wq);
	if (timer_pending(&core->mfc_idle_timer))
		del_timer(&core->mfc_idle_timer);
	flush_workqueue(core->mfc_idle_wq);
	destroy_workqueue(core->mfc_idle_wq);
	flush_workqueue(core->butler_wq);
	destroy_workqueue(core->butler_wq);
	flush_workqueue(core->qos_ctrl_wq);
	destroy_workqueue(core->qos_ctrl_wq);
	mfc_core_destroy_listable_wq_core(core);

	mfc_release_common_context(core);
	mfc_release_firmware(core);
	core->fw.status = 0;

	mfc_core_pm_final(core);
	mfc_core_deinit_memlog(core);

	mfc_core_info("--%s remove\n", core->name);
	return;
}

static void mfc_core_shutdown(struct platform_device *pdev)
{
	struct mfc_core *core = platform_get_drvdata(pdev);
	struct mfc_dev *dev = core->dev;
	int ret;

	mfc_core_info("%s core shutdown is called\n", core->name);
	if (core->shutdown) {
		mfc_core_info("%s core shutdown was already performed\n", core->name);
		return;
	}

	mutex_lock(&dev->mfc_mutex);
	if (!mfc_core_get_pwr_ref_cnt(core)) {
		core->shutdown = 1;
		mfc_core_info("MFC is not running\n");
		mutex_unlock(&dev->mfc_mutex);
		return;
	}

	ret = mfc_core_get_hwlock_dev(core);
	if (ret < 0)
		mfc_core_err("Failed to get hwlock\n");

	mfc_core_risc_off(core);
	core->sched->clear_all_work(core);
	mfc_core_release_hwlock_dev(core);

	core->shutdown = 1;
	mutex_unlock(&dev->mfc_mutex);

	mfc_core_info("%s core shutdown completed\n", core->name);
}

#if IS_ENABLED(CONFIG_PM_SLEEP)
static int mfc_core_suspend(struct device *device)
{
	struct mfc_core *core = platform_get_drvdata(to_platform_device(device));

	if (!core) {
		dev_err(device, "no mfc device to run\n");
		return -EINVAL;
	}

	mfc_core_debug(2, "MFC suspend will be handled by main driver\n");

	return 0;
}

static int mfc_core_resume(struct device *device)
{
	struct mfc_core *core = platform_get_drvdata(to_platform_device(device));

	if (!core) {
		dev_err(device, "no mfc core to run\n");
		return -EINVAL;
	}

	mfc_core_debug(2, "MFC resume will be handled by main driver\n");

	return 0;
}
#endif

#if IS_ENABLED(CONFIG_PM)
static int mfc_core_runtime_suspend(struct device *device)
{
	struct mfc_core *core = platform_get_drvdata(to_platform_device(device));

	mfc_core_debug(3, "mfc runtime suspend\n");

	return 0;
}

static int mfc_core_runtime_idle(struct device *dev)
{
	return 0;
}

static int mfc_core_runtime_resume(struct device *device)
{
	struct mfc_core *core = platform_get_drvdata(to_platform_device(device));

	mfc_core_debug(3, "mfc runtime resume\n");

	return 0;
}
#endif

/* Power management */
static const struct dev_pm_ops mfc_core_pm_ops = {
	SET_SYSTEM_SLEEP_PM_OPS(mfc_core_suspend, mfc_core_resume)
	SET_RUNTIME_PM_OPS(
			mfc_core_runtime_suspend,
			mfc_core_runtime_resume,
			mfc_core_runtime_idle
	)
};

static const struct of_device_id exynos_mfc_core_match[] = {
	{
		.compatible = "samsung,exynos-mfc-core",
	},
	{},
};
MODULE_DEVICE_TABLE(of, exynos_mfc_core_match);

struct platform_driver mfc_core_driver = {
	.probe		= mfc_core_probe,
	.remove		= mfc_core_remove,
	.shutdown	= mfc_core_shutdown,
	.driver	= {
		.name	= MFC_CORE_NAME,
		.owner	= THIS_MODULE,
		.pm	= &mfc_core_pm_ops,
		.of_match_table = of_match_ptr(exynos_mfc_core_match),
	},
};

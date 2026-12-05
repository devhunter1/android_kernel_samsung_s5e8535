// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 * Pablo v14.30 specific functions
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

#if IS_ENABLED(CONFIG_EXYNOS_SCI)
#include <soc/samsung/exynos-sci.h>
#endif

#include "is-config.h"
#include "is-param.h"
#include "is-type.h"
#include "is-core.h"
#include "is-hw-chain.h"
#include "is-device-sensor.h"
#include "is-device-csi.h"
#include "is-device-ischain.h"
#include "pablo-sync-reprocessing.h"
#include "../../interface/is-interface-ischain.h"
#include "is-hw.h"
#include "../../interface/is-interface-library.h"
#include "votf/pablo-votf.h"
#include "is-hw-dvfs.h"
#include "pablo-device-iommu-group.h"
#include "is-hw-api-csis_pdp_top.h"
#include "pablo-hw-api-ipp.h"
#include "pablo-smc.h"
#include "pablo-crta-interface.h"
#include "pablo-crta-bufmgr.h"
#include "pablo-irq.h"
#include "is-hw-param-debug.h"
#include "pablo-json.h"

#define REQ_CINROW_RATIO   30 /* 30% of sensor v_valid */
#define DVFS_LEVEL_RATIO   2 /* clock change ratio */
#define MAX_FRAME_DURATION 33000 /* 33ms */

#define CHK_HW_IPP(hw_id) (hw_id >= DEV_HW_3AA0 && hw_id <= DEV_HW_3AA_MAX)
#define CHK_HW_ITP(hw_id) (hw_id >= DEV_HW_ISP0 && hw_id <= DEV_HW_ISP1)

static const struct is_reg sysreg_is_regs[SYSREG_IS_REG_CNT] = {
	{0x044C, "MIPI_PHY_CON0"},
	{0x0460, "IS_USER_GLUE_CON0"},
	{0x0464, "IS_USER_GLUE_CON2"},
	{0x0468, "IS_USER_GLUE_CON4"},
	{0x0470, "IS_USER_GLUE_CON6"},
	{0x0474, "IS_USER_GLUE_CON8"},
	{0x0478, "IS_USER_GLUE_CON10"},
};

static const struct is_field sysreg_is_fields[SYSREG_IS_REG_FIELD_CNT] = {
	{"MIPI_DPHY_CONFIG", 6, 1, RW, 0x0},
	{"MIPI_RESETN_DPHY_S1", 3, 1, RW, 0x0},
	{"MIPI_RESETN_DPHY_S", 2, 1, RW, 0x0},
	{"MIPI_RESETN_DCPHY_S1", 1, 1, RW, 0x0},
	{"MIPI_RESETN_DCPHY_S", 0, 1, RW, 0x0},
	{"MUX_FOR_OTF0", 0, 2, RW, 0x0},
	{"MUX_FOR_OTF1", 0, 2, RW, 0x1},
	{"MASK_FOR_CSIS0_OTF", 0, 1, RW, 0x0},
	{"MASK_FOR_CSIS1_OTF", 0, 1, RW, 0x0},
	{"MASK_FOR_CSIS2_OTF", 0, 1, RW, 0x0},
	{"MASK_FOR_CSIS3_OTF", 0, 1, RW, 0x0},
};

static const enum is_subdev_id subdev_id[GROUP_SLOT_MAX] = {
	[GROUP_SLOT_SENSOR] = ENTRY_SENSOR,
	/* there's no PDP in v14.30, but it has been added for compatibility  */
	[GROUP_SLOT_PAF] = ENTRY_PAF,
	[GROUP_SLOT_3AA] = ENTRY_3AA,
	[GROUP_SLOT_ISP] = ENTRY_ISP,
	[GROUP_SLOT_MCS] = ENTRY_MCS,
};

static const char *const subdev_id_name[GROUP_SLOT_MAX] = {
	[GROUP_SLOT_SENSOR] = "SSX",
	[GROUP_SLOT_PAF] = "PXS",
	[GROUP_SLOT_3AA] = "IPP",
	[GROUP_SLOT_ISP] = "ITP",
	[GROUP_SLOT_MCS] = "MCSC",
};

static const struct is_subdev_ops *(*subdev_ops[GROUP_SLOT_MAX])(void) = {
	[0 ... GROUP_SLOT_MAX - 1] = NULL,
	[GROUP_SLOT_SENSOR] = pablo_get_is_subdev_sensor_ops,
	[GROUP_SLOT_3AA] = pablo_get_is_subdev_ipp_ops,
	[GROUP_SLOT_ISP] = pablo_get_is_subdev_isp_ops,
	[GROUP_SLOT_MCS] = pablo_get_is_subdev_mcs_ops,
};

static struct pablo_rta_frame_info __prfi[IS_STREAM_COUNT];

static const int ioresource_to_hw_id[IORESOURCE_MAX] = {
	[0 ... IORESOURCE_MAX - 1] = DEV_HW_END,
	[IORESOURCE_3AA0] = DEV_HW_3AA0,
	[IORESOURCE_3AA1] = DEV_HW_3AA1,
	[IORESOURCE_ISP0] = DEV_HW_ISP0,
	[IORESOURCE_MCS0] = DEV_HW_MCSC0,
	[IORESOURCE_MCS1] = DEV_HW_MCSC1,
};

static const u32 s2mpu_address_table[SYSMMU_DMAX_S2] = {
	[SYSMMU_D0_IS_S2 ... SYSMMU_DMAX_S2 - 1] = 0,
	[SYSMMU_D0_IS_S2] = 0x15190000,
	[SYSMMU_D1_IS_S2] = 0x151A0000,
	[SYSMMU_D_ICPU_S2] = 0x15870000,
	[SYSMMU_D_MFCMSCL_S2] = 0x12E70000,
};

const int *is_hw_get_ioresource_to_hw_id(void)
{
	return ioresource_to_hw_id;
}

static inline void __is_isr_host(void *data, int handler_id)
{
	struct is_interface_hwip *itf_hw = NULL;
	struct hwip_intr_handler *intr_hw = NULL;

	itf_hw = (struct is_interface_hwip *)data;
	intr_hw = &itf_hw->handler[handler_id];

	if (intr_hw->valid)
		intr_hw->handler(intr_hw->id, (void *)itf_hw->hw_ip);
	else
		err_itfc("[ID:%d](1) empty handler!!", itf_hw->id);
}

/*
 * Interrupt handler definitions
 */
/* IPP0 */
static irqreturn_t __is_isr1_3aa0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_3aa0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

/* IPP1 */
static irqreturn_t __is_isr1_3aa1(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_3aa1(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

/* ITP0 */
static irqreturn_t __is_isr1_itp0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_itp0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

/* MCSC */
static irqreturn_t __is_isr1_mcs0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr1_mcs1(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

/*
 * HW group related functions
 */
void is_hw_get_subdev_info(u32 slot, u32 *id, const char **name, const struct is_subdev_ops **sops)
{
	*id = subdev_id[slot];
	*name = subdev_id_name[slot];
	*sops = subdev_ops[slot] ? subdev_ops[slot]() : NULL;
}

int is_hw_group_open(void *group_data)
{
	int ret = 0;
	u32 group_id;
	struct is_subdev *leader;
	struct is_group *group;
	struct is_device_ischain *device;

	if (PABLO_WARN(!group_data))
		return -EINVAL;

	group = group_data;
	leader = &group->leader;
	device = group->device;
	group_id = group->id;

	switch (group_id) {
	case GROUP_ID_SS0:
	case GROUP_ID_SS1:
	case GROUP_ID_SS2:
	case GROUP_ID_SS3:
		leader->constraints_width = GROUP_SENSOR_MAX_WIDTH;
		leader->constraints_height = GROUP_SENSOR_MAX_HEIGHT;
		break;
	case GROUP_ID_3AA0:
	case GROUP_ID_3AA1:
		leader->constraints_width = GROUP_3AA_MAX_WIDTH;
		leader->constraints_height = GROUP_3AA_MAX_HEIGHT;
		break;
	case GROUP_ID_ISP0:
	case GROUP_ID_MCS0:
		leader->constraints_width = GROUP_ITP_MAX_WIDTH;
		leader->constraints_height = GROUP_ITP_MAX_HEIGHT;
		break;
	case GROUP_ID_MCS1:
		leader->constraints_width = GROUP_MCSC_MFC_MAX_WIDTH;
		leader->constraints_height = GROUP_MCSC_MFC_MAX_HEIGHT;
		break;
	default:
		merr("(%s) is invalid", group, group_id_name[group_id]);
		break;
	}

	return ret;
}

int is_get_hw_list(int group_id, int *hw_list)
{
	int i;
	int hw_index = 0;

	/* initialization */
	for (i = 0; i < GROUP_HW_MAX; i++)
		hw_list[i] = -1;

	switch (group_id) {
	case GROUP_ID_3AA0:
		hw_list[hw_index] = DEV_HW_3AA0; hw_index++;
		break;
	case GROUP_ID_3AA1:
		hw_list[hw_index] = DEV_HW_3AA1; hw_index++;
		break;
	case GROUP_ID_ISP0:
		hw_list[hw_index] = DEV_HW_ISP0; hw_index++;
		break;
	case GROUP_ID_MCS0:
		hw_list[hw_index] = DEV_HW_MCSC0; hw_index++;
		break;
	case GROUP_ID_MCS1:
		hw_list[hw_index] = DEV_HW_MCSC1; hw_index++;
		break;
	case GROUP_ID_MAX:
		break;
	default:
		err("Invalid group%d(%s)", group_id, group_id_name[group_id]);
		break;
	}

	return hw_index;
}
/*
 * System registers configurations
 */
static inline int __is_hw_get_address(struct platform_device *pdev,
				struct is_interface_hwip *itf_hwip,
				int hw_id, char *hw_name,
				u32 resource_id, enum base_reg_index reg_index,
				bool alloc_memlog)
{
	struct resource *mem_res = NULL;
	struct device *dev = &pdev->dev;

	mem_res = platform_get_resource(pdev, IORESOURCE_MEM, resource_id);
	if (!mem_res) {
		dev_err(&pdev->dev, "Failed to get io memory region\n");
		return -EINVAL;
	}

	itf_hwip->hw_ip->regs_start[reg_index] = mem_res->start;
	itf_hwip->hw_ip->regs_end[reg_index] = mem_res->end;
	itf_hwip->hw_ip->regs[reg_index] =
		devm_ioremap(dev, mem_res->start, resource_size(mem_res));
	if (!itf_hwip->hw_ip->regs[reg_index]) {
		dev_err(&pdev->dev, "Failed to remap io region\n");
		return -EINVAL;
	}

	if (alloc_memlog)
		is_debug_memlog_alloc_dump(mem_res->start, 0, resource_size(mem_res), hw_name);

	info_itfc("[ID:%2d] %s VA(0x%pK)\n", hw_id, hw_name, itf_hwip->hw_ip->regs[reg_index]);

	return 0;
}

int is_hw_get_address(void *itfc_data, void *pdev_data, int hw_id)
{
	struct platform_device *pdev = NULL;
	struct is_interface_hwip *itf_hwip = NULL;

	if (PABLO_WARN(!itfc_data))
		return -EINVAL;
	if (PABLO_WARN(!pdev_data))
		return -EINVAL;

	itf_hwip = (struct is_interface_hwip *)itfc_data;
	pdev = (struct platform_device *)pdev_data;

	itf_hwip->hw_ip->dump_for_each_reg = NULL;
	itf_hwip->hw_ip->dump_reg_list_size = 0;

	switch (hw_id) {
	case DEV_HW_3AA0:
		__is_hw_get_address(pdev, itf_hwip, hw_id, "IPP0", IORESOURCE_3AA0, REG_SETA, true);
		break;
	case DEV_HW_3AA1:
		__is_hw_get_address(pdev, itf_hwip, hw_id, "IPP1", IORESOURCE_3AA1, REG_SETA, true);
		break;
	case DEV_HW_ISP0:
		__is_hw_get_address(pdev, itf_hwip, hw_id, "ITP", IORESOURCE_ISP0, REG_SETA, true);
		break;
	case DEV_HW_MCSC0:
		__is_hw_get_address(pdev, itf_hwip, hw_id, "MCSC0", IORESOURCE_MCS0, REG_SETA, true);
		break;
	case DEV_HW_MCSC1:
		__is_hw_get_address(pdev, itf_hwip, hw_id, "MCSC1", IORESOURCE_MCS1, REG_SETA, true);
		break;
	default:
		probe_err("hw_id(%d) is invalid", hw_id);
		return -EINVAL;
	}

	return 0;
}

int is_hw_get_irq(void *itfc_data, void *pdev_data, int hw_id)
{
	struct is_interface_hwip *itf_hwip = NULL;
	struct platform_device *pdev = NULL;
	int ret = 0;

	if (PABLO_WARN(!itfc_data))
		return -EINVAL;

	itf_hwip = (struct is_interface_hwip *)itfc_data;
	pdev = (struct platform_device *)pdev_data;

	switch (hw_id) {
	case DEV_HW_3AA0:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 0);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq ipp0-1\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 1);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq ipp0-2\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_3AA1:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 2);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq ipp1-1\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 3);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq ipp1-2\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_ISP0:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 4);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq itp0-1\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 5);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq itp0-2\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_MCSC0:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 6);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq mcsc0\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_MCSC1:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 7);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq mcsc1\n");
			return -EINVAL;
		}
		break;
	default:
		probe_err("hw_id(%d) is invalid", hw_id);
		return -EINVAL;
	}

	return ret;
}

static inline int __is_hw_request_irq(struct is_interface_hwip *itf_hwip,
	const char *name, int isr_num,
	unsigned int added_irq_flags,
	irqreturn_t (*func)(int, void *))
{
	size_t name_len = 0;
	int ret = 0;

	name_len = sizeof(itf_hwip->irq_name[isr_num]);
	snprintf(itf_hwip->irq_name[isr_num], name_len, "%s-%d", name, isr_num);

	ret = pablo_request_irq(itf_hwip->irq[isr_num], func,
		itf_hwip->irq_name[isr_num],
		added_irq_flags,
		itf_hwip);
	if (ret) {
		err_itfc("[HW:%s] request_irq [%d] fail", name, isr_num);
		return -EINVAL;
	}

	itf_hwip->handler[isr_num].id = isr_num;
	itf_hwip->handler[isr_num].valid = true;

	return ret;
}

int is_hw_request_irq(void *itfc_data, int hw_id)
{
	struct is_interface_hwip *itf_hwip = NULL;
	int ret = 0;

	if (PABLO_WARN(!itfc_data))
		return -EINVAL;

	itf_hwip = (struct is_interface_hwip *)itfc_data;

	switch (hw_id) {
	case DEV_HW_3AA0:
		ret = __is_hw_request_irq(itf_hwip, "ipp0-0", INTR_HWIP1, IRQF_TRIGGER_NONE, __is_isr1_3aa0);
		ret = __is_hw_request_irq(itf_hwip, "ipp0-1", INTR_HWIP2, IRQF_TRIGGER_NONE, __is_isr2_3aa0);
		break;
	case DEV_HW_3AA1:
		ret = __is_hw_request_irq(itf_hwip, "ipp1-0", INTR_HWIP1, IRQF_TRIGGER_NONE, __is_isr1_3aa1);
		ret = __is_hw_request_irq(itf_hwip, "ipp1-1", INTR_HWIP2, IRQF_TRIGGER_NONE, __is_isr2_3aa1);
		break;
	case DEV_HW_ISP0:
		ret = __is_hw_request_irq(itf_hwip, "itp0-0", INTR_HWIP1, IRQF_TRIGGER_NONE, __is_isr1_itp0);
		ret = __is_hw_request_irq(itf_hwip, "itp0-1", INTR_HWIP2, IRQF_TRIGGER_NONE, __is_isr2_itp0);
		break;
	case DEV_HW_MCSC0:
		ret = __is_hw_request_irq(itf_hwip, "mcs0", INTR_HWIP1, IRQF_TRIGGER_NONE, __is_isr1_mcs0);
		break;
	case DEV_HW_MCSC1:
		ret = __is_hw_request_irq(itf_hwip, "mcs1", INTR_HWIP1, IRQF_TRIGGER_NONE, __is_isr1_mcs1);
		break;
	default:
		probe_err("hw_id(%d) is invalid", hw_id);
		return -EINVAL;
	}

	return ret;
}

void is_hw_camif_init(void)
{
}

#if (IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON))
void is_hw_s2mpu_cfg(void)
{
	void __iomem *reg;
	int idx;

	pr_info("[DBG] S2MPU disable\n");

	for (idx = 0; idx < SYSMMU_DMAX_S2; idx++) {
		if (!s2mpu_address_table[idx])
			continue;

		reg = ioremap(s2mpu_address_table[idx], 0x4);
		writel(0x0, reg);
		iounmap(reg);
	}
}
PST_EXPORT_SYMBOL(is_hw_s2mpu_cfg);
#endif

static inline int __is_hw_check_csi_ch(void __iomem *base_addr, u32 csi_ch, u32 *check_csi_ch)
{
	u32 i = 0;

	if (*check_csi_ch == csi_ch) {
		/* switch to others ch */
		for (i = 0; i < CSI_ID_E; i++) {
			if (*check_csi_ch == i)
				continue;
			*check_csi_ch = i;
			break;
		}
		info("Change another GLUE_CON configurate: %d --> %d\n", csi_ch, *check_csi_ch);
		return true;
	}
	return false;
}

static inline int __is_hw_mask_for_csis_otf_cfg(void __iomem *base_addr,
	struct pablo_camif_otf_info *otf_info, u32 *use_otf)
{
	switch (otf_info->csi_ch) {
	case CSI_ID_A:
		is_hw_set_field(base_addr,
			&sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON4],
			&sysreg_is_fields[SYSREG_F_MASK_FOR_CSIS0_OTF], *use_otf);
		break;
	case CSI_ID_B:
		is_hw_set_field(base_addr,
			&sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON6],
			&sysreg_is_fields[SYSREG_F_MASK_FOR_CSIS1_OTF], *use_otf);
		break;
	case CSI_ID_C:
		is_hw_set_field(base_addr,
			&sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON8],
			&sysreg_is_fields[SYSREG_F_MASK_FOR_CSIS2_OTF], *use_otf);
		break;
	case CSI_ID_D:
		is_hw_set_field(base_addr,
			&sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON10],
			&sysreg_is_fields[SYSREG_F_MASK_FOR_CSIS3_OTF], *use_otf);
		break;
	default:
		err("invalid csi channel(%d)\n", otf_info->csi_ch);
		break;
	}
	return 0;
}

static inline int __is_hw_mux_for_otf_cfg(void __iomem *base_addr,
	struct pablo_camif_otf_info *otf_info, int id, u32 *use_otf)
{
	u32 check_csi_ch = 0;
	bool need_switch_ch = false;

	switch (id) {
	case GROUP_ID_3AA0:
		check_csi_ch = is_hw_get_field(base_addr,
			&sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON2],
			&sysreg_is_fields[SYSREG_F_MUX_FOR_OTF1]);
		need_switch_ch = __is_hw_check_csi_ch(base_addr, otf_info->csi_ch, &check_csi_ch);
		if (need_switch_ch)
			is_hw_set_field(base_addr,
				&sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON2],
				&sysreg_is_fields[SYSREG_F_MUX_FOR_OTF1], check_csi_ch);

		is_hw_set_field(base_addr,
			&sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON0],
			&sysreg_is_fields[SYSREG_F_MUX_FOR_OTF0], otf_info->csi_ch);
		break;
	case GROUP_ID_3AA1:
		check_csi_ch = is_hw_get_field(base_addr,
			&sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON0],
			&sysreg_is_fields[SYSREG_F_MUX_FOR_OTF0]);
		need_switch_ch = __is_hw_check_csi_ch(base_addr, otf_info->csi_ch, &check_csi_ch);
		if (need_switch_ch)
			is_hw_set_field(base_addr,
				&sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON0],
				&sysreg_is_fields[SYSREG_F_MUX_FOR_OTF0], check_csi_ch);
		is_hw_set_field(base_addr,
			&sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON2],
			&sysreg_is_fields[SYSREG_F_MUX_FOR_OTF1], otf_info->csi_ch);
		break;
	default:
		*use_otf = 0;
		break;
	}
	return 0;
}

int is_hw_camif_cfg(void *sensor_data, bool enable)
{
	void __iomem *is_sys_regs;
	struct is_device_sensor *sensor;
	struct is_device_csi *csi;
	struct pablo_camif_otf_info *otf_info;
	struct is_core *core;
	struct is_device_ischain *ischain;
	int i, next_group_id;
	u32 tpt_lane = 0;
	u32 use_otf = 1;

	if (PABLO_WARN(!sensor_data))
		return -EINVAL;

	sensor = sensor_data;
	csi = v4l2_get_subdevdata(sensor->subdev_csi);
	otf_info = &csi->otf_info;
	core = is_get_is_core();
	ischain = sensor->ischain;

	for (i = 0; i < IS_SENSOR_COUNT; i++) {
		if (test_bit(IS_SENSOR_OPEN, &core->sensor[i].state)) {
			struct is_device_csi *csi_tmp = v4l2_get_subdevdata(core->sensor[i].subdev_csi);

			if (!csi_tmp) {
				merr("csi is null\n", sensor);
				return -ENODEV;
			}

			if (csi_tmp->otf_info.csi_ch == CSI_ID_D) {
				minfo("CSI_D detected in multiple sensor, using 2+2 PHY\n", sensor);
				tpt_lane = 1;
			}
		}
	}

	is_sys_regs = ioremap(SYSREG_IS_BASE_ADDR, SZ_4K);

	mutex_lock(&ischain->resourcemgr->sysreg_lock);

	next_group_id = ischain->group[GROUP_SLOT_3AA]->id;

	if (enable) {
		__is_hw_mux_for_otf_cfg(is_sys_regs, otf_info, next_group_id, &use_otf);
		is_hw_set_field(is_sys_regs,
			&sysreg_is_regs[SYSREG_R_MIPI_PHY_CON0],
			&sysreg_is_fields[SYSREG_F_MIPI_DPHY_CONFIG], tpt_lane);
	} else {
		use_otf = 0;
	}

	__is_hw_mask_for_csis_otf_cfg(is_sys_regs, otf_info, &use_otf);

	if (use_otf)
		info("USE path CSIS(%d) - IPP(%d)\n", otf_info->csi_ch, next_group_id);

	mutex_unlock(&ischain->resourcemgr->sysreg_lock);

	info("SYSREG_GLUE_CON: 0[%x], 2[%x], 4[%x], 6[%x], 8[%x], 10[%x]\n",
		is_hw_get_reg(is_sys_regs, &sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON0]),
		is_hw_get_reg(is_sys_regs, &sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON2]),
		is_hw_get_reg(is_sys_regs, &sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON4]),
		is_hw_get_reg(is_sys_regs, &sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON6]),
		is_hw_get_reg(is_sys_regs, &sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON8]),
		is_hw_get_reg(is_sys_regs, &sysreg_is_regs[SYSREG_R_IS_USER_GLUE_CON10]));

	iounmap(is_sys_regs);

	return 0;
}

int is_hw_ischain_enable(struct is_core *core)
{
	int ret = 0;
	struct is_interface_hwip *itf_hwip = NULL;
	struct is_interface_ischain *itfc;
	struct is_hardware *hw;
	int hw_slot;
	u32 idx, i;

	itfc = &core->interface_ischain;
	hw = &core->hardware;

	/* irq affinity should be restored after S2R at gic600 */
	for (idx = 0; idx < IORESOURCE_MAX; idx++) {
		if (ioresource_to_hw_id[idx] >= DEV_HW_END)
			continue;

		hw_slot = CALL_HW_CHAIN_INFO_OPS(hw, get_hw_slot_id, ioresource_to_hw_id[idx]);
		itf_hwip = &(itfc->itf_ip[hw_slot]);

		for (i = 0; i < INTR_HWIP_MAX; i++) {
			if (!itf_hwip->handler[i].valid)
				continue;

			pablo_set_affinity_irq(itf_hwip->irq[i], true);
		}
	}

	/* NEED TO CHECK */
	votfitf_disable_service();

	info("%s: complete\n", __func__);

	return ret;
}

#ifdef ENABLE_HWACG_CONTROL
#define NUM_OF_CSIS 4
void is_hw_csi_qchannel_enable_all(bool enable)
{
	phys_addr_t csis_cmn_ctrls[NUM_OF_CSIS] = {
		0x15000004,
		0x15010004,
		0x15020004,
		0x15090004,
	};
	void __iomem *base;
	u32 val;
	int i;

	if (enable) {
		/* CSIS_LINK */
		for (i = 0; i < NUM_OF_CSIS; i++) {
			base = ioremap(csis_cmn_ctrls[i], SZ_4);
			val = readl(base);
			writel(val | (1 << 20), base);
			iounmap(base);
		}
	}
}
#endif

void is_hw_configure_llc(bool on, void *ischain, ulong *llc_state)
{
	dbg("not supported");
}
KUNIT_EXPORT_SYMBOL(is_hw_configure_llc);

void is_hw_configure_bts_scen(struct is_resourcemgr *resourcemgr, int scenario_id)
{
	dbg("not supported");
}

int is_hw_get_capture_slot(struct is_frame *frame, dma_addr_t **taddr, u64 **taddr_k, u32 vid)
{
	int ret = 0;
	dma_addr_t *p = NULL;
	u64 *kp = NULL;

	if (taddr)
		*taddr = NULL;
	if (taddr_k)
		*taddr_k = NULL;

	switch (vid) {
	/* IPP */
	case IS_LVN_IPP0_ZSL:
	case IS_LVN_IPP1_ZSL:
		p = frame->dva_ipp_zsl;
		break;
	case IS_LVN_IPP0_STRP:
	case IS_LVN_IPP1_STRP:
		p = frame->dva_ipp_strp;
		break;
	case IS_LVN_IPP0_STAT:
	case IS_LVN_IPP1_STAT:
		p = frame->dva_ipp_stat;
		break;
	case IS_LVN_IPP0_DRC_ZSL:
	case IS_LVN_IPP1_DRC_ZSL:
		p = frame->dva_ipp_drc_zsl;
		break;
	case IS_LVN_IPP0_DRC_STRP:
	case IS_LVN_IPP1_DRC_STRP:
		p = frame->dva_ipp_drc_strp;
		break;
	/* ITP */
	case IS_LVN_ITP_DRC:
		p = frame->dva_itp_drc;
		break;
	case IS_LVN_ITP_YUV:
		p = frame->dva_itp_yuv;
		break;
	case IS_LVN_ITP_CR:
		kp = frame->kva_itp_rta_info;
		break;
	/* MCSC */
	case IS_LVN_MCSC0_P0:
	case IS_LVN_MCSC1_P0:
		p = frame->sc0TargetAddress;
		break;
	default:
		err_hw("Unsupported vid(%d)", vid);
		ret = -EINVAL;
	}

	if (taddr)
		*taddr = p;
	if (taddr_k)
		*taddr_k = kp;

	/* Clear subdev frame's target address before set */
	if (taddr && *taddr)
		memset(*taddr, 0x0, sizeof(typeof(**taddr)) * IS_MAX_PLANES);
	if (taddr_k && *taddr_k)
		memset(*taddr_k, 0x0, sizeof(typeof(**taddr_k)) * IS_MAX_PLANES);

	return ret;
}

void is_hw_fill_target_address(u32 hw_id, struct is_frame *dst, struct is_frame *src,
	bool reset)
{
	/* A previous address should not be cleared for sysmmu debugging. */
	reset = false;

	switch (hw_id) {
	case DEV_HW_3AA0:
	case DEV_HW_3AA1:
		TADDR_COPY(dst, src, dva_ipp_zsl, reset);
		TADDR_COPY(dst, src, dva_ipp_strp, reset);
		TADDR_COPY(dst, src, dva_ipp_stat, reset);
		TADDR_COPY(dst, src, dva_ipp_drc_zsl, reset);
		TADDR_COPY(dst, src, dva_ipp_drc_strp, reset);
		break;
	case DEV_HW_ISP0:
		TADDR_COPY(dst, src, dva_itp_drc, reset);
		TADDR_COPY(dst, src, dva_itp_yuv, reset);
		TADDR_COPY(dst, src, kva_itp_rta_info, reset);
		break;
	case DEV_HW_MCSC0:
	case DEV_HW_MCSC1:
		TADDR_COPY(dst, src, sc0TargetAddress, reset);
		/* only one port */
		break;
	default:
		err("[%d] Invalid hw id(%d)", src->instance, hw_id);
		break;
	}
}

struct is_mem *is_hw_get_iommu_mem(u32 vid)
{
	struct is_core *core = is_get_is_core();

	if (!core)
		return NULL;

	return &core->resourcemgr.mem;
}

void is_hw_print_target_dva(struct is_frame *leader_frame, u32 instance)
{
	u32 i, j;

	for (i = 0; i < IS_MAX_PLANES; i++) {
		for (j = 0; j < CSI_VIRTUAL_CH_MAX; j++)
			IS_PRINT_MULTI_TARGET_DVA(dva_ssvc);

		IS_PRINT_TARGET_DVA(dva_ipp_zsl);
		IS_PRINT_TARGET_DVA(dva_ipp_strp);
		IS_PRINT_TARGET_DVA(dva_ipp_stat);
		IS_PRINT_TARGET_DVA(dva_ipp_drc_zsl);
		IS_PRINT_TARGET_DVA(dva_ipp_drc_strp);
		IS_PRINT_TARGET_DVA(dva_itp_drc);
		IS_PRINT_TARGET_DVA(dva_itp_yuv);
		IS_PRINT_TARGET_DVA(sc0TargetAddress);
	}
}

/* NEED TO CHECK */
int is_hw_get_crta_buf_size(enum pablo_crta_buf_type buf_type, u32 *width, u32 *height, u32 *bpp)
{
	int ret = 0;
	struct ipp_stat_buf_info info;

	switch (buf_type) {
	case PABLO_CRTA_BUF_PCFI:
		*width = (u32)sizeof(struct pablo_crta_frame_info);
		*height = 1;
		*bpp = 8;
		break;
	case PABLO_CRTA_BUF_PCSI:
		*width = (u32)sizeof(struct pablo_crta_sensor_info);
		*height = 1;
		*bpp = 8;
		break;
	case PABLO_CRTA_BUF_SS_CTRL:
		*width = (u32)sizeof(struct pablo_sensor_control_info);
		*height = 1;
		*bpp = 8;
		break;
	case PABLO_CRTA_BUF_CDAF:
		ret = ipp_hw_g_stat_size(IS_IPP_CDAF, &info);
		*width = info.w;
		*height = info.h;
		*bpp = info.bpp;
		break;
	case PABLO_CRTA_BUF_RGBY_HIST:
		ret = ipp_hw_g_stat_size(IS_IPP_STAT, &info);
		*width = info.w;
		*height = info.h;
		*bpp = info.bpp;
		break;
	default:
		ret = -EINVAL;
		break;
	}

	return ret;
}

/* NEED TO CHECK */
int is_hw_config(struct is_hw_ip *hw_ip, struct pablo_crta_buf_info *buf_info)
{
	int ret = 0;
	u32 fcount, instance, cr_size = 0;
	struct pablo_crta_frame_info *pcfi;
	struct pablo_cr_set *cr_set = NULL;
	void *cfg = NULL;

	instance = atomic_read(&hw_ip->instance);
	fcount = buf_info->fcount;

	/* set results of crta */
	pcfi = (struct pablo_crta_frame_info *)buf_info->kva;
	if (CHK_HW_IPP(hw_ip->id)) {
		cr_set = pcfi->ipp_cr;
		cr_size = pcfi->ipp_cr_size;
		cfg = (void *)&pcfi->ipp_cfg;
	}

	if (cfg) {
		ret = CALL_HWIP_OPS(hw_ip, set_config, 0, instance, fcount, cfg);
		if (ret)
			mserr_hw("set_config error (%d)", instance, hw_ip, ret);
	}

	if (cr_size) {
		ret = CALL_HWIP_OPS(
			hw_ip, set_regs, 0, instance, fcount, (struct cr_set *)cr_set, cr_size);
		if (ret)
			mserr_hw("set_regs error (%d)", instance, hw_ip, ret);
	}

	return ret;
}

/* NEED TO CHECK */
void is_hw_update_pcfi(struct is_hardware *hardware, struct is_group *group,
			struct is_frame *frame, struct pablo_crta_buf_info *pcfi_buf)
{
	struct is_hw_ip *hw_ip;
	struct pablo_crta_frame_info *pcfi = (struct pablo_crta_frame_info *)pcfi_buf->kva;
	int hw_maxnum = 0;
	int hw_list[GROUP_HW_MAX], hw_index;
	u32 instance;

	if (!pcfi) {
		merr_adt("pcfi kva is null", frame->instance);
		return;
	}

	instance = group->instance;
	/* handle internal shot prfi */
	if (frame->type == SHOT_TYPE_INTERNAL) {
		memcpy(&pcfi->prfi, &__prfi[instance], sizeof(struct pablo_rta_frame_info));
		return;
	}

	while (group && (group->device_type == IS_DEVICE_ISCHAIN)) {
		hw_maxnum = is_get_hw_list(group->id, hw_list);

		for (hw_index = hw_maxnum - 1; hw_index >= 0; hw_index--) {
			hw_ip = CALL_HW_CHAIN_INFO_OPS(hardware, get_hw_ip, hw_list[hw_index]);
			if (!hw_ip) {
				merr_hw("invalid id (%d)", instance, hw_list[hw_index]);
				return;
			}

			CALL_HWIP_OPS(
				hw_ip, query, instance, PABLO_QUERY_GET_PCFI, frame, &pcfi->prfi);
		}
		group = group->child;
	}

	memcpy(&__prfi[instance], &pcfi->prfi, sizeof(struct pablo_rta_frame_info));

	mdbg_adt(2, "[SENSOR] (%dx%d) -> binning (%dx%d) -> crop (%d,%d,%dx%d)", frame->instance,
		pcfi->prfi.sensor_calibration_size.width, pcfi->prfi.sensor_calibration_size.height,
		pcfi->prfi.sensor_binning.x, pcfi->prfi.sensor_binning.y,
		pcfi->prfi.sensor_crop.offset.x, pcfi->prfi.sensor_crop.offset.y,
		pcfi->prfi.sensor_crop.size.width, pcfi->prfi.sensor_crop.size.height);

	mdbg_adt(2, "[IPP] (%dx%d) -> bcrop0 (%d,%d,%dx%d) -> bds (%dx%d)", frame->instance,
		pcfi->prfi.ipp_input_size.width, pcfi->prfi.ipp_input_size.height,
		pcfi->prfi.ipp_bcrop0.offset.x, pcfi->prfi.ipp_bcrop0.offset.y,
		pcfi->prfi.ipp_bcrop0.size.width, pcfi->prfi.ipp_bcrop0.size.height,
		pcfi->prfi.ipp_bds_output_size.width, pcfi->prfi.ipp_bds_output_size.height);
}

void is_hw_update_sensor_time_cfg(struct is_group *group, struct is_frame *frame)
{
}

void is_hw_check_iteration_state(struct is_frame *frame,
	struct is_dvfs_ctrl *dvfs_ctrl, struct is_group *group)
{
}

void is_hw_check_psm_state(struct is_frame *frame,
	struct is_dvfs_ctrl *dvfs_ctrl, struct is_group *group)
{
}

size_t is_hw_get_param_dump(char *buf, size_t buf_size, struct is_param_region *param, u32 instance,
			    u32 group_id)
{
	int i;
	struct is_hw_ip *hw_ip;
	char *p = buf;
	size_t rem = buf_size;

	hw_ip = is_get_hw_ip(group_id, &is_get_is_core()->hardware);
	p = pablo_json_object_open(p, NULL, &rem);

	switch (group_id) {
	case GROUP_ID_SS0:
	case GROUP_ID_SS1:
	case GROUP_ID_SS2:
	case GROUP_ID_SS3:
		p = dump_param_hw_ip(p, group_id_name[group_id] + strlen("G:"), 0, &rem);
		p = dump_param_sensor_config(p, "param_sensor_config", &param->sensor.config, &rem);
		break;
	case GROUP_ID_MCS0:
		if (hw_ip)
			p = dump_param_hw_ip(p, hw_ip->name, hw_ip->id, &rem);
		p = dump_param_control(p, "control", &param->mcs.control, &rem);
		p = dump_param_mcs_input(p, "input", &param->mcs.input, &rem);
		for (i = 0; i < MCSC_OUTPUT_MAX; i++) {
			char title[32];

			snprintf(title, sizeof(title), "output[%d]", i);
			p = dump_param_mcs_output(p, title, &param->mcs.output[i], &rem);
		}
		p = dump_param_stripe_input(p, "stripe_input", &param->mcs.stripe_input, &rem);
		break;
	case GROUP_ID_3AA0:
	case GROUP_ID_3AA1:
	case GROUP_ID_ISP0:
		if (hw_ip)
			CALL_HWIP_OPS(hw_ip, dump_params, instance, p, &rem);
		break;
	default:
		err("%s(%d) is invalid", group_id_name[group_id], group_id);
		break;
	}

	p = pablo_json_object_close(p, &rem);
	return WRITTEN(buf_size, rem);
}

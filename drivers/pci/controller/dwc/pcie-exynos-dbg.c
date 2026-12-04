/* SPDX-License-Identifier: GPL-2.0 */
/*
 * PCIe host controller driver for Samsung EXYNOS SoCs
 *
 * Copyright (C) 2019 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/module.h>
#include <linux/pci.h>
#include <linux/of.h>
#include <linux/of_gpio.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/delay.h>
#include <linux/kernel.h>
#include <linux/resource.h>
#include <linux/signal.h>
#include <linux/types.h>
#include <linux/kthread.h>
#include <linux/random.h>
#include <linux/gpio.h>
#include <linux/pm_runtime.h>
#include <linux/exynos-pci-noti.h>
#include <linux/exynos-pci-ctrl.h>
#include <soc/samsung/exynos/exynos-soc.h>
#include "pcie-designware.h"
#include "pcie-exynos-rc.h"

#include "pcie-exynos-phycal_common.h"

int exynos_pcie_rc_set_outbound_atu(int ch_num, u32 target_addr, u32 offset, u32 size);
void exynos_pcie_rc_register_dump(int ch_num);
void exynos_pcie_set_perst_gpio(int ch_num, bool on);
void remove_pcie_sys_file(struct device *dev);
int exynos_pcie_dbg_link_test(struct device *dev, struct exynos_pcie *exynos_pcie, int enable);

int exynos_pcie_dbg_memlog_dump_print(struct exynos_pcie *exynos_pcie,
		int level, const char *fmt, ...)
{
	int ret;
	va_list args;

	if (!exynos_pcie->dump_obj) {
		pcie_err("%s: exynos_pcie log object is null! \n", __func__);
		return -EINVAL;
	}

	va_start(args, fmt);
	ret = memlog_write_vsprintf(exynos_pcie->dump_obj, level, fmt, args);
	va_end(args);

	return ret;
}

int exynos_pcie_dbg_memlog_print(struct exynos_pcie *exynos_pcie,
		int level, const char *fmt, ...)
{
	int ret;
	va_list args;

	if (!exynos_pcie->log_obj) {
		pcie_err("%s: exynos_pcie log object is null! \n", __func__);
		return -EINVAL;
	}

	va_start(args, fmt);
	ret = memlog_write_vsprintf(exynos_pcie->log_obj, level, fmt, args);
	va_end(args);

	return ret;
}

void exynos_pcie_dbg_memlog_init(struct exynos_pcie *exynos_pcie)
{
	struct dw_pcie *pci = exynos_pcie->pci;
	int ret;
	char new_pcie_channel_name[16];
	char new_pcie_channel_dump[16];

	sprintf(new_pcie_channel_name, "PCIe%d", exynos_pcie->ch_num);
	ret = memlog_register(new_pcie_channel_name, pci->dev, &exynos_pcie->log_desc);
	if (ret) {
		pcie_err("%s: Failed to register pcie memlog\n", __func__);
		return;
	}

	exynos_pcie->log_obj = memlog_alloc_printf(exynos_pcie->log_desc, SZ_128K,
				NULL, "Log", 0);
	if (!exynos_pcie->log_obj)
		pcie_err("%s: Failed to allocate memory for driver\n", __func__);

	sprintf(new_pcie_channel_dump, "PCIe%d_dump", exynos_pcie->ch_num);
	ret = memlog_register(new_pcie_channel_dump, pci->dev, &exynos_pcie->dump_desc);
	if (ret) {
		pcie_err("%s: Failed to register pcie dump memlog\n", __func__);
		return;
	}

	exynos_pcie->dump_obj = memlog_alloc_printf(exynos_pcie->log_desc, SZ_128K,
				NULL, "Reg", 0);
	if (!exynos_pcie->log_obj)
		pcie_err("%s: Failed to allocate memory for driver\n", __func__);

	return;
}

void exynos_pcie_dbg_print_oatu_register(struct exynos_pcie *exynos_pcie)
{
	struct dw_pcie *pci = exynos_pcie->pci;
	struct dw_pcie_rp *pp = &pci->pp;
	u32 val;

	exynos_pcie_rc_rd_own_conf(pp, PCIE_ATU_CR1_OUTBOUND2, 4, &val);
	pcie_info("%s:  PCIE_ATU_CR1_OUTBOUND2(0x400) = 0x%x\n", __func__, val);
	exynos_pcie_rc_rd_own_conf(pp, PCIE_ATU_LOWER_BASE_OUTBOUND2, 4, &val);
	pcie_info("%s:  PCIE_ATU_LOWER_BASE_OUTBOUND2(0x408) = 0x%x\n", __func__, val);
	exynos_pcie_rc_rd_own_conf(pp, PCIE_ATU_UPPER_BASE_OUTBOUND2, 4, &val);
	pcie_info("%s:  PCIE_ATU_UPPER_BASE_OUTBOUND2(0x40C) = 0x%x\n", __func__, val);
	exynos_pcie_rc_rd_own_conf(pp, PCIE_ATU_LIMIT_OUTBOUND2, 4, &val);
	pcie_info("%s:  PCIE_ATU_LIMIT_OUTBOUND2(0x410) = 0x%x\n", __func__, val);
	exynos_pcie_rc_rd_own_conf(pp, PCIE_ATU_LOWER_TARGET_OUTBOUND2, 4, &val);
	pcie_info("%s:  PCIE_ATU_LOWER_TARGET_OUTBOUND2(0x414) = 0x%x\n", __func__, val);
	exynos_pcie_rc_rd_own_conf(pp, PCIE_ATU_UPPER_TARGET_OUTBOUND2, 4, &val);
	pcie_info("%s:  PCIE_ATU_UPPER_TARGET_OUTBOUND2(0x418) = 0x%x\n", __func__, val);
	exynos_pcie_rc_rd_own_conf(pp, PCIE_ATU_CR2_OUTBOUND2, 4, &val);
	pcie_info("%s:  PCIE_ATU_CR2_OUTBOUND2(0x404) = 0x%x\n", __func__, val);
}

void exynos_pcie_dbg_print_rc_fom(struct exynos_pcie *exynos_pcie)
{
	u32 ln0_fom, ln1_fom;

	ln0_fom = exynos_phy_read(exynos_pcie, 0x1414);
	ln1_fom = exynos_phy_read(exynos_pcie, 0x2414);
	exynos_pcie->latest_fom = ln0_fom | (ln1_fom << 16);

	pcie_info("PCIe RC FOM ln0_fom: 0x%x, ln1_fom: 0x%x (latest_fom: 0x%x)\n",
			ln0_fom, ln1_fom, exynos_pcie->latest_fom);
}

void exynos_pcie_dbg_print_msi_register(struct exynos_pcie *exynos_pcie)
{
	struct dw_pcie *pci = exynos_pcie->pci;
	struct dw_pcie_rp *pp = &pci->pp;
	u32 val;
	int i;

	val = exynos_elbi_read(exynos_pcie, PCIE_IRQ2_EN);
	pcie_info("%s PCIE_IRQ2_EN(0x%x): 0x%x\n", __func__, PCIE_IRQ2_EN, val);

	exynos_pcie_rc_rd_own_conf(pp, PCIE_MSI_ADDR_LO, 4, &val);
	pcie_info("%s PCIE_MSI_ADDR_LO(0x%x): 0x%x\n", __func__, PCIE_MSI_ADDR_LO, val);
	exynos_pcie_rc_rd_own_conf(pp, PCIE_MSI_ADDR_HI, 4, &val);
	pcie_info("%s PCIE_MSI_ADDR_HI(0x%x): 0x%x\n", __func__, PCIE_MSI_ADDR_HI, val);

	for (i = 0; i < MAX_MSI_CTRLS; i++) {
		exynos_pcie_rc_rd_own_conf(pp, PCIE_MSI_INTR0_ENABLE + (i * MSI_REG_CTRL_BLOCK_SIZE), 4, &val);
		pcie_info("%s PCIE_MSI_INTR%d_ENABLE(0x%x):0x%x\n", __func__, i,
				PCIE_MSI_INTR0_ENABLE + (i * MSI_REG_CTRL_BLOCK_SIZE), val);

		exynos_pcie_rc_rd_own_conf(pp, PCIE_MSI_INTR0_MASK + (i * MSI_REG_CTRL_BLOCK_SIZE), 4, &val);
		pcie_info("%s PCIE_MSI_INTR%d_MASK(0x%x):0x%x\n", __func__, i,
				PCIE_MSI_INTR0_MASK + (i * MSI_REG_CTRL_BLOCK_SIZE), val);

		exynos_pcie_rc_rd_own_conf(pp, PCIE_MSI_INTR0_STATUS + (i * MSI_REG_CTRL_BLOCK_SIZE), 4, &val);
		pcie_info("%s PCIE_MSI_INTR%d_STATUS(0x%x): 0x%x\n", __func__, i,
				PCIE_MSI_INTR0_STATUS + (i * MSI_REG_CTRL_BLOCK_SIZE), val);
	}
}

void exynos_pcie_dbg_dump_link_down_status(struct exynos_pcie *exynos_pcie)
{
	pcie_info("LTSSM: 0x%08x\n",
			exynos_elbi_read(exynos_pcie, PCIE_ELBI_RDLH_LINKUP));
}

void exynos_pcie_dbg_print_link_history(struct exynos_pcie *exynos_pcie)
{
	u32 *history_buffer;
	char *str;
	int i, ret;
	int size = 512;

	history_buffer = kcalloc(512, sizeof(u32), GFP_KERNEL);
	if (!history_buffer) {
		pcie_err("%s history buffer kcalloc error!!\n", __func__);
		return;
	}

	if (exynos_pcie->hsi_dbg_ver == HISTORY_EN) {
		for (i = 31; i >= 0; i--)
			history_buffer[i] = exynos_soc_read(exynos_pcie,
					PCIE_CTRL_DEBUG_REG(i));
		for (i = 31; i >= 0; i--)
			pcie_info("(%#x) LTSSM: %#04x, L1sub: %#x, [15:14]: %#x, [13:4]: %#x, LOCK: %#x\n",
					history_buffer[i],
					CTRL_DEBUG_LTSSM_STATE(history_buffer[i]),
					CTRL_DEBUG_L1SUB_STATE(history_buffer[i]),
					(history_buffer[i] >> 14 & 0x3),
					(history_buffer[i] >> 4 & 0x3FF),
					CTRL_DEBUG_PHY_DYN_STATE(history_buffer[i]));
	} else if (exynos_pcie->hsi_dbg_ver == HISTORY_V2_EN) {
		str = kcalloc(512, sizeof(u32), GFP_KERNEL);
		if (!str) {
			pcie_err("%s print string kcalloc error!!\n", __func__);
			return;
		}

		for (i = 511; i >= 0; i--)
			history_buffer[i] = exynos_soc_read(exynos_pcie,
					HSI_DEBUG_V2_DEBUG_REG(i));

		for (i = 508; i >= 0; i = i - 4) {
			/*
			 * History buffer [31:0]
			 * mac_rx_status[1:0],
			 * mac_phy_status[1:0],
			 * mac_data_rate[2:0],
			 * phy_dtb[3:0],
			 * cxpl_debug info
			 */
			ret = snprintf(str, size, "DBG_V2 reg_%03d: %#10x,", i, history_buffer[i]);

			/*
			 * History buffer [63:32]
			 * phy_trace_essential[7:0],
			 * phy_trace_fixed[23:0],
			 * phy_trace_dynamic[7:0]
			 * mac_rx_status[5:2]
			 */
			if (history_buffer[i + 1] > 0xffff)
				ret += snprintf(str + ret, size - ret, " reg_%03d: %#06x_%04x,",
						i + 1, history_buffer[i + 1] >> 16,
						history_buffer[i + 1] & 0xFFFF);
			else
				ret += snprintf(str + ret, size - ret, " reg_%03d: %#11x,",
						i + 1, history_buffer[i + 1]);

			/*
			 * History buffer [95:64]
			 * LTSSM, L1SUB, FREQ_FAIL,
			 * phy_trace_essential[7:0],
			 * phy_trace_fixed[23:0],
			 * phy_trace_dynamic[7:0]
			 */
			if (history_buffer[i + 2] > 0xffff)
				ret += snprintf(str + ret, size - ret, " reg_%03d: %#06x_%04x,",
						i + 2, history_buffer[i + 2] >> 16,
						history_buffer[i + 2] & 0xFFFF);
			else
				ret += snprintf(str + ret, size - ret, " reg_%03d: %#11x,",
						i + 2, history_buffer[i + 2]);

			/* History buffer [127:96] - unit_count */
			if (history_buffer[i + 3] > 0xffff)
				ret += snprintf(str + ret, size - ret, " reg_%03d: %#06x_%04x,",
						i + 3, history_buffer[i + 3] >> 16,
						history_buffer[i + 3] & 0xFFFF);
			else
				ret += snprintf(str + ret, size - ret, " reg_%03d: %#11x,",
						i + 3, history_buffer[i + 3]);

			/* LTSSM, L1sub extract */
			ret += snprintf(str + ret, size - ret, " LTSSM: %#04x, L1sub: %#x\n",
					CTRL_DEBUG_V2_LTSSM_STATE(history_buffer[i + 2]),
					CTRL_DEBUG_V2_L1SUB_STATE(history_buffer[i + 2]));

			if (ret >= size)
				pcie_err("Debug buffer print overflowed.\n");

			pcie_info("%s", str);
		}
		kfree(str);
	}

	kfree(history_buffer);

	return;
}

void exynos_pcie_dbg_register_dump(struct exynos_pcie *exynos_pcie)
{
	struct dw_pcie *pci = exynos_pcie->pci;
	struct dw_pcie_rp *pp = &pci->pp;
	struct exynos_pcie_dbg_range *elbi = &exynos_pcie->dbg_range_elbi;
	struct exynos_pcie_dbg_range *phy = &exynos_pcie->dbg_range_phy;
	struct exynos_pcie_dbg_range *pcs = &exynos_pcie->dbg_range_pcs;
	struct exynos_pcie_dbg_range *udbg = &exynos_pcie->dbg_range_udbg;
	struct exynos_pcie_dbg_range *dbi = &exynos_pcie->dbg_range_dbi;
	u32 i, val_0, val_4, val_8, val_c;

	pcie_dump("%s: +++\n", __func__);

	pcie_dump("[Print SUB_CTRL region]\n");
	pcie_dump("offset:             0x0               0x4               0x8               0xC\n");
	for (i = elbi->start; i < elbi->end; i += 0x10) {
		pcie_dump("ELBI 0x%04x:    0x%08x    0x%08x    0x%08x    0x%08x\n",
				i,
				exynos_elbi_read(exynos_pcie, i + 0x0),
				exynos_elbi_read(exynos_pcie, i + 0x4),
				exynos_elbi_read(exynos_pcie, i + 0x8),
				exynos_elbi_read(exynos_pcie, i + 0xC));
	}
	pcie_err("\n");

	pcie_dump("[Print PHY region]\n");
	pcie_dump("offset:             0x0               0x4               0x8               0xC\n");
	for (i = phy->start; i < phy->end; i += 0x10) {
		pcie_dump("PHY 0x%04x:    0x%08x    0x%08x    0x%08x    0x%08x\n",
				i,
				exynos_phy_read(exynos_pcie, i + 0x0),
				exynos_phy_read(exynos_pcie, i + 0x4),
				exynos_phy_read(exynos_pcie, i + 0x8),
				exynos_phy_read(exynos_pcie, i + 0xC));
	}
	pcie_err("PHY+0x55C8: 0x%08x, PHY+0x65C8: 0x%08x, PHY+0xA80: 0x%08x, PHY+0x260: 0x%08x\n",
			exynos_phy_read(exynos_pcie, 0x55C8),
			exynos_phy_read(exynos_pcie, 0x65C8),
			exynos_phy_read(exynos_pcie, 0xA80),
			exynos_phy_read(exynos_pcie, 0x260));
	pcie_err("PHY+0x15C0: 0x%08x, PHY+0x25C0: 0x%08x, PHY+140C: 0x%08x, PHY+240C: 0x%08x\n",
			exynos_phy_read(exynos_pcie, 0x15C0),
			exynos_phy_read(exynos_pcie, 0x25C0),
			exynos_phy_read(exynos_pcie, 0x140C),
			exynos_phy_read(exynos_pcie, 0x240C));

	pcie_dump("[Print PHY_PCS region]\n");
	pcie_dump("offset:             0x0               0x4               0x8               0xC\n");
	for (i = pcs->start; i < pcs->end; i += 0x10) {
		pcie_dump("PCS 0x%04x:    0x%08x    0x%08x    0x%08x    0x%08x\n",
				i,
				exynos_phy_pcs_read(exynos_pcie, i + 0x0),
				exynos_phy_pcs_read(exynos_pcie, i + 0x4),
				exynos_phy_pcs_read(exynos_pcie, i + 0x8),
				exynos_phy_pcs_read(exynos_pcie, i + 0xC));
	}
	pcie_dump("\n");

	pcie_dump("[Print PHY_UDBG region]\n");
	pcie_dump("offset:             0x0               0x4               0x8               0xC\n");
	for (i = udbg->start; i < udbg->end; i += 0x10) {
		pcie_dump("PHYUDBG 0x%04x:    0x%08x    0x%08x    0x%08x    0x%08x\n",
				i,
				exynos_phyudbg_read(exynos_pcie, i + 0x0),
				exynos_phyudbg_read(exynos_pcie, i + 0x4),
				exynos_phyudbg_read(exynos_pcie, i + 0x8),
				exynos_phyudbg_read(exynos_pcie, i + 0xC));
	}
	pcie_err("UDBG+0xC734: 0x%08x\n",
			exynos_phyudbg_read(exynos_pcie, 0xC734));
	pcie_dump("\n");

	pcie_dump("[Print DBI region]\n");
	pcie_dump("offset:             0x0               0x4               0x8               0xC\n");
	for (i = dbi->start; i < dbi->end; i += 0x10) {
		exynos_pcie_rc_rd_own_conf(pp, i + 0x0, 4, &val_0);
		exynos_pcie_rc_rd_own_conf(pp, i + 0x4, 4, &val_4);
		exynos_pcie_rc_rd_own_conf(pp, i + 0x8, 4, &val_8);
		exynos_pcie_rc_rd_own_conf(pp, i + 0xC, 4, &val_c);
		pcie_dump("DBI 0x%04x:    0x%08x    0x%08x    0x%08x    0x%08x\n",
				i, val_0, val_4, val_8, val_c);
	}
	pcie_dump("\n");

	if (exynos_pcie->ep_cfg->event_counter) {
		pcie_err("below print event counter\n");

		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, &val_0);
		val_0 &= ~GENMASK(27, 16);
		val_0 |= (EVENT_COUNTER_ENABLE_ALL << EVENT_COUNTER_ENABLE_SHIFT);
		val_0 |= (0x106 << 16);
		exynos_pcie_rc_wr_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, val_0);
		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, &val_0);
		pcie_err("DBI+0x1AC(CONTROL_REG,0x106,Receiver Error): 0x%08x\n",
				val_0);
		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_DATA_REG,
				4, &val_0);
		pcie_err("DBI+0x1B0(DATA_REG): 0x%08x\n",
				val_0);

		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, &val_0);
		val_0 &= ~GENMASK(27, 16);
		val_0 |= (EVENT_COUNTER_ENABLE_ALL << EVENT_COUNTER_ENABLE_SHIFT);
		val_0 |= (0x109 << 16);
		exynos_pcie_rc_wr_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, val_0);
		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, &val_0);
		pcie_err("DBI+0x1AC(CONTROL_REG,0x109,Framing Error): 0x%08x\n",
				val_0);
		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_DATA_REG,
				4, &val_0);
		pcie_err("DBI+0x1B0(DATA_REG): 0x%08x\n",
				val_0);

		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, &val_0);
		val_0 &= ~GENMASK(27, 16);
		val_0 |= (EVENT_COUNTER_ENABLE_ALL << EVENT_COUNTER_ENABLE_SHIFT);
		val_0 |= (0x10A << 16);
		exynos_pcie_rc_wr_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, val_0);
		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, &val_0);
		pcie_err("DBI+0x1AC(CONTROL_REG,0x10A,Deskew Error): 0x%08x\n",
				val_0);
		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_DATA_REG,
				4, &val_0);
		pcie_err("DBI+0x1B0(DATA_REG): 0x%08x\n",
				val_0);

		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, &val_0);
		val_0 &= ~GENMASK(27, 16);
		val_0 |= (EVENT_COUNTER_ENABLE_ALL << EVENT_COUNTER_ENABLE_SHIFT);
		val_0 |= (0x10C << 16); // group#1, Framing Error in L0 state
		exynos_pcie_rc_wr_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, val_0);
		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, &val_0);
		pcie_err("DBI+0x1AC(CONTROL_REG,0x10C,Framinig error in L0): 0x%08x\n",
				val_0);
		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_DATA_REG,
				4, &val_0);
		pcie_err("DBI+0x1B0(DATA_REG): 0x%08x\n",
				val_0);

		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, &val_0);
		val_0 |= (EVENT_COUNTER_ENABLE_ALL << EVENT_COUNTER_ENABLE_SHIFT);
		val_0 &= ~GENMASK(27, 16);
		val_0 |= (0x2 << 16);
		val_0 &= ~GENMASK(11, 8);
		val_0 |= (0x0 << 8);
		exynos_pcie_rc_wr_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, val_0);
		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, &val_0);
		pcie_err("DBI+0x1AC(CONTROL_REG,0x2,Lane0 Decode Error): 0x%08x\n",
				val_0);
		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_DATA_REG,
				4, &val_0);
		pcie_err("DBI+0x1B0(DATA_REG): 0x%08x\n",
				val_0);

		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, &val_0);
		val_0 |= (EVENT_COUNTER_ENABLE_ALL << EVENT_COUNTER_ENABLE_SHIFT);
		val_0 &= ~GENMASK(27, 16);
		val_0 |= (0x2 << 16);
		val_0 &= ~GENMASK(11, 8);
		val_0 |= (0x1 << 8);
		exynos_pcie_rc_wr_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, val_0);
		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_CONTROL_REG,
				4, &val_0);
		pcie_err("DBI+0x1AC(CONTROL_REG,0x2,Lane1 Decode Error): 0x%08x\n",
				val_0);
		exynos_pcie_rc_rd_own_conf(pp, RAS_DES_CAP_EVENT_COUNTER_DATA_REG,
				4, &val_0);
		pcie_err("DBI+0x1B0(DATA_REG): 0x%08x\n",
				val_0);
	}

	if(exynos_pcie->phy->dbg_ops != NULL)
		exynos_pcie->phy->dbg_ops(exynos_pcie, REG_DUMP);

	pcie_dump("%s: ---\n", __func__);
}

static int chk_pcie_dislink(struct exynos_pcie *exynos_pcie)
{
	int test_result = 0;
	u32 linkup_offset = PCIE_ELBI_RDLH_LINKUP;
	u32 val;

	exynos_pcie_rc_poweroff(exynos_pcie->ch_num);

	pm_runtime_get_sync(exynos_pcie->pci->dev);

	val = exynos_elbi_read(exynos_pcie,
				linkup_offset) & 0x1f;
	if (val == 0x15 || val == 0x0) {
		pcie_info("PCIe link Down test Success.\n");
	} else {
		pcie_info("PCIe Link Down test Fail...\n");
		test_result = -1;
	}

	pm_runtime_put_sync(exynos_pcie->pci->dev);

	return test_result;
}

static int chk_link_recovery(struct exynos_pcie *exynos_pcie)
{
	int test_result = 0;
	u32 linkup_offset = PCIE_ELBI_RDLH_LINKUP;
	u32 val;

	exynos_elbi_write(exynos_pcie, 0x1, PCIE_APP_REQ_EXIT_L1);
	val = exynos_elbi_read(exynos_pcie, PCIE_APP_REQ_EXIT_L1_MODE);
	val &= ~APP_REQ_EXIT_L1_MODE;
	exynos_elbi_write(exynos_pcie, val, PCIE_APP_REQ_EXIT_L1_MODE);
	pcie_info("%s: Before set perst, gpio val = %d\n",
		__func__, gpio_get_value(exynos_pcie->perst_gpio));
	gpio_set_value(exynos_pcie->perst_gpio, 0);
	msleep(5000);
	pcie_info("%s: After set perst, gpio val = %d\n",
		__func__, gpio_get_value(exynos_pcie->perst_gpio));
	val = exynos_elbi_read(exynos_pcie, PCIE_APP_REQ_EXIT_L1_MODE);
	val |= APP_REQ_EXIT_L1_MODE;
	exynos_elbi_write(exynos_pcie, val, PCIE_APP_REQ_EXIT_L1_MODE);
	exynos_elbi_write(exynos_pcie, 0x0, PCIE_APP_REQ_EXIT_L1);
	msleep(5000);

	val = exynos_elbi_read(exynos_pcie,
				linkup_offset) & 0x1f;
	if (val >= 0x0d && val <= 0x14) {
		pcie_info("PCIe link Recovery test Success.\n");
	} else {
		/* If recovery callback is defined, pcie poweron
		 * function will not be called.
		 */
		exynos_pcie_rc_poweroff(exynos_pcie->ch_num);
		exynos_pcie_rc_poweron(exynos_pcie->ch_num);
		if (test_result != 0) {
			pcie_info("PCIe Link Recovery test Fail...\n");
			return test_result;
		}
		val = exynos_elbi_read(exynos_pcie,
				linkup_offset) & 0x1f;
		if (val >= 0x0d && val <= 0x14) {
			pcie_info("PCIe link Recovery test Success.\n");
		} else {
			pcie_info("PCIe Link Recovery test Fail...\n");
			test_result = -1;
		}
	}

	return test_result;
}

static int chk_epmem_access(struct exynos_pcie *exynos_pcie)
{
	u32 val;
	int test_result = 0;
	struct dw_pcie *pci = exynos_pcie->pci;
	struct dw_pcie_rp *pp = &pci->pp;

	struct pci_bus *ep_pci_bus;
	void __iomem *reg_addr;
	struct resource_entry *tmp = NULL, *entry = NULL;

	/* Get last memory resource entry */
	resource_list_for_each_entry(tmp, &pp->bridge->windows)
		if (resource_type(tmp->res) == IORESOURCE_MEM)
			entry = tmp;

	if (entry == NULL) {
		pcie_err("Can't find mem resource!\n");
		return -1;
	}

	ep_pci_bus = pci_find_bus(exynos_pcie->pci_dev->bus->domain_nr, 1);
	if (ep_pci_bus == NULL) {
		pcie_err("Can't find PCIe ep_pci_bus structure\n");
		return -1;
	}

	exynos_pcie_rc_rd_other_conf(pp, ep_pci_bus, 0, PCI_BASE_ADDRESS_0,
				4, &val);
	if (val & 0x4) {
		pcie_info("EP supports 64-bit Bar\n");
		exynos_pcie_rc_wr_other_conf(pp, ep_pci_bus, 0, PCI_BASE_ADDRESS_0,
				4, lower_32_bits(entry->res->start));
		exynos_pcie_rc_rd_other_conf(pp, ep_pci_bus, 0, PCI_BASE_ADDRESS_0,
				4, &val);
		pcie_info("Set BAR0 : 0x%x\n", val);
		exynos_pcie_rc_wr_other_conf(pp, ep_pci_bus, 0, PCI_BASE_ADDRESS_1,
				4, upper_32_bits(entry->res->start));
		exynos_pcie_rc_rd_other_conf(pp, ep_pci_bus, 0, PCI_BASE_ADDRESS_1,
				4, &val);
		pcie_info("Set BAR1 : 0x%x\n", val);
	} else {
		exynos_pcie_rc_wr_other_conf(pp, ep_pci_bus, 0, PCI_BASE_ADDRESS_0,
				4, lower_32_bits(entry->res->start));
		exynos_pcie_rc_rd_other_conf(pp, ep_pci_bus, 0, PCI_BASE_ADDRESS_0,
				4, &val);
		pcie_info("Set BAR0 : 0x%x\n", val);
	}

	reg_addr = ioremap(entry->res->start, SZ_4K);

	val = readl(reg_addr);
	iounmap(reg_addr);
	if (val != 0xffffffff) {
		pcie_info("PCIe EP Outbound mem access Success.\n");
	} else {
		pcie_info("PCIe EP Outbound mem access Fail...\n");
		test_result = -1;
	}

	return test_result;
}

static int chk_epconf_access(struct exynos_pcie *exynos_pcie)
{
	u32 val;
	int test_result = 0;
	struct dw_pcie *pci = exynos_pcie->pci;
	struct dw_pcie_rp *pp = &pci->pp;
	struct pci_bus *ep_pci_bus;

	ep_pci_bus = pci_find_bus(exynos_pcie->pci_dev->bus->domain_nr, 1);
	if (ep_pci_bus == NULL) {
		pcie_err("Can't find PCIe ep_pci_bus structure\n");
		return -1;
	}

	exynos_pcie_rc_rd_other_conf(pp, ep_pci_bus, 0, 0x0, 4, &val);
	pcie_info("PCIe EP Vendor ID/Device ID = 0x%x\n", val);

	exynos_pcie_rc_wr_other_conf(pp, ep_pci_bus,
					0, PCI_COMMAND, 4, 0x146);
	exynos_pcie_rc_rd_other_conf(pp, ep_pci_bus,
					0, PCI_COMMAND, 4, &val);
	if ((val & 0xfff) == 0x146) {
		pcie_info("PCIe EP conf access Success.\n");
	} else {
		pcie_info("PCIe EP conf access Fail...\n");
		test_result = -1;
	}

	return test_result;
}

static int chk_dbi_access(struct exynos_pcie *exynos_pcie)
{
	u32 val;
	int test_result = 0;
	struct dw_pcie *pci = exynos_pcie->pci;
	struct dw_pcie_rp *pp = &pci->pp;

	exynos_pcie_rc_wr_own_conf(pp, PCI_COMMAND, 4, 0x140);
	exynos_pcie_rc_rd_own_conf(pp, PCI_COMMAND, 4, &val);
	if ((val & 0xfff) == 0x140) {
		pcie_info("PCIe DBI access Success.\n");
	} else {
		pcie_info("PCIe DBI access Fail...\n");
		test_result = -1;
	}

	return test_result;
}

static int chk_pcie_link(struct exynos_pcie *exynos_pcie)
{
	int test_result = 0;
	u32 linkup_offset = PCIE_ELBI_RDLH_LINKUP;
	u32 val;

	pm_runtime_get_sync(exynos_pcie->pci->dev);
	val = exynos_elbi_read(exynos_pcie,
					linkup_offset) & 0x1f;
	if (val >= 0x0d && val <= 0x14) {
		pcie_info("CHECK PCIe LINK(%x)\n", val);
	} else {
		test_result = -1;
	}
	pm_runtime_put_sync(exynos_pcie->pci->dev);

	return test_result;
}

int exynos_pcie_dbg_unit_test(struct exynos_pcie *exynos_pcie)
{
	struct dw_pcie *pci;
	struct device *dev;
	int ret = 0;

	if (!exynos_pcie)
		return -1;

	pci = exynos_pcie->pci;
	dev = pci->dev;

	/* Test PCIe Link */
	pcie_info("1. Test PCIe LINK...\n");
	if (exynos_pcie_dbg_link_test(dev, exynos_pcie, 1)) {
		pcie_info("PCIe UNIT test FAIL[1/6]!!!\n");
		ret = -1;
		goto done;
	}

	pcie_info("2. Test DBI access...\n");
	/* Test PCIe DBI access */
	if (chk_dbi_access(exynos_pcie)) {
		pcie_info("PCIe UNIT test FAIL[2/5]!!!\n");
		ret = -2;
		goto done;
	}

	pcie_info("3. Test EP configuration access...\n");
	/* Test EP configuration access */
	if (chk_epconf_access(exynos_pcie)) {
		pcie_info("PCIe UNIT test FAIL[3/5]!!!\n");
		ret = -3;
		goto done;
	}

	pcie_info("4. Test EP Outbound memory region...\n");
	/* Test EP Outbound memory region */
	if (chk_epmem_access(exynos_pcie)) {
		pcie_info("PCIe UNIT test FAIL[4/5]!!!\n");
		ret = -4;
		goto done;
	}

	pcie_info("5. Test PCIe Dislink...\n");
	/* PCIe DisLink Test */
	if (chk_pcie_dislink(exynos_pcie)) {
		pcie_info("PCIe UNIT test FAIL[5/5]!!!\n");
		ret = -5;
		goto done;
	}

done:
	return ret;
}

int exynos_pcie_dbg_link_test(struct device *dev,
			struct exynos_pcie *exynos_pcie, int enable)
{
	int ret;

	pcie_info("TEST PCIe %sLink Test\n", enable ? "" : "Dis");

	if (enable) {
		if (!chk_pcie_link(exynos_pcie)) {
			ret = 0;
			goto done;
		}

		if (exynos_pcie->ep_power_gpio < 0) {
			pcie_warn("can't find wlan pin info. Need to check EP device power pin\n");
		} else {
			/* POWER PIN CONTROL */
			pcie_err("## make gpio direction to output\n");
			gpio_direction_output(exynos_pcie->ep_power_gpio, 0);

			pcie_err("## make gpio set high\n");
			gpio_set_value(exynos_pcie->ep_power_gpio, 1);
			mdelay(10);

			pcie_err("## EP_POWER_GPIO = %d\n",
					gpio_get_value(exynos_pcie->ep_power_gpio));

			mdelay(60);

			/* RESET PIN CONTROL */
			pcie_err("## make wlan reset gpio direction to output\n");
			gpio_direction_output(exynos_pcie->ep_reset_gpio, 0);

			pcie_err("## make wlan reset gpio set high\n");
			gpio_set_value(exynos_pcie->ep_reset_gpio, 1);
			mdelay(10);

			pcie_err("## EP_RESET_GPIO = %d\n",
					gpio_get_value(exynos_pcie->ep_reset_gpio));
		}

		mdelay(100);

		ret = exynos_pcie_rc_poweron(exynos_pcie->ch_num);

		if (!ret) {
			if (!chk_pcie_link(exynos_pcie))
				ret = 0;
			else
				ret = -1;
		}
	} else {
		exynos_pcie_rc_poweroff(exynos_pcie->ch_num);

		if (exynos_pcie->ep_power_gpio < 0) {
			pcie_warn("can't find wlan pin info. Need to check EP device power pin\n");
		} else {
			gpio_set_value(exynos_pcie->ep_power_gpio, 0);
		}
		ret = 0;
	}

done:
	return ret;

}

static ssize_t exynos_pcie_fom_show(struct device *dev,
		struct device_attribute *attr,
		char *buf)
{
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);
	int ret = 0;

	ret = scnprintf(buf, PAGE_SIZE, "%d,%d\n",
			exynos_pcie->latest_fom & 0xffff,
			(exynos_pcie->latest_fom >> 16) & 0xffff);

	return ret;
}

static ssize_t exynos_pcie_fom_store(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	int op_num;
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);

	if (sscanf(buf, "%10d", &op_num) == 0)
		return -EINVAL;

	switch (op_num) {
	case TEST_FOM:
		if (exynos_pcie->state != STATE_LINK_UP) {
			pcie_info("l1ss_ctrl_id_state = 0x0(LINK down)\n");
			break;
		}

		if (!exynos_pcie->ep_cfg->enable_eq) {
			pcie_info("Current disable eq\n");
			break;
		}

		exynos_pcie_dbg_print_rc_fom(exynos_pcie);

		pcie_info("PCIe RC FOM pcs+0x640: 0x%x, pcs+0x644: 0x%x\n",
				exynos_phy_pcs_read(exynos_pcie, 0x640),
				exynos_phy_pcs_read(exynos_pcie, 0x644));

		break;
	}

	return count;
}


static DEVICE_ATTR(fom, S_IWUSR | S_IWGRP | S_IRUSR | S_IRGRP | S_IROTH,
			exynos_pcie_fom_show, exynos_pcie_fom_store);

int create_pcie_fom_file(struct device *dev)
{
	int ret;

	ret = device_create_file(dev, &dev_attr_fom);
	if (ret) {
		dev_err(dev, "%s: couldn't create device file for fom(%d)\n",
				__func__, ret);
		return ret;
	}

	return 0;
}

void remove_pcie_fom_file(struct device *dev)
{
	if (dev == NULL) {
		pr_err("Can't remove pcie rc fom file.\n");
		return;
	}
	device_remove_file(dev, &dev_attr_fom);
}

static ssize_t exynos_pcie_eom1_show(struct device *dev,
		struct device_attribute *attr,
		char *buf)
{
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);
	struct pcie_eom_result **eom_result = exynos_pcie->eom_result;
	struct device_node *np = dev->of_node;
	int len = 0;
	u32 test_cnt = 0;
	static int current_cnt = 0;
	unsigned int lane_width = 1;
	int i = 0, ret;

	if (eom_result  == NULL) {
		len += snprintf(buf + len, PAGE_SIZE,
				"eom_result structure is NULL !!!\n");
		goto exit;
	}

	ret = of_property_read_u32(np, "num-lanes", &lane_width);
	if (ret)
		lane_width = 0;

	while (current_cnt != (PCIE_EOM_PH_SEL_MAX / 2) * (PCIE_EOM_DEF_VREF_MAX / 2)) {
		len += snprintf(buf + len, PAGE_SIZE,
				"%u %u %lu\n",
				eom_result[i][current_cnt].phase,
				eom_result[i][current_cnt].vref,
				eom_result[i][current_cnt].err_cnt);
		current_cnt++;
		test_cnt++;
		if (test_cnt == 100)
			break;
	}

	if (current_cnt == (PCIE_EOM_PH_SEL_MAX / 2) * (PCIE_EOM_DEF_VREF_MAX / 2))
		current_cnt = 0;

exit:
	return len;
}

static ssize_t exynos_pcie_eom1_store(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	int op_num;
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);

	if (sscanf(buf, "%10d", &op_num) == 0)
		return -EINVAL;
	switch (op_num) {
	case 0:
		if (exynos_pcie->phy->phy_ops.phy_eom != NULL)
			exynos_pcie->phy->phy_ops.phy_eom(dev,
					exynos_pcie->phy_base);
		break;
	}

	return count;
}

static ssize_t exynos_pcie_eom2_store(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	/* prevent to print kerenl warning message
	   eom1_store function do all operation to get eom data */

	return count;
}

static ssize_t exynos_pcie_eom2_show(struct device *dev,
		struct device_attribute *attr,
		char *buf)
{
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);
	struct pcie_eom_result **eom_result = exynos_pcie->eom_result;
	struct device_node *np = dev->of_node;
	int len = 0;
	u32 test_cnt = 0;
	static int current_cnt = 0;
	unsigned int lane_width = 1;
	int i = 1, ret;

	if (eom_result  == NULL) {
		len += snprintf(buf + len, PAGE_SIZE,
				"eom_result structure is NULL !!!\n");
		goto exit;
	}

	ret = of_property_read_u32(np, "num-lanes", &lane_width);
	if (ret) {
		lane_width = 0;
		len += snprintf(buf + len, PAGE_SIZE,
				"can't get num of lanes !!\n");
		goto exit;
	}

	if (lane_width == 1) {
		len += snprintf(buf + len, PAGE_SIZE,
				"EOM2NULL\n");
		goto exit;
	}

	while (current_cnt != (PCIE_EOM_PH_SEL_MAX / 2) * (PCIE_EOM_DEF_VREF_MAX / 2)) {
		len += snprintf(buf + len, PAGE_SIZE,
				"%u %u %lu\n",
				eom_result[i][current_cnt].phase,
				eom_result[i][current_cnt].vref,
				eom_result[i][current_cnt].err_cnt);
		current_cnt++;
		test_cnt++;
		if (test_cnt == 100)
			break;
	}

	if (current_cnt == (PCIE_EOM_PH_SEL_MAX / 2) * (PCIE_EOM_DEF_VREF_MAX / 2))
		current_cnt = 0;

exit:
	return len;
}

static DEVICE_ATTR(eom1, S_IWUSR | S_IWGRP | S_IRUSR | S_IRGRP,
			exynos_pcie_eom1_show, exynos_pcie_eom1_store);

static DEVICE_ATTR(eom2, S_IWUSR | S_IWGRP | S_IRUSR | S_IRGRP,
			exynos_pcie_eom2_show, exynos_pcie_eom2_store);

int create_pcie_eom_file(struct device *dev)
{
	struct device_node *np = dev->of_node;
	int ret;
	int num_lane;

	ret = of_property_read_u32(np, "num-lanes", &num_lane);
	if (ret)
		num_lane = 0;

	ret = device_create_file(dev, &dev_attr_eom1);
	if (ret) {
		dev_err(dev, "%s: couldn't create device file for eom(%d)\n",
				__func__, ret);
		return ret;
	}

	if (num_lane > 0) {
		ret = device_create_file(dev, &dev_attr_eom2);
		if (ret) {
			dev_err(dev, "%s: couldn't create device file for eom(%d)\n",
					__func__, ret);
			return ret;
		}

	}

	return 0;
}

void remove_pcie_eom_file(struct device *dev)
{
	if (dev == NULL) {
		pr_err("Can't remove EOM files.\n");
		return;
	}
	device_remove_file(dev, &dev_attr_eom1);
}

int exynos_pcie_rc_lane_check(int ch_num);
int exynos_pcie_rc_speed_check(int ch_num);

static ssize_t exynos_pcie_rc_show(struct device *dev,
		struct device_attribute *attr,
		char *buf)
{
	int ret = 0;
	int i;

	ret += snprintf(buf + ret, PAGE_SIZE - ret, ">>>> PCIe Test <<<<\n");

	for (i = TEST_START; i <= TEST_END; i++)
		ret += snprintf(buf + ret, PAGE_SIZE - ret, "%d: %s\n",
				i, EXYNOS_PCIE_TEST_CASE_NAME(i));

	return ret;
}

int exynos_pcie_rc_lane_change(int ch_num, int req_lane);
int exynos_pcie_rc_speed_change(int ch_num, int req_speed);
int exynos_pcie_rc_poweron_speed(int ch_num, int spd);

static ssize_t exynos_pcie_rc_store(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	int op_num, param1, param2, param3;
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);
	int ret = 0, val = 0;
	dma_addr_t phys_addr;
	void *virt_addr, *alloc;
	void __iomem *reg_virt_addr;

	if (sscanf(buf, "%10d %10d %x %x", &op_num, &param1, &param2, &param3) == 0)
		return -EINVAL;

	switch (op_num) {
	case TEST_ALL:
		pcie_info("## PCIe UNIT test START ##\n");
		ret = exynos_pcie_dbg_unit_test(exynos_pcie);
		if (ret) {
			pcie_err("PCIe UNIT test failed (%d)\n", ret);
			break;
		}
		pcie_err("## PCIe UNIT test SUCCESS!!##\n");
		break;
	case TEST_LINK:
		pcie_info("## PCIe establish link test ##\n");
		ret = exynos_pcie_dbg_link_test(dev, exynos_pcie, 1);
		if (ret) {
			pcie_err("PCIe establish link test failed (%d)\n", ret);
			break;
		}
		pcie_err("PCIe establish link test success\n");
		break;
	case TEST_DIS_LINK:
		pcie_info("## PCIe dis-link test ##\n");
		ret = exynos_pcie_dbg_link_test(dev, exynos_pcie, 0);
		if (ret) {
			pcie_err("PCIe dis-link test failed (%d)\n", ret);
			break;
		}
		pcie_err("PCIe dis-link test success\n");
		break;
	case TEST_CHK_LTSSM:
		pm_runtime_get_sync(dev);
		pcie_info("## LTSSM ##\n");
		ret = exynos_elbi_read(exynos_pcie,
					PCIE_ELBI_RDLH_LINKUP) & 0x3f;
		pcie_info("PCIE_ELBI_RDLH_LINKUP :0x%x, PM_STATE:0x%x\n", ret,
				exynos_phy_pcs_read(exynos_pcie, 0x188) & 0x7);
		pm_runtime_put_sync(dev);
		break;
	case TEST_DBG_OPS:
		if (exynos_pcie->phy->dbg_ops != NULL) {
			pm_runtime_get_sync(dev);
			exynos_pcie->phy->dbg_ops(exynos_pcie, SYSFS);
			pm_runtime_put_sync(dev);
		}
		break;
	case TEST_LOAD_BIN:
		pcie_info("Load DBG bin ...\n");
		exynos_pcie_rc_phy_load(exynos_pcie, DBG_BIN);
		break;
	case TEST_L1SS_DIS:
		pcie_info("L1.2 Disable....\n");
		exynos_pcie_l1ss_ctrl(0, PCIE_L1SS_CTRL_TEST, exynos_pcie->ch_num);
		break;

	case TEST_L1SS_EN:
		pcie_info("L1.2 Enable....\n");
		exynos_pcie_l1ss_ctrl(1, PCIE_L1SS_CTRL_TEST, exynos_pcie->ch_num);
		break;

	case TEST_L1SS_CTRL_STAT:
		pcie_info("l1ss_ctrl_id_state = 0x%08x\n",
				exynos_pcie->l1ss_ctrl_id_state);
		pcie_info("LTSSM: 0x%08x, PM_STATE = 0x%08x\n",
				exynos_elbi_read(exynos_pcie, PCIE_ELBI_RDLH_LINKUP),
				exynos_phy_pcs_read(exynos_pcie, 0x188));
		break;

	case TEST_FORCE_PERST:
		pcie_info("%s: force perst setting\n", __func__);
		exynos_pcie_set_perst_gpio(exynos_pcie->ch_num, 0);
		break;

	case TEST_FORCE_ALLPHYDWN:
		pcie_info("%s: force all pwndn", __func__);
		exynos_pcie->phy->phy_ops.phy_all_pwrdn(exynos_pcie, exynos_pcie->ch_num);
		break;

	case TEST_ALL_DUMP:
		exynos_pcie_rc_register_dump(exynos_pcie->ch_num);
		break;

	case TEST_SPEED_CHNG:
		pcie_info("Change speed to %d.\n", param1);
		exynos_pcie_rc_speed_change(exynos_pcie->ch_num, param1);
		break;

	case TEST_LANE_CHNG:
		pcie_info("Change Lane to %d.\n", param1);
		exynos_pcie_rc_lane_change(exynos_pcie->ch_num, param1);
		break;

	case TEST_LINKUP_W_SPD:
		pcie_err("## make gpio direction to output\n");
		gpio_direction_output(exynos_pcie->ep_power_gpio, 0);
		pcie_err("## make gpio set high\n");
		gpio_set_value(exynos_pcie->ep_power_gpio, 1);

		pcie_err("## make wlan reset gpio direction to output\n");
		gpio_direction_output(exynos_pcie->ep_reset_gpio, 0);
		pcie_err("## make wlan reset gpio set high\n");
		gpio_set_value(exynos_pcie->ep_reset_gpio, 1);

		mdelay(100);

		pcie_info("Link up with speed %d.\n", param1);
		exynos_pcie_rc_poweron_speed(exynos_pcie->ch_num, param1);
		break;

	case TEST_HISTORY_BUF:
		pm_runtime_get_sync(dev);
		exynos_pcie_dbg_print_link_history(exynos_pcie);
		pm_runtime_put_sync(dev);
		break;

	case TEST_RECOVERY:
		if (chk_link_recovery(exynos_pcie)) {
			pcie_info("PCIe Recovery Test FAIL !!\n");
		} else {
			pcie_info("PCIe Recovery Test Success !!\n");
		}
		break;

	case TEST_SPEED_LANE_CHECK:
		pcie_info("## Checking PCIe Speed & Lane  ##\n");
		pm_runtime_get_sync(dev);
		val = exynos_elbi_read(exynos_pcie,
				PCIE_ELBI_RDLH_LINKUP) & 0x1f;
		if (val < 0x0d || val > 0x14) {
			pcie_err("is NOT link-up state(0x%x)\n", ret);
		} else {
			ret = exynos_pcie_rc_lane_check(exynos_pcie->ch_num);
			if (ret < 0) {
				pcie_err("PCIe lane check failed(%d)\n", ret);
			} else {
				pcie_info("Current PCIe Lane is %d\n", ret);
			}

			ret = exynos_pcie_rc_speed_check(exynos_pcie->ch_num);
			if (ret < 0) {
				pcie_err("PCIe Speed check failed(%d)\n", ret);
			} else {
				pcie_info("Current PCIe Speed is GEN %d\n", ret);
			}
		}
		pm_runtime_put_sync(dev);
		break;

	case TEST_TEM: /* For the code coverage check */
		pcie_info("Start TEM test.\n");

		pcie_info("1. Start Unit Test\n");
		exynos_pcie_l1ss_ctrl(1, PCIE_L1SS_CTRL_TEST, exynos_pcie->ch_num);
		exynos_pcie_l1ss_ctrl(0, PCIE_L1SS_CTRL_TEST, exynos_pcie->ch_num);
		exynos_pcie_dbg_unit_test(exynos_pcie);

		pm_runtime_get_sync(dev);
		pcie_info("2. PCIe Power on\n");
		exynos_pcie_dbg_link_test(dev, exynos_pcie, 1);

		pcie_info("3. SysMMU mapping\n");
		if (exynos_pcie->use_sysmmu) {
			virt_addr = dma_alloc_coherent(&exynos_pcie->ep_pci_dev->dev,
					SZ_4K, &phys_addr, GFP_KERNEL);
			alloc = kmalloc(SZ_4K, GFP_KERNEL);
			dma_map_single(&exynos_pcie->ep_pci_dev->dev,
					alloc,
					SZ_4K,
					DMA_FROM_DEVICE);
			dma_unmap_single(&exynos_pcie->ep_pci_dev->dev, phys_addr,
					SZ_4K, DMA_FROM_DEVICE);
			dma_free_coherent(&exynos_pcie->ep_pci_dev->dev, SZ_4K, virt_addr,
					phys_addr);
		}

		pcie_info("4. Check EP related function\n");
		exynos_pcie_rc_check_function_validity(exynos_pcie);
		exynos_pcie_dbg_print_oatu_register(exynos_pcie);

		pm_runtime_put_sync(dev);

		remove_pcie_sys_file(NULL);
		remove_pcie_eom_file(NULL);

		if (exynos_pcie->use_sysmmu)
			kfree(alloc);
		break;
	case TEST_LTSSM_DIS:
		{
			struct pci_bus *ep_bus;
			struct pci_dev *ep_dev;
			struct dw_pcie *pci = exynos_pcie->pci;
			struct dw_pcie_rp *pp = &pci->pp;

			if (exynos_pcie->state != STATE_LINK_UP) {
				pcie_info("l1ss_ctrl_id_state = 0x0(LINK down)\n");
				break;
			}

			ep_bus = exynos_pcie->ep_pci_bus;
			ep_dev = exynos_pcie_get_pci_dev(exynos_pcie);

			pcie_info("Link down test start!\n");
			pcie_info("set LTSSM disable\n");
			/* LTSSM disable */
			val = exynos_elbi_read(exynos_pcie, PCIE_APP_LTSSM_ENABLE);
			val &= ~(0x1 << 0);
			exynos_elbi_write(exynos_pcie, val, PCIE_APP_LTSSM_ENABLE);

			exynos_pcie_rc_rd_other_conf(pp, ep_bus, 0, 0x0, 4, &val);
		}
		break;
	case TEST_REG_SET:
		pm_runtime_get_sync(dev);

		reg_virt_addr = ioremap(param2, 0x4);
		writel(param3, reg_virt_addr);
		iounmap(reg_virt_addr);

		pm_runtime_put_sync(dev);
		break;
	case TEST_REG_GET:
		pm_runtime_get_sync(dev);

		reg_virt_addr = ioremap(param2, 0x4);
		val = readl(reg_virt_addr);
		pcie_info("TEST_REG_GET: 0x%x = 0x%x\n", param2, val);
		iounmap(reg_virt_addr);

		pm_runtime_put_sync(dev);
		break;
	case TEST_FOM:
		if (exynos_pcie->state != STATE_LINK_UP) {
			pcie_info("l1ss_ctrl_id_state = 0x0(LINK down)\n");
			break;
		}

		if (!exynos_pcie->ep_cfg->enable_eq) {
			pcie_info("Current disable eq\n");
			break;
		}

		exynos_pcie_dbg_print_rc_fom(exynos_pcie);

		pcie_info("PCIe RC FOM pcs+0x640: 0x%x, pcs+0x644: 0x%x\n",
				exynos_phy_pcs_read(exynos_pcie, 0x640),
				exynos_phy_pcs_read(exynos_pcie, 0x644));

		break;
	case TEST_SET_LINK_UP_SPEED:
		exynos_pcie->test_target_speed = param1;

		break;
	}

	return count;
}

static DEVICE_ATTR(pcie_rc_test, S_IWUSR | S_IWGRP | S_IRUSR | S_IRGRP,
			exynos_pcie_rc_show, exynos_pcie_rc_store);

static ssize_t exynos_pcie_rc_ltssm_show(struct device *dev,
				struct device_attribute *attr, char *buf)
{
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);
	struct exynos_pcie_ltssm_test *data = exynos_pcie->ltssm_test_data;
	int test_time = exynos_pcie->ltssm_test_time_sec;
	int total_cnt = 0;
	int ret = 0;

	total_cnt += data->l0_tick_cnt + data->l1_tick_cnt + data->l11_tick_cnt;
	total_cnt += data->l12_tick_cnt + data->l2_tick_cnt + data->rcvr_tick_cnt;

	ret += scnprintf(buf + ret, PAGE_SIZE - ret, ">>>> PCIe LTSSM Test for %d sec<<<<\n",
							test_time);
	ret += scnprintf(buf + ret, PAGE_SIZE - ret, "L0\t: %dmsec(%d%%)\n",
				data->l0_tick_cnt, (data->l0_tick_cnt * 100) / total_cnt);
	ret += scnprintf(buf + ret, PAGE_SIZE - ret, "L1\t: %dmsec(%d%%)\n",
				data->l1_tick_cnt, (data->l1_tick_cnt * 100) / total_cnt);
	ret += scnprintf(buf + ret, PAGE_SIZE - ret, "L11\t: %dmsec(%d%%)\n",
				data->l11_tick_cnt, (data->l11_tick_cnt * 100) / total_cnt);
	ret += scnprintf(buf + ret, PAGE_SIZE - ret, "L12\t: %dmsec(%d%%)\n",
				data->l12_tick_cnt, (data->l12_tick_cnt * 100) / total_cnt);
	ret += scnprintf(buf + ret, PAGE_SIZE - ret, "RCVR\t: %dmsec(%d%%)\n",
				data->rcvr_tick_cnt, (data->rcvr_tick_cnt*100) / total_cnt);
	ret += scnprintf(buf + ret, PAGE_SIZE - ret, "L2\t: %dmsec(%d%%)\n",
				data->l2_tick_cnt, (data->l2_tick_cnt * 100) / total_cnt);
	ret += scnprintf(buf + ret, PAGE_SIZE - ret, "Total count: %d\n", total_cnt);

	return ret;
}

void exynos_pcie_rc_ltssm_test_work(struct work_struct *work)
{
	struct exynos_pcie *exynos_pcie =
			container_of(work, struct exynos_pcie, ltssm_test_work);
	struct exynos_pcie_ltssm_test *data = exynos_pcie->ltssm_test_data;
	u32 ltssm, l1sub;
	unsigned long timeout;

	pcie_info("Start LTSSM Check!!\n");
	timeout = jiffies + msecs_to_jiffies(exynos_pcie->ltssm_test_time_sec * 1000);

	pm_runtime_get_sync(exynos_pcie->pci->dev);
	while (time_before(jiffies, timeout)) {
		if (exynos_pcie->state != STATE_LINK_UP) {
			data->l2_tick_cnt++;
			udelay(3);
			goto check_delay;
		}

		ltssm = exynos_elbi_read(exynos_pcie,
				PCIE_ELBI_RDLH_LINKUP) & 0x1f;
		l1sub = exynos_phy_pcs_read(exynos_pcie, 0x188) & 0x7;

		switch (ltssm) {
		case 0x11:
			data->l0_tick_cnt++;
			break;
		case 0x14:
			if (l1sub == 0x2)
				data->l1_tick_cnt++;
			else if (l1sub == 0x5)
				data->l11_tick_cnt++;
			else if (l1sub == 0x6)
				data->l12_tick_cnt++;
			break;
		default:
			data->rcvr_tick_cnt++;
		}
check_delay:
		usleep_range(500, 500); /* 50usec margin for 500usec tick */
	}
	pm_runtime_put_sync(exynos_pcie->pci->dev);

	pcie_info("End LTSSM check!!\n");

	return;
}

static ssize_t exynos_pcie_rc_ltssm_store(struct device *dev,
				struct device_attribute *attr,
				const char *buf, size_t count)
{
	int time_sec;
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);

	if (sscanf(buf, "%10d", &time_sec) == 0)
		return -EINVAL;

	exynos_pcie->ltssm_test_time_sec = time_sec;
	if (!exynos_pcie->ltssm_test_data) {
		exynos_pcie->ltssm_test_data = devm_kzalloc(dev,
				sizeof(struct exynos_pcie_ltssm_test), GFP_KERNEL);
		if (!exynos_pcie->ltssm_test_data)
			return -ENOMEM;
	} else {
		exynos_pcie->ltssm_test_data->l0_tick_cnt = 0;
		exynos_pcie->ltssm_test_data->l1_tick_cnt = 0;
		exynos_pcie->ltssm_test_data->l11_tick_cnt = 0;
		exynos_pcie->ltssm_test_data->l12_tick_cnt = 0;
		exynos_pcie->ltssm_test_data->l2_tick_cnt = 0;
		exynos_pcie->ltssm_test_data->rcvr_tick_cnt = 0;
	}

	queue_work(exynos_pcie->ltssm_test_wq, &exynos_pcie->ltssm_test_work);

	return count;
}

static DEVICE_ATTR(ltssm_test, S_IWUSR | S_IWGRP | S_IRUSR | S_IRGRP,
		exynos_pcie_rc_ltssm_show, exynos_pcie_rc_ltssm_store);

/*
 * AER Error control
 */

void exynos_pcie_rootport_aer_stats_incr(struct exynos_pcie *exynos_pcie,
		struct exynos_pcie_aer_err_src *e_src)
{
	struct exynos_pcie_aer_mgr *aer_mgr = exynos_pcie->aer_mgr;
	struct aer_stats *aer_stats = aer_mgr->aer_stats;

	if (!aer_stats)
		return;

	if (e_src->status & PCI_ERR_ROOT_COR_RCV)
		aer_stats->rootport_total_cor_errs++;

	if (e_src->status & PCI_ERR_ROOT_UNCOR_RCV) {
		if (e_src->status & PCI_ERR_ROOT_FATAL_RCV)
			aer_stats->rootport_total_fatal_errs++;
		else
			aer_stats->rootport_total_nonfatal_errs++;
	}

	return;
}

static bool exynos_pcie_aer_is_error_source(struct pci_dev *pdev,
				struct exynos_pcie_aer_err_info *e_info)
{
	struct exynos_pcie *exynos_pcie = e_info->exynos_pcie;
	u32 aer_cap = pci_find_ext_capability(pdev, PCI_EXT_CAP_ID_ERR);
	u32 status, mask;
	u16 reg16;

	if (!aer_cap) {
		pcie_aer(&pdev->dev, "[%s] Can't get aer cap!!\n", __func__);
		return false;
	}

	/*
	 * When bus id is equal to 0, it might be a bad id
	 * reported by root port.
	 */
	if ((PCI_BUS_NUM(e_info->id) != 0) &&
			!(pdev->bus->bus_flags & PCI_BUS_FLAGS_NO_AERSID)) {
		/* Device ID match? */
		if (e_info->id == ((pdev->bus->number << 8) | pdev->devfn))
			return true;

		/* Continue id comparing if there is no multiple error */
		if (!e_info->multi_error_valid)
			return false;
	}

	/*
	 * When either
	 *      1) bus id is equal to 0. Some ports might lose the bus
	 *              id of error source id;
	 *      2) bus flag PCI_BUS_FLAGS_NO_AERSID is set
	 *      3) There are multiple errors and prior ID comparing fails;
	 * We check AER status registers to find possible reporter.
	 */
	if (atomic_read(&pdev->enable_cnt) == 0)
		return false;

	/* Check if AER is enabled */
	pcie_capability_read_word(pdev, PCI_EXP_DEVCTL, &reg16);
	if (!(reg16 & PCI_EXP_AER_FLAGS))
		return false;

	/* Check if error is recorded */
	if (e_info->severity == AER_CORRECTABLE) {
		pci_read_config_dword(pdev, aer_cap + PCI_ERR_COR_STATUS, &status);
		pci_read_config_dword(pdev, aer_cap + PCI_ERR_COR_MASK, &mask);
	} else {
		pci_read_config_dword(pdev, aer_cap + PCI_ERR_UNCOR_STATUS, &status);
		pci_read_config_dword(pdev, aer_cap + PCI_ERR_UNCOR_MASK, &mask);
	}
	if (status & ~mask)
		return true;

	return false;
}

static int exynos_pcie_aer_add_error_device(struct exynos_pcie_aer_err_info *e_info,
		struct pci_dev *pdev)
{
	if (e_info->error_dev_num < AER_MAX_MULTI_ERR_DEVICES) {
		e_info->dev[e_info->error_dev_num] = pci_dev_get(pdev);
		e_info->error_dev_num++;
		return 0;
	}
	return -ENOSPC;
}

static int exynos_pcie_aer_find_device_iter(struct pci_dev *pdev, void *data)
{
	struct exynos_pcie_aer_err_info *e_info =
			(struct exynos_pcie_aer_err_info *)data;
	struct exynos_pcie *exynos_pcie = e_info->exynos_pcie;

	if (exynos_pcie_aer_is_error_source(pdev, e_info)) {
		/* List this device */
		if (exynos_pcie_aer_add_error_device(e_info, pdev)) {
			/* We cannot handle more... Stop iteration */
			pcie_aer(&pdev->dev, "[%s] We cannot handle more... Stop iteration\n", __func__);
			return 1;
		}

		/* If there is only a single error, stop iteration */
		if (!e_info->multi_error_valid) {
			pcie_aer(&pdev->dev, "[%s] is only a single error, stop iteration\n", __func__);
			return 1;
		}
	}
	return 0;
}

static bool exynos_pcie_aer_find_source_device(struct exynos_pcie *exynos_pcie,
				struct exynos_pcie_aer_err_info *e_info)
{
	struct pci_dev *pdev = exynos_pcie->pci_dev;
	int result;

	/* Must reset in this function */
	e_info->error_dev_num = 0;

	/* check Root Port first */
	result = exynos_pcie_aer_find_device_iter(pdev, e_info);
	if (result) {
		pcie_aer(&pdev->dev, "Root port is an agent that sends error message\n");
		return true;
	}

	pci_walk_bus(pdev->subordinate, exynos_pcie_aer_find_device_iter, e_info);

	if (!e_info->error_dev_num) {
		pcie_aer(&pdev->dev, "can't find device of ID%04x\n", e_info->id);
		return false;
	}
	return true;
}

static void exynos_pcie_aer_print_port_info(struct exynos_pcie *exynos_pcie,
					struct exynos_pcie_aer_err_info *info)
{
	struct pci_dev *pdev = exynos_pcie->pci_dev;

	pcie_aer(&pdev->dev, "[AER] %s %s error message received from [%04x:%02x:%02x.%d]\n",
			info->multi_error_valid ? "Multiple " : "",
			aer_error_severity_string[info->severity],
			pci_domain_nr(pdev->bus), info->id >> 8, PCI_SLOT(info->id & 0xff),
			PCI_FUNC(info->id & 0xff));
	return;
}

static void exynos_pcie_dev_aer_stats_incr(struct pci_dev *pdev,
					struct exynos_pcie_aer_err_info *info)
{
	struct aer_stats *aer_stats = pdev->aer_stats;
	unsigned long status = info->status & ~info->mask;
	int i, max = -1;
	u64 *counter = NULL;

	if (!aer_stats) {
		dev_err(&pdev->dev, "aer_stats is NULL\n");
		return;
	}

	switch (info->severity) {
		case AER_CORRECTABLE:
			aer_stats->dev_total_cor_errs++;
			counter = &aer_stats->dev_cor_errs[0];
			max = AER_MAX_TYPEOF_COR_ERRS;
			break;
		case AER_NONFATAL:
			aer_stats->dev_total_nonfatal_errs++;
			counter = &aer_stats->dev_nonfatal_errs[0];
			max = AER_MAX_TYPEOF_UNCOR_ERRS;
			break;
		case AER_FATAL:
			aer_stats->dev_total_fatal_errs++;
			counter = &aer_stats->dev_fatal_errs[0];
			max = AER_MAX_TYPEOF_UNCOR_ERRS;
			break;
	}

	for_each_set_bit(i, &status, max)
		counter[i]++;
}

static void exynos_pcie_aer_print_error_stats(struct pci_dev *pdev,
					struct exynos_pcie_aer_err_info *info)
{
	struct exynos_pcie *exynos_pcie = info->exynos_pcie;
	const char * const *strings;
	unsigned long status = info->status & ~info->mask;
	const char *errmsg;
	int i;

	if (info->severity == AER_CORRECTABLE)
		strings = aer_correctable_error_string;
	else
		strings = aer_uncorrectable_error_string;

	for_each_set_bit(i, &status, 32) {
		errmsg = strings[i];
		if (!errmsg)
			errmsg = "Unknown Error Bit";

		pcie_aer(&pdev->dev, "[AER] [%2d] %-22s%s\n", i, errmsg,
				info->first_error == i ? " (First)" : "");
	}
}

static void exynos_pcie_aer_print_tlp_header(struct pci_dev *pdev,
					struct exynos_pcie_aer_err_info *info)
{
	struct exynos_pcie *exynos_pcie = info->exynos_pcie;
	pcie_aer(&pdev->dev, "[AER] TLP Header: %08x %08x %08x %08x\n",
			info->tlp.dw[0], info->tlp.dw[1], info->tlp.dw[2], info->tlp.dw[3]);
}

void exynos_pcie_aer_print_error(struct pci_dev *pdev,
					struct exynos_pcie_aer_err_info *info)
{
	struct exynos_pcie *exynos_pcie = info->exynos_pcie;
	int layer, agent;
	int id = ((pdev->bus->number << 8) | pdev->devfn);

	if (!info->status) {
		pcie_aer(&pdev->dev, "[AER] PCIe Bus Error: severity=%s, type=Inaccessible, (Unregistered Agend ID)\n",
				aer_error_severity_string[info->severity]);
		goto out;
	}

	layer = AER_GET_LAYER_ERROR(info->severity, info->status);
	agent = AER_GET_AGENT(info->severity, info->status);

	pcie_aer(&pdev->dev, "[AER] PCIe Bus Error: severity=%s, type=%s, (%s)\n",
			aer_error_severity_string[info->severity],
			aer_error_layer[layer], aer_agent_string[agent]);

	pcie_aer(&pdev->dev, "[AER] device [%04x:%04x] error status/mask=%08x/%08x\n",
			pdev->vendor, pdev->device, info->status,
			info->mask);

	pcie_aer(&pdev->dev, "[AER] device [%04x:%04x] error l1ss_ctl1=%x lnkstat=%x\n",
			pdev->vendor, pdev->device, info->l1ss_ctl1,
			info->lnksta);

	exynos_pcie_aer_print_error_stats(pdev, info);

	exynos_pcie_dev_aer_stats_incr(pdev, info);

	if (info->tlp_header_valid)
		exynos_pcie_aer_print_tlp_header(pdev, info);

out:
	if (info->id && info->error_dev_num > 1 && info->id == id)
		pcie_aer(&pdev->dev, "Error of this Agent is reported first\n");
}

static int exynos_pcie_aer_get_device_error_info(struct pci_dev *pdev,
					struct exynos_pcie_aer_err_info *info)
{
	struct exynos_pcie *exynos_pcie = info->exynos_pcie;
	int type = pci_pcie_type(pdev);
	u32 aer_cap = pci_find_ext_capability(pdev, PCI_EXT_CAP_ID_ERR);
	int temp, i;
	u32 l1ss_cap_id_offset;

	/* Must reset in this function */
	info->status = 0;
	info->tlp_header_valid = 0;

	/* The device might not support AER */
	if (!aer_cap) {
		pcie_aer(&pdev->dev, "[%s] The device might not support AER\n", __func__);
		return 0;
	}

	l1ss_cap_id_offset = pci_find_ext_capability(pdev, PCI_EXT_CAP_ID_L1SS);
	if (!l1ss_cap_id_offset) {
		pcie_aer(&pdev->dev, "Could not read l1ss cap reg offset\n");
		return 0;
	}

	if (info->severity == AER_CORRECTABLE) {
		pci_read_config_dword(pdev, aer_cap + PCI_ERR_COR_STATUS,
				&info->status);
		pci_read_config_dword(pdev, aer_cap + PCI_ERR_COR_MASK,
				&info->mask);

		pci_read_config_dword(pdev, l1ss_cap_id_offset + PCI_L1SS_CTL1,
				&info->l1ss_ctl1);
		pcie_capability_read_word(pdev, PCI_EXP_LNKSTA,
				&info->lnksta);

		if (!(info->status & ~info->mask))
			return 0;
	} else if (type == PCI_EXP_TYPE_ROOT_PORT ||
			type == PCI_EXP_TYPE_RC_EC ||
			type == PCI_EXP_TYPE_DOWNSTREAM ||
			info->severity == AER_NONFATAL) {

		/* Link is still healthy for IO reads */
		pci_read_config_dword(pdev, aer_cap + PCI_ERR_UNCOR_STATUS,
				&info->status);
		pci_read_config_dword(pdev, aer_cap + PCI_ERR_UNCOR_MASK,
				&info->mask);

		pci_read_config_dword(pdev, l1ss_cap_id_offset + PCI_L1SS_CTL1,
				&info->l1ss_ctl1);
		pcie_capability_read_word(pdev, PCI_EXP_LNKSTA,
				&info->lnksta);

		if (!(info->status & ~info->mask))
			return 0;

		/* Get First Error Pointer */
		pci_read_config_dword(pdev, aer_cap + PCI_ERR_CAP, &temp);
		info->first_error = PCI_ERR_CAP_FEP(temp);

		if (info->status & AER_LOG_TLP_MASKS) {
			info->tlp_header_valid = 1;

			for (i = 0; i < 4; i++) {
				pci_read_config_dword(pdev,
						aer_cap + PCI_ERR_HEADER_LOG + (i * 4),
						&info->tlp.dw[i]);
			}
		}
	}

	return 1;
}

static void exynos_pcie_handle_error_source(struct pci_dev *pdev,
				struct exynos_pcie_aer_err_info *info)
{
	struct exynos_pcie *exynos_pcie = info->exynos_pcie;
	struct exynos_pcie_aer_mgr *aer_mgr = exynos_pcie->aer_mgr;
	struct aer_stats *aer_stats = pdev->aer_stats;
	struct aer_stats *rp_aer_stats = aer_mgr->aer_stats;
	u32 aer_cap, status, sev;

	aer_cap = pci_find_ext_capability(pdev, PCI_EXT_CAP_ID_ERR);
	if (!aer_cap) {
		pcie_aer(&pdev->dev, "[%s] Can't get aer cap!!\n", __func__);
		return;
	}

	if (info->severity == AER_CORRECTABLE) {
		pci_write_config_dword(pdev, aer_cap + PCI_ERR_COR_STATUS, info->status);
		pcie_capability_clear_and_set_word(pdev, PCI_EXP_DEVSTA, 0,
						PCI_EXP_DEVSTA_CED |
						PCI_EXP_DEVSTA_NFED |
						PCI_EXP_DEVSTA_FED);

		if (pci_pcie_type(pdev) != PCI_EXP_TYPE_ROOT_PORT) {
			/* error source is EP, call notify func. */
			exynos_pcie_notify_callback(exynos_pcie,
					EXYNOS_PCIE_EVENT_CORR_ERR);
		}

		pcie_aer(&pdev->dev, "%s: dev_cor_total: %llu / rp_cor_total: %llu\n", __func__,
						aer_stats->dev_total_cor_errs,
						rp_aer_stats->rootport_total_cor_errs);
		if (rp_aer_stats->rootport_total_cor_errs > aer_mgr->corr_counter_limit) {
			if (aer_mgr->wtd_on_corr) {
				/* dbg_snapshot_expire_watchdog(); */
				pcie_aer(&pdev->dev, "!! SKIP watchdog reset on Correctable ERROR !!\n");
			} else {
				/* do recovery - same as link down recovery */
				exynos_pcie->sudden_linkdown = 1;
				exynos_pcie->state = STATE_LINK_DOWN_TRY;
				aer_mgr->corr_err_rcvcnt++;
				pcie_aer(&pdev->dev, "correctable error recovery cnt: %d\n",
							aer_mgr->corr_err_rcvcnt);

				if (exynos_pcie->ep_cfg->linkdn_callback_direct)
					exynos_pcie_notify_callback(exynos_pcie,
							EXYNOS_PCIE_EVENT_LINKDOWN);

				queue_work(exynos_pcie->pcie_wq,
						&exynos_pcie->dislink_work.work);
			}
		}

	} else if (info->severity == AER_NONFATAL) {
		/* Clear status bits for ERR_NONFATAL errors only */
		pci_read_config_dword(pdev, aer_cap + PCI_ERR_UNCOR_STATUS, &status);
		pci_read_config_dword(pdev, aer_cap + PCI_ERR_UNCOR_SEVER, &sev);
		status &= ~sev;
		if (status)
			pci_write_config_dword(pdev, aer_cap + PCI_ERR_UNCOR_STATUS, status);

		pcie_capability_clear_and_set_word(pdev, PCI_EXP_DEVSTA, 0,
					PCI_EXP_DEVSTA_CED |
					PCI_EXP_DEVSTA_NFED |
					PCI_EXP_DEVSTA_FED);

		if (pci_pcie_type(pdev) != PCI_EXP_TYPE_ROOT_PORT) {
			/* error source is EP, call notify func. */
			exynos_pcie_notify_callback(exynos_pcie,
					EXYNOS_PCIE_EVENT_NF_ERR);
		}

		pcie_aer(&pdev->dev, "%s: dev_nf_total: %llu / rp_nf_total: %llu\n", __func__,
						aer_stats->dev_total_nonfatal_errs,
						rp_aer_stats->rootport_total_nonfatal_errs);
		if (rp_aer_stats->rootport_total_nonfatal_errs > aer_mgr->nf_counter_limit) {
			if (aer_mgr->wtd_on_nf) {
				/* dbg_snapshot_expire_watchdog(); */
				pcie_aer(&pdev->dev, "!! SKIP watchdog reset on Non-FATAL ERROR !!\n");
			} else {
				/* do recovery - same as link down recovery */
				exynos_pcie->sudden_linkdown = 1;
				exynos_pcie->state = STATE_LINK_DOWN_TRY;
				aer_mgr->nfatal_err_rcvcnt++;
				pcie_aer(&pdev->dev, "non-fatal error recovery cnt: %d\n",
							aer_mgr->nfatal_err_rcvcnt);

				if (exynos_pcie->ep_cfg->linkdn_callback_direct)
					exynos_pcie_notify_callback(exynos_pcie,
							EXYNOS_PCIE_EVENT_LINKDOWN);

				queue_work(exynos_pcie->pcie_wq,
						&exynos_pcie->dislink_work.work);
			}
		}

	} else { /* AER_FATAL */
		if (pci_pcie_type(pdev) != PCI_EXP_TYPE_ROOT_PORT) {
			/* error source is EP, call notify func. */
			exynos_pcie_notify_callback(exynos_pcie,
					EXYNOS_PCIE_EVENT_F_ERR);
		}

		pcie_aer(&pdev->dev, "%s: dev_f_total: %llu / rp_f_total: %llu\n", __func__,
						aer_stats->dev_total_fatal_errs,
						rp_aer_stats->rootport_total_fatal_errs);
		if (aer_mgr->wtd_on_f) {
			/* dbg_snapshot_expire_watchdog(); */
			pcie_aer(&pdev->dev, "!! SKIP watchdog reset on FATAL ERROR !!\n");
		} else {
			/* do recovery - same as link down recovery */
			exynos_pcie->sudden_linkdown = 1;
			exynos_pcie->state = STATE_LINK_DOWN_TRY;

			if (exynos_pcie->ep_cfg->linkdn_callback_direct) {
				aer_mgr->fatal_err_rcvcnt++;
				pcie_aer(&pdev->dev, "fatal error recovery cnt: %d\n",
						aer_mgr->fatal_err_rcvcnt);

				exynos_pcie_notify_callback(exynos_pcie,
						EXYNOS_PCIE_EVENT_LINKDOWN);
			}
			queue_work(exynos_pcie->pcie_wq,
					&exynos_pcie->dislink_work.work);
		}
	}

	return;
}

static inline void exynos_pcie_aer_process_err_devices(struct exynos_pcie_aer_err_info *info)
{
	int i;

	/* Report all before handle them, not to lost records by reset etc. */
	for (i = 0; i < info->error_dev_num && info->dev[i]; i++) {
		if (exynos_pcie_aer_get_device_error_info(info->dev[i], info))
			exynos_pcie_aer_print_error(info->dev[i], info);
	}

	for (i = 0; i < info->error_dev_num && info->dev[i]; i++) {
		if (exynos_pcie_aer_get_device_error_info(info->dev[i], info))
			exynos_pcie_handle_error_source(info->dev[i], info);
	}
}

void exynos_pcie_aer_one_error(struct exynos_pcie *exynos_pcie,
		struct exynos_pcie_aer_err_src *e_src)
{
	struct exynos_pcie_aer_err_info e_info;

	e_info.exynos_pcie = exynos_pcie;

	exynos_pcie_rootport_aer_stats_incr(exynos_pcie, e_src);

	/*
	 * There is a possibility that both correctable error and
	 * uncorrectable error being logged. Report correctable error first.
	 */
	if (e_src->status & PCI_ERR_ROOT_COR_RCV) {
		e_info.id = ERR_COR_ID(e_src->id);
		e_info.severity = AER_CORRECTABLE;

		if (e_src->status & PCI_ERR_ROOT_MULTI_COR_RCV)
			e_info.multi_error_valid = 1;
		else
			e_info.multi_error_valid = 0;
		exynos_pcie_aer_print_port_info(exynos_pcie, &e_info);

		if (exynos_pcie_aer_find_source_device(exynos_pcie, &e_info))
			exynos_pcie_aer_process_err_devices(&e_info);
	}

	if (e_src->status & PCI_ERR_ROOT_UNCOR_RCV) {
		e_info.id = ERR_UNCOR_ID(e_src->id);

		if (e_src->status & PCI_ERR_ROOT_FATAL_RCV)
			e_info.severity = AER_FATAL;
		else
			e_info.severity = AER_NONFATAL;

		if (e_src->status & PCI_ERR_ROOT_MULTI_UNCOR_RCV)
			e_info.multi_error_valid = 1;
		else
			e_info.multi_error_valid = 0;

		exynos_pcie_aer_print_port_info(exynos_pcie, &e_info);

		if (exynos_pcie_aer_find_source_device(exynos_pcie, &e_info))
			exynos_pcie_aer_process_err_devices(&e_info);
	}
}

/* AER sysfs entries */
#define exynos_aer_stats_attr(name, stats_array, strings_array,		\
			total_string, total_field)			\
	static ssize_t							\
	name##_show(struct device *dev, struct device_attribute *attr,	\
			char *buf)					\
{                                                                       \
	unsigned int i;                                                 \
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);         \
	struct exynos_pcie_aer_mgr *aer_mgr = exynos_pcie->aer_mgr;	\
	u64 *stats = aer_mgr->aer_stats->stats_array;			\
	size_t len = 0;                                                 \
									\
	for (i = 0; i < ARRAY_SIZE(aer_mgr->aer_stats->stats_array); i++) \
	{								\
		if (strings_array[i])                                   \
			len += sysfs_emit_at(buf, len, "%s %llu\n",	\
				strings_array[i],			\
				stats[i]);				\
		else if (stats[i])                                      \
			len += sysfs_emit_at(buf, len,			\
				#stats_array "_bit[%d] %llu\n",		\
				i, stats[i]);				\
	}                                                               \
	len += sysfs_emit_at(buf, len, "TOTAL_%s %llu\n", total_string, \
			aer_mgr->aer_stats->total_field);		\
	return len;                                                     \
}                                                                       \
static DEVICE_ATTR_RO(name)

exynos_aer_stats_attr(corr_err, dev_cor_errs,
		aer_correctable_error_string, "ERR_COR",
		dev_total_cor_errs);
exynos_aer_stats_attr(fatal_err, dev_fatal_errs,
		aer_uncorrectable_error_string, "ERR_FATAL",
		dev_total_fatal_errs);
exynos_aer_stats_attr(nonfatal_err, dev_nonfatal_errs,
		aer_uncorrectable_error_string, "ERR_NONFATAL",
		dev_total_nonfatal_errs);

#define exynos_aer_stats_rootport_attr(name, field)                     \
	static ssize_t                                                  \
name##_show(struct device *dev, struct device_attribute *attr,		\
		char *buf)						\
{                                                                       \
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);         \
	struct exynos_pcie_aer_mgr *aer_mgr = exynos_pcie->aer_mgr;	\
									\
	if (!aer_mgr)							\
		return -ENODEV;						\
									\
	return sysfs_emit(buf, "%llu\n", aer_mgr->aer_stats->field);	\
}                                                                       \
static DEVICE_ATTR_RO(name)

exynos_aer_stats_rootport_attr(rootport_total_corr,
		rootport_total_cor_errs);
exynos_aer_stats_rootport_attr(rootport_total_fatal,
		rootport_total_fatal_errs);
exynos_aer_stats_rootport_attr(rootport_total_nonfatal,
		rootport_total_nonfatal_errs);

#define aer_value_attr(name)							\
	static ssize_t							\
	name##_show(struct device *dev, struct device_attribute *attr,	\
			char *buf)					\
{									\
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);		\
	struct exynos_pcie_aer_mgr *aer_mgr = exynos_pcie->aer_mgr;	\
									\
	return scnprintf(buf, PAGE_SIZE, "%d\n", aer_mgr->name);	\
}									\
	static ssize_t							\
	name##_store(struct device *dev, struct device_attribute *attr,	\
			const char *buf, size_t count)			\
{									\
	int num;							\
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);		\
	struct exynos_pcie_aer_mgr *aer_mgr = exynos_pcie->aer_mgr;	\
									\
	if (sscanf(buf, "%10d", &num) == 0)				\
		return -EINVAL;						\
	aer_mgr->name = num;						\
	return count;							\
}									\
static DEVICE_ATTR_RW(name)

aer_value_attr(corr_counter_limit);
aer_value_attr(nf_counter_limit);
aer_value_attr(aer_enable);
aer_value_attr(wtd_on_corr);
aer_value_attr(wtd_on_nf);

#define aer_mask_attr(name, offset, string_array)			\
	static ssize_t							\
	name##_show(struct device *dev, struct device_attribute *attr,	\
			char *buf)					\
{									\
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);		\
	struct dw_pcie *pci = exynos_pcie->pci;				\
	struct dw_pcie_rp *pp = &pci->pp;				\
	u32 aer_cap = exynos_pcie->pci_ext_cap[PCI_EXT_CAP_ID_ERR];	\
	unsigned int i;							\
	size_t len = 0;							\
	u32 status, mask;						\
									\
	pm_runtime_get_sync(dev);					\
	exynos_pcie_rc_rd_own_conf(pp, aer_cap + offset, 4, &status);	\
	pm_runtime_put_sync(dev);					\
									\
	len += sysfs_emit_at(buf, len, "%s(%x): 0x%x\n", #name,		\
						offset, status);	\
	for (i = 0; i < 32; i++) {					\
		if (string_array[i] == NULL)				\
			continue;					\
		mask = (1 << i);					\
		len += sysfs_emit_at(buf, len, "%s[%d]: %d\n",		\
				string_array[i], i,			\
				((status & mask) >> i));		\
	}								\
	return len;							\
}									\
	static ssize_t							\
	name##_store(struct device *dev, struct device_attribute *attr,	\
			const char *buf, size_t count)			\
{									\
	u32 num, val;							\
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);		\
	struct dw_pcie *pci = exynos_pcie->pci;				\
	struct dw_pcie_rp *pp = &pci->pp;				\
	struct exynos_pcie_aer_mgr *aer_mgr = exynos_pcie->aer_mgr;	\
	u32 aer_cap = exynos_pcie->pci_ext_cap[PCI_EXT_CAP_ID_ERR];	\
									\
	if (sscanf(buf, "%x", &num) == 0)				\
		return -EINVAL;						\
									\
	aer_mgr->name = num;						\
	pm_runtime_get_sync(dev);					\
	exynos_pcie_rc_rd_own_conf(pp, PCIE_MISC_CONTROL_1_OFF, 4, &val);\
	val |= PCIE_DBI_RO_WR_EN;					\
	exynos_pcie_rc_wr_own_conf(pp, PCIE_MISC_CONTROL_1_OFF, 4, val);\
									\
	exynos_pcie_rc_wr_own_conf(pp, aer_cap + offset, 4, num);	\
									\
	exynos_pcie_rc_rd_own_conf(pp, PCIE_MISC_CONTROL_1_OFF, 4, &val);\
	val &= ~PCIE_DBI_RO_WR_EN;					\
	exynos_pcie_rc_wr_own_conf(pp, PCIE_MISC_CONTROL_1_OFF, 4, val);\
	pm_runtime_put_sync(dev);					\
	return count;							\
}									\
static DEVICE_ATTR_RW(name)

aer_mask_attr(uncor_mask, PCI_ERR_UNCOR_MASK, aer_uncorrectable_error_string);
aer_mask_attr(uncor_sev, PCI_ERR_UNCOR_SEVER, aer_uncorrectable_error_string);
aer_mask_attr(cor_mask, PCI_ERR_COR_MASK, aer_correctable_error_string);

static ssize_t sys_err_show(struct device *dev, struct device_attribute *attr,
		char *buf)
{
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);
	struct dw_pcie *pci = exynos_pcie->pci;
	struct dw_pcie_rp *pp = &pci->pp;
	u32 pcie_cap_off = exynos_pcie->pci_cap[PCI_CAP_ID_EXP];
	int i, val;
	int len = 0;

	pm_runtime_get_sync(dev);
	exynos_pcie_rc_rd_own_conf(pp, pcie_cap_off + PCI_EXP_RTCTL, 4, &val);
	pm_runtime_put_sync(dev);

	for (i = 0; i < 3; i++) {
		len += sysfs_emit_at(buf, len, "%s: %d\n", aer_syserr_string[i],
				(val & BIT(i) ? 1 : 0));
	}
	return len;
}
static ssize_t sys_err_store(struct device *dev, struct device_attribute *attr,
		const char *buf, size_t count)
{
	struct exynos_pcie *exynos_pcie = dev_get_drvdata(dev);
	struct dw_pcie *pci = exynos_pcie->pci;
	struct dw_pcie_rp *pp = &pci->pp;
	u32 pcie_cap_off = exynos_pcie->pci_cap[PCI_CAP_ID_EXP];
	u32 num[3] = {0,0,0};
	u32 i, val;

	if (sscanf(buf, "%d %d %d", &num[0], &num[1], &num[2]) == 0)
		return -EINVAL;

	pm_runtime_get_sync(dev);

	exynos_pcie_rc_rd_own_conf(pp, PCIE_MISC_CONTROL_1_OFF, 4, &val);
	val |= PCIE_DBI_RO_WR_EN;
	exynos_pcie_rc_wr_own_conf(pp, PCIE_MISC_CONTROL_1_OFF, 4, val);

	for (i = 0; i < 3; i++) {
		if (num[i]) {
			exynos_pcie_rc_rd_own_conf(pp, pcie_cap_off + PCI_EXP_RTCTL, 4, &val);
			val |= BIT(i);
			exynos_pcie_rc_wr_own_conf(pp, pcie_cap_off + PCI_EXP_RTCTL, 4, val);
		} else {
			exynos_pcie_rc_rd_own_conf(pp, pcie_cap_off + PCI_EXP_RTCTL, 4, &val);
			val &= ~BIT(i);
			exynos_pcie_rc_wr_own_conf(pp, pcie_cap_off + PCI_EXP_RTCTL, 4, val);
		}
	}

	exynos_pcie_rc_rd_own_conf(pp, PCIE_MISC_CONTROL_1_OFF, 4, &val);
	val &= ~PCIE_DBI_RO_WR_EN;
	exynos_pcie_rc_wr_own_conf(pp, PCIE_MISC_CONTROL_1_OFF, 4, val);

	pm_runtime_put_sync(dev);

	return count;
}
static DEVICE_ATTR_RW(sys_err);

static struct attribute *exynos_pcie_aer_attrs[] = {
	&dev_attr_corr_err.attr,
	&dev_attr_fatal_err.attr,
	&dev_attr_nonfatal_err.attr,
	&dev_attr_rootport_total_corr.attr,
	&dev_attr_rootport_total_fatal.attr,
	&dev_attr_rootport_total_nonfatal.attr,
	&dev_attr_corr_counter_limit.attr,
	&dev_attr_nf_counter_limit.attr,
	&dev_attr_aer_enable.attr,
	&dev_attr_wtd_on_corr.attr,
	&dev_attr_wtd_on_nf.attr,
	&dev_attr_uncor_mask.attr,
	&dev_attr_uncor_sev.attr,
	&dev_attr_cor_mask.attr,
	&dev_attr_sys_err.attr,
	NULL
};
static const struct attribute_group exynos_pcie_aer_attr_group = {
	.name = "aer",
	.attrs = exynos_pcie_aer_attrs,
};

struct exynos_pcie_aer_mgr *exynos_pcie_aer_init(struct exynos_pcie *exynos_pcie)
{
	struct dw_pcie *pci = exynos_pcie->pci;
	struct device *dev = pci->dev;
	struct exynos_pcie_aer_mgr *aer_mgr;
	int ret;

	aer_mgr = devm_kzalloc(dev, sizeof(struct exynos_pcie_aer_mgr),
								GFP_KERNEL);
	if (!aer_mgr) {
		pcie_aer(dev, "%s: failed to alloc aer_mgr\n", __func__);
		return NULL;
	}

	aer_mgr->aer_stats = kzalloc(sizeof(struct aer_stats), GFP_KERNEL);
	if (!aer_mgr->aer_stats) {
		pcie_aer(dev, "Failed to allocate memory for aer_stats\n");
		return NULL;
	}

	aer_mgr->ep_aer_stats = kzalloc(sizeof(struct aer_stats), GFP_KERNEL);
	if (!aer_mgr->ep_aer_stats) {
		dev_err(dev, "Failed to allocate memory for ep_aer_stats\n");
		return NULL;
	}

	aer_mgr->aer_enable = true;
	aer_mgr->corr_counter_limit = 0xffff;
	aer_mgr->nf_counter_limit = 0xffff;
	aer_mgr->wtd_on_corr = true;
	aer_mgr->wtd_on_nf = true;
	aer_mgr->wtd_on_f = true;

	ret = sysfs_create_group(&dev->kobj, &exynos_pcie_aer_attr_group);
	if (ret) {
		pcie_aer(dev, "%s: couldn't create sysfs aer group(%d)\n",
				__func__, ret);
		kfree(aer_mgr);
		return NULL;
	}

	pcie_aer(dev, "## %s: Exynos AER init success\n", __func__);

	INIT_KFIFO(aer_mgr->aer_fifo);

	return aer_mgr;
}

int create_pcie_sys_file(struct device *dev, int ch_num)
{
	int ret;
	struct kobject *symbolic_link_kobj;
	char symbolic_link_name[20];

	ret = device_create_file(dev, &dev_attr_pcie_rc_test);
	if (ret) {
		dev_err(dev, "%s: couldn't create device file for test(%d)\n",
				__func__, ret);
		return ret;
	}

	/* Create /sys/kernel/%s/rc symbolic link */
	sprintf(symbolic_link_name, "pcie%d", ch_num);
	symbolic_link_kobj = kobject_create_and_add(symbolic_link_name, kernel_kobj);
	if (!symbolic_link_kobj)
		return -ENOMEM;

	ret = sysfs_create_link(symbolic_link_kobj, &dev->kobj, "rc");
	if (ret) {
		dev_err(dev, "%s Failed to create sysfs link\n", __func__);
		kobject_put(symbolic_link_kobj);
		return ret;
	}

	ret = device_create_file(dev, &dev_attr_ltssm_test);
	if (ret) {
		dev_err(dev, "%s: couldn't create device file for ltssm_test(%d)\n",
				__func__, ret);
		return ret;
	}

	return 0;
}

void remove_pcie_sys_file(struct device *dev)
{
	if (dev == NULL) {
		pr_err("Can't remove pcie_rc_test file.\n");
		return;
	}
	device_remove_file(dev, &dev_attr_pcie_rc_test);
}


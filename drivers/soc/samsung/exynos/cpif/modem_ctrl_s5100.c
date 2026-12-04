// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2010 Samsung Electronics.
 *
 */

#include <linux/init.h>
#include <linux/irq.h>
#include <linux/interrupt.h>
#include <linux/gpio.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/file.h>
#include <linux/of.h>
#include <linux/of_gpio.h>
#include <linux/clk.h>
#include <linux/pci.h>
#include <linux/regulator/consumer.h>
#if IS_ENABLED(CONFIG_EXYNOS_ESCA)
#include <soc/samsung/esca/esca_mfd.h>
#else
#include <soc/samsung/acpm_mfd.h>
#endif
#include <linux/reboot.h>
#include <linux/suspend.h>

#include <linux/exynos-pci-ctrl.h>
#include <soc/samsung/shm_ipc.h>

#include "modem_prj.h"
#include "modem_utils.h"
#include "modem_ctrl.h"
#include "modem_notifier.h"
#include "link_device.h"
#include "link_device_memory.h"
#include "s51xx_pcie.h"

#if IS_ENABLED(CONFIG_SUSPEND_DURING_VOICE_CALL)
#include <sound/samsung/abox.h>
#endif
#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_S2MPU)
#include <soc/samsung/exynos-s2mpu.h>
#endif
#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
#include "link_device_pcie_iommu.h"
#endif
#if IS_ENABLED(CONFIG_CPIF_DIRECT_DM)
#include "direct_dm.h"
#endif

#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
#include <soc/samsung/exynos-pmu-if.h>
#include <soc/samsung/exynos-smc.h>
#include <linux/regmap.h>
#include <linux/mfd/syscon.h>
#endif
#define msecs_to_loops(t) (loops_per_jiffy / 1000 * HZ * t)

#define RUNTIME_PM_AFFINITY_CORE 2

static int s5100_poweroff_pcie(struct modem_ctl *mc, bool force_off);

static int s5100_reboot_handler(struct notifier_block *nb,
				    unsigned long l, void *p)
{
	struct modem_ctl *mc = container_of(nb, struct modem_ctl, reboot_nb);

	mif_info("Now is device rebooting..\n");

	mutex_lock(&mc->pcie_check_lock);
	mc->device_reboot = true;
	mutex_unlock(&mc->pcie_check_lock);

	return 0;
}

static void print_mc_state(struct modem_ctl *mc)
{
#if !IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	int pwr = mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_AP2CP_CP_PWR], false);
	int reset = mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_AP2CP_NRESET], false);
#endif
	int pshold = mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_CP2AP_PS_HOLD], false);

	int ap_wakeup = mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_CP2AP_WAKEUP], false);
	int cp_wakeup = mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_AP2CP_WAKEUP], false);

	int dump = mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_AP2CP_DUMP_NOTI], false);
	int ap_status = mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], false);
	int phone_active = mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_CP2AP_CP_ACTIVE], false);
	int partial_reset = mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET], false);

#if !IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	mif_info("%s: %ps:GPIO pwr:%d rst:%d phd:%d c2aw:%d a2cw:%d dmp:%d ap_act:%d cp_act:%d\n",
		 mc->name, CALLER, pwr, reset, pshold, ap_wakeup, cp_wakeup, dump,
		 ap_status, phone_active);
#else
	mif_info("%s: %ps:GPIO phd:%d c2aw:%d a2cw:%d dmp:%d ap_act:%d cp_act:%d, part_rst:%d\n",
		 mc->name, CALLER, pshold, ap_wakeup, cp_wakeup, dump,
		 ap_status, phone_active, partial_reset);
#endif
}

#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
#if IS_ENABLED(CONFIG_SBD_BOOTLOG)
void shmem_pr_cplog(struct mem_link_device *mld, int linkspeed)
{
	u8 __iomem *base = mld->base;
	u8 __iomem *offset;
	u32 size = 0;
	int i;

	mif_info("dump cp logs: size: 0x%x, base: %p\n", (unsigned int)mld->size, base);

	if (linkspeed == 1) {
		/* cp psp rom, hostbl1, bootloader */
		mif_info("boot_img_offset: 0x%x, base: %p\n", mld->boot_img_offset, base);
		base = mld->base + mld->boot_img_offset + 0x20000;
		size = SZ_1K;
	} else if (linkspeed == 4) {
		/* cp bootloader, main */
		base = mld->base + mld->size - SZ_4K;
		size = SZ_4K;
	} else {
		mif_err("ERR: Unsupported speed !!!\n");
	}

	for (i = 0; i * 32 < size; i++) {
		offset = base + i * 32;
		mif_info("%6X: %*ph\n", (unsigned int)(offset - mld->base), 32, offset);
	}
}
EXPORT_SYMBOL(shmem_pr_cplog);

static void shmem_pr_cphostbl1(struct mem_link_device *mld)
{
	u8 __iomem *base = mld->msi_reg_base;
	u8 __iomem *offset;
	u32 size = SZ_2K;
	int i;

	if (mld->msi_reg_base == NULL) {
		mif_info("get msi_reg_base\n");
		mld->msi_reg_base = cp_shmem_get_region(SHMEM_MSI);
	}


	for (i = 0; i * 32 < size; i++) {
		offset = base + i * 32;
		mif_info("%6X: %*ph\n", (unsigned int)(offset - mld->msi_reg_base), 32, offset);
	}
}
#endif

int cpif_sysmmu_fault_cb(struct notifier_block *nb,
		unsigned long addr, void *param)
{
	struct mem_link_device *mld = container_of(nb, struct mem_link_device, sysmmu_fault_nb);

	mif_info("%s, addr = 0x%8lx, param = 0x%8x\n",
			__func__, addr, *(int *)param);

	shmem_pr_cplog(mld, 1);
	return 0;
}
EXPORT_SYMBOL(cpif_sysmmu_fault_cb);

static bool check_wdtreset(void)
{
	u32 rst_stat = 0, wdtreset = 0;

	rst_stat = ioread32(cp_shmem_get_region(SHMEM_RST_STAT));

	mif_info("rst_stat: 0x%x\n", rst_stat);

	/* all-f or other reset */
	if (rst_stat & ~(WDTRESET_MASK))
		return false;

	wdtreset = rst_stat & WDTRESET_MASK;
	if (wdtreset)
	{
		mif_info("now is reboot state after wdtreset!!! (0x%x)\n", wdtreset);
		return true;
	}

	return false;
}

static int shmem_pr_cpstate(struct modem_ctl *mc)
{
	u8 __iomem *base = cp_shmem_get_region(SHMEM_CP_STATE);
	u8 __iomem *offset;
	u32 size;
	int i;
	u8 __iomem *cpstate_done_addr;
	unsigned int count = 200;
	int cnt = 0;
	bool check_done = false;
	int ret = 0;
	int val;

	if (!check_wdtreset())
		return 0;

	cpstate_done_addr = cp_shmem_get_region(SHMEM_IPC) + CPSTATE_DONE_OFFSET;

	do {
		msleep(20);

		val = ioread32(cpstate_done_addr);

		mif_info("cpstate_done_addr == 0x%X (cnt %d)\n", val, cnt);
		if (val == CPSTATE_DONE_MAGIC) {
			check_done = true;
			break;
		}

	} while (++cnt < count);

	if (!check_done) {
		mif_err("ERR! cpstate is not updated !!!, val: 0x%X, exp: 0x%X\n",
				val, CPSTATE_DONE_MAGIC);
		ret = -EFAULT;
	} else {
		mif_info("cpstate update done !!!\n");

		/* clear rmem for rst_state */
		iowrite32(0, cp_shmem_get_region(SHMEM_RST_STAT));

		ret = -EFAULT;
	}

	size = SZ_128;

	mif_info("CP State Dump: size: 0x%x, base: %llX\n", size, virt_to_phys(base));

	for (i = 0; i * 32 < size; i++) {
		offset = base + i * 32;
		mif_info("%6X: %*ph\n", (unsigned int)(offset - base), 32, offset);
	}

	return ret;
}

static ssize_t pr_cpstate_store(struct device *dev, struct device_attribute *attr,
		const char *buf, size_t count)
{
	struct modem_ctl *mc = dev_get_drvdata(dev);
	int type, ret;

	/* Currently, the type is not useful */
	ret = kstrtoint(buf, 0, &type);
	if (ret)
		return -EINVAL;

	mif_info("+++ :%d\n", type);

	shmem_pr_cpstate(mc);

	return count;
}

static ssize_t set_partial_gpio_store(struct device *dev, struct device_attribute *attr,
		const char *buf, size_t count)
{
	struct modem_ctl *mc = dev_get_drvdata(dev);
	int val, ret;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return -EINVAL;

	if (val == 0) {
		mif_info("set partial reset to 0\n");
		mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET], 0, 50);
	} else {

		mif_info("set partial reset to 1\n");
		mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET], 1, 50);
	}
	mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET], true);

	return count;
}

#if IS_ENABLED(CONFIG_EXYNOS_PM_QOS) && IS_ENABLED(CONFIG_SEC_MODEM_S5410)
static ssize_t set_max_freq_int_mif_store(struct device *dev, struct device_attribute *attr,
		const char *buf, size_t count)
{
	struct modem_ctl *mc = dev_get_drvdata(dev);
	int val, ret;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return -EINVAL;

	mif_info("set max freq int mif\n");
	exynos_pm_qos_update_request(&mc->qos_req_mif_max, PM_QOS_BUS_THROUGHPUT_MAX_DEFAULT_VALUE);
	exynos_pm_qos_update_request(&mc->qos_req_int_max, PM_QOS_DEVICE_THROUGHPUT_MAX_DEFAULT_VALUE);

	return count;
}

static ssize_t release_max_freq_int_mif_store(struct device *dev, struct device_attribute *attr,
		const char *buf, size_t count)
{
	struct modem_ctl *mc = dev_get_drvdata(dev);
	int val, ret;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return -EINVAL;

	mif_info("release max freq int mif\n");
	exynos_pm_qos_update_request(&mc->qos_req_mif_max, PM_QOS_BUS_THROUGHPUT_DEFAULT_VALUE);
	exynos_pm_qos_update_request(&mc->qos_req_int_max, PM_QOS_DEVICE_THROUGHPUT_DEFAULT_VALUE);

	return count;
}
static DEVICE_ATTR_WO(set_max_freq_int_mif);
static DEVICE_ATTR_WO(release_max_freq_int_mif);
#endif

static ssize_t set_pcie_lane_margin_test_mode_store(struct device *dev, struct device_attribute *attr,
		const char *buf, size_t count)
{
	struct modem_ctl *mc = dev_get_drvdata(dev);
	u8 __iomem *testmode_addr = cp_shmem_get_region(SHMEM_RST_STAT) + mc->testmode_offset;
	int val, ret;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return -EINVAL;

	iowrite32(val, testmode_addr);

	mif_info("%s pcie lane margin test mode : 0x%x\n",
			val == PCIE_LANE_MARGIN_TEST ? "enable" : "disable",
			ioread32(testmode_addr));

	return count;
}

static DEVICE_ATTR_WO(pr_cpstate);
static DEVICE_ATTR_WO(set_partial_gpio);
static DEVICE_ATTR_WO(set_pcie_lane_margin_test_mode);

static struct attribute *modem_ctrl_attrs[] = {
	&dev_attr_pr_cpstate.attr,
	&dev_attr_set_partial_gpio.attr,
	&dev_attr_set_pcie_lane_margin_test_mode.attr,
#if IS_ENABLED(CONFIG_EXYNOS_PM_QOS) && IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	&dev_attr_set_max_freq_int_mif.attr,
	&dev_attr_release_max_freq_int_mif.attr,
#endif
	NULL,
};

static const struct attribute_group modem_ctrl_group = {
	.attrs = modem_ctrl_attrs,
	.name = "modem_ctrl",
};

bool is_pcie_lane_margin_test_mode(struct modem_ctl *mc)
{
	int val = ioread32(cp_shmem_get_region(SHMEM_RST_STAT) + mc->testmode_offset);

	mif_info("testmode is %s : 0x%x\n",
			val == PCIE_LANE_MARGIN_TEST ? "enabled" : "disabled", val);

	return val == PCIE_LANE_MARGIN_TEST;
}
EXPORT_SYMBOL(is_pcie_lane_margin_test_mode);

void print_pmureg(struct modem_ctl *mc)
{
	u32 val;

	exynos_pmu_read(mc->pmu_reg_system_out_offset, &val);
	mif_info("system_out: 0x%x\n", val);
	exynos_pmu_read(mc->pmu_reg_system2_int_in_offset, &val);
	mif_info("system2_int_in: 0x%x\n", val);
	exynos_pmu_read(mc->pmu_reg_vgpio_0_tx_mon_offset, &val);
	mif_info("vgpio_0_tx_mon: 0x%x\n", val);
	exynos_pmu_read(mc->pmu_reg_v_pwren_offset, &val);
	mif_info("v_pwren: 0x%x\n", val);
	exynos_pmu_read(mc->pmu_reg_v_pwren_2_offset, &val);
	mif_info("v_pwren_2: 0x%x\n", val);
}
EXPORT_SYMBOL(print_pmureg);

static void cpif_get_spmi_bom(struct modem_ctl *mc)
{
#define CPIF_SYSREG_VGPIO_TX_R0_MASK	0xFF
#define CPIF_SYSREG_VGPIO_TX_R0_DISABLE 0x10
#define CPIF_SYSREG_VGPIO_TX_R0_ENABLE 0xF0
	u32 pwren_cp = 0;
	u32 val = 0;
	u32 cnt = 0;
	unsigned long flags;

	mif_info("+++\n");

	/* 0-1: Disable PWREN_CP/INT_CP/MIF_CP */
	regmap_update_bits(mc->sysreg, mc->sysreg_vgpio_tx_r0_offset,
			CPIF_SYSREG_VGPIO_TX_R0_MASK << 0,
			CPIF_SYSREG_VGPIO_TX_R0_DISABLE << 0);

	/* 0-2: Backup pwren_cp */
	exynos_pmu_read(mc->pmu_reg_vgpio_0_tx_mon_offset, &val);
	pwren_cp = (val >> 3) & 0x1;

	spin_lock_irqsave(&mc->spmi_lock, flags);

	/* 0-4: Set PWEREN_CP, Read VGPIO_0_TX_MON */
	if (pwren_cp)
		exynos_pmu_update(mc->pmu_reg_v_pwren_offset,
				1 << mc->pmu_ap2cp_cp_bit,
				0 << mc->pmu_ap2cp_cp_bit);
	else
		exynos_pmu_update(mc->pmu_reg_v_pwren_offset,
				1 << mc->pmu_ap2cp_cp_bit,
				1 << mc->pmu_ap2cp_cp_bit);

	while (cnt <= 10000) {
		cnt++;
		exynos_pmu_read(mc->pmu_reg_vgpio_0_tx_mon_offset, &val);

		if (((val >> 3) & 0x1) != pwren_cp)
			break;
	}

	/* 1: RESET_N = 0 */
	exynos_pmu_update(mc->pmu_reg_system_out_offset,
			1 << mc->pmu_ap2cp_cp_rst_n_bit,
			0 << mc->pmu_ap2cp_cp_rst_n_bit);

	spin_unlock_irqrestore(&mc->spmi_lock, flags);

	/* 1-3: Set pwren_cp to backup value */
	exynos_pmu_update(mc->pmu_reg_v_pwren_offset,
			1 << mc->pmu_ap2cp_cp_bit,
			pwren_cp << mc->pmu_ap2cp_cp_bit);

	/* 1-4: Enable PWREN_CP/INT_CP/MIF_CP */
	regmap_update_bits(mc->sysreg, mc->sysreg_vgpio_tx_r0_offset,
			CPIF_SYSREG_VGPIO_TX_R0_MASK << 0,
			CPIF_SYSREG_VGPIO_TX_R0_ENABLE << 0);

}

static void cpif_pmic_reset(struct modem_ctl *mc)
{
	int ret = 0;

	mif_info("+++\n");

	/* set s5410 default voltage */
	/* SUB4 */
	ret |= sub_pmic_update_reg(4, 0x09, 0x28, 0xD0, 0xFF);
	ret |= sub_pmic_update_reg(4, 0x09, 0x30, 0xD0, 0xFF);

	/* Extra2 */
	ret |= ext_pmic_update_reg(2, 0x08, 0x40, 0xD8, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x08, 0x41, 0x48, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x08, 0x10, 0xD8, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x08, 0x11, 0x48, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x08, 0x12, 0x48, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x08, 0x13, 0x48, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x08, 0x14, 0x48, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x08, 0x20, 0xD8, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x08, 0x21, 0x48, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x08, 0x22, 0x48, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x08, 0x23, 0x48, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x08, 0x24, 0x48, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x08, 0x30, 0xD8, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x08, 0x31, 0x48, 0xFF);

	ret |= ext_pmic_update_reg(2, 0x09, 0x20, 0xD0, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x09, 0x21, 0x48, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x09, 0x22, 0x48, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x09, 0x23, 0x48, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x09, 0x24, 0x48, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x09, 0x28, 0xD0, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x09, 0x29, 0x48, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x09, 0x10, 0xD0, 0xFF);
	ret |= ext_pmic_update_reg(2, 0x09, 0x18, 0xD0, 0xFF);

	/* SUB3 */
	ret |= sub_pmic_update_reg(3, 0x09, 0x28, 0xD0, 0xFF);

	/* SUB2 */
	ret |= sub_pmic_update_reg(2, 0x09, 0x28, 0xD0, 0xFF);

	/* MAIN */
	ret = main_pmic_update_reg(1, 0x05, 0x39, 0xD8, 0xFF);

	/* RF1 */
	ret |= rf_pmic_update_reg(1, 0x09, 0x10, 0xD0, 0xFF);
	ret |= rf_pmic_update_reg(1, 0x09, 0x11, 0x50, 0xFF);

	/* SUB3 */
	ret |= sub_pmic_update_reg(3, 0x09, 0x18, 0xD0, 0xFF);
	ret |= sub_pmic_update_reg(3, 0x09, 0x20, 0xD0, 0xFF);
	ret |= sub_pmic_update_reg(3, 0x09, 0x30, 0xD0, 0xFF);

	if (!ret) {
		mif_info("PMIC Reset Success\n");
	} else {
		mif_err("PMIC Reset Fail !!!(ret: %d)\n", ret);
		modem_force_crash_exit(mc);
	}

	mif_info("---\n");
}
static void cpif_clear_boot_stage(struct modem_ctl *mc)
{
	struct link_device *ld = get_current_link(mc->bootd);
	struct mem_link_device *mld = to_mem_link_device(ld);
#if !IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	int val;
#endif
	int i;

	mif_info("+++\n");
#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	mif_info("Clear boot_stage and variables\n");
	if (mld->msi_reg_base == NULL) {
		mif_info("get msi_reg_base\n");
		mld->msi_reg_base = cp_shmem_get_region(SHMEM_MSI);
	}

	memset(mld->msi_reg_base, 0, sizeof(struct msi_reg_type));

	for (i = 0x30; i < 0x50; i += 0x4) {
		iowrite32(0, mld->msi_reg_base + i);
	}

	mif_info("msi_data: 0x%X, msi_check: 0x%X, err_report: 0x%X, reserved: 0x%X,\n",
		(int)ioread32(mld->msi_reg_base + offsetof(struct msi_reg_type, msi_data)),
		(int)ioread32(mld->msi_reg_base + offsetof(struct msi_reg_type, msi_check)),
		(int)ioread32(mld->msi_reg_base + offsetof(struct msi_reg_type, err_report)),
		(int)ioread32(mld->msi_reg_base + offsetof(struct msi_reg_type, reserved)));
	mif_info("boot_stage: 0x%X, img_addr_lo: 0x%X, img_addr_hi: 0x%X, img_size: 0x%X,\n",
		(int)ioread32(mld->msi_reg_base + offsetof(struct msi_reg_type, boot_stage)),
		(int)ioread32(mld->msi_reg_base + offsetof(struct msi_reg_type, img_addr_lo)),
		(int)ioread32(mld->msi_reg_base + offsetof(struct msi_reg_type, img_addr_hi)),
		(int)ioread32(mld->msi_reg_base + offsetof(struct msi_reg_type, img_size)));

	for (i = 0x30; i < 0x50; i += 0x10) {
		mif_info("0x%X: 0x%X, 0x%X: 0x%X, 0x%X: 0x%X, 0x%X: 0x%X, ",
				i, ioread32(mld->msi_reg_base + i),
				i + 0x4, ioread32(mld->msi_reg_base + i + 0x4),
				i + 0x8, ioread32(mld->msi_reg_base + i + 0x8),
				i + 0xC, ioread32(mld->msi_reg_base + i + 0xC));
	}
#else
	iowrite32(0, mld->msi_reg_base + offsetof(struct msi_reg_type, boot_stage));
	val = (int)ioread32(mld->msi_reg_base + offsetof(struct msi_reg_type, boot_stage));
	mif_info("Clear boot_stage == 0x%X\n", val);
#endif
}
static bool cpif_pwr_set_value(struct modem_ctl *mc, enum cp_pwr_type type,
		unsigned int val, unsigned int delay_ms)
{
	int ret = 0;
	u32 offset, bitnum;

	if (type == CP_PWR_PWREN) {
		offset = mc->pmu_reg_v_pwren_offset;
		bitnum = mc->pmu_ap2cp_cp_bit;
	} else if (type == CP_PWR_PWREN_MIF) {
		offset = mc->pmu_reg_v_pwren_offset;
		bitnum = mc->pmu_ap2cp_mif_cp_bit;
	} else if (type == CP_PWR_PWREN_INT) {
		offset = mc->pmu_reg_v_pwren_2_offset;
		bitnum = mc->pmu_ap2cp_int_cp_bit;
	} else if (type == CP_PWR_RESET_N) {
		offset = mc->pmu_reg_system_out_offset;
		bitnum = mc->pmu_ap2cp_cp_rst_n_bit;
	} else if (type == CP_PWR_WRESET_N) {
		offset = mc->pmu_reg_system_out_offset;
		bitnum = mc->pmu_ap2cp_cp_wrst_n_bit;
	} else {
		mif_err("type %d is not valid\n", type);
		return false;
	}

	mif_info("type: %d, offset: 0x%x, bitnum: %d\n", type, offset, bitnum);
	exynos_pmu_update(offset, 1 << bitnum, val << bitnum);

	if (delay_ms)
		usleep_range(delay_ms * 1000, (delay_ms * 1000) + 5000);

	return (!ret);
}

static int cpif_pwr_get_value(struct modem_ctl *mc, enum cp_pwr_type type,
		bool log_print)
{
	unsigned int val;
	unsigned int offset;

	if (type == CP_PWR_PWREN || type == CP_PWR_PWREN_MIF)
		offset = mc->pmu_reg_v_pwren_offset;
	else if (type == CP_PWR_PWREN_INT)
		offset = mc->pmu_reg_v_pwren_2_offset;
	else if (type == CP_PWR_RESET_N || type == CP_PWR_WRESET_N)
		offset = mc->pmu_reg_system_out_offset;
	else {
		mif_err("type %d is not valid\n", type);
		return false;
	}

	exynos_pmu_read(offset, &val);

	if (log_print)
		mif_info("PMU REG 0x%x = 0x%x\n", offset, val);

	return val;
}

static void register_secure_channel(struct link_device *ld)
{
	struct modem_ctl *mc = ld->mc;
	struct mem_link_device *mld = to_mem_link_device(ld);
	static int is_registered;

	mif_info("+++\n");
	if (is_registered == 0) {
		mc->secure_cp2ap_bootstage_addr = mld->msi_reg_base + mc->secure_cp2ap_bootstage_offset;
		mc->secure_cp2ap_msg_size_addr = mld->msi_reg_base + mc->secure_cp2ap_msg_size_addr_offset;
		mc->secure_cp2ap_msg_addr = mld->msi_reg_base + mc->secure_cp2ap_msg_base_addr_offset;
		mc->secure_cp2ap_msg_addr_ldfw = cp_shmem_get_region(SHMEM_RST_STAT) + mc->secure_cp2ap_msg_base_addr_offset;
		mc->secure_cp2ap_msg_paddr = cp_shmem_get_base(SHMEM_MSI) + mc->secure_cp2ap_msg_base_addr_offset;
		mc->secure_cp2ap_msg_paddr_ldfw = cp_shmem_get_base(SHMEM_RST_STAT) + mc->secure_cp2ap_msg_base_addr_offset;
		mc->secure_cp2ap_msg = (struct secure_msg_format *) mc->secure_cp2ap_msg_addr;

		mc->secure_ap2cp_bootstage_addr = mld->msi_reg_base + mc->secure_ap2cp_bootstage_offset;
		mc->secure_ap2cp_msg_size_addr = mld->msi_reg_base + mc->secure_ap2cp_msg_size_addr_offset;
		mc->secure_ap2cp_msg_addr = mld->msi_reg_base + mc->secure_ap2cp_msg_base_addr_offset;
		mc->secure_ap2cp_msg_addr_ldfw = cp_shmem_get_region(SHMEM_RST_STAT) + mc->secure_ap2cp_msg_base_addr_offset;
		mc->secure_ap2cp_msg_paddr = cp_shmem_get_base(SHMEM_MSI) + mc->secure_ap2cp_msg_base_addr_offset;
		mc->secure_ap2cp_msg_paddr_ldfw = cp_shmem_get_base(SHMEM_RST_STAT) + mc->secure_ap2cp_msg_base_addr_offset;
		mc->secure_ap2cp_msg = (struct secure_msg_format *) mc->secure_ap2cp_msg_addr;

		mif_info("secure channel is registered\n");
		is_registered = 1;
	} else {
		mif_info("secure channel is already registered\n");
	}

	mif_info("---\n");
	return;
}

static void print_secure_channel(struct modem_ctl *mc)
{
	mif_info("cp2ap_bootstage: 0x%x, ap2cp_bootstage: 0x%x\n",
			(int)ioread32(mc->secure_cp2ap_bootstage_addr),
			(int)ioread32(mc->secure_ap2cp_bootstage_addr));

	mif_info("cp2ap msg_size: 0x%x, msg header len: %lu\n",
			(int)ioread32(mc->secure_cp2ap_msg_size_addr),
			sizeof(struct secure_msg_format));

	mif_info("cp2ap type: 0x%x, status: 0x%x, cmd: 0x%x, payload_len: %u, payload: 0x%x",
			mc->secure_cp2ap_msg->msg_type, mc->secure_cp2ap_msg->status,
			mc->secure_cp2ap_msg->cmd, mc->secure_cp2ap_msg->payload_len,
			*(u32 *)mc->secure_cp2ap_msg->payload);

	mif_info("ap2cp msg_size: 0x%x, msg header len: %lu\n",
			(int)ioread32(mc->secure_ap2cp_msg_size_addr),
			sizeof(struct secure_msg_format));

	mif_info("ap2cp type: 0x%x, status: 0x%x, cmd: 0x%x, payload_len: %u, payload: 0x%x",
			mc->secure_ap2cp_msg->msg_type, mc->secure_ap2cp_msg->status,
			mc->secure_ap2cp_msg->cmd, mc->secure_ap2cp_msg->payload_len,
			*(u32 *)mc->secure_ap2cp_msg->payload);

	mif_info("(ldfw) cp2ap_bootstage: 0x%x, ap2cp_bootstage: 0x%x\n",
			(int)ioread32(cp_shmem_get_region(SHMEM_RST_STAT) + mc->secure_cp2ap_bootstage_offset),
			(int)ioread32(cp_shmem_get_region(SHMEM_RST_STAT) + mc->secure_ap2cp_bootstage_offset));

	return;
}


static int check_secure_cp2ap_bootstage(struct modem_ctl *mc, int secure_cp2ap_bootstage)
{
	unsigned int count = 200;
	bool check_done = false;
	int cnt = 0;
	int val;

	do {
		/* ensure that CP updates the secure_bootstage */
		msleep(20);

		val = (int)ioread32(mc->secure_cp2ap_bootstage_addr);

		if (val == secure_cp2ap_bootstage) {
			check_done = true;
			break;
		}

		mif_info_limited("secure cp2ap channel status == 0x%X (cnt %d)\n", val, cnt);
	} while (++cnt < count);

	if (!check_done) {
		mif_err("ERR! secure cp2ap bootstatus == 0x%X (cnt %d, exp: 0x%X)\n",
				val, cnt, secure_cp2ap_bootstage);
		return -EFAULT;
	}

	mif_info("secure_cp2ap_bootstage == 0x%X (cnt %d)\n", val, cnt);
	if (cnt == 0)
		msleep(10);


	return 0;
}

static int start_secure_channel(struct modem_ctl *mc)
{
	struct secure_msg_format *ap2cp_msg = mc->secure_ap2cp_msg;
#if IS_ENABLED(CONFIG_SBD_BOOTLOG)
	struct link_device *ld = get_current_link(mc->bootd);
	struct mem_link_device *mld = to_mem_link_device(ld);
#endif
	int ret;
	u32 ap2cp_msg_size;

	mif_info("+++\n");

	/* Check secure bootstage */
	mif_info("14-opt : Notify CustOS boot failure Status  : cp -> ap\n");
	ret = check_secure_cp2ap_bootstage(mc, SECURE_BOOT_STAGE_CP_CUSTOS_BOOT_DONE);
	if (ret < 0)
		goto status_error;

	/* Set secure bootstage */
	mb();
	iowrite32(SECURE_BOOT_STAGE_AP_READY, mc->secure_ap2cp_bootstage_addr);
	mif_info("update ap2cp bootstage status 0x%x to CP\n",
			(int)ioread32(mc->secure_ap2cp_bootstage_addr));

	/* Check secure bootstage */
	mif_info("19 : Relay nonce & msg : cp -> ap -> ap psp\n");
	ret = check_secure_cp2ap_bootstage(mc, SECURE_BOOT_STAGE_CP_SEND_MSG);
	if (ret < 0)
		goto status_error;

	print_secure_channel(mc);

	mif_info("CP2AP: paddr_org: 0x%llx, paddr_ldfw: 0x%llx\n",
			mc->secure_cp2ap_msg_paddr, mc->secure_cp2ap_msg_paddr_ldfw);
	mif_info("AP2CP: paddr_org: 0x%llx, paddr_ldfw: 0x%llx\n",
			mc->secure_ap2cp_msg_paddr, mc->secure_ap2cp_msg_paddr_ldfw);

	/* copy shmem to ldfw mem */
	memcpy_toio(cp_shmem_get_region(SHMEM_RST_STAT) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_region(SHMEM_MSI) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_size(SHMEM_MSI) - mc->secure_cp2ap_bootstage_offset);

	/* Send msg to AP PSP : ap -> ap psp */
	mif_info("Send msg to AP PSP\n");
	ret = exynos_smc(SMC_ID_SECURE_CH, mc->secure_cp2ap_msg_paddr_ldfw,
			mc->secure_ap2cp_msg_paddr_ldfw, 0);
	mif_info("ret: 0x%x\n", ret);
	if (ret < 0)
		return ret;

	/* copy ldfw mem to shmem */
	memcpy_toio(cp_shmem_get_region(SHMEM_MSI) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_region(SHMEM_RST_STAT) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_size(SHMEM_MSI) - mc->secure_cp2ap_bootstage_offset);

	print_secure_channel(mc);

	/* Set msg size to CP */
	ap2cp_msg_size = sizeof(struct secure_msg_format) + ap2cp_msg->payload_len;
	iowrite32(ap2cp_msg_size, mc->secure_ap2cp_msg_size_addr);
	mif_info("update ap2cp_msg_size %u\n", ioread32(mc->secure_ap2cp_msg_size_addr));

	/* print last 4bytes of the msg */
	mif_info("last 4bytes of the msg : 0x%x\n",
			(int)ioread32(mc->secure_ap2cp_msg_addr + ap2cp_msg->payload_len +
				sizeof(struct secure_msg_format) - SZ_4));

	/* Set secure bootstage */
	mif_info("25 : Relay Encrypted Secure Table( CP I/F ) : ap psp -> ap -> cp\n");
	mb();
	iowrite32(SECURE_BOOT_STAGE_AP_RECEIVE_MSG, mc->secure_ap2cp_bootstage_addr);
	mif_info("update status 0x%x to CP\n", (int)ioread32(mc->secure_ap2cp_bootstage_addr));

	/* Check secure bootstage */
	mif_info("30 : Send the Secure Channel Result : cp -> ap\n");
	ret = check_secure_cp2ap_bootstage(mc, SECURE_BOOT_STAGE_CP_RESULT);
	if (ret < 0)
		goto status_error;

	/* Set secure bootstage */
	mb();
	iowrite32(SECURE_BOOT_STAGE_AP_RESULT, mc->secure_ap2cp_bootstage_addr);
	mif_info("update status 0x%x to CP\n", (int)ioread32(mc->secure_ap2cp_bootstage_addr));

	print_secure_channel(mc);

status_error:
#if IS_ENABLED(CONFIG_SBD_BOOTLOG)
	/* gen4 bootloader uart log */
	shmem_pr_cplog(mld, 4);
#endif
	if (ret < 0) {
		mif_err("ERR! check_secure_cp2ap_bootstage fail (err %d)\n", ret);
		mif_err("ERR! but unconditionally passes, cp decides and try crash dump(err %d)\n", ret);
		return 0;
	}

	mif_info("---\n");
	return 0;
}

static void key_provisioning_work(struct work_struct *work)
{
	struct modem_ctl *mc =
		container_of(work, struct modem_ctl, key_provisioning_work);
	struct secure_msg_format *cp2ap_msg = mc->secure_cp2ap_msg;
	struct secure_msg_format *ap2cp_msg = mc->secure_ap2cp_msg;
	int ret;
	u32 ap2cp_msg_size = 0;

	/*** 35 ***/
	/* Recevied key provision trigger from cp */
	mif_info("+++\n");

	/*** 43 ***/
	/* Check secure bootstage */
	mif_info("43: Recevie request key provision from cp : check 0xC030\n");
	ret = check_secure_cp2ap_bootstage(mc, SECURE_BOOT_STAGE_KEY_CP_REQ);
	if (ret < 0) {
		mif_err("ERR! check_secure_cp2ap_bootstage fail (err %d)\n", ret);
		goto status_error;
	}

	print_secure_channel(mc);

	/* copy shmem to ldfw mem */
	memcpy_toio(cp_shmem_get_region(SHMEM_RST_STAT) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_region(SHMEM_MSI) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_size(SHMEM_MSI) - mc->secure_cp2ap_bootstage_offset);

	/* 1st: Request key provisioning to AP PSP */
	mif_info("Request CUSTOS_SC_KP_CMD_CHECK_KEY_PROVISIONING to AP PSP\n");
	cp2ap_msg->cmd = CUSTOS_SC_KP_CMD_CHECK_KEY_PROVISIONING;
	ret = exynos_smc(SMC_ID_SECURE_KEY_PROVISION, mc->secure_cp2ap_msg_paddr_ldfw,
			mc->secure_ap2cp_msg_paddr_ldfw, 0);
	mif_info("ret: 0x%x\n", ret);
	if (ret < 0) {
		mif_err("ERR! smc return (err %d)\n", ret);
		goto status_error;
	}

	/* copy ldfw mem to shmem */
	memcpy_toio(cp_shmem_get_region(SHMEM_MSI) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_region(SHMEM_RST_STAT) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_size(SHMEM_MSI) - mc->secure_cp2ap_bootstage_offset);

	print_secure_channel(mc);

	/* Check msg status and cmd */
	if (ap2cp_msg->status == CUSTOS_SC_STATUS_TERMINATION_OK) {
		mif_info("already provisioned !!!, skip key provisioing\n");
		/* Set secure bootstage */
		mb();
		iowrite32(SECURE_BOOT_STAGE_KEY_AP_ALREADY_PROVISIONED, mc->secure_ap2cp_bootstage_addr);
		mif_info("update status 0x%x to CP\n", (int)ioread32(mc->secure_ap2cp_bootstage_addr));
		return;
	}

	if (ap2cp_msg->cmd != CUSTOS_SC_KS_CMD_CHECK_KEY_PROVISIONING) {
		mif_err("ERR: CMD is not CUSTOS_SC_KS_CMD_CHECK_KEY_PROVISIONING (0x%x)\n", ap2cp_msg->cmd);
		goto status_error;
	}

	/* Set msg size to CP */
	ap2cp_msg_size = sizeof(struct secure_msg_format) + ap2cp_msg->payload_len;
	mb();
	iowrite32(ap2cp_msg_size, mc->secure_ap2cp_msg_size_addr);
	mif_info("update ap2cp_msg_size %u\n", ioread32(mc->secure_ap2cp_msg_size_addr));

	/* Set secure bootstage */
	mb();
	iowrite32(SECURE_BOOT_STAGE_KEY_AP_REQ_RESP, mc->secure_ap2cp_bootstage_addr);
	mif_info("update ap2cp_bootstage 0x%x to CP\n", (int)ioread32(mc->secure_ap2cp_bootstage_addr));

	print_secure_channel(mc);

	/*** 49 ***/
	/* Check secure bootstage */
	mif_info("49: Recevie request key provision from cp : check 0xC040\n");
	ret = check_secure_cp2ap_bootstage(mc, SECURE_BOOT_STAGE_KEY_CP_CHECKSUM);
	if (ret < 0) {
		mif_err("ERR! check_secure_cp2ap_bootstage fail (err %d)\n", ret);
		goto status_error;
	}

	/* copy shmem to ldfw mem */
	memcpy_toio(cp_shmem_get_region(SHMEM_RST_STAT) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_region(SHMEM_MSI) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_size(SHMEM_MSI) - mc->secure_cp2ap_bootstage_offset);

	/* 2nd: Request post process to AP PSP */
	mif_info("2nd Request CUSTOS_SC_KP_CMD_CHECK_KEY_PROVISIONING_POST to AP PSP\n");
	cp2ap_msg->cmd = CUSTOS_SC_KP_CMD_CHECK_KEY_PROVISIONING_POST;
	ret = exynos_smc(SMC_ID_SECURE_KEY_PROVISION, mc->secure_cp2ap_msg_paddr_ldfw,
			mc->secure_ap2cp_msg_paddr_ldfw, 0);
	mif_info("ret: 0x%x\n", ret);
	if (ret < 0) {
		mif_err("ERR! smc return (err %d)\n", ret);
		goto status_error;
	}

	/* copy ldfw mem to shmem */
	memcpy_toio(cp_shmem_get_region(SHMEM_MSI) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_region(SHMEM_RST_STAT) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_size(SHMEM_MSI) - mc->secure_cp2ap_bootstage_offset);

	print_secure_channel(mc);

	/* Check msg status and cmd */
	if (ap2cp_msg->status == CUSTOS_SC_STATUS_TERMINATION_OK) {
		mif_err("ERR: CUSTOS_SC_STATUS_TERMINATION_OK\n");

		if (*(u32 *)ap2cp_msg->payload == CUSTOS_OTP_IS_NOT_EMPTY)
			mif_err("ERR: OTP is not empty !!!\n");

		goto status_error;
	} else if (ap2cp_msg->status == CUSTOS_SC_STATUS_TERMINATION_ERROR) {
		mif_err("ERR: CUSTOS_SC_STATUS_TERMINATION_ERROR\n");

		if (*(u32 *)ap2cp_msg->payload == CUSTOS_KEY_PROVISIONING_IS_NOT_ALLOWED ||
				*(u32 *)ap2cp_msg->payload == CUSTOS_KEY_PROVISIONING_IS_NOT_ALLOWED2)
			mif_err("ERR: Key provisioning is not allowed !!!\n");

		goto status_error;
	} else if (ap2cp_msg->status == CUSTOS_SC_STATUS_REQUEST && ap2cp_msg->cmd !=
			CUSTOS_SC_KS_CMD_EXECUTE_KEY_PROVISIONING) {
		mif_err("ERR: CMD is not CMD_CHECK_KEY_PROVISIONING_POST\n");
		goto status_error;
	}

	/* Set msg size to CP */
	ap2cp_msg_size = sizeof(struct secure_msg_format) + ap2cp_msg->payload_len;
	mif_info("update msg_size = %u\n", ap2cp_msg_size);
	mb();
	iowrite32(ap2cp_msg_size, mc->secure_ap2cp_msg_size_addr);

	/* Set secure bootstage */
	mb();
	iowrite32(SECURE_BOOT_STAGE_KEY_AP_SEND_MSG, mc->secure_ap2cp_bootstage_addr);
	mif_info("update status 0x%x to CP\n", (int)ioread32(mc->secure_ap2cp_bootstage_addr));

	print_secure_channel(mc);

	/*** 64 ***/
	/* Check secure bootstage */
	mif_info("64: Recevie request key provision from cp : check 0xC050\n");
	ret = check_secure_cp2ap_bootstage(mc, SECURE_BOOT_STAGE_KEY_CP_RESULT);
	if (ret < 0) {
		mif_err("ERR! check_secure_cp2ap_bootstage fail (err %d)\n", ret);
		goto status_error;
	}

	/* copy shmem to ldfw mem */
	memcpy_toio(cp_shmem_get_region(SHMEM_RST_STAT) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_region(SHMEM_MSI) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_size(SHMEM_MSI) - mc->secure_cp2ap_bootstage_offset);

	/* 3rd: Request post process to AP PSP */
	mif_info("3rd Request CUSTOS_SC_KP_CMD_EXECUTE_KEY_PROVISIONING_POST to AP PSP\n");
	cp2ap_msg->cmd = CUSTOS_SC_KP_CMD_EXECUTE_KEY_PROVISIONING_POST;
	ret = exynos_smc(SMC_ID_SECURE_KEY_PROVISION, mc->secure_cp2ap_msg_paddr_ldfw,
			mc->secure_ap2cp_msg_paddr_ldfw, 0);
	mif_info("ret: 0x%x\n", ret);
	if (ret < 0) {
		mif_err("ERR! smc return (err %d)\n", ret);
		goto status_error;
	}

	/* copy ldfw mem to shmem */
	memcpy_toio(cp_shmem_get_region(SHMEM_MSI) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_region(SHMEM_RST_STAT) + mc->secure_cp2ap_bootstage_offset,
			cp_shmem_get_size(SHMEM_MSI) - mc->secure_cp2ap_bootstage_offset);

	print_secure_channel(mc);

	/* Check msg cmd */
	if (ap2cp_msg->cmd != CUSTOS_SC_KP_CMD_EXECUTE_KEY_PROVISIONING_POST) {
		mif_err("ERR: CMD is not CUSTOS_SC_KP_CMD_EXECUTE_KEY_PROVISIONING_POST (0x%x)\n",
				ap2cp_msg->cmd);
		goto status_error;
	}

	/* Set secure bootstage */
	mb();
	iowrite32(SECURE_BOOT_STAGE_KEY_AP_RESULT, mc->secure_ap2cp_bootstage_addr);
	mif_info("update status 0x%x to CP\n", (int)ioread32(mc->secure_ap2cp_bootstage_addr));

	print_secure_channel(mc);

	mif_info("---\n");
	return;

status_error:
	/* Set secure bootstage */
	mb();
	iowrite32(SECURE_BOOT_STAGE_AP_ERR, mc->secure_ap2cp_bootstage_addr);
	mif_info("update status 0x%x to CP\n", (int)ioread32(mc->secure_ap2cp_bootstage_addr));

	return;
}

static irqreturn_t key_provisioning_irq_handler(int irq, void *data)
{
	struct modem_ctl *mc = (struct modem_ctl *)data;

	queue_work(mc->key_provisioning_wq, &mc->key_provisioning_work);

	return IRQ_HANDLED;
}
#endif

static void pcie_clean_dislink(struct modem_ctl *mc)
{
#if IS_ENABLED(CONFIG_SUSPEND_DURING_VOICE_CALL)
	if (mc->pcie_voice_call_on) {
		modem_notify_event(MODEM_EVENT_RESET, mc);
		mc->pcie_voice_call_on = false;
	} else {
		modem_notify_event(MODEM_EVENT_OFFLINE, mc);
	}
#endif

	if (mc->pcie_powered_on)
		s5100_poweroff_pcie(mc, true);

	if (!mc->pcie_powered_on)
		mif_err("Link is disconnected!!!\n");
}

static void cp2ap_wakeup_work(struct work_struct *work)
{
	struct modem_ctl *mc = container_of(work, struct modem_ctl, wakeup_work);

	if (mc->phone_state == STATE_CRASH_EXIT)
		return;

	s5100_poweron_pcie(mc, CP_BIN_MAIN);
}

static void cp2ap_suspend_work(struct work_struct *work)
{
	struct modem_ctl *mc = container_of(work, struct modem_ctl, suspend_work);

	if (mc->phone_state == STATE_CRASH_EXIT)
		return;

	s5100_poweroff_pcie(mc, false);
}

#if IS_ENABLED(CONFIG_SUSPEND_DURING_VOICE_CALL)
static void voice_call_on_work(struct work_struct *work)
{
	struct modem_ctl *mc = container_of(work, struct modem_ctl, call_on_work);

	mutex_lock(&mc->pcie_check_lock);
	if (!mc->pcie_voice_call_on)
		goto exit;

	if (mc->pcie_powered_on &&
			(s51xx_check_pcie_link_status(mc->pcie_ch_num) != 0)) {
		if (cpif_wake_lock_active(mc->ws))
			cpif_wake_unlock(mc->ws);
	}

	modem_voice_call_notify_event(MODEM_VOICE_CALL_ON);

exit:
	mif_info("wakelock active = %d, voice status = %d\n",
		cpif_wake_lock_active(mc->ws), mc->pcie_voice_call_on);
	mutex_unlock(&mc->pcie_check_lock);
}

static void voice_call_off_work(struct work_struct *work)
{
	struct modem_ctl *mc = container_of(work, struct modem_ctl, call_off_work);

	mutex_lock(&mc->pcie_check_lock);
	if (mc->pcie_voice_call_on)
		goto exit;

	if (mc->pcie_powered_on &&
			(s51xx_check_pcie_link_status(mc->pcie_ch_num) != 0)) {
		if (!cpif_wake_lock_active(mc->ws))
			cpif_wake_lock(mc->ws);
	}

	modem_voice_call_notify_event(MODEM_VOICE_CALL_OFF);

exit:
	mif_info("wakelock active = %d, voice status = %d\n",
		cpif_wake_lock_active(mc->ws), mc->pcie_voice_call_on);
	mutex_unlock(&mc->pcie_check_lock);
}
#endif

/* It means initial GPIO level. */
static int check_link_order = 1;
static irqreturn_t ap_wakeup_handler(int irq, void *data)
{
	struct modem_ctl *mc = (struct modem_ctl *)data;
	int gpio_val = mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_CP2AP_WAKEUP], true);
	unsigned long flags;


	if (mc->phone_state != STATE_ONLINE) {
		mif_err_limited("Phone_state is NOT ONLINE - IGNORING interrupt\n");
		goto exit;
	}

	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP]);

	if (mc->device_reboot) {
		mif_err("skip : device is rebooting..!!!\n");
		return IRQ_HANDLED;
	}

	if (gpio_val == check_link_order)
		mif_err("cp2ap_wakeup val is the same with before : %d\n", gpio_val);
	check_link_order = gpio_val;

	spin_lock_irqsave(&mc->pcie_pm_lock, flags);
	if (mc->pcie_pm_suspended) {
		if (gpio_val == 1) {
			/* try to block system suspend */
			if (!cpif_wake_lock_active(mc->ws))
				cpif_wake_lock(mc->ws);
		}

		mif_err("cp2ap_wakeup work pending. gpio_val : %d\n", gpio_val);
		mc->pcie_pm_resume_wait = true;
		mc->pcie_pm_resume_gpio_val = gpio_val;

		spin_unlock_irqrestore(&mc->pcie_pm_lock, flags);
		return IRQ_HANDLED;
	}
	spin_unlock_irqrestore(&mc->pcie_pm_lock, flags);

exit:
	mc->apwake_irq_chip->irq_set_type(
		irq_get_irq_data(mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP].num),
		(gpio_val == 1 ? IRQF_TRIGGER_LOW : IRQF_TRIGGER_HIGH));
	mif_enable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP]);

	queue_work_on(RUNTIME_PM_AFFINITY_CORE, mc->wakeup_wq,
			(gpio_val == 1 ? &mc->wakeup_work : &mc->suspend_work));

	return IRQ_HANDLED;
}

static irqreturn_t cp_active_handler(int irq, void *data)
{
	struct modem_ctl *mc = (struct modem_ctl *)data;
	struct link_device *ld;
	struct mem_link_device *mld;
	int cp_active;
	enum modem_state old_state;
	enum modem_state new_state;

	if (mc == NULL) {
		mif_err_limited("modem_ctl is NOT initialized - IGNORING interrupt\n");
		goto irq_done;
	}

	ld = get_current_link(mc->iod);
	mld = to_mem_link_device(ld);

	if (mc->s51xx_pdev == NULL) {
		mif_err_limited("S5100 is NOT initialized - IGNORING interrupt\n");
		goto irq_done;
	}

	if (mc->phone_state != STATE_ONLINE) {
		mif_err_limited("Phone_state is NOT ONLINE - IGNORING interrupt\n");
		goto irq_done;
	}

	cp_active = mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_CP2AP_CP_ACTIVE], true);
	mif_err("[PHONE_ACTIVE Handler] state:%s cp_active:%d\n",
			cp_state_str(mc->phone_state), cp_active);

	if (cp_active == 1) {
		mif_err("ERROR - cp_active is not low, state:%s cp_active:%d\n",
				cp_state_str(mc->phone_state), cp_active);
		return IRQ_HANDLED;
	}

	if (timer_pending(&mld->crash_ack_timer))
		del_timer(&mld->crash_ack_timer);

	mif_stop_logging();

	old_state = mc->phone_state;
	new_state = STATE_CRASH_EXIT;

	if (ld->crash_reason.type == CRASH_REASON_NONE)
		ld->crash_reason.type = CRASH_REASON_CP_ACT_CRASH;

	mc->s5100_cp_reset_required = false;
	mif_info("Set s5100_cp_reset_required to %u\n", mc->s5100_cp_reset_required);

	if (old_state != new_state) {
		mif_err("new_state = %s\n", cp_state_str(new_state));

		if (old_state == STATE_ONLINE)
			modem_notify_event(MODEM_EVENT_EXIT, mc);

		change_modem_state(mc, new_state);
	}

	atomic_set(&mld->forced_cp_crash, 0);

irq_done:
	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE]);

	return IRQ_HANDLED;
}

static int register_phone_active_interrupt(struct modem_ctl *mc)
{
	int ret;

	if (mc == NULL)
		return -EINVAL;

	if (mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE].registered)
		return 0;

	mif_info("Register PHONE ACTIVE interrupt.\n");
	mif_init_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE],
		     mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE].num,
		     "phone_active", IRQF_TRIGGER_LOW);

	ret = mif_request_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE], cp_active_handler, mc);
	if (ret) {
		mif_err("%s: ERR! request_irq(%s#%d) fail (%d)\n",
			mc->name, mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE].name,
			mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE].num, ret);
		return ret;
	}

	return ret;
}

static int register_cp2ap_wakeup_interrupt(struct modem_ctl *mc)
{
	int ret;

	if (mc == NULL)
		return -EINVAL;

	if (mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP].registered) {
		mif_info("Set IRQF_TRIGGER_LOW to cp2ap_wakeup gpio\n");
		check_link_order = 1;
		ret = mc->apwake_irq_chip->irq_set_type(
				irq_get_irq_data(mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP].num),
				IRQF_TRIGGER_LOW);
		return ret;
	}

	mif_info("Register CP2AP WAKEUP interrupt.\n");
	mif_init_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP],
		     mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP].num,
		     "cp2ap_wakeup", IRQF_TRIGGER_LOW);

	ret = mif_request_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP], ap_wakeup_handler, mc);
	if (ret) {
		mif_err("%s: ERR! request_irq(%s#%d) fail (%d)\n",
			mc->name, mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP].name,
			mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP].num, ret);
		return ret;
	}

	return ret;
}

static int ds_detect = 2;
module_param(ds_detect, int, 0664);
MODULE_PARM_DESC(ds_detect, "Dual SIM detect");

static ssize_t ds_detect_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", ds_detect);
}

static ssize_t ds_detect_store(struct device *dev,
		struct device_attribute *attr,
		const char *buf, size_t count)
{
	int ret;
	int value;

	ret = kstrtoint(buf, 0, &value);
	if (ret != 0) {
		mif_err("invalid value:%d with %d\n", value, ret);
		return -EINVAL;
	}

	ds_detect = value;
	mif_info("set ds_detect: %d\n", ds_detect);

	return count;
}
static DEVICE_ATTR_RW(ds_detect);

static struct attribute *sim_attrs[] = {
	&dev_attr_ds_detect.attr,
	NULL,
};

static const struct attribute_group sim_group = {
	.attrs = sim_attrs,
	.name = "sim",
};

static int get_ds_detect(void)
{
	if (ds_detect > 2 || ds_detect < 1)
		ds_detect = 2;

	mif_info("Dual SIM detect = %d\n", ds_detect);
	return ds_detect - 1;
}

static int init_control_messages(struct modem_ctl *mc)
{
	struct modem_data *modem = mc->mdm_data;
	struct link_device *ld = get_current_link(mc->iod);
	struct mem_link_device *mld = to_mem_link_device(ld);
	int ds_det;

	if (modem->offset_cmsg_offset)
		iowrite32(modem->cmsg_offset, mld->cmsg_offset);
	if (modem->offset_srinfo_offset)
		iowrite32(modem->srinfo_offset, mld->srinfo_offset);
	if (ld->capability_check && modem->offset_capability_offset)
		iowrite32(modem->capability_offset, mld->capability_offset);

	set_ctrl_msg(&mld->ap2cp_united_status, 0);
	set_ctrl_msg(&mld->cp2ap_united_status, 0);

	if (ld->capability_check) {
		int part;

		for (part = 0; part < AP_CP_CAP_PARTS; part++) {
			iowrite32(0, mld->ap_capability_offset[part]);
			iowrite32(0, mld->cp_capability_offset[part]);
		}
	}

	ds_det = get_ds_detect();
	if (ds_det < 0) {
		mif_err("ds_det error:%d\n", ds_det);
		return -EINVAL;
	}

	update_ctrl_msg(&mld->ap2cp_united_status, ds_det, mc->sbi_ds_det_mask,
			mc->sbi_ds_det_pos);
	mif_info("ds_det:%d\n", ds_det);

	return 0;
}

static void set_pcie_msi_int(struct link_device *ld, bool enabled)
{
	struct mem_link_device *mld = to_mem_link_device(ld);
	int irq;
	bool *irq_wake;
#if IS_ENABLED(CONFIG_CP_PKTPROC)
	struct pktproc_adaptor *ppa = &mld->pktproc;
	unsigned int q_idx = 0;
#endif

	if (!mld->msi_irq_base)
		return;

	irq = mld->msi_irq_base;
	irq_wake = &mld->msi_irq_base_wake;

	do {
		if (enabled) {
			int err;

			if (!mld->msi_irq_enabled)
				enable_irq(irq);

			if (!*irq_wake) {
				err = enable_irq_wake(irq);
				*irq_wake = !err;
			}
		} else {
			if (mld->msi_irq_enabled)
				disable_irq(irq);

			if (*irq_wake) {
				disable_irq_wake(irq);
				*irq_wake = false;
			}
		}

		irq = 0;
#if IS_ENABLED(CONFIG_CP_PKTPROC)
		if (q_idx < ppa->num_queue) {
			struct pktproc_queue *q = ppa->q[q_idx];

			irq = q->irq;
			irq_wake = &q->msi_irq_wake;
			q_idx++;
		}
#endif
	} while (irq);

	mld->msi_irq_enabled = enabled;
}

static int request_pcie_int(struct link_device *ld, struct platform_device *pdev)
{
#define DOORBELL_INT_MASK(x)	((x) | 0x10000)

	int ret, base_irq;
	struct mem_link_device *mld = to_mem_link_device(ld);
	struct device *dev = &pdev->dev;
	struct modem_ctl *mc = ld->mc;
	struct modem_data *modem = mc->mdm_data;
	int irq_offset = 0;

	/* Doorbell */
	mld->intval_ap2cp_msg = DOORBELL_INT_MASK(modem->mbx->int_ap2cp_msg);
	mld->intval_ap2cp_pcie_link_ack = DOORBELL_INT_MASK(modem->mbx->int_ap2cp_pcie_link_ack);

	/* Do not DOORBELL_INT_MASK for cp rom code */
	mld->intval_ap2cp_rom = modem->mbx->int_ap2cp_rom;
	mld->intval_ap2cp_hostbl1 = modem->mbx->int_ap2cp_hostbl1;

	mif_info("intval_ap2cp_msg(0x%x)\n", mld->intval_ap2cp_msg);
	mif_info("intval_ap2cp_pcie_link_ack(0x%x)\n", mld->intval_ap2cp_pcie_link_ack);
	mif_info("intval_ap2cp_rom(0x%x)\n", mld->intval_ap2cp_rom);
	mif_info("intval_ap2cp_hostbl1(0x%x)\n", mld->intval_ap2cp_hostbl1);

	/* MSI */
	base_irq = s51xx_pcie_request_msi_int(mc->s51xx_pdev, 4);
	if (base_irq <= 0) {
		mif_err("Can't get MSI IRQ!!!\n");
		return -EFAULT;
	}
	mif_info("MSI base_irq(%d)\n", base_irq);

	ret = devm_request_irq(dev, base_irq + irq_offset, shmem_irq_handler,
			       IRQF_SHARED, "mif_cp2ap_msg", mld);
	if (ret) {
		mif_err("Can't request cp2ap_msg interrupt!!!\n");
		return -EIO;
	}
	irq_offset++;

	ret = devm_request_irq(dev, base_irq + irq_offset, shmem_tx_state_handler,
			       IRQF_SHARED, "mif_cp2ap_status", mld);
	if (ret) {
		mif_err("Can't request cp2ap_status interrupt!!!\n");
		return -EIO;
	}
	irq_offset++;

#if IS_ENABLED(CONFIG_CPIF_DIRECT_DM)
	ret = devm_request_irq(dev, base_irq + irq_offset, direct_dm_irq_handler,
			       IRQF_SHARED, "mif_cp2ap_ddm", direct_dm_get_dc());
	if (ret) {
		mif_err("Can't request cp2ap_ddm interrupt!!!\n");
		return -EIO;
	}
	irq_offset++;
#endif

#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	ret = devm_request_irq(dev, base_irq + irq_offset, key_provisioning_irq_handler,
			       IRQF_SHARED, "mif_key_provisioning", mc);
	if (ret) {
		mif_err("Can't request key_provisioning interrupt!!!\n");
		return -EIO;
	}
	irq_offset++;

#endif

#if IS_ENABLED(CONFIG_CP_PKTPROC)
	if (mld->pktproc.use_exclusive_irq) {
		struct pktproc_adaptor *ppa = &mld->pktproc;
		unsigned int i;

		for (i = 0; i < ppa->num_queue; i++) {
			struct pktproc_queue *q = ppa->q[i];

			ret = register_separated_msi_vector(mc->pcie_ch_num, q->irq_handler, q,
							    &q->irq);
			if (ret < 0) {
				mif_err("register_separated_msi_vector for pktproc q[%u] err:%d\n",
					i, ret);
				q->irq = 0;
				return -EIO;
			}
		}
	}
#endif

	mld->msi_irq_base = base_irq;
	mld->msi_irq_enabled = true;
	set_pcie_msi_int(ld, true);

	return base_irq;
}

static int register_pcie(struct link_device *ld)
{
	struct modem_ctl *mc = ld->mc;
	struct platform_device *pdev = to_platform_device(mc->dev);
	struct device_node *np = pdev->dev.of_node;
	static int is_registered;
	struct mem_link_device *mld = to_mem_link_device(ld);

	mif_info("CP EP driver initialization start.\n");

	if (!mld->msi_reg_base && (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE))
		mld->msi_reg_base = cp_shmem_get_region(SHMEM_MSI);

#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_S2MPU)
	if (!mc->s5100_s2mpu_enabled) {
		int ret;
		u32 shmem_idx;

		mc->s5100_s2mpu_enabled = true;

		for (shmem_idx = 0 ; shmem_idx < MAX_CP_SHMEM ; shmem_idx++) {
			if (shmem_idx == SHMEM_MSI && !(mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE))
				continue;

			if (cp_shmem_get_base(shmem_idx)) {
				ret = (int)exynos_set_dev_stage2_ap("hsi2", 0,
					cp_shmem_get_base(shmem_idx),
					cp_shmem_get_size(shmem_idx), ATTR_RW);
				mif_info("pcie s2mpu idx:%d - addr:0x%08lx size:0x%08x ret:%d\n",
					 shmem_idx,
					 cp_shmem_get_base(shmem_idx),
					 cp_shmem_get_size(shmem_idx), ret);
			}
		}
	}
#endif

#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
	cpif_pcie_iommu_enable_regions(mld, np);
#endif

	msleep(200);

	if (s5100_poweron_pcie(mc, CP_BIN_ROM)) {
		mif_err("s5100_poweron_pcie() error\n");
		return -EFAULT;
	}

	if (is_registered == 0) {
		/* initialize the pci_dev for modem_ctl */
		mif_info("s51xx_pcie_init start\n");
		s51xx_pcie_init(mc);
		if (!mc->s51xx_pdev) {
			mif_err("s51xx_pdev is NULL. Check if CP wake up is done.\n");
			return -EINVAL;
		}

		/* debug: check MSI 32bit or 64bit - should be set as 32bit before this point*/
		// debug: pci_read_config_dword(s51xx_pcie.s51xx_pdev, 0x50, &msi_val);
		// debug: mif_err("MSI Control Reg : 0x%x\n", msi_val);

		request_pcie_int(ld, pdev);
		first_save_s51xx_status(mc->s51xx_pdev);

		is_registered = 1;
	} else {
		if (mc->phone_state == STATE_CRASH_RESET) {
			print_msi_register(mc->s51xx_pdev);
			enable_irq(mld->msi_irq_base);
		}
	}

	print_msi_register(mc->s51xx_pdev);
	mc->pcie_registered = true;

	mif_info("CP EP driver initialization end.\n");

	return 0;
}

static void gpio_power_off_cp(struct modem_ctl *mc)
{
#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	print_pmureg(mc);
	cpif_get_spmi_bom(mc);
	/* cpif_pwr_set_value(mc, CP_PWR_RESET_N, 0, 0); */
	cpif_pwr_set_value(mc, CP_PWR_WRESET_N, 0, 0);
	cpif_pwr_set_value(mc, CP_PWR_PWREN, 0, 30);
	cpif_pwr_set_value(mc, CP_PWR_PWREN_INT, 0, 30);
	cpif_pwr_set_value(mc, CP_PWR_PWREN_MIF, 0, 30);
	cpif_pwr_get_value(mc, CP_PWR_PWREN, true);
	cpif_pwr_get_value(mc, CP_PWR_PWREN_INT, true);
	cpif_pwr_get_value(mc, CP_PWR_RESET_N, true);
	cpif_pmic_reset(mc);
#else
#if IS_ENABLED(CONFIG_CP_WRESET_WA)
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_NRESET], 0, 50);
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_CP_PWR], 0, 0);
#else
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_NRESET], 0, 0);
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_CP_WRST_N], 0, 0);
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_CP_PWR], 0, 30);
#endif
#endif
}

static void gpio_power_offon_cp(struct modem_ctl *mc)
{
#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	gpio_power_off_cp(mc);

	cpif_pwr_set_value(mc, CP_PWR_PWREN_MIF, 1, 10);
	cpif_pwr_set_value(mc, CP_PWR_PWREN_INT, 1, 10);
	cpif_pwr_set_value(mc, CP_PWR_PWREN, 1, 10);
	cpif_pwr_set_value(mc, CP_PWR_WRESET_N, 1, 0);
	cpif_pwr_set_value(mc, CP_PWR_RESET_N, 1, 10);

	cpif_pwr_get_value(mc, CP_PWR_PWREN, true);
	cpif_pwr_get_value(mc, CP_PWR_PWREN_INT, true);
	cpif_pwr_get_value(mc, CP_PWR_RESET_N, true);
	print_pmureg(mc);
#else
#if IS_ENABLED(CONFIG_CP_WRESET_WA)
	udelay(50);
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_CP_PWR], 1, 50);
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_NRESET], 1, 50);
#else
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_CP_PWR], 1, 10);
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_CP_WRST_N], 1, 0);
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_NRESET], 1, 10);
#endif
#endif
}

#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
static void gpio_power_partial_reset_cp(struct modem_ctl *mc)
{
	print_pmureg(mc);
	cpif_clear_boot_stage(mc);
	cpif_pmic_reset(mc);

	print_mc_state(mc);

	mif_info("set partial reset to 0\n");
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET], 0, 50);
	mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET], true);

	print_mc_state(mc);

	mif_info("set partial reset to 1\n");
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET], 1, 50);
	mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET], true);

	print_mc_state(mc);
	print_pmureg(mc);
}
#endif

static void gpio_power_wreset_cp(struct modem_ctl *mc)
{
#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	print_pmureg(mc);
	cpif_clear_boot_stage(mc);
	cpif_pwr_set_value(mc, CP_PWR_WRESET_N, 0, 50);
	cpif_pmic_reset(mc);
	cpif_pwr_set_value(mc, CP_PWR_PWREN, 1, 10);
	cpif_pwr_set_value(mc, CP_PWR_WRESET_N, 1, 50);

	cpif_pwr_get_value(mc, CP_PWR_WRESET_N, true);
#else
#if !IS_ENABLED(CONFIG_CP_WRESET_WA)
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_CP_WRST_N], 0, 50);
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_CP_WRST_N], 1, 50);
#endif
#endif
}

static int power_on_cp(struct modem_ctl *mc)
{
	struct link_device *ld = get_current_link(mc->iod);
	struct modem_data __maybe_unused *modem = mc->mdm_data;
	struct mem_link_device *mld = to_mem_link_device(ld);

	mif_info("%s: +++\n", mc->name);

	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE]);
	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP]);
	drain_workqueue(mc->wakeup_wq);

	print_mc_state(mc);

	if (!cpif_wake_lock_active(mc->ws))
		cpif_wake_lock(mc->ws);

	if (mc->phone_state != STATE_OFFLINE) {
		change_modem_state(mc, STATE_RESET);
		msleep(STATE_RESET_INTERVAL_MS);
	}
	change_modem_state(mc, STATE_OFFLINE);

	pcie_clean_dislink(mc);

	mc->pcie_registered = false;

	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], 1, 0);
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_DUMP_NOTI], 0, 0);
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET], 1, 0);

	/* Clear shared memory */
	init_ctrl_msg(&mld->ap2cp_msg);
	init_ctrl_msg(&mld->cp2ap_msg);

	print_mc_state(mc);
#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	if (check_wdtreset())
		gpio_power_wreset_cp(mc);
	else {
		/* Clear msi memory when cp cold boot */
		if (mld->msi_reg_base == NULL) {
			mif_info("get msi_reg_base\n");
			mld->msi_reg_base = cp_shmem_get_region(SHMEM_MSI);
		}
		memset(mld->msi_reg_base, 0x0, cp_shmem_get_size(SHMEM_MSI));
		memset(cp_shmem_get_region(SHMEM_RST_STAT) + mc->secure_cp2ap_bootstage_offset,
				0x0, cp_shmem_get_size(SHMEM_RST_STAT) - mc->secure_cp2ap_bootstage_offset);
		gpio_power_offon_cp(mc);
	}
#else
	gpio_power_offon_cp(mc);
#endif
	mif_info("GPIO status after S5100 Power on\n");
	print_mc_state(mc);

	mif_info("---\n");

	return 0;
}

static int power_off_cp(struct modem_ctl *mc)
{
	mif_info("%s: +++\n", mc->name);

	if (mc->phone_state == STATE_OFFLINE)
		goto exit;

	mutex_lock(&mc->pcie_onoff_lock);

	change_modem_state(mc, STATE_OFFLINE);

	pcie_clean_dislink(mc);

	gpio_power_off_cp(mc);
	print_mc_state(mc);

	mutex_unlock(&mc->pcie_onoff_lock);
exit:
	mif_info("---\n");

	return 0;
}

static int power_shutdown_cp(struct modem_ctl *mc)
{
	int i;

	mif_err("%s: +++\n", mc->name);

	if (mc->phone_state == STATE_OFFLINE)
		goto exit;

	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE]);
	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP]);
	drain_workqueue(mc->wakeup_wq);

	/* wait for cp_active for 3 seconds */
	for (i = 0; i < 150; i++) {
		if (mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_CP2AP_CP_ACTIVE], false) == 1) {
			mif_err("PHONE_ACTIVE pin is HIGH...\n");
			break;
		}
		msleep(20);
	}

#if IS_ENABLED(CONFIG_SEC_MODEM_S5400) || IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	exynos_pcie_host_v1_poweroff(mc->pcie_ch_num);
#endif
	gpio_power_off_cp(mc);
	print_mc_state(mc);

#if !IS_ENABLED(CONFIG_SEC_MODEM_S5400) && !IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	pcie_clean_dislink(mc);
#endif

exit:
	mif_err("---\n");
	return 0;
}

static int power_reset_partial_cp(struct modem_ctl *mc)
{
	struct s51xx_pcie *s51xx_pcie = NULL;
#if IS_ENABLED(CONFIG_LINK_DEVICE_WITH_SBD_ARCH)
	struct link_device *ld = get_current_link(mc->iod);
	struct mem_link_device *mld = to_mem_link_device(ld);

	if (ld->sbd_ipc && hrtimer_active(&mld->sbd_print_timer))
		hrtimer_cancel(&mld->sbd_print_timer);
#endif
	mif_info("%s: +++\n", mc->name);

	change_modem_state(mc, STATE_CRASH_EXIT);
	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE]);
	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP]);
	drain_workqueue(mc->wakeup_wq);
	pcie_clean_dislink(mc);

	if (mc->s51xx_pdev != NULL)
		s51xx_pcie = pci_get_drvdata(mc->s51xx_pdev);

	if (s51xx_pcie && s51xx_pcie->link_status == 1) {
		mif_info("link_satus:%d\n", s51xx_pcie->link_status);
		s51xx_pcie_save_state(mc->s51xx_pdev);
		pcie_clean_dislink(mc);
	}

	shmem_pr_cpstate(mc);

	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_DUMP_NOTI], 0, 0);

	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET], 1, 50);
	mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET], true);


	mif_info("s5100_cp_reset_required:%d\n", mc->s5100_cp_reset_required);
	if (mc->s5100_cp_reset_required)
		gpio_power_offon_cp(mc);
	else {
		mif_info("s5100_cp_reset_required:%d\n", mc->s5100_cp_reset_required);
		gpio_power_partial_reset_cp(mc);
	}

	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], 1, 0);
	mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET], true);
	print_mc_state(mc);

	mif_info("---\n");

	return 0;
}

static int power_reset_dump_cp(struct modem_ctl *mc)
{
	struct s51xx_pcie *s51xx_pcie = NULL;
#if IS_ENABLED(CONFIG_LINK_DEVICE_WITH_SBD_ARCH)
	struct link_device *ld = get_current_link(mc->iod);
	struct mem_link_device *mld = to_mem_link_device(ld);

	if (ld->sbd_ipc && hrtimer_active(&mld->sbd_print_timer))
		hrtimer_cancel(&mld->sbd_print_timer);
#endif
	mif_info("%s: +++\n", mc->name);

	change_modem_state(mc, STATE_CRASH_EXIT);
	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE]);
	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP]);
	drain_workqueue(mc->wakeup_wq);
	pcie_clean_dislink(mc);

	if (mc->s51xx_pdev != NULL)
		s51xx_pcie = pci_get_drvdata(mc->s51xx_pdev);

	if (s51xx_pcie && s51xx_pcie->link_status == 1) {
		mif_info("link_satus:%d\n", s51xx_pcie->link_status);
		s51xx_pcie_save_state(mc->s51xx_pdev);
		pcie_clean_dislink(mc);
	}

#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_GPIO_WA)
	if (mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_DUMP_NOTI], 1, 10))
		mif_gpio_toggle_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], 50);
#else
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_DUMP_NOTI], 1, 0);
#endif

	mif_info("s5100_cp_reset_required:%d\n", mc->s5100_cp_reset_required);
	if (mc->s5100_cp_reset_required)
		gpio_power_offon_cp(mc);
	else {
		mif_info("s5100_cp_reset_required:%d\n", mc->s5100_cp_reset_required);
		gpio_power_wreset_cp(mc);
	}

	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], 1, 0);
	print_mc_state(mc);

	mif_info("---\n");

	return 0;
}

static int check_cp_status(struct modem_ctl *mc, unsigned int count, bool check_bootstage)
{
#define STATUS_NAME(msi) (msi ? "boot_stage" : "CP2AP_WAKEUP")

	struct link_device *ld = get_current_link(mc->bootd);
	struct mem_link_device *mld = to_mem_link_device(ld);
	bool check_done = false;
	int cnt = 0;
	int val;

	do {
		/* ensure that CP updates the value */
		msleep(20);

		if (check_bootstage) {
			val = (int)ioread32(mld->msi_reg_base +
				offsetof(struct msi_reg_type, boot_stage));
			if (val == BOOT_STAGE_DONE_MASK) {
				check_done = true;
				break;
			}
		} else {
			val = mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_CP2AP_WAKEUP], false);
			if (val == 1) {
				check_done = true;
				break;
			}
		}

		mif_info_limited("%s == 0x%X (cnt %d)\n", STATUS_NAME(check_bootstage), val, cnt);
	} while (++cnt < count);

	if (!check_done) {
		mif_err("ERR! %s == 0x%X (cnt %d)\n", STATUS_NAME(check_bootstage), val, cnt);
		return -EFAULT;
	}

	mif_info("%s == 0x%X (cnt %d)\n", STATUS_NAME(check_bootstage), val, cnt);
	if (cnt == 0)
		msleep(10);

	return 0;
}

#if IS_ENABLED(CONFIG_SEC_MODEM_S5400) || IS_ENABLED(CONFIG_SEC_MODEM_S5410)
static int check_boot_status(struct modem_ctl *mc, unsigned int count, bool check_bl1)
{
#define CPDBG(offset) (int)ioread32(mld->msi_reg_base + offset)

	struct link_device *ld = get_current_link(mc->bootd);
	struct mem_link_device *mld = to_mem_link_device(ld);
	bool check_done = false;
	int cnt = 0;
	int val;

	do {
		/* ensure that CP updates the value */
		msleep(20);

		val = (int)ioread32(mld->msi_reg_base +
			offsetof(struct msi_reg_type, boot_stage));
		if (val == (check_bl1 ? BOOT_STAGE_BL1_DOWNLOAD_DONE_MASK : BOOT_STAGE_DONE_MASK)) {
			check_done = true;
			break;
		}

		mif_info_limited("[%d] boot_stage: 0x%X, dbg info(0x%X, 0x%X, 0x%X, 0x%X, 0x%X, 0x%X, 0x%X, 0x%X)\n",
				cnt, val, CPDBG(0x30), CPDBG(0x34), CPDBG(0x38), CPDBG(0x3C),
				CPDBG(0x40), CPDBG(0x44), CPDBG(0x48), CPDBG(0x4C));

	} while (++cnt < count);

	if (!check_done) {
		mif_err("ERR! [%d] boot_stage: 0x%X, dbg info(0x%X, 0x%X, 0x%X, 0x%X, 0x%X, 0x%X, 0x%X, 0x%X)\n",
				cnt, val, CPDBG(0x30), CPDBG(0x34), CPDBG(0x38), CPDBG(0x3C),
				CPDBG(0x40), CPDBG(0x44), CPDBG(0x48), CPDBG(0x4C));

		/* print cp hostbl1 log */
		shmem_pr_cphostbl1(mld);

		if (mc->s51xx_pdev && s51xx_check_pcie_link_status(mc->pcie_ch_num))
			s51xx_pcie_dump_ep_register(mc->s51xx_pdev);
		else
			mif_err("Skip ep register dump. PCIe is not linked up\n");


		return -EFAULT;
	}

	mif_info("[%d] boot_stage: 0x%X, dbg info(0x%X, 0x%X, 0x%X, 0x%X, 0x%X, 0x%X, 0x%X, 0x%X)\n",
			cnt, val, CPDBG(0x30), CPDBG(0x34), CPDBG(0x38), CPDBG(0x3C),
			CPDBG(0x40), CPDBG(0x44), CPDBG(0x48), CPDBG(0x4C));
	if (cnt == 0)
		msleep(10);

	return 0;
}
#endif

static int set_cp_rom_boot_img(struct mem_link_device *mld, enum doorbell_state doorbell)
{
	struct link_device *ld = &mld->link_dev;
	struct modem_ctl *mc = ld->mc;
	unsigned long boot_img_addr;
	unsigned int intval;

	if (doorbell == DB_ROM)
		intval = mld->intval_ap2cp_rom;
	else if (doorbell == DB_HOSTBL1)
		intval = mld->intval_ap2cp_hostbl1;
	else if (doorbell == DB_NORMAL)
		intval = mld->intval_ap2cp_msg;
	else {
		mif_err("Invalid intval: %d\n", doorbell);
		return -EINVAL;
	}


	if (!(mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE)) {
		mif_err("Invalid attr:0x%lx\n", mld->attrs);
		return -EPERM;
	}

	if (!mld->msi_reg_base) {
		mif_err("MSI region is not assigned yet\n");
		return -EINVAL;
	}

	boot_img_addr = cp_shmem_get_base(SHMEM_IPC) + mld->boot_img_offset;

#if !IS_ENABLED(CONFIG_SEC_MODEM_S5400) && !IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	iowrite32(0,
		  mld->msi_reg_base + offsetof(struct msi_reg_type, boot_stage));
#endif
	iowrite32(PADDR_LO(boot_img_addr),
		  mld->msi_reg_base + offsetof(struct msi_reg_type, img_addr_lo));
	iowrite32(PADDR_HI(boot_img_addr),
		  mld->msi_reg_base + offsetof(struct msi_reg_type, img_addr_hi));
	iowrite32(mld->boot_img_size,
		  mld->msi_reg_base + offsetof(struct msi_reg_type, img_size));

	mif_info("boot_img addr:0x%lX size:0x%X\n", boot_img_addr, mld->boot_img_size);

	mif_info("ap2cp_cp_msg:0x%X\n", mld->intval_ap2cp_msg);
	mif_info("ap2cp_cp_rom:0x%X\n", mld->intval_ap2cp_rom);
	mif_info("ap2cp_cp_hostbl1:0x%X\n", mld->intval_ap2cp_hostbl1);
	mif_info("doorbell: 0x%X, intval:0x%X\n", doorbell, intval);
	s51xx_pcie_send_doorbell_int(mc->s51xx_pdev, intval);

	return 0;
}

static void debug_cp_rom_boot_img(struct mem_link_device *mld)
{
	unsigned char str[64 * 3];
	u8 __iomem *img_base;
	u32 img_size, img_size_org;

	if (!(mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE)) {
		mif_err("Invalid attr:0x%lx\n", mld->attrs);
		return;
	}

	img_base = mld->base + mld->boot_img_offset;
	img_size = ioread32(mld->msi_reg_base + offsetof(struct msi_reg_type, img_size));
	img_size_org = img_size;

	mif_err("boot_stage:0x%X err_report:0x%X img_lo:0x%X img_hi:0x%X img_size:0x%X\n",
		ioread32(mld->msi_reg_base + offsetof(struct msi_reg_type, boot_stage)),
		ioread32(mld->msi_reg_base + offsetof(struct msi_reg_type, err_report)),
		ioread32(mld->msi_reg_base + offsetof(struct msi_reg_type, img_addr_lo)),
		ioread32(mld->msi_reg_base + offsetof(struct msi_reg_type, img_addr_hi)),
		img_size);

	if (img_size > cp_shmem_get_size(SHMEM_MSI)) {
		mif_err("Invalid image_size\n");
		return;
	}

	if (img_size > 64)
		img_size = 64;

	dump2hex(str, (img_size ? img_size * 3 : 1), img_base, img_size);
	mif_err("start value of img_content:%s\n", str);
	img_base = img_base + img_size_org - 64;
	dump2hex(str, (img_size ? img_size * 3 : 1), img_base, img_size);
	mif_err("end value of img_content:%s\n", str);
}

static int start_normal_boot(struct modem_ctl *mc)
{
	struct link_device *ld = get_current_link(mc->bootd);
	struct mem_link_device *mld = to_mem_link_device(ld);
	int ret = 0;

	mif_info("+++\n");

	if (init_control_messages(mc))
		mif_err("Failed to initialize control messages\n");

	/* 2cp dump WA */
	if (timer_pending(&mld->crash_ack_timer))
		del_timer(&mld->crash_ack_timer);
	atomic_set(&mld->forced_cp_crash, 0);

	mif_info("Set link mode to LINK_MODE_BOOT.\n");

	if (ld->link_prepare_normal_boot)
		ld->link_prepare_normal_boot(ld, mc->bootd);

	change_modem_state(mc, STATE_BOOTING);

	mif_info("Disable phone actvie interrupt.\n");
	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE]);

	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], 1, 0);
	change_modem_state(mc, STATE_BOOTING);

	if (ld->link_start_normal_boot) {
		mif_info("link_start_normal_boot\n");
		ld->link_start_normal_boot(ld, mc->iod);
	}

	ret = modem_ctrl_check_offset_data(mc);
	if (ret) {
		mif_err("modem_ctrl_check_offset_data() error:%d\n", ret);
		return ret;
	}

	if (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE) {
		register_pcie(ld);
		register_secure_channel(ld);
		if (mc->s51xx_pdev && mc->pcie_registered)
			set_cp_rom_boot_img(mld, DB_NORMAL);

		ret = check_cp_status(mc, 200, true);
		if (ret < 0)
			goto status_error;

		s5100_poweroff_pcie(mc, false);

		ret = check_cp_status(mc, 200, false);
		if (ret < 0)
			goto status_error;

		s5100_poweron_pcie(mc, CP_BIN_BOOT);
	} else {
		ret = check_cp_status(mc, 200, false);
		if (ret < 0)
			goto status_error;

		register_pcie(ld);
		register_secure_channel(ld);
	}

status_error:
	if (ret < 0) {
		mif_err("ERR! check_cp_status fail (err %d)\n", ret);
		if (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE)
			debug_cp_rom_boot_img(mld);
		if (cpif_wake_lock_active(mc->ws))
			cpif_wake_unlock(mc->ws);

		return ret;
	}

	mif_info("---\n");
	return 0;
}

static int complete_normal_boot(struct modem_ctl *mc)
{
	int err = 0;
	unsigned long remain;
	struct link_device *ld = get_current_link(mc->bootd);
	struct mem_link_device *mld = to_mem_link_device(ld);

	mif_info("+++\n");

	if (atomic_read(&mld->init_cmpl_cnt)) {
		mif_err("Skip reinit_completion. Already init_cmpl is done\n");
	} else {
		reinit_completion(&mc->init_cmpl);
		remain = wait_for_completion_timeout(&mc->init_cmpl, MIF_INIT_TIMEOUT);
		if (remain == 0) {
			mif_err("T-I-M-E-O-U-T\n");
			err = -EAGAIN;
			goto exit;
		} else if (mc->phone_state == STATE_CRASH_RESET) {
			mif_err("CRASH RESET\n");
			err = -EAGAIN;
			goto exit;
		}
	}

	/* Enable L1.2 after CP boot */
	s51xx_pcie_l1ss_ctrl(1);

	/* Read cp_active before enabling irq */
	mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_CP2AP_CP_ACTIVE], true);

	err = register_phone_active_interrupt(mc);
	if (err)
		mif_err("Err: register_phone_active_interrupt:%d\n", err);
	mif_enable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE]);

	err = register_cp2ap_wakeup_interrupt(mc);
	if (err)
		mif_err("Err: register_cp2ap_wakeup_interrupt:%d\n", err);
	mif_enable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP]);

	print_mc_state(mc);

	mc->device_reboot = false;

	change_modem_state(mc, STATE_ONLINE);

	mif_add_timer(&ld->cplog_timer, (10 * HZ), shmem_pr_sbdcplog);

	print_mc_state(mc);

	/* clear rmem for rst_state */
	iowrite32(0, cp_shmem_get_region(SHMEM_RST_STAT));
	mif_info("Clear SHMEM_RST_STAT: 0x%x\n", ioread32(cp_shmem_get_region(SHMEM_RST_STAT)));

	mif_info("---\n");

exit:
	atomic_set(&mld->init_cmpl_cnt, 0);
	return err;
}

#if IS_ENABLED(CONFIG_SEC_MODEM_S5400) || IS_ENABLED(CONFIG_SEC_MODEM_S5410)
static int start_normal_boot_bl1(struct modem_ctl *mc)
{
	struct link_device *ld = get_current_link(mc->bootd);
	struct mem_link_device *mld = to_mem_link_device(ld);
	int ret = 0;

	mif_info("+++\n");

	if (init_control_messages(mc))
		mif_err("Failed to initialize control messages\n");

	/* 2cp dump WA */
	if (timer_pending(&mld->crash_ack_timer))
		del_timer(&mld->crash_ack_timer);
	atomic_set(&mld->forced_cp_crash, 0);

	mif_info("Set link mode to LINK_MODE_BOOT.\n");

	if (ld->link_prepare_normal_boot)
		ld->link_prepare_normal_boot(ld, mc->bootd);

	change_modem_state(mc, STATE_BOOTING);

	mif_info("Disable phone actvie interrupt.\n");
	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE]);

	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], 1, 0);
	change_modem_state(mc, STATE_BOOTING);

	if (ld->link_start_normal_boot) {
		mif_info("link_start_normal_boot\n");
		ld->link_start_normal_boot(ld, mc->iod);
	}

	ret = modem_ctrl_check_offset_data(mc);
	if (ret) {
		mif_err("modem_ctrl_check_offset_data() error:%d\n", ret);
		return ret;
	}

	if (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE) {
		ret = register_pcie(ld);
		if (ret) {
			mif_err("register_pcie() error:%d\n", ret);
			iowrite32(0, cp_shmem_get_region(SHMEM_RST_STAT));
			return ret;
		}

		register_secure_channel(ld);

		if (mc->s51xx_pdev && mc->pcie_registered)
			set_cp_rom_boot_img(mld, DB_ROM);

		ret = check_boot_status(mc, 200, true);
		if (ret < 0)
			goto status_error;
	} else {
		mif_err("ERR! LINK_ATTR_XMIT_BTDLR_PCIE is not set\n");
		return -EFAULT;
	}

status_error:
	if (ret < 0) {
		mif_err("ERR! check_cp_status fail (err %d)\n", ret);
		if (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE)
			debug_cp_rom_boot_img(mld);
		if (cpif_wake_lock_active(mc->ws))
			cpif_wake_unlock(mc->ws);

		return ret;
	}

	mif_info("---\n");
	return 0;
}

static int start_normal_boot_bootloader(struct modem_ctl *mc)
{
	struct link_device *ld = get_current_link(mc->bootd);
	struct mem_link_device *mld = to_mem_link_device(ld);
	int ret = 0;

	mif_info("+++\n");

	if (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE) {
		if (mc->s51xx_pdev && mc->pcie_registered)
			set_cp_rom_boot_img(mld, DB_HOSTBL1);

		/* check gen1 dis-link ready from cp */
		ret = check_boot_status(mc, 200, false);
		if (ret < 0)
			goto status_error;

#if IS_ENABLED(CONFIG_SBD_BOOTLOG)
		/* gen1 bootloader uart log */
		shmem_pr_cplog(mld, 1);
#endif

		cpif_clear_boot_stage(mc);

		s5100_poweroff_pcie(mc, false);

#if IS_ENABLED(CONFIG_SBD_BOOTLOG)
		shmem_pr_cplog(mld, 4);
#endif
		/* check gen3 link up ready from cp */
		ret = check_cp_status(mc, 200, false);
		if (ret < 0)
			goto status_error;

		s5100_poweron_pcie(mc, CP_BIN_BOOT);

#if IS_ENABLED(CONFIG_SBD_BOOTLOG)
		/* gen4 bootloader uart log */
		shmem_pr_cplog(mld, 4);
#endif
		if(shmem_pr_cpstate(mc)) {
			mif_err("cpstate done, force reset !!! \n");
			return -EFAULT;
		}
	} else {
		mif_err("ERR! LINK_ATTR_XMIT_BTDLR_PCIE is not set\n");
		return -EFAULT;
	}

status_error:
	if (ret < 0) {
		mif_err("ERR! check_cp_status fail (err %d)\n", ret);
		if (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE)
			debug_cp_rom_boot_img(mld);
		if (cpif_wake_lock_active(mc->ws))
			cpif_wake_unlock(mc->ws);

		return ret;
	}

	mif_info("---\n");
	return 0;
}

static int start_partial_boot_bootloader(struct modem_ctl *mc)
{
	struct link_device *ld = get_current_link(mc->bootd);
	struct mem_link_device *mld = to_mem_link_device(ld);
	int ret = 0;

	mif_info("+++\n");

	if (ld->link_prepare_normal_boot)
		ld->link_prepare_normal_boot(ld, mc->bootd);

	change_modem_state(mc, STATE_BOOTING);

	mif_info("Disable phone actvie interrupt.\n");
	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_CP_ACTIVE]);

	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], 1, 0);
	change_modem_state(mc, STATE_BOOTING);

	if (ld->link_start_normal_boot) {
		mif_info("link_start_normal_boot\n");
		ld->link_start_normal_boot(ld, mc->iod);
	}

	ret = modem_ctrl_check_offset_data(mc);
	if (ret) {
		mif_err("modem_ctrl_check_offset_data() error:%d\n", ret);
		return ret;
	}

	if (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE) {
		ret = check_cp_status(mc, 200, false);
		if (ret < 0)
			goto status_error;

		s5100_poweron_pcie(mc, CP_BIN_BOOT);

#if IS_ENABLED(CONFIG_SBD_BOOTLOG)
		/* gen4 bootloader uart log */
		shmem_pr_cplog(mld, 4);
#endif
		shmem_pr_cpstate(mc);
	} else {
		mif_err("ERR! LINK_ATTR_XMIT_BTDLR_PCIE is not set\n");
		return -EFAULT;
	}

status_error:
	if (ret < 0) {
		mif_err("ERR! check_cp_status fail (err %d)\n", ret);
		if (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE)
			debug_cp_rom_boot_img(mld);
		if (cpif_wake_lock_active(mc->ws))
			cpif_wake_unlock(mc->ws);

		return ret;
	}

	mif_info("---\n");
	return 0;
}


#endif /* __SEC_MODEM_S5400_H__, __SEC_MODEM_S5410_H__ */

static void ap2cp_dump_noti_work(struct work_struct *ws)
{
	struct modem_ctl *mc = container_of(ws, struct modem_ctl, dump_noti_work);

	mif_info("+++\n");

	if (mc->device_reboot) {
		mif_err("skip cp crash : device is rebooting..!!!\n");
		goto exit;
	}

	print_mc_state(mc);

	if (mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_CP2AP_CP_ACTIVE], true) == 1) {
#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_GPIO_WA)
		if (atomic_inc_return(&mc->dump_toggle_issued) > 1) {
			atomic_dec(&mc->dump_toggle_issued);
			goto exit;
		}

		if (mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_DUMP_NOTI], 1, 10))
			mif_gpio_toggle_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], 50);

		atomic_dec(&mc->dump_toggle_issued);
#else
		mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_DUMP_NOTI], 1, 0);
#endif
	} else {
		mif_err("do not need to set dump_noti\n");
	}

exit:
	mif_info("---\n");
}

void s5100_send_dump_noti(struct modem_ctl *mc)
{
	queue_work(mc->dump_noti_wq, &mc->dump_noti_work);
}

static int start_dump_boot(struct modem_ctl *mc)
{
	struct link_device *ld = get_current_link(mc->bootd);
	struct mem_link_device *mld = to_mem_link_device(ld);
	int err = 0;

	mif_err("+++\n");

	/* Change phone state to CRASH_EXIT */
	change_modem_state(mc, STATE_CRASH_EXIT);

	if (!ld->link_start_dump_boot) {
		mif_err("%s: link_start_dump_boot is null\n", ld->name);
		return -EFAULT;
	}

	err = ld->link_start_dump_boot(ld, mc->bootd);
	if (err)
		return err;

	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], 1, 0);
	/* do not handle cp2ap_wakeup irq during dump process */
	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP]);

	if (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE) {
		register_pcie(ld);
		register_secure_channel(ld);
		if (mc->s51xx_pdev && mc->pcie_registered)
			set_cp_rom_boot_img(mld, DB_NORMAL);

		err = check_cp_status(mc, 200, true);
		if (err < 0)
			goto status_error;

		s5100_poweroff_pcie(mc, false);

		err = check_cp_status(mc, 200, false);
		if (err < 0)
			goto status_error;

		s5100_poweron_pcie(mc, CP_BIN_BOOT);
	} else {
		err = check_cp_status(mc, 200, false);
		if (err < 0)
			goto status_error;

		register_pcie(ld);
		register_secure_channel(ld);
	}

status_error:
	if (err < 0) {
		mif_err("ERR! check_cp_status fail (err %d)\n", err);
		if (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE)
			debug_cp_rom_boot_img(mld);
		return err;
	}

	mif_err("---\n");
	return err;
}

#if IS_ENABLED(CONFIG_SEC_MODEM_S5400) || IS_ENABLED(CONFIG_SEC_MODEM_S5410)
static int start_dump_boot_bl1(struct modem_ctl *mc)
{
	struct link_device *ld = get_current_link(mc->bootd);
	struct mem_link_device *mld = to_mem_link_device(ld);
	int err = 0;

	mif_err("+++\n");

	/* Change phone state to CRASH_EXIT */
	change_modem_state(mc, STATE_CRASH_EXIT);

	if (!ld->link_start_dump_boot) {
		mif_err("%s: link_start_dump_boot is null\n", ld->name);
		return -EFAULT;
	}

	err = ld->link_start_dump_boot(ld, mc->bootd);
	if (err)
		return err;

	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], 1, 0);
	/* do not handle cp2ap_wakeup irq during dump process */
	mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP]);

	if (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE) {
		register_pcie(ld);
		register_secure_channel(ld);
		if (mc->s51xx_pdev && mc->pcie_registered)
			set_cp_rom_boot_img(mld, DB_ROM);

		err = check_boot_status(mc, 200, true);
		if (err < 0)
			goto status_error;
	} else {
		mif_err("ERR! LINK_ATTR_XMIT_BTDLR_PCIE is not set\n");
		return -EFAULT;
	}

status_error:
	if (err < 0) {
		mif_err("ERR! check_cp_status fail (err %d)\n", err);
		if (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE)
			debug_cp_rom_boot_img(mld);
		return err;
	}

	mif_err("---\n");
	return err;
}

static int start_dump_boot_bootloader(struct modem_ctl *mc)
{
	struct link_device *ld = get_current_link(mc->bootd);
	struct mem_link_device *mld = to_mem_link_device(ld);
	int err = 0;
#if !IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	int val;
#endif

	mif_err("+++\n");

	if (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE) {
		if (mc->s51xx_pdev && mc->pcie_registered)
			set_cp_rom_boot_img(mld, DB_HOSTBL1);

		/* check gen1 dis-link ready from cp */
		err = check_boot_status(mc, 200, false);
		if (err < 0)
			goto status_error;

#if IS_ENABLED(CONFIG_SBD_BOOTLOG)
		/* gen1 bootloader uart log */
		shmem_pr_cplog(mld, 1);
#endif
		cpif_clear_boot_stage(mc);

		s5100_poweroff_pcie(mc, false);

		/* check gen3 link up ready from cp */
		err = check_cp_status(mc, 200, false);
		if (err < 0)
			goto status_error;

		s5100_poweron_pcie(mc, CP_BIN_BOOT);

#if IS_ENABLED(CONFIG_SBD_BOOTLOG)
		/* gen4 bootloader uart log */
		shmem_pr_cplog(mld, 4);
#endif
		shmem_pr_cpstate(mc);
	} else {
		mif_err("ERR! LINK_ATTR_XMIT_BTDLR_PCIE is not set\n");
		return -EFAULT;
	}

status_error:
	if (err < 0) {
		mif_err("ERR! check_cp_status fail (err %d)\n", err);
		if (mld->attrs & LINK_ATTR_XMIT_BTDLR_PCIE)
			debug_cp_rom_boot_img(mld);
		return err;
	}

	mif_err("---\n");
	return err;
}
#endif /* __SEC_MODEM_S5400_H__, __SEC_MODEM_S5410_H__ */

static int s5100_poweroff_pcie(struct modem_ctl *mc, bool force_off)
{
	struct link_device *ld = get_current_link(mc->iod);
	struct mem_link_device *mld = to_mem_link_device(ld);
	bool force_crash = false;
	bool in_pcie_recovery = false;
	unsigned long flags;

	mutex_lock(&mc->pcie_onoff_lock);
	mutex_lock(&mc->pcie_check_lock);
	mif_info("+++\n");

	if (!mc->pcie_powered_on &&
			(s51xx_check_pcie_link_status(mc->pcie_ch_num) == 0)) {
		mif_err("skip pci power off : already powered off\n");
		goto exit;
	}

	/* CP reads Tx RP (or tail) after CP2AP_WAKEUP = 1.
	 * skip pci power off if CP2AP_WAKEUP = 1 or Tx pending.
	 */
	if (!force_off) {
		spin_lock_irqsave(&mc->pcie_tx_lock, flags);
		/* wait Tx done if it is running */
		spin_unlock_irqrestore(&mc->pcie_tx_lock, flags);
		if (check_mem_link_tx_pending(mld) ||
			mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_CP2AP_WAKEUP], true) == 1) {
			mif_err("skip pci power off : condition not met\n");
			goto exit;
		}
	}

	set_pcie_msi_int(ld, false);

	if (mc->device_reboot) {
		mif_err("skip pci power off : device is rebooting..!!!\n");
		goto exit;
	}

	/* recovery status is not valid after PCI link down requests from CP */
	if (mc->pcie_linkdown_retry_cnt > 0) {
		mif_info("clear linkdown_retry_cnt(%d)..!!!\n", mc->pcie_linkdown_retry_cnt);
		mc->pcie_linkdown_retry_cnt = 0;
	}

	if (mc->pcie_cto_retry_cnt > 0) {
		mif_info("clear cto_retry_cnt(%d)..!!!\n", mc->pcie_cto_retry_cnt);
		mc->pcie_cto_retry_cnt = 0;
	}
	if (exynos_pcie_rc_get_sudden_linkdown_state(mc->pcie_ch_num)) {
		exynos_pcie_rc_set_sudden_linkdown_state(mc->pcie_ch_num, false);
		in_pcie_recovery = true;
	}

	if (exynos_pcie_rc_get_cpl_timeout_state(mc->pcie_ch_num)) {
		exynos_pcie_rc_set_cpl_timeout_state(mc->pcie_ch_num, false);
		in_pcie_recovery = true;
	}

	mc->pcie_powered_on = false;

	if (mc->s51xx_pdev != NULL &&
			(mc->phone_state == STATE_ONLINE || mc->phone_state == STATE_BOOTING) &&
			s51xx_check_pcie_link_status(mc->pcie_ch_num)) {
		mif_info("save s5100_status - phone_state:%d\n",
				mc->phone_state);
		s51xx_pcie_save_state(mc->s51xx_pdev);
	} else
		mif_info("ignore save_s5100_status - phone_state:%d\n",
				mc->phone_state);

	if (!force_off) {
		if (mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_CP2AP_WAKEUP], true) == 1) {
			if (mc->s51xx_pdev != NULL && (mc->phone_state == STATE_ONLINE ||
						mc->phone_state == STATE_BOOTING)) {
				mif_info("restore s5100_status - phone_state:%d\n",
						mc->phone_state);
				s51xx_pcie_restore_state(mc->s51xx_pdev, mc->l1ss_en);
			}
			mc->pcie_powered_on = true;
			set_pcie_msi_int(ld, true);
			mif_info("skip pcie power off : CP2AP_WAKEUP High\n");
			goto exit;
		}
	}

	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_WAKEUP], 0, 0);
	print_mc_state(mc);

	exynos_pcie_host_v1_poweroff(mc->pcie_ch_num);

	if (cpif_wake_lock_active(mc->ws))
		cpif_wake_unlock(mc->ws);

exit:
	mif_info("---\n");
	mutex_unlock(&mc->pcie_check_lock);
	mutex_unlock(&mc->pcie_onoff_lock);

	spin_lock_irqsave(&mc->pcie_tx_lock, flags);
	if (in_pcie_recovery && !mc->reserve_doorbell_int && check_mem_link_tx_pending(mld))
		mc->reserve_doorbell_int = true;

	if ((mc->s51xx_pdev != NULL) && !mc->device_reboot && mc->reserve_doorbell_int) {
		mif_info("DBG: doorbell_reserved = %d\n", mc->reserve_doorbell_int);
		if (mc->pcie_powered_on) {
			mc->reserve_doorbell_int = false;
			if (s51xx_pcie_send_doorbell_int(mc->s51xx_pdev,
						mld->intval_ap2cp_msg) != 0)
				force_crash = true;
		} else
			s5100_try_gpio_cp_wakeup(mc);
	}
	spin_unlock_irqrestore(&mc->pcie_tx_lock, flags);

	if (unlikely(force_crash))
		modem_force_crash_exit(mc);

	return 0;
}

int s5100_poweron_pcie(struct modem_ctl *mc, enum cp_bin_state cp_state)
{
	struct link_device *ld;
	struct mem_link_device *mld;
	bool force_crash = false;
	unsigned long flags;
	int ret = 0;
	int pcie_speed;

	if (mc == NULL) {
		mif_err("Skip pci power on : mc is NULL\n");
		return 0;
	}

	pcie_speed = mc->pcie_speed;
	ld = get_current_link(mc->iod);
	mld = to_mem_link_device(ld);

	if (mc->phone_state == STATE_OFFLINE) {
		mif_err("Skip pci power on : phone_state is OFFLINE\n");
		return 0;
	}

	mutex_lock(&mc->pcie_onoff_lock);
	mutex_lock(&mc->pcie_check_lock);
	mif_info("+++\n");
	if (mc->pcie_powered_on &&
			(s51xx_check_pcie_link_status(mc->pcie_ch_num) != 0)) {
		mif_err("skip pci power on : already powered on\n");
		goto exit;
	}

	if (cp_state != CP_BIN_ROM &&
	    mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_CP2AP_WAKEUP], true) == 0) {
		mif_err("skip pci power on : condition not met\n");
		goto exit;
	}

	if (mc->device_reboot) {
		mif_err("skip pci power on : device is rebooting..!!!\n");
		goto exit;
	}

	if (!cpif_wake_lock_active(mc->ws))
		cpif_wake_lock(mc->ws);

	if (cp_state != CP_BIN_ROM && !mc->in_recovery)
		mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_WAKEUP], 1, 5);
	else
		mif_err("skip GPIO_AP2CP_WAKEUP, in recovery\n");
	print_mc_state(mc);

	spin_lock_irqsave(&mc->pcie_tx_lock, flags);
	/* wait Tx done if it is running */
	spin_unlock_irqrestore(&mc->pcie_tx_lock, flags);

	if (exynos_pcie_rc_get_sudden_linkdown_state(mc->pcie_ch_num))
		exynos_pcie_set_ready_cto_recovery(mc->pcie_ch_num);
	if (exynos_pcie_rc_get_cpl_timeout_state(mc->pcie_ch_num))
		exynos_pcie_set_ready_cto_recovery(mc->pcie_ch_num);


	if (cp_state == CP_BIN_ROM) {
		pcie_speed = 1;
		mc->l1ss_en = 0;
	} else if (cp_state == CP_BIN_BOOT) {
#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
		pcie_speed = 4;
#else
		pcie_speed = 3;
#endif
		mc->l1ss_en = 0;
	} else if (cp_state == CP_BIN_MAIN) {
		/* PCIe Gen4 link up in advance to reduce Gen4 EQ latency on high TP */
		/* pcie_speed = mc->pcie_speed; */
		pcie_speed = 4;
		mc->l1ss_en = 1;
	} else
		mif_err("ERR: undefined cp_bin_state: %d\n", cp_state);

	ret = exynos_pcie_rc_poweron_speed(mc->pcie_ch_num, pcie_speed);
	if (ret) {
		mif_err("exynos_pcie_host_v1_poweron() error:%d\n", ret);
		goto exit;
	}

#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	if (cp_state == CP_BIN_MAIN) {
		ret = exynos_pcie_rc_lane_change(mc->pcie_ch_num, mc->pcie_lane);
		if (ret) {
			mif_err("exynos_pcie_rc_lane_change to %d error:%d\n",
				mc->pcie_lane, ret);
			goto exit;
		}

		ret = exynos_pcie_rc_speed_change(mc->pcie_ch_num, mc->pcie_speed);
		if (ret) {
			mif_err("exynos_pcie_rc_speed_change to %d error:%d\n",
				mc->pcie_speed, ret);
			goto exit;
		}
	}
#endif

	mc->pcie_powered_on = true;
	mc->in_recovery = 0;

	if (mc->s51xx_pdev != NULL) {
		s51xx_pcie_restore_state(mc->s51xx_pdev, mc->l1ss_en);

		/* DBG: check MSI sfr setting values */
		print_msi_register(mc->s51xx_pdev);
	} else {
		mif_err("DBG: MSI sfr not set up, yet(s5100_pdev is NULL)");
	}

	set_pcie_msi_int(ld, true);

	if ((mc->s51xx_pdev != NULL) && mc->pcie_registered && (mc->phone_state != STATE_CRASH_EXIT)) {
		/* DBG */
		mif_info("DBG: doorbell: pcie_registered = %d\n", mc->pcie_registered);
		if (s51xx_pcie_send_doorbell_int(mc->s51xx_pdev,
						 mld->intval_ap2cp_pcie_link_ack) != 0) {
			/* DBG */
			mif_err("DBG: s5100pcie_send_doorbell_int() func. is failed !!!\n");
#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
			mc->is_pcie_crash = true;
#endif
			modem_force_crash_exit(mc);
		}
	}

#if IS_ENABLED(CONFIG_SUSPEND_DURING_VOICE_CALL)
	if (mc->pcie_voice_call_on && (mc->phone_state != STATE_CRASH_EXIT)) {
		if (cpif_wake_lock_active(mc->ws))
			cpif_wake_unlock(mc->ws);

		mif_info("wakelock active = %d, voice status = %d\n",
			cpif_wake_lock_active(mc->ws), mc->pcie_voice_call_on);
	}
#endif

exit:
	mif_info("---\n");
	mutex_unlock(&mc->pcie_check_lock);
	mutex_unlock(&mc->pcie_onoff_lock);

	spin_lock_irqsave(&mc->pcie_tx_lock, flags);
	if ((mc->s51xx_pdev != NULL) && mc->pcie_powered_on && mc->reserve_doorbell_int) {
		mif_info("DBG: doorbell: doorbell_reserved = %d\n", mc->reserve_doorbell_int);
		if (cp_state == CP_BIN_MAIN) {
			mc->reserve_doorbell_int = false;
			if (mc->phone_state != STATE_CRASH_EXIT) {
				mif_info("DBG: doorbell: intval_ap2cp_msg 0x%x\n", mld->intval_ap2cp_msg);
				if (s51xx_pcie_send_doorbell_int(mc->s51xx_pdev, mld->intval_ap2cp_msg) != 0)
					force_crash = true;
			} else {
				mif_info("DBG: doorbell: do not send reserved doorbell\n");
			}
		} else {
			mif_info("DBG: doorbell: do not send reserved doorbell, cp_bin:%d\n", cp_state);
		}
	}
	spin_unlock_irqrestore(&mc->pcie_tx_lock, flags);

	if (unlikely(force_crash)) {
#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
		mc->is_pcie_crash = true;
#endif
		modem_force_crash_exit(mc);
	}

	return ret;
}

void s5100_set_pcie_irq_affinity(struct modem_ctl *mc)
{
	struct link_device *ld = get_current_link(mc->iod);
	struct mem_link_device *mld = to_mem_link_device(ld);
#if IS_ENABLED(CONFIG_CP_PKTPROC)
	struct pktproc_adaptor *ppa = &mld->pktproc;
	unsigned int num_queue = 1;
	unsigned int i;

	if (ppa->use_exclusive_irq)
		num_queue = ppa->num_queue;

	for (i = 0; i < num_queue; i++) {
		if (!ppa->q[i]->irq)
			continue;

		mif_info("set irq%d to cpu%d\n", ppa->q[i]->irq, mld->msi_irq_q_cpu[i]);
		irq_set_affinity_hint(ppa->q[i]->irq, cpumask_of(mld->msi_irq_q_cpu[i]));
	}
#endif

	if (mld->msi_irq_base) {
		mif_info("set msi irq%d to cpu%d\n", mld->msi_irq_base, mld->msi_irq_base_cpu);
		irq_set_affinity_hint(mld->msi_irq_base, cpumask_of(mld->msi_irq_base_cpu));
	}
}

int s5100_set_outbound_atu(struct modem_ctl *mc, struct cp_btl *btl, loff_t *pos, u32 map_size)
{
	int ret = 0;
	u32 atu_grp = (*pos) / map_size;

	if (atu_grp != btl->last_pcie_atu_grp) {
		ret = exynos_pcie_rc_set_outbound_atu(
			mc->pcie_ch_num, btl->mem.cp_p_base, (atu_grp * map_size), map_size);
		btl->last_pcie_atu_grp = atu_grp;
	}

	return ret;
}

static int suspend_cp(struct modem_ctl *mc)
{
	if (!mc)
		return 0;

	do {
#if IS_ENABLED(CONFIG_SUSPEND_DURING_VOICE_CALL)
		if (mc->pcie_voice_call_on)
			break;
#endif

		if (mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_CP2AP_WAKEUP], true) == 1) {
			mif_err("abort suspend\n");
			return -EBUSY;
		}
	} while (0);

	modem_ctrl_set_kerneltime(mc);
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], 0, 0);
	mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], true);

	return 0;
}

static int resume_cp(struct modem_ctl *mc)
{
	if (!mc)
		return 0;

	s5100_set_pcie_irq_affinity(mc);

	modem_ctrl_set_kerneltime(mc);
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], 1, 0);
	mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE], true);

	return 0;
}

static int check_rfboard_disconnect(struct modem_ctl *mc)
{
	struct platform_device *pdev = to_platform_device(mc->dev);
	struct device_node *np = pdev->dev.of_node;
	struct pinctrl *pinctrl;
	int gpio_num, gpio_val = -1;

	gpio_num = of_get_named_gpio(np, "gpio_debug_rf_sub_bd_det_n", 0);
	if (!gpio_is_valid(gpio_num)) {
		mif_err("Invalid gpio number:%d\n", gpio_num);
		return -EINVAL;
	}

	/* set DEBUG_RF_SUB_BD_DET_N gpio to wanted property */
	pinctrl = devm_pinctrl_get_select(&pdev->dev, "rf-sub-bd-det-set-gpio");
	if (IS_ERR(pinctrl)) {
		mif_err("failed to set of rf sub board detect\n");
		return -EINVAL;
	}

	gpio_val = gpio_get_value(gpio_num);

	mif_info("RF sub board is %s, gpio_val:%d\n",
		gpio_val ? "disconnected" : "connected", gpio_val);

	/* reset DEBUG_RF_SUB_BD_DET_N gpio to default property */
	pinctrl= devm_pinctrl_get_select(&pdev->dev, "rf-sub-bd-det-reset-gpio");
	if (IS_ERR(pinctrl)) {
		mif_err("failed to reset of rf sub board detect\n");
		return -EINVAL;
	}

	return gpio_val;
}

static int set_cp_status_reset(struct modem_ctl *mc)
{
	change_modem_state(mc, STATE_RESET);

	return 0;
}

static int s5100_pm_notifier(struct notifier_block *notifier,
				       unsigned long pm_event, void *v)
{
	struct modem_ctl *mc;
	unsigned long flags;
	int gpio_val;

	mc = container_of(notifier, struct modem_ctl, pm_notifier);

	switch (pm_event) {
	case PM_SUSPEND_PREPARE:
		mif_info("Suspend prepare\n");

		spin_lock_irqsave(&mc->pcie_pm_lock, flags);
		mc->pcie_pm_suspended = true;
		mif_disable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP]);

		if (mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP].registered)
			enable_irq_wake(mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP].num);

		spin_unlock_irqrestore(&mc->pcie_pm_lock, flags);
		break;
	case PM_POST_SUSPEND:
		mif_info("Resume done\n");

		spin_lock_irqsave(&mc->pcie_pm_lock, flags);

		if (mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP].registered)
			disable_irq_wake(mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP].num);

		mc->pcie_pm_suspended = false;
		if (mc->pcie_pm_resume_wait) {
			mc->pcie_pm_resume_wait = false;
			gpio_val = mc->pcie_pm_resume_gpio_val;

			mif_err("cp2ap_wakeup work resume. gpio_val : %d\n", gpio_val);

			mc->apwake_irq_chip->irq_set_type(
				irq_get_irq_data(mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP].num),
				(gpio_val == 1 ? IRQF_TRIGGER_LOW : IRQF_TRIGGER_HIGH));
			mif_enable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP]);

			queue_work_on(RUNTIME_PM_AFFINITY_CORE, mc->wakeup_wq,
				(gpio_val == 1 ? &mc->wakeup_work : &mc->suspend_work));
		} else {
			if (mc->phone_state == STATE_ONLINE)
				mif_enable_irq(&mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP]);
			else
				mif_err("skip enable irq for cp2ap_wakeup, modem_state: %d\n",
						mc->phone_state);
		}
		spin_unlock_irqrestore(&mc->pcie_pm_lock, flags);
		break;
	default:
		mif_info("pm_event %lu\n", pm_event);
		break;
	}

	return NOTIFY_OK;
}

int s5100_try_gpio_cp_wakeup(struct modem_ctl *mc)
{
	if ((mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_AP2CP_WAKEUP], true) == 0) &&
	    (mif_gpio_get_value(&mc->cp_gpio[CP_GPIO_CP2AP_WAKEUP], true) == 0) &&
	    (s51xx_check_pcie_link_status(mc->pcie_ch_num) == 0)) {
		mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_WAKEUP], 1, 0);
		return 0;
	}
	return -EPERM;
}

static void s5100_get_ops(struct modem_ctl *mc)
{
	mc->ops.power_on = power_on_cp;
	mc->ops.power_off = power_off_cp;
	mc->ops.power_shutdown = power_shutdown_cp;
	mc->ops.power_reset = NULL;
	mc->ops.power_reset_dump = power_reset_dump_cp;
	mc->ops.power_reset_partial = power_reset_partial_cp;

	mc->ops.start_normal_boot = start_normal_boot;
	mc->ops.complete_normal_boot = complete_normal_boot;
#if IS_ENABLED(CONFIG_SEC_MODEM_S5400) || IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	mc->ops.start_normal_boot_bl1 = start_normal_boot_bl1;
	mc->ops.start_normal_boot_bootloader = start_normal_boot_bootloader;
	mc->ops.start_partial_boot_bootloader = start_partial_boot_bootloader;
	mc->ops.start_dump_boot_bl1 = start_dump_boot_bl1;
	mc->ops.start_dump_boot_bootloader = start_dump_boot_bootloader;
	mc->ops.set_cp_status_reset = set_cp_status_reset;
#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	mc->ops.start_secure_channel = start_secure_channel;
#endif
#endif

	mc->ops.start_dump_boot = start_dump_boot;

	mc->ops.suspend = suspend_cp;
	mc->ops.resume = resume_cp;

	mc->ops.check_rfboard_disconnect = check_rfboard_disconnect;
}

static int s5100_get_pdata(struct modem_ctl *mc, struct modem_data *pdata)
{
	struct platform_device *pdev = to_platform_device(mc->dev);
	struct device_node *np = pdev->dev.of_node;
	unsigned int i;

	/* label */
#if !IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	mc->cp_gpio[CP_GPIO_AP2CP_CP_PWR].label = "AP2CP_CP_PWR";
	mc->cp_gpio[CP_GPIO_AP2CP_NRESET].label = "AP2CP_NRESET";
#endif
	mc->cp_gpio[CP_GPIO_AP2CP_WAKEUP].label = "AP2CP_WAKEUP";
	mc->cp_gpio[CP_GPIO_AP2CP_DUMP_NOTI].label = "AP2CP_DUMP_NOTI";
	mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE].label = "AP2CP_AP_ACTIVE";
#if !IS_ENABLED(CONFIG_SEC_MODEM_S5410)
#if !IS_ENABLED(CONFIG_CP_WRESET_WA)
	mc->cp_gpio[CP_GPIO_AP2CP_CP_WRST_N].label = "AP2CP_CP_WRST_N";
#endif
#endif
	mc->cp_gpio[CP_GPIO_CP2AP_PS_HOLD].label = "CP2AP_PS_HOLD";
	mc->cp_gpio[CP_GPIO_CP2AP_WAKEUP].label = "CP2AP_WAKEUP";
	mc->cp_gpio[CP_GPIO_CP2AP_CP_ACTIVE].label = "CP2AP_CP_ACTIVE";
#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET].label = "AP2CP_PARTIAL_RESET";
#endif

	/* node name */
#if !IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	mc->cp_gpio[CP_GPIO_AP2CP_CP_PWR].node_name = "gpio_ap2cp_cp_pwr_on";
	mc->cp_gpio[CP_GPIO_AP2CP_NRESET].node_name = "gpio_ap2cp_nreset_n";
#endif
	mc->cp_gpio[CP_GPIO_AP2CP_WAKEUP].node_name = "gpio_ap2cp_wake_up";
	mc->cp_gpio[CP_GPIO_AP2CP_DUMP_NOTI].node_name = "gpio_ap2cp_dump_noti";
	mc->cp_gpio[CP_GPIO_AP2CP_AP_ACTIVE].node_name = "gpio_ap2cp_pda_active";
#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET].node_name = "gpio_ap2cp_partial_reset";
#endif

#if !IS_ENABLED(CONFIG_SEC_MODEM_S5410)
#if !IS_ENABLED(CONFIG_CP_WRESET_WA)
	mc->cp_gpio[CP_GPIO_AP2CP_CP_WRST_N].node_name = "gpio_ap2cp_cp_wrst_n";
#endif
#endif
	mc->cp_gpio[CP_GPIO_CP2AP_PS_HOLD].node_name = "gpio_cp2ap_cp_ps_hold";
	mc->cp_gpio[CP_GPIO_CP2AP_WAKEUP].node_name = "gpio_cp2ap_wake_up";
	mc->cp_gpio[CP_GPIO_CP2AP_CP_ACTIVE].node_name = "gpio_cp2ap_phone_active";

#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	/* Get PMU reg for cp power control */
	mif_dt_read_u32(np, "pmu_reg_vgpio_0_tx_mon_offset", mc->pmu_reg_vgpio_0_tx_mon_offset);
	mif_dt_read_u32(np, "pmu_ap2cp_vgpio_0_tx_mon_bit", mc->pmu_ap2cp_vgpio_0_tx_mon_bit);
	mif_dt_read_u32(np, "pmu_reg_v_pwren_2_offset", mc->pmu_reg_v_pwren_2_offset);
	mif_dt_read_u32(np, "pmu_ap2cp_int_cp_bit", mc->pmu_ap2cp_int_cp_bit);
	mif_dt_read_u32(np, "pmu_reg_v_pwren_offset", mc->pmu_reg_v_pwren_offset);
	mif_dt_read_u32(np, "pmu_ap2cp_cp_bit", mc->pmu_ap2cp_cp_bit);
	mif_dt_read_u32(np, "pmu_ap2cp_mif_cp_bit", mc->pmu_ap2cp_mif_cp_bit);
	mif_dt_read_u32(np, "pmu_reg_system_out_offset", mc->pmu_reg_system_out_offset);
	mif_dt_read_u32(np, "pmu_ap2cp_cp_wrst_n_bit", mc->pmu_ap2cp_cp_wrst_n_bit);
	mif_dt_read_u32(np, "pmu_ap2cp_cp_rst_n_bit", mc->pmu_ap2cp_cp_rst_n_bit);
	mif_dt_read_u32(np, "pmu_reg_system2_int_in_offset", mc->pmu_reg_system2_int_in_offset);
	mif_dt_read_u32(np, "pmu_clk_req_cp_r_bit", mc->pmu_clk_req_cp_r_bit);
	mif_dt_read_u32(np, "pmu_clk_req_cp_f_bit", mc->pmu_clk_req_cp_f_bit);

	mif_dt_read_u32(np, "secure_cp2ap_bootstage_offset", mc->secure_cp2ap_bootstage_offset);
	mif_dt_read_u32(np, "secure_cp2ap_msg_size_addr_offset", mc->secure_cp2ap_msg_size_addr_offset);
	mif_dt_read_u32(np, "secure_cp2ap_msg_base_addr_offset", mc->secure_cp2ap_msg_base_addr_offset);

	mif_dt_read_u32(np, "secure_ap2cp_bootstage_offset", mc->secure_ap2cp_bootstage_offset);
	mif_dt_read_u32(np, "secure_ap2cp_msg_size_addr_offset", mc->secure_ap2cp_msg_size_addr_offset);
	mif_dt_read_u32(np, "secure_ap2cp_msg_base_addr_offset", mc->secure_ap2cp_msg_base_addr_offset);

	/* Sysreg alive */
	mif_dt_read_u32(np, "sysreg_vgpio_tx_r0_offset", mc->sysreg_vgpio_tx_r0_offset);

	mc->sysreg = syscon_regmap_lookup_by_phandle(np,
			"samsung,sysreg-phandle");
	/* Check definitions to access SYSREG in DT*/
	if (IS_ERR(mc->sysreg)) {
		mif_err("Failed to get regmap of SYSREG\n");
		return PTR_ERR(mc->sysreg);
	}

#endif
	/* irq */
	mc->cp_gpio[CP_GPIO_CP2AP_WAKEUP].irq_type = CP_GPIO_IRQ_CP2AP_WAKEUP;
	mc->cp_gpio[CP_GPIO_CP2AP_CP_ACTIVE].irq_type = CP_GPIO_IRQ_CP2AP_CP_ACTIVE;

	/* gpio */
	for (i = 0; i < CP_GPIO_MAX; i++) {
		mc->cp_gpio[i].num =
			of_get_named_gpio(np, mc->cp_gpio[i].node_name, 0);

		if (!gpio_is_valid(mc->cp_gpio[i].num)) {
			mif_err("cp_gpio[%d], gpio is invalid!!!\n", i);
			continue;
		}

		mc->cp_gpio[i].valid = true;

		gpio_request(mc->cp_gpio[i].num, mc->cp_gpio[i].label);
		if (!strncmp(mc->cp_gpio[i].label, "AP2CP", 5))
			gpio_direction_output(mc->cp_gpio[i].num, 0);
		else
			gpio_direction_input(mc->cp_gpio[i].num);

		if (mc->cp_gpio[i].irq_type != CP_GPIO_IRQ_NONE) {
			mc->cp_gpio_irq[mc->cp_gpio[i].irq_type].num =
				gpio_to_irq(mc->cp_gpio[i].num);
		}
	}

	/* validate */
	for (i = 0; i < CP_GPIO_MAX; i++) {
		if (!mc->cp_gpio[i].valid) {
			mif_err("cp_gpio[%d], Missing some of GPIOs\n", i);
			return -EINVAL;
		}
	}

	/* Get PCIe Channel Number */
	mif_dt_read_u32(np, "pci_ch_num", mc->pcie_ch_num);
	mif_info("PCIe Channel Number:%d\n", mc->pcie_ch_num);
	mif_dt_read_u32(np, "pcie_speed", mc->pcie_speed);
	mif_dt_read_u32(np, "pcie_lane", mc->pcie_lane);

	mc->sbi_crash_type_mask = pdata->sbi_crash_type_mask;
	mc->sbi_crash_type_pos = pdata->sbi_crash_type_pos;

	mc->sbi_tx_flowctl_mask = pdata->sbi_tx_flowctl_mask;
	mc->sbi_tx_flowctl_pos = pdata->sbi_tx_flowctl_pos;

	mc->sbi_ds_det_mask = pdata->sbi_ds_det_mask;
	mc->sbi_ds_det_pos = pdata->sbi_ds_det_pos;

	/* PCIe lane margin test mode */
	mif_dt_read_u32(np, "testmode_offset", mc->testmode_offset);

	return 0;
}

#if IS_ENABLED(CONFIG_SUSPEND_DURING_VOICE_CALL)
static int s5100_abox_call_state_notifier(struct notifier_block *nb,
		unsigned long action, void *nb_data)
{
	struct modem_ctl *mc = container_of(nb, struct modem_ctl, abox_call_state_nb);

	mif_info("call event = %lu\n", action);

	switch (action) {
	case ABOX_CALL_EVENT_OFF:
		mc->pcie_voice_call_on = false;
		queue_work_on(RUNTIME_PM_AFFINITY_CORE, mc->wakeup_wq,
			&mc->call_off_work);
		break;
	case ABOX_CALL_EVENT_ON:
		mc->pcie_voice_call_on = true;
		queue_work_on(RUNTIME_PM_AFFINITY_CORE, mc->wakeup_wq,
			&mc->call_on_work);
		break;
	default:
		mif_err("undefined call event = %lu\n", action);
		break;
	}

	return NOTIFY_DONE;
}
#endif

int s5100_init_modemctl_device(struct modem_ctl *mc, struct modem_data *pdata)
{
	int ret = 0;
	struct platform_device *pdev = to_platform_device(mc->dev);

	mif_err("+++\n");

	s5100_get_ops(mc);
	if (s5100_get_pdata(mc, pdata)) {
		mif_err("DT error: failed to parse\n");
		return -EINVAL;
	}
	dev_set_drvdata(mc->dev, mc);

	mc->ws = cpif_wake_lock_register(&pdev->dev, "s5100_wake_lock");
	if (mc->ws == NULL) {
		mif_err("s5100_wake_lock: wakeup_source_register fail\n");
		return -EINVAL;
	}
	mutex_init(&mc->pcie_onoff_lock);
	mutex_init(&mc->pcie_check_lock);
	spin_lock_init(&mc->pcie_tx_lock);
	spin_lock_init(&mc->pcie_pm_lock);
#if IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_GPIO_WA)
	atomic_set(&mc->dump_toggle_issued, 0);
#endif

	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_PARTIAL_RESET], 1, 0);

#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	spin_lock_init(&mc->spmi_lock);

	if (check_wdtreset())
		mif_info("skip RESET_N, now is wdtreset reboot state !!!\n");
	else
		cpif_pwr_set_value(mc, CP_PWR_RESET_N, 0, 0);
#else
	mif_gpio_set_value(&mc->cp_gpio[CP_GPIO_AP2CP_NRESET], 0, 0);
#endif

	mif_info("Register GPIO interrupts\n");
	mc->apwake_irq_chip = irq_get_chip(mc->cp_gpio_irq[CP_GPIO_IRQ_CP2AP_WAKEUP].num);
	if (mc->apwake_irq_chip == NULL) {
		mif_err("Can't get irq_chip structure!!!!\n");
		return -EINVAL;
	}

	mc->wakeup_wq = create_singlethread_workqueue("cp2ap_wakeup_wq");
	if (!mc->wakeup_wq) {
		mif_err("%s: ERR! fail to create wakeup_wq\n", mc->name);
		return -EINVAL;
	}
	INIT_WORK(&mc->wakeup_work, cp2ap_wakeup_work);
	INIT_WORK(&mc->suspend_work, cp2ap_suspend_work);

	mc->dump_noti_wq = create_singlethread_workqueue("dump_noti_wq");
	if (!mc->dump_noti_wq) {
		mif_err("%s: ERR! fail to create crash_wq\n", mc->name);
		return -EINVAL;
	}
	INIT_WORK(&mc->dump_noti_work, ap2cp_dump_noti_work);

	mc->reboot_nb.notifier_call = s5100_reboot_handler;
	register_reboot_notifier(&mc->reboot_nb);

	/* Register PM notifier_call */
	mc->pm_notifier.notifier_call = s5100_pm_notifier;
	ret = register_pm_notifier(&mc->pm_notifier);
	if (ret) {
		mif_err("failed to register PM notifier_call\n");
		return ret;
	}

#if IS_ENABLED(CONFIG_SUSPEND_DURING_VOICE_CALL)
	INIT_WORK(&mc->call_on_work, voice_call_on_work);
	INIT_WORK(&mc->call_off_work, voice_call_off_work);

	mc->abox_call_state_nb.notifier_call = s5100_abox_call_state_notifier;
	register_abox_call_event_notifier(&mc->abox_call_state_nb);
#endif

#if IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	mc->key_provisioning_wq = create_singlethread_workqueue("key_provisioning_wq");
	if (!mc->key_provisioning_wq) {
		mif_err("%s: ERR! fail to create key_provisioning_wq\n", mc->name);
		return -EINVAL;
	}
	INIT_WORK(&mc->key_provisioning_work, key_provisioning_work);
#endif

#if IS_ENABLED(CONFIG_EXYNOS_PM_QOS) && IS_ENABLED(CONFIG_SEC_MODEM_S5410)
	exynos_pm_qos_add_request(&mc->qos_req_mif_max,
		PM_QOS_BUS_THROUGHPUT, 0);
	exynos_pm_qos_add_request(&mc->qos_req_int_max,
		PM_QOS_DEVICE_THROUGHPUT, 0);
#endif
	if (sysfs_create_group(&pdev->dev.kobj, &sim_group))
		mif_err("failed to create sysfs node related sim\n");

	if (sysfs_create_group(&pdev->dev.kobj, &modem_ctrl_group))
		mif_err("failed to create sysfs node related modem_ctrl\n");

	mif_err("---\n");

	return 0;
}

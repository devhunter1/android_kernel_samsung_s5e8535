/*
 * Samsung Exynos SoC series NPU driver
 *
 * Copyright (c) 2022 Samsung Electronics Co., Ltd.
 *              http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/of_irq.h>
#include <linux/printk.h>
#include <linux/delay.h>

#include "npu-device.h"
#include "npu-system.h"
#include "npu-util-regs.h"
#include "npu-afm.h"
#include "npu-afm-debug.h"
#include "npu-hw-device.h"
#include "npu-scheduler.h"
#include "dsp-dhcp.h"
#include "include/soc/npu-soc.h"

#if IS_ENABLED(CONFIG_SOC_S5E9965)
static char *npu_afm_ip_name[] = {
	"NPU",
	NPUSP_NAME,
	NPUCON_NAME,
};
const u32 (*NPU_AFM_FREQ_LEVEL)[3];
#elif IS_ENABLED(CONFIG_SOC_S5E9955)
static char *npu_afm_ip_name[] = {
	NPUSP_NAME,
	NPUCON_NAME,
	"NPU",
};
const u32 (*NPU_AFM_FREQ_LEVEL)[3];
#else
static char *npu_afm_ip_name[] = {
	NPUCON_NAME,
	"NPU",
};
const u32 (*NPU_AFM_FREQ_LEVEL)[2];
#endif

const char (*NPU_AFM_MODULE_ENABLE)[15];
const char (*NPU_AFM_MODULE_DISABLE)[15];
const char (*NPU_AFM_CMD_ITR)[NPU_AFM_CMD_ITR_END][16];
const char (*NPU_AFM_CMD_TDC)[NPU_AFM_CMD_TDC_END][16];

ssize_t NPU_AFM_FREQ_LEVEL_LEN;
ssize_t NPU_AFM_MODULE_ENABLE_LEN;
ssize_t NPU_AFM_MODULE_DISABLE_LEN;

static inline u32 __get_freq_of_ip(u32 level, const char *ip) {
	for (int i = 0; i < ARRAY_SIZE(npu_afm_ip_name); i++)
		if (!strcmp(ip, npu_afm_ip_name[i]))
			return NPU_AFM_FREQ_LEVEL[level][i];

	npu_err("ip %s is not found in npu_afm_ip_name\n", ip);
	return NPU_AFM_FREQ_LEVEL[level][0];
}

static struct npu_afm_tdc *tdc_state;

static void __npu_afm_work(const char *ip, int freq);

extern int sub_pmic_afm_update_reg(uint32_t sub_no, uint8_t reg, uint8_t val, uint8_t mask);
extern int sub_pmic_afm_read_reg(uint32_t sub_no, uint8_t reg, uint8_t *val);

#if IS_ENABLED(CONFIG_NPU_ONE_BUCK)
static int npu_afm_update_reg(u8 reg, u8 val, u8 mask) {
	return sub_pmic_afm_update_reg(S2SE911_4_REG, reg, val, mask);
}

static int npu_afm_read_reg(u8 reg, u8 *val) {
	return sub_pmic_afm_read_reg(S2SE911_4_REG, reg, val);
}
#endif

#if IS_ENABLED(CONFIG_SOC_S5E9965)
static int compare_numbers(unsigned int num1, unsigned int num2, int id1, int id2) {
    if (num1 == num2) {
        return id1 > id2;
    }
    return num1 > num2;
}

static int npu_afm_bakery_lock(struct bakery_lock *lock) {
	static int id = IFPO_LOCK_AFM;
	static int other_id = IFPO_LOCK_RTOS;

	lock->CHOOSING[id] = true;
	dmb(sy);
	lock->NUMBER[id] = 1 + MAX(lock->NUMBER[id], lock->NUMBER[other_id]);
	dmb(sy);
	lock->CHOOSING[id] = false;
	dsb(sy);

	if (lock->CHOOSING[other_id]) {
		lock->NUMBER[id] = 0;
		dsb(sy);
		return -EAGAIN;
	}

	if (lock->NUMBER[other_id] != 0
			&& compare_numbers(lock->NUMBER[id], lock->NUMBER[other_id], id, other_id)) {
		lock->NUMBER[id] = 0;
		dsb(sy);
		return -EAGAIN;
	}

	return 0;
}

void npu_afm_bakery_unlock(struct bakery_lock *lock) {
	lock->NUMBER[IFPO_LOCK_AFM] = 0;
	dsb(sy);
}
#endif

static void npu_afm_control_global(struct npu_system *system, int enable)
{
	if (enable) {
		for (int i = 0; i < NPU_AFM_MODULE_ENABLE_LEN; i++)
			npu_cmd_map(system, NPU_AFM_MODULE_ENABLE[i]);
	} else {
		for (int i = 0; i < NPU_AFM_MODULE_DISABLE_LEN; i++)
			npu_cmd_map(system, NPU_AFM_MODULE_DISABLE[i]);
	}
}

static u32 npu_afm_check_itr(struct npu_system *system, u32 buck_idx)
{
	return npu_cmd_map(system, NPU_AFM_CMD_ITR[buck_idx][NPU_AFM_CHECK_ITR]);
}

static void npu_afm_clear_itr(struct npu_system *system, u32 buck_idx)
{
	npu_cmd_map(system, NPU_AFM_CMD_ITR[buck_idx][NPU_AFM_CLEAR_ITR]);
}

static void npu_afm_onoff_itr(struct npu_system *system, int enable, u32 buck_idx)
{
	if (enable)
		npu_cmd_map(system, NPU_AFM_CMD_ITR[buck_idx][NPU_AFM_ENABLE_ITR]);
	else
		npu_cmd_map(system, NPU_AFM_CMD_ITR[buck_idx][NPU_AFM_DISABLE_ITR]);
}

static void npu_afm_clear_tdc(struct npu_system *system, u32 buck_idx)
{
	npu_cmd_map(system, NPU_AFM_CMD_TDC[buck_idx][NPU_AFM_CLEAR_TDC]);
}

static void npu_afm_check_tdc(struct npu_system *system, u32 buck_idx)
{
	u32 level = 0;
	struct npu_afm *npu_afm = system->afm;

	if (npu_afm->afm_mode == NPU_AFM_MODE_TDC) {
		level = npu_afm->afm_max_lock_level;
		if (level == (NPU_AFM_FREQ_LEVEL_LEN - 1))
			goto done;

		tdc_state[level].tdc_cnt +=
			(u32)npu_cmd_map(system, NPU_AFM_CMD_TDC[buck_idx][NPU_AFM_CHECK_TDC]);
	}
done:
	return;
}

static irqreturn_t npu_afm_isr(int irq, void *data)
{
	struct npu_system *system = (struct npu_system *)data;
	struct npu_afm *afm = system->afm;

	if (atomic_cmpxchg(&(afm->ocp_warn_status),
		NPU_AFM_OCP_NONE, NPU_AFM_OCP_WARN) == NPU_AFM_OCP_WARN)
		goto done;

	if (atomic_read(&(afm->restore_status)) == NPU_AFM_OCP_WARN)
		goto done;

#if IS_ENABLED(CONFIG_SOC_S5E9965)
	{
		int ret = 0;
		ret = npu_afm_bakery_lock(&system->dhcp_table->IFPO_LOCK);
		if (ret) {
			npu_warn("RTOS is trying buck off.\n");
			return IRQ_HANDLED;
		}
	}
	if (!system->dhcp_table->IFPO_BUCK_OFF)
#endif
	{
		for (int buck_idx = 0; buck_idx < BUCK_CNT; buck_idx++){
			npu_afm_onoff_itr(system, NPU_AFM_DISABLE, buck_idx);
			npu_afm_clear_itr(system, buck_idx);
			npu_afm_check_tdc(system, buck_idx);
			npu_afm_clear_tdc(system, buck_idx);
		}

		if(afm->afm_wq) {
			queue_delayed_work(afm->afm_wq,
					&afm->afm_work,
					msecs_to_jiffies(0));
		}
	}
#if IS_ENABLED(CONFIG_SOC_S5E9965)
	npu_afm_bakery_unlock(&system->dhcp_table->IFPO_LOCK);
#endif
done:
	return IRQ_HANDLED;
}

static irqreturn_t (*afm_isr_list[BUCK_CNT])(int, void *) = {
	[0 ... (BUCK_CNT-1)] = npu_afm_isr
};

static u32 npu_afm_get_next_level_normal(struct npu_afm *afm,
		int next)
{
	u32 level = 0;

	level = afm->afm_max_lock_level;
	if (next == NPU_AFM_DEC_FREQ) {
		if (level < (NPU_AFM_FREQ_LEVEL_LEN - 1))
			level += 1;
	} else {/* next == NPU_AFM_INC_FREQ */
		if (level)
			level -= 1;
	}
	afm->afm_max_lock_level = level;

	npu_info("next freq is %s (level %u)\n", (next == NPU_AFM_DEC_FREQ) ? "DECREASE" : "INCREASE", level);
	return level;
}

static u32 npu_afm_get_next_level_tdc(struct npu_afm *afm,
		int next)
{
	u32 level = 0;

	level = afm->afm_max_lock_level;
	if (next == NPU_AFM_DEC_FREQ) {
		while (level < (NPU_AFM_FREQ_LEVEL_LEN - 1)) {
			level += 1;
			if (tdc_state[level].tdc_cnt < afm->npu_afm_tdc_threshold)
				break;
		}
	} else {/* next == NPU_AFM_INC_FREQ */
		while (level > 1) { // level 0 is need?
			level -= 1;
			if (tdc_state[level].tdc_cnt < afm->npu_afm_tdc_threshold)
				break;
		}
	}

	afm->afm_max_lock_level = level;

	npu_info("next freq is %s (level %u)(tdc count %u)\n",
		(next == NPU_AFM_DEC_FREQ) ? "DECREASE" : "INCREASE", level, tdc_state[level].tdc_cnt);
	return level;
}

static u32 npu_afm_get_next_level(struct npu_afm *afm,
		int next)
{
	u32 level = 0;

	if (afm->afm_mode == NPU_AFM_MODE_NORMAL) {
		level = npu_afm_get_next_level_normal(afm, next);
	} else { // afm->afm_mode == NPU_AFM_MODE_TDC
		level = npu_afm_get_next_level_tdc(afm, next);
	}

	return level;
}

static void __npu_afm_work(const char *ip, int freq)
{
#if !IS_ENABLED(CONFIG_NPU_BRINGUP_NOTDONE)
	struct npu_scheduler_dvfs_info *d;
	struct npu_scheduler_info *info;

	info = npu_scheduler_get_info();

	mutex_lock(&info->exec_lock);
	list_for_each_entry(d, &info->ip_list, ip_list) {
		if (!strcmp(ip, d->name)) {
			npu_dvfs_set_freq(d, &d->qos_req_max_afm, freq);
		}
	}
	mutex_unlock(&info->exec_lock);
	return;
#endif
}

static void npu_afm_restore_work(struct work_struct *work)
{
	u32 next_level = 0;
	u32 next_freq = 0;
#if IS_ENABLED(CONFIG_SOC_S5E9965)
	int ret = 0;
#endif
	struct npu_afm *afm = container_of(to_delayed_work(work),
					struct npu_afm, afm_restore_work);
	struct npu_system *system = afm->system;

	if (atomic_read(&(afm->afm_state)) == NPU_AFM_STATE_CLOSE) {
		npu_info("Now afm is closed. So terminate work(%s).\n", __func__);
		return;
	}
	if (atomic_read(&(afm->ocp_warn_status)) == NPU_AFM_OCP_WARN) {
		npu_info("afm isr is running. So terminate work(%s).\n", __func__);
		return;
	}
	if (atomic_cmpxchg(&(afm->restore_status),
		NPU_AFM_OCP_NONE, NPU_AFM_OCP_WARN) == NPU_AFM_OCP_WARN)
		return;

#if IS_ENABLED(CONFIG_SOC_S5E9965)
	ret = npu_afm_bakery_lock(&system->dhcp_table->IFPO_LOCK);
	if (ret) {
		npu_warn("RTOS is trying buck off.\n");
		next_level = 0;
	} else if (system->dhcp_table->IFPO_BUCK_OFF) {
		npu_warn("Buck status : off.\n");
		next_level = 0;
	} else {
#endif
		for (int buck_idx = 0; buck_idx < BUCK_CNT; buck_idx++)
			if (npu_afm_check_itr(system, buck_idx))
				return;

		next_level = npu_afm_get_next_level(afm, NPU_AFM_INC_FREQ);
#if IS_ENABLED(CONFIG_SOC_S5E9965)
	}

	if (!ret)
		npu_afm_bakery_unlock(&system->dhcp_table->IFPO_LOCK);
#endif

	for (int i = ARRAY_SIZE(npu_afm_ip_name) - 1; i >= 0; i--) {
		next_freq = __get_freq_of_ip(next_level, npu_afm_ip_name[i]);
		npu_info("%s next : %u, max : %u\n",
			npu_afm_ip_name[i], next_freq, get_pm_qos_max(npu_afm_ip_name[i]));
		__npu_afm_work(npu_afm_ip_name[i], next_freq);
	}

	npu_info("Trying restore freq.\n");
	if (afm->afm_restore_wq && next_level) {
		queue_delayed_work(afm->afm_restore_wq,
				&afm->afm_restore_work,
				msecs_to_jiffies(afm->npu_afm_restore_msec));
	}

	atomic_set(&(afm->restore_status), NPU_AFM_OCP_NONE);
	return;
}

static void npu_afm_work(struct work_struct *work)
{
	u32 next_level = 0;
	u32 next_freq = 0;
#if IS_ENABLED(CONFIG_SOC_S5E9965)
	int ret = 0;
#endif
	struct npu_afm *afm = container_of(to_delayed_work(work),
					struct npu_afm, afm_work);
	struct npu_system *system = afm->system;

	if (atomic_read(&(afm->afm_state)) == NPU_AFM_STATE_CLOSE) {
		npu_info("Now afm is closed. So terminate work(%s).\n", __func__);
		return;
	}

	npu_info("npu_afm_work start\n");

	next_level = npu_afm_get_next_level(afm, NPU_AFM_DEC_FREQ);

	for (int i = 0; i < ARRAY_SIZE(npu_afm_ip_name); i++) {
		next_freq = __get_freq_of_ip(next_level, npu_afm_ip_name[i]);
		npu_info("%s next : %u, max : %u\n",
			npu_afm_ip_name[i], next_freq, get_pm_qos_max(npu_afm_ip_name[i]));
		__npu_afm_work(npu_afm_ip_name[i], next_freq);
	}

	if (afm->afm_restore_wq) {
		queue_delayed_work(afm->afm_restore_wq,
				&afm->afm_restore_work,
				msecs_to_jiffies(1000));
	}
#if IS_ENABLED(CONFIG_SOC_S5E9965)
	ret = npu_afm_bakery_lock(&system->dhcp_table->IFPO_LOCK);

	if(!ret) {
		if(!system->dhcp_table->IFPO_BUCK_OFF) {
#endif
			for (int buck_idx = 0; buck_idx < BUCK_CNT; buck_idx++)
				npu_afm_onoff_itr(system, NPU_AFM_ENABLE, buck_idx);
#if IS_ENABLED(CONFIG_SOC_S5E9965)
		}
		npu_afm_bakery_unlock(&system->dhcp_table->IFPO_LOCK);
	}
#endif

	atomic_set(&(afm->ocp_warn_status), NPU_AFM_OCP_NONE);

	npu_info("npu_afm_work end\n");
}

void npu_afm_open_setting_sfr(struct npu_system *system, bool power_on) {
	if (power_on) {
		npu_afm_control_global(system, NPU_AFM_ENABLE);
		for (int i = 0; i < BUCK_CNT; i++)
			npu_afm_onoff_itr(system, NPU_AFM_ENABLE, i);
	}
}

void npu_afm_close_setting_sfr(struct npu_system *system, bool power_on) {
	for (int i = 0; i < BUCK_CNT; i++) {
		npu_afm_check_tdc(system, i);
		npu_afm_clear_tdc(system, i);
	}

	if (power_on) {
		npu_afm_control_global(system, NPU_AFM_DISABLE);
		for (int i = 0; i < BUCK_CNT; i++) {
			npu_afm_onoff_itr(system, NPU_AFM_DISABLE, i);
			npu_afm_clear_itr(system, i);
		}

		for (int i = ARRAY_SIZE(npu_afm_ip_name) - 1; i >= 0; i--)
			__npu_afm_work(npu_afm_ip_name[i], __get_freq_of_ip(0, npu_afm_ip_name[i]));
	}
}

/* Enabling & Disabling irq during open and close time in-order to avoid race
 * conditions */
static void npu_afm_enable_irq(struct npu_system *system, bool is_enable) {
	int i, afm_irq_idx = 0;

	for (i = AFM_IRQ_INDEX; i < (AFM_IRQ_INDEX + NPU_AFM_IRQ_CNT); i++, afm_irq_idx++) {
		if (is_enable)
			enable_irq(system->irq[i]);
		else
			disable_irq(system->irq[i]);
	}
}

void npu_afm_open(struct npu_system *system, int hid)
{
	struct npu_afm *afm = system->afm;
	struct device *dev = &(system->pdev->dev);
	int ret = 0;
#if IS_ENABLED(CONFIG_NPU_ONE_BUCK)
	int buck = 0;
	u8 enable_value = 0;
#endif
	if (!(hid & NPU_HWDEV_ID_DNC)) {
		npu_err("hid is not supported\n");
		return;
	}

	INIT_DELAYED_WORK(&afm->afm_work, npu_afm_work);
	INIT_DELAYED_WORK(&afm->afm_restore_work, npu_afm_restore_work);

	afm->afm_wq = create_singlethread_workqueue(dev_name(dev));
	if (!afm->afm_wq) {
		probe_err("fail to create workqueue -> afm->afm_wq\n");
		ret = -EFAULT;
		return;
	}

	afm->afm_restore_wq = create_singlethread_workqueue(dev_name(dev));
	if (!afm->afm_restore_wq) {
		probe_err("fail to create workqueue -> afm->afm_restore_wq\n");
		ret = -EFAULT;
		return;
	}

#if IS_ENABLED(CONFIG_NPU_ONE_BUCK)
	ret = npu_afm_read_reg(
				afm->afm_buck_threshold_enable_offset[buck],
				&enable_value);
	if (ret) {
		npu_err("sub pmic read failed : %d\n", ret);
		return;
	}
#endif

	npu_afm_control_global(system, NPU_AFM_ENABLE);
	for (int i = 0; i < BUCK_CNT; i++)
		npu_afm_onoff_itr(system, NPU_AFM_ENABLE, i);

#if IS_ENABLED(CONFIG_NPU_ONE_BUCK)
	if (afm->afm_local_onoff) {
		npu_afm_update_reg(afm->afm_buck_threshold_enable_offset[buck],
				S2MPS_AFM_WARN_EN,
				S2MPS_AFM_WARN_EN);

		npu_afm_update_reg(afm->afm_buck_threshold_level_offset[buck],
				afm->afm_buck_threshold_level_value[buck],
				S2MPS_AFM_WARN_LVL_MASK);

		npu_afm_read_reg(
				afm->afm_buck_threshold_enable_offset[buck],
				&enable_value);

		npu_info("Enable SUB PMIC AFM enable offset: 0x%x, enable value: 0x%x, level offset: 0x%x, level value: 0x%x\n",
				afm->afm_buck_threshold_enable_offset[buck],
				enable_value,
				afm->afm_buck_threshold_level_offset[buck],
				afm->afm_buck_threshold_level_value[buck]);
	}
#endif
	afm->afm_max_lock_level = 0;

	atomic_set(&(afm->ocp_warn_status), NPU_AFM_OCP_NONE);
	atomic_set(&(afm->restore_status), NPU_AFM_OCP_NONE);

	for (int i = 0; i < NPU_AFM_FREQ_LEVEL_LEN; i++) {
		tdc_state[i].tdc_cnt = 0;
	}

	if (afm->npu_afm_irp_debug)
		npu_afm_debug_set_irp(system);
	if (afm->npu_afm_tdt_debug)
		npu_afm_debug_set_tdt(system);
	if (afm->npu_afm_ft_debug)
		npu_afm_debug_set_ft(system);

	npu_afm_enable_irq(system, true);
	atomic_set(&(afm->afm_state), NPU_AFM_STATE_OPEN);

	npu_info("open success, hid : %d\n", hid);
}

void npu_afm_close(struct npu_system *system, int hid)
{
	struct npu_afm *afm = system->afm;
#if IS_ENABLED(CONFIG_NPU_ONE_BUCK)
	int buck = 0;
	u8 enable_value;
#endif

	if (!(hid & NPU_HWDEV_ID_DNC)) {
		npu_err("hid is not supported\n");
		return;
	}

	npu_afm_control_global(system, NPU_AFM_DISABLE);

#if IS_ENABLED(CONFIG_NPU_ONE_BUCK)
	if (afm->afm_local_onoff) {
		npu_afm_update_reg(afm->afm_buck_threshold_enable_offset[buck],
				(~S2MPS_AFM_WARN_EN & S2MPS_AFM_WARN_EN),
				S2MPS_AFM_WARN_EN);

		npu_afm_read_reg(
				afm->afm_buck_threshold_enable_offset[buck],
				&enable_value);

		npu_info("Disable SUB PMIC AFM enable offset: 0x%x, enable value: 0x%x\n",
				afm->afm_buck_threshold_enable_offset[buck],
				enable_value);
	}
#endif

	npu_afm_enable_irq(system, false);

	if(afm->afm_wq) {
		cancel_delayed_work_sync(&afm->afm_work);
		flush_workqueue(afm->afm_wq);
		destroy_workqueue(afm->afm_wq);
		afm->afm_wq = NULL;
	}

	if(afm->afm_restore_wq) {
		cancel_delayed_work_sync(&afm->afm_restore_work);
		flush_workqueue(afm->afm_restore_wq);
		destroy_workqueue(afm->afm_restore_wq);
		afm->afm_restore_wq = NULL;
	}

	for (int i = ARRAY_SIZE(npu_afm_ip_name) - 1; i >= 0; i--)
		__npu_afm_work(npu_afm_ip_name[i], __get_freq_of_ip(0, npu_afm_ip_name[i]));

	atomic_set(&(afm->afm_state), NPU_AFM_STATE_CLOSE);

	npu_info("close success, hid : %d\n", hid);
}

static void npu_afm_dt_parsing(struct npu_system *system) {
	int ret = 0;
	char name[NPU_AFM_STR_LEN];

	struct device *dev = &system->pdev->dev;
	struct npu_afm *afm = system->afm;

	for (int i = 0; i < BUCK_CNT; i++) {
		name[0] = '\0';
		strncpy(name, "samsung,npuafm-threshold", NPU_AFM_STR_LEN);
		strncat(name, "-enable-offset", NPU_AFM_STR_LEN);

		ret = of_property_read_u32(dev->of_node, name, &(afm->afm_buck_threshold_enable_offset[i]));
		if (ret)
			afm->afm_buck_threshold_enable_offset[i] = false;

		name[0] = '\0';
		strncpy(name, "samsung,npuafm-threshold", NPU_AFM_STR_LEN);
		strncat(name, "-level-offset", NPU_AFM_STR_LEN);

		ret = of_property_read_u32(dev->of_node, name, &(afm->afm_buck_threshold_level_offset[i]));
		if (ret)
			afm->afm_buck_threshold_level_offset[i] = false;

		name[0] = '\0';
		strncpy(name, "samsung,npuafm-threshold", NPU_AFM_STR_LEN);
		strncat(name, "-level-value", NPU_AFM_STR_LEN);

		ret = of_property_read_u32(dev->of_node, name, &(afm->afm_buck_threshold_level_value[i]));
		if (ret)
			afm->afm_buck_threshold_level_value[i] = S2MPS_AFM_WARN_DEFAULT_LVL;

		probe_info("buck[%d] (enable offset: 0x%x, level offset: 0x%x, level value: 0x%x)\n",
				i,
				afm->afm_buck_threshold_enable_offset[i],
				afm->afm_buck_threshold_level_offset[i],
				afm->afm_buck_threshold_level_value[i]);
	}
}

int npu_afm_probe(struct npu_device *device)
{
	int i, ret = 0, afm_irq_idx = 0;
	const char *buf;
	struct npu_system *system = &device->system;
	struct device *dev = &system->pdev->dev;
	struct cpumask cpu_mask;
	struct npu_afm *afm;

	afm = devm_kzalloc(dev, sizeof(struct npu_afm), GFP_KERNEL);
	if (!afm) {
		ret = -ENOMEM;
		goto err_probe;
	}

	system->afm = afm;
	afm->system = system;
	afm->afm_ops = npu_soc_get_afm_ops();
	if (afm->afm_ops && afm->afm_ops->afm_table_init)
		afm->afm_ops->afm_table_init();

	for (i = AFM_IRQ_INDEX; i < (AFM_IRQ_INDEX + NPU_AFM_IRQ_CNT); i++, afm_irq_idx++) {
		ret = devm_request_irq(dev, system->irq[i], afm_isr_list[afm_irq_idx],
					IRQF_TRIGGER_HIGH, "exynos-npu", system);
		if (ret) {
			probe_err("fail(%d) in devm_request_irq(%d)\n", ret, i);
			ret = -EBUSY;
			goto err_probe;
		}

		disable_irq(system->irq[i]);
	}

	ret = of_property_read_string(dev->of_node, "samsung,npuinter-isr-cpu-affinity", &buf);
	if (ret) {
		probe_info("AFM set the CPU affinity of ISR to 5\n");
		cpumask_set_cpu(5, &cpu_mask);
	}	else {
		probe_info("AFM set the CPU affinity of ISR to %s\n", buf);
		cpulist_parse(buf, &cpu_mask);
	}

	for (i = AFM_IRQ_INDEX; i < (AFM_IRQ_INDEX + NPU_AFM_IRQ_CNT); i++) {
		ret = irq_set_affinity_hint(system->irq[i], &cpu_mask);
		if (ret) {
			probe_err("fail(%d) in irq_set_affinity_hint(%d)\n", ret, i);
			ret = -EBUSY;
			goto err_probe_irq;
		}
	}

#if IS_ENABLED(CONFIG_DEBUG_FS)
	ret = npu_afm_register_debug_sysfs(system);
	if (ret) {
		probe_err("fail(%d) in npu_afm_register_debug_sysfs()\n", ret);
		ret = -EINVAL;
		goto err_probe_irq;
	}
#endif

	npu_afm_dt_parsing(system);
	afm->afm_mode = NPU_AFM_MODE_NORMAL;
	afm->afm_local_onoff = false;
	afm->npu_afm_irp_debug = 0;
	afm->npu_afm_tdc_threshold = NPU_AFM_TDC_THRESHOLD;
	afm->npu_afm_restore_msec = NPU_AFM_RESTORE_MSEC;
	afm->npu_afm_tdt_debug = 0;
	afm->npu_afm_tdt = NPU_AFM_TDT;

#if IS_ENABLED(CONFIG_SOC_S5E9965)
	system->dhcp_table->IFPO_BUCK_OFF = false;
	for (i = 0; i < IFPO_LOCK_NUM; i++){
		system->dhcp_table->IFPO_LOCK.NUMBER[i] = 0;
		system->dhcp_table->IFPO_LOCK.CHOOSING[i] = false;
	}
#endif

	tdc_state = devm_kzalloc(dev,
		sizeof(struct npu_afm_tdc) * NPU_AFM_FREQ_LEVEL_LEN, GFP_KERNEL);

	probe_info("NPU AFM probe success\n");
	return ret;

err_probe_irq:
	for (i = AFM_IRQ_INDEX; i < (AFM_IRQ_INDEX + NPU_AFM_IRQ_CNT); i++) {
		irq_set_affinity_hint(system->irq[i], NULL);
		devm_free_irq(dev, system->irq[i], NULL);
	}

err_probe:
	if (afm)
		devm_kfree(dev, afm);

	probe_err("NPU AFM probe failed(%d)\n", ret);
	return ret;
}

int npu_afm_release(struct npu_device *device)
{
	int i, ret = 0;
	struct npu_system *system = &device->system;
	struct device *dev = &system->pdev->dev;
	struct npu_afm *afm = system->afm;

	for (i = AFM_IRQ_INDEX; i < (AFM_IRQ_INDEX + NPU_AFM_IRQ_CNT); i++) {
		irq_set_affinity_hint(system->irq[i], NULL);
		devm_free_irq(dev, system->irq[i], NULL);
	}

	if (afm)
		devm_kfree(dev, afm);

	system->afm = NULL;

	if (tdc_state)
		devm_kfree(dev, tdc_state);

	probe_info("NPU AFM release success\n");
	return ret;
}

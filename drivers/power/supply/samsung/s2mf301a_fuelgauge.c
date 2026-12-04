/*
 * s2mf301_fuelgauge.c - S2MF301 Fuel Gauge Driver
 *
 * Copyright (C) 2025 Samsung Electronics, Inc.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include <linux/module.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/kernel.h>
#include <linux/reboot.h>
#include <linux/of_gpio.h>

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
#include "s2mf301a_fuelgauge.h"
#elif IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
#include <linux/power/samsung/s2mf301a_fuelgauge.h>
#endif

#define SINGLE_BYTE	1
#define TWO_BYTES	2
#define TABLE_SIZE	22
#define PROPERTY_NAME_SIZE 128

static enum power_supply_property s2mf301_fuelgauge_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
};

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
static void s2mf301_set_trim_5mohm(struct s2mf301_fuelgauge_data *fuelgauge);
#endif
#if IS_ENABLED(TEMP_COMPEN)
static int s2mf301_get_soc_r(struct s2mf301_fuelgauge_data *fuelgauge);
#endif

static void fg_wake_lock(struct wakeup_source *ws)
{
	__pm_stay_awake(ws);
}

static void fg_wake_unlock(struct wakeup_source *ws)
{
	__pm_relax(ws);
}

static int fg_set_wake_lock(struct s2mf301_fuelgauge_data *fuelgauge)
{
	struct wakeup_source *ws = NULL;

	ws = wakeup_source_register(NULL, "fuel_alerted");
	if (ws == NULL)
		goto err;

	fuelgauge->fuel_alert_ws = ws;

	return 0;
err:
	return -1;
}

static void s2mf301_fg_i2c_enable(struct s2mf301_fuelgauge_data *fuelgauge)
{
	int ret = 0, i = 0;
	u8 temp;

	mutex_lock(&fuelgauge->fg_data_lock);

	ret = s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_FG_INTM, IF_EN_MASK, IF_EN_MASK);
	if (ret < 0) {
		for (i = 0; i < 3; i++) {
			ret = s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_FG_INTM, IF_EN_MASK, IF_EN_MASK);
			if (ret >= 0)
				break;
		}

			if (i >= 3)
				dev_err(&fuelgauge->i2c->dev, "%s: Error(%d)\n", __func__, ret);
		}
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_FG_INTM, &temp);

	if ((temp & IF_EN_MASK) != IF_EN_MASK) {
		for (i = 0; i < 3; i++) {
			pr_info("%s, i2c enable failed. retry!\n", __func__);
			ret = s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_FG_INTM, IF_EN_MASK, IF_EN_MASK);

			s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_FG_INTM, &temp);
			if ((temp & IF_EN_MASK) == IF_EN_MASK)
				break;
		}
	}
}

static void s2mf301_fg_i2c_disable(struct s2mf301_fuelgauge_data *fuelgauge)
{
	s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_FG_INTM, 0x0, IF_EN_MASK);

	mutex_unlock(&fuelgauge->fg_data_lock);
}

static int s2mf301_fg_write_reg_byte(struct s2mf301_fuelgauge_data *fuelgauge, int reg, u8 data)
{
	int ret = 0;

	s2mf301_fg_i2c_enable(fuelgauge);

	ret = s2mf301_write_reg(fuelgauge->i2c, reg, data);

	s2mf301_fg_i2c_disable(fuelgauge);

	return ret;
}

static int s2mf301_fg_update_reg_byte(struct s2mf301_fuelgauge_data *fuelgauge, int reg, u8 data, u8 mask)
{
	int ret = 0;

	s2mf301_fg_i2c_enable(fuelgauge);

	ret = s2mf301_update_reg(fuelgauge->i2c, reg, data, mask);

	s2mf301_fg_i2c_disable(fuelgauge);

	return ret;
}

static void s2mf301_fg_test_read(struct i2c_client *client)
{
	static int reg_list[] = {
		0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x1A, 0x1B,
		0x1E, 0x1F, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x40, 0x41,
		0x43, 0x44, 0x45, 0x48, 0x49, 0x4A, 0x4B, 0x50, 0x51, 0x52,
		0x53, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x67, 0x68, 0x69, 0x6F,
		0x70, 0x71, 0x72, 0x73, 0x7B, 0x88, 0x89, 0x8E, 0x8F, 0x90, 0x91
	};
	u8 data = 0;
	char str[1016] = {0,};
	int i = 0, reg_list_size = 0;

	reg_list_size = ARRAY_SIZE(reg_list);
	for (i = 0; i < reg_list_size; i++) {
		s2mf301_read_reg(client, reg_list[i], &data);
		sprintf(str+strlen(str), "0x%02x:0x%02x, ", reg_list[i], data);
	}

	/* print buffer */
	pr_info("[FG]%s: %s\n", __func__, str);
}

static int s2mf301_fg_check_current_level(struct s2mf301_fuelgauge_data *fuelgauge)
{
	int ret_val = 500;
	int temp = 0;

	if (fuelgauge->cable_type == SEC_BATTERY_CABLE_USB)
		return ret_val;

	/* topoff current * 1.6 except USB */
	temp = fuelgauge->topoff_current * 16;
	ret_val = temp / 10;

	return ret_val;
}

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
static void s2mf301_reset_fg(struct s2mf301_fuelgauge_data *fuelgauge)
{
	int i;
	u8 temp = 0;

#if defined(CONFIG_FUELGAUGE_S2MF301_USE_5MILLIOHM)
	pr_info("%s: FUELGAUGE_S2MF301_USE_5MILLIOHM\n", __func__);
	s2mf301_set_trim_5mohm(fuelgauge);
#else
	if (fuelgauge->pdata->use_5mohm_fg_resistor) {
		pr_info("%s: use_5mohm_fg_resistor(1)\n", __func__);
		s2mf301_set_trim_5mohm(fuelgauge);
	} else {
		pr_info("%s: use_5mohm_fg_resistor(0)\n", __func__);
	}
#endif

	s2mf301_fg_i2c_enable(fuelgauge);

	/* Set init delay */
	s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_FG_INTM, 0x0, SOC_UPDATE_SEL_MASK);

	/* step 0: [Surge test] initialize register of FG */
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BATCAP_OCV,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[0]);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BATCAP_OCV + 1,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[1]);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BATCAP,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[2]);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BATCAP + 1,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[3]);

	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_DESIGN_CAP,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].designcap[0]);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_DESIGN_CAP + 1,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].designcap[1]);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BATCAP_OCV_NEW_IN + 1,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap_ocv_new[1]);
	temp = (fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap_ocv_new[0]) | 0x01;
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BATCAP_OCV_NEW_IN, temp);

	for (i = 0x92; i <= 0xe9; i++)
		s2mf301_write_reg(fuelgauge->i2c, i,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].battery_table3[i - 0x92]);
	for (i = 0xea; i <= 0xff; i++)
		s2mf301_write_reg(fuelgauge->i2c, i,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].battery_table4[i - 0xea]);

	/* After battery capacity update, set BATCAP_OCV_EN(0x0C[6]=1) */
	s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_MONOUT_SEL, BATCAP_OCV_EN_MASK, BATCAP_OCV_EN_MASK);

	/* Set EDV voltage : 2.8V */
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_EDV, 0x67);

	/* set current mode */
	s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_ITH + 1, 0x0, ITH_10_8_MASK);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_ITH, 0x10);

	/* Set Power off voltage */
	if (fuelgauge->pdata->bat_id_cutoff_level)
		temp = FS_MANUAL_EN_MASK | (fuelgauge->pdata->bat_id_cutoff_level[fuelgauge->battery_id]);
	else
		temp = FS_MANUAL_EN_MASK | FS_TIME_MASK;
	s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_FS, temp, FS_MANUAL_EN_MASK | FS_TIME_MASK);

	/* Set temperature load compensation coefficient */
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_ALPHA0, 0xFA);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_ALPHA1, 0xB9);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BETA0, 0x02);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BETA1, 0x15);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_COMPI1, 0x04);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_COMPI2, 0x02);

	/* Set rZADJ_CHG, rZADJ_CHG2, rZADJ */
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_ZADJ_CHG,
			fuelgauge->age_data_info[fuelgauge->fg_age_step].zadj_chg);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_ZADJ_CHG2,
			fuelgauge->age_data_info[fuelgauge->fg_age_step].zadj_chg2);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_ZADJ,
			fuelgauge->age_data_info[fuelgauge->fg_age_step].zadj);

	/* Set Rs compensation */
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_RS_CC0,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].rRS_CC0);

	/* Dumpdone. Re-calculate SOC */
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_RESTART, 0x0F);
	msleep(700);

	/* Set init delay */
	s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_FG_INTM, SOC_UPDATE_SEL_MASK, SOC_UPDATE_SEL_MASK);

	/* If it was voltage mode, recover it */
	if (fuelgauge->mode == HIGH_SOC_VOLTAGE_MODE) {
		s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_ITH, ITH_7_0_MASK);
		s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_ITH + 1, ITH_10_8_MASK, ITH_10_8_MASK);
	}

	/* set data version */
	if (fuelgauge->pdata->data_ver) {
		s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_FG_ID, fuelgauge->pdata->data_ver[fuelgauge->battery_id], 0x0F);

		if (s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_FG_ID, &temp) != 0) {
			pr_err("%s: Failed to read register S2MF301_REG_FG_ID\n", __func__);
		}
		pr_info("%s: set data_ver(0x%x)\n", __func__, temp);
	}

	s2mf301_fg_i2c_disable(fuelgauge);

	pr_info("%s: Reset FG completed\n", __func__);
}
#elif IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
static void s2mf301_reset_fg(struct s2mf301_fuelgauge_data *fuelgauge)
{
	int i;
	u8 temp = 0;

	s2mf301_fg_i2c_enable(fuelgauge);

	/* Set init delay */
	s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_FG_INTM, 0x0, SOC_UPDATE_SEL_MASK);

	/* step 0: [Surge test] initialize register of FG */
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BATCAP_OCV,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[0]);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BATCAP_OCV + 1,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[1]);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BATCAP,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[2]);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BATCAP + 1,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[3]);

	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_DESIGN_CAP,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].designcap[0]);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_DESIGN_CAP + 1,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].designcap[1]);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BATCAP_OCV_NEW_IN + 1,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap_ocv_new[1]);
	temp = (fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap_ocv_new[0]) | 0x01;
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BATCAP_OCV_NEW_IN, temp);

	for (i = 0x92; i <= 0xe9; i++)
		s2mf301_write_reg(fuelgauge->i2c, i,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].battery_table3[i - 0x92]);
	for (i = 0xea; i <= 0xff; i++)
		s2mf301_write_reg(fuelgauge->i2c, i,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].battery_table4[i - 0xea]);

	/* After battery capacity update, set BATCAP_OCV_EN(0x0C[6]=1) */
	s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_MONOUT_SEL, BATCAP_OCV_EN_MASK, BATCAP_OCV_EN_MASK);

	/* Set EDV voltage : 2.8V */
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_EDV, 0x67);

	/* set current mode */
	s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_ITH + 1, 0x0, ITH_10_8_MASK);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_ITH, 0x10);

	/* Set Power off voltage */
	s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_FS,
			FS_MANUAL_EN_MASK | FS_TIME_MASK, FS_MANUAL_EN_MASK | FS_TIME_MASK);

	/* Set temperature load compensation coefficient */
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_ALPHA0, 0xFA);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_ALPHA1, 0xB9);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BETA0, 0x02);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_BETA1, 0x15);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_COMPI1, 0x04);
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_COMPI2, 0x02);

	/* Set Rs compensation */
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_RS_CC0,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].rRS_CC0);

	/* Dumpdone. Re-calculate SOC */
	s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_RESTART, 0x0F);
	msleep(700);

	/* Set init delay */
	s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_FG_INTM, SOC_UPDATE_SEL_MASK, SOC_UPDATE_SEL_MASK);

	/* If it was voltage mode, recover it */
	if (fuelgauge->mode == HIGH_SOC_VOLTAGE_MODE) {
		s2mf301_write_reg(fuelgauge->i2c, S2MF301_REG_ITH, ITH_7_0_MASK);
		s2mf301_update_reg(fuelgauge->i2c, S2MF301_REG_ITH + 1, ITH_10_8_MASK, ITH_10_8_MASK);
	}

	s2mf301_fg_i2c_disable(fuelgauge);

	pr_info("%s: Reset FG completed\n", __func__);
}
#endif

static int s2mf301_fix_rawsoc_reset_fg(struct s2mf301_fuelgauge_data *fuelgauge)
{
	int ret = 0, ui_soc = 0, f_soc = 0;
	u8 data;

	if (fuelgauge->init_start)
#if IS_ENABLED(TEMP_COMPEN)
		ui_soc = s2mf301_get_soc_r(fuelgauge) / 100;
	else
#endif
		ui_soc = fuelgauge->ui_soc;

	f_soc = (ui_soc << 8) / 100;

	if (f_soc > 0xFF)
		f_soc = 0xFF;

	f_soc |= 0x1;
	data = (u8)f_soc;

	/* Set rawsoc fix & enable */
	s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_SOC_I2C, data);

	s2mf301_reset_fg(fuelgauge);

	/* Disable rawsoc fix */
	s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_SOC_I2C, 0x0);

	pr_info("%s: Finish\n", __func__);

	return ret;
}

static void s2mf301_init_regs(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 temp = 0;

	pr_info("%s: s2mf301 fuelgauge initialize\n", __func__);

	/* Save register values for surge check */
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_VOFFSET2, &temp);
	fuelgauge->reg_OTP_53 = temp;
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_VOFFSET1, &temp);
	fuelgauge->reg_OTP_52 = temp;

	/* Disable VM3_flag_EN */
	s2mf301_fg_update_reg_byte(fuelgauge, S2MF301_REG_VM, 0x0, VM3_FLAG_EN_MASK);

	/* Set Power off voltage */
	if (fuelgauge->pdata->bat_id_cutoff_level)
		temp = FS_MANUAL_EN_MASK | (fuelgauge->pdata->bat_id_cutoff_level[fuelgauge->battery_id]);
	else
		temp = FS_TIME_MASK;
	s2mf301_fg_update_reg_byte(fuelgauge, S2MF301_REG_FS, temp, FS_TIME_MASK | FS_MANUAL_EN_MASK);

#if IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
	fuelgauge->fg_age_step = 0;
#endif

	pr_info("%s: s2mf301 fuelgauge initialize end\n", __func__);
}

static bool s2mf301_fuelgauge_fuelalert_init(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 data[2];

	fuelgauge->is_fuel_alerted = false;

	if (s2mf301_bulk_read(fuelgauge->i2c, S2MF301_REG_FG_INT, TWO_BYTES, data) < 0)
		goto err;

	/* Enable (VBAT, SOC), Disable (IDLE_ST, INIT_ST) */
	s2mf301_fg_update_reg_byte(fuelgauge, S2MF301_REG_FG_INTM, 0x0C, 0x0F);

	if (s2mf301_bulk_read(fuelgauge->i2c, S2MF301_REG_FG_INT, TWO_BYTES, data) < 0)
		goto err;

	dev_dbg(&fuelgauge->i2c->dev, "%s: irq_reg(%02x%02x)\n", __func__, data[1], data[0]);

	return true;

err:
	dev_dbg(&fuelgauge->i2c->dev,
			"%s: Fail to read S2MF301_REG_FG_INT after update: 0x%02x, 0x%02x\n", __func__, data[0], data[1]);
	return false;
}

static int s2mf301_get_current(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 data[2];
	u16 compliment;
	int curr = 0;

	if (s2mf301_bulk_read(fuelgauge->i2c, S2MF301_REG_CUR_CC, TWO_BYTES, data) < 0)
		return -EINVAL;
	compliment = (data[1] << 8) | (data[0]);
	dev_dbg(&fuelgauge->i2c->dev, "%s: rCUR_CC(0x%4x)\n", __func__, compliment);

	if (compliment & (0x1 << 15)) { /* Charging */
		curr = ((~compliment) & 0xFFFF) + 1;
		curr = (curr * 1000) >> 11;
	} else { /* discharging */
		curr = compliment & 0x7FFF;
		curr = (curr * (-1000)) >> 11;
	}

	dev_info(&fuelgauge->i2c->dev, "%s: current (%d)mA\n", __func__, curr);

	return curr;
}

static int s2mf301_get_avgcurrent(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 data[2];
	u16 compliment;
	int curr = 0;

	mutex_lock(&fuelgauge->fg_lock);

	if (s2mf301_bulk_read(fuelgauge->i2c, S2MF301_REG_AVG_CURR, TWO_BYTES, data) < 0)
		goto err;

	compliment = (data[1] << 8) | (data[0]);
	dev_dbg(&fuelgauge->i2c->dev, "%s: data(0x%4x)\n", __func__, compliment);

	if (compliment & (0x1 << 15)) { /* Charging */
		curr = ((~compliment) & 0xFFFF) + 1;
		curr = (curr * 1000) >> 11;
	} else { /* discharging */
		curr = compliment & 0x7FFF;
		curr = (curr * (-1000)) >> 11;
	}

	mutex_unlock(&fuelgauge->fg_lock);

	dev_info(&fuelgauge->i2c->dev, "%s: avg current (%d)mA\n", __func__, curr);

	return curr;

err:
	mutex_unlock(&fuelgauge->fg_lock);
	return -EINVAL;
}

static int s2mf301_get_ocv(struct s2mf301_fuelgauge_data *fuelgauge)
{
	/* 22 values of mapping table for EVT1*/
	int *soc_arr;
	int *ocv_arr;

	int soc = fuelgauge->info.soc;
	int ocv = 0;

	int high_index = TABLE_SIZE - 1;
	int low_index = 0;
	int mid_index = 0;

	mutex_lock(&fuelgauge->fg_lock);

	soc_arr = fuelgauge->age_data_info[fuelgauge->fg_age_step].soc_arr_val;
	ocv_arr = fuelgauge->age_data_info[fuelgauge->fg_age_step].ocv_arr_val;

	dev_err(&fuelgauge->i2c->dev,
		"%s: soc (%d) soc_arr[TABLE_SIZE-1] (%d) ocv_arr[TABLE_SIZE-1) (%d)\n",
		__func__, soc, soc_arr[TABLE_SIZE-1], ocv_arr[TABLE_SIZE-1]);

	if (soc <= soc_arr[TABLE_SIZE - 1]) {
		ocv = ocv_arr[TABLE_SIZE - 1];
		goto ocv_soc_mapping;
	} else if (soc >= soc_arr[0]) {
		ocv = ocv_arr[0];
		goto ocv_soc_mapping;
	}

	while (low_index <= high_index) {
		mid_index = (low_index + high_index) >> 1;
		if (soc_arr[mid_index] > soc)
			low_index = mid_index + 1;
		else if (soc_arr[mid_index] < soc)
			high_index = mid_index - 1;
		else {
			ocv = ocv_arr[mid_index];
			goto ocv_soc_mapping;
		}
	}

	if ((high_index >= 0 && high_index < TABLE_SIZE) && (low_index >= 0 && low_index < TABLE_SIZE)) {
		ocv = ocv_arr[high_index];
		ocv += ((ocv_arr[low_index] - ocv_arr[high_index]) *
			(soc - soc_arr[high_index])) /
			(soc_arr[low_index] - soc_arr[high_index]);
	}

ocv_soc_mapping:
	dev_info(&fuelgauge->i2c->dev, "%s: soc (%d), ocv (%d)\n", __func__, soc, ocv);
	fuelgauge->bd_vfocv = ocv;

	mutex_unlock(&fuelgauge->fg_lock);

	return ocv;
}

static int s2mf301_get_vbat(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 data[2];
	u32 vbat = 0;

	if (s2mf301_bulk_read(fuelgauge->i2c, S2MF301_REG_VBAT, TWO_BYTES, data) < 0)
		return -EINVAL;

	dev_dbg(&fuelgauge->i2c->dev, "%s: data0 (%d) data1 (%d)\n", __func__, data[0], data[1]);
	vbat = ((data[0] + (data[1] << 8)) * 1000) >> 13;

	dev_info(&fuelgauge->i2c->dev, "%s: vbat (%d)\n", __func__, vbat);

	return vbat;
}

static int s2mf301_get_avgvbat(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 data[2], data1[2];
	u16 compliment, avg_vbat;
	int cnt = 0;

	mutex_lock(&fuelgauge->fg_lock);

	while (cnt < 5) {
		cnt++;
		if (s2mf301_bulk_read(fuelgauge->i2c, S2MF301_REG_AVG_VBAT, TWO_BYTES, data) < 0)
			goto err;
		usleep_range(1000, 1100);
		if (s2mf301_bulk_read(fuelgauge->i2c, S2MF301_REG_AVG_VBAT, TWO_BYTES, data1) < 0)
			goto err;

		if ((data[0] == data1[0]) && (data[1] == data1[1]))
			break;
	}

	compliment = (data[1] << 8) | (data[0]);
	avg_vbat = (compliment * 1000) >> 12;

	mutex_unlock(&fuelgauge->fg_lock);

	dev_info(&fuelgauge->i2c->dev, "%s: avgvbat (%d : 0x%02x, 0x%02x)\n", __func__, avg_vbat, data[0], data[1]);

	return avg_vbat;

err:
	mutex_unlock(&fuelgauge->fg_lock);
	return -EINVAL;
}

static int s2mf301_set_temperature(struct s2mf301_fuelgauge_data *fuelgauge,
			int temperature)
{
	/*
	 * s2mf301 include temperature sensor so,
	 * do not need to set temperature value.
	 */
	return temperature;
}

static int s2mf301_get_temperature(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 data[2];
	u16 compliment;
	int temperature = 0;

	if (s2mf301_bulk_read(fuelgauge->i2c, S2MF301_REG_AVG_TEMP, TWO_BYTES, data) < 0) {
		pr_err("%s: Failed to read FG temperature. use existing values (%d)\n", __func__, fuelgauge->temperature);
		return fuelgauge->temperature;
	}

	pr_info("%s temp data = 0x%x 0x%x\n", __func__, data[0], data[1]);

	compliment = (data[1] << 8) | (data[0]);

	/* data[] store 2's compliment format number */
	if (compliment & (0x1 << 15)) {
		/* Negative */
		temperature = -1 * ((~compliment & 0xFFFF) + 1);
	} else {
		temperature = compliment & 0x7FFF;
	}
	temperature = ((temperature * 100) >> 8)/10;

	pr_info("%s: temperature (%d)\n", __func__, temperature);
	temperature = 250;

	return temperature;
}

static int s2mf301_get_soh(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 data1 = 0, data0 = 0;
	int original = 0, ret = -1;

	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_SOH, &data0);
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_SOH + 1, &data1);
	original = (data1 << 8) | data0;

	ret = (original * 100) / 0x4000;

	pr_info("%s: original batcap = %d, soh = %d\n", __func__, original, ret);

	return ret;
}

static int s2mf301_get_rsoc(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 data[2];
	u16 compliment;
	int ret = 0;

	mutex_lock(&fuelgauge->fg_lock);

	if (s2mf301_bulk_read(fuelgauge->i2c, S2MF301_REG_RSOC, TWO_BYTES, data) < 0) {
		ret = -EINVAL;
		goto err;
	}
	compliment = (data[1] << 8) | (data[0]);

	/* data[] store 2's compliment format number */
	if (compliment & (0x1 << 15)) {
		/* Negative */
		fuelgauge->rsoc = ((~compliment) & 0xFFFF) + 1;
		fuelgauge->rsoc = (fuelgauge->rsoc * (-10000)) / (0x1 << 14);
	} else {
		fuelgauge->rsoc = compliment & 0x7FFF;
		fuelgauge->rsoc = ((fuelgauge->rsoc * 10000) / (0x1 << 14));
	}

err:
	mutex_unlock(&fuelgauge->fg_lock);
	return ret;
}

static bool s2mf301_get_bat_charging(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 data = 0;

	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_STATUS, &data);
	return (data & (1 << 5)) ? true : false;
}

#if IS_ENABLED(TEMP_COMPEN)
static int s2mf301_get_soc_r(struct s2mf301_fuelgauge_data *fuelgauge)
{
	 u8 data[2], check_data[2];
	 u16 compliment;
	 int soc_r = 0, i;

	for (i = 0; i < 50; i++) {
		if (s2mf301_bulk_read(fuelgauge->i2c, S2MF301_REG_SOC_R, TWO_BYTES, data) < 0)
			goto err;

		if (s2mf301_bulk_read(fuelgauge->i2c, S2MF301_REG_SOC_R, TWO_BYTES, check_data) < 0)
			goto err;

		if ((data[0] == check_data[0]) && (data[1] == check_data[1])) {
			dev_dbg(&fuelgauge->i2c->dev,
					"%s: data0 (%d) data1 (%d)\n", __func__, data[0], data[1]);
			break;
		}
	}

	compliment = (data[1] << 8) | (data[0]);
	if (compliment & (0x1 << 15)) {
		/* Negative */
		soc_r = ((~compliment) & 0xFFFF) + 1;
		soc_r = (soc_r * (-10000)) / (0x1 << 14);
	} else {
		soc_r = compliment & 0x7FFF;
		soc_r = ((soc_r * 10000) / (0x1 << 14));
	}

	return soc_r;
err:
	return -EINVAL;
}

static bool s2mf301_get_vm_status(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 data = 0;

	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_STATUS, &data);

	return (data & (1 << 6)) ? true : false;
}

static void s2mf301_use_saved_soc(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 data[2], soc_i2c = 0;
	int ui_soc = 0, update_soc = 0;
	int i;

	s2mf301_bulk_read(fuelgauge->i2c, S2MF301_REG_SOC_R_SAVE, TWO_BYTES, data);

	/* Only if there is a saved SOC */
	if (data[1] != 0)
		return;

	ui_soc = (data[1] << 8) | (data[0]);
#if defined(CONFIG_DELETE_UI100_WA)
	if (fuelgauge->temperature < fuelgauge->low_temp_limit) {
		pr_info("%s: temperature is low! use saved UI SOC(%d) for mapping, data[1] = 0x%02x, data[0] = 0x%02x\n",
				__func__, ui_soc, data[1], data[0]);
#else
	if (fuelgauge->temperature < fuelgauge->low_temp_limit || ui_soc == 100) {
		pr_info("%s: temperature is low or UI soc 100!, use saved UI SOC(%d) for mapping, data[1] = 0x%02x, data[0] = 0x%02x\n",
				__func__, ui_soc, data[1], data[0]);
#endif
		fuelgauge->ui_soc = ui_soc;
		fuelgauge->capacity_old = ui_soc;
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
		fuelgauge->scaled_soc = ui_soc * 10;
#endif

		/* allow SOC increase */
		s2mf301_fg_update_reg_byte(fuelgauge, S2MF301_REG_VM, TEMP_COMPEN_INC_OK_EN, TEMP_COMPEN_INC_OK_EN);

		if (ui_soc == 100)
			update_soc = 0xFFFF;
		else
			update_soc = (ui_soc * (0x1 << 16)) / 100;

		pr_info("%s : uisoc(%d) => update_soc(0x%04x)\n", __func__, ui_soc, update_soc);

		/* SOC_R WRITE_EN */
		data[0] = (update_soc & 0x00FF) | 0x0001;
		data[1] = (update_soc & 0xFF00) >> 8;

		for (i = 0; i < 5; i++) {
			s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_SOC_R_I2C + 1, data[1]);
			usleep_range(1000, 1100);
			s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_SOC_R_I2C + 1, &soc_i2c);
			pr_info("%s: 0x8F write check!(read:0x%02x, write:0x%02x)! soc update!\n", __func__, soc_i2c, data[1]);
		}

		if (soc_i2c == data[1])
			s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_SOC_R_I2C, data[0]);
		else
			pr_info("%s: 0x8F write fail(read:0x%02x, write:0x%02x)! skip soc update!\n", __func__, soc_i2c, data[1]);

		msleep(300);

		/* not allow SOC increase  */
		s2mf301_fg_update_reg_byte(fuelgauge, S2MF301_REG_VM, 0x0, TEMP_COMPEN_INC_OK_EN);
	}
}

static int s2mf301_get_info_soc(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 data[2];
	int soc_r = 0, ui_soc = 0;

	if (fuelgauge->init_start)
		s2mf301_use_saved_soc(fuelgauge);

	/* get SOC_R */
	soc_r = s2mf301_get_soc_r(fuelgauge);
	if (soc_r < 0) {
		pr_err("%s: Failed to read SOC_R.\n", __func__);
		mutex_unlock(&fuelgauge->fg_lock);
		return -EINVAL;
	}

	/* save ui_soc value on first time */
	if (fuelgauge->init_start) {
		s2mf301_bulk_read(fuelgauge->i2c, S2MF301_REG_SOC_R_SAVE, TWO_BYTES, data);
		if ((fuelgauge->temperature >= fuelgauge->low_temp_limit) ||
				((fuelgauge->temperature < fuelgauge->low_temp_limit) && (data[1] != 0))) {
			fuelgauge->ui_soc = soc_r / 100;
			fuelgauge->capacity_old = soc_r / 100;
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
			fuelgauge->scaled_soc = fuelgauge->soc_r / 10;
#endif
		}
	}
	fuelgauge->init_start = false;

	/* Save UI SOC for maintain SOC, after low temperature reset */
	data[0] = fuelgauge->ui_soc;
	data[1] = 0;
	s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_SOC_R_SAVE, data[0]);
	s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_SOC_R_SAVE + 1, data[1]);

	/* Print UI SOC & saved value for debugging */
	s2mf301_bulk_read(fuelgauge->i2c, S2MF301_REG_SOC_R_SAVE, TWO_BYTES, data);
	ui_soc = (data[1] << 8) | (data[0]);
	pr_info("%s: saved UI SOC = %d, data[1] = 0x%02x, data[0] = 0x%02x\n",
			__func__, ui_soc, data[1], data[0]);

	return soc_r;
}

static void s2mf301_low_temp_relax(struct s2mf301_fuelgauge_data *fuelgauge)
{
	bool is_low_temp, is_soc_zero, is_bat_relax;

	/* Maintain UI SOC if battery is relaxing */
	is_low_temp = fuelgauge->temperature < fuelgauge->low_temp_limit;
	is_soc_zero = (fuelgauge->soc_r == 0) && (fuelgauge->rsoc > 500);
	is_bat_relax = ((fuelgauge->avg_curr > -60) && (fuelgauge->avg_curr < 50)) ||
		((fuelgauge->curr > -100) && (fuelgauge->curr < 50));

	if (is_low_temp && is_soc_zero && is_bat_relax) {
		fuelgauge->soc_r = fuelgauge->ui_soc * 100;
		fuelgauge->info.soc = fuelgauge->soc_r;
		fuelgauge->init_start = true;

		dev_info(&fuelgauge->i2c->dev,
				"%s: Maintain UI SOC if battery is relaxing SOC_R = %d, info.soc = %d\n",
				__func__, fuelgauge->soc_r, fuelgauge->info.soc);
	}
}
#endif

static bool s2mf301_check_reset_condition(struct s2mf301_fuelgauge_data *fuelgauge, u8 *OTP_52, u8 *OTP_53)
{
	u8 por_state, reg_1E, reg_OTP_52, reg_OTP_53;

	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_RESET, &por_state);
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_VOFFSET2, &reg_OTP_53);
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_VOFFSET1, &reg_OTP_52);
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_RESTART, &reg_1E);
	dev_err(&fuelgauge->i2c->dev,
			"%s: OTP 52(%02x) 53(%02x), current 52(%02x) 53(%02x), 0x1F(%02x), 0x1E(%02x)\n",
			__func__, fuelgauge->reg_OTP_52, fuelgauge->reg_OTP_53, reg_OTP_52,
			reg_OTP_53, por_state, reg_1E);

	*OTP_52 = reg_OTP_52;
	*OTP_53 = reg_OTP_53;

	return (fuelgauge->reg_OTP_52 != reg_OTP_52 || fuelgauge->reg_OTP_53 != reg_OTP_53) ||
			((por_state != 0x00 || reg_1E != 0x03) && (fuelgauge->age_reset_status == 0));
}

static void s2mf301_otp_redump_reset(struct s2mf301_fuelgauge_data *fuelgauge)
{
	/* FG OTP redump & reset */
	s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_RESET, 0x40);
	msleep(50);
	s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_RESET, 0x01);
	usleep_range(10000, 11000);
}

static int s2mf301_runtime_reset_wa(struct s2mf301_fuelgauge_data *fuelgauge)
{
	int ret = 0;
	u8 reg_OTP_52 = 0, reg_OTP_53 = 0;
	union power_supply_propval value = {0,};
#if IS_ENABLED(CONFIG_CHARGER_S2MF301)
	enum power_supply_property psp;
	bool charging_enabled = false;
#endif

	mutex_lock(&fuelgauge->fg_lock);

	if (fuelgauge->probe_done == false)
		goto runtime_reset_out;

	/* reset condition check */
	if (!s2mf301_check_reset_condition(fuelgauge, &reg_OTP_52, &reg_OTP_53))
		goto runtime_reset_out;
	if (!s2mf301_check_reset_condition(fuelgauge, &reg_OTP_52, &reg_OTP_53))
		goto runtime_reset_out;

	/* check charging enable */
#if IS_ENABLED(CONFIG_CHARGER_S2MF301)
	psp = (enum power_supply_property)POWER_SUPPLY_EXT_PROP_CHARGING_ENABLED;
	ret = psy_do_property(fuelgauge->pdata->charger_name, get, psp, value);
	if (ret < 0)
		pr_err("%s: Fail to execute property\n", __func__);
	charging_enabled = value.intval;

	value.intval = S2M_BAT_CHG_MODE_CHARGING_OFF;
	psp = (enum power_supply_property)POWER_SUPPLY_EXT_PROP_CHARGING_ENABLED;
	ret = psy_do_property(fuelgauge->pdata->charger_name, set, psp, value);
	if (ret < 0)
		pr_err("%s: Fail to execute property\n", __func__);
#endif

	s2mf301_otp_redump_reset(fuelgauge);

	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_VOFFSET2, &reg_OTP_53);
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_VOFFSET1, &reg_OTP_52);
	if (fuelgauge->reg_OTP_52 != reg_OTP_52 || fuelgauge->reg_OTP_53 != reg_OTP_53) {
		dev_err(&fuelgauge->i2c->dev,
				"1st reset after %s: OTP 52(%02x) 53(%02x) current 52(%02x) 53(%02x)\n",
				__func__, fuelgauge->reg_OTP_52, fuelgauge->reg_OTP_53, reg_OTP_52, reg_OTP_53);

		s2mf301_otp_redump_reset(fuelgauge);

		s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_VOFFSET2, &reg_OTP_53);
		s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_VOFFSET1, &reg_OTP_52);
		dev_err(&fuelgauge->i2c->dev,
				"2nd reset after %s: OTP 52(%02x) 53(%02x) current 52(%02x) 53(%02x)\n",
				__func__, fuelgauge->reg_OTP_52, fuelgauge->reg_OTP_53, reg_OTP_52, reg_OTP_53);
	} else {
		dev_err(&fuelgauge->i2c->dev, "%s: 0x1F or 0x1E value changed\n", __func__);
	}

	dev_info(&fuelgauge->i2c->dev, "%s: FG OTP redump & reset\n", __func__);

	if (fuelgauge->ui_soc == 0)
		s2mf301_reset_fg(fuelgauge);
	else
		s2mf301_fix_rawsoc_reset_fg(fuelgauge);

	/* Mark FG reset */
	s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_RESET, 0x00);

#if IS_ENABLED(CONFIG_CHARGER_S2MF301)
	/* Recover charger status after f.g reset */
	if (charging_enabled) {
		value.intval = S2M_BAT_CHG_MODE_CHARGING;

		psp = (enum power_supply_property)POWER_SUPPLY_EXT_PROP_CHARGING_ENABLED;
		ret = psy_do_property(fuelgauge->pdata->charger_name, set, psp, value);
		if (ret < 0)
			pr_err("%s: Fail to execute property\n", __func__);
	}
#endif

runtime_reset_out:
	mutex_unlock(&fuelgauge->fg_lock);
	return ret;
}

static int s2mf301_get_compen_soc(struct s2mf301_fuelgauge_data *fuelgauge)
{
	int temp_i2c = 0;

	mutex_lock(&fuelgauge->fg_lock);

	if (fuelgauge->pdata->use_external_temp && fuelgauge->probe_done) {
		int ret = 0;
		union power_supply_propval value = {0,};

		/* get battery temperature */
		ret = psy_do_property("battery", get, POWER_SUPPLY_PROP_TEMP, value);
		if (ret < 0) {
			pr_err("%s: Fail to execute property. Use FG temperature\n", __func__);
			fuelgauge->temperature = s2mf301_get_temperature(fuelgauge);
		} else {
			fuelgauge->temperature = value.intval;
			temp_i2c = (fuelgauge->temperature / 10) & 0xFF;
			pr_info("%s: temperature from battery: %d\n", __func__, fuelgauge->temperature);

			/* use system temperature */
			s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_TEMP_I2C, (u8)temp_i2c);
		}
	} else
		fuelgauge->temperature = s2mf301_get_temperature(fuelgauge);

	fuelgauge->bat_charging = s2mf301_get_bat_charging(fuelgauge);
#if IS_ENABLED(TEMP_COMPEN)
	fuelgauge->vm_status = s2mf301_get_vm_status(fuelgauge);
	fuelgauge->soc_r = s2mf301_get_info_soc(fuelgauge);

	dev_info(&fuelgauge->i2c->dev,
			"%s: current_soc (%d), compen_soc (%d), previous_soc (%d), FG_mode(%s)\n", __func__,
			fuelgauge->rsoc, fuelgauge->soc_r, fuelgauge->info.soc, mode_to_str[fuelgauge->mode]);

	fuelgauge->info.soc = fuelgauge->soc_r;
#else
	dev_info(&fuelgauge->i2c->dev,
			"%s: current_soc (%d), previous_soc (%d), FG_mode(%s)\n", __func__,
			fuelgauge->rsoc, fuelgauge->info.soc, mode_to_str[fuelgauge->mode]);

	fuelgauge->info.soc = fuelgauge->rsoc;
#endif

	mutex_unlock(&fuelgauge->fg_lock);

	return fuelgauge->info.soc;
}

static int s2mf301_fg_set_mode(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 fg_mode_reg = 0;
	int ret = 0, float_voltage = 0;
	union power_supply_propval value = {0,};
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	bool is_high_soc;
#endif
	bool is_float_voltage, is_vm_current, is_cc_current;

	mutex_lock(&fuelgauge->fg_lock);

#if IS_ENABLED(CONFIG_CHARGER_S2MF301)
	ret = psy_do_property(fuelgauge->pdata->charger_name, get, POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE, value);
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	if (ret < 0) {
		pr_err("%s: Fail to execute property\n", __func__);
		float_voltage = fuelgauge->pdata->float_voltage;
	} else
		float_voltage = value.intval;
#else
	if (ret < 0) {
		pr_err("%s: Fail to execute property\n", __func__);
		float_voltage = 4450;
	} else
		float_voltage = value.intval;
#endif
#else
	float_voltage = 4450;
#endif

	float_voltage = (float_voltage * 996) / 1000;

	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_ITH, &fg_mode_reg);

#if IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
	dev_info(&fuelgauge->i2c->dev,
		"%s: UI SOC=%d, is_charging=%d, avg_vbat=%d, float_voltage=%d, avg_current=%d, 0x4A=0x%02x\n",
		__func__, fuelgauge->ui_soc, fuelgauge->is_charging, fuelgauge->avg_vbat, float_voltage,
		fuelgauge->avg_curr, fg_mode_reg);
#else
	dev_info(&fuelgauge->i2c->dev,
		"%s: UI SOC=%d, scaled_soc=%d, is_charging=%d, avg_vbat=%d, float_voltage=%d, avg_current=%d, 0x4A=0x%02x\n",
		__func__, fuelgauge->ui_soc, fuelgauge->scaled_soc, fuelgauge->is_charging, fuelgauge->avg_vbat,
		float_voltage, fuelgauge->avg_curr, fg_mode_reg);

	is_high_soc = fuelgauge->scaled_soc >= SCALED_SOC;
#endif
	is_float_voltage = fuelgauge->avg_vbat > float_voltage;
	is_vm_current = fuelgauge->avg_curr > 50 && fuelgauge->avg_curr < s2mf301_fg_check_current_level(fuelgauge);
	is_cc_current = fuelgauge->avg_curr < -50 || fuelgauge->avg_curr >= s2mf301_fg_check_current_level(fuelgauge);

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	if (fuelgauge->is_charging && (is_high_soc || (is_float_voltage && is_vm_current))) {
#else
	if (fuelgauge->is_charging && is_float_voltage && is_vm_current) {
#endif
		if (fuelgauge->mode == CURRENT_MODE) { /* switch to VOLTAGE_MODE */
			fuelgauge->mode = HIGH_SOC_VOLTAGE_MODE;

			s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_ITH, ITH_7_0_MASK);
			s2mf301_fg_update_reg_byte(fuelgauge, S2MF301_REG_ITH + 1, ITH_10_8_MASK, ITH_10_8_MASK);

			dev_info(&fuelgauge->i2c->dev, "%s: FG is in high soc voltage mode\n", __func__);
		}
	} else if (is_cc_current) {
		if (fuelgauge->mode == HIGH_SOC_VOLTAGE_MODE) {
			fuelgauge->mode = CURRENT_MODE;

			s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_ITH, 0x10);
			s2mf301_fg_update_reg_byte(fuelgauge, S2MF301_REG_ITH + 1, 0x0, ITH_10_8_MASK);

			dev_info(&fuelgauge->i2c->dev, "%s: FG is in current mode\n", __func__);
		}
	}

	mutex_unlock(&fuelgauge->fg_lock);

	return fuelgauge->mode;
}

static void s2mf301_low_voltage_wa(struct s2mf301_fuelgauge_data *fuelgauge)
{
#if IS_ENABLED(TEMP_COMPEN)
	int soc = fuelgauge->soc_r;
#else
	int soc = fuelgauge->rsoc;
#endif
	u8 vm;

	mutex_lock(&fuelgauge->fg_lock);

	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_LVBAT_TH0, &vm);

	if (fuelgauge->temperature > fuelgauge->low_temp_limit) {
		if (vm == S2MF301_LTEMP_VM0) {
			pr_info("%s, Normal Temperature, Change VM value\n", __func__);

			s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_LVBAT_TH0, S2MF301_NTEMP_VM0);
			s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_LVBAT_TH1, S2MF301_NTEMP_VM1);
		}

		if ((fuelgauge->avg_vbat < fuelgauge->low_voltage_limit) &&
				(fuelgauge->avg_curr < -50) && (soc > 300)) {
			dev_info(&fuelgauge->i2c->dev, "%s: Low voltage WA. Make rawsoc 0\n", __func__);

			s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_SOC_I2C, 0x07);

			/* Dumpdone. Re-calculate SOC */
			s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_RESTART, 0x0F);
			msleep(300);

			s2mf301_fg_update_reg_byte(fuelgauge, S2MF301_REG_SOC_I2C, 0x0, SOC_FORCE_EN_MASK);
		}
	} else {
		if (vm == S2MF301_NTEMP_VM0) {
			pr_info("%s, Low Temperature, Change VM value\n", __func__);

			s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_LVBAT_TH0, S2MF301_LTEMP_VM0);
			s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_LVBAT_TH1, S2MF301_LTEMP_VM1);
		}

		if ((fuelgauge->avg_vbat < fuelgauge->low_voltage_limit_lowtemp) &&
				(fuelgauge->avg_curr < -50) && (fuelgauge->info.soc > 100)) {
			dev_info(&fuelgauge->i2c->dev, "%s: Low voltage WA. Make UI SOC 0\n", __func__);
			/* Make report SOC 0% */
			fuelgauge->info.soc = 0;
#if IS_ENABLED(TEMP_COMPEN)
			fuelgauge->soc_r = 0;
#endif
		}
	}

	mutex_unlock(&fuelgauge->fg_lock);
}

static void s2mf301_fg_monitor(struct s2mf301_fuelgauge_data *fuelgauge)
{
	int ret = 0, info_soc = 0, mode = 0, rsoc = 0;
	union power_supply_propval value = {0,};

	/* get UI SOC from battery */
	ret = psy_do_property("battery", get, POWER_SUPPLY_PROP_CAPACITY, value);
	if (ret < 0) {
		pr_err("%s: Fail to execute property.\n", __func__);
		value.intval = 0;
	}
	fuelgauge->ui_soc = value.intval;

	/* check runtime reset */
	if (s2mf301_runtime_reset_wa(fuelgauge) < 0) {
		pr_err("%s: Fail to execute runtime reset W/A.\n", __func__);
		goto monitor_err;
	}

	/* get rsoc */
	rsoc = s2mf301_get_rsoc(fuelgauge);
	if (rsoc < 0) {
		pr_err("%s: Fail to get rsoc.\n", __func__);
		goto monitor_err;
	}

	fuelgauge->avg_curr = s2mf301_get_avgcurrent(fuelgauge);
	fuelgauge->avg_vbat = s2mf301_get_avgvbat(fuelgauge);
	fuelgauge->vbat = s2mf301_get_vbat(fuelgauge);
	fuelgauge->curr = s2mf301_get_current(fuelgauge);
	fuelgauge->soh = s2mf301_get_soh(fuelgauge);

	info_soc = s2mf301_get_compen_soc(fuelgauge);
	if (info_soc < 0) {
		pr_err("%s: Fail to get compen_soc.\n", __func__);
		goto monitor_err;
	}

	mode = s2mf301_fg_set_mode(fuelgauge);
	if (mode < 0) {
		pr_err("%s: Fail to set fg mode.\n", __func__);
		goto monitor_err;
	}

	pr_info("%s: info.soc = %d, mode = %d\n", __func__, info_soc, mode);
	pr_info("%s: Chg_stat = %d, SOC_M = %d, avbVBAT = %d, avgCURR = %d, avgTEMP = %d\n", __func__,
		fuelgauge->bat_charging, fuelgauge->rsoc,
		fuelgauge->avg_vbat, fuelgauge->avg_curr, fuelgauge->temperature);

#if IS_ENABLED(TEMP_COMPEN)
	s2mf301_low_temp_relax(fuelgauge);

	pr_info("%s: VM = %d, SOC_R = %d ", __func__,
		fuelgauge->vm_status, fuelgauge->soc_r);
#endif

	s2mf301_low_voltage_wa(fuelgauge);

	fuelgauge->raw_soc = min(fuelgauge->info.soc, 10000);
	fuelgauge->bd_raw_soc = rsoc;

monitor_err:
	pr_info("%s: Chg_stat = %d, SOC_M = %d, avbVBAT = %d, avgCURR = %d, avgTEMP = %d\n", __func__,
		fuelgauge->bat_charging, fuelgauge->rsoc,
		fuelgauge->avg_vbat, fuelgauge->avg_curr, fuelgauge->temperature);
#if IS_ENABLED(TEMP_COMPEN)
	pr_info("%s: VM = %d, SOC_R = %d ", __func__,
		fuelgauge->vm_status, fuelgauge->soc_r);
#endif
}

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
static void s2mf301_set_trim_5mohm(struct s2mf301_fuelgauge_data *fuelgauge)
{
	u8 temp_58 = 0, temp_59 = 0, temp_5a = 0, temp_5b = 0, temp = 0;
	u32 cslope = 0, coffset = 0;
	u32 cal_val = 5000;

/* Read registers */
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_CSLOPE1, &temp_58);
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_CSLOPE2, &temp_59);
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_COFFSET1, &temp_5a);
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_COFFSET2, &temp_5b);

/* set current slope
 *	Val(20bit ) = ( 0x5B[7:4] << 16) + ( 0x59 [7:0] << 8) + ( 0x58[7:0])
 */
	cslope = ((temp_5b & 0xF0) << 12) | (temp_59 << 8) | temp_58;
/* Set current offset
 *	Val(12bit ) = ( 0x5B[3:0] << 8) + ( 0x5A[7:0]
 */
	coffset = ((temp_5b & 0x0F) << 8) | temp_5a;

	pr_info("%s: before cslope = 0x%x, coffset = 0x%x", __func__,
		cslope, coffset);

	cslope = (cslope ^ 0xFFFFF) + 1;
	cslope = cslope * 1000 * 2 / cal_val;
	cslope = (cslope ^ 0xFFFFF) + 1;

	if (coffset & (1 << 11)) {
		coffset = (coffset ^ 0xFFF) + 1;
		coffset = coffset * 1000 * 2 / cal_val;
		coffset = (coffset ^ 0xFFF) + 1;
	} else
		coffset = coffset * 1000 * 2 / cal_val;

/* Set registers : 0x58, 0x59, 0x5B, 0x5A */
	s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_CSLOPE1, (cslope & 0xFF));
	s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_CSLOPE2, (cslope & 0xFF00) >> 8);

	temp = ((cslope & 0xF0000) >> 12) | ((coffset & 0xF00) >> 8);
	s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_COFFSET2, temp);
	s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_COFFSET1, (coffset & 0xFF));

	/* Check written value */
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_CSLOPE1, &temp_58);
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_CSLOPE2, &temp_59);
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_COFFSET1, &temp_5a);
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_COFFSET2, &temp_5b);

	cslope = ((temp_5b & 0xF0) << 12) | (temp_59 << 8) | temp_58;
	coffset = ((temp_5b & 0x0F) << 8) | temp_5a;

	pr_info("%s: after cslope = 0x%x, coffset = 0x%x", __func__,
		cslope, coffset);
}

static int s2mf301_fg_aging_check(
		struct s2mf301_fuelgauge_data *fuelgauge, int step)
{
	u8 batcap0 = 0, batcap1 = 0, batcap2 = 0, batcap3 = 0;
	union power_supply_propval value = {0,};
	int charging_enabled = 0;

	fuelgauge->fg_age_step = step;
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_BATCAP_OCV, &batcap0);
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_BATCAP_OCV + 1, &batcap1);
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_BATCAP, &batcap2);
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_BATCAP + 1, &batcap3);

	pr_info("%s: [Long life] orig. batcap : %02x, %02x, %02x, %02x , fg_age_step data : %02x, %02x, %02x, %02x\n",
		__func__, batcap0, batcap1, batcap2, batcap3,
		fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[0],
		fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[1],
		fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[2],
		fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[3]);

	if ((batcap0 != fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[0]) ||
		(batcap1 != fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[1]) ||
		(batcap2 != fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[2]) ||
		(batcap3 != fuelgauge->age_data_info[fuelgauge->fg_age_step].batcap[3])) {

		pr_info("%s: [Long life] reset gauge for age forecast , step[%d]\n", __func__, fuelgauge->fg_age_step);

		fuelgauge->age_reset_status = 1;
		s2mf301_fg_update_reg_byte(fuelgauge, S2MF301_REG_RESET, JIGB_MASK, JIGB_MASK);

		/* check charging enable */
		psy_do_property(fuelgauge->pdata->charger_name, get, POWER_SUPPLY_EXT_PROP_CHARGING_ENABLED, value);
		charging_enabled = value.intval;

		if (charging_enabled) {
			pr_info("%s: [Long life] disable charger for reset gauge age forecast\n",
				__func__);
			value.intval = S2M_BAT_CHG_MODE_CHARGING_OFF;
			psy_do_property(fuelgauge->pdata->charger_name, set, POWER_SUPPLY_EXT_PROP_CHARGING_ENABLED, value);
		}

		s2mf301_reset_fg(fuelgauge);
#if IS_ENABLED(TEMP_COMPEN)
		fuelgauge->init_start = true;
#endif

		if (charging_enabled) {
			psy_do_property("battery", get, POWER_SUPPLY_PROP_STATUS, value);
			charging_enabled = value.intval;

			if (charging_enabled == 1) { /* POWER_SUPPLY_STATUS_CHARGING 1 */
				pr_info("%s: [Long life] enable charger for reset gauge age forecast\n",
					__func__);
				value.intval = S2M_BAT_CHG_MODE_CHARGING;
				psy_do_property(fuelgauge->pdata->charger_name,
					set, POWER_SUPPLY_EXT_PROP_CHARGING_ENABLED, value);
			}
		}

		s2mf301_fg_update_reg_byte(fuelgauge, S2MF301_REG_RESET, 0x0, JIGB_MASK);
		fuelgauge->age_reset_status = 0;

		return 1;
	}
	return 0;
}

/* capacity is 0.1% unit */
static int s2mf301_fg_get_scaled_capacity(
		struct s2mf301_fuelgauge_data *fuelgauge, int rsoc)
{
	int rawsoc, scaled_soc;

	rawsoc = scaled_soc = rsoc;

	scaled_soc = (scaled_soc < fuelgauge->pdata->capacity_min) ?
		0 : ((scaled_soc - fuelgauge->pdata->capacity_min) * 1000 /
		(fuelgauge->capacity_max - fuelgauge->pdata->capacity_min));

	fuelgauge->scaled_soc = scaled_soc;

	dev_info(&fuelgauge->i2c->dev,
			"%s: capacity_max(%d) scaled capacity(%d.%d), raw_soc(%d.%d)\n",
			__func__, fuelgauge->capacity_max,
			scaled_soc / 10, scaled_soc % 10, rawsoc / 10, rawsoc % 10);

	return scaled_soc;
}

/* capacity is integer */
static int s2mf301_fg_get_atomic_capacity(
		struct s2mf301_fuelgauge_data *fuelgauge, int soc)
{
	int ui_soc = soc;

	if (fuelgauge->pdata->capacity_calculation_type &
			SEC_FUELGAUGE_CAPACITY_TYPE_ATOMIC) {
		if (fuelgauge->capacity_old < ui_soc)
			ui_soc = fuelgauge->capacity_old + 1;
		else if (fuelgauge->capacity_old > ui_soc)
			ui_soc = fuelgauge->capacity_old - 1;
	}

	/* keep SOC stable in abnormal status */
	if (fuelgauge->pdata->capacity_calculation_type &
			SEC_FUELGAUGE_CAPACITY_TYPE_SKIP_ABNORMAL) {
		if (!fuelgauge->is_charging &&
			fuelgauge->capacity_old < ui_soc) {
			dev_err(&fuelgauge->i2c->dev,
					"%s: capacity (old %d : new %d)\n",
					__func__, fuelgauge->capacity_old, ui_soc);
			ui_soc = fuelgauge->capacity_old;
		}
	}

	/* updated old capacity */
	fuelgauge->capacity_old = ui_soc;

	return ui_soc;
}

static int s2mf301_fg_check_capacity_max (
		struct s2mf301_fuelgauge_data *fuelgauge, int capacity_max)
{
	int cap_max, cap_min;

	cap_max = fuelgauge->pdata->capacity_max;
	cap_min =
		(fuelgauge->pdata->capacity_max - fuelgauge->pdata->capacity_max_margin);

	return (capacity_max < cap_min) ? cap_min :
		((capacity_max >= cap_max) ? cap_max : capacity_max);
}

#if defined(CONFIG_UI_SOC_PROLONGING)
static void s2mf301_fg_adjust_capacity_max(
	struct s2mf301_fuelgauge_data *fuelgauge, int curr_raw_soc)
{
	int diff = 0;

	if (fuelgauge->is_charging && fuelgauge->capacity_max_conv) {
		diff = curr_raw_soc - fuelgauge->prev_raw_soc;

		if ((diff >= 1) && (fuelgauge->capacity_max < fuelgauge->g_capacity_max)) {
			fuelgauge->capacity_max++;
		} else if ((fuelgauge->capacity_max >= fuelgauge->g_capacity_max) || (curr_raw_soc == 1000)) {
			fuelgauge->g_capacity_max = 0;
			fuelgauge->capacity_max_conv = false;
		}
		pr_info("%s: curr_raw_soc(%d) prev_raw_soc(%d) capacity_max_conv(%d) Capacity Max(%d | %d)\n",
			__func__, curr_raw_soc, fuelgauge->prev_raw_soc, fuelgauge->capacity_max_conv,
			fuelgauge->capacity_max, fuelgauge->g_capacity_max);
	}

	fuelgauge->prev_raw_soc = curr_raw_soc;
}

static void s2mf301_fg_calculate_dynamic_scale (
	struct s2mf301_fuelgauge_data *fuelgauge, int capacity, bool scale_by_full)
{
	int raw_soc_val;
	int min_cap = fuelgauge->pdata->capacity_max - fuelgauge->pdata->capacity_max_margin;
	int scaling_factor = 1;

	if ((capacity > 100) || ((capacity * 10) < min_cap)) {
		pr_err("%s: invalid capacity(%d)\n", __func__, capacity);
		return;
	}

	s2mf301_fg_monitor(fuelgauge);
	raw_soc_val = fuelgauge->raw_soc;
	if (raw_soc_val < 0) {
		pr_err("%s: failed to read raw soc\n", __func__);
		return;
	}
	raw_soc_val = (raw_soc_val) / 10;

	if (capacity < 100)
		fuelgauge->capacity_max_conv = false;  //Force full sequence , need to decrease capacity_max

	if ((raw_soc_val < min_cap) || (fuelgauge->capacity_max_conv)) {
		pr_info("%s: skip routine - raw_soc(%d), min_cap(%d), cap_max_conv(%d)\n",
				__func__, raw_soc_val, min_cap, fuelgauge->capacity_max_conv);
		return;
	}

	if (capacity == 100)
		scaling_factor = 2;

	fuelgauge->capacity_max = (raw_soc_val * 100 / (capacity + scaling_factor));
	fuelgauge->capacity_old = capacity;

	fuelgauge->capacity_max =
		s2mf301_fg_check_capacity_max(fuelgauge,
			fuelgauge->capacity_max);

	pr_info("%s: %d is used for capacity_max, capacity(%d)\n",
		__func__, fuelgauge->capacity_max, capacity);
	if ((capacity == 100) && !fuelgauge->capacity_max_conv && scale_by_full) {
		fuelgauge->capacity_max_conv = true;
		fuelgauge->g_capacity_max = 990;
		pr_info("%s: Goal capacity max %d\n", __func__, fuelgauge->g_capacity_max);
	}
}
#else
static void s2mf301_fg_calculate_dynamic_scale(
		struct s2mf301_fuelgauge_data *fuelgauge, int capacity)
{
	int raw_soc_val;
	int min_cap = fuelgauge->pdata->capacity_max - fuelgauge->pdata->capacity_max_margin;

	if ((capacity > 100) || ((capacity * 10) < min_cap)) {
		pr_err("%s: invalid capacity(%d)\n", __func__, capacity);
		return;
	}

	s2mf301_fg_monitor(fuelgauge);
	raw_soc_val = fuelgauge->raw_soc;
	if (raw_soc_val < 0) {
		pr_err("%s: failed to read raw soc\n", __func__);
		return;
	}

	raw_soc_val = raw_soc_val / 10;
	if (raw_soc_val < min_cap) {
		pr_info("%s: raw soc(%d) is very low, skip routine\n",
			__func__, raw_soc_val);
		return;
	}

	fuelgauge->capacity_max =
		(raw_soc_val * 100 / (capacity + 1));
	fuelgauge->capacity_old = capacity;

	fuelgauge->capacity_max =
		s2mf301_fg_check_capacity_max(fuelgauge,
		fuelgauge->capacity_max);

	pr_info("%s: %d is used for capacity_max, capacity(%d)\n",
		__func__, fuelgauge->capacity_max, capacity);
}
#endif

void s2mf301_fg_set_sys_voltage(struct s2mf301_fuelgauge_data *fuelgauge,
			int get_sys_vol)
{
	u8 temp = 0;

	if (get_sys_vol)	/* factory mode : 0x25 [7:4] = b1111 (Get SYS voltage) */
		s2mf301_fg_update_reg_byte(fuelgauge, S2MF301_REG_VBAT_I2C, 0xF0, 0xF0);
	else	/* normal mode : 0x25 [7:4] = b0101 (Get Battery voltage by I2C Control) */
		s2mf301_fg_update_reg_byte(fuelgauge, S2MF301_REG_VBAT_I2C, 0x50, 0xF0);

	pr_info("%s: SEC_BAT_INBAT_FGSRC_SWITCHING_OFF(%d) : 0x25 = %x\n",
			__func__, get_sys_vol, temp);
}

static int s2mf301_get_bat_id(int bat_id[], int bat_gpio_cnt)
{
	int battery_id = 0;
	int i = 0;

	for (i = (bat_gpio_cnt - 1); i >= 0; i--)
		battery_id += bat_id[i] << i;

	return battery_id;
}

static void s2mf301_reset_bat_id(struct s2mf301_fuelgauge_data *fuelgauge)
{
	int bat_id[BAT_GPIO_NO] = {0, };
	int i = 0;

	for (i = 0; i < fuelgauge->pdata->bat_gpio_cnt; i++)
		bat_id[i] = gpio_get_value(fuelgauge->pdata->bat_id_gpio[i]);

	fuelgauge->battery_id =
			s2mf301_get_bat_id(bat_id, fuelgauge->pdata->bat_gpio_cnt);
}

static void s2mf301_fg_bd_log(struct s2mf301_fuelgauge_data *fuelgauge)
{
	memset(fuelgauge->d_buf, 0x0, sizeof(fuelgauge->d_buf));

	snprintf(fuelgauge->d_buf + strlen(fuelgauge->d_buf), sizeof(fuelgauge->d_buf) - strlen(fuelgauge->d_buf),
		"%d,%d,%d",
		fuelgauge->bd_vfocv,
		fuelgauge->bd_raw_soc,
		fuelgauge->capacity_max);
}

static void s2mf301_fg_reset_capacity_by_jig_connection(struct s2mf301_fuelgauge_data *fuelgauge)
{
	/* TODO : model data version check */
	u8 data = 0;

	/* set model data version 0xF for next boot up initializing fuelgague */
	s2mf301_fg_update_reg_byte(fuelgauge, S2MF301_REG_FG_ID, FG_ID_MASK, FG_ID_MASK);

	pr_info("%s: set Model data version (0x%x)\n", __func__, data & 0x0F);
}

static void s2mf301_restart_gauging(struct s2mf301_fuelgauge_data *fuelgauge)
{
	pr_info("%s: Re-calculate SOC and voltage\n", __func__);

	s2mf301_fg_write_reg_byte(fuelgauge, S2MF301_REG_RESTART, 0x0F);
	msleep(1000);
}

static int s2mf301_get_uisoc(struct s2mf301_fuelgauge_data *fuelgauge)
{
	int raw_soc = 0, ui_soc = 0;

	s2mf301_fg_monitor(fuelgauge);
	raw_soc = fuelgauge->raw_soc;

	if (raw_soc < 0) {
		pr_err("%s: failed to get soc(%d), keep state(%d)\n",
				__func__, raw_soc / 10, fuelgauge->capacity_old);
		ui_soc = fuelgauge->capacity_old;
		goto return_ui_soc;
	}
	raw_soc = raw_soc / 10;

	/* get capacity_max, scaled_soc */
	if (fuelgauge->pdata->capacity_calculation_type &
			(SEC_FUELGAUGE_CAPACITY_TYPE_SCALE | SEC_FUELGAUGE_CAPACITY_TYPE_DYNAMIC_SCALE)) {
		raw_soc = s2mf301_fg_get_scaled_capacity(fuelgauge, raw_soc);
#if defined(CONFIG_UI_SOC_PROLONGING)
		s2mf301_fg_adjust_capacity_max(fuelgauge, raw_soc);
		raw_soc = s2mf301_fg_get_scaled_capacity(fuelgauge, raw_soc);
		if (raw_soc > 1020) {
			pr_info("%s: scaled capacity (%d) -> calculate dynamic scale\n", __func__, raw_soc);
			s2mf301_fg_calculate_dynamic_scale(fuelgauge, 100, false);
		}
#else
		raw_soc = s2mf301_fg_get_scaled_capacity(fuelgauge, raw_soc);
		if (raw_soc > 1010) {
			pr_info("%s: scaled capacity (%d) -> calculate dynamic scale\n", __func__, raw_soc);
			s2mf301_fg_calculate_dynamic_scale(fuelgauge, 100);
		}
#endif
	}

	/* capacity should be between 0% and 100% (0.1% degree) */
	if (raw_soc > 1000)
		raw_soc = 1000;
	if (raw_soc < 0)
		raw_soc = 0;
	fuelgauge->raw_capacity = raw_soc;

	/* get only integer part */
	ui_soc = raw_soc / 10;

	/* check whether doing the wake_unlock */
	if ((ui_soc > fuelgauge->pdata->fuel_alert_soc) && fuelgauge->is_fuel_alerted) {
		fg_wake_unlock(fuelgauge->fuel_alert_ws);
		s2mf301_fuelgauge_fuelalert_init(fuelgauge);
	}

#if defined(CONFIG_UI_SOC_PROLONGING)
	/* Check UI soc reached 100% from 99% , no need to adjust now */
	if ((ui_soc == 100) && (fuelgauge->capacity_old < 100) &&
			(fuelgauge->capacity_max_conv == true))
		fuelgauge->capacity_max_conv = false;
#endif

	/* (Only for atomic capacity)
	 * In initial time, capacity_old is 0.
	 * and in resume from sleep,
	 * capacity_old is too different from actual soc.
	 * should update capacity_old
	 * by ui_soc in booting or resume.
	 */
	if (fuelgauge->initial_update_of_soc &&
			(fuelgauge->temperature > fuelgauge->low_temp_limit)) {
		/* updated old capacity */
		fuelgauge->capacity_old = ui_soc;
		fuelgauge->initial_update_of_soc = false;
		pr_info("%s: ui soc first updated\n", __func__);
		goto return_ui_soc;
	}

	if (fuelgauge->pdata->capacity_calculation_type &
			(SEC_FUELGAUGE_CAPACITY_TYPE_ATOMIC |
			 SEC_FUELGAUGE_CAPACITY_TYPE_SKIP_ABNORMAL))
		ui_soc = s2mf301_fg_get_atomic_capacity(fuelgauge, ui_soc);
return_ui_soc:
	return ui_soc;
}
#endif

static int s2mf301_fg_get_property(struct power_supply *psy,
				enum power_supply_property psp,
				union power_supply_propval *val)
{
	struct s2mf301_fuelgauge_data *fuelgauge = power_supply_get_drvdata(psy);
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	enum power_supply_ext_property ext_psp = (enum power_supply_ext_property) psp;
#else
	enum s2m_power_supply_property s2m_psp = (enum s2m_power_supply_property) psp;
	int raw_soc = 0;
	u8 chg_limit_level = 0;
#endif

	switch ((int)psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		s2mf301_fg_test_read(fuelgauge->i2c);
		pr_info("[DEBUG]%s: POWER_SUPPLY_PROP_ONLINE\n", __func__);
		break;
	case POWER_SUPPLY_PROP_STATUS:
	case POWER_SUPPLY_PROP_CHARGE_FULL:
		return -ENODATA;
	case POWER_SUPPLY_PROP_CHARGE_COUNTER:
		val->intval = fuelgauge->pdata->capacity_full * fuelgauge->raw_capacity;
		break;
		/* Cell voltage (VCELL, mV) */
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		val->intval = s2mf301_get_vbat(fuelgauge);
		break;
		/* Additional Voltage Information (mV) */
	case POWER_SUPPLY_PROP_VOLTAGE_AVG:
		val->intval = s2mf301_get_avgvbat(fuelgauge);
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_OCV:
		val->intval = s2mf301_get_ocv(fuelgauge);
		break;
		/* Battery Temperature */
	case POWER_SUPPLY_PROP_TEMP:
		/* Target Temperature */
	case POWER_SUPPLY_PROP_TEMP_AMBIENT:
		val->intval = s2mf301_get_temperature(fuelgauge);
		break;
		/* Current (mA) */
	case POWER_SUPPLY_PROP_CURRENT_NOW:
		if (val->intval == S2M_BATTERY_CURRENT_UA)
			val->intval = s2mf301_get_current(fuelgauge) * 1000;
		else
			val->intval = s2mf301_get_current(fuelgauge);
		break;
		/* Average Current (mA) */
	case POWER_SUPPLY_PROP_CURRENT_AVG:
		if (val->intval == S2M_BATTERY_CURRENT_UA)
			val->intval = s2mf301_get_avgcurrent(fuelgauge) * 1000;
		else
			val->intval = s2mf301_get_avgcurrent(fuelgauge);
		break;
	case POWER_SUPPLY_PROP_SCOPE:
		val->intval = fuelgauge->mode;
		break;
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	case POWER_SUPPLY_PROP_ENERGY_NOW:
		switch (val->intval) {
		case SEC_BATTERY_CAPACITY_DESIGNED:
		case SEC_BATTERY_CAPACITY_FULL:
			val->intval = fuelgauge->pdata->capacity_full;
			break;
		case SEC_BATTERY_CAPACITY_ABSOLUTE:
		case SEC_BATTERY_CAPACITY_TEMPERARY:
		case SEC_BATTERY_CAPACITY_CURRENT:
		case SEC_BATTERY_CAPACITY_AGEDCELL:
		case SEC_BATTERY_CAPACITY_CYCLE:
			val->intval = 0;
			break;
		default:
			val->intval = -1;
			break;
		}
		break;
	case POWER_SUPPLY_PROP_CAPACITY:
		if (val->intval == SEC_FUELGAUGE_CAPACITY_TYPE_RAW) {
			s2mf301_fg_monitor(fuelgauge);
			val->intval = fuelgauge->raw_soc;
		} else if (val->intval == SEC_FUELGAUGE_CAPACITY_TYPE_CAPACITY_POINT) {
			val->intval = fuelgauge->raw_capacity % 10;
		} else if (val->intval == SEC_FUELGAUGE_CAPACITY_TYPE_DYNAMIC_SCALE) {
			val->intval = fuelgauge->raw_capacity;
		} else {
			val->intval = s2mf301_get_uisoc(fuelgauge);
			pr_info("%s: UI SOC from FG: %d%%\n", __func__, val->intval);
		}
		break;
	case POWER_SUPPLY_PROP_ENERGY_FULL:
		fuelgauge->soh = s2mf301_get_soh(fuelgauge);
		val->intval = fuelgauge->soh;
		break;
	case POWER_SUPPLY_PROP_ENERGY_FULL_DESIGN:
		val->intval = fuelgauge->capacity_max;
		break;
	case POWER_SUPPLY_EXT_PROP_MIN ... POWER_SUPPLY_EXT_PROP_MAX:
		switch ((int)ext_psp) {
		case POWER_SUPPLY_EXT_PROP_BATTERY_ID:
			if (!val->intval) {
				if (fuelgauge->pdata->bat_gpio_cnt > 0)
					s2mf301_reset_bat_id(fuelgauge);
				val->intval = fuelgauge->battery_id;
				pr_info("%s: bat_id_gpio = %d\n", __func__, val->intval);
			}
			break;
		case POWER_SUPPLY_EXT_PROP_BATT_DUMP:
			s2mf301_fg_bd_log(fuelgauge);
			val->strval = fuelgauge->d_buf;
			break;
		case POWER_SUPPLY_EXT_PROP_MONITOR_WORK:
			s2mf301_fg_test_read(fuelgauge->i2c);
			break;
#else
	case POWER_SUPPLY_PROP_ENERGY_FULL_DESIGN:
		s2mf301_read_reg(fuelgauge->i2c, 0x39, &chg_limit_level);
		pr_info("%s: chg_limit_level(%d)\n", __func__, chg_limit_level);
		val->intval = chg_limit_level;
		break;
	case POWER_SUPPLY_PROP_CAPACITY:
		s2mf301_fg_monitor(fuelgauge);
		raw_soc = fuelgauge->raw_soc / 10;

		if (raw_soc < 0) {
			pr_err("%s: failed to get soc(%d), keep state\n", __func__, raw_soc);
#if IS_ENABLED(TEMP_COMPEN)
			val->intval = fuelgauge->soc_r / 10;
#else
			val->intval = fuelgauge->rsoc / 10;
#endif
			break;
		}
		else if (raw_soc > 1000)
			val->intval = 1000;
		else
			val->intval = raw_soc;
		fuelgauge->raw_capacity = val->intval;
		pr_info("%s: capacity_full(%d), raw_capacity(%d)\n",
				__func__, fuelgauge->pdata->capacity_full, fuelgauge->raw_capacity);

		/* check whether doing the wake_unlock */
		if (((val->intval / 10) > fuelgauge->pdata->fuel_alert_soc) && fuelgauge->is_fuel_alerted) {
			fg_wake_unlock(fuelgauge->fuel_alert_ws);
			s2mf301_fuelgauge_fuelalert_init(fuelgauge);
		}
		break;
	case POWER_SUPPLY_S2M_PROP_MIN ... POWER_SUPPLY_S2M_PROP_MAX:
		switch ((int)s2m_psp) {
		case POWER_SUPPLY_S2M_PROP_SOH:
			val->intval = 100;
			break;
#endif
		default:
			return -EINVAL;
		}
		break;
	default:
		return -EINVAL;
	}
	return 0;
}

static int s2mf301_fg_set_property(struct power_supply *psy,
				enum power_supply_property psp,
				const union power_supply_propval *val)
{
	struct s2mf301_fuelgauge_data *fuelgauge = power_supply_get_drvdata(psy);
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	enum power_supply_ext_property ext_psp = (enum power_supply_ext_property) psp;
#else
	enum s2m_power_supply_property s2m_psp = (enum s2m_power_supply_property) psp;
	u8 chg_limit_level = 0;
#endif

	switch ((int)psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		fuelgauge->cable_type = val->intval;
		break;
	case POWER_SUPPLY_PROP_TEMP:
	case POWER_SUPPLY_PROP_TEMP_AMBIENT:
		s2mf301_set_temperature(fuelgauge, val->intval);
		break;
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	case POWER_SUPPLY_PROP_STATUS:
		if (val->intval == POWER_SUPPLY_STATUS_FULL)
			s2mf301_fg_aging_check(fuelgauge, fuelgauge->change_step);
		break;
	case POWER_SUPPLY_PROP_CHARGE_FULL:
		if (fuelgauge->pdata->capacity_calculation_type &
				SEC_FUELGAUGE_CAPACITY_TYPE_DYNAMIC_SCALE) {
#if defined(CONFIG_UI_SOC_PROLONGING)
			s2mf301_fg_calculate_dynamic_scale(fuelgauge, val->intval, true);
#else
			s2mf301_fg_calculate_dynamic_scale(fuelgauge, val->intval);
#endif
		}
		break;
	case POWER_SUPPLY_PROP_CAPACITY:
		if (val->intval == SEC_FUELGAUGE_CAPACITY_TYPE_RESET) {
			s2mf301_restart_gauging(fuelgauge);
			fuelgauge->initial_update_of_soc = true;
		}
		break;
	case POWER_SUPPLY_PROP_ENERGY_NOW:
		s2mf301_fg_reset_capacity_by_jig_connection(fuelgauge);
		break;
	case POWER_SUPPLY_PROP_ENERGY_FULL_DESIGN:
		dev_info(&fuelgauge->i2c->dev,
			"%s: capacity_max changed, %d -> %d\n",
			__func__, fuelgauge->capacity_max, val->intval);
		fuelgauge->capacity_max = s2mf301_fg_check_capacity_max(fuelgauge, val->intval);
		fuelgauge->initial_update_of_soc = true;
#if defined(CONFIG_UI_SOC_PROLONGING)
		fuelgauge->g_capacity_max = 990;
		fuelgauge->capacity_max_conv = true;
#endif
		break;
	case POWER_SUPPLY_PROP_CHARGE_EMPTY:
		break;
	case POWER_SUPPLY_PROP_ENERGY_AVG:
		break;
	case POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT:
		fuelgauge->topoff_current = val->intval;
		break;
	case POWER_SUPPLY_EXT_PROP_MIN ... POWER_SUPPLY_EXT_PROP_MAX:
		switch ((int)ext_psp) {
		case POWER_SUPPLY_EXT_PROP_FGSRC_SWITCHING:
			if ((val->intval == SEC_BAT_INBAT_FGSRC_SWITCHING_VBAT) ||
					(val->intval == SEC_BAT_FGSRC_SWITCHING_VBAT)) {
				s2mf301_fg_reset_capacity_by_jig_connection(fuelgauge);
				s2mf301_fg_set_sys_voltage(fuelgauge, 0);
				if (val->intval == SEC_BAT_INBAT_FGSRC_SWITCHING_VBAT)
					s2mf301_restart_gauging(fuelgauge);
				else
					msleep(1000);
				s2mf301_fg_test_read(fuelgauge->i2c);
			} else if ((val->intval == SEC_BAT_INBAT_FGSRC_SWITCHING_VSYS) ||
					(val->intval == SEC_BAT_FGSRC_SWITCHING_VSYS)) {
				s2mf301_fg_reset_capacity_by_jig_connection(fuelgauge);
				s2mf301_fg_set_sys_voltage(fuelgauge, 1);
				if (val->intval == SEC_BAT_INBAT_FGSRC_SWITCHING_VSYS)
					s2mf301_restart_gauging(fuelgauge);
				else
					msleep(1000);
				s2mf301_fg_test_read(fuelgauge->i2c);
			}
			break;
		case POWER_SUPPLY_EXT_PROP_FUELGAUGE_FACTORY:
			pr_info("%s:[DEBUG_FAC] fuelgauge\n", __func__);
			s2mf301_fg_reset_capacity_by_jig_connection(fuelgauge);
			s2mf301_fg_set_sys_voltage(fuelgauge, 1);
			break;
		case POWER_SUPPLY_EXT_PROP_UPDATE_BATTERY_DATA:
			fuelgauge->change_step = val->intval;
			break;
		case POWER_SUPPLY_EXT_PROP_CHARGING_ENABLED:
			if (val->intval == S2M_BAT_CHG_MODE_CHARGING)
				fuelgauge->is_charging = true;
			else
				fuelgauge->is_charging = false;
			break;
		case POWER_SUPPLY_EXT_PROP_MONITOR_WORK:
			break;
#if IS_ENABLED(CONFIG_SEC_FACTORY)
		case POWER_SUPPLY_EXT_PROP_AFC_TEST_FG_MODE:
			pr_info("%s, POWER_SUPPLY_EXT_PROP_AFC_TEST_FG_MODE(%d)\n", __func__, val->intval);
			if (val->intval) {
				s2mf301_restart_gauging(fuelgauge);
				fuelgauge->initial_update_of_soc = true;
			}
			break;
#endif
#else
	case POWER_SUPPLY_PROP_ENERGY_FULL_DESIGN:
		chg_limit_level = val->intval & 0xFF;
		s2mf301_fg_write_reg_byte(fuelgauge, 0x39, chg_limit_level);
		s2mf301_read_reg(fuelgauge->i2c, 0x39, &chg_limit_level);
		pr_info("%s: chg_limit_level(%d)\n", __func__, chg_limit_level);
		break;
	case POWER_SUPPLY_S2M_PROP_MIN ... POWER_SUPPLY_S2M_PROP_MAX:
		switch (s2m_psp) {
		case POWER_SUPPLY_S2M_PROP_CHARGING_ENABLED:
			if (val->intval)
				fuelgauge->is_charging = true;
			else
				fuelgauge->is_charging = false;
			break;
#endif
		default:
			return -EINVAL;
		}
		break;
	default:
		return -EINVAL;
	}

	return 0;
}

static void s2mf301_fg_isr_work(struct work_struct *work)
{
	struct s2mf301_fuelgauge_data *fuelgauge = container_of(work, struct s2mf301_fuelgauge_data, isr_work.work);
	u8 fg_status = 0;

	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_STATUS, &fg_status);
	dev_info(&fuelgauge->i2c->dev, "%s: fg_status(0x%x)\n", __func__, fg_status);

	fg_status &= LOW_VBAT_STATUS_MASK | LOW_SOC_STATUS_MASK;

	if (!fg_status) {
		pr_info("%s: SOC or Voltage is Good!\n", __func__);
		fuelgauge->is_fuel_alerted = false;
		fg_wake_unlock(fuelgauge->fuel_alert_ws);
		return;
	}

	if (fg_status & LOW_SOC_STATUS_MASK)
		pr_info("%s: Battery Level(SOC) is very Low!\n", __func__);

	if (fg_status & LOW_VBAT_STATUS_MASK) {
		int voltage = s2mf301_get_vbat(fuelgauge);
		pr_info("%s: Battery Votage is very Low! (%dmV)\n", __func__, voltage);
	}
}

static irqreturn_t s2mf301_fg_irq_thread(int irq, void *irq_data)
{
	struct s2mf301_fuelgauge_data *fuelgauge = irq_data;
	u8 fg_irq = 0;

	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_FG_INT, &fg_irq);
	dev_info(&fuelgauge->i2c->dev, "%s: fg_irq(0x%x)\n", __func__, fg_irq);

	if (fuelgauge->is_fuel_alerted)
		return IRQ_HANDLED;

	fg_wake_lock(fuelgauge->fuel_alert_ws);
	fuelgauge->is_fuel_alerted = true;
	schedule_delayed_work(&fuelgauge->isr_work, 0);

	return IRQ_HANDLED;
}

static int s2mf301_fg_irq_init(struct s2mf301_fuelgauge_data *fuelgauge)
{
	/*
	 * irq request
	 * if you need to add irq , please refer below code.
	 */
	int ret = 0;
	int irq_base = fuelgauge->irq_base;

	fuelgauge->irq_low_soc = irq_base + S2MF301_FG_IRQ_LOW_SOC;
	fuelgauge->irq_low_vbat = irq_base + S2MF301_FG_IRQ_LOW_VBAT;
	fuelgauge->irq_high_temp = irq_base + S2MF301_FG_IRQ_HIGH_TEMP;
	fuelgauge->irq_low_temp = irq_base + S2MF301_FG_IRQ_LOW_TEMP;
	REQUEST_THREAD_IRQ(fuelgauge->irq_low_soc, fuelgauge, "low_soc-irq", s2mf301_fg_irq_thread);
	REQUEST_THREAD_IRQ(fuelgauge->irq_low_vbat, fuelgauge, "low_vbat-irq", s2mf301_fg_irq_thread);
	REQUEST_THREAD_IRQ(fuelgauge->irq_high_temp, fuelgauge, "high_temp-irq", s2mf301_fg_irq_thread);
	REQUEST_THREAD_IRQ(fuelgauge->irq_low_temp, fuelgauge, "low_temp-irq", s2mf301_fg_irq_thread);

	return 0;
}

#if IS_ENABLED(CONFIG_OF)
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
static int s2mf301_fuelgauge_parse_dt(struct s2mf301_fuelgauge_data *fuelgauge)
{
	struct device_node *np = of_find_node_by_name(NULL, "s2mf301-fuelgauge");
	const u32 *p;
	int ret;
	int len, i, count;
	int battery_id = -1;
	int bat_id[BAT_GPIO_NO] = {0, };
	u8 reg = 0;

	if (np == NULL) {
		pr_err("%s: np NULL\n", __func__);
		goto err_parse_dt;
	}

	ret = of_property_read_u32(np, "fuelgauge,low_voltage_limit",
			&fuelgauge->low_voltage_limit);
	if (ret < 0) {
		pr_err("%s There is no low voltage limit. Use default(3450)\n",
				__func__);
		fuelgauge->low_voltage_limit = 3450;
	}

	ret = of_property_read_u32(np, "fuelgauge,low_voltage_limit_lowtemp",
			&fuelgauge->low_voltage_limit_lowtemp);
	if (ret < 0) {
		pr_err("%s There is no low voltage limit low temp. Use default(3100)\n",
				__func__);
		fuelgauge->low_voltage_limit_lowtemp = 3100;
	}

	/* battery gpio */
	fuelgauge->pdata->bat_gpio_cnt = sb_of_gpio_named_count(np, "fuelgauge,bat_id_gpio");
	/* not run if gpio cnt is less than 1 */
	if (fuelgauge->pdata->bat_gpio_cnt > 0) {
		pr_info("%s: Has %d bat_id_gpios\n", __func__, fuelgauge->pdata->bat_gpio_cnt);
		if (fuelgauge->pdata->bat_gpio_cnt > BAT_GPIO_NO) {
			pr_err("%s: bat_id_gpio, catch out-of bounds array read\n",
					__func__);
			fuelgauge->pdata->bat_gpio_cnt = BAT_GPIO_NO;
		}
		for (i = 0; i < fuelgauge->pdata->bat_gpio_cnt; i++) {
			fuelgauge->pdata->bat_id_gpio[i] = of_get_named_gpio(np, "fuelgauge,bat_id_gpio", i);
			if (fuelgauge->pdata->bat_id_gpio[i] >= 0) {
				bat_id[i] = gpio_get_value(fuelgauge->pdata->bat_id_gpio[i]);
				pr_info("%s: bat_id[%d] = %d\n", __func__, i, bat_id[i]);
			} else {
				pr_err("%s: error reading bat_id_gpio = %d\n",
						__func__, fuelgauge->pdata->bat_id_gpio[i]);
				bat_id[i] = 0;
			}
		}

		fuelgauge->battery_id =
			s2mf301_get_bat_id(bat_id, fuelgauge->pdata->bat_gpio_cnt);

		pr_info("%s: battery_id (gpio) = %d\n", __func__, fuelgauge->battery_id);

		p = of_get_property(np, "fuelgauge,bat_id_cutoff_level", &len);
		if (!p) {
			len = 4;
			fuelgauge->pdata->bat_id_cutoff_level =
				kzalloc(sizeof(*fuelgauge->pdata->bat_id_cutoff_level) * len, GFP_KERNEL);
			for (i = 0; i < 4; i++)
				fuelgauge->pdata->bat_id_cutoff_level[i] = 3;
		} else {
			len = len / sizeof(u32);
			fuelgauge->pdata->bat_id_cutoff_level =
				kzalloc(sizeof(*fuelgauge->pdata->bat_id_cutoff_level) * len, GFP_KERNEL);
			ret = of_property_read_u32_array(np, "fuelgauge,bat_id_cutoff_level",
					fuelgauge->pdata->bat_id_cutoff_level, len);
			for (i = 0; i < len; i++) {
				if (fuelgauge->pdata->bat_id_cutoff_level[i] >= 3450)
					fuelgauge->pdata->bat_id_cutoff_level[i] = 0;
				else if (fuelgauge->pdata->bat_id_cutoff_level[i] >= 3400)
					fuelgauge->pdata->bat_id_cutoff_level[i] = 1;
				else if (fuelgauge->pdata->bat_id_cutoff_level[i] >= 3350)
					fuelgauge->pdata->bat_id_cutoff_level[i] = 2;
				else
					fuelgauge->pdata->bat_id_cutoff_level[i] = 3;
			}
		}
		pr_info("%s: battery cutoff level setting value : %d\n", __func__,
				fuelgauge->pdata->bat_id_cutoff_level[fuelgauge->battery_id]);

		/* To calculate array len acc to no. of batt id GPIOs. Eg: 2 batt id gpio -> array len = 4 */
		count = 1 << fuelgauge->pdata->bat_gpio_cnt;
	} else {
		fuelgauge->battery_id = 0;
		count = 1;
	}

	/* FG data version */
	fuelgauge->pdata->data_ver = kzalloc(sizeof(*fuelgauge->pdata->data_ver) * count, GFP_KERNEL);
	if (!fuelgauge->pdata->data_ver) {
		pr_err("%s: failed to allocate memory for data_ver\n", __func__);
	} else {
		ret = of_property_read_u32_array(np, "fuelgauge,data_ver",
				fuelgauge->pdata->data_ver, count);
		if (ret < 0) {
			pr_err("%s error reading battery data_ver from dtsi,ret(%d)\n", __func__, ret);
			s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_FG_ID, &reg);
			fuelgauge->pdata->data_ver[fuelgauge->battery_id] = reg & 0x0F;
			pr_err("%s read battery data_ver from REG_FG_ID(%d)\n", __func__,
					fuelgauge->pdata->data_ver[fuelgauge->battery_id]);
		}
		pr_info("%s: battery data_ver: %d\n", __func__,
				fuelgauge->pdata->data_ver[fuelgauge->battery_id]);
	}

	ret = of_property_read_u32(np, "fuelgauge,fuel_alert_soc", &fuelgauge->pdata->fuel_alert_soc);
	if (ret < 0)
		pr_err("%s: error reading pdata->fuel_alert_soc %d\n", __func__, ret);

	ret = of_property_read_u32(np, "fuelgauge,capacity_calculation_type",
			&fuelgauge->pdata->capacity_calculation_type);
	if (ret < 0)
		pr_err("%s error reading capacity_calculation_type %d\n", __func__, ret);

	ret = of_property_read_u32(np, "fuelgauge,capacity_min",
			&fuelgauge->pdata->capacity_min);
	if (ret < 0)
		pr_err("%s error reading capacity_min %d\n", __func__, ret);

	ret = of_property_read_u32(np, "fuelgauge,capacity_max_margin",
			&fuelgauge->pdata->capacity_max_margin);
	if (ret < 0)
		pr_err("%s error reading capacity_max_margin %d\n", __func__, ret);

	ret = of_property_read_u32(np, "fuelgauge,capacity_max",
			&fuelgauge->pdata->capacity_max);
	if (ret < 0)
		pr_err("%s error reading capacity_max %d\n", __func__, ret);

	ret = of_property_read_u32(np, "fuelgauge,capacity_full",
			&fuelgauge->pdata->capacity_full);
	if (ret < 0)
		pr_err("%s error reading pdata->capacity_full %d\n",
				__func__, ret);

	fuelgauge->pdata->use_external_temp = of_property_read_bool(np,
			"fuelgauge,use_external_temp");

	fuelgauge->pdata->use_5mohm_fg_resistor = of_property_read_bool(np,
			"fuelgauge,use_5mohm_fg_resistor");

	np = of_find_node_by_name(NULL, "cable-info");
	if (!np) {
		pr_err("%s np NULL\n", __func__);
	} else {
		ret = of_property_read_u32(np, "full_check_current_1st",
				&fuelgauge->topoff_current);
		if (ret < 0) {
			pr_err("%s fail to get topoff current %d\n", __func__, ret);
			fuelgauge->topoff_current = 500;
		}
		pr_info("%s: topoff_current = %d\n", __func__, fuelgauge->topoff_current);
	}

	np = of_find_node_by_name(NULL, "battery");
	if (!np)
		pr_err("%s: np NULL\n", __func__);
	else {
		ret = of_property_read_string(np, "battery,charger_name",
				(char const **)&fuelgauge->pdata->charger_name);
		if (ret < 0)
			pr_err("%s error reading battery,charger_name\n", __func__);

		ret = of_property_read_u32(np, "battery,chg_float_voltage",
				(unsigned int *)&fuelgauge->pdata->float_voltage);
		if (ret) {
			pr_info("%s: chg_float_voltage is Empty\n", __func__);
			fuelgauge->pdata->float_voltage = 4450;
		}
	}

	/* get battery node */
	np = of_find_node_by_name(NULL, "battery_params");
	if (!np) {
		pr_err("%s: battery_params node NULL\n", __func__);
		goto err_parse_dt;
	}
	else {
		char prop_name[PROPERTY_NAME_SIZE];

		battery_id = fuelgauge->battery_id;
		snprintf(prop_name, PROPERTY_NAME_SIZE, "battery%d,%s", battery_id, "battery_data");

		if (!of_find_property(np, prop_name, NULL)) {
			pr_err("%s: no battery_id(%d) data\n", __func__, battery_id);
			/* get battery_id */
			battery_id = 0;
			if (of_property_read_u32(np, "battery,id", &battery_id) < 0)
				pr_err("%s: not battery,id property\n", __func__);
			pr_err("%s: use battery default id = %d\n", __func__, battery_id);
		}

		snprintf(prop_name, PROPERTY_NAME_SIZE, "battery%d,%s", battery_id, "battery_data");
		pr_err("%s: prop_name = %s\n", __func__, prop_name);

		of_get_property(np, prop_name, &len);
		pr_info("%s: length len= (%d)\n", __func__, len);

		fuelgauge->fg_num_age_step = len / sizeof(fg_age_data_info_t);
		pr_info("%s: fg_num_age_step = (%d)\n", __func__,
				fuelgauge->fg_num_age_step);

		fuelgauge->age_data_info = kzalloc(len, GFP_KERNEL);
		ret = of_property_read_u32_array(np, prop_name,
				(int *)fuelgauge->age_data_info, len/sizeof(int));

		pr_err("%s: [Long life] fuelgauge->fg_num_age_step %d\n",
				__func__, fuelgauge->fg_num_age_step);

		if ((sizeof(fg_age_data_info_t) * fuelgauge->fg_num_age_step) != len) {
			pr_err("%s: [Long life] variables and data in device tree doesn't match\n", __func__);
			WARN("%s: Long Life data mismatch Warning", __func__);
		}

		for (i = 0 ; i < fuelgauge->fg_num_age_step; i++) {
			pr_err("%s: [Long life] age_step = %d, table3[0] %d, table4[0] %d, batcap[0] %02x, designcap[0] %02x, batcap_ocv_new[0] %02x, soc_arr[0] %d, ocv_arr[0] %d, rRS_CC0 %02x, zadj_chg %02x\n",
					__func__, i,
					fuelgauge->age_data_info[i].battery_table3[0],
					fuelgauge->age_data_info[i].battery_table4[0],
					fuelgauge->age_data_info[i].batcap[0],
					fuelgauge->age_data_info[i].designcap[0],
					fuelgauge->age_data_info[i].batcap_ocv_new[0],
					fuelgauge->age_data_info[i].soc_arr_val[0],
					fuelgauge->age_data_info[i].ocv_arr_val[0],
					fuelgauge->age_data_info[i].rRS_CC0,
					fuelgauge->age_data_info[i].zadj_chg);
		}
		ret = of_property_read_u32(np, "battery,low_temp_limit", &fuelgauge->low_temp_limit);
		if (ret < 0) {
			pr_err("%s: There is no low temperature limit. Use default(100)\n", __func__);
			fuelgauge->low_temp_limit = 100;
		}
	}

	pr_info("%s DT file parsed successfully\n", __func__);
	return 0;

err_parse_dt:
	pr_info("%s DT file parsed fail\n", __func__);
	return -EINVAL;
}
#elif IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
static int s2mf301_fuelgauge_parse_dt(struct s2mf301_fuelgauge_data *fuelgauge)
{
	struct device_node *np = of_find_node_by_name(NULL, "s2mf301-fuelgauge");
	const u32 *p;
	int ret;
	int len, i;
	int battery_id = -1;

	if (np == NULL) {
		pr_err("%s: np NULL\n", __func__);
		goto err_parse_dt;
	}

	/* set battery_id as fixed value */
	fuelgauge->battery_id = 0;

	p = of_get_property(np, "fuelgauge,bat_id_cutoff_level", &len);
	if (!p) {
		fuelgauge->pdata->bat_id_cutoff_level =
			kzalloc(sizeof(*fuelgauge->pdata->bat_id_cutoff_level), GFP_KERNEL);
		fuelgauge->pdata->bat_id_cutoff_level[0] = 3300;
	} else {
		fuelgauge->pdata->bat_id_cutoff_level =
			kzalloc(sizeof(*fuelgauge->pdata->bat_id_cutoff_level), GFP_KERNEL);
		ret = of_property_read_u32(np, "fuelgauge,bat_id_cutoff_level",
				fuelgauge->pdata->bat_id_cutoff_level);
		if (ret < 0)
			pr_err("%s: error reading pdata->bat_id_cutoff_level %d\n", __func__, ret);
	}

	/* get fuel_alert_soc */
	ret = of_property_read_u32(np, "fuelgauge,fuel_alert_soc", &fuelgauge->pdata->fuel_alert_soc);
	if (ret < 0)
		pr_err("%s: error reading pdata->fuel_alert_soc %d\n", __func__, ret);

	/* get low_voltage_limit_lowtemp */
	ret = of_property_read_u32(np, "fuelgauge,low_voltage_limit_lowtemp", &fuelgauge->low_voltage_limit_lowtemp);
	if (ret < 0) {
		pr_err("%s There is no low voltage limit low temp. Use default(3100)\n", __func__);
		fuelgauge->low_voltage_limit_lowtemp = 3100;
	}

	/* get capacity_full */
	ret = of_property_read_u32(np, "fuelgauge,capacity_full", &fuelgauge->pdata->capacity_full);
	if (ret < 0)
		pr_err("%s error reading pdata->capacity_full %d\n", __func__, ret);

	/* get battery_param_ver */
	ret = of_property_read_u32(np, "fuelgauge,battery_param_ver", &fuelgauge->info.battery_param_ver);
	if (ret < 0) {
		fuelgauge->info.battery_param_ver = 0x03;
		pr_err("%s: There is no battery parameter version\n", __func__);
	}

	/* get battery node */
	np = of_find_node_by_name(NULL, "s2mf301A_battery_params");
	if (!np) {
		pr_err("%s: battery_params node NULL\n", __func__);
		goto err_parse_dt;
	} else {
		char prop_name[PROPERTY_NAME_SIZE];

		battery_id = fuelgauge->battery_id;
		snprintf(prop_name, PROPERTY_NAME_SIZE, "battery%d,%s", battery_id, "battery_data");

		if (!of_find_property(np, prop_name, NULL)) {
			pr_err("%s: no battery_id(%d) data\n", __func__, battery_id);
			/* get battery_id */
			battery_id = 0;
			if (of_property_read_u32(np, "battery,id", &battery_id) < 0)
				pr_err("%s: not battery,id property\n", __func__);
			pr_err("%s: use battery default id = %d\n", __func__, battery_id);
		}

		snprintf(prop_name, PROPERTY_NAME_SIZE, "battery%d,%s", battery_id, "battery_data");
		pr_err("%s: prop_name = %s\n", __func__, prop_name);

		of_get_property(np, prop_name, &len);
		pr_info("%s: length len= (%d)\n", __func__, len);

		fuelgauge->fg_num_age_step = len / sizeof(fg_age_data_info_t);
		pr_info("%s: fg_num_age_step = (%d)\n", __func__,
				fuelgauge->fg_num_age_step);

		fuelgauge->age_data_info = kzalloc(len, GFP_KERNEL);
		ret = of_property_read_u32_array(np, prop_name,
				(int *)fuelgauge->age_data_info, len/sizeof(int));

		pr_err("%s: [Long life] fuelgauge->fg_num_age_step %d\n",
				__func__, fuelgauge->fg_num_age_step);

		if ((sizeof(fg_age_data_info_t) * fuelgauge->fg_num_age_step) != len) {
			pr_err("%s: [Long life] variables and data in device tree doesn't match\n", __func__);
			WARN("%s: Long Life data mismatch Warning", __func__);
		}

		for (i = 0 ; i < fuelgauge->fg_num_age_step; i++) {
			pr_err("%s: [Long life] age_step = %d, table3[0] %d, table4[0] %d, batcap[0] %02x, designcap[0] %02x, batcap_ocv_new[0] %02x, soc_arr[0] %d, ocv_arr[0] %d, rRS_CC0 %02x, zadj_chg %02x\n",
					__func__, i,
					fuelgauge->age_data_info[i].battery_table3[0],
					fuelgauge->age_data_info[i].battery_table4[0],
					fuelgauge->age_data_info[i].batcap[0],
					fuelgauge->age_data_info[i].designcap[0],
					fuelgauge->age_data_info[i].batcap_ocv_new[0],
					fuelgauge->age_data_info[i].soc_arr_val[0],
					fuelgauge->age_data_info[i].ocv_arr_val[0],
					fuelgauge->age_data_info[i].rRS_CC0,
					fuelgauge->age_data_info[i].zadj_chg);
		}
		ret = of_property_read_u32(np, "battery,low_temp_limit", &fuelgauge->low_temp_limit);
		if (ret < 0) {
			pr_err("%s: There is no low temperature limit. Use default(100)\n", __func__);
			fuelgauge->low_temp_limit = 100;
		}
	}

	pr_info("%s DT file parsed successfully\n", __func__);
	return 0;

err_parse_dt:
	pr_info("%s DT file parsed fail\n", __func__);
	return -EINVAL;
}
#endif
#else
static int s2mf301_fuelgauge_parse_dt(struct s2mf301_fuelgauge_data *fuelgauge)
{
	return 0;
}
#endif /* CONFIG_OF */

static const struct power_supply_desc s2mf301_fuelgauge_power_supply_desc = {
	.name = "s2mf301-fuelgauge",
	.type = POWER_SUPPLY_TYPE_UNKNOWN,
	.properties = s2mf301_fuelgauge_props,
	.num_properties = ARRAY_SIZE(s2mf301_fuelgauge_props),
	.get_property = s2mf301_fg_get_property,
	.set_property = s2mf301_fg_set_property,
};

static int s2mf301_fuelgauge_probe(struct platform_device *pdev)
{
	struct s2mf301_dev *s2mf301 = dev_get_drvdata(pdev->dev.parent);
	struct s2mf301_platform_data *pdata = dev_get_platdata(s2mf301->dev);
	struct s2mf301_fuelgauge_data *fuelgauge;
	struct power_supply_config fuelgauge_cfg = {};
	int raw_soc_val;
	int ret = 0;
	u8 reg = 0;

	pr_info("%s: S2MF301 Fuelgauge Driver Loading\n", __func__);

	fuelgauge = kzalloc(sizeof(*fuelgauge), GFP_KERNEL);
	if (!fuelgauge)
		return -ENOMEM;

	mutex_init(&fuelgauge->fg_lock);
	mutex_init(&fuelgauge->fg_data_lock);
	fuelgauge->i2c = s2mf301->fg;
	fuelgauge->irq_base = pdata->irq_base;

	fuelgauge->pdata = devm_kzalloc(&pdev->dev, sizeof(*(fuelgauge->pdata)), GFP_KERNEL);
	if (!fuelgauge->pdata) {
		ret = -ENOMEM;
		goto err_parse_dt_nomem;
	}
	ret = s2mf301_fuelgauge_parse_dt(fuelgauge);
	if (ret < 0) {
		pr_err("%s not found fuelgauge dt! ret[%d]\n", __func__, ret);
		goto err_parse_dt;
	}

	platform_set_drvdata(pdev, fuelgauge);

	if (fuelgauge->pdata->fuelgauge_name == NULL)
		fuelgauge->pdata->fuelgauge_name = "s2mf301-fuelgauge";
	if (fuelgauge->pdata->charger_name == NULL)
		fuelgauge->pdata->charger_name = "s2mf301-charger";

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	fuelgauge->capacity_max = fuelgauge->pdata->capacity_max;
#endif
	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_FG_ID, &reg);
	fuelgauge->revision = (reg & 0xF0) >> 4;
	pr_info("%s: S2MF301 Fuelgauge revision: 0x%x, reg 0x48 = 0x%x\n", __func__, fuelgauge->revision, reg);

	fuelgauge->info.soc = 0;
#if IS_ENABLED(TEMP_COMPEN)
	fuelgauge->init_start = true;
#endif

	s2mf301_fg_monitor(fuelgauge);
	raw_soc_val = fuelgauge->raw_soc;
	if (raw_soc_val >= 0) {
		raw_soc_val = raw_soc_val / 10;

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
#if defined(CONFIG_UI_SOC_PROLONGING)
		if (raw_soc_val > fuelgauge->capacity_max)
			s2mf301_fg_calculate_dynamic_scale(fuelgauge, 100, false);
#else
		if (raw_soc_val > fuelgauge->capacity_max)
			s2mf301_fg_calculate_dynamic_scale(fuelgauge, 100);
#endif
#endif
	}

	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_ITH, &reg);
	pr_info("%s: 0x4A = 0x%02x, rawsoc = %d\n", __func__, reg, raw_soc_val);
	if (reg == 0x10)
		fuelgauge->mode = CURRENT_MODE;
	else if (reg == 0xFF)
		fuelgauge->mode = HIGH_SOC_VOLTAGE_MODE;

	s2mf301_init_regs(fuelgauge);

	fuelgauge_cfg.drv_data = fuelgauge;

	fuelgauge->psy_fg = power_supply_register(&pdev->dev, &s2mf301_fuelgauge_power_supply_desc, &fuelgauge_cfg);
	if (IS_ERR(fuelgauge->psy_fg)) {
		pr_err("%s: Failed to Register psy_fg\n", __func__);
		ret = PTR_ERR(fuelgauge->psy_fg);
		goto err_data_free;
	}

	fuelgauge->is_fuel_alerted = false;
	if (fuelgauge->pdata->fuel_alert_soc >= 0) {
		s2mf301_fuelgauge_fuelalert_init(fuelgauge);
		/* Set wake_lock */
		if (fg_set_wake_lock(fuelgauge) < 0) {
			pr_err("%s: fg_set_wake_lock fail\n", __func__);
			goto err_wake_lock;
		}

		INIT_DELAYED_WORK(&fuelgauge->isr_work, s2mf301_fg_isr_work);

		if (s2mf301_fg_irq_init(fuelgauge) < 0)
			goto err_supply_unreg;
	}

	fuelgauge->cable_type = SEC_BATTERY_CABLE_NONE;
	fuelgauge->initial_update_of_soc = true;
	fuelgauge->bat_charging = false;
	fuelgauge->probe_done = true;

	s2mf301_read_reg(fuelgauge->i2c, S2MF301_REG_FG_ID, &reg);
	pr_info("%s: parameter ver. in IC: 0x%02x, in kernel: 0x%02x\n",
		__func__, reg & 0x0F, fuelgauge->info.battery_param_ver);

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	sec_chg_set_dev_init(SC_DEV_FG);
#endif

	pr_info("%s: S2MF301 Fuelgauge Driver Loaded\n", __func__);
	return 0;
err_supply_unreg:
	power_supply_unregister(fuelgauge->psy_fg);
err_wake_lock:
	wakeup_source_unregister(fuelgauge->fuel_alert_ws);
err_data_free:
	kfree(fuelgauge->pdata);

err_parse_dt:
err_parse_dt_nomem:
	mutex_destroy(&fuelgauge->fg_lock);
	mutex_destroy(&fuelgauge->fg_data_lock);
	kfree(fuelgauge);

	return ret;
}

static void s2mf301_fuelgauge_remove(struct platform_device *pdev)
{
	struct s2mf301_fuelgauge_data *fuelgauge = platform_get_drvdata(pdev);

	if (fuelgauge->pdata->fuel_alert_soc >= 0)
		device_init_wakeup(&fuelgauge->i2c->dev, false);

	return;
}

#if IS_ENABLED(CONFIG_PM)
static int s2mf301_fuelgauge_suspend(struct device *dev)
{
	return 0;
}

static int s2mf301_fuelgauge_resume(struct device *dev)
{
	return 0;
}
#else
#define s2mf301_fuelgauge_suspend NULL
#define s2mf301_fuelgauge_resume NULL
#endif

static void s2mf301_fuelgauge_shutdown(struct platform_device *dev)
{
	pr_info("%s: S2MF301 Fuelgauge driver shutdown\n", __func__);
}

static SIMPLE_DEV_PM_OPS(s2mf301_fuelgauge_pm_ops, s2mf301_fuelgauge_suspend,
		s2mf301_fuelgauge_resume);

static struct platform_driver s2mf301_fuelgauge_driver = {
	.driver = {
		.name = "s2mf301a-fuelgauge",
		.owner = THIS_MODULE,
		.pm = &s2mf301_fuelgauge_pm_ops,
	},
	.probe = s2mf301_fuelgauge_probe,
	.remove = s2mf301_fuelgauge_remove,
	.shutdown = s2mf301_fuelgauge_shutdown,
};

static int __init s2mf301_fuelgauge_init(void)
{
	pr_info("[S2MF301A]%s\n", __func__);
	return platform_driver_register(&s2mf301_fuelgauge_driver);
}

static void __exit s2mf301_fuelgauge_exit(void)
{
	platform_driver_unregister(&s2mf301_fuelgauge_driver);
}
module_init(s2mf301_fuelgauge_init);
module_exit(s2mf301_fuelgauge_exit);
MODULE_DESCRIPTION("Samsung S2MF301 Fuel Gauge Driver");
MODULE_AUTHOR("Samsung Electronics");
MODULE_SOFTDEP("post: s2mf301_charger");
MODULE_LICENSE("GPL");

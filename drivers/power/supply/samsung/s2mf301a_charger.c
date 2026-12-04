/*
 * s2mf301_charger.c - S2MF301A Charger Driver
 *
 * Copyright (C) 2025 Samsung Electronics Co.Ltd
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
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 */

#include <linux/version.h>

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
#include "s2mf301a_charger.h"
static unsigned int __read_mostly lpcharge;
module_param(lpcharge, uint, 0444);

#elif IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
#include <linux/power/samsung/s2mf301a_charger.h>
static bool is_smdk;
module_param(is_smdk, bool, 0);
MODULE_PARM_DESC(is_smdk, "To distinguish whether this board is smdk or erd");
static int s2mf301_get_factory_mode(void) { return 0; }
#endif

static char *s2mf301_supplied_to[] = {
	"battery",
};

static enum power_supply_property s2mf301_charger_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
};

static enum power_supply_property s2mf301_otg_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
};

static int s2mf301_get_charging_health(struct s2mf301_charger_data *charger);

#if IS_ENABLED(EN_TEST_READ)
void s2mf301_test_read(struct i2c_client *i2c)
{
	static int reg_list[] = {
		0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x10, 0x11, 0x12, 0x13, 0x14,
		0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1F, 0x20, 0x21, 0x22,
		0x23, 0x24, 0x25, 0x26, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x30,
		0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A,
		0x3B, 0x3C, 0x3D, 0x62,
	};
	u8 data = 0;
	char str[1016] = {0,};
	int i = 0, reg_list_size = 0;

	reg_list_size = ARRAY_SIZE(reg_list);
	for (i = 0; i < reg_list_size; i++) {
		s2mf301_read_reg(i2c, reg_list[i], &data);
		sprintf(str+strlen(str), "0x%02x:0x%02x, ", reg_list[i], data);
	}
	pr_info("%s: %s\n", __func__, str);
}
#endif

void s2mf301_set_input_current_limit(struct s2mf301_charger_data *charger, int charging_current)
{
	u8 data;

	if (charger->keystring) {
		pr_info("%s: Skip in keystring mode\n", __func__);
		s2mf301_update_reg(charger->i2c, S2MF301_CHG_CTRL2, 0x7F, INPUT_CURRENT_LIMIT_MASK);
		return;
	}
	if (s2mf301_get_factory_mode()) {
		pr_info("%s: Skip in Factory Mode\n", __func__);
		return;
	}

	if (charging_current <= 100)
		data = 0x03;
	else if (charging_current > 100 && charging_current <= 3000)
		data = (charging_current - 25) / 25;
	else
		data = 0x77;

	s2mf301_update_reg(charger->i2c, S2MF301_CHG_CTRL2,
			data << INPUT_CURRENT_LIMIT_SHIFT, INPUT_CURRENT_LIMIT_MASK);
	pr_info("[DEBUG]%s: current %d, 0x%x\n", __func__, charging_current, data);
}

int s2mf301_get_input_current_limit(struct s2mf301_charger_data *charger)
{
	int ret;
	u8 data;

	ret = s2mf301_read_reg(charger->i2c, S2MF301_CHG_CTRL2, &data);
	if (ret < 0)
		return ret;

	data = data & INPUT_CURRENT_LIMIT_MASK;
	if (data > 0x76) {
		pr_err("%s: Invalid current limit in register\n", __func__);
		data = 0x77;
	}
	return data * 25 + 25;
}

void s2mf301_set_regulation_vsys(struct s2mf301_charger_data *charger, int vsys)
{
	u8 data;

	pr_info("[DEBUG]%s: VSYS regulation %d\n", __func__, vsys);

	if (s2mf301_get_factory_mode()) {
		vsys += 200;
		pr_info("%s: [factory_mode] Change vsys(%d)\n", __func__, vsys);
	}

	if (vsys <= 3900)
		data = 0x14;
	else if (vsys > 3900 && vsys <= 4650)
		data = (vsys - 3800) / 5;
	else
		data = 0xA0;

	s2mf301_update_reg(charger->i2c, S2MF301_CHG_CTRL8, data << SET_VSYS_SHIFT, SET_VSYS_MASK);
}

static void s2mf301_set_regulation_voltage(struct s2mf301_charger_data *charger, int float_voltage)
{
	u8 data;

	if (s2mf301_get_factory_mode()) {
		pr_info("%s: Skip in Factory Mode\n", __func__);
		return;
	}

	s2mf301_set_regulation_vsys(charger, float_voltage + 100);

	pr_info("[DEBUG]%s: float_voltage %d\n", __func__, float_voltage);
	if (float_voltage <= 3800)
		data = 0;
	else if (float_voltage > 3800 && float_voltage <= 4600)
		data = (float_voltage - 3800) / 5;
	else
		data = 0xA0;

	s2mf301_update_reg(charger->i2c, S2MF301_CHG_CTRL7, data << SET_VF_VBAT_SHIFT, SET_VF_VBAT_MASK);
}

static int s2mf301_get_regulation_voltage(struct s2mf301_charger_data *charger)
{
	u8 reg_data = 0;
	int float_voltage;

	s2mf301_read_reg(charger->i2c, S2MF301_CHG_CTRL7, &reg_data);
	reg_data &= 0xFF;
	float_voltage = reg_data * 5 + 3800;

	pr_debug("%s: battery cv reg : 0x%x, float voltage val : %d\n", __func__, reg_data, float_voltage);

	return float_voltage;
}

static void s2mf301_set_fast_charging_current(struct s2mf301_charger_data *charger, int charging_current)
{
	u8 data;

	if (s2mf301_get_factory_mode()) {
		pr_info("%s: Skip in Factory Mode\n", __func__);
		return;
	}

	if (charging_current <= 100)
		data = 0x01;
	else if (charging_current > 100 && charging_current <= 3500)
		data = (charging_current / 50) - 1;
	else
		data = 0x45;

	s2mf301_update_reg(charger->i2c, S2MF301_CHG_CTRL12,
			data << SC_FAST_CHARGING_CURRENT_SHIFT, SC_FAST_CHARGING_CURRENT_MASK);

	pr_info("[DEBUG]%s: current %d, 0x%02x\n", __func__, charging_current, data);
}

static int s2mf301_get_fast_charging_current(struct s2mf301_charger_data *charger)
{
	int ret;
	u8 data;

	ret = s2mf301_read_reg(charger->i2c, S2MF301_CHG_CTRL12, &data);
	if (ret < 0)
		return ret;

	data = data & SC_FAST_CHARGING_CURRENT_MASK;

	if (data > 0x3F) {
		pr_err("%s: Invalid fast charging current in register\n", __func__);
		data = 0x3F;
	}
	return (data + 1) * 50;
}

static void s2mf301_set_topoff_current(struct s2mf301_charger_data *charger, int current_limit)
{
	int data;

	pr_info("[DEBUG]%s: current %d\n", __func__, current_limit);
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	if (current_limit < charger->pdata->full_check_current_1st) {
		/* 2nd topoff : default 0xF6[7] = 0*/
		s2mf301_update_reg(charger->i2c, S2MF301_CHG_CHG_OPTION15,
				0, TOP_OFF_ICR_MASK);
	} else {
		/* 1st topoff : Set ICR done disable 0xF6[7] = 1*/
		s2mf301_update_reg(charger->i2c, S2MF301_CHG_CHG_OPTION15,
				TOP_OFF_ICR_MASK, TOP_OFF_ICR_MASK);
	}
#endif
	if (current_limit <= 100)
		data = 0;
	else if (current_limit > 100 && current_limit <= 1000)
		data = (current_limit - 100) / 20;
	else
		data = 0x2D;

	s2mf301_update_reg(charger->i2c, S2MF301_CHG_CTRL16,
			data << FIRST_TOPOFF_CURRENT_SHIFT, FIRST_TOPOFF_CURRENT_MASK);
}

static int s2mf301_get_topoff_setting(struct s2mf301_charger_data *charger)
{
	int ret;
	u8 data;

	ret = s2mf301_read_reg(charger->i2c, S2MF301_CHG_CTRL16, &data);
	if (ret < 0)
		return ret;

	data = data & FIRST_TOPOFF_CURRENT_MASK;

	return data * 20 + 100;
}

void s2mf301_set_regmode(struct s2mf301_charger_data *charger, int mode)
{
	u8 data = mode & 0xFF;
	u8 reg[3] = { 0x36, 0x18, 0x36 };
	u8 val[3] = { 0x00, 0x03, 0x04 };
	u8 check_val[2] = { 0, };

	if (charger->keystring && data == CHG_MODE) {
		pr_info("%s: Skip in keystring mode during chg mode\n", __func__);
		return;
	}

	mutex_lock(&charger->regmode_mutex);

	s2mf301_read_reg(charger->i2c, S2MF301_CHG_CTRL0, &val[1]);
	val[1] &= ~REG_MODE_MASK;
	val[1] |= data & REG_MODE_MASK;

	pr_info("%s: regmode set start(0x%02x)\n", __func__, data);
	s2mf301_atomic_write(charger->i2c, reg, val, 3);
	pr_info("%s: regmode set finish\n", __func__);

	s2mf301_read_reg(charger->i2c, reg[0], &check_val[0]);
	s2mf301_read_reg(charger->i2c, reg[1], &check_val[1]);
	pr_info("%s: 0x7A%02x(%02x), 0x7A%02x(%02x)", __func__, reg[0], check_val[0], reg[1], check_val[1]);

	mutex_unlock(&charger->regmode_mutex);
}

void s2mf301_enable_charger_switch(struct s2mf301_charger_data *charger, bool onoff)
{
	if (s2mf301_get_factory_mode()) {
		pr_info("%s: Skip in Factory Mode\n", __func__);
		return;
	}

	mutex_lock(&charger->charger_mutex);
	if (charger->otg_on) {
		pr_info("%s: skipped set(%d) : OTG is on\n", __func__, onoff);
		charger->is_charging = false;
		goto out;
	}

#if IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
	if(is_smdk) {
		pr_info("[DEBUG][SMDK]%s: turn off charger\n", __func__);
		s2mf301_set_regmode(charger, BUCK_ONLY_MODE);
		goto out;
	}
#endif

	if (onoff > 0) {
		s2mf301_set_regulation_voltage(charger, charger->pdata->chg_float_voltage);

		pr_info("%s: turn on charger\n", __func__);
		s2mf301_set_regmode(charger, CHG_MODE);

		/* timer fault set 16hr(max) */
		s2mf301_update_reg(charger->i2c, S2MF301_CHG_CTRL20,
				S2MF301_FC_CHG_TIMER_16hr << SET_TIME_FC_CHG_SHIFT, SET_TIME_FC_CHG_MASK);
	} else {
		pr_info("%s: turn off charger\n", __func__);
		s2mf301_set_regmode(charger, BUCK_ONLY_MODE);
	}
out:
	mutex_unlock(&charger->charger_mutex);
}

void s2mf301_set_buck(struct s2mf301_charger_data *charger, bool enable)
{
	if (s2mf301_get_factory_mode()) {
		pr_info("%s: Skip in Factory Mode\n", __func__);
		return;
	}

	if (enable) {
		pr_info("%s: set buck on\n", __func__);
		s2mf301_enable_charger_switch(charger, charger->is_charging);
	} else {
		pr_info("%s: set buck off (charger off mode)\n", __func__);
		s2mf301_set_regmode(charger, BAT_ONLY_MODE);
	}
}

int s2mf301_charger_otg_control(struct s2mf301_charger_data *charger, bool enable)
{
	u8 chg_sts2, chg_ctrl0;

	pr_info("%s:%s\n", __func__, enable ? "ON" : "OFF");

	mutex_lock(&charger->charger_mutex);
	if (charger->is_charging) {
		pr_info("%s: Charger is enabled and OTG noti received!!!\n", __func__);
		pr_info("%s: is_charging: %d, otg_on: %d", __func__,
					charger->is_charging, charger->otg_on);
#if IS_ENABLED(EN_TEST_READ)
		s2mf301_test_read(charger->i2c);
#endif
		goto out;
	}

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	if (charger->otg_on == enable || lpcharge)
#else
	if (charger->otg_on == enable)
#endif
		goto out;

	if (!enable) {
		s2mf301_set_regmode(charger, CHG_MODE);
	} else {
		s2mf301_update_reg(charger->i2c, S2MF301_CHG_CTRL4,
			S2MF301_SET_OTG_OCP_900mA << SET_OTG_OCP_SHIFT, SET_OTG_OCP_MASK);
		/* OVP on */
		s2mf301_update_reg(charger->i2c, S2MF301_CHG_D2A_SC_OTP17,
			EN_VBYP_OVP_MASK, EN_VBYP_OVP_MASK);
		s2mf301_set_regmode(charger, OTG_MODE);
	}
	charger->otg_on = enable;
out:
	mutex_unlock(&charger->charger_mutex);

	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS2, &chg_sts2);
	s2mf301_read_reg(charger->i2c, S2MF301_CHG_CTRL0, &chg_ctrl0);
	pr_info("%s S2MF301_CHG_STATUS2: 0x%x, S2MF301_CHG_CTRL0: 0x%x\n",
						__func__, chg_sts2, chg_ctrl0);

	power_supply_changed(charger->psy_otg);
	return enable;
}

static int s2mf301_get_charging_status(
		struct s2mf301_charger_data *charger)
{
	int status = POWER_SUPPLY_STATUS_UNKNOWN;
	int ret;
	u8 chg_sts0;

	ret = s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS0, &chg_sts0);

	if (ret < 0)
		return status;

	if (!(chg_sts0 & VBUS_DET_STATUS_MASK))
		status = POWER_SUPPLY_STATUS_DISCHARGING;
	else if (chg_sts0 & CHG_UVLOB_STATUS_MASK)
		status = POWER_SUPPLY_STATUS_CHARGING;
	else
		status = POWER_SUPPLY_STATUS_NOT_CHARGING;

#if IS_ENABLED(EN_TEST_READ)
	s2mf301_test_read(charger->i2c);
#endif
	return status;
}

static int s2mf301_get_charge_type(struct s2mf301_charger_data *charger)
{
	int status = POWER_SUPPLY_CHARGE_TYPE_UNKNOWN;
	if (charger->is_charging) {
		if (charger->slow_charging)
			status = POWER_SUPPLY_CHARGE_TYPE_TRICKLE;
		else
			status = POWER_SUPPLY_CHARGE_TYPE_FAST;
	}
	return status;
}

static bool s2mf301_get_batt_present(struct s2mf301_charger_data *charger)
{
	int ret;
	u8 data;

	ret = s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS0, &data);
	if (ret < 0)
		return false;

	return (data & BATID_STATUS_MASK) ? true : false;
}

static void s2mf301_wdt_clear(struct s2mf301_charger_data *charger)
{
	u8 reg_data;

	/* watchdog kick */
	s2mf301_update_reg(charger->i2c, S2MF301_CHG_CTRL18,
			0x1 << WDT_CLR_SHIFT, WDT_CLR_MASK);

	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS3, &reg_data);

	if (reg_data & WDT_TIMER_FAULT_STATUS_MASK) {
		pr_info("%s: watchdog error status(0x%02x)\n", __func__, reg_data);
		if (charger->is_charging) {
			pr_info("%s: toggle charger\n", __func__);
			s2mf301_enable_charger_switch(charger, false);
			s2mf301_enable_charger_switch(charger, true);
		}
	}
}

static int s2mf301_get_charging_health(struct s2mf301_charger_data *charger)
{
	int ret;
	u8 data;

	if (charger->is_charging)
		s2mf301_wdt_clear(charger);

	ret = s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS0, &data);
	if (ret < 0)
		return POWER_SUPPLY_HEALTH_UNKNOWN;
	pr_info("%s: S2MF301_CHG_STATUS0 0x%x\n", __func__, data);

	if ((data & VBUS_DET_STATUS_MASK) && (data & CHG_UVLOB_STATUS_MASK)) {
		charger->ovp = false;
		charger->unhealth_cnt = 0;
		return POWER_SUPPLY_HEALTH_GOOD;
	}

	charger->unhealth_cnt++;
	if (charger->unhealth_cnt < HEALTH_DEBOUNCE_CNT)
		return POWER_SUPPLY_HEALTH_GOOD;

	/* need to check ovp & health count */
	charger->unhealth_cnt = HEALTH_DEBOUNCE_CNT;
	if (charger->ovp)
		return POWER_SUPPLY_HEALTH_OVERVOLTAGE;

	if (is_pd_wire_type(charger->cable_type))
		return POWER_SUPPLY_S2M_HEALTH_UNDERVOLTAGE;
	else
		return POWER_SUPPLY_HEALTH_GOOD;
}

void s2mf301_check_multi_tap_off(struct s2mf301_charger_data *charger)
{
	u8 sts2, sts7, ichgin_hi;

	if (charger->keystring || s2mf301_get_factory_mode()) {
		pr_info("%s: Skip in keystring bypass Mode or factory mode\n", __func__);
		return;
	}

	pr_info("%s: check multi tap off\n", __func__);

	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS2, &sts2);
	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS7, &sts7);
	s2mf301_read_reg(charger->pm, S2MF301_REG_PM_ICHG_STATUS, &ichgin_hi);

	if ((sts2 & IVR_STATUS_MASK) && (sts7 & DET_ASYNC_STATUS_MASK) && !(ichgin_hi & (0x1 << 3))) {
		pr_info("%s: enable chgin discharging resister\n", __func__);
		s2mf301_update_reg(charger->i2c, 0x43, 0x40, 0x40);
		s2mf301_update_reg(charger->i2c, 0x30, 0x08, 0x08);

		pr_info("%s: unmask cc, cv, icr\n", __func__);
		s2mf301_update_reg(charger->i2c, S2MF301_CHG_INT2M, 0x0,
			(ICR_STATUS_MASK | DET_CV_STATUS_MASK | DET_CC_STATUS_MASK));
	} else {
		pr_info("%s: disable chgin discharging resister", __func__);
		s2mf301_update_reg(charger->i2c, 0x43, 0x0, 0x40);
		s2mf301_update_reg(charger->i2c, 0x30, 0x0, 0x08);

		if ((sts2 & ICR_STATUS_MASK) || (sts2 & DET_CV_STATUS_MASK) || (sts2 & DET_CC_STATUS_MASK)) {
			pr_info("%s: mask cc, cv, icr\n", __func__);
			s2mf301_update_reg(charger->i2c, S2MF301_CHG_INT2M,
				(ICR_STATUS_MASK | DET_CV_STATUS_MASK | DET_CC_STATUS_MASK),
				(ICR_STATUS_MASK | DET_CV_STATUS_MASK | DET_CC_STATUS_MASK));
		}
	}
}


static int s2mf301_chg_get_property(struct power_supply *psy,
				enum power_supply_property psp,
				union power_supply_propval *val)
{
	int chg_curr, aicr;
	struct s2mf301_charger_data *charger = power_supply_get_drvdata(psy);
	int ret = 0;

	switch ((int)psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		val->intval = charger->is_charging ? 1 : 0;
		break;
	case POWER_SUPPLY_PROP_STATUS:
		val->intval = s2mf301_get_charging_status(charger);
		break;
	case POWER_SUPPLY_PROP_HEALTH:
		val->intval = s2mf301_get_charging_health(charger);
		break;
	case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
		val->intval = s2mf301_get_input_current_limit(charger);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
		if (charger->charging_current) {
			aicr = s2mf301_get_input_current_limit(charger);
			chg_curr = s2mf301_get_fast_charging_current(charger);
			val->intval = MINVAL(aicr, chg_curr);
		} else
			val->intval = 0;
		break;
	case POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT:
		val->intval = s2mf301_get_topoff_setting(charger);
		break;
	case POWER_SUPPLY_PROP_CHARGE_TYPE:
		val->intval = s2mf301_get_charge_type(charger);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
		val->intval = s2mf301_get_regulation_voltage(charger);
		break;
	case POWER_SUPPLY_PROP_PRESENT:
		val->intval = s2mf301_get_batt_present(charger);
		break;
	case POWER_SUPPLY_S2M_PROP_CHARGE_OTG_CONTROL:
		mutex_lock(&charger->charger_mutex);
		val->intval = charger->otg_on;
		mutex_unlock(&charger->charger_mutex);
		break;
	case POWER_SUPPLY_S2M_PROP_CHARGING_ENABLED:
		val->intval = charger->is_charging;
		break;
	default:
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
		ret = s2mf301_charger_samsung_get_property(charger, psp, val);
#endif
		break;
	}

	return ret;
}

static int s2mf301_chg_set_property(struct power_supply *psy,
				enum power_supply_property psp,
				const union power_supply_propval *val)
{
	struct s2mf301_charger_data *charger = power_supply_get_drvdata(psy);
	enum power_supply_lsi_property lsi_psp = (enum power_supply_lsi_property) psp;
	bool buck_state = true;
	int ret = 0;

	switch ((int)psp) {
	case POWER_SUPPLY_PROP_STATUS:
		charger->status = val->intval;
		break;
		/* val->intval : type */
	case POWER_SUPPLY_PROP_ONLINE:
		charger->cable_type = val->intval;
		charger->slow_charging = false;
		charger->ivr_on = false;

		if (is_nocharge_type(charger->cable_type))
			pr_err("[DEBUG]%s:[BATT] Type Battery\n", __func__);

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
		s2mf301_set_ivr_irq_for_slow_charging(charger);
#endif
		break;
	case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
		s2mf301_set_input_current_limit(charger, val->intval);
		charger->input_current = val->intval;
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
		pr_info("[DEBUG] %s: is_charging %d\n", __func__, charger->is_charging);
		charger->charging_current = val->intval;
		s2mf301_set_fast_charging_current(charger, charger->charging_current);
		break;
	case POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT:
		charger->topoff_current = val->intval;
		s2mf301_set_topoff_current(charger, val->intval);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
		pr_info("[DEBUG]%s: float voltage(%d)\n", __func__, val->intval);
		charger->pdata->chg_float_voltage = val->intval;
		s2mf301_set_regulation_voltage(charger, charger->pdata->chg_float_voltage);
		break;
	case POWER_SUPPLY_PROP_ENERGY_AVG:
		pr_info("%s: Set FLED MODE (charge mode: %d)\n", __func__, charger->charge_mode);
		if (charger->otg_on) {
			pr_info("%s: otg operating, skip boost mode\n", __func__);
		} else {
			if (val->intval) {
				s2mf301_update_reg(charger->i2c, S2MF301_CHG_T_CHG_ON3, 0x01, 0x01);
				s2mf301_set_regmode(charger, BOOST_ONLY_MODE);
				usleep_range(1000, 1100);
			} else {
				s2mf301_update_reg(charger->i2c, S2MF301_CHG_T_CHG_ON3, 0x00, 0x01);
				switch (charger->charge_mode) {
				case S2M_BAT_CHG_MODE_BUCK_OFF:
					s2mf301_set_regmode(charger, BAT_ONLY_MODE);
					break;
				case S2M_BAT_CHG_MODE_CHARGING_OFF:
					s2mf301_set_regmode(charger, BUCK_ONLY_MODE);
					break;
				case S2M_BAT_CHG_MODE_CHARGING:
					s2mf301_set_regmode(charger, BUCK_ONLY_MODE);
					usleep_range(1000, 1100);
					s2mf301_set_regmode(charger, CHG_MODE);
					break;
				}
			}
		}
		break;
	case POWER_SUPPLY_S2M_PROP_CHARGE_OTG_CONTROL:
		s2mf301_charger_otg_control(charger, val->intval);
		break;
	case POWER_SUPPLY_S2M_PROP_CHARGING_ENABLED:
		charger->charge_mode = val->intval;

		switch (charger->charge_mode) {
			case S2M_BAT_CHG_MODE_BUCK_OFF:
				buck_state = false;
				charger->is_charging = false;
				break;
			case S2M_BAT_CHG_MODE_CHARGING_OFF:
				charger->is_charging = false;
				break;
			case S2M_BAT_CHG_MODE_CHARGING:
				charger->is_charging = true;
				break;
		}

		if (buck_state)
			s2mf301_enable_charger_switch(charger, charger->is_charging);
		else
			s2mf301_set_buck(charger, buck_state);
		break;
	default:
		switch (lsi_psp) {
		case POWER_SUPPLY_LSI_PROP_ICHGIN:
			s2mf301_check_multi_tap_off(charger);
			break;
		case POWER_SUPPLY_LSI_PROP_PD_SUPPORT:
			{
				/*
				 * disable Current SoftDown for PD Cert. (PS.SNK.01 / PS.SRC.03)
				 * 0xF3[3:0] = 0000 : Disable Current SoftDown (only 0A SourceCap)
				 * 0xF3[3:0] = 0101 : Enable Current SoftDown (Default)
				 */
				u8 reg1;

				if (val->intval == 1)
					s2mf301_update_reg(charger->i2c, 0xF3, 0x00, 0x0F);
				else
					s2mf301_update_reg(charger->i2c, 0xF3, 0x05, 0x0F);

				s2mf301_read_reg(charger->i2c, 0xF3, &reg1);
				pr_info("%s, 0xF3(0x%x)\n", __func__, reg1);
			}
			break;
		default:
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
			ret = s2mf301_charger_samsung_set_property(charger, psp, val);
#endif
			break;
		}
	}

	return ret;
}

static int s2mf301_otg_get_property(struct power_supply *psy,
				enum power_supply_property psp,
				union power_supply_propval *val)
{
	struct s2mf301_charger_data *charger = power_supply_get_drvdata(psy);
	enum s2m_power_supply_property s2m_psp = (enum s2m_power_supply_property) psp;
	u8 reg;

	switch ((int)psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		val->intval = charger->otg_on;
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_MAX:
		break;
	case POWER_SUPPLY_S2M_PROP_MIN ... POWER_SUPPLY_S2M_PROP_MAX:
		switch (s2m_psp) {
		case POWER_SUPPLY_S2M_PROP_CHARGE_POWERED_OTG_CONTROL:
			s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS2, &reg);
			pr_info("%s: S2MF301_CHG_STATUS2 : 0x%X\n", __func__, reg);
			if (!(reg & OTG_SS_END_STATUS_MASK) && (reg & BST_START_END_STATUS_MASK))
				val->intval = 1;
			else
				val->intval = 0;
			s2mf301_read_reg(charger->i2c, S2MF301_CHG_CTRL0, &reg);
			pr_info("%s: S2MF301_CHG_CTRL0 : 0x%X\n", __func__, reg);
			break;
		default:
			return -EINVAL;
		}
		return 0;
	default:
		return -EINVAL;
	}
	return 0;
}

static int s2mf301_otg_set_property(struct power_supply *psy,
				enum power_supply_property psp,
				const union power_supply_propval *val)
{
	struct s2mf301_charger_data *charger = power_supply_get_drvdata(psy);
	union power_supply_propval value;

	switch ((int)psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		value.intval = val->intval;
		pr_info("%s: OTG %s\n", __func__, value.intval > 0 ? "ON" : "OFF");

#if IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
		s2mf301_charger_otg_control(charger, val->intval);
#else
	{
		enum power_supply_property psp_t;
		int ret;

		psp_t = (enum power_supply_property)POWER_SUPPLY_S2M_PROP_CHARGE_OTG_CONTROL;
		ret = psy_do_property("s2mf301-charger", set, psp_t, value);
		if (ret < 0)
			pr_err("%s: Fail to execute property\n", __func__);
	}
#endif
		power_supply_changed(charger->psy_otg);
		break;
	default:
		return -EINVAL;
	}
	return 0;

}

#if IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
static void s2mf301_charger_erd_init(struct s2mf301_charger_data *charger)
{
	pr_info("%s erd init\n",  __func__);

	/* Set battery OCP 10A */
	s2mf301_update_reg(charger->i2c, S2MF301_CHG_CTRL13, S2MF301_SET_BAT_OCP_10000mA, BAT_OCP_MASK);

	/* disable CHG_TIMER_FAULT */
        s2mf301_update_reg(charger->i2c, S2MF301_CHG_CTRL19, 0x0, 0x10);
}
#endif

static bool s2mf301_chg_init(struct s2mf301_charger_data *charger)
{
	u8 sts;

	if (!s2mf301_get_factory_mode()) {
		s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS1, &sts);
		/* W/A SET_VF to control SYS loop on LC state */
		if (sts & LC_STATUS_MASK) {
			pr_info("%s: lc state\n", __func__);
			s2mf301_update_reg(charger->i2c, 0xD7, 0x30, 0xF0);
			s2mf301_update_reg(charger->i2c, S2MF301_CHG_T_CHG_ON3, 0x08, 0x08);
		} else {
			pr_info("%s: not lc state\n", __func__);
			s2mf301_update_reg(charger->i2c, S2MF301_CHG_T_CHG_ON3, 0x0, 0x08);
			s2mf301_update_reg(charger->i2c, 0xD7, 0xA0, 0xF0);
		}
		pr_info("%s: CHG_STATUS1(%x)\n", __func__, sts);
	}

	s2mf301_read_reg(charger->i2c, S2MF301_CHG_T_CHG_ON2, &sts);
	if (sts >> 7) {
		s2mf301_update_reg(charger->i2c, S2MF301_CHG_T_CHG_ON2, 0x0, 0x80);
		s2mf301_read_reg(charger->i2c, S2MF301_CHG_T_CHG_ON2, &sts);
		pr_info("%s: 0x32(%x)\n", __func__, sts);
	}

	/* W/A SCP prevention */
	s2mf301_write_reg(charger->top, S2MF301_CHG_SET_TRIM_MUX_24, 0xFD);
	s2mf301_write_reg(charger->i2c, S2MF301_CHG_T_CHG_ON6, 0x04);
	s2mf301_write_reg(charger->i2c, S2MF301_CHG_T_CHG_OFF6, 0x04);

	charger->input_current = s2mf301_get_input_current_limit(charger);
	charger->charging_current = s2mf301_get_fast_charging_current(charger);

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	s2mf301_charger_samsung_init(charger);
#elif IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
	s2mf301_charger_erd_init(charger);
#endif
	return true;
}

static irqreturn_t s2mf301_det_bat_isr(int irq, void *data)
{
	struct s2mf301_charger_data *charger = data;
	u8 val;

	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS0, &val);
	if (!(val & BATID_STATUS_MASK)) {
		s2mf301_enable_charger_switch(charger, false);
		pr_err("charger-off if battery removed\n");
	}
	return IRQ_HANDLED;
}

static irqreturn_t s2mf301_done_isr(int irq, void *data)
{
	struct s2mf301_charger_data *charger = data;
	u8 val;

	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS1, &val);
	pr_info("%s , %02x\n", __func__, val);
	if (val & (DONE_STATUS_MASK)) {
		pr_err("add self chg done\n");
		/* add chg done code here */
	}
	return IRQ_HANDLED;
}

static irqreturn_t s2mf301_chg_isr(int irq, void *data)
{
	struct s2mf301_charger_data *charger = data;
	u8 val;

	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS0, &val);
	pr_info("%s , %02x\n", __func__, val);

	if (!(val & CHG_UVLOB_STATUS_MASK)) {
		pr_info("%s: disable chgin discharging resister\n", __func__);
		s2mf301_update_reg(charger->i2c, 0x43, 0x0, 0x40);
		s2mf301_update_reg(charger->i2c, 0x30, 0x0, 0x08);

		pr_info("%s: mask cc, cv, icr\n", __func__);
		s2mf301_update_reg(charger->i2c, S2MF301_CHG_INT2M, (ICR_STATUS_MASK | DET_CV_STATUS_MASK | DET_CC_STATUS_MASK),
				(ICR_STATUS_MASK | DET_CV_STATUS_MASK | DET_CC_STATUS_MASK));
	}

	return IRQ_HANDLED;
}

static irqreturn_t s2mf301_event_isr(int irq, void *data)
{
	struct s2mf301_charger_data *charger = data;
	union power_supply_propval value;
	enum power_supply_property psp_t;
	u8 val;
	int ret = 0;
	u8 sts0, sts1, sts2, sts3, sts4, sts5, sts6, sts7;

	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS0, &sts0);
	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS1, &sts1);
	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS2, &sts2);
	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS3, &sts3);
	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS4, &sts4);
	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS5, &sts5);
	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS6, &sts6);
	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS7, &sts7);

	pr_info("[IRQ] %s, STATUS0~7 0x%02x,0x%02x,0x%02x,0x%02x,0x%02x,0x%02x,0x%02x,0x%02x\n",
		__func__, sts0, sts1, sts2, sts3, sts4, sts5, sts6, sts7);

	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS3, &val);
	pr_info("%s , %02x\n", __func__, val);

	if ((val & WDT_TIMER_FAULT_STATUS_MASK) || (val & INPUT_OCP_STATUS_MASK)) {
		value.intval = 1;
		pr_info("%s, reset USBPD\n", __func__);

		psp_t = (enum power_supply_property)POWER_SUPPLY_LSI_PROP_USBPD_RESET;
		ret = psy_do_property("usbpd-manager", set, psp_t, value);
		if (ret < 0)
			pr_err("%s: Fail to execute property\n", __func__);
	}

	return IRQ_HANDLED;
}

static irqreturn_t s2mf301_ovp_isr(int irq, void *data)
{
	struct s2mf301_charger_data *charger = data;
	u8 val;

	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS0, &val);
	pr_info("%s ovp %02x\n", __func__, val);

	return IRQ_HANDLED;
}

static irqreturn_t s2mf301_lc_sc_isr(int irq, void *data)
{
	struct s2mf301_charger_data *charger = data;
	u8 sts;

	s2mf301_read_reg(charger->i2c, S2MF301_CHG_STATUS1, &sts);

	/* W/A SET_VF to control SYS loop on LC state */
	if (sts & LC_STATUS_MASK) {
		pr_info("%s: lc state\n", __func__);
		s2mf301_update_reg(charger->i2c, 0xD7, 0x30, 0xF0);
		s2mf301_update_reg(charger->i2c, S2MF301_CHG_T_CHG_ON3, 0x08, 0x08);
	} else {
		pr_info("%s: not lc state\n", __func__);
		s2mf301_update_reg(charger->i2c, S2MF301_CHG_T_CHG_ON3, 0x0, 0x08);
		s2mf301_update_reg(charger->i2c, 0xD7, 0xA0, 0xF0);
	}
	pr_info("%s: CHG_STATUS1(%x)\n", __func__, sts);

	return IRQ_HANDLED;
}

static irqreturn_t s2mf301_det_loop_int_isr(int irq, void *data)
{
	struct s2mf301_charger_data *charger = data;

	pr_info("%s\n", __func__);
	s2mf301_check_multi_tap_off(charger);

	return IRQ_HANDLED;
}

static int s2mf301_charger_irq_init(struct s2mf301_charger_data *charger)
{
	/*
	 * irq request
	 * if you need to add irq , please refer below code.
	 */
	int ret = 0;
	int irq_base = charger->irq_base;

	charger->irq_topoff = irq_base + S2MF301_CHG1_IRQ_TOPOFF;
	charger->irq_wdt_ap_reset = irq_base + S2MF301_CHG3_IRQ_INPUT_OCP;
	charger->irq_wdt_suspend = irq_base + S2MF301_CHG3_IRQ_WDT_TIMER_FAULT;
	charger->irq_pre_chg_timer_fault = irq_base + S2MF301_CHG3_IRQ_PRE_CHG_TIMER_FAULT;
	charger->irq_chg_timer_fault = irq_base + S2MF301_CHG3_IRQ_CHG_TIMER_FAULT;
	charger->irq_topoff_timer_fault = irq_base + S2MF301_CHG3_IRQ_TOPOFF_TIMER_FAULT;
	charger->irq_tfb = irq_base + S2MF301_CHG4_IRQ_TFB;
	charger->irq_tsd = irq_base + S2MF301_CHG4_IRQ_TSD;
	charger->irq_bat_ocp = irq_base + S2MF301_CHG3_IRQ_BAT_OCP;
	REQUEST_THREAD_IRQ(charger->irq_topoff, charger, "topoff-irq", s2mf301_event_isr);
	REQUEST_THREAD_IRQ(charger->irq_wdt_ap_reset, charger, "wdt_apreset-irq", s2mf301_event_isr);
	REQUEST_THREAD_IRQ(charger->irq_wdt_suspend, charger, "wdt_suspend-irq", s2mf301_event_isr);
	REQUEST_THREAD_IRQ(charger->irq_pre_chg_timer_fault, charger, "pre_chg_timer_fault-irq", s2mf301_event_isr);
	REQUEST_THREAD_IRQ(charger->irq_chg_timer_fault, charger, "chg_timer_fault-irq", s2mf301_event_isr);
	REQUEST_THREAD_IRQ(charger->irq_topoff_timer_fault, charger, "topoff_timer_fault-irq", s2mf301_event_isr);
	REQUEST_THREAD_IRQ(charger->irq_tfb, charger, "tfb-irq", s2mf301_event_isr);
	REQUEST_THREAD_IRQ(charger->irq_tsd, charger, "tsd-irq", s2mf301_event_isr);
	REQUEST_THREAD_IRQ(charger->irq_bat_ocp, charger, "bat_ocp-irq", s2mf301_event_isr);

	charger->irq_icr = irq_base + S2MF301_CHG2_IRQ_ICR;
	charger->irq_cv = irq_base + S2MF301_CHG2_IRQ_CV_LOOP;
	charger->irq_cc = irq_base + S2MF301_CHG2_IRQ_SC_CC_LOOP;
	REQUEST_THREAD_IRQ(charger->irq_icr, charger, "icr-irq", s2mf301_det_loop_int_isr);
	REQUEST_THREAD_IRQ(charger->irq_cv, charger, "cv-irq", s2mf301_det_loop_int_isr);
	REQUEST_THREAD_IRQ(charger->irq_cc, charger, "cc-irq", s2mf301_det_loop_int_isr);

	charger->irq_uvlob = irq_base + S2MF301_CHG0_IRQ_CHGIN_UVLOB;
	charger->irq_in2bat = irq_base + S2MF301_CHG0_IRQ_CHGIN2BATB;
	REQUEST_THREAD_IRQ(charger->irq_uvlob, charger, "uvlob-irq", s2mf301_chg_isr);
	REQUEST_THREAD_IRQ(charger->irq_in2bat, charger, "in2bat-irq", s2mf301_chg_isr);

	charger->irq_det_bat = irq_base + S2MF301_CHG0_IRQ_BATID;
	REQUEST_THREAD_IRQ(charger->irq_det_bat, charger, "det_bat-irq", s2mf301_det_bat_isr);

	charger->irq_done = irq_base + S2MF301_CHG1_IRQ_DONE;
	REQUEST_THREAD_IRQ(charger->irq_done, charger, "done-irq", s2mf301_done_isr);

	charger->irq_ovp = irq_base + S2MF301_CHG0_IRQ_CHGIN_OVP;
	REQUEST_THREAD_IRQ(charger->irq_ovp, charger, "ovp-irq", s2mf301_ovp_isr);

	if (!s2mf301_get_factory_mode()) {
		charger->irq_lc = irq_base + S2MF301_CHG1_IRQ_LC;
		charger->irq_sc = irq_base + S2MF301_CHG1_IRQ_SC;
		charger->irq_buck_only = irq_base + S2MF301_CHG0_IRQ_BUCK_ONLY_MODE;
		REQUEST_THREAD_IRQ(charger->irq_lc, charger, "lc-irq", s2mf301_lc_sc_isr);
		REQUEST_THREAD_IRQ(charger->irq_sc, charger, "sc-irq", s2mf301_lc_sc_isr);
		REQUEST_THREAD_IRQ(charger->irq_buck_only, charger, "buck_only-irq", s2mf301_lc_sc_isr);
	}
	return 0;
}

static int s2mf301_charger_parse_dt(struct s2mf301_charger_data *charger)
{
	struct s2mf301_charger_platform_data *pdata = charger->pdata;
	struct device_node *np = of_find_node_by_name(NULL, "s2mf301-charger");
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	struct device_node *spss_region_dn;
#endif
	int ret = 0;

	if (!np) {
		pr_err("%s np NULL(s2mf301-charger)\n", __func__);
		goto err_parse_dt;
	} else {
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
		ret = of_property_read_u32(np, "charger,slow_charging_current", &pdata->slow_charging_current);
		if (ret) {
			pr_info("%s : slow_charging_current is Empty\n", __func__);
			pdata->slow_charging_current = SLOW_CHARGING_CURRENT_STANDARD;
		} else {
			pr_info("%s : slow_charging_current is %d\n", __func__, pdata->slow_charging_current);
		}

#if defined(CONFIG_SEC_FACTORY)
		ret = of_property_read_u32(np, "charger,bat2ship_debounce_time_factory_bin", &pdata->bat2ship_debounce_time);
#else
		ret = of_property_read_u32(np, "charger,bat2ship_debounce_time", &pdata->bat2ship_debounce_time);
#endif
		if (ret) {
			pr_info("%s : bat2ship_debounce_time is Empty\n", __func__);
			pdata->bat2ship_debounce_time = 0;
		} else {
			pr_info("%s : bat2ship_debounce_time is %d\n", __func__, pdata->bat2ship_debounce_time);
		}
#endif
	}

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	spss_region_dn = of_find_node_by_name(NULL, "qcom,spcom");
	if (spss_region_dn == NULL) {
#if IS_ENABLED(CONFIG_QCOM_SPSS)
		pr_info("%s: couldn't find qcom,spcom, config enabled\n", __func__);
#else
		pr_info("%s: couldn't find qcom,spcom\n", __func__);
#endif
		charger->spcom = false;
	} else {
		charger->spcom = true;
		pr_info("%s: found spcom\n", __func__);
	}

	np = of_find_node_by_name(NULL, "cable-info");
	if (!np) {
		pr_err("%s : np NULL\n", __func__);
		goto err_parse_dt;
	} else {
		ret = of_property_read_u32(np, "full_check_current_1st", &pdata->full_check_current_1st);
		if (ret < 0)
			pdata->full_check_current_1st = 400;

		pr_info("%s 1st topoff current : %d\n", __func__, pdata->full_check_current_1st);
	}
#endif
	np = of_find_node_by_name(NULL, "battery");
	if (!np) {
		pr_err("%s np NULL\n", __func__);
		goto err_parse_dt;
	} else {
		ret = of_property_read_string(np, "battery,fuelgauge_name", (char const **)&pdata->fuelgauge_name);
		if (ret < 0)
			pr_info("%s: Fuel-gauge name is Empty\n", __func__);

		ret = of_property_read_u32(np, "battery,chg_float_voltage", &pdata->chg_float_voltage);
		if (ret) {
			pr_info("%s: battery,chg_float_voltage is Empty\n", __func__);
			pdata->chg_float_voltage = 4350;
		}
		pr_info("%s: battery,chg_float_voltage is %d\n", __func__, pdata->chg_float_voltage);

		pdata->boosting_voltage_aicl = of_property_read_bool(np,
			     "battery,boosting_voltage_aicl");
	}

	pr_info("%s DT file parsed successfully, %d\n", __func__, ret);
	return ret;

err_parse_dt:
	pr_info("%s DT file parsed fail\n", __func__);
	return -EINVAL;
}

/* if need to set s2mf301 pdata */
static const struct of_device_id s2mf301_charger_match_table[] = {
	{ .compatible = "samsung,s2mf301-charger",},
	{},
};

static char *s2mf301_otg_supply_list[] = {
	"otg",
};

static int s2mf301_charger_probe(struct platform_device *pdev)
{
	struct s2mf301_dev *s2mf301 = dev_get_drvdata(pdev->dev.parent);
	struct s2mf301_platform_data *pdata = dev_get_platdata(s2mf301->dev);
	struct s2mf301_charger_data *charger;
	struct power_supply_config psy_cfg = {};
	int ret = 0;

	pr_info("%s:[BATT] S2MF301 Charger driver probe\n", __func__);
	charger = kzalloc(sizeof(*charger), GFP_KERNEL);
	if (!charger)
		return -ENOMEM;

	mutex_init(&charger->charger_mutex);
	mutex_init(&charger->factory_mutex);
	mutex_init(&charger->ivr_mutex);
	mutex_init(&charger->regmode_mutex);
	charger->otg_on = false;
	charger->ivr_on = false;
	charger->slow_charging = false;

	charger->dev = &pdev->dev;
	charger->irq_base = pdata->irq_base;
	charger->i2c = s2mf301->chg;
	charger->top = s2mf301->i2c;
	charger->fg = s2mf301->fg;
	charger->pm = s2mf301->pm;
	charger->ari_cnt = 0;

	charger->pdata = devm_kzalloc(&pdev->dev, sizeof(*(charger->pdata)), GFP_KERNEL);
	if (!charger->pdata) {
		ret = -ENOMEM;
		goto err_parse_dt_nomem;
	}
	ret = s2mf301_charger_parse_dt(charger);
	if (ret < 0) {
		pr_err("%s: s2mf301_charger_parse_dt fail\n", __func__);
		goto err_parse_dt;
	}

	platform_set_drvdata(pdev, charger);

	if (charger->pdata->charger_name == NULL)
		charger->pdata->charger_name = "s2mf301-charger";
	if (charger->pdata->fuelgauge_name == NULL)
		charger->pdata->fuelgauge_name = "s2mf301-fuelgauge";

	charger->psy_chg_desc.name	= charger->pdata->charger_name;
	charger->psy_chg_desc.type	= POWER_SUPPLY_TYPE_UNKNOWN;
	charger->psy_chg_desc.get_property	= s2mf301_chg_get_property;
	charger->psy_chg_desc.set_property	= s2mf301_chg_set_property;
	charger->psy_chg_desc.properties	= s2mf301_charger_props;
	charger->psy_chg_desc.num_properties = ARRAY_SIZE(s2mf301_charger_props);

#if IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
	charger->psy_otg_desc.name	= "otg";
#else
	charger->psy_otg_desc.name	= "s2mf301-otg";
#endif
	charger->psy_otg_desc.type	= POWER_SUPPLY_TYPE_UNKNOWN;
	charger->psy_otg_desc.get_property	= s2mf301_otg_get_property;
	charger->psy_otg_desc.set_property	= s2mf301_otg_set_property;
	charger->psy_otg_desc.properties	= s2mf301_otg_props;
	charger->psy_otg_desc.num_properties = ARRAY_SIZE(s2mf301_otg_props);

	s2mf301_chg_init(charger);

	psy_cfg.drv_data = charger;
	psy_cfg.supplied_to = s2mf301_supplied_to;
	psy_cfg.num_supplicants = ARRAY_SIZE(s2mf301_supplied_to);

	charger->psy_chg = power_supply_register(&pdev->dev, &charger->psy_chg_desc, &psy_cfg);
	if (IS_ERR(charger->psy_chg)) {
		pr_err("%s: Failed to Register psy_chg\n", __func__);
		ret = PTR_ERR(charger->psy_chg);
		goto err_power_supply_register;
	}

	charger->psy_otg = power_supply_register(&pdev->dev, &charger->psy_otg_desc, &psy_cfg);
	if (IS_ERR(charger->psy_otg)) {
		pr_err("%s: Failed to Register psy_otg\n", __func__);
		ret = PTR_ERR(charger->psy_otg);
		goto err_power_supply_register_otg;
	}
	charger->psy_otg->supplied_to = s2mf301_otg_supply_list;
	charger->psy_otg->num_supplicants = ARRAY_SIZE(s2mf301_otg_supply_list);

	charger->charger_wqueue = create_singlethread_workqueue("charger-wq");
	if (!charger->charger_wqueue) {
		pr_info("%s: failed to create wq.\n", __func__);
		ret = -ESRCH;
		goto err_create_wq;
	}

	charger->ivr_ws = wakeup_source_register(&pdev->dev, "charger-ivr");
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	INIT_DELAYED_WORK(&charger->ivr_work, s2mf301_ivr_irq_work);
#endif

	if (s2mf301_charger_irq_init(charger) < 0)
		goto err_reg_irq;

#if IS_ENABLED(EN_TEST_READ)
	s2mf301_test_read(charger->i2c);
#endif
	pr_info("%s:[BATT] S2MF301 charger driver loaded OK\n", __func__);

	return 0;

err_reg_irq:
	destroy_workqueue(charger->charger_wqueue);
err_create_wq:
	power_supply_unregister(charger->psy_otg);
err_power_supply_register_otg:
	power_supply_unregister(charger->psy_chg);
err_power_supply_register:
err_parse_dt:
err_parse_dt_nomem:
	mutex_destroy(&charger->charger_mutex);
	mutex_destroy(&charger->factory_mutex);
	mutex_destroy(&charger->ivr_mutex);
	mutex_destroy(&charger->regmode_mutex);
	kfree(charger);
	return ret;
}

static void s2mf301_charger_remove(struct platform_device *pdev)
{
	struct s2mf301_charger_data *charger = platform_get_drvdata(pdev);

	power_supply_unregister(charger->psy_chg);
	mutex_destroy(&charger->charger_mutex);
	mutex_destroy(&charger->factory_mutex);
	mutex_destroy(&charger->ivr_mutex);
	mutex_destroy(&charger->regmode_mutex);
	kfree(charger);
	return;
}

#if IS_ENABLED(CONFIG_PM)
static int s2mf301_charger_suspend(struct device *dev)
{
	struct s2mf301_charger_data *charger = dev_get_drvdata(dev);

	if (s2mf301_get_factory_mode() && charger->attached_dev == ATTACHED_DEV_JIG_UART_OFF_VB_MUIC) {
		/* buck async mode */
		pr_info("%s: buck async mode\n", __func__);
		/* for protecting normal set in 619K. this is not real Bypass */
		charger->bypass = true;
		s2mf301_write_reg(charger->i2c, S2MF301_CHG_T_CHG_ON3, 0x40);
	}
	return 0;
}

static int s2mf301_charger_resume(struct device *dev)
{
	struct s2mf301_charger_data *charger = dev_get_drvdata(dev);

	if (s2mf301_get_factory_mode()) {
		/* buck sync mode */
		pr_info("%s: buck sync mode\n", __func__);
		s2mf301_write_reg(charger->i2c, S2MF301_CHG_T_CHG_ON3, 0x0);
	}
	return 0;
}
#else
#define s2mf301_charger_suspend NULL
#define s2mf301_charger_resume NULL
#endif

static void s2mf301_charger_shutdown(struct platform_device *dev)
{
	struct s2mf301_charger_data *charger = platform_get_drvdata(dev);

	s2mf301_set_regulation_voltage(charger, charger->pdata->chg_float_voltage);

#if defined(CONFIG_SHIPMODE_BY_VBAT) && !defined(CONFIG_SEC_FACTORY)
	{
		u8 auto_shipmode_level;
		u8 reg_data = 0;

		/* case with stray voltage due to TA connection */
		if (!is_nocharge_type(charger->cable_type) || lpcharge) {
			if (s2mf301_check_current_level(charger->pdata->fuelgauge_name))
				auto_shipmode_level = s2mf301_check_auto_shipmode_level(charger, 2);
			else
				auto_shipmode_level = s2mf301_check_auto_shipmode_level(charger, 1);
		} else
			auto_shipmode_level = s2mf301_check_auto_shipmode_level(charger, 0);

		s2mf301_set_auto_shipmode_level(charger, auto_shipmode_level);

		/* MRST disable(default) */
		s2mf301_update_reg(charger->top, S2MF301_TOP_MRSTB_RESET, 0x06, 0x0F);
		s2mf301_read_reg(charger->top, S2MF301_TOP_MRSTB_RESET, &reg_data);
		pr_info("%s: S2MF301_MRSTB: 0x%x\n", __func__, reg_data);
	}
#endif
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	s2mf301_set_time_bat2ship_db(charger, charger->pdata->bat2ship_debounce_time);
	s2mf301_set_auto_shipmode(charger, true);
#endif

	pr_info("%s: S2MF301 Charger driver shutdown\n", __func__);
}

static SIMPLE_DEV_PM_OPS(s2mf301_charger_pm_ops, s2mf301_charger_suspend, s2mf301_charger_resume);

static struct platform_driver s2mf301_charger_driver = {
	.driver = {
		.name		= "s2mf301a-charger",
		.owner		= THIS_MODULE,
		.of_match_table = s2mf301_charger_match_table,
		.pm		= &s2mf301_charger_pm_ops,
	},
	.probe		= s2mf301_charger_probe,
	.remove		= s2mf301_charger_remove,
	.shutdown	= s2mf301_charger_shutdown,
};

static int __init s2mf301_charger_init(void)
{
	pr_info("[S2MF301A] %s\n", __func__);
	return platform_driver_register(&s2mf301_charger_driver);
}
module_init(s2mf301_charger_init);

static void __exit s2mf301_charger_exit(void)
{
	platform_driver_unregister(&s2mf301_charger_driver);
}
module_exit(s2mf301_charger_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Samsung Electronics");
MODULE_DESCRIPTION("Charger driver for S2MF301");

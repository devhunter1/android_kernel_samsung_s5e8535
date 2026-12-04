/*
 * s2m_chg_manager.h
 *
 * Copyright (C) 2022 Samsung Electronics, Inc.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

#ifndef __S2M_BATTERY_H
#define __S2M_BATTERY_H

#include <linux/module.h>
#include <linux/init.h>
#include <linux/platform_device.h>
#include <linux/err.h>
#include <linux/delay.h>
#include <linux/of_gpio.h>
#include <linux/irq.h>
#include <linux/interrupt.h>
#include <linux/i2c.h>
#include <linux/slab.h>
#include <linux/power_supply.h>
#include <linux/alarmtimer.h>
#include "sec_battery_common.h"

#if IS_ENABLED(CONFIG_IFCONN_NOTIFIER)
#include <linux/misc/samsung/ifconn/ifconn_notifier.h>
#include <linux/misc/samsung/ifconn/ifconn_manager.h>
#if IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
#include <linux/misc/samsung/muic/common_v2/muic.h>
#else
#include <linux/misc/samsung/muic/common/muic.h>
#endif
#endif

#define FAKE_BAT_LEVEL		50
#define FAKE_VBAT		4000

/* Polling time
BASIC, Charging, Discharging, Notcharging, Sleep
battery,polling_time = <10 30 30 30 3600>;
*/
#define DEFAULT_ALARM_INTERVAL		30
#define CHARGING_ALARM_INTERVAL		30
#define DISCHARGING_ALARM_INTERVAL	60
#define NOTCHARGING_ALARM_INTERVAL	30
#define SLEEP_ALARM_INTERVAL		600

#define POWER_SUPPLY_EXT_PROP_SRCCAP POWER_SUPPLY_S2M_PROP_SRCCAP

#define is_nocharge_type_ta(cable_type) (\
	cable_type == POWER_SUPPLY_TYPE_UNKNOWN || \
	cable_type == POWER_SUPPLY_TYPE_BATTERY || \
	cable_type == POWER_SUPPLY_TYPE_OTG)

#define is_usb_type_cable(cable_type) (\
	cable_type == POWER_SUPPLY_TYPE_USB || \
	cable_type == POWER_SUPPLY_TYPE_USB_DCP ||\
	cable_type == POWER_SUPPLY_TYPE_USB_CDP)


#if IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
#define is_nocharge_type(cable_type) ( \
	cable_type == POWER_SUPPLY_TYPE_OTG || \
	cable_type == POWER_SUPPLY_TYPE_BATTERY || \
	cable_type == POWER_SUPPLY_TYPE_UNKNOWN)

#define is_hv_wire_type(cable_type) ( \
	cable_type == POWER_SUPPLY_TYPE_HV_MAINS)

#define is_pd_wire_type(cable_type) ( \
	cable_type == POWER_SUPPLY_TYPE_USB_PD || \
	cable_type == POWER_SUPPLY_TYPE_USB_PD_APDO)
#endif

#define psy_manager_property(psy, function, property, value) \
({      \
        int ret = 0;    \
        if (!psy) {     \
                pr_err("%s: Fail to "#function" psy (%s)\n",    \
                        __func__, "#psy");       \
                value.intval = 0;       \
                ret = -ENOENT;  \
        } else {        \
                if (psy->desc->function##_property != NULL) { \
                        ret = psy->desc->function##_property(psy, \
                                (enum power_supply_property) (property), &(value)); \
                        if (ret < 0) {  \
                                pr_err("%s: Fail to %s "#function" (%d=>%d)\n", \
                                                __func__, psy->desc->name, (property), ret);       \
                                value.intval = 0;       \
                        }       \
                } else {        \
                        ret = -ENOSYS;  \
                }       \
        }                                       \
        ret;    \
})

enum s2m_power_supply_type {
	POWER_SUPPLY_TYPE_MAX = 0xFF,
	POWER_SUPPLY_TYPE_OTG = 0xFF,
	POWER_SUPPLY_TYPE_HV_MAINS,
	POWER_SUPPLY_TYPE_PREPARE_TA,
	POWER_SUPPLY_TYPE_SMART_NOTG,
	POWER_SUPPLY_TYPE_USB_PD_APDO,		/* Direct Charger */
	POWER_SUPPLY_TYPE_END,
};

enum s2m_power_supply_health {
	POWER_SUPPLY_S2M_HEALTH_UNDERVOLTAGE = 0x0E,
	POWER_SUPPLY_S2M_HEALTH_COLD_LIMIT,
	POWER_SUPPLY_S2M_HEALTH_OVERHEAT_LIMIT,
	POWER_SUPPLY_S2M_HEALTH_DC_ERR,
};

enum s2m_power_supply_property {
	POWER_SUPPLY_S2M_PROP_MIN = 0xFF,
	POWER_SUPPLY_S2M_PROP_INPUT_VOLTAGE_REGULATION,
	POWER_SUPPLY_S2M_PROP_SOH,
	POWER_SUPPLY_S2M_PROP_CHARGING_ENABLED,
	POWER_SUPPLY_S2M_PROP_CHARGE_OTG_CONTROL,
	POWER_SUPPLY_S2M_PROP_CHARGE_POWERED_OTG_CONTROL,
	POWER_SUPPLY_S2M_PROP_CHARGE_TEMP,
	POWER_SUPPLY_S2M_PROP_FUELGAUGE_RESET,
	POWER_SUPPLY_S2M_PROP_CURRENT_FULL,
	POWER_SUPPLY_S2M_PROP_VCHGIN,
	POWER_SUPPLY_S2M_PROP_VWCIN,
	POWER_SUPPLY_S2M_PROP_VBAT,
	POWER_SUPPLY_S2M_PROP_VGPADC,
	POWER_SUPPLY_S2M_PROP_VCC1,
	POWER_SUPPLY_S2M_PROP_VCC2,
	POWER_SUPPLY_S2M_PROP_VDCIN,
	POWER_SUPPLY_S2M_PROP_VF_BST,
	POWER_SUPPLY_S2M_PROP_VOUT,
	POWER_SUPPLY_S2M_PROP_VCELL,
	POWER_SUPPLY_S2M_PROP_ICHGIN,
	POWER_SUPPLY_S2M_PROP_IOTG,
	POWER_SUPPLY_S2M_PROP_ITX,
	POWER_SUPPLY_S2M_PROP_IIN,
	POWER_SUPPLY_S2M_PROP_IINREV,
	POWER_SUPPLY_S2M_PROP_TDIE,
	POWER_SUPPLY_S2M_PROP_CO_ENABLE,
	POWER_SUPPLY_S2M_PROP_RR_ENABLE,
	POWER_SUPPLY_S2M_PROP_USBPD_RESET,
	POWER_SUPPLY_S2M_PROP_USBPD_TEST_READ,
	POWER_SUPPLY_S2M_PROP_DP_ENABLED,
	POWER_SUPPLY_S2M_PROP_MUIC_PATH,
	POWER_SUPPLY_S2M_PROP_SRCCAP,

	POWER_SUPPLY_S2M_PROP_VBYP,
	POWER_SUPPLY_S2M_PROP_VSYS,
	POWER_SUPPLY_S2M_PROP_IWCIN,

	POWER_SUPPLY_S2M_PROP_AFC_CHARGER_MODE,
	POWER_SUPPLY_S2M_PROP_CHG_EFFICIENCY,
	POWER_SUPPLY_S2M_PROP_2LV_3LV_CHG_MODE,

	/* s2asl01 */
	POWER_SUPPLY_S2M_PROP_CHGIN_OK,
	POWER_SUPPLY_S2M_PROP_SUPLLEMENT_MODE,
	POWER_SUPPLY_S2M_PROP_DISCHG_MODE,
	POWER_SUPPLY_S2M_PROP_CHG_MODE,
	POWER_SUPPLY_S2M_PROP_CHG_VOLTAGE,
	POWER_SUPPLY_S2M_PROP_BAT_VOLTAGE,
	POWER_SUPPLY_S2M_PROP_CHG_CURRENT,
	POWER_SUPPLY_S2M_PROP_DISCHG_CURRENT,
	POWER_SUPPLY_S2M_PROP_FASTCHG_LIMIT_CURRENT,
	POWER_SUPPLY_S2M_PROP_TRICKLECHG_LIMIT_CURRENT,
	POWER_SUPPLY_S2M_PROP_DISCHG_LIMIT_CURRENT,
	POWER_SUPPLY_S2M_PROP_RECHG_VOLTAGE,
	POWER_SUPPLY_S2M_PROP_EOC_VOLTAGE,
	POWER_SUPPLY_S2M_PROP_EOC_CURRENT,
	POWER_SUPPLY_S2M_PROP_POWERMETER_ENABLE,
	POWER_SUPPLY_S2M_PROP_RECHG_ON,
	POWER_SUPPLY_S2M_PROP_EOC_ON,

    /* s2mf301_top for 501 dc */
	POWER_SUPPLY_S2M_PROP_TOP_DC_INT_MASK,
	POWER_SUPPLY_S2M_PROP_TOP_THERMAL_EN,
	POWER_SUPPLY_S2M_PROP_TOP_THERMAL_SELECTION,
	POWER_SUPPLY_S2M_PROP_TOP_CC_ICHG_SEL,
	POWER_SUPPLY_S2M_PROP_TOP_DC_PDO_MAX_CUR_SEL,
	POWER_SUPPLY_S2M_PROP_TOP_EN_STEP_CC,
	POWER_SUPPLY_S2M_PROP_TOP_AUTO_PPS_START,
	POWER_SUPPLY_S2M_PROP_TOP_DC_DONE_SOC,
	POWER_SUPPLY_S2M_PROP_TOP_DC_TOP_OFF_CURRENT,
	POWER_SUPPLY_S2M_PROP_TOP_DC_CV,
	POWER_SUPPLY_S2M_PROP_TOP_THERMAL_END,
	POWER_SUPPLY_S2M_PROP_TOP_THERMAL_START,
	POWER_SUPPLY_S2M_PROP_TOP_CC_STEP_VBAT1,
	POWER_SUPPLY_S2M_PROP_TOP_CC_STEP_VBAT2,
	POWER_SUPPLY_S2M_PROP_TOP_DC_CC_STEP_1,
	POWER_SUPPLY_S2M_PROP_TOP_DC_CC_STEP_2,
	POWER_SUPPLY_S2M_PROP_TOP_DC_CC_STEP_3,
	POWER_SUPPLY_S2M_PROP_TOP_THERMAL_RECOVERY_WAITING,
	POWER_SUPPLY_S2M_PROP_TOP_THERMAL_CONTROL_WAITING,
	POWER_SUPPLY_S2M_PROP_TOP_AUTO_PPS_STATUS,
	POWER_SUPPLY_S2M_PROP_DIRECT_CHARGER_MODE,
	POWER_SUPPLY_S2M_PROP_DIRECT_CHARGE_DONE,
	POWER_SUPPLY_S2M_PROP_PCP_CLK,
	POWER_SUPPLY_S2M_PROP_MAX,
};

static enum power_supply_property s2m_chg_manager_props[] = {
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_HEALTH,
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_VOLTAGE_NOW,
	POWER_SUPPLY_PROP_VOLTAGE_AVG,
	POWER_SUPPLY_PROP_TEMP,
	POWER_SUPPLY_PROP_CHARGE_NOW,
	POWER_SUPPLY_PROP_CAPACITY,
	POWER_SUPPLY_PROP_CURRENT_NOW,
	POWER_SUPPLY_PROP_CURRENT_AVG,
	POWER_SUPPLY_PROP_CHARGE_COUNTER,
	POWER_SUPPLY_PROP_CHARGE_FULL,
	POWER_SUPPLY_PROP_CHARGE_FULL_DESIGN,
	POWER_SUPPLY_PROP_TIME_TO_FULL_NOW,
};

static enum power_supply_property s2m_dc_manager_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
};

static enum power_supply_property s2m_power_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
};

static char *s2m_supplied_to[] = {
	"s2m-battery",
};

enum sec_battery_rp_curr {
	RP_CURRENT1 = 500,
	RP_CURRENT2 = 1500,
	RP_CURRENT3 = 3000,
};

enum s2m_battery_current_mode {
	S2M_BATTERY_CURRENT_UA = 0,
	S2M_BATTERY_CURRENT_MA,
};

enum s2m_battery_voltage_type {
	S2M_BATTERY_VOLTAGE_UV = 0,
	S2M_BATTERY_VOLTAGE_MV,
};

enum s2m_battery_charging_mode {
	S2M_BAT_CHARGING_NONE = 0,
	S2M_BAT_CHARGING,
	S2M_BAT_RECHARGING,
};

enum s2m_battery_charger_mode {
	S2M_BAT_CHG_MODE_CHARGING = 0,
	S2M_BAT_CHG_MODE_CHARGING_OFF,
	S2M_BAT_CHG_MODE_BUCK_OFF,
};

enum s2m_battery_factory_mode {
       S2M_BAT_FAC_MODE_VBAT = 0,
       S2M_BAT_FAC_MODE_VBUS,
       S2M_BAT_FAC_MODE_NORMAL,
};

enum s2m_batttery_charge_limit {
	S2M_BAT_CHG_LIMIT_DEFAULT = -2,
	S2M_BAT_CHG_LIMIT_NOTSUPPORT = -1,
};

#if IS_ENABLED(CONFIG_DIRECT_CHARGER)
enum s2m_charging_source {
	S2M_SC = 0,
	S2M_DC,
};

enum s2m_direct_charging_mode {
	S2M_DIRECT_CHG_MODE_OFF = 0,
	S2M_DIRECT_CHG_MODE_CHECK_VBAT,
	S2M_DIRECT_CHG_MODE_PRESET,
	S2M_DIRECT_CHG_MODE_ON,
	S2M_DIRECT_CHG_MODE_DONE,
};
#endif

struct s2m_charging_current {
	unsigned int input_current;
	unsigned int charging_current;
	unsigned int topoff_current;
};

#define s2m_charging_current_t struct s2m_charging_current

struct s2m_chg_manager_platform_data {
	char *charger_name;
	char *pmeter_name;
	char *fuelgauge_name;

#if IS_ENABLED(CONFIG_DIRECT_CHARGER)
	char *direct_charger_name;
	char *switching_charger_name;
#endif
	s2m_charging_current_t default_curr;
	s2m_charging_current_t *charging_current;
	s2m_charging_current_t *charging_current_expand;

	/* charging limit */
	unsigned int max_input_current;
	unsigned int max_charging_current;
	unsigned int chg_float_voltage;

	/* full check */
	unsigned int full_check_count;
	unsigned int chg_rechg_voltage;

	/* Initial maximum raw SOC */
	unsigned int max_rawsoc;
	unsigned int max_rawsoc_offset;

	/* temperature thermal */
	int temp_high;
	int temp_high_recovery;
	int temp_high_limit;
	int temp_high_limit_recovery;
	int temp_low;
	int temp_low_recovery;
	int temp_low_limit;
	int temp_low_limit_recovery;
	int temp_limit_float_voltage;

	int pdo_max_input_vol;
	int pdo_max_chg_power;
#if IS_ENABLED(CONFIG_S2M_THERMAL)
	int *thermal_limit_level;
#endif
};
struct s2m_chg_manager_info {
	struct device *dev;
	struct power_supply *psy_battery;
	struct power_supply *psy_usb;
	struct power_supply *psy_ac;
	struct power_supply_desc psy_battery_desc;
	struct power_supply_desc psy_usb_desc;
	struct power_supply_desc psy_ac_desc;

	struct power_supply *psy_charger;
	struct power_supply *psy_fuelgauge;
	struct power_supply *psy_pmeter;

#if IS_ENABLED(CONFIG_DIRECT_CHARGER)
	struct power_supply *psy_dc_manager;
	struct power_supply_desc psy_dc_manager_desc;
#endif
	struct s2m_chg_manager_platform_data *pdata;

	struct mutex s2m_manager_lock;
	struct mutex ifconn_lock;
	struct workqueue_struct *monitor_wqueue;
	struct delayed_work monitor_work;
	struct wakeup_source *monitor_ws;
	struct wakeup_source *vbus_ws;

	struct alarm monitor_alarm;
	unsigned int monitor_alarm_interval;

	/* battery info */
	s2m_charging_current_t info;

	int voltage_now;
	int voltage_avg;
	int current_now;	/* current (mA) */
	int current_avg;	/* average current (mA) */
	int ichg_current;
	int vchg_voltage;

	bool full_limit_enable;
	int full_limit_level;

	unsigned int capacity;
	int soh;		/* State of Health (%) */

	/* charging */
	int status;
	int health;
	bool is_recharging;
	unsigned int charging_mode;
	int full_check_cnt;
	int cable_type;
	int muic_cable_type;

	bool battery_valid;
	unsigned int max_rawsoc;
	bool src_cap_changed;

#if IS_ENABLED(CONFIG_IFCONN_NOTIFIER)
	struct notifier_block ifconn_pd_nb;
	struct notifier_block ifconn_mu_nb;
	struct notifier_block ifconn_cc_nb;
	struct delayed_work select_pdo_work;
	struct delayed_work src_cap_changed_work;
	struct delayed_work muic_usb_attach_work;
	int pdo_sel_num;
	int pdo_sel_vol;
	int pdo_sel_cur;

	int pd_input_current;
	bool pd_attach;
	bool rp_attach;
	int rp_input_current;
	int rp_charging_current;
#endif

#if IS_ENABLED(CONFIG_DIRECT_CHARGER)
	int direct_chg_mode;
	bool direct_chg_done;
	bool dc_err;
	bool is_apdo;
	int chg_src;
#endif

	/* temperature check */
#if IS_ENABLED(CONFIG_BAT_TEMP)
	bool is_temp_control;
#endif
	int temperature;	/* battery temperature(0.1 Celsius)*/
	int temp_high;
	int temp_high_recovery;
	int temp_high_limit;
	int temp_high_limit_recovery;
	int temp_low;
	int temp_low_recovery;
	int temp_low_limit;
	int temp_low_limit_recovery;

#if IS_ENABLED(CONFIG_S2M_THERMAL)
	bool thermal_enable;
	int thermal_limit;
	int thermal_limit_max;
#endif
	bool monitor_in_sleep;
	int path_status;
};

#endif /* __S2M_BATTERY_H */

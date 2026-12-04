/*
 * s2mf301_fuelgauge.h - Header of S2MF301 Fuel Gauge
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

#ifndef __S2MF301_FUELGAUGE_H
#define __S2MF301_FUELGAUGE_H __FILE__

#if IS_ENABLED(ANDROID_ALARM_ACTIVATED)
#include <linux/android_alarm.h>
#endif

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
#define S2M_BAT_CHG_MODE_CHARGING_OFF	SEC_BAT_CHG_MODE_CHARGING_OFF
#define S2M_BAT_CHG_MODE_CHARGING	SEC_BAT_CHG_MODE_CHARGING
#define S2M_BATTERY_CURRENT_UA		SEC_BATTERY_CURRENT_UA

#include "../../common/sec_charging_common.h"
#include <linux/mfd/slsi/s2mf301_v2/s2mf301ab.h>
#include <linux/mfd/slsi/s2mf301_v2/s2mf301ab_log.h>
#elif IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
#include <linux/mfd/samsung/s2mf301ab.h>
#include <linux/power/samsung/s2m_chg_manager.h>
#endif

#define MASK(width, shift)  (((0x1 << (width)) - 1) << shift)

#define TEMP_COMPEN		1
#define BAT_GPIO_NO		2

#define S2MF301_REG_STATUS		0x00
#define S2MF301_REG_FG_INT		0x02
#define S2MF301_REG_FG_INTM		0x03
#define S2MF301_REG_VBAT		0x04
#define S2MF301_REG_CUR_CC		0x06
#define S2MF301_REG_RSOC		0x08
#define S2MF301_REG_MONOUT		0x0A
#define S2MF301_REG_MONOUT_SEL		0x0C
#define S2MF301_REG_BATCAP_OCV		0x0E
#define S2MF301_REG_BATCAP		0x10
#define S2MF301_REG_ZADJ_CHG		0x12
#define S2MF301_REG_ZADJ_CHG2		0x13
#define S2MF301_REG_EDV		0x14
#define S2MF301_REG_ZADJ		0x15
#define S2MF301_REG_RESTART		0x1E
#define S2MF301_REG_RESET		0x1F

#define S2MF301_REG_ZADJ_HT		0x22
#define S2MF301_REG_IF_EN		0x23
#define S2MF301_REG_VBAT_I2C		0x25
#define S2MF301_REG_TEMP_I2C		0x28
#define S2MF301_REG_AVG_VBAT		0x2E
#define S2MF301_REG_AVG_CURR		0x30
#define S2MF301_REG_AVG_TEMP		0x32
#define S2MF301_REG_CAPCC		0x3E

/* Use reserved register region 0x48[3:0] For battery parameter version check */
#define S2MF301_REG_FG_OTP_08		0x48

#define S2MF301_REG_FG_OTP_0A		0x4A
#define S2MF301_REG_FG_OTP_0B		0x4B
#define S2MF301_REG_FG_OTP_12		0x52
#define S2MF301_REG_FG_OTP_13		0x53
#define S2MF301_REG_FG_OTP_18		0x58
#define S2MF301_REG_FG_OTP_19		0x59
#define S2MF301_REG_FG_OTP_1A		0x5A
#define S2MF301_REG_FG_OTP_1B		0x5B
#define S2MF301_REG_FG_OTP_1C		0x5C

#define S2MF301_REG_FG_OTP_27		0x67
#define S2MF301_REG_FG_OTP_28		0x68
#define S2MF301_REG_FG_OTP_29		0x69
#define S2MF301_REG_FG_OTP_2A		0x6A
#define S2MF301_REG_FG_OTP_2D		0x6D
#define S2MF301_REG_FG_OTP_2E		0x6E
#define S2MF301_REG_FG_OTP_2F		0x6F
#define S2MF301_REG_FG_OTP_30		0x70
#define S2MF301_REG_FG_OTP_31		0x71
#define S2MF301_REG_FG_OTP_32		0x72
#define S2MF301_REG_FG_OTP_33		0x73
#define S2MF301_REG_FG_OTP_34		0x74
#define S2MF301_REG_FG_OTP_35		0x75
#define S2MF301_REG_FG_OTP_36		0x76
#define S2MF301_REG_FG_OTP_37		0x77
#define S2MF301_REG_FG_OTP_3B		0x7B

#define S2MF301_REG_SOC_I2C		0x29
#define S2MF301_REG_SOC_R_SAVE		0x2A
#define S2MF301_REG_SOC_R		0x80
#define S2MF301_REG_SOH		0x84
#define S2MF301_REG_SOC_R_I2C		0x8E

#define S2MF301_REG_DESIGN_CAP		0x86

#define S2MF301_REG_BATCAP_OCV_NEW_IN	0x90

/* S2MF301_REG_FG_STATUS 0x00*/
#define LOW_SOC_STATUS_SHIFT		0
#define LOW_SOC_STATUS_MASK		BIT(LOW_SOC_STATUS_SHIFT)
#define LOW_VBAT_STATUS_SHIFT		1
#define LOW_VBAT_STATUS_MASK		BIT(LOW_VBAT_STATUS_SHIFT)

/* S2MF301_REG_MONOUT_SEL 0x0C */
#define BATCAP_OCV_EN_SHIFT		6
#define BATCAP_OCV_EN_MASK		BIT(BATCAP_OCV_EN_SHIFT)

/* S2MF301_REG_RESET 0x1F */
#define JIGB_SHIFT		4
#define JIGB_MASK		BIT(JIGB_SHIFT)

/* S2MF301_REG_IF_EN 0x23 */
#define IF_EN_SHIFT		0
#define IF_EN_MASK		BIT(IF_EN_SHIFT)

/* S2MF301_REG_SOC_I2C 0x29 */
#define SOC_FORCE_EN_SHIFT		0
#define SOC_FORCE_EN_MASK		BIT(SOC_FORCE_EN_SHIFT)

/* S2MF301_REG_FG_OTP_08 0x48 */
#define FG_ID_SHIFT		4
#define FG_ID_WIDTH		4
#define FG_ID_MASK		MASK(FG_ID_WIDTH, FG_ID_SHIFT)

/* S2MF301_REG_FG_OTP_0A 0x4A */
#define ITH_7_0_SHIFT		0
#define ITH_7_0_WIDTH		8
#define ITH_7_0_MASK		MASK(ITH_7_0_WIDTH, ITH_7_0_SHIFT)

/* S2MF301_REG_FG_OTP_0B 0x4B */
#define ITH_10_8_SHIFT		4
#define ITH_10_8_WIDTH		3
#define ITH_10_8_MASK		MASK(ITH_10_8_WIDTH, ITH_10_8_SHIFT)

/* S2MF301_REG_FG_OTP_27 0x67 */
#define VM3_FLAG_EN_SHIFT		2
#define VM3_FLAG_EN_MASK		BIT(VM3_FLAG_EN_SHIFT)

/* S2MF301_REG_FG_OTP_2D 0x6D */
#define FG_5MOHM_EN_SHIFT		1
#define FG_5MOHM_EN_MASK		BIT(FG_5MOHM_EN_SHIFT)

/* S2MF301_REG_FG_OTP_2F 0x6F */
#define ZERO_PTC_LVL_SHIFT		0
#define ZERO_PTC_LVL_WIDTH		3
#define ZERO_PTC_LVL_MASK		MASK(ZERO_PTC_LVL_WIDTH, ZERO_PTC_LVL_SHIFT)

#define ZERO_PTC_EN_SHIFT		3
#define ZERO_PTC_EN_MASK		BIT(ZERO_PTC_EN_SHIFT)

#define FS_TIME_SHIFT		4
#define FS_TIME_WIDTH		2
#define FS_TIME_MASK		MASK(FS_TIME_WIDTH, FS_TIME_SHIFT)

#define FS_MANUAL_EN_SHIFT		6
#define FS_MANUAL_EN_MASK		BIT(FS_MANUAL_EN_SHIFT)

#define S2MF301_LTEMP_VM0	0x26
#define S2MF301_LTEMP_VM1	0x33
#define S2MF301_NTEMP_VM0	0x70
#define S2MF301_NTEMP_VM1	0x60

/* For temperature compensation */
#define TEMP_COMPEN_INC_OK_EN	(1 << 7)

#define FG_BATT_DUMP_SIZE	128

#define SCALED_SOC	977

enum {
	CURRENT_MODE = 0,
	LOW_SOC_VOLTAGE_MODE, // not used
	HIGH_SOC_VOLTAGE_MODE,
	END_MODE,
};

static char *mode_to_str[] = {
	"CC_MODE",
	"VOLTAGE_MODE",	// not used
	"VOLTAGE_MODE",
	"END",
};

struct fg_info {
	/* battery info */
	int soc;
	int battery_param_ver;
};

typedef struct fg_age_data_info {
	int battery_table3[88]; // evt2
	int battery_table4[22]; // evt2
	int batcap[4];
	int designcap[2];
	int batcap_ocv_new[2];
	int soc_arr_val[22];
	int ocv_arr_val[22];
	int rRS_CC0;
	int zadj_chg;
	int zadj_chg2;
	int zadj;
	int zadj_ht;
} fg_age_data_info_t;

struct s2mf301_fuelgauge_platform_data {
	char *fuelgauge_name;
	char *charger_name;

	bool use_5mohm_fg_resistor;
	unsigned int *bat_id_cutoff_level;
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	unsigned int float_voltage;
	unsigned int *data_ver;

	int capacity_max;
	int capacity_max_margin;
	int capacity_min;
	int capacity_calculation_type;

	int bat_gpio_cnt;
	int bat_id_gpio[BAT_GPIO_NO];
#endif
	unsigned int capacity_full;
	bool use_external_temp;
	int fuel_alert_soc;
};

struct s2mf301_fuelgauge_data {
	struct i2c_client *i2c;
	struct device *dev;
	struct s2mf301_fuelgauge_platform_data *pdata;
	struct power_supply	*psy_fg;
	struct delayed_work isr_work;
	struct mutex fg_lock;
	struct mutex fg_data_lock;

	/* HW-dedicated fuelgauge info structure
	 * used in individual fuelgauge file only
	 * (ex. dummy_fuelgauge.c)
	 */
	struct fg_info info;

	fg_age_data_info_t *age_data_info;
	unsigned int capacity_max;
	u8 battery_id;
	int fg_num_age_step;
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG)
	int change_step;
	unsigned int scaled_soc;

	char d_buf[FG_BATT_DUMP_SIZE];
	int bd_vfocv;
	int bd_raw_soc;
#if defined(CONFIG_UI_SOC_PROLONGING)
	unsigned int g_capacity_max;	/* only for dynamic calculation */
	bool capacity_max_conv;
	int prev_raw_soc;
#endif
#endif

	int fg_age_step;
	int age_reset_status;

	bool is_fuel_alerted;
	struct wakeup_source *fuel_alert_ws;
	bool initial_update_of_soc;

	u8 revision;

	u8 reg_OTP_53;
	u8 reg_OTP_52;

	int low_voltage_limit_lowtemp;
	int low_voltage_limit;
	int low_temp_limit;
	int temperature;

	/* irq */
	int irq_base;
	int irq_low_soc;
	int irq_low_vbat;
	int irq_high_temp;
	int irq_low_temp;

	bool probe_done;
	bool bat_charging; /* battery is charging */
	bool is_charging; /* charging is enabled */
	int cable_type;

	unsigned int ui_soc;
	unsigned int capacity_old;
	int rsoc;
	int raw_soc;
	int raw_capacity;
	int soh;
	int avg_curr;
	int avg_vbat;
	int vbat;
	int curr;
	int topoff_current;
	int mode;

#if IS_ENABLED(TEMP_COMPEN)
	bool init_start;
	bool vm_status; /* Now voltage mode or not */
	int soc_r;
#endif
};

#endif /* __S2MF301_FUELGAUGE_H */

/* linux/arch/arm/mach-exynos/setup-is-module.c
 *
 * Copyright (c) 2011 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * FIMC-IS gpio and clock configuration
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/gpio.h>
#include <linux/clk.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/regulator/consumer.h>
#include <linux/delay.h>
#include <linux/clk-provider.h>
#include <linux/clkdev.h>
#ifdef CONFIG_OF
#include <linux/of_gpio.h>
#endif
#include <linux/pinctrl/consumer.h>

#include <exynos-is-module.h>
#include "is-ixc-config.h"
#include "is-vendor.h"
#include "is-time.h"
#include "pablo-debug.h"
#include "is-resourcemgr.h"
#include "is-core.h"
#include "is-vendor-private.h"
#include "is-dt.h"

static int acquire_shared_rsc(atomic_t *shared_rsc_count)
{
	if (shared_rsc_count)
		return atomic_inc_return(shared_rsc_count);

	return 1;
}

static int release_shared_rsc(atomic_t *shared_rsc_count)
{
	if (shared_rsc_count)
		return atomic_dec_return(shared_rsc_count);

	return 0;
}

static bool need_to_control_shared_rsc(struct exynos_sensor_pin *pin_ctrls,
	struct is_module_enum *module, struct is_resource_share *irs)
{
	int active_count = 0;
	u32 delay = pin_ctrls->delay;
	u32 value = pin_ctrls->value;
	struct is_core *core = is_get_is_core();
	struct is_vendor_private *vendor_priv = core->vendor.private_data;
	bool use_manual_share_rsc = vendor_priv->use_manual_share_rsc;
	atomic_t *shared_rsc_count = use_manual_share_rsc ? pin_ctrls->shared_rsc_count : irs->shared_rsc_count;
	u32 shared_rsc_active = use_manual_share_rsc ? pin_ctrls->shared_rsc_active : (value ? 1 : 0);

	if (value)
		active_count = acquire_shared_rsc(shared_rsc_count);
	else
		active_count = release_shared_rsc(shared_rsc_count);

	if (active_count != shared_rsc_active) {
		udelay(delay);
		return false;
	}

	info("[%s] shared rsc (act(%d), pin(%ld), val(%d), nm(%s), active(cur: %d, target: %d))\n",
		module->sensor_name, pin_ctrls->act, (pin_ctrls->act == PIN_FUNCTION) ? 0 : pin_ctrls->pin,
		pin_ctrls->value, pin_ctrls->name, active_count, shared_rsc_active);

	return true;
}

static int is_module_regulator_ctrl(struct is_module_regulator *imr,
				    struct exynos_sensor_pin *pin_ctrls,
				    struct is_module_enum *module, struct device *dev)
{
	char *name = pin_ctrls->name;
	u32 value = pin_ctrls->value;
	u32 vol = pin_ctrls->voltage;
	bool retention_pin = imr->retention_pin;
	bool interposer_pin = imr->interposer_pin;
	int ret = 0;

	if (interposer_pin)
		return ret;

	mutex_lock(&imr->regulator_lock);

	if (value) {
		if (!imr->regulator)
			imr->regulator = regulator_get_optional(dev, name);

		if (IS_ERR_OR_NULL(imr->regulator)) {
			err("[%s]regulator_get(%s) fail", module->sensor_name, name);

			ret = PTR_ERR(imr->regulator);
			imr->regulator = NULL;
			goto regulator_err;
		}

		ret = regulator_is_enabled(imr->regulator);
		if (ret) {
			if (ret > 0) {
				warn("[%s] regulator(%s) is already enabled", module->sensor_name,
				     name);
				ret = 0;
			} else {
				err("[%s] failed to regulator_is_enabled(%s)", module->sensor_name,
				    name);
				regulator_put(imr->regulator);
				imr->regulator = NULL;
			}

			goto regulator_err;
		}

		if (vol > 0) {
			info("[%s] regulator_set_voltage(%d)", module->sensor_name, vol);
			ret = regulator_set_voltage(imr->regulator, vol, vol);
			if (ret) {
				err("[%s]regulator_set_voltage(%d) fail", module->sensor_name, ret);
			}
		}

		ret = regulator_enable(imr->regulator);

		if (pin_ctrls->actuator_i2c_delay > 0) {
			module->act_available_time =
				ktime_add_us(ktime_get_boottime(), pin_ctrls->actuator_i2c_delay);
		}

		if (ret) {
			err("[%s]regulator_enable(%s) fail", module->sensor_name, name);
			regulator_put(imr->regulator);
			imr->regulator = NULL;
			goto regulator_err;
		}
	} else {
		if (IS_ERR_OR_NULL(imr->regulator)) {
			err("[%s]regulator(%s) get failed", module->sensor_name, name);
			ret = PTR_ERR(imr->regulator);
			goto regulator_err;
		}

		if ((module->ext.use_retention_mode == SENSOR_RETENTION_ACTIVATED
			|| module->ext.use_retention_mode == SENSOR_RETENTION_UNSUPPORTED)
			&& retention_pin) {
			warn("[%s] regulator(%s) is retention IO pin\n",
				module->sensor_name, name);
			imr->regulator = NULL;
			goto regulator_err;
		}

		ret = regulator_is_enabled(imr->regulator);
		if (ret <= 0) {
			if (!ret)
				warn("[%s] regulator(%s) is already disabled", module->sensor_name,
				     name);
			else
				err("[%s] failed to regulator_is_enabled(%s)", module->sensor_name,
				    name);

			regulator_put(imr->regulator);
			imr->regulator = NULL;
			goto regulator_err;
		}

		ret = regulator_disable(imr->regulator);
		if (ret) {
			err("[%s]regulator_disable(%s) fail", module->sensor_name, name);
			goto regulator_err;
		}

		regulator_put(imr->regulator);
		imr->regulator = NULL;
	}

regulator_err:
	mutex_unlock(&imr->regulator_lock);

	return ret;
}

static int is_module_regulator_ctrl_voltage(struct exynos_sensor_pin *pin_ctrls,
					    struct is_module_enum *module, struct device *dev)
{
	char *name = pin_ctrls->name;
	u32 vol = pin_ctrls->voltage;
	struct regulator *regulator;
	int ret;

	regulator = regulator_get(dev, name);

	if (IS_ERR_OR_NULL(regulator)) {
		err("[%s]regulator_get(%s) fail", module->sensor_name, name);

		ret = PTR_ERR(regulator);
		return ret;
	}

	if (vol > 0) {
		info("[%s]regulator_set_voltage(%d)", module->sensor_name, vol);
		ret = regulator_set_voltage(regulator, vol, vol);
		if (ret)
			err("[%s]regulator_set_voltage fail. ret(%d)", module->sensor_name, ret);
	}

	if (pin_ctrls->actuator_i2c_delay > 0)
		module->act_available_time =
			ktime_add_us(ktime_get_boottime(), pin_ctrls->actuator_i2c_delay);

	regulator_put(regulator);

	return 0;
}

static int is_module_regulator_opt(struct exynos_sensor_pin *pin_ctrls,
				   struct is_module_enum *module, struct device *dev)
{
	char *name = pin_ctrls->name;
	u32 value = pin_ctrls->value;
	struct regulator *regulator;
	int ret;
	u32 vol = pin_ctrls->voltage;

	regulator = regulator_get(dev, name);
	if (IS_ERR_OR_NULL(regulator)) {
		err("[%s]regulator_get(%s) fail", module->sensor_name, name);
		return PTR_ERR(regulator);
	}

	if (vol > 0) {
		minfo("regulator_set_voltage(%d)", module, vol);
		ret = regulator_set_voltage(regulator, vol, vol);
		if (ret) {
			merr("regulator_set_voltage(%d) fail", module, ret);
		}
	}

	if (value) {
		ret = regulator_set_mode(regulator, REGULATOR_MODE_FAST);
		if (ret) {
			dev_err(dev, "Failed to configure fPWM mode: %d\n", ret);
			regulator_put(regulator);
			return ret;
		}
	} else {
		ret = regulator_set_mode(regulator, REGULATOR_MODE_NORMAL);
		if (ret) {
			dev_err(dev, "Failed to configure auto mode: %d\n", ret);
			regulator_put(regulator);
			return ret;
		}
	}

	regulator_put(regulator);

	return 0;
}

static int is_module_mclk_ctrl(struct is_resource_share *irs, struct exynos_sensor_pin *pin_ctrls,
	struct is_module_enum *module, struct is_device_sensor *ids, u32 scenario)
{
	u32 value = pin_ctrls->value;
	int ret;
	struct is_core *core = is_get_is_core();
	struct is_vendor_private *vendor_priv = core->vendor.private_data;
	struct mutex *shared_rsc_lock;

	if (vendor_priv->use_manual_share_rsc)
		shared_rsc_lock = pin_ctrls->shared_rsc_lock;
	else if (irs)
		shared_rsc_lock = irs->shared_rsc_lock;
	else
		shared_rsc_lock = NULL;

	if (shared_rsc_lock) {
		if (value) {
			if (ids->pdata->mclk_on)
				ret = ids->pdata->mclk_on(&ids->pdev->dev, scenario, module->pdata->mclk_ch,
					module->pdata->mclk_freq_khz);
			else
				ret = -EPERM;
		} else {
			if (ids->pdata->mclk_off)
				ret = ids->pdata->mclk_off(&ids->pdev->dev, scenario,
					module->pdata->mclk_ch);
			else
				ret = -EPERM;
		}
	} else {
		if (value)
			ret = is_sensor_mclk_on(ids, scenario, module->pdata->mclk_ch,
						module->pdata->mclk_freq_khz);
		else
			ret = is_sensor_mclk_off(ids, scenario, module->pdata->mclk_ch);
	}

	if (ret) {
		err("[%s] failed to %s MCLK(%d)", module->sensor_name, value ? "on" : "off", ret);
		return ret;
	}

	return 0;
}

static int exynos_is_module_pin_control(struct is_module_enum *module, struct pinctrl *pinctrl,
					struct exynos_sensor_pin *pin_ctrls, u32 scenario)
{
	struct device *dev = module->dev;
	char *name = pin_ctrls->name;
	ulong pin = pin_ctrls->pin;
	u32 delay = pin_ctrls->delay;
	u32 value = pin_ctrls->value;
	u32 act = pin_ctrls->act;
	int ret = 0;
	struct v4l2_subdev *subdev_module;
	struct is_device_sensor *sensor;
	struct is_resourcemgr *resourcemgr;
	struct is_resource_share *irs = NULL;
	struct mutex *shared_rsc_lock;
	struct is_core *core = is_get_is_core();
	struct is_vendor_private *vendor_priv = core->vendor.private_data;
	bool need_check_shared = false;
	bool use_manual_share_rsc = vendor_priv->use_manual_share_rsc;
	char irs_check_name[RESOURSE_NAME_LEN];

	subdev_module = module->subdev;
	if (!subdev_module) {
		err("[%s] module's subdev was not probed", module->sensor_name);
		ret = -ENODEV;
		goto exit;
	}

	sensor = (struct is_device_sensor *)v4l2_get_subdev_hostdata(subdev_module);
	if (!sensor) {
		err("[%s] failed to get sensor device", module->sensor_name);
		ret = -EINVAL;
		goto exit;
	}

	resourcemgr = sensor->resourcemgr;
	if (!resourcemgr) {
		err("[%s] failed to get resourcemgr", module->sensor_name);
		ret = -EINVAL;
		goto exit;
	}

	if (!use_manual_share_rsc && name) {
		is_rename_shared_rsc(pin_ctrls, module->pdata, irs_check_name);

		list_for_each_entry(irs, &core->resourcemgr.share_resource_list, list) {
			if (!strcmp(irs->name, irs_check_name)) {
				need_check_shared = irs->is_shared;
				break;
			}
		}
	}

	if (need_check_shared || (use_manual_share_rsc && pin_ctrls->shared_rsc_type)) {
		shared_rsc_lock = use_manual_share_rsc ? pin_ctrls->shared_rsc_lock : irs->shared_rsc_lock;

		mutex_lock(shared_rsc_lock);

		if (!need_to_control_shared_rsc(pin_ctrls, module, irs))
			goto mutex_exit;
	}

	info("[%s] pin_ctrl(%s, val(%d), delay(%d), act(%d), pin(%ld))\n",
		module->sensor_name, name, value, delay, act, (act == PIN_FUNCTION) ? 0 : pin);

	switch (act) {
	case PIN_NONE:
		break;
	case PIN_OUTPUT:
		if (gpio_is_valid(pin)) {
			if (value) {
				if (gpio_request_one(pin, GPIOF_OUT_INIT_HIGH,
						     "CAM_GPIO_OUTPUT_HIGH") < 0)
					err("gpio request fail(%ld)", pin);
				else
					gpio_free(pin);
			} else {
				if (gpio_request_one(pin, GPIOF_OUT_INIT_LOW,
						     "CAM_GPIO_OUTPUT_LOW") < 0)
					err("gpio request fail(%ld)", pin);
				else
					gpio_free(pin);
			}
		}
		break;
	case PIN_INPUT:
		if (gpio_is_valid(pin)) {
			if (gpio_request_one(pin, GPIOF_IN, "CAM_GPIO_INPUT") < 0)
				err("gpio request fail(%ld)", pin);
			else
				gpio_free(pin);
		}
		break;
	case PIN_RESET:
		if (gpio_is_valid(pin)) {
			if (gpio_request_one(pin, GPIOF_OUT_INIT_HIGH, "CAM_GPIO_RESET") < 0) {
				err("gpio request fail(%ld)", pin);
			} else {
				udelay(1000);
				gpio_set_value(pin, 0);
				udelay(1000);
				gpio_set_value(pin, 1);
				udelay(1000);
				gpio_free(pin);
			}
		}
		break;
	case PIN_FUNCTION: {
		struct pinctrl_state *s = (struct pinctrl_state *)pin;
		struct pinctrl_state *release_s = pinctrl_lookup_state(pinctrl, "release");

		if (!value && !IS_ERR_OR_NULL(release_s))
			ret |= pinctrl_select_state(pinctrl, release_s);

		ret |= pinctrl_select_state(pinctrl, s);

		if (!value && !IS_ERR_OR_NULL(release_s))
			ret |= pinctrl_select_state(pinctrl, release_s);
	} break;
	case PIN_REGULATOR: {
		struct is_module_regulator *imr;
		ret = -ENODEV;

		if (list_empty(resourcemgr->regulator_list))
			break;

		list_for_each_entry(imr, resourcemgr->regulator_list, list) {
			if (!strcmp(imr->name, name)) {
				ret = is_module_regulator_ctrl(imr, pin_ctrls, module, dev);
				break;
			}
		}
	} break;
	case PIN_REGULATOR_VOLTAGE:
		ret = is_module_regulator_ctrl_voltage(pin_ctrls, module, dev);
		break;
	case PIN_REGULATOR_OPTION:
		ret = is_module_regulator_opt(pin_ctrls, module, dev);
		break;
	case PIN_I2C:
		ret = is_ixc_pin_control(module, scenario, value);
		break;
	case PIN_MCLK:
		ret = is_module_mclk_ctrl(irs, pin_ctrls, module, sensor, scenario);
		break;
	default:
		err("[%s] unknown act for pin (%d) %s", module->sensor_name, act, pin_ctrls->name);
		break;
	}

	udelay(delay);

mutex_exit:
	if (need_check_shared || (use_manual_share_rsc && pin_ctrls->shared_rsc_type))
		mutex_unlock(shared_rsc_lock);

exit:
	return ret;
}

static int exynos_is_module_pins_cfg(struct is_module_enum *module, u32 scenario, u32 gpio_scenario)
{
	int ret = 0;
	u32 idx_max, idx;
	struct pinctrl *pinctrl;
	struct exynos_sensor_pin(*pin_ctrls)[GPIO_SCENARIO_MAX][GPIO_CTRL_MAX];
	struct exynos_platform_is_module *pdata;
	struct is_core *core = is_get_is_core();
	struct is_vendor_private *vendor_priv = core->vendor.private_data;

	FIMC_BUG(!module);
	FIMC_BUG(!module->pdata);
	FIMC_BUG(gpio_scenario >= GPIO_SCENARIO_MAX);
	FIMC_BUG(scenario > SENSOR_SCENARIO_MAX);

	pdata = module->pdata;
	pinctrl = pdata->pinctrl;
	pin_ctrls = pdata->pin_ctrls;
	idx_max = pdata->pinctrl_index[scenario][gpio_scenario];

	if (idx_max == 0) {
		err("There is no such a scenario(scen:%d, on:%d)", scenario, gpio_scenario);
		ret = -EINVAL;
		goto p_err;
	}

	info("[%s][P%d:S%d:GS%d][CAM_HW_DBG] %s: pin_ctrl start %s\n", module->sensor_name,
	     module->position, scenario, gpio_scenario,
	     (gpio_scenario == GPIO_SCENARIO_ON ?
		      "ON" :
		      (gpio_scenario == GPIO_SCENARIO_OFF ? "OFF" : "")),
	     (vendor_priv->use_manual_share_rsc ? "(manual_share_rsc)" : "(auto_share_rsc)"));

	/* do configs */
	for (idx = 0; idx < idx_max; ++idx) {
		ret = exynos_is_module_pin_control(
			module, pinctrl, &pin_ctrls[scenario][gpio_scenario][idx], scenario);
		if (ret) {
			err("[%s]exynos_is_module_pin_control(%d) is fail(%d)", module->sensor_name, idx, ret);
			goto p_err;
		}
	}

	info("[%s][P%d:S%d:GS%d]: pin_ctrl end\n", module->sensor_name, module->position, scenario, gpio_scenario);
p_err:
	return ret;
}

static int exynos_is_module_pin_debug(struct device *dev, struct pinctrl *pinctrl,
				      struct exynos_sensor_pin *pin_ctrls)
{
	int ret = 0;
	ulong pin = pin_ctrls->pin;
	char *name = pin_ctrls->name;
	u32 act = pin_ctrls->act;

	switch (act) {
	case PIN_NONE:
	case PIN_FUNCTION:
		break;
	case PIN_OUTPUT:
	case PIN_INPUT:
	case PIN_RESET:
		if (gpio_is_valid(pin))
			info("%s pin %s : %d\n", __func__, name, gpio_get_value(pin));
		break;
	case PIN_REGULATOR: {
		struct regulator *regulator;
		int voltage;

		regulator = regulator_get_optional(dev, name);
		if (IS_ERR(regulator)) {
			err("regulator_get(%s) fail\n", name);
			return PTR_ERR(regulator);
		}

		if (regulator_is_enabled(regulator) > 0)
			voltage = regulator_get_voltage(regulator);
		else
			voltage = 0;

		regulator_put(regulator);

		info("%s %s LDO : %d\n", __func__, name, voltage);
	} break;
	default:
		err("unknown act (%d) for pin\n", act);
		break;
	}

	return ret;
}

static int exynos_is_module_pins_dbg(struct is_module_enum *module, u32 scenario, u32 gpio_scenario)
{
	int ret = 0;
	u32 idx_max, idx;
	struct pinctrl *pinctrl;
	struct exynos_sensor_pin(*pin_ctrls)[GPIO_SCENARIO_MAX][GPIO_CTRL_MAX];
	struct exynos_platform_is_module *pdata;

	FIMC_BUG(!module);
	FIMC_BUG(!module->pdata);
	FIMC_BUG(gpio_scenario > 1);
	FIMC_BUG(scenario > SENSOR_SCENARIO_MAX);

	pdata = module->pdata;
	pinctrl = pdata->pinctrl;
	pin_ctrls = pdata->pin_ctrls;
	idx_max = pdata->pinctrl_index[scenario][gpio_scenario];

	/* print configs */
	for (idx = 0; idx < idx_max; ++idx) {
		info("[%s] pin_ctrl(act(%d), pin(%ld), val(%d), nm(%s)\n", module->sensor_name,
		      pin_ctrls[scenario][gpio_scenario][idx].act,
		      (pin_ctrls[scenario][gpio_scenario][idx].act == PIN_FUNCTION) ?
			      0 :
			      pin_ctrls[scenario][gpio_scenario][idx].pin,
		      pin_ctrls[scenario][gpio_scenario][idx].value,
		      pin_ctrls[scenario][gpio_scenario][idx].name);
	}

	/* do configs */
	for (idx = 0; idx < idx_max; ++idx) {
		ret = exynos_is_module_pin_debug(module->dev, pinctrl,
						 &pin_ctrls[scenario][gpio_scenario][idx]);
		if (ret) {
			err("[%s] exynos_is_module_pin_debug(%d) is fail(%d)", module->sensor_name, idx, ret);
			goto p_err;
		}
	}

p_err:
	return ret;
}

void is_get_gpio_ops(struct exynos_platform_is_module *pdata)
{
	pdata->gpio_cfg = exynos_is_module_pins_cfg;
	pdata->gpio_dbg = exynos_is_module_pins_dbg;
}
KUNIT_EXPORT_SYMBOL(is_get_gpio_ops);

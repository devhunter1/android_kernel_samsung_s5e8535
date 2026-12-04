/*
 * s2se912_regulator.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *              http://www.samsung.com
 *
 *  This program is free software; you can redistribute  it and/or modify it
 *  under  the terms of  the GNU General  Public License as published by the
 *  Free Software Foundation;  either version 2 of the  License, or (at your
 *  option) any later version.
 *
 */

#include <linux/bug.h>
#include <linux/delay.h>
#include <linux/err.h>
#include <linux/gpio.h>
#include <linux/of_gpio.h>
#include <linux/slab.h>
#include <linux/module.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/machine.h>
#include <linux/regulator/of_regulator.h>
#include <linux/pmic/s2se912-mfd.h>
#include <linux/pmic/s2se912-regulator.h>
#include <linux/pmic/s2p_regulator.h>
#include <linux/io.h>
#include <linux/reboot.h>
#include <linux/reset/exynos/exynos-reset.h>
#if IS_ENABLED(CONFIG_EXYNOS_ESCA)
#include <soc/samsung/esca.h>
#endif

static struct s2p_regulator_info *s2se912_static_info;

static unsigned int s2se912_of_map_mode(unsigned int f_mode)
{
	return s2p_of_map_mode(f_mode);
}

static int s2se912_set_mode(struct regulator_dev *rdev, unsigned int mode)
{
	struct s2p_regulator_info *s2se912_pmic_info = rdev_get_drvdata(rdev);
	int id = rdev_get_id(rdev);
	int ret = 0;

	if (!(S2SE912_BUCK_SR1 <= id && id <= S2SE912_BB2))
		return -EINVAL;

	ret = s2p_set_mode(rdev, s2se912_pmic_info, mode);

	return ret;
}

static unsigned int s2se912_get_mode(struct regulator_dev *rdev)
{
	struct s2p_regulator_info *s2se912_pmic_info = rdev_get_drvdata(rdev);
	int id = rdev_get_id(rdev);
	int ret = 0;

	if (!(S2SE912_BUCK_SR1 <= id && id <= S2SE912_BB2))
		return REGULATOR_MODE_INVALID;

	ret = s2p_get_mode(rdev, s2se912_pmic_info);

	return ret;
}

static int s2se912_enable(struct regulator_dev *rdev)
{
	struct s2p_regulator_info *s2se912_pmic_info = rdev_get_drvdata(rdev);

	return s2p_enable(s2se912_pmic_info, rdev);
}

static int s2se912_disable_regmap(struct regulator_dev *rdev)
{
	struct s2p_regulator_info *s2se912_pmic_info = rdev_get_drvdata(rdev);

	return s2p_disable_regmap(s2se912_pmic_info, rdev);
}

static int s2se912_is_enabled_regmap(struct regulator_dev *rdev)
{
	struct s2p_regulator_info *s2se912_pmic_info = rdev_get_drvdata(rdev);

	return s2p_is_enabled_regmap(s2se912_pmic_info, rdev);
}

static int s2se912_get_voltage_sel_regmap(struct regulator_dev *rdev)
{
	struct s2p_regulator_info *s2se912_pmic_info = rdev_get_drvdata(rdev);

	return s2p_get_voltage_sel_regmap(s2se912_pmic_info, rdev);
}

static int s2se912_set_voltage_sel_regmap(struct regulator_dev *rdev, unsigned sel)
{
	struct s2p_regulator_info *s2se912_pmic_info = rdev_get_drvdata(rdev);

	return s2p_set_voltage_sel_regmap(s2se912_pmic_info, rdev, sel);
}

static int s2se912_set_voltage_time_sel(struct regulator_dev *rdev,
				   unsigned int old_selector,
				   unsigned int new_selector)
{
	struct s2p_regulator_info *s2se912_pmic_info = rdev_get_drvdata(rdev);

	return s2p_set_voltage_time_sel(s2se912_pmic_info, rdev, old_selector, new_selector);
}

static int s2se912_set_ramp_delay(struct regulator_dev *rdev, int ramp_delay)
{
	return 0;
}

#define _REGULATOR_OPS(num)	s2se912_regulator_ops##num
static struct regulator_ops s2se912_regulator_ops = {
	.list_voltage		= regulator_list_voltage_linear,
	.map_voltage		= regulator_map_voltage_linear,
	.is_enabled		= s2se912_is_enabled_regmap,
	.enable			= s2se912_enable,
	.disable		= s2se912_disable_regmap,
	.get_voltage_sel	= s2se912_get_voltage_sel_regmap,
	.set_voltage_sel	= s2se912_set_voltage_sel_regmap,
	.set_voltage_time_sel	= s2se912_set_voltage_time_sel,
	.set_mode		= s2se912_set_mode,
	.get_mode		= s2se912_get_mode,
	.set_ramp_delay		= s2se912_set_ramp_delay,
};

#define REGULATORS_DEFINE(x)	{ ARRAY_SIZE(x), x }
static struct s2p_pmic_regulators_desc regulators[] = {
	REGULATORS_DEFINE(s2se912_regulators),
};

static int s2se912_read_pwron_status(void)
{
	uint8_t val = 0;
#if IS_ENABLED(CONFIG_EXYNOS_ESCA)
	struct s2p_regulator_info *s2se912_pmic_info = s2se912_static_info;

	exynos_esca_read_reg(s2se912_pmic_info->bus_info->bus_node, s2se912_pmic_info->bus_info->sid,
				S2SE912_RTC_ADDR, S2SE912_RTC_STATUS1, &val);

	pr_info("%s: 0x%02hhx\n", __func__, val);
#endif
	return (val & S2SE912_STATUS1_PWRON);
}

static int s2se912_read_mrb_status(void)
{
	uint8_t val = 0;
#if IS_ENABLED(CONFIG_EXYNOS_ESCA)
	struct s2p_regulator_info *s2se912_pmic_info = s2se912_static_info;

	exynos_esca_read_reg(s2se912_pmic_info->bus_info->bus_node, s2se912_pmic_info->bus_info->sid,
				S2SE912_RTC_ADDR, S2SE912_RTC_STATUS1, &val);

	pr_info("%s: 0x%02hhx\n", __func__, val);
#endif
	return (val & S2SE912_STATUS1_MR1B);
}

/*
 * @main_no : Main Pmic number. If main_no is 1, it is main pmic1.
 */
static int main_pmic_afm_init_val(struct s2p_regulator_bus **bus_info, const uint32_t main_no)
{
	if (main_no != 1) {
		pr_err("%s: main_no:(%d) is out of range\n", __func__, main_no);
		return -ENODEV;
	}

	*bus_info = s2se912_static_info->bus_info;

	return 0;
}

int main_pmic_afm_read_reg(uint32_t main_no, uint8_t reg, uint8_t *val)
{
	struct s2p_regulator_bus *bus_info = NULL;
	int ret = 0;

	ret = main_pmic_afm_init_val(&bus_info, main_no);
	if (ret < 0)
		return ret;

	return (bus_info) ? s2p_regulator_read_reg(bus_info, S2SE912_PM1_ADDR, reg, val) : -EINVAL;
}
EXPORT_SYMBOL_GPL(main_pmic_afm_read_reg);

int main_pmic_afm_update_reg(uint32_t main_no, uint8_t reg, uint8_t val, uint8_t mask)
{
	struct s2p_regulator_bus *bus_info = NULL;
	int ret = 0;

	ret = main_pmic_afm_init_val(&bus_info, main_no);
	if (ret < 0)
		return ret;

	return (bus_info) ? s2p_regulator_update_reg(bus_info, S2SE912_PM1_ADDR, reg, val, mask) : -EINVAL;
}
EXPORT_SYMBOL_GPL(main_pmic_afm_update_reg);

bool chk_main_pmic_info(uint32_t main_no)
{
	if (main_no != 1) {
		pr_err("%s: main_no(%d) is out of range\n", __func__, main_no);
		return false;
	}

	return (s2se912_static_info) ? true : false;
}
EXPORT_SYMBOL_GPL(chk_main_pmic_info);

bool main_pmic_chk_info(const uint32_t main_no)
{
	const int dev_type = main_no - 1;

	switch (dev_type) {
	case TYPE_S2SE912:
		return (s2se912_static_info) ? true : false;
	default:
		pr_err("%s: main_no(%u) is out of range\n", __func__, main_no);
		return false;
	}
}
EXPORT_SYMBOL_GPL(main_pmic_chk_info);

static int s2se912_get_bus_info(struct s2p_regulator_bus **bus_info, const uint32_t main_no)
{
	if (!main_pmic_chk_info(main_no))
		return -ENODEV;

	*bus_info = s2se912_static_info->bus_info;
	if (!*bus_info)
		return -EINVAL;

	return 0;
}

static int s2se912_chk_regulator_base_addr(const uint16_t base_addr)
{
	switch (base_addr) {
	case S2SE912_PM1_ADDR:
		break;
	default:
		pr_err("%s: base_addr(%u) is out of range\n", __func__, base_addr);
		return -EINVAL;
	}

	return 0;
}

int main_pmic_read_reg(uint32_t main_no, uint16_t base_addr, uint8_t reg, uint8_t *dest)
{
	struct s2p_regulator_bus *bus_info = NULL;
	int ret = 0;

	ret = s2se912_get_bus_info(&bus_info, main_no);
	if (ret < 0)
		return ret;

	ret = s2se912_chk_regulator_base_addr(base_addr);
	if (ret < 0)
		return ret;

	return s2p_regulator_read_reg(bus_info, base_addr, reg, dest);
}
EXPORT_SYMBOL_GPL(main_pmic_read_reg);

int main_pmic_update_reg(uint32_t main_no, uint16_t base_addr, uint8_t reg, uint8_t val, uint8_t mask)
{
	struct s2p_regulator_bus *bus_info = NULL;
	int ret = 0;

	ret = s2se912_get_bus_info(&bus_info, main_no);
	if (ret < 0)
		return ret;

	ret = s2se912_chk_regulator_base_addr(base_addr);
	if (ret < 0)
		return ret;

	return s2p_regulator_update_reg(bus_info, base_addr, reg, val, mask);
}
EXPORT_SYMBOL_GPL(main_pmic_update_reg);

int pmic_read_pwrkey_status(void)
{
	return s2se912_read_pwron_status();
}
EXPORT_SYMBOL_GPL(pmic_read_pwrkey_status);

int pmic_read_vol_dn_key_status(void)
{
	return s2se912_read_mrb_status();
}
EXPORT_SYMBOL_GPL(pmic_read_vol_dn_key_status);

#define DECLARE_JIG_ACOK(n, r, m, s, e) { .name = (n), .reg = (r), .mask = (m), .shift = (s), .en = (e) }
static struct s2p_reg_update s2se912_jig_acok[] = {
	DECLARE_JIG_ACOK("CTRL2_0", S2SE912_PM1_CTRL2_0, S2SE912_PM1_INST_ACOK_EN_MASK,
			S2SE912_PM1_INST_ACOK_EN_SHIFT, false),
	DECLARE_JIG_ACOK("CTRL2_1", S2SE912_PM1_CTRL2_1, S2SE912_PM1_JIG_REBOOT_EN_MASK,
			S2SE912_PM1_JIG_REBOOT_EN_SHIFT, false),
};

static int s2se912_jig_acok_update(struct s2p_regulator_info *s2se912_pmic_info)
{
	int ret = 0;
#if IS_ENABLED(CONFIG_EXYNOS_ESCA)
	uint32_t i = 0, cnt = 0;
	const uint32_t size = ARRAY_SIZE(s2se912_jig_acok);
	struct s2p_reg_update *jig_acok = s2se912_jig_acok;
	char buf[1024] = {0, };
	uint8_t val = 0;
	const bool jig_acok_en[] = {s2se912_pmic_info->inst_acok_en, s2se912_pmic_info->jig_reboot_en};

	if (size != ARRAY_SIZE(jig_acok_en))
		return -EINVAL;

	for (i = 0; i < size; i++) {
		jig_acok[i].en = jig_acok_en[i];
		ret = exynos_esca_update_reg(s2se912_pmic_info->bus_info->bus_node,
				s2se912_pmic_info->bus_info->sid, S2SE912_PM1_ADDR, jig_acok[i].reg,
						jig_acok[i].en << jig_acok[i].shift, jig_acok[i].mask);
		if (ret < 0) {
			pr_err("%s: update fail\n", __func__);
			return ret;
		}

		ret = exynos_esca_read_reg(s2se912_pmic_info->bus_info->bus_node,
				s2se912_pmic_info->bus_info->sid,
				S2SE912_PM1_ADDR, jig_acok[i].reg, &val);
		if (ret < 0) {
			pr_err("%s: read fail\n", __func__);
			return ret;
		}

		cnt += snprintf(buf + cnt, sizeof(buf) - 1, "%s(0x%02hhx%02hhx): 0x%02hhx, ",
				jig_acok[i].name, S2SE912_PM1_ADDR, jig_acok[i].reg, val);
	}

	dev_info(s2se912_pmic_info->dev, "%s: %s\n", __func__, buf);
#endif
	return ret;
}

static int s2se912_power_off(struct s2p_regulator_info *s2se912_static_info)
{
	struct s2p_regulator_info *s2se912_pmic_info = s2se912_static_info;

	if (!s2se912_pmic_info)
		return -ENODEV;

	return s2se912_jig_acok_update(s2se912_pmic_info);
}

static int s2se912_power_off_handler(struct sys_off_data *off_data)
{
	int ret = 0;
	struct s2p_regulator_info *s2se912_pmic_info = NULL;

	if (!off_data)
		return -ENODEV;

	s2se912_pmic_info = (struct s2p_regulator_info*)off_data->cb_data;
	ret = s2se912_power_off(s2se912_pmic_info);

	return ret;
}

#if IS_ENABLED(CONFIG_DRV_SAMSUNG_PMIC)
static int s2se912_base_address(uint8_t base_addr)
{
	switch (base_addr) {
	case S2SE912_VGPIO_ADDR:
	case S2SE912_COM_ADDR:
	case S2SE912_RTC_ADDR:
	case S2SE912_PM1_ADDR:
	case S2SE912_PM2_ADDR:
	case S2SE912_PM3_ADDR:
	case S2SE912_ADC_ADDR:
	case S2SE912_GPIO_ADDR:
	case S2SE912_EXT_BUCK_ADDR:
	case S2SE912_EXT_ADDR:
		break;
	default:
		pr_err("%s: base address error(0x%02hhx)\n", __func__, base_addr);
		return -EINVAL;
	}

	return 0;
}
#endif

#if IS_ENABLED(CONFIG_OF)
static int of_s2se912_regulator_parse_dt(struct device *dev,
					 struct s2p_pmic_data *pdata,
					 struct s2p_regulator_info *s2se912_pmic_info)
{
	struct device_node *pmic_np = NULL;
	int dev_type = s2se912_pmic_info->device_type;
	int ret = 0;
	uint32_t val = 0;

	dev_info(dev, "[MAIN PMIC] %s: start\n", __func__);

	pmic_np = dev->of_node;
	if (!pmic_np) {
		dev_err(dev, "could not find pmic sub-node\n");
		return -ENODEV;
	}

	ret = of_property_read_u32(pmic_np, "inst_acok_en", &val);
	if (ret)
		return -EINVAL;
	pdata->inst_acok_en = !!val;

	ret = of_property_read_u32(pmic_np, "jig_reboot_en", &val);
	if (ret)
		return -EINVAL;
	pdata->jig_reboot_en = !!val;

	ret = of_property_read_u32(pmic_np, "smpl_warn_vth", &val);
	if (!ret && !(val & ~0xF))
		pdata->smpl_warn_vth = val;
	else
		pdata->smpl_warn_vth = -1;

	ret = of_property_read_u32(pmic_np, "pre_smpl_warn_en", &val);
	if (ret)
		return -EINVAL;
	pdata->pre_smpl_warn_en = !!val;

	ret = of_property_read_u32(pmic_np, "pre_smpl_warn_lvl", &val);
	if (ret)
		return -EINVAL;
	pdata->pre_smpl_warn_lvl = val & 0xF;

	ret = of_s2p_regulator_parse_dt(dev, pdata, &regulators[dev_type], s2se912_pmic_info);
	if (ret < 0)
		return ret;

	dev_info(dev, "[MAIN PMIC] %s: end\n", __func__);

	return ret;
}
#else
static int of_s2se912_regulator_parse_dt(struct device *dev,
					 struct s2p_pmic_data *pdata,
					 struct s2p_regulator_info *s2se912_pmic_info)
{
	return 0;
}
#endif /* CONFIG_OF */

static void s2se912_init_jig_acok_info(struct s2p_regulator_info *s2se912_pmic_info,
					struct s2p_pmic_data *pdata)
{
	s2se912_pmic_info->inst_acok_en = pdata->inst_acok_en;
	s2se912_pmic_info->jig_reboot_en = pdata->jig_reboot_en;
}

static int s2se912_set_smpl_warn_vth(struct s2p_regulator_info *s2se912_pmic_info,
					int smpl_warn_vth)
{
	if (smpl_warn_vth < 0)
		return 0;

	return s2p_regulator_update_reg(s2se912_pmic_info->bus_info, S2SE912_PM1_ADDR, S2SE912_PM1_HK_CTRL6,
			smpl_warn_vth << S2SE912_PM1_D_SMPLWARN_LVL_SHIFT,
			S2SE912_PM1_D_SMPLWARN_LVL_MASK);
}

static int s2se912_set_pre_smpl_warn(const struct s2p_regulator_info *pmic_info,
		const bool pre_smpl_warn_en, const int pre_smpl_warn_lvl)
{
	int ret = 0;

	ret = s2p_regulator_update_reg(pmic_info->bus_info, S2SE912_PM1_ADDR, S2SE912_PM1_HK_CTRL5,
			pre_smpl_warn_en << S2SE912_PM1_D_EN_PRE_SMPLWARN_SHIFT,
			S2SE912_PM1_D_EN_PRE_SMPLWARN_MASK);
	if (ret < 0) {
		dev_err(pmic_info->dev, "%s: enable pre_smpl_warn fail(%d)\n", __func__, ret);
		return ret;
	}

	ret = s2p_regulator_update_reg(pmic_info->bus_info, S2SE912_PM1_ADDR, S2SE912_PM1_HK_CTRL6,
			pre_smpl_warn_lvl << S2SE912_PM1_D_PRE_SMPLWARN_LVL_SHIFT,
			S2SE912_PM1_D_PRE_SMPLWARN_LVL_MASK);
	if (ret < 0) {
		dev_err(pmic_info->dev, "%s: set pre_smpl_warn_level fail(%d)\n", __func__, ret);
		return ret;
	}

	return ret;
}

static int s2se912_init_regulators_info(struct s2p_regulator_info *s2se912_pmic_info,
					struct s2p_pmic_data *pdata)
{
	int ret = 0;

	s2se912_pmic_info->num_regulators = pdata->num_rdata;

	ret = s2se912_set_smpl_warn_vth(s2se912_pmic_info, pdata->smpl_warn_vth);
	if (ret < 0)
		return ret;

	ret = s2se912_set_pre_smpl_warn(s2se912_pmic_info, pdata->pre_smpl_warn_en, pdata->pre_smpl_warn_lvl);
	if (ret < 0)
		return ret;

	s2se912_init_jig_acok_info(s2se912_pmic_info, pdata);

	return ret;
}

static void s2se912_init_regulators_ops(struct s2p_pmic_regulators_desc *s2se912_regulators)
{
	uint32_t i = 0;

	for (i = 0; i < s2se912_regulators->count; i++) {
		s2se912_regulators->desc[i].ops = &_REGULATOR_OPS();
		s2se912_regulators->desc[i].of_map_mode = s2se912_of_map_mode;
	}
}

static int s2se912_init_bus(struct s2p_regulator_info *s2se912_pmic_info)
{
	struct s2p_regulator_bus *s2se912_bus_info = NULL;

	s2se912_bus_info = s2p_init_bus(s2se912_pmic_info->dev);
	if (!PTR_ERR(s2se912_bus_info))
		return -ENOMEM;

#if IS_ENABLED(CONFIG_EXYNOS_ESCA)
	s2se912_bus_info->read_reg = exynos_esca_read_reg;
	s2se912_bus_info->bulk_read = exynos_esca_bulk_read;
	s2se912_bus_info->write_reg = exynos_esca_write_reg;
	s2se912_bus_info->bulk_write = exynos_esca_bulk_write;
	s2se912_bus_info->update_reg = exynos_esca_update_reg;
#endif
	s2se912_pmic_info->bus_info = s2se912_bus_info;

	return 0;
}

static int s2se912_pmic_probe(struct i2c_client *i2c)
{
	struct s2p_pmic_data *pdata = NULL;
	struct s2p_regulator_info *s2se912_pmic_info = NULL;
	const int dev_type = (enum s2se912_types)of_device_get_match_data(&i2c->dev);
	int ret = 0;

	dev_info(&i2c->dev, "[MAIN PMIC] %s: start\n", __func__);

	pdata = devm_kzalloc(&i2c->dev, sizeof(struct s2p_pmic_data), GFP_KERNEL);
	if (!pdata)
		return -ENOMEM;

	s2se912_pmic_info = devm_kzalloc(&i2c->dev, sizeof(struct s2p_regulator_info), GFP_KERNEL);
	if (!s2se912_pmic_info)
		return -ENOMEM;

	s2se912_pmic_info->dev = &i2c->dev;
	s2se912_pmic_info->device_type = dev_type;
	s2se912_pmic_info->rdesc = &regulators[dev_type];
	s2se912_pmic_info->pm_addr = S2SE912_PM1_ADDR;
	s2se912_pmic_info->enable_shift_bit = S2SE912_ENABLE_SHIFT;
	s2se912_pmic_info->regulator_num = S2SE912_REG_MAX;

	ret = s2se912_init_bus(s2se912_pmic_info);
	if (ret < 0)
		return ret;

	s2se912_init_regulators_ops(&regulators[dev_type]);

	ret = of_s2se912_regulator_parse_dt(&i2c->dev, pdata, s2se912_pmic_info);
	if (ret < 0)
		goto err_bus_info;

	ret = s2p_init_src_info(s2se912_pmic_info, pdata);
	if (ret < 0)
		goto err_bus_info;

	s2se912_static_info = s2se912_pmic_info;

	i2c_set_clientdata(i2c, s2se912_pmic_info);

	ret = s2p_register_regulators(s2se912_pmic_info, pdata);
	if (ret < 0)
		goto err_bus_info;

	ret = s2se912_init_regulators_info(s2se912_pmic_info, pdata);
	if (ret < 0)
		goto err_bus_info;

#if IS_ENABLED(CONFIG_DRV_SAMSUNG_PMIC)
	s2se912_pmic_info->check_base_address = s2se912_base_address;
	if (!s2se912_pmic_info->check_base_address) {
		pr_err("%s: Invalid base check function\n", __func__);
		goto err_bus_info;
	}

	snprintf(s2se912_pmic_info->sysfs_name, sizeof(s2se912_pmic_info->sysfs_name) - 1, "%s",
			MFD_DEV_NAME);

	ret = s2p_create_sysfs(s2se912_pmic_info);
	if (ret < 0) {
		pr_err("%s: s2p_create_sysfs fail\n", __func__);
		goto err_bus_info;
	}
#endif

	ret = devm_register_sys_off_handler(&i2c->dev, SYS_OFF_MODE_POWER_OFF,
		SYS_OFF_PRIO_HIGH, s2se912_power_off_handler, s2se912_pmic_info);
	if (ret < 0) {
		dev_err(&i2c->dev, "%s: devm_register_sys_off_handler fail\n", __func__);
		goto err_bus_info;
	}

	exynos_reboot_register_pmic_ops(s2se912_read_pwron_status);

	dev_info(&i2c->dev, "[MAIN PMIC] %s: end\n", __func__);

	return 0;

err_bus_info:
	mutex_destroy(&s2se912_pmic_info->bus_info->bus_lock);

	return ret;
}

static void s2se912_pmic_remove(struct i2c_client *i2c)
{
	struct s2p_regulator_info *s2se912_pmic_info = i2c_get_clientdata(i2c);

#if IS_ENABLED(CONFIG_DRV_SAMSUNG_PMIC)
	s2p_remove_sysfs_entries(s2se912_pmic_info->pmic_sysfs->dev);
#endif
	s2p_pmic_remove(s2se912_pmic_info);
}

#if IS_ENABLED(CONFIG_OF)
static struct of_device_id s2se912_i2c_dt_ids[] = {
	{ .compatible = "samsung,s2se912_regulator", .data = (void*)TYPE_S2SE912 },
	{ },
};
MODULE_DEVICE_TABLE(of, s2se912_i2c_dt_ids);
#endif /* CONFIG_OF */

static struct i2c_driver s2se912_pmic_driver = {
	.driver = {
		.name = REGULATOR_DEV_NAME,
		.owner = THIS_MODULE,
		.suppress_bind_attrs = true,
#if IS_ENABLED(CONFIG_OF)
		.of_match_table = of_match_ptr(s2se912_i2c_dt_ids),
#endif /* CONFIG_OF */
	},
	.probe = s2se912_pmic_probe,
	.remove = s2se912_pmic_remove,
};

static int __init s2se912_regulator_i2c_init(void)
{
	pr_info("[MAIN_PMIC] %s: %s\n", REGULATOR_DEV_NAME, __func__);
	return i2c_add_driver(&s2se912_pmic_driver);
}
subsys_initcall(s2se912_regulator_i2c_init);

static void __exit s2se912_regulator_i2c_exit(void)
{
	i2c_del_driver(&s2se912_pmic_driver);
}
module_exit(s2se912_regulator_i2c_exit);

/* Module information */
MODULE_AUTHOR("Samsung Electronics");
MODULE_DESCRIPTION("SAMSUNG S2SE912 Regulator Driver");
MODULE_LICENSE("GPL");

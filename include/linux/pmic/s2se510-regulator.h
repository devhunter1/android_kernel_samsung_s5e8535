/*
 * s2se510-regulator.h - PMIC regulator for the S2SE510
 *
 *  Copyright (C) 2025 Samsung Electrnoics
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#ifndef __LINUX_S2SE510_REGULATOR_H
#define __LINUX_S2SE510_REGULATOR_H

#include <linux/pmic/s2se510-register.h>

#define REGULATOR_DEV_NAME		"s2se510-regulator"

/* BUCKs 1S to 12S */
#define S2SE510_BUCK_MIN1		300000
#define S2SE510_BUCK_STEP1		6250
/* BUCK SR1S */
#define S2SE510_BUCK_MIN2		600000
#define S2SE510_BUCK_STEP2		12500
/* BB SR1S */
#define S2SE510_BB_MIN			2600000
#define S2SE510_BB_STEP			12500
/* LDOs LVN 1S/2S/4S~7S/10S/14S/18S/20S */
#define S2SE510_LDO_MIN1		300000
#define S2SE510_LDO_STEP1		6250
/* LDOs LVP 3S/8S/9S/19S */
#define S2SE510_LDO_MIN2		1500000
#define S2SE510_LDO_STEP2		12500
/* LDOs MVP 11S~13S */
#define S2SE510_LDO_MIN3		1800000
#define S2SE510_LDO_STEP3		25000

/* Set LDO/BUCK soft time */
#define S2SE510_ENABLE_TIME_LDO		135
#define S2SE510_ENABLE_TIME_BUCK	130
#define S2SE510_ENABLE_TIME_BB		130

/* BUCK mask */
#define BUCK_RAMP_MASK			(0x03)
#define BUCK_RAMP_UP_SHIFT		6

/* CFG_PM reg WTSR_EN Mask */
#define S2SE510_WTSREN_MASK		MASK(1, 2)

/* LDO/BUCK output voltage control */
#define S2SE510_LDO_VSEL_MASK1		0xFF	/* LDO_OUT */
#define S2SE510_LDO_VSEL_MASK2		0x3F	/* LDO_CTRL */
#define S2SE510_BUCK_VSEL_MASK		0xFF
#define S2SE510_BUCK_N_VOLTAGES 	(S2SE510_BUCK_VSEL_MASK + 1)
#define S2SE510_BB_VSEL_MASK		0x7F	/* BB_OUT */

/* Buck/LDO Enable control [7:6] */
#define S2SE510_ENABLE_SHIFT		6
#define S2SE510_ENABLE_MASK		(0x03 << S2SE510_ENABLE_SHIFT)
#define S2SE510_SEL_VGPIO_ON		(0x01 << S2SE510_ENABLE_SHIFT)

#define _BUCK(macro)		S2SE510_BUCK##macro
#define _LDO(macro)		S2SE510_LDO##macro
#define _BB(macro)		S2SE510_BB##macro
#define BUCK_REG(ctrl)		S2SE510_BUCK##ctrl
#define LDO_REG(ctrl)		S2SE510_LDO##ctrl
#define _TIME(macro)		S2SE510_ENABLE_TIME##macro
#define _LDO_MIN(group)		S2SE510_LDO_MIN##group
#define _LDO_STEP(group)	S2SE510_LDO_STEP##group
#define _LDO_MASK(num)		S2SE510_LDO_VSEL_MASK##num
#define _BUCK_MIN(group)	S2SE510_BUCK_MIN##group
#define _BUCK_STEP(group)	S2SE510_BUCK_STEP##group
#define _BB_MIN(group)		S2SE510_BB_MIN##group
#define _BB_STEP(group)		S2SE510_BB_STEP##group

#define BUCK_DESC(_name, _id, g, v, e, t)	{		\
	.name		= _name,				\
	.id		= _id,					\
	.type		= REGULATOR_VOLTAGE,			\
	.owner		= THIS_MODULE,				\
	.min_uV		= _BUCK_MIN(g),				\
	.uV_step	= _BUCK_STEP(g),			\
	.n_voltages	= S2SE510_BUCK_N_VOLTAGES,		\
	.vsel_reg	= v,					\
	.vsel_mask	= S2SE510_BUCK_VSEL_MASK,		\
	.enable_reg	= e,					\
	.enable_mask	= S2SE510_ENABLE_MASK,			\
	.enable_time	= t,					\
}

#define LDO_DESC(_name, _id, g, v, v_m, e, t)	{	\
	.name		= _name,				\
	.id		= _id,					\
	.type		= REGULATOR_VOLTAGE,			\
	.owner		= THIS_MODULE,				\
	.min_uV		= _LDO_MIN(g),				\
	.uV_step	= _LDO_STEP(g),				\
	.n_voltages	= _LDO_MASK(v_m) + 1,			\
	.vsel_reg	= v,					\
	.vsel_mask	= _LDO_MASK(v_m),			\
	.enable_reg	= e,					\
	.enable_mask	= S2SE510_ENABLE_MASK,			\
	.enable_time	= t,					\
}

#define BB_DESC(_name, _id, g, v, e, t)	{			\
	.name		= _name,				\
	.id		= _id,					\
	.type		= REGULATOR_VOLTAGE,			\
	.owner		= THIS_MODULE,				\
	.min_uV		= _BB_MIN(),				\
	.uV_step	= _BB_STEP(),				\
	.n_voltages	= S2SE510_BB_VSEL_MASK + 1,		\
	.vsel_reg	= v,					\
	.vsel_mask	= S2SE510_BB_VSEL_MASK,			\
	.enable_reg	= e,					\
	.enable_mask	= S2SE510_ENABLE_MASK,			\
	.enable_time	= t,					\
}

#if IS_ENABLED(CONFIG_SOC_S5E8865)
enum s2se510_regulators {
	S2SE510_BUCK1,
	S2SE510_BUCK2,
	S2SE510_BUCK3,
	S2SE510_BUCK4,
	S2SE510_BUCK5,
	S2SE510_BUCK6,
	S2SE510_BUCK7,
	S2SE510_BUCK8,
	S2SE510_BUCK9,
	S2SE510_BUCK10,
	S2SE510_BUCK11,
	S2SE510_BUCK12,
	S2SE510_BUCK_SR1,
	S2SE510_BB1,
	S2SE510_LDO1,
	S2SE510_LDO2,
	S2SE510_LDO3,
	S2SE510_LDO4,
	S2SE510_LDO5,
	S2SE510_LDO6,
	S2SE510_LDO7,
	S2SE510_LDO8,
	S2SE510_LDO9,
	S2SE510_LDO10,
	S2SE510_LDO11,
	S2SE510_LDO12,
	S2SE510_LDO13,
	S2SE510_LDO14,
	S2SE510_LDO15,
	S2SE510_LDO16,
	S2SE510_LDO17,
	S2SE510_LDO18,
	S2SE510_LDO19,
	S2SE510_LDO20,
	S2SE510_REG_MAX,
};

static struct regulator_desc s2se510_regulators[] = {
	/* name, id, ops, group, vsel_reg, vsel_mask, enable_reg, ramp_delay */
	/* BUCK 1S to 12S, BUCK_SR1, BB_SR1 */
	//BUCK_DESC("BUCK1", _BUCK(1), 1, BUCK_REG(_BUCK1S_OUT1), BUCK_REG(_BUCK1S_CTRL), _TIME(_BUCK)),
	BUCK_DESC("BUCK2", _BUCK(2), 1, BUCK_REG(_BUCK2S_OUT1), BUCK_REG(_BUCK2S_CTRL), _TIME(_BUCK)),
	BUCK_DESC("BUCK3", _BUCK(3), 1, BUCK_REG(_BUCK3S_OUT1), BUCK_REG(_BUCK3S_CTRL), _TIME(_BUCK)),
	BUCK_DESC("BUCK4", _BUCK(4), 1, BUCK_REG(_BUCK4S_OUT1), BUCK_REG(_BUCK4S_CTRL), _TIME(_BUCK)),
	BUCK_DESC("BUCK5", _BUCK(5), 1, BUCK_REG(_BUCK5S_OUT2), BUCK_REG(_BUCK5S_CTRL), _TIME(_BUCK)),
	BUCK_DESC("BUCK6", _BUCK(6), 1, BUCK_REG(_BUCK6S_OUT1), BUCK_REG(_BUCK6S_CTRL), _TIME(_BUCK)),
	BUCK_DESC("BUCK7", _BUCK(7), 1, BUCK_REG(_BUCK7S_OUT1), BUCK_REG(_BUCK7S_CTRL), _TIME(_BUCK)),
	BUCK_DESC("BUCK8", _BUCK(8), 1, BUCK_REG(_BUCK8S_OUT1), BUCK_REG(_BUCK8S_CTRL), _TIME(_BUCK)),
	BUCK_DESC("BUCK9", _BUCK(9), 1, BUCK_REG(_BUCK9S_OUT1), BUCK_REG(_BUCK9S_CTRL), _TIME(_BUCK)),
	//BUCK_DESC("BUCK10", _BUCK(10), 1, BUCK_REG(_BUCK10S_OUT1), BUCK_REG(_BUCK10S_CTRL), _TIME(_BUCK)),
	//BUCK_DESC("BUCK11", _BUCK(11), 1, BUCK_REG(_BUCK11S_OUT1), BUCK_REG(_BUCK11S_CTRL), _TIME(_BUCK)),
	BUCK_DESC("BUCK12", _BUCK(12), 1, BUCK_REG(_BUCK12S_OUT2), BUCK_REG(_BUCK12S_CTRL), _TIME(_BUCK)),
	BUCK_DESC("BUCK_SR1", _BUCK(_SR1), 2, BUCK_REG(_SR1S_OUT1), BUCK_REG(_SR1S_CTRL), _TIME(_BUCK)),
	BB_DESC("BB_SR1", _BB(1), 1, BUCK_REG(_BB1S_OUT1), BUCK_REG(_BB1S_CTRL), _TIME(_BB)),

	/* LDO 1S to 20S */
	//LDO_DESC("LDO1", _LDO(1), 1, LDO_REG(_LDO1S_OUT1), 1, LDO_REG(_LDO1S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO2", _LDO(2), 1, LDO_REG(_LDO2S_OUT1), 1, LDO_REG(_LDO2S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO3", _LDO(3), 2, LDO_REG(_LDO3S_CTRL), 2, LDO_REG(_LDO3S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO4", _LDO(4), 1, LDO_REG(_LDO4S_OUT1), 1, LDO_REG(_LDO4S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO5", _LDO(5), 1, LDO_REG(_LDO5S_OUT1), 1, LDO_REG(_LDO5S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO6", _LDO(6), 1, LDO_REG(_LDO6S_OUT1), 1, LDO_REG(_LDO6S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO7", _LDO(7), 1, LDO_REG(_LDO7S_OUT1), 1, LDO_REG(_LDO7S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO8", _LDO(8), 2, LDO_REG(_LDO8S_CTRL), 2, LDO_REG(_LDO8S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO9", _LDO(9), 2, LDO_REG(_LDO9S_CTRL), 2, LDO_REG(_LDO9S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO10", _LDO(10), 1, LDO_REG(_LDO10S_OUT1), 1, LDO_REG(_LDO10S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO11", _LDO(11), 3, LDO_REG(_LDO11S_CTRL), 2, LDO_REG(_LDO11S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO12", _LDO(12), 3, LDO_REG(_LDO12S_CTRL), 2, LDO_REG(_LDO12S_CTRL), _TIME(_LDO)),
	LDO_DESC("LDO13", _LDO(13), 3, LDO_REG(_LDO13S_CTRL), 2, LDO_REG(_LDO13S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO14", _LDO(14), 1, LDO_REG(_LDO14S_OUT1), 1, LDO_REG(_LDO14S_CTRL), _TIME(_LDO)),
	LDO_DESC("LDO15", _LDO(15), 1, LDO_REG(_LDO15S_OUT1), 1, LDO_REG(_LDO15S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO16", _LDO(16), 1, LDO_REG(_LDO16S_OUT1), 1, LDO_REG(_LDO16S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO17", _LDO(17), 1, LDO_REG(_LDO17S_OUT1), 1, LDO_REG(_LDO17S_CTRL), _TIME(_LDO)),
	LDO_DESC("LDO18", _LDO(18), 1, LDO_REG(_LDO18S_OUT1), 1, LDO_REG(_LDO18S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO19", _LDO(19), 2, LDO_REG(_LDO19S_CTRL), 2, LDO_REG(_LDO19S_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO20", _LDO(20), 1, LDO_REG(_LDO20S_OUT1), 1, LDO_REG(_LDO20S_CTRL), _TIME(_LDO)),
};
#endif /* CONFIG_SOC_S5E8865 */
#endif /* __LINUX_S2SE510_REGULATOR_H */

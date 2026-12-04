/*
 * s2se110-regulator.h - PMIC regulator for the S2SE110
 *
 *  Copyright (C) 2024 Samsung Electrnoics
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

#ifndef __LINUX_S2SE110_REGULATOR_H
#define __LINUX_S2SE110_REGULATOR_H

#include <linux/pmic/s2se110-register.h>

#define REGULATOR_DEV_NAME		"s2se110-regulator"

/* BUCK: 1E ~ 4E  */
#define S2SE110_BUCK_MIN1		300000
#define S2SE110_BUCK_STEP1		6250

/* LV NLDO: 1E ~ 4E */
#define S2SE110_LDO_MIN1		300000
#define S2SE110_LDO_STEP1		6250

/* Set LDO/BUCK soft time */
#define S2SE110_ENABLE_TIME_LDO		128
#define S2SE110_ENABLE_TIME_BUCK	130

/* LDO/BUCK output voltage control */
#define S2SE110_LDO_VSEL_MASK		0xFF	/* LDO_OUT */
#define S2SE110_BUCK_VSEL_MASK		0xFF	/* BUCK_OUT */
#define S2SE110_BUCK_N_VOLTAGES 	(S2SE110_BUCK_VSEL_MASK + 1)

#define S2SE110_ENABLE_SHIFT		6
#define S2SE110_ENABLE_MASK		(0x03 << S2SE110_ENABLE_SHIFT)
#define S2SE110_SEL_VGPIO_ON		(0x01 << S2SE110_ENABLE_SHIFT)

#define _BUCK(macro)		S2SE110_BUCK##macro
#define _LDO(macro)		S2SE110_LDO##macro
#define BUCK_REG(ctrl)		S2SE110_BUCK##ctrl
#define LDO_REG(ctrl)		S2SE110_LDO##ctrl
#define _TIME(macro)		S2SE110_ENABLE_TIME##macro
#define _LDO_MIN(group)		S2SE110_LDO_MIN##group
#define _LDO_STEP(group)	S2SE110_LDO_STEP##group
#define _LDO_MASK(num)		S2SE110_LDO_VSEL_MASK##num
#define _BUCK_MIN(group)	S2SE110_BUCK_MIN##group
#define _BUCK_STEP(group)	S2SE110_BUCK_STEP##group

#define BUCK_DESC(_name, _id, g, v, e, t)	{		\
	.name		= _name,				\
	.id		= _id,					\
	.type		= REGULATOR_VOLTAGE,			\
	.owner		= THIS_MODULE,				\
	.min_uV		= _BUCK_MIN(g),				\
	.uV_step	= _BUCK_STEP(g),			\
	.n_voltages	= S2SE110_BUCK_N_VOLTAGES,		\
	.vsel_reg	= v,					\
	.vsel_mask	= S2SE110_BUCK_VSEL_MASK,		\
	.enable_reg	= e,					\
	.enable_mask	= S2SE110_ENABLE_MASK,			\
	.enable_time	= t,					\
}

#define LDO_DESC(_name, _id, g, v, e, t)	{		\
	.name		= _name,				\
	.id		= _id,					\
	.type		= REGULATOR_VOLTAGE,			\
	.owner		= THIS_MODULE,				\
	.min_uV		= _LDO_MIN(g),				\
	.uV_step	= _LDO_STEP(g),				\
	.n_voltages	= S2SE110_LDO_VSEL_MASK + 1,		\
	.vsel_reg	= v,					\
	.vsel_mask	= S2SE110_LDO_VSEL_MASK,		\
	.enable_reg	= e,					\
	.enable_mask	= S2SE110_ENABLE_MASK,			\
	.enable_time	= t,					\
}

enum s2se110_regulators {
	S2SE110_BUCK1,
	S2SE110_BUCK2,
	S2SE110_BUCK3,
	S2SE110_BUCK4,
	S2SE110_LDO1,
	S2SE110_LDO2,
	S2SE110_LDO3,
	S2SE110_LDO4,

	S2SE110_REG_MAX,
};

static struct regulator_desc s2se110_1_regulators[] = {
#if IS_ENABLED(CONFIG_SOC_S5E9965)
	/* EXT1 BUCK: 1E ~ 4E */
	BUCK_DESC("BUCK1", _BUCK(1), 1, BUCK_REG(_BUCK1_OUT1), BUCK_REG(_BUCK1_CTRL), _TIME(_BUCK)),
	BUCK_DESC("BUCK2", _BUCK(2), 1, BUCK_REG(_BUCK2_OUT1), BUCK_REG(_BUCK2_CTRL), _TIME(_BUCK)),
	BUCK_DESC("BUCK3", _BUCK(3), 1, BUCK_REG(_BUCK3_OUT1), BUCK_REG(_BUCK3_CTRL), _TIME(_BUCK)),
	BUCK_DESC("BUCK4", _BUCK(4), 1, BUCK_REG(_BUCK4_OUT1), BUCK_REG(_BUCK4_CTRL), _TIME(_BUCK)),
	/* EXT1 LDO: 1E ~ 4E */
	LDO_DESC("LDO1", _LDO(1), 1, LDO_REG(_LDO1_OUT1), LDO_REG(_LDO1_CTRL), _TIME(_LDO)),
	LDO_DESC("LDO2", _LDO(2), 1, LDO_REG(_LDO2_OUT1), LDO_REG(_LDO2_CTRL), _TIME(_LDO)),
	LDO_DESC("LDO3", _LDO(3), 1, LDO_REG(_LDO3_OUT1), LDO_REG(_LDO3_CTRL), _TIME(_LDO)),
	LDO_DESC("LDO4", _LDO(4), 1, LDO_REG(_LDO4_OUT1), LDO_REG(_LDO4_CTRL), _TIME(_LDO)),
#endif
};

static struct regulator_desc s2se110_2_regulators[] = {
#if IS_ENABLED(CONFIG_SOC_S5E9965)
	/* EXT2 BUCK: 1E ~ 4E */
	//BUCK_DESC("BUCK1", _BUCK(1), 1, BUCK_REG(_BUCK1_OUT1), BUCK_REG(_BUCK1_CTRL), _TIME(_BUCK)),
	//BUCK_DESC("BUCK2", _BUCK(2), 1, BUCK_REG(_BUCK2_OUT1), BUCK_REG(_BUCK2_CTRL), _TIME(_BUCK)),
	//BUCK_DESC("BUCK3", _BUCK(3), 1, BUCK_REG(_BUCK3_OUT1), BUCK_REG(_BUCK3_CTRL), _TIME(_BUCK)),
	//BUCK_DESC("BUCK4", _BUCK(4), 1, BUCK_REG(_BUCK4_OUT1), BUCK_REG(_BUCK4_CTRL), _TIME(_BUCK)),
	/* EXT2 LDO: 1E ~ 4E */
	//LDO_DESC("LDO1", _LDO(1), 1, LDO_REG(_LDO1_OUT1), LDO_REG(_LDO1_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO2", _LDO(2), 1, LDO_REG(_LDO2_OUT1), LDO_REG(_LDO2_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO3", _LDO(3), 1, LDO_REG(_LDO3_OUT1), LDO_REG(_LDO3_CTRL), _TIME(_LDO)),
	//LDO_DESC("LDO4", _LDO(4), 1, LDO_REG(_LDO4_OUT1), LDO_REG(_LDO4_CTRL), _TIME(_LDO)),
#endif
};
#endif /* __LINUX_S2SE110_REGULATOR_H */

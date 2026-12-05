/*
 * Samsung EXYNOS FIMC-IS (Imaging Subsystem) driver
 *
 * Copyright (C) 2014 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/io.h>

#include "pablo-hw-api-common.h"
#include "pablo-debug.h"
#include "is-config.h"

u32 is_hw_get_reg(void __iomem *base_addr, const struct is_reg *reg)
{
	u32 reg_value;

	reg_value = readl(base_addr + reg->sfr_offset);
#ifdef DEBUG_HW_SFR
	sfrinfo("[GET_REG] reg:[%s][0x%04X], reg_value(R):[0x%08X]\n",
		reg->reg_name, reg->sfr_offset,	reg_value);
#endif
	return reg_value;
}
EXPORT_SYMBOL_GPL(is_hw_get_reg);

void is_hw_set_reg(void __iomem *base_addr, const struct is_reg *reg, u32 val)
{
#ifdef DEBUG_HW_SFR
	sfrinfo("[SET_REG] reg:[%s][0x%04X], reg_value(W):[0x%08X]\n",
		reg->reg_name, reg->sfr_offset, val);
#endif
	writel(val, base_addr + reg->sfr_offset);
}
EXPORT_SYMBOL_GPL(is_hw_set_reg);

u8 is_hw_get_reg_u8(void __iomem *base_addr, const struct is_reg *reg)
{
	u8 reg_value;

	reg_value = readb(base_addr + reg->sfr_offset);
#ifdef DEBUG_HW_SFR
	sfrinfo("[GET_REG] reg:[%s][0x%04X], reg_value(R):[0x%08X]\n",
		reg->reg_name, reg->sfr_offset,	reg_value);
#endif
	return reg_value;
}
EXPORT_SYMBOL_GPL(is_hw_get_reg_u8);

void is_hw_set_reg_u8(void __iomem *base_addr, const struct is_reg *reg, u8 val)
{
#ifdef DEBUG_HW_SFR
	sfrinfo("[SET_REG] reg:[%s][0x%04X], reg_value(W):[0x%08X]\n",
		reg->reg_name, reg->sfr_offset, val);
#endif
	writeb(val, base_addr + reg->sfr_offset);
}
EXPORT_SYMBOL_GPL(is_hw_set_reg_u8);

u32 is_hw_get_field(void __iomem *base_addr, const struct is_reg *reg,
	const struct is_field *field)
{
	u32 reg_value;
	u32 field_value;

	reg_value = readl(base_addr + reg->sfr_offset);
	field_value = is_hw_get_field_value(reg_value, field);
#ifdef DEBUG_HW_SFR
	sfrinfo("[GET_FIELD] reg:[%s][0x%04X], field:[%s] reg_value(R):[0x%08X] val(R):[%d]\n",
		reg->reg_name, reg->sfr_offset, field->field_name, reg_value, field_value);
#endif
	return field_value;
}
EXPORT_SYMBOL_GPL(is_hw_get_field);

void is_hw_set_field(void __iomem *base_addr, const struct is_reg *reg,
	const struct is_field *field, u32 val)
{
	u32 reg_value;

	/* previous value reading */
	reg_value = readl(base_addr + (reg->sfr_offset));

	reg_value = is_hw_set_field_value(reg_value, field, val);

#ifdef DEBUG_HW_SFR
	sfrinfo("[SET_FIELD] reg:[%s][0x%04X], field:[%s] reg_value(W):[0x%08X] val(W):[%d]\n",
		reg->reg_name, reg->sfr_offset, field->field_name, reg_value, val);
#endif
	/* store reg value */
	writel(reg_value, base_addr + (reg->sfr_offset));
}
EXPORT_SYMBOL_GPL(is_hw_set_field);

u32 is_hw_get_field_value(u32 reg_value, const struct is_field *field)
{
	u32 field_mask = 0;
	u32 field_value = 0;

	field_mask = (field->bit_width >= 32) ? 0xFFFFFFFF : ((1 << field->bit_width) - 1);
	field_value = (reg_value >> (field->bit_start)) & (field_mask);

	return field_value;
}
EXPORT_SYMBOL_GPL(is_hw_get_field_value);

u32 is_hw_set_field_value(u32 reg_value, const struct is_field *field, u32 val)
{
	u32 field_mask = 0;

	field_mask = (field->bit_width >= 32) ? 0xFFFFFFFF : ((1 << field->bit_width) - 1);

	/* bit clear */
	reg_value &= ~(field_mask << field->bit_start);

	/* setting value */
	reg_value |= (val & field_mask) << (field->bit_start);

	return reg_value;
}
EXPORT_SYMBOL_GPL(is_hw_set_field_value);

static void _is_hw_dump_regs_klog(void __iomem *base_addr, const struct is_reg *regs, u32 total_cnt)
{
	u32 i;

	for (i = 0; i < total_cnt; i++)
		sfrinfo("[%s][0x%04X] 0x%08X\n", regs[i].reg_name, regs[i].sfr_offset,
			readl(base_addr + regs[i].sfr_offset));
}

static void _is_hw_dump_regs_mlog(void __iomem *base_addr, const struct is_reg *regs, u32 total_cnt)
{
	u32 i;

	for (i = 0; i < total_cnt; i++)
		sfrminfo("[%s][0x%04X] 0x%08X\n", regs[i].reg_name, regs[i].sfr_offset,
			 readl(base_addr + regs[i].sfr_offset));
}

void is_hw_dump_regs(void __iomem *base_addr, const char *hw_name, const struct is_reg *regs,
		     u32 total_cnt, u32 type)
{
	const char *name = hw_name ? hw_name : "UNKNWON";

	sfrinfo("[%s] DUMP start ======================\n", name);

	switch (type) {
	case IS_REG_DUMP_TO_KLOG:
		_is_hw_dump_regs_klog(base_addr, regs, total_cnt);
		break;
	case IS_REG_DUMP_TO_MLOG:
		_is_hw_dump_regs_mlog(base_addr, regs, total_cnt);
		break;
	default:
		is_err("%s:Not supported type(%d)\n", __func__, type);
		break;
	}

	sfrinfo("[%s] DUMP end ========================\n", name);
}
EXPORT_SYMBOL_GPL(is_hw_dump_regs);

void is_hw_dump_regs_hex(void __iomem *base_addr, const char *hw_name, u32 total_size)
{
	info("[%s] %s\n", hw_name, __func__);

	print_hex_dump(KERN_INFO, "[Dump]", DUMP_PREFIX_OFFSET, 32, 4,
					base_addr, total_size, false);
}
EXPORT_SYMBOL_GPL(is_hw_dump_regs_hex);

void pablo_hw_dump_regs(struct pablo_mmio *pmio, const struct is_reg *regs, u32 total_cnt, u32 type)
{
	char name[40];

	snprintf(name, sizeof(name), "%s(0x%llX)", pmio->name, pmio->phys_base);

	is_hw_dump_regs(pmio->mmio_base, name, regs, total_cnt, type);
}
EXPORT_SYMBOL_GPL(pablo_hw_dump_regs);

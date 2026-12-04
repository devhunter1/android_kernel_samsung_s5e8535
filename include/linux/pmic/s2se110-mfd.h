/*
 * s2se110-mfd.h - PMIC mfd driver for the S2SE110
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

#ifndef __LINUX_MFD_S2SE110_H
#define __LINUX_MFD_S2SE110_H

#include <linux/i2c.h>
#include <linux/pmic/s2p.h>
#include <linux/pmic/s2se110-register.h>

#define S2SE110_REG_INVALID			(0xFF)

/* VGPIO TX (PMIC -> AP) table */
#define S2SE110_VGI1_IRQ_EXTRA1			(1 << 3)
#define S2SE110_VGI2_IRQ_EXTRA2			(1 << 2)

#define S2SE110_BUCK_MAX		4 /* buck 1E ~ 4E */
#define S2SE110_TEMP_MAX		2
#define S2SE110_OVP_MAX			1

enum s2se110_irq_source {
	S2SE110_PMIC_INT1 = 0,
	S2SE110_PMIC_INT2,
	S2SE110_PMIC_INT3,
	S2SE110_PMIC_INT4,

	S2SE110_IRQ_GROUP_NR,
};

enum s2se110_irq {
	S2SE110_PMIC_IRQ_SYS_LDO_OK_F_INT1,
	S2SE110_PMIC_IRQ_SPMI_LDO_OK_F_INT1,
	S2SE110_PMIC_IRQ_INT120C_INT1,
	S2SE110_PMIC_IRQ_INT140C_INT1,
	S2SE110_PMIC_IRQ_TSD_INT1,
	S2SE110_PMIC_IRQ_WTSR_INT1,
	S2SE110_PMIC_IRQ_WRSTB_INT1,
	S2SE110_PMIC_IRQ_TX_TRAN_FAIL_INT1,

	S2SE110_PMIC_IRQ_OI_B1_INT2,
	S2SE110_PMIC_IRQ_OI_B2_INT2,
	S2SE110_PMIC_IRQ_OI_B3_INT2,
	S2SE110_PMIC_IRQ_OI_B4_INT2,
	S2SE110_PMIC_IRQ_OVP_INT2,

	S2SE110_PMIC_IRQ_OCP_B1_INT3,
	S2SE110_PMIC_IRQ_OCP_B2_INT3,
	S2SE110_PMIC_IRQ_OCP_B3_INT3,
	S2SE110_PMIC_IRQ_OCP_B4_INT3,

	S2SE110_PMIC_IRQ_PWRONF_INT4,
	S2SE110_PMIC_IRQ_PWRONR_INT4,
	S2SE110_PMIC_IRQ_GPIO_LVL_OK_F_INT4,
	S2SE110_PMIC_IRQ_CHECKSUM_INT4,
	S2SE110_PMIC_IRQ_PARITY_ERR_DATA_INT4,
	S2SE110_PMIC_IRQ_PARITY_ERR_ADDR_L_INT4,
	S2SE110_PMIC_IRQ_PARITY_ERR_ADDR_H_INT4,
	S2SE110_PMIC_IRQ_PARITY_ERR_CMD_INT4,

	S2SE110_IRQ_NR,
};

#define MFD_DEV_NAME "s2se110"

enum s2se110_types {
	TYPE_S2SE110_1,
	TYPE_S2SE110_2,

	TYPE_S2SE110_NR,
};

struct s2se110_dev {
	struct device *dev;
	struct s2p_dev *sdev;
	struct mfd_cell *cell;

	int cell_size;

	uint16_t vgpio;
	uint16_t com;
	uint16_t pm1;
	uint16_t pm2;
	uint16_t pm3;
	uint16_t buck;
	uint16_t ldo;
	uint16_t gpio;
	uint16_t ext;
	uint16_t ldo_trim;

	/* IRQ */
	struct mutex irq_lock;
	int irq_masks_cur[S2SE110_IRQ_GROUP_NR];
	int irq_masks_cache[S2SE110_IRQ_GROUP_NR];
	uint8_t irq_reg[S2SE110_IRQ_GROUP_NR];
};

extern int s2se110_irq_init(struct s2se110_dev *s2se110);
#endif /* __LINUX_MFD_S2SE110_H */

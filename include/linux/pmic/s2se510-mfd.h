/*
 * s2se510-mfd.h - PMIC mfd driver for the S2SE510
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

#ifndef __LINUX_MFD_S2SE510_H
#define __LINUX_MFD_S2SE510_H

#include <linux/i2c.h>
#include <linux/pmic/s2p.h>
#include <linux/pmic/s2se510-register.h>

/* VGPIO TX (PMIC -> AP) table */
#define S2SE510_VGI0_IRQ_S1		(1 << 3)

#define S2SE510_BUCK_MAX		13 /* BUCK1S ~ 12S, BB1S */
#define S2SE510_TEMP_MAX		2
#define S2SE510_OVP_MAX			1
#define BB1S_IDX			(12)

enum s2se510_irq_source {
	S2SE510_PMIC_INT1 = 0,
	S2SE510_PMIC_INT2,
	S2SE510_PMIC_INT3,
	S2SE510_PMIC_INT4,
	S2SE510_PMIC_INT5,
	S2SE510_PMIC_INT6,
	S2SE510_IRQ_GROUP_NR,
};

enum s2se510_irq {
	/* PMIC */
	S2SE510_PMIC_IRQ_SYS_LDO_OK_F_INT1,
	S2SE510_PMIC_IRQ_SPMI_LDO_OK_F_INT1,
	S2SE510_PMIC_IRQ_INT120C_INT1,
	S2SE510_PMIC_IRQ_INT140C_INT1,
	S2SE510_PMIC_IRQ_TSD_INT1,
	S2SE510_PMIC_IRQ_WTSR_INT1,
	S2SE510_PMIC_IRQ_WRSTB_INT1,
	S2SE510_PMIC_IRQ_TX_TRAN_FAIL_INT1,

	S2SE510_PMIC_IRQ_OI_B1S_INT2,
	S2SE510_PMIC_IRQ_OI_B2S_INT2,
	S2SE510_PMIC_IRQ_OI_B3S_INT2,
	S2SE510_PMIC_IRQ_OI_B4S_INT2,
	S2SE510_PMIC_IRQ_OI_B5S_INT2,
	S2SE510_PMIC_IRQ_OI_B6S_INT2,
	S2SE510_PMIC_IRQ_OI_B7S_INT2,
	S2SE510_PMIC_IRQ_OI_B8S_INT2,

	S2SE510_PMIC_IRQ_OI_B9S_INT3,
	S2SE510_PMIC_IRQ_OI_B10S_INT3,
	S2SE510_PMIC_IRQ_OI_B11S_INT3,
	S2SE510_PMIC_IRQ_OI_B12S_INT3,
	S2SE510_PMIC_IRQ_OI_BB1S_INT3,
	S2SE510_PMIC_IRQ_OVP_INT3,
	S2SE510_PMIC_IRQ_LDO_SCP_INT3,

	S2SE510_PMIC_IRQ_OCP_B1S_INT4,
	S2SE510_PMIC_IRQ_OCP_B2S_INT4,
	S2SE510_PMIC_IRQ_OCP_B3S_INT4,
	S2SE510_PMIC_IRQ_OCP_B4S_INT4,
	S2SE510_PMIC_IRQ_OCP_B5S_INT4,
	S2SE510_PMIC_IRQ_OCP_B6S_INT4,
	S2SE510_PMIC_IRQ_OCP_B7S_INT4,
	S2SE510_PMIC_IRQ_OCP_B8S_INT4,

	S2SE510_PMIC_IRQ_OCP_B9S_INT5,
	S2SE510_PMIC_IRQ_OCP_B10S_INT5,
	S2SE510_PMIC_IRQ_OCP_B11S_INT5,
	S2SE510_PMIC_IRQ_OCP_B12S_INT5,
	S2SE510_PMIC_IRQ_OCP_BB1S_INT5,
	S2SE510_PMIC_IRQ_UV_BB1S_INT5,
	S2SE510_PMIC_IRQ_BB1S_NTR_DET_INT5,

	S2SE510_PMIC_IRQ_PWRONF_INT6,
	S2SE510_PMIC_IRQ_PWRONR_INT6,
	S2SE510_PMIC_IRQ_GPIO_LVL_OK_F_INT6,
	S2SE510_PMIC_IRQ_CHECKSUM_INT6,
	S2SE510_PMIC_IRQ_PARITY_ERR_DATA_INT6,
	S2SE510_PMIC_IRQ_PARITY_ERR_ADDR_L_INT6,
	S2SE510_PMIC_IRQ_PARITY_ERR_ADDR_H_INT6,
	S2SE510_PMIC_IRQ_PARITY_ERR_CMD_INT6,

	S2SE510_IRQ_NR,
};

#define MFD_DEV_NAME "s2se510"

enum s2se510_types {
	TYPE_S2SE510,

	TYPE_S2SE510_NR,
};

struct s2se510_dev {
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

	/* IRQ */
	struct mutex irq_lock;
	int irq_masks_cur[S2SE510_IRQ_GROUP_NR];
	uint8_t irq_reg[S2SE510_IRQ_GROUP_NR];
};

extern int s2se510_irq_init(struct s2se510_dev *s2se510);
#endif /* __LINUX_MFD_S2SE510_H */

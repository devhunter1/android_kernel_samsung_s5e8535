/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 * Pablo v14.30 specific functions
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef IS_HW_CHAIN_H
#define IS_HW_CHAIN_H

#include "is-hw-config.h"
#include "is-config.h"

/* SYSREG register description */
enum sysreg_is_reg_name {
	SYSREG_R_MIPI_PHY_CON0,
	SYSREG_R_IS_USER_GLUE_CON0,
	SYSREG_R_IS_USER_GLUE_CON2,
	SYSREG_R_IS_USER_GLUE_CON4,
	SYSREG_R_IS_USER_GLUE_CON6,
	SYSREG_R_IS_USER_GLUE_CON8,
	SYSREG_R_IS_USER_GLUE_CON10,
	SYSREG_IS_REG_CNT
};

enum sysreg_is_reg_field {
	SYSREG_F_MIPI_DPHY_CONFIG,
	SYSREG_F_MIPI_RESETN_DPHY_S1,
	SYSREG_F_MIPI_RESETN_DPHY_S,
	SYSREG_F_MIPI_RESETN_DCPHY_S1,
	SYSREG_F_MIPI_RESETN_DCPHY_S,
	SYSREG_F_MUX_FOR_OTF0,
	SYSREG_F_MUX_FOR_OTF1,
	SYSREG_F_MASK_FOR_CSIS0_OTF,
	SYSREG_F_MASK_FOR_CSIS1_OTF,
	SYSREG_F_MASK_FOR_CSIS2_OTF,
	SYSREG_F_MASK_FOR_CSIS3_OTF,
	SYSREG_IS_REG_FIELD_CNT
};

enum s2mpu_list {
	SYSMMU_D0_IS_S2 = 0,
	SYSMMU_D1_IS_S2,
	SYSMMU_D_ICPU_S2,
	SYSMMU_D_MFCMSCL_S2,
	SYSMMU_DMAX_S2
};

#define GROUP_HW_MAX (GROUP_SLOT_MAX)

#define IORESOURCE_3AA0 0
#define IORESOURCE_3AA1 1
#define IORESOURCE_ISP0 2
#define IORESOURCE_MCS0 3 /* IS_MCSC */
#define IORESOURCE_MCS1 4 /* MFC_MCSC */
#define IORESOURCE_MAX 5

#define GROUP_SENSOR_MAX_WIDTH	12000
#define GROUP_SENSOR_MAX_HEIGHT	9000
#define GROUP_3AA_MAX_WIDTH	6560
#define GROUP_3AA_MAX_HEIGHT	4928
#define GROUP_ITP_MAX_WIDTH	3280
#define GROUP_ITP_MAX_HEIGHT	2464
#define GROUP_VRA_MAX_WIDTH	320
#define GROUP_VRA_MAX_HEIGHT	240
#define GROUP_MCSC_MFC_MAX_WIDTH	5760
#define GROUP_MCSC_MFC_MAX_HEIGHT	4320

/* RTA HEAP: 6MB */
#define IS_RESERVE_LIB_SIZE	(0x00600000)

/* ORBMCH DMA: Moved to user space */
#define TAAISP_ORBMCH_SIZE		(0)

/* DDK DMA: Moved into driver */
#define IS_TAAISP_SIZE		(0)

/* TNR DMA: Moved into driver*/
#define TAAISP_TNR_SIZE		(0)

/* Secure TNR DMA: Moved into driver */
#define TAAISP_TNR_S_SIZE	(0)

/* DDK HEAP: 90MB */
#define IS_HEAP_SIZE		(0x05A00000)

/* config_level */
#define QE_CFG_LEVEL (2)

/* Rule checker size for DDK */
#define IS_RCHECKER_SIZE_RO	(SZ_4M + SZ_1M)
#define IS_RCHECKER_SIZE_RW	(SZ_256K)

#define SYSREG_IS_BASE_ADDR	(0x15120000)

#define INTR_ID_BASE_OFFSET	(INTR_HWIP_MAX)
#define GET_IRQ_ID(y, x)	(x - (INTR_ID_BASE_OFFSET * y))
#define valid_3aaisp_intr_index(intr_index) \
	(intr_index >= 0 && intr_index < INTR_HWIP_MAX)

/* TODO: update below for 8365 */
/* Specific interrupt map belonged to each IP */

/* MC-Scaler */
#define USE_DMA_BUFFER_INDEX 0 /* 0 ~ 7 */
#define MCSC_OFFSET_X_ALIGN		(2)
#define MCSC_OFFSET_Y_ALIGN		(1)
#define MCSC_WIDTH_ALIGN 2
#define MCSC_HEIGHT_ALIGN 2
#define MCSC_POLY_RATIO_UP 14
#define MCSC_POLY_QUALITY_RATIO_DOWN 4
#define MCSC_POLY_RATIO_DOWN 16
#define MCSC_POLY_MAX_RATIO_DOWN 24
#define MCSC_POST_RATIO_DOWN 16
#define MCSC_POST_MAX_WIDTH 1060
#define MCSC_USE_DEJAG_TUNING_PARAM	(true) /* Only Use interface sync with DDK (MCSC setfile) */
#define MCSC_SETFILE_VERSION 0x14027437
/* #define MCSC_DJAG_ENABLE_SENSOR_BRATIO	(2000) */
#define MCSC_LINE_BUF_SIZE 3280
#define MCSC_DMA_MIN_WIDTH 2
#define HWFC_DMA_ID_OFFSET 7

#define CSIS0_QCH_EN_ADDR		(0x14400004)
#define CSIS1_QCH_EN_ADDR		(0x14410004)
#define CSIS2_QCH_EN_ADDR		(0x14420004)

#define IS_LLC_CACHE_HINT_SHIFT 4
#define IS_32B_WRITE_ALLOC_SHIFT 10

enum is_llc_cache_hint {
	IS_LLC_CACHE_HINT_INVALID = 0,
	IS_LLC_CACHE_HINT_BYPASS_TYPE,
	IS_LLC_CACHE_HINT_CACHE_ALLOC_TYPE,
	IS_LLC_CACHE_HINT_CACHE_NOALLOC_TYPE,
	IS_LLC_CACHE_HINT_VOTF_TYPE,
	IS_LLC_CACHE_HINT_LAST_BUT_SHARED,
	IS_LLC_CACHE_HINT_NOT_USED_FAR,
	IS_LLC_CACHE_HINT_LAST_ACCESS,
	IS_LLC_CACHE_HINT_MAX
};

const struct is_subdev_ops *pablo_get_is_subdev_sensor_ops(void);
#define pablo_get_is_subdev_ssvc_ops() (NULL)
const struct is_subdev_ops *pablo_get_is_subdev_ipp_ops(void);
const struct is_subdev_ops *pablo_get_is_subdev_isp_ops(void);
const struct is_subdev_ops *pablo_get_is_subdev_mcs_ops(void);

#endif

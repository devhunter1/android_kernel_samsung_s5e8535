/* SPDX-License-Identifier: GPL-2.0-only
 *
 * regs-sfr.h
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Register definition file for Samsung DisplayPort driver
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef _SFRDMA_REGS_H_
#define _SFRDMA_REGS_H_

#define SFRDMA_DATA_FORMAT_DPUFB(_v)		((_v) << 53)
#define SFRDMA_DATA_FORMAT_DPUFB_GET(_v)	(((_v) >> 53) & 0x1)
#define SFRDMA_DATA_FORMAT_SUBIP(_v)		((_v) << 48)
#define SFRDMA_DATA_FORMAT_SUBIP_GET(_v)	(((_v) >> 48) & 0x1f)
#define SFRDMA_DATA_FORMAT_ADDRESS(_v)		((_v) << 44)
#define SFRDMA_DATA_FORMAT_ADDRESS_GET(_v)	(((_v) >> 44) & 0xf)
#define SFRDMA_DATA_FORMAT_OFFSET(_v)		((_v) << 32)
#define SFRDMA_DATA_FORMAT_OFFSET_GET(_v)	(((_v) >> 32) & 0xffff)
#define SFRDMA_DATA_FORMAT_DATA(_v)		(_v << 0)
#define SFRDMA_DATA_FORMAT_DATA_GET(_v)		(_v & 0xffff)

/*
 *-------------------------------------------------------------------
 * DPUF_UNIT_DMA(L14)x2 DMA SFR list
 * base address : 0x1890_0000(DPUF0_DMA), 0x18B0_0000(DPUF1_DMA)
 * < Layer.offset >
 *  L14 - 0xE000
 * - EDMA : DMA for DQE CGC
 *        : Write SFR by DMA
 *        : update/write many registers quickly
 *
 * - dma_reg.c & regs-dqecgc.h
 *-------------------------------------------------------------------
 */
#define EDMA_CGC_ENABLE				0x0000
#define CGC_SRESET				(1 << 8)
#define CGC_OP_STATUS_SET3			(1 << 7)
#define CGC_OP_STATUS_SET2			(1 << 6)
#define CGC_OP_STATUS_SET1			(1 << 5)
#define CGC_OP_STATUS_SET0			(1 << 4)
#define CGC_OP_STATUS_ALL			(1 << 1)
#define CGC_START				(1 << 0)

#define EDMA_CGC_IN_CTRL_0			0x0008
#define CGC_IC_MAX(_v)				((_v) << 16)
#define CGC_IC_MAX_MASK				(0xff << 16)

#define EDMA_CGC_IN_CTRL_1			0x000C
#define CGC_START_EN_SET3			(1 << 3)
#define CGC_START_EN_SET2			(1 << 2)
#define CGC_START_EN_SET1			(1 << 1)
#define CGC_START_EN_SET0			(1 << 0)

#define EDMA_CGC_IN_CTRL_SIZE_0			0x0010
#define EDMA_CGC_IN_CTRL_SIZE_1			0x0014
#define EDMA_CGC_IN_CTRL_SIZE_2			0x0018
#define EDMA_CGC_IN_CTRL_SIZE_3			0x001C

#define EDMA_CGC_BASE_ADDR_SET0			0x0040
#define EDMA_CGC_BASE_ADDR_SET1			0x0044
#define EDMA_CGC_BASE_ADDR_SET2			0x0048
#define EDMA_CGC_BASE_ADDR_SET3			0x004C

#define EDMA_CGC_DEADLOCK_CTRL			0x0100
#define CGC_DEADLOCK_NUM(_v)			((_v) << 1)
#define CGC_DEADLOCK_NUM_MASK			(0x7fffffff << 1)
#define CGC_DEADLOCK_NUM_EN			(1 << 0)

#define EDMA_CGC_BUS_CTRL			0x0110
#define CGC_ARCACHE(_v)				((_v) << 0)
#define CGC_ARCACHE_MASK			(0xf << 0)

#define EDMA_CGC_LLC_CTRL			0x0114
#define CGC_DATA_SAHRE_TYPE(_v)			((_v) << 4)
#define CGC_DATA_SAHRE_TYPE_MASK		(0x3 << 4)
#define CGC_LLC_HINT(_v)			((_v) << 0)
#define CGC_LLC_HINT_MASK			(0x7 << 0)

#define EDMA_CGC_PERF_CTRL			0x0120
#define CGC_DEGRADATION_TIME(_v)		((_v) << 16)
#define CGC_DEGRADATION_TIME_MASK		(0xFFFF << 16)
#define CGC_IC_MAX_DEG(_v)			((_v) << 4)
#define CGC_IC_MAX_DEG_MASK			(0xFF << 4)
#define CGC_DEGRADATION_EN			(1 << 0)

/* _n: [0,7], _v: [0x0, 0xF] */
#define EDMA_CGC_QOS_LUT_LOW			0x0130
#define EDMA_CGC_QOS_LUT_HIGH			0x0134
#define CGC_QOS_LUT(_n, _v)			((_v) << (4*(_n)))
#define CGC_QOS_LUT_MASK(_n)			(0xF << (4*(_n)))

#define EDMA_CGC_DYNAMIC_GATING_EN		0x0140
#define CGC_SRAM_CG_EN				(1 << 31)
#define CGC_DG_EN(_n, _v)			((_v) << (_n))
#define CGC_DG_EN_MASK(_n)			(1 << (_n))
#define CGC_DG_EN_ALL				(0x7FFFFFFF << 0)

#define EDMA_CGC_MST_SECURITY			0x200
#define EDMA_CGC_SLV_SECURITY			0x204

#define EDMA_CGC_DEBUG_CTRL			0x0300
#define CGC_DEBUG_SEL(_v)			((_v) << 16)
#define CGC_DEBUG_EN				(0x1 << 0)

#define EDMA_CGC_DEBUG_DATA			0x0304

#define EDMA_CGC_PSLV_ERR_CTRL			0x030c
#define CGC_PSLVERR_CTRL			(1 << 0)

#define EDMA_CGC_IRQ                            (0x0330)
#define CGC_INVLID_SFR_ADDR_IRQ                 (1 << 22)
#define CGC_CONFIG_ERR_IRQ                      (1 << 21)
#define CGC_READ_SLAVE_ERR_IRQ                  (1 << 19)
#define CGC_DEADLOCK_IRQ                        (1 << 17)
#define CGC_FRAME_DONE_IRQ                      (1 << 16)
#define CGC_ALL_IRQ_CLEAR                       (0x6B << 16)
#define CGC_INVLID_SFR_ADDR_MASK                (1 << 7)
#define CGC_CONFIG_ERR_MASK                     (1 << 6)
#define CGC_READ_SLAVE_ERR_MASK                 (1 << 4)
#define CGC_DEADLOCK_MASK                       (1 << 2)
#define CGC_FRAME_DONE_MASK                     (1 << 1)
#define CGC_ALL_IRQ_MASK                        (0x6B << 1)
#define CGC_IRQ_ENABLE                          (1 << 0)

#define EDMA_CGC_IRQ_DCPU			(0x0334)
#define	CGC_INVALID_SFR_ADDR_IRQ		(1 << 22)
#define CGC_CONFIG_ERR_IRQ			(1 << 21)
#define CGC_READ_SLAVE_ERR_IRQ			(1 << 19)
#define CGC_DEADLOCK_IRQ			(1 << 17)
#define CGC_FRAME_DONE_IRQ			(1 << 16)
#define CGC_INVALID_SFR_ADDR_MASK		(1 << 7)
#define CGC_CONFIG_ERR_MASK			(1 << 6)
#define CGC_READ_SLAVE_ERR_MASK			(1 << 4)
#define CGC_DEADLOCK_MASK			(1 << 2)
#define CGC_FRAME_DONE_MASK			(1 << 1)
#define CGC_IRQ_ENABLE				(1 << 0)

#define EDMA_CGC_CONFIG_ERR_STATUS		0x0740
#define CGC_CFG_ERR_GET(_v)			(((_v) >> 0) & 0xF)

#define EDMA_SHD_OFFSET				0x0800

#endif /* _SFRDMA_REGS_H_ */

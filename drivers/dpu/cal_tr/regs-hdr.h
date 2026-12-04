/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) 2023 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Dongho Lee <dh205.lee@samsung.com>
 *
 * Register definition file for Samsung Display Pre-Processor driver
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#ifndef _REGS_HDR_H_
#define _REGS_HDR_H_

/*
 *-------------------------------------------------------------------
 * HDR(L0~L7) SFR list
 * L0,L2,L3,L4,L5,L6 : V2P4_l
 * L1,L7             : V2P4
 *
 * base address : 0x1686_0000
 * < Layer.offset >
 *  L0      L1      L2      L3      L4      L5      L6      L7
 *  0x0000  0x1000  0x2000  0x3000  0x4000  0x5000  0x6000  0x7000
 *
 *-------------------------------------------------------------------
 */

#define HDR_SHD_OFFSET			(0x0800)
#define IS_HDR_LAYER(_l)		(_l == 1 || _l == 7)

/*---------------------------------- V2P4_l ------------------------------------*/
#define WCG_CON				(0x0000)

/*-----[ EOTF : Electro-Optical Transfer Function ]---------------------------*/
#define WCG_EOTF_LUT_REG_CNT		(66)
#define WCG_EOTF_LUT_VS(_n)		(0x0010 + ((_n) * 0x4))

/*-----[ GM : Gamut Mapping ]-------------------------------------------------*/
#define WCG_GM_COEF_REG_CNT		(9)
#define WCG_GM_COEF(_n)			(0x0200 + ((_n) * 0x4))

#define WCG_GM_OFF_REG_CNT		(3)
#define WCG_GM_OFF(_n)			(0x0224 + ((_n) * 0x4))

/*-----[ OETF : Inverse EOTF ]------------------------------------------------*/
#define WCG_OETF_LUT_REG_CNT		(29)
#define WCG_OETF_LUT_VS(_n)		(0x0290 + ((_n) * 0x4))

/*---------------------------------- V2P4 -------------------------------*/
#define HDR_HDR_CON			(0x0000)

/*-----[ EOTF : Electro-Optical Transfer Function ]---------------------------*/
#define HDR_EOTF_SCALER			(0x0004)

#define HDR_EOTF_LUT_TS_REG_CNT		(20)
#define HDR_EOTF_LUT_TS(_n)		(0x0010 + ((_n) * 0x4))

#define HDR_EOTF_LUT_VS_REG_CNT		(20)
#define HDR_EOTF_LUT_VS(_n)		(0x0060 + ((_n) * 0x4))

/*-----[ GM : Gamut Mapping ]-------------------------------------------------*/
#define HDR_GM_COEF_REG_CNT		(9)
#define HDR_GM_COEF(_n)			(0x00B0 + ((_n) * 0x4))

#define HDR_GM_OFF_REG_CNT		(3)
#define HDR_GM_OFF(_n)			(0x00D4 + ((_n) * 0x4))

/*-----[ TM : Tone Mapping ]--------------------------------------------------*/
#define HDR_TM_COEF_REG_CNT		(3)
#define HDR_TM_COEF(_n)			(0x00E0 + ((_n) * 0x4))

#define HDR_TM_YMIX_TF			(0x00EC)
#define HDR_TM_YMIX_VF			(0x00F0)
#define HDR_TM_YMIX_SLOPE		(0x00F4)
#define HDR_TM_YMIX_DV			(0x00F8)

#define HDR_TM_LUT_TS_REG_CNT		(24)
#define HDR_TM_LUT_TS(_n)		(0x00FC + ((_n) * 0x4))

#define HDR_TM_LUT_VS_REG_CNT		(24)
#define HDR_TM_LUT_VS(_n)		(0x015C + ((_n) * 0x4))

/*-----[ OETF : Inverse EOTF ]------------------------------------------------*/
#define HDR_OETF_LUT_TS_REG_CNT		(24)
#define HDR_OETF_LUT_TS(_n)		(0x01BC + ((_n) * 0x4))

#define HDR_OETF_LUT_VS_REG_CNT		(24)
#define HDR_OETF_LUT_VS(_n)		(0x021C + ((_n) * 0x4))

#endif /* __HDR_REGS_H__ */

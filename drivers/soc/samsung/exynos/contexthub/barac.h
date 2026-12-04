/*
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */

#ifndef __BARAC_H__
#define __BARAC_H__

/* BARAC SFR */
#define BA_WINDOW_STATUS                (0x0)
#define BA_WINDOW_CTRL                  (0x4)
#define BA_WINDOW_BASE_ADDR             (0x8)
#define BA_WINDOW_END_ADDR              (0xC)
#define BA_WINDOW_REMAP_ADDR            (0x10)

#define REG_BARAC_BA_OFFSET             (0x1000)
#define REG_BARAC_BA_CTRL_OFFSET        (REG_BARAC_BA_OFFSET + 0x000)
#define BA_CTRL_UNMAP_BLOCK_ENABLE      (0x1 << 0)
#define REG_BARAC_BA_IRQ_MASK_OFFSET    (REG_BARAC_BA_OFFSET + 0x008)
#define BA_IRQ_MASK_IRQ_MASK            (0x1 << 0)
#define REG_BARAC_BA_LOG_CTRL_OFFSET    (REG_BARAC_BA_OFFSET + 0x010)
#define BA_LOG_CTRL_AW_CAPT_MODE_FIRST  (0x0 << 24)
#define BA_LOG_CTRL_AW_CAPT_EN_ENABLE   (0x1 << 16)
#define BA_LOG_CTRL_AR_CAPT_MODE_FIRST  (0x0 << 8)
#define BA_LOG_CTRL_AR_CAPT_EN_ENABLE   (0x1 << 0)
#define REG_BARAC_BA_LOG_ST_OFFSET      (REG_BARAC_BA_OFFSET + 0x014)
#define BA_LOG_ST_AW_CONFLIT            (0x1 << 9)
#define BA_LOG_ST_AW_CART               (0x1 << 8)
#define BA_LOG_ST_AR_CONFLIT            (0x1 << 1)
#define BA_LOG_ST_AR_CART               (0x1 << 0)
#define REG_BARAC_BA_LOG_CLR_OFFSET     (REG_BARAC_BA_OFFSET + 0x018)
#define BA_LOG_CLR_AW_CAPT_CLEAR        (0x1 << 8)
#define BA_LOG_CLR_AR_CAPT_CLEAR        (0x1 << 0)
#define REG_BARAC_BA_ARLOG0_OFFSET      (REG_BARAC_BA_OFFSET + 0x01C)
#define REG_BARAC_BA_ARLOG1_OFFSET      (REG_BARAC_BA_OFFSET + 0x020)
#define BA_ARLOG1_ARLOG_ARQOS_BIT       (26)
#define BA_ARLOG1_ARLOG_ARQOS           (0xF << BA_ARLOG1_ARLOG_ARQOS_BIT)
#define BA_ARLOG1_ARLOG_ARSIZE_BIT      (23)
#define BA_ARLOG1_ARLOG_ARSIZE          (0x7 << BA_ARLOG1_ARLOG_ARSIZE_BIT)
#define BA_ARLOG1_ARLOG_ARPROT_BIT      (20)
#define BA_ARLOG1_ARLOG_ARPROT          (0x7 << BA_ARLOG1_ARLOG_ARPROT_BIT)
#define BA_ARLOG1_ARLOG_ARLOCK_BIT      (18)
#define BA_ARLOG1_ARLOG_ARLOCK          (0x3 << BA_ARLOG1_ARLOG_ARLOCK_BIT)
#define BA_ARLOG1_ARLOG_ARCACHE_BIT     (14)
#define BA_ARLOG1_ARLOG_ARCACHE         (0xF << BA_ARLOG1_ARLOG_ARCACHE_BIT)
#define BA_ARLOG1_ARLOG_ARBURST_BIT     (12)
#define BA_ARLOG1_ARLOG_ARBURST         (0x3 << BA_ARLOG1_ARLOG_ARBURST_BIT)
#define BA_ARLOG1_ARLOG_ARLEN_BIT       (8)
#define BA_ARLOG1_ARLOG_ARLEN           (0xF << BA_ARLOG1_ARLOG_ARLEN_BIT)
#define BA_ARLOG1_ARLOG_ARADDR39_32_BIT (0)
#define BA_ARLOG1_ARLOG_ARADDR39_32     (0xFF << BA_ARLOG1_ARLOG_ARADDR39_32_BIT)
#define REG_BARAC_BA_ARLOG2_OFFSET      (REG_BARAC_BA_OFFSET + 0x024)
#define REG_BARAC_BA_ARLOG3_OFFSET      (REG_BARAC_BA_OFFSET + 0x028)
#define REG_BARAC_BA_AWLOG0_OFFSET      (REG_BARAC_BA_OFFSET + 0x02C)
#define REG_BARAC_BA_AWLOG1_OFFSET      (REG_BARAC_BA_OFFSET + 0x030)
#define BA_AWLOG1_AWLOG_AWQOS_BIT       (26)
#define BA_AWLOG1_AWLOG_AWQOS           (0xF << BA_AWLOG1_AWLOG_AWQOS_BIT)
#define BA_AWLOG1_AWLOG_AWSIZE_BIT      (23)
#define BA_AWLOG1_AWLOG_AWSIZE          (0x7 << BA_AWLOG1_AWLOG_AWSIZE_BIT)
#define BA_AWLOG1_AWLOG_AWPROT_BIT      (20)
#define BA_AWLOG1_AWLOG_AWPROT          (0x7 << BA_AWLOG1_AWLOG_AWPROT_BIT)
#define BA_AWLOG1_AWLOG_AWLOCK_BIT      (18)
#define BA_AWLOG1_AWLOG_AWLOCK          (0x3 << BA_AWLOG1_AWLOG_AWLOCK_BIT)
#define BA_AWLOG1_AWLOG_AWCACHE_BIT     (14)
#define BA_AWLOG1_AWLOG_AWCACHE         (0xF << BA_AWLOG1_AWLOG_AWCACHE_BIT)
#define BA_AWLOG1_AWLOG_AWBURST_BIT     (12)
#define BA_AWLOG1_AWLOG_AWBURST         (0x3 << BA_AWLOG1_AWLOG_AWBURST_BIT)
#define BA_AWLOG1_AWLOG_AWLEN_BIT       (8)
#define BA_AWLOG1_AWLOG_AWLEN           (0xF << BA_AWLOG1_AWLOG_AWLEN_BIT)
#define REG_BARAC_BA_AWLOG2_OFFSET      (REG_BARAC_BA_OFFSET + 0x034)
#define REG_BARAC_BA_AWLOG3_OFFSET      (REG_BARAC_BA_OFFSET + 0x038)

#define BARAC_AW_WIN_EN     (1 << 8)
#define BARAC_AR_WIN_EN     (1 << 0)
#define BARAC_ARW_WIN_EN    (BARAC_AW_WIN_EN | BARAC_AR_WIN_EN)
#define BARAC_ADDR_SHIFT    12

#endif

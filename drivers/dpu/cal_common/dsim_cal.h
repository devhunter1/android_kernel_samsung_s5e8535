/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) 2019 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Header file for SAMSUNG DSIM CAL
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __SAMSUNG_DSIM_CAL_H__
#define __SAMSUNG_DSIM_CAL_H__

#include <exynos_panel.h>
#include <cal_config.h>

/* TODO: Delete */
#if IS_ENABLED(CONFIG_SOC_S5E9965)
#include "cal_ts/regs-dsim.h"
#elif IS_ENABLED(CONFIG_SOC_S5E9955)
#include "cal_sl/regs-dsim.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8855)
#include "cal_st/regs-dsim.h"
#elif IS_ENABLED(CONFIG_SOC_S5E9945)
#include "cal_rt/regs-dsim.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8865)
#include "cal_tr/regs-dsim.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8535)
#include "cal_rc/regs-dsim.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8365)
#include "cal_tl/regs-dsim.h"
#endif

#define DSIM_PIXEL_FORMAT_RGB24			0x3E
#define DSIM_PIXEL_FORMAT_BPP                  24
#define MAX_DSIM_DATALANE_CNT			4

/* EVT1 feature */
#define DPHY_PLL_CLK_GATE_EN	0

#define DSIM_LANE_CLOCK		(1 << 0)
#define DSIM_LANE_DATA0		(1 << 1)
#define DSIM_LANE_DATA1		(1 << 2)
#define DSIM_LANE_DATA2		(1 << 3)
#define DSIM_LANE_DATA3		(1 << 4)

#define MIPI_DSI_ERR_SOT			(1 << 0)
#define MIPI_DSI_ERR_SOT_SYNC			(1 << 1)
#define MIPI_DSI_ERR_EOT_SYNC			(1 << 2)
#define MIPI_DSI_ERR_ESCAPE_MODE_ENTRY_CMD	(1 << 3)
#define MIPI_DSI_ERR_LOW_POWER_TRANSMIT_SYNC	(1 << 4)
#define MIPI_DSI_ERR_HS_RECEIVE_TIMEOUT		(1 << 5)
#define MIPI_DSI_ERR_FALSE_CONTROL		(1 << 6)
#define MIPI_DSI_ERR_ECC_SINGLE_BIT		(1 << 8)
#define MIPI_DSI_ERR_ECC_MULTI_BIT		(1 << 9)
#define MIPI_DSI_ERR_CHECKSUM			(1 << 10)
#define MIPI_DSI_ERR_DATA_TYPE_NOT_RECOGNIZED	(1 << 11)
#define MIPI_DSI_ERR_VCHANNEL_ID_INVALID	(1 << 12)
#define MIPI_DSI_ERR_INVALID_TRANSMIT_LENGTH	(1 << 13)

/*
 * DSI_PROTOCAL_VIOLATION[15] is for protocol violation that is caused
 * EoTp missing So this bit is ignored because of not supporting
 * @S.LSI AP
 */
#define MIPI_DSI_ERR_PROTOCAL_VIOLATION		(1 << 15)
#define MIPI_DSI_ERR_BIT_MASK			(0x3f7f)

#define DSIM_VBP	0
#define DSIM_VSYNC	1
#define DSIM_V_ACTIVE	2
#define DSIM_VFP	3

struct dsim_bist {
	bool en;
	enum {
		DSIM_COLOR_BAR = 0,
		DSIM_GRAY_GRADATION,
		DSIM_USER_DEFINED,
		DSIM_PRB7_RANDOM,
		DSIM_BIST_MODE_MAX,
	} mode;
};


struct dsim_clks {
	u32 hs_clk;
	u32 esc_clk;
	u32 byte_clk;
	u32 word_clk;
};

struct dsim_regs {
	void __iomem *regs;
	void __iomem *ss_regs;
	void __iomem *phy_regs;
	void __iomem *phy_regs_ex;
};

struct dsim_pll_param {
	const char *name;
	unsigned int p;
	unsigned int m;
	unsigned int s;
	unsigned int k;
	unsigned int mfr;
	unsigned int mrr;
	unsigned int sel_pf;
	unsigned int icp;
	unsigned int afc_enb;
	unsigned int extafc;
	unsigned int feed_en;
	unsigned int fsel;
	unsigned int fout_mask;
	unsigned int rsel;
	bool dither_en;

	unsigned int pll_freq; /* in/out parameter: Mhz */
	unsigned int esc_freq; /* Mhz */
	unsigned int cmd_underrun_cnt;
};

enum dsim_op_mode {
	DSIM_VIDEO_MODE = 0,
	DSIM_COMMAND_MODE = 1,
	DSIM_VIDEO_HYBRID_MODE = 2,
};

enum dsim_hperiod_mode {
	HSA_MODE = 1 << 0,
	HBP_MODE = 1 << 1,
	HFP_MODE = 1 << 2,
	HSE_MODE = 1 << 3,
};

enum dsi_intf_type {
	DSIM_DSI_INTF_DPHY,
	DSIM_DSI_INTF_CPHY,
	DSIM_DSI_INTF_MAX,
};

enum dsim_wide_freq_hop_range {
	DSIM_WIDE_FRE_HOP_LOW = 0,
	DSIM_WIDE_FRE_HOP_MID,
	DSIM_WIDE_FRE_HOP_HIGH,
};

enum type_of_ddi {
	TYPE_OF_SM_DDI = 0,
	TYPE_OF_MAGNA_DDI,
	TYPE_OF_NORMAL_DDI,
};

enum dsim_cmd_fifo {
	CMD_FIFO_PH             = 1 << 0,
	CMD_FIFO_PL             = 1 << 1,
	CMD_FIFO_SYNC_PH        = 1 << 2,
	CMD_FIFO_SYNC_PL        = 1 << 3,
	CMD_FIFO_RX             = 1 << 4,
};

struct stdphy_pms {
	unsigned int p;
	unsigned int m;
	unsigned int s;
	unsigned int k;
	unsigned int mfr;
	unsigned int mrr;
	unsigned int sel_pf;
	unsigned int icp;
	unsigned int afc_enb;
	unsigned int extafc;
	unsigned int feed_en;
	unsigned int fsel;
	unsigned int fout_mask;
	unsigned int rsel;
	bool dither_en;
};

struct dphy_timing_value {
	unsigned int bps;
	unsigned int clk_prepare;
	unsigned int clk_zero;
	unsigned int clk_post;
	unsigned int clk_trail;
	unsigned int hs_prepare;
	unsigned int hs_zero;
	unsigned int hs_trail;
	unsigned int lpx;
	unsigned int hs_exit;
	unsigned int b_dphyctl;
};

struct cphy_timing_value {
	unsigned int sps;
	unsigned int trio_prepare;
	unsigned int trio_prebegin;
	unsigned int trio_post;
	unsigned int lpx;
	unsigned int hs_exit;
	unsigned int trio_settle;
	unsigned int b_cphyctl;
};

struct dsim_reg_config {
	struct ip_version	version;
	struct dpu_panel_timing	p_timing;
	struct dsim_bist	bist;
	enum dsim_op_mode	mode;
	enum dsi_intf_type 	intf_type;
	struct stdphy_pms	dphy_pms;
	enum type_of_ddi	ddi_type;
	unsigned int		bpc;
	unsigned int		data_lane_cnt;
	unsigned int		vt_compensation;
	struct exynos_dsc	dsc;
	unsigned int		cmd_underrun_cnt;
	unsigned int		line_cmd_allow;
	unsigned int		line_stable_vfp;
	u32			burst_cmd_en;
	u32			drive_strength;
	u32                     lp_tx_drive_imp_ctrl;
	bool			emul_mode;
	bool			lp_force_en;
	bool			ignore_rx_trail;
	bool			ulps_fh_skip;
	bool			fh_exit_hiber;
	bool			pll_sleep_self_ulps;
	bool			prefer_burst_mode;
	u32			emission_num;
};

#define DSIM_CAL_LINE_CNT_CPHY		3
#define DSIM_CAL_CLK_DIVIDER_CPHY	7
#define DSIM_CAL_HS_THRESHOLD_CPHY	500

#define DSIM_CAL_LINE_CNT_DPHY		4
#define DSIM_CAL_CLK_DIVIDER_DPHY	16
#define DSIM_CAL_HS_THRESHOLD_DPHY	1500

#ifndef DSIM_LINK_STATUS0_VT_HSTATE_HIDLE
#define DSIM_LINK_STATUS0_VT_HSTATE_HIDLE	(0x1)
#endif

struct cal_phy_priv {
	enum dsi_intf_type 	type;
	int			line_cnt;
	u32			div;
	u32			hs_thres;
};

void dsim_regs_desc_init(void __iomem *reg_base, const char *name,
		enum dsim_regs_type type, unsigned int id);

/*************** DSIM CAL APIs exposed to DSIM driver ***************/
int dsim_reg_get_link_clock(u32 id);

/* DSIM control */
void dsim_reg_init(u32 id, struct dsim_reg_config *config,
		struct dsim_clks *clks, bool panel_ctrl);
void dsim_reg_start(u32 id);
int dsim_reg_stop(u32 id, u32 lanes);
void dsim_reg_recovery_process(u32 id);

/* For operation mode switching */
void dsim_reg_config_new_opmode(u32 id, struct dsim_reg_config *config, struct dsim_clks *clks);

/* ULPS control */
int dsim_reg_exit_ulps_and_start(u32 id, u32 ddi_type, u32 lanes);
int dsim_reg_stop_and_enter_ulps(u32 id, u32 ddi_type, u32 lanes);

/* DSIM interrupt control */
int dsim_reg_get_int_and_clear(u32 id);
void dsim_reg_clear_int(u32 id, u32 int_src);
int dsim_reg_get_int(u32 id);
void dsim_reg_wait_clear_int(u32 id, u32 int_num);

/* DSIM read/write command control */
void dsim_reg_wr_tx_header(u32 id, u8 d_id, u8 d0, u8 d1, bool bta);
void dsim_reg_wr_tx_payload(u32 id, u32 payload);
void dsim_reg_wr_tx_sync_header(u32 id, u8 d_id, u8 d0, u8 d1, bool bta);
void dsim_reg_wr_tx_sync_payload(u32 id, u32 payload);
bool dsim_reg_is_fifo_empty(u32 id, u32 fifo_mask);
int dsim_reg_wait_fifo_empty_timeout(u32 id, u32 fifo_mask, unsigned long timeout_us);
bool dsim_reg_is_fifo_writable(u32 id, u32 fifo_type, u32 cmd_cnt);
int dsim_reg_get_sync_pl_fifo_remain_bytes(u32 id);

u32 dsim_reg_get_rx_fifo(u32 id);
int dsim_reg_rx_err_handler(u32 id, u32 rx_fifo);

void dsim_reg_set_burst_cmd(u32 id, enum dsim_op_mode mode);
void dsim_reg_enable_packetgo(u32 id, u32 en);
void dsim_reg_set_packetgo_ready(u32 id);
void dsim_reg_set_cmd_allow(u32 id, u32 en);

/* For reading DSIM shadow SFR */
void dsim_reg_enable_shadow_read(u32 id, u32 en);

/* For window update and multi resolution feature */
void dsim_reg_function_reset(u32 id);
void dsim_reg_set_partial_update(u32 id, struct dsim_reg_config *config);
void dsim_reg_set_mres(u32 id, struct dsim_reg_config *config);
void dsim_reg_set_cm_underrun_lp_ref(u32 id, u32 lp_ref);
void dsim_reg_set_cmd_ctrl(u32 id, struct dsim_reg_config *config,
						struct dsim_clks *clks);
void dsim_reg_set_porch(u32 id, struct dsim_reg_config *config);

/* DSIM BIST for test */
void dsim_reg_set_bist(u32 id, bool en, u32 mode);

void dsim_reg_set_cmd_transfer_mode(u32 id, u32 lp);
u32 dsim_reg_get_cmd_tansfer_mode(u32 id);

#if defined(CONFIG_EXYNOS_DMA_DSIMFC)
void dsim_reg_set_cmd_access_mode(u32 id, u32 dma_en);
u32  dsim_reg_get_cmd_access_mode(u32 id);
#endif

/* Frequency Hopping feature for EVT1 */
void dsim_reg_set_dphy_freq_hopping(u32 id, u32 p, u32 m, u32 k, u32 en);

/* For reading DSIM STATUS */
bool dsim_reg_check_ppi_stuck(u32 id);
void dsim_reg_set_datalane_state(u32 id);
int dsim_reg_get_linecount(u32 id, struct dsim_reg_config config);
u32 dsim_reg_get_display_mode(u32 id);
u32 dsim_reg_get_vt_hstatus(u32 id);

#if defined(CONFIG_EXYNOS_PLL_SLEEP)
bool dsim_reg_is_pll_sleep_state(u32 id);
int dsim_reg_wait_exit_pll_sleep(u32 id);
#else
static inline bool dsim_reg_is_pll_sleep_state(u32 id) { return 0; }
static inline int dsim_reg_wait_exit_pll_sleep(u32 id) { return 0; }
#endif

#if defined(CONFIG_EXYNOS_PLL_SLEEP)
void dsim_reg_set_pll_sleep_enable(u32 id, u32 en);
void dsim_reg_release_prt_on1(u32 id);
#else
static inline void dsim_reg_set_pll_sleep_enable(u32 id, u32 en) { }
#endif

void dsim_reg_set_pll_sleep_block(u32 id, u32 block);
void dsim_reg_set_pll_sleep_block_release(u32 id);
void dsim_reg_stop_pll_sleep(u32 id, u32 stop);

int dsim_reg_vhm_hopping_pre_process(u32 id);
int dsim_reg_vhm_hopping_post_process(u32 id);

/* DSIM SFR dump */
void __dsim_dump(u32 id, struct dsim_regs *regs);
#endif /* __SAMSUNG_DSIM_CAL_H__ */

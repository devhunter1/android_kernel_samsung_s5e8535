/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) 2021 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Headef file for DPU bts.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __EXYNOS_DRM_BTS_H__
#define __EXYNOS_DRM_BTS_H__

#include "linux/kthread.h"
#include <linux/types.h>
#include <soc/samsung/exynos_pm_qos.h>
#include <soc/samsung/bts.h>
#if IS_ENABLED(CONFIG_ARM_EXYNOS_DEVFREQ) || IS_ENABLED(CONFIG_ARM_EXYNOS_ESCA_DEVFREQ)
#include <soc/samsung/exynos-devfreq.h>
#else
static inline unsigned long exynos_devfreq_get_domain_freq(unsigned int devfreq_type)
{
	return 0;
}
#endif

struct decon_device;
struct exynos_drm_crtc;

#define BTS_DISP_FACTOR		100UL
#define BTS_WIN_MAX		(16)
#define BTS_DPP_MAX		(18)
#define BTS_DPU_MAX		(4)
#define BTS_PORT_MAX		(4)
#define BTS_DECON_MAX		(4)

#define BTS_NAME_LEN		16
#define BTS_CUSTOM_BW_MAX	16

enum dpu_win_state {
	DPU_WIN_STATE_DISABLED = 0,
	DPU_WIN_STATE_COLOR,
	DPU_WIN_STATE_BUFFER,
};

enum decon_bts_scen {
	DPU_BS_DEFAULT		= 0,
	DPU_BS_UHD,		/* for UHD 8-bit rotation case */
	DPU_BS_UHD_10B,		/* for UHD 10-bit rotation case */
	DPU_BS_DP_DEFAULT,
	/* add scenario index if necessary */
	DPU_BS_MAX
};

enum decon_tdm_resource {
	DPU_TDM_HDR,
	DPU_TDM_SAJC,
	DPU_TDM_SBWC,
	DPU_TDM_MAX,
};

struct exynos_drm_crtc;
struct dpu_bts_ops {
	void (*init)(struct exynos_drm_crtc *exynos_crtc);
	void (*release_bw)(struct exynos_drm_crtc *exynos_crtc);
	void (*calc_bw)(struct exynos_drm_crtc *exynos_crtc, bool retain_prev_disp_freq);
	void (*update_bw)(struct exynos_drm_crtc *exynos_crtc, bool shadow_updated);
	void (*deinit)(struct exynos_drm_crtc *exynos_crtc);
	void (*print_info)(const struct exynos_drm_crtc *exynos_crtc);
	void (*prepare)(const struct exynos_drm_crtc *exynos_crtc);
	void (*set_custom_bw)(struct exynos_drm_crtc *exynos_crtc, char *name, bool enable);
};

struct dpu_bts_bw {
	u32 val;
	u32 ch_num;
};

struct dpu_bts_overlap {
	u32 pos;
	u32 bw;
	u32 port;
	u8 is_start;
};

struct dpu_bts_win_config {
	enum dpu_win_state state;
	u32 src_x;
	u32 src_y;
	u32 src_w;
	u32 src_h;
	u32 src_f_w;
	u32 src_f_h;
	int dst_x;
	int dst_y;
	u32 dst_w;
	u32 dst_h;
	bool is_rot;
	bool is_flip;
	bool is_comp;
	bool is_hdr;
	int dpp_ch;
	u32 format;
	u64 mod;
};

struct bts_layer_position {
	u32 x1;
	u32 x2; /* x2 = x1 + width */
	u32 y1;
	u32 y2; /* y2 = y1 + height */
};

struct bts_dpp_info {
	bool used;
	u32 bpp;
	u32 src_h;
	u32 src_w;
	u32 src_f_w;
	u32 src_f_h;
	struct bts_layer_position dst;
	u32 bw;
	bool rotation;
	bool compression;
	const char *fmt_name;
	bool hdr;
};

struct bts_decon_info {
	struct bts_dpp_info dpp[BTS_DPP_MAX];
	u32 vclk; /* Khz */
	u32 lcd_w;
	u32 lcd_h;
};

struct bts_customer_extra_info {
	char name[BTS_NAME_LEN];
	u32 port;
	u32 width;
	u32 height;
	u32 bpp;
	u32 enable;
};

struct dpu_bts {
	bool enabled;
	u32 image_height;
	u32 image_width;
	u32 resol_clk;
	u32 peak;
	u32 read_bw;
	u32 write_bw;
	u32 total_bw;
	u32 overlay_bw;
	u32 overlay_peak;
	u32 overlap_layer_cnt;
	u32 prev_total_bw;
	u32 restore_total_bw;
	u32 prev_peak_bw;
	u32 max_disp_freq;
	u32 prev_max_disp_freq;
	u32 ppc;
	u32 ppc_rotator;
	u32 ppc_scaler;
	u32 ppc_scaler_comp;
	u32 delay_comp;
	u32 delay_scaler;
	u32 inner_width;
	u32 inner_util;
	u32 bus_width;
	u32 rot_util;
	u32 dfs_lv_cnt;
	u32 *dfs_lv;
	u32 vbp;
	u32 vfp;
	u32 vsa;
	u32 fps;
	u32 v_blank_t;
	u32 bus_overhead;
	/* includes writeback dpp */
	struct dpu_bts_bw bw[BTS_DPP_MAX];
	struct bts_customer_extra_info *customer_bw_info;
	u32 customer_req_count;
	u64 customer_bw[BTS_PORT_MAX];

	/* each decon must know other decon's BW to get overall BW */
	u32 ch_bw[BTS_DECON_MAX][BTS_DPU_MAX];
	int bw_idx;
	u32 scen_idx[DPU_BS_MAX];
	u32 df_mif_idx;
	u32 df_int_idx;
	u32 df_disp_idx;
	u32 tdm_rsc_count[DPU_TDM_MAX];
	struct bts_decon_info bts_info;
	struct dpu_bts_ops *ops;
	struct exynos_pm_qos_request mif_qos;
	struct exynos_pm_qos_request int_qos;
	struct exynos_pm_qos_request disp_qos;

	s32 int_default;
	s32 mif_default;

	struct dpu_bts_win_config win_config[BTS_WIN_MAX];
	struct dpu_bts_win_config wb_config;
	u8 total_layer_cnt;

	struct bts_bw bw_applied;
	u32 bw_limit;
	bool is_max_perf;
	struct completion bts_comp;
	struct task_struct *bts_thread;
	struct kthread_worker bts_worker;
	struct kthread_work bts_work;
	struct kthread_work prepare_work;
	struct mutex bts_lock;
	void *hint;
	u32 top_scen_idx;
};

extern struct dpu_bts_ops dpu_bts_control;

void dpu_bts_hint_init(struct decon_device *decon);
void dpu_bts_hint_read(struct decon_device *decon, char *buf, int size);
void dpu_bts_hint_write(struct decon_device *decon, u32 id, u32 param, u32 data);
void dpu_bts_hint_calc(struct decon_device *decon);
void dpu_bts_hint_update(struct decon_device *decon, bool shadow_updated);
void dpu_bts_hint_release(struct decon_device *decon);
#endif /* __EXYNOS_DRM_BTS_H__ */

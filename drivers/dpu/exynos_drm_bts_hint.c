// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * BTS hint file for Samsung EXYNOS DPU driver
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <uapi/linux/sched/types.h>
#include <linux/of_device.h>
#include <exynos_drm_decon.h>
#include <exynos_drm_bts.h>
#include <exynos_drm_crtc.h>
#include <exynos_drm_format.h>
#include <exynos_drm_debug.h>
#include <soc/samsung/bts.h>

#define WITHIN_TOLERANCE(val, target, tol) \
	((val) >= ((target) - (tol)) && (val) <= ((target) + (tol)))

#define DEBOUNCER_MIN_FREQ	1
#define HINT_SPARE		2
#define HINT_NAME_LEN		16
#define HINT_SCEN_EXCLUDE	0xFE
#define HINT_SCEN_ALL		0xFF
#define HINT_PRINT_FORMAT "[%d][%s:%u,%s]\n\t%u %u %u %u %u\n\t%u %u %u %u %u\n\t%u %u %u %u\n\t%u %u %u\n"

static int dpu_bts_hint_log_level = 6;
module_param(dpu_bts_hint_log_level, int, 0600);
MODULE_PARM_DESC(dpu_bts_hint_log_level, "log level for dpu bts hint [default : 6]");

#define DPU_DEBUG_BTS_HINT(id, fmt, ...)	\
	dpu_pr_debug("BTS-HINT", id, dpu_bts_hint_log_level, fmt, ##__VA_ARGS__)

#define DPU_WARN_BTS_HINT(id, fmt, ...)	\
	dpu_pr_warn("BTS-HINT", id, dpu_bts_hint_log_level, fmt, ##__VA_ARGS__)

#define DPU_INFO_BTS_HINT(id, fmt, ...)	\
	dpu_pr_info("BTS-HINT", id, dpu_bts_hint_log_level, fmt, ##__VA_ARGS__)

#define DPU_ERR_BTS_HINT(id, fmt, ...)	\
	dpu_pr_err("BTS-HINT", id, dpu_bts_hint_log_level, fmt, ##__VA_ARGS__)


enum hint_params {
	BTS_HINT_SCENE = 0,
	BTS_HINT_ENABLE,
	BTS_HINT_WIDTH,
	BTS_HINT_HEIGHT,
	BTS_HINT_FPS,
	BTS_HINT_TOTAL_LAYER,
	BTS_HINT_PIXELS,
	BTS_HINT_YUV,
	BTS_HINT_HDR,
	BTS_HINT_HDR10,
	BTS_HINT_ROT,
	BTS_HINT_NON_COMP,
	BTS_HINT_SUSPICIOUS,
	BTS_HINT_XBGR_VIDEO,
	BTS_HINT_RATIO_H,
	BTS_HINT_RATIO_V,
	BTS_HINT_MIF,
	BTS_HINT_INT,
	BTS_HINT_DISP,

	BTS_HINT_MAX,

	BTS_FREQ_LINK_SCEN,
	BTS_FREQ_LINK_DISP_FREQ,
	BTS_FREQ_LINK_TARGET_DEV,
	BTS_FREQ_LINK_TARGET_FREQ,

	BTS_FREQ_LINK_MAX,

	BTS_HINT_DEBOUNCE_FRAME,
	BTS_HINT_DEBOUNCE_MAX,
};

struct condition {
	u32 scen_idx;
	u32 width;
	u32 height;
	u32 fps;
	u32 total_layer;
	u32 pixels;

	bool en;
	bool yuv;
	bool hdr;
	bool hdr10;
	bool rot;
	bool non_comp;
	u32 ratio_h;
	u32 ratio_v;

	bool format_match_enough;
	bool suspicious_layer;
	bool xbgr_video;

	bool verified;
};

struct performance {
	u32 mif_freq;
	u32 int_freq;
	u32 disp_freq;
};

struct debouncer {
	u32 freq;
	u32 cnt;
};

struct freq_link {
	u32 scen_idx;
	u32 disp_freq;
	u32 target_dev;
	u32 target_freq;
};

struct workload {
	u32 id;
	char name[HINT_NAME_LEN];
	bool load;
	struct condition cond;
	struct performance required;
};

struct bts_hint {
	struct workload *workload;
	u32 en_cnt;
	u32 reserved_id;
	u32 debounce_frame;
	u32 freq_link_count;
	u32 *ex_scen;
	int ex_scen_cnt;
	struct debouncer debouncer;
	struct freq_link *freq_link;

	struct performance old;
	struct performance new;

	bool apply_next_disp_level;
};

static void __update_enable_count(struct bts_hint *h)
{
	struct workload *w;
	struct condition *c;
	u32 cnt = 0;
	int i;

	for (i = 1; i <= h->reserved_id; ++i) {
		w = &h->workload[i];
		c = &w->cond;
		if (c->en)
			++cnt;
	}

	h->en_cnt = cnt;
}

#define BOOST_DRV_TYPE_MIF 0
#define BOOST_DRV_TYPE_INT 1
#define BOOST_DRV_TYPE_DISP 2

static u32 __find_disp_level(struct decon_device *decon, u32 freq)
{
	int level;

	for (level = (decon->bts.dfs_lv_cnt - 1); level >= 0; level--) {
		if (freq <= decon->bts.dfs_lv[level])
			break;
	}

	return level < 0 ? 0 : level;
}

static void
__notify_bts_hint(struct decon_device *decon,
		  bool mif_changed, bool int_changed, bool disp_changed)
{
	struct bts_hint *h = (struct bts_hint *)decon->bts.hint;
	struct performance *new = &h->new;

	if (mif_changed)
		bts_boost_freq(BOOST_DRV_TYPE_MIF, new->mif_freq, decon->bts.bw_idx);
	if (int_changed)
		bts_boost_freq(BOOST_DRV_TYPE_INT, new->int_freq, decon->bts.bw_idx);

	if (mif_changed || int_changed || disp_changed) {
		DPU_DEBUG_BTS_HINT(decon->id, "%s: [MIF] %u [INT] %u [DISP] %u\n",
				__func__, new->mif_freq, new->int_freq, new->disp_freq);
	}
}

static void __update_performance(struct bts_hint *h, struct performance *required)
{
	struct performance *new = &h->new;

	new->mif_freq = max(required->mif_freq, new->mif_freq);
	new->int_freq = max(required->int_freq, new->int_freq);
	new->disp_freq = max(required->disp_freq, new->disp_freq);
}

static void __reset_workload(struct bts_hint *h)
{
	struct workload *w;
	int i;

	h->apply_next_disp_level = false;
	for (i = 1; i <= h->reserved_id; ++i) {
		w = &h->workload[i];
		w->load = false;
	}
}

static void __reset_debouncer(struct bts_hint *h)
{
	struct debouncer *deb = &h->debouncer;

	deb->freq = DEBOUNCER_MIN_FREQ;
	deb->cnt = 0;
}

static void __apply_debounce_freq(struct bts_hint *h)
{
	struct performance *old = &h->old;
	struct performance *new = &h->new;
	struct debouncer *deb = &h->debouncer;

	if (old->mif_freq == 0 || old->mif_freq == new->mif_freq)
		__reset_debouncer(h);
	else if (old->mif_freq > new->mif_freq) {
		if (deb->freq == DEBOUNCER_MIN_FREQ || new->mif_freq < deb->freq) {
			deb->freq = new->mif_freq;
			deb->cnt = 0;
		}

		if (deb->cnt + 1 > h->debounce_frame) {
			new->mif_freq = deb->freq;
			__reset_debouncer(h);
		} else {
			deb->cnt++;
		}
	} else {
		__reset_debouncer(h);
	}
}

static int __parse_internal(struct device_node *np, struct workload *w, int i)
{
	u32 data;
	int ret;
	struct condition *c = &w->cond;
	struct performance *p = &w->required;

	w->id = i;

	strncpy(w->name, np->name, HINT_NAME_LEN - 1);

	w->load = false;

	c->en = true;

	ret = of_property_read_u32(np, "scen_idx", &data);
	c->scen_idx = (ret == -EINVAL) ? 0 : data;

	ret = of_property_read_u32(np, "width", &data);
	c->width = (ret == -EINVAL) ? 0 : data;

	ret = of_property_read_u32(np, "height", &data);
	c->height = (ret == -EINVAL) ? 0 : data;

	ret = of_property_read_u32(np, "fps", &data);
	c->fps = (ret == -EINVAL) ? 0 : data;

	ret = of_property_read_u32(np, "total_layer", &data);
	c->total_layer = (ret == -EINVAL) ? 0 : data;

	ret = of_property_read_u32(np, "pixels", &data);
	c->pixels = (ret == -EINVAL) ? 0 : data;

	c->yuv = of_property_read_bool(np, "yuv");

	c->hdr = of_property_read_bool(np, "hdr");

	c->hdr10 = of_property_read_bool(np, "hdr10");
	if (c->hdr10)
		c->hdr = c->hdr10;

	c->rot = of_property_read_bool(np, "rot");

	c->non_comp = of_property_read_bool(np, "non-comp");

	c->suspicious_layer = of_property_read_bool(np, "suspicious_layer");

	c->xbgr_video = of_property_read_bool(np, "xbgr_video");

	c->format_match_enough = of_property_read_bool(np, "format-match-enough");

	ret = of_property_read_u32(np, "ratio_h", &data);
	c->ratio_h = (ret == -EINVAL) ? 0 : data;

	ret = of_property_read_u32(np, "ratio_v", &data);
	c->ratio_v = (ret == -EINVAL) ? 0 : data;

	ret = of_property_read_u32(np, "mif_freq", &data);
	p->mif_freq = (ret == -EINVAL) ? 0 : data * 1000;

	ret = of_property_read_u32(np, "int_freq", &data);
	p->int_freq = (ret == -EINVAL) ? 0 : data * 1000;

	ret = of_property_read_u32(np, "disp_freq", &data);
	p->disp_freq = (ret == -EINVAL) ? 0 : data * 1000;

	return 0;
}

static bool __is_matched_resolution(struct condition *rule, struct condition *cur)
{
	if (rule->width != 0 && rule->width > cur->width) {
		DPU_DEBUG_BTS_HINT(0, "\tnot matched resolution: %u %u\n",
				rule->width, cur->width);
		return false;
	}

	if (rule->fps != 0 && rule->fps > cur->fps) {
		DPU_DEBUG_BTS_HINT(0, "\tnot matched fps: %u %u\n",
				rule->pixels, cur->pixels);
		return false;
	}

	if (rule->pixels != 0 && rule->pixels > cur->pixels) {
		DPU_DEBUG_BTS_HINT(0, "\tnot matched pixels: %u %u\n",
				rule->pixels, cur->pixels);
		return false;
	}

	if (rule->total_layer != 0 && rule->total_layer > cur->total_layer) {
		DPU_DEBUG_BTS_HINT(0, "\tnot matched layer: %u, %u\n",
				rule->total_layer, cur->total_layer);
		return false;
	}

	return true;
}

static bool
__is_matched_scenario(struct bts_hint *h, struct condition *rule, struct condition *cur)
{
	int i;

	if (rule->scen_idx == HINT_SCEN_ALL)
		return true;

	if (rule->scen_idx == HINT_SCEN_EXCLUDE) {
		for (i = 0; i < h->ex_scen_cnt; ++i) {
			if (cur->scen_idx == h->ex_scen[i])
				return false;
		}

		return true;
	}

	if (cur->scen_idx != 0 && rule->scen_idx != cur->scen_idx) {
		DPU_DEBUG_BTS_HINT(0, "\tnot matched scenario: %u, %u\n",
				rule->scen_idx, cur->scen_idx);
		return false;
	}

	return true;
}

static bool __is_matched_format(struct condition *rule, struct condition *cur)
{
	if (rule->format_match_enough) {
		if (rule->yuv && rule->yuv != cur->yuv)
			return false;
		if (rule->hdr && rule->hdr != cur->hdr)
			return false;
		if (rule->hdr10 && rule->hdr10 != cur->hdr10)
			return false;
		if (rule->rot && rule->rot != cur->rot)
			return false;
		if (rule->non_comp && rule->non_comp != cur->non_comp)
			return false;
	} else if (rule->yuv != cur->yuv ||
		rule->hdr != cur->hdr || rule->hdr10 != cur->hdr10 ||
		rule->rot != cur->rot || rule->non_comp != cur->non_comp) {
		DPU_DEBUG_BTS_HINT(0, "\tnot matched format: %u, %u, %u, %u, %u\n",
				cur->yuv, cur->hdr, cur->hdr10, cur->rot, cur->non_comp);
		return false;
	}

	return true;
}

static bool __is_matched_aspect_ratio(u32 w, u32 h, struct condition *c)
{
	u32 r1, r2, tol;

	if (c->ratio_h == 0 || c->ratio_v == 0)
		return false;

	r1 = w * c->ratio_h;
	r2 = h * c->ratio_v;
	tol = w << 1;

	if (WITHIN_TOLERANCE(r1, r2, tol))
		return true;

	DPU_DEBUG_BTS_HINT(0, "\tnot matched aspect ratio, (%u, %u)\n", r1, r2);
	return false;
}

static bool __is_matched_suspicious(u32 sw, u32 sh, u32 dw, u32 dh, struct condition *c)
{
	u32 r1, r2, tol;

	if (c->ratio_h == 0 || c->ratio_v == 0)
		return false;

	r1 = sw * c->ratio_h;
	r2 = sh * c->ratio_v;
	tol = sw << 1;

	if (!WITHIN_TOLERANCE(r1, r2, tol))
		return false;

	if (WITHIN_TOLERANCE(dw * c->ratio_v, dh * c->ratio_h, dw << 1))
		return true;
	else if (WITHIN_TOLERANCE(dw * 9, dh * 18, dw << 1))
		return true;
	else if (WITHIN_TOLERANCE(dw * 9, dh * 20, dw << 1))
		return true;

	return false;
}

static void __find_video_xbgr_layer(struct bts_hint *h,
				    struct dpu_bts_win_config *config,
				    const struct dpu_fmt *info)
{
	u32 sw, sh;
	struct workload *w;
	struct condition *c;
	int id;

	if (info->fmt != DRM_FORMAT_XBGR8888 && info->fmt != DRM_FORMAT_ABGR8888) {
		DPU_DEBUG_BTS_HINT(0, "\tnot matched, (%u)\n", info->fmt);
		return;
	}

	if (config->is_rot) {
		sw = config->src_h;
		sh = config->src_f_w;
	} else {
		sw = config->src_f_w;
		sh = config->src_h;
	}

	DPU_DEBUG_BTS_HINT(0, "%s, (%u) (%u, %u) (%u, %u) w_s=(%u, %u)\n", __func__,
			config->is_rot, sw, sh, config->dst_w, config->dst_h,
			config->src_w, config->src_f_w);

	for (id = 1; id <= h->reserved_id; ++id) {
		w = &h->workload[id];
		c = &w->cond;

		if (!c->verified || !c->xbgr_video)
			continue;

		w->load = false;
		if (__is_matched_aspect_ratio(sw, sh, c)) {
			w->load = true;
			__update_performance(h, &w->required);
			if (!h->apply_next_disp_level && config->is_rot && config->is_flip)
				h->apply_next_disp_level = true;
		}

		DPU_DEBUG_BTS_HINT(id, "\t:%s:%s:%s\n", __func__,
				w->name, w->load ? "ON" : "OFF");
	}
}

static void __check_suspicious_layer(struct bts_hint *h,
		struct condition *cond, struct dpu_bts_win_config *config)
{
	u32 y, src_w, src_h, dst_w, dst_h;
	int id;
	struct workload *w;
	struct condition *c;

	y = config->dst_y;

	if (cond->rot) {
		src_w = config->src_h;
		src_h = config->src_w;
	} else {
		src_w = config->src_w;
		src_h = config->src_h;
	}

	dst_w = config->dst_w;
	dst_h = config->dst_h;

	DPU_DEBUG_BTS_HINT(0, "%s, (%u) (%u, %u) (%u, %u)\n", __func__,
			config->is_rot, src_w, src_h, dst_w, dst_h);

	for (id = 1; id <= h->reserved_id; ++id) {
		w = &h->workload[id];
		c = &w->cond;

		if (!c->verified || !c->suspicious_layer)
			continue;

		w->load = false;
		if (__is_matched_suspicious(src_w, src_h, dst_w, dst_h, c)) {
			w->load = true;
			__update_performance(h, &w->required);
		}

		DPU_DEBUG_BTS_HINT(id, "\t:%s:%s:%s\n", __func__,
				w->name, w->load ? "ON" : "OFF");
	}
}

static void __check_pre_condition(struct bts_hint *h, struct condition *cur)
{
	struct workload *w;
	struct condition *c;
	int id;

	for (id = 1; id <= h->reserved_id; ++id) {
		w = &h->workload[id];
		c = &w->cond;

		c->verified = false;
		if (c->en && __is_matched_resolution(c, cur) &&
			__is_matched_scenario(h, c, cur) &&
			__is_matched_format(c, cur)) {
			c->verified = true;
		}

		if (c->verified && !c->xbgr_video && !c->suspicious_layer) {
			w->load = true;
			__update_performance(h, &w->required);

		DPU_DEBUG_BTS_HINT(id, "\t:%s:%s:%s\n", __func__,
				w->name, w->load ? "ON" : "OFF");
		}
	}
}

void dpu_bts_hint_update(struct decon_device *decon, bool shadow_updated)
{
	struct bts_hint *h = (struct bts_hint *)decon->bts.hint;
	struct performance *old, *new;
	u32 level;
	bool mif_changed = false, int_changed = false, disp_changed = false;

	if (!h)
		return;

	if (h->en_cnt == 0)
		return;

	old = &h->old;
	new = &h->new;

	if (shadow_updated) {
		if (old->mif_freq > new->mif_freq)
			mif_changed = true;
		if (old->int_freq > new->int_freq)
			int_changed = true;
		__notify_bts_hint(decon, mif_changed, int_changed, disp_changed);

		memcpy(old, new, sizeof(struct performance));
		memset(new, 0, sizeof(struct performance));
	} else {
		if (new->mif_freq && new->mif_freq > old->mif_freq)
			mif_changed = true;
		if (new->int_freq && new->int_freq > old->int_freq)
			int_changed = true;
		if (new->disp_freq > decon->bts.max_disp_freq) {
			disp_changed = true;
			level = __find_disp_level(decon, new->disp_freq);
			decon->bts.max_disp_freq = decon->bts.dfs_lv[level];
		} else if (h->apply_next_disp_level && decon->bts.max_disp_freq < 400000U) {
			level = __find_disp_level(decon, decon->bts.max_disp_freq);
			if (level > 0) {
				decon->bts.max_disp_freq = decon->bts.dfs_lv[level] + 1;
				DPU_DEBUG_BTS_HINT(decon->id, "%s: [DISP] %u\n", __func__,
						decon->bts.max_disp_freq);
			}
		}
		__notify_bts_hint(decon, mif_changed, int_changed, disp_changed);
	}
}

void dpu_bts_hint_release(struct decon_device *decon)
{
	struct bts_hint *h = (struct bts_hint *)decon->bts.hint;

	if (!h)
		return;

	memset(&h->old, 0, sizeof(struct performance));
	memset(&h->new, 0, sizeof(struct performance));
	__notify_bts_hint(decon, true, true, true);
}

static void __apply_freq_link(struct decon_device *decon, struct bts_hint *h)
{
	int i;
	struct freq_link *fl;
	struct performance *new = &h->new;

	for (i = 0; i < h->freq_link_count; ++i) {
		fl = h->freq_link + i;
		if (fl->scen_idx != bts_get_top_scen() && fl->scen_idx != 0xFF)
			continue;

		if (fl->disp_freq > decon->bts.max_disp_freq)
			continue;

		if (fl->target_dev == BOOST_DRV_TYPE_MIF &&
				fl->target_freq > new->mif_freq) {
			DPU_DEBUG_BTS_HINT(0, "scen_idx[%d], disp_freq(%d): mif_freq(%d) -> target_freq(%d)\n",
						fl->scen_idx, fl->disp_freq, new->mif_freq, fl->target_freq);
			new->mif_freq = fl->target_freq;
		} else if (fl->target_dev == BOOST_DRV_TYPE_INT &&
				fl->target_freq > new->int_freq) {
			DPU_DEBUG_BTS_HINT(0, "scen_idx[%d], disp_freq(%d): int_freq(%d) -> target_freq(%d)\n",
						fl->scen_idx, fl->disp_freq, new->int_freq, fl->target_freq);
			new->int_freq = fl->target_freq;
		}
	}

	for (i = 0; i < h->freq_link_count; ++i) {
		fl = h->freq_link + i;
		if (fl->scen_idx != bts_get_top_scen())
			continue;

		if (fl->target_dev != BOOST_DRV_TYPE_DISP)
			continue;

		if (fl->target_freq <= decon->bts.max_disp_freq)
			continue;

		if (fl->disp_freq > decon->bts.max_disp_freq)
			continue;

		new->disp_freq = fl->target_freq;
		DPU_DEBUG_BTS_HINT(0, "scen_idx[%d], disp_freq(%u)\n", fl->scen_idx, fl->target_freq);
	}
}

void dpu_bts_hint_calc(struct decon_device *decon)
{
	int i;
	struct dpu_bts_win_config *config = decon->bts.win_config;
	const struct dpu_fmt *fmt_info;
	struct bts_hint *h = (struct bts_hint *)decon->bts.hint;
	struct condition cond = {0, };
	bool is_weak;

	if (!h)
		return;

	if (h->en_cnt == 0)
		return;

	__reset_workload(h);

	cond.scen_idx = bts_get_top_scen();
	cond.width = decon->config.image_width;
	cond.height = decon->config.image_height;
	cond.fps = decon->config.fps;

	for (i = 0; i < decon->win_cnt; ++i) {
		if (config[i].state == DPU_WIN_STATE_DISABLED)
			continue;

		if (config[i].state != DPU_WIN_STATE_BUFFER)
			continue;

		++cond.total_layer;
	}

	for (i = 0; i < decon->win_cnt; ++i) {
		if (config[i].state == DPU_WIN_STATE_DISABLED)
			continue;

		if (config[i].state != DPU_WIN_STATE_BUFFER)
			continue;

		fmt_info = dpu_find_fmt_info(config[i].format);

		DPU_DEBUG_BTS_HINT(i, "HINT : ========== DPP(%d) \n", config[i].dpp_ch);
		cond.pixels = config[i].src_h * config[i].src_w;
		cond.yuv = IS_YUV(fmt_info);
		cond.hdr = config[i].is_hdr;
		cond.hdr10 = cond.hdr && IS_10BPC(fmt_info);
		cond.non_comp = !config[i].is_comp;
		cond.rot = config[i].is_rot;
		is_weak = cond.yuv && cond.hdr10 && cond.non_comp && cond.rot;

		__check_pre_condition(h, &cond);

		__check_suspicious_layer(h, &cond, &config[i]);

		__find_video_xbgr_layer(h, &config[i], fmt_info);
	}

	if (h->freq_link_count > 0)
		__apply_freq_link(decon, h);

	if (h->debounce_frame > 0)
		__apply_debounce_freq(h);
}

void dpu_bts_hint_write(struct decon_device *decon, u32 id, u32 param, u32 data)
{
	struct bts_hint *h = (struct bts_hint *)decon->bts.hint;
	struct workload *w;
	struct condition *c;
	struct performance *p;
	struct freq_link *fl;

	if (!h)
		return;

	if (id == 0 || id >= h->reserved_id)
		id = h->reserved_id;

	w = &h->workload[id];
	c = &w->cond;
	p = &w->required;
	if (param > BTS_HINT_MAX && param < BTS_FREQ_LINK_MAX)
		fl = h->freq_link + id - 1;

	switch (param) {
	case BTS_HINT_SCENE:
		c->scen_idx = data;
		break;
	case BTS_HINT_WIDTH:
		c->width = data;
		break;
	case BTS_HINT_HEIGHT:
		c->height = data;
		break;
	case BTS_HINT_TOTAL_LAYER:
		c->total_layer = data;
		break;
	case BTS_HINT_PIXELS:
		c->pixels = data;
		break;
	case BTS_HINT_ENABLE:
		c->en = !!data;
		break;
	case BTS_HINT_YUV:
		c->yuv = !!data;
		break;
	case BTS_HINT_HDR:
		c->hdr = !!data;
		break;
	case BTS_HINT_HDR10:
		c->hdr10 = !!data;
		if (c->hdr10)
			c->hdr = !!data;
		break;
	case BTS_HINT_ROT:
		c->rot = !!data;
		break;
	case BTS_HINT_NON_COMP:
		c->non_comp = !!data;
		break;
	case BTS_HINT_SUSPICIOUS:
		c->suspicious_layer = !!data;
		break;
	case BTS_HINT_XBGR_VIDEO:
		c->xbgr_video = !!data;
		break;
	case BTS_HINT_RATIO_H:
		c->ratio_h = data;
		break;
	case BTS_HINT_RATIO_V:
		c->ratio_v = data;
		break;
	case BTS_HINT_MIF:
		p->mif_freq = data;
		break;
	case BTS_HINT_INT:
		p->int_freq = data;
		break;
	case BTS_HINT_DISP:
		p->disp_freq = data;
		break;
	case BTS_FREQ_LINK_SCEN:
		fl->scen_idx = data;
		break;
	case BTS_FREQ_LINK_DISP_FREQ:
		fl->disp_freq = data;
		break;
	case BTS_FREQ_LINK_TARGET_DEV:
		fl->target_dev = data;
		break;
	case BTS_FREQ_LINK_TARGET_FREQ:
		fl->target_freq = data;
		break;
	case BTS_HINT_DEBOUNCE_FRAME:
		h->debounce_frame = data;
		break;
	default:
		break;
	}

	__update_enable_count(h);
}

void dpu_bts_hint_read(struct decon_device *decon, char *buf, int size)
{
	struct bts_hint *h = (struct bts_hint *)decon->bts.hint;
	struct workload *w;
	struct condition *c;
	struct performance *p;
	int i, len = 0;
	struct freq_link *fl;
	static const char *target_dev_str[] = { "INT", "MIF", "DISP" };

	if (!h) {
		snprintf(buf, size, "unsupported");
		return;
	}

	for (i = 1; i <= h->reserved_id; ++i) {
		w = &h->workload[i];
		c = &w->cond;
		p = &w->required;

		len += snprintf(buf + len, size - len, HINT_PRINT_FORMAT,
			w->id, w->name, c->scen_idx, c->en ? "enable" : "disable",
			c->width, c->height, c->fps, c->total_layer, c->pixels,
			c->yuv, c->hdr, c->hdr10, c->rot, c->non_comp,
			c->suspicious_layer, c->xbgr_video, c->ratio_h, c->ratio_v,
			p->mif_freq, p->int_freq, p->disp_freq);
	}

	for (i = 0; i < h->freq_link_count; ++i) {
		const char *dev_str = "UNKNOWN";

		fl = h->freq_link + i;
		if (fl->target_dev < sizeof(target_dev_str)/sizeof(target_dev_str[0]))
			dev_str = target_dev_str[fl->target_dev];

		len += snprintf(buf + len, size - len, "link[%d] [%d]%u %u %s:%u\n",
			i + 1, BTS_FREQ_LINK_SCEN, fl->scen_idx, fl->disp_freq,
			dev_str, fl->target_freq);
	}

	len += snprintf(buf + len, size-len, "debounce frame[%d] %d\n",
			BTS_HINT_DEBOUNCE_FRAME, h->debounce_frame);
}

static void __parse_freq_link_config(struct bts_hint *h, struct device_node *np)
{
	int count, size, ret;
	u32 *vals;

	size = sizeof(struct freq_link) / sizeof(u32);
	count = of_property_count_u32_elems(np, "bts-boost-hint-link");

	if (count < 0 || count % size)
		goto err;

	h->freq_link_count = count / size;

	if (h->freq_link_count == 0)
		goto err;

	h->freq_link = kzalloc(sizeof(struct freq_link) * h->freq_link_count, GFP_KERNEL);
	if (!h->freq_link)
		goto err;

	vals = (u32 *)h->freq_link;
	ret = of_property_read_u32_array(np, "bts-boost-hint-link", vals, count);
	if (ret)
		goto kfree_err;

	return;
kfree_err:
	kfree(h->freq_link);
err:
	h->freq_link_count = 0;
	return;

}

void dpu_bts_hint_init(struct decon_device *decon)
{
	struct device *dev = decon->dev;
	struct device_node *np = dev->of_node;
	struct device_node *cnp, *ccnp, *prev = NULL;
	struct bts_hint *h = (struct bts_hint *)decon->bts.hint;
	int total, i, num = 0, size, ret;
	const char *name;

	cnp = of_get_child_by_name(np, "bts-boost-hint");
	if (!cnp || h)
		goto exit;

	total = of_get_child_count(cnp);
	size = total + HINT_SPARE;

	h = kzalloc(sizeof(struct bts_hint), GFP_KERNEL);
	if (!h)
		goto exit;

	h->workload = kzalloc(sizeof(struct workload) * size, GFP_KERNEL);
	if (!h->workload) {
		kfree(h);
		h = NULL;

		goto exit;
	};

	if (of_property_read_u32(np, "bts-boost-hint-debounce-frame", &h->debounce_frame))
		h->debounce_frame = 0;

	h->ex_scen_cnt = of_property_count_strings(np, "bts-exclude-scen-names");
	if (h->ex_scen_cnt > 0) {
		h->ex_scen = devm_kzalloc(decon->dev,
				h->ex_scen_cnt * sizeof(u32), GFP_KERNEL);
		for (i = 0; i < h->ex_scen_cnt; ++i) {
			ret = of_property_read_string_index(np,
					"bts-exclude-scen-names", i, &name);

			if (ret) {
				DPU_INFO_BTS_HINT(0, "failed to read scen-names\n");
				h->ex_scen_cnt = 0;
				break;
			}

			ret = bts_get_scenindex(name);
			if (ret < 0) {
				DPU_INFO_BTS_HINT(0, "unknown (%s) scen-index\n", name);
				h->ex_scen_cnt = 0;
				break;
			}

			h->ex_scen[i] = (u32)ret;
		}
	} else {
		h->ex_scen_cnt = 0;
	}

	memset(&h->old, 0, sizeof(struct performance));
	memset(&h->new, 0, sizeof(struct performance));
	h->reserved_id = size - 1;
	h->workload[h->reserved_id].id = h->reserved_id;
	__parse_freq_link_config(h, np);
	__reset_debouncer(h);
	strncpy(h->workload[h->reserved_id].name, "Reserved", HINT_NAME_LEN);

	i = 0;
	do {
		ccnp = of_get_next_available_child(cnp, prev);
		if (ccnp) {
			i = ++num;
			if (__parse_internal(ccnp, &h->workload[i], i) < 0)
				--num;
			prev = ccnp;
			of_node_put(ccnp);
		}
	} while (ccnp != NULL && num < total);

	of_node_put(cnp);
	__update_enable_count(h);

exit:
	decon->bts.hint = (void *)h;
	return;
}

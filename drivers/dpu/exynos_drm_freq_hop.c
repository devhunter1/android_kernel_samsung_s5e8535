// SPDX-License-Identifier: GPL-2.0-only
/* exynos_drm_freq_hop.c
 *
 * Copyright (C) 2021 Samsung Electronics Co.Ltd
 * Authors:
 *	Hwangjae Lee <hj-yo.lee@samsung.com>
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 *
 */

#include <linux/device.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/mutex.h>
#include <linux/pm_runtime.h>
#include <linux/sched.h>
#include <linux/err.h>
#include <linux/atomic.h>
#include <linux/debugfs.h>
#include <uapi/linux/sched/types.h>
#include <drm/drm_vblank.h>

#include <dpu_trace.h>

#include <exynos_drm_crtc.h>
#include <exynos_drm_decon.h>
#include <exynos_drm_freq_hop.h>
#include <exynos_drm_dsim.h>

static int dpu_fh_log_level = 6;
module_param(dpu_fh_log_level, int, 0600);
MODULE_PARM_DESC(dpu_fh_log_level, "log level for frequency hopping [default : 6]");

#define FH_NAME "exynos-fh"
#define fh_info(freq_hop, fmt, ...)	\
dpu_pr_info(FH_NAME, (freq_hop)->id, dpu_fh_log_level, fmt, ##__VA_ARGS__)

#define fh_warn(freq_hop, fmt, ...)	\
dpu_pr_warn(FH_NAME, (freq_hop)->id, dpu_fh_log_level, fmt, ##__VA_ARGS__)

#define fh_err(freq_hop, fmt, ...)	\
dpu_pr_err(FH_NAME, (freq_hop)->id, dpu_fh_log_level, fmt, ##__VA_ARGS__)

#define fh_debug(freq_hop, fmt, ...)	\
dpu_pr_debug(FH_NAME, (freq_hop)->id, dpu_fh_log_level, fmt, ##__VA_ARGS__)

static inline bool is_freq_hop_enabled(const struct dsim_device *dsim)
{
	if (!dsim)
		return false;

	if (!dsim->freq_hop || !dsim->freq_hop->enabled)
		return false;

	return true;
}

static int dsim_set_freq_hop(struct dsim_device *dsim,
		const struct dsim_freq_hop *freq, bool en)
{
	struct stdphy_pms *pms;
	const struct decon_device *decon = dsim_get_decon(dsim);

	if (dsim->state != DSIM_STATE_HSCLKEN) {
		fh_info(freq, "dsim power is off state(0x%x)\n", dsim->state);
		return -EINVAL;
	}

	if (dsim->config.mode == DSIM_VIDEO_HYBRID_MODE) {
		if (decon && !decon_reg_get_run_status(decon->id))
			fh_debug(freq, "decon%d is not in run-status\n", decon->id);
		if (decon && !decon_reg_get_frame_cnt(decon->id))
			fh_debug(freq, "decon%d: first frame\n", decon->id);
	}

	pms = &dsim->config.dphy_pms;
	dsim_reg_set_dphy_freq_hopping(dsim->id, pms->p, freq->target_m,
			freq->target_k,	en);

	return 0;
}

void dpu_update_freq_hop(struct exynos_drm_crtc *exynos_crtc)
{
	struct decon_device *decon = exynos_crtc->ctx;
	struct dsim_device *dsim = decon_get_dsim(decon);
	struct dsim_freq_hop *freq_hop;

	if (!is_freq_hop_enabled(dsim))
		return;

	freq_hop = dsim->freq_hop;
	mutex_lock(&freq_hop->lock);
	freq_hop->target_m = freq_hop->request_m;
	freq_hop->target_k = freq_hop->request_k;
	mutex_unlock(&freq_hop->lock);
}

void dpu_set_freq_hop(struct exynos_drm_crtc *exynos_crtc, bool en)
{
	struct stdphy_pms *pms;
	struct decon_device *decon = exynos_crtc->ctx;
	struct dsim_device *dsim = decon_get_dsim(decon);
	struct dsim_freq_hop *freq_hop;
	u32 target_m, target_k;

	if (!is_freq_hop_enabled(dsim))
		return;

	if (dsim->config.fh_exit_hiber)
		return;

	freq_hop = dsim->freq_hop;
	target_m = freq_hop->target_m;
	target_k = freq_hop->target_k;

	pms = &dsim->config.dphy_pms;
	if ((pms->m != target_m) || (pms->k != target_k) || freq_hop->hopping) {
		if (dsim->config.ulps_fh_skip)
			fh_info(freq_hop, "en(%d)\n", en);
		else
			fh_debug(freq_hop, "en(%d)\n", en);

		if ((pms->m == target_m) && (pms->k == target_k) && freq_hop->hopping)
			fh_info(freq_hop, "modeset during hopping\n");

		if (en) {
#if defined(CONFIG_EXYNOS_PLL_SLEEP)
			/* wakeup PLL if sleeping... */
			decon_reg_set_pll_wakeup(decon->id, true);
			decon_reg_set_pll_sleep(decon->id, false);
#endif
			if (!dsim_set_freq_hop(dsim, freq_hop, true)) {
				if (dsim->config.mode == DSIM_VIDEO_HYBRID_MODE)
					freq_hop->vhm_hopping = true;
				DPU_EVENT_LOG("DPU FREQ HOP", exynos_crtc, 0,
					"org_m[%u] org_k[%u] target_m[%u] target_k[%u]",
					pms->m, pms->k, target_m, target_k);
				fh_debug(freq_hop, "org_m[%u] org_k[%u] target_m[%u] target_k[%u]",
					pms->m, pms->k, target_m, target_k);
			}
			freq_hop->hopping = true;
		} else {
			if (dsim->config.mode != DSIM_VIDEO_HYBRID_MODE|| freq_hop->vhm_hopping) {
				pms->m = freq_hop->target_m;
				pms->k = freq_hop->target_k;
			} else { /* vhm freq-hop was not completed for some reason */
				freq_hop->target_m = pms->m;
				freq_hop->target_k = pms->k;
				fh_debug(freq_hop, "vhm_hopping was not completed...\n");
			}
			fh_debug(freq_hop, "en(%d), pmsk[%u %u %u %u]\n",
					en, pms->p, pms->m, pms->s, pms->k);
			dsim_set_freq_hop(dsim, freq_hop, false);
#if defined(CONFIG_EXYNOS_PLL_SLEEP)
			decon_reg_set_pll_sleep(decon->id, true);
#endif
			freq_hop->hopping = false;
		}
		if (dsim->config.mode == DSIM_VIDEO_HYBRID_MODE)
			fh_debug(freq_hop, "en(%d) freq_hop->vhm_hopping(%d)\n",
					en, freq_hop->vhm_hopping);
	}

	if (!en && dsim->config.mode == DSIM_VIDEO_HYBRID_MODE) {
		freq_hop->vhm_hopping = false;
		freq_hop->vhm_idle = false;
	}
}

struct dpu_freq_hop_ops dpu_freq_hop_control = {
	.set_freq_hop	 = dpu_set_freq_hop,
	.update_freq_hop = dpu_update_freq_hop,
};

static int dpu_debug_freq_hop_show(struct seq_file *s, void *unused)
{
	struct decon_device *decon = s->private;
	struct dsim_device *dsim = decon_get_dsim(decon);
	struct dsim_freq_hop *freq_hop;

	if (!is_freq_hop_enabled(dsim))
		return 0;

	freq_hop = dsim->freq_hop;
	mutex_lock(&freq_hop->lock);
	seq_printf(s, "m(%u) k(%u)\n", freq_hop->request_m, freq_hop->request_k);
	mutex_unlock(&freq_hop->lock);

	return 0;
}

static int dpu_debug_freq_hop_open(struct inode *inode, struct file *file)
{
	return single_open(file, dpu_debug_freq_hop_show, inode->i_private);
}

static ssize_t dpu_debug_freq_hop_write(struct file *file,
		const char __user *buf, size_t count, loff_t *f_ops)
{
	struct seq_file *s = file->private_data;
	struct decon_device *decon = s->private;
	struct dsim_device *dsim = decon_get_dsim(decon);
	struct dsim_freq_hop *freq_hop;
	char *buf_data;
	int ret;

	if (!is_freq_hop_enabled(dsim))
		return count;

	if (!count)
		return count;

	buf_data = kmalloc(count, GFP_KERNEL);
	if (buf_data == NULL)
		return count;

	memset(buf_data, 0, count);

	ret = copy_from_user(buf_data, buf, count);
	if (ret < 0)
		goto out;

	freq_hop = dsim->freq_hop;
	mutex_lock(&freq_hop->lock);
	ret = sscanf(buf_data, "%u %u", &freq_hop->request_m, &freq_hop->request_k);
	fh_debug(freq_hop, "request_m[%u] request_k[%u]\n", freq_hop->request_m, freq_hop->request_k);
	mutex_unlock(&freq_hop->lock);
	if (ret < 0)
		goto out;

out:
	kfree(buf_data);
	return count;
}

static const struct file_operations dpu_freq_hop_fops = {
	.open = dpu_debug_freq_hop_open,
	.write = dpu_debug_freq_hop_write,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = seq_release,
};

void dpu_freq_hop_debugfs(struct exynos_drm_crtc *exynos_crtc)
{
#if defined(CONFIG_DEBUG_FS)
	struct dentry *debug_request_mk;
	struct decon_device *decon = exynos_crtc->ctx;
	struct drm_crtc *crtc = &exynos_crtc->base;

	decon->crtc->freq_hop = &dpu_freq_hop_control;
	debug_request_mk = debugfs_create_file("request_mk", 0444,
			crtc->debugfs_entry, decon, &dpu_freq_hop_fops);

	if (!debug_request_mk) {
		pr_err("failed to create debugfs debugfs request_mk directory\n");
	}
#endif
}

#define DFT_ESYNC_HZ		240
#define DFT_FPS			(60)	/* default fps */
bool dpu_allow_freq_hop(struct exynos_drm_crtc *exynos_crtc)
{
	struct decon_device *decon = exynos_crtc->ctx;
	struct dsim_device *dsim = decon_get_dsim(decon);

#if defined(CONFIG_EXYNOS_DSIM_SYNC_CMD)
	if (!dsim_reg_is_fifo_empty(dsim->id,
				(CMD_FIFO_PH | CMD_FIFO_SYNC_PL | CMD_FIFO_SYNC_PH))) {
		fh_info(dsim->freq_hop, "dsim%d command ph is not emptyi\n", dsim->id);
		dsim->freq_hop->vhm_hopping = false; /* postpone to next frame */
		return false;
	}
#endif
	if (decon->trig_mask) {
		fh_info(dsim->freq_hop, "decon%d trigger unmask!\n", dsim->id);
		dsim->freq_hop->vhm_hopping = false; /* postpone to next frame */
		return false;
	}
	return true;
}

void dpu_wait_freq_hop_period(struct exynos_drm_crtc *exynos_crtc)
{
	struct exynos_drm_crtc_state *exynos_crtc_state;
	const struct exynos_display_mode *exynos_mode;
	struct decon_device *decon = exynos_crtc->ctx;
	struct dsim_device *dsim = decon_get_dsim(decon);
	ktime_t prev_vblank_time, next_vblank_time, remain_nsec;
	u64 vblank_count;
	int fh_margin;

	fh_debug(dsim->freq_hop, "+\n");

	exynos_crtc_state = to_exynos_crtc_state(exynos_crtc->base.state);
	exynos_mode = &exynos_crtc_state->exynos_mode;
	if (is_exynos_mode(exynos_mode, EXYNOS_MODE_ARR))
		goto wait_vblank;

	vblank_count = drm_crtc_vblank_count_and_time(&exynos_crtc->base, &prev_vblank_time);
	next_vblank_time = prev_vblank_time +
		NSEC_PER_SEC / (dsim->config.p_timing.vrefresh ?: DFT_FPS);
	remain_nsec = ktime_sub(next_vblank_time, ktime_get());

	if (remain_nsec >= 1000)
		fh_debug(dsim->freq_hop, "remain_time: %lld usec\n", remain_nsec / 1000);
	else
		fh_debug(dsim->freq_hop, "remain_time: %lld nsec\n", remain_nsec);

	fh_margin = NSEC_PER_SEC / exynos_mode->esync_hz;

	if (remain_nsec < fh_margin)
		goto wait_vblank;
	else
		goto exit;
wait_vblank:
	fh_debug(dsim->freq_hop, "waiting one vblank\n");
	drm_crtc_wait_one_vblank(&exynos_crtc->base);
exit:
	fh_debug(dsim->freq_hop, "-\n");
}

bool dpu_need_vhm_hopping(struct exynos_drm_crtc *exynos_crtc, bool skip_frameupdate)
{
	struct decon_device *decon = exynos_crtc->ctx;
	struct dsim_device *dsim = decon_get_dsim(decon);
	struct dsim_freq_hop *freq_hop;

	if (skip_frameupdate)
		return false;

	if (!is_freq_hop_enabled(dsim))
		return false;

	if (dsim->config.mode != DSIM_VIDEO_HYBRID_MODE)
		return false;

	freq_hop = dsim->freq_hop;
	freq_hop->timedout = false;

	return freq_hop->vhm_hopping;
}

unsigned long dpu_vhm_hopping_spin_lock(struct exynos_drm_crtc *exynos_crtc)
{
	struct decon_device *decon = exynos_crtc->ctx;
	struct dsim_device *dsim = decon_get_dsim(decon);
	struct dsim_freq_hop *freq_hop = dsim->freq_hop;
	unsigned long flags;

	if (freq_hop->vhm_hopping)
		DPU_EVENT_LOG("VHM_FH_START", exynos_crtc, 0, NULL);

	spin_lock_irqsave(&freq_hop->slock, flags);

	return flags;
}

void dpu_vhm_hopping_spin_unlock(struct exynos_drm_crtc *exynos_crtc, unsigned long flags)
{
	struct decon_device *decon = exynos_crtc->ctx;
	struct dsim_device *dsim = decon_get_dsim(decon);
	struct dsim_freq_hop *freq_hop = dsim->freq_hop;

	spin_unlock_irqrestore(&freq_hop->slock, flags);
}

__weak int dsim_reg_vhm_hopping_pre_process(u32 id) { return 0; }
__weak int dsim_reg_vhm_hopping_post_process(u32 id) { return 0; }

void dpu_hopping_pre_process(struct exynos_drm_crtc *exynos_crtc)
{
	struct decon_device *decon = exynos_crtc->ctx;
	struct dsim_device *dsim = decon_get_dsim(decon);
	struct dsim_freq_hop *freq_hop = dsim->freq_hop;

	DPU_EVENT_LOG("VHM_FH_READY", exynos_crtc, 0, NULL);
	if (dsim_reg_vhm_hopping_pre_process(dsim->id))
		freq_hop->vhm_hopping = false;
}

void dpu_hopping_post_process(struct exynos_drm_crtc *exynos_crtc)
{
	struct decon_device *decon = exynos_crtc->ctx;
	struct dsim_device *dsim = decon_get_dsim(decon);
	struct dsim_freq_hop *freq_hop = dsim->freq_hop;
	int ret;

	if (!freq_hop->vhm_hopping)
		return;

	ret = dsim_reg_vhm_hopping_post_process(dsim->id);

	if (freq_hop->timedout) {
		ret = exynos_crtc->ops->recovery(exynos_crtc, "freq_hop");
		if (ret) {
			fh_info(freq_hop, "timed-out, but recovery not enabled\n");
			freq_hop->timedout = false;
		}
	}

	DPU_EVENT_LOG("VHM_FH_END", exynos_crtc, 0, ret ? "fail" : "ok");
}

void dpu_init_freq_hop(struct dsim_device *dsim, bool ulps)
{
	struct stdphy_pms *pms;
	struct dsim_freq_hop *freq_hop = dsim->freq_hop;
	const struct dsim_pll_params *pll_params = dsim->pll_params;
	const struct dsim_pll_param *p;
	struct exynos_drm_crtc *exynos_crtc = dsim_get_exynos_crtc(dsim);

	if (!freq_hop)
		return;

	if (dsim->config.mode == DSIM_VIDEO_MODE) {
		freq_hop->enabled = false;
		return;
	}

	if (pll_params->curr_idx < 0)
		return;

	p = &pll_params->params[pll_params->curr_idx];
	if (!ulps || !dsim->config.ulps_fh_skip) {
		freq_hop->target_m = p->m;
		freq_hop->target_k = p->k;
	}

	pms = &dsim->config.dphy_pms;
	if ((pms->m != freq_hop->target_m) || (pms->k != freq_hop->target_k)) {
		pms->m = freq_hop->target_m;
		pms->k = freq_hop->target_k;
		if (dsim->config.fh_exit_hiber)
			freq_hop->send_command = true;
		DPU_EVENT_LOG("DPU FREQ HOP", exynos_crtc, 0,
			"target_m[%u] target_k[%u]", freq_hop->target_m, freq_hop->target_k);
	}

	if (freq_hop->enabled == false) {
		mutex_lock(&freq_hop->lock);
		freq_hop->request_m = p->m;
		freq_hop->request_k = p->k;
		mutex_unlock(&freq_hop->lock);
		freq_hop->enabled = true;
	}

	freq_hop->timedout = false;
}

struct dsim_freq_hop *dpu_register_freq_hop(struct dsim_device *dsim)
{
	struct dsim_freq_hop *freq_hop;
	const struct device_node *np = dsim->dev->of_node;
	int ret;
	u32 val = 1;

	ret = of_property_read_u32(np, "frequency-hopping", &val);
	if (ret == -EINVAL || (ret == 0 && val == 0)) {
		pr_info("freq-hop feature is not supported\n");
		return NULL;
	}

	freq_hop = devm_kzalloc(dsim->dev, sizeof(struct dsim_freq_hop), GFP_KERNEL);
	if (!freq_hop) {
		pr_err("failed to alloc freq_hop");
		return NULL;
	}

	freq_hop->id = dsim->id;

	ret = of_property_read_u32(np, "wide-frequency-hopping", &val);
	if (ret == -EINVAL || (ret == 0 && val == 0))
		fh_info(freq_hop, "wide-freq-hop feature is not supported\n");
	else {
		fh_info(freq_hop, "wide-freq-hop feature is supported\n");
		freq_hop->wide_enabled = true;
	}

	mutex_init(&freq_hop->lock);
	spin_lock_init(&freq_hop->slock);

	return freq_hop;
}

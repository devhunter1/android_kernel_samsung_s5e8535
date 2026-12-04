// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2019 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * DPU Event log file for Samsung EXYNOS DPU driver
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <dpu_trace.h>
#include <linux/ktime.h>
#include <linux/debugfs.h>
#include <linux/pm_runtime.h>
#include <linux/moduleparam.h>
#include <linux/iommu.h>
#include <video/mipi_display.h>
#include <drm/drm_print.h>
#include <drm/drm_atomic.h>
#include <drm/drm_managed.h>
#include <drm/drm_blend.h>
#include <linux/samsung/samsung-iommu.h>

#include <exynos_drm_debug.h>
#include <exynos_drm_crtc.h>
#include <exynos_drm_plane.h>
#include <exynos_drm_format.h>
#include <exynos_drm_gem.h>
#include <exynos_drm_decon.h>
#include <exynos_drm_dpuf.h>
#include <exynos_drm_recovery.h>
#include <exynos_drm_sfr_dma.h>
#include <exynos_drm_tui.h>
#include <exynos_drm_bts.h>
#include <exynos_drm_dsim.h>
#include <exynos_drm_freq_hop.h>
#include <decon_cal.h>
#include <soc/samsung/exynos/memlogger.h>
#if IS_ENABLED(CONFIG_EXYNOS_ITMON) || IS_ENABLED(CONFIG_EXYNOS_ITMON_V2)
#include <soc/samsung/exynos/exynos-itmon.h>
#endif
#if IS_ENABLED(CONFIG_EXYNOS_DRM_BUFFER_SANITY_CHECK)
#include <exynos_drm_drv.h>
#endif

/* TODO: erase global variable */
struct memlog_obj *g_log_obj;
EXPORT_SYMBOL(g_log_obj);

struct memlog_obj *g_errlog_obj;
EXPORT_SYMBOL(g_errlog_obj);

#define LOG_BUF_SIZE	256

#define RSC_STATUS_IDLE	7
static size_t __dpu_rsc_to_string(struct exynos_drm_crtc *exynos_crtc,
		void *buf, size_t remained, u64 rsc)
{
	const struct drm_device *drm_dev = exynos_crtc->base.dev;
	int i, n = 0;
	int win_cnt = get_plane_num(drm_dev);
	unsigned int decon_id;

	for (i = 0; i < win_cnt; ++i) {
		decon_id = is_decon_using_ch(rsc, i);
		n += scnprintf(buf + n, remained - n, "%d[%c] ", i,
			decon_id < RSC_STATUS_IDLE ? '0' + decon_id : 'X');
	}

	return n;
}

size_t dpu_rsc_ch_to_string(void *src, void *buf, size_t remained)
{
	struct exynos_drm_crtc *exynos_crtc = src;
	u64 rsc_ch = decon_reg_get_rsc_ch(exynos_crtc->base.index);

	return __dpu_rsc_to_string(exynos_crtc, buf, remained, rsc_ch);
}

size_t dpu_rsc_win_to_string(void *src, void *buf, size_t remained)
{
	struct exynos_drm_crtc *exynos_crtc = src;
	u64 rsc_win = decon_reg_get_rsc_win(exynos_crtc->base.index);

	return __dpu_rsc_to_string(exynos_crtc, buf, remained, rsc_win);
}

size_t dpu_crtc_state_to_string(void *src, void *buf, size_t remained)
{
	const struct drm_crtc_state *crtc_state = src;
	const struct exynos_drm_crtc_state *exynos_crtc_state =
		to_exynos_crtc_state(crtc_state);
	int n = 0;

	n += scnprintf(buf + n, remained - n, "EN[%d] ACT[%d] SR_ACT[%d]",
			crtc_state->enable, crtc_state->active, crtc_state->self_refresh_active);
	n += scnprintf(buf + n, remained - n, " CHANGED[");
	if (crtc_state->planes_changed)
		n += scnprintf(buf + n, remained - n, " PLANE");
	if (crtc_state->mode_changed)
		n += scnprintf(buf + n, remained - n, " MODE");
	if (exynos_crtc_state->config_changed)
		n += scnprintf(buf + n, remained - n, " CONFIG");
	if (exynos_crtc_state->seamless_modeset)
		n += scnprintf(buf + n, remained - n, " S_MODE[%#x]",
				exynos_crtc_state->seamless_modeset);
	if (crtc_state->active_changed)
		n += scnprintf(buf + n, remained - n, " ACT");
	if (crtc_state->connectors_changed)
		n += scnprintf(buf + n, remained - n, " CONN");
	if (crtc_state->color_mgmt_changed)
		n += scnprintf(buf + n, remained - n, " COLOR");
	n += scnprintf(buf + n, remained - n, "]");

	if (exynos_crtc_state->skip_frameupdate)
		n += scnprintf(buf + n, remained - n, " SKIP_FRAME");
	if (exynos_crtc_state->skip_hw_update)
		n += scnprintf(buf + n, remained - n, " SKIP_HW");

	return n;
}

size_t dpu_plane_state_to_string(void *src, void *buf, size_t remained)
{
	const struct drm_plane_state *plane_state = src;
	const struct exynos_drm_plane_state *exynos_plane_state =
		to_exynos_plane_state(plane_state);
	const struct drm_framebuffer *fb = plane_state->fb;
	const struct dpu_fmt *fmt;
	unsigned int simplified_rot;
	int n = 0;

	n += scnprintf(buf + n, remained - n, "CH%2d ",
			drm_plane_index(plane_state->plane));
	if (exynos_drm_fb_is_colormap(fb))
		n += scnprintf(buf + n, remained - n, "COL[%#x]",
				exynos_plane_state->colormap);
	else
		n += scnprintf(buf + n, remained - n, "DVA[0x%llx]",
				exynos_drm_fb_dma_addr(fb, 0));

	fmt = dpu_find_fmt_info(fb->format->format);
	n += scnprintf(buf + n, remained - n, " %12s", fmt->name);
	n += scnprintf(buf + n, remained - n, " SRC[%4d %4d %4d %4d]",
			plane_state->src.x1 >> 16,
			plane_state->src.y1 >> 16,
			drm_rect_width(&plane_state->src) >> 16,
			drm_rect_height(&plane_state->src) >> 16);
	n += scnprintf(buf + n, remained - n, " DST[%4d %4d %4d %4d]",
			plane_state->dst.x1,
			plane_state->dst.y1,
			drm_rect_width(&plane_state->dst),
			drm_rect_height(&plane_state->dst));

	if (has_all_bits(DRM_FORMAT_MOD_SAMSUNG_SAJC(0, 0, 0), fb->modifier))
		n += scnprintf(buf + n, remained - n, " SAJC");
	else if (has_all_bits(DRM_FORMAT_MOD_SAMSUNG_SBWC(SBWC_MOD_LOSSLESS, 0, 0),
				fb->modifier) ||
		has_all_bits(DRM_FORMAT_MOD_SAMSUNG_SBWC(SBWC_MOD_LOSSY, 0, 0),
				fb->modifier))
		n += scnprintf(buf + n, remained - n, " SBWC");

	simplified_rot = drm_rotation_simplify(plane_state->rotation,
			DRM_MODE_ROTATE_0 | DRM_MODE_ROTATE_90 |
			DRM_MODE_REFLECT_X | DRM_MODE_REFLECT_Y);
	if (simplified_rot & DRM_MODE_ROTATE_90)
		n += scnprintf(buf + n, remained - n, " ROT");
	if (exynos_plane_state->hdr_en)
		n += scnprintf(buf + n, remained - n, " HDR");
	if (fb->modifier)
		n += scnprintf(buf + n, remained - n, " MOD[%#llx]", fb->modifier);

	return n;
}

size_t dpu_conn_state_to_string(void *src, void *buf, size_t remained)
{
	const struct drm_connector_state *conn_state = src;
	const struct writeback_device *wb = conn_to_wb_dev(conn_state->connector);
	const struct drm_framebuffer *fb = conn_state->writeback_job->fb;
	const struct dpu_fmt *fmt;
	int n = 0;

	n += scnprintf(buf + n, remained - n, "WB%2d DVA[0x%llx]",
			wb->id,	exynos_drm_fb_dma_addr(fb, 0));

	fmt = dpu_find_fmt_info(fb->format->format);
	n += scnprintf(buf + n, remained - n, " %12s", fmt->name);
	n += scnprintf(buf + n, remained - n, " SRC[%4d %4d %4d %4d]",
			0, 0, fb->width, fb->height);
	n += scnprintf(buf + n, remained - n, " DST[%4d %4d %4d %4d]",
			0, 0, fb->width, fb->height);

	if (fb->modifier)
		n += scnprintf(buf + n, remained - n, " MOD[%#llx]", fb->modifier);

	return n;
}

#define PACKET_TYPE(p) ((p)->header[0] & 0x3f)
size_t dpu_dsi_packet_to_string(void *src, void *buf, size_t remained)
{
	struct mipi_dsi_packet *packet = src;
	int n = 0;
	u8 type = PACKET_TYPE(packet);

	n += scnprintf(buf + n, remained - n, "CMD_ID(%#x) ", type);
	if (mipi_dsi_packet_format_is_long(type)) {
		n += scnprintf(buf + n, remained - n, "LEN(%zu) PL[0](%#x)",
				packet->payload_length, packet->payload[0]);
	} else {
		n += scnprintf(buf + n, remained - n, "HD[1](%#x) HD[2](%#x)",
				packet->header[1], packet->header[2]);
	}

	return n;
}

static bool
is_event_repeated(const char *name, struct dpu_memlog_event *event, u32 flag)
{
	unsigned long flags;
	bool ret = false;

	spin_lock_irqsave(&event->slock, flags);
	if (!(flag & EVENT_FLAG_REPEAT)) {
		event->repeat_cnt = 0;
		goto out;
	}

	if (event->repeat_cnt == 0) {
		event->last_event_len = strlen(name);
		strscpy(event->last_event, name, event->last_event_len + 1);
	} else if (strncmp(event->last_event, name, event->last_event_len)) {
		event->repeat_cnt = 1;
		event->last_event_len = strlen(name);
		strscpy(event->last_event, name, event->last_event_len + 1);
		goto out;
	}

	/*
	 * If the same event occurs DPU_EVENT_KEEP_CNT times continuously,
	 * it will be skipped.
	 */
	if (event->repeat_cnt < DPU_EVENT_KEEP_CNT)
		++event->repeat_cnt;
	else
		ret = true;

out:
	spin_unlock_irqrestore(&event->slock, flags);
	return ret;
}

/* ===== EXTERN APIs ===== */
/*
 * DPU_EVENT_LOG() - store information to log buffer by common API
 * @event_name: event name
 * @exynos_crtc: object to store event log, it can be NULL
 * @flag: EVENT_FLAG_xxx for DPU EVENT LOG
 * @fmt: format string or to_sting function ptr
 * @...: Arguments for the format string or function ptr
 *
 * Store information related to DECON, DSIM or DPP in event log of exynos_crtc.
 */
void DPU_EVENT_LOG(const char *event_name, struct exynos_drm_crtc *exynos_crtc,
		u32 flag, void *fmt, ...)
{
	struct dpu_debug *d;
	struct dpu_memlog_event *event_log;
	char buf[LOG_BUF_SIZE];
	va_list args;
	int n = 0;

	if (!exynos_crtc)
		return;

	d = &exynos_crtc->d;
	if (flag & EVENT_FLAG_FENCE)
		event_log = &d->memlog.fevent_log;
	else
		event_log = &d->memlog.event_log;

	if (!event_log->obj)
		return;

	if (is_event_repeated(event_name, event_log, flag))
		return;

	if (flag & EVENT_FLAG_ERROR)
		d->err_event_cnt++;

	n += scnprintf(buf + n, sizeof(buf) - n, "%s: %s\t",
			event_log->prefix, event_name);

	if (fmt) {
		if (flag & EVENT_FLAG_LONG) {
			dpu_data_to_string fp;

			va_start(args, (dpu_data_to_string)fmt);
			fp = (dpu_data_to_string)fmt;
			n += fp(va_arg(args, void*), buf + n, sizeof(buf) - n);
			va_end(args);
		} else {
			va_start(args, (const char *)fmt);
			n += vscnprintf(buf + n, sizeof(buf) - n, fmt, args);
			va_end(args);
		}
	}

	memlog_write_printf(event_log->obj, MEMLOG_LEVEL_INFO, "%s\n", buf);
}

static int dpu_debug_err_event_show(struct seq_file *s, void *unused)
{
	struct exynos_drm_crtc *exynos_crtc = s->private;
	const struct dpu_debug *d = &exynos_crtc->d;

	seq_printf(s, "%d\n", d->err_event_cnt);
	return 0;
}

static int dpu_debug_err_event_open(struct inode *inode, struct file *file)
{
	return single_open(file, dpu_debug_err_event_show, inode->i_private);
}

static ssize_t dpu_debug_err_event_write(struct file *file,
					 const char __user *buf, size_t count,
					 loff_t *f_ops)
{
	struct seq_file *s = file->private_data;
	struct exynos_drm_crtc *exynos_crtc = s->private;

	exynos_crtc->d.err_event_cnt = 0;

	return count;
}

static const struct file_operations dpu_err_event_fops = {
	.open = dpu_debug_err_event_open,
	.read = seq_read,
	.write = dpu_debug_err_event_write,
	.llseek = seq_lseek,
	.release = seq_release,
};

static int recovery_show(struct seq_file *s, void *unused)
{
	return 0;
}

static int recovery_open(struct inode *inode, struct file *file)
{
	return single_open(file, recovery_show, inode->i_private);
}

static ssize_t recovery_write(struct file *file, const char *user_buf,
			      size_t count, loff_t *f_pos)
{
	struct seq_file *s = file->private_data;
	struct exynos_drm_crtc *exynos_crtc = s->private;
	char local_buf[256];
	size_t size;
	u32 req;

	size = min(sizeof(local_buf) - 1, count);
	if (copy_from_user(local_buf, user_buf, size)) {
		pr_warn("failed to copy from userbuf\n");
		return count;
	}

	local_buf[size] = '\0';

	if (kstrtou32(local_buf, 0, &req) != 0 ||
			!exynos_crtc->ops->recovery)
		return count;

	switch (req) {
		case 0:
			exynos_crtc->ops->recovery(exynos_crtc,
					"dsim");
			break;
		case 2:
			exynos_crtc->ops->recovery(exynos_crtc,
					"customer");
			break;
		case 3:
			exynos_crtc->ops->recovery(exynos_crtc,
					"undefined|force|dsim|customer");
			break;
		default:
			exynos_crtc->ops->recovery(exynos_crtc,
					"force");
			break;
	}

	return count;
}

static const struct file_operations recovery_fops = {
	.open = recovery_open,
	.read = seq_read,
	.write = recovery_write,
	.llseek = seq_lseek,
	.release = seq_release,
};

static int sfr_mode_show(struct seq_file *s, void *unused)
{
	return 0;
}

static int sfr_mode_open(struct inode *inode, struct file *file)
{
	return single_open(file, sfr_mode_show, inode->i_private);
}

static ssize_t sfr_mode_write(struct file *file, const char *user_buf,
			      size_t count, loff_t *f_pos)
{
	char local_buf[256];
	size_t size;
	u32 req;

	size = min(sizeof(local_buf) - 1, count);
	if (copy_from_user(local_buf, user_buf, size)) {
		pr_warn("failed to copy from userbuf\n");
		return count;
	}

	local_buf[size] = '\0';

	if (kstrtou32(local_buf, 0, &req) != 0)
		return count;

	switch (req) {
		case 0:
			exynos_sfrdma_mode_switch(false);
			break;
		case 1:
			exynos_sfrdma_mode_switch(true);
			break;
		default:

			break;
	}

	return count;
}

static const struct file_operations sfr_mode_fops = {
	.open = sfr_mode_open,
	.read = seq_read,
	.write = sfr_mode_write,
	.llseek = seq_lseek,
	.release = seq_release,
};

static ssize_t dpu_profile_apg_write(struct file *file, const char __user *buf,
				     size_t count, loff_t *f_ops)
{
	char *buf_data;
	int ret;
	int input;
	static bool in_progress = false;

	if (!count)
		return count;

	buf_data = kmalloc(count, GFP_KERNEL);
	if (buf_data == NULL)
		goto out_cnt;

	ret = copy_from_user(buf_data, buf, count);
	if (ret < 0)
		goto out;

	ret = sscanf(buf_data, "%u", &input);
	if (ret < 0)
		goto out;

	if (input) {
		if (in_progress)
			pr_warn("%s, restart profiling dpu apg\n", __func__);
		if (exynos_hwapg_profile_start() < 0)
			goto out;
		in_progress = true;
	} else {
		if (!in_progress) {
			pr_err("%s, not started\n", __func__);
			goto out;
		}
		exynos_hwapg_profile_finish();
		in_progress = false;
	}

out:
	kfree(buf_data);
out_cnt:
	return count;
}

static const struct file_operations dpu_profile_apg_fops = {
    .write = dpu_profile_apg_write,
};

#if IS_ENABLED(CONFIG_EXYNOS_BTS)
#define BTS_HINT_PRINT_SIZE 1024
static int bts_hint_show(struct seq_file *s, void *unused)
{
	struct exynos_drm_crtc *exynos_crtc = s->private;
	struct decon_device *decon = exynos_crtc->ctx;
	char msg[BTS_HINT_PRINT_SIZE];

	dpu_bts_hint_read(decon, &msg[0], BTS_HINT_PRINT_SIZE);
	seq_printf(s, "%s", msg);

	return 0;
}

static int bts_hint_open(struct inode *inode, struct file *file)
{
	return single_open(file, bts_hint_show, inode->i_private);
}

static ssize_t bts_hint_write(struct file *file, const char *user_buf,
			      size_t count, loff_t *f_pos)
{
	struct seq_file *s = file->private_data;
	struct exynos_drm_crtc *exynos_crtc = s->private;
	struct decon_device *decon = exynos_crtc->ctx;
	char *buf_data;
	int ret;
	u32 id, param, data;

	if (!count)
		return count;

	buf_data = kmalloc(count, GFP_KERNEL);
	if (buf_data == NULL)
		goto out_cnt;

	ret = copy_from_user(buf_data, user_buf, count);
	if (ret < 0)
		goto out;

	ret = sscanf(buf_data, "%u %u %u", &id, &param, &data);
	if (ret < 0)
		goto out;

	dpu_bts_hint_write(decon, id, param, data);

out:
	kfree(buf_data);
out_cnt:
	return count;
}

static const struct file_operations bts_hint_fops = {
	.open = bts_hint_open,
	.read = seq_read,
	.write = bts_hint_write,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

void dpu_profile_hiber_enter(struct exynos_drm_crtc *exynos_crtc)
{
	struct exynos_hiber_profile *profile = &exynos_crtc->hibernation->profile;

	if (!profile->started)
		return;

	profile->hiber_entry_time = ktime_get();
	profile->profile_enter_cnt++;
}

void dpu_profile_hiber_exit(struct exynos_drm_crtc *exynos_crtc)
{
	struct exynos_hiber_profile *profile = &exynos_crtc->hibernation->profile;

	if (!profile->started)
		return;

	profile->hiber_time += ktime_us_delta(ktime_get(), profile->hiber_entry_time);
	profile->profile_exit_cnt++;
}

void dpu_profile_hiber_inc_frame_cnt(struct exynos_drm_crtc *exynos_crtc)
{
	if (!exynos_crtc || !exynos_crtc->hibernation)
		return;

	if (exynos_crtc->hibernation->profile.started)
		exynos_crtc->hibernation->profile.frame_cnt++;
}

static int dpu_get_hiber_ratio(struct exynos_drm_crtc *exynos_crtc)
{
	struct exynos_hiber_profile *profile = &exynos_crtc->hibernation->profile;
	s64 residency = profile->hiber_time;

	if (!residency)
		return 0;

	residency *= 100;
	do_div(residency, profile->profile_time);

	return residency;
}

static void _dpu_profile_hiber_show(struct exynos_drm_crtc *exynos_crtc)
{
	struct exynos_hiber_profile *profile = &exynos_crtc->hibernation->profile;

	if (profile->started) {
		pr_info("%s: hibernation profiling is ongoing\n", __func__);
		return;
	}

	pr_info("#########################################\n");
	pr_info("Profiling Time: %llu us\n", profile->profile_time);
	pr_info("Hibernation Entry Time: %llu us\n", profile->hiber_time);
	pr_info("Hibernation Entry Ratio: %d %%\n", dpu_get_hiber_ratio(exynos_crtc));
	pr_info("Entry count: %d, Exit count: %d\n", profile->profile_enter_cnt,
			profile->profile_exit_cnt);
	pr_info("Framedone count: %d, FPS: %lld\n", profile->frame_cnt,
			(profile->frame_cnt * 1000000) / profile->profile_time);
	pr_info("#########################################\n");
}

static int dpu_profile_hiber_show(struct seq_file *s, void *unused)
{
	struct exynos_drm_crtc *exynos_crtc = s->private;
	struct drm_printer p = drm_seq_file_printer(s);

	if (!exynos_crtc->hibernation) {
		drm_printf(&p, "decon%d is not support hibernation\n",
				drm_crtc_index(&exynos_crtc->base));
		return 0;
	}

	_dpu_profile_hiber_show(exynos_crtc);

	return 0;
}

static int dpu_profile_hiber_open(struct inode *inode, struct file *file)
{
	return single_open(file, dpu_profile_hiber_show, inode->i_private);
}

static void dpu_profile_hiber_start(struct exynos_drm_crtc *exynos_crtc)
{
	struct exynos_hiber_profile *profile = &exynos_crtc->hibernation->profile;

	if (profile->started) {
		pr_err("%s: hibernation profiling is ongoing\n", __func__);
		return;
	}

	/* reset profiling variables */
	memset(profile, 0, sizeof(*profile));

	/* profiling is just started */
	profile->profile_start_time = ktime_get();
	profile->started = true;

	/* hibernation status when profiling is started */
	if (IS_DECON_HIBER_STATE(exynos_crtc))
		dpu_profile_hiber_enter(exynos_crtc);

	pr_info("display hibernation profiling is started\n");
}

static void dpu_profile_hiber_finish(struct exynos_drm_crtc *exynos_crtc)
{
	struct exynos_hiber_profile *profile = &exynos_crtc->hibernation->profile;

	if (!profile->started) {
		pr_err("%s: hibernation profiling is not started\n", __func__);
		return;
	}

	profile->profile_time = ktime_us_delta(ktime_get(),
			profile->profile_start_time);

	/* hibernation status when profiling is finished */
	if (IS_DECON_HIBER_STATE(exynos_crtc))
		dpu_profile_hiber_exit(exynos_crtc);

	profile->started = false;

	_dpu_profile_hiber_show(exynos_crtc);

	pr_info("display hibernation profiling is finished\n");
}

static ssize_t dpu_profile_hiber_write(struct file *file, const char __user *buf,
		size_t count, loff_t *f_ops)
{
	char *buf_data;
	int ret;
	int input;
	struct seq_file *s = file->private_data;
	struct exynos_drm_crtc *exynos_crtc = s->private;

	if (!count)
		return count;

	buf_data = kmalloc(count, GFP_KERNEL);
	if (buf_data == NULL)
		goto out_cnt;

	ret = copy_from_user(buf_data, buf, count);
	if (ret < 0)
		goto out;

	ret = sscanf(buf_data, "%u", &input);
	if (ret < 0)
		goto out;

	if (input)
		dpu_profile_hiber_start(exynos_crtc);
	else
		dpu_profile_hiber_finish(exynos_crtc);

out:
	kfree(buf_data);
out_cnt:
	return count;
}

static const struct file_operations dpu_profile_hiber_fops = {
	.open = dpu_profile_hiber_open,
	.write = dpu_profile_hiber_write,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = seq_release,
};

static int tui_status_show(struct seq_file *s, void *unused)
{
	struct exynos_drm_crtc *exynos_crtc = s->private;
	struct exynos_drm_crtc_state *exynos_crtc_state;

	drm_modeset_lock(&exynos_crtc->base.mutex, NULL);
	exynos_crtc_state = to_exynos_crtc_state(exynos_crtc->base.state);
	seq_printf(s, "tui_status(%d) tui_changed(%d)\n",
			exynos_crtc_state->tui_status,
			exynos_crtc_state->tui_changed);
	drm_modeset_unlock(&exynos_crtc->base.mutex);
	return 0;
}

static int tui_status_open(struct inode *inode, struct file *file)
{
	return single_open(file, tui_status_show, inode->i_private);
}

static ssize_t tui_status_write(struct file *file, const char *user_buf,
			      size_t count, loff_t *f_pos)
{
	char local_buf[256];
	size_t size;
	u32 req;

	size = min(sizeof(local_buf) - 1, count);
	if (copy_from_user(local_buf, user_buf, size)) {
		pr_warn("failed to copy from userbuf\n");
		return count;
	}

	local_buf[size] = '\0';

	if (kstrtou32(local_buf, 0, &req) != 0)
		return count;

	switch (req) {
		case 0:
			exynos_atomic_exit_tui();
			break;
		case 1:
			exynos_atomic_enter_tui();
			break;
		case 2:
			msleep(MSEC_PER_SEC*30);
			exynos_atomic_enter_tui();
			msleep(MSEC_PER_SEC*10);
			exynos_atomic_exit_tui();
			break;
		default:
			break;
	}

	return count;
}

static const struct file_operations tui_status_fops = {
	.open = tui_status_open,
	.read = seq_read,
	.write = tui_status_write,
	.llseek = seq_lseek,
	.release = seq_release,
};

void dpu_print_eint_state(struct drm_crtc *crtc)
{
	struct exynos_drm_crtc *exynos_crtc = to_exynos_crtc(crtc);

	if (!exynos_crtc->d.eint_pend)
		return;

	DRM_INFO("%s: eint pend state(0x%x)\n", __func__,
			readl(exynos_crtc->d.eint_pend));
}

void dpu_check_panel_status(struct drm_crtc *crtc)
{
	struct drm_connector *connector =
		crtc_get_conn(crtc->state, DRM_MODE_CONNECTOR_DSI);

	if (IS_ENABLED(CONFIG_BOARD_EMULATOR))
		return;

	if (connector) {
		struct exynos_drm_connector *exynos_conn =
			to_exynos_connector(connector);
		const struct exynos_drm_connector_funcs *funcs = exynos_conn->funcs;

		if (funcs && funcs->query_status)
			funcs->query_status(exynos_conn);
	}
}

static void dpu_dump(struct exynos_drm_crtc *exynos_crtc)
{
	bool active;

	active = pm_runtime_active(exynos_crtc->dev);
	pr_info("DPU power %s state\n", active ? "on" : "off");

	if (active && exynos_crtc->ops->dump_register)
		exynos_crtc->ops->dump_register(exynos_crtc);
}

int dpu_sysmmu_fault_handler(struct iommu_domain *domain,
	struct device *device, unsigned long iova, int flags, void *data)
{
	struct exynos_drm_crtc *exynos_crtc = data;
	pr_info("%s +\n", __func__);

	dpu_dump(exynos_crtc);
	dbg_snapshot_expire_watchdog_with_msg("DPU: COMMON: sysmmu fault");

	return 0;
}

#if IS_ENABLED(CONFIG_EXYNOS_ITMON) || IS_ENABLED(CONFIG_EXYNOS_ITMON_V2)
static int dpu_itmon_notifier(struct notifier_block *nb, unsigned long act, void *data)
{
	struct dpu_debug *d;
	struct exynos_drm_crtc *exynos_crtc;
	struct itmon_notifier *itmon_data = data;
	struct drm_printer p;
	static bool is_dumped = false;

	d = container_of(nb, struct dpu_debug, itmon_nb);
	exynos_crtc = container_of(d, struct exynos_drm_crtc, d);
	p = drm_info_printer(exynos_crtc->dev);

	if (d->itmon_notified)
		return NOTIFY_DONE;

	if (IS_ERR_OR_NULL(itmon_data))
		return NOTIFY_DONE;

	if (is_dumped)
		return NOTIFY_DONE;

	/* port is master and dest is target */
	if ((itmon_data->port &&
		(strncmp("DPU", itmon_data->port, sizeof("DPU") - 1) == 0)) ||
		(itmon_data->dest &&
		(strncmp("DPU", itmon_data->dest, sizeof("DPU") - 1) == 0))) {

		pr_info("%s: DECON%d +\n", __func__, exynos_crtc->base.index);

		pr_info("%s: port: %s, dest: %s\n", __func__,
				itmon_data->port, itmon_data->dest);

		dpu_dump(exynos_crtc);

		d->itmon_notified = true;
		is_dumped = true;
		pr_info("%s -\n", __func__);
		return NOTIFY_OK;
	}

	return NOTIFY_DONE;
}
#endif

#if IS_ENABLED(CONFIG_EXYNOS_DRM_BUFFER_SANITY_CHECK)
#define BUFFER_SANITY_CHECK_SIZE (2048UL)
static u64 get_buffer_checksum(struct exynos_drm_gem *exynos_gem)
{
	struct drm_gem_object *gem = &exynos_gem->base;
	u64 checksum64 = 0;
	size_t i, step, range;

	range = gem->size / sizeof(u64);
	step = max_t(size_t, 1, range / BUFFER_SANITY_CHECK_SIZE);

	for (i = 0; i < range; i += step)
		checksum64 ^= *((u64 *)(exynos_gem->vaddr + i));

	return checksum64;
}

void
exynos_atomic_commit_prepare_buf_sanity(struct drm_atomic_state *old_state)
{
	int i, j;
	struct drm_crtc *crtc = NULL;
	struct drm_crtc_state *new_crtc_state;
	struct drm_plane *plane;
	struct drm_plane_state *new_plane_state;
	struct drm_framebuffer *fb;
	struct drm_gem_object **gem;
	struct exynos_drm_gem *exynos_gem;

	for_each_new_crtc_in_state(old_state, crtc, new_crtc_state, i) {
		if (crtc->index == 0)
			break;
	}
	if (!crtc || crtc->index)
		return;

	for_each_new_plane_in_state(old_state, plane, new_plane_state, i) {
		fb = new_plane_state->fb;
		if (!fb)
			continue;
		gem = fb->obj;
		for (j = 0; gem[j]; j++) {
			exynos_gem = to_exynos_gem(gem[j]);
			if (!exynos_gem->vaddr)
				continue;

			exynos_gem->checksum64 = get_buffer_checksum(exynos_gem);
			pr_debug("%s: ch(%u)[%d] checksum(%#llx)\n",
				__func__, plane->index, j, exynos_gem->checksum64);
		}
	}
}

#define SANITY_DFT_FPS	(60)
bool exynos_atomic_commit_check_buf_sanity(struct drm_atomic_state *old_state)
{
	int i, j;
	u64 checksum64;
	bool sanity_ok = true;
	struct drm_crtc *crtc = NULL;
	struct drm_crtc_state *old_crtc_state, *new_crtc_state;
	struct drm_plane *plane;
	struct drm_plane_state *old_plane_state;
	struct drm_framebuffer *fb;
	struct drm_gem_object **gem;
	struct exynos_drm_gem *exynos_gem;

	for_each_oldnew_crtc_in_state(old_state, crtc, old_crtc_state, new_crtc_state, i) {
		if (crtc->index == 0)
			break;
	}
	if (!crtc || crtc->index)
		return sanity_ok;

	drm_for_each_plane_mask(plane, crtc->dev, old_crtc_state->plane_mask) {
		old_plane_state = drm_atomic_get_old_plane_state(old_state, plane);

		fb = old_plane_state->fb;
		if (!fb)
			continue;
		gem = fb->obj;
		for (j = 0; gem[j]; j++) {
			exynos_gem = to_exynos_gem(gem[j]);
			if (!exynos_gem->vaddr)
				continue;

			if (exynos_gem->checksum64 == 0ULL)
				continue;

			checksum64 = get_buffer_checksum(exynos_gem);

			sanity_ok = (exynos_gem->checksum64 == checksum64);

			if (sanity_ok) {
				pr_debug("%s: ch(%u)[%d] checksum(%#llx)\n",
					__func__, plane->index, j, exynos_gem->checksum64);
			} else {
				const struct exynos_drm_plane_state *old_exynos_plane_state =
					to_exynos_plane_state(old_plane_state);

				pr_err("%s: sanity check error\n", __func__);
				pr_err("%s: ch(%u)[%d] checksum(cur:%#llx, exp:%#llx)\n",
					__func__, plane->index, j, exynos_gem->checksum64, checksum64);

				pr_err("fence_info : %s\n", old_exynos_plane_state->fence_info);
			}

			exynos_gem->checksum64 = 0ULL;
		}

	}

	return sanity_ok;
}
#endif

/* Underrun Debug */
#define UNDERRUN_MAX_CONTINUOUS	12
static void __update_in_frame_underrun_count(struct dpu_underrun_config *config)
{
	if (config->log_skip)
		return;

	if (++config->in_frame_count > DPU_UNDERRUN_LOG_LIMIT)
		config->log_skip = true;
}

static inline bool __freq_hop_timedout(struct exynos_drm_crtc *exynos_crtc)
{
	struct dsim_freq_hop *fh = decon_get_dsim(exynos_crtc->ctx)->freq_hop;

	return fh && fh->timedout;
}

static void __check_continuous_underrun(struct exynos_drm_crtc *exynos_crtc,
					struct dpu_underrun_config *config, u32 line)
{
	if (__freq_hop_timedout(exynos_crtc))
		return;

	if (config->prev_linecnt == line) {
		++config->continuous_count;
		if (config->continuous_count == UNDERRUN_MAX_CONTINUOUS) {
			pr_err("%s, excessive underrun at line[%u]\n", __func__, line);

			if (pm_runtime_active(exynos_crtc->dev) &&
					exynos_crtc->ops->dump_register)
				exynos_crtc->ops->dump_register(exynos_crtc);
			if (!__freq_hop_timedout(exynos_crtc))
				dbg_snapshot_expire_watchdog_with_msg("DPU: EARLY STUCK");
		}
	} else {
		config->continuous_count = 0;
	}

	config->prev_linecnt = line;
}

void dpu_reset_underrun_info(struct exynos_drm_crtc *exynos_crtc)
{
	struct dpu_debug *d = &exynos_crtc->d;
	struct dpu_underrun_config *config = &d->underrun_config;

	config->prev_linecnt = -1;
	config->continuous_count = 0;
	config->log_skip = false;
	if (config->in_frame_count > 0)
		pr_info("%s, total %d underrun occured in frame\n",
				__func__, config->in_frame_count);
	config->in_frame_count = 0;
}

// ++ dpu event notification
static struct dpu_event_notifier_registry __dpu_event_notifier_registry = {
	.count = 0
};

static ATOMIC_NOTIFIER_HEAD(dpu_event_info);
static DEFINE_SPINLOCK(__dpu_event_spinlock);

int dpu_event_notifier_register(struct notifier_block *nb, const char *identifier)
{
	int ret = 0;
	ret = atomic_notifier_chain_register(&dpu_event_info, nb);

	if (ret) // 0 means ok.
		return ret;

	spin_lock(&__dpu_event_spinlock);
	if (__dpu_event_notifier_registry.count < UNDERRUN_REG_MAX) {
		int idx = __dpu_event_notifier_registry.count++;
		__dpu_event_notifier_registry.list[idx].func = nb->notifier_call;
		__dpu_event_notifier_registry.list[idx].id = identifier;
		__dpu_event_notifier_registry.list[idx].priority = nb->priority;
	}

	spin_unlock(&__dpu_event_spinlock);
	pr_info("%s : dpu event notification call back registered : identifier %s\n", __func__, identifier);

	return 0;
}
EXPORT_SYMBOL(dpu_event_notifier_register);

int dpu_event_notifier_unregister(struct notifier_block *nb, const char *identifier)
{
	int ret = 0;
	int i = 0;
	ret = atomic_notifier_chain_unregister(&dpu_event_info, nb);

	spin_lock(&__dpu_event_spinlock);
	for (i = 0; i < __dpu_event_notifier_registry.count ; ++i) {
		if (nb->notifier_call == __dpu_event_notifier_registry.list[i].func) {
			__dpu_event_notifier_registry.list[i].func = NULL;
			__dpu_event_notifier_registry.list[i].id = NULL;
			__dpu_event_notifier_registry.list[i].priority = 0;
		}
	}
	spin_unlock(&__dpu_event_spinlock);

	return ret;
}
EXPORT_SYMBOL(dpu_event_notifier_unregister);
// -- dpu event notification

// ++ Underrun notification
static struct infrm_undrn_archive __archive_infrm_underrun_from_dsim[DSIM_DISP_ID_MAX] = {
	{.info = {.meta.event_type = DPU_EVENT_UNDERRUN, .dsimdev = NULL, .source = 0, .infrm_cnt = 0}, .lock = __SPIN_LOCK_UNLOCKED(__archive_infrm_underrun_from_dsim[0].lock)},
	{.info = {.meta.event_type = DPU_EVENT_UNDERRUN, .dsimdev = NULL, .source = 0, .infrm_cnt = 0}, .lock = __SPIN_LOCK_UNLOCKED(__archive_infrm_underrun_from_dsim[1].lock)},
};

void update_underrun_cnt_for_notification_archive(int dsim_id)
{
	spin_lock(&__archive_infrm_underrun_from_dsim[dsim_id].lock);
	__archive_infrm_underrun_from_dsim[dsim_id].info.infrm_cnt++;
	spin_unlock(&__archive_infrm_underrun_from_dsim[dsim_id].lock);
}

static inline void truncate_and_init_underrun_archive(int dsim_id)
{
	__archive_infrm_underrun_from_dsim[dsim_id].info.source = UNDRN_SRC_DSIM;
	__archive_infrm_underrun_from_dsim[dsim_id].info.infrm_cnt = 0;
}

int notify_curfrm_underrun_info(struct dsim_device *dsim)
{
	int infrm_cnt;
	int ret = 0;

	if (__dpu_event_notifier_registry.count == 0)
		return 0;

	if(!dsim)
		return -EINVAL;

	if(dsim->id >= DSIM_DISP_ID_MAX)
		return 0;

	infrm_cnt = __archive_infrm_underrun_from_dsim[dsim->id].info.infrm_cnt;
	if (infrm_cnt > 0) {
		spin_lock(&__archive_infrm_underrun_from_dsim[dsim->id].lock);
		__archive_infrm_underrun_from_dsim[dsim->id].info.dsimdev = dsim;
		ret = atomic_notifier_call_chain(&dpu_event_info, DPU_EVENT_UNDERRUN, &__archive_infrm_underrun_from_dsim[dsim->id].info);
		truncate_and_init_underrun_archive(dsim->id);
		spin_unlock(&__archive_infrm_underrun_from_dsim[dsim->id].lock);
	}

	return ret;
}

int notify_aiqe_event(void *aiqe_event)
{
	int ret = 0;
	ret = atomic_notifier_call_chain(&dpu_event_info, DPU_EVENT_AIQE, aiqe_event);
	return ret;
}
EXPORT_SYMBOL(notify_aiqe_event);

// -- Underrun notification 

void dpu_print_underrun_info(struct exynos_drm_crtc *exynos_crtc)
{
	struct dpu_debug *d;
	struct decon_device *decon;
	struct dsim_device *dsim;
	struct dpu_underrun_config *underrun_config;
	u32 line_cnt = 0;

	if (!exynos_crtc) {
		pr_info("%s: exynos_crtc is null\n", __func__);
		return;
	}

	d = &exynos_crtc->d;
	decon = exynos_crtc->ctx;

	if (!decon || decon->state != DECON_STATE_ON)
		return;

	dsim = decon_get_dsim(decon);
	underrun_config = &d->underrun_config;
	underrun_config->source = decon->config.underrun_handler.ur_en ?
				DPU_UNDERRUN_SOURCE_DECON : DPU_UNDERRUN_SOURCE_DSIM;

	__update_in_frame_underrun_count(underrun_config);
	line_cnt = dsim_reg_get_linecount(dsim->id, dsim->config);

	if (!underrun_config->log_skip) {
		pr_info("%s, "FREQ_FMT"underrun(%d) irq occurs at line %d\n", __func__,
			FREQ_ARG(&decon->bts), exynos_crtc->d.underrun_cnt, line_cnt);
#if IS_ENABLED(CONFIG_ARM_EXYNOS_DEVFREQ) || IS_ENABLED(CONFIG_ARM_EXYNOS_ESCA_DEVFREQ)
		DPU_EVENT_LOG("DPU_UNDERRUN", exynos_crtc,
			EVENT_FLAG_REPEAT | EVENT_FLAG_ERROR,
			FREQ_FMT" underrun count(%d) line(%d)",
			FREQ_ARG(&decon->bts), ++exynos_crtc->d.underrun_cnt, line_cnt);
		DPU_ATRACE_INT_PID("DPU_UNDERRUN", exynos_crtc->d.underrun_cnt,
				exynos_crtc->thread->pid);
		DPU_ATRACE_INSTANT("DPU_UNDERRUN");
#else
		DPU_EVENT_LOG("DPU_UNDERRUN", exynos_crtc,
			EVENT_FLAG_REPEAT | EVENT_FLAG_ERROR,
			" underrun count(%d) line(%d)",
			++exynos_crtc->d.underrun_cnt, line_cnt);
#endif

#if IS_ENABLED(CONFIG_EXYNOS_BTS)
		decon->bts.ops->print_info(decon->crtc);
#endif
	}

	__check_continuous_underrun(exynos_crtc, underrun_config, line_cnt);

	switch (underrun_config->debug_mode) {
	case DPU_UNDERRUN_DEBUG_S2D:
		if (pm_runtime_active(exynos_crtc->dev) &&
				exynos_crtc->ops->dump_register)
			exynos_crtc->ops->dump_register(exynos_crtc);
		dbg_snapshot_expire_watchdog_with_msg("DPU: DSIM: underrun");
		break;
	case DPU_UNDERRUN_DEBUG_PANIC:
		panic("underrun");
		break;
	default:
		break;
	}
}


/* Memlogger */
static int dpu_memlog_ops_dummy(struct memlog_obj *obj, u32 flags)
{
	/* NOP */
	return 0;
}

static const struct memlog_ops dpu_memlog_ops = {
	.file_ops_completed = dpu_memlog_ops_dummy,
	.log_status_notify = dpu_memlog_ops_dummy,
	.log_level_notify = dpu_memlog_ops_dummy,
	.log_enable_notify = dpu_memlog_ops_dummy,
};

static struct memlog_obj *
__memlog_alloc_printf(struct dpu_memlog *memlog, const char *name, struct device_node *np)
{
	struct memlog_obj *obj;
	u32 size;

	if (of_property_read_u32(np, name, &size)) {
		pr_info("%s: failed to alloc dev memlog memory for %s\n",
				__func__, name);
		return NULL;
	}

	obj = memlog_alloc_printf(memlog->desc, size, NULL, name, 0);
	if (IS_ERR_OR_NULL(obj)) {
		pr_info("%s: failed to alloc dev memlog memory for %s\n",
				__func__, name);
		return NULL;
	}

	return obj;
}

static void dpu_init_memlogger(struct exynos_drm_crtc *exynos_crtc)
{
	char dev_name[10];
	struct dpu_memlog *memlog = &exynos_crtc->d.memlog;
	struct device_node *np = exynos_crtc->dev->of_node;
	int ret;

	scnprintf(dev_name, sizeof(dev_name), "DPU%d",
			drm_crtc_index(&exynos_crtc->base));
	ret = memlog_register(dev_name, exynos_crtc->dev, &memlog->desc);
	if (ret) {
		pr_info("%s: failed to register memlog(%d)\n", __func__, ret);
		return;
	}

	memlog->desc->ops = dpu_memlog_ops;

	if (!g_log_obj) {
		g_log_obj = __memlog_alloc_printf(memlog, "log-mem0", np);
		if (!g_log_obj)
			return;
	}

	if (!g_errlog_obj) {
		g_errlog_obj = __memlog_alloc_printf(memlog, "log-mem1", np);
		if (!g_errlog_obj)
			return;
	}

	memlog->event_log.obj = __memlog_alloc_printf(memlog, "evt-mem", np);
	if (!memlog->event_log.obj)
		return;

	spin_lock_init(&memlog->event_log.slock);
	scnprintf(memlog->event_log.prefix, DPU_EVENT_MAX_LEN, "[DECON%d] EVENT",
			drm_crtc_index(&exynos_crtc->base));

	memlog->fevent_log.obj = __memlog_alloc_printf(memlog, "fevt-mem", np);
	if (!memlog->fevent_log.obj)
		return;

	spin_lock_init(&memlog->fevent_log.slock);
	scnprintf(memlog->fevent_log.prefix, DPU_EVENT_MAX_LEN, "[DECON%d] FEVENT",
			drm_crtc_index(&exynos_crtc->base));

	pr_info("%s: successfully registered\n", __func__);
}

struct dpu_fault {
	struct mutex lock;
	struct list_head list;
};

struct dpu_fault_param {
	void *ctx;
	dpu_fault_handler_t handler;
	struct list_head head;
};

void *exynos_drm_create_dpu_fault_context(struct drm_device *drm_dev)
{
	struct dpu_fault *fault;

	if (!drm_dev)
		return ERR_PTR(-EINVAL);

	fault = drmm_kzalloc(drm_dev, sizeof(*fault), GFP_KERNEL);
	if (!fault)
		return ERR_PTR(-ENOMEM);

	mutex_init(&fault->lock);
	INIT_LIST_HEAD(&fault->list);

	return fault;
};

int exynos_drm_register_dpu_fault_handler(struct drm_device *drm_dev,
					dpu_fault_handler_t handler,
					void *ctx)
{
	struct exynos_drm_device *exynos_drm_drv;
	struct dpu_fault *fault;
	struct dpu_fault_param *param;

	if (!drm_dev || !handler || !ctx)
		return -EINVAL;

	param = drmm_kzalloc(drm_dev, sizeof(*param), GFP_KERNEL);
	if (!param)
		return -ENOMEM;

	exynos_drm_drv = to_exynos_drm(drm_dev);
	fault = exynos_drm_drv->fault_ctx;
	mutex_lock(&fault->lock);
	param->ctx = ctx;
	param->handler = handler;
	list_add_tail(&param->head, &fault->list);
	mutex_unlock(&fault->lock);

	return 0;
}
EXPORT_SYMBOL(exynos_drm_register_dpu_fault_handler);

#define DPU_USER_DEBUG_SIZE_H	(SZ_8K)
#define DPU_USER_DEBUG_SIZE_L	(SZ_4K)
static void __print_memlogger_to_kmsg(struct exynos_drm_crtc *exynos_crtc)
{
	struct dpu_debug *d;
	struct dpu_memlog_event *event_log;

	if (!exynos_crtc)
		return;

	d = &exynos_crtc->d;
	event_log = &d->memlog.event_log;

	if (event_log->obj)
		memlog_copy_log_to_kmsg(event_log->obj, DPU_USER_DEBUG_SIZE_H);

	event_log = &d->memlog.fevent_log;
	if (event_log->obj)
		memlog_copy_log_to_kmsg(event_log->obj, DPU_USER_DEBUG_SIZE_L);

	if (g_errlog_obj)
		memlog_copy_log_to_kmsg(g_errlog_obj, DPU_USER_DEBUG_SIZE_L);
}

static void exynos_drm_print_memlogger_to_kmsg(struct exynos_drm_crtc *exynos_crtc)
{
	if (IS_ENABLED(CONFIG_EXYNOS_DPU_DEBUG_MODE))
		return;

	__print_memlogger_to_kmsg(exynos_crtc);
}

void exynos_drm_report_dpu_fault(struct exynos_drm_crtc *exynos_crtc)
{
	struct drm_device *drm_dev;
	struct exynos_drm_device *exynos_drm_drv;
	struct dpu_fault *fault;
	struct dpu_fault_param *param, *t;

	if (!exynos_crtc)
		goto out;

	dpu_dump(exynos_crtc);

	drm_dev = exynos_crtc->base.dev;
	if (!drm_dev)
		goto out;

	exynos_drm_drv = to_exynos_drm(drm_dev);
	fault = exynos_drm_drv->fault_ctx;

	exynos_drm_print_memlogger_to_kmsg(exynos_crtc);

	mutex_lock(&fault->lock);
	list_for_each_entry_safe(param, t, &fault->list, head)
		param->handler(param->ctx);
	mutex_unlock(&fault->lock);
out:
	dbg_snapshot_expire_watchdog_with_msg("DPU: COMMON: DPU TIMEOUT");
	BUG();
}

static int dpu_event_log_set(const char *val, const struct kernel_param *kp)
{
	struct decon_device *decon;
	unsigned int *pvalue = kp->arg;
	unsigned int res = param_set_uint(val, kp);

	decon = get_decon_drvdata(*pvalue);
	if (!decon) {
		pr_warn("Wrong value of set param(%d)\n", *pvalue);
		return res;
	}

	__print_memlogger_to_kmsg(decon->crtc);

	return res;
}

static const struct kernel_param_ops dpu_event_log_ops = {
	.set = dpu_event_log_set,
	.get = param_get_uint,
};

unsigned int param = 0xff;
module_param_cb(dpu_event_log, &dpu_event_log_ops, &param, 0644);
__MODULE_PARM_TYPE(dpu_event_log, "uint");
MODULE_PARM_DESC(dpu_event_log,
		"FOR DPU_DEBUG. Use event log to get trace of DPU D/D operation.");

static void dpu_deinit_debug(struct drm_device *dev, void *ptr)
{
	struct exynos_drm_crtc *exynos_crtc = ptr;

	if (exynos_crtc->d.memlog.desc)
		memlog_unregister(exynos_crtc->d.memlog.desc);
}


static int dpu_underrun_notification_test_write(void *data, u64 val)
{
	u64 i = 0;

	if (val > 100)
		return -EINVAL;

	for (i = 0 ; i < val ; ++i)
		update_underrun_cnt_for_notification_archive(0);

	return 0;
}
static int dpu_underrun_notification_test_read(void *data, u64 *val)
{
	*val = __dpu_event_notifier_registry.count;

	return 0;
}
DEFINE_SIMPLE_ATTRIBUTE(underrun_notification_test, dpu_underrun_notification_test_read, dpu_underrun_notification_test_write, "%llu\n");

int dpu_init_debug(struct exynos_drm_crtc *exynos_crtc)
{
	struct drm_crtc *crtc;
	struct dpu_debug *d;

	crtc = &exynos_crtc->base;
	d = &exynos_crtc->d;

	debugfs_create_file("undrn_notification_test", 0644, crtc->debugfs_entry, exynos_crtc, &underrun_notification_test);

	debugfs_create_file("err_event", 0664, crtc->debugfs_entry, exynos_crtc,
			&dpu_err_event_fops);

	debugfs_create_file("recovery", 0644, crtc->debugfs_entry, exynos_crtc,
			&recovery_fops);

	debugfs_create_u32("underrun_cnt", 0664, crtc->debugfs_entry,
			&d->underrun_cnt);

	debugfs_create_u32("underrun_debug_mode", 0664, crtc->debugfs_entry,
			&d->underrun_config.debug_mode);

	debugfs_create_file("profile_apg", 0664, crtc->debugfs_entry,
			NULL, &dpu_profile_apg_fops);

	debugfs_create_file("profile_hiber", 0444, crtc->debugfs_entry,
			exynos_crtc, &dpu_profile_hiber_fops);

	debugfs_create_file("sfr_dma_en", 0644, crtc->debugfs_entry, exynos_crtc,
			&sfr_mode_fops);

	debugfs_create_file("tui_status", 0644, crtc->debugfs_entry, exynos_crtc,
			&tui_status_fops);

#if IS_ENABLED(CONFIG_EXYNOS_BTS)
	debugfs_create_file("bts_hint", 0644, crtc->debugfs_entry, exynos_crtc,
			&bts_hint_fops);
#endif

	d->df_mif_idx = exynos_crtc->bts->df_mif_idx;
	d->df_int_idx = exynos_crtc->bts->df_int_idx;
	d->df_disp_idx = exynos_crtc->bts->df_disp_idx;

	d->underrun_config.debug_mode = DPU_UNDERRUN_DEBUG_NONE;

	dpu_init_memlogger(exynos_crtc);

	samsung_iommu_register_fault_handler(exynos_crtc->dev, dpu_sysmmu_fault_handler,
			exynos_crtc);

#if IS_ENABLED(CONFIG_EXYNOS_ITMON) || IS_ENABLED(CONFIG_EXYNOS_ITMON_V2)
	d->itmon_nb.notifier_call = dpu_itmon_notifier;
	itmon_notifier_chain_register(&d->itmon_nb);
#endif
	return drmm_add_action_or_reset(crtc->dev, dpu_deinit_debug, exynos_crtc);
}

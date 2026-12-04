// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2011 Samsung Electronics Co., Ltd.
 * Authors:
 *	Inki Dae <inki.dae@samsung.com>
 *	Joonyoung Shim <jy0922.shim@samsung.com>
 *	Seung-Woo Kim <sw0312.kim@samsung.com>
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */

#include <linux/pm_runtime.h>
#include <linux/platform_device.h>
#include <linux/component.h>
#include <linux/dma-fence.h>
#include <linux/sort.h>

#include <video/videomode.h>

#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_drv.h>
#include <drm/drm_ioctl.h>
#include <drm/drm_vblank.h>
#include <drm/drm_managed.h>
#include <drm/drm_blend.h>
#include <drm/drm_bridge.h>
#include <drm/drm_mipi_dsi.h>
#include <drm/drm_self_refresh_helper.h>
#include <drm/drm_fbdev_ttm.h>

#include <exynos_drm_drv.h>
#include <exynos_drm_fb.h>
#include <exynos_drm_plane.h>
#include <exynos_drm_crtc.h>
#include <exynos_drm_encoder.h>
#include <exynos_drm_gem.h>
#include <exynos_drm_writeback.h>
#include <exynos_display_common.h>
#include <exynos_drm_profiler.h>
#include <exynos_drm_freq_hop.h>
#include <exynos_drm_partial.h>
#include <exynos_drm_tui.h>
#include <exynos_drm_recovery.h>
#include <exynos_drm_hibernation.h>
#include <exynos_drm_self_refresh.h>
#include <exynos_drm_encoder.h>
#include <exynos_drm_bridge.h>
#include <exynos_drm_vmc.h>
#include <exynos_drm_fence.h>

#if IS_ENABLED(CONFIG_DRM_MCD_COMMON)
#include <decon_cal.h>
#include <mcd_cal/mcd_drm_helper.h>
#include <linux/delay.h>
#endif

#define CREATE_TRACE_POINTS
#include <dpu_trace.h>

#define DRIVER_NAME	"exynos-drmdpu"
#define DRIVER_DESC	"Samsung SoC DRM"
#define DRIVER_DATE	"20110530"
#define DRIVER_MAJOR	1
#define DRIVER_MINOR	0

static int dpu_log_level = 6;
module_param(dpu_log_level, int, 0600);
MODULE_PARM_DESC(dpu_log_level, "log level for dpu [default : 6]");

#define dpu_info(drm, fmt, ...)	\
dpu_pr_info(drv_name((drm)), 0, dpu_log_level, fmt, ##__VA_ARGS__)

#define dpu_warn(drm, fmt, ...)	\
dpu_pr_warn(drv_name((drm)), 0, dpu_log_level, fmt, ##__VA_ARGS__)

#define dpu_err(drm, fmt, ...)	\
dpu_pr_err(drv_name((drm)), 0, dpu_log_level, fmt, ##__VA_ARGS__)

#define dpu_debug(drm, fmt, ...)	\
dpu_pr_debug(drv_name((drm)), 0, dpu_log_level, fmt, ##__VA_ARGS__)

#define for_each_crtc_in_state(__state, crtc, __i)			\
	for ((__i) = 0;							\
	     (__i) < (__state)->dev->mode_config.num_crtc;		\
	     (__i)++)							\
		for_each_if ((__state)->crtcs[__i].ptr &&		\
			     ((crtc) = (__state)->crtcs[__i].ptr,	\
		/* Only to avoid unused-but-set-variable warning */	\
			     (void)(crtc), 1))

#if IS_ENABLED(CONFIG_DRM_MCD_COMMON)
int no_disp[MAX_PANEL_CNT];
EXPORT_SYMBOL(no_disp);
int no_display;
module_param(no_display, int, 0444);
int no_display1;
module_param(no_display1, int, 0444);
unsigned int drm_debug;
module_param(drm_debug, int, 0444);
int bypass_display[2];
EXPORT_SYMBOL(bypass_display);
int commit_retry[2];
EXPORT_SYMBOL(commit_retry);
#endif

const char *exynos_get_enum_prop_name(struct drm_property *property, uint64_t value)
{
	struct drm_property_enum *prop_enum;

	if (property == NULL)
		return "unknown";

	if (WARN_ON(!drm_property_type_is(property, DRM_MODE_PROP_ENUM) &&
		    !drm_property_type_is(property, DRM_MODE_PROP_BITMASK)))
		return "unknown";

	list_for_each_entry(prop_enum, &property->enum_list, head) {
		if (prop_enum->value == value)
			return prop_enum->name;
	}

	return "unknown";
}

static unsigned int find_set_bits_mask(unsigned int mask, size_t count)
{
	unsigned int out = 0;
	int i;

	for (i = count; i > 0; i--) {
		int bit = ffs(mask) - 1;

		if (bit < 0)
			return 0;

		mask &= ~BIT(bit);
		out |= BIT(bit);
	}

	return out;
}

static unsigned int find_set_bits_mask_reverse_order(unsigned int mask, size_t count)
{
	unsigned int out = 0;
	int i;

	for (i = count; i > 0; i--) {
		int bit = fls(mask) - 1;

		if (bit < 0)
			return 0;

		mask &= ~BIT(bit);
		out |= BIT(bit);
	}

	return out;
}

static unsigned int exynos_drm_crtc_get_win_cnt(struct drm_crtc_state *crtc_state)
{
	unsigned int num_planes;
	const struct exynos_drm_crtc *exynos_crtc = to_exynos_crtc(crtc_state->crtc);
	const struct exynos_drm_crtc_state *exynos_crtc_state = to_exynos_crtc_state(crtc_state);

	if (!crtc_state->active)
		return 0;

	num_planes = hweight32(crtc_state->plane_mask & ~exynos_crtc->rcd_plane_mask);
	if (exynos_crtc_state->need_colormap)
		num_planes = 1;

	return num_planes;
}

static void
exynos_drm_crtc_hiber_trig_reset(struct drm_device *dev, struct drm_atomic_state *state)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *old_crtc_state, *new_crtc_state;
	int i;

	for_each_oldnew_crtc_in_state(state, crtc, old_crtc_state, new_crtc_state, i) {
		struct exynos_drm_crtc *exynos_crtc = to_exynos_crtc(crtc);

		hibernation_trig_reset(exynos_crtc->hibernation);
	}
}

static int
exynos_atomic_check_windows(struct drm_device *dev, struct drm_atomic_state *state)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *old_crtc_state, *new_crtc_state;
	unsigned int win_mask;
	int i;

	for_each_oldnew_crtc_in_state(state, crtc, old_crtc_state, new_crtc_state, i) {
		struct exynos_drm_crtc_state *new_exynos_crtc_state;
		struct exynos_drm_crtc_state *old_exynos_crtc_state;
		unsigned int old_win_cnt, new_win_cnt;

		new_exynos_crtc_state = to_exynos_crtc_state(new_crtc_state);
		old_exynos_crtc_state = to_exynos_crtc_state(old_crtc_state);

		old_win_cnt = old_crtc_state->active ? hweight32(old_exynos_crtc_state->reserved_win_mask) : 0;
		new_win_cnt = exynos_drm_crtc_get_win_cnt(new_crtc_state);

		if (old_win_cnt == new_win_cnt)
			continue;

		dpu_debug(dev, "%s: win cnt changed: %d -> %d\n", crtc->name, old_win_cnt, new_win_cnt);

		if (old_win_cnt > new_win_cnt) {
			const unsigned int curr_win_mask = new_exynos_crtc_state->reserved_win_mask;

			if (new_win_cnt) {
				if (crtc->index == 2) {
					win_mask = find_set_bits_mask(curr_win_mask,
							old_win_cnt - new_win_cnt);
				} else {
					win_mask = find_set_bits_mask_reverse_order(curr_win_mask,
							old_win_cnt - new_win_cnt);
				}
			} else /* freeing all windows */
				win_mask = curr_win_mask;

			WARN(!win_mask, "%s: invalid reserved mask (0x%x) for win_cnt (%d->%d)",
					crtc->name, curr_win_mask, old_win_cnt, new_win_cnt);

			new_exynos_crtc_state->freed_win_mask |= win_mask;
			new_exynos_crtc_state->reserved_win_mask &= ~win_mask;
		} else {
			struct exynos_drm_private *priv = dev->dev_private;
			mutex_lock(&priv->lock);
			if (crtc->index == 2) {
				win_mask = find_set_bits_mask_reverse_order(priv->available_win_mask,
						new_win_cnt - old_win_cnt);
			} else {
				win_mask = find_set_bits_mask(priv->available_win_mask,
						new_win_cnt - old_win_cnt);
			}
			if (!win_mask) {
				dpu_warn(dev, "%s: No windows available for req win cnt=%d->%d (0x%x)\n",
						crtc->name, old_win_cnt, new_win_cnt,
						priv->available_win_mask);
				mutex_unlock(&priv->lock);
				return -ENOENT;
			}
			dpu_debug(dev, "%s: current win_mask=0x%x new=0x%x avail=0x%x\n", crtc->name,
					new_exynos_crtc_state->reserved_win_mask, win_mask,
					priv->available_win_mask);

			priv->available_win_mask &= ~win_mask;
			new_exynos_crtc_state->reserved_win_mask |= win_mask;
			mutex_unlock(&priv->lock);
		}
	}

	for_each_new_crtc_in_state(state, crtc, new_crtc_state, i) {
		struct exynos_drm_crtc_state *new_exynos_crtc_state =
			to_exynos_crtc_state(new_crtc_state);
		const unsigned long reserved_win_mask =
			new_exynos_crtc_state->reserved_win_mask;
		unsigned long visible_zpos = 0;
		struct drm_plane *plane;
		const struct drm_plane_state *plane_state;
		unsigned int pmask, bit, win_cnt;

		new_exynos_crtc_state->visible_win_mask = 0;

		/* TODO: move to check display config */
		if (!new_exynos_crtc_state->reserved_win_mask)
			new_exynos_crtc_state->skip_frameupdate = true;

		if (!new_crtc_state->plane_mask)
			continue;

		drm_atomic_crtc_state_for_each_plane_state(plane, plane_state,
				new_crtc_state)
			if (plane_state->visible)
				visible_zpos |= BIT(plane_state->normalized_zpos);

		pmask = 1;
		win_cnt = get_plane_num(dev);
		for_each_set_bit(bit, &reserved_win_mask, win_cnt) {
			if (pmask & visible_zpos)
				new_exynos_crtc_state->visible_win_mask |= BIT(bit);
			pmask <<= 1;
		}
		dpu_debug(dev, "visible_win_mask(0x%x)\n",
				new_exynos_crtc_state->visible_win_mask);
	}

	return 0;
}

static void exynos_atomic_prepare_partial_update(struct drm_atomic_state *state)
{
	struct drm_crtc *crtc;
	struct exynos_drm_crtc *exynos_crtc;
	struct drm_crtc_state *old_crtc_state, *new_crtc_state;
	struct exynos_drm_crtc_state *old_exynos_crtc_state, *new_exynos_crtc_state;
	struct exynos_partial *partial;
	int i;

	for_each_oldnew_crtc_in_state(state, crtc, old_crtc_state, new_crtc_state, i) {
		exynos_crtc = to_exynos_crtc(crtc);
		partial = exynos_crtc->partial;

		if (!new_crtc_state->active || !partial)
			continue;

		new_exynos_crtc_state = to_exynos_crtc_state(new_crtc_state);
		old_exynos_crtc_state = to_exynos_crtc_state(old_crtc_state);

		if (drm_atomic_crtc_needs_modeset(new_crtc_state) ||
				(new_exynos_crtc_state->seamless_modeset
				& SEAMLESS_MODESET_MRES))
			exynos_partial_initialize(partial, new_crtc_state);

		exynos_partial_prepare(partial, old_exynos_crtc_state,
				new_exynos_crtc_state);
	}
}

static int exynos_atomic_add_affected_objects(struct drm_device *dev,
					       struct drm_atomic_state *state)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *new_crtc_state;
	struct exynos_drm_crtc_state *new_exynos_crtc_state;
	struct drm_connector *conn;
	struct drm_connector_state *new_conn_state;
	int i, ret = 0;

	for_each_new_crtc_in_state(state, crtc, new_crtc_state, i) {
		if (new_crtc_state->active) {
			ret = drm_atomic_add_affected_planes(state, crtc);
			if (ret)
				return ret;
		}

		conn = crtc_get_conn(new_crtc_state, DRM_MODE_CONNECTOR_WRITEBACK);
		if (conn) {
			new_conn_state = drm_atomic_get_connector_state(state, conn);
			if (IS_ERR(new_conn_state))
				return PTR_ERR(new_conn_state);
		}

		new_exynos_crtc_state = to_exynos_crtc_state(new_crtc_state);
		if (!new_exynos_crtc_state->out_fence.ptr)
			continue;

		ret = drm_atomic_add_affected_connectors(state, crtc);
		if (ret)
			return ret;
	}

	return ret;
}

static int exynos_drm_atomic_zpos_cmp(const void *a, const void *b)
{
	const struct drm_plane_state *sa = *(struct drm_plane_state **)a;
	const struct drm_plane_state *sb = *(struct drm_plane_state **)b;
	const struct exynos_drm_plane_state *esa = to_exynos_plane_state(sa);
	const struct exynos_drm_plane_state *esb = to_exynos_plane_state(sb);
	const struct drm_crtc_state *csa = sa->crtc->state;
	const struct drm_crtc_state *csb = sb->crtc->state;
	int position_a = DPP_SPLIT_NONE, position_b = DPP_SPLIT_NONE;

	if (esa->split) {
		const struct exynos_split *split_a = (struct exynos_split *)esa->split->data;
		position_a = split_a->position;
	}
	if (esb->split) {
		const struct exynos_split *split_b = (struct exynos_split *)esb->split->data;
		position_b = split_b->position;
	}
	if (position_a == DPP_SPLIT_NONE){
		if(sa->crtc_x >= csa->mode.hdisplay / 2)
			position_a = DPP_SPLIT_RIGHT;
		else
			position_a = DPP_SPLIT_LEFT;
	}

	if (position_b == DPP_SPLIT_NONE){
		if(sb->crtc_x >= csb->mode.hdisplay / 2)
			position_b = DPP_SPLIT_RIGHT;
		else
			position_b = DPP_SPLIT_LEFT;
	}

	if (position_a != position_b)
		return position_a - position_b;

	if (sa->zpos != sb->zpos)
		return sa->zpos - sb->zpos;
	else
		return sa->plane->base.id - sb->plane->base.id;
}

static int exynos_drm_atomic_reorder_zpos(struct drm_atomic_state *state,
					  struct drm_crtc *crtc,
					  struct drm_crtc_state *crtc_state)
{
	struct drm_device *dev = crtc->dev;
	int total_planes = dev->mode_config.num_total_plane;
	struct drm_plane_state **states;
	struct drm_plane *plane;
	int i, n = 0;
	int ret = 0;

	states = kmalloc_array(total_planes, sizeof(*states), GFP_KERNEL);
	if (!states)
		return -ENOMEM;

	drm_for_each_plane_mask(plane, dev, crtc_state->plane_mask) {
		struct drm_plane_state *plane_state =
			drm_atomic_get_new_plane_state(state, plane);
		if (IS_ERR(plane_state)) {
			ret = PTR_ERR(plane_state);
			goto done;
		}
		states[n++] = plane_state;
	}

	sort(states, n, sizeof(*states), exynos_drm_atomic_zpos_cmp, NULL);

	for (i = 0; i < n; i++) {
		plane = states[i]->plane;
		states[i]->normalized_zpos = i;
		dpu_debug(dev, "[PLANE:%d:%s] normalized zpos value %d\n",
				 plane->base.id, plane->name, i);
	}
	crtc_state->zpos_changed = true;

done:
	kfree(states);
	return ret;
}

static int exynos_drm_atomic_check_zpos(struct drm_device *dev,
					struct drm_atomic_state *state)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *old_crtc_state, *new_crtc_state;
	int i, ret = 0;

	/*When connected 8K monitor and mouse,used plane is 1 3 5,the plane 5 usually used as cursor layer,
	the plane_mask == 0x2a,when mouse moved between left and right side, need reorder zpos*/
	for_each_oldnew_crtc_in_state(state, crtc, old_crtc_state, new_crtc_state, i) {
		if ((crtc->index != 2) || !is_dual_blender_by_mode(&new_crtc_state->mode))
			continue;

		ret = exynos_drm_atomic_reorder_zpos(state, crtc, new_crtc_state);
		if (ret)
			return ret;
	}

	return 0;
}

static int exynos_drm_atomic_normalize_zpos(struct drm_device *dev,
					    struct drm_atomic_state *state)
{
	int ret;

	ret = drm_atomic_normalize_zpos(dev, state);
	if (ret)
		return ret;
	ret = exynos_drm_atomic_check_zpos(dev, state);

	return ret;
}

#if IS_ENABLED(CONFIG_DRM_MCD_COMMON)
int exynos_drm_check_frame_skip(struct drm_atomic_state *state)
{
	int i;
	struct drm_crtc *crtc;
	struct exynos_drm_crtc *exynos_crtc;
	struct drm_crtc_state *old_crtc_state, *new_crtc_state;

	for_each_oldnew_crtc_in_state(state, crtc, old_crtc_state, new_crtc_state, i) {
		exynos_crtc = to_exynos_crtc(crtc);
		if (mcd_drm_check_commit_retry(exynos_crtc, __func__)) {
			usleep_range(16600, 16700);
			return -EAGAIN;
		}
	}

	return 0;
}
#endif

static int exynos_atomic_check(struct drm_device *dev, struct drm_atomic_state *state)
{
	int ret;

	DPU_SLICE(__func__);

	ret = exynos_atomic_add_affected_objects(dev, state);
	if (ret)
		return ret;

	ret = exynos_drm_atomic_check_tui(state);
	if (ret)
		return ret;

	ret = drm_atomic_helper_check_modeset(dev, state);
	if (ret)
		return ret;

	exynos_atomic_prepare_partial_update(state);

#if IS_ENABLED(CONFIG_DRM_MCD_COMMON)
	ret = exynos_drm_check_frame_skip(state);
	if (ret)
		return ret;
#endif

	ret = exynos_drm_atomic_normalize_zpos(dev, state);
	if (ret)
		return ret;

	ret = drm_atomic_helper_check_planes(dev, state);
	if (ret)
		return ret;

	ret = exynos_atomic_check_windows(dev, state);
	if (ret)
		return ret;

	drm_self_refresh_helper_alter_state(state);

	return 0;
}

static struct
drm_private_state *exynos_atomic_duplicate_priv_state(struct drm_private_obj *obj)
{
	const struct exynos_drm_priv_state *exynos_priv_state =
					to_exynos_priv_state(obj->state);
	struct exynos_drm_priv_state *copy;

	copy = kmemdup(exynos_priv_state, sizeof(*exynos_priv_state), GFP_KERNEL);
	if (!copy)
		return NULL;

	__drm_atomic_helper_private_obj_duplicate_state(obj, &copy->base);

	return &copy->base;
}

static void exynos_atomic_destroy_priv_state(struct drm_private_obj *obj,
		struct drm_private_state *state)
{
	struct exynos_drm_priv_state *priv_state = to_exynos_priv_state(state);

	kfree(priv_state);
}

static const struct drm_private_state_funcs exynos_priv_state_funcs = {
	.atomic_duplicate_state = exynos_atomic_duplicate_priv_state,
	.atomic_destroy_state = exynos_atomic_destroy_priv_state,
};

static bool check_recovery_state(const struct drm_crtc* crtc)
{
	struct exynos_drm_crtc *exynos_crtc = to_exynos_crtc(crtc);

	if (exynos_crtc->ops->is_recovering &&
			exynos_crtc->ops->is_recovering(exynos_crtc))
		return true;

	return false;
}

static void commit_tail(struct drm_atomic_state *old_state)
{
	struct drm_device *dev = old_state->dev;
	const struct drm_mode_config_helper_funcs *funcs;
	const struct drm_crtc *crtc;
	bool recovery = false;
	int i;

	funcs = dev->mode_config.helper_private;

	for_each_crtc_in_state(old_state, crtc, i) {
		struct exynos_drm_crtc *exynos_crtc = to_exynos_crtc(crtc);

		exynos_drm_profiler_update_ems_fence_cnt(exynos_crtc);
		recovery = check_recovery_state(crtc);
	}

	if (unlikely(recovery))
		dpu_info(dev, "recovery, skip for all preceding commits\n");
	else
		drm_atomic_helper_wait_for_dependencies(old_state);

	if (funcs && funcs->atomic_commit_tail)
		funcs->atomic_commit_tail(old_state);
	else
		drm_atomic_helper_commit_tail(old_state);

	drm_atomic_helper_commit_cleanup_done(old_state);

	drm_atomic_state_put(old_state);
}

static void commit_kthread_work(struct kthread_work *work)
{
	struct exynos_drm_crtc_state *new_exynos_crtc_state =
		container_of(work, struct exynos_drm_crtc_state, commit_work);
	struct drm_atomic_state *old_state = new_exynos_crtc_state->old_state;

	commit_tail(old_state);
}

static void commit_work(struct work_struct *work)
{
	struct drm_atomic_state *old_state =
		container_of(work, struct drm_atomic_state, commit_work);

	commit_tail(old_state);
}

static void exynos_atomic_queue_work(struct drm_atomic_state *old_state)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *new_crtc_state;
	int i;

	/*
	 * our driver don't support multiple display update with same commit
	 * but if need, consider to split work per display
	 */
	for_each_new_crtc_in_state(old_state, crtc, new_crtc_state, i) {
		struct exynos_drm_crtc *exynos_crtc = to_exynos_crtc(crtc);
		struct exynos_drm_crtc_state *new_exynos_crtc_state =
			to_exynos_crtc_state(new_crtc_state);

		new_exynos_crtc_state->old_state = old_state;
		kthread_init_work(&new_exynos_crtc_state->commit_work,
				commit_kthread_work);
		kthread_queue_work(&exynos_crtc->worker,
				&new_exynos_crtc_state->commit_work);
		return;
	}

	/* fallback to regular commit work if we get here (no crtcs in commit state) */
	INIT_WORK(&old_state->commit_work, commit_work);
	queue_work(system_highpri_wq, &old_state->commit_work);
}

static void __release_windows(struct drm_device *dev, unsigned int win_mask)
{
	struct exynos_drm_private *priv;

	if (!win_mask)
		return;

	priv = dev->dev_private;
	mutex_lock(&priv->lock);
	priv->available_win_mask |= win_mask;
	mutex_unlock(&priv->lock);
}

static void exynos_drm_clear_failed_commit(struct drm_atomic_state *state)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *old_crtc_state, *new_crtc_state;
	struct exynos_drm_crtc_state *old_exynos_crtc_state, *new_exynos_crtc_state;
	unsigned int win_mask;
	int i;

	/* Only the newly allocated window resources are freed in the failed commit. */
	for_each_oldnew_crtc_in_state(state, crtc, old_crtc_state, new_crtc_state, i) {
		new_exynos_crtc_state = to_exynos_crtc_state(new_crtc_state);
		old_exynos_crtc_state = to_exynos_crtc_state(old_crtc_state);

		win_mask = new_exynos_crtc_state->reserved_win_mask &
			(~old_exynos_crtc_state->reserved_win_mask);
		if (!win_mask)
			continue;

		__release_windows(state->dev, win_mask);
	}

	/* Clear the out_fence_fd in the failed commit. */
	for_each_new_crtc_in_state(state, crtc, new_crtc_state, i)
		exynos_out_fence_clear(new_crtc_state);
}

static int stall_checks(struct drm_crtc *crtc, bool nonblock)
{
	struct drm_crtc_commit *commit, *stall_commit = NULL;
	bool completed = true;
	int i;
	long ret = 0;

	spin_lock(&crtc->commit_lock);
	i = 0;
	list_for_each_entry(commit, &crtc->commit_list, commit_entry) {
		if (i == 0) {
			completed = try_wait_for_completion(&commit->flip_done);
			/*
			 * Userspace is not allowed to get ahead of the previous
			 * commit with nonblocking ones.
			 */
			if (!completed && nonblock) {
				spin_unlock(&crtc->commit_lock);
				dpu_err(crtc->dev,
					       "[CRTC:%d:%s] busy with a previous commit\n",
					       crtc->base.id, crtc->name);

				return -EBUSY;
			}
		} else if (i == 1) {
			stall_commit = drm_crtc_commit_get(commit);
			break;
		}

		i++;
	}
	spin_unlock(&crtc->commit_lock);

	if (!stall_commit)
		return 0;

	/* We don't want to let commits get ahead of cleanup work too much,
	 * stalling on 2nd previous commit means triple-buffer won't ever stall.
	 */
	ret = wait_for_completion_interruptible_timeout(&stall_commit->cleanup_done,
							10*HZ);
	if (ret == 0)
		dpu_err(crtc->dev, "[CRTC:%d:%s] cleanup_done timed out\n",
			crtc->base.id, crtc->name);

	drm_crtc_commit_put(stall_commit);

	return ret < 0 ? ret : 0;
}

static void release_crtc_commit(struct completion *completion)
{
	struct drm_crtc_commit *commit = container_of(completion,
						      typeof(*commit),
						      flip_done);

	drm_crtc_commit_put(commit);
}

static void init_commit(struct drm_crtc_commit *commit, struct drm_crtc *crtc)
{
	init_completion(&commit->flip_done);
	init_completion(&commit->hw_done);
	init_completion(&commit->cleanup_done);
	INIT_LIST_HEAD(&commit->commit_entry);
	kref_init(&commit->ref);
	commit->crtc = crtc;
}

static struct drm_crtc_commit *
crtc_or_fake_commit(struct drm_atomic_state *state, struct drm_crtc *crtc)
{
	if (crtc) {
		struct drm_crtc_state *new_crtc_state;

		new_crtc_state = drm_atomic_get_new_crtc_state(state, crtc);

		return new_crtc_state->commit;
	}

	if (!state->fake_commit) {
		state->fake_commit = kzalloc(sizeof(*state->fake_commit), GFP_KERNEL);
		if (!state->fake_commit)
			return NULL;

		init_commit(state->fake_commit, NULL);
	}

	return state->fake_commit;
}

static int exynos_atomic_commit_setup(struct drm_atomic_state *state, bool nonblock)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *old_crtc_state, *new_crtc_state;
	struct drm_connector *conn;
	struct drm_connector_state *old_conn_state, *new_conn_state;
	struct drm_plane *plane;
	struct drm_plane_state *old_plane_state, *new_plane_state;
	struct drm_crtc_commit *commit;
	struct exynos_drm_crtc_state *new_exynos_crtc_state;
	int i, ret;

	for_each_oldnew_crtc_in_state(state, crtc, old_crtc_state, new_crtc_state, i) {
		commit = kzalloc(sizeof(*commit), GFP_KERNEL);
		if (!commit)
			return -ENOMEM;

		init_commit(commit, crtc);

		new_crtc_state->commit = commit;

		ret = stall_checks(crtc, nonblock);
		if (ret)
			return ret;

		new_exynos_crtc_state = to_exynos_crtc_state(new_crtc_state);
		if (!old_crtc_state->active && !new_crtc_state->active &&
				!new_exynos_crtc_state->out_fence.ptr) {
			complete_all(&commit->flip_done);
			continue;
		}

		/* Legacy cursor updates are fully unsynced. */
		if (state->legacy_cursor_update) {
			complete_all(&commit->flip_done);
			continue;
		}

		if (!new_crtc_state->event) {
			commit->event = kzalloc(sizeof(*commit->event),
						GFP_KERNEL);
			if (!commit->event)
				return -ENOMEM;

			new_crtc_state->event = commit->event;
		}

		new_crtc_state->event->base.completion = &commit->flip_done;
		new_crtc_state->event->base.completion_release = release_crtc_commit;
		drm_crtc_commit_get(commit);

		commit->abort_completion = true;

		state->crtcs[i].commit = commit;
		drm_crtc_commit_get(commit);

		if (exynos_out_fence_setup(new_crtc_state))
			return -EINVAL;
	}

	for_each_oldnew_connector_in_state(state, conn, old_conn_state, new_conn_state, i) {
		/*
		 * Userspace is not allowed to get ahead of the previous
		 * commit with nonblocking ones.
		 */
		if (nonblock && old_conn_state->commit &&
		    !try_wait_for_completion(&old_conn_state->commit->flip_done)) {
			dpu_err(conn->dev,
				       "[CONNECTOR:%d:%s] busy with a previous commit\n",
				       conn->base.id, conn->name);

			return -EBUSY;
		}

		/* Always track connectors explicitly for e.g. link retraining. */
		commit = crtc_or_fake_commit(state, new_conn_state->crtc ?: old_conn_state->crtc);
		if (!commit)
			return -ENOMEM;

		new_conn_state->commit = drm_crtc_commit_get(commit);
	}

	for_each_oldnew_plane_in_state(state, plane, old_plane_state, new_plane_state, i) {
		/*
		 * Userspace is not allowed to get ahead of the previous
		 * commit with nonblocking ones.
		 */
		if (nonblock && old_plane_state->commit &&
		    !try_wait_for_completion(&old_plane_state->commit->flip_done)) {
			dpu_err(plane->dev,
				       "[PLANE:%d:%s] busy with a previous commit\n",
				       plane->base.id, plane->name);

			return -EBUSY;
		}

		/* Always track planes explicitly for async pageflip support. */
		commit = crtc_or_fake_commit(state, new_plane_state->crtc ?: old_plane_state->crtc);
		if (!commit)
			return -ENOMEM;

		new_plane_state->commit = drm_crtc_commit_get(commit);
	}

	return 0;
}

static void exynos_atomic_block_self_commit(struct drm_atomic_state *state)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *new_crtc_state;
	struct exynos_drm_crtc *exynos_crtc;
	int i;

	for_each_new_crtc_in_state(state, crtc,	new_crtc_state, i) {
		exynos_crtc = to_exynos_crtc(crtc);
		hibernation_block(exynos_crtc->hibernation);
		vmc_still_block(exynos_crtc->vmc, true);
	}
}

static void exynos_atomic_unblock_self_commit(struct drm_atomic_state *old_state)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *new_crtc_state;
	struct exynos_drm_crtc *exynos_crtc;
	int i;

	for_each_new_crtc_in_state(old_state, crtc, new_crtc_state, i) {
		exynos_crtc = to_exynos_crtc(crtc);
		hibernation_unblock(exynos_crtc->hibernation);
		vmc_still_unblock(exynos_crtc->vmc);
	}
}

static void exynos_atomic_logging_event(struct drm_device *dev,
                                        struct drm_atomic_state *state)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *new_crtc_state;
	struct drm_plane *plane;
	const struct drm_plane_state *new_plane_state;
	struct drm_connector *conn;
	const struct drm_connector_state *new_conn_state;
	struct exynos_drm_crtc *exynos_crtc;
	int i;

	for_each_new_crtc_in_state(state, crtc,	new_crtc_state, i) {
		exynos_crtc = to_exynos_crtc(crtc);
		dpu_debug(dev, "[CRTC-%d] new "STATE_FMT"\n", drm_crtc_index(crtc),
				STATE_ARG(new_crtc_state));

		DPU_EVENT_LOG("ATOMIC_COMMIT", exynos_crtc, EVENT_FLAG_LONG,
				dpu_crtc_state_to_string, new_crtc_state);
	}

	for_each_new_plane_in_state(state, plane, new_plane_state, i) {
		if (!new_plane_state->crtc || !new_plane_state->fb)
			continue;
		new_crtc_state = drm_atomic_get_new_crtc_state(state, new_plane_state->crtc);
		if (!new_crtc_state->active)
			continue;
		exynos_crtc = to_exynos_crtc(new_plane_state->crtc);
		DPU_EVENT_LOG("", exynos_crtc, EVENT_FLAG_LONG,
				dpu_plane_state_to_string, new_plane_state);
	}

	for_each_new_connector_in_state(state, conn, new_conn_state, i) {
		if (!new_conn_state->crtc || !wb_check_job(new_conn_state))
			continue;
		new_crtc_state = drm_atomic_get_new_crtc_state(state, new_conn_state->crtc);
		if (!new_crtc_state->active)
			continue;

		exynos_crtc = to_exynos_crtc(new_conn_state->crtc);
		DPU_EVENT_LOG("", exynos_crtc, EVENT_FLAG_LONG,
				dpu_conn_state_to_string, new_conn_state);
	}
}

static int exynos_atomic_stall_hw_done(struct drm_atomic_state *state)
{
	struct drm_connector *connector;
	struct drm_connector_state *old_conn_state;
	struct drm_crtc *crtc;
	struct drm_crtc_state *old_crtc_state;
	struct drm_plane *plane;
	struct drm_plane_state *old_plane_state;
	struct drm_crtc_commit *commit;
	int i, ret;

	/*
	 * We have to stall for hw_done here before
	 * drm_atomic_helper_wait_for_dependencies() because flip
	 * depth > 1 is not yet supported by all drivers. As long as
	 * obj->state is directly dereferenced anywhere in the drivers
	 * atomic_commit_tail function, then it's unsafe to swap state
	 * before drm_atomic_helper_commit_hw_done() is called.
	 */
	for_each_old_crtc_in_state(state, crtc, old_crtc_state, i) {
		commit = old_crtc_state->commit;

		if (!commit)
			continue;

		ret = wait_for_completion_interruptible(&commit->hw_done);
		if (ret)
			return ret;
	}

	for_each_old_connector_in_state(state, connector, old_conn_state, i) {
		commit = old_conn_state->commit;

		if (!commit)
			continue;

		ret = wait_for_completion_interruptible(&commit->hw_done);
		if (ret)
			return ret;
	}

	for_each_old_plane_in_state(state, plane, old_plane_state, i) {
		commit = old_plane_state->commit;

		if (!commit)
			continue;

		ret = wait_for_completion_interruptible(&commit->hw_done);
		if (ret)
			return ret;
	}

	return 0;
}

static int exynos_atomic_commit(struct drm_device *dev,
				struct drm_atomic_state *state,
				bool nonblock)
{
	int ret;

	DPU_SLICE(__func__);
#if IS_ENABLED(CONFIG_EXYNOS_DRM_BUFFER_SANITY_CHECK)
	nonblock = false;
#endif
	exynos_atomic_logging_event(dev, state);
	ret = exynos_atomic_commit_setup(state, nonblock);
	if (ret)
		goto err;

	ret = drm_atomic_helper_prepare_planes(dev, state);
	if (ret)
		goto err;

	ret = exynos_atomic_stall_hw_done(state);
	if (ret)
		goto err;

	exynos_atomic_block_self_commit(state);
	/*
	 * This is the point of no return - everything below never fails except
	 * when the hw goes bonghits. Which means we can commit the new state on
	 * the software side now.
	 */
	ret = drm_atomic_helper_swap_state(state, false);
	if (ret) {
		exynos_atomic_unblock_self_commit(state);
		drm_atomic_helper_cleanup_planes(dev, state);
		goto err;
	}

	/*
	 * Everything below can be run asynchronously without the need to grab
	 * any modeset locks at all under one condition: It must be guaranteed
	 * that the asynchronous work has either been cancelled (if the driver
	 * supports it, which at least requires that the framebuffers get
	 * cleaned up with drm_atomic_helper_cleanup_planes()) or completed
	 * before the new state gets committed on the software side with
	 * drm_atomic_helper_swap_state().
	 *
	 * This scheme allows new atomic state updates to be prepared and
	 * checked in parallel to the asynchronous completion of the previous
	 * update. Which is important since compositors need to figure out the
	 * composition of the next frame right after having submitted the
	 * current layout.
	 *
	 * NOTE: Commit work has multiple phases, first hardware commit, then
	 * cleanup. We want them to overlap, hence need system_unbound_wq to
	 * make sure work items don't artificially stall on each another.
	 */

	drm_atomic_state_get(state);
	if (nonblock)
		exynos_atomic_queue_work(state);
	else
		commit_tail(state);

	/* the exynos_out_fence_fd can be install only when the commit is successful */
	exynos_out_fence_install_fds(state, !ret);
err:
	if (ret)
		exynos_drm_clear_failed_commit(state);

	return ret;
}

static void crtc_state_to_bts_config(struct drm_device *dev,
                                     struct exynos_drm_crtc *exynos_crtc,
				     const struct drm_crtc_state *crtc_state)
{
	struct exynos_drm_crtc_state *exynos_crtc_state = to_exynos_crtc_state(crtc_state);
	const struct drm_display_mode *mode = &crtc_state->adjusted_mode;
	struct dpu_bts *bts = exynos_crtc->bts;
	struct dpu_bts_win_config *win_config;
	struct videomode vm;
	const size_t max_planes = get_plane_num(dev);
	const size_t num_planes = hweight32(crtc_state->plane_mask & ~exynos_crtc->rcd_plane_mask);
	int num_rcd = exynos_crtc_state->rcd_enabled ? 1 : 0;
	int i;

	if (exynos_crtc_state->exynos_mode.bts_fps)
		bts->fps = exynos_crtc_state->exynos_mode.bts_fps;
	else
		bts->fps = drm_mode_vrefresh(&crtc_state->adjusted_mode);

	drm_display_mode_to_videomode(&crtc_state->adjusted_mode, &vm);
	bts->vbp = vm.vback_porch;
	bts->vfp = vm.vfront_porch;
	bts->vsa = vm.vsync_len;

	bts->image_height = mode->vdisplay;
	bts->image_width = mode->hdisplay;
	if (exynos_crtc_state->dsr_state == EXYNOS_DSR_REFRESH)
		bts->image_width /= 3;

	if (crtc_state->planes_changed) {
		for (i = num_planes; i < max_planes - num_rcd; i++) {
			win_config = &bts->win_config[i];
			win_config->state = DPU_WIN_STATE_DISABLED;
		}
	}
}

static void plane_state_to_bts_config(struct drm_device *dev,
                                      struct dpu_bts_win_config *win_config,
                                      const struct drm_plane_state *plane_state)
{
	const struct drm_framebuffer *fb = plane_state->fb;
	unsigned int simplified_rot;
	struct exynos_drm_plane_state *exynos_state =
				to_exynos_plane_state(plane_state);

	win_config->src_x = plane_state->src.x1 >> 16;
	win_config->src_y = plane_state->src.y1 >> 16;
	win_config->src_w = drm_rect_width(&plane_state->src) >> 16;
	win_config->src_h = drm_rect_height(&plane_state->src) >> 16;
	win_config->src_f_w = fb->width;
	win_config->src_f_h = fb->width;

	win_config->dst_x = plane_state->dst.x1;
	win_config->dst_y = plane_state->dst.y1;
	win_config->dst_w = drm_rect_width(&plane_state->dst);
	win_config->dst_h = drm_rect_height(&plane_state->dst);

	win_config->mod = fb->modifier;
	if (has_all_bits(DRM_FORMAT_MOD_SAMSUNG_SAJC(0, 0, 0), fb->modifier) ||
		has_all_bits(DRM_FORMAT_MOD_ARM_AFBC(0), fb->modifier) ||
		has_all_bits(DRM_FORMAT_MOD_SAMSUNG_SBWC(SBWC_MOD_LOSSLESS, 0, 0),
				fb->modifier) ||
		has_all_bits(DRM_FORMAT_MOD_SAMSUNG_SBWC(SBWC_MOD_LOSSY, 0, 0),
				fb->modifier))
		win_config->is_comp = true;
	else
		win_config->is_comp = false;

	if (exynos_drm_fb_is_colormap(fb))
		win_config->state = DPU_WIN_STATE_COLOR;
	else
		win_config->state = DPU_WIN_STATE_BUFFER;

	win_config->format = fb->format->format;
	win_config->dpp_ch = plane_state->plane->index;

	simplified_rot = drm_rotation_simplify(plane_state->rotation,
			DRM_MODE_ROTATE_0 | DRM_MODE_ROTATE_90 |
			DRM_MODE_REFLECT_X | DRM_MODE_REFLECT_Y);
	win_config->is_rot = false;
	if (simplified_rot & DRM_MODE_ROTATE_90)
		win_config->is_rot = true;
	win_config->is_flip = false;
	if (simplified_rot & (DRM_MODE_REFLECT_X | DRM_MODE_REFLECT_Y))
		win_config->is_flip = true;
	win_config->is_hdr = exynos_state->hdr_en;

	dpu_debug(dev, "src[%d %d %d %d], dst[%d %d %d %d]\n",
			win_config->src_x, win_config->src_y,
			win_config->src_w, win_config->src_h,
			win_config->dst_x, win_config->dst_y,
			win_config->dst_w, win_config->dst_h);
	dpu_debug(dev, "rot[%d] afbc[%d] format[%d] ch[%d] zpos[%d] hdr[%d]\n",
			win_config->is_rot, win_config->is_comp,
			win_config->format, win_config->dpp_ch,
			plane_state->normalized_zpos,
			win_config->is_hdr);
	dpu_debug(dev, "alpha[%d] blend mode[%d]\n",
			plane_state->alpha, plane_state->pixel_blend_mode);
	dpu_debug(dev, "simplified rot[0x%x]\n", simplified_rot);
}

static void conn_state_to_bts_config(struct drm_device *dev,
                                     struct dpu_bts_win_config *win_config,
                                     const struct drm_connector_state *conn_state)
{
	const struct writeback_device *wb = conn_to_wb_dev(conn_state->connector);
	const struct drm_framebuffer *fb = conn_state->writeback_job->fb;

	win_config->src_x = 0;
	win_config->src_y = 0;
	win_config->src_w = fb->width;
	win_config->src_h = fb->height;
	win_config->dst_x = 0;
	win_config->dst_y = 0;
	win_config->dst_w = fb->width;
	win_config->dst_h = fb->height;

	win_config->mod = fb->modifier;
	win_config->is_comp = false;
	win_config->state = DPU_WIN_STATE_BUFFER;
	win_config->format = fb->format->format;
	win_config->dpp_ch = wb->id;
	win_config->is_rot = false;

	dpu_debug(dev, "src[%d %d %d %d], dst[%d %d %d %d]\n",
			win_config->src_x, win_config->src_y,
			win_config->src_w, win_config->src_h,
			win_config->dst_x, win_config->dst_y,
			win_config->dst_w, win_config->dst_h);
	dpu_debug(dev, "rot[%d] afbc[%d] format[%d] ch[%d]\n",
			win_config->is_rot, win_config->is_comp,
			win_config->format, win_config->dpp_ch);
}

static void exynos_atomic_bts_pre_update(struct drm_device *dev,
					 struct drm_atomic_state *old_state)
{
	struct exynos_drm_crtc *exynos_crtc;
	struct drm_crtc *crtc;
	const struct drm_crtc_state *new_crtc_state;
	struct drm_plane *plane;
	const struct drm_plane_state *old_plane_state, *new_plane_state;
	struct drm_connector *conn;
	const struct drm_connector_state *old_conn_state, *new_conn_state;
	struct dpu_bts_win_config *win_config;
	int i;

	if (!IS_ENABLED(CONFIG_EXYNOS_BTS))
		return;

	DPU_SLICE(__func__);

	for_each_oldnew_connector_in_state(old_state, conn, old_conn_state,
					new_conn_state, i) {
		if (conn->connector_type != DRM_MODE_CONNECTOR_WRITEBACK)
			continue;

		if (wb_check_job(new_conn_state)) {
			exynos_crtc = to_exynos_crtc(new_conn_state->crtc);
			win_config = &exynos_crtc->bts->wb_config;
			conn_state_to_bts_config(dev, win_config, new_conn_state);
		} else {
			if (!old_conn_state->crtc)
				continue;
			exynos_crtc = to_exynos_crtc(old_conn_state->crtc);
			win_config = &exynos_crtc->bts->wb_config;
			win_config->state = DPU_WIN_STATE_DISABLED;
		}
	}

	for_each_oldnew_plane_in_state(old_state, plane, old_plane_state,
				       new_plane_state, i) {
		struct exynos_drm_plane *exynos_plane = to_exynos_plane(plane);
		const int zpos = new_plane_state->normalized_zpos;

		if (exynos_plane->is_rcd)
			continue;

		if (new_plane_state->crtc) {
			exynos_crtc = to_exynos_crtc(new_plane_state->crtc);
			win_config = &exynos_crtc->bts->win_config[zpos];
			plane_state_to_bts_config(dev, win_config, new_plane_state);
		} else if (old_plane_state->crtc) {
			exynos_crtc = to_exynos_crtc(old_plane_state->crtc);
			win_config = &exynos_crtc->bts->win_config[zpos];
		}
	}

	for_each_new_crtc_in_state(old_state, crtc, new_crtc_state, i) {
		struct exynos_drm_crtc *exynos_crtc = to_exynos_crtc(crtc);
		struct exynos_drm_crtc_state *new_exynos_crtc_state =
					to_exynos_crtc_state(new_crtc_state);

		if (!new_crtc_state->active)
			continue;

		if (new_exynos_crtc_state->skip_hw_update) {
			if(!new_crtc_state->self_refresh_active && exynos_crtc->bts->ops->prepare)
				exynos_crtc->bts->ops->prepare(exynos_crtc);
			continue;
		}

		crtc_state_to_bts_config(dev, exynos_crtc, new_crtc_state);

		exynos_crtc->bts->ops->calc_bw(exynos_crtc,
				new_exynos_crtc_state->retain_prev_disp_freq);
		exynos_crtc->bts->ops->update_bw(exynos_crtc, false);
	}
}

static void exynos_atomic_bts_post_update(struct drm_device *dev,
					  struct drm_atomic_state *old_state)
{
	struct exynos_drm_crtc *exynos_crtc;
	struct drm_connector *conn;
	const struct drm_connector_state *new_conn_state;
	struct drm_crtc *crtc;
	const struct drm_crtc_state *new_crtc_state;
	int i;

	if (!IS_ENABLED(CONFIG_EXYNOS_BTS))
		return;

	for_each_new_crtc_in_state(old_state, crtc, new_crtc_state, i) {
		struct exynos_drm_crtc_state *new_exynos_crtc_state =
					to_exynos_crtc_state(new_crtc_state);

		if (new_exynos_crtc_state->skip_hw_update)
			continue;

		exynos_crtc = to_exynos_crtc(crtc);

		if (new_crtc_state->active) {
			exynos_crtc->bts->ops->update_bw(exynos_crtc, true);
			DPU_EVENT_LOG("DECON_CH_OCCUPANCY", exynos_crtc, EVENT_FLAG_LONG,
					 dpu_rsc_ch_to_string, exynos_crtc);
			DPU_EVENT_LOG("DECON_WIN_OCCUPANCY", exynos_crtc, EVENT_FLAG_LONG,
					 dpu_rsc_win_to_string, exynos_crtc);
		}

		if (!new_crtc_state->active && new_crtc_state->active_changed)
			exynos_crtc->bts->ops->release_bw(exynos_crtc);
	}

	for_each_new_connector_in_state(old_state, conn, new_conn_state, i) {
		struct exynos_drm_connector *exynos_conn;
		const struct exynos_drm_connector_funcs *funcs;

		if (conn->connector_type != DRM_MODE_CONNECTOR_DSI)
			continue;

		exynos_conn = to_exynos_connector(conn);
		funcs = exynos_conn->funcs;
		if (funcs && funcs->update_fps_config)
			funcs->update_fps_config(exynos_conn);
	}
}

static bool __needs_wait_vblank(struct drm_crtc *crtc, struct drm_crtc_state *new_crtc_state)
{
	struct exynos_drm_crtc_state *new_exynos_crtc_state;
	struct exynos_drm_crtc *exynos_crtc;

	if (!new_crtc_state->active || new_crtc_state->no_vblank)
		return false;

	new_exynos_crtc_state =	to_exynos_crtc_state(new_crtc_state);
	if (new_exynos_crtc_state->skip_hw_update)
		return false;

	exynos_crtc = to_exynos_crtc(crtc);
	if (exynos_crtc->ops->check_svsync_start)
		if (exynos_crtc->ops->check_svsync_start(exynos_crtc, false))
			return false;

	return drm_crtc_vblank_get(crtc) == 0;
}

#define DEFAULT_TIMEOUT_FPS 60
#define MAX_VBLANK_CNT      12
static ktime_t __get_vblank_timeout(struct drm_crtc_state *crtc_state)
{
	struct exynos_drm_crtc_state *exynos_crtc_state = to_exynos_crtc_state(crtc_state);
	ktime_t interval_ns;

	if (exynos_crtc_state->frame_interval_ns) {
		interval_ns = exynos_crtc_state->frame_interval_ns;
	} else {
		u64 fps;

		fps = drm_mode_vrefresh(&crtc_state->mode) ?: DEFAULT_TIMEOUT_FPS;
		interval_ns = HZ2NS(fps);
	}

	if (IS_ENABLED(CONFIG_BOARD_EMULATOR))
		interval_ns *= 1000;

	return MAX_VBLANK_CNT * interval_ns;
}

static void exynos_atomic_wait_for_vblanks(struct drm_device *dev,
		struct drm_atomic_state *old_state)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *new_crtc_state;
	int i, ret;

	/*
	 * Legacy cursor ioctls are completely unsynced, and userspace
	 * relies on that (by doing tons of cursor updates).
	 */
	if (old_state->legacy_cursor_update)
		return;

	DPU_SLICE(__func__);
	for_each_new_crtc_in_state(old_state, crtc, new_crtc_state, i) {
		ktime_t vblank_timeout_ns, diff_ns, timestamp_s;

		old_state->crtcs[i].last_vblank_count = drm_crtc_vblank_count(crtc);
		if (!__needs_wait_vblank(crtc, new_crtc_state))
			continue;

		vblank_timeout_ns = __get_vblank_timeout(new_crtc_state);

		timestamp_s = ktime_get();
		ret = wait_event_timeout(dev->vblank[i].queue,
				old_state->crtcs[i].last_vblank_count !=
				drm_crtc_vblank_count(crtc),
				nsecs_to_jiffies(vblank_timeout_ns));

		diff_ns = ktime_sub(ktime_get(), timestamp_s);
		if (diff_ns >= (vblank_timeout_ns >> 1))
			pr_warn("[CRTC:%d:%s] vblank wait timed out!!!"
					KTIME_MSEC_FMT"/"KTIME_MSEC_FMT"\n",
				crtc->base.id, crtc->name,
				KTIME_MSEC_ARG(diff_ns), KTIME_MSEC_ARG(vblank_timeout_ns >> 1));

		if (!ret) {
#if defined(CONFIG_EXYNOS_UEVENT_RECOVERY_SOLUTION)
			struct exynos_drm_crtc *exynos_crtc;
#endif

#if IS_ENABLED(CONFIG_DRM_MCD_COMMON)
			/* Code for bypass commit when panel was not connected */
			if (mcd_drm_check_commit_skip(to_exynos_crtc(crtc), __func__)) {
				drm_crtc_handle_vblank(crtc);
			} else {
				DPU_EVENT_LOG("VBLANK_TIMEOUT", to_exynos_crtc(crtc),
						EVENT_FLAG_ERROR, NULL);
				dpu_print_eint_state(crtc);
				dpu_check_panel_status(crtc);
			}
#else
			DPU_EVENT_LOG("VBLANK_TIMEOUT", to_exynos_crtc(crtc),
					EVENT_FLAG_ERROR, NULL);
			dpu_print_eint_state(crtc);
			dpu_check_panel_status(crtc);
#endif

			DPU_EVENT_LOG("VBLANK_TIMEOUT", to_exynos_crtc(crtc),
					EVENT_FLAG_ERROR, NULL);
			dpu_print_eint_state(crtc);
			dpu_check_panel_status(crtc);
#if defined(CONFIG_EXYNOS_UEVENT_RECOVERY_SOLUTION)
			//send event to HWC, request for reset.
			exynos_crtc = to_exynos_crtc(crtc);
			if (exynos_crtc)
				exynos_crtc->ops->recovery(to_exynos_crtc(crtc), "uevent_r");
#endif
		}

		drm_crtc_vblank_put(crtc);
	}

}

static void
exynos_atomic_framestart_post_processing(struct drm_atomic_state *old_state)
{
	const struct drm_crtc *crtc;
	const struct drm_crtc_state *new_crtc_state;
	const struct drm_connector *conn;
	const struct drm_connector_state *new_conn_state;
	struct exynos_drm_crtc_state *new_exynos_crtc_state;
	int i;

	for_each_new_crtc_in_state(old_state, crtc, new_crtc_state, i) {
		struct exynos_drm_crtc *exynos_crtc = to_exynos_crtc(crtc);
		const struct exynos_drm_crtc_ops *ops;
		ops = exynos_crtc->ops;
		if (ops->framestart_post_proc)
			ops->framestart_post_proc(exynos_crtc, old_state);

		new_exynos_crtc_state = to_exynos_crtc_state(new_crtc_state);
		__release_windows(old_state->dev, new_exynos_crtc_state->freed_win_mask);
		exynos_dsr_work_reschedule(exynos_crtc->dsr, new_crtc_state);
		exynos_crtc_send_event(exynos_crtc, new_exynos_crtc_state);
	}

	for_each_new_connector_in_state(old_state, conn, new_conn_state, i) {
		if (conn->connector_type != DRM_MODE_CONNECTOR_WRITEBACK)
			continue;

		repeater_buf_release(conn, new_conn_state);
	}
}

static bool
crtc_needs_disable(struct drm_crtc_state *old_state,
		   struct drm_crtc_state *new_state)
{
	/*
	 * No new_state means the CRTC is off, so the only criteria is whether
	 * it's currently active or in self refresh mode.
	 */
	if (!new_state)
		return drm_atomic_crtc_effectively_active(old_state);

	/*
	 * We need to disable bridge(s) and CRTC if we're transitioning out of
	 * self-refresh and changing CRTCs at the same time, because the
	 * bridge tracks self-refresh status via CRTC state.
	 */
	if (old_state->self_refresh_active &&
	    old_state->crtc != new_state->crtc)
		return true;

	/*
	 * We need to run through the crtc_funcs->disable() function if the CRTC
	 * is currently on, if it's transitioning to self refresh mode, or if
	 * it's in self refresh mode and needs to be fully disabled.
	 */
	return old_state->active ||
	       (old_state->self_refresh_active && !new_state->active) ||
	       new_state->self_refresh_active;
}

static inline bool __is_seamless_conn_changed(struct drm_crtc_state *crtc_state,
                                              struct drm_connector_state *conn_state)
{
	struct exynos_drm_crtc_state *exynos_crtc_state;

	if (!crtc_state)
		return false;

	exynos_crtc_state = to_exynos_crtc_state(crtc_state);
	return exynos_crtc_state->seamless_conn_changed_mask &
		drm_connector_mask(conn_state->connector);
}

static bool __conn_needs_disable(struct drm_atomic_state *old_state,
                                 struct drm_connector_state *old_conn_state,
                                 struct drm_connector_state *new_conn_state)
{
	struct drm_crtc_state *old_crtc_state, *new_crtc_state;

	if (!old_conn_state->crtc)
		return false;

	if (new_conn_state->crtc)
		new_crtc_state = drm_atomic_get_new_crtc_state(old_state,
				new_conn_state->crtc);
	else
		new_crtc_state = NULL;

	old_crtc_state = drm_atomic_get_old_crtc_state(old_state, old_conn_state->crtc);
	if (crtc_needs_disable(old_crtc_state, new_crtc_state) &&
			(drm_atomic_crtc_needs_modeset(old_conn_state->crtc->state) ||
			__is_seamless_conn_changed(old_conn_state->crtc->state, new_conn_state)))
		return true;

	return false;
}

static void
disable_outputs(struct drm_device *dev, struct drm_atomic_state *old_state)
{
	struct drm_connector *conn;
	struct drm_connector_state *old_conn_state, *new_conn_state;
	struct drm_crtc *crtc;
	struct drm_crtc_state *old_crtc_state, *new_crtc_state;
	struct drm_encoder *encoder;
	struct drm_bridge *bridge;
	unsigned int disabling_encoder_mask = 0;
	int i;

	for_each_oldnew_connector_in_state(old_state, conn, old_conn_state,
			new_conn_state, i) {
		if (!__conn_needs_disable(old_state, old_conn_state, new_conn_state))
			continue;

		encoder = old_conn_state->best_encoder;
		if (WARN_ON(!encoder))
			continue;

		bridge = drm_bridge_chain_get_first_bridge(encoder);
		drm_atomic_bridge_chain_disable(bridge, old_state);
		disabling_encoder_mask |= drm_encoder_mask(encoder);
	}

	for_each_oldnew_crtc_in_state(old_state, crtc, old_crtc_state,
			new_crtc_state, i) {
		const struct drm_crtc_helper_funcs *funcs;

		if (!drm_atomic_crtc_needs_modeset(new_crtc_state))
			continue;

		if (!crtc_needs_disable(old_crtc_state, new_crtc_state))
			continue;

		dpu_debug(dev, "disabling [CRTC:%d:%s]\n",
				 crtc->base.id, crtc->name);

		funcs = crtc->helper_private;
		if (funcs && funcs->atomic_disable)
			funcs->atomic_disable(crtc, old_state);

	}

	drm_for_each_encoder_mask(encoder, dev, disabling_encoder_mask) {
		const struct drm_encoder_helper_funcs *funcs;

		dpu_debug(dev, "disabling [ENCODER:%d:%s]\n",
				 encoder->base.id, encoder->name);

		funcs = encoder->helper_private;
		if (funcs && funcs->atomic_disable)
			funcs->atomic_disable(encoder, old_state);

		bridge = drm_bridge_chain_get_first_bridge(encoder);
		drm_atomic_bridge_chain_post_disable(bridge, old_state);
	}
}

static void
crtc_set_mode(struct drm_device *dev, struct drm_atomic_state *old_state)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *new_crtc_state;
	struct exynos_drm_crtc_state *new_exynos_crtc_state;
	struct drm_connector *conn;
	struct drm_connector_state *new_conn_state;
	int i;

	for_each_new_crtc_in_state(old_state, crtc, new_crtc_state, i) {
		const struct drm_crtc_helper_funcs *funcs;

		new_exynos_crtc_state =	to_exynos_crtc_state(new_crtc_state);
		if (!new_exynos_crtc_state->config_changed)
			continue;

		funcs = crtc->helper_private;
		if (!funcs)
			continue;

		if (new_crtc_state->enable && funcs->mode_set_nofb) {
			dpu_debug(dev, "modeset on [CRTC:%d:%s]\n",
					 crtc->base.id, crtc->name);

			funcs->mode_set_nofb(crtc);
		}
	}

	for_each_new_connector_in_state(old_state, conn, new_conn_state, i) {
		const struct drm_encoder_helper_funcs *funcs;
		struct drm_encoder *encoder;
		struct drm_display_mode *mode, *adjusted_mode;
		struct drm_bridge *bridge;

		if (!new_conn_state->best_encoder)
			continue;

		encoder = new_conn_state->best_encoder;
		funcs = encoder->helper_private;
		new_crtc_state = new_conn_state->crtc->state;
		mode = &new_crtc_state->mode;
		adjusted_mode = &new_crtc_state->adjusted_mode;

		if (!new_crtc_state->mode_changed)
			continue;

		dpu_debug(dev, "modeset on [ENCODER:%d:%s]\n",
				 encoder->base.id, encoder->name);

		/*
		 * Each encoder has at most one connector (since we always steal
		 * it away), so we won't call mode_set hooks twice.
		 */
		if (funcs && funcs->atomic_mode_set) {
			funcs->atomic_mode_set(encoder, new_crtc_state,
					       new_conn_state);
		}

		bridge = drm_bridge_chain_get_first_bridge(encoder);
		drm_bridge_chain_mode_set(bridge, mode, adjusted_mode);
	}
}

/* See also drm_atomic_helper_commit_modeset_disables() */
static void
exynos_atomic_commit_modeset_disables(struct drm_device *dev,
				      struct drm_atomic_state *old_state)
{
	struct drm_connector *connector;
	struct drm_connector_state *old_conn_state, *new_conn_state;
	struct drm_crtc *crtc;
	int i;

	DPU_SLICE(__func__);
	disable_outputs(dev, old_state);

	drm_atomic_helper_update_legacy_modeset_state(dev, old_state);
	for_each_oldnew_connector_in_state(old_state, connector, old_conn_state, new_conn_state, i) {
		crtc = new_conn_state->crtc;
		if ((!crtc && old_conn_state->crtc) ||
		    (crtc && drm_atomic_crtc_needs_modeset(crtc->state))) {
			int mode = DRM_MODE_DPMS_OFF;

			if (crtc && drm_atomic_crtc_effectively_active(crtc->state))
				mode = DRM_MODE_DPMS_ON;

			connector->dpms = mode;
		}
	}
	drm_atomic_helper_calc_timestamping_constants(old_state);

	crtc_set_mode(dev, old_state);
}

static bool __conn_needs_enable(struct drm_connector_state *conn_state)
{
	struct drm_crtc_state *crtc_state;

	if (!conn_state->best_encoder)
		return false;

	crtc_state = conn_state->crtc->state;
	if (!crtc_state->active)
		return false;

	if (drm_atomic_crtc_needs_modeset(crtc_state) ||
			__is_seamless_conn_changed(crtc_state, conn_state))
		return true;

	return false;
}

/* See also drm_atomic_helper_commit_modeset_enables() */
void exynos_atomic_commit_modeset_enables(struct drm_device *dev,
					  struct drm_atomic_state *old_state)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *new_crtc_state;
	struct drm_connector *conn;
	struct drm_connector_state *new_conn_state;
	int i;

	DPU_SLICE(__func__);
	for_each_new_crtc_in_state(old_state, crtc, new_crtc_state, i) {
		const struct drm_crtc_helper_funcs *funcs;

		/* Need to filter out CRTCs where only planes change. */
		if (!drm_atomic_crtc_needs_modeset(new_crtc_state))
			continue;

		if (!new_crtc_state->active ||!new_crtc_state->enable)
			continue;

		dpu_debug(dev, "enabling [CRTC:%d:%s]\n",
				crtc->base.id, crtc->name);

		funcs = crtc->helper_private;
		if (funcs && funcs->atomic_enable)
			funcs->atomic_enable(crtc, old_state);
	}

	for_each_new_connector_in_state(old_state, conn, new_conn_state, i) {
		const struct drm_encoder_helper_funcs *funcs;
		struct drm_encoder *encoder;
		struct drm_bridge *bridge;

		if (!__conn_needs_enable(new_conn_state))
			continue;

		encoder = new_conn_state->best_encoder;
		funcs = encoder->helper_private;

		dpu_debug(dev, "enabling [ENCODER:%d:%s]\n",
				 encoder->base.id, encoder->name);

		/*
		 * Each encoder has at most one connector (since we always steal
		 * it away), so we won't call enable hooks twice.
		 */
		bridge = drm_bridge_chain_get_first_bridge(encoder);
		drm_atomic_bridge_chain_pre_enable(bridge, old_state);
		exynos_drm_bridge_reset(bridge, BRIDGE_RESET_LP00);

		if (funcs && funcs->atomic_enable) {
			funcs->atomic_enable(encoder, old_state);
			exynos_drm_bridge_reset(bridge, BRIDGE_RESET_LP11);
			if (encoder->encoder_type == DRM_MODE_ENCODER_DSI)
				exynos_drm_encoder_activate(encoder, old_state);
		}

		exynos_drm_bridge_reset(bridge, BRIDGE_RESET_LP11_HS);
		drm_atomic_bridge_chain_enable(bridge, old_state);
	}

	for_each_new_crtc_in_state(old_state, crtc, new_crtc_state, i) {
		exynos_crtc_arm_event(crtc, new_crtc_state);

		if (new_crtc_state->active)
			exynos_hibernation_activate(to_exynos_crtc(crtc)->hibernation);
	}

}

static void exynos_atomic_wait_for_framestart(struct drm_atomic_state *old_state)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *new_crtc_state;
	struct exynos_drm_crtc *exynos_crtc;
	const struct exynos_drm_crtc_ops *ops;
	struct exynos_drm_crtc_state *exynos_crtc_state;
	int i;

	for_each_new_crtc_in_state(old_state, crtc, new_crtc_state, i) {
		exynos_crtc_state = to_exynos_crtc_state(new_crtc_state);
		exynos_crtc = to_exynos_crtc(crtc);

		if (!new_crtc_state->active)
			continue;

		if (exynos_crtc_state->skip_hw_update)
			continue;

		ops = exynos_crtc->ops;
		if (ops->wait_framestart && !exynos_crtc_state->shutdown_inprogress)
			ops->wait_framestart(exynos_crtc);

		if (ops->put_trigger_mask)
			ops->put_trigger_mask(exynos_crtc, EXYNOS_TRIG_COMMIT);
	}
}

static void exynos_atomic_set_freq_hop(struct drm_atomic_state *old_state, bool en)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *new_crtc_state;
	struct exynos_drm_crtc *exynos_crtc;
	struct exynos_drm_crtc_state *exynos_crtc_state;
	const struct exynos_drm_crtc_ops *ops;
	const struct dpu_freq_hop_ops *fh_ops;
	struct drm_connector *conn;
	const struct drm_connector_state *new_conn_state;
	int i;

	/* request to change DPHY PLL frequency */
	for_each_new_crtc_in_state(old_state, crtc, new_crtc_state, i) {
		exynos_crtc_state = to_exynos_crtc_state(new_crtc_state);
		exynos_crtc = to_exynos_crtc(crtc);

		if (!new_crtc_state->active)
			continue;

		if (exynos_crtc_state->skip_hw_update)
			continue;

		fh_ops = exynos_crtc->freq_hop;
		if (!fh_ops)
			continue;

		if (fh_ops->update_freq_hop && en)
			fh_ops->update_freq_hop(exynos_crtc);

		if (fh_ops->set_freq_hop)
			fh_ops->set_freq_hop(exynos_crtc, en);

		ops = exynos_crtc->ops;
		if (en == false && ops->pll_sleep_mask)
			ops->pll_sleep_mask(exynos_crtc, false);
	}

	if (!en)
		return;

	for_each_new_connector_in_state(old_state, conn, new_conn_state, i) {
		struct exynos_drm_connector *exynos_conn;
		const struct exynos_drm_connector_funcs *funcs;

		if (conn->connector_type != DRM_MODE_CONNECTOR_DSI)
			continue;

		exynos_conn = to_exynos_connector(conn);
		funcs = exynos_conn->funcs;
		if (funcs && funcs->send_hopping_command)
			funcs->send_hopping_command(exynos_conn);
	}
}

static void exynos_atomic_mark_initial_commit(struct drm_atomic_state *state)
{
	struct drm_crtc *crtc;
	struct drm_crtc_state *new_crtc_state;
	int i;

	for_each_new_crtc_in_state(state, crtc, new_crtc_state, i) {
		struct exynos_drm_crtc_state *new_exynos_crtc_state =
			to_exynos_crtc_state(new_crtc_state);

		if (!new_crtc_state->active)
			continue;

		if (new_exynos_crtc_state->initial_commit_completed)
			continue;

		new_exynos_crtc_state->initial_commit_completed = true;
		dpu_info(state->dev, ": initial_commit_completed\n");
	}
}

static void exynos_atomic_commit_tail(struct drm_atomic_state *old_state)
{
	struct drm_device *dev = old_state->dev;

	DPU_SLICE(__func__);

	DPU_ATRACE_BEGIN("modeset");
	exynos_atomic_commit_modeset_disables(dev, old_state);

	exynos_atomic_bts_pre_update(dev, old_state);

	exynos_atomic_commit_modeset_enables(dev, old_state);

	/* request to change DPHY PLL frequency */
	exynos_atomic_set_freq_hop(old_state, true);

	DPU_ATRACE_END("modeset");

	DPU_ATRACE_BEGIN("commit_planes");
	exynos_atomic_commit_check_buf_sanity(old_state);
	drm_atomic_helper_commit_planes(dev, old_state,	DRM_PLANE_COMMIT_ACTIVE_ONLY);
	exynos_atomic_commit_prepare_buf_sanity(old_state);
	DPU_ATRACE_END("commit_planes");

	/*
	 * hw is flushed at this point, signal flip done for fake commit to
	 * unblock nonblocking atomic commits once vblank occurs
	 */
	if (old_state->fake_commit)
		complete_all(&old_state->fake_commit->flip_done);

	drm_atomic_helper_fake_vblank(old_state);

	exynos_drm_crtc_hiber_trig_reset(dev, old_state);

	exynos_atomic_wait_for_vblanks(dev, old_state);

	exynos_atomic_wait_for_framestart(old_state);

	exynos_atomic_framestart_post_processing(old_state);

	exynos_atomic_bts_post_update(dev, old_state);

	/* After shadow update, changed PLL is applied and target M value is stored */
	exynos_atomic_set_freq_hop(old_state, false);

	exynos_atomic_unblock_self_commit(old_state);

	exynos_atomic_mark_initial_commit(old_state);

	drm_atomic_helper_commit_hw_done(old_state);

	drm_atomic_helper_cleanup_planes(dev, old_state);

}

static struct drm_mode_config_helper_funcs exynos_drm_mode_config_helpers = {
	.atomic_commit_tail = exynos_atomic_commit_tail,
};

static const struct drm_mode_config_funcs exynos_drm_mode_config_funcs = {
	.fb_create = exynos_user_fb_create,
	.get_format_info = exynos_get_format_info,
	.atomic_check = exynos_atomic_check,
	.atomic_commit = exynos_atomic_commit,
};

static int exynos_drm_mode_config_init(struct drm_device *drm_dev)
{
	int ret;

	ret = drmm_mode_config_init(drm_dev);
	if (ret)
		return ret;

	drm_dev->mode_config.min_width = 0;
	drm_dev->mode_config.min_height = 0;

	/*
	 * set max width and height as default value(8192x8192).
	 * this value would be used to check the limitation of framebuffer size
	 * and display mode resolution.
	 */
	drm_dev->mode_config.max_width = 8192;
	drm_dev->mode_config.max_height = 8192;
	drm_dev->mode_config.funcs = &exynos_drm_mode_config_funcs;
	drm_dev->mode_config.helper_private = &exynos_drm_mode_config_helpers;

	/* create properties ahead of binding to make them available to all drivers */
	ret = exynos_drm_crtc_create_properties(drm_dev);
	ret |= exynos_drm_plane_create_properties(drm_dev);
	ret |= exynos_drm_connector_create_properties(drm_dev);

	return ret;
}

static int exynos_drm_open(struct drm_device *dev, struct drm_file *file)
{
	struct drm_exynos_file_private *file_priv;

	file_priv = kzalloc(sizeof(*file_priv), GFP_KERNEL);
	if (!file_priv)
		return -ENOMEM;

	file->driver_priv = file_priv;

	return 0;
}

static void exynos_drm_postclose(struct drm_device *dev, struct drm_file *file)
{
	kfree(file->driver_priv);
	file->driver_priv = NULL;
}

static const struct file_operations exynos_drm_driver_fops = {
	.owner		= THIS_MODULE,
	.open		= drm_open,
	.mmap		= exynos_drm_gem_mmap,
	.poll		= drm_poll,
	.read		= drm_read,
	.unlocked_ioctl	= drm_ioctl,
	.compat_ioctl	= drm_compat_ioctl,
	.release	= drm_release,
	.fop_flags      = FOP_UNSIGNED_OFFSET,
};

static struct drm_driver exynos_drm_driver = {
	.driver_features	   = DRIVER_MODESET | DRIVER_ATOMIC |
				     DRIVER_RENDER | DRIVER_GEM,
	.open			   = exynos_drm_open,
	.postclose		   = exynos_drm_postclose,
	.dumb_create		   = exynos_drm_gem_dumb_create,
	.dumb_map_offset	   = exynos_drm_gem_dumb_map_offset,
	.gem_prime_import	   = exynos_drm_gem_prime_import,
	.gem_prime_import_sg_table = exynos_drm_gem_prime_import_sg_table,
	.fops			   = &exynos_drm_driver_fops,
	.name			   = DRIVER_NAME,
	.desc			   = DRIVER_DESC,
	.date			   = DRIVER_DATE,
	.major			   = DRIVER_MAJOR,
	.minor			   = DRIVER_MINOR,
};

/* forward declaration */
static struct platform_driver exynos_drm_platform_driver;
extern struct platform_driver decon_driver;
extern struct platform_driver dsim_driver;
extern struct platform_driver dpp_driver;
extern struct platform_driver writeback_driver;
extern struct platform_driver dsimfc_driver;
extern struct platform_driver dp_driver;
extern struct platform_driver rcd_driver;
extern struct platform_driver vmc_driver;

struct exynos_drm_driver_info {
	struct platform_driver *driver;
	unsigned int flags;
};

#define DRM_COMPONENT_DRIVER	BIT(0)	/* supports component framework */
#define DRM_VIRTUAL_DEVICE	BIT(1)	/* create virtual platform device */

#define DRV_PTR(drv, cond) (IS_ENABLED(cond) ? &drv : NULL)

/*
 * NOTE:
 * Connector drivers should not be placed before associated crtc drivers,
 * because connector requires pipe number of its crtc during initialization.
 * Writeback connector should be bound before bts init.
 * Dsimfc_driver should be registered before dsim_driver,
 * because dsimfc drvdata need to be connected to dsim_driver.
 * Teset driver should be probed after all driver probed.
 */
static struct exynos_drm_driver_info exynos_drm_drivers[] = {
	{ DRV_PTR(dpp_driver, CONFIG_DRM_SAMSUNG_DPP),		DRM_COMPONENT_DRIVER},
	{ DRV_PTR(writeback_driver, CONFIG_DRM_SAMSUNG_WB), 	DRM_COMPONENT_DRIVER},
	{ DRV_PTR(decon_driver,	CONFIG_DRM_SAMSUNG_DECON), 	DRM_COMPONENT_DRIVER},
	{ DRV_PTR(dsimfc_driver, CONFIG_EXYNOS_DMA_DSIMFC), 	0},
	{ DRV_PTR(dsim_driver, CONFIG_DRM_SAMSUNG_DSI), 	DRM_COMPONENT_DRIVER},
	{ DRV_PTR(dp_driver, CONFIG_DRM_SAMSUNG_DP), 		DRM_COMPONENT_DRIVER},
	{ DRV_PTR(vmc_driver, CONFIG_EXYNOS_VMC), 		0},
	{ &exynos_drm_platform_driver,				DRM_VIRTUAL_DEVICE},
};

static int compare_dev(struct device *dev, void *data)
{
	return dev == (struct device *)data;
}

static struct component_match *exynos_drm_match_add(struct device *dev)
{
	struct component_match *match = NULL;
	int i;

	for (i = 0; i < ARRAY_SIZE(exynos_drm_drivers); ++i) {
		struct exynos_drm_driver_info *info = &exynos_drm_drivers[i];
		struct device *p = NULL, *d;

		if (!info->driver || !(info->flags & DRM_COMPONENT_DRIVER))
			continue;

		while ((d = platform_find_device_by_driver(p,
						&info->driver->driver))) {
			put_device(p);
			component_match_add(dev, &match, compare_dev, d);
			p = d;
		}
		put_device(p);
	}

	return match ?: ERR_PTR(-ENODEV);
}

static void exynos_drm_atomic_private_obj_fini(struct drm_device *dev, void *res)
{
	struct exynos_drm_private *private = res;

	drm_atomic_private_obj_fini(&private->obj);
}

static struct exynos_drm_private *
exynos_drm_atomic_private_obj_create(struct drm_device *dev)
{
	struct exynos_drm_private *private;
	struct exynos_drm_priv_state *priv_state;
	int ret;

	private = drmm_kzalloc(dev, sizeof(*private), GFP_KERNEL);
	if (!private)
		return ERR_PTR(-ENOMEM);

	mutex_init(&private->lock);

	priv_state = kzalloc(sizeof(*priv_state), GFP_KERNEL);
	if (!priv_state)
		return ERR_PTR(-ENOMEM);

	drm_atomic_private_obj_init(dev, &private->obj, &priv_state->base,
			&exynos_priv_state_funcs);

	ret = drmm_add_action_or_reset(dev, exynos_drm_atomic_private_obj_fini, private);
	if (ret)
		return ERR_PTR(ret);

	return private;
}

static void exynos_drm_kms_helper_poll_fini(struct drm_device *dev, void *res)
{
	drm_kms_helper_poll_fini(dev);
}

static int exynos_drm_kms_helper_poll_init(struct drm_device *dev)
{
	drm_kms_helper_poll_init(dev);

	return drmm_add_action_or_reset(dev, exynos_drm_kms_helper_poll_fini, NULL);
}

static int exynos_drm_vblank_init(struct drm_device *dev)
{
	/*
	 * If true, vblank interrupt will be disabled immediately when the
	 * refcount drops to zero, as opposed to via the vblank disable
	 * timer.
	 */
	dev->vblank_disable_immediate = true;

	return drm_vblank_init(dev, dev->mode_config.num_crtc);
}

static int exynos_drm_bind(struct device *dev)
{
	struct exynos_drm_private *private;
	struct exynos_drm_device *exynos_dev;
	struct drm_device *drm;
	int ret, win_cnt;

#if IS_ENABLED(CONFIG_DRM_MCD_COMMON)
	mcd_drm_init_no_disp(no_display, no_display1);
#endif

	drm = dev_get_drvdata(dev);
	exynos_dev = to_exynos_drm(drm);

	ret = exynos_drm_mode_config_init(drm);
	if (ret)
		return ret;

	private = exynos_drm_atomic_private_obj_create(drm);
	if (IS_ERR(private))
		return PTR_ERR(private);

	drm->dev_private = (void *)private;

	exynos_dev->fault_ctx = exynos_drm_create_dpu_fault_context(drm);
	if (IS_ERR(exynos_dev->fault_ctx))
		return PTR_ERR(exynos_dev->fault_ctx);

	/* Try to bind all sub drivers. */
	ret = component_bind_all(drm->dev, drm);
	if (ret)
		return ret;

	win_cnt = get_plane_num(drm);
	mutex_lock(&private->lock);
	private->available_win_mask = BIT(win_cnt) - 1;
	mutex_unlock(&private->lock);

	exynos_drm_encoder_set_possible_mask(drm);

	ret = exynos_drm_vblank_init(drm);
	if (ret)
		return ret;

	drm_mode_config_reset(drm);

	/* init kms poll for handling hpd */
	ret = exynos_drm_kms_helper_poll_init(drm);
	if (ret)
		return ret;

	ret = exynos_tui_register(drm);
	if (ret)
		return ret;

	/* register the DRM device */
	ret = drm_dev_register(drm, 0);
	if (ret)
		return ret;

	drm_fbdev_ttm_setup(drm, 32);

	return 0;
}

static void exynos_drm_unbind(struct device *dev)
{
	struct drm_device *drm = dev_get_drvdata(dev);

	drm_dev_unregister(drm);

	component_unbind_all(drm->dev, drm);

	drm->dev_private = NULL;
}

static const struct component_master_ops exynos_drm_ops = {
	.bind		= exynos_drm_bind,
	.unbind		= exynos_drm_unbind,
};

static int exynos_drm_platform_probe(struct platform_device *pdev)
{
	struct exynos_drm_device *exynos_dev;
	struct component_match *match;

	pdev->dev.coherent_dma_mask = DMA_BIT_MASK(32);

	exynos_dev = devm_drm_dev_alloc(&pdev->dev, &exynos_drm_driver,
			struct exynos_drm_device, base);
	if (IS_ERR(exynos_dev))
		return PTR_ERR(exynos_dev);

	platform_set_drvdata(pdev, &exynos_dev->base);

	match = exynos_drm_match_add(&pdev->dev);
	if (IS_ERR(match))
		return PTR_ERR(match);

	return component_master_add_with_match(&pdev->dev, &exynos_drm_ops,
					       match);
}

static void exynos_drm_platform_remove(struct platform_device *pdev)
{
	component_master_del(&pdev->dev, &exynos_drm_ops);
	platform_set_drvdata(pdev, NULL);
}

static void exynos_drm_platform_shutdown(struct platform_device *pdev)
{
	struct drm_atomic_state *state;
	struct drm_crtc_state *crtc_state;
	struct drm_crtc *crtc;
	struct drm_modeset_acquire_ctx ctx;
	struct drm_device *dev;
	struct exynos_drm_device *exynos_dev;
	struct exynos_drm_crtc_state *exynos_crtc_state;
	int ret = 0;

	pr_info("%s\n", __func__);

	exynos_dev = platform_get_drvdata(pdev);
	dev = &exynos_dev->base;
	if (!dev) {
		pr_err("%s: failed to get platform drive data\n", __func__);
		return;
	}

	state = drm_atomic_state_alloc(dev);
	if (!state) {
		dpu_err(dev, "failed to alloc shutdown state\n");
		return;
	}

	drm_modeset_acquire_init(&ctx, 0);
	state->acquire_ctx = &ctx;

retry:
	drm_for_each_crtc(crtc, dev) {
		crtc_state = drm_atomic_get_crtc_state(state, crtc);
		if (IS_ERR(crtc_state)) {
			ret = PTR_ERR(crtc_state);
			dpu_err(dev, "failed to get crtc state\n");
			goto out;
		}

		crtc_state->active = false;

		exynos_crtc_state = to_exynos_crtc_state(crtc_state);
		exynos_crtc_state->color_fd_slot0 = -1;
		exynos_crtc_state->color_fd_slot1 = -1;
		exynos_crtc_state->shutdown_inprogress = true;

		ret = drm_atomic_add_affected_connectors(state, crtc);
		if (ret)
			goto out;
	}

	ret = drm_atomic_commit(state);
	if (ret)
		dpu_err(dev, "failed to commit shutdown(%d)\n", ret);
	else
		dpu_info(dev, "success to commit shutdown\n");

out:
	if (ret == -EDEADLK) {
		drm_atomic_state_clear(state);
		ret = drm_modeset_backoff(&ctx);
		if (!ret)
			goto retry;
	}

	drm_atomic_state_put(state);
	drm_modeset_drop_locks(&ctx);
	drm_modeset_acquire_fini(&ctx);
}

static struct platform_driver exynos_drm_platform_driver = {
	.probe	= exynos_drm_platform_probe,
	.remove	= exynos_drm_platform_remove,
	.shutdown = exynos_drm_platform_shutdown,
	.driver	= {
		.name	= "exynos-drm",
	},
};

static void exynos_drm_unregister_devices(void)
{
	int i;

	for (i = ARRAY_SIZE(exynos_drm_drivers) - 1; i >= 0; --i) {
		struct exynos_drm_driver_info *info = &exynos_drm_drivers[i];
		struct device *dev;

		if (!info->driver || !(info->flags & DRM_VIRTUAL_DEVICE))
			continue;

		while ((dev = platform_find_device_by_driver(NULL,
						&info->driver->driver))) {
			put_device(dev);
			platform_device_unregister(to_platform_device(dev));
		}
	}
}

static int exynos_drm_register_devices(void)
{
	struct platform_device *pdev;
	int i;

	for (i = 0; i < ARRAY_SIZE(exynos_drm_drivers); ++i) {
		struct exynos_drm_driver_info *info = &exynos_drm_drivers[i];

		if (!info->driver || !(info->flags & DRM_VIRTUAL_DEVICE))
			continue;

		pdev = platform_device_register_simple(
					info->driver->driver.name, -1, NULL, 0);
		if (IS_ERR(pdev))
			goto fail;
	}

	return 0;
fail:
	exynos_drm_unregister_devices();
	return PTR_ERR(pdev);
}

static void exynos_drm_unregister_drivers(void)
{
	int i;

	for (i = ARRAY_SIZE(exynos_drm_drivers) - 1; i >= 0; --i) {
		struct exynos_drm_driver_info *info = &exynos_drm_drivers[i];

		if (!info->driver)
			continue;

		platform_driver_unregister(info->driver);
	}
}

static int exynos_drm_register_drivers(void)
{
	int i, ret;

	for (i = 0; i < ARRAY_SIZE(exynos_drm_drivers); ++i) {
		struct exynos_drm_driver_info *info = &exynos_drm_drivers[i];

		if (!info->driver)
			continue;

		ret = platform_driver_register(info->driver);
		if (ret)
			goto fail;
	}
	return 0;
fail:
	exynos_drm_unregister_drivers();
	return ret;
}

static int exynos_drm_init(void)
{
	int ret;

	ret = exynos_drm_register_devices();
	if (ret)
		return ret;

	ret = exynos_drm_register_drivers();
	if (ret)
		goto err_unregister_pdevs;

	return 0;

err_unregister_pdevs:
	exynos_drm_unregister_devices();

	return ret;
}

static void exynos_drm_exit(void)
{
	exynos_drm_unregister_drivers();
	exynos_drm_unregister_devices();
}

module_init(exynos_drm_init);
module_exit(exynos_drm_exit);

MODULE_AUTHOR("Inki Dae <inki.dae@samsung.com>");
MODULE_AUTHOR("Joonyoung Shim <jy0922.shim@samsung.com>");
MODULE_AUTHOR("Seung-Woo Kim <sw0312.kim@samsung.com>");
MODULE_DESCRIPTION("Samsung SoC DRM Driver");
MODULE_SOFTDEP("pre: samsung-iommu");
MODULE_LICENSE("GPL");

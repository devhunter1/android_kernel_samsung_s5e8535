// SPDX-License-Identifier: GPL-2.0-only
/* exynos_drm_self_refresh.c
 *
 * Copyright (C) 2024 Samsung Electronics Co.Ltd
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 *
 */

#include <drm/drm_vblank.h>
#include <drm/drm_vblank_work.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_atomic_uapi.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_writeback.h>
#include <drm/drm_blend.h>

#include <dpu_trace.h>
#include <uapi/linux/sched/types.h>
#include <linux/moduleparam.h>
#include <linux/spinlock.h>
#include <linux/kthread.h>
#include <linux/delay.h>

#include <exynos_display_common.h>
#include <exynos_drm_decon.h>
#include <exynos_drm_connector.h>
#include <exynos_drm_dpuf.h>
#include <exynos_drm_self_refresh.h>
#include <exynos_drm_vmc.h>
#include <exynos_drm_hwapg.h>
#include <exynos_drm_dsim.h>

static int dpu_sr_log_level = 6;
module_param(dpu_sr_log_level, int, 0600);
MODULE_PARM_DESC(dpu_sr_log_level, "log level for self-refresh [default : 6]");

static bool dpu_esync_duration_check;
module_param(dpu_esync_duration_check, bool, 0600);
MODULE_PARM_DESC(dpu_esync_duration_check, "dpu esync duration check [default : false]");

#define SR_NAME "exynos-self-refresh"
#define sr_info(fmt, ...)	\
	dpu_pr_info(SR_NAME, 0, dpu_sr_log_level, fmt, ##__VA_ARGS__)

#define sr_warn(fmt, ...)	\
	dpu_pr_warn(SR_NAME, 0, dpu_sr_log_level, fmt, ##__VA_ARGS__)

#define sr_err(fmt, ...)	\
	dpu_pr_err(SR_NAME, 0, dpu_sr_log_level, fmt, ##__VA_ARGS__)

#define sr_debug(fmt, ...)	\
	dpu_pr_debug(SR_NAME, 0, dpu_sr_log_level, fmt, ##__VA_ARGS__)

#define ESYNC_HZ	240LL
#define ESYNC_NS	(HZ2NS(ESYNC_HZ))
#define HALF_ESYNC_NS	(ESYNC_NS >> 1)
#define HALF_ESYNC_US	(HALF_ESYNC_NS / NSEC_PER_USEC)
#define MIN_ESYNC	(ESYNC_NS - HALF_ESYNC_NS)
#define MAX_ESYNC	(ESYNC_NS + HALF_ESYNC_NS)

enum {
	SYNC_TYPE_ESYNC		= BIT(0),
	SYNC_TYPE_FRAMEINTERVAL	= BIT(1),
	SYNC_TYPE_GRAMSCAN	= BIT(2),
	SYNC_TYPE_ALL_MASK	= SYNC_TYPE_ESYNC | SYNC_TYPE_FRAMEINTERVAL | SYNC_TYPE_GRAMSCAN,
	SYNC_TYPE_MAX		= BIT(3),
};

enum {
	WORK_TYPE_PANEL_REFRESH	= BIT(0),
	WORK_TYPE_BR_DIMMMING	= BIT(1),
	WORK_TYPE_ALL_MASK	= WORK_TYPE_PANEL_REFRESH | WORK_TYPE_BR_DIMMMING,
};

enum {
	DPU_SELF_VHM,
	DPU_SELF_VIDEO,
	DPU_SELF_COMMAND,
	DPU_SELF_UNDEFINED,
};

struct exynos_dsr {
	struct kthread_delayed_work dwork;
	struct decon_device *decon;
	struct drm_writeback_connector *writeback_conn;
	struct drm_framebuffer *fb;

	u32 entry_time_ms;
	u32 entry_plane_cnt;
	struct task_struct *thread;
	struct kthread_worker worker;
};

struct dvrr_config {
	u32 frame_interval_ns;
	u64 adjusted_present_time_ns;
	u64 expected_present_time_ns;
};

struct exynos_self_refresh {
	int type;
	struct exynos_drm_crtc *exynos_crtc;
	spinlock_t slock;
	ktime_t last_esync_ns;
	ktime_t last_vsync_ns;
	ktime_t last_gramscan_ns;
	ktime_t next_vsync_ns;
	u32	next_vsync_ecnt;

	struct dvrr_config current_config;
	struct dvrr_config pended_config;
	struct {
		bool initialized;
		struct {
			struct drm_vblank_work work;
			u32 remain_bq_cnt;
			u32 full_bq_cnt;
		} br_dimming;

		struct {
			struct drm_vblank_work get_work;
			struct drm_vblank_work put_work;
		} dqe_dimming;

		struct {
			struct drm_vblank_work get_work;
			struct drm_vblank_work put_work;
		} mdnie_dimming;

		struct {
			struct drm_vblank_work get_work;
			struct drm_vblank_work put_work;
		} outdoor_dimming;
	} works;
	struct exynos_drm_connector *exynos_conn;
};

#define to_ctx(_work, member) \
	container_of((_work), struct exynos_self_refresh, member)

static inline bool is_odd_frame_interval(u32 frame_interval_ns)
{
	u32 curr_frame_interval_cnt;

	curr_frame_interval_cnt = DIV_ROUND_CLOSEST(frame_interval_ns, ESYNC_NS);

	return curr_frame_interval_cnt & 1;
}

static inline void __check_esync_dur(int sync_type, ktime_t later, ktime_t earlier)
{
	ktime_t dur_ns;

	if (sync_type & SYNC_TYPE_GRAMSCAN)
		return;

	dur_ns = ktime_sub(later, earlier);
	if (IN_RANGE(dur_ns, MIN_ESYNC, MAX_ESYNC))
		return;

	sr_err("invalid esync dur"KTIME_MSEC_FMT"\n", KTIME_MSEC_ARG(dur_ns));
}

static bool __update_dvrr_config(struct exynos_self_refresh *sr, ktime_t curr_ns)
{
	ktime_t adj_ept;
	ktime_t new_frame_interval_ns;

	assert_spin_locked(&sr->slock);

	/* there is no pended config */
	if (!sr->pended_config.frame_interval_ns)
		return false;

	new_frame_interval_ns = sr->pended_config.frame_interval_ns;

	/* not yet reach to adj_ept */
	adj_ept = sr->pended_config.adjusted_present_time_ns;
	if (adj_ept && adj_ept > curr_ns) {
		sr_debug("return adj_ept_ns"KTIME_SEC_FMT" > curr_ns"KTIME_SEC_FMT"\n",
			KTIME_SEC_ARG(adj_ept), KTIME_SEC_ARG(curr_ns));
		return false;
	}

	sr->current_config = sr->pended_config;
	memset(&sr->pended_config, 0, sizeof(struct dvrr_config));

	sr_debug("curr"KTIME_SEC_FMT" adj_ept"KTIME_SEC_FMT"\n",
		KTIME_SEC_ARG(curr_ns), KTIME_SEC_ARG(adj_ept));
	sr_debug("frame_interval"KTIME_MSEC_FMT"\n", KTIME_MSEC_ARG(new_frame_interval_ns));
	DPU_EVENT_LOG("SELF_REFRESH_CONFIG", sr->exynos_crtc, 0,
			"adj_ept"KTIME_SEC_FMT" frame_interval"KTIME_MSEC_FMT,
			KTIME_SEC_ARG(adj_ept), KTIME_MSEC_ARG(new_frame_interval_ns));

	return true;
}

static inline bool __is_esync(struct exynos_self_refresh *sr, ktime_t curr_ns)
{
	ktime_t dur_ns = ktime_sub(curr_ns, sr->last_esync_ns);

	return IN_RANGE(dur_ns, MIN_ESYNC, MAX_ESYNC);
}

static inline bool __is_frame_interval(struct exynos_self_refresh *sr, ktime_t curr_ns)
{
	struct dvrr_config *config = &sr->current_config;
	ktime_t frame_interval_ns = config->frame_interval_ns;
	ktime_t dur_ns = ktime_sub(curr_ns, sr->last_vsync_ns);

	assert_spin_locked(&sr->slock);

	/* if EPT time for dvrr config is expires, this sync is vsync */
	if (__update_dvrr_config(sr, curr_ns))
		return true;

	/* if currunt frame interval time expires, this sync is vsync */
	if (IN_RANGE(dur_ns, frame_interval_ns - HALF_ESYNC_NS, frame_interval_ns + HALF_ESYNC_NS))
		return true;

	if (dur_ns > frame_interval_ns) {
		sr_debug("duration"KTIME_MSEC_FMT" is over frame interval"KTIME_MSEC_FMT"\n",
				KTIME_MSEC_ARG(dur_ns), KTIME_MSEC_ARG(frame_interval_ns));
		return true;
	}

	return false;
}

static inline int __get_sync_type(struct exynos_self_refresh *sr, ktime_t curr_ns)
{
	int sync_type;

	assert_spin_locked(&sr->slock);

	sync_type = __is_esync(sr, curr_ns) ? SYNC_TYPE_ESYNC : SYNC_TYPE_GRAMSCAN;
	if (__is_frame_interval(sr, curr_ns))
		sync_type |= SYNC_TYPE_FRAMEINTERVAL;

	return sync_type;
}

#define CLOSEST 0
#define ROUNDUP 1
static inline u32 __get_remain_esync_cnt(ktime_t later_ns, ktime_t curr_ns, int flag)
{
	ktime_t remain_time_ns;
	u32 remain_esync_cnt;

	remain_time_ns = ktime_sub(later_ns, curr_ns);
	if (flag == CLOSEST)
		remain_esync_cnt = DIV_ROUND_CLOSEST(remain_time_ns, ESYNC_NS);
	else
		remain_esync_cnt = DIV_ROUND_UP(remain_time_ns, ESYNC_NS);

	return remain_esync_cnt;
}

#define MAX_STR_SZ (128)
static inline void __print_sync_timeinfo(struct exynos_self_refresh *sr, int sync_type,
					 ktime_t curr_ns)
{
	char buf[MAX_STR_SZ];
	unsigned int len = 0;
	ktime_t period_ns;

	assert_spin_locked(&sr->slock);

	if (sync_type & SYNC_TYPE_ESYNC) {
		period_ns = ktime_sub(curr_ns, sr->last_esync_ns);
		len += scnprintf(buf + len, MAX_STR_SZ - len,
				"ESYNC"KTIME_MSEC_FMT, KTIME_MSEC_ARG(period_ns));
	} else {
		period_ns = ktime_sub(curr_ns, sr->last_gramscan_ns);
		len += scnprintf(buf + len, MAX_STR_SZ - len,
				"GRAMSCAN"KTIME_MSEC_FMT, KTIME_MSEC_ARG(period_ns));
		period_ns = ktime_sub(curr_ns, sr->last_esync_ns);
		len += scnprintf(buf + len, MAX_STR_SZ - len,
				"DUR"KTIME_MSEC_FMT, KTIME_MSEC_ARG(period_ns));
		if (period_ns > ESYNC_NS * 2 + HALF_ESYNC_NS)
			sr_err("invalid GRAMSCAN dur"KTIME_MSEC_FMT"\n",
					KTIME_MSEC_ARG(period_ns));
	}

	if (sync_type & SYNC_TYPE_FRAMEINTERVAL) {
		period_ns = ktime_sub(curr_ns, sr->last_vsync_ns);
		len += scnprintf(buf + len, MAX_STR_SZ - len,
				" VSYNC"KTIME_MSEC_FMT, KTIME_MSEC_ARG(period_ns));
	}

	sr_info("%s\n", buf);
}

static inline void __update_sync_timestamp(struct exynos_self_refresh *sr, int sync_type,
					 ktime_t curr_ns)
{
	assert_spin_locked(&sr->slock);

	sr->last_esync_ns = curr_ns;
	if (sync_type & SYNC_TYPE_FRAMEINTERVAL)
		sr->last_vsync_ns = curr_ns;
	if (sync_type & SYNC_TYPE_GRAMSCAN)
		sr->last_gramscan_ns = curr_ns;

	sr->next_vsync_ns = sr->last_vsync_ns + sr->current_config.frame_interval_ns;
	sr->next_vsync_ecnt = __get_remain_esync_cnt(sr->next_vsync_ns, curr_ns, CLOSEST);
}

static int __crtc_vblank_work_schedule(struct drm_vblank_work *work,
			     struct drm_crtc *crtc, u64 req_count)
{
	struct drm_vblank_crtc *vblank = work->vblank;
	struct drm_device *dev = vblank->dev;
	unsigned long irqflags;
	bool inmodeset, rescheduling = false, wake = false;
	u64 count = drm_crtc_accurate_vblank_count(crtc) + req_count;
	int ret = 0;

	spin_lock_irqsave(&dev->event_lock, irqflags);
	if (work->cancelling)
		goto out;

	spin_lock(&dev->vbl_lock);
	inmodeset = vblank->inmodeset;
	spin_unlock(&dev->vbl_lock);
	if (inmodeset)
		goto out;

	if (list_empty(&work->node)) {
		ret = drm_crtc_vblank_get(crtc);
		if (ret < 0)
			goto out;
	} else if (work->count == count) {
		/* Already scheduled w/ same vbl count */
		goto out;
	} else {
		rescheduling = true;
	}

	work->count = count;
	if (!req_count) {
		drm_crtc_vblank_put(crtc);
		ret = kthread_queue_work(vblank->worker, &work->base);

		if (rescheduling) {
			list_del_init(&work->node);
			wake = true;
		}
	} else {
		if (!rescheduling)
			list_add_tail(&work->node, &vblank->pending_work);
		ret = true;
	}

out:
	spin_unlock_irqrestore(&dev->event_lock, irqflags);
	if (wake)
		wake_up_all(&vblank->work_wait_queue);
	return ret;
}

/**
 *                              DPU self-refresh timing in VHM
 *
 *[EVEN frameinterval]
 *                                                                     Next frame interval
 *                                                                               ^
 * frame interval(60Hz):     |---------------------------------------------------|-------------
 * esync(240Hz):             |------------|------------|------------|------------|------------|
 * br_dimming_work:                       ^<-------------3_esync-----------------|
 * br_dimming_work:                                                 ^<--1_esync--|
 * DPU HW(120Hz):            |.//////////////////////..|.//////////////////////..|.////////////
 *
 *
 *
 *[ODD frameinterval]
 *                                                                          Next frame interval
 *                                                                                            ^
 * frame interval(48Hz):     |----------------------------------------------------------------|
 * esync(240Hz):             |------------|------------|------------|------------|------------|
 * br_dimming_work:                       ^<-------------------4_esync------------------------|
 * br_dimming_work:                                                              ^<--1_esync--|
 * DPU HW(120Hz):            |.//////////////////////..|.//////////////////////..|............|
 */
static inline bool __schedule_brightness_dimming_work(struct exynos_self_refresh *sr)
{
	struct dvrr_config *config;

	config = &sr->current_config;
	if (!config->frame_interval_ns || sr->works.br_dimming.remain_bq_cnt <= 0)
		return false;

	if (sr->next_vsync_ecnt == 1)
		goto need_dpu_refresh;

	if (sr->works.br_dimming.full_bq_cnt == sr->works.br_dimming.remain_bq_cnt)
		return false;

	if (is_odd_frame_interval(config->frame_interval_ns)) {
		if (sr->type == DPU_SELF_VHM) {
			if (!(sr->next_vsync_ecnt & 1) && sr->next_vsync_ecnt >= 4) {
				goto need_dpu_refresh;
			}
		} else if (sr->type == DPU_SELF_COMMAND) {
			if ((sr->next_vsync_ecnt & 1) && sr->next_vsync_ecnt >= 5)
				goto need_dpu_refresh;
		}
	} else {
		if (sr->type == DPU_SELF_VHM) {
			if (sr->next_vsync_ecnt & 1 && sr->next_vsync_ecnt >= 3)
				goto need_dpu_refresh;
		} else if (sr->type == DPU_SELF_COMMAND) {
			if (!(sr->next_vsync_ecnt & 1) && sr->next_vsync_ecnt >= 2)
				goto need_dpu_refresh;
		}
	}

	return false;

need_dpu_refresh:
	__crtc_vblank_work_schedule(&sr->works.br_dimming.work,	&sr->exynos_crtc->base, 0);
	return true;
}

static void __brightness_dimming_work(struct kthread_work *work)
{
	struct drm_vblank_work *vblank_work = to_drm_vblank_work(work);
	struct exynos_self_refresh *sr = to_ctx(vblank_work, works.br_dimming.work);
	const struct exynos_drm_connector_funcs *funcs;
	struct exynos_drm_connector *exynos_conn = sr->exynos_conn;
	struct exynos_drm_crtc *exynos_crtc = sr->exynos_crtc;

	if (!exynos_conn || !exynos_conn->funcs || !exynos_conn->funcs->update_brightness)
		return;

	if (sr->type == DPU_SELF_COMMAND) {
		hibernation_trig_reset(exynos_crtc->hibernation);
		/* delay for the panel command to be clearly reflected in the next esync. */
		udelay(1000);
	}
	funcs =	exynos_conn->funcs;
	sr->works.br_dimming.remain_bq_cnt = funcs->update_brightness(exynos_conn, false, false);
	sr_debug("need dimming remain_bq_cnt(%d)!!!\n", sr->works.br_dimming.remain_bq_cnt);
}

#define DEFINE_TRIG_WORK(name, type)								\
static void _##name##_get_trigger_mask_work(struct kthread_work *work)				\
{												\
	struct drm_vblank_work *vblank_work = to_drm_vblank_work(work);				\
	struct exynos_self_refresh *sr = to_ctx(vblank_work, works.name##_dimming.get_work);	\
	struct exynos_drm_crtc *exynos_crtc = sr->exynos_crtc;					\
	const struct exynos_drm_crtc_ops *ops = exynos_crtc->ops;				\
	struct decon_device *decon = exynos_crtc->ctx;						\
												\
	if (!ops->get_trigger_mask)								\
		return;										\
												\
	wait_for_completion(&decon->shd_up_req_done);						\
												\
	exynos_hwapg_block_all(name##_to_hwapg_src(decon->id));					\
	dsim_reg_set_pll_sleep_block(decon_get_dsim(decon)->id, true);				\
	ops->qactive_lock(exynos_crtc, (type));							\
	ops->get_trigger_mask(exynos_crtc, (type));						\
}												\
static void _##name##_put_trigger_mask_work(struct kthread_work *work)				\
{												\
	struct drm_vblank_work *vblank_work = to_drm_vblank_work(work);				\
	struct exynos_self_refresh *sr = to_ctx(vblank_work, works.name##_dimming.put_work);	\
	struct exynos_drm_crtc *exynos_crtc = sr->exynos_crtc;					\
	const struct exynos_drm_crtc_ops *ops = exynos_crtc->ops;				\
	struct decon_device *decon = exynos_crtc->ctx;						\
												\
	if (!ops->put_trigger_mask)								\
		return;										\
												\
	ops->put_trigger_mask(exynos_crtc, (type));						\
	ops->qactive_unlock(exynos_crtc, (type));						\
	exynos_hwapg_unblock_all(name##_to_hwapg_src(decon->id));				\
}

DEFINE_TRIG_WORK(dqe, EXYNOS_TRIG_DQE)
DEFINE_TRIG_WORK(mdnie, EXYNOS_TRIG_MDNIE)
DEFINE_TRIG_WORK(outdoor, EXYNOS_TRIG_OUTDOOR)

static inline bool __schedule_dqe_dimming_work(struct exynos_self_refresh *sr, ktime_t curr_ns)
{
	struct exynos_drm_crtc *exynos_crtc = sr->exynos_crtc;
	struct decon_device *decon = exynos_crtc->ctx;
	struct dvrr_config *config;

	config = &sr->current_config;
	if (!config->frame_interval_ns)
		return false;

	if (!(decon->trig_mask & EXYNOS_TRIG_DQE))
		return false;

	if (sr->next_vsync_ecnt == 1)
		return true;

	if (is_odd_frame_interval(config->frame_interval_ns)) {
		if (!(sr->next_vsync_ecnt & 1) && sr->next_vsync_ecnt >= 4)
			return true;
	} else {
		if (sr->next_vsync_ecnt & 1 && sr->next_vsync_ecnt >= 3)
			return true;
	}

	return false;
}

static void __vblank_work_init(struct drm_vblank_work *work, struct drm_crtc *crtc,
			  void (*func)(struct kthread_work *work))
{
	kthread_init_work(&work->base, func);
	INIT_LIST_HEAD(&work->node);
	work->vblank = &crtc->dev->vblank[drm_crtc_index(crtc)];
}

static inline void __init_works(struct exynos_self_refresh *sr)
{
	if (likely(sr->works.initialized))
		return;

	__vblank_work_init(&sr->works.br_dimming.work, &sr->exynos_crtc->base,
			__brightness_dimming_work);
	__vblank_work_init(&sr->works.dqe_dimming.get_work, &sr->exynos_crtc->base,
			_dqe_get_trigger_mask_work);
	__vblank_work_init(&sr->works.dqe_dimming.put_work, &sr->exynos_crtc->base,
			_dqe_put_trigger_mask_work);
	__vblank_work_init(&sr->works.mdnie_dimming.get_work, &sr->exynos_crtc->base,
			_mdnie_get_trigger_mask_work);
	__vblank_work_init(&sr->works.mdnie_dimming.put_work, &sr->exynos_crtc->base,
			_mdnie_put_trigger_mask_work);
	__vblank_work_init(&sr->works.outdoor_dimming.get_work, &sr->exynos_crtc->base,
			_outdoor_get_trigger_mask_work);
	__vblank_work_init(&sr->works.outdoor_dimming.put_work, &sr->exynos_crtc->base,
			_outdoor_put_trigger_mask_work);
	sr->works.initialized = true;
}

static int __get_sr_type(const struct drm_atomic_state *state,
                         const struct exynos_display_mode *exynos_mode)
{
	if (is_exynos_mode(exynos_mode, EXYNOS_MODE_VHM))
		return DPU_SELF_VHM;
	if (is_exynos_mode(exynos_mode, EXYNOS_MODE_VIDEO))
		return DPU_SELF_VIDEO;

	return DPU_SELF_COMMAND;
}

void exynos_self_refresh_atomic_queue_dvrr_config(void *ctx, struct drm_atomic_state *old_state)
{
	struct exynos_self_refresh *sr = ctx;
	struct drm_crtc_state *new_crtc_state;
	struct exynos_drm_crtc_state *new_exynos_crtc_state;
	bool in_notifycall;

	if (!sr)
		return;

	DPU_SLICE(__func__);

	new_crtc_state = drm_atomic_get_new_crtc_state(old_state, &sr->exynos_crtc->base);
	new_exynos_crtc_state = to_exynos_crtc_state(new_crtc_state);
	in_notifycall = new_exynos_crtc_state->skip_hw_update;

	spin_lock_irq(&sr->slock);
	sr->exynos_conn = crtc_get_exynos_conn(new_crtc_state, DRM_MODE_CONNECTOR_DSI);
	sr->type = __get_sr_type(old_state, &new_exynos_crtc_state->exynos_mode);

	__init_works(sr);
	sr->pended_config.frame_interval_ns = new_exynos_crtc_state->frame_interval_ns;
	sr->pended_config.adjusted_present_time_ns =
		new_exynos_crtc_state->adjusted_present_time_ns;
	sr->pended_config.expected_present_time_ns =
		new_exynos_crtc_state->expected_present_time_ns;

	spin_unlock_irq(&sr->slock);
}

void exynos_self_refresh_update_esync(void *ctx)
{
	struct exynos_self_refresh *sr = ctx;
	ktime_t curr_ns;
	int sync_type;

	if (!sr)
		return;

	curr_ns = ktime_get();
	spin_lock(&sr->slock);
	if (sr->type != DPU_SELF_VHM && sr->type != DPU_SELF_COMMAND)
		goto out;

	if (sr->last_vsync_ns == 0) {
		__update_sync_timestamp(sr, SYNC_TYPE_ALL_MASK, curr_ns);
		goto out;
	}

	sync_type = __get_sync_type(sr, curr_ns);
	if (unlikely(dpu_esync_duration_check))
		__print_sync_timeinfo(sr, sync_type, curr_ns);
	__update_sync_timestamp(sr, sync_type, curr_ns);

	__schedule_brightness_dimming_work(sr);
	__schedule_dqe_dimming_work(sr, curr_ns);

	sr_debug("curr"KTIME_SEC_FMT" next vsync"KTIME_SEC_FMT"\n",
			KTIME_SEC_ARG(sr->last_esync_ns), KTIME_SEC_ARG(sr->next_vsync_ns));
	sr_debug("remain esync cnt(%d), time"KTIME_MSEC_FMT"\n",
			sr->next_vsync_ecnt, KTIME_MSEC_ARG(ktime_sub(sr->next_vsync_ns,
					sr->last_esync_ns)));

out:
	spin_unlock(&sr->slock);

	return;
}

void *exynos_self_refresh_register(struct exynos_drm_crtc *exynos_crtc)
{
	struct decon_device *decon = exynos_crtc->ctx;
	struct device_node *np = decon->dev->of_node;
	struct exynos_drm_properties *p = dev_get_exynos_props(decon->drm_dev);
	struct exynos_self_refresh *sr;
	int ret, val;

	ret = of_property_read_u32(np, "self-refresh", &val);
	/* if ret == -EINVAL, property is not existed */
	if (ret == -EINVAL || (ret == 0 && val == 0)) {
		sr_info("dpu self refresh is not supported\n");
		return NULL;
	}

	sr = devm_kzalloc(decon->dev, sizeof(struct exynos_self_refresh), GFP_KERNEL);
	if (!sr)
		return NULL;

	sr->exynos_crtc = exynos_crtc;
	spin_lock_init(&sr->slock);
	sr->current_config.frame_interval_ns = ESYNC_NS;
	sr->type = DPU_SELF_UNDEFINED;

	drm_object_attach_property(&exynos_crtc->base.base, p->dsr_state, EXYNOS_DSR_NONE);

	sr_info("dpu self refresh is supported\n");

	return sr;
}

void exynos_self_refresh_atomic_clear_sync(void *ctx)
{
	struct exynos_self_refresh *sr = ctx;
	struct exynos_drm_crtc_state *new_exynos_crtc_state;

	if (!sr)
		return;

	new_exynos_crtc_state =	to_exynos_crtc_state(sr->exynos_crtc->base.state);
	new_exynos_crtc_state->frame_interval_ns = 0;

	spin_lock_irq(&sr->slock);
	if (sr->type != DPU_SELF_VHM && sr->type != DPU_SELF_COMMAND)
		goto out;

	__update_sync_timestamp(sr, SYNC_TYPE_ALL_MASK, 0);
	memset(&sr->current_config, 0, sizeof(struct dvrr_config));
	memset(&sr->pended_config, 0, sizeof(struct dvrr_config));
	sr->current_config.frame_interval_ns = ESYNC_NS;
out:
	spin_unlock_irq(&sr->slock);
}

void exynos_self_refresh_set_dimming_cnt(void *ctx, u32 remain_bq_cnt, u32 full_bq_cnt)
{
	struct exynos_self_refresh *sr = ctx;

	if (!sr)
		return;

	if (sr->type != DPU_SELF_VHM && sr->type != DPU_SELF_COMMAND)
		return;

	if (!remain_bq_cnt)
		return;

	sr_debug("full_bq_cnt:%u remain_bq_cnt:%u\n", full_bq_cnt, remain_bq_cnt);

	sr->works.br_dimming.remain_bq_cnt = remain_bq_cnt;
	sr->works.br_dimming.full_bq_cnt = full_bq_cnt;
}
EXPORT_SYMBOL(exynos_self_refresh_set_dimming_cnt);

void exynos_self_refresh_set_trans_dimming(void *ctx, enum exynos_drm_trig_type type, bool en)
{
	struct exynos_self_refresh *sr = ctx;
	struct dvrr_config *config;
	struct drm_vblank_work *work = NULL;
	u64 count = 0;

	if (!sr)
		return;

	if (sr->type >= DPU_SELF_UNDEFINED)
		return;

	config = &sr->current_config;
	if (!config->frame_interval_ns)
		return;

	switch (type) {
	case EXYNOS_TRIG_DQE:
		work = en ? &sr->works.dqe_dimming.get_work :
			    &sr->works.dqe_dimming.put_work;
		break;
	case EXYNOS_TRIG_MDNIE:
		work = en ? &sr->works.mdnie_dimming.get_work :
			    &sr->works.mdnie_dimming.put_work;
		break;
	case EXYNOS_TRIG_OUTDOOR:
		work = en ? &sr->works.outdoor_dimming.get_work :
			    &sr->works.outdoor_dimming.put_work;
		if (en)
			count = 1;
		break;
	default:
		break;
	}

	if (work)
		__crtc_vblank_work_schedule(work, &sr->exynos_crtc->base, count);
	else
		sr_err("invalid trig_type(%#x) en(%d)\n", type, en);
}
EXPORT_SYMBOL(exynos_self_refresh_set_trans_dimming);

static int __set_dsc_writeback(struct exynos_dsr *dsr,
			       struct drm_atomic_state *state,
			       bool en)
{
	struct drm_crtc *crtc = en ? &dsr->decon->crtc->base : NULL;
	struct drm_framebuffer *fb = en ? dsr->fb : NULL;
	struct drm_connector_state *conn_state;
	struct exynos_drm_writeback_state *wb_state;
	int ret = 0;

	conn_state = drm_atomic_get_connector_state(state, &dsr->writeback_conn->base);
	if (IS_ERR(conn_state))
		return PTR_ERR(conn_state);

	ret = drm_atomic_set_crtc_for_connector(conn_state, crtc);
	if (ret)
		return ret;

	if (!conn_state->writeback_job) {
		conn_state->writeback_job =
			kzalloc(sizeof(*conn_state->writeback_job), GFP_KERNEL);
		if (!conn_state->writeback_job)
			return -ENOMEM;

		conn_state->writeback_job->connector =
			drm_connector_to_writeback(conn_state->connector);
	}

	drm_framebuffer_assign(&conn_state->writeback_job->fb, fb);

	if (en) {
		wb_state = to_exynos_wb_state(conn_state);
		wb_state->cwb_source = EXYNOS_CWB_SRC_DSC_ENCODER;
	}

	return 0;
}

static int __alloc_private_framebuffer(struct exynos_dsr *dsr,
                                       const struct drm_crtc_state *crtc_state)
{
	struct drm_device *drm_dev = dsr->decon->drm_dev;
	const struct drm_mode_config_funcs *funcs;
	struct drm_framebuffer *fb;
	struct drm_mode_fb_cmd2 cmd = {
		.pixel_format = DRM_FORMAT_RGB888,
		.modifier[0] = DRM_FORMAT_MOD_PRIVATE_FB,
	};
	dma_addr_t addr;

	if (dsr->fb)
		return 0;

	funcs = drm_dev->mode_config.funcs;
	if (!funcs || !funcs->fb_create)
		return -EINVAL;

	cmd.width = crtc_state->adjusted_mode.hdisplay / 3;
	cmd.height = crtc_state->adjusted_mode.vdisplay;
	fb = funcs->fb_create(drm_dev, NULL, &cmd);
	if (!fb)
		return -ENOMEM;

	dsr->fb = fb;
	addr = exynos_drm_fb_dma_addr(fb, 0);
	sr_info("success to alloc private drm_framebuffer(%pad) for DSR", &addr);

	return 0;
}

#define EXYNOS_SELF_COMMIT_BEGIN()                                      \
        drm_modeset_acquire_init(&ctx, 0);                              \
        state = drm_atomic_state_alloc(dev);                            \
        if (!state) {                                                   \
                ret = -ENOMEM;                                          \
                goto out_drop_locks;                                    \
        }                                                               \
retry:                                                                  \
        state->acquire_ctx = &ctx;                                      \
        crtc_state = drm_atomic_get_crtc_state(state, crtc);            \
        if (IS_ERR(crtc_state)) {                                       \
                ret = PTR_ERR(crtc_state);                              \
                goto out;                                               \
        }                                                               \
        exynos_crtc_state = to_exynos_crtc_state(crtc_state);           \
        ret = drm_atomic_add_affected_connectors(state, crtc);          \
        if (ret)                                                        \
                goto out;                                               \
        ret = drm_atomic_add_affected_planes(state, crtc);              \
        if (ret)                                                        \
                goto out;

#define EXYNOS_SELF_COMMIT_END()                                        \
out:                                                                    \
        if (ret == -EDEADLK) {                                          \
                drm_atomic_state_clear(state);                          \
                ret = drm_modeset_backoff(&ctx);                        \
                if (!ret)                                               \
                        goto retry;                                     \
        }                                                               \
        drm_atomic_state_put(state);                                    \
out_drop_locks:                                                         \
        drm_modeset_drop_locks(&ctx);                                   \
        drm_modeset_acquire_fini(&ctx);

static int __dsc_cwb_commit(struct exynos_dsr *dsr)
{
	struct drm_crtc *crtc = &dsr->decon->crtc->base;
	struct drm_device *dev = crtc->dev;
	struct drm_modeset_acquire_ctx ctx;
	struct drm_atomic_state *state;
	struct drm_crtc_state *crtc_state;
	struct exynos_drm_crtc_state *exynos_crtc_state;
	int ret = 0;

	EXYNOS_SELF_COMMIT_BEGIN();
	sr_debug("+\n");

	exynos_crtc_state->dsr_state = EXYNOS_DSR_DSC_CWB;
	ret = __alloc_private_framebuffer(dsr, crtc_state);
	if (ret)
		goto out;

	ret = __set_dsc_writeback(dsr, state, true);
	if (ret)
		goto out;

	ret = drm_atomic_commit(state);
	if (ret)
		goto out;

	sr_debug("-\n");
	DPU_EVENT_LOG("DPU SELF RECOMP CWB", dsr->decon->crtc, 0, NULL);

	EXYNOS_SELF_COMMIT_END();

	return ret;
}

static int __dsc_refresh_commit(struct exynos_dsr *dsr)
{
	struct drm_crtc *crtc = &dsr->decon->crtc->base;
	struct drm_device *dev = crtc->dev;
	struct drm_modeset_acquire_ctx ctx;
	struct drm_atomic_state *state;
	struct drm_plane_state *plane_state;
	struct drm_plane *plane;
	struct exynos_drm_plane_state *exynos_plane_state;
	struct drm_crtc_state *crtc_state;
	struct exynos_drm_crtc_state *exynos_crtc_state;
	bool is_prime_plane = true;
	int i, ret = 0;

	EXYNOS_SELF_COMMIT_BEGIN();

	sr_debug("+\n");
	exynos_crtc_state->dsr_state = EXYNOS_DSR_REFRESH;
	ret = __alloc_private_framebuffer(dsr, crtc_state);
	if (ret)
		goto out;

	ret = __set_dsc_writeback(dsr, state, false);
	if (ret)
		goto out;

	for_each_new_plane_in_state(state, plane, plane_state, i) {
		if (is_prime_plane) {
			struct drm_framebuffer *fb = dsr->fb;

			drm_atomic_set_fb_for_plane(plane_state, fb);
			plane_state->src_x = 0;
			plane_state->src_y = 0;
			plane_state->src_w = fb->width << 16;
			plane_state->src_h = fb->height << 16;

			plane_state->crtc_x = 0;
			plane_state->crtc_y = 0;
			plane_state->crtc_w = fb->width;
			plane_state->crtc_h = fb->height;

			plane_state->pixel_blend_mode = DRM_MODE_BLEND_PIXEL_NONE;
			plane_state->alpha = DRM_BLEND_ALPHA_OPAQUE;
			plane_state->rotation = DRM_MODE_ROTATE_0;

			exynos_plane_state = to_exynos_plane_state(plane_state);
			exynos_plane_state->hdr_fd = -1;

			is_prime_plane = false;
			continue;
		}
		drm_atomic_set_fb_for_plane(plane_state, NULL);
		if (drm_atomic_set_crtc_for_plane(plane_state, NULL))
			goto out;
	}

	ret = drm_atomic_commit(state);
	if (ret)
		goto out;

	sr_debug("-\n");
	DPU_EVENT_LOG("DPU SELF REFRESH", dsr->decon->crtc, 0, NULL);

	EXYNOS_SELF_COMMIT_END();

	return ret;
}

static void exynos_dsr_handler(struct kthread_work *work)
{
	struct exynos_dsr *dsr = container_of(work, struct exynos_dsr, dwork.work);
	int ret;

	DPU_SLICE(__func__);
	ret = __dsc_cwb_commit(dsr);
	if (ret) {
		sr_err("failed to commit self refresh (%d)\n", ret);
		return;
	}

	ret = __dsc_refresh_commit(dsr);
	if (ret) {
		sr_err("failed to commit self refresh (%d)\n", ret);
		return;
	}
}

static struct drm_writeback_connector *
__get_writeback_conn(struct drm_device *drm_dev)
{
	struct drm_connector *conn;
	struct drm_writeback_connector *writeback_conn = NULL;
	struct drm_connector_list_iter conn_iter;

	drm_connector_list_iter_begin(drm_dev, &conn_iter);
	drm_for_each_connector_iter(conn, &conn_iter) {
		if (conn->connector_type == DRM_MODE_CONNECTOR_WRITEBACK) {
			writeback_conn = drm_connector_to_writeback(conn);
			break;
		}
	}
	drm_connector_list_iter_end(&conn_iter);

	return writeback_conn ?: NULL;
}

void *exynos_dsr_register(struct exynos_drm_crtc *exynos_crtc)
{
	struct decon_device *decon = exynos_crtc->ctx;
	struct device_node *np;
	struct exynos_dsr *dsr;
	struct device *dev = decon->dev;
	u32 data[2] = {0, };
	int ret = 0;

	np = dev->of_node;
	ret = of_property_read_u32_array(np, "self-refresh,dsr", data, 2);
	/* if ret == -EINVAL, property is not existed */
	if (ret) {
		sr_info("display dsr is not supported\n");
		return NULL;
	}

	if (!data[0] || !data[1]) {
		sr_info("invalid dsr restriction entry_time_ms(%d) entry_plane_cnt(%d)\n",
				data[0], data[1]);
		return NULL;
	}

	dsr = devm_kzalloc(dev, sizeof(struct exynos_dsr), GFP_KERNEL);
	if (!dsr)
		return NULL;

	dsr->decon = decon;
	dsr->entry_time_ms = data[0];
	dsr->entry_plane_cnt = data[1];

	kthread_init_worker(&dsr->worker);
	dsr->thread = kthread_run(kthread_worker_fn, &dsr->worker, "dpu_self_refresh");
	if (IS_ERR(dsr->thread)) {
		dsr->thread = NULL;
		sr_err("failed to run dpu_self_refresh thread\n");
		return NULL;
	}
	kthread_init_delayed_work(&dsr->dwork, exynos_dsr_handler);

	dsr->writeback_conn = __get_writeback_conn(decon->drm_dev);
	if (IS_ERR_OR_NULL(dsr->writeback_conn))
		return NULL;

	sr_info("display dsr is supported, entry_time_ms(%d) entry_plane_cnt(%d)\n",
			dsr->entry_time_ms, dsr->entry_plane_cnt);

	return dsr;
}

int exynos_dsr_atomic_check(void *ctx, struct drm_atomic_state *state)
{
	struct exynos_dsr *dsr = ctx;
	struct drm_crtc *crtc;
	struct drm_crtc_state *old_crtc_state, *new_crtc_state;
	struct exynos_drm_crtc_state *old_exynos_crtc_state, *new_exynos_crtc_state;
	struct drm_plane *plane;
	const struct drm_plane_state *plane_state;
	bool dsc_input = false;
	unsigned int num_planes;

	if (!dsr)
		return 0;

	crtc = &dsr->decon->crtc->base;
	new_crtc_state = drm_atomic_get_new_crtc_state(state, crtc);
	old_crtc_state = drm_atomic_get_old_crtc_state(state, crtc);
	new_exynos_crtc_state = to_exynos_crtc_state(new_crtc_state);
	old_exynos_crtc_state = to_exynos_crtc_state(old_crtc_state);
	switch (new_exynos_crtc_state->dsr_state) {
	case EXYNOS_DSR_NONE:
		if (old_exynos_crtc_state->dsr_state == EXYNOS_DSR_DSC_CWB) {
			__set_dsc_writeback(dsr, state, false);
			if (drm_atomic_helper_check_modeset(crtc->dev, state))
				return -EINVAL;
		}
		break;
	case EXYNOS_DSR_DSC_CWB:
		if (old_exynos_crtc_state->dsr_state != EXYNOS_DSR_NONE)
			return -EINVAL;

		if (new_exynos_crtc_state->wb_type != EXYNOS_WB_CWB_DSC)
			return -EINVAL;

		num_planes = hweight32(new_crtc_state->plane_mask);
		if (num_planes < dsr->entry_plane_cnt) {
			sr_debug("num_planes(%u)\n", num_planes);
			return -EINVAL;
		}
		break;
	case EXYNOS_DSR_REFRESH:
		if (old_exynos_crtc_state->dsr_state != EXYNOS_DSR_DSC_CWB)
			return -EINVAL;

		drm_atomic_crtc_state_for_each_plane_state(plane, plane_state, new_crtc_state) {
			if (!IS_PRIVATE_FB(plane_state->fb))
				continue;

			dsc_input = true;
			break;
		}
		if (!dsc_input)
			return -EINVAL;

		num_planes = hweight32(new_crtc_state->plane_mask);
		if (num_planes != 1) {
			sr_err("dsc_input(%d) but num_planes(%u)\n",
					dsc_input, num_planes);
			return -EINVAL;
		}

		new_exynos_crtc_state->in_bpc = 8;
		break;
	default:
		break;
	}

	return 0;
}

void exynos_dsr_work_reschedule(void *ctx, const struct drm_crtc_state *crtc_state)
{
	struct exynos_dsr *dsr = ctx;
	struct exynos_drm_crtc_state *exynos_crtc_state;
	unsigned int num_planes;

	if (!dsr || !crtc_state->active)
		return;

	num_planes = hweight32(crtc_state->plane_mask);
	if (num_planes < dsr->entry_plane_cnt)
		return;

	exynos_crtc_state = to_exynos_crtc_state(crtc_state);
	if (!is_exynos_mode(&exynos_crtc_state->exynos_mode, EXYNOS_MODE_VIDEO))
		return;

	if (exynos_crtc_state->dsr_state != EXYNOS_DSR_NONE)
		return;

	kthread_mod_delayed_work(&dsr->worker, &dsr->dwork,
			msecs_to_jiffies(dsr->entry_time_ms));
}

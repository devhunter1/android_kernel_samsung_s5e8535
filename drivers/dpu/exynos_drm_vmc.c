// SPDX-License-Identifier: GPL-2.0-only
/* exynos_drm_vmc.c
 *
 * Copyright (c) 2023 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */
#include <drm/drm_atomic.h>

#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/of_platform.h>
#include <linux/interrupt.h>
#include <linux/platform_device.h>
#include <linux/interrupt.h>
#include <linux/pinctrl/consumer.h>
#include <linux/hrtimer.h>

#include <drm/drm_vblank.h>

#include <exynos_display_common.h>
#include <exynos_drm_crtc.h>
#include <exynos_drm_connector.h>
#include <exynos_drm_bridge.h>
#include <exynos_drm_decon.h>
#include <exynos_drm_dsim.h>
#include <exynos_drm_dsim_sync_cmd.h>
#include <exynos_drm_dpp.h>
#include <exynos_drm_dpuf.h>
#include <exynos_drm_profiler.h>
#include <exynos_drm_debug.h>
#include <exynos_drm_vmc.h>
#include <exynos_drm_hwapg.h>
#include <exynos_drm_sfr_dma.h>
#include <samsung_drm.h>

#include <exynos_panel.h>

#include <vmc_cal.h>

#include <dpu_trace.h>
#include <soc/samsung/exynos-pmu-if.h>
#include <exynos_drm_dqe.h>

static int still_margin_ns = 2 * NSEC_PER_MSEC;
module_param(still_margin_ns, int, 0600);
MODULE_PARM_DESC(still_margin_ns, "log level for dpu vmc [default : 6]");

static int dpu_vmc_log_level = 6;
module_param(dpu_vmc_log_level, int, 0600);
MODULE_PARM_DESC(dpu_vmc_log_level, "log level for dpu vmc [default : 6]");

static bool dpu_vmc_sr_disable;
module_param(dpu_vmc_sr_disable, bool, 0600);
MODULE_PARM_DESC(dpu_vmc_sr_disable, "disable for self refresh [default: false]");

static int dpu_vmc_sr_cnt;
module_param(dpu_vmc_sr_cnt, int, 0600);
MODULE_PARM_DESC(dpu_vmc_sr_cnt, "entry count for self refresh [default: 0]");

#define vmc_info(vmc, fmt, ...)		\
dpu_pr_info(drv_name((vmc)), 0, dpu_vmc_log_level, fmt, ##__VA_ARGS__)

#define vmc_warn(vmc, fmt, ...)		\
dpu_pr_warn(drv_name((vmc)), 0, dpu_vmc_log_level, fmt, ##__VA_ARGS__)

#define vmc_err(vmc, fmt, ...)		\
dpu_pr_err(drv_name((vmc)), 0, dpu_vmc_log_level, fmt, ##__VA_ARGS__)

#define vmc_debug(vmc, fmt, ...)	\
dpu_pr_debug(drv_name((vmc)), 0, dpu_vmc_log_level, fmt, ##__VA_ARGS__)

#define VMC_STATE_FMT "state(%s) still(%s)"
#define VMC_STATE_ARG(vmc) vmc_state_string[(vmc)->state], still_state_string[(vmc)->still_state]

enum vmc_state {
	VMC_STATE_ON,
	VMC_STATE_HIBERNATION,
	VMC_STATE_OFF,
	VMC_STATE_MAX,
};

static const char vmc_state_string[][DRM_PROP_NAME_LEN] = {
	"on",
	"hiber",
	"off",
};

static const char still_state_string[][DRM_PROP_NAME_LEN] = {
	"off",
	"on",
};

struct vmc_resources {
	void __iomem *regs;
	void __iomem *pmu_regs;
	struct pinctrl *pinctrl;
	struct pinctrl_state *esync_on;
	struct pinctrl_state *esync_off;
	struct {
		bool en;
		u32 wakeup;
		u32 vsync_frame;
		u32 vsync_frame_mod;
	} irqs;
};

struct vmc_device;
struct exynos_vmc_ops {
	int (*check)(struct vmc_device *vmc ,struct drm_atomic_state *state);
	void (*set_config)(struct vmc_device *vmc, const struct drm_display_mode *mode,
				const struct exynos_display_mode *exynos_mode);
	int (*set_still_state)(struct vmc_device *vmc, enum still_state still_state);
	void (*enable)(struct vmc_device *vmc);
	void (*disable)(struct vmc_device *vmc);
	void (*enable_irqs)(struct vmc_device *vmc);
	void (*disable_irqs)(struct vmc_device *vmc);
	void (*dump)(struct vmc_device *vmc);
	void (*switching)(struct vmc_device *vmc);
	void (*reconfig)(struct vmc_device *vmc);
	void (*switch_clk)(struct vmc_device *vmc, bool lp_mode);
};

struct vmc_device {
	struct device *dev;
	struct decon_device *decon;
	spinlock_t slock;
	struct mutex lock;
	struct hrtimer still_hrtimer;
	struct kthread_work still_work;
	ktime_t still_entry_time;
	enum vmc_state state;
	enum still_state still_state;
	struct vmc_resources res;
	struct vmc_config config;
	const struct exynos_vmc_ops *ops;
	atomic64_t block_cnt;
	struct exynos_display_mode emode;
	bool first_frm_started;
	u32 emission_cnt;
	atomic_t dim_cnt;
	struct completion still_on_done;
};

static inline bool IS_VMC_ON_STATE(struct vmc_device *vmc)
{
	return vmc->state == VMC_STATE_ON;
}

inline bool IS_VMC_STILL_STATE(void *ctx)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return false;

	return vmc->still_state == STILL_STATE_ON;
}

inline bool IS_VMC_DIM(void *ctx)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return false;

	return atomic_read(&vmc->dim_cnt);
}

static int __parse_dt(struct vmc_device *vmc, struct device_node *np)
{
	if (of_property_read_u32(np, "clk_src", &vmc->config.clk_sel))
		vmc->config.clk_sel = VMC_CLK_CLK1;
	if (of_property_read_u32(np, "esync_option", &vmc->config.esync_opt))
		vmc->config.esync_opt = VMC_ESYNC_OPT0;
	return 0;
}

void __iomem *__dpu_get_pmu_vmc_addr(void)
{
	void __iomem *regs;

	if (of_have_populated_dt()) {
		struct device_node *nd;
		nd = of_find_compatible_node(NULL, NULL,
				"samsung,exynos-pmu-vmc");
		if (!nd) {
			pr_err("failed find compatible node(pmu-vmc)");
			return NULL;
		}

		regs = of_iomap(nd, 0);
		if (!regs) {
			pr_err("Failed to get pmu-vmc address.");
			return NULL;
		}
	} else {
		pr_err("failed have populated device tree");
		return NULL;
	}

	return regs;
}

static int __remap_regs(struct vmc_device *vmc)
{
	struct device *dev = vmc->dev;
	struct device_node *np = dev->of_node;
	const char *reg_name = "vmc";
	struct resource res;
	int i, ret;

	i = of_property_match_string(np, "reg-names", reg_name);
	if (i < 0) {
		vmc_info(vmc, "failed to find %s SFR region\n", reg_name);
		return 0;
	}

	ret = of_address_to_resource(np, i, &res);
	if (ret)
		return ret;

	vmc->res.regs = devm_ioremap(dev, res.start, resource_size(&res));
	if (IS_ERR_OR_NULL(vmc->res.regs)) {
		vmc_err(vmc, "failed to find %s SFR region\n", reg_name);
		return -EINVAL;
	}

	vmc->res.pmu_regs = __dpu_get_pmu_vmc_addr();

	vmc_regs_desc_init(vmc->res.regs, reg_name);

	return 0;
}

static int __get_pinctrl(struct vmc_device *vmc)
{
	int ret = 0;

	vmc->res.pinctrl = devm_pinctrl_get(vmc->dev);
	if (IS_ERR(vmc->res.pinctrl)) {
		vmc_debug(vmc, "failed to get pinctrl\n");
		ret = PTR_ERR(vmc->res.pinctrl);
		vmc->res.pinctrl = NULL;
		goto err;
	}

	vmc->res.esync_on = pinctrl_lookup_state(vmc->res.pinctrl, "vmc_esync_on");
	if (IS_ERR(vmc->res.esync_on)) {
		vmc_err(vmc, "failed to get vmc_esync_on pin state\n");
		ret = PTR_ERR(vmc->res.esync_on);
		vmc->res.esync_on = NULL;
		goto err;
	}
	vmc->res.esync_off = pinctrl_lookup_state(vmc->res.pinctrl,
			"vmc_esync_off");
	if (IS_ERR(vmc->res.esync_off)) {
		vmc_err(vmc, "failed to get vmc_esync_off pin state\n");
		ret = PTR_ERR(vmc->res.esync_off);
		vmc->res.esync_off = NULL;
		goto err;
	}

err:
	return ret;
}

static void __set_esync_pinctrl(struct vmc_device *vmc, bool en)
{
	int ret;

	if (!vmc->res.pinctrl || !vmc->res.esync_on)
		return;

	ret = pinctrl_select_state(vmc->res.pinctrl,
			en ? vmc->res.esync_on : vmc->res.esync_off);
	if (ret)
		vmc_err(vmc, "failed to control vmc ESYNC signal(%d)\n", en);
	else
		vmc_debug(vmc, "succeeded to control vmc ESYNC signal(%d)\n", en);
}

__weak
u32 decon_reg_get_idle_status(u32 id)
{
	return 0;
}

static void vmc_configure_still_dma(struct vmc_device *vmc)
{
	struct decon_device *decon = vmc->decon;
	u64 rsc_ch = decon_reg_get_rsc_ch(decon->id);
	struct exynos_drm_crtc *exynos_crtc = decon->crtc;
	struct drm_crtc *crtc = &exynos_crtc->base;
	struct drm_crtc_state *crtc_state = crtc->state;
	u32 init_sramc_mask = 0;
	int i;

	vmc_debug(vmc,
		  "reconfigure dma of last image for still, rsc:0x%016llx\n",
		  rsc_ch);

	for (i = 0; i < MAX_WIN_PER_DECON; ++i) {
		uint8_t occupancy = (rsc_ch >> (i * 4)) & 0xF;
		if ((occupancy & 0x7) == decon->id) {
			struct dpp_device *dpp = get_dpp_drvdata(i);
			struct dpuf_block *dpuf = dpp->dpuf;
			int fid = dpuf->id;

			if (!dpuf->hwapg_ctx || !dpuf->hwapg_ctx->enable)
				continue;

			exynos_hwapg_block(dpuf_to_hwapg_dst(dpuf->id),
					   DPU_HWAPG_SRC_VMC);
			dpp_restore(dpp);

			if (!(init_sramc_mask & (1 << fid))) {
				decon_reg_init_sramc(decon->id, fid);
				init_sramc_mask |= (1 << fid);
			}
		}
	}

	exynos_dqe_update(exynos_crtc->dqe, crtc_state);
	exynos_sfrdma_update(decon->id);
}

void __vmc_still_on_schedule(struct vmc_device *vmc)
{
	struct exynos_drm_crtc *exynos_crtc = vmc->decon->crtc;
	ktime_t last_vblank_time, expiry_time;

	DPU_SLICE(__func__);

	drm_crtc_vblank_count_and_time(&exynos_crtc->base, &last_vblank_time);
	expiry_time = ktime_add(last_vblank_time, vmc->still_entry_time);
	reinit_completion(&vmc->still_on_done);
	hrtimer_start(&vmc->still_hrtimer, expiry_time, HRTIMER_MODE_ABS);
	vmc_debug(vmc, "set timer"KTIME_SEC_FMT" for still_work\n",
			KTIME_SEC_ARG(expiry_time));
}

static void __still_work(struct kthread_work *work)
{
	struct vmc_device *vmc =
		container_of(work, struct vmc_device, still_work);
	struct decon_device *decon = vmc->decon;
	struct exynos_drm_crtc *exynos_crtc = decon->crtc;
	const struct exynos_drm_crtc_ops *ops = exynos_crtc->ops;
	struct dsim_device *dsim = decon_get_dsim(decon);
	int ret;

	if (!dsim) {
		vmc_err(vmc, "there is no dsi device to transfer command\n");
		return;
	}

	DPU_SLICE(__func__);

	mutex_lock(&vmc->lock);
	vmc_debug(vmc, "+"VMC_STATE_FMT"\n", VMC_STATE_ARG(vmc));

	if (vmc->state != VMC_STATE_ON) {
		vmc_warn(vmc, "cancel still work, "VMC_STATE_FMT"\n", VMC_STATE_ARG(vmc));
		goto exit;
	}

	if (!decon_reg_get_enable_windows(decon->id)) {
		vmc_warn(vmc, "no enable window, cancel still work");
		goto exit;
	}

	if (vmc->ops && vmc->ops->set_still_state) {
		ret = vmc->ops->set_still_state(vmc, STILL_STATE_ON);
		if (ret < 0)
			goto exit;
	}

	vmc_configure_still_dma(vmc);

	if (ops->update_request)
		ops->update_request(exynos_crtc);
	if (ops->get_trigger_mask)
		ops->get_trigger_mask(exynos_crtc, EXYNOS_TRIG_COMMIT);
	if (ops->wait_framestart)
		ops->wait_framestart(exynos_crtc);
	if (ops->put_trigger_mask)
		ops->put_trigger_mask(exynos_crtc, EXYNOS_TRIG_COMMIT);
	if (ops->qactive_unlock)
		ops->qactive_unlock(exynos_crtc, EXYNOS_TRIG_COMMIT);

	complete(&vmc->still_on_done);

	exynos_hwapg_unblock_all(DPU_HWAPG_SRC_VMC);

	/* Reserve additional refresh when dpu refresh is required for dimming */
	if (atomic_read(&vmc->dim_cnt) && !is_vmc_still_blocked(vmc)) {
		__vmc_still_on_schedule(vmc);
		DPU_EVENT_LOG("VMC_REFRESH", decon->crtc, 0, "dim_cnt(%d)",
				atomic_read(&vmc->dim_cnt));
	}
exit:
	vmc_debug(vmc, "-"VMC_STATE_FMT"\n", VMC_STATE_ARG(vmc));
	mutex_unlock(&vmc->lock);
}

static enum hrtimer_restart __hrtimer_callback(struct hrtimer *hrtimer)
{
	struct vmc_device *vmc = container_of(hrtimer, struct vmc_device, still_hrtimer);
	struct decon_device *decon = vmc->decon;
	struct exynos_drm_crtc *exynos_crtc = decon->crtc;

	DPU_SLICE(__func__);
	kthread_queue_work(&exynos_crtc->worker, &vmc->still_work);
	vmc_debug(vmc, "queue still_work\n");

	return HRTIMER_NORESTART;
}

__weak
u32 vmc_reg_get_vmc_en(void)
{
	return 0;
}

__weak
u32 vmc_reg_get_mask_on(void)
{
	return 1;
}

__weak
void vmc_reg_set_mask_on_force_up(u32 on)
{
	return;
}

/*
 * @60Hz
 *    V                   V
 *    |____|____|____|____|____
 *    1    2    3    4    1
 *  remainder       (0)  (1)
 *
 */
static u32 __calc_emission_count(struct vmc_device *vmc)
{
	ktime_t esync_ns;
	u32 delta = 0;
	struct vmc_config *config = &vmc->config;

	esync_ns = ktime_get();

	if (vmc->first_frm_started) {
		delta = DIV_ROUND_CLOSEST(ktime_sub(esync_ns, config->last_esync_ns),
				DIV_ROUND_UP(NSEC_PER_SEC, 240));
	}
	delta = delta ?: 1;
	vmc->emission_cnt = (vmc->emission_cnt + delta) % config->emission_num;
	config->last_esync_ns = esync_ns;

	return vmc->emission_cnt;
}

static void __vmc_te_enable_ctrl(struct vmc_device *vmc, bool reset)
{
	if (is_exynos_mode(&vmc->emode, EXYNOS_MODE_ARR))
		return;

	if (reset) {
		vmc->emission_cnt = 0;
		if (!vmc->first_frm_started) {
			vmc->first_frm_started = true;
		}
		return;
	}

	vmc->emission_cnt = __calc_emission_count(vmc);

	if (!vmc->first_frm_started || vmc->emission_cnt == 0)
		vmc_te_enable(vmc, true);
	else if (vmc->emission_cnt == 1)
		vmc_te_enable(vmc, false);
}

static irqreturn_t vmc_irq_handler(int irq, void *dev_data)
{
	struct vmc_device *vmc = dev_data;
	struct decon_device *decon = vmc->decon;
	struct exynos_drm_crtc *exynos_crtc = decon->crtc;
	u32 int_src;

	spin_lock(&vmc->slock);

	int_src = vmc_reg_get_interrupt_and_clear();

	if (int_src & VMC_IRQ_WU) {
		vmc_debug(vmc, "WU\n");
		DPU_EVENT_LOG("VMC_WU", exynos_crtc, 0, NULL);
	}

	if (int_src & VMC_IRQ_VSYNC_FRM) {
		vmc_debug(vmc, "VSYNC_FRM\n");
		__vmc_te_enable_ctrl(vmc, true);
		if (exynos_crtc && exynos_crtc->thread)
			DPU_ATRACE_TOGGLE("VMC_VSYNC_O", exynos_crtc->thread->pid);
		DPU_EVENT_LOG("VMC_VSYNC_FRM", exynos_crtc, 0, NULL);
		atomic_add_unless(&vmc->dim_cnt, -1, 0);
	}

	if (int_src & VMC_IRQ_VSYNC_FRM_MOD) {
		vmc_debug(vmc, "VSYNC_FRM_MOD\n");
		__vmc_te_enable_ctrl(vmc, false);
		if (is_exynos_mode(&vmc->emode, EXYNOS_MODE_ARR) || (vmc->emission_cnt == 1))
			exynos_drm_crtc_handle_vblank(exynos_crtc);
	}

	if (IS_ERR_OR_NULL(exynos_crtc))
		goto end;

end:
	vmc_debug(vmc, "te_en(%d), emission_cnt(%u)\n",
		vmc_reg_get_te_enable(), vmc->emission_cnt);

	spin_unlock(&vmc->slock);

	return IRQ_HANDLED;
}

static int __register_irqs(struct vmc_device *vmc)
{
	struct device *dev = vmc->dev;
	struct device_node *np = dev->of_node;
	int ret = 0;

	vmc->res.irqs.wakeup = of_irq_get_byname(np, "wakeup");
	ret = devm_request_irq(dev, vmc->res.irqs.wakeup, vmc_irq_handler,
			0, dev_name(dev), vmc);
	if (ret) {
		vmc_err(vmc, "failed to request irq\n");
		return ret;
	}
	disable_irq(vmc->res.irqs.wakeup);

	vmc->res.irqs.vsync_frame = of_irq_get_byname(np, "vsync_frm");
	ret = devm_request_irq(dev, vmc->res.irqs.vsync_frame, vmc_irq_handler,
			0, dev_name(dev), vmc);
	if (ret) {
		vmc_err(vmc, "failed to request irq\n");
		return ret;
	}
	disable_irq(vmc->res.irqs.vsync_frame);

	vmc->res.irqs.vsync_frame_mod = of_irq_get_byname(np, "vsync_frm_mod");
	ret = devm_request_irq(dev, vmc->res.irqs.vsync_frame_mod, vmc_irq_handler,
			0, dev_name(dev), vmc);
	if (ret) {
		vmc_err(vmc, "failed to request irq\n");
		return ret;
	}
	disable_irq(vmc->res.irqs.vsync_frame_mod);
	vmc->res.irqs.en = false;

	return ret;
}

static int __init_resources(struct vmc_device *vmc)
{
	int ret;

	ret = __remap_regs(vmc);
	if (ret)
		return ret;

	ret = __get_pinctrl(vmc);
	if (ret)
		return ret;

	ret = __register_irqs(vmc);
	if (ret)
		return ret;

	return 0;
}

static void __enable_irqs(struct vmc_device *vmc)
{
	if (vmc->res.irqs.en)
		return;

	//enable_irq(vmc->res.irqs.wakeup);
	enable_irq(vmc->res.irqs.vsync_frame);
	enable_irq(vmc->res.irqs.vsync_frame_mod);
	vmc->res.irqs.en = true;
}

static void __disable_irqs(struct vmc_device *vmc)
{
	if (!vmc->res.irqs.en)
		return;

	//disable_irq(vmc->res.irqs.wakeup);
	disable_irq(vmc->res.irqs.vsync_frame);
	disable_irq(vmc->res.irqs.vsync_frame_mod);
	vmc->res.irqs.en = false;
}

static int __vmc_check(struct vmc_device *vmc, struct drm_atomic_state *state)
{
	struct drm_crtc *crtc = &vmc->decon->crtc->base;
	struct drm_crtc_state *new_crtc_state =
				drm_atomic_get_new_crtc_state(state, crtc);
	struct exynos_drm_crtc_state *new_exynos_crtc_state =
				to_exynos_crtc_state(new_crtc_state);
	struct dpu_panel_timing p_timing;
	const struct exynos_display_mode *exynos_mode;
	u32 emission_num;

	exynos_mode = &new_exynos_crtc_state->exynos_mode;
	if (!is_exynos_mode(exynos_mode, EXYNOS_MODE_VHM))
		return 0;

	if (exynos_mode->esync_hz % exynos_mode->min_frame_interval_hz) {
		vmc_err(vmc, "esync_hz(%d) is not multiple of min_frame_interval_hz(%d)\n",
				exynos_mode->esync_hz, exynos_mode->min_frame_interval_hz);
		return -EINVAL;
	}
	convert_drm_mode_to_timing(&p_timing, &new_crtc_state->adjusted_mode, exynos_mode);
	emission_num = exynos_mode_get_emission_num(&new_crtc_state->adjusted_mode, exynos_mode);
	if ((p_timing.vsa + p_timing.vbp + p_timing.vactive + p_timing.vfp)
			% emission_num) {
		vmc_err(vmc, "hsync_num is not multiple of emission_num\n");
		return -EINVAL;
	}

	if (p_timing.hsa < 4) {
		vmc_err(vmc, "hsa(%u) < 4\n", p_timing.hsa);
		return -EINVAL;
	}

	return 0;
}

static void
__vmc_set_config(struct vmc_device *vmc, const struct drm_display_mode *mode,
		 const struct exynos_display_mode *exynos_mode)
{
	struct vmc_config *config = &vmc->config;
	struct exynos_display_mode *emode = &vmc->emode;

	memcpy(emode, exynos_mode, sizeof(struct exynos_display_mode));
	convert_drm_mode_to_timing(&config->p_timing, mode, emode);
	config->emission_num = exynos_mode_get_emission_num(mode, emode);

	vmc_info(vmc, "emission num(%u), esync(%d), min_frame_interval_hz(%u)\n",
		config->emission_num, emode->esync_hz, emode->min_frame_interval_hz);
}

static int
__vmc_set_still_state(struct vmc_device *vmc, enum still_state still_state)
{
	struct decon_device *decon = vmc->decon;
	struct dsim_device *dsim = decon_get_dsim(decon);
	u8 tx_data;
	int ret;

	if (vmc->still_state == still_state)
		return 0;

	tx_data = (still_state == STILL_STATE_ON) ? MIPI_DCS_STILLEN : MIPI_DCS_STILLOFF;
	/**
	 * still command is recommended being transmitted
	 * through a dedicated sync command path due to critical timing.
	 */
	ret = exynos_dcs_sync_write(dsim->dsi_device, &tx_data, sizeof(tx_data));
	if (ret < 0) {
		vmc_err(vmc, "failed to send still command(%#x)\n", tx_data);
		return ret;
	}

	vmc->still_state = still_state;
	DPU_EVENT_LOG("STILL", decon->crtc, 0, "%s", still_state_string[vmc->still_state]);
	DPU_SLICE_PRINT("%s[%s]", __func__, still_state_string[still_state]);
	vmc_debug(vmc, "req state(%s), current "VMC_STATE_FMT"\n",
			still_state_string[still_state],
			VMC_STATE_ARG(vmc));

	return 0;
}

static void __vmc_enable(struct vmc_device *vmc)
{
	vmc->config.clk_sel = VMC_CLK_CLK1;
	vmc_reg_init(&vmc->config);
	__enable_irqs(vmc);
	vmc_reg_start();

	__set_esync_pinctrl(vmc, true);

	vmc->state = VMC_STATE_ON;
	if (vmc->decon->state == DECON_STATE_INIT)
		vmc->still_state = STILL_STATE_ON;
}

static void __vmc_disable(struct vmc_device *vmc)
{
	__set_esync_pinctrl(vmc, false);

	vmc_reg_stop();
	__disable_irqs(vmc);

	vmc->state = VMC_STATE_OFF;
	vmc->first_frm_started = false;
}

static void __vmc_switching(struct vmc_device *vmc)
{
	vmc_reg_switching_init(&vmc->config);
	__enable_irqs(vmc);
	vmc_reg_start();

	__set_esync_pinctrl(vmc, true);
}

static void __vmc_reconfig(struct vmc_device *vmc)
{
	vmc_reg_set_display_size_width(&vmc->config);
}

__weak
void vmc_reg_switching_clksrc(struct vmc_config *config)
{
	return;
}

static void __vmc_switch_clk(struct vmc_device *vmc, bool lp_mode)
{
	vmc_info(vmc, "switch clock: %s -> %s\n",
			lp_mode ?  "OSC" : "RCO", lp_mode ? "RCO" : "OSC");

	vmc->config.clk_sel = lp_mode ? VMC_CLK_CLK2 : VMC_CLK_CLK1;

	vmc_reg_switching_clksrc(&vmc->config);
}

__weak
void __vmc_pmu_dump(void __iomem *regs)
{
	pr_info("%s function is not defined\n", __func__);
	return;
}

static void _vmc_dump(struct vmc_device *vmc)
{
	__vmc_pmu_dump(vmc->res.pmu_regs);
	__vmc_dump(vmc->res.regs);
}

struct exynos_vmc_ops vmc_ops = {
	.check = __vmc_check,
	.set_config = __vmc_set_config,
	.set_still_state = __vmc_set_still_state,
	.enable = __vmc_enable,
	.disable = __vmc_disable,
	.enable_irqs = __enable_irqs,
	.disable_irqs = __disable_irqs,
	.dump = _vmc_dump,
	.switching = __vmc_switching,
	.reconfig = __vmc_reconfig,
	.switch_clk = __vmc_switch_clk,
};

static ssize_t vmc_en_store(struct device *dev,
		struct device_attribute *attr, const char *buf, size_t count)
{
	struct vmc_device *vmc = dev_get_drvdata(dev);
	bool en;

	if (kstrtobool(buf, &en)) {
		vmc_err(vmc, "invalid vmc enable value\n");
		return count;
	}

	if (en)
		vmc_atomic_enable(vmc);
	else
		vmc_atomic_disable(vmc);

	return count;
}

void vmc_dump(void *ctx);
static ssize_t vmc_dump_store(struct device *dev,
		struct device_attribute *attr, const char *buf, size_t count)
{
	struct vmc_device *vmc = dev_get_drvdata(dev);
	enum vmc_state org_state;

	if (IS_ERR_OR_NULL(vmc))
		goto exit;

	mutex_lock(&vmc->lock);
	org_state = vmc->state;

	vmc->state = VMC_STATE_ON;

	vmc_dump(vmc);

	vmc->state = org_state;
	mutex_unlock(&vmc->lock);

exit:
	return count;
}

static ssize_t vmc_clksrc_show(struct device *dev,
				      struct device_attribute *attr, char *buf)
{
	struct vmc_device *vmc = dev_get_drvdata(dev);
	int ret = 0;

	mutex_lock(&vmc->lock);
	ret = scnprintf(buf, PAGE_SIZE, "%s\n", vmc->config.clk_sel ? "RCO(1)" : "OSC(0)");
	mutex_unlock(&vmc->lock);

	return ret;
}

static ssize_t vmc_clksrc_store(struct device *dev,
					struct device_attribute *attr,
					const char *buf, size_t count)
{
	struct decon_device *decon;
	struct vmc_device *vmc = dev_get_drvdata(dev);
	u32 clksrc;
	int ret;

	ret = kstrtou32(buf, 0, &clksrc);
	if (ret) {
		return ret;
	}

	vmc_info(vmc, "%s is selected as clock source\n", clksrc ? "RCO" : "OSC");

	mutex_lock(&vmc->lock);
	if (!IS_VMC_ON_STATE(vmc)) {
		vmc_info(vmc, "vmc is off\n");
		goto exit;
	}

	if (vmc->config.clk_sel == !!clksrc) {
		vmc_info(vmc, "current clock source is already %s\n",
					clksrc ? "RCO" : "OSC");
		goto exit;
	}


	decon = vmc->decon;
	if (decon->state == DECON_STATE_OFF)
		goto exit;

	hibernation_block_exit(decon->crtc->hibernation);
	__vmc_switch_clk(vmc, !!clksrc);
	hibernation_unblock(decon->crtc->hibernation);

exit:
	mutex_unlock(&vmc->lock);

	return count;
}


static DEVICE_ATTR_WO(vmc_en);
static DEVICE_ATTR_WO(vmc_dump);
static DEVICE_ATTR_RW(vmc_clksrc);

static const struct attribute *vmc_attrs[] = {
	&dev_attr_vmc_en.attr,
	&dev_attr_vmc_dump.attr,
	&dev_attr_vmc_clksrc.attr,
	NULL
};

static int vmc_probe(struct platform_device *pdev)
{
	struct vmc_device *vmc;
	struct device *dev = &pdev->dev;
	int ret;

	vmc = devm_kzalloc(dev, sizeof(struct vmc_device), GFP_KERNEL);
	if (!vmc)
		return -ENOMEM;

	vmc->dev = dev;
	ret = __parse_dt(vmc, dev->of_node);
	if (ret)
		goto err;

	ret = __init_resources(vmc);
	if (ret)
		goto err;

	spin_lock_init(&vmc->slock);
	mutex_init(&vmc->lock);

	vmc->ops = &vmc_ops;

	vmc->state = VMC_STATE_OFF;

	platform_set_drvdata(pdev, vmc);

	hrtimer_init(&vmc->still_hrtimer, CLOCK_MONOTONIC, HRTIMER_MODE_ABS_HARD);
	vmc->still_hrtimer.function = __hrtimer_callback;
	kthread_init_work(&vmc->still_work, __still_work);

	ret = sysfs_create_files(&dev->kobj, vmc_attrs);
	if (ret)
		vmc_err(vmc, "failed to create sysfs\n");

	vmc_info(vmc, "successfully probed\n");

	return 0;

err:
	vmc_err(vmc, "probe failed\n");

	return ret;

}

static void vmc_remove(struct platform_device *pdev) { }

static const struct of_device_id vmc_of_match[] = {
	{ .compatible = "samsung,exynos-vmc" },
	{},
};

struct platform_driver vmc_driver = {
	.probe		= vmc_probe,
	.remove		= vmc_remove,
	.driver		= {
		.name	= "exynos-vmc",
		.owner = THIS_MODULE,
		.of_match_table = vmc_of_match,
	},
};

bool is_vmc_still_hrtimer_active(void *ctx)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return false;

	return hrtimer_active(&vmc->still_hrtimer);
}

bool is_vmc_still_blocked(void *ctx)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return false;

	if (!mutex_is_locked(&vmc->lock)) {
		vmc_err(vmc, "try to check block w/o lock\n");
		return false;
	}

	return (atomic64_read(&vmc->block_cnt) > 0);
}

static inline bool __need_still(struct vmc_device *vmc)
{
	struct exynos_drm_crtc *exynos_crtc = vmc->decon->crtc;
	const struct exynos_drm_crtc_state *exynos_crtc_state =
		to_exynos_crtc_state(exynos_crtc->base.state);

	/* Even if already still-on, dimming scenarios require still work for refresh */
	if (vmc->still_state == STILL_STATE_ON && !exynos_crtc_state->dim_cnt)
		return false;
	if (exynos_crtc_state->skip_frameupdate)
		return false;
	if (!exynos_crtc_state->reserved_win_mask)
		return false;

	return !dpu_vmc_sr_disable && vmc->state == VMC_STATE_ON;
}

static inline void __update_still_entry_time(struct vmc_device *vmc,
                                             struct drm_crtc_state *new_crtc_state)
{
	struct exynos_drm_crtc_state *new_exynos_crtc_state;
	struct exynos_drm_connector *exynos_conn;
	const struct exynos_drm_connector_funcs *funcs;
	const struct exynos_freq_step *freq_step = NULL;
	const struct exynos_display_mode *emode;
	s64 reset_cnt = 10;

	new_exynos_crtc_state = to_exynos_crtc_state(new_crtc_state);
	exynos_conn = crtc_get_exynos_conn(new_crtc_state, DRM_MODE_CONNECTOR_DSI);
	if (!exynos_conn)
		goto exit;

	funcs =	exynos_conn->funcs;
	if (funcs->get_freq_step)
		freq_step = funcs->get_freq_step(exynos_conn,
				new_exynos_crtc_state->frame_interval_ns);

	emode = &vmc->emode;
	if (dpu_vmc_sr_cnt)
		reset_cnt = dpu_vmc_sr_cnt;
	else if (freq_step)
		reset_cnt = (s64)(freq_step->dur[0]);
	else if (is_exynos_mode(emode, EXYNOS_MODE_VHM | EXYNOS_MODE_MRR))
		reset_cnt = vmc->emode.esync_hz / emode->min_frequency;

exit:
	vmc->still_entry_time = reset_cnt * HZ2NS(vmc->emode.esync_hz) - still_margin_ns;

	if (new_exynos_crtc_state->dim_cnt && new_exynos_crtc_state->frame_interval_ns)
		vmc->still_entry_time =
			new_exynos_crtc_state->frame_interval_ns - still_margin_ns;
	vmc_debug(vmc, "still_entry_time"KTIME_MSEC_FMT"\n",
			KTIME_MSEC_ARG(vmc->still_entry_time));
}

static inline int __still_check(struct vmc_device *vmc,
                                struct drm_crtc_state *new_crtc_state)
{
	struct exynos_drm_crtc_state *new_exynos_crtc_state;
	struct exynos_drm_connector *exynos_conn;
	const struct exynos_drm_connector_funcs *funcs;

	exynos_conn = crtc_get_exynos_conn(new_crtc_state, DRM_MODE_CONNECTOR_DSI);
	if (!exynos_conn)
		return STILL_STATE_OFF;

	funcs =	exynos_conn->funcs;
	if (!funcs->check_still)
		return STILL_STATE_OFF;

	new_exynos_crtc_state = to_exynos_crtc_state(new_crtc_state);
	return funcs->check_still(exynos_conn, new_exynos_crtc_state->frame_interval_ns);
}

void vmc_te_enable(void *ctx, bool enable)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return;

	vmc_reg_set_te_enable(enable);
}

void vmc_still_block(void *ctx, bool cancel_work)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return;

	mutex_lock(&vmc->lock);
	atomic64_inc(&vmc->block_cnt);
	mutex_unlock(&vmc->lock);
	if (cancel_work) {
		DPU_SLICE(__func__);
		hrtimer_cancel(&vmc->still_hrtimer);
		kthread_cancel_work_sync(&vmc->still_work);
		vmc_debug(vmc, "cancel timer for still_work\n");
	}
}

void vmc_still_unblock(void *ctx)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return;

	mutex_lock(&vmc->lock);
	atomic64_add_unless(&vmc->block_cnt, -1, 0);
	mutex_unlock(&vmc->lock);
}

void vmc_still_on_schedule(void *ctx)
{
	struct vmc_device *vmc = ctx;
	struct exynos_drm_crtc *exynos_crtc;
	const struct exynos_drm_crtc_state *exynos_crtc_state;

	if (!vmc)
		return;

	mutex_lock(&vmc->lock);
	if (!__need_still(vmc)) {
		mutex_unlock(&vmc->lock);
		return;
	}

	exynos_crtc = vmc->decon->crtc;
	exynos_crtc_state = to_exynos_crtc_state(exynos_crtc->base.state);

	atomic_set(&vmc->dim_cnt, exynos_crtc_state->dim_cnt);
	__vmc_still_on_schedule(vmc);
	mutex_unlock(&vmc->lock);
}

void vmc_still_print_state(void *ctx, struct drm_printer *p, const struct drm_crtc_state *state)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return;

	mutex_lock(&vmc->lock);
	drm_printf(p, "\tvmc:\n");
	drm_printf(p, "\t\tstate=%s\n", vmc_state_string[vmc->state]);
	drm_printf(p, "\t\tstill=%s\n",
			still_state_string[vmc->still_state]);
	mutex_unlock(&vmc->lock);
}

void vmc_wait_for_still_on(void *ctx)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return;

	if (!wait_for_completion_timeout(&vmc->still_on_done, msecs_to_jiffies(50)))
		vmc_err(vmc, "vmc still on timeout!!!\n");
}

int vmc_atomic_check(void *ctx, struct drm_atomic_state *state)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return 0;

	if (vmc->ops && vmc->ops->check)
		return vmc->ops->check(vmc, state);

	return 0;
}

void vmc_dump(void *ctx)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return;

	if (!IS_VMC_ON_STATE(vmc)) {
		vmc_info(vmc, "vmc state is not on\n");
		return;
	}

	if (vmc->ops && vmc->ops->dump)
		vmc->ops->dump(vmc);
}

void vmc_atomic_enable(void *ctx)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return;

	if (!is_exynos_mode(&vmc->emode, EXYNOS_MODE_VHM))
		return;

	mutex_lock(&vmc->lock);
	vmc_info(vmc, "+"VMC_STATE_FMT"\n", VMC_STATE_ARG(vmc));
	if (IS_VMC_ON_STATE(vmc))
		goto exit;

	if (vmc->ops && vmc->ops->enable)
		vmc->ops->enable(vmc);

	DPU_EVENT_LOG("VMC_ENABLED", vmc->decon->crtc, 0, NULL);
exit:
	vmc_info(vmc, "-"VMC_STATE_FMT"\n", VMC_STATE_ARG(vmc));
	mutex_unlock(&vmc->lock);
}

void vmc_atomic_disable(void *ctx)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return;

	mutex_lock(&vmc->lock);
	vmc_info(vmc, "+"VMC_STATE_FMT"\n", VMC_STATE_ARG(vmc));
	if (vmc->state == VMC_STATE_OFF)
		goto exit;

	if (vmc->ops && vmc->ops->disable)
		vmc->ops->disable(vmc);

	atomic_set(&vmc->dim_cnt, 0);
	DPU_EVENT_LOG("VMC_DISABLED", vmc->decon->crtc, 0, NULL);
exit:
	vmc_info(vmc, "-"VMC_STATE_FMT"\n", VMC_STATE_ARG(vmc));
	mutex_unlock(&vmc->lock);
}

void vmc_atomic_exit_hiber(void *ctx)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return;

	mutex_lock(&vmc->lock);
	if (vmc->state != VMC_STATE_HIBERNATION) {
		vmc_err(vmc, "can't exit hiber)"VMC_STATE_FMT"\n",
				VMC_STATE_ARG(vmc));
		goto exit;
	}

	if (vmc->ops && vmc->ops->enable_irqs)
		vmc->ops->enable_irqs(vmc);

	vmc->state = VMC_STATE_ON;
exit:
	mutex_unlock(&vmc->lock);
}

void vmc_atomic_enter_hiber(void *ctx)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return;

	mutex_lock(&vmc->lock);
	if (vmc->state != VMC_STATE_ON) {
		vmc_err(vmc, "can't enter hiber)"VMC_STATE_FMT"\n",
				VMC_STATE_ARG(vmc));
		goto exit;
	}

	if (vmc->still_state == STILL_STATE_OFF)
		vmc_err(vmc, "try to enter hiber w/o still on!\n");

	if (vmc->ops && vmc->ops->disable_irqs)
		vmc->ops->disable_irqs(vmc);

	vmc->state = VMC_STATE_HIBERNATION;
	atomic_set(&vmc->dim_cnt, 0);
exit:
	mutex_unlock(&vmc->lock);
}

void vmc_atomic_switching_prepare(void *ctx, struct drm_atomic_state *old_state)
{
	/* in this case, still off should be sent to general cmd but not used. */
	vmc_atomic_still_update(ctx, old_state);
}

void vmc_atomic_switching(void *ctx, bool en)
{
	struct vmc_device *vmc = ctx;
	struct decon_device *decon;

	if (!vmc)
		return;

	decon = vmc->decon;

	mutex_lock(&vmc->lock);
	vmc_debug(vmc, "+"VMC_STATE_FMT"\n", VMC_STATE_ARG(vmc));

	if (en) {
		if (IS_VMC_ON_STATE(vmc)) {
			vmc_info(vmc, "already enabled\n");
			goto exit;
		}

		if (vmc->ops && vmc->ops->enable)
			vmc->ops->switching(vmc);
	} else {
		if (vmc->state == VMC_STATE_OFF) {
			vmc_info(vmc, "already disabled\n");
			goto exit;
		}

		if (vmc->ops && vmc->ops->disable)
			vmc->ops->disable(vmc);
	}

	DPU_EVENT_LOG("VMC_SWITCHING", decon->crtc, 0, NULL);
	vmc_debug(vmc, "-"VMC_STATE_FMT"\n", VMC_STATE_ARG(vmc));
exit:
	mutex_unlock(&vmc->lock);
}

void vmc_atomic_reconfig(void *ctx)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return;

	if (is_exynos_mode(&vmc->emode, EXYNOS_MODE_ARR))
		return;

	mutex_lock(&vmc->lock);
	if (!IS_VMC_ON_STATE(vmc)) {
		mutex_unlock(&vmc->lock);
		return;
	}

	vmc_info(vmc, "+"VMC_STATE_FMT"\n", VMC_STATE_ARG(vmc));
	if (vmc->ops && vmc->ops->reconfig)
		vmc->ops->reconfig(vmc);

	DPU_EVENT_LOG("VMC_RECONFIG", vmc->decon->crtc, 0, NULL);
	mutex_unlock(&vmc->lock);
}

void vmc_atomic_switch_clk(void *ctx, bool lp_mode)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return;

	mutex_lock(&vmc->lock);
	if (!IS_VMC_ON_STATE(vmc)) {
		mutex_unlock(&vmc->lock);
		return;
	}

	vmc_info(vmc, "+"VMC_STATE_FMT"\n", VMC_STATE_ARG(vmc));

	if ((bool)vmc->config.clk_sel == lp_mode) {
		vmc_info(vmc, "current clock source is already %s\n",
					lp_mode ? "RCO" : "OSC");
		goto exit;
	}

	if (vmc->ops && vmc->ops->switch_clk)
		vmc->ops->switch_clk(vmc, lp_mode);

	DPU_EVENT_LOG("VMC_CLKSRC", vmc->decon->crtc, 0,
			"[%s]", lp_mode ? "RCO" : "OSC");

exit:
	vmc_info(vmc, "-"VMC_STATE_FMT"\n", VMC_STATE_ARG(vmc));
	mutex_unlock(&vmc->lock);
}

void vmc_atomic_set_config(void *ctx,
                           const struct drm_display_mode *mode,
                           const struct exynos_display_mode *exynos_mode)
{
	struct vmc_device *vmc = ctx;

	if (!vmc)
		return;

	if (!is_exynos_mode(exynos_mode, EXYNOS_MODE_VHM))
		return;

	if (vmc->ops && vmc->ops->set_config)
		vmc->ops->set_config(vmc, mode, exynos_mode);
}

void vmc_atomic_still_update(void *ctx, struct drm_atomic_state *old_state)
{
	struct vmc_device *vmc = ctx;
	struct exynos_drm_crtc *exynos_crtc;
	struct drm_crtc_state *new_crtc_state;
	struct exynos_drm_crtc_state *new_exynos_crtc_state;
	enum still_state still_state;

	if (!vmc)
		return;

	exynos_crtc = vmc->decon->crtc;

	new_crtc_state = drm_atomic_get_new_crtc_state(old_state, &exynos_crtc->base);
	new_exynos_crtc_state = to_exynos_crtc_state(new_crtc_state);
	if (!new_exynos_crtc_state->reserved_win_mask)
		return;

	__update_still_entry_time(vmc, new_crtc_state);
	still_state = __still_check(vmc, new_crtc_state);

	mutex_lock(&vmc->lock);
	if (vmc->ops && vmc->ops->set_still_state)
		vmc->ops->set_still_state(vmc, still_state);
	mutex_unlock(&vmc->lock);
}

void *vmc_register(struct decon_device *decon)
{
	struct platform_device *vmc_pdev;
	struct device_node *vmc_np;
	struct vmc_device *vmc = NULL;

	vmc_np = of_parse_phandle(decon->dev->of_node, "vmc", 0);
	if (!vmc_np)
		return NULL;

	vmc_pdev = of_find_device_by_node(vmc_np);
	if (vmc_pdev)
		vmc = platform_get_drvdata(vmc_pdev);
	of_node_put(vmc_np);

	if (!vmc_pdev || !vmc)
		return NULL;

	vmc->decon = decon;
	init_completion(&vmc->still_on_done);
	atomic_set(&vmc->dim_cnt, 0);

	vmc_info(vmc, "decon%d display path will operate through the control of VMC\n", decon->id);

	return vmc;
}

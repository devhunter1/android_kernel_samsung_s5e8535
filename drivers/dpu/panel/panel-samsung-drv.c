// SPDX-License-Identifier: GPL-2.0-only
/*
 * MIPI-DSI based Samsung common panel driver.
 *
 * Copyright (c) 2019 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/debugfs.h>
#include <linux/init.h>
#include <linux/of_platform.h>
#include <linux/of_gpio.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regulator/consumer.h>
#include <linux/string.h>

#include <drm/drm_panel.h>
#include <drm/drm_encoder.h>
#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_edid.h>
#include <drm/drm_print.h>

#include <exynos_drm_decon.h>
#include <exynos_drm_dsim.h>
#include <exynos_display_common.h>
#include <exynos_drm_self_refresh.h>
#include "../exynos_drm_crtc.h"
#include "../exynos_drm_connector.h"
#include "../exynos_drm_tui.h"
#include "../exynos_drm_dqe.h"
#include "panel-samsung-drv.h"
#include "../exynos_drm_dsc.h"
#include "../exynos_drm_freq_hop.h"

#include <samsung_drm.h>

static int panel_log_level = 6;
module_param(panel_log_level, int, 0644);
MODULE_PARM_DESC(panel_log_level, "log level for panel drv [default : 6]");

int get_panel_log_level(void)
{
	return panel_log_level;
}
EXPORT_SYMBOL(get_panel_log_level);

#include <video/of_display_timing.h>

struct edid panel_edid;

const char exynos_panel_state_string[][DRM_PROP_NAME_LEN] = {
	"init",
	"on",
	"idle",
	"off",
};

/* string should sync-up with exynos_panel_cmd enum in panel-samsung-drv.h */
const char exynos_panel_cmd_string[][DRM_PROP_NAME_LEN] = {
	"exynos,on-cmds",
	"exynos,disp-on-cmds",
	"exynos,off-cmds",
	"exynos,pre-pps-cmds",
	"exynos,pps-cmds",
	"exynos,post-pps-cmds",
	"exynos,mres-cmds",
	"exynos,vref-cmds",
	"exynos,tectrl-cmds",
	"exynos,lp-mode-cmds",
	"exynos,panel-close-cmds",
	"exynos,panel-open-cmds",
	"exynos,mode-switch-cmds",
	"exynos,freq-step-change-cmds",
	"exynos,panel-partial-upd-cmds",
	"exynos,panel-hopping-cmds",
	"cmd:out-of-range",
};

static bool __bq_is_empty(struct brightness_queue *bq)
{
	return ((bq->front == bq->rear) ? true : false);
}

static bool __bq_is_full(struct brightness_queue *bq)
{
	return ((bq->front == ((bq->rear + 1) % bq->fsz)) ? true : false);
}

static u32 __bq_top(struct brightness_queue *bq)
{
	return __bq_is_empty(bq) ? UINT_MAX : bq->queue[bq->front];
}

static void __bq_delq(struct brightness_queue *bq)
{
	if (!__bq_is_empty(bq))
		bq->front = (bq->front + 1) % bq->fsz;
}

static void __bq_addq(struct brightness_queue *bq, u32 data)
{
	if (__bq_is_full(bq))
		__bq_delq(bq);

	bq->queue[bq->rear] = data;
	bq->rear = (bq->rear + 1) % bq->fsz;
}

static u32 __bq_pull(struct brightness_queue *bq)
{
	u32 val = __bq_top(bq);

	__bq_delq(bq);
	return val;
}

static u32 __bq_flush(struct brightness_queue *bq)
{
	int rear = (bq->rear == 0) ? bq->fsz : bq->rear;
	u32 val = bq->queue[(rear - 1) % bq->fsz];

	bq->front = bq->rear;
	return val;
}

static void __bq_reset(struct brightness_queue *bq, int fsz)
{
	bq->front = 0;
	bq->rear = 0;
	bq->fsz = fsz + 1;
}

static u32 __bq_count(struct brightness_queue *bq)
{
	return (bq->rear >= bq->front) ? bq->rear - bq->front :
		bq->fsz + bq->rear - bq->front;
}

static inline bool is_emul_mode(struct exynos_panel *ctx)
{
	struct mipi_dsi_device *dsi;
	struct dsim_device *dsim;

	dsi = to_mipi_dsi_device(ctx->dev);
	if (!dsi || !dsi->host)
		return false;

	dsim = host_to_dsi(dsi->host);

	return dsim->emul_mode;
}

static inline struct exynos_drm_crtc *
exynos_panel_get_exynos_crtc(struct exynos_panel *ctx)
{
	struct drm_encoder *encoder = ctx->exynos_bridge.base.encoder;

	if (!encoder || !encoder->crtc)
		return NULL;

	return to_exynos_crtc(encoder->crtc);
}

static int exynos_panel_parse_gpios(struct exynos_panel *ctx)
{
	struct device *dev = ctx->dev;
	bool panel_reconfigure = false;
	int ret = 0;
	u32 val = 0;

	panel_debug(ctx, "+\n");

	if (IS_ENABLED(CONFIG_BOARD_EMULATOR) || is_emul_mode(ctx)) {
		panel_info(ctx, "no reset/enable pins on emulator\n");
		return 0;
	}

	ctx->reset_gpio = devm_gpiod_get(dev, "reset", GPIOD_ASIS);
	if (IS_ERR(ctx->reset_gpio)) {
		panel_err(ctx, "failed to get reset-gpios %ld",
				PTR_ERR(ctx->reset_gpio));
		return PTR_ERR(ctx->reset_gpio);
	}

	ctx->enable_gpio = devm_gpiod_get_optional(dev, "enable", GPIOD_OUT_LOW);
	ctx->vddi_gpio = devm_gpiod_get_optional(dev, "vddi", GPIOD_ASIS);
	ctx->vpos_gpio = devm_gpiod_get_optional(dev, "vpos", GPIOD_ASIS);
	ctx->vneg_gpio = devm_gpiod_get_optional(dev, "vneg", GPIOD_ASIS);

	mutex_lock(&ctx->mode_lock);

	ret = of_property_read_u32(dev->of_node, "panel-reconfigure", &val);
	/* if ret == -EINVAL, property is not existed */
	if (ret == 0 && val == 1) {
		panel_info(ctx, "panel is set to be reconfigured again.\n");
		panel_reconfigure = true;
	}

	if (gpiod_get_raw_value(ctx->reset_gpio) > 0) {
		if (panel_reconfigure)
			ctx->state = EXYNOS_PANEL_STATE_OFF;
		else {
			ctx->state = EXYNOS_PANEL_STATE_ON;
			ctx->panel.enabled = true;
			ctx->panel.prepared = true;
		}
	} else {
		ctx->state = EXYNOS_PANEL_STATE_OFF;
		gpiod_direction_output(ctx->reset_gpio, 0);
		gpiod_direction_output(ctx->vpos_gpio, 0);
		gpiod_direction_output(ctx->vddi_gpio, 0);
		gpiod_direction_output(ctx->vneg_gpio, 0);
	}
	mutex_unlock(&ctx->mode_lock);

	panel_debug(ctx, "-\n");

	return 0;
}

static int exynos_panel_parse_regulators(struct exynos_panel *ctx)
{
	struct device *dev = ctx->dev;

	ctx->vddi = devm_regulator_get_optional(dev, "vddi");
	if (IS_ERR(ctx->vddi)) {
		if (PTR_ERR(ctx->vddi) == -EPROBE_DEFER)
			return -EPROBE_DEFER;
		panel_warn(ctx, "optional : no vddi.\n");
		ctx->vddi = NULL;
	}

	ctx->vddr = devm_regulator_get_optional(dev, "vddr");
	if (IS_ERR(ctx->vddr)) {
		if (PTR_ERR(ctx->vddr) == -EPROBE_DEFER)
			return -EPROBE_DEFER;
		panel_warn(ctx, "optional : no vddr.\n");
		ctx->vddr = NULL;
	}

	ctx->vci = devm_regulator_get_optional(dev, "vci");
	if (IS_ERR(ctx->vci)) {
		if (PTR_ERR(ctx->vci) == -EPROBE_DEFER)
			return -EPROBE_DEFER;
		panel_warn(ctx, "optional : no vci.\n");
		ctx->vci = NULL;
	}

	ctx->blrdev = devm_regulator_get_optional(dev, "blrdev");
	if (IS_ERR(ctx->blrdev)) {
		if (PTR_ERR(ctx->blrdev) == -EPROBE_DEFER)
			return -EPROBE_DEFER;
		panel_warn(ctx, "optional : no blrdev.\n");
		ctx->blrdev = NULL;
	}

	mutex_lock(&ctx->mode_lock);
	if (is_panel_active(ctx)) {
		if (ctx->vddi != NULL && regulator_enable(ctx->vddi))
			panel_warn(ctx, "vddi enable failed\n");

		if (ctx->vddr != NULL && regulator_enable(ctx->vddr))
			panel_warn(ctx, "vddr enable failed\n");

		if (ctx->vci != NULL && regulator_enable(ctx->vci))
			panel_warn(ctx, "vci enable failed\n");
	}
	mutex_unlock(&ctx->mode_lock);

	return 0;
}

#define PANEL_ID_READ_SIZE	3
static int exynos_panel_read_id(struct exynos_panel *ctx)
{
	struct mipi_dsi_device *dsi = to_mipi_dsi_device(ctx->dev);
	char buf[4] = {0, };
	int ret;

	ret = mipi_dsi_dcs_read(dsi, MIPI_DCS_GET_DISPLAY_ID, buf,
			PANEL_ID_READ_SIZE);
	if (ret != PANEL_ID_READ_SIZE) {
		panel_warn(ctx, "Unable to read panel id (%d)\n", ret);
		return ret;
	}
	panel_info(ctx, "read panel buf(0x%x%x%x%x)\n", buf[3], buf[2], buf[1], buf[0]);

	return 0;
}

int exynos_panel_set_power(struct exynos_panel *ctx, bool on)
{
	int ret;

	if (IS_ENABLED(CONFIG_BOARD_EMULATOR) || is_emul_mode(ctx))
		return 0;

	if (on) {
		if (ctx->enable_gpio) {
			gpiod_set_value(ctx->enable_gpio, 1);
			usleep_range(10000, 11000);
		}

		if (ctx->vddi) {
			ret = regulator_enable(ctx->vddi);
			if (ret) {
				panel_err(ctx, "vddi enable failed\n");
				return ret;
			}
			usleep_range(5000, 6000);
		}

		if (ctx->vddi_gpio) {
			gpiod_set_value(ctx->vddi_gpio, 1);
			usleep_range(2000, 3000);
		}


		if (ctx->vddr) {
			ret = regulator_enable(ctx->vddr);
			if (ret) {
				panel_err(ctx, "vddr enable failed\n");
				return ret;
			}
		}

		if (ctx->vci) {
			ret = regulator_enable(ctx->vci);
			if (ret) {
				panel_err(ctx, "vci enable failed\n");
				return ret;
			}
		}

		if (ctx->vpos_gpio) {
			gpiod_set_value(ctx->vpos_gpio, 1);
			usleep_range(2000, 3000);
		}

		if (ctx->vneg_gpio) {
			gpiod_set_value(ctx->vneg_gpio, 1);
			usleep_range(15000, 16000);
		}

		if (ctx->blrdev) {
			ret = regulator_set_mode(ctx->blrdev, REGULATOR_MODE_NORMAL);
			if (ret)
				panel_err(ctx, "blrdev enabled failed\n");
		}
	} else {
		if (ctx->blrdev) {
			ret = regulator_set_mode(ctx->blrdev, REGULATOR_MODE_STANDBY);
			if (ret)
				panel_err(ctx, "blrdev disabled failed\n");
		}

		gpiod_set_value(ctx->reset_gpio, 0);

		if (ctx->enable_gpio)
			gpiod_set_value(ctx->enable_gpio, 0);

		if (ctx->vddr) {
			ret = regulator_disable(ctx->vddr);
			if (ret) {
				panel_err(ctx, "vddr disable failed\n");
				return ret;
			}
		}

		if (ctx->vddi) {
			ret = regulator_disable(ctx->vddi);
			if (ret) {
				panel_err(ctx, "vddi disable failed\n");
				return ret;
			}
		}

		if (ctx->vci > 0) {
			ret = regulator_disable(ctx->vci);
			if (ret) {
				panel_err(ctx, "vci disable failed\n");
				return ret;
			}
		}
	}

	ctx->bl->props.power = on ? FB_BLANK_UNBLANK : FB_BLANK_POWERDOWN;

	return 0;
}
EXPORT_SYMBOL(exynos_panel_set_power);

int exynos_panel_get_modes(struct drm_panel *panel, struct drm_connector *conn)
{
	struct exynos_panel *ctx = to_exynos_panel(panel);
	const struct exynos_panel_mode *pmode;
	struct drm_display_mode *mode;
	int num_added_modes = 0;
	int i;

	panel_debug(ctx, "+\n");

	for_each_panel_normal_mode(ctx->desc, pmode, i) {
		if (pmode->mode.type == EXYNOS_DRM_MODE_TYPE_IDLE) {
			ctx->desc->idle_mode = pmode;
			continue;
		}

		mode = drm_mode_duplicate(conn->dev, &pmode->mode);
		if (!mode) {
			panel_err(ctx, "failed to add mode %s\n", pmode->mode.name);
			return -ENOMEM;
		}

		drm_mode_probed_add(conn, mode);

		panel_debug(ctx, "added display mode: %s\n", mode->name);

		if ((mode->type & DRM_MODE_TYPE_PREFERRED))
			panel_debug(ctx, "preferred display mode: %s\n", mode->name);

		++num_added_modes;
	}

	panel_debug(ctx, "-\n");

	return num_added_modes;
}
EXPORT_SYMBOL(exynos_panel_get_modes);

static int exynos_get_brightness(struct backlight_device *bl)
{
	struct exynos_panel *ctx = bl_get_data(bl);
	u16 brightness;
	int ret = 0;

	mutex_lock(&ctx->mode_lock);
	if (!is_panel_enabled(ctx)) {
		panel_err(ctx, "panel is not enabled\n");
		ret = -EPERM;
		goto out;
	}

	ret = exynos_dcs_get_brightness(ctx, &brightness);
	if (ret < 0)
		goto out;

	ret = brightness;
out:
	mutex_unlock(&ctx->mode_lock);

	return ret;
}

static u32 __map_br_to_weight_br(struct exynos_panel *ctx, uint64_t brightness)
{
	struct brightness_desc *br_desc = &ctx->desc->brightness;
	u32 max, min, br;

	max = br_desc->max;
	min = br_desc->min;

	if (min) {
		if (brightness == 0)
			br = 0;
		else {
			br = (max - min) / 254;
			br *= (((u32)brightness ?: 1) - 1);
			br += min;
		}
	} else
		br = (max * (u32)brightness) / 255;

	return br;
}

static void
__update_brightness_internal(struct exynos_panel *ctx, uint64_t brightness, bool sync_path)
{
	const struct exynos_panel_funcs *exynos_panel_func;
	u32 new_br = (u32)brightness;
	int ret = 0;

	exynos_panel_func = ctx->func_set->exynos_panel_func;
	if (exynos_panel_func && exynos_panel_func->set_brightness)
		ret = exynos_panel_func->set_brightness(ctx, new_br, sync_path);
	else
		ret = exynos_dcs_set_brightness(ctx, new_br);

	if (!ret)
		ctx->desc->brightness.cur = new_br;

	panel_debug(ctx, "cur_br(%d)\n", new_br);
}

static int __create_dimming_map(struct exynos_panel *ctx, u32 dst)
{
	struct brightness_desc *br_desc = &ctx->desc->brightness;
	struct brightness_queue *bq = &br_desc->dimq;
	int i, dir, sz;
	u32 src, new;

	src = br_desc->cur;
	sz = bq->fsz - 1;
	dir = dst - src;

	if (dir == 0)
		return dir;

	if (!__bq_is_empty(bq))
		__bq_flush(bq);

	if (sz <= 0 || !br_desc->enable_dimming)
		goto exit;

	__bq_addq(bq, src);
	for (i = 1; i < sz - 1; ++i) {
		new = (u32)(src + (dir * 1000 / sz * i / 1000));
		__bq_addq(bq, new);
	}

exit:
	__bq_addq(bq, dst);

	return dir;
}

static void __notify_brightness_count(struct exynos_panel *ctx, u32 cnt, u32 full_bq_cnt)
{
	struct drm_crtc *crtc = ctx->exynos_bridge.base.encoder->crtc;

	if (crtc) {
		struct exynos_drm_crtc *exynos_crtc = to_exynos_crtc(crtc);

		exynos_self_refresh_set_dimming_cnt(exynos_crtc->self_refresh, cnt, full_bq_cnt);
	}
}

static int exynos_update_status(struct backlight_device *bl)
{
	struct exynos_panel *ctx = bl_get_data(bl);
	struct brightness_desc *br_desc = &ctx->desc->brightness;
	int brightness = bl->props.brightness;
	int ret = 0;

	panel_debug(ctx, "br: %d, max br: %d\n", brightness,
		bl->props.max_brightness);

	mutex_lock(&ctx->mode_lock);

	/* check if backlight is forced off */
	if (bl->props.power != FB_BLANK_UNBLANK)
		brightness = 0;

	/* To Do :
	 * If the max step of linux bl device is changed to other than bigger 255,
	 * then it needs to be fixed.
	 */
	if (!is_panel_enabled(ctx)) {
		panel_err(ctx, "panel is not enabled\n");
		ret = -EPERM;
		goto exit;
	}

	if (__create_dimming_map(ctx, __map_br_to_weight_br(ctx, brightness)) == 0)
		goto exit;

	if (br_desc->enable_dimming)
		__notify_brightness_count(ctx, __bq_count(&br_desc->dimq),
				__bq_count(&br_desc->dimq));
	else
		__update_brightness_internal(ctx, (uint64_t)__bq_pull(&br_desc->dimq), false);

exit:
	mutex_unlock(&ctx->mode_lock);
	return ret;
}

static const struct backlight_ops exynos_backlight_ops = {
	.get_brightness = exynos_get_brightness,
	.update_status = exynos_update_status,
};

static void exynos_panel_connector_print_state(struct drm_printer *p,
		const struct exynos_drm_connector_state *exynos_conn_state)
{
	const struct exynos_drm_connector *exynos_conn =
		to_exynos_connector(exynos_conn_state->base.connector);
	struct exynos_panel *ctx = exynos_connector_to_panel(exynos_conn);
	const struct exynos_panel_desc *desc = ctx->desc;
	const struct brightness_desc *br_desc = &ctx->desc->brightness;

	mutex_lock(&ctx->mode_lock);
	drm_printf(p, "\tstate: %s\n", exynos_panel_state_string[ctx->state]);
	if (ctx->current_mode) {
		const struct drm_display_mode *m = &ctx->current_mode->mode;

		drm_printf(p, "\tcurrent mode: %s\n", m->name);
	}
	drm_printf(p, "\tadjusted_fps: %d\n", ctx->adjusted_fps);
	mutex_unlock(&ctx->mode_lock);

	drm_printf(p, "\tbrightness: [%u, %u] curr: %u user_req: %u\n",
			br_desc->min, br_desc->max, br_desc->cur,
			exynos_conn_state->panel_brightness_level);
	drm_printf(p, "\tluminance: [%u, %u] avg: %u\n",
			desc->min_luminance, desc->max_luminance,
			desc->max_avg_luminance);
	drm_printf(p, "\thdr_formats: 0x%x\n", desc->hdr_formats);
}

int exynos_drm_cmdset_add(struct exynos_panel *ctx, u8 type, size_t size,
			  const u8 *data)
{
	u8 *buf;
	int index;
	struct mipi_dsi_device *dsi;
	struct dsim_device *dsim;

	if (data == NULL || size <= 0)
		return -EINVAL;

	if (exynos_mipi_dsi_packet_format_is_read(type))
		return -EINVAL;

	dsi = to_mipi_dsi_device(ctx->dev);
	dsim = host_to_dsi(dsi->host);
	if (ctx->cmdset_msg_total >= MAX_CMDSET_NUM ||
	    ctx->cmdset_payload_total + size >= dsim->g_cmd_sram) {
		panel_err(ctx, "Command set buffer is full\n");
		return -EINVAL;
	}

	buf = kzalloc(sizeof(u8) * size, GFP_KERNEL);
	if (buf == NULL)
		return -ENOMEM;

	memcpy(buf, data, size);
	index = ctx->cmdset_msg_total++;
	ctx->msg[index].type = type;
	ctx->msg[index].tx_buf = buf;
	ctx->msg[index].tx_len = size;
	ctx->cmdset_payload_total += size;

	panel_debug(ctx, "%d msgs, %d payload\n",
		 ctx->cmdset_msg_total, ctx->cmdset_payload_total);

	return 0;
}
EXPORT_SYMBOL(exynos_drm_cmdset_add);

int exynos_drm_cmdset_cleanup(struct exynos_panel *ctx)
{
	int i;
	int msg_total = ctx->cmdset_msg_total;

	panel_debug(ctx, "msg:%d\n", ctx->cmdset_msg_total);

	for (i = 0; i < msg_total; i++) {
		if (ctx->msg[i].tx_buf != NULL)
			kfree(ctx->msg[i].tx_buf);
		ctx->msg[i].tx_buf = NULL;
		ctx->msg[i].type = 0;
		ctx->msg[i].tx_len = 0;
	}
	ctx->cmdset_msg_total = 0;
	ctx->cmdset_payload_total = 0;

	panel_debug(ctx, "-\n");

	return 0;
}
EXPORT_SYMBOL(exynos_drm_cmdset_cleanup);

int exynos_drm_cmdset_flush(struct exynos_panel *ctx, bool wait_vsync,
							bool wait_fifo)
{
	int ret;
	struct mipi_dsi_device *dsi = to_mipi_dsi_device(ctx->dev);
	struct mipi_dsi_msg *msg_head;

	if (!ctx->cmdset_msg_total) {
		panel_err(ctx, "there is no MIPI command to transfer\n");
		return -EINVAL;
	}

	msg_head = ctx->msg;
	if (dsi->mode_flags & MIPI_DSI_MODE_LPM)
		msg_head->flags |= MIPI_DSI_MSG_USE_LPM;

	ret = dsim_host_cmdset_transfer(dsi->host, ctx->msg, ctx->cmdset_msg_total,
									wait_vsync, wait_fifo);
	if (ret < 0)
		panel_err(ctx, "failed to tx command set data\n");

	ret = exynos_drm_cmdset_cleanup(ctx);
	if (ret < 0)
		panel_err(ctx, "failed to cleanup command set data\n");

	return ret;
}
EXPORT_SYMBOL(exynos_drm_cmdset_flush);

int exynos_drm_cmdset_sync_flush(struct exynos_panel *ctx)
{
	int ret;
	struct mipi_dsi_device *dsi = to_mipi_dsi_device(ctx->dev);
	struct mipi_dsi_msg *msg_head;

	if (!ctx->cmdset_msg_total) {
		panel_err(ctx, "there is no MIPI sync command to transfer\n");
		return -EINVAL;
	}

	msg_head = ctx->msg;
	if (dsi->mode_flags & MIPI_DSI_MODE_LPM)
		msg_head->flags |= MIPI_DSI_MSG_USE_LPM;

	ret = dsim_sync_host_cmdset_transfer(dsi->host, ctx->msg, ctx->cmdset_msg_total,
									false, false);
	if (ret < 0)
		panel_err(ctx, "failed to tx sync command set data\n");

	ret = exynos_drm_cmdset_cleanup(ctx);
	if (ret < 0)
		panel_err(ctx, "failed to cleanup sync command set data\n");

	return ret;
}
EXPORT_SYMBOL(exynos_drm_cmdset_sync_flush);

static int
exynos_panel_connector_set_property(struct exynos_drm_connector *exynos_conn,
			struct exynos_drm_connector_state *exynos_conn_state,
			struct drm_property *property, uint64_t val)
{
	const struct exynos_drm_properties *p =
		dev_get_exynos_props(exynos_conn->base.dev);

	if (property == p->backlight_level)
		exynos_conn_state->panel_brightness_level = val;

	return 0;
}

static int
exynos_panel_connector_get_property(struct exynos_drm_connector *exynos_conn,
			const struct exynos_drm_connector_state *exynos_conn_state,
			struct drm_property *property, uint64_t *val)
{
	struct exynos_panel *ctx = exynos_connector_to_panel(exynos_conn);
	const struct exynos_drm_properties *p =
		dev_get_exynos_props(exynos_conn->base.dev);

	if (property == p->max_luminance)
		*val = ctx->desc->max_luminance;
	else if (property == p->max_avg_luminance)
		*val = ctx->desc->max_avg_luminance;
	else if (property == p->min_luminance)
		*val = ctx->desc->min_luminance;
	else if (property == p->hdr_formats)
		*val = ctx->desc->hdr_formats;
	else if (property == p->adjusted_fps) {
		mutex_lock(&ctx->mode_lock);
		*val = ctx->adjusted_fps;
		mutex_unlock(&ctx->mode_lock);
	}
	else if (property == p->backlight_level)
		*val = exynos_conn_state->panel_brightness_level;
	else
		return -EINVAL;

	return 0;
}

#define PANEL_QUERY_CMD_COUNT	3
/*
 * - MIPI_DCS_GET_ERROR_COUNT_ON_DSI
 * : The display module returns the number of corrupted packets previously
 *   received on the DSI link.
 *
 * - MIPI_DCS_GET_POWER_MODE
 * : The display module returns the current power mode.
 *   D2 : display off/on
 *   D3 : normal mode off/on
 *   D4 : sleep mode on/off ('0' = sleep mode on, '1' = sleep mode off)
 *   D5 : partial mode off/on
 *   D6 : idle mode off/on
 *
 * - MIPI_DCS_GET_SIGNAL_MODE
 * : The display module returns the Display Signal Mode.
 *   D0 : error on dsi
 *   D6 : TE output mode
 *   D7 : TE off/on
 */
static void
exynos_panel_connector_query_status(struct exynos_drm_connector *exynos_conn)
{
	struct exynos_panel *ctx = exynos_connector_to_panel(exynos_conn);
	struct mipi_dsi_device *dsi = to_mipi_dsi_device(ctx->dev);
	u32 i;
	u8 dcs_cmd[PANEL_QUERY_CMD_COUNT] = {MIPI_DCS_GET_ERROR_COUNT_ON_DSI,
			MIPI_DCS_GET_POWER_MODE, MIPI_DCS_GET_SIGNAL_MODE};
	char status[PANEL_QUERY_CMD_COUNT];
	int ret[PANEL_QUERY_CMD_COUNT];
	struct dsim_device *dsim = host_to_dsi(dsi->host);

	mutex_lock(&ctx->mode_lock);
	if (!is_panel_active(ctx)) {
		panel_info(ctx, "panel is not enabled\n");
		goto out;
	}

	if (dsim->emul_mode) {
		panel_info(ctx, "emulation panel\n");
		goto out;
	}

	for (i = 0; i < PANEL_QUERY_CMD_COUNT; i++) {
		ret[i] = mipi_dsi_dcs_read(dsi, dcs_cmd[i], &status[i], 1);
		if (ret[i] <= 0)
			goto query_end;
	}

query_end:
	for (i = 0; i < PANEL_QUERY_CMD_COUNT; i++) {
		if (ret[i] == 1)
			panel_info(ctx, "0x%02X = 0x%02x\n", dcs_cmd[i], status[i]);
		else {
			if (ret[i] == 0)
				ret[i] = -ENODATA;

			panel_err(ctx, "Unable to read 0x%02X(ret = %d)\n",
					dcs_cmd[i], ret[i]);
			break;
		}
	}
out:
	mutex_unlock(&ctx->mode_lock);
}

static bool
exynos_panel_connector_check_connection(struct exynos_drm_connector *exynos_conn)
{
	struct exynos_panel *ctx = exynos_connector_to_panel(exynos_conn);
	struct mipi_dsi_device *dsi = to_mipi_dsi_device(ctx->dev);
	u8 dcs_cmd = MIPI_DCS_GET_POWER_MODE;
	char status;
	int ret;
	bool connected = true;

	mutex_lock(&ctx->mode_lock);
	if (!is_panel_active(ctx)) {
		panel_info(ctx, "panel is not enabled\n");
		goto exit;
	}

	ret = mipi_dsi_dcs_read(dsi, dcs_cmd, &status, 1);
	if (ret == -ETIMEDOUT)
		connected = false;

exit:
	mutex_unlock(&ctx->mode_lock);
	return connected;
}

static void
exynos_panel_connector_update_fps_config(struct exynos_drm_connector *exynos_conn)
{
	struct exynos_panel *ctx = exynos_connector_to_panel(exynos_conn);

	mutex_lock(&ctx->mode_lock);
	if (ctx->current_mode) {
		if (is_exynos_mode(&ctx->current_mode->exynos_mode, EXYNOS_MODE_ARR))
			ctx->adjusted_fps = ctx->current_mode->exynos_mode.esync_hz;
		else
			ctx->adjusted_fps = drm_mode_vrefresh(&ctx->current_mode->mode);
	}
	mutex_unlock(&ctx->mode_lock);
}

static int
exynos_panel_connector_update_brightness(struct exynos_drm_connector *exynos_conn,
					 bool cmap, bool sync_path)
{
	struct exynos_panel *ctx = exynos_connector_to_panel(exynos_conn);
	struct brightness_desc *br_desc = &ctx->desc->brightness;
	struct exynos_drm_connector_state *exynos_conn_state =
			to_exynos_connector_state(exynos_conn->base.state);
	u32 remain_bq_cnt = 0;
	u32 full_bq_cnt;

	mutex_lock(&ctx->mode_lock);
	if (!is_panel_enabled(ctx)) {
		panel_err(ctx, "panel is not enabled\n");
		goto exit;
	}

	if (cmap) {
		if (__create_dimming_map(ctx, exynos_conn_state->panel_brightness_level) == 0)
			goto exit;
		full_bq_cnt = __bq_count(&br_desc->dimq);
	}

	remain_bq_cnt = __bq_count(&br_desc->dimq);
	if (remain_bq_cnt == 0) {
		panel_warn(ctx, "update brightness requested, but remain bq is empty\n");
		goto exit;
	}

	if (!br_desc->dimming_duration_ms)
		sync_path = false;
	__update_brightness_internal(ctx, (uint64_t)__bq_pull(&br_desc->dimq), sync_path);
	remain_bq_cnt = __bq_count(&br_desc->dimq);
	panel_debug(ctx, "remain_bq_cnt:%u\n", remain_bq_cnt);

	if (cmap)
		__notify_brightness_count(ctx, remain_bq_cnt, full_bq_cnt);

	if (br_desc->dimming_duration_ms)
		br_desc->dimming_expire_time = ktime_add(ktime_get(),
				br_desc->dimming_duration_ms * NSEC_PER_MSEC);
exit:
	mutex_unlock(&ctx->mode_lock);

	return remain_bq_cnt;
}

static void __print_step_pattern_info(struct exynos_panel *ctx,
                                      const struct exynos_freq_step *freq_step)
{
	char buf[SZ_128];
	int i, n;

	if (freq_step->cnt == 0)
		return;

	n = scnprintf(buf, SZ_128, "[%d] dur x num:", freq_step->idx);
	for (i = 0; i < freq_step->cnt; i++)
		n += scnprintf(buf + n, SZ_128 - n, " %ux%u",
				freq_step->dur[i], freq_step->num_repeat[i]);

	panel_debug(ctx, "%s\n", buf);
}

const struct exynos_freq_step *
exynos_panel_connector_get_freq_step(struct exynos_drm_connector *exynos_conn,
		                     u32 frame_interval_ns)
{
	struct exynos_panel *ctx = exynos_connector_to_panel(exynos_conn);
	const struct exynos_panel_desc *desc = ctx->desc;
	const struct exynos_freq_step *freq_step = NULL;
	u32 esync_hz, idx;

	mutex_lock(&ctx->mode_lock);
	esync_hz = ctx->current_mode->exynos_mode.esync_hz;
	if (esync_hz == 0 || desc->num_freq_steps == 0) {
		goto out;
	}

	idx = DIV_ROUND_CLOSEST(frame_interval_ns, HZ2NS(esync_hz));
	if (idx >= desc->num_freq_steps) {
		panel_err(ctx, "invalid step, idx(%u) >= freq step(%zu)\n",
				idx, desc->num_freq_steps);
		goto out;
	}

	if (desc->freq_steps[idx].cnt == 0) {
		panel_err(ctx, "failed to get freq step for (%u)\n", frame_interval_ns);
		goto out;
	}

	freq_step = &desc->freq_steps[idx];
out:
	mutex_unlock(&ctx->mode_lock);
	return freq_step;
}

static void
exynos_panel_connector_set_freq_step(struct exynos_drm_connector *exynos_conn,
                                     u32 frame_interval_ns)
{
	struct exynos_panel *ctx = exynos_connector_to_panel(exynos_conn);
	const struct exynos_panel_funcs *funcs;
	const struct exynos_freq_step *freq_step;

	freq_step = exynos_panel_connector_get_freq_step(exynos_conn, frame_interval_ns);
	if (!freq_step)
		return;

	mutex_lock(&ctx->mode_lock);
	funcs = ctx->func_set->exynos_panel_func;
	if (funcs->change_freq_step)
		funcs->change_freq_step(ctx, freq_step);
        __print_step_pattern_info(ctx, freq_step);
	mutex_unlock(&ctx->mode_lock);
}

static int
exynos_panel_connector_check_still(struct exynos_drm_connector *exynos_conn,
                                   u32 frame_interval_ns)
{
	struct exynos_panel *ctx = exynos_connector_to_panel(exynos_conn);
	struct brightness_desc *br_desc = &ctx->desc->brightness;

	if (ktime_before(ktime_get(), br_desc->dimming_expire_time))
		return STILL_STATE_ON;

	return STILL_STATE_OFF;
}

static int
exynos_panel_connector_partial_update(struct exynos_drm_connector *exynos_conn,
		const struct drm_rect *partial_r)
{
	struct exynos_panel *ctx = exynos_connector_to_panel(exynos_conn);
	const struct exynos_panel_funcs *funcs;
	int ret = 0;

	mutex_lock(&ctx->mode_lock);

	funcs = ctx->func_set->exynos_panel_func;
	if (funcs && funcs->panel_partial_update)
		ret = funcs->panel_partial_update(ctx, partial_r);

	mutex_unlock(&ctx->mode_lock);
	return ret;
}

static int
exynos_panel_connector_is_partial_cmd_available(struct exynos_drm_connector *exynos_conn)
{
	struct exynos_panel *ctx;
	const struct exynos_panel_mode *pmode;
	const struct exynos_display_cmd_set *send_cmds;

	ctx = exynos_connector_to_panel(exynos_conn);
	pmode = ctx->current_mode;
	send_cmds = &pmode->cmd_list[PANEL_PARTIAL_UPDATE_CMDS];
	if (send_cmds && (send_cmds->cmd_cnt != 0))
		return true;

	return false;
}

static void
exynos_panel_connector_send_hopping_command(struct exynos_drm_connector *exynos_conn)
{
	struct exynos_panel *ctx = exynos_connector_to_panel(exynos_conn);
	struct mipi_dsi_device *dsi = to_mipi_dsi_device(ctx->dev);
	struct dsim_device *dsim = host_to_dsi(dsi->host);
	const struct exynos_panel_funcs *funcs;
	struct dsim_freq_hop *freq_hop;
	struct stdphy_pms *pms;

	mutex_lock(&ctx->mode_lock);

	if (!is_panel_active(ctx)) {
		panel_info(ctx, "panel is not enabled\n");
		goto exit;
	}

	freq_hop = dsim->freq_hop;
	if (!freq_hop)
		goto exit;

	if (!freq_hop->enabled || !dsim->config.fh_exit_hiber)
		goto exit;

	pms = &dsim->config.dphy_pms;
	funcs = ctx->func_set->exynos_panel_func;
	if (freq_hop->send_command && funcs->send_hopping_command) {
		funcs->send_hopping_command(ctx, pms->m, pms->k);
		dsim->freq_hop->send_command = false;
	}

exit:
	mutex_unlock(&ctx->mode_lock);
}

static const struct exynos_drm_connector_funcs exynos_panel_connector_funcs = {
	.atomic_print_state = exynos_panel_connector_print_state,
	.atomic_set_property = exynos_panel_connector_set_property,
	.atomic_get_property = exynos_panel_connector_get_property,
	.query_status = exynos_panel_connector_query_status,
	.check_connection = exynos_panel_connector_check_connection,
	.update_fps_config = exynos_panel_connector_update_fps_config,
	.update_brightness = exynos_panel_connector_update_brightness,
	.get_freq_step = exynos_panel_connector_get_freq_step,
	.set_freq_step = exynos_panel_connector_set_freq_step,
	.check_still = exynos_panel_connector_check_still,
	.partial_update = exynos_panel_connector_partial_update,
	.is_partial_cmd_available = exynos_panel_connector_is_partial_cmd_available,
	.send_hopping_command = exynos_panel_connector_send_hopping_command,
};

static int exynos_drm_connector_modes(struct drm_connector *connector)
{
	struct exynos_panel *ctx = connector_to_exynos_panel(connector);
	int ret;

	ret = drm_panel_get_modes(&ctx->panel, connector);
	if (ret < 0) {
		panel_err(ctx, "failed to get panel display modes\n");
		return ret;
	}

	return ret;
}

static const struct exynos_panel_mode *
exynos_panel_get_mode(struct exynos_panel *ctx,
		      const struct drm_display_mode *mode)
{
	const struct exynos_panel_mode *pmode;
	int i;

	for_each_all_panel_mode(ctx->desc, pmode, i) {
		if (drm_mode_equal(&pmode->mode, mode) &&
				!strncmp(pmode->mode.name, mode->name, DRM_DISPLAY_MODE_LEN))
			return pmode;
	}

	panel_err(ctx, "fail to get panel mode matching w/ mode(%s)\n",
			mode->name);

	return NULL;
}

static void exynos_drm_connector_check_seamless_modeset(
			struct exynos_drm_crtc_state *exynos_crtc_state,
			const struct exynos_panel_mode *new_pmode,
			const struct exynos_panel_mode *old_pmode)
{
	const struct drm_display_mode *old_mode, *new_mode;

	if (!old_pmode)
		return;

	new_mode = &new_pmode->mode;
	old_mode = &old_pmode->mode;

	if (!drm_mode_match(new_mode, old_mode, DRM_MODE_MATCH_TIMINGS))
		exynos_crtc_state->seamless_modeset |= SEAMLESS_MODESET_MRES;
	if (drm_mode_vrefresh(new_mode) != drm_mode_vrefresh(old_mode))
		exynos_crtc_state->seamless_modeset |= SEAMLESS_MODESET_VREF;
	if (new_pmode->exynos_mode.is_lp_mode != old_pmode->exynos_mode.is_lp_mode)
		exynos_crtc_state->seamless_modeset |= SEAMLESS_MODESET_LP;
	if ((new_pmode->exynos_mode.scaler_type != old_pmode->exynos_mode.scaler_type) ||
			(new_pmode->exynos_mode.scaler_type &&
			 !drm_mode_match(new_mode, old_mode, DRM_MODE_MATCH_TIMINGS)))
		exynos_crtc_state->seamless_modeset |= SEAMLESS_MODESET_PSCALER;
	if ((new_pmode->exynos_mode.mode_flags & EXYNOS_OP_MODE_MASK) &&
		(old_pmode->exynos_mode.mode_flags & EXYNOS_OP_MODE_MASK)) {
		if ((new_pmode->exynos_mode.mode_flags & EXYNOS_MODE_VIDEO) !=
			(old_pmode->exynos_mode.mode_flags & EXYNOS_MODE_VIDEO))
			exynos_crtc_state->seamless_modeset |= SEAMLESS_MODESET_OPMS;
	}
}

static inline bool is_seamless_mode_change(struct drm_crtc_state *new_crtc_state,
					   struct drm_crtc_state *old_crtc_state)
{
	return drm_atomic_crtc_effectively_active(old_crtc_state) && new_crtc_state->active;
}

static inline bool is_active_changed_lp_mode(struct exynos_panel *ctx,
					     const struct exynos_panel_mode *pmode,
					     struct drm_crtc_state *new_crtc_state,
					     struct drm_crtc_state *old_crtc_state)
{
	const struct exynos_panel_mode *old_pmode;

	if (!pmode->exynos_mode.is_lp_mode)
		return false;

	if (drm_atomic_crtc_effectively_active(old_crtc_state) ==
			drm_atomic_crtc_effectively_active(new_crtc_state))
		return false;

	old_pmode = exynos_panel_get_mode(ctx, &old_crtc_state->mode);

	return old_pmode && old_pmode->exynos_mode.is_lp_mode;
}

static inline void exynos_drm_update_scaler_info(struct drm_crtc_state *old_crtc_state,
						 struct drm_crtc_state *new_crtc_state,
						 const struct exynos_panel_mode *pmode)
{
	struct exynos_drm_crtc_state *old_exynos_crtc_state, *new_exynos_crtc_state;
	u32 from_hor, from_ver, to_hor, to_ver;

	old_exynos_crtc_state = to_exynos_crtc_state(old_crtc_state);
	new_exynos_crtc_state = to_exynos_crtc_state(new_crtc_state);

	new_exynos_crtc_state->pscaler.hdisplay = pmode->exynos_mode.desired_hdisplay;
	new_exynos_crtc_state->pscaler.vdisplay = pmode->exynos_mode.desired_vdisplay;
	new_exynos_crtc_state->pscaler.type = pmode->exynos_mode.scaler_type;

	from_hor = pmode->mode.hdisplay;
	from_ver = pmode->mode.vdisplay;
	to_hor = IS_PSCALER_ENABLED(new_exynos_crtc_state->pscaler.type) ?
		pmode->exynos_mode.desired_hdisplay : from_hor;
	to_ver = IS_PSCALER_ENABLED(new_exynos_crtc_state->pscaler.type) ?
		pmode->exynos_mode.desired_vdisplay : from_ver;

	if (new_exynos_crtc_state->pscaler.type !=
			old_exynos_crtc_state->pscaler.type)
		pr_info("post scaler <type:%u> (%u x %u) --> (%u x %u)\n",
				new_exynos_crtc_state->pscaler.type,
				from_hor, from_ver, to_hor, to_ver);
}

static void __doze_suspend_active_control(struct exynos_panel *ctx,
					const struct exynos_panel_mode *pmode,
					struct drm_crtc_state *old_crtc_state,
					struct drm_crtc_state *new_crtc_state)
{
	const struct exynos_display_mode *exynos_mode = &pmode->exynos_mode;
	const bool is_lp_mode = pmode->exynos_mode.is_lp_mode;
	struct exynos_drm_crtc_state *old_exynos_crtc_state, *new_exynos_crtc_state;
	struct exynos_drm_crtc *exynos_crtc;

	exynos_crtc = to_exynos_crtc(new_crtc_state->crtc);

	old_exynos_crtc_state =	to_exynos_crtc_state(old_crtc_state);
	new_exynos_crtc_state =	to_exynos_crtc_state(new_crtc_state);

	if (!is_exynos_mode(exynos_mode, EXYNOS_MODE_VHM))
		return;

	if (!is_lp_mode) {
		new_exynos_crtc_state->doze_suspend = false;
		return;
	}

	if (exynos_crtc->ops->is_recovering &&
			exynos_crtc->ops->is_recovering(exynos_crtc)) {
		panel_debug(ctx, "nop: doze_suspend exit for recovery\n");
		new_exynos_crtc_state->doze_suspend = false;
		return;
	}

	if (new_exynos_crtc_state->doze_suspend) {
		if (new_crtc_state->planes_changed) {
			new_exynos_crtc_state->doze_suspend = false;
			panel_debug(ctx, "nop : exit doze_suspend\n");
		}
		new_exynos_crtc_state->skip_frameupdate = true;
	}

	if (!new_crtc_state->active && !new_crtc_state->self_refresh_active &&
		(ctx->state == EXYNOS_PANEL_STATE_ON || ctx->state == EXYNOS_PANEL_STATE_IDLE)) {
		panel_debug(ctx, "nop : < %d %d > to < %d %d > changed : %d -> 0\n",
			new_crtc_state->active, new_crtc_state->self_refresh_active,
			old_crtc_state->active, old_crtc_state->self_refresh_active,
			new_crtc_state->active_changed);
		new_crtc_state->active = old_crtc_state->active;
		new_crtc_state->self_refresh_active = old_crtc_state->self_refresh_active;
		new_crtc_state->active_changed = false;
		new_exynos_crtc_state->skip_frameupdate = true;
		new_exynos_crtc_state->doze_suspend = true;
	}

	return;
}

static bool __check_brightness_changed(struct drm_connector *conn,
                                       struct drm_atomic_state *state)
{
	struct drm_connector_state *old_conn_state, *new_conn_state;
	struct exynos_drm_connector_state *old_exynos_conn_state, *new_exynos_conn_state;
	struct drm_crtc_state *new_crtc_state;

	old_conn_state = drm_atomic_get_old_connector_state(state, conn);
	new_conn_state = drm_atomic_get_new_connector_state(state, conn);
	old_exynos_conn_state = to_exynos_connector_state(old_conn_state);
	new_exynos_conn_state = to_exynos_connector_state(new_conn_state);

	if (old_exynos_conn_state->panel_brightness_level !=
		new_exynos_conn_state->panel_brightness_level)
		return true;

	new_crtc_state = drm_atomic_get_new_crtc_state(state, new_conn_state->crtc);
	if (new_crtc_state->active_changed && new_crtc_state->active &&
			!is_crtc_psr_disabled(new_conn_state->crtc, state) &&
			new_exynos_conn_state->panel_brightness_level)
		return true;

	return false;
}

static int exynos_drm_connector_atomic_check(struct drm_connector *connector,
				      struct drm_atomic_state *state)
{
	struct drm_connector_state *old_connector_state, *new_connector_state;
	struct exynos_drm_connector_state *old_exynos_conn_state, *new_exynos_conn_state;
	struct drm_crtc_state *old_crtc_state, *new_crtc_state;
	struct exynos_drm_crtc_state *new_exynos_crtc_state;
	struct exynos_panel *ctx = connector_to_exynos_panel(connector);
	const struct exynos_panel_mode *old_pmode, *pmode;

	old_connector_state = drm_atomic_get_old_connector_state(state, connector);
	new_connector_state = drm_atomic_get_new_connector_state(state, connector);
	if (!new_connector_state->best_encoder) {
		panel_err(ctx, "encoder is null\n");
		return 0;
	}

	old_crtc_state = drm_atomic_get_old_crtc_state(state, new_connector_state->crtc);
	new_crtc_state = drm_atomic_get_new_crtc_state(state, new_connector_state->crtc);
	pmode = exynos_panel_get_mode(ctx, &new_crtc_state->mode);
	if (!pmode) {
		panel_err(ctx, "%s can't support none panel mode\n",
				new_crtc_state->mode.name);
		return -EINVAL;
	}

	old_exynos_conn_state = to_exynos_connector_state(old_connector_state);
	new_exynos_conn_state = to_exynos_connector_state(new_connector_state);
	new_exynos_conn_state->bypass_panel = is_active_changed_lp_mode(ctx, pmode,
							new_crtc_state, old_crtc_state);
	new_exynos_crtc_state =	to_exynos_crtc_state(new_crtc_state);
	if (old_crtc_state->active == false && new_exynos_conn_state->bypass_panel)
			new_exynos_crtc_state->skip_hw_update = true;

	new_exynos_conn_state->brightness_level_changed =
		__check_brightness_changed(connector, state);

	if (old_crtc_state->enable) {
		old_pmode = exynos_panel_get_mode(ctx, &old_crtc_state->mode);
		if (old_pmode->exynos_mode.is_lp_mode != pmode->exynos_mode.is_lp_mode) {
			panel_info(ctx, "LP mode switched (%d > %d)\n",
					old_pmode->exynos_mode.is_lp_mode,
					pmode->exynos_mode.is_lp_mode);
			new_crtc_state->mode_changed = true;
		}
	}

	__doze_suspend_active_control(ctx, pmode, old_crtc_state, new_crtc_state);

	if (!new_crtc_state->mode_changed)
		return 0;

	new_exynos_crtc_state->exynos_mode = pmode->exynos_mode;
	if (!new_exynos_crtc_state->exynos_mode.bts_fps)
		new_exynos_crtc_state->exynos_mode.bts_fps =
				drm_mode_vrefresh(&pmode->mode);

	if (is_seamless_mode_change(new_crtc_state, old_crtc_state)) {
		old_pmode = exynos_panel_get_mode(ctx, &old_crtc_state->mode);
		exynos_drm_connector_check_seamless_modeset(
				new_exynos_crtc_state, pmode, old_pmode);
	}

	exynos_drm_update_scaler_info(old_crtc_state, new_crtc_state, pmode);

	return 0;
}

static const struct drm_connector_helper_funcs exynos_connector_helper_funcs = {
	.atomic_check = exynos_drm_connector_atomic_check,
	.get_modes = exynos_drm_connector_modes,
};

static u8 exynos_drm_connector_edid_get_checksum(const u8 *raw_edid)
{
	int i;
	u8 csum = 0;

	for (i = 0; i < EDID_LENGTH; i++)
		csum += raw_edid[i];

	return csum;
}

static void exynos_drm_connector_edid(struct drm_connector *connector)
{
	int ret;
	struct exynos_panel *ctx = connector_to_exynos_panel(connector);
	struct drm_display_info *display_info = &connector->display_info;
	struct edid *edid = &panel_edid;
	const u8 edid_header[] = {0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00};
	const u8 edid_display_name[] = {0x73, 0x61, 0x6d, 0x73, 0x75, 0x6e, 0x67, 0x20, 0x6c, 0x63, 0x64, 0x20, 0x20};

	memset(edid, 0, sizeof(struct edid));
	memcpy(edid, edid_header, sizeof(edid_header));

	/*
	 * If you want to manipulate EDID information, use member variables
	 * of edid structure in here.
	 *
	 * ex) edid.width_cm = xx; edid.height_cm = yy
	 */
	edid->mfg_id[0] = 0x4C;    // manufacturer ID for samsung
	edid->mfg_id[1] = 0x2D;
	edid->mfg_week = 0x10;	/* 16 week */
	edid->mfg_year = 0x1E;	/* 1990 + 30 = 2020 year */
	edid->detailed_timings[0].data.other_data.type = 0xfc;  // for display name
	memcpy(edid->detailed_timings[0].data.other_data.data.str.str, edid_display_name, 13);
	/* sum of all 128 bytes should equal 0 (mod 0x100) */
	edid->checksum = 0x100 - exynos_drm_connector_edid_get_checksum((const u8 *)edid);

	pr_info("%s: checksum(0x%x)\n", __func__,
			exynos_drm_connector_edid_get_checksum((const u8 *)edid));

	ret = drm_connector_update_edid_property(connector, edid);
	display_info->width_mm = ctx->desc->width_mm;
	display_info->height_mm = ctx->desc->height_mm;
}

static int exynos_panel_attach_lp_mode(struct exynos_drm_connector *exynos_conn,
				       const struct exynos_panel_desc *desc)
{
	struct exynos_drm_properties *p = dev_get_exynos_props(exynos_conn->base.dev);
	struct drm_mode_modeinfo *umodes;
	struct drm_property_blob *blob;
	const struct exynos_panel_mode *pmode;
	int num_lp_modes;
	int ret = 0;
	int i;

	num_lp_modes = get_lp_mode_count(desc);
	umodes = kzalloc(num_lp_modes * sizeof(struct drm_mode_modeinfo), GFP_KERNEL);
	if (!umodes) {
		ret = -ENOMEM;
		goto err;
	}

	num_lp_modes = 0;
	for_each_panel_lp_mode(desc, pmode, i)
		drm_mode_convert_to_umode(&umodes[num_lp_modes++], &pmode->mode);

	blob = drm_property_create_blob(exynos_conn->base.dev,
			num_lp_modes * sizeof(struct drm_mode_modeinfo), umodes);
	if (IS_ERR(blob)) {
		ret = PTR_ERR(blob);
		goto err_blob;
	}

	drm_object_attach_property(&exynos_conn->base.base, p->lp_mode, blob->base.id);

err_blob:
	kfree(umodes);
err:
	return ret;
}

static int exynos_panel_attach_restrictions_property(struct drm_device *drm_dev,
		struct drm_mode_object *obj, struct exynos_panel *ctx)
{
	const struct exynos_panel_mode *pmode;
	const struct exynos_display_mode *exynos_mode;
	struct drm_property_blob *blob;
	struct exynos_drm_properties *p = dev_get_exynos_props(drm_dev);
	size_t size = SZ_2K;
	char *blob_data, *ptr;
	int i;

	blob_data = kzalloc(size, GFP_KERNEL);
	if (!blob_data)
		return -ENOMEM;
	ptr = blob_data;

	for_each_all_panel_mode(ctx->desc, pmode, i) {
		__str_u32 temp;

		if (pmode->exynos_mode.plane_cnt > 0) {
			strscpy(temp.str, pmode->mode.name,
					strlen(pmode->mode.name) + 1);
			temp.val = pmode->exynos_mode.plane_cnt;
			dpu_res_add_str_u32(&ptr, &size, DPU_RES_MODE_PLANE_CNT,
					&temp);
		}
	}

	pmode = ctx->desc->default_mode;
	exynos_mode = &pmode->exynos_mode;
	if (is_exynos_mode(exynos_mode, EXYNOS_MODE_ARR)) {
		u32 val;

		if (exynos_mode->esync_hz) {
			val = NSEC_PER_SEC / exynos_mode->esync_hz;
			dpu_res_add_u32(&ptr, &size, DPU_RES_ESYN_PERIOD_NS, &val);
		}

		if (exynos_mode->min_frame_interval_hz) {
			val = NSEC_PER_SEC / exynos_mode->min_frame_interval_hz;
			dpu_res_add_u32(&ptr, &size, DPU_RES_MIN_FRAME_INTERVAL_NS, &val);
		}

		val = exynos_mode->vrr_timeout_ms * NSEC_PER_MSEC;
		dpu_res_add_u32(&ptr, &size, DPU_RES_VRR_TIMEOUT_NS, &val);
	}

	blob = drm_property_create_blob(drm_dev, SZ_2K - size, blob_data);
	if (IS_ERR(blob))
		return PTR_ERR(blob);

	drm_object_attach_property(obj, p->restrictions, blob->base.id);

	kfree(blob_data);

	return 0;
}

static int exynos_panel_attach_properties(struct exynos_panel *ctx)
{
	struct drm_connector *conn = &ctx->exynos_connector.base;
	const struct exynos_drm_properties *p = dev_get_exynos_props(conn->dev);
	struct drm_mode_object *obj = &conn->base;
	const struct exynos_panel_desc *desc = ctx->desc;
	int ret = 0;

	if (!p || !desc)
		return -ENOENT;

	drm_object_attach_property(obj, p->min_luminance, desc->min_luminance);
	drm_object_attach_property(obj, p->max_luminance, desc->max_luminance);
	drm_object_attach_property(obj, p->max_avg_luminance,
			desc->max_avg_luminance);
	drm_object_attach_property(obj, p->hdr_formats, desc->hdr_formats);
	drm_object_attach_property(obj, p->adjusted_fps, 0);
	drm_object_attach_property(obj, p->idle_supported, desc->idle_state_supported);
	if (ctx->desc->brightness.commit_supported)
		drm_object_attach_property(obj, p->backlight_level, desc->brightness.cur);

	exynos_panel_attach_restrictions_property(conn->dev, obj, ctx);

	if (desc->doze_supported) {
		ret = exynos_panel_attach_lp_mode(&ctx->exynos_connector, desc);
		if (ret)
			panel_err(ctx, "Failed to attach lp mode (%d)\n", ret);
	}

	return ret;
}

static int exynos_panel_dpu_fault_handler(void *data)
{
	struct exynos_panel *ctx = data;

	mutex_lock(&ctx->mode_lock);
	panel_debug(ctx, "state: %s\n", exynos_panel_state_string[ctx->state]);
	panel_debug(ctx, "current mode: %s\n", ctx->current_mode->mode.name);
	mutex_unlock(&ctx->mode_lock);

	return 0;
}

static int exynos_panel_bridge_attach(struct exynos_drm_bridge *exynos_bridge,
					enum drm_bridge_attach_flags flags)
{
	struct exynos_panel *ctx = exynos_bridge_to_exynos_panel(exynos_bridge);
	struct drm_connector *connector = &ctx->exynos_connector.base;
	struct drm_bridge *bridge = &exynos_bridge->base;
	int ret;

	ret = exynos_drm_connector_init(bridge->dev, &ctx->exynos_connector,
				 &exynos_panel_connector_funcs,
				 DRM_MODE_CONNECTOR_DSI);
	if (ret) {
		panel_err(ctx, "failed to initialize connector with drm\n");
		return ret;
	}

	ret = exynos_drm_register_dpu_fault_handler(connector->dev,
			exynos_panel_dpu_fault_handler, ctx);
	if (ret)
		panel_err(ctx, "failed to register dpu fault handler(%d)\n", ret);

	ret = exynos_panel_attach_properties(ctx);
	if (ret) {
		panel_err(ctx, "failed to attach connector properties\n");
		return ret;
	}

	drm_connector_helper_add(connector, &exynos_connector_helper_funcs);

	ret = drm_connector_register(connector);
	if (ret)
		goto err;

	drm_connector_attach_encoder(connector, bridge->encoder);
	connector->funcs->reset(connector);
	connector->status = connector_status_connected;

	drm_kms_helper_hotplug_event(connector->dev);

	exynos_drm_connector_edid(connector);

	return 0;

err:
	drm_connector_unregister(connector);
	drm_connector_cleanup(connector);
	return ret;
}

static void exynos_panel_bridge_detach(struct exynos_drm_bridge *exynos_bridge)
{
	struct exynos_panel *ctx = exynos_bridge_to_exynos_panel(exynos_bridge);

	drm_connector_unregister(&ctx->exynos_connector.base);
	drm_connector_cleanup(&ctx->exynos_connector.base);
}

static inline bool is_bypass_panel(struct exynos_panel *ctx)
{
	struct exynos_drm_connector *exynos_conn = &ctx->exynos_connector;
	struct exynos_drm_connector_state *exynos_conn_state =
		to_exynos_connector_state(exynos_conn->base.state);

	return exynos_conn_state->bypass_panel;
}

static void panel_exit_idle_mode_locked(struct exynos_panel *ctx);

static void exynos_panel_bridge_psr_stop(struct exynos_drm_bridge *exynos_bridge)
{
	struct exynos_panel *ctx = exynos_bridge_to_exynos_panel(exynos_bridge);

	mutex_lock(&ctx->mode_lock);
	if (ctx->self_refresh_active) {
		panel_debug(ctx, "exit self refresh state\n");
		ctx->self_refresh_active = false;
		panel_exit_idle_mode_locked(ctx);
	}
	mutex_unlock(&ctx->mode_lock);
}

static void exynos_panel_bridge_enable(struct exynos_drm_bridge *exynos_bridge)
{
	struct exynos_panel *ctx = exynos_bridge_to_exynos_panel(exynos_bridge);

	mutex_lock(&ctx->mode_lock);
	if (is_bypass_panel(ctx)) {
		panel_info(ctx, "bypass\n");
		goto out;
	}

	if (is_panel_active(ctx)) {
		panel_info(ctx, "panel is already initialized\n");
		goto out;
	}

	if (drm_panel_enable(&ctx->panel))
		goto out;

out:
	mutex_unlock(&ctx->mode_lock);
}

static void exynos_panel_bridge_pre_enable(struct exynos_drm_bridge *exynos_bridge)
{
	struct exynos_panel *ctx = exynos_bridge_to_exynos_panel(exynos_bridge);

	mutex_lock(&ctx->mode_lock);
	if (is_panel_active(ctx)) {
		panel_info(ctx, "panel is already initialized\n");
		goto out;
	}

	if (is_bypass_panel(ctx)) {
		panel_info(ctx, "bypass\n");
		goto out;
	}

	drm_panel_prepare(&ctx->panel);
out:
	mutex_unlock(&ctx->mode_lock);
}

static void panel_update_idle_mode_locked(struct exynos_panel *ctx);
static void exynos_panel_bridge_psr_start(struct exynos_drm_bridge *exynos_bridge)
{
	struct exynos_panel *ctx = exynos_bridge_to_exynos_panel(exynos_bridge);

	mutex_lock(&ctx->mode_lock);
	panel_debug(ctx, "enter self refresh state\n");
	ctx->self_refresh_active = true;
	ctx->last_psr_time_ms = ktime_to_ms(ktime_get());
	panel_update_idle_mode_locked(ctx);
	mutex_unlock(&ctx->mode_lock);
}

static int exynos_panel_bridge_disable(struct exynos_drm_bridge *exynos_bridge)
{
	struct exynos_panel *ctx = exynos_bridge_to_exynos_panel(exynos_bridge);
	int ret = 0;

	mutex_lock(&ctx->mode_lock);
	if (is_bypass_panel(ctx)) {
		panel_info(ctx, "bypass\n");
		ret = -ECANCELED;
		goto out;
	}

	drm_panel_disable(&ctx->panel);
	ctx->self_refresh_active = false;
out:
	mutex_unlock(&ctx->mode_lock);
	return ret;
}

static void exynos_panel_bridge_post_disable(struct exynos_drm_bridge *exynos_bridge)
{
	struct exynos_panel *ctx = exynos_bridge_to_exynos_panel(exynos_bridge);

	if (is_bypass_panel(ctx)) {
		panel_info(ctx, "bypass\n");
		return;
	}

	mutex_lock(&ctx->mode_lock);
	drm_panel_unprepare(&ctx->panel);
	mutex_unlock(&ctx->mode_lock);
}

static void exynos_panel_bridge_mode_set(struct exynos_drm_bridge *exynos_bridge,
				  const struct drm_display_mode *mode,
				  const struct drm_display_mode *adjusted_mode)
{
	struct exynos_panel *ctx = exynos_bridge_to_exynos_panel(exynos_bridge);
	struct mipi_dsi_device *dsi = to_mipi_dsi_device(ctx->dev);
	const struct exynos_panel_funcs *funcs = ctx->func_set->exynos_panel_func;
	const struct exynos_panel_mode *curr_pmode;
	const struct exynos_panel_mode *pmode =
				exynos_panel_get_mode(ctx, adjusted_mode);

	panel_debug(ctx, "+\n");

	if (WARN_ON(!pmode))
		return;

	mutex_lock(&ctx->mode_lock);
	curr_pmode = ctx->current_mode;
	dsi->mode_flags = pmode->exynos_mode.mode_flags;

	if (funcs) {
		struct drm_crtc_state *new_crtc_state;
		struct exynos_drm_crtc_state *new_exynos_crtc_state;
		const bool is_lp_mode = pmode->exynos_mode.is_lp_mode;
		const struct drm_connector *conn = &ctx->exynos_connector.base;

		if (is_lp_mode && funcs->set_lp_mode)
			funcs->set_lp_mode(ctx, pmode);

		if (!ctx->self_refresh_active && funcs->mode_set) {
			new_crtc_state = conn->state->crtc->state;
			new_exynos_crtc_state =	to_exynos_crtc_state(new_crtc_state);
			if (!curr_pmode)
				new_exynos_crtc_state->seamless_modeset |=
					(SEAMLESS_MODESET_VREF | SEAMLESS_MODESET_MRES);

			funcs->mode_set(ctx, pmode, new_exynos_crtc_state->seamless_modeset);
		}
	}

	panel_info(ctx, "change the panel(%s) display mode (%s -> %s)\n",
		exynos_panel_state_string[ctx->state], curr_pmode ?
		curr_pmode->mode.name : "none", pmode->mode.name);
	if (ctx->self_refresh_active)
		ctx->restore_mode = pmode;
	else
		ctx->current_mode = pmode;

	panel_debug(ctx, "-\n");
	mutex_unlock(&ctx->mode_lock);
}

static void exynos_panel_bridge_reset(struct exynos_drm_bridge *exynos_bridge)
{
	struct exynos_panel *ctx = exynos_bridge_to_exynos_panel(exynos_bridge);
	struct exynos_panel_desc *pdesc = ctx->desc;
	int i;

	panel_debug(ctx, "+\n");

	if (is_bypass_panel(ctx)) {
		panel_info(ctx, "bypass\n");
		return;
	}

	mutex_lock(&ctx->mode_lock);
	if (is_panel_active(ctx)) {
		panel_info(ctx, "panel is already initialized\n");
		goto out;
	}

	if (IS_ENABLED(CONFIG_BOARD_EMULATOR) || is_emul_mode(ctx))
		goto out;

	for (i = 0; i < 3; ++i) {
		if (pdesc->reset_delay[i])
			usleep_range(pdesc->reset_delay[i], pdesc->reset_delay[i] + 1000);
		gpiod_set_value(ctx->reset_gpio, pdesc->reset_seq[i]);
	}
	if (pdesc->reset_delay[i])
		usleep_range(pdesc->reset_delay[i], pdesc->reset_delay[i] + 1000);

	if (exynos_bridge->reset_pos == BRIDGE_RESET_LP11_HS)
		exynos_panel_read_id(ctx);

out:
	mutex_unlock(&ctx->mode_lock);
	panel_debug(ctx, "-\n");
}

void exynos_panel_active_off(struct exynos_panel *panel)
{
	struct exynos_drm_crtc *exynos_crtc = exynos_panel_get_exynos_crtc(panel);

	if (exynos_crtc && exynos_crtc->ops->emergency_off)
		exynos_crtc->ops->emergency_off(exynos_crtc);
}

static const struct exynos_drm_bridge_funcs exynos_panel_bridge_funcs = {
	.attach = exynos_panel_bridge_attach,
	.detach = exynos_panel_bridge_detach,
	.pre_enable = exynos_panel_bridge_pre_enable,
	.enable = exynos_panel_bridge_enable,
	.disable = exynos_panel_bridge_disable,
	.post_disable = exynos_panel_bridge_post_disable,
	.mode_set = exynos_panel_bridge_mode_set,
	.reset = exynos_panel_bridge_reset,
	.psr_stop = exynos_panel_bridge_psr_stop,
	.psr_start = exynos_panel_bridge_psr_start,
};

static struct device_node *__get_connect_panel_node(struct exynos_panel *ctx)
{
	const char *panel_str = NULL;

	if (of_property_read_string(ctx->dev->of_node, "connect-panel", &panel_str)) {
		if (of_property_read_string(ctx->dev->of_node, "default-panel", &panel_str)) {
			panel_err(ctx, "failed to find panel string\n");
			return NULL;
		}
	}

	return of_find_node_by_name(ctx->dev->of_node, panel_str);
}

static void exynos_panel_parse_vendor_params(struct device *dev, struct exynos_panel *ctx)
{
		struct device_node *np = dev->of_node;
		struct drm_device *drm_dev = NULL;
		struct drm_crtc *crtc;
		struct exynos_drm_crtc *exynos_crtc = NULL;
		struct decon_device *decon;
		struct mipi_dsi_device *dsi = to_mipi_dsi_device(dev);
		struct dsim_device *dsim = host_to_dsi(dsi->host);

		drm_dev = ctx->exynos_connector.base.dev;
		if (!drm_dev) {
			panel_info(ctx, "drm_dev has null\n");
			return;
		}

		drm_for_each_crtc(crtc, drm_dev)
			if (to_exynos_crtc(crtc)->possible_type & EXYNOS_DISPLAY_TYPE_DSI) {
				exynos_crtc = to_exynos_crtc(crtc);
				break;
			}

		if (!exynos_crtc) {
			panel_info(ctx, "exynos_crtc has null\n");
			return;
		}

		decon = exynos_crtc->ctx;
		if (!decon) {
			panel_info(ctx, "decon has null\n");
			return;
		}

		np = __get_connect_panel_node(ctx);
		if (!np) {
			panel_err(ctx, "failed to find panel\n");
			return;
		}

		decon->config.vendor_pps_en =
					of_property_read_bool(np, "vendor_pps_enable");
		of_property_read_u32(np, "initial_xmit_delay",
				&decon->config.vendor_pps.initial_xmit_delay);
		of_property_read_u32(np, "initial_dec_delay",
				&decon->config.vendor_pps.initial_dec_delay);
		of_property_read_u32(np, "scale_increment_interval",
				&decon->config.vendor_pps.scale_increment_interval);
		of_property_read_u32(np, "final_offset",
				&decon->config.vendor_pps.final_offset);
		of_property_read_u32(np, "comp_cfg",
				&decon->config.vendor_pps.comp_cfg);

		if ((decon->config.vendor_pps_en == 0) &&
			(decon->config.vendor_pps.initial_xmit_delay ||
			 decon->config.vendor_pps.initial_dec_delay ||
			 decon->config.vendor_pps.scale_increment_interval ||
			 decon->config.vendor_pps.final_offset ||
			 decon->config.vendor_pps.comp_cfg)) {
			panel_info(ctx, "autogen vendor_pps enable\n");
			decon->config.vendor_pps_en = 1;
		}

		if (dsim != NULL) {
			dsim->config.lp_force_en = of_property_read_bool(
				np, "samsung,force-seperate-trans");

			dsim->config.ignore_rx_trail = of_property_read_bool(
				np, "samsung,ignore-rx-trail");
		}
}

static void exynos_panel_parse_vfp_detail(struct exynos_panel *ctx)
{
	struct device *dev = ctx->dev;
	struct device_node *np = dev->of_node;
	struct mipi_dsi_device *dsi = to_mipi_dsi_device(dev);
	struct dsim_device *dsim = host_to_dsi(dsi->host);

	if (dsim != NULL) {
		if (of_property_read_u32(np, "lines-cmd-allow",
					 &dsim->config.line_cmd_allow))
			dsim->config.line_cmd_allow = 4;

		if (of_property_read_u32(np, "lines-stable-vfp",
					 &dsim->config.line_stable_vfp))
			dsim->config.line_stable_vfp = 2;
	} else {
		panel_err(ctx, "DSIM is not found\n");
	}
}

static void exynos_panel_set_dqe_xml(struct device *dev, struct exynos_panel *ctx)
{
	struct device_node *np = dev->of_node;
	struct drm_device *drm_dev = NULL;
	struct drm_crtc *crtc;
	struct exynos_drm_crtc *exynos_crtc = NULL;
	struct exynos_dqe *dqe;
	const char *xml_suffix = NULL;
	struct mipi_dsi_device *dsi = to_mipi_dsi_device(dev);
	struct dsim_device *dsim = host_to_dsi(dsi->host);
	enum exynos_drm_output_type output_type = dsim ? dsim->output_type : EXYNOS_DISPLAY_TYPE_DSI;

	drm_dev = ctx->exynos_connector.base.dev;
	if (!drm_dev) {
		panel_info(ctx, "drm_dev has null\n");
		return;
	}

	drm_for_each_crtc(crtc, drm_dev)
		if (to_exynos_crtc(crtc)->possible_type & output_type) {

			exynos_crtc = to_exynos_crtc(crtc);
			break;
		}

	if (!exynos_crtc) {
		panel_info(ctx, "exynos_crtc has null\n");
		return;
	}

	dqe = exynos_crtc->dqe;
	if (!dqe) {
		panel_info(ctx, "dqe has null\n");
		return;
	}

	np = __get_connect_panel_node(ctx);
	if (np && of_property_read_string(np, "dqe-suffix", &xml_suffix) != 0)
		xml_suffix = np->name;

	if (xml_suffix != NULL)
		strscpy(dqe->xml_suffix, xml_suffix, DQE_XML_SUFFIX_SIZE);

	panel_info(ctx, "DQE XML Suffix (%s)\n", dqe->xml_suffix);
}

#if defined(CONFIG_EXYNOS_DMA_DSIMFC)
#define FCMD_DATA_MAX_SIZE	0x00100000
struct dsim_fcmd *create_dsim_fast_cmd(struct dsim_device *dsim, const u8 *payload, u32 size, u32 align)
{
	struct dsim_fcmd *fcmd;
	struct mipi_dsi_msg *msg;
	u32 padd_u = 0, padd_c, padd_t;
	int xfer_cnt, xfer_sz, xfer_unit, xfer_unit_aligned;
	u32 payload_xfer_unit;
	u32 remaineder = size;
	u32 size_aligned;
	u8 *tx_buf = (u8 *)dsim->fcmd_buf_vaddr;
	int i;

	if (!tx_buf || !payload)
		return ERR_PTR(-EINVAL);

	if (size == 0 || size > FCMD_DATA_MAX_SIZE)
		return ERR_PTR(-EINVAL);

	fcmd = kzalloc(sizeof(*fcmd), GFP_KERNEL);
	if (!fcmd)
		return ERR_PTR(-ENOMEM);

	/* minimum alignment size is 1 */
	align = max(1U, align);
	size_aligned = roundup(size, align);

	payload_xfer_unit = rounddown(min((u32)dsim->g_cmd_sram, size_aligned), align);
	xfer_cnt = roundup(size_aligned, payload_xfer_unit) / payload_xfer_unit;
	xfer_unit = payload_xfer_unit + 1;
	xfer_unit_aligned = roundup(xfer_unit, DSIM_FCMD_ALIGN_CONSTRAINT);

	xfer_sz = size_aligned;

	/* padding is necessary if next xfer payload exists. so add (xfer_cnt - 1) times */
	if (xfer_unit % DSIM_FCMD_ALIGN_CONSTRAINT) {
		padd_u = DSIM_FCMD_ALIGN_CONSTRAINT - (xfer_unit % DSIM_FCMD_ALIGN_CONSTRAINT);
		padd_c = xfer_cnt - 1;
		padd_t = padd_u * padd_c;
		xfer_sz += padd_t;
	}

	for (i = 0; i < xfer_cnt; i++) {
		int copy_size = min(remaineder, payload_xfer_unit);

		memcpy(&tx_buf[i * xfer_unit_aligned],
				&payload[i * payload_xfer_unit], copy_size);
		remaineder -= copy_size;
	}
	fcmd->xfer_unit = xfer_unit;
	msg = &fcmd->msg;
	msg->type = MIPI_DSI_DCS_LONG_WRITE;
	msg->tx_buf = (const u8 *)tx_buf;
	msg->tx_len = xfer_sz;

	return fcmd;
}

void destroy_dsim_fast_cmd(struct dsim_fcmd *fcmd)
{
	kfree(fcmd);
}

int drm_mipi_fcmd_write(void *_ctx, const u8 *payload, int size, u32 align)
{
	struct exynos_panel *ctx = (struct exynos_panel *)_ctx;
	struct mipi_dsi_device *dsi;
	struct dsim_device *dsim;
	struct dsim_fcmd *fcmd;
	int ret = 0;
	static DEFINE_MUTEX(lock);

	if (!ctx || !ctx->dev) {
		pr_err("%s: invalid ctx\n", __func__);
		return -EINVAL;
	}

	if (!payload) {
		panel_err(ctx, "invalid payload\n");
		return -ENODATA;
	}

	dsi = to_mipi_dsi_device(ctx->dev);
	if (!dsi->host) {
		panel_err(ctx, "invalid dsi host\n");
		return -EINVAL;
	}

	dsim = host_to_dsi(dsi->host);
	if (!dsim->fcmd_buf_allocated) {
		panel_err(ctx, "fcmd_buf not allocated\n");
		return -ENOMEM;
	}

	mutex_lock(&lock);
	fcmd = create_dsim_fast_cmd(dsim, payload, size, align);
	if (IS_ERR(fcmd)) {
		panel_err(ctx, "failed to create fast-command\n");
		ret = PTR_ERR(fcmd);
		goto out;
	}

	ret = dsim_host_fcmd_transfer(dsi->host, &fcmd->msg);
	if (ret < 0)
		panel_err(ctx, "failed to transfer fast-command\n");

out:
	mutex_unlock(&lock);
	destroy_dsim_fast_cmd(fcmd);

	return ret;
}
EXPORT_SYMBOL(drm_mipi_fcmd_write);
#endif

static ssize_t active_off_store(struct device *dev,
				       struct device_attribute *attr,
				       const char *buf, size_t len)
{
	struct exynos_panel *ctx = dev_to_exynos_panel(dev);

	exynos_panel_active_off(ctx);
	return len;
}

static void exynos_panel_send_uevent(struct exynos_panel *ctx, u32 vrefresh)
{
	char event_string[64];
	char *envp[] = { event_string, NULL };
	struct drm_device *dev = ctx->exynos_bridge.base.dev;
	int ret;

	if (!dev) {
		panel_warn(ctx, "drm_device is null\n");
		return;
	}

	snprintf(event_string, sizeof(event_string), "PANEL_IDLE_ENTER=%u,%u",
			0, vrefresh);
	ret = kobject_uevent_env(&dev->primary->kdev->kobj, KOBJ_CHANGE, envp);
}

static void panel_update_idle_mode_locked(struct exynos_panel *ctx)
{
	const struct exynos_panel_funcs *funcs = ctx->func_set->exynos_panel_func;
	const struct exynos_panel_mode *idle_pmode = ctx->desc->idle_mode;
	u32 now, delta_ms;

	WARN_ON(!mutex_is_locked(&ctx->mode_lock));

	if (unlikely(!ctx->current_mode || !funcs || !idle_pmode))
		return;

	if (!ctx->idle_timer_ms || !ctx->self_refresh_active)
		return;

	now = ktime_to_ms(ktime_get());
	delta_ms = now - ctx->last_psr_time_ms;
	panel_debug(ctx, "timer_ms(%u) delta_ms(%u)\n", ctx->idle_timer_ms, delta_ms);
	if (ctx->idle_timer_ms > delta_ms) {
		mod_delayed_work(system_highpri_wq, &ctx->idle_work,
					msecs_to_jiffies(ctx->idle_timer_ms - delta_ms));
		return;
	}

	if (ctx->state != EXYNOS_PANEL_STATE_ON)
		return;

	if (delayed_work_pending(&ctx->idle_work)) {
		dev_dbg(ctx->dev, "%s: cancelling delayed idle work\n", __func__);
		cancel_delayed_work(&ctx->idle_work);
	}

	panel_debug(ctx, "current mode(%s) idle mode(%s)\n",
			ctx->current_mode->mode.name, idle_pmode->mode.name);

	if (funcs->mode_set) {
		u32 idle_fps = drm_mode_vrefresh(&idle_pmode->mode);

		ctx->restore_mode = ctx->current_mode;
		funcs->mode_set(ctx, idle_pmode, SEAMLESS_MODESET_VREF);
		ctx->current_mode = idle_pmode;
		ctx->adjusted_fps = drm_mode_vrefresh(&ctx->current_mode->mode);
		ctx->state = EXYNOS_PANEL_STATE_IDLE;
		exynos_panel_send_uevent(ctx, idle_fps);
	}
}

static void panel_exit_idle_mode_locked(struct exynos_panel *ctx)
{
	const struct exynos_panel_funcs *funcs = ctx->func_set->exynos_panel_func;
	const struct exynos_panel_mode *restore_pmode;

	WARN_ON(!mutex_is_locked(&ctx->mode_lock));

	if (ctx->state != EXYNOS_PANEL_STATE_IDLE)
		return;

	restore_pmode = ctx->restore_mode;
	if (unlikely(!ctx->current_mode || !funcs || !restore_pmode))
		return;

	if (delayed_work_pending(&ctx->idle_work)) {
		dev_dbg(ctx->dev, "%s: cancelling delayed idle work\n", __func__);
		cancel_delayed_work(&ctx->idle_work);
	}

	panel_debug(ctx, "current idle mode(%s) restore mode(%s)\n",
		ctx->current_mode->mode.name, restore_pmode->mode.name);
	if (funcs->mode_set) {
		funcs->mode_set(ctx, restore_pmode, SEAMLESS_MODESET_VREF);
		ctx->current_mode = restore_pmode;
		ctx->adjusted_fps = drm_mode_vrefresh(&ctx->current_mode->mode);
		ctx->state = EXYNOS_PANEL_STATE_ON;
	}
}

static void panel_idle_work(struct work_struct *work)
{
	struct exynos_panel *ctx = container_of(work, struct exynos_panel, idle_work.work);

	mutex_lock(&ctx->mode_lock);
	panel_update_idle_mode_locked(ctx);
	mutex_unlock(&ctx->mode_lock);
}

static ssize_t panel_idle_show(struct device *dev,
			       struct device_attribute *attr, char *buf)
{
	struct exynos_panel *ctx = dev_to_exynos_panel(dev);
	int ret = 0;

	mutex_lock(&ctx->mode_lock);
	ret = scnprintf(buf, PAGE_SIZE, "%d\n", ctx->self_refresh_active);
	mutex_unlock(&ctx->mode_lock);

	return ret;
}

static ssize_t panel_idle_store(struct device *dev,
				struct device_attribute *attr,
				const char *buf, size_t len)
{
	struct exynos_panel *ctx = dev_to_exynos_panel(dev);
	bool idle_enabled;
	int ret;

	ret = kstrtobool(buf, &idle_enabled);
	if (ret) {
		panel_err(ctx, "invalid panel idle value\n");
		return ret;
	}

	mutex_lock(&ctx->mode_lock);
	if (idle_enabled == ctx->self_refresh_active) {
		panel_info(ctx, "already panel idle state(%d)\n", idle_enabled);
		goto out;
	}

	if (idle_enabled)
		panel_update_idle_mode_locked(ctx);
	else
		panel_exit_idle_mode_locked(ctx);
out:
	mutex_unlock(&ctx->mode_lock);

	return len;
}

static ssize_t panel_idle_timer_ms_show(struct device *dev,
				      struct device_attribute *attr, char *buf)
{
	struct exynos_panel *ctx = dev_to_exynos_panel(dev);
	int ret = 0;

	mutex_lock(&ctx->mode_lock);
	ret = scnprintf(buf, PAGE_SIZE, "%u\n", ctx->idle_timer_ms);
	mutex_unlock(&ctx->mode_lock);

	return ret;
}

static ssize_t panel_idle_timer_ms_store(struct device *dev,
				       struct device_attribute *attr,
				       const char *buf, size_t len)
{
	struct exynos_panel *ctx = dev_to_exynos_panel(dev);
	u32 idle_timer_ms;
	int ret;

	ret = kstrtou32(buf, 0, &idle_timer_ms);
	if (ret) {
		panel_err(ctx, "invalid idle delay ms\n");
		return ret;
	}

	mutex_lock(&ctx->mode_lock);
	ctx->idle_timer_ms = idle_timer_ms;
	if (ctx->idle_timer_ms == 0)
		panel_exit_idle_mode_locked(ctx);
	mutex_unlock(&ctx->mode_lock);

	return len;
}

static ssize_t panel_step_pattern_show(struct device *dev,
				      struct device_attribute *attr, char *buf)
{
	return 0;
}

static ssize_t panel_step_pattern_store(struct device *dev,
				       struct device_attribute *attr,
				       const char *buf, size_t len)
{
	struct exynos_panel *ctx = dev_to_exynos_panel(dev);
	u32 fps;
	int ret;

	ret = kstrtou32(buf, 0, &fps);
	if (ret) {
		panel_err(ctx, "invalid freq step pattern\n");
		return ret;
	}

	exynos_panel_connector_set_freq_step(&ctx->exynos_connector, HZ2NS(fps));

	return len;
}

static ssize_t brightness_dimming_show(struct device *dev,
			struct device_attribute *attr, char *buf)
{
	struct exynos_panel *ctx = dev_to_exynos_panel(dev);
	int ret = 0;

	mutex_lock(&ctx->mode_lock);
	ret = scnprintf(buf, PAGE_SIZE, "%u\n", ctx->desc->brightness.enable_dimming);
	mutex_unlock(&ctx->mode_lock);

	return ret;
}

static ssize_t brightness_dimming_store(struct device *dev,
					struct device_attribute *attr,
					const char *buf, size_t len)
{
	struct exynos_panel *ctx = dev_to_exynos_panel(dev);
	struct brightness_desc *br_desc = &ctx->desc->brightness;
	u32 enable;
	int ret;

	ret = kstrtou32(buf, 0, &enable);
	if (ret) {
		return ret;
	}

	panel_info(ctx, "dimming %s\n", enable ? "ENABLE": "DISABLE");

	mutex_lock(&ctx->mode_lock);

	if (br_desc->enable_dimming == enable)
		goto exit;

	if (!enable && !__bq_is_empty(&br_desc->dimq))
		__update_brightness_internal(ctx, (uint64_t)__bq_flush(&br_desc->dimq), false);

	br_desc->enable_dimming = enable;
exit:
	mutex_unlock(&ctx->mode_lock);

	return len;
}

static DEVICE_ATTR_WO(active_off);
static DEVICE_ATTR_RW(panel_idle);
static DEVICE_ATTR_RW(panel_idle_timer_ms);
static DEVICE_ATTR_RW(panel_step_pattern);
static DEVICE_ATTR_RW(brightness_dimming);

static const struct attribute *panel_attrs[] = {
	&dev_attr_active_off.attr,
	&dev_attr_panel_idle.attr,
	&dev_attr_panel_idle_timer_ms.attr,
	&dev_attr_panel_step_pattern.attr,
	&dev_attr_brightness_dimming.attr,
	NULL
};

static int get_array_count(u32 *data, int total, int min_cnt)
{
	int i, arr_len = 0, arr_cnt = 0;

	for (i = 0; i < total; i += (arr_len + min_cnt)) {
		arr_len = data[i];
		arr_cnt++;
	}

	return arr_cnt;
}

static int create_mipi_dsi_message(u32 *data, struct exynos_mipi_dsi_msg *emsg, int cnt)
{
	int i, j, len;
	u8 *payload;
	int offset = 0;
	struct mipi_dsi_msg *msg;

	for (i = 0; i < cnt; ++i) {
		len = data[offset++];
		msg = &emsg[i].msg;
		msg->tx_len = len;
		payload = kzalloc(sizeof(u8) * len, GFP_KERNEL);
		if (!payload) {
			pr_err("failed to create mipi msg\n");
			return -ENOMEM;
		}
		for (j = 0; j < len; ++j)
			payload[j] = (u8)(data[offset++] & 0xFF);
		msg->tx_buf = payload;
		emsg[i].wait_ms = data[offset++];
	}

	return 0;
}

static void __cleanup_payload_resource(struct exynos_mipi_dsi_msg *emsg, int cnt)
{
	struct mipi_dsi_msg *msg;
	int i;

	for (i = 0; i < cnt; ++i) {
		msg = &emsg[i].msg;
		if (msg->tx_buf != NULL)
			kfree(msg->tx_buf);
		msg->tx_buf = NULL;
	}
}

static int of_parse_exynos_display_cmds(const struct device_node *np,
					struct exynos_display_cmd_set *clist)
{
	struct exynos_mipi_dsi_msg *emsg;
	int i;
	int ret = 0, cnt = 0, cmd_cnt = 0;
	int min_cnt = 2; /* num of cmd & delay */
	u32 *buf;

	buf = kzalloc(MAX_CMDSET_PAYLOAD * sizeof(u32), GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	for (i = 0; i < NUM_OF_CMDS; ++i) {
		cnt = of_property_count_u32_elems(np, exynos_panel_cmd_string[i]);
		if (cnt <= min_cnt)
			continue; /* not definded */

		of_property_read_u32_array(np, exynos_panel_cmd_string[i], buf, cnt);
		cmd_cnt = get_array_count(buf, cnt, min_cnt);
		if (cmd_cnt < 1 || cmd_cnt > MAX_CMDSET_PAYLOAD)
			continue; /* invalid format */

		clist[i].cmd_cnt = cmd_cnt;

		if (clist[i].emsg != NULL) {
			__cleanup_payload_resource(clist[i].emsg, clist[i].cmd_cnt);
			kfree(clist[i].emsg);
			clist[i].emsg = NULL;
		}
		emsg = kzalloc(sizeof(struct exynos_mipi_dsi_msg) * clist[i].cmd_cnt,
				GFP_KERNEL);
		if (!emsg) {
			pr_err("failed to create mipi emsg : OOM : CMDS:%d\n", i);
			return -ENOMEM;
		}
		clist[i].emsg = emsg;

		create_mipi_dsi_message(buf, clist[i].emsg, clist[i].cmd_cnt);
	}

	kfree(buf);
	return ret;
}

static int exynos_display_verify_pps_buf(struct exynos_display_cmd_set *clist)
{
	struct exynos_display_cmd_set *pps_cset;
	struct exynos_mipi_dsi_msg *emsg;
	struct mipi_dsi_msg *msg;

	pps_cset = &clist[PANEL_PPS_CMDS];

	if (pps_cset->cmd_cnt < 1 || !pps_cset->emsg) {
		emsg = kzalloc(sizeof(struct exynos_mipi_dsi_msg), GFP_KERNEL);
		if (!emsg) {
			pr_err("failed to create mipi emsg\n");
			return -ENOMEM;
		}

		pps_cset->emsg = emsg;
		msg = &emsg->msg;

		msg->tx_len = EXYNOS_DSC_PPS_NUM;
		msg->tx_buf = NULL;
		emsg->wait_ms = 0;
	}

	return 0;
}

static u32 __calc_bts_fps(struct exynos_videomode *vm)
{
	u32 line_per_sec, line_time;
	u32 vwrite = vm->vactive + vm->vback_porch + vm->vsync_len;
	u32 vtotal = vwrite + vm->vfront_porch;
	u32 fps;

	line_per_sec = NSEC_PER_SEC / (vm->fps * (1 + vm->skip));
	line_time = line_per_sec / vtotal;
	line_time *= vwrite;

	fps = NSEC_PER_SEC / line_time;

	pr_info("autogen:%s:%d\n", __func__, fps);

	return fps;
}

int __handle_underrun(struct notifier_block *nb, unsigned long action, void *data)
{
	struct infrm_undrn_info *infrm_underrun = (struct infrm_undrn_info *)data;
	struct infrm_undrn_info copied;

	if(infrm_underrun->meta.event_type != DPU_EVENT_UNDERRUN)
		return 0;
	if(action != DPU_EVENT_UNDERRUN)
		return 0;

	pr_warn("%s is called\n", __func__);

	copied = *infrm_underrun;

	pr_warn("%s : dsim id = %d, source = %u, infrm_cnt = %u\n", 
		__func__, copied.dsimdev->id, copied.source, copied.infrm_cnt);

	return 0;
}
struct notifier_block underrun_nb = {
	.notifier_call = __handle_underrun,
};

static void register_underrun_notifier(void)
{
	//dpu_event_notifier_register(&underrun_nb, "erd panel");
	return;
}

static int of_parse_exynos_videomode(const struct device_node *np,
				     struct exynos_videomode *vm)
{
	const char *node_name;
	u32 val = 0;
	int ret = 0, len;

	memset(vm, 0, sizeof(*vm));

	node_name = kbasename(np->full_name);
	len = strlen(node_name);
	strscpy(vm->mode, node_name, len + 1);

	ret |= of_property_read_u32(np, "exynos,mode-type", &vm->type);
	ret |= of_property_read_u32(np, "exynos,refresh-rate", &vm->fps);
	ret |= of_property_read_u32(np, "exynos,hback-porch", &vm->hback_porch);
	ret |= of_property_read_u32(np, "exynos,hfront-porch", &vm->hfront_porch);
	ret |= of_property_read_u32(np, "exynos,hactive", &vm->hactive);
	ret |= of_property_read_u32(np, "exynos,hsync-len", &vm->hsync_len);
	ret |= of_property_read_u32(np, "exynos,vback-porch", &vm->vback_porch);
	ret |= of_property_read_u32(np, "exynos,vfront-porch", &vm->vfront_porch);
	ret |= of_property_read_u32(np, "exynos,vactive", &vm->vactive);
	ret |= of_property_read_u32(np, "exynos,vsync-len", &vm->vsync_len);

	of_property_read_u32(np, "exynos,desired-hactive", &vm->desired_hactive);
	of_property_read_u32(np, "exynos,desired-vactive", &vm->desired_vactive);
	of_property_read_u32(np, "exynos,post-scaler-type", &vm->scaler_type);
	of_property_read_u32(np, "exynos,clock-frequency", &vm->pixelclock);

	vm->flags = 0;
	if (!of_property_read_u32(np, "exynos,vsync-active", &val))
		vm->flags |= val ? DISPLAY_FLAGS_VSYNC_HIGH :
				DISPLAY_FLAGS_VSYNC_LOW;
	if (!of_property_read_u32(np, "exynos,hsync-active", &val))
		vm->flags |= val ? DISPLAY_FLAGS_HSYNC_HIGH :
				DISPLAY_FLAGS_HSYNC_LOW;
	if (!of_property_read_u32(np, "exynos,de-active", &val))
		vm->flags |= val ? DISPLAY_FLAGS_DE_HIGH :
				DISPLAY_FLAGS_DE_LOW;
	if (!of_property_read_u32(np, "exynos,pixelclk-active", &val))
		vm->flags |= val ? DISPLAY_FLAGS_PIXDATA_POSEDGE :
				DISPLAY_FLAGS_PIXDATA_NEGEDGE;

	if (!of_property_read_u32(np, "exynos,syncclk-active", &val))
		vm->flags |= val ? DISPLAY_FLAGS_SYNC_POSEDGE :
				DISPLAY_FLAGS_SYNC_NEGEDGE;
	else if (vm->flags & (DISPLAY_FLAGS_PIXDATA_POSEDGE |
			      DISPLAY_FLAGS_PIXDATA_NEGEDGE))
		vm->flags |= vm->flags & DISPLAY_FLAGS_PIXDATA_POSEDGE ?
				DISPLAY_FLAGS_SYNC_POSEDGE :
				DISPLAY_FLAGS_SYNC_NEGEDGE;

	if (of_property_read_bool(np, "exynos,interlaced"))
		vm->flags |= DISPLAY_FLAGS_INTERLACED;
	if (of_property_read_bool(np, "exynos,doublescan"))
		vm->flags |= DISPLAY_FLAGS_DOUBLESCAN;
	if (of_property_read_bool(np, "exynos,doubleclk"))
		vm->flags |= DISPLAY_FLAGS_DOUBLECLK;

	if (of_property_read_u32(np, "exynos,sync_skip_cnt", &vm->skip))
		vm->skip = 0;

	of_property_read_u32(np, "exynos,bts_fps", &vm->bts_fps);
	if (vm->bts_fps == 0)
		vm->bts_fps = __calc_bts_fps(vm);

	ret |= of_property_read_u32(np, "exynos,mode-flags", &vm->mode_flags);
	ret |= of_property_read_u32(np, "exynos,bpc", &vm->bpc);
	ret |= of_property_read_u32(np, "exynos,lp-mode", &vm->is_lp_mode);
	ret |= of_property_read_u32(np, "exynos,dsc-en", &vm->dsc_enabled);
	if (vm->dsc_enabled) {
		of_property_read_u32(np, "exynos,dsc-ver", &vm->dsc_version);
		if (!vm->dsc_version)
			vm->dsc_version = DEFAULT_DSC_VERSION;
		of_property_read_u32(np, "exynos,dsc-bpc", &vm->dsc_bpc);
		if (!vm->dsc_bpc)
			vm->dsc_bpc = DEFAULT_DSC_BPC;
		ret |= of_property_read_u32(np, "exynos,dsc-count",
				&vm->dsc_count);
		ret |= of_property_read_u32(np, "exynos,dsc-slice-count",
				&vm->dsc_slice_count);
		ret |= of_property_read_u32(np, "exynos,dsc-slice-height",
				&vm->dsc_slice_height);
	}

	if (of_property_read_u32(np, "exynos,min-frequency", &vm->min_frequency))
		vm->min_frequency = 10;

	if (ret) {
		pr_err("%pOF: error reading timing properties\n", np);
		return -EINVAL;
	}

	return ret;
}

static void drm_display_mode_from_exynos_videomode(const struct exynos_videomode *vm,
				     struct drm_display_mode *dmode)
{
	dmode->type = vm->type;

	dmode->hdisplay = vm->hactive;
	dmode->hsync_start = dmode->hdisplay + vm->hfront_porch;
	dmode->hsync_end = dmode->hsync_start + vm->hsync_len;
	dmode->htotal = dmode->hsync_end + vm->hback_porch;

	dmode->vdisplay = vm->vactive;
	dmode->vsync_start = dmode->vdisplay + vm->vfront_porch;
	dmode->vsync_end = dmode->vsync_start + vm->vsync_len;
	dmode->vtotal = dmode->vsync_end + vm->vback_porch;

	if (vm->pixelclock)
		dmode->clock = vm->pixelclock;
	else
		dmode->clock = (dmode->htotal * dmode->vtotal * vm->fps) / 1000;

	dmode->flags = 0;
	if (vm->flags & DISPLAY_FLAGS_HSYNC_HIGH)
		dmode->flags |= DRM_MODE_FLAG_PHSYNC;
	else if (vm->flags & DISPLAY_FLAGS_HSYNC_LOW)
		dmode->flags |= DRM_MODE_FLAG_NHSYNC;
	if (vm->flags & DISPLAY_FLAGS_VSYNC_HIGH)
		dmode->flags |= DRM_MODE_FLAG_PVSYNC;
	else if (vm->flags & DISPLAY_FLAGS_VSYNC_LOW)
		dmode->flags |= DRM_MODE_FLAG_NVSYNC;
	if (vm->flags & DISPLAY_FLAGS_INTERLACED)
		dmode->flags |= DRM_MODE_FLAG_INTERLACE;
	if (vm->flags & DISPLAY_FLAGS_DOUBLESCAN)
		dmode->flags |= DRM_MODE_FLAG_DBLSCAN;
	if (vm->flags & DISPLAY_FLAGS_DOUBLECLK)
		dmode->flags |= DRM_MODE_FLAG_DBLCLK;
	strscpy(dmode->name, vm->mode, strlen(vm->mode) + 1);
}

static void exynos_display_mode_from_exynos_videomode(const struct exynos_videomode *vm,
				     struct exynos_display_mode *emode)
{
	emode->bts_fps = vm->bts_fps;
	emode->mode_flags = vm->mode_flags;
	emode->bpc = vm->bpc;
	emode->is_lp_mode = (!!vm->is_lp_mode ? true : false);
	emode->dsc.enabled = (!!vm->dsc_enabled ? true : false);
	emode->dsc.dsc_count = vm->dsc_count;
	emode->dsc.slice_count = vm->dsc_slice_count;
	emode->dsc.slice_height = vm->dsc_slice_height;
	emode->desired_vdisplay = vm->desired_vactive;
	emode->desired_hdisplay = vm->desired_hactive;
	emode->scaler_type = DECON_SCALER_NONE;
	if (emode->desired_vdisplay && emode->desired_hdisplay) {
		if (vm->scaler_type < DECON_SCALER_MAX)
			emode->scaler_type = vm->scaler_type;
	}
	emode->min_frequency = vm->min_frequency;
}

static void exynos_display_prepare_dsc_config(struct exynos_videomode *vm,
					      struct drm_dsc_config *cfg)
{
	/* PPS 0 */
	cfg->dsc_version_major =
		(vm->dsc_version >> DSC_PPS_VERSION_MAJOR_SHIFT) & 0x1;
	cfg->dsc_version_minor = vm->dsc_version & 0x1;

	/* PPS 3 */
	cfg->bits_per_component = vm->dsc_bpc;
	cfg->block_pred_enable = DEFAULT_BLOCK_PRED_EN;
	cfg->convert_rgb = DEFAULT_CONVERT_RGB;

	/* PPS 6 ~ 11 */
	cfg->pic_height = vm->desired_vactive ? : vm->vactive;
	cfg->pic_width = vm->desired_hactive ? : vm->hactive;
	cfg->slice_count = vm->dsc_slice_count;
	cfg->slice_height = vm->dsc_slice_height;
}

static int exynos_display_mode_set_pps_info(struct exynos_videomode *vm,
					    struct exynos_display_mode *emode,
					    struct exynos_display_cmd_set *clist)
{
	struct exynos_display_cmd_set *pps_cset;
	struct drm_dsc_config *dsc_cfg = &emode->dsc_cfg;
	const u8 *data;
	struct drm_dsc_picture_parameter_set *pps = NULL;

	pps_cset = &clist[PANEL_PPS_CMDS];

	if (!pps_cset || pps_cset->cmd_cnt < 1) {
		pps = kzalloc(sizeof(struct drm_dsc_picture_parameter_set), GFP_KERNEL);
		if (!pps)
			return -ENOMEM;

		if (!pps_cset->emsg) {
			kfree(pps);
			return -ENOMEM;
		}

		exynos_display_prepare_dsc_config(vm, dsc_cfg);
		exynos_drm_dsc_compute_config(dsc_cfg);
		drm_dsc_pps_payload_pack(pps, dsc_cfg);
		pps_cset->emsg->msg.tx_buf = (u8 *)pps;
		data = (const u8*)pps_cset->emsg->msg.tx_buf;
	} else {
		data = (const u8*)pps_cset->emsg->msg.tx_buf;
		convert_pps_to_dsc_config(dsc_cfg, data);
	}

	exynos_drm_dsc_print_pps_info(dsc_cfg, data);

	return 0;
}

static int of_parse_exynos_display_mode(struct exynos_panel *ctx,
					const struct device_node *mode_np,
					struct exynos_panel_mode *pmode)
{
	struct exynos_videomode vm;
	struct drm_display_mode *dmode = &pmode->mode;
	struct exynos_display_mode *emode = &pmode->exynos_mode;
	struct exynos_display_cmd_set *clist = pmode->cmd_list;
	u32 val;

	if (of_parse_exynos_videomode(mode_np, &vm)) {
		panel_err(ctx, "%pOF: error in timing\n", mode_np);
		return -ENOENT;
	}

	drm_display_mode_from_exynos_videomode(&vm, dmode);
	exynos_display_mode_from_exynos_videomode(&vm, emode);
	drm_mode_debug_printmodeline(dmode);

	of_parse_exynos_display_cmds(mode_np, clist);

	if (emode->dsc.enabled) {
		exynos_display_verify_pps_buf(clist);
		exynos_display_mode_set_pps_info(&vm, emode, clist);
	}

	if (!of_property_read_u32(mode_np, "exynos,res-plane-cnt", &val))
		emode->plane_cnt = val;

	if (!of_property_read_u32(mode_np, "exynos,esync_hz", &val))
		emode->esync_hz = val;
	if (!of_property_read_u32(mode_np, "exynos,min_frame_interval_hz", &val))
		emode->min_frame_interval_hz = val;
	if (!of_property_read_u32(mode_np, "exynos,vrr_timeout_ms", &val))
		emode->vrr_timeout_ms = val;
	if (!of_property_read_u32(mode_np, "exynos,rw_monitor_delay_us", &val))
		emode->rw_monitor_delay_us = emode->esync_hz > 0 ? val : 0;

	panel_info(ctx, "min_frame_interval(%uhz) timeout(%ums) esync_period(%uhz)\n",
			emode->min_frame_interval_hz,
			emode->vrr_timeout_ms, emode->esync_hz);

	return 0;
}

/**
 * exynos_panel_parse_display_modes - parse all display_timing entries and cmds entries
 *                                 from a device_node
 * @np: device_node with the subnodes
 * @ctx: exynos panel context
 **/
static int exynos_panel_parse_display_modes(struct exynos_panel *ctx)
{
	const struct device_node *np;
	struct exynos_panel_desc *desc = ctx->desc;
	struct exynos_panel_mode *pmode;
	struct device_node *comm_np, *timings_np = NULL, *mode_np = NULL;
	char mode_name[DRM_DISPLAY_MODE_LEN];
	char *resol_name, *fps_name, *op_name;
	int ret = 0;

	np = __get_connect_panel_node(ctx);
	if (!np) {
		panel_err(ctx, "failed to find select_panel\n");
		return -EINVAL;
	}

	timings_np = of_get_child_by_name(np, "display-timings");
	if (!timings_np) {
		panel_err(ctx, "%pOF: could not find display-timings node\n", np);
		ret = -ENOENT;
		goto err;
	}
	desc->num_modes = of_get_child_count(timings_np);
	if (desc->num_modes == 0) {
		panel_err(ctx, "%pOF: no timings specified\n", np);
		ret = -ENOENT;
		goto err;
	}

	desc->modes = devm_kcalloc(ctx->dev, desc->num_modes,
			sizeof(struct exynos_panel_mode), GFP_KERNEL);
	if (!desc->modes) {
		panel_err(ctx, "%pOF: could not allocate timings array\n", np);
		ret = -ENOMEM;
		goto err;
	}

	pmode = (struct exynos_panel_mode *)desc->modes;
	for_each_child_of_node(timings_np, mode_np) {
		comm_np = of_get_child_by_name(np, "common");
		exynos_duplicate_display_props(ctx->dev, mode_np, comm_np);
		of_node_put(comm_np);

		strscpy(mode_name, mode_np->full_name, strlen(mode_np->full_name) + 1);
		op_name = mode_name;
		resol_name = strsep(&op_name, "@");
		comm_np = of_get_child_by_name(np, resol_name);
		exynos_duplicate_display_props(ctx->dev, mode_np, comm_np);
		of_node_put(comm_np);

		fps_name = strsep(&op_name, "_");
		comm_np = of_get_child_by_name(np, fps_name);
		exynos_duplicate_display_props(ctx->dev, mode_np, comm_np);
		of_node_put(comm_np);

		if (op_name) {
			comm_np = of_get_child_by_name(np, op_name);
			exynos_duplicate_display_props(ctx->dev, mode_np, comm_np);
			of_node_put(comm_np);
		}

		ret = of_parse_exynos_display_mode(ctx, mode_np, pmode);
		if (ret)
			goto err;

		if (pmode->mode.type & DRM_MODE_TYPE_PREFERRED)
			desc->default_mode = pmode;

		++pmode;
	}

	if (desc->default_mode)
		panel_info(ctx, "default_mode :%s\n", desc->default_mode->mode.name);

err:
	of_node_put(mode_np);
	of_node_put(timings_np);

	return ret;
}

static int of_parse_exynos_step_patterns(struct exynos_panel *ctx,
                                          const struct device_node *np)
{
	struct exynos_panel_desc *pdesc;
	struct exynos_freq_step *freq_steps;
	int min_cnt = 1; /* num of cmd */
	int num;
	u32 *arrays;
	u32 i, j, offset, len;

	num = of_property_count_u32_elems(np, "samsung,step-patterns");
	if (num < 0)
		return 0;

	pdesc = ctx->desc;
	arrays = kzalloc(sizeof(u32) * num, GFP_KERNEL);
	of_property_read_u32_array(np, "samsung,step-patterns", arrays, num);

	pdesc->num_freq_steps = get_array_count(arrays, num, min_cnt);
	freq_steps = devm_kzalloc(ctx->dev, pdesc->num_freq_steps * sizeof(*freq_steps),
			GFP_KERNEL);
	offset = 0;
	for (i = 0; i < pdesc->num_freq_steps; i++) {
		len = arrays[offset++];
		freq_steps[i].idx = arrays[offset++];
		freq_steps[i].cnt = (len - 1) / 2;
		for (j = 0; j < freq_steps[i].cnt; j++) {
			freq_steps[i].dur[j] = arrays[offset++];
			freq_steps[i].num_repeat[j] = arrays[offset++];
		}
	}
	kfree(arrays);

	pdesc->freq_steps = freq_steps;

	for (i = 0; i < pdesc->num_freq_steps; i++)
		__print_step_pattern_info(ctx, &pdesc->freq_steps[i]);

	return 0;
}

static int of_parse_exynos_brightness_desc(struct exynos_panel *ctx,
                                           const struct device_node *np)
{
	struct brightness_desc *br_desc = &ctx->desc->brightness;

	if (of_property_read_u32(np, "samsung,max-brightness", &br_desc->max))
		br_desc->max = 1023;
	if (of_property_read_u32(np, "samsung,default-brightness", &br_desc->cur))
		br_desc->cur = 512;
	if (of_property_read_u32(np, "samsung,min-brightness", &br_desc->min))
		br_desc->min = 0;

	br_desc->endian_swap = of_property_read_bool(np, "samsung,bl-endian-swap");
	br_desc->commit_supported = of_property_read_bool(np, "samsung,bl-commit-supported");

	if (of_property_read_u32(np, "samsung,bl-dimming-step",	&br_desc->dimming_step))
		br_desc->dimming_step = 0;
	if (br_desc->dimming_step > BRIGHTNESS_MAX_QUEUE_SZ)
		br_desc->dimming_step = BRIGHTNESS_MAX_QUEUE_SZ;
	if (br_desc->dimming_step)
		__bq_reset(&br_desc->dimq, br_desc->dimming_step);
	else
		__bq_reset(&br_desc->dimq, 1);
	if (br_desc->dimming_step)
		br_desc->enable_dimming = true;

	of_property_read_u32(np, "samsung,bl-dimming-duration-ms",
			&br_desc->dimming_duration_ms);

	panel_info(ctx, "brightness <%u %u %u>\n", br_desc->min, br_desc->cur, br_desc->max);
	panel_info(ctx, "brightness commit_supported:%s endian_swap:%d\n",
			br_desc->commit_supported ? "true" : "false", br_desc->endian_swap);
	panel_info(ctx, "brightness dimming(%d) step(%d) duration(%d)\n",
			br_desc->enable_dimming, br_desc->dimming_step,
			br_desc->dimming_duration_ms);

	return 0;
}

static int exynos_panel_parse_descriptor(struct exynos_panel *ctx)
{
	struct device *dev = ctx->dev;
	struct device_node *np;
	const char *panel_name = NULL;
	struct exynos_panel_desc *pdesc;
	int ret;

	np = __get_connect_panel_node(ctx);
	if (!np) {
		panel_err(ctx, "failed to find select_panel\n");
		return -EINVAL;
	}

	ret = of_property_read_string(np, "samsung,panel-name", &panel_name);
	if (!ret)
		panel_info(ctx, "selected panel info [%s]\n", panel_name);

	ctx->desc = devm_kzalloc(dev, sizeof(struct exynos_panel_desc), GFP_KERNEL);
	if (!ctx->desc) {
		panel_err(ctx, "failed to get memory for desc\n");
		return -ENOMEM;
	}

	pdesc = ctx->desc;

	ret = of_property_read_u32(np, "samsung,data-lane-count", &pdesc->data_lane_cnt);
	if (ret)
		pdesc->data_lane_cnt = 4;

	ret = of_property_read_u32(np, "samsung,hdr-formats", &pdesc->hdr_formats);
	if (ret)
		pdesc->hdr_formats = 0;

	ret = of_property_read_u32(np, "samsung,max-luminance", &pdesc->max_luminance);
	if (ret)
		pdesc->max_luminance = 0;

	ret = of_property_read_u32(np, "samsung,max-avg-luminance", &pdesc->max_avg_luminance);
	if (ret)
		pdesc->max_avg_luminance = 0;

	ret = of_property_read_u32(np, "samsung,min-luminance", &pdesc->min_luminance);
	if (ret)
		pdesc->min_luminance = 0;

	pdesc->doze_supported = of_property_read_bool(np, "samsung,doze-supported");
	panel_info(ctx, "doze-supported:%s\n", pdesc->doze_supported ?
			"true" : "false");

	pdesc->idle_state_supported = of_property_read_bool(np, "samsung,idle-state-supported");
	panel_info(ctx, "idle-state-supported:%s\n", pdesc->idle_state_supported ?
			"true" : "false");

	ret = of_property_read_u32(np, "samsung,reset-position", &pdesc->reset_pos);
	if (ret)
		pdesc->reset_pos = BRIDGE_RESET_LP11_HS;

	ret = of_property_read_u32_array(np, "samsung,reset-sequence", pdesc->reset_seq, 3);
	if (ret) {
		pdesc->reset_seq[0] = 1;
		pdesc->reset_seq[1] = 0;
		pdesc->reset_seq[2] = 1;
	}

	ret = of_property_read_u32_array(np, "samsung,reset-udelay", pdesc->reset_delay, 4);
	if (ret) {
		pdesc->reset_delay[0]= 0;
		pdesc->reset_delay[1] = 5000;
		pdesc->reset_delay[2] = 5000;
		pdesc->reset_delay[3] = 10000;
	}

	ret = of_property_read_u32(np, "samsung,lcd-width-mm", &pdesc->width_mm);
	if (ret)
		pdesc->width_mm = 75;

	ret = of_property_read_u32(np, "samsung,lcd-height-mm", &pdesc->height_mm);
	if (ret)
		pdesc->height_mm = 165;

	if (of_parse_exynos_brightness_desc(ctx, np))
		return -EINVAL;

	if (of_parse_exynos_step_patterns(ctx, np))
		return -EINVAL;

	return 0;
}

static int exynos_panel_parse_dt(struct exynos_panel *ctx)
{
	int ret = 0;

	if (IS_ERR_OR_NULL(ctx->dev->of_node)) {
		panel_err(ctx, "no device tree information of exynos panel\n");
		return -EINVAL;
	}

	ret = exynos_panel_parse_gpios(ctx);
	if (ret)
		goto err;

	ret = exynos_panel_parse_regulators(ctx);
	if (ret)
		goto err;

	ret = exynos_panel_parse_descriptor(ctx);
	if (ret)
		goto err;

	ret = exynos_panel_parse_display_modes(ctx);
	if (ret)
		goto err;

err:
	return ret;
}

int exynos_panel_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	struct exynos_panel *ctx;
	int ret = 0;
	char name[32];

	ctx = devm_kzalloc(dev, sizeof(struct exynos_panel), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	pr_info("%s: %s+\n", dev->driver->name, __func__);

	mipi_dsi_set_drvdata(dsi, ctx);
	ctx->id = dsi->channel;
	ctx->dev = dev;
	ctx->func_set = of_device_get_match_data(dev);

	mutex_init(&ctx->mode_lock);
	ret = exynos_panel_parse_dt(ctx);
	if (ret)
		return ret;

	dsi->lanes = ctx->desc->data_lane_cnt;
	dsi->format = MIPI_DSI_FMT_RGB888;
	ctx->exynos_bridge.reset_pos = ctx->desc->reset_pos;

	snprintf(name, sizeof(name), "panel%d-backlight", dsi->channel);
	ctx->bl = devm_backlight_device_register(ctx->dev, name, NULL,
			ctx, &exynos_backlight_ops, NULL);
	if (IS_ERR(ctx->bl)) {
		panel_err(ctx, "failed to register backlight device\n");
		return PTR_ERR(ctx->bl);
	}
	ctx->bl->props.max_brightness = ctx->desc->brightness.max;
	ctx->bl->props.brightness = ctx->desc->brightness.cur;

	drm_panel_init(&ctx->panel, dev, ctx->func_set->panel_func, DRM_MODE_CONNECTOR_DSI);

	drm_panel_add(&ctx->panel);

	exynos_drm_bridge_init(ctx->dev, &ctx->exynos_bridge, &exynos_panel_bridge_funcs);

	ret = mipi_dsi_attach(dsi);
	if (ret)
		goto err_panel;

	exynos_panel_set_dqe_xml(dev, ctx);

	exynos_panel_parse_vendor_params(dev, ctx);

	exynos_panel_parse_vfp_detail(ctx);

	ret = sysfs_create_files(&dev->kobj, panel_attrs);
	if (ret < 0)
		panel_err(ctx, "failed to add sysfs entries\n");

	INIT_DELAYED_WORK(&ctx->idle_work, panel_idle_work);

	register_underrun_notifier();

	panel_info(ctx, "samsung common panel-%d driver has been probed\n", ctx->id);

	return 0;

err_panel:
	drm_panel_remove(&ctx->panel);
	panel_err(ctx, "failed to probe samsung panel driver(%d)\n", ret);

	return ret;
}
EXPORT_SYMBOL(exynos_panel_probe);

void exynos_panel_remove(struct mipi_dsi_device *dsi)
{
	struct exynos_panel *ctx = mipi_dsi_get_drvdata(dsi);

	mipi_dsi_detach(dsi);
	drm_panel_remove(&ctx->panel);
	drm_bridge_remove(&ctx->exynos_bridge.base);
	devm_backlight_device_unregister(ctx->dev, ctx->bl);
	device_remove_file(&dsi->dev, &dev_attr_active_off);
}
EXPORT_SYMBOL(exynos_panel_remove);

MODULE_AUTHOR("Jiun Yu <jiun.yu@samsung.com>");
MODULE_DESCRIPTION("MIPI-DSI based Samsung common panel driver");
MODULE_LICENSE("GPL");

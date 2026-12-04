/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */

#include <dpu_trace.h>
#include <drm/drm_of.h>
#include <drm/drm_crtc_helper.h>
#include <drm/drm_panel.h>
#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_modes.h>
#include <drm/drm_vblank.h>
#include <exynos_display_common.h>

#include <linux/clk.h>
#include <linux/debugfs.h>
#include <linux/gpio/consumer.h>
#include <linux/irq.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/of_device.h>
#include <linux/of_gpio.h>
#include <linux/of_graph.h>
#include <linux/phy/phy.h>
#include <linux/regulator/consumer.h>
#include <linux/component.h>
#include <linux/iommu.h>
#include <linux/of_reserved_mem.h>
#include <linux/delay.h>
#include <linux/dma-heap.h>
#include <linux/iosys-map.h>

#include <video/mipi_display.h>

#include <soc/samsung/exynos-cpupm.h>

#include <exynos_drm_crtc.h>
#include <exynos_drm_connector.h>
#include <exynos_drm_dsim.h>
#include <exynos_drm_dsim_sync_cmd.h>
#include <exynos_drm_decon.h>
#include <exynos_drm_profiler.h>
#include <exynos_drm_bridge.h>

static int dpu_sync_cmd_log_level = 6;
module_param(dpu_sync_cmd_log_level, int, 0600);
MODULE_PARM_DESC(dpu_sync_cmd_log_level, "log level for dsim sync command [default : 6]");

#define SYNC_CMD_NAME "exynos-sync-cmd"
#define dsim_sync_info(sync_cmd, fmt, ...)	\
	dpu_pr_info(SYNC_CMD_NAME, (sync_cmd)->id, dpu_sync_cmd_log_level, fmt, ##__VA_ARGS__)

#define dsim_sync_warn(sync_cmd, fmt, ...)	\
	dpu_pr_warn(SYNC_CMD_NAME, (sync_cmd)->id, dpu_sync_cmd_log_level, fmt, ##__VA_ARGS__)

#define dsim_sync_err(sync_cmd, fmt, ...)	\
	dpu_pr_err(SYNC_CMD_NAME, (sync_cmd)->id, dpu_sync_cmd_log_level, fmt, ##__VA_ARGS__)

#define dsim_sync_debug(sync_cmd, fmt, ...)	\
	dpu_pr_debug(SYNC_CMD_NAME, (sync_cmd)->id, dpu_sync_cmd_log_level, fmt, ##__VA_ARGS__)

inline void dsim_enable_sync_command(struct dsim_device *dsim)
{
	if (!dsim || !dsim->sync_cmd)
		return;

	dsim->sync_cmd->enabled = true;
}
inline void dsim_disable_sync_command(struct dsim_device *dsim)
{
	if (!dsim || !dsim->sync_cmd)
		return;

	dsim->sync_cmd->enabled = false;
}

static inline bool is_sync_cmd_enabled(const struct dsim_device *dsim)
{
	if (!dsim)
		return false;

	if (!dsim->sync_cmd || !dsim->sync_cmd->enabled)
		return false;

	return true;
}

static void dsim_sync_cmd_timeout_handler(struct timer_list *arg)
{
	struct dsim_sync_cmd *sync_cmd = from_timer(sync_cmd, arg, cmd_timer);
	queue_work(system_unbound_wq, &sync_cmd->cmd_work);
}

static void dsim_sync_cmd_fail_detector(struct work_struct *work)
{
	struct dsim_sync_cmd *sync_cmd = container_of(work, struct dsim_sync_cmd, cmd_work);
	struct dsim_device *dsim = sync_cmd->dsim;

	dsim_sync_debug(sync_cmd, "+\n");

	mutex_lock(&dsim->cmd_lock);
	if (!is_dsim_enabled(dsim)) {
		dsim_sync_err(dsim, "DSIM is not ready. state(%d)\n",
				dsim->state);
		goto exit;
	}

	/* If already FIFO empty even though the timer is no pending */
	if (!timer_pending(&sync_cmd->cmd_timer)
			&& dsim_reg_is_fifo_empty(sync_cmd->id, CMD_FIFO_SYNC_PH)) {
		reinit_completion(&sync_cmd->ph_wr_comp);
		dsim_reg_clear_int(sync_cmd->id, DSIM_INTSRC_SYNC_CMD_PH_FIFO_EMPTY);
		goto exit;
	}

exit:
	mutex_unlock(&dsim->cmd_lock);

	dsim_sync_debug(sync_cmd, "-\n");
}

void dsim_sync_cmd_irq_handler(struct dsim_device *dsim, unsigned int int_src)
{
	struct dsim_sync_cmd *sync_cmd;

	if (!is_sync_cmd_enabled(dsim))
		return;

	sync_cmd = dsim->sync_cmd;
	if (int_src & DSIM_INTSRC_SYNC_CMD_PH_FIFO_EMPTY) {
		DPU_ATRACE_INSTANT("SYNC_CMD_PH_FIFO_EMPTY");
		del_timer(&sync_cmd->cmd_timer);
		complete(&sync_cmd->ph_wr_comp);
		dsim_sync_debug(sync_cmd, "SYNC_CMD_PH_FIFO_EMPTY irq occurs\n");
	}
	if (int_src & DSIM_INTSRC_SYNC_CMD_PL_FIFO_EMPTY){
		DPU_ATRACE_INSTANT("SYNC_CMD_PL_FIFO_EMPTY");
		dsim_sync_debug(sync_cmd, "SYNC_CMD_PL_FIFO_EMPTY irq occurs\n");
	}

	return;
}

static void
dsim_long_sync_data_wr(struct dsim_sync_cmd *sync_cmd, const u8 buf[], size_t len)
{
	const u8 *end = buf + len;
	u32 payload = 0;

	dsim_sync_debug(sync_cmd, "sync payload length(%zu)\n", len);

	while (buf < end) {
		size_t pkt_size = min_t(size_t, 4, end - buf);

		if (pkt_size == 4)
			payload = buf[0] | buf[1] << 8 | buf[2] << 16 | buf[3] << 24;
		else if (pkt_size == 3)
			payload = buf[0] | buf[1] << 8 | buf[2] << 16;
		else if (pkt_size == 2)
			payload = buf[0] | buf[1] << 8;
		else if (pkt_size == 1)
			payload = buf[0];

		dsim_reg_wr_tx_sync_payload(sync_cmd->id, payload);
		dsim_sync_debug(sync_cmd, "pkt_size %zu payload: %#x\n", pkt_size, payload);

		buf += pkt_size;
	}
}

#define PACKET_TYPE(p) ((p)->header[0] & 0x3f)
static void
_dsim_write_sync_data(struct dsim_sync_cmd *sync_cmd, const struct mipi_dsi_packet *packet)
{
	struct dsim_device *dsim = sync_cmd->dsim;
	struct exynos_drm_crtc *exynos_crtc = dsim_get_exynos_crtc(dsim);
	u8 type = PACKET_TYPE(packet);

	DPU_EVENT_LOG("DSIM_SYNC_COMMAND", exynos_crtc, EVENT_FLAG_LONG,
			dpu_dsi_packet_to_string, packet);

	if (mipi_dsi_packet_format_is_long(type))
		dsim_long_sync_data_wr(sync_cmd, packet->payload, packet->payload_length);

	dsim_reg_wr_tx_sync_header(sync_cmd->id, type, packet->header[1], packet->header[2],
			false);
}

static void dsim_start_sync_cmd(struct dsim_device *dsim)
{
	const struct decon_device *decon = dsim_get_decon(dsim);

	decon_reg_set_shd_up_option(decon->id, (struct decon_config *)&decon->config);
}

static int
dsim_write_sync_data(struct dsim_sync_cmd *sync_cmd, const struct mipi_dsi_msg *msg)
{
	struct dsim_device *dsim;
	struct mipi_dsi_packet packet;
	int ret = 0;
	u8 type;

	dsim_sync_debug(sync_cmd, "type[%#x], cmd[%#x], tx_len[%zu]\n",
			msg->type, *(u8 *)msg->tx_buf, msg->tx_len);

	ret = mipi_dsi_create_packet(&packet, msg);
	type = PACKET_TYPE(&packet);
	if (ret) {
		dsim_sync_info(sync_cmd, "ID(%#x): is not supported.\n", type);
		return ret;
	}

	dsim = sync_cmd->dsim;
	if (dsim_exit_pll_sleep(dsim))
		goto err_exit;

	if (dsim->config.burst_cmd_en) {
		dsim_reg_enable_packetgo(dsim->id, false);
		dsim->burst_cmd.init_done = 0;
	}

	reinit_completion(&sync_cmd->ph_wr_comp);
	dsim_reg_clear_int(dsim->id, DSIM_INTSRC_SYNC_CMD_PH_FIFO_EMPTY);

	/* Run write-fail dectector */
	mod_timer(&sync_cmd->cmd_timer, jiffies + msecs_to_jiffies(MIPI_WR_TIMEOUT_MS));

	_dsim_write_sync_data(sync_cmd, &packet);

	/* set packet go ready*/
	if (dsim->config.burst_cmd_en)
		dsim_reg_set_packetgo_ready(dsim->id);

	dsim_start_sync_cmd(dsim);
	dsim_sync_debug(sync_cmd, "ID(%#x): sync cmd transfer is triggered(%#x)\n",
			type, packet.header[1]);

err_exit:
	dsim_allow_pll_sleep(dsim);
	return ret ? ret : msg->tx_len;
}

static bool __check_sync_cmd(struct dsim_sync_cmd *sync_cmd, const struct mipi_dsi_msg *msg)
{
	struct dsim_device *dsim;
	const u8 *tx = msg->tx_buf;

	if (!sync_cmd || !sync_cmd->dsim) {
		pr_warn("Not support sync command\n");
		return -EINVAL;
	}

	dsim = sync_cmd->dsim;
	if (!is_dsim_enabled(dsim)) {
		dsim_sync_err(sync_cmd, "Not ready(%d)\n", dsim->state);
		return -EAGAIN;
	}

	if (mipi_dsi_packet_format_is_long(msg->type)) {
		if (dsim_check_fifo_threshold(dsim, CMD_FIFO_SYNC_PL,
					ALIGN(msg->tx_len, 4)))
			return -EINVAL;
	}

	if (exynos_mipi_dsi_packet_format_is_read(msg->type)) {
		dsim_sync_err(sync_cmd, "Not support synchronous read\n");
		return -EINVAL;
	}

	if (dsim_check_fifo_threshold(dsim, CMD_FIFO_SYNC_PH, 1)) {
		dsim_sync_err(sync_cmd, "ID(%#x): sync cmd(%#x) don't available\n",
				msg->type, tx[0]);
		return -EINVAL;
	}

	if (dsim_wait_fifo_empty(dsim, CMD_FIFO_PH | CMD_FIFO_PL)) {
		dsim_sync_err(sync_cmd, "failed to transfer sync cmd @ generic cmd is pended\n");
		return -EINVAL;
	}

	return 0;
}

#define DSIM_SYNC_CMD_CHANGE_TO_LONG
static int __init_sync_msg(struct mipi_dsi_msg *msg, struct mipi_dsi_device *dsi,
                           const void *data, size_t len)
{
	msg->channel = dsi->channel;
	msg->tx_buf = data;
	msg->tx_len = len;

	switch (len) {
	case 0:
		return -EINVAL;
	case 1:
		msg->type = MIPI_DSI_DCS_SHORT_WRITE;
		break;

	case 2:
		msg->type = MIPI_DSI_DCS_SHORT_WRITE_PARAM;
		break;

	default:
		msg->type = MIPI_DSI_DCS_LONG_WRITE;
		break;
	}
	if (dsi->mode_flags & MIPI_DSI_MODE_LPM)
		msg->flags |= MIPI_DSI_MSG_USE_LPM;

#if defined(DSIM_SYNC_CMD_CHANGE_TO_LONG)
	if (!mipi_dsi_packet_format_is_long(msg->type)) {
		msg->type = MIPI_DSI_DCS_LONG_WRITE;
		msg->tx_len = 2;
	}
#endif

	return 0;
}

int exynos_dcs_sync_write(struct mipi_dsi_device *dsi, const void *data, size_t len)
{
	int ret;
	struct dsim_device *dsim;
	struct dsim_sync_cmd *sync_cmd;
	struct mipi_dsi_msg msg = {0, };

	if (__init_sync_msg(&msg, dsi, data, len))
		return -EINVAL;

	dsim = host_to_dsi(dsi->host);
	sync_cmd = dsim->sync_cmd;

	mutex_lock(&dsim->cmd_lock);
	if (__check_sync_cmd(sync_cmd, &msg)) {
		mutex_unlock(&dsim->cmd_lock);
		return -EINVAL;
	}
	dsim_sync_debug(sync_cmd, "+\n");
	dsim_check_cmd_transfer_mode(dsim, &msg);
	ret = dsim_write_sync_data(sync_cmd, &msg);
	mutex_unlock(&dsim->cmd_lock);

	dsim_sync_debug(sync_cmd, "-\n");

	return ret;
}
EXPORT_SYMBOL(exynos_dcs_sync_write);

static int dsim_sync_write_cmd_set(struct dsim_device *dsim,
			      struct mipi_dsi_msg *msgs, int msg_cnt,
			      bool wait_vsync, bool wait_fifo)
{
	struct mipi_dsi_msg *msg;
	struct mipi_dsi_packet packet;
	struct exynos_drm_crtc *exynos_crtc = dsim_get_exynos_crtc(dsim);
	int i;
	int ret = 0;

	DPU_ATRACE_BEGIN(__func__);
	dsim_sync_debug(dsim->sync_cmd, "+\n");

	if (dsim->config.burst_cmd_en == 0) {
		dsim_sync_err(dsim->sync_cmd, "MIPI burst command is not supported\n");
		ret = -EINVAL;
		goto err_exit;
	}

	if (!dsim->burst_cmd.init_done) {
		dsim_reg_set_burst_cmd(dsim->id, dsim->config.mode);
		dsim->burst_cmd.init_done = 1;
	}

	dsim_sync_debug(dsim->sync_cmd, "total_msg_cnt:%d\n", msg_cnt);

	reinit_completion(&dsim->ph_wr_comp);
	dsim_reg_clear_int(dsim->id, DSIM_INTSRC_SYNC_CMD_PH_FIFO_EMPTY);

	for (i = 0; i < msg_cnt; i++) {
		msg = &msgs[i];

		if (exynos_mipi_dsi_packet_format_is_read(msg->type))
			goto err_exit;

		ret = mipi_dsi_create_packet(&packet, msg);
		if (ret) {
			dsim_sync_info(dsim->sync_cmd, "ID(%#x): is not supported.\n",	msg->type);
			goto err_exit;
		}

		_dsim_write_sync_data(dsim->sync_cmd, &packet);
	}

	if (wait_vsync && exynos_crtc)
		drm_crtc_wait_one_vblank(&exynos_crtc->base);

	/* set packet go ready*/
	dsim_reg_set_packetgo_ready(dsim->id);
	if (dsim->config.mode == DSIM_COMMAND_MODE)
		dsim_reg_release_prt_on1(dsim->id);
	if (wait_fifo)
		dsim_wait_fifo_empty(dsim, CMD_FIFO_SYNC_PH);
	else {
		/* timer is running, but already command is transferred */
		if (dsim_reg_is_fifo_empty(dsim->id, CMD_FIFO_SYNC_PH))
			del_timer(&dsim->cmd_timer);

		dsim_sync_debug(dsim->sync_cmd, "Doesn't need to wait fifo_completion\n");
	}

	dsim_sync_debug(dsim->sync_cmd, "-\n");

err_exit:
	DPU_ATRACE_END(__func__);

	return ret;
}

int dsim_sync_host_cmdset_transfer(struct mipi_dsi_host *host,
			      struct mipi_dsi_msg *msgs, int msg_cnt,
			      bool wait_vsync, bool wait_fifo)
{
	struct dsim_device *dsim = host_to_dsi(host);
	bool doze_suspend;
	bool ulps;
	int ret = 0;

	mutex_lock(&dsim->cmd_lock);
	doze_suspend = is_dsim_doze_suspended(dsim);
	ulps = (dsim->state == DSIM_STATE_ULPS);
	if (!is_dsim_enabled(dsim) && (!doze_suspend && !ulps)) {
		dsim_sync_err(dsim->sync_cmd, "Not ready(%d)\n", dsim->state);
		ret = -EINVAL;
		goto err_exit;
	}

	if (doze_suspend)
		dsim_enable_locked(dsim->encoder);
	else if (ulps)
		dsim_exit_ulps_locked(dsim);

	ret = dsim_wait_fifo_empty(dsim, CMD_FIFO_PH | CMD_FIFO_PL);
	if (ret) {
		dsim_sync_err(dsim->sync_cmd, "failed to transfer cmd_set @ cmd is pended\n");
		goto err_exit;
	}

	dsim_check_cmd_transfer_mode(dsim, &msgs[0]);

	ret = dsim_sync_write_cmd_set(dsim, msgs, msg_cnt, wait_vsync, wait_fifo);

	if (doze_suspend)
		dsim_disable_locked(dsim->encoder);
	else if (ulps)
		dsim_enter_ulps_locked(dsim);

err_exit:
	mutex_unlock(&dsim->cmd_lock);

	return ret;
}
EXPORT_SYMBOL(dsim_sync_host_cmdset_transfer);

struct dsim_sync_cmd *exynos_sync_cmd_register(struct dsim_device *dsim)
{
	struct dsim_sync_cmd *sync_cmd;

	if (!IS_ENABLED(CONFIG_EXYNOS_DSIM_SYNC_CMD)) {
		pr_info("sync-command feature is not supported\n");
		return NULL;
	}

	sync_cmd = devm_kzalloc(dsim->dev, sizeof(struct dsim_sync_cmd), GFP_KERNEL);
	if (!sync_cmd) {
		pr_err("failed to alloc sync_cmd");
		return NULL;
	}

	sync_cmd->dsim = dsim;
	sync_cmd->id = dsim->id;
	sync_cmd->s_cmd_sram = dsim->s_cmd_sram;

	init_completion(&sync_cmd->ph_wr_comp);
	init_completion(&sync_cmd->rd_comp);

	timer_setup(&sync_cmd->cmd_timer, dsim_sync_cmd_timeout_handler, 0);
	INIT_WORK(&sync_cmd->cmd_work, dsim_sync_cmd_fail_detector);

	return sync_cmd;
}

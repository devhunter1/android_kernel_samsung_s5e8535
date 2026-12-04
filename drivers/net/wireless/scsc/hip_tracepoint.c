/*****************************************************************************
 *
 * Copyright (c) 2014 - 2022 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/
#include <linux/cpufreq.h>

#include <linux/ktime.h>
#include "hip_tracepoint.h"

#include "debug.h"

#include "slsi_tracepoint_debug.h"

static struct {
	/* reference to minor number */
	u32               minor;
	u32               record_num;
	void             *hip_tp_client;
} hip4_tracepoint_dev;

static u32 tp_tput_rx;
static u32 tp_tput_tx;

void hip4_tracepoint_tput_monitor(void *client_ctx, u32 state, u32 tput_tx, u32 tput_rx)
{
	if ((tp_tput_tx == tput_tx) && (tp_tput_rx == tput_rx))
		return;

	tp_tput_tx = tput_tx;
	tp_tput_rx = tput_rx;

	/* Generate the TX sample, in bps, Kbps, or Mbps */
	if (tput_tx < 1000) {
		SCSC_HIP4_TRACEPOINT_THROUG(hip4_tracepoint_dev.minor, 1, (tput_tx & 0xff00) >> 8, tput_tx & 0xff);
	} else if ((tput_tx >= 1000) && (tput_tx < (1000 * 1000))) {
		tput_tx = tput_tx / 1000;
		SCSC_HIP4_TRACEPOINT_THROUG_K(hip4_tracepoint_dev.minor, 1, (tput_tx & 0xff00) >> 8, tput_tx & 0xff);
	} else {
		tput_tx = tput_tx / (1000 * 1000);
		SCSC_HIP4_TRACEPOINT_THROUG_M(hip4_tracepoint_dev.minor, 1, (tput_tx & 0xff00) >> 8, tput_tx & 0xff);
	}

	/* Generate the RX sample, in bps, Kbps, or Mbps */
	if (tput_rx < 1000) {
		SCSC_HIP4_TRACEPOINT_THROUG(hip4_tracepoint_dev.minor, 0, (tput_rx & 0xff00) >> 8, tput_rx & 0xff);
	} else if ((tput_rx >= 1000) && (tput_rx < (1000 * 1000))) {
		tput_rx = tput_rx / 1000;
		SCSC_HIP4_TRACEPOINT_THROUG_K(hip4_tracepoint_dev.minor, 0, (tput_rx & 0xff00) >> 8, tput_rx & 0xff);
	} else {
		tput_rx = tput_rx / (1000 * 1000);
		SCSC_HIP4_TRACEPOINT_THROUG_M(hip4_tracepoint_dev.minor, 0, (tput_rx & 0xff00) >> 8, tput_rx & 0xff);
	}
}

void hip4_tracepoint_create(struct slsi_dev *sdev)
{
	hip4_tracepoint_dev.minor = HIP_TRACEPOINT_MINOR;
	hip4_tracepoint_dev.record_num = 0;

	hip4_tracepoint_dev.hip_tp_client = slsi_traffic_mon_client_register(
		sdev,
		&hip4_tracepoint_dev,
		TRAFFIC_MON_CLIENT_MODE_PERIODIC,
		0,
		0,
		TRAFFIC_MON_DIR_DEFAULT,
		"hip_tracepoint_cli",
		hip4_tracepoint_tput_monitor);

	if (!(hip4_tracepoint_dev.hip_tp_client)) {
		SLSI_WARN(sdev, "Failed to register hip tracepoint traffic monitor client\n");
		return;
	}

	return;
}

#ifdef CONFIG_SCSC_WLAN_HIP5
void handle_hip5_tracepoint_q(u32 cpu, u32 freq, u32 minor, u32 param1, u32 param2, u32 param3, u32 param4, u32 param5)
{
	char *action = NULL;
	char *direction = NULL;

	if (param5 == 1) {
		action = "Read";
	} else {
		action = "Update";
	}

	switch(param2){
		case HIP5_MIF_Q_FH_CTRL:
			direction = "FH_CTRL";
			break;
		case HIP5_MIF_Q_FH_PRI0:
			direction = "FH_PRI0";
			break;
		case HIP5_MIF_Q_FH_SKB0:
			direction = "FH_SKB0";
			break;
		case HIP5_MIF_Q_FH_RFBC:
			direction = "FH_RFBC";
			break;
		case HIP5_MIF_Q_FH_RFBD0:
			direction = "FH_RFBD0";
			break;
		case HIP5_MIF_Q_TH_CTRL:
			direction = "TH_CTRL";
			break;
		case HIP5_MIF_Q_TH_DAT0:
			direction = "TH_DAT0";
			break;
		case HIP5_MIF_Q_TH_RFBC:
			direction = "TH_RFBC";
			break;
		case HIP5_MIF_Q_TH_RFBD0:
			direction = "TH_RFBD0";
			break;
		case HIP5_MIF_Q_FH_PRI1:
			direction = "FH_PRI1";
			break;
		case HIP5_MIF_Q_FH_SKB1:
			direction = "FH_SKB1";
			break;
		case HIP5_MIF_Q_FH_RFBD1:
			direction = "FH_RFBD1";
			break;
		case HIP5_MIF_Q_TH_DAT1:
			direction = "TH_DAT1";
			break;
		case HIP5_MIF_Q_TH_RFBD1:
			direction = "TH_RFBD1";
			break;
		case HIP5_MIF_Q_FH_DAT0:
			direction = "FH_DAT0";
			break;
		case HIP5_MIF_Q_FH_DAT1:
			direction = "FH_DAT1";
			break;
		case HIP5_MIF_Q_FH_DAT2:
			direction = "FH_DAT2";
			break;
		case HIP5_MIF_Q_FH_DAT3:
			direction = "FH_DAT3";
			break;
		case HIP5_MIF_Q_FH_DAT4:
			direction = "FH_DAT4";
			break;
		case HIP5_MIF_Q_FH_DAT5:
			direction = "FH_DAT5";
			break;
		case HIP5_MIF_Q_FH_DAT6:
			direction = "FH_DAT6";
			break;
		case HIP5_MIF_Q_FH_DAT7:
			direction = "FH_DAT7";
			break;
		case HIP5_MIF_Q_FH_DAT8:
			direction = "FH_DAT8";
			break;
		case HIP5_MIF_Q_FH_DAT9:
			direction = "FH_DAT9";
			break;
		default:
			break;
	}
	HIP5_TRACEPOINT_Q_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, param2, direction, action, param3, param4);
	return;
}
#else
void handle_hip4_tracepoint_q(u32 cpu, u32 freq, u32 minor, u32 param1, u32 param2, u32 param3, u32 param4, u32 param5)
{
	char *action = NULL;
	char *direction = NULL;

	if (param5 == 1) {
		action = "Read";
	} else {
		action = "Update";
	}

	switch(param2){
		case HIP4_MIF_Q_FH_CTRL:
			direction = "FH_CTRL";
			break;
		case HIP4_MIF_Q_FH_DAT:
			direction = "FH_DAT";
			break;
		case HIP4_MIF_Q_FH_RFB:
			direction = "FH_RFB";
			break;
		case HIP4_MIF_Q_TH_CTRL:
			direction = "TH_CTRL";
			break;
		case HIP4_MIF_Q_TH_DAT:
			direction = "TH_DAT";
			break;
		case HIP4_MIF_Q_TH_RFB:
			direction = "TH_RFB";
			break;
		default:
			break;
	}
	HIP4_TRACEPOINT_Q_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, param2, direction, action, param3, param4);
	return;
}
#endif

void __hip4_tracepoint_update_record(u32 minor, u32 param1, u32 param2, u32 param3, u32 param4, u32 param5)
{
	u32                     cpu;
	u32                     freq = 0;
	char *temp_char = NULL;
	int temp_int = 0;
	u32 temp_u32 = 0;

	cpu = smp_processor_id();
	freq = (cpufreq_quick_get(cpu) / 1000) & 0xfff;
	switch(param1){
#ifdef CONFIG_SCSC_WLAN_HIP5
		case HIP5_TRACEPOINT_Q:
			handle_hip5_tracepoint_q(cpu, freq, minor, param1, param2, param3, param4, param5);
			break;
#else
		case HIP4_TRACEPOINT_Q:
			handle_hip4_tracepoint_q(cpu, freq, minor, param1, param2, param3, param4, param5);
			break;
#endif
		case HIP4_TRACEPOINT_MBULK:
			if (param2 == MBULK_POOL_ID_CTRL) {
				temp_char = "CTRL";
			} else {
				temp_char = "DATA";
			}
			HIP4_TRACEPOINT_MBULK_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, temp_char, param3, param5);
			break;
		case HIP4_TRACEPOINT_SIGNAL_CTRLTX:
			temp_int = (param3 << 8) | param4;
			HIP4_TRACEPOINT_SIGNAL_CTRLTX_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, temp_int);
			break;
		case HIP4_TRACEPOINT_SIGNAL_CTRLRX:
			temp_int = (param3 << 8) | param4;
			HIP4_TRACEPOINT_SIGNAL_CTRLRX_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, temp_int);
			break;
		case HIP4_TRACEPOINT_THROUG:
			temp_int = (param3 << 8) | param4;
			if (param2 == 1) {
				temp_char = "TX";
			} else {
				temp_char = "RX";
			}
			HIP4_TRACEPOINT_THROUG_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, temp_char, temp_int);
			break;
		case HIP4_TRACEPOINT_THROUG_K:
			temp_int = (param3 << 8) | param4;
			if (param2 == 1) {
				temp_char = "TX";
			} else {
				temp_char = "RX";
			}
			HIP4_TRACEPOINT_THROUG_K_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, temp_char, temp_int);
			break;
		case HIP4_TRACEPOINT_THROUG_M:
			temp_int = (param3 << 8) | param4;
			if (param2 == 1) {
				temp_char = "TX";
			} else {
				temp_char = "RX";
			}
			HIP4_TRACEPOINT_THROUG_M_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, temp_char, temp_int);
			break;
		case HIP4_TRACEPOINT_STOP_Q:
			break;
		case HIP4_TRACEPOINT_START_Q:
			break;
		case HIP4_TRACEPOINT_QREF:
			break;
		case HIP4_TRACEPOINT_PEER:
			if (param2 == 1) {
				temp_char = "TX";
			} else {
				temp_char = "RX";
			}
			HIP4_TRACEPOINT_PEER_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, temp_char, param3, param4);
			break;
		case HIP4_TRACEPOINT_PKT_TX:
			break;
		case HIP4_TRACEPOINT_PKT_TX_HIP4:
			temp_u32 = (param3 << 8) | param4;
			HIP4_TRACEPOINT_PKT_TX_HIP4_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, temp_u32);
			break;
		case HIP4_TRACEPOINT_PKT_TX_FB:
			temp_u32 = (param3 << 8) | param4;
			HIP4_TRACEPOINT_PKT_TX_FB_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, temp_u32);
			break;
		case HIP4_TRACEPOINT_SUSPEND:
			HIP4_TRACEPOINT_SUSPEND_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq);
			break;
		case HIP4_TRACEPOINT_RESUME:
			HIP4_TRACEPOINT_RESUME_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq);
			break;
		case HIP4_TRACEPOINT_QFULL:
			HIP4_TRACEPOINT_QFULL_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, param4);
			break;
		case HIP4_TRACEPOINT_MFULL:
			HIP4_TRACEPOINT_MFULL_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq);
			break;
		case HIP4_TRACEPOINT_INT:
			if (param4 == 2) {
				temp_char = "FB";
			} else if (param4 == 1) {
				temp_char = "CTRL";
			} else {
				temp_char = "DATA";
			}
			HIP4_TRACEPOINT_INT_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, temp_char);
			break;
		case HIP4_TRACEPOINT_INT_OUT:
			if (param4 == 2) {
				temp_char = "FB";
			} else if (param4 == 1) {
				temp_char = "CTRL";
			} else {
				temp_char = "DATA";
			}
			HIP4_TRACEPOINT_INT_OUT_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, temp_char);
			break;
		case HIP4_TRACEPOINT_INT_BH:
			if (param4 == 2) {
				temp_char = "FB";
			} else if (param4 == 1) {
				temp_char = "CTRL";
			} else {
				temp_char = "DATA";
			}
			HIP4_TRACEPOINT_INT_BH_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, temp_char);
			break;
		case HIP4_TRACEPOINT_INT_OUT_BH:
			if (param4 == 2) {
				temp_char = "FB";
			} else if (param4 == 1) {
				temp_char = "CTRL";
			} else {
				temp_char = "DATA";
			}
			HIP4_TRACEPOINT_INT_OUT_BH_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, temp_char);
			break;
		case HIP4_TRACEPOINT_RESET:
			HIP4_TRACEPOINT_RESET_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq);
			break;
		default:
			break;
	}
}

void __txbp_tracepoint_update_record(u32 param1, u32 param2, u32 param3, u32 param4, u32 param5, u32 param6, u32 param7)
{
	u32                     cpu;
	u32                     freq = 0;

	cpu = smp_processor_id();
	freq = (cpufreq_quick_get(cpu) / 1000) & 0xfff;

	switch(param1){
		case TXBP_TRACEPOINT_SHOWCOD:
			TXBP_TRACEPOINT_SHOWCOD_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, param2, param3, param4, param5, param6, param7);
			break;
		case TXBP_TRACEPOINT_FWRETURN:
			TXBP_TRACEPOINT_FWRETURN_PRINTF(hip4_tracepoint_dev.record_num++, cpu, freq, param2);
			break;
		default:
			break;
	}
}

void hip4_tracepoint_update_record(u32 minor, u32 param1, u32 param2, u32 param3, u32 param4, u32 param5)
{
	__hip4_tracepoint_update_record(minor, param1, param2, param3, param4, param5);
}

void txbp_tracepoint_update_record(u32 param1, u32 param2, u32 param3, u32 param4, u32 param5, u32 param6, u32 param7)
{
	__txbp_tracepoint_update_record(param1, param2, param3, param4, param5, param6, param7);
}

void hip4_tracepoint_destroy(struct slsi_dev *sdev)
{
	slsi_traffic_mon_client_unregister(sdev, hip4_tracepoint_dev.hip_tp_client);
}

/****************************************************************************
 *
 * Copyright (c) 2014 - 2022 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/

#ifndef __HIP_TRACEPOINT_H__
#define __HIP_TRACEPOINT_H__

#include "dev.h"

#define HIP_TRACEPOINT_MINOR      1

#ifdef CONFIG_SCSC_WLAN_HIP5
#define HIP5_TRACEPOINT_Q                  0x10
#else
#define HIP4_TRACEPOINT_Q                  0x11
#endif

#define HIP4_TRACEPOINT_SIGNAL_CTRLTX      0x20
#define HIP4_TRACEPOINT_SIGNAL_CTRLRX      0x21
#define HIP4_TRACEPOINT_THROUG             0x22
#define HIP4_TRACEPOINT_THROUG_K           0x23
#define HIP4_TRACEPOINT_THROUG_M           0x24
#define HIP4_TRACEPOINT_STOP_Q             0x25
#define HIP4_TRACEPOINT_START_Q            0x26
#define HIP4_TRACEPOINT_QREF               0x27
#define HIP4_TRACEPOINT_PEER               0x29
#define HIP4_TRACEPOINT_PKT_TX             0x40
#define HIP4_TRACEPOINT_PKT_TX_HIP4        0x41
#define HIP4_TRACEPOINT_PKT_TX_FB          0x42
#define HIP4_TRACEPOINT_SUSPEND            0x50
#define HIP4_TRACEPOINT_RESUME             0x51
#define TXBP_TRACEPOINT_SHOWCOD            0x60
#define TXBP_TRACEPOINT_FWRETURN           0x61

#define HIP4_TRACEPOINT_MBULK              0xaa
#define HIP4_TRACEPOINT_QFULL              0xbb
#define HIP4_TRACEPOINT_MFULL              0xcc
#define HIP4_TRACEPOINT_INT                0xdd
#define HIP4_TRACEPOINT_INT_OUT            0xee
#define HIP4_TRACEPOINT_INT_BH             0xde
#define HIP4_TRACEPOINT_INT_OUT_BH         0xef
#define HIP4_TRACEPOINT_RESET              0xff

void hip4_tracepoint_create(struct slsi_dev *sdev);
void hip4_tracepoint_destroy(struct slsi_dev *sdev);

void hip4_tracepoint_update_record(u32 minor, u32 param1, u32 param2, u32 param3, u32 param4, u32 param5);
void txbp_tracepoint_update_record(u32 param1, u32 param2, u32 param3, u32 param4, u32 param5, u32 param6, u32 param7);

#ifdef CONFIG_SCSC_WLAN_HIP5
#define SCSC_HIP5_TRACEPOINT_Q(minor, q, idx_w_value, idx_r_value, rw) \
	hip4_tracepoint_update_record(minor, HIP5_TRACEPOINT_Q, q, idx_w_value, idx_r_value, rw)
#else
#define SCSC_HIP4_TRACEPOINT_Q(minor, q, idx_w_value, idx_r_value, rw) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_Q, q, idx_w_value, idx_r_value, rw)
#endif

#define SCSC_HIP4_TRACEPOINT_QREF(minor, ref, q) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_QREF, (ref & 0xff0000) >> 16, (ref & 0xff00) >> 8, (ref & 0xf0) | q, 0)

#define SCSC_HIP4_TRACEPOINT_SIGNAL_CTRLTX(minor, bytes16_h, bytes16_l) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_SIGNAL_CTRLTX, 0, bytes16_h, bytes16_l, 0)

#define SCSC_HIP4_TRACEPOINT_SIGNAL_CTRLRX(minor, bytes16_h, bytes16_l) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_SIGNAL_CTRLRX, 0, bytes16_h, bytes16_l, 0)

#define SCSC_HIP4_TRACEPOINT_THROUG(minor, rx_tx, bytes16_h, bytes16_l) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_THROUG, rx_tx, bytes16_h, bytes16_l, 0)

#define SCSC_HIP4_TRACEPOINT_THROUG_K(minor, rx_tx, bytes16_h, bytes16_l) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_THROUG_K, rx_tx, bytes16_h, bytes16_l, 0)

#define SCSC_HIP4_TRACEPOINT_THROUG_M(minor, rx_tx, bytes16_h, bytes16_l) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_THROUG_M, rx_tx, bytes16_h, bytes16_l, 0)

#define SCSC_HIP4_TRACEPOINT_STOP_Q(minor, vif_id) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_STOP_Q, 0, 0, vif_id, 0)

#define SCSC_HIP4_TRACEPOINT_START_Q(minor, vif_id) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_START_Q, 0, 0, vif_id, 0)

#define SCSC_HIP4_TRACEPOINT_MBULK(minor, free_cnt, clas, tot_num) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_MBULK, clas, free_cnt, 0, tot_num)

#define SCSC_HIP4_TRACEPOINT_QFULL(minor, q) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_QFULL, 0, 0, q, 0)

#define SCSC_HIP4_TRACEPOINT_MFULL(minor) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_MFULL, 0, 0, 0, 0)

#define SCSC_HIP4_TRACEPOINT_INT(minor, id) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_INT, 0, 0, id, 0)

#define SCSC_HIP4_TRACEPOINT_INT_OUT(minor, id) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_INT_OUT, 0, 0, id, 0)

#define SCSC_HIP4_TRACEPOINT_INT_BH(minor, id) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_INT_BH, 0, 0, id, 0)

#define SCSC_HIP4_TRACEPOINT_INT_OUT_BH(minor, id) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_INT_OUT_BH, 0, 0, id, 0)

#define SCSC_HIP4_TRACEPOINT_RESET(minor) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_RESET, 0, 0, 0, 0)

#define SCSC_HIP4_TRACEPOINT_VIF_PEER(minor, tx, vif, peer_index) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_PEER, tx, vif, peer_index, 0)


#define SCSC_HIP4_TRACEPOINT_PKT_TX(minor, host_tag) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_PKT_TX, 0, (host_tag >> 8) & 0xff, host_tag & 0xff, 0)

#define SCSC_HIP4_TRACEPOINT_PKT_TX_HIP4(minor, host_tag) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_PKT_TX_HIP4, 0, (host_tag >> 8) & 0xff, host_tag & 0xff, 0)

#define SCSC_HIP4_TRACEPOINT_PKT_TX_FB(minor, host_tag) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_PKT_TX_FB, 0, (host_tag >> 8) & 0xff, host_tag & 0xff, 0)

#define SCSC_HIP4_TRACEPOINT_SUSPEND(minor) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_SUSPEND, 0, 0, 0, 0)

#define SCSC_HIP4_TRACEPOINT_RESUME(minor) \
	hip4_tracepoint_update_record(minor, HIP4_TRACEPOINT_RESUME, 0, 0, 0, 0)

#define SCSC_TXBP_TRACEPOINT_SHOW_COD(g_cod, netdev_cod, cod_be, cod_bk, cod_vi, cod_vo) \
	txbp_tracepoint_update_record(TXBP_TRACEPOINT_SHOWCOD, g_cod, netdev_cod, cod_be, cod_bk, cod_vi, cod_vo)

#define SCSC_TXBP_TRACEPOINT_FW_RETURN(fw_return) \
	txbp_tracepoint_update_record(TXBP_TRACEPOINT_FWRETURN, fw_return, 0, 0, 0, 0, 0)

#endif /* __HIP_TRACEPOINT_H__ */

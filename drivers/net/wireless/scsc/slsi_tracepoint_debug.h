/*****************************************************************************
 *
 * Copyright (c) 2021 - 2021 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/
#undef TRACE_SYSTEM
#define TRACE_SYSTEM slsi
#if !defined(__SLSI_TRACEPOINT_DEBUG_H__) || defined(TRACE_HEADER_MULTI_READ)
#define __SLSI_TRACEPOINT_DEBUG_H__


#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/slab.h>
#include <linux/tracepoint.h>
#include <linux/kprobes.h>
#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/jhash.h>
#include <linux/tcp.h>
#include <net/tcp.h>
#include <net/sock.h>

TRACE_EVENT(slsi_hip_tracepoint_mbulk,
    TP_PROTO(u32 num, u32 cpu, u32 freq, char *pool_id, u32 free_cnt, u32 tot_segnum),
    TP_ARGS(num, cpu, freq, pool_id, free_cnt, tot_segnum),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __string(pool_id, pool_id)
        __field(u32, free_cnt)
        __field(u32, tot_segnum)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 10, 0))
	__assign_str(pool_id);
#else
        __assign_str(pool_id, pool_id);
#endif
        __entry->free_cnt = free_cnt;
        __entry->tot_segnum = tot_segnum;
    ),
    TP_printk("num=%u cpu_freq=%u type=%s free_count=%u max_count=%u",
        __entry->num, __entry->freq, __get_str(pool_id), __entry->free_cnt ,__entry->tot_segnum)
);

TRACE_EVENT(slsi_hip_tracepoint_signal_ctrltx,
    TP_PROTO(u32 num, u32 cpu, u32 freq, int signal_id),
    TP_ARGS(num, cpu, freq, signal_id),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __field(int, signal_id)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
        __entry->signal_id = signal_id;
    ),
    TP_printk("num=%u cpu_freq=%u signal_id=0x%x",
        __entry->num, __entry->freq, __entry->signal_id)
);

TRACE_EVENT(slsi_hip_tracepoint_signal_ctrlrx,
    TP_PROTO(u32 num, u32 cpu, u32 freq, int signal_id),
    TP_ARGS(num, cpu, freq, signal_id),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __field(int, signal_id)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
        __entry->signal_id = signal_id;
    ),
    TP_printk("num=%u cpu_freq=%u signal_id=0x%x",
        __entry->num, __entry->freq, __entry->signal_id)
);

TRACE_EVENT(slsi_hip_tracepoint_throug,
    TP_PROTO(u32 num, u32 cpu, u32 freq, char *tx_rx, int tput_speed),
    TP_ARGS(num, cpu, freq, tx_rx, tput_speed),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __string(tx_rx, tx_rx)
        __field(int, tput_speed)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 10, 0))
	__assign_str(tx_rx);
#else
        __assign_str(tx_rx, tx_rx);
#endif
        __entry->tput_speed = tput_speed;
    ),
    TP_printk("num=%u cpu_freq=%u type=%s tput_speed=%d",
        __entry->num, __entry->freq, __get_str(tx_rx), __entry->tput_speed)
);

TRACE_EVENT(slsi_hip_tracepoint_throug_k,
    TP_PROTO(u32 num, u32 cpu, u32 freq, char *tx_rx, int tput_speed),
    TP_ARGS(num, cpu, freq, tx_rx, tput_speed),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __string(tx_rx, tx_rx)
        __field(int, tput_speed)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 10, 0))
	__assign_str(tx_rx);
#else
        __assign_str(tx_rx, tx_rx);
#endif
        __entry->tput_speed = tput_speed;
    ),
    TP_printk("num=%u cpu_freq=%u type=%s tput_speed=%d",
        __entry->num, __entry->freq, __get_str(tx_rx), __entry->tput_speed)
);

TRACE_EVENT(slsi_hip_tracepoint_throug_m,
    TP_PROTO(u32 num, u32 cpu, u32 freq, char *tx_rx, int tput_speed),
    TP_ARGS(num, cpu, freq, tx_rx, tput_speed),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __string(tx_rx, tx_rx)
        __field(int, tput_speed)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 10, 0))
	__assign_str(tx_rx);
#else
        __assign_str(tx_rx, tx_rx);
#endif
        __entry->tput_speed = tput_speed;
    ),
    TP_printk("num=%u cpu_freq=%u type=%s tput_speed=%d",
        __entry->num, __entry->freq, __get_str(tx_rx), __entry->tput_speed)
);

TRACE_EVENT(slsi_hip_tracepoint_peer,
    TP_PROTO(u32 num, u32 cpu, u32 freq, char *tx_rx, int vif, int peer_vif),
    TP_ARGS(num, cpu, freq, tx_rx, vif, peer_vif),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __string(tx_rx, tx_rx)
        __field(int, vif)
        __field(int, peer_vif)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 10, 0))
	__assign_str(tx_rx);
#else
        __assign_str(tx_rx, tx_rx);
#endif
        __entry->vif = vif;
        __entry->peer_vif = peer_vif;
    ),
    TP_printk("num=%u cpu_freq=%u type=%s vif=%d peer_vif=%d",
        __entry->num, __entry->freq, __get_str(tx_rx), __entry->vif, __entry->peer_vif)
);

TRACE_EVENT(slsi_hip4_tracepoint_q,
    TP_PROTO(u32 num, u32 cpu, u32 freq, u32 queue, char *direction, char *action, u32 idx_w_value, u32 idx_r_value),
    TP_ARGS(num, cpu, freq, queue, direction, action, idx_w_value, idx_r_value),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __field(u32, queue)
        __string(direction, direction)
        __string(action, action)
        __field(u32, idx_w_value)
        __field(u32, idx_r_value)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
        __entry->queue = queue;
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 10, 0))
	__assign_str(direction);
	__assign_str(action);
#else
        __assign_str(direction, direction);
        __assign_str(action, action);
#endif
        __entry->idx_w_value = idx_w_value;
        __entry->idx_r_value = idx_r_value;
    ),
    TP_printk("num=%u cpu_freq=%u queue=%u direction=%s action=%s w_index=%u r_index=%u",
        __entry->num, __entry->freq, __entry->queue, __get_str(direction), __get_str(action), __entry->idx_w_value, __entry->idx_r_value)
);

TRACE_EVENT(slsi_hip5_tracepoint_q,
    TP_PROTO(u32 num, u32 cpu, u32 freq, u32 queue, char *direction, char *action, u32 idx_w_value, u32 idx_r_value),
    TP_ARGS(num, cpu, freq, queue, direction, action, idx_w_value, idx_r_value),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __field(u32, queue)
        __string(direction, direction)
        __string(action, action)
        __field(u32, idx_w_value)
        __field(u32, idx_r_value)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
        __entry->queue = queue;
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 10, 0))
	__assign_str(direction);
	__assign_str(action);
#else
        __assign_str(direction, direction);
        __assign_str(action, action);
#endif
        __entry->idx_w_value = idx_w_value;
        __entry->idx_r_value = idx_r_value;
    ),
    TP_printk("num=%u cpu_freq=%u queue=%u direction=%s action=%s w_index=%u r_index=%u",
        __entry->num, __entry->freq, __entry->queue, __get_str(direction), __get_str(action), __entry->idx_w_value, __entry->idx_r_value)
);

TRACE_EVENT(slsi_hip_tracepoint_pkt_tx_hip4,
    TP_PROTO(u32 num, u32 cpu, u32 freq, u32 host_tag),
    TP_ARGS(num, cpu, freq, host_tag),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __field(u32, host_tag)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
        __entry->host_tag = host_tag;
    ),
    TP_printk("num=%u cpu_freq=%u host_tag=%u",
        __entry->num, __entry->freq, __entry->host_tag)
);

TRACE_EVENT(slsi_hip_tracepoint_pkt_tx_fb,
    TP_PROTO(u32 num, u32 cpu, u32 freq, u32 host_tag),
    TP_ARGS(num, cpu, freq, host_tag),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __field(u32, host_tag)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
        __entry->host_tag = host_tag;
    ),
    TP_printk("num=%u cpu_freq=%u host_tag=%u",
        __entry->num, __entry->freq, __entry->host_tag)
);

TRACE_EVENT(slsi_hip_tracepoint_suspend,
    TP_PROTO(u32 num, u32 cpu, u32 freq),
    TP_ARGS(num, cpu, freq),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
    ),
    TP_printk("num=%u cpu_freq=%u",
        __entry->num, __entry->freq)
);

TRACE_EVENT(slsi_hip_tracepoint_resume,
    TP_PROTO(u32 num, u32 cpu, u32 freq),
    TP_ARGS(num, cpu, freq),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
    ),
    TP_printk("num=%u cpu_freq=%u",
        __entry->num, __entry->freq)
);

TRACE_EVENT(slsi_hip_tracepoint_qfull,
    TP_PROTO(u32 num, u32 cpu, u32 freq, u32 queue),
    TP_ARGS(num, cpu, freq, queue),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __field(u32, queue)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
        __entry->queue = queue;
    ),
    TP_printk("num=%u cpu_freq=%u queue=%u",
        __entry->num, __entry->freq, __entry->queue)
);

TRACE_EVENT(slsi_hip_tracepoint_mfull,
    TP_PROTO(u32 num, u32 cpu, u32 freq),
    TP_ARGS(num, cpu, freq),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
    ),
    TP_printk("num=%u cpu_freq=%u",
        __entry->num, __entry->freq)
);

TRACE_EVENT(slsi_hip_tracepoint_int,
    TP_PROTO(u32 num, u32 cpu, u32 freq, char *irq_type),
    TP_ARGS(num, cpu, freq, irq_type),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __string(irq_type, irq_type)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 10, 0))
	__assign_str(irq_type);
#else
        __assign_str(irq_type, irq_type);
#endif
    ),
    TP_printk("num=%u cpu_freq=%u irq_type=%s",
        __entry->num, __entry->freq, __get_str(irq_type))
);

TRACE_EVENT(slsi_hip_tracepoint_int_out,
    TP_PROTO(u32 num, u32 cpu, u32 freq, char *irq_type),
    TP_ARGS(num, cpu, freq, irq_type),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __string(irq_type, irq_type)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 10, 0))
	__assign_str(irq_type);
#else
        __assign_str(irq_type, irq_type);
#endif
    ),
    TP_printk("num=%u cpu_freq=%u irq_type=%s",
        __entry->num, __entry->freq, __get_str(irq_type))
);

TRACE_EVENT(slsi_hip_tracepoint_int_bh,
    TP_PROTO(u32 num, u32 cpu, u32 freq, char *irq_type),
    TP_ARGS(num, cpu, freq, irq_type),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __string(irq_type, irq_type)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 10, 0))
	__assign_str(irq_type);
#else
        __assign_str(irq_type, irq_type);
#endif
    ),
    TP_printk("num=%u cpu_freq=%u irq_type=%s",
        __entry->num, __entry->freq, __get_str(irq_type))
);

TRACE_EVENT(slsi_hip_tracepoint_int_bh_out,
    TP_PROTO(u32 num, u32 cpu, u32 freq, char *irq_type),
    TP_ARGS(num, cpu, freq, irq_type),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __string(irq_type, irq_type)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 10, 0))
	__assign_str(irq_type);
#else
        __assign_str(irq_type, irq_type);
#endif
    ),
    TP_printk("num=%u cpu_freq=%u irq_type=%s",
        __entry->num, __entry->freq, __get_str(irq_type))
);

TRACE_EVENT(slsi_hip_tracepoint_reset,
    TP_PROTO(u32 num, u32 cpu, u32 freq),
    TP_ARGS(num, cpu, freq),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
    ),
    TP_printk("num=%u cpu_freq=%u",
        __entry->num, __entry->freq)
);

TRACE_EVENT(slsi_txbp_tracepoint_show_cod,
    TP_PROTO(u32 num, u32 cpu, u32 freq, u32 g_cod, u32 netdev_cod, u32 cod_be, u32 cod_bk, u32 cod_vi, u32 cod_vo),
    TP_ARGS(num, cpu, freq, g_cod, netdev_cod, cod_be, cod_bk, cod_vi, cod_vo),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __field(u32, g_cod)
        __field(u32, netdev_cod)
        __field(u32, cod_be)
        __field(u32, cod_bk)
        __field(u32, cod_vi)
        __field(u32, cod_vo)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
        __entry->g_cod = g_cod;
        __entry->netdev_cod = netdev_cod;
        __entry->cod_be = cod_be;
        __entry->cod_bk = cod_bk;
        __entry->cod_vi = cod_vi;
        __entry->cod_vo = cod_vo;
    ),
    TP_printk("num=%u cpu_freq=%u g_cod=%u netdev_cod=%u cod_be=%u cod_bk=%u cod_vi=%u cod_vo=%u",
        __entry->num, __entry->freq, __entry->g_cod, __entry->netdev_cod, __entry->cod_be, __entry->cod_bk, __entry->cod_vi, __entry->cod_vo)
);

TRACE_EVENT(slsi_txbp_tracepoint_fw_return,
    TP_PROTO(u32 num, u32 cpu, u32 freq, u32 fw_return),
    TP_ARGS(num, cpu, freq, fw_return),
    TP_STRUCT__entry(
        __field(u32, num)
        __field(u32, cpu)
        __field(u32, freq)
        __field(u32, fw_return)
    ),
    TP_fast_assign(
        __entry->num = num;
        __entry->cpu = cpu;
        __entry->freq = freq;
        __entry->fw_return = fw_return;
    ),
    TP_printk("num=%u cpu_freq=%u fw_return=%u",
        __entry->num, __entry->freq, __entry->fw_return)
);

#define HIP4_TRACEPOINT_MBULK_PRINTF(num, cpu, freq, pool_id, free_cnt, tot_segnum) trace_slsi_hip_tracepoint_mbulk(num, cpu, freq, pool_id, free_cnt, tot_segnum)
#define HIP4_TRACEPOINT_SIGNAL_CTRLTX_PRINTF(num, cpu, freq, signal_id) trace_slsi_hip_tracepoint_signal_ctrltx(num, cpu, freq, signal_id)
#define HIP4_TRACEPOINT_SIGNAL_CTRLRX_PRINTF(num, cpu, freq, signal_id) trace_slsi_hip_tracepoint_signal_ctrlrx(num, cpu, freq, signal_id)
#define HIP4_TRACEPOINT_THROUG_PRINTF(num, cpu, freq, tx_rx, tput_speed) trace_slsi_hip_tracepoint_throug(num, cpu, freq, tx_rx, tput_speed)
#define HIP4_TRACEPOINT_THROUG_K_PRINTF(num, cpu, freq, tx_rx, tput_speed) trace_slsi_hip_tracepoint_throug_k(num, cpu, freq, tx_rx, tput_speed)
#define HIP4_TRACEPOINT_THROUG_M_PRINTF(num, cpu, freq, tx_rx, tput_speed) trace_slsi_hip_tracepoint_throug_m(num, cpu, freq, tx_rx, tput_speed)
#define HIP4_TRACEPOINT_PEER_PRINTF(num, cpu, freq, tx_rx, vif, peer_vif) trace_slsi_hip_tracepoint_peer(num, cpu, freq, tx_rx, vif, peer_vif)
#define HIP4_TRACEPOINT_PKT_TX_HIP4_PRINTF(num, cpu, freq, host_tag) trace_slsi_hip_tracepoint_pkt_tx_hip4(num, cpu, freq, host_tag)
#define HIP4_TRACEPOINT_PKT_TX_FB_PRINTF(num, cpu, freq, host_tag) trace_slsi_hip_tracepoint_pkt_tx_fb(num, cpu, freq, host_tag)
#define HIP4_TRACEPOINT_SUSPEND_PRINTF(num, cpu, freq) trace_slsi_hip_tracepoint_suspend(num, cpu, freq)
#define HIP4_TRACEPOINT_RESUME_PRINTF(num, cpu, freq) trace_slsi_hip_tracepoint_resume(num, cpu, freq)
#define HIP4_TRACEPOINT_QFULL_PRINTF(num, cpu, freq, queue) trace_slsi_hip_tracepoint_qfull(num, cpu, freq, queue)
#define HIP4_TRACEPOINT_MFULL_PRINTF(num, cpu, freq) trace_slsi_hip_tracepoint_mfull(num, cpu, freq)
#define HIP4_TRACEPOINT_INT_PRINTF(num, cpu, freq, irq_type) trace_slsi_hip_tracepoint_int(num, cpu, freq, irq_type)
#define HIP4_TRACEPOINT_INT_OUT_PRINTF(num, cpu, freq, irq_type) trace_slsi_hip_tracepoint_int_out(num, cpu, freq, irq_type)
#define HIP4_TRACEPOINT_INT_BH_PRINTF(num, cpu, freq, irq_type) trace_slsi_hip_tracepoint_int_bh(num, cpu, freq, irq_type)
#define HIP4_TRACEPOINT_INT_OUT_BH_PRINTF(num, cpu, freq, irq_type) trace_slsi_hip_tracepoint_int_bh_out(num, cpu, freq, irq_type)
#define HIP4_TRACEPOINT_RESET_PRINTF(num, cpu, freq) trace_slsi_hip_tracepoint_reset(num, cpu, freq)

#ifdef CONFIG_SCSC_WLAN_HIP5
#define HIP5_TRACEPOINT_Q_PRINTF(num, cpu, freq, queue, direction, action, idx_w_value, idx_r_value) trace_slsi_hip5_tracepoint_q(num, cpu, freq, queue, direction, action, idx_w_value, idx_r_value)
#else
#define HIP4_TRACEPOINT_Q_PRINTF(num, cpu, freq, queue, direction, action, idx_w_value, idx_r_value) trace_slsi_hip4_tracepoint_q(num, cpu, freq, queue, direction, action, idx_w_value, idx_r_value)
#endif

#define TXBP_TRACEPOINT_SHOWCOD_PRINTF(num, cpu, freq, g_cod, netdev_cod, cod_be, cod_bk, cod_vi, cod_vo) trace_slsi_txbp_tracepoint_show_cod(num, cpu, freq, g_cod, netdev_cod, cod_be, cod_bk, cod_vi, cod_vo)
#define TXBP_TRACEPOINT_FWRETURN_PRINTF(num, cpu, freq, fw_return) trace_slsi_txbp_tracepoint_fw_return(num, cpu, freq, fw_return)

/* This function connect a callback to a tracepoint
 * @tracepoint_name : Name of the tracepoint defined in the kernel
 * @func : Callback function.
 * @data : Address of the data to be used in the callback function
 *
 * Returns 0 if ok, error value on error.
 * Note : @func's first parameter is @data and next parameters must be the same as tp's prototype.
 */
int slsi_register_tracepoint_callback(const char *tracepoint_name, void *func, void *data);

/* This function disconnect a registered callback to a tracepoint
 * @tracepoint_name : Name of the tracepoint defined in the kernel
 * @func : Callback function.
 *
 * Returns 0 if ok, error value on error.
 */
int slsi_unregister_tracepoint_callback(const char *tracepoint_name, void *func);

/* This function disconnects all callbacks registered in a tracepoint.
 * @tracepoint_name : Name of the tracepoint defined in the kernel
 *
 * Returns 0 if ok, error value on error.
 */
int slsi_unregister_tracepoint_callback_all(const char *tracepoint_name);

/* This function disconnects all callbacks registered in each tracepoint and removes tracepoints in tracepoint_table.
 */
void slsi_unregister_all_tracepoints(void);

int register_tcp_debugpoints(void);
void unregister_tcp_debugpoints(void);
int register_tc_debugpoints(void);
void unregister_tc_debugpoints(void);
void slsi_tracepoint_log_enable(bool enable);

#endif
#undef TRACE_INCLUDE_PATH

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 12, 0))
#if defined(CONFIG_SCSC_PCIE_CHIP)
#define TRACE_INCLUDE_PATH ../../../exynos/soc-series/common/drivers/net/wireless/pcie_scsc/
#else
#define TRACE_INCLUDE_PATH ../../../exynos/soc-series/common/drivers/net/wireless/scsc/
#endif
#elif (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 6, 0))
#if defined(CONFIG_SCSC_PCIE_CHIP)
#define TRACE_INCLUDE_PATH ../../../exynos/soc-series/s-android15/drivers/net/wireless/pcie_scsc/
#else
#define TRACE_INCLUDE_PATH ../../../exynos/soc-series/s-android15/drivers/net/wireless/scsc/
#endif
#endif
#ifndef TRACE_INCLUDE_PATH
#define TRACE_INCLUDE_PATH .
#endif

#undef TRACE_INCLUDE_FILE
#define TRACE_INCLUDE_FILE slsi_tracepoint_debug

#include <trace/define_trace.h>

// SPDX-License-Identifier: <SPDX License Expression>
/*****************************************************************************
 *
 * Copyright (c) 2021 - 2021 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/
#include <linux/ratelimit.h>
#include <linux/netdevice.h>
#include <linux/skbuff.h>
#include <linux/smp.h>
#include <linux/list_sort.h>
#include <net/sch_generic.h>
#include <net/ndisc.h>
#include "scsc_mx_module.h"
#include IN_SCSC_INC(scsc_warn.h)

#include "tx_api.h"
#include "netif.h"
#include "hip.h"
#include "mgt.h"
#include "mlme.h"
#include "tx.h"
#include "mbulk.h"
#include "tdls_manager.h"
#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
#include "load_manager.h"
#endif
#if (KERNEL_VERSION(5, 12, 0) <= LINUX_VERSION_CODE)
#include <net/gro.h>
#endif

#ifdef CONFIG_SLSI_WLAN_LPC
#include "local_packet_capture.h"
#endif

#ifdef CONFIG_SCSC_WLAN_TRACEPOINT_DEBUG
#include "slsi_tracepoint_debug.h"
#include "hip_tracepoint.h"
#endif

#define SLSI_HOST_TAG_ARP_MASK         BIT(15)

#define LOG_FILTER_Q_STATUS            (0x1)
#define LOG_FILTER_RESOURCE            (0x2)
#define LOG_FILTER_AC_PRESENCE         (0x4)
#define LOG_FILTER_TX_FAILURE          (0x8)
#define LOG_FILTER_TX_NAPI             (0x10)
#define LOG_FILTER_SHOW_COD            (0x20)

#define TXBP_NAPI_CPU_NORM 0
#define TXBP_NAPI_CPU_PERF 7

#ifdef CONFIG_SLSI_WLAN_LPC
unsigned int lpc_tx_tag_index;
#endif

#define TCP_ACK_SUPPRESSION_TO_FAPI	(0x1)

#if defined(CONFIG_SCSC_BB_REDWOOD)
static bool tx_bot_mvif_rules_enable = true;
#else
static bool tx_bot_mvif_rules_enable = false;
#endif
module_param(tx_bot_mvif_rules_enable, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_mvif_rules_enable, "enable new BoT rules for Multi VIF modes");

static bool tx_bot_ac_cod_manual = false;
module_param(tx_bot_ac_cod_manual, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_ac_cod_manual, "set AC COD values to magic values");

static int tx_bot_rule1_num_vifs = 2;
module_param(tx_bot_rule1_num_vifs, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_rule1_num_vifs, "set number of VIFs for BoT Rule 1");

static int tx_bot_rule1_gmod = 3200;
module_param(tx_bot_rule1_gmod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_rule1_gmod, "set global MOD for BoT Rule 1");

static int tx_bot_rule2_gmod = 2816;
module_param(tx_bot_rule2_gmod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_rule2_gmod, "set global MOD for BoT Rule 2");

static int tx_bot_rule2_mhs_mod = (128 * 2);
module_param(tx_bot_rule2_mhs_mod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_rule2_mhs_mod, "set MHS MOD for BoT Rule 2");

static int tx_bot_rule3_gmod = 2816;
module_param(tx_bot_rule3_gmod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_rule3_gmod, "set global MOD for BoT Rule 3");

static int tx_bot_rule3_sta_mod = 128;
module_param(tx_bot_rule3_sta_mod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_rule3_sta_mod, "set STA MOD for BoT Rule 3");

static int tx_bot_rule3_mhs_mod = 128;
module_param(tx_bot_rule3_mhs_mod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_rule3_mhs_mod, "set MHS MOD for BoT Rule 3");

static int tx_bot_rule5_gmod = 2816;
module_param(tx_bot_rule5_gmod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_rule5_gmod, "set global MOD for BoT Rule 5");

static int tx_bot_rule5_sta_mod = 256;
module_param(tx_bot_rule5_sta_mod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_rule5_sta_mod, "set STA MOD for BoT Rule 5");

static int tx_bot_rule5_p2p_mod = 1024;
module_param(tx_bot_rule5_p2p_mod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_rule5_p2p_mod, "set P2P MOD for BoT Rule 5");

static int tx_bot_rule6_gmod = 3200;
module_param(tx_bot_rule6_gmod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_rule6_gmod, "set global MOD for BoT Rule 6");

static int tx_bot_rule6_sta_mod = 1280;
module_param(tx_bot_rule6_sta_mod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_rule6_sta_mod, "set STA MOD for BoT Rule 6");

static int tx_bot_rule6_p2p_mod = 1024;
module_param(tx_bot_rule6_p2p_mod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_rule6_p2p_mod, "set P2P MOD for BoT Rule 6");

static int tx_bot_rule7_gmod = 3200;
module_param(tx_bot_rule7_gmod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_rule7_gmod, "set global MOD for BoT Rule 7");

static uint tx_bot_vif_idle_timeout_in_ms = 1000; /* 1 sec */
module_param(tx_bot_vif_idle_timeout_in_ms, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(tx_bot_vif_idle_timeout_in_ms, "Idle Timeout (in ms) for redistributions of MOD");

static uint net_device_custom_tx_queue_length = 0;
module_param(net_device_custom_tx_queue_length, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(net_device_custom_tx_queue_length, "net_device custom queue length");

static int bp_queue_length = NAPI_POLL_WEIGHT;
module_param(bp_queue_length, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_queue_length, "BP queue length");

static int bp_queue_scaling_factor = SLSI_HIP_TX_DATA_SLOTS_NUM / NAPI_POLL_WEIGHT;
module_param(bp_queue_scaling_factor, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_queue_scaling_factor,
		 "BP queue Scaling factor. Actual queue length is (bp_queue_length * bp_queue_scaling_factor).");

static int bp_mod = SLSI_HIP_TX_DATA_SLOTS_NUM;
module_param(bp_mod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_mod, "Maximum number of outstanding packet");

static int bp_ac_presence_check_interval = 100;
module_param(bp_ac_presence_check_interval, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_ac_presence_check_interval, "AC presence check interval");

static int bp_trigger_min = NAPI_POLL_WEIGHT;
module_param(bp_trigger_min, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_trigger_min, "Minimum number of free-mbulk to schedule transmission poll");

static int bp_napi_budget = NAPI_POLL_WEIGHT;
module_param(bp_napi_budget, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_napi_budget, "Maximum number of packet transmission in a single transmission poll");

#define BP_POLICY_MAX_WEIGHT           (0)
#define BP_POLICY_PLAIN_FLOW_CONTROL_1 (1)
#define BP_POLICY_PLAIN_FLOW_CONTROL_2 (2)
static int bp_control_policy = BP_POLICY_MAX_WEIGHT;
module_param(bp_control_policy, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_control_policy, "BP control policy");

static int bp_virtual_pressure[4] = {0};
static int bp_virtual_pressure_count = 4;
module_param_array(bp_virtual_pressure, int, &bp_virtual_pressure_count, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_virtual_pressure, "bp virtual pressure");

static int bp_table_select = 1;
module_param(bp_table_select, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_table_select, "bp resource table select. Without VO_BA:1, With VO_BA:2, manual:0");

static int bp_table[5] = {0};
static int bp_table_cnt = 5;
module_param_array(bp_table, int, &bp_table_cnt, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_table, "bp resource table configuration");

#ifdef CONFIG_SCSC_USER_IMAGE
static int bp_log = LOG_FILTER_TX_FAILURE | LOG_FILTER_SHOW_COD | LOG_FILTER_TX_NAPI;
#else
static int bp_log = LOG_FILTER_TX_FAILURE | LOG_FILTER_SHOW_COD | LOG_FILTER_TX_NAPI | LOG_FILTER_Q_STATUS |\
		    LOG_FILTER_RESOURCE;
#endif
module_param(bp_log, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_log, "bp log");

static int bp_fixed_cpu;
module_param(bp_fixed_cpu, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_fixed_cpu, "bp use dedicated cpu for napi");

static int bp_q_wake = 2;
module_param(bp_q_wake, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_q_wake, "bp queue wake denominator");

#ifdef CONFIG_SCSC_WLAN_ADAPTIVE_TX_MOD
static int bp_min_garunteed_mod = 5;
module_param(bp_min_garunteed_mod, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_min_garunteed_mod, "Make sure adaptive MOD does fall below this value");

static bool disable_adaptive_mod = false;
module_param(disable_adaptive_mod, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(disable_adaptive_mod, "Disable adaptive MOD");
#endif

#ifdef SCSC_WLAN_PRE_AGGREGATE_AMSDU
static bool pre_amsdu_enabled = true;
module_param(pre_amsdu_enabled, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(pre_amsdu_enabled, "make amsdu samll packet");

static int aggregation_timeout = 2;
module_param(aggregation_timeout, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(aggregation_timeout, "pre-aggregation timeout (ms)");

struct subframe_list subframelist;
static void init_subframe_list(void);
static void deinit_subframe_list(void);
#endif

#if defined(CONFIG_SLSI_TRAFFIC_MON_FOR_NAN)
static bool set_lower_qos_threshold_for_nan = true;
module_param(set_lower_qos_threshold_for_nan, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(set_lower_qos_threshold_for_nan, "set lower qos threshold for nan");
#endif

static int bp_tx_wakelock_tm_ms = 300;
module_param(bp_tx_wakelock_tm_ms, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(bp_tx_wakelock_tm_ms, "wakelock timeout if tx napi is scheduled in txbp resume");

/**
 * Resource allocation strategy.
 * Indexd by ac_presence.
 * This table could be tunned proportional values with repect to each AC
 */
static u8 maxweight_resource_table[16][5] = {
     /* BE   BK  VI  VO  SUM */
	{0,  0,  0,  0,  64},
	{64, 0,  0,  0,  64},
	{0,  64, 0,  0,  64},
	{39, 25, 0,  0,  64},
	{0,  0,  64, 0,  64},
	{16, 0,  48, 0,  64},
	{0,  25, 39, 0,  64},
	{24, 16, 24, 0,  64},
	{0,  0,  0,  64, 64},
	{48, 0,  0,  16, 64},
	{0,  57, 0,  7,  64},
	{37, 24, 0,  3,  64},
	{0,  0,  48, 16, 64},
	{31, 0,  30, 3,  64},
	{0,  24, 37, 3,  64},
	{24, 15, 23, 2,  64}
};

static u8 maxweight_resource_table_vo_ba[16][5] = {
     /* BE   BK  VI  VO  SUM */
	{0,  0,  0,  0,  64},
	{64, 0,  0,  0,  64},
	{0,  64, 0,  0,  64},
	{39, 25, 0,  0,  64},
	{0,  0,  64, 0,  64},
	{32, 0,  32, 0,  64},
	{0,  25, 39, 0,  64},
	{24, 16, 24, 0,  64},
	{0,  0,  0,  64, 64},
	{48, 0,  0,  16, 64},
	{0,  4,  0,  60, 64},
	{20, 20, 0,  24, 64},
	{0,  0,  12, 52, 64},
	{28, 0,  26, 10, 64},
	{0,  20, 20, 24, 64},
	{22, 16, 22, 4,  64}
};

static u8 plain_flowcontrol_resource_table[16][5] = {
     /* BE   BK  VI  VO  SUM */
	{0,  0,  0,  0,  64},
	{64, 0,  0,  0,  64},
	{0,  64, 0,  0,  64},
	{32, 32, 0,  0,  64},
	{0,  0,  64, 0,  64},
	{32, 0,  32, 0,  64},
	{0,  32, 32, 0,  64},
	{21, 22, 21, 0,  64},
	{0,  0,  0,  64, 64},
	{32, 0,  0,  32, 64},
	{0,  32, 0,  32, 64},
	{21, 21, 0,  22, 64},
	{0,  0,  32, 32, 64},
	{21, 0,  21, 22, 64},
	{0,  21, 21, 22, 64},
	{16, 16, 16, 16, 64}
};

static struct txbp_data txbp_priv;

/* Host tag - Wrap around counter
 * to be incremented for every ma_unitdata_req.
 */
u16 host_tag_ma_unitdata_req = 0;

struct max_weight_element {
	struct list_head list;
	u8 ac;
	int service;
	int weight;
};

static __always_inline void slsi_txbp_schedule_napi(struct net_device *dev, struct tx_netdev_data *tx_priv);

static int slsi_qdisc_change_tx_queue_len(struct net_device *dev,
				     struct netdev_queue *dev_queue)
{
	struct Qdisc *qdisc = rtnl_dereference(dev_queue->qdisc_sleeping);
	const struct Qdisc_ops *ops = qdisc->ops;

	if (ops->change_tx_queue_len)
		return ops->change_tx_queue_len(qdisc, dev->tx_queue_len);
	return 0;
}

static int slsi_dev_qdisc_change_tx_queue_len(struct net_device *dev)
{
	bool up = dev->flags & IFF_UP;
	unsigned int i;
	int ret = 0;

	if (up)
		dev_deactivate(dev);

	for (i = 0; i < dev->num_tx_queues; i++) {
		ret = slsi_qdisc_change_tx_queue_len(dev, &dev->_tx[i]);

		/* TODO: revert changes on a partial failure */
		if (ret)
			break;
	}

	if (up)
		dev_activate(dev);
	return ret;
}

static int slsi_dev_change_tx_queue_len(struct net_device *dev, unsigned int new_len)
{
	unsigned int orig_len = dev->tx_queue_len;
	int res;

	if (new_len != orig_len) {
		dev->tx_queue_len = new_len;

		res = slsi_dev_qdisc_change_tx_queue_len(dev);
		if (res)
			goto err_rollback;
	}
	return 0;
err_rollback:
	dev->tx_queue_len = orig_len;
	return res;
}


#if defined(CONFIG_SCSC_PCIE_CHIP)
static void __maybe_unused slsi_tx_stop_all_queues(struct net_device *dev)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct tx_netdev_data *tx_priv = NULL;
	u8 q_num = 0;


	tx_priv = (struct tx_netdev_data *)ndev_vif->tx_netdev_data;
	if (!tx_priv) {
		SLSI_WARN_NODEV("invalid Tx priv\n");
		return;
	}

	SLSI_NET_INFO(dev, "\n");
	for (q_num = 0; q_num < SLSI_TX_TOTAL_QUEUES; q_num++) {
		netif_stop_subqueue(dev, q_num);
	}
}

static void __maybe_unused slsi_tx_wake_all_queues(struct net_device *dev)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct tx_netdev_data *tx_priv = NULL;
	u8 q_num = 0;

	tx_priv = (struct tx_netdev_data *)ndev_vif->tx_netdev_data;
	if (!tx_priv) {
		SLSI_WARN_NODEV("invalid Tx priv\n");
		return;
	}

	SLSI_NET_INFO(dev, "\n");
	for (q_num = 0; q_num < SLSI_TX_TOTAL_QUEUES; q_num++) {
		netif_wake_subqueue(dev, q_num);
	}
}
#endif

void slsi_txbp_suspend(struct slsi_dev *sdev)
{
#ifndef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
	struct tx_netdev_data *tx_priv;
	struct tx_struct *tx_info;
	struct netdev_vif *ndev_vif;

	read_lock(&txbp_priv.vif_lock);
	list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
		tx_info = &tx_priv->tx;

		if (test_and_clear_bit(SLSI_TX_NAPI_ENABLED, &tx_info->napi_state))
			napi_disable(&tx_info->napi);
	}
	read_unlock(&txbp_priv.vif_lock);
#else
	slsi_lbm_disable_tx_napi();
#endif
	return;
}

void slsi_txbp_resume(struct slsi_dev *sdev)
{
	struct tx_netdev_data *tx_priv;
	int q_len;
	struct tx_struct *tx;
	u8 qidx;
	bool is_tx_napi_scheduled = false;
#ifndef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
	struct tx_struct *tx_info;
	struct netdev_vif *ndev_vif;

	read_lock(&txbp_priv.vif_lock);
	list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
		tx_info = &tx_priv->tx;

		if (!test_and_set_bit(SLSI_TX_NAPI_ENABLED, &tx_info->napi_state))
			napi_enable(&tx_info->napi);
	}
#else
	slsi_lbm_enable_tx_napi();
	read_lock(&txbp_priv.vif_lock);
#endif
	list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
		q_len = 0;
		tx = &tx_priv->tx;
		for (qidx = 0; qidx < SLSI_TX_DATA_QUEUE_NUM; qidx++)
			q_len += READ_ONCE(tx->assigned_q[qidx]->qlen);
		if (q_len) {
			slsi_txbp_schedule_napi(tx->ndev, tx_priv);
			is_tx_napi_scheduled = true;
		}
	}
	if (is_tx_napi_scheduled) {
		slsi_wake_lock_timeout(&tx->sdev->wlan_wl_tx_sched, msecs_to_jiffies(bp_tx_wakelock_tm_ms));
		SLSI_INFO(tx->sdev, "tx_napi scheduled. wakelock tm:%dms\n", bp_tx_wakelock_tm_ms);
	}
	read_unlock(&txbp_priv.vif_lock);
	return;
}

void slsi_tx_timeout(struct net_device *dev)
{
	struct netdev_queue *txq;
	struct Qdisc *qdisc;
	int qidx;

	read_lock(&txbp_priv.vif_lock);
	if (list_empty(&txbp_priv.vif_list)) {
		read_unlock(&txbp_priv.vif_lock);
		return;
	}
	read_unlock(&txbp_priv.vif_lock);

	SLSI_WARN_NODEV("net_device %s\n", dev->name);
	for (qidx = 0; qidx < SLSI_TX_TOTAL_QUEUES; qidx++) {
		txq = &dev->_tx[qidx];
		qdisc = txq->qdisc;
		SLSI_NET_INFO(dev, "q[%d]: devq state 0x%lx timeo %lu\n", qidx, txq->state, txq->trans_timeout);
		SLSI_NET_INFO(dev, "q[%d]: qdisc name %s state 0x%lx flag 0x%x qlen %u\n",
			      qidx, qdisc->ops->id, qdisc->state, qdisc->flags, qdisc->q.qlen);
	}
}

static void show_cod(struct tx_netdev_data *tx_priv)
{
	static DEFINE_RATELIMIT_STATE(_rs, (1 * HZ), 3);
	if (__ratelimit(&_rs)) {
		SLSI_NET_INFO(tx_priv->tx.ndev, "BP: G-COD: %u NETDEV-COD: %u AC-COD: [BE:%u BK:%u VI:%u VO:%u]\n",
			      txbp_priv.cod, tx_priv->netdev_cod, tx_priv->ac_cod[SLSI_TRAFFIC_Q_BE],
			      tx_priv->ac_cod[SLSI_TRAFFIC_Q_BK], tx_priv->ac_cod[SLSI_TRAFFIC_Q_VI],
			      tx_priv->ac_cod[SLSI_TRAFFIC_Q_VO]);
	} else {
		if (bp_log & LOG_FILTER_SHOW_COD) {
			SLSI_NET_DBG3(tx_priv->tx.ndev, SLSI_TX, "BP: G-COD: %u NETDEV-COD: %u AC-COD: [BE:%u BK:%u VI:%u VO:%u]\n",
				      txbp_priv.cod, tx_priv->netdev_cod, tx_priv->ac_cod[SLSI_TRAFFIC_Q_BE],
				      tx_priv->ac_cod[SLSI_TRAFFIC_Q_BK], tx_priv->ac_cod[SLSI_TRAFFIC_Q_VI],
				      tx_priv->ac_cod[SLSI_TRAFFIC_Q_VO]);
#ifdef CONFIG_SCSC_WLAN_ADAPTIVE_TX_MOD
			SLSI_NET_DBG3(tx_priv->tx.ndev, SLSI_TX, "BP: backlog: %d/%d\n",
				      atomic_read(&tx_priv->backlog), atomic_read(&txbp_priv.backlog));
#endif
		}
	}
#ifdef CONFIG_SCSC_WLAN_TRACEPOINT_DEBUG
	SCSC_TXBP_TRACEPOINT_SHOW_COD(txbp_priv.cod, tx_priv->netdev_cod, tx_priv->ac_cod[SLSI_TRAFFIC_Q_BE],
			      tx_priv->ac_cod[SLSI_TRAFFIC_Q_BK], tx_priv->ac_cod[SLSI_TRAFFIC_Q_VI],
			      tx_priv->ac_cod[SLSI_TRAFFIC_Q_VO]);
#endif
}

int slsi_tx_get_cod(struct slsi_dev *sdev, void *tx_priv, int *gcod, int *netdev_cod, int *ac_cod)
{
	if (WLBT_WARN_ON(!sdev) || WLBT_WARN_ON(!tx_priv) || WLBT_WARN_ON(!gcod) ||
	    WLBT_WARN_ON(!netdev_cod) || WLBT_WARN_ON(!ac_cod))
		return -EINVAL;

	read_lock_bh(&txbp_priv.cod_lock);

	*gcod = txbp_priv.cod;
	*netdev_cod = ((struct tx_netdev_data *)tx_priv)->netdev_cod;
	ac_cod[SLSI_TRAFFIC_Q_BE] = ((struct tx_netdev_data *)tx_priv)->ac_cod[SLSI_TRAFFIC_Q_BE];
	ac_cod[SLSI_TRAFFIC_Q_BK] = ((struct tx_netdev_data *)tx_priv)->ac_cod[SLSI_TRAFFIC_Q_BK];
	ac_cod[SLSI_TRAFFIC_Q_VI] = ((struct tx_netdev_data *)tx_priv)->ac_cod[SLSI_TRAFFIC_Q_VI];
	ac_cod[SLSI_TRAFFIC_Q_VO] = ((struct tx_netdev_data *)tx_priv)->ac_cod[SLSI_TRAFFIC_Q_VO];

	read_unlock_bh(&txbp_priv.cod_lock);

	return 0;
}

int slsi_tx_get_gcod(void)
{
	int gcod;

	read_lock_bh(&txbp_priv.cod_lock);
	gcod = txbp_priv.cod;
	read_unlock_bh(&txbp_priv.cod_lock);

	return gcod;
}

static __always_inline u8 slsi_txbp_check_ac_presence(struct tx_netdev_data *tx_priv)
{
	u8 ac_presence = 0;
	u8 qidx = 0;

	for (qidx = 0; qidx < SLSI_TX_DATA_QUEUE_NUM; qidx++) {
		if (READ_ONCE(tx_priv->q[qidx].qlen) || qdisc_qlen(tx_priv->tx.ndev->_tx[qidx].qdisc) ||
		    tx_priv->ac_cod[qidx])
			ac_presence |= 0x1 << qidx;
	}

	ac_presence |= (tx_priv->ac_presence | tx_priv->ac_presence_update);
	if (bp_log & LOG_FILTER_AC_PRESENCE)
		SLSI_NET_INFO(tx_priv->tx.ndev, "BP: AC Presence [BE:%hhu BK:%hhu VI:%hhu VO:%hhu]\n",
			      (ac_presence & (0x1 << SLSI_TRAFFIC_Q_BE) ? 1 : 0),
			      (ac_presence & (0x1 << SLSI_TRAFFIC_Q_BK) ? 1 : 0),
			      (ac_presence & (0x1 << SLSI_TRAFFIC_Q_VI) ? 1 : 0),
			      (ac_presence & (0x1 << SLSI_TRAFFIC_Q_VO) ? 1 : 0));
	return ac_presence;
}

static __always_inline int slsi_txbp_has_resource(struct tx_netdev_data *tx_priv)
{
	struct tx_struct *tx_info;
	int mod;
	int cod;
	int trigger_min;
	int ret = 0;
	u8 ac_presence;
#ifdef CONFIG_SCSC_WLAN_ADAPTIVE_TX_MOD
	int total_backlog;
	int netdev_mod;
	int bp_max_mod_per_netdev;
#endif

	if (!tx_priv) {
		SLSI_WARN_NODEV("BP: tx_priv is NULL\n");
		return ret;
	}

	tx_info = &tx_priv->tx;
	if (!tx_info) {
		SLSI_WARN_NODEV("BP: tx_info is NULL\n");
		return ret;
	}

	ac_presence = slsi_txbp_check_ac_presence(tx_priv);
	if ((ac_presence == (0x1 << SLSI_TRAFFIC_Q_BE)) || (ac_presence == (0x1 << SLSI_TRAFFIC_Q_BK)) ||
	    (ac_presence == (0x1 << SLSI_TRAFFIC_Q_VI)) || (ac_presence == (0x1 << SLSI_TRAFFIC_Q_VO)))
		trigger_min = 5;
	else
		trigger_min = bp_trigger_min;

	read_lock(&txbp_priv.cod_lock);
	/* Global domain */
	mod = txbp_priv.bp_mod - SLSI_TX_BP_MBULK_GUARD;
	cod = txbp_priv.cod;
	if (mod - cod < trigger_min)
		goto end;

	if (!txbp_priv.vif_cnt)
		goto end;
	/* Netdev domain */
#ifdef CONFIG_SCSC_WLAN_ADAPTIVE_TX_MOD
	if (disable_adaptive_mod || txbp_priv.vif_cnt == 1) {
		mod /= txbp_priv.vif_cnt;
	} else {
		total_backlog = atomic_read(&txbp_priv.backlog);
		if (total_backlog == 0) {
			SLSI_WARN_NODEV("BP: txbp_priv backlog is 0, Nothing to send\n");
			goto end;
		}
		netdev_mod = (mod * (long)atomic_read(&tx_priv->backlog)) / total_backlog;
		if (bp_min_garunteed_mod) {
			bp_max_mod_per_netdev = mod - bp_min_garunteed_mod * (txbp_priv.vif_cnt - 1);
			if (netdev_mod > bp_max_mod_per_netdev)
				netdev_mod = bp_max_mod_per_netdev;
			else if (netdev_mod < bp_min_garunteed_mod)
				netdev_mod = bp_min_garunteed_mod;
		}
		mod = netdev_mod;
	}
#else
	mod /= txbp_priv.vif_cnt;
#endif
	cod = tx_priv->netdev_cod;
	if (mod - cod < trigger_min)
		goto end;

	ret = mod - cod;
	if (ret < 0) {
		ret = 0;
		goto end;
	}

end:
	if (bp_log & LOG_FILTER_RESOURCE)
		SLSI_DBG3(tx_info->sdev, SLSI_TX, "BP: resource available %d bp_mod: %d mod: %d vif_count: %d\n", ret,
			  bp_mod, mod, txbp_priv.vif_cnt);
	read_unlock(&txbp_priv.cod_lock);
	return ret;
}

static __always_inline u32 slsi_txbp_get_dynamic_netdev_mod(struct tx_netdev_data *tx_priv)
{
	struct tx_netdev_data *tx_data = NULL;
	u32 ndev_mod = tx_priv->netdev_mod;
	u32 free_slots = 0;

	/* When an interface1 is active AND another interface2 used 0 BDs (out of its Y budget)
	 * in the last N (default 1) seconds, allow X to grow to (X + Y * 3/4).
	 * When the interface2 becomes non-idle, i.e. starts using its own budget,
	 * (X + Y * 3/4) for interface shrinks (naturally as BDs get returned) back to X.
	 */
	if (tx_bot_mvif_rules_enable && txbp_priv.vif_cnt > tx_bot_rule1_num_vifs) {
		list_for_each_entry(tx_data, &txbp_priv.vif_list, list) {
			/* is this VIF idle */
			if (jiffies_to_msecs(jiffies - tx_data->last_presence_check_time) > (tx_bot_vif_idle_timeout_in_ms)) {
				free_slots += ((tx_data->netdev_mod * 3) / 4);
			}
		}
		ndev_mod += free_slots;
	}
	return ndev_mod;
}

static __always_inline u32 slsi_txbp_get_max_qlen(struct tx_netdev_data *tx_priv, u8 ac)
{
	u8 ac_presence = slsi_txbp_check_ac_presence(tx_priv);
	u32 ndev_mod;
	u32 scaled_q_length = 0;
	u32 max_q_length = 0;

	if (!txbp_priv.vif_cnt) {
		SLSI_WARN_NODEV("BP: vif count 0\n");
		return max_q_length;
	}
	ndev_mod = slsi_txbp_get_dynamic_netdev_mod(tx_priv);

	switch (bp_control_policy) {
	case BP_POLICY_MAX_WEIGHT:
		if (bp_table_select == 1) {
			scaled_q_length = bp_queue_length * maxweight_resource_table[ac_presence][ac] *
				bp_queue_scaling_factor / maxweight_resource_table[ac_presence][4];
			max_q_length = ndev_mod * maxweight_resource_table[ac_presence][ac] /
				maxweight_resource_table[ac_presence][4];
		} else if (bp_table_select == 2) {
			scaled_q_length = bp_queue_length * maxweight_resource_table_vo_ba[ac_presence][ac] *
				bp_queue_scaling_factor / maxweight_resource_table_vo_ba[ac_presence][4];
			max_q_length = ndev_mod * maxweight_resource_table_vo_ba[ac_presence][ac] /
				maxweight_resource_table_vo_ba[ac_presence][4];
		} else {
			scaled_q_length = bp_queue_length * bp_table[ac] * bp_queue_scaling_factor / bp_table[4];
			max_q_length = ndev_mod * bp_table[ac] / bp_table[4];
		}
		break;
	case BP_POLICY_PLAIN_FLOW_CONTROL_1:
	case BP_POLICY_PLAIN_FLOW_CONTROL_2:
		scaled_q_length = bp_queue_length * plain_flowcontrol_resource_table[ac_presence][ac] *
			bp_queue_scaling_factor / plain_flowcontrol_resource_table[ac_presence][4];
		max_q_length = ndev_mod * plain_flowcontrol_resource_table[ac_presence][ac] /
			plain_flowcontrol_resource_table[ac_presence][4];
		break;
	default:
		SLSI_WARN_NODEV("BP: unknown bp control policy %d\n", bp_control_policy);
		break;
	}

	return (scaled_q_length > max_q_length ? max_q_length : scaled_q_length);
}

/**
 * max_weight_sort must return a negative value if @a
 * should sort before @b, and a positive value if @a should sort after
 * @b.
 */
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 13, 0))
static int max_weight_sort(void *priv, const struct list_head *a, const struct list_head *b)
{
#else
static int max_weight_sort(void *priv, struct list_head *a, struct list_head *b)
{
#endif
	struct max_weight_element *a_element = container_of(a, struct max_weight_element, list);
	struct max_weight_element *b_element = container_of(b, struct max_weight_element, list);

	if (a_element->weight > b_element->weight)
		return -1;
	return 1;
}

static __always_inline int slsi_txbp_budget_distribution(struct tx_struct *tx, int available_budget, int *budget)
{
	struct netdev_vif *ndev_vif = netdev_priv(tx->ndev);
	struct tx_netdev_data *tx_priv = (struct tx_netdev_data *)ndev_vif->tx_netdev_data;
	struct slsi_dev *sdev = ndev_vif->sdev;
	u8 qidx = 0;
	u8 ac_cnt = 0;
	u8 ac;
	u32 ac_queue[AC_CATEGORIES] = {0};
	u32 max_ac_queue_len[AC_CATEGORIES];
	u32 ac_qlen;
	int total_allocated = 0;
	int available_mbulk;

	for (qidx = 0; qidx < SLSI_TX_DATA_QUEUE_NUM; qidx++) {
		if (tx->assigned_q[qidx])
			ac_queue[qidx] += READ_ONCE(tx->assigned_q[qidx]->qlen);
	}

	ac_qlen = ac_queue[SLSI_TRAFFIC_Q_BE] + ac_queue[SLSI_TRAFFIC_Q_BK] + ac_queue[SLSI_TRAFFIC_Q_VI] +
		ac_queue[SLSI_TRAFFIC_Q_VO];

	if (!ac_qlen) {
		if (bp_log & LOG_FILTER_RESOURCE) {
			SLSI_DBG3(sdev, SLSI_TX, "BP: All assigned queues are empty\n");
			for (qidx = 0; qidx < SLSI_TX_DATA_QUEUE_NUM; qidx++)
				SLSI_DBG3(sdev, SLSI_TX, "BP: Actual queue length %u = %u\n", qidx,
					  READ_ONCE(tx_priv->q[qidx].qlen));
		}
		return 0;
	}

	for (ac = SLSI_TRAFFIC_Q_BE; ac < AC_CATEGORIES; ac++) {
		if (tx_bot_mvif_rules_enable && tx_bot_ac_cod_manual) {
			switch (ac) {
				case SLSI_TRAFFIC_Q_BE:
					ac_qlen = 256;
					break;
				case SLSI_TRAFFIC_Q_BK:
					ac_qlen = 64;
					break;
				case SLSI_TRAFFIC_Q_VO:
					ac_qlen = 64;
					break;
				case SLSI_TRAFFIC_Q_VI:
					ac_qlen = 64;
					break;
				default:
					SLSI_NET_WARN(tx->ndev, "BP: unknown ac %d\n", ac);
					break;
			}
		} else {
			ac_qlen = slsi_txbp_get_max_qlen(tx_priv, ac);
		}
		max_ac_queue_len[ac] = ac_qlen;

		if (ac_qlen > 0)
			ac_cnt++;

		if (ac_qlen < ac_queue[ac])
			ac_queue[ac] = ac_qlen;
	}

	available_mbulk = slsi_txbp_has_resource(tx_priv);
	available_budget = (available_mbulk > available_budget ? available_budget : available_mbulk);

	switch (bp_control_policy) {
	case BP_POLICY_MAX_WEIGHT:
	{
		/* Max weight calculation. */
		struct list_head sorted_list;
		struct max_weight_element elements[AC_CATEGORIES];
		struct max_weight_element *element;
		bool use_custom_virtual_pressure;

		INIT_LIST_HEAD(&sorted_list);
		use_custom_virtual_pressure = bp_virtual_pressure[0] |  bp_virtual_pressure[1] |
			bp_virtual_pressure[2] | bp_virtual_pressure[3] ? true : false;
		read_lock(&txbp_priv.cod_lock);
		for (ac = SLSI_TRAFFIC_Q_BE; ac < AC_CATEGORIES; ac++) {
			elements[ac].ac = ac;
			elements[ac].service = (ac_queue[ac] > available_budget ? available_budget : ac_queue[ac]);
			if (use_custom_virtual_pressure)
				ac_queue[ac] += bp_virtual_pressure[ac];
			else
				ac_queue[ac] += max_ac_queue_len[ac] / ac_cnt;
			elements[ac].weight = elements[ac].service * (ac_queue[ac] - tx_priv->ac_cod[ac]);

			if (elements[ac].weight > 0)
				list_add(&elements[ac].list, &sorted_list);
		}
		read_unlock(&txbp_priv.cod_lock);
		list_sort(NULL, &sorted_list, max_weight_sort);

		budget[SLSI_TRAFFIC_Q_BE] = 0;
		budget[SLSI_TRAFFIC_Q_BK] = 0;
		budget[SLSI_TRAFFIC_Q_VI] = 0;
		budget[SLSI_TRAFFIC_Q_VO] = 0;

		list_for_each_entry(element, &sorted_list, list) {
			budget[element->ac] = (element->service <= available_budget - total_allocated ?
					element->service : available_budget - total_allocated);
			total_allocated += budget[element->ac];
			if (total_allocated >= available_budget)
				break;
		}
		break;
	}

	case BP_POLICY_PLAIN_FLOW_CONTROL_1:
	{
		struct list_head sorted_list;
		struct max_weight_element elements[AC_CATEGORIES];
		struct max_weight_element *element;

		INIT_LIST_HEAD(&sorted_list);
		read_lock(&txbp_priv.cod_lock);
		for (ac = SLSI_TRAFFIC_Q_BE; ac < AC_CATEGORIES; ac++) {
			elements[ac].ac = ac;
			elements[ac].service = (ac_queue[ac] > available_budget ? available_budget : ac_queue[ac]);
			elements[ac].weight = max_ac_queue_len[ac] - tx_priv->ac_cod[ac];

			if (elements[ac].weight > 0)
				list_add(&elements[ac].list, &sorted_list);
		}
		read_unlock(&txbp_priv.cod_lock);
		list_sort(NULL, &sorted_list, max_weight_sort);

		budget[SLSI_TRAFFIC_Q_BE] = 0;
		budget[SLSI_TRAFFIC_Q_BK] = 0;
		budget[SLSI_TRAFFIC_Q_VI] = 0;
		budget[SLSI_TRAFFIC_Q_VO] = 0;

		list_for_each_entry(element, &sorted_list, list) {
			budget[element->ac] = (element->service <= available_budget - total_allocated ?
					element->service : available_budget - total_allocated);
			total_allocated += budget[element->ac];
			if (total_allocated >= available_budget)
				break;
		}
		break;
	}

	case BP_POLICY_PLAIN_FLOW_CONTROL_2:
	{
		struct max_weight_element elements[AC_CATEGORIES];
		int weight_sum = 0;

		read_lock(&txbp_priv.cod_lock);
		for (ac = SLSI_TRAFFIC_Q_BE; ac < AC_CATEGORIES; ac++) {
			elements[ac].ac = ac;
			elements[ac].service = (ac_queue[ac] > available_budget ? available_budget : ac_queue[ac]);
			elements[ac].weight = max_ac_queue_len[ac] - tx_priv->ac_cod[ac];

			if (elements[ac].weight > 0)
				weight_sum += elements[ac].weight;
		}
		read_unlock(&txbp_priv.cod_lock);

		if (!weight_sum)
			return 0;

		budget[SLSI_TRAFFIC_Q_BE] = 0;
		budget[SLSI_TRAFFIC_Q_BK] = 0;
		budget[SLSI_TRAFFIC_Q_VI] = 0;
		budget[SLSI_TRAFFIC_Q_VO] = 0;

		for (ac = SLSI_TRAFFIC_Q_BE; ac < AC_CATEGORIES; ac++) {
			if (elements[ac].weight > 0) {
				budget[ac] = available_budget * elements[ac].weight / weight_sum;
				total_allocated += budget[ac];
			}
		}
		break;
	}

	default:
		SLSI_NET_WARN(tx->ndev, "BP: unknown bp control policy %d\n", bp_control_policy);
		break;
	}

	if (total_allocated == 0)
		return 0;

	if (available_budget > total_allocated) {
		if (budget[SLSI_TRAFFIC_Q_VO])
			budget[SLSI_TRAFFIC_Q_VO] += (available_budget - total_allocated);
		else if (budget[SLSI_TRAFFIC_Q_BK])
			budget[SLSI_TRAFFIC_Q_BK] += (available_budget - total_allocated);
		else if (budget[SLSI_TRAFFIC_Q_VI])
			budget[SLSI_TRAFFIC_Q_VI] += (available_budget - total_allocated);
		else if (budget[SLSI_TRAFFIC_Q_BE])
			budget[SLSI_TRAFFIC_Q_BE] += (available_budget - total_allocated);
	}

	if ((bp_log & LOG_FILTER_RESOURCE) && !available_budget)
		SLSI_NET_INFO(tx->ndev, "BP: Available resources %d [BE:%hhu BK:%hhu VI:%hhu VO:%hhu] "
			      "max_ac_queue_len - [BE:%d BK:%d VI:%d VO:%d]\n",
			      available_budget, budget[SLSI_TRAFFIC_Q_BE], budget[SLSI_TRAFFIC_Q_BK],
			      budget[SLSI_TRAFFIC_Q_VI], budget[SLSI_TRAFFIC_Q_VO], max_ac_queue_len[SLSI_TRAFFIC_Q_BE],
			      max_ac_queue_len[SLSI_TRAFFIC_Q_BK], max_ac_queue_len[SLSI_TRAFFIC_Q_VI],
			      max_ac_queue_len[SLSI_TRAFFIC_Q_VO]);
	return available_budget;
}

static __always_inline struct sk_buff_head *slsi_txbp_select_queue(struct tx_struct *tx, u8 ac)
{
	struct sk_buff_head *q = NULL;

	if (tx->assigned_q[ac] && !skb_queue_empty(tx->assigned_q[ac]))
		q = tx->assigned_q[ac];

	return q;
}

static __always_inline void slsi_txbp_update_presence(struct tx_netdev_data *tx_priv)
{
	if (jiffies_to_msecs(jiffies - tx_priv->last_presence_check_time) > bp_ac_presence_check_interval) {
		tx_priv->last_presence_check_time = jiffies;
		tx_priv->ac_presence = tx_priv->ac_presence_update;
		tx_priv->ac_presence_update = 0;
	}
}

#ifdef CONFIG_SCSC_WLAN_SAP_POWER_SAVE
static __always_inline void slsi_txbp_check_q_status(struct net_device *dev, struct tx_netdev_data *tx_priv,
						     int qidx, int softap_suspended)
#else
static __always_inline void slsi_txbp_check_q_status(struct net_device *dev, struct tx_netdev_data *tx_priv, int qidx)
#endif
{
	struct txq_stats *stat;
	u32 max_q_len;
	ktime_t now, stop;

#ifdef CONFIG_SCSC_WLAN_SAP_POWER_SAVE
	if (__netif_subqueue_stopped(dev, qidx) && !softap_suspended) {
#else
	if (__netif_subqueue_stopped(dev, qidx)) {
#endif
		max_q_len = slsi_txbp_get_max_qlen(tx_priv, qidx);
		if (READ_ONCE(tx_priv->q[qidx].qlen) < (max_q_len / bp_q_wake) || !READ_ONCE(tx_priv->q[qidx].qlen)) {
			if (bp_log & LOG_FILTER_Q_STATUS)
				SLSI_NET_INFO(dev, "BP: Queue Start[%hu]=%u Limit=%u\n",
					      qidx, READ_ONCE(tx_priv->q[qidx].qlen), max_q_len);

			stat = &tx_priv->qstat[qidx];
			now = ktime_get();
			stop = ktime_sub(now, stat->stop);
			stat->cumulated_stop = ktime_add(stop, stat->cumulated_stop);
			stat->wake = now;
			netif_wake_subqueue(dev, qidx);
		}
	}
}

static int slsi_txbp_napi(struct napi_struct *napi, int budget)
{
#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
	struct napi_cpu_info  *napi_cpu_info = container_of(napi, struct napi_cpu_info, napi_instance);
	struct bh_struct      *bh_s = napi_cpu_info->priv->bh;
	struct slsi_dev       *sdev = bh_s->sdev;
	struct tx_struct      *tx = bh_s->tx;
#else
	struct tx_struct      *tx = container_of(napi, struct tx_struct, napi);
	struct slsi_dev       *sdev = tx->sdev;
#endif
	struct netdev_vif     *ndev_vif = netdev_priv(tx->ndev);
	struct tx_netdev_data *tx_priv = NULL;
	int work_done = 0;
	int ac;
	int ac_budget_limit[AC_CATEGORIES] = {0};
	int ac_service[AC_CATEGORIES] = {0};
	int ret;
	int cod = 0;
	struct netdev_vif     *ndev_vif_peer;

	read_lock_bh(&txbp_priv.vif_lock);
	tx_priv = (struct tx_netdev_data *)ndev_vif->tx_netdev_data;
	if (!ndev_vif->activated || !tx_priv)
		goto tx_done;

	atomic_set(&tx_priv->pkt_remained, 0);
#if defined(CONFIG_SCSC_WLAN_TAS)
	slsi_mlme_tas_deferred_tx_sar_limit(sdev);
#endif
	slsi_txbp_update_presence(tx_priv);

	if (!slsi_txbp_has_resource(tx_priv))
		goto tx_done_check_q;

	if (!slsi_txbp_budget_distribution(tx, budget, (int *)ac_budget_limit))
		goto tx_done_check_q;

#ifndef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
	if (tx->target_cpu != smp_processor_id() && cpu_online(tx->target_cpu))
		goto tx_done_check_q;
#endif

	if (ndev_vif->iftype == NL80211_IFTYPE_AP_VLAN)
		ndev_vif_peer = netdev_priv(ndev_vif->netdev_ap);
	else
		ndev_vif_peer = ndev_vif;

	for (ac = SLSI_TRAFFIC_Q_VO; ac > -1; ac--) {
		struct sk_buff_head *q;
		struct sk_buff *skb;
		struct slsi_peer *peer;
		u16 vif_index;
		u16 peer_index;

		while (ac_budget_limit[ac]) {
			q = slsi_txbp_select_queue(tx, ac);
			if (!q)
				break;

			skb = skb_dequeue(q);

			if (!skb) {
				SLSI_NET_ERR(tx->ndev, "skb is NULL ac%d queue is empty\n", ac);
				break;
			}

			vif_index = fapi_get_u16(skb, u.ma_unitdata_req.vif);
			/* NOTE: peer_index 0 is not invalid it is used for M/B cast*/
			peer_index = slsi_skb_cb_get(skb)->peer_idx;
			if (peer_index >= SLSI_PEER_INDEX_MIN && peer_index <= SLSI_PEER_INDEX_MAX) {
				peer = ndev_vif->peer_sta_record[MAP_AID_TO_QS(peer_index)];
				if (!peer || !peer->valid) {
					SLSI_NET_ERR(tx->ndev,
						     "Drop skb with invalid peer_index:%d peer:%p valid:%d\n",
						     peer_index, peer, (peer) ? peer->valid : -1);
					kfree_skb(skb);
					continue;
				}
			}

			ret = slsi_hip_transmit_frame(&sdev->hip, skb, false, vif_index, peer_index);
			if (ret != NETDEV_TX_OK) {
				skb_queue_head(q, skb);
				SLSI_DBG3(sdev, SLSI_TX, "BP: transmit frame fail with ret:%d\n", ret);
				show_cod(tx_priv);
				if (bp_log & LOG_FILTER_TX_FAILURE)
					SLSI_NET_ERR(tx->ndev, "BP: Tx fail remain budget %u\n", ac_budget_limit[ac]);

				goto tx_done_check_q;
			} else {
				work_done++;
				ac_budget_limit[ac]--;
				ac_service[ac]++;

				write_lock(&txbp_priv.cod_lock);
				txbp_priv.cod++;
				cod = txbp_priv.cod;
				tx_priv->netdev_cod++;
				tx_priv->ac_cod[ac]++;
#ifdef CONFIG_SCSC_WLAN_ADAPTIVE_TX_MOD
				atomic_dec(&txbp_priv.backlog);
				atomic_dec(&tx_priv->backlog);
#endif
				write_unlock(&txbp_priv.cod_lock);
			}

			if (txbp_priv.bp_mod - cod < SLSI_TX_BP_MBULK_GUARD)
				goto tx_done_check_q;
		}
	}
tx_done_check_q:
	for (ac = SLSI_TRAFFIC_Q_VO; ac > -1; ac--) {
#ifdef CONFIG_SCSC_WLAN_SAP_POWER_SAVE
		slsi_txbp_check_q_status(tx->ndev, tx_priv, ac, ndev_vif->softap_suspend_mode);
		if (work_done == 0 && __netif_subqueue_stopped(tx->ndev, ac) && !ndev_vif->softap_suspend_mode) {
#else
		slsi_txbp_check_q_status(tx->ndev, tx_priv, ac);
		if (work_done == 0 && __netif_subqueue_stopped(tx->ndev, ac)) {
#endif
			if (slsi_txbp_has_resource(tx_priv)) {
				/*
				* we repoll Tx napi if there is single queue in paused state.
				*/
				work_done = SLSI_NAPI_FORCE_REPOLL;
			} else {
				SLSI_NET_ERR(tx->ndev, "BP: one of the netif subqueues is stopped but no resource!\n");
				show_cod(tx_priv);
			}
		}
	}

tx_done:
	if (work_done)
		slsi_hip_from_host_intr_set(sdev->service, &sdev->hip);
	else {
		if (tx_priv && atomic_read(&tx_priv->pkt_remained)) {
			/* packet arrived from network stack while napi polling.
			 * make 'work done' value to non-zero to make it repoll.
			 * Then this packet could be processed without waiting for the next packet to arrive.
			 */
			work_done = SLSI_NAPI_FORCE_REPOLL;
		} else {
#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
			clear_bit(SLSI_TX_LBM_RUNNING, &tx->lbm_bh_state);
#else
			clear_bit(SLSI_TX_NAPI_POLLING, &tx->napi_state);
#endif
			napi_complete(napi);
		}

		if (tx_priv) {
			show_cod(tx_priv);
			SLSI_DBG3(sdev, SLSI_TX, "BP: %s work_done %d\n", tx->ndev->name, work_done);
		}
	}

	read_unlock_bh(&txbp_priv.vif_lock);
	return work_done;
}

#ifndef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
static __always_inline void slsi_txbp_trigger_tx(void *data)
{
	struct tx_struct *tx = (struct tx_struct *)data;

	napi_schedule(&tx->napi);
}
#endif

void slsi_hip_setup_post(struct slsi_dev *sdev, u16 tx_slots)
{
	bp_mod = tx_slots;
	txbp_priv.bp_mod = bp_mod;
	bp_queue_scaling_factor = tx_slots / NAPI_POLL_WEIGHT;
}

void slsi_dev_attach_post(struct slsi_dev *sdev)
{
	rwlock_init(&txbp_priv.cod_lock);
	rwlock_init(&txbp_priv.vif_lock);
	INIT_LIST_HEAD(&txbp_priv.vif_list);
	txbp_priv.vif_cnt = 0;
	txbp_priv.peers = 0;
#ifdef CONFIG_SCSC_WLAN_ADAPTIVE_TX_MOD
	atomic_set(&txbp_priv.backlog, 0);
#endif
#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
	bp_fixed_cpu = -1;
#else
	bp_fixed_cpu = TXBP_NAPI_CPU_NORM;
#endif
#ifdef SCSC_WLAN_PRE_AGGREGATE_AMSDU
	init_subframe_list();
#endif
}

void slsi_dev_detach_post(struct slsi_dev *sdev)
{
#ifdef SCSC_WLAN_PRE_AGGREGATE_AMSDU
	deinit_subframe_list();
#endif
}

int slsi_tx_get_number_of_queues(void)
{
	/* data queue + priority and arp queues */
	return SLSI_TX_TOTAL_QUEUES;
}

__always_inline void slsi_tx_setup_net_device(struct net_device *dev)
{
	/* Set net_device tx queue length */
	dev->tx_queue_len = 4000;
}

__always_inline int count_setbits_u16(u16 n)
{
	unsigned int count = 0;

	while (n) {
		count += n & 1;
		n >>= 1;
	}
	return count;
}

static void slsi_txbp_bot_mvif_sta_and_p2p_budget_distribute(struct slsi_dev *sdev, struct net_device *dev)
{
	struct tx_netdev_data *tx_priv = NULL;
	bool is_sta = false;
	bool is_p2p = false;
	bool is_sta_24g = false;
	bool is_p2p_24g = false;

	list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
		struct net_device *dev = tx_priv->tx.ndev;
		struct netdev_vif *ndev_vif = netdev_priv(dev);

		if (SLSI_IS_VIF_INDEX_MHS(sdev, ndev_vif) ||
			(ndev_vif->vif_type == SLSI_NAN_VIF_TYPE_NDP)) {
			/* MHS and/or NAN active; nothing to do, return */
			return;
		} else if (SLSI_IS_VIF_INDEX_WLAN(ndev_vif)) {
			is_sta = true;
			if(!SLSI_IS_VIF_CHANNEL_5G(ndev_vif)) {
				is_sta_24g = true;
			}
		} else if ((ndev_vif->iftype == NL80211_IFTYPE_P2P_CLIENT) || (ndev_vif->iftype == NL80211_IFTYPE_P2P_GO)) {
			is_p2p = true;
			if(!SLSI_IS_VIF_CHANNEL_5G(ndev_vif)) {
				is_p2p_24g = true;
			}
		}
	}
	/* is it STA + P2P case? If not, return */
	if (!(is_sta && is_p2p)) {
		return;
	}

	/*
	 *  For STA + P2P case apply the distribution based on this Table
	 *
	 *	+---------+---------+---------------+--------------+----------------------------+
	 *	|   STA	  |	  P2P   | STA limit 	|  P2P limit   |	Global limit 			|
	 *	+---------+---------+---------------+--------------+----------------------------+
	 *	| 2.4GHz  |	2.4GHz	|  256*2		|    256*2	   |     1024     				|
	 *	+---------+---------+---------------+--------------+----------------------------+
	 *	| 5/6GHz  |	2.4GHz	|  (640-256)*5	|    256*2	   | 256*2 + (640-256)*5 = 2432 |
	 *	+---------+---------+---------------+--------------+----------------------------+
	 *	| 2.4GHz  |	5GHz	|  256*2		|  (640-256)*5 | 256*2 + (640-256)*5 = 2432 |
	 *	+---------+---------+---------------+--------------+----------------------------+
	 *	| 5/6GHz  |	5GHz	|  (640-256)*5	|    256*5	   | 640*5 = 3200     			|
	 *	+---------+---------+---------------+--------------+----------------------------+
	 */
	if (is_sta_24g && is_p2p_24g) {
		SLSI_INFO(sdev, "BoT: Rule STA+P2P: STA (2.4G) + P2P (2.4G): limit GMOD to 1024\n");
		txbp_priv.bp_mod = 1024;
		list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
			struct net_device *dev = tx_priv->tx.ndev;

			tx_priv->netdev_mod = 512;
			SLSI_NET_INFO(dev, "BoT: MOD %d\n", tx_priv->netdev_mod);
		}
	} else if (is_sta_24g) {
		SLSI_INFO(sdev, "BoT: Rule STA+P2P: STA (2.4G) limit GMOD to 2432\n");
		txbp_priv.bp_mod = 2432;
		list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
			struct net_device *dev = tx_priv->tx.ndev;
			struct netdev_vif *ndev_vif = netdev_priv(dev);

			if (SLSI_IS_VIF_INDEX_WLAN(ndev_vif)) {
				tx_priv->netdev_mod = 512;
				SLSI_NET_INFO(dev, "BoT: STA MOD %d\n", tx_priv->netdev_mod);
			} else {
				tx_priv->netdev_mod = txbp_priv.bp_mod - 512;
				SLSI_NET_INFO(dev, "BoT: MOD %d\n", tx_priv->netdev_mod);
			}
		}
	} else if (is_p2p_24g) {
		SLSI_INFO(sdev, "BoT: Rule STA+P2P: P2P (2.4G) limit GMOD to 2432\n");
		txbp_priv.bp_mod = 2432;
		list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
			struct net_device *dev = tx_priv->tx.ndev;
			struct netdev_vif *ndev_vif = netdev_priv(dev);

			if ((ndev_vif->iftype == NL80211_IFTYPE_P2P_CLIENT) || (ndev_vif->iftype == NL80211_IFTYPE_P2P_GO)) {
				tx_priv->netdev_mod = 512;
				SLSI_NET_INFO(dev, "BoT: P2P MOD %d\n", tx_priv->netdev_mod);
			} else {
				tx_priv->netdev_mod = txbp_priv.bp_mod - 512;
				SLSI_NET_INFO(dev, "BoT: MOD %d\n", tx_priv->netdev_mod);
			}
		}
	} else {
		SLSI_INFO(sdev, "BoT: Rule STA+P2P: limit GMOD to 3200\n");
		txbp_priv.bp_mod = 3200;
		list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
			struct net_device *dev = tx_priv->tx.ndev;
			struct netdev_vif *ndev_vif = netdev_priv(dev);

			if ((ndev_vif->iftype == NL80211_IFTYPE_P2P_CLIENT) || (ndev_vif->iftype == NL80211_IFTYPE_P2P_GO)) {
				tx_priv->netdev_mod = 1280;
				SLSI_NET_INFO(dev, "BoT: P2P MOD %d\n", tx_priv->netdev_mod);
			} else {
				tx_priv->netdev_mod = txbp_priv.bp_mod - 1280;
				SLSI_NET_INFO(dev, "BoT: MOD %d\n", tx_priv->netdev_mod);
			}
		}
	}
}

__always_inline void slsi_txbp_vif_budget_redistribute(struct slsi_dev *sdev, struct net_device *dev, bool is_activated)
{
	struct tx_netdev_data *tx_priv = NULL;
	int mod;

	if (!txbp_priv.vif_cnt)
		return;

	if (tx_bot_mvif_rules_enable && (txbp_priv.vif_cnt == 1)) {
		/* Rule 7:
		 * When more than 4 NDP peers are connected,
		 * limit total outstanding BDs to 5*(512+128) = 3200.
		 */
#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
		struct net_device *nmi_dev;
		struct netdev_vif *nmi_ndev_vif;
		u16 ndp_count = 0;

		nmi_dev = sdev->netdev[SLSI_NET_INDEX_NAN];
		if (nmi_dev) {
			nmi_ndev_vif = netdev_priv(nmi_dev);
			if (nmi_ndev_vif->activated) {
				ndp_count = count_setbits_u16(nmi_ndev_vif->nan.ndp_active_id_map);
				if (ndp_count > 4) {
					SLSI_INFO(sdev, "BoT: Rule 7: NDP peers(%d) > 4: limit GMOD to %d\n", ndp_count, tx_bot_rule7_gmod);
					txbp_priv.bp_mod = tx_bot_rule7_gmod;
					list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
						tx_priv->netdev_mod = (tx_bot_rule7_gmod / txbp_priv.vif_cnt);
					}
					return;
				}
			}
		}
#endif
	}

	if (tx_bot_mvif_rules_enable && txbp_priv.vif_cnt > tx_bot_rule1_num_vifs) {
		bool is_p2p_active = false;
		bool is_mhs_active = false;
		bool is_nan_active = false;
		bool is_sta_24g = false;
		bool is_sta_5g = false;

		/* Rule 1:
		 * Limit number of outstanding BD to (tx_bot_rule1_gmod)
		 * when multiple VIFs are active
		 */
		SLSI_INFO(sdev, "BoT: Rule 1: num_vifs > %d: limit GMOD to %d\n", tx_bot_rule1_num_vifs, tx_bot_rule1_gmod);
		txbp_priv.bp_mod = tx_bot_rule1_gmod;
		list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
			tx_priv->netdev_mod = (tx_bot_rule1_gmod / txbp_priv.vif_cnt);
		}

		/* Rule 2:
		 * In MHS + NAN, limit number of outstanding BDs for MHS to 2*128
		 * (not 5 MSDUs per A-MSDU), as the MHS operates in 2.4GHz
		 *
		 * Rule 3:
		 * In STA + MHS + NAN, when STA operates in 2.4GHz,
		 * limit number of outstanding BDs for STA to 2*128
		 * (not 5 MSDUs per A-MSDU, as the STA operates in 2.4GHz)
		 *
		 * Rule 5:
		 * In STA + P2P + NAN, if the STA channel is in 2.4G,
		 * limit:STA = 512, P2P = 480, NDP = 1568 (all BDs)
		 *
		 * Rule 6:
		 * In STA + P2P + NAN, if the STA channel is in 5/6G,
		 * limit:STA = 1280, P2P = 480, NDP = 800 (all BDs)
		 */
		list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
			struct net_device *dev = tx_priv->tx.ndev;
			struct netdev_vif *ndev_vif = netdev_priv(dev);

			if (SLSI_IS_VIF_INDEX_WLAN(ndev_vif)) {
				if(!SLSI_IS_VIF_CHANNEL_5G(ndev_vif)) {
					SLSI_INFO(sdev, "BoT: detected STA (2.4G)\n");
					is_sta_24g = true;
				} else {
					SLSI_INFO(sdev, "BoT: detected STA 5G/6G\n");
					is_sta_5g = true;
				}
			} else if (SLSI_IS_VIF_INDEX_MHS(sdev, ndev_vif)) {
				SLSI_INFO(sdev, "BoT: detected MHS\n");
				is_mhs_active = true;
			} else if ((ndev_vif->iftype == NL80211_IFTYPE_P2P_CLIENT) || (ndev_vif->iftype == NL80211_IFTYPE_P2P_GO)) {
				SLSI_INFO(sdev, "BoT: detected P2P CLI/GO\n");
				is_p2p_active = true;
			} else if (ndev_vif->vif_type == SLSI_NAN_VIF_TYPE_NDP) {
				SLSI_INFO(sdev, "BoT: detected NDP\n");
				is_nan_active = true;
			}
		}
		if (is_sta_24g && is_mhs_active && is_nan_active) {
			SLSI_INFO(sdev, "BoT: Rule 3: STA (2.4G) + MHS + NAN: limit GMOD to %d\n", tx_bot_rule3_gmod);
			txbp_priv.bp_mod = tx_bot_rule3_gmod;
			mod = ((tx_bot_rule3_gmod) - (tx_bot_rule3_sta_mod + tx_bot_rule3_mhs_mod));
			list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
				struct net_device *dev = tx_priv->tx.ndev;
				struct netdev_vif *ndev_vif = netdev_priv(dev);

				if (SLSI_IS_VIF_INDEX_WLAN(ndev_vif)) {
					tx_priv->netdev_mod = tx_bot_rule3_sta_mod;
					SLSI_NET_INFO(dev, "BoT: STA MOD %d\n", tx_priv->netdev_mod);
				} else if (SLSI_IS_VIF_INDEX_MHS(sdev, ndev_vif)) {
					tx_priv->netdev_mod = tx_bot_rule3_mhs_mod;
					SLSI_NET_INFO(dev, "BoT: MHS MOD %d\n", tx_priv->netdev_mod);
				} else {
					tx_priv->netdev_mod = (mod / (txbp_priv.vif_cnt - 2));
					SLSI_NET_INFO(dev, "BoT: MOD %d\n", tx_priv->netdev_mod);
				}
			}
		} else if (is_sta_24g && is_p2p_active && is_nan_active) {
			SLSI_INFO(sdev, "BoT: Rule 5: STA (2.4G) + P2P + NAN: limit GMOD to %d\n", tx_bot_rule5_gmod);
			txbp_priv.bp_mod = tx_bot_rule5_gmod;
			mod = (tx_bot_rule5_gmod) - (tx_bot_rule5_sta_mod + tx_bot_rule5_p2p_mod);
			list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
				struct net_device *dev = tx_priv->tx.ndev;
				struct netdev_vif *ndev_vif = netdev_priv(dev);

				if (SLSI_IS_VIF_INDEX_WLAN(ndev_vif)) {
					tx_priv->netdev_mod = tx_bot_rule5_sta_mod;
					SLSI_NET_INFO(dev, "BoT: STA MOD %d\n", tx_priv->netdev_mod);
				} else if ((ndev_vif->iftype == NL80211_IFTYPE_P2P_CLIENT) || (ndev_vif->iftype == NL80211_IFTYPE_P2P_GO)) {
					tx_priv->netdev_mod = tx_bot_rule5_p2p_mod;
					SLSI_NET_INFO(dev, "BoT: P2P MOD %d\n", tx_priv->netdev_mod);
				} else {
					tx_priv->netdev_mod = (mod / (txbp_priv.vif_cnt - 2));
					SLSI_NET_INFO(dev, "BoT: MOD %d\n", tx_priv->netdev_mod);
				}
			}
		} else if (is_sta_5g && is_p2p_active && is_nan_active) {
			SLSI_INFO(sdev, "BoT: Rule 6: STA (5G) + P2P + NAN: limit GMOD to %d\n", tx_bot_rule6_gmod);
			txbp_priv.bp_mod = tx_bot_rule6_gmod;
			mod = (tx_bot_rule6_gmod) - (tx_bot_rule6_sta_mod + tx_bot_rule6_p2p_mod);
			list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
				struct net_device *dev = tx_priv->tx.ndev;
				struct netdev_vif *ndev_vif = netdev_priv(dev);

				if (SLSI_IS_VIF_INDEX_WLAN(ndev_vif)) {
					tx_priv->netdev_mod = tx_bot_rule6_sta_mod;
					SLSI_NET_INFO(dev, "BoT: STA MOD %d\n", tx_priv->netdev_mod);
				} else if ((ndev_vif->iftype == NL80211_IFTYPE_P2P_CLIENT) || (ndev_vif->iftype == NL80211_IFTYPE_P2P_GO)) {
					tx_priv->netdev_mod = tx_bot_rule6_p2p_mod;
					SLSI_NET_INFO(dev, "BoT: P2P MOD %d\n", tx_priv->netdev_mod);
				} else {
					tx_priv->netdev_mod = mod / (txbp_priv.vif_cnt - 2);
					SLSI_NET_INFO(dev, "BoT: MOD %d\n", tx_priv->netdev_mod);
				}
			}
		} else if (is_mhs_active && is_nan_active) {
			SLSI_INFO(sdev, "BoT: Rule 2: MHS + NAN: limit GMOD to %d\n", tx_bot_rule2_gmod);
			txbp_priv.bp_mod = tx_bot_rule2_gmod;
			mod = (tx_bot_rule2_gmod) - (tx_bot_rule2_mhs_mod);
			list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
				struct net_device *dev = tx_priv->tx.ndev;
				struct netdev_vif *ndev_vif = netdev_priv(dev);

				if (SLSI_IS_VIF_INDEX_MHS(sdev, ndev_vif)) {
					tx_priv->netdev_mod = tx_bot_rule2_mhs_mod;
					SLSI_NET_INFO(dev, "BoT: MHS MOD %d\n", tx_priv->netdev_mod);
				} else {
					tx_priv->netdev_mod = (mod / (txbp_priv.vif_cnt - 1));
					SLSI_NET_INFO(dev, "BoT: MOD %d\n", tx_priv->netdev_mod);
				}
			}
		}
	} else {
		SLSI_INFO(sdev, "BoT: default: MOD %d, vif_cnt:%d\n", bp_mod, txbp_priv.vif_cnt);
		txbp_priv.bp_mod = bp_mod;
		mod = bp_mod / txbp_priv.vif_cnt;
		list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
			tx_priv->netdev_mod = mod;
		}
		if (tx_bot_mvif_rules_enable && txbp_priv.vif_cnt > 1) {
			/* STA+P2P configuration may need special budget distribution */
			slsi_txbp_bot_mvif_sta_and_p2p_budget_distribute(sdev, dev);
		}
	}
}

__always_inline bool slsi_peer_add_post(struct slsi_dev *sdev, struct net_device *dev, struct netdev_vif *ndev_vif,
					struct slsi_peer *peer)
{
	txbp_priv.peers++;
	if (txbp_priv.peers == 1) {
		write_lock(&txbp_priv.cod_lock);
		txbp_priv.cod = 0;
		write_unlock(&txbp_priv.cod_lock);
	}

	/* redistribute budget on peer addition as well */
	slsi_txbp_vif_budget_redistribute(sdev, dev, true);
	return true;
}

__always_inline void slsi_peer_remove_post(struct slsi_dev *sdev, struct net_device *dev, struct netdev_vif *ndev_vif,
					   struct slsi_peer *peer)
{
	txbp_priv.peers--;
	/* redistribute budget on peer addition as well */
	slsi_txbp_vif_budget_redistribute(sdev, dev, true);
}

#if defined(CONFIG_SLSI_TRAFFIC_MON_FOR_NAN)
__always_inline void slsi_ndp_vif_activated_post(struct slsi_dev *sdev, struct net_device *dev, struct netdev_vif *ndev_vif)
{
	struct tx_netdev_data *tx_priv = (struct tx_netdev_data *)ndev_vif->tx_netdev_data;

	if (!set_lower_qos_threshold_for_nan)
		return;

	if (tx_priv)
		return;

	if (atomic_read(&sdev->nan_ndp_in_use) == 0) {
		sdev->saturation_restore_val = slsi_get_saturation_trigger_threshold();
		slsi_set_saturation_trigger_threshold(1);
		sdev->nan_qos_client = slsi_traffic_mon_client_register(sdev, &sdev->hip,
									TRAFFIC_MON_CLIENT_MODE_EVENTS,
									SLSI_TRAFFIC_MON_MBPS_TO_BYTES_PER_SEC(30),
									SLSI_TRAFFIC_MON_MBPS_TO_BYTES_PER_SEC(50),
									TRAFFIC_MON_DIR_DEFAULT,
									"nan_qos_client",
#ifdef CONFIG_SCSC_WLAN_HIP5_LITE
									hip5_traffic_monitor_cb);
#else
									hip4_traffic_monitor_cb);
#endif
	}
	atomic_inc(&sdev->nan_ndp_in_use);
}
#endif

__always_inline bool slsi_vif_activated_post(struct slsi_dev *sdev, struct net_device *dev, struct netdev_vif *ndev_vif)
{
	struct tx_netdev_data *tx_priv;
	struct tx_struct *tx_info;
	u8 ac;

#if defined(CONFIG_SLSI_TRAFFIC_MON_FOR_NAN)
	if (ndev_vif->ifnum >= SLSI_NAN_DATA_IFINDEX_START)
		slsi_ndp_vif_activated_post(sdev, dev, ndev_vif);
#endif

	tx_priv = (struct tx_netdev_data *)ndev_vif->tx_netdev_data;
	if (tx_priv)
		return true;

	if (net_device_custom_tx_queue_length) {
		const int err = slsi_dev_change_tx_queue_len(dev, net_device_custom_tx_queue_length);

		if (err)
			SLSI_NET_ERR(dev, "BP: cannot change device queue length\n");
	}

	/**
	 * initialize control queues
	 * ARP Q uses byte queue limit flow control
	 */
	netdev_tx_reset_queue(&dev->_tx[SLSI_TX_ARP_Q_INDEX]);

	tx_priv = kzalloc(sizeof(*tx_priv), GFP_ATOMIC);
	if (!tx_priv)
		return false;

	tx_info = &tx_priv->tx;
#ifdef CONFIG_SCSC_WLAN_ADAPTIVE_TX_MOD
	atomic_set(&tx_priv->backlog, 0);
#endif

#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
	tx_priv->bh_tx = slsi_lbm_register_napi(sdev, slsi_txbp_napi, -1, NP_TX_0);
	if (tx_priv->bh_tx) {
		tx_priv->bh_tx->tx = tx_info;
		slsi_lbm_setup(tx_priv->bh_tx);
		slsi_lbm_register_cpu_affinity_control(tx_priv->bh_tx, NP_TX_0);
		slsi_lbm_register_io_saturation_control(tx_priv->bh_tx);
		tx_priv->bh_tx->override_timer_start = false;
		tx_priv->bh_tx->start_time = 0;
		tx_priv->dedicated_napi = slsi_lbm_get_napi_cpu(NP_TX_0, TRAFFIC_MON_CLIENT_STATE_HIGH);
	} else {
		SLSI_NET_ERR(dev, "BP: slsi_lbm_register_napi failed\n");
		kfree(tx_priv);
		return false;
	}
#else
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 14, 0))
	tx_priv->napi_netdev = alloc_netdev_dummy(0);
	if (!tx_priv->napi_netdev) {
		SLSI_NET_ERR(dev, "BP: alloc_netdev_dummy failed\n");
		kfree(tx_priv);
		return false;
	}
	netif_tx_napi_add(tx_priv->napi_netdev, &tx_info->napi, slsi_txbp_napi, bp_napi_budget);
#else
	init_dummy_netdev(&tx_priv->napi_netdev);
	netif_tx_napi_add(&tx_priv->napi_netdev, &tx_info->napi, slsi_txbp_napi, bp_napi_budget);
#endif
	SLSI_NET_INFO(dev, "BP: tx poll budget %u\n", bp_napi_budget);
	if (!test_and_set_bit(SLSI_TX_NAPI_ENABLED, &tx_info->napi_state))
		napi_enable(&tx_info->napi);

	tx_info->csd.func = slsi_txbp_trigger_tx;
	tx_info->csd.info = tx_info;
	tx_info->target_cpu = TXBP_NAPI_CPU_NORM;
#endif
	tx_info->sdev = sdev;
	tx_info->ndev = dev;

	tx_priv->ac_presence = 0;
	tx_priv->ac_presence_update = 0;
	tx_priv->last_presence_check_time = jiffies;

	for (ac = 0; ac < AC_CATEGORIES; ac++) {
		skb_queue_head_init(&tx_priv->q[ac]);
		tx_info->assigned_q[ac] = &tx_priv->q[ac];
	}

	tx_priv->netdev_cod = 0;
	for (ac = 0; ac < AC_CATEGORIES; ac++) {
		tx_priv->ac_cod[ac] = 0;
		tx_priv->ac_completed[ac] = 0;
	}

	write_lock_bh(&txbp_priv.vif_lock);
	ndev_vif->tx_netdev_data = tx_priv;
	txbp_priv.vif_cnt++;
	list_add(&tx_priv->list, &txbp_priv.vif_list);
	slsi_txbp_vif_budget_redistribute(sdev, dev, true);
	write_unlock_bh(&txbp_priv.vif_lock);
	spin_lock_init(&tx_priv->arp_lock);
	SLSI_NET_INFO(dev, "BP: active interfaces(%s) vif_cnt %u\n", dev->name, txbp_priv.vif_cnt);

	if (tx_bot_mvif_rules_enable && ndev_vif->vif_type == FAPI_VIFTYPE_STATION) {
		/* Rule 4:
		 * BA-disabled TIDs adjust per AC COD
		 *
		 * read the unifiBaTxEnableTid MIB.
		 * If the policy for AC_VI or/and AC_VO has been
		 * set to disabled (0x00b), then adjust the
		 * per AC COD to limi outstanding data on non-BA streams
		 */
		u8 allowed = 1;
		u32 ba_allowed = slsi_mib_get_tx_ba_allowed(sdev, dev);
		SLSI_NET_INFO(dev, "MIB: unifiBaTxEnableTid: 0x%X\n", ba_allowed);

		/* read VO AC */
		allowed = (ba_allowed >> 8) & 1;
		allowed = (ba_allowed >> 10) & 1;
		allowed = (ba_allowed >> 12) & 1;
		allowed = (ba_allowed >> 14) & 1;

		if (!allowed) {
			SLSI_NET_INFO(dev, "BOT: Rule 4: BA not allowed on VI and VO -> limit MOD\n");
			tx_bot_ac_cod_manual = true;
		}
	}
	return true;
}

#if defined(CONFIG_SLSI_TRAFFIC_MON_FOR_NAN)
__always_inline void slsi_ndp_vif_deactivated_post(struct slsi_dev *sdev)
{
	if (!set_lower_qos_threshold_for_nan)
		return;

	if (atomic_dec_return(&sdev->nan_ndp_in_use) <= 0) {
		atomic_set(&sdev->nan_ndp_in_use, 0);
		slsi_set_saturation_trigger_threshold(sdev->saturation_restore_val);
		if (sdev->nan_qos_client) {
			slsi_traffic_mon_client_unregister(sdev, sdev->nan_qos_client);
			sdev->nan_qos_client = NULL;
			SLSI_ERR_NODEV("nan_qos_client set to: NULL\n");
		} else {
			SLSI_ERR_NODEV("nan_qos_client is NULL\n");
		}
	}
}
#endif

__always_inline bool slsi_vif_deactivated_post(struct slsi_dev *sdev, struct net_device *dev,
					       struct netdev_vif *ndev_vif)
{
	struct tx_netdev_data *tx_priv;
	struct tx_struct *tx_info;
	u8 qidx;
#ifdef CONFIG_SCSC_WLAN_ADAPTIVE_TX_MOD
	int netdev_backlog = 0;
#endif

	tx_priv = (struct tx_netdev_data *)ndev_vif->tx_netdev_data;
	if (!tx_priv)
		return false;

	write_lock_bh(&txbp_priv.vif_lock);
	ndev_vif->tx_netdev_data = NULL;
	if (tx_priv->netdev_cod) {
		read_lock_bh(&txbp_priv.cod_lock);
		SLSI_NET_INFO(dev, "BP: g-cod:%d, netdev-cod:%d\n", txbp_priv.cod, tx_priv->netdev_cod);
		read_unlock_bh(&txbp_priv.cod_lock);
	}
#ifdef CONFIG_SCSC_WLAN_ADAPTIVE_TX_MOD
	netdev_backlog = atomic_sub_return(atomic_read(&tx_priv->backlog), &txbp_priv.backlog);
	if (unlikely(netdev_backlog < 0)) {
		SLSI_NET_ERR(dev, "ERR:(%s)global backlog:%d, netdev backlog:%d\n", dev->name, netdev_backlog,
			     atomic_read(&tx_priv->backlog));
	}
#endif

	txbp_priv.vif_cnt--;
	list_del(&tx_priv->list);
	slsi_txbp_vif_budget_redistribute(sdev, dev, false);
	write_unlock_bh(&txbp_priv.vif_lock);

	tx_info = &tx_priv->tx;
#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
	slsi_lbm_unregister_bh(tx_priv->bh_tx);
	tx_priv->bh_tx = NULL;
#else
	if (test_and_clear_bit(SLSI_TX_NAPI_ENABLED, &tx_info->napi_state))
		napi_disable(&tx_info->napi);
	netif_napi_del(&tx_info->napi);
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 14, 0))
	free_netdev(tx_priv->napi_netdev);
#endif
#endif

	for (qidx = 0; qidx < SLSI_TX_DATA_QUEUE_NUM; qidx++)
		skb_queue_purge(&tx_priv->q[qidx]);

	kfree(tx_priv);
	SLSI_NET_INFO(dev, "BP: deactive interfaces(%s) vif_cnt %u\n", dev->name, txbp_priv.vif_cnt);
#if defined(CONFIG_SLSI_TRAFFIC_MON_FOR_NAN)
	if (ndev_vif->ifnum >= SLSI_NAN_DATA_IFINDEX_START)
		slsi_ndp_vif_deactivated_post(sdev);
#endif
	return true;
}

__always_inline int slsi_tx_ps_port_control(struct slsi_dev *sdev, struct net_device *dev, struct slsi_peer *peer,
					    enum slsi_sta_conn_state s)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);

	SLSI_UNUSED_PARAMETER(sdev);
	WLBT_WARN_ON(!SLSI_MUTEX_IS_LOCKED(ndev_vif->vif_mutex));
	switch (s) {
	case SLSI_STA_CONN_STATE_DISCONNECTED:
		SLSI_NET_DBG1(dev, SLSI_TX, "STA disconnected\n");
		peer->authorized = false;
		return 0;

	case SLSI_STA_CONN_STATE_DOING_KEY_CONFIG:
		SLSI_NET_DBG1(dev, SLSI_TX, "STA doing KEY config\n");
		peer->authorized = false;
		return 0;

	case SLSI_STA_CONN_STATE_CONNECTED:
		SLSI_NET_DBG1(dev, SLSI_TX, "STA connected\n");
		peer->authorized = true;
		return 0;

	default:
		SLSI_NET_DBG1(dev, SLSI_TX, "STA state %d\n", s);
		peer->authorized = false;
		return 0;
	}
	return 0;
}

__always_inline bool slsi_tx_tdls_update(struct slsi_dev *sdev, struct net_device *dev, struct slsi_peer *sta_peer,
					 struct slsi_peer *tdls_peer, bool connection)
{
	return true;
}

static __always_inline void slsi_txbp_set_priority(struct slsi_dev *sdev, struct net_device *dev,
						   struct slsi_peer *peer, struct sk_buff *skb)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	int proto;

	if (!ndev_vif->is_available) {
		skb->priority = FAPI_PRIORITY_QOS_UP0;
		return;
	}

	proto = be16_to_cpu(eth_hdr(skb)->h_proto);
	/**
	 * Multicast / broadcast over AP interface
	 */
	if (ndev_vif->vif_type == FAPI_VIFTYPE_AP)
		/* MULTICAST/BROADCAST Queue is only used for AP */
		if (is_multicast_ether_addr(eth_hdr(skb)->h_dest)) {
			SLSI_NET_DBG3(dev, SLSI_TX, "Multicast AC queue will be selected\n");
#ifdef CONFIG_SCSC_USE_WMM_TOS
			skb->priority = slsi_get_priority_from_tos(skb->data + ETH_HLEN, proto);
#else
			skb->priority = slsi_get_priority_from_tos_dscp(skb->data + ETH_HLEN, proto);
#endif
			return;
		}
	/**
	 * Normal packets
	 */
	if (peer) {
		if (peer->qos_enabled) {
			if (peer->qos_map_set) {
				skb->priority = cfg80211_classify8021d(skb, &peer->qos_map);
			} else {
#ifdef CONFIG_SCSC_USE_WMM_TOS
				skb->priority = slsi_get_priority_from_tos(skb->data + ETH_HLEN, proto);
#else
				skb->priority = slsi_get_priority_from_tos_dscp(skb->data + ETH_HLEN, proto);
#endif
			}
			slsi_netif_set_tid_change_tid(dev, skb);
		} else {
			skb->priority = FAPI_PRIORITY_QOS_UP0;
		}
		/* Downgrade the priority if acm bit is set and tspec is not established */
		slsi_net_downgrade_pri(dev, peer, skb);
	} else {
		skb->priority = FAPI_PRIORITY_QOS_UP0;
	}
}

#if (KERNEL_VERSION(5, 2, 0) <= LINUX_VERSION_CODE)
u16 slsi_tx_select_queue(struct net_device *dev, struct sk_buff *skb, struct net_device *sb_dev)
#elif (KERNEL_VERSION(4, 19, 0) <= LINUX_VERSION_CODE)
u16 slsi_tx_select_queue(struct net_device *dev, struct sk_buff *skb, struct net_device *sb_dev,
			 select_queue_fallback_t fallback)
#else
u16 slsi_tx_select_queue(struct net_device *dev, struct sk_buff *skb, void *accel_priv,
			 select_queue_fallback_t fallback)
#endif
{
	u16 proto;
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct slsi_peer *peer = NULL;
#if (KERNEL_VERSION(4, 19, 0) > LINUX_VERSION_CODE)
	SLSI_UNUSED_PARAMETER(accel_priv);
#endif
#if (KERNEL_VERSION(5, 2, 0) > LINUX_VERSION_CODE)
	SLSI_UNUSED_PARAMETER(fallback);
#endif

	/* Defensive check for uninitialized mac header */
	if (!skb_mac_header_was_set(skb))
		skb_reset_mac_header(skb);

	proto = be16_to_cpu(eth_hdr(skb)->h_proto);

	switch (proto) {
	case ETH_P_PAE:
	case ETH_P_WAI:
		SLSI_NET_DBG3(dev, SLSI_TX, "EAP packet queue(priority) Selected\n");
		return SLSI_TX_PRIORITY_Q_INDEX;
	case ETH_P_ARP:
		SLSI_NET_DBG3(dev, SLSI_TX, "ARP packet queue Selected\n");
		return SLSI_TX_ARP_Q_INDEX;
	case ETH_P_IP:
		if (slsi_is_dhcp_packet(skb->data) == SLSI_TX_IS_NOT_DHCP)
			break;
		SLSI_NET_DBG3(dev, SLSI_TX, "DHCP packet queue(priority) Selected\n");
		return SLSI_TX_PRIORITY_Q_INDEX;
	default:
		break;
	}
	slsi_spinlock_lock(&ndev_vif->peer_lock);
	peer = slsi_get_peer_from_mac(sdev, dev, eth_hdr(skb)->h_dest);
	slsi_txbp_set_priority(sdev, dev, peer, skb);
	slsi_spinlock_unlock(&ndev_vif->peer_lock);

	return slsi_frame_priority_to_ac_queue(skb->priority);
}

__always_inline enum slsi_tx_packet_t slsi_tx_get_packet_type(struct sk_buff *skb)
{
	if (skb->queue_mapping < SLSI_TX_DATA_QUEUE_NUM)
		return SLSI_DATA_PKT;
	return SLSI_CTRL_PKT;
}

__always_inline int __slsi_tx_transmit_ctrl(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	int proto = be16_to_cpu(eth_hdr(skb)->h_proto);
	int ret;
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct tx_netdev_data *tx_priv = NULL;

	switch (proto) {
	default:
		/* Only EAP packets and IP frames with DHCP are stored in SLSI_NETIF_Q_PRIORITY */
		SLSI_NET_ERR(dev, "Bad h_proto=0x%x SLSI_NETIF_Q_PRIORITY\n", proto);
		return -EINVAL;
	case ETH_P_PAE:
	case ETH_P_WAI:
		SLSI_NET_DBG2(dev, SLSI_MLME, "tx EAP pkt from SLSI_NETIF_Q_PRIORITY\n");
		ret = slsi_tx_eapol(sdev, dev, skb);
		break;
	case ETH_P_ARP:
		SLSI_NET_DBG2(dev, SLSI_MLME, "tx ARP pkt from SLSI_NETIF_Q_ARP\n");
		read_lock(&txbp_priv.vif_lock);
		tx_priv = ndev_vif->tx_netdev_data;
		if (!tx_priv) {
			read_unlock(&txbp_priv.vif_lock);
			return -ENODEV;
		}

		spin_lock(&tx_priv->arp_lock);
		ret = slsi_tx_arp(sdev, dev, skb);
		if (ret == NETDEV_TX_OK && !ndev_vif->is_fw_test)
			netdev_tx_sent_queue(&dev->_tx[SLSI_TX_ARP_Q_INDEX], 1);
		spin_unlock(&tx_priv->arp_lock);
		read_unlock(&txbp_priv.vif_lock);
		break;
	case ETH_P_IP:
		SLSI_NET_DBG2(dev, SLSI_MLME, "tx DHCP pkt from SLSI_NETIF_Q_PRIORITY\n");
		ret = slsi_tx_dhcp(sdev, dev, skb);
		break;
	}
	return ret;
}

__always_inline int slsi_tx_transmit_ctrl(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	int ret;

#if defined(CONFIG_SCSC_WLAN_TAS)
	slsi_mlme_tas_deferred_tx_sar_limit(sdev);
#endif
	ret = __slsi_tx_transmit_ctrl(sdev, dev, skb);

	return ret;
}

static __always_inline struct net_device *
slsi_tx_mlme_get_vlan_netdev(struct slsi_dev *sdev,
			     struct net_device *dev,
			     u16 host_tag)
{
	char tmp_name[IFNAMSIZ], *vlan_if_name, key_index[5];
	struct net_device *dev_to_send = NULL;

	strcpy(tmp_name, dev->name);
	sprintf(key_index, ".%d",
		(host_tag & SLSI_HOST_TAG_VLAN_ID_MASK) >> 13);
	vlan_if_name = strcat(tmp_name, key_index);
	dev_to_send = slsi_get_netdev_by_ifname(sdev, vlan_if_name);

	return dev_to_send;
}

__always_inline void slsi_tx_completed_queue(struct netdev_queue *dev_queue,
					    unsigned int pkts, unsigned int bytes, u16 host_tag)
{
	int num_queued, num_completed;

        num_queued = READ_ONCE(dev_queue->dql.num_queued);
        num_completed = READ_ONCE(dev_queue->dql.num_completed);

	/* Can't complete more than what's in queue */
	if (num_queued - num_completed <= 0) {
		SLSI_WARN_NODEV("it is already completed(host_tag:%d)\n", host_tag);
		return;
	}

	netdev_tx_completed_queue(dev_queue, 1, 1);
	return;
}

__always_inline int slsi_tx_mlme_ind(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	u16 host_tag = fapi_get_u16(skb, u.mlme_frame_transmission_ind.host_tag);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct tx_netdev_data *tx_priv = NULL;
	struct net_device *dev_to_send = dev;

	if (ndev_vif->is_fw_test)
		return 0;

	if (!(host_tag & SLSI_HOST_TAG_ARP_MASK))
		return 0;

	if ((ndev_vif->vif_type == FAPI_VIFTYPE_AP) && (host_tag & SLSI_HOST_TAG_VLAN_ID_MASK)) {
		dev_to_send = slsi_tx_mlme_get_vlan_netdev(sdev, dev, host_tag);
		if (!dev_to_send)
			return -ENODEV;
	}

	read_lock_bh(&txbp_priv.vif_lock);
	tx_priv = ndev_vif->tx_netdev_data;
	if (!tx_priv) {
		read_unlock_bh(&txbp_priv.vif_lock);
		return -ENODEV;
	}

	spin_lock_bh(&tx_priv->arp_lock);
	slsi_tx_completed_queue(&dev_to_send->_tx[SLSI_TX_ARP_Q_INDEX], 1, 1, host_tag);
	spin_unlock_bh(&tx_priv->arp_lock);
	read_unlock_bh(&txbp_priv.vif_lock);

	return 0;
}

__always_inline int slsi_tx_mlme_cfm(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	u16 host_tag = fapi_get_u16(skb, u.mlme_send_frame_cfm.host_tag);
	u16 req_status = fapi_get_u16(skb, u.mlme_send_frame_cfm.result_code);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct tx_netdev_data *tx_priv = NULL;
	struct net_device *dev_to_send = dev;

	if (ndev_vif->is_fw_test)
		return 0;

	if (!(host_tag & SLSI_HOST_TAG_ARP_MASK))
		return 0;

	if ((ndev_vif->vif_type == FAPI_VIFTYPE_AP) && (host_tag & SLSI_HOST_TAG_VLAN_ID_MASK)) {
		dev_to_send = slsi_tx_mlme_get_vlan_netdev(sdev, dev, host_tag);
		if (!dev_to_send)
			return -ENODEV;
	}

	read_lock_bh(&txbp_priv.vif_lock);
	tx_priv = ndev_vif->tx_netdev_data;
	if (!tx_priv) {
		read_unlock_bh(&txbp_priv.vif_lock);
		return -ENODEV;
	}

	spin_lock_bh(&tx_priv->arp_lock);
	if (req_status != FAPI_RESULTCODE_SUCCESS)
		slsi_tx_completed_queue(&dev_to_send->_tx[SLSI_TX_ARP_Q_INDEX], 1, 1, host_tag);
	spin_unlock_bh(&tx_priv->arp_lock);
	read_unlock_bh(&txbp_priv.vif_lock);

	return 0;
}

static int slsi_txbp_immediate_fwd(struct net_device *dev, struct tx_netdev_data *tx_priv)
{
	struct netdev_vif     *ndev_vif = netdev_priv(dev);
	struct slsi_dev       *sdev = ndev_vif->sdev;
	struct netdev_vif     *ndev_vif_peer;
	struct tx_struct      *tx = NULL;
	int ac;
	int ac_budget_limit[AC_CATEGORIES] = {0};
	int ac_service[AC_CATEGORIES] = {0};
	int work_done = 0;
	int ret;
	int cod = 0;

	read_lock_bh(&txbp_priv.vif_lock);
	if (!ndev_vif->activated || !tx_priv)
		goto tx_done;

	tx = &tx_priv->tx;

	atomic_set(&tx_priv->pkt_remained, 0);
#if defined(CONFIG_SCSC_WLAN_TAS)
	slsi_mlme_tas_deferred_tx_sar_limit(sdev);
#endif
	slsi_txbp_update_presence(tx_priv);

	if (!slsi_txbp_has_resource(tx_priv))
		goto tx_done_check_q;

	if (!slsi_txbp_budget_distribution(tx, slsi_txbp_has_resource(tx_priv), (int *)ac_budget_limit))
		goto tx_done_check_q;

	if (ndev_vif->iftype == NL80211_IFTYPE_AP_VLAN)
		ndev_vif_peer = netdev_priv(ndev_vif->netdev_ap);
	else
		ndev_vif_peer = ndev_vif;
	for (ac = SLSI_TRAFFIC_Q_VO; ac > -1; ac--) {
		struct sk_buff_head *q;
		struct sk_buff *skb;
		struct slsi_peer *peer;
		u16 vif_index;
		u16 peer_index;

		while (ac_budget_limit[ac]) {
			q = slsi_txbp_select_queue(tx, ac);
			if (!q)
				break;

			skb = skb_dequeue(q);

			if (!skb) {
				SLSI_NET_ERR(dev, "skb is NULL ac%d queue is empty\n", ac);
				break;
			}

			vif_index = fapi_get_u16(skb, u.ma_unitdata_req.vif);
			/* NOTE: peer_index 0 is not invalid it is used for M/B cast*/
			peer_index = slsi_skb_cb_get(skb)->peer_idx;
			if (peer_index >= SLSI_PEER_INDEX_MIN && peer_index <= SLSI_PEER_INDEX_MAX) {
				peer = ndev_vif->peer_sta_record[MAP_AID_TO_QS(peer_index)];
				if (!peer || !peer->valid) {
					SLSI_NET_ERR(dev,
						     "Drop skb with invalid peer_index:%d peer:%p valid:%d\n",
						     peer_index, peer, (peer) ? peer->valid : -1);
					kfree_skb(skb);
					continue;
				}
			}

			ret = slsi_hip_transmit_frame(&sdev->hip, skb, false, vif_index, peer_index);
			if (ret != NETDEV_TX_OK) {
				skb_queue_head(q, skb);
				SLSI_DBG3(sdev, SLSI_TX, "BP: transmit frame fail with ret:%d\n", ret);
				show_cod(tx_priv);
				if (bp_log & LOG_FILTER_TX_FAILURE)
					SLSI_NET_ERR(dev, "BP: Tx fail remain budget %u\n", ac_budget_limit[ac]);

				goto tx_done_check_q;
			} else {
				work_done++;
				ac_budget_limit[ac]--;
				ac_service[ac]++;

				write_lock(&txbp_priv.cod_lock);
				txbp_priv.cod++;
				cod = txbp_priv.cod;
				tx_priv->netdev_cod++;
				tx_priv->ac_cod[ac]++;
#ifdef CONFIG_SCSC_WLAN_ADAPTIVE_TX_MOD
				atomic_dec(&txbp_priv.backlog);
				atomic_dec(&tx_priv->backlog);
#endif
				write_unlock(&txbp_priv.cod_lock);
			}

			if (txbp_priv.bp_mod - cod < SLSI_TX_BP_MBULK_GUARD)
				goto tx_done_check_q;
		}
	}

tx_done_check_q:
	for (ac = SLSI_TRAFFIC_Q_VO; ac > -1; ac--) {
#ifdef CONFIG_SCSC_WLAN_SAP_POWER_SAVE
		slsi_txbp_check_q_status(dev, tx_priv, ac, ndev_vif->softap_suspend_mode);
		if (work_done == 0 && __netif_subqueue_stopped(dev, ac) && !ndev_vif->softap_suspend_mode) {
#else
		slsi_txbp_check_q_status(dev, tx_priv, ac);
		if (work_done == 0 && __netif_subqueue_stopped(dev, ac)) {
#endif
			if (tx_priv) {
				SLSI_NET_ERR(dev, "BP: one of the netif subqueues is stopped but no resource!\n");
				show_cod(tx_priv);
			}
		}
	}

tx_done:
	if (work_done) {
		slsi_hip_from_host_intr_set(sdev->service, &sdev->hip);
		SLSI_DBG3(sdev, SLSI_TX, "BP: %s work_done %d\n", dev->name, work_done);
	} else if (tx_priv) {
		show_cod(tx_priv);
	}

	read_unlock_bh(&txbp_priv.vif_lock);
	return work_done;
}

static __always_inline void slsi_txbp_schedule_napi(struct net_device *dev, struct tx_netdev_data *tx_priv)
{
	struct tx_struct *tx_info;

	if (!tx_priv) {
		SLSI_WARN_NODEV("BP: tx_priv is NULL\n");
		return;
	}

	tx_info = &tx_priv->tx;
	if (!tx_info) {
		SLSI_WARN_NODEV("BP: tx_info is NULL\n");
		return;
	}

	if (!test_bit(SLSI_TX_NAPI_ENABLED, &tx_info->napi_state)) {
		SLSI_WARN_NODEV("BP: napi is disabled\n");
		return;
	}

	if (!slsi_txbp_has_resource(tx_priv))
		return;

#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
	if (tx_priv->bh_tx && tx_priv->bh_tx->cpu_affinity->state > TRAFFIC_MON_CLIENT_STATE_LOW) {
		if (!test_bit(SLSI_TX_LBM_RUNNING, &tx_info->lbm_bh_state)) {
			set_bit(SLSI_TX_LBM_RUNNING, &tx_info->lbm_bh_state);
			local_bh_disable();
			slsi_lbm_run_bh(tx_priv->bh_tx);
			local_bh_enable();
		}
	} else {
		if (test_bit(SLSI_TX_LBM_RUNNING, &tx_info->lbm_bh_state))
			SLSI_DBG3_NODEV(SLSI_TX, "TX napi is running.\n");
		slsi_txbp_immediate_fwd(dev, tx_priv);
	}
#else

	if (tx_info->target_cpu != bp_fixed_cpu)
		tx_info->target_cpu = bp_fixed_cpu;

	if (tx_info->target_cpu == smp_processor_id()) {
		if (!test_and_set_bit(SLSI_TX_NAPI_POLLING, &tx_info->napi_state)) {
			if (bp_log & LOG_FILTER_TX_NAPI)
				SLSI_DBG3(sdev, SLSI_TX, "BP: schedule tx on current cpu %u\n", tx_info->target_cpu);
			napi_schedule(&tx_info->napi);
		}
	} else {
		if (cpu_online(tx_info->target_cpu)) {
			if (!test_and_set_bit(SLSI_TX_NAPI_POLLING, &tx_info->napi_state)) {
				if (bp_log & LOG_FILTER_TX_NAPI)
					SLSI_DBG3(sdev, SLSI_TX, "BP: schedule tx on cpu %u\n", tx_info->target_cpu);
				smp_call_function_single_async(tx_info->target_cpu, &tx_info->csd);
			}
		} else {
			SLSI_NET_INFO(dev, "BP: CPU is offline %u\n", tx_info->target_cpu);
			if (!test_and_set_bit(SLSI_TX_NAPI_POLLING, &tx_info->napi_state))
				napi_schedule(&tx_info->napi);
		}
	}
#endif
}

static __always_inline void slsi_txbp_enqueue(struct net_device *dev, struct netdev_vif *ndev_vif, struct sk_buff *skb)
{
	struct tx_netdev_data *tx_priv = (struct tx_netdev_data *)ndev_vif->tx_netdev_data;
	struct txq_stats *stat;
	const u16 queue_mapping = skb->queue_mapping;
#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
	struct bh_struct *bh = tx_priv->bh_tx;
	int target;
	u32 state;
	struct slsi_dev *sdev = ndev_vif->sdev;
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	cpumask_t except_cpus;
	int proper;
#endif
#endif
	u32 cpu;
	ktime_t now, wake;
	u8 ac_bitmap;

	slsi_skb_cb_get(skb)->enqueued_time = jiffies;
	skb_queue_tail(&tx_priv->q[queue_mapping], skb);
	ac_bitmap = tx_priv->ac_presence_update;
	tx_priv->ac_presence_update |= (0x1 << queue_mapping);
	if (ac_bitmap != tx_priv->ac_presence_update)
		SLSI_NET_INFO(dev, "BP: ac_presence_update:%d\n", tx_priv->ac_presence_update);
#ifdef CONFIG_SCSC_WLAN_ADAPTIVE_TX_MOD
	atomic_inc(&txbp_priv.backlog);
	atomic_inc(&tx_priv->backlog);
#endif

#if (KERNEL_VERSION(5, 2, 0) <= LINUX_VERSION_CODE)
	if (!netdev_xmit_more()) {
#else
	if (!skb->xmit_more) {
#endif
		const u32 max_queue_len = slsi_txbp_get_max_qlen(tx_priv, queue_mapping);

		if (max_queue_len <= READ_ONCE(tx_priv->q[queue_mapping].qlen)) {
			if (bp_log & LOG_FILTER_Q_STATUS)
				SLSI_NET_INFO(dev, "BP: Queue Stop[%hu]=%u Limit=%u\n",
					      queue_mapping, READ_ONCE(tx_priv->q[queue_mapping].qlen),
					      max_queue_len);

			stat = &tx_priv->qstat[queue_mapping];
			now = ktime_get();
			wake = ktime_sub(now, stat->wake);
			stat->cumulated_wake = ktime_add(wake, stat->cumulated_wake);
			stat->stop = now;
			netif_stop_subqueue(dev, queue_mapping);
			show_cod(tx_priv);
		}

		cpu = smp_processor_id();
#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
		state = TRAFFIC_MON_CLIENT_STATE_HIGH;
		if (bh->cpu_affinity->state >= state) {
			if (cpu == bh->cpu_affinity->cpu[state]) {
				if (cpu == tx_priv->dedicated_napi) {
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
					cpumask_clear(&except_cpus);
					cpumask_set_cpu(cpu, &except_cpus);
					if (sdev->cpu_cluster_map)
						proper = slsi_find_proper_cpu(sdev, bh, state, NP_TX_0,
								sdev->cpu_cluster_map[cpu], &except_cpus);
					else
						proper = slsi_find_proper_cpu(sdev, bh, state, NP_TX_0, -1, &except_cpus);
					target = (bp_fixed_cpu >= 0) ? bp_fixed_cpu : proper;
#else
					target = (bp_fixed_cpu >= 0) ? bp_fixed_cpu : (cpu + 1) % sdev->cpu_num;
#endif
				} else {
					target = -1;
				}
				bh->cpu_affinity->curr_cpu = cpu;
				slsi_lbm_state_change_for_affinity(bh, state, target);
			}
		}
#else
		if (ndev_vif->traffic_mon_state == TRAFFIC_MON_CLIENT_STATE_LOW) {
			if (cpu != tx_priv->tx.target_cpu)
				bp_fixed_cpu = cpu;
		} else {
			if (cpu == TXBP_NAPI_CPU_PERF)
				bp_fixed_cpu = (TXBP_NAPI_CPU_PERF + 1) % cpumask_last(cpu_possible_mask);
			else if (tx_priv->tx.target_cpu != TXBP_NAPI_CPU_PERF)
				bp_fixed_cpu = TXBP_NAPI_CPU_PERF;
		}
#endif
		atomic_set(&tx_priv->pkt_remained, 1);
		slsi_txbp_schedule_napi(dev, tx_priv);
	}
}

/* 1. Multicast Tx */
static __always_inline int slsi_tx_transmit_ap_multicast(struct slsi_dev *sdev, struct net_device *dev,
							 struct sk_buff *skb)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_skb_cb *cb;
	struct ethhdr *ehdr = eth_hdr(skb);
	enum slsi_traffic_q tq;
	u8 vif_index;
	u8 peer_index;
	void *header = NULL;
	u16 group_key_index = 0;

	header = (void *)skb_push(skb, fapi_sig_size(ma_unitdata_req));
	memset(header, 0, fapi_sig_size(ma_unitdata_req));
	tq = slsi_frame_priority_to_ac_queue(skb->priority);
	if (ndev_vif->iftype == NL80211_IFTYPE_AP_VLAN) {
		group_key_index = ndev_vif->group_key_index;
		rcu_read_lock();
		vif_index = ((struct netdev_vif *)netdev_priv(ndev_vif->netdev_ap))->vifnum;
		rcu_read_unlock();
	} else {
		vif_index = ndev_vif->vifnum;
	}
	peer_index = 0; /* Reerved peer index for M/B cast */
	fapi_set_u16(skb, id,           MA_UNITDATA_REQ);
	fapi_set_u16(skb, receiver_pid, 0);
	fapi_set_u16(skb, sender_pid,   SLSI_TX_PROCESS_ID_MIN);
	fapi_set_u32(skb, fw_reference, 0);
	fapi_set_u16(skb, u.ma_unitdata_req.vif, vif_index);
	fapi_set_u16(skb, u.ma_unitdata_req.configuration_option, FAPI_OPTION_INLINE);
	fapi_set_u16(skb, u.ma_unitdata_req.flow_id, FAPI_PRIORITY_CONTENTION >> 8);
	fapi_set_memcpy(skb, u.ma_unitdata_req.address, ehdr->h_source);
	fapi_set_low16_u32(skb, u.ma_unitdata_req.spare_1, group_key_index);
	fapi_set_high16_u32(skb, u.ma_unitdata_req.spare_1, host_tag_ma_unitdata_req++);

	cb = slsi_skb_cb_get(skb);
	cb->sig_length = fapi_sig_size(ma_unitdata_req);
	cb->data_length = skb->len;
	cb->peer_idx = peer_index;

	slsi_txbp_enqueue(dev, ndev_vif, skb);
	return NETDEV_TX_OK;
}

#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
static __always_inline int slsi_tx_transmit_nan_multicast(struct slsi_dev *sdev, struct net_device *dev,
							  struct sk_buff *skb)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	const int len = skb->len;
	struct slsi_peer *peer;
	struct slsi_skb_cb *cb;
	u8 i = 0;
	void *header = NULL;
	u8 ns_mac_addr[ETH_ALEN] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
	bool ns_ms2us = false;

	slsi_spinlock_lock(&ndev_vif->peer_lock);

	peer = slsi_get_peer_from_mac(sdev, dev, eth_hdr(skb)->h_dest);
	/* Convert multicast NS frame to unicast.
	 *     Check if the frame is NS. convert target ipv6 local link to mac
	 *     If the target mac is preset in peer data, send frame to target mac
	 *        else send frame as multicast
	 */
	ns_ms2us = slsi_get_mac_from_ns_pkt(skb, ns_mac_addr, eth_hdr(skb)->h_source);
	if (ns_ms2us) {
		struct slsi_peer *dst_peer;

		dst_peer = slsi_get_peer_from_mac(sdev, dev, ns_mac_addr);
		if (!dst_peer)
			ns_ms2us = false;
		else
			peer = dst_peer;
	}

	if (!peer) {
		slsi_spinlock_unlock(&ndev_vif->peer_lock);
		SLSI_NET_WARN(dev, "no peer record for " MACSTR ", drop Tx frame\n", MAC2STR(eth_hdr(skb)->h_dest));
		return -EINVAL;
	}
	if (!peer->authorized) {
		slsi_spinlock_unlock(&ndev_vif->peer_lock);
		SLSI_NET_WARN(dev, "Peer port is blocked\n");
		return -EINVAL;
	}

	header = (void *)skb_push(skb, fapi_sig_size(ma_unitdata_req));
	memset(header, 0, fapi_sig_size(ma_unitdata_req));
	fapi_set_u16(skb, id,           MA_UNITDATA_REQ);
	fapi_set_u16(skb, receiver_pid, 0);
	fapi_set_u16(skb, sender_pid,   SLSI_TX_PROCESS_ID_MIN);
	fapi_set_u32(skb, fw_reference, 0);

	fapi_set_high16_u32(skb, u.ma_unitdata_req.spare_1, host_tag_ma_unitdata_req++);
	fapi_set_memcpy(skb, u.ma_unitdata_req.address, sdev->nan_cluster_id);
	SLSI_NET_DBG_HEX(dev, SLSI_TX, skb->data, skb->len < 128 ? skb->len : 128, "\n");

	cb = slsi_skb_cb_get(skb);
	cb->sig_length = fapi_sig_size(ma_unitdata_req);
	cb->data_length = skb->len;

	peer->sinfo.tx_bytes += len;

	if (ns_ms2us) {
		fapi_set_u16(skb, u.ma_unitdata_req.configuration_option, FAPI_OPTION_INLINE);
		if (peer->qos_enabled)
			fapi_set_u16(skb, u.ma_unitdata_req.flow_id,
				     (skb->priority & 0xff) | ((peer->flow_id) & 0xff00));
		else
			fapi_set_u16(skb, u.ma_unitdata_req.flow_id,
				     ((FAPI_PRIORITY_CONTENTION >> 8) & 0xff) | ((peer->flow_id) & 0xff00));
		fapi_set_u16(skb, u.ma_unitdata_req.vif, peer->ndl_vif);
		cb->peer_idx = peer->aid;
		ether_addr_copy(eth_hdr(skb)->h_dest, ns_mac_addr);
		slsi_txbp_enqueue(dev, ndev_vif, skb);
	} else {
		fapi_set_u16(skb, u.ma_unitdata_req.configuration_option, FAPI_OPTION_INLINE | FAPI_OPTION_GROUP);
		fapi_set_memcpy(skb, u.ma_unitdata_req.address, eth_hdr(skb)->h_dest);
		fapi_set_u16(skb, u.ma_unitdata_req.flow_id, 0);
		for (i = 0; i < SLSI_PEER_INDEX_MAX; i++) {
			if (ndev_vif->peer_sta_record[i] && ndev_vif->peer_sta_record[i]->valid) {
				fapi_set_u16(skb, u.ma_unitdata_req.vif, ndev_vif->peer_sta_record[i]->ndl_vif);
				cb->peer_idx = peer->aid;
				slsi_txbp_enqueue(dev, ndev_vif, skb);
				break;
			}
		}
		if (i == SLSI_PEER_INDEX_MAX) {
			SLSI_NET_ERR(dev, "No Active NDI found\n");
			slsi_spinlock_unlock(&ndev_vif->peer_lock);
			return -EINVAL;
		}
	}
	slsi_spinlock_unlock(&ndev_vif->peer_lock);
	return NETDEV_TX_OK;
}
#endif

/* 2. Unicast Tx */
static __always_inline int slsi_tx_transmit_normal(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	const int len = skb->len;
	struct slsi_peer  *peer;
	enum slsi_traffic_q tq;
	u8 vif;
	u8 peer_index;
	struct slsi_skb_cb *cb = slsi_skb_cb_get(skb);
	int ret = NETDEV_TX_OK;
	void *header = NULL;

	slsi_spinlock_lock(&ndev_vif->peer_lock);
	peer = slsi_get_peer_from_mac(sdev, dev, eth_hdr(skb)->h_dest);
	if (!peer) {
		slsi_spinlock_unlock(&ndev_vif->peer_lock);
		SLSI_NET_WARN(dev, "no peer record for " MACSTR ", drop Tx frame\n", MAC2STR(eth_hdr(skb)->h_dest));
		return -EINVAL;
	}
	if (!peer->authorized) {
		slsi_spinlock_unlock(&ndev_vif->peer_lock);
		SLSI_NET_WARN(dev, "Peer port is blocked\n");
		return -EINVAL;
	}
#ifdef CONFIG_SLSI_WLAN_LPC
	if (ndev_vif->ifnum == SLSI_NET_INDEX_WLAN) {
		lpc_tx_tag_index = (lpc_tx_tag_index + 1) % LPC_TAG_NUM_MAX;
		if (lpc_tx_tag_index == 0)
			lpc_tx_tag_index = 1;
		slsi_lpc_add_packet_data(lpc_tx_tag_index, skb, SLSI_LPC_DATA_TYPE_TX);
	}
#endif
	header = (void *)skb_push(skb, fapi_sig_size(ma_unitdata_req));
	memset(header, 0, fapi_sig_size(ma_unitdata_req));
	tq = slsi_frame_priority_to_ac_queue(skb->priority);

	if (ndev_vif->ifnum < SLSI_NAN_DATA_IFINDEX_START)
		vif = ndev_vif->vifnum;
	else
		vif = peer->ndl_vif;

	if (ndev_vif->iftype == NL80211_IFTYPE_AP_VLAN) {
		rcu_read_lock();
		vif = ((struct netdev_vif *)netdev_priv(ndev_vif->netdev_ap))->ifnum;
		rcu_read_unlock();
	}

	peer_index = MAP_QS_TO_AID(peer->queueset);
	fapi_set_u16(skb, id,           MA_UNITDATA_REQ);
	fapi_set_u16(skb, receiver_pid, 0);
	fapi_set_u16(skb, sender_pid,   SLSI_TX_PROCESS_ID_MIN);
	fapi_set_u32(skb, fw_reference, 0);
	fapi_set_u16(skb, u.ma_unitdata_req.vif, vif);
	if (cb->is_amsdu)
		fapi_set_u16(skb, u.ma_unitdata_req.configuration_option, FAPI_OPTION_DELAYED | FAPI_OPTION_INLINE);
	else
		fapi_set_u16(skb, u.ma_unitdata_req.configuration_option, FAPI_OPTION_INLINE);

	/* by default the priority is set to contention. It is overridden and set appropriate
	 * priority if peer supports QoS. The broadcast/multicast frames are sent in non-QoS .
	 */
	if (peer->qos_enabled)
		fapi_set_u16(skb, u.ma_unitdata_req.flow_id, (skb->priority & 0xff) | (peer->flow_id & 0xff00));
	else
		fapi_set_u16(skb, u.ma_unitdata_req.flow_id, ((FAPI_PRIORITY_CONTENTION >> 8) & 0xff) |
			     (peer->flow_id & 0xff00));

	if (ndev_vif->vif_type == FAPI_VIFTYPE_STATION) {
		if (ndev_vif->sta.tdls_enabled && slsi_is_tdls_peer(dev, peer))
			fapi_set_memcpy(skb, u.ma_unitdata_req.address, ndev_vif->sta.bssid);
		else
			fapi_set_memcpy(skb, u.ma_unitdata_req.address, eth_hdr(skb)->h_dest);
	} else if (ndev_vif->vif_type == FAPI_VIFTYPE_AP || ndev_vif->iftype == NL80211_IFTYPE_AP_VLAN) {
		fapi_set_memcpy(skb, u.ma_unitdata_req.address, eth_hdr(skb)->h_source);
#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
	} else if (ndev_vif->ifnum >= SLSI_NAN_DATA_IFINDEX_START) {
		fapi_set_memcpy(skb, u.ma_unitdata_req.address, sdev->nan_cluster_id);
#endif
	}
#ifdef CONFIG_SLSI_WLAN_LPC
	if (ndev_vif->ifnum == SLSI_NET_INDEX_WLAN)
		fapi_set_u32(skb, u.ma_unitdata_req.spare_2, lpc_tx_tag_index);
#endif
	fapi_set_high16_u32(skb, u.ma_unitdata_req.spare_1, host_tag_ma_unitdata_req++);

	cb = slsi_skb_cb_get(skb);
	cb->sig_length = fapi_sig_size(ma_unitdata_req);
	cb->data_length = skb->len;
	cb->peer_idx = peer_index;

	peer->sinfo.tx_bytes += len;
	slsi_traffic_mon_event_tx(sdev, dev, len);
	slsi_tdls_manager_event_tx(sdev, dev, skb, tq);
	slsi_txbp_enqueue(dev, ndev_vif, skb);
	slsi_spinlock_unlock(&ndev_vif->peer_lock);
	return ret;
}

__always_inline int slsi_tx_transmit_data(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct tx_netdev_data *tx_priv = NULL;
	const bool is_mcast = is_multicast_ether_addr(eth_hdr(skb)->h_dest);
	int ret;

	if (unlikely(!ndev_vif->activated))
		return -ENODEV;

	read_lock(&txbp_priv.vif_lock);
	tx_priv = (struct tx_netdev_data *)ndev_vif->tx_netdev_data;
	if (unlikely(!tx_priv)) {
		read_unlock(&txbp_priv.vif_lock);
		return -ENODEV;
	}

	if (is_msdu_enable())
		ethr_ii_to_subframe_msdu(skb);

	if ((ndev_vif->vif_type == FAPI_VIFTYPE_AP ||
	     ndev_vif->iftype == NL80211_IFTYPE_AP_VLAN) && is_mcast)
		ret = slsi_tx_transmit_ap_multicast(sdev, dev, skb);
#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
	/* For NAN vif_index is set to ndl_vif */
	else if (ndev_vif->ifnum >= SLSI_NAN_DATA_IFINDEX_START && is_mcast)
		ret = slsi_tx_transmit_nan_multicast(sdev, dev, skb);
#endif
#ifdef SCSC_WLAN_PRE_AGGREGATE_AMSDU
	else if (pre_amsdu_enabled && aggregate_amsdu_packets(sdev, dev, skb) == NETDEV_TX_OK)
		ret = NETDEV_TX_OK;
#endif
	else
		ret = slsi_tx_transmit_normal(sdev, dev, skb);
	read_unlock(&txbp_priv.vif_lock);

	return ret;
}

int slsi_tx_done(struct slsi_dev *sdev, u32 colour, bool more)
{
	u8 ac = 0;
	struct net_device *dev;
	struct netdev_vif *ndev_vif;
	struct tx_netdev_data *tx_priv = NULL;
	u16 ifnum = SLSI_INVALID_IFNUM;
#ifdef CONFIG_SCSC_WLAN_TRACEPOINT_DEBUG
	u32 fw_return_mbulks =0;
#endif

	rcu_read_lock();
	read_lock(&txbp_priv.vif_lock);
	write_lock(&txbp_priv.cod_lock);
	if (colour)
		txbp_priv.cod--;
	if (!colour && !more) {
		list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
			for (ac = 0 ; ac < AC_CATEGORIES ; ac++) {
				tx_priv->netdev_cod -= tx_priv->ac_completed[ac];
				tx_priv->ac_cod[ac] -= tx_priv->ac_completed[ac];
#ifdef CONFIG_SCSC_WLAN_TRACEPOINT_DEBUG
				fw_return_mbulks += tx_priv->ac_completed[ac];
#endif
				tx_priv->ac_completed[ac] = 0;
			}
		}
#ifdef CONFIG_SCSC_WLAN_TRACEPOINT_DEBUG
		SCSC_TXBP_TRACEPOINT_FW_RETURN(fw_return_mbulks);
#endif
		write_unlock(&txbp_priv.cod_lock);
		list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
			show_cod(tx_priv);
			slsi_txbp_schedule_napi(tx_priv->tx.ndev, tx_priv);
		}
		read_unlock(&txbp_priv.vif_lock);
		rcu_read_unlock();
#if defined(CONFIG_SCSC_PCIE_CHIP) || defined(CONFIG_SCSC_PCIE_REDWOOD_X86)
		scsc_service_tlb_invalidate_all();
#endif
		return 0;
	}
	ifnum = SLSI_MBULK_COLOUR_GET_IFNUM(colour);
	ac = SLSI_MBULK_COLOUR_GET_AC(colour);

	dev = slsi_get_netdev_rcu(sdev, ifnum);
	if (dev) {
		ndev_vif = netdev_priv(dev);
		tx_priv = (struct tx_netdev_data *)ndev_vif->tx_netdev_data;
		if (!tx_priv) {
			SLSI_NET_WARN(dev, "tx_priv Null\n");
			write_unlock(&txbp_priv.cod_lock);
			read_unlock(&txbp_priv.vif_lock);
			rcu_read_unlock();
#if defined(CONFIG_SCSC_PCIE_CHIP) || defined(CONFIG_SCSC_PCIE_REDWOOD_X86)
			scsc_service_tlb_invalidate_all();
#endif
			return 0;
		}
		tx_priv->ac_completed[ac]++;
	} else {
		SLSI_ERR(sdev, "Invalid Dev\n");
		write_unlock(&txbp_priv.cod_lock);
		read_unlock(&txbp_priv.vif_lock);
		rcu_read_unlock();
#if defined(CONFIG_SCSC_PCIE_CHIP) || defined(CONFIG_SCSC_PCIE_REDWOOD_X86)
		scsc_service_tlb_invalidate_all();
#endif
		return -ENODEV;
	}

	if (!more) {
		list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
			for (ac = 0 ; ac < AC_CATEGORIES ; ac++) {
				tx_priv->netdev_cod -= tx_priv->ac_completed[ac];
				tx_priv->ac_cod[ac] -= tx_priv->ac_completed[ac];
#ifdef CONFIG_SCSC_WLAN_TRACEPOINT_DEBUG
				fw_return_mbulks += tx_priv->ac_completed[ac];
#endif
				tx_priv->ac_completed[ac] = 0;
			}
		}
#ifdef CONFIG_SCSC_WLAN_TRACEPOINT_DEBUG
		SCSC_TXBP_TRACEPOINT_FW_RETURN(fw_return_mbulks);
#endif
		write_unlock(&txbp_priv.cod_lock);
		list_for_each_entry(tx_priv, &txbp_priv.vif_list, list) {
			show_cod(tx_priv);
			slsi_txbp_schedule_napi(tx_priv->tx.ndev, tx_priv);
		}
#if defined(CONFIG_SCSC_PCIE_CHIP) || defined(CONFIG_SCSC_PCIE_REDWOOD_X86)
		scsc_service_tlb_invalidate_all();
#endif
	} else {
		write_unlock(&txbp_priv.cod_lock);
	}
	read_unlock(&txbp_priv.vif_lock);
	rcu_read_unlock();

	return 0;
}

__always_inline int slsi_tx_transmit_lower(struct slsi_dev *sdev, struct sk_buff *skb)
{
	struct net_device *dev;
	struct netdev_vif *ndev_vif;
	struct slsi_peer  *peer;
	u16               vif;
	u8                *dest;
	u16 ifnum = SLSI_INVALID_IFNUM;
	/* All MA-UNITDATA.request must be in A-MSDU subframe format.
	 *
	 * The AMSDU frame type is an AMSDU payload ready to be prepended by
	 * an 802.11 frame header by the firmware. The AMSDU subframe header
	 * is identical to an Ethernet header in terms of addressing, so it
	 * is safe to access the destination address through the ethernet
	 * structure.
	 */

	vif = fapi_get_vif(skb);
	dest = eth_hdr(skb)->h_dest;
	ifnum = slsi_get_ifnum_by_vifid(sdev, vif);
	if (ifnum > CONFIG_SCSC_WLAN_MAX_INTERFACES) {
		SLSI_ERR(sdev, "netdev(%d) No longer exists\n", vif);
		kfree_skb(skb);
		return 0;
	}
	rcu_read_lock();
	dev = slsi_get_netdev_rcu(sdev, ifnum);
	if (!dev) {
		SLSI_ERR(sdev, "netdev(%d) No longer exists\n", vif);
		rcu_read_unlock();
		return -EINVAL;
	}

	ndev_vif = netdev_priv(dev);
	rcu_read_unlock();

	if (is_multicast_ether_addr(dest) && ndev_vif->vif_type == FAPI_VIFTYPE_AP) {
		slsi_txbp_enqueue(dev, ndev_vif, skb);
		return NETDEV_TX_OK;
	}

	slsi_spinlock_lock(&ndev_vif->peer_lock);
	peer = slsi_get_peer_from_mac(sdev, dev, dest);
	if (!peer) {
		SLSI_ERR(sdev, "no peer record for " MACSTR ", dropping TX frame\n", MAC2STR(dest));
		slsi_spinlock_unlock(&ndev_vif->peer_lock);
		return -EINVAL;
	}
	slsi_debug_frame(sdev, dev, skb, "TX");

	if ((fapi_get_u16(skb, u.ma_unitdata_req.flow_id) & 0xFF) == (FAPI_PRIORITY_CONTENTION >> 8))
		skb->priority = FAPI_PRIORITY_QOS_UP0;
	else
		skb->priority = fapi_get_u16(skb, u.ma_unitdata_req.flow_id) & 0xFF;

	slsi_txbp_enqueue(dev, ndev_vif, skb);
	slsi_spinlock_unlock(&ndev_vif->peer_lock);

	return NETDEV_TX_OK;
}

#ifdef SCSC_WLAN_PRE_AGGREGATE_AMSDU
static void pre_amsdu_timeout_handler(struct timer_list *timer)
{
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 16, 0))
	struct subframe_list *subframelist = timer_container_of(subframelist, timer, timer);
#else
	struct subframe_list *subframelist = from_timer(subframelist, timer, timer);
#endif

	schedule_work(&subframelist->timeout_work);
}

static struct sk_buff *merge_packets_in_list(struct subframe_list *frame_l)
{
	struct sk_buff *skb, *pos, *next;
	struct msduhdr *mhdr;
	int len, count = 0;

	if (list_empty(&frame_l->list))
		return NULL;

	if (frame_l->count == 1) {
		pos = list_first_entry(&frame_l->list, struct sk_buff, list);
		list_del(&pos->list);
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 15, 0))
		timer_delete(&subframelist.timer);
#else
		del_timer(&subframelist.timer);
#endif
		INIT_LIST_HEAD(&subframelist.list);
		subframelist.len = 0;
		subframelist.count = 0;
		subframelist.first = NULL;
		subframelist.dev = NULL;

		return pos;
	}

	skb = alloc_skb(frame_l->len + 250, GFP_ATOMIC);
	skb_reserve(skb, 250);

	list_for_each_entry_safe(pos, next, &frame_l->list, list) {
		if (frame_l->first == pos) {
			skb->tstamp = pos->tstamp;
			skb->dev = pos->dev;
			memcpy(skb->cb, pos->cb, sizeof(pos->cb));
			skb_dst_copy(skb, pos);
			__skb_ext_copy(skb, pos);
			__nf_copy(skb, pos, false);
			if (!skb_mac_header_was_set(skb))
				skb_reset_mac_header(skb);
		}

		mhdr = msdu_hdr(pos);
		len = MSDU_HLEN + htons(mhdr->len) - LLC_SNAP_HDR_LEN;
		SLSI_DBG4_NODEV("plen %d clen %d\n", pos->len, len);
		skb_put_data(skb, (void *)mhdr, len);
		if ((++count < frame_l->count) && len % 4)
			skb_put_zero(skb, (4 - (len % 4)) & 0x3);

		list_del(&pos->list);
		kfree_skb(pos);
	}

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 15, 0))
	timer_delete(&subframelist.timer);
#else
	del_timer(&subframelist.timer);
#endif
	INIT_LIST_HEAD(&subframelist.list);
	subframelist.len = 0;
	subframelist.count = 0;
	subframelist.first = NULL;
	subframelist.dev = NULL;
	slsi_skb_cb_init(skb);
	slsi_skb_cb_get(skb)->is_amsdu = true;

	return skb;
}

static void pre_amsdu_timeout_work(struct work_struct *work)
{
	struct subframe_list *subframelist = container_of(work, struct frame_list, timeout_work);
	struct sk_buff *skb_merged = NULL;
	struct net_device *dev;
	struct netdev_vif *ndev_vif;
	struct slsi_dev *sdev;

	if (!subframelist || !subframelist->dev) {
		SLSI_INFO_NODEV("subframelist:0x%x dev:0x%x\n", subframelist, subframelist->dev);
		return;
	}

	dev = subframelist->dev;
	ndev_vif = netdev_priv(dev);

	if (!ndev_vif || !ndev_vif->sdev) {
		SLSI_INFO_NODEV("ndev_vif:0x%x sdev:0x%x\n", ndev_vif, ndev_vif->sdev);
		return;
	}

	sdev = ndev_vif->sdev;

	spin_lock_bh(&subframelist->list_lock);
	skb_merged = merge_packets_in_list(subframelist);
	spin_unlock_bh(&subframelist->list_lock);
	if (skb_merged)
		slsi_tx_transmit_normal(sdev, dev, skb_merged);
}

static void init_subframe_list(void)
{
	INIT_LIST_HEAD(&subframelist.list);
	subframelist.len = 0;
	subframelist.count = 0;
	subframelist.first = NULL;
	subframelist.dev = NULL;

	INIT_WORK(&subframelist.timeout_work, pre_amsdu_timeout_work);
	spin_lock_init(&subframelist.list_lock);
	timer_setup(&subframelist.timer, pre_amsdu_timeout_handler, 0);
}

static void deinit_subframe_list(void)
{
	INIT_LIST_HEAD(&subframelist.list);
	subframelist.len = 0;
	subframelist.count = 0;
	subframelist.first = NULL;
	subframelist.dev = NULL;

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 15, 0))
	timer_delete_sync(&subframelist.timer);
#else
	del_timer_sync(&subframelist.timer);
#endif
	cancel_work_sync(&subframelist.timeout_work);
}

static void aggregate_list_prepare(const struct list_head *head, const struct sk_buff *skb)
{
	struct sk_buff *pos, *next;
	struct msduhdr *mhdr, *mhdr1;

	mhdr = msdu_hdr(skb);

	spin_lock_bh(&subframelist.list_lock);

	list_for_each_entry_safe(pos, next, head, list) {
		unsigned long diffs;

		mhdr1 = msdu_hdr(pos);
		diffs = (unsigned long)pos->dev ^ (unsigned long)skb->dev;
		diffs |= compare_ether_addr(mhdr1->h_dest, mhdr->h_dest) |
			 compare_ether_addr(mhdr1->h_source, mhdr->h_source);

		NAPI_GRO_CB(skb)->same_flow = !diffs;
		NAPI_GRO_CB(skb)->flush = (skb->len > 700);
	}

	spin_unlock_bh(&subframelist.list_lock);
}

static int aggregate_amsdu_packets(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	struct sk_buff *skb_merged = NULL;
	struct msduhdr *mhdr = msdu_hdr(skb);
	struct slsi_peer *peer;
	int len;
	int proto;
	int more;

	proto = htons(mhdr->type);
	if (proto == ETH_P_ARP)
		return -EINVAL;

	peer = slsi_get_peer_from_mac(sdev, dev, mhdr->h_dest);

	if (!peer || !peer->support_amsdu)
		return -EINVAL;

	len = MSDU_HLEN + htons(mhdr->len) - LLC_SNAP_HDR_LEN;

#if (KERNEL_VERSION(5, 2, 0) <= LINUX_VERSION_CODE)
	more = netdev_xmit_more();
#else
	more = skb->xmit_more;
#endif
	SLSI_DBG3(sdev, SLSI_TX, "more =%d\n", more);
	aggregate_list_prepare(&subframelist.list, skb);

	spin_lock_bh(&subframelist.list_lock);
	if (list_empty(&subframelist.list)) {
		list_add_tail(&skb->list, &subframelist.list);
		subframelist.len += len;
		subframelist.count++;
		subframelist.first = skb;
		subframelist.dev = dev;
		mod_timer(&subframelist.timer, jiffies + msecs_to_jiffies(aggregation_timeout));
	} else {
		if (!NAPI_GRO_CB(skb)->same_flow || NAPI_GRO_CB(skb)->flush)
			skb_merged = merge_packets_in_list(&subframelist);
		else if (subframelist.len + len > 1448 || subframelist.count >= 3)
			skb_merged = merge_packets_in_list(&subframelist);

		if (list_empty(&subframelist.list)) {
			subframelist.first = skb;
			subframelist.dev = dev;
			mod_timer(&subframelist.timer, jiffies + msecs_to_jiffies(aggregation_timeout));
		}

		list_add_tail(&skb->list, &subframelist.list);
		subframelist.len += len;
		subframelist.count++;
	}
	spin_unlock_bh(&subframelist.list_lock);

	if (skb_merged)
		slsi_tx_transmit_normal(sdev, dev, skb_merged);

	return NETDEV_TX_OK;
}
#endif

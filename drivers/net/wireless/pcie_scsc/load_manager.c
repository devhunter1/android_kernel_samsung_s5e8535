// SPDX-License-Identifier: GPL-2.0
/******************************************************************************
 *
 * Copyright (c) 2014 - 2023 Samsung Electronics Co., Ltd. All rights reserved
 *
 *****************************************************************************/

#include "load_manager.h"
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 15, 0))
#include <net/gro.h>
#endif
#include "traffic_monitor.h"
#include "debug.h"
#include "mgt.h"
#include "netif.h"
#if IS_ENABLED(CONFIG_SCSC_WLAN_RX_NAPI_GRO)
#include "sap_ma.h"
#endif
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
#include "slsi_cpuhp_monitor.h"
#endif
#ifdef CONFIG_SCSC_WLAN_TX_API_V2
#include "txbp_v2.h"
#else
#include "txbp.h"
#endif

#define MBPS ((1000 * 1000) / 8)
static void slsi_lbm_traffic_mon_irq_affinity_cb(void *client_ctx, u32 state, u32 tput_tx, u32 tput_rx);
static void slsi_lbm_traffic_mon_rps_affinity_cb(void *client_ctx, u32 state, u32 tput_tx, u32 tput_rx);
#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
static void slsi_lbm_traffic_mon_netif_napi_cb(void *client_ctx, u32 state, u32 tput_tx, u32 tput_rx);
#endif

static int slsi_lbm_rps_map_set(struct net_device *dev, char *buf, size_t len);
static int slsi_lbm_napi_poll(struct napi_struct *napi, int budget);
static int slsi_lbm_threaded_napi_poll(struct napi_struct *napi, int budget);
static void slsi_napi_del(struct bh_struct *bh);
static void slsi_napi_add(struct net_device *dev, struct napi_struct *napi_ins,
					      int (*poll)(struct napi_struct *, int), int idx);
static void slsi_napi_enable(struct bh_struct *bh);
static void slsi_napi_disable(struct bh_struct *bh);
static void trigger_napi(void *data);

static struct load_manager load_man;

#define TH_MID 0
#define TH_HIGH 1
static uint napi_cpu[NAPI_NUM_MAX][TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE];
module_param_array_named(napi0_cpu, napi_cpu[0], uint, NULL, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(napi0_cpu, "NAPI0 cpu for each state");
module_param_array_named(napi1_cpu, napi_cpu[1], uint, NULL, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(napi1_cpu, "NAPI1 cpu for each state");
module_param_array_named(napi2_cpu, napi_cpu[2], uint, NULL, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(napi2_cpu, "NAPI2 cpu for each state");

#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
static struct cpu_cluster_info *cl_info;
#else
static char *rps_ptr[TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE];
#endif

char map_buf[TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE][RPS_MAP_LEN];
static char *rps_map[] = {map_buf[0], map_buf[1], map_buf[2], map_buf[3]};
module_param_array_named(rps_map, rps_map, charp, NULL, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(rps_map, "RPS cpu map for each state");

#if (defined(CONFIG_SOC_S5E8855) || defined(CONFIG_SOC_S5E8865))
static uint rps_threshold_in_mbps[2] = {30, 50};
module_param_array(rps_threshold_in_mbps, uint, NULL, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(rps_threshold_in_mbps, "Threshold of RPS");

static uint napi_threshold_in_mbps[2] = {30, 50};
module_param_array(napi_threshold_in_mbps, uint, NULL, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(napi_threshold_in_mbps, "Threshold of NAPI");
#elif defined(CONFIG_SCSC_PCIE_REDWOOD_X86)
static uint rps_threshold_in_mbps[2] = {30, 50};;
module_param_array(rps_threshold_in_mbps, uint, NULL, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(rps_threshold_in_mbps, "Threshold of RPS");

static uint napi_threshold_in_mbps[2] = {0, 150};
module_param_array(napi_threshold_in_mbps, uint, NULL, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(napi_threshold_in_mbps, "Threshold of NAPI");
#else
static uint rps_threshold_in_mbps[2];
module_param_array(rps_threshold_in_mbps, uint, NULL, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(rps_threshold_in_mbps, "Threshold of RPS");

static uint napi_threshold_in_mbps[2];
module_param_array(napi_threshold_in_mbps, uint, NULL, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(napi_threshold_in_mbps, "Threshold of NAPI");
#endif

static bool set_property_disable;
module_param(set_property_disable, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(set_property_disable, "disable set property for debug");

#if (defined(CONFIG_SOC_S5E8855) || defined(CONFIG_SOC_S5E8865))
static uint saturation_trigger_threshold = 15;
#else
static uint saturation_trigger_threshold = 50;
#endif
module_param(saturation_trigger_threshold, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(saturation_trigger_threshold, "Saturation threshold trigger count to switch to override mode");

static uint saturation_trigger_threshold_rfb = 9;
module_param(saturation_trigger_threshold_rfb, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(saturation_trigger_threshold_rfb, "Saturation threshold rfb trigger count to switch to override mode");

static uint threaded_napi_cpus_default = 0xFFFFFFFF;
module_param(threaded_napi_cpus_default, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(threaded_napi_cpus_default, "default threaded napi cpus");

static uint threaded_napi_cpus_high = 0x000001FF;
module_param(threaded_napi_cpus_high, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(threaded_napi_cpus_high, "high threaded napi cpus");

#if defined(CONFIG_SLSI_TRAFFIC_MON_FOR_NAN)
void slsi_set_saturation_trigger_threshold(uint val)
{
	saturation_trigger_threshold = val;
}

uint slsi_get_saturation_trigger_threshold(void)
{
	return saturation_trigger_threshold;
}
#endif

#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
int slsi_find_proper_cpu(struct slsi_dev *sdev, struct bh_struct *bh, int state, enum napi_idx idx, int cl_idx, cpumask_t *except_cpus)
{
	cpumask_t cpu_online, cpu_available;
	int proper_cpu;
	int i;
	int cl, cpu_cnt, cpu;

	if (!load_man.cpu_avail || !cl_info || cl_idx < 0) {
		SLSI_ERR_NODEV("failed to allocate for cpu_avail or cl_info (%d)\n", cl_idx);
		goto end_with_low_state;
	}

	cpumask_clear(&cpu_online);
	cpumask_clear(&cpu_available);

	slsi_for_each_cluster_cpu_all(cl, cpu_cnt, cpu, sdev->cluster_num) {
		if (load_man.cpu_avail[cpu])
			cpumask_set_cpu(cpu, &cpu_available);
	}

	for_each_cpu(i, cpu_online_mask) {
		cpumask_set_cpu(i, &cpu_online);
	}
	SLSI_DBG3_NODEV(SLSI_LBM, "CPU %*pbl(%*pbl) are online\n", cpumask_pr_args(&cpu_online),
			cpumask_pr_args(&cpu_available));

	/* Search in the cluster */
	slsi_for_each_cpu(cl_idx, cpu_cnt, cpu) {
		if (cpumask_test_cpu(cpu, except_cpus))
			continue;

		if (bh && idx != NP_TX_0)
			bh->cpu_affinity->cpu[state] = cpu;
		return cpu;
	}

	proper_cpu = cpu;

	/* There is no available cpu in the cluster */
	while (proper_cpu < cpumask_last(cpu_possible_mask)) {
		/* cpu is available */
		if (load_man.cpu_avail[proper_cpu]) {
			if (bh && idx != NP_TX_0)
				bh->cpu_affinity->cpu[state] = proper_cpu;
			return proper_cpu;
		}
		proper_cpu++;
	}

end_with_low_state:
	/* if there is no available cpu, use the cpu for low state */
	if (bh && idx != NP_TX_0)
		bh->cpu_affinity->cpu[state] = napi_cpu[idx][TRAFFIC_MON_CLIENT_STATE_LOW];
	return napi_cpu[idx][TRAFFIC_MON_CLIENT_STATE_LOW];
}

int slsi_lbm_set_property(struct slsi_dev *sdev)
{
	struct scsc_service *service;
	int i, j, cpu, cluster, ret;
	cpumask_t except_cpus;

	if (!sdev || !sdev->service) {
		SLSI_ERR_NODEV("sdev or service is null\n");
		return -EINVAL;
	}
	service = sdev->service;

	cpumask_clear(&except_cpus);

	/* This function is called when Wi-Fi on.
	 * To customize the property values for debug, disable reset values
	 */
	if (set_property_disable)
		return 0;

	/* Set RPS table */
	for (i = 0; i < TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE; i++) {
		if (i < TRAFFIC_MON_CLIENT_STATE_HIGH)
			memcpy(rps_map[i], RPS_MAP_LOW, RPS_MAP_LEN);
		else
			memcpy(rps_map[i], RPS_MAP_HIGH, RPS_MAP_LEN);
	}

	/* Set napi cpu info */
	for (i = 0; i < NAPI_NUM_MAX; i++) {
		for (j = 0 ; j < TRAFFIC_MON_CLIENT_STATE_HIGH ; j++)
			napi_cpu[i][j] = slsi_find_proper_cpu(sdev, NULL, 0, i, 0, &except_cpus);

		for (j = TRAFFIC_MON_CLIENT_STATE_HIGH ; j < TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE ; j++) {
#ifdef CONFIG_SCSC_WLAN_MULTIPLE_CLUSTER
			cluster = (i < NP_TX_0) ? (sdev->cluster_num - 1) : 2;
#else
#if defined(CONFIG_SOC_S5E8855) || defined(CONFIG_SOC_S5E8865)
			cluster = (i < NP_TX_0) ? 1 : 2;
#else
			cluster = (i < NP_TX_0) ? (sdev->cluster_num - 1) : 1;
#endif
#endif
			cpu = slsi_find_proper_cpu(sdev, NULL, 0, i, cluster, &except_cpus);
#if defined(CONFIG_SOC_S5E8855) || defined(CONFIG_SOC_S5E8865)
			if (cpu_online(cpu))
				napi_cpu[i][j] = cpu;
			else
				napi_cpu[i][j] = 0;
#else
			if (i == NP_TX_0 && cpu_online(cpu + 1))
				napi_cpu[i][j] = cpu + 1;
			else
				napi_cpu[i][j] = cpu;
#endif
		}
	}

	if (!(napi_threshold_in_mbps[0] | napi_threshold_in_mbps[1])) {
		ret = scsc_mx_service_property_read_u32(service, "threshold_table_napi", napi_threshold_in_mbps, 2);

		if (ret) {
			napi_threshold_in_mbps[TH_MID] = 0;
			napi_threshold_in_mbps[TH_HIGH] = 0;
		}
	}

	if (!(rps_threshold_in_mbps[0] | rps_threshold_in_mbps[1])) {
		ret = scsc_mx_service_property_read_u32(service, "threshold_table_rps", rps_threshold_in_mbps, 2);

		if (ret) {
			rps_threshold_in_mbps[TH_MID] = 0;
			rps_threshold_in_mbps[TH_HIGH] = 0;
		}
	}

	for (i = 0; i < NAPI_NUM_MAX; i++) {
		for (j = 0 ; j < TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE ; j++) {
			SLSI_INFO_NODEV("napi_cpu[%d][%d]: %d\n", i, j, napi_cpu[i][j]);
		}

		for (j = 0 ; j < TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE ; j++)
			SLSI_INFO_NODEV("rps_map[%d]: %s\n", j, rps_map[j]);
	}
	return 0;
}
#else
int slsi_lbm_set_property(struct slsi_dev *sdev)
{
	struct scsc_service *service;
	int i, j, ret;

	if (!sdev || !sdev->service) {
		SLSI_ERR_NODEV("sdev or service is null\n");
		return -EINVAL;
	}
	service = sdev->service;

	/* This function is called when Wi-Fi on.
	 * To customize the property values for debug, disable reset values
	 */
	if (set_property_disable)
		return 0;

	ret = scsc_mx_service_property_read_string(service, "cpu_table_rps", (char **)rps_ptr, 4);
	if (ret <= 0) {
		for (i = 0; i < TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE; i++)
			memcpy(rps_map[i], "000", RPS_MAP_LEN);
	} else {
		for (i = 0; i < TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE; i++)
			memcpy(rps_map[i], rps_ptr[i], RPS_MAP_LEN);
	}

	ret = scsc_mx_service_property_read_u32(service, "cpu_table_napi", (unsigned int *)napi_cpu, 12);
	if (ret) {
		for (i = 0; i < NAPI_NUM_MAX; i++)
			for (j = 0; j < TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE; j++)
				napi_cpu[i][j] = 0;
	}

	if (!(napi_threshold_in_mbps[0] | napi_threshold_in_mbps[1])) {
		ret = scsc_mx_service_property_read_u32(service, "threshold_table_napi", napi_threshold_in_mbps, 2);
		if (ret) {
			napi_threshold_in_mbps[TH_MID] = 0;
			napi_threshold_in_mbps[TH_HIGH] = 0;
		}
	}

	ret = scsc_mx_service_property_read_u32(service, "threshold_table_rps", rps_threshold_in_mbps, 2);
	if (ret) {
		rps_threshold_in_mbps[TH_MID] = 0;
		rps_threshold_in_mbps[TH_HIGH] = 0;
	}

	return 0;
}
#endif

#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
void push_netif_napi_event(struct net_device *dev, u32 state, enum netif_napi_reason reason)
{
	struct ctrl_event *event;

	event = kmalloc(sizeof(*event), GFP_ATOMIC);
	if (!event) {
		SLSI_NET_ERR(dev, "netif NAPI event cannot be allocated: state %u\n", state);
		return;
	}

	/* If state < TRAFFIC_MON_CLIENT_STATE_LOW, event is triggered by LATENCY_CRT_DATA ioctl command */
	if (reason == NETIF_NAPI_REASON_LATENCY)
		SLSI_NET_DBG3(dev, SLSI_LBM, "PUSH netif NAPI event Latency mode %u\n", state);
	else
		SLSI_NET_DBG3(dev, SLSI_LBM, "PUSH netif NAPI event tput state %u\n", state);
	event->type = NAPI_T;
	event->event.napi.dev = dev;
	event->event.napi.state = state;
	event->event.napi.reason = reason;
	spin_lock_bh(&load_man.ctrl_event_list_lock);
	list_add_tail(&event->list, &load_man.ctrl_event_list);
	spin_unlock_bh(&load_man.ctrl_event_list_lock);
	schedule_work(&load_man.lbm_ctrl_work);
}
#endif

static void slsi_napi_del(struct bh_struct *bh)
{
	int cpu;
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	int cl, cpu_cnt;
#endif
	struct slsi_dev *sdev = bh->sdev;

	mutex_lock(&load_man.napi_mutex);
	if (bh->type == THNP_T) {
		netif_napi_del(&bh->bh_priv.napi.napi_instance);
	} else {
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
		slsi_for_each_cluster_cpu_all(cl, cpu_cnt, cpu, sdev->cluster_num)
#else
		for (cpu = 0; cpu < sdev->cpu_num; cpu++)
#endif
			netif_napi_del(&bh->bh_priv.napi.cpu_info[cpu].napi_instance);
	}
	mutex_unlock(&load_man.napi_mutex);
}

static void slsi_napi_add(struct net_device *dev, struct napi_struct *napi_ins,
						  int (*poll)(struct napi_struct *, int), int idx)
{
	mutex_lock(&load_man.napi_mutex);
#if (KERNEL_VERSION(6, 1, 0) <= LINUX_VERSION_CODE)
	if (idx < NP_TX_0)
		netif_napi_add(dev, napi_ins, poll);
	else
		netif_napi_add_tx(dev, napi_ins, poll);
#else
	if (idx < NP_TX_0)
		netif_napi_add(dev, napi_ins, poll, NAPI_POLL_WEIGHT);
	else
		netif_tx_napi_add(dev, napi_ins, poll, NAPI_POLL_WEIGHT);
#endif
	mutex_unlock(&load_man.napi_mutex);

}

static void slsi_napi_enable(struct bh_struct *bh)
{
	int cpu;
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	int cl, cpu_cnt;
#endif
	struct slsi_dev *sdev = bh->sdev;

	if (bh->type == THNP_T) {
		napi_enable(&bh->bh_priv.napi.napi_instance);
	} else {
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
		slsi_for_each_cluster_cpu_all(cl, cpu_cnt, cpu, sdev->cluster_num)
#else
		for (cpu = 0; cpu < sdev->cpu_num; cpu++)
#endif
			napi_enable(&bh->bh_priv.napi.cpu_info[cpu].napi_instance);
	}
}

static void slsi_napi_disable(struct bh_struct *bh)
{
	int cpu;
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	int cl, cpu_cnt;
#endif
	struct slsi_dev *sdev = bh->sdev;

	if (bh->type == THNP_T) {
		napi_disable(&bh->bh_priv.napi.napi_instance);
	} else {
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
		slsi_for_each_cluster_cpu_all(cl, cpu_cnt, cpu, sdev->cluster_num)
#else
		for (cpu = 0; cpu < sdev->cpu_num; cpu++)
#endif
			napi_disable(&bh->bh_priv.napi.cpu_info[cpu].napi_instance);
	}
}

static void push_rps_event(struct net_device *dev, u32 state)
{
	struct ctrl_event *event;

	event = kmalloc(sizeof(*event), GFP_ATOMIC);
	if (!event) {
		SLSI_NET_ERR(dev, "RPS event cannot be allocated: state %u\n", state);
		return;
	}
	SLSI_NET_DBG3(dev, SLSI_LBM, "PUSH RPS event state %u\n", state);
	event->type = RPS_T;
	event->event.rps.dev = dev;
	event->event.rps.state = state;
	spin_lock_bh(&load_man.ctrl_event_list_lock);
	list_add_tail(&event->list, &load_man.ctrl_event_list);
	spin_unlock_bh(&load_man.ctrl_event_list_lock);
	schedule_work(&load_man.lbm_ctrl_work);
}

static void push_cpu_affinity_event(struct bh_struct *bh, u32 state)
{
	struct ctrl_event *event;

	event = kmalloc(sizeof(*event), GFP_ATOMIC);
	if (!event) {
		SLSI_ERR_NODEV("CPU affinity event cannot be allocated: state %u\n", state);
		return;
	}
	SLSI_DBG3_NODEV(SLSI_LBM, "PUSH affinity event state %u\n", state);
	event->type = CPU_AFFINITY_T;
	event->event.cpu_affinity.bh = bh;
	event->event.cpu_affinity.state = state;
	spin_lock_bh(&load_man.ctrl_event_list_lock);
	list_add_tail(&event->list, &load_man.ctrl_event_list);
	spin_unlock_bh(&load_man.ctrl_event_list_lock);
	schedule_work(&load_man.lbm_ctrl_work);
}

static int slsi_netdev_napi_affinity_set(struct napi_struct *napi, u32 cpus)
{
#if (KERNEL_VERSION(5, 12, 0) > LINUX_VERSION_CODE)
	struct task_struct *task = NULL;
#else
	struct task_struct *task = napi->thread;
#endif
	cpumask_var_t mask;
	int cpu;
	int ret = -ENOMEM;

	if (!task) {
		SLSI_ERR_NODEV("NAPI thread is null\n");
		return -EINVAL;
	}

	if (!alloc_cpumask_var(&mask, GFP_KERNEL))
		return ret;

	cpumask_clear(mask);

	for_each_possible_cpu(cpu) {
		if (cpus & (1U << cpu))
			cpumask_set_cpu(cpu, mask);
	}

	ret = set_cpus_allowed_ptr(task, mask);

	free_cpumask_var(mask);
	return ret;
}

static void lbm_ctrl_work_func(struct work_struct *data)
{
	struct ctrl_event *event;

	while (1) {
		spin_lock_bh(&load_man.ctrl_event_list_lock);
		if (list_empty(&load_man.ctrl_event_list)) {
			spin_unlock_bh(&load_man.ctrl_event_list_lock);
			break;
		}

		event = list_first_entry(&load_man.ctrl_event_list, struct ctrl_event, list);
		list_del(&event->list);
		spin_unlock_bh(&load_man.ctrl_event_list_lock);

		switch (event->type) {
#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
		case NAPI_T:
		{
			struct net_device *dev = event->event.napi.dev;
			struct netdev_vif *ndev_vif = netdev_priv(event->event.napi.dev);
			u32 state = event->event.napi.state;
			enum netif_napi_reason reason = event->event.napi.reason;

			SLSI_DBG3_NODEV(SLSI_LBM, "POP netif NAPI event reason %d, state %u\n", reason, state);
			/* 1. netif NAPI disabled if 'LATENCY_CRT_DATA' is set to a value greater than 0.
			 * 2. netif NAPI disabled if throughput is low.
			 */
#ifdef CONFIG_SCSC_WLAN_RX_NAPI_GRO
			spin_lock_bh(&ndev_vif->gro_lock);
#endif
			write_lock_bh(&ndev_vif->netif_napi_lock);
			if (reason == NETIF_NAPI_REASON_LATENCY) {
				if (state)
					SLSI_NET_INFO(dev, "netif NAPI disabled(latency mode: %d)\n", state);
				else
					SLSI_NET_INFO(dev, "netif NAPI enabled(latency mode: %d)\n", state);
				ndev_vif->use_netif_napi = !state;
			} else {
				if (state == TRAFFIC_MON_CLIENT_STATE_LOW)
					SLSI_NET_INFO(dev, "netif NAPI disabled(tput state: %d)\n", state);
				else
					SLSI_NET_INFO(dev, "netif NAPI enabled(tput state: %d)\n", state);
				ndev_vif->use_netif_napi = state;
			}
#ifdef CONFIG_SCSC_WLAN_RX_NAPI_GRO
			/* NAPI gro list should be flushed before switching NAPI instance */
			if (ndev_vif->gro_enabled == SLSI_GRO_ENABLED && !ndev_vif->use_netif_napi)
				napi_gro_flush(&ndev_vif->rx_data_napi, false);
#endif
			write_unlock_bh(&ndev_vif->netif_napi_lock);
#ifdef CONFIG_SCSC_WLAN_RX_NAPI_GRO
			spin_unlock_bh(&ndev_vif->gro_lock);
#endif
		}
		break;
#endif
		case RPS_T:
		{
			struct net_device *dev = event->event.rps.dev;
			struct netdev_vif *ndev_vif = netdev_priv(event->event.rps.dev);
			char *target_rps;

			if (!ndev_vif->rps)
				break;

			target_rps = ndev_vif->rps->rps[event->event.rps.state];

			SLSI_DBG3_NODEV(SLSI_LBM, "POP RPS event state %u(%s)\n", event->event.rps.state, target_rps);
			slsi_lbm_rps_map_set(dev, target_rps, strlen(target_rps));

#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
			/* Bind threaded NAPI to selected cpus */
			if (event->event.rps.state == TRAFFIC_MON_CLIENT_STATE_LOW) {
				if (!slsi_netdev_napi_affinity_set(&ndev_vif->rx_data_napi, threaded_napi_cpus_default))
					SLSI_NET_INFO(dev, "Low tput: threaded napi binded to all cpus:%x\n",
						      threaded_napi_cpus_default);
			} else {
				if (!slsi_netdev_napi_affinity_set(&ndev_vif->rx_data_napi, threaded_napi_cpus_high))
					SLSI_NET_INFO(dev, "High tput: threaded napi binded to performance cpus:%x\n",
						      threaded_napi_cpus_high);
			}
#endif
		}
		break;
		case CPU_AFFINITY_T:
		{
			struct bh_struct *bh, *bh_node, *tmp;
			struct slsi_dev *sdev = load_man.sdev;
			bool skip = true;

			SLSI_MUTEX_LOCK(sdev->start_stop_mutex);
			if (sdev->device_state != SLSI_DEVICE_STATE_STARTED) {
				SLSI_MUTEX_UNLOCK(sdev->start_stop_mutex);
				break;
			}

			bh = event->event.cpu_affinity.bh;

			mutex_lock(&sdev->hip.hip_mutex);
			read_lock_bh(&load_man.bh_list_lock);
			list_for_each_entry_safe(bh_node, tmp, &load_man.bh_list, list) {
				if (bh == bh_node) {
					skip = false;
					break;
				}
			}

			if (skip || !sdev->service) {
				read_unlock_bh(&load_man.bh_list_lock);
				mutex_unlock(&sdev->hip.hip_mutex);
				SLSI_MUTEX_UNLOCK(sdev->start_stop_mutex);
				break;
			}

			if (bh->cpu_affinity) {
#if defined(CONFIG_SCSC_QOS)
				struct scsc_service *service;

				/**
				 * In case where irq affinity set is failed,
				 * we allow that IRQ and napi are scheduled in different core.
				 */
				int target_cpu = bh->cpu_affinity->cpu[event->event.cpu_affinity.state];

				bh->cpu_affinity->curr_cpu = target_cpu;

				SLSI_DBG3_NODEV(SLSI_LBM, "POP affinity event state %u(%d)\n",
						event->event.cpu_affinity.state, target_cpu);

				if (bh->type == THNP_T) {
					read_unlock_bh(&load_man.bh_list_lock);
					/* Bind threaded NAPI to selected cpus */
					if (event->event.cpu_affinity.state == TRAFFIC_MON_CLIENT_STATE_LOW) {
						if (!slsi_netdev_napi_affinity_set(&bh->bh_priv.napi.napi_instance, threaded_napi_cpus_default)) {
							SLSI_INFO_NODEV("irq low tput: threaded napi bind to all cpus:%x\n",
											threaded_napi_cpus_default);
						}
					} else {
						if (!slsi_netdev_napi_affinity_set(&bh->bh_priv.napi.napi_instance, threaded_napi_cpus_high)) {
							SLSI_INFO_NODEV("irq high tput: threaded napi bind to performance cpus:%x\n",
										  threaded_napi_cpus_high);
						}
					}
					mutex_unlock(&sdev->hip.hip_mutex);
					SLSI_MUTEX_UNLOCK(sdev->start_stop_mutex);
					break;
				}

				if (bh->cpu_affinity->idx == NP_TX_0) {
					read_unlock_bh(&load_man.bh_list_lock);
					mutex_unlock(&sdev->hip.hip_mutex);
					SLSI_MUTEX_UNLOCK(sdev->start_stop_mutex);
					break;
				}
				read_unlock_bh(&load_man.bh_list_lock);
				service = sdev->service;
#if defined(CONFIG_SCSC_PCIE_CHIP)
				/* MSI affinity is not supported (yet), msi argument will be ignored */
				if (scsc_service_set_affinity_cpu(service, 0, target_cpu) != 0)
#else
				if (scsc_service_set_affinity_cpu(service, target_cpu) != 0)
#endif
					SLSI_ERR_NODEV("failed to change IRQ affinity (CPU%d)\n", target_cpu);
				read_lock_bh(&load_man.bh_list_lock);
#endif
			}
			read_unlock_bh(&load_man.bh_list_lock);
			mutex_unlock(&sdev->hip.hip_mutex);
			SLSI_MUTEX_UNLOCK(sdev->start_stop_mutex);
		}
		break;
		}
		kfree(event);
	}
}

void slsi_lbm_init(struct slsi_dev *sdev)
{
	int cpu;
	cpumask_t cpu_available;
	load_man.sdev = sdev;

	sdev->cpu_num = num_possible_cpus();
	if (!sdev->cpu_num)
		SLSI_ERR_NODEV("There is no available cpu\n");

#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	if (slsi_lbm_set_cpu(sdev) < 0)
		sdev->cpu_num = 0;
#endif
	load_man.cpu_avail = kzalloc(cpumask_last(cpu_possible_mask) + 1, GFP_KERNEL);
	if (load_man.cpu_avail) {
		cpumask_clear(&cpu_available);
		for_each_cpu_and(cpu, cpu_possible_mask, cpu_online_mask) {
			load_man.cpu_avail[cpu] = true;
			cpumask_set_cpu(cpu, &cpu_available);
		}
	} else {
		SLSI_ERR_NODEV("No memory for cpu_avail\n");
	}

	SLSI_DBG3(sdev, SLSI_LBM, "CPU %*pbl is avail\n", cpumask_pr_args(&cpu_available));
	SLSI_INFO(sdev, "Init load balance manager\n");

	rwlock_init(&load_man.bh_list_lock);
	INIT_LIST_HEAD(&load_man.bh_list);
	INIT_LIST_HEAD(&load_man.ctrl_event_list);

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 14, 0))
	load_man.napi_netdev= alloc_netdev_dummy(0);
	load_man.threaded_napi_netdev = alloc_netdev_dummy(0);
	if (!load_man.napi_netdev || !load_man.threaded_napi_netdev) {
		SLSI_ERR_NODEV("failed in alloc net_device\n");
		return;
	}
#else
	load_man.napi_netdev = kmalloc(sizeof(struct net_device), GFP_KERNEL);
	load_man.threaded_napi_netdev = kmalloc(sizeof(struct net_device), GFP_KERNEL);
	if (!load_man.napi_netdev || !load_man.threaded_napi_netdev) {
		SLSI_ERR_NODEV("failed in alloc net_device\n");
		return;
	}
	init_dummy_netdev(load_man.napi_netdev);
	init_dummy_netdev(load_man.threaded_napi_netdev);
#endif

#if KERNEL_VERSION(5, 12, 0) <= LINUX_VERSION_CODE
	dev_set_threaded(load_man.threaded_napi_netdev, true);
#endif
	spin_lock_init(&load_man.ctrl_event_list_lock);
	INIT_WORK(&load_man.lbm_ctrl_work, lbm_ctrl_work_func);
	mutex_init(&load_man.napi_mutex);
}

void slsi_lbm_deinit(struct slsi_dev *sdev)
{
	struct list_head *pos, *n;
	struct bh_struct *tmp;

#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	slsi_cpuhp_monitor_unregister_callback(load_man.cpuhp_node);
	kfree(cl_info);
	kfree(sdev->cpu_cluster_map);
	cl_info = NULL;
	sdev->cpu_cluster_map = NULL;
#endif

	SLSI_INFO(sdev, "Deinit load balance manager\n");
	cancel_work_sync(&load_man.lbm_ctrl_work);

	/* release all heads in list, hp_cpu init */
	list_for_each_safe(pos, n, &load_man.bh_list) {
		tmp = list_entry(pos, struct bh_struct, list);
		slsi_lbm_unregister_bh(tmp);
	}
	kfree(load_man.cpu_avail);
	load_man.cpu_avail = NULL;
#if (defined(CONFIG_SCSC_PCIE_REDWOOD_X86) && LINUX_VERSION_CODE >= KERNEL_VERSION(6, 14, 0))
	free_netdev(load_man.napi_netdev);
	free_netdev(load_man.threaded_napi_netdev);
#else
	kfree(load_man.napi_netdev);
	kfree(load_man.threaded_napi_netdev);
#endif
}

#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
int slsi_lbm_set_cpu(struct slsi_dev *sdev)
{
	cpumask_t cluster_mask;
	int cluster_id = 0;
	int cpu_first = -1, cpu_num = 0;
	int core_idx, related_idx;
	struct cpufreq_policy *cpucl;

	if (!sdev->cpu_num)
		return -ENOMEM;

	cl_info = kcalloc(sdev->cpu_num, sizeof(*cl_info), GFP_KERNEL);
	if (!cl_info) {
		SLSI_ERR_NODEV("No memory for cl_info\n");
		return -ENOMEM;
	}

	sdev->cpu_cluster_map = kcalloc(sdev->cpu_num, sizeof(*sdev->cpu_cluster_map), GFP_KERNEL);
	if (!sdev->cpu_cluster_map) {
		SLSI_ERR_NODEV("No memory for cpu_cluster_map\n");
		kfree(cl_info);
		cl_info = NULL;
		return -ENOMEM;
	}

	cpumask_clear(&cluster_mask);

	for_each_online_cpu(core_idx) {
		if (cpumask_test_cpu(core_idx, &cluster_mask)) {
			continue;
		}

		/* Get CPU cluster information */
		cpucl = cpufreq_cpu_get(core_idx);
		if (!cpucl) {
			SLSI_ERR_NODEV("Cpufreq policy not found for CPU(%d)\n", core_idx);
			continue;
		}

		cpu_first = -1;
		cpu_num = 0;

		/* Set cluster info */
		for_each_cpu(related_idx, cpucl->related_cpus) {
			if (cpu_first == -1) {
				cpu_first = related_idx;
			}
			cpu_num++;
			sdev->cpu_cluster_map[related_idx] = cluster_id;
			cpumask_set_cpu(related_idx, &cluster_mask);
		}

		if (cpu_first > -1) {
			cl_info[cluster_id].first_cpu = cpu_first;
			cl_info[cluster_id].cpu_num = cpu_num;
			cluster_id++;
		}

		cpufreq_cpu_put(cpucl);
	}

	sdev->cluster_num = cluster_id;

	load_man.cpuhp_node =
		slsi_cpuhp_monitor_register_callback(slsi_lbm_cpuhp_online_cb, slsi_lbm_cpuhp_offline_cb, sdev);

	return 0;
}
#endif

int slsi_lbm_netdev_activate(struct slsi_dev *sdev, struct net_device *dev)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);

	if (ndev_vif->vif_type == FAPI_VIFTYPE_PRECONNECT)
		return 0;

	SLSI_NET_DBG3(dev, SLSI_LBM, "iface%d is activated\n", ndev_vif->ifnum);
	if (!(SLSI_IS_VIF_INDEX_P2P(ndev_vif) || SLSI_IS_VIF_INDEX_NAN(ndev_vif)) &&
	    (rps_threshold_in_mbps[TH_MID] || rps_threshold_in_mbps[TH_HIGH])) {
		if (!ndev_vif->rps)
			ndev_vif->rps = slsi_lbm_register_rps_control(dev, rps_threshold_in_mbps[TH_MID],
								      rps_threshold_in_mbps[TH_HIGH]);
	} else {
		slsi_lbm_rps_map_set(dev, rps_map[TRAFFIC_MON_CLIENT_STATE_LOW], RPS_MAP_LEN);
	}

#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
	/* For netif napi enable/disable according to throughput */
	ndev_vif->napi_info = slsi_lbm_register_netif_napi_control(dev);
#endif
	return 0;
}

int slsi_lbm_netdev_deactivate(struct slsi_dev *sdev, struct net_device *dev, struct netdev_vif *ndev_vif)
{

	SLSI_NET_DBG3(dev, SLSI_LBM, "iface%d is deactivated\n", ndev_vif->ifnum);

	if (ndev_vif->rps)
		slsi_lbm_unregister_rps_control(dev);
	else /*Set 00 to release */
		slsi_lbm_rps_map_set(dev, rps_map[TRAFFIC_MON_CLIENT_STATE_LOW], RPS_MAP_LEN);

#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
	if (ndev_vif->napi_info) {
		SLSI_INFO_NODEV("Unregister netif NAPI control\n");
		slsi_lbm_unregister_netif_napi_control(dev);
	}
#endif
	return 0;
}

struct bh_struct *slsi_lbm_register_napi(struct slsi_dev *sdev, int (*napi_poll)(struct napi_struct *, int),
					 int irq, int idx)
{
	struct net_device *dev = load_man.napi_netdev;
	struct hip_priv *hip_priv = sdev->hip.hip_priv;
	struct bh_struct *bh_tmp;
	struct napi_struct *napi_ins;
	struct napi_cpu_info *pinfo;
	int cpu;
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	int cl, cpu_cnt;
#endif

	if (!load_man.sdev) {
		SLSI_ERR_NODEV("load manager not initialized\n");
		return NULL;
	}
	if (!sdev->cpu_num)
		return NULL;

	bh_tmp = kzalloc(sizeof(*bh_tmp), GFP_ATOMIC);
	if (!bh_tmp)
		return NULL;

	/**
	 * bh_struct
	 */
	bh_tmp->sdev = sdev;
	bh_tmp->hip_priv = hip_priv;
	bh_tmp->type = NP_T;
	bh_tmp->irq = irq;
	bh_tmp->cpu_affinity = NULL;
	bh_tmp->io_saturation = NULL;

	/**
	 * bh_priv
	 */
	bh_tmp->bh_priv.napi.bh = bh_tmp;
	bh_tmp->bh_priv.napi.napi_state = 0;
	bh_tmp->bh_priv.napi.poll = napi_poll;
	bh_tmp->bh_priv.napi.cpu_info = kcalloc(sdev->cpu_num, sizeof(*bh_tmp->bh_priv.napi.cpu_info), GFP_ATOMIC);
	if (!bh_tmp->bh_priv.napi.cpu_info) {
		SLSI_ERR_NODEV("No memory for napi cpu_info\n");
		kfree(bh_tmp);
		return NULL;
	}

	SLSI_DBG3_NODEV(SLSI_LBM, "Register napi%d to load balance manager(0x%lx)\n", idx, bh_tmp);

#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	slsi_for_each_cluster_cpu_all(cl, cpu_cnt, cpu, sdev->cluster_num)
#else
	for (cpu = 0; cpu < sdev->cpu_num; cpu++)
#endif
	{
		pinfo = &bh_tmp->bh_priv.napi.cpu_info[cpu];
		napi_ins = &bh_tmp->bh_priv.napi.cpu_info[cpu].napi_instance;
		clear_bit(0, bh_tmp->bh_priv.napi.cpu_info[cpu].is_queued);
		bh_tmp->bh_priv.napi.cpu_info[cpu].csd.func = trigger_napi;
		bh_tmp->bh_priv.napi.cpu_info[cpu].csd.info = pinfo;
		bh_tmp->bh_priv.napi.cpu_info[cpu].priv = &bh_tmp->bh_priv.napi;
		slsi_napi_add(dev, napi_ins, slsi_lbm_napi_poll, idx);
	}
	write_lock_bh(&load_man.bh_list_lock);
	list_add(&bh_tmp->list, &load_man.bh_list);
	write_unlock_bh(&load_man.bh_list_lock);

	return bh_tmp;
}

struct bh_struct *slsi_lbm_register_threaded_napi(struct slsi_dev *sdev,
							int (*napi_poll)(struct napi_struct *, int), int irq, int idx)
{
	struct net_device *dev = load_man.threaded_napi_netdev;
	struct hip_priv *hip_priv = sdev->hip.hip_priv;
	struct bh_struct *bh_tmp;
	struct napi_struct *napi_ins;

#if (KERNEL_VERSION(5, 12, 0) > LINUX_VERSION_CODE)
	return NULL;
#endif

	if (!load_man.sdev) {
		SLSI_ERR_NODEV("load manager not initialized\n");
		return NULL;
	}
	bh_tmp = kzalloc(sizeof(*bh_tmp), GFP_ATOMIC);

	if (!bh_tmp)
		return NULL;

	/**
	 * bh_struct
	 */
	bh_tmp->sdev = sdev;
	bh_tmp->hip_priv = hip_priv;
	bh_tmp->type = THNP_T;
	bh_tmp->irq = irq;
	bh_tmp->cpu_affinity = NULL;
	bh_tmp->io_saturation = NULL;

	/**
	 * bh_priv
	 */
	bh_tmp->bh_priv.napi.bh = bh_tmp;
	bh_tmp->bh_priv.napi.napi_state = 0;
	bh_tmp->bh_priv.napi.poll = napi_poll;

	SLSI_DBG3_NODEV(SLSI_LBM,
					"Register threaded napi%d to load balance manager(0x%lx)\n", idx, bh_tmp);

	napi_ins = &bh_tmp->bh_priv.napi.napi_instance;
	slsi_napi_add(dev, napi_ins, slsi_lbm_threaded_napi_poll, idx);

	write_lock_bh(&load_man.bh_list_lock);
	list_add(&bh_tmp->list, &load_man.bh_list);
	write_unlock_bh(&load_man.bh_list_lock);

	return bh_tmp;
}

#ifndef CONFIG_SLSI_RFB_THREADED_NAPI
struct bh_struct *slsi_lbm_register_tasklet(struct slsi_dev *sdev, void (*tasklet_func)(unsigned long data), int irq)
{
	struct hip_priv *hip_priv = sdev->hip.hip_priv;
	struct slsi_hip *hip = &sdev->hip;
	struct bh_struct *bh_tmp;

	bh_tmp = kzalloc(sizeof(*bh_tmp), GFP_ATOMIC);
	if (!bh_tmp)
		return NULL;

	bh_tmp->sdev = sdev;
	bh_tmp->hip_priv = hip_priv;
	bh_tmp->type = TL_T;
	bh_tmp->irq = irq;

	SLSI_DBG3_NODEV(SLSI_LBM, "Register tasklet to load balance manager\n");

	bh_tmp->bh_priv.tasklet.bh_s = bh_tmp;
	tasklet_init(&bh_tmp->bh_priv.tasklet.bh, tasklet_func, (unsigned long)hip);

	write_lock_bh(&load_man.bh_list_lock);
	list_add(&bh_tmp->list, &load_man.bh_list);
	write_unlock_bh(&load_man.bh_list_lock);

	return bh_tmp;
}
#endif

struct bh_struct *slsi_lbm_register_workqueue(struct slsi_dev *sdev,
					      void (*workqueue_func)(struct work_struct *data),
					      int irq)
{
	struct hip_priv *hip_priv = sdev->hip.hip_priv;
	struct bh_struct *bh_tmp;

	bh_tmp = kzalloc(sizeof(*bh_tmp), GFP_ATOMIC);
	if (!bh_tmp)
		return NULL;

	bh_tmp->sdev = sdev;
	bh_tmp->hip_priv = hip_priv;
	bh_tmp->type = WQ_T;
	bh_tmp->irq = irq;

	SLSI_DBG3_NODEV(SLSI_LBM, "Register work to load balance manager\n");

	INIT_WORK(&bh_tmp->bh_priv.work.bh, workqueue_func);
	bh_tmp->bh_priv.work.bh_s = bh_tmp;

	write_lock_bh(&load_man.bh_list_lock);
	list_add(&bh_tmp->list, &load_man.bh_list);
	write_unlock_bh(&load_man.bh_list_lock);

	return bh_tmp;
}

struct cpu_affinity_ctrl_info *slsi_lbm_register_cpu_affinity_control(struct bh_struct *bh, int idx)
{
	u8 state;
	u32 dir;

	if (!bh) {
		SLSI_ERR_NODEV("invalid bh handle\n");
		return NULL;
	}

	if (bh->type != NP_T && bh->type != THNP_T) {
		SLSI_ERR_NODEV("invalid bh type %d\n", bh->type);
		return NULL;
	}

	bh->cpu_affinity = kmalloc(sizeof(*bh->cpu_affinity), GFP_ATOMIC);
	if (!bh->cpu_affinity) {
		SLSI_ERR_NODEV("cannot allocate cpu_affinity\n");
		return NULL;
	}

	for (state = TRAFFIC_MON_CLIENT_STATE_LOW ; state < TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE ; state++)
		bh->cpu_affinity->cpu[state] = napi_cpu[idx][state];
	bh->cpu_affinity->mid = napi_threshold_in_mbps[TH_MID] * MBPS;
	bh->cpu_affinity->high = napi_threshold_in_mbps[TH_HIGH] * MBPS;
	bh->cpu_affinity->state = TRAFFIC_MON_CLIENT_STATE_LOW;
	bh->cpu_affinity->curr_cpu = napi_cpu[idx][TRAFFIC_MON_CLIENT_STATE_LOW];
	bh->cpu_affinity->idx = idx;
	SLSI_INFO_NODEV("bh_type:%d, idx:%d, th_mid:%d, th_high:%d, CPU low:%d, CPU mid:%d, CPU high:%d, CPU over:%d\n",
			bh->type, idx, napi_threshold_in_mbps[TH_MID], napi_threshold_in_mbps[TH_HIGH],
			napi_cpu[idx][0], napi_cpu[idx][1], napi_cpu[idx][2], napi_cpu[idx][3]);

	if (idx < NP_TX_0)
		dir = TRAFFIC_MON_DIR_DEFAULT;
	else
		dir = TRAFFIC_MON_DIR_TX;

	SLSI_DBG3_NODEV(SLSI_LBM, "Register affinity controller for bh(type:%d)\n", bh->type);
	bh->irq_affinity_client = slsi_traffic_mon_client_register(bh->sdev,
								   bh,
								   TRAFFIC_MON_CLIENT_MODE_EVENTS,
								   bh->cpu_affinity->mid,
								   bh->cpu_affinity->high, dir,
								   (dir == TRAFFIC_MON_DIR_TX) ? "tx_irq_affinity_client" : "rx_irq_affinity_client",
								   slsi_lbm_traffic_mon_irq_affinity_cb);
	if (!(bh->irq_affinity_client)) {
		SLSI_WARN(bh->sdev, "failed to add IRQ affinity controller\n");
		kfree(bh->cpu_affinity);
		bh->cpu_affinity = NULL;
		return NULL;
	}
	slsi_lbm_state_change_for_affinity(bh, TRAFFIC_MON_CLIENT_STATE_LOW, -1);

	return bh->cpu_affinity;
}

struct io_saturatioin_ctrl_info *slsi_lbm_register_io_saturation_control(struct bh_struct *bh)
{
	if (!bh) {
		SLSI_ERR_NODEV("invalid bh handle\n");
		return NULL;
	}
	bh->io_saturation = kmalloc(sizeof(*bh->io_saturation), GFP_ATOMIC);
	if (!bh->io_saturation) {
		SLSI_ERR_NODEV("cannot allocate io_saturation\n");
		return NULL;
	}
	SLSI_DBG3_NODEV(SLSI_LBM, "Register saturation controller for bh(type:%d)\n", bh->type);
	bh->io_saturation->saturation_cnt = 0;
	bh->io_saturation->saturated = false;
	if (bh->hip_priv && bh->hip_priv->bh_rfb)
		bh->io_saturation->saturation_trigger_threshold = saturation_trigger_threshold_rfb;
	else
		bh->io_saturation->saturation_trigger_threshold = saturation_trigger_threshold;
	return bh->io_saturation;
}

#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
struct napi_ctrl_info *slsi_lbm_register_netif_napi_control(struct net_device *dev)
{
	struct netdev_vif	*ndev_vif = netdev_priv(dev);
	struct napi_ctrl_info	*napi_handle;

	if (ndev_vif->napi_info) {
		SLSI_NET_DBG4(dev, SLSI_LBM, "NAPI info controller is already set(ifnum:%d)\n", ndev_vif->ifnum);
		return ndev_vif->napi_info;
	}

	napi_handle = kmalloc(sizeof(*napi_handle), GFP_ATOMIC);

	if (!napi_handle) {
		SLSI_ERR_NODEV("Cannot allocate NAPI ctrl structure\n");
		return NULL;
	}

	SLSI_DBG3_NODEV(SLSI_LBM, "Register netif napi controller for ifnum:%d\n", ndev_vif->ifnum);
	ndev_vif->napi_info = napi_handle;
	ndev_vif->napi_info->mid = napi_threshold_in_mbps[TH_MID] * MBPS;
	ndev_vif->napi_info->high = napi_threshold_in_mbps[TH_HIGH] * MBPS;
	ndev_vif->napi_info->state = TRAFFIC_MON_CLIENT_STATE_LOW;
	ndev_vif->netif_napi_client = slsi_traffic_mon_client_register(ndev_vif->sdev,
								       dev,
								       TRAFFIC_MON_CLIENT_MODE_EVENTS,
								       ndev_vif->napi_info->mid,
								       ndev_vif->napi_info->high,
								       TRAFFIC_MON_DIR_DEFAULT,
								       "netif_napi_cli",
								       slsi_lbm_traffic_mon_netif_napi_cb);
	if (!ndev_vif->netif_napi_client) {
		SLSI_NET_WARN(dev, "failed to register netif NAPI controller cb\n");
		kfree(ndev_vif->napi_info);
		ndev_vif->napi_info = NULL;
	}

	return ndev_vif->napi_info;
}
#endif

struct rps_ctrl_info *slsi_lbm_register_rps_control(struct net_device *dev, const int mid, const int high)
{
	struct netdev_vif	*ndev_vif = netdev_priv(dev);
	struct rps_ctrl_info	*rps_handle;
	u8 state;

	if (ndev_vif->rps) {
		SLSI_NET_DBG4(dev, SLSI_LBM, "RPS controller is already set(ifnum:%d)\n", ndev_vif->ifnum);
		return ndev_vif->rps;
	}

	rps_handle = kmalloc(sizeof(*rps_handle), GFP_ATOMIC);
	if (!rps_handle) {
		SLSI_ERR_NODEV("Cannot allocate rps\n");
		return NULL;
	}

	SLSI_NET_DBG3(dev, SLSI_LBM, "Register RPS controller for ifnum:%d\n", ndev_vif->ifnum);
	ndev_vif->rps = rps_handle;

	ndev_vif->rps->mid = mid * MBPS;
	ndev_vif->rps->high = high * MBPS;
	for (state = TRAFFIC_MON_CLIENT_STATE_LOW ; state < TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE ; state++)
		memcpy(ndev_vif->rps->rps[state], rps_map[state], RPS_MAP_LEN);
	ndev_vif->rps->state = TRAFFIC_MON_CLIENT_STATE_LOW;

	SLSI_NET_INFO(dev, "th_mid:%d, th_high:%d, CPU low:%s, CPU mid:%s, CPU high:%s, CPU over:%s\n",
		      mid, high, ndev_vif->rps->rps[0], ndev_vif->rps->rps[1],
		      ndev_vif->rps->rps[2], ndev_vif->rps->rps[3]);

	ndev_vif->rps_affinity_client = slsi_traffic_mon_client_register(ndev_vif->sdev,
									 dev,
									 TRAFFIC_MON_CLIENT_MODE_EVENTS,
									 ndev_vif->rps->mid,
									 ndev_vif->rps->high,
									 TRAFFIC_MON_DIR_DEFAULT,
									 "rps_affinity_cli",
									 slsi_lbm_traffic_mon_rps_affinity_cb);
	if (!(ndev_vif->rps_affinity_client)) {
		SLSI_NET_WARN(dev, "failed to register RPS controller cb\n");
		kfree(ndev_vif->rps);
		ndev_vif->rps = NULL;
	}

	return ndev_vif->rps;
}

int slsi_lbm_unregister_bh(struct bh_struct *bh)
{
	struct ctrl_event *event, *tmp;
	int err = -ENOENT;

	if (!bh) {
		SLSI_ERR_NODEV("bh is already unregistered!\n");
		return err;
	}
	SLSI_DBG3_NODEV(SLSI_LBM, "unregister bh(type:%d)\n", bh->type);

	/* release all heads in list */
	switch (bh->type) {
	case NP_T:
#ifndef CONFIG_SCSC_WLAN_TX_API_V2
		if (bh->tx) {
			if (test_and_clear_bit(SLSI_TX_NAPI_ENABLED, &bh->tx->napi_state))
				slsi_napi_disable(bh);
		} else
#endif
		{
			if (test_and_clear_bit(SLSI_HIP_NAPI_STATE_ENABLED, &bh->bh_priv.napi.napi_state))
				slsi_napi_disable(bh);
		}

		slsi_napi_del(bh);
		slsi_lbm_unregister_cpu_affinity_control(bh->sdev, bh);
		slsi_lbm_unregister_io_saturation_control(bh);
		kfree(bh->bh_priv.napi.cpu_info);
		bh->bh_priv.napi.cpu_info = NULL;
		break;
	case THNP_T:
		if (test_and_clear_bit(SLSI_HIP_THNP_STATE_ENABLED, &bh->bh_priv.napi.napi_state))
			slsi_napi_disable(bh);
		slsi_napi_del(bh);
		slsi_lbm_unregister_cpu_affinity_control(bh->sdev, bh);
		slsi_lbm_unregister_io_saturation_control(bh);
		break;
    case WQ_T:
		cancel_work_sync(&bh->bh_priv.work.bh);
		break;
	case TL_T:
		tasklet_kill(&bh->bh_priv.tasklet.bh);
		break;
	default:
		SLSI_ERR_NODEV("bh type is not available(%d)\n", bh->type);
		return err;
	}

	spin_lock_bh(&load_man.ctrl_event_list_lock);
	list_for_each_entry_safe(event, tmp, &load_man.ctrl_event_list, list) {
		if (event->type == CPU_AFFINITY_T && event->event.cpu_affinity.bh == bh) {
			list_del(&event->list);
			kfree(event);
		}
	}
	spin_unlock_bh(&load_man.ctrl_event_list_lock);

	write_lock_bh(&load_man.bh_list_lock);
	list_del(&bh->list);
	write_unlock_bh(&load_man.bh_list_lock);
	kfree(bh);

	return 0;
}

void slsi_lbm_unregister_cpu_affinity_control(struct slsi_dev *sdev, struct bh_struct *bh)
{
	if (!bh) {
		SLSI_ERR_NODEV("invalid bh handle\n");
		return;
	}
	if (!bh->cpu_affinity)
		return;

	slsi_traffic_mon_client_unregister(sdev, bh->irq_affinity_client);
	if (load_man.cpu_avail)
		load_man.cpu_avail[bh->cpu_affinity->curr_cpu] = true;

	SLSI_DBG3_NODEV(SLSI_LBM, "Unregister affinity controller for type:%d\n", bh->type);
	kfree(bh->cpu_affinity);
	bh->cpu_affinity = NULL;
}

void slsi_lbm_unregister_io_saturation_control(struct bh_struct *bh)
{
	if (!bh) {
		SLSI_ERR_NODEV("invalid bh handle\n");
		return;
	}
	if (!bh->io_saturation)
		return;

	SLSI_DBG3_NODEV(SLSI_LBM, "Unregister saturation controller for type:%d\n", bh->type);
	kfree(bh->io_saturation);
	bh->io_saturation = NULL;
}

#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
void slsi_lbm_unregister_netif_napi_control(struct net_device *dev)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct ctrl_event *event, *tmp;

	if (!ndev_vif->napi_info)
		return;

	SLSI_NET_DBG3(dev, SLSI_LBM, "Unregister netif NAPI controller for ifnum:%d\n", ndev_vif->ifnum);
	slsi_traffic_mon_client_unregister(ndev_vif->sdev, ndev_vif->netif_napi_client);

	spin_lock_bh(&load_man.ctrl_event_list_lock);
	list_for_each_entry_safe(event, tmp, &load_man.ctrl_event_list, list) {
		if (event->type == NAPI_T && event->event.napi.dev == dev) {
			list_del(&event->list);
			kfree(event);
		}
	}
	spin_unlock_bh(&load_man.ctrl_event_list_lock);

	kfree(ndev_vif->napi_info);
	ndev_vif->napi_info = NULL;
}
#endif

void slsi_lbm_unregister_rps_control(struct net_device *dev)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct ctrl_event *event, *tmp;

	if (!ndev_vif->rps)
		return;

	SLSI_NET_DBG3(dev, SLSI_LBM, "Unregister RPS controller for ifnum:%d\n", ndev_vif->ifnum);
	slsi_traffic_mon_client_unregister(ndev_vif->sdev, ndev_vif->rps_affinity_client);

	spin_lock_bh(&load_man.ctrl_event_list_lock);
	list_for_each_entry_safe(event, tmp, &load_man.ctrl_event_list, list) {
		if (event->type == RPS_T && event->event.rps.dev == dev) {
			list_del(&event->list);
			kfree(event);
		}
	}
	spin_unlock_bh(&load_man.ctrl_event_list_lock);

	kfree(ndev_vif->rps);
	ndev_vif->rps = NULL;
}

static void trigger_napi(void *data)
{
	struct napi_cpu_info *napi_cpu_info = (struct napi_cpu_info *)data;

	clear_bit(0, napi_cpu_info->is_queued);
	SLSI_DBG4_NODEV(SLSI_LBM, "schedule NAPI in changed CPU\n");
	napi_schedule(&napi_cpu_info->napi_instance);
}

static int slsi_lbm_napi_poll(struct napi_struct *napi, int budget)
{
	struct napi_cpu_info *napi_cpu_info = container_of(napi, struct napi_cpu_info, napi_instance);
	struct bh_struct	*bh_s = napi_cpu_info->priv->bh;
	struct slsi_dev		*sdev = bh_s->sdev;
	int work_done;

	if (bh_s->cpu_affinity) {
		int current_cpu;
		int target_cpu;
		int idx = bh_s->cpu_affinity->idx;

		current_cpu = smp_processor_id();
		target_cpu = bh_s->cpu_affinity->cpu[bh_s->cpu_affinity->state];

		/* Check cpu and switch if it needs to do */
		if (current_cpu != target_cpu) {
			struct napi_cpu_info *target_cpu_info = &bh_s->bh_priv.napi.cpu_info[target_cpu];

			napi_complete_done(napi, 0);
			if (idx < NP_TX_0)
				SLSI_DBG3_NODEV(SLSI_LBM, "CPU affinity was changed, move to CPU%d\n", target_cpu);

			if (!test_and_set_bit(0, target_cpu_info->is_queued))
				smp_call_function_single_async(target_cpu, &target_cpu_info->csd);
			return 0;
		}
	}

	work_done = bh_s->bh_priv.napi.poll(napi, budget);

	if (bh_s->io_saturation && bh_s->cpu_affinity) {
		int current_cpu, cpu_high;
		bool napi_saturated;
		bool timeout_triggered;

		current_cpu = bh_s->cpu_affinity->curr_cpu;

		if (work_done >= budget) {
			bh_s->io_saturation->saturation_cnt++;
			cpu_high = bh_s->cpu_affinity->cpu[TRAFFIC_MON_CLIENT_STATE_HIGH];

			/* override trigger condition
			 * 1. continuous work done 64 count > saturation_trigger_threshold (50)
			 * 2. continuous work done 64 more than 1 second in a row
			 */
			if (bh_s->io_saturation->saturation_cnt == 1) {
				if (!bh_s->override_timer_start) {
					bh_s->override_timer_start = true;
					bh_s->start_time = jiffies;
				}
			}

			napi_saturated = (current_cpu < cpu_high && !bh_s->io_saturation->saturated &&
					  bh_s->io_saturation->saturation_cnt > saturation_trigger_threshold);
			timeout_triggered = jiffies - bh_s->start_time > msecs_to_jiffies(SLSI_OVERRIDE_TIMEOUT_IN_MS);

			if (napi_saturated || timeout_triggered) {
				if (napi_saturated)
					SLSI_DBG3_NODEV(SLSI_LBM, "NAPI is saturated, move to override state\n");
				else
					SLSI_DBG3_NODEV(SLSI_LBM, "Timeout triggered, move to override state\n");
				bh_s->io_saturation->saturation_cnt = 0;
				bh_s->io_saturation->saturated = true;
				bh_s->override_timer_start = false;
				slsi_traffic_mon_override(sdev);
			}
		} else {
			bh_s->io_saturation->saturation_cnt = 0;
			bh_s->io_saturation->saturated = false;
			bh_s->override_timer_start = false;
		}
	}

	/* keep polling to see if new pakcets are pending */
	if (work_done && work_done < budget)
		work_done = budget;

	return work_done;
}

static int slsi_lbm_threaded_napi_poll(struct napi_struct *napi, int budget)
{
	struct napi_priv *priv = container_of(napi, struct napi_priv, napi_instance);
	struct bh_struct *bh_s = priv->bh;
	struct slsi_dev  *sdev = bh_s->sdev;
	int work_done;

	work_done = bh_s->bh_priv.napi.poll(napi, budget);

	if (bh_s->io_saturation && bh_s->cpu_affinity) {
		u32 current_state;
		bool napi_saturated;
		bool timeout_triggered;

		current_state = bh_s->cpu_affinity->state;

		if (work_done >= budget) {
			bh_s->io_saturation->saturation_cnt++;

			/* override trigger condition
			 * 1. continuous work done 64 count > saturation_trigger_threshold_rfb (9)
			 * 2. continuous work done 64 more than 1 second in a row
			 */
			if (bh_s->io_saturation->saturation_cnt == 1) {
				if (!bh_s->override_timer_start) {
					bh_s->override_timer_start = true;
					bh_s->start_time = jiffies;
				}
			}

			napi_saturated = (current_state < TRAFFIC_MON_CLIENT_STATE_HIGH && !bh_s->io_saturation->saturated &&
							  bh_s->io_saturation->saturation_cnt > saturation_trigger_threshold_rfb);
			timeout_triggered = jiffies - bh_s->start_time > msecs_to_jiffies(SLSI_OVERRIDE_TIMEOUT_IN_MS);

			if (napi_saturated || timeout_triggered) {
				if (napi_saturated)
					SLSI_DBG3_NODEV(SLSI_LBM, "NAPI is saturated, move to override state\n");
				else
					SLSI_DBG3_NODEV(SLSI_LBM, "Timeout triggered, move to override state\n");
				bh_s->io_saturation->saturation_cnt = 0;
				bh_s->io_saturation->saturated = true;
				slsi_traffic_mon_override(sdev);
			}
		} else {
			bh_s->io_saturation->saturation_cnt = 0;
			bh_s->io_saturation->saturated = false;
			bh_s->override_timer_start = false;
		}
	}

	/* keep polling to see if new pakcets are pending */
	if (work_done && work_done < budget)
		work_done = budget;

	return work_done;
}

int slsi_lbm_run_bh(struct bh_struct *bh)
{
	if (!bh)
		return 0;

	switch (bh->type) {
	case NP_T:
	case THNP_T:
	{
		struct napi_struct *napi_inst;

		if (bh->type == NP_T)
			napi_inst = &bh->bh_priv.napi.cpu_info[smp_processor_id()].napi_instance;
		else
			napi_inst = &bh->bh_priv.napi.napi_instance;
#if (KERNEL_VERSION(6, 7, 0) <= LINUX_VERSION_CODE)
		if (!napi_schedule(napi_inst))
#else
		if (napi_schedule_prep(napi_inst))
			__napi_schedule(napi_inst);
		else
#endif
			SLSI_DBG3_NODEV(SLSI_LBM, "NAPI schedule failed for some reason(napi state:%d)\n",
					bh->bh_priv.napi.napi_state);
		break;
	}
	case WQ_T:
#ifdef CONFIG_SCSC_WLAN_HIP5
		if (!queue_work(bh->hip_priv->hip_workq, &bh->bh_priv.work.bh))
#else
		if (!queue_work(bh->hip_priv->hip4_workq, &bh->bh_priv.work.bh))
#endif
			SLSI_DBG3_NODEV(SLSI_LBM, "wq_ctrl is already scheduled\n");
		break;
	case TL_T:
		tasklet_hi_schedule(&bh->bh_priv.tasklet.bh);
		break;
	default:
		SLSI_ERR_NODEV("Unsupported bh(type:%d)\n", bh->type);
	}

	return 0;
}

static void slsi_lbm_traffic_mon_irq_affinity_cb(void *client_ctx, u32 state, u32 tput_tx, u32 tput_rx)
{
	struct bh_struct *bh = (struct bh_struct *)client_ctx;
	struct slsi_dev *sdev = bh->sdev;
	u32 old_state;

	if (!bh->cpu_affinity)
		return;

	sdev->agg_dev_throughput_tx = tput_tx;
	sdev->agg_dev_throughput_rx = tput_rx;

	old_state = bh->cpu_affinity->state;

	if (state == old_state)
		return;

	SLSI_INFO_NODEV("traffic monitor: event (current:%d new:%d, tput_tx:%u Mbps, tput_rx:%u Mbps)\n",
			old_state,
			state,
			SLSI_TRAFFIC_MON_BYTES_TO_MBPS(tput_tx),
			SLSI_TRAFFIC_MON_BYTES_TO_MBPS(tput_rx));
	/* if the state change is from override to High, or vice versa, there is no change in configuration */
	if (state >= TRAFFIC_MON_CLIENT_STATE_HIGH && old_state >= TRAFFIC_MON_CLIENT_STATE_HIGH)
		return;

	bh->cpu_affinity->state = state;
	slsi_lbm_state_change_for_affinity(bh, state, -1);
}

#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
static void slsi_lbm_traffic_mon_netif_napi_cb(void *client_ctx, u32 state, u32 tput_tx, u32 tput_rx)
{
	struct net_device *dev = (struct net_device *)client_ctx;
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct napi_ctrl_info *napi_handle = ndev_vif->napi_info;
	u32 old_state;

	old_state = napi_handle->state;

	if (state == old_state)
		return;

	SLSI_NET_INFO(dev, "traffic monitor: event (current:%d new:%d, tput_tx:%u Mbps, tput_rx:%u Mbps)\n",
		      old_state,
		      state,
		      SLSI_TRAFFIC_MON_BYTES_TO_MBPS(tput_tx),
		      SLSI_TRAFFIC_MON_BYTES_TO_MBPS(tput_rx));

	/* old state : MID or higer, new state : LOW  → Don't use netif NAPI
	 * old state : LOW, new state : MID or higher → Use netif NAPI
	 */
	if (state == TRAFFIC_MON_CLIENT_STATE_LOW ^ old_state == TRAFFIC_MON_CLIENT_STATE_LOW) {
		napi_handle->state = state;
		push_netif_napi_event(dev, state, NETIF_NAPI_REASON_TPUT);
	}
}
#endif

static void slsi_lbm_traffic_mon_rps_affinity_cb(void *client_ctx, u32 state, u32 tput_tx, u32 tput_rx)
{
	struct net_device *dev = (struct net_device *)client_ctx;
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct rps_ctrl_info *rps = ndev_vif->rps;
	u32 old_state;

	sdev->agg_dev_throughput_tx = tput_tx;
	sdev->agg_dev_throughput_rx = tput_rx;

	old_state = rps->state;

	if (state == old_state)
		return;

	SLSI_NET_INFO(dev, "traffic monitor: event (current:%d new:%d, tput_tx:%u Mbps, tput_rx:%u Mbps)\n",
		      old_state,
		      state,
		      SLSI_TRAFFIC_MON_BYTES_TO_MBPS(tput_tx),
		      SLSI_TRAFFIC_MON_BYTES_TO_MBPS(tput_rx));
	/* if the state change is from override to High, or vice versa, there is no change in configuration */
	if (state >= TRAFFIC_MON_CLIENT_STATE_HIGH && old_state >= TRAFFIC_MON_CLIENT_STATE_HIGH)
		return;

	rps->state = state;
	push_rps_event(dev, state);
}

#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
static void cpu_status_change_for_affinity(struct bh_struct *bh, u32 state, int cpu, bool is_online)
{
	int idx = bh->cpu_affinity->idx;
	struct slsi_dev *sdev = bh->sdev;
	cpumask_t except_cpus;

	cpumask_clear(&except_cpus);

	if (is_online) {
		if (state == bh->cpu_affinity->state && cpu == napi_cpu[idx][state]) {
			/* if bh is in current state and default cpu is same with online cpu */
			if (load_man.cpu_avail && load_man.cpu_avail[cpu]) {
				/* if online cpu is available, move to online cpu */
				SLSI_DBG4_NODEV(SLSI_LBM, "state:%d default cpu:%d, bh cpu:%d\n",
						state, cpu, bh->cpu_affinity->cpu[state]);
				bh->cpu_affinity->cpu[state] = cpu;
				load_man.cpu_avail[bh->cpu_affinity->curr_cpu] = true;
				load_man.cpu_avail[cpu] = false;
				push_cpu_affinity_event(bh, state);
			}
		}
	} else {
		if (state == bh->cpu_affinity->state && cpu == bh->cpu_affinity->cpu[state] && sdev->cpu_cluster_map) {
			/* if bh is in current state and bh use offline cpu, find usable cpu */
			slsi_find_proper_cpu(sdev, bh, state, idx, sdev->cpu_cluster_map[napi_cpu[idx][state]], &except_cpus);

			SLSI_DBG4_NODEV(SLSI_LBM, "state:%d default cpu:%d, bh cpu:%d\n",
					state, napi_cpu[idx][state], bh->cpu_affinity->cpu[state]);
			if (load_man.cpu_avail)
				load_man.cpu_avail[bh->cpu_affinity->cpu[state]] = false;
			push_cpu_affinity_event(bh, state);
		}
	}
	SLSI_DBG4_NODEV(SLSI_LBM, "napi%d_cpu[%d]:%d, cpu_afficpu[%d]:%d\n", idx,
			state, napi_cpu[idx][state], state, bh->cpu_affinity->cpu[state]);
}

static int cpu_status_change_for_rps(struct net_device *dev, u32 state, int cpu, bool is_online)
{
	struct netdev_vif *ndev_vif;
	int ifnum;
	bool is_changed = false;
	unsigned long tmp, tmp_ndev;

	ndev_vif = netdev_priv(dev);
	ifnum = ndev_vif->ifnum;

	if (sscanf(ndev_vif->rps->rps[state], "%lx\n", &tmp_ndev) < 0)
		return -EINVAL;

	if (is_online) {
		/* for netdevs, ndev_vif->rps[state] update.
		 * 1. default rps map has online cpu but netdev rps map doesn't have the cpu.
		 */
		if (sscanf(rps_map[state], "%lx\n", &tmp) < 0)
			return -EINVAL;

		if (test_bit(cpu, &tmp) && !test_and_set_bit(cpu, &tmp_ndev)) {
			char buf[RPS_MAP_LEN];

			snprintf(buf, RPS_MAP_LEN, "%03lx", tmp_ndev);
			memcpy(ndev_vif->rps->rps[state], buf, RPS_MAP_LEN);
			is_changed = true;
		}
	} else {
		/* for netdevs, ndev_vif->rps[state] update.
		 * 1. If some netdev rps maps have offline cpu, clear the bit in the rps map.
		 */
		if (test_and_clear_bit(cpu, &tmp_ndev)) {
			char buf[RPS_MAP_LEN];

			snprintf(buf, RPS_MAP_LEN, "%03lx", tmp_ndev);
			memcpy(ndev_vif->rps->rps[state], buf, RPS_MAP_LEN);
			is_changed = true;
		}
	}

	if (is_changed) {
		SLSI_NET_DBG4(dev, SLSI_LBM, "ifnum:%d state%d, default rps:%s ndev rps:%s\n",
			      ifnum, state, rps_map[state], ndev_vif->rps->rps[state]);

		if (state == ndev_vif->rps->state)
			push_rps_event(dev, state);
	}

	return 0;
}

int slsi_lbm_cpuhp_online_cb(int cpu, void *data)
{
	struct slsi_dev *sdev = (struct slsi_dev *)data;
	struct net_device *dev;
	struct netdev_vif *ndev_vif;
	struct bh_struct *bh, *tmp;
	int ifnum, state;

	SLSI_INFO_NODEV("CPU%d is online\n", cpu);
	if (load_man.cpu_avail)
		load_man.cpu_avail[cpu] = true;

	write_lock_bh(&load_man.bh_list_lock);
	list_for_each_entry_safe(bh, tmp, &load_man.bh_list, list) {
		for (state = TRAFFIC_MON_CLIENT_STATE_LOW; state < TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE; state++) {
			if (!bh->cpu_affinity)
				continue;
			cpu_status_change_for_affinity(bh, state, cpu, true);
		}
	}
	write_unlock_bh(&load_man.bh_list_lock);

	rcu_read_lock();
	for (ifnum = SLSI_NET_INDEX_WLAN; ifnum < SLSI_NET_INDEX_NAN; ifnum++) {
		dev = slsi_get_netdev_rcu(sdev, ifnum);
		if (!dev)
			continue;
		ndev_vif = netdev_priv(dev);

		if (!ndev_vif->rps)
			continue;

		for (state = TRAFFIC_MON_CLIENT_STATE_LOW; state < TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE; state++)
			cpu_status_change_for_rps(dev, state, cpu, true);
	}
	rcu_read_unlock();

	return 0;
}

int slsi_lbm_cpuhp_offline_cb(int cpu, void *data)
{
	struct slsi_dev *sdev = (struct slsi_dev *)data;
	struct net_device *dev;
	struct netdev_vif *ndev_vif;
	struct bh_struct *bh, *tmp;
	int ifnum, state;

	SLSI_INFO_NODEV("CPU%d is offline\n", cpu);
	if (load_man.cpu_avail)
		load_man.cpu_avail[cpu] = false;

	write_lock_bh(&load_man.bh_list_lock);
	list_for_each_entry_safe(bh, tmp, &load_man.bh_list, list) {
		for (state = TRAFFIC_MON_CLIENT_STATE_LOW; state < TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE; state++) {
			if (!bh->cpu_affinity)
				continue;
			cpu_status_change_for_affinity(bh, state, cpu, false);
		}
	}
	write_unlock_bh(&load_man.bh_list_lock);

	rcu_read_lock();
	for (ifnum = SLSI_NET_INDEX_WLAN; ifnum < SLSI_NET_INDEX_NAN; ifnum++) {
		dev = slsi_get_netdev_rcu(sdev, ifnum);
		if (!dev)
			continue;
		ndev_vif = netdev_priv(dev);

		if (!ndev_vif->rps)
			continue;

		for (state = TRAFFIC_MON_CLIENT_STATE_LOW; state < TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE; state++)
			cpu_status_change_for_rps(dev, state, cpu, false);
	}
	rcu_read_unlock();

	return 0;
}
#endif

void slsi_lbm_state_change_for_affinity(struct bh_struct *bh, u32 state, int force_cpu)
{
	int idx = bh->cpu_affinity->idx;
	int target_cpu;
	struct slsi_dev *sdev = bh->sdev;
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	cpumask_t except_cpus;
#endif

	if (state == TRAFFIC_MON_CLIENT_STATE_LOW) {
		if (load_man.cpu_avail)
			load_man.cpu_avail[bh->cpu_affinity->curr_cpu] = true;
		push_cpu_affinity_event(bh, state);
		return;
	}

	target_cpu = (force_cpu >= 0) ? force_cpu : napi_cpu[idx][state];

	if (load_man.cpu_avail && load_man.cpu_avail[target_cpu]) {
		/* if target_cpu is available, use target_cpu */
		bh->cpu_affinity->cpu[state] = target_cpu;
		load_man.cpu_avail[bh->cpu_affinity->curr_cpu] = true;
		load_man.cpu_avail[target_cpu] = false;
		push_cpu_affinity_event(bh, state);
	} else if (bh->cpu_affinity->curr_cpu == target_cpu || idx >= NP_TX_0) {
		/* if target cpu is same as previous state cpu, use target_cpu */
		bh->cpu_affinity->cpu[state] = target_cpu;
		push_cpu_affinity_event(bh, state);
	} else {
		/* if other bh is using target_cpu, find usable cpu*/
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
		cpumask_clear(&except_cpus);
		if (sdev->cpu_cluster_map)
			target_cpu = slsi_find_proper_cpu(sdev, bh, state, idx, sdev->cpu_cluster_map[target_cpu], &except_cpus);
#else
		while (target_cpu < sdev->cpu_num) {
			/* cpu is available */
			if (load_man.cpu_avail && load_man.cpu_avail[target_cpu]) {
				bh->cpu_affinity->cpu[state] = target_cpu;
				break;
			}
			target_cpu++;
		}
		/* if there is no available cpu, use the cpu for low state */
		if (target_cpu >= sdev->cpu_num)
			bh->cpu_affinity->cpu[state] = napi_cpu[idx][TRAFFIC_MON_CLIENT_STATE_LOW];
#endif
		if (load_man.cpu_avail) {
			load_man.cpu_avail[bh->cpu_affinity->curr_cpu] = true;
			load_man.cpu_avail[bh->cpu_affinity->cpu[state]] = false;
		}
		push_cpu_affinity_event(bh, state);
	}

	SLSI_DBG4_NODEV(SLSI_LBM, "napi%d_cpu[%d]:%d, cpu_afficpu[%d]:%d\n", idx,
			state, napi_cpu[idx][state], state, bh->cpu_affinity->cpu[state]);
}

static int slsi_lbm_rps_map_set(struct net_device *dev, char *buf, size_t len)
{
	struct rps_map *old_map, *map;
	cpumask_var_t mask;
	int err, cpu, i;
	static DEFINE_MUTEX(rps_map_mutex);

	if (!alloc_cpumask_var(&mask, GFP_KERNEL))
		return -ENOMEM;

	err = bitmap_parse(buf, len, cpumask_bits(mask), nr_cpumask_bits);
	if (err) {
		free_cpumask_var(mask);
		SLSI_NET_WARN(dev, "CPU bitmap parse failed\n");
		return err;
	}

	map = kzalloc(max_t(unsigned int, RPS_MAP_SIZE(cpumask_weight(mask)), L1_CACHE_BYTES), GFP_KERNEL);
	if (!map) {
		free_cpumask_var(mask);
		SLSI_NET_WARN(dev, "CPU mask alloc failed\n");
		return -ENOMEM;
	}

	i = 0;
	for_each_cpu_and(cpu, mask, cpu_online_mask)
		map->cpus[i++] = cpu;

	if (i) {
		map->len = i;
	} else {
		kfree(map);
		map = NULL;
	}

	mutex_lock(&rps_map_mutex);
	old_map = rcu_dereference_protected(dev->_rx->rps_map, mutex_is_locked(&rps_map_mutex));
	rcu_assign_pointer(dev->_rx->rps_map, map);

#if (KERNEL_VERSION(5, 4, 0) <= LINUX_VERSION_CODE)
	if (map)
		static_branch_inc(&rps_needed);
	if (old_map)
		static_branch_dec(&rps_needed);
#else
	if (map)
		static_key_slow_inc(&rps_needed);
	if (old_map)
		static_key_slow_dec(&rps_needed);
#endif
	mutex_unlock(&rps_map_mutex);

	if (old_map)
		kfree_rcu(old_map, rcu);

	free_cpumask_var(mask);
	SLSI_NET_INFO(dev, "rps_cpus map set(%s)\n", buf);
	return len;
}

void slsi_lbm_freeze(void)
{
	struct bh_struct *bh, *tmp;

	SLSI_DBG3_NODEV(SLSI_LBM, "cancel all bh in load balance manager list\n");
	list_for_each_entry_safe(bh, tmp, &load_man.bh_list, list) {
		switch (bh->type) {
		case NP_T:
#ifndef CONFIG_SCSC_WLAN_TX_API_V2
			if (bh->tx) {
				if (test_and_clear_bit(SLSI_TX_NAPI_ENABLED, &bh->tx->napi_state))
					slsi_napi_disable(bh);
			} else
#endif
			{
				if (test_and_clear_bit(SLSI_HIP_NAPI_STATE_ENABLED, &bh->bh_priv.napi.napi_state))
					slsi_napi_disable(bh);
			}
			break;
		case THNP_T:
			if (test_and_clear_bit(SLSI_HIP_THNP_STATE_ENABLED, &bh->bh_priv.napi.napi_state))
				slsi_napi_disable(bh);
			break;
		case WQ_T:
			cancel_work_sync(&bh->bh_priv.work.bh);
			break;
		case TL_T:
			tasklet_kill(&bh->bh_priv.tasklet.bh);
			break;
		default:
			break;
		}
	}
}

void slsi_lbm_setup(struct bh_struct *bh)
{
	struct slsi_dev	*sdev;

	if (!bh) {
		SLSI_ERR_NODEV("bh handle is NULL\n");
		return;
	}

	sdev = bh->sdev;

	if (!sdev || !sdev->service)
		return;

	if (atomic_read(&sdev->hip.hip_state) != SLSI_HIP_STATE_STARTED)
		return;

	SLSI_DBG3_NODEV(SLSI_LBM, "bh->type %d\n", bh->type);
	switch (bh->type) {
	case NP_T:
#ifndef CONFIG_SCSC_WLAN_TX_API_V2
		if (bh->tx) {
			if (!test_and_set_bit(SLSI_TX_NAPI_ENABLED, &bh->tx->napi_state))
				slsi_napi_enable(bh);
		} else
#endif
		{
			if (!test_and_set_bit(SLSI_HIP_NAPI_STATE_ENABLED, &bh->bh_priv.napi.napi_state))
				slsi_napi_enable(bh);
		}
		break;
	case THNP_T:
		if (!test_and_set_bit(SLSI_HIP_THNP_STATE_ENABLED, &bh->bh_priv.napi.napi_state))
			slsi_napi_enable(bh);
		break;
	default:
		SLSI_ERR_NODEV("Invalid bh->type %d\n", bh->type);
		break;
	}
}

#ifndef CONFIG_SCSC_WLAN_TX_API_V2
void slsi_lbm_disable_tx_napi(void)
{
	struct bh_struct *bh, *tmp;
	int cpu;
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	int cl, cpu_cnt;
#endif

	SLSI_DBG3_NODEV(SLSI_LBM, "disable tx napis in load balance manager list\n");
	read_lock_bh(&load_man.bh_list_lock);
	list_for_each_entry_safe(bh, tmp, &load_man.bh_list, list) {
		if (bh->type != NP_T || !bh->tx)
			continue;

		if (test_and_clear_bit(SLSI_TX_NAPI_ENABLED, &bh->tx->napi_state))
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
			slsi_for_each_cluster_cpu_all(cl, cpu_cnt, cpu, bh->sdev->cluster_num)
#else
			for (cpu = 0; cpu < bh->sdev->cpu_num; cpu++)
#endif
				napi_disable(&bh->bh_priv.napi.cpu_info[cpu].napi_instance);
	}
	read_unlock_bh(&load_man.bh_list_lock);
}

void slsi_lbm_enable_tx_napi(void)
{
	struct bh_struct *bh, *tmp;
	int cpu;
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	int cl, cpu_cnt;
#endif

	SLSI_DBG3_NODEV(SLSI_LBM, "enable tx napis in load balance manager list\n");
	read_lock_bh(&load_man.bh_list_lock);
	list_for_each_entry_safe(bh, tmp, &load_man.bh_list, list) {
		if (bh->type != NP_T || !bh->tx)
			continue;

		if (!test_and_set_bit(SLSI_TX_NAPI_ENABLED, &bh->tx->napi_state))
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
			slsi_for_each_cluster_cpu_all(cl, cpu_cnt, cpu, bh->sdev->cluster_num)
#else
			for (cpu = 0; cpu < bh->sdev->cpu_num; cpu++)
#endif
				napi_enable(&bh->bh_priv.napi.cpu_info[cpu].napi_instance);
	}
	read_unlock_bh(&load_man.bh_list_lock);
}
#endif
unsigned int slsi_lbm_get_napi_cpu(int idx, u32 state)
{
	return napi_cpu[idx][state];
}

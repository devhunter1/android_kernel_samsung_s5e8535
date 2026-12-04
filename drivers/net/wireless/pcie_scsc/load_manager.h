/* SPDX-License-Identifier: GPL-2.0 */
/******************************************************************************
 *
 * Copyright (c) 2014 - 2020 Samsung Electronics Co., Ltd. All rights reserved
 *
 *****************************************************************************/

#ifndef __LOAD_BALANCE_H__
#define __LOAD_BALANCE_H__

#include "dev.h"

#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
#include <linux/cpufreq.h>
#endif

#define SLSI_HIP_NAPI_STATE_ENABLED (0x1)
#define SLSI_HIP_THNP_STATE_ENABLED (0x1)
#define RPS_MAP_LEN 4
#define RPS_MAP_LOW "000"

/* timeout for override */
#define SLSI_OVERRIDE_TIMEOUT_IN_MS 1000

#if defined(CONFIG_SOC_S5E8855)
#define RPS_MAP_HIGH "060"
#elif defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955) || defined(CONFIG_SOC_S5E8865)
#define RPS_MAP_HIGH "070"
#else
#define RPS_MAP_HIGH "038"
#endif

#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
enum netif_napi_reason {
	NETIF_NAPI_REASON_LATENCY,
	NETIF_NAPI_REASON_TPUT
};
#endif

enum bh_type_t {
	NP_T,
	THNP_T,
	TL_T,
	WQ_T
};

enum napi_idx {
	NP_RX_0,
	NP_RX_1,
	NP_TX_0,
	NAPI_NUM_MAX
};

struct bh_struct;

enum ctrl_event_type_t {
	RPS_T,
	CPU_AFFINITY_T
#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
	, NAPI_T
#endif
};

struct ctrl_event {
	struct list_head list;
	u8 type;
	union {
		struct {
			struct net_device *dev;
			u32 state;
		} rps;
		struct {
			struct bh_struct *bh;
			u32 state;
		} cpu_affinity;
#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
		struct {
			struct net_device *dev;
			u32 state;
			enum netif_napi_reason reason;
		} napi;
#endif
	} event;
};

#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
struct cpu_cluster_info {
	uint first_cpu;
	int cpu_num;
};

/**
 * slsi_for_each_cluster_cpu_all - iterate all CPU cores in all clusters
 * @cl: current cluster index
 * @cpu_cnt: current CPU index within cluster
 * @cpu: current global CPU number
 * @cl_num: total cluster number
 */
#define slsi_for_each_cluster_cpu_all(cl, cpu_cnt, cpu, cl_num) slsi_for_each_cluster(0, cl, cpu_cnt, cpu, cl_num)

/**
 * slsi_for_each_cluster - iterate clusters with start position
 * @start_cl: cluster index to begin iteration
 * @cl_idx: current cluster index
 * @cpu_cnt: current CPU index within cluster
 * @cpu_idx: current global CPU number
 * @cl_num: total cluster number
 */
#define slsi_for_each_cluster(start_cl, cl_idx, cpu_cnt, cpu_idx, cl_num)         \
	for ((cl_idx) = (start_cl); (cl_info) && ((cl_idx) < (cl_num)); (cl_idx)++)   \
		slsi_for_each_cpu(cl_idx, cpu_cnt, cpu_idx)

/**
 * slsi_for_each_cpu - iterate cpu cores within clusters
 * @cl_idx: current cluster index
 * @cpu_cnt: current CPU index within cluster
 * @cpu_idx: current global CPU number
 */
#define slsi_for_each_cpu(cl_idx, cpu_cnt, cpu_idx)                                     \
	for ((cpu_cnt) = 0, (cpu_idx) = (cl_info) ? cl_info[(cl_idx)].first_cpu : -1;       \
		(cl_info) && (cpu_cnt) < cl_info[(cl_idx)].cpu_num; (cpu_cnt)++, (cpu_idx)++)
#endif

struct load_manager {
	struct slsi_dev *sdev;
	/**
	 * list of bh handlers
	 */
	struct list_head bh_list;
	rwlock_t bh_list_lock;

	/**
	 * CPU hotplug handler and its status.
	 */
#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
	struct hlist_node *cpuhp_node;
#endif
	bool *cpu_avail;
	struct net_device *napi_netdev;
	struct net_device *threaded_napi_netdev;

	struct work_struct lbm_ctrl_work;
	struct list_head ctrl_event_list;
	/* spinlock for control rps and affinity event */
	spinlock_t ctrl_event_list_lock;
	/* a std mutex */
	struct mutex    napi_mutex;
};

struct napi_cpu_info {
	struct napi_struct napi_instance;
	call_single_data_t csd;
	DECLARE_BITMAP(is_queued, 1);
	struct napi_priv *priv;
};

struct napi_priv {
	/* For threaded napi */
	struct napi_struct napi_instance;
	/* For normal napi */
	struct napi_cpu_info *cpu_info;

	/* Global napi variables */
	struct bh_struct *bh;
	unsigned long napi_state;
	int (*poll)(struct napi_struct *napi, int weight);
};

struct work_priv {
	struct work_struct	bh;
	struct bh_struct	*bh_s;
};

struct tasklet_priv {
	struct tasklet_struct	bh;
	struct bh_struct	*bh_s;
};

struct cpu_affinity_ctrl_info {
	int cpu[TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE];
	int curr_cpu;
	int mid;
	int high;
	u32 state;
	int idx;
};

struct io_saturatioin_ctrl_info {
	bool saturated;
	int saturation_cnt;
	int saturation_trigger_threshold;
};

struct bh_struct {
	struct list_head list;
	struct slsi_dev *sdev;
	struct hip_priv *hip_priv;

	enum bh_type_t type;
	int irq;

	union {
		struct napi_priv napi;
		struct tasklet_priv tasklet;
		struct work_priv work;
	} bh_priv;

	/**
	 * These are optional fields set when cpu affinity control and io saturation detection is required
	 * for the registered bh. register_cpu_affinity_control and register_io_saturation_control are used
	 * to register control info. unregister_cpu_affinity_control and unregister_io_saturation_control
	 * are used to unregister control info.
	 */
	struct cpu_affinity_ctrl_info *cpu_affinity;
	struct io_saturatioin_ctrl_info *io_saturation;

	bool override_timer_start;
	unsigned long start_time;
#ifndef CONFIG_SCSC_WLAN_TX_API_V2
	struct tx_struct *tx;
#endif
	void *irq_affinity_client;
};

struct rps_ctrl_info {
	char rps[TRAFFIC_MON_CLIENT_MAX_NUM_OF_STATE][RPS_MAP_LEN];
	int mid;
	int high;
	u32 state;
};

#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
struct napi_ctrl_info {
	int mid;
	int high;
	u32 state;
};
#endif

static __always_inline struct hip_priv *slsi_lbm_get_hip_priv_from_napi(struct napi_struct *napi)
{
	struct napi_cpu_info *cpu_info = container_of(napi, struct napi_cpu_info, napi_instance);

	return cpu_info->priv->bh->hip_priv;
}

static __always_inline struct hip_priv *slsi_lbm_get_hip_priv_from_work(struct work_struct *data)
{
	struct work_priv        *work_priv = container_of(data, struct work_priv, bh);

	return work_priv->bh_s->hip_priv;
}

#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
int slsi_find_proper_cpu(struct slsi_dev *sdev, struct bh_struct *bh, int state, enum napi_idx idx, int cl_idx, cpumask_t *except_cpu);
int slsi_lbm_set_cpu(struct slsi_dev *sdev);
#endif
void slsi_lbm_init(struct slsi_dev *sdev);
void slsi_lbm_deinit(struct slsi_dev *sdev);

int slsi_lbm_set_property(struct slsi_dev *sdev);

int slsi_lbm_netdev_activate(struct slsi_dev *sdev, struct net_device *dev);
int slsi_lbm_netdev_deactivate(struct slsi_dev *sdev, struct net_device *dev, struct netdev_vif *ndev_vif);

struct bh_struct *slsi_lbm_register_napi(struct slsi_dev *sdev, int (*napi_poll)(struct napi_struct *, int),
					 int irq, int idx);
struct bh_struct *slsi_lbm_register_threaded_napi(struct slsi_dev *sdev, int (*napi_poll)(struct napi_struct *, int),
								int irq, int idx);
struct bh_struct *slsi_lbm_register_tasklet(struct slsi_dev *sdev, void (*tasklet_func)(unsigned long data), int irq);
struct bh_struct *slsi_lbm_register_workqueue(struct slsi_dev *sdev, void (*workqueue_func)(struct work_struct *data),
					      int irq);
struct cpu_affinity_ctrl_info *slsi_lbm_register_cpu_affinity_control(struct bh_struct *bh, int idx);
struct io_saturatioin_ctrl_info *slsi_lbm_register_io_saturation_control(struct bh_struct *bh);
struct rps_ctrl_info *slsi_lbm_register_rps_control(struct net_device *dev, const int mid, const int high);
#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
struct napi_ctrl_info *slsi_lbm_register_netif_napi_control(struct net_device *dev);
#endif

int slsi_lbm_unregister_bh(struct bh_struct *bh);
void slsi_lbm_unregister_cpu_affinity_control(struct slsi_dev *sdev, struct bh_struct *bh);
void slsi_lbm_unregister_io_saturation_control(struct bh_struct *bh);
#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
void slsi_lbm_unregister_netif_napi_control(struct net_device *dev);
#endif
void slsi_lbm_unregister_rps_control(struct net_device *dev);
void slsi_lbm_state_change_for_affinity(struct bh_struct *bh, u32 state, int force_cpu);

int slsi_lbm_run_bh(struct bh_struct *bh);

#if defined(CONFIG_SLSI_TRAFFIC_MON_FOR_NAN)
void slsi_set_saturation_trigger_threshold(uint val);
uint slsi_get_saturation_trigger_threshold(void);
#endif

#ifdef CONFIG_SCSC_WLAN_CPUHP_MONITOR
int slsi_lbm_cpuhp_online_cb(int cpu, void *data);
int slsi_lbm_cpuhp_offline_cb(int cpu, void *data);
#endif
#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
void push_netif_napi_event(struct net_device *dev, u32 state, enum netif_napi_reason reason);
#endif

void slsi_lbm_freeze(void);
void slsi_lbm_setup(struct bh_struct *bh);

#ifndef CONFIG_SCSC_WLAN_TX_API_V2
void slsi_lbm_disable_tx_napi(void);
void slsi_lbm_enable_tx_napi(void);
#endif

unsigned int slsi_lbm_get_napi_cpu(int idx, u32 state);
#endif	/* __LOAD_BALANCE_H__ */

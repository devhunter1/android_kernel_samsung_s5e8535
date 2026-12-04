// SPDX-License-Identifier: <SPDX License Expression>
/*****************************************************************************
 *
 * Copyright (c) 2025 - 2025 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/

#include <linux/netdevice.h>
#include <linux/skbuff.h>
#include <linux/smp.h>
#include <linux/net.h>
#include <linux/list_sort.h>
#include <linux/cpufreq.h>
#include <net/sch_generic.h>
#include "scsc_mx_module.h"
#include IN_SCSC_INC(scsc_warn.h)

#include <soc/samsung/exynos_pm_qos.h>
#include <soc/samsung/freq-qos-tracer.h>
#include <soc/samsung/cal-if.h>

#include "tx_api.h"
#include "netif.h"
#include "hip.h"
#include "mgt.h"
#include "mlme.h"
#include "tx.h"
#include "txbp_v2.h"
#include "mbulk.h"
#include "tdls_manager.h"
#include "dev.h"

#ifdef CONFIG_SLSI_WLAN_LPC
#include "local_packet_capture.h"
unsigned int lpc_tx_tag_index;
#endif

#ifdef CONFIG_SCSC_WLAN_HIP5_LITE
static unsigned int txbp_v2_netdevice_queue_length = 512;
#else
static unsigned int txbp_v2_netdevice_queue_length = 4000;
#endif
module_param(txbp_v2_netdevice_queue_length, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(txbp_v2_netdevice_queue_length,
		"Network device transmission queue length. "
		"This parameter sets the maximum number of packets that can be queued for transmission at any given time. "
		"A higher value allows more packets to be buffered before being transmitted, which can help with high-throughput scenarios but may increase latency. "
		"A lower value reduces buffering and can help with low-latency requirements but may lead to packet drops under heavy load. "
		"Default: 4000. Recommended range: 256 - tx_slots(# of Mbulks).");

static unsigned int txbp_v2_tx_cpu_qos_low[SLSI_TXBP_V2_NUM_OF_NAPI_INSTANCES] = {0xffffffff, 0xffffffff};
module_param_array(txbp_v2_tx_cpu_qos_low, uint, NULL, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(txbp_v2_tx_cpu_qos_low,
		"CPU affinity mask for TX NAPI instances under low throughput conditions. "
		"Each array element corresponds to a specific NAPI instance (indexed 0 to 1). "
		"This parameter controls which CPUs are allowed to handle transmission (TX) NAPI processing during periods of low network traffic. "
		"Default: 0xffffffff for all instances (all CPUs). Adjusting these masks can help optimize power consumption during light workloads.");

#ifdef CONFIG_SCSC_WLAN_HIP5_LITE
static unsigned int txbp_v2_tx_cpu_qos_high[SLSI_TXBP_V2_NUM_OF_NAPI_INSTANCES] = {BIT(5), BIT(6)};
#else
static unsigned int txbp_v2_tx_cpu_qos_high[SLSI_TXBP_V2_NUM_OF_NAPI_INSTANCES] = {BIT(7), BIT(8)};
#endif
module_param_array(txbp_v2_tx_cpu_qos_high, uint, NULL, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(txbp_v2_tx_cpu_qos_high,
		"CPU affinity mask for TX NAPI instances under high throughput conditions. "
		"Each array element corresponds to a specific NAPI instance (indexed 0 to 1). "
		"This parameter controls which CPUs are allowed to handle transmission (TX) NAPI processing during periods of high network traffic. "
		"Default: BIT(7), BIT(8) (CPUs 7,8) targeting high-performance cores for optimal throughput. "
		"Adjusting these masks can help direct intensive networking workloads to specific CPUs.");

static unsigned int txbp_v2_conf_manager_interval_ms = 200;
module_param(txbp_v2_conf_manager_interval_ms, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(txbp_v2_conf_manager_interval_ms,
		"Configuration manager operation interval in milliseconds. "
		"This parameter sets how frequently the configuration manager runs or checks for updates. "
		"It controls the timing aspect of the driver's behavior related to configuration management. "
		"The default value is 200 milliseconds, which is suitable for most scenarios. "
		"A lower value (e.g., 100ms) results in more frequent checks but increases CPU usage. "
		"A higher value (e.g., 500ms) reduces overhead but may lead to stale configurations. "
		"Recommended range: 100-500 milliseconds. Adjust based on system constraints and desired responsiveness.");

static unsigned int txbp_v2_min_pps = 1;
module_param(txbp_v2_min_pps, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(txbp_v2_min_pps,
		"Sets the minimum packet transmission rate in packets per second (pps). "
		"This parameter is used to avoid zero weight when there are pending packets in the queue "
		"but the initial transmission rate is zero.");

static unsigned int txbp_v2_min_mbps = 1;
module_param(txbp_v2_min_mbps, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(txbp_v2_min_mbps,
		"Sets the minimum packet transmission rate in megabits per second (mbps). "
		"This parameter is used to avoid zero weight when there are pending packets in the queue "
		"but the initial transmission rate is zero.");

#ifdef CONFIG_SCSC_WLAN_HIP5_LITE
static unsigned int txbp_v2_perf_cpu_affinity_threshold_mbps = 400;
#else
static unsigned int txbp_v2_perf_cpu_affinity_threshold_mbps = 1000;
#endif
module_param(txbp_v2_perf_cpu_affinity_threshold_mbps, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(txbp_v2_perf_cpu_affinity_threshold_mbps,
		"Sets the throughput threshold in megabits per second (Mbps) to determine CPU affinity for performance optimization. "
		"If the throughput is below this threshold, the low-performance CPU affinity configuration (`txbp_v2_tx_cpu_qos_low`) will be used. "
		"Otherwise, the high-performance CPU affinity configuration (`txbp_v2_tx_cpu_qos_high`) will be applied. "
		"Default: 1000 Mbps.");

#ifdef CONFIG_SCSC_WLAN_HIP5_LITE
static unsigned int txbp_v2_low_mid_perf_qos_threshold_mbps = 100;
#else
static unsigned int txbp_v2_low_mid_perf_qos_threshold_mbps = 250;
#endif
module_param(txbp_v2_low_mid_perf_qos_threshold_mbps, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(txbp_v2_low_mid_perf_qos_threshold_mbps,
		"Throughput threshold in Mbps for transition between LOW and LOW_MID QoS states. "
		"When throughput exceeds this value, the system transitions from LOW to LOW_MID QoS state. "
		"This affects CPU frequency scaling and other performance parameters. "
		"Default: 250 Mbps.");

#ifdef CONFIG_SCSC_WLAN_HIP5_LITE
static unsigned int txbp_v2_mid_perf_qos_threshold_mbps = 200;
#else
static unsigned int txbp_v2_mid_perf_qos_threshold_mbps = 500;
#endif
module_param(txbp_v2_mid_perf_qos_threshold_mbps, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(txbp_v2_mid_perf_qos_threshold_mbps,
		"Throughput threshold in Mbps for transition between LOW_MID and MID QoS states. "
		"When throughput exceeds this value, the system transitions from LOW_MID to MID QoS state. "
		"Default: 500 Mbps.");

#ifdef CONFIG_SCSC_WLAN_HIP5_LITE
static unsigned int txbp_v2_mid_high_perf_qos_threshold_mbps = 300;
#else
static unsigned int txbp_v2_mid_high_perf_qos_threshold_mbps = 750;
#endif
module_param(txbp_v2_mid_high_perf_qos_threshold_mbps, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(txbp_v2_mid_high_perf_qos_threshold_mbps,
		"Throughput threshold in Mbps for transition between MID and MID_HIGH QoS states. "
		"When throughput exceeds this value, the system transitions from MID to MID_HIGH QoS state. "
		"Default: 750 Mbps.");

#ifdef CONFIG_SCSC_WLAN_HIP5_LITE
static unsigned int txbp_v2_high_perf_qos_threshold_mbps = 400;
#else
static unsigned int txbp_v2_high_perf_qos_threshold_mbps = 1000;
#endif
module_param(txbp_v2_high_perf_qos_threshold_mbps, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(txbp_v2_high_perf_qos_threshold_mbps,
		"Throughput threshold in Mbps for transition between MID_HIGH and HIGH QoS states. "
		"When throughput exceeds this value, the system transitions to the highest performance state. "
		"Default: 1000 Mbps.");

static unsigned int txbp_v2_fake_tput_mbps = 0;
module_param(txbp_v2_fake_tput_mbps, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(txbp_v2_fake_tput_mbps,
		"Generates synthetic throughput values in Mbps for testing the configuration manager. "
		"This parameter is for debugging and performance tuning only. "
		"Default: 0 (disabled).");

/**
 * Base weight each Access Category (AC)
 * [0] = BE (Best Effort): 15 default
 * [1] = BK (Background): 5 default
 * [2] = VI (Video): 35 default
 * [3] = VO (Voice): 50 default
 */
static unsigned int txbp_v2_ac_base_weight[SLSI_TXBP_V2_NUM_OF_AC] = {15, 5, 35, 50};
module_param_array(txbp_v2_ac_base_weight, uint, NULL, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(
	txbp_v2_ac_base_weight,
	"The default transmission weight assigned to each Access Category (AC)"
	"reflecting its priority in normal conditions. Higher-priority ACs (e.g., VO, VI) get larger base weights."
	"Default: [15, 5, 35, 50]");

/**
 * Calculate bonus weight with delay
 * [0] = BE (Best Effort): 6 default
 * [1] = BK (Background): 14 default
 * [2] = VI (Video): 4 default
 * [3] = VO (Voice): 2 default
 */
static unsigned int txbp_v2_schedule_weight_scale[SLSI_TXBP_V2_NUM_OF_AC] = {6, 14, 4, 2};
module_param_array(txbp_v2_schedule_weight_scale, uint, NULL, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(txbp_v2_schedule_weight_scale,
	"A scaling factor used to convert delay (in ms) into an additional bonus weight."
	"Array elements correspond to [BE, BK, VI, VO] access categories. "
	"Smaller scale values make delay impact the weight more strongly, allowing delayed packets to gain priority high."
	"Default: [6, 14, 4, 2].");

static unsigned int txbp_v2_weight_offset = 16;
module_param(txbp_v2_weight_offset, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(txbp_v2_weight_offset,
		"Offset for weight calculation. "
		"An offset was added to prevent the weight from being zero when queue length bigger than zero and equal to COD. ");

struct slsi_txbp_v2_global txbp_v2_global;

#if defined(CONFIG_SLSI_TRAFFIC_MON_FOR_NAN)
static bool set_lower_qos_threshold_for_nan = true;
module_param(set_lower_qos_threshold_for_nan, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(set_lower_qos_threshold_for_nan, "set lower qos threshold for nan");
#endif

/**
 * Access category-specific service delays (in milliseconds)
 * Each delay in Array may potentially exceed the weight of the next access category.
 * Delay calculation:
 * Subtract the current access category's weight from the next access category's weight,
 * and then multiply the result by the current access category's scale.
 * [0] = BE (Best Effort): 120ms default (VI - BE) * BE scale
 * [1] = BK (Background): 140ms default (BE - BK) * BK scale
 * [2] = VI (Video): 60ms default (VO - VI) * VI scale
 * [3] = VO (Voice): 20ms default
 */
static unsigned int txbp_v2_schedule_deadline_ms[SLSI_TXBP_V2_NUM_OF_AC] = {120, 140, 60, 20};

/* Host tag - Wrap around counter
 * to be incremented for every ma_unitdata_req.
 */
u16 host_tag_ma_unitdata_req = 0;

/**
* get_device_type - Determine the network device type for TX backpressure management
* @dev: Pointer to the network device to classify
*
* This function examines the network device's virtual interface (VIF) properties
* to determine its type for TX backpressure classification and scheduling.
* Device types are used to track active interfaces and apply appropriate
* transmission policies based on concurrent interface combinations.
*
* The function categorizes devices into:
* - STA: Standard station/client interface (WLAN)
* - P2P: Peer-to-peer group interface
* - MHS: Mobile Hotspot (AP or AP_VLAN) interface
* - NAN: Neighbor Awareness Networking interface
* - NONE: Unknown or unclassified interface type
*
* Return: The interface type as a slsi_txbp_v2_active_netdev enumeration value
*/
__always_inline static enum slsi_txbp_v2_active_netdev get_device_type(struct net_device *dev)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);

	if (SLSI_IS_VIF_INDEX_WLAN(ndev_vif))
		return SLSI_TXBP_V2_NETDEV_STA;
	else if ((ndev_vif->iftype == NL80211_IFTYPE_P2P_CLIENT) || (ndev_vif->iftype == NL80211_IFTYPE_P2P_GO))
		return SLSI_TXBP_V2_NETDEV_P2P;
	else if (SLSI_IS_VIF_INDEX_MHS(ndev_vif->sdev, ndev_vif))
		return SLSI_TXBP_V2_NETDEV_MHS;
	else if (ndev_vif->vif_type == SLSI_NAN_VIF_TYPE_NDP)
		return SLSI_TXBP_V2_NETDEV_NAN;
	else
		return SLSI_TXBP_V2_NETDEV_NONE;
}

/**
 * slsi_txbp_v2_set_queue_state_bit - Sets specified bits in the queue state
 * @napi_queue: Pointer to the NAPI queue structure
 * @mask: Bit mask of the state bits to set
 *
 * This function sets the specified bits in the queue state field while
 * preserving all other bits.
 */
__always_inline static void slsi_txbp_v2_set_queue_state_bit(struct slsi_txbp_v2_napi_queue *napi_queue, unsigned char mask)
{
	napi_queue->q_state |= mask;
}

/**
 * slsi_txbp_v2_clear_queue_state_bit - Clears specified bits in the queue state
 * @napi_queue: Pointer to the NAPI queue structure
 * @mask: Bit mask of the state bits to clear
 *
 * This function clears the specified bits in the queue state field while
 * preserving all other bits.
 */
__always_inline static void slsi_txbp_v2_clear_queue_state_bit(struct slsi_txbp_v2_napi_queue *napi_queue, unsigned char mask)
{
	napi_queue->q_state &= ~mask;
}

/**
 * slsi_txbp_v2_test_queue_state_bit - Tests if specified bits are set in the queue state
 * @napi_queue: Pointer to the NAPI queue structure
 * @mask: Bit mask of the state bits to test
 *
 * This function checks if any of the bits specified in the mask are set
 * in the queue state field.
 *
 * Return: true if any of the specified bits are set, false otherwise
 */
__always_inline static bool slsi_txbp_v2_test_queue_state_bit(struct slsi_txbp_v2_napi_queue *napi_queue, unsigned char mask)
{
	return (napi_queue->q_state & mask) > 0;
}

/**
 * slsi_txbp_v2_napi_affinity_set - Set CPU affinity for a NAPI thread
 * @napi: Pointer to the NAPI structure to set affinity for
 * @cpus: Bitmask of CPUs to allow this NAPI to run on
 *
 * This function configures CPU affinity for a NAPI polling thread used in
 * the max weight scheduler. It translates the provided CPU bitmask into
 * a cpumask and applies it to the NAPI thread to optimize performance
 * and load distribution across available CPUs.
 *
 * Return: 0 on success, negative error code on failure:
 *         -ENOMEM if unable to allocate CPU mask
 *         Other errors from set_cpus_allowed_ptr()
 */
static int slsi_txbp_v2_napi_affinity_set(struct napi_struct *napi, unsigned int cpus)
{
	struct task_struct *task = napi->thread;
	cpumask_var_t mask;
	int cpu;
	int ret = -ENOMEM;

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

/**
 * Format: "wlan0\n"
 */
#define STATISTICS_STRING_SIZE_INTERFACE_NAME	(IFNAMSIZ+1)

/**
 * Format: "Q00 pps:4294967295 mbps:4294967295 cod:9999\n" = 44
 */
#define STATISTICS_STRING_SIZE_QUEUE		(44 * SLSI_TXBP_V2_NUM_OF_DATA_QUEUE)

/**
 * Format: "Global mbps:4294967295 cod:9999 " = 32
 */
#define STATISTICS_STRING_SIZE_GLOBAL		(32)

/**
 * Format: "NAPI: High " = 11
 */
#define STATISTICS_STRING_NAPI_AFFINITY_MODE	(11)

/**
 * Format: "QOS: MID-High\n = 14"
 */
#define STATISTICS_STRING_QOS_MODE		(14)

#define STATISTICS_STRING_SIZE			(((STATISTICS_STRING_SIZE_INTERFACE_NAME + STATISTICS_STRING_SIZE_QUEUE) * CONFIG_SCSC_WLAN_MAX_INTERFACES) + STATISTICS_STRING_SIZE_GLOBAL + STATISTICS_STRING_NAPI_AFFINITY_MODE + STATISTICS_STRING_QOS_MODE)

#define FLOW_ID_U16_LOW_MASK			(0x00ff)
#define FLOW_ID_U16_HIGH_MASK			(0xff00)

/**
 * slsi_txbp_v2_update_napi_affinity - Update NAPI thread CPU affinity based on traffic load
 * @mbps: Current system throughput in megabits per second
 *
 * This function iterates through all NAPI instances and updates their CPU affinity settings
 * based on the current system throughput level:
 *   - When throughput is below txbp_v2_perf_cpu_affinity_threshold_mbps, applies
 *     power-efficient CPU affinity mappings (txbp_v2_tx_cpu_qos_low)
 *   - When throughput is above the threshold, applies performance-oriented CPU
 *     affinity mappings (txbp_v2_tx_cpu_qos_high)
 *
 * Only updates the affinity when the preferred mapping has changed.
 *
 * Context: Called from `slsi_txbp_v2_conf_manager` when throughput changes significantly
 */
static void slsi_txbp_v2_update_napi_affinity(unsigned int mbps)
{
	const enum slsi_txbp_v2_napi_mode napi_mode = (mbps < txbp_v2_perf_cpu_affinity_threshold_mbps ?
						       SLSI_TXBP_V2_NAPI_MODE_LOW :
						       SLSI_TXBP_V2_NAPI_MODE_HIGH);
	int napi_idx = 0;

	if (txbp_v2_global.napi_mode == napi_mode) {
		return;
	}
	txbp_v2_global.napi_mode = napi_mode;
	SLSI_INFO_NODEV("Tput=%u , Napi Mode=%d\n", mbps, napi_mode);
	for (napi_idx = 0; napi_idx < SLSI_TXBP_V2_NUM_OF_NAPI_INSTANCES; napi_idx++) {
		unsigned int preferred_cpu_affinity_map = 0;
		struct slsi_txbp_v2_napi *napi = NULL;

		if (napi_mode == SLSI_TXBP_V2_NAPI_MODE_LOW)
			preferred_cpu_affinity_map = txbp_v2_tx_cpu_qos_low[napi_idx];
		else
			preferred_cpu_affinity_map = txbp_v2_tx_cpu_qos_high[napi_idx];

		napi = &txbp_v2_global.napi[napi_idx];
		napi->preferred_cpu_affinity_map = preferred_cpu_affinity_map;
		slsi_txbp_v2_napi_affinity_set(&napi->instance, preferred_cpu_affinity_map);
	}
}

/**
 * slsi_txbp_v2_update_cpu_freq_policy - Update CPU frequency policy based on throughput
 * @mbps: Current system throughput in megabits per second
 *
 * This function determines the appropriate QoS level based on current throughput
 * and updates the CPU frequency policy accordingly:
 *   - LOW: Uses minimum CPU frequency (lowest entry in frequency table)
 *   - LOW_MID: Uses 25% up the CPU frequency table
 *   - MID: Uses 50% up the CPU frequency table
 *   - MID_HIGH: Uses 75% up the CPU frequency table
 *   - HIGH: Uses maximum CPU frequency (highest entry in frequency table)
 *
 * For each QoS level, it iterates through the CPU frequency policy list and
 * updates the frequency request accordingly.
 *
 * Context: Called from `slsi_txbp_v2_conf_manager` when throughput changes significantly
 */
static void slsi_txbp_v2_update_cpu_freq_policy(unsigned int mbps)
{
	enum slsi_txbp_v2_qos new_qos = SLSI_TXBP_V2_QOS_INIT;
	struct slsi_txbp_v2_cpu_freq_policy *cpu_freq_policy = NULL;

	if (mbps < txbp_v2_low_mid_perf_qos_threshold_mbps)
		new_qos = SLSI_TXBP_V2_QOS_LOW;
	else if (mbps < txbp_v2_mid_perf_qos_threshold_mbps)
		new_qos = SLSI_TXBP_V2_QOS_LOW_MID;
	else if (mbps < txbp_v2_mid_high_perf_qos_threshold_mbps)
		new_qos = SLSI_TXBP_V2_QOS_MID;
	else if (mbps < txbp_v2_high_perf_qos_threshold_mbps)
		new_qos = SLSI_TXBP_V2_QOS_MID_HIGH;
	else
		new_qos = SLSI_TXBP_V2_QOS_HIGH;

	if (txbp_v2_global.qos == new_qos)
		return;
	txbp_v2_global.qos = new_qos;
	list_for_each_entry(cpu_freq_policy, &txbp_v2_global.cpu_freq_policy_list, list) {
		int max_idx = 0;

		switch (txbp_v2_global.qos) {
			case SLSI_TXBP_V2_QOS_INIT:
			case SLSI_TXBP_V2_QOS_LOW:
				max_idx = cpufreq_frequency_table_get_index(cpu_freq_policy->policy,
									    cpu_freq_policy->policy->max);
				max_idx = max_idx * 0 / 4; /* Low freq */
				freq_qos_update_request(&cpu_freq_policy->qos_req,
							cpu_freq_policy->policy->freq_table[max_idx].frequency);
			break;
			case SLSI_TXBP_V2_QOS_LOW_MID:
				max_idx = cpufreq_frequency_table_get_index(cpu_freq_policy->policy,
									    cpu_freq_policy->policy->max);
				max_idx = max_idx * 1 / 4; /* Low Mid freq */
				freq_qos_update_request(&cpu_freq_policy->qos_req,
							cpu_freq_policy->policy->freq_table[max_idx].frequency);
			break;
			case SLSI_TXBP_V2_QOS_MID:
				max_idx = cpufreq_frequency_table_get_index(cpu_freq_policy->policy,
									    cpu_freq_policy->policy->max);
				max_idx = max_idx * 2 / 4; /* Mid freq */
				freq_qos_update_request(&cpu_freq_policy->qos_req,
							cpu_freq_policy->policy->freq_table[max_idx].frequency);
			break;
			case SLSI_TXBP_V2_QOS_MID_HIGH:
				max_idx = cpufreq_frequency_table_get_index(cpu_freq_policy->policy,
									    cpu_freq_policy->policy->max);
				max_idx = max_idx * 3 / 4; /* Mid High freq */
				freq_qos_update_request(&cpu_freq_policy->qos_req,
							cpu_freq_policy->policy->freq_table[max_idx].frequency);
			break;
			case SLSI_TXBP_V2_QOS_HIGH:
				max_idx = cpufreq_frequency_table_get_index(cpu_freq_policy->policy,
									    cpu_freq_policy->policy->max);
				max_idx = max_idx * 4 / 4; /* High freq */
				freq_qos_update_request(&cpu_freq_policy->qos_req,
							cpu_freq_policy->policy->freq_table[max_idx].frequency);
			break;
		}
	}
}

/**
 * slsi_txbp_v2_update_ac_mod - Update Maximum Outstanding Data limits for access categories
 * @netdev: Pointer to the network device context to update
 *
 * This function tunes the Maximum Outstanding Data (MOD) limit at the access category level
 * based on which access categories are currently active on the specified network device.
 *
 * For each access category, it:
 *   - Checks which ACs are active on the device (BE, BK, VI, VO)
 *   - Sets appropriate MOD limits based on these combinations
 *
 * Different traffic types require different MOD limits:
 *   - Higher priority for latency-sensitive traffic (VO/VI)
 *   - Higher capacity for throughput-focused traffic (BE/BK)
 *   - Balanced allocation when multiple ACs are active simultaneously
 *
 * Context: Called after netdev MOD updates when access category activity changes
 */
static void slsi_txbp_v2_update_ac_mod(struct slsi_txbp_v2_netdev *netdev)
{
	/**
	 * @note Ideally we do not want to control MOD.
	 * We have this function to help FW balance traffic
	 */
	switch (netdev->active_ac) {
		case SLSI_TXBP_V2_AC_NONE:
		break;
		case SLSI_TXBP_V2_AC_BE:
#if 0
			example)
			atomic_set(&netdev->access_category[SLSI_TRAFFIC_Q_BE], be_mod);
#endif
		break;
		case SLSI_TXBP_V2_AC_BK:
		break;
		case SLSI_TXBP_V2_AC_BE_BK:
#if 0
			example)
			atomic_set(&netdev->access_category[SLSI_TRAFFIC_Q_BE], be_mod);
			atomic_set(&netdev->access_category[SLSI_TRAFFIC_Q_BK], bk_mod);
#endif
		break;
		case SLSI_TXBP_V2_AC_VI:
		break;
		case SLSI_TXBP_V2_AC_BE_VI:
		break;
		case SLSI_TXBP_V2_AC_BK_VI:
		break;
		case SLSI_TXBP_V2_AC_BE_BK_VI:
		break;
		case SLSI_TXBP_V2_AC_VO:
		break;
		case SLSI_TXBP_V2_AC_BE_VO:
		break;
		case SLSI_TXBP_V2_AC_BK_VO:
		break;
		case SLSI_TXBP_V2_AC_BE_BK_VO:
		break;
		case SLSI_TXBP_V2_AC_VI_VO:
		break;
		case SLSI_TXBP_V2_AC_BE_VI_VO:
		break;
		case SLSI_TXBP_V2_AC_BK_VI_VO:
		break;
		case SLSI_TXBP_V2_AC_ALL:
		break;
	}
}

/**
 * slsi_txbp_v2_update_mod - Update Maximum Outstanding Data limits
 *
 * This function updates the Maximum Outstanding Data (MOD) limits at both
 * network device and access category levels. MOD controls the number of packets
 * in flight to the WiFi firmware, balancing throughput and resource utilization.
 *
 * The function performs two main tasks:
 * 1. Device level: Evaluates the global active network device combination
 *    (STA, P2P, MHS, NAN) and sets appropriate device-level MOD limits
 * 2. Access category level: For each device, calls slsi_txbp_v2_update_ac_mod()
 *    to update MOD limits for each active access category (BE, BK, VI, VO)
 *
 * Different network configurations and traffic types require different MOD limits:
 *   - Higher MOD for single active interfaces to maximize throughput
 *   - Lower MOD for multiple concurrent interfaces to ensure fair bandwidth sharing
 *   - Different MOD values for different access categories based on QoS requirements
 *
 * Context: Called from `slsi_txbp_v2_conf_manager` when network activity state changes
 */
static void slsi_txbp_v2_update_mod(void)
{
	/**
	 * @note Ideally we do not want to control MOD.
	 * We have this function to help FW balance traffic
	 */
	struct slsi_txbp_v2_netdev *netdev = NULL;

	list_for_each_entry(netdev, &txbp_v2_global.netdev_list, list) {
		switch (txbp_v2_global.active_netdev) {
			case SLSI_TXBP_V2_NETDEV_NONE:
			break;
			case SLSI_TXBP_V2_NETDEV_STA:
#if 0
				example)
				if (get_device_type(netdev->dev) == SLSI_TXBP_V2_NETDEV_STA) {
					setup cod for sta for SLSI_TXBP_V2_NETDEV_STA
				}
#endif
			break;
			case SLSI_TXBP_V2_NETDEV_P2P:
			break;
			case SLSI_TXBP_V2_NETDEV_STA_P2P:
#if 0
				example)
				if (get_device_type(netdev->dev) == SLSI_TXBP_V2_NETDEV_STA) {
					setup cod for sta for SLSI_TXBP_V2_NETDEV_STA_P2P
				}
				if (get_device_type(netdev->dev) == SLSI_TXBP_V2_NETDEV_P2P) {
					setup cod for p2p for SLSI_TXBP_V2_NETDEV_STA_P2P
				}
#endif
			break;
			case SLSI_TXBP_V2_NETDEV_MHS:
			break;
			case SLSI_TXBP_V2_NETDEV_STA_MHS:
			break;
			case SLSI_TXBP_V2_NETDEV_P2P_MHS:
			break;
			case SLSI_TXBP_V2_NETDEV_STA_P2P_MHS:
			break;
			case SLSI_TXBP_V2_NETDEV_NAN:
			break;
			case SLSI_TXBP_V2_NETDEV_STA_NAN:
			break;
			case SLSI_TXBP_V2_NETDEV_P2P_NAN:
			break;
			case SLSI_TXBP_V2_NETDEV_STA_P2P_NAN:
			break;
			case SLSI_TXBP_V2_NETDEV_MHS_NAN:
			break;
			case SLSI_TXBP_V2_NETDEV_STA_MHS_NAN:
			break;
			case SLSI_TXBP_V2_NETDEV_P2P_MHS_NAN:
			break;
			case SLSI_TXBP_V2_NETDEV_ALL:
			break;
		}
		slsi_txbp_v2_update_ac_mod(netdev);
	}
}

/**
 * slsi_txbp_v2_conf_manager - Manage NAPI configuration based on traffic conditions
 * @work: Pointer to work_struct that scheduled this function
 *
 * This function runs periodically and manages various aspects of the max weight
 * scheduling system based on current traffic conditions:
 *   1. Collects statistics from all queues across all network devices
 *   2. Updates PPS (packets per second) and MBPS (megabits per second) metrics
 *   3. Calls slsi_txbp_v2_update_napi_affinity to adjust NAPI thread CPU affinity
 *   4. Updates QoS state (Low/Low-Mid/Mid/Mid-High/High) and calls slsi_txbp_v2_update_cpu_freq_policy
 *      to adjust CPU frequency policy
 *   5. Update maximum outstanding data based on
 *      active network interface and active access category of each network interface.
 *   6. Logs statistics to kernel log at a rate-limited interval
 *
 * The function reschedules itself if the configuration manager is still active.
 * CPU affinity and frequency are dynamically adjusted to balance power consumption
 * and performance based on the current traffic load.
 *
 * Context: Process context from a workqueue
 */
static void slsi_txbp_v2_conf_manager(struct work_struct *work)
{
	struct slsi_txbp_v2_netdev *netdev = NULL;
	unsigned int pps = 0;
	unsigned int mbps = 0;
	unsigned char active_netdev = 0;
	static char statistics_string[STATISTICS_STRING_SIZE];
	static int statistics_string_offset = 0;
	static int buffer_size = sizeof(statistics_string);

	memset(statistics_string, 0, sizeof(statistics_string));

	/**
	 * Statistics Collection:
	 * - For each network device, gather and update queue statistics.
	 * - Calculate pps and mbps for each queue, applying minimum thresholds.
	 * - Sum up the total mbps across all queues.
	 */
	read_lock_bh(&txbp_v2_global.netdev_list_lock);
	list_for_each_entry(netdev, &txbp_v2_global.netdev_list, list) {
		unsigned int ac = 0;
		unsigned int session = 0;
		unsigned char active_ac = 0;
		unsigned int netdev_pps = 0;
		unsigned int netdev_mbps = 0;

		if (buffer_size > statistics_string_offset)
			statistics_string_offset += snprintf(statistics_string + statistics_string_offset, buffer_size - statistics_string_offset, "%s ", netdev->dev->name);
		for(ac = 0 ; ac < SLSI_TXBP_V2_NUM_OF_AC ; ac++) {
			unsigned int ac_pps = 0;
			unsigned int ac_mbps = 0;

			for(session = 0 ; session < SLSI_TXBP_V2_XPS_SESSION ; session++) {
				int qidx = SLSI_TXBP_V2_AC_SESSION_TO_QUEUE_MAPPING(ac, session);
				struct slsi_txbp_v2_napi_queue *napi_queue = NULL;
				u64 bytes_to_mbits = 0;

				napi_queue = &netdev->napi_queue[qidx];

				/* Calculate packets per second, ensuring minimum threshold */
				napi_queue->stats.pps = napi_queue->packets_sent * 1000 / txbp_v2_conf_manager_interval_ms;
				netdev_pps += napi_queue->stats.pps;
				ac_pps += napi_queue->stats.pps;
				pps += napi_queue->stats.pps;
				if (napi_queue->stats.pps < txbp_v2_min_pps)
					napi_queue->stats.pps = txbp_v2_min_pps;
				napi_queue->packets_sent = 0;

				/* Calculate throughput in megabits per second, ensuring minimum threshold */
				bytes_to_mbits = SLSI_TXBP_V2_BYTES_TO_MBITS(napi_queue->bytes_sent);
				napi_queue->stats.mbps = bytes_to_mbits * 1000 / txbp_v2_conf_manager_interval_ms;
				netdev_mbps += napi_queue->stats.mbps;
				ac_mbps += napi_queue->stats.mbps;
				mbps += napi_queue->stats.mbps;
				if (napi_queue->stats.mbps < txbp_v2_min_mbps)
					napi_queue->stats.mbps = txbp_v2_min_mbps;
				napi_queue->bytes_sent = 0;

				/* Append queue statistics to the log string */
				if (buffer_size > statistics_string_offset)
					statistics_string_offset += snprintf(statistics_string + statistics_string_offset,
									     buffer_size - statistics_string_offset,
									     "Q%2u pps:%u mbps:%u cod:%d\n",
									     qidx, napi_queue->stats.pps, napi_queue->stats.mbps, atomic_read(&napi_queue->stats.cod));
			}
			netdev->access_category[ac].stats.pps = ac_pps;
			netdev->access_category[ac].stats.mbps = ac_mbps;
			/*
			* Track active access categories (BE, BK, VI, VO)
			* Each access category has SLSI_TXBP_V2_XPS_SESSION queues
			* Check the first queue of each AC to determine if the AC is active
			*/
			if (jiffies_to_msecs(jiffies - netdev->access_category[ac].stats.submit_time) < SLSI_TXBP_V2_AC_ACTIVE_MS) {
				/* Set the corresponding bit in active_ac bitmap (BE=bit0, BK=bit1, VI=bit2, VO=bit3) */
				active_ac |= BIT(ac);
			}
		}
		netdev->stats.pps = netdev_pps;
		netdev->stats.mbps = netdev_mbps;

		/* Update netdev with accumulated statistics and active AC status */
		netdev->active_ac = active_ac;

		/* Track active network device types based on throughput threshold */
		if (netdev->stats.mbps > SLSI_TXBP_V2_NETDEV_ACTIVE_MBPS) {
			/* Set the appropriate bit in active_netdev bitmap based on device type */
			active_netdev |= get_device_type(netdev->dev);
		}
	}
	txbp_v2_global.stats.pps = pps;
	txbp_v2_global.stats.mbps = mbps;

	/* Update global active netdev state and adjust MOD settings */
	txbp_v2_global.active_netdev = active_netdev;
	slsi_txbp_v2_update_mod();

	read_unlock_bh(&txbp_v2_global.netdev_list_lock);

	/* Allow fake throughput for testing */
	if (txbp_v2_fake_tput_mbps)
		mbps = txbp_v2_fake_tput_mbps;

	/* Add global statistics to log string */
	if (buffer_size > statistics_string_offset)
		statistics_string_offset += snprintf(statistics_string + statistics_string_offset,
						     buffer_size - statistics_string_offset,
						     "Global mbps:%u cod:%d ",
						     mbps, atomic_read(&txbp_v2_global.stats.cod));

	/**
	 * NAPI CPU Affinity Management:
	 * - Determine CPU affinity based on global mbps.
	 * - Call slsi_txbp_v2_update_napi_affinity to update CPU affinity for all NAPI instances.
	 */
	slsi_txbp_v2_update_napi_affinity(mbps);
	if (buffer_size > statistics_string_offset)
		statistics_string_offset += snprintf(statistics_string + statistics_string_offset,
						     buffer_size - statistics_string_offset,
						     "NAPI: %s ",
						     SLSI_TXBP_V2_NAPI_MODE_TO_STR(txbp_v2_global.napi_mode));



	/**
	 * QoS State Determination and CPU Frequency Management:
	 * - Update QoS level based on throughput
	 * - Adjust CPU frequency policy according to new QoS level
	 */
	slsi_txbp_v2_update_cpu_freq_policy(mbps);
	if (buffer_size > statistics_string_offset)
		statistics_string_offset += snprintf(statistics_string + statistics_string_offset,
						     buffer_size - statistics_string_offset,
						     "QOS: %s\n", SLSI_TXBP_V2_QOS_TO_STR(txbp_v2_global.qos));

	/**
	 * Debug Logging:
	 * - Print collected statistics and QoS state using net_info_ratelimited()
	 * - Rate limiting prevents log flooding during high activity periods
	 */
	net_info_ratelimited("%s", statistics_string);

	/* Reschedule this function if configuration manager is still active */
	if (txbp_v2_global.conf_manager_activated)
		schedule_delayed_work(&txbp_v2_global.conf_manager, msecs_to_jiffies(txbp_v2_conf_manager_interval_ms));
}

/**
 * select_napi_schedule_list_by_queue - Determine scheduling list for a queue
 * @napi_queue: Pointer to the queue to find scheduling list for
 *
 * This function determines which NAPI scheduling list should be used for a given
 * queue. Queues are statically mapped to the same scheduling list to prevent
 * out-of-order packet transmission, which is critical for protocols
 * that are sensitive to ordering, e.g., TCP.
 *
 * Return: Pointer to the appropriate scheduling list
 *
 * Current implementation uses single scheduling list.
 * ╭────────────────────────────╮      ╭────────────────────────────╮
 * │ STA-BE NPQ 0               │      │ P2P-VO NPQ 7               │
 * ╰──────────────┬─────────────╯      ╰──────────────┬─────────────╯
 *                ↓                                   ↓
 * ╭──────────────┼───────────────────────────────────┼─────────────╮
 * │              `select_napi_schedule_list_by_queue`              │(Mapping is done in `slsi_txbp_v2_add_to_scheduling_list`)
 * ╰──────────────┼───────────────────────────────────┼─────────────╯
 *                ↓(MAP)                              ↓(MAP)
 * ╭──────────────┴───────────────────────────────────┴─────────────╮
 * │                         Scheduling list                        │
 * ╰────────────────────────────────────────────────────────────────╯
 * But it can be extended to support multiple scheduling list as in below.
 * ╭────────────────────────────╮      ╭────────────────────────────╮
 * │ STA-BE NPQ 0               │      │ P2P-VO NPQ 7               │
 * ╰──────────────┬─────────────╯      ╰──────────────┬─────────────╯
 *                ↓                                   ↓
 * ╭──────────────┼───────────────────────────────────┼─────────────╮
 * │              `select_napi_schedule_list_by_queue`              │(Mapping is done in `slsi_txbp_v2_add_to_scheduling_list`)
 * ╰──────────────┼───────────────────────────────────┼─────────────╯
 *                ↓(MAP)                              ↓(MAP)
 * ╭──────────────┴─────────────╮      ╭──────────────┴─────────────╮
 * │ Scheduling list 0          │      │ Scheduling list 1          │
 * ╰────────────────────────────╯      ╰────────────────────────────╯
 */
__always_inline static struct slsi_txbp_v2_napi_scheduling_list* select_napi_schedule_list_by_queue(struct slsi_txbp_v2_napi_queue *napi_queue)
{
	/* We have single scheduling list at the moment */
	return &txbp_v2_global.napi_scheduling_list;
}

/**
 * select_napi_schedule_list_by_napi_idx - Determine scheduling list for a NAPI index
 * @napi_idx: Index of the NAPI instance
 *
 * This function determines which NAPI scheduling list should be used for a given
 * NAPI index. Each NAPI instance is associated with a specific scheduling list
 * to ensure proper distribution of processing load.
 *
 * Return: Pointer to the appropriate scheduling list
 *
 * Current implementation uses single scheduling list.
 * ╭────────────────────────────────────────────────────────────────╮
 * │                         Scheduling list                        │
 * ╰──────────────┬───────────────────────────────────┬─────────────╯
 *                ↓                                   ↓
 * ╭──────────────┼───────────────────────────────────┼─────────────╮
 * │              `select_napi_schedule_list_by_queue`              │(Mapping is done in `slsi_dev_attach_post`)
 * ╰──────────────┼───────────────────────────────────┼─────────────╯
 *                ↓(MAP)                              ↓(MAP)
 * ╭──────────────┴─────────────╮      ╭──────────────┴─────────────╮
 * │ TX NAPI Instance 0         │      │ TX NAPI Instance 1         │
 * ╰────────────────────────────╯      ╰────────────────────────────╯
 * But it can be extended to support multiple scheduling list as in below.
 * ╭────────────────────────────╮      ╭────────────────────────────╮
 * │ Scheduling list 0          │      │ Scheduling list 1          │
 * ╰──────────────┬─────────────╯      ╰──────────────┬─────────────╯
 *                ↓                                   ↓
 * ╭──────────────┼───────────────────────────────────┼─────────────╮
 * │             `select_napi_schedule_list_by_napi_idx`            │(Mapping is done in `slsi_dev_attach_post`)
 * ╰──────────────┼───────────────────────────────────┼─────────────╯
 *                ↓(MAP)                              ↓(MAP)
 * ╭──────────────┴─────────────╮      ╭──────────────┴─────────────╮
 * │ TX NAPI Instance 0         │      │ TX NAPI Instance 1         │
 * ╰────────────────────────────╯      ╰────────────────────────────╯
 */
__always_inline static struct slsi_txbp_v2_napi_scheduling_list* select_napi_schedule_list_by_napi_idx(int napi_idx)
{
	/* We have single scheduling list at the moment */
	return &txbp_v2_global.napi_scheduling_list;
}

/**
 * slsi_txbp_v2_add_to_scheduling_list - Add a queue to the max weight scheduling list
 * @napi_queue: Pointer to the queue to be added to the scheduling list
 *
 * This function submits a NAPI queue to the appropriate scheduling list if it meets
 * the basic necessary conditions. The flow control via COD/MOD comparison is
 * handled in the `slsi_txbp_v2_pop_maxweight_queue` function rather than at submission time.
 *
 * Operation sequence:
 * 1. Selects the appropriate scheduling list via `select_napi_schedule_list_by_queue`
 * 2. Acquires the scheduling list lock to ensure thread safety
 * 3. Performs basic validation checks:
 *    - Verifies the queue isn't already submitted (prevents duplicates)
 *    - Verifies the queue isn't being served or deactivated
 *    - Confirms the queue isn't empty (no need to schedule empty queues)
 * 4. If all checks pass:
 *    - Marks the queue as submitted
 *    - Records submission time at queue, AC, netdev, and global levels
 *    - Adds the queue to the scheduling list for service
 *
 * The submission time is critical for the max weight algorithm as it's used to:
 * - Calculate delay-based weights to prevent queue starvation
 * - Track active access categories (ACs active for SLSI_TXBP_V2_AC_ACTIVE_MS ms)
 * - Determine which network interfaces are actively transmitting
 *
 * Flow control through COD/MOD limits is now applied during queue selection in the
 * `slsi_txbp_v2_pop_maxweight_queue` function rather than at queue submission time.
 * This allows all queues to be considered for scheduling regardless of current COD/MOD
 * state, with actual scheduling decisions made at pop time based on current system state.
 *
 * The function uses a single exit point with goto to ensure the lock is always
 * released, regardless of which validation check fails.
 *
 * Context: Called with BH disabled, acquires scheduling list lock
 */
__always_inline static void slsi_txbp_v2_add_to_scheduling_list(struct slsi_txbp_v2_napi_queue *napi_queue)
{
	struct slsi_txbp_v2_napi_scheduling_list *napi_scheduling_list = NULL;
	struct slsi_txbp_v2_access_category *access_category = napi_queue->access_category;
	struct slsi_txbp_v2_netdev *netdev = napi_queue->netdev;
	struct sk_buff *first_skb = skb_peek(&napi_queue->q);

	napi_scheduling_list = select_napi_schedule_list_by_queue(napi_queue);
	spin_lock_bh(&napi_scheduling_list->list_lock);
	if (slsi_txbp_v2_test_queue_state_bit(napi_queue, (SLSI_TXBP_V2_Q_MASK_SUBMITTED |
					      SLSI_TXBP_V2_Q_MASK_BEING_SERVED |
					      SLSI_TXBP_V2_Q_MASK_DEACTIVATED)))
		goto slsi_txbp_v2_add_to_scheduling_list_exit;
	if (!napi_queue->q.qlen)
		goto slsi_txbp_v2_add_to_scheduling_list_exit;

	slsi_txbp_v2_set_queue_state_bit(napi_queue, SLSI_TXBP_V2_Q_MASK_SUBMITTED);
	if (first_skb)
		napi_queue->stats.submit_time = slsi_skb_cb_get(first_skb)->enqueued_time;
	else
		napi_queue->stats.submit_time = jiffies;

	access_category->stats.submit_time = napi_queue->stats.submit_time;
	netdev->stats.submit_time = napi_queue->stats.submit_time;
	txbp_v2_global.stats.submit_time = napi_queue->stats.submit_time;

	list_add(&napi_queue->list, &napi_scheduling_list->list);
slsi_txbp_v2_add_to_scheduling_list_exit:
	spin_unlock_bh(&napi_scheduling_list->list_lock);
}

/**
 * slsi_txbp_v2_pop_maxweight_queue - Select and retrieve the highest weight queue
 * @napi: Pointer to the NAPI instance managing the scheduling list
 *
 * This function performs the core max weight scheduling algorithm:
 *   1. Scans the list to find the queue with highest weight
 *   2. Removes the highest weight queue from the scheduling list
 *   3. Updates the queue's submission status
 *
 * The weight calculation for each queue considers:
 *   1. Primary weight: PPS * (queue length - current outstanding data)
 *   2. Delay component: Time since queue submission (prevents starvation)
 *
 * A zero weight is assigned to queues in any of these conditions:
 *   - When the current outstanding data (COD) exceeds the queue length
 *   - When the COD exceeds the MOD at the queue level
 *   - When the COD exceeds the MOD at the access category level
 *   - When the COD exceeds the MOD at the network device level
 * This prevents over-committing resources at any queueing level. Queues with
 * higher weights are given higher priority in the scheduling process.
 *
 * The weight uses a packed structure with the following layout:
 *     ╭────────────┬────────────┬────────────╮
 *  MSB│2B Reserved │2B Delay    │4B Backpres.│LSB
 *     ╰────────────┴────────────┴────────────╯
 *
 * - Backpressure weight (4 bytes): PPS * (queue length - current outstanding data)
 * - Delay weight (2 byte): Time since queue submission, normalized by access category-specific deadline
 * - Reserved (2 bytes): Currently unused, reserved for future extensions
 *
 * Each access category (BE, BK, VI, VO) has its own scheduling deadline calculated with
 * txbp_v2_schedule_weight_scale[] array, allowing different latency targets for
 * different traffic classes.
 *
 * Instead of sorting the entire list on every call, this optimized implementation
 * scans the list to find the queue with the highest weight. This approach is more
 * efficient when the list is relatively small, which is common in networking scenarios
 * where only a subset of queues are active at any given time.
 *
 * Context: Called with BH disabled, acquires scheduling list lock
 *
 * Return: Pointer to the highest weight queue, or NULL if no queues are available
 */
__always_inline static struct slsi_txbp_v2_napi_queue* slsi_txbp_v2_pop_maxweight_queue(struct slsi_txbp_v2_napi *napi)
{
	struct slsi_txbp_v2_napi_queue* napi_queue = NULL;
	struct slsi_txbp_v2_napi_queue* highest_weight_napi_queue = NULL;
	struct slsi_txbp_v2_napi_scheduling_list *napi_scheduling_list = napi->napi_scheduling_list;
	struct slsi_txbp_v2_max_weight highest_weight;
	struct slsi_txbp_v2_max_weight current_weight;

	highest_weight.u.weight = 0;

	spin_lock_bh(&napi_scheduling_list->list_lock);

	/* Empty list check */
	if (list_empty(&napi_scheduling_list->list)) {
		spin_unlock_bh(&napi_scheduling_list->list_lock);
		return NULL;
	}

	/* Linear scan to find the queue with highest weight */
	list_for_each_entry(napi_queue, &napi_scheduling_list->list, list) {
		const int cod = atomic_read(&napi_queue->stats.cod);

		current_weight.u.weight = 0;

		/* Backpressure from FW */
		if (skb_queue_len(&napi_queue->q) + txbp_v2_weight_offset < cod)
			continue;
		/* Check current outstanding data for each queueing domain  */
		if (atomic_read(&napi_queue->stats.mod) <= cod)
			continue;
		if (atomic_read(&napi_queue->access_category->stats.mod) <= atomic_read(&napi_queue->access_category->stats.cod))
			continue;
		if (atomic_read(&napi_queue->netdev->stats.mod) <= atomic_read(&napi_queue->netdev->stats.cod))
			continue;
		if (atomic_read(&txbp_v2_global.stats.mod) <= atomic_read(&txbp_v2_global.stats.cod) + SLSI_TXBP_V2_MBULK_GUARD)
			continue;

		current_weight.u.decomposed_weight.backpressure_w = napi_queue->stats.pps * ((skb_queue_len(&napi_queue->q) + txbp_v2_weight_offset - cod));

		/* Calculate delay weight component if the queue has a non-zero weight */
		if (current_weight.u.weight) {
			unsigned long weighted_delay = jiffies - napi_queue->stats.submit_time;

			weighted_delay = jiffies_to_msecs(weighted_delay);
			current_weight.u.decomposed_weight.delay_w =
				txbp_v2_ac_base_weight[SLSI_TXBP_V2_QUEUE_MAPPING_TO_AC(napi_queue->queue_mapping)] +
				(weighted_delay / txbp_v2_schedule_weight_scale[SLSI_TXBP_V2_QUEUE_MAPPING_TO_AC(napi_queue->queue_mapping)]);
		}

		/* Update highest weight queue if this one has a higher weight */
		if (current_weight.u.weight > highest_weight.u.weight) {
			highest_weight.u.weight = current_weight.u.weight;
			highest_weight_napi_queue = napi_queue;
		}
	}

	/* If we found a queue with non-zero weight, remove it from the list */
	if (highest_weight_napi_queue) {
		list_del(&highest_weight_napi_queue->list);
		slsi_txbp_v2_clear_queue_state_bit(highest_weight_napi_queue, SLSI_TXBP_V2_Q_MASK_SUBMITTED);
		slsi_txbp_v2_set_queue_state_bit(highest_weight_napi_queue, SLSI_TXBP_V2_Q_MASK_BEING_SERVED);
	}

	spin_unlock_bh(&napi_scheduling_list->list_lock);
	return highest_weight_napi_queue;
}

/**
 * slsi_txbp_v2_remove_queue_from_scheduling_list - Remove and purge a queue
 * @napi_queue: Pointer to the queue to be removed
 *
 * This function handles two operations:
 *   1. If the queue is currently submitted to a scheduling list, it removes
 *      the queue from that list and updates its submission status
 *   2. Purges all packets in the queue regardless of submission status
 *
 * The packet purge always occurs to ensure clean resource release during
 * interface shutdown or reconfiguration, preventing packet leakage.
 *
 * Context: Called with BH disabled, acquires scheduling list lock
 */
static void slsi_txbp_v2_remove_queue_from_scheduling_list(struct slsi_txbp_v2_napi_queue* napi_queue)
{
	struct slsi_txbp_v2_napi_scheduling_list *napi_scheduling_list;

	if (!napi_queue)
		return;

	napi_scheduling_list = select_napi_schedule_list_by_queue(napi_queue);

	spin_lock_bh(&napi_scheduling_list->list_lock);
	if (slsi_txbp_v2_test_queue_state_bit(napi_queue, SLSI_TXBP_V2_Q_MASK_SUBMITTED))
		list_del(&napi_queue->list);

	/* Reset the SUBMITTED / BEING_SERVED flag to maintain state consistency */
	slsi_txbp_v2_clear_queue_state_bit(napi_queue,
					   (SLSI_TXBP_V2_Q_MASK_SUBMITTED | SLSI_TXBP_V2_Q_MASK_BEING_SERVED));

	/* Set the MASK_DEACTIVATED flag so it can't be scheduled again */
	slsi_txbp_v2_set_queue_state_bit(napi_queue, SLSI_TXBP_V2_Q_MASK_DEACTIVATED);

	skb_queue_purge(&napi_queue->q);
	spin_unlock_bh(&napi_scheduling_list->list_lock);
}

/**
 * slsi_txbp_v2_empty_scheduling_list - Check if a scheduling list is empty
 * @napi: Pointer to the NAPI instance managing the scheduling list
 *
 * This function safely checks whether the scheduling list associated with
 * the specified NAPI instance contains any queues waiting to be serviced.
 * The check is performed with proper locking to ensure thread safety.
 *
 * Context: Called with BH disabled, acquires scheduling list lock
 *
 * Return: true if the scheduling list is empty, false otherwise
 */
static bool slsi_txbp_v2_empty_scheduling_list(struct slsi_txbp_v2_napi *napi)
{
	bool ret = false;
	struct slsi_txbp_v2_napi_scheduling_list *napi_scheduling_list = napi->napi_scheduling_list;

	spin_lock_bh(&napi_scheduling_list->list_lock);
	ret = list_empty(&napi_scheduling_list->list);
	spin_unlock_bh(&napi_scheduling_list ->list_lock);
	return ret;
}

/**
 * slsi_txbp_v2_maxweight_napi_poll - NAPI poll function implementing max weight scheduling
 * @napi: Pointer to the NAPI structure
 * @budget: Maximum number of packets to process in this poll cycle
 *
 * This function implements the core max weight scheduling algorithm for packet
 * transmission. It performs the following operations:
 *   1. Retrieves the highest weight queue from the scheduling list
 *   2. Processes packets from this queue up to the budget limit
 *   3. Transmits packets via slsi_hip_transmit_frame to the Wi-Fi hardware
 *   4. Manages current outstanding data (COD) counters at queue, access category and global levels
 *   5. Handles transmission failures by requeueing packets
 *   6. Implements flow control by waking the network interface subqueue when
 *      the driver queue has more capacity than the network queue has packets
 *   7. Resubmits the queue if packets remain after processing
 *   8. Triggers firmware interrupts for successful transmissions
 *
 * The max weight scheduling ensures fair treatment of different traffic classes
 * while maintaining QoS requirements and preventing queue starvation. The flow
 * control mechanism dynamically manages back-pressure from the device driver
 * to the network stack based on relative queue lengths.
 *
 * Context: Called from softirq context by the networking subsystem
 *
 * Return: Number of packets processed (used by NAPI to determine if polling should continue)
 */
static int slsi_txbp_v2_maxweight_napi_poll(struct napi_struct *napi, int budget)
{
	struct slsi_txbp_v2_napi *napi_v2 = container_of(napi, struct slsi_txbp_v2_napi, instance);
	struct slsi_txbp_v2_napi_queue *napi_queue = NULL;
	struct slsi_txbp_v2_netdev *netdev = NULL;
	struct net_device *dev = NULL;
	struct netdev_vif *ndev_vif = NULL;
	int work_done = 0;
	unsigned int delay = 0;
	static DEFINE_RATELIMIT_STATE(_rs, (1 * HZ), 2);

#if defined(CONFIG_SCSC_WLAN_TAS)
	slsi_mlme_tas_deferred_tx_sar_limit(txbp_v2_global.sdev);
#endif
	read_lock_bh(&txbp_v2_global.netdev_list_lock);
	napi_queue = slsi_txbp_v2_pop_maxweight_queue(napi_v2);

	if (!napi_queue) {
		if (__ratelimit(&_rs))
			SLSI_INFO_NODEV("No queue in scheduling list\n");
		napi_complete(napi);
		read_unlock_bh(&txbp_v2_global.netdev_list_lock);
		return work_done;
	}

	netdev = napi_queue->netdev;
	dev = netdev->dev;
	ndev_vif = netdev_priv(dev);

	if (!ndev_vif->activated) {
		SLSI_NET_ERR(dev, "VIF is not activated\n");
		goto slsi_txbp_v2_maxweight_napi_poll_tx_done;
	}

	if (__ratelimit(&_rs)) {
		if ((delay = jiffies_to_msecs(jiffies - napi_queue->stats.submit_time)) >
			txbp_v2_schedule_deadline_ms[SLSI_TXBP_V2_QUEUE_MAPPING_TO_AC(napi_queue->queue_mapping)])
			SLSI_NET_WARN(dev, "Service is delayed %ums [%s - Q:%d]\n", delay, netdev->dev->name,
						  napi_queue->queue_mapping);
	}

	while (work_done < budget) {
		struct sk_buff *skb = NULL;
		struct slsi_peer *peer = NULL;
		u16 vif_index = 0;
		u16 peer_index = 0;
		int ret = 0;

		/* Global flow control check */
		if (atomic_read(&napi_queue->stats.cod) >= atomic_read(&napi_queue->stats.mod))
			goto slsi_txbp_v2_maxweight_napi_poll_tx_done;
		if (atomic_read(&napi_queue->access_category->stats.cod) >= atomic_read(&napi_queue->access_category->stats.mod))
			goto slsi_txbp_v2_maxweight_napi_poll_tx_done;
		if (atomic_read(&napi_queue->netdev->stats.cod) >= atomic_read(&napi_queue->netdev->stats.mod))
			goto slsi_txbp_v2_maxweight_napi_poll_tx_done;
		if (atomic_read(&txbp_v2_global.stats.cod) + SLSI_TXBP_V2_MBULK_GUARD >= atomic_read(&txbp_v2_global.stats.mod)) {
			if (__ratelimit(&_rs))
				SLSI_NET_INFO(dev, "No free mbulks MOD: %d COD: %d\n", atomic_read(&txbp_v2_global.stats.mod),
							  atomic_read(&txbp_v2_global.stats.cod));
			/**
			 * @note Schedule RFB Task would help when COD >= MOD?
			 */
			goto slsi_txbp_v2_maxweight_napi_poll_tx_done;
		}

		/* Get next packet from queue */
		skb = skb_dequeue(&napi_queue->q);
		if (!skb) {
			net_info_ratelimited("Drained all packets from the queue.\n");
			goto slsi_txbp_v2_maxweight_napi_poll_tx_done;
		}

		/* Extract packet metadata */
		vif_index = fapi_get_u16(skb, u.ma_unitdata_req.vif);
		peer_index = slsi_skb_cb_get(skb)->peer_idx;

		/* Validate peer if needed */
		if (peer_index >= SLSI_PEER_INDEX_MIN && peer_index <= SLSI_PEER_INDEX_MAX) {
			peer = ndev_vif->peer_sta_record[MAP_AID_TO_QS(peer_index)];
			if (!peer || !peer->valid) {
				SLSI_NET_ERR(dev, "Drop skb with invalid peer_index:%d peer:%p valid:%d\n",
									peer_index, peer, (peer)? peer->valid : -1);
				kfree_skb(skb);
				continue;
			}
		}

		/* Transmit the packet to hardware */
		ret = slsi_hip_transmit_frame(&txbp_v2_global.sdev->hip,
					      skb,
					      false,
					      vif_index,
					      peer_index);
		if (ret != NETDEV_TX_OK) {
			SLSI_NET_ERR(dev, "Transmit frame fail with ret: %d. Requeue packet and exit.\n", ret);
			skb_queue_head(&napi_queue->q, skb);
			goto slsi_txbp_v2_maxweight_napi_poll_tx_done;
		} else {
			/* Update statistics and counters */
			work_done++;
			atomic_inc(&napi_queue->stats.cod);
			atomic_inc(&napi_queue->access_category->stats.cod);
			atomic_inc(&napi_queue->netdev->stats.cod);
			atomic_inc(&txbp_v2_global.stats.cod);
		}
	}

slsi_txbp_v2_maxweight_napi_poll_tx_done:
	/* Flow control: wake network queue if we have more capacity than the network queue has packets */
#ifdef CONFIG_SCSC_WLAN_SAP_POWER_SAVE
	if (__netif_subqueue_stopped(netdev->dev, napi_queue->queue_mapping) && !ndev_vif->softap_suspend_mode) {
#else
	if (__netif_subqueue_stopped(netdev->dev, napi_queue->queue_mapping)) {
#endif
		if (atomic_read(&txbp_v2_global.stats.mod) >= READ_ONCE(napi_queue->q.qlen))
			netif_wake_subqueue(netdev->dev, napi_queue->queue_mapping);
	}

	if (__ratelimit(&_rs))
		SLSI_NET_INFO(dev, "current MOD: %d COD: %d qlen: %d\n", atomic_read(&txbp_v2_global.stats.mod), atomic_read(&txbp_v2_global.stats.cod), READ_ONCE(napi_queue->q.qlen));

	/* Before re-adding to the scheduling list clear the serving flag*/
	slsi_txbp_v2_clear_queue_state_bit(napi_queue, SLSI_TXBP_V2_Q_MASK_BEING_SERVED);
	/* Re-add queue to scheduling list if it still has packets */
	slsi_txbp_v2_add_to_scheduling_list(napi_queue);

	/* Determine if we should continue polling */
	if (!slsi_txbp_v2_empty_scheduling_list(napi_v2))
		work_done = budget; /* Repoll napi if scheduling list is not empty. */
	read_unlock_bh(&txbp_v2_global.netdev_list_lock);
	if (work_done < budget)
		napi_complete(napi);
	/* Signal the hardware if we've processed packets */
	if (work_done)
		slsi_hip_from_host_intr_set(txbp_v2_global.sdev->service, &txbp_v2_global.sdev->hip);
	return work_done;
}

/**
 * slsi_qdisc_change_tx_queue_len - Change queue length for a specific queue discipline
 * @dev: Pointer to net_device
 * @dev_queue: Pointer to netdev_queue to modify
 *
 * This function attempts to change the length of a specific queueing discipline
 * (qdisc) by calling its change_tx_queue_len operation if supported.
 *
 * Return: 0 on success, error code otherwise
 */
static int slsi_qdisc_change_tx_queue_len(struct net_device *dev, struct netdev_queue *dev_queue)
{
	struct Qdisc *qdisc = rtnl_dereference(dev_queue->qdisc_sleeping);
	const struct Qdisc_ops *ops = qdisc->ops;

	if (ops->change_tx_queue_len)
		return ops->change_tx_queue_len(qdisc, dev->tx_queue_len);
	return 0;
}

/**
 * slsi_dev_qdisc_change_tx_queue_len - Change queue length for all device queues
 * @dev: Pointer to net_device
 *
 * This function updates the queue length for all queuing disciplines on all
 * transmit queues of the device. It temporarily deactivates the device if
 * it's currently up to ensure safe modification of the queues.
 *
 * Return: 0 on success, error code from slsi_qdisc_change_tx_queue_len on failure
 */
static int slsi_dev_qdisc_change_tx_queue_len(struct net_device *dev)
{
	bool up = dev->flags & IFF_UP;
	unsigned int i;
	int err = 0;

	if (up)
		dev_deactivate(dev);
	for (i = 0; i < dev->num_tx_queues; i++) {
		err = slsi_qdisc_change_tx_queue_len(dev, &dev->_tx[i]);
		if (err)
			break;
	}
	if (up)
		dev_activate(dev);
	return err;
}

/**
 * slsi_dev_change_tx_queue_len - Change the device's transmit queue length
 * @dev: Pointer to net_device
 * @new_len: New queue length to set
 *
 * This function updates the global transmit queue length for a network device
 * and applies the change to all individual queue disciplines. If the change fails,
 * it attempts to roll back to the original length. This is used to dynamically
 * adjust queue lengths based on network conditions for improved performance.
 *
 * Return: 0 on success, error code on failure
 */
static int slsi_dev_change_tx_queue_len(struct net_device *dev, unsigned int new_len)
{
	unsigned int orig_len = dev->tx_queue_len;
	int err = 0;

	if (new_len != orig_len) {
		dev->tx_queue_len = new_len; /* Update the global queue length */
		err = slsi_dev_qdisc_change_tx_queue_len(dev);
		if (!err)
			return 0;
		dev->tx_queue_len = orig_len;
		err = slsi_dev_qdisc_change_tx_queue_len(dev);
		if (!err)
			return 0;
		return err;
	} else {
		/* No change needed */
		return 0;
	}
}

/**
 * slsi_txbp_v2_cpu_freq_policy_init - Initialize CPU frequency policies for TX backpressure
 * @head: Pointer to list head where policy structures will be added
 *
 * This function identifies all CPU frequency scaling clusters in the system and
 * initializes a frequency QoS request for each one. For each cluster:
 *   1. Gets the cpufreq policy for one CPU in the cluster
 *   2. Creates a txbp_v2_cpu_freq_policy structure to track the policy and QoS request
 *   3. Initializes a freq_qos_request with MIN constraint initially set to 0
 *   4. Adds the structure to the provided list for later management
 *
 * The function uses a bitmap to track processed CPUs and identifies cluster
 * boundaries using the cpufreq policy's related_cpus mask.
 *
 * Return: Number of CPU clusters successfully initialized, or negative errno on failure
 */
int slsi_txbp_v2_cpu_freq_policy_init(struct list_head *head)
{
	int cpu = 0;
	DECLARE_BITMAP(processed_cpus, CONFIG_NR_CPUS) = { 0 };
	struct cpufreq_policy *policy = NULL;
	struct slsi_txbp_v2_cpu_freq_policy *cpu_freq_policy = NULL;
	int cluster_count = 0;

	if (!head)
		return -EINVAL;

	/* Initialize list head */
	INIT_LIST_HEAD(head);

	/* Iterate through online CPUs */
	for_each_online_cpu(cpu) {
		struct cpumask related_unprocessed;
		int related_cpu;
		int ret;

		/* Skip if this CPU has already been processed */
		if (test_bit(cpu, processed_cpus))
			continue;

		/* Get the policy for this CPU */
		policy = cpufreq_cpu_get(cpu);
		if (!policy)
			continue;

		cpu_freq_policy = kzalloc(sizeof(*cpu_freq_policy), GFP_KERNEL);
		if (!cpu_freq_policy) {
			cpufreq_cpu_put(policy);
			continue; /* Best effort */
		}

		cpu_freq_policy->policy = policy;

		/* Add QoS request with error handling */
		ret = freq_qos_tracer_add_request(&cpu_freq_policy->policy->constraints,
						  &cpu_freq_policy->qos_req, FREQ_QOS_MIN, 0);
		if (ret < 0) {
			kfree(cpu_freq_policy);
			cpufreq_cpu_put(policy);
			continue; /* Best effort */
		}

		/* Add to list and increment counter */
		list_add(&cpu_freq_policy->list, head);
		cluster_count++;

		/* Mark this CPU as processed */
		__set_bit(cpu, processed_cpus);

		/* Mark all related CPUs as processed */
		cpumask_and(&related_unprocessed, policy->related_cpus, cpu_online_mask);
		cpumask_andnot(&related_unprocessed, &related_unprocessed, cpumask_of(cpu));

		/* Process related CPUs in the same cluster */
		for_each_cpu(related_cpu, &related_unprocessed) {
			if (!test_bit(related_cpu, processed_cpus)) {
				__set_bit(related_cpu, processed_cpus);
			}
		}
	}

	return cluster_count;
}

/**
 * slsi_txbp_v2_cpu_freq_policy_deinit - Deinitialize CPU frequency policies
 * @head: Pointer to list head containing policy structures to clean up
 *
 * This function cleans up resources allocated by slsi_txbp_v2_cpu_freq_policy_init:
 *   1. Removes each QoS request from the frequency constraints
 *   2. Releases the cpufreq policy reference
 *   3. Frees the policy structure memory
 *   4. Removes the entry from the list
 *
 * The function properly handles an empty list and safely iterates through
 * the list, removing each entry as it processes it.
 */
void slsi_txbp_v2_cpu_freq_policy_deinit(struct list_head *head)
{
	struct slsi_txbp_v2_cpu_freq_policy *cpu_freq_policy, *tmp;

	if (list_empty(head))
		return;

	list_for_each_entry_safe(cpu_freq_policy, tmp, head, list) {
		/* Remove QoS request */
		freq_qos_tracer_remove_request(&cpu_freq_policy->qos_req);

		/* Release the policy reference */
		cpufreq_cpu_put(cpu_freq_policy->policy);

		/* Remove from list and free memory */
		list_del(&cpu_freq_policy->list);
		kfree(cpu_freq_policy);
	}
}

/**
 * slsi_dev_attach_post - Initialize and set up transmit backpressure v2 global state
 * @sdev: Pointer to the SLSI device context
 *
 * This function initializes the global state for the transmit backpressure v2 system:
 *   - Sets up the netdev list and associated lock
 *   - Initializes a dummy network device for NAPI thread management
 *   - Creates the max weight scheduling list
 *   - Initializes and enables NAPI instances for max weight scheduling
 *   - Sets initial CPU affinity for each NAPI thread
 *   - Initializes CPU frequency policy tracking
 *   - Sets up the configuration manager work queue
 *
 * This function is called during device initialization after the main device
 * attach process completes.
 */
void slsi_dev_attach_post(struct slsi_dev *sdev)
{
	int napi_idx = 0;
	int cluster = 0;

	/* Initialize the netdev list and active tracking */
	INIT_LIST_HEAD(&txbp_v2_global.netdev_list);
	rwlock_init(&txbp_v2_global.netdev_list_lock);

	txbp_v2_global.sdev = sdev;

	txbp_v2_global.stats.pps = 0;
	txbp_v2_global.stats.mbps = 0;
	atomic_set(&txbp_v2_global.stats.cod, 0);
	atomic_set(&txbp_v2_global.stats.mod, txbp_v2_netdevice_queue_length);
	txbp_v2_global.stats.submit_time = 0;

	txbp_v2_global.active_netdev = SLSI_TXBP_V2_NETDEV_NONE;

	/* Initialize dummy netdev for NAPI threads */
	init_dummy_netdev(&txbp_v2_global.tx_napi_thread_netdev);
	dev_set_threaded(&txbp_v2_global.tx_napi_thread_netdev, true);

	/* Initialize scheduling list */
	INIT_LIST_HEAD(&txbp_v2_global.napi_scheduling_list.list);
	spin_lock_init(&txbp_v2_global.napi_scheduling_list.list_lock);

	/* Initialize and enable NAPI instances */
	for (napi_idx = 0 ; napi_idx < SLSI_TXBP_V2_NUM_OF_NAPI_INSTANCES ; napi_idx++ ) {
		struct slsi_txbp_v2_napi *napi = NULL;

		napi = &txbp_v2_global.napi[napi_idx];
#if (KERNEL_VERSION(6, 1, 0) <= LINUX_VERSION_CODE)
		netif_napi_add_tx(&txbp_v2_global.tx_napi_thread_netdev, &napi->instance,
				  slsi_txbp_v2_maxweight_napi_poll);
#else
		netif_tx_napi_add(&txbp_v2_global.tx_napi_thread_netdev, &napi->instance, slsi_txbp_v2_maxweight_napi_poll,
						  NAPI_POLL_WEIGHT);
#endif
		napi_enable(&napi->instance);
		napi->napi_idx = napi_idx;
		napi->preferred_cpu_affinity_map = txbp_v2_tx_cpu_qos_low[napi_idx];
		napi->napi_scheduling_list = select_napi_schedule_list_by_napi_idx(napi_idx);
	}
	txbp_v2_global.napi_mode = SLSI_TXBP_V2_NAPI_MODE_INIT;
	slsi_txbp_v2_update_napi_affinity(0);
	SLSI_INFO(sdev, "%d NAPI instances are initialized.\n", SLSI_TXBP_V2_NUM_OF_NAPI_INSTANCES);

	/* Initialize CPU frequency policy tracking */
	INIT_LIST_HEAD(&txbp_v2_global.cpu_freq_policy_list);
	cluster = slsi_txbp_v2_cpu_freq_policy_init(&txbp_v2_global.cpu_freq_policy_list);
	if (cluster > 0)
		SLSI_INFO(sdev, "%d clusters are ready for QoS control.\n", cluster);
	txbp_v2_global.qos = SLSI_TXBP_V2_QOS_INIT;
	slsi_txbp_v2_update_cpu_freq_policy(0);

	/* Initialize configuration manager */
	txbp_v2_global.conf_manager_activated = false;
	INIT_DELAYED_WORK(&txbp_v2_global.conf_manager, slsi_txbp_v2_conf_manager);
}

/**
 * slsi_dev_detach_post - Clean up transmit backpressure v2 global state
 * @sdev: Pointer to the SLSI device context
 *
 * This function performs cleanup of the global state for the transmit
 * backpressure v2 system during device detachment:
 *   - Disables and removes all NAPI instances
 *   - Stops the configuration manager work queue
 *
 * This function is called during device shutdown before the main device
 * is detached, ensuring proper cleanup of resources allocated in
 * slsi_dev_attach_post().
 */
void slsi_dev_detach_post(struct slsi_dev *sdev)
{
	int napi_idx = 0;

	/* Cancel any pending configuration manager work */
	if (txbp_v2_global.conf_manager_activated) {
		txbp_v2_global.conf_manager_activated = false;
		cancel_delayed_work_sync(&txbp_v2_global.conf_manager);
	}

	/* Disable and remove NAPI instances */
	for (napi_idx = 0 ; napi_idx < SLSI_TXBP_V2_NUM_OF_NAPI_INSTANCES ; napi_idx++ ){
		struct slsi_txbp_v2_napi *napi = NULL;

		napi = &txbp_v2_global.napi[napi_idx];
		napi_disable(&napi->instance);
		netif_napi_del(&napi->instance);
	}

	/* Clean up CPU frequency policy resources */
	slsi_txbp_v2_cpu_freq_policy_deinit(&txbp_v2_global.cpu_freq_policy_list);
}

/**
 * slsi_hip_setup_post - Set up transmission buffer management
 * @sdev: Pointer to the device structure
 * @tx_slots: Number of transmission slots to configure
 *
 * This function initializes the buffer management for the max weight scheduling
 * system by:
 *   - Setting the Maximum Outstanding Data (MOD) limit to the specified tx_slots
 *   - Resetting the Current Outstanding Data (COD) counter to zero
 *   - Configuring the netdevice queue length to match available tx_slots
 *
 * The MOD value determines how many packets can be in flight to the firmware
 * at any given time, providing flow control between the driver and firmware.
 */
void slsi_hip_setup_post(struct slsi_dev *sdev, u16 tx_slots)
{
	atomic_set(&txbp_v2_global.stats.mod, tx_slots);
	atomic_set(&txbp_v2_global.stats.cod, 0);
	if (txbp_v2_netdevice_queue_length > tx_slots) {
		SLSI_ERR(sdev, "Adjust invalid queue length %u => mbulks %u\n", txbp_v2_netdevice_queue_length, tx_slots);
		txbp_v2_netdevice_queue_length = tx_slots;
	}
}

/**
 * slsi_tx_get_number_of_queues - Return the total number of TX queues
 *
 * This function returns the total number of transmission queues in the system,
 * which includes both data queues (for different access categories and XPS sessions)
 * and control queues.
 *
 * Return: Total number of transmission queues (SLSI_TXBP_V2_NUM_OF_QUEUE)
 */
int slsi_tx_get_number_of_queues(void)
{
	return SLSI_TXBP_V2_NUM_OF_QUEUE;
}

/**
 * slsi_tx_setup_net_device - Configure network device TX queue length
 * @dev: Pointer to the network device to configure
 *
 * This function configures the transmission queue length for a network device
 * to match the global txbp_v2_netdevice_queue_length setting. This ensures
 * that the network device queue depth is properly aligned with the transmit
 * backpressure system's buffer management parameters.
 */
void slsi_tx_setup_net_device(struct net_device *dev)
{
	dev->tx_queue_len = txbp_v2_netdevice_queue_length;
}

/**
 * slsi_peer_add_post - Post-processing after adding a peer
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @ndev_vif: Pointer to the network device VIF context
 * @peer: Pointer to the newly added peer
 *
 * This function is a placeholder for any operations that need to be performed
 * after adding a peer to the system. Currently no action is required.
 *
 * Return: true (always succeeds)
 */
bool slsi_peer_add_post(struct slsi_dev *sdev, struct net_device *dev, struct netdev_vif *ndev_vif, struct slsi_peer *peer)
{
	// Do nothing
	return true;
}

/**
 * slsi_peer_remove_post - Post-processing after removing a peer
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @ndev_vif: Pointer to the network device VIF context
 * @peer: Pointer to the peer being removed
 *
 * This function is a placeholder for any operations that need to be performed
 * after removing a peer from the system. Currently no action is required.
 */
void slsi_peer_remove_post(struct slsi_dev *sdev, struct net_device *dev, struct netdev_vif *ndev_vif, struct slsi_peer *peer)
{
	// Do nothing
}

/**
 * slsi_ndp_vif_activated_post - Initialize traffic monitor client for NAN
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @ndev_vif: Pointer to the network device VIF context
 *
 * This function initializes the traffic monitor client for NAN to achieve peak numbers
 * as NAN doesn't allow continuous flow of traffic like STA/AP the average numbers are
 * less and not enough to go to MAX QoS threshold.
 *   - Check if lower threshold for NAN is allowed or not
 *   - Sets the saturation trigger threshold  count to 1 for faster reaction.
 *   - It adds a traffic monitor client when the first NAN interface is added
 *
 * Return: Void
 */
#if defined(CONFIG_SLSI_TRAFFIC_MON_FOR_NAN)
__always_inline void slsi_ndp_vif_activated_post(struct slsi_dev *sdev, struct net_device *dev,
						 struct netdev_vif *ndev_vif)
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
									hip5_traffic_monitor_cb);
	}
	atomic_inc(&sdev->nan_ndp_in_use);
}
#endif

/**
 * slsi_vif_activated_post - Initialize per-interface TX backpressure structures
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @ndev_vif: Pointer to the network device VIF context
 *
 * This function initializes the transmit backpressure v2 structures for a
 * network interface when it's activated:
 *   - Allocates and initializes a new slsi_txbp_v2_netdev structure
 *   - Ensures the network device queue length matches global configuration
 *   - Sets up all data queues with initial values and proper mapping
 *   - Initializes the ARP queue and lock
 *   - Adds the netdev to the global tracking list
 *   - Starts txbp_v2_conf_manager only when the very first vif is added
 *
 * Return: true on success, false if memory allocation fails
 */
bool slsi_vif_activated_post(struct slsi_dev *sdev, struct net_device *dev, struct netdev_vif *ndev_vif)
{
	struct slsi_txbp_v2_netdev *netdev = NULL;
	int queue_mapping = 0;

#if defined(CONFIG_SLSI_TRAFFIC_MON_FOR_NAN)
	if (ndev_vif->ifnum >= SLSI_NAN_DATA_IFINDEX_START)
		slsi_ndp_vif_activated_post(sdev, dev, ndev_vif);
#endif
	netdev = (struct slsi_txbp_v2_netdev *)ndev_vif->tx_netdev_data;
	if (netdev)
		return true;

	netdev = kzalloc(sizeof(*netdev), GFP_KERNEL);
	if (!netdev)
		return false;

	rwlock_init(&ndev_vif->tx_netdev_data_lock);

	if (txbp_v2_netdevice_queue_length != dev->tx_queue_len) {
		const int err = slsi_dev_change_tx_queue_len(dev, txbp_v2_netdevice_queue_length);

		if (err)
			SLSI_NET_ERR(dev, "TXBP_V2: cannot change device queue length\n");
	}

	for (queue_mapping = 0 ; queue_mapping < SLSI_TXBP_V2_NUM_OF_DATA_QUEUE ; queue_mapping++) {
		struct slsi_txbp_v2_napi_queue *napi_queue;
		int associated_ac = SLSI_TXBP_V2_QUEUE_MAPPING_TO_AC(queue_mapping);

		if (SLSI_TXBP_V2_QUEUE_MAPPING_TO_SESSION(queue_mapping) == 0) {
			struct slsi_txbp_v2_access_category *access_category = NULL;

			access_category = &netdev->access_category[associated_ac];
			access_category->stats.pps = 0;
			access_category->stats.mbps = 0;
			atomic_set(&access_category->stats.cod, 0);
			atomic_set(&access_category->stats.mod, SLSI_TXBP_V2_MOD_UNLIMITED);
			access_category->stats.submit_time = 0;
			access_category->netdev = netdev;
		}

		napi_queue = &netdev->napi_queue[queue_mapping];
		INIT_LIST_HEAD(&napi_queue->list);
		skb_queue_head_init(&napi_queue->q);
		napi_queue->queue_mapping = queue_mapping;
		napi_queue->packets_sent = 0;
		napi_queue->bytes_sent = 0;
		napi_queue->stats.pps = txbp_v2_min_pps;
		napi_queue->stats.mbps = txbp_v2_min_mbps;
		atomic_set(&napi_queue->stats.cod, 0);
		atomic_set(&napi_queue->stats.mod, SLSI_TXBP_V2_MOD_UNLIMITED);
		napi_queue->stats.submit_time = 0;
		napi_queue->q_state = 0;
		napi_queue->access_category = &netdev->access_category[associated_ac];
		napi_queue->netdev = netdev;
	}

	netdev->stats.pps = 0;
	netdev->stats.mbps = 0;
	atomic_set(&netdev->stats.cod, 0);
	atomic_set(&netdev->stats.mod, SLSI_TXBP_V2_MOD_UNLIMITED);
	netdev->stats.submit_time = 0;

	/* Initialize dev */
	netdev->dev = dev;

	/* Initialize active_ac */
	netdev->active_ac = SLSI_TXBP_V2_AC_NONE;

	/* Initialize arp_lock and arp queue */
	spin_lock_init(&netdev->arp_lock);
	netdev_tx_reset_queue(&dev->_tx[SLSI_TXBP_V2_QUEUE_MAPPING_ARP]);

	/* Add txbp_v2_netdev instance in the list */
	write_lock_bh(&txbp_v2_global.netdev_list_lock);
	write_lock_bh(&ndev_vif->tx_netdev_data_lock);
	list_add(&netdev->list, &txbp_v2_global.netdev_list);
	ndev_vif->tx_netdev_data = netdev;
	write_unlock_bh(&ndev_vif->tx_netdev_data_lock);
	write_unlock_bh(&txbp_v2_global.netdev_list_lock);

	if (!txbp_v2_global.conf_manager_activated) {
		txbp_v2_global.conf_manager_activated = true;
		schedule_delayed_work(&txbp_v2_global.conf_manager, msecs_to_jiffies(txbp_v2_conf_manager_interval_ms));
		SLSI_NET_INFO(dev, "TXBP_V2: start txbp_v2_conf_manager\n");
	}
	SLSI_NET_INFO(dev, "TXBP_V2: active interfaces(%s)\n", dev->name);
	return true;
}

/**
 * slsi_ndp_vif_deactivated_post - Clean up traffic monitor client for NAN
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @ndev_vif: Pointer to the network device VIF context
 *
 * This function cleans up the traffic monitor client registered for NAN
 * when all the NAN ifaces are removed/deleted:
 *   - Checks if it is the last NAN iface or not
 *   - If it is the last NAN iface then sets the saturation trigger to default value.
 *   - Unregisters the traffic mon client and assigns NULL to the pointer.
 *
 * Return: Void
 */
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

/**
 * slsi_vif_deactivated_post - Clean up per-interface TX backpressure structures
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @ndev_vif: Pointer to the network device VIF context
 *
 * This function cleans up the transmit backpressure v2 structures when a
 * network interface is deactivated:
 *   - Removes the netdev from the global tracking list
 *   - Removes all queues from their respective scheduling lists
 *   - Frees all associated memory and resources
 *   - Stops txbp_v2_conf_manager and resets CPU affinity and QoS request when there is no active vif
 *
 * All pending packets in the queues are purged during this process through
 * the slsi_txbp_v2_remove_queue_from_scheduling_list function.
 *
 * Return: true on success (always succeeds)
 */
bool slsi_vif_deactivated_post(struct slsi_dev *sdev, struct net_device *dev, struct netdev_vif *ndev_vif)
{
	struct slsi_txbp_v2_netdev *netdev = NULL;
	int queue_mapping = 0;

	write_lock_bh(&txbp_v2_global.netdev_list_lock);
	write_lock_bh(&ndev_vif->tx_netdev_data_lock);
	netdev = (struct slsi_txbp_v2_netdev *)ndev_vif->tx_netdev_data;

	if (!netdev) {
		write_unlock_bh(&ndev_vif->tx_netdev_data_lock);
		write_unlock_bh(&txbp_v2_global.netdev_list_lock);
		return true;
	}

	ndev_vif->tx_netdev_data = NULL;
	list_del(&netdev->list);

	for (queue_mapping = 0 ; queue_mapping < SLSI_TXBP_V2_NUM_OF_DATA_QUEUE ; queue_mapping++) {
		struct slsi_txbp_v2_napi_queue *napi_queue = NULL;

		napi_queue = &netdev->napi_queue[queue_mapping];
		slsi_txbp_v2_remove_queue_from_scheduling_list(napi_queue);
	}
	kfree(netdev);
	write_unlock_bh(&ndev_vif->tx_netdev_data_lock);
	write_unlock_bh(&txbp_v2_global.netdev_list_lock);

#if defined(CONFIG_SLSI_TRAFFIC_MON_FOR_NAN)
	if (ndev_vif->ifnum >= SLSI_NAN_DATA_IFINDEX_START)
		slsi_ndp_vif_deactivated_post(sdev);
#endif
	/**
	 * If there is no active vif, we need to:
	 * 1. Stop txbp_v2_conf_manager
	 * 2. Reset CPU affinity to low performance setting
	 * 3. Reset frequency QoS requests to minimum
	 */
	if (list_empty(&txbp_v2_global.netdev_list)) {
		/* Stop configuration manager */
		txbp_v2_global.conf_manager_activated = false;
		if (delayed_work_pending(&txbp_v2_global.conf_manager))
			cancel_delayed_work_sync(&txbp_v2_global.conf_manager);

		/* Reset NAPI CPU affinity to low power mode */
		slsi_txbp_v2_update_napi_affinity(0);

		/* Reset CPU frequency QoS requests to minimum */
		slsi_txbp_v2_update_cpu_freq_policy(0);

		SLSI_NET_INFO(dev, "TXBP_V2: stop txbp_v2_conf_manager\n");
	}
	SLSI_NET_INFO(dev, "TXBP_V2: deactive interfaces(%s)\n", dev->name);
	return true;
}

/**
 * slsi_tx_ps_port_control - Control transmit port state based on peer status
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @peer: Pointer to the peer to update
 * @s: New connection state for the peer
 *
 * This function updates the authorization state of a peer based on its
 * connection state. The authorization state determines whether packets
 * can be transmitted to this peer:
 *   - DISCONNECTED: Mark peer as unauthorized, blocking transmission
 *   - DOING_KEY_CONFIG: Mark peer as unauthorized during key setup
 *   - CONNECTED: Mark peer as authorized, allowing transmission
 *
 * The function is called during connection state transitions for stations,
 * APs, or TDLS peers.
 *
 * Context: Caller must hold ndev_vif->vif_mutex
 *
 * Return: 0 (always succeeds)
 */
int slsi_tx_ps_port_control(struct slsi_dev *sdev, struct net_device *dev, struct slsi_peer *peer, enum slsi_sta_conn_state s)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);

	SLSI_UNUSED_PARAMETER(sdev);
	WLBT_WARN_ON(!SLSI_MUTEX_IS_LOCKED(ndev_vif->vif_mutex));

	switch (s) {
	case SLSI_STA_CONN_STATE_DISCONNECTED:
		net_info_ratelimited("STA disconnected\n");
		peer->authorized = false;
		break;

	case SLSI_STA_CONN_STATE_DOING_KEY_CONFIG:
		net_info_ratelimited("STA doing KEY config\n");
		peer->authorized = false;
		break;

	case SLSI_STA_CONN_STATE_CONNECTED:
		net_info_ratelimited("STA connected\n");
		peer->authorized = true;
		break;

	default:
		net_info_ratelimited("STA state %d\n", s);
		peer->authorized = false;
		break;
	}

	return 0;
}

/**
 * slsi_tx_tdls_update - Handle updates to TDLS connections
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @sta_peer: Pointer to the station peer
 * @tdls_peer: Pointer to the TDLS peer
 * @connection: true if TDLS connection is being established, false if being torn down
 *
 * This function is called when TDLS connection state changes. It handles any
 * transmission-related updates required when a TDLS link is established or
 * removed. Currently no action is required.
 *
 * Return: true (always succeeds)
 */
bool slsi_tx_tdls_update(struct slsi_dev *sdev, struct net_device *dev, struct slsi_peer *sta_peer, struct slsi_peer *tdls_peer, bool connection)
{
	return true;
}

/**
 * slsi_txbp_set_priority - Set QoS priority for a packet
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @peer: Pointer to the destination peer (may be NULL)
 * @skb: Packet buffer to set priority for
 *
 * This function determines and sets the appropriate priority (QoS class) for a packet
 * based on the following factors:
 *   - Network interface availability
 *   - Interface type (AP or STA)
 *   - Multicast/broadcast vs. unicast
 *   - Peer QoS capabilities (QoS enabled/disabled)
 *   - Peer QoS mapping configuration
 *   - Packet protocol and ToS/DSCP values
 *
 * For multicast/broadcast packets on AP interfaces, the priority is determined
 * from the ToS/DSCP field. For unicast packets to QoS-enabled peers, priority
 * comes from either QoS mapping or ToS/DSCP values, with possible downgrade
 * based on ACM (Admission Control Mandatory) settings.
 *
 * The priority value is stored in skb->priority and is used by the transmit
 * backpressure system to map packets to the appropriate access category queue.
 *
 * Context: Non-atomic. Called from transmit path.
 */
__always_inline static void slsi_txbp_set_priority(struct slsi_dev *sdev, struct net_device *dev,
						   struct slsi_peer *peer, struct sk_buff *skb)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	int proto;

	/* Default to lowest priority if interface is not available */
	if (!ndev_vif->is_available) {
		skb->priority = FAPI_PRIORITY_QOS_UP0;
		return;
	}

	proto = be16_to_cpu(eth_hdr(skb)->h_proto);

	/* Handle multicast/broadcast packets on AP interface */
	if (ndev_vif->vif_type == FAPI_VIFTYPE_AP &&
		is_multicast_ether_addr(eth_hdr(skb)->h_dest)) {
#ifdef CONFIG_SCSC_USE_WMM_TOS
		skb->priority = slsi_get_priority_from_tos(skb->data + ETH_HLEN, proto);
#else
		skb->priority = slsi_get_priority_from_tos_dscp(skb->data + ETH_HLEN, proto);
#endif
		return;
	}

	/* Handle unicast packets with valid peer */
	if (peer) {
		if (peer->qos_enabled) {
			/* Get priority based on QoS mapping or ToS/DSCP */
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
			/* QoS not enabled for this peer */
			skb->priority = FAPI_PRIORITY_QOS_UP0;
		}
		/* Downgrade the priority if acm bit is set and tspec is not established */
		slsi_net_downgrade_pri(dev, peer, skb);
	} else {
		/* No peer information available */
		skb->priority = FAPI_PRIORITY_QOS_UP0;
	}
}

/**
 * slsi_tx_select_queue - Select appropriate transmit queue for a packet
 * @dev: Pointer to the network device
 * @skb: Packet buffer to determine queue for
 * @sb_dev: Unused, pointer to subordinate device
 *
 * This function determines which hardware transmit queue should be used for
 * a packet based on:
 *   - Protocol type (control packets like EAP, ARP, DHCP get special handling)
 *   - Packet QoS priority (set in slsi_txbp_set_priority())
 *   - Socket cache information (for consistent flows)
 *   - Hash-based distribution across parallel queues for load balancing
 *
 * Control packets are sent through dedicated high-priority queues, while
 * data packets are distributed across the data queues based on their
 * access category (BE, BK, VI, VO) and a hash-based distribution within
 * each access category to utilize multiple hardware queues.
 *
 * Return: Queue index (mapping) for the packet
 *
 * @note We can think of having different queueing structures for different network interface types.
 *       For example, STA usually has a single peer (the AP), while NAN can have multiple peers
 *       with different link speeds and quality. For NAN, it can be good to have queueing on a per-peer basis.
 *       Ex)
 *         ╭────────────────────────────╮
 *        ╭┴────────────╮              ╭┴────────────╮
 *        │Netdevice STA│              │Netdevice NAN│
 *        ╰┬────────────╯              ╰┬────────────╯
 *        ╭┴──────────╮                ╭┴──────────╮
 *        │Best Effort│                │Best Effort│
 *        ╰┬──────────╯                ╰┬──────────╯
 *         ├───────────────╮            ├───────────────╮
 *        ╭┴────────╮     ╭┴────────╮  ╭┴────────╮     ╭┴────────╮
 *        │Session 0│ ... │Session 7│  │Peer 0   │ ... │Peer 7   │
 *        ╰─────────╯     ╰─────────╯  ╰─────────╯     ╰─────────╯
 *
 *   This can be achieved by slightly changing the behavior of `slsi_tx_select_queue` based on interface type,
 *   i.e., using `peer index` instead of `reciprocal_scale(skb_get_hash(skb), SLSI_TXBP_V2_XPS_SESSION)`
 *   when `dev` is NAN.
 *   The number of total queues should be the same across all interfaces.
 */
u16 slsi_tx_select_queue(struct net_device *dev, struct sk_buff *skb, struct net_device *sb_dev)
{
	u16 proto;
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct sock *sk = skb->sk;
	int queue_index = -1;
	struct slsi_peer *peer = NULL;

	/* Defensive check for uninitialized mac header */
	if (!skb_mac_header_was_set(skb))
		skb_reset_mac_header(skb);

	proto = be16_to_cpu(eth_hdr(skb)->h_proto);

	/* Handle special protocol packets that need dedicated queues */
	switch (proto) {
		case ETH_P_PAE:
		case ETH_P_WAI:
			net_info_ratelimited("EAP packet queue(priority) Selected\n");
			return SLSI_TXBP_V2_QUEUE_MAPPING_PRIORITY;
		case ETH_P_ARP:
			net_info_ratelimited("ARP packet queue Selected\n");
			return SLSI_TXBP_V2_QUEUE_MAPPING_ARP;
		case ETH_P_IP:
			if (slsi_is_dhcp_packet(skb->data) == SLSI_TX_IS_NOT_DHCP)
				break;
			net_info_ratelimited("DHCP packet queue(priority) Selected\n");
			return SLSI_TXBP_V2_QUEUE_MAPPING_PRIORITY;
		default:
			break;
	}

	/* Set packet priority based on peer capabilities and QoS parameters */
	slsi_spinlock_lock(&ndev_vif->peer_lock);
	peer = slsi_get_peer_from_mac(sdev, dev, eth_hdr(skb)->h_dest);
	slsi_txbp_set_priority(sdev, dev, peer, skb);
	slsi_spinlock_unlock(&ndev_vif->peer_lock);

	/* Use cached socket queue information if available */
	if (sk)
		queue_index = sk_tx_queue_get(sk);

	/* Calculate new queue index if no valid cached value */
	if (queue_index < 0 || queue_index >= dev->real_num_tx_queues) {
		/* Map priority to access category and add session ID within that AC */
		queue_index = slsi_frame_priority_to_ac_queue(skb->priority);
		queue_index *= SLSI_TXBP_V2_XPS_SESSION;
		queue_index += reciprocal_scale(skb_get_hash(skb), SLSI_TXBP_V2_XPS_SESSION);

		/* Cache the calculated queue index in the socket for future packets */
		if (sk &&
			sk_fullsock(sk) &&
			rcu_access_pointer(sk->sk_dst_cache)) {
			sk_tx_queue_set(sk, queue_index);
		}
	}
	return queue_index;
}

/**
 * slsi_tx_get_packet_type - Determine if a packet is control or data
 * @skb: Pointer to the socket buffer
 *
 * This function classifies packets as either control packets or data packets
 * based on their queue mapping. Packets sent through the priority queue or
 * ARP queue are classified as control packets, while all others are
 * classified as data packets.
 *
 * Return: SLSI_CTRL_PKT for control packets, SLSI_DATA_PKT for data packets
 */
enum slsi_tx_packet_t slsi_tx_get_packet_type(struct sk_buff *skb)
{
	if (skb->queue_mapping == SLSI_TXBP_V2_QUEUE_MAPPING_PRIORITY || skb->queue_mapping == SLSI_TXBP_V2_QUEUE_MAPPING_ARP)
		return SLSI_CTRL_PKT;
	return SLSI_DATA_PKT;
}

/**
 * __slsi_tx_transmit_ctrl - Transmit control packets
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @skb: Packet buffer to transmit
 *
 * This function handles transmission of control packets (EAP, ARP, DHCP)
 * through appropriate protocol-specific handlers. Each protocol type
 * receives specialized processing:
 *   - EAP/WAPI: Authentication packets via slsi_tx_eapol
 *   - ARP: Address Resolution Protocol via slsi_tx_arp with queue accounting
 *   - IP/DHCP: DHCP packets via slsi_tx_dhcp
 *
 * For ARP packets, the function also updates the transmit queue statistics.
 *
 * Return: Return value from the protocol-specific transmit function,
 *         or -EINVAL for unsupported protocol types
 */
int __slsi_tx_transmit_ctrl(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	int proto = be16_to_cpu(eth_hdr(skb)->h_proto);
	int ret;
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_txbp_v2_netdev *txbp_v2_netdev = NULL;

	switch (proto) {
	case ETH_P_PAE:
	case ETH_P_WAI:
		net_info_ratelimited("Tx EAP\n");
		ret = slsi_tx_eapol(sdev, dev, skb);
		break;
	case ETH_P_ARP:
		net_info_ratelimited("Tx ARP\n");
		read_lock_bh(&ndev_vif->tx_netdev_data_lock);
		txbp_v2_netdev = ndev_vif->tx_netdev_data;
		if (!txbp_v2_netdev) {
			read_unlock_bh(&ndev_vif->tx_netdev_data_lock);
			return -ENODEV;
		}

		spin_lock(&txbp_v2_netdev->arp_lock);
		ret = slsi_tx_arp(sdev, dev, skb);
		if (ret == NETDEV_TX_OK && !ndev_vif->is_fw_test)
			netdev_tx_sent_queue(&dev->_tx[SLSI_TXBP_V2_QUEUE_MAPPING_ARP], 1);
		spin_unlock(&txbp_v2_netdev->arp_lock);
		read_unlock_bh(&ndev_vif->tx_netdev_data_lock);
		break;
	case ETH_P_IP:
		net_info_ratelimited("Tx DHCP\n");
		ret = slsi_tx_dhcp(sdev, dev, skb);
		break;
	default:
		/* Only EAP packets and IP frames with DHCP are stored in SLSI_NETIF_Q_PRIORITY */
		SLSI_NET_ERR(dev, "Bad h_proto=0x%x\n", proto);
		return -EINVAL;
	}
	return ret;
}

/**
 * slsi_tx_transmit_ctrl - Wrapper for control packet transmission
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @skb: Packet buffer to transmit
 *
 * This function is a wrapper around __slsi_tx_transmit_ctrl that handles
 * TAS (Tiem Averaged SAR) SAR limit processing.
 *
 * Return: Return value from __slsi_tx_transmit_ctrl
 */
int slsi_tx_transmit_ctrl(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	int ret;

#if defined(CONFIG_SCSC_WLAN_TAS)
	slsi_mlme_tas_deferred_tx_sar_limit(sdev);
#endif
	ret = __slsi_tx_transmit_ctrl(sdev, dev, skb);

	return ret;
}

/**
 * slsi_tx_mlme_get_vlan_netdev - Get the VLAN network device for a host tag
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the base network device
 * @host_tag: Host tag containing VLAN ID information
 *
 * This function constructs a VLAN interface name by appending the VLAN ID
 * (extracted from the host_tag) to the base device name, then looks up the
 * corresponding network device.
 *
 * The VLAN ID is stored in bits 13-14 of the host_tag (SLSI_HOST_TAG_VLAN_ID_MASK 0x6000)
 * and is appended as ".X" to the base interface name.
 *
 * Return: Pointer to the VLAN network device if found, NULL otherwise
 */
static struct net_device *
slsi_tx_mlme_get_vlan_netdev(struct slsi_dev *sdev,
			     struct net_device *dev,
			     u16 host_tag)
{
	char tmp_name[IFNAMSIZ] = { '\0' };
	char *vlan_if_name = NULL;
	char key_index[5] = { '\0' };
	struct net_device *dev_to_send = NULL;

	strncpy(tmp_name, dev->name, IFNAMSIZ - 1);
	tmp_name[IFNAMSIZ - 1] = '\0';  // Ensure null termination

	snprintf(key_index, sizeof(key_index), ".%d",
			(host_tag & SLSI_HOST_TAG_VLAN_ID_MASK) >> 13);

	// Make sure we have enough space for key_index
	if (strlen(tmp_name) + strlen(key_index) < IFNAMSIZ) {
		vlan_if_name = strcat(tmp_name, key_index);
		dev_to_send = slsi_get_netdev_by_ifname(sdev, vlan_if_name);
	}

	return dev_to_send;
}

/**
 * slsi_tx_completed_queue - Update network device queue after ARP packet completion
 * @dev_queue: Pointer to the netdev queue to update
 * @pkts: Number of packets completed (unused, always uses 1)
 * @bytes: Number of bytes completed (unused, always uses 1)
 * @host_tag: Host tag of the completed packet
 *
 * This function updates the ARP queue statistics after a packet
 * transmission has been completed. It checks if there are pending packets
 * in the queue before marking one as completed to avoid accounting errors.
 *
 * The function uses the Dynamic Queue Limits (DQL) system to track ARP queue
 * statistics for flow control purposes.
 */
void slsi_tx_completed_queue(struct netdev_queue *dev_queue,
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

/**
* slsi_tx_mlme_ind - Process MLME frame transmission indication fpr ARP
* @sdev: Pointer to the SLSI device
* @dev: Pointer to the network device
* @skb: Packet buffer containing the MLME indication
*
* This function processes MLME frame transmission indications, specifically
* for ARP packets. When an ARP frame transmission is indicated by the firmware,
* this function updates the corresponding queue statistics to maintain proper
* flow control.
*
* For AP interfaces with VLAN support, it determines the correct VLAN interface
* using the host_tag VLAN ID bits.
*
* Return: 0 on success, -ENODEV if the device is not available
*/
int slsi_tx_mlme_ind(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	u16 host_tag = fapi_get_u16(skb, u.mlme_frame_transmission_ind.host_tag);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_txbp_v2_netdev *txbp_v2_netdev = NULL;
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

	read_lock_bh(&ndev_vif->tx_netdev_data_lock);
	txbp_v2_netdev = ndev_vif->tx_netdev_data;
	if (!txbp_v2_netdev) {
		read_unlock_bh(&ndev_vif->tx_netdev_data_lock);
		return -ENODEV;
	}

	spin_lock_bh(&txbp_v2_netdev->arp_lock);
	slsi_tx_completed_queue(&dev_to_send->_tx[SLSI_TXBP_V2_QUEUE_MAPPING_ARP], 1, 1, host_tag);
	spin_unlock_bh(&txbp_v2_netdev->arp_lock);
	read_unlock_bh(&ndev_vif->tx_netdev_data_lock);

	return 0;
}

/**
 * slsi_tx_mlme_cfm - Process MLME frame send confirmation for ARP
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @skb: Packet buffer containing the MLME confirmation
 *
 * This function processes MLME frame send confirmations, specifically
 * for ARP packets. When the firmware confirms an ARP frame transmission,
 * this function updates the network device queue statistics if the
 * transmission failed.
 *
 * For AP interfaces with VLAN support, it determines the correct VLAN
 * interface using the host_tag VLAN ID bits.
 *
 * Return: 0 on success, -ENODEV if the device is not available
 */
int slsi_tx_mlme_cfm(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	u16 host_tag = fapi_get_u16(skb, u.mlme_send_frame_cfm.host_tag);
	u16 req_status = fapi_get_u16(skb, u.mlme_send_frame_cfm.result_code);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_txbp_v2_netdev *txbp_v2_netdev = NULL;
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

	read_lock_bh(&ndev_vif->tx_netdev_data_lock);
	txbp_v2_netdev = ndev_vif->tx_netdev_data;
	if (!txbp_v2_netdev) {
		read_unlock_bh(&ndev_vif->tx_netdev_data_lock);
		return -ENODEV;
	}

	spin_lock_bh(&txbp_v2_netdev->arp_lock);
	if (req_status != FAPI_RESULTCODE_SUCCESS)
		slsi_tx_completed_queue(&dev_to_send->_tx[SLSI_TXBP_V2_QUEUE_MAPPING_ARP], 1, 1, host_tag);
	spin_unlock_bh(&txbp_v2_netdev->arp_lock);
	read_unlock_bh(&ndev_vif->tx_netdev_data_lock);

	return 0;
}

/**
 * slsi_txbp_v2_schedule_napi - Schedule NAPI instances for packet processing
 *
 * This function determines whether to schedule NAPI instances based on the current
 * buffer availability. It only schedules NAPI processing when there is sufficient
 * buffer space available for meaningful work (at least as much as would be processed
 * by all NAPI instances at their polling weight).
 *
 * If sufficient buffers are available, all max weight NAPI instances are scheduled
 * to run, allowing them to process packets in their respective scheduling lists.
 */
__always_inline static void slsi_txbp_v2_schedule_napi(void) {
	const int mod = atomic_read(&txbp_v2_global.stats.mod);
	const int cod = atomic_read(&txbp_v2_global.stats.cod);
	int napi_idx = 0;

	/* Only schedule if there's enough buffer capacity for meaningful work */
	if ((mod - cod) < (SLSI_TXBP_V2_NUM_OF_NAPI_INSTANCES * NAPI_POLL_WEIGHT))
		return;

	/* Schedule all NAPI instances */
	for (napi_idx = 0; napi_idx < SLSI_TXBP_V2_NUM_OF_NAPI_INSTANCES; napi_idx++)
		napi_schedule(&txbp_v2_global.napi[napi_idx].instance);
}

/**
 * slsi_txbp_v2_enqueue - Enqueue a packet for transmission
 * @dev: Pointer to the network device
 * @ndev_vif: Pointer to the network device VIF context
 * @skb: Packet buffer to enqueue
 *
 * This function enqueues a packet into the appropriate transmit queue based on
 * its queue_mapping, and schedules processing if needed. It performs flow control
 * by stopping the netdev subqueue if the driver queue becomes too full.
 *
 * When xmit_more is not set (indicating no more packets are immediately pending),
 * the function adds the queue to the scheduling list and triggers NAPI processing.
 *
 * Context: Called with BH disabled, acquires tx_netdev_data_lock
 */
__always_inline static void slsi_txbp_v2_enqueue(struct net_device *dev, struct netdev_vif *ndev_vif, struct sk_buff *skb)
{
	const u16 queue_mapping = skb->queue_mapping;
	struct slsi_txbp_v2_netdev *netdev = NULL;
	struct slsi_txbp_v2_napi_queue *napi_queue = NULL;

	netdev = (struct slsi_txbp_v2_netdev *)ndev_vif->tx_netdev_data;
	if (!netdev) {
		dev_kfree_skb(skb);
		SLSI_NET_ERR(dev, "netdev is NULL\n");
		return;
	}

	napi_queue = &netdev->napi_queue[queue_mapping];
	if (!napi_queue) {
		dev_kfree_skb(skb);
		SLSI_NET_ERR(dev, "txbp_v2_napi_queue is NULL\n");
		return;
	}
	slsi_skb_cb_get(skb)->enqueued_time = jiffies;
	skb_queue_tail(&napi_queue->q, skb);
	napi_queue->bytes_sent += skb->len;
	napi_queue->packets_sent++;

	if (!netdev_xmit_more()) {
		if ((READ_ONCE(napi_queue->q.qlen) >= atomic_read(&txbp_v2_global.stats.mod) * 2) &&
			!__netif_subqueue_stopped(dev, queue_mapping))
				netif_stop_subqueue(dev, queue_mapping);
		slsi_txbp_v2_add_to_scheduling_list(napi_queue);
		slsi_txbp_v2_schedule_napi();
	}
}

/**
 * slsi_tx_transmit_ap_multicast - Transmit multicast/broadcast packet from AP
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @skb: Packet buffer to transmit
 *
 * This function handles transmission of multicast/broadcast packets from
 * an AP interface. It prepares the packet by:
 *   1. Adding the firmware API header (ma_unitdata_req)
 *   2. Setting appropriate parameters for multicast transmission
 *   3. Using special reserved peer index (0) for multicast/broadcast
 *   4. Handling group key selection for VLAN interfaces
 *
 * After preparing the packet with appropriate FAPI parameters, it enqueues
 * the packet to the max weight scheduler for transmission.
 *
 * Return: NETDEV_TX_OK (always succeeds)
 */
__always_inline static int slsi_tx_transmit_ap_multicast(struct slsi_dev *sdev, struct net_device *dev,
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
	peer_index = 0; /* Reserved peer index for M/B cast */
	fapi_set_u16(skb, id,		   MA_UNITDATA_REQ);
	fapi_set_u16(skb, receiver_pid, 0);
	fapi_set_u16(skb, sender_pid,   SLSI_TX_PROCESS_ID_MIN);
	fapi_set_u32(skb, fw_reference, 0);
	fapi_set_u16(skb, u.ma_unitdata_req.vif, vif_index);
	fapi_set_u16(skb, u.ma_unitdata_req.configuration_option, FAPI_OPTION_INLINE);
	fapi_set_u16(skb, u.ma_unitdata_req.flow_id, FAPI_PRIORITY_CONTENTION >> 8);
	fapi_set_memcpy(skb, u.ma_unitdata_req.address, ehdr->h_source);
	fapi_set_low16_u32(skb, u.ma_unitdata_req.spare_1, group_key_index);
	fapi_set_high16_u32(skb, u.ma_unitdata_req.spare_1, host_tag_ma_unitdata_req++);

	cb = slsi_skb_cb_init(skb);
	cb->sig_length = fapi_sig_size(ma_unitdata_req);
	cb->data_length = skb->len;
	cb->peer_idx = peer_index;

	slsi_txbp_v2_enqueue(dev, ndev_vif, skb);
	return NETDEV_TX_OK;
}

#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
/**
 * slsi_tx_transmit_nan_multicast - Transmit multicast packet for NAN (Neighbor Awareness Networking)
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @skb: Packet buffer to transmit
 *
 * This function handles transmission of multicast packets for NAN interfaces.
 * Unlike standard multicast handling, NAN multicast requires duplicating the
 * packet for each peer and sending it unicast. This is because:
 *   1. NAN peers may be on different NDL (NAN Data Links)
 *   2. Each peer may have different QoS capabilities
 *
 * The function:
 *   1. Verifies peer exists and is authorized
 *   2. Prepares the packet with NAN-specific FAPI parameters
 *   3. Iterates through all peers on the interface
 *   4. Creates a duplicate packet for each valid peer
 *   5. Customizes each duplicate with peer-specific parameters
 *   6. Converts the multicast destination to the specific peer's address
 *   7. Enqueues each duplicate for transmission
 *
 * The original skb is consumed after processing all peers.
 *
 * Return: NETDEV_TX_OK on success, -EINVAL if no valid peer or peer not authorized
 */
__always_inline static int slsi_tx_transmit_nan_multicast(struct slsi_dev *sdev, struct net_device *dev,
							  struct sk_buff *skb)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	const int len = skb->len;
	struct slsi_peer *peer;
	struct slsi_skb_cb *cb;
	u8 i = 0;
	void *header = NULL;
	struct sk_buff_head multicast_pkts;
	u8 ns_mac_addr[ETH_ALEN] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
	bool ns_ms2us = false;
	u16 flow_priority = 0;

	skb_queue_head_init(&multicast_pkts);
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
	fapi_set_u16(skb, id, MA_UNITDATA_REQ);
	fapi_set_u16(skb, receiver_pid, 0);
	fapi_set_u16(skb, sender_pid, SLSI_TX_PROCESS_ID_MIN);
	fapi_set_u32(skb, fw_reference, 0);
	fapi_set_memcpy(skb, u.ma_unitdata_req.address, sdev->nan_cluster_id);
	fapi_set_high16_u32(skb, u.ma_unitdata_req.spare_1, host_tag_ma_unitdata_req++);

	cb = slsi_skb_cb_init(skb);
	cb->sig_length = fapi_sig_size(ma_unitdata_req);
	cb->data_length = skb->len;

	peer->sinfo.tx_bytes += len;

	if (ns_ms2us) {
		fapi_set_u16(skb, u.ma_unitdata_req.configuration_option, FAPI_OPTION_INLINE);
		if (peer->qos_enabled)
			flow_priority = (skb->priority & FLOW_ID_U16_LOW_MASK) |
					((peer->flow_id) & FLOW_ID_U16_HIGH_MASK);
		else
			flow_priority = ((FAPI_PRIORITY_CONTENTION >> 8) & FLOW_ID_U16_LOW_MASK) |
					((peer->flow_id) & FLOW_ID_U16_HIGH_MASK);

		fapi_set_u16(skb, u.ma_unitdata_req.flow_id, flow_priority);
		fapi_set_u16(skb, u.ma_unitdata_req.vif, peer->ndl_vif);
		cb->peer_idx = peer->aid;
		ether_addr_copy(eth_hdr(skb)->h_dest, ns_mac_addr);
		slsi_txbp_v2_enqueue(dev, ndev_vif, skb);
	} else {
		fapi_set_u16(skb, u.ma_unitdata_req.configuration_option, FAPI_OPTION_INLINE | FAPI_OPTION_GROUP);
		fapi_set_memcpy(skb, u.ma_unitdata_req.address, eth_hdr(skb)->h_dest);
		fapi_set_u16(skb, u.ma_unitdata_req.flow_id, 0);
		for (i = 0; i < SLSI_PEER_INDEX_MAX; i++) {
			if (ndev_vif->peer_sta_record[i] && ndev_vif->peer_sta_record[i]->valid) {
				fapi_set_u16(skb, u.ma_unitdata_req.vif, ndev_vif->peer_sta_record[i]->ndl_vif);
				cb->peer_idx = peer->aid;
				slsi_txbp_v2_enqueue(dev, ndev_vif, skb);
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

/**
 * slsi_tx_transmit_normal - Transmit unicast packet to a specific peer
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @skb: Packet buffer to transmit
 *
 * This function handles transmission of unicast packets to a specific peer.
 * It performs the following operations:
 *   1. Verifies peer exists and is authorized
 *   2. Adds packet tracking tags for LPC (Local packet capture) if enabled
 *   3. Prepares the packet with FAPI header and appropriate parameters
 *   4. Determines correct VIF (Virtual Interface) based on interface type
 *   5. Sets QoS parameters if peer supports them
 *   6. Sets appropriate addressing based on mode (STA, AP, TDLS, NAN)
 *   7. Updates statistics for the peer and traffic monitoring
 *   8. Enqueues the packet for transmission through the max weight scheduler
 *
 * Special handling exists for TDLS peers, AP_VLAN interfaces and NAN data paths.
 *
 * Return: NETDEV_TX_OK on success, -EINVAL if peer not found or not authorized
 */
__always_inline static int slsi_tx_transmit_normal(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	const int len = skb->len;
	struct slsi_peer  *peer;
	enum slsi_traffic_q tq;
	u8 vif;
	u8 peer_index;
	struct slsi_skb_cb  *cb;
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

	/* Determine correct VIF based on interface type */
	if (ndev_vif->ifnum < SLSI_NAN_DATA_IFINDEX_START)
		vif = ndev_vif->vifnum;
	else
		vif = peer->ndl_vif;

	if (ndev_vif->iftype == NL80211_IFTYPE_AP_VLAN) {
		rcu_read_lock();
		vif = ((struct netdev_vif *)netdev_priv(ndev_vif->netdev_ap))->vifnum;
		rcu_read_unlock();
	}

	peer_index = MAP_QS_TO_AID(peer->queueset);
	fapi_set_u16(skb, id,		   MA_UNITDATA_REQ);
	fapi_set_u16(skb, receiver_pid, 0);
	fapi_set_u16(skb, sender_pid,   SLSI_TX_PROCESS_ID_MIN);
	fapi_set_u32(skb, fw_reference, 0);
	fapi_set_u16(skb, u.ma_unitdata_req.vif, vif);
	if (slsi_skb_cb_get(skb)->is_amsdu)
		fapi_set_u16(skb, u.ma_unitdata_req.configuration_option, FAPI_OPTION_DELAYED | FAPI_OPTION_INLINE);
	else
		fapi_set_u16(skb, u.ma_unitdata_req.configuration_option, FAPI_OPTION_INLINE);

	/* by default the priority is set to contention. It is overridden and set appropriate
	* priority if peer supports QoS. The broadcast/multicast frames are sent in non-QoS.
	*/
	if (peer->qos_enabled)
		fapi_set_u16(skb, u.ma_unitdata_req.flow_id, (skb->priority & FLOW_ID_U16_LOW_MASK) |
							     (peer->flow_id & FLOW_ID_U16_HIGH_MASK));
	else
		fapi_set_u16(skb, u.ma_unitdata_req.flow_id, ((FAPI_PRIORITY_CONTENTION >> 8) & FLOW_ID_U16_LOW_MASK) |
							      (peer->flow_id & FLOW_ID_U16_HIGH_MASK));

	/* Set appropriate addressing based on interface type */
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

	cb = slsi_skb_cb_init(skb);
	cb->sig_length = fapi_sig_size(ma_unitdata_req);
	cb->data_length = skb->len;
	cb->peer_idx = peer_index;

	peer->sinfo.tx_bytes += len;
	slsi_traffic_mon_event_tx(sdev, dev, len);
	slsi_tdls_manager_event_tx(sdev, dev, skb, tq);
	slsi_txbp_v2_enqueue(dev, ndev_vif, skb);
	slsi_spinlock_unlock(&ndev_vif->peer_lock);
	return ret;
}

/**
 * slsi_tx_transmit_data - Transmit a data packet through the appropriate path
 * @sdev: Pointer to the SLSI device
 * @dev: Pointer to the network device
 * @skb: Packet buffer to transmit
 *
 * This function is the main entry point for data packet transmission. It:
 *   1. Verifies the interface is active and properly initialized
 *   2. Determines if the packet is unicast or multicast/broadcast
 *   3. Converts Ethernet II frames to subframe MSDU format if enabled
 *   4. Routes the packet to the appropriate transmission handler:
 *      - slsi_tx_transmit_ap_multicast: For multicast from AP interfaces
 *      - slsi_tx_transmit_nan_multicast: For multicast from NAN interfaces
 *      - slsi_tx_transmit_normal: For all unicast packets
 *
 * The function provides a unified entry point while specialized handlers
 * manage the different packet types and destination scenarios.
 *
 * Return: NETDEV_TX_OK on success, -ENODEV if interface not ready,
 *         or other error codes from the specific transmission handlers
 */
int slsi_tx_transmit_data(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_txbp_v2_netdev *netdev = NULL;
	const bool is_mcast = is_multicast_ether_addr(eth_hdr(skb)->h_dest);
	int ret;

	/* Verify interface is active */
	if (unlikely(!ndev_vif->activated))
		return -ENODEV;

	read_lock_bh(&ndev_vif->tx_netdev_data_lock);
	netdev = (struct slsi_txbp_v2_netdev *)ndev_vif->tx_netdev_data;
	if (unlikely(!netdev)) {
		read_unlock_bh(&ndev_vif->tx_netdev_data_lock);
		return -ENODEV;
	}

	/* Convert Ethernet II frames to MSDU format if enabled */
	if (is_msdu_enable())
		ethr_ii_to_subframe_msdu(skb);

	/* Route packet to the appropriate transmission handler */
	if ((ndev_vif->vif_type == FAPI_VIFTYPE_AP ||
	    ndev_vif->iftype == NL80211_IFTYPE_AP_VLAN) && is_mcast)
		ret = slsi_tx_transmit_ap_multicast(sdev, dev, skb);
#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
/* For NAN vif_index is set to ndl_vif */
	else if (ndev_vif->ifnum >= SLSI_NAN_DATA_IFINDEX_START && is_mcast)
		ret = slsi_tx_transmit_nan_multicast(sdev, dev, skb);
#endif
	else
		ret = slsi_tx_transmit_normal(sdev, dev, skb);
	read_unlock_bh(&ndev_vif->tx_netdev_data_lock);

	return ret;
}

/**
 * slsi_tx_done - Process TX completion callback from firmware
 * @sdev: Pointer to the SLSI device
 * @colour: Identifier containing interface and queue information
 * @more: Flag indicating if more completions are pending
 *
 * This function is called when a TX request is completed by the firmware.
 * It decrements the Current Outstanding Data (COD) counters at various levels:
 *   - Global level for overall flow control
 *   - Network device level
 *   - Access category level
 *   - Queue level
 *
 * The function uses the colour parameter to identify which specific queue
 * the completion belongs to, using struct slsi_txbp_v2_colour.
 *
 * Context: Process with BH disabled or BH
 * Lock: rx_lock assumed to be held by caller
 *
 * Return: 0 on success, -ENODEV if device not found
 */
int slsi_tx_done(struct slsi_dev *sdev, unsigned int colour, bool more)
{
	struct net_device *dev = NULL;
	struct netdev_vif *ndev_vif = NULL;
	struct slsi_txbp_v2_netdev *netdev = NULL;
	const struct slsi_txbp_v2_colour mbulkcolour = { .u.colour = colour };
	static DEFINE_RATELIMIT_STATE(_rs, (1 * HZ), 2);

	rcu_read_lock();
	read_lock_bh(&txbp_v2_global.netdev_list_lock);
	if (mbulkcolour.u.decomposed_colour.magic == SLSI_TXBP_V2_COLOUR_MAGIC) {
		dev = slsi_get_netdev_rcu(sdev, mbulkcolour.u.decomposed_colour.vif_index);
		atomic_dec(&txbp_v2_global.stats.cod);
		if (dev) {
			struct slsi_txbp_v2_napi_queue *napi_queue = NULL;

			ndev_vif = netdev_priv(dev);
			netdev = (struct slsi_txbp_v2_netdev *)ndev_vif->tx_netdev_data;
			if (!netdev) {
				SLSI_NET_ERR(dev, "Invalid tx_netdev_data(%d:%d)\n", mbulkcolour.u.decomposed_colour.queue_mapping, mbulkcolour.u.decomposed_colour.vif_index);
				read_unlock_bh(&txbp_v2_global.netdev_list_lock);
				rcu_read_unlock();
#if defined(CONFIG_SCSC_PCIE_CHIP) || defined(CONFIG_SCSC_PCIE_REDWOOD_X86)
				scsc_service_tlb_invalidate_all();
#endif
				return 0;
			}
			napi_queue = &netdev->napi_queue[mbulkcolour.u.decomposed_colour.queue_mapping];
			atomic_dec(&napi_queue->netdev->stats.cod);
			atomic_dec(&napi_queue->access_category->stats.cod);
			atomic_dec(&napi_queue->stats.cod);
			if (__ratelimit(&_rs))
				SLSI_NET_INFO(dev, "MOD: %d COD: %d\n", atomic_read(&txbp_v2_global.stats.mod), atomic_read(&txbp_v2_global.stats.cod));
		} else {
			SLSI_ERR(sdev, "Invalid dev\n");
			read_unlock_bh(&txbp_v2_global.netdev_list_lock);
			rcu_read_unlock();
#if defined(CONFIG_SCSC_PCIE_CHIP) || defined(CONFIG_SCSC_PCIE_REDWOOD_X86)
			scsc_service_tlb_invalidate_all();
#endif
			return -ENODEV;
		}
	} else {
		SLSI_ERR(sdev, "Invalid mbulk magic %x\n", mbulkcolour.u.decomposed_colour.magic);
	}
	read_unlock_bh(&txbp_v2_global.netdev_list_lock);
	rcu_read_unlock();

	if (!more) {
		slsi_txbp_v2_schedule_napi();
#if defined(CONFIG_SCSC_PCIE_CHIP) || defined(CONFIG_SCSC_PCIE_REDWOOD_X86)
		scsc_service_tlb_invalidate_all();
#endif
	}

	return 0;
}

/**
 * Lock: N/A
 * Context: Process
 * Description: It is called when there is write from udi cdev.
 * Need to check if it is still used.
 */
int slsi_tx_transmit_lower(struct slsi_dev *sdev, struct sk_buff *skb)
{
	struct net_device *dev;
	struct netdev_vif *ndev_vif;
	struct slsi_peer  *peer;
	u16			   vif;
	u8				*dest;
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
		slsi_txbp_v2_enqueue(dev, ndev_vif, skb);
		return NETDEV_TX_OK;
	}

	slsi_spinlock_lock(&ndev_vif->peer_lock);
	peer = slsi_get_peer_from_mac(sdev, dev, dest);
	if (!peer) {
		SLSI_NET_ERR(dev, "no peer record for " MACSTR ", dropping TX frame\n", MAC2STR(dest));
		slsi_spinlock_unlock(&ndev_vif->peer_lock);
		return -EINVAL;
	}
	slsi_debug_frame(sdev, dev, skb, "TX");

	if ((fapi_get_u16(skb, u.ma_unitdata_req.flow_id) & FLOW_ID_U16_LOW_MASK) == (FAPI_PRIORITY_CONTENTION >> 8))
		skb->priority = FAPI_PRIORITY_QOS_UP0;
	else
		skb->priority = fapi_get_u16(skb, u.ma_unitdata_req.flow_id) & FLOW_ID_U16_LOW_MASK;

	slsi_txbp_v2_enqueue(dev, ndev_vif, skb);
	slsi_spinlock_unlock(&ndev_vif->peer_lock);

	return NETDEV_TX_OK;
}

/**
 * slsi_tx_timeout - Handle transmit timeout for network device
 * @dev: Pointer to the network device
 *
 * This function is called when the networking stack detects that
 * a transmit operation has timed out. Currently not implemented.
 */
void slsi_tx_timeout(struct net_device *dev)
{

}

/**
 * slsi_txbp_suspend - Suspend transmit backpressure processing
 * @sdev: Pointer to the SLSI device
 *
 * This function suspends the transmit backpressure system by disabling
 * all NAPI instances used for max weight scheduling. It's typically
 * called during system suspend or driver unload to prevent further
 * packet processing.
 *
 * Context: Process context, takes device start_stop_mutex
 */
void slsi_txbp_suspend(struct slsi_dev *sdev)
{
	int napi_idx = 0;

	SLSI_MUTEX_LOCK(sdev->start_stop_mutex);
	for(napi_idx = 0 ; napi_idx < SLSI_TXBP_V2_NUM_OF_NAPI_INSTANCES ; napi_idx++) {
		napi_disable(&txbp_v2_global.napi[napi_idx].instance);
	}
	SLSI_MUTEX_UNLOCK(sdev->start_stop_mutex);
	return;
}

/**
 * slsi_txbp_resume - Resume transmit backpressure processing
 * @sdev: Pointer to the SLSI device
 *
 * This function resumes the transmit backpressure system by re-enabling
 * all NAPI instances used for max weight scheduling. It's typically
 * called during system resume or driver initialization to restart
 * packet processing.
 *
 * Context: Process context, takes device start_stop_mutex
 */
void slsi_txbp_resume(struct slsi_dev *sdev)
{
	int napi_idx = 0;

	SLSI_MUTEX_LOCK(sdev->start_stop_mutex);
	for(napi_idx = 0 ; napi_idx < SLSI_TXBP_V2_NUM_OF_NAPI_INSTANCES ; napi_idx++) {
		napi_enable(&txbp_v2_global.napi[napi_idx].instance);
	}
	SLSI_MUTEX_UNLOCK(sdev->start_stop_mutex);
}

/**
 * slsi_tx_get_gcod - Retrieve the global current outstanding data
 *
 * Returns the global current outstanding data (COD) to WiFi firmware.
 * This function provides a snapshot of the total pending data across
 * all network devices and access categories.
 *
 * Context: Can be called from any context that requires checking
 * the global outstanding data state.
 *
 * Return: The global current outstanding data value.
 */
int slsi_tx_get_gcod(void)
{
	return atomic_read(&txbp_v2_global.stats.cod);
}

/**
 * slsi_txbp_get_colour - Generate a color value for packet identification
 * @vif_index: Virtual interface index
 * @skb: Packet buffer to generate color for
 *
 * This function generates a 32-bit color value that uniquely identifies
 * a packet based on its queue mapping and VIF index. The color format is:
 *
 *  31       24 23           16 15           0
 * ╭───────────┬───────────────┬─────────────╮
 * │  Magic    │  Queue        │   VIF       │
 * │  (0x01)   │ Mapping       │  Index      │
 * ╰───────────┴───────────────┴─────────────╯
 *
 * The color value is used for packet tracking and debugging.
 *
 * Return: 32-bit color value with magic number (0x01), queue mapping,
 *         and vif_index combined
 */
unsigned int slsi_txbp_get_colour(u16 vif_index, struct sk_buff *skb)
{
	struct slsi_txbp_v2_colour mbulkcolour = {
		.u.decomposed_colour = {
			.vif_index = vif_index,						   /* 2 bytes */
			.queue_mapping = (skb->queue_mapping & 0xff),	 /* 1 byte */
			.magic = SLSI_TXBP_V2_COLOUR_MAGIC				/* 1 byte */
		}
	};

	return mbulkcolour.u.colour;
}

/**
 * slsi_tx_get_cod - Retrieve current outstanding data for various contexts
 * @sdev: Pointer to the SLSI device structure
 * @tx_priv: Private transmission context (optional)
 * @gcod: Pointer to store global current outstanding data
 * @netdev_cod: Pointer to store network device current outstanding data
 * @ac_cod: Array to store current outstanding data per access category
 *
 * Populates the provided pointers with current outstanding data (COD)
 * information for different contexts:
 * - Global outstanding data
 * - Network device outstanding data
 * - Per access category outstanding data
 *
 * The access categories are:
 * - SLSI_TRAFFIC_Q_BE: Best Effort
 * - SLSI_TRAFFIC_Q_BK: Background
 * - SLSI_TRAFFIC_Q_VI: Video
 * - SLSI_TRAFFIC_Q_VO: Voice
 *
 * Context: Typically called during transmission path analysis
 * or network device state checking.
 *
 * Return: 0 on success, negative error code on failure.
 */
int slsi_tx_get_cod(struct slsi_dev *sdev, void *tx_priv, int *gcod, int *netdev_cod, int *ac_cod)
{
	if (WLBT_WARN_ON(!sdev) || WLBT_WARN_ON(!tx_priv) || WLBT_WARN_ON(!gcod) || WLBT_WARN_ON(!netdev_cod) ||
		WLBT_WARN_ON(!ac_cod))
		return -EINVAL;

	struct slsi_txbp_v2_netdev *netdev = (struct slsi_txbp_v2_netdev *)tx_priv;

	spin_lock_bh(&netdev->arp_lock);
	*gcod = atomic_read(&txbp_v2_global.stats.cod);
	*netdev_cod = atomic_read(&netdev->stats.cod);
	ac_cod[SLSI_TRAFFIC_Q_BE] = atomic_read(&netdev->access_category[SLSI_TRAFFIC_Q_BE].stats.cod);
	ac_cod[SLSI_TRAFFIC_Q_BK] = atomic_read(&netdev->access_category[SLSI_TRAFFIC_Q_BK].stats.cod);
	ac_cod[SLSI_TRAFFIC_Q_VI] = atomic_read(&netdev->access_category[SLSI_TRAFFIC_Q_VI].stats.cod);
	ac_cod[SLSI_TRAFFIC_Q_VO] = atomic_read(&netdev->access_category[SLSI_TRAFFIC_Q_VO].stats.cod);
	spin_unlock_bh(&netdev->arp_lock);
	return 0;
}

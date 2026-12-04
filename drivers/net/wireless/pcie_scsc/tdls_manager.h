/*****************************************************************************
 *
 * Copyright (c) 2021 - 2021 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/
#ifndef __TDLS_MANAGER_H__
#define __TDLS_MANAGER_H__

#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/slab.h>
#include <linux/list_sort.h>

#include "dev.h"
#define TDLS_PEER_HASH_TABLE_SIZE BIT(4)
#define SLSI_TDLS_MAX_PEERS (14)
#define SLSI_TDLS_TX_AC (4)

/**
 * enum tdls_peer_state - TDLS peer state machine
 * @SLSI_TDLS_PEER_ACTIVE:           TDLS peer is in active mode
 * @SLSI_TDLS_PEER_DISCOVER:         TDLS discovery request is sent
 *                                   it can transition to SLSI_TDLS_PEER_DISCOVERED_IND if a peer is discovered
 * @SLSI_TDLS_PEER_DISCOVERED_IND:   TDLS peer is discovered. it can transition to SLSI_TDLS_PEER_SETUP
 * @SLSI_TDLS_PEER_CANDIDATE_SETUP:  TDLS candidate setup request is sent
 *                                   it can transition to SLSI_TDLS_PEER_CONNECTED_IND
 * @SLSI_TDLS_PEER_SETUP:            TDLS forced setup request is sent
 *                                   it can transition to SLSI_TDLS_PEER_CONNECTED_IND
 * @SLSI_TDLS_PEER_CONNECTED_IND:    TDLS connected indication is received
 * @SLSI_TDLS_PEER_TEARDOWN:         TDLS teardown request is sent. it can transition to SLSI_TDLS_PEER_INACTIVE
 * @SLSI_TDLS_PEER_DISCONNECTED_IND: TDLS disconnected indication is received
 *                                   it can transition to SLSI_TDLS_PEER_INACTIVE
 * @SLSI_TDLS_PEER_CFM_EINVAL:       TDLS confirm received with invalid parameters
 *                                   it can transition to SLSI_TDLS_PEER_INACTIVE
 * @SLSI_TDLS_PEER_CFM_EOPNOTSUPP:   TDLS confirm received with not supported parameters
 *                                   it can transition to SLSI_TDLS_PEER_INACTIVE
 * @SLSI_TDLS_PEER_CFM_SUCCESS:      TDLS confirm received with success for the any mlme tdls action
 *                                   unless it receives confirm from FW it cannot transition to this state
 *                                   but can SLSI_TDLS_PEER_IND_TIMEOUT
 * @SLSI_TDLS_PEER_INACTIVE:         TDLS peer is in inactive mode. no valid transitions
 * @SLSI_TDLS_PEER_BLOCKED:          TDLS peer is blocked for roaming
 *                                   it can transition to SLSI_TDLS_PEER_INACTIVE in case of TDLS blocked timeout
 * @SLSI_TDLS_PEER_IND_TIMEOUT:      TDLS indication timeout. it can transition to SLSI_TDLS_PEER_INACTIVE
 */
enum tdls_peer_state {
	SLSI_TDLS_PEER_ACTIVE,
	SLSI_TDLS_PEER_DISCOVER,
	SLSI_TDLS_PEER_DISCOVERED_IND,
	SLSI_TDLS_PEER_CANDIDATE_SETUP,
	SLSI_TDLS_PEER_SETUP,
	SLSI_TDLS_PEER_CONNECTED_IND,
	SLSI_TDLS_PEER_TEARDOWN,
	SLSI_TDLS_PEER_DISCONNECTED_IND,
	SLSI_TDLS_PEER_CFM_EINVAL,
	SLSI_TDLS_PEER_CFM_EOPNOTSUPP,
	SLSI_TDLS_PEER_CFM_SUCCESS,
	SLSI_TDLS_PEER_INACTIVE,
	SLSI_TDLS_PEER_BLOCKED,
	SLSI_TDLS_PEER_IND_TIMEOUT,
	SLSI_TDLS_PEER_BLOCKACK_IND
};

/**
 * struct tdls_manager - Structure managing active peers and their state transitions
 * @active: A flag to check if tdls_manager is active
 * @peer_hash_lock: A spinlock used to synchronize the peer_hash_table
 * @peer_hash_table: A hash table used to store peer records for traffic monitoring
 * @active_peer_manager: Manage active peer based on traffic and
 *                       triggers discovery and teardown TDLS actions.
 *                       It is called with 1 sec interval.
 * @state_transition_queue_mutex: Synchronize with state_transition_queue.
 *                                While holding this lock, we can guarantee that no state transition happens.
 *                                Noting that peer is removed by peer_state_transition_manager,
 *                                we can guarantee that peer record is always valid under this mutex.
 * @state_transition_queue: State transition request queue.
 * @peer_state_transition_manager: Handle all state transition request for serialization
 */
struct tdls_manager {
	u8 active;
	spinlock_t peer_hash_lock;
	struct hlist_head peer_hash_table[TDLS_PEER_HASH_TABLE_SIZE];
	struct delayed_work active_peer_manager;
	struct mutex state_transition_queue_mutex;
	struct list_head state_transition_queue;
	struct work_struct peer_state_transition_manager;
};

/**
 * struct tdls_tx_traffic - Structure managing tx traffic
 * @count: The count of tx traffic
 * @last_sent: The time for the last sent packet
 * @ischecked: A flag to check if count has exceeded a threshold in succession
 */
struct tdls_tx_traffic {
	u32 count;
	ktime_t last_sent;
	bool ischecked;
};

/**
 * struct tdls_peer - TDLS peer STA information.
 * @mac_addr: peer MAC address
 * @state: tdls peer state
 * @tdls_weight: the weight value to determine the tdls threshold.
 * @tx_packets: the number of tx packets
 * @tdls_peer_ind_timeout_work: delayed work for the timeout for tdls peer indication
 * @tdls_peer_blocked_work: delayed work to block tdls action when roaming has started
 * @dev: a struct of net device
 * @manager: a pointer for the tdls manager
 * @hlist: For peer_hash_table
 * @no_traffic_count: Count to detect that there is no traffic
 * @ooo_blockack_ind_skb: skb to detect and store skb that blockack indication arrived out of order
 *
 * There can be more than 14 peers need to be monitored. in such case,
 * we should sort peers in descending order
 * of their loads for prioritization. This will help us more radio resource efficiency.
 */
struct tdls_peer {
	u8 mac_addr[ETH_ALEN];
	enum tdls_peer_state state;
	u32 tdls_weight;
	struct tdls_tx_traffic tx_packets[SLSI_TDLS_TX_AC];
	struct delayed_work tdls_peer_ind_timeout_work;
	struct delayed_work tdls_peer_blocked_work;
	struct net_device *dev;
	struct tdls_manager *manager;
	struct hlist_node hlist;
	u8 no_traffic_count;
	struct sk_buff *ooo_blockack_ind_skb;
};

/**
 * struct state_transition_request - Structure for TDLS state transition requests
 * @list: list_head for request queue
 * @next_state: The state to which the peer should transition
 * @peer: Pointer to the tdls_peer structure for the STA
 * @frame: The frame that triggered the state transition request (can be NULL)
 *
 * This structure is used to queue requests to transition a tdls_peer's state.
 * When a frame is received that requires a state transition, a new request is
 * created and added to the queue. The tdls_manager will process the requests
 * in order, and when it is ready to transition a peer's state, it will remove
 * the request from the queue.
 */

struct state_transition_request {
	struct list_head list;
	enum tdls_peer_state next_state;
	struct tdls_peer *peer;
	struct sk_buff *frame;
};

/**
 * struct sorted_peer_entry - Structure for sorted peer entries
 * @list: list_head for the sorted list
 * @peer: Pointer to the tdls_peer structure for the STA
 *
 * This structure is used to store tdls_peer pointers in a sorted list.
 * The tdls_manager maintains a list of all known tdls_peers, sorted by
 * their tdls_weight. This list is used to determine which peer to send
 * discovery requests to, or which peer to setup a tdls connection with.
 */
struct sorted_peer_entry {
	struct list_head list;
	struct tdls_peer *peer;
};

/**
 * slsi_tdls_manager_event_tx() - Event handler called when a TDLS frame is transmitted
 *
 * @sdev: Instance of sdev. This argument cannot be null.
 * @dev: Instance of netdev.
 * @skb: sk buffer
 * @ac: Access class
 *
 * This function assumes the MAC header is set.
 * The tdls manager maintains a tdls peer list for each peer station.
 * Requires __netif_tx_lock spinlock to be held before calling
 *
 * Context: Process with BHs disabled or BH.
 * Return: void
 */
void slsi_tdls_manager_event_tx(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb, u8 ac);

 /**
  * slsi_tdls_manager_on_vif_activated() - Activate TDLS manager
  *
  * @sdev: Instance of sdev. This argument cannot be null.
  * @dev: Instance of ndev.
  * @ndev_vif: a vif of net_device
  *
  * It is called at the end of slsi_vif_activated before enabling activated flag.
  * We can allocate per vif data in this function.
  * We can access the priv data when ndev_vif->activated is true.
  * Requires __netif_tx_lock spinlock then vif_mutex to be held before calling
  *
  * Context: Process context.
  * Return: void
  */
int slsi_tdls_manager_on_vif_activated(struct slsi_dev *sdev, struct net_device *dev, struct netdev_vif *ndev_vif);

/**
 * slsi_tdls_manager_on_vif_deactivated() - Deactivate TDLS manager
 *
 * @sdev: Instance of sdev. This argument cannot be null.
 * @dev: Instance of netdev.
 * @ndev_vif: a vif of net_device
 *
 * This function is called at the end of slsi_vif_deactivated.
 * It frees the resources allocated in slsi_tdls_manager_on_vif_activated.
 * At this stage, ndev_vif->activated is false.
 * Requires start_stop_mutex first then vif_mutex to be held before calling
 *
 * Context: Process context.
 * Return: void
 */
void slsi_tdls_manager_on_vif_deactivated(struct slsi_dev *sdev, struct net_device *dev, struct netdev_vif *ndev_vif);

/**
 * slsi_tdls_manager_event_discovered() - Event handler called when TDLS peer has been discovered
 *
 * @sdev: Instance of sdev. This argument cannot be null.
 * @dev: Instance of netdev.
 * @skb: sk buffer
 *
 * This function is an event handler called when a tdls peer has been discovered.
 * It requests SLSI_TDLS_PEER_CANDIDATE_SETUP to set up a tdls link with the discovered peer.
 * Requires the vif_mutex to be held before calling
 *
 * Context: Process context.
 * Return: void
 */
void slsi_tdls_manager_event_discovered(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb);

/**
 * slsi_tdls_manager_event_connected() - Event handler called when TDLS link has been connected
 *
 * @sdev: Instance of sdev. This argument cannot be null.
 * @dev: Instance of netdev.
 * @skb: sk buffer
 *
 * This function is an event handler called when a tdls link has been connected.
 * It performs necessary operations like adding the peer to the list.
 * slsi_peer_add should be called in this function.
 * We should NOT free skb.
 * Requires rtnl_lock first then vif_mutex to be held before calling
 *
 * Context: Process context.
 * Return: void
 */
void slsi_tdls_manager_event_connected(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb);

/**
 * slsi_tdls_manager_event_disconnected() - Event handler called when TDLS link has been disconnected
 *
 * @sdev: Instance of sdev. This argument cannot be null.
 * @dev: Instance of netdev.
 * @skb: sk buffer
 *
 * We should NOT free skb.
 * This function is an event handler called when a tdls link has been disconnected.
 * It performs necessary cleanup operations like removing the peer from the list.
 * Requires the vif_mutex to be held before calling
 *
 * Context: Process context.
 * Return: void
 */
void slsi_tdls_manager_event_disconnected(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb);

/**
 * slsi_tdls_manager_oper() - Driver callback for tdls_oper in cfg80211_ops.
 *
 * @wiphy: Instance of wiphy.
 * @dev: Instance of netdev.
 * @peer: tdls peer address
 * @oper: tdls operations. there are three operations
 * NL80211_TDLS_DISCOVERY_REQ, NL80211_TDLS_SETUP and NL80211_TDLS_TEARDOWN
 *
 * This function is a driver callback function for tdls_oper in cfg80211_ops.
 * Depending on the @oper value, it performs the corresponding tdls operation.
 *
 * The function has the following steps:
 *  1. For NL80211_TDLS_DISCOVERY_REQ operation, it sends a tdls discovery request to the specified @peer.
 *  2. For NL80211_TDLS_SETUP operation, it sets up a tdls link with the specified @peer.
 *  3. For NL80211_TDLS_TEARDOWN operation, it tears down the tdls link with the specified @peer.
 *
 * Context: Process context.
 * Return: 0 - OK -EINVAL - invalid argument -ENOMEM - out of memory -EOPNOTSUPP - not supported
 */
int slsi_tdls_manager_oper(struct wiphy *wiphy, struct net_device *dev, const u8 *peer,
			   enum nl80211_tdls_operation oper);

/**
 * slsi_tdls_manager_address_changed() - Get updated gateway MAC from the iptable
 *
 * @dev: Instance of netdev.
 *
 * This function is called to get gateway mac address from the neighbour iptable
 * Then store it to tdls_dgw_macaddr to ignore when the peer mac is same as it.
 *
 * Context: Process context.
 * Return: void
 */
void slsi_tdls_manager_address_changed(struct net_device *dev);

/**
 * slsi_tdls_manager_blockack_ind - Handle TDLS blockAck message
 * @sdev: Instance of sdev. This argument cannot be null.
 * @dev: Instance of netdev.
 * @skb: Data packet sk buffer
 * @peer_mac: MAC address of the peer
 *
 * This function is used when blockAck is processed in the tdls manager context.
 * It searches for the TDLS peer associated with the given @peer_mac
 * address and processes the blockAck message for that peer.
 *
 * If the peer is not found, an error message is logged and the function returns.
 * Otherwise, the blockAck message is added to the state transition queue.
 *
 * Context: Process with BHs disabled or BH.
 * Return: None
 */
void slsi_tdls_manager_blockack_ind(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb, u8 *peer_mac);
#endif

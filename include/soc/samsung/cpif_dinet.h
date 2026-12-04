/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (C) 2024 Samsung Electronics.
 *
 */

#ifndef __CPIF_DINET_H__
#define __CPIF_DINET_H__

#include <net/ip.h>
#include <net/ipv6.h>
#include <net/tcp.h>
#include <net/udp.h>
#include <net/checksum.h>
#include <linux/inet.h>
#include <linux/types.h>
#include <linux/hashtable.h>
#include <linux/jhash.h>
#include <net/neighbour.h>

#include <net/netfilter/nf_conntrack.h>
#include <net/netfilter/nf_conntrack_core.h>
#include <linux/slab.h>
#include <linux/ktime.h>
#include <linux/inetdevice.h>

#define DINET_LOCAL		1

#define DINET_TXQ_LEN		100000
#define MAX_TUPLE_BIT		12
#define RESERVED_PORT_BASE	SZ_32K
#define PORT_TABLE_SZ		SZ_1K
#define DINET_TCP_TIMEOUT	900		// 900 SEC
#define DINET_UDP_TIMEOUT	120		// 120 SEC
#define IF_LEN		64
#define MAX_PRFIX_CNT 10

struct upstreamInfo {
	char iface[IF_LEN];
	char v4Addr[16];
	char v4Gw[16];
	char v6Gws[4][40];
	int numV6Gws;
};

struct downstreamInfo {
	char iface[IF_LEN];
	char v4Addr[16];
	int v4Mask;
};

struct forward_stats {
        char iface[IF_LEN];
        u64 data_limit;
        u64 rx_bytes;
        u64 tx_bytes;
        u64 rx_diff;
        u64 tx_diff;
} __packed;

struct forward_limit {
        char iface[IF_LEN];
        u64 data_warning;
        u64 data_limit;
} __packed;

struct dinet_hal_stats {
        char iface[IF_LEN];
        u64 data_warning;
        u64 data_limit;
        u64 rx_bytes;
        u64 tx_bytes;
        u64 rx_diff;
        u64 tx_diff;
	u32 pass_cnt;
	u32 fail_cnt;
	u32 drop_cnt;
};



/* IOCTL */
#define OFFLOAD_IOC_MAGIC	('D')

#define OFFLOAD_IOCTL_INIT_OFFLOAD		_IO(OFFLOAD_IOC_MAGIC, 0x00)
#define OFFLOAD_IOCTL_STOP_OFFLOAD		_IO(OFFLOAD_IOC_MAGIC, 0x01)
#define OFFLOAD_IOCTL_SET_LOCAL_PRFIX		_IOW(OFFLOAD_IOC_MAGIC, 0x02, struct local_prefixes)
#define OFFLOAD_IOCTL_GET_FORWD_STATS		_IOWR(OFFLOAD_IOC_MAGIC, 0x03, struct forward_stats)
#define OFFLOAD_IOCTL_SET_DATA_WARNING_AND_LIMIT _IOW(OFFLOAD_IOC_MAGIC, 0x04, struct forward_limit)
#define OFFLOAD_IOCTL_SET_UPSTRM_PARAM		_IOW(OFFLOAD_IOC_MAGIC, 0x05, struct upstreamInfo)
#define OFFLOAD_IOCTL_ADD_DOWNSTREAM		_IOWR(OFFLOAD_IOC_MAGIC, 0x06, struct downstreamInfo)

struct dinet_ip {
	union {
		__be32 addr;
		__be32 v6_addr[4];
	};
};

struct dinet_tuple_key {
	__be16 source;
	__be16 dest;

	struct dinet_ip src;
	struct dinet_ip dst;

	u8 protocol;
}__packed;

struct dinet_tuple {
	struct dinet_tuple_key tup_key;
	u8 is_tether:1, snat:1, ip_version:3, reserved:3;

	// NAT global address
	struct dinet_ip bind_addr;
	__be16 bind_port;

	ktime_t ts;
	struct dinet_tuple *pair;
	struct hlist_node node;
};

struct local_prefixes {
    unsigned int ipv4_prefix_count;
    unsigned int ipv6_prefix_count;
    char ipv4_addr[MAX_PRFIX_CNT][40];
    char ipv6_addr[MAX_PRFIX_CNT][40];
    int ipv4_prefix[MAX_PRFIX_CNT];
    int ipv6_prefix[MAX_PRFIX_CNT];
};

enum offload_event_num {
        OFFLOAD_STARTED                 = 1,
        OFFLOAD_STOPPED_ERROR           = 2,
        OFFLOAD_STOPPED_UNSUPPORTED     = 3,
        OFFLOAD_SUPPORT_AVAILABLE       = 4,
        OFFLOAD_STOPPED_LIMIT_REACHED   = 5,
        OFFLOAD_WARNING_REACHED         = 6,
};

struct offload_event {
        int32_t event_num;
} __packed;

struct offload_event_item {
        struct list_head list;
        enum offload_event_num event_num;
};

struct dinet_ctrl {
	struct device *dev;
	struct net_device *dummy_net;

	struct net_device *usb_dev;
	struct net_device *rmnet_dev;

        char rmnet_name[IF_LEN];
        char usb_name[IF_LEN];

	__be32 rmnet_v4_addr;

	struct neighbour *neigh_user;
	struct local_prefixes local_data;
	struct dinet_hal_stats stats;
	unsigned char ha[MAX_ADDR_LEN];
	unsigned char dev_addr[MAX_ADDR_LEN];

	spinlock_t nat_lock;
	spinlock_t stats_lock;

	DECLARE_HASHTABLE(dinet_tuple_htable, MAX_TUPLE_BIT);
	bool tcp_port_table[PORT_TABLE_SZ];
	bool udp_port_table[PORT_TABLE_SZ];

	bool tether_active;
	bool ipv6_only;
	bool warning_flag;
	enum offload_event_num last_event_num;
	wait_queue_head_t wq;
        struct list_head event_q;

};


static inline __be16 get_unique_port(bool *port_table, __be16 orig)
{
	int attempt;
	int orig_idx;
	__be16 new_port;

	orig_idx = ntohs(orig);
	if (orig_idx >= RESERVED_PORT_BASE && orig_idx < RESERVED_PORT_BASE + PORT_TABLE_SZ) {
		orig_idx = orig_idx % PORT_TABLE_SZ;
		if (!port_table[orig_idx]) {
			port_table[orig_idx] = true;
			return orig;
		}
	}
	// Search unused port
	new_port = get_random_u16() % PORT_TABLE_SZ;

	for (attempt = 0; attempt < PORT_TABLE_SZ; attempt++) {
		if (port_table[new_port]) {
			new_port  = (new_port == PORT_TABLE_SZ - 1) ? 0 : new_port + 1;
			continue;
		}
		port_table[new_port] = true;
		break;
	}

	if (attempt == PORT_TABLE_SZ)
		return 0;

	new_port = htons(new_port + RESERVED_PORT_BASE);
	return new_port;
}

static inline __be32 get_v4addr_from_dev(struct net_device *dev)
{
	struct in_device *in_dev;
	struct in_ifaddr *ifa;
	__be32 v4addr = 0;

	if (!dev)
		return 0;

	in_dev = in_dev_get(dev);
	if (!in_dev)
		return 0;

	for (ifa = in_dev->ifa_list; ifa != NULL; ifa = ifa->ifa_next) {
		if (ifa->ifa_label == dev->name) {
			v4addr = ifa->ifa_address;
		}
	}

	in_dev_put(in_dev);

	return v4addr;
}

#if IS_ENABLED(CONFIG_CPIF_DINET)
extern int dinet_ctrl_init(void);
extern void dinet_ctrl_delete(void);
extern int dinet_check_nat_table(struct sk_buff *skb, bool snat);
extern int dinet_route(struct sk_buff *skb, bool snat);
extern struct dinet_tuple *alloc_new_tuple(struct dinet_tuple_key tup_key, u8 version);
extern void delete_dinet_tuple(struct dinet_tuple *tup);
extern struct dinet_tuple *get_tuple_from_htable(struct dinet_tuple_key key);
extern struct dinet_ctrl *get_dinet_ctrl(void);
extern void set_dinet_ctrl_net(struct net_device *dummy_net);
extern void dinet_ctrl_deinit(void);
extern void dinet_set_neigh_user(struct dinet_ctrl* dinet_ctl);
#endif

#if 0
static inline int dinet_ctrl_init(void) { return 0; }
static inline void dinet_ctrl_delete(void) { return; }
static inline int dinet_check_nat_table(struct sk_buff *skb, bool snat) { return 0; }
static inline int dinet_route(struct sk_buff *skb, bool snat) { return 0; }
static inline struct dinet_tuple *alloc_new_tuple(struct dinet_tuple_key tup_key, u8 version) { return NULL; }
static inline void delete_dinet_tuple(struct dinet_tuple *tup) { return; }
static inline struct dinet_tuple *get_tuple_from_htable(struct dinet_tuple_key key) { return NULL; }
static inline struct dinet_ctrl *get_dinet_ctrl(void) { return NULL; }
static inline void set_dinet_ctrl_net(struct net_device *dummy_net) { return; }
static inline void dinet_ctrl_deinit(void) { return ; }
static inline void dinet_set_neigh_user(struct dinet_ctrl* dinet_ctl) { return; }
#endif

#endif /* __CPIF_DINET_H__ */

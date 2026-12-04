// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2024 Samsung Electronics.
 *
 */

#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/cdev.h>
#include <linux/fs.h>
#include <linux/device.h>
#include <linux/in.h>
#include <linux/etherdevice.h>
#include <net/if_inet6.h>

#include "modem_utils.h"
#include <soc/samsung/cpif_dinet.h>
#if IS_ENABLED(CONFIG_CPIF_DINET)
#define DEVICE_NAME "dinet"

static dev_t dev_number;
static struct cdev cpif_dinet_cdev;
static struct class *cpif_dinet_class;

static struct dinet_ctrl *_dinet_ctl;

void dinet_print_tuple(void)
{
	int bkt;
	struct dinet_tuple *data;
	unsigned long flags;

	mif_info("start\n");

	if(hash_empty(_dinet_ctl->dinet_tuple_htable)) {
		mif_info("empty hash table\n");
		return;
	}

	spin_lock_irqsave(&_dinet_ctl->nat_lock, flags);
	hash_for_each(_dinet_ctl->dinet_tuple_htable, bkt, data, node) {
		if (data->ip_version == 4) {
			mif_info("ipv4: src IP: %pI4, src port: %d, dest IP: %pI4, dest port: %d\n",
			&(data->tup_key.src.addr), ntohs(data->tup_key.source), &(data->tup_key.dst.addr), ntohs(data->tup_key.dest));
		} else if (data->ip_version == 6) {
			mif_info("ipv6: src IP: %pI6, src port: %d, dest IP: %pI6, dest port: %d\n",
			data->tup_key.src.v6_addr, ntohs(data->tup_key.source), data->tup_key.dst.v6_addr, ntohs(data->tup_key.dest));
		}
	}
	spin_unlock_irqrestore(&_dinet_ctl->nat_lock, flags);
}

static void inline do_nat_v4_checksum(struct sk_buff *skb, struct iphdr *iph, void *hdr,
					bool snat, struct dinet_tuple *tup)
{
	__be32 new_ip;
	__be32 *ip_ptr;
	__be16 new_port;
	__be16 *port_ptr = NULL;
	__be16 *check;
	struct tcphdr *th;
	struct udphdr *uh;

	new_ip = tup->bind_addr.addr;
	new_port = tup->bind_port;

	if (snat)
		ip_ptr = &iph->saddr;
	else
		ip_ptr = &iph->daddr;

	if (iph->protocol == IPPROTO_TCP) {
		th = (struct tcphdr *) hdr;
		check = &th->check;
		port_ptr = snat ? &th->source : &th->dest;
	} else {
		uh = (struct udphdr *) hdr;
		check = &uh->check;
		port_ptr = snat ? &uh->source : &uh->dest;
	}

	if (!(iph->protocol == IPPROTO_UDP && *check == 0)) {
		inet_proto_csum_replace4(check, skb, *ip_ptr, new_ip, true);
		inet_proto_csum_replace2(check, skb, *port_ptr, new_port, false);
	}
	csum_replace4(&iph->check, *ip_ptr, new_ip);
	*ip_ptr = new_ip;
	*port_ptr = new_port;
}

struct dinet_tuple_key get_key_from_packet(u8 version, void *l3hdr, void *l4hdr, u8 l4proto)
{
	struct dinet_tuple_key key = { 0 };
	struct iphdr *iph;
	struct ipv6hdr *ipv6h;

	switch (l4proto) {
	case IPPROTO_TCP:
		memcpy(&key, (struct tcphdr *)l4hdr, sizeof(u32));
		break;
	case IPPROTO_UDP:
		memcpy(&key, (struct udphdr *)l4hdr, sizeof(u32));
		break;
	}

	switch (version) {
	case 4:
		iph = (struct iphdr *)l3hdr;
		key.src.addr = iph->saddr;
		key.dst.addr = iph->daddr;
		break;

	case 6:
		ipv6h = (struct ipv6hdr *)l3hdr;
		memcpy(&key.src.v6_addr, &ipv6h->saddr, sizeof(u32) * 4);
		memcpy(&key.dst.v6_addr, &ipv6h->daddr, sizeof(u32) * 4);

		break;
	}

	key.protocol = l4proto;
	return key;

}

void delete_dinet_tuple(struct dinet_tuple *tup)
{
	u16 port_idx = 0;

	if (unlikely(!tup)) {
		mif_err_limited("cannot remove NULL dinet tuple\n");
		return;
	}

	if (tup->snat && tup->ip_version == 4)
		port_idx = ntohs(tup->bind_port);

	if (port_idx >= RESERVED_PORT_BASE && port_idx < RESERVED_PORT_BASE + PORT_TABLE_SZ) {
		port_idx -= RESERVED_PORT_BASE;
		if (tup->tup_key.protocol == IPPROTO_TCP)
			_dinet_ctl->tcp_port_table[port_idx] = false;
		else
			_dinet_ctl->udp_port_table[port_idx] = false;
	}

	hash_del(&tup->node);
	devm_kfree(_dinet_ctl->dev, tup);
}
EXPORT_SYMBOL(delete_dinet_tuple);

void remove_old_tuple(void)
{
	int bkt;
	struct dinet_tuple *data = NULL;
	struct hlist_node *tmp_node;
	u64 diff;
	ktime_t curr = ktime_get();
	unsigned long flags;

	spin_lock_irqsave(&_dinet_ctl->nat_lock, flags);
	hash_for_each_safe(_dinet_ctl->dinet_tuple_htable, bkt, tmp_node, data, node) {
		// DiNET not tracking local tuple once get nf_conntrack
		if (!data->is_tether)
			continue;

		diff = ktime_ms_delta(curr, data->ts) / 1000;
		if ((data->tup_key.protocol == IPPROTO_TCP
			&& diff > DINET_TCP_TIMEOUT) || diff > DINET_UDP_TIMEOUT)
			delete_dinet_tuple(data);
	}
	spin_unlock_irqrestore(&_dinet_ctl->nat_lock, flags);
}

struct dinet_tuple *get_tuple_from_htable(struct dinet_tuple_key key)
{
	struct dinet_tuple *tup = NULL;

	hash_for_each_possible(_dinet_ctl->dinet_tuple_htable, tup, node, jhash(&key, sizeof(struct dinet_tuple_key), 0)) {
		if (!memcmp(&tup->tup_key, &key, sizeof(struct dinet_tuple_key)))
			return tup;
	}

	return tup;
}
EXPORT_SYMBOL(get_tuple_from_htable);

bool dinet_is_ip_in_prefix(struct iphdr *iph) {
	__be32 prefix_addr;
	int prefix;
	unsigned int cnt =  _dinet_ctl->local_data.ipv4_prefix_count;

	if (!cnt)
		return false;

	for (int i = 0; i < cnt; i++) {
		prefix = _dinet_ctl->local_data.ipv4_prefix[i];

		if (prefix < 0 || prefix > 32) {
			mif_err("Invalid prefix length\n");
			return false;
		}

		if (!in4_pton(_dinet_ctl->local_data.ipv4_addr[i], -1, (u8 *)&prefix_addr, -1, NULL)) {
			mif_err("Invalid IPv4 address format\n");
			return false;
		}

		__be32 mask = htonl(~((1 << (32 - prefix)) - 1));

		if ((iph->daddr & mask) == (prefix_addr & mask))
			return true;
	}

	return false;
}

bool dinet_is_ipv6_in_prefix(struct in6_addr *daddr) {
	struct in6_addr prefix_addr;
	int prefix;
	unsigned int cnt = _dinet_ctl->local_data.ipv6_prefix_count;

	if (!cnt)
		return false;

	for (int i = 0; i < cnt; i++) {
		prefix = _dinet_ctl->local_data.ipv6_prefix[i];

		if (!in6_pton(_dinet_ctl->local_data.ipv6_addr[i], -1, (u8 *)&prefix_addr, -1, NULL))
			return false;

		if (prefix < 0 || prefix > 128)
			return false;

		for (int i = 0; i < 16; i++) {
			int bits = (i < (prefix / 8)) ? 8 : (i == (prefix / 8)) ? (prefix % 8) : 0;
			u8 mask = (bits == 8) ? 0xFF : (bits == 0) ? 0x00 : (0xFF << (8 - bits));
			if ((daddr->s6_addr[i] & mask) != (prefix_addr.s6_addr[i] & mask))
				break;

			if (i == 15)
				return true;
		}
	}

	return false;
}


/* Suppose add new tuples to hash table only TX scenario & Tethering On */
static inline struct dinet_tuple *__alloc_new_tuple(struct dinet_tuple_key key, u8 version)
{
	struct dinet_tuple *tup, *inv_tup;
	__be16 new_port;
	size_t addr_len = version == 4 ? 4 : 16;
	struct dinet_ip rmnet_addr;
	bool is_tether;
	unsigned long flags;

	if (version == 4) {
		rmnet_addr.addr = _dinet_ctl->rmnet_v4_addr;
		is_tether = !!memcmp(&rmnet_addr, &key.src, addr_len);
	} else
		is_tether = !dinet_is_ipv6_in_prefix((struct in6_addr *) &key.dst);

	tup = devm_kzalloc(_dinet_ctl->dev, sizeof(struct dinet_tuple), GFP_KERNEL);
	if (!tup) {
		mif_err_limited("dinet: No memory to allocate new tuple\n");
		return NULL;
	}

	inv_tup = devm_kzalloc(_dinet_ctl->dev, sizeof(struct dinet_tuple), GFP_KERNEL);
	if (!inv_tup) {
		devm_kfree(_dinet_ctl->dev, tup);
		mif_err_limited("dinet: No memory to allocate new tuple\n");
		return NULL;
	}

	/* Set basic info */
	tup->tup_key = key;

	inv_tup->tup_key.src = key.dst;
	inv_tup->tup_key.protocol = key.protocol;
	if (version == 4) {
		tup->bind_addr = rmnet_addr;
		inv_tup->bind_addr = key.src;
		inv_tup->bind_port = key.source;
		if (is_tether)
			inv_tup->tup_key.dst = rmnet_addr;
		else
			inv_tup->tup_key.dst = key.src;
	} else {
		inv_tup->tup_key.dst = key.src;
	}

	tup->snat = true;
	inv_tup->snat = false;
	tup->is_tether = is_tether;
	inv_tup->is_tether = is_tether;

	tup->ip_version = version;
	inv_tup->ip_version = version;
	// Get Unique port, try equal port first
	new_port = key.source;

	if (version == 4) {
		remove_old_tuple();
		new_port = get_unique_port(key.protocol == IPPROTO_TCP ? _dinet_ctl->tcp_port_table
						: _dinet_ctl->udp_port_table, new_port);
	}

	if (!new_port) {
		mif_err_limited("dinet: cannot found unique port IPv%d\n", version);
		devm_kfree(_dinet_ctl->dev, tup);
		devm_kfree(_dinet_ctl->dev, inv_tup);
		return NULL;
	}

	tup->bind_port = new_port;
	inv_tup->tup_key.source = key.dest;
	inv_tup->tup_key.dest = new_port;

	tup->pair = inv_tup;
	inv_tup->pair = tup;
	tup->ts = ktime_get();
	inv_tup->ts = tup->ts;

	// Add to hash table

	spin_lock_irqsave(&_dinet_ctl->nat_lock, flags);
	hash_add(_dinet_ctl->dinet_tuple_htable, &tup->node, jhash(&tup->tup_key, sizeof(struct dinet_tuple_key), 0));
	hash_add(_dinet_ctl->dinet_tuple_htable, &inv_tup->node, jhash(&inv_tup->tup_key, sizeof(struct dinet_tuple_key), 0));
	spin_unlock_irqrestore(&_dinet_ctl->nat_lock, flags);

	return tup;
}

struct dinet_tuple *alloc_new_tuple(struct dinet_tuple_key key, u8 version)
{
	if (unlikely(!_dinet_ctl->tether_active)) {
		mif_err_limited("DiNET not activated\n");
		return NULL;
	}
	return __alloc_new_tuple(key, version);
}
EXPORT_SYMBOL(alloc_new_tuple);

void find_neigh_user(struct neighbour *neigh, void *arg)
{
	if (neigh->dev != _dinet_ctl->usb_dev)
		return;

	if (is_zero_ether_addr(neigh->ha) || is_broadcast_ether_addr(neigh->ha)) {
		mif_err_limited("dinet: MAC address not resolved yet, triggering ARP request\n");
		neigh_event_send(neigh, NULL);
	} else {
		mif_info("dinet: usb dev ha: %pM\n", neigh->ha);
		_dinet_ctl->neigh_user = neigh;
		ether_addr_copy(_dinet_ctl->ha, neigh->ha);
		return;
	}
}

// Set neigh_user before exec perftest
void dinet_set_neigh_user(struct dinet_ctrl *dinet_ctl)
{
	struct neigh_table *arp_table = &arp_tbl;

	if (!dinet_ctl)
		return;
	else if (dinet_ctl->neigh_user)
		return;

	neigh_for_each(arp_table, find_neigh_user, NULL);
}
EXPORT_SYMBOL(dinet_set_neigh_user);

int dinet_check_nat_table(struct sk_buff *skb, bool snat)
{
	struct iphdr *iph = NULL;
	struct ipv6hdr *ipv6h = NULL;
	struct tcphdr *th = NULL;
	struct udphdr *uh = NULL;
	void *l3hdr = NULL;
	void *l4hdr = NULL;
	u16 dest_port;
	u8 l4proto;
	struct dinet_tuple *tup;
	struct dinet_tuple_key tup_key;

	if (!_dinet_ctl->tether_active)
		return -EINVAL;

	if (unlikely(!skb)) {
		mif_err("skb null\n");
		return -EINVAL;
	}

	iph = (struct iphdr *)skb->data;
	if (unlikely(!iph)) {
		mif_err("IP header is null\n");
		return -EINVAL;
	}

	switch (iph->version) {
	case 4:
		// Pass clat scenario
		if (_dinet_ctl->ipv6_only)
			return DINET_LOCAL;

		// Fast path of local packet
		if (snat && dinet_is_ip_in_prefix(iph))
			return DINET_LOCAL;

		l3hdr = (void *)iph;
		l4hdr = (void *)((unsigned char *)iph + iph->ihl * 4);
		l4proto = iph->protocol;

		if (l4proto == IPPROTO_TCP) {
			th = (struct tcphdr *) l4hdr;
			dest_port = ntohs(th->dest);

			/* check FTP packet */
			if (snat && (dest_port == 21 || dest_port == 20))
				return DINET_LOCAL;
		} else if (l4proto == IPPROTO_UDP) {
			uh = (struct udphdr *) l4hdr;
			dest_port = ntohs(uh->dest);

			/* check DHCP packet */
			if (iph->saddr == htonl(INADDR_ANY) && iph->daddr == htonl(INADDR_BROADCAST) && uh->source == htons(68) && uh->dest == htons(67))
				return DINET_LOCAL;
		} else {
			mif_err_limited("ipv4: no support trans protocol: %u\n", iph->protocol);
			return -EINVAL;
		}
		if (!snat && (dest_port < RESERVED_PORT_BASE || dest_port >= RESERVED_PORT_BASE + PORT_TABLE_SZ))
			return DINET_LOCAL;

		break;
	case 6:
		ipv6h = (struct ipv6hdr *) iph;

		// Fast path of local packet
		if (snat && dinet_is_ipv6_in_prefix(&ipv6h->daddr))
			return DINET_LOCAL;

		if (!snat && dinet_is_ipv6_in_prefix(&ipv6h->saddr))
			return DINET_LOCAL;

		l3hdr = (void *)ipv6h;
		l4hdr = (void *)((unsigned char *)ipv6h + sizeof(struct ipv6hdr));
		l4proto = ipv6h->nexthdr;

		if (l4proto == IPPROTO_TCP) {
			th = (struct tcphdr *) l4hdr;
		} else if (l4proto == IPPROTO_UDP) {
			uh = (struct udphdr *) l4hdr;
			/* check DHCP packet */
			if (uh->source == htons(547) || uh->dest == htons(546))
				return DINET_LOCAL;
		} else {
			mif_err_limited("ipv6: no support trans protocol: %u\n", ipv6h->nexthdr);
			return -EINVAL;
		}
		break;
	default:
		mif_err_limited("no support ip protocol: 0x%08x\n", ntohs(skb->protocol));
		return -EINVAL;
	}

	/* Get 5 tuples from DiNET driver (by hash table) */
	tup_key = get_key_from_packet(iph->version, l3hdr, l4hdr, l4proto);

	tup = get_tuple_from_htable(tup_key);
	if (!tup) {
		/* RX packet not generate new tuple */
		if (!snat)
			return DINET_LOCAL;

		tup = alloc_new_tuple(tup_key, iph->version);
		if (!tup)
			return -ENOMEM;
	}

	if (!tup->is_tether)
		return DINET_LOCAL;

	tup->ts = ktime_get();
	tup->pair->ts = tup->ts;

	//NAT and update checksum
	if (skb->protocol == htons(ETH_P_IP))
		do_nat_v4_checksum(skb, iph, l4hdr, snat, tup);

	return 0;
}
EXPORT_SYMBOL(dinet_check_nat_table);

static inline void dinet_fill_l2header(struct sk_buff *skb)
{
	struct iphdr *iph;
	struct ethhdr *eth;

	iph = (struct iphdr *)(skb->data);
	eth = skb_push(skb, ETH_HLEN);
	skb_reset_mac_header(skb);

	if (iph->version == 4)
		skb->protocol = eth->h_proto = htons(ETH_P_IP);
	else
		skb->protocol = eth->h_proto = htons(ETH_P_IPV6);

	ether_addr_copy(eth->h_source, _dinet_ctl->dev_addr);
	ether_addr_copy(eth->h_dest, _dinet_ctl->ha);
}

static int dinet_hal_set_event(enum offload_event_num event_num)
{
        struct offload_event_item *event_item;
        unsigned long flags;

	mif_info("event_num: %d, last num: %d\n", event_num, _dinet_ctl->last_event_num);

        if (event_num == _dinet_ctl->last_event_num) {
		mif_err("event_num == _dinet_ctl->last_event_num");
                return -EEXIST;
        }

        event_item = kvzalloc(sizeof(struct offload_event_item), GFP_ATOMIC);
        if (!event_item) {
                mif_err("event=%d generation failed\n", event_num);
                return -ENOMEM;
        }

        event_item->event_num = event_num;
        spin_lock_irqsave(&_dinet_ctl->nat_lock, flags);
        list_add_tail(&event_item->list, &_dinet_ctl->event_q);
        spin_unlock_irqrestore(&_dinet_ctl->nat_lock, flags);

        _dinet_ctl->last_event_num = event_num;
        wake_up(&_dinet_ctl->wq);

        return 0;
}

bool dinet_set_data_limit(struct forward_limit *limit) {
	unsigned long flags;

	spin_lock_irqsave(&_dinet_ctl->stats_lock, flags);
	_dinet_ctl->stats.data_warning = limit->data_warning;
	_dinet_ctl->stats.data_limit = limit->data_limit;

        spin_unlock_irqrestore(&_dinet_ctl->stats_lock, flags);

        return true;
}

static bool dinet_hal_check_data_warning_reached(void)
{
        unsigned long flags;
        bool ret = false;

	if (!_dinet_ctl->stats.data_warning) {
		mif_err("!_dinet_ctl->stats.data_warning\n");
		return ret;
	}

	if (_dinet_ctl->warning_flag)
		return ret;

        spin_lock_irqsave(&_dinet_ctl->stats_lock, flags);
        if ((_dinet_ctl->stats.rx_bytes + _dinet_ctl->stats.tx_bytes) >= _dinet_ctl->stats.data_warning) {
                _dinet_ctl->warning_flag = true;
                ret = true;
        }
        spin_unlock_irqrestore(&_dinet_ctl->stats_lock, flags);

        return ret;
}

static bool dinet_hal_check_data_limit_reached(void)
{
        unsigned long flags;
        bool ret = false;

	if (!_dinet_ctl->stats.data_limit) {
		mif_err("!_dinet_ctl->stats.data_limit\n");
		return ret;
	}

        spin_lock_irqsave(&_dinet_ctl->stats_lock, flags);
        if ((_dinet_ctl->stats.rx_bytes + _dinet_ctl->stats.tx_bytes) >= _dinet_ctl->stats.data_limit)
                ret = true;
        spin_unlock_irqrestore(&_dinet_ctl->stats_lock, flags);

        return ret;
}

void dinet_hal_add_data_bytes(u64 rx_bytes, u64 tx_bytes)
{
        unsigned long flags;

        spin_lock_irqsave(&_dinet_ctl->nat_lock, flags);
        _dinet_ctl->stats.rx_bytes += rx_bytes;
        _dinet_ctl->stats.tx_bytes += tx_bytes;
        _dinet_ctl->stats.rx_diff += rx_bytes;
        _dinet_ctl->stats.tx_diff += tx_bytes;
	_dinet_ctl->stats.pass_cnt++;
        spin_unlock_irqrestore(&_dinet_ctl->nat_lock, flags);

       if (dinet_hal_check_data_warning_reached())
                dinet_hal_set_event(OFFLOAD_WARNING_REACHED);

        if (dinet_hal_check_data_limit_reached())
                dinet_hal_set_event(OFFLOAD_STOPPED_LIMIT_REACHED);

}

static bool dit_hal_get_forwarded_stats(struct forward_stats *stats)
{
        unsigned long flags;
        bool ret = false;

        spin_lock_irqsave(&_dinet_ctl->stats_lock, flags);
        stats->rx_bytes = _dinet_ctl->stats.rx_bytes;
        stats->tx_bytes = _dinet_ctl->stats.tx_bytes;
        stats->rx_diff = _dinet_ctl->stats.rx_diff;
        stats->tx_diff = _dinet_ctl->stats.tx_diff;

        ret = true;

        _dinet_ctl->stats.rx_diff = 0;
        _dinet_ctl->stats.tx_diff = 0;
        spin_unlock_irqrestore(&_dinet_ctl->stats_lock, flags);
        return ret;
}

#define MAX_TRY_ARP 100
int dinet_route(struct sk_buff *skb, bool snat) {
	struct net_device *dst_dev;
	struct neigh_table *arp_table = &arp_tbl;
	int try_cnt = 0;
	int ret = 0;

	dst_dev = snat ? _dinet_ctl->rmnet_dev : _dinet_ctl->usb_dev;

	if (!_dinet_ctl->tether_active || !dst_dev) {
		mif_err_limited("cannot find net_device\n");
		return -EINVAL;
	}

	if (unlikely(!skb))
		mif_err("skb null\n");

	skb->dev = dst_dev;
	if (!snat) {
		while (!_dinet_ctl->neigh_user && _dinet_ctl->tether_active
			&& try_cnt++ < MAX_TRY_ARP) {
			mif_err_limited("ARP not initialized\n");
			neigh_for_each(arp_table, find_neigh_user, NULL);
		}
		if (!_dinet_ctl->neigh_user && try_cnt > 0) {
			mif_err_limited("Fail to initialize ARP\n");
			return -EINVAL;
		}

		dinet_hal_add_data_bytes(skb->len, 0);
		dinet_fill_l2header(skb);
	}

	if (snat)
		dinet_hal_add_data_bytes(0, skb->len);

	ret = __dev_queue_xmit(skb, dst_dev);
	switch (ret) {
	case NET_XMIT_SUCCESS:
		break;
	case NET_XMIT_DROP:
		// Already dropped by kernel. skb free should not be duplicated.
		mif_err_limited("ERR! skb dropped by kernel: %d\n", ret);
		_dinet_ctl->stats.drop_cnt++;
		ret = 0;
		break;
	case NET_XMIT_CN:
		// packet released by kernel
		mif_err_limited("qdisc congestion. desc: %s\n", snat ? "rmnet" : "usb");
		ret = 0;
		break;
	default:
		_dinet_ctl->stats.fail_cnt++;
		mif_err("Route to %s is failed, ERR: %d\n", snat ? "rmnet" : "usb", ret);
#ifdef CONFIG_SKB_EXTENSIONS
		if (unlikely(skb->active_extensions != 0 && skb->extensions == NULL)) {
			mif_err("Need to reset active extensions.\n");
			skb->active_extensions = 0;
		}
#endif
		break;
	}
	return ret;
}
EXPORT_SYMBOL(dinet_route);

struct dinet_ctrl *get_dinet_ctrl(void)
{
	return _dinet_ctl;
}
EXPORT_SYMBOL(get_dinet_ctrl);

void set_dinet_ctrl_net(struct net_device *dummy_net)
{
	if (_dinet_ctl)
		_dinet_ctl->dummy_net = dummy_net;
	else
		mif_info("dinet_ctrl not initialized\n");
}
EXPORT_SYMBOL(set_dinet_ctrl_net);

static inline int set_dinet_upstream_ndev(struct net *net)
{
	_dinet_ctl->rmnet_dev = dev_get_by_name(net, _dinet_ctl->rmnet_name);

	if (!_dinet_ctl->rmnet_dev) {
		mif_info("cannot find net_device rmnet\n");
		return -EINVAL;
	}
	dev_put(_dinet_ctl->rmnet_dev);

	return 0;
}

struct nf_ct_iter_data iter_data = {
	.net = &init_net,
	.data = NULL
};

int dinet_get_nf_conntrack(struct nf_conn *ct, void *data) {
	struct dinet_tuple_key dinet_tup_key;
	const struct nf_conntrack_tuple *nf_tuple;
	struct dinet_tuple *new_tup;
	int iph_version;
	u16 port;

	nf_tuple = &ct->tuplehash[IP_CT_DIR_ORIGINAL].tuple;

	if (nf_tuple->src.l3num == NFPROTO_IPV4) {
		iph_version = 4;
		dinet_tup_key.src.addr = nf_tuple->src.u3.ip;
		dinet_tup_key.dst.addr = nf_tuple->dst.u3.ip;
	} else {
		return 0;
	}

	dinet_tup_key.protocol = nf_tuple->dst.protonum;

	if (dinet_tup_key.protocol == IPPROTO_TCP) {
		dinet_tup_key.source = nf_tuple->src.u.tcp.port;
		dinet_tup_key.dest = nf_tuple->dst.u.tcp.port;
	} else if (dinet_tup_key.protocol == IPPROTO_UDP) {
		dinet_tup_key.source = nf_tuple->src.u.udp.port;
		dinet_tup_key.dest = nf_tuple->dst.u.udp.port;
	} else {
		return 0;
	}

	port = ntohs(dinet_tup_key.source);
	if (port >= RESERVED_PORT_BASE && port < RESERVED_PORT_BASE + PORT_TABLE_SZ) {
		port -= RESERVED_PORT_BASE;
		if (dinet_tup_key.protocol == IPPROTO_TCP)
			_dinet_ctl->tcp_port_table[port] = true;
		else
			_dinet_ctl->udp_port_table[port] = true;
	}

	new_tup = alloc_new_tuple(dinet_tup_key, iph_version);
	if(!new_tup)
		mif_err_limited("alloc new tuple fail\n");

	return 0;
}

int dinet_ctrl_init(void)
{
	struct net_device *netdev = _dinet_ctl->dummy_net;
	struct net *net;

	if (_dinet_ctl->tether_active) {
		mif_info("DiNET tethering already activated\n");
		return 0;
	}

	if (!netdev) {
		mif_info("cannot find net_device dummny_net\n");
		return -EINVAL;
	}

	net = dev_net(netdev);

	if (set_dinet_upstream_ndev(net))
		return -EINVAL;

	if (_dinet_ctl->rmnet_v4_addr == 0) {
		_dinet_ctl->rmnet_v4_addr = get_v4addr_from_dev(_dinet_ctl->rmnet_dev);
		_dinet_ctl->ipv6_only = !_dinet_ctl->rmnet_v4_addr ? true : false;
		mif_info("ALERT! Upstream v4 address not allocated. ipv6 only: (%s)\n", _dinet_ctl->ipv6_only ? "true" : "false");
	}

	_dinet_ctl->usb_dev = dev_get_by_name(net, _dinet_ctl->usb_name);
	if (!_dinet_ctl->usb_dev) {
		mif_info("cannot find net_device usb0\n");
		return -EINVAL;
	}
	dev_put(_dinet_ctl->usb_dev);
	ether_addr_copy(_dinet_ctl->dev_addr, _dinet_ctl->usb_dev->dev_addr);

	if (RESERVED_PORT_BASE + PORT_TABLE_SZ < SZ_64K && net->ipv4.sysctl_local_reserved_ports) {
		for (unsigned short port = RESERVED_PORT_BASE; port < RESERVED_PORT_BASE + PORT_TABLE_SZ; port++) {
			set_bit(port, net->ipv4.sysctl_local_reserved_ports);
		}
	} else {
		mif_info("cannot reserve port\n");
		return -EINVAL;
	}

	_dinet_ctl->tether_active = true;
	_dinet_ctl->warning_flag = false;

	_dinet_ctl->stats.data_warning = 0;
	_dinet_ctl->stats.data_limit = 0;

	nf_ct_iterate_cleanup_net(dinet_get_nf_conntrack, &iter_data);

	mif_info("dinet_ctrl_init complete\n");
	return 0;
}
EXPORT_SYMBOL(dinet_ctrl_init);

void dinet_ctrl_deinit(void)
{
	struct dinet_tuple *data;
	struct hlist_node *tmp_node;
	int bkt;
	unsigned long flags;

	spin_lock_irqsave(&_dinet_ctl->nat_lock, flags);
	_dinet_ctl->tether_active = false;
	_dinet_ctl->usb_dev = NULL;
	_dinet_ctl->rmnet_dev = NULL;
	_dinet_ctl->neigh_user = NULL;
	_dinet_ctl->rmnet_v4_addr = 0;

	_dinet_ctl->stats.rx_bytes = 0;
	_dinet_ctl->stats.tx_bytes = 0;
	_dinet_ctl->stats.rx_diff = 0;
	_dinet_ctl->stats.tx_diff = 0;

	memset(_dinet_ctl->rmnet_name, 0, IF_LEN);
	memset(_dinet_ctl->usb_name, 0, IF_LEN);

	hash_for_each_safe(_dinet_ctl->dinet_tuple_htable, bkt, tmp_node, data, node) {
		delete_dinet_tuple(data);
	}

	spin_unlock_irqrestore(&_dinet_ctl->nat_lock, flags);

	for (unsigned short port = RESERVED_PORT_BASE; port < RESERVED_PORT_BASE + PORT_TABLE_SZ; port++) {
		clear_bit(port, dev_net(_dinet_ctl->dummy_net)->ipv4.sysctl_local_reserved_ports);
	}

	mif_info("dinet deinitialize complete\n");
}
EXPORT_SYMBOL(dinet_ctrl_deinit);

static ssize_t ctrl_dinet_store(struct device *dev,
                struct device_attribute *attr,
                const char *buf, size_t count)
{
	int val;
	int ret;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return ret;

	if (!val)
		return 0;

	if (!_dinet_ctl->tether_active) {
		mif_info("DiNET tethering not activated\n");
		return count;
	}

	mif_info("Force disable DiNET feature\n");

	dinet_ctrl_deinit();

	return count;
}

static ssize_t status_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	ssize_t count = 0;

	count += scnprintf(&buf[count], PAGE_SIZE - count, "Active: %d\n", _dinet_ctl->tether_active);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "RX / TX bytes: %llu / %llu\n",
				_dinet_ctl->stats.rx_bytes, _dinet_ctl->stats.tx_bytes);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "pass: %u, drop: %u, fail: %d\n",
				_dinet_ctl->stats.pass_cnt, _dinet_ctl->stats.drop_cnt, _dinet_ctl->stats.fail_cnt);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "ipv6 only: %d\n", _dinet_ctl->ipv6_only);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "Upstream: %s\n", _dinet_ctl->rmnet_name);
	count += scnprintf(&buf[count], PAGE_SIZE - count, "Downstream: %s\n", _dinet_ctl->usb_name);

	return count;
}


static DEVICE_ATTR_WO(ctrl_dinet);
static DEVICE_ATTR_RO(status);

static struct attribute *cpif_dinet_attrs[] = {
	&dev_attr_ctrl_dinet.attr,
	&dev_attr_status.attr,
	NULL,
};
ATTRIBUTE_GROUPS(cpif_dinet);

void dinet_ctrl_delete(void)
{
	struct device *dev = _dinet_ctl->dev;

	dinet_ctrl_deinit();

	devm_kfree(dev, _dinet_ctl);
	_dinet_ctl = NULL;
}
EXPORT_SYMBOL(dinet_ctrl_delete);

static inline int dinet_ctrl_create(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct dinet_ctrl *dinet_ctl = NULL;
	int ret = 0;

	_dinet_ctl = devm_kzalloc(dev, sizeof(struct dinet_ctrl), GFP_KERNEL);
	dinet_ctl = _dinet_ctl;

	if (dinet_ctl == NULL) {
		ret = -ENOMEM;
		goto err;
	}

	dinet_ctl->dev = dev;
	memset(dinet_ctl->rmnet_name, 0, IF_LEN);
	memset(dinet_ctl->usb_name, 0, IF_LEN);


	INIT_LIST_HEAD(&dinet_ctl->event_q);
	spin_lock_init(&dinet_ctl->stats_lock);
	hash_init(dinet_ctl->dinet_tuple_htable);
	init_waitqueue_head(&dinet_ctl->wq);

	dinet_ctl->stats.pass_cnt = 0;
	dinet_ctl->stats.fail_cnt = 0;
	dinet_ctl->stats.drop_cnt = 0;

	ret = sysfs_create_groups(&dev->kobj, cpif_dinet_groups);
	if (!ret)
		mif_err("DiNET sysfs create failed!\n");

	mif_info("dinet_ctrl_create complete\n");
	return 0;
err:
	mif_info("dinet_ctrl_create failed: %d\n", ret);
	return ret;
}

static int cpif_dinet_open(struct inode *inode, struct file *file) {
	mif_info("dinet device opened\n");
	return 0;
}

static int cpif_dinet_release(struct inode *inode, struct file *file) {
	mif_info("dinet device closed\n");

	return 0;
}

static unsigned int cpif_dinet_poll(struct file *filp, struct poll_table_struct *wait)
{
        poll_wait(filp, &_dinet_ctl->wq, wait);

        if (!list_empty(&_dinet_ctl->event_q))
                return POLLIN | POLLRDNORM;

        return 0;
}

static ssize_t cpif_dinet_read(struct file *filp, char *buf, size_t count, loff_t *fpos)
{
        struct offload_event event;
        struct offload_event_item *event_item;
        unsigned long flags;

        if (count < sizeof(event)) {
                mif_err("not support small buffer size: %zu\n", count);
                return 0;
        }

        spin_lock_irqsave(&_dinet_ctl->nat_lock, flags);
        if (list_empty(&_dinet_ctl->event_q)) {
                mif_err("no event\n");
                spin_unlock_irqrestore(&_dinet_ctl->nat_lock, flags);
                return 0;
        }

        event_item = list_first_entry(&_dinet_ctl->event_q, struct offload_event_item, list);
        list_del(&event_item->list);
        spin_unlock_irqrestore(&_dinet_ctl->nat_lock, flags);

        event.event_num = event_item->event_num;
        kvfree(event_item);

        if (copy_to_user((void __user *)buf, (void *)&event, sizeof(event))) {
		mif_err("event copy failed");
                return 0;
	}

        mif_info("event=%d\n", event.event_num);

        return sizeof(event);
}

static long cpif_dinet_ioctl(struct file *file, unsigned int cmd, unsigned long arg) {
	int cnt = 0;
	struct forward_stats stats;
	struct forward_limit limit;
	struct downstreamInfo mDownstream;
	struct upstreamInfo mUpstream;
	int ret = 0;
	unsigned long flags;
	__be32 new_v4addr = 0;

	switch (cmd) {
	case OFFLOAD_IOCTL_INIT_OFFLOAD:
		mif_info("OFFLOAD_IOCTL_INIT_OFFLOAD\n");
		dinet_ctrl_init();
		break;

	case OFFLOAD_IOCTL_STOP_OFFLOAD:
		mif_info("OFFLOAD_IOCTL_STOP_OFFLOAD\n");
		if (_dinet_ctl->tether_active)
			dinet_ctrl_deinit();
		break;

	case OFFLOAD_IOCTL_SET_LOCAL_PRFIX:
		mif_info("OFFLOAD_IOCTL_SET_LOCAL_PRFIX\n");

		if (copy_from_user(&_dinet_ctl->local_data, (void __user *)arg, sizeof(struct local_prefixes))) {
			mif_info("OFFLOAD_IOCTL_SET_LOCAL_PRFIX copy_from_user fail\n");
			goto ioctl_fail;
		}

		cnt = _dinet_ctl->local_data.ipv4_prefix_count;
		if (cnt > MAX_PRFIX_CNT) {
			mif_err("Corrupted local prefix received: %d\n", cnt);
			goto ioctl_fail;
		}

		mif_info("IPv4 count: %d\n", cnt);
		for (unsigned int i = 0; i < cnt; i++) {
			mif_info("IPv4 prefix[%u]: %s/%d\n", i, _dinet_ctl->local_data.ipv4_addr[i],
								_dinet_ctl->local_data.ipv4_prefix[i]);
		}

		cnt = _dinet_ctl->local_data.ipv6_prefix_count;
		if (cnt > MAX_PRFIX_CNT) {
			mif_err("Corrupted local prefix received: %d\n", cnt);
			goto ioctl_fail;
		}

		mif_info("IPv6 count: %d\n", cnt);
		for (unsigned int i = 0; i < cnt; i++) {
			mif_info("IPv6 prefix[%u]: %s/%d\n", i, _dinet_ctl->local_data.ipv6_addr[i],
								_dinet_ctl->local_data.ipv6_prefix[i]);
		}

		if (!_dinet_ctl->tether_active)
			dinet_ctrl_init();
		break;

	case OFFLOAD_IOCTL_SET_UPSTRM_PARAM:
		mif_info("OFFLOAD_IOCTL_SET_UPSTRM_PARAM");

		if (copy_from_user(&mUpstream, (struct upstreamInfo __user *)arg, sizeof(mUpstream))) {
		       	mif_err("ioctl set upstream param copy fail\n");
			goto ioctl_fail;
		}

		mUpstream.iface[IF_LEN - 1] = 0;
		mUpstream.v4Addr[sizeof(mUpstream.v4Addr) - 1] = 0;
		mUpstream.v4Gw[sizeof(mUpstream.v4Gw) - 1] = 0;

		mif_info("iface name: %s\n", mUpstream.iface);

		if (strncmp(mUpstream.iface, "rmnet", 5)) {
			mif_err("Not rmnet interface, wrong upstream used\n");
			goto ioctl_fail;
		}

		mif_info("v4Addr: %s\n", mUpstream.v4Addr);
		mif_info("v4Gw: %s\n", mUpstream.v4Gw);

		if (mUpstream.numV6Gws < 4) {
			for (int i = 0; i < mUpstream.numV6Gws; i++) {
				mif_info("v6Gws[%d]: %s\n", i, mUpstream.v6Gws[i]);
			}
		}
		/* If Upstream interface updated when USB tethering is running */
		if (_dinet_ctl->tether_active) {
			mif_info("Upstream info %s: 0x%x -> %s: 0x%x\n", _dinet_ctl->rmnet_name,
				_dinet_ctl->rmnet_v4_addr, mUpstream.iface, in_aton(mUpstream.v4Addr));

			if (strcmp(_dinet_ctl->rmnet_name, mUpstream.iface)) {
				spin_lock_irqsave(&_dinet_ctl->nat_lock, flags);
				memcpy(_dinet_ctl->rmnet_name, mUpstream.iface, IF_LEN);
				ret = set_dinet_upstream_ndev(dev_net(_dinet_ctl->dummy_net));
				spin_unlock_irqrestore(&_dinet_ctl->nat_lock, flags);
			}

			if (ret) {
				mif_err("Update Upstream netdev failed, force deactivate DiNET\n");
				goto ioctl_fail;
			}

			new_v4addr = in_aton(mUpstream.v4Addr);
			if (!new_v4addr)
				new_v4addr = get_v4addr_from_dev(_dinet_ctl->rmnet_dev);

			if (new_v4addr != _dinet_ctl->rmnet_v4_addr) {
				spin_lock_irqsave(&_dinet_ctl->nat_lock, flags);
				_dinet_ctl->rmnet_v4_addr = new_v4addr;
				_dinet_ctl->ipv6_only = _dinet_ctl->rmnet_v4_addr == 0 ? true : false;
				spin_unlock_irqrestore(&_dinet_ctl->nat_lock, flags);
				mif_info("Upstream v4 address updated. ipv6 only: (%s)\n", _dinet_ctl->ipv6_only ? "true" : "false");
			}
		}

		memcpy(_dinet_ctl->rmnet_name, mUpstream.iface, IF_LEN);
		if (_dinet_ctl->rmnet_v4_addr == 0)
			_dinet_ctl->rmnet_v4_addr = in_aton(mUpstream.v4Addr);

		if (!_dinet_ctl->tether_active)
			dinet_ctrl_init();

		break;

	case OFFLOAD_IOCTL_ADD_DOWNSTREAM:
		mif_info("OFFLOAD_IOCTL_ADD_DOWNSTREAM");

		if (copy_from_user(&mDownstream, (struct downstreamInfo __user *)arg, sizeof(mDownstream))) {
			mif_err("ioctl add downstream copy fail\n");
			goto ioctl_fail;
		}

		mDownstream.iface[IF_LEN - 1] = 0;
		mDownstream.v4Addr[sizeof(mUpstream.v4Addr) - 1] = 0;
		mif_info("iface name: %s\n", mDownstream.iface);
		mif_info("v4Addr: %s\n", mDownstream.v4Addr);
		mif_info("v4Mask: %d\n", mDownstream.v4Mask);

		memcpy(_dinet_ctl->usb_name, mDownstream.iface, IF_LEN);
		if (!_dinet_ctl->tether_active)
			dinet_ctrl_init();

		break;

	case OFFLOAD_IOCTL_GET_FORWD_STATS:
		mif_info("OFFLOAD_IOCTL_GET_FORWD_STATS");

		if (!_dinet_ctl) {
			mif_info("DiNET driver not initialized\n");
			return -EFAULT;
		}


		if (!dit_hal_get_forwarded_stats(&stats)) {
			mif_info("not dit_hal_get_forwarded_stats\n");
			return -EINVAL;
		}

		mif_info("rx bytes: %llu, tx bytes:%llu\n", stats.rx_bytes, stats.tx_bytes);

		if (copy_to_user((void __user *)arg, (void *)&stats, sizeof(struct forward_stats))) {
			mif_err("ioctl get forwd stats fail\n");
			return -EFAULT;
		}
		break;

	case OFFLOAD_IOCTL_SET_DATA_WARNING_AND_LIMIT:
		mif_info("OFFLOAD_IOCTL_SET_DATA_WARNING_AND_LIMIT");

		if (copy_from_user(&limit, (const void __user *)arg, sizeof(struct forward_limit))) {
			mif_err("ioctl set data warning and limit copy fail\n");
			return -EFAULT;
		}

		if (!dinet_set_data_limit(&limit)) {
			mif_info("dinet_set_data_limit\n");
			return -EFAULT;
		}

		mif_info("warning: %llu, limit: %llu\n", limit.data_warning, limit.data_limit);
		break;

	default:
		return -EINVAL;
	}

	return 0;

ioctl_fail:
	if (_dinet_ctl->tether_active)
		dinet_ctrl_deinit();

	return -EINVAL;
}

static struct file_operations cpif_dinet_fops = {
    .owner = THIS_MODULE,
    .open = cpif_dinet_open,
    .release = cpif_dinet_release,
    .unlocked_ioctl = cpif_dinet_ioctl,
    .poll = cpif_dinet_poll,
    .read = cpif_dinet_read,
};

const struct file_operations *get_cpif_dinet_io_fops(void)
{
        return &cpif_dinet_fops;
}

/* Platform driver */
static int cpif_dinet_probe(struct platform_device *pdev)
{
	int ret;

	ret = alloc_chrdev_region(&dev_number, 0, 1, DEVICE_NAME);
	if (ret < 0) {
		mif_err("Failed to allocate char device region\n");
		return ret;
	}

	cdev_init(&cpif_dinet_cdev, get_cpif_dinet_io_fops());
	cpif_dinet_cdev.owner = THIS_MODULE;
	ret = cdev_add(&cpif_dinet_cdev, dev_number, 1);
	if (ret) {
		mif_err("Failed to add cdev\n");
		unregister_chrdev_region(dev_number, 1);
		return ret;
	}

	cpif_dinet_class = class_create(DEVICE_NAME);
	if (IS_ERR(cpif_dinet_class)) {
		mif_err("Failed to create device class\n");
		goto fail;
	}

	if (IS_ERR(device_create(cpif_dinet_class, NULL, dev_number, NULL, DEVICE_NAME))) {
		mif_err("Failed to create device\n");
		goto fail;
	}

	if (dinet_ctrl_create(pdev))
		goto fail;

	spin_lock_init(&_dinet_ctl->nat_lock);

	mif_info("CPIF DiNET driver probe\n");

	return 0;
fail:
	class_destroy(cpif_dinet_class);
	cdev_del(&cpif_dinet_cdev);
	unregister_chrdev_region(dev_number, 1);
	return -ENOMEM;
}

static void cpif_dinet_remove(struct platform_device *pdev)
{
	device_destroy(cpif_dinet_class, dev_number);
	class_destroy(cpif_dinet_class);
	cdev_del(&cpif_dinet_cdev);
	unregister_chrdev_region(dev_number, 1);

	dinet_ctrl_delete();
	mif_info("CPIF DiNET driver removed\n");
}

static int cpif_dinet_suspend(struct device *dev)
{
	return 0;
}

static int cpif_dinet_resume(struct device *dev)
{
	return 0;
}


static const struct dev_pm_ops cpif_dinet_pm_ops = {
	SET_NOIRQ_SYSTEM_SLEEP_PM_OPS(cpif_dinet_suspend, cpif_dinet_resume)
};

static const struct of_device_id cpif_dinet_dt_match[] = {
	{ .compatible = "samsung,cpif-dinet", },
	{},
};
MODULE_DEVICE_TABLE(of, cpif_dinet_dt_match);

static struct platform_driver cpif_dinet_driver = {
	.probe = cpif_dinet_probe,
	.remove = cpif_dinet_remove,
	.driver = {
		.name = "cpif_dinet",
		.owner = THIS_MODULE,
		.of_match_table = of_match_ptr(cpif_dinet_dt_match),
		.pm = &cpif_dinet_pm_ops,
		.suppress_bind_attrs = true,
	},
};
module_platform_driver(cpif_dinet_driver);
#endif
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Samsung CPIF DiNET driver");

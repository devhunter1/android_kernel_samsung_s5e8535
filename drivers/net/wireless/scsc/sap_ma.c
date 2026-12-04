/****************************************************************************
 *
 * Copyright (c) 2014 - 2022 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/
#include <linux/types.h>
#include "debug.h"
#include "dev.h"
#include "sap.h"
#include "sap_ma.h"
#include "hip.h"
#include "ba.h"
#include "mgt.h"
#include "nl80211_vendor.h"
#include "hip4_sampler.h"
#include "traffic_monitor.h"
#include "tdls_manager.h"

#ifdef CONFIG_SCSC_WLAN_ANDROID
#include "scsc_wifilogger_rings.h"
#endif

#ifdef CONFIG_SCSC_WLAN_TX_API
#include "tx_api.h"
#endif

#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
#include "load_manager.h"
#endif

#ifdef CONFIG_SLSI_WLAN_LPC
#include "local_packet_capture.h"
#endif

#define SUPPORTED_OLD_VERSION   0

static bool invalid_amsdu_panic;
module_param(invalid_amsdu_panic, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(invalid_amsdu_panic, "enable triggering panic when invalid A-msdu is handed, Y: enable, N: disable(default)");

static bool invalid_mac_to_netdev_panic = false;
module_param(invalid_mac_to_netdev_panic, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(invalid_mac_to_netdev_panic, "trigger panic on invalid MAC addr to Netdev mapping, 1: enable (default), 0: disable");

static int sap_ma_version_supported(u16 version);
static int sap_ma_rx_handler(struct slsi_dev *sdev, struct sk_buff *skb);
#ifdef CONFIG_SCSC_WLAN_TX_API
static int sap_ma_txdone(struct slsi_dev *sdev, u32 colour, bool more);
#endif
static int sap_ma_notifier(struct slsi_dev *sdev, unsigned long event);

static DEFINE_SPINLOCK(sap_ma_lock);

void slsi_sap_ma_lock(void)
{
	spin_lock_bh(&sap_ma_lock);
}

void slsi_sap_ma_unlock(void)
{
	spin_unlock_bh(&sap_ma_lock);
}

static struct sap_api sap_ma = {
	.sap_class = SAP_MA,
	.sap_version_supported = sap_ma_version_supported,
	.sap_handler = sap_ma_rx_handler,
	.sap_versions = { FAPI_DATA_SAP_VERSION, SUPPORTED_OLD_VERSION },
#ifdef CONFIG_SCSC_WLAN_TX_API
	.sap_txdone = sap_ma_txdone,
#endif
	.sap_notifier = sap_ma_notifier,
};

static int sap_ma_notifier(struct slsi_dev *sdev, unsigned long event)
{
	uint ifnum;

	SLSI_INFO_NODEV("Notifier event received: %lu\n", event);
	if (event >= SCSC_MAX_NOTIFIER)
		return -EIO;

	switch (event) {
	case SCSC_WIFI_STOP:
		SLSI_INFO_NODEV("Stop netdev queues\n");
		rcu_read_lock();
		for (ifnum = SLSI_NET_INDEX_WLAN;
		     ifnum <= SLSI_NET_INDEX_P2PX_SWLAN; ifnum++) {
			struct net_device *ndev =
				slsi_get_netdev_rcu(sdev, ifnum);
			if (ndev && !netif_queue_stopped(ndev))
				netif_tx_stop_all_queues(ndev);
		}
		rcu_read_unlock();
		break;

	case SCSC_WIFI_FAILURE_RESET:
		SLSI_DBG1_NODEV(SLSI_NETDEV, "Netdevs queues will not be restarted - recovery will take care of it\n");
		break;

	case SCSC_WIFI_SUSPEND:
		break;

	case SCSC_WIFI_RESUME:
		break;
	case SCSC_WIFI_CHIP_READY:
		break;
	case SCSC_WIFI_SUBSYSTEM_RESET:
		break;
	default:
		SLSI_INFO_NODEV("Unknown event code %lu\n", event);
		break;
	}

	return 0;
}

static int sap_ma_version_supported(u16 version)
{
	unsigned int major = SAP_MAJOR(version);
	unsigned int minor = SAP_MINOR(version);
	u8           i = 0;

	SLSI_INFO_NODEV("Reported version: %d.%d\n", major, minor);

	for (i = 0; i < SAP_MAX_VER; i++)
		if (SAP_MAJOR(sap_ma.sap_versions[i]) == major)
			return 0;

	SLSI_ERR_NODEV("Version %d.%d Not supported\n", major, minor);

	return -EINVAL;
}

#ifndef CONFIG_SLSI_WLAN_PACKET_FILETR_V2
static bool slsi_rx_check_mc_addr_regd(struct slsi_dev *sdev, struct net_device *dev, struct ethhdr *ehdr)
{
	int i;
	struct netdev_vif *ndev_vif = netdev_priv(dev);

	slsi_spinlock_lock(&ndev_vif->sta.regd_mc_addr_lock);

	for (i = 0 ; i < ndev_vif->sta.regd_mc_addr_count; i++)
		if (memcmp(ehdr->h_dest, ndev_vif->sta.regd_mc_addr[i], ETH_ALEN) == 0) {
			SLSI_INFO(sdev, "Wakeup by regd mc addr " MACSTR "\n", MAC2STR(ndev_vif->sta.regd_mc_addr[i]));
			slsi_spinlock_unlock(&ndev_vif->sta.regd_mc_addr_lock);
			return true;
		}

	SLSI_ERR(sdev, "Wakeup by unregistered mc address\n");
	SLSI_INFO(sdev, "Received packet source : " MACSTR ", dest : " MACSTR "\n", MAC2STR(ehdr->h_source), MAC2STR(ehdr->h_dest));
	SLSI_INFO(sdev, "Regd mc addr : \n");
	for (i = 0 ; i < ndev_vif->sta.regd_mc_addr_count; i++)
		SLSI_INFO(sdev, "    " MACSTR "\n", MAC2STR(ndev_vif->sta.regd_mc_addr[i]));

	slsi_spinlock_unlock(&ndev_vif->sta.regd_mc_addr_lock);
	return false;
}
#endif

static inline unsigned int skb_len(struct sk_buff *skb)
{
	return (unsigned int)(skb_tail_pointer(skb) - skb->data);
}

/**
 * skb_put_data_frag - Copy data into msdu subframe from given skb
 * @subframe: MSDU frame to be written
 * @skb_pointer: Address of source skb
 * @write_len: Length of the data to write
 *
 * This function copies a specified fragment from the source sk_buff into MSDU subframe
 * which should passed to Upper layer. It handles both linear and non-linear (fragmented)
 * skb data. When skb's length is not enough to handle write_len, skb is replaced with
 * the next fragment (skb->next). Using sk_buf **skb_pointer, the skb replacement is valid
 * even after the function returned.
 *
 * Return: 0 on success
 *         -EINVAL on failure (when write_len is still left, but there is no more frag skb following)
 */
static int skb_put_data_frag(struct sk_buff *subframe, struct sk_buff **skb_pointer, unsigned int write_len)
{
	struct sk_buff *skb = *skb_pointer;

	if (skb_len(skb) >= write_len) {
		skb_put_data(subframe, skb->data, write_len);
		skb_pull(skb, write_len);
		return 0;
	}

	write_len -= skb_len(skb);
	skb_put_data(subframe, skb->data, skb_len(skb));

	if (!skb->next)
		return -EINVAL;
	*skb_pointer = skb->next;

	return skb_put_data_frag(subframe, skb_pointer, write_len);
}

/**
 * skb_pull_frag - skb pull function regarding fragmented skb
 * @skb_pointer: Address of source skb
 * @pull_len: Length of the data to pull
 *
 * This function is for calling skb_pull, especially for fragmented skb.It handles both linear
 * and non-linear (fragmented) skb data. When skb's length is not enough to handle pull_len,
 * skb is replaced with the next fragment (skb->next). Using sk_buf **skb_pointer,
 * the skb replacement is valid even after the function returned.
 *
 * Return: skb->data on success
 *         0 on failure (when pull_len is still left, but there is no more frag skb following)
 */
static unsigned char *skb_pull_frag(struct sk_buff **skb_pointer, unsigned int pull_len)
{
	struct sk_buff *skb = *skb_pointer;

	if (skb_len(skb) >= pull_len)
		return skb_pull(skb, pull_len);

	pull_len -= skb_len(skb);
	/* No need skb_pull(skb, skb->len); */

	if (!skb->next)
		return 0;
	*skb_pointer = skb->next;

	return skb_pull_frag(skb_pointer, pull_len);
}

/**
 * slsi_rx_amsdu_deaggregate - deaggregate A-MSDU into list of MSDUs
 * @dev: Network device
 * @skb: skb->data has A-MSDU, skb could be a list head of fragmented skbs
 * @msdu_list: list head of which MSDUs should be linked to
 *
 * This function splits A-MSDU into individual MSDUs, and link them to msdu_list.
 *
 * Return: 0 on success
 *         ERROR on failure
 */
int slsi_rx_amsdu_deaggregate(struct net_device *dev, struct sk_buff *skb, struct sk_buff_head *msdu_list)
{
	struct slsi_skb_cb *skb_cb = slsi_skb_cb_get(skb);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	unsigned int data_len = 0;
	unsigned int subframe_len = 0;
	int skb_len_left = skb->len;
	unsigned char padding = 0;
	struct sk_buff *subframe = NULL;
	struct sk_buff *skb_free_all = skb;
	const unsigned char mac_0[ETH_ALEN] = { 0 };
	unsigned char eth_buf[ETH_ALEN * 2 + 2] = { 0 };
	struct ethhdr *mh = NULL;
	bool discard;

	if (skb_has_frag_list(skb))
		skb->next = skb_shinfo(skb)->frag_list;

	SLSI_NET_DBG4(dev, SLSI_RX, "A-MSDU received (len:%d)\n", skb->len);
	while (skb_len_left > 0) {
		/* MSDU format.
		 * MSDU is 4 byte aligned execpt for the last one, i.e., the last frame does not have padding.
		 * Dst: Destination MAC
		 * Src: Source MAC
		 * Len: Data length
		 * SNAP->ETH_TYPE: EtherType
		 * +-----+-----+--------+-----------------------------+----------------------+------+-----+
		 * | Dst | Src |   Len  |             LLC             |         SNAP         | Data | Pad |
		 * | (6) | (6) |   (2)  | DSAP(1) | SSAP(1) | Ctrl(1) | OUI(3) | ETH_TYPE(2) |      |     |
		 * +-----+-----+--------+-----------------------------+----------------------+------+-----+
		 *             ^msdu_len^
		 */
		if (unlikely((ETH_ALEN * 2 + 2) > skb_len_left)) {
			SLSI_NET_ERR(dev, "invalid SKB length %d < %d (SKB:0x%X)\n", skb_len_left, (ETH_ALEN * 2 + 2),
				     skb_cb->skb_dma_addr);
			__skb_queue_purge(msdu_list);
			if (skb_has_frag_list(skb_free_all))
				skb_free_all->next = NULL;
			kfree_skb(skb_free_all);
			if (invalid_amsdu_panic)
				SLSI_FW_BUG_ON_WQ(sdev, 1);
			return -EINVAL;
		}

		/* Save ethernet address and datalen in a buffer.
		 * +-----+-----+-----+-----------------------------+----------------------+------+-----+
		 * | Dst | Src | Len |             LLC             |         SNAP         | Data | Pad |
		 * | (6) | (6) | (2) | DSAP(1) | SSAP(1) | Ctrl(1) | OUI(3) | ETH_TYPE(2) |      |     |
		 * +-----+-----+-----+-----------------------------+----------------------+------+-----+
		 * <----eth_buf----->
		 */
		if (skb_len(skb) > ETH_ALEN * 2 + 2) {
			memcpy(eth_buf, skb->data, ETH_ALEN * 2 + 2);
			data_len = (skb->data[ETH_ALEN * 2] << 8) | skb->data[(ETH_ALEN * 2) + 1];
			skb_pull_frag(&skb, ETH_ALEN * 2 + 2);
		} else {
			struct sk_buff *skb_prev = skb;

			skb = skb->next;
			if (!skb) {
				SLSI_NET_ERR(dev, "invalid data length %d < %d (SKB:0x%X)\n", data_len,
					     LLC_SNAP_HDR_LEN, skb_cb->skb_dma_addr);
				__skb_queue_purge(msdu_list);
				if (skb_has_frag_list(skb_free_all))
					skb_free_all->next = NULL;
				kfree_skb(skb_free_all);
				if (invalid_amsdu_panic)
					SLSI_FW_BUG_ON_WQ(sdev, 1);
				return -EINVAL;
			}
			memcpy(eth_buf, skb_prev->data, skb_len(skb_prev));
			memcpy(eth_buf + skb_len(skb_prev), skb->data, ETH_ALEN * 2 + 2 - skb_len(skb_prev));
			data_len = (eth_buf[ETH_ALEN * 2] << 8) | eth_buf[(ETH_ALEN * 2) + 1];
			skb_pull_frag(&skb, ETH_ALEN * 2 + 2 - skb_len(skb_prev));
		}
		skb_len_left -= (ETH_ALEN * 2 + 2);
		if (unlikely(data_len <= LLC_SNAP_HDR_LEN)) {
			SLSI_NET_ERR(dev, "invalid data length %d < %d (SKB:0x%X)\n", data_len, LLC_SNAP_HDR_LEN, skb_cb->skb_dma_addr);
			__skb_queue_purge(msdu_list);
			if (skb_has_frag_list(skb_free_all))
				skb_free_all->next = NULL;
			kfree_skb(skb_free_all);
			if (invalid_amsdu_panic)
				SLSI_FW_BUG_ON_WQ(sdev, 1);
			return -EINVAL;
		}
		data_len -= LLC_SNAP_HDR_LEN;
		/* check if the length of sub-frame is valid.
		 * <---------------------(ETH_ALEN * 2 + 2 + 8 + data_len)---------------------->
		 * +-----+-----+-----+-----------------------------+----------------------+------+-----+
		 * | Dst | Src | Len |             LLC             |         SNAP         | Data | Pad |
		 * | (6) | (6) | (2) | DSAP(1) | SSAP(1) | Ctrl(1) | OUI(3) | ETH_TYPE(2) |      |     |
		 * +-----+-----+-----+-----------------------------+----------------------+------+-----+
		 */
		if (unlikely(LLC_SNAP_HDR_LEN + data_len > skb_len_left)) {
			SLSI_NET_ERR(dev, "invalid MSDU data length %d, SKB length = %d (SKB:0x%X)\n", data_len,
				     skb_len_left, skb_cb->skb_dma_addr);
			__skb_queue_purge(msdu_list);
			if (skb_has_frag_list(skb_free_all))
				skb_free_all->next = NULL;
			kfree_skb(skb_free_all);
			if (invalid_amsdu_panic)
				SLSI_FW_BUG_ON_WQ(sdev, 1);
			return -EINVAL;
		}
		/* We convert MSDU to Ethernet II format.
		 * <--------subframe_len--------->
		 * <---(struct ethhdr)--->
		 * +-----+-----+----------+------+
		 * | Dst | Src | ETH_TYPE | Data |
		 * | (6) | (6) |   (2)    |      |
		 * +-----+-----+----------+------+
		 */
		subframe_len = sizeof(struct ethhdr) + data_len;

		discard = (skb_cb->discard & 0x1 ? true : false);
		skb_cb->discard = skb_cb->discard >> 1;

		padding = (4 - (subframe_len % 4)) & 0x3;
		if (discard) {
			skb_pull_frag(&skb, LLC_SNAP_HDR_LEN + subframe_len - sizeof(struct ethhdr) + padding);
			skb_len_left -= (LLC_SNAP_HDR_LEN + subframe_len + padding - sizeof(struct ethhdr));
			continue;
		}
		/* Allocate subframe skbuff */
		subframe = alloc_skb(subframe_len, GFP_ATOMIC);
		if (unlikely(!subframe)) {
			SLSI_NET_ERR(dev, "failed to alloc the SKB for A-MSDU subframe\n");
			__skb_queue_purge(msdu_list);
			if (skb_has_frag_list(skb_free_all))
				skb_free_all->next = NULL;
			kfree_skb(skb_free_all);
			return -ENOMEM;
		}
		/* Copy Destination and Source MAC
		 * +-----+-----+-----+-----------------------------+----------------------+------+-----+
		 * | Dst | Src | Len |             LLC             |         SNAP         | Data | Pad |
		 * | (6) | (6) | (2) | DSAP(1) | SSAP(1) | Ctrl(1) | OUI(3) | ETH_TYPE(2) |      |     |
		 * +-----+-----+-----+-----------------------------+----------------------+------+-----+
		 * ^
		 * skb->data
		 * +-----+-----+
		 * | Dst | Src |
		 * | (6) | (6) |
		 * +-----+-----+
		 * ^
		 * skb_put(subframe, ETH_ALEN * 2)
		 */
		skb_put(subframe, ETH_ALEN * 2);
		memcpy(subframe->data, eth_buf, ETH_ALEN * 2);
		/* Skip MSDU length field, LLC header and SNAP OUI field
		 * +-----+-----+-----+-----------------------------+----------------------+------+-----+
		 * | Dst | Src | Len |             LLC             |         SNAP         | Data | Pad |
		 * | (6) | (6) | (2) | DSAP(1) | SSAP(1) | Ctrl(1) | OUI(3) | ETH_TYPE(2) |      |     |
		 * +-----+-----+-----+-----------------------------+----------------------+------+-----+
		 *                                                          ^
		 *                   <--------------(6)--------------------->skb->data
		 */
		skb_pull_frag(&skb, 6);
		skb_len_left -= 6;
		/* Copy ETH_TYPE.
		 * +-----+-----+-----+-----------------------------+----------------------+------+-----+
		 * | Dst | Src | Len |             LLC             |         SNAP         | Data | Pad |
		 * | (6) | (6) | (2) | DSAP(1) | SSAP(1) | Ctrl(1) | OUI(3) | ETH_TYPE(2) |      |     |
		 * +-----+-----+-----+-----------------------------+----------------------+------+-----+
		 *                                                          ^
		 *                                                          skb->data
		 * +-----+-----+----------+
		 * | Dst | Src | ETH_TYPE |
		 * | (6) | (6) |   (2)    |
		 * +-----+-----+----------+
		 *             ^
		 *             skb_put(subframe, 2)
		 */
		skb_put_data_frag(subframe, &skb, 2);
		skb_len_left -= 2;
		/* Copy data.
		 * +-----+-----+-----+-----------------------------+----------------------+------+-----+
		 * | Dst | Src | Len |             LLC             |         SNAP         | Data | Pad |
		 * | (6) | (6) | (2) | DSAP(1) | SSAP(1) | Ctrl(1) | OUI(3) | ETH_TYPE(2) |      |     |
		 * +-----+-----+-----+-----------------------------+----------------------+------+-----+
		 *                                                                        ^
		 *                                                                        skb->data
		 * +-----+-----+----------+------+
		 * | Dst | Src | ETH_TYPE | Data |
		 * | (6) | (6) |   (2)    |      |
		 * +-----+-----+----------+------+
		 *                        ^
		 *                        skb_put(subframe, data_len)
		 */
		if (unlikely(skb_put_data_frag(subframe, &skb, data_len))) {
			kfree_skb(subframe);
			SLSI_NET_ERR(dev, "Invalid A-MSDU DATA\n");
			__skb_queue_purge(msdu_list);
			if (skb_has_frag_list(skb_free_all))
				skb_free_all->next = NULL;
			kfree_skb(skb_free_all);
			return -EINVAL;
		}
		skb_len_left -= data_len;

		/* Find padding size and skip the padding.
		 * +----------+-----+-------
		 * | (n)-MSDU | Pad | (n+1)-MSDU
		 * |          |     |
		 * +----------+-----+-------
		 *                  ^
		 *                  skb->data
		 */
		if (skb_len_left > 0) {
			if (unlikely(!skb_pull_frag(&skb, padding))) {
				kfree_skb(subframe);
				SLSI_NET_ERR(dev, "Invalid A-MSDU Padding\n");
				__skb_queue_purge(msdu_list);
				if (skb_has_frag_list(skb_free_all))
					skb_free_all->next = NULL;
				kfree_skb(skb_free_all);
				return -EINVAL;
			}
			skb_len_left -= padding;
		}
		/* Before preparing the skb, filter out if the Destination Address of the Ethernet frame
		 * or A-MSDU subframe is set to an invalid value, i.e. all zeros
		 */
		skb_set_mac_header(subframe, 0);
		mh = eth_hdr(subframe);
		if (unlikely(SLSI_ETHER_EQUAL(mh->h_dest, mac_0))) {
			SLSI_NET_DBG3(dev, SLSI_RX,
				      "msdu subframe filtered out: MAC destination address " MACSTR "\n",
				      MAC2STR(mh->h_dest));
			kfree_skb(subframe);
			continue;
		}
		slsi_skb_cb_init(subframe);
		memcpy(subframe->cb, skb_cb, sizeof(struct slsi_skb_cb));
		__skb_queue_tail(msdu_list, subframe);
	}

	if (unlikely(skb_peek(msdu_list) && skb_cb->wakeup))
		skb_peek(msdu_list)->mark = SLSI_WAKEUP_PKT_MARK;

	/* An MSDU subframe is completed. Given skb should be freed.
	 * Freeing first fragment frees all the following fragments in a chain.
	 */
	if (skb_has_frag_list(skb_free_all))
		skb_free_all->next = NULL;
	kfree_skb(skb_free_all);
	return 0;
}

#ifndef CONFIG_SLSI_WLAN_PACKET_FILETR_V2
static bool is_unicast_mac_with_multicst_ip(struct sk_buff *skb)
{
	struct ethhdr *ehdr = (struct ethhdr *)(skb->data);

	if (is_unicast_ether_addr(ehdr->h_dest)) {
		if (be16_to_cpu(ehdr->h_proto) == ETH_P_IP) {
			struct iphdr *iph = (struct iphdr *)(skb->data + sizeof(struct ethhdr));
			u8 *dst = (u8 *)&iph->daddr;

			if ((dst[0] & 0xf0) == 0xe0) /* iphdr->daddr starts with 1110 */
				return true;
		} else if (be16_to_cpu(ehdr->h_proto) == ETH_P_IPV6) {
			struct ipv6hdr *iph = (struct ipv6hdr *)(skb->data + sizeof(struct ethhdr));

			if (iph->daddr.s6_addr[0] == 0xff) /* iphdr->daddr starts with 0xff */
				return true;
		}
	}

	return false;
}

static void slsi_rx_check_opt_out_packet(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct ethhdr *ehdr = (struct ethhdr *)(skb->data);

	ndev_vif->is_opt_out_packet = false;

	if (is_broadcast_ether_addr(ehdr->h_dest)) {
		ndev_vif->is_opt_out_packet = true;
		SLSI_NET_ERR(dev, "Wakeup by Broadcast packet\n");
	} else if (is_multicast_ether_addr(ehdr->h_dest)) {
		ndev_vif->is_opt_out_packet = !slsi_rx_check_mc_addr_regd(sdev, dev, ehdr);
	} else if (be16_to_cpu(ehdr->h_proto) == ETH_P_ARP) {
		u8 *frame;
		u16 arp_opcode;

		frame = skb->data + sizeof(struct ethhdr);
		arp_opcode = frame[SLSI_ARP_OPCODE_OFFSET] << 8 | frame[SLSI_ARP_OPCODE_OFFSET + 1];

		/* not enhanced : only request opcode opt out
		 * enhanced : if (enhanced_pkt_filter_enabled) - ALL pkt opt out
		 *                else - only request opcode opt out
		 */
		if (arp_opcode == SLSI_ARP_REQUEST_OPCODE)
			ndev_vif->is_opt_out_packet = true;
#ifdef CONFIG_SCSC_WLAN_ENHANCED_PKT_FILTER
		else
			ndev_vif->is_opt_out_packet = sdev->enhanced_pkt_filter_enabled;
#endif
		SLSI_NET_ERR(dev, "Wakeup by ARP packet, arp_opcode : %d\n", arp_opcode);
#if IS_ENABLED(CONFIG_SCSC_LOG_COLLECTION)
		sdev->arp_rx_in_suspend_state = true;
#endif
#ifdef CONFIG_SCSC_WLAN_ENHANCED_PKT_FILTER
	} else if (sdev->enhanced_pkt_filter_enabled) {
		if (is_unicast_ether_addr(ehdr->h_dest)) {
			/* IPv4 & TCP / IPv6 & TCP : opt in */
			if (be16_to_cpu(ehdr->h_proto) == ETH_P_IP) {
				struct iphdr *ip = (struct iphdr *)(skb->data + sizeof(struct ethhdr));

				ndev_vif->is_opt_out_packet = !(ip->protocol == IPPROTO_TCP);
				SLSI_NET_INFO(dev, "Wakeup by IPV4 , ip->protocol = %d\n", ip->protocol);
			} else if (be16_to_cpu(ehdr->h_proto) == ETH_P_IPV6) {
				struct ipv6hdr *ip = (struct ipv6hdr *)(skb->data + sizeof(struct ethhdr));

				ndev_vif->is_opt_out_packet = !(ip->nexthdr == IPPROTO_TCP);
				SLSI_NET_INFO(dev, "Wakeup by IPV6 , ip->nexthdr = %d\n", ip->nexthdr);
			} else {
				ndev_vif->is_opt_out_packet = true;
				SLSI_NET_ERR(dev, "Wakeup by h_proto : 0x%.4X\n", be16_to_cpu(ehdr->h_proto));
			}
		} else {
			SLSI_NET_ERR(dev, "Wakeup by Not Unicast - the packet must be checking in Multicast condition\n");
		}
#endif
	} else if (is_unicast_mac_with_multicst_ip(skb)) {
		ndev_vif->is_opt_out_packet = true;
		SLSI_NET_ERR(dev, "Wakeup by unicast mac with multicast ip packet\n");
	} else {
		SLSI_NET_INFO(dev, "Wakeup by Opt in packet\n");
	}
}
#endif

static struct sk_buff *slsi_parse_and_pull_ma_unitdata_ind_signal(struct slsi_dev *sdev, struct sk_buff *skb)
{
	struct slsi_skb_cb *skb_cb;
	bool is_ciphered, is_wakeup;
	u8 discard;
#ifdef CONFIG_SLSI_WLAN_LPC
	u32 lpc_tag = 0;
	if (fapi_get_u16(skb, u.ma_unitdata_ind.vif) == SLSI_NET_INDEX_WLAN)
		lpc_tag = fapi_get_u16(skb, u.ma_unitdata_ind.spare_1);
#endif

	/* 0.save info in fapi signal and remove fapi signal
	 * KeyRSC	B3	RX: is The received frame ciphered? The first 48bit contains the KeyRSC
	 * Discard	B8-15	RX only: When set to 1, which a-msdu subframe to host shall discared. (B8 first subframe B15 8th subframe)
	 */
	is_ciphered = (fapi_get_u16(skb, u.ma_unitdata_ind.configuration_option) & FAPI_OPTION_KEYRSC) >> 3;
	discard = (fapi_get_u16(skb, u.ma_unitdata_ind.configuration_option) & FAPI_OPTION_DISCARD) >> 8;
	is_wakeup = ((struct slsi_skb_cb *)skb->cb)->wakeup;
#ifdef CONFIG_SCSC_SMAPPER
	/* Get if the skb is in the SMAPPER entry */
	if (slsi_skb_cb_get(skb)->smapper_linked) {
		skb = slsi_hip_get_skb_from_smapper(sdev, skb);
		if (!skb) {
			SLSI_WARN(sdev, "SKB from SMAPPER is NULL\n");
			return NULL;
		}
	} else {
		skb_pull(skb, fapi_get_siglen(skb));
	}
#else
	skb_pull(skb, fapi_get_siglen(skb));
#endif
	skb_cb = (struct slsi_skb_cb *)skb->cb;
	skb_cb->is_amsdu = false;
	skb_cb->is_ciphered = is_ciphered;
	skb_cb->discard = discard;
	skb_cb->wakeup = is_wakeup;

#ifdef CONFIG_SLSI_WLAN_LPC
	if (lpc_tag && slsi_lpc_is_lpc_enabled() && !slsi_lpc_send_ampdu_rx_later(lpc_tag, skb))
		slsi_lpc_add_packet_data(lpc_tag, skb, SLSI_LPC_DATA_TYPE_RX);
#endif
	return skb;
}

static int slsi_get_msdu_frame(struct net_device *dev, struct sk_buff *skb)
{
#ifdef CONFIG_SCSC_WLAN_EHT
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	int link_id;
#endif
	struct slsi_skb_cb   *skb_cb = (struct slsi_skb_cb *)skb->cb;
	struct ieee80211_hdr *hdr;
	int offset = 0;
	u8 *qc = NULL;
	const u8 *da;

	hdr = (struct ieee80211_hdr *)skb->data;

	if (!ieee80211_is_data(hdr->frame_control)) {
		SLSI_NET_DBG3(dev, SLSI_RX, "Ignore this packet. It is not data\n");
		return -EINVAL;
	}

	if (ieee80211_has_fromds(hdr->frame_control) || ieee80211_has_tods(hdr->frame_control))
		skb_cb->is_tdls = false;
	else
		skb_cb->is_tdls = true;

	/* 1.get seq control */
	skb_cb->seq_num = (le16_to_cpu(hdr->seq_ctrl) & IEEE80211_SCTL_SEQ) >> 4;

	/* 2.calc offset & del 80211_hdr */
	if (ieee80211_has_a4(hdr->frame_control)) {
		offset += sizeof(struct ieee80211_hdr);
		SLSI_NET_DBG4(dev, SLSI_RX, "80211 header has 4addr offset:%d\n", offset);
	} else {
		offset += sizeof(struct ieee80211_hdr_3addr);
	}

	if (ieee80211_is_data_qos(hdr->frame_control)) {
		qc = ieee80211_get_qos_ctl(hdr);
		offset += IEEE80211_QOS_CTL_LEN;
		SLSI_NET_DBG4(dev, SLSI_RX, "80211 header has QoS_CTL offset:%d\n", offset);
		/* save priority from qos_ctl */
		skb_cb->tid = qc[0] & IEEE80211_QOS_CTL_TID_MASK;
	} else {
		/* save priority for non-QoS tid */
		skb_cb->tid = FAPI_PRIORITY_CONTENTION;
	}

	if (ieee80211_has_order(hdr->frame_control)) {
		offset += IEEE80211_HT_CTL_LEN;
		SLSI_NET_DBG4(dev, SLSI_RX, "80211 header has HT_CTL offset:%d\n", offset);
	}

	/* 3.store key-RSC if FAPI_OPTION_KEYRSC is set */
	if (skb_cb->is_ciphered) {
		memcpy(skb_cb->keyrsc, skb->data + offset, SLSI_EAPOL_KEY_RSC_LENGTH);
		offset += SLSI_EAPOL_KEY_RSC_LENGTH;
		SLSI_NET_DBG4(dev, SLSI_RX, "key-RSC is contained offset:%d\n", offset);
	}

	if (qc && (*qc & IEEE80211_QOS_CTL_A_MSDU_PRESENT)) {
		/* 4.A-MSDU payload  just pull 80211_hdr */
		skb_cb->is_amsdu = true;
		skb_pull(skb, offset);
		SLSI_NET_DBG4(dev, SLSI_RX, "Packet is A-MSDU offset:%d\n", offset);
	} else {
		/* 4.MSDU remove llc and add eth_hdr */
		SLSI_ETHER_COPY(&skb->data[offset], ieee80211_get_SA(hdr));
#ifdef CONFIG_SCSC_WLAN_EHT
		for (link_id = 0; link_id < MAX_NUM_MLD_LINKS; link_id++) {
			if (!(ndev_vif->sta.valid_links & BIT(link_id)))
				continue;

			if (SLSI_ETHER_EQUAL(ieee80211_get_DA(hdr), ndev_vif->sta.links[link_id].addr))
				break;
		}
		da = (link_id >= MAX_NUM_MLD_LINKS) ? ieee80211_get_DA(hdr) : dev->dev_addr;
#else
		da = ieee80211_get_DA(hdr);
#endif
		/**
		 * skb->data[offset - ETH_ALEN] and ieee80211_get_DA(hdr)
		 * can have memory overlapping which leads to data corruption.
		 * Especially when addr3 is used for DA.
		 * We use memmove which considers memory overlapping case.
		 * https://man7.org/linux/man-pages/man3/memmove.3.html
		 */
		memmove(&skb->data[offset - ETH_ALEN], da, ETH_ALEN);
		skb_pull(skb, offset - ETH_ALEN);
		SLSI_NET_DBG4(dev, SLSI_RX, "Packet is MSDU offset:%d\n", offset);
	}

	return 0;
}

#define SLSI_AP_GUEST_VLAN 2

static inline bool slsi_is_guest_network(struct slsi_dev *sdev, struct net_device *dev,
					 u8 *src_mac, struct net_device **vlan_dev)
{
	struct slsi_peer *peer = NULL;
	int vlan_id;

	peer = slsi_get_peer_from_mac(sdev, dev, src_mac);
	if (peer && peer->group_key_index) {
		vlan_id = SLSLI_VLAN_GRP_KEY_2_VLANID(peer->group_key_index);
		if (vlan_id < 0)
			return false;
		*vlan_dev = rcu_dereference(peer->netdev_vlan);
		if (vlan_id == SLSI_AP_GUEST_VLAN)
			return true;
	}
	return false;
}

static inline bool slsi_is_isolate_ap_or_guest_vlan(struct slsi_dev *sdev, struct net_device *dev,
						    u8 *src_mac, struct net_device **vlan_dev)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);

	if (ndev_vif->ap.ap_isolate)
		return true;

	if (sdev->num_ap_vlan)
		return slsi_is_guest_network(sdev, dev, src_mac, vlan_dev);

	return false;
}

void slsi_rx_data_deliver_skb(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb, bool ctx_napi)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct sk_buff_head msdu_list;
	struct slsi_skb_cb *skb_cb = (struct slsi_skb_cb *)skb->cb;
	struct slsi_peer *peer = NULL;
	struct ethhdr *eth_hdr;
	bool is_amsdu = skb_cb->is_amsdu;
	bool amsdu_packet_drop = false;
	u8 trafic_q = slsi_frame_priority_to_ac_queue(skb_cb->tid);
	struct netdev_vif *to_ndev_vif;
	struct net_device *to_dev;

	__skb_queue_head_init(&msdu_list);

	eth_hdr = (struct ethhdr *)skb->data;
	peer = slsi_get_peer_from_mac(sdev, dev, eth_hdr->h_source);
	if (!peer) {
		SLSI_NET_WARN(dev, "Packet dropped (no peer records)\n");
		kfree_skb(skb);
		return;
	}

	/* A-MSDU deaggregation */
	if (is_amsdu) {
		amsdu_packet_drop = slsi_rx_amsdu_deaggregate(dev, skb, &msdu_list);
		if (amsdu_packet_drop) {
			SLSI_NET_WARN(dev, "Packet dropped (A-MSDU error)\n");
			dev->stats.rx_dropped++;
			if (peer)
				peer->sinfo.rx_dropped_misc++;
			return;
		}
	} else {
		if (skb_cb->discard) {
			SLSI_NET_WARN(dev, "Packet dropped (discard flag set)\n");
			/* is a duplicate frame from control plane, that should be
			 * discarded.
			 * not needed to update drop stats here
			 */
			consume_skb(skb);
			return;
		}

		if (unlikely(sizeof(struct ethhdr) >= skb->len)) {
			SLSI_NET_WARN(dev, "Packet dropped (Invalid SKB length)\n");
			/* collect sable log for analysis */
			if (sdev)
				schedule_work(&sdev->sablelog_logging_work);
			kfree_skb(skb);
			return;
		}

		__skb_queue_tail(&msdu_list, skb);
	}
	/* WARNING: skb may be NULL here and should not be used after this */
	while (!skb_queue_empty(&msdu_list)) {
		struct sk_buff *rx_skb;
		struct net_device *vlan_dev = NULL;
		struct netdev_vif *vlan_ndev_vif = NULL;
#if defined(CONFIG_SCSC_WLAN_RX_NAPI_GRO)
		u16 drop_proto;
#endif
		rx_skb = __skb_dequeue(&msdu_list);

		/* In STA mode, if Wakeup by Opt out packet, it looks it was
		 * NOT install packet filter when enter Suspend mode. So it
		 * should be install Packet filter and LCD state again.
		 */
		if (ndev_vif->vif_type == FAPI_VIFTYPE_STATION) {
			struct ethhdr *ehdr = (struct ethhdr *)(rx_skb->data);

#ifndef CONFIG_SLSI_WLAN_PACKET_FILETR_V2
			if (unlikely(slsi_skb_cb_get(rx_skb)->wakeup)) {
				slsi_rx_check_opt_out_packet(sdev, dev, rx_skb);
				slsi_wake_lock(&sdev->wlan_wl);
				schedule_work(&ndev_vif->update_pkt_filter_work);
			}
#endif

			/* In STA mode, the AP relays back our multicast
			 * traffic. Receiving these frames and passing it up
			 * confuses some protocols and applications, notably
			 * IPv6 Duplicate Address Detection.
			 *
			 * So these frames are dropped instead of passing it
			 * further. No need to update the drop statistics as
			 * these frames are locally generated and should not be
			 * accounted in reception.
			 */
			if (is_multicast_ether_addr(ehdr->h_dest) && !compare_ether_addr(ehdr->h_source, dev->dev_addr)) {
				SLSI_NET_DBG2(dev, SLSI_RX, "drop locally generated multicast frame relayed back by AP\n");
				consume_skb(rx_skb);
				continue;
			}
		}

		/* Intra BSS */
		if (ndev_vif->vif_type == FAPI_VIFTYPE_AP && ndev_vif->peer_sta_records) {
			struct slsi_peer *peer = NULL;
			struct ethhdr *ehdr = (struct ethhdr *)(rx_skb->data);
			struct net_device *vlan_dev = NULL;

			if (is_multicast_ether_addr(ehdr->h_dest)) {
				/* When ap_isolate is enabled, no need to forward multicast packet to peers in BSS.
				 * But, it should be passed up to the kernel.
				 */
				if (!slsi_is_isolate_ap_or_guest_vlan(sdev, dev, ehdr->h_source, &vlan_dev)) {
					/* For the case of uing NAPI, we need to use GFP_ATOMIC */
					struct sk_buff *rebroadcast_skb = skb_copy(rx_skb, GFP_ATOMIC);

					if (!rebroadcast_skb) {
						SLSI_WARN(sdev, "Intra BSS: failed to alloc new SKB for broadcast\n");
					} else {
						SLSI_DBG3(sdev, SLSI_RX,
							  "Intra BSS: multicast " MACSTR ", proto=0x%.4X headroom:%d\n",
							  MAC2STR(ehdr->h_dest), be16_to_cpu(ehdr->h_proto),
							  skb_headroom(rebroadcast_skb));
						rebroadcast_skb->dev = vlan_dev ? vlan_dev : dev;
						rebroadcast_skb->protocol = cpu_to_be16(ETH_P_802_3);
						skb_reset_network_header(rebroadcast_skb);
						skb_reset_mac_header(rebroadcast_skb);
						dev_queue_xmit(rebroadcast_skb);
					}
				} else {
					SLSI_DBG3(sdev, SLSI_RX, "Intra BSS: Don't forward mcast. " MACSTR ", proto=0x%.4X\n",
						  MAC2STR(ehdr->h_dest), be16_to_cpu(ehdr->h_proto));
				}
			} else {
				peer = slsi_get_peer_from_mac(sdev, dev, ehdr->h_dest);
				if (peer && peer->authorized) {
					if (slsi_is_isolate_ap_or_guest_vlan(sdev, dev, ehdr->h_source, &vlan_dev)) {
						/* When ap_isolate is enabled, no need to forward unicast to peer.
						 * It just need to be dropped. No need to pass up to kernel.
						 */
						SLSI_DBG3(sdev, SLSI_RX, "Intra BSS: Drop unicast. " MACSTR ", proto=0x%.4X\n",
							  MAC2STR(ehdr->h_dest), be16_to_cpu(ehdr->h_proto));
						consume_skb(rx_skb);
						continue;
					}
					SLSI_DBG3(sdev, SLSI_RX,
						  "Intra BSS: unicast " MACSTR ", proto=0x%.4X, headroom:%d\n",
						  MAC2STR(ehdr->h_dest),
						  be16_to_cpu(ehdr->h_proto),
						  skb_headroom(rx_skb));

					rx_skb->dev = vlan_dev ? vlan_dev : dev;
					rx_skb->protocol = cpu_to_be16(ETH_P_802_3);
					skb_reset_network_header(rx_skb);
					skb_reset_mac_header(rx_skb);
					dev_queue_xmit(rx_skb);
					continue;
				}
			}
		}

#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
		/* NAN: multicast receive */
		if (ndev_vif->ifnum >= SLSI_NAN_DATA_IFINDEX_START) {
			struct net_device *other_dev;
			struct netdev_vif *other_ndev_vif;
			struct ethhdr *ehdr = (struct ethhdr *)(rx_skb->data);
			u8 i, j;

			if (is_multicast_ether_addr(ehdr->h_dest)) {
				/* In case of NAN, the multicast packet is received on a NDL VIF.
				 * NDL VIF is between two peers.
				 * But two peers can have multiple NDP connections.
				 * Multiple NDP connections with same peer needs multiple netdevices.
				 *
				 * So, loop through each net device and find if there is a match in
				 * source address, and if so, duplicate the multicast packet, and send
				 * them up on each netdev that matches.
				 */
				SLSI_NET_DBG2(dev, SLSI_RX, "NAN: multicast (source address: " MACSTR ")\n",
					      MAC2STR(ehdr->h_source));
				for ((i = ndev_vif->ifnum + 1); i <= CONFIG_SCSC_WLAN_MAX_INTERFACES; i++) {
					other_dev = (struct net_device *) sdev->netdev[i];
					if (!other_dev)
						continue;
					other_ndev_vif = (struct netdev_vif *)netdev_priv(other_dev);
					if (!other_ndev_vif)
						continue;
					for (j = 0; j < SLSI_PEER_INDEX_MAX; j++) {
						if (other_ndev_vif->peer_sta_record[j] &&
							other_ndev_vif->peer_sta_record[j]->valid &&
						    ether_addr_equal(other_ndev_vif->peer_sta_record[j]->address, ehdr->h_source)) {
							/* For the case of uing NAPI, we need to use GFP_ATOMIC */
							struct sk_buff *duplicate_skb = skb_copy(rx_skb, GFP_ATOMIC);
							SLSI_NET_DBG2(other_dev, SLSI_RX, "NAN: source address match " MACSTR "\n",
								      MAC2STR(other_ndev_vif->peer_sta_record[j]->address));
							if (!duplicate_skb) {
								SLSI_NET_WARN(other_dev, "NAN: multicast: failed to alloc new SKB\n");
								continue;
							}

							other_ndev_vif->peer_sta_record[j]->sinfo.rx_bytes += duplicate_skb->len;
							other_dev->stats.rx_packets++;
							other_dev->stats.rx_bytes += duplicate_skb->len;
							other_ndev_vif->rx_packets[trafic_q]++;

							duplicate_skb->dev = other_dev;
							duplicate_skb->ip_summed = CHECKSUM_NONE;
							duplicate_skb->protocol = eth_type_trans(duplicate_skb, other_dev);

							SLSI_NET_DBG4(other_dev, SLSI_RX, "pass %u bytes to local stack\n", duplicate_skb->len);
							netif_receive_skb(duplicate_skb);
						}
					}
				}
			}
		}
#endif
		/* SoftAP VLAN traffic */
		if (ndev_vif->vif_type == FAPI_VIFTYPE_AP && sdev->num_ap_vlan) {
			struct ethhdr *ehdr = (struct ethhdr *)(rx_skb->data);

			/* When VLAN is enabled, send packet to corresponding VLAN interface */
			slsi_is_guest_network(sdev, dev, ehdr->h_source, &vlan_dev);
			if (!vlan_dev) {
				SLSI_DBG3(sdev, SLSI_RX,
					  "No VLAN devices forund. Drop unicast. " MACSTR ", proto=0x%.4X\n",
					  MAC2STR(ehdr->h_dest), be16_to_cpu(ehdr->h_proto));
				consume_skb(rx_skb);
				continue;
			}
			vlan_ndev_vif = (struct netdev_vif *)netdev_priv(vlan_dev);
			if (!vlan_ndev_vif) {
				vlan_dev = NULL;
				consume_skb(rx_skb);
				continue;
			}
		}

		if (peer) {
			peer->sinfo.rx_bytes += rx_skb->len;
		}

		if (vlan_dev && vlan_ndev_vif) {
			to_dev = vlan_dev;
			to_ndev_vif = vlan_ndev_vif;
		} else {
			to_dev = dev;
			to_ndev_vif = ndev_vif;
		}

		to_dev->stats.rx_packets++;
		to_dev->stats.rx_bytes += rx_skb->len;
		to_ndev_vif->rx_packets[trafic_q]++;

#ifdef CONFIG_SCSC_WLAN_STA_ENHANCED_ARP_DETECT
	if (!to_ndev_vif->enhanced_arp_stats.is_duplicate_addr_detected) {
		u8 *frame = rx_skb->data + 12; /* frame points to packet type */
		u16 packet_type = frame[0] << 8 | frame[1];

		if (packet_type == ETH_P_ARP) {
			frame = frame + 2; /* ARP packet */
			/*match source IP address in ARP with the DUT Ip address*/
			if ((frame[SLSI_ARP_SRC_IP_ADDR_OFFSET] == (to_ndev_vif->ipaddress & 255)) &&
			    (frame[SLSI_ARP_SRC_IP_ADDR_OFFSET + 1] == ((to_ndev_vif->ipaddress >>  8U) & 255)) &&
			    (frame[SLSI_ARP_SRC_IP_ADDR_OFFSET + 2] == ((to_ndev_vif->ipaddress >> 16U) & 255)) &&
			    (frame[SLSI_ARP_SRC_IP_ADDR_OFFSET + 3] == ((to_ndev_vif->ipaddress >> 24U) & 255)) &&
			    !SLSI_IS_GRATUITOUS_ARP(frame) &&
			    !SLSI_ETHER_EQUAL(to_dev->dev_addr, frame + 8)) /*if src MAC = DUT MAC */
				to_ndev_vif->enhanced_arp_stats.is_duplicate_addr_detected = 1;
		}
	}

	if (to_ndev_vif->enhanced_arp_detect_enabled && (to_ndev_vif->vif_type == FAPI_VIFTYPE_STATION)) {
		u8 *frame = rx_skb->data + 12; /* frame points to packet type */
		u16 packet_type = frame[0] << 8 | frame[1];
		u16 arp_opcode;

		if (packet_type == ETH_P_ARP) {
			frame = frame + 2; /* ARP packet */
			arp_opcode = frame[SLSI_ARP_OPCODE_OFFSET] << 8 | frame[SLSI_ARP_OPCODE_OFFSET + 1];
			/* check if sender ip = gateway ip and it is an ARP response */
			if ((arp_opcode == SLSI_ARP_REPLY_OPCODE) &&
			    !SLSI_IS_GRATUITOUS_ARP(frame) &&
			    !memcmp(&frame[SLSI_ARP_SRC_IP_ADDR_OFFSET], &to_ndev_vif->target_ip_addr, 4)) {
				to_ndev_vif->enhanced_arp_stats.arp_rsp_count_to_netdev++;
				to_ndev_vif->enhanced_arp_stats.arp_rsp_rx_count_by_upper_mac++;
			}
		}
	}
#endif

		rx_skb->dev = to_dev;
		rx_skb->ip_summed = CHECKSUM_NONE;
		rx_skb->protocol = eth_type_trans(rx_skb, to_dev);

		slsi_traffic_mon_event_rx(sdev, to_dev, rx_skb);

		SLSI_NET_DBG4(to_dev, SLSI_RX, "pass %u bytes to local stack\n", rx_skb->len);
#ifdef CONFIG_SCSC_WLAN_RX_NAPI_GRO
		read_lock_bh(&to_ndev_vif->gro_lock);
		if (to_ndev_vif->gro_enabled == SLSI_GRO_ENABLED) {
			drop_proto = rx_skb->protocol;
			if (ctx_napi) {
#ifndef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
				napi_gro_receive(&sdev->hip.hip_priv->napi, rx_skb);
#else
				struct napi_struct *napi = NULL;
#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
				read_lock_bh(&ndev_vif->netif_napi_lock);
				if (ndev_vif->use_netif_napi && slsi_skb_cb_get(rx_skb)->is_netif_napi)
					napi = &ndev_vif->rx_data_napi;
#endif
				if (napi)
					napi_gro_receive(napi, rx_skb);
				else
					netif_receive_skb(rx_skb);
#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
				read_unlock_bh(&ndev_vif->netif_napi_lock);
#endif
#endif
			} else {
				if (netif_receive_skb(rx_skb) == NET_RX_DROP)
					SLSI_NET_WARN(to_dev, "Packet is dropped. Protocol=%hx\n", ntohs(drop_proto));
			}
		} else {
			netif_receive_skb(rx_skb);
		}
		read_unlock_bh(&to_ndev_vif->gro_lock);
#else /* #ifdef CONFIG_SCSC_WLAN_RX_NAPI_GRO */
		netif_receive_skb(rx_skb);
#endif
		slsi_wake_lock_timeout(&sdev->wlan_wl_ma, msecs_to_jiffies(SLSI_RX_WAKELOCK_TIME));
	}
}

#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
void slsi_rx_data_ind(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
#else
static void slsi_rx_data_ind(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
#endif
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_skb_cb *skb_cb;
	struct slsi_peer *peer = NULL;
	struct ethhdr *eth_hdr;
	bool delayed = (fapi_get_u16(skb, u.ma_unitdata_ind.configuration_option) & FAPI_OPTION_DELAYED);
	bool last_pkt = (fapi_get_u16(skb, u.ma_unitdata_ind.configuration_option) & FAPI_OPTION_LAST);

	skb = slsi_parse_and_pull_ma_unitdata_ind_signal(sdev, skb);
	if (!skb)
		return;

	skb_cb = (struct slsi_skb_cb *)skb->cb;
	/* pass the data up if the VIF type is Monitor */
	if (ndev_vif->vif_type == FAPI_VIFTYPE_MONITOR) {
		skb_reset_mac_header(skb);
		skb->dev = dev;
		skb->ip_summed = CHECKSUM_UNNECESSARY;
		skb->pkt_type = PACKET_OTHERHOST;
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 1, 0))
		netif_rx(skb);
#else
		netif_rx_ni(skb);
#endif
		return;
	}

	if (slsi_get_msdu_frame(dev, skb)) {
		WLBT_WARN_ON(1);
		kfree_skb(skb);
		return;
	}
	eth_hdr = (struct ethhdr *)skb->data;
	/* Populate wake reason stats here */
	if (unlikely(slsi_skb_cb_get(skb)->wakeup)) {
		schedule_work(&sdev->wakeup_time_work);
		skb->mark = SLSI_WAKEUP_PKT_MARK;
		slsi_rx_update_wake_stats(sdev, eth_hdr, skb->len, skb);
	}

	if (delayed && last_pkt) {
		sdev->last_delayd_pkt.pkt_size = (skb->len - fapi_get_siglen(skb) > MAX_LAST_DELAYD_PKT_SIZE) ?
						 MAX_LAST_DELAYD_PKT_SIZE : skb->len - fapi_get_siglen(skb);
		if (sdev->last_delayd_pkt.pkt_size)
			memcpy(sdev->last_delayd_pkt.pkt, eth_hdr, sdev->last_delayd_pkt.pkt_size);
	} else if (!delayed && slsi_skb_cb_get(skb)->wakeup) {
		sdev->last_delayd_pkt.pkt_size = (skb->len - fapi_get_siglen(skb) > MAX_LAST_DELAYD_PKT_SIZE) ?
						 MAX_LAST_DELAYD_PKT_SIZE : skb->len - fapi_get_siglen(skb);

		if (sdev->last_delayd_pkt.pkt_size)
			memcpy(sdev->last_delayd_pkt.pkt, eth_hdr, sdev->last_delayd_pkt.pkt_size);

		queue_work(sdev->device_wq, &sdev->delayed_wakeup_work);
	}

	SLSI_NET_DBG4(dev, SLSI_RX,
		      "ma_unitdata_ind(ifnum:%d, dest:" MACSTR ", src:" MACSTR ", tid:%d, seq:%d, cipher:%d, discard:0x%X, is_amsdu:%d, is_tdls:%d delayed:%d last:%d\n",
		      ndev_vif->ifnum,
		      MAC2STR(eth_hdr->h_dest),
		      MAC2STR(eth_hdr->h_source),
		      skb_cb->tid,
		      skb_cb->seq_num,
		      skb_cb->is_ciphered,
		      skb_cb->discard,
		      skb_cb->is_amsdu,
		      skb_cb->is_tdls, delayed, last_pkt);

	peer = slsi_get_peer_from_mac(sdev, dev, eth_hdr->h_source);
	if (!peer) {
		SLSI_NET_WARN(dev, "Packet dropped (no peer records)\n");
		/* Race in Data plane (Shows up in fw test mode) */
		kfree_skb(skb);
		return;
	}

	/* discard data frames if received before key negotiations are completed */
	if (ndev_vif->vif_type == FAPI_VIFTYPE_AP && peer->connected_state != SLSI_STA_CONN_STATE_CONNECTED) {
		SLSI_NET_WARN(dev, "Packet dropped (peer connection not complete (state:%u))\n", peer->connected_state);
		kfree_skb(skb);
		return;
	}

	/* skip BA reorder if the destination address is Multicast */
	if (ndev_vif->vif_type == FAPI_VIFTYPE_STATION && (is_multicast_ether_addr(eth_hdr->h_dest))) {
		/* Skip BA reorder and pass the frames Up */
		SLSI_NET_DBG2(dev, SLSI_RX, "Multicast/Broadcast packet received in STA mode(seq: %d) skip BA\n", skb_cb->seq_num);
		slsi_rx_data_deliver_skb(sdev, dev, skb, false);
		return;
	}

	/* When TDLS connection has just been closed a few last frame may still arrive from the closed connection.
	 * This frames must not be injected in to the block session with the AP as the sequence numbers are different
	 * that will confuse the BA process. Therefore we have to skip BA for those frames.
	 */
	if (ndev_vif->vif_type == FAPI_VIFTYPE_STATION && peer->aid < SLSI_TDLS_PEER_INDEX_MIN && skb_cb->is_tdls) {
		if (printk_ratelimit())
			SLSI_NET_WARN(dev, "Packet received from TDLS but no TDLS exists (seq: 0x%x) Skip BA\n", skb_cb->seq_num);

		/* Skip BA reorder and pass the frames Up */
		slsi_rx_data_deliver_skb(sdev, dev, skb, false);
		return;
	}

	/* TDLS is enabled for the PEER but still packet is received through the AP. Process this packet with the AP PEER */
	if (ndev_vif->vif_type == FAPI_VIFTYPE_STATION && peer->aid >= SLSI_TDLS_PEER_INDEX_MIN && !skb_cb->is_tdls) {
		SLSI_NET_DBG2(dev, SLSI_TDLS, "Packet received from TDLS peer through the AP(seq: 0x%x)\n", skb_cb->seq_num);
		peer = slsi_get_peer_from_qs(sdev, dev, SLSI_STA_PEER_QUEUESET);
		if (!peer) {
			SLSI_NET_WARN(dev, "Packet dropped (AP peer not found)\n");
			kfree_skb(skb);
			return;
		}
	}

	/* If frame belongs to a negotiated BA, BA will consume the frame */
	if (slsi_ba_check(peer, skb_cb->tid))
		if (!slsi_ba_process_frame(dev, peer, skb, skb_cb->seq_num, skb_cb->tid))
			return;

	/* store the SN even when BA agreement is not setup yet */
	slsi_ba_store_sn(dev, peer, skb);

	/* store the PN even when BA agreement is not setup yet */
	slsi_ba_replay_store_pn(dev, peer, skb);

	/* Pass to next receive process */
	slsi_rx_data_deliver_skb(sdev, dev, skb, false);
}

static inline void slsi_rx_without_netif_napi(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);

	slsi_debug_frame(sdev, dev, skb, "RX");
	switch (fapi_get_u16(skb, id)) {
	case MA_BLOCKACKREQ_IND:
		slsi_rx_ma_blockack_ind(sdev, dev, skb);

		/* SKBs in a BA session are not passed yet */
		slsi_spinlock_lock(&ndev_vif->ba_lock);
		if (atomic_read(&ndev_vif->ba_flush)) {
			atomic_set(&ndev_vif->ba_flush, 0);
			slsi_ba_process_complete(dev, true);
		}
		slsi_spinlock_unlock(&ndev_vif->ba_lock);
		break;
	case MA_UNITDATA_IND:
		slsi_rx_data_ind(sdev, dev, skb);

		/* SKBs in a BA session are not passed yet */
		slsi_spinlock_lock(&ndev_vif->ba_lock);
		if (atomic_read(&ndev_vif->ba_flush)) {
			atomic_set(&ndev_vif->ba_flush, 0);
			slsi_ba_process_complete(dev, true);
		}
		slsi_spinlock_unlock(&ndev_vif->ba_lock);
		break;
	default:
		SLSI_DBG1(sdev, SLSI_RX, "Unexpected Data: 0x%.4x\n", fapi_get_sigid(skb));
		kfree_skb(skb);
		break;
	}
}

static int slsi_rx_napi_process(struct slsi_dev *sdev, struct sk_buff *skb)
{
	struct net_device *dev;
	struct netdev_vif *ndev_vif;
	u16 vif;
	u16 ifnum;

	vif = fapi_get_vif(skb);

	ifnum = slsi_get_ifnum_by_vifid(sdev, vif);

	if (ifnum > CONFIG_SCSC_WLAN_MAX_INTERFACES) {
		SLSI_WARN(sdev, "Invalid Ifnum. vif_index:%d sig_id:0x%4X \n", vif, fapi_get_sigid(skb));
		kfree_skb(skb);
		return 0;
	}

	rcu_read_lock();
#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
	if (ifnum >= SLSI_NAN_DATA_IFINDEX_START &&
	    (fapi_get_sigid(skb) == MA_UNITDATA_IND || fapi_get_sigid(skb) == MA_BLOCKACKREQ_IND)) {
		dev = slsi_nan_get_netdev_rcu(sdev, skb);
		if (invalid_mac_to_netdev_panic && !dev) {
			SLSI_ERR(sdev, "invalid MAC in SKB (SKB:0x%X)\n", slsi_skb_cb_get(skb)->skb_dma_addr);
			SLSI_FW_BUG_ON_WQ(sdev, 1);
		}
	} else {
		dev = slsi_get_netdev_rcu(sdev, ifnum);
	}
#else
	dev = slsi_get_netdev_rcu(sdev, ifnum);
#endif
	if (!dev) {
		SLSI_ERR(sdev, "netdev(%d) No longer exists\n", ifnum);
		rcu_read_unlock();
		return -EINVAL;
	}
	rcu_read_unlock();

	ndev_vif = netdev_priv(dev);
	if (!ndev_vif->activated) {
		SLSI_NET_INFO(dev, "Packet dropped (vif:%d is not activated)\n", vif);
		kfree_skb(skb);
		return 0;
	}

#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
	/* hip5 NAPI instance should be used after netif napi queue are totally drained
	 * because of BA OoO when threaded NAPI is switched off.
	 */
	if (!ndev_vif->use_netif_napi && skb_queue_len_lockless(&ndev_vif->rx_data_q) == 0) {
		slsi_rx_without_netif_napi(sdev, dev, skb);
	} else {
		slsi_skb_cb_get(skb)->is_netif_napi = true;
		skb_queue_tail(&ndev_vif->rx_data_q, skb);
		napi_schedule(&ndev_vif->rx_data_napi);
	}
#else
	slsi_rx_without_netif_napi(sdev, dev, skb);
#endif
	return 0;
}

static int sap_ma_rx_handler(struct slsi_dev *sdev, struct sk_buff *skb)
{
	int ret = -EINVAL;
#ifdef CONFIG_SCSC_SMAPPER
	u16 sig_len;
	u32 err;
#endif

	switch (fapi_get_sigid(skb)) {
	case MA_BLOCKACKREQ_IND:
		return slsi_rx_napi_process(sdev, skb);
	case MA_UNITDATA_IND:
#ifdef CONFIG_SCSC_SMAPPER
		/* Check SMAPPER to nullify entry*/
		if (slsi_skb_cb_get(skb)->smapper_linked) {
			sig_len = fapi_get_siglen(skb);
			skb_pull(skb, sig_len);
			err = slsi_hip_consume_smapper_entry(sdev, skb);
			skb_push(skb, sig_len);
			if (err)
				return err;
		}
#endif
#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
		slsi_skb_cb_get(skb)->is_netif_napi = false;
#endif
		spin_lock_bh(&sap_ma_lock);
		ret = slsi_rx_napi_process(sdev, skb);
		spin_unlock_bh(&sap_ma_lock);
		return ret;
	default:
		break;
	}
	SLSI_ERR_NODEV("Shouldn't be getting here!\n");
	return ret;
}

/* Adjust the scod value and flow control appropriately. */
#ifdef CONFIG_SCSC_WLAN_TX_API
static int sap_ma_txdone(struct slsi_dev *sdev, u32 colour, bool more)
{
	return slsi_tx_done(sdev, colour, more);
}
#endif

int sap_ma_init(void)
{
	SLSI_INFO_NODEV("Registering SAP\n");
	slsi_hip_sap_register(&sap_ma);
	return 0;
}

int sap_ma_deinit(void)
{
	SLSI_INFO_NODEV("Unregistering SAP\n");
	slsi_hip_sap_unregister(&sap_ma);
	return 0;
}

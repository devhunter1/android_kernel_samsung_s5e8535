// SPDX-License-Identifier: GPL-2.0+
#include <kunit/test.h>

#include "kunit-common.h"
#include "kunit-mock-misc.h"
#include "kunit-mock-netif.h"
#include "kunit-mock-traffic_monitor.h"
#include "kunit-mock-kernel.h"
#include "kunit-mock-mgt.h"
#include "kunit-mock-ba.h"
#include "kunit-mock-ba_replay.h"
#include "kunit-mock-txbp.h"
#include "kunit-mock-hip.h"
#include "kunit-mock-local_packet_capture.h"
#include "../sap_ma.c"

static void test_sap_ma_notifier(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);

	KUNIT_EXPECT_EQ(test, 0, sap_ma_notifier(sdev, SCSC_WIFI_STOP));
	KUNIT_EXPECT_EQ(test, 0, sap_ma_notifier(sdev, SCSC_WIFI_FAILURE_RESET));
}

static void test_negative_sap_ma_notifier(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);

	KUNIT_EXPECT_EQ(test, -EIO, sap_ma_notifier(sdev, SCSC_MAX_NOTIFIER));
}

static void test_sap_ma_version_supported(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, 0, sap_ma_version_supported(0x0000));
}

static void test_negative_sap_ma_version_supported(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, -EINVAL, sap_ma_version_supported(0x1234));
}

static void test_slsi_rx_check_mc_addr_regd(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct ethhdr *ehdr = kunit_kzalloc(test, sizeof(struct ethhdr), GFP_KERNEL);

	ndev_vif->sta.regd_mc_addr_count = 1;
	KUNIT_EXPECT_EQ(test, true, slsi_rx_check_mc_addr_regd(sdev, dev, ehdr));
}

static void test_negative_slsi_rx_check_mc_addr_regd(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct ethhdr *ehdr = kunit_kzalloc(test, sizeof(struct ethhdr), GFP_KERNEL);

	ndev_vif->sta.regd_mc_addr_count = 0;
	KUNIT_EXPECT_EQ(test, false, slsi_rx_check_mc_addr_regd(sdev, dev, ehdr));
}

static void test_slsi_rx_amsdu_deaggregate(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct sk_buff *skb;
	struct sk_buff_head *msdu_list = kunit_kzalloc(test, sizeof(struct sk_buff_head), GFP_KERNEL);
	struct msduhdr *msdu_hdr = kunit_kzalloc(test, sizeof(struct msduhdr) + 64, GFP_KERNEL);
	struct slsi_skb_cb *skb_cb;

	__skb_queue_head_init(msdu_list);

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN,
			 ETH_ALEN * 2 + 2 + LLC_SNAP_HDR_LEN + 2);
	skb_pull(skb, fapi_sig_size(ma_unitdata_ind));
	msdu_hdr->len = cpu_to_be16(LLC_SNAP_HDR_LEN + 1);
	skb_put_data(skb, msdu_hdr, ETH_ALEN * 2 + 2 + LLC_SNAP_HDR_LEN + 2);
	KUNIT_EXPECT_EQ(test, 0, slsi_rx_amsdu_deaggregate(dev, skb, msdu_list));
	kfree_skb(skb);
}

static void test_negative_slsi_rx_amsdu_deaggregate(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct sk_buff *skb;
	struct sk_buff_head *msdu_list = kunit_kzalloc(test, sizeof(struct sk_buff_head), GFP_KERNEL);
	struct msduhdr *msdu_hdr = kunit_kzalloc(test, sizeof(struct msduhdr) + 64, GFP_KERNEL);
	struct slsi_skb_cb *skb_cb;

	__skb_queue_head_init(msdu_list);

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	skb_pull(skb, fapi_sig_size(ma_unitdata_ind));
	skb_put_data(skb, msdu_hdr, ETH_ALEN * 2);
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_rx_amsdu_deaggregate(dev, skb, msdu_list));

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	skb_pull(skb, fapi_sig_size(ma_unitdata_ind));
	msdu_hdr->len = cpu_to_be16(LLC_SNAP_HDR_LEN - 1);
	skb_put_data(skb, msdu_hdr, ETH_ALEN * 2 + 2);
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_rx_amsdu_deaggregate(dev, skb, msdu_list));

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	skb_pull(skb, fapi_sig_size(ma_unitdata_ind));
	msdu_hdr->len = cpu_to_be16(LLC_SNAP_HDR_LEN);
	skb_put_data(skb, msdu_hdr, ETH_ALEN * 2 + 2);
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_rx_amsdu_deaggregate(dev, skb, msdu_list));

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	skb_cb = slsi_skb_cb_get(skb);
	skb_cb->discard = 1;
	skb_pull(skb, fapi_sig_size(ma_unitdata_ind));
	msdu_hdr->len = cpu_to_be16(LLC_SNAP_HDR_LEN + 1);
	skb_put_data(skb, msdu_hdr, ETH_ALEN * 2 + 2 + LLC_SNAP_HDR_LEN);
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_rx_amsdu_deaggregate(dev, skb, msdu_list));
	kfree_skb(skb);
}

static void test_slsi_rx_check_opt_out_packet(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct sk_buff *skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, 0, 10);
	struct ethhdr *ehdr;
	u8 mac[ETH_ALEN] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
	u8 *frame;

	skb->data[sizeof(struct ethhdr)] = SLSI_ARP_REQUEST_OPCODE;
	skb->data[sizeof(struct ethhdr) + 1] = 0;
	ehdr = (struct ethhdr *)skb->data;
	memcpy(ehdr->h_dest, mac, ETH_ALEN);
	slsi_rx_check_opt_out_packet(sdev, dev, skb);

#ifdef __BIG_ENDIAN
	//not broad but multi
	ehdr->h_dest[1] = 0x01;
	slsi_rx_check_opt_out_packet(sdev, dev, skb);

	//neither broad nor multi
	ehdr->h_test[1] = 0x00;
	slsi_rx_check_opt_out_packet(sdev, dev, skb);
#else
	//not broad but multi
	ehdr->h_dest[0] = 0x01;
	slsi_rx_check_opt_out_packet(sdev, dev, skb);

	//neither broad nor multi
	ehdr->h_dest[0] = 0x00;
	slsi_rx_check_opt_out_packet(sdev, dev, skb);
#endif
	frame = skb->data + sizeof(struct ethhdr);
	frame[SLSI_ARP_OPCODE_OFFSET + 1] = 1;
	ehdr->h_proto = cpu_to_be16(ETH_P_ARP);
	slsi_rx_check_opt_out_packet(sdev, dev, skb);
	kfree_skb(skb);
}

static void test_slsi_parse_and_pull_ma_unitdata_ind_signal(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct sk_buff *skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, 0, 10);
	struct slsi_skb_cb *skb_cb = slsi_skb_cb_get(skb);

	KUNIT_EXPECT_PTR_EQ(test, skb, (struct sk_buff *)slsi_parse_and_pull_ma_unitdata_ind_signal(sdev, skb));
	kfree_skb(skb);

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, 0, 10);
	skb_cb = slsi_skb_cb_get(skb);
	KUNIT_EXPECT_PTR_EQ(test, skb, slsi_parse_and_pull_ma_unitdata_ind_signal(sdev, skb));
	kfree_skb(skb);
}

static void test_negative_slsi_parse_and_pull_ma_unitdata_ind_signal(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct sk_buff *skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, 0, 10);
	struct slsi_skb_cb *skb_cb = slsi_skb_cb_get(skb);

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, 0, 10);
	skb_cb = slsi_skb_cb_get(skb);

#ifdef CONFIG_SCSC_SMAPPER
	skb_cb->smapper_linked = true;
#endif
	KUNIT_EXPECT_PTR_NE(test, NULL, slsi_parse_and_pull_ma_unitdata_ind_signal(sdev, skb));
	kfree_skb(skb);
}

static void test_slsi_get_msdu_frame(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct sk_buff *skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, 0, 10);
	struct slsi_skb_cb *skb_cb = slsi_skb_cb_get(skb);
	struct ieee80211_hdr *hdr;

	hdr = (struct ieee80211_hdr *)skb->data;
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_get_msdu_frame(dev, skb));

	hdr->frame_control = cpu_to_le16(IEEE80211_FTYPE_DATA | IEEE80211_STYPE_QOS_DATA | IEEE80211_FCTL_ORDER);
	skb_cb->is_ciphered = 1;
	KUNIT_EXPECT_EQ(test, 0, slsi_get_msdu_frame(dev, skb));
	kfree_skb(skb);
}

static void test_negative_slsi_get_msdu_frame(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct sk_buff *skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, 0, 10);
	struct slsi_skb_cb *skb_cb = slsi_skb_cb_get(skb);
	struct ieee80211_hdr *hdr;

	hdr = (struct ieee80211_hdr *)skb->data;
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_get_msdu_frame(dev, skb));
	kfree_skb(skb);
}

static void test_slsi_rx_data_deliver_skb(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct sk_buff *skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	struct slsi_skb_cb *skb_cb = slsi_skb_cb_get(skb);
	struct ethhdr *ehdr;
	u8 mac[ETH_ALEN] = { 0x0FF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
	u8 dev_addr[ETH_ALEN] = { 0x01, 0x01, 0x01, 0x01, 0x01, 0x00 };
	u8 multi_addr[ETH_ALEN] = { 0x01, 0x00, 0x5e, 0x01, 0x02, 0x03 };

	ehdr = (struct ethhdr *)skb->data;
	slsi_rx_data_deliver_skb(sdev, dev, skb, 0);

	ndev_vif->vif_type = FAPI_VIFTYPE_STATION;
	ndev_vif->peer_sta_record[SLSI_STA_PEER_QUEUESET] = kunit_kzalloc(test, sizeof(struct slsi_peer), GFP_KERNEL);
	ndev_vif->peer_sta_record[SLSI_STA_PEER_QUEUESET]->valid = true;

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	ehdr = (struct ethhdr *)skb->data;
	skb_cb = slsi_skb_cb_get(skb);
	skb_cb->is_amsdu = true;
	slsi_rx_data_deliver_skb(sdev, dev, skb, 0);
	kfree_skb(skb);

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	ehdr = (struct ethhdr *)skb->data;
	skb_cb = slsi_skb_cb_get(skb);
	skb_cb->discard = true;
	slsi_rx_data_deliver_skb(sdev, dev, skb, 0);

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	ehdr = (struct ethhdr *)skb->data;
	skb_cb = slsi_skb_cb_get(skb);
	skb_cb->wakeup = true;
	memcpy(ehdr->h_dest, mac, ETH_ALEN);
	memset(ehdr->h_source, 0x01, ETH_ALEN);
	dev->dev_addr = ehdr->h_source;
	slsi_rx_data_deliver_skb(sdev, dev, skb, 0);

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	ehdr = (struct ethhdr *)skb->data;
	dev->dev_addr = dev_addr;
	memcpy(ehdr->h_dest, mac, ETH_ALEN);
	ndev_vif->vif_type = FAPI_VIFTYPE_AP;
	ndev_vif->peer_sta_records = 1;
	memcpy(ndev_vif->peer_sta_record[0]->address, ehdr->h_source, ETH_ALEN);
	slsi_rx_data_deliver_skb(sdev, dev, skb, 0);
	kfree_skb(skb);

	ndev_vif->peer_sta_record[0] = kunit_kzalloc(test, sizeof(struct slsi_peer), GFP_KERNEL);
	ndev_vif->peer_sta_record[0]->valid = true;
	ndev_vif->peer_sta_record[0]->authorized = true;
	memcpy(ndev_vif->peer_sta_record[0]->address, mac, ETH_ALEN);
	ndev_vif->peer_sta_records = 1;
	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	ehdr = (struct ethhdr *)skb->data;
	skb_cb = slsi_skb_cb_get(skb);
	skb_cb->is_amsdu = true;
	memcpy(ehdr->h_dest, mac, ETH_ALEN);
	ehdr->h_dest[0] = 0x00;		//not multi
	memcpy(ehdr->h_source, mac, ETH_ALEN);
	ndev_vif->vif_type = FAPI_VIFTYPE_AP;
	slsi_rx_data_deliver_skb(sdev, dev, skb, 0);
	kfree_skb(skb);

	ndev_vif->peer_sta_record[0] = kunit_kzalloc(test, sizeof(struct slsi_peer), GFP_KERNEL);
	ndev_vif->peer_sta_record[0]->valid = true;
	ndev_vif->peer_sta_record[0]->authorized = true;
	memcpy(ndev_vif->peer_sta_record[0]->address, mac, ETH_ALEN);
	ndev_vif->peer_sta_records = 1;
	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	ehdr = (struct ethhdr *)skb->data;
	skb_cb = slsi_skb_cb_get(skb);
	skb_cb->is_amsdu = false;
	skb_cb->discard = false;
	memcpy(ehdr->h_dest, mac, ETH_ALEN);
	ehdr->h_dest[0] = 0x00;		//not multi
	memcpy(ehdr->h_source, mac, ETH_ALEN);
	ndev_vif->vif_type = FAPI_VIFTYPE_AP;
	slsi_rx_data_deliver_skb(sdev, dev, skb, 0);
	kfree_skb(skb);

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	ehdr = (struct ethhdr *)skb->data;
	ehdr->h_dest[0] = 0x00;		//not multi
	dev->dev_addr = dev_addr;
	memcpy(ehdr->h_dest, mac, ETH_ALEN);
	ndev_vif->vif_type = FAPI_VIFTYPE_AP;
	ndev_vif->peer_sta_records = 1;
	memcpy(ndev_vif->peer_sta_record[0]->address, ehdr->h_source, ETH_ALEN);
	sdev->hip.hip_priv = kunit_kzalloc(test, sizeof(struct hip_priv), GFP_KERNEL);
	sdev->hip.hip_priv->bh_dat = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	sdev->num_ap_vlan = 1;
	slsi_rx_data_deliver_skb(sdev, dev, skb, 1);
	kfree_skb(skb);

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NAN_DATA_IFINDEX_START, 128);
	ehdr = (struct ethhdr *)skb->data;
	dev->dev_addr = dev_addr;
	memcpy(ehdr->h_dest, multi_addr, ETH_ALEN);
	ndev_vif->ifnum = 10;
	ndev_vif->vif_type = FAPI_VIFTYPE_NAN;
	ndev_vif->peer_sta_records = 1;
	memcpy(ndev_vif->peer_sta_record[0]->address, ehdr->h_source, ETH_ALEN);
	sdev->hip.hip_priv = kunit_kzalloc(test, sizeof(struct hip_priv), GFP_KERNEL);
	sdev->hip.hip_priv->bh_dat = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	sdev->num_ap_vlan = 1;
	slsi_rx_data_deliver_skb(sdev, dev, skb, 1);
	kfree_skb(skb);

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NAN_DATA_IFINDEX_START, 128);
	ehdr = (struct ethhdr *)skb->data;
	dev->dev_addr = dev_addr;
	memcpy(ehdr->h_dest, multi_addr, ETH_ALEN);
	memcpy(ehdr->h_source, multi_addr, ETH_ALEN);
	ndev_vif->ifnum = 10;
	ndev_vif->vif_type = FAPI_VIFTYPE_NAN;
	ndev_vif->peer_sta_records = 1;
	memcpy(ndev_vif->peer_sta_record[0]->address, ehdr->h_source, ETH_ALEN);
	sdev->hip.hip_priv = kunit_kzalloc(test, sizeof(struct hip_priv), GFP_KERNEL);
	sdev->hip.hip_priv->bh_dat = kunit_kzalloc(test, sizeof(struct bh_struct), GFP_KERNEL);
	sdev->num_ap_vlan = 1;
	sdev->netdev[11] = kunit_kzalloc(test, sizeof(struct net_device), GFP_KERNEL);
	ndev_vif = netdev_priv(sdev->netdev[11]);
	ndev_vif->peer_sta_record[0] = kunit_kzalloc(test, sizeof(struct slsi_peer), GFP_KERNEL);
	ndev_vif->peer_sta_record[0]->valid = true;
	memcpy(ndev_vif->peer_sta_record[0]->address, multi_addr, ETH_ALEN);
	slsi_rx_data_deliver_skb(sdev, dev, skb, 1);
	kfree_skb(skb);
}

static void test_slsi_rx_data_ind(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct sk_buff *skb;
	struct slsi_skb_cb *skb_cb;
	struct ethhdr *eth_hdr;
	struct ieee80211_hdr *hdr;

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	skb_cb = slsi_skb_cb_get(skb);
	skb_cb->wakeup = true;
	eth_hdr = (struct ethhdr *)skb->data;
	hdr = (struct ieee80211_hdr *)skb->data;
	hdr->frame_control = cpu_to_le16(IEEE80211_FTYPE_DATA);
	slsi_rx_data_ind(sdev, dev, skb);

	ndev_vif->vif_type = FAPI_VIFTYPE_AP;
	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	skb_cb = slsi_skb_cb_get(skb);
	eth_hdr = (struct ethhdr *)skb->data;
	skb_reserve(skb, 100);
	hdr = (struct ieee80211_hdr *)skb->data;
	hdr->frame_control = cpu_to_le16(IEEE80211_FTYPE_DATA);
	skb_push(skb, fapi_get_siglen(skb));
	ndev_vif->peer_sta_record[SLSI_STA_PEER_QUEUESET] = kunit_kzalloc(test, sizeof(struct slsi_peer), GFP_KERNEL);
	ndev_vif->peer_sta_record[SLSI_STA_PEER_QUEUESET]->valid = true;
	memcpy(ndev_vif->peer_sta_record[SLSI_STA_PEER_QUEUESET]->address, eth_hdr->h_source, ETH_ALEN);
	slsi_rx_data_ind(sdev, dev, skb);

	ndev_vif->peer_sta_record[SLSI_STA_PEER_QUEUESET]->valid = true;
	memcpy(ndev_vif->peer_sta_record[SLSI_STA_PEER_QUEUESET]->address, eth_hdr->h_source, ETH_ALEN);
	ndev_vif->vif_type = FAPI_VIFTYPE_STATION;
	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	skb_cb = slsi_skb_cb_get(skb);
	skb_reserve(skb, 100);
	eth_hdr = (struct ethhdr *)skb->data;
	hdr = (struct ieee80211_hdr *)skb->data;
	hdr->frame_control = cpu_to_le16(IEEE80211_FTYPE_DATA);
	skb_push(skb, fapi_get_siglen(skb));
	ndev_vif->peer_sta_record[SLSI_STA_PEER_QUEUESET]->valid = true;
	memcpy(ndev_vif->peer_sta_record[SLSI_STA_PEER_QUEUESET]->address, eth_hdr->h_source, ETH_ALEN);
	slsi_rx_data_ind(sdev, dev, skb);

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	skb_cb = slsi_skb_cb_get(skb);
	skb_cb->is_tdls = false;
	skb_reserve(skb, 100);
	eth_hdr = (struct ethhdr *)skb->data;
	hdr = (struct ieee80211_hdr *)skb->data;
	hdr->frame_control = cpu_to_le16(IEEE80211_FTYPE_DATA | IEEE80211_FCTL_FROMDS);
	skb_push(skb, fapi_get_siglen(skb));
	ndev_vif->peer_sta_record[SLSI_STA_PEER_QUEUESET]->valid = true;
	ndev_vif->peer_sta_record[SLSI_STA_PEER_QUEUESET]->aid = SLSI_TDLS_PEER_INDEX_MIN;
	memcpy(ndev_vif->peer_sta_record[SLSI_STA_PEER_QUEUESET]->address, eth_hdr->h_source, ETH_ALEN);
	slsi_rx_data_ind(sdev, dev, skb);

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, SLSI_NET_INDEX_WLAN, 128);
	ndev_vif->vif_type = FAPI_VIFTYPE_MONITOR;
	slsi_rx_data_ind(sdev, dev, skb);
	kfree_skb(skb);
}

static void test_slsi_rx_napi_process(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct sk_buff *skb;

#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
	skb_queue_head_init(&ndev_vif->rx_data_q);
#endif
	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, 16, 10);
	KUNIT_EXPECT_EQ(test, 0, slsi_rx_napi_process(sdev, skb));
	kfree_skb(skb);

	//to make ieee80211_is_data() returns true
	fapi_append_data_u16(skb, IEEE80211_FTYPE_DATA);

	//to get valid peer through slsi_get_peer_from_mac()
	ndev_vif->vif_type = FAPI_VIFTYPE_STATION;
	ndev_vif->peer_sta_record[SLSI_STA_PEER_QUEUESET] = kunit_kzalloc(test, sizeof(struct slsi_peer), GFP_KERNEL);
	ndev_vif->peer_sta_record[SLSI_STA_PEER_QUEUESET]->valid = true;

	((struct fapi_vif_signal_header *)(skb)->data)->vif = SLSI_NET_INDEX_WLAN;
	ndev_vif->activated = true;
	sdev->vif_netdev_id_map[SLSI_NET_INDEX_WLAN] = SLSI_NET_INDEX_WLAN;
	sdev->netdev[SLSI_NET_INDEX_WLAN] = dev;
	KUNIT_EXPECT_EQ(test, 0, slsi_rx_napi_process(sdev, skb));

	kfree_skb(skb);
}

static void test_negative_slsi_rx_napi_process(struct kunit *test)
{
	struct net_device *dev = TEST_TO_DEV(test);
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_dev *sdev = ndev_vif->sdev;
	struct sk_buff *skb;

#ifdef CONFIG_SCSC_WLAN_NAPI_PER_NETDEV
	skb_queue_head_init(&ndev_vif->rx_data_q);
#endif
	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, 10, 10);
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_rx_napi_process(sdev, skb));
	kfree_skb(skb);

	skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, 0, 10);
	KUNIT_EXPECT_EQ(test, -EINVAL, slsi_rx_napi_process(sdev, skb));
	kfree_skb(skb);
}

static void test_sap_ma_rx_handler(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct sk_buff *skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, 0, 10);
	struct slsi_skb_cb *skb_cb = slsi_skb_cb_get(skb);

#ifdef CONFIG_SCSC_SMAPPER
	skb_cb->smapper_linked = true;
#endif
	fapi_set_u16(skb, id, MA_UNITDATA_IND);
	KUNIT_EXPECT_EQ(test, -EINVAL, sap_ma_rx_handler(sdev, skb));
	kfree_skb(skb);

	skb = fapi_alloc(ma_blockackreq_ind, MA_BLOCKACKREQ_IND, 0, 10);
	KUNIT_EXPECT_EQ(test, -EINVAL, sap_ma_rx_handler(sdev, skb));
	kfree_skb(skb);
}

static void test_negative_sap_ma_rx_handler(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct sk_buff *skb = fapi_alloc(ma_unitdata_ind, MA_UNITDATA_IND, 0, 10);
	struct slsi_skb_cb *skb_cb = slsi_skb_cb_get(skb);

#ifdef CONFIG_SCSC_SMAPPER
	skb_cb->smapper_linked = true;
#endif
	fapi_set_u16(skb, id, MA_UNITDATA_IND);
	KUNIT_EXPECT_NE(test, 1, sap_ma_rx_handler(sdev, skb));
	kfree_skb(skb);

	skb = fapi_alloc(ma_blockackreq_ind, MA_BLOCKACKREQ_IND, 0, 10);
	KUNIT_EXPECT_NE(test, 1, sap_ma_rx_handler(sdev, skb));
	kfree_skb(skb);
}

static void test_sap_ma_txdone(struct kunit *test)
{
#ifdef CONFIG_SCSC_WLAN_TX_API
	struct slsi_dev *sdev = TEST_TO_SDEV(test);

	sap_ma_txdone(sdev, 0, 0);
#endif
}

static void test_sap_ma_init(struct kunit *test)
{
	sap_ma_init();
}

static void test_sap_ma_deinit(struct kunit *test)
{
	sap_ma_deinit();
}

//Init and Exit
static int sap_ma_test_init(struct kunit *test)
{
	test_dev_init(test);

	kunit_log(KERN_INFO, test, "%s: initialized.", __func__);
	return 0;
}

static void sap_ma_test_exit(struct kunit *test)
{
	kunit_log(KERN_INFO, test, "%s: completed.", __func__);
}

//Kunit test cases and suite
static struct kunit_case sap_ma_test_cases[] = {
	KUNIT_CASE(test_sap_ma_notifier),
	KUNIT_CASE(test_negative_sap_ma_notifier),
	KUNIT_CASE(test_sap_ma_version_supported),
	KUNIT_CASE(test_negative_sap_ma_version_supported),
	KUNIT_CASE(test_slsi_rx_check_mc_addr_regd),
	KUNIT_CASE(test_negative_slsi_rx_check_mc_addr_regd),
	KUNIT_CASE(test_slsi_rx_amsdu_deaggregate),
	KUNIT_CASE(test_negative_slsi_rx_amsdu_deaggregate),
	KUNIT_CASE(test_slsi_rx_check_opt_out_packet),
	KUNIT_CASE(test_slsi_parse_and_pull_ma_unitdata_ind_signal),
	KUNIT_CASE(test_negative_slsi_parse_and_pull_ma_unitdata_ind_signal),
	KUNIT_CASE(test_slsi_get_msdu_frame),
	KUNIT_CASE(test_negative_slsi_get_msdu_frame),
	KUNIT_CASE(test_slsi_rx_data_deliver_skb),
	KUNIT_CASE(test_slsi_rx_data_ind),
	KUNIT_CASE(test_slsi_rx_napi_process),
	KUNIT_CASE(test_negative_slsi_rx_napi_process),
	KUNIT_CASE(test_sap_ma_rx_handler),
	KUNIT_CASE(test_negative_sap_ma_rx_handler),
	KUNIT_CASE(test_sap_ma_txdone),
	KUNIT_CASE(test_sap_ma_init),
	KUNIT_CASE(test_sap_ma_deinit),
	{}
};

static struct kunit_suite sap_ma_test_suite[] = {
	{
		.name = "kunit-sap_ma-test",
		.test_cases = sap_ma_test_cases,
		.init = sap_ma_test_init,
		.exit = sap_ma_test_exit,
	}
};

kunit_test_suites(sap_ma_test_suite);

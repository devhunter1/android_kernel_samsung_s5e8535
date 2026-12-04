/* SPDX-License-Identifier: GPL-2.0+ */

#ifndef __KUNIT_MOCK_SAP_RX_H__
#define __KUNIT_MOCK_SAP_RX_H__
#include "../sap_mlme.h"

#define sap_mlme_init(args...)						kunit_mock_sap_mlme_init(args)
#define slsi_get_fapi_version_string(args...)				kunit_mock_slsi_get_fapi_version_string(args)
#define slsi_rx_enqueue_netdev_mlme(args...)				kunit_mock_slsi_rx_enqueue_netdev_mlme(args)
#define slsi_rx_netdev_mlme_work(args...)				kunit_mock_slsi_rx_netdev_mlme_work(args)
#define sap_mlme_deinit(args...)					kunit_mock_sap_mlme_deinit(args)
#define slsi_rx_delayed_wakeup_indication(args...)			kunit_mock_slsi_rx_delayed_wakeup_indication(args)
#define slsi_rx_sr_params_changed_indication(args...)			kunit_mock_slsi_rx_sr_params_changed_indication(args)
#ifdef CONFIG_SCSC_WLAN_EHT
#define slsi_rx_mlo_link_info_ind(args...)				kunit_mock_slsi_rx_mlo_link_info_ind(args)
#define slsi_rx_mlo_link_measurement_ind(args...)			kunit_mock_slsi_rx_mlo_link_measurement_ind(args)
#define slsi_rx_mlo_set_ttlm_ind(args...)				kunit_mock_slsi_rx_mlo_set_ttlm_ind(args)
#endif


static int kunit_mock_sap_mlme_init(void)
{
	return 0;
}

static void kunit_mock_slsi_get_fapi_version_string(char *res)
{
	return;
}

static int kunit_mock_slsi_rx_enqueue_netdev_mlme(struct slsi_dev *sdev, struct sk_buff *skb, u16 vif)
{
	if (skb)
		kfree_skb(skb);
	return 0;
}

static void kunit_mock_slsi_rx_netdev_mlme_work(struct work_struct *work)
{
}

static int kunit_mock_sap_mlme_deinit(void)
{
	return 0;
}

static void kunit_mock_slsi_rx_delayed_wakeup_indication(struct slsi_dev *sdev, struct net_device *dev,
				       struct sk_buff *skb)
{
	if (skb) {
		kfree_skb(skb);
		skb = NULL;
	}
}

static void kunit_mock_slsi_rx_sr_params_changed_indication(struct slsi_dev *sdev, struct net_device *dev,
							    struct sk_buff *skb)
{
	if (skb) {
		kfree_skb(skb);
		skb = NULL;
	}
}

#ifdef CONFIG_SCSC_WLAN_EHT
static void kunit_mock_slsi_rx_mlo_link_info_ind(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	if (skb) {
		kfree_skb(skb);
		skb = NULL;
	}
}

static void kunit_mock_slsi_rx_mlo_link_measurement_ind(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	if (skb) {
		kfree_skb(skb);
		skb = NULL;
	}
}

static void kunit_mock_slsi_rx_mlo_set_ttlm_ind(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	if (skb) {
		kfree_skb(skb);
		skb = NULL;
	}
}
#endif
#endif

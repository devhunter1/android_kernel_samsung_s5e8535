/******************************************************************************
 *
 * Copyright (c) 2012 - 2023 Samsung Electronics Co., Ltd. All rights reserved
 *
 *****************************************************************************/
#include "dev.h"
#include "debug.h"
#include "mgt.h"
#include "mlme.h"
#include "netif.h"
#include "log_clients.h"
#include "hip.h"
#include "hip4_sampler.h"
#include "traffic_monitor.h"
#include "scsc_wifilogger_ring_pktfate_api.h"
#include "log2us.h"
#include "tx.h"
#include "tdls_manager.h"

static bool msdu_enable = true;
module_param(msdu_enable, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(msdu_enable, "MSDU frame format, Y: enable (default), N: disable");

#ifdef CONFIG_SCSC_WLAN_TX_API
__always_inline bool is_msdu_enable(void)
{
	return msdu_enable;
}
#endif

#ifdef CONFIG_SCSC_WLAN_ANDROID
#include "scsc_wifilogger_rings.h"
#endif

static int slsi_get_miclen(struct net_device *dev, u32 akm_suite)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);

	switch (akm_suite) {
	case SLSI_KEY_MGMT_802_1X_SUITE_B_192:
	case SLSI_KEY_MGMT_FT_802_1X_SHA384:
		return 24;
	case SLSI_KEY_MGMT_OWE:
		if (ndev_vif->sta.owe_group_during_connection == 20)
			return 24;
		else if (ndev_vif->sta.owe_group_during_connection == 21)
			return 32;
		else
			return 16;
	default:
		return 16;
	}
}

int slsi_get_dwell_time_for_wps(struct slsi_dev *sdev, struct netdev_vif *ndev_vif, u8 *eapol, u16 eap_length)
{
	/**
	 * Note that Message should not be M8.This check is to identify only
	 * WSC_START message or M1-M7
	 * Return 100ms If opcode type WSC msg and Msg Type M1-M7 or if
	 * opcode is WSC start.
	 */
	if (eapol[SLSI_EAP_CODE_POS] == SLSI_EAP_PACKET_REQUEST ||
	    eapol[SLSI_EAP_CODE_POS] == SLSI_EAP_PACKET_RESPONSE) {
		if (eapol[SLSI_EAP_TYPE_POS] == SLSI_EAP_TYPE_EXPANDED && eap_length >= SLSI_EAP_OPCODE_POS - 3 &&
		    ((eapol[SLSI_EAP_OPCODE_POS] == SLSI_EAP_OPCODE_WSC_MSG && eap_length >= SLSI_EAP_MSGTYPE_POS - 3 &&
		    eapol[SLSI_EAP_MSGTYPE_POS] != SLSI_EAP_MSGTYPE_M8) ||
		    eapol[SLSI_EAP_OPCODE_POS] == SLSI_EAP_OPCODE_WSC_START))
			return SLSI_EAP_WPS_DWELL_TIME;
		/**
		 * This is to check if a frame is EAP request identity and on
		 * P2P vif.If yes then set dwell time to 100ms
		 */
		if (SLSI_IS_VIF_INDEX_P2P_GROUP(sdev, ndev_vif) &&
		    eapol[SLSI_EAP_CODE_POS] == SLSI_EAP_PACKET_REQUEST &&
		    eapol[SLSI_EAP_TYPE_POS] == SLSI_EAP_TYPE_IDENTITY)
			return SLSI_EAP_WPS_DWELL_TIME;
	}
	return 0;
}

int slsi_tx_eapol(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	struct netdev_vif *ndev_vif = netdev_priv(dev);
	struct slsi_peer *peer;
	u8 *eapol = NULL;
	u16 msg_type = 0;
	u16 proto = ntohs(skb->protocol);
	int ret = 0;
	u32 dwell_time = sdev->fw_dwell_time;
	u64 tx_bytes_tmp = 0;
	u16 eap_length = 0;
	u16 frame_len = skb->len - sizeof(struct ethhdr);
	struct slsi_wpa_eapol_key *key = NULL;
	u8 *keydatalen_pos, *mic;
	u16 keydatalen = 0;

	slsi_spinlock_lock(&ndev_vif->peer_lock);
	peer = slsi_get_peer_from_mac(sdev, dev, eth_hdr(skb)->h_dest);
	if (!peer) {
		slsi_spinlock_unlock(&ndev_vif->peer_lock);
		SLSI_NET_WARN(dev, "no peer record for " MACSTR ", drop EAP frame\n", MAC2STR(eth_hdr(skb)->h_dest));
		return -EINVAL;
	}

	switch (proto) {
	case ETH_P_PAE:
		 /**
		  * Detect if this is an EAPOL key frame. If so detect if
		  * it is an EAPOL-Key M4 packet
		  * In M4 packet,
		  * - Key type bit set in key info (pairwise=1, Group=0)
		  * - ACK bit will not be set
		  * - Secure bit will be set in key type RSN (WPA2/WPA3
		  *   Personal/WPA3 Enterprise)
		  * - Key Data length check for Zero for wpa or RSN or
		  *   Key Data length will be 16 when miclen is Zero and Encr data is set in RSN Key type
		  */
		if (frame_len < 4)
			break;

		eapol = skb->data + sizeof(struct ethhdr);
		key = (struct slsi_wpa_eapol_key *)(eapol);
		mic = (u8 *)(key + 1);
		keydatalen_pos  = (mic +  slsi_get_miclen(dev, ndev_vif->sta.crypto.akm_suites[0]));
		keydatalen = ((keydatalen_pos[0] << 8) | keydatalen_pos[1]);

		if (key->type == SLSI_IEEE8021X_TYPE_EAPOL_KEY && frame_len >= 99) {
			msg_type = FAPI_MESSAGETYPE_EAPOL_KEY_M123;

			if ((key->key_info[0] & SLSI_EAPOL_KEY_INFO_REQUEST_BIT_IN_HIGHER_BYTE) ||
			    !(key->key_info[1] & SLSI_EAPOL_KEY_INFO_KEY_TYPE_BIT_IN_LOWER_BYTE)) {
				msg_type = FAPI_MESSAGETYPE_EAPOL_KEY_M123;
			} else {
				if (!(key->key_info[1] & SLSI_EAPOL_KEY_INFO_ACK_BIT_IN_LOWER_BYTE)) {
					if (keydatalen == 0 ||
#ifdef CONFIG_SCSC_WLAN_EHT
					    ((key->key_info[0] & SLSI_EAPOL_KEY_INFO_SECURE_BIT_IN_HIGHER_BYTE) &&
					    ndev_vif->sta.valid_links) ||
#endif
					    ((key->key_info[0] & SLSI_EAPOL_KEY_INFO_MIC_BIT_IN_HIGHER_BYTE) &&
					    (key->key_info[0] & SLSI_EAPOL_KEY_INFO_ENCR_DATA_BIT_IN_HIGHER_BYTE) &&
					    keydatalen == SLSI_AES_BLOCK_SIZE)) {
						msg_type = FAPI_MESSAGETYPE_EAPOL_KEY_M4;
						dwell_time = 0;
					}
				}
			}

		} else {
			msg_type = FAPI_MESSAGETYPE_EAP_MESSAGE;

			dwell_time = 0;
			if (frame_len >= 9 && eapol[SLSI_EAPOL_IEEE8021X_TYPE_POS] ==
			    SLSI_IEEE8021X_TYPE_EAP_PACKET) {
				sdev->conn_log2us_ctx.host_tag_eap_type = SLSI_IEEE8021X_TYPE_EAP_PACKET;
				eap_length = (skb->len - sizeof(struct ethhdr)) - 4;
				if (eapol[SLSI_EAP_CODE_POS] == SLSI_EAP_PACKET_REQUEST) {
					SLSI_INFO(sdev, "Send EAP-Request (%d)\n", eap_length);
				} else if (eapol[SLSI_EAP_CODE_POS] == SLSI_EAP_PACKET_RESPONSE) {
					SLSI_INFO(sdev, "Send EAP-Response (%d)\n", eap_length);
					if (ndev_vif->iftype == NL80211_IFTYPE_STATION)
						sdev->conn_log2us_ctx.eap_resp_len = eap_length;
				} else if (eapol[SLSI_EAP_CODE_POS] == SLSI_EAP_PACKET_SUCCESS) {
					SLSI_INFO(sdev, "Send EAP-Success (%d)\n", eap_length);
				} else if (eapol[SLSI_EAP_CODE_POS] == SLSI_EAP_PACKET_FAILURE) {
					SLSI_INFO(sdev, "Send EAP-Failure (%d)\n", eap_length);
				}
				/**
				 * Need to set dwell time for wps exchange and
				 * EAP identity frame for P2P
				 */
				dwell_time = slsi_get_dwell_time_for_wps(sdev, ndev_vif, eapol, eap_length);
			} else if (ndev_vif->iftype == NL80211_IFTYPE_STATION &&
				   (eapol[SLSI_EAPOL_IEEE8021X_TYPE_POS] ==
				    SLSI_IEEE8021X_TYPE_EAP_START)) {
				sdev->conn_log2us_ctx.host_tag_eap_type = SLSI_IEEE8021X_TYPE_EAP_START;
				eap_length = (skb->len - sizeof(struct ethhdr)) - 4;
				SLSI_INFO(sdev, "Send EAP-Start (%d)\n", eap_length);
				sdev->conn_log2us_ctx.eap_start_len = eap_length;
			}
		}
	break;
	case ETH_P_WAI:
		SLSI_NET_DBG1(dev, SLSI_MLME, "WAI protocol frame\n");
		msg_type = FAPI_MESSAGETYPE_WAI_MESSAGE;
		/* subtype 9 refers to unicast negotiation response */
		if (skb->data[17] != 9)
			dwell_time = 0;
	break;
	default:
		SLSI_NET_WARN(dev, "protocol NOT supported\n");
		slsi_spinlock_unlock(&ndev_vif->peer_lock);
		return -EOPNOTSUPP;
	}

	/* EAPOL/WAI frames are send via the MLME */
	tx_bytes_tmp = skb->len; /*len copy to avoid null pointer of skb*/
	ret = slsi_mlme_send_frame_data(sdev, dev, skb, msg_type, 0, dwell_time, 0);
	if (!ret)
		peer->sinfo.tx_bytes += tx_bytes_tmp; //skb->len;

	slsi_spinlock_unlock(&ndev_vif->peer_lock);
	return ret;
}

int slsi_tx_arp(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	struct netdev_vif	*ndev_vif = netdev_priv(dev);
	struct slsi_peer	*peer;
	u8	*frame;
	u16	arp_opcode;
	int	ret = 0;
	u32	dwell_time = 0;

	slsi_spinlock_lock(&ndev_vif->peer_lock);

	peer = slsi_get_peer_from_mac(sdev, dev, eth_hdr(skb)->h_dest);
	if (!peer && !is_broadcast_ether_addr(eth_hdr(skb)->h_dest)) {
		slsi_spinlock_unlock(&ndev_vif->peer_lock);
		SLSI_NET_WARN(dev, "no peer record for " MACSTR ", drop ARP frame\n", MAC2STR(eth_hdr(skb)->h_dest));
		return -EINVAL;
	}

	if (peer) {
#ifdef CONFIG_SCSC_WLAN_TX_API
		if (!peer->authorized) {
			slsi_spinlock_unlock(&ndev_vif->peer_lock);
			SLSI_NET_WARN(dev, "Peer is not authorized:" MACSTR ", drop ARP frame\n",
				      MAC2STR(eth_hdr(skb)->h_dest));
			return -EINVAL;
		}
#endif
	}

	frame = skb->data + sizeof(struct ethhdr);
	arp_opcode = frame[SLSI_ARP_OPCODE_OFFSET] << 8 | frame[SLSI_ARP_OPCODE_OFFSET + 1];
	if (arp_opcode == SLSI_ARP_REQUEST_OPCODE &&
	    !SLSI_IS_GRATUITOUS_ARP(frame)) {
#ifdef CONFIG_SCSC_WLAN_STA_ENHANCED_ARP_DETECT
		if (ndev_vif->enhanced_arp_detect_enabled &&
		    !memcmp(&frame[SLSI_ARP_DEST_IP_ADDR_OFFSET], &ndev_vif->target_ip_addr, 4)) {
			ndev_vif->enhanced_arp_stats.arp_req_count_from_netdev++;
		}
#endif
		dwell_time = sdev->fw_dwell_time;
	}
	ret = slsi_mlme_send_frame_data(sdev, dev, skb, FAPI_MESSAGETYPE_ARP, 0, dwell_time, 0);
	slsi_spinlock_unlock(&ndev_vif->peer_lock);
	return ret;
}

void slsi_dump_msgtype(struct slsi_dev *sdev, u32 dhcp_message_type)
{
	if (dhcp_message_type == SLSI_DHCP_MESSAGE_TYPE_DISCOVER)
		SLSI_INFO(sdev, "Send DHCP [DISCOVER]\n");
	else if (dhcp_message_type == SLSI_DHCP_MESSAGE_TYPE_OFFER)
		SLSI_INFO(sdev, "Send DHCP [OFFER]\n");
	else if (dhcp_message_type == SLSI_DHCP_MESSAGE_TYPE_REQUEST)
		SLSI_INFO(sdev, "Send DHCP [REQUEST]\n");
	else if (dhcp_message_type == SLSI_DHCP_MESSAGE_TYPE_DECLINE)
		SLSI_INFO(sdev, "Send DHCP [DECLINE]\n");
	else if (dhcp_message_type == SLSI_DHCP_MESSAGE_TYPE_ACK)
		SLSI_INFO(sdev, "Send DHCP [ACK]\n");
	else if (dhcp_message_type == SLSI_DHCP_MESSAGE_TYPE_NAK)
		SLSI_INFO(sdev, "Send DHCP [NAK]\n");
	else if (dhcp_message_type == SLSI_DHCP_MESSAGE_TYPE_RELEASE)
		SLSI_INFO(sdev, "Send DHCP [RELEASE]\n");
	else if (dhcp_message_type == SLSI_DHCP_MESSAGE_TYPE_INFORM)
		SLSI_INFO(sdev, "Send DHCP [INFORM]\n");
	else if (dhcp_message_type == SLSI_DHCP_MESSAGE_TYPE_FORCERENEW)
		SLSI_INFO(sdev, "Send DHCP [FORCERENEW]\n");
	else
		SLSI_INFO(sdev, "Send DHCP [INVALID]\n");
}

int slsi_tx_dhcp(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	struct netdev_vif	*ndev_vif = netdev_priv(dev);
	struct slsi_peer	*peer;
	int	                ret = 0;
	u32	                dwell_time = 0;
	u32	                dhcp_message_type = SLSI_DHCP_MESSAGE_TYPE_INVALID;

	slsi_spinlock_lock(&ndev_vif->peer_lock);
	peer = slsi_get_peer_from_mac(sdev, dev, eth_hdr(skb)->h_dest);
	if (!peer && !is_broadcast_ether_addr(eth_hdr(skb)->h_dest)) {
		slsi_spinlock_unlock(&ndev_vif->peer_lock);
		SLSI_NET_WARN(dev, "no peer record for " MACSTR ", drop DHCP frame\n", MAC2STR(eth_hdr(skb)->h_dest));
		return -EINVAL;
	}

	if (peer) {
#ifdef CONFIG_SCSC_WLAN_TX_API
		if (!peer->authorized) {
			slsi_spinlock_unlock(&ndev_vif->peer_lock);
			SLSI_NET_WARN(dev, "Peer is not authorized:" MACSTR ", drop ARP frame\n",
				      MAC2STR(eth_hdr(skb)->h_dest));
			return -EINVAL;
		}
#endif
	}

	if (skb->len >= 285 && slsi_is_dhcp_packet(skb->data) != SLSI_TX_IS_NOT_DHCP) {
		/* opcode 1 refers to DHCP discover/request */
		if (skb->data[42] == 1)
			dwell_time = sdev->fw_dwell_time;
		dhcp_message_type = skb->data[284];
		slsi_dump_msgtype(sdev, dhcp_message_type);
		ret = slsi_mlme_send_frame_data(sdev, dev, skb, FAPI_MESSAGETYPE_DHCP, 0, dwell_time, 0);
		SLSI_INFO(sdev, "ret = %d\n", ret);
	} else {
		/* IP frame can have only DHCP packet in SLSI_NETIF_Q_PRIORITY */
		SLSI_NET_ERR(dev, "Bad IP frame in SLSI_NETIF_Q_PRIORITY\n");
	}
	slsi_spinlock_unlock(&ndev_vif->peer_lock);
	return ret;
}
uint slsi_sg_host_align_mask; /* TODO -- this needs to be resolved! */

/**
 * This function deals with TX of data frames.
 * On success, skbs are properly FREED; on error skb is NO MORE freed.
 *
 * NOTE THAT currently ONLY the following set of err-codes will trigger
 * a REQUEUE and RETRY by upper layers in Kernel NetStack:
 *
 *  -ENOSPC
 */
int slsi_tx_data(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	struct netdev_vif   *ndev_vif = netdev_priv(dev);

	if (slsi_is_test_mode_enabled()) {
		/* This signals is in XML file because parts of the Firmware
		 * need the symbols defined by them
		 * but this is actually not handled in wlanlite firmware.
		 */
		SLSI_NET_WARN(dev, "WlanLite: NOT supported\n");
		return -EOPNOTSUPP;
	}

	if (!ndev_vif->activated) {
		SLSI_NET_WARN(dev, "vif NOT activated\n");
		return -EINVAL;
	}

	if (ndev_vif->vif_type == FAPI_VIFTYPE_AP && !ndev_vif->peer_sta_records) {
		SLSI_NET_DBG3(dev, SLSI_TX,
			      "AP with no STAs associated, drop Tx frame\n");
		return -EINVAL;
	}
#ifdef CONFIG_SCSC_WLAN_TX_API
	if (slsi_tx_get_packet_type(skb) == SLSI_CTRL_PKT)
		return slsi_tx_transmit_ctrl(sdev, dev, skb);
#endif

	/* Align mac_header with skb->data */
	if (skb_headroom(skb) != skb->mac_header) {
		SLSI_NET_DBG3(dev, SLSI_TX, "align mac_header headroom (%d) mac_header (%d)\n", skb_headroom(skb), skb->mac_header);
		skb_pull(skb, skb->mac_header - skb_headroom(skb));
	}

#ifdef CONFIG_SCSC_WLAN_TX_API
	return slsi_tx_transmit_data(sdev, dev, skb);
#endif
	SLSI_INFO(sdev, "This path is deprecated without tx api\n");
	return -EINVAL;
}

int slsi_tx_data_lower(struct slsi_dev *sdev, struct sk_buff *skb)
{
#ifdef CONFIG_SCSC_WLAN_TX_API
	return slsi_tx_transmit_lower(sdev, skb);
#endif
	SLSI_INFO(sdev, "This path is deprecated without tx api\n");
	return -EINVAL;
}

/**
 * NOTE:
 * 1. dev can be NULL
 * 2. On error the SKB is NOT freed, NOR retried (ENOSPC dropped).
 * Callers should take care to free the SKB eventually.
 */
int slsi_tx_control(struct slsi_dev *sdev, struct net_device *dev, struct sk_buff *skb)
{
	int res = 0;
	struct fapi_signal_header *hdr;

	if (WLBT_WARN_ON(!skb)) {
		res = -EINVAL;
		goto exit;
	}

	/**
	 * Sanity check of the skb - if it's not an MLME, MA, debug or test
	 * signal it will be discarded.
	 * Skip if test mode (wlanlite) is enabled.
	 */
	if (!slsi_is_test_mode_enabled())
		if (!fapi_is_mlme(skb) && !fapi_is_ma(skb) && !fapi_is_debug(skb) && !fapi_is_test(skb)) {
			SLSI_NET_WARN(dev, "Discarding skb because it has type: 0x%04X\n", fapi_get_sigid(skb));
			return -EINVAL;
		}

	/* F/w will panic if fw_reference is not zero. */
	hdr = (struct fapi_signal_header *)skb->data;
	hdr->fw_reference = 0;

	slsi_debug_frame(sdev, dev, skb, "TX");
	if (atomic_read(&sdev->hip.hip_state) != SLSI_HIP_STATE_STARTED) {
		return -EINVAL;
	}
	res = slsi_hip_transmit_frame(&sdev->hip, skb, true, 0, 0);
	if (res != NETDEV_TX_OK && res != -EINVAL) {
		char reason[80];

		SLSI_NET_ERR(dev, "%s (signal %d)\n", res == -ENOSPC ? "Queue is full. Flow control" : "Failed to transmit", fapi_get_sigid(skb));

		if (!in_interrupt()) {
			snprintf(reason, sizeof(reason), "Failed to transmit signal 0x%04X (err:%d)", fapi_get_sigid(skb), res);
			slsi_sm_service_failed(sdev, reason, false);

			res = -EIO;
		}
	}
exit:
	return res;
}

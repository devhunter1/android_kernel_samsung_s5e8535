/****************************************************************************
 *
 * Copyright (c) 2012 - 2018 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/

#include "scsc_mx_module.h"
#include IN_SCSC_INC(scsc_logring.h)

#include "hip.h"
#include "debug.h"
#include "procfs.h"
#include "sap.h"
#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
#include "load_manager.h"
#endif
#ifdef CONFIG_SCSC_WLAN_TX_API
#include "tx_api.h"
#endif
#ifdef CONFIG_SCSC_SMAPPER
#include "hip4_smapper.h"
#endif

/* SAP implementations container. Local and static to hip */
static struct hip_sap {
	struct sap_api *sap[SAP_TOTAL];
} hip_sap_cont;

/* Register SAP with HIP layer */
int slsi_hip_sap_register(struct sap_api *sap_api)
{
	u8 class = sap_api->sap_class;

	if (class >= SAP_TOTAL)
		return -ENODEV;

	hip_sap_cont.sap[class] = sap_api;

	return 0;
}

/* UNregister SAP with HIP layer */
int slsi_hip_sap_unregister(struct sap_api *sap_api)
{
	u8 class = sap_api->sap_class;

	if (class >= SAP_TOTAL)
		return -ENODEV;

	hip_sap_cont.sap[class] = NULL;

	return 0;
}

int slsi_hip_sap_setup(struct slsi_dev *sdev)
{
	/* Execute callbacks to intorm Supported version */
	u16 version = 0;
	u32 conf_hip4_ver = 0;

	conf_hip4_ver = scsc_wifi_get_hip_config_version(&sdev->hip.hip_control->init);

	/* We enforce that all the SAPs are registered at this point */
	if ((!hip_sap_cont.sap[SAP_MLME]) || (!hip_sap_cont.sap[SAP_MA]) ||
	    (!hip_sap_cont.sap[SAP_DBG]) || (!hip_sap_cont.sap[SAP_TST]))
		return -ENODEV;

	if (hip_sap_cont.sap[SAP_MLME]->sap_version_supported) {
		if (conf_hip4_ver == 4)
			version = scsc_wifi_get_hip_config_version_4_u16(&sdev->hip.hip_control->config_v4, sap_mlme_ver);
		if (conf_hip4_ver == 5)
			version = scsc_wifi_get_hip_config_version_5_u16(&sdev->hip.hip_control->config_v5, sap_mlme_ver);
		if (hip_sap_cont.sap[SAP_MLME]->sap_version_supported(version))
			return -ENODEV;
	} else {
		return -ENODEV;
	}

	if (hip_sap_cont.sap[SAP_MA]->sap_version_supported) {
		if (conf_hip4_ver == 4)
			version = scsc_wifi_get_hip_config_version_4_u16(&sdev->hip.hip_control->config_v4, sap_ma_ver);
		if (conf_hip4_ver == 5)
			version = scsc_wifi_get_hip_config_version_5_u16(&sdev->hip.hip_control->config_v5, sap_ma_ver);
		if (hip_sap_cont.sap[SAP_MA]->sap_version_supported(version))
			return -ENODEV;
	} else {
		return -ENODEV;
	}

	if (hip_sap_cont.sap[SAP_DBG]->sap_version_supported) {
		if (conf_hip4_ver == 4)
			version = scsc_wifi_get_hip_config_version_4_u16(&sdev->hip.hip_control->config_v4, sap_debug_ver);
		if (conf_hip4_ver == 5)
			version = scsc_wifi_get_hip_config_version_5_u16(&sdev->hip.hip_control->config_v5, sap_debug_ver);
		if (hip_sap_cont.sap[SAP_DBG]->sap_version_supported(version))
			return -ENODEV;
	} else {
		return -ENODEV;
	}

	if (hip_sap_cont.sap[SAP_TST]->sap_version_supported) {
		if (conf_hip4_ver == 4)
			version = scsc_wifi_get_hip_config_version_4_u16(&sdev->hip.hip_control->config_v4, sap_test_ver);
		if (conf_hip4_ver == 5)
			version = scsc_wifi_get_hip_config_version_5_u16(&sdev->hip.hip_control->config_v5, sap_test_ver);
		if (hip_sap_cont.sap[SAP_TST]->sap_version_supported(version))
			return -ENODEV;
	} else {
		return -ENODEV;
	}

	/* Success */
	return 0;
}

static int slsi_hip_service_notifier(struct notifier_block *nb, unsigned long event, void *data)
{
	struct slsi_dev *sdev = (struct slsi_dev *)data;
	int i;

	if (!sdev)
		return NOTIFY_BAD;

	/* We enforce that all the SAPs are registered at this point */
	if ((!hip_sap_cont.sap[SAP_MLME]) || (!hip_sap_cont.sap[SAP_MA]) ||
	    (!hip_sap_cont.sap[SAP_DBG]) || (!hip_sap_cont.sap[SAP_TST]))
		return NOTIFY_BAD;

	/* Check whether any sap is interested in the notifications */
	for (i = 0; i < SAP_TOTAL; i++)
		if (hip_sap_cont.sap[i]->sap_notifier) {
			if (hip_sap_cont.sap[i]->sap_notifier(sdev, event))
				return NOTIFY_BAD;
		}

	switch (event) {
	case SCSC_WIFI_STOP:
		SLSI_INFO(sdev, "Freeze HIP\n");
		mutex_lock(&sdev->hip.hip_mutex);
		slsi_hip_freeze(&sdev->hip);
#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
		slsi_lbm_freeze();
#endif
		SLSI_WARN(sdev, "HIP state set to #SLSI_HIP_STATE_BLOCKED#\n");
		atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_BLOCKED);

		mutex_unlock(&sdev->hip.hip_mutex);
		break;

	case SCSC_WIFI_FAILURE_RESET:
		SLSI_INFO(sdev, "Set HIP up again\n");
		mutex_lock(&sdev->hip.hip_mutex);
		if (sdev->hip.hip_priv)
			slsi_hip_setup(&sdev->hip);
#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
		if (sdev->hip.hip_priv) {
			slsi_lbm_setup(sdev->hip.hip_priv->bh_dat);
#ifdef CONFIG_SLSI_RFB_THREADED_NAPI
			slsi_lbm_setup(sdev->hip.hip_priv->bh_rfb);
#endif
		}
#endif
		mutex_unlock(&sdev->hip.hip_mutex);
		break;

	case SCSC_WIFI_SUSPEND:
		SLSI_INFO(sdev, "Suspend HIP\n");
#ifdef CONFIG_SCSC_WLAN_TX_API
		slsi_txbp_suspend(sdev);
#endif
		mutex_lock(&sdev->hip.hip_mutex);
		slsi_hip_suspend(&sdev->hip);
		mutex_unlock(&sdev->hip.hip_mutex);
		break;

	case SCSC_WIFI_RESUME:
		slsi_wake_lock(&sdev->wlan_wl_resume);
		schedule_work(&sdev->resume_work);
		break;

	case SCSC_WIFI_SUBSYSTEM_RESET:
	case SCSC_WIFI_CHIP_READY:
		break;

	default:
		SLSI_INFO(sdev, "Unknown event code %lu\n", event);
		break;
	}

	return NOTIFY_OK;
}

static struct notifier_block cm_nb = {
	.notifier_call = slsi_hip_service_notifier,
};

int slsi_hip_cm_register(struct slsi_dev *sdev, struct device *dev)
{
	SLSI_UNUSED_PARAMETER(dev);

	memset(&sdev->hip, 0, sizeof(sdev->hip));

	sdev->hip.sdev = sdev;
	atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_STOPPED);
	mutex_init(&sdev->hip.hip_mutex);

	/* Register with the service notifier to receiver
	 * asynchronus messages such as SCSC_WIFI_STOP(Freeze), SCSC_WIFI_FAILURE_RESET i
	 */
	slsi_wlan_service_notifier_register(&cm_nb);

	return 0;
}

void slsi_hip_cm_unregister(struct slsi_dev *sdev)
{
	slsi_wlan_service_notifier_unregister(&cm_nb);
	mutex_destroy(&sdev->hip.hip_mutex);
}

int slsi_hip_pre_allocate_hip_priv(struct slsi_dev *sdev)
{
	sdev->hip_priv_buffer = kmalloc(sizeof(struct hip_priv), GFP_KERNEL);
	if (!sdev->hip_priv_buffer) {
		SLSI_ERR(sdev, "fail to allocate for hip_priv\n");
		return -ENOMEM;
	}
	return 0;
}

void slsi_hip_free_hip_priv(struct slsi_dev *sdev)
{
	spin_lock_bh(&sdev->hip.hip_priv->tx_lock);
	atomic_set(&sdev->hip.is_hip_priv_valid, 0);
	spin_unlock_bh(&sdev->hip.hip_priv->tx_lock);

	if (sdev->hip_priv_buffer) {
		kfree(sdev->hip_priv_buffer);
	}
	sdev->hip_priv_buffer = NULL;
}

int slsi_hip_start(struct slsi_dev *sdev)
{
	if (!sdev->maxwell_core) {
		SLSI_ERR(sdev, "Maxwell core does not exist\n");
		return -EINVAL;
	}

	SLSI_DBG4(sdev, SLSI_HIP_INIT_DEINIT, "[1/3]. Update HIP state (SLSI_HIP_STATE_STARTING)\n");
	atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_STARTING);

	SLSI_DBG4(sdev, SLSI_HIP_INIT_DEINIT, "[2/3]. Initialise HIP\n");
	if (slsi_hip_init(&sdev->hip)) {
		atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_STOPPED);
		SLSI_ERR(sdev, "slsi_hip_init failed\n");
		return -EINVAL;
	}

	SLSI_DBG4(sdev, SLSI_HIP_INIT_DEINIT, "[3/3]. Update HIP state (SLSI_HIP_STATE_STARTED)\n");
	atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_STARTED);

#ifdef CONFIG_SCSC_WLAN_TPUT_MONITOR
	slsi_traffic_mon_init(sdev);
#endif
	return 0;
}

/* SAP rx proxy */
int slsi_hip_rx(struct slsi_dev *sdev, struct sk_buff *skb)
{
	u16 pid;

	/* We enforce that all the SAPs are registered at this point */
	if ((!hip_sap_cont.sap[SAP_MLME]) || (!hip_sap_cont.sap[SAP_MA]) ||
	    (!hip_sap_cont.sap[SAP_DBG]) || (!hip_sap_cont.sap[SAP_TST]))
		return -ENODEV;

	/* Here we push a copy of the bare RECEIVED skb data also to the
	 * logring as a binary record.
	 * Note that bypassing UDI subsystem as a whole means we are losing:
	 *   UDI filtering / UDI Header INFO / UDI QueuesFrames Throttling /
	 *   UDI Skb Asynchronous processing
	 * We keep split DATA/CTRL path.
	 */
#ifndef CONFIG_SCSC_USER_IMAGE
	if (fapi_is_ma(skb))
		SLSI_BIN_TAG_DEBUG(BIN_WIFI_DATA_RX, skb->data, skb->len);
	else
		SLSI_BIN_TAG_DEBUG(BIN_WIFI_CTRL_RX, skb->data, skb->len);
#endif
	/* Udi test : If pid in UDI range then pass to UDI and ignore */
	slsi_log_clients_log_signal_fast(sdev, &sdev->log_clients, skb, SLSI_LOG_DIRECTION_TO_HOST);

	pid = fapi_get_u16(skb, receiver_pid);
	if (pid >= SLSI_TX_PROCESS_ID_UDI_MIN && pid <= SLSI_TX_PROCESS_ID_UDI_MAX) {
#ifdef CONFIG_SCSC_SMAPPER
		hip4_smapper_free_mapped_skb(skb);
#endif
		kfree_skb(skb);
		return 0;
	}

	if (fapi_is_ma(skb))
		return hip_sap_cont.sap[SAP_MA]->sap_handler(sdev, skb);

	if (fapi_is_mlme(skb))
		return hip_sap_cont.sap[SAP_MLME]->sap_handler(sdev, skb);

	if (fapi_is_debug(skb))
		return hip_sap_cont.sap[SAP_DBG]->sap_handler(sdev, skb);

	if (fapi_is_test(skb))
		return hip_sap_cont.sap[SAP_TST]->sap_handler(sdev, skb);

	return -EIO;
}

#ifdef CONFIG_SCSC_WLAN_TX_API
int slsi_hip_tx_done(struct slsi_dev *sdev, u32 colour, bool more)
{
	return hip_sap_cont.sap[SAP_MA]->sap_txdone(sdev, colour, more);
}
#endif
int slsi_hip_setup_ext(struct slsi_dev *sdev)
{
	u32 ret_val;
	mutex_lock(&sdev->hip.hip_mutex);

	/* Setup hip4 after initialization */
	ret_val = slsi_hip_setup(&sdev->hip);

#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
	if (sdev->hip.hip_priv) {
        slsi_lbm_setup(sdev->hip.hip_priv->bh_dat);
#ifdef CONFIG_SLSI_RFB_THREADED_NAPI
        slsi_lbm_setup(sdev->hip.hip_priv->bh_rfb);
#endif
    }
#endif
	mutex_unlock(&sdev->hip.hip_mutex);

	return ret_val;
}

#ifdef CONFIG_SCSC_SMAPPER
int slsi_hip_consume_smapper_entry(struct slsi_dev *sdev, struct sk_buff *skb)
{
	return hip4_smapper_consume_entry(sdev, &sdev->hip, skb);
}

struct sk_buff *slsi_hip_get_skb_from_smapper(struct slsi_dev *sdev, struct sk_buff *skb)
{
	return hip4_smapper_get_skb(sdev, &sdev->hip, skb);
}

void *slsi_hip_get_skb_data_from_smapper(struct slsi_dev *sdev, struct sk_buff *skb)
{
	return hip4_smapper_get_skb_data(sdev, &sdev->hip, skb);
}
#endif

int slsi_hip_stop(struct slsi_dev *sdev)
{
	mutex_lock(&sdev->hip.hip_mutex);

	if (atomic_read(&sdev->hip.hip_state) != SLSI_HIP_STATE_STARTED &&
	    atomic_read(&sdev->hip.hip_state) != SLSI_HIP_STATE_BLOCKED) {
		mutex_unlock(&sdev->hip.hip_mutex);
		return 0;
	}
	SLSI_DBG4(sdev, SLSI_HIP_INIT_DEINIT, "Update HIP state (SLSI_HIP_STATE_STOPPING)\n");
	atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_STOPPING);

	slsi_hip_deinit(&sdev->hip);

	SLSI_DBG4(sdev, SLSI_HIP_INIT_DEINIT, "Update HIP state (SLSI_HIP_STATE_STOPPED)\n");
	atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_STOPPED);

	mutex_unlock(&sdev->hip.hip_mutex);

#ifdef CONFIG_SCSC_WLAN_TPUT_MONITOR
	slsi_traffic_mon_deinit(sdev);
#endif
	return 0;
}

void slsi_hip_reprocess_skipped_ctrl_bh(struct slsi_dev *sdev)
{
	struct slsi_hip *hip = &sdev->hip;

	slsi_hip_sched_wq_ctrl(hip);
}

void slsi_hip_resume_wrapper(struct slsi_dev *sdev)
{
	SLSI_INFO(sdev, "Resume HIP\n");

	mutex_lock(&sdev->hip.hip_mutex);
	slsi_hip_resume(&sdev->hip);
	mutex_unlock(&sdev->hip.hip_mutex);

#ifdef CONFIG_SCSC_WLAN_TX_API
	slsi_txbp_resume(sdev);
#endif
}


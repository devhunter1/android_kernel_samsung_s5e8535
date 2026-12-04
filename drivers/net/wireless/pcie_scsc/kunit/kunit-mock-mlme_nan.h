/* SPDX-License-Identifier: GPL-2.0+ */

#ifndef __KUNIT_MOCK_MLME_NAN_H__
#define __KUNIT_MOCK_MLME_NAN_H__

#include "../mlme.h"
#include "../fapi.h"

#define slsi_mlme_nan_publish(args...)		kunit_mock_slsi_mlme_nan_publish(args)
#define slsi_mlme_ndp_terminate(args...)	kunit_mock_slsi_mlme_ndp_terminate(args)
#define slsi_mlme_ndp_response(args...)		kunit_mock_slsi_mlme_ndp_response(args)
#define slsi_mlme_nan_subscribe(args...)	kunit_mock_slsi_mlme_nan_subscribe(args)
#define slsi_mlme_nan_set_config(args...)	kunit_mock_slsi_mlme_nan_set_config(args)
#define slsi_mlme_nan_tx_followup(args...)	kunit_mock_slsi_mlme_nan_tx_followup(args)
#define slsi_mlme_nan_range_cancel_req(args...)	kunit_mock_slsi_mlme_nan_range_cancel_req(args)
#define slsi_mlme_nan_range_req(args...)	kunit_mock_slsi_mlme_nan_range_req(args)
#define slsi_mlme_nan_enable(args...)		kunit_mock_slsi_mlme_nan_enable(args)
#define slsi_mlme_ndp_request(args...)		kunit_mock_slsi_mlme_ndp_request(args)
#ifdef CONFIG_SCSC_WIFI_NAN_PAIRING
#define slsi_mlme_nan_bootstrapping_request(args...)	kunit_mock_slsi_mlme_nan_bootstrapping_request(args)
#define slsi_mlme_nan_bootstrapping_response(args...) kunit_mock_slsi_mlme_nan_bootstrapping_response(args)
#define slsi_mlme_nan_pairing_request(args...)		kunit_mock_slsi_mlme_nan_pairing_request(args)
#define slsi_mlme_nan_pairing_response(args...)		kunit_mock_slsi_mlme_nan_pairing_response(args)
#define slsi_mlme_nan_pairing_end(args...)			kunit_mock_slsi_mlme_nan_pairing_end(args)
#define slsi_mlme_nan_send_frame_mgmt(args...)		kunit_mock_slsi_mlme_nan_send_frame_mgmt(args)
#endif
#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
#define slsi_mlme_vendor_nan_set_command(args...)	kunit_mock_slsi_mlme_vendor_nan_set_command(args)
#endif


static int kunit_mock_slsi_mlme_nan_publish(struct slsi_dev *sdev, struct net_device *dev,
					    struct slsi_hal_nan_publish_req *hal_req,
					    u16 publish_id)
{
	struct netdev_vif   *ndev_vif = netdev_priv(dev);

	if (!ndev_vif)
		return 0;

	if (ndev_vif->nan.role == 0x11) {
		ndev_vif->nan.role = 0;
		return -EINVAL;
	}

	return 0;
}

static int kunit_mock_slsi_mlme_ndp_terminate(struct slsi_dev *sdev, struct net_device *dev,
					      u16 ndp_instance_id, u16 transaction_id)
{
	return 0;
}

static int kunit_mock_slsi_mlme_ndp_response(struct slsi_dev *sdev, struct net_device *dev,
					     struct slsi_hal_nan_data_path_indication_response *hal_req,
					     u16 local_ndp_instance_id)
{
	return 0;
}

static int kunit_mock_slsi_mlme_nan_subscribe(struct slsi_dev *sdev, struct net_device *dev,
					      struct slsi_hal_nan_subscribe_req *hal_req,
					      u16 subscribe_id)
{
	struct netdev_vif   *ndev_vif = netdev_priv(dev);

	if (!ndev_vif)
		return 0;

	if (ndev_vif->nan.role == 0x11) {
		ndev_vif->nan.role = 0;
		return -EINVAL;
	}

	return 0;
}

static int kunit_mock_slsi_mlme_nan_set_config(struct slsi_dev *sdev, struct net_device *dev,
					       struct slsi_hal_nan_config_req *hal_req)
{
	return 0;
}

static int kunit_mock_slsi_mlme_nan_tx_followup(struct slsi_dev *sdev, struct net_device *dev,
						struct slsi_hal_nan_transmit_followup_req *hal_req)
{
	return 1;
}

static int kunit_mock_slsi_mlme_nan_range_cancel_req(struct slsi_dev *sdev, struct net_device *dev)
{
	return 0;
}

static int kunit_mock_slsi_mlme_nan_range_req(struct slsi_dev *sdev, struct net_device *dev,
					      u8 count, struct slsi_rtt_config *nl_rtt_params)
{
	return 0;
}

static int kunit_mock_slsi_mlme_nan_enable(struct slsi_dev *sdev, struct net_device *dev,
					   struct slsi_hal_nan_enable_req *hal_req)
{
	struct netdev_vif   *ndev_vif = netdev_priv(dev);

	if (ndev_vif->sta.vif_status != SLSI_VIF_STATUS_CONNECTING)
		return 0;

	if (ndev_vif->sta.current_elna_value == 0x0)
		ndev_vif->nan.nan_enable_status = FAPI_RESULTCODE_SUCCESS;
	else if (ndev_vif->sta.current_elna_value == 0x9911)
		ndev_vif->nan.nan_enable_status = FAPI_RESULTCODE_INVALID_PARAMETERS;

	return -EINVAL;
}

static int kunit_mock_slsi_mlme_ndp_request(struct slsi_dev *sdev, struct net_device *dev,
					    struct slsi_hal_nan_data_path_initiator_req *hal_req,
					    u32 ndp_instance_id, u16 ndl_vif_id)
{
	struct netdev_vif   *ndev_vif = netdev_priv(dev);

	if (!ndev_vif)
		return 0;

	if (ndev_vif->nan.role == 0x11) {
		ndev_vif->nan.role = 0;
		return -EINVAL;
	}

	return 0;
}

#ifdef CONFIG_SCSC_WIFI_NAN_PAIRING
static int kunit_mock_slsi_mlme_nan_bootstrapping_request(struct slsi_dev *sdev, struct net_device *dev,
					struct slsi_hal_nan_bootstrapping_req *hal_req)
{
	if (!hal_req)
		return 0;

	if (hal_req->bootstrapping_method > 0xff)
		return WIFI_HAL_ERROR_INVALID_REQUEST_ID;

	return hal_req->bootstrapping_method;
}

static int kunit_mock_slsi_mlme_nan_bootstrapping_response(struct slsi_dev *sdev, struct net_device *dev,
					 struct slsi_hal_nan_bootstrapping_rsp *hal_req)
{
	if (!hal_req)
		return 0;

	return hal_req->rsp_code;
}

static int kunit_mock_slsi_mlme_nan_pairing_request(struct slsi_dev *sdev, struct net_device *dev,
				  struct slsi_hal_nan_pairing_req *hal_req)
{
	if (!hal_req)
		return 0;

	if (hal_req->requestor_instance_id == 11)
		return SLSI_HAL_NAN_STATUS_INTERNAL_FAILURE;

	return 0;
}

static int kunit_mock_slsi_mlme_nan_pairing_response(struct slsi_dev *sdev, struct net_device *dev,
				   struct slsi_hal_nan_pairing_rsp *hal_req)
{
	if (!hal_req)
		return 0;

	if (hal_req->rsp_code == 0xFA)
		return SLSI_HAL_NAN_STATUS_INTERNAL_FAILURE;

	return 0;
}

static int kunit_mock_slsi_mlme_nan_pairing_end(struct slsi_dev *sdev, struct net_device *dev,
			      struct slsi_hal_nan_pairing_end *hal_req)
{
	if (!hal_req)
		return 0;

	if (hal_req->transaction_id == 0xFA)
		return SLSI_HAL_NAN_STATUS_INTERNAL_FAILURE;

	return 0;
}

static int kunit_mock_slsi_mlme_nan_send_frame_mgmt(struct slsi_dev *sdev, struct net_device *dev, const u8 *frame, int frame_len,
				  u16 data_desc, u16 msg_type, u16 host_tag, u16 freq, u32 dwell_time, u32 period)
{
	return 0;
}
#endif

#ifdef CONFIG_SCSC_WIFI_NAN_ENABLE
static int kunit_mock_slsi_mlme_vendor_nan_set_command(struct slsi_dev *sdev, struct net_device *dev,
		struct slsi_hal_nan_vendor_cmd_data *hal_req, struct slsi_hal_nan_vendor_cmd_resp_data **hal_cfm)
{
	return 0;
}
#endif
#endif

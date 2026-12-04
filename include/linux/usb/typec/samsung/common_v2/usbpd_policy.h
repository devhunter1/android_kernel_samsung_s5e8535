#ifndef __USBPD_POLICY_H__
#define __USBPD_POLICY_H__

#if IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
#include <linux/usb/typec/samsung/common_v2/usbpd_msg.h>
#else
#include <linux/usb/typec/slsi/common_v2/usbpd_msg.h>
#include <linux/usb/typec/common/pdic_core.h>
#endif

/* Policy Engine States */
typedef enum {
	PE_Default_State,

	/* Source Port */
	PE_SRC_Startup,
	PE_SRC_Discovery,
	PE_SRC_Send_Capabilities,
	PE_SRC_Negotiate_Capability,
	PE_SRC_Transition_Supply,
	PE_SRC_Ready,
	PE_SRC_Disabled,
	PE_SRC_Capability_Response,
	PE_SRC_Hard_Reset,
	PE_SRC_Hard_Reset_Received,
	PE_SRC_Transition_to_default,
	PE_SRC_Give_Source_Cap,
	PE_SRC_Get_Sink_Cap,

	/* Sink Port */
	PE_SNK_Startup,
	PE_SNK_Discovery,
	PE_SNK_Wait_for_Capabilities,
	PE_SNK_Evaluate_Capability,
	PE_SNK_Select_Capability,
	PE_SNK_Transition_Sink,
	PE_SNK_Ready,
	PE_SNK_Hard_Reset,
	PE_SNK_Transition_to_default,
	PE_SNK_Give_Sink_Cap,
	PE_SNK_Get_Source_Cap,

	/* Soft Reset and Protocol Error */
	/* Source Port Soft Reset */
	PE_SRC_Send_Soft_Reset,
	PE_SRC_Soft_Reset,
	/* Sink Port Soft Reset */
	PE_SNK_Send_Soft_Reset,
	PE_SNK_Soft_Reset,

	/* Not Supported Message */
	/* Source Port Not Supported */
	PE_SRC_Send_Not_Supported,
	/* Sink Port Not Supported */
	PE_SNK_Send_Not_Supported,

	/* Source Alert */
	/* Sink Port Source Alert */
	PE_SNK_Source_Alert_Received,

	/* Source/Sink Extended Capabilities */
	/* Sink Port Get Source Capabilities Extended */
	PE_SNK_Get_Source_Cap_Ext,
	/* Source Port Give Source Capabilities Extended */
	PE_SRC_Give_Source_Cap_Ext,
	/* Source Port Give Source Capabilities Extended */
	PE_SNK_Give_Sink_Cap_Ext,

	/* Source Information */
	/* Source Port Give Source Information */
	PE_SRC_Give_Source_Info,

	/* Status Get Status */
	PE_Get_Status,
	/* Give Status */
	PE_Give_Status,

	/* Battery Capabilities */
	/* Give Battery Capabilities */
	PE_Give_Battery_Cap,

	/* Battery Status */
	/* Get Battery Status */
	PE_Get_Battery_Status,
	/* Give Battery Status */
	PE_Give_Battery_Status,

	/* Manufacturer Information */
	/* Give Manufacturer Information */
	PE_Give_Manufacturer_Info,

	/* Revision */
	/* Give Revision */
	PE_Give_Revision,

	/* Dual-Role Port */
	/* DFP to UFP Data Role Swap */
	PE_DRS_DFP_UFP_Change_to_UFP,
	/* UFP to DFP Data Role Swap */
	PE_DRS_UFP_DFP_Evaluate_Swap,
	PE_DRS_UFP_DFP_Accept_Swap,
	PE_DRS_UFP_DFP_Change_to_DFP,

	/* Source to Sink Power Role Swap */
	PE_PRS_SRC_SNK_Evaluate_Swap,
	PE_PRS_SRC_SNK_Accept_Swap,
	PE_PRS_SRC_SNK_Send_Swap,
	PE_PRS_SNK_SRC_Accept_Swap,
	PE_PRS_SNK_SRC_Send_Swap,
	PE_PRS_SNK_SRC_Reject_Swap,
	PE_PRS_SRC_SNK_Reject_PR_Swap,
	PE_PRS_SNK_SRC_Evaluate_Swap,
	PE_DRS_DFP_UFP_Evaluate_DR_Swap,
	PE_DRS_DFP_UFP_Reject_DR_Swap,
	PE_DRS_UFP_DFP_Send_DR_Swap,
	PE_DRS_UFP_DFP_Reject_DR_Swap,
	PE_DRS_DFP_UFP_Send_DR_Swap,

	/* Soft_Reset Hard_Reset => Error_Recovery */
	PE_GO_TO_Error_Recovery_Start,
	PE_PRS_SRC_SNK_Assert_Rd,
	PE_PRS_SRC_SNK_Source_on,
	PE_PRS_SRC_SNK_Wait_Source_on,
	PE_PRS_SNK_SRC_Transition_to_off,
	PE_PRS_SNK_SRC_Assert_Rp,
	PE_PRS_SNK_SRC_Source_on,
	PE_PRS_SNK_SRC_Source_on_wait,
	PE_PRS_SRC_SNK_Transition_off,
	PE_PRS_SNK_SRC_Transition_off,
	PE_GO_TO_Error_Recovery_End,
	/* END */
	PE_DRS_DFP_UFP_Accept_DR_Swap,
	PE_DRS_UFP_DFP_Evaluate_DR_Swap,
	PE_DRS_UFP_DFP_Accept_DR_Swap,

	PE_DR_SRC_Get_Source_Cap,
	PE_DR_SRC_Give_Sink_Cap,
	PE_DR_SNK_Get_Sink_Cap,
	PE_DR_SNK_Give_Source_Cap,
	PE_DR_SNK_Give_Source_Info,
	PE_VCS_Send_Swap,
	PE_VCS_Evaluate_Swap,
	PE_VCS_Accept_Swap,
	PE_VCS_Wait_for_VCONN,
	PE_VCS_Turn_Off_VCONN,
	PE_VCS_Turn_On_VCONN,
	PE_VCS_Send_PS_RDY,
	PE_DFP_VDM_Mode_Entry_Request,
	PE_DFP_VDM_Mode_Entry_ACKed,
	PE_DFP_VDM_Mode_Entry_NAKed,
	PE_DFP_VDM_Mode_Exit_Request,
	PE_DFP_VDM_Mode_Exit_ACKed,
	PE_UFP_VDM_Evaluate_Mode_Entry,
	PE_UFP_VDM_Mode_Entry_ACK,
	PE_UFP_VDM_Mode_Entry_NAK,
	PE_UFP_VDM_Mode_Exit,
	PE_UFP_VDM_Mode_Exit_ACK,
	PE_UFP_VDM_Mode_Exit_NAK,
	PE_UFP_VDM_Get_Identity,
	PE_UFP_VDM_Send_Identity,
	PE_UFP_VDM_Get_Identity_NAK,
	PE_UFP_VDM_Get_SVIDs,
	PE_UFP_VDM_Send_SVIDs,
	PE_UFP_VDM_Get_SVIDs_NAK,
	PE_UFP_VDM_Get_Modes,
	PE_UFP_VDM_Send_Modes,
	PE_UFP_VDM_Get_Modes_NAK,
	PE_UFP_VDM_Attention_Request,
	PE_UFP_VDM_Evaluate_Status,
	PE_UFP_VDM_Evaluate_Configure,
	PE_DFP_VDM_Identity_Request,
	PE_DFP_VDM_Identity_ACKed,
	PE_DFP_VDM_Identity_NAKed,
	PE_DFP_VDM_SVIDs_Request,
	PE_DFP_VDM_SVIDs_ACKed,
	PE_DFP_VDM_SVIDs_NAKed,
	PE_DFP_VDM_Modes_Request,
	PE_DFP_VDM_Modes_ACKed,
	PE_DFP_VDM_Modes_NAKed,
	PE_DFP_VDM_Mode_Exit_NAKed,
	PE_DFP_VDM_Status_Update,
	PE_DFP_VDM_Status_Update_ACKed,
	PE_DFP_VDM_Status_Update_NAKed,
	PE_DFP_VDM_DisplayPort_Configure,
	PE_DFP_VDM_DisplayPort_Configure_ACKed,
	PE_DFP_VDM_DisplayPort_Configure_NAKed,
	PE_DFP_VDM_Attention_Request,
	PE_DFP_VDM_Get_Identity,
	PE_DFP_VDM_Get_SVIDs,
	PE_DFP_VDM_Get_Modes,
	PE_DFP_VDM_Evaluate_Mode_Entry,
	PE_DFP_VDM_Evaluate_Attention,
	PE_DFP_VDM_Evaluate_Status_Update,
	PE_DFP_VDM_Evaluate_Configure,
	PE_DFP_VDM_Mode_Exit,
	PE_VCS_Reject_VCONN_Swap,
	PE_DFP_UVDM_Send_Message,
	PE_DFP_UVDM_Receive_Message,
	PE_SNK_Get_Source_Status,
	PE_DR_Send_Reject,
	Error_Recovery,
	PE_SNK_Transition_Sink_Short_Check,
	PE_Detach,
	PE_SNK_Discovery_Vbus_On,
	PE_SRC_Startup_Vbus_On,
	PE_SNK_Disabled,
	PE_SRC_Get_Sink_Cap_Received,
	PE_SRC_Transition_to_default_vbus_on,
	PE_BIST_Carrier_Mode,
} policy_state_t;

// Policy State 키-값 쌍 테이블
static const char* policy_state_strings[] = {
    [PE_Default_State] = "PE_Default_State",
    [PE_SRC_Startup] = "PE_SRC_Startup",
    [PE_SRC_Discovery] = "PE_SRC_Discovery",
    [PE_SRC_Send_Capabilities] = "PE_SRC_Send_Capabilities",
    [PE_SRC_Negotiate_Capability] = "PE_SRC_Negotiate_Capability",
    [PE_SRC_Transition_Supply] = "PE_SRC_Transition_Supply",
    [PE_SRC_Ready] = "PE_SRC_Ready",
    [PE_SRC_Disabled] = "PE_SRC_Disabled",
    [PE_SRC_Capability_Response] = "PE_SRC_Capability_Response",
    [PE_SRC_Hard_Reset] = "PE_SRC_Hard_Reset",
    [PE_SRC_Hard_Reset_Received] = "PE_SRC_Hard_Reset_Received",
    [PE_SRC_Transition_to_default] = "PE_SRC_Transition_to_default",
    [PE_SRC_Give_Source_Cap] = "PE_SRC_Give_Source_Cap",
    [PE_SRC_Get_Sink_Cap] = "PE_SRC_Get_Sink_Cap",
    [PE_SNK_Startup] = "PE_SNK_Startup",
    [PE_SNK_Discovery] = "PE_SNK_Discovery",
    [PE_SNK_Wait_for_Capabilities] = "PE_SNK_Wait_for_Capabilities",
    [PE_SNK_Evaluate_Capability] = "PE_SNK_Evaluate_Capability",
    [PE_SNK_Select_Capability] = "PE_SNK_Select_Capability",
    [PE_SNK_Transition_Sink] = "PE_SNK_Transition_Sink",
    [PE_SNK_Ready] = "PE_SNK_Ready",
    [PE_SNK_Hard_Reset] = "PE_SNK_Hard_Reset",
    [PE_SNK_Transition_to_default] = "PE_SNK_Transition_to_default",
    [PE_SNK_Give_Sink_Cap] = "PE_SNK_Give_Sink_Cap",
    [PE_SNK_Get_Source_Cap] = "PE_SNK_Get_Source_Cap",
    [PE_SRC_Send_Soft_Reset] = "PE_SRC_Send_Soft_Reset",
    [PE_SRC_Soft_Reset] = "PE_SRC_Soft_Reset",
    [PE_SNK_Send_Soft_Reset] = "PE_SNK_Send_Soft_Reset",
    [PE_SNK_Soft_Reset] = "PE_SNK_Soft_Reset",
    [PE_SRC_Send_Not_Supported] = "PE_SRC_Send_Not_Supported",
    [PE_SNK_Send_Not_Supported] = "PE_SNK_Send_Not_Supported",
    [PE_SNK_Source_Alert_Received] = "PE_SNK_Source_Alert_Received",
    [PE_SNK_Get_Source_Cap_Ext] = "PE_SNK_Get_Source_Cap_Ext",
    [PE_SRC_Give_Source_Cap_Ext] = "PE_SRC_Give_Source_Cap_Ext",
    [PE_SNK_Give_Sink_Cap_Ext] = "PE_SNK_Give_Sink_Cap_Ext",
    [PE_SRC_Give_Source_Info] = "PE_SRC_Give_Source_Info",
    [PE_Get_Status] = "PE_Get_Status",
    [PE_Give_Status] = "PE_Give_Status",
    [PE_Give_Battery_Cap] = "PE_Give_Battery_Cap",
    [PE_Get_Battery_Status] = "PE_Get_Battery_Status",
    [PE_Give_Battery_Status] = "PE_Give_Battery_Status",
    [PE_Give_Manufacturer_Info] = "PE_Give_Manufacturer_Info",
    [PE_Give_Revision] = "PE_Give_Revision",
    [PE_DRS_DFP_UFP_Change_to_UFP] = "PE_DRS_DFP_UFP_Change_to_UFP",
    [PE_DRS_UFP_DFP_Evaluate_Swap] = "PE_DRS_UFP_DFP_Evaluate_Swap",
    [PE_DRS_UFP_DFP_Accept_Swap] = "PE_DRS_UFP_DFP_Accept_Swap",
    [PE_DRS_UFP_DFP_Change_to_DFP] = "PE_DRS_UFP_DFP_Change_to_DFP",
    [PE_PRS_SRC_SNK_Evaluate_Swap] = "PE_PRS_SRC_SNK_Evaluate_Swap",
    [PE_PRS_SRC_SNK_Accept_Swap] = "PE_PRS_SRC_SNK_Accept_Swap",
    [PE_PRS_SRC_SNK_Assert_Rd] = "PE_PRS_SRC_SNK_Assert_Rd",
    [PE_PRS_SRC_SNK_Wait_Source_on] = "PE_PRS_SRC_SNK_Wait_Source_on",
    [PE_PRS_SRC_SNK_Send_Swap] = "PE_PRS_SRC_SNK_Send_Swap",
    [PE_PRS_SNK_SRC_Evaluate_Swap] = "PE_PRS_SNK_SRC_Evaluate_Swap",
    [PE_PRS_SNK_SRC_Accept_Swap] = "PE_PRS_SNK_SRC_Accept_Swap",
    [PE_PRS_SNK_SRC_Transition_to_off] = "PE_PRS_SNK_SRC_Transition_to_off",
    [PE_PRS_SNK_SRC_Assert_Rp] = "PE_PRS_SNK_SRC_Assert_Rp",
    [PE_PRS_SNK_SRC_Source_on] = "PE_PRS_SNK_SRC_Source_on",
    [PE_PRS_SNK_SRC_Send_Swap] = "PE_PRS_SNK_SRC_Send_Swap",
    [PE_PRS_SNK_SRC_Reject_Swap] = "PE_PRS_SNK_SRC_Reject_Swap",
    [PE_DR_SRC_Get_Source_Cap] = "PE_DR_SRC_Get_Source_Cap",
    [PE_DR_SRC_Give_Sink_Cap] = "PE_DR_SRC_Give_Sink_Cap",
    [PE_DR_SNK_Get_Sink_Cap] = "PE_DR_SNK_Get_Sink_Cap",
    [PE_DR_SNK_Give_Source_Cap] = "PE_DR_SNK_Give_Source_Cap",
    [PE_DR_SNK_Give_Source_Info] = "PE_DR_SNK_Give_Source_Info",
    [PE_VCS_Send_Swap] = "PE_VCS_Send_Swap",
    [PE_VCS_Evaluate_Swap] = "PE_VCS_Evaluate_Swap",
    [PE_VCS_Accept_Swap] = "PE_VCS_Accept_Swap",
    [PE_VCS_Reject_VCONN_Swap] = "PE_VCS_Reject_VCONN_Swap",
    [PE_VCS_Wait_for_VCONN] = "PE_VCS_Wait_for_VCONN",
    [PE_VCS_Turn_Off_VCONN] = "PE_VCS_Turn_Off_VCONN",
    [PE_VCS_Turn_On_VCONN] = "PE_VCS_Turn_On_VCONN",
    [PE_VCS_Send_PS_RDY] = "PE_VCS_Send_PS_RDY",
    [PE_DFP_VDM_Mode_Entry_Request] = "PE_DFP_VDM_Mode_Entry_Request",
    [PE_DFP_VDM_Mode_Entry_ACKed] = "PE_DFP_VDM_Mode_Entry_ACKed",
    [PE_DFP_VDM_Mode_Entry_NAKed] = "PE_DFP_VDM_Mode_Entry_NAKed",
    [PE_DFP_VDM_Mode_Exit_Request] = "PE_DFP_VDM_Mode_Exit_Request",
    [PE_DFP_VDM_Mode_Exit_ACKed] = "PE_DFP_VDM_Mode_Exit_ACKed",
    [PE_UFP_VDM_Evaluate_Mode_Entry] = "PE_UFP_VDM_Evaluate_Mode_Entry",
    [PE_UFP_VDM_Mode_Entry_ACK] = "PE_UFP_VDM_Mode_Entry_ACK",
    [PE_UFP_VDM_Mode_Entry_NAK] = "PE_UFP_VDM_Mode_Entry_NAK",
    [PE_UFP_VDM_Mode_Exit] = "PE_UFP_VDM_Mode_Exit",
    [PE_UFP_VDM_Mode_Exit_ACK] = "PE_UFP_VDM_Mode_Exit_ACK",
    [PE_UFP_VDM_Mode_Exit_NAK] = "PE_UFP_VDM_Mode_Exit_NAK",
    [PE_UFP_VDM_Get_Identity] = "PE_UFP_VDM_Get_Identity",
    [PE_UFP_VDM_Send_Identity] = "PE_UFP_VDM_Send_Identity",
    [PE_UFP_VDM_Get_Identity_NAK] = "PE_UFP_VDM_Get_Identity_NAK",
    [PE_UFP_VDM_Get_SVIDs] = "PE_UFP_VDM_Get_SVIDs",
    [PE_UFP_VDM_Send_SVIDs] = "PE_UFP_VDM_Send_SVIDs",
    [PE_UFP_VDM_Get_SVIDs_NAK] = "PE_UFP_VDM_Get_SVIDs_NAK",
    [PE_UFP_VDM_Get_Modes] = "PE_UFP_VDM_Get_Modes",
    [PE_UFP_VDM_Send_Modes] = "PE_UFP_VDM_Send_Modes",
    [PE_UFP_VDM_Get_Modes_NAK] = "PE_UFP_VDM_Get_Modes_NAK",
    [PE_UFP_VDM_Attention_Request] = "PE_UFP_VDM_Attention_Request",
    [PE_UFP_VDM_Evaluate_Status] = "PE_UFP_VDM_Evaluate_Status",
    [PE_UFP_VDM_Evaluate_Configure] = "PE_UFP_VDM_Evaluate_Configure",
    [PE_DFP_VDM_Identity_Request] = "PE_DFP_VDM_Identity_Request",
    [PE_DFP_VDM_Identity_ACKed] = "PE_DFP_VDM_Identity_ACKed",
    [PE_DFP_VDM_Identity_NAKed] = "PE_DFP_VDM_Identity_NAKed",
    [PE_DFP_VDM_SVIDs_Request] = "PE_DFP_VDM_SVIDs_Request",
    [PE_DFP_VDM_SVIDs_ACKed] = "PE_DFP_VDM_SVIDs_ACKed",
    [PE_DFP_VDM_SVIDs_NAKed] = "PE_DFP_VDM_SVIDs_NAKed",
    [PE_DFP_VDM_Modes_Request] = "PE_DFP_VDM_Modes_Request",
    [PE_DFP_VDM_Modes_ACKed] = "PE_DFP_VDM_Modes_ACKed",
    [PE_DFP_VDM_Modes_NAKed] = "PE_DFP_VDM_Modes_NAKed",
    [PE_DFP_VDM_Mode_Exit_NAKed] = "PE_DFP_VDM_Mode_Exit_NAKed",
    [PE_DFP_VDM_Status_Update] = "PE_DFP_VDM_Status_Update",
    [PE_DFP_VDM_Status_Update_ACKed] = "PE_DFP_VDM_Status_Update_ACKed",
    [PE_DFP_VDM_Status_Update_NAKed] = "PE_DFP_VDM_Status_Update_NAKed",
    [PE_DFP_VDM_DisplayPort_Configure] = "PE_DFP_VDM_DisplayPort_Configure",
    [PE_DFP_VDM_DisplayPort_Configure_ACKed] = "PE_DFP_VDM_DisplayPort_Configure_ACKed",
    [PE_DFP_VDM_DisplayPort_Configure_NAKed] = "PE_DFP_VDM_DisplayPort_Configure_NAKed",
    [PE_DFP_VDM_Attention_Request] = "PE_DFP_VDM_Attention_Request",
    [PE_PRS_SRC_SNK_Reject_PR_Swap] = "PE_PRS_SRC_SNK_Reject_PR_Swap",
    [PE_PRS_SRC_SNK_Transition_off] = "PE_PRS_SRC_SNK_Transition_off",
    [PE_PRS_SNK_SRC_Transition_off] = "PE_PRS_SNK_SRC_Transition_off",
    [PE_DRS_DFP_UFP_Evaluate_DR_Swap] = "PE_DRS_DFP_UFP_Evaluate_DR_Swap",
    [PE_DRS_DFP_UFP_Accept_DR_Swap] = "PE_DRS_DFP_UFP_Accept_DR_Swap",
    [PE_DRS_DFP_UFP_Send_DR_Swap] = "PE_DRS_DFP_UFP_Send_DR_Swap",
    [PE_DRS_DFP_UFP_Reject_DR_Swap] = "PE_DRS_DFP_UFP_Reject_DR_Swap",
    [PE_DRS_UFP_DFP_Evaluate_DR_Swap] = "PE_DRS_UFP_DFP_Evaluate_DR_Swap",
    [PE_DRS_UFP_DFP_Accept_DR_Swap] = "PE_DRS_UFP_DFP_Accept_DR_Swap",
    [PE_DRS_UFP_DFP_Send_DR_Swap] = "PE_DRS_UFP_DFP_Send_DR_Swap",
    [PE_DRS_UFP_DFP_Reject_DR_Swap] = "PE_DRS_UFP_DFP_Reject_DR_Swap",
    [PE_DFP_UVDM_Send_Message] = "PE_DFP_UVDM_Send_Message",
    [PE_DFP_UVDM_Receive_Message] = "PE_DFP_UVDM_Receive_Message",
    [PE_SNK_Get_Source_Status] = "PE_SNK_Get_Source_Status",
    [PE_DR_Send_Reject] = "PE_DR_Send_Reject",
    [Error_Recovery] = "Error_Recovery",
    [PE_SNK_Transition_Sink_Short_Check] = "PE_SNK_Transition_Sink_Short_Check",
    [PE_Detach] = "PE_Detach",
    [PE_SNK_Discovery_Vbus_On] = "PE_SNK_Discovery_Vbus_On",
    [PE_SRC_Startup_Vbus_On] = "PE_SRC_Startup_Vbus_On",
    [PE_SNK_Disabled] = "PE_SNK_Disabled",
    [PE_SRC_Get_Sink_Cap_Received] = "PE_SRC_Get_Sink_Cap_Received",
    [PE_PRS_SNK_SRC_Source_on_wait] = "PE_PRS_SNK_SRC_Source_on_wait",
    [PE_PRS_SRC_SNK_Source_on] = "PE_PRS_SRC_SNK_Source_on",
    [PE_DFP_VDM_Get_Identity] = "PE_DFP_VDM_Get_Identity",
    [PE_DFP_VDM_Get_SVIDs] = "PE_DFP_VDM_Get_SVIDs",
    [PE_DFP_VDM_Get_Modes] = "PE_DFP_VDM_Get_Modes",
    [PE_DFP_VDM_Evaluate_Mode_Entry] = "PE_DFP_VDM_Evaluate_Mode_Entry",
    [PE_DFP_VDM_Evaluate_Attention] = "PE_DFP_VDM_Evaluate_Attention",
    [PE_DFP_VDM_Evaluate_Status_Update] = "PE_DFP_VDM_Evaluate_Status_Upate",
    [PE_DFP_VDM_Evaluate_Configure] = "PE_DFP_VDM_Evaluate_Configure",
    [PE_DFP_VDM_Mode_Exit] = "PE_DFP_VDM_Mode_Exit",
    [PE_SRC_Transition_to_default_vbus_on] = "PE_SRC_Transition_to_default_vbus_on",
    [PE_BIST_Carrier_Mode] = "PE_BIST_Carrier_Mode",
};

struct policy_data {
	policy_state_t		state;
	uint64_t		event[2];
	msg_header_type         tx_msg_header;
	msg_header_type		rx_msg_header;
	data_obj_type           tx_data_obj[USBPD_MAX_COUNT_MSG_OBJECT];
	data_obj_type		rx_data_obj[USBPD_MAX_COUNT_MSG_OBJECT];
	data_obj_type		rx_dp_vdm[USBPD_MAX_COUNT_MSG_OBJECT];
	bool			rx_hardreset;
	bool			rx_softreset;
	bool			plug;
	bool			plug_valid;
	bool			abnormal_state;
	bool			send_sink_cap;
	bool			txhardresetflag;
	bool			pd_support;
	bool			pps_enable;
	bool			cap_mismatch;
	int				send_reject;
	bool			pd_src_ready;
	bool			got_pps_apdo;
	bool			not_support_svid_ack;
	bool			get_src_cap_ext;
	int				selected_pdo_type;
	int				selected_pdo_num;
	int				requested_pdo_type;
	int				requested_pdo_num;
	int			got_ufp_vdm;
	bool			probe_reset;
	int			snk_tx_ng_retry;
	bool			need_check_pps_clk;
};


#endif

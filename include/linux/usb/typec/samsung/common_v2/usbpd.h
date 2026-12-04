#ifndef __USBPD_H__
#define __USBPD_H__

#include <linux/time.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/ktime.h>
#include <linux/power_supply.h>
#include <linux/usb/typec.h>

#if IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
#include <linux/usb/typec/samsung/common_v2/usbpd_msg.h>
#include <linux/usb/typec/samsung/common_v2/usbpd_policy.h>
#include <linux/usb/typec/samsung/common_v2/usbpd_noti.h>
#include <linux/usb/typec/samsung/common_v2/usbpd_ext.h>
#include <linux/misc/samsung/ifconn/ifconn_notifier.h>
#include <linux/misc/samsung/muic/common_v2/muic.h>
#else // FOR MX
#include <linux/usb/typec/slsi/common_v2/usbpd_msg.h>
#include <linux/usb/typec/slsi/common_v2/usbpd_policy.h>
#include <linux/usb/typec/slsi/common_v2/usbpd_ext.h>
#include <linux/usb/typec/slsi/common_v2/usbpd_noti.h>
#include <linux/usb/typec/slsi/common_v2/usbpd_log.h>
#include <linux/usb/typec/slsi/common_v2/s2m_pdic_notifier.h>
#include <linux/usb/typec/common/pdic_notifier.h>
#include <linux/usb/typec/common/pdic_core.h>
#include <linux/muic/common/muic.h>
#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG) && IS_ENABLED(CONFIG_USB_TYPEC_MANAGER_NOTIFIER)
#if IS_ENABLED(CONFIG_BATTERY_NOTIFIER)
#include <linux/battery/battery_notifier.h>
#else
#include <linux/battery/sec_pd.h>
#endif
#endif

#if IS_ENABLED(CONFIG_IF_CB_MANAGER)
#include <linux/usb/typec/manager/if_cb_manager.h>
#endif

#if IS_ENABLED(CONFIG_PDIC_NOTIFIER)
#include <linux/usb/typec/common/pdic_sysfs.h>
#endif

#endif


#define MAX_CHARGING_VOLT		12000 /* 12V */
#define USBPD_VOLT_UNIT			50 /* 50mV */
#define USBPD_CURRENT_UNIT		10 /* 10mA */
#define USBPD_POWER_UNIT		250 /* 250mW */
#define USBPD_PPS_VOLT_UNIT			100 /* 50mV */
#define USBPD_PPS_CURRENT_UNIT		50 /* 10mA */
#define USBPD_PPS_RQ_VOLT_UNIT			20 /* 50mV */
#define USBPD_PPS_RQ_CURRENT_UNIT		50 /* 10mA */

/* Counter */
#define USBPD_nMessageIDCount		(7)
#define USBPD_nRetryCount		(3)
#define USBPD_nHardResetCount		(4)
#define USBPD_nCapsCount		(16)
#define USBPD_nDiscoverIdentityCount	(20)

/* Timer */
#define tReceive		(10)	/* 0.9 ~ 1.1ms * 2~3 restrans*/
#define tSrcTransition		(25)	/* 25~35 ms */
#define tPSSourceOn		(440)	/* 390~480 ms */
#define tPSSourceOff		(750)	/* 750~960 ms */
#if defined(CONFIG_SEC_FACTORY)
#define tSenderResponse		(1100)	/* for UCT300 */
#else
#define tSenderResponse (pd_data->specification_revision == USBPD_PD3_0 ? 28:25) /* 24~30ms */
#endif
#define tSenderResponseSRC	(300)	/* 1000 ms */
#define tSendSourceCap		(10)	/* 1~2 s */
#define tPSHardReset		(22)	/* 25~35 ms */
#define tSinkWaitCap		(2500)	/* 2.1~2.5 s  */
#define tPSTransition		(500)	/* 450~550 ms */
#define tVCONNSourceOn		(100)	/* 24~30 ms */
#define tVDMSenderResponse	(35)	/* 24~30 ms */
#define tVDMWaitModeEntry	(50)	/* 40~50  ms */
#define tVDMWaitModeExit	(50)    /* 40~50  ms */
#define tDiscoverIdentity	(50)	/* 40~50  ms */
#define tSwapSourceStart        (20)	/* 20  ms */
#define tTypeCSinkWaitCap       (550)	/* 310~620 ms */
#define tTypeCSendSourceCap (100) /* 100~200ms */
#define tSrcRecover (880) /* 660~1000ms */
#define tNoResponse (5500) /* 660~1000ms */
#define tDRPtry (75) /* 75~150ms */
#define tTryCCDebounce (18) /* 10~20ms */
#define tSafe0V (650) /* ~650ms */
#define tErrorRecovery (200) /* ~200ms */

/* Custom Timer */
#define tStartAmsMargin (100)

#if IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)

#define TypeC_DP_SUPPORT	(0xFF01)
#define DUAL_ROLE_SET_MODE_WAIT_MS 2000

#define usbpd_info pr_info
#define usbpd_err pr_err


enum usbpd_port_data_role {
	USBPD_UFP,
	USBPD_DFP,
};

enum usbpd_port_power_role {
	USBPD_SINK,
	USBPD_SOURCE,
	USBPD_DRP,
};

enum usbpd_port_vconn_role {
	USBPD_VCONN_OFF,
	USBPD_VCONN_ON,
};

enum
{
	FPDO_TYPE = 0,
	APDO_TYPE,
	VPDO_TYPE,
};

enum {
	RID_UNDEFINED	= 0,
	RID_000K		= 1,
	RID_001K		= 2,
	RID_255K		= 3,
	RID_301K		= 4,
	RID_523K		= 5,
	RID_619K		= 6,
	RID_OPEN		= 7,
	RID_056K		= 8,
};
#endif


static inline int _psy_set_prop(const char *str, int psp, int intval)
{
	struct power_supply *psy = power_supply_get_by_name(str);
	union power_supply_propval val;
	int ret;

	if (!psy) {
		pr_info("%s, Fail to get psy (%s)\n", __func__, str);
		return -EINVAL;
	}

	val.intval = intval;
	ret = psy->desc->set_property(psy, (enum power_supply_property)psp, &val);
	if (ret < 0)
		pr_info("%s, Fail to set prop (%d)\n", __func__, psp);

	return ret;
}

static inline int _psy_get_prop(const char *str, int psp)
{
	struct power_supply *psy = power_supply_get_by_name(str);
	union power_supply_propval val;

	if (psy) {
		if (psy->desc->get_property(psy, (enum power_supply_property)psp, &val)) {
			pr_info("%s, Fail to get prop (%d)\n", __func__, psp);
			return -EINVAL;
		}
	} else {
		pr_info("%s, Fail to get psy (%s)\n", __func__, str);
		return -EINVAL;
	}

	return val.intval;
}

static inline bool get_vbus_on(void)
{
	return _psy_get_prop("muic-manager", POWER_SUPPLY_LSI_PROP_PM_VCHGIN);
}

enum s2m_pdic_power_role {
	PDIC_SINK,
	PDIC_SOURCE
};

typedef enum {
	VBUS_OFF = 0,
	VBUS_ON = 1,
} PDIC_VBUS_SEL;

/* Protocol States */
typedef enum {
	/* Rx */
	PRL_Rx_Layer_Reset_for_Receive	= 0x11,
	PRL_Rx_Wait_for_PHY_Message	= 0x12,
	PRL_Rx_Send_GoodCRC		= 0x13,
	PRL_Rx_Store_MessageID		= 0x14,
	PRL_Rx_Check_MessageID		= 0x15,

	/* Tx */
	PRL_Tx_PHY_Layer_Reset		= 0x21,
	PRL_Tx_Wait_for_Message_Request	= 0x22,
	PRL_Tx_Layer_Reset_for_Transmit	= 0x23,
	PRL_Tx_Construct_Message	= 0x24,
	PRL_Tx_Wait_for_PHY_Response	= 0x25,
	PRL_Tx_Match_MessageID		= 0x26,
	PRL_Tx_Message_Sent		= 0x27,
	PRL_Tx_Check_RetryCounter	= 0x28,
	PRL_Tx_Transmission_Error	= 0x29,
	PRL_Tx_Discard_Message		= 0x2A,
} protocol_state;


typedef enum usbpd_manager_command {
	MANAGER_REQ_GET_SNKCAP			= 1,
	MANAGER_REQ_GOTOMIN			= 1 << 2,
	MANAGER_REQ_SRCCAP_CHANGE		= 1 << 3,
	MANAGER_REQ_PR_SWAP			= 1 << 4,
	MANAGER_REQ_DR_SWAP			= 1 << 5,
	MANAGER_REQ_VCONN_SWAP			= 1 << 6,
	MANAGER_REQ_VDM_DISCOVER_IDENTITY	= 1 << 7,
	MANAGER_REQ_VDM_DISCOVER_SVID		= 1 << 8,
	MANAGER_REQ_VDM_DISCOVER_MODE		= 1 << 9,
	MANAGER_REQ_VDM_ENTER_MODE		= 1 << 10,
	MANAGER_REQ_VDM_EXIT_MODE		= 1 << 11,
	MANAGER_REQ_VDM_ATTENTION		= 1 << 12,
	MANAGER_REQ_VDM_STATUS_UPDATE		= 1 << 13,
	MANAGER_REQ_VDM_DisplayPort_Configure	= 1 << 14,
	MANAGER_REQ_NEW_POWER_SRC		= 1 << 15,
	MANAGER_REQ_UVDM_SEND_MESSAGE		= 1 << 16,
	MANAGER_REQ_UVDM_RECEIVE_MESSAGE	= 1 << 17,
	MANAGER_REQ_GET_SRC_CAP			= 1 << 18,
	MANAGER_REQ_ERROR_RECOVERY		= 1 << 19,
	MANAGER_REQ_SOFT_RESET			= 1 << 20,
	MANAGER_REQ_GET_SRC_CAP_EXT		= 1 << 21,
} usbpd_manager_command_type;

typedef enum usbpd_manager_event {
	MANAGER_DISCOVER_IDENTITY_ACKED	= 0,
	MANAGER_DISCOVER_IDENTITY_NAKED	= 1,
	MANAGER_DISCOVER_SVID_ACKED	= 2,
	MANAGER_DISCOVER_SVID_NAKED	= 3,
	MANAGER_DISCOVER_MODE_ACKED	= 4,
	MANAGER_DISCOVER_MODE_NAKED	= 5,
	MANAGER_ENTER_MODE_ACKED	= 6,
	MANAGER_ENTER_MODE_NAKED	= 7,
	MANAGER_EXIT_MODE_ACKED		= 8,
	MANAGER_EXIT_MODE_NAKED		= 9,
	MANAGER_ATTENTION_REQUEST	= 10,
	MANAGER_STATUS_UPDATE_ACKED	= 11,
	MANAGER_STATUS_UPDATE_NAKED	= 12,
	MANAGER_DisplayPort_Configure_ACKED	= 13,
	MANAGER_DisplayPort_Configure_NACKED	= 14,
	MANAGER_NEW_POWER_SRC		= 15,
	MANAGER_UVDM_SEND_MESSAGE		= 16,
	MANAGER_UVDM_RECEIVE_MESSAGE		= 17,
	MANAGER_START_DISCOVER_IDENTITY	= 18,
	MANAGER_GET_SRC_CAP			= 19,
	MANAGER_SEND_PR_SWAP	= 20,
	MANAGER_SEND_DR_SWAP	= 21,
	MANAGER_CAP_MISMATCH	= 22,
	MANAGER_GET_SRC_CAP_EXT	= 23,
} usbpd_manager_event_type;

typedef enum usbpd_msg_status {
    Event_None                  =  0,
    MSG_GOODCRC                 =  1,
    MSG_ACCEPT                  =  2,
    MSG_PSRDY                   =  3,
    MSG_REQUEST                 =  4,
    MSG_REJECT                  =  5,
    MSG_WAIT                    =  6,
    MSG_ERROR                   =  7,
    MSG_PING                    =  8,
    MSG_GET_SNK_CAP             =  9,
    MSG_GET_SRC_CAP             = 10,
    MSG_SNK_CAP                 = 11,
    MSG_SRC_CAP                 = 12,
    MSG_PR_SWAP                 = 13,
    MSG_DR_SWAP                 = 14,
    MSG_VCONN_SWAP              = 15,
    VDM_DISCOVER_IDENTITY       = 16,
    VDM_DISCOVER_SVID           = 17,
    VDM_DISCOVER_MODE           = 18,
    VDM_ENTER_MODE              = 19,
    VDM_EXIT_MODE               = 20,
    VDM_ATTENTION               = 21,
    VDM_DP_STATUS_UPDATE        = 22,
    VDM_DP_CONFIGURE            = 23,
    MSG_SOFTRESET               = 24,
    PLUG_DETACH                 = 25,
    PLUG_ATTACH                 = 26,
    MSG_HARDRESET               = 27,
    PD_DETECT                   = 28,
    MSG_UVDM                    = 29,
    MSG_PASS                    = 30,
    MSG_RID                     = 31,
    MSG_NOT_SUPPORTED           = 32,
    MSG_GET_SOURCE_CAP_EXT 	= 33,
    MSG_GET_STATUS              = 34,
    MSG_GET_PPS_STATUS          = 35,
    MSG_GET_SINK_CAP_EXT   	= 36,
    MSG_BATTERY_STATUS          = 37,
    MSG_ALERT                   = 38,
    MSG_SOURCE_CAPABILITIES_EXT = 39,
    MSG_STATUS                  = 40,
    MSG_GET_BATTERY_CAP         = 41,
    MSG_GET_BATTERY_STATUS      = 42,
    MSG_BATTERY_CAPABILITIES    = 43,
    MSG_GET_MANUFACTURER_INFO   = 44,
    MSG_MANUFACTURER_INFO       = 45,
    MSG_PPS_STATUS              = 46,
    MSG_SINK_CAPABILITIES_EXT 	= 47,
    MSG_NONE                    = 48,
    MSG_RESERVED                = 49,
    MSG_GET_REVISION            = 50,
    MSG_GET_SOURCE_INFO         = 51,
    MSG_UVDM_MSG_NOT_SAMSUNG    = 52,
    MSG_SECURITY_REQUEST	= 53,
    MSG_SECURITY_RESPONSE	= 54,
    MSG_GET_COUNTRY_CODES	= 55,
    MSG_COUNTRY_INFO		= 56,
    MSG_COUNTRY_CODES		= 57,
    MSG_FR_SWAP		 	= 58,
    MSG_BIST		 	= 59,

    EVENT_ATTACH_AS_SRC      = 65,
    EVENT_ATTACH_AS_SNK      = 66,
    EVENT_SRC_CAP_OK         = 67,
    EVENT_SRC_CAP_NG         = 68,
    EVENT_VBUS_DETECTED      = 69,
    EVENT_STATE_DONE         = 70,
    EVENT_TIMEOUT            = 71,
    EVENT_SEND_SOFT_RESET    = 72,
    EVENT_SHORT_CHECK        = 73,
    EVENT_DETACH             = 74,
    EVENT_HARD_RESET         = 75,
    EVENT_SOFT_RESET         = 76,
    EVENT_VBUS_ON            = 77,
    EVENT_VBUS_OFF           = 78,
    EVENT_DISABLE            = 79,
    EVENT_MISMATCH           = 80,
    EVENT_MODAL_OPERATION    = 81,
    EVENT_RECEIVE_NAK        = 82,
    EVENT_RECEIVE_ACK        = 83,
    EVENT_SEND_NAK           = 84,
    EVENT_SEND_ACK           = 85,
    EVENT_SEND_VDM           = 86,
    EVENT_BATTERY_STATUS     = 87,
    EVENT_GET_STATUS         = 88,
    EVENT_REJECT             = 89,
    EVENT_NOT_SUPPORT        = 90,
    EVENT_VCONN_OFF          = 91,
    EVENT_VCONN_ON           = 92,
    EVENT_SEND_HARD_RESET    = 93,
      
    CMD_START                 = 100,
    CMD_GET_SNKCAP            = 101,
    CMD_GOTOMIN               = 102,
    CMD_SRCCAP_CHANGE         = 103,
    CMD_PR_SWAP               = 104,
    CMD_DR_SWAP               = 105,
    CMD_VCONN_SWAP            = 106,
    CMD_VDM_DISCOVER_IDENTITY = 107,
    CMD_VDM_DISCOVER_SVID     = 108,
    CMD_VDM_DISCOVER_MODE     = 109,
    CMD_VDM_ENTER_MODE        = 110,
    CMD_VDM_EXIT_MODE         = 111,
    CMD_VDM_ATTENTION         = 112,
    CMD_VDM_STATUS_UPDATE     = 113,
    CMD_VDM_DISPLAYPORT_CONFIGURE = 114,
    CMD_NEW_POWER_SRC         = 115,
    CMD_UVDM_SEND_MESSAGE     = 116,
    CMD_UVDM_RECEIVE_MESSAGE  = 117,
    CMD_GET_SRC_CAP           = 118,
    CMD_ERROR_RECOVERY        = 119,
    CMD_SOFT_RESET            = 120,
    CMD_GET_SRC_CAP_EXT       = 121,
    CMD_END                   = 122,
} usbpd_event_type;

// USBPD Event Key-Value Table
static const char * const usbpd_event_strings[] = {
    [Event_None]                 = "Event_None",
    [MSG_GOODCRC]                = "MSG_GOODCRC",
    [MSG_ACCEPT]                 = "MSG_ACCEPT",
    [MSG_PSRDY]                  = "MSG_PSRDY",
    [MSG_REQUEST]                = "MSG_REQUEST",
    [MSG_REJECT]                 = "MSG_REJECT",
    [MSG_WAIT]                   = "MSG_WAIT",
    [MSG_ERROR]                  = "MSG_ERROR",
    [MSG_PING]                   = "MSG_PING",
    [MSG_GET_SNK_CAP]            = "MSG_GET_SNK_CAP",
    [MSG_GET_SRC_CAP]            = "MSG_GET_SRC_CAP",
    [MSG_SNK_CAP]                = "MSG_SNK_CAP",
    [MSG_SRC_CAP]                = "MSG_SRC_CAP",
    [MSG_PR_SWAP]                = "MSG_PR_SWAP",
    [MSG_DR_SWAP]                = "MSG_DR_SWAP",
    [MSG_VCONN_SWAP]             = "MSG_VCONN_SWAP",
    [VDM_DISCOVER_IDENTITY]      = "VDM_DISCOVER_IDENTITY",
    [VDM_DISCOVER_SVID]          = "VDM_DISCOVER_SVID",
    [VDM_DISCOVER_MODE]          = "VDM_DISCOVER_MODE",
    [VDM_ENTER_MODE]             = "VDM_ENTER_MODE",
    [VDM_EXIT_MODE]              = "VDM_EXIT_MODE",
    [VDM_ATTENTION]              = "VDM_ATTENTION",
    [VDM_DP_STATUS_UPDATE]       = "VDM_DP_STATUS_UPDATE",
    [VDM_DP_CONFIGURE]           = "VDM_DP_CONFIGURE",
    [MSG_SOFTRESET]              = "MSG_SOFTRESET",
    [MSG_HARDRESET]              = "MSG_HARDRESET",
    [PD_DETECT]                  = "PD_DETECT",
    [MSG_UVDM]                   = "MSG_UVDM",
    [MSG_PASS]                   = "MSG_PASS",
    [MSG_RID]                    = "MSG_RID",
    [MSG_NOT_SUPPORTED]		 = "MSG_NOT_SUPPORTED",
    [MSG_GET_SOURCE_CAP_EXT]	 = "MSG_GET_SOURCE_CAP_EXT",
    [MSG_GET_STATUS]             = "MSG_GET_STATUS",
    [MSG_GET_PPS_STATUS]         = "MSG_GET_PPS_STATUS",
    [MSG_GET_SINK_CAP_EXT]	 = "MSG_GET_SINK_CAP_EXT",
    [MSG_BATTERY_STATUS]         = "MSG_BATTERY_STATUS",
    [MSG_ALERT]                  = "MSG_ALERT",
    [MSG_SOURCE_CAPABILITIES_EXT]  = "MSG_SOURCE_CAPABILITIES_EXT",
    [MSG_STATUS]                 = "MSG_STATUS",
    [MSG_GET_BATTERY_CAP]        = "MSG_GET_BATTERY_CAP",
    [MSG_GET_BATTERY_STATUS]     = "MSG_GET_BATTERY_STATUS",
    [MSG_BATTERY_CAPABILITIES]   = "MSG_BATTERY_CAPABILITIES",
    [MSG_GET_MANUFACTURER_INFO]  = "MSG_GET_MANUFACTURER_INFO",
    [MSG_MANUFACTURER_INFO]      = "MSG_MANUFACTURER_INFO",
    [MSG_PPS_STATUS]             = "MSG_PPS_STATUS",
    [MSG_SINK_CAPABILITIES_EXT]  = "MSG_SINK_CAPABILITIES_EXT",
    [MSG_NONE]                   = "MSG_NONE",
    [MSG_RESERVED]               = "MSG_RESERVED",
    [MSG_GET_REVISION]           = "MSG_GET_REVISION",
    [MSG_GET_SOURCE_INFO]        = "MSG_GET_SOURCE_INFO",
    [MSG_UVDM_MSG_NOT_SAMSUNG]   = "MSG_UVDM_MSG_NOT_SAMSUNG",
    [MSG_SECURITY_REQUEST]	 = "MSG_SECURITY_REQUEST",
    [MSG_SECURITY_RESPONSE]	 = "MSG_SECURITY_RESPONSE",
    [MSG_GET_COUNTRY_CODES]	 = "MSG_GET_COUNTRY_CODES",
    [MSG_COUNTRY_INFO]		 = "MSG_COUNTRY_INFO",
    [MSG_COUNTRY_CODES]		 = "MSG_COUNTRY_CODES",
    [MSG_FR_SWAP]		 = "MSG_FR_SWAP",
    [MSG_BIST]			 = "MSG_BIST",
/* EVENT */
    [EVENT_ATTACH_AS_SRC]       = "EVENT_ATTACH_AS_SRC",
    [EVENT_ATTACH_AS_SNK]       = "EVENT_ATTACH_AS_SNK",
    [EVENT_SRC_CAP_OK]		= "EVENT_SRC_CAP_OK",
    [EVENT_SRC_CAP_NG]		= "EVENT_SRC_CAP_NG",
    [EVENT_VBUS_DETECTED]	= "EVENT_VBUS_DETECTED",
    [EVENT_STATE_DONE]		= "EVENT_STATE_DONE",
    [EVENT_TIMEOUT]		= "EVENT_TIMEOUT",
    [EVENT_SEND_SOFT_RESET]	= "EVENT_SEND_SOFT_RESET",
    [EVENT_SHORT_CHECK]		= "EVENT_SHORT_CHECK",
    [EVENT_DETACH]		= "EVENT_DETACH",
    [EVENT_HARD_RESET]		= "EVENT_HARD_RESET",
    [EVENT_SOFT_RESET]		= "EVENT_SOFT_RESET",
    [EVENT_VBUS_ON]		= "EVENT_VBUS_ON",
    [EVENT_VBUS_OFF]		= "EVENT_VBUS_OFF",
    [EVENT_DISABLE]		= "EVENT_DISABLE",
    [EVENT_MISMATCH]		= "EVENT_MISMATCH",
    [EVENT_MODAL_OPERATION]	= "EVENT_MODAL_OPERATION",
    [EVENT_RECEIVE_ACK]		= "EVENT_RECEIVE_ACK",
    [EVENT_RECEIVE_NAK]		= "EVENT_RECEIVE_NAK",
    [EVENT_SEND_ACK]		= "EVENT_SEND_ACK",
    [EVENT_SEND_NAK]		= "EVENT_SEND_NAK",
    [EVENT_SEND_VDM]		= "EVENT_SEND_VDM",
    [EVENT_BATTERY_STATUS]	= "BATTERY_STATUS",
    [EVENT_GET_STATUS]		= "EVENT_GET_STATUS",
    [EVENT_REJECT]		= "EVENT_REJECT",
    [EVENT_NOT_SUPPORT]		= "EVENT_NOT_SUPPORT",
    [EVENT_VCONN_OFF]		= "EVENT_VCONN_OFF",
    [EVENT_VCONN_ON]		= "EVENT_VCONN_ON",
    [EVENT_SEND_HARD_RESET]	= "EVENT_SEND_HARD_RESET",
/* CMD */
    [CMD_START]			= "CMD_START",
    [CMD_GET_SNKCAP]		= "CMD_GET_SNKCAP",
    [CMD_GOTOMIN]		= "CMD_GOTOMIN",
    [CMD_SRCCAP_CHANGE]		= "CMD_SRCCAP_CHANGE",
    [CMD_PR_SWAP]		= "CMD_PR_SWAP",
    [CMD_DR_SWAP]		= "CMD_DR_SWAP",
    [CMD_VCONN_SWAP]		= "CMD_VCONN_SWAP",
    [CMD_VDM_DISCOVER_IDENTITY] = "CMD_VDM_DISCOVER_IDENTITY",
    [CMD_VDM_DISCOVER_SVID]	= "CMD_VDM_DISCOVER_SVID",
    [CMD_VDM_DISCOVER_MODE]	= "CMD_VDM_DISCOVER_MODE",
    [CMD_VDM_ENTER_MODE]	= "CMD_VDM_ENTER_MODE",
    [CMD_VDM_EXIT_MODE]		= "CMD_VDM_EXIT_MODE",
    [CMD_VDM_ATTENTION]		= "CMD_VDM_ATTENTION",
    [CMD_VDM_STATUS_UPDATE]	= "CMD_VDM_STATUS_UPDATE",
    [CMD_VDM_DISPLAYPORT_CONFIGURE] = "CMD_VDM_DISPLAYPORT_CONFIGURE",
    [CMD_NEW_POWER_SRC]		= "CMD_NEW_POWER_SRC",
    [CMD_UVDM_SEND_MESSAGE]	= "CMD_UVDM_SEND_MESSAGE",
    [CMD_UVDM_RECEIVE_MESSAGE]	="CMD_UVDM_RECEIVE_MESSAGE",
    [CMD_GET_SRC_CAP]		= "CMD_GET_SRC_CAP",
    [CMD_ERROR_RECOVERY] 	= "CMD_ERROR_RECOVERY",
    [CMD_SOFT_RESET]		= "CMD_SOFT_RESET",
    [CMD_GET_SRC_CAP_EXT]	= "CMD_GET_SRC_CAP_EXT",
    [CMD_END]			= "CMD_END",
};

/* Timer */
enum usbpd_timer_id {
	DISCOVER_IDENTITY_TIMER   = 1,
	HARD_RESET_COMPLETE_TIMER = 2,
	NO_RESPONSE_TIMER         = 3,
	PS_HARD_RESET_TIMER       = 4,
	PS_SOURCE_OFF_TIMER       = 5,
	PS_SOURCE_ON_TIMER        = 6,
	PS_TRANSITION_TIMER       = 7,
	SENDER_RESPONSE_TIMER     = 8,
	SINK_ACTIVITY_TIMER       = 9,
	SINK_REQUEST_TIMER        = 10,
	SINK_WAIT_CAP_TIMER       = 11,
	SOURCE_ACTIVITY_TIMER     = 12,
	SOURCE_CAPABILITY_TIMER   = 13,
	SWAP_RECOVERY_TIMER       = 14,
	SWAP_SOURCE_START_TIMER   = 15,
	VCONN_ON_TIMER            = 16,
	VDM_MODE_ENTRY_TIMER      = 17,
	VDM_MODE_EXIT_TIMER       = 18,
	VDM_RESPONSE_TIMER        = 19,
	USBPD_TIMER_MAX_COUNT
};

enum usbpd_protocol_status {
	DEFAULT_PROTOCOL_NONE	= 0,
	MESSAGE_SENT		= 1,
	TRANSMISSION_ERROR	= 2,
	MSG_DISCARDED		= 3,
	MSG_RECEIVED		= 4,
};

enum usbpd_policy_informed {
	DEFAULT_POLICY_NONE	= 0,
	HARDRESET_RECEIVED	= 1,
	SOFTRESET_RECEIVED	= 2,
	PLUG_EVENT		= 3,
	PLUG_ATTACHED		= 4,
	PLUG_DETACHED		= 5,
};

typedef enum {
	DP_PIN_UNKNOWN	= 0,
	DP_PIN_A		= 1,
	DP_PIN_B		= 2,
	DP_PIN_C		= 3,
	DP_PIN_D		= 4,
	DP_PIN_E		= 5,
	DP_PIN_F		= 6,
} dp_pinconf_t;

typedef enum {
	PLUG_CTRL_RP0 = 0,
	PLUG_CTRL_RP80 = 1,
	PLUG_CTRL_RP180 = 2,
	PLUG_CTRL_RP330 = 3,
	PLUG_CTRL_RP_MAX,
} PDIC_RP_SCR_SEL;

typedef enum {
	PPS_DISABLE = 0,
	PPS_ENABLE = 1,
} PPS_ENABLE_SEL;

enum  {
	S2MU106_USBPD_IP,
	S2MU107_USBPD_IP,
	S2MF301_USBPD_IP,
};

enum usbpd_pdic_rid {
	REG_RID_UNDF = 0x00,
	REG_RID_255K = 0x03,
	REG_RID_301K = 0x04,
	REG_RID_523K = 0x05,
	REG_RID_619K = 0x06,
	REG_RID_OPEN = 0x07,
	REG_RID_MAX  = 0x08,
};

enum {
	D2D_NONE	= 0,
	D2D_SNKONLY,
	D2D_SRCSNK,
};

typedef enum {
	PDO_TYPE_FIXED = 0,
	PDO_TYPE_BATTERY,
	PDO_TYPE_VARIABLE,
	PDO_TYPE_APDO
} pdo_supply_type_t;

enum {
	USBPD_ATTACH,
	USBPD_DETACH,
	USBPD_DEVICE_INFO,
	USBPD_CLEAR_INFO,
};

enum s2m_water_treshold {
	TH_PD_WATER,		//0
	TH_PD_WATER_POST,	//1
	TH_PD_DRY,		//2
	TH_PD_DRY_POST,		//3
	TH_PD_WATER_DELAY,	//4
	TH_PD_WATER_RA,		//5
	TH_PD_GPADC_SHORT,	//6
	TH_PD_GPADC_POWEROFF,	//7
	TH_PM_RWATER,		//8
	TH_PM_VWATER,		//9
	TH_PM_RDRY,		//10
	TH_PM_VDRY,		//11
	TH_PM_DRY_TIMER,	//12
	TH_PM_WATER_DELAY,	//13
	TH_MAX,			//14
};

typedef enum {
	PD_SINK,
	PD_SOURCE,
	PD_DETACH,
	PD_WATER,
	PD_RID,
} PDIC_WATER_POWER_ROLE;

typedef enum {
	WATER_CC_OPEN,
	WATER_CC_RD,
	WATER_CC_DRP,
	WATER_CC_DEFAULT,
}PDIC_WATER_CC_STATUS;

typedef enum {
	PD_WATER_IDLE,
	PD_DRY_IDLE,
	PD_WATER_CHECKING,
	PD_DRY_CHECKING,
	PD_WATER_DEFAULT,
} PDIC_WATER_STATUS;

enum {
	CC_OPEN_OVERHEAT,
	CC_OPEN_HICCUP,
};

#define PDIC_OPS_FUNC(func, _data) \
	((pd_data->phy_ops.func) ? \
	 (pd_data->phy_ops.func(_data)) : \
	 (-1))

#define PDIC_OPS_PARAM_FUNC(func, _data, param) \
	((pd_data->phy_ops.func) ? \
	 (pd_data->phy_ops.func(_data, param)) : \
	 (-1))

#define PDIC_OPS_PARAM2_FUNC(func, _data, param1, param2) \
	((pd_data->phy_ops.func) ? \
	 (pd_data->phy_ops.func(_data, param1, param2))	: \
	 (-1))

typedef struct usbpd_phy_ops {
	/*    1st param should be 'usbpd_data *'    */
	int    (*tx_msg)(void *, msg_header_type *, data_obj_type *);
	int    (*rx_msg)(void *, msg_header_type *, data_obj_type *);
	int    (*hard_reset)(void *);
	void    (*soft_reset)(void *);
	int    (*set_power_role)(void *, int);
	int    (*get_power_role)(void *, int *);
	void	(*check_hardreset)(void *);
	int    (*set_data_role)(void *, int);
	int    (*get_data_role)(void *, int *);
	int    (*set_vconn_source)(void *, int);
	int    (*get_vconn_source)(void *, int *);
	int    (*set_check_msg_pass)(void *, int);
	unsigned   (*get_status)(void *, u64);
	bool   (*poll_status)(void *);
	void   (*driver_reset)(void *);
	void   (*give_sink_cap)(void *);
	int    (*set_otg_control)(void *, int);
	void    (*get_vbus_short_check)(void *, bool *);
	void    (*pd_vbus_short_check)(void *);
	int    (*set_pd_control)(void *, int);
	void   (*set_rp_scr_sel)(void *, PDIC_RP_SCR_SEL);
	int    (*vbus_on_check)(void *);
	int		(*get_side_check)(void *_data);
	int    (*set_rp_control)(void *, int);
	int    (*set_chg_lv_mode)(void *, int);
#if IS_ENABLED(CONFIG_TYPEC)
	void	(*set_pwr_opmode)(void *, int);
#endif
	int    (*pd_instead_of_vbus)(void *, int);
	int    (*op_mode_clear)(void *);
	int    (*get_lpm_mode)(void *);
	void    (*set_lpm_mode)(void *);
	void    (*set_normal_mode)(void *);
	int    (*get_rid)(void *);
#if defined(CONFIG_SEC_FACTORY)
	int    (*power_off_water_check)(void *);
#endif
	int    (*get_water_detect)(void *);
#if IS_ENABLED(CONFIG_PDIC_PD30)
	int    (*get_pps_voltage)(void *);
	void    (*send_hard_reset_dc)(void *);
	void    (*force_pps_disable)(void *);
	void    (*send_psrdy)(void *);
	int    (*pps_enable)(void *, int);
	int    (*get_pps_enable)(void *, int *);
#endif
#if IS_ENABLED(CONFIG_S2MU106_TYPEC_WATER) || IS_ENABLED(CONFIG_S2MF301_TYPEC_WATER)
	int		(*water_get_power_role)(void *);
	int		(*ops_water_check)(void *);
	int		(*ops_dry_check)(void *);
	void	(*water_opmode)(void *, int );
	int		(*ops_get_is_water_detect)(void *);
	int		(*ops_power_off_water)(void *);
	int		(*ops_prt_water_threshold)(void *, char *);
	void	(*ops_set_water_threshold)(void *, int, int);
#endif
	void	(*energy_now)(void *, int);
	void	(*authentic)(void *);
	void	(*set_usbpd_reset)(void *);
	void	(*vbus_onoff)(void *);
	int		(*ops_get_fsm_state)(void *);
	int		(*get_detach_valid)(void *);
	void	(*rprd_mode_change)(void *, u8);
	void	(*irq_control)(void *, int);
	void	(*set_is_otg_vboost)(void *, int);
	int		(*ops_get_lpm_mode)(void *);
	int		(*ops_get_rid)(void *);
	void	(*ops_sysfs_lpm_mode)(void *, int cmd);
	void	(*set_pcp_clk)(void *, int);
	void	(*ops_cc_hiccup)(void *, int);
	void	(*ops_ccopen_req)(void *, int);
	void	(*set_revision)(void *, int);
	void	(*get_rp_level)(void *, int *);
	void	(*ops_set_clk_offset)(void *, int);
	void	(*ops_check_pps_irq_reduce_clk)(void *, int);
	void	(*ops_check_pps_irq_tx_req)(void *);
	void	(*ops_check_pps_irq)(void *, int);
	void	(*ops_manual_retry)(void *, int);
	void	(*ops_read_fac_sbu)(void *, int*, int*);
	void	(*ops_check_facwater)(void *, int);
#if IS_ENABLED(CONFIG_S2M_PDIC_DP_SUPPORT)
	void	(*ops_disable_water)(void *, int);
	void	(*ops_set_fac_sbu)(void *, int);
	void	(*ops_get_fac_sbu)(void *, int*, int*);
	void	(*ops_set_vctrl_otg)(void *, int);
#endif
} usbpd_phy_ops_type;


struct protocol_data {
	protocol_state		state;
	unsigned		stored_message_id;
	msg_header_type		msg_header;
	data_obj_type		data_obj[USBPD_MAX_COUNT_MSG_OBJECT];
	unsigned		status;
};

struct usbpd_counter {
	unsigned	retry_counter;
	unsigned	message_id_counter;
	unsigned	caps_counter;
	unsigned	hard_reset_counter;
	unsigned	discover_identity_counter;
	unsigned	swap_hard_reset_counter;
};

struct usbpd_manager_data {
	usbpd_manager_command_type cmd;  /* request to policy engine */
	usbpd_manager_event_type   event;    /* policy engine infromed */

	msg_header_type		uvdm_msg_header;
	data_obj_type		uvdm_data_obj[USBPD_MAX_COUNT_MSG_OBJECT];

	int alt_sended;
	int vdm_en;
	/* request */
	int	max_power;
	int	op_power;
	int	max_current;
	int	op_current;
	int	min_current;
	bool	giveback;
	bool	usb_com_capable;
	bool	no_usb_suspend;

	/* source */
	int source_max_volt;
	int source_min_volt;
	int source_max_power;

	/* sink */
	int sink_max_volt;
	int sink_min_volt;
	int sink_max_power;

	/* sink cap */
	int sink_cap_max_volt;

	/* power role swap*/
	bool power_role_swap;
	/* data role swap*/
	bool data_role_swap;
	bool vconn_source_swap;
	bool vbus_short;

	bool flash_mode;
	int prev_available_pdo;
	int prev_current_pdo;
	bool ps_rdy;

	bool is_samsung_accessory_enter_mode;
	bool uvdm_first_req;
	bool uvdm_dir;
	struct completion uvdm_out_wait;
	struct completion uvdm_in_wait;

	uint16_t Vendor_ID;
	uint16_t Product_ID;
	uint16_t Device_Version;
	int acc_type;
	uint16_t SVID_0;
	uint16_t SVID_1;
	uint16_t Standard_Vendor_ID;

	int hpd_state;
	int hpd_irq;
#if IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
	int			hpd;
	int			hpdirq;
#endif
	int dp_selected_pin;
	bool is_dp_selected;
	bool multi_function_preferred;
	int pin_assignment;
	bool dp_attached;
	int altmode_enable;
	int is_mpsm_exit;
	struct delayed_work usb_external_notifier_register_work;
	struct notifier_block usb_external_notifier_nb;
	struct completion exit_mpsm_completion;

	struct mutex vdm_mutex;
	struct mutex pdo_mutex;

	struct usbpd_data *pd_data;
	struct delayed_work	acc_detach_handler;
	struct delayed_work select_pdo_handler;
	struct delayed_work start_discover_msg_handler;
	struct delayed_work short_check_work;
	struct delayed_work pps_request_handler;
	struct delayed_work buck_off_handler;
	struct delayed_work buck_off_clear_handler;
	struct delayed_work get_src_cap_ext_work;
	muic_attached_dev_t	attached_dev;

	int pd_attached;
	bool support_vpdo;

	struct delayed_work d2d_work;

	int src_cap_done;
	int auth_type;
	int d2d_type;
	int req_pdo_type;
	bool psrdy_sent;
	int is_ccopen;
	bool first_noti_sent;
	int vpdo_received;
};

struct usbpd_data {
	void *noti_data;
	struct device		*dev;
	void *phy_driver_data;
	struct power_supply_desc pdic_desc;
	struct power_supply *psy_pdic;
	struct usbpd_counter counter;
	struct hrtimer timers[USBPD_TIMER_MAX_COUNT];
	unsigned expired_timers;
	usbpd_phy_ops_type	phy_ops;
	struct protocol_data protocol_tx;
	struct protocol_data protocol_rx;
	struct policy_data policy;
	msg_header_type source_msg_header;
	data_obj_type source_data_obj[7];
	msg_header_type sink_msg_header;
	data_obj_type sink_data_obj[2];
	data_obj_type source_request_obj;
	data_obj_type source_get_sink_obj;
	struct usbpd_manager_data manager;
	struct workqueue_struct *policy_wqueue;
	struct work_struct worker;
	struct completion msg_arrived;
	unsigned wait_for_msg_arrived;

	struct completion crc_compl;

	int	id_matched;

	int	msg_id;
	int	specification_revision;
	struct mutex accept_mutex;
	struct mutex softreset_mutex;
	int is_prswap;
	struct timespec64 crc_time;
	struct timespec64 time_vdm;
	struct timespec64 time1;
	struct timespec64 time2;
	struct timespec64 check_time;

	struct wakeup_source *policy_wake;
	int pd_support;
	char *pmeter_name;
	char *charger_name;

#if IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
	bool dp_enabled;
#endif

#if IS_ENABLED(CONFIG_BATTERY_SAMSUNG) && IS_ENABLED(CONFIG_USB_TYPEC_MANAGER_NOTIFIER)
	struct pdic_notifier_struct pd_noti;
#elif IS_ENABLED(CONFIG_IFCONN_NOTIFIER)
	struct pdic_notifier_data pd_noti;
#endif

#if IS_ENABLED(CONFIG_TYPEC)
	struct typec_port *port;
	struct typec_partner *partner;
	struct usb_pd_identity partner_identity;
	struct typec_capability typec_cap;
	struct completion role_reverse_completion;
	int typec_power_role;
	int typec_data_role;
	int typec_try_state_change;
	struct delayed_work typec_role_swap_work;
#endif
#if IS_ENABLED(CONFIG_PDIC_NOTIFIER)
	ppdic_data_t ppdic_data;
#endif
#if IS_ENABLED(CONFIG_IF_CB_MANAGER)
	struct usbpd_dev usbpd_d;
	struct if_cb_manager *man;

	wait_queue_head_t host_turn_on_wait_q;
	int host_turn_on_event;
	int host_turn_on_wait_time;
	int detach_done_wait;
	int wait_entermode;
#endif
	int pps_pd;
	int is_manual_retry;
	int cc_hiccup_delay;
	bool hardreset_flag;
	bool shutdown;
	int usb_comm_capable;

	struct completion req_completion;
	struct delayed_work policy_state_manager;
	struct delayed_work snk_tx_ng_retry_work;
	struct alarm timeout_alarm;
};

static inline struct usbpd_data *protocol_rx_to_usbpd(struct protocol_data *rx)
{
	return container_of(rx, struct usbpd_data, protocol_rx);
}

static inline struct usbpd_data *protocol_tx_to_usbpd(struct protocol_data *tx)
{
	return container_of(tx, struct usbpd_data, protocol_tx);
}

static inline struct usbpd_data *policy_to_usbpd(struct policy_data *policy)
{
	return container_of(policy, struct usbpd_data, policy);
}

static inline struct usbpd_data *manager_to_usbpd(struct usbpd_manager_data *manager)
{
	return container_of(manager, struct usbpd_data, manager);
}

extern char *pdo_type_to_str[];

extern int usbpd_init(struct device *dev, void *phy_driver_data);
extern void usbpd_init_policy(struct usbpd_data *);

extern void  usbpd_init_manager_val(struct usbpd_data *);
extern int  usbpd_init_manager(struct usbpd_data *);
extern int usbpd_manager_get_selected_voltage(struct usbpd_data *, int selected_pdo);
extern void usbpd_manager_plug_attach(struct device *, muic_attached_dev_t);
extern void usbpd_manager_plug_detach(struct device *dev, bool notify);
extern void usbpd_manager_acc_detach(struct usbpd_data *pd_data);
extern int  usbpd_manager_match_request(struct usbpd_data *);
extern void usbpd_manager_response_req_pdo(struct usbpd_data *pd_data, int req_pdo_type, int req_pdo_num);
extern bool usbpd_manager_power_role_swap(struct usbpd_data *);
extern bool usbpd_manager_vconn_source_swap(struct usbpd_data *);
extern void usbpd_manager_turn_on_source(struct usbpd_data *);
extern void usbpd_manager_turn_off_power_supply(struct usbpd_data *);
extern void usbpd_manager_turn_off_power_sink(struct usbpd_data *);
extern void usbpd_manager_turn_off_vconn(struct usbpd_data *);
extern bool usbpd_manager_data_role_swap(struct usbpd_data *);
extern void usbpd_manager_set_analog_audio(struct usbpd_data *);
extern int usbpd_manager_get_identity(struct usbpd_data *);
extern int usbpd_manager_get_svids(struct usbpd_data *);
extern int usbpd_manager_get_modes(struct usbpd_data *);
extern int usbpd_manager_enter_mode(struct usbpd_data *);
extern void usbpd_manager_select_dp_pin(struct usbpd_data *pd_data);
extern int usbpd_manager_exit_mode(struct usbpd_data *, unsigned mode);
extern void usbpd_manager_dp_status_update(struct usbpd_data *pd_data);
extern void usbpd_manager_dp_configure(struct usbpd_data *pd_data);
extern void usbpd_manager_dp_hpd(struct usbpd_data *pd_data);
extern void usbpd_manager_inform_event(struct usbpd_data *,
		usbpd_manager_event_type);
extern int usbpd_manager_evaluate_capability(struct usbpd_data *);
extern data_obj_type usbpd_manager_select_capability(struct usbpd_data *);
extern int usbpd_manager_select_pps(int num, int ppsVol, int ppsCur);
extern bool usbpd_manager_vdm_request_enabled(struct usbpd_data *);
extern bool usbpd_manager_pps_request(struct usbpd_data *);
extern void usbpd_manager_acc_handler_cancel(struct usbpd_data *pd_data);
extern void usbpd_manager_acc_detach_handler(struct work_struct *);
extern void usbpd_manager_short_check(struct usbpd_data *pd_data);
extern void usbpd_manager_send_pr_swap(struct device *);
extern void usbpd_manager_send_dr_swap(struct device *);
extern void usbpd_manager_match_sink_cap(struct usbpd_data *);
extern void usbpd_manager_remove_new_cap(struct usbpd_data *);
extern int usbpd_manager_command_to_policy(struct device *dev, usbpd_event_type command);
extern void usbpd_manager_restart_discover_msg(struct usbpd_data *pd_data);
extern int usbpd_manager_psy_init(struct usbpd_data *_data, struct device *parent);
extern void usbpd_manager_vbus_turn_on_ctrl(void *_data, bool enbale);
extern void usbpd_manager_get_src_cap_ext(struct usbpd_data *pd_data, int attach);
extern void usbpd_manager_send_new_src_cap(int auth_t, int d2d_t);
extern void init_source_cap_data(struct usbpd_manager_data *_data);
#if IS_ENABLED(CONFIG_S2M_PDIC_DP_SUPPORT)
extern void usbpd_manager_set_enable_alternate_mode(int mode);
extern void usbpd_manager_exit_mode_compl(struct usbpd_manager_data *manager);
#endif
extern void usbpd_policy_state_manager(struct work_struct *);
extern void usbpd_snk_tx_ng_retry_work(struct work_struct *);
extern void usbpd_protocol_tx(struct usbpd_data *);
extern void usbpd_protocol_rx(struct usbpd_data *);
extern void usbpd_cancel_policy_work(struct device *);
extern void usbpd_kick_policy_work(struct device *dev, int event, int time, bool is_alarm);

extern void usbpd_rx_hard_reset(struct device *);
extern void usbpd_rx_soft_reset(struct usbpd_data *);
extern void usbpd_policy_reset(struct usbpd_data *, unsigned flag);

extern void usbpd_set_ops(struct device *, usbpd_phy_ops_type *);
extern void usbpd_read_msg(struct usbpd_data *);
extern bool	usbpd_receive_msg(struct usbpd_data *pd_data);
extern bool usbpd_send_msg(struct usbpd_data *, msg_header_type *,
		data_obj_type *);
extern bool usbpd_send_ctrl_msg(struct usbpd_data *d, msg_header_type *h,
		unsigned msg, unsigned dr, unsigned pr);
extern unsigned usbpd_wait_msg(struct usbpd_data *pd_data, unsigned msg_status,
		unsigned ms);
extern void usbpd_reinit(struct device *);
extern void usbpd_init_protocol(struct usbpd_data *);
extern void usbpd_init_counters(struct usbpd_data *);

extern int samsung_uvdm_ready(void);
extern void samsung_uvdm_close(void);
extern int samsung_uvdm_write(void *data, int size);
extern int samsung_uvdm_read(void *data);
extern int usbpd_manager_send_samsung_uvdm_message(void *data, const char *buf, size_t size);
extern void usbpd_manager_receive_samsung_uvdm_message(struct usbpd_data *pd_data);
#if !IS_ENABLED(CONFIG_SOC_S5E9975)
extern enum alarmtimer_restart timeout_alarm(struct alarm *alarm, ktime_t now);
#else
extern void timeout_alarm(struct alarm *alarm, ktime_t now);
#endif

/* for usbpd certification polling */
/* for usbpd certification polling */
void usbpd_timer1_start(struct usbpd_data *pd_data);
long long usbpd_check_time1(struct usbpd_data *pd_data);
void usbpd_timer2_start(struct usbpd_data *pd_data);
long long usbpd_check_time2(struct usbpd_data *pd_data);
void usbpd_timer_vdm_start(struct usbpd_data *pd_data);
long long usbpd_check_timer_vdm(struct usbpd_data *pd_data);

extern int usbpd_manager_get_side_check(void);
extern void pdo_ctrl_by_flash(bool mode);
#endif


#ifndef __USBPD_NOTI_H__
#define __USBPD_NOTI_H__


#if IS_ENABLED(CONFIG_IFPMIC_FOR_ERD)
#include <linux/usb/typec/samsung/common_v2/usbpd.h>
#define usbpd_info pr_info
#else
#include <linux/usb/typec/slsi/common_v2/usbpd.h>
#include <linux/usb/typec/slsi/common_v2/usbpd_log.h>
#endif


enum usbpd_event_list {
	USBPD_NOTI_Detach,
	USBPD_NOTI_UFP,
	USBPD_NOTI_DFP,
	USBPD_NOTI_DRSwap,
	USBPD_NOTI_OTG,
	USBPD_NOTI_OTG_ATTACH,
	USBPD_NOTI_Source,
	USBPD_NOTI_Sink,
	USBPD_NOTI_Audio,
	USBPD_NOTI_DebugAcc,
	USBPD_NOTI_VbusON,
	USBPD_NOTI_VbusOFF,
	USBPD_NOTI_RpAttach,
	USBPD_NOTI_SHORT,
	USBPD_NOTI_WATER,
	USBPD_NOTI_POFF_WATER,
	USBPD_NOTI_WATER_CABLE,
	USBPD_NOTI_DRY,
	USBPD_NOTI_CCRID,
	USBPD_NOTI_SVID_INFO,
	USBPD_NOTI_DEVICE_INFO,
	USBPD_NOTI_CLEAR_INFO,
	USBPD_NOTI_DP_CONNECT,
	USBPD_NOTI_DP_HPD,
	USBPD_NOTI_DP_CONFIGURE,
	USBPD_NOTI_DP_DETACH,
	USBPD_NOTI_POWER_STATUS,
	USBPD_NOTI_NEGOTIATED,
	USBPD_NOTI_PD_DETACH,
	USBPD_NOTI_HARDRESET,
	USBPD_NOTI_FIRST_CAP,
};

extern void _usbpd_send_event(void *, int , int , int, int);
static inline  void usbpd_send_event_param1(void *_data, int msg)
{
	_usbpd_send_event(_data, msg, 0, 0, 0);
}
static inline  void usbpd_send_event_param2(void *_data, int msg, int p1)
{
	_usbpd_send_event(_data, msg, p1, 0, 0);
}
static inline  void usbpd_send_event_param3(void *_data, int msg, int p1, int p2)
{
	_usbpd_send_event(_data, msg, p1, p2, 0);
}
static inline  void usbpd_send_event_param4(void *_data, int msg, int p1, int p2, int p3)
{
	_usbpd_send_event(_data, msg, p1, p2, p3);
}
#define usbpd_send_event(...) CHECK_PARAM(__VA_ARGS__, \
		usbpd_send_event_param4,\
		usbpd_send_event_param3,\
		usbpd_send_event_param2,\
		usbpd_send_event_param1) (__VA_ARGS__)
#define CHECK_PARAM(_1, _2, _3, _4, _5, NAME, ...) NAME





extern void *usbpd_noti_init(void *pd_data);
extern void usbpd_noti_deinit(void *pd_data);
extern void usbpd_pr_swap(void *_data, int val);


extern void usbpd_ext_rx_first_sourcecap(void *_data);
extern void usbpd_ext_do_hardreset(void);

#endif

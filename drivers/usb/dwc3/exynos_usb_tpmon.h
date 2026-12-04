#ifndef __EXYNOS_USB_TPMON_H__
#define __EXYNOS_USB_TPMON_H__

extern struct dwc3_exynos *g_dwc3_exynos;
extern void dwc3_otg_pm_ctrl(struct dwc3_exynos *dwc_exynos, int onoff);
extern int otg_connection;

void usb_tpmon_check_tp(int data_size, int func);
void usb_tpmon_init_data(void);
void usb_tpmon_init(struct device *dev);
void usb_tpmon_exit(void);
void usb_tpmon_open(void);
void usb_tpmon_close(void);

#define THRES_NUM 2
enum func_thres {
	DUMMY = 0,
	RNDIS_THRES = 1,
	UAS_THRES = 2,
};

#endif /* __EXYNOS_USB_TPMON_H__ */

/* SPDX-License-Identifier: GPL-2.0 */
/*
 * dwc3-exynos-port.h - DesignWare Exynos USB3 DRD Controller port
 *
 * Copyright (c) 2021 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 */

#include "dwc3-exynos.h"
#include "core-exynos.h"
#include "exynos-otg.h"

#include <linux/usb/hcd.h>

#define PORT_POWER		BIT(9)
#define XHCI_HUB_EVENT_TIMEOUT	(300)

enum usb_port_state {
       PORT_EMPTY = 0,         /* OTG only */
       PORT_USB2,              /* usb 2.0 device only */
       PORT_USB3,              /* usb 3.0 device only */
       PORT_HUB,               /* usb hub single */
       PORT_DP                 /* DP device */
};

struct xhci_hcd_exynos {
	struct usb_device *rhdev;
	struct usb_device *srhdev;

	void __iomem *usb3_portsc;
	spinlock_t xhcioff_lock;
	int port_off_done;
	int port_set_delayed;
	u32 portsc_control_priority;
	enum usb_port_state port_state;
	int usb3_phy_control;

	int usb_host_ready;
	int dp_use;
};

extern int is_otg_only;
extern int otg_connection;
static int port_usb3;
static int xhci_plat_pm_ops_set;

void dwc3_exynos_port_recover_pm_ops(struct device *dev, struct dev_pm_ops *pm_ops);
void dwc3_exynos_port_portsc_control(void __iomem * portsc, u32 on, u32 prt);
#if IS_ENABLED(CONFIG_EXYNOS_USBDRD_PHY30)
void dwc3_exynos_port_phy_control(int owner, int on);
#endif
void dwc3_exynos_port_wait_hub_disconnect(void);
void dwc3_exynos_port_register_notify(void);
void dwc3_exynos_port_unregister_notify(void);
void dwc3_exynos_port_init(void);
void dwc3_exynos_port_clear(void);

#if IS_ENABLED(CONFIG_PHY_EXYNOS_USBDRD_EUSB)
extern void exynos_usbdrd_dp_pullup(struct phy *phy, int enable);
#endif

/* SPDX-License-Identifier: GPL-2.0 */
/*
 * dwc3-exynos-port.c - DesignWare Exynos USB3 DRD Controller port
 *
 * Copyright (c) 2021 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 */

#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/regulator/consumer.h>
#include <linux/pm_runtime.h>
#include <linux/workqueue.h>
#include <linux/suspend.h>

#include <drivers/usb/dwc3/core.h>     // build error - #incldue "core.h"
#include "core-exynos.h"
#include "exynos-otg.h"
#include "io.h"
#ifdef CONFIG_OF
#include <linux/of_device.h>
#endif
#include <linux/usb/composite.h>
#include <linux/reboot.h>
#include "dwc3-exynos.h"

#include "dwc3-exynos-port.h"

extern struct dwc3_exynos *g_dwc3_exynos;
#if IS_ENABLED(CONFIG_EXYNOS_USBDRD_PHY30)
static struct dwc3 *dwc;
#endif
static struct xhci_hcd_exynos xhci_exynos_data;
static int xhci_plat_pm_ops_set;
static void *xhci_plat_suspend_store = NULL;
static void *xhci_plat_resume_store = NULL;

#if IS_ENABLED(CONFIG_EXYNOS_USBDRD_PHY30)
static void usb3_phy_control(struct dwc3_otg *dotg, int on)
{
	struct dwc3	*dwc = dotg->dwc;
	struct device	*dev = dwc->dev;

	dev_info(dev, "%s, USB3.0 PHY %s\n", __func__, on ? "on" : "off");

	if (on) {
		dwc3_core_susphy_set(dwc, 0);
		for(int i = 0; i < dwc->num_usb3_ports; i++)
			exynos_usbdrd_pipe3_enable(dwc->usb3_generic_phy[i]);
		dwc3_core_susphy_set(dwc, 1);
	} else {
		dwc3_core_susphy_set(dwc, 0);
		for (int i = 0; i < dwc->num_usb3_ports; i++)
			exynos_usbdrd_pipe3_disable(dwc->usb3_generic_phy[i]);
		dwc3_core_susphy_set(dwc, 1);
	}
}
#endif

#if IS_ENABLED(CONFIG_EXYNOS_USBDRD_PHY30)
void dwc3_exynos_port_phy_control(int owner, int on)
{
	struct dwc3_otg	*dotg;
	struct dwc3	*dwc;
	struct device	*dev;
	u8 owner_bit = 0;

	if (g_dwc3_exynos == NULL) {
		pr_err("%s g_dwc3_exynos is NULL\n", __func__);
		return;
	}

	dwc = g_dwc3_exynos->dwc;

	if (dwc && g_dwc3_exynos->dotg && dwc->dev) {
		dotg = g_dwc3_exynos->dotg;
		dev = dwc->dev;
	} else {
		pr_err("%s dwc or dotg or dev NULL\n", __func__);
		return;
	}

	if (dwc->maximum_speed == USB_SPEED_HIGH) {
		dev_info(dev, "%s, Ignore USB3.0 phy control.\n", __func__);
		return;
	}

	dev_info(dev, "%s, combo phy = %d, owner = %s, on=%d\n",
		__func__, dotg->combo_phy_control, owner? "dp" : "usb", on);

	mutex_lock(&dotg->lock);

	if (dotg->pm_qos_hsi0_val) {
		dev_info(dev, "pm_qos set hsi0 value = %d\n",
				dotg->pm_qos_hsi0_val);
#if IS_ENABLED(CONFIG_EXYNOS_PM_QOS)
		exynos_pm_qos_update_request(&dotg->pm_qos_hsi0_req,
				dotg->pm_qos_hsi0_val);
#endif
	}

	owner_bit = (1 << owner);

	port_usb3 = on;

	if (on) {
		if (dotg->combo_phy_control == 0) {
			usb3_phy_control(dotg, 1);
		}
		dotg->combo_phy_control |= owner_bit;
	} else {
		dotg->combo_phy_control &= ~(owner_bit);
		if (dotg->combo_phy_control == 0) {
			usb3_phy_control(dotg, 0);
		}
	}
	mutex_unlock(&dotg->lock);

	return;
}
EXPORT_SYMBOL(dwc3_exynos_port_phy_control);
#endif

static void dwc3_exynos_port_override_pm_ops(struct device *dev, struct dev_pm_ops *pm_ops)
{
	if (!dev->driver || !dev->driver->pm) {
		dev_err(dev, "can't override PM OPs\n");
		return;
	}

	pr_info("%s\n", __func__);

	(*pm_ops) = (*dev->driver->pm);
	if (!xhci_plat_pm_ops_set) {
		pr_info("%s: save suspend/resume callback\n", __func__);
		xhci_plat_suspend_store = pm_ops->suspend;
		xhci_plat_resume_store = pm_ops->resume;
		xhci_plat_pm_ops_set = 1;
	}
	pm_ops->suspend = NULL;
	pm_ops->resume = NULL;
	pm_ops->runtime_suspend = NULL;
	pm_ops->runtime_resume = NULL;
	dev->driver->pm = pm_ops;
}

void dwc3_exynos_port_recover_pm_ops(struct device *dev, struct dev_pm_ops *pm_ops)
{
	if (!dev->driver || !dev->driver->pm) {
		dev_err(dev, "can't override PM OPs\n");
		return;
	}

	pr_info("%s\n", __func__);

	(*pm_ops) = (*dev->driver->pm);
	pm_ops->suspend = xhci_plat_suspend_store;
	pm_ops->resume = xhci_plat_resume_store;
	dev->driver->pm = pm_ops;
}

void dwc3_exynos_port_wait_hub_disconnect(void)
{
	struct usb_device *udev;
	struct usb_device *rhdev, *srhdev;
	int port, need_wait, timeout;

	rhdev = xhci_exynos_data.rhdev;
	srhdev = xhci_exynos_data.srhdev;

	if (!rhdev || !srhdev)
		return;

	/* check all ports */
	for (timeout = 0; timeout < XHCI_HUB_EVENT_TIMEOUT; timeout += 20) {
		need_wait = false;
		usb_hub_for_each_child(rhdev, port, udev) {
			if (udev && udev->devnum != -1)
				need_wait = true;
		}
		if (need_wait == false) {
			usb_hub_for_each_child(srhdev, port, udev) {
				if (udev && udev->devnum != -1)
					need_wait = true;
			}
		}
		if (need_wait == true) {
			usleep_range(20000, 22000);
			pr_info("%s: Waiting USB hub disconnect\n", __func__);
		} else {
			pr_info("%s: device disconnect all done\n", __func__);
			break;
		}
	}
}

void dwc3_exynos_port_portsc_control(void __iomem * portsc, u32 on, u32 prt)
{
	u32 reg;

	if (!portsc) {
		pr_info("%s: portsc is NULL, return!\n", __func__);
		return;
	}

	spin_lock(&xhci_exynos_data.xhcioff_lock);

	pr_info("%s, on=%d portsc_control_priority=%d, prt=%d\n",
		__func__, on, xhci_exynos_data.portsc_control_priority, prt);

	if (xhci_exynos_data.portsc_control_priority > prt) {
		spin_unlock(&xhci_exynos_data.xhcioff_lock);
		return;
	}

	xhci_exynos_data.portsc_control_priority = prt;

	if (on && !xhci_exynos_data.port_off_done) {
		pr_info("%s, Do not switch-on port\n", __func__);
		spin_unlock(&xhci_exynos_data.xhcioff_lock);
		return;
	}

	reg = readl(portsc);

	if (on)
		reg |= PORT_POWER;
	else
		reg &= ~PORT_POWER;

	writel(reg, portsc);
	reg = readl(portsc);

	pr_info("power %s portsc, reg = 0x%x addr = %8llx\n", on ? "on" : "off", reg, (u64) portsc);

	if (on)
		xhci_exynos_data.port_off_done = 0;
	else
		xhci_exynos_data.port_off_done = 1;

	spin_unlock(&xhci_exynos_data.xhcioff_lock);
}

#if IS_ENABLED(CONFIG_EXYNOS_USBDRD_PHY30)
static void dwc3_exynos_port_usb3_port_init(void)
{
	struct usb_hcd *hcd;

	pr_info("%s +++\n", __func__);

	hcd = platform_get_drvdata(g_dwc3_exynos->dwc->xhci);

	xhci_exynos_data.port_off_done = 0;
	xhci_exynos_data.portsc_control_priority = 0;
	xhci_exynos_data.usb3_phy_control = true;
	xhci_exynos_data.dp_use = 0;

	dwc = g_dwc3_exynos->dwc;

	if (DWC3_VER_IS_PRIOR(DWC31, 200A)) {
		xhci_exynos_data.usb3_portsc = hcd->regs + 0x430;
		pr_info("portsc offset 0x430\n");
	} else {
		xhci_exynos_data.usb3_portsc = hcd->regs + 0x440;
		pr_info("portsc offset 0x440\n");
	}

	if (xhci_exynos_data.port_set_delayed) {
		pr_info("port power set delayed\n");
		dwc3_exynos_port_portsc_control(xhci_exynos_data.usb3_portsc, 0, 2);
		xhci_exynos_data.port_set_delayed = 0;
	}

	xhci_exynos_data.usb_host_ready = true;
}
#endif

static int dwc3_exynos_port_check_port(struct usb_device *dev, bool on)
{
	struct usb_device *hdev;
	struct usb_device *udev = dev;
	struct device *ddev = &udev->dev;
	enum usb_port_state pre_state;
	int usb3_hub_detect = 0;
	int usb2_detect = 0;
	int port;
	int bInterfaceClass = 0;

	if (udev->bus->root_hub == udev) {
		pr_info("this dev is a root hub\n");

		if (on) {
			if (!xhci_exynos_data.rhdev) {
				pr_info("%s: save rhdev\n", __func__);
				xhci_exynos_data.rhdev = udev;
			} else {
				pr_info("%s: save srhdev\n", __func__);
				xhci_exynos_data.srhdev = udev;
#if IS_ENABLED(CONFIG_EXYNOS_USBDRD_PHY30)
				dwc3_exynos_port_usb3_port_init();
#endif
			}
		} else {
			if (xhci_exynos_data.rhdev == udev) {
				pr_info("%s: delete rhdev\n", __func__);
				xhci_exynos_data.rhdev = NULL;
			}
			if (xhci_exynos_data.srhdev == udev) {
				pr_info("%s: delete srhdev\n", __func__);
				xhci_exynos_data.srhdev = NULL;
			}
		}
		goto skip;
	}

	pre_state = xhci_exynos_data.port_state;

	/* Find root hub */
	hdev = udev->parent;
	if (!hdev)
		goto skip;

	hdev = dev->bus->root_hub;
	if (!hdev)
		goto skip;
	pr_info("root hub maxchild = %d\n", hdev->maxchild);

	/* check all ports */
	usb_hub_for_each_child(hdev, port, udev) {
		dev_info(ddev, "%s, class = %d, speed = %d\n", __func__, udev->descriptor.bDeviceClass, udev->speed);
		dev_info(ddev, "udev = 0x%8llx, state = %d\n", (u64)udev, udev->state);
		if (udev && udev->state == USB_STATE_CONFIGURED) {
			if (!dev->config->interface[0])
				continue;

			bInterfaceClass = udev->config->interface[0]
			    ->cur_altsetting->desc.bInterfaceClass;
			if (on) {
#if IS_ENABLED(CONFIG_USB_HOST_SAMSUNG_FEATURE)
				if (bInterfaceClass == USB_CLASS_AUDIO) {
#else
				if (bInterfaceClass == USB_CLASS_HID || bInterfaceClass == USB_CLASS_AUDIO) {
#endif
					udev->do_remote_wakeup =
					    (udev->config->desc.bmAttributes & USB_CONFIG_ATT_WAKEUP) ? 1 : 0;
					if (udev->do_remote_wakeup == 1) {
						device_init_wakeup(ddev, 1);
						usb_enable_autosuspend(dev);
					}
					dev_dbg(ddev, "%s, remote_wakeup = %d\n", __func__, udev->do_remote_wakeup);
				}
			}
			if (bInterfaceClass == USB_CLASS_HUB) {
				xhci_exynos_data.port_state = PORT_HUB;
				usb3_hub_detect = 1;
				break;
			} else if (bInterfaceClass == USB_CLASS_BILLBOARD) {
				xhci_exynos_data.port_state = PORT_DP;
				usb3_hub_detect = 1;
				break;
			}

			if (udev->speed >= USB_SPEED_SUPER) {
				xhci_exynos_data.port_state = PORT_USB3;
				usb3_hub_detect = 1;
				break;
			} else {
				xhci_exynos_data.port_state = PORT_USB2;
				usb2_detect = 1;
			}
		} else {
			pr_info("not configured, state = %d\n", udev->state);
		}
	}

	if (!usb3_hub_detect && !usb2_detect)
		xhci_exynos_data.port_state = PORT_EMPTY;

	pr_info("%s %s state pre=%d now=%d\n", __func__, on ? "on" : "off", pre_state, xhci_exynos_data.port_state);

	return xhci_exynos_data.port_state;

 skip:
	return -EINVAL;
}

static void dwc3_exynos_port_set_port(struct usb_device *dev, bool on)
{
	int port;

	port = dwc3_exynos_port_check_port(dev, on);
	if (xhci_exynos_data.dp_use == true)
		port = PORT_DP;

	switch (port) {
	case PORT_EMPTY:
		pr_info("Port check empty\n");
		if (xhci_plat_pm_ops_set)
			dwc3_exynos_port_recover_pm_ops(&g_dwc3_exynos->dwc->xhci->dev,
				g_dwc3_exynos->xhci_pm_ops);
		is_otg_only = 1;
		if (!xhci_exynos_data.usb3_phy_control) {
#if IS_ENABLED(CONFIG_EXYNOS_USBDRD_PHY30)
			dwc3_exynos_port_phy_control(0, 1);
#endif
			xhci_exynos_data.usb3_phy_control = true;
		}
		dwc3_exynos_port_portsc_control(xhci_exynos_data.usb3_portsc, 1, 1);
		break;
	case PORT_USB2:
		pr_info("Port check usb2\n");
		is_otg_only = 0;
		dwc3_exynos_port_override_pm_ops(&g_dwc3_exynos->dwc->xhci->dev,
			g_dwc3_exynos->xhci_pm_ops);
		dwc3_exynos_port_portsc_control(xhci_exynos_data.usb3_portsc, 0, 1);
#if IS_ENABLED(CONFIG_EXYNOS_USBDRD_PHY30)
		dwc3_exynos_port_phy_control(0, 0);
#endif
		xhci_exynos_data.usb3_phy_control = false;
		break;
	case PORT_USB3:
		is_otg_only = 0;
		dwc3_exynos_port_override_pm_ops(&g_dwc3_exynos->dwc->xhci->dev,
			g_dwc3_exynos->xhci_pm_ops);
		pr_info("Port check usb3\n");
		break;
	case PORT_HUB:
		pr_info("Port check hub\n");
		is_otg_only = 0;
		break;
	case PORT_DP:
		pr_info("Port check DP\n");
		is_otg_only = 0;
		break;
	default:
		break;
	}
}

#if IS_ENABLED(CONFIG_EXYNOS_USBDRD_PHY30)
int dwc3_exynos_port_inform_dp_use(int use, int lane_cnt)
{
	int ret = 0;

	pr_info("[%s] dp use = %d, lane_cnt = %d\n", __func__, use, lane_cnt);

	if (!otg_connection)
		return 0;

	if (use == 1) {
		xhci_exynos_data.dp_use = true;

		/* usb_host_ready == false: return without phy_control(on) */
		if (!xhci_exynos_data.usb_host_ready) {
			pr_info("[%s] usb_host_ready is not set. Return!\n", __func__);
			return 0;
		}

		if (xhci_exynos_data.usb3_phy_control == false) {
			dwc3_exynos_port_phy_control(1, 1);
			xhci_exynos_data.usb3_phy_control = true;
		}
		if (lane_cnt == 4) {
			exynos_usbdrd_dp_use_notice(lane_cnt);
			dwc3_exynos_port_portsc_control(xhci_exynos_data.usb3_portsc, 0, 2);
		}
		udelay(1);
	} else {
		if (xhci_exynos_data.port_state == PORT_USB2) {
			if (xhci_exynos_data.usb3_phy_control == true) {
				dwc3_exynos_port_phy_control(1, 0);
				xhci_exynos_data.usb3_phy_control = false;
			}
		}
		xhci_exynos_data.dp_use = false;
	}

	return ret;
}

EXPORT_SYMBOL(dwc3_exynos_port_inform_dp_use);

/*
 * dwc3_exynos_is_usb_ready - inform usb readiness to DP.
 */
int dwc3_exynos_port_is_usb_ready(void)
{

	if (!otg_connection || (xhci_exynos_data.usb3_portsc == NULL)
			|| xhci_exynos_data.usb3_phy_control == false) {
		pr_info("%s: Need to wait xhci probe!!\n", __func__);
		return 0;
	}

	return xhci_exynos_data.usb_host_ready;
}
EXPORT_SYMBOL_GPL(dwc3_exynos_port_is_usb_ready);
#endif

static int dwc3_exynos_port_power_notify(struct notifier_block *self, unsigned long action, void *dev)
{
	switch (action) {
	case USB_DEVICE_ADD:
		dwc3_exynos_port_set_port(dev, 1);
		break;
	case USB_DEVICE_REMOVE:
		dwc3_exynos_port_set_port(dev, 0);
		break;
	}
	return NOTIFY_OK;
}

static struct notifier_block dev_nb = {
	.notifier_call = dwc3_exynos_port_power_notify,
};

void dwc3_exynos_port_register_notify(void)
{
	xhci_exynos_data.rhdev = NULL;
	xhci_exynos_data.srhdev = NULL;
	is_otg_only = 1;
	xhci_exynos_data.port_state = PORT_EMPTY;
	usb_register_notify(&dev_nb);
}

void dwc3_exynos_port_unregister_notify(void)
{
	usb_unregister_notify(&dev_nb);
}

void dwc3_exynos_port_init(void)
{
	g_dwc3_exynos->xhci_exynos = &xhci_exynos_data;
	spin_lock_init(&(xhci_exynos_data.xhcioff_lock));
}

void dwc3_exynos_port_clear(void)
{
	xhci_exynos_data.usb_host_ready = false;
	xhci_exynos_data.usb3_portsc = NULL;
	xhci_exynos_data.port_set_delayed = 0;
}

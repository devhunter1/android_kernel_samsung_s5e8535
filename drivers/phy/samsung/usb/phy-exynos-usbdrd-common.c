#include <linux/of.h>
#include <linux/phy/phy.h>
#include <linux/platform_device.h>
#include <soc/samsung/exynos-cpupm.h>
#ifdef CONFIG_OF
#include <linux/of_device.h>
#endif

#include "phy-exynos-usbdrd.h"

int otg_connection;
EXPORT_SYMBOL_GPL(otg_connection);

int is_otg_only;
EXPORT_SYMBOL_GPL(is_otg_only);

#define OTG_NO_CONNECT		0
#define OTG_CONNECT_ONLY	1
#define OTG_DEVICE_CONNECT	2

u32 otg_is_connect(void)
{
	if (!otg_connection)
		return OTG_NO_CONNECT;
	else if (is_otg_only)
		return OTG_CONNECT_ONLY;
	else
		return OTG_DEVICE_CONNECT;
}
EXPORT_SYMBOL_GPL(otg_is_connect);

static int exynos_usb_pm_notifier(struct notifier_block *nb,
		unsigned long action, void *nb_data)
{
	struct exynos_usbdrd_phy *phy_drd
		= container_of(nb, struct exynos_usbdrd_phy, pm_nb);

	switch (action) {
	case PM_SUSPEND_PREPARE:
		pr_info("%s suspend prepare\n", __func__);
		phy_drd->phy_usbdrd_suspended = true;
		reinit_completion(&phy_drd->resume_cmpl);
		break;
	case PM_POST_SUSPEND:
		pr_info("%s post suspend\n", __func__);
		phy_drd->phy_usbdrd_suspended = false;
		complete(&phy_drd->resume_cmpl);
		break;
	default:
		break;
	}
	return NOTIFY_OK;
}

void exynos_usb_pm_noti_init(struct exynos_usbdrd_phy *phy_drd)
{
	init_completion(&phy_drd->resume_cmpl);
	phy_drd->phy_usbdrd_suspended = false;
	phy_drd->pm_nb.notifier_call = exynos_usb_pm_notifier;
	register_pm_notifier(&phy_drd->pm_nb);
}

#if 0
int xhci_exynos_wake_lock(int is_main_hcd, int is_lock)
{
	int idle_ip_index;
	struct wakeup_source *main_wakelock, *shared_wakelock;

	main_wakelock = main_hcd_wakelock;
	shared_wakelock = shared_hcd_wakelock;

	pr_info("%s\n", __func__);

	if (is_lock) {
		if (is_main_hcd) {
			pr_info("%s: Main HCD WAKE LOCK\n", __func__);
			__pm_stay_awake(main_wakelock);
		} else {
			pr_info("%s: Shared HCD WAKE LOCK\n", __func__);
			__pm_stay_awake(shared_wakelock);
		}

		/* Add a routine for disable IDLEIP (IP idle) */
		pr_info("IDLEIP(SICD) disable.\n");
		idle_ip_index = usb_idle_ip_index;
		pr_info("%s, usb idle ip = %d\n", __func__, idle_ip_index);
//		exynos_update_ip_idle_status(idle_ip_index, 0);
	} else {
		if (is_main_hcd) {
			pr_info("%s: Main HCD WAKE UNLOCK\n", __func__);
			__pm_relax(main_wakelock);
		} else {
			pr_info("%s: Shared HCD WAKE UNLOCK\n", __func__);
			__pm_relax(shared_wakelock);
		}

		if (otg_is_connect() == 0 || otg_is_connect() == 2) {
			if (!main_wakelock->active && !shared_wakelock->active) {
				pr_info("Try to IDLEIP Enable!!!\n");

				/* Add a routine for enable IDLEIP (IP idle) */
				pr_info("IDLEIP(SICD) Enable.\n");
				idle_ip_index = usb_idle_ip_index;
				pr_info("%s, usb idle ip = %d\n", __func__, idle_ip_index);
//				exynos_update_ip_idle_status(idle_ip_index, 1);
			}
		}
	}

	return 0;
}
EXPORT_SYMBOL_GPL(xhci_exynos_wake_lock);
#endif


#if IS_ENABLED(CONFIG_EXYNOS_USBDRD_PHY30)
int exynos_usbdrd_phy_set_common(struct exynos_usbdrd_phy *phy_drd,
				enum phy_mode mode, int submode)
{
	int ret = 0;
	int phymode = mode;

	switch (phymode) {
	case PHY_MODE_BUS_SUSPEND:
		break;
	case PHY_MODE_BUS_RESUME:
		break;
	case PHY_MODE_ABOX_POWER:
		break;
	case PHY_MODE_CALL_ENTER:
		break;
	case PHY_MODE_CALL_EXIT:
		break;
	case PHY_MODE_SUSPEND_BYPASS:
		break;
	case PHY_MODE_RESUME_BYPASS:
		break;
	default:
		break;
	}

	return ret;
}
EXPORT_SYMBOL_GPL(exynos_usbdrd_phy_set_common);
#endif

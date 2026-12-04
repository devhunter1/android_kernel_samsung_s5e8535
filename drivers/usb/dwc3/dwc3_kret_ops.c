// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2012-2021, The Linux Foundation. All rights reserved.
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/kprobes.h>
#include <linux/irq.h>
#include <linux/irqdesc.h>
#include <linux/sched.h>
#include <linux/usb/composite.h>
#include "gadget.h"
#include "dwc3-exynos.h"
#include "exynos_usb_tpmon.h"
#if	IS_ENABLED(CONFIG_SEC_USB_CB)
#include <linux/usb/sec_usb_cb.h>
#endif

#include <linux/platform_device.h>
#include "../host/xhci.h"
#include <sound/usb/exynos_usb_audio.h>
#include "./storage/usb.h"
#include <scsi/scsi_cmnd.h>

#if IS_ENABLED(CONFIG_SOC_S5E8365) || IS_ENABLED(CONFIG_SOC_S5E8865)
#define TXFIFO_MAX_PACKET 1024
#define FIFO_SIZE_CALC(n) ((n * (((TXFIFO_MAX_PACKET + 8)/8) + 1)) + 1)
#define FIFO_SIZE_ONE_BUFF 0x83
#define NUM_ISO_FIFOS 3
#endif

#if IS_ENABLED(CONFIG_SOC_S5E9965)
struct task_struct *usb_stor_task;
#endif

#ifdef CONFIG_ANDROID_USB_CONFIGFS_UEVENT
#include <linux/usb/android_configfs_uevent.h>
#endif

#if IS_ENABLED(CONFIG_SND_EXYNOS_USB_AUDIO)
extern struct hcd_hw_info *g_hwinfo;
extern struct wakeup_source *main_hcd_wakelock;
extern struct wakeup_source *shared_hcd_wakelock;
extern struct usb_hcd *exynos_main_hcd;
extern struct usb_hcd *exynos_shared_hcd;
extern int xhci_exynos_pm_state;
extern int exynos_usb_scenario_info(void);
#endif
extern int otg_connection;
extern struct dwc3_exynos *g_dwc3_exynos;

struct kprobe_data {
	void *x0;
	void *x1;
	void *x2;
	int x3;
};

#if IS_ENABLED(CONFIG_SOC_S5E8365) || IS_ENABLED(CONFIG_SOC_S5E8865)
static void dwc3_exynos_tx_fifo_resize(struct dwc3 *dwc, int ep_num, int num_buffs)
{
        struct dwc3_ep *dep;
        int num;
        int fifo_size;
        int fifo_addr;
        u32 reg;

        /* Calculate FIFO size based on the number of required buffers*/
        fifo_size = FIFO_SIZE_CALC(num_buffs);

        /*
         * Resize the required TxFIFO by adding a new FIFO size value to the
         * existing TxFIFO RAM address.
         */
        /*1. Obtain RAM address from the associated TxFIFO register.*/
        reg = dwc3_exynos_readl(dwc->regs, DWC3_GTXFIFOSIZ(ep_num >> 1));
        fifo_addr = DWC3_GTXFIFOSIZ_TXFSTADDR(reg);

        /*2. adding a new FIFO size value to the existing TxFIFO RAM address.*/
        fifo_addr |= fifo_size;
        dwc3_exynos_writel(dwc->regs, DWC3_GTXFIFOSIZ(ep_num >> 1), fifo_addr);

        /*
         * The following sequences are necessary to adjust the remaining TxFFIOs
         * and ensure that the EPS can handle up to 1 times the maximum packet size.
         */
        for (num = ep_num + 1; num < min_t(int, dwc->num_eps, DWC3_ENDPOINTS_NUM);
             num += 2) {
                dep = dwc->eps[num];

                fifo_addr = DWC3_GTXFIFOSIZ_TXFSTADDR(fifo_addr);
                fifo_addr += (fifo_size << 16) | FIFO_SIZE_ONE_BUFF;

                dwc3_exynos_writel(dwc->regs, DWC3_GTXFIFOSIZ(num >> 1), fifo_addr);

                fifo_size = FIFO_SIZE_ONE_BUFF;
        }

}
#endif

static int entry___dwc3_set_mode(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	pr_info("%s\n", __func__);

	return 0;
}

static int entry_dwc3_core_soft_reset(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	pr_info("%s\n", __func__);

	return 0;
}

static int entry_dwc3_gadget_init(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	struct kprobe_data *kret_data = (struct kprobe_data *)ri->data;
	struct dwc3 *dwc = (struct dwc3 *)regs->regs[0];

	pr_info("%s\n", __func__);

	kret_data->x0 = dwc;

	return 0;
}

static int exit_dwc3_gadget_init(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	struct kprobe_data *kret_data = (struct kprobe_data *)ri->data;
	struct dwc3 *dwc = (struct dwc3 *)kret_data->x0;

	pr_info("%s\n", __func__);

	dwc->gadget->sg_supported = false;
	pr_info("%s: clear sg_supported :%d\n", __func__, dwc->gadget->sg_supported);

	return 0;
}

#if IS_ENABLED(CONFIG_SOC_S5E8855)
static int entry_dwc3_send_gadget_ep_cmd(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	struct kprobe_data *kret_data = (struct kprobe_data *)ri->data;
	struct dwc3_ep *dep = (struct dwc3_ep *)regs->regs[0];

	kret_data->x0 = dep;

	return 0;
}

static int exit_dwc3_send_gadget_ep_cmd(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	struct kprobe_data *kret_data = (struct kprobe_data *)ri->data;
	struct dwc3_ep *dep = (struct dwc3_ep *)kret_data->x0;
	int ret = (int)regs->regs[0];
	u32			reg;
	u8			epnum;

	reg = dwc3_exynos_readl(dep->regs, DWC3_DEPCMD);
	epnum = dep->number;

	if ((reg & DWC3_DEPCMD_ENDTRANSFER) && ((epnum == 0) || (epnum == 1))) {
		if (ret == -ETIMEDOUT) {
			pr_info("%s : End Transfer Command timed out ret = %d\n", __func__, ret);
			regs->regs[0] = 0;
		}
	}

	return 0;
}
#endif

static int entry_dwc3_gadget_pullup(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	struct usb_gadget *g = (struct usb_gadget *)regs->regs[0];
	struct dwc3	*dwc = gadget_to_dwc(g);
	int is_on = (int)regs->regs[1];

	pr_info("%s on=%d, pullups_connected=%d\n", __func__, is_on, dwc->pullups_connected);

	/*
	 * Avoid unnecessary DWC3 core wake-ups If the Exynos configuration
	 * is not completed.
	 */

	if (g_dwc3_exynos->skip_kret_pullup == true)
		goto skip_force_pullup;

	if (is_on && g_dwc3_exynos && !g_dwc3_exynos->vbus_state) {
		pr_info("%s exynos setup is not done: vbus_state =%d!!\n",
				__func__, g_dwc3_exynos->vbus_state);

		regs->regs[1] = 0;
		g_dwc3_exynos->force_pullup = true;
	}

skip_force_pullup:
	return 0;
}

static int exit_dwc3_gadget_pullup(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	int ret = (int)regs->regs[0];

	pr_info("%s--- ret = %d\n", __func__, ret);

	return 0;
}

static int entry_xhci_start(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	struct kprobe_data *kret_data = (struct kprobe_data *)ri->data;
	struct xhci_hcd *xhci = (struct xhci_hcd *)regs->regs[0];

	pr_info("%s\n", __func__);

	kret_data->x0 = xhci;

	return 0;
}
static int exit_xhci_start(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	struct kprobe_data *kret_data = (struct kprobe_data *)ri->data;
	struct xhci_hcd *xhci = (struct xhci_hcd *)kret_data->x0;

	pr_info("%s\n", __func__);

	pr_info("%s: xhci->run_graceperiod: %lu\n", __func__, xhci->run_graceperiod);
	if (xhci->run_graceperiod) {
		pr_info("%s: need to clear xhci->run_graceperiod\n", __func__);
		xhci->run_graceperiod = 0;
		pr_info("%s: xhci->run_graceperiod: %lu\n", __func__, xhci->run_graceperiod);
	}

	return 0;
}

static int entry_xhci_mem_init(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	pr_info("%s+++\n", __func__);

	return 0;
}

static int exit_xhci_mem_init(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	pr_info("%s---\n", __func__);

#if IS_ENABLED(CONFIG_SND_EXYNOS_USB_AUDIO)
	g_hwinfo->mem_init = true;
#endif
	return 0;
}

static int entry_usb_add_hcd(struct kretprobe_instance *ri,
					struct pt_regs *regs)
{
	struct kprobe_data *kret_data = (struct kprobe_data *)ri->data;
	struct usb_hcd *hcd = (struct usb_hcd *)regs->regs[0];

	pr_info("%s\n", __func__);

	hcd->skip_phy_initialization = 1;
	kret_data->x0 = hcd;

	return 0;
}

static int exit_usb_add_hcd(struct kretprobe_instance *ri,
					struct pt_regs *regs)
{
	struct kprobe_data *kret_data = (struct kprobe_data *)ri->data;
	struct usb_hcd *hcd = (struct usb_hcd *)kret_data->x0;
#if IS_ENABLED(CONFIG_SND_EXYNOS_USB_AUDIO)
	struct xhci_hcd *xhci = hcd_to_xhci(hcd);
#endif
	int hcd_irq = g_dwc3_exynos->hcd_irq_affinity;
	int ret = (int)regs->regs[0];

	pr_info("%s\n", __func__);

	if (ret < 0) {
		pr_info("%s is abnormally terminated!! Err %d\n", __func__, ret);
		return 0;
	}

#if IS_ENABLED(CONFIG_SND_EXYNOS_USB_AUDIO)
	if (xhci->main_hcd)
		exynos_main_hcd = xhci->main_hcd;
	if (xhci->shared_hcd)
		exynos_shared_hcd = xhci->shared_hcd;
#endif

	if (hcd_irq && usb_hcd_is_primary_hcd(hcd)) {
		pr_info("%s set hcd affinity to cpu %d\n", __func__, hcd_irq);
		irq_set_affinity_hint(hcd->irq, cpumask_of(hcd_irq));
	}

	return 0;
}

static int entry_usb_remove_hcd(struct kretprobe_instance *ri,
					struct pt_regs *regs)
{
	pr_info("%s\n", __func__);

#if IS_ENABLED(CONFIG_SND_EXYNOS_USB_AUDIO)
	if (exynos_main_hcd) {
		pr_info("%s reset hcd affinity\n", __func__);
		if (exynos_main_hcd->irq > 0)
			irq_set_affinity_hint(exynos_main_hcd->irq, NULL);
	}

	exynos_main_hcd = NULL;
	exynos_shared_hcd = NULL;
#endif
	return 0;
}

static int entry_xhci_bus_suspend(struct kretprobe_instance *ri,
					struct pt_regs *regs)
{
	struct kprobe_data *kret_data = (struct kprobe_data *)ri->data;
	struct usb_hcd *hcd = (struct usb_hcd *)regs->regs[0];

	pr_info("%s\n", __func__);

	kret_data->x0 = hcd;

	return 0;
}

static int exit_xhci_bus_suspend(struct kretprobe_instance *ri,
					struct pt_regs *regs)
{
#if IS_ENABLED(CONFIG_SND_EXYNOS_USB_AUDIO)
	struct kprobe_data *kret_data = (struct kprobe_data *)ri->data;
	struct usb_hcd *hcd = (struct usb_hcd *)kret_data->x0;
	struct xhci_hcd *xhci = hcd_to_xhci(hcd);
	int main_hcd;
#endif

	if (!otg_connection) {
		pr_info("%s: otg_connection is 0. Skip unlock\n", __func__);
		return 0;
	}

#if IS_ENABLED(CONFIG_SND_EXYNOS_USB_AUDIO)
	if (hcd == xhci->main_hcd) {
		main_hcd = 1;
		__pm_relax(main_hcd_wakelock);
		pr_info("%s, pm_state = %d\n", __func__, xhci_exynos_pm_state);
		xhci_exynos_pm_state = BUS_SUSPEND;

	} else {
		main_hcd = 0;
#ifdef CONFIG_EXYNOS_USBDRD_PHY30
		__pm_relax(shared_hcd_wakelock);
#endif
	}
	pr_info("%s: %s unlock\n", __func__, main_hcd ? "main_hcd" : "shared_hcd");
#else
	pr_info("%s: usb audio module is not enabled\n", __func__);
#endif
	return 0;
}

static int entry_xhci_bus_resume(struct kretprobe_instance *ri,
					struct pt_regs *regs)
{
#if IS_ENABLED(CONFIG_SND_EXYNOS_USB_AUDIO)
	struct usb_hcd *hcd = (struct usb_hcd *)regs->regs[0];
	struct xhci_hcd *xhci = hcd_to_xhci(hcd);
	int main_hcd;
#endif

	if (!otg_connection) {
		pr_info("%s: otg_connection is 0. Skip lock\n", __func__);
		return 0;
	}

#if IS_ENABLED(CONFIG_SND_EXYNOS_USB_AUDIO)
	if (hcd == xhci->main_hcd) {
		main_hcd = 1;
		__pm_stay_awake(main_hcd_wakelock);
		pr_info("%s, pm_state = %d\n", __func__, xhci_exynos_pm_state);
		xhci_exynos_pm_state = BUS_RESUME;
		/*
		 * Wakelock should be released again because call event is
		 * already done. Sometimes bus resume happens after call event.
		 */
		if (exynos_usb_scenario_info() == AUDIO_MODE_IN_CALL) {
			pr_info("%s, release wakelock in call state\n", __func__);
			__pm_relax(main_hcd_wakelock);
		}
	} else {
		main_hcd = 0;
#ifdef CONFIG_EXYNOS_USBDRD_PHY30
		__pm_stay_awake(shared_hcd_wakelock);
#endif
	}

	pr_info("%s: %s lock\n", __func__, main_hcd ? "main_hcd" : "shared_hcd");
#else
	pr_info("%s: usb audio module is not enabled\n", __func__);
#endif

	return 0;
}

static int entry_dwc3_event_buffers_setup(struct kretprobe_instance *ri,
		struct pt_regs *regs)
{
	struct dwc3 *dwc = (struct dwc3 *)regs->regs[0];
	struct dwc3_event_buffer *evt = dwc->ev_buf;

	pr_info("%s evt->flags %x\n", __func__, evt->flags);

	/*Clearing of DWC3_EVENT_PENDING if already set to avoid IRQ storm*/
	if (evt->flags & DWC3_EVENT_PENDING)
		evt->flags &= ~DWC3_EVENT_PENDING;

#if IS_ENABLED(CONFIG_SOC_S5E8365) || IS_ENABLED(CONFIG_SOC_S5E8865)
	/*
	 * If the TxFIFOs have already been resized due to the handling
	 * of ISO eps, it can be helpful to rest them. This can be
	 * useful in situations where more EPs are required.
	 */
	if (!dwc->do_fifo_resize && dwc->num_ep_resized) {
		pr_info("%s Reset TxFIFOs\n", __func__);
		dwc3_exynos_tx_fifo_resize(dwc, dwc->eps[3]->number, 1);
		dwc->num_ep_resized = 0;
	}
#endif

	return 0;
}

static int entry_dwc3_gadget_ep_queue(struct kretprobe_instance *ri, struct pt_regs *regs)
{
#if IS_ENABLED(CONFIG_USB_EXYNOS_TPMON_MODULE)
	struct usb_request *request = (struct usb_request *)regs->regs[1];

	usb_tpmon_check_tp(request->length, DWC3_GCTL_PRTCAP_DEVICE);
#endif
	return 0;
}

#ifdef CONFIG_ANDROID_USB_CONFIGFS_UEVENT
static int entry_android_work(struct kretprobe_instance *ri,
				struct pt_regs *regs)
{
	struct work_struct *data = (struct work_struct *)regs->regs[0];
	struct kprobe_data *kret_data = (struct kprobe_data *)ri->data;
	char *disconnected_strs[2] = { "USB_STATE=DISCONNECTED", NULL };
	char *connected_strs[2] = { "USB_STATE=CONNECTED", NULL };
	char *configured_strs[2] = { "USB_STATE=CONFIGURED", NULL };
	bool disconnected = false;
	bool connected = false;
	bool configured = false;
	struct android_uevent_opts *opts = container_of(data,
			struct android_uevent_opts, work);

	kret_data->x0 = data;

	if (!opts || !opts->dev)
		return 0;

	if (!opts->configured && opts->connected && opts->sw_connected) {
		pr_info("usb: %s: send usb connected uevent when usb reconnect by reset\n", __func__);
		opts->sw_connected = false;
	}

	if (opts->connected != opts->sw_connected) {
		if (opts->connected)
			connected = true;
		else
			disconnected = true;
	}
	if (opts->configured)
		configured = true;

	if (connected)
		pr_info("[%s] sent uevent %s\n", __func__, connected_strs[0]);

	if (configured)
		pr_info("[%s] sent uevent %s\n", __func__, configured_strs[0]);

	if (disconnected)
		pr_info("[%s] sent uevent %s\n", __func__, disconnected_strs[0]);

	return 0;
}

static int exit_android_work(struct kretprobe_instance *ri,
				struct pt_regs *regs)
{
	struct kprobe_data *kret_data = (struct kprobe_data *)ri->data;
	struct work_struct *data = kret_data->x0;
	struct android_uevent_opts *opts = container_of(data,
			struct android_uevent_opts, work);

	if (opts->configured)
		pr_info("%s: USB_STATE=CONFIGURED\n", __func__);

	return 0;
}
#endif

static int entry_configfs_composite_setup(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	struct usb_gadget *gadget = (struct usb_gadget *)regs->regs[0];
	const struct usb_ctrlrequest *ctrl = (const struct usb_ctrlrequest *)regs->regs[1];
	struct usb_composite_dev *cdev;
	struct usb_function		*f = NULL;
	struct usb_configuration *c = NULL;

	cdev = get_gadget_data(gadget);
	if (!cdev) {
		pr_info("usb: cdev is NULL\n");
		return 0;
	}

	if (cdev->config) {
		list_for_each_entry(f, &cdev->config->functions, list)
			if (!strcmp(f->name, "ss_mon")) {
				if (f->req_match && !f->req_match(f, ctrl, true))
					f->setup(f, ctrl);
			}
	} else {
		list_for_each_entry(c, &cdev->configs, list)
			list_for_each_entry(f, &c->functions, list)
			if (!strcmp(f->name, "ss_mon")) {
				if (f->req_match && !f->req_match(f, ctrl, true))
					f->setup(f, ctrl);
			}
	}
	return 0;
}

static int entry___dwc3_gadget_ep_enable(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	struct dwc3_ep *dep = (struct dwc3_ep *)regs->regs[0];
	unsigned int action = (unsigned int)regs->regs[1];
	struct dwc3		*dwc = dep->dwc;

	/* DWC3_DEPCFG_ACTION_MODIFY is only done during CONNDONE */
	if (action == DWC3_DEPCFG_ACTION_MODIFY && dep->number == 1) {

		pr_info("usb: dwc3_gadget_conndone_interrupt (%d)\n", dwc->speed);
		switch (dwc->speed) {
		case DWC3_DSTS_SUPERSPEED_PLUS:
#if defined(CONFIG_USB_NOTIFY_PROC_LOG) && IS_ENABLED(CONFIG_SEC_USB_CB)
			store_usblog_notify_cb(SEC_CB_USBSTATE,
				(void *)"USB_STATE=ENUM:CONNDONE:PSS", NULL);
#endif
			break;
		case DWC3_DSTS_SUPERSPEED:
#if defined(CONFIG_USB_NOTIFY_PROC_LOG) && IS_ENABLED(CONFIG_SEC_USB_CB)
			store_usblog_notify_cb(SEC_CB_USBSTATE,
				(void *)"USB_STATE=ENUM:CONNDONE:SS", NULL);
#endif
			break;
		case DWC3_DSTS_HIGHSPEED:
#if defined(CONFIG_USB_NOTIFY_PROC_LOG) && IS_ENABLED(CONFIG_SEC_USB_CB)
			store_usblog_notify_cb(SEC_CB_USBSTATE,
				(void *)"USB_STATE=ENUM:CONNDONE:HS", NULL);
#endif
			break;
		case DWC3_DSTS_FULLSPEED:
#if defined(CONFIG_USB_NOTIFY_PROC_LOG) && IS_ENABLED(CONFIG_SEC_USB_CB)
			store_usblog_notify_cb(SEC_CB_USBSTATE,
				(void *)"USB_STATE=ENUM:CONNDONE:FS", NULL);
#endif
			break;
		}
	}
	return 0;
}

static int entry_dwc3_gadget_reset_interrupt(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	struct dwc3 *dwc = (struct dwc3 *)regs->regs[0];

#if	IS_ENABLED(CONFIG_USB_CONFIGFS_F_SS_MON_GADGET) && IS_ENABLED(CONFIG_SEC_USB_CB)
	usb_reset_notify_cb(dwc->gadget);
#endif
	pr_info("usb: dwc3_gadget_reset_interrupt (Speed:%d)\n", dwc->gadget->speed);
	return 0;
}

static int entry_dwc3_gadget_vbus_draw(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
#if	IS_ENABLED(CONFIG_USB_CONFIGFS_F_SS_MON_GADGET) && IS_ENABLED(CONFIG_SEC_USB_CB)
	struct usb_gadget *gadget = (struct usb_gadget *)regs->regs[0];
#endif
	unsigned int mA = (unsigned int)regs->regs[1];

	switch (mA) {
	case 2:
#if	IS_ENABLED(CONFIG_USB_CONFIGFS_F_SS_MON_GADGET) && IS_ENABLED(CONFIG_SEC_USB_CB)
		if ((gadget->state == USB_STATE_ADDRESS) || (gadget->state == USB_STATE_CONFIGURED))
			pr_info("usb: pd usb configured : skip suspend notification\n");
		else {
			pr_info("usb: dwc3_gadget_vbus_draw: suspend\n");
			make_suspend_current_event_cb();
		}
#endif
		break;
	case 100:
		break;
	case 500:
		break;
	case 900:
		break;
	default:
		break;
	}
	return 0;
}

static int entry_dwc3_gadget_run_stop(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	struct dwc3 *dwc = (struct dwc3 *)regs->regs[0];
	struct kprobe_data *data = (struct kprobe_data *)ri->data;
	int is_on = (int)regs->regs[1];

	data->x0 = dwc;
	data->x3 = is_on;
	pr_info("usb: dwc3_gadget_run_stop : is_on = %d\n", is_on);

	return 0;
}

static int exit_dwc3_gadget_run_stop(struct kretprobe_instance *ri,
				   struct pt_regs *regs)
{
	unsigned long long retval = regs_return_value(regs);
	struct kprobe_data *data = (struct kprobe_data *)ri->data;
#if	IS_ENABLED(CONFIG_USB_CONFIGFS_F_SS_MON_GADGET) && IS_ENABLED(CONFIG_SEC_USB_CB)
	struct dwc3 *dwc = data->x0;
#endif
	int is_on;

	is_on = data->x3;
#if	IS_ENABLED(CONFIG_USB_CONFIGFS_F_SS_MON_GADGET) && IS_ENABLED(CONFIG_SEC_USB_CB)
	vbus_session_notify_cb(dwc->gadget, is_on, retval);
#endif
	if (retval) {
		pr_info("usb: dwc3_gadget_run_stop : dwc3_gadget %s failed (%lld)\n",
			is_on ? "ON" : "OFF", retval);
	}

	return 0;
}

#if IS_ENABLED(CONFIG_SOC_S5E9965)
void usb_pin_kthread_to_cpu_work(struct work_struct *data)
{
#if IS_ENABLED(CONFIG_USB_EXYNOS_TPMON_MODULE)
	struct task_struct *task;
	cpumask_t mask;
	int cpu;
	int ret;

	task = usb_stor_task;
	if (!task) {
		pr_err("%s: usb_stor_task is NULL!\n", __func__);
		return;
	}

	cpu = g_dwc3_exynos->hcd_irq_affinity;
	if (!cpu_online(cpu)) {
		pr_err("%s: CPU %d is offline!\n", __func__, cpu);
		return;
	}

	cpumask_clear(&mask);
	cpumask_set_cpu(cpu, &mask);

	ret = set_cpus_allowed_ptr(task, &mask);
	if (ret)
		pr_err("%s: Failed to set CPU affinity: %d\n", __func__, ret);
	else
		pr_info("%s: Pinned kthread (pid=%d) to CPU %d\n", __func__, task_pid_nr(task), cpu);

	usb_stor_task = NULL;
#endif
}

static int entry_usb_stor_probe2(struct kretprobe_instance *ri,
					struct pt_regs *regs)
{
#if IS_ENABLED(CONFIG_USB_EXYNOS_TPMON_MODULE)
	struct kprobe_data *kret_data = (struct kprobe_data *)ri->data;
	struct us_data *us = (struct us_data *)regs->regs[0];

	pr_info("%s\n", __func__);

	kret_data->x0 = us;
#endif
	return 0;
}

static int exit_usb_stor_probe2(struct kretprobe_instance *ri,
					struct pt_regs *regs)
{
#if IS_ENABLED(CONFIG_USB_EXYNOS_TPMON_MODULE)
	struct kprobe_data *kret_data = (struct kprobe_data *)ri->data;
	struct us_data *us = (struct us_data *)kret_data->x0;
	struct dwc3_exynos *exynos = g_dwc3_exynos;
	int hcd_irq = exynos->hcd_irq_affinity;

	pr_info("%s\n", __func__);

	if (hcd_irq) {
		usb_stor_task = us->ctl_thread;
		queue_work(exynos->usb_stor_wq, &exynos->usb_stor_work);
	}
#endif
	return 0;
}

static int entry_usb_stor_bulk_transfer_sglist(struct kretprobe_instance *ri,
					struct pt_regs *regs)
{
#if IS_ENABLED(CONFIG_USB_EXYNOS_TPMON_MODULE)
	int data_size = (int)regs->regs[4];
	usb_tpmon_check_tp(data_size, UAS_THRES);
#endif
	return 0;
}

static int entry_uas_submit_urbs(struct kretprobe_instance *ri,
					struct pt_regs *regs)
{
#if IS_ENABLED(CONFIG_USB_EXYNOS_TPMON_MODULE)
	struct scsi_cmnd *cmnd = (struct scsi_cmnd *)regs->regs[0];
	int data_size = (cmnd->sdb).length;

	pr_debug("%s\n", __func__);
	usb_tpmon_check_tp(data_size, UAS_THRES);
#endif
	return 0;
}
#endif

static int entry_usb_gadget_connect_locked(struct kretprobe_instance *ri,
					struct pt_regs *regs)
{
	if (g_dwc3_exynos->skip_kret_pullup) {
		pr_info("%s skipped !!\n", __func__);
		return 0;
	}
	g_dwc3_exynos->pullup_state = 1;
	pr_info("%s enter !!\n", __func__);

	return 0;
}

static int exit_usb_gadget_connect_locked(struct kretprobe_instance *ri,
					struct pt_regs *regs)
{
	if (g_dwc3_exynos->skip_kret_pullup)
		return 0;
	g_dwc3_exynos->pullup_state = 0;
	pr_info("%s exit !!\n", __func__);

	return 0;
}

#define ENTRY_EXIT(name) {\
	.handler = exit_##name,\
	.entry_handler = entry_##name,\
	.data_size = sizeof(struct kprobe_data),\
	.maxactive = 8,\
	.kp.symbol_name = #name,\
}

#define ENTRY(name) {\
	.entry_handler = entry_##name,\
	.data_size = sizeof(struct kprobe_data),\
	.maxactive = 8,\
	.kp.symbol_name = #name,\
}

static struct kretprobe dwc3_kret_probes[] = {
	ENTRY(__dwc3_set_mode),
	ENTRY(dwc3_core_soft_reset),
	ENTRY_EXIT(dwc3_gadget_init),
	ENTRY_EXIT(dwc3_gadget_pullup),
	ENTRY_EXIT(xhci_start),
	ENTRY_EXIT(xhci_mem_init),
	ENTRY_EXIT(xhci_bus_suspend),
	ENTRY(xhci_bus_resume),
	ENTRY_EXIT(usb_add_hcd),
	ENTRY(dwc3_event_buffers_setup),
	ENTRY(usb_remove_hcd),
#if IS_ENABLED(CONFIG_SOC_S5E8855)
	ENTRY_EXIT(dwc3_send_gadget_ep_cmd),
#endif
	ENTRY(dwc3_gadget_ep_queue),
	ENTRY_EXIT(usb_gadget_connect_locked),
#ifdef CONFIG_ANDROID_USB_CONFIGFS_UEVENT
	ENTRY_EXIT(android_work),
#endif
#if IS_ENABLED(CONFIG_SOC_S5E9965)
	ENTRY_EXIT(usb_stor_probe2),
	ENTRY(usb_stor_bulk_transfer_sglist),
	ENTRY(uas_submit_urbs),
#endif
	ENTRY(configfs_composite_setup),
	ENTRY(dwc3_gadget_reset_interrupt),
	ENTRY(__dwc3_gadget_ep_enable),
	ENTRY_EXIT(dwc3_gadget_run_stop),
	ENTRY(dwc3_gadget_vbus_draw),
};

int dwc3_kretprobe_init(void)
{
	int ret;
	int i;

	for (i = 0; i < ARRAY_SIZE(dwc3_kret_probes); i++) {
		ret = register_kretprobe(&dwc3_kret_probes[i]);
		if (ret < 0) {
			pr_err("register_kretprobe failed, returned %d\n", ret);
		}
	}

	return 0;
}

void dwc3_kretprobe_exit(void)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(dwc3_kret_probes); i++)
		unregister_kretprobe(&dwc3_kret_probes[i]);
}

MODULE_SOFTDEP("pre:dwc3-exynos-usb");
MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("DesignWare USB3 EXYNOS Glue Layer function handler");

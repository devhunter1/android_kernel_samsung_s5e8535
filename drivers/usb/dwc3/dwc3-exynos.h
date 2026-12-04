/* SPDX-License-Identifier: GPL-2.0 */
/*
 * dwc3-exynos.h - Samsung EXYNOS DWC3 Specific Glue layer header
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 */

#ifndef __LINUX_USB_DWC3_EXYNOS_H
#define __LINUX_USB_DWC3_EXYNOS_H

/* Exynos Specific Register Definition */

/* LINK Registers */
#define DWC3_LU3LFPSRXTIM	0xd010
#define DWC3_LSKIPFREQ		0xd020
#define DWC3_LLUCTL		0xd024
#define DWC3_BU31RHBDBG		0xd800

/* Link Register - LLUCTL */
#define DWC3_PENDING_HP_TIMER_US(n)	((n) << 16)
#define DWC3_LLUCTL_LTSSM_TIMER_OVRRD	BIT(23)
#define DWC3_EN_US_HP_TIMER		BIT(15)
#define DWC3_LLUCTL_PIPE_RESET		BIT(7)
#define DWC3_FORCE_GEN1			BIT(10)
#define DWC3_LLUCTL_TX_TS1_CNT(n)	((n) << 0)
#define DWC3_LLUCTL_TX_TS1_CNT_MASK	DWC3_LLUCTL_TX_TS1_CNT(0x1f)

/* Link Register - LSKIPFREQ */
#define DWC3_PM_ENTRY_TIMER_US(n)	((n) << 20)
#define DWC3_PM_ENTRY_TIMER_US_MASK	DWC3_PM_ENTRY_TIMER_US(0xf)
#define DWC3_PM_LC_TIMER_US(n)		((n) << 24)
#define DWC3_PM_LC_TIMER_US_MASK	DWC3_PM_LC_TIMER_US(0x7)
#define DWC3_EN_PM_TIMER_US		BIT(27)

/* Global User Control 1 Register */
#define DWC3_GUCTL1_PARKMODE_DISABLE_SS	BIT(17)
#define DWC3_GUCTL1_TX_IPGAP_LINECHECK_DIS	BIT(28)
#define DWC3_GUCTL1_DEV_L1_EXIT_BY_HW	BIT(24)
#define DWC3_GUCTL1_DEV_DECOUPLE_L1L2_EVT	BIT(31)
#define DWC3_GUCTL1_IP_GAP_ADD_ON(n)		((n) << 21)
#define DWC3_GUCTL1_IP_GAP_ADD_ON_MASK	(DWC3_GUCTL1_IP_GAP_ADD_ON(0x7))

#define DWC3_GUCTL3_RETRYDISABLE		BIT(16)

/* Debug Register */
#define DWC3_BU31RHBDBG_TOUTCTL	(0x1 << 3)

#define DWC3_EXYNOS_IGNORE_CORE_OPS	0xff

#define USB_BUS_CLOCK_DELAY_MS 3000

/* USB Suspend State related to System Sleep */
#define USB_NORMAL 0
#define USB_SUSPEND_PREPARE 1
#define USB_POST_SUSPEND 2

struct dwc3_exynos_rsw {
	struct otg_fsm		*fsm;
	struct work_struct	work;
};

struct dwc3_exynos_config { /* Exynos Specific Configuations */
	bool adj_sof_accuracy;
	bool sparse_transfer_control;
	bool no_extra_delay;
	bool ux_exit_in_px_quirk;
	bool elastic_buf_mode_quirk;
	bool force_gen1;
	bool u1u2_exitfail_to_recov_quirk;
	u32 usb_host_device_timeout;
	u32 suspend_clk_freq;
	bool usb20_pkt_retry_disable;
};

struct dwc3_exynos {
	struct platform_device	*usb2_phy;
	struct platform_device	*usb3_phy;
	struct device		*dev;
	struct dwc3		*dwc;
	struct dev_pm_ops       dwc3_pm_ops;
	struct dev_pm_ops	*xhci_pm_ops;

	struct clk		**clocks;
	struct clk		*bus_clock;
	struct clk		*sclk_clock;

	struct dwc3_exynos_rsw	rsw;
	struct dwc3_otg		*dotg;

	/* To check USB connection */
	int			vbus_state;
	bool			vbus_active;
	struct dwc3_exynos_config config;
	bool 			force_pullup;
	bool			pullup_state;

#if IS_ENABLED(CONFIG_USB_EXYNOS_RETRY_CONFIGURATION)
	/* Timer and retry count for USB device reconnection */
	struct timer_list	usb_connect_timer;
	int			retry_cnt;
	int			retry_disable;
	int			connection_fail;
#endif

	struct delayed_work	usb_qos_lock_delayed_work;
	int			lazy_vbus_up;

	bool			usb_data_enabled;
	bool			id_active;
	bool			skip_kret_pullup;
	int			hcd_irq_affinity;

#if IS_ENABLED(CONFIG_SOC_S5E9965)
	struct workqueue_struct *usb_stor_wq;
	struct work_struct usb_stor_work;
#endif
#if IS_ENABLED(CONFIG_EXYNOS_ITMON) || IS_ENABLED(CONFIG_EXYNOS_ITMON_V2)
	struct  notifier_block usb_itmon_nb;
#endif
#if IS_ENABLED(CONFIG_DEBUG_SNAPSHOT)
	struct  notifier_block usb_panic_nb;
#endif
	struct xhci_hcd_exynos *xhci_exynos;
};

struct usb_udc {
        struct usb_gadget_driver        *driver;
        struct usb_gadget               *gadget;
        struct device                   dev;
        struct list_head                list;
        bool                            vbus;
        bool                            started;
};

/**
 * dwc3_reg_group - DWC3 register group
 * @start: register group start address
 * @end: register group end address
 * @off: register offset from the base address
 */
struct dwc3_reg_group {
	u32 start;
	u32 end;
	u32 off;
};

bool dwc3_exynos_rsw_available(struct device *dev);
int dwc3_exynos_rsw_setup(struct device *dev, struct otg_fsm *fsm);
void dwc3_exynos_rsw_exit(struct device *dev);
int dwc3_exynos_rsw_start(struct device *dev);
void dwc3_exynos_rsw_stop(struct device *dev);
int dwc3_exynos_id_event(struct device *dev, int state);
int dwc3_exynos_vbus_event(struct device *dev, bool vbus_active);
int dwc3_exynos_reg_dump(struct dwc3_exynos *exynos);
int dwc3_exynos_phy_enable(int owner, bool on);
int dwc3_exynos_set_bus_clock(struct device *dev, int clk_level);
int dwc3_exynos_set_sclk_clock(struct device *dev);

int dwc3_exynos_core_init(struct dwc3 *dwc, struct dwc3_exynos *exynos);
#if IS_ENABLED(CONFIG_SOC_S5E8365) || IS_ENABLED(CONFIG_SOC_S5E8535) || IS_ENABLED(CONFIG_SOC_S5E8865)
void dwc3_exynos_gadget_disconnect_proc(struct dwc3 *dwc);
#endif
int dwc3_core_susphy_set(struct dwc3 *dwc, int on);
extern void exynos_usbdrd_shutdown_notice(int shutdown);
extern void exynos_usbdrd_dp_use_notice(int lane);
inline u32 dwc3_exynos_readl(void __iomem *base, u32 offset);
inline void dwc3_exynos_writel(void __iomem *base, u32 offset, u32 value);
#if defined(CONFIG_OTG_CDP_SUPPORT)
void exynos_usbdrd_cdp_set(struct phy *phy, int val);
#endif
#endif /* __LINUX_USB_DWC3_EXYNOS_H */

/****************************************************************************
 *
 * Copyright (c) 2014 - 2021 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/

/* Implements interface */
#include "platform_mif_s6165.h"

#if IS_ENABLED(CONFIG_EXYNOS_HSI_IOMMU)
#include <linux/iommu.h>
#include <soc/samsung/exynos-hsi-iommu-exp.h>

extern void pcie_mif_set_iommu_dom(struct pcie_mif *pcie, struct iommu_domain *iommu_dom);
extern struct iommu_domain *pcie_mif_get_iommu_dom(struct pcie_mif *pcie);
#endif

static struct platform_mif *g_platform;

extern void acpm_init_eint_clk_req(u32 eint_num);
extern int exynos_pcie_rc_chk_link_status(int ch_num);

#ifdef CONFIG_SCSC_BB_PAEAN
extern int exynos_acpm_write_reg(struct device_node *acpm_mfd_node, u8 sid, u16 type, u8 reg, u8 value);
#endif

static unsigned long sharedmem_base;
static size_t sharedmem_size;

#define HWID_UNUSED -1
static int hwid = HWID_UNUSED;
module_param(hwid, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(hwid, "hwid for hcf load");

static bool disable_apm_setup = true;
module_param(disable_apm_setup, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(disable_apm_setup, "Disable host APM setup");

#ifdef CONFIG_SCSC_BB_REDWOOD
static uint on_pinctrl_delay = 60;
module_param(on_pinctrl_delay, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(on_pinctrl_delay, "wlbt_pinctrl on delay(ms)");

static uint off_pinctrl_delay = 160;
module_param(off_pinctrl_delay, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(off_pinctrl_delay, "wlbt_pinctrl off delay(us)");
#endif

static uint wlbt_status_timeout_value = 500;
module_param(wlbt_status_timeout_value, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(wlbt_status_timeout_value, "wlbt_status_timeout(ms)");

static uint scan2mem_timeout_value = 5000;
module_param(scan2mem_timeout_value, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(scan2mem_timeout_value, "scan2mem_timeout(ms)");

static bool enable_scandump_wlbt_status_timeout;
module_param(enable_scandump_wlbt_status_timeout, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(enable_scandump_wlbt_status_timeout, "wlbt_status_timeout(ms)");

static bool force_to_wlbt_status_timeout;
module_param(force_to_wlbt_status_timeout, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(force_to_wlbt_status_timeout, "wlbt_status_timeout(ms)");

static bool enable_platform_mif_arm_reset = true;
module_param(enable_platform_mif_arm_reset, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(enable_platform_mif_arm_reset, "Enables WIFIBT ARM cores reset");

static bool enable_link_fail_panic = false;
module_param(enable_link_fail_panic, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(enable_link_fail_panic, "Enables kernel panic when link up fail");

#if defined(CONFIG_SCSC_BB_PAEAN) || defined(CONFIG_SCSC_BB_REDWOOD)
static bool keep_powered = true;
#else
static bool keep_powered = false;
#endif
module_param(keep_powered, bool, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(keep_powered, "Keep WLBT powered after reset, to sleep flash module");

static const char *states[5] = {"OFF", "ON", "SLEEP", "HOLD", "ERROR"};

static enum pcie_ctrl_state state = PCIE_STATE_OFF;

static const char *events[7] = {"RST ON", "RST OFF", "CLAIM", "RELEASE", "PMU OFF", "PMU ON", "LINK CHANGE"};

#ifdef CONFIG_SCSC_QOS
#if defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)
/* cpucl0: 400Mhz / 864Mhz / 1248Mhz for cpucl0 */
static uint qos_cpucl0_lv[] = {0, 4, 8};
/* cpucl1: 672Mhz / 1440Mhz / 2592Mhz for cpucl1 */
static uint qos_cpucl1_lv[] = {0, 8, 20};
/* cpucl2: 672Mhz / 1536Mhz / 2900Mhz for cpucl2 */
static uint qos_cpucl2_lv[] = {0, 9, 24};
/* cpucl3: 672Mhz / 1536Mhz / 3207Mhz for cpucl3 */
static uint qos_cpucl3_lv[] = {0, 9, 26};
/* int: 133Mhz / 332Mhz / 800Mhz */
static uint qos_int_lv[] = {7, 4, 0};
/* mif: 421Mhz / 2028Mhz / 7206Mhz */
static uint qos_mif_lv[] = {12, 5, 0};
#else
/* cpucl0: 400Mhz / 864Mhz / 1248Mhz for cpucl0 */
static uint qos_cpucl0_lv[] = {0, 4, 8};
/* cpucl1: 576Mhz / 1344Mhz / 2208Mhz for cpucl1 */
static uint qos_cpucl1_lv[] = {0, 8, 17};
/* cpucl2: 576Mhz / 1344Mhz / 2208Mhz for cpucl2 */
static uint qos_cpucl2_lv[] = {0, 8, 17};
/* int: 133Mhz / 332Mhz / 800Mhz */
static uint qos_int_lv[] = {7, 4, 0};
/* mif: 421Mhz / 1716Mhz / 3172Mhz */
static uint qos_mif_lv[] = {12, 5, 0};
#endif /*CONFIG_SOC_S5E9945*/
module_param_array(qos_cpucl0_lv, uint, NULL, 0644);
MODULE_PARM_DESC(qos_cpucl0_lv, "S5E9945 DVFS Lv of CPUCL0 to apply Min/Med/Max PM QoS");

module_param_array(qos_cpucl1_lv, uint, NULL, 0644);
MODULE_PARM_DESC(qos_cpucl1_lv, "S5E9945 DVFS Lv of CPUCL1 to apply Min/Med/Max PM QoS");

module_param_array(qos_cpucl2_lv, uint, NULL, 0644);
MODULE_PARM_DESC(qos_cpucl2_lv, "S5E9945 DVFS Lv of CPUCL2 to apply Min/Med/Max PM QoS");

#if defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)
module_param_array(qos_cpucl3_lv, uint, NULL, 0644);
MODULE_PARM_DESC(qos_cpucl3_lv, "S5E9945 DVFS Lv of CPUCL3 to apply Min/Med/Max PM QoS");
#endif

module_param_array(qos_int_lv, uint, NULL, 0644);
MODULE_PARM_DESC(qos_int_lv, "DVFS Level of INT");

module_param_array(qos_mif_lv, uint, NULL, 0644);
MODULE_PARM_DESC(qos_mif_lv, "DVFS Level of MIF");
#endif /*CONFIG_SCSC_QOS*/

struct event_record {
	enum pcie_event_type event;
	bool complete;
	ktime_t event_time;
} __packed;

#define EVENT_QUEUE_SIZE 256

struct event_ring_buffer {
	struct event_record events[EVENT_QUEUE_SIZE];
	unsigned int head;
	unsigned int tail;
	unsigned int count;
};

static struct event_ring_buffer event_queue;

static inline void event_ring_buffer_init(struct event_ring_buffer *rb)
{
	rb->head = 0;
	rb->tail = 0;
	rb->count = 0;
}

static inline bool event_ring_buffer_is_empty(struct event_ring_buffer *rb)
{
	return rb->count == 0;
}

static inline bool event_ring_buffer_is_full(struct event_ring_buffer *rb)
{
	if(rb->count == EVENT_QUEUE_SIZE) {
		SCSC_TAG_INFO_DEV(PLAT_MIF, g_platform->dev, "event ring buffer is full\n");
		return true;
	} else {
		return false;
	}
}

static inline int event_ring_buffer_put(struct event_ring_buffer *rb, struct event_record *ev)
{
	if (event_ring_buffer_is_full(rb))
		return -ENOSPC;

	rb->events[rb->head] = *ev;
	rb->head = (rb->head + 1) % EVENT_QUEUE_SIZE;
	rb->count++;

	return 0;
}

static inline int event_ring_buffer_get(struct event_ring_buffer *rb, struct event_record *ev)
{
	if (event_ring_buffer_is_empty(rb))
		return -ENODATA;

	*ev = rb->events[rb->tail];
	rb->tail = (rb->tail + 1) % EVENT_QUEUE_SIZE;
	rb->count--;

	return 0;
}

static inline int event_ring_buffer_peek_last(struct event_ring_buffer *rb, struct event_record *ev)
{
	unsigned int last_idx;

	if (event_ring_buffer_is_empty(rb))
		return -ENODATA;

	last_idx = (rb->head == 0) ? (EVENT_QUEUE_SIZE - 1) : (rb->head - 1);
	*ev = rb->events[last_idx];

	return 0;
}

static inline void event_ring_buffer_remove_last(struct event_ring_buffer *rb)
{
	if (event_ring_buffer_is_empty(rb))
		return;

	rb->head = (rb->head == 0) ? (EVENT_QUEUE_SIZE - 1) : (rb->head - 1);
	rb->count--;
}

void (*scsc_pcie_print_bitmap) (void);

enum CLK_REQ_TYPE {
	BEFORE_LINKUP,
	AFTER_LINKUP,
	LAST
};

const char *clk_req_print_type[3] = {
	"before linkup",
	"after linkup",
	"last",
};

/* CLK_REQ PEND
 * clk_req gpa3-6
 * BASE 0xA0C
 * bit 6 (0x40)
*/
#define CLK_REQ_PEND_BASE 0x12850A0C
void __iomem *clk_req_pending;

static void print_clk_req_pend(struct platform_mif * platform, int num)
{
#if !(defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955) || defined(CONFIG_SOC_S5E9965) || defined(CONFIG_SOC_S5E9975)) || defined(SCSC_SEP_VERSION)
	u32 clk_req = 0;
	u32 pending = 0;
	clk_req_pending = ioremap(CLK_REQ_PEND_BASE, SZ_4);
	clk_req = gpio_get_value(platform->clk_req_gpio);
	pending = readl(clk_req_pending);
	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "%s clk_req= 0x%x, pending bit= 0x%x\n",clk_req_print_type[num], clk_req, pending);
	iounmap(clk_req_pending);
#endif
}

/* These variables are used to determine when the FSM thread operates in conjunction with context acquisition. */
static ktime_t last_fsm_start_time;
static ktime_t last_fsm_end_time;
static enum pcie_event_type last_event_type;
static ktime_t last_event_time;

static DEFINE_RWLOCK(is_parked_lock);

inline void platform_int_debug(struct platform_mif *platform);

#define platform_mif_from_mif_abs(MIF_ABS_PTR) container_of(MIF_ABS_PTR, struct platform_mif, interface)
#define PCIE_LINK_ON	0
#define PCIE_LINK_OFF	1

#ifdef CONFIG_WLBT_KUNIT
#include "./kunit/kunit_platform_mif_s6165.c"
#endif

#ifdef CONFIG_SCSC_BB_REDWOOD
static void platform_mif_control_suspend_gpio(struct scsc_mif_abs *interface, u8 value)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	u8 ret;
	SCSC_TAG_DEBUG_DEV(PLAT_MIF,platform->dev, "set suspend_gpio %d\n", value);
	gpio_set_value(platform->suspend_gpio, value);
	ret = gpio_get_value(platform->suspend_gpio);
	SCSC_TAG_INFO_DEV(PLAT_MIF,platform->dev, "set suspend_gpio %d\n", ret);
}
#endif

#if defined(CONFIG_SCSC_RUNTIMEPM)
static int platform_mif_set_fw_runtime_pm(struct scsc_mif_abs *interface, int runtime_pm)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	return pcie_mif_set_fw_runtime_pm(platform->pcie, runtime_pm);
}
#endif

static void platform_mif_link_change(void)
{
	int need_delay;
	unsigned long flags;

	spin_lock_irqsave(&g_platform->link_spinlock, flags);
	need_delay = pcie_mif_link_change(g_platform->pcie);
	set_pcie_change(g_platform->pcie, false);
	if(need_delay){
		spin_unlock_irqrestore(&g_platform->link_spinlock, flags);
		msleep(5);
		pcie_mif_l1ss_ctrl(g_platform->pcie, 1);
	} else {
		pcie_mif_l1ss_ctrl(g_platform->pcie, 1);
		spin_unlock_irqrestore(&g_platform->link_spinlock, flags);
	}
}

static inline int platform_mif_update_users(enum pcie_event_type event, struct platform_mif *platform)
{
	if (event == PCIE_EVT_CLAIM) {
		platform->host_users = 1;
	} else if (event == PCIE_EVT_RELEASE) {
		platform->host_users = 0;
	} else if (event == PCIE_EVT_PMU_ON_REQ) {
		platform->fw_users = 1;
	} else if (event == PCIE_EVT_PMU_OFF_REQ) {
		if (platform->fw_users) platform->fw_users -= 1;
	}

	return platform->fw_users + platform->host_users;
}

static void platform_mif_pcie_control_fsm_prepare_fw(struct platform_mif *platform)
{
	/* FW users start with '1' as per design */
	platform->fw_users = 1;
	platform->off_req = false;
	state = PCIE_STATE_OFF;
}

static int platform_mif_pcie_control_fsm(void *data)
{
	struct platform_mif *platform = data;
	struct event_record ev_data;
	enum pcie_ctrl_state old_state;
	int ret = 0;
	int current_users;
	unsigned long flags;

	while (true) {
		wait_event_interruptible(platform->event_wait_queue,
					 kthread_should_stop() ||
					 !event_ring_buffer_is_empty(&event_queue) ||
				         kthread_should_park());

		if (kthread_should_park()) {
			kthread_parkme();
		}
		if (kthread_should_stop()) {
			break;
		}

		spin_lock_irqsave(&platform->event_lock, flags);
		if (event_ring_buffer_get(&event_queue, &ev_data) != 0) {
			spin_unlock_irqrestore(&platform->event_lock, flags);
			SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "no event to process\n");
			continue;
		}
		spin_unlock_irqrestore(&platform->event_lock, flags);

		if (pcie_get_shutdown_flag(platform->pcie)) {
			SCSC_TAG_ERR(PLAT_MIF, "Not allow to handle event(%d) due to device shutdown\n", ev_data.event);
			if (ev_data.complete)
				complete(&platform->pcie_on);
			continue;
		}

		last_fsm_start_time = ktime_get();
		last_event_time = ev_data.event_time;
		last_event_type = ev_data.event;
		old_state = state;

		current_users = platform_mif_update_users(ev_data.event, platform);

		switch(state) {
		case PCIE_STATE_OFF:
			if (ev_data.event == PCIE_EVT_RST_ON) {
				print_clk_req_pend(platform, BEFORE_LINKUP);
				ret = pcie_mif_poweron(platform->pcie);
				print_clk_req_pend(platform, AFTER_LINKUP);
				if (ret)
					state = PCIE_STATE_ERROR;
				else
					state = PCIE_STATE_ON;
			}
			break;

		case PCIE_STATE_ON:
			if (ev_data.event == PCIE_EVT_RST_OFF) {
				pcie_mif_poweroff(platform->pcie);
				state = PCIE_STATE_OFF;
			} else if (ev_data.event == PCIE_EVT_PMU_OFF_REQ) {
				if (current_users == 0) {
					SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "No PCIe users. Send PMU_AP_MSG_WLBT_PCIE_OFF_ACCEPT\n");
					pcie_set_mbox_pmu_pcie(platform->pcie, PMU_AP_MSG_WLBT_PCIE_OFF_ACCEPT);
					pcie_mif_poweroff(platform->pcie);
					state = PCIE_STATE_SLEEP;
				} else {
					SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "PCIe users. Send PMU_AP_MSG_WLBT_PCIE_OFF_REJECT\n");
					if(scsc_pcie_print_bitmap != NULL)
						scsc_pcie_print_bitmap();
					/* Since off is rejected, we have to
					 * increase the number of fw_users */
					platform->fw_users += 1;
					pcie_set_mbox_pmu_pcie(platform->pcie, PMU_AP_MSG_WLBT_PCIE_OFF_REJECT);
					state = PCIE_STATE_HOLD_HOST;
				}
				/* Required to be tested for CB calls */
				platform->off_req = false;
			}
			break;

		case PCIE_STATE_HOLD_HOST:
			/* PCIE is hold by the host */
			if (ev_data.event == PCIE_EVT_RST_OFF) {
				pcie_mif_poweroff(platform->pcie);
				state = PCIE_STATE_OFF;
			} else if (ev_data.event == PCIE_EVT_RELEASE && platform->host_users == 0) {
				/* If host releases the pcie usage, send the message
			 	* to PMU */
				pcie_mif_l1ss_ctrl(platform->pcie, 0);
				SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "Host PCIe release. Send PMU_AP_MSG_WLBT_PCIE_OFF_REJECT_CANCEL\n");
				pcie_set_mbox_pmu_pcie(platform->pcie, PMU_AP_MSG_WLBT_PCIE_OFF_REJECT_CANCEL);
				pcie_mif_l1ss_ctrl(platform->pcie, 1);
				state = PCIE_STATE_ON;
			}
			break;

		case PCIE_STATE_SLEEP:
			if (ev_data.event == PCIE_EVT_RST_OFF) {
				state = PCIE_STATE_OFF;
			} else if (ev_data.event == PCIE_EVT_CLAIM ||
				   ev_data.event == PCIE_EVT_PMU_ON_REQ) {
				print_clk_req_pend(platform, BEFORE_LINKUP);
				ret = pcie_mif_poweron(platform->pcie);
				print_clk_req_pend(platform, AFTER_LINKUP);
				if (ret)
					state = PCIE_STATE_ERROR;
				else
					state = PCIE_STATE_ON;
			}
			break;

		case PCIE_STATE_ERROR:
		default:
			break;
		}

		last_fsm_end_time = ktime_get();

		if (old_state != state) {
			SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "PCIE state (%s) -> (%s) on event %s. Users %d complete %d\n",
					  states[old_state], states[state], events[ev_data.event], current_users, ev_data.complete);
		}

		if (ev_data.event == PCIE_EVT_PMU_ON_REQ)
			wake_unlock(&platform->wakehash_wakelock);

		/* If State is in ERROR, skip the CB/completion so services
		 * can fail properly */
		if (state == PCIE_STATE_ERROR) {
			SCSC_TAG_ERR(PLAT_MIF, "PCIE_STATE_ERROR in turning PCIE On : ret = %d\n", ret);
#if IS_ENABLED(CONFIG_DEBUG_SNAPSHOT)
			if(enable_link_fail_panic)
				dbg_snapshot_do_dpm_policy(GO_S2D_ID);
#endif
		}

		if(ev_data.event == PCIE_EVT_LINK_CHANGE) {
			platform_mif_link_change();
		}

		if (ev_data.complete)
			complete(&platform->pcie_on);
	}

	return 0;
}

static int __platform_mif_send_event_to_fsm(struct platform_mif *platform, int event, bool comp)
{
	struct event_record ev;
	struct event_record last;

	unsigned long flags;

	spin_lock_irqsave(&platform->event_lock, flags);

	/* deletes both the claim event and the release event from the queue
	 * when a release event arrives while a claim event is the last event in the queue.
	 */
	if (!event_ring_buffer_is_empty(&event_queue) && event == PCIE_EVT_RELEASE) {
		if (event_ring_buffer_peek_last(&event_queue, &last) == 0) {
			if (last.event == PCIE_EVT_CLAIM) {
				SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "remove claim/release event\n");
				event_ring_buffer_remove_last(&event_queue);
				goto done;
			}
		}
	}

	ev.event = event;
	ev.complete = comp;
	ev.event_time = ktime_get();

	if (event_ring_buffer_put(&event_queue, &ev) == -ENOSPC) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev, "event queue is full\n");
		spin_unlock_irqrestore(&platform->event_lock, flags);
		return -ENOSPC;
	}

	wake_up_interruptible(&platform->event_wait_queue);

done:
	spin_unlock_irqrestore(&platform->event_lock, flags);
	return 0;
}

static int platform_mif_send_event_to_fsm(struct platform_mif *platform, enum pcie_event_type event)
{
	return __platform_mif_send_event_to_fsm(platform, event, false);
}

static int platform_mif_send_event_to_fsm_wait_completion(struct platform_mif *platform, enum pcie_event_type event)
{
	if (!platform->t)
		return -EIO;

	return __platform_mif_send_event_to_fsm(platform, event, true);
}

#if !(defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)) || defined(SCSC_SEP_VERSION)
irqreturn_t platform_mif_set_wlbt_clk_handler(int irq, void *data)
{
	/*This isr can't be called because of clearing pending intr by ohters(ex ACPM, etc) */

	struct platform_mif *platform = (struct platform_mif *)data;

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "irq : %d\n", irq);

	return IRQ_HANDLED;
}
#endif

static irqreturn_t platform_wlbt_wakeup_handler(int irq, void *data)
{
	struct platform_mif *platform = (struct platform_mif *)data;

	bool wake_val = gpio_get_value(platform->gpio_num);

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "wake_val %d\n", wake_val);
	if (wake_val == PCIE_LINK_ON) {
		wake_lock(&platform->wakehash_wakelock);
		platform_mif_send_event_to_fsm(platform, PCIE_EVT_PMU_ON_REQ);
	}

	return IRQ_HANDLED;
}

#if !(defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955) || defined(CONFIG_SOC_S5E9965) || defined(CONFIG_SOC_S5E9975)) || defined(SCSC_SEP_VERSION)
static void platform_mif_set_wlbt_clk(struct platform_mif *platform)
{
	u32 eint_num;
	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "\n");
#if defined(SCSC_SEP_VERSION)
#if defined(CONFIG_SOC_S5E9945)
	eint_num = 30;
#elif defined(CONFIG_SOC_S5E9955)
	eint_num = 31;
#else
	eint_num = 15;
#endif
#elif defined(CONFIG_SOC_S5E9925)
	eint_num = 32;
#elif defined(CONFIG_SOC_S5E9935)
	eint_num = 33;
#endif
	acpm_init_eint_clk_req(eint_num);

}

static int platform_mif_register_clk(struct platform_mif *platform)
{
	int ret = 0;
	platform->clk_irq = gpio_to_irq(of_get_named_gpio(platform->dev->of_node,
				"wlbt,clk_gpio", 0));
	if (platform->clk_irq <= 0) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev, "cannot get clk_gpio\n");
		return -EINVAL;
	}
	ret = devm_request_threaded_irq(platform->dev, platform->clk_irq, NULL, platform_mif_set_wlbt_clk_handler,
			IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING | IRQF_ONESHOT, DRV_NAME, platform);
	if (IS_ERR_VALUE((unsigned long)ret)) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev,
				"Failed to register Clk handler: %d. Aborting.\n", ret);
		return -EINVAL;
	}
	return 0;
}
#endif

static void platform_mif_unregister_wakeup_irq(struct platform_mif *platform)
{
	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "Unregistering IRQs\n");

	disable_irq_wake(platform->wakeup_irq);
	devm_free_irq(platform->dev, platform->wakeup_irq, platform);
}

static int platform_mif_register_wakeup_irq(struct platform_mif *platform)
{
	int err;

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "Registering IRQs\n");

	err = devm_request_irq(platform->dev, platform->wakeup_irq, platform_wlbt_wakeup_handler,
			IRQF_TRIGGER_FALLING | IRQF_ONESHOT, DRV_NAME, platform);

	if (IS_ERR_VALUE((unsigned long)err)) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev,
				"Failed to register Wakeup handler: %d. Aborting.\n", err);
		err = -ENODEV;
		return err;
	}

	enable_irq_wake(platform->wakeup_irq);

	return 0;
}

#ifdef CONFIG_SCSC_QOS
static int platform_mif_set_affinity_cpu(struct scsc_mif_abs *interface, u8 msi, u8 cpu)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	return pcie_mif_set_affinity_cpu(platform->pcie, msi, cpu);
}

static int qos_get_param(char *buffer, const struct kernel_param *kp)
{
	/* To get cpu_policy of cl0 and cl1*/
	struct cpufreq_policy *cpucl0_policy = cpufreq_cpu_get(0);
	struct cpufreq_policy *cpucl1_policy = cpufreq_cpu_get(4);
	struct cpufreq_policy *cpucl2_policy = cpufreq_cpu_get(7);
#if defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)
	struct cpufreq_policy *cpucl3_policy = cpufreq_cpu_get(9);
#endif
	struct dvfs_rate_volt *int_domain_fv;
	struct dvfs_rate_volt *mif_domain_fv;
	u32 int_lv, mif_lv;
	int count = 0;

	count += sprintf(buffer + count, "CPUCL0 QoS: %u, %u, %u\n",
			cpucl0_policy->freq_table[qos_cpucl0_lv[0]].frequency,
			cpucl0_policy->freq_table[qos_cpucl0_lv[1]].frequency,
			cpucl0_policy->freq_table[qos_cpucl0_lv[2]].frequency);
	count += sprintf(buffer + count, "CPUCL1 QoS: %u, %u, %u\n",
			cpucl1_policy->freq_table[qos_cpucl1_lv[0]].frequency,
			cpucl1_policy->freq_table[qos_cpucl1_lv[1]].frequency,
			cpucl1_policy->freq_table[qos_cpucl1_lv[2]].frequency);

	count += sprintf(buffer + count, "CPUCL2 QoS: %u, %u, %u\n",
			cpucl2_policy->freq_table[qos_cpucl2_lv[0]].frequency,
			cpucl2_policy->freq_table[qos_cpucl2_lv[1]].frequency,
			cpucl2_policy->freq_table[qos_cpucl2_lv[2]].frequency);

#if defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)
	count += sprintf(buffer + count, "CPUCL3 QoS: %u, %u, %u\n",
			cpucl3_policy->freq_table[qos_cpucl3_lv[0]].frequency,
			cpucl3_policy->freq_table[qos_cpucl3_lv[1]].frequency,
			cpucl3_policy->freq_table[qos_cpucl3_lv[2]].frequency);
#endif

	int_lv = cal_dfs_get_lv_num(ACPM_DVFS_INT);
	int_domain_fv =
		kcalloc(int_lv, sizeof(struct dvfs_rate_volt), GFP_KERNEL);
	cal_dfs_get_rate_asv_table(ACPM_DVFS_INT, int_domain_fv);
	count += sprintf(buffer + count, "INT QoS: %lu, %lu, %lu\n",
			int_domain_fv[qos_int_lv[0]].rate, int_domain_fv[qos_int_lv[1]].rate,
			int_domain_fv[qos_int_lv[2]].rate);

	mif_lv = cal_dfs_get_lv_num(ACPM_DVFS_MIF);
	mif_domain_fv =
		kcalloc(mif_lv, sizeof(struct dvfs_rate_volt), GFP_KERNEL);
	cal_dfs_get_rate_asv_table(ACPM_DVFS_MIF, mif_domain_fv);
	count += sprintf(buffer + count, "MIF QoS: %lu, %lu, %lu\n",
			mif_domain_fv[qos_mif_lv[0]].rate, mif_domain_fv[qos_mif_lv[1]].rate,
			mif_domain_fv[qos_mif_lv[2]].rate);

	cpufreq_cpu_put(cpucl0_policy);
	cpufreq_cpu_put(cpucl1_policy);
	cpufreq_cpu_put(cpucl2_policy);
#if defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)
	cpufreq_cpu_put(cpucl3_policy);
#endif
	kfree(int_domain_fv);
	kfree(mif_domain_fv);

	return count;
}

const struct kernel_param_ops domain_id_ops = {
	.set = NULL,
	.get = &qos_get_param,
};
module_param_cb(qos_info, &domain_id_ops, NULL, 0444);

static void platform_mif_verify_qos_table(struct platform_mif *platform)
{
	u32 index;
	u32 int_lv_num, mif_lv_num;
#if !(defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955))
	u32 cl0_max_idx, cl1_max_idx, cl2_max_idx;
#else
	u32 cl0_max_idx, cl1_max_idx, cl2_max_idx, cl3_max_idx;
#endif
	u32 int_max_idx, mif_max_idx;

	cl0_max_idx = cpufreq_frequency_table_get_index(platform->qos.cpucl0_policy,
							platform->qos.cpucl0_policy->max);
	cl1_max_idx = cpufreq_frequency_table_get_index(platform->qos.cpucl1_policy,
							platform->qos.cpucl1_policy->max);
	cl2_max_idx = cpufreq_frequency_table_get_index(platform->qos.cpucl2_policy,
							platform->qos.cpucl2_policy->max);
#if defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)
	cl3_max_idx = cpufreq_frequency_table_get_index(platform->qos.cpucl3_policy,
							platform->qos.cpucl3_policy->max);
#endif

	int_lv_num = cal_dfs_get_lv_num(ACPM_DVFS_INT);
	if (int_lv_num)
		int_max_idx = (int_lv_num - 1);
	else
		int_max_idx = 0;

	mif_lv_num = cal_dfs_get_lv_num(ACPM_DVFS_MIF);
	if (mif_lv_num)
		mif_max_idx = (mif_lv_num - 1);
	else
		mif_max_idx = 0;

	for (index = SCSC_QOS_DISABLED; index < SCSC_QOS_MAX; index++) {
#if !(defined(SCSC_SEP_VERSION) && (defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)))
		qos_cpucl0_lv[index] = min(qos_cpucl0_lv[index], cl0_max_idx);
		qos_cpucl1_lv[index] = min(qos_cpucl1_lv[index], cl1_max_idx);
		qos_cpucl2_lv[index] = min(qos_cpucl2_lv[index], cl2_max_idx);
#if defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)
		qos_cpucl3_lv[index] = min(qos_cpucl3_lv[index], cl3_max_idx);
#endif
#endif
		qos_int_lv[index] = min(qos_int_lv[index], int_max_idx);
		qos_mif_lv[index] = min(qos_mif_lv[index], mif_max_idx);
	}
}

static int platform_mif_qos_init(struct platform_mif *platform)
{
	u32 int_lv, mif_lv;

	int_lv = cal_dfs_get_lv_num(ACPM_DVFS_INT);
	mif_lv = cal_dfs_get_lv_num(ACPM_DVFS_MIF);

	platform->qos.cpucl0_policy = cpufreq_cpu_get(0);
	platform->qos.cpucl1_policy = cpufreq_cpu_get(4);
	platform->qos.cpucl2_policy = cpufreq_cpu_get(7);
#if defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)
	platform->qos.cpucl3_policy = cpufreq_cpu_get(9);
#endif

	platform->qos_enabled = false;

#if !(defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955))
	if ((!platform->qos.cpucl0_policy) || (!platform->qos.cpucl1_policy) ||
	    (!platform->qos.cpucl2_policy)) {
#else
	if ((!platform->qos.cpucl0_policy) || (!platform->qos.cpucl1_policy) ||
	    (!platform->qos.cpucl2_policy) || (!platform->qos.cpucl3_policy)) {
#endif
		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
				"PM QoS init error. CPU policy is not loaded\n");
		return -ENOENT;
	}

	platform->qos.int_domain_fv =
		devm_kzalloc(platform->dev, sizeof(struct dvfs_rate_volt) * int_lv, GFP_KERNEL);
	platform->qos.mif_domain_fv =
		devm_kzalloc(platform->dev, sizeof(struct dvfs_rate_volt) * mif_lv, GFP_KERNEL);

	cal_dfs_get_rate_asv_table(ACPM_DVFS_INT, platform->qos.int_domain_fv);
	cal_dfs_get_rate_asv_table(ACPM_DVFS_MIF, platform->qos.mif_domain_fv);

	if ((!platform->qos.int_domain_fv) || (!platform->qos.mif_domain_fv)) {
		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
				"PM QoS init error. DEV(MIF,INT) policy is not loaded\n");
		return -ENOENT;
	}

	/* verify pre-configured freq-levels of cpucl0/1/2/3 */
	platform_mif_verify_qos_table(platform);

	platform->qos_enabled = true;

	return 0;
}

static int platform_mif_pm_qos_add_request(struct scsc_mif_abs *interface, struct scsc_mifqos_request *qos_req, enum scsc_qos_config config)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	if (!platform)
		return -ENODEV;

	if (!platform->qos_enabled) {
		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
				  "PM QoS not configured\n");
		return -EOPNOTSUPP;
	}

	qos_req->cpu_cluster0_policy = cpufreq_cpu_get(0);
	qos_req->cpu_cluster1_policy = cpufreq_cpu_get(4);
	qos_req->cpu_cluster2_policy = cpufreq_cpu_get(7);
#if defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)
	qos_req->cpu_cluster3_policy = cpufreq_cpu_get(9);
#endif

#if !(defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955))
	if ((!qos_req->cpu_cluster0_policy) || (!qos_req->cpu_cluster1_policy) ||
	    (!qos_req->cpu_cluster2_policy)) {
#else
	if ((!qos_req->cpu_cluster0_policy) || (!qos_req->cpu_cluster1_policy) ||
	    (!qos_req->cpu_cluster2_policy) || (!qos_req->cpu_cluster3_policy)) {
#endif
		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
				"PM QoS add request error. CPU policy not loaded\n");
		return -ENOENT;
	}

	if (config == SCSC_QOS_DISABLED) {
		/* Update MIF/INT QoS */
		exynos_pm_qos_add_request(&qos_req->pm_qos_req_mif, PM_QOS_BUS_THROUGHPUT, 0);
		exynos_pm_qos_add_request(&qos_req->pm_qos_req_int, PM_QOS_DEVICE_THROUGHPUT, 0);

		/* Update Clusters QoS */
		freq_qos_tracer_add_request(&qos_req->cpu_cluster0_policy->constraints,
						&qos_req->pm_qos_req_cl0, FREQ_QOS_MIN, 0);
		freq_qos_tracer_add_request(&qos_req->cpu_cluster1_policy->constraints,
						&qos_req->pm_qos_req_cl1, FREQ_QOS_MIN, 0);
		freq_qos_tracer_add_request(&qos_req->cpu_cluster2_policy->constraints,
						&qos_req->pm_qos_req_cl2, FREQ_QOS_MIN, 0);
#if defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)
		freq_qos_tracer_add_request(&qos_req->cpu_cluster3_policy->constraints,
						&qos_req->pm_qos_req_cl3, FREQ_QOS_MIN, 0);
#endif

		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "PM QoS add request: SCSC_QOS_DISABLED\n");
	} else {
		u32 qos_lv = config -1;
		/* Update MIF/INT QoS*/
		exynos_pm_qos_add_request(&qos_req->pm_qos_req_mif, PM_QOS_BUS_THROUGHPUT,
				platform->qos.mif_domain_fv[qos_mif_lv[qos_lv]].rate);
		exynos_pm_qos_add_request(&qos_req->pm_qos_req_int, PM_QOS_DEVICE_THROUGHPUT,
				platform->qos.int_domain_fv[qos_int_lv[qos_lv]].rate);

		/* Update Clusters QoS*/
		freq_qos_tracer_add_request(&qos_req->cpu_cluster0_policy->constraints,
										&qos_req->pm_qos_req_cl0, FREQ_QOS_MIN,
				platform->qos.cpucl0_policy->freq_table[qos_cpucl0_lv[qos_lv]].frequency);
		freq_qos_tracer_add_request(&qos_req->cpu_cluster1_policy->constraints,
										&qos_req->pm_qos_req_cl1, FREQ_QOS_MIN,
				platform->qos.cpucl1_policy->freq_table[qos_cpucl1_lv[qos_lv]].frequency);
		freq_qos_tracer_add_request(&qos_req->cpu_cluster2_policy->constraints,
										&qos_req->pm_qos_req_cl2, FREQ_QOS_MIN,
				platform->qos.cpucl2_policy->freq_table[qos_cpucl2_lv[qos_lv]].frequency);
#if defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)
		freq_qos_tracer_add_request(&qos_req->cpu_cluster3_policy->constraints,
										&qos_req->pm_qos_req_cl3, FREQ_QOS_MIN,
				platform->qos.cpucl3_policy->freq_table[qos_cpucl3_lv[qos_lv]].frequency);

		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
			"PM QoS add request: %u. CL0 %u CL1 %u CL2 %u CL3 %u MIF %lu INT %lu\n", config,
			platform->qos.cpucl0_policy->freq_table[qos_cpucl0_lv[qos_lv]].frequency,
			platform->qos.cpucl1_policy->freq_table[qos_cpucl1_lv[qos_lv]].frequency,
			platform->qos.cpucl2_policy->freq_table[qos_cpucl2_lv[qos_lv]].frequency,
			platform->qos.cpucl3_policy->freq_table[qos_cpucl3_lv[qos_lv]].frequency,
			platform->qos.mif_domain_fv[qos_mif_lv[qos_lv]].rate,
			platform->qos.int_domain_fv[qos_int_lv[qos_lv]].rate);
#else
		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
			"PM QoS add request: %u. CL0 %u CL1 %u CL2 %u MIF %lu INT %lu\n", config,
			platform->qos.cpucl0_policy->freq_table[qos_cpucl0_lv[qos_lv]].frequency,
			platform->qos.cpucl1_policy->freq_table[qos_cpucl1_lv[qos_lv]].frequency,
			platform->qos.cpucl2_policy->freq_table[qos_cpucl2_lv[qos_lv]].frequency,
			platform->qos.mif_domain_fv[qos_mif_lv[qos_lv]].rate,
			platform->qos.int_domain_fv[qos_int_lv[qos_lv]].rate);
#endif
	}

	return 0;
}

static int platform_mif_pm_qos_update_request(struct scsc_mif_abs *interface, struct scsc_mifqos_request *qos_req, enum scsc_qos_config config)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	if (!platform)
		return -ENODEV;

	if (!platform->qos_enabled) {
		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "PM QoS not configured\n");
		return -EOPNOTSUPP;
	}

	if (config == SCSC_QOS_DISABLED) {
		/* Update MIF/INT QoS */
		exynos_pm_qos_update_request(&qos_req->pm_qos_req_mif, 0);
		exynos_pm_qos_update_request(&qos_req->pm_qos_req_int, 0);

		/* Update Clusters QoS */
		freq_qos_update_request(&qos_req->pm_qos_req_cl0, 0);
		freq_qos_update_request(&qos_req->pm_qos_req_cl1, 0);
		freq_qos_update_request(&qos_req->pm_qos_req_cl2, 0);
#if defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)
		freq_qos_update_request(&qos_req->pm_qos_req_cl3, 0);
#endif
		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "PM QoS update request: SCSC_QOS_DISABLED\n");
	} else {
		u32 qos_lv = config -1;
		/* Update MIF/INT QoS */
		exynos_pm_qos_update_request(&qos_req->pm_qos_req_mif,
				platform->qos.mif_domain_fv[qos_mif_lv[qos_lv]].rate);
		exynos_pm_qos_update_request(&qos_req->pm_qos_req_int,
				platform->qos.int_domain_fv[qos_int_lv[qos_lv]].rate);

		/* Update Clusters QoS */
		freq_qos_update_request(&qos_req->pm_qos_req_cl0,
			platform->qos.cpucl0_policy->freq_table[qos_cpucl0_lv[qos_lv]].frequency);
		freq_qos_update_request(&qos_req->pm_qos_req_cl1,
			platform->qos.cpucl1_policy->freq_table[qos_cpucl1_lv[qos_lv]].frequency);
		freq_qos_update_request(&qos_req->pm_qos_req_cl2,
			platform->qos.cpucl2_policy->freq_table[qos_cpucl2_lv[qos_lv]].frequency);
#if defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)
		freq_qos_update_request(&qos_req->pm_qos_req_cl3,
			platform->qos.cpucl3_policy->freq_table[qos_cpucl3_lv[qos_lv]].frequency);

		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
			"PM QoS update request: %u. CL0 %u CL1 %u CL2 %u CL3 %u MIF %lu INT %lu \n", config,
			platform->qos.cpucl0_policy->freq_table[qos_cpucl0_lv[qos_lv]].frequency,
			platform->qos.cpucl1_policy->freq_table[qos_cpucl1_lv[qos_lv]].frequency,
			platform->qos.cpucl2_policy->freq_table[qos_cpucl2_lv[qos_lv]].frequency,
			platform->qos.cpucl3_policy->freq_table[qos_cpucl3_lv[qos_lv]].frequency,
			platform->qos.mif_domain_fv[qos_mif_lv[qos_lv]].rate,
			platform->qos.int_domain_fv[qos_int_lv[qos_lv]].rate);
#else
		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
			"PM QoS update request: %u. CL0 %u CL1 %u CL2 %u MIF %lu INT %lu \n", config,
			platform->qos.cpucl0_policy->freq_table[qos_cpucl0_lv[qos_lv]].frequency,
			platform->qos.cpucl1_policy->freq_table[qos_cpucl1_lv[qos_lv]].frequency,
			platform->qos.cpucl2_policy->freq_table[qos_cpucl2_lv[qos_lv]].frequency,
			platform->qos.mif_domain_fv[qos_mif_lv[qos_lv]].rate,
			platform->qos.int_domain_fv[qos_int_lv[qos_lv]].rate);
#endif
	}

	return 0;
}

static int platform_mif_pm_qos_remove_request(struct scsc_mif_abs *interface, struct scsc_mifqos_request *qos_req)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	if (!platform)
		return -ENODEV;

	if (!platform->qos_enabled) {
		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
				  "PM QoS not configured\n");
		return -EOPNOTSUPP;
	}

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
						"PM QoS remove request\n");

	/* Remove MIF/INT QoS */
	exynos_pm_qos_remove_request(&qos_req->pm_qos_req_mif);
	exynos_pm_qos_remove_request(&qos_req->pm_qos_req_int);

	/* Remove Clusters QoS */
	freq_qos_tracer_remove_request(&qos_req->pm_qos_req_cl0);
	freq_qos_tracer_remove_request(&qos_req->pm_qos_req_cl1);
	freq_qos_tracer_remove_request(&qos_req->pm_qos_req_cl2);
#if defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955)
	freq_qos_tracer_remove_request(&qos_req->pm_qos_req_cl3);
#endif
	return 0;
}
#endif /*CONFIG_SCSC_QOS*/

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 4, 0))
static void platform_recovery_disabled_reg(struct scsc_mif_abs *interface, bool (*handler)(void))
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	unsigned long flags;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Registering mif recovery %pS\n", handler);
	spin_lock_irqsave(&platform->mif_spinlock, flags);
	platform->recovery_disabled = handler;
	spin_unlock_irqrestore(&platform->mif_spinlock, flags);
}

static void platform_recovery_disabled_unreg(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	unsigned long flags;

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "Unregistering mif recovery\n");
	spin_lock_irqsave(&platform->mif_spinlock, flags);
	platform->recovery_disabled = NULL;
	spin_unlock_irqrestore(&platform->mif_spinlock, flags);
}
#endif

static void platform_mif_irq_default_handler(int irq, void *data)
{
	/* Avoid unused parameter error */
	(void)irq;
	(void)data;

	/* int handler not registered */
	SCSC_TAG_INFO_DEV(PLAT_MIF, NULL, "INT handler not registered\n");
}

static void platform_mif_irq_reset_request_default_handler(int irq, void *data)
{
	/* Avoid unused parameter error */
	(void)irq;
	(void)data;

	/* int handler not registered */
	SCSC_TAG_INFO_DEV(PLAT_MIF, NULL, "INT reset_request handler not registered\n");
}

static void platform_mif_wlan_isr(int irq, void *data)
{
	struct platform_mif *platform = (struct platform_mif *)data;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "IRQ received\n");

	if (platform->wlan_handler != platform_mif_irq_default_handler)
		platform->wlan_handler(irq, platform->irq_dev);
	else
		SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "MIF wlan Interrupt Handler not registered\n");
}

static void platform_mif_wpan_isr(int irq, void *data)
{
	struct platform_mif *platform = (struct platform_mif *)data;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "IRQ received\n");

	if (platform->wpan_handler != platform_mif_irq_default_handler)
		platform->wpan_handler(irq, platform->irq_dev_wpan);
	else
		SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "MIF wpan Interrupt Handler not registered\n");
}

static void platform_mif_pmu_isr(int irq, void *data)
{
	struct platform_mif *platform = (struct platform_mif *)data;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "IRQ received\n");

	if (platform->pmu_handler != platform_mif_irq_default_handler)
		platform->pmu_handler(irq, platform->irq_dev_pmu);
	else
		SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "MIF PMU Interrupt Handler not registered\n");
}

static void platform_mif_pmu_pcie_isr(int irq, void *data)
{
	struct platform_mif *platform = (struct platform_mif *)data;
	u32 cmd = pcie_get_mbox_pmu_pcie(platform->pcie);
	unsigned long flags;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "PCIE IRQ received\n");

	switch (cmd) {
	case PMU_AP_MSG_PCIE_OFF_REQ:
		SCSC_TAG_INFO(PLAT_MIF, "Received PMU IRQ cmd [PCIE OFF REQ]\n");
		spin_lock_irqsave(&platform->cb_sync, flags);
		platform->off_req = true;
		platform_mif_send_event_to_fsm(platform, PCIE_EVT_PMU_OFF_REQ);
		spin_unlock_irqrestore(&platform->cb_sync, flags);
		return; /* don't proceed to pmu_handler as we handle PCIE OFF REQ only here */
	case PMU_AP_MSG_LINK_CHANGE:
		SCSC_TAG_INFO(PLAT_MIF, "Received PMU IRQ cmd [PCIE LINK CHANGE REQ]\n");
		spin_lock_irqsave(&platform->cb_sync, flags);
		set_pcie_change(platform->pcie, true);
		platform_mif_send_event_to_fsm(platform, PCIE_EVT_LINK_CHANGE);
		spin_unlock_irqrestore(&platform->cb_sync, flags);
		break;
	default:
		break;
	}

	if (platform->pmu_pcie_handler != platform_mif_irq_default_handler){
		platform->pmu_pcie_handler(irq, platform->irq_dev_pmu);
	}
	else
		SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "MIF PMU pcie Interrupt Handler not registered\n");
}

static void platform_mif_pmu_error_isr(int irq, void *data)
{
	struct platform_mif *platform = (struct platform_mif *)data;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "PMU ERROR IRQ received\n");

	if (platform->pmu_error_handler != platform_mif_irq_default_handler)
		platform->pmu_error_handler(irq, platform->irq_dev_pmu);
	else
		SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "MIF PMU pcie_err Interrupt Handler not registered\n");

}

static void platform_mif_default_notifier(void)
{
	/* recovery notifier not registered */
	SCSC_TAG_INFO_DEV(PLAT_MIF, NULL, "Recovery notifier not registered\n");
}

static void platform_mif_pcie_recovery_notifier(void)
{
	struct platform_mif *platform = g_platform;

	if (platform->pcie_recovery_notifier != platform_mif_default_notifier)
		platform->pcie_recovery_notifier();
	else
		SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "MIF recovery notifier not registered\n");
}

#if IS_ENABLED(CONFIG_SCSC_MEMLOG)
static void platform_mif_set_memlog_baaw(struct platform_mif *platform, dma_addr_t paddr)
{
#define MEMLOG_CHECK(x)                                                                                                \
	do {                                                                                                           \
		int retval = (x);                                                                                      \
		if (retval < 0) {                                                                                      \
			pr_err("%s failed at L%d", __func__, __LINE__);                                                \
			goto baaw1_error;                                                                              \
		}                                                                                                      \
	} while (0)

baaw1_error:
	return;
}
#endif

static void platform_mif_destroy(struct scsc_mif_abs *interface)
{
	/* Avoid unused parameter error */
	(void)interface;
}

static char *platform_mif_get_uid(struct scsc_mif_abs *interface)
{
	/* Avoid unused parameter error */
	(void)interface;
	return "0";
}

#if IS_ENABLED(CONFIG_SCSC_MEMLOG)
static int platform_mif_set_mem_region2(struct scsc_mif_abs *interface, void __iomem *_mem_region2,
					size_t _mem_size_region2)
{
	/* If memlogger API is enabled, mxlogger's mem should be set
	 * by another routine
	 */
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	platform->mem_region2 = _mem_region2;
	platform->mem_size_region2 = _mem_size_region2;
	return 0;
}

static void platform_mif_set_memlog_paddr(struct scsc_mif_abs *interface, dma_addr_t paddr)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	platform->paddr = paddr;
}

#endif

int scsc_pcie_complete(void)
{
	ktime_t curtime;
	/*
		When link up failed, it will return error,
		but we trigger kernel panic before timeout.
		So we don't use return value for now.
	*/
	if(!wait_for_completion_timeout(&g_platform->pcie_on, 5*HZ)) {
		curtime = ktime_get();
		SCSC_TAG_ERR_DEV(PLAT_MIF, g_platform->dev, "wait for complete timeout\n");
		SCSC_TAG_ERR_DEV(PLAT_MIF, g_platform->dev,
						"curtime = %llu, last fsm start %llu, last fsm end %llu, last event %s was sent %llu\n",
						curtime, last_fsm_start_time, last_fsm_end_time, events[last_event_type], last_event_time);
		reinit_completion(&g_platform->pcie_on);
		return -EFAULT;
	}
	return 0;
}
EXPORT_SYMBOL(scsc_pcie_complete);

static bool platform_mif_get_scan2mem_mode(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	return pcie_mif_get_scan2mem_mode(platform->pcie);
}

static void platform_mif_set_scan2mem_mode(struct scsc_mif_abs *interface, bool enable)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	pcie_mif_set_scan2mem_mode(platform->pcie, enable);
}

static u32 platform_mif_get_s2m_size_octets(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	return pcie_get_s2m_size_octets(platform->pcie);
}

static unsigned long platform_mif_get_mem_start(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	return platform->mem_start;
}

/* reset=0 - release from reset */
/* reset=1 - hold reset */
static int platform_mif_reset(struct scsc_mif_abs *interface, bool reset)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	unsigned long timeout;
	bool init;
	u32 ret = 0;

	if (enable_platform_mif_arm_reset) {

		if (!reset) { /* Release from reset */
			SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, " - reset : false\n");
#ifdef CONFIG_ARCH_EXYNOS
                       SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
                                         "EXYNOS SOC_VERSION: product_id 0x%x, rev 0x%x\n",
                                          exynos_soc_info.product_id, exynos_soc_info.revision);
#endif
			if (!platform_mif_get_scan2mem_mode(interface)) {
				if (keep_powered && !pcie_get_link_down_cb_flag(platform->pcie)) {
					/* If WLBT was kept powered after reset, to allow the PMU to
					 * sleep HW, power cycle it now to reset the HW.
					 */
					SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "power cycle WLBT\n");
#ifdef CONFIG_SCSC_BB_REDWOOD
					gpio_set_value(platform->reset_gpio, 0);
					udelay(off_pinctrl_delay);
#endif
					gpio_set_value(platform->pmic_gpio, 0);
					msleep(200);
				}
			}
			gpio_set_value(platform->pmic_gpio, 1);
#ifdef CONFIG_SCSC_BB_REDWOOD
			SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "Delay between pmic_on and reset_release is set to %u ms\n", on_pinctrl_delay);
			mdelay(on_pinctrl_delay);
			gpio_set_value(platform->reset_gpio, 1);
#endif
#if !(defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955) || defined(CONFIG_SOC_S5E9965) || defined(CONFIG_SOC_S5E9975)) || defined(SCSC_SEP_VERSION)
			platform_mif_set_wlbt_clk(platform);
#endif
			/* Start always with fw_user to one */
			platform_mif_pcie_control_fsm_prepare_fw(platform);
			platform_mif_send_event_to_fsm_wait_completion(platform, PCIE_EVT_RST_ON);
			ret = scsc_pcie_complete();
			if (ret)
				return ret;

			pcie_set_link_down_cb_flag(platform->pcie, false);

			pcie_register_driver();

			/* We many need to wait until pcie is ready */
			timeout = jiffies + msecs_to_jiffies(500);
			do {
				init = pcie_is_initialized();
				if (init) {
					SCSC_TAG_INFO(PLAT_MIF, "PCIe has been initialized\n");
					break;
				}
			} while (time_before(jiffies, timeout));

			if (!init) {
				SCSC_TAG_INFO(PLAT_MIF, "PCIe has not been initialized\n");
				if (get_pcie_link_state(platform->pcie) == PCIE_LINK_STATE_ON) {
					SCSC_TAG_INFO(PLAT_MIF, "Trying to link down\n");
					platform_mif_send_event_to_fsm_wait_completion(platform, PCIE_EVT_RST_OFF);
					scsc_pcie_complete();
				}
				pcie_unregister_driver();
				return -EIO;
			}

			pcie_prepare_boot(platform->pcie);

			/* Enable L1.2 substate, l1ss is abbreviation for L1 PM Substates */
			pcie_mif_l1ss_ctrl(platform->pcie, 1);
		} else {
			SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, " - reset : true\n");

			if (platform_mif_get_scan2mem_mode(interface)) {
				SCSC_TAG_INFO(PLAT_MIF, "Wait for %dmsec to guarantee time for scandump\n", scan2mem_timeout_value);
				msleep(scan2mem_timeout_value);
			}

			platform_mif_send_event_to_fsm_wait_completion(platform, PCIE_EVT_RST_OFF);
			scsc_pcie_complete();

			if (pcie_is_initialized())
				pcie_unregister_driver();

#ifdef CONFIG_SCSC_BB_REDWOOD
			/* Note Scan2mem requires a reset */
			if (!keep_powered || platform_mif_get_scan2mem_mode(interface) || pcie_get_link_down_cb_flag(platform->pcie))
				gpio_set_value(platform->reset_gpio, 0);
#endif
			if (!platform_mif_get_scan2mem_mode(interface)) {
				if (!keep_powered || pcie_get_link_down_cb_flag(platform->pcie)) {
#ifdef CONFIG_SCSC_BB_REDWOOD
					udelay(off_pinctrl_delay);
#endif
					SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
							"pmic_gpio is set as low\n");
					gpio_set_value(platform->pmic_gpio, 0);
				} else {
					SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
							"pmic_gpio power preserved\n");
				}
			}
		}
	} else
		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "Not resetting ARM Cores - enable_platform_mif_arm_reset: %d\n",
				enable_platform_mif_arm_reset);
	return ret;
}

static void *platform_mif_map(struct scsc_mif_abs *interface, size_t *allocated)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	void *ret;

	state = PCIE_STATE_OFF;

	/* register interrupts */
	if (platform_mif_register_wakeup_irq(platform)) {
		return NULL;
	}
	ret = pcie_map(platform->pcie, allocated);
	if(!ret) {
		platform_mif_unregister_wakeup_irq(platform);
		return NULL;
	}
	return ret;
}

/* HERE: Not sure why mem is passed in - its stored in platform -
 * as it should be
 */
static void platform_mif_unmap(struct scsc_mif_abs *interface, void *mem)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	/* Avoid unused parameter error */
	(void)mem;

	platform_mif_unregister_wakeup_irq(platform);

	pcie_unmap(platform->pcie);

}

static u32 platform_mif_irq_bit_mask_status_get(struct scsc_mif_abs *interface, enum scsc_mif_abs_target target)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	struct device *dev;
	u32 val = 0;

	dev = platform->dev;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, dev, "Getting INTMR0 0x%x target %s\n", val, (target == SCSC_MIF_ABS_TARGET_WPAN) ? "WPAN" : "WLAN");
	return val;
}

static u32 platform_mif_irq_get(struct scsc_mif_abs *interface, enum scsc_mif_abs_target target)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	u32 val = 0;

	val = pcie_irq_get(platform->pcie, target);
	return val;
}

static void platform_mif_irq_bit_set(struct scsc_mif_abs *interface, int bit_num, enum scsc_mif_abs_target target)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	unsigned long flags;

	spin_lock_irqsave(&g_platform->link_spinlock, flags);
	pcie_irq_bit_set(platform->pcie, bit_num, target);
	spin_unlock_irqrestore(&g_platform->link_spinlock, flags);
}

static void platform_mif_irq_bit_clear(struct scsc_mif_abs *interface, int bit_num, enum scsc_mif_abs_target target)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	pcie_irq_bit_clear(platform->pcie, bit_num, target);
}

static void platform_mif_irq_bit_mask(struct scsc_mif_abs *interface, int bit_num, enum scsc_mif_abs_target target)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	pcie_irq_bit_mask(platform->pcie, bit_num, target);
}

static void platform_mif_irq_bit_unmask(struct scsc_mif_abs *interface, int bit_num, enum scsc_mif_abs_target target)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	pcie_irq_bit_unmask(platform->pcie, bit_num, target);
}

static void platform_mif_remap_set(struct scsc_mif_abs *interface, uintptr_t remap_addr,
				   enum scsc_mif_abs_target target)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Setting remapper address %u target %s\n", remap_addr,
			   (target == SCSC_MIF_ABS_TARGET_WPAN) ? "WPAN" : "WLAN");

	pcie_remap_set(platform->pcie, remap_addr, target);
}

static void platform_mif_irq_reg_handler(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data),
					 void *dev)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	unsigned long flags;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Registering mif int handler %pS in %p %p\n", handler, platform,
			  interface);
	spin_lock_irqsave(&platform->mif_spinlock, flags);
	platform->wlan_handler = handler;
	platform->irq_dev = dev;
	spin_unlock_irqrestore(&platform->mif_spinlock, flags);
}

static void platform_mif_irq_unreg_handler(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	unsigned long flags;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Unregistering mif int handler %p\n", interface);
	spin_lock_irqsave(&platform->mif_spinlock, flags);
	platform->wlan_handler = platform_mif_irq_default_handler;
	platform->irq_dev = NULL;
	spin_unlock_irqrestore(&platform->mif_spinlock, flags);
}

static void platform_mif_get_msi_range(struct scsc_mif_abs *interface, u8 *start, u8 *end,
				       enum scsc_mif_abs_target target)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	pcie_get_msi_range(platform->pcie, start, end, target);
}

static int platform_mif_get_pcie_link_state(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	return get_pcie_link_state(platform->pcie);
}

static void platform_mif_irq_reg_handler_wpan(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data),
					      void *dev)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	unsigned long flags;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Registering mif int handler for WPAN %pS in %p %p\n", handler,
			  platform, interface);
	spin_lock_irqsave(&platform->mif_spinlock, flags);
	platform->wpan_handler = handler;
	platform->irq_dev_wpan = dev;
	spin_unlock_irqrestore(&platform->mif_spinlock, flags);
}

static void platform_mif_irq_unreg_handler_wpan(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	unsigned long flags;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Unregistering mif int handler for WPAN %p\n", interface);
	spin_lock_irqsave(&platform->mif_spinlock, flags);
	platform->wpan_handler = platform_mif_irq_default_handler;
	platform->irq_dev_wpan = NULL;
	spin_unlock_irqrestore(&platform->mif_spinlock, flags);
}

static void platform_mif_irq_reg_reset_request_handler(struct scsc_mif_abs *interface,
						       void (*handler)(int irq, void *data), void *dev)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Registering mif reset_request int handler %pS in %p %p\n", handler,
			  platform, interface);
	platform->reset_request_handler = handler;
	platform->irq_reset_request_dev = dev;
	if (atomic_read(&platform->wlbt_irq[PLATFORM_MIF_WDOG].irq_disabled_cnt)) {
		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
				  "Default WDOG handler disabled by spurios IRQ...re-enabling.\n");
		enable_irq(platform->wlbt_irq[PLATFORM_MIF_WDOG].irq_num);
		atomic_set(&platform->wlbt_irq[PLATFORM_MIF_WDOG].irq_disabled_cnt, 0);
	}
}

static void platform_mif_irq_unreg_reset_request_handler(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "UnRegistering mif reset_request int handler %p\n", interface);
	platform->reset_request_handler = platform_mif_irq_reset_request_default_handler;
	platform->irq_reset_request_dev = NULL;
}

static void platform_mif_suspend_reg_handler(struct scsc_mif_abs *interface,
					     int (*suspend)(struct scsc_mif_abs *abs, void *data),
					     void (*resume)(struct scsc_mif_abs *abs, void *data), void *data)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Registering mif suspend/resume handlers in %p %p\n", platform,
			  interface);
	platform->suspend_handler = suspend;
	platform->resume_handler = resume;
	platform->suspendresume_data = data;
}

static void platform_mif_suspend_unreg_handler(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Unregistering mif suspend/resume handlers in %p %p\n", platform,
			  interface);
	platform->suspend_handler = NULL;
	platform->resume_handler = NULL;
	platform->suspendresume_data = NULL;
}

static __iomem void *platform_get_ramrp_ptr(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	return pcie_get_ramrp_ptr(platform->pcie);
}

static int platform_get_ramrp_buff(struct scsc_mif_abs *interface, void** buff, int count, u64 offset)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	return pcie_get_ramrp_buff(platform->pcie, buff, count, offset);
}

static int platform_mif_get_mbox_pmu(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	u32 val = 0;

	val = pcie_get_mbox_pmu(platform->pcie);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Read WB2AP_MAILBOX: %u\n", val);
	return val;
}

static int platform_mif_set_mbox_pmu(struct scsc_mif_abs *interface, u32 val)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "Write AP2WB_MAILBOX: %u\n", val);

	pcie_set_mbox_pmu(platform->pcie, val);

	return 0;
}

static int platform_mif_get_mbox_pmu_pcie(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	u32 val = 0;

	val = pcie_get_mbox_pmu_pcie(platform->pcie);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Read PMU_PCIE_MAILBOX: %u\n", val);
	return val;
}

static int platform_mif_set_mbox_pmu_pcie(struct scsc_mif_abs *interface, u32 val)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "Write PMU_PCIE_MAILBOX: %u\n", val);

	pcie_set_mbox_pmu_pcie(platform->pcie, val);

	return 0;
}

static int platform_mif_get_mbox_pmu_error(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	u32 val = 0;

	val = pcie_get_mbox_pmu_error(platform->pcie);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Read PMU_ERROR_MAILBOX: %u\n", val);
	return val;
}
#if defined(CONFIG_SCSC_BB_REDWOOD)
static void platform_mif_set_l1ss_ctrl(struct scsc_mif_abs *interface, u32 val)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "%s L1ss ctrl\n", val ? "Enable":"Disable");

	pcie_mif_l1ss_ctrl(platform->pcie, val);
}
#endif
static int platform_load_pmu_fw(struct scsc_mif_abs *interface, u32 *ka_patch, size_t ka_patch_len)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "load_pmu_fw sz %zu done\n", ka_patch_len);

	pcie_load_pmu_fw(platform->pcie, ka_patch, ka_patch_len);

	return 0;
}

#if IS_ENABLED(CONFIG_SCSC_PMU_BOOTFLAGS)
static int platform_load_pmu_fw_flags(struct scsc_mif_abs *interface, u32 *ka_patch, size_t ka_patch_len, u32 flags)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "load_pmu_fw sz %zu done, flags 0x%x\n", ka_patch_len, flags);

	pcie_load_pmu_fw_flags(platform->pcie, ka_patch, ka_patch_len, flags);

	return 0;
}
#endif

static void platform_mif_irq_reg_pmu_handler(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data),
					     void *dev)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	unsigned long flags;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Registering mif pmu int handler %pS in %p %p\n", handler, platform,
			  interface);
	spin_lock_irqsave(&platform->mif_spinlock, flags);
	platform->pmu_handler = handler;
	platform->irq_dev_pmu = dev;
	spin_unlock_irqrestore(&platform->mif_spinlock, flags);
}

static void platform_mif_irq_reg_pmu_error_handler(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data),
					     void *dev)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	unsigned long flags;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Registering mif pmu pcie_error int handler %pS in %p %p\n", handler, platform,
			  interface);
	spin_lock_irqsave(&platform->mif_spinlock, flags);
	platform->pmu_error_handler = handler;
	platform->irq_dev_pmu = dev;
	spin_unlock_irqrestore(&platform->mif_spinlock, flags);
}

static void platform_mif_irq_reg_pmu_pcie_handler(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data),
					     void *dev)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	unsigned long flags;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Registering mif pmu pcie int handler %pS in %p %p\n", handler, platform,
			  interface);
	spin_lock_irqsave(&platform->mif_spinlock, flags);
	platform->pmu_pcie_handler = handler;
	platform->irq_dev_pmu = dev;
	spin_unlock_irqrestore(&platform->mif_spinlock, flags);
}

static void platform_mif_reg_pcie_recovery_notifier(struct scsc_mif_abs *interface, void (*notifier)(void))
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	unsigned long flags;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Registering mif recovery notifier %pS in %p\n", notifier, interface);
	spin_lock_irqsave(&platform->mif_spinlock, flags);
	platform->pcie_recovery_notifier = notifier;
	spin_unlock_irqrestore(&platform->mif_spinlock, flags);
}

static void platform_mif_unreg_pcie_recovery_notifier(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	unsigned long flags;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Unregistering mif recovery notifier in %p\n", interface);
	spin_lock_irqsave(&platform->mif_spinlock, flags);
	platform->pcie_recovery_notifier = platform_mif_default_notifier;
	spin_unlock_irqrestore(&platform->mif_spinlock, flags);
}

static void platform_mif_set_pcie_cb_panic(struct scsc_mif_abs *interface, bool val)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "Set the value as %s\n", (val) ? "true":"false");

	pcie_set_pcie_cb_panic(val);
}

static void platform_mif_set_link_fail_panic(struct scsc_mif_abs *interface, bool val)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "Set the value as %s\n", (val) ? "true":"false");

	enable_link_fail_panic = val;
}

static int platform_mif_get_mifram_ref(struct scsc_mif_abs *interface, void *ptr, scsc_mifram_ref *ref)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	pci_get_mifram_ref(platform->pcie, ptr, ref);

	return 0;
}

#if IS_ENABLED(CONFIG_SCSC_MEMLOG)
static int platform_mif_get_mifram_ref_region2(struct scsc_mif_abs *interface, void *ptr, scsc_mifram_ref *ref)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "\n");

	if (!platform->mem_region2) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev, "Memory unmmaped\n");
		return -ENOMEM;
	}

	/* Check limits! */
	if (ptr >= (platform->mem_region2 + platform->mem_size_region2))
		return -ENOMEM;

	*ref = (scsc_mifram_ref)((uintptr_t)ptr - (uintptr_t)platform->mem_region2 + platform->mem_size);
	return 0;
}
#endif

static void *platform_mif_get_mifram_ptr(struct scsc_mif_abs *interface, scsc_mifram_ref ref)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	return pcie_get_mifram_ptr(platform->pcie, ref);
}

#if IS_ENABLED(CONFIG_SCSC_MEMLOG)
static void *platform_mif_get_mifram_ptr_region2(struct scsc_mif_abs *interface, scsc_mifram_ref ref)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "\n");

	if (!platform->mem_region2) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev, "Memory unmmaped\n");
		return NULL;
	}
	ref -= platform->mem_size;

	/* Check limits */
	if (ref >= 0 && ref < platform->mem_size_region2)
		return (void *)((uintptr_t)platform->mem_region2 + (uintptr_t)ref);
	else
		return NULL;
}
#endif

static void *platform_mif_get_mifram_phy_ptr(struct scsc_mif_abs *interface, scsc_mifram_ref ref)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	return pcie_get_mifram_phy_ptr(platform->pcie, ref);
}

static uintptr_t platform_mif_get_mif_pfn(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	return pci_get_mif_pfn(platform->pcie);
}

static struct device *platform_mif_get_mif_device(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "\n");

	return platform->dev;
}

static bool platform_mif_wlbt_property_read_bool(struct scsc_mif_abs *interface, const char *propname)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Get property: %s\n", propname);

	return of_property_read_bool(platform->np, propname);
}

static int platform_mif_wlbt_property_read_u8(struct scsc_mif_abs *interface,
					      const char *propname, u8 *out_value, size_t size)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Get property: %s\n", propname);

	if (of_property_read_u8_array(platform->np, propname, out_value, size)) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev, "Property doesn't exist\n");
		return -EINVAL;
	}
	return 0;
}

static int platform_mif_wlbt_property_read_u16(struct scsc_mif_abs *interface,
					       const char *propname, u16 *out_value, size_t size)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Get property: %s\n", propname, size);

	if (of_property_read_u16_array(platform->np, propname, out_value, size)) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev, "Property doesn't exist\n");
		return -EINVAL;
	}
	return 0;
}

static int platform_mif_wlbt_property_read_u32(struct scsc_mif_abs *interface,
					       const char *propname, u32 *out_value, size_t size)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Get property: %s\n", propname);

	if (of_property_read_u32_array(platform->np, propname, out_value, size)) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev, "Property doesn't exist\n");
		return -EINVAL;
	}
	return 0;
}

static int platform_mif_wlbt_property_read_string(struct scsc_mif_abs *interface,
						  const char *propname, char **out_value, size_t size)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	int ret;

	SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev, "Get property: %s\n", propname);


	ret = of_property_read_string_array(platform->np, propname, (const char **)out_value, size);
	if (ret <= 0) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev, "Property doesn't exist (ret=%d)\n", ret);
		return ret;
	}
	return ret;
}

static void platform_mif_irq_clear(void)
{
	/* Implement if required */
}

static void platform_mif_dump_register(struct scsc_mif_abs *interface)
{
}

inline void platform_int_debug(struct platform_mif *platform)
{
	int i;
	int irq;
	int ret;
	bool pending, active, masked;
	int irqs[] = { PLATFORM_MIF_MBOX, PLATFORM_MIF_WDOG };
	char *irqs_name[] = { "MBOX", "WDOG" };

	for (i = 0; i < (sizeof(irqs) / sizeof(int)); i++) {
		irq = platform->wlbt_irq[irqs[i]].irq_num;

		ret = irq_get_irqchip_state(irq, IRQCHIP_STATE_PENDING, &pending);
		ret |= irq_get_irqchip_state(irq, IRQCHIP_STATE_ACTIVE, &active);
		ret |= irq_get_irqchip_state(irq, IRQCHIP_STATE_MASKED, &masked);
		if (!ret)
			SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
					  "IRQCHIP_STATE %d(%s): pending %d, active %d, masked %d\n", irq, irqs_name[i],
					  pending, active, masked);
	}
	platform_mif_dump_register(&platform->interface);
}

static void platform_mif_cleanup(struct scsc_mif_abs *interface)
{
}

static void platform_mif_restart(struct scsc_mif_abs *interface)
{
}

#ifdef CONFIG_OF_RESERVED_MEM
static int __init platform_mif_wifibt_if_reserved_mem_setup(struct reserved_mem *remem)
{
	SCSC_TAG_DEBUG(PLAT_MIF, "memory reserved: mem_base=%#lx, mem_size=%zd\n", (unsigned long)remem->base,
		       (size_t)remem->size);

	sharedmem_base = remem->base;
	sharedmem_size = remem->size;
	return 0;
}
RESERVEDMEM_OF_DECLARE(wifibt_if, "exynos,wifibt_if", platform_mif_wifibt_if_reserved_mem_setup);
#endif

static void platform_mif_irqdump(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	pcie_s6165_irqdump(platform->pcie);
}

#ifdef CONFIG_SCSC_BB_PAEAN
int platform_mif_acpm_write_reg(struct scsc_mif_abs *interface, u8 reg, u8 value)
{
	int ret;
	const int wlbt_channel = 8;
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	mutex_lock(&platform->acpm_lock);
	ret = exynos_acpm_write_reg(platform->np, wlbt_channel, 0, reg, value);
	mutex_unlock(&platform->acpm_lock);

	return ret;
}
#endif

struct scsc_mif_abs *platform_mif_create(struct platform_device *pdev)
{
	struct scsc_mif_abs *platform_if;
	struct platform_mif *platform =
		(struct platform_mif *)devm_kzalloc(&pdev->dev, sizeof(struct platform_mif), GFP_KERNEL);
	struct pcie_mif *pcie;
#if IS_ENABLED(CONFIG_EXYNOS_HSI_IOMMU)
	struct device_node *np_pcie;
	struct platform_device *pdev_pcie;
	struct iommu_domain *iommu_domain_pcie = NULL;
	int vid;
#endif
	int err = 0;
	if (!platform)
		return NULL;

	/* TODO, this should be fixed and come from a mx instance!*/
	g_platform = platform;

	SCSC_TAG_INFO_DEV(PLAT_MIF, &pdev->dev, "Creating MIF platform device\n");

	platform_if = &platform->interface;

	/* initialise interface structure */
	platform_if->destroy = platform_mif_destroy;
	platform_if->get_uid = platform_mif_get_uid;
	platform_if->reset = platform_mif_reset;
	platform_if->map = platform_mif_map;
	platform_if->unmap = platform_mif_unmap;
	platform_if->irq_bit_set = platform_mif_irq_bit_set;
	platform_if->irq_get = platform_mif_irq_get;
	platform_if->irq_bit_mask_status_get = platform_mif_irq_bit_mask_status_get;
	platform_if->irq_bit_clear = platform_mif_irq_bit_clear;
	platform_if->irq_bit_mask = platform_mif_irq_bit_mask;
	platform_if->irq_bit_unmask = platform_mif_irq_bit_unmask;
	platform_if->remap_set = platform_mif_remap_set;
	platform_if->irq_reg_handler = platform_mif_irq_reg_handler;
	platform_if->irq_unreg_handler = platform_mif_irq_unreg_handler;
	platform_if->get_msi_range = platform_mif_get_msi_range;
	platform_if->get_pcie_link_state = platform_mif_get_pcie_link_state;
	platform_if->irq_reg_handler_wpan = platform_mif_irq_reg_handler_wpan;
	platform_if->irq_unreg_handler_wpan = platform_mif_irq_unreg_handler_wpan;
	platform_if->irq_reg_reset_request_handler = platform_mif_irq_reg_reset_request_handler;
	platform_if->irq_unreg_reset_request_handler = platform_mif_irq_unreg_reset_request_handler;
	platform_if->suspend_reg_handler = platform_mif_suspend_reg_handler;
	platform_if->suspend_unreg_handler = platform_mif_suspend_unreg_handler;
	platform_if->get_mifram_ptr = platform_mif_get_mifram_ptr;
	platform_if->get_mifram_ref = platform_mif_get_mifram_ref;
	platform_if->get_mifram_pfn = platform_mif_get_mif_pfn;
	platform_if->get_mifram_phy_ptr = platform_mif_get_mifram_phy_ptr;
	platform_if->get_mif_device = platform_mif_get_mif_device;
	platform_if->irq_clear = platform_mif_irq_clear;
	platform_if->mif_dump_registers = platform_mif_dump_register;
	platform_if->mif_read_register = NULL;
	platform_if->mif_cleanup = platform_mif_cleanup;
	platform_if->mif_restart = platform_mif_restart;
#ifdef CONFIG_SCSC_QOS
	platform_if->mif_pm_qos_add_request = platform_mif_pm_qos_add_request;
	platform_if->mif_pm_qos_update_request = platform_mif_pm_qos_update_request;
	platform_if->mif_pm_qos_remove_request = platform_mif_pm_qos_remove_request;
	platform_if->mif_set_affinity_cpu = platform_mif_set_affinity_cpu;
#endif
#if IS_ENABLED(CONFIG_SCSC_MEMLOG)
	platform_if->get_mifram_ptr_region2 = platform_mif_get_mifram_ptr_region2;
	platform_if->get_mifram_ref_region2 = platform_mif_get_mifram_ref_region2;
	platform_if->set_mem_region2 = platform_mif_set_mem_region2;
	platform_if->set_memlog_paddr = platform_mif_set_memlog_paddr;
	platform->paddr = 0;
#endif
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 4, 0))
	platform_if->recovery_disabled_reg = platform_recovery_disabled_reg;
	platform_if->recovery_disabled_unreg = platform_recovery_disabled_unreg;
#endif
	platform_if->get_ramrp_ptr = platform_get_ramrp_ptr;
	platform_if->get_ramrp_buff = platform_get_ramrp_buff;
	platform_if->get_mbox_pmu = platform_mif_get_mbox_pmu;
	platform_if->set_mbox_pmu = platform_mif_set_mbox_pmu;
	platform_if->get_mbox_pmu_pcie = platform_mif_get_mbox_pmu_pcie;
	platform_if->set_mbox_pmu_pcie = platform_mif_set_mbox_pmu_pcie;
	platform_if->get_mbox_pmu_error = platform_mif_get_mbox_pmu_error;
#if defined(CONFIG_SCSC_BB_REDWOOD)
	platform_if->set_l1ss_ctrl = platform_mif_set_l1ss_ctrl;
#endif
	platform_if->load_pmu_fw = platform_load_pmu_fw;
#if IS_ENABLED(CONFIG_SCSC_PMU_BOOTFLAGS)
	platform_if->load_pmu_fw_flags = platform_load_pmu_fw_flags;
#endif
	platform_if->irq_reg_pmu_handler = platform_mif_irq_reg_pmu_handler;
	platform_if->irq_reg_pmu_error_handler = platform_mif_irq_reg_pmu_error_handler;
	platform_if->irq_reg_pmu_pcie_handler = platform_mif_irq_reg_pmu_pcie_handler;
	platform->pmu_handler = platform_mif_irq_default_handler;
	platform->pmu_pcie_handler = platform_mif_irq_default_handler;
	platform->irq_dev_pmu = NULL;
	/* Reset ka_patch pointer & size */
	platform->ka_patch_fw = NULL;
	platform->ka_patch_len = 0;
	/* Update state */
	platform->pdev = pdev;
	platform->dev = &pdev->dev;

	platform->wlan_handler = platform_mif_irq_default_handler;
	platform->wpan_handler = platform_mif_irq_default_handler;
	platform->irq_dev = NULL;
	platform->reset_request_handler = platform_mif_irq_reset_request_default_handler;
	platform->irq_reset_request_dev = NULL;
	platform->suspend_handler = NULL;
	platform->resume_handler = NULL;
	platform->suspendresume_data = NULL;
	platform->pcie_recovery_notifier = platform_mif_default_notifier;

	platform->np = pdev->dev.of_node;
	platform_if->wlbt_property_read_bool = platform_mif_wlbt_property_read_bool;
	platform_if->wlbt_property_read_u8 = platform_mif_wlbt_property_read_u8;
	platform_if->wlbt_property_read_u16 = platform_mif_wlbt_property_read_u16;
	platform_if->wlbt_property_read_u32 = platform_mif_wlbt_property_read_u32;
	platform_if->wlbt_property_read_string = platform_mif_wlbt_property_read_string;
#if defined(CONFIG_SCSC_RUNTIMEPM)
	platform_if->set_fw_runtime_pm = platform_mif_set_fw_runtime_pm;
#endif

	platform_if->wlbt_irqdump = platform_mif_irqdump;
#ifdef CONFIG_SCSC_BB_PAEAN
	platform_if->acpm_write_reg = platform_mif_acpm_write_reg; //SPMI write
	mutex_init(&platform->acpm_lock);
#elif CONFIG_SCSC_BB_REDWOOD
	platform_if->control_suspend_gpio = platform_mif_control_suspend_gpio;
#endif
	platform_if->get_scan2mem_mode = platform_mif_get_scan2mem_mode;
	platform_if->set_scan2mem_mode = platform_mif_set_scan2mem_mode;
	platform_if->get_s2m_size_octets = platform_mif_get_s2m_size_octets;
	platform_if->get_mem_start = platform_mif_get_mem_start;
	platform->pm_nb.notifier_call = wlbt_rc_pm_notifier;
	platform_if->reg_pcie_recovery_notifier = platform_mif_reg_pcie_recovery_notifier;
	platform_if->unreg_pcie_recovery_notifier = platform_mif_unreg_pcie_recovery_notifier;
	platform_if->set_pcie_cb_panic = platform_mif_set_pcie_cb_panic;
	platform_if->set_link_fail_panic = platform_mif_set_link_fail_panic;
	register_pm_notifier(&platform->pm_nb);
#ifdef CONFIG_OF_RESERVED_MEM
	if (!sharedmem_base) {
		struct device_node *np;

		np = of_parse_phandle(platform->dev->of_node, "memory-region", 0);
		SCSC_TAG_DEBUG_DEV(PLAT_MIF, platform->dev,
				  "module build register sharedmem np %p\n", np);
		if (np && of_reserved_mem_lookup(np)) {
			platform->mem_start = of_reserved_mem_lookup(np)->base;
			platform->mem_size = of_reserved_mem_lookup(np)->size;
		}
	} else {
		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
				  "built-in register sharedmem\n");
		platform->mem_start = sharedmem_base;
		platform->mem_size = sharedmem_size;
	}
#else
	/* If CONFIG_OF_RESERVED_MEM is not defined, sharedmem values should be
	 * parsed from the scsc_wifibt binding
	 */
	if (of_property_read_u32(pdev->dev.of_node, "sharedmem-base", &sharedmem_base)) {
		err = -EINVAL;
		goto error_exit;
	}
	platform->mem_start = sharedmem_base;

	if (of_property_read_u32(pdev->dev.of_node, "sharedmem-size", &sharedmem_size)) {
		err = -EINVAL;
		goto error_exit;
	}
	platform->mem_size = sharedmem_size;
#endif

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "platform->mem_start 0x%x platform->mem_size 0x%x\n",
			  (u32)platform->mem_start, (u32)platform->mem_size);
	if (platform->mem_start == 0)
		SCSC_TAG_WARNING_DEV(PLAT_MIF, platform->dev, "platform->mem_start is 0");

	if (platform->mem_size == 0) {
		/* We return return if mem_size is 0 as it does not make any
		 * sense. This may be an indication of an incorrect platform
		 * device binding.
		 */
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev, "platform->mem_size is 0");
		err = -EINVAL;
		goto error_exit;
	}

	if (of_property_read_u32(platform->dev->of_node, "pci_ch_num", &platform->pcie_ch_num)) {
		err = -EINVAL;
		goto error_exit;
	}
	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev,
			"platform->pcie_ch_num : %d\n", platform->pcie_ch_num);
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 6, 0))
	platform->pmic_gpio = of_get_named_gpio(platform->dev->of_node, "wlbt,pmic_gpio", 0);
#else
	platform->pmic_gpio = of_get_gpio(platform->dev->of_node, 0);
	if (platform->pmic_gpio < 0) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev, "cannot get pmic_gpio\n");
	} else {
		if (devm_gpio_request_one(platform->dev, platform->pmic_gpio,
					GPIOF_OUT_INIT_LOW,
					dev_name(platform->dev))) {
			err = -EINVAL;
			goto error_exit;
		}
	}
#endif

#ifdef CONFIG_SCSC_BB_REDWOOD
	platform->reset_gpio = of_get_named_gpio(platform->dev->of_node, "wlbt,reset_gpio", 0);
	platform->suspend_gpio = of_get_named_gpio(platform->dev->of_node, "wlbt,suspend_gpio", 0);
#endif
	platform->gpio_num = of_get_named_gpio(platform->dev->of_node, "wlbt,wakeup_gpio", 0);
	platform->wakeup_irq = gpio_to_irq(of_get_named_gpio(platform->dev->of_node,
				"wlbt,wakeup_gpio", 0));

	if (platform->wakeup_irq <= 0) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev, "cannot get wakeup_gpio\n");
		err = -EINVAL;
		goto error_exit;
	}

#if !(defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955) || defined(CONFIG_SOC_S5E9965) || defined(CONFIG_SOC_S5E9975)) || defined(SCSC_SEP_VERSION)
	platform->clk_req_gpio = of_get_named_gpio(platform->dev->of_node,
				"wlbt,clk_gpio", 0);

	err = platform_mif_register_clk(platform);
	if (err) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev, "cannot set wlbt clk");
		goto error_exit;
	}

	platform_mif_set_wlbt_clk(platform);
#endif

#if defined(SCSC_SEP_VERSION)
	platform->pmic_regulator = devm_regulator_get(platform->dev, "vdd-wlbt");
	if(IS_ERR(platform->pmic_regulator)) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev, "cannot get pmic regulator\n");
		goto error_exit;
	}
	err = regulator_enable(platform->pmic_regulator);
	if (err) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, platform->dev, "cannot sub_pmic enable");
		goto error_exit;
	}
#endif

#ifdef CONFIG_SCSC_QOS
	platform_mif_qos_init(platform);
#endif
	/* Initialize spinlock */
	spin_lock_init(&platform->mif_spinlock);

	pcie_init();
	/* get the singleton instance of pcie */
	pcie = pcie_get_instance();
	if (!pcie) {
		SCSC_TAG_ERR_DEV(PLAT_MIF, &pdev->dev, "Getting PCIE instance\n");
		return NULL;
	}

	pcie_mif_link_init(pcie);
	pcie_set_mem_range(pcie, platform->mem_start, platform->mem_size);

	pcie_set_ch_num(pcie, platform->pcie_ch_num);

	platform->pcie = pcie;
	pcie_irq_reg_pmu_handler(pcie, platform_mif_pmu_isr, (void *)platform);
	pcie_irq_reg_pmu_pcie_handler(pcie, platform_mif_pmu_pcie_isr, (void *)platform);
	pcie_irq_reg_pmu_error_handler(pcie, platform_mif_pmu_error_isr, (void *)platform);
	pcie_irq_reg_wlan_handler(pcie, platform_mif_wlan_isr, (void *)platform);
	pcie_irq_reg_wpan_handler(pcie, platform_mif_wpan_isr, (void *)platform);
	pcie_reg_pcie_recovery_notifier(pcie, platform_mif_pcie_recovery_notifier);
	platform_mif_set_scan2mem_mode(platform_if, false);

#if IS_ENABLED(CONFIG_EXYNOS_HSI_IOMMU)
	if(of_property_read_u32(platform->dev->of_node, "vid",  &vid)) {
		SCSC_TAG_INFO_DEV(PLAT_MIF, &pdev->dev, "vid is not set, skip iommu setting\n");
	}else {
		np_pcie = of_parse_phandle(platform->dev->of_node, "sysmmu_pcie", 0);
		if (!np_pcie) {
			dev_err(&pdev->dev, "Failed to get pcie sysmmu device node\n");
			goto error_iommu;
		}

		pdev_pcie = of_find_device_by_node(np_pcie);
		if (!pdev_pcie) {
			dev_err(&pdev->dev, "Failed to get pcie sysmmu platform device\n");
			goto error_iommu;
		}

		iommu_domain_pcie = hsi_sysmmu_get_domain_for_dev(&pdev_pcie->dev, vid);
		if (!iommu_domain_pcie) {
			dev_err(&pdev->dev, "Failed to get iommu domain\n");
			goto error_iommu;
		}
error_iommu:
		if(!iommu_domain_pcie)
			iommu_domain_pcie = hsi_sysmmu_get_domain_for_port("PCIe0", vid);
		pcie_mif_set_iommu_dom(platform->pcie, iommu_domain_pcie);
	}
#endif

	if(of_property_read_u32(platform->dev->of_node, "hwid",  &hwid)) {
		SCSC_TAG_INFO_DEV(PLAT_MIF, &pdev->dev, "hwid is not set, skip dual hcf setting\n");
	}

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 4, 0))
	wake_lock_init(NULL, &(platform->wakehash_wakelock.ws), "wakehash_wakelock");
	wake_lock_init(NULL, &(platform->claim_wakelock.ws), "claim_wakelock");
#else
	wake_lock_init(&platform->wakehash_wakelock, WAKE_LOCK_SUSPEND, "wakehash_wakelock");
	wake_lock_init(&platform->claim_wakelock, WAKE_LOCK_SUSPEND, "claim_wakelock");
#endif
	spin_lock_init(&platform->link_spinlock);
	spin_lock_init(&platform->event_lock);
	spin_lock_init(&platform->cb_sync);
	init_completion(&platform->pcie_on);
	init_completion(&platform->kthread_parked);
	init_waitqueue_head(&platform->event_wait_queue);

	/* Initialize event ring buffer */
	event_ring_buffer_init(&event_queue);

	platform->t = kthread_run(platform_mif_pcie_control_fsm, platform, "pcie_control_fsm");
	if (IS_ERR(platform->t)) {
		err = PTR_ERR(platform->t);
		SCSC_TAG_ERR_DEV(PLAT_MIF, &pdev->dev, "%s: Failed to start pcie_control_fsm (%d)\n",
			__func__, err);
		goto error_exit;
	}

	return platform_if;

error_exit:
	devm_kfree(&pdev->dev, platform);
	return NULL;
}

void platform_mif_destroy_platform(struct platform_device *pdev, struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);
	wake_lock_destroy(&platform->wakehash_wakelock);
	wake_lock_destroy(&platform->claim_wakelock);
	unregister_pm_notifier(&platform->pm_nb);
	kthread_stop(platform->t);
	platform->t = NULL;

	devm_kfree(&pdev->dev, platform);

	pcie_deinit();
}

struct platform_device *platform_mif_get_platform_dev(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	BUG_ON(!interface || !platform);

	return platform->pdev;
}

static void platform_mif_set_is_parked(bool val)
{
	unsigned long flags;

	write_lock_irqsave(&is_parked_lock, flags);
	g_platform->kthread_is_parked = val;
	write_unlock_irqrestore(&is_parked_lock, flags);
}

static bool platform_mif_get_is_parked(void)
{
	bool ret;
	unsigned long flags;

	read_lock_irqsave(&is_parked_lock, flags);
	ret = g_platform->kthread_is_parked;
	read_unlock_irqrestore(&is_parked_lock, flags);
	return ret;
}

int wlbt_rc_pm_notifier(struct notifier_block *nb, unsigned long mode, void *_unused)
{
	struct platform_mif *platform = container_of(nb, struct platform_mif, pm_nb);

	switch (mode) {
	case PM_SUSPEND_PREPARE:
		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "kthread_park\n");
		platform_mif_set_is_parked(true);
		kthread_park(platform->t);
		break;
	case PM_POST_SUSPEND:
		kthread_unpark(platform->t);
		platform_mif_set_is_parked(false);
		complete(&g_platform->kthread_parked);
		SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "kthread_unpark\n");
		break;
	default:
		break;
	}

	return NOTIFY_OK;
}

int platform_mif_suspend(struct scsc_mif_abs *interface)
{
	int r = 0;
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	if (platform->suspend_handler)
		r = platform->suspend_handler(interface, platform->suspendresume_data);

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "suspending platform driver\n");

	return r;
}

void platform_mif_resume(struct scsc_mif_abs *interface)
{
	struct platform_mif *platform = platform_mif_from_mif_abs(interface);

	if (platform->resume_handler)
		platform->resume_handler(&platform->interface, platform->suspendresume_data);

	SCSC_TAG_INFO_DEV(PLAT_MIF, platform->dev, "resuming platform driver\n");
}

void scsc_pcie_register_print(void (*print_bitmap)(void))
{
	scsc_pcie_print_bitmap = print_bitmap;
}
EXPORT_SYMBOL(scsc_pcie_register_print);

int scsc_pcie_claim(void)
{
	int complete = 0;
	int err = 0;
	unsigned long flags;

	spin_lock_irqsave(&g_platform->cb_sync, flags);
	if (g_platform->off_req == false && get_pcie_link_state(g_platform->pcie) == PCIE_LINK_STATE_ON) {
		err = platform_mif_send_event_to_fsm(g_platform, PCIE_EVT_CLAIM);
	} else {
		complete = 1;
		err = platform_mif_send_event_to_fsm_wait_completion(g_platform, PCIE_EVT_CLAIM);
	}
	spin_unlock_irqrestore(&g_platform->cb_sync, flags);
	if (err)
		return err;
	return complete;
}
EXPORT_SYMBOL(scsc_pcie_claim);

void scsc_pcie_release(void)
{
	platform_mif_send_event_to_fsm(g_platform, PCIE_EVT_RELEASE);
}
EXPORT_SYMBOL(scsc_pcie_release);

bool scsc_pcie_link_state_error(void)
{
	struct pcie_mif *pcie = pcie_get_instance();
	return (get_pcie_link_state(pcie) == PCIE_LINK_STATE_ERROR) ? true : false;
}
EXPORT_SYMBOL(scsc_pcie_link_state_error);

bool scsc_pcie_link_state_on(void)
{
		struct pcie_mif *pcie = pcie_get_instance();
			return (get_pcie_link_state(pcie) == PCIE_LINK_STATE_ON) ? true : false;
}
EXPORT_SYMBOL(scsc_pcie_link_state_on);

bool scsc_pcie_shutdown(void)
{
		struct pcie_mif *pcie = pcie_get_instance();
		return (pcie_get_shutdown_flag(pcie)) ? true : false;
}
EXPORT_SYMBOL(scsc_pcie_shutdown);

struct device *scsc_pcie_get_dev(void)
{
	return pcie_mif_get_pcie_dev(g_platform->pcie);
}
EXPORT_SYMBOL(scsc_pcie_get_dev);

/*
	FUNCTION NAME : scsc_pcie_is_parked

	DESCRIPTION
	This function is used to check if AP is suspended and kthread for PCIe link is parked
	under the premise that the state of PCIe link is not 'ON'.
	If so, the host should try to change AP's status from SUSPEND to RESUME once.
	If this attempt fails, the host notifies the user of this function
	by returning 'false' that AP is suspended and kthread for PCIe link is parked.
*/
bool scsc_pcie_is_parked(void)
{
	bool ret = false;
	if (platform_mif_get_is_parked() && !scsc_pcie_link_state_on()) {
		wake_lock(&g_platform->claim_wakelock);
		reinit_completion(&g_platform->kthread_parked);
		SCSC_TAG_ERR_DEV(PLAT_MIF, g_platform->dev, "Wake lock for claiming PCIe link\n");
		if(!wait_for_completion_timeout(&g_platform->kthread_parked, 3*HZ)) {
			SCSC_TAG_ERR_DEV(PLAT_MIF, g_platform->dev, "wait for complete timeout\n");
			ret = true;
		}
		wake_unlock(&g_platform->claim_wakelock);
	}
	return ret;
}
EXPORT_SYMBOL(scsc_pcie_is_parked);

#if IS_ENABLED(CONFIG_EXYNOS_HSI_IOMMU)
struct iommu_domain *scsc_pcie_get_iommu_dom(void)
{
	return pcie_mif_get_iommu_dom(g_platform->pcie);
}
EXPORT_SYMBOL(scsc_pcie_get_iommu_dom);
#endif

void scsc_pcie_tlb_invalidate_all(void)
{
	pcie_mif_tlb_invalidate_all(g_platform->pcie);
}
EXPORT_SYMBOL(scsc_pcie_tlb_invalidate_all);

#if defined(CONFIG_WLBT_DUAL_HCF)
int slsi_wlbt_hwid(void)
{
	return hwid;
}
EXPORT_SYMBOL(slsi_wlbt_hwid);
#endif

void scsc_pcie_register_shutdown_cb(void (*shutdown_cb)(void))
{
	pcie_mif_register_shutdown_cb(g_platform->pcie, shutdown_cb);
}
EXPORT_SYMBOL(scsc_pcie_register_shutdown_cb);

void scsc_pcie_unregister_shutdown_cb(void)
{
	pcie_mif_unregister_shutdown_cb(g_platform->pcie);
}
EXPORT_SYMBOL(scsc_pcie_unregister_shutdown_cb);

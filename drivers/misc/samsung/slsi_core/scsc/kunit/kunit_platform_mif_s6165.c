#include <kunit/test.h>

#define devm_ioremap_resource(def, res)		((void *)0)
#define of_property_read_u32(DEV, PROPERTY, VALUE)		kunit_of_property_read_u32(VALUE)
#define of_property_count_u32_elems(DEV, PROPERTY)		kunit_of_property_count_u32_elems(PROPERTY)
#define of_property_read_u32_array(DEV, PROPERTY, QOS, LEN)	kunit_of_property_read_u32_array(PROPERTY, QOS, LEN)
#define platform_get_resource(DEV, OFFSET, OFFSET2)	kunit_platform_get_resource(OFFSET, OFFSET2)
#define syscon_regmap_lookup_by_phandle(args...)	((void *)1)
#define devm_kzalloc(DEV, SIZE, OPTION)		kunit_kzalloc(gtest, SIZE, OPTION)
#define devm_kfree(DEV, PTR)			((void *)0)
#define devm_request_irq(args...)		((void *)1)
#define devm_free_irq(args...)			((void *)0)
#define writel(args...)				((void *)0)
#define readl(args...)				(0)
#define regmap_read(args...)			((void *)0)
#define regmap_write(args...)			((void *)0)
#define regmap_update_bits(args...)		(0)
#define irq_get_irqchip_state(args...)		(0)
#define disable_irq_nosync(args...)		((void *)0)
#define wait_for_completion_timeout(args...)	(0)
#define vmalloc_to_pfn(args...)			((void *)0)
#define NUM_QOS_ELEMENT				12
#define of_get_named_gpio(args...) ((void*)0)
#define register_pm_notifier(args...) ((void*)0)
#define unregister_pm_notifier(args...) ((void*)0)
#define kthread_run(args...) (0)
#define gpio_set_value(args...) (0)
#define udelay(args...) (0)
#define msleep(args...) (0)
#define pcie_irq_bit_set(args...) (0)
#define pcie_irq_bit_clear(args...) (0)
#define pcie_irq_bit_mask(args...) (0)
#define pcie_irq_bit_unmask(args...) (0)
#define pcie_remap_set(args...) (0)
#define pcie_get_msi_range(args...) (0)
#define pcie_get_ramrp_ptr(args...) (0)
#define pcie_get_ramrp_buff(args...) (0)
#define pcie_get_mbox_pmu(args...) (0)
#define pcie_set_mbox_pmu(args...) (0)
#define pcie_get_mbox_pmu_pcie(args...) (0)
#define pcie_set_mbox_pmu_pcie(args...) (0)
#define pcie_get_mbox_pmu_error(args...) (0)
#define pcie_load_pmu_fw(args...) (0)
#define pcie_load_pmu_fw_flags(args...) (0)
#define pci_get_mifram_ref(args...) (0)
#define pcie_get_mifram_ptr(args...) (0)
#define pcie_get_mifram_phy_ptr(args...) (0)
#define pci_get_mif_pfn(args...) (0)
#define pcie_s6165_irqdump(args...) (0)
#define kthread_stop(args...) (0)
#define kfifo_free(args...) (0)
#define pcie_deinit(args...) (0)
#define BUG_ON(args...) (0)
#define gpio_to_irq(gpio)	(kunit_gpio_to_irq(gpio))
#define gpio_get_value(args...) (0)
#define hsi_sysmmu_get_domain_for_port(args...) (0)
#define exynos_pm_qos_update_request(args...) (0)
#define exynos_pm_qos_remove_request(args...) (0)
#define cal_dfs_get_lv_num(args...) (0)
#define cal_dfs_get_rate_asv_table(args...) (0)
#define initialize_spinlock(args...) (0)

int kunit_irq;
void set_kunit_irq(int irq)
{
	kunit_irq = irq;
}

int kunit_gpio_to_irq(unsigned int gpio)
{
	return kunit_irq;
}

struct mock_info{
	int product_id;
	int revision;
};

struct mock_info exynos_soc_info = {100, 1000};

static struct kunit *gtest;
void set_test_in_platform_mif(struct kunit *test)
{
	gtest = test;
}

u32 ptr_property;
void set_property(u32 value)
{
	ptr_property = value;
}

int kunit_of_property_read_u32(u32 *value)
{
	*value = ptr_property;

	return 0;
}

int kunit_of_property_count_u32_elems(char *property)
{
	if (!strcmp("qos_table", property))
		return NUM_QOS_ELEMENT;

	return 0;
}

int kunit_of_property_read_u32_array(char *property, unsigned int *qos, int len)
{
	int i;

	if (!strcmp("qos_table", property))
	{
		for (i = 0; i <	len; i++)
			*qos++ = 1000 + i;
	}
	return 0;
}

struct resource *kunit_platform_get_resource(unsigned offset, unsigned offset2)
{
	struct resource *rsc;

	rsc = (struct resource *)kunit_kzalloc(gtest, sizeof(struct resource), GFP_KERNEL);

	if (offset == IORESOURCE_IRQ) {
		if (offset2 == 0)
			rsc->name = "MBOX_WLAN";
		else if (offset2 == 1)
			rsc->name = "MBOX_WPAN";
		else if (offset2 == 2)
			rsc->name = "ALIVE";
		else if (offset2 == 3)
			rsc->name = "WDOG";
		else if (offset2 == 4)
			rsc->name = "CFG_REQ";
	} else {
		;
	}
	return rsc;

}

static void platform_mif_control_suspend_gpio(struct scsc_mif_abs *interface, u8 value);
void (*fp_platform_mif_control_suspend_gpio)(struct scsc_mif_abs *interface, u8 value) = &platform_mif_control_suspend_gpio;

#if defined(CONFIG_SCSC_RUNTIMEPM)
static int platform_mif_set_fw_runtime_pm(struct scsc_mif_abs *interface, int runtime_pm);
int (*fp_platform_mif_set_fw_runtime_pm)(struct scsc_mif_abs *interface, int runtime_pm) = &platform_mif_set_fw_runtime_pm;
#endif

static void platform_mif_link_change(void);
void (*fp_platform_mif_link_change)(void) = &platform_mif_link_change;

// static inline int platform_mif_update_users(enum pcie_event_type event, struct platform_mif *platform);

// static void platform_mif_pcie_control_fsm_prepare_fw(struct platform_mif *platform);

// static int platform_mif_pcie_control_fsm(void *data);

// static int __platform_mif_send_event_to_fsm(struct platform_mif *platform, int event, bool comp);

// static int platform_mif_send_event_to_fsm(struct platform_mif *platform, enum pcie_event_type event);

static int platform_mif_send_event_to_fsm_wait_completion(struct platform_mif *platform, enum pcie_event_type event);
int (*fp_platform_mif_send_event_to_fsm_wait_completion)(struct platform_mif *platform, enum pcie_event_type event) = &platform_mif_send_event_to_fsm_wait_completion;

// #if !(defined(CONFIG_SOC_S5E9945) || defined(CONFIG_SOC_S5E9955) || defined(CONFIG_SOC_S5E9965)) || defined(SCSC_SEP_VERSION)
// static int platform_mif_set_wlbt_clk(struct platform_mif *platform);
// #endif

// static void platform_mif_unregister_wakeup_irq(struct platform_mif *platform);

// static int platform_mif_register_wakeup_irq(struct platform_mif *platform);

#ifdef CONFIG_SCSC_QOS
static int platform_mif_set_affinity_cpu(struct scsc_mif_abs *interface, u8 msi, u8 cpu);
int (*fp_platform_mif_set_affinity_cpu)(struct scsc_mif_abs *interface, u8 msi, u8 cpu) = &platform_mif_set_affinity_cpu;

static void platform_mif_verify_qos_table(struct platform_mif *platform);
static int platform_mif_qos_init(struct platform_mif *platform);

static int platform_mif_pm_qos_add_request(struct scsc_mif_abs *interface, struct scsc_mifqos_request *qos_req, enum scsc_qos_config config);
int (*fp_platform_mif_pm_qos_add_request)(struct scsc_mif_abs *interface, struct scsc_mifqos_request *qos_req, enum scsc_qos_config config) = &platform_mif_pm_qos_add_request;

static int platform_mif_pm_qos_update_request(struct scsc_mif_abs *interface, struct scsc_mifqos_request *qos_req, enum scsc_qos_config config);
int (*fp_platform_mif_pm_qos_update_request)(struct scsc_mif_abs *interface, struct scsc_mifqos_request *qos_req, enum scsc_qos_config config) = &platform_mif_pm_qos_update_request;

static int platform_mif_pm_qos_remove_request(struct scsc_mif_abs *interface, struct scsc_mifqos_request *qos_req);
int (*fp_platform_mif_pm_qos_remove_request)(struct scsc_mif_abs *interface, struct scsc_mifqos_request *qos_req) = &platform_mif_pm_qos_remove_request;
#endif

// #if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 4, 0))
static void platform_recovery_disabled_reg(struct scsc_mif_abs *, bool (*)(void));
void (*fp_platform_recovery_disabled_reg)(struct scsc_mif_abs *interface, bool (*handler)(void)) = &platform_recovery_disabled_reg;

static void platform_recovery_disabled_unreg(struct scsc_mif_abs *);
void (*fp_platform_recovery_disabled_unreg)(struct scsc_mif_abs *interface) = &platform_recovery_disabled_unreg;

static void platform_mif_irq_default_handler(int irq, void *data);
void (*fp_platform_mif_irq_default_handler)(int irq, void *data) = &platform_mif_irq_default_handler;

static void platform_mif_irq_reset_request_default_handler(int irq, void *data);
void (*fp_platform_mif_irq_reset_request_default_handler)(int irq, void *data) = &platform_mif_irq_reset_request_default_handler;
// #endif

static void platform_mif_wlan_isr(int irq, void *data);
void (*fp_platform_mif_wlan_isr)(int irq, void *data) = &platform_mif_wlan_isr;

static void platform_mif_wpan_isr(int irq, void *data);
void (*fp_platform_mif_wpan_isr)(int irq, void *data) = &platform_mif_wpan_isr;

static void platform_mif_pmu_isr(int irq, void *data);
void (*fp_platform_mif_pmu_isr)(int irq, void *data) = &platform_mif_pmu_isr;

static void platform_mif_pmu_pcie_isr(int irq, void *data);
void (*fp_platform_mif_pmu_pcie_isr)(int irq, void *data) = &platform_mif_pmu_pcie_isr;

static void platform_mif_pmu_error_isr(int irq, void *data);
void (*fp_platform_mif_pmu_error_isr)(int irq, void *data) = &platform_mif_pmu_error_isr;

static void platform_mif_default_notifier(void);
void (*fp_platform_mif_default_notifier)(void) = &platform_mif_default_notifier;

static void platform_mif_pcie_recovery_notifier(void);
void (*fp_platform_mif_pcie_recovery_notifier)(void) = &platform_mif_pcie_recovery_notifier;

// #if IS_ENABLED(CONFIG_SCSC_MEMLOG)
// static void platform_mif_set_memlog_baaw(struct platform_mif *platform, dma_addr_t paddr);
// #endif

static void platform_mif_destroy(struct scsc_mif_abs *interface);
void (*fp_platform_mif_destroy)(struct scsc_mif_abs *interface) = &platform_mif_destroy;

static char *platform_mif_get_uid(struct scsc_mif_abs *interface);
char *(*fp_platform_mif_get_uid)(struct scsc_mif_abs *interface) = &platform_mif_get_uid;

// #if IS_ENABLED(CONFIG_SCSC_MEMLOG)
// static int platform_mif_set_mem_region2(struct scsc_mif_abs *interface, void __iomem *_mem_region2,
// 					size_t _mem_size_region2);

// static void platform_mif_set_memlog_paddr(struct scsc_mif_abs *interface, dma_addr_t paddr);
// #endif

static bool platform_mif_get_scan2mem_mode(struct scsc_mif_abs *interface);
bool (*fp_platform_mif_get_scan2mem_mode)(struct scsc_mif_abs *interface) = &platform_mif_get_scan2mem_mode;
static void platform_mif_set_scan2mem_mode(struct scsc_mif_abs *interface, bool enable);
void (*fp_platform_mif_set_scan2mem_mode)(struct scsc_mif_abs *interface, bool enable) = &platform_mif_set_scan2mem_mode;
static u32 platform_mif_get_s2m_size_octets(struct scsc_mif_abs *interface);
u32 (*fp_platform_mif_get_s2m_size_octets)(struct scsc_mif_abs *interface) = &platform_mif_get_s2m_size_octets;
static unsigned long platform_mif_get_mem_start(struct scsc_mif_abs *interface);
unsigned long (*fp_platform_mif_get_mem_start)(struct scsc_mif_abs *interface)= &platform_mif_get_mem_start;

static int platform_mif_reset(struct scsc_mif_abs *, bool);
int (*fp_platform_mif_reset)(struct scsc_mif_abs *interface, bool reset) = &platform_mif_reset;

static void *platform_mif_map(struct scsc_mif_abs *interface, size_t *allocated);
void *(*fp_platform_mif_map)(struct scsc_mif_abs *interface, size_t *allocated) = &platform_mif_map;

static void platform_mif_unmap(struct scsc_mif_abs *interface, void *mem);
void (*fp_platform_mif_unmap)(struct scsc_mif_abs *interface, void *mem) = &platform_mif_unmap;

static u32 platform_mif_irq_bit_mask_status_get(struct scsc_mif_abs *interface, enum scsc_mif_abs_target target);
u32 (*fp_platform_mif_irq_bit_mask_status_get)(struct scsc_mif_abs *interface, enum scsc_mif_abs_target target) = &platform_mif_irq_bit_mask_status_get;

static u32 platform_mif_irq_get(struct scsc_mif_abs *interface, enum scsc_mif_abs_target target);
u32 (*fp_platform_mif_irq_get)(struct scsc_mif_abs *interface, enum scsc_mif_abs_target target) = &platform_mif_irq_get;

static void platform_mif_irq_bit_set(struct scsc_mif_abs *interface, int bit_num, enum scsc_mif_abs_target target);
void (*fp_platform_mif_irq_bit_set)(struct scsc_mif_abs *interface, int bit_num, enum scsc_mif_abs_target target) = &platform_mif_irq_bit_set;

static void platform_mif_irq_bit_clear(struct scsc_mif_abs *interface, int bit_num, enum scsc_mif_abs_target target);
void (*fp_platform_mif_irq_bit_clear)(struct scsc_mif_abs *interface, int bit_num, enum scsc_mif_abs_target target) = &platform_mif_irq_bit_clear;

static void platform_mif_irq_bit_mask(struct scsc_mif_abs *interface, int bit_num, enum scsc_mif_abs_target target);
void (*fp_platform_mif_irq_bit_mask)(struct scsc_mif_abs *interface, int bit_num, enum scsc_mif_abs_target target) = &platform_mif_irq_bit_mask;

static void platform_mif_irq_bit_unmask(struct scsc_mif_abs *interface, int bit_num, enum scsc_mif_abs_target target);
void (*fp_platform_mif_irq_bit_unmask)(struct scsc_mif_abs *interface, int bit_num, enum scsc_mif_abs_target target) = &platform_mif_irq_bit_unmask;

static void platform_mif_remap_set(struct scsc_mif_abs *interface, uintptr_t remap_addr, enum scsc_mif_abs_target target);
void (*fp_platform_mif_remap_set)(struct scsc_mif_abs *interface, uintptr_t remap_addr, enum scsc_mif_abs_target target) = &platform_mif_remap_set;

static void platform_mif_irq_reg_handler(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data), void *dev);
void (*fp_platform_mif_irq_reg_handler)(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data), void *dev) = &platform_mif_irq_reg_handler;

static void platform_mif_irq_unreg_handler(struct scsc_mif_abs *interface);
void (*fp_platform_mif_irq_unreg_handler)(struct scsc_mif_abs *interface) = &platform_mif_irq_unreg_handler;

// static void platform_mif_get_msi_range(struct scsc_mif_abs *interface, u8 *start, u8 *end,
// 				       enum scsc_mif_abs_target target);
// static int platform_mif_get_pcie_link_state(struct scsc_mif_abs *interface);

static void platform_mif_irq_reg_handler_wpan(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data), void *dev);
void (*fp_platform_mif_irq_reg_handler_wpan)(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data), void *dev) = &platform_mif_irq_reg_handler_wpan;

static void platform_mif_irq_unreg_handler_wpan(struct scsc_mif_abs *interface);
void (*fp_platform_mif_irq_unreg_handler_wpan)(struct scsc_mif_abs *interface) = &platform_mif_irq_unreg_handler_wpan;

static void platform_mif_irq_reg_reset_request_handler(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data), void *dev);
void (*fp_platform_mif_irq_reg_reset_request_handler)(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data), void *dev) = &platform_mif_irq_reg_reset_request_handler;

static void platform_mif_irq_unreg_reset_request_handler(struct scsc_mif_abs *interface);
void (*fp_platform_mif_irq_unreg_reset_request_handler)(struct scsc_mif_abs *interface) = &platform_mif_irq_unreg_reset_request_handler;

static void platform_mif_suspend_reg_handler(struct scsc_mif_abs *interface,
		int (*suspend)(struct scsc_mif_abs *abs, void *data),
		void (*resume)(struct scsc_mif_abs *abs, void *data),
		void *data);

void (*fp_platform_mif_suspend_reg_handler)(struct scsc_mif_abs *interface,
		int (*suspend)(struct scsc_mif_abs *abs, void *data),
		void (*resume)(struct scsc_mif_abs *abs, void *data),
		void *data) = &platform_mif_suspend_reg_handler;

static void platform_mif_suspend_unreg_handler(struct scsc_mif_abs *interface);
void (*fp_platform_mif_suspend_unreg_handler)(struct scsc_mif_abs *interface) = &platform_mif_suspend_unreg_handler;

// static __iomem void *platform_get_ramrp_ptr(struct scsc_mif_abs *interface);
// static int platform_get_ramrp_buff(struct scsc_mif_abs *interface, void** buff, int count, u64 offset);

static int platform_mif_get_mbox_pmu(struct scsc_mif_abs *interface);
int (*fp_platform_mif_get_mbox_pmu)(struct scsc_mif_abs *interface) = &platform_mif_get_mbox_pmu;

static int platform_mif_set_mbox_pmu(struct scsc_mif_abs *interface, u32 val);
int (*fp_platform_mif_set_mbox_pmu)(struct scsc_mif_abs *interface, u32 val) = &platform_mif_set_mbox_pmu;

// static int platform_mif_get_mbox_pmu_pcie(struct scsc_mif_abs *interface);
// static int platform_mif_set_mbox_pmu_pcie(struct scsc_mif_abs *interface, u32 val);
// static int platform_mif_get_mbox_pmu_error(struct scsc_mif_abs *interface);

static int platform_load_pmu_fw(struct scsc_mif_abs *interface, u32 *ka_patch, size_t ka_patch_len);
int (*fp_platform_load_pmu_fw)(struct scsc_mif_abs *interface, u32 *ka_patch, size_t ka_patch_len) = &platform_load_pmu_fw;

// #if IS_ENABLED(CONFIG_SCSC_PMU_BOOTFLAGS)
// static int platform_load_pmu_fw_flags(struct scsc_mif_abs *interface, u32 *ka_patch, size_t ka_patch_len, u32 flags);
// #endif

static void platform_mif_irq_reg_pmu_handler(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data), void *dev);
void (*fp_platform_mif_irq_reg_pmu_handler)(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data), void *dev) = &platform_mif_irq_reg_pmu_handler;

static void platform_mif_irq_reg_pmu_error_handler(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data),
					     void *dev);

static void platform_mif_irq_reg_pmu_pcie_handler(struct scsc_mif_abs *interface, void (*handler)(int irq, void *data),
					     void *dev);

static void platform_mif_reg_pcie_recovery_notifier(struct scsc_mif_abs *interface, void (*notifier)(void));
static void platform_mif_unreg_pcie_recovery_notifier(struct scsc_mif_abs *interface);

static int platform_mif_get_mifram_ref(struct scsc_mif_abs *interface, void *ptr, scsc_mifram_ref *ref);
int (*fp_platform_mif_get_mifram_ref)(struct scsc_mif_abs *interface, void *ptr, scsc_mifram_ref *ref) = &platform_mif_get_mifram_ref;

// #if IS_ENABLED(CONFIG_SCSC_MEMLOG)
// static int platform_mif_get_mifram_ref_region2(struct scsc_mif_abs *interface, void *ptr, scsc_mifram_ref *ref);
// #endif

static void *platform_mif_get_mifram_ptr(struct scsc_mif_abs *interface, scsc_mifram_ref ref);
void *(*fp_platform_mif_get_mifram_ptr)(struct scsc_mif_abs *interface, scsc_mifram_ref ref) = &platform_mif_get_mifram_ptr;

// #if IS_ENABLED(CONFIG_SCSC_MEMLOG)
// static void *platform_mif_get_mifram_ptr_region2(struct scsc_mif_abs *interface, scsc_mifram_ref ref);
// #endif

static void *platform_mif_get_mifram_phy_ptr(struct scsc_mif_abs *interface, scsc_mifram_ref ref);
void *(*fp_platform_mif_get_mifram_phy_ptr)(struct scsc_mif_abs *interface, scsc_mifram_ref ref) = &platform_mif_get_mifram_phy_ptr;

static uintptr_t platform_mif_get_mif_pfn(struct scsc_mif_abs *interface);
uintptr_t (*fp_platform_mif_get_mif_pfn)(struct scsc_mif_abs *interface) = &platform_mif_get_mif_pfn;

static struct device *platform_mif_get_mif_device(struct scsc_mif_abs *interface);
struct device *(*fp_platform_mif_get_mif_device)(struct scsc_mif_abs *interface) = &platform_mif_get_mif_device;

static bool platform_mif_wlbt_property_read_bool(struct scsc_mif_abs *interface, const char *propname);
bool (*fp_platform_mif_wlbt_property_read_bool)(struct scsc_mif_abs *interface, const char *propname) = &platform_mif_wlbt_property_read_bool;

static int platform_mif_wlbt_property_read_u8(struct scsc_mif_abs *interface,
                                              const char *propname, u8 *out_value, size_t size);
int (*fp_platform_mif_wlbt_property_read_u8)(struct scsc_mif_abs *interface,
                                              const char *propname, u8 *out_value, size_t size) = &platform_mif_wlbt_property_read_u8;

static int platform_mif_wlbt_property_read_u16(struct scsc_mif_abs *interface,
                                              const char *propname, u16 *out_value, size_t size);
int (*fp_platform_mif_wlbt_property_read_u16)(struct scsc_mif_abs *interface,
                                              const char *propname, u16 *out_value, size_t size) = &platform_mif_wlbt_property_read_u16;

static int platform_mif_wlbt_property_read_u32(struct scsc_mif_abs *interface,
                                              const char *propname, u32 *out_value, size_t size);
int (*fp_platform_mif_wlbt_property_read_u32)(struct scsc_mif_abs *interface, 
                                              const char *propname, u32 *out_value, size_t size) = &platform_mif_wlbt_property_read_u32;

static int platform_mif_wlbt_property_read_string(struct scsc_mif_abs *interface,
                                              const char *propname, char **out_value, size_t size);
int (*fp_platform_mif_wlbt_property_read_string)(struct scsc_mif_abs *interface,
                                              const char *propname, char **out_value, size_t size) = &platform_mif_wlbt_property_read_string;

static void platform_mif_irq_clear(void);
void (*fp_platform_mif_irq_clear)(void) = &platform_mif_irq_clear;

static void platform_mif_cleanup(struct scsc_mif_abs *interface);
void (*fp_platform_mif_cleanup)(struct scsc_mif_abs *interface) = &platform_mif_cleanup;

static void platform_mif_restart(struct scsc_mif_abs *interface);
void (*fp_platform_mif_restart)(struct scsc_mif_abs *interface) = &platform_mif_restart;

// static void platform_mif_irqdump(struct scsc_mif_abs *interface);
// static void platform_mif_set_is_parked(bool val);
// static bool platform_mif_get_is_parked(void);

static bool init_done;
void kunit_set_init_done(bool done)
{
	init_done = done;
}

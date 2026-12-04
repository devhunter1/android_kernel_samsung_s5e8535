#ifndef __ESCA_DRV_H__
#define __ESCA_DRV_H__

#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/firmware.h>
#include <linux/notifier.h>
#include <linux/panic_notifier.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/platform_device.h>
#include <linux/debugfs.h>
#include <linux/interrupt.h>
#include <linux/slab.h>
#include <linux/reset/exynos/exynos-reset.h>
#include <soc/samsung/exynos/debug-snapshot.h>
#include <soc/samsung/exynos/exynos-soc.h>
#include <linux/sched/clock.h>
#include <linux/module.h>
#include <linux/math.h>
#include <linux/delay.h>
#include <linux/list.h>
#include <linux/wait.h>
#include <linux/workqueue.h>
#include <linux/kdebug.h>
#include <soc/samsung/exynos-pmu-if.h>

#include <dt-bindings/soc/samsung/esca.h>
#include <dt-bindings/soc/samsung/esca-ipc.h>
#if IS_ENABLED(CONFIG_SOC_S5E9965)
#include "fw_header/framework_v3.h"
#include "esca_ipc_v3.h"
#else
#include "fw_header/framework.h"
#include "esca_ipc.h"
#endif
#include "esca_dbg.h"
#include "esca_plg.h"

struct esca_info {
	struct device *dev;
	void __iomem *sram_base;
	void __iomem *timer_base;
	struct esca_ipc_info ipc;
	struct esca_debug_info dbg;
	u32 initdata_base;
	struct esca_framework *initdata;
	u32 layer;
	u32 num_cores;
	u32 sec_size;
	u32 nsec_size;
};

struct esca_ap_magic {
	char msg[32];
	u32 value;
};

#if IS_ENABLED(CONFIG_EXYNOS_ESCA)
extern int esca_send_data(struct device_node *node, unsigned int check_id,
			struct ipc_config *config);
#else
static inline int esca_send_data(struct device_node *node, unsigned int check_id,
				struct ipc_config *config)
{
	return -1;
}
#endif

static inline void *memcpy_align_4(void *dest, const void *src, unsigned int n)
{
	unsigned int *dp = dest;
	const unsigned int *sp = src;
	int i;

	if ((n % 4))
		BUG();

	n = n >> 2;

	for (i = 0; i < n; i++)
		*dp++ = *sp++;

	return dest;
}

extern struct esca_info* get_exynos_esca(u32 layer);
extern void exynos_esca_reboot(void);

/* ESCA gptimer(RTC) related */
static inline u32 exynos_get_gptimer_cur_tick(void)
{
	u32 esca_timer_layer = get_esca_timer_layer();
	struct esca_info *exynos_esca = get_exynos_esca(esca_timer_layer);

	return __raw_readl(exynos_esca->timer_base);
}

#define ESCA_FW_GET_HDIST(a, b)		__sw_hweight32((a) ^ (b))
#define ESCA_FW_ERR_ALLOWED		2

static inline bool is_err_esca_fw_ptr(struct esca_info *esca, u32 addr)
{
	return addr == 0 || (addr < esca->sec_size) || (addr > esca->sec_size + esca->nsec_size);
}

static inline void esca_handle_timeout(void)
{
	dump_stack();
	mdelay(1000);
	dbg_snapshot_expire_watchdog_with_msg("ESCA IPC TIMEOUT");
}

//Check if the copy operation has succeeded three times consecutively within the retry count
#define ESCA_FW_MEMCPY(p_dst, p_src)			\
{							\
	u32 hit = 0, retry = 10, cnt;		\
	preempt_disable();				\
	*(p_dst) = *(p_src);				\
							\
	for (cnt = 0; cnt < retry; cnt++) {		\
		if (*(p_dst) == *(p_src)) {		\
			hit++;			\
			if (hit >= 3)		\
				break;			\
		} else {				\
			*(p_dst) = *(p_src);		\
			hit = 0;			\
		}					\
	}						\
	preempt_enable();				\
							\
	if (cnt == retry)				\
		esca_handle_timeout();			\
}

#define ESCA_FW_MEMSET(p_dst, val)			\
{							\
	u32 hit = 0, retry = 10, cnt;			\
	writel(val, p_dst);				\
							\
	for (cnt = 0; cnt < retry; cnt++) {		\
		if (readl(p_dst) == val) {		\
			hit++;			\
			if (hit >= 3)		\
				break;			\
		} else {				\
			writel(val, p_dst);		\
			hit = 0;			\
		}					\
	}						\
							\
	if (cnt == retry)				\
		esca_handle_timeout();			\
}

static inline bool esca_fw_get_addr(struct esca_info *esca, u32 *p_dst, u32 *p_src)
{
	ESCA_FW_MEMCPY(p_dst, p_src);
	return is_err_esca_fw_ptr(esca, *p_dst);
}

static inline bool esca_fw_is_equal(u32 *p_src, u32 target_val)
{
	u32 src_val = 0;

	ESCA_FW_MEMCPY(&src_val, p_src);
	return (ESCA_FW_GET_HDIST(src_val, target_val) <= ESCA_FW_ERR_ALLOWED);
}
#endif		/* __ESCA_DRV_H__ */

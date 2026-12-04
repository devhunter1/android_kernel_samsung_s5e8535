#ifndef __EXYNOS_BDU_H_
#define __EXYNOS_BDU_H_

#include <linux/platform_device.h>
#if IS_ENABLED(CONFIG_DEBUG_SNAPSHOT)
#include <soc/samsung/exynos/debug-snapshot.h>
#endif

#define BDU_MEMORY_SIZE				(1024UL * 1024UL * 20UL)

#define BDU_ENABLE_OFFSET			(0x0000)
#define BDU_MUX_CTRL_OFFSET			(0x0004)
#define BDU_ATID_OFFSET				(0x0008)
#define BDU_ATBYTES_OFFSET			(0x000C)
#define BDU_AMATCH0_OFFSET			(0x0010)
#define BDU_AMASK0_OFFSET			(0x0014)
#define BDU_AMATCH1_OFFSET			(0x0018)
#define BDU_AMASK1_OFFSET			(0x001C)
#define BDU_AMATCH_CTRL_OFFSET			(0x0020)
#define BDU_BMATCH0_OFFSET			(0x0024)
#define BDU_BMASK0_OFFSET			(0x0028)
#define BDU_BMATCH1_OFFSET			(0x002C)
#define BDU_BMASK1_OFFSET			(0x0030)
#define BDU_BMATCH_CTRL_OFFSET			(0x0034)
#define BDU_STALL_TIMEOUT_OFFSET		(0x0038)
#define BDU_CMATCH0_OFFSET			(0x0040)
#define BDU_CMASK0_OFFSET			(0x0044)
#define BDU_CMATCH1_OFFSET			(0x0048)
#define BDU_CMASK1_OFFSET			(0x004C)
#define BDU_CMATCH_CTRL_OFFSET			(0x0050)
#define BDU_DMATCH0_OFFSET			(0x0054)
#define BDU_DMASK0_OFFSET			(0x0058)
#define BDU_DMATCH1_OFFSET			(0x005C)
#define BDU_DMASK1_OFFSET			(0x0060)
#define BDU_DMATCH_CTRL_OFFSET			(0x0064)
#define BDU_TSC_TIDEMARK_OFFSET			(0x0068)
#define BDU_TSC_PAD_OFFSET			(0x006C)
#define BDU_STORE_ON_CHANGE_OFFSET		(0x0080)

// Coresight Related offset

#define RSZ_OFFSET			(0x004)
#define STS_OFFSET			(0x00C)
#define RRD_OFFSET			(0x010)
#define RRP_OFFSET			(0x014)
#define RWP_OFFSET			(0x018)
#define TRG_OFFSET			(0x01C)
#define CTL_OFFSET			(0x020)
#define RWD_OFFSET			(0x024)
#define MODE_OFFSET			(0x028)
#define LBUFLEVEL_OFFSET		(0x02C)
#define CBUFLEVEL_OFFSET		(0x030)
#define BUFWM_OFFSET			(0x034)
#define BUSCTL_OFFSET			(0x110)
#define DBA_OFFSET_64b			(0x118)
#define DBA_OFFSET_LOW			(0x118)
#define DBA_OFFSET_HIGH			(0x11C)
#define RURP_OFFSET			(0x120)
#define FFSR_OFFSET			(0x300)
#define FFCR_OFFSET			(0x304)
#define PSCR_OFFSET			(0x308)
#define IRQCR0_OFFSET			(0xE80)
#define IRQCR1_OFFSET			(0xE88)
#define IRQCR2_OFFSET			(0xE8C)
#define ITCTRL_OFFSET			(0xF00)
#define CLAIMSET_OFFSET			(0xFA0)
#define CLAIMCLR_OFFSET			(0xFA4)
#define LAR_OFFSET			(0xFB0)
#define LSR_OFFSET			(0xFB4)
#define AUTHSTATUS_OFFSET		(0xFB8)
#define DEVARCH_OFFSET			(0xFBC)
#define DEVID1_OFFSET			(0xFC4)
#define DEVID_OFFSET			(0xFC8)
#define DEVTYPE_OFFSET			(0xFCC)
#define PIDR4_OFFSET			(0xFD0)
#define PIDR5_OFFSET			(0xFD4)
#define PIDR6_OFFSET			(0xFD8)
#define PIDR7_OFFSET			(0xFDC)
#define PIDR0_OFFSET			(0xFE0)
#define PIDR1_OFFSET			(0xFE4)
#define PIDR2_OFFSET			(0xFE8)
#define PIDR3_OFFSET			(0xFEC)
#define CIDR0_OFFSET			(0xFF0)
#define CIDR1_OFFSET			(0xFF4)
#define CIDR2_OFFSET			(0xFF8)
#define CIDR3_OFFSET			(0xFFC)

/******************** ETF/ETR Bit Shifts ********************/

//CTL
#define CTL_EN			(0)

//STS
#define STS_FULL		(0)
#define STS_TRIGGERED		(1)
#define STS_TMC_READY		(2)
#define STS_FT_EMPTY		(3)
#define STS_EMPTY		(4)
#define STS_MEM_ERR		(5)
#define STS_MSI			(6)

//FFCR
#define FFCR_EN_FMT			(0)
#define FFCR_FON_FIIN			(4)
#define FFCR_FON_TRIG_EVT		(5)
#define FFCR_FLUSH_MAN			(6)
#define FFCR_TRIG_ON_TRIG_IN		(8)
#define FFCR_TRIG_ON_TRIG_EVT		(9)
#define FFCR_TRIG_ON_FI			(10)
#define FFCR_STOP_ON_FI			(12)
#define FFCR_STOP_ON_TRIG_EVT		(13)
#define FFCR_EMBED_FLUSH		(15)

/******************** BDU bit shifts ********************/

#define BDU_ENABLE_RELOAD_SEL			(23)
#define BDU_ENABLE_OVERFLOW_EVENT_OFF		(18)
#define BDU_ENABLE_OVERFLOW_EVENT_OFF_EN	(17)
#define BDU_ENABLE_OVERFLOW_EVENT_ON		(12)
#define BDU_ENABLE_OVERFLOW_EVENT_ON_EN		(11)
#define BDU_ENABLE_MERGE_UNMATCH_AND		(10)
#define BDU_ENABLE_FORCE_TRACE_END		(9)
#define BDU_ENABLE_FORCE_TRACE_START		(8)
#define BDU_ENABLE_TRACE_STATUS			(6)
#define BDU_ENABLE_TIMESTAMP_ENABLE		(4)
#define BDU_ENABLE_SCI_DBG_STALL_MASK		(2)
#define BDU_ENABLE_BDU_ENABLE			(0)

#define BDU_MUX_CTL_TRACE_SEL1			(4)
#define BDU_MUX_CTL_TRACE_SEL0			(0)

/******************** BDU related macros ********************/

#define EXYNOS_BDU_MODULE_NAME		"exynos-bdu"
#define BDU_DSS_NAME			"log_bdu"

#define INCREMENT_MEMORY_POINTER 4

#define ETF_END_MARK			(0xffffffff)
#define PASS_ALL_FILTER			 (0xffffffff)

#define DISABLE_OPERATION		(0x00)
#define DISABLE_OPERATION_SYSREG_CPUCL0	(0x05)

#define SCI_BASE			(0x18900000)

#define BDU_RAM_SIGN_TREX		(0x55444241)
#define BDU_RAM_SIGN_ID			(0x55444242)
#define BDU_RAM_SIGN_CPU		(0x55444243)
#define BDU_RAM_SIGN2			(0x54415453)
#define MAX_IP_IDS			(10)
#define UNLOCK_LAR			(0xc5acce55)
#define TSC_PAD_PATTERN			(0xA5A5A5A5)
#define TSC_WAIT_CYCLE			(0x100)
#define MANUAL_FLUSH			((1 << FFCR_STOP_ON_FI) | (1 << FFCR_FLUSH_MAN))
#define BDU_MANUAL_FLUSH		((1 << BDU_ENABLE_FORCE_TRACE_END) | (1 << BDU_ENABLE_TIMESTAMP_ENABLE) | (1 << BDU_ENABLE_BDU_ENABLE))

#define BDU_MUX_BUS_BUS			((5 << BDU_MUX_CTL_TRACE_SEL1) | (5 << BDU_MUX_CTL_TRACE_SEL0))
#define BDU_MUX_BUS1_BUS1		((6 << BDU_MUX_CTL_TRACE_SEL1) | (6 << BDU_MUX_CTL_TRACE_SEL0))
#define BDU_MUX_BUS2_BUS2		((7 << BDU_MUX_CTL_TRACE_SEL1) | (7 << BDU_MUX_CTL_TRACE_SEL0))
#define BDU_MUX_SCI				((0 << BDU_MUX_CTL_TRACE_SEL1) | (0 << BDU_MUX_CTL_TRACE_SEL0))
#define BDU_MUX_SMC0			((0 << BDU_MUX_CTL_TRACE_SEL1) | (1 << BDU_MUX_CTL_TRACE_SEL0))
#define BDU_MUX_SMC1			((0 << BDU_MUX_CTL_TRACE_SEL1) | (2 << BDU_MUX_CTL_TRACE_SEL0))
#define BDU_MUX_SMC2			((0 << BDU_MUX_CTL_TRACE_SEL1) | (3 << BDU_MUX_CTL_TRACE_SEL0))
#define BDU_MUX_SMC3			((0 << BDU_MUX_CTL_TRACE_SEL1) | (4 << BDU_MUX_CTL_TRACE_SEL0))

#define BDU_PMU_VALUE			(0x1234)
#define BDU_STALL_TIMEOUT_VALUE		(0xFF03)
#define BDU_FILTER_64_UNMATCH		(0x43FF)

#define BDU_FILTER_A_EN_MASK		(0x0001)
#define BDU_FILTER_B_EN_MASK		(0x0010)
#define BDU_FILTER_C_EN_MASK		(0x0100)
#define BDU_FILTER_D_EN_MASK		(0x1000)
#define BDU_FILTER_MAX				(4)
#define BDU_FILTER_NO_MATCH		(0x6100)
#define BDU_FILTER_32_MATCH		(0x21FF)
#define BDU_FILTER_16_MATCH		(0x01FF)
#define BDU_FILTER_64_MATCH		(0x41FF)
#define BDU_FILTER_DISABLE		(0x000F)

#define BDU_FILTER_ADDR_VAL_LOW(x)		((u32)data->context.custom_bdu_addr_value[x])
#define BDU_FILTER_ADDR_VAL_HIGH(x)		((u32)(data->context.custom_bdu_addr_value[x] >> 32))
#define BDU_FILTER_ADDR_MASK_LOW(x)		((u32)data->context.custom_bdu_addr_mask[x])
#define BDU_FILTER_ADDR_MASK_HIGH(x)		((u32)(data->context.custom_bdu_addr_mask[x] >> 32))
#define BDU_FILTER_ID_MASK			(0xff000000)

#define BDU_EN_REG_VAL			((1 << BDU_ENABLE_TIMESTAMP_ENABLE) | (1 << BDU_ENABLE_BDU_ENABLE))
#define BDU_PSCR_REG_VAL		(0x07)		//PSCount = 0x07
#define BDU_ATID_VAL			(0x11F1)

#define ENABLE_BIT			(1)

#define BDU_DBGGEN
#ifdef BDU_DBGGEN
#define BDU_DBG(x...)	pr_info("bdu_dbg: " x)
#else
#define BDU_DBG(x...)	do {} while (0)
#endif

#define BDU_INFO(x...)	pr_info("bdu_info: " x)
#define BDU_ERR(x...)	pr_err("bdu_err: " x)
struct exynos_bdu_dump_addr {
	u32			p_addr;
	u32			p_size;
	u32			buff_size;
	u32			bdu_buff_size;

	void __iomem			*v_addr;
	void __iomem			*all_sfr_base;
	void __iomem			*cnt_sfr_base;
	void __iomem			*sci_base;
	void __iomem			*trex_core_base;
	void __iomem			*bdu_etf_base;
	void __iomem			*bdu_etr_base;
	void __iomem			*bdu_base;
	void __iomem			*trex_bus0_base;
	void __iomem			*trex_bus1_base;
	void __iomem			*trex_bus2_base;
	void __iomem			*trex_bus3_base;
	void __iomem			*sysreg_bus0_base;
	void __iomem			*sysreg_bus1_base;
	void __iomem			*trex_bus_core_base;
	void __iomem			*pmu_alive_base;
	void __iomem			*cmu_nocl1b_base;
	void __iomem			*cmu_nocl1a_base;
	void __iomem			*cmu_nocl0_base;
	void __iomem			*cmu_dsu_base;

	void __iomem			*dram_address;
	void __iomem			*wdram_address;

	ssize_t				bdu_buf_size;
	int				bdu_etf_dump_mode;
	int				bdu_early_stop;
	int				bdu_overflow;

};

struct exynos_bdu_filter_ip {
	u32 ip_name;
	u32 ip_id;

};

struct exynos_bdu_context {
	u32 is_panic;
	u32 is_sleep;
	u32 gdump_enable;
	u32 bdu_dump_timestamp;
	u32 bdu_hold_memory;
	u32 etf_mode;
	u32 bdu_dump_port;
	u32 trex_mode;
	u32 trex_node_low;
	u32 trex_node_high;
	u32 custom_bdu_filter_option;
	u32 hrtimer_duration;
	u64 custom_bdu_addr_mask[BDU_FILTER_MAX];
	u64 custom_bdu_addr_value[BDU_FILTER_MAX];
	struct exynos_bdu_filter_ip bdu_ip_addr_arr[MAX_IP_IDS];
};

struct exynos_bdu_data {
	struct device				*dev;
	spinlock_t				lock;

	unsigned int				ipc_ch_num;
	unsigned int				ipc_ch_size;

	struct exynos_bdu_dump_addr		dump_addr;
	struct exynos_bdu_context		context;
	bool					dump_enable;
	struct hrtimer				bdu_hrtimer;
};

/******************** SoC Specific Functions ********************/
ssize_t bdu_stop_capture(struct device *dev);
ssize_t bdu_start_capture(struct device *dev);
void __iomem *__translate(u32 addr, struct exynos_bdu_data *data);
void bdu_flush_extra(struct device *dev);
void bdu_init(struct exynos_bdu_data *data);
int bdu_collect_trace(struct device *dev);
void bdu_enter_sleep(struct device *dev);

#endif	/* __EXYNOS_BDU_H_ */

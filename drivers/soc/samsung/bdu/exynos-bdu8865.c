#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/of_platform.h>
#include <linux/of_reserved_mem.h>
#include <linux/slab.h>
#include <linux/syscalls.h>
#include <linux/vmalloc.h>
#include <linux/sched/clock.h>
#include <linux/mm.h>
#include <linux/dma-mapping.h>
#include <linux/uaccess.h>
#include "exynos-bdu8865.h"
#include "exynos-bdu.h"

/******************** Addressing  ********************/

static void *__convert_if_match(void * __iomem p, u32 rawaddr, u32 size, u32 addr)
{
	if (addr >= rawaddr && addr < rawaddr + size) {
		return p + (addr - rawaddr);
	}
	return NULL;
}

// return ioremapped virtual address for a given physical device address
void __iomem *__translate(u32 addr, struct exynos_bdu_data *data)
{
	void __iomem *base_ptr = NULL;

	if (!base_ptr)
		base_ptr = __convert_if_match(data->dump_addr.cnt_sfr_base, CNT_SFR_BASE, SZ_4K, addr);
	if (!base_ptr)
		base_ptr = __convert_if_match(data->dump_addr.all_sfr_base, ALL_SFR_BASE, SZ_256M, addr);
	if (!base_ptr)
		base_ptr = __convert_if_match(data->dump_addr.trex_core_base, TREX_CORE_BASE, SZ_4K, addr);

	if (!base_ptr)
		base_ptr = __convert_if_match(data->dump_addr.sci_base, SCI_BASE, SZ_4K, addr);
	if (!base_ptr)
		base_ptr = __convert_if_match(data->dump_addr.bdu_etf_base, BDU_ETF_BASE, SZ_4K, addr);
	if (!base_ptr)
		base_ptr = __convert_if_match(data->dump_addr.bdu_etr_base, BDU_ETR_BASE, SZ_4K, addr);
	if (!base_ptr)
		base_ptr = __convert_if_match(data->dump_addr.bdu_base, BDU_BASE, SZ_4K, addr);

	if (!base_ptr)
		base_ptr = __convert_if_match(data->dump_addr.trex_bus0_base, TREX_BUS0_BASE, SZ_4K, addr);
	if (!base_ptr)
		base_ptr = __convert_if_match(data->dump_addr.trex_bus_core_base, TREX_BUS_CORE_BASE, SZ_4K, addr);

	if (!base_ptr)
		base_ptr = __convert_if_match(data->dump_addr.pmu_alive_base, PMU_ALIVE_BASE, SZ_4K, addr);
	if (!base_ptr)
		base_ptr = __convert_if_match(data->dump_addr.sysreg_bus0_base, SYSREG_BUS0_BASE, SZ_4K, addr);
	if (!base_ptr)
		base_ptr = __convert_if_match(data->dump_addr.sysreg_bus1_base, SYSREG_BUS1_BASE, SZ_4K, addr);

	if (!base_ptr)
		base_ptr = __convert_if_match(data->dump_addr.v_addr, data->dump_addr.p_addr, data->dump_addr.p_size, addr);

	return base_ptr;
}
EXPORT_SYMBOL(__translate);

void bdu_flush_extra(struct device *dev)
{
	struct platform_device *pdev = container_of(dev,
				struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	struct exynos_bdu_dump_addr *dumpaddr = &data->dump_addr;

	BDU_DBG("Flushing Extra");
	u32 rrd_data;

	__raw_writel(MANUAL_FLUSH, dumpaddr->bdu_etf_base + FFCR_OFFSET);
	rrd_data = __raw_readl(dumpaddr->bdu_etf_base + RRD_OFFSET);
	while (1) {
		if (rrd_data == ETF_END_MARK) {
			if ((__raw_readl(dumpaddr->bdu_etf_base + STS_OFFSET) & (1 << STS_TMC_READY))) {
				break;
			}
		}
		rrd_data = __raw_readl(dumpaddr->bdu_etf_base + RRD_OFFSET);
	}
	BDU_DBG("Flushed Extra things");
}

int bdu_collect_trace(struct device *dev)
{
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);

	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	struct exynos_bdu_dump_addr *dumpaddr = &data->dump_addr;

	u32 rrd_data;

	__raw_writel(1 << FFCR_STOP_ON_FI, dumpaddr->bdu_base + FFCR_OFFSET);
	__raw_writel(1 << FFCR_STOP_ON_FI | 1 << FFCR_FLUSH_MAN, dumpaddr->bdu_etf_base + FFCR_OFFSET);

	__raw_writel(BDU_MANUAL_FLUSH, dumpaddr->bdu_base + BDU_ENABLE_OFFSET);

	while (0 != (0x01 & __raw_readl(dumpaddr->bdu_etf_base + FFSR_OFFSET)))
	;

	while (0 == (1 << STS_TMC_READY & __raw_readl(dumpaddr->bdu_etf_base + STS_OFFSET)))
	;

	if (__raw_readl(dumpaddr->bdu_etf_base + STS_OFFSET) & 1 << STS_FULL) {
		__raw_writel(__raw_readl(dumpaddr->bdu_etf_base + RWP_OFFSET), dumpaddr->bdu_etf_base + RRP_OFFSET);//read from write pointer till write pointer
		__raw_writel(__raw_readl(dumpaddr->bdu_etf_base + STS_OFFSET) - 1, dumpaddr->bdu_etf_base + STS_OFFSET); //clear full bit
		BDU_ERR("ETF Overflow...");
	}

	rrd_data = __raw_readl(dumpaddr->bdu_etf_base + RRD_OFFSET);
	BDU_DBG("DRAM address: %llx", (u64)dumpaddr->dram_address);
	BDU_DBG("wDRAM address: %llx", (u64)dumpaddr->wdram_address);
	while (rrd_data != ETF_END_MARK) {
		__raw_writel(rrd_data, dumpaddr->wdram_address);
		dumpaddr->wdram_address += INCREMENT_MEMORY_POINTER;
		rrd_data = __raw_readl(dumpaddr->bdu_etf_base + RRD_OFFSET);
		if (dumpaddr->wdram_address >= dumpaddr->dram_address + dumpaddr->buff_size) {
			if (data->context.bdu_hold_memory == 1) {
				BDU_ERR("Memory overflowing. Overwriting old trace");
				dumpaddr->bdu_overflow = 1;
				dumpaddr->wdram_address = dumpaddr->dram_address + INCREMENT_MEMORY_POINTER + INCREMENT_MEMORY_POINTER;
			} else {
				dumpaddr->bdu_early_stop = 1;
				BDU_ERR("BDU Memory full. Stopping trace");
				__raw_writel(0x00, dumpaddr->bdu_base + BDU_ENABLE_OFFSET);
				__raw_writel(0x00, dumpaddr->bdu_etf_base + CTL_OFFSET);
				return 1;
			}
		}
	}
	return 0;
}
EXPORT_SYMBOL(bdu_collect_trace);

ssize_t bdu_start_capture(struct device *dev)
{
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	struct exynos_bdu_dump_addr *dumpaddr = &data->dump_addr;
	u32 ram_sign = (data->context.trex_mode)? BDU_RAM_SIGN_ID : BDU_RAM_SIGN_TREX;
	dumpaddr->bdu_etf_dump_mode = data->context.etf_mode;
	dumpaddr->bdu_overflow = 0;
	dumpaddr->bdu_early_stop = 0;

	BDU_INFO("BDU Sequence starts");
	__raw_writel(UNLOCK_LAR, dumpaddr->bdu_etf_base + LAR_OFFSET);		// unlock
	__raw_writel(data->context.etf_mode, dumpaddr->bdu_etf_base + MODE_OFFSET);			// ETF_MODE SW-FIFO
	__raw_writel(BDU_PSCR_REG_VAL, dumpaddr->bdu_etf_base + PSCR_OFFSET);				// PSCR
	__raw_writel(0x01, dumpaddr->bdu_etf_base + CTL_OFFSET);				// Trace start

	//BDU RELATED STUFF
	switch (data->context.bdu_dump_port) {
	case 0:
		__raw_writel(BDU_MUX_NOCL0, dumpaddr->bdu_base + BDU_MUX_CTRL_OFFSET);				// Select the bus 0x55 BUS
		break;
	case 1:
		__raw_writel(BDU_MUX_NOCL1A, dumpaddr->bdu_base + BDU_MUX_CTRL_OFFSET);				// Select the bus 0x66 BUS_1
		break;
	case 2:
		__raw_writel(BDU_MUX_CPU_GLUE, dumpaddr->bdu_base + BDU_MUX_CTRL_OFFSET);				// Select the bus 0x77 BUS_2
		ram_sign = BDU_RAM_SIGN_CPU;
		break;
	case 3:
		__raw_writel(BDU_MUX_TREX_D_CAM, dumpaddr->bdu_base + BDU_MUX_CTRL_OFFSET);				// Select the bus 0x21 SMC1_SMC0
		break;
	case 4:
		__raw_writel(BDU_MUX_TREX_P_NOCL0, dumpaddr->bdu_base + BDU_MUX_CTRL_OFFSET);				// Select the bus 0x43 SMC2_SMC3
		break;
	default:
		__raw_writel(BDU_MUX_CPU_GLUE, dumpaddr->bdu_base + BDU_MUX_CTRL_OFFSET);				// Select CPU as default
		break;
	}

	if (!data->context.is_sleep) {
		__raw_writel(ram_sign, dumpaddr->dram_address);	//ID sign
		__raw_writel(BDU_RAM_SIGN2, dumpaddr->dram_address + INCREMENT_MEMORY_POINTER);	//STAT
		dumpaddr->wdram_address = dumpaddr->dram_address + INCREMENT_MEMORY_POINTER + INCREMENT_MEMORY_POINTER;
	}
	__raw_writel(BDU_ATID_VAL, dumpaddr->bdu_base + BDU_ATID_OFFSET);						//Time stamp ID
	__raw_writel(TSC_PAD_PATTERN, dumpaddr->bdu_base + BDU_TSC_PAD_OFFSET);			// Timestamp TSC Padding
	__raw_writel(ENABLE_BIT, dumpaddr->bdu_base + BDU_STORE_ON_CHANGE_OFFSET);		// Store on change
	__raw_writel(TSC_WAIT_CYCLE, dumpaddr->bdu_base + BDU_TSC_TIDEMARK_OFFSET);		// Store on change
	__raw_writel(BDU_EN_REG_VAL, dumpaddr->bdu_base + BDU_ENABLE_OFFSET);			//START BDU With TIMESTAMP
	BDU_DBG("BDU CORE UPDATE");
	__raw_writel(BDU_PMU_VALUE, dumpaddr->pmu_alive_base + 0x00B0);
	BDU_DBG("PMU CORE UPDATE");

	u32 rddata = 0;

	switch (data->context.bdu_dump_port) {
	case 0:
		rddata = rddata | 1 << TRACE_CFG_TRACE_EN | data->context.trex_node_low << TRACE_CFG_SEL_NODE_LSB | data->context.trex_node_high << TRACE_CFG_SEL_NODE_MSB | 1 << TRACE_CFG_BIT_POS_MSB | data->context.trex_mode << TRACE_CFG_SEL_SOURCE;
		__raw_writel(rddata, dumpaddr->trex_bus_core_base + TREX_DEBUG_TRACE_CFG);
		__raw_writel(QCH_CON_ENABLE_TREX_QCH, dumpaddr->cmu_nocl0_base + CMU_QCH_CONFIG_BDU);
		__raw_writel(QCH_CON_ENABLE_TREX_QCH, dumpaddr->cmu_nocl0_base + CMU_QCH_CONFIG_NOCL0);
		BDU_INFO("NoCL0 Debug Enable LSB node: %d, MSB node: %d", data->context.trex_node_low, data->context.trex_node_high);
		break;
	case 1:
		rddata = rddata | 1 << TRACE_CFG_TRACE_EN | data->context.trex_node_low << TRACE_CFG_SEL_NODE_LSB | data->context.trex_node_high << TRACE_CFG_SEL_NODE_MSB | 1 << TRACE_CFG_BIT_POS_MSB | data->context.trex_mode << TRACE_CFG_SEL_SOURCE;
		__raw_writel(rddata, dumpaddr->trex_bus0_base + TREX_DEBUG_TRACE_CFG);
		__raw_writel(QCH_CON_ENABLE_TREX_QCH, dumpaddr->cmu_nocl0_base + CMU_QCH_CONFIG_BDU);
		__raw_writel(QCH_CON_ENABLE_TREX_QCH, dumpaddr->cmu_nocl1a_base + CMU_QCH_CONFIG_NOCL1A);
		BDU_INFO("NoCL1A Debug Enable LSB node: %d, MSB node: %d", data->context.trex_node_low, data->context.trex_node_high);
		break;
	case 2:
		rddata = __raw_readl(dumpaddr->cmu_dsu_base + CMU_DSU_QCH_CON);
		rddata = rddata | 1 << QCH_CON_QCH_EN;
		__raw_writel(rddata, dumpaddr->cmu_dsu_base + CMU_DSU_QCH_CON);
		__raw_writel(DISABLE_OPERATION_SYSREG_CPUCL0, dumpaddr->sysreg_bus1_base + SYSREG_CPUCL0_EN);
		BDU_INFO("CPU Trace Glue traceing enable");
		break;
	case 3:
		rddata = rddata | 1 << TRACE_CFG_TRACE_EN | data->context.trex_node_low << TRACE_CFG_SEL_NODE_LSB | data->context.trex_node_high << TRACE_CFG_SEL_NODE_MSB | 1 << TRACE_CFG_BIT_POS_MSB | data->context.trex_mode << TRACE_CFG_SEL_SOURCE;
		__raw_writel(rddata, dumpaddr->trex_bus2_base + TREX_DEBUG_TRACE_CFG);
		__raw_writel(QCH_CON_ENABLE_TREX_QCH, dumpaddr->cmu_nocl0_base + CMU_QCH_CONFIG_BDU);
		__raw_writel(QCH_CON_ENABLE_TREX_QCH, dumpaddr->cmu_nocl1b_base + CMU_QCH_CONFIG_NOCL1B);
		BDU_INFO("NoCL1B Debug Enable LSB node: %d, MSB node: %d", data->context.trex_node_low, data->context.trex_node_high);
		break;
	case 4:
		rddata = rddata | 1 << TRACE_CFG_TRACE_EN | data->context.trex_node_low << TRACE_CFG_SEL_NODE_LSB | data->context.trex_node_high << TRACE_CFG_SEL_NODE_MSB | 1 << TRACE_CFG_BIT_POS_MSB | data->context.trex_mode << TRACE_CFG_SEL_SOURCE;
		__raw_writel(rddata, dumpaddr->trex_bus3_base + TREX_DEBUG_TRACE_CFG);
		__raw_writel(QCH_CON_ENABLE_TREX_QCH, dumpaddr->cmu_nocl0_base + CMU_QCH_CONFIG_BDU);
		__raw_writel(QCH_CON_ENABLE_TREX_QCH, dumpaddr->cmu_nocl0_base + CMU_QCH_CONFIG_P_NOCL0);
		BDU_INFO("TREX_P_NOCL0 Debug Enable LSB node: %d, MSB node: %d", data->context.trex_node_low, data->context.trex_node_high);
		break;
	default:
		rddata = __raw_readl(dumpaddr->cmu_dsu_base + CMU_DSU_QCH_CON);
		rddata = rddata | 1 << QCH_CON_QCH_EN;
		__raw_writel(rddata, dumpaddr->cmu_dsu_base + CMU_DSU_QCH_CON);
		__raw_writel(DISABLE_OPERATION_SYSREG_CPUCL0, dumpaddr->sysreg_bus1_base + SYSREG_CPUCL0_EN);
		BDU_INFO("CPU Trace Glue traceing enable");
		break;
	}
	//Filter Operations.
	if (data->context.custom_bdu_filter_option) {
		BDU_DBG("Filter %x enabled",data->context.custom_bdu_filter_option);
		if (data->context.custom_bdu_filter_option & BDU_FILTER_A_EN_MASK) {
			BDU_INFO("FILTER A Enabled. Match: %llx and mask: %llx",data->context.custom_bdu_addr_value[0],data->context.custom_bdu_addr_mask[0]);
			__raw_writel(BDU_FILTER_ADDR_VAL_LOW(0), dumpaddr->bdu_base + BDU_AMATCH0_OFFSET);
			__raw_writel(BDU_FILTER_ADDR_MASK_LOW(0), dumpaddr->bdu_base + BDU_AMASK0_OFFSET);
			__raw_writel(BDU_FILTER_ADDR_VAL_HIGH(0), dumpaddr->bdu_base + BDU_AMATCH1_OFFSET);
			__raw_writel(BDU_FILTER_ADDR_MASK_HIGH(0), dumpaddr->bdu_base + BDU_AMASK1_OFFSET);
			__raw_writel(BDU_FILTER_32_MATCH, dumpaddr->bdu_base + BDU_AMATCH_CTRL_OFFSET);		// 32 Bit match.
		}
		if (data->context.custom_bdu_filter_option & BDU_FILTER_B_EN_MASK) {
			BDU_INFO("FILTER B Enabled. Match: %llx and mask: %llx",data->context.custom_bdu_addr_value[1],data->context.custom_bdu_addr_mask[1]);
			__raw_writel(BDU_FILTER_ADDR_VAL_LOW(1), dumpaddr->bdu_base + BDU_BMATCH0_OFFSET);
			__raw_writel(BDU_FILTER_ADDR_MASK_LOW(1), dumpaddr->bdu_base + BDU_BMASK0_OFFSET);
			__raw_writel(BDU_FILTER_ADDR_VAL_HIGH(1), dumpaddr->bdu_base + BDU_BMATCH1_OFFSET);
			__raw_writel(BDU_FILTER_ADDR_MASK_HIGH(1), dumpaddr->bdu_base + BDU_BMASK1_OFFSET);
			__raw_writel(BDU_FILTER_32_MATCH, dumpaddr->bdu_base + BDU_BMATCH_CTRL_OFFSET);		// 32 Bit match.
		}
		if (data->context.custom_bdu_filter_option & BDU_FILTER_C_EN_MASK) {
			BDU_INFO("FILTER C Enabled. Match: %llx and mask: %llx",data->context.custom_bdu_addr_value[2],data->context.custom_bdu_addr_mask[2]);
			__raw_writel(BDU_FILTER_ADDR_VAL_LOW(2), dumpaddr->bdu_base + BDU_CMATCH0_OFFSET);
			__raw_writel(BDU_FILTER_ADDR_MASK_LOW(2), dumpaddr->bdu_base + BDU_CMASK0_OFFSET);
			__raw_writel(BDU_FILTER_ADDR_VAL_HIGH(2), dumpaddr->bdu_base + BDU_CMATCH1_OFFSET);
			__raw_writel(BDU_FILTER_ADDR_MASK_HIGH(2), dumpaddr->bdu_base + BDU_CMASK1_OFFSET);
			__raw_writel(BDU_FILTER_32_MATCH, dumpaddr->bdu_base + BDU_CMATCH_CTRL_OFFSET);		// 32 Bit match.
		}
		if (data->context.custom_bdu_filter_option & BDU_FILTER_D_EN_MASK) {
			BDU_INFO("FILTER D Enabled. Match: %llx and mask: %llx",data->context.custom_bdu_addr_value[3],data->context.custom_bdu_addr_mask[3]);
			__raw_writel(BDU_FILTER_ADDR_VAL_LOW(3), dumpaddr->bdu_base + BDU_DMATCH0_OFFSET);
			__raw_writel(BDU_FILTER_ADDR_MASK_LOW(3), dumpaddr->bdu_base + BDU_DMASK0_OFFSET);
			__raw_writel(BDU_FILTER_ADDR_VAL_HIGH(3), dumpaddr->bdu_base + BDU_DMATCH1_OFFSET);
			__raw_writel(BDU_FILTER_ADDR_MASK_HIGH(3), dumpaddr->bdu_base + BDU_DMASK1_OFFSET);
			__raw_writel(BDU_FILTER_32_MATCH, dumpaddr->bdu_base + BDU_DMATCH_CTRL_OFFSET);		// 32 Bit match.
		}
	}
	else {
		BDU_INFO("BDU All pass filter.");
		__raw_writel(PASS_ALL_FILTER, dumpaddr->bdu_base + BDU_AMATCH0_OFFSET);
		__raw_writel(PASS_ALL_FILTER, dumpaddr->bdu_base + BDU_AMASK0_OFFSET);
		__raw_writel(PASS_ALL_FILTER, dumpaddr->bdu_base + BDU_AMATCH1_OFFSET);
		__raw_writel(PASS_ALL_FILTER, dumpaddr->bdu_base + BDU_AMASK1_OFFSET);
		__raw_writel(BDU_FILTER_NO_MATCH, dumpaddr->bdu_base + BDU_AMATCH_CTRL_OFFSET);
	}
	BDU_DBG("HRTIMER Start.");
	hrtimer_start(&data->bdu_hrtimer, ms_to_ktime(1), HRTIMER_MODE_REL);
	BDU_INFO("BDU SETUP DONE...");
	return 0;
}
EXPORT_SYMBOL(bdu_start_capture);

ssize_t bdu_stop_capture(struct device *dev)
{
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);

	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	struct exynos_bdu_dump_addr *dumpaddr = &data->dump_addr;

	__raw_writel(BDU_MANUAL_FLUSH, dumpaddr->bdu_base + BDU_ENABLE_OFFSET);

	if (dumpaddr->bdu_early_stop == 0) {
		if (data->context.is_sleep == 0)
			hrtimer_cancel(&data->bdu_hrtimer);  // Cancel timer

		int ret = bdu_collect_trace(dev);

		if (ret) {
			BDU_ERR("Memory full while dumping. some trace lost");
			goto stopTrace;
		}
		BDU_DBG("Trace received. Flush extra things");
		bdu_flush_extra(dev);
	} else {
		BDU_ERR("BDU memory full. Trace Stopped");
	}

stopTrace:
	BDU_DBG("BDU dump : ETF status=%x\n", __raw_readl(dumpaddr->bdu_etf_base + STS_OFFSET));
	BDU_DBG("BDU End address is %llx", (u64)dumpaddr->wdram_address);
	BDU_DBG("The panic is %d", data->context.is_panic);
	if (data->context.is_panic == 1) {
		return 0;
	}

	if (dumpaddr->bdu_overflow == 1)
		dumpaddr->bdu_buf_size = dumpaddr->buff_size;
	else
		dumpaddr->bdu_buf_size =  dumpaddr->wdram_address - dumpaddr->dram_address;

	BDU_INFO("BDU dump Size %llx", (u64)dumpaddr->bdu_buf_size);
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_ENABLE_OFFSET); // Disable BDU
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_etf_base + CTL_OFFSET);  // STOP TRACE
	__raw_writel(0 << QCH_CON_QCH_EN, dumpaddr->cmu_nocl0_base + CMU_QCH_CONFIG_BDU);

	switch (data->context.bdu_dump_port) {
	case 0:
		__raw_writel(DISABLE_OPERATION, dumpaddr->trex_bus_core_base + TREX_DEBUG_TRACE_CFG);
		__raw_writel(DISABLE_OPERATION, dumpaddr->cmu_nocl0_base + CMU_QCH_CONFIG_NOCL0);
		break;
	case 1:
		__raw_writel(DISABLE_OPERATION, dumpaddr->trex_bus0_base + TREX_DEBUG_TRACE_CFG);
		__raw_writel(DISABLE_OPERATION, dumpaddr->cmu_nocl1a_base + CMU_QCH_CONFIG_NOCL1A);
		break;
	case 2:
		__raw_writel(DISABLE_OPERATION_SYSREG_CPUCL0, dumpaddr->sysreg_bus1_base + SYSREG_CPUCL0_EN);
		break;
	case 3:
	 	__raw_writel(DISABLE_OPERATION, dumpaddr->trex_bus2_base + TREX_DEBUG_TRACE_CFG);
		__raw_writel(DISABLE_OPERATION, dumpaddr->cmu_nocl1b_base + CMU_QCH_CONFIG_NOCL1B);
		break;
	case 4:
		__raw_writel(DISABLE_OPERATION, dumpaddr->trex_bus3_base + TREX_DEBUG_TRACE_CFG);
		__raw_writel(DISABLE_OPERATION, dumpaddr->cmu_nocl0_base + CMU_QCH_CONFIG_P_NOCL0);	
		break;
	default:
		__raw_writel(DISABLE_OPERATION_SYSREG_CPUCL0, dumpaddr->sysreg_bus1_base + SYSREG_CPUCL0_EN);
		break;
	}
	//Disable filters.
	if (data->context.custom_bdu_filter_option & BDU_FILTER_A_EN_MASK)
	{
		__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_AMATCH0_OFFSET);
		__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_AMASK0_OFFSET);
		__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_AMATCH1_OFFSET);
		__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_AMASK1_OFFSET);
		__raw_writel(BDU_FILTER_DISABLE, dumpaddr->bdu_base + BDU_AMATCH_CTRL_OFFSET);
	}
	
	if (data->context.custom_bdu_filter_option & BDU_FILTER_B_EN_MASK) {
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_BMATCH0_OFFSET);
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_BMASK0_OFFSET);
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_BMATCH1_OFFSET);
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_BMASK1_OFFSET);
	__raw_writel(BDU_FILTER_DISABLE, dumpaddr->bdu_base + BDU_BMATCH_CTRL_OFFSET);
	}

	if (data->context.custom_bdu_filter_option & BDU_FILTER_C_EN_MASK)
	{
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_CMATCH0_OFFSET);
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_CMASK0_OFFSET);
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_CMATCH1_OFFSET);
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_CMASK1_OFFSET);
	__raw_writel(BDU_FILTER_DISABLE, dumpaddr->bdu_base + BDU_CMATCH_CTRL_OFFSET);
	}
	
	if (data->context.custom_bdu_filter_option & BDU_FILTER_D_EN_MASK)
	{
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_DMATCH0_OFFSET);
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_DMASK0_OFFSET);
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_DMATCH1_OFFSET);
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_DMASK1_OFFSET);
	__raw_writel(BDU_FILTER_DISABLE, dumpaddr->bdu_base + BDU_DMATCH_CTRL_OFFSET);
	}
	return 0;
}
EXPORT_SYMBOL(bdu_stop_capture);

static enum hrtimer_restart periodic_dump(struct hrtimer *hrtimer)
{
	BDU_DBG("Timer dump start");
	struct exynos_bdu_data *data = container_of(hrtimer, struct exynos_bdu_data, bdu_hrtimer);
	struct exynos_bdu_dump_addr *dumpaddr = &data->dump_addr;

	int ret = bdu_collect_trace(data->dev);

	if (ret)
		return HRTIMER_NORESTART;

	BDU_DBG("Timer: BDU End address is %llx", (u64)dumpaddr->wdram_address);
	dumpaddr->bdu_buf_size =  dumpaddr->wdram_address - dumpaddr->dram_address;
	BDU_INFO("Timer: BDU dump Size %llx", (u64)dumpaddr->bdu_buf_size);
	BDU_DBG("Timer: Trace received. Flush extra things");

	bdu_flush_extra(data->dev);

	BDU_DBG("Timer: BDU dump : ETF status=%x\n", __raw_readl(dumpaddr->bdu_etf_base + STS_OFFSET));
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_base + BDU_ENABLE_OFFSET);
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_etf_base + CTL_OFFSET);
	__raw_writel(data->context.etf_mode, dumpaddr->bdu_etf_base + MODE_OFFSET);
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_etf_base + STS_OFFSET);
	__raw_writel(BDU_PSCR_REG_VAL, dumpaddr->bdu_etf_base + PSCR_OFFSET);
	__raw_writel(DISABLE_OPERATION, dumpaddr->bdu_etf_base + FFCR_OFFSET);
	__raw_writel((1 << CTL_EN), dumpaddr->bdu_etf_base + CTL_OFFSET);
	__raw_writel(BDU_EN_REG_VAL, dumpaddr->bdu_base + BDU_ENABLE_OFFSET);
	hrtimer_forward_now(hrtimer, ms_to_ktime(data->context.hrtimer_duration));
	return HRTIMER_RESTART;
}

void bdu_enter_sleep(struct device *dev)
{
	struct platform_device *pdev = container_of(dev,
			struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	struct exynos_bdu_dump_addr *dumpaddr = &data->dump_addr;
	if(data->context.bdu_dump_port != 2) {
		__raw_writel(QCH_CON_DISABLE_TREX_QCH, dumpaddr->cmu_nocl0_base + CMU_QCH_CONFIG_BDU);
		BDU_ERR("BDU QCH disable\n");
	}
	hrtimer_cancel(&data->bdu_hrtimer);  // Cancel timer
	switch(data->context.bdu_dump_port) {
	case 0:
		__raw_writel(QCH_CON_DISABLE_TREX_QCH, dumpaddr->cmu_nocl0_base + CMU_QCH_CONFIG_NOCL0);
		BDU_INFO("NOCL0 QCH disable\n");
		break;
	case 1:
		__raw_writel(QCH_CON_DISABLE_TREX_QCH, dumpaddr->cmu_nocl1a_base + CMU_QCH_CONFIG_NOCL1A);
		BDU_INFO("NOCL1A QCH disable\n");
		break;
	case 3:
		__raw_writel(QCH_CON_DISABLE_TREX_QCH, dumpaddr->cmu_nocl1b_base + CMU_QCH_CONFIG_NOCL1B);
		BDU_INFO("NOCL1B QCH disable\n");
		break;
	case 4:
		__raw_writel(QCH_CON_DISABLE_TREX_QCH, dumpaddr->cmu_nocl0_base + CMU_QCH_CONFIG_P_NOCL0);
		BDU_ERR("P_NOCL0 QCH disable\n");
		break;
	default:
		break;
	}
	bdu_collect_trace(data->dev);
}
EXPORT_SYMBOL(bdu_enter_sleep);

void bdu_init(struct exynos_bdu_data *data)
{
	data->context.bdu_dump_port = 2;
	data->context.trex_node_low = 2;
	data->context.trex_node_high = 2;
	data->context.bdu_dump_timestamp = 1;
	data->context.bdu_hold_memory = 1;
	data->context.custom_bdu_filter_option = 0;
	data->context.etf_mode = 0;
	data->context.hrtimer_duration = 10;
	data->context.gdump_enable = 0;
	data->context.is_panic = 0;
	data->context.is_sleep = 0;
	data->context.trex_mode = 0;

	data->dump_addr.cnt_sfr_base = ioremap(CNT_SFR_BASE, SZ_4K);
	data->dump_addr.all_sfr_base = ioremap(ALL_SFR_BASE, SZ_256M);
	data->dump_addr.trex_core_base = ioremap(TREX_CORE_BASE, SZ_4K);
	data->dump_addr.sci_base = ioremap(SCI_BASE_ENUM, SZ_4K);
	data->dump_addr.bdu_etf_base = ioremap(BDU_ETF_BASE, SZ_4K);
	data->dump_addr.bdu_etr_base = ioremap(BDU_ETR_BASE, SZ_4K);
	data->dump_addr.bdu_base = ioremap(BDU_BASE, SZ_4K);
	data->dump_addr.trex_bus0_base = ioremap(TREX_BUS0_BASE, SZ_64K);
	data->dump_addr.trex_bus2_base = ioremap(TREX_BUS2_BASE, SZ_64K);
	data->dump_addr.trex_bus3_base = ioremap(TREX_BUS3_BASE, SZ_64K);
	data->dump_addr.trex_bus_core_base = ioremap(TREX_BUS_CORE_BASE, SZ_64K);
	data->dump_addr.pmu_alive_base = ioremap(PMU_ALIVE_BASE, SZ_4K);
	data->dump_addr.sysreg_bus0_base = ioremap(SYSREG_BUS0_BASE, SZ_4K);
	data->dump_addr.sysreg_bus1_base = ioremap(SYSREG_BUS1_BASE, SZ_4K);
	data->dump_addr.cmu_nocl1b_base = ioremap(CMU_NOCL1B_BASE, SZ_64K);
	data->dump_addr.cmu_nocl1a_base = ioremap(CMU_NOCL1A_BASE, SZ_64K);
	data->dump_addr.cmu_nocl0_base = ioremap(CMU_NOCL0_BASE, SZ_64K);
	data->dump_addr.cmu_dsu_base = ioremap(CMU_DSU_BASE, SZ_64K);

	for (int n = 0; n < 4 ; n++)
	{
		data->context.custom_bdu_addr_mask[n] = 0;
		data->context.custom_bdu_addr_value[n] = 0;
	}
	data->bdu_hrtimer.function = periodic_dump;
}
EXPORT_SYMBOL(bdu_init);

MODULE_LICENSE("GPL");

// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2022 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Exynos MCT(Multi-Core Timer) support
 */

#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/err.h>
#include <linux/clk.h>
#include <linux/clockchips.h>
#include <linux/cpu.h>
#include <linux/delay.h>
#include <linux/percpu.h>
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/of_address.h>
#include <linux/clocksource.h>
#include <linux/module.h>
#include <linux/platform_device.h>

#include <trace/events/power.h>
#include <trace/hooks/cpuidle_psci.h>
#include "exynos_mct_v3.h"

static void __iomem *reg_base;
static unsigned long osc_clk_rate;
static unsigned long rtc_clk_rate;
static int mct_irqs[MCT_NR_COMPS];

/* Clock drift detection variables for delta comparison */
#define DRIFT_THRESHOLD_US 1000000 /* 1000ms drift threshold in microseconds */
static u64 mct_last_count = 0;
static u64 rtc_last_us = 0;
static int debug_mct_drift = 0;

static void exynos_mct_set_compensation(unsigned long osc, unsigned long rtc)
{
	unsigned int osc_rtc;
	unsigned int incr_rtcclk;
	unsigned int compen_val;

	osc_rtc = (unsigned int)(osc * 1000 / rtc);

	/* MCT_INCR_RTCCLK is integer part of (OSCCLK frequency/RTCCLK frequency). */
	incr_rtcclk = (osc / rtc) + ((osc % rtc) ? 1 : 0);

	/* MCT_COMPENSATE_VALUE is decimal part of (OSCCLK frequency/RTCCLK frequency). */
	compen_val = ((osc_rtc + 5) / 10) % 100;
	if (compen_val)
		compen_val = 100 - compen_val;

	pr_info("MCT: osc-%lu rtc-%lu incr_rtcclk:0x%08x compen_val:0x%08x\n",
		osc, rtc, incr_rtcclk, compen_val);

	writel_relaxed(incr_rtcclk, reg_base + EXYNOS_MCT_MCT_INCR_RTCCLK);
	writel_relaxed(compen_val, reg_base + EXYNOS_MCT_COMPENSATE_VALUE);
}

void print_pmu_spare_reg(void)
{
	void __iomem *pmu_base = ioremap(0x11860000, 0x1000);
	if (!pmu_base) {
		pr_err("Failed to map PMU_SPARE_REG\n");
		return;
	}

	pr_crit("%s: PMU SPARE5:0x%.8X, SPARE6:0x%.8X \n", __func__,
			readl(pmu_base + 0xa74), readl(pmu_base + 0xa78));

	iounmap(pmu_base);
}

static u64 exynos_get_rtc_cnt(void)
{
	u64 rtc_count = 0;
	unsigned int curtick_l = 0;
	void __iomem *rtc_base = ioremap(0x11910000, 0x100);

	if (!rtc_base) {
		pr_err("Failed to map RTC_APBIF\n");
		return 0;
	}

	curtick_l = readl(rtc_base + 0x90);
	/* consider only the low32, as the UM says 32bit counter */
	rtc_count = (u64) curtick_l;

	iounmap(rtc_base);
	return rtc_count;
}

static void check_mct_clock_drift(void)
{
	u64 mct_val, rtc_val;
	u64 rtc_delta_us, mct_delta_us;
	s64 drift_us;
	u32 low, high;

	/* do only for core 0 */
	if (raw_smp_processor_id())
		return;

	/* Read RTC Curtick counter*/
	rtc_val = exynos_get_rtc_cnt();

	low = readl_relaxed(reg_base + EXYNOS_MCT_CNT_L);
	high = readl_relaxed(reg_base + EXYNOS_MCT_CNT_U);
	mct_val = ((u64)high << 32) | low;

	pr_crit("%s: MCT:0x%016llX, RTC:0x%016llX\n", __func__, mct_val, rtc_val);
	print_pmu_spare_reg();

	if (mct_last_count == 0 || rtc_last_us == 0)
		goto save_out;

	if (rtc_val > rtc_last_us)
		rtc_delta_us = ((rtc_val - rtc_last_us) * 1000000ULL) / rtc_clk_rate;
	else
		goto save_out;

	/* Calculate MCT ticks delta and convert to microseconds */
	/* MCT ticks / osc_clk_rate_in_MHz = microseconds */
	if (mct_val > mct_last_count)
		mct_delta_us = ((mct_val - mct_last_count) * 1000000ULL) / osc_clk_rate;
	else if (mct_last_count > 0xFFFFFFF000000000)
		/* rollover exit the check after storing */
		goto save_out;
	else {
		mct_delta_us = ((mct_last_count - mct_val) * 1000000ULL) / osc_clk_rate;
		pr_crit("=== MCT CLOCK NEG DRIFT ===\n");
		goto prr_err;
	}

	if (rtc_delta_us > mct_delta_us)
		drift_us = (s64)(rtc_delta_us - mct_delta_us);
	else
		drift_us = (s64)(mct_delta_us - rtc_delta_us);

	if (drift_us < DRIFT_THRESHOLD_US)
		goto save_out;

	pr_crit("Drift:           %lld us (%lld ms) (threshold: %d us = %d ms)\n",
			drift_us, drift_us / 1000, DRIFT_THRESHOLD_US, DRIFT_THRESHOLD_US / 1000);

prr_err:
	/* Panic on drift > greater than threshold time */
	pr_crit("=== MCT CLOCK DRIFT PANIC ===\n");
	pr_crit("MCT counter:   0x%016llX (%llu ticks)\n", mct_val, mct_val);
	pr_crit("MCT ticks delta: %llu ticks\n", mct_val - mct_last_count);
	pr_crit("RTC_delta_us:   %llu us (%lld ms)\n", rtc_delta_us, rtc_delta_us / 1000);
	pr_crit("MCT_delta_us:    %llu us (%lld ms)\n", mct_delta_us, mct_delta_us / 1000);
	pr_crit("OSC rate:        %lu Hz (%lu MHz)\n", osc_clk_rate, osc_clk_rate / 1000000);
	pr_crit("Previous MCT:    0x%016llX\n", mct_last_count);
	pr_crit("Current MCT:     0x%016llX\n", mct_val);
	pr_crit("CNT_L:           0x%08X\n", low);
	pr_crit("CNT_U:           0x%08X\n", high);
	pr_crit("Clock drift > %dus!\n", DRIFT_THRESHOLD_US);
	pr_crit("============================\n");

save_out:
	/* Update last values for next comparison */
	mct_last_count = mct_val;
	rtc_last_us = rtc_val;
}

/* Clocksource handling */
static void exynos_mct_frc_start(void)
{
	writel_relaxed(MCT_FRC_ENABLE, reg_base + EXYNOS_MCT_MCT_FRC_ENABLE);
}

/**
 * exynos_read_count_32 - Read the lower 32-bits of the global counter
 *
 * This will read just the lower 32-bits of the global counter.
 *
 * Returns the number of cycles in the global counter (lower 32 bits).
 */
static u32 exynos_read_count_32(void)
{
	return readl_relaxed(reg_base + EXYNOS_MCT_CNT_L);
}

static u64 exynos_frc_read(struct clocksource *cs)
{
	return exynos_read_count_32();
}

static struct clocksource mct_frc = {
	.name		= "mct-frc",
	.rating		= 350,	/* use value lower than ARM arch timer */
	.read		= exynos_frc_read,
	.mask		= CLOCKSOURCE_MASK(32),
	.flags		= CLOCK_SOURCE_IS_CONTINUOUS,
};

static int exynos_clocksource_init(void)
{
	if (clocksource_register_hz(&mct_frc, osc_clk_rate))
		panic("%s: can't register clocksource\n", mct_frc.name);

	return 0;
}

static void exynos_mct_comp_stop(struct mct_clock_event_device *mevt)
{
	unsigned int index = mevt->comp_index;
	unsigned int comp_enable;
	unsigned int loop_cnt = 0;

	writel_relaxed(MCT_COMP_DISABLE, reg_base + EXYNOS_MCT_COMP_ENABLE(index));

	/* Wait maximum 1 ms until COMP_ENABLE_n = 0 */
	do {
		comp_enable = readl_relaxed(reg_base + EXYNOS_MCT_COMP_ENABLE(index));
		loop_cnt++;
	} while (comp_enable != MCT_COMP_DISABLE && loop_cnt < WAIT_LOOP_CNT);

	if (loop_cnt == WAIT_LOOP_CNT)
		panic("MCT(comp%d) disable timeout\n", index);

	writel_relaxed(MCT_COMP_NON_CIRCULAR_MODE, reg_base + EXYNOS_MCT_COMP_MODE(index));
	writel_relaxed(MCT_INT_DISABLE, reg_base + EXYNOS_MCT_INT_ENB(index));
	writel_relaxed(MCT_CSTAT_CLEAR, reg_base + EXYNOS_MCT_INT_CSTAT(index));
}

static void exynos_mct_comp_start(struct mct_clock_event_device *mevt,
				  bool periodic, unsigned long cycles)
{
	unsigned int index = mevt->comp_index;
	unsigned int comp_enable;
	unsigned int loop_cnt = 0;

	comp_enable = readl_relaxed(reg_base + EXYNOS_MCT_COMP_ENABLE(index));
	if (comp_enable == MCT_COMP_ENABLE)
		exynos_mct_comp_stop(mevt);

	if (periodic)
		writel_relaxed(MCT_COMP_CIRCULAR_MODE, reg_base + EXYNOS_MCT_COMP_MODE(index));

	writel_relaxed(cycles, reg_base + EXYNOS_MCT_COMP_PERIOD(index));
	writel_relaxed(MCT_INT_ENABLE, reg_base + EXYNOS_MCT_INT_ENB(index));
	writel_relaxed(MCT_COMP_ENABLE, reg_base + EXYNOS_MCT_COMP_ENABLE(index));

	/* Wait maximum 1 ms until COMP_ENABLE_n = 1 */
	do {
		comp_enable = readl_relaxed(reg_base + EXYNOS_MCT_COMP_ENABLE(index));
		loop_cnt++;
	} while (comp_enable != MCT_COMP_ENABLE && loop_cnt < WAIT_LOOP_CNT);

	if (loop_cnt == WAIT_LOOP_CNT)
		panic("MCT(comp%d) enable timeout\n", index);
}

static int exynos_comp_set_next_event(unsigned long cycles, struct clock_event_device *evt)
{
	struct mct_clock_event_device *mevt;

	mevt = container_of(evt, struct mct_clock_event_device, evt);

	exynos_mct_comp_start(mevt, false, cycles);

	if(mevt->in_s2idle_c2)
		printk_deferred(KERN_INFO "%s: cyc[%lu]\n", __func__, cycles);

	return 0;
}

static int mct_set_state_shutdown(struct clock_event_device *evt)
{
	struct mct_clock_event_device *mevt;

	mevt = container_of(evt, struct mct_clock_event_device, evt);

	exynos_mct_comp_stop(mevt);

	return 0;
}

static int mct_set_state_periodic(struct clock_event_device *evt)
{
	unsigned long cycles_per_jiffy;
	struct mct_clock_event_device *mevt;

	mevt = container_of(evt, struct mct_clock_event_device, evt);

	cycles_per_jiffy = (((unsigned long long)NSEC_PER_SEC / HZ * evt->mult) >> evt->shift);
	exynos_mct_comp_start(mevt, true, cycles_per_jiffy);

	return 0;
}

static irqreturn_t exynos_mct_comp_isr(int irq, void *dev_id)
{
	struct mct_clock_event_device *mevt = dev_id;
	struct clock_event_device *evt = &mevt->evt;
	unsigned int index = mevt->comp_index;

	writel_relaxed(MCT_CSTAT_CLEAR, reg_base + EXYNOS_MCT_INT_CSTAT(index));

	evt->event_handler(evt);

	if (mevt->in_s2idle_c2)
		mevt->in_s2idle_c2 = false;

	return IRQ_HANDLED;
}

static DEFINE_PER_CPU(struct mct_clock_event_device, percpu_mct_tick);

static int exynos_mct_starting_cpu(unsigned int cpu)
{
	struct mct_clock_event_device *mevt = per_cpu_ptr(&percpu_mct_tick, cpu);
	struct clock_event_device *evt = &mevt->evt;

	pr_info("%s(cpu:%d) is called\n", __func__, cpu);

	snprintf(mevt->name, sizeof(mevt->name), "mct_comp%d", cpu);

	evt->name = mevt->name;
	evt->cpumask = cpumask_of(cpu);
	evt->set_next_event = exynos_comp_set_next_event;
	evt->set_state_periodic = mct_set_state_periodic;
	evt->set_state_shutdown = mct_set_state_shutdown;
	evt->set_state_oneshot = mct_set_state_shutdown;
	evt->set_state_oneshot_stopped = mct_set_state_shutdown;
	evt->tick_resume = mct_set_state_shutdown;
	evt->features = CLOCK_EVT_FEAT_PERIODIC | CLOCK_EVT_FEAT_ONESHOT;
	evt->rating = 500;	/* use value higher than ARM arch timer */

	if (evt->irq == -1)
		return -EIO;

	irq_force_affinity(evt->irq, cpumask_of(cpu));
	enable_irq(evt->irq);
	clockevents_config_and_register(evt, osc_clk_rate, 0xf, 0x7fffffff);

	return 0;
}

static int exynos_mct_dying_cpu(unsigned int cpu)
{
	struct mct_clock_event_device *mevt = per_cpu_ptr(&percpu_mct_tick, cpu);
	struct clock_event_device *evt = &mevt->evt;
	unsigned int index = mevt->comp_index;

	pr_info("%s(cpu:%d) is called\n", __func__, cpu);

	evt->set_state_shutdown(evt);
	if (evt->irq != -1)
		disable_irq_nosync(evt->irq);

	writel_relaxed(MCT_CSTAT_CLEAR, reg_base + EXYNOS_MCT_INT_CSTAT(index));

	return 0;
}

static void mct_suspend_resume(void *ignore, const char *action,
				int event, bool start)
{
	int cpu;

	if (debug_mct_drift)
		/* debug function to check the mct clock */
		check_mct_clock_drift();

	if (!start)
		return;

	if (!action || strcmp(action, "timekeeping_freeze"))
		return;

	for_each_possible_cpu(cpu) {
		struct mct_clock_event_device *mevt = per_cpu_ptr(&percpu_mct_tick, cpu);

		mevt->in_s2idle_c2 = true;
	}

	printk("%s: all core clk freeze\n", __func__);

	return;
}

static int exynos_timer_resources(struct device_node *np, void __iomem *base)
{
	int err, cpu;

	struct clk *mct_clk, *tick_clk,  *rtc_clk;
	int div;
	int ret;

	ret = of_property_read_u32(np, "div", &div);
	if (ret || !div) {
		pr_warn("MCT: fail to get the div value. set div to the default\n");
		div = DEFAULT_CLK_DIV;
	}

	tick_clk = of_clk_get_by_name(np, "fin_pll");
	if (IS_ERR(tick_clk))
		panic("%s: unable to determine tick clock rate\n", __func__);
	osc_clk_rate = clk_get_rate(tick_clk) / div;

	mct_clk = of_clk_get_by_name(np, "mct");
	if (IS_ERR(mct_clk))
		panic("%s: unable to retrieve mct clock instance\n", __func__);
	clk_prepare_enable(mct_clk);

	rtc_clk = of_clk_get_by_name(np, "rtc");
	if (IS_ERR(rtc_clk)) {
		pr_warn("MCT: fail to get rtc clock. set to the default\n");
		rtc_clk_rate = DEFAULT_RTC_CLK_RATE;
	} else {
		rtc_clk_rate = clk_get_rate(rtc_clk);
	}

	if (of_get_property(np, "samsung,debug-mct-drift", NULL))
		debug_mct_drift = 1;
	else
		debug_mct_drift = 0;

	reg_base = base;
	if (!reg_base)
		panic("%s: unable to ioremap mct address space\n", __func__);

	exynos_mct_set_compensation(osc_clk_rate, rtc_clk_rate);
	exynos_mct_frc_start();

	for_each_possible_cpu(cpu) {
		int mct_irq = mct_irqs[cpu];
		struct mct_clock_event_device *pcpu_mevt = per_cpu_ptr(&percpu_mct_tick, cpu);

		pcpu_mevt->evt.irq = -1;
		pcpu_mevt->comp_index = cpu;

		irq_set_status_flags(mct_irq, IRQ_NOAUTOEN);
		if (request_irq(mct_irq,
				exynos_mct_comp_isr,
				IRQF_TIMER | IRQF_NOBALANCING | IRQF_PERCPU,
				"exynos-mct", pcpu_mevt)) {
			pr_err("exynos-mct: cannot register IRQ (cpu%d)\n", cpu);
			continue;
		}
		pcpu_mevt->evt.irq = mct_irq;
	}

	/* Install hotplug callbacks which configure the timer on this CPU */
	err = cpuhp_setup_state(CPUHP_AP_EXYNOS4_MCT_TIMER_STARTING,
				"clockevents/exynos/mct_timer_v3:starting",
				exynos_mct_starting_cpu,
				exynos_mct_dying_cpu);
	if (err)
		goto out_irq;

	register_trace_suspend_resume(mct_suspend_resume, NULL);

	return 0;

out_irq:
	for_each_possible_cpu(cpu) {
		struct mct_clock_event_device *pcpu_mevt = per_cpu_ptr(&percpu_mct_tick, cpu);

		if (pcpu_mevt->evt.irq != -1) {
			free_irq(pcpu_mevt->evt.irq, pcpu_mevt);
			pcpu_mevt->evt.irq = -1;
		}
	}
	return err;
}

static int mct_init_dt(struct device_node *np)
{
	u32 nr_irqs = 0, i;
	struct of_phandle_args irq;
	int ret;

	/*
	 * Find out the total number of irqs which can be produced by comparators.
	 */
	while (of_irq_parse_one(np, nr_irqs, &irq) == 0)
		nr_irqs++;

	for (i = MCT_COMP0; i < nr_irqs; i++)
		mct_irqs[i] = irq_of_parse_and_map(np, i);

	pr_info("## exynos_timer_resources\n");
	ret = exynos_timer_resources(np, of_iomap(np, 0));
	if (ret)
		return ret;

	pr_info("## exynos_clocksource_init\n");
	ret = exynos_clocksource_init();

	return ret;
}

#ifdef MODULE
static int exynos_mct_probe(struct platform_device *pdev)
{
	struct device_node *np = pdev->dev.of_node;

	pr_info("%s\n", __func__);

	return mct_init_dt(np);
}

static const struct of_device_id exynos_mct_match_table[] = {
	{ .compatible = "samsung,exynos-mct-v3" },
	{ }
};
MODULE_DEVICE_TABLE(of, exynos_mct_match_table);

static struct platform_driver exynos_mct_v3_driver = {
	.probe		= exynos_mct_probe,
	.driver		= {
		.name	= "exynos-mct-v3",
		.of_match_table = exynos_mct_match_table,
	},
};
module_platform_driver(exynos_mct_v3_driver);

#else
TIMER_OF_DECLARE(exynos_mct_v3, "samsung,exynos-mct-v3", mct_init_dt);
#endif

MODULE_DESCRIPTION("Exynos Multi Core Timer v3 driver");
MODULE_AUTHOR("Donghoon Yu <hoony.yu@samsung.com>");
MODULE_AUTHOR("Youngmin Nam <youngmin.nam@samsung.com>");
MODULE_LICENSE("GPL v2");

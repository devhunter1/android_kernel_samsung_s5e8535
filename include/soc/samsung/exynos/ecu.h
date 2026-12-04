/*
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __EXYNOS_ECU_H__
#define __EXYNOS_ECU_H__

#include <linux/module.h>
#include <linux/init.h>
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/of_address.h>
#include <linux/platform_device.h>
#include <linux/io.h>
#include <linux/errno.h>
#include <linux/slab.h>
#include <linux/debugfs.h>
#include <linux/mutex.h>
#include <dt-bindings/soc/samsung/ecu.h>
#include <soc/samsung/exynos-pd.h>
#include <soc/samsung/exynos-cpupm.h>

struct ecu_event {
	const char *name;
	u32 bit;
	u32 mode;
	u32 polarity;
	u32 offset_cnt;
	u32 cnt;	
};

struct ecu_seq {
	u32 base_idx;
	u32 offset;
	u32 mask;
	u32 val;
};

struct ecu_bitmap {
	u32 bitmap_en;
	u32 bitmap_mode;
	u32 bitmap_polarity;
};

struct ecu_info {
	struct device *dev;
	void __iomem **bases;
	struct ecu_seq *init;
	struct ecu_seq *deinit;
	struct ecu_event *events;
	struct mutex lock;
	struct list_head entry;
	int *sz_bases;
	u8 nr_bases;
	u8 len_init;
	u8 len_deinit;
	u8 nr_events;
	u8 idx;
	bool profile_en;
	bool hw_started;
	bool ovfed;
	u32 type;
	u32 refcnt;
	struct ecu_bitmap *bitmap;
	u8 nr_event_grp;
	ktime_t start_time;
	ktime_t end_time;
};

#define OFFSET_RUN		(0x0)
#define OFFSET_CLEAR		(0x10)
#define OFFSET_CLKDIV		(0x20)
#define OFFSET_CNTMODE		(0x30)
#define OFFSET_EVENT_EN		(0x40)
#define OFFSET_POLARITY		(0x50)
#define OFFSET_REFCNT		(0x510)
#define OFFSET_OVERFLOW		(0x520)
#define OFFSET_COUNTER(idx)	\
			((((idx) / 10) + 1) * 0x100 + ((idx) % 10) * 0x10)


#if IS_ENABLED(CONFIG_SOC_S5E8865)
#define OFFSET_SFR					(0x4)
#define GET_EVENT_GRP(event_bit)	(event_bit/8)
#define GET_EVENT_BIT(event_bit) \
			((event_bit-(8 * (event_bit/8))) * (0x4))
#else
#define OFFSET_SFR					(0x0)
#define GET_EVENT_GRP(event_bit)	(0)
#define GET_EVENT_BIT(event_bit)	(event_bit)
#endif

static inline void ecuhw_set_run(struct ecu_info *e, bool is_on)
{
	writel(is_on ? 0x1 : 0x0, e->bases[0] + OFFSET_RUN);
}

static inline void ecuhw_set_clr(struct ecu_info *e)
{
	writel(0x1, e->bases[0] + OFFSET_CLEAR);
}

static inline void ecuhw_set_clkdiv(struct ecu_info *e, u32 value)
{
	writel(value, e->bases[0] + OFFSET_CLKDIV);
}

static inline void ecuhw_set_mode(struct ecu_info *e, u32 value, u8 event_grp)
{
	writel(value, e->bases[0] + (OFFSET_CNTMODE + (event_grp * OFFSET_SFR)));
}

static inline void ecuhw_set_event_en(struct ecu_info *e, u32 value, u8 event_grp)
{
	writel(value, e->bases[0] + (OFFSET_EVENT_EN + (event_grp * OFFSET_SFR)));
}

static inline void ecuhw_set_polarity(struct ecu_info *e, u32 value, u8 event_grp)
{
	writel(value, e->bases[0] + (OFFSET_POLARITY + (event_grp * OFFSET_SFR)));
}

static inline u32 ecuhw_get_refcnt(struct ecu_info *e)
{
	return readl(e->bases[0] + OFFSET_REFCNT);
}

static inline u32 ecuhw_get_evtcnt(struct ecu_info *e, struct ecu_event *ev)
{
	return readl(e->bases[0] + OFFSET_COUNTER(ev->bit));
}

static inline bool ecuhw_get_overflow(struct ecu_info *e)
{
	return readl(e->bases[0] + OFFSET_OVERFLOW) & 0x1 ? true : false;
}

static inline void ecuhw_do_seq(struct ecu_info *e, struct ecu_seq *seq)
{
	void __iomem *addr = e->bases[seq->base_idx] + seq->offset;
	u32 val = readl(addr);

	val = (val & ~seq->mask) | seq->val;
	writel(val, addr);
}

static inline void ecuhw_start(struct ecu_info *e)
{
	ecuhw_set_clr(e);

	ecuhw_set_clkdiv(e, 0x2);

	for(int j=0;j<=e->nr_event_grp;j++)
	{
		ecuhw_set_mode(e, e->bitmap[j].bitmap_mode,j);
		ecuhw_set_event_en(e, e->bitmap[j].bitmap_en,j);
		ecuhw_set_polarity(e, e->bitmap[j].bitmap_polarity,j);
	}

	ecuhw_set_run(e, true);
}


static inline void ecuhw_stop(struct ecu_info *e)
{
	ecuhw_set_run(e, false);
}

static inline void ecu_clear_profile(struct ecu_info *e)
{
	e->refcnt = 0;
	e->ovfed = false;
	
	for (int i = 0; i < e->nr_events; i++) {
		e->events[i].cnt = 0;
	}
}

static inline void ecu_update_profile(struct ecu_info *e)
{
	e->refcnt += ecuhw_get_refcnt(e);
	e->ovfed = (!e->ovfed) ? ecuhw_get_overflow(e) : e->ovfed;
	
	for (int i = 0; i < e->nr_events; i++) {
		e->events[i].cnt += ecuhw_get_evtcnt(e, &e->events[i]);
	}
}

#endif		/* __EXYNOS_ECU_H__ */

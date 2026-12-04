/* SPDX-License-Identifier: GPL-2.0-only
 *
 * dpuf_reg.c
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Beobki Jung <beobki.jung@samsung.com>
 *
 * Register access functions for Samsung EXYNOS DPUF driver
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/dma-buf.h>
#include <drm/drm_atomic.h>
#include <linux/iommu.h>
#include <linux/iosys-map.h>

#include <cal_config.h>
#include <sfrdma_cal.h>
#include <dpuf_cal.h>

#include "regs-sfrdma.h"
#include "regs-dpp.h"
#include "regs-decon.h"
#include "regs-dpuf.h"

#include <exynos_drm_hwapg.h>

static const enum sfrdma_subip_type subip_type[SFRDMA_SUBIP_MAX] = {
	[SFRDMA_SUBIP_DPU_DMA] = SFRDMA_SUBIP_ID_TYPE_LAYER,
	[SFRDMA_SUBIP_DPP] = SFRDMA_SUBIP_ID_TYPE_LAYER,
	[SFRDMA_SUBIP_SCL_COEF] = SFRDMA_SUBIP_ID_TYPE_LAYER,
	[SFRDMA_SUBIP_SRAMC] = SFRDMA_SUBIP_ID_TYPE_LAYER,
	[SFRDMA_SUBIP_HDR_COMM] = SFRDMA_SUBIP_ID_TYPE_LAYER,
	[SFRDMA_SUBIP_HDR_LSI] = SFRDMA_SUBIP_ID_TYPE_LAYER,
	[SFRDMA_SUBIP_HDR_MCD] = SFRDMA_SUBIP_ID_TYPE_LAYER,
	[SFRDMA_SUBIP_DECON_MAIN] = SFRDMA_SUBIP_ID_TYPE_ID,
	[SFRDMA_SUBIP_DECON_SUB0] = SFRDMA_SUBIP_ID_TYPE_ID,
	[SFRDMA_SUBIP_DQE0] = SFRDMA_SUBIP_ID_TYPE_ID,
	[SFRDMA_SUBIP_DQE1] = SFRDMA_SUBIP_ID_TYPE_ID,
	[SFRDMA_SUBIP_AIQE0] = SFRDMA_SUBIP_ID_TYPE_ID,
	[SFRDMA_SUBIP_AIQE0_VGEN] = SFRDMA_SUBIP_ID_TYPE_ID,
	[SFRDMA_SUBIP_AIQE1] = SFRDMA_SUBIP_ID_TYPE_ID,
	[SFRDMA_SUBIP_AIQE1_VGEN] = SFRDMA_SUBIP_ID_TYPE_ID,

	/* Other SUBIP don't care. */
};

struct sfrdma_data {
	bool enabled;
	bool dynamic_switch;

	void *vaddr;
	dma_addr_t paddr;

	u32 max_cnt;
	atomic_t req_cnt;
};

struct sfrdma {
	int id;
	void __iomem *regs;

	bool initialized;
	bool dma_switch;
	bool external_connected;

	u16 req_flag;
	struct sfrdma_data data[SFRDMA_MODE_MAX];
};
static struct sfrdma sfrdma_info[MAX_DPUF_CNT];
static struct cal_regs_desc regs_sfrdma[1][MAX_DPUF_CNT];

/* SFR_DMA */
#define sfrdma_regs_desc(id)			(&regs_sfrdma[0][id])
#define sfrdma_read(id, offset)			\
	cal_read(sfrdma_regs_desc(id), offset)
#define sfrdma_write(id, offset, val)		\
	cal_write(sfrdma_regs_desc(id), offset, val)
#define sfrdma_write_mask(id, offset, val, mask)	\
	cal_write_mask(sfrdma_regs_desc(id), offset, val, mask)

static inline struct sfrdma_data* __get_sfrdma_data(struct sfrdma *h, enum sfrdma_mode mode)
{
	if (mode >= SFRDMA_MODE_MAX)
		return NULL;

	return &h->data[mode];
}

static inline struct sfrdma* __get_sfrdma_info(u32 id)
{
	if (id >= MAX_DPUF_CNT)
		return NULL;

	return &sfrdma_info[id];
}

static u32 __find_id(u32 id, enum sfrdma_subip subip)
{
	u32 new_id = 0;

	switch (subip_type[subip]) {
	case SFRDMA_SUBIP_ID_TYPE_LAYER:
		new_id = id / DPP_PER_DPUF;
		break;
	case SFRDMA_SUBIP_ID_TYPE_NONE:
		cal_log_err(id, "subip %d has type NONE – invalid configuration\n", subip);
		fallthrough;
	default:
		new_id = 0;
		break;
	}

	return new_id;
}

static u64 __create_subip_header(u32 id, enum sfrdma_subip ip)
{
	u64 subip, data;
	u64 mask = SFRDMA_SUBIP_DPUB_OFFSET - 1;
	bool is_dpub = ip < SFRDMA_SUBIP_DPUB_OFFSET ? false : true;

	/* BLOCK [21] */
	data = is_dpub ? 0x1 : 0x0;
	subip = SFRDMA_DATA_FORMAT_DPUFB(data);

	/* ENCODED SFR [20:16] */
	data = (is_dpub ? ip - SFRDMA_SUBIP_DPUB_OFFSET : ip) & mask;
	subip |= SFRDMA_DATA_FORMAT_SUBIP(data);

	/* ENCODED SFR [15:12] */
	switch (subip_type[ip]) {
	case SFRDMA_SUBIP_ID_TYPE_ID:
		data = id;
		break;
	case SFRDMA_SUBIP_ID_TYPE_LAYER:
		data = id < DPP_PER_DPUF ? id : id - DPP_PER_DPUF;
		break;
	case SFRDMA_SUBIP_ID_TYPE_NONE:
	default:
		data = 0x0;
		break;
	}
	subip |= SFRDMA_DATA_FORMAT_ADDRESS(data);

	return subip;
}

static u64 __sfrdma_reg_create_header(u32 id, u32 offset, enum sfrdma_subip subip)
{
	u64 header = 0x0;

	header = __create_subip_header(id, subip);
	header |= SFRDMA_DATA_FORMAT_OFFSET((u64)offset);

	return header;
};

static u64 __create_sfrdma_data(u32 id, u32 offset, u32 val, enum sfrdma_subip subip)
{
	u64 sfrdma_data = 0x0;

	if (subip >= SFRDMA_SUBIP_MAX)
		goto exit;

	sfrdma_data = __sfrdma_reg_create_header(id, offset, subip);
	if (!sfrdma_data)
		goto exit;

	sfrdma_data |= SFRDMA_DATA_FORMAT_DATA((u64)val);
	if (!sfrdma_data)
		goto exit;

exit:
	return sfrdma_data;
}

static void __sfrdma_update_state(void)
{
	int id;
	struct sfrdma *h, *h0 = __get_sfrdma_info(0);
	struct sfrdma_data *d;

	for (id = 0; id < MAX_DPUF_CNT; ++id) {
		h = __get_sfrdma_info(id);
		d = __get_sfrdma_data(h, SFRDMA_MODE_SFR);
		d->dynamic_switch = h0->dma_switch && !h0->external_connected;
	}
}

static void __sfrdma_start_update(int id, u32 flag, u32 en)
{
	u32 val = en ? ~0 : 0;
	val &= CGC_START;

	sfrdma_write(id, EDMA_CGC_IN_CTRL_1, flag);
	sfrdma_write(id, EDMA_CGC_ENABLE, val);
}

static int sfrdma_reg_wait_framedone(int id, u32 wait_flag, u32 wait_ms)
{
	u32 val;
	int ret;

	ret = readl_poll_timeout_atomic(sfrdma_regs_desc(id)->regs + EDMA_CGC_ENABLE,
			val, !(val & wait_flag), 1, wait_ms * 1000);
	if (ret) {
		cal_log_err(id, "failed to read irq (%d)\n", id);
	}

	return ret;
}

static void __reg_dump(struct sfrdma *h)
{
	cal_log_info(0, "=== SFR_DMA SFR DUMP ===\n");
	dpu_print_hex_dump(h->regs, h->regs + 0x0000, 0x9C);

	cal_log_info(0, "=== SFR_DMA SHADOW SFR DUMP ===\n");
	dpu_print_hex_dump(h->regs, h->regs + EDMA_SHD_OFFSET + 0x0000, 0x9C);
}

static void __dump_dataspace(struct sfrdma *h)
{
	int i, id, cnt;
	struct sfrdma_data *d = __get_sfrdma_data(h, SFRDMA_MODE_SFR);
	u64 *pdata;

	id = h->id;
	pdata = (u64 *)d->vaddr;
	cnt = atomic_read(&d->req_cnt);
	cal_log_err(id, "===== SFRDMA%d : reqeusted %d =====\n", id, cnt);
	for (i = 0; i < cnt; ++i)
		cal_log_err(id, "[%04d] 0x%16llx\n", i, *(pdata + i));

	__reg_dump(h);
}

void sfrdma_reg_dump(void)
{
	u32 id;

	for (id = 0; id < MAX_DPUF_CNT; ++id)
		__reg_dump(__get_sfrdma_info(id));
}

void sfrdma_reg_clear(int id, u32 clear_mask)
{
	struct sfrdma *h = __get_sfrdma_info(id);
	struct sfrdma_data *d = __get_sfrdma_data(h, SFRDMA_MODE_SFR);

	if (!h->req_flag || !clear_mask)
		return;

	h->req_flag &= ~clear_mask;

	atomic_set(&d->req_cnt, 0);
}

static u32 __sfrdma_reg_ready(int id, u32 mode, struct sfrdma_data *d)
{
	u32 addr_offset = EDMA_CGC_BASE_ADDR_SET0;
	u32 size_offset = 0, size = 0, wait_flag = 0;

	switch (mode) {
	case SFRDMA_MODE_CGC:
		addr_offset = EDMA_CGC_BASE_ADDR_SET0;
		wait_flag = CGC_OP_STATUS_SET0;
		break;
	case SFRDMA_MODE_SFR:
		addr_offset = EDMA_CGC_BASE_ADDR_SET3;
		size_offset = EDMA_CGC_IN_CTRL_SIZE_3;
		size = atomic_read(&d->req_cnt);
		wait_flag = CGC_OP_STATUS_SET3;
		break;
	default:
		wait_flag = 0;
		cal_log_debug(id, "not supported mode\n");
		break;
	}

	if (!wait_flag)
		return wait_flag;

	if (addr_offset)
		sfrdma_write(id, addr_offset, d->paddr);

	if (size_offset)
		sfrdma_write(id, size_offset, size);

	return wait_flag;
}

int sfrdma_reg_update(u32 decon_id)
{
	struct sfrdma *h;
	struct sfrdma_data *d;
	u32 id, mode, wait_flag = 0, run_mask = 0;
	int ret = 0;

	for (id = 0; id < MAX_DPUF_CNT; ++id) {
		h = __get_sfrdma_info(id);
		wait_flag = 0;
		run_mask = 0;

		if (!h->req_flag)
			continue;

		/* NOTE: sfrdma is used only when there is one decon,
		* so hwapg src is fixed to decon 0. */
		exynos_hwapg_block(id, sfrdma_to_hwapg_src(decon_id));

		for (mode = 0; mode < SFRDMA_MODE_MAX; ++mode) {
			if ((h->req_flag & BIT(mode)) == 0)
				continue;

			if (mode == SFRDMA_MODE_CGC && id != decon_id)
				continue;

			d = __get_sfrdma_data(h, mode);
			wait_flag |= __sfrdma_reg_ready(id, mode, d);
			run_mask |= BIT(mode);
		}

		if (!run_mask) {
			exynos_hwapg_unblock(id, sfrdma_to_hwapg_src(decon_id));
			continue;
		}

		__sfrdma_start_update(id, run_mask, true);
		ret = sfrdma_reg_wait_framedone(id, wait_flag, 10);
		if (ret < 0) {
			cal_log_err(0, "decon(%d) sfrdma(%d) req_flag(%d) wait_flag(%x) run_mask(%x)\n",
				decon_id, id, h->req_flag, wait_flag, run_mask);

			__dump_dataspace(h);
			exynos_hwapg_unblock(id, sfrdma_to_hwapg_src(decon_id));
			return -EPIPE;
		}

		sfrdma_reg_clear(id, run_mask);
		exynos_hwapg_unblock(id, sfrdma_to_hwapg_src(decon_id));
	}
	__sfrdma_update_state();

	return 0;
}

int sfrdma_reg_write(int id, u32 offset, u32 val, enum sfrdma_subip type)
{
	struct sfrdma *h = __get_sfrdma_info(__find_id(id, type));
	struct sfrdma_data *d = __get_sfrdma_data(h, SFRDMA_MODE_SFR);
	u64 data;
	u64 *addr;
	int idx;

	if (!d->enabled)
		goto exit;

	if (!d->dynamic_switch)
		goto exit;

	idx = atomic_read(&d->req_cnt);
	if (idx >= d->max_cnt || h->external_connected)
		goto exit;

	cal_log_debug(0, "[%s][%d] [%d]/[%d]", __func__, h->id, idx, d->max_cnt);

	data = __create_sfrdma_data(id, offset, val, type);
	if (!data)
		goto exit;

	h->req_flag |= CGC_START_EN_SET3;
	addr = (u64 *)d->vaddr;
	*(addr + idx) = data;
	atomic_inc(&d->req_cnt);

	return 0;
exit:
	return -EINVAL;
}

void sfrdma_reg_enable_flag(u32 id, enum sfrdma_mode mode)
{
	struct sfrdma *h = __get_sfrdma_info(id);

	h->req_flag |= BIT(mode);

	return;
}

void sfrdma_reg_set_switch(bool en, enum sfrdma_mode mode)
{
	struct sfrdma *h = __get_sfrdma_info(0);

	h->dma_switch = en;
}

void sfrdma_reg_set_external_connect(bool en)
{
	struct sfrdma *h = __get_sfrdma_info(0);

	h->external_connected = en;
}



void sfrdma_reg_register(u32 id, void *vaddr, dma_addr_t paddr,
			enum sfrdma_mode mode, u32 size, bool en)
{
	struct sfrdma *h = __get_sfrdma_info(id);
	struct sfrdma_data *d = __get_sfrdma_data(h, mode);

	d->enabled = en;
	d->dynamic_switch = en;
	atomic_set(&d->req_cnt, 0);

	d->vaddr = vaddr;
	d->paddr = paddr;
	d->max_cnt = size;
}

void *sfrdma_reg_get_vaddr(u32 id, enum sfrdma_mode mode)
{
	struct sfrdma *h = __get_sfrdma_info(id);
	struct sfrdma_data *d = __get_sfrdma_data(h, mode);

	return d->vaddr;
}

dma_addr_t sfrdma_reg_get_paddr(u32 id, enum sfrdma_mode mode)
{
	struct sfrdma *h = __get_sfrdma_info(id);
	struct sfrdma_data *d = __get_sfrdma_data(h, mode);

	return d->paddr;
}

int sfrdma_reg_init(u32 id, void __iomem *regs, bool en)
{
	struct sfrdma *h = __get_sfrdma_info(id);
	const char *name = "sfrdma";

	if (!en) {
		h->initialized = false;
		return 0;
	}

	if (h->initialized)
		return -EEXIST;

	h->id = id;
	h->regs = regs;
	h->dma_switch = en;
	h->external_connected = false;
	cal_regs_desc_set(regs_sfrdma, regs, name, 0, id);
	h->initialized = true;

	return 0;
}

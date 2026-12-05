/*
 * Samsung Exynos SoC series FIMC-IS driver
 *
 * exynos fimc-is/mipi-csi functions
 *
 * Copyright (c) 2017 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/module.h>
#include <linux/delay.h>
#include <linux/kernel.h>
#include <linux/errno.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/videodev2.h>
#include <videodev2_exynos_camera.h>
#include <linux/io.h>
#include <linux/phy/phy.h>
#include <linux/fs.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/firmware.h>

#include "pablo-debug.h"
#include "is-config.h"
#include "is-core.h"
#include "is-device-csi.h"
#include "is-device-sensor.h"
#include "is-param.h"
#include "pablo-irq.h"
#include "is-device-camif-dma.h"
#include "is-hw-phy.h"
#include "is-hw-api-csi.h"
#include "pablo-kernel-variant.h"
#include "pablo-blob.h"
#include "is-interface-sensor.h"
#include "is-hw-api-csis_pdp_top.h"
#include "pablo-dummy-buf-ctrl.h"

#define IS_CSI_VC_DUMMY_OUT(csi, idx_wdma, wdma_vc)                                                \
	(csi->sensor_cfg[csi->nfi_toggle] &&                                                       \
	 csi->sensor_cfg[csi->nfi_toggle]->output[idx_wdma][wdma_vc].type == VC_DUMMY)

#define INTERNAL_BUF_ONLY(i_subdev, csi, idx_wdma, wdma_vc)                                        \
	(test_bit(PABLO_SUBDEV_ALLOC, &i_subdev->state) &&                                         \
	 !IS_CSI_VC_DUMMY_OUT(csi, idx_wdma, wdma_vc))

#define WDMA_MAX(csi)                                                                              \
	(csi->sensor_cfg[csi->nfi_toggle] ? csi->sensor_cfg[csi->nfi_toggle]->dma_num :            \
					    CSIS_MAX_NUM_DMA_ATTACH)

#define CHECK_NFI_WA_DMA_OFF_TO_ON(csi, idx_wdma, wdma_vc)                                         \
	(test_bit(CSIS_NFI_ENABLE, &(csi)->state) && (csi)->wdma_off[idx_wdma][wdma_vc])

static irqreturn_t is_isr_csi_dma(int irq, void *data);
static void csis_s_vc_dma_internal(struct is_device_csi *csi, struct pablo_internal_subdev *sd,
				   u32 idx_wdma, u32 wdma_vc, bool setb);

static struct num_string_map strmap_nfi_mode[] = {
	{ MCB_MODE_TETRA, "TETRA" },
	{ MCB_MODE_NONA, "NONA" },
	{ MCB_MODE_HEXADECA, "HEXADECA" },
	{ 0, NULL },
};

static struct is_device_csi *csi_objs[CSI_ID_MAX];
struct is_device_csi *get_csi(u32 ch)
{
	return csi_objs[ch];
}

static void set_csi(struct is_device_csi *csi, u32 ch)
{
	csi_objs[ch] = csi;
}

static inline int csi_linkvc_to_dmavc(
	struct is_device_csi *csi, u32 link_vc, u32 *idx_wdma, u32 *wdma_vc)
{
	struct is_sensor_cfg *sensor_cfg = csi->sensor_cfg[csi->nfi_toggle];

	if (sensor_cfg->input[link_vc].hwformat == HW_FORMAT_UNKNOWN) {
		mcwarn("[LinkVC%d] invalid link_vc", csi, link_vc);
		return -EINVAL;
	}

	*idx_wdma = sensor_cfg->dma_idx[link_vc];
	*wdma_vc = sensor_cfg->dma_vc[link_vc];

	return 0;
}

static int csi_s_fro(struct is_device_csi *csi, struct is_device_sensor *device, int otf_ch)
{
	struct is_camif_wdma_module *wdma_mod;
	u32 dma_vc, dma_ch, idx_wdma;
	struct is_camif_wdma *wdma;

	for (idx_wdma = 0; idx_wdma < WDMA_MAX(csi); idx_wdma++) {
		wdma = csi->wdma[idx_wdma];
		dma_ch = wdma->ch;
		wdma_mod = csi->wdma_mod[idx_wdma];

		if (!wdma_mod) {
			merr("[CSI%d][DMA%d] wdma_mod is NULL", csi, csi->otf_info.csi_ch, dma_ch);
			return -ENODEV;
		}

		for (dma_vc = DMA_VIRTUAL_CH_0; dma_vc < DMA_VIRTUAL_CH_MAX; dma_vc++) {
			if (IS_CSI_VC_DUMMY_OUT(csi, idx_wdma, dma_vc))
				csi_hw_s_dma_common_frame_id_decoder(wdma_mod->regs, dma_ch,
								     csi->f_id_dec);
		}

		if ((csi->f_id_dec &&
		     csi_hw_get_version(csi->base_reg) < IS_CSIS_VERSION(5, 4, 0, 0)) ||
		    csi->otf_batch_num > 1) {
			/*
			* v5.1: Both FRO count and frame id decoder
			* dosen't have to be controlled
			* if shadowing scheme is supported
			* at start interrupt of frame id decoder.
			*/
			for (dma_vc = DMA_VIRTUAL_CH_0; dma_vc < DMA_VIRTUAL_CH_MAX; dma_vc++)
				csi_hw_s_fro_count(wdma->regs_ctl, csi->dma_batch_num, dma_vc);
		}
	}

	if (csi->fro_reg)
		csi_hw_s_otf_preview_only(csi->fro_reg, otf_ch, csi->f_id_dec);

	csis_pdp_top_frame_id_en(csi, &csi->sensor_cfg[csi->nfi_toggle]->fid_loc);

	mcinfo(" fro batch_num (otf:%d, dma:%d)\n", csi, csi->otf_batch_num, csi->dma_batch_num);

	return 0;
}

static void _csi_dma_detach(struct is_device_csi *csi, int idx_wdma)
{
	struct is_camif_wdma *wdma;

	wdma = csi->wdma[idx_wdma];
	if (!wdma) {
		mcwarn("[WDMA_IDX%d] NO wdma", csi, idx_wdma);
		return;
	}

	csi_hw_s_dma_irq_msk(wdma->regs_ctl, false);
	pablo_free_irq(wdma->irq, csi);

	csi->wdma[idx_wdma] = NULL;
	is_camif_wdma_put(wdma);

	for (int i = 0; i < NFI_TOGGLE_MAX; i++)
		wdma->payload_size[i] = 0;

	mcinfo("[WDMA%d][WDMA_IDX%d] %s\n", csi, wdma->ch, idx_wdma, __func__);
}

static int _csi_dma_attach(struct is_device_csi *csi, int idx_wdma, int wdma_ch_hint)
{
	int ret, wdma_vc;
	struct is_camif_wdma *wdma;
	unsigned long flag;

	spin_lock_irqsave(&csi->dma_seq_slock, flag);
	if (csi->wdma[idx_wdma]) {
		spin_unlock_irqrestore(&csi->dma_seq_slock, flag);
		mcwarn("[WDMA%d] DMA is already attached.", csi, csi->wdma[idx_wdma]->ch);
		return -EBUSY;
	}

	wdma = is_camif_wdma_get(wdma_ch_hint);
	if (!wdma) {
		spin_unlock_irqrestore(&csi->dma_seq_slock, flag);
		merr("[CSI%d] is_camif_wdma_get is failed", csi, csi->otf_info.csi_ch);
		return -ENODEV;
	}

	csi->wdma[idx_wdma] = wdma;
	spin_unlock_irqrestore(&csi->dma_seq_slock, flag);

	csi->wdma_mod[idx_wdma] = is_camif_wdma_module_get(wdma->ch);
	mcinfo("[WDMA%d][WDMA_IDX%d] %s\n", csi, wdma->ch, idx_wdma, __func__);

	for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++) {
		csi_hw_dma_reset(wdma->regs_vc[wdma_vc]);
		csi_hw_s_fro_count(wdma->regs_ctl, 1, wdma_vc); /* reset FRO count */
	}

	ret = pablo_request_irq(wdma->irq, is_isr_csi_dma, wdma->irq_name, 0, csi);
	if (ret) {
		mcerr("[WDMA%d] failed to request IRQ(%d) for DMA#%d : ret(%d)", csi, wdma->ch,
		      wdma->irq, csi->wdma[idx_wdma]->ch, ret);
		goto err_req_irq;
	}
	csi_hw_s_dma_irq_msk(wdma->regs_ctl, true);

	return 0;

err_req_irq:
	csi->wdma[idx_wdma] = NULL;
	is_camif_wdma_put(wdma);

	return ret;
}

static int csi_dma_attach(struct is_device_csi *csi)
{
	int ret;
	int idx_wdma;
	int wdma_ch_hint;
	struct is_sensor_cfg *sensor_cfg = csi->sensor_cfg[csi->nfi_toggle];

	/*
	 * If there is wdma_ch_hint, specific WDMA channel will be selected.
	 * Or, WDMA channel will be selected dynamically.
	 */
	if (sensor_cfg && sensor_cfg->wdma_ch_hint < INIT_WDMA_CH_HINT)
		wdma_ch_hint = sensor_cfg->wdma_ch_hint;
	else
		wdma_ch_hint = csi->wdma_ch_hint;

	for (idx_wdma = 0; idx_wdma < WDMA_MAX(csi); idx_wdma++) {
		ret = _csi_dma_attach(csi, idx_wdma, wdma_ch_hint);
		if (ret && ret != -EBUSY) {
			mcerr("[WDMA%d] failed to call _csi_dma_attach()", csi, idx_wdma);
			goto err_csi_dma_attach;
		}
	}

	return 0;

err_csi_dma_attach:
	while (idx_wdma-- > 0)
		_csi_dma_detach(csi, idx_wdma);

	return ret;
}

static void csi_dma_detach(struct is_device_csi *csi)
{
	int idx_wdma;

	for (idx_wdma = 0; idx_wdma < CSIS_MAX_NUM_DMA_ATTACH; idx_wdma++)
		_csi_dma_detach(csi, idx_wdma);
}

static void csis_check_vc_dma_buf(struct is_device_csi *csi)
{
	u32 idx_wdma, wdma_vc, link_vc;
	struct is_camif_wdma *wdma;
	struct pablo_internal_subdev *i_subdev;
	struct is_device_sensor *sensor = v4l2_get_subdev_hostdata(*csi->subdev);
	struct is_sensor_cfg *sensor_cfg = csi->sensor_cfg[csi->nfi_toggle];
	bool cur_dma_en;

	if (!test_bit(CSIS_START_STREAM, &csi->state))
		return;

	/* default disable dma setting for several virtual ch 0 ~ 7 */
	for (idx_wdma = 0; idx_wdma < WDMA_MAX(csi); idx_wdma++) {
		wdma = csi->wdma[idx_wdma];
		if (!wdma)
			continue;

		for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++) {
			link_vc = sensor_cfg->link_vc[idx_wdma][wdma_vc];

			/* print information DMA on/off */
			cur_dma_en = csi_hw_g_output_cur_dma_enable(wdma->regs_vc[wdma_vc]);
			if (csi->pre_dma_enable[idx_wdma][wdma_vc] != cur_dma_en &&
			    !sensor->dma_output[link_vc].hint) {
				mcinfo("[WDMA%d][VC%d][F%d] %s\n", csi, wdma->ch, wdma_vc,
				       atomic_read(&csi->fcount), (cur_dma_en ? "on" : "off"));

				csi->pre_dma_enable[idx_wdma][wdma_vc] = cur_dma_en;
			}

			/*
			 * When current VC DMA uses internal DMA buffer,
			 * it cannot be enabled by itself since current DMA is being disabled.
			 * So, Enable it here by using link event.
			 */
			i_subdev = &csi->i_subdev[csi->nfi_toggle][idx_wdma][wdma_vc];
			if (INTERNAL_BUF_ONLY(i_subdev, csi, idx_wdma, wdma_vc) && !cur_dma_en)
				csis_s_vc_dma_internal(csi, i_subdev, idx_wdma, wdma_vc,
						       csi->nfi_toggle);
		}
	}
}

static inline void csi_s_buf_addr_internal(
	struct is_device_csi *csi, struct is_frame *frame, u32 idx_wdma, u32 wdma_vc, bool setb)
{
	struct is_camif_wdma *wdma = csi->wdma[idx_wdma];

	if (!wdma) {
		mcerr("[WDMA_IDX%d][VC%d] wdma is NULL", csi, idx_wdma, wdma_vc);
		return;
	}

	if (setb)
		csi_hw_s_dma_addr_setb(wdma->regs_vc[wdma_vc], frame->dvaddr_buffer[0]);
	else
		csi_hw_s_dma_addr(wdma->regs_vc[wdma_vc], wdma_vc, 0, frame->dvaddr_buffer[0]);
}

static inline void csi_s_output_dma(struct is_device_csi *csi, u32 idx_wdma, u32 wdma_vc,
				    bool enable, bool force)
{
	struct is_camif_wdma *wdma = csi->wdma[idx_wdma];

	if (!wdma) {
		merr("[CSI%d][DMA%d][VC%d] wdma is NULL", csi, csi->otf_info.csi_ch, idx_wdma,
		     wdma_vc);
		return;
	}

	csi_hw_s_output_dma(wdma->regs_vc[wdma_vc], wdma_vc, enable, force);
}

/* Internal only */
static void csis_s_vc_dma_internal(struct is_device_csi *csi, struct pablo_internal_subdev *sd,
				   u32 idx_wdma, u32 wdma_vc, bool setb)
{
	struct is_framemgr *framemgr;
	struct is_frame *frame_curr, *frame_next;
	unsigned long flags;

	framemgr = GET_SUBDEV_I_FRAMEMGR(sd);

	FIMC_BUG_VOID(!framemgr);

	framemgr_e_barrier_irqs(framemgr, 0, flags);

	/* Put current frame into tail of FREE list. */
	frame_curr = peek_frame(framemgr, FS_REQUEST);
	if (frame_curr)
		trans_frame(framemgr, frame_curr, FS_FREE);

	/* Get next frame from the head of FREE list. */
	frame_next = peek_frame(framemgr, FS_FREE);
	if (!frame_next) {
		framemgr_x_barrier_irqr(framemgr, 0, flags);
		mcerr("[WDMA_IDX%d][VC%d] No free frame for next", csi, idx_wdma, wdma_vc);
		csi_s_output_dma(csi, idx_wdma, wdma_vc, false, true);
		return;
	}

	csi_s_buf_addr_internal(csi, frame_next, idx_wdma, wdma_vc, setb);
	if (CHECK_NFI_WA_DMA_OFF_TO_ON(csi, idx_wdma, wdma_vc))
		csi_s_buf_addr_internal(csi, frame_next, idx_wdma, wdma_vc, !setb);

	csi_s_output_dma(csi, idx_wdma, wdma_vc, true, false);
	trans_frame(framemgr, frame_next, FS_REQUEST);

	framemgr_x_barrier_irqr(framemgr, 0, flags);

	mdbg_common(is_get_debug_param(IS_DEBUG_PARAM_CSI), "[%d][CSI%d][VC%d]",
		    "[%s]%s internal dva %pad\n", csi->instance,
		    csi->otf_info.csi_ch, wdma_vc, sd->name, setb ? "SETB" : "SETA",
		    &frame_next->dvaddr_buffer[0]);
}

static void csis_s_vc_dma_internals(struct is_device_csi *csi,
				    struct pablo_internal_subdev (*arr_sd)[DMA_VIRTUAL_CH_MAX],
				    bool setb, int dma_num)
{
	int idx_wdma, wdma_vc;
	struct pablo_internal_subdev *i_subdev;

	/* dma setting for several virtual ch */
	for (idx_wdma = 0; idx_wdma < dma_num; idx_wdma++) {
		for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++) {
			i_subdev = &arr_sd[idx_wdma][wdma_vc];
			if (INTERNAL_BUF_ONLY(i_subdev, csi, idx_wdma, wdma_vc))
				csis_s_vc_dma_internal(csi, i_subdev, idx_wdma, wdma_vc, setb);
		}
	}
}

static inline void csi_s_frameptr(struct is_device_csi *csi, u32 idx_wdma, u32 wdma_vc, bool clear)
{
	struct is_camif_wdma *wdma;
	u32 frameptr;

	/*
	 * Moving DMA frameptr is required for below two scenarios.
	 * case 1) Frame ID decoder based FRO
	 * case 2) CSIS link FRO
	 */
	if (!csi->f_id_dec && csi->otf_batch_num < 2)
		return;

	/* Moving DMA frameptr is available only for VC0 */
	if (wdma_vc != DMA_VIRTUAL_CH_0)
		return;

	wdma = csi->wdma[idx_wdma];
	if (!wdma) {
		mcerr("[WDMA_IDX%d][VC%d] wdma is NULL", csi, idx_wdma, wdma_vc);
		return;
	}

	frameptr = atomic_inc_return(&csi->bufring_cnt) % BUF_SWAP_CNT;
	frameptr *= csi->dma_batch_num;

	csi_hw_s_frameptr(wdma->regs_vc[wdma_vc], wdma_vc, frameptr, clear);
}

static void csis_s_vc_dma_dummy_buf(struct is_device_csi *csi, struct pablo_internal_subdev *sd,
				u32 idx_wdma, u32 wdma_vc)
{
	struct pablo_dummy_buf *pdb = pablo_dummy_buf_get();
	struct is_camif_wdma *wdma;
	struct is_framemgr *framemgr;
	struct is_frame *frame;
	u32 b_i, frameptr;
	dma_addr_t dva;

	if (test_bit(PABLO_SUBDEV_ALLOC, &pdb->sd.state))
		sd = &pdb->sd;

	wdma = csi->wdma[idx_wdma];
	framemgr = GET_SUBDEV_I_FRAMEMGR(sd);

	FIMC_BUG_VOID(!framemgr);

	csi_s_frameptr(csi, idx_wdma, wdma_vc, false);
	if (csi->dma_batch_num > 1)
		frameptr = csi->dma_batch_num * (atomic_read(&csi->bufring_cnt) % BUF_SWAP_CNT);
	else
		frameptr = csi_hw_g_cur_frameseq_stat(wdma->regs_vc[wdma_vc]) % BUF_SWAP_CNT;

	for (b_i = 0; b_i < csi->dma_batch_num; b_i++) {
		frame = &framemgr->frames[0];
		dva = frame->dvaddr_buffer[0];

		csi_hw_s_dma_addr_setb(wdma->regs_vc[wdma_vc], dva);
		csi_hw_s_dma_addr(wdma->regs_vc[wdma_vc], wdma_vc, b_i + frameptr, dva);

		mdbg_common(is_get_debug_param(IS_DEBUG_PARAM_CSI), "[%d][CSI%d][WDMA%d][VC%d]",
			    " dummybuf:[I%d]%s dva %pad\n", csi->instance, csi->otf_info.csi_ch,
			    wdma->ch, wdma_vc, b_i + frameptr, csi->nfi_toggle ? "SETB" : "SETA",
			    &dva);

		if (wdma_vc == DMA_VIRTUAL_CH_0 && (sd->sbwc_type & COMP))
			csi_hw_s_dma_header_addr(wdma->regs_ctl, b_i + frameptr, dva);
	}
}

static u32 g_print_cnt;
static inline void csi_check_gtask(struct is_device_sensor *sensor,
				   struct is_device_csi *csi)
{
	struct is_group *grp = &sensor->group_sensor;
	struct is_group_task *gtask;
	u32 gid;

	/**
	 * When there is no pending request from user,
	 * next hw_shot would be INTERNAL_SHOT which makes frame drop.
	 */

	if (likely(grp->smp_trigger.count < grp->asyn_shots)) {
		g_print_cnt = 0;
		return;
	}

	if (((g_print_cnt % LOG_INTERVAL_OF_DROPS)) &&
	    (g_print_cnt > LOG_INTERVAL_OF_DROPS))
		goto skip_print;

	/* Sensor OTF group */
	gid = grp->id;
	gtask = get_group_task(gid);

	mcinfo("  GP%d(res %d, rcnt %d, scnt %d) fcount %d pcount %d\n", csi,
	       gid, gtask->smp_resource.count, atomic_read(&grp->rcount),
	       atomic_read(&grp->scount), sensor->fcount, grp->pcount);

	/* Other M2M group */
	grp = grp->gnext;
	while (grp) {
		gid = grp->id;
		gtask = get_group_task(gid);

		mcinfo(" GP%d(res %d, rcnt %d, scnt %d)\n", csi, gid,
		       gtask->smp_resource.count, atomic_read(&grp->rcount),
		       atomic_read(&grp->scount));

		grp = grp->gnext;
	}

skip_print:
	g_print_cnt++;
}

static inline void csi_trigger_gtask(struct is_device_sensor *sensor,
				     struct is_device_csi *csi)
{
	struct is_group *grp = &sensor->group_sensor;
	u32 fcount = sensor->fcount;
	u32 gap = grp->init_shots + grp->asyn_shots;

	/* Update sensor_fcount for next shot */
	if (fcount + gap > atomic_read(&grp->sensor_fcount))
		atomic_set(&grp->sensor_fcount, fcount + gap);

	if (grp->smp_trigger.count < grp->asyn_shots) {
		dbg("%s:[F%d] up(smp_trigger(%d))\n",
			__func__, fcount, grp->smp_trigger.count);
		up(&grp->smp_trigger);
	}
}

static inline void csi_frame_start_inline(struct is_device_csi *csi, ulong fs_bits)
{
	u32 inc = 1;
	u32 fcount;
	struct v4l2_subdev *sd;
	struct is_device_sensor *sensor;
	u32 hashkey, hashkey_1, hashkey_2;
	u32 index;
	u32 hw_frame_id[2] = { 0, 0 };
	u64 timestamp;
	u64 timestampboot;

	/* frame start interrupt */
	csi->sw_checker = EXPECT_FRAME_END;
	atomic_set(&csi->vvalid, 1);

	if (!test_bit(CSI_VIRTUAL_CH_0, &fs_bits))
		return;

	if (!csi->f_id_dec) {
		int cur_hw_fcount, diff;

		cur_hw_fcount = csi_hw_g_fcount(csi->base_reg, CSI_VIRTUAL_CH_0);
		fcount = atomic_read(&csi->fcount);

		diff = cur_hw_fcount - csi->hw_fcount;
		if (unlikely(diff > 1)) {
			mcwarn("fcount is increased (%d->%d)", csi, fcount, fcount + diff);
			inc = diff;
		}

		csi->hw_fcount = cur_hw_fcount;

		/* SW FRO: start interrupt have to be called only once per batch number  */
		if (csi->otf_batch_num > 1) {
			if ((cur_hw_fcount % csi->otf_batch_num) != 1)
				return;
		}
	}

	fcount = atomic_add_return(inc, &csi->fcount);

	dbg_isr(1, "[F%d] S\n", csi, fcount);

	sd = *csi->subdev;
	sensor = v4l2_get_subdev_hostdata(sd);
	if (!sensor) {
		err("sensor is NULL");
		return;
	}

	/*
	 * Sometimes, frame->fcount is bigger than sensor->fcount if gtask is delayed.
	 * hashkey_1~2 is to prenvet reverse timestamp.
	 */
	sensor->fcount = fcount;
	hashkey = fcount % IS_TIMESTAMP_HASH_KEY;
	hashkey_1 = (fcount + 1) % IS_TIMESTAMP_HASH_KEY;
	hashkey_2 = (fcount + 2) % IS_TIMESTAMP_HASH_KEY;

	timestamp = ktime_get_ns();
	timestampboot = ktime_get_boottime_ns();
	sensor->timestamp[hashkey] = timestamp;
	sensor->timestamp[hashkey_1] = timestamp;
	sensor->timestamp[hashkey_2] = timestamp;
	sensor->timestampboot[hashkey] = timestampboot;
	sensor->timestampboot[hashkey_1] = timestampboot;
	sensor->timestampboot[hashkey_2] = timestampboot;

	index = fcount % DEBUG_FRAME_COUNT;
	csi->debug_info[index].fcount = fcount;
	csi->debug_info[index].instance = csi->instance;
	csi->debug_info[index].cpuid[DEBUG_POINT_FRAME_START] = raw_smp_processor_id();
	csi->debug_info[index].time[DEBUG_POINT_FRAME_START] = cpu_clock(raw_smp_processor_id());

	v4l2_subdev_notify(sd, CSIS_NOTIFY_VSYNC, &fcount);

	/* check all virtual channel's dma */
	csis_check_vc_dma_buf(csi);

	v4l2_subdev_notify(sd, CSIS_NOTIFY_FSTART, &fcount);
	clear_bit(IS_SENSOR_WAIT_STREAMING, &sensor->state);

	csi_check_gtask(sensor, csi);

	if (csi->f_id_dec) {
		struct is_camif_wdma_module *wdma_mod;

		wdma_mod = csi->wdma_mod[CSI_OTF_OUT_SINGLE];
		if (!wdma_mod) {
			mcerr(" wdma_mod is NULL", csi);
			return;
		}

		/* after increase fcount */
		csi_hw_g_dma_common_frame_id(wdma_mod->regs, csi->dma_batch_num, hw_frame_id);
		sensor->frame_id[hashkey] = ((u64)hw_frame_id[1] << 32) | (u64)hw_frame_id[0];
	}

	csi->dq_toggle = csi->nfi_toggle_end_intr;
}

static inline void csi_frame_line_inline(struct is_device_csi *csi)
{
	dbg_isr(1, "[F%d] L\n", csi, atomic_read(&csi->fcount));
	/* frame line interrupt */
	tasklet_schedule(&csi->tasklet_csis_line);
}

static inline void csi_frame_end_emul(struct is_device_csi *csi)
{
	struct is_core *core = is_get_is_core();
	struct is_hardware *hw = &core->hardware;
	struct is_device_sensor *device;
	struct is_group *group;

	if (hw->fake_otf_frame_end) {
		device = container_of(csi->subdev, struct is_device_sensor, subdev_csi);
		group = &device->group_sensor;
		hw->fake_otf_frame_end(group->hw_slot_id, group->instance);
	}
}

static inline void csi_frame_end_inline(struct is_device_csi *csi, ulong fe_bits)
{
	struct is_device_sensor *sensor;
	struct pablo_camif_otf_info *otf_info;
	int fcount = atomic_read(&csi->fcount);
	int index;

	sensor = v4l2_get_subdev_hostdata(*(csi->subdev));
	if (!sensor) {
		err("sensor is NULL");
		return;
	}

	/* frame end interrupt */
	csi->sw_checker = EXPECT_FRAME_START;
	atomic_set(&csi->vvalid, 0);

	otf_info = &csi->otf_info;
	if (otf_info->req_otf_out_num != otf_info->act_otf_out_num)
		tasklet_schedule(&csi->tasklet_csis_otf_cfg);

	if (!test_bit(CSI_VIRTUAL_CH_0, &fe_bits))
		return;

	if (!csi->f_id_dec) {
		int chain_fcount, diff;

		/* SW FRO: end interrupt have to be called only once per batch number  */
		if (csi->otf_batch_num > 1) {
			if ((csi->hw_fcount % csi->otf_batch_num) != 0)
				return;
		}

		chain_fcount = atomic_read(&csi->chain_fcount);
		diff = chain_fcount - fcount;
		if (unlikely(diff > 1)) {
			mcwarn("fcount is increased (%d->%d)", csi, fcount, fcount + diff);
			atomic_add(diff, &csi->fcount);
		}
	}

	dbg_isr(1, "[F%d] E\n", csi, fcount);

	atomic_set(&csi->vblank_count, fcount);
	v4l2_subdev_notify(*csi->subdev, CSIS_NOTIFY_VBLANK, &fcount);

	tasklet_schedule(&csi->tasklet_csis_end);

	csi_trigger_gtask(sensor, csi);

	index = fcount % DEBUG_FRAME_COUNT;
	csi->debug_info[index].cpuid[DEBUG_POINT_FRAME_END] = raw_smp_processor_id();
	csi->debug_info[index].time[DEBUG_POINT_FRAME_END] = cpu_clock(raw_smp_processor_id());
}

void csi_emulate_irq(u32 instance, u32 vvalid)
{
	struct is_device_ischain *ischain = is_get_ischain_device(instance);
	struct is_device_sensor *sensor;
	struct is_device_csi *csi;

	FIMC_BUG_VOID(!ischain);

	sensor = ischain->sensor;
	if (!sensor || !sensor->subdev_csi) {
		merr("csi is NULL", ischain);
		return;
	}

	csi = (struct is_device_csi *)v4l2_get_subdevdata(sensor->subdev_csi);

	switch (vvalid) {
	case V_BLANK:
		csi_frame_end_inline(csi, BIT_MASK(CSI_VIRTUAL_CH_0));
		break;
	case V_VALID:
		csi_frame_start_inline(csi, BIT_MASK(CSI_VIRTUAL_CH_0));
		break;
	default:
		/* Nothing to do */
		break;
	}
}

static inline dma_addr_t csi_get_dva(struct is_frame *frame, int idx, int link_vc)
{
	return frame->dva_ssvc[link_vc][idx];
}

static inline u32 csi_calc_sbwc_payload_size(struct is_device_csi *csi,
					     struct is_sensor_cfg *sensor_cfg, u32 idx_wdma,
					     u32 wdma_vc, u32 sbwc_type)
{
	u32 stride, width, height, bpp, link_vc;

	link_vc = sensor_cfg->link_vc[idx_wdma][wdma_vc];
	width = sensor_cfg->width;
	height = sensor_cfg->height;
	bpp = csi_hw_g_bpp(sensor_cfg->input[link_vc].hwformat);

	stride = csi_hw_g_img_stride_sbwc_on(width, bpp, sbwc_type);

	return stride * height;
}

static inline void csi_s_buf_addr(struct is_device_csi *csi, struct is_frame *frame, u32 idx_wdma,
				  u32 wdma_vc)
{
	struct is_camif_wdma *wdma = csi->wdma[idx_wdma];
	int i = 0;
	u32 num_buffers, frameptr;
	u32 sbwc_type = csi->sensor_cfg[csi->nfi_toggle]->sbwc_type;
	dma_addr_t dvaddr;

	FIMC_BUG_VOID(!frame);

	if (!wdma) {
		merr("[CSI%d] wdma is NULL", csi, csi->otf_info.csi_ch);
		return;
	}

	if (csi->f_id_dec)
		num_buffers = csi->dma_batch_num;
	else
		num_buffers = frame->num_buffers;

	if (num_buffers > 1)
		frameptr = num_buffers * (atomic_read(&csi->bufring_cnt) % BUF_SWAP_CNT);
	else
		frameptr = csi_hw_g_cur_frameseq_stat(wdma->regs_vc[wdma_vc]) % BUF_SWAP_CNT;

	do {
		dvaddr = csi_get_dva(
			frame, i, csi->sensor_cfg[csi->nfi_toggle]->link_vc[idx_wdma][wdma_vc]);
		if (!dvaddr) {
			mcinfo("[WDMA%d][VC%d] dvaddr is null\n", csi, wdma->ch, wdma_vc);
			continue;
		}

		if (csi->nfi_toggle) {
			csi_hw_s_dma_addr_setb(wdma->regs_vc[wdma_vc], dvaddr);
			if (CHECK_NFI_WA_DMA_OFF_TO_ON(csi, idx_wdma, wdma_vc))
				csi_hw_s_dma_addr(wdma->regs_vc[wdma_vc], wdma_vc, i + frameptr,
						  dvaddr);
		} else {
			csi_hw_s_dma_addr(wdma->regs_vc[wdma_vc], wdma_vc, i + frameptr, dvaddr);
			if (CHECK_NFI_WA_DMA_OFF_TO_ON(csi, idx_wdma, wdma_vc))
				csi_hw_s_dma_addr_setb(wdma->regs_vc[wdma_vc], dvaddr);
		}

		mdbg_common(is_get_debug_param(IS_DEBUG_PARAM_CSI), "[%d][CSI%d][WDMA%d][VC%d]",
			" [I%d]%s dva %pad\n", csi->instance, csi->otf_info.csi_ch, wdma->ch,
			wdma_vc, i + frameptr, csi->nfi_toggle ? "SETB" : "SETA", &dvaddr);

		/* VC0 only has SBWC configuration */
		if (wdma_vc == DMA_VIRTUAL_CH_0 && sbwc_type) {
			if (!wdma->payload_size[csi->nfi_toggle])
				wdma->payload_size[csi->nfi_toggle] = csi_calc_sbwc_payload_size(
					csi, csi->sensor_cfg[csi->nfi_toggle], idx_wdma,
					DMA_VIRTUAL_CH_0, sbwc_type);

			dvaddr += wdma->payload_size[csi->nfi_toggle];
			if (csi->nfi_toggle)
				csi_hw_s_dma_header_addr_setb(wdma->regs_ctl, dvaddr);
			else
				csi_hw_s_dma_header_addr(wdma->regs_ctl, i + frameptr, dvaddr);
		}

	} while (++i < num_buffers);
}

static inline int csi_g_otf_ch(struct pablo_camif_otf_info *otf_info, struct is_group *group,
			       unsigned int dma_num)
{
	struct is_group *child;
	u32 otf_ch = 0;

	/* Single bayer out or Long bayer out on AEB mode */
	child = group->child;
	if (child && child->slot == GROUP_SLOT_PAF) {
		otf_ch = child->id > GROUP_ID_PAF0 ?
				child->id - GROUP_ID_PAF0 : 0;
		if (otf_ch >= MAX_NUM_CSIS_OTF_CH)
			goto err;
	}

	otf_info->otf_out_ch[CAMIF_OTF_OUT_SINGLE] = otf_ch;
	otf_info->otf_out_num = 1;

	/* Short / Mid bayer out on AEB mode */
	child = group->pnext;
	while (child && child->slot == GROUP_SLOT_PAF) {
		otf_ch = child->id > GROUP_ID_PAF0 ?
				child->id - GROUP_ID_PAF0 : 0;
		if (otf_ch >= MAX_NUM_CSIS_OTF_CH)
			goto err;

		otf_info->otf_out_ch[CAMIF_OTF_OUT_SHORT] = otf_ch;
		otf_info->otf_out_num++;

		child = child->pnext;
	}

	return 0;
err:
	otf_info->otf_out_num = 0;
	return -EINVAL;
}

static inline void csi_g_otf_lc(struct pablo_camif_otf_info *otf_info,
				struct is_sensor_cfg *sensor_cfg, unsigned long state)
{
	u32 otf_ch;

	memset(otf_info->link_vc, 0, sizeof(otf_info->link_vc));
	memset(otf_info->otf_lc, 0, sizeof(otf_info->otf_lc));

	for (otf_ch = CAMIF_OTF_OUT_SINGLE; otf_ch < otf_info->otf_out_num; otf_ch++) {
		otf_info->otf_lc[otf_ch][CAMIF_VC_IMG] = 0xf;
		otf_info->otf_lc[otf_ch][CAMIF_VC_HPD] = 0xf;
		otf_info->otf_lc[otf_ch][CAMIF_VC_VPD] = 0xf;
		otf_info->otf_lc[otf_ch][CAMIF_VC_EMB] = 0xf;

		otf_info->link_vc[otf_ch][CAMIF_VC_IMG] = sensor_cfg->img_vc[otf_ch];

		/* Disable pdp mux in sensor only test*/
		if (!test_bit(IS_SENSOR_ONLY, &state))
			otf_info->otf_lc[otf_ch][CAMIF_VC_IMG] =
				otf_info->link_vc[otf_ch][CAMIF_VC_IMG] % CSIS_OTF_CH_LC_NUM;

		if (sensor_cfg->hpd_vc[otf_ch]) {
			otf_info->link_vc[otf_ch][CAMIF_VC_HPD] = sensor_cfg->hpd_vc[otf_ch];
			otf_info->otf_lc[otf_ch][CAMIF_VC_HPD] =
				otf_info->link_vc[otf_ch][CAMIF_VC_HPD] % CSIS_OTF_CH_LC_NUM;
		}

		if (sensor_cfg->vpd_vc[otf_ch]) {
			otf_info->link_vc[otf_ch][CAMIF_VC_VPD] = sensor_cfg->vpd_vc[otf_ch];
			otf_info->otf_lc[otf_ch][CAMIF_VC_VPD] =
				otf_info->link_vc[otf_ch][CAMIF_VC_VPD] % CSIS_OTF_CH_LC_NUM;
		}

		if (sensor_cfg->emb_vc[otf_ch]) {
			otf_info->link_vc[otf_ch][CAMIF_VC_EMB] = sensor_cfg->emb_vc[otf_ch];
			otf_info->otf_lc[otf_ch][CAMIF_VC_EMB] =
				otf_info->link_vc[otf_ch][CAMIF_VC_EMB] % CSIS_OTF_CH_LC_NUM;
		}
	}
}

static void csi_debug_otf(struct is_group *group, struct is_device_csi *csi)
{
	struct is_core *core;
	struct is_device_sensor *sensor;

	sensor = v4l2_get_subdev_hostdata(*csi->subdev);
	if (!sensor) {
		err("failed to get sensor");
		return;
	}
	core = sensor->private_data;

	is_hardware_debug_otf(&core->hardware, group);
}

static void csi_set_config_link(struct is_device_csi *csi, struct is_sensor_cfg *sensor_cfg)
{
	u32 link_vc, long_img_vc;
	u32 max_vc = (sensor_cfg->interleave_mode == CSI_MODE_CH0_ONLY) ? 0 : sensor_cfg->max_vc;
	struct is_vci_config *input;
	struct is_vci_config *input_long_img;

	CALL_CSI_HW_OPS(csi, reset_isp_config, csi->base_reg);

	long_img_vc = sensor_cfg->img_vc[CSI_OTF_OUT_LONG];
	input_long_img = &sensor_cfg->input[long_img_vc];

	for (link_vc = CSI_VIRTUAL_CH_0; link_vc <= max_vc; link_vc++) {
		input = &sensor_cfg->input[link_vc];
		if (input->hwformat == HW_FORMAT_UNKNOWN)
			continue;

		csi_hw_s_config(
			csi->base_reg, link_vc, input, input->width, input->height, csi->potf);

		if (input->data == DATA_EMB && input->map == input_long_img->map) {
			CALL_CSI_HW_OPS(csi, set_emb_lc, csi->emb_lc_reg, link_vc);
			mcinfo("[NFI][VC%d] EMB LC for NFI DEC\n", csi, link_vc);
		}

		mcinfo("[VC%d] IN size %dx%d format 0x%x\n", csi, link_vc, input->width,
			input->height, input->extformat);
	}
}

static inline bool need_scaler(struct is_sensor_cfg *sensor_cfg, u32 idx_wdma)
{
	u32 in_w = sensor_cfg->input[CSI_VIRTUAL_CH_0].width;
	u32 out_w = sensor_cfg->output[idx_wdma][CSI_VIRTUAL_CH_0].width;

	if (out_w && in_w > out_w)
		return true;

	return false;
}

static inline void csi_s_dma_input_mux(struct is_device_csi *csi, struct is_sensor_cfg *sensor_cfg,
				       struct is_camif_wdma *wdma, int idx_wdma)
{
	struct pablo_camif_otf_info *otf_info = &csi->otf_info;
	struct csis_dma_mux_info dmi = {
		.scaler_en = false,
		.mux_val = 0,
		.scaler_type = CSIS_SCALER_TYPE_NONE,
	};
	char name[IS_STR_LEN];
	int len = 0;

	if (!wdma->regs_mux)
		return;

	dmi.csi_ch = otf_info->csi_ch;
	dmi.wdma_ch = wdma->ch;
	dmi.otf_out_id = sensor_cfg->otf_out_id[idx_wdma];
	dmi.otf_ch = otf_info->otf_out_ch[dmi.otf_out_id];
	dmi.scaler_en = need_scaler(sensor_cfg, idx_wdma);

	if (dmi.scaler_en) {
		if (csi->mcb && sensor_cfg->mcb_mode != MCB_MODE_BYPASS) {
			dmi.scaler_type = CSIS_SCALER_TYPE_MCB;
			dmi.mux_val = csi->mcb->dma_mux_val;
			len = scnprintf(name, sizeof(name), "MCB%d->", csi->mcb->id);
		}

		if (csi->bns && sensor_cfg->hw_bns > HW_BNS_1_0) {
			dmi.scaler_type = CSIS_SCALER_TYPE_BNS;
			dmi.mux_val = csi->bns->dma_mux_val;
			scnprintf(name + len, sizeof(name) - len, "BNS->");
		}
	}

	csi_hw_s_dma_input_mux(wdma->regs_mux, &dmi);

	mcinfo("OTF%d->%sWDMA%d\n", csi, dmi.otf_ch, name, dmi.wdma_ch);
}

static inline bool csi_get_pack(struct is_vci_config *vci_config,
				struct sensor_dma_output *dma_output)
{
	bool pack;

	/* internal buffer */
	if (vci_config->type) {
		if ((vci_config->type == VC_TAILPDAF) || (vci_config->type == VC_VPDAF))
			pack = (CHECK_PACKED_EN(vci_config->extformat));
		else
			pack = true;

		return pack;
	}

	/* external buffer */
	switch (dma_output->fmt.pixelformat) {
	case V4L2_PIX_FMT_SGRBG8:
	case V4L2_PIX_FMT_SBGGR8:
		pack = true;
		break;
	case V4L2_PIX_FMT_SBGGR10:
	case V4L2_PIX_FMT_SBGGR12:
	case V4L2_PIX_FMT_SBGGR16:
		pack = false;
		break;
	case V4L2_PIX_FMT_SBGGR10P:
	case V4L2_PIX_FMT_SBGGR12P:
		pack = true;
		break;
	default:
		pack = true;
		break;
	}

	return pack;
}

static inline void csi_s_config_dma(struct is_device_csi *csi, struct is_sensor_cfg *sensor_cfg,
				    struct pablo_internal_subdev (*arr_sd)[DMA_VIRTUAL_CH_MAX])
{
	int wdma_ch, idx_wdma, wdma_vc, link_vc;
	struct is_camif_wdma *wdma;
	struct is_camif_wdma_module *wdma_mod;
	struct is_device_sensor *sensor = v4l2_get_subdev_hostdata(*csi->subdev);
	struct is_vci_config *vci_config;
	bool pack;
	u32 sbwc_type = sensor_cfg->sbwc_type;
	/*
	 * CSIS WDMA input mux
	 * Recommended sequence: DMA path select --> DMA config
	 */

	FIMC_BUG_VOID(!sensor_cfg);

	for (idx_wdma = 0; idx_wdma < sensor_cfg->dma_num; idx_wdma++) {
		wdma = csi->wdma[idx_wdma];
		if (!wdma)
			continue;

		wdma_ch = wdma->ch;

		wdma_mod = csi->wdma_mod[idx_wdma];
		if (!wdma_mod) {
			mcerr("[WDMA%d] Failed to get wdma_module", csi, wdma_ch);
			return;
		}

		csi_s_dma_input_mux(csi, sensor_cfg, wdma, idx_wdma);

		/* SBWC only supports DMA VC0 out channel */
		if (!idx_wdma && sbwc_type)
			csi_hw_s_dma_common_sbwc_ch(wdma_mod->regs, wdma_ch);

		for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++) {
			vci_config = &sensor_cfg->output[idx_wdma][wdma_vc];
			if (vci_config->hwformat == HW_FORMAT_UNKNOWN)
				continue;

			link_vc = sensor_cfg->link_vc[idx_wdma][wdma_vc];
			pack = csi_get_pack(vci_config, &sensor->dma_output[link_vc]);

			csi_hw_s_config_dma(wdma->regs_ctl, wdma->regs_vc[wdma_vc], wdma_vc,
					    vci_config, pack, sbwc_type);

			mcinfo("[LinkVC%d][WDMA%d][VC%d] OUT size %dx%d stride %d format 0x%x SBWC %s\n",
			       csi, link_vc, wdma_ch, wdma_vc, vci_config->width,
			       vci_config->height, vci_config->stride, vci_config->extformat,
			       csi_hw_g_dma_sbwc_name(wdma->regs_ctl));

			/* vc: determine for vc0 img format for otf path */
			csi_hw_s_config_dma_cmn(wdma->regs_ctl, wdma_vc,
						csi->potf || CHECK_POTF_EN(vci_config->extformat));

			/* When intentionally toggling the pd buffer for AI AF, a log storm occurs. hint to skip this */
			if (sensor_cfg->input[link_vc].data == DATA_HPD &&
			    (vci_config->type == VC_NOTHING || vci_config->type == VC_DUMMY))
				sensor->dma_output[link_vc].hint = 1;
			else
				sensor->dma_output[link_vc].hint = 0;
		}
	}
}

static struct is_framemgr *csis_get_vc_framemgr(struct is_device_csi *csi, u32 idx_wdma,
						u32 wdma_vc)
{
	struct pablo_internal_subdev *i_subdev;

	if (wdma_vc >= DMA_VIRTUAL_CH_MAX) {
		err("VC(%d of %d) is out-of-range", wdma_vc, DMA_VIRTUAL_CH_MAX);
		return NULL;
	}

	i_subdev = &csi->i_subdev[csi->dq_toggle][idx_wdma][wdma_vc];
	if (INTERNAL_BUF_ONLY(i_subdev, csi, idx_wdma, wdma_vc))
		return GET_SUBDEV_I_FRAMEMGR(i_subdev);

	return NULL;
}

static void csi_dma_tag(struct v4l2_subdev *subdev, struct is_device_csi *csi,
			struct is_framemgr *framemgr, u32 idx_wdma, u32 wdma_vc)
{
	u32 actuator_position;
	unsigned int data_type, vc_type;
	struct is_vci_config *output;
	struct is_frame *frame = NULL;
	struct pablo_internal_subdev *i_subdev = &csi->i_subdev[csi->dq_toggle][idx_wdma][wdma_vc];
	struct is_device_sensor *device = v4l2_get_subdev_hostdata(subdev);
	struct is_sensor_interface *itf = is_sensor_get_sensor_interface(device);

	if (!INTERNAL_BUF_ONLY(i_subdev, csi, idx_wdma, wdma_vc))
		return;

	frame = peek_frame_tail(framemgr, FS_FREE);
	if (!frame)
		return;

	mdbgd_front("%s, %s = %d\n", csi, __func__, i_subdev->name, frame->fcount);

	output = &csi->sensor_cfg[csi->nfi_toggle]->output[idx_wdma][wdma_vc];
	vc_type = output->type;
	if (vc_type == VC_EMBEDDED) {
		data_type = CSIS_NOTIFY_DMA_END_VC_EMBEDDED;
	} else if ((vc_type == VC_TAILPDAF) || (vc_type == VC_VPDAF)) {
		/* This dump is for tuning. */
		itf->actuator_itf_ops.get_cur_frame_position(itf, &actuator_position);
		pablo_blob_pd_dump(is_debug_get()->blob_pd, frame, "CSI%d_TYPE%d_F%d_%d_%d_%d",
				   csi->device_id, output->type, frame->fcount, output->width,
				   output->height, actuator_position);

		return;
	} else {
		return;
	}

	v4l2_subdev_notify(subdev, data_type, frame);
}

static void csi_err_check(struct is_device_csi *csi, ulong *err_id)
{
	int link_vc, err, idx_wdma, wdma_vc;
	struct is_device_sensor *sensor;
	struct is_camif_wdma *wdma;
	unsigned long prev_err_flag = 0;
	u32 fcount = atomic_read(&csi->fcount);
	bool err_report = false;
	struct is_device_sensor *device = NULL;

	device = container_of(csi->subdev, struct is_device_sensor, subdev_csi);

	/* 1. Check error */
	for (link_vc = CSI_VIRTUAL_CH_0; link_vc < CSI_VIRTUAL_CH_MAX; link_vc++)
		prev_err_flag |= csi->error_id[link_vc];

	/* 2. If err occurs first in 1 frame, request DMA abort */
	if (!prev_err_flag) {
		for (idx_wdma = 0; idx_wdma < WDMA_MAX(csi); idx_wdma++) {
			wdma = csi->wdma[idx_wdma];

			if (wdma)
				csi_hw_s_control(wdma->regs_ctl, CSIS_CTRL_DMA_ABORT_REQ, true);
			else
				mwarn("[CSI%d] wdma is NULL", csi, csi->otf_info.csi_ch);
		}
	}

	/* 3. Cumulative error */
	for (link_vc = CSI_VIRTUAL_CH_0; link_vc < CSI_VIRTUAL_CH_MAX; link_vc++)
		csi->error_id[link_vc] |= err_id[link_vc];

	/* 4. VC ch0 only exception case */
	err = find_first_bit(&err_id[CSI_VIRTUAL_CH_0], CSIS_ERR_END);
	while (err < CSIS_ERR_END) {
		switch (err) {
		case CSIS_ERR_LOST_FE_VC:
			/* 1. disable next dma */
			csi_linkvc_to_dmavc(csi, CSI_VIRTUAL_CH_0, &idx_wdma, &wdma_vc);
			csi_s_output_dma(csi, idx_wdma, DMA_VIRTUAL_CH_0, false, true);
			/* 2. schedule the end tasklet */
			csi_frame_end_inline(csi, BIT_MASK(CSI_VIRTUAL_CH_0));
			/* 3. increase the sensor fcount */
			/* 4. schedule the start tasklet */
			csi_frame_start_inline(csi, BIT_MASK(CSI_VIRTUAL_CH_0));
			break;
		case CSIS_ERR_LOST_FS_VC:
			/* disable next dma */
			csi_linkvc_to_dmavc(csi, CSI_VIRTUAL_CH_0, &idx_wdma, &wdma_vc);
			csi_s_output_dma(csi, idx_wdma, DMA_VIRTUAL_CH_0, false, true);
			break;
		case CSIS_ERR_CRC:
		case CSIS_ERR_MAL_CRC:
		case CSIS_ERR_CRC_CPHY:
			if (is_get_debug_param(IS_DEBUG_PARAM_PHY_TUNE))
				break;

			csi->crc_flag = true;

			mcerr("[F%d] CSIS_ERR_CRC_XXX (ID %d)", csi, fcount, err);

			if (!test_bit(CSIS_ERR_CRC, &prev_err_flag) &&
			    !test_bit(CSIS_ERR_MAL_CRC, &prev_err_flag) &&
			    !test_bit(CSIS_ERR_CRC_CPHY, &prev_err_flag)) {
				sensor = v4l2_get_subdev_hostdata(*csi->subdev);
				if (sensor)
					is_sensor_dump(sensor);
			}

			is_debug_event_count(IS_EVENT_CSI_LINK_ERR, csi->instance, fcount);

			err_report = true;
			break;
		case CSIS_ERR_OVERFLOW_VC:
		case CSIS_ERR_DESKEW_OVER:
			mcerr("[F%d] CSIS_ERR_OVER_XXX (ID %d)", csi, fcount, err);
			is_debug_event_count(IS_EVENT_OVERFLOW_CSI, csi->instance, fcount);

			err_report = true;
			break;
		default:
			break;
		}

		/* Check next bit */
		err = find_next_bit(&err_id[CSI_VIRTUAL_CH_0], CSIS_ERR_END, err + 1);
	}

	if (err_report)
		is_vendor_csi_err_handler(device);
}

static void csi_dma_err_check(struct is_device_csi *csi, ulong *err_id, u32 idx_wdma)
{
	int wdma_vc;
	struct is_camif_wdma *wdma;
	unsigned long prev_err_flag = 0;

	/* 1. Check error */
	for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++)
		prev_err_flag |= csi->dma_error_id[idx_wdma][wdma_vc];

	/* 2. If err occurs first in 1 frame, request DMA abort */
	if (!prev_err_flag) {
		wdma = csi->wdma[idx_wdma];

		if (wdma)
			csi_hw_s_control(wdma->regs_ctl, CSIS_CTRL_DMA_ABORT_REQ, true);
		else
			mwarn("[CSI%d] wdma is NULL", csi, csi->otf_info.csi_ch);
	}

	/* 3. Cumulative error */
	for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++)
		csi->dma_error_id[idx_wdma][wdma_vc] |= err_id[wdma_vc];
}

static void csi_err_print(struct is_device_csi *csi)
{
	const char *err_str = NULL;
	int link_vc, idx_wdma, wdma_vc, err;
	u32 fcount = atomic_read(&csi->fcount);
	bool err_report = false;
	bool dma_err = false;
	struct is_device_sensor *device = NULL;

	device = container_of(csi->subdev, struct is_device_sensor, subdev_csi);

	for (link_vc = CSI_VIRTUAL_CH_0; link_vc < CSI_VIRTUAL_CH_MAX; link_vc++) {
		/* Skip error handling if there's no error in this virtual ch. */
		if (!csi->error_id[link_vc])
			continue;

		err = find_first_bit(&csi->error_id[link_vc], CSIS_ERR_END);
		while (err < CSIS_ERR_END) {
			switch (err) {
			case CSIS_ERR_ID:
				err_str = GET_STR(CSIS_ERR_ID);
				break;
			case CSIS_ERR_CRC:
				err_str = GET_STR(CSIS_ERR_CRC);
				break;
			case CSIS_ERR_ECC:
				err_str = GET_STR(CSIS_ERR_ECC);
				break;
			case CSIS_ERR_WRONG_CFG:
				err_str = GET_STR(CSIS_ERR_WRONG_CFG);
				break;
			case CSIS_ERR_OVERFLOW_VC:
				err_str = GET_STR(CSIS_ERR_OVERFLOW_VC);
				break;
			case CSIS_ERR_LOST_FE_VC:
				err_str = GET_STR(CSIS_ERR_LOST_FE_VC);
				break;
			case CSIS_ERR_LOST_FS_VC:
				err_str = GET_STR(CSIS_ERR_LOST_FS_VC);
				break;
			case CSIS_ERR_SOT_VC:
				err_str = GET_STR(CSIS_ERR_SOT_VC);
				break;
			case CSIS_ERR_INVALID_CODE_HS:
				err_str = GET_STR(CSIS_ERR_INVALID_CODE_HS);
				break;
			case CSIS_ERR_SOT_SYNC_HS:
				err_str = GET_STR(CSIS_ERR_SOT_SYNC_HS);
				break;
			case CSIS_ERR_DESKEW_OVER:
				err_str = GET_STR(CSIS_ERR_DESKEW_OVER);
				break;
			case CSIS_ERR_SKEW:
				err_str = GET_STR(CSIS_ERR_SKEW);
				break;
			case CSIS_ERR_MAL_CRC:
				err_str = GET_STR(CSIS_ERR_MAL_CRC);
				break;
			case CSIS_ERR_VRESOL_MISMATCH:
				err_str = GET_STR(CSIS_ERR_VRESOL_MISMATCH);
				break;
			case CSIS_ERR_HRESOL_MISMATCH:
				err_str = GET_STR(CSIS_ERR_HRESOL_MISMATCH);
				break;
			case CSIS_ERR_CRC_CPHY:
				err_str = GET_STR(CSIS_ERR_CRC_CPHY);
				break;
			}

			/* Print error log */
			mcerr("[LINK][VC%d][F%d] Occurred the %s(ID %d)", csi, link_vc, fcount,
				err_str, err);

#ifdef CONFIG_CAMERA_VENDOR_MCD
			if (err >= CSIS_ERR_ID && err < CSIS_ERR_END && err != CSIS_ERR_WRONG_CFG &&
			    err != CSIS_ERR_VRESOL_MISMATCH && err != CSIS_ERR_HRESOL_MISMATCH)
				err_report = true;
#endif

			/* Check next bit */
			err = find_next_bit((unsigned long *)&csi->error_id[link_vc], CSIS_ERR_END,
					    err + 1);
		}
	}

	for (idx_wdma = 0; idx_wdma < WDMA_MAX(csi); idx_wdma++) {
		for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++) {
			/* Skip error handling if there's no error in this virtual ch. */
			if (!csi->dma_error_id[idx_wdma][wdma_vc])
				continue;

			dma_err = true;

			err = find_first_bit(&csi->dma_error_id[idx_wdma][wdma_vc],
					     CSIS_ERR_DMA_END);
			while (err < CSIS_ERR_DMA_END) {
				switch (err) {
				case CSIS_ERR_DMA_OTF_OVERLAP_VC:
					err_str = GET_STR(CSIS_ERR_DMA_OTF_OVERLAP_VC);
					break;
				case CSIS_ERR_DMA_DMAFIFO_FULL:
					err_str = GET_STR(CSIS_ERR_DMA_DMAFIFO_FULL);

					if (IS_ENABLED(CONFIG_PANIC_ON_CSIS_OVERFLOW)) {
#if IS_ENABLED(CONFIG_EXYNOS_SCI_DBG_AUTO)
						smc_ppc_enable(0);
#endif
					}
					is_debug_event_count(
						IS_EVENT_OVERFLOW_DMA, csi->instance, fcount);
					break;
				case CSIS_ERR_DMA_ABORT_DONE:
					err_str = GET_STR(CSIS_ERR_DMA_ABORT_DONE);
					break;
				case CSIS_ERR_DMA_FRAME_DROP_VC:
					err_str = GET_STR(CSIS_ERR_DMA_FRAME_DROP_VC);
					break;
				case CSIS_ERR_DMA_LASTDATA_ERROR:
					err_str = GET_STR(CSIS_ERR_DMA_LASTDATA_ERROR);
					break;
				case CSIS_ERR_DMA_LASTADDR_ERROR:
					err_str = GET_STR(CSIS_ERR_DMA_LASTADDR_ERROR);
					break;
				case CSIS_ERR_DMA_FSTART_IN_FLUSH_VC:
					err_str = GET_STR(CSIS_ERR_DMA_FSTART_IN_FLUSH_VC);
					break;
				case CSIS_ERR_DMA_C2COM_LOST_FLUSH_VC:
					err_str = GET_STR(CSIS_ERR_DMA_C2COM_LOST_FLUSH_VC);
					break;
				}

				/* Print error log */
				mcerr("[WDMA%d][VC%d][F%d] Occurred the %s(ID %d)", csi,
					csi->wdma[idx_wdma]->ch, wdma_vc, fcount, err_str, err);

				/* Check next bit */
				err = find_next_bit(
					(unsigned long *)&csi->dma_error_id[idx_wdma][wdma_vc],
					CSIS_ERR_DMA_END, err + 1);
			}
		}
	}

	/* Due to sensor fast stadnby mode, CSI could assert errors. */
	if (test_bit(IS_SENSOR_WAIT_STREAMOFF, &device->state))
		return;

	if (dma_err)
		csi_hw_dma_cmn_dump_dbg_state(csi->wdma_mod[CSI_OTF_OUT_SINGLE]->regs);

	if (err_report)
		is_vendor_csi_err_handler(device);
}

void csi_hw_dump_all(struct is_device_csi *csi, u32 type)
{
	int wdma_vc, idx_wdma;
	struct is_camif_wdma *wdma;
	struct is_camif_wdma_module *wdma_mod;

	csi_hw_dump(csi->base_reg, type);
	csi_hw_phy_dump(csi->phy_reg, csi->otf_info.csi_ch, type);

	for (idx_wdma = 0; idx_wdma < WDMA_MAX(csi); idx_wdma++) {
		wdma = csi->wdma[idx_wdma];
		wdma_mod = csi->wdma_mod[idx_wdma];

		if (wdma) {
			csi_hw_vcdma_cmn_dump(wdma->regs_ctl, type);

			for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++)
				csi_hw_vcdma_dump(wdma->regs_vc[wdma_vc], type);
		}

		if (wdma_mod)
			csi_hw_common_dma_dump(wdma_mod->regs, type);
	}

	if (csi->fro_reg)
		csi_hw_fro_dump(csi->fro_reg, type);

	if (csi->mcb)
		CALL_CSI_HW_OPS(csi->mcb, crdump, csi->mcb->regs, csi->mcb->mux_regs, type);

	if (csi->top)
		pablo_camif_csis_pdp_top_dump(csi->top->regs, type);
}

static void csi_err_handle_ext(struct is_device_csi *csi, u32 error_id_all)
{
	struct is_device_sensor *device =
		container_of(csi->subdev, struct is_device_sensor, subdev_csi);
	struct is_group *group = &device->group_sensor;

	if (csi_hw_get_version(csi->base_reg) == IS_CSIS_VERSION(5, 4, 0, 0)) {
		/* get s2d dump in only CSIS_ERR_DMA_OTF_OVERLAP_VC case for ESD recovery */
		if (error_id_all == (1 << CSIS_ERR_DMA_OTF_OVERLAP_VC)) {
			csi->error_count_vc_overlap++;
			mcinfo(" error_count_vc_overlap = %d", csi, csi->error_count_vc_overlap);

			/* get connected ip status for detect reason of dma overlap */
			csi_debug_otf(group, csi);
		}

		if (csi->error_count_vc_overlap >= CSI_ERR_COUNT - 1)
			is_debug_s2d(true, "CSIS error!! - CSIS_ERR_DMA_OTF_OVERLAP_VC");
	}
}

static void csi_err_handle(struct is_device_csi *csi)
{
	struct is_core *core;
	struct is_device_sensor *device;
	struct is_camif_wdma *wdma;
	u32 link_vc, idx_wdma;
	u32 error_id_all = 0;

	device = container_of(csi->subdev, struct is_device_sensor, subdev_csi);
	core = device->private_data;

	/* 1. Print error & Clear error status */
	csi_err_print(csi);

	/* 2. Cumulate errors */
	for (link_vc = CSI_VIRTUAL_CH_0; link_vc < CSI_VIRTUAL_CH_MAX; link_vc++) {
		error_id_all |= csi->error_id_last[link_vc] = csi->error_id[link_vc];
		set_bit((CSIS_BUF_ERR_VC0 + link_vc), &csi->state);
	}

	/* 3. Clear errors */
	memset(csi->error_id, 0, sizeof(csi->error_id));
	memset(csi->dma_error_id, 0, sizeof(csi->dma_error_id));

	/* Due to sensor fast stadnby mode, CSI could assert errors. */
	if (test_bit(IS_SENSOR_WAIT_STREAMOFF, &device->state))
		return;

	csi_err_handle_ext(csi, error_id_all);

	/* 4. Print sysmmu performance */
	is_debug_iommu_perf(false, &core->pdev->dev);

	/* 5. Add error count */
	csi->error_count++;

	if (is_get_debug_param(IS_DEBUG_PARAM_PHY_TUNE))
		return;

	/* 6. Call sensor SNR if Err count is more than a certain amount */
	if (csi->error_count >= CSI_ERR_COUNT) {
		/* Call sensor SNR */
		set_bit(IS_SENSOR_FRONT_SNR_STOP, &device->state);

		/* Disable CSIS */
		csi_hw_disable(csi->base_reg);

		for (idx_wdma = 0; idx_wdma < WDMA_MAX(csi); idx_wdma++) {
			wdma = csi->wdma[idx_wdma];

			if (wdma)
				csi_hw_s_dma_irq_msk(wdma->regs_ctl, false);
		}

		csi_hw_s_irq_msk(csi->base_reg, false, csi->f_id_dec);

		/* CSIS register dump */
		if ((csi->error_count == CSI_ERR_COUNT) || (csi->error_count % 20 == 0)) {
			csi_hw_dump_all(csi, IS_REG_DUMP_TO_MLOG);
			/* CLK dump */
			schedule_work(&core->wq_data_print_clk);
		}
	}
}

static void csi_dma_work_fn(struct work_struct *data)
{
	struct is_device_csi *csi;
	struct is_work_list *work_list;
	struct is_work *work;
	struct is_framemgr *framemgr;
	u32 idx_wdma, wdma_vc;

	FIMC_BUG_VOID(!data);

	csi = container_of(data, struct is_device_csi, wq_csis_dma);
	work_list = &csi->work_list;
	get_req_work(work_list, &work);
	while (work) {
		wdma_vc = work->msg.param1;
		idx_wdma = work->msg.param2;

		framemgr = csis_get_vc_framemgr(csi, idx_wdma, wdma_vc);
		if (framemgr)
			csi_dma_tag(*csi->subdev, csi, framemgr, idx_wdma, wdma_vc);

		set_free_work(work_list, work);
		get_req_work(work_list, &work);
	}
}

PKV_DECLARE_TASKLET_CALLBACK(csis_otf_cfg, t)
{
	struct is_device_csi *csi = from_tasklet(csi, t, tasklet_csis_otf_cfg);
	struct pablo_camif_otf_info *otf_info;
	u32 act_num, req_num, otf_out_id, idx_wdma;
	struct is_camif_wdma *wdma;
	struct is_sensor_cfg *sensor_cfg = csi->sensor_cfg[csi->nfi_toggle];

#ifdef TASKLET_MSG
	is_info("E%d\n", atomic_read(&csi->fcount));
#endif
	if (!test_bit(CSIS_START_STREAM, &csi->state))
		return;

	if (atomic_read(&csi->vvalid))
		return;

	otf_info = &csi->otf_info;
	act_num = otf_info->act_otf_out_num;
	req_num = otf_info->req_otf_out_num;

	if (req_num > act_num) {
		for (otf_out_id = act_num; otf_out_id < req_num; otf_out_id++) {
			CALL_CAMIF_TOP_OPS(csi->top, s_otf_out_mux, otf_info, otf_out_id, true);
			CALL_CAMIF_TOP_OPS(csi->top, set_ibuf, otf_info, otf_out_id, sensor_cfg,
					   csi->potf);
		}
		for (idx_wdma = 0; idx_wdma < sensor_cfg->dma_num; idx_wdma++) {
			wdma = csi->wdma[idx_wdma];
			if (wdma)
				csi_s_dma_input_mux(csi, sensor_cfg, wdma, idx_wdma);
		}
#if !IS_ENABLED(CONFIG_CSIS_PDP_TOP_BNS_API)
		pablo_camif_bns_init_mux();
#endif
	} else {
		for (otf_out_id = ZERO_IF_NEG(act_num - 1); otf_out_id >= req_num; otf_out_id--) {
			CALL_CAMIF_TOP_OPS(csi->top, s_otf_out_mux, otf_info, otf_out_id, false);
			wdma = csi->wdma[otf_out_id];
			if (wdma && wdma->regs_mux)
				csi_hw_s_init_input_mux(wdma->regs_mux, wdma->ch);
		}
	}

	otf_info->act_otf_out_num = req_num;
}

PKV_DECLARE_TASKLET_CALLBACK(csis_end, t)
{
	struct is_device_csi *csi = from_tasklet(csi, t, tasklet_csis_end);
	u32 link_vc, ch, err_flag = 0, idx_wdma, wdma_vc;
	u32 status = IS_SHOT_SUCCESS;

#ifdef TASKLET_MSG
	is_info("E%d\n", atomic_read(&csi->fcount));
#endif

	for (ch = CSI_VIRTUAL_CH_0; ch < CSI_VIRTUAL_CH_MAX; ch++)
		err_flag |= csi->error_id[ch];

	for (idx_wdma = 0; idx_wdma < WDMA_MAX(csi); idx_wdma++)
		for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++)
			err_flag |= csi->dma_error_id[idx_wdma][wdma_vc];

	if (err_flag) {
		csi_err_handle(csi);
	} else {
		/* If error does not occur continously, the system should error count clear */
		csi->error_count = 0;
		csi->error_count_vc_overlap = 0;
	}

	for (link_vc = CSI_VIRTUAL_CH_0; link_vc < CSI_VIRTUAL_CH_MAX; link_vc++) {
		if (test_bit((CSIS_BUF_ERR_VC0 + link_vc), &csi->state)) {
			clear_bit((CSIS_BUF_ERR_VC0 + link_vc), &csi->state);
			status = IS_SHOT_CORRUPTED_FRAME;
		}
	}

	v4l2_subdev_notify(*csi->subdev, CSIS_NOTIFY_FEND, &status);
}

PKV_DECLARE_TASKLET_CALLBACK(csis_line, t)
{
	struct is_device_csi *csi = from_tasklet(csi, t, tasklet_csis_line);

#ifdef TASKLET_MSG
	is_info("L%d\n", atomic_read(&csi->fcount));
#endif
	v4l2_subdev_notify(*csi->subdev, CSIS_NOTIFY_LINE, NULL);
}

static inline void csi_wq_func_schedule(struct is_device_csi *csi, struct work_struct *work_wq)
{
	if (csi->workqueue)
		queue_work(csi->workqueue, work_wq);
	else
		schedule_work(work_wq);
}

static void do_dma_done_work_func(struct is_device_csi *csi, u32 idx_wdma, u32 wdma_vc)
{
	bool retry_flag = true;
	struct work_struct *work_wq;
	struct is_work_list *work_list;
	struct is_work *work;

	work_wq = &csi->wq_csis_dma;
	work_list = &csi->work_list;

retry:
	get_free_work(work_list, &work);
	if (work) {
		work->msg.id = 0;
		work->msg.instance = csi->instance;
		work->msg.param1 = wdma_vc;
		work->msg.param2 = idx_wdma;

		work->fcount = atomic_read(&csi->fcount);
		set_req_work(work_list, work);

		if (!work_pending(work_wq))
			csi_wq_func_schedule(csi, work_wq);
	} else {
		mcerr("[WDMA_IDX%d][VC%d] free work list is empty. retry(%d)", csi, idx_wdma,
		      wdma_vc, retry_flag);
		if (retry_flag) {
			retry_flag = false;
			goto retry;
		}
	}
}

static irqreturn_t is_isr_csi(int irq, void *data)
{
	struct is_device_csi *csi;
	struct pablo_camif_otf_info *otf_info;
	struct csis_irq_src irq_src;
	ulong frame_start = 0L, frame_end = 0L;
	u32 ch, img_vc, err_flag = 0;
	ulong err = 0;
	u32 fcount;

	csi = data;
	fcount = atomic_read(&csi->fcount);
	otf_info = &csi->otf_info;
	memset(&irq_src, 0x0, sizeof(struct csis_irq_src));
	csi_hw_g_irq_src(csi->base_reg, &irq_src, true);

	if (is_get_debug_param(IS_DEBUG_PARAM_PHY_TUNE) != PABLO_PHY_TUNE_DISABLE) {
		if (!csi->use_cphy) {
			err = (irq_src.err_id[CSI_VIRTUAL_CH_0] &
				(BIT(CSIS_ERR_ECC) | BIT(CSIS_ERR_CRC)));
		} else {
			for (ch = CSI_VIRTUAL_CH_0; ch < CSI_VIRTUAL_CH_MAX; ch++)
				err |= irq_src.err_id[ch];
		}
	} else {
		err = irq_src.err_id[CSI_VIRTUAL_CH_0];
	}

	csi->state_cnt.err += err ? 1 : 0;
	csi->state_cnt.str += (irq_src.otf_start & BIT(CSI_VIRTUAL_CH_0)) ? 1 : 0;
	csi->state_cnt.end += (irq_src.otf_end & BIT(CSI_VIRTUAL_CH_0)) ? 1 : 0;

	dbg_isr(2,
		"[F%d] link: ERR(0x%lX, 0x%lX, 0x%lX, 0x%lX)(0x%lX, 0x%lX, 0x%lX, 0x%lX) S(0x%X) L(0x%X) E(0x%X) D(0x%X)\n",
		csi, fcount, irq_src.err_id[CSI_VIRTUAL_CH_0], irq_src.err_id[CSI_VIRTUAL_CH_1],
		irq_src.err_id[CSI_VIRTUAL_CH_2], irq_src.err_id[CSI_VIRTUAL_CH_3],
		irq_src.err_id[CSI_VIRTUAL_CH_4], irq_src.err_id[CSI_VIRTUAL_CH_5],
		irq_src.err_id[CSI_VIRTUAL_CH_6], irq_src.err_id[CSI_VIRTUAL_CH_7],
		irq_src.otf_start, irq_src.line_end, irq_src.otf_end, irq_src.otf_dbg);

	/* Gather Frame Start/End Status */
	for (ch = CAMIF_OTF_OUT_SINGLE; ch < otf_info->otf_out_num; ch++) {
		img_vc = otf_info->link_vc[ch][CAMIF_VC_IMG];
		frame_start |= (irq_src.otf_start & BIT_MASK(img_vc));
		frame_end |= (irq_src.otf_end & BIT_MASK(img_vc));
	}

	/* LINE Irq */
	if (irq_src.line_end & (1 << CSI_VIRTUAL_CH_0))
		csi_frame_line_inline(csi);

	/* Frame Start and End */
	if (frame_start && frame_end) {
		warn("[CSIS%d] start/end overlapped", otf_info->csi_ch);
		/* frame both interrupt since latency */
		if (csi->sw_checker == EXPECT_FRAME_START) {
			csi_frame_start_inline(csi, frame_start);
			csi_frame_end_inline(csi, frame_end);
		} else {
			csi_frame_end_inline(csi, frame_end);
			csi_frame_start_inline(csi, frame_start);
		}
		/* Frame Start */
	} else if (frame_start) {
		/* W/A: Skip start tasklet at interrupt lost case */
		if (csi->sw_checker != EXPECT_FRAME_START) {
			warn("[CSIS%d] Lost end interrupt\n", otf_info->csi_ch);
			/*
			 * Even though it skips to start tasklet,
			 * framecount of CSI device should be increased
			 * to match with chain device including DDK.
			 */
			atomic_inc(&csi->fcount);
			goto clear_status;
		}
		csi_frame_start_inline(csi, frame_start);
		/* Frame End */
	} else if (frame_end) {
		/* W/A: Skip end tasklet at interrupt lost case */
		if (csi->sw_checker != EXPECT_FRAME_END) {
			warn("[CSIS%d] Lost start interrupt\n", otf_info->csi_ch);
			/*
			 * Even though it skips to start tasklet,
			 * framecount of CSI device should be increased
			 * to match with chain device including DDK.
			 */
			atomic_inc(&csi->fcount);

			/*
			 * If LOST_FS_VC_ERR is happened, there is only end interrupt
			 * so, check if error occur continuously during 10 frame.
			 */
			/* check to error */
			for (ch = CSI_VIRTUAL_CH_0; ch < CSI_VIRTUAL_CH_MAX; ch++)
				err_flag |= (u32)csi->error_id[ch];

			/* error handling */
			if (err_flag)
				csi_err_handle(csi);

			goto clear_status;
		}
		csi_frame_end_inline(csi, frame_end);
		csi_frame_end_emul(csi);
	}

	/* Check error */
	if (irq_src.err_flag)
		csi_err_check(csi, irq_src.err_id);
clear_status:
	return IRQ_HANDLED;
}

static irqreturn_t is_isr_csi_dma(int irq, void *data)
{
	struct is_device_csi *csi = data;
	struct is_sensor_cfg *sensor_cfg;
	int dma_frame_str;
	int dma_frame_end;
	int dma_abort_done;
	struct csis_dma_irq_src irq_src;
	int wdma_vc, idx_wdma;
	struct is_framemgr *framemgr;
	struct is_device_sensor *device;
	struct is_group *group;
	struct pablo_internal_subdev *i_subdev;
	struct is_camif_wdma *wdma = 0;
	int wdma_ch;
	u32 fcount = atomic_read(&csi->fcount);

	sensor_cfg = csi->sensor_cfg[csi->nfi_toggle];
	if (!sensor_cfg) {
		mcerr("sensor_cfg is null", csi);
		return IRQ_HANDLED;
	}

	spin_lock(&csi->dma_irq_slock);

	for (idx_wdma = 0; idx_wdma < CSIS_MAX_NUM_DMA_ATTACH; idx_wdma++) {
		if (!csi->wdma[idx_wdma])
			continue;

		if (csi->wdma[idx_wdma]->irq == irq) {
			wdma = csi->wdma[idx_wdma];
			wdma_ch = wdma->ch;
			break;
		}
	}

	if (!wdma) {
		mcerr(" wdma is NULL", csi);
		spin_unlock(&csi->dma_irq_slock);

		return IRQ_HANDLED;
	}

	memset(&irq_src, 0x0, sizeof(struct csis_dma_irq_src));
	csi_hw_g_dma_irq_src_vc(wdma->regs_ctl, &irq_src, idx_wdma, 0, true);

	dma_frame_str = irq_src.dma_start;
	dma_frame_end = irq_src.dma_end;
	dma_abort_done = irq_src.dma_abort;

	spin_unlock(&csi->dma_irq_slock);

	device = container_of(csi->subdev, struct is_device_sensor, subdev_csi);
	group = &device->group_sensor;

	if (dma_frame_str) {
		u32 level = (atomic_read(&group->scount) == 1) ? 0 : 1;

		dbg_isr(level, "[F%d] DMA%d DS 0x%X\n", csi, fcount, wdma_ch, dma_frame_str);
	}

	if (dma_frame_end)
		dbg_isr(1, "[F%d] DMA%d DE 0x%X\n", csi, fcount, wdma_ch, dma_frame_end);

	if (dma_abort_done) {
		dbg_isr(1, "[F%d] DMA%d ABORT DONE 0x%X\n", csi, fcount, wdma_ch, dma_abort_done);
		clear_bit(CSIS_DMA_FLUSH_WAIT, &csi->state);
		wake_up(&csi->dma_flush_wait_q);
	}

	for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++) {
		csi_hw_s_dma_dbg_cnt(wdma->regs_vc[wdma_vc], &irq_src, wdma_vc);

		if (dma_frame_end & (1 << wdma_vc)) {
			if (csi->f_id_dec &&
			    sensor_cfg->link_vc[idx_wdma][wdma_vc] == CSI_VIRTUAL_CH_0) {
				if (csi_hw_get_version(csi->base_reg) <
				    IS_CSIS_VERSION(5, 4, 0, 0)) {
					struct is_camif_wdma_module *wdma_mod =
						csi->wdma_mod[idx_wdma];

					/*
					 * TODO: Both FRO count and frame id decoder dosen't have to be controlled
					 * if shadowing scheme is supported at start interrupt of frame id decoder.
					 */
					if (wdma_mod)
						csi_hw_clear_fro_count(wdma_mod->regs,
								       wdma->regs_vc[wdma_vc]);
					else
						mwarn("[CSI%d] wdma_mod is NULL", csi,
						      csi->otf_info.csi_ch);
				}

				csi_frame_end_inline(csi, BIT_MASK(CSI_VIRTUAL_CH_0));
			}

			/*
			 * The embedded data is done at fraem end.
			 * But updating frame_id have to be faster than is_sensor_dm_tag().
			 * So, csi_dma_tag is performed in ISR in only case of embedded data.
			 */
			if (IS_ENABLED(CHAIN_TAG_VC0_DMA_IN_HARDIRQ_CONTEXT) ||
			    (sensor_cfg->output[idx_wdma][wdma_vc].type == VC_EMBEDDED)) {
				framemgr = csis_get_vc_framemgr(csi, idx_wdma, wdma_vc);
				if (framemgr)
					csi_dma_tag(*csi->subdev, csi, framemgr, idx_wdma, wdma_vc);
			} else {
				do_dma_done_work_func(csi, idx_wdma, wdma_vc);
			}
		}

		if (dma_frame_str & (1 << wdma_vc)) {
			if (csi->f_id_dec &&
			    sensor_cfg->link_vc[idx_wdma][wdma_vc] == CSI_VIRTUAL_CH_0)
				csi_frame_start_inline(csi, BIT_MASK(CSI_VIRTUAL_CH_0));

			i_subdev = &csi->i_subdev[csi->nfi_toggle][idx_wdma][wdma_vc];
			if (IS_CSI_VC_DUMMY_OUT(csi, idx_wdma, wdma_vc)) {
				csis_s_vc_dma_dummy_buf(csi, i_subdev, idx_wdma, wdma_vc);
			} else if (test_bit(PABLO_SUBDEV_ALLOC, &i_subdev->state)) {
				/* Set N+1 internal DMA */
					csis_s_vc_dma_internal(csi, i_subdev, idx_wdma, wdma_vc,
							csi->nfi_toggle);
			} else {
				/* Disable next external DMA */
				spin_lock(&csi->dma_seq_slock);
				csi_s_output_dma(csi, idx_wdma, wdma_vc, false, false);
				spin_unlock(&csi->dma_seq_slock);
			}
		}
	}

	/* Check error */
	if (irq_src.err_flag) {
		for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++) {
			if (irq_src.err_id[idx_wdma][wdma_vc] & ~(1 << CSIS_ERR_DMA_ABORT_DONE))
				mcinfo("[WDMA%d][VC%d] CSIS_ERR_DMA ID(0x%08lX)", csi, wdma_ch,
				       wdma_vc, irq_src.err_id[idx_wdma][wdma_vc]);
		}
		csi_dma_err_check(csi, irq_src.err_id[idx_wdma], idx_wdma);
	}

	return IRQ_HANDLED;
}

int is_csi_open(struct v4l2_subdev *subdev, struct is_framemgr *framemgr)
{
	int ret = 0;
	u32 link_vc;
	struct is_device_csi *csi;
	struct is_device_sensor *device;

	FIMC_BUG(!subdev);

	csi = v4l2_get_subdevdata(subdev);
	if (!csi) {
		err("csi is NULL");
		ret = -EINVAL;
		goto p_err;
	}

	csi->sensor_cfg[NFI_TOGGLE_0] = NULL;
	csi->sensor_cfg[NFI_TOGGLE_1] = NULL;
	csi->nfi_toggle = false;
	csi->nfi_toggle_end_intr = false;
	csi->error_count = 0;
	csi->error_count_vc_overlap = 0;

	for (link_vc = CSI_VIRTUAL_CH_0; link_vc < CSI_VIRTUAL_CH_MAX; link_vc++)
		csi->error_id[link_vc] = 0;

	memset(csi->dma_error_id, 0, sizeof(csi->dma_error_id));
	memset(csi->pre_dma_enable, -1, sizeof(csi->pre_dma_enable));

	device = container_of(csi->subdev, struct is_device_sensor, subdev_csi);

	csi->stm = pablo_lib_get_stream_prefix(device->instance);
	csi->instance = device->instance;
	csi->top = pablo_camif_csis_pdp_top_get();

	csi->framemgr = framemgr;
	atomic_set(&csi->fcount, 0);
	atomic_set(&csi->vblank_count, 0);
	atomic_set(&csi->vvalid, 0);

	return 0;

p_err:
	return ret;
}

int is_csi_close(struct v4l2_subdev *subdev)
{
	int ret = 0;
	struct is_device_csi *csi;

	FIMC_BUG(!subdev);

	csi = v4l2_get_subdevdata(subdev);
	if (!csi) {
		err("csi is NULL");
		ret = -EINVAL;
		goto p_err;
	}

	csi_dma_detach(csi);

p_err:
	return ret;
}

/* value : module enum */
static int csi_init(struct v4l2_subdev *subdev, u32 value)
{
	int ret = 0;
	struct is_device_csi *csi;
	struct is_device_sensor *device;

	FIMC_BUG(!subdev);

	csi = v4l2_get_subdevdata(subdev);
	if (!csi) {
		err("csi is NULL");
		ret = -EINVAL;
		goto p_err;
	}

	device = container_of(csi->subdev, struct is_device_sensor, subdev_csi);

	csi_hw_reset(csi->base_reg);

	mdbgd_front("%s(%d)\n", csi, __func__, ret);

p_err:
	return ret;
}

static int csi_s_power(struct v4l2_subdev *subdev, int on)
{
	int ret = 0;
	struct is_device_csi *csi;
	struct pablo_camif_otf_info *otf_info;
	struct is_camif_wdma_module *wdma_mod;

	FIMC_BUG(!subdev);

	csi = (struct is_device_csi *)v4l2_get_subdevdata(subdev);
	if (!csi) {
		err("csi is NULL");
		return -EINVAL;
	}

	otf_info = &csi->otf_info;
	wdma_mod = is_camif_wdma_module_get(0); /* before DMA attach */
	if (!wdma_mod) {
		merr("[CSI%d] wdma_mod is NULL", csi, otf_info->csi_ch);
		return -ENODEV;
	}

	if (on) {
		if (atomic_inc_return(&wdma_mod->active_cnt) == 1) {
			/* IP processing = 1 */
			csi_hw_dma_common_reset(wdma_mod->regs, on);
		}
	} else {
		if (atomic_dec_return(&wdma_mod->active_cnt) == 0) {
			/* For safe power-off: IP processing = 0 */
			csi_hw_dma_common_reset(wdma_mod->regs, on);
		}
	}

	mdbgd_front("%s(csi %d, %d, %d)\n", csi, __func__, otf_info->csi_ch, on, ret);

	return ret;
}

static int csi_g_ctrl(struct v4l2_subdev *subdev, struct v4l2_control *ctrl)
{
	struct is_device_csi *csi;
	int ret = 0;
	int link_vc = 0;
	struct is_camif_wdma *wdma;
	u32 idx_wdma, wdma_vc;

	FIMC_BUG(!subdev);

	csi = (struct is_device_csi *)v4l2_get_subdevdata(subdev);
	if (!csi) {
		err("csi is NULL");
		return -EINVAL;
	}

	switch (ctrl->id) {
	case SENSOR_IOCTL_G_VC1_FRAMEPTR:
	case SENSOR_IOCTL_G_VC2_FRAMEPTR:
	case SENSOR_IOCTL_G_VC3_FRAMEPTR:
	case SENSOR_IOCTL_G_VC4_FRAMEPTR:
	case SENSOR_IOCTL_G_VC5_FRAMEPTR:
	case SENSOR_IOCTL_G_VC6_FRAMEPTR:
	case SENSOR_IOCTL_G_VC7_FRAMEPTR:
		link_vc = CSI_VIRTUAL_CH_1 + (ctrl->id - SENSOR_IOCTL_G_VC1_FRAMEPTR);

		csi_linkvc_to_dmavc(csi, link_vc, &idx_wdma, &wdma_vc);
		wdma = csi->wdma[idx_wdma];
		if (!wdma) {
			merr("[CSI%d][VC%d] wdma is NULL", csi, csi->otf_info.csi_ch, link_vc);
			return -ENODEV;
		}

		ctrl->value = csi_hw_g_frameptr(wdma->regs_vc[wdma_vc], link_vc);
		break;
	default:
		break;
	}

	return ret;
}

static long csi_ioctl(struct v4l2_subdev *subdev, unsigned int cmd, void *arg)
{
	int ret = 0;
	struct is_device_csi *csi;
	struct is_device_sensor *device;
	struct is_sensor_cfg *sensor_cfg;
	int wdma_vc, idx_wdma;
	struct v4l2_control *ctrl;
	struct is_sysfs_debug *sysfs_debug;
	struct pablo_camif_otf_info *otf_info;
	struct is_camif_wdma_module *wdma_mod;
	struct is_camif_wdma *wdma;
	struct pablo_internal_subdev *i_subdev;
	u32 retry = 0;
	char *str_act;

	FIMC_BUG(!subdev);

	csi = v4l2_get_subdevdata(subdev);
	if (!csi) {
		err("csi is NULL");
		ret = -EINVAL;
		goto p_err;
	}

	otf_info = &csi->otf_info;
	device = container_of(csi->subdev, struct is_device_sensor, subdev_csi);

	switch (cmd) {
	case SENSOR_IOCTL_EXT_BUF_DMA_OFF:
		for (idx_wdma = 0; idx_wdma < WDMA_MAX(csi); idx_wdma++) {
			wdma = csi->wdma[idx_wdma];
			if (!wdma) {
				merr("[CSI%d] wdma is NULL", csi, otf_info->csi_ch);
				return -ENODEV;
			}

			for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++) {
				i_subdev = &csi->i_subdev[csi->nfi_toggle][idx_wdma][wdma_vc];
				if (INTERNAL_BUF_ONLY(i_subdev, csi, idx_wdma, wdma_vc)) {
					str_act = "SKIP";
					continue;
				} else if (IS_CSI_VC_DUMMY_OUT(csi, idx_wdma, wdma_vc)) {
					str_act = "DUMMY ON";
					csis_s_vc_dma_dummy_buf(csi, i_subdev, idx_wdma, wdma_vc);
				} else {
					str_act = "OFF";
					csi_s_output_dma(csi, idx_wdma, wdma_vc, false, true);
				}
				mcinfo("[WDMA%d][VC%d][NFI] %s\n", csi, wdma->ch, wdma_vc, str_act);
			}
		}
		break;
	case SENSOR_IOCTL_PATTERN_ENABLE:
		wdma_mod = csi->wdma_mod[CSI_OTF_OUT_SINGLE];
		if (!wdma_mod) {
			merr("[CSI%d] wdma_mod is NULL", csi, otf_info->csi_ch);
			return -ENODEV;
		}

		sensor_cfg = csi->sensor_cfg[csi->nfi_toggle];

		if (is_camif_wdma_module_test_quirk(
			    wdma_mod, IS_CAMIF_WDMA_MODULE_QUIRK_BIT_HAS_TEST_PATTERN_GEN)) {
			u32 clk =
				533000000; /* Unit: Hz, This is just for debugging. So, value is fixed */
			u32 fps;

			sysfs_debug = is_get_sysfs_debug();
			fps = sysfs_debug->pattern_fps > 0 ? sysfs_debug->pattern_fps :
							     sensor_cfg->framerate;

			ret = csi_hw_s_dma_common_pattern_enable(
				wdma_mod->regs, sensor_cfg->input[CSI_VIRTUAL_CH_0].width,
				sensor_cfg->input[CSI_VIRTUAL_CH_0].height, fps, clk);
			if (ret) {
				mcerr(" csi_hw_s_dma_common_pattern is fail(%d)\n", csi, ret);
				goto p_err;
			}
		} else if (csi->top) {
			u32 dvfs_freq[IS_DVFS_END];

			is_dvfs_get_freq(&device->resourcemgr->dvfs_ctrl, dvfs_freq);

			CALL_CAMIF_TOP_OPS(csi->top, enable_ibuf_ptrn_gen, sensor_cfg, otf_info,
					   dvfs_freq[IS_DVFS_CSIS], device->image.framerate, true);
		}
		break;
	case SENSOR_IOCTL_PATTERN_DISABLE:
		wdma_mod = csi->wdma_mod[CSI_OTF_OUT_SINGLE];
		if (!wdma_mod) {
			merr("[CSI%d] wdma_mod is NULL", csi, otf_info->csi_ch);
			return -ENODEV;
		}

		/* Wait CSI idleness before turn off pattern_gen. */
		while (atomic_read(&csi->vvalid) && retry++ < CSI_WAIT_ABORT_TIMEOUT)
			mdelay(1);

		if (is_camif_wdma_module_test_quirk(
			    wdma_mod, IS_CAMIF_WDMA_MODULE_QUIRK_BIT_HAS_TEST_PATTERN_GEN))
			csi_hw_s_dma_common_pattern_disable(wdma_mod->regs);
		else if (csi->top)
			CALL_CAMIF_TOP_OPS(csi->top, enable_ibuf_ptrn_gen,
					   csi->sensor_cfg[csi->nfi_toggle], otf_info, 0, 0, false);
		break;
	case SENSOR_IOCTL_G_FRAME_ID: {
		u32 *hw_frame_id = (u32 *)arg;

		if (csi->f_id_dec) {
			wdma_mod = csi->wdma_mod[CSI_OTF_OUT_SINGLE];
			if (!wdma_mod) {
				merr("[CSI%d] wdma_mod is NULL", csi, otf_info->csi_ch);
				return -ENODEV;
			}
			csi_hw_g_dma_common_frame_id(wdma_mod->regs, csi->dma_batch_num,
						     hw_frame_id);
		} else {
			ret = 1; /* HW frame ID decoder is not available. */
		}
	} break;
	case V4L2_CID_SENSOR_SET_FRS_CONTROL:
		ctrl = arg;

		switch (ctrl->value) {
		case FRS_SSM_MODE_FPS_960:
			csi->dma_batch_num = 960 / 60;
			break;
		case FRS_SSM_MODE_FPS_480:
			csi->dma_batch_num = 480 / 60;
			break;
		default:
			return ret;
		}

		if (csi_hw_get_version(csi->base_reg) < IS_CSIS_VERSION(5, 4, 0, 0)) {
			/*
			 * TODO: Both FRO count and frame id decoder dosen't have to be controlled
			 * if shadowing scheme is supported at start interrupt of frame id decoder.
			 */
			wdma_vc = DMA_VIRTUAL_CH_0;
			wdma = csi->wdma[0];
			if (!wdma) {
				merr("[CSI%d] wdma is NULL", csi, otf_info->csi_ch);
				return -ENODEV;
			}
			csi_hw_s_fro_count(wdma->regs_ctl, csi->dma_batch_num, wdma_vc);
		}

		mcinfo(" change dma_batch_num %d\n", csi, csi->dma_batch_num);
		break;
	case SENSOR_IOCTL_G_HW_FCOUNT: {
		u32 *hw_fcount = (u32 *)arg;

		*hw_fcount = csi_hw_g_fcount(csi->base_reg, CSI_VIRTUAL_CH_0);
	} break;
	case SENSOR_IOCTL_CSI_G_CTRL:
		ctrl = (struct v4l2_control *)arg;
		ret = csi_g_ctrl(subdev, ctrl);
		if (ret) {
			err("[CSI%d] csi_g_ctrl failed", otf_info->csi_ch);
			goto p_err;
		}
		break;
	case SENSOR_IOCTL_CSI_DMA_ATTACH:
		ret = csi_dma_attach(csi);
		if (ret) {
			merr("[CSI%d] csi_dma_attach is failed", csi, otf_info->csi_ch);
			goto p_err;
		}
		break;
	case SENSOR_IOCTL_G_DMA_CH:
		wdma = csi->wdma[CSI_OTF_OUT_SINGLE];
		if (!wdma) {
			merr("[CSI%d] wdma is NULL", csi, otf_info->csi_ch);
			return -ENODEV;
		}

		*(int *)arg = wdma->ch;
		break;
	case SENSOR_IOCTL_S_OTF_OUT: {
		struct pablo_camif_otf_info *otf_info = &csi->otf_info;
		u32 req_num, act_num;

		act_num = otf_info->act_otf_out_num;
		req_num = otf_info->req_otf_out_num = *(u32 *)arg;

		minfo("[CSI%d] Change OTF out num: %d -> %d\n", csi, otf_info->csi_ch, act_num,
		      req_num);
	} break;
	default:
		break;
	}

p_err:
	return ret;
}

static const struct v4l2_subdev_core_ops core_ops = {
	.init = csi_init,
	.s_power = csi_s_power,
	.ioctl = csi_ioctl,
};

static void csi_free_irq(struct is_device_csi *csi)
{
	/* LINK */
	csi_hw_s_irq_msk(csi->base_reg, false, csi->f_id_dec);
	pablo_free_irq(csi->irq, csi);

	return;
}

static int csi_request_irq(struct is_device_csi *csi)
{
	int ret;
	size_t name_len;

	/* Registration of CSIS LINK IRQ */
	name_len = sizeof(csi->irq_name);
	snprintf(csi->irq_name, name_len, "%s-%d", "CSI", csi->otf_info.csi_ch);
	ret = pablo_request_irq(csi->irq, is_isr_csi, csi->irq_name, 0, csi);
	if (ret) {
		mcerr("failed to request IRQ for CSI(%d): %d", csi, csi->irq, ret);
		return ret;
	}
	csi_hw_s_irq_msk(csi->base_reg, true, csi->f_id_dec);

	return 0;
}

static void csi_dma_free_i_subdev(
	struct is_device_csi *csi, struct pablo_internal_subdev (*arr_sd)[DMA_VIRTUAL_CH_MAX])
{
	u32 idx_wdma, wdma_vc;
	struct pablo_internal_subdev *sd;

	for (idx_wdma = 0; idx_wdma < CSIS_MAX_NUM_DMA_ATTACH; idx_wdma++) {
		for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++) {
			sd = &arr_sd[idx_wdma][wdma_vc];

			if (!test_bit(PABLO_SUBDEV_ALLOC, &sd->state))
				continue;

			if (CALL_I_SUBDEV_OPS(sd, free, sd))
				mcerr("[WDMA_IDX%d][VC%d][%s] failed to free", csi, idx_wdma,
				      wdma_vc, sd->name);

			memset(sd->size, 0, sizeof(sd->size));

			clear_bit(PABLO_SUBDEV_ICPU_ATTACH, &sd->state);
		}
	}
}

static int csi_dma_alloc_i_subdev(struct is_device_csi *csi,
				  struct pablo_internal_subdev (*arr_sd)[DMA_VIRTUAL_CH_MAX],
				  int dma_num)
{
	int ret;
	int idx_wdma, wdma_vc;
	struct pablo_internal_subdev *sd;

	for (idx_wdma = 0; idx_wdma < dma_num; idx_wdma++) {
		for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++) {
			sd = &arr_sd[idx_wdma][wdma_vc];

			if (test_bit(PABLO_SUBDEV_ALLOC, &sd->state))
				continue;

			if (!sd->size[0])
				continue;

			set_bit(PABLO_SUBDEV_ICPU_ATTACH, &sd->state);

			ret = CALL_I_SUBDEV_OPS(sd, alloc, sd);
			if (ret) {
				mcerr("[WDMA_IDX%d][VC%d][%s] failed to alloc(%d)", csi, idx_wdma,
				      wdma_vc, sd->name, ret);
				goto p_err_alloc;
			}
		}
	}

	return 0;

p_err_alloc:
	csi_dma_free_i_subdev(csi, arr_sd);

	return ret;
}

int pablo_csi_enable(struct is_device_csi *csi)
{
	return csi_dma_alloc_i_subdev(csi, csi->i_subdev[csi->nfi_toggle], WDMA_MAX(csi));
}

void pablo_csi_disable(struct is_device_csi *csi)
{
	csi_dma_free_i_subdev(csi, csi->i_subdev[csi->nfi_toggle]);
	csi_dma_free_i_subdev(csi, csi->i_subdev[!csi->nfi_toggle]);
}

static int csi_dma_init(struct is_device_csi *csi, struct is_sensor_cfg *sensor_cfg)
{
	u32 idx_wdma, wdma_vc, link_vc;
	struct pablo_internal_subdev(*arr_sd)[DMA_VIRTUAL_CH_MAX] = csi->i_subdev[csi->nfi_toggle];

	for (link_vc = CSI_VIRTUAL_CH_0; link_vc < CSI_VIRTUAL_CH_MAX; link_vc++) {
		/* runtime buffer done state for error */
		clear_bit(CSIS_BUF_ERR_VC0 + link_vc, &csi->state);
	}

	csi_s_config_dma(csi, sensor_cfg, arr_sd);
	memset(csi->pre_dma_enable, -1, sizeof(csi->pre_dma_enable));

	/* for single buffer setting for internal vc */
	csis_s_vc_dma_internals(csi, arr_sd, csi->nfi_toggle, sensor_cfg->dma_num);

	/* DMA Workqueue Setting */
	INIT_WORK(&csi->wq_csis_dma, csi_dma_work_fn);
	init_work_list(&csi->work_list, WORK_CSIS_WDMA, MAX_WORK_COUNT);

	for (idx_wdma = 0; idx_wdma < WDMA_MAX(csi); idx_wdma++) {
		for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++)
			csi->dma_error_id[idx_wdma][wdma_vc] = 0;
	}

	return 0;
}

static int csi_set_config_phy(struct is_device_csi *csi, int enable,
			      struct is_device_sensor *device, struct is_sensor_cfg *sensor_cfg)
{
	struct phy_setfile_table *phy_sf_tbl;
	int offset, ret;

	if (enable == IS_ENABLE_LINK_ONLY)
		return 0;

	if (IS_ENABLED(CONFIG_CAMERA_CIS_ZEBU_OBJ))
		return 0;

	/* if sysreg_is is secure, skip phy reset */
	if ((IS_ENABLED(SECURE_CAMERA_FACE) && IS_ENABLED(PROTECT_SYSREG_IS) &&
	     (device->ex_scenario == IS_SCENARIO_SECURE)))
		return 0;

	offset = is_vendor_is_dualized(device, device->position);
	phy_sf_tbl = &csi->phy_sf_tbl[offset];

	if (test_bit(IS_SENSOR_FRONT_SNR_STOP, &device->state))
		phy_sf_tbl->err_cnt++;

	/* PHY is configured in PHY driver */
	ret = csi_hw_s_phy_set(csi->phy, sensor_cfg->lanes, sensor_cfg->mipi_speed,
			       sensor_cfg->settle, csi->instance, csi->use_cphy, phy_sf_tbl,
			       csi->phy_reg, csi->base_reg);
	if (ret) {
		mcerr(" csi_hw_s_phy_set is fail", csi);
		return ret;
	}

	return 0;
}

static void csi_mcb_put_object(struct is_device_csi *csi)
{
	if (!csi->mcb)
		return;

	mcinfo(" MCB%d is detached.\n", csi, csi->mcb->id);

	pablo_camif_mcb_put(csi->mcb);
	csi->mcb = NULL;
}

static int csi_mcb_get_object(struct is_device_csi *csi, struct is_sensor_cfg *sensor_cfg)
{
	bool need = CALL_CSI_HW_OPS(csi, check_mcb_enable, sensor_cfg->mcb_mode);

	if (!need || csi->mcb)
		return 0;

	csi->mcb = pablo_camif_mcb_get();
	if (!csi->mcb) {
		mcerr(" Failed to get MCB", csi);
		return -ENODEV;
	}

	mcinfo(" MCB%d(mode: %s) is attached.\n", csi, csi->mcb->id,
	       get_num_to_string(sensor_cfg->mcb_mode, strmap_nfi_mode));

	return 0;
}

static void csi_bns_put_object(struct is_device_csi *csi)
{
	if (!csi->bns)
		return;

	mcinfo(" BNS is detached.\n", csi);

	pablo_camif_bns_put();
	csi->bns = NULL;
}

static int csi_bns_get_object(struct is_device_csi *csi, struct is_sensor_cfg *sensor_cfg)
{
	bool need = !csi_hw_check_bns_bypass(sensor_cfg);

	if (!need || csi->bns)
		return 0;

	csi->bns = pablo_camif_bns_get(sensor_cfg);
	if (!csi->bns) {
		mcerr(" Failed to get BNS", csi);
		return -ENODEV;
	}

	mcinfo(" BNS is attached.\n", csi);

	return 0;
}

static int csi_stream_on(struct v4l2_subdev *subdev, struct is_device_csi *csi, int enable)
{
	int ret = 0;
	u32 otf_ch, otf_out_id, link_vc;
	u32 __iomem *base_reg;
	struct is_device_sensor *device = v4l2_get_subdev_hostdata(subdev);
	struct is_sensor_cfg *sensor_cfg;
	struct is_group *group = &device->group_sensor;
	struct is_sysfs_debug *sysfs_debug = is_get_sysfs_debug();
	struct pablo_camif_otf_info *otf_info;

	FIMC_BUG(!device);

	csi->state_cnt.err = 0;
	csi->state_cnt.str = 0;
	csi->state_cnt.end = 0;
	csi->sw_checker = EXPECT_FRAME_START;
	csi->dq_toggle = 0;

	sensor_cfg = csi->sensor_cfg[csi->nfi_toggle];
	if (!sensor_cfg) {
		mcerr(" sensor cfg is null", csi);
		ret = -EINVAL;
		goto err_invalid_sensor_cfg;
	}

	ret = csi_bns_get_object(csi, sensor_cfg);
	if (ret)
		return ret;

	ret = csi_mcb_get_object(csi, sensor_cfg);
	if (ret) {
		mcerr(" Failed to call csi_mcb_get_object()", csi);
		goto err_mcb_get_object;
	}

	otf_info = &csi->otf_info;
	otf_info->max_vc_num = sensor_cfg->max_vc + 1;
	ret = csi_g_otf_ch(otf_info, group, sensor_cfg->dma_num);
	if (ret) {
		mcerr(" Failed to get OTF_OUT CH", csi);
		goto err_get_otf_out_ch;
	}

	csi_g_otf_lc(otf_info, sensor_cfg, device->state);

	ret = csi_dma_attach(csi);
	if (ret) {
		mcerr(" csi_dma_attach is failed", csi);
		goto err_dma_attach;
	}

	is_vendor_csi_stream_on(csi);

	if (test_bit(CSIS_START_STREAM, &csi->state)) {
		mcerr(" already start", csi);
		ret = -EINVAL;
		goto err_start_already;
	}

	base_reg = csi->base_reg;
	csi->hw_fcount = csi_hw_s_fcount(base_reg, CSI_VIRTUAL_CH_0, 0);
	atomic_set(&csi->chain_fcount, 0);
	csi->error_count = 0;
	csi->error_count_vc_overlap = 0;
	otf_ch = otf_info->otf_out_ch[CAMIF_OTF_OUT_SINGLE];

	ret = csi_s_fro(csi, device, otf_ch);
	if (ret) {
		mcerr(" csi_s_fro is fail", csi);
		goto err_csi_s_fro;
	}

	ret = is_hw_camif_cfg((void *)device, true);
	if (ret) {
		mcerr("hw_camif_cfg is error(%d)", csi, ret);
		goto err_camif_cfg;
	}

	ret = csi_request_irq(csi);
	if (ret) {
		mcerr(" csi_request_irq is fail", csi);
		goto err_csi_request_irq;
	}

	if (test_bit(IS_SENSOR_ONLY, &device->state) && !sysfs_debug->pattern_en)
		csi->potf = true;
	else
		csi->potf = false;

	mcinfo(" dma_num(%u), potf(%d), hw_fcount(%d)\n", csi, sensor_cfg->dma_num, csi->potf,
		csi->hw_fcount);

	/* PHY control */
	ret = csi_set_config_phy(csi, enable, device, sensor_cfg);
	if (ret)
		goto err_set_phy;

	/* CSIS core setting */
	csi_hw_s_lane(base_reg, sensor_cfg->lanes, csi->use_cphy);
	csi_hw_s_control(base_reg, CSIS_CTRL_INTERLEAVE_MODE, sensor_cfg->interleave_mode);
	csi_hw_s_control(base_reg, CSIS_CTRL_PIXEL_ALIGN_MODE, 0x1);
	csi_hw_s_control(base_reg, CSIS_CTRL_LRTE, sensor_cfg->lrte);
	csi_hw_s_control(base_reg, CSIS_CTRL_DESCRAMBLE, device->pdata->scramble);
	csi_set_config_link(csi, sensor_cfg);

	for (link_vc = CSI_VIRTUAL_CH_0; link_vc < CSI_VIRTUAL_CH_MAX; link_vc++) {
		/* clear fails alarm */
		csi->error_id[link_vc] = 0;
	}

	/* BNS configuration */
	if (csi->bns)
		pablo_camif_bns_cfg(csi->bns, sensor_cfg, otf_ch);

	if (csi->mcb)
		pablo_camif_mcb_cfg(csi->mcb, sensor_cfg, otf_ch, true);

	is_sensor_set_otf_size(device, sensor_cfg);

	/* CSIS OTF_OUT MUX configuration */
	if (csi->top) {
		memset(otf_info->link_vc_list, -1, sizeof(otf_info->link_vc_list));
		for (otf_out_id = 0; otf_out_id < otf_info->otf_out_num; otf_out_id++)
			CALL_CAMIF_TOP_OPS(csi->top, s_link_vc_list, otf_info, otf_out_id);

		CALL_CAMIF_TOP_OPS(csi->top, s_otf_out_mux, otf_info, CAMIF_OTF_OUT_SINGLE, true);
		CALL_CAMIF_TOP_OPS(csi->top, set_ibuf, otf_info, CAMIF_OTF_OUT_SINGLE,
				   sensor_cfg, csi->potf);
		CALL_CAMIF_TOP_OPS(csi->top, set_irq_msk, otf_info->csi_ch, true);
		CALL_CAMIF_TOP_OPS(csi->top, set_coutfifo, device, otf_info, CAMIF_OTF_OUT_SINGLE, true);

		otf_info->act_otf_out_num = otf_info->req_otf_out_num = 1;
	}

	ret = csi_dma_init(csi, sensor_cfg);
	if (ret) {
		mcerr(" csi_dma_init is failed", csi);
		goto err_dma_init;
	}

	/*
	 * A csis line interrupt does not used any more in actual scenario.
	 * But it can be used for debugging.
	 */
	if (!test_bit(IS_SENSOR_OTF_OUTPUT, &device->state) ||
		unlikely(is_get_debug_param(IS_DEBUG_PARAM_CSI) >= 5)) {
		/* update line_fcount for sensor_notify_by_line */
		device->line_fcount = atomic_read(&csi->fcount) + 1;

		set_bit(CSIS_LINE_IRQ_ENABLE, &csi->state);

		csi_hw_s_control(base_reg, CSIS_CTRL_LINE_RATIO,
				 sensor_cfg->input[CSI_VIRTUAL_CH_0].height * CSI_LINE_RATIO / 20);
		csi_hw_s_control(base_reg, CSIS_CTRL_ENABLE_LINE_IRQ, 0x1);

		mcinfo("start line IRQ fcount: %d, ratio: %d\n", csi, device->line_fcount,
		       CSI_LINE_RATIO);
	}

	if (!sysfs_debug->pattern_en)
		csi_hw_enable(base_reg, csi->use_cphy);

	if (unlikely(is_get_debug_param(IS_DEBUG_PARAM_CSI)))
		csi_hw_dump_all(csi, IS_REG_DUMP_TO_KLOG);

	set_bit(CSIS_START_STREAM, &csi->state);
	csi->crc_flag = false;

	return 0;

err_dma_init:
err_set_phy:
	csi_free_irq(csi);

err_csi_request_irq:
err_camif_cfg:
err_csi_s_fro:
err_start_already:
	csi_dma_detach(csi);

err_dma_attach:
err_get_otf_out_ch:
	csi_mcb_put_object(csi);
err_mcb_get_object:
	csi_bns_put_object(csi);
err_invalid_sensor_cfg:
	return ret;
}

static void csi_dma_deinit(struct is_device_csi *csi)
{
	u32 wdma_vc, idx_wdma;
	long timetowait;
	struct is_camif_wdma *wdma;

	clear_bit(CSIS_DMA_DISABLING, &csi->state);

	for (idx_wdma = 0; idx_wdma < WDMA_MAX(csi); idx_wdma++) {
		wdma = csi->wdma[idx_wdma];
		if (!wdma)
			continue;

		for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++) {
			/*
			* DMA HW doesn't have own reset register.
			* So, all virtual ch dma should be disabled
			* because previous state is remained after stream on.
			*/
			csi_s_output_dma(csi, idx_wdma, wdma_vc, false, true);
			csi_hw_dma_reset(wdma->regs_vc[wdma_vc]);
		}

		if (flush_work(&csi->wq_csis_dma))
			mcinfo("[WDMA%d] flush_work executed!\n", csi, wdma->ch);
	}

	/* Always run DMA abort done to flush data that would be remained */
	set_bit(CSIS_DMA_FLUSH_WAIT, &csi->state);

	for (idx_wdma = 0; idx_wdma < WDMA_MAX(csi); idx_wdma++) {
		wdma = csi->wdma[idx_wdma];
		if (wdma)
			csi_hw_s_control(wdma->regs_ctl, CSIS_CTRL_DMA_ABORT_REQ, true);
	}

	timetowait = wait_event_timeout(csi->dma_flush_wait_q,
		!test_bit(CSIS_DMA_FLUSH_WAIT, &csi->state), CSI_WAIT_ABORT_TIMEOUT);
	if (!timetowait)
		mcerr(" wait ABORT_DONE timeout!\n", csi);

	/* Reset DMA input MUX */
	for (idx_wdma = 0; idx_wdma < WDMA_MAX(csi); idx_wdma++) {
		wdma = csi->wdma[idx_wdma];
		if (wdma && wdma->regs_mux)
			csi_hw_s_init_input_mux(wdma->regs_mux, wdma->ch);
	}
}

static void csi_rst_bufring_cnt(struct is_device_csi *csi)
{
	u32 val;

	/*
	 * When current VC0 out type is internal FRO mode,
	 * initial bufring_cnt must be 0 due to SBWC.
	 * For internal FRO mode, the 's_frameptr()' is done by DMA start ISR.
	 */
	if (IS_CSI_VC_DUMMY_OUT(csi, 0, 0))
		val = 0;
	else
		val = 1;

	atomic_set(&csi->bufring_cnt, val);
}

static int csi_stream_off(struct v4l2_subdev *subdev, struct is_device_csi *csi)
{
	u32 __iomem *base_reg;
	struct is_device_sensor *device = v4l2_get_subdev_hostdata(subdev);
	struct pablo_camif_otf_info *otf_info;
	struct is_sensor_cfg *sensor_cfg;
	u32 otf_ch;

	FIMC_BUG(!csi);
	FIMC_BUG(!device);

	if (!test_bit(CSIS_START_STREAM, &csi->state)) {
		mcerr(" already stop", csi);
		return -EINVAL;
	}

	base_reg = csi->base_reg;
	otf_info = &csi->otf_info;
	otf_ch = otf_info->otf_out_ch[CAMIF_OTF_OUT_SINGLE];

	csi_hw_disable(base_reg);

	csi_hw_reset(base_reg);

	if (test_and_clear_bit(CSIS_LINE_IRQ_ENABLE, &csi->state))
		tasklet_kill(&csi->tasklet_csis_line);

	tasklet_kill(&csi->tasklet_csis_end);
	csi_dma_deinit(csi);

	if (csi->bns) {
#if IS_ENABLED(CONFIG_CSIS_PDP_TOP_BNS_API)
		pablo_camif_bns_reset(csi->bns, otf_ch);
#else
		pablo_camif_bns_reset(csi->bns);
#endif
		csi_bns_put_object(csi);
	}

	if (csi->mcb) {
		sensor_cfg = csi->sensor_cfg[csi->nfi_toggle];
		if (sensor_cfg)
			pablo_camif_mcb_cfg(csi->mcb, sensor_cfg, otf_ch, false);
		else
			mcerr("sensor cfg is null. mcb cannot be initialized in stream off", csi);

		csi_mcb_put_object(csi);
	}

	if (csi->top) {
		u32 otf_out_id;

		tasklet_kill(&csi->tasklet_csis_otf_cfg);

		CALL_CAMIF_TOP_OPS(csi->top, set_irq_msk, otf_info->csi_ch, false);
		for (otf_out_id = 0; otf_out_id < otf_info->otf_out_num; otf_out_id++)
			CALL_CAMIF_TOP_OPS(csi->top, s_otf_out_mux, otf_info, otf_out_id, false);

		CALL_CAMIF_TOP_OPS(csi->top, set_coutfifo, device, otf_info, CAMIF_OTF_OUT_SINGLE, false);

		otf_info->act_otf_out_num = otf_info->req_otf_out_num = 0;
	}

	atomic_set(&csi->vvalid, 0);

	/* Clear FRO related variables */
	csi_rst_bufring_cnt(csi);
	csi->otf_batch_num = 1;
	csi->dma_batch_num = 1;

	is_hw_camif_cfg((void *)device, false);

	csi_free_irq(csi);

	is_vendor_csi_stream_off(csi);

	csi_dma_detach(csi);

	clear_bit(CSIS_START_STREAM, &csi->state);

	mcinfo(" stream off done\n", csi);

	return 0;
}

static int csi_s_stream(struct v4l2_subdev *subdev, int enable)
{
	int ret = 0;
	struct is_device_csi *csi;

	FIMC_BUG(!subdev);

	csi = (struct is_device_csi *)v4l2_get_subdevdata(subdev);
	if (!csi) {
		err("csi is NULL");
		return -EINVAL;
	}

	if (enable) {
		ret = phy_power_on(csi->phy);
		if (ret)
			err("failed to csi%d power on", csi->otf_info.csi_ch);

		ret = csi_stream_on(subdev, csi, enable);
		if (ret) {
			mcerr(" csi_stream_on is fail(%d)", csi, ret);
			goto p_err;
		}

	} else {
		ret = csi_stream_off(subdev, csi);
		if (ret) {
			mcerr(" csi_stream_off is fail(%d)", csi, ret);
			goto p_err;
		}

		ret = phy_power_off(csi->phy);
		if (ret)
			err("failed to csi%d power off", csi->otf_info.csi_ch);
	}

p_err:
	mdbgd_front("%s(%d)\n", csi, __func__, ret);

	return ret;
}

static void csi_set_internal_subdev(struct is_device_csi *csi,
	struct pablo_internal_subdev *i_subdev, struct is_vci_config *vci_cfg, u32 link_vc,
	u32 max_target_fps)
{
	u32 w, h, bits_per_pixel, buffer_num;
	const char *type_name;
	struct is_core *core = is_get_is_core();
	struct is_mem *mem;
	struct pablo_dummy_buf *pdb;

	w = vci_cfg->width;
	h = vci_cfg->height;

	/* VC type dependent value setting */
	switch (vci_cfg->type) {
	case VC_TAILPDAF:
		if (CHECK_PACKED_EN(vci_cfg->extformat))
			bits_per_pixel = 10;
		else
			bits_per_pixel = 16;

		buffer_num =
			CALL_HW_CHAIN_INFO_OPS(&core->hardware, get_pdaf_buf_num, max_target_fps);
		if (!buffer_num)
			buffer_num = SUBDEV_INTERNAL_BUF_MAX;
		type_name = "VC_TAILPDAF";
		break;
	case VC_EMBEDDED:
		bits_per_pixel = 8;
		buffer_num = SUBDEV_INTERNAL_BUF_MAX;
		type_name = "VC_EMBEDDED";
		break;
	case VC_DUMMY:
		pdb = pablo_dummy_buf_get();
		CALL_DUMMY_BUF_OPS(pdb, alloc);
		if (test_bit(PABLO_SUBDEV_ALLOC, &pdb->sd.state))
			return;

		minfo("[PABLO_DUMMY] not available(%dx%d)", csi, pdb->sd.width, pdb->sd.height);

		/* Just reuse a single buffer for every FRO DMAs */
		bits_per_pixel = 16;
		buffer_num = 1;
		type_name = "VC_DUMMY";
		break;
	case VC_VPDAF:
		if (CHECK_PACKED_EN(vci_cfg->extformat))
			bits_per_pixel = 10;
		else
			bits_per_pixel = 16;

		buffer_num =
			CALL_HW_CHAIN_INFO_OPS(&core->hardware, get_pdaf_buf_num, max_target_fps);
		if (!buffer_num)
			buffer_num = SUBDEV_INTERNAL_BUF_MAX;
		type_name = "VC_VPDAF";
		break;
	default:
		mwarn("[CSI%d][VC%d] wrong internal vc type(%d)", csi, csi->otf_info.csi_ch,
			link_vc, vci_cfg->type);
		return;
	}

	mem = CALL_HW_CHAIN_INFO_OPS(&core->hardware, get_iommu_mem, GROUP_ID_SS0, false);
	pablo_internal_subdev_probe(i_subdev, csi->instance, mem, type_name);

	vci_cfg->buffer_num = buffer_num;

	i_subdev->width = w;
	i_subdev->height = h;
	i_subdev->num_planes = 1;
	i_subdev->num_batch = 1;
	i_subdev->num_buffers = buffer_num;
	i_subdev->bits_per_pixel = bits_per_pixel;
	i_subdev->memory_bitwidth = bits_per_pixel;
	i_subdev->size[0] =
		ALIGN(DIV_ROUND_UP(i_subdev->width * i_subdev->memory_bitwidth, BITS_PER_BYTE),
			32) *
		i_subdev->height;
}

#define SAME_BUF_SIZE(curr, next) ((curr->width == next->width) && (curr->height == next->height))
static void csi_set_internal_subdevs(struct is_device_csi *csi,
	struct pablo_internal_subdev (*arr_sd)[DMA_VIRTUAL_CH_MAX],
	struct is_sensor_cfg *sensor_cfg)
{
	u32 wdma_vc, idx_wdma, link_vc;
	struct is_vci_config *vci_cfg;
	struct pablo_internal_subdev *sd;
	struct is_device_sensor *device;

	device = container_of(csi->subdev, struct is_device_sensor, subdev_csi);

	for (idx_wdma = 0; idx_wdma < sensor_cfg->dma_num; idx_wdma++) {
		for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++) {
			sd = &arr_sd[idx_wdma][wdma_vc];
			vci_cfg = &sensor_cfg->output[idx_wdma][wdma_vc];

			if (test_bit(PABLO_SUBDEV_ALLOC, &sd->state)) {
				if (SAME_BUF_SIZE(sd, vci_cfg))
					continue;

				if (CALL_I_SUBDEV_OPS(sd, free, sd))
					mcerr("[WDMA_IDX%d][VC%d][%s] is_subdev_internal_close is fail",
					      csi, idx_wdma, wdma_vc, sd->name);
			}

			if (vci_cfg->type == VC_NOTHING)
				continue;

			link_vc = sensor_cfg->link_vc[idx_wdma][wdma_vc];

			csi_set_internal_subdev(csi, sd, vci_cfg, link_vc, device->max_target_fps);
		}
	}
}

static int csi_s_format(struct v4l2_subdev *subdev, v4l2_subdev_config_t *cfg,
			struct v4l2_subdev_format *fmt)
{
	struct is_device_csi *csi;
	struct is_device_sensor *device;
	struct is_sensor_cfg *sensor_cfg;
	int ret;

	FIMC_BUG(!subdev);
	FIMC_BUG(!fmt);

	csi = (struct is_device_csi *)v4l2_get_subdevdata(subdev);
	if (!csi) {
		err("csi is NULL");
		return -ENODEV;
	}

	device = v4l2_get_subdev_hostdata(subdev);
	if (!device) {
		merr("device is NULL", csi);
		return -ENODEV;
	}

	csi->nfi_toggle = false;
	csi->nfi_toggle_end_intr = false;
	sensor_cfg = csi->sensor_cfg[csi->nfi_toggle] = device->cfg[device->nfi_toggle];
	if (!sensor_cfg) {
		merr("sensor cfg is invalid", csi);
		return -EINVAL;
	}

	ret = csi_bns_get_object(csi, sensor_cfg);
	if (ret)
		return ret;

	if (is_get_debug_param(IS_DEBUG_PARAM_PHY_TUNE)) {
		csi->f_id_dec = false;
		csi->dma_batch_num = 1;
	} else {
		if (sensor_cfg->ex_mode == EX_DUALFPS_960) {
			csi->f_id_dec = true;
			csi->dma_batch_num = 960 / 60;
		} else if (sensor_cfg->ex_mode == EX_DUALFPS_480) {
			csi->f_id_dec = true;
			csi->dma_batch_num = 480 / 60;
		} else {
			csi->f_id_dec = false;
			csi->dma_batch_num = 1;
		}
	}

	csi_rst_bufring_cnt(csi);

	is_sensor_set_otf_size(device, sensor_cfg);

	csi_set_internal_subdevs(csi, csi->i_subdev[csi->nfi_toggle], sensor_cfg);

	mdbgd_front("%s(%dx%d, %X)\n", csi, __func__, fmt->format.width, fmt->format.height,
		    fmt->format.code);
	return 0;
}

/*
 * Helper function to check NFI (Next Frame ID) buffer size.
 * The function checks whether the allocated DMA buffer size is smaller than the
 * required sensor input size (width × height).  If it is smaller the buffer is skipped.
 */
static inline bool csi_insufficient_nfi_buf_size(struct is_device_csi *csi,
						 struct is_camif_wdma *wdma, u32 wdma_vc,
						 u32 link_vc)
{
	struct is_device_sensor *sensor;
	size_t sz_buf, sz_sensor, w, h;
	const struct is_sensor_cfg *cfg;

	if (!test_bit(CSIS_NFI_ENABLE, &csi->state))
		return false;

	sensor = container_of(csi->subdev, struct is_device_sensor, subdev_csi);
	sz_buf = sensor->dma_output[wdma_vc].size;

	cfg = csi->sensor_cfg[csi->nfi_toggle];
	w = cfg->input[link_vc].width;
	h = cfg->input[link_vc].height;
	sz_sensor = w * h;

	if (sz_buf < sz_sensor) {
		mcwarn("[WDMA%d][VC%d] buffer size is smaller than sensor. buf(%zu) < sen(%zux%zu)",
		       csi, wdma->ch, wdma_vc, sz_buf, w, h);
		return true;
	}

	return false;
}

/* External only */
static int csi_s_buffer(struct v4l2_subdev *subdev, void *buf, unsigned int *vcp)
{
	struct is_device_csi *csi;
	struct is_frame *frame;
	struct pablo_camif_otf_info *otf_info;
	struct is_camif_wdma *wdma;
	struct pablo_internal_subdev *i_subdev;
	u32 link_vc, idx_wdma, wdma_vc;
	unsigned long flag;
	int ret;

	FIMC_BUG(!subdev);

	csi = (struct is_device_csi *)v4l2_get_subdevdata(subdev);
	if (unlikely(csi == NULL)) {
		err("csi is NULL");
		return -EINVAL;
	}

	otf_info = &csi->otf_info;

	/* for virtual channels */
	frame = (struct is_frame *)buf;
	if (!frame) {
		err("frame is NULL");
		return -EINVAL;
	}

	link_vc = *vcp;
	ret = csi_linkvc_to_dmavc(csi, link_vc, &idx_wdma, &wdma_vc);
	if (ret)
		return ret;

	msrdbgs(1, "[CSI%d/VC%d][DMA%d/VC%d] %s\n", csi, csi, frame, otf_info->csi_ch, link_vc,
		idx_wdma, wdma_vc, __func__);

	wdma = csi->wdma[idx_wdma];
	if (!wdma) {
		merr("[CSI%d][VC%d] wdma is NULL", csi, otf_info->csi_ch, wdma_vc);
		return -ENODEV;
	}

	i_subdev = &csi->i_subdev[csi->nfi_toggle][idx_wdma][wdma_vc];
	if (INTERNAL_BUF_ONLY(i_subdev, csi, idx_wdma, wdma_vc)) {
		merr("[CSI%d/VC%d][DMA%d/VC%d] INTERNAL ONLY!!", csi, otf_info->csi_ch, link_vc,
		     idx_wdma, wdma_vc);
		return -EINVAL;
	}

	if (csi_insufficient_nfi_buf_size(csi, wdma, wdma_vc, link_vc))
		return -EINVAL;

	spin_lock_irqsave(&csi->dma_seq_slock, flag);

	if (!IS_CSI_VC_DUMMY_OUT(csi, idx_wdma, wdma_vc))
		csi_s_frameptr(csi, idx_wdma, wdma_vc, false);

	csi_s_buf_addr(csi, frame, idx_wdma, wdma_vc);
	csi_s_output_dma(csi, idx_wdma, wdma_vc, true, false);

	spin_unlock_irqrestore(&csi->dma_seq_slock, flag);

	return 0;
}

static int csi_g_errorCode(struct v4l2_subdev *subdev, u32 *errorCode)
{
	int ret = 0;
	int link_vc;
	struct is_device_csi *csi;

	FIMC_BUG(!subdev);

	csi = (struct is_device_csi *)v4l2_get_subdevdata(subdev);
	if (!csi) {
		err("csi is NULL");
		return -EINVAL;
	}

	for (link_vc = CSI_VIRTUAL_CH_0; link_vc < CSI_VIRTUAL_CH_MAX; link_vc++)
		*errorCode |= csi->error_id_last[link_vc];

	return ret;
}

static const struct v4l2_subdev_video_ops video_ops = {
	.s_stream = csi_s_stream,
	.s_rx_buffer = csi_s_buffer,
	.g_input_status = csi_g_errorCode,
};

static const struct v4l2_subdev_pad_ops pad_ops = {
	.set_fmt = csi_s_format,
};

static const struct v4l2_subdev_ops subdev_ops = {
	.core = &core_ops,
	.video = &video_ops,
	.pad = &pad_ops,
};

static int is_csi_g_phy_sfr(struct phy_sfr_info **phy_sfr, int *sz, struct device_node *np)
{
	struct property *prop;
	int i_prop = 0;
	size_t size, max_elem_size, elem_size;
	int ret = 0;

	size = sizeof(struct phy_sfr_info);
	max_elem_size = size / sizeof(u32);

	for_each_property_of_node(np, prop) {
		dbg("%s[%s]: property #%d\n", np->name, prop->name, i_prop);
		i_prop++;
	}

	*sz = i_prop - 1;
	*phy_sfr = pablo_calloc(i_prop, size, GFP_KERNEL);
	if (!(*phy_sfr)) {
		err("failed to alloc of %s prop", np->name);
		return -ENOMEM;
	}

	i_prop = 0;
	for_each_property_of_node(np, prop) {
		if (i_prop >= *sz)
			break;

		elem_size = of_property_count_u32_elems(np, prop->name);
		if (elem_size > max_elem_size) {
			err("%s[%s] too many elements %zu\n", np->name, prop->name, elem_size);
			continue;
		} else if (elem_size < (max_elem_size - 1)) {
			err("%s[%s] too small elements %zu\n", np->name, prop->name, elem_size);
			continue;
		}

		ret = of_property_read_u32_array(np, prop->name, (u32 *)&(*phy_sfr)[i_prop],
						 elem_size);
		if (ret) {
			err("failed of_property_read_u32_array: %s[%s] ret(%d)", np->name,
				prop->name, ret);

			pablo_free(*phy_sfr);
			*sz = 0;

			return ret;
		}

		/* 'lane == max_lane' indicates global setting for every lane */
		if (elem_size == max_elem_size - 1)
			(*phy_sfr)[i_prop].lane = (*phy_sfr)[i_prop].max_lane;

		dbg("%s[%s] addr(%04X) start_bit(%d) bit_width(%d) val(%08X) index(%d) lane(%d/%d)\n",
		     np->name, prop->name, (*phy_sfr)[i_prop].addr, (*phy_sfr)[i_prop].start,
		     (*phy_sfr)[i_prop].width, (*phy_sfr)[i_prop].val, (*phy_sfr)[i_prop].index,
		     (*phy_sfr)[i_prop].lane, (*phy_sfr)[i_prop].max_lane);

		i_prop++;
	}

	return ret;
}

static int pablo_csi_g_phy_eq(struct phy_setfile_table *phy_sf_tbl, struct device_node *np)
{
	int ret;
	struct device_node *eq_np, *keys_np;
	struct phy_setfile *eq_sf, *sf;
	int eq_cnt;
	u32 i = 0, grp_speed = 0, grp_band = 0, grp_id = 0, grp_cnt = 0;
	u32 speed, band, ofs;

	eq_cnt = of_get_child_count(np);
	eq_sf = pablo_calloc(eq_cnt, sizeof(struct phy_setfile), GFP_KERNEL);
	if (!eq_sf) {
		err("failed to alloc eq setfile %d", eq_cnt);
		return -ENOMEM;
	}

	for_each_child_of_node(np, eq_np) {
		sf = &eq_sf[i];

		speed = 0;
		band = 0;

		keys_np = of_get_child_by_name(eq_np, "keys");
		if (keys_np) {
			of_property_read_u32(keys_np, "speed", &speed);
			of_property_read_u32(keys_np, "band", &band);
		}

		if (speed != grp_speed || band != grp_band) {
			/* Store previous group info */
			for (ofs = 1; ofs <= grp_cnt; ofs++)
				eq_sf[i - ofs].grp_cnt = grp_cnt;

			/* Start new group */
			grp_id = 0;
			grp_cnt = 1;
			grp_speed = speed;
			grp_band = band;
		} else {
			grp_cnt++;
		}

		/* Last EQ setfile */
		if (i == (eq_cnt - 1)) {
			/* Store current group info */
			for (ofs = 0; ofs < grp_cnt; ofs++)
				eq_sf[i - ofs].grp_cnt = grp_cnt;
		}

		sf->mipi_speed = speed;
		sf->rf_band = band;
		sf->grp_id = grp_id++;

		ret = is_csi_g_phy_sfr(&sf->phy_sfr_info, &sf->phy_sfr_cnt, eq_np);
		if (ret)
			goto err;

		i++;
	}

	phy_sf_tbl->eq_sf = eq_sf;
	phy_sf_tbl->eq_cnt = eq_cnt;

	return 0;

err:
	while (i--) {
		sf = &eq_sf[i];
		pablo_free(sf->phy_sfr_info);
	}

	pablo_free(eq_sf);

	return ret;
}

static int is_csi_get_phy_setfile_from_dt(
	struct phy_setfile_table *phy_sf_tbl, struct device_node *np)
{
	struct phy_setfile *sf;
	struct device_node *child;
	int i_child = 0, cnt_child;
	int ret;

	cnt_child = of_get_child_count(np); /* It includes EQ table. */
	if ((cnt_child - 1) > PPS_MAX) {
		err("invalid phy setfile count %d", cnt_child);
		return -EINVAL;
	}

	phy_sf_tbl->sf = pablo_calloc(PPS_MAX, sizeof(struct phy_setfile), GFP_KERNEL);
	if (!phy_sf_tbl->sf) {
		err("failed to alloc phy setfile");
		return -ENOMEM;
	}

	for_each_child_of_node(np, child) {
		/* Setfile without EQ */
		if (strcmp(child->name, "eq")) {
			sf = &phy_sf_tbl->sf[i_child];
			ret = is_csi_g_phy_sfr(&sf->phy_sfr_info, &sf->phy_sfr_cnt, child);
			if (ret) {
				of_node_put(child);

				while (i_child--) {
					sf = &phy_sf_tbl->sf[i_child];
					pablo_free(sf->phy_sfr_info);
				}

				pablo_free(phy_sf_tbl->sf);

				return ret;
			}

			i_child++;
		} else {
			ret = pablo_csi_g_phy_eq(phy_sf_tbl, child);
			if (ret) {
				err("failed to get phy eq tables");
				goto out;
			}
		}
	}

	return 0;

out:
	i_child = PPS_MAX;
	while (i_child--) {
		sf = &phy_sf_tbl->sf[i_child];
		pablo_free(sf->phy_sfr_info);
	}

	pablo_free(phy_sf_tbl->sf);

	return ret;
}

static int is_csi_get_phy_setfile(struct v4l2_subdev *subdev)
{
	struct is_device_sensor *sensor = v4l2_get_subdev_hostdata(subdev);
	struct is_device_csi *csi = v4l2_get_subdevdata(subdev);
	struct device *dev = &sensor->pdev->dev;
	struct device_node *sf_node;
	int ret = 0, elems = 0, i;

	elems = of_property_count_u32_elems(dev->of_node, "phy_setfile");
	if (elems <= 0)
		return elems;

	minfo("[CSI%d] Has %d phy setfile in DT\n", csi, csi->otf_info.csi_ch, elems);

	csi->phy_sf_tbl = devm_kcalloc(dev, elems, sizeof(struct phy_setfile_table), GFP_KERNEL);
	if (!csi->phy_sf_tbl)
		return -ENOMEM;

	for (i = 0; i < elems; i++) {
		sf_node = of_parse_phandle(dev->of_node, "phy_setfile", i);
		if (sf_node) {
			ret = is_csi_get_phy_setfile_from_dt(&csi->phy_sf_tbl[i], sf_node);
			if (ret) {
				err("failed to get phy setfile from device tree(%d)", ret);
				goto out;
			}
			minfo("[CSI%d] %d index phy setfile is getting from DT\n", csi,
			      csi->otf_info.csi_ch, i);
		}
	}

	return 0;

out:
	devm_kfree(dev, csi->phy_sf_tbl);

	return ret;
}

u32 csi_hw_g_bpp(u32 hwformat)
{
	u32 bitperpixel;

	switch (hwformat) {
	case HW_FORMAT_RAW8:
		bitperpixel = 8;
		break;
	case HW_FORMAT_RAW10:
		bitperpixel = 10;
		break;
	case HW_FORMAT_RAW12:
		bitperpixel = 12;
		break;
	case HW_FORMAT_RAW14:
		bitperpixel = 14;
		break;
	default:
		bitperpixel = 16;
	}

	return bitperpixel;
}

void csi_unset_nfi(struct is_device_csi *csi)
{
	int idx_wdma, wdma_vc;
	struct is_sensor_cfg *sensor_cfg = csi->sensor_cfg[csi->nfi_toggle];

	if (sensor_cfg && csi_hw_check_bns_bypass(sensor_cfg))
		csi_bns_put_object(csi);

	if (sensor_cfg && !CALL_CSI_HW_OPS(csi, check_mcb_enable, sensor_cfg->mcb_mode))
		csi_mcb_put_object(csi);

	idx_wdma = find_first_bit(&csi->nfi_wdma_idx, CSIS_MAX_NUM_DMA_ATTACH);
	while (idx_wdma < CSIS_MAX_NUM_DMA_ATTACH) {
		clear_bit(idx_wdma, &csi->nfi_wdma_idx);
		_csi_dma_detach(csi, idx_wdma);
		idx_wdma = find_next_bit(&csi->nfi_wdma_idx, CSIS_MAX_NUM_DMA_ATTACH, idx_wdma + 1);
	}

	/* NFI_WA_DMA_OFF_TO_ON: Clear state */
	for (idx_wdma = 0; idx_wdma < CSIS_MAX_NUM_DMA_ATTACH; idx_wdma++) {
		for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++)
			csi->wdma_off[idx_wdma][wdma_vc] = false;
	}
	clear_bit(CSIS_NFI_ENABLE, &csi->state);
}

void csi_set_nfi(struct is_device_csi *csi, struct is_sensor_cfg *sensor_cfg, bool next_toggle)
{
	u32 otf_ch = csi->otf_info.otf_out_ch[CAMIF_OTF_OUT_SINGLE];
	struct pablo_internal_subdev(*arr_sd)[DMA_VIRTUAL_CH_MAX] = csi->i_subdev[next_toggle];
	struct is_sensor_cfg *curr_sensor_cfg = csi->sensor_cfg[!next_toggle];
	struct is_vci_config *vci_config;
	int ret, idx_wdma, wdma_vc;

	/* NFI_WA_DMA_OFF_TO_ON: Set state to know that which current VC is off. */
	set_bit(CSIS_NFI_ENABLE, &csi->state);
	for (idx_wdma = 0; idx_wdma < sensor_cfg->dma_num; idx_wdma++) {
		for (wdma_vc = DMA_VIRTUAL_CH_0; wdma_vc < DMA_VIRTUAL_CH_MAX; wdma_vc++) {
			vci_config = &curr_sensor_cfg->output[idx_wdma][wdma_vc];
			if (vci_config->hwformat == HW_FORMAT_UNKNOWN)
				csi->wdma_off[idx_wdma][wdma_vc] = true;
			else
				csi->wdma_off[idx_wdma][wdma_vc] = false;
		}
	}

	ret = csi_bns_get_object(csi, sensor_cfg);
	if (ret)
		return;

	if (csi->bns)
		pablo_camif_bns_cfg(csi->bns, sensor_cfg, otf_ch);

	ret = csi_mcb_get_object(csi, sensor_cfg);
	if (ret)
		return;

	if (csi->mcb)
		pablo_camif_mcb_cfg(csi->mcb, sensor_cfg, otf_ch, true);

	csi_set_config_link(csi, sensor_cfg);

	CALL_CAMIF_TOP_OPS(
		csi->top, set_ibuf, &csi->otf_info, CAMIF_OTF_OUT_SINGLE, sensor_cfg, csi->potf);

	/* DMA attach */
	for (idx_wdma = curr_sensor_cfg->dma_num; idx_wdma < sensor_cfg->dma_num; idx_wdma++) {
		ret = _csi_dma_attach(csi, idx_wdma, sensor_cfg->wdma_ch_hint);
		if (ret == -EBUSY) {
			continue;
		} else if (ret) {
			mcerr("[WDMA%d] failed to call _csi_dma_attach(): %d", csi, idx_wdma, ret);
			return;
		}
		set_bit(idx_wdma, &csi->nfi_wdma_idx);
	}

	csis_s_vc_dma_internals(csi, arr_sd, next_toggle, sensor_cfg->dma_num);
	csi_s_config_dma(csi, sensor_cfg, arr_sd);

	if (unlikely(is_get_debug_param(IS_DEBUG_PARAM_CSI)))
		csi_hw_dump_all(csi, IS_REG_DUMP_TO_KLOG);
}

int csi_prepare_nfi(struct is_device_csi *csi, struct is_sensor_cfg *sensor_cfg, bool next_toggle)
{
	struct pablo_internal_subdev(*arr_sd)[DMA_VIRTUAL_CH_MAX] = csi->i_subdev[next_toggle];
	int ret;

	csi_set_internal_subdevs(csi, arr_sd, sensor_cfg);

	ret = csi_dma_alloc_i_subdev(csi, arr_sd, sensor_cfg->dma_num);
	if (ret) {
		mcerr("failed to csi_dma_alloc_i_subdev(%d)", csi, ret);
		return ret;
	}

	return 0;
}

int pablo_csi_probe(void *parent, u32 device_id, u32 ch, int wdma_ch_hint)
{
	int ret = 0;
	struct v4l2_subdev *subdev_csi;
	struct is_device_csi *csi;
	struct is_device_sensor *device = parent;
	struct is_core *core;
	struct resource *res;
	struct platform_device *pdev;
	struct device *dev;
	struct device_node *dnode;
	char name[IS_STR_LEN];
	struct pablo_camif_otf_info *otf_info;

	FIMC_BUG(!device);

	pdev = device->pdev;
	dev = &pdev->dev;
	dnode = dev->of_node;

	FIMC_BUG(!device->pdata);

	csi = devm_kzalloc(dev, sizeof(struct is_device_csi), GFP_KERNEL);
	if (!csi) {
		merr("failed to alloc memory for CSI device", device);
		ret = -ENOMEM;
		goto err_alloc_csi;
	}

	/* CSI */
	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "csi");
	if (!res) {
		probe_err("failed to get memory resource for CSI");
		ret = -ENODEV;
		goto err_get_csi_res;
	}

	snprintf(name, IS_STR_LEN, "CSI%d", ch);
	is_debug_memlog_alloc_dump(res->start, 0, resource_size(res), name);

	csi->regs_start = res->start;
	csi->regs_end = res->end;
	csi->base_reg = devm_ioremap(dev, res->start, resource_size(res));
	if (!csi->base_reg) {
		probe_err("can't ioremap for CSI");
		ret = -ENOMEM;
		goto err_ioremap_csi;
	}

	csi->irq = platform_get_irq_byname(pdev, "csi");
	if (csi->irq < 0) {
		probe_err("failed to get IRQ resource for CSI: %d", csi->irq);
		ret = csi->irq;
		goto err_get_csi_irq;
	}

	/* PHY */
	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "phy");
	if (!res) {
		probe_err("failed to get memory resource for PHY");
		ret = -ENODEV;
		goto err_get_phy_res;
	}

	if (ch == CSI_ID_A) {
		snprintf(name, IS_STR_LEN, "PHY%d", ch);
		is_debug_memlog_alloc_dump(res->start, 0, resource_size(res), name);
	}

	csi->phy_reg = devm_ioremap(dev, res->start, resource_size(res));
	if (!csi->phy_reg) {
		probe_err("can't ioremap for PHY");
		ret = -ENOMEM;
		goto err_ioremap_phy;
	}

	csi->phy = devm_phy_get(dev, "csis_dphy");
	if (IS_ERR(csi->phy)) {
		probe_err("failed to get PHY device for CSI");
		ret = PTR_ERR(csi->phy);
		goto err_get_phy_dev;
	}

	/* FRO */
	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "fro");
	if (!res) {
		probe_warn("failed to get memory resource for FRO");
		csi->fro_reg = NULL;
	} else {
		csi->fro_reg = devm_ioremap(dev, res->start, resource_size(res));
		if (!csi->fro_reg) {
			probe_err("can't ioremap for FRO");
			ret = -ENOMEM;
			goto err_ioremap_fro;
		}
	}

	/* EMB_LC MUX */
	res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "emb_lc");
	if (res) {
		csi->emb_lc_reg = devm_ioremap(dev, res->start, resource_size(res));
		if (!csi->emb_lc_reg) {
			probe_err("can't ioremap for EMB_LC MUX");
			ret = -ENOMEM;
			goto err_ioremap_emb_lc_mux;
		}
	}

	otf_info = &csi->otf_info;
	otf_info->csi_ch = ch;
	csi->wdma_ch_hint = wdma_ch_hint;
	csi->device_id = device_id;
	csi->use_cphy = device->pdata->use_cphy;
	minfo("[CSI%d] use_cphy(%d)\n", csi, otf_info->csi_ch, csi->use_cphy);

	subdev_csi = devm_kzalloc(dev, sizeof(struct v4l2_subdev), GFP_KERNEL);
	if (!subdev_csi) {
		merr("subdev_csi is NULL", device);
		ret = -ENOMEM;
		goto err_alloc_subdev_csi;
	}

	device->subdev_csi = subdev_csi;

	csi->subdev = &device->subdev_csi;
	core = device->private_data;

	snprintf(csi->name, IS_STR_LEN, "CSI%d", otf_info->csi_ch);


	/*
	 * Setup tasklets
	 *
	 * These should always be enabled to handle abnormal IRQ from CSI
	 * for PHY tuning sequence.
	 */
	pkv_tasklet_setup(&csi->tasklet_csis_end, tasklet_csis_end);
	pkv_tasklet_setup(&csi->tasklet_csis_line, tasklet_csis_line);
	pkv_tasklet_setup(&csi->tasklet_csis_otf_cfg, tasklet_csis_otf_cfg);

	csi->workqueue = alloc_workqueue("is-csi/[H/U]", WQ_HIGHPRI | WQ_UNBOUND, 0);
	if (!csi->workqueue)
		probe_warn("failed to alloc CSI own workqueue, will be use global one");

	v4l2_subdev_init(subdev_csi, &subdev_ops);
	v4l2_set_subdevdata(subdev_csi, csi);
	v4l2_set_subdev_hostdata(subdev_csi, device);
	snprintf(subdev_csi->name, sizeof(subdev_csi->name), "csi-subdev.%d", ch);
	ret = v4l2_device_register_subdev(&device->v4l2_dev, subdev_csi);
	if (ret) {
		merr("v4l2_device_register_subdev is fail(%d)", device, ret);
		goto err_reg_v4l2_subdev;
	}

	spin_lock_init(&csi->dma_seq_slock);
	spin_lock_init(&csi->dma_irq_slock);

	init_waitqueue_head(&csi->dma_flush_wait_q);

	ret = is_csi_get_phy_setfile(subdev_csi);
	if (ret) {
		merr("failed to get phy setfile(%d)", device, ret);
		ret = -EINVAL;
		goto err_get_phy_setfile;
	}

	set_csi(csi, ch);
	csi->ops = csi_hw_get_ops();

	minfo("[CSI%d] %s(%d)\n", csi, otf_info->csi_ch, __func__, ret);
	return 0;

err_get_phy_setfile:
err_reg_v4l2_subdev:
	devm_kfree(dev, subdev_csi);
	device->subdev_csi = NULL;

err_alloc_subdev_csi:
	if (csi->emb_lc_reg)
		devm_iounmap(dev, csi->emb_lc_reg);

err_ioremap_emb_lc_mux:
	if (csi->fro_reg)
		devm_iounmap(dev, csi->fro_reg);

err_ioremap_fro:
	devm_phy_put(dev, csi->phy);

err_get_phy_dev:
	devm_iounmap(dev, csi->phy_reg);

err_ioremap_phy:
err_get_phy_res:
err_get_csi_irq:
	devm_iounmap(dev, csi->base_reg);

err_ioremap_csi:
err_get_csi_res:
	devm_kfree(dev, csi);

err_alloc_csi:
	err("[SS%d][CSI%d] %s: %d", device_id, ch, __func__, ret);
	return ret;
}

void pablo_csi_remove(void *parent, u32 ch)
{
	struct is_device_sensor *device = parent;
	struct v4l2_subdev *subdev_csi = device->subdev_csi;
	struct is_device_csi *csi = v4l2_get_subdevdata(subdev_csi);

	v4l2_device_unregister_subdev(subdev_csi);
	destroy_workqueue(csi->workqueue);
}

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
static struct pablo_kunit_csi_func pablo_kunit_csi_test = {
	.csi_s_buf_addr_internal = csi_s_buf_addr_internal,
	.csi_dma_work_fn = csi_dma_work_fn,
	PKV_ASSIGN_TASKLET_CALLBACK(csis_line),
	.csi_hw_dump_all = csi_hw_dump_all,
	.csi_hw_g_bpp = csi_hw_g_bpp,
};

struct pablo_kunit_csi_func *pablo_kunit_get_csi_test(void)
{
	return &pablo_kunit_csi_test;
}
KUNIT_EXPORT_SYMBOL(pablo_kunit_get_csi_test);
#endif

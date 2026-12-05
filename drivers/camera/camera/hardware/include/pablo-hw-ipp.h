/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef PABLO_HW_IPP_H
#define PABLO_HW_IPP_H

#include "is-hw.h"
#include "is-param.h"
#include "pablo-hw-common-dma-client.h"
#include "pablo-hw-api-ipp.h"
#include "pablo-internal-subdev-ctrl.h"

#define UTL_ALIGN_UP(a, b) (DIV_ROUND_UP(a, b) * (b))

struct is_hw_ipp_iq {
	struct cr_set	*regs;
	u32		size;
	spinlock_t	slock;

	u32		fcount;
	unsigned long	state;
};

struct is_hw_ipp_stat {
	struct ipp_pre pre;
	struct ipp_awb awb;
	struct ipp_ae ae;
};


struct is_hw_ipp {
	struct is_lib_isp		lib[IS_STREAM_COUNT];
	struct taa_param_set		param_set[IS_STREAM_COUNT];
	struct pablo_common_dma_client	dma[IPP_DMA_NUM];
	struct is_ipp_config		config;
	ulong				irq_state[IPP_INT_NUM];
	unsigned long			event_state;
	bool				hw_fro_en;

	bool				is_sfr_dumped;

	struct is_hw_ipp_iq		iq_set;
	struct is_hw_ipp_iq		cur_iq_set;
	struct is_hw_ipp_stat		stat[IPP_STAT_BUF_NUM];

	enum ipp_input_path		input;
	struct ipp_size_cfg		size;

	struct tasklet_struct		end_tasklet;
	atomic_t			isr_run_count;
	wait_queue_head_t		isr_wait_queue;
	spinlock_t			slock_shot;

	struct pablo_internal_subdev	subdev[IS_IPP_SUBDEV_NUM];

	/* icpu */
	struct pablo_icpu_adt		*icpu_adt;
	struct pablo_rta_frame_info	prfi[IS_STREAM_COUNT];

	/* for frame count management */
	atomic_t			start_fcount;

	/* for corex delay */
	/* sensor itf */
	struct is_sensor_interface	*sensor_itf[IS_STREAM_COUNT];
	/* store sensor vvalid time */
	u32				vvalid_time;
	/* store corex delay time */
	u32				corex_delay_time;
	/* ignore corex delay for seamless mode change*/
	u32				ignore_corex_delay;
	struct is_priv_buf			*pb_camera_pool;
};

void is_ipp_hw_s_int1_status(struct is_hw_ip *hw_ip, enum ipp_event_type type);
void is_ipp_hw_s_int2_status(struct is_hw_ip *hw_ip, enum ipp_event_type type);
void is_ipp_hw_c_int1(struct is_hw_ip *hw_ip);
void is_ipp_hw_c_int2(struct is_hw_ip *hw_ip);
#endif

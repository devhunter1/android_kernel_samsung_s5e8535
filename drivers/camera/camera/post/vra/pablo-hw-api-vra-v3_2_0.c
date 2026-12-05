// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung EXYNOS CAMERA PostProcessing VRA driver
 *
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-hw-api-vra.h"
#include "pablo-hw-reg-vra-v3_2_0.h"

static const struct vra_variant vra_variant[] = {
	{
		.limit_input = {
			.min_w		= 320,
			.min_h		= 240,
			.max_w		= 640,
			.max_h		= 480,
		},
		.version		= IP_VERSION,
	},
};

const struct vra_variant *camerapp_hw_vra_get_size_constraints(void __iomem *base_addr)
{
	const struct vra_variant *constraints;
	/* u32 version = camerapp_hw_vra_get_ver(base_addr); */

	vra_dbg("[VRA]\n");
	constraints = vra_variant;

	return constraints;
}

u32 camerapp_hw_vra_get_ver(void __iomem *base_addr)
{
	vra_dbg("[VRA]\n");
	return is_hw_get_reg(base_addr, &vra_regs[VRA_R_VRA31_VERSION_INFO]);
}

void camerapp_hw_vra_start(void __iomem *base_addr)
{
	u32 active = is_hw_get_field(base_addr, &vra_regs[VRA_R_VRA31_CNN_IDLENESS_STATUS],
								&vra_fields[VRA_F_VRA31_CNN_IDLENESS_STATUS]);
	vra_dbg("[VRA] active (%d)\n", active);

	is_hw_set_reg(base_addr, &vra_regs[VRA_R_VRA31_IP_PROCESSING], 1);
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_CNNNFD_CNNAXIM_GO], 1);
}

void camerapp_hw_vra_stop(void __iomem *base_addr)
{
	u32 reset_count = 0;

	vra_dbg("[VRA]\n");

	/* Disable interrupts */
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_CONTINT_VRAV31_INT0_ENABLE], 0);
	/* Disable IP */
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_VRA31_CNN_ENABLE], 0);
	/* Wait for inactive status */
	do {
		reset_count++;
		if (reset_count > VRA_SW_RESET_COUNT) {
			vra_info("[VRA][err] fail to wait for inactive status (%d). return!\n",
				is_hw_get_field(base_addr, &vra_regs[VRA_R_VRA31_CNN_IDLENESS_STATUS],
								&vra_fields[VRA_F_VRA31_CNN_IDLENESS_STATUS]));
			return;
		}
	} while (is_hw_get_field(base_addr, &vra_regs[VRA_R_VRA31_CNN_IDLENESS_STATUS],
							 &vra_fields[VRA_F_VRA31_CNN_IDLENESS_STATUS]) != 0);

	/* Clean interrupts */
	camerapp_hw_vra_get_intr_status_and_clear(base_addr);
}

void camerapp_hw_vra_interrupt_disable(void __iomem *base_addr)
{
	vra_dbg("[VRA]\n");
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_CONTINT_VRAV31_INT0_ENABLE], 0);
}

void camerapp_hw_vra_sw_init(void __iomem *base_addr)
{
#ifdef USE_VELOCE
	/* SYSMMU_D1_M2M_S2 */
	void __iomem *reg;

	vra_dbg("[VRA] Disable SYSMMU_D1_IS_S2\n");
	reg = ioremap(0x151A0000, 0x4);
	writel(0x0, reg);
	iounmap(reg);
#endif

	vra_dbg("[VRA] ioremaped base_addr:[0x%p]\n", base_addr);

	/* SW reset */
	camerapp_hw_vra_sw_reset(base_addr);

	/* Enable IP */
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_VRA31_CNN_ENABLE], 1);
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_VRA31_ECC_ENABLE], 0);	/* currently no ECC support */

	/* Swapped */
	is_hw_set_field(base_addr, &vra_regs[VRA_R_CNNNFD_CNNNAXIM_AXI_CONFIG],
							   &vra_fields[VRA_F_CNNNFD_WR_DATA_SWAP], 1);
	is_hw_set_field(base_addr, &vra_regs[VRA_R_CNNNFD_CNNNAXIM_AXI_CONFIG],
							   &vra_fields[VRA_F_CNNNFD_RD_DATA_SWAP], 1);
	/* Outstanding */
	is_hw_set_field(base_addr, &vra_regs[VRA_R_CNNNFD_CNNNAXIM_AXI_CONFIG],
							   &vra_fields[VRA_F_CNNNFD_MAX_WR_OUTSTANDING], 0);
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_CNNNFD_CNNNAXIM_MAX_RD_OUTSTANDING], 0x0);

	/* Set interrupt type as level */
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_CONTINT_VRAV31_LEVEL_PULSE_N_SEL], 0x1);

	/* Set interrupt type and enable interruptss */
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_CONTINT_VRAV31_INT0_ENABLE], CNN_END_PROC_INT_BIT | CNN_ERR_INTR_MASK);
}

u32 camerapp_hw_vra_sw_reset(void __iomem *base_addr)
{
	vra_dbg("[VRA]\n");
	camerapp_hw_vra_stop(base_addr);
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_VRA31_SWRST], 1);
#ifdef USE_VELOCE
	camerapp_vra_sfr_dump(base_addr);
#endif
	return 0;
}

u32 camerapp_hw_vra_get_intr_status_and_clear(void __iomem *base_addr)
{
	u32 int_status = 0;

	vra_dbg("[VRA]\n");
	int_status = is_hw_get_reg(base_addr, &vra_regs[VRA_R_CONTINT_VRAV31_INT0]);
	vra_dbg("status int(0x%x)\n", int_status);
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_CONTINT_VRAV31_INT0], int_status);
	vra_dbg("clean int(0x%x)\n", is_hw_get_reg(base_addr, &vra_regs[VRA_R_CONTINT_VRAV31_INT0]));
	return int_status;
}

u32 camerapp_hw_vra_get_int_frame_end(void)
{
	return CNN_END_PROC_INT_BIT;
}

u32 camerapp_hw_vra_get_int_err(void)
{
	return CNN_ERR_AXI_BIT;
}

void camerapp_hw_vra_update_param(void __iomem *base_addr, struct vra_dev *vra)
{
	struct vra_frame *d_frame, *s_frame;
	int i, j;

	vra_dbg("[VRA]\n");
	s_frame = &vra->current_ctx->s_frame;
	d_frame = &vra->current_ctx->d_frame;
	/* Set base DMA addresses */
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_CNNNFD_CNNAXIM_DATA_IN_BASE_ADDR], s_frame->addr.y);
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_CNNNFD_CNNAXIM_OUTPUT0_BASE_ADDR], d_frame->addr.y);
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_CNNNFD_CNNAXIM_OUTPUT1_BASE_ADDR], vra->current_ctx->out1_addr);
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_CNNNFD_CNNAXIM_AXIM_IN_BASE_ADDR], vra->current_ctx->axim_in_addr);
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_CNNNFD_CNNAXIM_CMD_IN_BASE_ADDR], vra->current_ctx->cmd_in_addr);
	for (i = 0, j = 0; i < VRA_CNN_HW_PARTS; i++, j += 2) {
		is_hw_set_reg(base_addr, &vra_regs[VRA_R_CNNNFD_CNNAXIM_FILTER0_IN_BASE_ADDR + j],
								 vra->current_ctx->filter_in_addr[i]);
		is_hw_set_reg(base_addr, &vra_regs[VRA_R_CNNNFD_CNNAXIM_BIAS0_IN_BASE_ADDR + j],
								 vra->current_ctx->bias_in_addr[i]);
	}
	for (i = 0; i < VRA_CNN_HW_WORK_AREAS; i++)
		is_hw_set_reg(base_addr, &vra_regs[VRA_R_CNNNFD_CNNAXIM_TMP0_BASE_ADDR + i],
								 vra->current_ctx->t_addr[i]);
	is_hw_set_reg(base_addr, &vra_regs[VRA_R_CNNNFD_CNNAXIM_OUTPUT1_BASE_ADDR], vra->current_ctx->out1_addr);
#ifdef USE_VELOCE
	camerapp_vra_sfr_dump(base_addr);
#endif
}

void camerapp_vra_sfr_dump(void __iomem *base_addr)
{
	u32 i;
	u32 reg_value;

	vra_dbg("[VRA] v3.2\n");
	for (i = 0; i < VRA_REG_CNT; i++) {
		reg_value = readl(base_addr + vra_regs[i].sfr_offset);
		pr_info("[@][SFR][DUMP] reg:[%s][0x%04X], value:[0x%08X]\n",
			vra_regs[i].reg_name, vra_regs[i].sfr_offset, reg_value);
	}
}

void camerapp_hw_vra_model_control(struct vra_dev *vra, struct vra_ctx *ctx, struct vra_model_param *model_param,
	dma_addr_t (*vra_get_pa_from_fd)(struct vra_ctx *, enum VRA_BUF_TYPE, int))
{
	int j;
	dma_addr_t modelBaseAddr = vra_get_pa_from_fd(ctx, VRA_BUF_MODEL, model_param->model.address);

	vra_info("[VRA] model(0x%llx, %d, fd(%d), out1 fd(%d))\n", modelBaseAddr,
		model_param->model.size, model_param->model.address, model_param->out1.address);

	ctx->axim_in_addr = modelBaseAddr + model_param->axim_offset;
	ctx->cmd_in_addr = modelBaseAddr + model_param->cmd_offset;

	for (j = 0; j < VRA_CNN_HW_PARTS; j++) {
		ctx->filter_in_addr[j] = modelBaseAddr + model_param->filter_offset[j];
		ctx->bias_in_addr[j] = modelBaseAddr + model_param->bias_offset[j];
	}

	vra_info("[VRA] axim_in(0x%llx) cmd_in(0x%llx)\n", ctx->axim_in_addr, ctx->cmd_in_addr);

	for (j = 0; j < VRA_CNN_HW_PARTS; j++)
		vra_info("[VRA] bias_in[%d](0x%llx) filter_in[%d](0x%llx)\n", j, ctx->bias_in_addr[j],
			j, ctx->filter_in_addr[j]);

	for (j = 0; j < VRA_CNN_HW_WORK_AREAS; j++)
		vra_info("[VRA] temporary[%d](0x%x, %d), %dx%d\n", j,
			model_param->temporary[j].address, model_param->temporary[j].size,
			model_param->inputWidth, model_param->inputHeight);

	vra_info("[VRA] timeOut(%d), clockLevel(%d), clockMode(%d)\n",
			model_param->timeOut, model_param->clockLevel, model_param->clockMode);

	if (!model_param->clockLevel) {
		vra_info("[VRA] Use default clockLevel(%d)\n", VRA_CLOCK_MIN);
		model_param->clockLevel = VRA_CLOCK_MIN;
	}
	if (!model_param->timeOut) {
		vra_info("[VRA] Use default timeOut(%d)\n", VRA_WDT_CNT);
		model_param->timeOut = VRA_WDT_CNT;
	}

	for (j = 0; j < VRA_CNN_HW_WORK_AREAS; j++)
		ctx->t_addr[j] = vra_get_pa_from_fd(ctx, VRA_BUF_TEMP_0 + j, model_param->temporary[j].address);
}

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
static struct camerapp_kunit_hw_vra_func camerapp_kunit_hw_vra = {
	.camerapp_hw_vra_get_ver = camerapp_hw_vra_get_ver,
	.camerapp_vra_sfr_dump = camerapp_vra_sfr_dump,
	.camerapp_hw_vra_get_size_constraints = camerapp_hw_vra_get_size_constraints,
	.camerapp_hw_vra_start = camerapp_hw_vra_start,
	.camerapp_hw_vra_stop = camerapp_hw_vra_stop,
	.camerapp_hw_vra_sw_init = camerapp_hw_vra_sw_init,
	.camerapp_hw_vra_sw_reset = camerapp_hw_vra_sw_reset,
	.camerapp_hw_vra_get_intr_status_and_clear = camerapp_hw_vra_get_intr_status_and_clear,
	.camerapp_hw_vra_get_int_frame_end = camerapp_hw_vra_get_int_frame_end,
	.camerapp_hw_vra_update_param = camerapp_hw_vra_update_param,
	.camerapp_hw_vra_interrupt_disable = camerapp_hw_vra_interrupt_disable,
};

struct camerapp_kunit_hw_vra_func *camerapp_kunit_get_hw_vra_test(void)
{
	return &camerapp_kunit_hw_vra;
}
KUNIT_EXPORT_SYMBOL(camerapp_kunit_get_hw_vra_test);
#endif

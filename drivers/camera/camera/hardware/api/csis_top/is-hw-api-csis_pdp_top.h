/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * CSIS_PDP TOP HW control APIs
 *
 * Copyright (C) 2022 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef IS_HW_API_CSIS_PDP_TOP_H
#define IS_HW_API_CSIS_PDP_TOP_H
#include "exynos-is-sensor.h"

struct is_device_csi;
struct pablo_camif_otf_info;

#if IS_ENABLED(CONFIG_CSIS_PDP_TOP_API)
void csis_pdp_top_frame_id_en(struct is_device_csi *csi, struct is_fid_loc *fid_loc);
u32 csis_pdp_top_get_frame_id_en(void __iomem *base_addr, struct is_device_csi *csi);

void csis_pdp_top_qch_cfg(void __iomem *base_reg, bool on);
void csis_pdp_top_s_link_vc_list(int *link_vc_list, u32 *mux_val_base,
				 u32 max_vc_num, u32 otf_out_id);
void csis_pdp_top_set_ibuf(void __iomem *base_reg, struct pablo_camif_otf_info *otf_info,
	u32 otf_out_id, struct is_sensor_cfg *sensor_cfg, bool csi_potf);
void csis_pdp_top_enable_ibuf_ptrn_gen(void __iomem *base_reg, struct is_sensor_cfg *sensor_cfg,
				       struct pablo_camif_otf_info *otf_info, u32 clk, u32 fps,
				       bool on);
void csis_pdp_top_irq_msk(void __iomem *base_reg, bool on);
int csis_pdp_top_irq_src(void __iomem *base_reg);
void csis_pdp_top_s_otf_out_mux(
	void __iomem *regs, u32 csi_ch, u32 otf_ch, u32 img_vc, u32 mux_val_base, bool en);
void csis_pdp_top_s_otf_lc(void __iomem *regs, u32 otf_ch, u32 *lc, bool byrp_otf_en);
void csi_pdp_top_dump(void __iomem *base_reg, u32 type);
int csis_pdp_top_nfi_en(struct is_device_csi *csi, bool en, struct is_fid_loc *fid_loc);
void csis_pdp_top_nfi_sw_trigger(struct is_device_csi *csi);
void csis_pdp_top_nfi_irq_msk(void __iomem *base_reg, u32 csi_ch, bool on);
void csis_pdp_top_nfi_irq_src(void __iomem *base_reg, ulong *str, ulong *end);
void csis_pdp_top_s_coutfifo(void __iomem *base_reg, u32 otf_ch, u32 w, u32 h, bool en);
#if IS_ENABLED(CONFIG_CSIS_PDP_TOP_BNS_API)
void csis_pdp_top_bns_reset(void __iomem *base);
void csis_pdp_top_s_bns_cfg(void __iomem *base, struct is_sensor_cfg *sensor_cfg, u32 *width,
			    u32 *height);
void csis_pdp_top_s_bns_mux(void __iomem *base, u32 otf_ch, bool en);
#else
#define csis_pdp_top_bns_reset(args...) do_nothing(args)
#define csis_pdp_top_s_bns_cfg(args...) do_nothing(args)
#define csis_pdp_top_s_bns_mux(args...) do_nothing(args)
#endif /* CONFIG_CSIS_PDP_TOP_BNS_API */
#else
#define csis_pdp_top_frame_id_en(args...) do_nothing(args)
#define csis_pdp_top_get_frame_id_en(args...) 0
#define csis_pdp_top_qch_cfg(args...) do_nothing(args)
#define csis_pdp_top_s_link_vc_list(args...) do_nothing(args)
#define csis_pdp_top_set_ibuf(args...) do_nothing(args)
#define csis_pdp_top_enable_ibuf_ptrn_gen(args...) do_nothing(args)
#define csis_pdp_top_irq_msk(args...) do_nothing(args)
#define csis_pdp_top_irq_src(args...) 0
#define csis_pdp_top_s_otf_out_mux(args...) do_nothing(args)
#define csis_pdp_top_s_otf_lc(args...) do_nothing(args)
#define csi_pdp_top_dump(args...) do_nothing(args)
#define csis_pdp_top_nfi_en(args...) do_nothing_0
#define csis_pdp_top_nfi_sw_trigger(args...) do_nothing(args)
#define csis_pdp_top_nfi_irq_msk(args...) do_nothing(args)
#define csis_pdp_top_nfi_irq_src(args...) do_nothing(args)
#define csis_pdp_top_s_coutfifo(args...) do_nothing(args)
#endif /* CONFIG_CSIS_PDP_TOP_API */

#if IS_ENABLED(CONFIG_CSIS_PDP_TOP_MCB_API)
#define CALL_MCB_HW_OPS(mcb, op, args...)                                                          \
	(((mcb)->ops && (mcb)->ops->op) ? ((mcb)->ops->op(args)) : 0)

struct mcb_hw_ops {
	void (*set_config_mcb)(void __iomem *reg, void __iomem *mux_reg,
			       struct is_sensor_cfg *sensor_cfg, u32 otf_ch, bool en);
	int (*crdump)(void __iomem *base_reg, void __iomem *mux_reg, u32 type); /* Deprecated */
};
const struct mcb_hw_ops *mcb_hw_get_ops(u32 id);
#endif

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
struct pablo_kunit_hw_csis_pdp_top_func {
	void (*frame_id_en)(struct is_device_csi *csi, struct is_fid_loc *fid_loc);
	u32 (*get_frame_id_en)(void __iomem *base_addr, struct is_device_csi *csi);
	void (*qch_cfg)(void __iomem *base_reg, bool on);
	void (*s_link_vc_list)(int *link_vc_list, u32 *mux_val_base, u32 max_vc_num,
			       u32 otf_out_id);
	void (*s_otf_out_mux)(void __iomem *regs,
		u32 csi_ch, u32 otf_ch, u32 img_vc, u32 mux_val_base, bool en);
	void (*s_otf_lc)(void __iomem *regs, u32 otf_ch, u32 *lc, bool byrp_otf_en);
	void (*irq_msk)(void __iomem *base_reg, bool on);
	int (*irq_src)(void __iomem *regs);
	void (*nfi_irq_msk)(void __iomem *base_reg, u32 csi_ch, bool on);
	void (*nfi_irq_src)(void __iomem *base_reg, ulong *str, ulong *end);
};
struct pablo_kunit_hw_csis_pdp_top_func *pablo_kunit_get_hw_csis_pdp_top_test(void);
#endif
#endif

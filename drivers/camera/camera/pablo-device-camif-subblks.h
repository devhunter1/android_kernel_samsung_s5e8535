// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2021 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef PABLO_DEVICE_CAMIF_SUBBLKS_H
#define PABLO_DEVICE_CAMIF_SUBBLKS_H

#include "is-hw.h"

struct pablo_camif_subblks_data {
	spinlock_t slock;
	int (*probe)(struct platform_device *pdev,
			struct pablo_camif_subblks_data *data);
	int (*remove)(struct platform_device *pdev,
			struct pablo_camif_subblks_data *data);
};

enum pablo_camif_otf_out_id {
	CAMIF_OTF_OUT_SINGLE,
	CAMIF_OTF_OUT_LONG = CAMIF_OTF_OUT_SINGLE,
	CAMIF_OTF_OUT_SHORT,
	CAMIF_OTF_OUT_MID,
	CAMIF_OTF_OUT_ID_NUM,
};

enum pablo_camif_vc_id {
	CAMIF_VC_IMG,
	CAMIF_VC_HPD,
	CAMIF_VC_VPD,
	CAMIF_VC_EMB,
	CAMIF_VC_ID_NUM,
};

enum pablo_camif_nfi_irq {
	CAMIF_NFI_IRQ_START,
	CAMIF_NFI_IRQ_END,
};

/**
  * struct pablo_camif_otf_info - Overall information about CSIS link & CSIS_PDP_TOP OTF out configuration.
  *
  *	[Sensor] -> Sensor VC -> [CSI_Link] -> CSI Link VC -> [IBUF_MUX] -> CSI OTF output LC --> PDP_IN_MUX
  *											      |-> CSIS_DMA_MUX
  *
  * @csi_ch:		CSIS link HW ID.
  * @otf_out_ch:	CSIS OTF output channel after IBUF
  * @otf_out_num:	The number of available OTF output channel.
  * @req_otf_out_num:	The requested number of OTF output channel.
  * @act_otf_out_num:	Currently working OTF output channel.
  * @max_vc_num:	Maximum number of CSIS link VCs.
  * @link_vc:		CSI link VC information for each OTF output ID.
  * 			It's valid from CSIS link to IBUF input.
  * @otf_lc:		CSI OTF output LC(Logical Channel) information.
  *			It's valid after IBUF outout.
  * @link_vc_list:	Link vc list for each OTF output channel.
  */
struct pablo_camif_otf_info {
	u32 csi_ch;
	u32 otf_out_ch[CAMIF_OTF_OUT_ID_NUM];
	u32 otf_out_num;
	u32 req_otf_out_num;
	u32 act_otf_out_num;
	u32 max_vc_num;
	u32 link_vc[CAMIF_OTF_OUT_ID_NUM][CAMIF_VC_ID_NUM];
	u32 otf_lc[CAMIF_OTF_OUT_ID_NUM][CAMIF_VC_ID_NUM];
	int link_vc_list[CAMIF_OTF_OUT_ID_NUM][CSIS_OTF_CH_LC_NUM];
	u32 mux_val_base[CAMIF_OTF_OUT_ID_NUM];
};

#define CALL_CAMIF_TOP_OPS(top, op, args...) \
	((((top)->ops && (top)->ops->op)) ? ((top)->ops->op(top, ##args)) : 0)

struct pablo_camif_csis_pdp_top;
struct is_device_csi;
struct pablo_camif_csis_pdp_top_ops {
	void (*s_otf_out_mux)(struct pablo_camif_csis_pdp_top *top,
			struct pablo_camif_otf_info *otf_info,
			u32 otf_out_id, bool en);
	void (*s_link_vc_list)(struct pablo_camif_csis_pdp_top *top,
			struct pablo_camif_otf_info *otf_info, u32 otf_out_id);
	void (*set_ibuf)(struct pablo_camif_csis_pdp_top *top,
			struct pablo_camif_otf_info *otf_info, u32 otf_out_id,
			struct is_sensor_cfg *sensor_cfg, bool csi_potf);
	void (*enable_ibuf_ptrn_gen)(struct pablo_camif_csis_pdp_top *top,
				     struct is_sensor_cfg *sensor_cfg,
				     struct pablo_camif_otf_info *otf_info, u32 clk, u32 fps,
				     bool on);
	void (*set_irq_msk)(struct pablo_camif_csis_pdp_top *top, u32 csi_ch, bool en);
	void (*set_coutfifo)(struct pablo_camif_csis_pdp_top *top,
					struct is_device_sensor *device, struct pablo_camif_otf_info *otf_info,
					u32 otf_out_id, bool en);
};

struct pablo_camif_csis_pdp_top {
	void __iomem *regs;
	const struct pablo_camif_csis_pdp_top_ops *ops;
	u8 csi_ch[MAX_NUM_CSIS_OTF_CH];
	spinlock_t csi_ch_slock;
	int irq;
	int irq_nfi;
};
struct pablo_camif_csis_pdp_top *pablo_camif_csis_pdp_top_get(void);

void pablo_camif_csis_pdp_top_dump(u32 __iomem *base_reg, u32 type);

struct pablo_camif_bns {
	struct device *dev;
	struct pablo_camif_subblks_data *data;
	struct mutex lock;

	void __iomem *regs;
	void __iomem *mux_regs;
	u32 *mux_val;
	u32 mux_elems;
	u32 def_lic_mux_val;
	u32 dma_mux_val;

	bool cnt;
	u32 width;
	u32 height;
};

#if IS_ENABLED(CONFIG_PABLO_CAMIF_BNS)
void pablo_camif_bns_put(void);
struct pablo_camif_bns *pablo_camif_bns_get(struct is_sensor_cfg *sensor_cfg);
void pablo_camif_bns_cfg(struct pablo_camif_bns *bns,
		struct is_sensor_cfg *sensor_cfg,
		u32 ch);
#if IS_ENABLED(CONFIG_CSIS_PDP_TOP_BNS_API)
void pablo_camif_bns_reset(struct pablo_camif_bns *bns, u32 otf_ch);
#define pablo_camif_bns_init_mux()                                                                 \
	do {                                                                                       \
	} while (0)
#else
void pablo_camif_bns_reset(struct pablo_camif_bns *bns);
void pablo_camif_bns_init_mux(void);
#endif
#else
#define pablo_camif_bns_put() ((void)0)
#define pablo_camif_bns_get(sensor_cfg) ({ NULL; })
#define pablo_camif_bns_cfg(bns, cfg, ch) do {} while(0)
#define pablo_camif_bns_reset(bns) {} do {} while(0)
#define pablo_camif_bns_init_mux()                                                                 \
	do {                                                                                       \
	} while (0)
#endif

struct pablo_camif_mcb {
	void __iomem *regs;
	void __iomem *mux_regs;
	struct mutex lock;
	unsigned int id;
	unsigned int dma_mux_val;
	const struct mcb_hw_ops *ops;
	bool cnt;
};

void pablo_camif_mcb_put(struct pablo_camif_mcb *mcb);
struct pablo_camif_mcb *pablo_camif_mcb_get(void);
void pablo_camif_mcb_cfg(struct pablo_camif_mcb *mcb, struct is_sensor_cfg *sensor_cfg, u32 otf_ch,
			 bool en);

struct platform_driver *pablo_camif_subblks_get_platform_driver(void);

#endif /* PABLO_DEVICE_CAMIF_SUBBLKS_H */

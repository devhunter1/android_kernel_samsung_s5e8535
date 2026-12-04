/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (C) 2023 Samsung Electronics.
 *
 */

#ifndef __CPIF_PDSC_MNG_H__
#define __CPIF_PDSC_MNG_H__

#include "modem_prj.h"
#include "cpif_page.h"

#define PDSC_CONTROL_HEAD	1 << 7
#define PDSC_CONTROL_END	1 << 3
#define PDSC_PAGE_SIZE		SZ_64K

struct pktproc_pdsc {
	u64 cp_page_addr:36,
	    cp_page_size:20,
	    pdsc_control:8;
	u64 ap_page_addr:36,
	    reserved:12,
	    num_pkts:16;
} __packed;

enum page_align_size {
	PDESC_BUF_ALIGN_4B = 1,
	PDESC_BUF_ALIGN_8B,
	PDESC_BUF_ALIGN_16B,
	PDESC_BUF_ALIGN_32B,
	PDESC_BUF_ALIGN_64B,
	MAX_PDESC_BUF_ALIGN
};

struct pktproc_pdsc_info {
	u16 front_padding_size;
	u16 end_padding_size;
	u32 align;      /* mostly 64 bytes */
	u32 pdsc_pbase;
	u32 num_pdsc;
	u32 fore_ptr;
	u32 rear_ptr;
} __packed;

struct cpif_page_desc {
	struct pktproc_pdsc	*pdsc;
	u64			cp_addr;	/* cp address */
	void			*ap_addr;	/* ap virtual address */
	bool			mapped;
	bool			page_allocated;
	struct page		*page;

	void		*old_ap_addr;	/* temporal field to convert buff desc addr */
	atomic_t	old_ap_ref;
	bool		old_ap_refreshed;

	/* used for perftest */
	u64	cp_start_addr;
	u64	cp_end_addr;
	u8	*ap_start_addr;
	u8	*ap_end_addr;
};

struct cpif_pdsc_mng {
	struct pktproc_pdsc_info	*pinfo;

	struct cpif_page_pool	*page_pool;
	struct cpif_page_desc	*pdsc_arr;

	void		*pdsc_ap_base;
	phys_addr_t	pdsc_ap_pbase;
	u64		pdsc_cp_base;
	u64		page_cp_base;

	bool		iocc_enabled; /* if disabled, dma operation on pages & non-cache for pdsc */
	dma_addr_t	*dma_addr;
	struct device	*dev;

	spinlock_t	lock;
};

#if IS_ENABLED(CONFIG_EXYNOS_CPIF_IOMMU) || IS_ENABLED(CONFIG_EXYNOS_CPIF_IOMMU_V9) || IS_ENABLED(CONFIG_LINK_DEVICE_PCIE_IOMMU)
struct cpif_pdsc_mng *cpif_create_pdsc_mng(struct pktproc_pdsc_info *pinfo, u16 f_pad, u16 e_pad,
		void *pdsc_ap_base, phys_addr_t pdsc_ap_pbase,
		u64 pdsc_cp_base, u64 num_pdsc, u64 databuf_cp_pbase,
		u32 buff_rgn_size, bool iocc_enabled, struct device *dev, int pktproc_use_36bit_addr);
void cpif_exit_pdsc_mng(struct cpif_pdsc_mng *pm);
int cpif_init_pdsc_mng(struct cpif_pdsc_mng *pm);
int cpif_update_pdsc_arr(struct cpif_pdsc_mng *pm);
void *get_ap_vaddr(struct cpif_pdsc_mng *pm, u64 cp_addr, bool drain, int *page_idx, u32 buff_idx);
/* use in perftest */
u8 *use_page_from_pdsc(struct cpif_pdsc_mng *pm, u32 packet_len, u64 *cp_addr);
void complete_page_of_pdsc(struct cpif_pdsc_mng *pm);
#else
static inline struct cpif_pdsc_mng *cpif_create_pdsc_mng(struct pktproc_pdsc_info *pinfo, u16 f_pad,
		u16 e_pad, void *pdsc_ap_base, phys_addr_t pdsc_ap_pbase,
		u64 pdsc_cp_base, u64 num_pdsc, u64 databuf_cp_pbase,
		u32 buff_rgn_size, bool iocc_enabled, struct device *dev, int pktproc_use_36bit_addr)
{ return NULL; }
static inline void cpif_exit_pdsc_mng(struct cpif_pdsc_mng *pm) { return; }
static inline int cpif_init_pdsc_mng(struct cpif_pdsc_mng *pm) { return -EINVAL; }
static inline int cpif_update_pdsc_arr(struct cpif_pdsc_mng *pm) { return -EINVAL; }
static inline void *get_ap_vaddr(struct cpif_pdsc_mng *pm, u64 cp_addr, bool drain, int *page_idx, u32 buff_idx) { return NULL; }
static inline u8 *use_page_from_pdsc(struct cpif_pdsc_mng *pm, u32 packet_len, u64 *cp_addr)
{ return NULL; }
static inline void complete_page_of_pdsc(struct cpif_pdsc_mng *pm) { return; }
#endif
#endif /* __CPIF_PDSC_MNG_H__ */


/* SPDX-License-Identifier: GPL-2.0 */
/****************************************************************************
 *
 * Copyright (c) 2012 - 2025 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/

#ifndef __DCTAS_H__
#define __DCTAS_H__

#include "osal/slsi_wakelock.h"

#if defined(CONFIG_SCSC_PCIE_CHIP)
#define PCIE_LINK_STATE_OFF	    (0)
#define PCIE_LINK_STATE_ON	    (1)
#define PCIE_LINK_STATE_ERROR	(2)

#define INTERVAL_CP_READ_MS     (250)
#define TIMEOUT_TEAR_READ	(25)

#define OFFSET_CP_TEAR_COUNTER		(0x0000)
#define OFFSET_CP_STATE			(0x0001)
#define OFFSET_CP_POLICY		(0x0002)
#define OFFSET_CP_AVERAGE		(0x0003)
#define OFFSET_CP_S_UPPER		(0x0004)

#define OFFSET_WLAN_TEAR_COUNTER	(0x1000)
#define OFFSET_WLAN_STATE		(0x1001)
#define OFFSET_WLAN_AVERAGE		(0x1002)

#define DCTAS_STATE_NOT_ASSIGNED	(0x00)
#define DCTAS_STATE_USED		(0x02)
#else
#define OFFSET_WLBT_TEAR_COUNTER	(0x1000)
#define OFFSET_WLBT_STATE		(0x1001)

#define DCTAS_STATE_NOT_ASSIGNED	(0x00)
#endif

#define CP_SHMEM_WRITE_U32(sdev, offset, v) \
	writel((v), (void __iomem *)((u8 __iomem *)(sdev)->dctas.cp_base_addr + (offset)))
#define CP_SHMEM_READ_U32(sdev, offset) \
	readl((void __iomem *)((u8 __iomem *)(sdev)->dctas.cp_base_addr + (offset)))
#define CP_SHMEM_WRITE_U8(sdev, offset, v) \
	writeb((v), (void __iomem *)((u8 __iomem *)(sdev)->dctas.cp_base_addr + (offset)))
#define CP_SHMEM_READ_U8(sdev, offset) \
	readb((void __iomem *)((u8 __iomem *)(sdev)->dctas.cp_base_addr + (offset)))

#if defined(CONFIG_SCSC_PCIE_CHIP)
int pcie_mif_register_link_status_notifier(struct notifier_block *nb);
int pcie_mif_unregister_link_status_notifier(struct notifier_block *nb);
#endif

struct slsi_dev;

#if defined(CONFIG_SCSC_PCIE_CHIP)
struct slsi_cp_state {
	u8 state;
	u8 policy;
	u8 average;
	u8 s_upper;
};

struct slsi_wlbt_state {
	u8 state;
	u16 average;
};
#endif

struct slsi_dctas {
	bool			   dctas_initialized;

	struct slsi_wake_lock	   wlan_wl_dctas;
#if defined(CONFIG_SCSC_PCIE_CHIP)
	struct notifier_block      link_notifier;
	int                        link_state;
#endif

	void __iomem      *cp_base_addr;
#if defined(CONFIG_SCSC_PCIE_CHIP)
	struct slsi_cp_state       cp_cp_state;
	struct slsi_cp_state       fw_cp_state;
	struct slsi_wlbt_state     wlbt_state;

	u8			   cp_state_duration;
	bool			   update_deferred;

	struct delayed_work        read_cp_work;
	struct work_struct	   deferred_work;
#endif
};

void init_dctas(struct slsi_dev *sdev);
void deinit_dctas(struct slsi_dev *sdev);

#if defined(CONFIG_SCSC_PCIE_CHIP)
void dctas_wlan_on(struct slsi_dev *sdev);
#endif
void dctas_wlan_off(struct slsi_dev *sdev);
#if defined(CONFIG_SCSC_PCIE_CHIP)
void dctas_wlan_sar_ind(struct slsi_dev *sdev, struct sk_buff *skb);
#endif

#endif /* __DCTAS_H__ */

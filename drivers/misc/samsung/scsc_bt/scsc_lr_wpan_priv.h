/****************************************************************************
 *
 *       Internal LR-WPAN driver definitions
 *
 *       Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 ****************************************************************************/

#ifndef __SCSC_LR_WPAN_PRIV_H
#define __SCSC_LR_WPAN_PRIV_H

#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/cdev.h>

#include "scsc_mx_module.h"
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 4, 0))
#include IN_SCSC_INC(scsc_wakelock.h)
#else
#include <linux/wakelock.h>
#endif

#include IN_SCSC_INC(scsc_logring.h)
#include IN_SCSC_INC(scsc_mx.h)
#include IN_SCSC_INC(scsc_mifram.h)

#define LR_WPAN_INFO(...) SCSC_TAG_INFO(BT_COMMON, __VA_ARGS__)
#define LR_WPAN_DBG(...) SCSC_TAG_DEBUG(BT_COMMON, __VA_ARGS__)
#define LR_WPAN_WRN(...) SCSC_TAG_WARNING(BT_COMMON, __VA_ARGS__)
#define LR_WPAN_ERR(...) SCSC_TAG_ERR(BT_COMMON, __VA_ARGS__)

#define SCSC_LR_WPAN_SERVICE_CLOSE_RETRY 60
#define SCSC_LR_WPAN_WRITE_BUFFER_SIZE (LSMHCP_BUFFER_SIZE * 2)

#define LR_WPAN_TAG_SIZE         1
#define LR_WPAN_LENGTH_SIZE      1
#define LR_WPAN_HEADER_SIZE      (LR_WPAN_TAG_SIZE + LR_WPAN_LENGTH_SIZE)

#define LR_WPAN_TAG_OFFSET       0
#define LR_WPAN_LENGTH_OFFSET    1

struct scsc_lr_wpan_service {
	dev_t                          dev;
	struct class                   *class;
	struct cdev                    cdev;
	struct device                  *device;

	struct scsc_service            *service;
	struct device                  *mxdevice;

	struct mutex                   *start_mutex;

	bool                           service_started;
	atomic_t                       users;
	atomic_t                       readers;
	atomic_t                       writers;
	size_t                         write_offset;
	size_t                         read_offset;

	atomic_t                       error_count;
	char                           *error_packet;
	bool                           reading_error_packet;

	/* Bluetooth host configuration service reference */
	scsc_mifram_ref                bhcd_start_ref;
	/* LR-WPAN shared memory host controller protocol reference */
	scsc_mifram_ref                lsmhcp_ref;
	/* LR-WPAN shared memory host controller protocol pointer */
	struct LSMHCP_PROTOCOL         *lsmhcp_protocol;
	int                            irq_mask;
	wait_queue_head_t              read_wait;
	wait_queue_head_t              write_wait;

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 4, 0))
	struct scsc_wake_lock          read_wake_lock;
        struct scsc_wake_lock          write_wake_lock;
        struct scsc_wake_lock          service_wake_lock;
#else
	struct wake_lock               read_wake_lock;
	struct wake_lock               write_wake_lock;
	struct wake_lock               service_wake_lock;
#endif

	u8                             recovery_level;

#ifdef CONFIG_SCSC_QOS
	struct scsc_qos_service        *qos;
#endif
};

#endif /* __SCSC_LR_WPAN_PRIV_H */

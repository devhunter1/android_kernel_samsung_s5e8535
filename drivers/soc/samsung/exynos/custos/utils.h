/*
 * Copyright (C) 2021 Samsung Electronics
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */

#ifndef __UTILS_H__
#define __UTILS_H__

#include <linux/miscdevice.h>
#include <linux/spinlock.h>
#include <linux/mutex.h>
#include <linux/wait.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/platform_device.h>
#include <linux/interrupt.h>
#include <linux/workqueue.h>
#include <linux/semaphore.h>
#include <linux/sched/clock.h>
#include <linux/sched/signal.h>
#include <linux/delay.h>
#include <linux/kthread.h>
#include <linux/pm_wakeup.h>

#include "data_path.h"
#include "log.h"

#if defined(CONFIG_SOC_S5E9965)
#define SECURE_STORAGE_ADDR 0x2BE000
#define SECURE_STORAGE_SIZE 0x102000 // 0x2BE000 ~ 0x3C0000

#define TAG_TABLE_ADDR  0x3C0000
#define TAG_TABLE_SIZE  0x8000 // 0x3C0000 ~ 0x408000

#define SHM_START_ADDR  0x3C8000
#define SHM_SIZE    0x60000 // 0x3C8000 ~ 0x468000
#elif defined(CONFIG_SOC_S5E8865)
#define SECURE_STORAGE_ADDR	0x228000
#define SECURE_STORAGE_SIZE	0x30000 // 0x228000 ~ 0x258000

#define TAG_TABLE_ADDR	0x258000
#define TAG_TABLE_SIZE	0x8000 // 0x258000 ~ 0x260000

#define SHM_START_ADDR	0x260000
#define SHM_SIZE	0x60000	// 0x260000 ~ 0x2C0000
#else
#define SECURE_STORAGE_ADDR	0x190000
#define SECURE_STORAGE_SIZE	0x20000 // 0x190000 ~ 0x1B0000

#define TAG_TABLE_ADDR	0x1B0000
#define TAG_TABLE_SIZE	0x10000 // 0x1B0000 ~ 0x1C0000

#define SHM_START_ADDR	0x1C0000
#define SHM_SIZE	0x40000	// 0x1C0000 ~ 0x200000
#endif

#define SECURE_STORAGE_PAGE (SECURE_STORAGE_ADDR >> PAGE_SHIFT)
#define TAG_TABLE_PAGE  (TAG_TABLE_ADDR >> PAGE_SHIFT)
#define SHM_START_PAGE  (SHM_START_ADDR >> PAGE_SHIFT)

#define SHM_USE_NO_ONE	0

#define SEQ_SHIFT	4
#define SEQ_MASK	0x07

#define SHM_SETTING_FLAG_TRUE 1
#define SHM_SETTING_FLAG_FALSE 0

#define CONFIG_CUSTOS_POLLING
#define PAUSE_FLAG_TRUE 1
#define PAUSE_FLAG_FALSE 0
#define RESUME_FLAG_TRUE 1
#define RESUME_FLAG_FALSE 0

#define wait_event_interruptible_timeout_locked(q, cond, tmo)		\
({									\
	long __ret = (tmo);						\
	DEFINE_WAIT(__wait);						\
	if (!(cond)) {							\
		for (;;) {						\
			__wait.flags &= ~WQ_FLAG_EXCLUSIVE;		\
			if (list_empty(&__wait.entry))			\
				__add_wait_queue_entry_tail(&(q), &__wait);	\
			set_current_state(TASK_INTERRUPTIBLE);		\
			if ((cond))					\
				break;					\
			if (signal_pending(current)) {			\
				__ret = -ERESTARTSYS;			\
				break;					\
			}						\
			spin_unlock_irq(&(q).lock);			\
			__ret = schedule_timeout(__ret);		\
			spin_lock_irq(&(q).lock);			\
			if (!__ret) {					\
				if ((cond))				\
					__ret = 1;			\
				break;					\
			}						\
		}							\
		__set_current_state(TASK_RUNNING);			\
		if (!list_empty(&__wait.entry))				\
			list_del_init(&__wait.entry);			\
		else if (__ret == -ERESTARTSYS &&			\
			 /*reimplementation of wait_abort_exclusive() */\
			 waitqueue_active(&(q)))			\
			__wake_up_locked_key(&(q), TASK_INTERRUPTIBLE,	\
			NULL);						\
	} else {							\
		__ret = 1;						\
	}								\
	__ret;								\
})

struct logbuf_hdr {
	u32 len;
	u32 version;
	u32 is_enc;
	u32 reserved0[52];
	u32 idx;
	u32 reserved1[72];
};

struct log_buf {
	struct logbuf_hdr hdr;
	char buf[0];
};

struct custos_log {
	struct work_struct log_work;
	struct log_buf *logbuf;
	u32 eq; // write byte index from custos (0 ~ (LOG_SIZE - sizeof(hdr)))
	u32 dq; // read byte index from ree (0 ~ (LOG_SIZE - sizeof(hdr)))
	u32 is_enc;
	u32 idx;
	u32 version;
};

struct custos_device {
	struct mutex vm_lock;
	struct mutex lock;
	struct mutex logsink_lock;
	struct spinlock iwc_lock;
	unsigned int state;
	struct wakeup_source *ws;
	struct workqueue_struct *log_wq;
	struct custos_log log;
	atomic_t shm_user;
	wait_queue_head_t shm_wait_queue;
};

struct custos_memory_entry {
	struct list_head node;
	unsigned long addr;
	unsigned long size;
	dma_addr_t handle;
	struct custos_client *client;
};

struct custos_client {
	struct list_head node;
	unsigned int peer_id;
	struct list_head shmem_list;
	struct spinlock shmem_list_lock;
	unsigned int current_dump_offset;
	struct spinlock timeout_set_lock;
	uint64_t timeout_jiffies;
	void *dump_vbase;
};

struct custos_reserved_memory {
	unsigned long base;
	unsigned long size;
};

static inline struct wakeup_source *custos_wake_lock_register(struct device *dev, const char *name)
{
	struct wakeup_source *ws = NULL;

	LOG_INFO("%s: start", __func__);

	ws = wakeup_source_register(dev, name);
	if (ws == NULL) {
		LOG_ERR("%s: wakelock register fail", name);
		return NULL;
	} else {
		LOG_INFO("%s: wakelock register success", name);
	}

	return ws;
}

static inline void custos_wake_lock_unregister(struct wakeup_source *ws)
{
	LOG_INFO("%s: start", __func__);

	if (ws == NULL) {
		LOG_ERR("wakelock unregister fail");
		return;
	}

	wakeup_source_unregister(ws);

	LOG_INFO("%s: wakelock unregister success", __func__);
}

static inline void custos_wake_lock(struct wakeup_source *ws)
{
	if (ws == NULL) {
		LOG_ERR("wakelock fail");
		return;
	}

	__pm_stay_awake(ws);
}

static inline void custos_wake_lock_timeout(struct wakeup_source *ws, long timeout)
{
	if (ws == NULL) {
		LOG_ERR("wakelock timeout fail");
		return;
	}

	__pm_wakeup_event(ws, jiffies_to_msecs(timeout));
}

static inline void custos_wake_unlock(struct wakeup_source *ws)
{
	if (ws == NULL) {
		LOG_ERR("wake unlock fail");
		return;
	}

	__pm_relax(ws);
}

static inline int custos_wake_lock_active(struct wakeup_source *ws)
{
	if (ws == NULL) {
		LOG_ERR("wake unlock fail");
		return 0;
	}

	return ws->active;
}

extern struct custos_device custos_dev;
extern struct custos_reserved_memory revmem;

struct custos_client *custos_create_client(unsigned int peer_id);
void custos_destroy_client(struct custos_client *client);

void custos_iwc_work(uint8_t *receive_buf, uint32_t* rx_total_len, uint32_t* rx_remain_len);
void *custos_request_region(unsigned long addr, unsigned int size);

#endif /* __UTILS_H__ */

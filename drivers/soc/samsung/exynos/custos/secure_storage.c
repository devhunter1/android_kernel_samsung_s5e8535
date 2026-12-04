/*
 * Copyright (C) 2024 Samsung Electronics
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */

#include <soc/samsung/exynos/psp/psp_mailbox_common.h>
#include <soc/samsung/exynos/psp/psp_mailbox_ree.h>
#include <soc/samsung/exynos/psp/psp_mailbox_sfr.h>
#include <linux/atomic.h>

#include "log.h"
#include "utils.h"
#include "data_path.h"
#include "secure_storage.h"
#include "cache.h"
#include "custos_error.h"
#include "mailbox.h"

extern struct custos_device custos_dev;
extern void __iomem *mb_va_base;
extern custos_func_t cf;
extern struct custos_reserved_memory revmem;
static struct kmem_cache *peer_cache;

static LIST_HEAD(peer_list);
static DEFINE_SPINLOCK(secure_storage_lock);

struct custos_secure_storage_peer {
	u32 id;
	ssize_t pos;
	struct list_head msg_queue;
	wait_queue_head_t msg_wait_queue;
	struct list_head node;
};

struct custos_secure_storage_msg_entry {
	struct list_head node;
	u8 msg[];
};

struct custos_secure_storage_peer *peer;

atomic_t secure_storage_flag;

/* TEMP Debug Function */
void print_buffer(uint8_t *buf, int buf_len) {
	int i;
	for (i = 0; i < buf_len; i += 4) {
		uint32_t *ptr = (uint32_t *)&buf[i];
		LOG_INFO("%08x", *ptr);
	}
}

void print_byte(uint8_t *buf, int buf_len) {
	int i;
	for (i = 0; i < buf_len; i ++) {
		LOG_INFO("%02x ", buf[i]);
	}
}

__attribute__((unused)) static void debug_storage_msg(struct custos_storage_msg *msg)
{
	LOG_INFO("crc: %u", msg->crc);
	LOG_INFO("cmd: %d", msg->cmd);

	LOG_INFO("sa_info uuid");
	print_byte(msg->sa_info.uuid,16);

	LOG_INFO("sa_info uuid_group");
	print_byte(msg->sa_info.uuid_group,2);

	LOG_INFO("sa_info pid %d", msg->sa_info.pid);

	LOG_INFO("ca_info pid %d", msg->ca_info.pid);
	LOG_INFO("ca_info rsvd %d", msg->ca_info.rsvd);

	LOG_INFO("addr_info addr");
	print_byte(msg->addr_info.addr,8);

	LOG_INFO("addr_info len %d", msg->addr_info.len);

	LOG_INFO("ret %d", msg->ret);
}

int custos_storage_init(void)
{
	unsigned long flags;
	peer_cache = kmem_cache_create("custos-secure-storage-peer",
								   (unsigned int)sizeof(struct custos_secure_storage_peer),
								   0,
								   SLAB_HWCACHE_ALIGN,
								   NULL
								  );
	if (!peer_cache) {
		LOG_ERR("Unable to initialize cache for data peers");
		return -ENOMEM;
	}

	mailbox_register_message_storage_worker(custos_recv_storage_msg);

	peer = kmem_cache_alloc(peer_cache, GFP_KERNEL);
	if (!peer) {
		LOG_ERR("Unable to alloc peer");
		return -ENOMEM;
	}

	spin_lock_irqsave(&secure_storage_lock, flags);
	INIT_LIST_HEAD(&peer->msg_queue);
	init_waitqueue_head(&peer->msg_wait_queue);
	list_add_tail(&peer->node, &peer_list);
	spin_unlock_irqrestore(&secure_storage_lock, flags);

	return 0;
}

int custos_is_secure_storage_msg_queue_empty(void)
{
	unsigned long flags;
	bool empty;

	spin_lock_irqsave(&secure_storage_lock, flags);
	empty = list_empty(&peer->msg_queue);
	spin_unlock_irqrestore(&secure_storage_lock, flags);

	return empty;
}

unsigned int custos_poll_wait_secure_storage_msg(unsigned int id,
		struct file *file,
		struct poll_table_struct *poll_tab)
{
	unsigned int mask = 0;
	int is_empty;

	poll_wait(file, &peer->msg_wait_queue, poll_tab);

	is_empty = custos_is_secure_storage_msg_queue_empty();

	if (!is_empty) {
		mask |= POLLIN | POLLRDNORM;
	}

	return mask;
}

void custos_secure_storage_peer_release(struct kref *ref) {
	LOG_ENTRY;
}

int custos_secure_storage_read_msg(char __user *buffer, size_t len) {
	unsigned long flags;
	long ret = 0;
	struct custos_secure_storage_msg_entry *msg_entry = NULL;
	struct custos_storage_msg *msg = NULL, backup_msg = {0};

	if (!buffer) {
		LOG_ERR("%s len=%zu buf is NULL", __func__, len);
		return -EINVAL;
	}

	spin_lock_irqsave(&peer->msg_wait_queue.lock, flags);
	ret = wait_event_interruptible_timeout_locked(peer->msg_wait_queue,
			!custos_is_secure_storage_msg_queue_empty(), MAX_SCHEDULE_TIMEOUT);
	if (ret < 0) {
		spin_unlock_irqrestore(&peer->msg_wait_queue.lock, flags);
		LOG_ERR("wait_event_interruptible fail %ld", ret);
		return (int)ret;
	}

	if (!list_empty(&peer->msg_queue)) {
		msg_entry = list_first_entry(&peer->msg_queue, struct custos_secure_storage_msg_entry, node);
		if (msg_entry == NULL) {
			LOG_ERR("msg_entry is null");
			ret = -EFAULT;
			goto unlock;
		}

		msg = (struct custos_storage_msg *)msg_entry->msg;
		if (msg == NULL) {
	                LOG_ERR("msg is null");
	                ret = -EFAULT;
			goto unlock;
		}

		memcpy(&backup_msg, (uint8_t*)msg, sizeof(struct custos_storage_msg));

		list_del(&msg_entry->node);
		custos_cache_free(&msg_entry->msg);
	}

	spin_unlock_irqrestore(&peer->msg_wait_queue.lock, flags);

	if (!access_ok(buffer, sizeof(struct custos_storage_msg))) {
		LOG_ERR("access_ok fail uptr(%pK) size(%zu)", buffer, sizeof(struct custos_storage_msg));
		return -EFAULT;
	}

	LOG_INFO("copy_to_user, cmd -> %d", backup_msg.cmd);
	ret = (long)copy_to_user(buffer, &backup_msg, sizeof(struct custos_storage_msg));
	if (ret != 0) {
		LOG_ERR("copy_to_user fail %lu", (unsigned long)ret);
		ret = -EFAULT;
	}

	return (int)ret;

unlock:
	spin_unlock_irqrestore(&peer->msg_wait_queue.lock, flags);

	return (int)ret;
}

void custos_kick_wait_queue(void)
{
        atomic_set(&secure_storage_flag, 0);

        wake_up_interruptible(&peer->msg_wait_queue);
}

int custos_recv_storage_msg(int interrupt_bit)
{
	int ret = 0;
	uint32_t recv_crc = 0;
	uint32_t calc_crc = 0;
	struct custos_storage_msg *msg = NULL;
	struct custos_secure_storage_msg_entry *msg_entry;

	if (atomic_cmpxchg(&secure_storage_flag, 0, 1) == 1) {
		LOG_ERR("set recv flag fail");
		ret = -1;
		goto out;
	}

	/* Read tx_total_len */
	msg = cf.mem_allocator(sizeof(struct custos_storage_msg));
	if (msg == NULL) {
		LOG_ERR("Fail to mem_allocator");
		ret = -1;
		goto out;
	}

	msg_entry = custos_cache_get_buf(msg);
	if (msg_entry == NULL) {
		LOG_ERR("Unable to allocate message list entry");
		ret = -1;
		goto out;
	}

	ret = move_mailbox_to_buf((uint8_t *)msg,
			(uint64_t)mb_va_base + PSP_MB_DATA_00_OFFSET_S2R, (uint32_t)sizeof(struct custos_storage_msg));
	if (ret != RV_SUCCESS) {
		LOG_ERR("copy mailbox to buf fail");
		ret = RV_MB_WORLD_RX_SECURE_STORAGE;
		goto out;
	}

	/* Clear CustOS -> REE Interrupt*/
	write_sfr(mb_va_base + PSP_MB_INTCR0_OFFSET, interrupt_bit);

	/* Cast to storage message format */
	msg = (struct custos_storage_msg *)(msg_entry->msg);

	/* Log storage message */
	// LOG_INFO("%s print msg", __func__);
	//debug_storage_msg(msg);
	LOG_INFO("cmd -> %d", msg->cmd);

	/* Verify checksum */
	recv_crc = msg->crc;
	LOG_INFO("received crc is 0x%x", recv_crc);

	msg->crc = 0;

	// check CRC check coverage
	calc_crc = custos_get_checksum(msg_entry->msg, (uint32_t)sizeof(struct custos_storage_msg));
	LOG_INFO("Verify CRC is 0x%x\n", calc_crc);

	if (calc_crc != recv_crc) {
		LOG_ERR("CRC is failed recv_crc 0x%x calc_crc 0x%x", recv_crc, calc_crc);
		ret = RV_MB_WORLD_RX_STORAGE_CRC_VERIFY;
		goto out;
	}

	spin_lock(&peer->msg_wait_queue.lock);
	list_add_tail(&msg_entry->node, &peer->msg_queue);
	spin_unlock(&peer->msg_wait_queue.lock);

	custos_kick_wait_queue();

	return ret;
out:
	atomic_set(&secure_storage_flag, 0);

	return ret;
}

ssize_t custos_secure_storage_write_msg(const char __user *buffer) {
	int ret = 0;
	struct custos_storage_msg *msg = kmalloc((uint32_t)sizeof(struct custos_storage_msg), GFP_KERNEL);

	if (!msg) {
		LOG_ERR("Unable to allocate message buffer");
		return -ENOMEM;
	}

	if (copy_from_user(msg, buffer, (uint32_t)sizeof(struct custos_storage_msg))) {
		LOG_ERR("Unable to copy request msg buffer, msg = %p, buffer = %p, size = %d", msg, buffer, (uint32_t)sizeof(struct custos_storage_msg));
		ret = -EAGAIN;
		goto free_memory;
	}

	if (msg->cmd == SECURE_STORAGE_CREATE ||
			msg->cmd == SECURE_STORAGE_OPEN_DONE ||
			msg->cmd == SECURE_STORAGE_COMMIT_DONE ||
			msg->cmd == SECURE_STORAGE_COMMIT_DONE_ALL ||
			msg->cmd == SECURE_STORAGE_COMMIT_CANCEL ||
			msg->cmd == SECURE_STORAGE_ABORT ||
			msg->cmd == SECURE_STORAGE_DELETE) {
		ret = custos_send_storage_msg(msg, PSP_MB_INTGR1_STORAGE_VERIFY);
	} else {
		ret = custos_send_storage_msg(msg, PSP_MB_INTGR1_STORAGE_ON);
	}

	if (ret == RV_SUCCESS) {
		ret = (uint32_t)sizeof(struct custos_storage_msg);
	}

free_memory:
	kfree(msg);
	return ret;
}

int custos_send_storage_msg(struct custos_storage_msg *msg, int interrupt_bit)
{
	int ret = 0;

	LOG_ENTRY;

	msg->crc = 0;
	msg->crc = custos_get_checksum((uint8_t*)msg, (uint32_t)sizeof(struct custos_storage_msg));

	/* Log storage message */
	//LOG_INFO("%s print msg", __func__);
	//debug_storage_msg(msg);

	mailbox_send_lock();

	ret = move_data_to_mailbox((uint64_t)mb_va_base + PSP_MB_DATA_00_OFFSET_R2S, (uint8_t *)msg, (uint32_t)sizeof(struct custos_storage_msg));

	if (ret != RV_SUCCESS) {
		LOG_ERR("copy data to mailbox fail");
		ret = RV_MB_WORLD_TX_SECURE_STORAGE;
		goto out;
	}

	/* Generate REE -> CustOS Interrupt*/
	write_sfr(mb_va_base + PSP_MB_INTGR1_OFFSET, interrupt_bit);

out:
	mailbox_send_unlock();

	LOG_EXIT;

	return ret;
}


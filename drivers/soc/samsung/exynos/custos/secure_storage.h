/*
 * Copyright (C) 2024 Samsung Electronics
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */

#ifndef __CUSTOS_SECURE_STORAGE_H__
#define __CUSTOS_SECURE_STORAGE_H__

enum command {
	SECURE_STORAGE_CREATE = 0x1,
	SECURE_STORAGE_OPEN_REQUEST,
	SECURE_STORAGE_OPEN_RETRY,
	SECURE_STORAGE_OPEN_DONE,
	SECURE_STORAGE_COMMIT_REQUEST,
	SECURE_STORAGE_COMMIT_DONE,
	SECURE_STORAGE_COMMIT_DONE_ALL,
	SECURE_STORAGE_COMMIT_CANCEL,
	SECURE_STORAGE_ABORT,
	SECURE_STORAGE_DELETE,
	MAXNUM,
};

struct sa_info {
	u8 uuid[16];
	u8 uuid_group[2];
	u32 pid;
} __attribute__((packed));

struct ca_info {
	u32 pid;
	u32 rsvd;
} __attribute__((packed));

struct addr_info {
	u8 addr[8];
	u32 len;
} __attribute__((packed));

struct custos_storage_msg {
	u32 crc;
	u8 cmd;
	struct sa_info sa_info;
	struct ca_info ca_info;
	struct addr_info addr_info;
	u32 ret;
	u32 data_crc;
	u8 rsvd[28];
} __attribute__((packed));

int custos_storage_init(void);
ssize_t custos_secure_storage_write_msg(const char __user *buffer);
int custos_secure_storage_read_msg(char __user *buffer, size_t len);
unsigned int custos_poll_wait_secure_storage_msg(unsigned int id,
												 struct file *file,
												 struct poll_table_struct *poll_tab);
int custos_recv_storage_msg(int interrupt_bit);
int custos_send_storage_msg(struct custos_storage_msg *msg, int interrupt_bit);
void custos_kick_wait_queue(void);

#endif

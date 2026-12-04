/*
 * Samsung Exynos SoC series NPU driver
 *
 * Copyright (c) 2017 Samsung Electronics Co., Ltd.
 *              http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef _NPU_IF_SESSION_PROTODRV_H_
#define _NPU_IF_SESSION_PROTODRV_H_

#include <linux/types.h>
#include <linux/atomic.h>

#include "include/npu-config.h"
#include "include/npu-common.h"
#include "include/npu-errno.h"

typedef void (*response_callback)(void);

/* Interface definition to session */
struct npu_if_session_protodrv_ops {
	void (*queue_done)(struct npu_queue *, struct npu_queue_list *, struct npu_queue_list *, unsigned long);
};

struct npu_if_session_protodrv_ctx {
	spinlock_t buffer_q_lock;
	response_callback buffer_q_callback;

	spinlock_t ncp_mgmt_lock;
	response_callback ncp_mgmt_callback;

	atomic_t	is_opened;
};

/* Initializer and deallocator */
struct npu_if_session_protodrv_ctx *npu_if_session_protodrv_ctx_open(void);
void npu_if_session_protodrv_ctx_close(void);
int npu_if_session_protodrv_is_opened(void);

/* Operations for buffer_q */
int npu_buffer_q_get(struct npu_frame *frame);
int npu_buffer_q_put(const struct npu_frame *frame);
int npu_buffer_q_is_available(void);
void npu_buffer_q_register_cb(response_callback cb);
void npu_buffer_q_notify_done(const struct npu_frame *frame);
void npu_buffer_q_restart(void);

/* Operations for ncp_mgmt */
int npu_ncp_mgmt_get(struct npu_nw *nw);
void npu_ncp_mgmt_register_cb(response_callback cb);

/* Save result operation */
int npu_ncp_mgmt_save_result(
	save_result_func notify_func,
	struct npu_session *sess,
	struct nw_result result);
#endif	/* _NPU_IF_SESSION_PROTODRV_H_ */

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

#ifndef _NPU_PROTODRV_H_
#define _NPU_PROTODRV_H_

#include <linux/list.h>
#include <linux/time.h>
#include <linux/types.h>
#include <linux/atomic.h>
#include "include/vs4l.h"
#include "include/npu-common.h"
#include "npu-if-session-protodrv.h"
#include "npu-util-msgidgen.h"

#define PROTO_DRV_MAGIC_HEAD	0x50524F4F40484452L	/* "PROT@HDR" */
#define PROTO_DRV_MAGIC_TAIL	0x5441494050524F4FL	/* "TAI@PROT" */

/* Constants for Session ref look-up hash table */
#define SESS_REF_HASH_TABLE_SIZE	64
#define SESS_REF_HASH_MAGIC		7
#define SESS_REF_INVALID_HASH_ID	0xFFFFFFFF

enum proto_drv_open_steps {
	PROTO_DRV_OPEN_SETUP_MBOX_MOCK = 0,
	PROTO_DRV_OPEN_SESSION_REF,
	PROTO_DRV_OPEN_IF_SESSION_CTX,
	PROTO_DRV_OPEN_REGISTER_CB,
	PROTO_DRV_OPEN_REGISTER_NOTIFIER,
	PROTO_DRV_OPEN_MSGID_POOL,
	PROTO_DRV_OPEN_FRAME_LSM,
	PROTO_DRV_OPEN_NW_LSM,
	PROTO_DRV_OPEN_AST_CREATE,
	PROTO_DRV_OPEN_AST_START,
	PROTO_DRV_OPEN_COMPLETE
};

typedef enum {
	PROTO_DRV_REQ_TYPE_FRAME = 1,
	PROTO_DRV_REQ_TYPE_KPI_FRAME,
	PROTO_DRV_REQ_TYPE_NW,
	PROTO_DRV_REQ_TYPE_INVALID,
} proto_drv_req_type_e;

typedef enum {FREE, REQUESTED, PROCESSING, COMPLETED, STUCKED, LSM_LIST_TYPE_INVALID} lsm_list_type_e;

struct proto_req_frame {
	lsm_list_type_e		state;
	/* Session reference list */
	struct list_head	sess_ref_list;

	struct npu_frame	frame;
};

struct proto_req_nw {
	lsm_list_type_e		state;
	/* Session reference list */
	struct list_head	sess_ref_list;

	struct npu_nw		nw;
};

enum protodrv_session_state_e {
	SESSION_REF_STATE_INVALID = 0,
	SESSION_REF_STATE_INACTIVE,
	SESSION_REF_STATE_ACTIVE,
	SESSION_REF_STATE_STOPPING,
};

struct session_ref_entry {
	u32 hash_id;
	enum protodrv_session_state_e s_state;
	npu_uid_t uid;
	const struct npu_session *session;
	struct list_head list;
	struct list_head frame_list;
	struct list_head nw_list;
};

struct session_ref {
	struct session_ref_entry *hash_table[SESS_REF_HASH_TABLE_SIZE];
	struct list_head entry_list;
};

struct npu_proto_drv {
	/* Magic number identifier */
	const u64			magic_head;

	/* AST to manage LSM */
	struct auto_sleep_thread	ast;
	struct auto_sleep_thread_param	ast_param;
	/* State of proto-drv */
	atomic_t			state;
	/* Request ID generator */
	atomic_t			req_id_gen;
	/* Frames count from response mailbox*/
	atomic_t high_prio_frame_count;
	atomic_t normal_prio_frame_count;
	/* MSG ID pool */
	struct msgid_pool		msgid_pool;
	/* Q structures between session (for debugging purpose) */
	const struct npu_if_session_protodrv_ctx *if_session_ctx;
	/* Reference of npu_device */
	struct npu_device		*npu_device;
	/* Reference of mbox interface */
	struct npu_if_protodrv_mbox_ctx *if_mbox_ctx;
	/* Session reference */
	struct session_ref		session_ref;
	/* Open status (Bitfield of proto_drv_open_steps) */
	unsigned long			open_steps;
	/* Magic number identifier */
	const u64			magic_tail;
	struct mutex request_lock;
};

/*
 * Defining parameters for request ID generation.
 * INITIAL : Initial value of request ID
 * ROLLOVER : Maximum value of request ID. After issuing this ID,
 *            next ID will be INITIAL.
 */
#define NPU_REQ_ID_ROLLOVER	((npu_req_id_t)((1<<20) - 1))
#define NPU_REQ_ID_INITIAL	1

/* Exported functions */
int proto_req_frames_alloc(int uid);
void proto_req_frames_free(int uid);
int proto_drv_handler_frame_requested(struct npu_frame *frame);
int proto_drv_handler_frame_processing(void);
int proto_drv_handler_nw_requested(struct npu_nw *nw);
int proto_drv_probe(struct npu_device *npu_device);
int proto_drv_release(void);
int proto_drv_open(struct npu_device *npu_device);
int proto_drv_close(struct npu_device *npu_device);
bool proto_check_already_been_requested(int uid);
int session_fault_listener(void);
int set_cpu_affinity(unsigned long *task_cpu_affinity);
#ifdef CONFIG_NPU_KUNIT_TEST
#define proto_drv_frame_dump(x) do {} while (0)
#else
void proto_drv_frame_dump(struct npu_frame *frame);
#endif
#endif /* _NPU_PROTODRV_H_ */

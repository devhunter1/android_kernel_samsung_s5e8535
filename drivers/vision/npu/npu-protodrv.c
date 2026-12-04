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

#include <linux/kernel.h>
#include <linux/atomic.h>
#include <linux/slab.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/timekeeping.h>
#include <uapi/linux/sched/types.h>
#include <linux/vmalloc.h>

#include "npu-log.h"
#include "npu-protodrv.h"
#include "npu-util-memdump.h"
#include "npu-debug.h"
#include "include/npu-errno.h"
#include "npu-queue.h"
#include "npu-if-protodrv-mbox2.h"
#include "npu-hw-device.h"
#include "npu-sessionmgr.h"
#include "npu-device.h"

#define NPU_PROTO_DRV_SIZE	1024
#define NPU_PROTO_DRV_AST_NAME		"npu-proto_AST"
#ifdef NPU_LOG_TAG
#undef NPU_LOG_TAG
#endif
#define NPU_LOG_TAG		"proto-drv"

const char *TYPE_NAME_FRAME = "frame";
const char *TYPE_NAME_NW = "Netwrok mgmt.";

/* Print log if driver is idle more than 10 seconds */
const s64 NPU_PROTO_DRV_IDLE_LOG_DELAY_NS = 10L * 1000 * 1000 * 1000;

/* State management */
typedef enum {
	PROTO_DRV_STATE_UNLOADED = 0,
	PROTO_DRV_STATE_PROBED,
	PROTO_DRV_STATE_PREOPENED,
	PROTO_DRV_STATE_OPENED,
	PROTO_DRV_STATE_INVALID,
} proto_drv_state_e;
const char *PROTO_DRV_STATE_NAME[PROTO_DRV_STATE_INVALID + 1]
	= {"UNLOADED", "PROBED", "PREOPENED", "OPENED", "INVALID"};

static const u8 proto_drv_thread_state_transition[][PROTO_DRV_STATE_INVALID+1] = {
	/* From    -   To	UNLOADED	PROBED		PREOPENED	OPENED		INVALID*/
	/* UNLOADED	*/ {	0,		1,		0,		0,		0},
	/* PROBED	*/ {	1,		0,		1,		1,		0},
	/* PREOPENED	*/ {	1,		1,		0,		1,		0},
	/* OPENED	*/ {	1,		1,		0,		0,		0},
	/* INVALID	*/ {	0,		0,		0,		0,		0},
};

static struct proto_req_frame *req_frames[NPU_MAX_SESSION] = { 0, };
static struct proto_req_frame *req_frames_cancel[NPU_MAX_SESSION] = { 0, };
static struct proto_req_nw req_nw[NPU_MAX_SESSION] = { 0, };


/* Definition of proto-drv singleton object */
static struct npu_proto_drv npu_proto_drv = {
	.magic_head = PROTO_DRV_MAGIC_HEAD,
	.ast_param = {0},
	.state = ATOMIC_INIT(PROTO_DRV_STATE_UNLOADED),
	.req_id_gen = ATOMIC_INIT(NPU_REQ_ID_INITIAL - 1),
	.high_prio_frame_count = ATOMIC_INIT(0),
	.normal_prio_frame_count = ATOMIC_INIT(0),
	.if_session_ctx = NULL,
	.npu_device = NULL,
	.session_ref = {
		.hash_table = {NULL},
		.entry_list = LIST_HEAD_INIT(npu_proto_drv.session_ref.entry_list),
	},
	.magic_tail = PROTO_DRV_MAGIC_TAIL,
};
struct npu_proto_drv *protodr = &npu_proto_drv;


/*******************************************************************************
 * State management functions
 *
 */
static proto_drv_state_e state_transition(proto_drv_state_e new_state)
{
	proto_drv_state_e old_state;

	old_state = atomic_xchg(&npu_proto_drv.state, new_state);

	/* Check after transition is made - To ensure atomicity */
	if (unlikely(!proto_drv_thread_state_transition[old_state][new_state])) {
		npu_err("Invalid transition [%s] -> [%s]\n",
			PROTO_DRV_STATE_NAME[old_state],
			PROTO_DRV_STATE_NAME[new_state]);
	}
	return old_state;
}

static inline proto_drv_state_e get_state(void)
{
	return atomic_read(&npu_proto_drv.state);
}

#define IS_TRANSITABLE(TARGET) \
({										\
	proto_drv_state_e __curr_state = get_state();				\
	proto_drv_state_e __target_state = (TARGET);				\
	u8 __ret;									\
	__ret = proto_drv_thread_state_transition[__curr_state][__target_state];	\
	if (unlikely(!__ret))								\
		npu_err("Invalid transition (%s) -> (%s)\n",			\
			PROTO_DRV_STATE_NAME[__curr_state],			\
			PROTO_DRV_STATE_NAME[__target_state]);			\
	__ret;									\
})

#define EXPECT_STATE(STATE) \
({										\
	proto_drv_state_e __curr_state = get_state();				\
	proto_drv_state_e __expect_state = (STATE);				\
	if (unlikely(__curr_state != __expect_state))					\
		npu_err("Requires state (%s), but current state is (%s)\n",	\
			PROTO_DRV_STATE_NAME[__expect_state],			\
			PROTO_DRV_STATE_NAME[__curr_state]);			\
	(__curr_state == __expect_state);					\
})

/*******************************************************************************
 * Utility functions
 *
 */

static inline const char *getTypeName(const proto_drv_req_type_e type)
{
	switch (type) {
	case PROTO_DRV_REQ_TYPE_FRAME:
		return TYPE_NAME_FRAME;
	case PROTO_DRV_REQ_TYPE_NW:
		return TYPE_NAME_NW;
	case PROTO_DRV_REQ_TYPE_INVALID:
	default:
		return "INVALID";
	}
}

/* Look-up table for NW names */
static const char *NW_CMD_NAMES[NPU_NW_CMD_END - NPU_NW_CMD_BASE] = {
	NULL,			/* For NPU_NW_CMD_BASE */
	"LOAD",
	"UNLOAD",
	"STREAM_OFF",
	"POWER_CONTROL",
	"PROFILE_START",
	"PROFILE_STOP",
	"FW_TC_EXECUTE",
	"CORE_CTL",
	"CLEAR_CB",
	"MODE",
	"IMB_SIZE",
	"SUSPEND",
	"VOTF",
	"BUCK_CTRL",
};
/* Convinient function to get stringfy name of command */
static const char *__cmd_name(const u32 cmd)
{
	int idx = cmd - NPU_NW_CMD_BASE;

	return NW_CMD_NAMES[idx];
}

/*******************************************************************************
 * proto_req_frame structure API
 *
 */
static struct proto_req_frame* __proto_req_frames_alloc(int uid) {
	req_frames[uid] = kzalloc(NPU_MAX_QUEUE * sizeof(*req_frames[uid]), GFP_KERNEL);
	return req_frames[uid];
}

static struct proto_req_frame* __proto_req_frames_cancel_alloc(int uid) {
	req_frames_cancel[uid] = kzalloc(NPU_MAX_QUEUE * sizeof(*req_frames_cancel[uid]), GFP_KERNEL);
	return req_frames_cancel[uid];
}

static void __proto_req_frames_free(int uid) {
	if (req_frames[uid])
		kfree(req_frames[uid]);
	req_frames[uid] = NULL;
}

static void __proto_req_frames_cancel_free(int uid) {
	if (req_frames_cancel[uid])
		kfree(req_frames_cancel[uid]);
	req_frames_cancel[uid] = NULL;
}

int proto_req_frames_alloc(int uid) {
	int ret = 0;
	if (!__proto_req_frames_alloc(uid)) {
		ret = -ENOMEM;
		goto err_exit;
	}
	if (!__proto_req_frames_cancel_alloc(uid)) {
		ret = -ENOMEM;
		goto err_exit;
	}
	return ret;
err_exit:
	__proto_req_frames_free(uid);
	__proto_req_frames_cancel_free(uid);
	return ret;
}

void proto_req_frames_free(int uid) {
	__proto_req_frames_free(uid);
	__proto_req_frames_cancel_free(uid);
}

/*******************************************************************************
 * Session reference management
 *
 */
static void reset_session_ref(void)
{
	struct session_ref *sess_ref = &(npu_proto_drv.session_ref);

	/* Clear to Zero and initialize list head */
	memset(sess_ref, 0, sizeof(*sess_ref));
	INIT_LIST_HEAD(&sess_ref->entry_list);
}

static u32 __find_hash_id(const npu_uid_t uid)
{
	u32 hash_id;
	u32 add_val = 0;
	struct session_ref *sess_ref = &(npu_proto_drv.session_ref);
	struct session_ref_entry *sess_entry;

	/* Retrive hash_id from session uid */
	hash_id = uid % SESS_REF_HASH_TABLE_SIZE;
	for (add_val = 0; add_val < SESS_REF_HASH_TABLE_SIZE; add_val += SESS_REF_HASH_MAGIC) {
		hash_id = (hash_id + add_val) % SESS_REF_HASH_TABLE_SIZE;
		sess_entry = sess_ref->hash_table[hash_id];
		if (likely(sess_entry != NULL)) {
			if (unlikely(sess_entry->uid == uid)) {
				/* Match */
				return hash_id;
			}
		}
	}

	/* Failed to find */
	return SESS_REF_INVALID_HASH_ID;
}

/* Return 0 if the nw object is not belong to any session.
 * Currently, POWER_DOWN and Profiling commands are not belong to session.
 */
static int is_belong_session(const struct npu_nw *nw)
{
	switch (nw->cmd) {
	case NPU_NW_CMD_POWER_CTL:
	case NPU_NW_CMD_PROFILE_START:
	case NPU_NW_CMD_PROFILE_STOP:
	case NPU_NW_CMD_FW_TC_EXECUTE:
	case NPU_NW_CMD_CORE_CTL:
	case NPU_NW_CMD_MODE:
#if IS_ENABLED(CONFIG_NPU_USE_IMB_ALLOCATOR)
		/* fallthrough */
	case NPU_NW_CMD_IMB_SIZE:
#endif
	case NPU_NW_CMD_SUSPEND:
	case NPU_NW_CMD_BUF_VOTF:
	case NPU_NW_CMD_BUCK_CTRL:
		return 0;
	default:
		return 1;
	}
}


/* Dump the session reference to npu log */
static void log_session_ref(void)
{
	struct session_ref		*sess_ref = &(npu_proto_drv.session_ref);
	struct session_ref_entry	*sess_entry;
	const struct npu_session	*sess;
	int				session_cnt = 0;
	pid_t				u_pid;

	npu_info("Session state list =============================\n");
	list_for_each_entry(sess_entry, &sess_ref->entry_list, list) {
		npu_info("Entry[%d] : UID[%u] state[%d] frame[%s] nw[%s]\n",
			session_cnt, sess_entry->uid, sess_entry->s_state,
			(list_empty(&sess_entry->frame_list)) ? "EMPTY" : "NOT_EMPTY",
			(list_empty(&sess_entry->nw_list)) ? "EMPTY" : "NOT_EMPTY");

		sess = sess_entry->session;
		if (likely(sess)) {
			u_pid = sess->pid;
			npu_info("Entry[%d] : Session UID[%u] PID[%d] frame_id[%u] "
				"CUR[%s] P_TGID[%d] PARENT[%s] MODEL[%s]\n",
				session_cnt, sess->uid, u_pid, sess->frame_id,
				sess->comm, sess->p_tgid, sess->p_comm, sess->model_name);
		} else {
			npu_info("Entry[%d] : NULL Session\n", session_cnt);
		}

		session_cnt++;
	}
	npu_info("End of session state list [%d] entries =========\n", session_cnt);
}

static struct session_ref_entry *__find_session_ref(const npu_uid_t uid)
{
	u32 hash_id;
	struct session_ref *sess_ref = &(npu_proto_drv.session_ref);
	struct session_ref_entry *sess_entry;

	/* Try search on hash table */
	hash_id = __find_hash_id(uid);
	if (likely(hash_id != SESS_REF_INVALID_HASH_ID)) {
		/* Find on hash table */
		sess_entry = sess_ref->hash_table[hash_id];
		goto find_entry;
	}

	/* No entry found on hash table -> Look up the linked list */
	npu_warn("UID=%u cannot be found on hashtable. Lookup on linked list.\n", uid);
	list_for_each_entry(sess_entry, &sess_ref->entry_list, list) {
		if (sess_entry->uid == uid) {
			/* Match */
			goto find_entry;
		}
	}
	npu_warn("UID=%u cannot be found on hash and linked list.\n", uid);
	return NULL;

find_entry:
	/* Now the sess_entry points valid session_ref_entry to session */
	return sess_entry;
}

static struct session_ref_entry *find_session_ref_frame(const struct proto_req_frame *req_frame)
{
	const struct npu_frame *frame;

	frame = &req_frame->frame;
	return __find_session_ref(frame->uid);
}

static struct session_ref_entry *find_session_ref_nw(const struct proto_req_nw *req_nw)
{
	const struct npu_nw *nw;

	nw = &req_nw->nw;
	npu_trace("cmd:%u / nw->uid : %u\n", nw->cmd, nw->uid);

	if (is_belong_session(nw)) {
		return __find_session_ref(nw->uid);
	} else {
		/* REQ_NW not belong to session */
		return NULL;
	}
}

static struct session_ref_entry *alloc_session_ref_entry(const struct npu_session *sess)
{
	struct session_ref_entry *entry;

	/* TODO: Use slab allocator */
	entry = kmalloc(sizeof(*entry), GFP_ATOMIC);
	if (unlikely(entry == NULL))
		return NULL;

	memset(entry, 0, sizeof(*entry));
	entry->hash_id = SESS_REF_INVALID_HASH_ID;
	entry->s_state = SESSION_REF_STATE_INVALID;
	entry->uid = sess->uid;
	entry->session = sess;
	INIT_LIST_HEAD(&entry->list);
	INIT_LIST_HEAD(&entry->frame_list);
	INIT_LIST_HEAD(&entry->nw_list);

	return entry;
}

static void free_session_ref_entry(struct session_ref_entry *sess_entry)
{
	if (unlikely(sess_entry == NULL)) {
		npu_warn("free request for null pointer.\n");
		return;
	}
	kfree(sess_entry);
}

int register_session_ref(struct npu_session *sess)
{
	u32 hash_id;
	u32 add_val = 0;
	struct session_ref *sess_ref = &(npu_proto_drv.session_ref);
	struct session_ref_entry *sess_entry = NULL;

	/* Create entry */
	sess_entry = alloc_session_ref_entry(sess);
	if (unlikely(sess_entry == NULL)) {
		npu_err("fail in alloc_session_ref_entry\n");
		return -ENOMEM;
	}

	/* Find free entry in hash table */
	hash_id = (sess->uid) % SESS_REF_HASH_TABLE_SIZE;
	for (add_val = 0; add_val < SESS_REF_HASH_TABLE_SIZE; add_val += SESS_REF_HASH_MAGIC) {
		hash_id = (hash_id + add_val) % SESS_REF_HASH_TABLE_SIZE;

		if (unlikely(sess_ref->hash_table[hash_id] == NULL)) {
			/* Find room */
			npu_dbg("Register UID at hashtable[%u]\n", hash_id);
			sess_ref->hash_table[hash_id] = sess_entry;
			sess_entry->hash_id = hash_id;
			break;
		}
	}
	if (unlikely(add_val >= SESS_REF_HASH_TABLE_SIZE)) {
		/* Hash table is not available even thought it is registered */
		npu_warn("UID cannot be stored on hash table.\n");
	}

	list_add_tail(&sess_entry->list, &sess_ref->entry_list);
	npu_dbg("session ref @%pK registered.\n", sess_entry);

	return 0;
}

int drop_session_ref(const npu_uid_t uid)
{
	u32 hash_id;
	struct session_ref *sess_ref = &(npu_proto_drv.session_ref);
	struct session_ref_entry *sess_entry = NULL;

	sess_entry = __find_session_ref(uid);
	if (unlikely(sess_entry == NULL)) {
		npu_err("cannot found session reference for UID [%u].\n", uid);
		return -EINVAL;
	}

	/* Remove from hash table */
	hash_id = __find_hash_id(uid);
	if (unlikely(hash_id != SESS_REF_INVALID_HASH_ID)) {
		/* Found on hash table */
		sess_ref->hash_table[hash_id] = NULL;
	}
	/* Check entries */
	if (!list_empty(&sess_entry->frame_list))
		npu_warn("frame list for UID is not empty.\n");

	if (!list_empty(&sess_entry->nw_list))
		npu_warn("network mgmt. list for UID is not empty.\n");

	npu_info("[U%u]session ref @%pK dropped.\n", uid, sess_entry);

	/* Remove from Linked list */
	list_del_init(&sess_entry->list);

	/* Free entry */
	free_session_ref_entry(sess_entry);

	return 0;
}

static int is_list_used(struct list_head *list)
{
	if (likely(!list_empty(list))) {
		/* next is not self and next is not null -> Belong to other list */
		if (likely(list->next != NULL))
			return 1;
	}
	return 0;
}

int link_session_frame(struct proto_req_frame *req_frame)
{
	const struct npu_frame *frame;
	struct session_ref_entry *sess_entry = NULL;

	frame = &req_frame->frame;

	sess_entry = find_session_ref_frame(req_frame);
	if (unlikely(sess_entry == NULL)) {
		npu_uferr("cannot found session ref.\n", frame, frame->session->hids);
		return -EINVAL;
	}
	if (unlikely(is_list_used(&req_frame->sess_ref_list))) {
		npu_err("frame seemed to belong other session. next pointer is %pK\n"
			, req_frame->sess_ref_list.next);
		return -ENODATA;
	}
	INIT_LIST_HEAD(&req_frame->sess_ref_list);
	list_add_tail(&req_frame->sess_ref_list, &sess_entry->frame_list);
	npu_ufdbg("frame linked to ref@%pK.\n", frame, frame->session->hids, sess_entry);
	return 0;
}

int link_session_nw(struct proto_req_nw *req_nw)
{
	const struct npu_nw *nw;
	struct session_ref_entry *sess_entry = NULL;

	nw = &req_nw->nw;

	if (unlikely(!is_belong_session(nw))) {
		/* No link necessary */
		npu_info("NW no need to linked to session reference.\n");
		return 0;
	}

	sess_entry = find_session_ref_nw(req_nw);
	if (unlikely(sess_entry == NULL)) {
		npu_err("cannot found session ref.\n");
		return -EINVAL;
	}
	if (unlikely(is_list_used(&req_nw->sess_ref_list))) {
		npu_err("network mgmt. seemed to belong other session. next pointer is %pK\n"
			, req_nw->sess_ref_list.next);
		return -ENODATA;
	}
	INIT_LIST_HEAD(&req_nw->sess_ref_list);
	list_add_tail(&req_nw->sess_ref_list, &sess_entry->nw_list);
	npu_dbg("NW linked to ref@%pK.\n", sess_entry);
	return 0;
}

int unlink_session_frame(struct proto_req_frame *req_frame)
{
	/* This check is somewhat time consuming operation */
	struct session_ref_entry *sess_entry = NULL;
	struct proto_req_frame *iter_frame;
	struct proto_req_frame *temp_frame;
	const struct npu_frame *frame;

	frame = &req_frame->frame;

	sess_entry = find_session_ref_frame(req_frame);
	if (unlikely(sess_entry == NULL)) {
		npu_uferr("cannot found session ref.\n", frame, frame->session->hids);
		return -EINVAL;
	}
	list_for_each_entry_safe(iter_frame, temp_frame, &sess_entry->frame_list, sess_ref_list) {
		if (unlikely(iter_frame == req_frame))
			goto found_match;
	}
	npu_uferr("frame does not belong to session ref@%pK.\n", frame, frame->session->hids, sess_entry);
	return -EINVAL;

found_match:
	list_del_init(&req_frame->sess_ref_list);
	npu_ufdbg("frame unlinked from ref@%pK.\n", frame, frame->session->hids, sess_entry);
	return 0;
}

int unlink_session_nw(struct proto_req_nw *req_nw)
{
	/* This check is somewhat time consuming operation */
	struct session_ref_entry *sess_entry = NULL;
	struct proto_req_nw *iter_nw;
	const struct npu_nw *nw;

	nw = &req_nw->nw;

	if (!is_belong_session(nw)) {
		/* No unlink necessary */
		npu_info("NW no need to be unlinked from session reference.\n");
		return 0;
	}

	sess_entry = find_session_ref_nw(req_nw);
	if (unlikely(sess_entry == NULL)) {
		npu_err("cannot found session ref.\n");
		return -EINVAL;
	}
	list_for_each_entry(iter_nw, &sess_entry->nw_list, sess_ref_list) {
		if (iter_nw == req_nw)
			goto found_match;
	}
	npu_err("network mgmt. does not belong to session ref@%pK.\n", sess_entry);
	return -EINVAL;

found_match:
	list_del_init(&req_nw->sess_ref_list);
	npu_info("NW unlinked from ref@%pK.\n", sess_entry);
	return 0;
}

/*
 * Returns 1 if the specified npu_nw object is the only linked to its associated session.
 * Otherwise, returns 0.
 */
int is_last_session_ref(struct proto_req_nw *req_nw)
{
	struct session_ref_entry *sess_entry = NULL;
	struct proto_req_nw *iter_nw;
	const struct npu_nw *nw;
	int ret;

	nw = &req_nw->nw;

	sess_entry = find_session_ref_nw(req_nw);
	if (unlikely(sess_entry == NULL)) {
		npu_err("cannot found session ref.\n");
		return 0;
	}
	/* No frame shall be associated */
	if (unlikely(!list_empty(&sess_entry->frame_list)))
		return 0;	/* FALSE */

	/* Only one frame shall be available, and it should be nw */
	ret = 0;
	list_for_each_entry(iter_nw, &sess_entry->nw_list, sess_ref_list) {
		if (iter_nw == req_nw)
			ret = 1;	/* TRUE, but need to check other entry */
		else
			return 0;	/* Other entry except nw -> FALSE */
	}
	return ret;
}

/*
 * Generate a unique npu_req_id and return it.
 * Current implementation implies the npu_req_id_gen is
 * signed integer type.
 */
static npu_req_id_t get_next_npu_req_id(void)
{
	/* handling roll over
	   The initial value is NPU_REQ_ID_INITIAL - 1 because
	   the return value is made by current counter + 1 */
	atomic_cmpxchg(&npu_proto_drv.req_id_gen, NPU_REQ_ID_ROLLOVER, (NPU_REQ_ID_INITIAL - 1));

	/* return next count */
	return (npu_req_id_t)atomic_inc_return(&npu_proto_drv.req_id_gen);
}

#ifndef CONFIG_NPU_KUNIT_TEST
void proto_drv_frame_dump(struct npu_frame *frame)
{
	struct av_info *IFM_info;
	struct av_info *OFM_info;
	struct addr_info *IFM_addr;
	struct addr_info *OFM_addr;

	size_t IFM_cnt;
	size_t OFM_cnt;
	size_t idx1 = 0;

	if (!frame)
		return;

	IFM_info = &frame->IFM_info[0];
	OFM_info = &frame->OFM_info[0];
	if (IFM_info != NULL && OFM_info != NULL) {
		IFM_addr = IFM_info->addr_info;
		OFM_addr = OFM_info->addr_info;
		IFM_cnt = IFM_info->address_vector_cnt;
		OFM_cnt = OFM_info->address_vector_cnt;

		for (idx1 = 0; idx1 < IFM_cnt; idx1++) {
			npu_dump("- %u %d %pK %pad %zu\n", (IFM_addr + idx1)->av_index,
					MEMORY_TYPE_IN_FMAP, (IFM_addr + idx1)->vaddr,
					&((IFM_addr + idx1)->daddr), (IFM_addr + idx1)->size);
		}
		for (idx1 = 0; idx1 < OFM_cnt; idx1++) {
			npu_dump("- %u %d %pK %pad %zu\n", (OFM_addr + idx1)->av_index,
					MEMORY_TYPE_OT_FMAP, (OFM_addr + idx1)->vaddr,
					&((OFM_addr + idx1)->daddr), (OFM_addr + idx1)->size);
		}
	}
}
#endif

int session_fault_listener(void)
{
	#define mn_state_f(x)	#x
	struct session_ref_entry *sess_entry = NULL;
	struct session_ref *sess_ref = &(npu_proto_drv.session_ref);
	struct proto_req_frame *iter_frame;
	struct proto_req_nw *iter_nw;
	struct npu_frame *frame;
	struct npu_nw	*nw;
	struct npu_session *session;

	int qbuf_IOFM_idx;
	int dqbuf_IOFM_idx;
	int session_processing_cnt = 0;

	size_t idx2 = 0;

	int *session_chk;
	u32 session_uid;
	u32 req_cnt = 0;

	session_chk = kvmalloc(NPU_MAX_SESSION * sizeof(int), GFP_KERNEL | __GFP_ZERO);
	if (session_chk == NULL) {
		npu_dump("Can not allocate session_chk, so just skip this function\n");
		return 0;
	}

	DUMP_CALL_STACK;

	idx2 = 0;
	list_for_each_entry(sess_entry, &sess_ref->entry_list, list) {
		list_for_each_entry(iter_nw, &sess_entry->nw_list, sess_ref_list) {
			if (iter_nw->state == PROCESSING)
				req_cnt++;
		}
		list_for_each_entry(iter_frame, &sess_entry->frame_list, sess_ref_list) {
			if (iter_frame->state == PROCESSING)
				req_cnt++;
		}
	}

	npu_dump("<Outstanding requeset [%u]>\n", req_cnt);
	npu_dump("[Index] [Type] [KVA] [DVA] [Size]\n");

	idx2 = 0;
	list_for_each_entry(sess_entry, &sess_ref->entry_list, list) {
		list_for_each_entry(iter_nw, &sess_entry->nw_list, sess_ref_list) {
			if (iter_nw->state == PROCESSING) {
				nw = &iter_nw->nw;
				npu_dump("[%zu] Type:NW UID:%u ReqID:%u FrameID:N/A CMD:%d MsgID:%d\n",
					idx2, nw->uid, nw->npu_req_id, nw->cmd, nw->msgid);
				idx2++;
			}
		}
		list_for_each_entry(iter_frame, &sess_entry->frame_list, sess_ref_list) {
			if (iter_frame->state == PROCESSING) {
				frame = &iter_frame->frame;
				npu_dump("[%zu] Type:FRAME UID:%u ReqID:%u FrameID:%u CMD:%d MsgID:%d\n",
					idx2, frame->uid, frame->npu_req_id, frame->frame_id, frame->cmd, frame->msgid);
				proto_drv_frame_dump(frame);
				idx2++;
			}
		}
	}

	idx2 = 0;
	list_for_each_entry(sess_entry, &sess_ref->entry_list, list) {
		list_for_each_entry(iter_frame, &sess_entry->frame_list, sess_ref_list) {
			if (iter_frame->state == PROCESSING) {
				frame = &iter_frame->frame;
				session = frame->session;
				if (!session)
					continue;

				session_uid = session->uid;
				session_uid++;
				for (idx2 = 0; idx2 < NPU_MAX_SESSION; idx2++) {
					if (session_chk[idx2] != session_uid)
						session_chk[idx2] = session_uid;
				}
			}
		}
	}
	for (idx2 = 0; idx2 < NPU_MAX_SESSION; idx2++) {
		if (session_chk[idx2] == 0) {
			session_processing_cnt = idx2;
			break;
		}
	}

	npu_dump("<Session information [%d]>\n", session_processing_cnt);
	npu_dump("[Index] [Type] [KVA] [DVA] [Size]\n");

	idx2 = 0;
	list_for_each_entry(sess_entry, &sess_ref->entry_list, list) {
		list_for_each_entry(iter_frame, &sess_entry->frame_list, sess_ref_list) {
			if (iter_frame->state == PROCESSING) {
				frame = &iter_frame->frame;
				session = frame->session;
				if (!session)
					continue;

				session_uid = session->uid;
				session_uid++;
				for (idx2 = 0; idx2 < NPU_MAX_SESSION; idx2++) {
					if (session_chk[idx2] == session_uid)
						continue;
				}
				session_uid--;

				qbuf_IOFM_idx = session->qbuf_IOFM_idx;
				dqbuf_IOFM_idx = session->dqbuf_IOFM_idx;
				npu_dump("[%zu] UID:%d q/dq_buf_idx(%d/%d)\n",
					idx2, session_uid, qbuf_IOFM_idx, dqbuf_IOFM_idx);
				npu_session_dump(session);
				idx2++;
			}
		}
	}

	if (session_chk)
		kvfree(session_chk);

	return 0;
}

/*******************************************************************************
 * Interfacing functions
 */

static int nw_mgmt_op_put_result(const struct proto_req_nw *src)
{
	int ret;
	struct nw_result result;

	/* Save result */
	result.result_code = src->nw.result_code;
	result.nw = src->nw;
	/* Invoke callback registered on npu_nw object with result code */
	ret = npu_ncp_mgmt_save_result(src->nw.notify_func, src->nw.session, result);
	if (unlikely(ret)) {
		npu_err("error(%d) in npu_ncp_mgmt_save_result\n", ret);
		return ret;
	}

	return 0;
}

static int npu_queue_op_put_result(const struct proto_req_frame *src)
{
	const struct npu_frame *result;

	result = &(src->frame);
	npu_buffer_q_notify_done(result);

	return 1;
}

static int get_msgid_type(const int msgid)
{
	return msgid < 64 ? msgid_get_pt_type(&npu_proto_drv.msgid_pool, msgid) : 0;
}

/* nw_mbox_ops -> Use npu-if-protodrv-mbox object stored in npu_proto_drv */
static int nw_mbox_op_is_available(void)
{
	return npu_nw_mbox_op_is_available();
}
static int nw_mbox_ops_get(struct proto_req_nw **target)
{
	return npu_nw_mbox_ops_get(&npu_proto_drv.msgid_pool, target);
}
static int nw_mbox_ops_put(struct proto_req_nw *src)
{
	return npu_nw_mbox_ops_put(&npu_proto_drv.msgid_pool, src);
}
/* frame_mbox_ops -> Use npu-if-protodrv-mbox object stored in npu_proto_drv */
static int frame_mbox_op_is_available(void)
{
	return npu_frame_mbox_op_is_available();
}

static int frame_mbox_ops_get(struct proto_req_frame **target)
{
	return npu_frame_mbox_ops_get(&npu_proto_drv.msgid_pool, target);
}
static int frame_mbox_ops_put(struct proto_req_frame *src)
{
	return npu_frame_mbox_ops_put(&npu_proto_drv.msgid_pool, src);
}

/**********************************************
*
* Emergency Error Set Function in Proto Drv
*
***********************************************/

/* Error handler helper function */
static int __mbox_frame_ops_put(struct proto_req_frame *entry)
{
	if (unlikely(npu_device_is_emergency_err(npu_proto_drv.npu_device))) {
		npu_ufwarn("EMERGENCY - do not send request to hardware.\n", &entry->frame, entry->frame.session->hids);
		return 0;
	}

	return frame_mbox_ops_put(entry);
}

/*
 * Collect frame processing request and start processing.
 *
 * FREE -> REQUESTED
 */
int proto_drv_handler_frame_requested(struct npu_frame *frame)
{
	int ret = 0;
	int mbox_result = 0;
	struct proto_req_frame *entry, *opposite_entry;
	npu_uid_t uid;
	struct npu_queue_list *incl;
	lsm_list_type_e prev_state;
	uid = frame->uid; // session ID
	incl = frame->input;

	switch (frame->cmd) {
	case NPU_FRAME_CMD_Q:
		entry = &req_frames[uid][incl->index];
		if (entry->state != FREE) {
			npu_uferr("entry->state[%d] is not FREE",
				&entry->frame, entry->frame.session->hids, entry->state);
			entry->frame.result_code = NPU_ERR_DRIVER(NPU_ERR_INVALID_STATE);
			ret = -EINPROGRESS;
			goto error_no_entry;
		}
		break;

	case NPU_FRAME_CMD_Q_CANCEL:
		entry = &req_frames_cancel[uid][incl->index];
		if (entry->state != FREE) {
			npu_uferr("entry->state[%d] is not FREE",
				&entry->frame, entry->frame.session->hids, entry->state);
			entry->frame.result_code = NPU_ERR_DRIVER(NPU_ERR_INVALID_STATE);
			ret = -EINPROGRESS;
			goto error_no_entry;
		}

		opposite_entry = &req_frames[uid][incl->index];
		if (opposite_entry->state != FREE) {
			opposite_entry->frame.request_cancel = true;
		}
		break;
	default:
		npu_err("[uid %d][frame_id %d] cannot support frame cmd = %d\n",
			uid, incl->index, frame->cmd);
		ret = -EOPNOTSUPP;
		goto error_no_entry;
		break;
	}

	entry->frame = *frame;
	entry->frame.npu_req_id = get_next_npu_req_id();

	/* Link to the session reference */
	ret = link_session_frame(entry);
	if (unlikely(ret)) {
		npu_uferr("cannot link session (ret=%d)\n", &entry->frame, entry->frame.session->hids, ret);
		entry->frame.result_code = NPU_ERR_DRIVER(NPU_ERR_INVALID_UID);
		goto error_linking;
	}

	npu_ufinfo("(REQ)FRAME: cmd:%u / req_id:%u / frame_id:%u / model_name[%c] : %s\n",
		&entry->frame, entry->frame.session->hids, entry->frame.cmd, entry->frame.npu_req_id,
		entry->frame.frame_id,
		entry->frame.session->is_instance_1 ? '1' : 'N',
		entry->frame.session->model_name);
	prev_state = entry->state;
	entry->state = PROCESSING;
	mbox_result = __mbox_frame_ops_put(entry);
	if (unlikely(mbox_result <= 0)) {
		entry->state = prev_state;
		npu_uferr("REQUESTED %s cannot be queued to mbox [frame_id=%u, npu_req_id=%u]\n",
			&entry->frame, entry->frame.session->hids, TYPE_NAME_FRAME, entry->frame.frame_id, entry->frame.npu_req_id);
		npu_uferr("MBOX failed (mbox_result=%d)\n",
			&entry->frame, entry->frame.session->hids, mbox_result);
		entry->frame.result_code = NPU_ERR_DRIVER(NPU_ERR_INVALID_UID);
		ret = -ECOMM;
		goto error_mbox;
	}

	return 0;

error_mbox:
error_linking:
error_no_entry:
	return ret;
}

/* Error handler helper function */
static int __mbox_nw_ops_put(struct proto_req_nw *entry)
{
	int ret;

	/*
	 * No further request is pumping into hardware
	 * on emergency recovery mode
	 */
	if (unlikely(npu_device_is_emergency_err(npu_proto_drv.npu_device))) {
		/* Print log message only if the list is not empty */
		npu_warn("EMERGENCY - do not send request [%d:%s] to hardware.\n",
			entry->nw.cmd, __cmd_name(entry->nw.cmd));
		return 0;
	}

	ret = nw_mbox_ops_put(entry);
	if (unlikely(ret <= 0))
		npu_warn("REQUESTED %s cannot be queued to mbox [npu_req_id=%u]\n",
				TYPE_NAME_NW, entry->nw.npu_req_id);
	return ret;
}

int proto_drv_handler_nw_requested(struct npu_nw *nw)
{
	int ret = 0, ret2 = 0;
	int mbox_result = 0;
	npu_uid_t uid = 0;
	lsm_list_type_e prev_state;
	struct proto_req_nw *entry;
	struct session_ref_entry *session_ref_entry;
	struct mutex *lock = &npu_proto_drv.request_lock;

	mutex_lock(lock);
	uid = nw->uid;
	entry = &req_nw[uid];
	entry->nw = *nw;

	entry->nw.npu_req_id = get_next_npu_req_id();

	// state != free

	if (entry->nw.cmd == NPU_NW_CMD_LOAD) {
		ret = register_session_ref(entry->nw.session);
		if (unlikely(ret)) {
			npu_err("cannot register session: ret = %d\n", ret);
			entry->nw.result_code = NPU_ERR_DRIVER(NPU_ERR_SESSION_REGISTER_FAILED);
			goto error_session_req;
		}
	}

	ret = link_session_nw(entry);
	if (unlikely(ret)) {
		npu_err("cannot link session: ret = %d\n", ret);
		entry->nw.result_code = NPU_ERR_DRIVER(NPU_ERR_INVALID_UID);
		goto error_nw_req;
	}

	if (entry->nw.cmd == NPU_NW_CMD_STREAMOFF ||entry->nw.cmd == NPU_NW_CMD_UNLOAD) {
		session_ref_entry = find_session_ref_nw(entry);
		if (unlikely(session_ref_entry == NULL)) {
			npu_err("requested STREAM_OFF, but Session entry find error.\n");
			entry->nw.result_code = NPU_ERR_DRIVER(NPU_ERR_INVALID_UID);
			ret = -EINVAL;
			goto error_req;
		}

		if (session_ref_entry->s_state != SESSION_REF_STATE_ACTIVE) {
			npu_err("err!!!\n");
			ret = -EPERM;
			goto error_req;
		}
	}

	npu_info("(REQ)NW: cmd:%u(%s) / req_id:%u \n", entry->nw.cmd, __cmd_name(entry->nw.cmd), entry->nw.npu_req_id);

	prev_state = entry->state;
	entry->state = PROCESSING;
	mbox_result = __mbox_nw_ops_put(entry);
	if (unlikely(mbox_result <= 0)) {
		entry->state = prev_state;
		npu_err("REQUESTED %s cannot be queued to mbox [uid=%u, npu_req_id=%u]\n",
			TYPE_NAME_NW, entry->nw.uid, entry->nw.npu_req_id);
		npu_err("MBOX failed (mbox_result=%d)\n", mbox_result);
		ret = -ECOMM;
		goto error_mbox;
	}

	mutex_unlock(lock);
	return ret;

error_mbox:
error_req:
error_nw_req:
	ret2 = unlink_session_nw(entry);
	if (unlikely(ret2))
		npu_err("unlink_session_nw for CMD[%u] failed : %d\n", entry->nw.cmd, ret2);
error_session_req:
	ret2 = drop_session_ref(entry->nw.uid);
	if (unlikely(ret2))
		npu_err("drop_session_ref error : %d\n", ret2);
	mutex_unlock(lock);
	return ret;
}

/*
 * Get result of frame processing from NPU hardware
 * and mark it as completed
 *
 * PROCESSING -> COMPLETED
 */
int proto_drv_handler_frame_processing(void)
{
	int handle_cnt = 0;
	struct npu_queue_list *incl; // input container list
	struct proto_req_frame *entry;
	struct proto_req_frame *received_entry;
	npu_uid_t uid;

	while (frame_mbox_ops_get(&received_entry) > 0) {
		/* Check entry's state */
		uid = received_entry->frame.uid;
		incl = received_entry->frame.input;

		if (received_entry->frame.cmd == NPU_FRAME_CMD_Q_CANCEL)
			entry = &req_frames_cancel[uid][incl->index];
		else
			entry = &req_frames[uid][incl->index];

		if (unlikely(entry->state != PROCESSING)) {
			npu_warn("out of order response from mbox");
			continue;
		}
		/* Result code already set on frame_mbox_ops_get() -> Just change its state */
		entry->state = FREE;
		entry->frame.result_code = (received_entry->frame).result_code;
		entry->frame.duration = (received_entry->frame).duration;
		entry->frame.request_cancel = false;

		if (unlikely(unlink_session_frame(entry))) {
			npu_uferr("unlink_session_frame failed\n", &entry->frame, entry->frame.session->hids);
			continue;
		}

		if (received_entry->frame.cmd == NPU_FRAME_CMD_Q) {
			npu_queue_op_put_result(entry);
		} else {
			entry->frame.session->nw_result.result_code = (received_entry->frame).result_code;
			entry->frame.session->nw_result.nw.result_value = (received_entry->frame).result_value;
			wake_up(&entry->frame.session->wq);
		}
		handle_cnt++;
	}

	return handle_cnt;
}

/*
 * Get result of network management from NPU hardware
 * and mark it as completed
 *
 * PROCESSING -> COMPLETED
 */
static int npu_protodrv_handler_nw_processing(void)
{
	int ret = 0;
	struct proto_req_nw *entry;
	struct session_ref_entry *session_ref_entry;
	struct mutex *lock = &npu_proto_drv.request_lock;

	mutex_lock(lock);
	while (nw_mbox_ops_get(&entry) > 0) {
		/* Check entry's state */
		if (unlikely(entry->state != PROCESSING)) {
			npu_warn("out of order response from mbox");
			continue;
		}

		ret = nw_mgmt_op_put_result(entry);
		if (ret)
			npu_err("(COMPLETED)NW: notification sent result\n");

		ret = unlink_session_nw(entry);
		if (unlikely(ret))
			npu_err("unlink_session_nw for CMD[%u] failed : %d\n", entry->nw.cmd, ret);

		session_ref_entry = find_session_ref_nw(entry);

		switch (entry->nw.cmd) {
		case NPU_NW_CMD_POWER_CTL:
		case NPU_NW_CMD_MODE:
		case NPU_NW_CMD_IMB_SIZE:
			break;
		case NPU_NW_CMD_LOAD:
			if (likely(entry->nw.result_code == NPU_ERR_NO_ERROR))
				session_ref_entry->s_state = SESSION_REF_STATE_ACTIVE;
			break;
		case NPU_NW_CMD_STREAMOFF:
			if (likely((entry->nw.result_code == NPU_ERR_NO_ERROR) && is_last_session_ref(entry)))
				session_ref_entry->s_state = SESSION_REF_STATE_INACTIVE;
			break;
		case NPU_NW_CMD_UNLOAD:
			if (likely((entry->nw.result_code == NPU_ERR_NO_ERROR) && is_last_session_ref(entry)))
				session_ref_entry->s_state = SESSION_REF_STATE_INVALID;
			ret = drop_session_ref(entry->nw.uid);
				if (unlikely(ret))
					npu_err("drop_session_ref error : %d\n", ret);
			break;
		default:
			break;
		}

		entry->state = FREE;
		npu_info("(COMPLETED)NW: cmd:%u(%s) / req_id:%u \n", entry->nw.cmd, __cmd_name(entry->nw.cmd), entry->nw.npu_req_id);
	}

	mutex_unlock(lock);
	return ret;
}

/* Main thread function performed by AST */
static int proto_drv_do_task(struct auto_sleep_thread_param *data)
{
	int ret = 0;

	if (unlikely(!EXPECT_STATE(PROTO_DRV_STATE_OPENED)))
		return 0;

	ret += proto_drv_handler_frame_processing();
	ret += npu_protodrv_handler_nw_processing();

	npu_trace("return value = %d\n", ret);
	return ret;
}

static int proto_drv_check_work(struct auto_sleep_thread_param *data)
{
	if (unlikely(!EXPECT_STATE(PROTO_DRV_STATE_OPENED)))
		return 0;

	return ((nw_mbox_op_is_available() > 0)	|| (frame_mbox_op_is_available() > 0));
}

static void proto_drv_on_idle(struct auto_sleep_thread_param *data, s64 idle_duration_ns)
{
	if (unlikely(idle_duration_ns < NPU_PROTO_DRV_IDLE_LOG_DELAY_NS))
		return;

	/* Idle is longer than NPU_PROTO_DRV_IDLE_LOG_DELAY_NS */
	npu_warn("NPU driver is idle for [%lld ns].\n", idle_duration_ns);

	/* Print out session info */
	log_session_ref();
}

static void proto_drv_ast_signal_from_session(void)
{
	auto_sleep_thread_signal(&npu_proto_drv.ast);
}

static void proto_drv_ast_signal_from_mailbox(void *arg)
{
	auto_sleep_thread_signal(&npu_proto_drv.ast);
}

/*******************************************************************************
 * Object lifecycle functions
 *
 * Those functions are exported and invoked by npu-device
 */
int proto_drv_probe(struct npu_device *npu_device)
{
	if (unlikely(!IS_TRANSITABLE(PROTO_DRV_STATE_PROBED)))
		return -EPERM;

	npu_proto_drv.npu_device = npu_device;

	state_transition(PROTO_DRV_STATE_PROBED);
	return 0;
}

int proto_drv_release(void)
{
	if (unlikely(!IS_TRANSITABLE(PROTO_DRV_STATE_UNLOADED))) {
		return -EPERM;
	}

	npu_proto_drv.npu_device = NULL;

	state_transition(PROTO_DRV_STATE_UNLOADED);
	return 0;
}

bool proto_check_already_been_requested(int uid)
{
	if (!req_frames[uid])
		return false;

	for (int i = 0; i < NPU_MAX_QUEUE; i++)
		if (req_frames[uid][i].state != FREE
			&& req_frames[uid][i].frame.request_cancel)
			return true;

	return false;
}

int set_cpu_affinity(unsigned long *task_cpu_affinity)
{
	int ret = 0;

#if !IS_ENABLED(CONFIG_NPU_AST_WQ)
	if (unlikely(!npu_proto_drv.ast.thread_ref)) {
		npu_err("Failed to get AST Thread\n");
		return -EINVAL;
	}

	ret = set_cpus_allowed_ptr(npu_proto_drv.ast.thread_ref, to_cpumask(task_cpu_affinity));
	if (unlikely(ret))
		npu_warn("fail(%d) in set_cpus_allowed_ptr(%lu)\n", ret, *task_cpu_affinity);
#endif
	return ret;
}

int proto_drv_open(struct npu_device *npu_device)
{
	int ret = 0;
#if !IS_ENABLED(CONFIG_NPU_AST_WQ)
	const char *buf;
	struct sched_param ast_sched_param;
	struct cpumask cpu_mask;
#endif

	if (unlikely(!IS_TRANSITABLE(PROTO_DRV_STATE_OPENED)))
		return -EPERM;

	npu_proto_drv.open_steps = 0;
	state_transition(PROTO_DRV_STATE_PREOPENED);

	/* Initialize session ref */
	reset_session_ref();
	mutex_init(&npu_proto_drv.request_lock);
	set_bit(PROTO_DRV_OPEN_SESSION_REF, &npu_proto_drv.open_steps);

	/* Initialize interface with session */
	npu_proto_drv.if_session_ctx = npu_if_session_protodrv_ctx_open();
	if (unlikely(!npu_proto_drv.if_session_ctx)) {
		npu_err("npu_if_session_protodrv init failed.\n");
		ret = -EINVAL;
		goto err_exit;
	}
	set_bit(PROTO_DRV_OPEN_IF_SESSION_CTX, &npu_proto_drv.open_steps);

	/* Register signaling callback - Session side */
	npu_buffer_q_register_cb(proto_drv_ast_signal_from_session);
	npu_ncp_mgmt_register_cb(proto_drv_ast_signal_from_session);
	set_bit(PROTO_DRV_OPEN_REGISTER_CB, &npu_proto_drv.open_steps);

	/* Register signaling callback and msgid type lookup function
	 * will be called from Mailbox handler
	 */
	npu_mbox_op_register_notifier(proto_drv_ast_signal_from_mailbox);
	npu_mbox_op_register_msgid_type_getter(get_msgid_type);
	set_bit(PROTO_DRV_OPEN_REGISTER_NOTIFIER, &npu_proto_drv.open_steps);

	/* MSGID pool initialization */
	msgid_pool_init(&npu_proto_drv.msgid_pool);
	set_bit(PROTO_DRV_OPEN_MSGID_POOL, &npu_proto_drv.open_steps);
	set_bit(PROTO_DRV_OPEN_NW_LSM, &npu_proto_drv.open_steps);

	/* AST initialization */
	ret = auto_sleep_thread_create(&npu_proto_drv.ast,
		NPU_PROTO_DRV_AST_NAME,
		proto_drv_do_task, proto_drv_check_work, proto_drv_on_idle, 0);
	if (unlikely(ret)) {
		npu_err("fail(%d) in AST create\n", ret);
		goto err_exit;
	}
	set_bit(PROTO_DRV_OPEN_AST_CREATE, &npu_proto_drv.open_steps);

	state_transition(PROTO_DRV_STATE_OPENED);
	ret = auto_sleep_thread_start(&npu_proto_drv.ast, npu_proto_drv.ast_param, npu_device->dev);
	if (unlikely(ret)) {
		npu_err("fail(%d) in AST start\n", ret);
		goto err_exit;
	}
	set_bit(PROTO_DRV_OPEN_AST_START, &npu_proto_drv.open_steps);
#if !IS_ENABLED(CONFIG_NPU_AST_WQ)
	ret = of_property_read_u32(npu_device->dev->of_node,
		"samsung,npuproto-task-priority", &(ast_sched_param.sched_priority));
	if (unlikely(ret))
		ast_sched_param.sched_priority = 1;
	npu_info("set the priority of AST to %u\n", ast_sched_param.sched_priority);
	ret = sched_setscheduler_nocheck(npu_proto_drv.ast.thread_ref, SCHED_FIFO, &ast_sched_param);
	if (unlikely(ret))
		npu_warn("fail(%d) in sched_setscheduler_nocheck(prio %u)", ret, ast_sched_param.sched_priority);

	ret = of_property_read_string(npu_device->dev->of_node,
		"samsung,npuproto-task-cpu-affinity", &buf);
	if (unlikely(ret)) {
		npu_info("set the CPU affinity of AST to 5\n");
		cpumask_set_cpu(5, &cpu_mask);
	}	else {
		npu_info("set the CPU affinity of AST to %s\n", buf);
		cpulist_parse(buf, &cpu_mask);
	}

	ret = set_cpus_allowed_ptr(npu_proto_drv.ast.thread_ref, &cpu_mask);
	if (unlikely(ret))
	    npu_warn("fail(%d) in set_cpus_allowed_ptr\n", ret);
#endif
	set_bit(PROTO_DRV_OPEN_COMPLETE, &npu_proto_drv.open_steps);
	return 0;

err_exit:
	return ret;
}

int proto_drv_close(struct npu_device *npu_device)
{

	if (unlikely(!IS_TRANSITABLE(PROTO_DRV_STATE_PROBED)))
		return -EPERM;

	BIT_CHECK_AND_EXECUTE(PROTO_DRV_OPEN_COMPLETE, &npu_proto_drv.open_steps, NULL, ;);

	BIT_CHECK_AND_EXECUTE(PROTO_DRV_OPEN_AST_START, &npu_proto_drv.open_steps, "Stopping AST", {
		auto_sleep_thread_terminate(&npu_proto_drv.ast);
	});

	BIT_CHECK_AND_EXECUTE(PROTO_DRV_OPEN_AST_CREATE, &npu_proto_drv.open_steps, NULL, ;);
	BIT_CHECK_AND_EXECUTE(PROTO_DRV_OPEN_NW_LSM, &npu_proto_drv.open_steps, NULL, ;);
	BIT_CHECK_AND_EXECUTE(PROTO_DRV_OPEN_MSGID_POOL, &npu_proto_drv.open_steps, NULL, ;);
	BIT_CHECK_AND_EXECUTE(PROTO_DRV_OPEN_REGISTER_NOTIFIER, &npu_proto_drv.open_steps, NULL, ;);
	BIT_CHECK_AND_EXECUTE(PROTO_DRV_OPEN_REGISTER_CB, &npu_proto_drv.open_steps, NULL, ;);

	BIT_CHECK_AND_EXECUTE(PROTO_DRV_OPEN_IF_SESSION_CTX,
		&npu_proto_drv.open_steps,
		"Close npu_if_session_protodrv", {
		npu_if_session_protodrv_ctx_close();
		npu_proto_drv.if_session_ctx = NULL;
	});

	BIT_CHECK_AND_EXECUTE(PROTO_DRV_OPEN_SESSION_REF, &npu_proto_drv.open_steps, NULL, ;);

#ifdef MBOX_MOCK_ENABLE
	BIT_CHECK_AND_EXECUTE(PROTO_DRV_OPEN_SETUP_MBOX_MOCK, &npu_proto_drv.open_steps, NULL, ;);
#endif

	if (unlikely(npu_proto_drv.open_steps != 0))
		npu_warn("Missing clean-up steps [%lu] found.\n", npu_proto_drv.open_steps);

	state_transition(PROTO_DRV_STATE_PROBED);
	return 0;
}

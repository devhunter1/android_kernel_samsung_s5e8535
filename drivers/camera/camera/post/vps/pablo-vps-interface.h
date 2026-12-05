/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung EXYNOS CAMERA PostProcessing vps driver
 *
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */


#ifndef _VPS_INTERFACE_H_
#define _VPS_INTERFACE_H_

#include <linux/types.h>
#include <linux/interrupt.h>
#include <linux/timer.h>
#include <linux/workqueue.h>

#include "pablo-mailbox-ipc.h"
#include "pablo-mailbox-msgid.h"
#include "pablo-vps-config.h"
#include "pablo-vps-job.h"

#if IS_ENABLED(CONFIG_CAMERA_PP_VPS_V2_0_0_OBJ)
#include "pablo-hw-api-vps-mailbox-v2.h"
#else
#include "pablo-hw-api-vps-mailbox-v1.h"
#endif

#define BUFSIZE	MAILBOX_REPORT_SIZE

#define LOAD_BUFFER_NUM		2
#define NUM_EXEC_DEV_BUFFER	32
#define NPE_BUF_MAX		2
#define VGO_NAME_MAX		64

#define VPS_INTR_CLR_TIMEOUT_MSEC (10)

#define LINE_TO_SGMT(sgmt_len, ptr) ((ptr) & ((sgmt_len) - 1))

/*
 * kernel/include/uapi/linux/videodev2.h
 * this is v4l2 buffer flags which returns to user by dqbuf
 * ......
 * Buffer is ready, but the data contained within is corrupted.
 * #define V4L2_BUF_FLAG_ERROR			0x00000040
 * ......
 * #define V4L2_BUF_FLAG_TSTAMP_SRC_MASK	0x00070000
 * #define V4L2_BUF_FLAG_TSTAMP_SRC_EOF		0x00000000
 * #define V4L2_BUF_FLAG_TSTAMP_SRC_SOE		0x00010000
 * mem2mem encoder/decoder
 * #define V4L2_BUF_FLAG_LAST			0x00100000
 *
 * request_fd is valid
 * #define V4L2_BUF_FLAG_REQUEST_FD		0x00800000
 */
#define VPS_BUF_FLAG_JOB_TIMEOUT		0x01000000
#define VPS_BUF_FLAG_JOB_PURGED			0x02000000
#define VPS_BUF_FLAG_JOB_UNLOADED		0x04000000

struct vps_interface {
	/* mailbox header address */
	struct mailbox_hdr *mbox_hdr;
	/* mailbox sfr address */
	struct mailbox_sfr *sfr;
	/* mailbox DSRAM buffer for communication with vcpu */
	ulong mbox_addr;
	struct mutex lock;
	struct vps_dev *vps;
	struct workqueue_struct *wq;
	struct work_struct work_report;
	struct vps_msgid_pool msgid_pool;
	struct task_struct *thread;
	wait_queue_head_t wait;
};

enum dev_buffer_type {
	DEV_BUFFER_TYPE_CASIP_HLI = 0,
	DEV_BUFFER_TYPE_NPE_MODEL_INFO,
	DEV_BUFFER_TYPE_INPUT,
	DEV_BUFFER_TYPE_OUTPUT,
	DEV_BUFFER_TYPE_USER_SCALRA,
	DEV_BUFFER_TYPE_CUSTOM,
	DEV_BUFFER_TYPE_INTERNAL,
	DEV_BUFFER_TYPE_NONE = 0x7000,
};

static const char *const buffer_type_str[] = { "CASIP_HLI",   "NPE_MODEL_INFO", "INPUT",   "OUTPUT",
					       "USER_SCALRA", "CUSTOM",		"INTERNAL" };

struct vps_dvfs_info {
	u32 stream_cnt;
	u32 scenario;
};

/**                        CASIP:NPE
 * VPS_GRAPH_DIRECTION_NONE ( 0 : 0 )
 * VPS_GRAPH_NPE_ONLY       ( 0 : 1 )
 * VPS_GRAPH_CASIP_ONLY     ( 1 : 0 )
 * VPS_GRAPH_NPE_CASIP      ( 1 : 1 )
 */
enum vps_graph_direction {
	VPS_GRAPH_DIRECTION_NONE,
	VPS_GRAPH_NPE,
	VPS_GRAPH_CASIP,
	VPS_GRAPH_NPE_CASIP,
};

enum vps_buffer_flag {
	VPS_BUFFER_FLAG_NON_CACHED,
	VPS_BUFFER_FLAG_CACHED,
};

struct dma_buffer {
	int fd;
	uint8_t *ptr;
	uint32_t size;
	uint32_t flags;
};

struct dev_buffer {
	enum dev_buffer_type buffer_type;
	uint32_t index; /* Buffer index. this is used for only execute */
	struct dma_buffer buffer; /* TODO: Add flag to dma_buffer? */
};

struct vps_load_params {
	enum vps_graph_direction type;
	int32_t graph_id;
	uint32_t timeout_ms;
#if !IS_ENABLED(CONFIG_CAMERA_PP_VPS_V1_0_0_OBJ)
	char vgo_name[VGO_NAME_MAX];
#endif
	struct dev_buffer npe_load_buf; /* NPE bin buffer*/
	struct dev_buffer casip_load_buf; /* CASIP HLI buffer */
	struct dev_buffer profile_buf; /* Profile ctl buffer */
#if !IS_ENABLED(CONFIG_CAMERA_PP_VPS_V1_0_0_OBJ)
	uint32_t npe_use_count;
#endif
	/* Reserved params. Total size is 10 */
	uint32_t reserved[10]; /* reserved params */
};

struct vps_execute_params {
	enum vps_graph_direction type;
	int32_t graph_id;
	uint32_t dev_buf_size; /* Number of devBufferPool */
	struct dev_buffer buffers[NUM_EXEC_DEV_BUFFER]; /* Device buffer pool */
	struct vps_dvfs_info dvfs_infos;
	uint32_t priority;
#if IS_ENABLED(CONFIG_CAMERA_PP_VPS_V1_0_0_OBJ)
	/* Reserved params. Total size is 9 */
	uint32_t reserved[9]; /* reserved params */
#else
	uint32_t reserved[10];
#endif
};

struct vps_purge_params {
	int32_t id_size;
	int32_t ids[VPS_JOB_MAX];
};

struct vps_addr {
	union {
		u32 iova;
		u32 memory_id;
	} type;
	u32 size;
};

struct vps_npe_header {
	u32 net_version;
	u32 total_size;
	u32 cnn_type;
	struct vps_addr prev_state;
	struct vps_addr next_state;
	struct vps_addr input[NPE_BUF_MAX];
	struct vps_addr output[NPE_BUF_MAX];
	struct vps_addr temp;
};

struct vps_npe_body {
	struct vps_addr instr;
	struct vps_addr const_buf;
};

struct vps_npe_bin {
	struct vps_npe_header header;
	struct vps_npe_body body;
};

struct vps_buf_info {
	u8	addr_type;    /* vps_addr_type_e */
	u8	mem_attr;     /* vps_mem_attr_e */
	u8	mem_type;     /* vps_mem_type_e */
	u8	is_mandatory; /* is this buf should be allocated in prepare phase? */
	u32	offset;
	u32	reserved;
	struct vps_addr	mem;
};

struct vps_param {
	u32	param_type;  /* type of param */
	u32	param_index; /* index of param list for VPS_PARAM_UPDATE */
	struct vps_buf_info param;
};
#endif

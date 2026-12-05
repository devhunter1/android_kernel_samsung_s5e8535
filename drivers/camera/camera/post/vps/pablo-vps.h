/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung EXYNOS CAMERA PostProcessing VPS driver
 *
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef CAMERAPP_VPS__H_
#define CAMERAPP_VPS__H_

#include <linux/sched.h>
#include <linux/spinlock.h>
#include <linux/types.h>
#include <linux/videodev2.h>
#include <linux/videodev2_exynos_media.h>
#include "videodev2_exynos_camera.h"
#include <linux/dma-buf.h>
#include <linux/version.h>

#include <media/videobuf2-core.h>
#include <media/v4l2-device.h>
#include <media/v4l2-fh.h>
#if IS_ENABLED(CONFIG_VIDEOBUF2_DMA_SG)
#include <media/videobuf2-dma-sg.h>
#endif
#include "pablo-mmio.h"
#include "pablo-kernel-variant.h"

#include "pablo-vps-config.h"
#include "pablo-vps-interface.h"
#include "pablo-hw-api-vps.h"
#include "pablo-vps-graph.h"
#include "pablo-vps-job.h"
#include "pablo-vps-dvfs.h"
#include "pablo-vps-stm.h"

#if PKV_VER_LT(6, 18, 0)
static inline struct v4l2_fh *file_to_v4l2_fh(struct file *filp)
{
	return filp->private_data;
}
#endif

#define fh_to_vps_ctx(__fh) container_of(__fh, struct vps_ctx, fh)
#define call_bufop(q, op, args...)		\
({						\
	int ret = 0;				\
	if (q && q->buf_ops && q->buf_ops->op)	\
		ret = q->buf_ops->op(args);	\
	ret;					\
})

#define VPS_MODULE_NAME		"camerapp-vps"
#define VPS_FW_BIN		"VPS.bin"
#define VPS_CASIP_PM_BIN	"casip_pm.bin"
#define VPS_CASIP_DM_BIN	"casip_dm.bin"
#define VPS_LIB_SDCARD_PATH	NULL
#define VPS_ISRAM_SIZE		0x10000
#define VPS_DSRAM_SIZE		0x10000
#define VPS_SRAM_SIZE		(VPS_ISRAM_SIZE + VPS_DSRAM_SIZE)

#define VCPU_ISRAM_OFFSET	0x00010000
#define VCPU_DSRAM_OFFSET	0x00020000
#define VCPU_SRAM_MBOX_OFFSET	0x0002DC00
#define VCPU_MBOX_OFFSET	0x00001000
#define VCPU_DRAM_MBOX_OFFSET	0x00040000
#define VCPU_FW_TOTAL_SIZE	(VCPU_DRAM_MBOX_OFFSET + MAILBOX_SIZE)
#define VCPU_FW_BIN_AREA	VCPU_DRAM_MBOX_OFFSET

#define VCPU_BOOT_FROM_DRAM_MIN_VER 0x2000000

#if IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON)
#define VPS_TIMEOUT_MSEC	     (30000) /* ms */
#define VPS_LOAD_UNLOAD_TIMEOUT_MSEC (15000)
#define VPS_TIMEOUT		     (msecs_to_jiffies(VPS_TIMEOUT_MSEC))
#define VPS_LOAD_UNLOAD_TIMEOUT	     (msecs_to_jiffies(VPS_LOAD_UNLOAD_TIMEOUT_MSEC))
#else
#define VPS_TIMEOUT_MSEC	     (4000) /* ms */
#define VPS_LOAD_UNLOAD_TIMEOUT_MSEC (500)
#define VPS_TIMEOUT		     (msecs_to_jiffies(VPS_TIMEOUT_MSEC))
#define VPS_LOAD_UNLOAD_TIMEOUT	     (msecs_to_jiffies(VPS_LOAD_UNLOAD_TIMEOUT_MSEC))
#endif

#define VPS_IRQ_MAX 5

/* VPS device driver state */
#define VPS_DEV_LOAD		1
#define VPS_DEV_RUN		2
#define VPS_DEV_SUSPEND		3
#define VPS_DEV_READY		4
#define VPS_DEV_OFF		5

#define check_hw_type(type, val) (type & val)
#define vb_to_vps_vb2_buf(x)	 container_of(x, struct vps_vb2_buf, vb)

/* VPS context state */
#define VPS_CTX_PARAMS	  1
#define VPS_CTX_REQBUFS	  2
#define VPS_CTX_STREAMING 3
#define VPS_CTX_RUN	  4
#define VPS_CTX_ABORT	  5
#define VPS_CTX_CLOSE	  6

#if IS_ENABLED(CONFIG_CAMERA_PP_VPS_V1_0_0_OBJ)
#define VPS_FW_QUEUE_MAX 7
#else
#define VPS_FW_QUEUE_MAX 15
#endif

enum vps_dbg_mode {
	VPS_DBG_DUMP_REG,
	VPS_DBG_DUMP_REG_ONCE,
	VPS_DBG_TIME,
};

/* DMA buffer type used for loading a graph */
enum vps_load_buf_type {
	VPS_LOAD_BUF_NPE_MODEL_INFO,
	VPS_LOAD_BUF_NPE_VMAP,
	VPS_LOAD_BUF_NPE_INST,
	VPS_LOAD_BUF_NPE_CONST,
	VPS_LOAD_BUF_CASIP_HLI,
	VPS_LOAD_BUF_PROFILE,
	VPS_LOAD_BUF_MAX,
};

static const char *const load_buf_type_str[] = { "NPE_MODEL_INFO", "NPE_VMAP",	"NPE_INST",
						 "NPE_CONST",	   "CASIP_HLI", "PROFILE" };

struct vps_time_dbg {
	ktime_t		shot_time;
	u64		shot_time_stamp;
	ktime_t		hw_time;
	u64		hw_time_stamp;
};

static const struct vps_graph_fmt graph_fmt[] = {
	{
		.name = "GREY",
		.pixelformat = V4L2_PIX_FMT_GREY,
		.bitperpixel = { 8 },
		.num_planes = 1,
	},
};

struct vps_vb2_buf {
	struct vb2_v4l2_buffer vb;
	unsigned int msgid;
	struct vps_dma_buf *vps_dbuf_exec_param;
	struct vps_dma_buf *vps_dbuf_exec;
	u32 num_exec_params;
	unsigned int graph_id;
};

/*
 * vps_ctx - the abstration for vps open context
 * @vps_dev:		the VPS device this context applies to
 * @fh:			v4l2 file handle
 * @flags:		context state flags
 * @graph_param:	model information from user
 */
struct vps_ctx {
	struct vps_dev *vps_dev;
	struct vb2_queue *vbq;
	struct vps_graphmgr graphmgr;
	int buf_count; /* reqbufs count */
	struct vps_time_dbg time_dbg;
	unsigned long flags;
	unsigned int clock_level;
	unsigned int clock_mode;
	struct pb_set *pb_payload;
	wait_queue_head_t wait;
	struct v4l2_fh fh;
};

struct pablo_vps_sys_ops {
	unsigned long (*copy_from_user)(void *dst, const void *src, unsigned long size);
};

struct vps_interface_ops {
	int (*probe)(struct vps_dev *vps);
	int (*open)(struct vps_dev *vps, struct vps_ctx *ctx);
	int (*close)(struct vps_dev *vps, struct vps_ctx *ctx);
	int (*remove)(struct vps_dev *vps);
	int (*send_cmd)(struct vps_dev *vps, struct message *msg, struct command *cmd);
	int (*send_process)(struct vps_dev *vps, struct vps_job *job,
			    struct vps_msgid_info *msgid_info);
	int (*resend_cmd)(struct vps_ctx *ctx);
};
extern const struct vps_interface_ops vps_interface_ops;

struct vps_dev {
	struct device *dev;
	struct vps_interface *interface;
	struct v4l2_device v4l2_dev;
	struct video_device *vfd;
	atomic_t refcount;
	struct clk *vps_clk;
	struct clk *npe_clk;
	void __iomem *regs_base[MBOX_MAX];
	struct resource *regs_rsc;
	wait_queue_head_t wait;
	wait_queue_head_t ctrls_wait;
	unsigned long state;
	struct mutex lock;
	int ctrls_ret;
	struct timer_list timer;
	int irq_num;
	unsigned int irq[VPS_IRQ_MAX];
	u32 version;
	bool fw_cold_boot;
	struct vps_dvfs_ctrl dvfs_ctrl;
	const struct vps_interface_ops *interface_ops;
	struct pablo_vps_sys_ops *sys_ops;
	struct vps_mem *vps_mem;
	struct pmio_config pmio_config;
	struct pablo_mmio *pmio;
	struct pmio_field *pmio_fields;
	struct vps_hw *vps_hw;
	struct vps_jobmgr jobmgr;
	struct vps_stm_ops *stm_ops;
};

void vps_buffer_done(struct vps_ctx *ctx, u32 index, u32 state);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
#define KUNIT_EXPORT_SYMBOL(x) EXPORT_SYMBOL_GPL(x)
struct pkt_vps_ops {
	int (*v4l2_querycap)(struct file *file, void *fh, struct v4l2_capability *cap);
	int (*v4l2_g_fmt_mplane)(struct file *file, void *fh, struct v4l2_format *f);
	int (*v4l2_try_fmt_mplane)(struct file *file, void *fh, struct v4l2_format *f);
	int (*v4l2_s_fmt_mplane)(struct file *file, void *fh, struct v4l2_format *f);
	int (*v4l2_reqbufs)(struct file *file, void *fh, struct v4l2_requestbuffers *reqbufs);
	int (*v4l2_querybuf)(struct file *file, void *fh, struct v4l2_buffer *buf);
	int (*vb2_qbuf)(struct vb2_queue *q, struct v4l2_buffer *b);
	int (*v4l2_qbuf)(struct file *file, void *fh, struct v4l2_buffer *buf);
	int (*v4l2_dqbuf)(struct file *file, void *fh, struct v4l2_buffer *buf);
	int (*v4l2_streamon)(struct file *file, void *fh, enum v4l2_buf_type type);
	int (*v4l2_streamoff)(struct file *file, void *fh, enum v4l2_buf_type type);
	int (*v4l2_s_ext_ctrls)(struct file *file, void *priv, struct v4l2_ext_controls *ctrls);
	struct v4l2_m2m_dev *(*v4l2_m2m_init)(void);
	void (*v4l2_m2m_release)(struct v4l2_m2m_dev *m2m_dev);
	int (*vb2_queue_setup)(struct vb2_queue *vq, unsigned int *num_buffers,
			       unsigned int *num_planes, unsigned int sizes[],
			       struct device *alloc_devs[]);
	int (*vb2_buf_prepare)(struct vb2_buffer *vb);
	void (*vb2_buf_finish)(struct vb2_buffer *vb);
	void (*vb2_buf_queue)(struct vb2_buffer *vb);
	void (*vb2_lock)(struct vb2_queue *vq);
	void (*vb2_unlock)(struct vb2_queue *vq);
	int (*vb2_start_streaming)(struct vb2_queue *vq, unsigned int count);
	void (*vb2_stop_streaming)(struct vb2_queue *vq);
	int (*power_down_cmd)(void);
	void (*set_global_ctx)(struct vps_ctx *ctx);
	struct vps_ctx *(*get_global_ctx)(void);
	const struct vps_graph_fmt *(*find_format)(u32 pixfmt);
	int (*ctx_stop_req)(struct vps_ctx *ctx);
	int (*pmio_init)(struct vps_dev *vps);
	void (*pmio_deinit)(struct vps_dev *vps);
	int (*clk_enable)(struct vps_dev *vps);
	void (*clk_disable)(struct vps_dev *vps);
	int (*power)(struct vps_dev *vps, bool on);
	void (*dma_buf_unmap_all)(struct vps_ctx *ctx);
	void (*set_params)(struct vps_param *vps_param, u32 index, u32 type, u32 size, u32 dva);
	void (*print_param)(struct vps_param *param, int size);
	int (*map_npe_body)(struct vps_ctx *ctx, struct vps_dma_buf *dbuf,
			    struct vps_npe_body *body);
	pkv_iommu_fault_handler_t sysmmu_fault_handler;
	void (*shutdown)(struct platform_device *pdev);
	int (*suspend)(struct device *dev);
	int (*resume)(struct device *dev);
	int (*runtime_resume)(struct device *dev);
	int (*runtime_suspend)(struct device *dev);
	void (*cancel_job_work)(struct work_struct *work);
	int (*clk_get)(struct vps_dev *vps);
	int (*platform_get_irq)(struct platform_device *pdev, struct vps_dev *vps);
	void (*watchdog)(struct timer_list *timer);
	struct vps_ctx *(*ctx_open)(struct file *file, struct vps_dev *vps);
	void (*ctx_close)(struct file *file, struct vps_ctx *ctx);
	int (*register_device)(struct vps_dev *vps);
	void (*unregister_device)(struct vps_dev *vps);
};

struct pkt_vps_interface_ops {
	int (*send_cmd)(struct vps_dev *vps, struct message *msg, struct command *cmd);
	int (*send_process)(struct vps_dev *vps, struct vps_job *job,
			    struct vps_msgid_info *msgid_info);
	int (*resend_cmd)(struct vps_ctx *ctx);
	void (*send_intr)(struct vps_interface *interface);
	irqreturn_t (*response_isr)(int irq, void *data);
	irqreturn_t (*report_isr)(int irq, void *data);
	int (*cmd_done)(struct vps_dev *vps, int mid, enum err_cmnd_response err);
	int (*get_result)(struct vps_dev *vps, int *ret_mid);
	void (*get_report)(struct work_struct *data);
	void (*print_info)(struct vps_dev *vps);
	int (*response_avail)(struct vps_dev *vps);
	int (*interface_probe)(struct vps_dev *vps);
	void (*set_mbox_addr)(struct vps_interface *interface, ulong addr);
	void (*set_mbox_hdr)(struct vps_interface *interface, u32 pm_dva, u32 pm_size, u32 dm_dva,
			     u32 dm_size);
	void (*set_mbox_dva)(struct vps_interface *interface, u32 mbox_dva, u32 dva_size);
	int (*interface_open)(struct vps_dev *vps, struct vps_ctx *ctx);
	int (*interface_close)(struct vps_dev *vps, struct vps_ctx *ctx);
	int (*interface_remove)(struct vps_dev *vps);
};

struct pkt_vps_ops *pablo_kunit_get_vps(void);
struct pkt_vps_interface_ops *pablo_kunit_get_vps_interface(void);
#else
#define KUNIT_EXPORT_SYMBOL(x)
#endif

#endif /* CAMERAPP_VPS__H_ */

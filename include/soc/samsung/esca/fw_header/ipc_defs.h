#ifndef _IPC_DEFS_H_
#define _IPC_DEFS_H_

#include "framework_v3.h"

#ifdef CONFIG_ESCA_FW
typedef struct list_head ESCA_LIST_HEAD;
#else
#define MY_RQLOCK_IDX		1
typedef struct ipc_resp_queue FW_IPC_RQ;
typedef struct ipc_resp FW_IPC_RESP;
typedef struct ipc_channel FW_IPC_CH;
typedef struct ipc_hw FW_IPC_HW;
typedef struct ipc_domain FW_IPC_DOMAIN;
typedef struct ipc FW_IPC_INFO;
typedef struct esca_list_head ESCA_LIST_HEAD;
#endif

struct ipc_resp_queue {
	ESCA_LIST_HEAD head;
	u32 num_entries;
	u32 max_entries;
	struct mplock lock;
	bool wait_type;
};

struct ipc_resp {
	ESCA_LIST_HEAD rq_entry;
	ESCA_LIST_HEAD list_entry;
	u32 data[4];
	u32 t_start;
	u32 t_end;
	u32 slave_responded;
	u32 master_received;
};

struct ipc_vch_info {
	u8 num_chs;
#ifdef CONFIG_ESCA_FW
	u8 *dest;
#else
	u32 dest;
#endif
};

struct ipc_channel {
	u8 dest;
	u8 flag;
#ifdef CONFIG_ESCA_FW
	struct ipc_resp_queue *queue;
	struct ipc_vch_info *vchs;
#else
	u32 queue;
	u32 vchs;
#endif
	u8 pend_req_cnt;
};

struct ipc_dbg {
	u8 ch_num;
	u32 req_time;
	u32 ack_time;
	u32 rx_data[2];
	u32 tx_data[2];
};

struct ipc_hw {
	u8 polarity;
	u8 max_irqs;
	u32 base_addr;
	u16 offset_intgr[2];
	u16 offset_intcr[2];
	u16 offset_intmr[2];
	u16 offset_intsr[2];
	u16 offset_intmsr[2];
	u16 offset_issr[2];
};

struct ipc_domain {
	u8 num_channels;
#ifdef CONFIG_ESCA_FW
	struct ipc_channel *channels;
#else
	u32 channels;
#endif
	struct ipc_hw hw;
	struct ipc_dbg dbg;
	u8 irq_num;
	bool is_master;
	u8 payload_size;
};

struct ipc {
#ifdef CONFIG_ESCA_FW
	struct ipc_domain *domains;
#else
	u32 domains;
#endif
	u8 num_domains;
	u32 (*get_slave_base_addr)(u32 domain_id);
};

enum e_channel_property {
	eIPCF_RESPONLY,
	eIPCF_ASYNC,
	eIPCF_IRQ,
	eIPCF_DYNRESP,
	eIPCF_VIRT,
};

#define IPCF_RESPONLY	(1 << eIPCF_RESPONLY)
#define IPCF_ASYNC	(1 << eIPCF_ASYNC)
#define IPCF_IRQ	(1 << eIPCF_IRQ)
#define IPCF_DYNRESP	(1 << eIPCF_DYNRESP)
#define IPCF_VIRT	(1 << eIPCF_VIRT)

/* Channel Property Presets */
#define IPC_OTHERS_CH  (IPCF_IRQ)
#define IPC_IRQSYNC_CH  (IPCF_IRQ | IPCF_DYNRESP)
#define IPC_VIRTUAL_CH  (IPCF_DYNRESP | IPCF_VIRT)
#define IPC_ASYNC_CH  (IPCF_ASYNC | IPCF_IRQ | IPCF_DYNRESP)
#define IPC_RESPONLY_CH  (IPCF_RESPONLY | IPC_ASYNC_CH)

#define VCH_ID			(0)
#define VCH_ID_SHIFT		(16)
#define VCH_ID_MASK		(0x1f)

#define IRQ_RESPONDED		(0x2AFE2AFE)
#define SLAVE_RESPONDED		(0xE2CAE2CA)
#define MASTER_RECEIVED		(0xA9A9A9A9)

#endif		/* _IPC_DEFS_H_ */

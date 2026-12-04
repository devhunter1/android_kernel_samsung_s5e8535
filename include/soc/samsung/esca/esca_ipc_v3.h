#ifndef __ESCA_IPC_H_
#define __ESCA_IPC_H_

#include <asm/barrier.h>
#include <soc/samsung/esca.h>
#include "fw_header/ipc_defs.h"

struct esca_ipc_resp {
	struct list_head entry;
	struct completion wait;
	unsigned int ch_id;
	u64 k_tx_start;
	u64 k_tx_end;
	u64 k_rx_start;
	u64 k_rx_end;
	u64 k_wait_start;
	u64 k_wait_end;
	u64 k_complete;
	/* fw info */
	volatile FW_IPC_RESP *fw_info;
};

struct esca_ipc_ch {
	u8 prop;
	spinlock_t lock;
	struct list_head wait_list;
	void (*ipc_callback) (unsigned int *cmd, unsigned int size);
	/* fw info */
	FW_IPC_CH *fw_info;
	/* for deferred IPC */
	bool is_master;
	unsigned int slave_ch_id;
	FW_IPC_RESP *resps;
	FW_IPC_RESP **p_resps;
};

struct esca_ipc_hw {
	u32 irq;
	u8 payload_size;
	void __iomem *base;
	spinlock_t lock;
	/* fw info */
	FW_IPC_HW fw_info;
};

struct esca_ipc_info {
	struct esca_ipc_hw hw;
	struct esca_ipc_ch *ch;
	unsigned int num_ch;
	unsigned int timeout;
	/* fw info */
	FW_IPC_DOMAIN *fw_info;
};

#define ESCA_IRQ_TIMEOUT		(15000000)
#define IPC_TIMEOUT			(75000000)

#define ESCA_IPC_PROTOCOL_OWN			(31)
#define ESCA_IPC_PROTOCOL_RSP			(30)
#define ESCA_IPC_PROTOCOL_INDIRECTION		(29)
#define ESCA_IPC_PROTOCOL_STOP_WDT		(27)
#define ESCA_IPC_PROTOCOL_ID			(26)
#define ESCA_IPC_PROTOCOL_IDX			(0x7 << ESCA_IPC_PROTOCOL_ID)
#define ESCA_IPC_PROTOCOL_TEST			(23)
#define ESCA_IPC_PROTOCOL_STOP			(22)
#define ESCA_IPC_PROTOCOL_SEQ_NUM		(16)
#define ESCA_IPC_TASK_PROF_START		(24)
#define ESCA_IPC_TASK_PROF_END			(25)
#define ESCA_TASK_PROF_IPI			(1 << 26)

#if IS_ENABLED(CONFIG_EXYNOS_ESCA)
extern int esca_ipc_init(struct platform_device *pdev);
#else
static inline int esca_ipc_init(struct platform_device *pdev)
{
	return -1;
}
#endif

#define ESCA_IPC_DOMID__AP		0		//TODO

#define GET_ESCA_LAYER_BY_CH(ch)	(ch & ESCA_IPC_LAYER_MASK) ? \
					get_exynos_esca(ESCA_MBOX__APP) : \
					get_exynos_esca(ESCA_MBOX__PHY);

#define UNTIL_EQUAL(arg0, arg1, flag)                  \
	do {                                                   \
		u64 timeout = sched_clock() + IPC_TIMEOUT;      \
		bool t_flag = true;                             \
		do {                                            \
			if ((arg0) == (arg1)) {                 \
				t_flag = false;                 \
				break;                          \
			} else {                                \
				cpu_relax();                    \
			}                                       \
		} while (timeout >= sched_clock());             \
		if (t_flag) {                                   \
			pr_err("%s %d Timeout error!\n",        \
					__func__, __LINE__);    \
		}                                               \
		(flag) = t_flag;                                \
	} while(0)

static inline void rq_lock_acquire(volatile FW_IPC_RQ *rq)
{
	u8 my_lock_idx = MY_RQLOCK_IDX;
	u8 your_lock_idx = !my_lock_idx;

	writel(1, &rq->lock.flags[my_lock_idx]);
	dsb(sy); isb();
	writel(your_lock_idx, &rq->lock.turn);

retry:
	udelay(1);
	if (rq->lock.flags[your_lock_idx] && rq->lock.turn == your_lock_idx)
		goto retry;
}

static inline void rq_lock_release(volatile FW_IPC_RQ *rq)
{
	dsb(sy); isb();
	writel(0, &rq->lock.flags[MY_RQLOCK_IDX]);
}

extern u32 get_esca_mbox_phy(void);
extern u32 get_esca_mbox_app(void);

#endif		/* __ESCA_IPC_H_ */

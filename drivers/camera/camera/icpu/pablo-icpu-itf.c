// SPDX-License-Identifier: GPL
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2021 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/completion.h>
#include <linux/sched/clock.h>

#include "pablo-icpu.h"
#include "pablo-icpu-itf.h"
#include "pablo-icpu-core.h"
#include "pablo-icpu-msg-queue.h"
#include "pablo-icpu-debug.h"
#include "mbox/pablo-icpu-mbox.h"
#include "pablo-dvfs.h"
#include "pablo-mem.h"

static struct icpu_logger _log = {
	.level = LOGLEVEL_INFO,
	.prefix = "[ICPU-ITF]",
};

struct icpu_logger *get_icpu_itf_log(void);
struct icpu_logger *get_icpu_itf_log(void)
{
	return &_log;
}

enum itf_state {
	ITF_STATE_INIT,
	ITF_STATE_WAIT_FW_READY,
	ITF_STATE_RUNNING,
	ITF_STATE_CLOSING,
	ITF_STATE_MAX,
};

struct icpu_itf;
struct itf_fsm {
	void (*pre)(struct icpu_itf *itf);
	void (*action)(struct icpu_itf *itf);
	void (*post)(struct icpu_itf *itf, enum itf_state);
};
#define FSM_PRE(x) (x.pre ? x.pre(_icpu_itf) : 0)
#define FSM_ACTION(x) (x.action ? x.action(_icpu_itf) : 0)
#define FSM_POST(x, s) (x.post ? x.post(_icpu_itf, s) : 0)

#define TIMEOUT_MSG (HZ / 4)

struct ihc_msg_handler {
	void *cookie;
	icpu_itf_ihc_msg_handler_t cb;
};

struct ihc_err_handler {
	void *cookie;
	icpu_itf_ihc_err_handler_t cb;
};

static struct preboot_msg_ctrl {
	struct icpu_itf_msg preboot_msgs[PREBOOT_MESSAGE_MAX_COUNT];
	struct icpu_msg_queue preboot_queue;
} *_preboot_msg_ctrl;

static struct icpu_itf {
	struct pablo_icpu_itf_api ops;
	struct icpu_mbox_client cl;
	struct pablo_icpu_mbox_chan *tx;
	struct pablo_icpu_mbox_chan **rx;

	enum itf_state state;
	struct itf_fsm fsm[ITF_STATE_MAX];
	struct completion boot_done;

	struct work_struct msg_work;
	struct work_struct reboot_work;
	int cpu;
	bool secure_mode;

	struct icpu_itf_msg msgs[MESSAGE_MAX_COUNT];

	struct icpu_msg_queue free_queue;
	struct icpu_msg_queue pending_queue;
	struct icpu_msg_queue response_queue;

	struct ihc_msg_handler ihc_msg_handler;
	struct ihc_err_handler ihc_err_handler;

	wait_queue_head_t wait_power_down;
	refcount_t state_power_down;
} *_icpu_itf;

static DEFINE_MUTEX(icpu_itf_mutex);

static void __fsm_wait_fw_ready_action(struct icpu_itf *itf)
{
	init_completion(&itf->boot_done);
}

static void __fsm_wait_fw_ready_post(struct icpu_itf *itf, enum itf_state s)
{
	switch (s) {
	case ITF_STATE_RUNNING:
		ICPU_INFO("Firmware ready");
		complete(&itf->boot_done);
		break;
	case ITF_STATE_INIT:
		ICPU_ERR("Core boot fail");
		break;
	case ITF_STATE_CLOSING:
		ICPU_ERR("Firmware boot fail");
		pablo_icpu_print_debug_reg();
		break;
	default:
		ICPU_ERR("Wrong next state: %d", s);
		break;
	}
}

static void __send_powerdown_msg_callback(void *sender, void *cookie, u32 *data)
{
	refcount_set(&_icpu_itf->state_power_down, 1);
	wake_up(&_icpu_itf->wait_power_down);
}

static int __send_powerdown_msg(void)
{
	int ret;
	int retry = 50;
	enum icpu_msg_priority prio = ICPU_MSG_PRIO_HIGH;
	u32 data[2] = {
		TO_CMD(PABLO_HIC_POWER_DOWN),
		0,
	};
	long remaining_jiffies;

	refcount_set(&_icpu_itf->state_power_down, 0);

	do {
		ret = _icpu_itf->ops.send_message(NULL, NULL, __send_powerdown_msg_callback, prio, 1, data);
		if (ret == 0) {
			break;
		} else if (ret == -EBUSY && retry) {
			usleep_range(5000, 5100);
			retry--;
		} else {
			ICPU_INFO("Fail to send power down msg, ret(%d), retry(%d)", ret, retry);
			break;
		}
	} while (retry);

	if (IS_ENABLED(CONFIG_ICPU_POWER_DOWN_CB)) {
		remaining_jiffies = wait_event_timeout(_icpu_itf->wait_power_down,
			refcount_read(&_icpu_itf->state_power_down), TIMEOUT_MSG);
		if (remaining_jiffies <= 0) {
			ICPU_WARN("Wait power down msg timeout");
		} else {
			ICPU_DEBUG("Wait power down msg done: %u ms",
				jiffies_delta_to_msecs(TIMEOUT_MSG - remaining_jiffies));
		}
	}

	return ret;
}

static void __fsm_running_post(struct icpu_itf *itf, enum itf_state s)
{
	switch (s) {
	case ITF_STATE_CLOSING:
		__send_powerdown_msg();
		break;
	default:
		break;
	}
}

static bool __check_current_state(enum itf_state s)
{
	if (!_icpu_itf)
		return false;

	return _icpu_itf->state == s ? true : false;
}

static void __transit_state(enum itf_state new_state)
{
	enum itf_state cur_state;

	if (!_icpu_itf)
		return;

	cur_state = _icpu_itf->state;

	FSM_POST(_icpu_itf->fsm[cur_state], new_state);

	FSM_PRE(_icpu_itf->fsm[new_state]);

	_icpu_itf->state = new_state;

	FSM_ACTION(_icpu_itf->fsm[new_state]);
}

static DEFINE_MUTEX(msg_mutex);
/* spinlock use for ISR */
static struct workqueue_struct *msg_wq;

static inline void __queue_pending_msg_work(struct icpu_itf *itf)
{

	if (!__check_current_state(ITF_STATE_RUNNING))
		return;

	if (!work_pending(&itf->msg_work))
		queue_work_on(itf->cpu, msg_wq, &itf->msg_work);
}

static inline void __init_msg(struct icpu_itf_msg *msg)
{
	msg->cb_ctx.sender = NULL;
	msg->cb_ctx.cookie = NULL;
	msg->cb_ctx.callback = NULL;
	msg->cmd.key = 0;
	msg->prio = 0;
	memset(msg->data, 0, sizeof(msg->data));
	msg->len = 0;
}

static void __print_preboot_queue(void)
{
	if (_preboot_msg_ctrl == NULL)
		return;

	ICPU_INFO("List of preboot message:");
	QUEUE_DUMP(&_preboot_msg_ctrl->preboot_queue, 0);
}

static void __print_all_queues(struct icpu_itf *itf, int num_pending, int num_response)
{
	ICPU_INFO("Max num of message=%d", MESSAGE_MAX_COUNT);
	ICPU_INFO("Num of free_msg=%d, pending_msg=%d, response_msg=%d",
		QUEUE_LEN(&itf->free_queue), QUEUE_LEN(&itf->pending_queue),
		QUEUE_LEN(&itf->response_queue));

	ICPU_INFO("List of pending message:");
	QUEUE_DUMP(&itf->pending_queue, num_pending);

	ICPU_INFO("List of response message:");
	QUEUE_DUMP(&itf->response_queue, num_response);

	__print_preboot_queue();
}

static inline struct icpu_itf_msg *__get_free_msg_lock(struct icpu_itf *itf)
{
	struct icpu_itf_msg *msg = QUEUE_GET_MSG(&itf->free_queue);
	struct ihc_err_handler *handler = &itf->ihc_err_handler;

	if (msg)
		return msg;

	ICPU_ERR("fail to acquire msg");

	if (QUEUE_FULL(&itf->response_queue, MESSAGE_MAX_COUNT)) {
		if (handler->cb)
			handler->cb(handler->cookie, "ICPU/CRTA NO RESPONSE");
	}

	__print_all_queues(itf, 1, 0);

	return NULL;
}

static inline void __set_free_msg_lock(struct icpu_itf *itf, struct icpu_itf_msg *msg)
{
	unsigned long _lock_flags;
	struct icpu_msg_queue *q = &itf->free_queue;

	if (!msg) {
		ICPU_ERR("Invalid msg, msg(%p)", msg);
		return;
	}

	spin_lock_irqsave(&q->lock, _lock_flags);

	/* msg->len should be 0 if msg is already in free queue */
	if (msg->len) {
		__init_msg(msg);
		q->set_msg(q, msg);
	}

	spin_unlock_irqrestore(&q->lock, _lock_flags);
}

static inline struct icpu_itf_msg *__get_pending_msg_prio_lock(struct icpu_itf *itf)
{
	return QUEUE_GET_MSG(&itf->pending_queue);
}

static inline void __set_pending_msg_prio_lock(struct icpu_itf *itf, struct icpu_itf_msg *msg)
{
	msg->time = local_clock();
	QUEUE_SET_MSG(&itf->pending_queue, msg);
	__queue_pending_msg_work(itf);
}

static inline struct icpu_itf_msg *__get_response_msg_match_lock(struct icpu_itf *itf,
								 union icpu_itf_msg_cmd cmd)
{
	return QUEUE_GET_MSG_KEY(&itf->response_queue, cmd.key);
}

static inline void __set_response_msg_lock(struct icpu_itf *itf, struct icpu_itf_msg *msg)
{
	QUEUE_SET_MSG(&itf->response_queue, msg);
}

static inline void __del_response_msg_match_lock(struct icpu_itf *itf, union icpu_itf_msg_cmd cmd)
{
	struct icpu_itf_msg *tmp_msg = QUEUE_GET_MSG_KEY(&itf->response_queue, cmd.key);

	if (!tmp_msg)
		ICPU_ERR("Could not find msg, key[%08x %08x]", cmd.data[0], cmd.data[1]);
}

static inline struct icpu_itf_msg *__get_preboot_msg_lock(struct preboot_msg_ctrl *pre_mctrl)
{
	return QUEUE_GET_MSG(&pre_mctrl->preboot_queue);
}

static inline int __set_preboot_msg_lock(struct preboot_msg_ctrl *pb_msg_ctrl, struct icpu_itf_msg *msg)
{
	int i;
	unsigned long _lock_flags;
	struct icpu_itf_msg *preboot_msg;
	struct icpu_msg_queue *q;
	u32 index;

	if (pb_msg_ctrl == NULL) {
		ICPU_ERR("pb_msg_ctrl is null");
		return -EINVAL;
	}

	q = &pb_msg_ctrl->preboot_queue;
	index = QUEUE_LEN(q);

	if (index == PREBOOT_MESSAGE_MAX_COUNT) {
		ICPU_INFO("preboot_queue is full");
		return -EAGAIN;
	}

	spin_lock_irqsave(&q->lock, _lock_flags);

	preboot_msg = &pb_msg_ctrl->preboot_msgs[index];
	if (preboot_msg->len)
		__init_msg(preboot_msg);

	for (i = 0; i < msg->len; i++)
		preboot_msg->data[i] = msg->data[i];

	preboot_msg->cmd.data[0] = msg->data[0];
	preboot_msg->cmd.data[1] = msg->data[1];
	preboot_msg->len = msg->len;
	preboot_msg->cb_ctx = msg->cb_ctx;
	preboot_msg->prio = msg->prio;

	q->set_msg(q, preboot_msg);
	spin_unlock_irqrestore(&q->lock, _lock_flags);

	return 0;
}

/* Return 1 when message add to pending queue otherwise return 0 */
static inline int __check_pending_msg_and_set(struct icpu_itf *itf, struct icpu_itf_msg *msg)
{
	int ret;

	ret = QUEUE_SET_MSG_IF_NOT_EMPTY(&itf->pending_queue, msg);
	if (ret)
		__queue_pending_msg_work(itf);

	return ret;
}

static void __print_str_with_u32_array(char *str, u32 *data, u32 len)
{
	int i;

	ICPU_ERR("%s: ", str);

	for (i = 0; i < len; i++)
		pr_cont("0x%x, ", data[i]);
}

static inline bool __is_response_msg(u32 cmd)
{
	return GET_TYPE(cmd) == MSG_TYPE_RSP;
}

static void __ihc_error_handler(char *str, u32 *rx_data, u32 len)
{
	__print_str_with_u32_array(str, rx_data, len);

	if (_icpu_itf->ihc_err_handler.cb)
		_icpu_itf->ihc_err_handler.cb(_icpu_itf->ihc_err_handler.cookie, str);
}

static int __send_message(struct icpu_itf *itf, struct icpu_itf_msg *msg)
{
	int ret;
	struct pablo_icpu_mbox_chan *chan = itf->tx;


	if (!chan || !chan->mbox->ops->send_data)
		return -EINVAL;

	msg->time = local_clock();
	ret = chan->mbox->ops->send_data(chan, msg->data, msg->len);

	return ret;
}

static void __send_timestamp_msg(void)
{
	int ret;
	u32 data[3] = { TO_CMD(PABLO_HIC_SET_TIMESTAMP), 0, 0, };
	u64 ts_usec = sched_clock() / NSEC_PER_USEC;

	data[1] = ts_usec >> 32;
	data[2] = ts_usec & 0xFFFFFFFF;

	ICPU_DEBUG("time stamp: 0x%llx (0x%x, 0x%x)", ts_usec, data[1], data[2]);

	ret = _icpu_itf->ops.send_message(NULL, NULL, NULL, ICPU_MSG_PRIO_HIGH, 3, data);
	if (ret)
		ICPU_INFO("Fail to send timestamp down msg, ret(%d)", ret);
}

static void __send_icpu_clock_msg(u32 clock)
{
	int ret;
	u32 data[3] = {
		TO_CMD(PABLO_HIC_SET_ICPUCLK),
		0,
		0,
	};

	mutex_lock(&icpu_itf_mutex);

	data[1] = clock;

	ICPU_DEBUG("icpu clock: %dMHz (0x%x, 0x%x)", clock, data[1], data[2]);

	ret = _icpu_itf->ops.send_message(NULL, NULL, NULL, ICPU_MSG_PRIO_HIGH, 3, data);
	if (ret)
		ICPU_INFO("Fail to send timestamp down msg, ret(%d)", ret);

	mutex_unlock(&icpu_itf_mutex);
}

static void __send_preboot_msg(void)
{
	int ret;
	struct icpu_itf_msg *msg;

	if (_preboot_msg_ctrl == NULL)
		return;

	msg = __get_preboot_msg_lock(_preboot_msg_ctrl);
	while (msg) {
		if (msg->cb_ctx.callback)
			__set_response_msg_lock(_icpu_itf, msg);

		ICPU_INFO("data(0x%x, 0x%x)\n", msg->data[0], msg->data[1]);
		ret = __send_message(_icpu_itf, msg);
		if (ret) {
			ICPU_ERR("Fail to send message, ret(%d)", ret);
			if (msg->cb_ctx.callback) {
				pablo_icpu_print_debug_reg();
				msg->cb_ctx.callback(msg->cb_ctx.sender, msg->cb_ctx.cookie, msg->data);
				__del_response_msg_match_lock(_icpu_itf, msg->cmd);
			}
		}
		msg = __get_preboot_msg_lock(_preboot_msg_ctrl);
	}
}

static void __reboot_work_func(struct work_struct *w)
{
	struct icpu_itf *itf =
		container_of(w, struct icpu_itf, reboot_work);

	ICPU_INFO("Start");

	pablo_icpu_reboot(itf->secure_mode);

	ICPU_INFO("Finish");
}

static void __handle_icpu_fw_msg(u32 *rx_data, u32 len)
{
	u32 cmd = GET_CMD(rx_data[0]);
	u32 core_id = 0;
	u8 err;

	if (cmd == PABLO_IHC_READY) {
		err = GET_ERR(rx_data[0]);

		if (err) {
			ICPU_ERR("PABLO_IHC_READY msg with error(%d)", err);
			queue_work_on(_icpu_itf->cpu, msg_wq, &_icpu_itf->reboot_work);
			return;
		}

		if (len > 1)
			core_id = rx_data[1];

		if (pablo_icpu_boot_done(core_id)) {
			__transit_state(ITF_STATE_RUNNING);
			__send_preboot_msg();
			__send_timestamp_msg();
		}
	} else if (cmd == PABLO_IHC_ERROR) {
		__ihc_error_handler("ICPU/CRTA ASSERT", rx_data, len);
	} else {
		pablo_icpu_handle_msg(rx_data, len);
	}
}

static void __handle_ihc_msg(u32 *rx_data, u32 len)
{
	if (CHECK_ICPU_FW_CMD(rx_data[0]) == true)
		__handle_icpu_fw_msg(rx_data, len);
	else if (_icpu_itf->ihc_msg_handler.cb)
		_icpu_itf->ihc_msg_handler.cb(_icpu_itf->ihc_msg_handler.cookie, rx_data);
	else
		__print_str_with_u32_array("No IHC msg handler", rx_data, len);
}

static struct callback_ctx __get_response_callback_ctx(u32 *rx_data, u32 len)
{
	struct callback_ctx cb_ctx = { 0, };
	struct icpu_itf_msg *msg;
	union icpu_itf_msg_cmd cmd;

	cmd.data[0] = CLR_TYPE_ERR(rx_data[0]);
	cmd.data[1] = rx_data[1];

	msg = __get_response_msg_match_lock(_icpu_itf, cmd);
	if (!msg) {
		__print_str_with_u32_array("Could not find msg for response", rx_data, len);
		/* TODO: dump queue history */
		return cb_ctx;
	}

	cb_ctx = msg->cb_ctx;
	__set_free_msg_lock(_icpu_itf, msg);

	return cb_ctx;
}

static void __rx_callback(struct icpu_mbox_client *cl, u32 *rx_data, u32 len)
{
	struct callback_ctx cb_ctx;

	if (!cl || !rx_data)
		return;

	ICPU_DEBUG("rx_data= 0x%x 0x%x 0x%x 0x%x", rx_data[0], rx_data[1], rx_data[2], rx_data[3]);

	if (__is_response_msg(rx_data[0])) {
		cb_ctx = __get_response_callback_ctx(rx_data, len);

		if (cb_ctx.callback)
			cb_ctx.callback(cb_ctx.sender, cb_ctx.cookie, rx_data);
	} else {
		__handle_ihc_msg(rx_data, len);
	}
}

static void __tx_done(struct icpu_mbox_client *cl, void *msg, int len)
{
	if (QUEUE_LEN(&_icpu_itf->pending_queue))
		__queue_pending_msg_work(_icpu_itf);
}

static void __send_message_err_handler(struct icpu_itf *itf, struct icpu_itf_msg *msg)
{
	MSG_DUMP(msg);

	if (msg->cb_ctx.callback) {
		pablo_icpu_print_debug_reg();
		msg->cb_ctx.callback(msg->cb_ctx.sender, msg->cb_ctx.cookie, msg->data);
		__del_response_msg_match_lock(itf, msg->cmd);
	}
	__set_free_msg_lock(itf, msg);
}

static void __pending_msg_work_func(struct work_struct *w)
{
	int ret;
	struct icpu_itf *itf =
		container_of(w, struct icpu_itf, msg_work);
	struct icpu_itf_msg *msg;

	/* list del pending queue */
	mutex_lock(&msg_mutex);
	msg = __get_pending_msg_prio_lock(itf);
	while (msg) {
		if (msg->cb_ctx.callback)
			__set_response_msg_lock(itf, msg);

		ret = __send_message(itf, msg);
		if (ret) {
			ICPU_ERR("Fail to send message, ret(%d)", ret);
			__send_message_err_handler(itf, msg);
		} else if (!msg->cb_ctx.callback) {
			__set_free_msg_lock(itf, msg);
		}
		mutex_unlock(&msg_mutex);
		mutex_lock(&msg_mutex);
		msg = __get_pending_msg_prio_lock(itf);
	}
	mutex_unlock(&msg_mutex);
}

static int __init_msg_queue(struct icpu_itf *itf)
{
	int ret;
	int i;

	ret = QUEUE_INIT(&itf->free_queue);
	if (ret)
		return ret;

	ret = PRIORITY_QUEUE_INIT(&itf->pending_queue, ICPU_MSG_PRIO_MAX);
	if (ret)
		return ret;

	ret = QUEUE_INIT(&itf->response_queue);
	if (ret)
		return ret;

	for (i = 0; i < MESSAGE_MAX_COUNT; i++) {
		__init_msg(&itf->msgs[i]);
		QUEUE_SET_MSG(&itf->free_queue, &itf->msgs[i]);
	}

	return 0;
}

static void __deinit_msg_queue(struct icpu_itf *itf)
{
	QUEUE_DEINIT(&itf->free_queue);
	QUEUE_DEINIT(&itf->pending_queue);
	QUEUE_DEINIT(&itf->response_queue);
}

static int __init_preboot_msg_queue(void)
{
	int ret;
	int i;

	if (_preboot_msg_ctrl) {
		ICPU_INFO("_preboot_msg_ctrl is already created");
		return 0;
	}

	_preboot_msg_ctrl = pablo_zalloc(sizeof(struct preboot_msg_ctrl), GFP_KERNEL);
	if (!_preboot_msg_ctrl)
		return -ENOMEM;

	ret = QUEUE_INIT(&_preboot_msg_ctrl->preboot_queue);
	if (ret) {
		pablo_free(_preboot_msg_ctrl);
		return ret;
	}

	for (i = 0; i < PREBOOT_MESSAGE_MAX_COUNT; i++)
		__init_msg(&_preboot_msg_ctrl->preboot_msgs[i]);

	ICPU_INFO("done");
	return 0;
}

static void __deinit_preboot_msg_queue(void)
{
	if (_preboot_msg_ctrl) {
		QUEUE_DEINIT(&_preboot_msg_ctrl->preboot_queue);
		pablo_free(_preboot_msg_ctrl);
		_preboot_msg_ctrl = NULL;
		ICPU_INFO("done");
	}
}

static void __setup_client(struct icpu_itf *itf)
{
	itf->cl.rx_callback = __rx_callback;
	itf->cl.tx_prepare = NULL;
	itf->cl.tx_done = __tx_done;
}

static void __reset_client(struct icpu_itf *itf)
{
	memset(&itf->cl, 0x0, sizeof(struct icpu_mbox_client));
}

static int __request_mbox_channels(struct icpu_itf *itf)
{
	int rx_idx = 0;
	u32 num_rx_mbox = pablo_icpu_get_num_rx_mbox();

	itf->tx = pablo_icpu_request_mbox_chan(&itf->cl, ICPU_MBOX_CHAN_TX);
	if (!itf->tx)
		goto tx_chan_fail;

	itf->rx = pablo_calloc(num_rx_mbox, sizeof(void *), GFP_KERNEL);
	if (!itf->rx)
		goto rx_chan_fail;

	for (rx_idx = 0; rx_idx < num_rx_mbox; rx_idx++) {
		itf->rx[rx_idx] = pablo_icpu_request_mbox_chan(&itf->cl, ICPU_MBOX_CHAN_RX);
		if (!itf->rx[rx_idx])
			goto rx_chan_fail;
	}

	return 0;

rx_chan_fail:
	while (rx_idx-- > 0) {
		pablo_icpu_free_mbox_chan(itf->rx[rx_idx]);
		itf->rx[rx_idx] = NULL;
	}
	pablo_free(itf->rx);

tx_chan_fail:
	pablo_icpu_free_mbox_chan(itf->tx);
	itf->tx = NULL;

	return -ENOMEM;
}

static void __free_mbox_channels(struct icpu_itf *itf)
{
	u32 i;
	u32 num_rx_mbox = pablo_icpu_get_num_rx_mbox();

	if (itf->tx)
		pablo_icpu_free_mbox_chan(itf->tx);
	itf->tx = NULL;

	if (itf->rx) {
		for (i = 0; i < num_rx_mbox; i++) {
			if (itf->rx[i]) {
				pablo_icpu_free_mbox_chan(itf->rx[i]);
				itf->rx[i] = NULL;
			}
		}
		pablo_free(itf->rx);
		itf->rx = NULL;
	}
}

static int __init_wq(struct icpu_itf *itf)
{
	msg_wq = alloc_workqueue("icpu_itf_msg_wq", WQ_HIGHPRI, 0);
	if (!msg_wq)
		return -ENOMEM;

	INIT_WORK(&itf->msg_work, __pending_msg_work_func);
	INIT_WORK(&itf->reboot_work, __reboot_work_func);
	itf->cpu = WORK_CPU_UNBOUND;

	return 0;
}

static void __reset_wq(struct icpu_itf *itf)
{
	/* TODO: Check flush and cancel */
	flush_work(&itf->msg_work);
	cancel_work_sync(&itf->msg_work);

	flush_work(&itf->reboot_work);
	cancel_work_sync(&itf->reboot_work);

	destroy_workqueue(msg_wq);
}

static int __handle_async_msg(struct icpu_itf *itf, struct icpu_itf_msg *msg)
{
	int ret;

	if (mutex_trylock(&msg_mutex) == 0) {
		__set_pending_msg_prio_lock(itf, msg);

		/* TODO: how to notify error if fail to send pending msg */
		return 0;
	}

	if (__check_pending_msg_and_set(itf, msg)) {
		mutex_unlock(&msg_mutex);
		return 0;
	}

	if (msg->cb_ctx.callback)
		__set_response_msg_lock(itf, msg);

	ret = __send_message(itf, msg);

	if (ret)
		__send_message_err_handler(itf, msg);
	else if (!msg->cb_ctx.callback)
		__set_free_msg_lock(itf, msg);

	mutex_unlock(&msg_mutex);

	return ret;
}

static int pablo_icpu_itf_open(bool secure_mode)
{
	int ret;

	ICPU_INFO("secure_mode(%d)", secure_mode);
	_icpu_itf->secure_mode = secure_mode;

	if (!__check_current_state(ITF_STATE_INIT)) {
		ICPU_ERR("current state(%d) is not ITF_STATE_INIT", _icpu_itf->state);
		return -ENODEV;
	}

	ret = __init_msg_queue(_icpu_itf);
	if (ret) {
		ICPU_ERR("__init_msg_queue failed. ret(%d)", ret);
		return ret;
	}

	__setup_client(_icpu_itf);

	ret = __request_mbox_channels(_icpu_itf);
	if (ret)
		goto err_request_mbox_channels;

	ret = __init_wq(_icpu_itf);
	if (ret) {
		ICPU_ERR("__init_wq failed. ret(%d)", ret);
		goto err_init_wq;
	}

	__transit_state(ITF_STATE_WAIT_FW_READY);

	ret = pablo_icpu_boot(secure_mode);
	if (ret)
		goto err_icpu_boot;

	pablo_register_change_dvfs_cb(IS_DVFS_ICPU, __send_icpu_clock_msg);

	return 0;

err_icpu_boot:
	__transit_state(ITF_STATE_INIT);
	__reset_wq(_icpu_itf);

err_init_wq:
	__free_mbox_channels(_icpu_itf);

err_request_mbox_channels:
	__reset_client(_icpu_itf);

	return ret;
}

static void pablo_icpu_itf_close(void)
{
	if (!_icpu_itf)
		return;

	if (__check_current_state(ITF_STATE_INIT))
		return;

	mutex_lock(&icpu_itf_mutex);

	pablo_register_change_dvfs_cb(IS_DVFS_ICPU, NULL);

	__transit_state(ITF_STATE_CLOSING);

	pablo_icpu_power_down();

	__reset_wq(_icpu_itf);
	__deinit_msg_queue(_icpu_itf);

	__free_mbox_channels(_icpu_itf);

	__deinit_preboot_msg_queue();

	__reset_client(_icpu_itf);

	__transit_state(ITF_STATE_INIT);

	mutex_unlock(&icpu_itf_mutex);
}

static int __send_message_pre(unsigned int num, u32 *data)
{
	if (num < 1 || !data)
		return -EINVAL;

	if (__check_current_state(ITF_STATE_WAIT_FW_READY))
		return -EAGAIN;

	if (!__check_current_state(ITF_STATE_RUNNING))
		return -ENODEV;

	return 0;
}

static struct icpu_itf_msg *__send_message_acquire_msg(struct callback_ctx ctx, enum icpu_msg_priority prio,
		unsigned int num, u32 *data)
{
	int i;
	struct icpu_itf_msg *msg;

	msg = __get_free_msg_lock(_icpu_itf);

	if (!msg)
		return NULL;

	for (i = 0; i < num; i++)
		msg->data[i] = data[i];

	msg->cmd.data[0] = msg->data[0];
	msg->cmd.data[1] = msg->data[1];
	msg->len = num;
	msg->cb_ctx = ctx;
	msg->prio = prio;

	return msg;
}

static int pablo_icpu_itf_send_message(void *sender, void *cookie, icpu_itf_callback_func_t callback,
		enum icpu_msg_priority msg_prio, unsigned int num, u32 *data)
{
	int ret;
	struct icpu_itf_msg *msg;
	struct callback_ctx cb_ctx = { sender, cookie, callback, };

	msg = __send_message_acquire_msg(cb_ctx, msg_prio, num, data);
	if (!msg)
		return -EBUSY;

	ICPU_DEBUG("msg key(0x%x, 0x%x), len(%d), prio(%d), pendinglist(%d), rsplist(%d)",
			msg->cmd.data[0], msg->cmd.data[1], num, msg_prio,
			QUEUE_LEN(&_icpu_itf->pending_queue), QUEUE_LEN(&_icpu_itf->response_queue));

	ret = __handle_async_msg(_icpu_itf, msg);

	return ret;
}

static int pablo_icpu_itf_send_message_isr(void *sender, void *cookie, icpu_itf_callback_func_t callback,
		enum icpu_msg_priority msg_prio, unsigned int num, u32 *data)
{
	int ret;
	struct icpu_itf_msg *msg;
	struct callback_ctx cb_ctx = { sender, cookie, callback, };

	msg = __send_message_acquire_msg(cb_ctx, msg_prio, num, data);
	if (!msg)
		return -EBUSY;

	ICPU_DEBUG("msg key(0x%x, 0x%x), len(%d), prio(%d), freelist(%d) pendinglist(%d), rsplist(%d)",
			msg->cmd.data[0], msg->cmd.data[1], num, msg_prio, QUEUE_LEN(&_icpu_itf->free_queue),
			QUEUE_LEN(&_icpu_itf->pending_queue), QUEUE_LEN(&_icpu_itf->response_queue));

	if (msg->cb_ctx.callback)
		__set_response_msg_lock(_icpu_itf, msg);

	ret = __send_message(_icpu_itf, msg);
	if (ret) {
		ICPU_ERR("Fail to send message, ret(%d)", ret);
		__send_message_err_handler(_icpu_itf, msg);
	} else if (!msg->cb_ctx.callback) {
		__set_free_msg_lock(_icpu_itf, msg);
	}

	return 0;
}

static int pablo_icpu_itf_send_message_wrap(void *sender, void *cookie, icpu_itf_callback_func_t callback,
		enum icpu_msg_priority msg_prio, unsigned int num, u32 *data)
{
	int ret;
	static int cnt;

	ret = __send_message_pre(num, data);
	if (ret)
		return ret;

	if (in_interrupt())
		return pablo_icpu_itf_send_message_isr(sender, cookie, callback, msg_prio, num, data);

	ret = pablo_icpu_itf_send_message(sender, cookie, callback, msg_prio, num, data);

	if (++cnt == 100) {
		cnt = 0;
		__send_timestamp_msg();
	}

	return ret;
}

static int pablo_icpu_itf_register_msg_handler(void *cookie, icpu_itf_ihc_msg_handler_t handler)
{
	if (!_icpu_itf)
		return -ENODEV;

	// TODO: need to maintain list of handler?
	_icpu_itf->ihc_msg_handler.cookie = cookie;
	_icpu_itf->ihc_msg_handler.cb = handler;

	return 0;
}

static int pablo_icpu_itf_register_err_handler(void *cookie, icpu_itf_ihc_err_handler_t handler)
{
	if (!_icpu_itf)
		return -ENODEV;

	_icpu_itf->ihc_err_handler.cookie = cookie;
	_icpu_itf->ihc_err_handler.cb = handler;

	return 0;
}

static int pablo_icpu_itf_wait_boot_complete(u32 timeout_ms)
{
	int ret = 0;
	unsigned long remaining_jiffies = 0;
	unsigned long timeout_jiffies = msecs_to_jiffies(timeout_ms);

	if (!_icpu_itf)
		return -ENODEV;

	switch (_icpu_itf->state) {
	case ITF_STATE_WAIT_FW_READY:
		remaining_jiffies = wait_for_completion_timeout(&_icpu_itf->boot_done, timeout_jiffies);
		if (remaining_jiffies)
			ICPU_INFO("ITF_STATE_WAIT_FW_READY wait done (%u ms)",
					jiffies_delta_to_msecs(timeout_jiffies - remaining_jiffies));
		else
			ret = -ETIMEDOUT;
		break;
	case ITF_STATE_RUNNING:
		break;
	default:
		ret = -1;
		break;
	}

	return ret;
}

static void pablo_icpu_itf_panic_handler(void)
{
	if (_icpu_itf && !__check_current_state(ITF_STATE_INIT))
		__print_all_queues(_icpu_itf, 0, 0);
}

static int pablo_icpu_itf_store_preboot_message(void *sender, void *cookie, icpu_itf_callback_func_t callback,
	enum icpu_msg_priority msg_prio, unsigned int num, u32 *data)
{
	int i;
	int ret = 0;
	struct icpu_itf_msg msg;
	struct callback_ctx cb_ctx = { sender, cookie, callback, };

	if (num < 1 || !data)
		return -EINVAL;

	if (_icpu_itf && !__check_current_state(ITF_STATE_INIT)) {
		ICPU_INFO("current state(%d) is not ITF_STATE_INIT", _icpu_itf->state);
		return -ENODEV;
	}

	ret = __init_preboot_msg_queue();
	if (ret) {
		ICPU_ERR("__init_preboot_msg_queue failed. ret(%d)", ret);
		return ret;
	}

	for (i = 0; i < num; i++)
		msg.data[i] = data[i];

	msg.cmd.data[0] = msg.data[0];
	msg.cmd.data[1] = msg.data[1];
	msg.len = num;
	msg.cb_ctx = cb_ctx;
	msg.prio = msg_prio;

	ret = __set_preboot_msg_lock(_preboot_msg_ctrl, &msg);
	if (!ret)
		ICPU_INFO("len(%d) data(0x%x, 0x%x)\n", num, msg.data[0], msg.data[1]);

	return ret;
}

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
int pablo_icpu_test_itf_open(struct icpu_mbox_client cl,
		struct pablo_icpu_mbox_chan *tx,
		struct pablo_icpu_mbox_chan **rx)
{
	int ret;

	if (!__check_current_state(ITF_STATE_INIT))
		return -ENODEV;

	if (!cl.rx_callback || !tx || !rx)
		return -EINVAL;

	ret = __init_wq(_icpu_itf);
	if (ret)
		return ret;

	__init_msg_queue(_icpu_itf);

	_icpu_itf->cl = cl;
	_icpu_itf->tx = tx;
	_icpu_itf->rx = rx;

	__transit_state(ITF_STATE_RUNNING);
	__send_preboot_msg();

	return 0;
}
EXPORT_SYMBOL_GPL(pablo_icpu_test_itf_open);

void pablo_icpu_test_itf_close(void)
{
	if (!_icpu_itf)
		return;

	__reset_wq(_icpu_itf);
	__deinit_msg_queue(_icpu_itf);
	__deinit_preboot_msg_queue();

	memset(&_icpu_itf->cl, 0x0, sizeof(struct icpu_mbox_client));
	_icpu_itf->tx = NULL;
	_icpu_itf->rx = NULL;

	__transit_state(ITF_STATE_INIT);

}
EXPORT_SYMBOL_GPL(pablo_icpu_test_itf_close);

int pablo_icpu_itf_shutdown_firmware(void)
{
	/* TODO: Does itf need to flush all pending message or cancel ??? */
	return __send_powerdown_msg();
}
EXPORT_SYMBOL_GPL(pablo_icpu_itf_shutdown_firmware);

struct icpu_mbox_client pablo_icpu_test_itf_get_client(void)
{
	struct icpu_mbox_client cl;

	cl.rx_callback = __rx_callback;
	cl.tx_prepare = NULL;
	cl.tx_done = __tx_done;

	return cl;
}
EXPORT_SYMBOL_GPL(pablo_icpu_test_itf_get_client);

struct icpu_itf_msg *get_free_msg_wrap(void)
{
	if (!_icpu_itf)
		return NULL;

	return __get_free_msg_lock(_icpu_itf);
}
EXPORT_SYMBOL_GPL(get_free_msg_wrap);

struct icpu_itf_msg *get_pending_msg_prio_wrap(void)
{
	struct icpu_itf_msg *msg;

	if (!_icpu_itf)
		return NULL;

	msg = __get_pending_msg_prio_lock(_icpu_itf);

	return msg;
}
EXPORT_SYMBOL_GPL(get_pending_msg_prio_wrap);

struct icpu_itf_msg *get_response_msg_match_wrap(union icpu_itf_msg_cmd cmd)
{
	struct icpu_itf_msg *msg;

	if (!_icpu_itf)
		return NULL;

	msg = __get_response_msg_match_lock(_icpu_itf, cmd);

	return msg;
}
EXPORT_SYMBOL_GPL(get_response_msg_match_wrap);

int set_free_msg_wrap(struct icpu_itf_msg *msg)
{
	if (!_icpu_itf || !msg)
		return -EINVAL;

	__set_free_msg_lock(_icpu_itf, msg);

	return 0;
}
EXPORT_SYMBOL_GPL(set_free_msg_wrap);

int set_pending_msg_prio_wrap(struct icpu_itf_msg *msg)
{
	if (!_icpu_itf || !msg || msg->prio >= ICPU_MSG_PRIO_MAX)
		return -EINVAL;

	__set_pending_msg_prio_lock(_icpu_itf, msg);

	return 0;
}
EXPORT_SYMBOL_GPL(set_pending_msg_prio_wrap);

int set_response_msg_wrap(struct icpu_itf_msg *msg)
{
	if (!_icpu_itf || !msg)
		return -EINVAL;

	__set_response_msg_lock(_icpu_itf, msg);

	return 0;
}
EXPORT_SYMBOL_GPL(set_response_msg_wrap);

void print_all_message_queue(void)
{
	if (_icpu_itf)
		__print_all_queues(_icpu_itf, 0, 0);
}
EXPORT_SYMBOL_GPL(print_all_message_queue);

/* This get cnt functions are not thread safe. */
u32 get_free_msg_cnt_wrap(void)
{
	if (!_icpu_itf)
		return 0;

	return  QUEUE_LEN(&_icpu_itf->free_queue);
}
EXPORT_SYMBOL_GPL(get_free_msg_cnt_wrap);

u32 get_pending_msg_cnt_wrap(void)
{
	if (!_icpu_itf)
		return 0;

	return QUEUE_LEN(&_icpu_itf->pending_queue);
}
EXPORT_SYMBOL_GPL(get_pending_msg_cnt_wrap);

u32 get_response_msg_cnt_wrap(void)
{
	if (!_icpu_itf)
		return 0;

	return QUEUE_LEN(&_icpu_itf->response_queue);
}
EXPORT_SYMBOL_GPL(get_response_msg_cnt_wrap);

void pablo_itf_api_mode_change(enum itf_test_mode mode)
{
	if (!_icpu_itf)
		return;

	if (mode == ITF_API_MODE_TEST) {
		_icpu_itf->ops.open = NULL;
		_icpu_itf->ops.close = NULL;
	} else {
		_icpu_itf->ops.open = pablo_icpu_itf_open;
		_icpu_itf->ops.close = pablo_icpu_itf_close;
	}
}
EXPORT_SYMBOL_GPL(pablo_itf_api_mode_change);

int init_preboot_msg_queue_wrap(void)
{
	return __init_preboot_msg_queue();
}
EXPORT_SYMBOL_GPL(init_preboot_msg_queue_wrap);

struct icpu_itf_msg *get_preboot_msg_wrap(void)
{
	if (!_preboot_msg_ctrl)
		return NULL;

	return __get_preboot_msg_lock(_preboot_msg_ctrl);
}
EXPORT_SYMBOL_GPL(get_preboot_msg_wrap);

int set_preboot_msg_wrap(struct icpu_itf_msg *msg)
{
	if (!_preboot_msg_ctrl || !msg)
		return -EINVAL;

	return __set_preboot_msg_lock(_preboot_msg_ctrl, msg);
}
EXPORT_SYMBOL_GPL(set_preboot_msg_wrap);

u32 get_preboot_msg_cnt_wrap(void)
{
	if (!_preboot_msg_ctrl)
		return 0;

	return QUEUE_LEN(&_preboot_msg_ctrl->preboot_queue);
}
EXPORT_SYMBOL_GPL(get_preboot_msg_cnt_wrap);

#endif

struct pablo_icpu_itf_api *pablo_icpu_itf_api_get(void)
{
	if (!_icpu_itf)
		return NULL;

	return &_icpu_itf->ops;
}
EXPORT_SYMBOL_GPL(pablo_icpu_itf_api_get);

struct device *pablo_itf_get_icpu_dev(void)
{
	return get_icpu_dev(get_icpu_core());
}
EXPORT_SYMBOL_GPL(pablo_itf_get_icpu_dev);

int pablo_icpu_itf_preload_firmware(unsigned long flag)
{
	int ret;

	if (!__check_current_state(ITF_STATE_INIT)) {
		ICPU_ERR("current state(%d) is not ITF_STATE_INIT", _icpu_itf->state);
		return -ENODEV;
	}

	if (!flag) {
		ICPU_ERR("invalid flag(%lx)", flag);
		return -EINVAL;
	}

	ret = pablo_icpu_preload_fw(flag);
	if (ret)
		ICPU_ERR("Fail to preload firmware, ret(%d)", ret);

	return ret;
}
EXPORT_SYMBOL_GPL(pablo_icpu_itf_preload_firmware);

int pablo_icpu_itf_unload_firmware(unsigned long flag)
{
	int ret;

	if (!__check_current_state(ITF_STATE_INIT)) {
		ICPU_ERR("current state(%d) is not ITF_STATE_INIT", _icpu_itf->state);
		return 0;
	}

	ret = pablo_icpu_unload_fw(flag);
	if (ret)
		ICPU_ERR("Fail to unload firmware, ret(%d)", ret);

	return ret;
}
EXPORT_SYMBOL_GPL(pablo_icpu_itf_unload_firmware);

static int pablo_icpu_itf_init(void)
{
	int ret;

	if (_icpu_itf)
		return -EBUSY;

	_icpu_itf = pablo_zalloc(sizeof(struct icpu_itf), GFP_KERNEL);
	if (!_icpu_itf)
		return -ENOMEM;

	__transit_state(ITF_STATE_INIT);

	ret = platform_driver_register(pablo_icpu_get_platform_driver());
	if (ret) {
		ICPU_ERR("pablo_icpu_driver register failed(%d)", ret);
		pablo_free(_icpu_itf);
		_icpu_itf = NULL;
		return ret;
	}

	pablo_icpu_register_panic_handler(pablo_icpu_itf_panic_handler);

	_icpu_itf->ops.open = pablo_icpu_itf_open;
	_icpu_itf->ops.close = pablo_icpu_itf_close;
	_icpu_itf->ops.send_message = pablo_icpu_itf_send_message_wrap;
	_icpu_itf->ops.register_msg_handler = pablo_icpu_itf_register_msg_handler;
	_icpu_itf->ops.register_err_handler = pablo_icpu_itf_register_err_handler;
	_icpu_itf->ops.wait_boot_complete = pablo_icpu_itf_wait_boot_complete;
	_icpu_itf->ops.store_preboot_message = pablo_icpu_itf_store_preboot_message;

	_icpu_itf->fsm[ITF_STATE_INIT] = (struct itf_fsm){ .pre = NULL, .action = NULL, .post = NULL, };
	_icpu_itf->fsm[ITF_STATE_WAIT_FW_READY] = (struct itf_fsm){
		.pre = NULL,
		.action = __fsm_wait_fw_ready_action,
		.post = __fsm_wait_fw_ready_post,
	};
	_icpu_itf->fsm[ITF_STATE_RUNNING] = (struct itf_fsm){
		.pre = NULL,
		.action = NULL,
		.post = __fsm_running_post,
	};
	_icpu_itf->fsm[ITF_STATE_CLOSING] = (struct itf_fsm){ .pre = NULL, .action = NULL, .post = NULL, };

	init_waitqueue_head(&_icpu_itf->wait_power_down);
	refcount_set(&_icpu_itf->state_power_down, 0);

	_preboot_msg_ctrl = NULL;

	ICPU_INFO("done");

	return 0;
}
module_init(pablo_icpu_itf_init);

static void pablo_icpu_itf_exit(void)
{
	pablo_free(_icpu_itf);
	_icpu_itf = NULL;

	platform_driver_unregister(pablo_icpu_get_platform_driver());

	ICPU_INFO("done");
}
module_exit(pablo_icpu_itf_exit)

MODULE_DESCRIPTION("Exynos PABLO ICPU");
MODULE_LICENSE("GPL");

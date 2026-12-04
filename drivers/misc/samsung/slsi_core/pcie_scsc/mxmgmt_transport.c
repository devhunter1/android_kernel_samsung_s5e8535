/****************************************************************************
 *
 * Copyright (c) 2014 - 2017 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/

/**
 * Maxwell management transport (implementation)
 */

/** Implements */
#include "mxmgmt_transport.h"
#include "mxman.h"

/** Uses */
#include "scsc_mx_module.h"
#include IN_SCSC_INC(scsc_logring.h)
#include <linux/delay.h>
#include <linux/module.h>
#include "mxmgmt_transport_format.h"
#include "mifintrbit.h"
#include "mxlogger.h"
#ifdef CONFIG_WLBT_KUNIT
#include "./kunit/kunit_mxmgmt_transport.c"
#endif

static const char *mmtrans_chan_str[MMTRANS_NUM_CHANNELS] = {
																"MAXWELL MANAGEMENT",
																"SERVICE MANAGEMENT",
																"MAXWELL LOGGING"
																};

static const char *mmtrans_sm_msg_str[] = {
											"SM_MSG_START_REQ", "SM_MSG_START_CFM",
											"SM_MSG_STOP_REQ", "SM_MSG_STOP_CFM"
											};

static const char *mmtrans_mm_msg_str[] = {
											"MM_START_IND", "MM_HALT_REQ", "MM_FORCE_PANIC",
											"MM_HOST_SUSPEND", "MM_HOST_RESUME", "MM_FW_CONFIG",
											"MM_HALT_RSP", "MM_FM_RADIO_CONFIG", "MM_LERNA_CONFIG",
											"MM_SYSERR_IND", "MM_SYSERR_CMD"
											};

static const char *logging_msg_str[] = {
											"MM_MXLOGGER_LOGGER_CMD", "MM_MXLOGGER_DIRECTION_CMD",
											"MM_MXLOGGER_CONFIG_CMD", "MM_MXLOGGER_INITIALIZED_EVT",
											"MM_MXLOGGER_SYNC_RECORD", "MM_MXLOGGER_STARTED_EVT",
											"MM_MXLOGGER_STOPPED_EVT", "MM_MXLOGGER_COLLECTION_FW_REQ_EVT",
											"MM_MXLOGGER_DUMP_BUFFER_RT_CMD",
											"MM_MXLOGGER_DUMP_BUFFER_RT_FLUSHED_EVT"
											};

static const char *logging_arg_str[] = {
											"LOGGER_ENABLE", "LOGGER_DISABLE",
											"DIRECTION_DRAM", "DIRECTION_HOST"
											};
#if defined(CONFIG_CHIPLOGGER_V_2_0)
static const char *mxlogger_buff_str[] = {
											"MXLOGGER_SYNC", "MXLOGGER_IMP", "MXLOGGER_RESERVED_COMMON",
											"MXLOGGER_RESERVED_BT", "MXLOGGER_RESERVED_WLAN",
											"MXLOGGER_RESERVED_RADIO", "MXLOGGER_MXLOG",
											"MXLOGGER_UDI", "MXLOGGER_IMPD12",
											"MXLOGGER_LINK"
											};
#endif

/* Flag that an error has occurred so the I/O thread processing should stop */
void mxmgmt_transport_set_error(struct mxmgmt_transport *mxmgmt_transport)
{
	SCSC_TAG_WARNING(MXMGT_TRANS, "I/O thread processing is suspended\n");

	mxmgmt_transport->mxmgmt_thread.block_thread = 1;
}

#define MAX_MXMGMT_DISCARD_CNT 5
/** MIF Interrupt handler for writes made to the AP */
static void input_irq_handler(int irq, void *data)
{
	struct mxmgmt_transport *mxmgmt_transport = (struct mxmgmt_transport *)data;
	struct mxmgmt_thread    *th = &mxmgmt_transport->mxmgmt_thread;
	struct scsc_mif_abs     *mif_abs;

	SCSC_TAG_DEBUG(MXMGT_TRANS, "IN\n");
	/* Clear the interrupt first to ensure we can't possibly miss one */
	mif_abs = scsc_mx_get_mif_abs(mxmgmt_transport->mx);
	mif_abs->irq_bit_clear(mif_abs, irq, SCSC_MIF_ABS_TARGET_WLAN);

	/* The the other side wrote some data to the input stream, wake up the thread
	 * that deals with this. */
	if (th->task == NULL) {
		SCSC_TAG_ERR(MXMGT_TRANS, "th is NOT running\n");
		return;
	}
	/*
	 * If an error has occured, we discard silently all messages from the stream
	 * until the error has been processed and the system has been reinitialised.
	 */
	if (th->block_thread == 1) {
		SCSC_TAG_ERR(MXMGT_TRANS, "discard message.\n");
		mxmgmt_transport->discard_cnt++;
		if(mxmgmt_transport->discard_cnt == MAX_MXMGMT_DISCARD_CNT)
			mif_abs->irq_bit_mask(mif_abs, irq, SCSC_MIF_ABS_TARGET_WLAN);
		/*
		 * Do not try to acknowledge a pending interrupt here.
		 * This function is called by a function which in turn can be
		 * running in an atomic or 'disabled irq' level.
		 */
		return;
	}
	th->wakeup_flag = 1;

	/* wake up I/O thread */
	wake_up_interruptible(&th->wakeup_q);
}

/** MIF Interrupt handler for writes made to the AP */
static void input_irq_handler_wpan(int irq, void *data)
{
	struct mxmgmt_transport *mxmgmt_transport = (struct mxmgmt_transport *)data;
	struct mxmgmt_thread    *th = &mxmgmt_transport->mxmgmt_thread;
	struct scsc_mif_abs     *mif_abs;

	SCSC_TAG_DEBUG(MXMGT_TRANS, "IN\n");
	/* Clear the interrupt first to ensure we can't possibly miss one */
	mif_abs = scsc_mx_get_mif_abs(mxmgmt_transport->mx);
	mif_abs->irq_bit_clear(mif_abs, irq, SCSC_MIF_ABS_TARGET_WPAN);

	/* The the other side wrote some data to the input stream, wake up the thread
	 * that deals with this. */
	if (th->task == NULL) {
		SCSC_TAG_ERR(MXMGT_TRANS, "th is NOT running\n");
		return;
	}
	/*
	 * If an error has occured, we discard silently all messages from the stream
	 * until the error has been processed and the system has been reinitialised.
	 */
	if (th->block_thread == 1) {
		SCSC_TAG_ERR(MXMGT_TRANS, "discard message.\n");
		mxmgmt_transport->discard_cnt++;
		if (mxmgmt_transport->discard_cnt == MAX_MXMGMT_DISCARD_CNT)
			mif_abs->irq_bit_mask(mif_abs, irq, SCSC_MIF_ABS_TARGET_WPAN);
		/*
		 * Do not try to acknowledge a pending interrupt here.
		 * This function is called by a function which in turn can be
		 * running in an atomic or 'disabled irq' level.
		 */
		return;
	}
	th->wakeup_flag = 1;

	/* wake up I/O thread */
	wake_up_interruptible(&th->wakeup_q);
}

/** MIF Interrupt handler for acknowledging writes made by the AP */
static void output_irq_handler(int irq, void *data)
{
#if defined(CONFIG_SCSC_PCIE_CHIP)
	SCSC_TAG_DEBUG(MXMGT_TRANS, "OUT\n");
#else
	struct scsc_mif_abs     *mif_abs;
	struct mxmgmt_transport *mxmgmt_transport = (struct mxmgmt_transport *)data;

	SCSC_TAG_DEBUG(MXMGT_TRANS, "OUT\n");

	/* Clear the interrupt first to ensure we can't possibly miss one */
	/* The FW read some data from the output stream.
	 * Currently we do not care, so just clear the interrupt. */
	mif_abs = scsc_mx_get_mif_abs(mxmgmt_transport->mx);
	mif_abs->irq_bit_clear(mif_abs, irq, SCSC_MIF_ABS_TARGET_WLAN);
	mif_abs->irq_bit_mask(mif_abs, irq, SCSC_MIF_ABS_TARGET_WLAN);
#endif
}

/** MIF Interrupt handler for acknowledging writes made by the AP */
static void output_irq_handler_wpan(int irq, void *data)
{
#if defined(CONFIG_SCSC_PCIE_CHIP)
	SCSC_TAG_DEBUG(MXMGT_TRANS, "OUT\n");
#else
	struct scsc_mif_abs     *mif_abs;
	struct mxmgmt_transport *mxmgmt_transport = (struct mxmgmt_transport *)data;

	SCSC_TAG_DEBUG(MXMGT_TRANS, "OUT\n");

	/* Clear the interrupt first to ensure we can't possibly miss one */
	/* The FW read some data from the output stream.
	 * Currently we do not care, so just clear the interrupt. */
	mif_abs = scsc_mx_get_mif_abs(mxmgmt_transport->mx);
	mif_abs->irq_bit_clear(mif_abs, irq, SCSC_MIF_ABS_TARGET_WPAN);

	/* The driver doesn't use the ack IRQ, so mask it from now on,
	 * otherwise we may get spurious host-wakes.
	 */
	mif_abs->irq_bit_mask(mif_abs, irq, SCSC_MIF_ABS_TARGET_WPAN);
#endif
}

static void thread_wait_until_stopped(struct mxmgmt_transport *mxmgmt_transport)
{
	struct mxmgmt_thread *th = &mxmgmt_transport->mxmgmt_thread;

	/*
	 * kthread_stop() cannot handle the th exiting while
	 * kthread_should_stop() is false, so sleep until kthread_stop()
	 * wakes us up.
	 */
	SCSC_TAG_DEBUG(MXMGT_TRANS, "%s waiting for the stop signal.\n", th->name);
	set_current_state(TASK_INTERRUPTIBLE);
	if (!kthread_should_stop()) {
		SCSC_TAG_DEBUG(MXMGT_TRANS, "%s schedule....\n", th->name);
		schedule();
	}

	th->task = NULL;
	SCSC_TAG_DEBUG(MXMGT_TRANS, "%s exiting....\n", th->name);
}

/**
 * A thread that forwards messages sent across the transport to
 * the registered handlers for each channel.
 */
static int mxmgmt_thread_function(void *arg)
{
	struct mxmgmt_transport    *mxmgmt_transport = (struct mxmgmt_transport *)arg;
	struct mxmgmt_thread       *th = &mxmgmt_transport->mxmgmt_thread;
	const struct mxmgr_message *current_message;
	int                        ret;

	th->block_thread = 0;
	complete(&th->completion);

	while (!kthread_should_stop()) {

		/* wait until an error occurs, or we need to process something. */

		ret = wait_event_interruptible(th->wakeup_q,
					       (th->wakeup_flag && !th->block_thread) ||
					       kthread_should_stop());

		if (kthread_should_stop()) {
			SCSC_TAG_DEBUG(MXMGT_TRANS, "signalled to exit\n");
			break;
		}
		if (ret < 0) {
			SCSC_TAG_DEBUG(MXMGT_TRANS, "wait_event returned %d, thread will exit\n", ret);
			thread_wait_until_stopped(mxmgmt_transport);
			break;
		}
		th->wakeup_flag = 0;
		SCSC_TAG_DEBUG(MXMGT_TRANS, "wokeup: r=%d\n", ret);
		/* Forward each pending message to the applicable channel handler */
		current_message = mif_stream_peek(&mxmgmt_transport->mif_istream, NULL);
		while (current_message != NULL) {
			mutex_lock(&mxmgmt_transport->channel_handler_mutex);
			if (current_message->channel_id < MMTRANS_NUM_CHANNELS &&
			    mxmgmt_transport->channel_handler_fns[current_message->channel_id]) {
				SCSC_TAG_DEBUG(MXMGT_TRANS, "Calling handler for channel_id: %d\n", current_message->channel_id);
				(*mxmgmt_transport->channel_handler_fns[current_message->channel_id])(current_message->payload,
												      mxmgmt_transport->channel_handler_data[current_message->channel_id]);
			} else
				/* HERE: Invalid channel or no handler, raise fault or log message */
				SCSC_TAG_WARNING(MXMGT_TRANS, "Invalid channel or no handler channel_id: %d\n", current_message->channel_id);
			mutex_unlock(&mxmgmt_transport->channel_handler_mutex);
			/* Remove the current message from the buffer before processing the next
			 * one in case it generated another message, otherwise it's possible we
			 * could run out of space in the stream before we get through all the messages. */
			mif_stream_peek_complete(&mxmgmt_transport->mif_istream, current_message);
			current_message = mif_stream_peek(&mxmgmt_transport->mif_istream, NULL);
		}
	}

	SCSC_TAG_DEBUG(MXMGT_TRANS, "exiting....\n");
	complete(&th->completion);
	return 0;
}


static int mxmgmt_thread_start(struct mxmgmt_transport *mxmgmt_transport)
{
	int                  err;
	struct mxmgmt_thread *th = &mxmgmt_transport->mxmgmt_thread;

	if (th->task != NULL) {
		SCSC_TAG_WARNING(MXMGT_TRANS, "%s thread already started\n", th->name);
		return 0;
	}

	/* Initialise thread structure */
	th->block_thread = 1;
	init_waitqueue_head(&th->wakeup_q);
	init_completion(&th->completion);
	th->wakeup_flag = 0;
	snprintf(th->name, MXMGMT_THREAD_NAME_MAX_LENGTH, "mxmgmt_thread");

	/* Start the kernel thread */
	if (mxmgmt_transport->target == SCSC_MIF_ABS_TARGET_WLAN)
		th->task = kthread_run(mxmgmt_thread_function, mxmgmt_transport, "%s_wlan", th->name);
	else
		th->task = kthread_run(mxmgmt_thread_function, mxmgmt_transport, "%s_wpan", th->name);
	if (IS_ERR(th->task)) {
		SCSC_TAG_ERR(MXMGT_TRANS, "error creating kthread\n");
		return (int)PTR_ERR(th->task);
	}

	SCSC_TAG_DEBUG(MXMGT_TRANS, "Started thread %s\n", th->name);

	/* wait until thread is started */
#define MGMT_THREAD_START_TMO_SEC   (3)
	err = wait_for_completion_timeout(&th->completion, msecs_to_jiffies(MGMT_THREAD_START_TMO_SEC*1000));
	if (err == 0) {
		SCSC_TAG_ERR(MXMGT_TRANS, "timeout in starting thread\n");
		return -ETIMEDOUT;
	}
	return 0;
}

static void mgmt_thread_stop(struct mxmgmt_transport *mxmgmt_transport)
{
	unsigned long left_jiffies;
	struct  mxmgmt_thread *th = &mxmgmt_transport->mxmgmt_thread;

	if (IS_ERR_OR_NULL(th->task)) {
		SCSC_TAG_WARNING(MXMGT_TRANS, "%s is already stopped\n", th->name);
		return;
	}
	SCSC_TAG_DEBUG(MXMGT_TRANS, "Stopping %s mgmt_thread\n", th->name);
	kthread_stop(th->task);
	/* wait until th stopped */
#define MGMT_THREAD_STOP_TMO_SEC   (3)
	left_jiffies =
		wait_for_completion_timeout(&th->completion, msecs_to_jiffies(MGMT_THREAD_STOP_TMO_SEC*1000));
	if (!left_jiffies)
		SCSC_TAG_ERR(MXMGT_TRANS, "Failed to stop mgmt_thread %s\n",
			     th->name);
	else
		th->task = NULL;
}

void mxmgmt_transport_release(struct mxmgmt_transport *mxmgmt_transport)
{
	mgmt_thread_stop(mxmgmt_transport);
	mif_stream_release(&mxmgmt_transport->mif_istream);
	mif_stream_release(&mxmgmt_transport->mif_ostream);
}

void mxmgmt_transport_config_serialise(struct mxmgmt_transport *mxmgmt_transport,
				       struct mxtransconf      *trans_conf)
{
	mif_stream_config_serialise(&mxmgmt_transport->mif_istream, &trans_conf->to_ap_stream_conf);
	mif_stream_config_serialise(&mxmgmt_transport->mif_ostream, &trans_conf->from_ap_stream_conf);
}


/** Public functions */
int mxmgmt_transport_init(struct mxmgmt_transport *mxmgmt_transport, struct scsc_mx *mx, enum scsc_mif_abs_target target)
{
#define MEM_LENGTH 1024
	int      r;
	uint32_t mem_length = MEM_LENGTH;
	uint32_t packet_size = sizeof(struct mxmgr_message);
	uint32_t num_packets;
	enum IRQ_TYPE irq_type;
	mifintrbit_handler input_handler, output_handler;

	if (target == SCSC_MIF_ABS_TARGET_WLAN) {
		input_handler = input_irq_handler;
		output_handler = output_irq_handler;
	}
	else if (target == SCSC_MIF_ABS_TARGET_WPAN) {
		input_handler = input_irq_handler_wpan;
		output_handler = output_irq_handler_wpan;
	} else {
		return -EIO;
	}

	/*
	 * Initialising a buffer of 1 byte is never legitimate, do not allow it.
	 * The memory buffer length must be a multiple of the packet size.
	 */
	if (mem_length <= 1 || mem_length % packet_size != 0)
		return -EIO;
	memset(mxmgmt_transport, 0, sizeof(struct mxmgmt_transport));
	num_packets = mem_length / packet_size;
	mutex_init(&mxmgmt_transport->channel_handler_mutex);
	spin_lock_init(&mxmgmt_transport->mxmgmt_spinlock);
	mxmgmt_transport->mx = mx;
	mxmgmt_transport->target = target;
	mxmgmt_transport->discard_cnt = 0;
	if(target == SCSC_MIF_ABS_TARGET_WLAN) {
		irq_type = MXMGMT_WLAN_INPUT_TYPE;
	}
	else{
		irq_type = MXMGMT_WPAN_INPUT_TYPE;
	}
	r = mif_stream_init(&mxmgmt_transport->mif_istream, target, MIF_STREAM_DIRECTION_IN, num_packets, packet_size, mx, MIF_STREAM_INTRBIT_TYPE_ALLOC, input_handler, mxmgmt_transport, irq_type);
	if (r) {
		SCSC_TAG_ERR(MXMGT_TRANS, "mif_stream_init IN failed %d\n", r);
		return r;
	}
	SCSC_TAG_INFO(MXMGT_TRANS, "FH: allocated irq bit %d for %s\n", mxmgmt_transport->mif_istream.write_bit_idx,
		      (target == SCSC_MIF_ABS_TARGET_WLAN) ? "MXMGMT_WLAN_INPUT_TYPE" : "MXMGMT_WPAN_INPUT_TYPE");
	if(target == SCSC_MIF_ABS_TARGET_WLAN) {
		irq_type = MXMGMT_WLAN_OUTPUT_TYPE;
	}
	else{
		irq_type = MXMGMT_WPAN_OUTPUT_TYPE;
	}
	r = mif_stream_init(&mxmgmt_transport->mif_ostream, target, MIF_STREAM_DIRECTION_OUT, num_packets, packet_size, mx, MIF_STREAM_INTRBIT_TYPE_ALLOC, output_handler, mxmgmt_transport, irq_type);
	if (r) {
		SCSC_TAG_ERR(MXMGT_TRANS, "mif_stream_init OUT failed %d\n", r);
		mif_stream_release(&mxmgmt_transport->mif_istream);
		return r;
	}
	SCSC_TAG_INFO(MXMGT_TRANS, "FH: allocated irq bit %d for %s\n", mxmgmt_transport->mif_ostream.write_bit_idx,
		      (target == SCSC_MIF_ABS_TARGET_WLAN) ? "MXMGMT_WLAN_OUTPUT_TYPE" : "MXMGMT_WPAN_OUTPUT_TYPE");

	r = mxmgmt_thread_start(mxmgmt_transport);
	if (r) {
		SCSC_TAG_ERR(MXMGT_TRANS, "mxmgmt_thread_start failed %d\n", r);
		mif_stream_release(&mxmgmt_transport->mif_istream);
		mif_stream_release(&mxmgmt_transport->mif_ostream);
		return r;
	}
	return 0;
}

void mxmgmt_transport_register_channel_handler(struct mxmgmt_transport *mxmgmt_transport, enum mxmgr_channels channel_id,
					       mxmgmt_channel_handler handler, void *data)
{
	if (channel_id >= MMTRANS_NUM_CHANNELS) {
		SCSC_TAG_ERR(MXMGT_TRANS, "Invalid channel id: %d\n", channel_id);
		return;
	}
	mutex_lock(&mxmgmt_transport->channel_handler_mutex);
	mxmgmt_transport->channel_handler_fns[channel_id] = handler;
	mxmgmt_transport->channel_handler_data[channel_id] = data;
	mutex_unlock(&mxmgmt_transport->channel_handler_mutex);
}

#define WRITE_RETRY 10
void mxmgmt_transport_send(struct mxmgmt_transport *mxmgmt_transport, enum mxmgr_channels channel_id,
			   void *message, uint32_t message_length)
{
	struct mxmgr_message transport_msg = { .channel_id = channel_id };
	bool res = false;
	uint32_t i = WRITE_RETRY;
	unsigned long       flags;

	const void           *bufs[2] = { &transport_msg.channel_id, message };
	uint32_t             buf_lengths[2] = { sizeof(transport_msg.channel_id), message_length };

	enum scsc_subsystem id;

	while (i-- && res == false) {
		spin_lock_irqsave(&mxmgmt_transport->mxmgmt_spinlock, flags);
		res = mif_stream_write_gather(&mxmgmt_transport->mif_ostream, bufs, buf_lengths, 2);
		spin_unlock_irqrestore(&mxmgmt_transport->mxmgmt_spinlock, flags);
		if (res == false) {
			SCSC_TAG_ERR(MXMGT_TRANS, "mif_stream_write_gather message error. Channel %d message_len %u. Retries %u left %u\n",
						  channel_id, message_length, WRITE_RETRY, i);
			mdelay(10);
		}
	}
	if (mxmgmt_transport->mif_ostream.mx && !res) {
		id = (mxmgmt_transport->target == SCSC_MIF_ABS_TARGET_WLAN) ? SCSC_SUBSYSTEM_WLAN : SCSC_SUBSYSTEM_WPAN;
		if (mxman_if_subsys_active(scsc_mx_get_mxman(mxmgmt_transport->mx), id))
			mxman_if_fail(scsc_mx_get_mxman(mxmgmt_transport->mx), SCSC_PANIC_CODE_HOST << 15, __func__, id);
	}
}

void mxmgmt_print_sent_data_dump(void)
{
	uint8_t irq_bit;
	uint32_t target;
	uint8_t chan_id;
	uint8_t serv_id;
	uint8_t msg_id;
	uint8_t msg_arg;
	uint8_t *data_offset;
	uint8_t *dump_addr = mif_stream_get_dump_for_write_gather(&irq_bit, &target);

	if (!dump_addr) {
		SCSC_TAG_ERR(MXMGT_TRANS, "Failed to send a message when using mif_stream_write_gather!!\n");
		return;
	}
	chan_id = *dump_addr;

	if (chan_id > MMTRANS_CHAN_ID_MAXWELL_LOGGING) {
		SCSC_TAG_ERR(MXMGT_TRANS, "Wrong Channel ID(%d)!!\n", chan_id);
		return;
	}

	SCSC_TAG_INFO(MXMGT_TRANS, "Target subsystem: %s, IRQ Bit number: %d\n", (target == SCSC_MIF_ABS_TARGET_WPAN) ? "WPAN" : "WLAN", irq_bit);
	switch (chan_id) {
	case MMTRANS_CHAN_ID_MAXWELL_MANAGEMENT:
		msg_id = *(dump_addr + sizeof(uint8_t));
		data_offset = dump_addr + 2 * sizeof(uint8_t);
		SCSC_TAG_INFO(MXMGT_TRANS, "channel: %s, msg: %s\n", mmtrans_chan_str[chan_id], mmtrans_mm_msg_str[msg_id]);
		SCSC_TAG_INFO(MXMGT_TRANS, "opt data: 0x%08x\n", (uint32_t)(*data_offset));
		break;
	case MMTRANS_CHAN_ID_SERVICE_MANAGEMENT:
		serv_id = *(dump_addr + sizeof(uint8_t));
		msg_id = *(dump_addr + 2 * sizeof(uint8_t));
		data_offset = dump_addr + 3 * sizeof(uint8_t);
		SCSC_TAG_INFO(MXMGT_TRANS, "channel: %s, msg: %s\n", mmtrans_chan_str[chan_id], mmtrans_sm_msg_str[msg_id]);
		SCSC_TAG_INFO(MXMGT_TRANS, "serv ID: %d, opt data: 0x%08x\n", serv_id, (uint32_t)(*data_offset));
		/* In case of SM_MSG_START_REQ, the optional data means the byte offset value of the write starting point in kernel memory. */
		break;
	case MMTRANS_CHAN_ID_MAXWELL_LOGGING:
		msg_id = *(dump_addr + sizeof(uint8_t));
		msg_arg = *(dump_addr + 2 * sizeof(uint8_t));
		data_offset = dump_addr + 3 * sizeof(uint8_t);
		SCSC_TAG_INFO(MXMGT_TRANS, "channel: %s, msg: %s\n", mmtrans_chan_str[chan_id], logging_msg_str[msg_id]);
		if (msg_id == MM_MXLOGGER_LOGGER_CMD) {
			SCSC_TAG_INFO(MXMGT_TRANS, "arg: %s, reason: %s\n",
						logging_arg_str[msg_arg], (*data_offset) ? "DISABLE_REASON_COLLECTION":"DISABLE_REASON_STOP");
		} else if (msg_id == MM_MXLOGGER_DIRECTION_CMD) {
			SCSC_TAG_INFO(MXMGT_TRANS, "arg: %s, class: %d\n",
						logging_arg_str[msg_arg + 2 * msg_id], (u8)(*data_offset));
		} else if (msg_id == MM_MXLOGGER_CONFIG_CMD) {
			SCSC_TAG_INFO(MXMGT_TRANS, "arg: CONFIG_BASE_ADDR, offset: 0x%08x\n", (s32)(*data_offset));
		} else if (msg_id == MM_MXLOGGER_SYNC_RECORD) {
			SCSC_TAG_INFO(MXMGT_TRANS, "arg: SYNC_INDEX, buffer idx: %d\n", (u8)(*data_offset));
		}
#if defined(CONFIG_CHIPLOGGER_V_2_0)
		else if (msg_id == MM_MXLOGGER_DUMP_BUFFER_RT_CMD) {
			SCSC_TAG_INFO(MXMGT_TRANS, "arg: %s\n", mxlogger_buff_str[(u8)(*data_offset)]);
		}
#endif
		break;
	}
}

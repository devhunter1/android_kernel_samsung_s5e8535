/****************************************************************************
 *
 *       Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 ****************************************************************************/

#include <linux/init.h>
#include <linux/fs.h>
#include <linux/module.h>
#include <linux/firmware.h>
#include <linux/poll.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/interrupt.h>
#include <linux/wait.h>
#include <linux/version.h>
#include <scsc/api/lsmhcp.h>

#include "scsc_mx_module.h"
#include IN_SCSC_SRC(scsc_mx_impl.h)
#include "scsc_lr_wpan_priv.h"
#include "scsc_lr_wpan.h"
#include "scsc_shm.h"

static struct scsc_lr_wpan_service lr_wpan_service;
static struct scsc_common_service *common_service;

static uint8_t write_buffer[SCSC_LR_WPAN_WRITE_BUFFER_SIZE];

#ifdef CONFIG_SCSC_QOS
#define LSMHCP_USED_ENTRIES(write, read, limit) \
		((write) >= (read) ? (write - read) : (limit - read + write))

static void scsc_lr_wpan_qos_update(void)
{
	struct LSMHCP_PROTOCOL *lsmhcp = lr_wpan_service.lsmhcp_protocol;
	int used = LSMHCP_USED_ENTRIES(lsmhcp->header.mailbox_rx_write,
				       lsmhcp->header.mailbox_rx_read,
				       LSMHCP_TRANSFER_RING_SIZE);

	scsc_bt_qos_update(lr_wpan_service.qos, 0, used);
}
#endif

#ifdef CONFIG_SCSC_LOG_COLLECTION
bool scsc_lr_wpan_is_service_started(void)
{
	return lr_wpan_service.service_started;
}
#endif

bool scsc_lr_wpan_recovery_in_progress(void)
{
	return lr_wpan_service.recovery_level != 0;
}

void scsc_lr_wpan_update_btlog_enables(u32 low0, u32 high0,
				       u32 low1, u32 high1)
{
	mutex_lock(lr_wpan_service.start_mutex);

	if (lr_wpan_service.service == NULL)
		goto exit;

	lr_wpan_service.lsmhcp_protocol->header.btlog_enables0_low = low0;
	lr_wpan_service.lsmhcp_protocol->header.btlog_enables0_high = high0;
	lr_wpan_service.lsmhcp_protocol->header.btlog_enables1_low = low1;
	lr_wpan_service.lsmhcp_protocol->header.btlog_enables1_high = high1;

	/* Trigger the interrupt in the mailbox */
	scsc_service_mifintrbit_bit_set(
		lr_wpan_service.service,
		lr_wpan_service.lsmhcp_protocol->header.ap_to_bg_int_src,
		SCSC_MIFINTR_TARGET_WPAN);

exit:
	mutex_unlock(lr_wpan_service.start_mutex);
}

static void scsc_lr_wpan_inc_error_count(void)
{
	int count = atomic_inc_return(&lr_wpan_service.error_count);

	if (count == 1) {
		char *p = kmalloc(SCSC_LR_WPAN_HW_ERROR_LENGTH, GFP_KERNEL);

		if (p) {
			p[0] = SCSC_LR_WPAN_TAG_HW_ERROR; // Tag
			p[1] = 0; // Length
		}
		lr_wpan_service.error_packet = p;

#ifdef CONFIG_SCSC_LOG_COLLECTION
		scsc_log_collector_schedule_collection(
					SCSC_LOG_HOST_BT,
					SCSC_LOG_HOST_BT_REASON_HCI_ERROR);
#endif
	}
}

static void scsc_lr_wpan_interrupt_handler(int irqbit, void *data)
{
	/* Clear interrupt */
	scsc_service_mifintrbit_bit_clear(lr_wpan_service.service, irqbit);

	/* Ensure irq bit is cleared before reading the mailbox indexes */
	mb();

	if (!lr_wpan_service.service_started)
		return;

	/* Wake the reader operation */
	if (lr_wpan_service.lsmhcp_protocol->header.mailbox_rx_read !=
	    lr_wpan_service.lsmhcp_protocol->header.mailbox_rx_write ||
	    atomic_read(&lr_wpan_service.error_count) != 0) {
		if (!wake_lock_active(&lr_wpan_service.read_wake_lock))
			wake_lock(&lr_wpan_service.read_wake_lock);
		wake_up_interruptible(&lr_wpan_service.read_wait);
	}

	/* Wake the writer operation */
	if (lr_wpan_service.lsmhcp_protocol->header.mailbox_tx_write ==
	    lr_wpan_service.lsmhcp_protocol->header.mailbox_tx_read ||
	    atomic_read(&lr_wpan_service.error_count) != 0) {
		if (wake_lock_active(&lr_wpan_service.write_wake_lock))
			wake_unlock(&lr_wpan_service.write_wake_lock);
		wake_up_interruptible(&lr_wpan_service.write_wait);
	}
}

/* Assign firmware/host interrupts */
static int scsc_lr_wpan_shm_init_interrupt(void)
{
	int irq_ret = 0;
	int irq_num = 0;

	/* To-host f/w IRQ allocations and ISR registrations */
	irq_ret = scsc_service_mifintrbit_register_tohost(
						lr_wpan_service.service,
						scsc_lr_wpan_interrupt_handler,
						NULL,
						SCSC_MIFINTR_TARGET_WPAN,
						SCSC_BT_SHM_IRQ_TYPE);
	if (irq_ret < 0)
		return irq_ret;

	lr_wpan_service.lsmhcp_protocol->header.bg_to_ap_int_src = irq_ret;
	lr_wpan_service.irq_mask |= 1 << irq_num++;

	/* From-host f/w IRQ allocations */
	irq_ret = scsc_service_mifintrbit_alloc_fromhost(
						lr_wpan_service.service,
						SCSC_MIFINTR_TARGET_WPAN);
	if (irq_ret < 0)
		return irq_ret;

	lr_wpan_service.lsmhcp_protocol->header.ap_to_bg_int_src = irq_ret;
	lr_wpan_service.irq_mask |= 1 << irq_num++;
	return 0;
}

/* Initialise the shared memory interface */
static int scsc_lr_wpan_shm_init(void)
{
	/* Get kmem pointer to the shared memory ref */
	lr_wpan_service.lsmhcp_protocol =
		scsc_mx_service_mif_addr_to_ptr(lr_wpan_service.service,
						lr_wpan_service.lsmhcp_ref);
	if (lr_wpan_service.lsmhcp_protocol == NULL) {
		LR_WPAN_ERR("couldn't map kmem to shm_ref 0x%08x\n",
			    lr_wpan_service.lsmhcp_ref);
		return -ENOMEM;
	}

	/* Clear the protocol shared memory area */
	memset(lr_wpan_service.lsmhcp_protocol, 0,
	       sizeof(*lr_wpan_service.lsmhcp_protocol));
	lr_wpan_service.lsmhcp_protocol->header.magic_value =
						LSMHCP_PROTOCOL_MAGICVALUE;

	/* Initialise the interrupt handler */
	if (scsc_lr_wpan_shm_init_interrupt() < 0) {
		LR_WPAN_ERR("Failed to register IRQ bits\n");
		return -EIO;
	}

	return 0;
}

/* Terminate the shared memory interface */
static void scsc_lr_wpan_shm_exit(void)
{
	int irq_num = 0;

	if (lr_wpan_service.lsmhcp_protocol == NULL)
		return;

	/* Release IRQs */
	if (lr_wpan_service.irq_mask & (1 << irq_num++))
		scsc_service_mifintrbit_unregister_tohost(
			lr_wpan_service.service,
			lr_wpan_service.lsmhcp_protocol->header.bg_to_ap_int_src,
			SCSC_MIFINTR_TARGET_WPAN);

	if (lr_wpan_service.irq_mask & (1 << irq_num++))
		scsc_service_mifintrbit_free_fromhost(
			lr_wpan_service.service,
			lr_wpan_service.lsmhcp_protocol->header.ap_to_bg_int_src,
			SCSC_MIFINTR_TARGET_WPAN);
}

static u8 scsc_lr_wpan_failure_notification(struct scsc_service_client *client,
					    struct mx_syserr_decode *err)
{
	UNUSED(client);

	LR_WPAN_DBG("Error level %d\n", err->level);
	return err->level;
}

static bool scsc_lr_wpan_stop_on_failure(struct scsc_service_client *client,
					 struct mx_syserr_decode *err)
{
	UNUSED(client);

	LR_WPAN_ERR("Error level %d\n", err->level);

	lr_wpan_service.recovery_level = err->level;

	scsc_lr_wpan_inc_error_count();

	wake_up_interruptible(&lr_wpan_service.read_wait);
	wake_up_interruptible(&lr_wpan_service.write_wait);

	return false;
}

static void scsc_lr_wpan_failure_reset(struct scsc_service_client *client,
				       u8 level, u16 scsc_syserr_code)
{
	UNUSED(client);
	UNUSED(level);
	UNUSED(scsc_syserr_code);

	LR_WPAN_DBG("\n");
	lr_wpan_service.recovery_level = 0;
}

static struct scsc_service_client mx_lr_wpan_client = {
	.failure_notification = scsc_lr_wpan_failure_notification,
	.stop_on_failure_v2 =   scsc_lr_wpan_stop_on_failure,
	.failure_reset_v2 =     scsc_lr_wpan_failure_reset,
};

static int scsc_lr_wpan_service_stop(void)
{
	int ret = scsc_mx_service_stop(lr_wpan_service.service);

	if (ret == 0 || ret == -EPERM)
		return 0;

	LR_WPAN_ERR("scsc_mx_service_stop failed err: %d\n", ret);

	/* Only trigger recovery if the service_stop did not fail because
	   recovery is already in progress */
	if (!scsc_recovery_in_progress() && ret != -EILSEQ)
		scsc_mx_service_service_failed(lr_wpan_service.service,
					       "LR-WPAN service stop failed");

	return ret;
}

static void scsc_lr_wpan_service_structure_cleanup(void)
{
	lr_wpan_service.lsmhcp_protocol = NULL;
	lr_wpan_service.service = NULL;
	lr_wpan_service.write_offset = 0;
	lr_wpan_service.read_offset = 0;
	atomic_set(&lr_wpan_service.error_count, 0);
	lr_wpan_service.irq_mask = 0;
	lr_wpan_service.reading_error_packet = false;
	if (lr_wpan_service.error_packet)
		kfree(lr_wpan_service.error_packet);
	lr_wpan_service.error_packet = NULL;
}

static int scsc_lr_wpan_service_cleanup(void)
{
	int retry, ret = 0;

	LR_WPAN_INFO("\n");

	if (lr_wpan_service.service == NULL)
		return 0;

	if (lr_wpan_service.service_started) {
		lr_wpan_service.service_started = false;
		ret = scsc_lr_wpan_service_stop();

		/* If scsc_lr_wpan_service_stop fails, then let
		   recovery do the rest of the deinit later when
		   the character device is released. */
		if (ret < 0) {
			LR_WPAN_ERR("service stop failed\n");
			return -EIO;
		}
	}

	wake_up_interruptible(&lr_wpan_service.read_wait);
	wake_up_interruptible(&lr_wpan_service.write_wait);

	/* Shut down the shared memory interface */
	scsc_lr_wpan_shm_exit();

#ifdef CONFIG_SCSC_LOG_COLLECTION
	if (!scsc_bt_is_service_started())
		scsc_bt_hcf_collect_free();
#endif

	/* Release the shared memory */
	if (lr_wpan_service.lsmhcp_ref != 0) {
		scsc_mx_service_mifram_free(lr_wpan_service.service,
					    lr_wpan_service.lsmhcp_ref);
		lr_wpan_service.lsmhcp_ref = 0;
	}

	if (lr_wpan_service.bhcd_start_ref != 0) {
		scsc_mx_service_mifram_free(lr_wpan_service.service,
					    lr_wpan_service.bhcd_start_ref);
		lr_wpan_service.bhcd_start_ref = 0;
	}

#ifdef CONFIG_SCSC_QOS
	scsc_bt_qos_service_stop(lr_wpan_service.qos);
	lr_wpan_service.qos = NULL;
#endif

	/* Try to close */
	LR_WPAN_DBG("closing service...\n");
	for (retry = 1; retry <= SCSC_LR_WPAN_SERVICE_CLOSE_RETRY; retry++) {
		ret = scsc_mx_service_close(lr_wpan_service.service);
		if (ret == 0 || ret == -EPERM)
			break;
		msleep(500);
	}

	if (retry <= SCSC_LR_WPAN_SERVICE_CLOSE_RETRY)
		LR_WPAN_DBG("scsc_mx_service_close closed after %d attempts\n",
			    retry);
	else
		LR_WPAN_ERR("scsc_mx_service_close failed %d times\n", retry);

	/* Release write wake lock if held */
	if (wake_lock_active(&lr_wpan_service.write_wake_lock))
		wake_unlock(&lr_wpan_service.write_wake_lock);

	/* Release read wake lock if held */
	if (wake_lock_active(&lr_wpan_service.read_wake_lock))
		wake_unlock(&lr_wpan_service.read_wake_lock);

	scsc_lr_wpan_service_structure_cleanup();

	LR_WPAN_DBG("complete\n");
	return 0;
}

static int scsc_lr_wpan_service_start(void)
{
	int err = 0;
	struct bhcd_boot *boot_data;
	struct bhcd_start *start_data;

	if (scsc_bt_is_service_disabled()) {
		LR_WPAN_WRN("service disabled\n");
		return -EBUSY;
	}

	/* Is recovery in progress? */
	if (scsc_recovery_in_progress()) {
		LR_WPAN_WRN("recovery in progress\n");
		return -EIO;
	}

	/* Has probe been called */
	if (common_service->maxwell_core == NULL) {
		LR_WPAN_WRN("service probe not arrived\n");
		return -EIO;
	}

	err = scsc_bt_get_boot_data(&boot_data);
	if (err)
		goto exit;

	/* Open service - will download FW */
	lr_wpan_service.service = scsc_mx_service_open_boot_data(
						common_service->maxwell_core,
						SCSC_SERVICE_ID_LR_WPAN,
						&mx_lr_wpan_client,
						&err,
						boot_data,
						boot_data->total_length);

	if (lr_wpan_service.service == NULL) {
		LR_WPAN_WRN("LR_WPAN service open failed %d\n", err);
		err = -EIO;
		goto exit;
	}

#ifdef CONFIG_SCSC_LOG_COLLECTION
	if (!scsc_bt_is_service_started())
		scsc_bt_hcf_collect_store(boot_data->config,
					  boot_data->config_tl.length);
#endif

	err = scsc_mx_service_mifram_alloc(lr_wpan_service.service,
					   sizeof(*start_data),
					   &lr_wpan_service.bhcd_start_ref,
					   BSMHCP_ALIGNMENT);
	if (err) {
		LR_WPAN_WRN("mifram alloc failed\n");
		err = -ENOMEM;
		goto exit;
	}

	/* Get shared memory region for the protocol structure */
	err = scsc_mx_service_mifram_alloc(lr_wpan_service.service,
					   sizeof(struct LSMHCP_PROTOCOL),
					   &lr_wpan_service.lsmhcp_ref,
					   BSMHCP_ALIGNMENT);
	if (err) {
		LR_WPAN_WRN("mifram alloc failed\n");
		err = -ENOMEM;
		goto exit;
	}

	/* Map the configuration pointer */
	start_data = (struct bhcd_start *)scsc_mx_service_mif_addr_to_ptr(
					lr_wpan_service.service,
					lr_wpan_service.bhcd_start_ref);
	if (start_data == NULL) {
		LR_WPAN_ERR("couldn't map kmem to bhcd_start_ref 0x%08x\n",
			    (u32)lr_wpan_service.bhcd_start_ref);
		err = -ENOMEM;
		goto exit;
	}

	start_data->total_length_tl.tag = BHCD_TAG_TOTAL_LENGTH;
	start_data->total_length_tl.length = sizeof(start_data->total_length);
	start_data->total_length = sizeof(*start_data);

	start_data->protocol_tl.tag = BHCD_TAG_PROTOCOL;
	start_data->protocol_tl.length = sizeof(start_data->protocol);

	start_data->protocol.offset = lr_wpan_service.lsmhcp_ref;
	start_data->protocol.length = sizeof(struct LSMHCP_PROTOCOL);

	wmb();

	/* Initialise the shared-memory interface */
	err = scsc_lr_wpan_shm_init();
	if (err) {
		LR_WPAN_ERR("scsc_lr_wpan_shm_init err %d\n", err);
		err = -EIO;
		goto exit;
	}

	lr_wpan_service.lsmhcp_protocol->header.btlog_enables0_low =
						boot_data->bt_log_enables[0];
	lr_wpan_service.lsmhcp_protocol->header.btlog_enables0_high =
						boot_data->bt_log_enables[1];
	lr_wpan_service.lsmhcp_protocol->header.btlog_enables1_low =
						boot_data->bt_log_enables[2];
	lr_wpan_service.lsmhcp_protocol->header.btlog_enables1_high =
						boot_data->bt_log_enables[3];

	/* Start service  */
	LR_WPAN_DBG("starting LR-WPAN service\n");
	err = scsc_mx_service_start(lr_wpan_service.service,
				    lr_wpan_service.bhcd_start_ref);
	if (err < 0) {
		LR_WPAN_ERR("scsc_mx_service_start err %d\n", err);
		err = -EIO;
		goto exit;
	}

#ifdef CONFIG_SCSC_QOS
	lr_wpan_service.qos = scsc_bt_qos_service_start(lr_wpan_service.service);
#endif

	LR_WPAN_DBG("LR-WPAN service running\n");
	lr_wpan_service.service_started = true;

exit:
	kfree(boot_data);

	if (err < 0)
		scsc_lr_wpan_service_cleanup();

	return err;
}

static int scsc_lr_wpan_open(struct inode *inode, struct file *file)
{
	int ret = 0;

	LR_WPAN_INFO("lr_wpan_users=%u\n", atomic_read(&lr_wpan_service.users));

	mutex_lock(lr_wpan_service.start_mutex);
	wake_lock(&lr_wpan_service.service_wake_lock);

	if (atomic_inc_return(&lr_wpan_service.users) > 1)
		goto out;

	ret = scsc_lr_wpan_service_start();

	if (ret)
		atomic_dec(&lr_wpan_service.users);

out:
	wake_unlock(&lr_wpan_service.service_wake_lock);
	mutex_unlock(lr_wpan_service.start_mutex);

	LR_WPAN_INFO("done. ret=%d\n", ret);

	return ret;
}

static int scsc_lr_wpan_release(struct inode *inode, struct file *file)
{
	LR_WPAN_INFO("lr_wpan_users=%d\n", atomic_read(&lr_wpan_service.users));

	if (!atomic_dec_and_test(&lr_wpan_service.users))
		goto out;

	mutex_lock(lr_wpan_service.start_mutex);
	wake_lock(&lr_wpan_service.service_wake_lock);

	if (lr_wpan_service.service_started)
		scsc_lr_wpan_service_cleanup();

	wake_unlock(&lr_wpan_service.service_wake_lock);
	mutex_unlock(lr_wpan_service.start_mutex);

out:
	LR_WPAN_INFO("done.\n");

	return 0;
}

static void scsc_lr_wpan_update_mailbox_rx_read(uint32_t mailbox_rx_read_old)
{
	if (mailbox_rx_read_old ==
	    lr_wpan_service.lsmhcp_protocol->header.mailbox_rx_read)
	    return; /* Nothing changed */

	/* Ensure the data is updating correctly in memory */
	wmb();

	/* If anything was read, generate the appropriate interrupt */
	scsc_service_mifintrbit_bit_set(lr_wpan_service.service,
		lr_wpan_service.lsmhcp_protocol->header.ap_to_bg_int_src,
		SCSC_MIFINTR_TARGET_WPAN);
}

static bool scsc_lr_wpan_rx_data_available(void)
{
	struct LSMHCP_PROTOCOL *lsmhcp_protocol = lr_wpan_service.lsmhcp_protocol;
	uint32_t rx_read = lsmhcp_protocol->header.mailbox_rx_read;
	uint32_t rx_write = lsmhcp_protocol->header.mailbox_rx_write;

	if (atomic_read(&lr_wpan_service.error_count) != 0)
		return true;

	return rx_read != rx_write;
}

static ssize_t scsc_lr_wpan_wait_for_data(void)
{
	ssize_t ret = wait_event_interruptible(lr_wpan_service.read_wait,
					       scsc_lr_wpan_rx_data_available());

	if (ret < 0)
		return ret;

	return atomic_read(&lr_wpan_service.error_count) == 0 ? 0 : -EIO;
}

static ssize_t scsc_lr_wpan_copy_to_user(char __user *dst,
					 char *src, size_t len)
{
	ssize_t ret = 0;

#ifdef CONFIG_SCSC_BT_KUNIT_TEST
	memcpy(dst, &src[lr_wpan_service.read_offset], len);
#else
	ret = copy_to_user(dst, &src[lr_wpan_service.read_offset], len);
#endif

	if (ret > 0)
		return -EFAULT;

	lr_wpan_service.read_offset += len;
	return ret;
}

static ssize_t scsc_lr_wpan_read_error_packet(char __user *buf, size_t len)
{
	size_t length;
	char *error_packet = lr_wpan_service.error_packet;

	length = SCSC_LR_WPAN_HW_ERROR_LENGTH - lr_wpan_service.read_offset;
	length = min(len, length);

	if (scsc_lr_wpan_copy_to_user(buf, error_packet, length) < 0)
		return -EFAULT;

	if (SCSC_LR_WPAN_HW_ERROR_LENGTH == lr_wpan_service.read_offset) {
		lr_wpan_service.read_offset = 0;
		kfree(lr_wpan_service.error_packet);
		lr_wpan_service.error_packet = NULL;
	} else
		lr_wpan_service.reading_error_packet = true;

	return length;
}

static ssize_t scsc_lr_wpan_read_data(char __user *buf, size_t len)
{
	size_t length;
	struct LSMHCP_PROTOCOL *lsmhcp_protocol = lr_wpan_service.lsmhcp_protocol;
	uint32_t rx_read = lsmhcp_protocol->header.mailbox_rx_read;
	uint32_t rx_write = lsmhcp_protocol->header.mailbox_rx_write;
	struct LSMHCP_TD_DATA *td = &lsmhcp_protocol->rx_transfer_ring[rx_read];

	/* Index out of bounds check */
	if (rx_read >= LSMHCP_TRANSFER_RING_SIZE ||
	    rx_write >= LSMHCP_TRANSFER_RING_SIZE) {
		LR_WPAN_ERR("Index out of bounds (rx_read=%u rx_write=%u)\n",
			    rx_read, rx_write);
		scsc_lr_wpan_inc_error_count();
		return -EIO;
	}

	if (lr_wpan_service.read_offset >= td->length) {
		LR_WPAN_ERR("Not enough data (read_offset %lu data length %u)\n",
			    lr_wpan_service.read_offset, td->length);
		scsc_lr_wpan_inc_error_count();
		return -EIO;
	}

	length = min(len, td->length - lr_wpan_service.read_offset);
	if (scsc_lr_wpan_copy_to_user(buf, td->data, length) < 0)
		return -EFAULT;

	if (td->length == lr_wpan_service.read_offset) {
		lr_wpan_service.read_offset = 0;
		LSMHCP_INCREASE_INDEX(lsmhcp_protocol->header.mailbox_rx_read,
				      LSMHCP_TRANSFER_RING_SIZE);
	}

	return length;
}

static ssize_t scsc_lr_wpan_read(struct file *file, char __user *buf,
				 size_t len, loff_t *offset)
{
	size_t consumed = 0;
	ssize_t ret = 0;
	bool error_packet_read = false;
	uint32_t rx_read_old;

	if (buf == NULL)
		return -EINVAL;

	/* Special handling in case read is called after service has closed */
	if (!lr_wpan_service.service_started)
		return -EIO;

	/* Only 1 reader is allowed */
	if (atomic_inc_return(&lr_wpan_service.readers) != 1) {
		atomic_dec(&lr_wpan_service.readers);
		return -EBUSY;
	}

	rx_read_old = lr_wpan_service.lsmhcp_protocol->header.mailbox_rx_read;
	while (consumed < len && ret == 0 && error_packet_read == false) {
		if (atomic_read(&lr_wpan_service.error_count) != 0 &&
		    lr_wpan_service.error_packet == NULL) {
			ret = -EIO;
			break;
		}

		if (!scsc_lr_wpan_rx_data_available()) {
			if (consumed > 0)
				/* Return what has been read so far */
				break;
			else if (file->f_flags & O_NONBLOCK) {
				ret = -EAGAIN;
				break;
			}

			/* Notify FW if anything has changed with
			   mailbox_rx_read */
			scsc_lr_wpan_update_mailbox_rx_read(rx_read_old);

			LR_WPAN_DBG("Waiting for data...\n");
			ret = scsc_lr_wpan_wait_for_data();

			if (ret && lr_wpan_service.error_packet == NULL)
				break;
		}

		if (lr_wpan_service.error_packet &&
		    (lr_wpan_service.read_offset == 0 ||
		     lr_wpan_service.reading_error_packet)) {
			ret = scsc_lr_wpan_read_error_packet(&buf[consumed],
							     len - consumed);
			error_packet_read = ret == SCSC_LR_WPAN_HW_ERROR_LENGTH;
		} else
			ret = scsc_lr_wpan_read_data(&buf[consumed],
						     len - consumed);
		if (ret > 0) {
			consumed += ret;
			ret = 0;
		}
	}

#ifdef CONFIG_SCSC_QOS
	scsc_lr_wpan_qos_update();
#endif

	if (ret < 0 && ret != -EAGAIN)
		goto out;

	/* Notify FW if anything has changed with mailbox_rx_read*/
	scsc_lr_wpan_update_mailbox_rx_read(rx_read_old);

	/* If no more data is available then unlock the wake lock */
	if (!scsc_lr_wpan_rx_data_available() &&
	    wake_lock_active(&lr_wpan_service.read_wake_lock))
		wake_unlock(&lr_wpan_service.read_wake_lock);

out:
	/* Decrease the readers counter */
	atomic_dec(&lr_wpan_service.readers);

	/* Only return -EAGAIN if nothing was consumed */
	if (ret == -EAGAIN && consumed != 0)
		ret = 0;

	return ret == 0 ? consumed : ret;
}

static ssize_t scsc_lr_wpan_write_data_to_tr(const uint8_t *data, uint16_t len)
{
	struct LSMHCP_PROTOCOL *lsmhcp_protocol = lr_wpan_service.lsmhcp_protocol;
	uint32_t tx_read = lsmhcp_protocol->header.mailbox_tx_read;
	uint32_t tx_write = lsmhcp_protocol->header.mailbox_tx_write;

	struct LSMHCP_TD_DATA *td = &lsmhcp_protocol->tx_transfer_ring[tx_write];

	/* Index out of bounds check */
	if (tx_read >= LSMHCP_TRANSFER_RING_SIZE ||
	    tx_write >= LSMHCP_TRANSFER_RING_SIZE) {
		LR_WPAN_ERR("Index out of bounds (tx_read=%u, tx_write=%u)\n",
			    tx_read, tx_write);
		scsc_lr_wpan_inc_error_count();
		return -EIO;
	}

	/* Does the transfer ring have room for an entry */
	if (!LSMHCP_HAS_ROOM(tx_write, tx_read, LSMHCP_TRANSFER_RING_SIZE))
		return 0;

	/* Fill the transfer descriptor with the data */
	memcpy(td->data, data, len);
	td->length = len;

	/* Ensure the wake lock is acquired */
	if (!wake_lock_active(&lr_wpan_service.write_wake_lock))
		wake_lock(&lr_wpan_service.write_wake_lock);

	/* Increase the write pointer */
	LSMHCP_INCREASE_INDEX(tx_write, LSMHCP_TRANSFER_RING_SIZE);
	lsmhcp_protocol->header.mailbox_tx_write = tx_write;

	/* Memory barrier to ensure out-of-order execution is completed */
	wmb();

	/* Trigger the interrupt in the mailbox */
	scsc_service_mifintrbit_bit_set(lr_wpan_service.service,
					lsmhcp_protocol->header.ap_to_bg_int_src,
					SCSC_MIFINTR_TARGET_WPAN);

	return len;
}

static bool scsc_lr_wpan_tx_room_available(void)
{
	struct LSMHCP_PROTOCOL *lsmhcp_protocol = lr_wpan_service.lsmhcp_protocol;
	uint32_t tx_read = lsmhcp_protocol->header.mailbox_tx_read;
	uint32_t tx_write = lsmhcp_protocol->header.mailbox_tx_write;

	if (atomic_read(&lr_wpan_service.error_count) != 0)
		return true;

	return LSMHCP_HAS_ROOM(tx_write, tx_read, LSMHCP_TRANSFER_RING_SIZE);
}

static ssize_t scsc_lr_wpan_wait_free_space(void)
{
	ssize_t ret = wait_event_interruptible(lr_wpan_service.write_wait,
					       scsc_lr_wpan_tx_room_available());
	if (ret < 0)
		return ret;

	return atomic_read(&lr_wpan_service.error_count) == 0 ? 0 : -EIO;
}

static ssize_t scsc_lr_wpan_write_data(size_t length,
				       size_t *write_offset,
				       size_t *written, // User data consumed
				       bool non_block)
{
	ssize_t ret = 0;
	size_t val_len;
	size_t packet_len;
	size_t read_offset = 0; // Read from temp write buffer
	size_t wr_offset = *write_offset; // Data written to temp write buffer

	while (read_offset < wr_offset) {
		/* Enough data for reading the header */
		if ((wr_offset - read_offset) < LR_WPAN_HEADER_SIZE)
			break;

		/* Extract length */
		val_len = write_buffer[read_offset + LR_WPAN_LENGTH_OFFSET];

		packet_len = val_len + LR_WPAN_HEADER_SIZE;
		if (packet_len > LSMHCP_BUFFER_SIZE) {
			ret = -EFBIG;
			break;
		}

		/* Is a complete packet available */
		if ((packet_len + read_offset) > wr_offset)
			break;

		/* Transfer the packet to the transfer ring */
		ret = scsc_lr_wpan_write_data_to_tr(&write_buffer[read_offset],
						    packet_len);
		if (ret < 0)
			break;
		else if (ret == 0) {
			if (non_block) {
				/* Consume everything except one byte for having
				   the application retry again. It is possible
				   that this function will be called with length
				   set to 0, if there is no room in the temp
				   write_buffer. The assumption is that the
				   application will try and write the remaining
				   byte, else the remaining bytes in the temp
				   write_buffer will not be written to the TR */
				if (length > 0) {
					*written += length - 1;
					wr_offset -= 1;
				}
				ret = -EAGAIN;
				break;
			}

			LR_WPAN_DBG("Waiting for free space...\n");
			ret = scsc_lr_wpan_wait_free_space();
			if (ret)
				return -EIO;
		} else
			read_offset += packet_len;
	}

	if (ret < 0 && ret != -EAGAIN)
		return ret;

	/* Move data to the beginning of the temp buffer for always having the
	   first byte in write_buffer as the first byte of a new packet.
	   read_offset is only updated if an entire packet has been written
	   to a Transfer ring */
	if (read_offset > 0) {
		wr_offset -= read_offset;
		memmove(write_buffer, &write_buffer[read_offset], wr_offset);
		if (ret != -EAGAIN)
			ret = read_offset;
	}

	if (ret != -EAGAIN)
		*written += length; // Everything has been consumed

	*write_offset = wr_offset;
	return ret;
}

static ssize_t scsc_lr_wpan_write(struct file *file, const char __user *buf,
				  size_t count, loff_t *offset)
{
	size_t  length;
	ssize_t written = 0; // How much of the user data has been consumed
	ssize_t ret;
	size_t write_offset; // Write offset into the temp write buffer

	if (buf == NULL)
		return -EINVAL;

	/* Special handling in case write is called after service has closed */
	if (!lr_wpan_service.service_started)
		return -EIO;

	/* Only 1 writer is allowed */
	if (atomic_inc_return(&lr_wpan_service.writers) > 1) {
		atomic_dec(&lr_wpan_service.writers);
		return -EBUSY;
	}

	write_offset = lr_wpan_service.write_offset;

	while (written < count) {
		if (atomic_read(&lr_wpan_service.error_count) != 0) {
			ret = -EIO;
			break;
		}

		length = min(count - written,
			     sizeof(write_buffer) - write_offset);

		/* Is there room in the temp buffer */
		if (length == 0) {
			if (file->f_flags & O_NONBLOCK) {
				ret = -EAGAIN;
				break;
			}

			/* The temp buffer can only be full if there is
			   no room in the transfer ring.
			   Wait for room in the transfer ring,
			   which will make room in the temp buffer in
			   scsc_lr_wpan_write_data() */
			LR_WPAN_DBG("Waiting for free space...\n");
			ret = scsc_lr_wpan_wait_free_space();
			if (ret)
				break;
		} else {
#ifdef CONFIG_SCSC_BT_KUNIT_TEST
			memcpy(&write_buffer[write_offset],
			       &buf[written],
			       length);
#else
			/* Copy the userspace data to the target buffer */
			if (copy_from_user(&write_buffer[write_offset],
					   &buf[written],
					   length) != 0) {
				LR_WPAN_ERR("copy_from_user failed:%zu\n", ret);
				ret = -EFAULT;
				break;
			}
#endif
			write_offset += length;
		}

		ret = scsc_lr_wpan_write_data(length,
					      &write_offset,
					      &written,
					      file->f_flags & O_NONBLOCK);
		if (ret <= 0)
			break;

		ret = 0;
	}

	/* Only return -EAGAIN if nothing was written */
	if (ret == -EAGAIN && written != 0)
		ret = 0;

	/* Only update write offset if everything went well */
	if (ret == 0 && atomic_read(&lr_wpan_service.error_count) == 0)
		lr_wpan_service.write_offset = write_offset;

	/* Decrease the writers counter */
	atomic_dec(&lr_wpan_service.writers);

	return ret == 0 ? written : ret;
}

static unsigned int scsc_lr_wpan_poll(struct file *file, poll_table *wait)
{
	unsigned int ret = 0;

	LR_WPAN_INFO("\n");

	if (!lr_wpan_service.service_started)
		return POLLERR;

	if (atomic_read(&lr_wpan_service.error_count) != 0)
		return POLLERR;

	poll_wait(file, &lr_wpan_service.read_wait, wait);

	if (scsc_lr_wpan_rx_data_available())
		ret |= POLLIN | POLLRDNORM;

	if (scsc_lr_wpan_tx_room_available())
		ret |= POLLOUT | POLLWRNORM;

	return ret;
}

static const struct file_operations scsc_lr_wpan_fops = {
	.owner            = THIS_MODULE,
	.open             = scsc_lr_wpan_open,
	.release          = scsc_lr_wpan_release,
	.read             = scsc_lr_wpan_read,
	.write            = scsc_lr_wpan_write,
	.poll             = scsc_lr_wpan_poll,
};

/* A new MX instance is available */
static void scsc_lr_wpan_service_probe(struct scsc_mx_module_client *module_client,
					struct scsc_mx *mx,
					enum scsc_module_client_reason reason)
{
	LR_WPAN_INFO("LR-WPAN driver probe (%s %p) reason: %d\n",
		     module_client->name, mx, reason);

	if (reason == SCSC_MODULE_CLIENT_REASON_HW_PROBE ||
	    reason == SCSC_MODULE_CLIENT_REASON_RECOVERY ||
	    reason == SCSC_MODULE_CLIENT_REASON_RECOVERY_WPAN) {
		mutex_lock(lr_wpan_service.start_mutex);
		lr_wpan_service.mxdevice = scsc_mx_get_device(mx);
		get_device(lr_wpan_service.mxdevice);
		common_service->maxwell_core = mx;
		mutex_unlock(lr_wpan_service.start_mutex);
	}
}

/* The MX instance is now unavailable */
static void scsc_lr_wpan_service_remove(struct scsc_mx_module_client *module_client,
					struct scsc_mx *mx,
					enum scsc_module_client_reason reason)
{
	LR_WPAN_INFO("LR-WPAN driver remove (%s %p) reason: %d\n",
		     module_client->name, mx, reason);

	if (reason == SCSC_MODULE_CLIENT_REASON_HW_REMOVE ||
	    reason == SCSC_MODULE_CLIENT_REASON_RECOVERY ||
	    reason == SCSC_MODULE_CLIENT_REASON_RECOVERY_WPAN) {
		mutex_lock(lr_wpan_service.start_mutex);
		put_device(lr_wpan_service.mxdevice);
		lr_wpan_service.mxdevice = NULL;
		common_service->maxwell_core = NULL;
		mutex_unlock(lr_wpan_service.start_mutex);
	}
}

/* LR-WPAN service driver registration interface */
static struct scsc_mx_module_client lr_wpan_driver = {
	.name = "LR-WPAN driver",
	.probe = scsc_lr_wpan_service_probe,
	.remove = scsc_lr_wpan_service_remove,
};

int __init scsc_lr_wpan_module_init(struct scsc_common_service *service,
				    struct mutex *lock)
{
	int ret;
	LR_WPAN_INFO("\n");

	common_service = service;
	memset(&lr_wpan_service, 0, sizeof(lr_wpan_service));
	lr_wpan_service.start_mutex = lock;

	init_waitqueue_head(&lr_wpan_service.read_wait);
	init_waitqueue_head(&lr_wpan_service.write_wait);

#if (LINUX_VERSION_CODE < KERNEL_VERSION(5, 4, 0))
	wake_lock_init(&lr_wpan_service.read_wake_lock,
		       WAKE_LOCK_SUSPEND,
		       "lr_wpan_read_wake_lock");
	wake_lock_init(&lr_wpan_service.write_wake_lock,
		       WAKE_LOCK_SUSPEND,
		       "lr_wpan_write_wake_lock");
	wake_lock_init(&lr_wpan_service.service_wake_lock,
		       WAKE_LOCK_SUSPEND,
		       "lr_wpan_service_wake_lock");
#else
	wake_lock_init(NULL, &lr_wpan_service.read_wake_lock.ws,
		       "lr_wpan_read_wake_lock");
	wake_lock_init(NULL, &lr_wpan_service.write_wake_lock.ws,
		       "lr_wpan_write_wake_lock");
	wake_lock_init(NULL, &lr_wpan_service.service_wake_lock.ws,
		       "lr_wpan_service_wake_lock");
#endif

	ret = alloc_chrdev_region(&lr_wpan_service.dev, 0, SCSC_TTY_MINORS,
				  SCSC_LR_WPAN_DEVICE_NAME);
	if (ret) {
		LR_WPAN_ERR("error alloc_chrdev_region %d\n", ret);
		return ret;
	}

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(6, 6, 0))
	lr_wpan_service.class = class_create(SCSC_LR_WPAN_DEVICE_NAME);
#else
	lr_wpan_service.class = class_create(THIS_MODULE,
					     SCSC_LR_WPAN_DEVICE_NAME);
#endif
	if (IS_ERR(lr_wpan_service.class)) {
		ret = PTR_ERR(lr_wpan_service.class);
		goto error_class;
	}

	cdev_init(&lr_wpan_service.cdev, &scsc_lr_wpan_fops);
	ret = cdev_add(&lr_wpan_service.cdev,
		       MKDEV(MAJOR(lr_wpan_service.dev), MINOR(0)), 1);

	if (ret) {
		goto error_cdev_add;
	}

	lr_wpan_service.device = device_create(lr_wpan_service.class, NULL,
					       lr_wpan_service.cdev.dev,
					       NULL, SCSC_LR_WPAN_DEVICE_NAME);
	if (IS_ERR(lr_wpan_service.device)) {
		ret = PTR_ERR(lr_wpan_service.device);
		goto error_device_create;
	}

	/* Register with MX manager */
	scsc_mx_module_register_client_module(&lr_wpan_driver);

	return 0;

error_device_create:
	cdev_del(&lr_wpan_service.cdev);
	lr_wpan_service.cdev.dev = 0;

error_cdev_add:
	class_destroy(lr_wpan_service.class);

error_class:
	unregister_chrdev_region(lr_wpan_service.dev, SCSC_TTY_MINORS);

	LR_WPAN_ERR("error create lr_wpan device\n");
	return ret;
}

void __exit scsc_lr_wpan_module_exit(void)
{
	LR_WPAN_INFO("\n");

	wake_lock_destroy(&lr_wpan_service.write_wake_lock);
	wake_lock_destroy(&lr_wpan_service.read_wake_lock);
	wake_lock_destroy(&lr_wpan_service.service_wake_lock);

	/* Unregister with MX manager */
	scsc_mx_module_unregister_client_module(&lr_wpan_driver);

	device_destroy(lr_wpan_service.class, lr_wpan_service.cdev.dev);
	class_destroy(lr_wpan_service.class);
	cdev_del(&lr_wpan_service.cdev);
	unregister_chrdev_region(lr_wpan_service.dev, SCSC_TTY_MINORS);

	common_service = NULL;

	LR_WPAN_INFO("exit, module unloaded\n");
}

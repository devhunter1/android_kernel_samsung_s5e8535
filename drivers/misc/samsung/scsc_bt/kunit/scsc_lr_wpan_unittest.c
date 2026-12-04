/******************************************************************************
 *                                                                            *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd. All rights reserved       *
 *                                                                            *
 * Bluetooth Driver Unittest for KUNIT                                        *
 *                                                                            *
 ******************************************************************************/
#include <kunit/test.h>
#include "test_helper_wait.h"
#include <scsc/scsc_logring.h>

/******************************************************************************
 * Fake tricks
 ******************************************************************************/
#include "fake.h"
#include <linux/firmware.h>
#include <scsc/scsc_mifram.h>

#define TD_LENGTH 100
#define DATA_LEN 2000
#define	DATA_VALUE_LEN 125
#define DATA_PACKET_LEN (LR_WPAN_HEADER_SIZE + DATA_VALUE_LEN)

static DEFINE_MUTEX(fake_bt_start_mutex);
static struct scsc_common_service fake_common_service;
static unsigned int fake_mx;
static int fake_addr;

static char buffer_pool[120000];

/******************************************************************************
 * Test target code
 ******************************************************************************/
#include "../scsc_lr_wpan.c"

/******************************************************************************
 * Common test code
 ******************************************************************************/
static void scsc_lr_wpan_reset_mailbox(void)
{
	lr_wpan_service.lsmhcp_protocol->header.mailbox_tx_write = 0;
	lr_wpan_service.lsmhcp_protocol->header.mailbox_rx_read = 0;
	lr_wpan_service.lsmhcp_protocol->header.mailbox_tx_read = 0;
	lr_wpan_service.lsmhcp_protocol->header.mailbox_rx_write = 0;
}

static void scsc_lr_wpan_reset_td(void)
{
	struct LSMHCP_PROTOCOL *lsmhcp_protocol = lr_wpan_service.lsmhcp_protocol;

	for (int i = 0; i < LSMHCP_TRANSFER_RING_SIZE; i++) {
		lsmhcp_protocol->rx_transfer_ring[i].length = TD_LENGTH;
		lsmhcp_protocol->tx_transfer_ring[i].length = TD_LENGTH;
	}
}

static void scsc_lr_wpan_reset_transfer_information(void)
{
	lr_wpan_service.write_offset = 0;
	lr_wpan_service.read_offset = 0;
}

static int test_scsc_lr_wpan_init(struct kunit *test)
{
	/* Prepare */
	extern struct fake_buffer_pool scsc_mx_fake_buffer_pool;
	fake_buffer_init(&scsc_mx_fake_buffer_pool,
			 buffer_pool,
			 sizeof(buffer_pool));

	extern struct scsc_service *scsc_mx_service_open_boot_data_ret;
	scsc_mx_service_open_boot_data_ret = (struct scsc_service *)&fake_addr;

	KUNIT_EXPECT_EQ(test, 0, scsc_lr_wpan_fops.open(NULL, NULL));
	scsc_lr_wpan_reset_mailbox();
	scsc_lr_wpan_reset_td();
	scsc_lr_wpan_reset_transfer_information();
	return 0;
}

static void test_scsc_lr_wpan_exit(struct kunit *test)
{
	KUNIT_ASSERT_EQ(test, 0, scsc_lr_wpan_fops.release(NULL, NULL));
}

static int test_scsc_lr_wpan_suite_init(struct kunit *test)
{
	/* If common_service is not NULL scsc_lr_wpan_module_init has already
	   been called. common_service is set in scsc_lr_wpan_module_init() and
	   set to NULL in scsc_lr_wpan_module_exit() */
	if (common_service == NULL)
		scsc_lr_wpan_module_init(&fake_common_service,
					 &fake_bt_start_mutex);

	lr_wpan_driver.probe(&lr_wpan_driver,
			     (struct scsc_mx *)&fake_mx,
			     SCSC_MODULE_CLIENT_REASON_HW_PROBE);
	return 0;
}

static void test_scsc_lr_wpan_suite_exit(struct kunit *test)
{
	lr_wpan_driver.remove(&lr_wpan_driver,
			      (struct scsc_mx *)&fake_mx,
			      SCSC_MODULE_CLIENT_REASON_HW_REMOVE);

	if (common_service)
		scsc_lr_wpan_module_exit();
}

/******************************************************************************
 * Test cases
 ******************************************************************************/
static void scsc_lr_wpan_init_exit_test(struct kunit *test)
{
	KUNIT_SUCCEED(test);
}

static void scsc_lr_wpan_update_btlog_enables_test(struct kunit *test)
{
	struct LSMHCP_HEADER *header;
	u32 low0 = 0x1;
	u32 high0 = 0x2;
	u32 low1 = 0x03;
	u32 high1 = 0x4;

	scsc_lr_wpan_update_btlog_enables(low0, high0, low1, high1);
	header = &lr_wpan_service.lsmhcp_protocol->header;
	KUNIT_EXPECT_EQ(test, low0, header->btlog_enables0_low);
	KUNIT_EXPECT_EQ(test, high0, header->btlog_enables0_high);
	KUNIT_EXPECT_EQ(test, low1, header->btlog_enables1_low);
	KUNIT_EXPECT_EQ(test, high1, header->btlog_enables1_high);

	KUNIT_SUCCEED(test);
}

static void scsc_lr_wpan_service_start_fails_test(struct kunit *test)
{
	extern struct scsc_service *scsc_mx_service_open_boot_data_ret;
	extern int scsc_mx_service_mifram_alloc_ret;
	extern int scsc_mx_service_mif_addr_to_ptr_error_after_call_times;
	extern void *scsc_mx_service_mif_addr_to_ptr_ret;
	extern int scsc_mx_service_start_ret;

	test_scsc_lr_wpan_exit(test);

	kunit_info(test, "Recovery in progress\n");
	lr_wpan_service.recovery_level = 1;
	KUNIT_EXPECT_EQ(test, -EIO, scsc_lr_wpan_fops.open(NULL, NULL));
	lr_wpan_service.recovery_level = 0;

	kunit_info(test, "Probe not called\n");
	common_service->maxwell_core = NULL;
	KUNIT_EXPECT_EQ(test, -EIO, scsc_lr_wpan_fops.open(NULL, NULL));
	common_service->maxwell_core = (struct scsc_mx *)&fake_mx;

	kunit_info(test, "scsc_mx_service_open_boot_data fails\n");
	scsc_mx_service_open_boot_data_ret = 0;
	KUNIT_EXPECT_EQ(test, -EIO, scsc_lr_wpan_fops.open(NULL, NULL));
	scsc_mx_service_open_boot_data_ret = (struct scsc_service *)&fake_addr;

	kunit_info(test, "scsc_mx_service_mifram_alloc fails\n");
	scsc_mx_service_mifram_alloc_ret = 1;
	KUNIT_EXPECT_EQ(test, -ENOMEM, scsc_lr_wpan_fops.open(NULL, NULL));
	scsc_mx_service_mifram_alloc_ret = 0;

	kunit_info(test, "scsc_mx_service_mif_addr_to_ptr fails\n");
	scsc_mx_service_mif_addr_to_ptr_error_after_call_times = 1;
	scsc_mx_service_mif_addr_to_ptr_ret = NULL;
	KUNIT_EXPECT_EQ(test, -ENOMEM, scsc_lr_wpan_fops.open(NULL, NULL));

	kunit_info(test, "scsc_mx_service_start fails\n");
	scsc_mx_service_start_ret = -EFAULT;
	KUNIT_EXPECT_EQ(test, -EIO, scsc_lr_wpan_fops.open(NULL, NULL));
	scsc_mx_service_start_ret = 0;

	test_scsc_lr_wpan_init(test);
	KUNIT_SUCCEED(test);
}

static void scsc_lr_wpan_service_stop_fails_test(struct kunit *test)
{
	extern int scsc_mx_service_stop_ret;

	kunit_info(test, "scsc_mx_service_stop fails\n");
	scsc_mx_service_stop_ret = -EFAULT;
	KUNIT_EXPECT_EQ(test, 0, scsc_lr_wpan_fops.release(NULL, NULL));
	scsc_mx_service_stop_ret = 0;

	test_scsc_lr_wpan_init(test);
	KUNIT_SUCCEED(test);
}

static void call_stop_on_failure(void)
{
	struct mx_syserr_decode err;
	err.level = 1;

	mx_lr_wpan_client.stop_on_failure_v2(NULL, &err);
}

static void scsc_lr_wpan_failure_test(struct kunit *test)
{
	struct file *file = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	char *buf = kunit_kzalloc(test, DATA_LEN, GFP_USER);
	size_t len = DATA_LEN;
	loff_t offset = 0;
	struct mx_syserr_decode err;

	test_helper_wait_init(test);

	kunit_info(test, "Testing failure_notification\n");
	err.level = 1;
	KUNIT_EXPECT_EQ(test, err.level,
			mx_lr_wpan_client.failure_notification(NULL, &err));

	kunit_info(test, "Testing call_stop_on_failure with blocking read\n");
	test_helper_call_function_after_ms(NULL, 100, call_stop_on_failure);
	KUNIT_EXPECT_EQ(test, SCSC_LR_WPAN_HW_ERROR_LENGTH,
			scsc_lr_wpan_fops.read(file, buf, DATA_LEN, &offset));
	KUNIT_EXPECT_EQ(test, err.level, lr_wpan_service.recovery_level);
	KUNIT_EXPECT_EQ(test, 1, atomic_read(&lr_wpan_service.error_count));
	KUNIT_EXPECT_NULL(test, lr_wpan_service.error_packet);
	KUNIT_EXPECT_EQ(test, -EIO,
			scsc_lr_wpan_fops.read(file, buf, DATA_LEN, &offset));
	atomic_set(&lr_wpan_service.error_count, 0);
	lr_wpan_service.recovery_level = 0;

	kunit_info(test, "Testing call_stop_on_failure with blocking write\n");
	lr_wpan_service.write_offset = SCSC_LR_WPAN_WRITE_BUFFER_SIZE;
	test_helper_call_function_after_ms(NULL, 100, call_stop_on_failure);
	KUNIT_EXPECT_EQ(test, -EIO,
			scsc_lr_wpan_fops.write(file, buf, DATA_LEN, &offset));
	KUNIT_EXPECT_EQ(test, err.level, lr_wpan_service.recovery_level);
	KUNIT_EXPECT_EQ(test, 1, atomic_read(&lr_wpan_service.error_count));
	KUNIT_EXPECT_NOT_NULL(test, lr_wpan_service.error_packet);
	lr_wpan_service.write_offset = 0;
	if (lr_wpan_service.error_packet) {
		kfree(lr_wpan_service.error_packet);
		lr_wpan_service.error_packet = NULL;
	}

	kunit_info(test, "Testing failure_reset_v2\n");
	mx_lr_wpan_client.failure_reset_v2(NULL, 0, 0);
	KUNIT_EXPECT_EQ(test, 0, lr_wpan_service.recovery_level);

	atomic_set(&lr_wpan_service.error_count, 0);
	kunit_kfree(test, buf);
	kunit_kfree(test, file);
	test_helper_wait_deinit();
}

static void scsc_lr_wpan_poll_test(struct kunit *test)
{
	struct file *file = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);

	kunit_info(test, "Service not started\n");
	lr_wpan_service.service_started = false;
	KUNIT_EXPECT_EQ(test, POLLERR, (int)scsc_lr_wpan_fops.poll(file, NULL));
	lr_wpan_service.service_started = true;

	kunit_info(test, "Error count set\n");
	atomic_inc(&lr_wpan_service.error_count);
	KUNIT_EXPECT_EQ(test, POLLERR, (int)scsc_lr_wpan_fops.poll(file, NULL));
	atomic_set(&lr_wpan_service.error_count, 0);

	kunit_info(test, "Transfer ring: TX is empty, RX is empty\n");
	KUNIT_EXPECT_EQ(test, POLLOUT | POLLWRNORM,
			(int)scsc_lr_wpan_fops.poll(file, NULL));

	kunit_info(test, "Transfer ring TX is empty, RX is not empty\n");
	lr_wpan_service.lsmhcp_protocol->header.mailbox_rx_read = 1;
	KUNIT_EXPECT_EQ(test, POLLOUT | POLLWRNORM | POLLIN | POLLRDNORM,
			(int)scsc_lr_wpan_fops.poll(file, NULL));
	scsc_lr_wpan_reset_mailbox();

	kunit_info(test, "Transfer ring TX is full, RX is empty\n");
	lr_wpan_service.lsmhcp_protocol->header.mailbox_tx_read = 1;
	KUNIT_EXPECT_EQ(test, 0, (int)scsc_lr_wpan_fops.poll(file, NULL));
	scsc_lr_wpan_reset_mailbox();

	kunit_info(test, "Transfer ring TX is full, RX is not empty\n");
	lr_wpan_service.lsmhcp_protocol->header.mailbox_tx_read = 1;
	lr_wpan_service.lsmhcp_protocol->header.mailbox_rx_read = 1;
	KUNIT_EXPECT_EQ(test, POLLIN | POLLRDNORM,
			(int)scsc_lr_wpan_fops.poll(file, NULL));
	scsc_lr_wpan_reset_mailbox();

	kunit_kfree(test, file);
	KUNIT_SUCCEED(test);
}

static void set_error(void)
{
	atomic_set(&lr_wpan_service.error_count, 1);
	scsc_lr_wpan_interrupt_handler(0, NULL);
}

static void scsc_lr_wpan_read_fails_test(struct kunit *test)
{
	struct LSMHCP_PROTOCOL *lsmhcp_protocol = lr_wpan_service.lsmhcp_protocol;
	struct LSMHCP_TD_DATA *td = &lsmhcp_protocol->rx_transfer_ring[0];

	struct file *file = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	char *buf = kunit_kzalloc(test, DATA_LEN, GFP_USER);
	size_t len = DATA_LEN;
	loff_t offset = 0;
	size_t expected_len;

	test_helper_wait_init(test);

	kunit_info(test, "Input buf invalid\n");
	KUNIT_EXPECT_EQ(test, -EINVAL,
			scsc_lr_wpan_fops.read(file, NULL, DATA_LEN, &offset));

	kunit_info(test, "Service not started\n");
	lr_wpan_service.service_started = false;
	KUNIT_EXPECT_EQ(test, -EIO,
			scsc_lr_wpan_fops.read(file, buf, DATA_LEN, &offset));
	lr_wpan_service.service_started = true;

	kunit_info(test, "Already a reader\n");
	atomic_set(&lr_wpan_service.readers, 1);
	KUNIT_EXPECT_EQ(test, -EBUSY,
			scsc_lr_wpan_fops.read(file, buf, DATA_LEN, &offset));
	atomic_set(&lr_wpan_service.readers, 0);

	kunit_info(test, "Error count is 1 before read\n");
	atomic_set(&lr_wpan_service.error_count, 1);
	KUNIT_EXPECT_EQ(test, -EIO,
			scsc_lr_wpan_fops.read(file, buf, DATA_LEN, &offset));
	atomic_set(&lr_wpan_service.error_count, 0);

	kunit_info(test, "Error count set to 1 when waiting for data\n");
	test_helper_call_function_after_ms(NULL, 100, set_error);
	KUNIT_EXPECT_EQ(test, -EIO,
			scsc_lr_wpan_fops.read(file, buf, DATA_LEN, &offset));
	atomic_set(&lr_wpan_service.error_count, 0);

	test_helper_wait_deinit();
	kunit_kfree(test, file);
	kunit_kfree(test, buf);
	KUNIT_SUCCEED(test);
}

static void add_read_td(void)
{
	lr_wpan_service.lsmhcp_protocol->header.mailbox_rx_write = 1;
	scsc_lr_wpan_interrupt_handler(0, NULL);
}

static void scsc_lr_wpan_read_test(struct kunit *test)
{
	struct LSMHCP_PROTOCOL *lsmhcp_protocol = lr_wpan_service.lsmhcp_protocol;
	struct LSMHCP_TD_DATA *td = &lsmhcp_protocol->rx_transfer_ring[0];

	struct file *file = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	char *buf = kunit_kzalloc(test, DATA_LEN, GFP_USER);
	size_t len = DATA_LEN;
	loff_t offset = 0;
	size_t expected_len;

	test_helper_wait_init(test);

	kunit_info(test, "Read O_NONBLOCK: no data available\n");
	file->f_flags |= O_NONBLOCK;
	KUNIT_EXPECT_EQ(test, -EAGAIN,
			scsc_lr_wpan_fops.read(file, buf, DATA_LEN, &offset));
	file->f_flags &= ~O_NONBLOCK;

	kunit_info(test, "Read O_NONBLOCK: read some data\n");
	expected_len = 100;
	td->length = expected_len;
	file->f_flags |= O_NONBLOCK;
	lr_wpan_service.lsmhcp_protocol->header.mailbox_rx_write = 1;
	KUNIT_EXPECT_EQ(test, expected_len,
			scsc_lr_wpan_fops.read(file, buf, DATA_LEN, &offset));
	file->f_flags &= ~O_NONBLOCK;

	scsc_lr_wpan_reset_mailbox();
	scsc_lr_wpan_reset_td();
	scsc_lr_wpan_reset_transfer_information();

	kunit_info(test, "Read some data of first TD\n");
	expected_len = 10;
	lr_wpan_service.lsmhcp_protocol->header.mailbox_rx_write = 1;
	KUNIT_EXPECT_EQ(test, expected_len,
			scsc_lr_wpan_fops.read(file, buf, expected_len, &offset));
	KUNIT_EXPECT_EQ(test, expected_len, lr_wpan_service.read_offset);
	KUNIT_EXPECT_EQ(test, 0, lsmhcp_protocol->header.mailbox_rx_read);

	kunit_info(test, "Read remaining of first TD\n");
	expected_len = td->length - expected_len;
	KUNIT_EXPECT_EQ(test, expected_len,
			scsc_lr_wpan_fops.read(file, buf, expected_len, &offset));
	KUNIT_EXPECT_EQ(test, 0, lr_wpan_service.read_offset);
	KUNIT_EXPECT_EQ(test, 1, lsmhcp_protocol->header.mailbox_rx_read);

	kunit_info(test, "Read next two TD\n");
	expected_len = td->length * 2;
	lr_wpan_service.lsmhcp_protocol->header.mailbox_rx_write = 3;
	KUNIT_EXPECT_EQ(test, expected_len,
			scsc_lr_wpan_fops.read(file, buf, DATA_LEN, &offset));
	KUNIT_EXPECT_EQ(test, 0, lr_wpan_service.read_offset);
	KUNIT_EXPECT_EQ(test, 3, lsmhcp_protocol->header.mailbox_rx_read);

	scsc_lr_wpan_reset_mailbox();
	scsc_lr_wpan_reset_td();
	scsc_lr_wpan_reset_transfer_information();

	kunit_info(test, "Read blocking: no data available\n");
	expected_len = td->length;
	test_helper_call_function_after_ms(NULL, 100, add_read_td);
	KUNIT_EXPECT_EQ(test, expected_len,
			scsc_lr_wpan_fops.read(file, buf, DATA_LEN, &offset));
	KUNIT_EXPECT_EQ(test, 0, lr_wpan_service.read_offset);
	KUNIT_EXPECT_EQ(test, 1, lsmhcp_protocol->header.mailbox_rx_read);

	test_helper_wait_deinit();
	kunit_kfree(test, file);
	kunit_kfree(test, buf);
	KUNIT_SUCCEED(test);
}

static void scsc_lr_wpan_write_fails_test(struct kunit *test)
{
	struct LSMHCP_PROTOCOL *lsmhcp_protocol = lr_wpan_service.lsmhcp_protocol;
	struct LSMHCP_TD_DATA *td = &lsmhcp_protocol->rx_transfer_ring[0];

	struct file *file = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	char *buf = kunit_kzalloc(test, DATA_LEN, GFP_USER);
	size_t len = DATA_LEN;
	loff_t offset = 0;
	size_t expected_len;

	test_helper_wait_init(test);

	kunit_info(test, "Output buf invalid\n");
	KUNIT_EXPECT_EQ(test, -EINVAL,
			scsc_lr_wpan_fops.write(file, NULL, DATA_LEN, &offset));

	kunit_info(test, "Service not started\n");
	lr_wpan_service.service_started = false;
	KUNIT_EXPECT_EQ(test, -EIO,
			scsc_lr_wpan_fops.write(file, buf, DATA_LEN, &offset));
	lr_wpan_service.service_started = true;

	kunit_info(test, "Already a writer\n");
	atomic_set(&lr_wpan_service.writers, 1);
	KUNIT_EXPECT_EQ(test, -EBUSY,
			scsc_lr_wpan_fops.write(file, buf, DATA_LEN, &offset));
	atomic_set(&lr_wpan_service.writers, 0);

	kunit_info(test, "Error count is to 1 before write\n");
	atomic_set(&lr_wpan_service.error_count, 1);
	KUNIT_EXPECT_EQ(test, -EIO,
			scsc_lr_wpan_fops.write(file, buf, DATA_LEN, &offset));
	atomic_set(&lr_wpan_service.error_count, 0);

	kunit_info(test, "Error count set to 1 when waiting for free space\n");
	lr_wpan_service.write_offset = SCSC_LR_WPAN_WRITE_BUFFER_SIZE;
	lsmhcp_protocol->header.mailbox_tx_read = 1;
	test_helper_call_function_after_ms(NULL, 100, set_error);
	KUNIT_EXPECT_EQ(test, -EIO,
			scsc_lr_wpan_fops.write(file, buf, DATA_LEN, &offset));
	atomic_set(&lr_wpan_service.error_count, 0);
	lr_wpan_service.write_offset = 0;
	lsmhcp_protocol->header.mailbox_tx_read = 0;

	kunit_info(test, "Packet length too large\n");
	buf[LR_WPAN_LENGTH_OFFSET] = 255;
	KUNIT_EXPECT_EQ(test, -EFBIG,
			scsc_lr_wpan_fops.write(file, buf, DATA_PACKET_LEN, &offset));
	buf[LR_WPAN_LENGTH_OFFSET] = DATA_PACKET_LEN;

	scsc_lr_wpan_reset_mailbox();
	scsc_lr_wpan_reset_transfer_information();

	test_helper_wait_deinit();
	kunit_kfree(test, file);
	kunit_kfree(test, buf);
	KUNIT_SUCCEED(test);
}

static void setup_write_data(char *buf)
{
	/* Fill the buffer with valid LR-WPAN packets */
	int count = DATA_LEN / DATA_PACKET_LEN;
	memset(buf, 1, DATA_LEN); // Memset for having Tag and Length set to 1

	for (int i = 0; i < count; i++) {
		buf[i * DATA_PACKET_LEN + 0] = 1; // TAG
		buf[i * DATA_PACKET_LEN + 1] = DATA_VALUE_LEN; // LENGTH
		// Do not fill value as it is not tested
	}
}

static void empty_transfers_ring(void)
{
	lr_wpan_service.lsmhcp_protocol->header.mailbox_tx_read =
			lr_wpan_service.lsmhcp_protocol->header.mailbox_tx_write;
	scsc_lr_wpan_interrupt_handler(0, NULL);
}

static void scsc_lr_wpan_write_test(struct kunit *test)
{
	struct LSMHCP_PROTOCOL *lsmhcp_protocol = lr_wpan_service.lsmhcp_protocol;
	struct LSMHCP_TD_DATA *td = &lsmhcp_protocol->rx_transfer_ring[0];

	struct file *file = kunit_kzalloc(test, sizeof(struct file), GFP_KERNEL);
	char *buf = kunit_kzalloc(test, DATA_LEN, GFP_USER);
	loff_t loffset = 0;
	size_t write_len;
	size_t offset = 0;
	size_t expected_write_offset = 0;

	setup_write_data(buf);

	test_helper_wait_init(test);

	kunit_info(test, "Count set to 0\n");
	KUNIT_EXPECT_EQ(test, 0,
			scsc_lr_wpan_fops.write(file, buf, 0, &loffset));

	kunit_info(test, "Writes 1 packet\n");
	write_len = DATA_PACKET_LEN;
	KUNIT_EXPECT_EQ(test, write_len,
			scsc_lr_wpan_fops.write(file, &buf[offset], write_len, &loffset));
	offset += write_len;
	expected_write_offset = 0;
	KUNIT_EXPECT_EQ(test, 0, lsmhcp_protocol->header.mailbox_tx_read);
	KUNIT_EXPECT_EQ(test, 1, lsmhcp_protocol->header.mailbox_tx_write);
	KUNIT_EXPECT_EQ(test, expected_write_offset, lr_wpan_service.write_offset);
	kunit_info(test, "  FW reads 1 packet\n");
	lsmhcp_protocol->header.mailbox_tx_read = 1;
	scsc_lr_wpan_interrupt_handler(0, NULL);
	KUNIT_EXPECT_EQ(test, 1, lsmhcp_protocol->header.mailbox_tx_read);
	KUNIT_EXPECT_EQ(test, 1, lsmhcp_protocol->header.mailbox_tx_write);

	kunit_info(test, "Writes ~1.5 packets\n");
	write_len = DATA_PACKET_LEN + (DATA_PACKET_LEN + 1) / 2;
	KUNIT_EXPECT_EQ(test, write_len,
			scsc_lr_wpan_fops.write(file, &buf[offset], write_len, &loffset));
	offset += write_len;
	expected_write_offset = write_len - DATA_PACKET_LEN;
	KUNIT_EXPECT_EQ(test, 1, lsmhcp_protocol->header.mailbox_tx_read);
	KUNIT_EXPECT_EQ(test, 2, lsmhcp_protocol->header.mailbox_tx_write);
	KUNIT_EXPECT_EQ(test, expected_write_offset, lr_wpan_service.write_offset);
	kunit_info(test, "  FW reads 1 packet\n");
	lsmhcp_protocol->header.mailbox_tx_read = 2;
	scsc_lr_wpan_interrupt_handler(0, NULL);
	KUNIT_EXPECT_EQ(test, 2, lsmhcp_protocol->header.mailbox_tx_read);
	KUNIT_EXPECT_EQ(test, 2, lsmhcp_protocol->header.mailbox_tx_write);
	KUNIT_EXPECT_EQ(test, expected_write_offset, lr_wpan_service.write_offset);

	kunit_info(test, "Writes ~1.5 packets more\n");
	write_len = DATA_PACKET_LEN + (DATA_PACKET_LEN - 1) / 2;
	KUNIT_EXPECT_EQ(test, write_len,
			scsc_lr_wpan_fops.write(file, &buf[offset], write_len, &loffset));
	offset += write_len;
	expected_write_offset = 0;
	KUNIT_EXPECT_EQ(test, 2, lsmhcp_protocol->header.mailbox_tx_read);
	KUNIT_EXPECT_EQ(test, 4, lsmhcp_protocol->header.mailbox_tx_write);
	KUNIT_EXPECT_EQ(test, expected_write_offset, lr_wpan_service.write_offset);
	kunit_info(test, "  FW reads 2 packets\n");
	lsmhcp_protocol->header.mailbox_tx_read = 4;
	scsc_lr_wpan_interrupt_handler(0, NULL);
	KUNIT_EXPECT_EQ(test, 4, lsmhcp_protocol->header.mailbox_tx_read);
	KUNIT_EXPECT_EQ(test, 4, lsmhcp_protocol->header.mailbox_tx_write);
	KUNIT_EXPECT_EQ(test, expected_write_offset, lr_wpan_service.write_offset);

	scsc_lr_wpan_reset_mailbox();
	scsc_lr_wpan_reset_transfer_information();
	offset = 0;
	expected_write_offset = 0;

	kunit_info(test, "Write NONBLOCK: 1 packet, TR full\n");
	file->f_flags |= O_NONBLOCK;
	write_len = DATA_PACKET_LEN;
	lsmhcp_protocol->header.mailbox_tx_read = 1;
	lsmhcp_protocol->header.mailbox_tx_write = 0;
	ssize_t written =  scsc_lr_wpan_fops.write(file, &buf[offset], write_len, &loffset);
	KUNIT_EXPECT_LT(test, written, write_len);
	offset += written;
	expected_write_offset = written;
	KUNIT_EXPECT_EQ(test, expected_write_offset, lr_wpan_service.write_offset);
	kunit_info(test, "  FW reads all packets\n");
	lsmhcp_protocol->header.mailbox_tx_read = 0;
	scsc_lr_wpan_interrupt_handler(0, NULL);
	KUNIT_EXPECT_EQ(test, 0, lsmhcp_protocol->header.mailbox_tx_read);
	KUNIT_EXPECT_EQ(test, 0, lsmhcp_protocol->header.mailbox_tx_write);
	KUNIT_EXPECT_EQ(test, expected_write_offset, lr_wpan_service.write_offset);
	kunit_info(test, "  Writes remaining bytes of packet\n");
	write_len -= written;
	KUNIT_EXPECT_EQ(test, write_len,
			scsc_lr_wpan_fops.write(file, &buf[offset], write_len, &loffset));
	offset += write_len;
	expected_write_offset = 0;
	KUNIT_EXPECT_EQ(test, 0, lsmhcp_protocol->header.mailbox_tx_read);
	KUNIT_EXPECT_EQ(test, 1, lsmhcp_protocol->header.mailbox_tx_write);
	KUNIT_EXPECT_EQ(test, expected_write_offset, lr_wpan_service.write_offset);
	kunit_info(test, "  FW reads 1 packet\n");
	lsmhcp_protocol->header.mailbox_tx_read = 1;
	scsc_lr_wpan_interrupt_handler(0, NULL);
	KUNIT_EXPECT_EQ(test, 1, lsmhcp_protocol->header.mailbox_tx_read);
	KUNIT_EXPECT_EQ(test, 1, lsmhcp_protocol->header.mailbox_tx_write);
	file->f_flags &= ~O_NONBLOCK;

	scsc_lr_wpan_reset_mailbox();
	scsc_lr_wpan_reset_transfer_information();
	offset = 0;
	expected_write_offset = 0;

	kunit_info(test, "Write NONBLOCK: 1 packet, TR full and temp buffer full\n");
	file->f_flags |= O_NONBLOCK;
	write_len = DATA_PACKET_LEN;
	lsmhcp_protocol->header.mailbox_tx_read = 1;
	lsmhcp_protocol->header.mailbox_tx_write = 0;
	lr_wpan_service.write_offset = SCSC_LR_WPAN_WRITE_BUFFER_SIZE;
	KUNIT_EXPECT_EQ(test, -EAGAIN,
			scsc_lr_wpan_fops.write(file, &buf[offset], write_len, &loffset));
	expected_write_offset = SCSC_LR_WPAN_WRITE_BUFFER_SIZE;
	KUNIT_EXPECT_EQ(test, expected_write_offset, lr_wpan_service.write_offset);
	KUNIT_EXPECT_EQ(test, 1, lsmhcp_protocol->header.mailbox_tx_read);
	KUNIT_EXPECT_EQ(test, 0, lsmhcp_protocol->header.mailbox_tx_write);
	file->f_flags &= ~O_NONBLOCK;

	scsc_lr_wpan_reset_mailbox();
	scsc_lr_wpan_reset_transfer_information();
	offset = 0;
	expected_write_offset = 0;

	kunit_info(test, "Write BLOCK: 1 packet, TR full\n");
	write_len = DATA_PACKET_LEN;
	lsmhcp_protocol->header.mailbox_tx_read = 1;
	lsmhcp_protocol->header.mailbox_tx_write = 0;
	test_helper_call_function_after_ms(NULL, 100, empty_transfers_ring);
	KUNIT_EXPECT_EQ(test, write_len,
			scsc_lr_wpan_fops.write(file, &buf[offset], write_len, &loffset));
	offset += write_len;
	expected_write_offset = 0;
	KUNIT_EXPECT_EQ(test, expected_write_offset, lr_wpan_service.write_offset);
	KUNIT_EXPECT_EQ(test, 0, lsmhcp_protocol->header.mailbox_tx_read);
	KUNIT_EXPECT_EQ(test, 1, lsmhcp_protocol->header.mailbox_tx_write);

	scsc_lr_wpan_reset_mailbox();
	scsc_lr_wpan_reset_transfer_information();
	offset = 0;
	expected_write_offset = 0;

	kunit_info(test, "Write BLOCK: 1 packet, TR full and temp buffer full\n");
	memcpy(write_buffer, buf, SCSC_LR_WPAN_WRITE_BUFFER_SIZE);
	write_len = DATA_PACKET_LEN;
	lsmhcp_protocol->header.mailbox_tx_read = 1;
	lsmhcp_protocol->header.mailbox_tx_write = 0;
	lr_wpan_service.write_offset = SCSC_LR_WPAN_WRITE_BUFFER_SIZE;
	test_helper_call_function_after_ms(NULL, 100, empty_transfers_ring);
	KUNIT_EXPECT_EQ(test, write_len,
			scsc_lr_wpan_fops.write(file, &buf[offset], write_len, &loffset));
	expected_write_offset = 0;
	KUNIT_EXPECT_EQ(test, 0, lr_wpan_service.write_offset);
	KUNIT_EXPECT_EQ(test, 0, lsmhcp_protocol->header.mailbox_tx_read);
	int num_of_packets = SCSC_LR_WPAN_WRITE_BUFFER_SIZE / DATA_PACKET_LEN + 1;
	KUNIT_EXPECT_EQ(test, num_of_packets, lsmhcp_protocol->header.mailbox_tx_write);

	scsc_lr_wpan_reset_mailbox();
	scsc_lr_wpan_reset_transfer_information();
	offset = 0;
	expected_write_offset = 0;

	test_helper_wait_deinit();
	kunit_kfree(test, file);
	kunit_kfree(test, buf);
	KUNIT_SUCCEED(test);
}

static struct kunit_case scsc_lr_wpan_test_cases[] = {
	KUNIT_CASE(scsc_lr_wpan_init_exit_test),
	KUNIT_CASE(scsc_lr_wpan_update_btlog_enables_test),
	KUNIT_CASE(scsc_lr_wpan_service_start_fails_test),
	KUNIT_CASE(scsc_lr_wpan_service_stop_fails_test),
	KUNIT_CASE(scsc_lr_wpan_failure_test),
	KUNIT_CASE(scsc_lr_wpan_poll_test),
	KUNIT_CASE(scsc_lr_wpan_read_fails_test),
	KUNIT_CASE(scsc_lr_wpan_read_test),
	KUNIT_CASE(scsc_lr_wpan_write_fails_test),
	KUNIT_CASE(scsc_lr_wpan_write_test),
	{}
};

static struct kunit_suite scsc_lr_wpan_test_suite = {
	.name = "scsc_lr_wpan_unittest",
	.test_cases = scsc_lr_wpan_test_cases,
	.suite_init = test_scsc_lr_wpan_suite_init,
	.suite_exit = test_scsc_lr_wpan_suite_exit,
	.init = test_scsc_lr_wpan_init,
	.exit = test_scsc_lr_wpan_exit,
};

kunit_test_suite(scsc_lr_wpan_test_suite);

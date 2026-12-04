/******************************************************************************
 *																			  *
 * Copyright (c) 2022 Samsung Electronics Co., Ltd. All rights reserved 	  *
 *																			  *
 * Bluetooth Driver Unittest for KUNIT										  *
 *																			  *
 ******************************************************************************/
#include <kunit/test.h>
#include "test_helper_wait.h"
#include "fake.h"
#include <hm_scsc/scsc_mx.h>


#ifndef UNUSED
#define UNUSED(x)		((void)(x))
#endif

struct scsc_service;
static int mock_of_register_tohost = 0;

GLOBAL_FAKE(int, scsc_service_mifintrbit_register_tohost, struct scsc_service *service, void (*handler)(int irq, void *data), void *data)
{
	UNUSED(service);
	UNUSED(handler);
	UNUSED(data);
	return (mock_of_register_tohost ==0)
		?scsc_service_mifintrbit_register_tohost_ret
		:mock_of_register_tohost;
}

/******************************************************************************
 * Test target code
 ******************************************************************************/
#include "../scsc_shm.c"

/******************************************************************************
 * Test common
 ******************************************************************************/
extern int test_common_scsc_bt_module_init_probe(struct kunit *test);
extern void test_common_scsc_bt_module_remove_exit(struct kunit *test);
extern void test_common_scsc_bt_module_normal_open(struct kunit *test);
extern void test_common_scsc_bt_module_normal_close(struct kunit *test);

static int scsc_shm_test_init(struct kunit_suite *test)  // must return int
{
	struct kunit test_ctx;
	memset(&test_ctx, 0 , sizeof(test_ctx));
	test_common_scsc_bt_module_init_probe(&test_ctx);
	test_common_scsc_bt_module_normal_open(&test_ctx);
	bt_svc = get_bt_service();
	return 0;
}

static void scsc_shm_test_exit(struct kunit_suite *test)
{
	struct kunit test_ctx;
	memset(&test_ctx, 0 , sizeof(test_ctx));
	test_common_scsc_bt_module_normal_close(&test_ctx);
	test_common_scsc_bt_module_remove_exit(&test_ctx);
}

/******************************************************************************
 * Test cases
 ******************************************************************************/
void reset_mailbox(void)
{
	bt_svc->bsmhcp_protocol->header.mailbox_hci_evt_write = 0;
	bt_svc->bsmhcp_protocol->header.mailbox_hci_evt_read = 0;
	bt_svc->bsmhcp_protocol->header.mailbox_acl_rx_write = 0;
	bt_svc->bsmhcp_protocol->header.mailbox_acl_rx_read = 0;
	bt_svc->bsmhcp_protocol->header.mailbox_acl_free_write = 0;
	bt_svc->bsmhcp_protocol->header.mailbox_acl_free_read = 0;
	bt_svc->bsmhcp_protocol->header.mailbox_iq_report_write = 0;
	bt_svc->bsmhcp_protocol->header.mailbox_iq_report_read = 0;

	bt_svc->bsmhcp_protocol->header.mailbox_hci_cmd_write = 0;
	bt_svc->bsmhcp_protocol->header.mailbox_hci_cmd_read = 0;
	bt_svc->bsmhcp_protocol->header.mailbox_acl_tx_write = 0;
	bt_svc->bsmhcp_protocol->header.mailbox_acl_tx_read = 0;

	bt_svc->mailbox_hci_evt_read = 0;
	bt_svc->mailbox_hci_evt_write = 0;
	bt_svc->mailbox_acl_rx_read = 0;
	bt_svc->mailbox_acl_rx_write = 0;
	bt_svc->mailbox_acl_free_read = 0;
	bt_svc->mailbox_acl_free_write = 0;
	bt_svc->mailbox_iq_report_read = 0;
	bt_svc->mailbox_iq_report_write = 0;
}

/* Test scsc_read_data_available() under multiple mailbox conditions */
static void scsc_shm_read_data_available_test(struct kunit *test)
{
	/* Scenario 1: HCI event available */
	reset_mailbox();
	bt_svc->bsmhcp_protocol->header.mailbox_hci_evt_write = 1;
	KUNIT_EXPECT_TRUE(test, scsc_read_data_available());

	/* Scenario 2: ACL RX available */
	reset_mailbox();
	bt_svc->bsmhcp_protocol->header.mailbox_acl_rx_write = 1;
	KUNIT_EXPECT_TRUE(test, scsc_read_data_available());

	/* Scenario 3: ACL free available */
	reset_mailbox();
	bt_svc->bsmhcp_protocol->header.mailbox_acl_free_write = 1;
	KUNIT_EXPECT_TRUE(test, scsc_read_data_available());

	/* Scenario 4: IQ report available */
	reset_mailbox();
	bt_svc->bsmhcp_protocol->header.mailbox_iq_report_write = 1;
	KUNIT_EXPECT_TRUE(test, scsc_read_data_available());

	/* Scenario 5: ISO RX available */
	// not support

	/* Scenario 6: ISO free available */
	// not support

	/* Scenario 7: No data available */
	reset_mailbox();
	KUNIT_EXPECT_FALSE(test, scsc_read_data_available());

	KUNIT_SUCCEED(test);
}

static void scsc_bt_shm_irq_handler_test(struct kunit *test)
{
	int prev_interrupt, prev_interrupt_read;
	test_helper_write_wake_lock_dummy(&bt_svc->write_wake_lock.ws, true);
	test_helper_wait_init(test);

	reset_mailbox();
	bt_svc->bsmhcp_protocol->header.panic_deathbed_confession = 1;

	// Record previous interrupt counters
	prev_interrupt = bt_svc->interrupt_count;
	prev_interrupt_read = bt_svc->interrupt_read_count;

	test_helper_wait(&bt_svc->read_wait);

	scsc_bt_shm_irq_handler(0, NULL);

	// Verify interrupt counters increased as expected
	KUNIT_EXPECT_EQ(test, prev_interrupt + 1, bt_svc->interrupt_count);
	KUNIT_EXPECT_EQ(test, prev_interrupt_read + 1, bt_svc->interrupt_read_count);

	test_helper_wait_deinit();

	test_helper_write_wake_lock_dummy(&bt_svc->write_wake_lock.ws, false);

	// must clean for next test
	bt_svc->bsmhcp_protocol->header.panic_deathbed_confession = 0;

	KUNIT_SUCCEED(test);
}

static void scsc_shm_h4_poll_test(struct kunit *test)
{
	struct file *file = kunit_kmalloc(test, sizeof(struct file), GFP_KERNEL);
	bool backup_service_started = bt_svc->service_started;

	// Helper macro to reduce repetition: wake up and assert poll result
	#define ASSERT_POLL_RESULT(expected) \
		do { \
			test_helper_wake_up_after_ms(&bt_svc->read_wait, 100, NULL); \
			KUNIT_EXPECT_EQ(test, expected, (int)scsc_bt_shm_h4_poll(file, NULL)); \
			} while (0)

	test_helper_wait_init(test);

	ASSERT_POLL_RESULT(POLLOUT);

	bt_svc->service_started = false;
	ASSERT_POLL_RESULT(POLLOUT);
	bt_svc->service_started = backup_service_started;

	reset_mailbox();
	bt_svc->bsmhcp_protocol->header.mailbox_hci_evt_write = 1;
	ASSERT_POLL_RESULT(POLLIN | POLLRDNORM);

	test_helper_wait_deinit();
	kunit_kfree(test, file);

	KUNIT_SUCCEED(test);

	#undef ASSERT_POLL_RESULT
}

static void reset_read_information(void)
{
	bt_svc->read_operation = BT_READ_OP_NONE;
	bt_svc->read_offset = 0;
	bt_svc->hci_event_paused = false;
	//bt_svc->data_paused = false;
	bt_svc->processed[0] = false;
	bt_svc->connection_handle_list[1].state = CONNECTION_NONE;
}

static void reset_connection_information(void)
{
	int i;

	for (i = 0; i < SCSC_BT_CONNECTION_INFO_MAX; i++)
		bt_svc->connection_handle_list[i].state = CONNECTION_NONE;
}

static void write_hci_evt(struct BSMHCP_TD_HCI_EVT *td)
{
	int w = bt_svc->bsmhcp_protocol->header.mailbox_hci_evt_write;

	bt_svc->bsmhcp_protocol->hci_evt_transfer_ring[w] = *td;
	BSMHCP_INCREASE_INDEX(w, BSMHCP_TRANSFER_RING_EVT_SIZE);
	bt_svc->bsmhcp_protocol->header.mailbox_hci_evt_write = w;
}

static void set_error(void)
{
	atomic_inc(&bt_svc->error_count);
}

static void scsc_shm_h4_read_test(struct kunit *test)
{
	struct file *file = kunit_kmalloc(test, sizeof(struct file), GFP_KERNEL);
	struct BSMHCP_TD_HCI_EVT testtd;
	char buf[1024], *p;
	ssize_t expect_len;

	// Prepare
	reset_mailbox();
	reset_read_information();
	reset_connection_information();
	memset(&testtd, 0, sizeof(struct BSMHCP_TD_HCI_EVT));
	testtd.hci_connection_handle = 1;
	testtd.length = HCI_EVENT_HEADER_LENGTH + testtd.data[1];
	expect_len = 0;

#if 1
	kunit_info(test, "fg int\n");
	reset_mailbox();
	reset_read_information();
	testtd.event_type = BSMHCP_EVENT_TYPE_NONE;
	testtd.length = HCI_EVENT_HEADER_LENGTH + testtd.data[1];
	write_hci_evt(&testtd);
	bt_svc->bsmhcp_protocol->header.mailbox_acl_rx_read = 1;
	bt_svc->bsmhcp_protocol->header.mailbox_iq_report_read = 1;
	expect_len = H4_HEADER_SIZE + testtd.length;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, buf, expect_len, 0));
	reset_mailbox();
	reset_read_information();
#endif
#if 1
	kunit_info(test, "connection max, handle error during read\n");
	testtd.event_type = BSMHCP_EVENT_TYPE_CONNECTED;
	testtd.hci_connection_handle = SCSC_BT_CONNECTION_INFO_MAX;
	write_hci_evt(&testtd);
	expect_len = H4_HEADER_SIZE;
	p = buf;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, p, expect_len, 0));
	p += expect_len;
	expect_len = sizeof(h4_hci_event_hardware_error) - H4_HEADER_SIZE;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, p, expect_len, 0));
	KUNIT_EXPECT_TRUE(test, !memcmp(h4_hci_event_hardware_error, buf, expect_len));
	atomic_set(&bt_svc->error_count, 0);

	/* The handle causes a buffer overflow, which is a bug and must be commented out. */
	//bt_svc->connection_handle_list[testtd.hci_connection_handle].state = CONNECTION_NONE;
	testtd.hci_connection_handle = 1;
	reset_read_information();
#endif
#if 1
	kunit_info(test, "NONBLOCK requested\n");
	reset_mailbox();
	reset_read_information();
	// Nothing updated
	file->f_flags |= O_NONBLOCK;
	KUNIT_EXPECT_EQ(test, -EAGAIN, (int)scsc_bt_shm_h4_read(file, buf, 1, 0));
	file->f_flags &= ~O_NONBLOCK;
#endif
#if 1
	kunit_info(test, "wait for interrupt in read() + error during waiting\n");
	test_helper_wait_init(test);
	test_helper_wake_up_after_ms(&bt_svc->read_wait, 100, set_error);
	expect_len = sizeof(h4_hci_event_hardware_error);
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, buf, expect_len, 0));
	KUNIT_EXPECT_TRUE(test, !memcmp(h4_hci_event_hardware_error, buf, expect_len));
	atomic_set(&bt_svc->error_count, 0);
	test_helper_wait_deinit();
#endif

	kunit_kfree(test, file);
	KUNIT_SUCCEED(test);
}

static void scsc_shm_h4_rx_test(struct kunit *test)
{
	// Prepare
	reset_mailbox();
	reset_read_information();
	kunit_info(test, "error_count=%d", atomic_read(&bt_svc->error_count));

	bt_svc->bsmhcp_protocol->header.mailbox_hci_evt_write++;
	scsc_bt_shm_h4_rx(&bt_svc->work_rx);
	KUNIT_EXPECT_EQ(test, 1, atomic_read(&bt_svc->error_count));
	atomic_set(&bt_svc->error_count, 0);
	bt_svc->read_operation = BT_READ_OP_NONE;
	KUNIT_SUCCEED(test);
}

static void scsc_shm_h4_read_hci_evt_test(struct kunit *test)
{
	struct file *file = kunit_kmalloc(test, sizeof(struct file), GFP_KERNEL);
	struct BSMHCP_TD_HCI_EVT testtd;
	char buf[10];
	ssize_t expect_len;

	// Prepare
	reset_mailbox();
	reset_read_information();
	reset_connection_information();
	memset(&testtd, 0, sizeof(struct BSMHCP_TD_HCI_EVT));
	testtd.hci_connection_handle = 1;
	testtd.length = HCI_EVENT_HEADER_LENGTH + testtd.data[1];
	expect_len = 0;

#if 1
	kunit_info(test, "read(1) for H4 header, read(%d) for packet\n", HCI_EVENT_HEADER_LENGTH);
	testtd.event_type = BSMHCP_EVENT_TYPE_NONE;
	write_hci_evt(&testtd);
	KUNIT_EXPECT_EQ(test, (ssize_t)H4_HEADER_SIZE, scsc_bt_shm_h4_read(file, buf, H4_HEADER_SIZE, 0));
	expect_len = HCI_EVENT_HEADER_LENGTH;
	KUNIT_EXPECT_EQ(test, expect_len,
			scsc_bt_shm_h4_read(file, buf+1, expect_len, 0));
	KUNIT_EXPECT_EQ(test, (char)HCI_EVENT_PKT, buf[0]);
#endif
#if 1
	kunit_info(test, "read(%d) for H4 header + packet\n", H4_HEADER_SIZE + HCI_EVENT_HEADER_LENGTH);
	testtd.event_type = BSMHCP_EVENT_TYPE_NONE;
	write_hci_evt(&testtd);
	KUNIT_EXPECT_EQ(test, (char)HCI_EVENT_PKT, buf[0]);
	expect_len = 1 + testtd.length;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, buf, expect_len, 0));
#endif
#if 1
	kunit_info(test, "pre processed\n");
	bt_svc->processed[bt_svc->bsmhcp_protocol->header.mailbox_hci_evt_read] = true;
	testtd.event_type = BSMHCP_EVENT_TYPE_NONE;
	write_hci_evt(&testtd);
	write_hci_evt(&testtd);
	expect_len = 1 + testtd.length;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, buf, expect_len, 0));
#endif
#if 1
	kunit_info(test, "connected\n");
	testtd.event_type = BSMHCP_EVENT_TYPE_CONNECTED;
	write_hci_evt(&testtd);
	expect_len = 1 + testtd.length;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, buf, expect_len, 0));
	bt_svc->connection_handle_list[testtd.hci_connection_handle].state = CONNECTION_NONE;
#endif
#if 1
	kunit_info(test, "disconnected\n");
	bt_svc->connection_handle_list[testtd.hci_connection_handle].state = CONNECTION_DISCONNECTED;
	testtd.event_type = BSMHCP_EVENT_TYPE_DISCONNECTED;
	write_hci_evt(&testtd);
	expect_len = H4_HEADER_SIZE + testtd.length;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, buf, expect_len, 0));
#endif
#if 1
	kunit_info(test, "invalid hci event\n");
	testtd.event_type = BSMHCP_EVENT_TYPE_NONE;
	testtd.length = 1;
	write_hci_evt(&testtd);
	KUNIT_EXPECT_EQ(test, 1, (int)scsc_bt_shm_h4_read(file, buf, 1, 0));
	KUNIT_EXPECT_EQ(test, 1, atomic_read(&bt_svc->error_count));
	atomic_set(&bt_svc->error_count, 0);
	testtd.length = HCI_EVENT_HEADER_LENGTH + testtd.data[1];
#endif
	kunit_kfree(test, file);
	KUNIT_SUCCEED(test);
}

static void write_acl_rx_data(struct BSMHCP_TD_ACL_RX *td)
{
	int w = bt_svc->bsmhcp_protocol->header.mailbox_acl_rx_write;

	bt_svc->bsmhcp_protocol->acl_rx_transfer_ring[w] = *td;
	BSMHCP_INCREASE_INDEX(w, BSMHCP_TRANSFER_RING_ACL_SIZE);
	bt_svc->bsmhcp_protocol->header.mailbox_acl_rx_write = w;
}

/* Test reading ACL RX data */
static void scsc_shm_h4_read_acl_data_test(struct kunit *test)
{
	struct file *file = kunit_kmalloc(test, sizeof(struct file), GFP_KERNEL);
	struct BSMHCP_TD_ACL_RX testtd;
	char buf[1024], *p;
	char testdata[] = { 0x01, 0x02, 0x03, 0x04 };
	ssize_t expect_len;
	int testconnection = 0;

	// Prepare
	reset_mailbox();
	reset_read_information();
	reset_connection_information();
	bt_svc->connection_handle_list[testconnection].state = CONNECTION_ACTIVE;
	memset(&testtd, 0, sizeof(struct BSMHCP_TD_ACL_RX));
	testtd.hci_connection_handle = testconnection;
	//testtd.header.pb_flag = 0;;
	//testtd.header.flag = 0;
	testtd.length = sizeof(testdata);
	memcpy(testtd.data, testdata, testtd.length);
	expect_len = 0;

#if 1
	kunit_info(test, "read three times\n");
	write_acl_rx_data(&testtd);
	p = buf;
	KUNIT_EXPECT_EQ(test, (ssize_t)H4_HEADER_SIZE, scsc_bt_shm_h4_read(file, p, H4_HEADER_SIZE, 0));
	p += H4_HEADER_SIZE;
	expect_len = ACLDATA_HEADER_SIZE;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, p, expect_len, 0));
	p += expect_len;
	//expect_len = testtd.header.length;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, p, expect_len, 0));
#endif

	kunit_kfree(test, file);
	KUNIT_SUCCEED(test);
}

static void write_credit(struct BSMHCP_TD_ACL_TX_FREE *td_af)
{
	int w;

	if (td_af) {
		w = bt_svc->bsmhcp_protocol->header.mailbox_acl_free_write;

		bt_svc->bsmhcp_protocol->acl_tx_free_transfer_ring[w] = *td_af;
		BSMHCP_INCREASE_INDEX(w, BSMHCP_TRANSFER_RING_ACL_SIZE);
		bt_svc->bsmhcp_protocol->header.mailbox_acl_free_write = w;
	}
}

/* Test reading credit events */
static void scsc_shm_h4_read_credit_test(struct kunit *test)
{
	struct file *file = kunit_kmalloc(test, sizeof(struct file), GFP_KERNEL);
	struct BSMHCP_TD_ACL_TX_FREE testtd_af;
	//struct BSMHCP_TD_ISO_TX_FREE testtd_if;
	char buf[10], *p;
	ssize_t expect_len;

	kunit_info(test, "credit for acl, iso read three times\n");
	bt_svc->connection_handle_list[0].state = CONNECTION_ACTIVE;
	testtd_af.hci_connection_handle = 0;
	testtd_af.buffer_index = 0;
	bt_svc->connection_handle_list[1].state = CONNECTION_ACTIVE;
	//testtd_if.hci_connection_handle = 1;
	write_credit(&testtd_af);
	p = buf;
	KUNIT_EXPECT_EQ(test, (ssize_t)H4_HEADER_SIZE, scsc_bt_shm_h4_read(file, p, H4_HEADER_SIZE, 0));
	p += H4_HEADER_SIZE;
	expect_len = HCI_EVENT_HEADER_LENGTH;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, p, expect_len, 0));
	p += expect_len;
	expect_len = buf[2];
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, p, expect_len, 0));

	kunit_info(test, "credit test 2\n");
	bt_svc->connection_handle_list[2].state = CONNECTION_ACTIVE;
	testtd_af.hci_connection_handle = 2;
	testtd_af.buffer_index = 0;
	write_credit(&testtd_af);
	write_credit(&testtd_af);
	expect_len = H4_HEADER_SIZE + HCI_EVENT_HEADER_LENGTH;
	p = buf;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, p, expect_len, 0));
	p += expect_len;
	expect_len = buf[2];
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, p, expect_len, 0));

	kunit_kfree(test, file);
	KUNIT_SUCCEED(test);
}

static void write_iq_report(struct BSMHCP_TD_IQ_REPORTING_EVT *td)
{
	int w = bt_svc->bsmhcp_protocol->header.mailbox_iq_report_write;

	bt_svc->bsmhcp_protocol->iq_reporting_transfer_ring[w] = *td;
	BSMHCP_INCREASE_INDEX(w, BSMHCP_TRANSFER_RING_IQ_REPORT_SIZE);
	bt_svc->bsmhcp_protocol->header.mailbox_iq_report_write = w;
}

/* Test reading IQ report events */
static void scsc_shm_h4_read_iq_report_evt_test(struct kunit *test)
{
	struct file *file = kunit_kmalloc(test, sizeof(struct file), GFP_KERNEL);
	struct BSMHCP_TD_HCI_EVT testhcitd;
	struct BSMHCP_TD_IQ_REPORTING_EVT testtd;
	char buf[1024], *p;
	ssize_t expect_len;

	// Prepare
	reset_mailbox();
	reset_read_information();
	reset_connection_information();
	memset(&testhcitd, 0, sizeof(struct BSMHCP_TD_HCI_EVT));
	testhcitd.event_type = BSMHCP_EVENT_TYPE_IQ_REPORT_ENABLED;
	testhcitd.data[1] = 0;
	testhcitd.length = HCI_EVENT_HEADER_LENGTH;
	write_hci_evt(&testhcitd);
	expect_len = H4_HEADER_SIZE + testhcitd.length;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, buf, expect_len, 0));

	memset(&testtd, 0, sizeof(struct BSMHCP_TD_IQ_REPORTING_EVT));
	testtd.sync_handle = 1;
	testtd.sample_count = 2;

#if 1
	kunit_info(test, "read twice\n");
	testtd.subevent_code = HCI_LE_CONNECTIONLESS_IQ_REPORT_EVENT_SUB_CODE;
	write_iq_report(&testtd);
	p = buf;
	expect_len = H4_HEADER_SIZE + HCI_EVENT_HEADER_LENGTH;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, p, expect_len, 0));
	p += expect_len;
	expect_len = buf[2];
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, p, expect_len, 0));

	kunit_info(test, "read onece\n");
	testtd.subevent_code = HCI_LE_CONNECTION_IQ_REPORT_EVENT_SUB_CODE;
	write_iq_report(&testtd);
	expect_len += H4_HEADER_SIZE + HCI_EVENT_HEADER_LENGTH;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, p, expect_len, 0));
#endif

	kunit_kfree(test, file);
	KUNIT_SUCCEED(test);
}

#if 0
/* Test queue sync helper logic */
static void scsc_shm_h4_read_queue_sync_helper_test(struct kunit *test)
{
	struct file *file = kunit_kmalloc(test, sizeof(struct file), GFP_KERNEL);
	struct BSMHCP_TD_HCI_EVT testtd;
	char buf[10];
	ssize_t expect_len;

	// Prepare
	reset_mailbox();
	reset_read_information();
	reset_connection_information();
	memset(&testtd, 0, sizeof(struct BSMHCP_TD_HCI_EVT));
	testtd.length = HCI_EVENT_HEADER_LENGTH + testtd.data[1];
	expect_len = 0;
#if 1
	kunit_info(test, "test queue helper\n");
	bt_svc->hci_event_paused = true;
	//bt_svc->data_paused = true;
	testtd.event_type = BSMHCP_EVENT_TYPE_NONE;
	write_hci_evt(&testtd);
	testtd.event_type = BSMHCP_EVENT_TYPE_CONNECTED;
	//bt_svc->bsmhcp_protocol->acl_rx_transfer_ring[0].header.hci_connection_handle = 1;
	testtd.hci_connection_handle = 1;
	write_hci_evt(&testtd);
	expect_len = 1;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, buf, expect_len, 0));
	expect_len = testtd.length;
	KUNIT_EXPECT_EQ(test, expect_len, scsc_bt_shm_h4_read(file, buf, expect_len, 0));
#endif
#if 1
	kunit_info(test, "test queue helper - not found\n");
	reset_mailbox();
	bt_svc->hci_event_paused = true;
	//bt_svc->data_paused = true;
	testtd.event_type = BSMHCP_EVENT_TYPE_NONE;
	testtd.hci_connection_handle = 0;
	write_hci_evt(&testtd);
	expect_len = 1 + testtd.length;
	test_helper_wait_init(test);
	test_helper_call_function_after_ms(&bt_svc->read_wait, 30, set_error);
	KUNIT_EXPECT_EQ(test, (ssize_t)-EAGAIN, scsc_bt_shm_h4_read(file, buf, expect_len, 0));
	atomic_set(&bt_svc->error_count, 0);
	test_helper_wait_deinit();
#endif
	kunit_kfree(test, file);
	KUNIT_SUCCEED(test);
}
#endif

static void scsc_shm_h4_write_hci_cmd_test(struct kunit *test)
{
	struct file *file = kunit_kmalloc(test, sizeof(struct file), GFP_KERNEL);
	char testdata[] = { HCI_COMMAND_PKT, 0x00, 0x00, 0x01, 0xab };

	test_helper_write_wake_lock_dummy(&bt_svc->write_wake_lock.ws, true);
	KUNIT_EXPECT_EQ(test, (ssize_t)sizeof(testdata), scsc_bt_shm_h4_write(file, testdata, sizeof(testdata), 0));
	test_helper_write_wake_lock_dummy(&bt_svc->write_wake_lock.ws, false);

	kunit_kfree(test, file);
	KUNIT_SUCCEED(test);
}

/* Test writing ACL data - normal case */
static void scsc_shm_h4_write_acl_test(struct kunit *test)
{
	struct file *file = kunit_kmalloc(test, sizeof(struct file), GFP_KERNEL);

	/* Create a minimal ACL packet. */
	char testdata[] = { HCI_ACLDATA_PKT, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x04, 0x00};

	/* Simulate wake lock held */
	test_helper_write_wake_lock_dummy(&bt_svc->write_wake_lock.ws, true);

	/* Call write function */
	ssize_t ret = scsc_bt_shm_h4_write(file, testdata, sizeof(testdata), 0);

	/* Assert return value equals input length */
	KUNIT_EXPECT_EQ(test, ret, (ssize_t)sizeof(testdata));

	/* Release wake lock */
	test_helper_write_wake_lock_dummy(&bt_svc->write_wake_lock.ws, false);

	kunit_kfree(test, file);
	KUNIT_SUCCEED(test);
}

static void scsc_shm_h4_avdtp_detect_write_test(struct kunit *test)
{
	reset_mailbox();
	reset_read_information();
	reset_connection_information();
	test_helper_write_wake_lock_dummy(&bt_svc->write_wake_lock.ws, true);

	scsc_bt_shm_h4_avdtp_detect_write(0, 0, 0);

	test_helper_write_wake_lock_dummy(&bt_svc->write_wake_lock.ws, false);
	KUNIT_SUCCEED(test);
}

#if 0  // If there is no null pointer exception in the copy operation.
static void data_copy_memcpy_test(struct kunit *test)
{
	char src[8] = "ABCDEFG";
	char dst1[8];
	char dst2[8];
	char dst3[8];
	int ret;

	/* ---- send_data_copy_from_user ---- */
	ret = send_data_copy_from_user(dst1, src, sizeof(src));
	KUNIT_EXPECT_EQ(test, 0, ret);

	/* ---- recv_data_copy_to_user ---- */
	ret = recv_data_copy_to_user(dst2, src, sizeof(src));
	KUNIT_EXPECT_EQ(test, 0, ret);

	/* ---- data_copy_memcpy ---- */
	ret = data_copy_memcpy(dst3, src, sizeof(src));
	KUNIT_EXPECT_EQ(test, 0, ret);

	/* Verify contents copied correctly */
	KUNIT_EXPECT_EQ(test, 0, memcmp(dst1, src, sizeof(src)));
	KUNIT_EXPECT_EQ(test, 0, memcmp(dst2, src, sizeof(src)));
	KUNIT_EXPECT_EQ(test, 0, memcmp(dst3, src, sizeof(src)));

	KUNIT_SUCCEED(test);
}
#else  // If there is null pointer exception in the copy operation.
static void data_copy_memcpy_test(struct kunit *test)
{
	char src[16] = "Hello KUnit!";
	char dst[16] = {0};
	int ret;

	/* Normal copy */
	ret = data_copy_memcpy(dst, src, sizeof(src));
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, strcmp(src, dst), 0);

	/* send_data_copy_from_user normal copy */
	memset(dst, 0, sizeof(dst));
	ret = send_data_copy_from_user(dst, src, sizeof(src));
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, strcmp(src, dst), 0);

	/* recv_data_copy_to_user normal copy */
	memset(dst, 0, sizeof(dst));
	ret = recv_data_copy_to_user(dst, src, sizeof(src));
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, strcmp(src, dst), 0);

	/* Boundary: size = 0 */
	memset(dst, 0, sizeof(dst));
	ret = data_copy_memcpy(dst, src, 0);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_EQ(test, dst[0], '\0');

	/* Boundary: partial copy */
	memset(dst, 0, sizeof(dst));
	ret = data_copy_memcpy(dst, src, 5);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_TRUE(test, strncmp(src, dst, 5) == 0);

	/* Error: src = NULL */
	ret = data_copy_memcpy(dst, NULL, sizeof(dst));
	KUNIT_EXPECT_EQ(test, ret, -EFAULT);

	/* Error: dst = NULL */
	ret = data_copy_memcpy(NULL, src, sizeof(src));
	KUNIT_EXPECT_EQ(test, ret, -EFAULT);

	/* Error: send_data_copy_from_user dst = NULL */
	ret = send_data_copy_from_user(NULL, src, sizeof(src));
	KUNIT_EXPECT_EQ(test, ret, -EFAULT);

	/* Error: recv_data_copy_to_user dst = NULL */
	ret = recv_data_copy_to_user(NULL, src, sizeof(src));
	KUNIT_EXPECT_EQ(test, ret, -EFAULT);

	KUNIT_SUCCEED(test);
}
#endif

static void scsc_shm_wakelock_test(struct kunit *test)
{
	KUNIT_SUCCEED(test);
}


static void scsc_shm_etc_call_test(struct kunit *test)
{
	scsc_bt_clear_paused_acl_rx(0);
	KUNIT_SUCCEED(test);
}

/* Invalid input tests for scsc_bt_shm_h4_write */
static void scsc_shm_h4_write_invalid_test(struct kunit *test)
{
	struct file *file = kunit_kmalloc(test, sizeof(struct file), GFP_KERNEL);
	char invalid_pkt[] = { 0xFF, 0x00, 0x00 }; /* Invalid HCI packet type */
	ssize_t ret;

	/* Case 1: invalid packet type (still succeeds, returns length) */
	ret = scsc_bt_shm_h4_write(file, invalid_pkt, sizeof(invalid_pkt), 0);
	KUNIT_EXPECT_EQ(test, ret, (ssize_t)sizeof(invalid_pkt));

	/* Case 2: trigger "Only 1 writer is allowed" error */
	atomic_set(&bt_svc->h4_writers, 1);
	ret = scsc_bt_shm_h4_write(file, invalid_pkt, sizeof(invalid_pkt), 0);
	KUNIT_EXPECT_EQ(test, ret, -EIO);
	atomic_set(&bt_svc->h4_writers, 0); /* reset */

	/* Case 3: trigger "error_count != 0" error */
	atomic_set(&bt_svc->error_count, 1);
	ret = scsc_bt_shm_h4_write(file, invalid_pkt, sizeof(invalid_pkt), 0);
	KUNIT_EXPECT_EQ(test, ret, -EIO);
	atomic_set(&bt_svc->error_count, 0); /* reset */

	/* Case 4: trigger "length == 0" error */
	/* Simulate buffer full by setting h4_write_offset to buffer size */
	bt_svc->h4_write_offset = sizeof(h4_write_buffer);

	ret = scsc_bt_shm_h4_write(file, invalid_pkt, sizeof(invalid_pkt), 0);
	KUNIT_EXPECT_EQ(test, ret, -EIO);
	KUNIT_EXPECT_EQ(test, atomic_read(&bt_svc->error_count), 1);

	/* Reset state */
	bt_svc->h4_write_offset = 0;
	atomic_set(&bt_svc->error_count, 0);

	kunit_kfree(test, file);
	KUNIT_SUCCEED(test);
}

/* Cover scsc_bt_shm_h4_write() error branch: send_data_copy failure -> -EACCES */
static void scsc_shm_h4_write_error_test(struct kunit *test)
{
	ssize_t ret;
	struct file *file = kunit_kmalloc(test, sizeof(struct file), GFP_KERNEL);

	/* Minimal valid HCI command buffer */
	char cmd_buf[] = { HCI_COMMAND_PKT, 0x00, 0x00, 0x01, 0xAB };

	/* Force send_data_copy failure: pass buf = NULL */
	ret = scsc_bt_shm_h4_write(file, NULL, sizeof(cmd_buf), 0);

	/* Verify we hit the -EACCES path */
	KUNIT_EXPECT_EQ(test, ret, -EACCES);

	kunit_kfree(test, file);
	KUNIT_SUCCEED(test);
}

static void scsc_shm_h4_write_acl_abnormal_test(struct kunit *test)
{
	struct file *file = kunit_kmalloc(test, sizeof(struct file), GFP_KERNEL);
	ssize_t ret;

	/* --- Case 1: ACL sanity check (too large) --- */
	size_t declared_len = BSMHCP_ACL_PACKET_SIZE + 50;
	size_t total_len = declared_len + 5;
	char *acl_pkt = kunit_kmalloc(test, total_len, GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, acl_pkt);

	acl_pkt[0] = HCI_ACLDATA_PKT;
	acl_pkt[1] = 0x01;
	acl_pkt[2] = 0x00;
	acl_pkt[3] = declared_len & 0xFF;
	acl_pkt[4] = (declared_len >> 8) & 0xFF;
	for (size_t i = 5; i < total_len; i++) acl_pkt[i] = 0xCD;

	ret = scsc_bt_shm_h4_write(file, acl_pkt, total_len, 0);
	KUNIT_EXPECT_EQ(test, ret, -EIO);
	KUNIT_EXPECT_EQ(test, atomic_read(&bt_svc->error_count), 1);

	atomic_set(&bt_svc->error_count, 0);
	bt_svc->h4_write_offset = 0;
	kunit_kfree(test, acl_pkt);

	/* --- Case 2: ACL missing data --- */
	declared_len = 32;
	total_len = 10;
	acl_pkt = kunit_kmalloc(test, total_len, GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, acl_pkt);

	acl_pkt[0] = HCI_ACLDATA_PKT;
	acl_pkt[1] = 0x01;
	acl_pkt[2] = 0x00;
	acl_pkt[3] = declared_len & 0xFF;
	acl_pkt[4] = (declared_len >> 8) & 0xFF;
	for (size_t i = 5; i < total_len; i++) acl_pkt[i] = 0xCD;

	ret = scsc_bt_shm_h4_write(file, acl_pkt, total_len, 0);
	KUNIT_EXPECT_EQ(test, ret, (ssize_t)total_len);
	KUNIT_EXPECT_EQ(test, atomic_read(&bt_svc->error_count), 0);
	KUNIT_EXPECT_TRUE(test, bt_svc->h4_write_offset >= total_len);

	bt_svc->h4_write_offset = 0;
	kunit_kfree(test, acl_pkt);

	/* --- Case 3: ACL incorrect format --- */
	declared_len = 1;	/* Declared length does not match actual data, creating a format error */
	total_len = 12;
	acl_pkt = kunit_kmalloc(test, total_len, GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, acl_pkt);

	acl_pkt[0] = HCI_ACLDATA_PKT;
	acl_pkt[1] = 0x01;	/* handle low byte */
	acl_pkt[2] = 0x00;	/* handle high byte + flags */
	acl_pkt[3] = declared_len & 0xFF;
	acl_pkt[4] = (declared_len >> 8) & 0xFF;
	acl_pkt[5] = 0xAB;	/* insufficient data, cannot form a valid L2CAP header */
    for (size_t i = 6; i < total_len ; i++) acl_pkt[i] = 0x44;

	ret = scsc_bt_shm_h4_write(file, acl_pkt, total_len, 0);
	KUNIT_EXPECT_EQ(test, ret, -EIO);
	KUNIT_EXPECT_EQ(test, atomic_read(&bt_svc->error_count), 1);

	atomic_set(&bt_svc->error_count, 0);
	bt_svc->h4_write_offset = 0;
	kunit_kfree(test, acl_pkt);

	kunit_kfree(test, file);
	KUNIT_SUCCEED(test);
}

static void scsc_bt_shm_h4_acl_write_oob_test(struct kunit *test)
{
	int prev_err;
	ssize_t ret;
	unsigned int saved_tx_write;
	unsigned char dummy[16] = {0x02, 0x00, 0x00, 0x00,
					 0x00, 0x00, 0x00, 0x00,
					 0x00, 0x00, 0x00, 0x00,
					 0x00, 0x00, 0x00, 0x00}; /* minimal ACL data packet */

	/* Save current mailbox_acl_tx_write */
	saved_tx_write = bt_svc->bsmhcp_protocol->header.mailbox_acl_tx_write;

	/* Save current error_count */
	prev_err = atomic_read(&bt_svc->error_count);

	/* Force out-of-bounds */
	bt_svc->bsmhcp_protocol->header.mailbox_acl_tx_write = BSMHCP_TRANSFER_RING_ACL_SIZE;

	/* Call function under test with dummy buffer */
	ret = scsc_bt_shm_h4_acl_write(dummy, sizeof(dummy));

	/* Verify: should hit error branch */
	KUNIT_EXPECT_EQ(test, -EIO, ret);
	KUNIT_EXPECT_EQ(test, prev_err + 1, atomic_read(&bt_svc->error_count));

	/* Restore mailbox_acl_tx_write */
	bt_svc->bsmhcp_protocol->header.mailbox_acl_tx_write = saved_tx_write;

	/* Restore error_count */
	atomic_set(&bt_svc->error_count, prev_err);

	KUNIT_SUCCEED(test);
}

static void scsc_bt_shm_h4_acl_write_nobuf_test(struct kunit *test)
{
	int prev_err;
	ssize_t ret;
	unsigned char dummy[16] = {0x02, 0x00, 0x00, 0x00,
					 0x00, 0x00, 0x00, 0x00,
					 0x00, 0x00, 0x00, 0x00,
					 0x00, 0x00, 0x00, 0x00}; /* minimal ACL data packet */
	unsigned int saved_last_alloc;
	unsigned int saved_alloc_count;
	unsigned char saved_alloc[BSMHCP_DATA_BUFFER_TX_ACL_SIZE];
	int i;

	/* Save current allocation state */
	saved_last_alloc = bt_svc->last_alloc;
	saved_alloc_count = bt_svc->allocated_count;
	for (i = 0; i < BSMHCP_DATA_BUFFER_TX_ACL_SIZE; i++)
		saved_alloc[i] = bt_svc->allocated[i];

	/* Save current error_count */
	prev_err = atomic_read(&bt_svc->error_count);

	/* Force all slots to 'used' */
	for (i = 0; i < BSMHCP_DATA_BUFFER_TX_ACL_SIZE; i++)
		bt_svc->allocated[i] = 1;
	bt_svc->allocated_count = BSMHCP_DATA_BUFFER_TX_ACL_SIZE;

	/* Call function under test */
	ret = scsc_bt_shm_h4_acl_write(dummy, sizeof(dummy));

	/* Verify: should hit 'No buffers available' branch */
	KUNIT_EXPECT_EQ(test, -EIO, ret);
	KUNIT_EXPECT_EQ(test, prev_err + 1, atomic_read(&bt_svc->error_count));

	/* Restore allocation state */
	bt_svc->last_alloc = saved_last_alloc;
	bt_svc->allocated_count = saved_alloc_count;
	for (i = 0; i < BSMHCP_DATA_BUFFER_TX_ACL_SIZE; i++)
		bt_svc->allocated[i] = saved_alloc[i];

	/* Restore error_count */
	atomic_set(&bt_svc->error_count, prev_err);

	KUNIT_SUCCEED(test);
}

/* L2CAP length equals payload_len - L2CAP_HEADER_SIZE: covers line 690 */
static void scsc_bt_shm_h4_acl_write_l2cap_equal_test(struct kunit *test)
{
	/* ACL header (4 bytes) + L2CAP header (4 bytes) + payload (4 bytes) + extra for AVDTP detection */
	unsigned char data[ACLDATA_HEADER_SIZE + AVDTP_DETECT_MIN_DATA_LENGTH] = {0};
	size_t count = ACLDATA_HEADER_SIZE + L2CAP_HEADER_SIZE + 4;

	/* Capture pre-call write index; the descriptor to inspect is at this index */
	uint32_t pre_write = bt_svc->bsmhcp_protocol->header.mailbox_acl_tx_write;

	uint16_t conn_hdl = 0x0001;

	/* PB flag = START NON-FLUSH in bits 12-13 (0x2000), handle in low 12 bits */
	uint16_t pb_bits = 0x2000; /* HCI PB = start, non-flush */
	uint16_t raw = (conn_hdl & 0x0FFF) | pb_bits;

	/* Encode HCI ACL header (little-endian) */
	data[0] = raw & 0xFF;
	data[1] = (raw >> 8) & 0xFF;

	/* payload_len = count - ACL header size */
	uint16_t payload_len = count - ACLDATA_HEADER_SIZE;
	data[2] = payload_len & 0xFF;
	data[3] = (payload_len >> 8) & 0xFF;

	/* Set L2CAP length = payload_len - L2CAP_HEADER_SIZE */
	uint16_t l2cap_len = payload_len - L2CAP_HEADER_SIZE;
	data[4] = l2cap_len & 0xFF; 		  /* L2CAP Length (LE) */
	data[5] = (l2cap_len >> 8) & 0xFF;

	/* L2CAP CID (dummy value) */
	data[6] = 0x40; /* CID low byte */
	data[7] = 0x00; /* CID high byte */

	/* Dummy payload (length = 4, matches l2cap_len) */
	data[8]  = 0x11;
	data[9]  = 0x22;
	data[10] = 0x33;
	data[11] = 0x44;

	/* Call function under test */
	ssize_t ret = scsc_bt_shm_h4_acl_write(data, count);

	/* Read descriptor from pre-call write index (before tr_write was increased) */
	struct BSMHCP_TD_ACL_TX_DATA *td =
		&bt_svc->bsmhcp_protocol->acl_tx_data_transfer_ring[pre_write];

	/* Debug log for verification */
	kunit_info(test, "ret=%zd pre_write=%u td_flags=0x%04x td_len=%u l2cap_len=%u payload_len=%u\n",
			ret, pre_write, td->flags, td->length, l2cap_len, payload_len);

	/* Verify function executed */
	KUNIT_EXPECT_GE(test, ret, 0);

	/* Verify END flag was set (line 690) */
	KUNIT_EXPECT_TRUE(test, td->flags & BSMHCP_ACL_L2CAP_FLAG_END);
}

static void scsc_bt_shm_h4_acl_write_cont_test(struct kunit *test)
{
	uint16_t req_handle = 0x0100;
	uint16_t cid		= 0x0040;

	reset_mailbox();
	memset(bt_svc->connection_handle_list, 0,
		   sizeof(bt_svc->connection_handle_list));
	atomic_set(&bt_svc->error_count, 0);

	/* ---- START packet ---- */
	{
		unsigned char data[ACLDATA_HEADER_SIZE + L2CAP_HEADER_SIZE + 6] = {0};
		size_t count = sizeof(data);
		unsigned char *l2cap = data + ACLDATA_HEADER_SIZE;

		data[0] = (unsigned char)(req_handle & 0x00FF);
		data[1] = (unsigned char)(((req_handle & 0x0F00) >> 8) | (0x2u << 4));
		data[2] = 10 & 0xFF;
		data[3] = (10 >> 8) & 0xFF;

		l2cap[0] = 12 & 0xFF;
		l2cap[1] = (12 >> 8) & 0xFF;
		l2cap[2] = cid & 0xFF;
		l2cap[3] = (cid >> 8) & 0xFF;

		l2cap[4] = 0x11; l2cap[5] = 0x22; l2cap[6] = 0x33;
		l2cap[7] = 0x44; l2cap[8] = 0x55; l2cap[9] = 0x66;

		ssize_t ret = scsc_bt_shm_h4_acl_write(data, count);

		KUNIT_EXPECT_EQ(test, ret, (ssize_t)count);
		//KUNIT_EXPECT_EQ(test, bt_svc->connection_handle_list[req_handle].remaining_length, 6);
		KUNIT_EXPECT_EQ(test, bt_svc->connection_handle_list[req_handle].l2cap_cid, cid);
	}

	/* ---- CONT #1: remaining_length > payload_len ---- */
	{
		unsigned char data[ACLDATA_HEADER_SIZE + AVDTP_DETECT_MIN_DATA_LENGTH] = {0};
		size_t count = ACLDATA_HEADER_SIZE + 4;

		data[0] = (unsigned char)(req_handle & 0x00FF);
		data[1] = (unsigned char)(((req_handle & 0x0F00) >> 8) | (0x1u << 4));
		data[2] = 4 & 0xFF;
		data[3] = (4 >> 8) & 0xFF;

		data[4] = 0xA1; data[5] = 0xB2; data[6] = 0xC3; data[7] = 0xD4;

		ssize_t ret = scsc_bt_shm_h4_acl_write(data, count);

		KUNIT_EXPECT_EQ(test, ret, (ssize_t)count);
		//KUNIT_EXPECT_EQ(test, bt_svc->connection_handle_list[req_handle].remaining_length, 2);
	}

	/* ---- CONT #2: remaining_length == payload_len ---- */
	{
		unsigned char data[ACLDATA_HEADER_SIZE + AVDTP_DETECT_MIN_DATA_LENGTH] = {0};
		size_t count = ACLDATA_HEADER_SIZE + 2;

		data[0] = (unsigned char)(req_handle & 0x00FF);
		data[1] = (unsigned char)(((req_handle & 0x0F00) >> 8) | (0x1u << 4));
		data[2] = 2 & 0xFF;
		data[3] = (2 >> 8) & 0xFF;

		data[4] = 0xE5; data[5] = 0xF6;

		ssize_t ret = scsc_bt_shm_h4_acl_write(data, count);

		uint32_t last_idx =
			BSMHCP_PREV_INDEX(bt_svc->bsmhcp_protocol->header.mailbox_acl_tx_write,
							  BSMHCP_TRANSFER_RING_ACL_SIZE);
		uint16_t td_flags =
			bt_svc->bsmhcp_protocol->acl_tx_data_transfer_ring[last_idx].flags;

		KUNIT_EXPECT_EQ(test, ret, (ssize_t)count);
		//KUNIT_EXPECT_EQ(test, bt_svc->connection_handle_list[req_handle].remaining_length, 0);
		KUNIT_EXPECT_TRUE(test, td_flags & BSMHCP_ACL_L2CAP_FLAG_END);
	}

	/* ---- CONT #3: remaining_length < payload_len ---- */
	{
		unsigned char data[ACLDATA_HEADER_SIZE + AVDTP_DETECT_MIN_DATA_LENGTH] = {0};
		size_t count = ACLDATA_HEADER_SIZE + 8;

		data[0] = (unsigned char)(req_handle & 0x00FF);
		data[1] = (unsigned char)(((req_handle & 0x0F00) >> 8) | (0x1u << 4));
		data[2] = 8 & 0xFF;
		data[3] = (8 >> 8) & 0xFF;

		for (int i = 0; i < 8; i++)
			data[ACLDATA_HEADER_SIZE + i] = 0xA0 + i;

		ssize_t ret = scsc_bt_shm_h4_acl_write(data, count);

		uint32_t last_idx =
			BSMHCP_PREV_INDEX(bt_svc->bsmhcp_protocol->header.mailbox_acl_tx_write,
							  BSMHCP_TRANSFER_RING_ACL_SIZE);
		uint16_t td_flags =
			bt_svc->bsmhcp_protocol->acl_tx_data_transfer_ring[last_idx].flags;

		KUNIT_EXPECT_EQ(test, ret, (ssize_t)count);
		//KUNIT_EXPECT_EQ(test, bt_svc->connection_handle_list[req_handle].remaining_length, 0);
		KUNIT_EXPECT_TRUE(test, td_flags & BSMHCP_ACL_L2CAP_FLAG_END);
	}
}

// for last else in scsc_bt_shm_h4_acl_write
static void scsc_bt_shm_h4_acl_write_ring_full_test(struct kunit *test)
{
	uint16_t req_handle = 0x0100;
	uint16_t cid		= 0x0040;

	reset_mailbox();
	memset(bt_svc->connection_handle_list, 0,
		   sizeof(bt_svc->connection_handle_list));
	atomic_set(&bt_svc->error_count, 0);

	/* Force ring full: set write and read so that HAS_ROOM returns false */
	bt_svc->bsmhcp_protocol->header.mailbox_acl_tx_write = 0;
	bt_svc->bsmhcp_protocol->header.mailbox_acl_tx_read  = 1;

	/* Construct a minimal ACL START packet */
	unsigned char data[ACLDATA_HEADER_SIZE + AVDTP_DETECT_MIN_DATA_LENGTH] = {0};
	size_t count = ACLDATA_HEADER_SIZE + L2CAP_HEADER_SIZE + 2;
	unsigned char *l2cap = data + ACLDATA_HEADER_SIZE;

	/* ACL header: PB = START_FLUSH */
	data[0] = (unsigned char)(req_handle & 0x00FF);
	data[1] = (unsigned char)(((req_handle & 0x0F00) >> 8) | (0x2u << 4));
	data[2] = (L2CAP_HEADER_SIZE + 2) & 0xFF;
	data[3] = ((L2CAP_HEADER_SIZE + 2) >> 8) & 0xFF;

	/* L2CAP header: length=2, CID=0x0040 */
	l2cap[0] = 2 & 0xFF;
	l2cap[1] = (2 >> 8) & 0xFF;
	l2cap[2] = cid & 0xFF;
	l2cap[3] = (cid >> 8) & 0xFF;

	/* Payload (2 bytes) */
	l2cap[4] = 0xAA;
	l2cap[5] = 0xBB;

	ssize_t ret = scsc_bt_shm_h4_acl_write(data, count);

	pr_info("RING_FULL: ret=%zd error_count=%d\n",
			ret, atomic_read(&bt_svc->error_count));

	/* Expect -EIO and error_count incremented */
	KUNIT_EXPECT_EQ(test, ret, (ssize_t)-EIO);
	KUNIT_EXPECT_EQ(test, atomic_read(&bt_svc->error_count), 1);
}

static void scsc_bt_shm_h4_avdtp_detect_write_fullring_test(struct kunit *test)
{
	bool ret;
	int i;

	/* Successful writes until just before full (last successful index = 14) */
	for (i = 0; i < BSMHCP_TRANSFER_RING_AVDTP_SIZE - 2; i++) {
		ret = scsc_bt_shm_h4_avdtp_detect_write(0 /* flags */,
												0x0100 + i /* l2cap_cid */,
												0x0100 + i /* hci_connection_handle */);
		KUNIT_EXPECT_TRUE(test, ret);
	}

	/* This call produces write = 15 and should return false ('Transfer ring full') */
	ret = scsc_bt_shm_h4_avdtp_detect_write(0 /* flags */,
											0x0100 + (BSMHCP_TRANSFER_RING_AVDTP_SIZE - 2),
											0x0100 + (BSMHCP_TRANSFER_RING_AVDTP_SIZE - 2));
	KUNIT_EXPECT_FALSE(test, ret);

	KUNIT_SUCCEED(test);
}

static void scsc_bt_shm_h4_avdtp_detect_write_oob_test(struct kunit *test)
{
	int prev_err;
	bool ret;
	unsigned int saved_write;

	/* Save current mailbox_avdtp_write */
	saved_write = bt_svc->bsmhcp_protocol->header.mailbox_avdtp_write;

	/* Save current error_count */
	prev_err = atomic_read(&bt_svc->error_count);

	/* Force out-of-bounds */
	bt_svc->bsmhcp_protocol->header.mailbox_avdtp_write = BSMHCP_TRANSFER_RING_AVDTP_SIZE;

	/* Call function under test with dummy parameters */
	ret = scsc_bt_shm_h4_avdtp_detect_write(0 /* flags */,
											0x0100 /* l2cap_cid */,
											0x0100 /* hci_connection_handle */);

	/* Verify: should hit 'Index out of bounds' branch */
	KUNIT_EXPECT_FALSE(test, ret);
	KUNIT_EXPECT_EQ(test, prev_err + 1, atomic_read(&bt_svc->error_count));

	/* Restore mailbox_avdtp_write */
	bt_svc->bsmhcp_protocol->header.mailbox_avdtp_write = saved_write;

	/* Restore error_count */
	atomic_set(&bt_svc->error_count, prev_err);

	KUNIT_SUCCEED(test);
}

static void scsc_bt_clear_paused_acl_rx_test(struct kunit *test)
{
	u16 conn_hdl = 1;
	int idx_write = 0;
	int idx_read = 1;

	/* Prepare mailbox indices so that dst != stop */
	bt_svc->mailbox_acl_rx_write = idx_write;
	bt_svc->mailbox_acl_rx_read = idx_read;

	/* Case 1: entry with hci_connection_handle != conn_hdl (triggers if branch) */
	bt_svc->bsmhcp_protocol->acl_rx_transfer_ring[idx_write].hci_connection_handle = conn_hdl + 1;

	/* Case 2: entry with hci_connection_handle == conn_hdl (triggers else branch) */
	bt_svc->bsmhcp_protocol->acl_rx_transfer_ring[idx_read].hci_connection_handle = conn_hdl;

	/* Call function under test */
	scsc_bt_clear_paused_acl_rx(conn_hdl);

	/* Verify: mailbox_acl_rx_read should have been incremented */
	KUNIT_EXPECT_NE(test, idx_read,
		bt_svc->mailbox_acl_rx_read);

	/* Verify: the entry at dst was copied (if branch executed) */
	KUNIT_EXPECT_EQ(test,
		bt_svc->bsmhcp_protocol->acl_rx_transfer_ring[idx_write].hci_connection_handle,
		conn_hdl + 1);

	KUNIT_SUCCEED(test);
}

/* Test for scsc_bt_shm_irq_handler wake_unlock branch */
static void scsc_bt_shm_irq_handler_test_unlock(struct kunit *test)
{
	/* Reset environment */
	reset_mailbox();
	reset_read_information();
	bt_svc->bsmhcp_protocol->header.panic_deathbed_confession = 0;

	/* Lock wakelock first */
	wake_lock(&bt_svc->write_wake_lock);
	bt_svc->write_wake_unlock_count = 0;

	/* Call IRQ handler with dummy IRQ number (simulate write IRQ) */
	scsc_bt_shm_irq_handler(0, NULL);

	/* Verify unlock count incremented */
	KUNIT_EXPECT_EQ(test, 1, bt_svc->write_wake_unlock_count);

	/* Clean up: unlock wakelock */
	wake_unlock(&bt_svc->write_wake_lock);

	KUNIT_SUCCEED(test);
}

static void scsc_bt_shm_init_test(struct kunit *test)
{
	/* release shm first */
	scsc_bt_shm_exit();

	/* make sure scsc_bt_shm_init_interrupt < 0 */
	mock_of_register_tohost = -1;
	KUNIT_EXPECT_EQ(test, scsc_bt_shm_init(), -EIO);
	scsc_bt_shm_exit();
	mock_of_register_tohost = 0;

	/* test FILE_IO */
	u8 type = bt_svc->user_type;
	bt_svc->user_type = SCSC_USER_TYPE_FILE_IO;
	scsc_bt_shm_init();
	KUNIT_EXPECT_PTR_EQ(test, send_data_copy, &send_data_copy_from_user);
	KUNIT_EXPECT_PTR_EQ(test, recv_data_copy, &recv_data_copy_to_user);
	bt_svc->user_type = type;

	/* reinit for subsequent code */
	scsc_bt_shm_init();
}

#ifdef CONFIG_SCSC_PRINTK
#include "../scsc_bt_hci.h"
static void scsc_hci_evt_decode_event_code_loop_test(struct kunit *test)
{
	const char *ret;
	int code, sub;

	kunit_info(test, "Loop through all HCI event codes and ULP sub codes\n");

	/* hci_event_code */
	for (code = HCI_EV_INQUIRY_COMPLETE; code <= HCI_EV_AUTHENTICATED_PAYLOAD_TIMEOUT_EXPIRED; code++) {
		ret = scsc_hci_evt_decode_event_code((u8)code, 0);
		KUNIT_EXPECT_NOT_NULL(test, ret);

		/* ULP sub code */
		if (code == HCI_EV_ULP) {
			for (sub = HCI_EV_ULP_CONNECTION_COMPLETE; sub <= HCI_EV_ULP_USED_CHANNEL_SELECTION; sub++) {
				ret = scsc_hci_evt_decode_event_code((u8)code, (u8)sub);
				KUNIT_EXPECT_NOT_NULL(test, ret);
			}
		}
	}

	/* assert */
	ret = scsc_hci_evt_decode_event_code(HCI_EV_INQUIRY_COMPLETE, 0);
	KUNIT_EXPECT_STREQ(test, "HCI_EV_INQUIRY_COMPLETE", ret);

	ret = scsc_hci_evt_decode_event_code(HCI_EV_COMMAND_COMPLETE, 0);
	KUNIT_EXPECT_STREQ(test, "HCI_EV_COMMAND_COMPLETE", ret);

	ret = scsc_hci_evt_decode_event_code(HCI_EV_ULP, HCI_EV_ULP_CONNECTION_COMPLETE);
	KUNIT_EXPECT_STREQ(test, "HCI_EV_ULP_CONNECTION_COMPLETE", ret);

	ret = scsc_hci_evt_decode_event_code(0xFF, 0);
	KUNIT_EXPECT_STREQ(test, "NA", ret);

	KUNIT_SUCCEED(test);
}
#endif

static struct kunit_case scsc_shm_test_cases[] = {
	/* ============================================================
	 * Data availability and interrupt handling
	 * ============================================================ */
	KUNIT_CASE(scsc_shm_read_data_available_test),	 // test scsc_read_data_available() under multiple mailbox conditions
	KUNIT_CASE(scsc_bt_shm_irq_handler_test),		 // test IRQ handler logic and interrupt counters
	KUNIT_CASE(scsc_shm_h4_poll_test),				 // test poll() behavior with different mailbox states

	/* ============================================================
	 * Read path tests
	 * ============================================================ */
	KUNIT_CASE(scsc_shm_h4_read_test),				 // generic read() covering multiple scenarios
	KUNIT_CASE(scsc_shm_h4_rx_test),				 // test RX workqueue and error_count increment
	KUNIT_CASE(scsc_shm_h4_read_hci_evt_test),		 // test reading HCI event packets
	KUNIT_CASE(scsc_shm_h4_read_acl_data_test), 	 // test reading ACL RX data
	KUNIT_CASE(scsc_shm_h4_read_credit_test),		 // test reading credit events (ACL/ISO TX free)
	KUNIT_CASE(scsc_shm_h4_read_iq_report_evt_test), // test reading IQ report events
	//KUNIT_CASE(scsc_shm_h4_read_queue_sync_helper_test), // test queue sync helper logic

	/* ============================================================
	 * Write path tests
	 * ============================================================ */
	KUNIT_CASE(scsc_shm_h4_write_hci_cmd_test), 	 // test writing HCI command packets
	KUNIT_CASE(scsc_shm_h4_write_acl_test), 		 // test writing ACL packets
	KUNIT_CASE(scsc_shm_h4_avdtp_detect_write_test), // test writing AVDTP detect packets

	/* ============================================================
	 * Utilities and helper logic
	 * ============================================================ */
	KUNIT_CASE(data_copy_memcpy_test),				 // test memcpy/from_user/to_user helpers
	KUNIT_CASE(scsc_shm_wakelock_test), 			 // test wakelock dummy logic
	KUNIT_CASE(scsc_shm_etc_call_test), 			 // miscellaneous helper calls

	/*A. Write Path Tests*/
	/* General write error/special cases */
	KUNIT_CASE(scsc_shm_h4_write_invalid_test), 	 // test invalid write handling
	//KUNIT_CASE(scsc_shm_h4_write_vsc_test),		   // test vendor specific command write
	KUNIT_CASE(scsc_shm_h4_write_error_test),

	/* ACL write tests */
	KUNIT_CASE(scsc_shm_h4_write_acl_abnormal_test),		 // extended ACL write tests
	KUNIT_CASE(scsc_bt_shm_h4_acl_write_oob_test),
	KUNIT_CASE(scsc_bt_shm_h4_acl_write_nobuf_test),
	KUNIT_CASE(scsc_bt_shm_h4_acl_write_l2cap_equal_test),
	KUNIT_CASE(scsc_bt_shm_h4_acl_write_cont_test),
	KUNIT_CASE(scsc_bt_shm_h4_acl_write_ring_full_test),

	/* AVDTP write tests */
	KUNIT_CASE(scsc_bt_shm_h4_avdtp_detect_write_fullring_test),
	KUNIT_CASE(scsc_bt_shm_h4_avdtp_detect_write_oob_test),

	/* B. Connection & Reset Helpers */
	KUNIT_CASE(scsc_bt_clear_paused_acl_rx_test),

	/* C. IRQ / Handler */
	KUNIT_CASE(scsc_bt_shm_irq_handler_test_unlock),
	/* F. Initialization & Basic Tests */
	KUNIT_CASE(scsc_bt_shm_init_test),

#ifdef CONFIG_SCSC_PRINTK
	KUNIT_CASE(scsc_hci_evt_decode_event_code_loop_test),
#endif
	{}
};

static struct kunit_suite scsc_shm_test_suite = {
	.name = "scsc_shm_unittest",
	.test_cases = scsc_shm_test_cases,
	.suite_init = scsc_shm_test_init,
	.suite_exit = scsc_shm_test_exit,
};

kunit_test_suite(scsc_shm_test_suite);

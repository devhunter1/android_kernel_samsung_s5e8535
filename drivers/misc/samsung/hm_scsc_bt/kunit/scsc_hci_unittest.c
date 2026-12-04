/******************************************************************************
 *                                                                            *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd. All rights reserved       *
 *                                                                            *
 * Bluetooth Driver Unittest for KUNIT                                        *
 *                                                                            *
 ******************************************************************************/
#include <kunit/test.h>

#ifdef CONFIG_SCSC_BT_USE_HCI_DEV

#include <linux/module.h> // For module macros if needed outside main file
#include <linux/skbuff.h>
#include <linux/wait.h>
#include <net/bluetooth/bluetooth.h>
#include <net/bluetooth/hci.h>
#include <net/bluetooth/hci_core.h>


/******************************************************************************
 * Mock
 ******************************************************************************/
#ifndef UNUSED
#define UNUSED(x) ((void)(x))
#endif

// mock parameters
static int mock_hci_register_dev_ret = 0;
static int mock_open_ret = 0;
static int mock_bt_fs_write_ret = 0; // Can simulate errors or partial writes

// function definition
#define hci_recv_frame mock_hci_recv_frame
#define hci_register_dev mock_hci_register_dev
#define hci_unregister_dev mock_hci_unregister_dev

// function mocked
static int mock_hci_recv_frame(struct hci_dev *hdev, struct sk_buff *skb)
{
	UNUSED(hdev);
	UNUSED(skb);

	return 0;
}

static int mock_hci_register_dev(struct hci_dev *hdev)
{
	UNUSED(hdev);

	return mock_hci_register_dev_ret;
}

static void mock_hci_unregister_dev(struct hci_dev *hdev)
{
	UNUSED(hdev);

	return;
}

static ssize_t mock_write(struct file *filp, const char __user *buf, size_t count, loff_t *f_pos)
{
	UNUSED(filp);
	UNUSED(buf);
	UNUSED(f_pos);

	// <0 for err; >0 for result; ==0 for count
	if (mock_bt_fs_write_ret != 0)
		return mock_bt_fs_write_ret;
	else
		return count;
}

static int mock_open(struct inode *inode, struct file *filp)
{
	UNUSED(inode);
	UNUSED(filp);

	return mock_open_ret;
}

static int mock_release(struct inode *inode, struct file *filp)
{
	UNUSED(inode);
	UNUSED(filp);

	return 0;
}

static const struct file_operations mock_fs = {
	.write = mock_write,
	.open = mock_open,
	.release = mock_release,
};


/******************************************************************************
 * Include the code under test
 ******************************************************************************/
#include "../scsc_hci.c"


/******************************************************************************
 * Test target code
 ******************************************************************************/
static void test_env_setup(struct kunit *test)
{
	// Reset mocks parameters
	mock_hci_register_dev_ret = 0;
	mock_open_ret = 0;
	mock_bt_fs_write_ret = 0;

	// make sure hdev is null before get
	KUNIT_ASSERT_NULL(test, hdev);
	hdev = hci_alloc_dev_priv(0);
	KUNIT_ASSERT_NOT_NULL(test, hdev);

	bt_fs = &mock_fs;
}

static void test_env_cleanup(struct kunit *test)
{
	UNUSED(test);
	if (hdev) {
		hci_free_dev(hdev);
		hdev = NULL;
	}

	// Reset global pointers
	bt_fs = NULL;
	error_count_ref = NULL;
	read_wait_ref = NULL;
	dev_ref = NULL;
	terminate_recv = false;

	// reset rx_skb is not need
	// scsc_data.rx_skb = NULL;
}

// Test _h4_recv_buf with valid ACL packet
static void test_scsc_hci__h4_recv_buf_acl_valid(struct kunit *test)
{
	test_env_setup(test);
	struct sk_buff *skb = NULL;
	unsigned char acl_data[] = {HCI_ACLDATA_PKT, 0x01, 0x00, 0x04, 0x00, 't', 'e', 's', 't'}; // Len=4
	int len = sizeof(acl_data);

	kunit_info(test, "_h4_recv_buf valid");
	skb = _h4_recv_buf(hdev, skb, acl_data, len);

	KUNIT_EXPECT_NULL(test, skb);  // always null

	test_env_cleanup(test);
}

// Test _h4_recv_buf with invalid packet type
static void test_scsc_hci__h4_recv_buf_invalid_type(struct kunit *test)
{
	test_env_setup(test);

	struct sk_buff *skb = NULL;
	unsigned char invalid_data[] = {0xFF, 0x01}; // Unknown type

	kunit_info(test, "_h4_recv_buf invalid type");
	skb = _h4_recv_buf(hdev, skb, invalid_data, sizeof(invalid_data));

	// Expect error
	KUNIT_EXPECT_TRUE(test, IS_ERR(skb));
	KUNIT_EXPECT_EQ(test, PTR_ERR(skb), -EILSEQ);

	test_env_cleanup(test);
}

// Test _h4_recv_buf invalid buff for oversize
static void test_scsc_hci__h4_recv_buf_acl_oversized(struct kunit *test)
{
	test_env_setup(test);

	struct sk_buff *skb = NULL;
	unsigned char acl_oversized[] = {HCI_ACLDATA_PKT, 0x01, 0x00, 0xFF, 0xFF}; // Handle=0x0001, Len=0xFFFF (Little Endian)
	int len = sizeof(acl_oversized);

	kunit_info(test, "_h4_recv_buf acl oversize");
	skb = _h4_recv_buf(hdev, skb, acl_oversized, len);

	KUNIT_EXPECT_TRUE(test, IS_ERR(skb));

	test_env_cleanup(test);
}

// In scsc_hci_unittest.c
static void test_scsc_hci__h4_recv_buf_event_incomplete(struct kunit *test)
{
	test_env_setup(test);

	struct sk_buff *skb = NULL;
	// Event packet declaring 255 bytes of data, but only providing 1 byte
	unsigned char event_incomplete[] = {HCI_EVENT_PKT, 0x01, 0xFF, 0xAA}; // AA is the single data byte, not 255 bytes
	int len = sizeof(event_incomplete);

	kunit_info(test, "_h4_recv_buf acl event incomplete");
	skb = _h4_recv_buf(hdev, skb, event_incomplete, len);

	KUNIT_EXPECT_FALSE(test, IS_ERR(skb));
	KUNIT_EXPECT_NOT_NULL(test, skb);

	// Clean up the returned skb if not consumed
	if (skb && !IS_ERR(skb)) {
		kfree_skb(skb);
	}

	test_env_cleanup(test);
}

// Test _h4_recv_buf when input skb is an error pointer (e.g., from previous failure)
static void test_scsc_hci__h4_recv_buf_skb_errptr(struct kunit *test)
{
	test_env_setup(test);

	// Simulate a previous reassembly failure: pass in an ERR_PTR as skb
	struct sk_buff *skb = ERR_PTR(-ENOMEM);

	// Valid HCI event packet: Event code 0x01, length 0
	unsigned char valid_event[] = {HCI_EVENT_PKT, 0x01, 0x00};
	int len = sizeof(valid_event);

	kunit_info(test, "_h4_recv_buf with IS_ERR(skb) input");

	// This should trigger: if (IS_ERR(skb)) skb = NULL;
	skb = _h4_recv_buf(hdev, skb, valid_event, len);

	// After processing a complete valid packet, _h4_recv_buf returns NULL
	KUNIT_EXPECT_NULL(test, skb);

	test_env_cleanup(test);
}

// Test scsc_hci_recv_frame when terminate_recv is true
static void test_scsc_hci_recv_frame_terminate(struct kunit *test)
{
	test_env_setup(test);

	terminate_recv = true;
	unsigned char dummy_data[] = {HCI_EVENT_PKT, 0x00}; // Minimal valid start

	kunit_info(test, "scsc_hci_recv_frame terminate");
	int ret = scsc_hci_recv_frame(dummy_data, sizeof(dummy_data));

	KUNIT_EXPECT_EQ(test, ret, 0); // Should return 0 immediately
	KUNIT_EXPECT_PTR_EQ(test, scsc_data.rx_skb, (struct sk_buff *)NULL);

	test_env_cleanup(test);
}

// Test scsc_hci_recv_frame normal operation
static void test_scsc_hci_recv_frame_normal(struct kunit *test)
{
	test_env_setup(test);

	terminate_recv = false;
	unsigned char evt_data[] = {HCI_EVENT_PKT, 0x01, 0x00}; // Event code 0x01, len 0

	kunit_info(test, "scsc_hci_recv_frame normal");
	int ret = scsc_hci_recv_frame(evt_data, sizeof(evt_data));

	KUNIT_EXPECT_EQ(test, ret, sizeof(evt_data)); // Should return input length

	test_env_cleanup(test);
}

// Test scsc_hci_recv_frame reassembly error handling
static void test_scsc_hci_recv_frame_reassembly_error(struct kunit *test)
{
	test_env_setup(test);

	terminate_recv = false;
	unsigned char invalid_pkt_start[] = {0xFE}; // Feed invalid packet type

	kunit_info(test, "scsc_hci_recv_frame unknown type");
	int ret = scsc_hci_recv_frame(invalid_pkt_start, sizeof(invalid_pkt_start));

	KUNIT_EXPECT_LT(test, ret, 0);
	KUNIT_EXPECT_EQ(test, ret, -EILSEQ);  // -EILSEQ for unknown packet type
	KUNIT_EXPECT_PTR_EQ(test, scsc_data.rx_skb, (struct sk_buff *)NULL);  // rx_skb should be cleared

	test_env_cleanup(test);
}

// Test scsc_hci_send_frame normal operation, cmd/acl/sco
static void test_scsc_hci_send_frame_normal(struct kunit *test)
{
	test_env_setup(test);

	// create data for send.
	// It's just a test, so there's no need to fill in the information strictly.
	char test_str[]="sscr kunit";
	unsigned int str_len = sizeof(test_str)-1;
	unsigned int len = sizeof(test_str);  // str_len + 1

	// restore cmd_tx and byte_tx
	unsigned int cmd_tx = hdev->stat.cmd_tx;
	unsigned int byte_tx = hdev->stat.byte_tx;
	unsigned int acl_tx = hdev->stat.acl_tx;
	unsigned int sco_tx = hdev->stat.sco_tx;

	/*test HCI_COMMAND_PKT*/
	// Prepare an SKB
	struct sk_buff *skb = bt_skb_alloc(len, GFP_KERNEL);  // make sure len is bigger then str_len+1
	KUNIT_ASSERT_NOT_NULL(test, skb);

	// Set packet type and put some data
	hci_skb_pkt_type(skb) = HCI_COMMAND_PKT;
	memcpy(skb_put(skb, str_len), test_str, str_len);

	mock_bt_fs_write_ret = 0; // Indicate full write success
	kunit_info(test, "scsc_hci_send_frame bt_fs->write normal\n");
	int ret = scsc_hci_send_frame(hdev, skb); // skb is consumed/kfreed here

	KUNIT_EXPECT_EQ(test, ret, (1+str_len));  // 1 byte for type + str_len for data
	KUNIT_EXPECT_EQ(test, hdev->stat.cmd_tx, (cmd_tx+1U));
	KUNIT_EXPECT_EQ(test, hdev->stat.byte_tx, (unsigned)(byte_tx+1U+str_len));

	byte_tx = hdev->stat.byte_tx;  // restore byte_tx for the next test

	/*test HCI_ACLDATA_PKT*/
	skb = bt_skb_alloc(len, GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, skb);

	hci_skb_pkt_type(skb) = HCI_ACLDATA_PKT;
	memcpy(skb_put(skb, str_len), test_str, str_len);

	ret = scsc_hci_send_frame(hdev, skb);

	KUNIT_EXPECT_EQ(test, ret, (1+str_len));
	KUNIT_EXPECT_EQ(test, hdev->stat.acl_tx, (acl_tx+1U));
	KUNIT_EXPECT_EQ(test, hdev->stat.byte_tx, (unsigned)(byte_tx+1U+str_len));

	byte_tx = hdev->stat.byte_tx;

	/*test HCI_SCODATA_PKT*/
	skb = bt_skb_alloc(len, GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, skb);

	hci_skb_pkt_type(skb) = HCI_SCODATA_PKT;
	memcpy(skb_put(skb, str_len), test_str, str_len);

	ret = scsc_hci_send_frame(hdev, skb);

	KUNIT_EXPECT_EQ(test, ret, (1+str_len));
	KUNIT_EXPECT_EQ(test, hdev->stat.sco_tx, (sco_tx+1U));
	KUNIT_EXPECT_EQ(test, hdev->stat.byte_tx, (unsigned)(byte_tx+1U+str_len));

	//byte_tx = hdev->stat.byte_tx;  // test ended, don't need restore

	test_env_cleanup(test);
}

// Test scsc_hci_send_frame write error handling
static void test_scsc_hci_send_frame_write_error(struct kunit *test)
{
	test_env_setup(test);

	struct sk_buff *skb = bt_skb_alloc(10, GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, skb);
	hci_skb_pkt_type(skb) = HCI_ACLDATA_PKT;
	memcpy(skb_put(skb, 3), "ACL", 3);

	// Simulate write error
	mock_bt_fs_write_ret = -EIO;
	kunit_info(test, "scsc_hci_send_frame bt_fs->write error\n");
	int ret = scsc_hci_send_frame(hdev, skb);

	KUNIT_EXPECT_EQ(test, ret, -EIO);
	KUNIT_EXPECT_EQ(test, hdev->stat.acl_tx, 0U);
	KUNIT_EXPECT_EQ(test, hdev->stat.byte_tx, 0U);

	test_env_cleanup(test);
}

static void test_scsc_hci_open_close(struct kunit *test)
{
	test_env_setup(test);

	/*unittest open*/
	kunit_info(test, "scsc_hci_open\n");
	int ret = scsc_hci_open(hdev);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_FALSE(test, terminate_recv);
	int (*expected_flush_fn)(struct hci_dev *) = scsc_hci_flush;
	KUNIT_EXPECT_PTR_EQ(test, hdev->flush, expected_flush_fn);

	/*unittest flush*/
	kunit_info(test, "scsc_hci_flush\n");
	ret = hdev->flush(hdev);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/*unittest setup_diag*/
	kunit_info(test, "scsc_hci_setup_diag\n");
	ret = scsc_hci_setup_diag(hdev, true);
	KUNIT_EXPECT_TRUE(test, test_bit(HCI_QUIRK_NON_PERSISTENT_SETUP, (unsigned long *)&hdev->quirks));
	KUNIT_EXPECT_EQ(test, ret, 0);

	/*unittest close*/
	kunit_info(test, "scsc_hci_close\n");
	ret = scsc_hci_close(hdev);
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_TRUE(test, terminate_recv);
	KUNIT_EXPECT_NULL(test, hdev->flush);

	test_env_cleanup(test);
}

static void test_scsc_hci_setup_shutdown(struct kunit *test)
{
	test_env_setup(test);

	/* unittest setup, first call for AIDL */
	kunit_info(test, "scsc_hci_setup\n");
	int ret = scsc_hci_setup(hdev);
	KUNIT_EXPECT_EQ(test, ret, -EAGAIN);
	KUNIT_EXPECT_TRUE(test, test_bit(HCI_QUIRK_NON_PERSISTENT_DIAG, (unsigned long *)&hdev->quirks));
	KUNIT_EXPECT_TRUE(test, hci_dev_test_flag(hdev, HCI_VENDOR_DIAG));
	int (*expected_setup_fn)(struct hci_dev *, bool ) = scsc_hci_setup_diag;
	KUNIT_EXPECT_PTR_EQ(test, hdev->set_diag, expected_setup_fn);

	/* unittest setup, second call for bt_fs->open and succeed */
	mock_open_ret = 0;
	ret = scsc_hci_setup(hdev);
	KUNIT_EXPECT_EQ(test, ret, 0);
	int (*expected_shutdown_fn)(struct hci_dev *) = scsc_hci_shutdown;
	KUNIT_EXPECT_PTR_EQ(test, hdev->shutdown, expected_shutdown_fn);

	/* unittest setup, third call for open fail */
	mock_open_ret = -ENOENT;
	ret = scsc_hci_setup(hdev);
	KUNIT_EXPECT_EQ(test, ret, -ENOENT);
	mock_open_ret = 0;

	/*unittest shutdown*/
	atomic_t test_error_count;
	wait_queue_head_t test_read_wait;
	atomic_set(&test_error_count, 5);
	init_waitqueue_head(&test_read_wait);

	// Link globals for shutdown test
	error_count_ref = &test_error_count;
	read_wait_ref = &test_read_wait;

	// Capture initial state
	int initial_error_count = atomic_read(&test_error_count);

	kunit_info(test, "scsc_hci_shutdown\n");
	ret = scsc_hci_shutdown(hdev); // Calls release

	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_TRUE(test, terminate_recv);

	// Check error count incremented
	KUNIT_EXPECT_EQ(test, atomic_read(&test_error_count), initial_error_count + 1);

	// Reset links
	error_count_ref = NULL;
	read_wait_ref = NULL;

	test_env_cleanup(test);
}

static void test_slsi_bt_notify_probe_remove(struct kunit *test)
{
	struct device test_dev;
	atomic_t test_err_cnt;
	wait_queue_head_t test_rd_wait;

	atomic_set(&test_err_cnt, 0);
	init_waitqueue_head(&test_rd_wait);

	kunit_info(test, "slsi_bt_notify_probe\n");
	slsi_bt_notify_probe(&test_dev, &mock_fs, &test_err_cnt, &test_rd_wait);
	KUNIT_EXPECT_PTR_EQ(test, bt_fs, &mock_fs);
	KUNIT_EXPECT_PTR_EQ(test, error_count_ref, &test_err_cnt);
	KUNIT_EXPECT_PTR_EQ(test, read_wait_ref, &test_rd_wait);
	KUNIT_EXPECT_PTR_EQ(test, dev_ref, &test_dev);

	kunit_info(test, "slsi_bt_notify_remove\n");
	slsi_bt_notify_remove();
	KUNIT_ASSERT_NULL(test, bt_fs);
	KUNIT_ASSERT_NULL(test, error_count_ref);
	KUNIT_ASSERT_NULL(test, read_wait_ref);
	KUNIT_ASSERT_NULL(test, dev_ref);
}

static void test_scsc_hci_init_deinit(struct kunit *test)
{
	if (hdev) {
		hci_unregister_dev(hdev);
		hci_free_dev(hdev);
		hdev = NULL;
	}

	/*unittest init*/
	mock_hci_register_dev_ret = 0;

	kunit_info(test, "scsc_hci_init\n");
	int ret = scsc_hci_init();

	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_ASSERT_NOT_NULL(test, hdev);
	KUNIT_EXPECT_EQ(test, hdev->bus, HCI_VIRTUAL);
	int (*expected_open_fn)(struct hci_dev *) = scsc_hci_open;
	KUNIT_EXPECT_PTR_EQ(test, hdev->open, expected_open_fn);
	int (*expected_close_fn)(struct hci_dev *) = scsc_hci_close;
	KUNIT_EXPECT_PTR_EQ(test, hdev->close, expected_close_fn);
	int (*expected_send_frame_fn)(struct hci_dev *, struct sk_buff *) = scsc_hci_send_frame;
	KUNIT_EXPECT_PTR_EQ(test, hdev->send, expected_send_frame_fn);
	int (*expected_setup_fn)(struct hci_dev *) = scsc_hci_setup;
	KUNIT_EXPECT_PTR_EQ(test, hdev->setup, expected_setup_fn);

	/* unittest init whein register dev failed */
	hci_unregister_dev(hdev);
	hci_free_dev(hdev);
	hdev = NULL;
	mock_hci_register_dev_ret = -ENODEV;
	ret = scsc_hci_init();
	KUNIT_EXPECT_EQ(test, ret, -ENODEV);
	KUNIT_EXPECT_NULL(test, hdev);

	/*unittest deinit after successful init*/
	mock_hci_register_dev_ret = 0;

	kunit_info(test, "scsc_hci_deinit\n");
	ret = scsc_hci_init();
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_NOT_NULL(test, hdev);

	ret = scsc_hci_deinit();
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_NULL(test, hdev);

	/* unittest deinit when already deinited */
	ret = scsc_hci_deinit();
	KUNIT_EXPECT_EQ(test, ret, 0);
	KUNIT_EXPECT_NULL(test, hdev);
}


/******************************************************************************
 * Test Suite
 ******************************************************************************/
static struct kunit_case scsc_hci_test_cases[] = {
	KUNIT_CASE(test_scsc_hci__h4_recv_buf_acl_valid),
	KUNIT_CASE(test_scsc_hci__h4_recv_buf_invalid_type),
	KUNIT_CASE(test_scsc_hci__h4_recv_buf_acl_oversized),
	KUNIT_CASE(test_scsc_hci__h4_recv_buf_event_incomplete),
	KUNIT_CASE(test_scsc_hci__h4_recv_buf_skb_errptr),
	KUNIT_CASE(test_scsc_hci_recv_frame_terminate),
	KUNIT_CASE(test_scsc_hci_recv_frame_normal),
	KUNIT_CASE(test_scsc_hci_recv_frame_reassembly_error),
	KUNIT_CASE(test_scsc_hci_send_frame_normal),
	KUNIT_CASE(test_scsc_hci_send_frame_write_error),
	KUNIT_CASE(test_scsc_hci_open_close),
	KUNIT_CASE(test_scsc_hci_setup_shutdown),
	KUNIT_CASE(test_slsi_bt_notify_probe_remove),
	KUNIT_CASE(test_scsc_hci_init_deinit),
	{}
};

static struct kunit_suite scsc_hci_test_suite = {
	.name = "scsc_hci_unittest",
	.test_cases = scsc_hci_test_cases,
	.init = NULL,
	.exit = NULL,
};

kunit_test_suite(scsc_hci_test_suite);

#else /* CONFIG_SCSC_BT_USE_HCI_DEV not enabled */

static struct kunit_case scsc_hci_test_cases[] = {
    {}
};

static struct kunit_suite scsc_hci_test_suite = {
    .name = "scsc_hci_unittest",
    .test_cases = scsc_hci_test_cases,
    .init = NULL,
	.exit = NULL,
};

kunit_test_suite(scsc_hci_test_suite);

#endif /* CONFIG_SCSC_BT_USE_HCI_DEV */


MODULE_LICENSE("GPL");
MODULE_AUTHOR("SSCR");
MODULE_VERSION("-develop");
MODULE_DESCRIPTION("scsc_bt driver KUnit");

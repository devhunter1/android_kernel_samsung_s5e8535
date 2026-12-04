/******************************************************************************
 *                                                                            *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd. All rights reserved       *
 *                                                                            *
 * Bluetooth Driver Unittest for KUNIT                                        *
 *                                                                            *
 ******************************************************************************/
#include <kunit/test.h>
#include <linux/serial_core.h>
#include <net/bluetooth/bluetooth.h>
#include <net/bluetooth/hci.h>
#include <net/bluetooth/hci_core.h>


/******************************************************************************
 * Mock
 ******************************************************************************/
#ifndef UNUSED
#define UNUSED(x)		((void)(x))
#endif

static const struct file_operations *bt_fs;
static atomic_t error_count;
static wait_queue_head_t read_wait;
static struct device *dev_ref;
static int mock_open_state = 0;
static int mock_hci_register_dev_state = 1;


// function definition
#define hci_recv_frame mock_hci_recv_frame
#define hci_register_dev mock_hci_register_dev
#define hci_unregister_dev mock_hci_unregister_dev

// function mocked
static int mock_hci_recv_frame(struct hci_dev *hdev, struct sk_buff *skb)
{
	UNUSED(hdev);
	UNUSED(skb);

	return 1;
}

static int mock_hci_register_dev(struct hci_dev *hdev)
{
	UNUSED(hdev);

	return mock_hci_register_dev_state;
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

	return count;
}

static int mock_open(struct inode *inode, struct file *filp)
{
	UNUSED(inode);
	UNUSED(filp);

	return mock_open_state;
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
static void test_scsc_hci_recv_frame(struct kunit *test)
{
	unsigned char buf[] = {1, 2, 3, 4};
	size_t len = sizeof(buf);
	int ret;

	hdev = hci_alloc_dev_priv(0);

	kunit_info(test, "scsc_hci_recv_frame\n");
	terminate_recv = true;
	ret = scsc_hci_recv_frame(buf, len);
	KUNIT_EXPECT_EQ(test, ret, 0);

	terminate_recv = false;
	ret = scsc_hci_recv_frame(buf, len);
	KUNIT_EXPECT_TRUE(test, ret >= 0);

	hci_free_dev(hdev);
}

static void test_scsc_hci_send_frame(struct kunit *test)
{
	struct sk_buff *skb;
	bt_fs = &mock_fs;
	hdev = hci_alloc_dev_priv(0);

	kunit_info(test, "scsc_hci_send_frame\n");
	skb = bt_skb_alloc(10, GFP_ATOMIC);
	hci_skb_pkt_type(skb) = HCI_COMMAND_PKT;
	skb_put(skb, 10);
	int ret = scsc_hci_send_frame(hdev, skb);
	KUNIT_EXPECT_TRUE(test, ret >= 0);

	skb = bt_skb_alloc(10, GFP_ATOMIC);
	hci_skb_pkt_type(skb) = HCI_ACLDATA_PKT;
	skb_put(skb, 10);
	ret = scsc_hci_send_frame(hdev, skb);
	KUNIT_EXPECT_TRUE(test, ret >= 0);

	skb = bt_skb_alloc(10, GFP_ATOMIC);
	hci_skb_pkt_type(skb) = HCI_SCODATA_PKT;
	skb_put(skb, 10);
	ret = scsc_hci_send_frame(hdev, skb);
	KUNIT_EXPECT_TRUE(test, ret >= 0);

	hci_free_dev(hdev);
}

static void test_scsc_hci_open_close(struct kunit *test)
{
	hdev = hci_alloc_dev_priv(0);

	/*unittest open*/
	kunit_info(test, "scsc_hci_open\n");
	int ret = scsc_hci_open(hdev);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/*unittest flush*/
	kunit_info(test, "scsc_hci_flush\n");
	ret = hdev->flush(hdev);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/*unittest setup_diag*/
	kunit_info(test, "scsc_hci_setup_diag\n");
	ret = scsc_hci_setup_diag(hdev, true);
	KUNIT_EXPECT_TRUE(test, test_bit(HCI_QUIRK_NON_PERSISTENT_SETUP, &hdev->quirks));
	KUNIT_EXPECT_EQ(test, ret, 0);

	/*unittest close*/
	kunit_info(test, "scsc_hci_close\n");
	ret = scsc_hci_close(hdev);
	KUNIT_EXPECT_EQ(test, ret, 0);

	hci_free_dev(hdev);
}

static void test_scsc_hci_setup_shutdown(struct kunit *test)
{
	hdev = hci_alloc_dev_priv(0);
	bt_fs = &mock_fs;

	/*unittest setup*/
	kunit_info(test, "scsc_hci_setup\n");
	int ret = scsc_hci_setup(hdev);
	KUNIT_EXPECT_TRUE(test, ret >= -EAGAIN);

	mock_open_state = -1;
	ret = scsc_hci_setup(hdev);
	KUNIT_EXPECT_TRUE(test, ret < 0);

	mock_open_state = 0;
	ret = scsc_hci_setup(hdev);
	KUNIT_EXPECT_EQ(test, ret, 0);

	/*unittest shutdown*/
	kunit_info(test, "scsc_hci_shutdown\n");
	atomic_set(&error_count, 0);
	init_waitqueue_head(&read_wait);

	error_count_ref = &error_count;
	read_wait_ref = &read_wait;

	ret = scsc_hci_shutdown(hdev);
	KUNIT_EXPECT_TRUE(test, ret >= 0);

	hci_free_dev(hdev);
}

static void test_slsi_bt_notify_probe_remove(struct kunit *test)
{
	kunit_info(test, "slsi_bt_notify_probe\n");
	slsi_bt_notify_probe(dev_ref, &mock_fs, &error_count, &read_wait);
	KUNIT_EXPECT_EQ(test, bt_fs, &mock_fs);
	KUNIT_EXPECT_EQ(test, error_count_ref, &error_count);
	KUNIT_EXPECT_EQ(test, read_wait_ref, &read_wait);
	KUNIT_EXPECT_EQ(test, dev_ref, dev_ref);

	kunit_info(test, "slsi_bt_notify_remove\n");
	slsi_bt_notify_remove();
	KUNIT_EXPECT_EQ(test, bt_fs, NULL);
	KUNIT_EXPECT_EQ(test, error_count_ref, NULL);
	KUNIT_EXPECT_EQ(test, read_wait_ref, NULL);
	KUNIT_EXPECT_EQ(test, dev_ref, NULL);
}

static void test_scsc_hci_init_deinit(struct kunit *test)
{
	hdev = NULL;
	mock_hci_register_dev_state = -1;
	kunit_info(test, "scsc_hci_init\n");
	int ret = scsc_hci_init();
	KUNIT_EXPECT_EQ(test, ret, mock_hci_register_dev_state);

	hdev = NULL;
	mock_hci_register_dev_state = 1;
	ret = scsc_hci_init();
	KUNIT_EXPECT_EQ(test, ret, mock_hci_register_dev_state);

	kunit_info(test, "scsc_hci_deinit\n");
	ret = scsc_hci_deinit();
	KUNIT_EXPECT_EQ(test, ret, 0);
}

static struct kunit_case scsc_hci_test_cases[] = {
	//KUNIT_CASE(test_scsc_hci_recv_frame),
	KUNIT_CASE(test_scsc_hci_send_frame),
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

MODULE_LICENSE("GPL");
MODULE_AUTHOR("SSCR");
MODULE_VERSION("-develop");
MODULE_DESCRIPTION("scsc_bt driver KUnit");

/******************************************************************************
 *                                                                            *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd. All rights reserved       *
 *                                                                            *
 * Bluetooth Driver Unittest for KUNIT                                        *
 *                                                                            *
 ******************************************************************************/
#include <kunit/test.h>


/******************************************************************************
 * Fake tricks
 ******************************************************************************/

/******************************************************************************
 * Test target code
 ******************************************************************************/
#include "../slsi_bt_fastpath.c"

/******************************************************************************
 * Common test code
 ******************************************************************************/
static bool save_disable_fastpath_support;

extern int test_slsi_bt_controller_init(struct kunit *test);
extern void test_slsi_bt_controller_exit(struct kunit *test);

int test_slsi_bt_fastpath_init(struct kunit *test);
void test_slsi_bt_fastpath_exit(struct kunit *test);

int test_slsi_bt_fastpath_init(struct kunit *test)
{
	kunit_info(test, "slsi_bt_fastpath init\n");

	test_slsi_bt_controller_init(test);
	slsi_bt_controller_start(SCSC_SERVICE_ID_BT);
	save_disable_fastpath_support = disable_fastpath_support;
	disable_fastpath_support = false;
	return 0;
}

void test_slsi_bt_fastpath_exit(struct kunit *test)
{
	kunit_info(test, "slsi_bt_fastpath exit\n");

	slsi_bt_fastpath_activate(false);
	disable_fastpath_support = save_disable_fastpath_support;
	slsi_bt_controller_stop(SCSC_SERVICE_ID_BT);
	test_slsi_bt_controller_exit(test);
}

/******************************************************************************
 * Test cases
 ******************************************************************************/
static void slsi_bt_fastpath_available_test(struct kunit *test)
{
	struct sk_buff *skb = NULL;
	char tdata[3 + FASTPATH_DATAGRAM_LEN] =
		{ 0x00, 0x00, FASTPATH_DATAGRAM_LEN, 0x00, };

	kunit_info(test, "slsi_bt_fastpath_available test case\n");

	skb = alloc_hci_pkt_skb(sizeof(tdata));
	skb_put_data(skb, tdata, sizeof(tdata));
	SET_HCI_PKT_TYPE(skb, HCI_COMMAND_PKT);

	disable_fastpath_support = false;
	KUNIT_EXPECT_TRUE(test, slsi_bt_fastpath_supported());

	slsi_bt_fastpath_activate(false);
	KUNIT_EXPECT_FALSE(test, slsi_bt_fastpath_available(skb));

	slsi_bt_fastpath_activate(true);
	KUNIT_EXPECT_TRUE(test, slsi_bt_fastpath_available(skb));

	kfree_skb(skb);
	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_write_read_test(struct kunit *test)
{
	struct fastpath_datagram datagram;
	struct sk_buff *skb = NULL;
	char tdata[3 + FASTPATH_DATAGRAM_LEN] =
		{ 0x00, 0x00, FASTPATH_DATAGRAM_LEN, 0x00, };

	kunit_info(test, "slsi_bt_fastpath_write_read test case\n");

	// setup
	slsi_bt_fastpath_activate(true);
	skb = alloc_hci_pkt_skb(sizeof(tdata));
	skb_put_data(skb, tdata, sizeof(tdata));
	SET_HCI_PKT_TYPE(skb, HCI_COMMAND_PKT);

	// write
	fpshm_bufpool_enabled = false;
	KUNIT_EXPECT_EQ(test, 0, slsi_bt_fastpath_write(skb, &datagram));
	KUNIT_EXPECT_EQ(test, datagram.type, HCI_COMMAND_PKT);
	KUNIT_EXPECT_EQ(test, datagram.length, sizeof(tdata));
	KUNIT_EXPECT_TRUE(test, datagram.location);
	kfree_skb(skb);

	skb = slsi_bt_fastpath_datagram_packet(&datagram);
	KUNIT_ASSERT_NOT_NULL(test, skb);

	slsi_bt_fastpath_update_key(skb->data, skb->len, 0);

	slsi_bt_fastpath_acknowledgement(0);
	kfree_skb(skb);

	// read
#if 0
	skb = slsi_bt_fastpath_read(&datagram);
	KUNIT_ASSERT_NOT_NULL(test, skb);
	KUNIT_EXPECT_EQ(test, HCI_COMMAND_PKT, GET_HCI_PKT_TYPE(skb));
	KUNIT_EXPECT_EQ(test, 0x00, skb->data[0]);
	KUNIT_EXPECT_EQ(test, 0x00, skb->data[1]);
	kfree(skb);

	skb = alloc_hci_pkt_skb(sizeof(tdata));
	skb_put_data(skb, tdata, sizeof(tdata));
	SET_HCI_PKT_TYPE(skb, HCI_COMMAND_PKT);

	// once again for acknowledgement_all
	fpshm_bufpool_enabled = true;
	KUNIT_EXPECT_EQ(test, 0, slsi_bt_fastpath_write(skb, &datagram));
	KUNIT_EXPECT_EQ(test, datagram.type, HCI_COMMAND_PKT);
	KUNIT_EXPECT_EQ(test, datagram.length, sizeof(tdata));
	KUNIT_EXPECT_TRUE(test, datagram.location);
	kfree_skb(skb);

	skb = slsi_bt_fastpath_datagram_packet(&datagram);
	KUNIT_ASSERT_NOT_NULL(test, skb);

	slsi_bt_fastpath_update_key(skb->data, skb->len, 0);
	slsi_bt_fastpath_acknowledgement_all();
	kfree_skb(skb);

	// read
	skb = slsi_bt_fastpath_read(&datagram);
	KUNIT_ASSERT_NOT_NULL(test, skb);
	KUNIT_EXPECT_EQ(test, HCI_COMMAND_PKT, GET_HCI_PKT_TYPE(skb));
	KUNIT_EXPECT_EQ(test, 0x00, skb->data[0]);
	KUNIT_EXPECT_EQ(test, 0x00, skb->data[1]);
	kfree(skb);
#endif

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_proc_show_test(struct kunit *test)
{
	struct seq_file *m;
	char *buf;
	int ret;
#define PROC_TEST_BUF_SIZE      (1024*10)

	// Allocate a seq_file structure on the heap
	m = kunit_kmalloc(test, sizeof(*m), GFP_KERNEL);

	// Allocate a temporary buffer for the seq_file output
	buf = kunit_kmalloc(test, PROC_TEST_BUF_SIZE, GFP_KERNEL);
	m->buf   = buf;
	m->size  = PROC_TEST_BUF_SIZE;
	m->count = 0;

	kunit_info(test, "hci_bcsp_proc_show test case\n");

	// Call the show function directly (use NULL for the private data)
	ret = slsi_bt_fastpath_proc_show(m);
	KUNIT_ASSERT_EQ(test, ret, 0);

	// Clean up allocated memory
	kunit_kfree(test, buf);
	kunit_kfree(test, m);

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_supported_test(struct kunit *test)
{
	kunit_info(test, "slsi_bt_fastpath_supported test case\n");

	disable_fastpath_support = false;
	KUNIT_EXPECT_TRUE(test, slsi_bt_fastpath_supported());

	disable_fastpath_support = true;
	KUNIT_EXPECT_FALSE(test, slsi_bt_fastpath_supported());

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_datagram_conversion_test(struct kunit *test)
{
	struct fastpath_datagram src, dst;
	char bytes[FASTPATH_DATAGRAM_LEN];

	kunit_info(test, "slsi_bt_fastpath_datagram conversion test case\n");

	src.type = 0x01;
	src.length = 0x0200;
	src.location = 0x03040506;

	slsi_bt_fastpath_datagram_to_bytes(bytes, &src);

	slsi_bt_fastpath_bytes_to_datagram(&dst, bytes);

	KUNIT_EXPECT_EQ(test, src.type, dst.type);
	KUNIT_EXPECT_EQ(test, src.length, dst.length);
	KUNIT_EXPECT_EQ(test, src.location, dst.location);

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_enable_req_packet_test(struct kunit *test)
{
	struct sk_buff *skb;

	kunit_info(test, "slsi_bt_fastpath_enable_req_packet test case\n");

	skb = slsi_bt_fastpath_enable_req_packet(true);
	KUNIT_ASSERT_NOT_NULL(test, skb);
	KUNIT_EXPECT_EQ(test, HCI_PROPERTY_PKT, GET_HCI_PKT_TYPE(skb));
	kfree_skb(skb);

	skb = slsi_bt_fastpath_enable_req_packet(false);
	KUNIT_ASSERT_NOT_NULL(test, skb);
	KUNIT_EXPECT_EQ(test, HCI_PROPERTY_PKT, GET_HCI_PKT_TYPE(skb));
	kfree_skb(skb);

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_to_air_activate_rsp_packet_test(struct kunit *test)
{
	struct sk_buff *skb;

	kunit_info(test, "slsi_bt_fastpath_to_air_activate_rsp_packet test case\n");

	skb = slsi_bt_fastpath_to_air_activate_rsp_packet();
	KUNIT_ASSERT_NOT_NULL(test, skb);
	KUNIT_EXPECT_EQ(test, HCI_PROPERTY_PKT, GET_HCI_PKT_TYPE(skb));
	kfree_skb(skb);

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_datagram_packet_test(struct kunit *test)
{
	struct sk_buff *skb;
	struct fastpath_datagram datagram;

	kunit_info(test, "slsi_bt_fastpath_datagram_packet test case\n");

	datagram.type = 0x01;
	datagram.length = 0x0200;
	datagram.location = 0x03040506;

	skb = slsi_bt_fastpath_datagram_packet(&datagram);
	KUNIT_ASSERT_NOT_NULL(test, skb);
	KUNIT_EXPECT_EQ(test, HCI_PROPERTY_PKT, GET_HCI_PKT_TYPE(skb));
	kfree_skb(skb);

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_read_returns_null_on_null_datagram_neg_test(struct kunit *test)
{
	struct sk_buff *skb;

	kunit_info(test, "slsi_bt_fastpath_read returns NULL on NULL datagram\n");

	skb = slsi_bt_fastpath_read(NULL);

	KUNIT_EXPECT_NULL(test, skb);

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_available_returns_false_on_null_skb_neg_test(struct kunit *test)
{
	bool result;

	kunit_info(test, "slsi_bt_fastpath_available returns false on NULL skb\n");

	disable_fastpath_support = false;
	slsi_bt_fastpath_activate(true);

	result = slsi_bt_fastpath_available(NULL);

	KUNIT_EXPECT_FALSE(test, result);

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_available_returns_false_on_small_skb_neg_test(struct kunit *test)
{
	struct sk_buff *skb = NULL;
	char tdata[1] = { 0x00 };
	bool result;

	kunit_info(test, "slsi_bt_fastpath_available returns false on small skb\n");

	skb = alloc_hci_pkt_skb(sizeof(tdata));
	skb_put_data(skb, tdata, sizeof(tdata));
	SET_HCI_PKT_TYPE(skb, HCI_COMMAND_PKT);

	disable_fastpath_support = false;
	slsi_bt_fastpath_activate(true);

	result = slsi_bt_fastpath_available(skb);

	KUNIT_EXPECT_FALSE(test, result);

	kfree_skb(skb);
	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_available_returns_false_on_invalid_packet_type_neg_test(struct kunit *test)
{
	struct sk_buff *skb = NULL;
	char tdata[3 + FASTPATH_DATAGRAM_LEN] = {
		0x00, 0x00, FASTPATH_DATAGRAM_LEN, 0x00,
	};
	bool result;

	kunit_info(test, "slsi_bt_fastpath_available returns false on invalid packet type\n");

	skb = alloc_hci_pkt_skb(sizeof(tdata));
	skb_put_data(skb, tdata, sizeof(tdata));
	SET_HCI_PKT_TYPE(skb, HCI_UNKNOWN_PKT);

	disable_fastpath_support = false;
	slsi_bt_fastpath_activate(true);

	result = slsi_bt_fastpath_available(skb);

	KUNIT_EXPECT_FALSE(test, result);

	kfree_skb(skb);
	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_update_key_ignores_short_length_neg_test(struct kunit *test)
{
	char p[2] = { VSPMP_CHANNEL_FASTPATH, FASTPATH_DATAGRAM_TAG };

	kunit_info(test, "slsi_bt_fastpath_update_key ignores short length\n");

	slsi_bt_fastpath_update_key(p, 2, 0);

	KUNIT_EXPECT_TRUE(test, list_empty(&fpshm_list));

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_update_key_ignores_invalid_channel_neg_test(struct kunit *test)
{
	char p[3] = { 0xFF, FASTPATH_DATAGRAM_TAG, FASTPATH_DATAGRAM_LEN };

	kunit_info(test, "slsi_bt_fastpath_update_key ignores invalid channel\n");

	slsi_bt_fastpath_update_key(p, 3, 0);

	KUNIT_EXPECT_TRUE(test, list_empty(&fpshm_list));

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_update_key_ignores_invalid_tag_neg_test(struct kunit *test)
{
	char p[3] = { VSPMP_CHANNEL_FASTPATH, 0xFF, FASTPATH_DATAGRAM_LEN };

	kunit_info(test, "slsi_bt_fastpath_update_key ignores invalid tag\n");

	slsi_bt_fastpath_update_key(p, 3, 0);

	KUNIT_EXPECT_TRUE(test, list_empty(&fpshm_list));

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_update_key_ignores_invalid_length_neg_test(struct kunit *test)
{
	char p[3] = { VSPMP_CHANNEL_FASTPATH, FASTPATH_DATAGRAM_TAG, 0xFF };

	kunit_info(test, "slsi_bt_fastpath_update_key ignores invalid length field\n");

	slsi_bt_fastpath_update_key(p, 3, 0);

	KUNIT_EXPECT_TRUE(test, list_empty(&fpshm_list));

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_read_returns_null_on_invalid_location_neg_test(struct kunit *test)
{
	struct fastpath_datagram datagram;
	struct sk_buff *skb;

	kunit_info(test, "slsi_bt_fastpath_read returns NULL on invalid location\n");

	datagram.type = HCI_COMMAND_PKT;
	datagram.length = 10;
	datagram.location = 0;

	skb = slsi_bt_fastpath_read(&datagram);

	KUNIT_EXPECT_NULL(test, skb);

	KUNIT_SUCCEED(test);
}

static void bufpool_free_returns_error_on_zero_ref_neg_test(struct kunit *test)
{
	int ret;
	int initial_allocated;

	kunit_info(test, "bufpool_free returns error on zero ref\n");

	fpshm_bufpool_enabled = true;
	bufpool_create();

	initial_allocated = fpshm_bufpool.allocated;

	ret = bufpool_free(0);

	KUNIT_EXPECT_EQ(test, -EINVAL, ret);
	KUNIT_EXPECT_EQ(test, initial_allocated, fpshm_bufpool.allocated);

	bufpool_destroy();

	KUNIT_SUCCEED(test);
}

static void bufpool_free_returns_error_on_out_of_bounds_ref_neg_test(struct kunit *test)
{
	int ret;
	int initial_allocated;
	unsigned long invalid_ref;

	kunit_info(test, "bufpool_free returns error on out-of-bounds ref\n");

	fpshm_bufpool_enabled = true;
	bufpool_create();

	initial_allocated = fpshm_bufpool.allocated;
	invalid_ref = fpshm_bufpool.base + (FPSHM_BUFFER_MAX_COUNT * FPSHM_BUFFER_SIZE);

	ret = bufpool_free(invalid_ref);

	KUNIT_EXPECT_EQ(test, -EINVAL, ret);
	KUNIT_EXPECT_EQ(test, initial_allocated, fpshm_bufpool.allocated);

	bufpool_destroy();

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_acknowledgement_does_not_dequeue_on_key_mismatch_neg_test(struct kunit *test)
{
	struct fastpath_datagram datagram;
	struct sk_buff *skb;
	char tdata[3 + FASTPATH_DATAGRAM_LEN] = {
		0x00, 0x00, FASTPATH_DATAGRAM_LEN, 0x00,
	};

	kunit_info(test, "slsi_bt_fastpath_acknowledgement does not dequeue on key mismatch\n");

	slsi_bt_fastpath_activate(true);

	skb = alloc_hci_pkt_skb(sizeof(tdata));
	skb_put_data(skb, tdata, sizeof(tdata));
	SET_HCI_PKT_TYPE(skb, HCI_COMMAND_PKT);

	fpshm_bufpool_enabled = false;
	KUNIT_ASSERT_EQ(test, 0, slsi_bt_fastpath_write(skb, &datagram));
	kfree_skb(skb);

	skb = slsi_bt_fastpath_datagram_packet(&datagram);
	KUNIT_ASSERT_NOT_NULL(test, skb);

	slsi_bt_fastpath_update_key(skb->data, skb->len, 0);
	kfree_skb(skb);

	KUNIT_EXPECT_FALSE(test, list_empty(&fpshm_list));

	slsi_bt_fastpath_acknowledgement(1);

	KUNIT_EXPECT_FALSE(test, list_empty(&fpshm_list));

	slsi_bt_fastpath_acknowledgement_all();

	KUNIT_SUCCEED(test);
}

static void slsi_bt_fastpath_acknowledgement_does_not_crash_on_empty_list_neg_test(struct kunit *test)
{
	kunit_info(test, "slsi_bt_fastpath_acknowledgement does not crash on empty list\n");

	slsi_bt_fastpath_activate(true);

	KUNIT_EXPECT_TRUE(test, list_empty(&fpshm_list));

	slsi_bt_fastpath_acknowledgement(0);

	KUNIT_EXPECT_TRUE(test, list_empty(&fpshm_list));

	KUNIT_SUCCEED(test);
}

static struct kunit_case slsi_bt_fastpath_test_cases[] = {
	KUNIT_CASE(slsi_bt_fastpath_supported_test),
	KUNIT_CASE(slsi_bt_fastpath_datagram_conversion_test),
	KUNIT_CASE(slsi_bt_fastpath_enable_req_packet_test),
	KUNIT_CASE(slsi_bt_fastpath_to_air_activate_rsp_packet_test),
	KUNIT_CASE(slsi_bt_fastpath_datagram_packet_test),
	KUNIT_CASE(slsi_bt_fastpath_available_test),
	KUNIT_CASE(slsi_bt_fastpath_write_read_test),
	KUNIT_CASE(slsi_bt_fastpath_proc_show_test),
	KUNIT_CASE(slsi_bt_fastpath_read_returns_null_on_null_datagram_neg_test),
	KUNIT_CASE(slsi_bt_fastpath_available_returns_false_on_null_skb_neg_test),
	KUNIT_CASE(slsi_bt_fastpath_available_returns_false_on_small_skb_neg_test),
	KUNIT_CASE(slsi_bt_fastpath_available_returns_false_on_invalid_packet_type_neg_test),
	KUNIT_CASE(slsi_bt_fastpath_update_key_ignores_short_length_neg_test),
	KUNIT_CASE(slsi_bt_fastpath_update_key_ignores_invalid_channel_neg_test),
	KUNIT_CASE(slsi_bt_fastpath_update_key_ignores_invalid_tag_neg_test),
	KUNIT_CASE(slsi_bt_fastpath_update_key_ignores_invalid_length_neg_test),
	KUNIT_CASE(slsi_bt_fastpath_read_returns_null_on_invalid_location_neg_test),
	KUNIT_CASE(bufpool_free_returns_error_on_zero_ref_neg_test),
	KUNIT_CASE(bufpool_free_returns_error_on_out_of_bounds_ref_neg_test),
	KUNIT_CASE(slsi_bt_fastpath_acknowledgement_does_not_dequeue_on_key_mismatch_neg_test),
	KUNIT_CASE(slsi_bt_fastpath_acknowledgement_does_not_crash_on_empty_list_neg_test),
	{}
};

static struct kunit_suite slsi_bt_fastpath_test_suite = {
	.name = "slsi_bt_fastpath_unittest",
	.test_cases = slsi_bt_fastpath_test_cases,
	.init = test_slsi_bt_fastpath_init,
	.exit = test_slsi_bt_fastpath_exit,
};

kunit_test_suite(slsi_bt_fastpath_test_suite);

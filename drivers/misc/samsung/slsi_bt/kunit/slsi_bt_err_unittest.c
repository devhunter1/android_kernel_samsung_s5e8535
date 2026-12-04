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
#include "../slsi_bt_err.c"

/******************************************************************************
 * Common test code
 ******************************************************************************/
static void err_callback(int reason, bool lazy)
{
}

static int test_slsi_bt_err_init(struct kunit *test)
{
	kunit_info(test, "slsi_bt_err init\n");

	if (wq == NULL)
		slsi_bt_err_init(err_callback);
	return 0;
}

static void test_slsi_bt_err_exit(struct kunit *test)
{
	kunit_info(test, "slsi_bt_err exit\n");

	if (wq)
		slsi_bt_err_deinit();
}

/******************************************************************************
 * Test cases
 ******************************************************************************/
static void slsi_bt_err_init_neg_test(struct kunit *test)
{
	kunit_info(test, "slsi_bt_err init negative test case\n");

	// init without err_callback
	KUNIT_EXPECT_EQ(test, 0, slsi_bt_err_init(NULL));

	KUNIT_SUCCEED(test);
}

static void slsi_bt_err_test(struct kunit *test)
{
	kunit_info(test, "slsi_bt_err test case\n");

	// normal error
	slsi_bt_err(0);
	KUNIT_EXPECT_TRUE(test, slsi_bt_err_status());
	KUNIT_EXPECT_FALSE(test, slsi_bt_in_recovery_progress());

	// reset
	slsi_bt_err_reset();
	KUNIT_EXPECT_FALSE(test, slsi_bt_err_status());

	// recovery error
	slsi_bt_err(SLSI_BT_ERR_MX_FAIL);
	KUNIT_EXPECT_EQ(test, 1, slsi_bt_err_status());
	KUNIT_EXPECT_TRUE(test, slsi_bt_in_recovery_progress());
	slsi_bt_err(SLSI_BT_ERR_MX_RESET);
	KUNIT_EXPECT_EQ(test, 2, slsi_bt_err_status());
	KUNIT_EXPECT_FALSE(test, slsi_bt_in_recovery_progress());

	// many error
	slsi_bt_err_reset();
	slsi_bt_err(SLSI_BT_ERR_MX_FAIL);
	slsi_bt_err(SLSI_BT_ERR_MX_RESET);
	for (int i = 0; i < SLSI_BT_ERR_HISTORY_SIZE; i++)
		slsi_bt_err(0);
	KUNIT_EXPECT_EQ(test, SLSI_BT_ERR_HISTORY_SIZE+2, slsi_bt_err_status());
	slsi_bt_err_reset();

	KUNIT_SUCCEED(test);
}

static void slsi_bt_err_neg_test(struct kunit *test)
{
	kunit_info(test, "slsi_bt_err negative test case\n");

	// error counter is 0
	slsi_bt_err(0);
	KUNIT_EXPECT_NE(test, 0, slsi_bt_err_status());

	KUNIT_SUCCEED(test);
}

static void slsi_bt_err_reset_in_recovery_test(struct kunit *test)
{
	kunit_info(test, "slsi_bt_err_reset_in_recovery test case\n");

	// reset in the recovery status
	slsi_bt_err(SLSI_BT_ERR_MX_FAIL);
	KUNIT_EXPECT_TRUE(test, slsi_bt_in_recovery_progress());
	slsi_bt_err_reset();
	KUNIT_EXPECT_FALSE(test, slsi_bt_err_status());

	KUNIT_SUCCEED(test);
}

static void slsi_bt_err_reset_in_recovery_neg_test(struct kunit *test)
{
	kunit_info(test, "slsi_bt_err_reset_in_recovery negative test case\n");

	// error count is 1
	slsi_bt_err(SLSI_BT_ERR_MX_FAIL);
	slsi_bt_err_reset();
	KUNIT_EXPECT_NE(test, 1, slsi_bt_err_status());

	KUNIT_SUCCEED(test);
}

static void slsi_bt_err_force_error_test(struct kunit *test)
{
	kunit_info(test, "slsi_bt_err_force_error test case\n");

	slsi_bt_err_reset();
	KUNIT_EXPECT_FALSE(test, slsi_bt_err_status());

	KUNIT_EXPECT_EQ(test, 0, force_crash_set("0xDEADDEAD", NULL));
	KUNIT_EXPECT_TRUE(test, slsi_bt_err_status());
	KUNIT_SUCCEED(test);
}

static void slsi_bt_err_force_error_neg_test(struct kunit *test)
{
	kunit_info(test, "slsi_bt_err_force_error negative test case\n");

	slsi_bt_err_reset();
	KUNIT_EXPECT_FALSE(test, slsi_bt_err_status());

	KUNIT_EXPECT_EQ(test, 0, force_crash_set("0x12341234", NULL));
	KUNIT_EXPECT_FALSE(test, slsi_bt_err_status());

	KUNIT_SUCCEED(test);
}

static void slsi_bt_err_proc_show_test(struct kunit *test)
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

	kunit_info(test, "slsi_bt_err_proc_show test case\n");

	// Call the show function directly (use NULL for the private data)
	ret = slsi_bt_err_proc_show(m, NULL);
	KUNIT_ASSERT_EQ(test, ret, 0);

	// Clean up allocated memory
	kunit_kfree(test, buf);
	kunit_kfree(test, m);

	KUNIT_SUCCEED(test);
}


static struct kunit_case slsi_bt_err_test_cases[] = {
	KUNIT_CASE(slsi_bt_err_init_neg_test),
	KUNIT_CASE(slsi_bt_err_test),
	KUNIT_CASE(slsi_bt_err_neg_test),
	KUNIT_CASE(slsi_bt_err_reset_in_recovery_test),
	KUNIT_CASE(slsi_bt_err_reset_in_recovery_neg_test),
	KUNIT_CASE(slsi_bt_err_force_error_test),
	KUNIT_CASE(slsi_bt_err_force_error_neg_test),
	KUNIT_CASE(slsi_bt_err_proc_show_test),
	{}
};

static struct kunit_suite slsi_bt_err_test_suite = {
	.name = "slsi_bt_err_unittest",
	.test_cases = slsi_bt_err_test_cases,
	.init = test_slsi_bt_err_init,
	.exit = test_slsi_bt_err_exit,
};

kunit_test_suite(slsi_bt_err_test_suite);

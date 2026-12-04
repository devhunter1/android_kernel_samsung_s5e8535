/******************************************************************************
 *                                                                            *
 * Copyright (c) 2022 Samsung Electronics Co., Ltd. All rights reserved       *
 *                                                                            *
 * Bluetooth Driver Unittest for KUNIT                                        *
 *                                                                            *
 ******************************************************************************/
#include <kunit/test.h>


/******************************************************************************
 * Test target code
 ******************************************************************************/
#include "../scsc_bt_qos.c"

static int test_scsc_bt_qos_test_init(struct kunit *test)
{
	int fake_addr = 1234;
	test->priv = scsc_bt_qos_service_start((struct scsc_service *)&fake_addr);
	KUNIT_EXPECT_NOT_NULL(test, test->priv);

	return 0;
}

static void test_scsc_bt_qos_test_exit(struct kunit *test)
{
	scsc_bt_qos_service_stop(test->priv);
	KUNIT_SUCCEED(test);
}

static void scsc_bt_qos_platform_probe_test(struct kunit *test)
{
	struct platform_device fake_pdev;
	platform_bt_qos_driver.probe(&fake_pdev);
	scsc_bt_qos_platform_probe(&fake_pdev);
	KUNIT_SUCCEED(test);
}

static void scsc_bt_qos_reset_param_test(struct kunit *test)
{
	struct kernel_param fake_kp;

	scsc_bt_qos_reset_ops.set(NULL, &fake_kp);
	qos_pdev = NULL;
	scsc_bt_qos_reset_set_param_cb(NULL, &fake_kp);

	KUNIT_SUCCEED(test);
}

static void scsc_bt_qos_update_test(struct kunit *test)
{
	struct scsc_qos_service *qos = test->priv;

	scsc_bt_qos_reset_param_test(test);
	scsc_bt_qos_high_level = 10;
	scsc_bt_qos_medium_level = 5;
	scsc_bt_qos_low_level = 1;
	scsc_bt_qos_update(qos, 0, scsc_bt_qos_low_level);
	qos->current_state = scsc_bt_qos_low_level;
	scsc_bt_qos_update(qos, 0, scsc_bt_qos_medium_level);
	qos->current_state = scsc_bt_qos_medium_level;
	scsc_bt_qos_update(qos, 0, scsc_bt_qos_high_level);
	qos->current_state = scsc_bt_qos_high_level;
	scsc_bt_qos_update(qos, 0, scsc_bt_qos_medium_level);
	qos->current_state = scsc_bt_qos_medium_level;
	scsc_bt_qos_update(qos, 0, 0);
	KUNIT_SUCCEED(test);
}

static void scsc_bt_qos_default(struct kunit *test)
{
	struct scsc_qos_service *qos = test->priv;
	scsc_bt_qos_update_work(&qos->update_work);
	scsc_bt_qos_disable_work(&qos->disable_work);
	scsc_bt_qos_service_init();
	scsc_bt_qos_service_exit();

	KUNIT_SUCCEED(test);
}

static struct kunit_case scsc_bt_qos_test_cases[] = {
	KUNIT_CASE(scsc_bt_qos_platform_probe_test),
	KUNIT_CASE(scsc_bt_qos_reset_param_test),
	KUNIT_CASE(scsc_bt_qos_update_test),
	KUNIT_CASE(scsc_bt_qos_default),
	{}
};

static struct kunit_suite scsc_bt_qos_test_suite = {
	.name = "scsc_bt_qos_unittest",
	.test_cases = scsc_bt_qos_test_cases,
	.init = test_scsc_bt_qos_test_init,
	.exit = test_scsc_bt_qos_test_exit,
};

kunit_test_suite(scsc_bt_qos_test_suite);

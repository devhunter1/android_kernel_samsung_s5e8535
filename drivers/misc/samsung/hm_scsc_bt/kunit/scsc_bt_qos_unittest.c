/******************************************************************************
 *                                                                            *
 * Bluetooth Driver QoS KUnit Tests                                           *
 *                                                                            *
 ******************************************************************************/
#include <kunit/test.h>

#ifdef CONFIG_SCSC_QOS


/******************************************************************************
 * Fake tricks
 ******************************************************************************/
#include "fake.h"
#include <hm_scsc/scsc_mx.h>

#ifndef UNUSED
#define UNUSED(x)		((void)(x))
#endif

struct scsc_service;
static int mock_of_qos_return = 0;

GLOBAL_FAKE(int, scsc_service_pm_qos_add_request, struct scsc_service *service, enum scsc_qos_config config)
{
	UNUSED(service);
	UNUSED(config);

	return (mock_of_qos_return ==0)
		?scsc_service_pm_qos_add_request_ret
		:mock_of_qos_return;
}

#include "../scsc_bt_qos.c"

/* Test scsc_bt_qos_service_init */
static void test_scsc_bt_qos_service_init(struct kunit *test)
{
	scsc_bt_qos_service_init();
	KUNIT_SUCCEED(test);
}

/* Test scsc_bt_qos_service_start */
static void test_scsc_bt_qos_service_start(struct kunit *test)
{
	scsc_bt_qos_service_start();
	KUNIT_SUCCEED(test);
}

/* Test scsc_bt_qos_service_stop */
static void test_scsc_bt_qos_service_stop(struct kunit *test)
{
	scsc_bt_qos_service_stop();
	KUNIT_SUCCEED(test);
}

/* Test scsc_bt_qos_update */
static void test_scsc_bt_qos_update(struct kunit *test)
{
	scsc_bt_qos_service_start();

	/* Case 1: current_level = 0, next_level = 1 (baseline low) */
	scsc_bt_qos_update(1, 0);

	/* Case 2: current_level = 15 (medium), next_level = 15 (medium) */
	qos_service.number_of_outstanding_hci_events = 15;
	qos_service.number_of_outstanding_acl_packets = 0;
	scsc_bt_qos_update(15, 0);	// triggers current_state = 1

	/* Case 3: current_level = 0 (low), next_level = 15 (medium) */
	qos_service.number_of_outstanding_hci_events = 0;
	qos_service.number_of_outstanding_acl_packets = 0;
	scsc_bt_qos_update(15, 0);	// triggers next_state = 1

	/* Case 4: current_level = 25 (high), next_level = 5 (low) */
	qos_service.number_of_outstanding_hci_events = 25;
	qos_service.number_of_outstanding_acl_packets = 0;
	scsc_bt_qos_update(5, 0);	// triggers state fallback

	/* Case 5: current_level = 5 (low), next_level = 25 (high) */
	qos_service.number_of_outstanding_hci_events = 5;
	qos_service.number_of_outstanding_acl_packets = 0;
	scsc_bt_qos_update(25, 0);	// triggers state rise

	KUNIT_SUCCEED(test);
}

/* Test scsc_bt_qos_work */
static void test_scsc_bt_qos_work(struct kunit *test)
{
	struct work_struct dummy_work;

	INIT_WORK(&dummy_work, NULL);

	/* Case 1: qos_service disabled (baseline) */
	qos_service.enabled = false;
	scsc_bt_qos_work(&dummy_work);

	/* Case 2: qos_service enabled, level > high threshold */
	qos_service.enabled = true;
	qos_service.number_of_outstanding_hci_events = 25;
	qos_service.number_of_outstanding_acl_packets = 0;
	scsc_bt_qos_work(&dummy_work);	// triggers state = SCSC_QOS_MAX

	/* Case 3: qos_service enabled, level in medium range (11–20) */
	qos_service.enabled = true;
	qos_service.number_of_outstanding_hci_events = 15;
	qos_service.number_of_outstanding_acl_packets = 0;
	scsc_bt_qos_work(&dummy_work);	// triggers state = SCSC_QOS_MED

	KUNIT_SUCCEED(test);
}


static void scsc_bt_qos_null_ptr_test(struct kunit *test)
{
	/* Success path: enabled should be true */
	mock_of_qos_return = 0;
	scsc_bt_qos_service_start();
	KUNIT_EXPECT_TRUE(test, qos_service.enabled);

	/* Failure path: enabled should be false */
	mock_of_qos_return = 1;
	scsc_bt_qos_service_start();
	KUNIT_EXPECT_FALSE(test, qos_service.enabled);

	/* Reset parameter */
	mock_of_qos_return = 0;

	/* Stop should not crash */
	scsc_bt_qos_service_stop();

	KUNIT_SUCCEED(test);
}

static struct kunit_case scsc_bt_qos_test_cases[] = {
	KUNIT_CASE(test_scsc_bt_qos_service_init),
	KUNIT_CASE(test_scsc_bt_qos_service_start),
	KUNIT_CASE(test_scsc_bt_qos_service_stop),
	KUNIT_CASE(test_scsc_bt_qos_update),
	KUNIT_CASE(test_scsc_bt_qos_work),
	KUNIT_CASE(scsc_bt_qos_null_ptr_test),
	{}
};

static struct kunit_suite scsc_bt_qos_test_suite = {
	.name = "scsc_bt_qos_unittest",
	.test_cases = scsc_bt_qos_test_cases,
};

kunit_test_suite(scsc_bt_qos_test_suite);

#else /* CONFIG_SCSC_QOS not enabled */

static struct kunit_case scsc_bt_qos_test_cases[] = {
	{}
};

static struct kunit_suite scsc_bt_qos_test_suite = {
	.name = "scsc_bt_qos_unittest",
	.test_cases = scsc_bt_qos_test_cases,
};

kunit_test_suite(scsc_bt_qos_test_suite);

#endif /* CONFIG_SCSC_QOS */

MODULE_LICENSE("GPL");
MODULE_AUTHOR("SSCR");
MODULE_VERSION("development");
MODULE_DESCRIPTION("scsc_bt driver KUnit");

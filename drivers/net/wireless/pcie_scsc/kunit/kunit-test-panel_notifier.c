// SPDX-License-Identifier: GPL-2.0
#include <kunit/test.h>

#include <kunit/assert.h>
#include "kunit-common.h"
#include "kunit-mock-mlme.h"
#include "../panel_notifier.h"
#include "../hip.h"
#include "../panel_notifier.c"

static void test_wlbt_panel_state_notifier_null_msg(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct notifier_block *nb = &sdev->panel_notifier;
	int ret;
	u16 host_state;

	ret = wlbt_panel_state_notifier(nb, 0, NULL);
	KUNIT_EXPECT_EQ(test, -EINVAL, ret);
}

static void test_wlbt_panel_state_notifier_state_on(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct notifier_block *nb = &sdev->panel_notifier;
	struct panel_notifier_event_data *msg;
	int ret;
	u16 host_state;

	msg = kunit_kzalloc(test, sizeof(struct panel_notifier_event_data), GFP_KERNEL);
	msg->state = PANEL_EVENT_PANEL_STATE_ON;
	atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_STARTED);
	ret = wlbt_panel_state_notifier(nb, 0, msg);
	host_state = sdev->device_config.host_state;
	KUNIT_EXPECT_EQ(test, 0, host_state);
}

static void test_wlbt_panel_state_notifier_state_off(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct notifier_block *nb = &sdev->panel_notifier;
	struct panel_notifier_event_data *msg;
	int ret;
	u16 host_state;

	msg = kunit_kzalloc(test, sizeof(struct panel_notifier_event_data), GFP_KERNEL);
	msg->state = PANEL_EVENT_PANEL_STATE_OFF;
	atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_STARTED);
	ret = wlbt_panel_state_notifier(nb, 0, msg);
	host_state = sdev->device_config.host_state;
	KUNIT_EXPECT_EQ(test, 0x0000, host_state);
}

static void test_wlbt_panel_state_notifier_hip_state_stopping(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct notifier_block *nb = &sdev->panel_notifier;
	struct panel_notifier_event_data *msg;
	int ret;
	u16 host_state;

	msg = kunit_kzalloc(test, sizeof(struct panel_notifier_event_data), GFP_KERNEL);
	msg->state = PANEL_EVENT_PANEL_STATE_OFF;
	atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_STOPPING);
	ret = wlbt_panel_state_notifier(nb, 0, msg);
	host_state = sdev->device_config.host_state;
	KUNIT_EXPECT_EQ(test, 0x0000, host_state);
}

static void test_wlbt_register_panel_state_notifier(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);

	wlbt_register_panel_state_notifier(sdev);
}

static void test_wlbt_unregister_panel_state_notifier(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);

	wlbt_unregister_panel_state_notifier(sdev);
}

static void test_negative_wlbt_panel_state_notifier_null_msg(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct notifier_block *nb = &sdev->panel_notifier;
	int ret;
	u16 host_state;

	ret = wlbt_panel_state_notifier(nb, 0, NULL);
	KUNIT_EXPECT_EQ(test, -EINVAL, ret);
}

static void test_negative_wlbt_panel_state_notifier_state_on(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct notifier_block *nb = &sdev->panel_notifier;
	struct panel_notifier_event_data *msg;
	int ret;
	u16 host_state;

	msg = kunit_kzalloc(test, sizeof(struct panel_notifier_event_data), GFP_KERNEL);
	msg->state = PANEL_EVENT_PANEL_STATE_ON;
	atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_STARTED);
	ret = wlbt_panel_state_notifier(nb, 0, msg);
	host_state = sdev->device_config.host_state;
	KUNIT_EXPECT_NE(test, -1, host_state);
}

static void test_negative_wlbt_panel_state_notifier_state_off(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct notifier_block *nb = &sdev->panel_notifier;
	struct panel_notifier_event_data *msg;
	int ret;
	u16 host_state;

	msg = kunit_kzalloc(test, sizeof(struct panel_notifier_event_data), GFP_KERNEL);
	msg->state = PANEL_EVENT_PANEL_STATE_OFF;
	atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_STARTED);
	ret = wlbt_panel_state_notifier(nb, 0, msg);
	host_state = sdev->device_config.host_state;
	KUNIT_EXPECT_NE(test, -1, host_state);
}

static void test_negative_wlbt_panel_state_notifier_hip_state_stopping(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);
	struct notifier_block *nb = &sdev->panel_notifier;
	struct panel_notifier_event_data *msg;
	int ret;
	u16 host_state;

	msg = kunit_kzalloc(test, sizeof(struct panel_notifier_event_data), GFP_KERNEL);
	msg->state = PANEL_EVENT_PANEL_STATE_OFF;
	atomic_set(&sdev->hip.hip_state, SLSI_HIP_STATE_STOPPING);
	ret = wlbt_panel_state_notifier(nb, 0, msg);
	host_state = sdev->device_config.host_state;
	KUNIT_EXPECT_NE(test, -1, host_state);
}

static void test_negative_wlbt_register_panel_state_notifier(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);

	wlbt_register_panel_state_notifier(sdev);
}

static void test_negative_wlbt_unregister_panel_state_notifier(struct kunit *test)
{
	struct slsi_dev *sdev = TEST_TO_SDEV(test);

	wlbt_unregister_panel_state_notifier(sdev);
}

static int panel_notifier_test_init(struct kunit *test)
{
	test_dev_init(test);

	return 0;
}

static void panel_notifier_test_exit(struct kunit *test)
{
}

static struct kunit_case panel_notifier_test_cases[] = {
	KUNIT_CASE(test_wlbt_panel_state_notifier_null_msg),
	KUNIT_CASE(test_wlbt_panel_state_notifier_state_on),
	KUNIT_CASE(test_wlbt_panel_state_notifier_state_off),
	KUNIT_CASE(test_wlbt_panel_state_notifier_hip_state_stopping),
	KUNIT_CASE(test_wlbt_register_panel_state_notifier),
	KUNIT_CASE(test_wlbt_unregister_panel_state_notifier),
	KUNIT_CASE(test_negative_wlbt_panel_state_notifier_null_msg),
	KUNIT_CASE(test_negative_wlbt_panel_state_notifier_state_on),
	KUNIT_CASE(test_negative_wlbt_panel_state_notifier_state_off),
	KUNIT_CASE(test_negative_wlbt_panel_state_notifier_hip_state_stopping),
	KUNIT_CASE(test_negative_wlbt_register_panel_state_notifier),
	KUNIT_CASE(test_negative_wlbt_unregister_panel_state_notifier),
	{}
};

static struct kunit_suite panel_notifier_test_suite[] = {
	{
		.name = "kunit-panel_notifier-test",
		.test_cases = panel_notifier_test_cases,
		.init = panel_notifier_test_init,
		.exit = panel_notifier_test_exit,
	}};

kunit_test_suites(panel_notifier_test_suite);


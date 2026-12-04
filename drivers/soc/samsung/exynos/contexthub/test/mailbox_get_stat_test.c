/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * CHUB IF Driver Exynos specific code
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 * Authors:
 *   Hyangmin Bae <hyangmin.bae@samsung.com>
 *
 */
#include <kunit/test.h>
#include <kunit/visibility.h>
#include "mailbox_get_stat_test.h"

MODULE_IMPORT_NS(EXPORTED_FOR_KUNIT_TESTING);

static uint32_t test_id;

static int mailbox_get_stat_test_suite_init(struct kunit_suite *suite)
{
	return 0;
}

static int mailbox_get_stat_test_init(struct kunit *test)
{
	test_id = -1;
	return 0;
}

static void mailbox_get_stat_sample_test(struct kunit *test)
{
	int result = 0;

	test_id = 0;
	result = (int)mailboxGetStat(test_id);
	KUNIT_EXPECT_LE(test, result, 1);
}

static struct kunit_case mailbox_get_stat_test_cases[] = {
	KUNIT_CASE(mailbox_get_stat_sample_test),
	{},
};

static struct kunit_suite mailbox_get_stat_test_suite = {
	.name = "chub_exynos",
	.init = mailbox_get_stat_test_init,
	.suite_init = mailbox_get_stat_test_suite_init,
	.test_cases = mailbox_get_stat_test_cases,
};


kunit_test_suites(&mailbox_get_stat_test_suite);

MODULE_LICENSE("GPL");

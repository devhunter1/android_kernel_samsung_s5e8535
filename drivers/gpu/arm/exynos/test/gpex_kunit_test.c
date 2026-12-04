// SPDX-License-Identifier: GPL-2.0
/*
 * exynos_kunit_test.c - Samsung Exynos GPU KUnit tests
 *
 * Copyright (C) 2026 Samsung Electronics Co., Ltd.
 */

#include <kunit/test.h>

#include "gpex_kunit_test.h"

/* Test init */
static int gpex_test_init(struct kunit *test)
{
    return 0;
}

/* ---- Test case ---- */

static void gpex_get_debug_level_test(struct kunit *test)
{
    int debug_level;
    debug_level = gpex_utils_get_debug_level();

    /* Basic sanity check */
    KUNIT_EXPECT_GE(test, debug_level, 0);
}

/* ---- Test cases ---- */

static struct kunit_case gpex_test_cases[] = {
    KUNIT_CASE(gpex_get_debug_level_test),
    {},
};

/* ---- Test suite ---- */

static struct kunit_suite gpex_test_suite = {
    .name = "gpex_exynos",
    .init = gpex_test_init,
    .test_cases = gpex_test_cases,
};

kunit_test_suites(&gpex_test_suite);

MODULE_LICENSE("GPL");

// SPDX-License-Identifier: GPL-2.0
#include <kunit/test.h>
#include <kunit/static_stub.h>
#include <kunit/visibility.h>

#include "gnss_utils.h"

MODULE_IMPORT_NS(EXPORTED_FOR_KUNIT_TESTING);

static int gnss_spi_exynos_test_init(struct kunit *test){ return 0; }

static void gnss_spi_exynos_test_exit(struct kunit *test){}

static void gnss_spi_exynos_version_test(struct kunit *test)
{
        KUNIT_EXPECT_NOT_NULL(test, get_gnss_spi_driver_version());
}

static struct kunit_case gnss_spi_exynos_test_cases[] = {
        KUNIT_CASE(gnss_spi_exynos_version_test),
        {}
};

static struct kunit_suite gnss_spi_exynos_test_suite = {
        .name = "gnss_spi_exynos",
        .init = gnss_spi_exynos_test_init,
        .exit = gnss_spi_exynos_test_exit,
        .test_cases = gnss_spi_exynos_test_cases,
};

kunit_test_suites(&gnss_spi_exynos_test_suite);

MODULE_LICENSE("GPL");

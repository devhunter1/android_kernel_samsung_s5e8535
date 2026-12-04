// SPDX-License-Identifier: GPL-2.0

#include <kunit/test.h>
#include <kunit/static_stub.h>
#include "../mailbox.h"

MODULE_IMPORT_NS(EXPORTED_FOR_KUNIT_TESTING);

static int custos_test_init(struct kunit *test) {
	kunit_info(test, "%s\n", __func__);
	return 0;
}

static void custos_test_exit(struct kunit *test) {
	kunit_info(test, "%s\n", __func__);
}

static void custos_test_get_checksum(struct kunit *test) {
	const char *src = "hello world";
	uint32_t ret = custos_get_checksum((uint8_t *)src, 11);

	KUNIT_EXPECT_EQ(test, ret, 0xd4a1185);
}

static void custos_test_custos_cache(struct kunit *test) {
	void *ptr;
	uint32_t cnt = 0;

	custos_mailbox_init();

	cnt = custos_cache_cnt(true);

	KUNIT_EXPECT_EQ(test, custos_cache_cnt(true), cnt);
	ptr = custos_cache_alloc(0x100);
	KUNIT_EXPECT_NOT_NULL(test, ptr);
	KUNIT_EXPECT_EQ(test, custos_cache_cnt(true), cnt - 1);
	custos_cache_free(ptr);
	KUNIT_EXPECT_EQ(test, custos_cache_cnt(true), cnt);
}

static struct kunit_case custos_test_cases[] = {
	KUNIT_CASE(custos_test_get_checksum),
	KUNIT_CASE(custos_test_custos_cache),
	{}
};

static struct kunit_suite custos_test_suite = {
	.name = "custos_exynos",
	.init = custos_test_init,
	.exit = custos_test_exit,
	.test_cases = custos_test_cases,
};

kunit_test_suites(&custos_test_suite);

MODULE_LICENSE("GPL");

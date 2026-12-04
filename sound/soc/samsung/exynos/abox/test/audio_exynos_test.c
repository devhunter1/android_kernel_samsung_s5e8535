// SPDX-License-Identifier: GPL-2.0

#include "audio_exynos_test.h"

static struct abox_data *abox_data;
static struct device *abox_dev;

static int audio_exynos_test_init(struct kunit *test)
{
	abox_data = abox_get_abox_data();
	abox_dev = abox_get_abox_dev();

	return 0;
}

static void audio_exynos_sample_test(struct kunit *test)
{
	unsigned long result;
	bool input = true;

	result = abox_get_waiting_ns(input);

	if (!abox_data)
		KUNIT_EXPECT_EQ(test, 0UL, result);
	else
		KUNIT_EXPECT_EQ(test, 1000000000UL, result);
}

static struct kunit_case audio_exynos_test_cases[] = {
	KUNIT_CASE(audio_exynos_sample_test),
	{}
};

static struct kunit_suite audio_exynos_test_suite = {
	.name = "audio_exynos",
	.init = audio_exynos_test_init,
	.test_cases = audio_exynos_test_cases,
};

kunit_test_suites(&audio_exynos_test_suite);

MODULE_LICENSE("GPL");


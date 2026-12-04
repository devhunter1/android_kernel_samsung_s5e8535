/* SPDX-License-Identifier: GPL-2.0 */
/*
 * KUnit for notifier in s2se110
 *
 * Copyright (C) 2025, Samsung Electronics.
 */

#include <kunit/test.h>
#if IS_ENABLED(CONFIG_KUNIT) && IS_ENABLED(CONFIG_GCOV_KERNEL)

static struct s2se110_dev *s2se110;

static void s2se110_call_interrupt_test(struct kunit *test)
{
	uint8_t vgi_src[6] = {0};

	vgi_src[1] |= S2SE110_VGI1_IRQ_EXTRA1;
	s2se110_irq_handler(s2se110->dev, vgi_src);
}

static struct kunit_case s2se110_irq_test_cases[]={
	KUNIT_CASE(s2se110_call_interrupt_test),
	{}
};

static int s2se110_irq_test_init(struct kunit *test)
{
	return 0;
}

static void s2se110_irq_test_exit(struct kunit *test)
{
}

static struct kunit_suite s2se110_irq_test_suite = {
	.name = "s2se110_irq_kunit",
	.init = s2se110_irq_test_init,
	.exit = s2se110_irq_test_exit,
	.test_cases = s2se110_irq_test_cases,
};

static struct kunit_suite *s2se110_irq_test_suites[] = {
	&s2se110_irq_test_suite, NULL
};

int s2se110_irq_kunit_init(void *data)
{
	s2se110 = (struct s2se110_dev*)data;
	dev_info(s2se110->dev, "%s start\n", __func__);
	return __kunit_test_suites_init(s2se110_irq_test_suites, 1);
}

void s2se110_irq_kunit_exit(void)
{
	return __kunit_test_suites_exit(s2se110_irq_test_suites, 1);
}
#endif /* CONFIG_KUNIT && CONFIG_GCOV_KERNEL */

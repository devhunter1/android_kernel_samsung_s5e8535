/* SPDX-License-Identifier: GPl-2.0 */
/*
 * KUnit header for notifier in s2se110
 *
 * Copyright (C) 2025, Samsung Electronics.
 */

#ifndef _S2SE110_IRQ_KUNIT_H_
#define _S2SE110_IRQ_KUNIT_H_
#include <linux/pmic/s2se110-mfd.h>

#if IS_ENABLED(CONFIG_KUNIT) && IS_ENABLED(CONFIG_GCOV_KERNEL)
int s2se110_irq_kunit_init(void *data);
void s2se110_irq_kunit_exit(void);
#else
static inline int s2se110_irq_kunit_init(void *data)
{
	panic("%s: config is disabled\n", __func__);
	return 0;
}
static inline void s2se110_irq_kunit_exit(void) { }
#endif
#endif

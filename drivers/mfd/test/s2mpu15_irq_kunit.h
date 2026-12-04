/* SPDX-License-Identifier: GPl-2.0 */
/*
 * KUnit header for notifier in s2mpu15
 *
 * Copyright (C) 2025, Samsung Electronics.
 */

#ifndef _S2MPU15_IRQ_KUNIT_H_
#define _S2MPU15_IRQ_KUNIT_H_
#include <linux/pmic/s2mpu15-mfd.h>

#if IS_ENABLED(CONFIG_KUNIT) && IS_ENABLED(CONFIG_GCOV_KERNEL)
int s2mpu15_irq_kunit_init(void *data);
void s2mpu15_irq_kunit_exit(void);
#else
static inline int s2mpu15_irq_kunit_init(void *data)
{
	return 0;
}
static inline void s2mpu15_irq_kunit_exit(void) { }
#endif
#endif

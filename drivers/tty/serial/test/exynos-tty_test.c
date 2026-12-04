// SPDX-License-Identifier: GPL-2.0-only
/**
 * Samsung Exynos TTY Serial Test Driver for KUNIT
 *
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
 */

#include <kunit/test.h>
#include <linux/dmaengine.h>
#include <linux/dma-mapping.h>
#include <linux/platform_device.h>
#define CONFIG_EXYNOS_CPUPM
#define uart_register_driver dummy_uart_register_driver
#define exynos_cpupm_notifier_register dummy_exynos_cpupm_notifier_register
#define register_reboot_notifier dummy_register_reboot_notifier
#define register_pm_notifier dummy_register_pm_notifier
#define platform_driver_unregister dummy_platform_driver_unregister
#define uart_unregister_driver dummy_uart_unregister_driver
#define __platform_driver_register dummy__platform_driver_register

MODULE_IMPORT_NS(EXPORTED_FOR_KUNIT_TESTING);

#include "../exynos_tty.h"
int dummy__platform_driver_register(struct platform_driver *drv,
				struct module *owner){
					printk("jjs-------------");
					return 0;
				}
int dummy_uart_register_driver(struct uart_driver *drv){
	return 0;
}
int dummy_exynos_cpupm_notifier_register(struct notifier_block *nb){
	return 0;
}
int dummy_register_reboot_notifier(struct notifier_block *nb){
	return 0;
}
int dummy_register_pm_notifier(struct notifier_block *nb){
	return 0;
}
void dummy_platform_driver_unregister(struct platform_driver *drv){

}
void dummy_uart_unregister_driver(struct uart_driver *drv){

}

static int exynos_tty_test_init(struct kunit *test)
{
	return 0;
}

static void exynos_tty_sample_test(struct kunit *test)
{
	int result = 0;
	struct exynos_uart_port exynos_port = {};
	struct uart_port *port = &exynos_port.port;
	struct exynos_uart_info	*info = kzalloc(sizeof(struct exynos_uart_info), GFP_KERNEL);
	info->type = PORT_S3C6400;
	exynos_port.info = info;

	result = exynos_serial_has_interrupt_mask(port);
	KUNIT_EXPECT_EQ(test, 1, result);
}

static struct kunit_case exynos_tty_test_cases[] = {
	KUNIT_CASE(exynos_tty_sample_test),
	{},
};

static struct kunit_suite exynos_tty_test_suite = {
	.name = "uart_exynos",
	.init = exynos_tty_test_init,
	.test_cases = exynos_tty_test_cases,
};

kunit_test_suites(&exynos_tty_test_suite);

MODULE_LICENSE("GPL v2");

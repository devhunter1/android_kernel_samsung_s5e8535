
#include <kunit/test.h>
#include <kunit/visibility.h>
#include <linux/gpio/driver.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/platform_device.h>
#include <linux/io.h>
#include <linux/property.h>
#include <linux/slab.h>
#include <linux/err.h>
#include <linux/gpio/driver.h>
#include <linux/irqdomain.h>
#include <linux/of_device.h>
#include <linux/spinlock.h>
#include <linux/syscore_ops.h>
#include <linux/seq_file.h>
#include <linux/gpio.h>
#include "../pinctrl-samsung.h"
#include "pinctrl-exynos_test.h"

MODULE_IMPORT_NS(EXPORTED_FOR_KUNIT_TESTING);


#define TEST_MMIO_SIZE 0xFFFF

static char fake_mmio[TEST_MMIO_SIZE];

int exynos_eint_gpio_init(struct samsung_pinctrl_drv_data *d) {return 0;}
int exynos_eint_wkup_init(struct samsung_pinctrl_drv_data *d) {return 0;}
void exynos_pinctrl_suspend(struct samsung_pinctrl_drv_data *drvdata) {}
void exynos_pinctrl_resume(struct samsung_pinctrl_drv_data *drvdata) {}

static int pinctrl_test_init(struct kunit *test){
    return 0;
}

static void samsung_gpio_set_value_test(struct kunit *test){
    unsigned offset = 1;
    int value = 1;
    void __iomem *reg = NULL;
	struct gpio_chip *gc = kzalloc(sizeof(struct gpio_chip), GFP_KERNEL);
	struct samsung_pin_bank *bank = kzalloc(sizeof(struct samsung_pin_bank), GFP_KERNEL);
	struct samsung_pin_bank_type *type = kzalloc(sizeof(struct samsung_pin_bank_type), GFP_KERNEL);
	struct samsung_pinctrl_drv_data *drvdata = kzalloc(sizeof(struct samsung_pinctrl_drv_data), GFP_KERNEL);
	struct samsung_pin_group *pin_groups = kzalloc(sizeof(struct samsung_pin_group) * 4, GFP_KERNEL);

	gc->ngpio = 1;
	KUNIT_EXPECT_EQ(test, gpiochip_add_data(gc,(void *)bank), 0);

	bank->type = type;

	bank->pctl_base = (void __iomem *)fake_mmio;
	bank->pctl_offset = 0;
	bank->grange.pin_base = 0;
	drvdata->pin_groups = pin_groups;
	bank->drvdata = drvdata;

	type->reg_offset[PINCFG_TYPE_DAT] = 0;
	reg = bank->pctl_base + bank->pctl_offset;
	writel(0, reg + type->reg_offset[PINCFG_TYPE_DAT]);

	samsung_gpio_set_value(gc, offset, value);

	KUNIT_EXPECT_EQ(test, readl(reg + type->reg_offset[PINCFG_TYPE_DAT]), 2);
	KUNIT_EXPECT_EQ(test, bank->drvdata->pin_groups[offset].state[PINCFG_TYPE_DAT], value);

	kfree(pin_groups);
	kfree(drvdata);
	kfree(type);
	kfree(bank);
	kfree(gc);
}

static struct kunit_case pinctrl_test_cases[] = {
	KUNIT_CASE(samsung_gpio_set_value_test),
	{},
};

static struct kunit_suite pinctrl_test_suite = {
	.name = "gpio_exynos",
	.init = pinctrl_test_init,
	.test_cases =pinctrl_test_cases,
};

kunit_test_suites(&pinctrl_test_suite);

MODULE_LICENSE("GPL");
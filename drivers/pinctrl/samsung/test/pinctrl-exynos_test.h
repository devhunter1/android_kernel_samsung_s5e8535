#ifndef _GPIO_KUNIT_TEST_H
#define _GPIO_KUNIT_TEST_H
void samsung_gpio_set_value(struct gpio_chip *gc,
					  unsigned offset, int value);
#endif /* _GPIO_KUNIT_TEST_H */
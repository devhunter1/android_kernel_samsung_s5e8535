// SPDX-License-Identifier: GPL-2.0-only
/* dcpu_dev.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#pragma once

/*******************************************************
 *********************** Defines ***********************
 *******************************************************/
#define CDEV_NAME "exynos_dcpu"
#define DCPU_MAGIC			'd'

#define DCPU_IO(nr)			_IO(DCPU_MAGIC, nr)
#define DCPU_IOCTL_NR(n)	_IOC_NR(DCPU_IO(n))
#define DCPU_IOCTL_DEF(ioctl, _func, _flags)	\
	{		\
		.cmd = ioctl,			\
		.func = _func,			\
		.flags = _flags,		\
	}

#define DCPU_CORE_IOCTL_COUNT	ARRAY_SIZE(dcpu_ioctl_table)

#define DCPU_IOCTL_PWR_ON	_IO(DCPU_MAGIC, 0)
#define DCPU_IOCTL_PWR_OFF	_IO(DCPU_MAGIC, 1)
#define DCPU_IOCTL_START	_IO(DCPU_MAGIC, 2)
#define DCPU_IOCTL_STOP		_IO(DCPU_MAGIC, 3)

/*******************************************************
 ***************** Function Declarator *****************
 *******************************************************/
long dcpu_dev_ioctl(struct file *file, unsigned int cmd, unsigned long arg_);
struct dcpu_ioctl_desc get_dcpu_ioctl_table(unsigned int nr);

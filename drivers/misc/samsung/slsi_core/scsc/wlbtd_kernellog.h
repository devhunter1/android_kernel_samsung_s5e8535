/****************************************************************************
 *
 * Copyright (c) 2014 - 2025 Samsung Electronics Co., Ltd. All rights reserved
 *
 ****************************************************************************/

#ifndef __WLBTD_KERNELLOG_H__
#define __WLBTD_KERNELLOG_H__

void wlbtd_kernellog_set_region(unsigned long mem_start);
int wlbtd_kernellog_create(void);
int wlbtd_kernellog_destroy(void);
#endif /* __WLBTD_KERNELLOG_H__ */

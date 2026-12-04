/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * CHUB IF Driver Exynos specific code
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 * Authors:
 *	 Sukwon Ryu <sw.ryoo@samsung.com>
 *
 */
#ifndef _S5E8535_H_
#define _S5E8535_H_

#define CONTEXTHUB_CPU_CM4
#define LOGBUF_NUM 80

#ifdef CONFIG_SENSOR_DRV
  #define IPC_MAX_PAYLOAD (1 * 1024) /* 1KB */
#endif /* CONFIG_SENSOR_DRV */

#endif /* _S5E8535_H_ */

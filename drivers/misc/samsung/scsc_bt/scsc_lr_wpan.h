/****************************************************************************
 *
 *       Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 ****************************************************************************/

#ifndef __SCSC_LR_WPAN_H
#define __SCSC_LR_WPAN_H

#include "scsc_bt_priv.h"

#define SCSC_LR_WPAN_DEVICE_NAME        "scsc_lr_wpan_0"
#define SCSC_LR_WPAN_TAG_HW_ERROR       0x3
#define SCSC_LR_WPAN_HW_ERROR_LENGTH    2

void scsc_lr_wpan_update_btlog_enables(u32 low0, u32 high0,
				       u32 low1, u32 high1);
bool scsc_lr_wpan_is_service_started(void);
bool scsc_lr_wpan_recovery_in_progress(void);

int scsc_lr_wpan_module_init(struct scsc_common_service *service,
			     struct mutex *lock);
void scsc_lr_wpan_module_exit(void);

#endif /* __SCSC_LR_WPAN_H */

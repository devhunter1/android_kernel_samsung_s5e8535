/****************************************************************************
 *
 *  Copyright (c) 2026 Samsung Electronics Co., Ltd. All rights reserved.
 *
 ****************************************************************************/

#include <linux/module.h>

#ifndef __FW_PLATFORM_NAME_H
#define __FW_PLATFORM_NAME_H

/* Returns a platform config string if the revision number passed in the argument
 * matches the list of revision number to platform string mapping.
 */
char* mx_get_fw_conf_folder(void);

#endif

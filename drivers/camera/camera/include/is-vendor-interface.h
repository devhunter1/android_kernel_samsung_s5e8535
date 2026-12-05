/*
 * Samsung Exynos SoC series Camera driver
 *
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef _IS_VENDOR_INTERFACE_H
#define _IS_VENDOR_INTERFACE_H

struct is_vendor_interface_ops {
	int (*register_dev_ril_bridge_event_notifier)(struct notifier_block *nb);
	int (*get_cp_adaptive_mipi)(void);
	bool (*kg_resource_is_locked)(void);
	bool (*sec_debug_get_force_upload)(void);
	void (*sec_abc_send_event)(char *str);
#if IS_ENABLED(CONFIG_LEDS_SM5714B)
	int32_t (*sm5714b_fled_mode_ctrl)(int state, uint32_t brightness);
	int (*set_sm5714_rear_flash)(const char *buf, size_t count);
	int (*get_sm5714_rear_flash)(char *buf);
#endif
};

extern int is_vendor_register_ops(struct is_vendor_interface_ops *ops);

#endif /* _IS_VENDOR_INTERFACE_H */

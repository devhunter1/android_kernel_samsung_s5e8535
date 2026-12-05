// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2021 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef PABLO_SOCK_H
#define PABLO_SOCK_H

typedef int (*pablo_sock_msg_handler)(char *buf, size_t size);

#if IS_ENABLED(CONFIG_PABLO_SOCKET_LAYER)
int pablo_sock_init(void);
void pablo_sock_exit(void);

#if IS_ENABLED(CONFIG_PABLO_TUNING_SOCKET)
int pablo_tuning_start(void);
void pablo_tuning_stop(void *data);
#endif

#if IS_ENABLED(CONFIG_PABLO_EIST_SERVER)
#define EIST_BUF_SIZE SZ_4K

int pablo_eist_server_start(pablo_sock_msg_handler handler, u32 max_of_cons);
void pablo_eist_server_stop(void);
int pablo_eist_server_send(char *buf, size_t len);
u32 pablo_eist_server_get_send_id(void);
bool pablo_eist_server_is_working(void);
#endif

#else
#define pablo_tuning_start() do_nothing_0
#define pablo_tuning_stop(args...) do_nothing(args)

#define pablo_sock_init() do_nothing_0
#define pablo_sock_exit() do_nothing()
#endif

#endif /* PABLO_SOCK_H */

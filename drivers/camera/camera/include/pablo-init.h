/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef IS_PABLO_INIT_H
#define IS_PABLO_INIT_H

#include "is-config.h"
#include "pablo-kernel-variant.h"

#define IS_MEMLOG_DUMP_MAX 40

struct pablo_memlog_operations {
	struct memlog_obj *(*alloc_printf)(struct memlog *desc, size_t size,
		struct memlog_obj *file_obj, const char *name, u32 uflag);
	struct memlog_obj *(*alloc_dump)(struct memlog *desc, size_t size, phys_addr_t paddr,
		bool is_sfr, struct memlog_obj *file_objs, const char *name);
	struct memlog_obj *(*alloc_direct)(
		struct memlog *desc, size_t size, struct memlog_obj *file_obj, const char *name);
	int (*do_dump)(struct memlog_obj *obj, int log_level);
	int (*dump_direct)(struct memlog_obj *obj, int log_level);
};

enum pablo_init_memlog_id {
	PABLO_MEMLOG_DRV = 0,
	PABLO_MEMLOG_DDK,
	PABLO_MEMLOG_SFR,
	PABLO_MEMLOG_MAX,
};

struct pablo_mobj_printf {
	struct memlog_obj *obj;
	size_t size;
	char name[PATH_MAX];
	u32 uflag;
};

struct pablo_mobj_dump {
	struct memlog_obj *obj;
	char name[PATH_MAX];
	phys_addr_t paddr;
	u64 vaddr;
	size_t size;
};

struct pablo_memlog {
	struct memlog *desc;
	const struct pablo_memlog_operations *ops;
	struct pablo_mobj_printf printf[PABLO_MEMLOG_MAX];
	struct pablo_mobj_dump dump[IS_MEMLOG_DUMP_MAX];
	atomic_t dump_nums;
};

struct pablo_init_persistent {
	struct pablo_memlog pablo_init_memlog;
	struct list_head pablo_retention_regulator_list;
	ulong secure_mem_info[2]; /* size, addr */
	ulong non_secure_mem_info[2]; /* size, addr */
	bool pablo_modules_unloaded;
};

struct pablo_init_persistent *get_pip(void);
struct pablo_memlog *get_pablo_init_memlog(void);
struct list_head *get_pablo_retention_regulator_list(void);
void set_pablo_module_unloaded(void);
bool get_pablo_module_unloaded(void);

#if IS_ENABLED(CONFIG_PABLO_KUNIT_TEST)
struct pkt_init_ops {
	void (*pablo_init_parse_dt)(struct device *dev);
};

struct pkt_init_ops *pablo_kunit_get_pablo_init_test(void);
#endif
#endif /* IS_PABLO_INIT_H */

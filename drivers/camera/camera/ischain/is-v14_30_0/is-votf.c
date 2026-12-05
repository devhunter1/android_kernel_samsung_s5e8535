// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "is-core.h"
#include "is-votfmgr.h"
#include "is-votf-id-table.h"
#include "votf/pablo-votf.h"
#include "pablo-debug.h"

static unsigned int is_votf_ip[GROUP_ID_MAX] = {
	[GROUP_ID_3AA0 ... GROUP_ID_MAX-1] = 0xFFFFFFFF,
};

static unsigned int is_votf_id[GROUP_ID_MAX][ENTRY_END] = {
	[GROUP_ID_3AA0 ... GROUP_ID_MAX-1][ENTRY_SENSOR ... ENTRY_END-1] = 0xFFFFFFFF,
};

int is_get_votf_ip(int group_id)
{
	return is_votf_ip[group_id];
}

int is_get_votf_id(int group_id, int entry)
{
	return is_votf_id[group_id][entry];
}

u32 is_votf_get_token_size(struct votf_info *vinfo)
{
	return 0;
}

/* This function should be called in TRS */
void is_votf_get_master_vinfo(struct is_group *group, struct is_group **src_gr, int *src_id, int *src_entry)
{
}

/* This function should be called in TRS */
void is_votf_get_slave_vinfo(struct is_group *group, struct is_group **dst_gr, int *dst_id, int *dst_entry)
{
	*dst_gr = NULL;
	*dst_id = 0;
	*dst_entry = 0;
}

int is_hw_pdp_set_votf_config(struct is_group *group, struct is_sensor_cfg *s_cfg)
{
	/* PDP v4.0/v4.1 doesn't support VOTF input */
	return -EINVAL;
}

void is_votf_subdev_flush(struct is_group *group)
{
}

int is_votf_subdev_create_link(struct is_group *group)
{
	return -EINVAL;
}

#if defined(USE_VOTF_AXI_APB)
void is_votf_subdev_destroy_link(struct is_group *group)
{
}
#endif

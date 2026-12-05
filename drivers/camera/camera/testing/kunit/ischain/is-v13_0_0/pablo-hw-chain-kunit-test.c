// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include "pablo-kunit-test.h"
#include "is-core.h"
#include "is-hw-dvfs.h"

static void pablo_hw_chain_cfg_llc_size_kunit_test(struct kunit *test)
{
	u32 votf, mtnr, icpu;
	struct is_llc_way_num is_llc_way[IS_LLC_SN_END] = {
		/* default : VOTF 0MB, MTNR 0MB, ICPU 0MB*/
		{ 0, 0, 0 },
		/* FHD scenario : VOTF 0MB, MTNR 1MB, ICPU 2MB */
		{ 0, 1, 2 },
		/* UHD scenario : VOTF 0MB, MTNR 1MB, ICPU 1MB */
		{ 0, 1, 1 },
		/* 8K scenario : VOTF 0MB, MTNR 1MB, ICPU 1MB */
		{ 0, 1, 1 },
		/* preview scenario : VOTF 0MB, MTNR 1.5MB, ICPU 2MB */
		{ 0, 1, 2 },
	};
	bool utc_flag = true;

	pablo_cfg_llc_size(IS_DVFS_MODE_PHOTO, IS_LLC_SN_PREVIEW, &votf, &mtnr, &icpu);
	KUNIT_EXPECT_EQ(test, votf, is_llc_way[IS_LLC_SN_PREVIEW].votf);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, mtnr, is_llc_way[IS_LLC_SN_PREVIEW].mtnr);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, icpu, is_llc_way[IS_LLC_SN_PREVIEW].icpu);
	UTC_UPDATE_FLAG(utc_flag, test);

	pablo_cfg_llc_size(IS_DVFS_MODE_VIDEO, IS_LLC_SN_FHD - 1, &votf, &mtnr, &icpu);
	KUNIT_EXPECT_EQ(test, votf, is_llc_way[IS_LLC_SN_FHD].votf);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, mtnr, is_llc_way[IS_LLC_SN_FHD].mtnr);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, icpu, is_llc_way[IS_LLC_SN_FHD].icpu);
	UTC_UPDATE_FLAG(utc_flag, test);

	pablo_cfg_llc_size(IS_DVFS_MODE_VIDEO, IS_LLC_SN_UHD - 1, &votf, &mtnr, &icpu);
	KUNIT_EXPECT_EQ(test, votf, is_llc_way[IS_LLC_SN_UHD].votf);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, mtnr, is_llc_way[IS_LLC_SN_UHD].mtnr);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, icpu, is_llc_way[IS_LLC_SN_UHD].icpu);
	UTC_UPDATE_FLAG(utc_flag, test);

	pablo_cfg_llc_size(IS_DVFS_MODE_VIDEO, IS_LLC_SN_8K - 1, &votf, &mtnr, &icpu);
	KUNIT_EXPECT_EQ(test, votf, is_llc_way[IS_LLC_SN_8K].votf);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, mtnr, is_llc_way[IS_LLC_SN_8K].mtnr);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, icpu, is_llc_way[IS_LLC_SN_8K].icpu);
	UTC_UPDATE_FLAG(utc_flag, test);

	pablo_cfg_llc_size(IS_DVFS_MODE_VIDEO, IS_LLC_SN_PREVIEW, &votf, &mtnr, &icpu);
	KUNIT_EXPECT_EQ(test, votf, is_llc_way[IS_LLC_SN_DEFAULT].votf);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, mtnr, is_llc_way[IS_LLC_SN_DEFAULT].mtnr);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, icpu, is_llc_way[IS_LLC_SN_DEFAULT].icpu);
	UTC_UPDATE_FLAG(utc_flag, test);

	pablo_cfg_llc_size(IS_DVFS_MODE_CAPTURE, IS_LLC_SN_DEFAULT, &votf, &mtnr, &icpu);
	KUNIT_EXPECT_EQ(test, votf, is_llc_way[IS_LLC_SN_DEFAULT].votf);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, mtnr, is_llc_way[IS_LLC_SN_DEFAULT].mtnr);
	UTC_UPDATE_FLAG(utc_flag, test);
	KUNIT_EXPECT_EQ(test, icpu, is_llc_way[IS_LLC_SN_DEFAULT].icpu);
	UTC_UPDATE_FLAG(utc_flag, test);

	set_utc_result(KUTC_CFG_LLC_SIZE, UTC_ID_CFG_LLC_SIZE, utc_flag);
}

static struct kunit_case pablo_hw_chain_kunit_test_cases[] = {
	KUNIT_CASE(pablo_hw_chain_cfg_llc_size_kunit_test),
	{},
};

struct kunit_suite pablo_hw_chain_kunit_test_suite = {
	.name = "pablo-hw-chain-kunit-test",
	.test_cases = pablo_hw_chain_kunit_test_cases,
};
define_pablo_kunit_test_suites(&pablo_hw_chain_kunit_test_suite);

MODULE_LICENSE("GPL v2");

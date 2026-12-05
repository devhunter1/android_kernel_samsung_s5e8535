// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 * Pablo v15.0 specific functions
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/module.h>
#include <linux/delay.h>
#include <linux/kernel.h>
#include <linux/errno.h>
#include <linux/platform_device.h>
#include <linux/io.h>

#if IS_ENABLED(CONFIG_EXYNOS_SCI)
#include <soc/samsung/exynos-sci.h>
#endif

#include "is-config.h"
#include "is-param.h"
#include "is-type.h"
#include "is-core.h"
#include "is-hw-chain.h"
#include "is-device-sensor.h"
#include "is-device-csi.h"
#include "is-device-ischain.h"
#include "is-hw.h"
#include "../../interface/is-interface-library.h"
#include "votf/pablo-votf.h"
#include "is-hw-dvfs.h"
#include "pablo-device-iommu-group.h"
#include "is-hw-api-csis_pdp_top.h"
#include "pablo-smc.h"
#include "pablo-crta-interface.h"
#include "pablo-crta-bufmgr.h"
#include "pablo-irq.h"
#include "is-hw-param-debug.h"
#include "pablo-json.h"
#include "pablo-hw-ictrl.h"

#define REQ_CINROW_RATIO   30 /* 30% of sensor v_valid */
#define DVFS_LEVEL_RATIO   2 /* clock change ratio */
#define MAX_FRAME_DURATION 33000 /* 33ms */

#define CHK_HW_PDP(hw_id) (hw_id >= DEV_HW_PAF0 && hw_id <= DEV_HW_PAF_MAX)
#define CHK_HW_BYRP(hw_id) (hw_id >= DEV_HW_BYRP0 && hw_id <= DEV_HW_BYRP_MAX)
#define CHK_HW_RGBP(hw_id) (hw_id >= DEV_HW_RGBP0 && hw_id <= DEV_HW_RGBP_MAX)
#define CHK_HW_YUVSC(hw_id) (hw_id >= DEV_HW_YUVSC0 && hw_id <= DEV_HW_YUVSC_MAX)
#define CHK_HW_MLSC(hw_id) (hw_id >= DEV_HW_MLSC0 && hw_id <= DEV_HW_MLSC_MAX)

static const enum is_subdev_id subdev_id[GROUP_SLOT_MAX] = {
	[GROUP_SLOT_SENSOR] = ENTRY_SENSOR,
	[GROUP_SLOT_PAF] = ENTRY_PAF,
	[GROUP_SLOT_BYRP] = ENTRY_BYRP,
	[GROUP_SLOT_RGBP] = ENTRY_RGBP,
	[GROUP_SLOT_YUVSC] = ENTRY_YUVSC,
	[GROUP_SLOT_MLSC] = ENTRY_MLSC,
	[GROUP_SLOT_MTNR] = ENTRY_MTNR,
	[GROUP_SLOT_MSNR] = ENTRY_MSNR,
	[GROUP_SLOT_YUVP] = ENTRY_YUVP,
	[GROUP_SLOT_MCS] = ENTRY_MCS,
};

static const char *const subdev_id_name[GROUP_SLOT_MAX] = {
	[GROUP_SLOT_SENSOR] = "SSX",
	[GROUP_SLOT_PAF] = "PXS",
	[GROUP_SLOT_BYRP] = "BYRP",
	[GROUP_SLOT_RGBP] = "RGBP",
	[GROUP_SLOT_YUVSC] = "YUVSC",
	[GROUP_SLOT_MLSC] = "MLSC",
	[GROUP_SLOT_MTNR] = "MTNR",
	[GROUP_SLOT_MSNR] = "MSNR",
	[GROUP_SLOT_YUVP] = "YUVP",
	[GROUP_SLOT_MCS] = "MXS",
};

static const struct is_subdev_ops *(*subdev_ops[GROUP_SLOT_MAX])(void) = {
	[0 ... GROUP_SLOT_MAX - 1] = NULL,
	[GROUP_SLOT_SENSOR] = pablo_get_is_subdev_sensor_ops,
	[GROUP_SLOT_PAF] = pablo_get_is_subdev_paf_ops,
	[GROUP_SLOT_BYRP] = pablo_get_is_subdev_byrp_ops,
	[GROUP_SLOT_RGBP] = pablo_get_is_subdev_rgbp_ops,
	[GROUP_SLOT_YUVSC] = pablo_get_is_subdev_yuvsc_ops,
	[GROUP_SLOT_MLSC] = pablo_get_is_subdev_mlsc_ops,
	[GROUP_SLOT_MTNR] = pablo_get_is_subdev_mtnr_ops,
	[GROUP_SLOT_MSNR] = pablo_get_is_subdev_msnr_ops,
	[GROUP_SLOT_YUVP] = pablo_get_is_subdev_yuvp_ops,
	[GROUP_SLOT_MCS] = pablo_get_is_subdev_mcs_ops,
};

static struct pablo_rta_frame_info __prfi[IS_STREAM_COUNT];

static const int ioresource_to_hw_id[IORESOURCE_MAX] = {
	[0 ... IORESOURCE_MAX - 1] = DEV_HW_END,
	[IORESOURCE_BYRP0] = DEV_HW_BYRP0,
	[IORESOURCE_BYRP1] = DEV_HW_BYRP1,
	[IORESOURCE_BYRP2] = DEV_HW_BYRP2,
	[IORESOURCE_BYRP3] = DEV_HW_BYRP3,
	[IORESOURCE_RGBP0] = DEV_HW_RGBP0,
	[IORESOURCE_RGBP1] = DEV_HW_RGBP1,
	[IORESOURCE_RGBP2] = DEV_HW_RGBP2,
	[IORESOURCE_RGBP3] = DEV_HW_RGBP3,
	[IORESOURCE_YUVSC0] = DEV_HW_YUVSC0,
	[IORESOURCE_YUVSC1] = DEV_HW_YUVSC1,
	[IORESOURCE_YUVSC2] = DEV_HW_YUVSC2,
	[IORESOURCE_YUVSC3] = DEV_HW_YUVSC3,
	[IORESOURCE_MLSC0] = DEV_HW_MLSC0,
	[IORESOURCE_MLSC1] = DEV_HW_MLSC1,
	[IORESOURCE_MLSC2] = DEV_HW_MLSC2,
	[IORESOURCE_MLSC3] = DEV_HW_MLSC3,
	[IORESOURCE_MTNR0] = DEV_HW_MTNR0,
	[IORESOURCE_MTNR1] = DEV_HW_MTNR1,
	[IORESOURCE_MSNR] = DEV_HW_MSNR,
	[IORESOURCE_YUVP] = DEV_HW_YPP,
	[IORESOURCE_MCSC] = DEV_HW_MCSC0,
};

static const u32 s2mpu_address_table[SYSMMU_DMAX_S2] = {
	[SYSMMU_S0_BYRP_S2 ... SYSMMU_DMAX_S2 - 1] = 0,
	[SYSMMU_S0_BYRP_S2] = 0x24160054,
	[SYSMMU_S0_CSIS_S2] = 0x27220054,
	[SYSMMU_S0_ICPU_S2] = 0x248D0054,
	[SYSMMU_S0_MCSC_S2] = 0x25890054,
	[SYSMMU_S0_MLSC_S2] = 0x278A0054,
	[SYSMMU_S0_MTNR_S2] = 0x268E0054,
	[SYSMMU_RGBP_S0_S2] = 0x250A0054,
	[SYSMMU_S0_YUVP_S2] = 0x28890054,
};

/* SBWC Lossy Quality Factor */
enum pablo_sbwc_dbg_type {
	SBWC_DBG_NONE = 0,
	SBWC_DBG_S_LQF,
	SBWC_DBG_RESET,
	SBWC_DBG_TYPE_NUM,
};

struct pablo_sbwc_dbg_info {
	bool en[SBWC_DBG_TYPE_NUM];
	u32 scenario;
	u32 layer;
	u32 color;
	u32 lqf_value;
	ulong dma_id;
};

static struct pablo_sbwc_dbg_info sbwc_dbg_info = {
	.en = { false, },
	.scenario = 0,
	.layer = 0,
	.color = 0,
	.lqf_value = 0,
};

static int _parse_dbg_s_lqf(char **argv, int argc)
{
	int ret;
	u32 scenario, layer, color, lqf_value;

	if (argc != 4) {
		err("[DBG_SBWC] Invalid arguments! %d", argc);
		return -EINVAL;
	}

	ret = kstrtouint(argv[0], 0, &scenario);
	if (ret) {
		err("[DBG_SBWC] Invalid scenario %d ret %d", scenario, ret);
		return -EINVAL;
	}

	ret = kstrtouint(argv[1], 0, &layer);
	if (ret) {
		err("[DBG_SBWC] Invalid layer %d ret %d", layer, ret);
		return -EINVAL;
	}

	ret = kstrtouint(argv[2], 0, &color);
	if (ret) {
		err("[DBG_MLSC] Invalid color %d ret %d", color, ret);
		return -EINVAL;
	}

	ret = kstrtouint(argv[3], 0, &lqf_value);
	if (ret) {
		err("[DBG_MLSC] Invalid lqf_value %d ret %d", lqf_value, ret);
		return -EINVAL;
	}

	sbwc_dbg_info.scenario = scenario;
	sbwc_dbg_info.layer = layer;
	sbwc_dbg_info.color = color;
	sbwc_dbg_info.lqf_value = lqf_value;

	info("[DBG_SBWC] SCENARIO:[%d], Layer : [%d], Color : [%d], LQF_VALUE : [%d]\n",
	sbwc_dbg_info.scenario, sbwc_dbg_info.layer, sbwc_dbg_info.color, sbwc_dbg_info.lqf_value);

	return 0;
}

typedef int (*dbg_parser)(char **argv, int argc);
struct dbg_parser_info {
	char name[NAME_MAX];
	char man[NAME_MAX];
	dbg_parser parser;
};

static struct dbg_parser_info dbg_parsers[SBWC_DBG_TYPE_NUM] = {
	[SBWC_DBG_S_LQF] = {
		"S_LQF",
		"<scenario> <layer> <color> <lqf_value> ",
		_parse_dbg_s_lqf,
	},
	[SBWC_DBG_RESET] = {
		"RESET",
		"",
		NULL,
	},
};

static struct is_sbwc_layer_num lossy_quality_factor_table[IS_SBWC_SN_END] = {
	/* Default Scenario : Non FR Mode */
	[IS_SBWC_SN_DEFAULT].layer_0 = {0, 0, 0},
	[IS_SBWC_SN_DEFAULT].layer_1 = {0, 0, 0},
	[IS_SBWC_SN_DEFAULT].layer_2 = {0, 0, 0},
	/* FHD Scenario */
	[IS_SBWC_SN_FHD].layer_0 = {6, 6, 6},
	[IS_SBWC_SN_FHD].layer_1 = {1, 3, 3},
	[IS_SBWC_SN_FHD].layer_2 = {1, 3, 3},
	/* UHD Scenario */
	[IS_SBWC_SN_UHD].layer_0 = {6, 6, 6},
	[IS_SBWC_SN_UHD].layer_1 = {1, 3, 3},
	[IS_SBWC_SN_UHD].layer_2 = {1, 3, 3},
	/* 8K Scenario */
	[IS_SBWC_SN_8K].layer_0 = {9, 9, 9},
	[IS_SBWC_SN_8K].layer_1 = {9, 3, 3},
	[IS_SBWC_SN_8K].layer_2 = {9, 3, 3},
	/* Preivew Scenario */
	[IS_SBWC_SN_PREVIEW].layer_0 = {6, 6, 6},
	[IS_SBWC_SN_PREVIEW].layer_1 = {1, 3, 3},
	[IS_SBWC_SN_PREVIEW].layer_2 = {1, 3, 3},
};

void pablo_reset_sbwc_lqf(void)
{
	int tmp0[3], tmp1[3], tmp2[3];

	/* Default Scenario : Non FR Mode */
	tmp0[0] = 0; tmp0[1] = 0; tmp0[2] = 0;
	tmp1[0] = 0; tmp1[1] = 0; tmp1[2] = 0;
	tmp2[0] = 0; tmp2[1] = 0; tmp2[2] = 0;
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_DEFAULT].layer_0, tmp0, sizeof(tmp0));
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_DEFAULT].layer_1, tmp1, sizeof(tmp1));
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_DEFAULT].layer_2, tmp2, sizeof(tmp2));

	/* FHD Scenario */
	tmp0[0] = 6; tmp0[1] = 6; tmp0[2] = 6;
	tmp1[0] = 1; tmp1[1] = 3; tmp1[2] = 3;
	tmp2[0] = 1; tmp2[1] = 3; tmp2[2] = 3;
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_FHD].layer_0, tmp0, sizeof(tmp0));
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_FHD].layer_1, tmp1, sizeof(tmp1));
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_FHD].layer_2, tmp2, sizeof(tmp2));

	/* UHD Scenario */
	tmp0[0] = 6; tmp0[1] = 6; tmp0[2] = 6;
	tmp1[0] = 1; tmp1[1] = 3; tmp1[2] = 3;
	tmp2[0] = 1; tmp2[1] = 3; tmp2[2] = 3;
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_UHD].layer_0, tmp0, sizeof(tmp0));
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_UHD].layer_1, tmp1, sizeof(tmp1));
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_UHD].layer_2, tmp2, sizeof(tmp2));

	/* 8K Scenario */
	tmp0[0] = 9; tmp0[1] = 9; tmp0[2] = 9;
	tmp1[0] = 9; tmp1[1] = 3; tmp1[2] = 3;
	tmp2[0] = 9; tmp2[1] = 3; tmp2[2] = 3;
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_8K].layer_0, tmp0, sizeof(tmp0));
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_8K].layer_1, tmp1, sizeof(tmp1));
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_8K].layer_2, tmp2, sizeof(tmp2));

	/* Preview Scenario */
	tmp0[0] = 6; tmp0[1] = 6; tmp0[2] = 6;
	tmp1[0] = 1; tmp1[1] = 3; tmp1[2] = 3;
	tmp2[0] = 1; tmp2[1] = 3; tmp2[2] = 3;
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_PREVIEW].layer_0, tmp0, sizeof(tmp0));
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_PREVIEW].layer_1, tmp1, sizeof(tmp1));
	memcpy(lossy_quality_factor_table[IS_SBWC_SN_PREVIEW].layer_2, tmp2, sizeof(tmp2));
}

const u32 *pablo_hw_get_sbwc_lqf(enum is_sbwc_sn sbwc_sn, int layer)
{
	/* Return Lossy Quality Factor value by referring a above table */
	static const u32 default_val[3] = {0, 0, 0};

	switch (layer) {
	case 0:
		return lossy_quality_factor_table[sbwc_sn].layer_0;
	case 1:
		return lossy_quality_factor_table[sbwc_sn].layer_1;
	case 2:
		return lossy_quality_factor_table[sbwc_sn].layer_2;
	default:
		return default_val;
	}

}

void pablo_handle_sbwc_debug(void)
{
	if (sbwc_dbg_info.en[SBWC_DBG_RESET]) {
		pablo_reset_sbwc_lqf();
		sbwc_dbg_info.en[SBWC_DBG_RESET] = false;
	}

	if (sbwc_dbg_info.en[SBWC_DBG_S_LQF]) {
		pablo_set_sbwc_lqf(sbwc_dbg_info.scenario, sbwc_dbg_info.layer, sbwc_dbg_info.color,
		sbwc_dbg_info.lqf_value);
		sbwc_dbg_info.en[SBWC_DBG_S_LQF] = false;
	}
}

void pablo_set_sbwc_lqf(u32 scenario, u32 layer, u32 color, u32 lqf_value)
{
	switch (layer) {
	case 0:
		lossy_quality_factor_table[scenario].layer_0[color] = lqf_value;
		break;
	case 1:
		lossy_quality_factor_table[scenario].layer_1[color] = lqf_value;
		break;
	case 2:
		lossy_quality_factor_table[scenario].layer_2[color] = lqf_value;
		break;
	default:
		err("[DBG_SBWC] Invalid Layer Value!");
	}
}

enum is_sbwc_sn pablo_get_sbwc_sn(int mode, int resol)
{
	if (mode == IS_DVFS_MODE_PHOTO) {
		return IS_SBWC_SN_PREVIEW;
	} else if (mode == IS_DVFS_MODE_VIDEO) {
		switch (resol) {
		case IS_DVFS_RESOL_FHD:
			return IS_SBWC_SN_FHD;
		case IS_DVFS_RESOL_UHD:
			return IS_SBWC_SN_UHD;
		case IS_DVFS_RESOL_8K:
			return IS_SBWC_SN_8K;
		default:
			return IS_SBWC_SN_DEFAULT;
		}
	} else {
		return IS_SBWC_SN_DEFAULT;
	}
}

static int sbwc_lqf_set(const char *val)
{
	int ret = 0, argc = 0;
	char **argv;
	u32 dbg_type, en, arg_i = 0;

	argv = argv_split(GFP_KERNEL, val, &argc);
	if (!argv) {
		err("[DBG_SBWC] No argument!");
		return -EINVAL;
	} else if (argc < 2) {
		err("[DBG_SBWC] Too short argument!");
		goto func_exit;
	}

	ret = kstrtouint(argv[arg_i++], 0, &dbg_type);
	if (ret || !dbg_type || dbg_type >= SBWC_DBG_TYPE_NUM) {
		err("[DBG_SBWC] Invalid dbg_type %u ret %d", dbg_type, ret);
		goto func_exit;
	}

	ret = kstrtouint(argv[arg_i++], 0, &en);
	if (ret) {
		err("[DBG_SBWC] Invalid en %u ret %d", en, ret);
		goto func_exit;
	}

	sbwc_dbg_info.en[dbg_type] = en;

	argc = (argc > arg_i) ? (argc - arg_i) : 0;

	if (argc && dbg_parsers[dbg_type].parser &&
		dbg_parsers[dbg_type].parser(&argv[arg_i], argc)) {
		err("[DBG_SBWC] Failed to %s", dbg_parsers[dbg_type].name);
		goto func_exit;
	}

func_exit:
	argv_free(argv);
	return ret;
}
static int sbwc_lqf_get(char *buffer, const size_t buf_size)
{
	const u32 *default_l0, *default_l1, *default_l2;
	const u32 *fhd_l0, *fhd_l1, *fhd_l2;
	const u32 *uhd_l0, *uhd_l1, *uhd_l2;
	const u32 *_8k_l0, *_8k_l1, *_8k_l2;
	const u32 *preview_l0, *preview_l1, *preview_l2;

	default_l0 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_DEFAULT, 0);
	default_l1 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_DEFAULT, 1);
	default_l2 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_DEFAULT, 2);

	fhd_l0 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_FHD, 0);
	fhd_l1 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_FHD, 1);
	fhd_l2 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_FHD, 2);

	uhd_l0 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_UHD, 0);
	uhd_l1 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_UHD, 1);
	uhd_l2 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_UHD, 2);

	_8k_l0 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_8K, 0);
	_8k_l1 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_8K, 1);
	_8k_l2 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_8K, 2);

	preview_l0 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_PREVIEW, 0);
	preview_l1 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_PREVIEW, 1);
	preview_l2 = pablo_hw_get_sbwc_lqf(IS_SBWC_SN_PREVIEW, 2);

	const char *get_msg = "= SBWC DEBUG Configuration =====================\n"
			      "  Current Lossy Quality Factor Value:\n"
			      "    0. Default Scenario\n"
			      "      L0) Y : %d, U : %d, V : %d\n"
			      "      L1) Y : %d, U : %d, V : %d\n"
			      "      L2) Y : %d, U : %d, V : %d\n"
			      "    1. FHD Scenario\n"
			      "      L0) Y : %d, U : %d, V : %d\n"
			      "      L1) Y : %d, U : %d, V : %d\n"
			      "      L2) Y : %d, U : %d, V : %d\n"
			      "    2. UHD Scenario\n"
			      "      L0) Y : %d, U : %d, V : %d\n"
			      "      L1) Y : %d, U : %d, V : %d\n"
			      "      L2) Y : %d, U : %d, V : %d\n"
			      "    3. 8K Scenario\n"
			      "      L0) Y : %d, U : %d, V : %d\n"
			      "      L1) Y : %d, U : %d, V : %d\n"
			      "      L2) Y : %d, U : %d, V : %d\n"
			      "    4. Preview Scenario\n"
			      "      L0) Y : %d, U : %d, V : %d\n"
			      "      L1) Y : %d, U : %d, V : %d\n"
			      "      L2) Y : %d, U : %d, V : %d\n"
			      "================================================\n";

	return scnprintf(buffer, buf_size, get_msg,
	default_l0[0], default_l0[1], default_l0[2], default_l1[0], default_l1[1], default_l1[2],
	default_l2[0], default_l2[1], default_l2[2],
	fhd_l0[0], fhd_l0[1], fhd_l0[2], fhd_l1[0], fhd_l1[1], fhd_l1[2],
	fhd_l2[0], fhd_l2[1], fhd_l2[2],
	uhd_l0[0], uhd_l0[1], uhd_l0[2], uhd_l1[0], uhd_l1[1], uhd_l1[2],
	uhd_l2[0], uhd_l2[1], uhd_l2[2],
	_8k_l0[0], _8k_l0[1], _8k_l0[2], _8k_l1[0], _8k_l1[1], _8k_l1[2],
	_8k_l2[0], _8k_l2[1], _8k_l2[2],
	preview_l0[0], preview_l0[1], preview_l0[2], preview_l1[0], preview_l1[1], preview_l1[2],
	preview_l2[0], preview_l2[1], preview_l2[2]
	);
}
static int sbwc_lqf_usage(char *buffer, const size_t buf_size)
{
	int ret;
	u32 dbg_type;

	ret = scnprintf(buffer, buf_size, "[value] string value, SBWC debug features\n");
	for (dbg_type = 1; dbg_type < SBWC_DBG_TYPE_NUM; dbg_type++) {
		ret += scnprintf(buffer + ret, buf_size - ret,
			"  - %5s[%3s]: echo %d <en> %s> debug_sbwc\n", dbg_parsers[dbg_type].name,
			GET_EN_STR(sbwc_dbg_info.en[dbg_type]), dbg_type, dbg_parsers[dbg_type].man);
		if (dbg_type == 1) {
			ret += scnprintf(buffer + ret, buf_size - ret, "=================\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "- Scenario -\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "0 : Default\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "1 : FHD\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "2 : UHD\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "3 : 8K\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "4 : Preview\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "=================\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "- Layer -\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "0 : L0\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "1 : L1\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "2 : L2\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "=================\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "- Color -\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "0 : Y\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "1 : U\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "2 : V\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "=================\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "- LQF Value -\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "0 ~ 9\n");
			ret += scnprintf(buffer + ret, buf_size - ret, "=================\n\n");
		}
	}

	return ret;
}

static struct pablo_debug_param debug_sbwc = {
	.type = IS_DEBUG_PARAM_TYPE_STR,
	.ops.set = sbwc_lqf_set,
	.ops.get = sbwc_lqf_get,
	.ops.usage = sbwc_lqf_usage,
};

module_param_cb(debug_sbwc, &pablo_debug_param_ops, &debug_sbwc, 0644);

const int *is_hw_get_ioresource_to_hw_id(void)
{
	return ioresource_to_hw_id;
}

static inline void __is_isr_host(void *data, int handler_id)
{
	struct is_interface_hwip *itf_hw = NULL;
	struct hwip_intr_handler *intr_hw = NULL;

	itf_hw = (struct is_interface_hwip *)data;
	intr_hw = &itf_hw->handler[handler_id];

	if (intr_hw->valid)
		intr_hw->handler(intr_hw->id, (void *)itf_hw->hw_ip);
	else
		err_itfc("[ID:%d](1) empty handler!!", itf_hw->id);
}

/*
 * Interrupt handler definitions
 */
/* BYRP */
static irqreturn_t __is_isr1_byrp0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_byrp0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr1_byrp1(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_byrp1(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr1_byrp2(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_byrp2(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr1_byrp3(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_byrp3(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

/* RGBP */
static irqreturn_t __is_isr1_rgbp0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_rgbp0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr1_rgbp1(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_rgbp1(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr1_rgbp2(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_rgbp2(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr1_rgbp3(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_rgbp3(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

/* YUVSC */
static irqreturn_t __is_isr1_yuvsc0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_yuvsc0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr1_yuvsc1(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_yuvsc1(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr1_yuvsc2(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_yuvsc2(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr1_yuvsc3(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_yuvsc3(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

/* MLSC */
static irqreturn_t __is_isr1_mlsc0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_mlsc0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr1_mlsc1(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_mlsc1(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr1_mlsc2(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_mlsc2(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr1_mlsc3(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_mlsc3(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

/* MTNR */
static irqreturn_t __is_isr1_mtnr0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_mtnr0(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr1_mtnr1(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_mtnr1(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

/* MSNR */
static irqreturn_t __is_isr1_msnr(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_msnr(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

/* YUVP */
static irqreturn_t __is_isr1_yuvp(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_yuvp(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

/* MCSC */
static irqreturn_t __is_isr1_mcsc(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP1);
	return IRQ_HANDLED;
}

static irqreturn_t __is_isr2_mcsc(int irq, void *data)
{
	__is_isr_host(data, INTR_HWIP2);
	return IRQ_HANDLED;
}

/*
 * HW group related functions
 */
void is_hw_get_subdev_info(u32 slot, u32 *id, const char **name, const struct is_subdev_ops **sops)
{
	*id = subdev_id[slot];
	*name = subdev_id_name[slot];
	*sops = subdev_ops[slot] ? subdev_ops[slot]() : NULL;
}

int is_hw_group_open(void *group_data)
{
	int ret = 0;
	u32 group_id;
	struct is_subdev *leader;
	struct is_group *group;
	struct is_device_ischain *device;

	if (PABLO_WARN(!group_data))
		return -EINVAL;

	group = group_data;
	leader = &group->leader;
	device = group->device;
	group_id = group->id;

	switch (group_id) {
	case GROUP_ID_SS0:
	case GROUP_ID_SS1:
	case GROUP_ID_SS2:
	case GROUP_ID_SS3:
	case GROUP_ID_SS4:
	case GROUP_ID_SS5:
		leader->constraints_width = GROUP_SENSOR_MAX_WIDTH;
		leader->constraints_height = GROUP_SENSOR_MAX_HEIGHT;
		break;
	case GROUP_ID_PAF0:
	case GROUP_ID_PAF1:
	case GROUP_ID_PAF2:
	case GROUP_ID_PAF3:
		leader->constraints_width = GROUP_PDP_MAX_WIDTH;
		leader->constraints_height = GROUP_PDP_MAX_HEIGHT;
		break;
	case GROUP_ID_BYRP0:
	case GROUP_ID_BYRP1:
	case GROUP_ID_BYRP2:
	case GROUP_ID_BYRP3:
	case GROUP_ID_BYRP4:
	case GROUP_ID_RGBP0:
	case GROUP_ID_RGBP1:
	case GROUP_ID_RGBP2:
	case GROUP_ID_RGBP3:
	case GROUP_ID_YUVSC0:
	case GROUP_ID_YUVSC1:
	case GROUP_ID_YUVSC2:
	case GROUP_ID_YUVSC3:
	case GROUP_ID_MLSC0:
	case GROUP_ID_MLSC1:
	case GROUP_ID_MLSC2:
	case GROUP_ID_MLSC3:
		leader->constraints_width = GROUP_BYRP_MAX_WIDTH;
		leader->constraints_height = GROUP_BYRP_MAX_HEIGHT;
		break;
	case GROUP_ID_MTNR:
	case GROUP_ID_MSNR:
	case GROUP_ID_YUVP:
	case GROUP_ID_MCS0:
		leader->constraints_width = GROUP_MTNR_MAX_WIDTH;
		leader->constraints_height = GROUP_MTNR_MAX_HEIGHT;
		break;
	default:
		merr("(%s) is invalid", group, group_id_name[group_id]);
		break;
	}

	return ret;
}

int is_get_hw_list(int group_id, int *hw_list)
{
	int i;
	int hw_index = 0;

	/* initialization */
	for (i = 0; i < GROUP_HW_MAX; i++)
		hw_list[i] = -1;

	switch (group_id) {
	case GROUP_ID_PAF0:
		hw_list[hw_index] = DEV_HW_PAF0; hw_index++;
		break;
	case GROUP_ID_PAF1:
		hw_list[hw_index] = DEV_HW_PAF1; hw_index++;
		break;
	case GROUP_ID_PAF2:
		hw_list[hw_index] = DEV_HW_PAF2; hw_index++;
		break;
	case GROUP_ID_PAF3:
		hw_list[hw_index] = DEV_HW_PAF3; hw_index++;
		break;
	case GROUP_ID_BYRP0:
		hw_list[hw_index] = DEV_HW_BYRP0; hw_index++;
		break;
	case GROUP_ID_BYRP1:
		hw_list[hw_index] = DEV_HW_BYRP1; hw_index++;
		break;
	case GROUP_ID_BYRP2:
		hw_list[hw_index] = DEV_HW_BYRP2; hw_index++;
		break;
	case GROUP_ID_BYRP3:
		hw_list[hw_index] = DEV_HW_BYRP3; hw_index++;
		break;
	case GROUP_ID_RGBP0:
		hw_list[hw_index] = DEV_HW_RGBP0; hw_index++;
		break;
	case GROUP_ID_RGBP1:
		hw_list[hw_index] = DEV_HW_RGBP1; hw_index++;
		break;
	case GROUP_ID_RGBP2:
		hw_list[hw_index] = DEV_HW_RGBP2; hw_index++;
		break;
	case GROUP_ID_RGBP3:
		hw_list[hw_index] = DEV_HW_RGBP3; hw_index++;
		break;
	case GROUP_ID_YUVSC0:
		hw_list[hw_index] = DEV_HW_YUVSC0; hw_index++;
		break;
	case GROUP_ID_YUVSC1:
		hw_list[hw_index] = DEV_HW_YUVSC1; hw_index++;
		break;
	case GROUP_ID_YUVSC2:
		hw_list[hw_index] = DEV_HW_YUVSC2; hw_index++;
		break;
	case GROUP_ID_YUVSC3:
		hw_list[hw_index] = DEV_HW_YUVSC3; hw_index++;
		break;
	case GROUP_ID_MLSC0:
		hw_list[hw_index] = DEV_HW_MLSC0; hw_index++;
		break;
	case GROUP_ID_MLSC1:
		hw_list[hw_index] = DEV_HW_MLSC1; hw_index++;
		break;
	case GROUP_ID_MLSC2:
		hw_list[hw_index] = DEV_HW_MLSC2; hw_index++;
		break;
	case GROUP_ID_MLSC3:
		hw_list[hw_index] = DEV_HW_MLSC3; hw_index++;
		break;
	case GROUP_ID_MTNR:
		hw_list[hw_index] = DEV_HW_MTNR0; hw_index++;
		hw_list[hw_index] = DEV_HW_MTNR1; hw_index++;
		break;
	case GROUP_ID_MSNR:
		hw_list[hw_index] = DEV_HW_MSNR; hw_index++;
		break;
	case GROUP_ID_YUVP:
		hw_list[hw_index] = DEV_HW_YPP; hw_index++;
		break;
	case GROUP_ID_MCS0:
		hw_list[hw_index] = DEV_HW_MCSC0; hw_index++;
		break;
	case GROUP_ID_MAX:
		break;
	default:
		err("Invalid group%d(%s)", group_id, group_id_name[group_id]);
		break;
	}

	return hw_index;
}
/*
 * System registers configurations
 */
static inline int __is_hw_get_address(struct platform_device *pdev,
				struct is_interface_hwip *itf_hwip,
				int hw_id, char *hw_name,
				u32 resource_id, enum base_reg_index reg_index,
				bool alloc_memlog)
{
	struct resource *mem_res = NULL;
	struct device *dev = &pdev->dev;
	phys_addr_t paddr = 0;
	u64 vaddr = 0;

	mem_res = platform_get_resource(pdev, IORESOURCE_MEM, resource_id);
	if (!mem_res) {
		dev_err(&pdev->dev, "Failed to get io memory region\n");
		return -EINVAL;
	}

	itf_hwip->hw_ip->regs_start[reg_index] = mem_res->start;
	itf_hwip->hw_ip->regs_end[reg_index] = mem_res->end;
	itf_hwip->hw_ip->regs[reg_index] =
		devm_ioremap(dev, mem_res->start, resource_size(mem_res));
	if (!itf_hwip->hw_ip->regs[reg_index]) {
		dev_err(&pdev->dev, "Failed to remap io region\n");
		return -EINVAL;
	}

	/* RT path IP doesn't support full-range APB access. */
	if ((hw_id >= DEV_HW_BYRP && hw_id <= DEV_HW_BYRP_MAX) ||
		(hw_id >= DEV_HW_RGBP && hw_id <= DEV_HW_RGBP_MAX) ||
		(hw_id >= DEV_HW_YUVSC0 && hw_id <= DEV_HW_YUVSC_MAX) ||
		(hw_id >= DEV_HW_MLSC0 && hw_id <= DEV_HW_MLSC_MAX))
		vaddr = (u64)&itf_hwip->hw_ip->sfr_dump[reg_index];
	else
		paddr = mem_res->start;

	if (alloc_memlog)
		is_debug_memlog_alloc_dump(paddr, vaddr, resource_size(mem_res), hw_name);

	info_itfc("[ID:%2d] %s VA(0x%pK)\n", hw_id, hw_name, itf_hwip->hw_ip->regs[reg_index]);

	return 0;
}

int is_hw_get_address(void *itfc_data, void *pdev_data, int hw_id)
{
	struct platform_device *pdev = NULL;
	struct is_interface_hwip *itf_hwip = NULL;

	if (PABLO_WARN(!itfc_data))
		return -EINVAL;
	if (PABLO_WARN(!pdev_data))
		return -EINVAL;

	itf_hwip = (struct is_interface_hwip *)itfc_data;
	pdev = (struct platform_device *)pdev_data;

	itf_hwip->hw_ip->dump_for_each_reg = NULL;
	itf_hwip->hw_ip->dump_reg_list_size = 0;

	switch (hw_id) {
	case DEV_HW_BYRP0:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "BYRP0", IORESOURCE_BYRP0, REG_SETA, true);
		break;
	case DEV_HW_BYRP1:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "BYRP1", IORESOURCE_BYRP1, REG_SETA, true);
		break;
	case DEV_HW_BYRP2:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "BYRP2", IORESOURCE_BYRP2, REG_SETA, true);
		break;
	case DEV_HW_BYRP3:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "BYRP3", IORESOURCE_BYRP3, REG_SETA, true);
		break;
	case DEV_HW_RGBP0:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "RGBP0", IORESOURCE_RGBP0, REG_SETA, true);
		break;
	case DEV_HW_RGBP1:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "RGBP1", IORESOURCE_RGBP1, REG_SETA, true);
		break;
	case DEV_HW_RGBP2:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "RGBP2", IORESOURCE_RGBP2, REG_SETA, true);
		break;
	case DEV_HW_RGBP3:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "RGBP3", IORESOURCE_RGBP3, REG_SETA, true);
		break;
	case DEV_HW_YUVSC0:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "YUVSC0", IORESOURCE_YUVSC0, REG_SETA, true);
		break;
	case DEV_HW_YUVSC1:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "YUVSC1", IORESOURCE_YUVSC1, REG_SETA, true);
		break;
	case DEV_HW_YUVSC2:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "YUVSC2", IORESOURCE_YUVSC2, REG_SETA, true);
		break;
	case DEV_HW_YUVSC3:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "YUVSC3", IORESOURCE_YUVSC3, REG_SETA, true);
		break;
	case DEV_HW_MLSC0:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "MLSC0", IORESOURCE_MLSC0, REG_SETA, true);
		break;
	case DEV_HW_MLSC1:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "MLSC1", IORESOURCE_MLSC1, REG_SETA, true);
		break;
	case DEV_HW_MLSC2:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "MLSC2", IORESOURCE_MLSC2, REG_SETA, true);
		break;
	case DEV_HW_MLSC3:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "MLSC3", IORESOURCE_MLSC3, REG_SETA, true);
		break;
	case DEV_HW_MTNR0:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "MTNR0", IORESOURCE_MTNR0, REG_SETA, true);
		break;
	case DEV_HW_MTNR1:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "MTNR1", IORESOURCE_MTNR1, REG_SETA, true);
		break;
	case DEV_HW_MSNR:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "MSNR", IORESOURCE_MSNR, REG_SETA, true);
		break;
	case DEV_HW_YPP:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "YUVP", IORESOURCE_YUVP, REG_SETA, true);
		break;
	case DEV_HW_MCSC0:
		__is_hw_get_address(
			pdev, itf_hwip, hw_id, "MCSC", IORESOURCE_MCSC, REG_SETA, true);
		break;
	default:
		probe_err("hw_id(%d) is invalid", hw_id);
		return -EINVAL;
	}

	return 0;
}

int is_hw_get_irq(void *itfc_data, void *pdev_data, int hw_id)
{
	struct is_interface_hwip *itf_hwip = NULL;
	struct platform_device *pdev = NULL;
	int ret = 0;

	if (PABLO_WARN(!itfc_data))
		return -EINVAL;

	itf_hwip = (struct is_interface_hwip *)itfc_data;
	pdev = (struct platform_device *)pdev_data;

	switch (hw_id) {
	case DEV_HW_BYRP0:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 0);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq byrp0-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 1);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq byrp0-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_BYRP1:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 2);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq byrp1-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 3);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq byrp1-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_BYRP2:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 4);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq byrp2-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 5);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq byrp2-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_BYRP3:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 6);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq byrp3-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 7);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq byrp3-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_RGBP0:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 8);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq rgbp0-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 9);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq rgbp0-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_RGBP1:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 10);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq rgbp1-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 11);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq rgbp1-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_RGBP2:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 12);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq rgbp2-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 13);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq rgbp2-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_RGBP3:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 14);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq rgbp3-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 15);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq rgbp3-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_YUVSC0:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 16);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq yuvsc0-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 17);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq yuvsc0-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_YUVSC1:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 18);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq yuvsc1-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 19);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq yuvsc1-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_YUVSC2:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 20);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq yuvsc2-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 21);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq yuvsc2-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_YUVSC3:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 22);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq yuvsc3-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 23);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq yuvsc3-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_MLSC0:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 24);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq mlsc0-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 25);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq mlsc0-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_MLSC1:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 26);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq mlsc1-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 27);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq mlsc1-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_MLSC2:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 28);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq mlsc2-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 29);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq mlsc2-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_MLSC3:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 30);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq mlsc3-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 31);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq mlsc3-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_MTNR0:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 32);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq mtnr0-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 33);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq mtnr0-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_MTNR1:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 34);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq mtnr1-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 35);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq mtnr1-1\n");
			return -EINVAL;
		}
		break;
	case DEV_HW_MSNR:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 36);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq msnr-0");
			return -EINVAL;
		}
		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 37);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq msnr-1");
			return -EINVAL;
		}
		break;
	case DEV_HW_YPP:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 38);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq yuvp-0");
			return -EINVAL;
		}
		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 39);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq yuvp-1");
			return -EINVAL;
		}
		break;
	case DEV_HW_MCSC0:
		itf_hwip->irq[INTR_HWIP1] = platform_get_irq(pdev, 40);
		if (itf_hwip->irq[INTR_HWIP1] < 0) {
			err("Failed to get irq mcsc-0\n");
			return -EINVAL;
		}

		itf_hwip->irq[INTR_HWIP2] = platform_get_irq(pdev, 41);
		if (itf_hwip->irq[INTR_HWIP2] < 0) {
			err("Failed to get irq mcsc-1\n");
			return -EINVAL;
		}
		break;
	default:
		probe_err("hw_id(%d) is invalid", hw_id);
		return -EINVAL;
	}

	return ret;
}

static inline int __is_hw_request_irq(struct is_interface_hwip *itf_hwip,
	const char *name, int isr_num,
	unsigned int added_irq_flags,
	irqreturn_t (*func)(int, void *))
{
	size_t name_len = 0;
	int ret = 0;

	name_len = sizeof(itf_hwip->irq_name[isr_num]);
	snprintf(itf_hwip->irq_name[isr_num], name_len, "%s-%d", name, isr_num);

	ret = pablo_request_irq(itf_hwip->irq[isr_num], func,
		itf_hwip->irq_name[isr_num],
		added_irq_flags,
		itf_hwip);
	if (ret) {
		err_itfc("[HW:%s] request_irq [%d] fail", name, isr_num);
		return -EINVAL;
	}

	itf_hwip->handler[isr_num].id = isr_num;
	itf_hwip->handler[isr_num].valid = true;

	return ret;
}

int is_hw_request_irq(void *itfc_data, int hw_id)
{
	struct is_interface_hwip *itf_hwip = NULL;
	int ret = 0;

	if (PABLO_WARN(!itfc_data))
		return -EINVAL;

	itf_hwip = (struct is_interface_hwip *)itfc_data;

	switch (hw_id) {
	case DEV_HW_BYRP0:
		ret = __is_hw_request_irq(itf_hwip, "byrp0", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_byrp0);
		ret = __is_hw_request_irq(itf_hwip, "byrp0", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_byrp0);
		break;
	case DEV_HW_BYRP1:
		ret = __is_hw_request_irq(itf_hwip, "byrp1", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_byrp1);
		ret = __is_hw_request_irq(itf_hwip, "byrp1", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_byrp1);
		break;
	case DEV_HW_BYRP2:
		ret = __is_hw_request_irq(itf_hwip, "byrp2", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_byrp2);
		ret = __is_hw_request_irq(itf_hwip, "byrp2", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_byrp2);
		break;
	case DEV_HW_BYRP3:
		ret = __is_hw_request_irq(itf_hwip, "byrp3", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_byrp3);
		ret = __is_hw_request_irq(itf_hwip, "byrp3", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_byrp3);
		break;
	case DEV_HW_RGBP0:
		ret = __is_hw_request_irq(itf_hwip, "rgbp0", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_rgbp0);
		ret = __is_hw_request_irq(itf_hwip, "rgbp0", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_rgbp0);
		break;
	case DEV_HW_RGBP1:
		ret = __is_hw_request_irq(itf_hwip, "rgbp1", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_rgbp1);
		ret = __is_hw_request_irq(itf_hwip, "rgbp1", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_rgbp1);
		break;
	case DEV_HW_RGBP2:
		ret = __is_hw_request_irq(itf_hwip, "rgbp2", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_rgbp2);
		ret = __is_hw_request_irq(itf_hwip, "rgbp2", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_rgbp2);
		break;
	case DEV_HW_RGBP3:
		ret = __is_hw_request_irq(itf_hwip, "rgbp3", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_rgbp3);
		ret = __is_hw_request_irq(itf_hwip, "rgbp3", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_rgbp3);
		break;
	case DEV_HW_YUVSC0:
		ret = __is_hw_request_irq(itf_hwip, "yuvsc0", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_yuvsc0);
		ret = __is_hw_request_irq(itf_hwip, "yuvsc0", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_yuvsc0);
		break;
	case DEV_HW_YUVSC1:
		ret = __is_hw_request_irq(itf_hwip, "yuvsc1", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_yuvsc1);
		ret = __is_hw_request_irq(itf_hwip, "yuvsc1", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_yuvsc1);
		break;
	case DEV_HW_YUVSC2:
		ret = __is_hw_request_irq(itf_hwip, "yuvsc2", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_yuvsc2);
		ret = __is_hw_request_irq(itf_hwip, "yuvsc2", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_yuvsc2);
		break;
	case DEV_HW_YUVSC3:
		ret = __is_hw_request_irq(itf_hwip, "yuvsc3", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_yuvsc3);
		ret = __is_hw_request_irq(itf_hwip, "yuvsc3", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_yuvsc3);
		break;
	case DEV_HW_MLSC0:
		ret = __is_hw_request_irq(itf_hwip, "mlsc0", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_mlsc0);
		ret = __is_hw_request_irq(itf_hwip, "mlsc0", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_mlsc0);
		break;
	case DEV_HW_MLSC1:
		ret = __is_hw_request_irq(itf_hwip, "mlsc1", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_mlsc1);
		ret = __is_hw_request_irq(itf_hwip, "mlsc1", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_mlsc1);
		break;
	case DEV_HW_MLSC2:
		ret = __is_hw_request_irq(itf_hwip, "mlsc2", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_mlsc2);
		ret = __is_hw_request_irq(itf_hwip, "mlsc2", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_mlsc2);
		break;
	case DEV_HW_MLSC3:
		ret = __is_hw_request_irq(itf_hwip, "mlsc3", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_mlsc3);
		ret = __is_hw_request_irq(itf_hwip, "mlsc3", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_mlsc3);
		break;
	case DEV_HW_MTNR0:
		ret = __is_hw_request_irq(itf_hwip, "mtnr0", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_mtnr0);
		ret = __is_hw_request_irq(itf_hwip, "mtnr0", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_mtnr0);
		break;
	case DEV_HW_MTNR1:
		ret = __is_hw_request_irq(itf_hwip, "mtnr1", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_mtnr1);
		ret = __is_hw_request_irq(itf_hwip, "mtnr1", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_mtnr1);
		break;
	case DEV_HW_MSNR:
		ret = __is_hw_request_irq(itf_hwip, "msnr", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_msnr);
		ret = __is_hw_request_irq(itf_hwip, "msnr", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_msnr);
		break;
	case DEV_HW_YPP:
		ret = __is_hw_request_irq(itf_hwip, "yuvp", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_yuvp);
		ret = __is_hw_request_irq(itf_hwip, "yuvp", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_yuvp);
		break;
	case DEV_HW_MCSC0:
		ret = __is_hw_request_irq(itf_hwip, "mcsc", INTR_HWIP1,
				IRQF_TRIGGER_NONE, __is_isr1_mcsc);
		ret = __is_hw_request_irq(itf_hwip, "mcsc", INTR_HWIP2,
				IRQF_TRIGGER_NONE, __is_isr2_mcsc);
		break;
	default:
		probe_err("hw_id(%d) is invalid", hw_id);
		return -EINVAL;
	}

	return ret;
}

void is_hw_camif_init(void)
{
	const u32 ibuf_mux_base = 0x27154000;
	const u32 mux_val = 0x3F; /* reset value */
	void __iomem *addr;
	u32 i, offset;

	addr = ioremap(ibuf_mux_base, sizeof(u32) * MAX_NUM_CSIS_OTF_CH);

	for (i = 0, offset = 0; i < MAX_NUM_CSIS_OTF_CH; i++, offset += 4)
		writel(mux_val, addr + offset);

	iounmap(addr);
}

#if (IS_ENABLED(CONFIG_ARCH_VELOCE_HYCON))
void is_hw_s2mpu_cfg(void)
{
	void __iomem *reg;
	int idx;

	pr_info("[DBG] S2MPU disable\n");

	for (idx = 0; idx < SYSMMU_DMAX_S2; idx++) {
		if (!s2mpu_address_table[idx])
			continue;

		reg = ioremap(s2mpu_address_table[idx], 0x4);
		writel(0xFF, reg);
		iounmap(reg);
	}

}
PST_EXPORT_SYMBOL(is_hw_s2mpu_cfg);
#endif

int is_hw_camif_cfg(void *sensor_data)
{
	return 0;
}

static void is_hw_sysreg_set(void)
{
	void __iomem *reg;

	/* Set sysreg for AxCACHE override off */
	/* YUVP */
	reg = ioremap(0x28840504, SZ_4);
	writel(0x20002, reg);
	iounmap(reg);

	/* MTNR */
	reg = ioremap(0x26820458, SZ_4);
	writel(0x5f, reg);
	iounmap(reg);
}

int is_hw_ischain_enable(struct is_core *core)
{
	int ret;
	struct is_interface_hwip *itf_hwip = NULL;
	struct is_interface_ischain *itfc;
	struct is_hardware *hw;
	int hw_slot;
	u32 idx, i;

	itfc = &core->interface_ischain;
	hw = &core->hardware;

	/* irq affinity should be restored after S2R at gic600 */
	for (idx = 0; idx < IORESOURCE_MAX; idx++) {
		if (ioresource_to_hw_id[idx] >= DEV_HW_END)
			continue;

		hw_slot = CALL_HW_CHAIN_INFO_OPS(hw, get_hw_slot_id, ioresource_to_hw_id[idx]);
		itf_hwip = &(itfc->itf_ip[hw_slot]);

		for (i = 0; i < INTR_HWIP_MAX; i++) {
			if (!itf_hwip->handler[i].valid)
				continue;

			pablo_set_affinity_irq(itf_hwip->irq[i], true);
		}
	}

	votfitf_disable_service();
	ret = pablo_ictrl_hw_open(hw);
	if (ret) {
		err("Failed to open ictrl_hw(%d)", ret);
		return ret;
	}

	if (IS_ENABLED(CONFIG_PABLO_ICTRL) && IS_ENABLED(DMA_MASTER_AXCACHE_DIRECT_SET))
		is_hw_sysreg_set();

	info("%s: complete\n", __func__);

	return ret;
}

int is_hw_ischain_disable(struct is_core *core)
{
	int ret;

	ret = pablo_ictrl_hw_close();
	if (ret) {
		err("Failed to close ictrl_hw(%d)", ret);
		return ret;
	}

	info("%s: complete\n", __func__);

	return ret;
}

#ifdef ENABLE_HWACG_CONTROL
#define NUM_OF_CSIS 6
void is_hw_csi_qchannel_enable_all(bool enable)
{
	phys_addr_t csis_cmn_ctrls[NUM_OF_CSIS] = {
		0x27080004,
		0x27090004,
		0x270A0004,
		0x270B0004,
		0x270C0004,
		0x270D0004,
	};
	phys_addr_t csis_pdp_top = 0x27150000;
	void __iomem *base;
	u32 val;
	int i;

	if (enable) {
		/* CSIS_LINK */
		for (i = 0; i < NUM_OF_CSIS; i++) {
			base = ioremap(csis_cmn_ctrls[i], SZ_4);
			val = readl(base);
			writel(val | (1 << 20), base);
			iounmap(base);
		}
	}

	/* CSIS_PDP_TOP */
	base = ioremap(csis_pdp_top, 0x20);
	csis_pdp_top_qch_cfg(base, enable);
	iounmap(base);
}
#endif

#if IS_ENABLED(CONFIG_EXYNOS_SCI)
static struct is_llc_way_num is_llc_way[IS_LLC_SN_END] = {
	/* Thetis : way 1 means alloc 2M LLC */
	/* default : VOTF 0MB, MTNR 0MB, ICPU 0MB*/
	[IS_LLC_SN_DEFAULT].votf = 0,
	[IS_LLC_SN_DEFAULT].mtnr = 0,
	[IS_LLC_SN_DEFAULT].icpu = 0,
	/* FHD scenario : VOTF 0MB, MTNR 2MB, ICPU 2MB */
	[IS_LLC_SN_FHD].votf = 0,
	[IS_LLC_SN_FHD].mtnr = 1,
	[IS_LLC_SN_FHD].icpu = 1,
	/* UHD scenario : VOTF 0MB, MTNR 2MB, ICPU 2MB */
	[IS_LLC_SN_UHD].votf = 0,
	[IS_LLC_SN_UHD].mtnr = 1,
	[IS_LLC_SN_UHD].icpu = 1,
	/* 8K scenario : VOTF 0MB, MTNR 2MB, ICPU 2MB */
	[IS_LLC_SN_8K].votf = 0,
	[IS_LLC_SN_8K].mtnr = 1,
	[IS_LLC_SN_8K].icpu = 1,
	/* preview scenario : VOTF 0MB, MTNR 2MB, ICPU 2MB */
	[IS_LLC_SN_PREVIEW].votf = 0,
	[IS_LLC_SN_PREVIEW].mtnr = 1,
	[IS_LLC_SN_PREVIEW].icpu = 1,
};

void pablo_cfg_llc_size(int mode, int resol, u32 *votf, u32 *mtnr, u32 *icpu)
{
	if (mode == IS_DVFS_MODE_PHOTO) {
		*votf = is_llc_way[IS_LLC_SN_PREVIEW].votf;
		*mtnr = is_llc_way[IS_LLC_SN_PREVIEW].mtnr;
		*icpu = is_llc_way[IS_LLC_SN_PREVIEW].icpu;
	} else if (mode == IS_DVFS_MODE_VIDEO) {
		switch (resol) {
		case IS_DVFS_RESOL_FHD:
			*votf = is_llc_way[IS_LLC_SN_FHD].votf;
			*mtnr = is_llc_way[IS_LLC_SN_FHD].mtnr;
			*icpu = is_llc_way[IS_LLC_SN_FHD].icpu;
			break;
		case IS_DVFS_RESOL_UHD:
			*votf = is_llc_way[IS_LLC_SN_UHD].votf;
			*mtnr = is_llc_way[IS_LLC_SN_UHD].mtnr;
			*icpu = is_llc_way[IS_LLC_SN_UHD].icpu;
			break;
		case IS_DVFS_RESOL_8K:
			*votf = is_llc_way[IS_LLC_SN_8K].votf;
			*mtnr = is_llc_way[IS_LLC_SN_8K].mtnr;
			*icpu = is_llc_way[IS_LLC_SN_8K].icpu;
			break;
		default:
			*votf = is_llc_way[IS_LLC_SN_DEFAULT].votf;
			*mtnr = is_llc_way[IS_LLC_SN_DEFAULT].mtnr;
			*icpu = is_llc_way[IS_LLC_SN_DEFAULT].icpu;
			break;
		}
	} else {
		*votf = is_llc_way[IS_LLC_SN_DEFAULT].votf;
		*mtnr = is_llc_way[IS_LLC_SN_DEFAULT].mtnr;
		*icpu = is_llc_way[IS_LLC_SN_DEFAULT].icpu;
	}
}
KUNIT_EXPORT_SYMBOL(pablo_cfg_llc_size);
#endif

void is_hw_configure_llc(bool on, void *ischain, ulong *llc_state)
{
#if IS_ENABLED(CONFIG_EXYNOS_SCI)
	struct is_dvfs_scenario_param param;
	u32 votf, mtnr, icpu, size;
	struct is_device_ischain *device = (struct is_device_ischain *)ischain;

	/* way 1 means alloc 2M LLC */
	if (on) {
		is_hw_dvfs_get_scenario_param(device, 0, &param);
		pablo_cfg_llc_size(param.mode, param.resol, &votf, &mtnr, &icpu);

		size = is_get_debug_param(IS_DEBUG_PARAM_LLC);
		if (size) {
			icpu = size / 10000;
			if (icpu > 16)
				icpu = 0;
			votf = (size / 100) % 100;
			if (votf > 16)
				votf = 0;
			mtnr = size % 100;
			if (mtnr > 16)
				mtnr = 0;
		}

		if (votf) {
			llc_qpd_on(LLC_REGION_CAM_CSIS, 1);
			llc_region_alloc(LLC_REGION_CAM_CSIS, 1, votf);
			set_bit(LLC_REGION_CAM_CSIS, llc_state);
		}

		if (mtnr) {
			llc_qpd_on(LLC_REGION_CAM_MCFP, 1);
			llc_region_alloc(LLC_REGION_CAM_MCFP, 1, mtnr);
			set_bit(LLC_REGION_CAM_MCFP, llc_state);
		}

		if (icpu) {
			llc_region_alloc(LLC_REGION_ICPU, 1, icpu);
			set_bit(LLC_REGION_ICPU, llc_state);
		}

		info("[LLC] alloc, VOTF:%dMB, MTNR:%dMB, ICPU:%dMB", votf * 2, mtnr * 2, icpu * 2);
	} else {
		if (test_and_clear_bit(LLC_REGION_CAM_CSIS, llc_state))
			llc_region_alloc(LLC_REGION_CAM_CSIS, 0, 0);
		if (test_and_clear_bit(LLC_REGION_CAM_MCFP, llc_state))
			llc_region_alloc(LLC_REGION_CAM_MCFP, 0, 0);
		if (test_and_clear_bit(LLC_REGION_ICPU, llc_state))
			llc_region_alloc(LLC_REGION_ICPU, 0, 0);

		info("[LLC] release");
	}

	llc_enable(on);
#endif
}
KUNIT_EXPORT_SYMBOL(is_hw_configure_llc);

void is_hw_configure_bts_scen(struct is_resourcemgr *resourcemgr, int scenario_id)
{
	int bts_index = 0;

	switch (scenario_id) {
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_8K24:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_8K24_HF:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_8K30:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_8K30_HF:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_FHD120:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_FHD240:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_UHD120:
	case IS_DVFS_SN_REAR_SINGLE_SSM:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_FHD30:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_FHD30_RECURSIVE:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_FHD30_APV_SBWC_OFF:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_FHD30_DVNR:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_FHD60:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_FHD60_RECURSIVE:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_FHD60_SUPERSTEADY:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_FHD60_APV_SBWC_OFF:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_UHD30:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_UHD30_RECURSIVE:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_UHD30_APV_SBWC_OFF:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_UHD30_DVNR:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_UHD60:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_UHD60_RECURSIVE:
	case IS_DVFS_SN_REAR_SINGLE_VIDEO_UHD60_APV_SBWC_OFF:
	case IS_DVFS_SN_REAR_DUAL_PHOTO:
	case IS_DVFS_SN_REAR_DUAL_CAPTURE:
	case IS_DVFS_SN_REAR_DUAL_VIDEO_FHD30:
	case IS_DVFS_SN_REAR_DUAL_VIDEO_UHD30:
	case IS_DVFS_SN_REAR_DUAL_VIDEO_FHD60:
	case IS_DVFS_SN_REAR_DUAL_VIDEO_UHD60:
	case IS_DVFS_SN_REAR_DUAL_VIDEO_8K:
	case IS_DVFS_SN_PIP_DUAL_PHOTO:
	case IS_DVFS_SN_PIP_DUAL_CAPTURE:
	case IS_DVFS_SN_PIP_DUAL_VIDEO_FHD30:
	case IS_DVFS_SN_PIP_DUAL_VIDEO_UHD30:
	case IS_DVFS_SN_TRIPLE_PHOTO:
	case IS_DVFS_SN_TRIPLE_VIDEO_FHD30:
	case IS_DVFS_SN_TRIPLE_VIDEO_UHD30:
	case IS_DVFS_SN_TRIPLE_VIDEO_FHD60:
	case IS_DVFS_SN_TRIPLE_VIDEO_UHD60:
	case IS_DVFS_SN_TRIPLE_VIDEO_8K:
	case IS_DVFS_SN_TRIPLE_CAPTURE:
	case IS_DVFS_SN_FRONT_SINGLE_VIDEO_FHD30:
	case IS_DVFS_SN_FRONT_SINGLE_VIDEO_FHD30_RECURSIVE:
	case IS_DVFS_SN_FRONT_SINGLE_VIDEO_FHD30_APV_SBWC_OFF:
	case IS_DVFS_SN_FRONT_SINGLE_VIDEO_FHD60:
	case IS_DVFS_SN_FRONT_SINGLE_VIDEO_FHD60_RECURSIVE:
	case IS_DVFS_SN_FRONT_SINGLE_VIDEO_FHD60_APV_SBWC_OFF:
	case IS_DVFS_SN_FRONT_SINGLE_VIDEO_FHD120:
	case IS_DVFS_SN_FRONT_SINGLE_VIDEO_UHD30:
	case IS_DVFS_SN_FRONT_SINGLE_VIDEO_UHD30_RECURSIVE:
	case IS_DVFS_SN_FRONT_SINGLE_VIDEO_UHD60:
	case IS_DVFS_SN_FRONT_SINGLE_VIDEO_UHD60_RECURSIVE:
		bts_index = 1;
		break;
	default:
		bts_index = 0;
		break;
	}

	/* If default scenario & specific scenario selected,
	 * off specific scenario first.
	 */
	if (resourcemgr->cur_bts_scen_idx && bts_index == 0)
		is_bts_scen(resourcemgr, resourcemgr->cur_bts_scen_idx, false);

	if (bts_index && bts_index != resourcemgr->cur_bts_scen_idx)
		is_bts_scen(resourcemgr, bts_index, true);
	resourcemgr->cur_bts_scen_idx = bts_index;
}

int is_hw_get_capture_slot(struct is_frame *frame, dma_addr_t **taddr, u64 **taddr_k, u32 vid)
{
	int ret = 0;
	dma_addr_t *p = NULL;
	u64 *kp = NULL;

	if (taddr)
		*taddr = NULL;
	if (taddr_k)
		*taddr_k = NULL;

	switch (vid) {
	/* PDP */
	case IS_LVN_PDP0_STAT:
	case IS_LVN_PDP1_STAT:
	case IS_LVN_PDP2_STAT:
	case IS_LVN_PDP3_STAT:
		p = frame->dva_pdp_stat;
		break;
	case IS_LVN_PDP0_STAT_HPD:
	case IS_LVN_PDP1_STAT_HPD:
	case IS_LVN_PDP2_STAT_HPD:
	case IS_LVN_PDP3_STAT_HPD:
		p = frame->dva_pdp_stat_hpd;
		break;
	case IS_LVN_PDP0_STAT_VPD:
	case IS_LVN_PDP1_STAT_VPD:
	case IS_LVN_PDP2_STAT_VPD:
	case IS_LVN_PDP3_STAT_VPD:
		p = frame->dva_pdp_stat_vpd;
		break;
	/* BYRP */
	case IS_LVN_BYRP0_BYR:
	case IS_LVN_BYRP1_BYR:
	case IS_LVN_BYRP2_BYR:
	case IS_LVN_BYRP3_BYR:
	case IS_LVN_BYRP4_BYR:
		p = frame->dva_byrp_byr;
		break;
	case IS_LVN_BYRP0_HDR:
	case IS_LVN_BYRP1_HDR:
	case IS_LVN_BYRP2_HDR:
	case IS_LVN_BYRP3_HDR:
	case IS_LVN_BYRP4_HDR:
		p = frame->dva_byrp_hdr;
		break;
	/* RGBP */
	case IS_LVN_RGBP0_DRC:
	case IS_LVN_RGBP1_DRC:
	case IS_LVN_RGBP2_DRC:
	case IS_LVN_RGBP3_DRC:
		p = frame->dva_rgbp_drc;
		break;
	case IS_LVN_RGBP0_HIST:
	case IS_LVN_RGBP1_HIST:
	case IS_LVN_RGBP2_HIST:
	case IS_LVN_RGBP3_HIST:
		p = frame->dva_rgbp_hist;
		break;
	case IS_LVN_RGBP0_SAT:
	case IS_LVN_RGBP1_SAT:
	case IS_LVN_RGBP2_SAT:
	case IS_LVN_RGBP3_SAT:
		p = frame->dva_rgbp_sat;
		break;
	/* YUVP */
	case IS_LVN_YUVP_DRC:
		p = frame->ypdgaTargetAddress;
		break;
	case IS_LVN_YUVP_CLAHE:
		p = frame->ypclaheTargetAddress;
		break;
	case IS_LVN_YUVP_PCCHIST_R:
		p = frame->dva_yuvp_out_pcchist;
		break;
	case IS_LVN_YUVP_PCCHIST_W:
		p = frame->dva_yuvp_cap_pcchist;
		break;
	case IS_LVN_YUVP_SEG:
		p = frame->ixscmapTargetAddress;
		break;
	/* MLSC */
	case IS_LVN_MLSC0_YUV444:
	case IS_LVN_MLSC1_YUV444:
	case IS_LVN_MLSC2_YUV444:
	case IS_LVN_MLSC3_YUV444:
		p = frame->dva_mlsc_yuv444;
		break;
	case IS_LVN_MLSC0_SVHIST:
	case IS_LVN_MLSC1_SVHIST:
	case IS_LVN_MLSC2_SVHIST:
	case IS_LVN_MLSC3_SVHIST:
		p = frame->dva_mlsc_svhist;
		break;
	case IS_LVN_MLSC0_FDPIG:
	case IS_LVN_MLSC1_FDPIG:
	case IS_LVN_MLSC2_FDPIG:
	case IS_LVN_MLSC3_FDPIG:
		p = frame->dva_mlsc_fdpig;
		break;
	case IS_LVN_MLSC0_LMEDS:
	case IS_LVN_MLSC1_LMEDS:
	case IS_LVN_MLSC2_LMEDS:
	case IS_LVN_MLSC3_LMEDS:
		p = frame->dva_mlsc_lmeds;
		break;
	case IS_LVN_MLSC0_CAV:
	case IS_LVN_MLSC1_CAV:
	case IS_LVN_MLSC2_CAV:
	case IS_LVN_MLSC3_CAV:
		p = frame->dva_mlsc_cav;
		break;
	case IS_LVN_MLSC0_GLPG_L0:
	case IS_LVN_MLSC1_GLPG_L0:
	case IS_LVN_MLSC2_GLPG_L0:
	case IS_LVN_MLSC3_GLPG_L0:
		p = frame->dva_mlsc_glpg[0];
		break;
	case IS_LVN_MLSC0_GLPG_L1:
	case IS_LVN_MLSC1_GLPG_L1:
	case IS_LVN_MLSC2_GLPG_L1:
	case IS_LVN_MLSC3_GLPG_L1:
		p = frame->dva_mlsc_glpg[1];
		break;
	case IS_LVN_MLSC0_GLPG_L2:
	case IS_LVN_MLSC1_GLPG_L2:
	case IS_LVN_MLSC2_GLPG_L2:
	case IS_LVN_MLSC3_GLPG_L2:
		p = frame->dva_mlsc_glpg[2];
		break;
	case IS_LVN_MLSC0_GLPG_L3:
	case IS_LVN_MLSC1_GLPG_L3:
	case IS_LVN_MLSC2_GLPG_L3:
	case IS_LVN_MLSC3_GLPG_L3:
		p = frame->dva_mlsc_glpg[3];
		break;
	case IS_LVN_MLSC0_GLPG_G4:
	case IS_LVN_MLSC1_GLPG_G4:
	case IS_LVN_MLSC2_GLPG_G4:
	case IS_LVN_MLSC3_GLPG_G4:
		p = frame->dva_mlsc_glpg[4];
		break;
	/* MCSC */
	case IS_LVN_MCSC_P0:
		p = frame->sc0TargetAddress;
		break;
	case IS_LVN_MCSC_P1:
		p = frame->sc1TargetAddress;
		break;
	case IS_LVN_MCSC_P2:
		p = frame->sc2TargetAddress;
		break;
	case IS_LVN_MCSC_P3:
		p = frame->sc3TargetAddress;
		break;
	case IS_LVN_MCSC_P4:
		p = frame->sc4TargetAddress;
		break;
	case IS_LVN_MCSC_P5:
		p = frame->sc5TargetAddress;
		break;
	case IS_LVN_MCSC_HDR:
		p = frame->hdr10pTargetAddress;
		break;
	/* MTNR */
	case IS_LVN_MTNR_OUTPUT_CUR_L1:
		p = frame->dva_mtnr1_out_cur_l1_yuv;
		break;
	case IS_LVN_MTNR_OUTPUT_CUR_L2:
		p = frame->dva_mtnr1_out_cur_l2_yuv;
		break;
	case IS_LVN_MTNR_OUTPUT_CUR_L3:
		p = frame->dva_mtnr1_out_cur_l3_yuv;
		break;
	case IS_LVN_MTNR_OUTPUT_CUR_L4:
		p = frame->dva_mtnr1_out_cur_l4_yuv;
		break;
	case IS_LVN_MTNR_OUTPUT_PREV_L0:
		p = frame->dva_mtnr0_out_prev_l0_yuv;
		break;
	case IS_LVN_MTNR_OUTPUT_PREV_L1:
		p = frame->dva_mtnr1_out_prev_l1_yuv;
		break;
	case IS_LVN_MTNR_OUTPUT_PREV_L2:
		p = frame->dva_mtnr1_out_prev_l2_yuv;
		break;
	case IS_LVN_MTNR_OUTPUT_PREV_L3:
		p = frame->dva_mtnr1_out_prev_l3_yuv;
		break;
	case IS_LVN_MTNR_OUTPUT_PREV_L4:
		p = frame->dva_mtnr1_out_prev_l4_yuv;
		break;
	case IS_LVN_MTNR_OUTPUT_MV_GEOMATCH:
		p = frame->dva_mtnr0_out_mv_geomatch;
		break;
	case IS_LVN_MTNR_OUTPUT_PREV_L0_WGT:
		p = frame->dva_mtnr0_out_prev_l0_wgt;
		break;
	case IS_LVN_MTNR_OUTPUT_PREV_L1_WGT:
		p = frame->dva_mtnr1_out_prev_l1_wgt;
		break;
	case IS_LVN_MTNR_OUTPUT_SEG_L0:
		p = frame->dva_mtnr0_out_seg_l0;
		break;
	case IS_LVN_MTNR_OUTPUT_SEG_L1:
		p = frame->dva_mtnr1_out_seg_l1;
		break;
	case IS_LVN_MTNR_OUTPUT_SEG_L2:
		p = frame->dva_mtnr1_out_seg_l2;
		break;
	case IS_LVN_MTNR_OUTPUT_SEG_L3:
		p = frame->dva_mtnr1_out_seg_l3;
		break;
	case IS_LVN_MTNR_OUTPUT_SEG_L4:
		p = frame->dva_mtnr1_out_seg_l4;
		break;
	case IS_LVN_MTNR_CAPTURE_PREV_L0:
		p = frame->dva_mtnr0_cap_l0_yuv;
		break;
	case IS_LVN_MTNR_CAPTURE_PREV_L1:
		p = frame->dva_mtnr1_cap_l1_yuv;
		break;
	case IS_LVN_MTNR_CAPTURE_PREV_L2:
		p = frame->dva_mtnr1_cap_l2_yuv;
		break;
	case IS_LVN_MTNR_CAPTURE_PREV_L3:
		p = frame->dva_mtnr1_cap_l3_yuv;
		break;
	case IS_LVN_MTNR_CAPTURE_PREV_L4:
		p = frame->dva_mtnr1_cap_l4_yuv;
		break;
	case IS_LVN_MTNR_CAPTURE_PREV_L0_WGT:
		p = frame->dva_mtnr0_cap_l0_wgt;
		break;
	case IS_LVN_MTNR_CAPTURE_PREV_L1_WGT:
		p = frame->dva_mtnr1_cap_l1_wgt;
		break;
	case IS_LVN_MSNR_CAPTURE_LMEDS:
		p = frame->dva_msnr_cap_lme;
		break;
	case IS_LVN_MSNR_CAPTURE_PREFLT:
		p = frame->dva_msnr_cap_preflt;
		break;
	case IS_LVN_MTNR0_CR:
		kp = frame->kva_mtnr0_rta_info;
		break;
	case IS_LVN_MTNR1_CR:
		kp = frame->kva_mtnr1_rta_info;
		break;
	case IS_LVN_MSNR_CR:
		kp = frame->kva_msnr_rta_info;
		break;
	case IS_LVN_YUVP_CR:
		kp = frame->kva_yuvp_rta_info;
		break;
	case IS_LVN_MCSC_CR:
		kp = frame->kva_mcsc_rta_info;
		break;
	case IS_LVN_MLSC0_CR:
	case IS_LVN_MLSC1_CR:
	case IS_LVN_MLSC2_CR:
	case IS_LVN_MLSC3_CR:
		kp = frame->kva_mlsc_rta_info;
		break;
	/* YUVSC : LVNs for preMLNRFilter */
	case IS_LVN_YUVSC0_DIRTY:
	case IS_LVN_YUVSC1_DIRTY:
	case IS_LVN_YUVSC2_DIRTY:
	case IS_LVN_YUVSC3_DIRTY:
		p = frame->dva_yuvsc_dirty;
		break;
	case IS_LVN_YUVSC0_CMAP:
	case IS_LVN_YUVSC1_CMAP:
	case IS_LVN_YUVSC2_CMAP:
	case IS_LVN_YUVSC3_CMAP:
		p = frame->dva_yuvsc_cmap;
		break;

	default:
		err_hw("Unsupported vid(%d)", vid);
		ret = -EINVAL;
	}

	if (taddr)
		*taddr = p;
	if (taddr_k)
		*taddr_k = kp;

	/* Clear subdev frame's target address before set */
	if (taddr && *taddr)
		memset(*taddr, 0x0, sizeof(typeof(**taddr)) * IS_MAX_PLANES);
	if (taddr_k && *taddr_k)
		memset(*taddr_k, 0x0, sizeof(typeof(**taddr_k)) * IS_MAX_PLANES);

	return ret;
}

void is_hw_fill_target_address(u32 hw_id, struct is_frame *dst, struct is_frame *src,
	bool reset)
{
	/* A previous address should not be cleared for sysmmu debugging. */
	reset = false;

	switch (hw_id) {
	case DEV_HW_PAF0:
	case DEV_HW_PAF1:
	case DEV_HW_PAF2:
	case DEV_HW_PAF3:
		TADDR_COPY(dst, src, dva_pdp_stat, reset);
		TADDR_COPY(dst, src, dva_pdp_stat_hpd, reset);
		TADDR_COPY(dst, src, dva_pdp_stat_vpd, reset);
		TADDR_COPY(dst, src, dbuf_pdp_stat, reset);
		break;
	case DEV_HW_LME0:
		TADDR_COPY(dst, src, lmesTargetAddress, reset);
		TADDR_COPY(dst, src, lmeskTargetAddress, reset);
		TADDR_COPY(dst, src, lmecTargetAddress, reset);
		TADDR_COPY(dst, src, lmesadTargetAddress, reset);
		TADDR_COPY(dst, src, kva_lme_rta_info, reset);
		break;
	case DEV_HW_BYRP0:
	case DEV_HW_BYRP1:
	case DEV_HW_BYRP2:
	case DEV_HW_BYRP3:
	case DEV_HW_BYRP4:
		TADDR_COPY(dst, src, dva_byrp_hdr, reset);
		TADDR_COPY(dst, src, dva_byrp_byr, reset);
		break;
	case DEV_HW_RGBP0:
	case DEV_HW_RGBP1:
	case DEV_HW_RGBP2:
	case DEV_HW_RGBP3:
		TADDR_COPY(dst, src, dva_rgbp_hist, reset);
		TADDR_COPY(dst, src, dva_rgbp_awb, reset);
		TADDR_COPY(dst, src, dva_rgbp_drc, reset);
		TADDR_COPY(dst, src, dva_rgbp_sat, reset);
		break;
	case DEV_HW_YUVSC0:
	case DEV_HW_YUVSC1:
	case DEV_HW_YUVSC2:
	case DEV_HW_YUVSC3:
		TADDR_COPY(dst, src, dva_yuvsc_dirty, reset);
		TADDR_COPY(dst, src, dva_yuvsc_cmap, reset);
		break;
	case DEV_HW_MLSC0:
	case DEV_HW_MLSC1:
	case DEV_HW_MLSC2:
	case DEV_HW_MLSC3:
		TADDR_COPY(dst, src, dva_mlsc_yuv444, reset);
		TADDR_COPY(dst, src, dva_mlsc_glpg[0], reset);
		TADDR_COPY(dst, src, dva_mlsc_glpg[1], reset);
		TADDR_COPY(dst, src, dva_mlsc_glpg[2], reset);
		TADDR_COPY(dst, src, dva_mlsc_glpg[3], reset);
		TADDR_COPY(dst, src, dva_mlsc_glpg[4], reset);
		TADDR_COPY(dst, src, dva_mlsc_svhist, reset);
		TADDR_COPY(dst, src, dva_mlsc_lmeds, reset);
		TADDR_COPY(dst, src, dva_mlsc_fdpig, reset);
		TADDR_COPY(dst, src, dva_mlsc_cav, reset);
		TADDR_COPY(dst, src, kva_mlsc_rta_info, reset);
		break;
	case DEV_HW_YPP:
		TADDR_COPY(dst, src, ixscmapTargetAddress, reset);

		TADDR_COPY(dst, src, ypnrdsTargetAddress, reset);
		TADDR_COPY(dst, src, ypdgaTargetAddress, reset);
		TADDR_COPY(dst, src, ypclaheTargetAddress, reset);
		TADDR_COPY(dst, src, dva_yuvp_out_pcchist, reset);
		TADDR_COPY(dst, src, dva_yuvp_cap_pcchist, reset);
		TADDR_COPY(dst, src, kva_yuvp_rta_info, reset);
		break;
	case DEV_HW_MTNR0:
		TADDR_COPY(dst, src, dva_mtnr0_out_prev_l0_yuv, reset);
		TADDR_COPY(dst, src, dva_mtnr0_out_mv_geomatch, reset);
		TADDR_COPY(dst, src, dva_mtnr0_out_prev_l0_wgt, reset);
		TADDR_COPY(dst, src, dva_mtnr0_out_seg_l0, reset);
		TADDR_COPY(dst, src, dva_mtnr0_cap_l0_yuv, reset);
		TADDR_COPY(dst, src, dva_mtnr0_cap_l0_wgt, reset);
		TADDR_COPY(dst, src, kva_mtnr0_rta_info, reset);
		break;
	case DEV_HW_MTNR1:
		TADDR_COPY(dst, src, dva_mtnr1_out_cur_l1_yuv, reset);
		TADDR_COPY(dst, src, dva_mtnr1_out_cur_l2_yuv, reset);
		TADDR_COPY(dst, src, dva_mtnr1_out_cur_l3_yuv, reset);
		TADDR_COPY(dst, src, dva_mtnr1_out_cur_l4_yuv, reset);
		TADDR_COPY(dst, src, dva_mtnr1_out_prev_l1_yuv, reset);
		TADDR_COPY(dst, src, dva_mtnr1_out_prev_l2_yuv, reset);
		TADDR_COPY(dst, src, dva_mtnr1_out_prev_l3_yuv, reset);
		TADDR_COPY(dst, src, dva_mtnr1_out_prev_l4_yuv, reset);
		TADDR_COPY(dst, src, dva_mtnr1_out_prev_l1_wgt, reset);
		TADDR_COPY(dst, src, dva_mtnr1_out_seg_l1, reset);
		TADDR_COPY(dst, src, dva_mtnr1_out_seg_l2, reset);
		TADDR_COPY(dst, src, dva_mtnr1_out_seg_l3, reset);
		TADDR_COPY(dst, src, dva_mtnr1_out_seg_l4, reset);
		TADDR_COPY(dst, src, dva_mtnr1_cap_l1_yuv, reset);
		TADDR_COPY(dst, src, dva_mtnr1_cap_l2_yuv, reset);
		TADDR_COPY(dst, src, dva_mtnr1_cap_l3_yuv, reset);
		TADDR_COPY(dst, src, dva_mtnr1_cap_l4_yuv, reset);
		TADDR_COPY(dst, src, dva_mtnr1_cap_l1_wgt, reset);
		TADDR_COPY(dst, src, kva_mtnr1_rta_info, reset);
		break;
	case DEV_HW_MSNR:
		TADDR_COPY(dst, src, dva_msnr_cap_lme, reset);
		TADDR_COPY(dst, src, dva_msnr_cap_preflt, reset);
		TADDR_COPY(dst, src, kva_msnr_rta_info, reset);
		break;
	case DEV_HW_DLFE:
		/* DLFE shares the RTA_INFO buffer of MTNR */
		break;
	case DEV_HW_MCSC0:
		TADDR_COPY(dst, src, sc0TargetAddress, reset);
		TADDR_COPY(dst, src, sc1TargetAddress, reset);
		TADDR_COPY(dst, src, sc2TargetAddress, reset);
		TADDR_COPY(dst, src, sc3TargetAddress, reset);
		TADDR_COPY(dst, src, sc4TargetAddress, reset);
		TADDR_COPY(dst, src, sc5TargetAddress, reset);
		TADDR_COPY(dst, src, hdr10pTargetAddress, reset);
		TADDR_COPY(dst, src, kva_mcsc_rta_info, reset);
		break;
	default:
		err("[%d] Invalid hw id(%d)", src->instance, hw_id);
		break;
	}
}

struct is_mem *is_hw_get_iommu_mem(u32 vid)
{
	struct is_core *core = is_get_is_core();
	struct pablo_device_iommu_group *iommu_group;

	switch (vid) {
	case IS_VIDEO_MCSC:
	case IS_LVN_MCSC_P0:
	case IS_LVN_MCSC_P1:
	case IS_LVN_MCSC_P2:
	case IS_LVN_MCSC_P3:
	case IS_LVN_MCSC_P4:
	case IS_LVN_MCSC_P5:
	case IS_LVN_MCSC_HDR:
		iommu_group = pablo_iommu_group_get(0);
		return &iommu_group->mem;
	default:
		return &core->resourcemgr.mem;
	}
}

void is_hw_print_target_dva(struct is_frame *leader_frame, u32 instance)
{
	u32 i, j;

	for (i = 0; i < IS_MAX_PLANES; i++) {
		for (j = 0; j < CSI_VIRTUAL_CH_MAX; j++)
			IS_PRINT_MULTI_TARGET_DVA(dva_ssvc);

		IS_PRINT_TARGET_DVA(lmesTargetAddress);
		IS_PRINT_TARGET_DVA(lmecTargetAddress);
		IS_PRINT_TARGET_DVA(dva_byrp_hdr);
		IS_PRINT_TARGET_DVA(dva_byrp_byr);
		IS_PRINT_TARGET_DVA(sc0TargetAddress);
		IS_PRINT_TARGET_DVA(sc1TargetAddress);
		IS_PRINT_TARGET_DVA(sc2TargetAddress);
		IS_PRINT_TARGET_DVA(sc3TargetAddress);
		IS_PRINT_TARGET_DVA(sc4TargetAddress);
		IS_PRINT_TARGET_DVA(sc5TargetAddress);
		IS_PRINT_TARGET_DVA(hdr10pTargetAddress);
	}
}

int is_hw_get_crta_buf_size(enum pablo_crta_buf_type buf_type, u32 *width, u32 *height, u32 *bpp)
{
	int ret = 0;

	switch (buf_type) {
	case PABLO_CRTA_BUF_PCFI:
		*width = (u32)sizeof(struct pablo_crta_frame_info);
		*height = 1;
		*bpp = 8;
		break;
	case PABLO_CRTA_BUF_PCSI:
		*width = (u32)sizeof(struct pablo_crta_sensor_info);
		*height = 1;
		*bpp = 8;
		break;
	case PABLO_CRTA_BUF_SS_CTRL:
		*width = (u32)sizeof(struct pablo_sensor_control_info);
		*height = 1;
		*bpp = 8;
		break;
	case PABLO_CRTA_BUF_CDAF:
		*width = 211;
		*height = 1;
		*bpp = 32;
		break;
	case PABLO_CRTA_BUF_LAF:
		*width = (u32)sizeof(union itf_laser_af_data);
		*height = 1;
		*bpp = 8;
		break;
	case PABLO_CRTA_BUF_PRE_THUMB:
		*width = 98304;
		*height = 1;
		*bpp = 8;
		break;
	case PABLO_CRTA_BUF_AE_THUMB:
		*width = 65536;
		*height = 1;
		*bpp = 8;
		break;
	case PABLO_CRTA_BUF_AWB_THUMB:
		*width = 65536;
		*height = 1;
		*bpp = 8;
		break;
	case PABLO_CRTA_BUF_RGBY_HIST:
		*width = 5120;
		*height = 1;
		*bpp = 8;
		break;
	case PABLO_CRTA_BUF_CDAF_MW:
		*width = 40672; /* 41 x 31 x 32 */
		*height = 1;
		*bpp = 8;
		break;
	default:
		ret = -EINVAL;
		break;
	}

	return ret;
}

int is_hw_config(struct is_hw_ip *hw_ip, struct pablo_crta_buf_info *buf_info)
{
	int ret = 0;
	u32 fcount, instance, cr_size = 0;
	struct pablo_crta_frame_info *pcfi;
	struct pablo_cr_set *cr_set = NULL;
	void *cfg = NULL;

	instance = atomic_read(&hw_ip->instance);
	fcount = buf_info->fcount;

	/* set results of crta */
	pcfi = (struct pablo_crta_frame_info *)buf_info->kva;
	if (CHK_HW_PDP(hw_ip->id)) {
		cr_set = pcfi->pdp_cr;
		cr_size = pcfi->pdp_cr_size;
	} else if (CHK_HW_BYRP(hw_ip->id)) {
		cr_set = pcfi->byrp_cr;
		cr_size = pcfi->byrp_cr_size;
		cfg = (void *)&pcfi->byrp_cfg;
	} else if (CHK_HW_RGBP(hw_ip->id)) {
		cr_set = pcfi->rgbp_cr;
		cr_size = pcfi->rgbp_cr_size;
		cfg = (void *)&pcfi->rgbp_cfg;
	} else if (CHK_HW_YUVSC(hw_ip->id)) {
		cr_set = pcfi->yuvsc_cr;
		cr_size = pcfi->yuvsc_cr_size;
		cfg = (void *)&pcfi->yuvsc_cfg;
	} else if (CHK_HW_MLSC(hw_ip->id)) {
		cr_set = pcfi->mlsc_cr;
		cr_size = pcfi->mlsc_cr_size;
		cfg = (void *)&pcfi->mlsc_cfg;
	}

	if (cfg) {
		ret = CALL_HWIP_OPS(hw_ip, set_config, 0, instance, fcount, cfg);
		if (ret)
			mserr_hw("set_config error (%d)", instance, hw_ip, ret);
	}

	if (cr_size) {
		ret = CALL_HWIP_OPS(
			hw_ip, set_regs, 0, instance, fcount, (struct cr_set *)cr_set, cr_size);
		if (ret)
			mserr_hw("set_regs error (%d)", instance, hw_ip, ret);
	}

	return ret;
}

static void pablo_hw_update_pcfi_hwip(struct is_hardware *hardware, struct is_group *group,
				      struct is_frame *frame, struct pablo_crta_frame_info *pcfi)
{
	struct is_hw_ip *hw_ip;
	int hw_maxnum, hw_list[GROUP_HW_MAX], hw_index;
	u32 instance = group->instance;

	while (group && (group->device_type == IS_DEVICE_ISCHAIN)) {
		hw_maxnum = is_get_hw_list(group->id, hw_list);

		for (hw_index = hw_maxnum - 1; hw_index >= 0; hw_index--) {
			hw_ip = CALL_HW_CHAIN_INFO_OPS(hardware, get_hw_ip, hw_list[hw_index]);
			if (!hw_ip) {
				merr_hw("invalid id (%d)", instance, hw_list[hw_index]);
				return;
			}

			CALL_HWIP_OPS(hw_ip, query, instance, PABLO_QUERY_GET_PCFI, frame,
				      &pcfi->prfi);
		}
		group = group->child;
	}
}

void is_hw_update_pcfi(struct is_hardware *hardware, struct is_group *group,
			struct is_frame *frame, struct pablo_crta_buf_info *pcfi_buf)
{
	struct pablo_crta_frame_info *pcfi = (struct pablo_crta_frame_info *)pcfi_buf->kva;
	u32 instance;

	if (!pcfi) {
		merr_adt("pcfi kva is null", frame->instance);
		return;
	}

	instance = group->instance;
	/* handle internal shot prfi */
	if (frame->type == SHOT_TYPE_INTERNAL) {
		memcpy(&pcfi->prfi, &__prfi[instance], sizeof(struct pablo_rta_frame_info));

		if (frame->parameter) {
			pablo_hw_update_pcfi_hwip(hardware, group, frame, pcfi);
			memcpy(&__prfi[instance], &pcfi->prfi, sizeof(struct pablo_rta_frame_info));
		}

		return;
	}

	pablo_hw_update_pcfi_hwip(hardware, group, frame, pcfi);

	memcpy(&__prfi[instance], &pcfi->prfi, sizeof(struct pablo_rta_frame_info));

	mdbg_adt(2, "[SENSOR] (%dx%d) -> binning (%dx%d) -> crop (%d,%d,%dx%d)", frame->instance,
		pcfi->prfi.sensor_calibration_size.width, pcfi->prfi.sensor_calibration_size.height,
		pcfi->prfi.sensor_binning.x, pcfi->prfi.sensor_binning.y,
		pcfi->prfi.sensor_crop.offset.x, pcfi->prfi.sensor_crop.offset.y,
		pcfi->prfi.sensor_crop.size.width, pcfi->prfi.sensor_crop.size.height);

	mdbg_adt(2, "[BYRP] (%dx%d) -> crop_in (%d,%d,%dx%d)", frame->instance,
		pcfi->prfi.byrp_input_size.width, pcfi->prfi.byrp_input_size.height,
		pcfi->prfi.byrp_crop_in.offset.x, pcfi->prfi.byrp_crop_in.offset.y,
		pcfi->prfi.byrp_crop_in.size.width, pcfi->prfi.byrp_crop_in.size.height);

	mdbg_adt(2, "[RGBP] (%dx%d) -> crop_dmsc (%d,%d,%dx%d)", frame->instance,
		pcfi->prfi.rgbp_input_size.width, pcfi->prfi.rgbp_input_size.height,
		pcfi->prfi.rgbp_crop_dmsc.offset.x, pcfi->prfi.rgbp_crop_dmsc.offset.y,
		pcfi->prfi.rgbp_crop_dmsc.size.width, pcfi->prfi.rgbp_crop_dmsc.size.height);

	mdbg_adt(2, "[YUVSC] (%dx%d)", frame->instance, pcfi->prfi.yuvsc_output_size.width,
		pcfi->prfi.yuvsc_output_size.height);
}

void is_hw_update_sensor_time_cfg(struct is_group *group, struct is_frame *frame)
{
	struct is_device_sensor *sensor = group->device->sensor;
	struct is_sensor_interface *sensor_itf = is_sensor_get_sensor_interface(sensor);
	struct is_sensor_time_cfg *time_cfg = &sensor->time_cfg;
	u32 vvalid, vblank;
	u32 post_frame_gap;
	int frame_duration;

	sensor_itf->cis_itf_ops.get_sensor_frame_timing(sensor_itf, frame->fcount + 1, &vvalid,
							&vblank);

	frame_duration = vvalid + vblank;
	if (frame_duration > MAX_FRAME_DURATION) {
		frame_duration = MAX_FRAME_DURATION;
		vblank = max(frame_duration - (int)vvalid, 0);
	}

	/* Set post_frame_gap as much as possible */
	if (!vvalid || !vblank || !is_debug_support_crta() || frame->num_buffers > 1)
		post_frame_gap = 0;
	else if (time_cfg->vblank && vblank > time_cfg->vblank)
		post_frame_gap = (time_cfg->vblank / DVFS_LEVEL_RATIO);
	else
		post_frame_gap = (vblank / DVFS_LEVEL_RATIO);

	if (time_cfg->post_frame_gap != post_frame_gap)
		minfo_adt("[%s][F%d] vvalid(%d+%dus) vblank(%uus)\n", frame->instance,
			  group_id_name[group->id], frame->fcount, vvalid, post_frame_gap, vblank);

	time_cfg->vvalid = vvalid;
	time_cfg->vblank = vblank;
	time_cfg->line_ratio = REQ_CINROW_RATIO;
	time_cfg->post_frame_gap = post_frame_gap;
}

static inline struct is_group *__group_get_child(struct is_group *grp, u32 id)
{
	struct is_group *pos;

	for_each_group_child(pos, grp)
		if (pos->id == id)
			return pos;

	return NULL;
}

#if defined(ENABLE_RECURSIVE_NR)
void is_hw_restore_group_state_2nr(struct is_group *group)
{
}

void is_hw_update_group_state_2nr(struct is_group *group, struct is_frame *frame)
{
#ifdef HACK_TO_AVOID_BUILD_ERR
	if (!pos)
		return;

	is_hw_restore_group_state_2nr(group);

	/* In case of recursiveNR, MCFP input type is M2M */
	if (frame->node_group->leader.recursiveNrType == NODE_RECURSIVE_NR_TYPE_2ND)
		clear_bit(IS_GROUP_OTF_INPUT, &pos->state);
#endif
}
#endif

size_t is_hw_get_param_dump(char *buf, size_t buf_size, struct is_param_region *param, u32 instance,
			    u32 group_id)
{
	int i;
	struct is_hw_ip *hw_ip;
	char *p = buf;
	size_t rem = buf_size;
	int hw_list[GROUP_HW_MAX];
	int hw_maxnum = is_get_hw_list(group_id, hw_list);

	hw_ip = is_get_hw_ip(group_id, &is_get_is_core()->hardware);

	switch (group_id) {
	case GROUP_ID_SS0:
	case GROUP_ID_SS1:
	case GROUP_ID_SS2:
	case GROUP_ID_SS3:
	case GROUP_ID_SS4:
	case GROUP_ID_SS5:
		p = pablo_json_object_open(p, NULL, &rem);
		p = dump_param_hw_ip(p, group_id_name[group_id] + strlen("G:"), 0, &rem);
		p = dump_param_sensor_config(p, "param_sensor_config", &param->sensor.config, &rem);
		p = pablo_json_object_close(p, &rem);
		break;
	case GROUP_ID_PAF0:
	case GROUP_ID_PAF1:
	case GROUP_ID_PAF2:
	case GROUP_ID_PAF3:
		p = pablo_json_object_open(p, NULL, &rem);
		if (hw_ip)
			p = dump_param_hw_ip(p, hw_ip->name, hw_ip->id, &rem);
		p = dump_param_control(p, "control", &param->paf.control, &rem);
		p = dump_param_dma_input(p, "dma_input", &param->paf.dma_input, &rem);
		p = dump_param_otf_output(p, "otf_output", &param->paf.otf_output, &rem);
		p = dump_param_dma_output(p, "dma_output", &param->paf.dma_output, &rem);
		p = pablo_json_object_close(p, &rem);
		break;
	case GROUP_ID_BYRP0:
	case GROUP_ID_BYRP1:
	case GROUP_ID_BYRP2:
	case GROUP_ID_BYRP3:
	case GROUP_ID_BYRP4:
	case GROUP_ID_RGBP0:
	case GROUP_ID_RGBP1:
	case GROUP_ID_RGBP2:
	case GROUP_ID_RGBP3:
	case GROUP_ID_YUVSC0:
	case GROUP_ID_YUVSC1:
	case GROUP_ID_YUVSC2:
	case GROUP_ID_YUVSC3:
	case GROUP_ID_MLSC0:
	case GROUP_ID_MLSC1:
	case GROUP_ID_MLSC2:
	case GROUP_ID_MLSC3:
	case GROUP_ID_MTNR:
	case GROUP_ID_MSNR:
	case GROUP_ID_YUVP:
		for (i = 0; i < hw_maxnum; i++) {
			hw_ip = CALL_HW_CHAIN_INFO_OPS(&is_get_is_core()->hardware, get_hw_ip,
						       hw_list[i]);
			if (!hw_ip)
				continue;

			p = pablo_json_object_open(p, NULL, &rem);
			CALL_HWIP_OPS(hw_ip, dump_params, instance, p, &rem);
			p = buf + (buf_size - rem);
			p = pablo_json_object_close(p, &rem);
		}
		break;
	case GROUP_ID_MCS0:
		p = pablo_json_object_open(p, NULL, &rem);
		if (hw_ip)
			p = dump_param_hw_ip(p, hw_ip->name, hw_ip->id, &rem);
		p = dump_param_control(p, "control", &param->mcs.control, &rem);
		p = dump_param_mcs_input(p, "input", &param->mcs.input, &rem);
		for (i = 0; i < MCSC_OUTPUT_MAX; i++) {
			char title[32];

			snprintf(title, sizeof(title), "output[%d]", i);
			p = dump_param_mcs_output(p, title, &param->mcs.output[i], &rem);
		}
		p = dump_param_stripe_input(p, "stripe_input", &param->mcs.stripe_input, &rem);
		p = pablo_json_object_close(p, &rem);
		break;
	default:
		err("%s(%d) is invalid", group_id_name[group_id], group_id);
		break;
	}

	return WRITTEN(buf_size, rem);
}

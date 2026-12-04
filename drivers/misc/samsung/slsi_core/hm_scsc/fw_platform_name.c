/****************************************************************************
 *
 *  Copyright (c) 2026 Samsung Electronics Co., Ltd. All rights reserved.
 *
 ****************************************************************************/

#include <linux/module.h>
#include <hm_scsc/scsc_logring.h>
#include "scsc_mx_impl.h"
#include "fw_platform_name.h"

/* module_params for board revision and smdk flag */
static int revision = -1;
module_param(revision, int, 0444);
MODULE_PARM_DESC(revision, "Indicates board revision number, can be 0/1");

static int is_smdk = -1;
module_param(is_smdk, int, 0444);
MODULE_PARM_DESC(is_smdk, "Indicates weather the board is an SMDK or not, can be 0/1");

/* Type for platform names of smdk/erds and revision numbers */
typedef struct {
	int       revision;
	char      *plat;
} plat_rev_pair;

/* Table of SMDKs and revision number mapping */
const plat_rev_pair smdk_lookup_table[] = {
	{ 0, "telos_s612_smdk" },
};

/* Table of ERDd and revision number mapping */
const plat_rev_pair erd_lookup_table[] = {
	{ 0, "telos_s612_erd" },
	{ 1, "telos_s612_erd" },
	{ 2, "telos_s612_erd" },
};

/* Returns a platform config string if the revision number passed in the argument
 * matches the list of revision number to platform string mapping.
 */
static char* lookup_smdk_plat_string(int erd_revision)
{
	for (int i = 0; i < (sizeof(smdk_lookup_table) / sizeof(plat_rev_pair)); i++) {
		if (smdk_lookup_table[i].revision == erd_revision) {
			SCSC_TAG_INFO(MXMAN, "Setting SMDK Platform as plat = %s", smdk_lookup_table[i].plat);
			return smdk_lookup_table[i].plat;
		}
	}

	SCSC_TAG_INFO(MXMAN, "Setting Default Platform as plat = %s", CONFIG_SCSC_WLBT_CONFIG_PLATFORM);
	return CONFIG_SCSC_WLBT_CONFIG_PLATFORM;
}

static char* lookup_erd_plat_string(int erd_revision)
{
	for (int i = 0; i < (sizeof(erd_lookup_table) / sizeof(plat_rev_pair)); i++) {
		if (erd_lookup_table[i].revision == erd_revision) {
			SCSC_TAG_INFO(MXMAN, "Setting ERD Platform as plat = %s", erd_lookup_table[i].plat);
			return erd_lookup_table[i].plat;
		}
	}

	SCSC_TAG_INFO(MXMAN, "Setting Default Platform as plat = %s", CONFIG_SCSC_WLBT_CONFIG_PLATFORM);
	return CONFIG_SCSC_WLBT_CONFIG_PLATFORM;
}

char* mx_get_fw_conf_folder(void) {
	if (is_smdk == 1) {
		return lookup_smdk_plat_string(revision);
	} else if (is_smdk == 0) {
		return lookup_erd_plat_string(revision);
	}
	return (char *)CONFIG_SCSC_WLBT_CONFIG_PLATFORM;
}

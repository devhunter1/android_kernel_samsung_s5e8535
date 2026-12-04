#include "../../include/soc/s5e9965/npu-s5e9965.h"

#include <soc/samsung/exynos/exynos-soc.h>
#include "../../npu-util-regs.h"
#ifdef CONFIG_NPU_AFM
#include "../../npu-afm.h"
#endif
#include "../../npu-log.h"

struct reg_cmd_list npu_cmd_list[] = {
	{	.name = "cpupc",	.list = NULL,	.count = 0	},
	{	.name = "cpuon",	.list = NULL,	.count = 0	},
	{	.name = "cpuon64",	.list = NULL,	.count = 0	},
	{	.name = "cpuoff",	.list = NULL,	.count = 0	},
#if IS_ENABLED(CONFIG_NPU_DUMP_CMDQ_PC)
	{	.name = "gnpucmdqpc",	.list = NULL,	.count = 0	},
	{	.name = "npuspcmdqpc",	.list = NULL,	.count = 0	},
#endif
	{	.name = "npusppgon",	.list = NULL,	.count = 0	},
	{	.name = "npusppgoff",	.list = NULL,	.count = 0	},
	{	.name = "npupgon",	.list = NULL,	.count = 0	},
	{	.name = "npupgoff",	.list = NULL,	.count = 0	},
	{	.name = "llcaid",	.list = NULL,	.count = 0	},
#if IS_ENABLED(CONFIG_NPU_AFM)
	{	.name = "afmnpute0en",	.list = NULL,	.count = 0	},
	{	.name = "afmnpute0dis",	.list = NULL,	.count = 0	},
	{	.name = "afmnpute1en",	.list = NULL,	.count = 0	},
	{	.name = "afmnpute1dis",	.list = NULL,	.count = 0	},
	{	.name = "afmnpute2en",	.list = NULL,	.count = 0	},
	{	.name = "afmnpute2dis",	.list = NULL,	.count = 0	},
	{	.name = "afmnpute3en",	.list = NULL,	.count = 0	},
	{	.name = "afmnpute3dis",	.list = NULL,	.count = 0	},
	{	.name = "afmnpute3dis",	.list = NULL,	.count = 0	},
	{	.name = "afmnpuve0en",	.list = NULL,	.count = 0	},
	{	.name = "afmnpuve0dis",	.list = NULL,	.count = 0	},
	{	.name = "afmnpuve1en",	.list = NULL,	.count = 0	},
	{	.name = "afmnpuve1dis",	.list = NULL,	.count = 0	},
	{	.name = "chknpute0itr",	.list = NULL,	.count = 0	},
	{	.name = "clrnpute0itr",	.list = NULL,	.count = 0	},
	{	.name = "ennpute0itr",	.list = NULL,	.count = 0	},
	{	.name = "disnpute0itr",	.list = NULL,	.count = 0	},
	{	.name = "clrnpute0tdc",	.list = NULL,	.count = 0	},
	{	.name = "chknpute0tdc",	.list = NULL,	.count = 0	},
	{	.name = "chknpuve0itr",	.list = NULL,	.count = 0	},
	{	.name = "clrnpuve0itr",	.list = NULL,	.count = 0	},
	{	.name = "ennpuve0itr",	.list = NULL,	.count = 0	},
	{	.name = "disnpuve0itr",	.list = NULL,	.count = 0	},
	{	.name = "clrnpuve0tdc",	.list = NULL,	.count = 0	},
	{	.name = "chknpuve0tdc",	.list = NULL,	.count = 0	},
	{	.name = "clrnpucondiv",	.list = NULL,	.count = 0	},
	{	.name = "clrnpute0div",	.list = NULL,	.count = 0	},
	{	.name = "clrnpute1div",	.list = NULL,	.count = 0	},
	{	.name = "clrnpuspdiv",	.list = NULL,	.count = 0	},
#endif
#if IS_ENABLED(CONFIG_NPU_STM)
	{	.name = "enablestm",	.list = NULL,	.count = 0	},
	{	.name = "disablestm",	.list = NULL,	.count = 0	},
	{	.name = "enstmnpu",	.list = NULL,	.count = 0	},
	{	.name = "disstmnpu",	.list = NULL,	.count = 0	},
	{	.name = "allow64stm",	.list = NULL,	.count = 0	},
	{	.name = "allow64stm1",	.list = NULL,	.count = 0	},
	{	.name = "allow64ns",	.list = NULL,	.count = 0	},
	{	.name = "allow64ns1",	.list = NULL,	.count = 0	},
	{	.name = "enstmnpucon",	.list = NULL,	.count = 0	},
	{	.name = "disstmnpucon",	.list = NULL,	.count = 0	},
	{	.name = "enstmnpusp",	.list = NULL,	.count = 0	},
	{	.name = "disstmnpusp",	.list = NULL,	.count = 0	},
	{	.name = "npudma_vc0",	.list = NULL,	.count = 0	},
	{	.name = "npudma_vc1",	.list = NULL,	.count = 0	},
#endif
	{	.name = NULL,			.list = NULL,	.count = 0	}
};

#ifdef CONFIG_NPU_AFM
static const u32 s5e9965_evt0_NPU_AFM_FREQ_LEVEL[][3] = {
			/* NPU0    NPU1    NPUCON */
	/* L00 */  {1401000, 1200000, 934000},
	/* L04 */  {1209000, 1066000, 934000},
	/* L05 */  {1066000, 1066000, 934000},
	/* L06 */  {934000,  934000,  800000},
	/* L07 */  {800000,  800000,  663000},
	/* L08 */  {663000,  663000,  533000},
	/* L09 */  {533000,  467000,  332000},
	/* L10 */  {533000,  332000,  234000},
	/* L11 */  {533000,  332000,  160000},
};

static const u32 s5e9965_evt1_NPU_AFM_FREQ_LEVEL[][3] = {
			/* NPU0    NPU1    NPUCON */
	/*  L00 */  {1401000,   1200000,    934000},
	/*  L01 */  {1344000,   1200000,    934000},
	/*  L02 */  {1305000,   1200000,    934000},
	/*  L03 */  {1248000,   1200000,    934000},
	/*  L04 */  {1209000,   1066000,    934000},
	/*  L05 */  {1066000,   1066000,    934000},
	/*  L06 */  {934000,    934000,     800000},
	/*  L07 */  {800000,    800000,     663000},
	/*  L08 */  {663000,    663000,     533000},
	/*  L09 */  {533000,    467000,     332000},
	/*  L10 */  {332000,    332000,     234000},
	/*  L11 */  {234000,    332000,     234000},
	/*  L12 */  {160000,    332000,     234000},
};

static const char s5e9965_NPU_AFM_MODULE_ENABLE[][15] = {
	"afmnpute0en",
	"afmnpute1en",
	"afmnpute2en",
	"afmnpute3en",
	"afmnpuve0en",
	"afmnpuve1en"
};

static const char s5e9965_NPU_AFM_MODULE_DISABLE[][15] = {
	"afmnpute0dis",
	"afmnpute1dis",
	"afmnpute2dis",
	"afmnpute3dis",
	"afmnpuve0dis",
	"afmnpuve1dis"
};

static const char s5e9965_NPU_AFM_CMD_ITR[BUCK_CNT][NPU_AFM_CMD_ITR_END][16] = {
	/* NPU0 Buck */	{"chknpute0itr", "clrnpute0itr", "ennpute0itr", "disnpute0itr"},
	/* NPU1 Buck */	{"chknpuve0itr", "clrnpuve0itr", "ennpuve0itr",	"disnpuve0itr"},
};

static const char s5e9965_NPU_AFM_CMD_TDC[BUCK_CNT][NPU_AFM_CMD_TDC_END][16] = {
	/* NPU0 Buck */	{"chknpute0tdc", "clrnpute0tdc"},
	/* NPU1 Buck */	{"chknpuve0tdc", "clrnpuve0tdc"},
};

int npu_s5e9965_afm_table_init(void)
{
	if (exynos_soc_info.main_rev == 0) {
		NPU_AFM_FREQ_LEVEL = s5e9965_evt0_NPU_AFM_FREQ_LEVEL;
		NPU_AFM_FREQ_LEVEL_LEN = ARRAY_SIZE(s5e9965_evt0_NPU_AFM_FREQ_LEVEL);
	} else {
		NPU_AFM_FREQ_LEVEL = s5e9965_evt1_NPU_AFM_FREQ_LEVEL;
		NPU_AFM_FREQ_LEVEL_LEN = ARRAY_SIZE(s5e9965_evt1_NPU_AFM_FREQ_LEVEL);
	}
	probe_info("NPU_AFM_FREQ_LEVEL_LEN=%zd\n", NPU_AFM_FREQ_LEVEL_LEN);

	NPU_AFM_MODULE_ENABLE = s5e9965_NPU_AFM_MODULE_ENABLE;
	NPU_AFM_MODULE_ENABLE_LEN = ARRAY_SIZE(s5e9965_NPU_AFM_MODULE_ENABLE);
	probe_info("NPU_AFM_MODULE_ENABLE_LEN=%zd\n", NPU_AFM_MODULE_ENABLE_LEN);

	NPU_AFM_MODULE_DISABLE = s5e9965_NPU_AFM_MODULE_DISABLE;
	NPU_AFM_MODULE_DISABLE_LEN = ARRAY_SIZE(s5e9965_NPU_AFM_MODULE_DISABLE);
	probe_info("NPU_AFM_MODULE_DISABLE_LEN=%zd\n", NPU_AFM_MODULE_DISABLE_LEN);

	NPU_AFM_CMD_ITR = s5e9965_NPU_AFM_CMD_ITR;
	NPU_AFM_CMD_TDC = s5e9965_NPU_AFM_CMD_TDC;

	return 0;
}

const struct npu_afm_ops n_npu_afm_ops = {
	.afm_table_init = npu_s5e9965_afm_table_init,
};
#endif

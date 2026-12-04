#include "../../include/soc/s5e8865/npu-s5e8865.h"

#include "../../npu-log.h"
#include "../../npu-util-regs.h"
#ifdef CONFIG_NPU_AFM
#include "../../npu-afm.h"
#endif

struct reg_cmd_list npu_cmd_list[] = {
	{	.name = "cpupc",	.list = NULL,	.count = 0	},
	{	.name = "cpuon",	.list = NULL,	.count = 0	},
	{	.name = "cpuon64",	.list = NULL,	.count = 0	},
	{	.name = "cpuoff",	.list = NULL,	.count = 0	},
#if IS_ENABLED(CONFIG_NPU_DUMP_CMDQ_PC)
	{	.name = "gnpucmdqpc",	.list = NULL,	.count = 0	},
	{	.name = "npuspcmdqpc",	.list = NULL,	.count = 0	},
#endif
#if IS_ENABLED(CONFIG_SOC_S5E9965)
	{	.name = "npusppgon",	.list = NULL,	.count = 0	},
	{	.name = "npusppgoff",	.list = NULL,	.count = 0	},
#endif
#if IS_ENABLED(CONFIG_SOC_S5E9955)
	{	.name = "dsppgon",	.list = NULL,	.count = 0	},
	{	.name = "dsppgoff",	.list = NULL,	.count = 0	},
#endif
#if !IS_ENABLED(CONFIG_SOC_S5E8865)
	{	.name = "npupgon",	.list = NULL,	.count = 0	},
	{	.name = "npupgoff",	.list = NULL,	.count = 0	},
	{	.name = "llcaid",	.list = NULL,	.count = 0	},

#endif
#if IS_ENABLED(CONFIG_NPU_AFM)
	{	.name = "afmgnpu0en",	.list = NULL,	.count = 0	},
	{	.name = "afmgnpu0dis",	.list = NULL,	.count = 0	},
	{	.name = "clrdnctdc",	.list = NULL,	.count = 0	},
	{	.name = "chkdnctdc",	.list = NULL,	.count = 0	},
	{	.name = "chkgnpu0itr",	.list = NULL,	.count = 0	},
	{	.name = "clrgnpu0itr",	.list = NULL,	.count = 0	},
	{	.name = "engnpu0itr",	.list = NULL,	.count = 0	},
	{	.name = "disgnpu0itr",	.list = NULL,	.count = 0	},
#if !IS_ENABLED(CONFIG_SOC_S5E8855) || !IS_ENABLED(CONFIG_SOC_S5E8865)
	{	.name = "afmgnpu1en",	.list = NULL,	.count = 0	},
	{	.name = "afmgnpu1dis",	.list = NULL,	.count = 0	},
	{	.name = "afmsnpu0en",	.list = NULL,	.count = 0	},
	{	.name = "afmsnpu0dis",	.list = NULL,	.count = 0	},
	{	.name = "afmsnpu1en",	.list = NULL,	.count = 0	},
	{	.name = "afmsnpu1dis",	.list = NULL,	.count = 0	},
	{	.name = "clrgnpu1tdc",	.list = NULL,	.count = 0	},
	{	.name = "chkgnpu1tdc",	.list = NULL,	.count = 0	},
	{	.name = "clrgnpu1div",	.list = NULL,	.count = 0	},
#endif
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
#if IS_ENABLED(CONFIG_SOC_S5E9965)
	{	.name = "enstmnpucon",	.list = NULL,	.count = 0	},
	{	.name = "disstmnpucon",	.list = NULL,	.count = 0	},
	{	.name = "enstmnpusp",	.list = NULL,	.count = 0	},
	{	.name = "disstmnpusp",	.list = NULL,	.count = 0	},
	{	.name = "npudma_vc0",	.list = NULL,	.count = 0	},
	{	.name = "npudma_vc1",	.list = NULL,	.count = 0	},
#else
	{	.name = "enstmdnc",	.list = NULL,	.count = 0	},
	{	.name = "disstmdnc",	.list = NULL,	.count = 0	},
	{	.name = "enstmdsp",	.list = NULL,	.count = 0	},
	{	.name = "disstmdsp",	.list = NULL,	.count = 0	},
	{	.name = "sdma_vc0",	.list = NULL,	.count = 0	},
	{	.name = "sdma_vc1",	.list = NULL,	.count = 0	},
#endif
#endif
	{	.name = NULL,			.list = NULL,	.count = 0	}
};

#ifdef CONFIG_NPU_AFM
static const u32 s5e8865_NPU_AFM_FREQ_LEVEL[][2] = {
			/* NPU	  NPUCON */
	/*  L00 */	{1200000, 936000},
	/*  L01 */	{1066000, 800000},
	/*  L02 */	{936000, 600000},
	/*  L03 */	{666000, 533000},
	/*  L04 */	{600000, 400000},
	/*  L05 */	{533000, 267000},
};

static const char s5e8865_NPU_AFM_MODULE_ENABLE[][15] = {
	"afmgnpu0en"
};

static const char s5e8865_NPU_AFM_MODULE_DISABLE[][15] = {
	"afmgnpu0dis"
};

static const char s5e8865_NPU_AFM_CMD_ITR[BUCK_CNT][NPU_AFM_CMD_ITR_END][16] = {
	/* NPU0 Buck */	{"chkgnpu0itr", "clrgnpu0itr", "engnpu0itr", "disgnpu0itr"},
};

static const char s5e8865_NPU_AFM_CMD_TDC[BUCK_CNT][NPU_AFM_CMD_TDC_END][16] = {
	/* NPU0 Buck */	{"chkgnpu0tdc", "clrgnpu0tdc"},
};

int npu_s5e8865_afm_table_init(void)
{
	NPU_AFM_FREQ_LEVEL = s5e8865_NPU_AFM_FREQ_LEVEL;
	NPU_AFM_FREQ_LEVEL_LEN = ARRAY_SIZE(s5e8865_NPU_AFM_FREQ_LEVEL);

	probe_info("NPU_AFM_FREQ_LEVEL_LEN=%zd\n", NPU_AFM_FREQ_LEVEL_LEN);

	NPU_AFM_MODULE_ENABLE = s5e8865_NPU_AFM_MODULE_ENABLE;
	NPU_AFM_MODULE_ENABLE_LEN = ARRAY_SIZE(s5e8865_NPU_AFM_MODULE_ENABLE);
	probe_info("NPU_AFM_MODULE_ENABLE_LEN=%zd\n", NPU_AFM_MODULE_ENABLE_LEN);

	NPU_AFM_MODULE_DISABLE = s5e8865_NPU_AFM_MODULE_DISABLE;
	NPU_AFM_MODULE_DISABLE_LEN = ARRAY_SIZE(s5e8865_NPU_AFM_MODULE_DISABLE);
	probe_info("NPU_AFM_MODULE_DISABLE_LEN=%zd\n", NPU_AFM_MODULE_DISABLE_LEN);

	NPU_AFM_CMD_ITR = s5e8865_NPU_AFM_CMD_ITR;
	NPU_AFM_CMD_TDC = s5e8865_NPU_AFM_CMD_TDC;

	return 0;
}

const struct npu_afm_ops n_npu_afm_ops = {
	.afm_table_init = npu_s5e8865_afm_table_init,
};
#endif

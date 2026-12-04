#include "../../include/soc/s5e9955/npu-s5e9955.h"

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
	{	.name = "clrdncdiv",	.list = NULL,	.count = 0	},
	{	.name = "clrgnpu0div",	.list = NULL,	.count = 0	},
	{	.name = "clrdspdiv",	.list = NULL,	.count = 0	},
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
const struct npu_afm_ops n_npu_afm_ops = {
	.afm_table_init = NULL,
};
#endif
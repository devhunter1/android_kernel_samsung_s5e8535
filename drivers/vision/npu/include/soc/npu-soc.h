#ifndef _NPU_SOC_H_
#define _NPU_SOC_H_

#include <linux/kconfig.h>
#if IS_ENABLED(CONFIG_SOC_S5E9965)
#include "s5e9965/npu-s5e9965.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8865)
#include "s5e8865/npu-s5e8865.h"
#elif IS_ENABLED(CONFIG_SOC_S5E9955)
#include "s5e9955/npu-s5e9955.h"
#else
#error "No project selected!"
#endif

#ifdef CONFIG_NPU_AFM
const struct npu_afm_ops *npu_soc_get_afm_ops(void);
#endif

#endif /* _NPU_SOC_H_ */
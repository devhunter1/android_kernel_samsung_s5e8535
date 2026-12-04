#include <linux/module.h>
#include <linux/device.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/pm_runtime.h>
#include <linux/of_platform.h>
#include <soc/samsung/exynos/exynos-soc.h>

#include "dsp-dhcp.h"
#include "npu-log.h"
#include "npu-hw-device.h"
#include "npu-ver.h"
#include "include/soc/npu-soc.h"
#include "npu-device.h"
#include "npu-system.h"

#undef DHCP_TIGHT_SIZE_CHECK

#if IS_ENABLED(CONFIG_SEC_DEBUG_MODE) && IS_ENABLED(CONFIG_SOC_S5E9965)
extern bool sec_debug_get_force_upload(void);

static bool dsp_dhcp_get_force_upload(void)
{
	npu_info("check sec_debug_get_force_upload\n");
	return sec_debug_get_force_upload();
}
#else
static bool dsp_dhcp_get_force_upload(void)
{
	npu_info("Enter default mode\n");
	return false;
}
#endif

static void dsp_dhcp_init_mem_info(struct npu_system *system)
{
	struct npu_memory_buffer *pmem;
	dhcp_table *dhcp_table = system->dhcp_table;

	pmem = npu_get_mem_area(system, "ivp_pm");
	if (pmem) {
		dhcp_table->IVP_INFO.PM_ADDR = pmem->dma.daddr;
		dhcp_table->IVP_INFO.PM_SIZE = pmem->usr.size;
	}

	pmem = npu_get_mem_area(system, "ivp_dm");
	if (pmem) {
		dhcp_table->IVP_INFO.DM_ADDR = pmem->dma.daddr;
		dhcp_table->IVP_INFO.DM_SIZE = pmem->usr.size;
	}

	pmem = npu_get_mem_area(system, "dl_out");
	if (pmem)
		dhcp_table->DL_TABLE_ADDR = pmem->dma.daddr;
}

int dsp_dhcp_update_pwr_status(struct npu_device *dev, u32 type, bool on)
{
	int ret;
	dhcp_table *dhcp_table = dev->system.dhcp_table;
	dsp_dhcp_pwr_ctl pwr_ctl_b = {
		.value = dhcp_table->DNC_PWR_CTRL,
	};
	dsp_dhcp_pwr_ctl pwr_ctl_a = pwr_ctl_b;

	switch (type) {
	case NPU_HWDEV_ID_DSP:
		pwr_ctl_a.dsp_pm = on;
		break;
	case NPU_HWDEV_ID_NPU:
		pwr_ctl_a.npu_pm = on;
		break;
	default:
		npu_err("not supported type(%d)\n", type);
		return -EOPNOTSUPP;
	}

	if (pwr_ctl_a.value != pwr_ctl_b.value) {
		ret = 0;
		dhcp_table->DNC_PWR_CTRL = pwr_ctl_a.value;
	} else
		ret = 1;	/* same as before */

	npu_info("(prev:%#x -> current:%#x) / type(%d)\n", pwr_ctl_b.value, pwr_ctl_a.value, type);

	return ret;
}

int dsp_dhcp_update_imb(struct npu_system *system, dma_addr_t daddr,
	size_t size)
{
	dhcp_table *dhcp_table = system->dhcp_table;
	unsigned int *IMB_INIT_INFO = dhcp_table->IMB_INIT_INFO;

	if (daddr >= DVA_EXPANDED_END)
		return -ERANGE;

	IMB_INIT_INFO[1] = daddr >> 32;
	IMB_INIT_INFO[0] = daddr & 0xFFFFFFFF;

	IMB_INIT_INFO[3] = size >> 32;
	IMB_INIT_INFO[2] = size & 0xFFFFFFFF;

	return 0;
}

void dsp_dhcp_deinit(struct npu_device *dev)
{
#if NPU_DD_SYNC_VERSION > 5
	int i = 0;
	dhcp_table *dhcp_table = dev->system.dhcp_table;

	for (i = 0; i < 12; i++) {
		dhcp_table->DUMP[i].MODE = 0;
		dhcp_table->DUMP[i].TARGET = 0;
		dhcp_table->DUMP[i].START_ADDR = 0;
		dhcp_table->DUMP[i].END_ADDR = 0;
		dhcp_table->DUMP[i].CMDQ_PC = 0;
	}

	dhcp_table->DUMP_COUNT = 0;
#endif
}

int dsp_dhcp_init(struct npu_device *dev)
{
	int i = 0;
	dhcp_table *dhcp_table = dev->system.dhcp_table;

	npu_info("%s\n", __func__);

	dhcp_table->DRIVER_SYNC_VERSION = NPU_DD_SYNC_VERSION;
	dhcp_table->FIRMWARE_SYNC_VERSION = 0;
	dhcp_table->PROF_MODE = 0;

	for (i = 0; i < NPU_MAX_PROFILE_SESSION; i++) {
		dhcp_table->PROF_MAIN[i].PROFILE_MAX_ITER = 0;
		dhcp_table->PROF_MAIN[i].PROFILE_SIZE = 0;
		dhcp_table->PROF_MAIN[i].PROFILE_IOVA = 0;

		dhcp_table->PROF_INFO[i].PROFILE_MAX_ITER = 0;
		dhcp_table->PROF_INFO[i].PROFILE_SIZE = 0;
		dhcp_table->PROF_INFO[i].PROFILE_IOVA = 0;
	}

	if (dev->system.s2d_mode == NPU_S2D_MODE_ON ||
				dsp_dhcp_get_force_upload()) {
		dhcp_table->RECOVERY_DISABLE = 1;
		npu_info("NPU Recovery is disabled\n");
	}

	dhcp_table->SECURE_BOOT = 0xdeadbeef;

#if IS_ENABLED(CONFIG_SOC_S5E9955)
	dhcp_table->CIDLE = dev->system.cidle;
#endif

#if IS_ENABLED(CONFIG_SOC_S5E9965) || IS_ENABLED(CONFIG_SOC_S5E8865)
	dhcp_table->FORCE_SUSPEND_READY = 0;
	dhcp_table->FORCE_SUSPEND_REQUEST = 0;
	for (i = 0; i < 256; i++)
		dhcp_table->ERR_MSG[i] = 0;
#endif

#if IS_ENABLED(CONFIG_SOC_S5E9965)
	dhcp_table->PIPELINE_RUNNING = 0;
	dhcp_table->FORCE_STUCK = 0;
#endif
	/* update mem info */
	dsp_dhcp_init_mem_info(&dev->system);
	return 0;
}

int dsp_dhcp_probe(struct npu_device *dev)
{
	struct npu_system *system = &dev->system;
	struct npu_memory_buffer *buffer;
	dhcp_table *dhcp_table;

	buffer = npu_get_mem_area(system, "dhcp");
	if (!buffer) {
		npu_err("fail to prepare dhcp_mem\n");
		goto err_get_dhcp_mem;
	}

	dhcp_table = buffer->dma.vaddr;

	system->dhcp_table = dhcp_table;
	return 0;

err_get_dhcp_mem:
	return -1;
}

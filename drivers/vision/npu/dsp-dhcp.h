#ifndef __DSP_DHCP_H__
#define __DSP_DHCP_H__

#include <linux/device.h>
#include <linux/platform_device.h>

#if IS_ENABLED(CONFIG_SOC_S5E9965)
#include "dhcp_thetis.h"
#elif IS_ENABLED(CONFIG_SOC_S5E9955)
#include "dhcp_solomon.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8855)
#include "dhcp_santa.h"
#elif IS_ENABLED(CONFIG_SOC_S5E8865)
#include "dhcp_terra.h"
#endif

#define DHCP_TYPEDEF_DUP_PREVENT
typedef struct rm_reg_dhcp_t dhcp_table;
typedef union dnc_dhcp_pwr_ctl dsp_dhcp_pwr_ctl;
typedef union dnc_dhcp_core_ctl dsp_dhcp_core_ctl;

struct npu_device;
struct npu_system;
struct npu_session;
int dsp_dhcp_update_pwr_status(struct npu_device *rdev,
			u32 type, bool on);
int dsp_dhcp_update_imb(struct npu_system *system,
			dma_addr_t daddr, size_t size);

int	dsp_dhcp_init(struct npu_device *rdev);
void dsp_dhcp_deinit(struct npu_device *dev);

int	dsp_dhcp_probe(struct npu_device *dev);
int dsp_dhcp_get_master(struct npu_session *session, u32 type);

#endif

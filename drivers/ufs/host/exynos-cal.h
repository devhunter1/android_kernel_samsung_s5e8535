// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2024 Samsung Electronics Co., Ltd.
 *
 */

#ifndef _EXYNOS_CAL_H_
#define _EXYNOS_CAL_H_

#if defined(CONFIG_SOC_S5E9955)
#include "s5e9955/hw_info.h"
#include "s5e9955/ufs-cal-if.h"
#include "s5e9955/ufs-cal-snr.h"
#include "s5e9955/ufs-cal.h"
#include "s5e9955/ufs-dump.h"
#if defined(CONFIG_SCSI_UFS_EXYNOS_FMP)
#include "s5e9955/ufs-exynos-fmp.h"
#endif
#include "s5e9955/ufs-vs-mmio.h"
#include "s5e9955/ufs-cal-snr-if.h"
#elif defined(CONFIG_SOC_S5E9965)
#include "s5e9965/hw_info.h"
#include "s5e9965/ufs-cal-if.h"
#include "s5e9965/ufs-cal-snr.h"
#include "s5e9965/ufs-cal.h"
#include "s5e9965/ufs-dump.h"
#if defined(CONFIG_SCSI_UFS_EXYNOS_FMP)
#include "s5e9965/ufs-exynos-fmp.h"
#endif
#include "s5e9965/ufs-vs-mmio.h"
#include "s5e9965/ufs-cal-snr-if.h"
#elif defined(CONFIG_SOC_S5E8865)
#include "s5e8865/hw_info.h"
#include "s5e8865/ufs-cal-if.h"
#include "s5e8865/ufs-cal-snr.h"
#include "s5e8865/ufs-cal.h"
#include "s5e8865/ufs-dump.h"
#if defined(CONFIG_SCSI_UFS_EXYNOS_FMP)
#include "s5e8865/ufs-exynos-fmp.h"
#endif
#include "s5e8865/ufs-vs-mmio.h"
#include "s5e8865/ufs-cal-snr-if.h"
#elif defined(CONFIG_SOC_S5E8535)
#include "s5e8535/hw_info.h"
#include "s5e8535/ufs-cal-if.h"
//#include "s5e8535/ufs-cal-snr.h"
#include "s5e8535/ufs-cal.h"
#include "s5e8535/ufs-dump.h"
#if defined(CONFIG_SCSI_UFS_EXYNOS_FMP)
#include "s5e8535/ufs-exynos-fmp.h"
#endif
#include "s5e8535/ufs-vs-mmio.h"
#include "s5e8535/ufs-cal-snr-if.h"
#elif defined(CONFIG_SOC_S5E8365)
#include "s5e8365/hw_info.h"
#include "s5e8365/ufs-cal-if.h"
//#include "s5e8365/ufs-cal-snr.h"
#include "s5e8365/ufs-cal.h"
#include "s5e8365/ufs-dump.h"
#if defined(CONFIG_SCSI_UFS_EXYNOS_FMP)
#include "s5e8365/ufs-exynos-fmp.h"
#endif
#include "s5e8365/ufs-vs-mmio.h"
#include "s5e8365/ufs-cal-snr-if.h"
#endif

#endif

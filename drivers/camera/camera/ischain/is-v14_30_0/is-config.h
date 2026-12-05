/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef IS_CONFIG_H
#define IS_CONFIG_H

#include <linux/version.h>
#include "is-common-config.h"
#include "is-vendor-config.h"

/*
 * =================================================================================================
 * CONFIG - GLOBAL OPTIONS
 * =================================================================================================
 */
#define IS_SENSOR_COUNT		6
#define IS_STREAM_COUNT		9

/*
 * =================================================================================================
 * CONFIG - Chain IP configurations
 * =================================================================================================
 */
/* Sensor VC */
#define SOC_SSVC0 1
#define SOC_SSVC1 1
#define SOC_SSVC2 1
#define SOC_SSVC3 1

/* IPP */
#define SOC_30S		1

/* ITP */
#define SOC_I0S		1

/* MCSC */
#define SOC_MCS		1

#define CSIS_COMP_BLOCK_WIDTH		256
#define CSIS_COMP_BLOCK_HEIGHT		1

#define DEV_HW_ISP0_ID		DEV_HW_ISP0

#define CSIS_PIXEL_PER_CLK CSIS_PPC_4
#define CSIS_OTF_CH_LC_NUM 4

/*
 * =================================================================================================
 * CONFIG - SW configurations
 * =================================================================================================
 */
#define CONFIG_CHAIN_STRIPE_PROCESSING	1
#define STRIPE_MARGIN_WIDTH		512
#define STRIPE_MCSC_MARGIN_WIDTH	512
#define STRIPE_WIDTH_ALIGN		512
#define STRIPE_RATIO_PRECISION		1000

#define USE_MCSC_STRIP_OUT_CROP

#define USE_ONE_BINARY
#define USE_RTA_BINARY
#define DISABLE_DDK_HEAP_FREE 1
#define USE_BINARY_PADDING_DATA_ADDED	/* for DDK signature */
#define USE_DDK_SHUT_DOWN_FUNC
#define ENABLE_IRQ_MULTI_TARGET
#define ENABLE_3AA_LIC_OFFSET	0

#define IS_MAX_HW_3AA_SRAM		(7552)

#define ICPU_IO_COHERENCY	0
#define USE_DVA_36BIT		0

#define CONFIG_ENABLE_MODECHANGE_CAPTURE 1

#define LOGICAL_VIDEO_NODE 1
/* #define ENABLE_SKIP_PER_FRAME_MAP */
#define CRTA_CALL 1
#define IRTA_CALL 1

#define CAMERA_2LD_MIRROR_FLIP	0

#define ENABLE_RECURSIVE_NR	0

#define CONFIG_SUPPORT_DJAG_PRE_FILTER 1 /* Only Use interface sync with DDK (MCSC setfile) */

#define HW_NUM_LIB_OFFSET	(2)

#define HW_SLOT_MAX (10)
#define SKIP_SETFILE_LOAD 0
#define SKIP_LIB_LOAD 1
#define IS_MAX_MCSC_SETFILE 128

#define DYNAMIC_HEAP_FOR_DDK_RTA 0

/* FIMC-IS task priority setting */
#define TASK_SENSOR_WORK_PRIO		(IS_MAX_PRIO - 48) /* 52 */
#define TASK_GRP_OTF_INPUT_PRIO		(IS_MAX_PRIO - 49) /* 51 */
#define TASK_GRP_DMA_INPUT_PRIO		(IS_MAX_PRIO - 50) /* 50 */
#define TASK_MSHOT_WORK_PRIO		(IS_MAX_PRIO - 43) /* 57 */
#define TASK_LIB_OTF_PRIO		(IS_MAX_PRIO - 44) /* 56 */
#define TASK_LIB_AF_PRIO		(IS_MAX_PRIO - 45) /* 55 */
#define TASK_LIB_ISP_DMA_PRIO		(IS_MAX_PRIO - 46) /* 54 */
#define TASK_LIB_3AA_DMA_PRIO		(IS_MAX_PRIO - 47) /* 53 */
#define TASK_LIB_AA_PRIO		(IS_MAX_PRIO - 48) /* 52 */
#define TASK_LIB_RTA_PRIO		(IS_MAX_PRIO - 49) /* 51 */

/* EXTRA chain for 3AA and ITP
 * Each IP has 4 slot
 * 3AA: 0~3	ITP: 0~3
 */
#define LIC_CHAIN_OFFSET	(0x10000)
#define LIC_CHAIN_NUM		(2)
#define LIC_CHAIN_OFFSET_NUM	(6)

/* 0x0: 32B_ALIGN, 0x4: 64B_ALIGN */
#define SBWC_STRIDE_32B_ALIGN 0x0
#define SBWC_STRIDE_64B_ALIGN 0x4
#define SBWC_BASE_ALIGN_MASK_LLC_OFF SBWC_STRIDE_32B_ALIGN
#define SBWC_BASE_ALIGN_MASK SBWC_STRIDE_64B_ALIGN
#define SBWC_LOSSY_FR_SHIFT 4

#if defined(CLOG_RESERVED_MEM)
#undef CLOG_RESERVED_MEM
#endif

/*
 * =================================================================================================
 * CONFIG - FEATURE ENABLE
 * =================================================================================================
 */
#define IS_MAX_TASK		(40)

#define HW_TIMEOUT_PANIC_ENABLE
#ifdef HW_TIMEOUT_PANIC_ENABLE
#define CHECK_TIMEOUT_PANIC_HW(id) \
	((id == DEV_HW_ISP0) || (id == DEV_HW_MCSC0) || (id == DEV_HW_MCSC1))
#endif
#if defined(CONFIG_ARM_EXYNOS_DEVFREQ)
#define CONFIG_IS_BUS_DEVFREQ
#endif

#if IS_ENABLED(CONFIG_PANIC_ON_COTF_ERR)
#define DDK_OVERFLOW_RECOVERY		(0)	/* 0: do not execute recovery, 1: execute recovery */
#else
#define DDK_OVERFLOW_RECOVERY		(1)	/* 0: do not execute recovery, 1: execute recovery */
#endif
#define CAPTURE_NODE_MAX		12
#define OTF_YUV_FORMAT			(OTF_INPUT_FORMAT_YUV422)
#define MSB_OF_3AA_DMA_OUT		(7)
#define MSB_OF_DNG_DMA_OUT		(7)
/* #define USE_YUV_RANGE_BY_ISP */
/* #define ENABLE_3AA_DMA_CROP */

/* use bcrop1 to support DNG capture for pure bayer reporcessing */
#define USE_3AA_CROP_AFTER_BDS

/* #define ENABLE_ULTRA_FAST_SHOT */
/* #define ENABLE_HWFC */
/* #define TPU_COMPRESSOR */
#define USE_IXC_LOCK
#define SENSOR_REQUEST_DELAY		2

#ifdef ENABLE_IRQ_MULTI_TARGET
#define IRQ_MULTI_TARGET_CL0 1
#endif
#define IS_HW_IRQ_FLAG     0

/* #define ENABLE_EARLY_SHOT */
#define SUPPORT_HW_FRO(id) ((void)(id), 0)
#define FULL_OTF_TAIL_GROUP_ID		GROUP_ID_MCS0

#define CONFIG_SKIP_ISP_SHOT_FOR_MULTI_SHOT	1

#if defined(USE_IXC_LOCK)
#define IXC_MUTEX_LOCK(lock)	\
	({if (in_task() && preemptible()) \
		mutex_lock(lock); })
#define IXC_MUTEX_UNLOCK(lock)	\
	({if (in_task() && preemptible()) \
		mutex_unlock(lock); })
#else
#define IXC_MUTEX_LOCK(lock) ((void)(lock))
#define IXC_MUTEX_UNLOCK(lock) ((void)(lock))
#endif

/* #define ENABLE_DBG_CLK_PRINT */

#ifdef SECURE_CAMERA_IRIS
#undef SECURE_CAMERA_IRIS
#endif

#define USE_CAMERA_HEAP
#define CAMERA_HEAP_NAME		"camera_heap"
#define CAMERA_HEAP_UNCACHED_NAME	"camera_heap_uncached" /* Unused */

#define SECURE_CAMERA_FACE              1 /* For face Detection and face authentication */
#define SECURE_CAMERA_CH		((1 << CSI_ID_C) | (1 << CSI_ID_E))
#define SECURE_CAMERA_HEAP_ID           (11)
#define SECURE_CAMERA_MEM_SHARE		1
#define SECURE_CAMERA_MEM_ADDR		(0x96000000)	/* secure_camera_heap */
#define SECURE_CAMERA_MEM_SIZE		(0x01E00000)	/* 4MB aligned for CMA */
#define NON_SECURE_CAMERA_MEM_ADDR	(0x97E00000)	/* camera_heap */
#define NON_SECURE_CAMERA_MEM_SIZE	(0x00C00000)
#define ION_EXYNOS_FLAG_PROTECTED	BIT(16)
#define ION_EXYNOS_FLAG_IOVA_EXTENSION	BIT(20)

#define CONVERT_BUFFER_SECURE_TO_NON_SECURE
#define SECURE_CAMERA_STAT_SECMAP /* Support SMC_SECCAM_STAT_MAP/UNMAP */
#undef SECURE_CAMERA_FACE_SEQ_CHK       /* To check sequence before applying secure protection */

#define ENABLE_HWACG_CONTROL

/* load calibation data */
/* #define ENABLE_CAL_LOAD */
/* #define BDS_DVFS */
/* #define ENABLE_VIRTUAL_OTF */
/* #define ENABLE_DCF */
/* #define ENABLE_PDP_STAT_DMA */
/* #define CHAIN_SKIP_GFRAME */
/* use OIS init thread option */
/* #define USE_OIS_INIT_WORK */

/* use CIS global work for enhance launching time */
#define USE_CIS_GLOBAL_WORK	1

#define USE_CAMIF_FIX_UP	0
#define CHAIN_TAG_SENSOR_IN_SOFTIRQ_CONTEXT    0
#define CHAIN_TAG_VC0_DMA_IN_HARDIRQ_CONTEXT   1

#define CONFIG_SKIP_DUMP_LIC_OVERFLOW 0
#define USE_CSTAT_LIC_RECOVERY		0

#define CONFIG_PDP_GLOBAL_ENABLE_STOP_CRPT 0
#define VOTF_BACK_FIRST_OFF 0
#define USE_VOTF_AXI_APB 0
#define USE_YPP_VOTF 0
#define USE_YPP_SHARED_INTERNAL_BUFFER 0

/* #define DISABLE_CORE_IDLE_STATE */
/* for bcm monitor : this must be enabled when cdh binary is added to DDK. */
/* #define USE_CDH_BINARY */

#define CONFIG_THROTTLING_MIF_ENABLE 1
#define CONFIG_THROTTLING_INT_ENABLE 1
#define CONFIG_THROTTLING_INTCAM_ENABLE 0

#define AP_PHY_LDO_ALL_SAME 1

#define CHECK_NEED_KVADDR_LVN_ID(vid) \
	((0) || ((vid) == IS_LVN_ITP_CR))

#define CHECK_NEED_KVADDR_ID(vid) ((void)(vid), 0)

#define MCSC_HF_ID (IS_VIDEO_M5P_NUM)

#define HW_RUNNING_FPS		1

#define USE_CAMERA_SENSOR_RETENTION 1
#define CONFIG_NFI_SUPPORT 1
#define CONFIG_PHY_SHADOW_REG 0
#define CONFIG_PDP_INPUT_MUX 0

#define NFI_DELAY 0
#define CONFIG_NEED_NFI_DUMMY 0

#define CONFIG_MSNR_PREFLT_SUPPORT 0

#define CLOGGING		0
/*
 * ======================================================
 * CONFIG - Interface version configs
 * ======================================================
 */

#define SETFILE_VERSION_INFO_HEADER1	(0xF85A20B4)
#define SETFILE_VERSION_INFO_HEADER2	(0xCA539ADF)

#define USE_DDK_INTF_LIC_OFFSET
#define USE_DDK_HWIP_INTERFACE 1

#define USE_DDK_INTF_CAP_META 0
#define CONFIG_USE_NODE_GROUP_SUB	1

#define ENABLE_SYNC_REPROCESSING 0
/* #define ENABLE_STRIPE_SYNC_PROCESSING 0 */

#define CONFIG_SW_PDAF		1
#endif /* #ifndef IS_CONFIG_H */

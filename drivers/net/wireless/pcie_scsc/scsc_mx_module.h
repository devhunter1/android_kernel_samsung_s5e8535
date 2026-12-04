/* SPDX-License-Identifier: GPL-2.0 */
/******************************************************************************
 *                                                                            *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd. All rights reserved       *
 *                                                                            *
 * This is for compatibility with SCSC MX CORE driver location                *
 *                                                                            *
 ******************************************************************************/

#ifndef __SLSI_NET_SCSC_MX_MODULE_INCLUDE__
#define __SLSI_NET_SCSC_MX_MODULE_INCLUDE__
/* The default value of CONFIG_SLSI_CORE_SCSC_MODULE is scsc/. And it can be
 * pcie_scsc for projects that supports PCIe.
 */

#define __STR(_str_) #_str_

#if IS_ENABLED(CONFIG_SLSI_WLBT_USE_PCIE_SCSC_MODULE)

#define IN_SCSC_INC(_hdr_) <pcie_scsc/_hdr_>

#if IS_ENABLED(CONFIG_SLSI_WLBT_USE_SLSI_CORE_MODULE)
#define IN_CORE_INC(_hdr_) __STR(../../../misc/samsung/slsi_core/pcie_scsc/_hdr_)
#else
#define IN_CORE_INC(_hdr_) __STR(../../../misc/samsung/pcie_scsc/_hdr_)
#endif

#else /* IS_ENABLED(CONFIG_SLSI_WLBT_USE_PCIE_SCSC_MODULE) */

#define IN_SCSC_INC(_hdr_) <scsc/_hdr_>

#if IS_ENABLED(CONFIG_SLSI_WLBT_USE_SLSI_CORE_MODULE)
#define IN_CORE_INC(_hdr_) __STR(../../../misc/samsung/slsi_core/scsc/_hdr_)
#else
#define IN_CORE_INC(_hdr_) __STR(../../../misc/samsung/scsc/_hdr_)
#endif

#endif /* IS_ENABLED(CONFIG_SLSI_WLBT_USE_PCIE_SCSC_MODULE) */

#endif /* __SLSI_NET_SCSC_MX_MODULE_INCLUDE__ */

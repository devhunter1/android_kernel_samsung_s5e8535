/******************************************************************************
 *                                                                            *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd. All rights reserved       *
 *                                                                            *
 * This is for compatibility with SCSC MX CORE driver location                *
 *                                                                            *
 ******************************************************************************/

#ifndef __SLSI_CORE_SCSC_MX_MODULE_INCLUDE__
#define __SLSI_CORE_SCSC_MX_MODULE_INCLUDE__
/*
 * The default value of CONFIG_SLSI_CORE_SCSC_MODULE is scsc/. And it can be
 * pcie_scsc for projects that supports PCIe.
 */

#define MAKE_SCSC_SRC_PATH(path)    #path

#if IS_ENABLED(CONFIG_SLSI_WLBT_USE_PCIE_SCSC_MODULE)
#define IN_SCSC_INC(_hdr_)      <pcie_scsc/_hdr_>
#else
#define IN_SCSC_INC(_hdr_)      <scsc/_hdr_>
#endif

#endif /* __SLSI_CORE_SCSC_MX_MODULE_INCLUDE__ */

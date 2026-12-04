/******************************************************************************
 *                                                                            *
 * Copyright (c) 2021 Samsung Electronics Co., Ltd. All rights reserved       *
 *                                                                            *
 * This is for compatibility with SCSC MX CORE driver location                *
 *                                                                            *
 ******************************************************************************/

#ifndef __SLSI_BT_SCSC_MX_MODULE_KUNIT_INCLUDE__
#define __SLSI_BT_SCSC_MX_MODULE_KUNIT_INCLUDE__
/*
 * The default value of CONFIG_SLSI_BT_SCSC_MODULE is scsc/. And it can be
 * pcie_scsc for projects that supports PCIe.
 */

#define _MAKE_SCSC_SRC_PATH_KUNIT(path)   #path
#define MAKE_SCSC_SRC_PATH_KUNIT(path)    _MAKE_SCSC_SRC_PATH_KUNIT(../path)

#if IS_ENABLED(CONFIG_SLSI_WLBT_USE_SLSI_CORE_MODULE)
#if IS_ENABLED(CONFIG_SLSI_WLBT_USE_PCIE_SCSC_MODULE)
#define IN_SCSC_INC_KUNIT(_hdr_)      <pcie_scsc/_hdr_>
#define IN_SCSC_SRC_KUNIT(_hdr_)      MAKE_SCSC_SRC_PATH_KUNIT(../slsi_core/pcie_scsc/_hdr_)
#else
#define IN_SCSC_INC_KUNIT(_hdr_)      <scsc/_hdr_>
#define IN_SCSC_SRC_KUNIT(_hdr_)      MAKE_SCSC_SRC_PATH_KUNIT(../slsi_core/scsc/_hdr_)
#endif

#else /* CONFIG_SLSI_WLBT_USE_SLSI_CORE_MODULE */
#if IS_ENABLED(CONFIG_SLSI_WLBT_USE_PCIE_SCSC_MODULE)
#define IN_SCSC_INC_KUNIT(_hdr_)      <pcie_scsc/_hdr_>
#define IN_SCSC_SRC_KUNIT(_hdr_)      MAKE_SCSC_SRC_PATH_KUNIT(../pcie_scsc/_hdr_)
#else
#define IN_SCSC_INC_KUNIT(_hdr_)      <scsc/_hdr_>
#define IN_SCSC_SRC_KUNIT(_hdr_)      MAKE_SCSC_SRC_PATH_KUNIT(../scsc/_hdr_)
#endif
#endif /* CONFIG_SLSI_WLBT_USE_SLSI_CORE_MODULE */

#if IS_ENABLED(CONFIG_KUNIT)
#define _SCSC_MIFRAM_H
#include <linux/types.h>
typedef uintptr_t scsc_mifram_ref;
#endif

#endif /* __SLSI_BT_SCSC_MX_MODULE_KUNIT_INCLUDE__ */

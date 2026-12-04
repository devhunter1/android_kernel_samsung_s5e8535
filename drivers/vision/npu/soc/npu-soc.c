/*
 * Samsung Exynos SoC series NPU driver
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *              http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "../include/soc/npu-soc.h"

#ifdef CONFIG_NPU_AFM
struct npu_afm_ops;
extern const struct npu_afm_ops n_npu_afm_ops;

const struct npu_afm_ops *npu_soc_get_afm_ops(void) {
	return &n_npu_afm_ops;
}
#endif
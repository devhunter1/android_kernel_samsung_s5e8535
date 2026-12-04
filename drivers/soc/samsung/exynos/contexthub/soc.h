/*
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */

#ifndef __SOC_H__
#define __SOC_H__

#if IS_ENABLED(CONFIG_SOC_S5E8865)
#include "s5e8865.h"
#endif /* CONFIG_SOC_S5E8865 */

#if IS_ENABLED(CONFIG_SOC_S5E9965)
#include "s5e9965.h"
#endif /* CONFIG_SOC_S5E9965 */

#if IS_ENABLED(CONFIG_SOC_S5E8535)
#include "s5e8535.h"
#endif /* CONFIG_SOC_S5E8535 */

#if IS_ENABLED(CONFIG_SOC_S5E8365)
#include "s5e8365.h"
#endif /* CONFIG_SOC_S5E8365 */

#endif /* __SOC_H__ */

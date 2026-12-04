/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * drivers/media/platform/exynos/apv/hal/apv_hdr.h
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef __APV_HDR_H
#define __APV_HDR_H __FILE__

#include "apv_utils.h"

/* HDR10+ ST 2094 40 Metadata HEVC SEI Message */
typedef struct hdr10_plus_meta_per_win {
	unsigned int  maxscl[HDR_MAX_SCL];
	unsigned int  average_maxrgb;
	unsigned char num_distribution_maxrgb_percentiles;
	unsigned char distribution_maxrgb_percentages[HDR_MAX_DISTRIBUTION];
	unsigned int  distribution_maxrgb_percentiles[HDR_MAX_DISTRIBUTION];
	unsigned int  fraction_bright_pixels;

	unsigned short tone_mapping_flag;
	unsigned short knee_point_x;
	unsigned short knee_point_y;
	unsigned short num_bezier_curve_anchors;
	unsigned short bezier_curve_anchors[HDR_MAX_BEZIER_CURVES];

	unsigned char color_saturation_mapping_flag;
	unsigned char color_saturation_weight;

	/*
	 * This field is reserved for ST2094-40 SEI below or the others
	 * window_upper_left_corner_x
	 * window_upper_left_corner_y
	 * window_lower_right_corner_x
	 * window_lower_right_corner_y
	 * center_of_ellipse_x
	 * center_of_ellipse_y
	 * rotation_angle
	 * semimajor_axis_internal_ellipse
	 * semimajor_axis_external_ellipse
	 * semiminor_axis_external_ellipse
	 * overlap_process_option
	 */
	unsigned int reserved[11];
} hdr10_plus_meta_per_win;

typedef struct hdr10_plus_meta {
	unsigned int valid;

	unsigned char  t35_country_code;
	unsigned short t35_terminal_provider_code;
	unsigned short t35_terminal_provider_oriented_code;
	unsigned char  application_identifier;
	unsigned short application_version;
	unsigned char  num_windows;

	unsigned int  target_maximum_luminance;
	unsigned char target_actual_peak_luminance_flag;
	unsigned char num_rows_target_luminance;
	unsigned char num_cols_target_luminance;

	unsigned char mastering_actual_peak_luminance_flag;
	unsigned char num_rows_mastering_luminance;
	unsigned char num_cols_mastering_luminance;

	hdr10_plus_meta_per_win win_info[HDR_MAX_WINDOWS];

	/*
	 * This field is reserved for ST2094-40 SEI below or the others
	 * targeted_system_display_actual_peak_luminance[rows][cols]
	 * mastering_display_actual_peak_luminance[rows][cols]
	 */
	unsigned int reserved[11];
} hdr10_plus_meta;

#endif /* __APV_HDR_H */

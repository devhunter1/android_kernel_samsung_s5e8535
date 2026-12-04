/*
 * Copyright (c) 2017 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Header file for Exynos Repeater driver
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef _EXYNOS_REPEATER_H_
#define _EXYNOS_REPEATER_H_

#include <linux/dma-buf.h>

#define MAX_SHARED_BUF_NUM	(3)
#define REQ_BUF_OWNER_DPU	(0)
#define REQ_BUF_OWNER_MFC	(1)

#define MAX_HDR_DYNAMIC_META	(1024 * 2)

/**
 * struct shared_buffer_info
 *
 * @pixel_format	: pixel_format of bufs
 * @width		: width of bufs
 * @height		: height of bufs
 * @buffer_count	: valid buffer count of bufs
 * @bufs		: pointer of struct dma_buf for buffer sharing.
 */
struct shared_buffer_info {
	int pixel_format;
	int width;
	int height;
	int buffer_count;
	struct dma_buf *bufs[MAX_SHARED_BUF_NUM];
};

struct repeater_hdr_static_metadata {
	u16 red_x;
	u16 red_y;
	u16 green_x;
	u16 green_y;
	u16 blue_x;
	u16 blue_y;
	u16 whitepoint_x;
	u16 whitepoint_y;
	u16 max_display_luminance;
	u16 min_display_luminance;
	u16 max_content_light_level;
	u16 max_frame_average_light_level;
};

/* Standard */
enum {
	WFD_BT2020,
	WFD_P3,
	WFD_BT709,
};

/* Transfer */
enum {
	WFD_ST2084,
	WFD_GAMMA22,
	WFD_SRGB,
};

/* Range */
enum {
	WFD_LIMITED,
	WFD_FULL,
};

struct repeater_hdr_dynamic_metadata {
	u8 data[MAX_HDR_DYNAMIC_META];
	u16 size;
};

struct repeater_dataspace {
	int color_standard;
	int color_transfer;
	int color_range;
};

/*
 * struct repeater_encoding_param
 * @time_stamp	: timestamp value
 */
struct repeater_encoding_param {
	u64 time_stamp;
	u32 fps;
	struct repeater_hdr_static_metadata *hdr_static_meta;
	struct repeater_hdr_dynamic_metadata *hdr_dynamic_meta;
	struct repeater_dataspace *dataspace;
};

#endif /* _EXYNOS_REPEATER_H_ */

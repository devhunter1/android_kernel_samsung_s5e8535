/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Exynos Pablo image subsystem functions
 *
 * Copyright (c) 2023 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef PABLO_UTC_H
#define PABLO_UTC_H

#include <linux/bitmap.h>

/* CAMDEV id list */
enum kunit_utc_result {
	KUTC_CSI_PROBE, /* 919 */
	KUTC_VOTF_CFG, /* 962 */
	KUTC_S_FMT_RAW8, /* 1220 */
	KUTC_S_FMT_RAW10, /* 1221 */
	KUTC_S_FMT_RAW12, /* 1222 */
	KUTC_MCSC_CONV420, /* 568 */
	KUTC_MCSC_FMT_P010, /* 570 */
	KUTC_MCSC_MAX_WIDTH, /* 1939 */
	KUTC_MCSC_EN_DIS, /* 1944 */
	KUTC_MCSC_OTF_YUVIN, /* 1945 */
	KUTC_MCSC_M2M_YUVOUT, /* 1946 */
	KUTC_MCSC_CHECK_POST_SC, /* 1954 */
	KUTC_MCSC_POLY_COEF, /* 1955 */
	KUTC_MCSC_YUV_RANGE, /* 1958 */
	KUTC_MCSC_RST_TO, /* 1959 */
	KUTC_MCSC_BCHS_CLAMP, /* 1967 */
	KUTC_MCSC_FMT_P210, /* 1968 */
	KUTC_MCSC_STRIDE_ALIGN, /* 1971 */
	KUTC_MCSC_FMT_MONO, /* 1972 */
	KUTC_MCSC_DIS_DMA, /* 1973 */
	KUTC_MCSC_ERR_SCALE, /* 1974 */
	KUTC_MCSC_FMT_ERR, /* 1976 */
	KUTC_MCSC_PER_FRM_CTRL, /* 1987 */
	KUTC_YUVP_PATH_CONF, /* 511 */
	KUTC_YUVP_BYPASS, /* 1941 */
	KUTC_YUVP_PER_FRM_CTRL, /* 850 */
	KUTC_YUVP_EN_DIS, /* 1960 */
	KUTC_YUVP_SET_YUVIN, /* 1961 */
	KUTC_YUVP_META_INF, /* 849 */
	KUTC_YUVP_DIS_DMA, /* 848 */
	KUTC_YUVP_CLAHE_CTRL, /* 844 */
	KUTC_BYRP_STAT_WDMA, /* 1561 */
	KUTC_BYRP_BINNING_RATIO, /* 1563 */
	KUTC_BYRP_PER_FRM_CTRL, /* 557 */
	KUTC_BYRP_EN_DIS, /* 559 */
	KUTC_BYRP_META_INF, /* 1613 */
	KUTC_BYRP_DIS_DMA, /* 1619 */
	KUTC_RGBP_BYPASS, /* 1914 */
	KUTC_RGBP_PER_FRM_CTRL, /* 1919 */
	KUTC_RGBP_EN_DIS, /* 1920 */
	KUTC_RGBP_CONFIG_BYRIN, /* 1923 */
	KUTC_RGBP_META_INF, /* 1925 */
	KUTC_RGBP_DIS_DMA, /* 1928 */
	KUTC_RGBP_CHK_RANGE, /* 1930 */
	KUTC_RGBP_TIMEOUT, /* 1931 */
	KUTC_MCFP_RDMA_SBWC, /* 1982 */
	KUTC_MCFP_BYPASS, /* 1985 */
	KUTC_MCFP_EN_DIS, /* 1962 */
	KUTC_MCFP_SET_YUVIN, /* 1963 */
	KUTC_MCFP_SET_YUVOUT, /* 1964 */
	KUTC_MCFP_DIS_DMA, /* 851 */
	KUTC_ICPU_THREAD_MSG_MBOX, /* 789 */
	KUTC_SET_SBWC_CFG, /* 539 */
	KUTC_ALLOC_SBWC_BUF, /* 541 */
	KUTC_CFG_LLC_SIZE, /* 939 */
	KUTC_STAT_CTRL_GPIO_BY_SEQ, /* 981 */
	KUTC_CMM_DMA_36BIT, /* 1009 */
	KUTC_REBOOT_REG_UNREG, /* 544 */
	KUTC_REBOOT_STREAM_OFF, /* 992 */
	KUTC_REBOOT_STREAM_ON, /* 993 */
	KUTC_REBOOT_SEQ, /* 994 */
	KUTC_ICPU_ERR_FRC_PWR_DN, /* 795 */
	KUTC_ICPU_PRINT_MSG_WAITING_RESP, /* 797 */
	KUTC_ICPU_LOG_DUMP, /* 798 */
	KUTC_ICPU_PANIC_HDR, /* 799 */
	KUTC_ICPU_PENDING_MSG, /* 800 */
	KUTC_MTNR_BYPASS, /* 1156 */
	KUTC_MTNR_SET_SBWC_CFG, /* 1518 */
	KUTC_MTNR_PER_FRM_CTRL, /* 1157 */
	KUTC_MTNR_EN_DIS, /* 1519 */
	KUTC_MTNR_INPUT_YUV, /* 1520 */
	KUTC_MTNR_OUTPUT_YUV, /* 1521 */
	KUTC_MTNR_META_INF, /* 1524 */
	KUTC_MTNR_DIS_DMA, /* 1159 */
	KUTC_MTNR_CHK_ERR_BIT, /* 1527 */
	KUTC_MSNR_BYPASS_BLK, /* 1160 */
	KUTC_MSNR_PER_FRM_CTRL, /* 1161 */
	KUTC_MSNR_DIS_DMA, /* 1163 */
	KUTC_MSNR_LME_WDMA, /* 1532 */
	KUTC_MSNR_EN_DIS, /* 1534 */
	KUTC_MSNR_SET_YUVIN, /* 1535 */
	KUTC_MSNR_SET_YUVOUT, /* 1536 */
	KUTC_MSNR_META_INF, /* 1539 */
	KUTC_MSNR_CHK_ERR_BIT, /* 1542 */
	KUTC_MLSC_BYPASS, /* 2130 */
	KUTC_MLSC_PER_FRM_CTRL, /* 1391 */
	KUTC_MLSC_EN_DIS, /* 2137 */
	KUTC_MLSC_ITF_YUV_IN, /* 2138 */
	KUTC_MLSC_META_INF, /* 2141 */
	KUTC_MLSC_DIS_DMA, /* 1394 */
	KUTC_MLSC_ERR_HDR_SC_DN, /* 2144 */
	KUTC_MLSC_ERR_HDR_SET_WDMA, /* 2145 */
	KUTC_MLSC_TIMEOUT, /* 2146 */
	KUTC_YUVSC_EN_DIS, /* 1580 */
	KUTC_YUVSC_PER_FRM_CTRL, /* 1581 */
	KUTC_YUVSC_ITF_RGB_IN, /* 1582 */
	KUTC_YUVSC_ITF_YUV_OUT, /* 1583 */
	KUTC_YUVSC_META_INF, /* 1587 */
	KUTC_YUVSC_CHK_ERR_BIT, /* 1590 */
	KUTC_MAX,
};

enum putc_cmd {
	P_B_RDMA,
	PUTC_MAX,
};

#define UTC_ID_FMT_RAW8	 1220
#define UTC_ID_FMT_RAW10 1221
#define UTC_ID_FMT_RAW12 1222

#define UTC_ID_MCSC_FMT_P010	    570
#define UTC_ID_MCSC_EN_DIS	    1944
#define UTC_ID_MCSC_OTF_YUVIN	    1945
#define UTC_ID_MCSC_M2M_YUVOUT	    1946
#define UTC_ID_MCSC_CHECK_POST_SC   1954
#define UTC_ID_MCSC_POLY_COEF	    1955
#define UTC_ID_MCSC_CONV420	    568
#define UTC_ID_MCSC_YUV_RANGE	    1958
#define UTC_ID_MCSC_BCHS_CLAMP	    1967
#define UTC_ID_MCSC_FMT_P210	    1968
#define UTC_ID_MCSC_STRIDE_ALIGN    1971
#define UTC_ID_MCSC_FMT_MONO	    1972
#define UTC_ID_MCSC_MAX_WIDTH	    1939
#define UTC_ID_MCSC_PER_FRM_CTRL    1987
#define UTC_ID_MCSC_DIS_DMA	    1973
#define UTC_ID_MCSC_ERR_SCALE	    1974
#define UTC_ID_MCSC_FMT_ERR	    1976
#define UTC_ID_MCSC_RST_TO	    1959
#define UTC_ID_YUVP_BYPASS	    1941
#define UTC_ID_YUVP_PER_FRM_CTRL    850
#define UTC_ID_YUVP_EN_DIS	    1960
#define UTC_ID_YUVP_SET_YUVIN	    1961
#define UTC_ID_YUVP_META_INF	    849
#define UTC_ID_YUVP_DIS_DMA	    848
#define UTC_ID_YUVP_CLAHE_CTRL		   844
#define UTC_ID_BYRP_STAT_WDMA	    1561
#define UTC_ID_BYRP_BINNING_RATIO   1563
#define UTC_ID_BYRP_PER_FRM_CTRL    557
#define UTC_ID_BYRP_EN_DIS	    559
#define UTC_ID_BYRP_META_INF	    1613
#define UTC_ID_BYRP_DIS_DMA	    1619
#define UTC_ID_RGBP_BYPASS	    1914
#define UTC_ID_RGBP_PER_FRM_CTRL    1919
#define UTC_ID_RGBP_EN_DIS	    1920
#define UTC_ID_RGBP_CONFIG_BYRIN    1923
#define UTC_ID_RGBP_META_INF		   1925
#define UTC_ID_RGBP_DIS_DMA	    1928
#define UTC_ID_MCFP_BYPASS	    1985
#define UTC_ID_MCFP_EN_DIS	    1962
#define UTC_ID_MCFP_RDMA_SBWC	    1982
#define UTC_ID_MCFP_SET_YUVIN	    1963
#define UTC_ID_MCFP_SET_YUVOUT	    1964
#define UTC_ID_MCFP_DIS_DMA	    851
#define UTC_ID_ICPU_THREAD_MSG_MBOX 789
#define UTC_ID_SET_SBWC_CFG	    539
#define UTC_ID_ALLOC_SBWC_BUF	    541
#define UTC_ID_CFG_LLC_SIZE	    939
#define UTC_ID_STAT_CTRL_GPIO_BY_SEQ 981
#define UTC_ID_CMM_DMA_36BIT	     1009
#define UTC_ID_REBOOT_REG_UNREG	    544
#define UTC_ID_REBOOT_STREAM_OFF    992
#define UTC_ID_REBOOT_STREAM_ON	    993
#define UTC_ID_REBOOT_SEQ	    994
#define UTC_ID_YUVP_PATH_CONF	     511
#define UTC_ID_RGBP_CHK_RANGE	    1930
#define UTC_ID_RGBP_TIMEOUT	    1931
#define UTC_ID_ICPU_ERR_FRC_PD	     795
#define UTC_ID_ICPU_PRINT_MSG_WAITING_RESP 797
#define UTC_ID_ICPU_LOG_DUMP		   798
#define UTC_ID_ICPU_PANIC_HDR		   799
#define UTC_ID_ICPU_PENDING_MSG		   800
#define UTC_ID_MTNR_BYPASS		   1156
#define UTC_ID_MTNR_SET_SBWC_CFG	   1518
#define UTC_ID_MTNR_PER_FRM_CTRL	   1157
#define UTC_ID_MTNR_EN_DIS		   1519
#define UTC_ID_MTNR_INPUT_YUV		   1520
#define UTC_ID_MTNR_OUTPUT_YUV		   1521
#define UTC_ID_MTNR_META_INF		   1524
#define UTC_ID_MTNR_DIS_DMA		   1159
#define UTC_ID_MTNR_CHK_ERR_BIT		   1527
#define UTC_ID_MSNR_BYPASS_BLK		   1160
#define UTC_ID_MSNR_PER_FRM_CTRL	   1161
#define UTC_ID_MSNR_DIS_DMA		   1163
#define UTC_ID_MSNR_LME_WDMA		   1532
#define UTC_ID_MSNR_EN_DIS		   1534
#define UTC_ID_MSNR_SET_YUVIN		   1535
#define UTC_ID_MSNR_SET_YUVOUT		   1536
#define UTC_ID_MSNR_META_INF		   1539
#define UTC_ID_MSNR_CHK_ERR_BIT		   1542
#define UTC_ID_MLSC_BYPASS		   2130
#define UTC_ID_MLSC_PER_FRM_CTRL	   1391
#define UTC_ID_MLSC_EN_DIS		   2137
#define UTC_ID_MLSC_ITF_YUV_IN		   2138
#define UTC_ID_MLSC_META_INF		   2141
#define UTC_ID_MLSC_DIS_DMA		   1394
#define UTC_ID_MLSC_ERR_HDR_SC_DN	   2144
#define UTC_ID_MLSC_ERR_HDR_SET_WDMA	   2145
#define UTC_ID_MLSC_TIMEOUT		   2146
#define UTC_ID_YUVSC_EN_DIS		   1580
#define UTC_ID_YUVSC_PER_FRM_CTRL	   1581
#define UTC_ID_YUVSC_ITF_RGB_IN		   1582
#define UTC_ID_YUVSC_ITF_YUV_OUT	   1583
#define UTC_ID_YUVSC_META_INF		   1587
#define UTC_ID_YUVSC_CHK_ERR_BIT	   1590

#define UTC_UPDATE_BIT(bit, res, cond)                                                             \
	do {                                                                                       \
		(cond) ? set_bit(bit, res) : 0;                                                    \
	} while (0)

#define UTC_UPDATE_FLAG(flag, test) ((flag) = (flag) && (test->status == KUNIT_SUCCESS))

#define P_NO_RUN 2
#define P_PASS	 1
#define P_FAIL	 0

struct putc_info {
	u32 camdev_id;
	int result;
};

void set_utc_result(u32 idx, u32 id, bool pass);
int putc_check_result(const enum putc_cmd utc_cmd, const void *expect, const void *acture);
int putc_get_dma_in(void *hardware_ip, void *dma, u32 dma_offset);
int putc_get_result(char *buffer, size_t buf_size, struct putc_info *utc_list, int utc_num);
void putc_set_icpu_result(u32 ctrl_id, bool pass);
#endif /* PABLO_UTC_H */

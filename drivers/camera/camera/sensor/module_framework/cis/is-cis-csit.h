/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Camera Sensor Model
 *
 *
 * Copyright (c) 2025 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef IS_CIS_CSIT_H
#define IS_CIS_CSIT_H

#include "is-cis.h"

#define CHECK_WAIT_TIME        250

#define GET_UPPER_VAL(val) ((val & 0xFF00) >> 8)
#define GET_LOWER_VAL(val) (val & 0xFF)

#define START_OFFSET       20
#define CSIS_INTERVAL      100

/*CSIT Register*/
#define OFFSET_START_ADDRESS0       (START_OFFSET)

#define REG_CAM0_WIDTH_HI           (OFFSET_START_ADDRESS0)     /*20 */
#define REG_CAM0_WIDTH_LO           (OFFSET_START_ADDRESS0 + 1)   /*21 */
#define REG_CAM0_HEIGHT_HI          (OFFSET_START_ADDRESS0 + 2)
#define REG_CAM0_HEIGHT_LO          (OFFSET_START_ADDRESS0 + 3)
#define REG_CAM0_IMAGE_FORMAT_HI    (OFFSET_START_ADDRESS0 + 4)
#define REG_CAM0_IMAGE_FORMAT_LO    (OFFSET_START_ADDRESS0 + 5)
#define REG_CAM0_PHY_TYPE           (OFFSET_START_ADDRESS0 + 6)
#define REG_CAM0_NUM_OF_LANE        (OFFSET_START_ADDRESS0 + 7)
#define REG_CAM0_SEND_FRAME         (OFFSET_START_ADDRESS0 + 8)
#define REG_CAM0_SEND_FRAME_OFF     (OFFSET_START_ADDRESS0 + 9)   /*29*/
#define REG_CAM0_NUM_OF_FRAME_HI    (OFFSET_START_ADDRESS0 + 10)  /*30*/
#define REG_CAM0_NUM_OF_FRAME_LO    (OFFSET_START_ADDRESS0 + 11)  /*31*/

#define OFFSET_START_ADDRESS1       (OFFSET_START_ADDRESS0 + CSIS_INTERVAL) /*120*/

#define REG_CAM1_WIDTH_HI           (OFFSET_START_ADDRESS1)     /*120*/
#define REG_CAM1_WIDTH_LO           (OFFSET_START_ADDRESS1 + 1)   /*121*/
#define REG_CAM1_HEIGHT_HI          (OFFSET_START_ADDRESS1 + 2)
#define REG_CAM1_HEIGHT_LO          (OFFSET_START_ADDRESS1 + 3)
#define REG_CAM1_IMAGE_FORMAT_HI    (OFFSET_START_ADDRESS1 + 4)
#define REG_CAM1_IMAGE_FORMAT_LO    (OFFSET_START_ADDRESS1 + 5)
#define REG_CAM1_PHY_TYPE           (OFFSET_START_ADDRESS1 + 6)
#define REG_CAM1_NUM_OF_LANE        (OFFSET_START_ADDRESS1 + 7)
#define REG_CAM1_SEND_FRAME         (OFFSET_START_ADDRESS1 + 8)   /*128*/
#define REG_CAM1_SEND_FRAME_OFF     (OFFSET_START_ADDRESS1 + 9)   /*129*/
#define REG_CAM1_NUM_OF_FRAME_HI    (OFFSET_START_ADDRESS1 + 10)  /*130*/
#define REG_CAM1_NUM_OF_FRAME_LO    (OFFSET_START_ADDRESS1 + 11)  /*131*/

#define OFFSET_START_ADDRESS2       (OFFSET_START_ADDRESS1 + CSIS_INTERVAL) /*220*/

#define REG_CAM2_WIDTH_HI           (OFFSET_START_ADDRESS2)     /*220*/
#define REG_CAM2_WIDTH_LO           (OFFSET_START_ADDRESS2 + 1)   /*221*/
#define REG_CAM2_HEIGHT_HI          (OFFSET_START_ADDRESS2 + 2)
#define REG_CAM2_HEIGHT_LO          (OFFSET_START_ADDRESS2 + 3)
#define REG_CAM2_IMAGE_FORMAT_HI    (OFFSET_START_ADDRESS2 + 4)
#define REG_CAM2_IMAGE_FORMAT_LO    (OFFSET_START_ADDRESS2 + 5)
#define REG_CAM2_PHY_TYPE           (OFFSET_START_ADDRESS2 + 6)
#define REG_CAM2_NUM_OF_LANE        (OFFSET_START_ADDRESS2 + 7)
#define REG_CAM2_SEND_FRAME         (OFFSET_START_ADDRESS2 + 8)   /*228*/
#define REG_CAM2_SEND_FRAME_OFF     (OFFSET_START_ADDRESS2 + 9)   /*229*/
#define REG_CAM2_NUM_OF_FRAME_HI    (OFFSET_START_ADDRESS2 + 10)  /*230*/
#define REG_CAM2_NUM_OF_FRAME_LO    (OFFSET_START_ADDRESS2 + 11)  /*231*/

#define CSIT_DIS    0
#define CSIT_EN     1

enum hw_fmt_list {
	HW_FORMAT_TYPE,
	HW_FORMAT_VAL,
	HW_FORMAT_LIST,
};

enum cis_id {
	CIS_ID_0,
	CIS_ID_1,
	CIS_ID_2,
};

static const struct sensor_reg_addr sensor_csit_reg_addr = {
};

#endif

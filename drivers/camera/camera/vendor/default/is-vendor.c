/*
* Samsung Exynos5 SoC series FIMC-IS driver
 *
 * exynos5 fimc-is vendor functions
 *
 * Copyright (c) 2011 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/slab.h>

#include "is-vendor.h"
#include "is-vendor-private.h"
#include "is-core.h"
#include "is-interface-library.h"
#include "is-device-sensor-peri.h"
#include <videodev2_exynos_camera.h>
#include "is-devicemgr.h"
#include "is-sysfs.h"
//#if IS_ENABLED(CONFIG_SEC_ABC) //telos_bringup
//#include <linux/sti/abc_common.h>
//#endif

static u32 sensor_id[SENSOR_POSITION_MAX];
static const char *sensor_name[SENSOR_POSITION_MAX];

static u32  ois_sensor_index;
static u32  aperture_sensor_index;
static bool check_hw_init;

void is_vendor_csi_stream_on(struct is_device_csi *csi)
{

}

void is_vendor_csi_stream_off(struct is_device_csi *csi)
{

}

void is_vendor_csi_err_handler(struct is_device_sensor *device)
{
#if IS_ENABLED(CONFIG_SEC_ABC)
	//sec_abc_send_event("MODULE=camera@WARN=mipi_overflow"); //telos_bringup
#endif
}

static struct is_vendor_interface_ops vendor_itf_ops = {
#if IS_ENABLED(CONFIG_SEC_ABC)
	//.sec_abc_send_event = sec_abc_send_event, //telos_bringup
#endif
};

int is_vendor_probe(struct is_vendor *vendor)
{
	int ret = 0, i;
	struct is_core *core;
	struct device_node *vendor_np;
	struct is_vendor_private *priv;

	core = container_of(vendor, struct is_core, vendor);
	snprintf(vendor->fw_path, sizeof(vendor->fw_path), "%s%s", IS_FW_DUMP_PATH, IS_FW);
	snprintf(vendor->request_fw_path, sizeof(vendor->request_fw_path), "%s", IS_FW);

	priv = (struct is_vendor_private *)pablo_zalloc(
					sizeof(struct is_vendor_private), GFP_KERNEL);
	if (!priv) {
		probe_err("failed to allocate vendor specific");
		return -ENOMEM;
	}

	vendor_np = of_get_child_by_name(core->pdev->dev.of_node, "vendor");
	if (vendor_np) {
		priv->use_manual_share_rsc =
			of_property_read_bool(vendor_np, "use_manual_share_rsc");
		if (!priv->use_manual_share_rsc)
			probe_info("use_manual_share_rsc not use(%d)\n",
				   priv->use_manual_share_rsc);
	}

	ret = is_create_sysfs();
	if (ret)
		probe_warn("failed to create sysfs");

	for (i = 0; i < SENSOR_POSITION_MAX; i++) {
		priv->sensor_id[i] = sensor_id[i];
		priv->sensor_name[i] = sensor_name[i];
	}

	priv->ois_sensor_index = ois_sensor_index;
	priv->aperture_sensor_index = aperture_sensor_index;

	vendor->private_data = priv;

	vendor->is_vendor_interface_ops = &vendor_itf_ops;

	return ret;
}

void is_vendor_remove(struct is_vendor *vendor)
{
	is_destroy_sysfs();
	pablo_free(vendor->private_data);
}

#ifdef MODULE
int is_vendor_driver_init(void)
{
	return 0;
}

int is_vendor_driver_exit(void)
{
	return 0;
}
#endif

int is_vendor_dt(struct device_node *np)
{
	int ret = 0, i;
	struct device_node *si_np;
	struct device_node *sn_np;
	char *dev_id;


	dev_id = __getname();
	if (!dev_id) {
		probe_err("failed to __getname");
		return -ENOMEM;
	}

	si_np = of_get_child_by_name(np, "sensor_id");
	if (si_np) {
		for (i = 0; i < SENSOR_POSITION_MAX; i++) {
			snprintf(dev_id, PATH_MAX, "%d", i);
			if (of_property_read_u32(si_np, dev_id, &sensor_id[i]))
				probe_warn("sensor_id[%d] read is skipped", i);
		}
	}

	sn_np = of_get_child_by_name(np, "sensor_name");
	if (sn_np) {
		for (i = 0; i < SENSOR_POSITION_MAX; i++) {
			snprintf(dev_id, PATH_MAX, "%d", i);
			if (of_property_read_string(sn_np, dev_id, &sensor_name[i]))
				probe_warn("sensor_name[%d] read is skipped", i);
		}
	}

	__putname(dev_id);

	ret = of_property_read_u32(np, "ois_sensor_index", &ois_sensor_index);
	if (ret)
		probe_err("ois_sensor_index read is fail(%d)", ret);

	ret = of_property_read_u32(np, "aperture_sensor_index", &aperture_sensor_index);
	if (ret)
		probe_err("aperture_sensor_index read is fail(%d)", ret);


	return ret;
}

int is_vendor_fw_prepare(struct is_vendor *vendor, u32 position)
{
	int ret = 0;

	return ret;
}

int is_vendor_fw_filp_open(struct is_vendor *vendor, struct file **fp, int bin_type)
{
	return FW_SKIP;
}

int is_vendor_preproc_fw_load(struct is_vendor *vendor)
{
	int ret = 0;

	return ret;
}

bool is_vendor_resource_is_locked(void)
{
	return false;
}

void is_vendor_resource_get(struct is_vendor *vendor, u32 rsc_type)
{

}

void is_vendor_resource_put(struct is_vendor *vendor, u32 rsc_type)
{

}

#if !defined(ENABLE_CAL_LOAD)
int is_vendor_cal_load(struct is_vendor *vendor,
	void *module_data)
{
	int ret = 0;

	return ret;
}
#else
#ifdef FLASH_CAL_DATA_ENABLE
static int is_led_cal_file_read(const char *file_name, const void *data, unsigned long size)
{
	int ret = 0;
#ifdef USE_KERNEL_VFS_READ_WRITE
	long fsize, nread;
	struct file *fp;

	fp = filp_open(file_name, O_RDONLY, 0);
	if (IS_ERR_OR_NULL(fp)) {
		ret = PTR_ERR(fp);
		err("file_open(%s) fail(%d)!!\n", file_name, ret);
		goto p_err;
	}

	fsize = fp->f_path.dentry->d_inode->i_size;

	nread = kernel_read(fp, data, size, &fp->f_pos);
	info("%s(): read to file(%s) size(%ld)\n", __func__, file_name, nread);
p_err:
	if (!IS_ERR_OR_NULL(fp))
		filp_close(fp, NULL);

#else
	err("not support %s due to kernel_read!", __func__);
	ret = -EINVAL;
#endif
	return ret;
}
#endif

int is_vendor_cal_load(struct is_vendor *vendor,
	void *module_data)
{
	struct is_core *core;
	struct is_module_enum *module = module_data;
	struct is_device_sensor *sensor;
	ulong cal_addr = 0;
	bool led_cal_en = false;
	struct is_eeprom *awb_eeprom;
	u32 awb_cal_sensor_id;
	u32 awb_cal_offset;
	u32 awb_cal_size;
	void *data;
#ifdef FLASH_CAL_DATA_ENABLE
	int ret = 0;
#endif

	core = container_of(vendor, struct is_core, vendor);
	sensor = v4l2_get_subdev_hostdata(module->subdev);

	cal_addr = core->resourcemgr.minfo.kvaddr_cal[module->position];
	if (!cal_addr) {
		err("%s, wrong cal address(0x%lx)\n", __func__, cal_addr);
		return -EINVAL;
	}

	if (!sensor->eeprom) {
		info("%s, NO EEPROM module", __func__);
		memset((void *)(cal_addr), 0xff, TOTAL_CAL_DATA_SIZE);
		return 0;
	}

	if (sensor->subdev_eeprom && sensor->eeprom->data) {
		memcpy((void *)(cal_addr), (void *)sensor->eeprom->data, sensor->eeprom->total_size);
	} else if (sensor->use_otp_cal) {
		memcpy((void *)(cal_addr), (void *)sensor->otp_cal_buf, sizeof(sensor->otp_cal_buf));
	} else {
		info("%s, not used EEPROM/OTP cal. skip", __func__);
		return 0;
	}

#ifdef FLASH_CAL_DATA_ENABLE
	ret = is_led_cal_file_read(IS_LED_CAL_DATA_PATH, (void *)(cal_addr + CALDATA_SIZE),
			LED_CAL_SIZE);
	if (ret) {
		/* if getting led_cal_data_file is failed, fill buf with 0xff */
		memset((void *)(cal_addr + CALDATA_SIZE), 0xff, LED_CAL_SIZE);
		warn("get led_cal_data fail\n");
	} else {
		led_cal_en = true;
	}
#else
	memset((void *)(cal_addr + CALDATA_SIZE), 0xff, LED_CAL_SIZE);
#endif
	info("LED_CAL data(%d) loading complete(led:%s): 0x%lx\n",
	     module->position, led_cal_en ? "EN" : "NA", cal_addr);

	awb_cal_sensor_id = sensor->eeprom->awb_cal_sensor_id;
	/* it doesn't need to get cal data itself  */
	if (awb_cal_sensor_id == module->sensor_id) {
		info("%s, Skip get AWB CAL data", __func__);
		return 0;
	}

	awb_eeprom = core->sensor[awb_cal_sensor_id].eeprom;
	if (!awb_eeprom) {
		info("%s, NO STANDARD AWB CAL EEPROM module", __func__);
		return 0;
	}

	data = (void *)awb_eeprom->data;
	awb_cal_offset = awb_eeprom->awb_cal_offset;
	awb_cal_size = awb_eeprom->awb_cal_size;
	memcpy((void *)(cal_addr + AWB_CAL_OFFSET), data + awb_cal_offset, awb_cal_size);
	info("%s, get AWB_CAL data from EEPROM of sensor[%d]", __func__, awb_cal_sensor_id);

	return 0;
}
#endif

int is_vendor_cal_verify(struct is_vendor *vendor,
	void *module_data)
{
	int ret = 0;

	return ret;
}

int is_vendor_module_sel(struct is_vendor *vendor, void *module_data)
{
	int ret = 0;

	return ret;
}

int is_vendor_module_del(struct is_vendor *vendor, void *module_data)
{
	int ret = 0;

	return ret;
}

int is_vendor_fw_sel(struct is_vendor *vendor)
{
	int ret = 0;

	return ret;
}

int is_vendor_setfile_sel(struct is_vendor *vendor,
	char *setfile_name,
	int position)
{
	if (!setfile_name)
		return -EINVAL;

	snprintf(vendor->setfile_path[position], sizeof(vendor->setfile_path[position]),
		"%s%s", IS_SETFILE_SDCARD_PATH, setfile_name);
	snprintf(vendor->request_setfile_path[position],
		sizeof(vendor->request_setfile_path[position]),
		"%s", setfile_name);

	return 0;
}

int is_vendor_sensor_gpio_on_sel(struct is_vendor *vendor, u32 scenario, u32 *gpio_scenario,
	void *module_data)
{
	int ret = 0;
	return ret;
}

int is_vendor_sensor_gpio_on(struct is_vendor *vendor, u32 scenario, u32 gpio_scenario
	, void *module_data)
{
	int ret = 0;
	return ret;
}

int is_vendor_preprocessor_gpio_off_sel(struct is_vendor *vendor, u32 scenario, u32 *gpio_scneario,
	void *module_data)
{
	int ret = 0;

	return ret;
}
PST_EXPORT_SYMBOL(is_vendor_preprocessor_gpio_off_sel);

int is_vendor_preprocessor_gpio_off(struct is_vendor *vendor, u32 scenario, u32 gpio_scenario)
{
	int ret = 0;

	return ret;
}

int is_vendor_sensor_gpio_off(struct is_vendor *vendor, u32 scenario, u32 gpio_scenario,
	void *module_data)
{
	int ret = 0;

	return ret;
}

void is_vendor_sensor_suspend(struct platform_device *pdev)
{
	return;
}

void is_vendor_resource_clean(struct is_core *core)
{
	return;
}

int is_vendor_vidioc_s_ctrl(struct is_video_ctx *vctx, struct v4l2_control *ctrl)
{
	int ret = 0;
	struct is_video *video;
	struct is_device_ischain *device;
	unsigned int value = 0;
	unsigned int captureIntent = 0;
	unsigned int captureCount = 0;
	struct is_group *head;
	unsigned long flags;

	FIMC_BUG(!vctx);
	FIMC_BUG(!GET_DEVICE_ISCHAIN(vctx));
	FIMC_BUG(!GET_VIDEO(vctx));
	FIMC_BUG(!ctrl);

	device = GET_DEVICE_ISCHAIN(vctx);
	video = GET_VIDEO(vctx);

	switch (ctrl->id) {
	case V4L2_CID_IS_INTENT:
		value = (unsigned int)ctrl->value;
		captureIntent = (value >> 16) & 0x0000FFFF;
		captureCount = value & 0x0000FFFF;

		head = GET_HEAD_GROUP_IN_DEVICE(IS_DEVICE_ISCHAIN, device->group[GROUP_SLOT_3AA]);
		if (!head) {
			mverr("[V4L2_CID_IS_INTENT] head is null", vctx, video);
			return -EINVAL;
		}

		spin_lock_irqsave(&head->slock_s_ctrl, flags);

		head->intent_ctl.captureIntent = captureIntent;
		head->intent_ctl.vendor_captureCount = captureCount;
		if (captureIntent == AA_CAPTURE_INTENT_STILL_CAPTURE_OIS_MULTI)
			head->remainCaptureIntentCount = 2 + CAPTURE_INTENT_RETRY_CNT;
		else
			head->remainCaptureIntentCount = 0 + CAPTURE_INTENT_RETRY_CNT;

		spin_unlock_irqrestore(&head->slock_s_ctrl, flags);

		mvinfo("s_ctrl intent(%d) count(%d) remainCaptureIntentCount(%d)\n",
			device, video, captureIntent, captureCount, head->remainCaptureIntentCount);
		break;
	default:
		mverr("unsupported ioctl(0x%X)", vctx, video, ctrl->id);
		ret = -EINVAL;
		break;
	}
	return ret;
}

int is_vendor_vidioc_g_ctrl(struct is_video_ctx *vctx,
	struct v4l2_control *ctrl)
{
	int ret = 0;

	switch (ctrl->id) {
	default:
		ret = -EINVAL;
		break;
	}

	return ret;
}

int is_vendor_vidioc_g_ext_ctrl(struct is_video_ctx *vctx,
	struct v4l2_ext_controls *ctrls)
{
	int ret = 0;
	int i;
	struct v4l2_ext_control *ext_ctrl;

	FIMC_BUG(!ctrls);

	for (i = 0; i < ctrls->count; i++) {
		ext_ctrl = (ctrls->controls + i);

		switch (ext_ctrl->id) {
		default:
			ret = -ENOIOCTLCMD;
			break;
		}
	}

	return ret;
}

int is_vendor_vidioc_s_ext_ctrl(struct is_video_ctx *vctx,
	struct v4l2_ext_controls *ctrls)
{
	int ret = 0;
	int i;
	struct v4l2_ext_control *ext_ctrl;

	FIMC_BUG(!ctrls);

	for (i = 0; i < ctrls->count; i++) {
		ext_ctrl = (ctrls->controls + i);

		switch (ext_ctrl->id) {
		default:
			ret = -EINVAL;
			break;
		}
	}

	return ret;
}

int is_vendor_ssx_video_s_ctrl(struct v4l2_control *ctrl,
	void *device_data)
{
	return 0;
}

int is_vendor_ssx_video_g_ctrl(struct v4l2_control *ctrl,
	void *device_data)
{
	int ret = 0;
	struct is_device_sensor *device;

	device = (struct is_device_sensor *)device_data;
	switch (ctrl->id) {
	case V4L2_CID_SENSOR_GET_CAL_SIZE:
		if (!device->eeprom) {
			minfo("%s, NO EEPROM module", device, __func__);
			ctrl->value = 0;
			goto p_err;
		}
		ctrl->value = device->eeprom->total_size;
		break;
	default:
		ret = -EINVAL;
		break;
	}

p_err:
	return ret;
}

int is_vendor_ssx_video_g_ext_ctrl(struct v4l2_ext_controls *ctrls,
	void *device_data)
{
	int ret = 0;
	int i;
	struct is_device_sensor *device;
	struct v4l2_ext_control *ext_ctrl;
	struct is_eeprom *eeprom;

	device = (struct is_device_sensor *)device_data;
	for (i = 0; i < ctrls->count; i++) {
		ext_ctrl = (ctrls->controls + i);

		switch (ext_ctrl->id) {
		case V4L2_CID_SENSOR_GET_CAL_DATA:
			eeprom = device->eeprom;
			if (!eeprom || !eeprom->data) {
				minfo("%s, EEPROM module or EEPROM data is NULL", device, __func__);
				goto p_err;
			}

			minfo("%s: SS%d cal size(%#x) sensor position(%d)\n", device,
				__func__, device->device_id, eeprom->total_size, device->position);

			ret = copy_to_user(ext_ctrl->ptr, (void *)eeprom->data, eeprom->total_size);
			if (ret) {
				err("fail to copy_to_user, ret(%d)\n", ret);
				goto p_err;
			}
			break;
		default:
			ret = -EINVAL;
			break;
		}
	}

p_err:
	return ret;
}

void is_vendor_sensor_s_input(struct is_vendor *vendor, u32 position)
{
	return;
}

bool is_vendor_check_remosaic_mode_change(struct is_frame *frame)
{
	return CHK_MODECHANGE_SCN(frame->shot->ctl.aa.captureIntent);
}

bool is_vendor_wdr_mode_on(void *cis_data)
{
	return false;
}
EXPORT_SYMBOL_GPL(is_vendor_wdr_mode_on);

bool is_vendor_enable_wdr(void *cis_data)
{
	return false;
}

int is_vendor_is_dualized(struct is_device_sensor *sensor, int pos)
{
	struct is_core *core;
	struct is_vendor_private *vendor_priv = NULL;

	core = sensor->private_data;
	vendor_priv = core->vendor.private_data;

	return vendor_priv->isDualized[pos];
}

void is_vendor_update_intent_ctrl(struct is_group *group, struct is_frame *frame)
{
	unsigned long flags;
	enum aa_capture_intent captureIntent;

	spin_lock_irqsave(&group->slock_s_ctrl, flags);

	captureIntent = group->intent_ctl.captureIntent;
	if (captureIntent == AA_CAPTURE_INTENT_CUSTOM)
		goto exit;

	if (group->remainCaptureIntentCount > 0) {
#if IS_ENABLED(CONFIG_NFI_SUPPORT)
		frame->shot->ctl.aa.vendor_nfiSensorMode =
			group->head->intent_ctl.vendor_nfiSensorMode;
#endif
		frame->shot->ctl.aa.captureIntent = captureIntent;
		frame->shot->ctl.aa.vendor_captureCount = group->intent_ctl.vendor_captureCount;
		frame->shot->ctl.aa.vendor_captureExposureTime =
			group->intent_ctl.vendor_captureExposureTime;
		frame->shot->ctl.aa.vendor_captureEV = group->intent_ctl.vendor_captureEV;
		frame->shot->ctl.aa.vendor_captureExtraInfo =
			group->intent_ctl.vendor_captureExtraInfo;

		if (group->intent_ctl.vendor_isoValue) {
			frame->shot->ctl.aa.vendor_isoMode = AA_ISOMODE_MANUAL;
			frame->shot->ctl.aa.vendor_isoValue = group->intent_ctl.vendor_isoValue;
			frame->shot->ctl.sensor.sensitivity = frame->shot->ctl.aa.vendor_isoValue;
		}

		if (group->intent_ctl.vendor_aeExtraMode)
			frame->shot->ctl.aa.vendor_aeExtraMode =
				group->intent_ctl.vendor_aeExtraMode;

		frame->shot->ctl.aa.aeMode = group->intent_ctl.aeMode;

		if (group->slot == GROUP_SLOT_PAF || group->slot == GROUP_SLOT_3AA) {
			memcpy(&(frame->shot->ctl.aa.vendor_multiFrameEvList),
			       &(group->intent_ctl.vendor_multiFrameEvList),
			       sizeof(group->intent_ctl.vendor_multiFrameEvList));
			memcpy(&(frame->shot->ctl.aa.vendor_multiFrameIsoList),
			       &(group->intent_ctl.vendor_multiFrameIsoList),
			       sizeof(group->intent_ctl.vendor_multiFrameIsoList));
			memcpy(&(frame->shot->ctl.aa.vendor_multiFrameExposureList),
			       &(group->intent_ctl.vendor_multiFrameExposureList),
			       sizeof(group->intent_ctl.vendor_multiFrameExposureList));
		}

		group->remainCaptureIntentCount--;
	} else {
#if IS_ENABLED(CONFIG_NFI_SUPPORT)
		group->head->intent_ctl.vendor_nfiSensorMode = 0;
#endif
		group->intent_ctl.captureIntent = AA_CAPTURE_INTENT_CUSTOM;
		group->intent_ctl.vendor_captureCount = 0;
		group->intent_ctl.vendor_captureExposureTime = 0;
		group->intent_ctl.vendor_captureEV = 0;
		group->intent_ctl.vendor_captureExtraInfo = 0;
		memset(&(group->intent_ctl.vendor_multiFrameEvList), 0,
		       sizeof(group->intent_ctl.vendor_multiFrameEvList));
		memset(&(group->intent_ctl.vendor_multiFrameIsoList), 0,
		       sizeof(group->intent_ctl.vendor_multiFrameIsoList));
		memset(&(group->intent_ctl.vendor_multiFrameExposureList), 0,
		       sizeof(group->intent_ctl.vendor_multiFrameExposureList));
		group->intent_ctl.vendor_isoValue = 0;
		group->intent_ctl.vendor_aeExtraMode = AA_AE_EXTRA_MODE_AUTO;
		group->intent_ctl.aeMode = 0;
	}

	info("[F%d]%s: intent(%d) count(%d) captureExposureTime(%d) remainCaptureIntentCount(%d)\n",
	     frame->fcount, __func__, frame->shot->ctl.aa.captureIntent,
	     frame->shot->ctl.aa.vendor_captureCount,
	     frame->shot->ctl.aa.vendor_captureExposureTime, group->remainCaptureIntentCount);

exit:
	spin_unlock_irqrestore(&group->slock_s_ctrl, flags);
}

void is_vendor_update_otf_data(struct is_group *group, struct is_frame *frame)
{
	/* Do nothing */
}

void is_vendor_s_ext_ctrl_capture_intent_info(struct is_group *head, struct capture_intent_info_t info)
{
	unsigned long flags;

	spin_lock_irqsave(&head->slock_s_ctrl, flags);

	head->intent_ctl.captureIntent = info.captureIntent;
	head->intent_ctl.vendor_captureCount = info.captureCount;
	head->intent_ctl.vendor_captureEV = info.captureEV;
	head->intent_ctl.vendor_captureExtraInfo = info.captureExtraInfo;
	if (info.captureIso)
		head->intent_ctl.vendor_isoValue = info.captureIso;

	if (info.captureAeExtraMode)
		head->intent_ctl.vendor_aeExtraMode = info.captureAeExtraMode;

	if (info.captureAeMode)
		head->intent_ctl.aeMode = info.captureAeMode;

	memcpy(&(head->intent_ctl.vendor_multiFrameEvList), &(info.captureMultiEVList),
		sizeof(info.captureMultiEVList));
	memcpy(&(head->intent_ctl.vendor_multiFrameIsoList), &(info.captureMultiIsoList),
		sizeof(info.captureMultiIsoList));
	memcpy(&(head->intent_ctl.vendor_multiFrameExposureList), &(info.CaptureMultiExposureList),
		sizeof(info.CaptureMultiExposureList));

	switch (info.captureIntent) {
	case AA_CAPTURE_INTENT_STILL_CAPTURE_OIS_MULTI:
	case AA_CAPTURE_INTENT_STILL_CAPTURE_EXECUTOR_NIGHT_SHOT:
		head->remainCaptureIntentCount = 3 + CAPTURE_INTENT_RETRY_CNT;
		break;
	case AA_CAPTURE_INTENT_STILL_CAPTURE_REPEATED_MULTI_FRAME_LIST:
		head->remainCaptureIntentCount = 2 + CAPTURE_INTENT_RETRY_CNT;
		break;
	default:
		head->remainCaptureIntentCount = 1 + CAPTURE_INTENT_RETRY_CNT;
		break;
	}
	spin_unlock_irqrestore(&head->slock_s_ctrl, flags);
}

int is_vendor_notify_hal_init(int mode, struct is_device_sensor *sensor)
{
	int ret = 0;
	struct is_core *core = is_get_is_core();

	if (!check_hw_init) {
		if (IS_ENABLED(USE_CAMERA_SENSOR_RETENTION)) {
			ret = is_sensor_prepare_retention(&core->sensor[0], SENSOR_POSITION_REAR);
			if (ret)
				return ret;
		}
		check_hw_init = true;
	}

	return ret;
}
EXPORT_SYMBOL_GPL(is_vendor_notify_hal_init);

int is_vendor_set_campool_heap_size(int size)
{
	info("[%s] size[%d]\n", __func__, size);

	return 0;
}

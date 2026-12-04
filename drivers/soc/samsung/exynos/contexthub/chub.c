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

#include <linux/kernel.h>
#include <linux/delay.h>
#include <linux/module.h>
#include <linux/iio/iio.h>
#include <linux/platform_device.h>
#include <linux/panic_notifier.h>
#include <linux/slab.h>
#include <linux/mod_devicetable.h>
#if IS_ENABLED(CONFIG_EXYNOS_ITMON) || IS_ENABLED(CONFIG_EXYNOS_ITMON_V2)
#include <soc/samsung/exynos/exynos-itmon.h>
#endif
#include "chub.h"
#include "ipc.h"
#include "main.h"
#include "log.h"
#include "mailbox.h"
#include "mailbox_chub.h"
#include "debug.h"
#include "chre.h"

#if IS_ENABLED(CONFIG_SHUB)
#include "chub_shub.h"
#endif

int contexthub_get_sensortype(struct device *dev, char *buf)
{
	struct nanohub_ipc_data *ipc_data;
	struct chub_bootargs *map;
	struct sensor_map *sensor_map;
	struct sensor_map_pack *pack;

	if (!dev)
		return -EFAULT;

	ipc_data = dev_get_drvdata(dev);

	if (!ipc_data)
		return -EFAULT;

	if (ipc_data->requirement.multi_os && !contexthub_get_os_num())
		return -ENODEV;

	map = (struct chub_bootargs *)(ipc_data->iomem.sram + BOOTARGS_OFFSET);
	sensor_map = (struct sensor_map *)(ipc_data->iomem.sram + map->sensor_map_offset);
	pack = (struct sensor_map_pack *)buf;

	pack->num_os = contexthub_get_os_num();
	if (sensor_map)
		memcpy_fromio(&pack->sensormap, sensor_map, sizeof(struct sensor_map));

	return sizeof(struct sensor_map_pack);
}

static int contexthub_suspend(struct device *dev)
{
#ifdef CONFIG_SENSOR_DRV
	struct iio_dev *iio_dev;
#endif
	struct nanohub_ipc_data *ipc_data;
	int ret = 0;

	ipc_data = dev_get_drvdata(dev);
	if (atomic_read(&ipc_data->atomic.chub_status) == CHUB_ST_NO_POWER) {
		nanohub_info("%s skip\n", __func__);
		return 0;
	}

	nanohub_info("%s\n", __func__);

#ifdef CONFIG_SENSOR_DRV
	iio_dev = ipc_data->data.iio_dev;
	ret = nanohub_suspend(iio_dev);
	if (ret)
		return ret;
#endif

	ret = log_suspend(ipc_data);

	mailboxSetSharedReg(MAILBOX_CHUB, SR_AP_STAT, AP_SUSPEND);
	mailboxSetInterrupt(MAILBOX_CHUB, (1 << IPC_INT_ALIVE));

	return ret;
}

static int contexthub_prepare(struct device *dev)
{
	struct nanohub_ipc_data *ipc = dev_get_drvdata(dev);

	if (atomic_read(&ipc->atomic.chub_status) == CHUB_ST_NO_POWER) {
		nanohub_info("%s : F/W status(%d) is not powered on. skip next action\n",
					__func__, atomic_read(&ipc->atomic.chub_status));
		return 0;
	}

	mailboxSetSharedReg(MAILBOX_CHUB, SR_AP_STAT, AP_PREPARE);
	mailboxSetInterrupt(MAILBOX_CHUB, (1 << IPC_INT_ALIVE));

	return 0;
}

static int contexthub_suspend_noirq(struct device *dev)
{
	struct nanohub_ipc_data *ipc_data;

	ipc_data = dev_get_drvdata(dev);
	if (atomic_read(&ipc_data->atomic.chub_status) == CHUB_ST_NO_POWER) {
		nanohub_info("%s skip\n", __func__);
		return 0;
	}

	nanohub_info("%s\n", __func__);

	mailboxSetSharedReg(MAILBOX_CHUB, SR_AP_STAT, AP_SUSPEND_NOIRQ);
	mailboxSetInterrupt(MAILBOX_CHUB, (1 << IPC_INT_ALIVE));

	return 0;
}

int contexthub_alive_check(struct device *dev)
{
	struct nanohub_ipc_data *ipc_data = dev_get_drvdata(dev);
	int timeout = 500;
	int ret;

	nanohub_info("chub alive check!\n");
	atomic_set(&ipc_data->chub_alive.flag, 0);
	mailboxSetSharedReg(MAILBOX_CHUB, SR_AP_STAT, AP_ALIVE_CHECK);
	mailboxSetInterrupt(MAILBOX_CHUB, (1 << IPC_INT_ALIVE));

	ret = wait_event_interruptible_timeout(ipc_data->chub_alive.wq,
			atomic_read(&ipc_data->chub_alive.flag), msecs_to_jiffies(timeout));

	if (ret > 0)
		nanohub_info("chub is alive\n");
	else
		nanohub_err("chub is not alive\n");

	return atomic_read(&ipc_data->chub_alive.flag);
}

static int contexthub_resume_noirq(struct device *dev)
{
	int cnt = 100;
	unsigned int intStat;
	struct nanohub_ipc_data *ipc_data;

	ipc_data = dev_get_drvdata(dev);
	if (atomic_read(&ipc_data->atomic.chub_status) == CHUB_ST_NO_POWER) {
		nanohub_info("%s skip\n", __func__);
		return 0;
	}

	nanohub_info("%s\n", __func__);

	//mask mailbox interrupt
	mailboxSetInterruptMask(MAILBOX_CHUB, (1 << IPC_INT_ALIVE));

	//set interrupt
	mailboxSetSharedReg(MAILBOX_CHUB, SR_AP_STAT, AP_RESUME_NOIRQ);
	mailboxSetInterrupt(MAILBOX_CHUB, (1 << IPC_INT_ALIVE));

	//check alive ack
	while(cnt) {
		intStat = mailboxGetIntStat(MAILBOX_CHUB);

		if (intStat & (1 << IPC_INT_ALIVE)) {
			nanohub_info("chub is alive\n");
			mailboxClearInterrupt(MAILBOX_CHUB, (1 << IPC_INT_ALIVE));
			break;
		}

		udelay(500);
		cnt--;
	}

	//unmask mailbox interrupt
	mailboxClearInterruptMask(MAILBOX_CHUB, (1 << IPC_INT_ALIVE));

	if (!cnt) {
		nanohub_err("chub is not alive\n");
		return -1;
	}

	return 0;
}

static int contexthub_resume(struct device *dev)
{
#ifdef CONFIG_SENSOR_DRV
	struct iio_dev *iio_dev;
#endif
	struct nanohub_ipc_data *ipc_data;
	int ret = 0;

	ipc_data = dev_get_drvdata(dev);
	if (atomic_read(&ipc_data->atomic.chub_status) == CHUB_ST_NO_POWER) {
		nanohub_info("%s skip\n", __func__);
		return 0;
	}

	nanohub_info("%s\n", __func__);

	mailboxSetSharedReg(MAILBOX_CHUB, SR_AP_STAT, AP_RESUME);
	mailboxSetInterrupt(MAILBOX_CHUB, (1 << IPC_INT_ALIVE));

#ifdef CONFIG_SENSOR_DRV
	iio_dev = ipc_data->data.iio_dev;
	ret = nanohub_resume(iio_dev);
#endif

	return ret;
}

static void contexthub_complete(struct device *dev)
{
	struct nanohub_ipc_data *ipc = dev_get_drvdata(dev);

	if (atomic_read(&ipc->atomic.chub_status) == CHUB_ST_NO_POWER) {
		nanohub_info("%s : F/W status (%d) is not powered on. skip next action.\n",
					__func__, atomic_read(&ipc->atomic.chub_status));

		return;
	}

	mailboxSetSharedReg(MAILBOX_CHUB, SR_AP_STAT, AP_COMPLETE);
	mailboxSetInterrupt(MAILBOX_CHUB, (1 << IPC_INT_ALIVE));
}

static int nanohub_ipc_open(void *data)
{
	//init rx buffer
	struct nanohub_ipc_data *ipc_data = data;
	struct nanohub_comms *comms = &ipc_data->data.comms;

	comms->rx_len_1st = 0;
	comms->rx_len_2nd = 0;
	atomic_set(&comms->rx_cnt, 0);

	return 0;
}
static void nanohub_ipc_close(void *data)
{
	//do nothing
}

int nanohub_ipc_write(void *data, uint8_t *tx, int length, int timeout)
{
	int ret;

	ret = ipcTxData(tx, length, IPC_EVT_DATA, true);
	if (ret) {
		nanohub_err("ipcTxData fail! ret:%d, length:%d\n", ret, length);
		return 0; /* return 0 when tx fails */
	}

	return length;
}

int nanohub_ipc_read(void *data, uint8_t *rx, int max_length, int timeout)
{
	struct nanohub_ipc_data *ipc_data = data;
	struct nanohub_comms *comms = &ipc_data->data.comms;
	int ret = 0;

	nanohub_debug("%s: %d: read wait\n", __func__, __LINE__);
	ret = wait_event_interruptible_timeout(comms->rx_wait,
			atomic_read(&comms->rx_cnt),
			msecs_to_jiffies(10));

	if (!ret) {
		nanohub_err("read wait timeout!\n");
		return ERROR_NACK;
	}

	atomic_dec(&comms->rx_cnt);

	if (comms->rx_len_1st) {
		nanohub_debug("%s: %d: read 1st\n", __func__, __LINE__);
		memcpy(rx, comms->rx_buffer_1st, comms->rx_len_1st);
		ret = comms->rx_len_1st;
		comms->rx_len_1st = 0;
	} else if (comms->rx_len_2nd) {
		nanohub_debug("%s: %d: read 2nd\n", __func__, __LINE__);
		memcpy(rx, comms->rx_buffer_2nd, comms->rx_len_2nd);
		ret = comms->rx_len_2nd;
		comms->rx_len_2nd = 0;
	}

	return ret;
}

void nanohub_ipc_comms_init(struct nanohub_ipc_data *ipc_data)
{
	struct nanohub_comms *comms = &ipc_data->data.comms;

	comms->seq = 1; /* must intialize to non-zero */
	comms->timeout_ack = 128;
	comms->timeout_reply = 512;
	comms->open = nanohub_ipc_open;
	comms->close = nanohub_ipc_close;
	comms->write = nanohub_ipc_write;
	comms->read = nanohub_ipc_read;

	comms->rx_buffer_1st = kmalloc(SZ_128K, GFP_KERNEL | GFP_DMA);
	if (!comms->rx_buffer_1st) {
		nanohub_err("rx_buffer_1st kmalloc fail\n");
		return;
	}
	comms->rx_len_1st = 0;
	comms->rx_buffer_2nd = kmalloc(SZ_128K, GFP_KERNEL | GFP_DMA);
	if (!comms->rx_buffer_2nd) {
		nanohub_err("rx_buffer_2nd kmalloc fail\n");
		return;
	}
	comms->rx_len_2nd = 0;
	init_waitqueue_head(&comms->rx_wait);
	atomic_set(&comms->rx_cnt, 0);
}

void ipc_callback(void *cookie, void *buf, uint32_t len)
{
	struct nanohub_ipc_data *ipc_data = cookie;
	struct nanohub_comms *comms = &ipc_data->data.comms;

	if (comms->rx_len_1st == 0) {
		nanohub_debug("%s: %d: 1nd\n", __func__, __LINE__);
		memcpy(comms->rx_buffer_1st, buf, len);
		comms->rx_len_1st = len;
	} else if (comms->rx_len_2nd == 0) {
		nanohub_debug("%s: %d: 2nd\n", __func__, __LINE__);
		memcpy(comms->rx_buffer_2nd, buf, len);
		comms->rx_len_2nd = len;
	} else {
		nanohub_err("%s: %d: too much data from chub\n", __func__, __LINE__);
		return;
	}

	atomic_inc(&comms->rx_cnt);
	nanohub_debug("%s: %d: rx_cnt%d\n", __func__, __LINE__, atomic_read(&comms->rx_cnt));
	wake_up_interruptible_sync(&comms->rx_wait);
}

int contexthub_hw_reset(struct device *dev, unsigned int reason)
{
	struct nanohub_ipc_data *ipc_data;
	int ret = 0;

	ipc_data = dev_get_drvdata(dev);

	if (reason >= RESET_MAX)
		return -EINVAL;

	nanohub_info("contexthub_hw_reset reason: %s \n",
			reset_reason_str[reason]);

	atomic_or(1 << reason, &ipc_data->debug.reason);
	schedule_work(&ipc_data->debug.debug_work);

	nanohub_info("contexthub_hw_reset Done\n");

	return ret;
}

static int contexthub_panic_handler(struct notifier_block *nb,
		unsigned long action, void *data)
{
	struct nanohub_ipc_data *ipc_data = container_of(nb, struct nanohub_ipc_data, notifier.panic);

	nanohub_info("contexthub_panic_handler\n");
	contexthub_dump_sram(ipc_data);

	return NOTIFY_OK;
}
#if IS_ENABLED(CONFIG_EXYNOS_ITMON) || IS_ENABLED(CONFIG_EXYNOS_ITMON_V2)

static int contexthub_itmon_handler(struct notifier_block *nb,
					unsigned long action, void *data)
{
	struct nanohub_ipc_data *ipc_data = container_of(nb, struct nanohub_ipc_data, notifier.itmon);
	struct itmon_notifier *itmon_data = data;

	nanohub_info("contexthub_itmon_handler\n");

	if (itmon_data && itmon_data->master &&
			strstr(itmon_data->master, "CHUB"))
	{
		nanohub_info("chub(%s) itmon detected: action:%lu!!\n",
				itmon_data->master, action);

		atomic_or(1 << RESET_ITMON, &ipc_data->debug.reason);
		schedule_work(&ipc_data->debug.debug_work);

		return ITMON_SKIP_MASK;
	}

	return NOTIFY_OK;
}

#endif

static struct contexthub_notifi_info contexthub_noti[MAX_CHUB_NOTI];

#ifdef CONFIG_SENSOR_DRV
static int contexthub_notifier(struct contexthub_notifier_block *nb)
{
	nanohub_info("%s called!: subsys:%s, start_off:%x, end_off:%x\n",
			 __func__, nb->subsystem, nb->start_off, nb->end_off);
	return 0;
}
#endif

const char* chub_state_str[CHUB_FW_ST_MAX] = {
	"CHUB_FW_ST_INIT",
	"CHUB_FW_ST_INVAL",
	"CHUB_FW_ST_POWERON",
	"CHUB_FW_ST_FAULT",
	"CHUB_FW_ST_OFF",
	"CHUB_FW_ST_ON",
};

int contexthub_notifier_call(struct nanohub_ipc_data *ipc_data,
			     enum CHUB_STATE state)
{
	int ret = 0;
	int i;

	if (!ipc_data) {
		nanohub_err("%s: Invalid ipc_data address\n", __func__);
		return -1;
	}

	if (state < 0 || state >= CHUB_FW_ST_MAX) {
		nanohub_err("%s: Invalid enum value: %d\n", __func__, state);
		return -1;
	}

	nanohub_info("%s enters: state:%s\n", __func__, chub_state_str[state]);
	for (i = 0; i < MAX_CHUB_NOTI; i++) {
		if (!contexthub_noti[i].inUse)
			continue;

		contexthub_noti[i].nb->state = state;
		ret = contexthub_noti[i].nb->notifier_call(contexthub_noti[i].nb);
		if (ret)
			nanohub_info(
					"%s %s fails to notifier ret[%x]\n",
					__func__, contexthub_noti[i].nb->subsystem, ret);

	}

	return 0;
}

int contexthub_notifier_register(struct contexthub_notifier_block *nb)
{
	int index;

	if (!nb) {
		nanohub_err("%s: subsystem notifier block is NULL pointer\n",
		       __func__);
		return -EINVAL;
	}
	if (!nb->subsystem || !nb->notifier_call) {
		nanohub_err("%s: subsystem is NULL pointer\n", __func__);
		return -EINVAL;
	}

	for (index = 0; index < MAX_CHUB_NOTI; index++) {
		if (contexthub_noti[index].nb == nb && contexthub_noti[index].inUse) {
			nanohub_err("%s: subsystem is already registered\n", __func__);
			return -EINVAL;
		}
	}

	for (index = 0; index < MAX_CHUB_NOTI; index++) {
		if (!contexthub_noti[index].inUse)
			break;
	}

	if (index >= MAX_CHUB_NOTI) {
		nanohub_err("%s: subsystem notifier is full\n", __func__);
		return -EINVAL;
	}

	nb->start_off = 0;
	nb->end_off = 0;
	contexthub_noti[index].nb = nb;
	contexthub_noti[index].inUse = true;
	nanohub_info("%s: (%s) register successful!\n", __func__, nb->subsystem);
	return 0;
}
EXPORT_SYMBOL(contexthub_notifier_register);


int contexthub_notifier_unregister(struct contexthub_notifier_block *nb)
{
	int index;

	if (!nb) {
		nanohub_err("%s: subsystem notifier block is NULL pointer\n",
					__func__);
		return -EINVAL;
	}

	for (index = 0; index < MAX_CHUB_NOTI; index++) {
		if (contexthub_noti[index].nb == nb)
			break;
	}

	if (index >= MAX_CHUB_NOTI) {
		nanohub_err("%s: there is no %s notifier registered\n",
					nb->subsystem, __func__);
		return -EINVAL;
	}

	contexthub_noti[index].nb = NULL;
	contexthub_noti[index].inUse = false;
	nanohub_info("%s: (%s) unregistered\n", __func__, nb->subsystem);
	return 0;
}
EXPORT_SYMBOL(contexthub_notifier_unregister);


#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
static int contexthub_s2mpu_notifier(struct s2mpu_notifier_block *nb,
				     struct s2mpu_notifier_info *nb_data)
{
	struct nanohub_ipc_data *ipc_data =
	    container_of(nb, struct nanohub_ipc_data, notifier.s2mpu_nb);
	struct s2mpu_notifier_info *s2mpu_data = nb_data;

	(void)s2mpu_data;

	nanohub_info("nanohub: %s called!\n", __func__);
	atomic_or(1 << RESET_S2MPU, &ipc_data->debug.reason);
	schedule_work(&ipc_data->debug.debug_work);
	return S2MPU_NOTIFY_OK;
}

static void contexthub_register_s2mpu_notifier(struct nanohub_ipc_data *ipc_data)
{
	ipc_data->notifier.s2mpu_nb.notifier_call = contexthub_s2mpu_notifier;
	ipc_data->notifier.s2mpu_nb.subsystem = "CHUB";
	exynos_s2mpu_notifier_call_register(&ipc_data->notifier.s2mpu_nb);
}
#endif // IS_ENABLED(CONFIG_EXYNOS_S2MPU)

static int contexthub_ipc_probe(struct platform_device *pdev)
{
	struct nanohub_ipc_data *ipc_data = NULL;
#ifdef CONFIG_SENSOR_DRV
	struct iio_dev *iio_dev;
#endif
	int ret;

#ifdef CONFIG_SENSOR_DRV
	iio_dev = iio_device_alloc(&pdev->dev, (int)(sizeof(struct nanohub_ipc_data)));
	iio_dev = nanohub_probe(&pdev->dev, iio_dev);

	if (IS_ERR(iio_dev))
		return PTR_ERR(iio_dev);

	ipc_data = iio_priv(iio_dev);
#else
#endif

#if IS_ENABLED(CONFIG_SHUB)
	ipc_data = kzalloc(sizeof(*ipc_data), GFP_KERNEL);
	if (!ipc_data)
		return -ENOMEM;
#endif

	dev_set_drvdata(&pdev->dev, ipc_data);
	ipc_data->device = pdev;

	//rt_log init
	rt_log_init();

	//power on and boot
	ret = contexthub_boot_prepare(pdev);
	if (ret) {
		nanohub_err("contexthub_boot_prepare failed\n");
		return ret;
	}

	//debug init
	contexthub_debug_init(ipc_data);

	//register notifier call
	/* panic notifier */
	ipc_data->notifier.panic.notifier_call = contexthub_panic_handler;
	atomic_notifier_chain_register(&panic_notifier_list, &ipc_data->notifier.panic);

#if IS_ENABLED(CONFIG_EXYNOS_ITMON) || IS_ENABLED(CONFIG_EXYNOS_ITMON_V2)
	/* ITMON notifier */
	ipc_data->notifier.itmon.notifier_call = contexthub_itmon_handler;
	itmon_notifier_chain_register(&ipc_data->notifier.itmon);
#endif
#if IS_ENABLED(CONFIG_EXYNOS_S2MPU)
	contexthub_register_s2mpu_notifier(ipc_data);
#endif

#ifdef CONFIG_SENSOR_DRV
	/* chub power & reset notifier */
	ipc_data->notifier.chub.subsystem = "CHUB";
	ipc_data->notifier.chub.notifier_call = contexthub_notifier;
	contexthub_notifier_register(&ipc_data->notifier.chub);
#endif

#if IS_ENABLED(CONFIG_SHUB)
	set_contexthub_info(ipc_data);
#endif

	return 0;
}

static void contexthub_ipc_remove(struct platform_device *pdev)
{
#ifdef CONFIG_SENSOR_DRV
	struct iio_dev *iio_dev;
	struct nanohub_ipc_data *ipc_data;

	ipc_data = dev_get_drvdata(&pdev->dev);
	iio_dev = ipc_data->data.iio_dev;

	nanohub_remove(iio_dev);
#endif
}

static const struct dev_pm_ops contexthub_pm_ops = {
#if IS_ENABLED(CONFIG_SHUB)
	.prepare = contexthub_prepare,
#endif
	.suspend = contexthub_suspend,
	.suspend_noirq = contexthub_suspend_noirq,
	.resume_noirq = contexthub_resume_noirq,
	.resume = contexthub_resume,
	.complete = contexthub_complete,
};

static const struct of_device_id nanohub_ipc_match[] = {
	{.compatible = "samsung,exynos-nanohub"},
	{},
};

static struct platform_driver nanohub_ipc_driver = {
	.driver = {
		.name = "nanohub",
		.owner = THIS_MODULE,
		.of_match_table = nanohub_ipc_match,
		.pm = &contexthub_pm_ops,
	},
	.probe = contexthub_ipc_probe,
	.remove = contexthub_ipc_remove,
};

int contexthub_init(void)
{
#ifdef CONFIG_SENSOR_DRV
	nanohub_init();
#endif
	chre_init();
	return platform_driver_register(&nanohub_ipc_driver);
}

static void contexthub_cleanup(void)
{
#ifdef CONFIG_SENSOR_DRV
	nanohub_cleanup();
#endif
	chre_exit();
	platform_driver_unregister(&nanohub_ipc_driver);
	ipcClose();
}

module_init(contexthub_init);
module_exit(contexthub_cleanup);

MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("Exynos contexthub ipc Driver");
MODULE_AUTHOR("Sukmin Kang <sukmin.kang@samsung.com>");

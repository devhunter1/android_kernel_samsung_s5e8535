/****************************************************************************
 *
 * Copyright (c) 2020 Samsung Electronics Co., Ltd. All rights reserved
 *
 * Bluetooth Quality of Service
 *
 ****************************************************************************/
#include <linux/types.h>
#include <linux/poll.h>
#include <linux/slab.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/kthread.h>
#include <linux/proc_fs.h>
#include <linux/moduleparam.h>
#include <asm/io.h>
#include <asm/termios.h>
#include <linux/delay.h>
#include <linux/seq_file.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/version.h>

#include "scsc_mx_module.h"
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 4, 0))
#include <soc/samsung/exynos_pm_qos.h>
#include IN_SCSC_INC(scsc_wakelock.h)
#else
#include <linux/wakelock.h>
#endif
#include IN_SCSC_INC(scsc_mx.h)
#include IN_SCSC_INC(scsc_mifram.h)
#include IN_SCSC_INC(scsc_logring.h)

#include "scsc_bt_priv.h"

#ifdef CONFIG_SCSC_QOS

#define SCSC_BT_QOS_LOW_LEVEL 1
#define SCSC_BT_QOS_MED_LEVEL 1
#define SCSC_BT_QOS_HIGH_LEVEL 1
#define SCSC_BT_QOS_TIMEOUT 400 /* in milisecounds */

#define SCSC_BT_QOS_LEVEL_EVT_INC 3
#define SCSC_BT_QOS_LOW_EVT_LEVEL SCSC_BT_QOS_LOW_LEVEL
#define SCSC_BT_QOS_MED_EVT_LEVEL (SCSC_BT_QOS_MED_LEVEL + SCSC_BT_QOS_LEVEL_EVT_INC)
#define SCSC_BT_QOS_HIGH_EVT_LEVEL (SCSC_BT_QOS_HIGH_LEVEL + SCSC_BT_QOS_LEVEL_EVT_INC)

/* QoS level set
 * scsc_bt_qos_low_level, scsc_bt_qos_medium_level, scsc_bt_qos_high_level
 *
 * This QoS level set can be overwritten by scsc_bt_qos_platform_prob() on
 * kernel booting. Also, each value can be changed by writing module parameter
 * on runtime.
 */
static uint32_t scsc_bt_qos_low_level = SCSC_BT_QOS_LOW_LEVEL;
static uint32_t scsc_bt_qos_medium_level = SCSC_BT_QOS_MED_LEVEL;
static uint32_t scsc_bt_qos_high_level = SCSC_BT_QOS_HIGH_LEVEL;
static uint32_t scsc_bt_qos_timeout = SCSC_BT_QOS_TIMEOUT;

module_param(scsc_bt_qos_low_level, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(scsc_bt_qos_low_level,
		"Number of outstanding packets which triggers QoS low level");
module_param(scsc_bt_qos_medium_level, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(scsc_bt_qos_medium_level,
		"Number of outstanding packets which triggers QoS medium level");
module_param(scsc_bt_qos_high_level, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(scsc_bt_qos_high_level,
		"Number of outstanding packets which triggers QoS high level");
module_param(scsc_bt_qos_timeout, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(scsc_bt_qos_timeout,
		"Period of time which is used to disable QoS level ");

static uint scsc_bt_qos_evt_level[] = {SCSC_BT_QOS_LOW_EVT_LEVEL,
					SCSC_BT_QOS_MED_EVT_LEVEL,
					SCSC_BT_QOS_HIGH_EVT_LEVEL};
module_param_array(scsc_bt_qos_evt_level, uint, NULL, 0644);
MODULE_PARM_DESC(scsc_bt_qos_evt_level, "scsc_bt_qos_event_level to apply Min/Med/Max QoS");

static void scsc_bt_qos_update_work(struct work_struct *data)
{
	struct scsc_qos_service *qos_service;
	struct delayed_work *work = to_delayed_work(data);
	qos_service = container_of(work, struct scsc_qos_service, update_work);

	mutex_lock(&qos_service->lock);
	if (qos_service->enabled &&
	    qos_service->pending_state != qos_service->current_state) {
		qos_service->current_state = qos_service->pending_state;
		SCSC_TAG_DEBUG(BT_COMMON, "QoS update (State: %d)\n",
			       (uint8_t)qos_service->current_state);
		scsc_service_pm_qos_update_request(qos_service->service,
						   qos_service->current_state);
	}
	mutex_unlock(&qos_service->lock);
}

static void scsc_bt_qos_disable_work(struct work_struct *data)
{
	struct scsc_qos_service *qos_service;
	struct delayed_work *work = to_delayed_work(data);
	qos_service = container_of(work, struct scsc_qos_service, disable_work);

	mutex_lock(&qos_service->lock);
	if (qos_service->enabled && qos_service->disabling) {
		qos_service->current_state = SCSC_QOS_DISABLED;
		qos_service->disabling = false;
		SCSC_TAG_DEBUG(BT_COMMON, "QoS disable (State: %d)\n",
			       (uint8_t)qos_service->current_state);
		scsc_service_pm_qos_update_request(qos_service->service,
						   qos_service->current_state);
	}
	mutex_unlock(&qos_service->lock);
}

static void scsc_bt_qos_get_state(enum scsc_qos_config *next_state,
				uint32_t evt_packets_nr,
				uint32_t acl_packets_nr)
{
	if (acl_packets_nr >= scsc_bt_qos_high_level || evt_packets_nr >= scsc_bt_qos_evt_level[2])
		*next_state = SCSC_QOS_MAX;
	else if (acl_packets_nr >= scsc_bt_qos_medium_level || evt_packets_nr >= scsc_bt_qos_evt_level[1])
		*next_state = SCSC_QOS_MED;
	else if (acl_packets_nr >= scsc_bt_qos_low_level || evt_packets_nr >= scsc_bt_qos_evt_level[0])
		*next_state = SCSC_QOS_MIN;
}

void scsc_bt_qos_update(struct scsc_qos_service *qos_service,
			uint32_t number_of_outstanding_hci_events,
			uint32_t number_of_outstanding_acl_packets)
{
	enum scsc_qos_config next_state = SCSC_QOS_DISABLED;

	if (qos_service == NULL || !qos_service->enabled)
		return;

	scsc_bt_qos_get_state(&next_state,
			number_of_outstanding_hci_events,
			number_of_outstanding_acl_packets);

	mutex_lock(&qos_service->lock);
	if (!qos_service->enabled) {
		mutex_unlock(&qos_service->lock);
		return;
	}
	if ((qos_service->disabling || next_state != qos_service->current_state) &&
	    next_state != SCSC_QOS_DISABLED) {
		/* Update PM QoS settings without delay */
		if (next_state > qos_service->current_state ||
			next_state > qos_service->pending_state) {
			qos_service->pending_state = next_state;
			qos_service->disabling = false;
			mod_delayed_work(system_wq, &qos_service->update_work, 0);
		} else if (next_state < qos_service->current_state &&
				next_state < qos_service->pending_state) {
			qos_service->pending_state = next_state;
			qos_service->disabling = false;
			mod_delayed_work(system_wq, &qos_service->update_work,
					 msecs_to_jiffies(scsc_bt_qos_timeout));
		}
	} else if (qos_service->current_state != SCSC_QOS_DISABLED &&
		   next_state == SCSC_QOS_DISABLED) {
		/* Disable PM QoS settings with delay */
		qos_service->disabling = true;
		mod_delayed_work(system_wq, &qos_service->disable_work,
				 msecs_to_jiffies(scsc_bt_qos_timeout));
	}
	mutex_unlock(&qos_service->lock);
}

void scsc_bt_qos_service_stop(struct scsc_qos_service *qos_service)
{
	if (qos_service == NULL)
		return;

	/* Ensure no crossing of work and stop */
	mutex_lock(&qos_service->lock);
	qos_service->enabled = false;
	mutex_unlock(&qos_service->lock);
	cancel_delayed_work_sync(&qos_service->update_work);
	cancel_delayed_work_sync(&qos_service->disable_work);
	scsc_service_pm_qos_remove_request(qos_service->service);

	mutex_destroy(&qos_service->lock);
	kfree(qos_service);
	SCSC_TAG_INFO(BT_COMMON, "QoS stop done!\n");
}

struct scsc_qos_service *scsc_bt_qos_service_start(struct scsc_service *service)
{
	int err = 0;
	struct scsc_qos_service *qos_service;

	if (service == NULL)
		return NULL;

	qos_service = kzalloc(sizeof(struct scsc_qos_service), GFP_KERNEL);
	if (qos_service == NULL) {
		SCSC_TAG_ERR(BT_COMMON, "Fail to allocate qos\n");
		return NULL;
	}

	err = scsc_service_pm_qos_add_request(service, SCSC_QOS_DISABLED);
	if (err) {
		SCSC_TAG_ERR(BT_COMMON, "Fail to scsc_service_pm_qos_add_request\n");
		goto error;
	}

	mutex_init(&qos_service->lock);
	qos_service->current_state = SCSC_QOS_DISABLED;
	qos_service->pending_state = SCSC_QOS_DISABLED;
	qos_service->service = service;
	INIT_DELAYED_WORK(&qos_service->update_work, scsc_bt_qos_update_work);
	INIT_DELAYED_WORK(&qos_service->disable_work, scsc_bt_qos_disable_work);
	qos_service->disabling = false;
	qos_service->enabled = true;

	SCSC_TAG_INFO(BT_COMMON, "QoS level: low(%d) med(%d) high(%d)\n",
			scsc_bt_qos_low_level, scsc_bt_qos_medium_level,
			scsc_bt_qos_high_level);

	SCSC_TAG_INFO(BT_COMMON, "HCI event QoS level: low(%d) med(%d) high(%d)\n",
			scsc_bt_qos_evt_level[0], scsc_bt_qos_evt_level[1],
			scsc_bt_qos_evt_level[2]);

	return qos_service;

error:
	SCSC_TAG_WARNING(BT_COMMON, "Failed to start qos: err=%d\n", err);
	kfree(qos_service);
	return NULL;
}

static void scsc_bt_qos_level_reset(struct platform_device *pdev)
{
	if (of_property_read_u32(pdev->dev.of_node, "samsung,qos_level_low",
			&scsc_bt_qos_low_level))
		scsc_bt_qos_low_level = SCSC_BT_QOS_LOW_LEVEL;
	if (of_property_read_u32(pdev->dev.of_node, "samsung,qos_level_medium",
			&scsc_bt_qos_medium_level))
		scsc_bt_qos_medium_level = SCSC_BT_QOS_MED_LEVEL;
	if (of_property_read_u32(pdev->dev.of_node, "samsung,qos_level_high",
			&scsc_bt_qos_high_level))
		scsc_bt_qos_high_level = SCSC_BT_QOS_HIGH_LEVEL;
	if (of_property_read_u32(pdev->dev.of_node, "samsung,qos_timeout",
			&scsc_bt_qos_timeout))
		scsc_bt_qos_timeout = SCSC_BT_QOS_TIMEOUT;

	SCSC_TAG_INFO(BT_COMMON, "Reset QoS level: low(%d) med(%d) high(%d)\n",
			scsc_bt_qos_low_level, scsc_bt_qos_medium_level,
			scsc_bt_qos_high_level);

	scsc_bt_qos_evt_level[0] = scsc_bt_qos_low_level;
	scsc_bt_qos_evt_level[1] = scsc_bt_qos_medium_level + SCSC_BT_QOS_LEVEL_EVT_INC;
	scsc_bt_qos_evt_level[2] = scsc_bt_qos_high_level + SCSC_BT_QOS_LEVEL_EVT_INC;

	SCSC_TAG_INFO(BT_COMMON, "Reset HCI event QoS level: low(%d) med(%d) high(%d)\n",
			scsc_bt_qos_evt_level[0], scsc_bt_qos_evt_level[1],
			scsc_bt_qos_evt_level[2]);
}

static struct platform_device *qos_pdev = NULL;
static int scsc_bt_qos_reset_set_param_cb(const char *buffer,
					    const struct kernel_param *kp)
{
	if (qos_pdev) {
		scsc_bt_qos_level_reset(qos_pdev);
		return 0;
	}
	return -ENXIO;
}

static struct kernel_param_ops scsc_bt_qos_reset_ops = {
	.set = scsc_bt_qos_reset_set_param_cb,
	.get = NULL,
};

module_param_cb(scsc_bt_qos_reset_levels, &scsc_bt_qos_reset_ops, NULL,
	S_IWUSR);
MODULE_PARM_DESC(scsc_bt_qos_reset_levels,
		 "Reset the QoS level values to device default value");

static int scsc_bt_qos_platform_probe(struct platform_device *pdev)
{
	qos_pdev = pdev;
	scsc_bt_qos_level_reset(pdev);
	return 0;
}

static const struct of_device_id scsc_bt_qos[] = {
	{ .compatible = "samsung,scsc_bt_qos" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, scsc_bt_qos);

static struct platform_driver platform_bt_qos_driver = {
	.probe  = scsc_bt_qos_platform_probe,
	.driver = {
		.name = "SCSC_BT_QOS",
		.owner = THIS_MODULE,
		.pm = NULL,
		.of_match_table = of_match_ptr(scsc_bt_qos),
	},
};

void scsc_bt_qos_service_init(void)
{
	int ret;

	ret = platform_driver_register(&platform_bt_qos_driver);
	if (ret)
		SCSC_TAG_WARNING(BT_COMMON,
			"failed to retister platform driver: %d\n", ret);
}

void scsc_bt_qos_service_exit(void)
{
	qos_pdev = NULL;
	platform_driver_unregister(&platform_bt_qos_driver);
}
#endif /* CONFIG_SCSC_QOS */

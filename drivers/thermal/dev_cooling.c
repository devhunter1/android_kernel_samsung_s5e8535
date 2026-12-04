/*
 *  Copyright (C) 2019	Samsung Electronics Co., Ltd(http://www.samsung.com)
 *  Copyright (C) 2019  Hanjun Shin <hanjun.shin@samsung.com>
 *
 * ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; version 2 of the License.
 *
 *  This program is distributed in the hope that it will be useful, but
 *  WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License along
 *  with this program; if not, write to the Free Software Foundation, Inc.,
 *  59 Temple Place, Suite 330, Boston, MA 02111-1307 USA.
 *
 * ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
 */

#include <linux/module.h>
#include <linux/thermal.h>
#include <linux/err.h>
#include <linux/slab.h>
#include <soc/samsung/dev_cooling.h>
#include <soc/samsung/exynos/debug-snapshot.h>
#include <soc/samsung/exynos_pm_qos.h>
#include <soc/samsung/ect_parser.h>
#include <soc/samsung/exynos_tmu.h>
#include <soc/samsung/exynos_acpm_tmu.h>

/**
 * struct dev_cooling_device - data for cooling device with dev
 * @id: unique integer value corresponding to each dev_cooling_device
 *	registered.
 * @cool_dev: thermal_cooling_device pointer to keep track of the
 *	registered cooling device.
 * @dev_state: integer value representing the current state of dev
 *	cooling	devices.
 * @dev_val: integer value representing the absolute value of the clipped
 *	freq.
 * @freq_table: frequency table to convert level to freq
 * @thermal_pm_qos_max: pm qos node to throttle max freq
 *
 * This structure is required for keeping information of each
 * dev_cooling_device registered. In order to prevent corruption of this a
 * mutex lock cooling_dev_lock is used.
 */
#define	DOMAIN_NAME_LEN		4

struct dev_cooling_device {
	int					id;
	struct					thermal_cooling_device *cool_dev;
	unsigned int				dev_state;
	unsigned int				dev_val;
	u32					max_state;
	struct dvfs_rate_volt			*freq_table;
	struct exynos_pm_qos_request			thermal_pm_qos_max;
	struct thermal_zone_device		*tz;
	char					domain_name[DOMAIN_NAME_LEN];
	struct list_head cdev_head;
};

static DEFINE_MUTEX(cooling_dev_lock);
static unsigned int dev_count;

static void exynos_dev_cdev_register(struct dev_cooling_device *dev)
{
	int id, i;
	struct exynos_thermal_instance *instance;
	u32 name_data = 0;
	struct exynos_tmu_data *data = (struct exynos_tmu_data *)
		thermal_zone_device_priv(dev->tz);

	id = dev->id;

	exynos_acpm_tmu_set_device_cdev(id, DEV_CDEV_ID, 0, dev->cool_dev->id);
	exynos_acpm_tmu_set_device_cdev(id, DEV_CDEV_TZ_ID, 0, data->id);
	exynos_acpm_tmu_set_device_cdev(id, DEV_CDEV_MAX, 0, dev->max_state);

	for (i = 0; i < dev->max_state; i++) {
		exynos_acpm_tmu_set_device_cdev(id, DEV_CDEV_FREQ,
				i, dev->freq_table[i].rate);
	}

	for (i = 0; i < 4; i++)
		name_data |= dev->domain_name[i] << (i * 8);
	exynos_acpm_tmu_set_device_cdev(id, DEV_CDEV_NAME, 0, name_data);

	mutex_lock(&dev->cool_dev->lock);
	list_for_each_entry(instance, &dev->cdev_head, cdev_node) {
		exynos_thermal_instance_update(dev->tz, instance);
	}
	mutex_unlock(&dev->cool_dev->lock);

}

/* dev cooling device callback functions are defined below */
/**
 * dev_get_max_state - callback function to get the max cooling state.
 * @cdev: thermal cooling device pointer.
 * @state: fill this variable with the max cooling state.
 *
 * Callback for the thermal cooling device to return the dev
 * max cooling state.
 *
 * Return: 0 on success, an error code otherwise.
 */
static int dev_get_max_state(struct thermal_cooling_device *cdev,
				 unsigned long *state)
{
	struct thermal_cooling_device *cdev_tmp =
		(struct thermal_cooling_device *)((unsigned long long)cdev & ~0x1ull);
	struct dev_cooling_device *dev = cdev_tmp->devdata;

	*state = dev->max_state;

	return 0;
}
/**
 * dev_get_cur_state - callback function to get the current cooling state.
 * @cdev: thermal cooling device pointer.
 * @state: fill this variable with the current cooling state.
 *
 * Callback for the thermal cooling device to return the dev
 * current cooling state.
 *
 * Return: 0 on success, an error code otherwise.
 */
static int dev_get_cur_state(struct thermal_cooling_device *cdev,
				 unsigned long *state)
{
	struct dev_cooling_device *dev = cdev->devdata;

	*state = dev->dev_state;

	return 0;
}

/**
 * dev_set_cur_state - callback function to set the current cooling state.
 * @cdev: thermal cooling device pointer.
 * @state: set this variable to the current cooling state.
 *
 * Callback for the thermal cooling device to change the dev
 * current cooling state.
 *
 * Return: 0 on success, an error code otherwise.
 */
static int dev_set_cur_state(struct thermal_cooling_device *cdev,
				 unsigned long state)
{
	struct dev_cooling_device *dev = cdev->devdata;

	if (dev->dev_state == state)
		return 0;

	dev->dev_state = (unsigned int)state;
	dev->dev_val = dev->freq_table[state].rate;
	dbg_snapshot_thermal(NULL, state, cdev->type, dev->dev_val);
	exynos_pm_qos_update_request_nosync(&dev->thermal_pm_qos_max, dev->dev_val);
	return 0;
}

/* Bind dev callbacks to thermal cooling device ops */
static struct thermal_cooling_device_ops const dev_cooling_ops = {
	.get_max_state = dev_get_max_state,
	.get_cur_state = dev_get_cur_state,
	.set_cur_state = dev_set_cur_state,
};

static int dev_cooling_get_level(struct thermal_cooling_device *cdev,
				 unsigned long value)
{
	struct dev_cooling_device *dev = cdev->devdata;
	int i, level = dev->max_state - 1;

	for (i = 0; i < dev->max_state; i++) {
		if (dev->freq_table[i].rate <= value) {
			level = i;
			break;
		}
	}
	return level;
}

static void parse_ect_cooling_level(struct dev_cooling_device *dev)
{
	struct exynos_thermal_instance *instance;
	struct thermal_zone_device *tz = dev->tz;
	struct thermal_cooling_device *cdev = dev->cool_dev;
	bool foundtz = false;
	void *thermal_block;
	struct ect_ap_thermal_function *function;
	unsigned long max_level = 0;
	const char *tz_name;

	tz_name = thermal_zone_device_type(tz);
	list_for_each_entry(instance, &dev->cdev_head, cdev_node) {
		if (instance->cdev == cdev) {
			foundtz = true;
			break;
		}
	}

	if (!foundtz)
		goto skip_ect;

	thermal_block = ect_get_block(BLOCK_AP_THERMAL);
	if (!thermal_block)
		goto skip_ect;

	function = ect_ap_thermal_get_function(thermal_block, (char *)tz_name);
	if (!function)
		goto skip_ect;

	cdev->ops->get_max_state(cdev, &max_level);

	list_for_each_entry(instance, &dev->cdev_head, cdev_node) {
		int id = instance->id, temperature, level;
		unsigned int freq;

		if (id >= function->num_of_range) {
			pr_err("%s: (%s, %d)instance isn't valid\n", __func__,
			       tz_name, id);
			goto skip_ect;
		}

		temperature = function->range_list[id].lower_bound_temperature;
		freq = function->range_list[id].max_frequency;
		level = dev_cooling_get_level(cdev, freq);

		if (level == THERMAL_CSTATE_INVALID)
			level = max_level;

		instance->upper = level;

		pr_info("Parsed From ECT : %s: [%d] Temperature : %d, frequency : %u, level: %d\n",
			tz_name, id, temperature, freq, level);
	}

skip_ect:
	return;
}

/**
 * __dev_cooling_register - helper function to create dev cooling device
 * @np: a valid struct device_node to the cooling device device tree node
 * @data: exynos_devfreq_data structure for using devfreq
 *
 * This interface function registers the dev cooling device with the name
 * "thermal-dev-%x". This api can support multiple instances of dev
 * cooling devices. It also gives the opportunity to link the cooling device
 * with a device tree node, in order to bind it via the thermal DT code.
 *
 * Return: a valid struct thermal_cooling_device pointer on success,
 * on failure, it returns a corresponding ERR_PTR().
 */
static struct thermal_cooling_device *
__dev_cooling_register(struct device_node *np, struct exynos_devfreq_data *data)
{
	struct thermal_cooling_device *cool_dev;
	struct dev_cooling_device *dev = NULL;
	char dev_name[THERMAL_NAME_LENGTH];
	char cooling_name[THERMAL_NAME_LENGTH];
	const char *name;
	int ret = 0;

	dev = kzalloc(sizeof(struct dev_cooling_device), GFP_KERNEL);
	if (!dev)
		return ERR_PTR(-ENOMEM);

	if (of_property_read_string(np, "tz-cooling-name", &name)) {
		pr_err("%s: could not find tz-cooling-name\n", __func__);
		kfree(dev);
		return ERR_PTR(-EINVAL);
	}
	strncpy(cooling_name, name, sizeof(cooling_name));

	mutex_lock(&cooling_dev_lock);
	dev->id = dev_count;
	dev_count++;
	mutex_unlock(&cooling_dev_lock);

	snprintf(dev_name, sizeof(dev_name), "thermal-dev-%d", dev->id);

	dev->dev_state = 0;
	dev->freq_table = data->opp_list;
	dev->max_state = data->max_state;

	exynos_pm_qos_add_request(&dev->thermal_pm_qos_max, (int)data->pm_qos_class_max, data->max_freq);

	cool_dev = thermal_of_cooling_device_register(np, dev_name, dev,
						      &dev_cooling_ops);
	if (IS_ERR(cool_dev)) {
		kfree(dev);
		return cool_dev;
	}

	dev->tz = thermal_zone_get_zone_by_name(name);

	INIT_LIST_HEAD(&dev->cdev_head);
	ret = exynos_thermal_bind_instance(cool_dev, dev->tz, &dev->cdev_head);
	if (ret < 0) {
		pr_err("%s: Failed to bind instance (%d)\n", __func__, ret);
		kfree(dev);
		return cool_dev;
	}

	dev->cool_dev = cool_dev;
	parse_ect_cooling_level(dev);

	if (of_property_read_string(np, "devfreq_domain_name", &name)) {
		pr_err("%s: could not find devfreq_domain_name\n", __func__);
		kfree(dev);
		return ERR_PTR(-EINVAL);
	}
	strncpy(dev->domain_name, name, DOMAIN_NAME_LEN);
	exynos_dev_cdev_register(dev);
	return cool_dev;
}

/**
 * dev_cooling_unregister - function to remove dev cooling device.
 * @cdev: thermal cooling device pointer.
 *
 * This interface function unregisters the "thermal-dev-%x" cooling device.
 */
void dev_cooling_unregister(struct thermal_cooling_device *cdev)
{
	struct dev_cooling_device *dev;

	if (!cdev)
		return;

	dev = cdev->devdata;
	mutex_lock(&cooling_dev_lock);
	dev_count--;
	mutex_unlock(&cooling_dev_lock);

	thermal_cooling_device_unregister(dev->cool_dev);
	kfree(dev);
}
EXPORT_SYMBOL_GPL(dev_cooling_unregister);

/**
 * exynos_dev_cooling_register - function to remove dev cooling device.
 * @np: a valid struct device_node to the cooling device device tree node
 * @data: exynos_devfreq_data structure for using devfreq
 *
 * This interface function registers the exynos devfreq cooling device.
 */
struct thermal_cooling_device *exynos_dev_cooling_register(struct device_node *np, struct exynos_devfreq_data *data)
{
	return __dev_cooling_register(np, data);
}
EXPORT_SYMBOL_GPL(exynos_dev_cooling_register);

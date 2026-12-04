/*
 * exynos_tmu.c - Samsung EXYNOS TMU (Thermal Management Unit)
 *
 *  Copyright (C) 2014 Samsung Electronics
 *  Bartlomiej Zolnierkiewicz <b.zolnierkie@samsung.com>
 *  Lukasz Majewski <l.majewski@samsung.com>
 *
 *  Copyright (C) 2011 Samsung Electronics
 *  Donggeun Kim <dg77.kim@samsung.com>
 *  Amit Daniel Kachhap <amit.kachhap@linaro.org>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 *
 */

#include <linux/delay.h>
#include <linux/io.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/platform_device.h>
#include <linux/cpufreq.h>
#include <linux/suspend.h>
#include <linux/threads.h>
#include <linux/thermal.h>
#include <soc/samsung/gpu_cooling.h>
#include <soc/samsung/isp_cooling.h>
#include <linux/slab.h>
#include <linux/debugfs.h>
#include <uapi/linux/sched/types.h>
#include <soc/samsung/exynos/debug-snapshot.h>
#if IS_ENABLED(CONFIG_DEBUG_SNAPSHOT)
#include <soc/samsung/exynos/debug-snapshot-log.h>
#endif
#include <soc/samsung/tmu.h>
#include <soc/samsung/ect_parser.h>
#include <soc/samsung/exynos-mcinfo.h>
#include <soc/samsung/cal-if.h>
#include <linux/pm_qos.h>
#include <soc/samsung/exynos-cpupm.h>
#include <linux/pm_opp.h>

#include <soc/samsung/exynos_tmu.h>
#include <soc/samsung/exynos_acpm_tmu.h>
#include <soc/samsung/exynos-pmu-if.h>
#if IS_ENABLED(CONFIG_EXYNOS_CPUHP)
#include <soc/samsung/exynos-cpuhp.h>
#endif
#if IS_ENABLED(CONFIG_SCHED_EMS)
#include <linux/ems.h>
#endif

#include <kunit/visibility.h>

#include <linux/workqueue.h>
#include <linux/jiffies.h>

#include <linux/vmalloc.h>

#define TEMP_PARAM_NR		(10)
#define TEMP_PARAM_NR_ARGS 	(5)
static int temp_args[TEMP_PARAM_NR][TEMP_PARAM_NR_ARGS];
module_param_array_named(temp_0, temp_args[0], int, NULL, 0);
module_param_array_named(temp_1, temp_args[1], int, NULL, 0);
module_param_array_named(temp_2, temp_args[2], int, NULL, 0);
module_param_array_named(temp_3, temp_args[3], int, NULL, 0);
module_param_array_named(temp_4, temp_args[4], int, NULL, 0);
module_param_array_named(temp_5, temp_args[5], int, NULL, 0);
module_param_array_named(temp_6, temp_args[6], int, NULL, 0);
module_param_array_named(temp_7, temp_args[7], int, NULL, 0);
module_param_array_named(temp_8, temp_args[8], int, NULL, 0);
module_param_array_named(temp_9, temp_args[9], int, NULL, 0);

#define EXYNOS_GPU_THERMAL_ZONE_ID		(3)

#define FRAC_BITS 10
#define int_to_frac(x) ((x) << FRAC_BITS)
#define frac_to_int(x) ((x) >> FRAC_BITS)

#define INVALID_TRIP -1

static int exynos_tmu_trip_find_idx(struct exynos_tmu_data *data, const struct thermal_trip *trip)
{
	int i = 0;

	for (i = 0; i < data->num_trips; i++)
		if (data->trips[i] == trip)
			return i;

	return -EINVAL;
}

void exynos_thermal_instance_update(struct thermal_zone_device *tz,
					struct exynos_thermal_instance *instance)
{
	int idx = -EINVAL;
	struct exynos_tmu_data *data = thermal_zone_device_priv(tz);

	idx = exynos_tmu_trip_find_idx(data, instance->trip);
	if (idx == -EINVAL)
		return;

	exynos_acpm_tmu_instance_update(instance->cdev->id, idx,
		INSTANCE_CDEV_ID, instance->cdev->id);

	exynos_acpm_tmu_instance_update(instance->cdev->id, idx,
		INSTANCE_TZ_ID, data->id);

	exynos_acpm_tmu_instance_update(instance->cdev->id, idx,
		INSTANCE_UPPER, instance->upper);

	exynos_acpm_tmu_instance_update(instance->cdev->id, idx,
		INSTANCE_LOWER, 0);
}

int exynos_thermal_bind_instance(struct thermal_cooling_device *cdev,
					struct thermal_zone_device *tz,
					struct list_head *cdev_head)
{
	struct exynos_tmu_data *data = thermal_zone_device_priv(tz);
	int count = list_count_nodes(&cdev->thermal_instances);
	int i = 0, j =0, found_trip = -1;

	for (i = 0; i < count; i++) {
		struct exynos_thermal_instance *instance;

		instance = kzalloc(sizeof(*instance), GFP_KERNEL);
		if (!instance)
			return -ENOMEM;

		instance->id = i;
		instance->cdev = cdev;
		instance->upper = 0;
		instance->target = -1;

		for (j = found_trip + 1; j < data->num_trips; j++) {
			if (thermal_trip_is_bound_to_cdev(tz, data->trips[j], cdev)) {
				instance->trip = data->trips[j];
				found_trip = j;
				break;
			}
		}

		list_add_tail(&instance->cdev_node, cdev_head);
		list_add_tail(&instance->tmu_node, &data->instances);
	}

	return 0;
}

/**
 * struct freq_table - frequency table along with power entries
 * @frequency:	frequency in KHz
 * @power:	power in mW
 *
 * This structure is built when the cooling device registers and helps
 * in translating frequency to power and vice versa.
 */
struct freq_table {
	u32 frequency;
	u32 power;
};

/**
 * mul_frac() - multiply two fixed-point numbers
 * @x:	first multiplicand
 * @y:	second multiplicand
 *
 * Return: the result of multiplying two fixed-point numbers.  The
 * result is also a fixed-point number.
 */
static inline s64 mul_frac(s64 x, s64 y)
{
	return (x * y) >> FRAC_BITS;
}

/**
 * div_frac() - divide two fixed-point numbers
 * @x:	the dividend
 * @y:	the divisor
 *
 * Return: the result of dividing two fixed-point numbers.  The
 * result is also a fixed-point number.
 */
static inline s64 div_frac(s64 x, s64 y)
{
	return div_s64(x << FRAC_BITS, y);
}
/* list of multiple instance for each thermal sensor */
static LIST_HEAD(dtm_dev_list);

static u32 callback_state[NOTI_STATUS_DATA_NUM];

struct exynos_esca_tmu_callback {
	int id;
	struct kthread_worker worker;
	struct kthread_work work;
	unsigned int cmd[4];
};
struct exynos_esca_tmu_callback esca_tmu_cb;
static int exynos_tmu_idle_ip_index;

static struct acpm_tmu_cap cap;
static unsigned int num_of_devices;
static atomic_t suspended_count;
static bool cp_call_mode;
static bool is_aud_on(void)
{
	unsigned int val;

	val = abox_is_on();

	pr_info("%s AUD_STATUS %d\n", __func__, val);

	return val;
}

static struct exynos_tmu_data *exynos_tmu_get_data_from_id(int id)
{
	struct exynos_tmu_data *data = NULL;

	list_for_each_entry(data, &dtm_dev_list, node)
		if (data->id == id)
			break;

	return data;
}

#if IS_ENABLED(CONFIG_SCHED_EMS)
void exynos_tmu_callback_hotplug(char cpuhp_name[], bool hotplug)
{
	struct exynos_tmu_data *data;
	struct cpumask mask;

	list_for_each_entry(data, &dtm_dev_list, node) {
		if (!strncmp(data->tmu_name, cpuhp_name, 6))
			break;
	}
	if (hotplug) {
		cpumask_andnot(&mask, cpu_possible_mask, &data->cpu_domain);
		if (data->hotplug_completely_off)
			exynos_cpuhp_update_request(data->cpuhp_name, &mask);
		else
			ecs_request(data->cpuhp_name, &mask, ECS_MAX);
		pr_info("[esca_acpm_tmu] %s hotplug_out: 0x%02x\n",
				data->cpuhp_name, *(unsigned int *)cpumask_bits(&mask));
	} else {
		if (data->hotplug_completely_off)
			exynos_cpuhp_update_request(data->cpuhp_name,
						    cpu_possible_mask);
		else
			ecs_request(data->cpuhp_name, cpu_possible_mask, ECS_MAX);
		pr_info("[esca_acpm_tmu] %s hotplug_in: 0x%02x\n",
				data->cpuhp_name, *(unsigned int *)cpumask_bits(cpu_possible_mask));
	}
}
#else
void exynos_tmu_callback_hotplug(char cpuhp_name[], bool hotplug)
{
	return ;
}
#endif

static void exynos_thermal_cdev_update(struct thermal_cooling_device *cdev,
					struct exynos_tmu_data *data)
{
	struct exynos_thermal_instance *instance;
	unsigned long target = 0;

	mutex_lock(&cdev->lock);
	if (!cdev->updated) {
		list_for_each_entry(instance, &data->instances, tmu_node) {
			if (instance->target == -1)
				continue;
			if (instance->target > target)
				target = instance->target;
		}
		cdev->ops->set_cur_state(cdev, target);
		cdev->updated = true;
	}
	mutex_unlock(&cdev->lock);
}

#if IS_ENABLED(CONFIG_ISP_THERMAL)
static void exynos_tmu_callback_isp_throttle(u32 cooling_state)
{
	struct exynos_tmu_data *data;
	struct thermal_zone_device *tzd;
	struct exynos_thermal_instance *instance;
	struct thermal_cooling_device *cdev;

	list_for_each_entry(data, &dtm_dev_list, node) {
		if (!strncmp(data->tmu_name, "ISP", 3))
			break;
	}

	tzd = data->tzd;
	list_for_each_entry(instance, &data->instances, tmu_node) {
		if (instance->cdev) {
			instance->target = cooling_state;
			cdev = instance->cdev;
			mutex_lock(&cdev->lock);
			cdev->updated = false;
			mutex_unlock(&cdev->lock);
			exynos_thermal_cdev_update(cdev, data);
		}
	}
	pr_info("[esca_acpm_tmu] isp throttle to state %d\n", cooling_state);
}
#endif

static void exynos_tmu_callback_pi_polling(u32 polling_state)
{
	if (polling_state)
		exynos_update_ip_idle_status(exynos_tmu_idle_ip_index, 0);
	else
		exynos_update_ip_idle_status(exynos_tmu_idle_ip_index, 1);
}

static volatile u32 extern_cur_state_phy;
static void __iomem *extern_cur_state_base;
static u32 extern_cur_state_size;

static int get_extern_cur_state(struct thermal_cooling_device *cdev,
				unsigned long *state)
{
	u32 offset = sizeof(u32) * cdev->id;

	if (!extern_cur_state_base
		|| offset >= extern_cur_state_size) {
		dev_err(&cdev->device,
			"failed to get extern_cur_state: %u, %u\n",
			extern_cur_state_size, offset);
		return -ENODEV;
	}

	*state = (unsigned long)readl(extern_cur_state_base + offset);

	return 0;
}

static void exynos_tmu_callback_cdev_update(u32 cdev_list)
{
	struct exynos_tmu_data *data;
	struct exynos_thermal_instance *instance;
	int i;

	for (i = 0; i < NOTI_STATUS_CDEV_UPDATE_NUM; i++) {
		if (!(0x1 << i & cdev_list))
			continue;
		data = exynos_tmu_get_data_from_id(i);

		list_for_each_entry(instance, &data->instances, tmu_node) {
			struct thermal_cooling_device *cdev =
				instance->cdev;
			unsigned long cdev_state = 0;
			int ret = 0;

			if (!cdev)
				continue;

			ret = get_extern_cur_state(cdev, &cdev_state);
			if (ret)
				continue;

			instance->target = cdev_state;
			mutex_lock(&cdev->lock);
			cdev->updated = false;
			mutex_unlock(&cdev->lock);
			exynos_thermal_cdev_update(cdev, data);
		}
	}
}

static void exynos_tmu_esca_callback_work(struct kthread_work *work)
{
	u32 state[3];
	u32 cur_state_check = 0, state_check = 0;
	u32 partial_state = 0;

	state[0] = esca_tmu_cb.cmd[1];
	state[1] = esca_tmu_cb.cmd[2];
	state[2] = esca_tmu_cb.cmd[3];

	cur_state_check = callback_state[NOTI_STATUS_DATA_POS2] &
			  NOTI_STATUS_CPUCL3_HOTPLUG_MASK;
	state_check = state[NOTI_STATUS_DATA_POS2] &
		      NOTI_STATUS_CPUCL3_HOTPLUG_MASK;

	if (cur_state_check != state_check) {
		exynos_tmu_callback_hotplug("CPUCL3", state_check);
		if (state_check)
			callback_state[NOTI_STATUS_DATA_POS2] |= NOTI_STATUS_CPUCL3_HOTPLUG_MASK;
		else
			callback_state[NOTI_STATUS_DATA_POS2] &= ~NOTI_STATUS_CPUCL3_HOTPLUG_MASK;
	}

	cur_state_check = callback_state[NOTI_STATUS_DATA_POS2] &
			  NOTI_STATUS_MID_HOTPLUG_MASK;;
	state_check = state[NOTI_STATUS_DATA_POS2] &
		      NOTI_STATUS_MID_HOTPLUG_MASK;

	if (cur_state_check != state_check) {
		exynos_tmu_callback_hotplug("MID", state_check);
		if (state_check)
			callback_state[NOTI_STATUS_DATA_POS2] |= NOTI_STATUS_MID_HOTPLUG_MASK;
		else
			callback_state[NOTI_STATUS_DATA_POS2] &= ~NOTI_STATUS_MID_HOTPLUG_MASK;
	}

	cur_state_check = callback_state[NOTI_STATUS_DATA_POS2] &
			  NOTI_STATUS_CPUCL2_HOTPLUG_MASK;;
	state_check = state[NOTI_STATUS_DATA_POS2] &
		      NOTI_STATUS_CPUCL2_HOTPLUG_MASK;

	if (cur_state_check != state_check) {
		exynos_tmu_callback_hotplug("CPUCL2", state_check);
		if (state_check)
			callback_state[NOTI_STATUS_DATA_POS2] |= NOTI_STATUS_CPUCL2_HOTPLUG_MASK;
		else
			callback_state[NOTI_STATUS_DATA_POS2] &= ~NOTI_STATUS_CPUCL2_HOTPLUG_MASK;
	}

	cur_state_check = callback_state[NOTI_STATUS_DATA_POS2] &
			  NOTI_STATUS_CPUCL1_HOTPLUG_MASK;;
	state_check = state[NOTI_STATUS_DATA_POS2] &
		      NOTI_STATUS_CPUCL1_HOTPLUG_MASK;

	if (cur_state_check != state_check) {
		exynos_tmu_callback_hotplug("CPUCL1", state_check);
		if (state_check)
			callback_state[NOTI_STATUS_DATA_POS2] |= NOTI_STATUS_CPUCL1_HOTPLUG_MASK;
		else
			callback_state[NOTI_STATUS_DATA_POS2] &= ~NOTI_STATUS_CPUCL1_HOTPLUG_MASK;
	}

#if IS_ENABLED(CONFIG_ISP_THERMAL)
	cur_state_check = callback_state[NOTI_STATUS_DATA_POS2] &
			  NOTI_STATUS_ISP_THROTTLE_MASK;
	state_check = state[NOTI_STATUS_DATA_POS2] &
		      NOTI_STATUS_ISP_THROTTLE_MASK;

	if (cur_state_check != state_check) {
		exynos_tmu_callback_isp_throttle(state_check >>
				NOTI_STATUS_ISP_THROTTLE_SHIFT);
		callback_state[NOTI_STATUS_DATA_POS2] &= ~NOTI_STATUS_ISP_THROTTLE_MASK;
		callback_state[NOTI_STATUS_DATA_POS2] |= state_check;
	}
#endif
	partial_state = state[NOTI_STATUS_DATA_POS2] >>
			NOTI_STATUS_CDEV_UPDATE_SHIFT;
	exynos_tmu_callback_cdev_update(partial_state);

#if (IS_ENABLED(CONFIG_SOC_S5E9955) || IS_ENABLED(CONFIG_SOC_S5E9965)) && IS_ENABLED(CONFIG_SCHED_EMS_DSU_FREQ_SELECT)
#include <linux/exynos-dsufreq.h>
	if (state[NOTI_STATUS_DATA_POS1]) {
		static u32 old_throttle, new_throttle;
		static struct dev_pm_qos_request max_req;
		static int qos_added = -1;

		if (qos_added < 0)
			qos_added = dsufreq_qos_add_request("thermal", &max_req,
					DEV_PM_QOS_MAX_FREQUENCY,
					new_throttle);

		if (qos_added < 0)
			return;

		new_throttle = state[NOTI_STATUS_DATA_POS1];
		if (old_throttle != new_throttle) {
			dev_pm_qos_update_request(&max_req, new_throttle);
			old_throttle = new_throttle;
		}
	}
#endif // DSU throttle WA end
}

static void exynos_tmu_callback_func(unsigned int *cmd, unsigned int size)
{
	u32 cur_state_check, state_check;
	u32 state[3];

	esca_tmu_cb.cmd[0] = cmd[0];
	esca_tmu_cb.cmd[1] = cmd[1];
	esca_tmu_cb.cmd[2] = cmd[2];
	esca_tmu_cb.cmd[3] = cmd[3];

	state[0] = esca_tmu_cb.cmd[1];
	state[1] = esca_tmu_cb.cmd[2];
	state[2] = esca_tmu_cb.cmd[3];

	cur_state_check = callback_state[NOTI_STATUS_DATA_POS2] &
			  NOTI_STATUS_POLLING_MASK;
	state_check = state[NOTI_STATUS_DATA_POS2] &
		      NOTI_STATUS_POLLING_MASK;

	if (cur_state_check != state_check) {
		exynos_tmu_callback_pi_polling(state_check >>
				NOTI_STATUS_POLLING_SHIFT);
		if (state_check)
			callback_state[NOTI_STATUS_DATA_POS2] |= NOTI_STATUS_POLLING_MASK;
		else
			callback_state[NOTI_STATUS_DATA_POS2] &= ~NOTI_STATUS_POLLING_MASK;
	}

	kthread_queue_work(&esca_tmu_cb.worker, &esca_tmu_cb.work);
}

static int thermal_status_level[3];
static bool update_thermal_status;

static int exynos_tmu_initialize(struct platform_device *pdev)
{
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);
	enum thermal_trip_type type;
	int i, temp;
	unsigned char threshold[8] = {0, };
	unsigned char inten = 0;
	struct thermal_trip *trip;

	mutex_lock(&data->lock);

	for (i = (data->num_trips - 1); i >= 0; i--) {
		trip = data->trips[i];
		type = trip->type;

		if (type == THERMAL_TRIP_PASSIVE)
			continue;

		temp = trip->temperature;

		threshold[i] = (unsigned char)(temp / MCELSIUS);
		inten |= (1 << i);
	}

	exynos_acpm_tmu_set_threshold(data->id, threshold);
	exynos_acpm_tmu_set_interrupt_enable(data->id, inten);

	mutex_unlock(&data->lock);

	return 0;
}

static void exynos_tmu_control(struct platform_device *pdev, bool on)
{
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);

	mutex_lock(&data->lock);
	exynos_acpm_tmu_tz_control(data->id, on);
	data->enabled = on;
	mutex_unlock(&data->lock);
}

static int exynos_tmu_set_trip_temp(struct thermal_zone_device *tz,
		const struct thermal_trip *trip, int temp)
{
	struct exynos_tmu_data *data = thermal_zone_device_priv(tz);
	int idx = -EINVAL;

	if (!data)
		return -ENODEV;

	thermal_zone_set_trip_temp(tz, (struct thermal_trip *)trip, temp);

	idx = exynos_tmu_trip_find_idx(data, trip);
	if (idx == -EINVAL)
		return -EINVAL;

	exynos_acpm_tmu_set_tmu_data(thermal_zone_device_id(tz), TMU_DATA_TRIP_HYST,
			idx, trip->hysteresis / MCELSIUS);
	exynos_acpm_tmu_set_tmu_data(thermal_zone_device_id(tz), TMU_DATA_TRIP_TEMP,
			idx, trip->temperature / MCELSIUS);
	exynos_acpm_tmu_set_tmu_data(thermal_zone_device_id(tz), TMU_DATA_TRIP_TYPE,
			idx, trip->type);

	return 0;
}

static void __iomem *exynos_tmu_remap(unsigned long addr, unsigned int size)
{
	int i;
	unsigned int num_pages = ((addr + size) >> PAGE_SHIFT)
					- (addr >> PAGE_SHIFT)+ 1;
	pgprot_t prot = pgprot_writecombine(PAGE_KERNEL);
	struct page **pages = NULL;
	void __iomem *v_addr = NULL;
	unsigned long offset;

	if (!addr)
		return 0;

	offset = addr & (PAGE_SIZE - 1);
	addr = (addr >> PAGE_SHIFT) << PAGE_SHIFT;

	pages = kmalloc_array(num_pages, sizeof(struct page *), GFP_ATOMIC);
	if (!pages)
		return 0;

	for (i = 0; i < num_pages; i++) {
		pages[i] = phys_to_page(addr);
		addr += PAGE_SIZE;
	}

	v_addr = vmap(pages, num_pages, VM_MAP, prot);
	kfree(pages);

	return v_addr + offset;
}

struct tmu_dbginfo {
	u64 entry[14];
} *tmu_dbginfo;

struct entry_info {
	u32 info0;
	u8 info1;
	u8 info2;
	u8 info3;
	u8 info4;
};
static atomic_t tmu_dbginfo_idx;
static int log_num;
static void __iomem *tmu_dump_base;
static volatile u32 tmu_dump_phy;

static int exynos_get_temp(struct thermal_zone_device *tz, int *temp)
{
	struct exynos_tmu_data *data = thermal_zone_device_priv(tz);
	int acpm_temp = 0, stat = 0;
	u32 acpm_data[3];
	unsigned long long dbginfo = 0;

	if (!data || !data->enabled)
		return -EINVAL;

	mutex_lock(&data->lock);

	exynos_acpm_tmu_set_read_temp(data->id, &acpm_temp, &stat, acpm_data);

	*temp = acpm_temp * MCELSIUS;

	// Update thermal status
	if (update_thermal_status) {
		ktime_t diff;
		ktime_t cur_time = ktime_get() / NSEC_PER_MSEC;

		diff = cur_time - data->last_thermal_status_updated;

		if (data->last_thermal_status_updated == 0 && *temp >= thermal_status_level[0]) {
			data->last_thermal_status_updated = cur_time;
		} else if (*temp >= thermal_status_level[2]) {
			data->thermal_status[2] += diff;
			data->last_thermal_status_updated = cur_time;
		} else if (*temp >= thermal_status_level[1]) {
			data->thermal_status[1] += diff;
			data->last_thermal_status_updated = cur_time;
		} else if (*temp >= thermal_status_level[0]) {
			data->thermal_status[0] += diff;
			data->last_thermal_status_updated = cur_time;
		} else {
			data->last_thermal_status_updated = 0;
		}
	}

	data->temperature = *temp / 1000;

	if (tmu_dump_base) {
		int k;
		struct entry_info *entry_info;
		dbginfo = atomic_fetch_inc(&tmu_dbginfo_idx) % log_num;
		for (k = 0; k < acpm_data[1]; k++) {
			if (!tmu_dbginfo)
				break;
			tmu_dbginfo[dbginfo].entry[k] = __raw_readq(tmu_dump_base +
							  acpm_data[0]
							  + sizeof(u64) * k);
			entry_info = (struct entry_info *)&tmu_dbginfo[dbginfo].entry[k];
			data->dfs_triggered |= ((entry_info->info0 >> 6) & 0x1);
		}
		dbginfo |= (((u64)acpm_data[1]) << 32);
		dbginfo |= (((u64)acpm_data[2]) << 40);
	}
	dbg_snapshot_thermal(data, *temp / 1000, data->tmu_name, dbginfo);
	mutex_unlock(&data->lock);

	return 0;
}

static int exynos_get_trend(struct thermal_zone_device *tz, const struct thermal_trip *trip, enum thermal_trend *trend)
{
	*trend = THERMAL_TREND_STABLE;

	return 0;
}

#if defined(CONFIG_THERMAL_EMULATION)
static int exynos_tmu_set_emulation(struct thermal_zone_device *tz, int temp)
{
	struct exynos_tmu_data *data = thermal_zone_device_priv(tz);
	int ret = -EINVAL;
	unsigned char emul_temp;

	if (temp && temp < MCELSIUS)
		goto out;

	mutex_lock(&data->lock);
	emul_temp = (unsigned char)(temp / MCELSIUS);
	exynos_acpm_tmu_set_emul_temp(data->id, emul_temp);
	mutex_unlock(&data->lock);
	return 0;
out:
	return ret;
}
#else
static int exynos_tmu_set_emulation(void *drv_data, int temp)
{ return -EINVAL; }
#endif /* CONFIG_THERMAL_EMULATION */

static void start_pi_polling(struct exynos_tmu_data *data, int delay)
{
	exynos_acpm_tmu_start_pi_polling(data->id);
}

static void reset_pi_trips(struct exynos_tmu_data *data)
{
	struct exynos_pi_param *params = data->pi_param;
	int i, last_active;
	bool found_first_passive;

	found_first_passive = false;
	last_active = INVALID_TRIP;

	for (i = 0; i < data->num_trips; i++) {
		enum thermal_trip_type type;

		type = data->trips[i]->type;
		if (type == THERMAL_TRIP_PASSIVE) {
			if (!found_first_passive) {
				params->trip_switch_on = i;
				found_first_passive = true;
				break;
			}
		} else if (type == THERMAL_TRIP_ACTIVE) {
			last_active = i;
		} else {
			break;
		}
	}

	if (found_first_passive) {
		params->trip_control_temp = params->trip_switch_on;
		params->trip_switch_on = last_active;
	} else {
		params->trip_switch_on = INVALID_TRIP;
		params->trip_control_temp = last_active;
	}
}

struct exynos_tmu_data *exynos_tmu_get_data_from_tz(struct thermal_zone_device *tz)
{
	struct exynos_tmu_data *data = NULL;

	list_for_each_entry(data, &dtm_dev_list, node)
		if (data->tzd == tz)
			break;

	return data;
}
EXPORT_SYMBOL_GPL(exynos_tmu_get_data_from_tz);

struct delayed_work tmu_temp_polling_work;

static void exynos_tmu_polling(struct work_struct *work)
{
	struct exynos_tmu_data *data = NULL;

	list_for_each_entry(data, &dtm_dev_list, node) {
		if (data->tzd && data->external_polling)
			thermal_zone_device_update(data->tzd, THERMAL_EVENT_UNSPECIFIED);
	}

	schedule_delayed_work_on(0, &tmu_temp_polling_work, msecs_to_jiffies(1000));
}

static int exynos_tmu_polling_work_init(struct platform_device *pdev)
{
	INIT_DELAYED_WORK(&tmu_temp_polling_work, exynos_tmu_polling);

	schedule_delayed_work_on(0, &tmu_temp_polling_work, msecs_to_jiffies(1000));

	return 0;
}

#if !defined(CONFIG_EXYNOS_THERMAL_SUSPEND_ALL)
static int exynos_tmu_pm_notify(struct notifier_block *nb,
			     unsigned long mode, void *_unused)
{
	struct exynos_tmu_data *data = container_of(nb,
			struct exynos_tmu_data, nb);

	switch (mode) {
	case PM_HIBERNATION_PREPARE:
	case PM_RESTORE_PREPARE:
	case PM_SUSPEND_PREPARE:
		if (data->use_pi_thermal)
			mutex_lock(&data->lock);

		atomic_set(&data->in_suspend, 1);

		if (data->use_pi_thermal) {
			mutex_unlock(&data->lock);
		}
		if (data->polling_delay_on || data->polling_delay_off)
			exynos_acpm_tmu_stop_pi_polling(data->id);
		break;
	case PM_POST_HIBERNATION:
	case PM_POST_RESTORE:
	case PM_POST_SUSPEND:
		atomic_set(&data->in_suspend, 0);
		if (data->polling_delay_on || data->polling_delay_off)
			exynos_acpm_tmu_start_pi_polling(data->id);
		break;
	default:
		break;
	}
	return 0;
}
#endif

static const struct of_device_id exynos_tmu_match[] = {
	{ .compatible = "samsung,exynos-tmu-v2", },
	{ /* sentinel */ },
};
MODULE_DEVICE_TABLE(of, exynos_tmu_match);

static int exynos_tmu_esca_callback_work_init(struct platform_device *pdev)
{
	struct cpumask mask;
	struct task_struct *thread;
	struct sched_param param = { .sched_priority = MAX_RT_PRIO / 4 - 1 };
	int ret = 0;
	struct device_node *np;
	const char *buf;

	kthread_init_worker(&esca_tmu_cb.worker);
	thread = kthread_create(kthread_worker_fn,
			&esca_tmu_cb.worker,
			"thermal_esca_callback_worker");
	if (IS_ERR(thread)) {
		dev_err(&pdev->dev,
				"failed to created thermal callback worker: %ld\n",
				PTR_ERR(thread));
		return PTR_ERR(thread);
	}

	np = of_find_node_by_path("/exynos-cpufreq/domain@0");
	if (!np) {
		dev_warn(&pdev->dev, "cannot find /exynos-cpufreq/domain@0\n");
		return ret;
	}

	ret = of_property_read_string(np, "sibling-cpus", &buf);
	if (ret) {
		dev_warn(&pdev->dev, "cannot find sibling-cpus\n");
		return ret;
	}

	dev_info(&pdev->dev, "esca_cb_work is gonna be bound to cpu %s\n", buf);

	cpulist_parse(buf, &mask);
	cpumask_and(&mask, cpu_possible_mask, &mask);
	set_cpus_allowed_ptr(thread, &mask);

	ret = sched_setscheduler_nocheck(thread, SCHED_FIFO, &param);
	if (ret) {
		kthread_stop(thread);
		dev_warn(&pdev->dev,
				"esca thermal failed to set SCHED_FIFO\n");
		return ret;
	}
	wake_up_process(thread);
	kthread_init_work(&esca_tmu_cb.work,
			exynos_tmu_esca_callback_work);

	exynos_tmu_idle_ip_index = exynos_get_idle_ip_index("EXYNOS_TMU", 1);
	exynos_update_ip_idle_status(exynos_tmu_idle_ip_index, 1);

	return 0;
}

int exynos_thermal_get_tz_temps(int *temps, int size)
{
	struct exynos_tmu_data *data = NULL;
	int id_max = 0;

	list_for_each_entry(data, &dtm_dev_list, node) {
		int *temp = &temps[data->id];

		if (data->id >= size)
			return -ENOMEM;

		if (!data->tzd)
			continue;

		id_max = data->id > id_max ? data->id : id_max;

		exynos_get_temp(data->tzd, temp);
	}

	return id_max;
}
EXPORT_SYMBOL_GPL(exynos_thermal_get_tz_temps);

static int exynos_map_dt_data(struct platform_device *pdev)
{
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);
	const char *tmu_name;
	int ret;

	if (!data || !pdev->dev.of_node)
		return -ENODEV;

	data->np = pdev->dev.of_node;

	if (of_property_read_u32(pdev->dev.of_node, "id", &data->id)) {
		dev_err(&pdev->dev, "failed to get TMU ID\n");
		return -ENODEV;
	}

	if (of_property_read_string(pdev->dev.of_node, "tmu_name", &tmu_name)) {
		dev_err(&pdev->dev, "failed to get tmu_name\n");
	} else
		strncpy(data->tmu_name, tmu_name, THERMAL_NAME_LENGTH);

	if (of_property_read_bool(pdev->dev.of_node, "thermal_status_level")) {
		of_property_read_u32_array(pdev->dev.of_node, "thermal_status_level", (u32 *)&thermal_status_level,
				(size_t)(ARRAY_SIZE(thermal_status_level)));
		update_thermal_status = true;
	}

#if IS_ENABLED(CONFIG_SCHED_EMS)
	data->hotplug_enable = of_property_read_bool(pdev->dev.of_node, "hotplug_enable");
	if (data->hotplug_enable) {
		const char *buf;

		dev_info(&pdev->dev, "thermal zone use hotplug function \n");
		of_property_read_u32(pdev->dev.of_node, "hotplug_in_threshold",
					&data->hotplug_in_threshold);
		if (!data->hotplug_in_threshold)
			dev_err(&pdev->dev, "No input hotplug_in_threshold \n");

		of_property_read_u32(pdev->dev.of_node, "hotplug_out_threshold",
					&data->hotplug_out_threshold);
		if (!data->hotplug_out_threshold)
			dev_err(&pdev->dev, "No input hotplug_out_threshold \n");

		if (of_property_read_bool(pdev->dev.of_node,
					  "hotplug_completely_off"))
			data->hotplug_completely_off = true;

		ret = of_property_read_string(pdev->dev.of_node, "cpu_domain", &buf);
		if (!ret)
			cpulist_parse(buf, &data->cpu_domain);
	}
#endif

	of_property_read_u32(pdev->dev.of_node, "polling_delay_on",
				&data->polling_delay_on);
	if (!data->polling_delay_on)
		dev_err(&pdev->dev, "No input polling_delay_on \n");

	of_property_read_u32(pdev->dev.of_node, "polling_delay_off",
				&data->polling_delay_off);
	if (!data->polling_delay_off)
		dev_err(&pdev->dev, "No input polling_delay_off \n");

	if (of_property_read_bool(pdev->dev.of_node, "use-pi-thermal")) {
		struct exynos_pi_param *params;
		u32 value;

		data->use_pi_thermal = true;

		params = kzalloc(sizeof(*params), GFP_KERNEL);
		if (!params)
			return -ENOMEM;

		data->use_sync_pi_thermal = of_property_read_bool(pdev->dev.of_node, "use-sync-pi-thermal");

		ret = of_property_read_u32(pdev->dev.of_node, "k_po",
					   &value);
		if (ret < 0)
			dev_err(&pdev->dev, "No input k_po\n");
		else
			params->k_po = int_to_frac(value);


		ret = of_property_read_u32(pdev->dev.of_node, "k_pu",
					   &value);
		if (ret < 0)
			dev_err(&pdev->dev, "No input k_pu\n");
		else
			params->k_pu = int_to_frac(value);

		ret = of_property_read_u32(pdev->dev.of_node, "k_i",
					   &value);
		if (ret < 0)
			dev_err(&pdev->dev, "No input k_i\n");
		else
			params->k_i = int_to_frac(value);

		ret = of_property_read_s32(pdev->dev.of_node, "k_d",
					   &value);
		if (ret > 0)
			params->k_d = int_to_frac(value);

		ret = of_property_read_u32(pdev->dev.of_node, "i_max",
					   &value);
		if (ret < 0)
			dev_err(&pdev->dev, "No input i_max\n");
		else
			params->i_max = int_to_frac(value);

		ret = of_property_read_u32(pdev->dev.of_node, "integral_cutoff",
					   &value);
		if (ret < 0)
			dev_err(&pdev->dev, "No input integral_cutoff\n");
		else
			params->integral_cutoff = value;

		ret = of_property_read_u32(pdev->dev.of_node, "sustainable_power",
					   &value);
		if (ret < 0)
			dev_err(&pdev->dev, "No input sustainable_power\n");
		else
			params->sustainable_power = value;

		data->pi_param = params;
	} else {
		data->use_pi_thermal = false;
	}

	return 0;
}

static const struct thermal_zone_device_ops exynos_hotplug_sensor_ops = {
	.get_temp = exynos_get_temp,
	.set_trip_temp = exynos_tmu_set_trip_temp,
	.set_emul_temp = exynos_tmu_set_emulation,
	.get_trend = exynos_get_trend,
};


static ssize_t
tmu_mode_show(struct device *dev, struct device_attribute *devattr,
		char *buf)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);
	u32 mode;

	exynos_acpm_tmu_get_tmu_mode(data->id, &mode);

	if (mode == THERMAL_DEVICE_DISABLED) {
		return snprintf(buf, PAGE_SIZE, "TZ[%d] is disabled\n", data->id);
	} else if (mode == THERMAL_DEVICE_ENABLED) {
		return snprintf(buf, PAGE_SIZE, "TZ[%d] is enabled\n", data->id);
	} else {
		return snprintf(buf, PAGE_SIZE,
				"TZ[%d] is unavailable mode %d\n", data->id, mode);
	}
}

static ssize_t
tmu_mode_store(struct device *dev, struct device_attribute *devattr,
		const char *buf, size_t count)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);
	u32 mode;

	if (kstrtou32(buf, 10, &mode))
		return -EINVAL;

	exynos_acpm_tmu_set_tmu_mode(data->id, mode);

	return count;
}

static ssize_t
polling_external_show(struct device *dev, struct device_attribute *devattr,
		char *buf)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);

	return snprintf(buf, PAGE_SIZE, "polling_external: %u\n",
			data->external_polling);
}

static ssize_t
polling_external_store(struct device *dev, struct device_attribute *devattr,
		const char *buf, size_t count)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);
	u32 polling;

	if (!data->use_pi_thermal)
		return -EIO;

	if (kstrtou32(buf, 10, &polling))
		return -EINVAL;

	data->external_polling = !!polling;

	return count;
}

static ssize_t
polling_internal_show(struct device *dev, struct device_attribute *devattr,
		char *buf)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);

	s64 polling_delay, switched_on;
	s64 is_running;

	if (data->use_pi_thermal) {
		exynos_acpm_tmu_get_pi_params(data->id,
				TMU_DATA_PI_IS_RUNNING, &is_running);
		if (is_running) {
			exynos_acpm_tmu_get_pi_params(data->id,
					TMU_DATA_CUR_POLLING_DELAY, &polling_delay);
			exynos_acpm_tmu_get_pi_params(data->id,
					TMU_DATA_SWITCHED_ON, &switched_on);
			return snprintf(buf, PAGE_SIZE, "switch: %d, delay: %d\n",
					(int)switched_on, (int)polling_delay);
		} else {
			return snprintf(buf, PAGE_SIZE, "Stopped pi polling\n");
		}
	} else {
		return snprintf(buf, PAGE_SIZE, "Not pi thermal zone\n");
	}
}

static ssize_t
polling_internal_store(struct device *dev, struct device_attribute *devattr,
		const char *buf, size_t count)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);
	u32 polling;

	if (!data->use_pi_thermal)
		return -EIO;

	if (kstrtou32(buf, 10, &polling))
		return -EINVAL;

	if (polling == 1)
		exynos_acpm_tmu_stop_pi_polling(data->id);
	else if (polling == 0)
		exynos_acpm_tmu_start_pi_polling(data->id);
	else
		return -EIO;

	return count;
}

static ssize_t
cooling_dev_state_show(struct device *dev, struct device_attribute *devattr,
		char *buf)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);
	struct exynos_thermal_instance *instance;
	unsigned long state_list[16] = {-1, -1, -1, -1, -1, -1, -1, -1,
					-1, -1, -1, -1, -1, -1, -1, -1};
	unsigned long freq_list[16] = {-1, -1, -1, -1, -1, -1, -1, -1,
					-1, -1, -1, -1, -1, -1, -1, -1};
	int idx = 0;

	list_for_each_entry(instance, &data->instances, tmu_node) {
		if (instance->cdev) {
			instance->cdev->ops->get_cur_state(instance->cdev,
					&state_list[idx]);
			exynos_acpm_tmu_cdev_get_cur_freq(instance->cdev->id,
					&freq_list[idx]);
			idx++;
		}
	}

	return snprintf(buf, PAGE_SIZE,
			"%8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld\n%8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld %8ld\n",
			state_list[0], state_list[1], state_list[2], state_list[3],
			state_list[4], state_list[5], state_list[6], state_list[7],
			state_list[8], state_list[9], state_list[10], state_list[11],
			state_list[12], state_list[13], state_list[14], state_list[15],
			freq_list[0], freq_list[1], freq_list[2], freq_list[3],
			freq_list[4], freq_list[5], freq_list[6], freq_list[7],
			freq_list[8], freq_list[9], freq_list[10], freq_list[11],
			freq_list[12], freq_list[13], freq_list[14], freq_list[15]);
}

static const struct thermal_zone_device_ops exynos_sensor_ops = {
	.get_temp = exynos_get_temp,
	.set_trip_temp = exynos_tmu_set_trip_temp,
	.set_emul_temp = exynos_tmu_set_emulation,
	.get_trend = exynos_get_trend,
};


static ssize_t
hotplug_out_temp_show(struct device *dev, struct device_attribute *devattr,
		       char *buf)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);

	int hotplug_out_threshold;

	exynos_acpm_tmu_get_tmu_data(data->id, TMU_DATA_HOTPLUG_OUT_THRESHOLD,
			&hotplug_out_threshold);
	data->hotplug_out_threshold = hotplug_out_threshold;
	return snprintf(buf, PAGE_SIZE, "%d\n", data->hotplug_out_threshold);
}

static ssize_t
hotplug_out_temp_store(struct device *dev, struct device_attribute *devattr,
			const char *buf, size_t count)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);
	int hotplug_out = 0;

	mutex_lock(&data->lock);

	if (kstrtos32(buf, 10, &hotplug_out)) {
		mutex_unlock(&data->lock);
		return -EINVAL;
	}
	exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_HOTPLUG_OUT_THRESHOLD,
			0, hotplug_out);
	data->hotplug_out_threshold = hotplug_out;

	mutex_unlock(&data->lock);

	return count;
}

static ssize_t
hotplug_in_temp_show(struct device *dev, struct device_attribute *devattr,
		       char *buf)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);

	int hotplug_in_threshold;

	exynos_acpm_tmu_get_tmu_data(data->id, TMU_DATA_HOTPLUG_IN_THRESHOLD,
			&hotplug_in_threshold);
	data->hotplug_in_threshold = hotplug_in_threshold;
	return snprintf(buf, PAGE_SIZE, "%d\n", data->hotplug_in_threshold);
}

static ssize_t
hotplug_in_temp_store(struct device *dev, struct device_attribute *devattr,
			const char *buf, size_t count)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);
	int hotplug_in = 0;

	mutex_lock(&data->lock);

	if (kstrtos32(buf, 10, &hotplug_in)) {
		mutex_unlock(&data->lock);
		return -EINVAL;
	}
	exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_HOTPLUG_IN_THRESHOLD,
			0, hotplug_in);
	data->hotplug_in_threshold = hotplug_in;

	mutex_unlock(&data->lock);

	return count;
}

#if IS_ENABLED(CONFIG_EXYNOS_EA_DTM)
#else
static ssize_t
sustainable_power_show(struct device *dev, struct device_attribute *devattr,
		       char *buf)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);

	if (data->pi_param) {
		s64 sustainable_power;

		exynos_acpm_tmu_get_pi_params(data->id,
				TMU_DATA_SUSTAINABLE_POWER,
				&sustainable_power);
		data->pi_param->sustainable_power = (int) sustainable_power;
		return sprintf(buf, "%u\n",
				(int) data->pi_param->sustainable_power);
	} else {
		return -EIO;
	}
}

static ssize_t
sustainable_power_store(struct device *dev, struct device_attribute *devattr,
			const char *buf, size_t count)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);
	u32 sustainable_power;

	if (!data->pi_param)
		return -EIO;

	if (kstrtou32(buf, 10, &sustainable_power))
		return -EINVAL;
	exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_SUSTAINABLE_POWER,
			0, sustainable_power);
	data->pi_param->sustainable_power = sustainable_power;

	return count;
}
#endif

static ssize_t
temp_show(struct device *dev, struct device_attribute *devattr,
		       char *buf)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);
	u32 acpm_data[3], dbginfo = 0;
	int temp = 0, stat = 0, k;
	ssize_t len = 0;

	mutex_lock(&data->lock);

	exynos_acpm_tmu_set_read_temp(data->id, &temp, &stat, acpm_data);
	temp *= MCELSIUS;

	len += snprintf(buf + len, PAGE_SIZE, "id: %d name: %s\n",
			data->id, data->tmu_name);

	if (!tmu_dump_base)
		goto unlock_out;

	dbginfo = atomic_fetch_inc(&tmu_dbginfo_idx) % log_num;

	for (k = 0; k < acpm_data[1]; k++) {
		struct entry_info *entry_info;
		if (!tmu_dbginfo)
			break;
		tmu_dbginfo[dbginfo].entry[k] = __raw_readq(tmu_dump_base +
						  acpm_data[0]
						  + sizeof(u64) * k);
		entry_info = (struct entry_info *)&tmu_dbginfo[dbginfo].entry[k];
		len += snprintf(buf + len, PAGE_SIZE, "0x%08x %3u %3u %3u %3u\n",
					entry_info->info0, entry_info->info1,
					entry_info->info2, entry_info->info3,
					entry_info->info4);
		data->dfs_triggered |= ((entry_info->info0 >> 6) & 0x1);
	}

unlock_out:
	dbg_snapshot_thermal(data, temp / 1000, data->tmu_name, dbginfo);

	mutex_unlock(&data->lock);

	return len;
}

#if IS_ENABLED(CONFIG_DEBUG_SNAPSHOT)
static ssize_t thermal_log_show(struct file *file, struct kobject *kobj,
	struct bin_attribute *attr, char *buf, loff_t offset, size_t size)
{
	static u32 front = 0, log_len = 0, i = 0;
	ssize_t count = 0;

	if (!offset) {
		i = 0;
		front = dss_get_first_thermal_log_idx();
		log_len = dss_get_len_thermal_log();
	}

	for (; i < log_len; i++) {
		struct thermal_log *log = dss_get_thermal_log_iter(front + i);

		if (size < count + 256)
			goto out;

		count += scnprintf(buf + count, size - count,
				  "%llu %d %s %d %llu\n",
				  log->time, log->cpu, log->cooling_device,
				  log->temp, log->cooling_state);
	}

out:
	return count;
}

static struct bin_attribute thermal_log_bin_attr = {
	.attr.name = "thermal_log",
	.attr.mode = 0400,
	.read = thermal_log_show,
};
#endif

static ssize_t thermal_status_show(struct kobject *kobj, struct kobj_attribute *attr,
		char *buf)
{
	ssize_t count = 0;
	struct exynos_tmu_data *devnode;

	count += snprintf(buf + count, PAGE_SIZE, "DOMAIN %10d %10d %10d\n",
			thermal_status_level[0], thermal_status_level[1],
			thermal_status_level[2]);
	list_for_each_entry(devnode, &dtm_dev_list, node) {
		if (devnode->tzd)
			thermal_zone_device_update(devnode->tzd, THERMAL_EVENT_UNSPECIFIED);
		mutex_lock(&devnode->lock);
		count += snprintf(buf + count, PAGE_SIZE, "%6s %10llu %10llu %10llu\n",
				devnode->tmu_name, devnode->thermal_status[0],
				devnode->thermal_status[1], devnode->thermal_status[2]);
		devnode->thermal_status[0] = 0;
		devnode->thermal_status[1] = 0;
		devnode->thermal_status[2] = 0;
		mutex_unlock(&devnode->lock);
	}

	return count;
}

static ssize_t use_cold_show(struct kobject *kobj, struct kobj_attribute *attr,
		char *buf)
{
	ssize_t count = 0;
	int mode = 0;

	exynos_acpm_tmu_get_use_cold(&mode);

	count += snprintf(buf + count, PAGE_SIZE, "%s\n",
			mode == DISABLE_USE_COLD ? "false" : "true");

	return count;
}

static ssize_t use_cold_store(struct kobject *kobj, struct kobj_attribute *attr,
		const char *buf, size_t count)
{
	int mode = 0;

	if (kstrtou32(buf, 10, &mode))
		return -EINVAL;

	if (mode != 0 && mode != 1) {
		pr_info("%s: usage >> echo [0/1] > /sys/kernel/thermal/use_cold\n", __func__);
		return -EINVAL;
	}

	exynos_acpm_tmu_set_use_cold(mode);

	return count;
}

static struct kobj_attribute thermal_status_attr = __ATTR(thermal_status, 0440, thermal_status_show, NULL);
static struct kobj_attribute use_cold_attr = __ATTR(use_cold, 0660, use_cold_show, use_cold_store);

#define create_s32_param_attr(name, pos)					\
	static ssize_t								\
name##_show(struct device *dev, struct device_attribute *devattr, 		\
		char *buf)							\
{										\
	struct platform_device *pdev = to_platform_device(dev);			\
	struct exynos_tmu_data *data = platform_get_drvdata(pdev);		\
										\
	if (data->pi_param) {							\
		s64 name;							\
										\
		exynos_acpm_tmu_get_pi_params(data->id, pos, &name);		\
		data->pi_param->name = (int)name;				\
										\
		return sprintf(buf, "%d\n", data->pi_param->name);		\
	} else {								\
		return -EIO;							\
	}									\
}										\
										\
	static ssize_t								\
	name##_store(struct device *dev, struct device_attribute *devattr, 	\
			const char *buf, size_t count)				\
	{									\
		struct platform_device *pdev = to_platform_device(dev);		\
		struct exynos_tmu_data *data = platform_get_drvdata(pdev);	\
		s32 value;							\
										\
		if (!data->pi_param)						\
			return -EIO;						\
										\
		if (kstrtos32(buf, 10, &value))					\
			return -EINVAL;						\
										\
		exynos_acpm_tmu_set_tmu_data(data->id, pos, 0, value);		\
		data->pi_param->name = value;					\
										\
		return count;							\
	}									\
	static DEVICE_ATTR_RW(name)

static DEVICE_ATTR(cooling_dev_state, S_IWUSR | S_IRUGO, cooling_dev_state_show, NULL);
static DEVICE_ATTR(polling_external, S_IWUSR | S_IRUGO, polling_external_show,
		polling_external_store);
static DEVICE_ATTR(polling_internal, S_IWUSR | S_IRUGO, polling_internal_show,
		polling_internal_store);
static DEVICE_ATTR(tmu_mode, S_IWUSR | S_IRUGO, tmu_mode_show, tmu_mode_store);
static DEVICE_ATTR(hotplug_out_temp, S_IWUSR | S_IRUGO, hotplug_out_temp_show,
		hotplug_out_temp_store);

static DEVICE_ATTR(hotplug_in_temp, S_IWUSR | S_IRUGO, hotplug_in_temp_show,
		hotplug_in_temp_store);

static DEVICE_ATTR(temp, S_IRUGO, temp_show, NULL);

#if IS_ENABLED(CONFIG_EXYNOS_EA_DTM)
#else
static DEVICE_ATTR_RW(sustainable_power);
create_s32_param_attr(k_po, TMU_DATA_K_PO);
create_s32_param_attr(k_pu, TMU_DATA_K_PU);
create_s32_param_attr(k_i, TMU_DATA_K_I);
create_s32_param_attr(i_max, TMU_DATA_I_MAX);
create_s32_param_attr(integral_cutoff, TMU_DATA_INTEGRAL_CUTOFF);
create_s32_param_attr(k_d, TMU_DATA_K_D);
#endif

static struct attribute *exynos_tmu_attrs[] = {
	&dev_attr_cooling_dev_state.attr,
	&dev_attr_polling_internal.attr,
	&dev_attr_polling_external.attr,
	&dev_attr_tmu_mode.attr,
	&dev_attr_hotplug_out_temp.attr,
	&dev_attr_hotplug_in_temp.attr,
#if IS_ENABLED(CONFIG_EXYNOS_EA_DTM)
#else
	&dev_attr_sustainable_power.attr,
	&dev_attr_k_po.attr,
	&dev_attr_k_pu.attr,
	&dev_attr_k_i.attr,
	&dev_attr_k_d.attr,
	&dev_attr_i_max.attr,
	&dev_attr_integral_cutoff.attr,
#endif
	&dev_attr_temp.attr,
	NULL,
};

static const struct attribute_group exynos_tmu_attr_group = {
	.attrs = exynos_tmu_attrs,
};

#define PARAM_NAME_LENGTH	25

#if IS_ENABLED(CONFIG_ECT)
static int exynos_tmu_ect_get_param(struct ect_pidtm_block *pidtm_block, char *name)
{
	int i;
	int param_value = -1;

	for (i = 0; i < pidtm_block->num_of_parameter; i++) {
		if (!strncasecmp(pidtm_block->param_name_list[i], name, PARAM_NAME_LENGTH)) {
			param_value = pidtm_block->param_value_list[i];
			break;
		}
	}

	return param_value;
}

static void exynos_tmu_apply_booting_args(struct exynos_tmu_data *data)
{
	int i, id = data->id;
	struct thermal_zone_device *tz = data->tzd;

	for (i = 0; i < TEMP_PARAM_NR; i++) {
		int *arg = &temp_args[i][0];

		if (!arg[0] && !arg[1] && !arg[2] && !arg[3] && !arg[4])
			continue;

		if (id != arg[0])
			continue;

		exynos_tmu_set_trip_temp(tz, data->trips[1], arg[1] * MCELSIUS);
		exynos_tmu_set_trip_temp(tz, data->trips[2], arg[2] * MCELSIUS);
		data->hotplug_in_threshold = arg[3];
		data->hotplug_out_threshold = arg[4];
		pr_info("Apply TMU Booting args tz: %d, start: %d, control: %d, hotin: %d, hotout: %d\n",
			arg[0], arg[1], arg[2], arg[3], arg[4]);
	}
}

static int exynos_tmu_parse_ect(struct exynos_tmu_data *data)
{
	struct thermal_zone_device *tz = data->tzd;
	int ntrips = 0;
	const char *tz_type;

	if (!tz)
		return -EINVAL;

	tz_type = thermal_zone_device_type(tz);

	if (!data->use_pi_thermal) {
		/* if pi thermal not used */
		void *thermal_block;
		struct ect_ap_thermal_function *function;
		int i, temperature;
		int hotplug_threshold_temp = 0, hotplug_flag = 0;
		unsigned int freq;

		thermal_block = ect_get_block(BLOCK_AP_THERMAL);
		if (thermal_block == NULL) {
			pr_err("Failed to get thermal block");
			return -EINVAL;
		}

		pr_info("%s %d thermal zone_name = %s\n", __func__, __LINE__, tz_type);

		function = ect_ap_thermal_get_function(thermal_block, (char *)tz_type);
		if (function == NULL) {
			pr_err("Failed to get thermal block %s", tz_type);
			return -EINVAL;
		}

		ntrips = data->num_trips;
		exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_TRIP_COUNT, 0, ntrips);
		pr_info("Trip count parsed from ECT : %d, ntrips: %d, zone : %s",
			function->num_of_range, ntrips, tz_type);

		for (i = 0; i < function->num_of_range; ++i) {
			struct thermal_trip *trip = data->trips[i];

			temperature = function->range_list[i].lower_bound_temperature;
			freq = function->range_list[i].max_frequency;
			exynos_tmu_set_trip_temp(tz, trip, temperature * MCELSIUS);

			pr_info("Parsed From ECT : [%d] Temperature : %d, frequency : %u\n",
					i, temperature, freq);

			if (function->range_list[i].flag != hotplug_flag) {
				if (function->range_list[i].flag != hotplug_flag) {
					hotplug_threshold_temp = temperature;
					hotplug_flag = function->range_list[i].flag;
					data->hotplug_out_threshold = temperature;

					if (i)
						data->hotplug_in_threshold = function->range_list[i-1].lower_bound_temperature;

					pr_info("[ECT]hotplug_threshold : %d\n", hotplug_threshold_temp);
					pr_info("[ECT]hotplug_in_threshold : %d\n", data->hotplug_in_threshold);
					pr_info("[ECT]hotplug_out_threshold : %d\n", data->hotplug_out_threshold);
				}
			}

			if (hotplug_threshold_temp != 0)
				data->hotplug_enable = true;
			else
				data->hotplug_enable = false;

		}
	} else {
		void *block;
		struct ect_pidtm_block *pidtm_block;
		struct exynos_pi_param *params;
		int i, temperature, value;
		int hotplug_out_threshold = 0, hotplug_in_threshold = 0;

		block = ect_get_block(BLOCK_PIDTM);
		if (block == NULL) {
			pr_err("Failed to get PIDTM block");
			return -EINVAL;
		}

		pr_info("%s %d thermal zone_name = %s\n", __func__, __LINE__, tz_type);

		pidtm_block = ect_pidtm_get_block(block, (char *)tz_type);
		if (pidtm_block == NULL) {
			pr_err("Failed to get PIDTM block %s", tz_type);
			return -EINVAL;
		}

		ntrips = data->num_trips;
		exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_TRIP_COUNT, 0, ntrips);
		pr_info("Trip count parsed from ECT : %d, ntrips: %d, zone : %s",
			pidtm_block->num_of_temperature, ntrips, tz_type);

		for (i = 0; i < pidtm_block->num_of_temperature; ++i) {
			struct thermal_trip *trip = data->trips[i];

			temperature = pidtm_block->temperature_list[i];
			exynos_tmu_set_trip_temp(tz, trip, temperature * MCELSIUS);
			pr_info("Parsed From ECT : [%d] Temperature : %d\n", i, temperature);
		}

		params = data->pi_param;

#if IS_ENABLED(CONFIG_EXYNOS_EA_DTM)
		pr_info("%s: now use EA DTM\n", __func__);
#else
		if ((value = exynos_tmu_ect_get_param(pidtm_block, "k_po")) != -1) {
			pr_info("Parse from ECT k_po: %d\n", value);
			params->k_po = int_to_frac(value);
		} else
			pr_err("Fail to parse k_po parameter\n");

		if ((value = exynos_tmu_ect_get_param(pidtm_block, "k_pu")) != -1) {
			pr_info("Parse from ECT k_pu: %d\n", value);
			params->k_pu = int_to_frac(value);
		} else
			pr_err("Fail to parse k_pu parameter\n");

		if ((value = exynos_tmu_ect_get_param(pidtm_block, "k_i")) != -1) {
			pr_info("Parse from ECT k_i: %d\n", value);
			params->k_i = int_to_frac(value);
		} else
			pr_err("Fail to parse k_i parameter\n");

		if ((value = exynos_tmu_ect_get_param(pidtm_block, "k_d")) != -1) {
			pr_info("Parse from ECT k_d: %d\n", value);
			params->k_d = int_to_frac(value);
		}

		/* integral_max */
		if ((value = exynos_tmu_ect_get_param(pidtm_block, "i_max")) != -1) {
			pr_info("Parse from ECT i_max: %d\n", value);
			params->i_max = value;
		} else
			pr_err("Fail to parse i_max parameter\n");

		if ((value = exynos_tmu_ect_get_param(pidtm_block, "integral_cutoff")) != -1) {
			pr_info("Parse from ECT integral_cutoff: %d\n", value);
			params->integral_cutoff = value;
		} else
			pr_err("Fail to parse integral_cutoff parameter\n");

		if ((value = exynos_tmu_ect_get_param(pidtm_block, "p_control_t")) != -1) {
			pr_info("Parse from ECT p_control_t: %d\n", value);
			params->sustainable_power = value;
		} else
			pr_err("Fail to parse p_control_t parameter\n");
#endif
		if ((value = exynos_tmu_ect_get_param(pidtm_block, "hotplug_out_threshold")) != -1) {
			pr_info("Parse from ECT hotplug_out_threshold: %d\n", value);
			hotplug_out_threshold = value;
		}

		if ((value = exynos_tmu_ect_get_param(pidtm_block, "hotplug_in_threshold")) != -1) {
			pr_info("Parse from ECT hotplug_in_threshold: %d\n", value);
			hotplug_in_threshold = value;
		}

		if (hotplug_out_threshold != 0 && hotplug_in_threshold != 0) {
			data->hotplug_out_threshold = hotplug_out_threshold;
			data->hotplug_in_threshold = hotplug_in_threshold;
			data->hotplug_enable = true;
		} else {
			data->hotplug_enable = false;
		}

		exynos_tmu_apply_booting_args(data);
	}
	return 0;
};
#endif

static void exynos_tmu_set_tmu_data(struct exynos_tmu_data *data)
{
	if (data->hotplug_enable) {
		exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_HOTPLUG_ENABLE,
				0, data->hotplug_enable);
		exynos_acpm_tmu_set_tmu_data(data->id,
				TMU_DATA_HOTPLUG_OUT_THRESHOLD,
				0, data->hotplug_out_threshold);
		exynos_acpm_tmu_set_tmu_data(data->id,
				TMU_DATA_HOTPLUG_IN_THRESHOLD,
				0, data->hotplug_in_threshold);
	}

	exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_INIT_DONE, 0, true);
}

static void exynos_tmu_set_pi_params(struct exynos_tmu_data *data)
{
	struct exynos_pi_param *params = data->pi_param;

	if (data->use_pi_thermal) {
		exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_USE_PI_THERMAL,
				0, data->use_pi_thermal);
		if (data->use_sync_pi_thermal) {
			exynos_acpm_tmu_set_tmu_data(data->id,
					TMU_DATA_USE_SYNC_PI_THERMAL,
					0, data->use_sync_pi_thermal);
		}
		exynos_acpm_tmu_set_tmu_data(data->id,
				TMU_DATA_TRIP_CONTROL_TEMP,
				0, params->trip_control_temp);
#if IS_ENABLED(CONFIG_EXYNOS_EA_DTM)
#else
		exynos_acpm_tmu_set_tmu_data(data->id,
				TMU_DATA_SUSTAINABLE_POWER,
				0, params->sustainable_power);
		exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_K_PO,
				0, params->k_po);
		exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_K_PU,
				0, params->k_pu);
		exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_K_I,
				0, params->k_i);
		if (params->k_d) {
			exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_K_D,
					0, params->k_d);
		}
		exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_I_MAX,
				0, params->i_max);
		exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_INTEGRAL_CUTOFF,
				0, params->integral_cutoff);
#endif
	}
}

static void exynos_tmu_register_hotplug_request(struct exynos_tmu_data *data)
{
	snprintf(data->cpuhp_name, THERMAL_NAME_LENGTH, "DTM_%s", data->tmu_name);
#if IS_ENABLED(CONFIG_SCHED_EMS)
	if (data->hotplug_completely_off)
		exynos_cpuhp_add_request(data->cpuhp_name, cpu_possible_mask);
	else
		ecs_request_register(data->cpuhp_name, cpu_possible_mask, ECS_MAX);
#endif

}

static int exynos_tmu_trip_update_cb(struct thermal_trip *trip, void *arg)
{
	struct exynos_tmu_data *data = (struct exynos_tmu_data *)arg;

	if (data->num_trips >= MAX_NUM_TRIPS)
		return -EINVAL;

	data->trips[data->num_trips++] = trip;

	return 0;
}

#if defined(CONFIG_MALI_DEBUG_KERNEL_SYSFS)
struct exynos_tmu_data *gpu_thermal_data;
#endif

static int exynos_thermal_create_debugfs(void);
static int exynos_tmu_probe(struct platform_device *pdev)
{
	struct exynos_tmu_data *data;
	int ret;
	struct kobject *kobj;
	struct device_node *np;

	data = devm_kzalloc(&pdev->dev, sizeof(struct exynos_tmu_data),
					GFP_KERNEL);
	if (!data)
		return -ENOMEM;

	platform_set_drvdata(pdev, data);
	mutex_init(&data->lock);

	ret = exynos_map_dt_data(pdev);
	if (ret)
		goto err_sensor;

	if (list_empty(&dtm_dev_list)) {
		np = of_find_node_by_name(NULL, "acpm_noti_tmu");
		if (np) {
			int size, ch_num;
			ret = esca_ipc_request_channel(np,
					exynos_tmu_callback_func,
					&ch_num, &size);
			if (ret) {
				dev_err(&pdev->dev, "Failed to initialize esca ipc\n");
				goto err_sensor;
			}
			pr_info("[esca_acpm_tmu] found node, ch %d\n", ch_num);
		}
		exynos_acpm_tmu_init(NULL);
		exynos_acpm_tmu_set_init(&cap);
	}

	data->tzd = devm_thermal_of_zone_register(&pdev->dev, 0, data,
						    data->hotplug_enable ?
						    &exynos_hotplug_sensor_ops :
						    &exynos_sensor_ops);
	if (IS_ERR(data->tzd)) {
		ret = PTR_ERR(data->tzd);
		dev_err(&pdev->dev, "Failed to register sensor: %d\n", ret);
		goto err_sensor;
	}

	data->external_polling = true;

	exynos_acpm_tmu_set_tmu_mode(data->id, THERMAL_DEVICE_DISABLED);
	thermal_zone_device_disable(data->tzd);

	thermal_zone_for_each_trip(data->tzd, exynos_tmu_trip_update_cb, data);

	INIT_LIST_HEAD(&data->instances);

#if IS_ENABLED(CONFIG_ECT)
	exynos_tmu_parse_ect(data);
#endif

	exynos_tmu_set_tmu_data(data);

	ret = exynos_tmu_initialize(pdev);
	if (ret) {
		dev_err(&pdev->dev, "Failed to initialize TMU\n");
		goto err_thermal;
	}

	if (data->hotplug_enable)
		exynos_tmu_register_hotplug_request(data);

	if (data->use_pi_thermal) {
		exynos_acpm_tmu_init_pi_work(data->id);
	}

	ret = sysfs_create_group(&pdev->dev.kobj, &exynos_tmu_attr_group);
	if (ret)
		dev_err(&pdev->dev, "cannot create exynos tmu attr group");

	mutex_lock(&data->lock);
	list_add_tail(&data->node, &dtm_dev_list);
	num_of_devices++;
	mutex_unlock(&data->lock);

	if (list_is_singular(&dtm_dev_list)) {
		u32 addr, size;
		ret = exynos_tmu_esca_callback_work_init(pdev);
		if (ret)
			return ret;

		ret = exynos_tmu_polling_work_init(pdev);
		if (ret)
			return ret;

		exynos_acpm_tmu_get_addr(TMU_IPC_GET_DSS_DUMP_ADDR,
						  &addr, &size);
		tmu_dump_phy = addr;
		tmu_dump_base = exynos_tmu_remap(addr, size);

		exynos_acpm_tmu_get_addr(TMU_IPC_GET_CUR_STATE_ADDR,
						  &addr, &size);
		extern_cur_state_phy = addr;
		extern_cur_state_base = exynos_tmu_remap(addr, size);
		extern_cur_state_size = size;

		log_num = dss_get_len_thermal_log();
		log_num = log_num < 20 ? 20 : log_num;
		if (log_num)
			tmu_dbginfo = vmalloc(sizeof(struct tmu_dbginfo)
					      * log_num);
		exynos_thermal_create_debugfs();

		kobj = kobject_create_and_add("exynos-thermal", kernel_kobj);
#if IS_ENABLED(CONFIG_DEBUG_SNAPSHOT)
		if (sysfs_create_bin_file(kobj, &thermal_log_bin_attr))
			dev_err(&pdev->dev, "Failed to create bin file\n");
#endif
		if (sysfs_create_file(kobj, &thermal_status_attr.attr))
			dev_err(&pdev->dev, "Failed to create thermal_status file\n");
		if (sysfs_create_file(kobj, &use_cold_attr.attr))
			dev_err(&pdev->dev, "Failed to create thermal_status file\n");
	}

	if (data->use_pi_thermal) {
		reset_pi_trips(data);
		exynos_tmu_set_pi_params(data);
	}
	if (data->polling_delay_off) {
		exynos_acpm_tmu_set_tmu_data(data->id,
					TMU_DATA_POLLING_DELAY_OFF,
					0, data->polling_delay_off);
	}

	if (data->polling_delay_on) {
		exynos_acpm_tmu_set_tmu_data(data->id, TMU_DATA_TRIP_SWITCH_ON,
				0, 1);
		exynos_acpm_tmu_set_tmu_data(data->id,
				TMU_DATA_POLLING_DELAY_ON,
				0, data->polling_delay_on);
	}

	if (data->polling_delay_off || data->polling_delay_on) {
		start_pi_polling(data, 0);
	}

	if (!IS_ERR(data->tzd)) {
		exynos_acpm_tmu_set_tmu_mode(data->id, THERMAL_DEVICE_ENABLED);
		thermal_zone_device_enable(data->tzd);
	}

#if !defined(CONFIG_EXYNOS_THERMAL_SUSPEND_ALL)
	data->nb.notifier_call = exynos_tmu_pm_notify;
	register_pm_notifier(&data->nb);
#endif

#if defined(CONFIG_MALI_DEBUG_KERNEL_SYSFS)
	if (data->id == EXYNOS_GPU_THERMAL_ZONE_ID)
		gpu_thermal_data = data;
#endif

#if IS_ENABLED(CONFIG_ISP_THERMAL)
	if (!strncmp(data->tmu_name, "ISP", 3))
		exynos_isp_cooling_init();
#endif

	exynos_tmu_control(pdev, true);

	device_enable_async_suspend(&pdev->dev);

	return 0;

err_thermal:
	devm_thermal_of_zone_unregister(&pdev->dev, data->tzd);
err_sensor:
	return ret;
}

static int exynos_tmu_suspend(struct device *dev)
{
#if !defined(CONFIG_EXYNOS_THERMAL_SUSPEND_ALL)
	struct platform_device *pdev;
#endif
	struct exynos_tmu_data *data;

	cp_call_mode = is_aud_on() && cap.acpm_irq;
#if defined(CONFIG_EXYNOS_THERMAL_SUSPEND_ALL)
	if (atomic_inc_return(&suspended_count) != 1)
		goto out;

	list_for_each_entry(data, &dtm_dev_list, node) {
		mutex_lock(&data->lock);
		data->enabled = false;
		mutex_unlock(&data->lock);
	}
	exynos_acpm_tmu_suspend_all(cp_call_mode);
#else
	pdev = to_platform_device(dev);
	data = platform_get_drvdata(pdev);

	exynos_acpm_tmu_set_tmu_mode(data->id, THERMAL_DEVICE_DISABLED);

	if (!cp_call_mode) {
		exynos_tmu_control(pdev, false);
	}

	if (atomic_inc_return(&suspended_count) != num_of_devices)
		goto out;

	/* Last device only */
	kthread_flush_work(&esca_tmu_cb.work);

	if (cp_call_mode) {
		exynos_acpm_tmu_set_cp_call();
		pr_info("%s: TMU suspend w/ AUD-on\n", __func__);
	} else {
		exynos_acpm_tmu_set_suspend(false);
		pr_info("%s: TMU suspend w/ AUD-off\n", __func__);
	}

#endif
out:
	dev->power.must_resume = true;

	return 0;
}

static int exynos_tmu_resume(struct device *dev)
{
	struct exynos_tmu_data *data;
#if !defined(CONFIG_EXYNOS_THERMAL_SUSPEND_ALL)
	struct platform_device *pdev;
	int temp, stat;
#endif


#if defined(CONFIG_EXYNOS_THERMAL_SUSPEND_ALL)
	if (atomic_fetch_dec(&suspended_count) != 1)
		return 0;

	exynos_acpm_tmu_resume_all(cp_call_mode);

	list_for_each_entry(data, &dtm_dev_list, node) {
		mutex_lock(&data->lock);
		data->enabled = true;
		mutex_unlock(&data->lock);
	}
#else
	pdev = to_platform_device(dev);
	data = platform_get_drvdata(pdev);
	exynos_acpm_tmu_set_tmu_mode(data->id, THERMAL_DEVICE_ENABLED);

	if (atomic_fetch_dec(&suspended_count) == num_of_devices) {
		/* First device only */
		exynos_acpm_tmu_set_resume();
	}

	if (!cp_call_mode) {
		exynos_tmu_control(pdev, true);
	}

	exynos_acpm_tmu_set_read_temp(data->id, &temp, &stat, NULL);

	pr_info("%s: thermal zone %d temp %d stat %d\n",
			__func__, thermal_zone_device_id(data->tzd), temp, stat);
#endif

	return 0;
}

static const struct dev_pm_ops exynos_tmu_pm_ops = {
	.suspend_late = exynos_tmu_suspend,
	.resume_early = exynos_tmu_resume,
};

static struct platform_driver exynos_tmu_driver = {
	.driver = {
		.name   = "exynos-tmu",
		.pm     =  &exynos_tmu_pm_ops,
		.of_match_table = exynos_tmu_match,
		.suppress_bind_attrs = true,
	},
	.probe = exynos_tmu_probe,
};

module_platform_driver(exynos_tmu_driver);

static void exynos_acpm_tmu_test_cp_call(bool mode)
{
	struct exynos_tmu_data *devnode;

	if (mode) {
		list_for_each_entry(devnode, &dtm_dev_list, node) {
			disable_irq(devnode->irq);
		}
		exynos_acpm_tmu_set_cp_call();
	} else {
		exynos_acpm_tmu_set_resume();
		list_for_each_entry(devnode, &dtm_dev_list, node) {
			enable_irq(devnode->irq);
		}
	}
}

VISIBLE_IF_KUNIT int emul_call_get(void *data, unsigned long long *val)
{
	*val = exynos_acpm_tmu_is_test_mode();

	return 0;
}
EXPORT_SYMBOL_IF_KUNIT(emul_call_get);

static int emul_call_set(void *data, unsigned long long val)
{
	int status = exynos_acpm_tmu_is_test_mode();

	if ((val == 0 || val == 1) && (val != status)) {
		exynos_acpm_tmu_set_test_mode(val);
		exynos_acpm_tmu_test_cp_call(val);
	}

	return 0;
}
DEFINE_SIMPLE_ATTRIBUTE(emul_call_fops, emul_call_get, emul_call_set, "%llu\n");

static int log_print_set(void *data, unsigned long long val)
{
	if (val == 0 || val == 1)
		exynos_acpm_tmu_log(val);

	return 0;
}
DEFINE_SIMPLE_ATTRIBUTE(log_print_fops, NULL, log_print_set, "%llu\n");

static int pi_trace_get(void *data, unsigned long long *val)
{
	exynos_acpm_tmu_get_pi_trace_mode(val);
	return 0;
}

static int pi_trace_set(void *data, unsigned long long val)
{
	if (val != 0 && val != 1)
		return 0;

	exynos_acpm_tmu_set_pi_trace_mode(val);
	return 0;
}
DEFINE_SIMPLE_ATTRIBUTE(pi_trace_fops, pi_trace_get, pi_trace_set, "%llu\n");

static u64 dfs_base_tick;
static ktime_t dfs_base_ktime;

static int exynos_thermal_dfs_show(struct seq_file *buf, void *d)
{
	struct exynos_tmu_data *data = NULL;
	ktime_t dfs_ktime;
	u64 dfs_tick = 0;

	exynos_acpm_tmu_get_dfs_time(&dfs_ktime, &dfs_tick);

	seq_printf(buf, "Elapsed time: %llu [ms]\n",
		   (dfs_ktime - dfs_base_ktime) / NSEC_PER_MSEC);
	seq_printf(buf, "DFS duration: %llu [ms]\n",
#if IS_ENABLED(CONFIG_EXYNOS_ESCA)
		(esca_time_calc(dfs_base_tick, dfs_tick)) / NSEC_PER_MSEC);
#else
		(acpm_time_calc(dfs_base_tick, dfs_tick)) / NSEC_PER_MSEC);
#endif

	list_for_each_entry(data, &dtm_dev_list, node) {
		int temp;

		if (!data->tzd)
			continue;

		exynos_get_temp(data->tzd, &temp);
		mutex_lock(&data->lock);
		seq_printf(buf, "NAME: %-9s trigger: %d\n",
			   data->tmu_name, data->dfs_triggered);
		mutex_unlock(&data->lock);
	}

	return 0;
}

static int exynos_thermal_dfs_open(struct inode *inode, struct file *file)
{
	return single_open(file, exynos_thermal_dfs_show, inode->i_private);
}

static ssize_t exynos_thermal_dfs_write(struct file *file, const char __user *user_buf,
					size_t count, loff_t *ppos)
{
	struct exynos_tmu_data *data = NULL;

	exynos_acpm_tmu_get_dfs_time(&dfs_base_ktime, &dfs_base_tick);

	list_for_each_entry(data, &dtm_dev_list, node) {
		int temp;

		if (!data->tzd)
			continue;

		data->external_polling = false;
		exynos_get_temp(data->tzd, &temp);
		mutex_lock(&data->lock);
		data->dfs_triggered = 0;
		mutex_unlock(&data->lock);
	}

	return count;
}

static const struct file_operations debug_dfs_fops = {
	.open		= exynos_thermal_dfs_open,
	.read		= seq_read,
	.write		= exynos_thermal_dfs_write,
	.llseek		= seq_lseek,
	.release	= single_release,
};

static struct dentry *debugfs_root;

static int exynos_thermal_create_debugfs(void)
{
	debugfs_root = debugfs_create_dir("exynos-thermal", NULL);
	if (!debugfs_root) {
		pr_err("Failed to create exynos thermal debugfs\n");
		return 0;
	}

	debugfs_create_file("emul_call", 0644, debugfs_root, NULL, &emul_call_fops);
	debugfs_create_file("log_print", 0644, debugfs_root, NULL, &log_print_fops);
	debugfs_create_file("pi_trace", 0644, debugfs_root, NULL, &pi_trace_fops);
	debugfs_create_file("dfs", 0640, debugfs_root, NULL, &debug_dfs_fops);
	return 0;
}

MODULE_DESCRIPTION("EXYNOS TMU Driver");
MODULE_LICENSE("GPL");

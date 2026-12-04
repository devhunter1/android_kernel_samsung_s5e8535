#include "include/exynos-system-profiler.h"
#include <linux/of.h>
#include <linux/of_platform.h>

void systempro_update_profile(int user);
void systempro_init_profile_data(void);
u32 systempro_update_mode(s32 id, int mode)
{

	if (profiler.system.enabled == 0 && mode == 1) {
        profiler.system.enabled = mode;
	}
	else if (profiler.system.enabled == 1 && mode == 0) {
		profiler.system.enabled = mode;
        return 0;
	}

	systempro_update_profile(PROFILER);

	return 0;
}

u64 systempro_get_network_rx_bytes(void) { return profiler.system.result[PROFILER].rx_bytes; };
u64 systempro_get_network_tx_bytes(void) { return profiler.system.result[PROFILER].tx_bytes; };
s32 systempro_get_thermistor_temp(u32 i)
{
	if (profiler.system.status_thermistor_init) {
		return profiler.system.result[PROFILER].thermistors[i];
	} else {
		return -1;
	}
}
void systempro_init_profile_data(void)
{
#if IS_ENABLED(CONFIG_EXYNOS_SENSORS_NTC_THERMISTOR)
	int status_ntc_driver = get_ntc_driver_status();
#else
	int status_ntc_driver = 0;
#endif
	int flag = status_ntc_driver && !profiler.system.status_thermistor_init;

	/* init borad thermistor thermal zone */
	if (flag) {
		int i;
		static const char *thermistor_labels[] = {"SOC0", "SOC1", "BAT", "CP", "WLBT", "RF1", "RF2"};

		for (i = 0; i < NUM_OF_THERMISTOR; i++) {
			profiler.system.tz_board_thermistors[i] = exynos_profiler_init_temp(thermistor_labels[i]);
		}
		profiler.system.status_thermistor_init = 1;
	}
}

struct profiler_fn_system system_fn_profiler = {
	.get_rx_bytes = &systempro_get_network_rx_bytes,
	.get_tx_bytes = &systempro_get_network_tx_bytes,
	.get_thermistor_temp = &systempro_get_thermistor_temp,
	.init_profile_data = &systempro_init_profile_data,
};

struct domain_fn system_fn_domain = {
    .update_mode		= &systempro_update_mode,
};

/************************************************************************
 *			Gathering system Information			*
 ************************************************************************/
static void systempro_update_network_profile(struct system_profile_result *result)
{
	network_device = dev_get_by_name(&init_net, profiler.system.inet_dev);
	if (!network_device) {
		pr_err("systempro: failed to get network device %s", profiler.system.inet_dev);
		return;
	} else {
		pr_info("systempro: successful to get network device %s", profiler.system.inet_dev);
		dev_get_stats(network_device, &network_traffic_stats);
		result->rx_bytes = network_traffic_stats.rx_bytes;
		result->tx_bytes = network_traffic_stats.tx_bytes;
		dev_put(network_device);
	}
	return;
}

static void systempro_update_board_thermistor_profile(struct system_profile_result *result)
{
	if (profiler.system.status_thermistor_init) {
		int i;
		for (i = 0; i < NUM_OF_THERMISTOR; i++) {
			if (profiler.system.tz_board_thermistors[i]) {
				s32 temperature = exynos_profiler_get_thermistor_temp(profiler.system.tz_board_thermistors[i]);
				result->thermistors[i] = temperature;
			}
		}
	}
}

void systempro_update_profile(int user)
{
	struct system_profile_result *result = &profiler.system.result[user];

	/* profiling board thermistor temperature */
	systempro_update_board_thermistor_profile(result);
	/* update network profile data */
	systempro_update_network_profile(result);
}

/************************************************************************
 *				INITIALIZATON				*
 ************************************************************************/

static int parse_dt(struct device_node *dn)
{
	int ret;

    /* un-necessary data */
	ret = of_property_read_s32(dn, "profiler-id", &profiler.system.profiler_id);
	if (ret)
		profiler.system.profiler_id = -1;	/* Don't support profiler */
	ret = of_property_read_string(dn, "inet-dev", &profiler.system.inet_dev);
	if (ret)
		profiler.system.inet_dev = "dummy0";
	return 0;
}

#ifdef CONFIG_EXYNOS_DEBUG_INFO
static void show_profiler_info(void)
{
	pr_info("================ system domain ================\n");
	if (profiler.system.profiler_id != -1)
		pr_info("support profiler domain(id=%d)\n", profiler.system.profiler_id);
}
#endif

static int exynos_system_profiler_probe(struct platform_device *pdev)
{
	int ret;

	/* get node of device tree */
	if (!pdev->dev.of_node) {
		pr_err("systempro: failed to get device tree\n");
		return -EINVAL;
	}
	profiler.dn = pdev->dev.of_node;

	/* Parse data from Device Tree to init domain */
	ret = parse_dt(profiler.dn);
	if (ret) {
		pr_err("systempro: failed to parse dt(ret: %d)\n", ret);
		return -EINVAL;
	}
	ret = exynos_profiler_register_system_domain(PROFILER_SYSTEM, &system_fn_domain, &system_fn_profiler);

#ifdef CONFIG_EXYNOS_DEBUG_INFO
	show_profiler_info();
#endif

	return ret;
}

static const struct of_device_id exynos_system_profiler_match[] = {
	{
		.compatible	= "samsung,exynos-system-profiler",
	},
	{},
};
MODULE_DEVICE_TABLE(of, exynos_system_profiler_match);

static struct platform_driver exynos_system_profiler_driver = {
	.probe		= exynos_system_profiler_probe,
	.driver	= {
		.name	= "exynos-system-profiler",
		.owner	= THIS_MODULE,
		.of_match_table = exynos_system_profiler_match,
	},
};

static int exynos_system_profiler_init(void)
{
	return platform_driver_register(&exynos_system_profiler_driver);
}
late_initcall(exynos_system_profiler_init);

MODULE_DESCRIPTION("Exynos system Profiler v2");
MODULE_LICENSE("GPL");

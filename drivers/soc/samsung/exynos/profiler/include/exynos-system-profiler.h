#ifndef __EXYNOS_SYSTEM_PROFILER_H__
#define __EXYNOS_SYSTEM_PROFILER_H__

#include "exynos-profiler-common.h"
#include <linux/netdevice.h>
#include <linux/rtnetlink.h>

struct net_device *network_device;
struct rtnl_link_stats64 network_traffic_stats;

struct system_profile_result {
	u64		rx_bytes;
	u64		tx_bytes;
	u32		thermistors[NUM_OF_THERMISTOR];
};

struct system_profiler {

	int enabled;

	s32 profiler_id;
	s32 status_thermistor_init;
	s32 status_inet_device_init;
	const char *inet_dev;
	struct thermal_zone_device *tz_board_thermistors[NUM_OF_THERMISTOR];
	struct system_profile_result result[NUM_OF_USER];
};
static struct profiler {
	struct device_node	*dn;
	struct kobject		*kobj;
	struct system_profiler system;
} profiler;

#endif /* # __EXYNOS_SYSTEM_PROFILER_H__ */

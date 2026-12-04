#if defined(CONFIG_SOC_S5E9965)
struct exynos_pm_qos_request {
	struct plist_node node;
	int exynos_pm_qos_class;
	struct delayed_work work; /* for exynos_pm_qos_update_request_timeout */
	char *func;
	unsigned int line;
	ktime_t time;
	bool nosync;
};
#endif

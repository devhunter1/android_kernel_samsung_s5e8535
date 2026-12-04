#ifndef _CPUDD_TEST_H
#define _CPUDD_TEST_H

struct exynos_cpufreq_domain *find_domain(int cpu);
int exynos_cpufreq_verify(struct cpufreq_policy_data *new_policy);
int dsufreq_init_stats(struct device_node *dn);

#endif /* _CPUDD_TEST_H */

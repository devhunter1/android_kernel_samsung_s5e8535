#ifndef EXYNOS_PERF_FPS_H
#define EXYNOS_PERF_FPS_H __FILE__

struct xperf_profiler_fn {
	void (*get_frame_cnt)(u64 *cnt, ktime_t *time);
};

#if IS_ENABLED(CONFIG_EXYNOS_PERF)
extern void xperf_profiler_register_fn(struct xperf_profiler_fn *fn);
#else
static inline void xperf_profiler_register_fn(struct xperf_profiler_fn *fn) { };
#endif /* CONFIG_EXYNOS_PERF */

#endif /* EXYNOS_PERF_FPS_H */

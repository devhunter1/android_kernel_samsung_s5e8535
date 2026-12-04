#undef TRACE_SYSTEM
#define TRACE_SYSTEM ufs_exynos_perf

#if !defined(_TRACE_UFS_EXYNOS_PERF_H) || defined(TRACE_HEADER_MULTI_READ)
#define _TRACE_UFS_EXYNOS_PERF_H

#include <linux/tracepoint.h>

#define PERF_OP				\
	EM(UFS_PERF_OP_R)		\
	EM(UFS_PERF_OP_W)		\
	EMe(UFS_PERF_OP_NONE)

#define CTRL_OP				\
	EM(CTRL_OP_NONE)		\
	EM(CTRL_OP_DOWN)		\
	EMe(CTRL_OP_UP)

#undef EM
#undef EMe
#define EM(a)	TRACE_DEFINE_ENUM(a);
#define EMe(a)	TRACE_DEFINE_ENUM(a);

PERF_OP
CTRL_OP

#undef EM
#undef EMe
#define EM(a)	{ a, #a },
#define EMe(a)	{ a, #a }

DECLARE_EVENT_CLASS(ufs_perf_one_int,

	TP_PROTO(int i),

	TP_ARGS(i),

	TP_STRUCT__entry(
		__field(int,	i)
	),

	TP_fast_assign(
		__entry->i = i;
	),

	TP_printk("%d", __entry->i)
);

DECLARE_EVENT_CLASS(ufs_perf_three_int,

	TP_PROTO(int i, int j, int k),

	TP_ARGS(i, j, k),

	TP_STRUCT__entry(
		__field(int,	i)
		__field(int,	j)
		__field(int,	k)
	),

	TP_fast_assign(
		__entry->i = i;
		__entry->j = j;
		__entry->k = k;
	),

	TP_printk("%d, %d, %d", __entry->i, __entry->j, __entry->k)
);

TRACE_EVENT(ufs_perf_stat,
	TP_PROTO(bool is_cp_time, unsigned long long diff, unsigned long period,
		long long cp_time, long long cur_time,
		unsigned long count, unsigned long th_count,
		int locked, int active),

	TP_ARGS(is_cp_time, diff, period, cp_time, cur_time, count, th_count, locked, active),

	TP_STRUCT__entry(
		__field(bool,	is_cp_time)
		__field(unsigned long long,	diff)
		__field(unsigned long,	period)
		__field(long long,	cp_time)
		__field(long long,	cur_time)
		__field(unsigned long,	count)
		__field(unsigned long,	th_count)
		__field(int,	locked)
		__field(int,	active)
	),

	TP_fast_assign(
		__entry->is_cp_time	= is_cp_time;
		__entry->diff	   = diff;
		__entry->period    = period;
		__entry->cp_time   = cp_time;
		__entry->cur_time  = cur_time;
		__entry->count     = count;
		__entry->th_count  = th_count;
		__entry->locked    = locked;
		__entry->active    = active;
	),

	TP_printk("%d: %llu (%lu, %lld, %lld) (%lu, %lu) | %d, %d,",
		__entry->is_cp_time,
		__entry->diff,
		__entry->period,
		__entry->cp_time,
		__entry->cur_time,
		__entry->count,
		__entry->th_count,
		__entry->locked,
		__entry->active)

);

DEFINE_EVENT(ufs_perf_one_int, ufs_perf_lock_,

	TP_PROTO(int i),

	TP_ARGS(i)
);

DEFINE_EVENT(ufs_perf_three_int, ufs_perf_issue,

	TP_PROTO(int is_big, int op, int len),

	TP_ARGS(is_big, op, len)
);

TRACE_EVENT(ufs_perf,
	TP_PROTO(const char *event, int op, u32 seq_cnt, s64 time, u32 len, int level),

	TP_ARGS(event, op, seq_cnt, time, len, level),

	TP_STRUCT__entry(
		__string(event, event)
		__field(int, op)
		__field(u32, seq_cnt)
		__field(s64, time)
		__field(u32, len)
		__field(int, level)
	),

	TP_fast_assign(
		__assign_str(event);
		__entry->op = op;
		__entry->seq_cnt = seq_cnt;
		__entry->time = time;
		__entry->len = len;
		__entry->level = level;
	),

	TP_printk(
		"%s: %s: seq_cnt: %u, time: %lld usec, len= %u, level: %d",
		__get_str(event),
		__print_symbolic(__entry->op, PERF_OP),
		__entry->seq_cnt, __entry->time,
		__entry->len,
		__entry->level
	)
);

TRACE_EVENT(ufs_perf_lock,

	TP_PROTO(const char *event, int i),

	TP_ARGS(event, i),

	TP_STRUCT__entry(
		__string(event, event)
		__field(int,	i)
	),

	TP_fast_assign(
		__assign_str(event);
		__entry->i = i;
	),

	TP_printk("%s: %s",
		__get_str(event),
		__print_symbolic(__entry->i, CTRL_OP))
);

TRACE_EVENT(ufs_perf_gear,
	TP_PROTO(const char *event, int p, int n),

	TP_ARGS(event, p, n),

	TP_STRUCT__entry(
		__string(event, event)
		__field(int,	p)
		__field(int,	n)
	),

	TP_fast_assign(
		__assign_str(event);
		__entry->p = p;
		__entry->n = n;
	),

	TP_printk("prev-gear: %d, change-gear: %d",
		__entry->p, __entry->n)
);

TRACE_EVENT(ufs_perf_level,
	TP_PROTO(const char *event, int level, int tp),

	TP_ARGS(event, level, tp),

	TP_STRUCT__entry(
		__string(event, event)
		__field(int,	level)
		__field(int,	tp)
	),

	TP_fast_assign(
		__assign_str(event);
		__entry->level = level;
		__entry->tp = tp;
	),

	TP_printk("perf->level: %d, %d", __entry->level, __entry->tp)
);

DECLARE_EVENT_CLASS(ufshcd_profiling_template,
	TP_PROTO(const char *dev_name, const char *profile_info, s64 time_us,
		 int err),

	TP_ARGS(dev_name, profile_info, time_us, err),

	TP_STRUCT__entry(
		__string(dev_name, dev_name)
		__string(profile_info, profile_info)
		__field(s64, time_us)
		__field(int, err)
	),

	TP_fast_assign(
		__assign_str(dev_name);
		__assign_str(profile_info);
		__entry->time_us = time_us;
		__entry->err = err;
	),

	TP_printk("%s: %s: took %lld usecs, err %d",
		__get_str(dev_name), __get_str(profile_info),
		__entry->time_us, __entry->err)
);

DEFINE_EVENT(ufshcd_profiling_template, ufshcd_profile_hibern8,
	TP_PROTO(const char *dev_name, const char *profile_info, s64 time_us,
		 int err),
	TP_ARGS(dev_name, profile_info, time_us, err));
#endif /* _TRACE_UFS_EXYNOS_PERF_H */

/* This part must be outside protection */
#include <trace/define_trace.h>

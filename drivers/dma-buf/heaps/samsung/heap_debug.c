// SPDX-License-Identifier: GPL-2.0
/*
 * Heap debugging implementation
 *
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 * Author: <hyesoo.yu@samsung.com> for Samsung
 */
#include <linux/debugfs.h>
#include <linux/dma-buf.h>
#include <linux/dma-heap.h>
#include <linux/err.h>
#include <linux/highmem.h>
#include <linux/ktime.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/scatterlist.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <linux/rwlock.h>

#include <trace/hooks/mm.h>

#include "heap_private.h"

/*
 * Implementation of the event related to the pool.
 */
#define DEFAULT_EVENT_LOG	2048
#define EVENT_POOL_CLAMP_ID(id) ((id) & (DEFAULT_EVENT_LOG - 1))

static atomic_t dma_heap_pool_eventid;

static char * const dma_heap_pool_event_name[] = {
	"alloc",
	"free",
	"shrink",
	"prefetch",
	"fallback",
};

static struct dma_heap_pool_event {
	ktime_t timestamp;
	unsigned int protid;
	size_t requested;
	long changed;
	long remained;
	enum dma_heap_pool_event_type type;
} dma_heap_pool_events[DEFAULT_EVENT_LOG];

void dma_heap_event_pool_record(enum dma_heap_pool_event_type type, unsigned int protid,
				size_t size, long diff, long pool_size)
{
	int idx = EVENT_POOL_CLAMP_ID(atomic_inc_return(&dma_heap_pool_eventid));
	struct dma_heap_pool_event *event = &dma_heap_pool_events[idx];

	event->timestamp = ktime_get();
	event->protid = protid;
	event->type = type;
	event->requested = size;
	event->changed = diff;
	event->remained = pool_size;
}

/*
 * Implementation of the event for interfaces related to performance.
 * It is used for performance measurement mainly. The number of logs can
 * increse dynamically and specific log can be enabled or disabled as needed.
 */
static unsigned long dma_heap_eventid;
static DEFINE_SPINLOCK(event_lock);
static unsigned long event_flags =
	BIT(DMA_HEAP_EVENT_ALLOC) |
	BIT(DMA_HEAP_EVENT_FREE) |
	BIT(DMA_HEAP_EVENT_PROT) |
	BIT(DMA_HEAP_EVENT_UNPROT) |
	BIT(DMA_HEAP_EVENT_SWAPOUT) |
	BIT(DMA_HEAP_EVENT_SWAPIN) |
	BIT(DMA_HEAP_EVENT_FLUSH) |
	BIT(DMA_HEAP_EVENT_DEFERFREE);

static unsigned long dma_event_skipus;
static unsigned long dma_heap_event_logcount = DEFAULT_EVENT_LOG;

static inline unsigned long dma_heap_event_clamp_id(unsigned long id)
{
	/*
	 * logcount is set to a power of 2.
	 */
	return id & (dma_heap_event_logcount - 1);
}

static char * const dma_heap_event_name[] = {
	"alloc",
	"free",
	"prot",
	"unprot",
	"flush",
	"page_pool_alloc",
	"map",
	"unmap",
	"swapout",
	"swapin",
	"cpu_begin",
	"cpu_end",
	"cpu_partial_begin",
	"cpu_partial_end",
	"mmap",
	"vmap",
	"deferfree",
	"dma_flush",
	"iova_alloc",
	"iova_release",
	"iova_get",
	"iova_put",
	"iova_swapout",
	"iova_swapin",
	"trace_alloc",
	"trace_free",
	"trace_map",
	"trace_unmap",
	"trace_mmap",
	"trace_munmap",
};
#define num_dma_heap_events ARRAY_SIZE(dma_heap_event_name)

struct dma_heap_event {
	ktime_t begin;
	ktime_t done;
	unsigned char heapname[16];
	size_t size;
	unsigned long ino;
	enum dma_heap_event_type type;
};
static struct dma_heap_event *dma_heap_events;

void __dma_heap_event_record(enum dma_heap_event_type type, const char *name,
			     size_t size, ktime_t begin, unsigned long ino)
{
	struct dma_heap_event *event;
	unsigned long flags;
	ktime_t done = ktime_get();

	if (!(BIT(type) & event_flags))
		return;

	if (ktime_us_delta(done, begin) < dma_event_skipus)
		return;

	spin_lock_irqsave(&event_lock, flags);

	if (!dma_heap_events) {
		spin_unlock_irqrestore(&event_lock, flags);
		return;
	}

	event = &dma_heap_events[dma_heap_event_clamp_id(dma_heap_eventid++)];

	event->begin = begin;
	event->done = done;
	strscpy(event->heapname, name, sizeof(event->heapname));
	event->size = size;
	event->type = type;
	event->ino = ino;

	spin_unlock_irqrestore(&event_lock, flags);
}

void dma_heap_event_record(enum dma_heap_event_type type, struct dma_buf *dmabuf, ktime_t begin)
{
	struct samsung_dma_buffer *buffer = dmabuf->priv;

	__dma_heap_event_record(type, dmabuf->exp_name, dmabuf->size, begin, buffer->i_node);
}

#ifdef CONFIG_DEBUG_FS
static int dma_heap_event_pool_show(struct seq_file *s, void *unused)
{
	int index = EVENT_POOL_CLAMP_ID(atomic_read(&dma_heap_pool_eventid) + 1);
	int i = index;

	seq_printf(s, "%14s %16s %16s %10s %10s %10s\n",
		   "timestamp", "type", "protid", "request(kb)", "changed(kb)", "remained(kb");

	do {
		struct dma_heap_pool_event *event = &dma_heap_pool_events[EVENT_POOL_CLAMP_ID(i)];
		struct timespec64 ts = ktime_to_timespec64(event->timestamp);

		if (ts.tv_sec == 0 && ts.tv_nsec == 0)
			continue;

		seq_printf(s, "[%06lld.%06ld]", ts.tv_sec, ts.tv_nsec / NSEC_PER_USEC);
		seq_printf(s, "%16s %16u %10zd %10ld %10ld", dma_heap_pool_event_name[event->type],
			   event->protid, event->requested >> 10,
			   event->changed >> 10, event->remained >> 10);
		seq_puts(s, "\n");
	} while (EVENT_POOL_CLAMP_ID(++i) != index);

	return 0;
}

static int dma_heap_pool_event_open(struct inode *inode, struct file *file)
{
	return single_open(file, dma_heap_event_pool_show, inode->i_private);
}

static const struct file_operations dma_heap_pool_event_fops = {
	.open = dma_heap_pool_event_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static int dma_heap_event_show(struct seq_file *s, void *unused)
{
	int i, end;
	unsigned long flags;

	seq_printf(s, "%14s %18s %16s %16s %16s %10s\n",
		   "timestamp", "event", "name", "inode", "size(kb)", "elapsed(us)");

	spin_lock_irqsave(&event_lock, flags);

	if (!dma_heap_events) {
		spin_unlock_irqrestore(&event_lock, flags);
		return 0;
	}

	i = end = dma_heap_event_clamp_id(dma_heap_eventid);

	do {
		struct dma_heap_event *event;
		long elapsed;
		struct timespec64 ts;

		event = &dma_heap_events[dma_heap_event_clamp_id(i)];
		elapsed = ktime_us_delta(event->done, event->begin);

		if (elapsed == 0)
			continue;

		ts = ktime_to_timespec64(event->begin);

		seq_printf(s, "[%06lld.%06ld]", ts.tv_sec, ts.tv_nsec / NSEC_PER_USEC);
		seq_printf(s, "%18s %16s %16lu %16zd %10ld", dma_heap_event_name[event->type],
			   event->heapname, event->ino, event->size >> 10, elapsed);

		if (elapsed > 30 * USEC_PER_MSEC)
			seq_puts(s, " *");

		seq_puts(s, "\n");
	} while (dma_heap_event_clamp_id(++i) != end);

	spin_unlock_irqrestore(&event_lock, flags);

	return 0;
}

static int dma_heap_event_open(struct inode *inode, struct file *file)
{
	return single_open(file, dma_heap_event_show, inode->i_private);
}

static const struct file_operations dma_heap_event_fops = {
	.open = dma_heap_event_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static ssize_t dma_heap_event_skipus_read(struct file *file, char __user *user_buf,
					  size_t count, loff_t *ppos)
{
	char buf[32];
	int ret;

	ret = snprintf(buf, sizeof(buf), "skipus: %lu\n", dma_event_skipus);
	if (ret < 0)
		return ret;

	return simple_read_from_buffer(user_buf, count, ppos, buf, ret);
}

static ssize_t dma_heap_event_skipus_write(struct file *file, const char __user *user_buf,
					   size_t count, loff_t *ppos)
{
	unsigned long value;

	if (kstrtoul_from_user(user_buf, count, 0, &value) == 0) {
		dma_event_skipus = value;
		return count;
	}

	return -EINVAL;
}

static const struct file_operations dma_heap_event_skipus_fops = {
	.open = simple_open,
	.read = dma_heap_event_skipus_read,
	.write = dma_heap_event_skipus_write,
	.llseek = default_llseek,
};

static int dma_heap_event_setup_show(struct seq_file *m, void *v)
{
	int i;

	seq_printf(m, "eventflag: %#lx\n", event_flags);
	for (i = 0; i < num_dma_heap_events; i++)
		seq_printf(m, "%#lx : %s\n", BIT(i), dma_heap_event_name[i]);

	return 0;
}

static ssize_t dma_heap_event_setup_write(struct file *file, const char __user *user_buf,
					  size_t count, loff_t *ppos)
{
	unsigned long value;

	if (kstrtoul_from_user(user_buf, count, 0, &value) == 0) {
		if (file->f_flags & O_APPEND)
			event_flags |= value;
		else
			event_flags = value;
		return count;
	}

	return -EINVAL;
}

static int dma_heap_event_setup_open(struct inode *inode, struct file *file)
{
	return single_open(file, dma_heap_event_setup_show, inode->i_private);
}

static const struct file_operations dma_heap_event_setup_fops = {
	.open = dma_heap_event_setup_open,
	.read = seq_read,
	.write = dma_heap_event_setup_write,
	.llseek = seq_lseek,
	.release = single_release,
};

static ssize_t dma_heap_event_logcount_read(struct file *file, char __user *user_buf,
					   size_t count, loff_t *ppos)
{
	char buf[32];
	int ret;

	ret = snprintf(buf, sizeof(buf), "logcount: %lu\n", dma_heap_event_logcount);
	if (ret < 0)
		return ret;

	return simple_read_from_buffer(user_buf, count, ppos, buf, ret);
}

static ssize_t dma_heap_event_logcount_write(struct file *file, const char __user *user_buf,
					    size_t count, loff_t *ppos)
{
	struct dma_heap_event *events;
	unsigned long value, flags;

	if (kstrtoul_from_user(user_buf, count, 0, &value) != 0)
		return -EINVAL;

	value = roundup_pow_of_two(value);

	if (value < DEFAULT_EVENT_LOG)
		return -EINVAL;

	if (value > (DEFAULT_EVENT_LOG << 5))
		return -EINVAL;

	events = kvzalloc(sizeof(struct dma_heap_event) * value, GFP_KERNEL);
	if (!events)
		return -ENOMEM;

	spin_lock_irqsave(&event_lock, flags);
	if (dma_heap_events)
		kvfree(dma_heap_events);

	dma_heap_event_logcount = value;
	dma_heap_events = events;
	dma_heap_eventid = 0;

	spin_unlock_irqrestore(&event_lock, flags);

	return count;
}

static const struct file_operations dma_heap_event_logcount_fops = {
	.open = simple_open,
	.read = dma_heap_event_logcount_read,
	.write = dma_heap_event_logcount_write,
	.llseek = default_llseek,
};

void dma_heap_debug_init(void)
{
	struct dentry *event_dir, *root;

	dma_heap_events = kvzalloc(sizeof(*dma_heap_events) * dma_heap_event_logcount, GFP_KERNEL);

	root = debugfs_create_dir("dma_heap", NULL);
	event_dir = debugfs_create_dir("event", root);

	debugfs_create_file("events", 0444, event_dir, NULL, &dma_heap_event_fops);
	debugfs_create_file("setup", 0644, event_dir, NULL, &dma_heap_event_setup_fops);
	debugfs_create_file("logcount", 0644, event_dir, NULL, &dma_heap_event_logcount_fops);
	debugfs_create_file("pagepool_events", 0444, root, NULL, &dma_heap_pool_event_fops);
	debugfs_create_file("skipus", 0644, event_dir, NULL, &dma_heap_event_skipus_fops);
}
#endif

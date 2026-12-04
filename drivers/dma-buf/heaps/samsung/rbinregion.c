// SPDX-License-Identifier: GPL-2.0
/*
 * Common implementations for rbin memory region management.
 *
 * Copyright (c) 2021 Samsung Electronics Co., Ltd.
 */

#include <linux/kthread.h>
#include <linux/freezer.h>
#include <linux/gcma.h>
#include <linux/sec_mm.h>
#include <linux/slab.h>
#include <linux/swap.h>
#include <trace/hooks/mm.h>

#include "rbinregion.h"

#define RBIN_TIMEOUT (5 * HZ) /* 5 sec */
static struct rbin_region region;

/* api for gen pool allocation */
static void get_dmabuf_rbin(void)
{
	unsigned long flags;

	spin_lock_irqsave(&region.lock, flags);
	/* disable cleancache ops for a while */
	region.cc_disabled = true;
	region.timeout = jiffies + RBIN_TIMEOUT;
	region.dmabuf_inflight++;
	spin_unlock_irqrestore(&region.lock, flags);
}

static void put_dmabuf_rbin(void)
{
	unsigned long flags;

	spin_lock_irqsave(&region.lock, flags);
	region.dmabuf_inflight--;
	spin_unlock_irqrestore(&region.lock, flags);
}

static phys_addr_t dmabuf_rbin_allocate(unsigned long size)
{
	unsigned long paddr;

	get_dmabuf_rbin();
	paddr = gen_pool_alloc(region.gen_pool, size);
	if (!paddr) {
		paddr = -ENOMEM;
		goto out;
	}
	gcma_alloc_range(PFN_DOWN(paddr), PFN_DOWN(paddr + size - 1));
out:
	put_dmabuf_rbin();

	return paddr;
}

static void dmabuf_rbin_free(phys_addr_t addr, unsigned long size)
{
	if (IS_ERR_VALUE(addr))
		return;

	gcma_free_range(PFN_DOWN(addr), PFN_DOWN(addr + size - 1));
	gen_pool_free(region.gen_pool, addr, size);
}

/* helper functions for statistics */
static unsigned long get_rbin_stat(enum rbin_stat_type type)
{
	return (unsigned long)atomic_read(&region.stats[type]);
}

void add_rbin_stat(int nr_pages, enum rbin_stat_type type)
{
	atomic_add(nr_pages, &region.stats[type]);
}

void sub_rbin_stat(int nr_pages, enum rbin_stat_type type)
{
	atomic_sub(nr_pages, &region.stats[type]);
}


/* rbin page pool implementation */
static void rbin_page_pool_free(struct rbin_page_pool *pool, struct page *page)
{
	int index;

	if (PageHighMem(page))
		index = POOL_HIGHPAGE;
	else
		index = POOL_LOWPAGE;

	spin_lock(&pool->lock);
	list_add_tail(&page->lru, &pool->items[index]);
	pool->count[index]++;
	spin_unlock(&pool->lock);
}

static struct page *rbin_page_pool_remove(struct rbin_page_pool *pool, int index)
{
	struct page *page;

	spin_lock(&pool->lock);
	page = list_first_entry_or_null(&pool->items[index], struct page, lru);
	if (page) {
		pool->count[index]--;
		list_del(&page->lru);
	}
	spin_unlock(&pool->lock);

	return page;
}

static struct page *rbin_page_pool_fetch(struct rbin_page_pool *pool)
{
	struct page *page = NULL;

	page = rbin_page_pool_remove(pool, POOL_HIGHPAGE);
	if (!page)
		page = rbin_page_pool_remove(pool, POOL_LOWPAGE);

	return page;
}

static inline void do_expand(struct page *page, unsigned int nr_pages)
{
	unsigned int rem_nr_pages;
	unsigned int order;
	unsigned int total_nr_pages;
	unsigned int free_nr_page;
	struct page *free_page;
	struct rbin_page_pool *pool;

	total_nr_pages = page_private(page) >> PAGE_SHIFT;
	rem_nr_pages = total_nr_pages - nr_pages;
	free_page = page + total_nr_pages;

	while (rem_nr_pages) {
		order = ilog2(rem_nr_pages);
		free_nr_page = 1 << order;
		free_page -= free_nr_page;
		set_page_private(free_page, free_nr_page << PAGE_SHIFT);
		pool = region.page_pool[order];
		rbin_page_pool_free(pool, free_page);
		rem_nr_pages -= free_nr_page;
	}
	set_page_private(page, nr_pages << PAGE_SHIFT);
}

struct page *alloc_rbin_page_from_pool(unsigned long size)
{
	struct page *page = NULL;
	unsigned int size_order = get_order(size);
	unsigned int nr_pages = size >> PAGE_SHIFT;
	int order;

	if (!get_rbin_stat(POOL_PAGES))
		return NULL;

	/* try the same or higher order */
	for (order = MAX_RBIN_ORDER; order >= 0; order--) {
		if (order < size_order)
			continue;
		page = rbin_page_pool_fetch(region.page_pool[order]);
		if (!page)
			continue;
		if (nr_pages < (1 << order))
			do_expand(page, nr_pages);
		goto done;
	}

	/* try lower order */
	for (order = 0; order <= MAX_RBIN_ORDER; order++) {
		if (order >= size_order)
			continue;
		page = rbin_page_pool_fetch(region.page_pool[order]);
		if (!page)
			continue;
		goto done;
	}
done:
	if (page)
		sub_rbin_stat(page_private(page) >> PAGE_SHIFT, POOL_PAGES);
	return page;
}

struct page *alloc_rbin_page(unsigned long size, unsigned long *last_size)
{
	struct page *page = ERR_PTR(-ENOMEM);
	phys_addr_t paddr = -ENOMEM;
	void *addr;
	int order;

	order = min(get_order(*last_size), get_order(size));
	for (; order >= 0; order--) {
		size = min_t(unsigned long, size, PAGE_SIZE << order);
		paddr = dmabuf_rbin_allocate(size);
		if (paddr == -ENOMEM)
			continue;
		if (paddr == -EBUSY)
			page = ERR_PTR(-EBUSY);
		break;
	}

	if (!IS_ERR_VALUE(paddr)) {
		page = phys_to_page(paddr);
		INIT_LIST_HEAD(&page->lru);
		addr = page_address(page);
		memset(addr, 0, size);
		set_page_private(page, size);
		*last_size = size;
	}
	return page;
}

void free_rbin_page(struct page *page)
{
	dmabuf_rbin_free(page_to_phys(page), page_private(page));
}

void wake_rbin_prereclaim(void)
{
	if (IS_ERR_OR_NULL(region.task))
		return;
	region.task_run = 1;
	wake_up(&region.waitqueue);
}
EXPORT_SYMBOL_GPL(wake_rbin_prereclaim);

void wake_rbin_shrink(void)
{
	if (IS_ERR_OR_NULL(region.task_shrink))
		return;
	region.shrink_run = 1;
	wake_up(&region.waitqueue);
}

static struct cpumask rbin_cpumask;

void set_rbin_cpumask(int first_cpu, int last_cpu)
{
	int i;

	cpumask_clear(&rbin_cpumask);
	for (i = first_cpu; i <= last_cpu; i++)
		cpumask_set_cpu(i, &rbin_cpumask);
}

static int rbin_cpu_online(unsigned int cpu)
{
	if (cpumask_any_and(cpu_online_mask, &rbin_cpumask) < nr_cpu_ids) {
		/* One of our CPUs online: restore mask */
		set_cpus_allowed_ptr(region.task, &rbin_cpumask);
		set_cpus_allowed_ptr(region.task_shrink, &rbin_cpumask);
	}
	return 0;
}

static int rbin_prereclaim(void *data)
{
	struct rbin_page_pool *pool;
	struct page *page;
	unsigned long size = PAGE_SIZE << MAX_RBIN_ORDER;
	unsigned long last_size;
	unsigned long jiffies_bstop;
	unsigned int order;

	if (!cpumask_empty(&rbin_cpumask))
		set_cpus_allowed_ptr(current, &rbin_cpumask);

	while (true) {
		wait_event_freezable(region.waitqueue, region.task_run);
		jiffies_bstop = jiffies + (HZ / 10);
		last_size = size;
		while (true) {
			page = alloc_rbin_page(size, &last_size);
			if (PTR_ERR(page) == -ENOMEM)
				break;
			if (PTR_ERR(page) == -EBUSY) {
				if (time_is_after_jiffies(jiffies_bstop))
					continue;
				else
					break;
			}
			last_size = page_private(page);
			order = get_order(page_private(page));
			pool = region.page_pool[order];
			rbin_page_pool_free(pool, page);
			add_rbin_stat(1 << order, POOL_PAGES);
		}
		region.task_run = 0;
	}
	return 0;
}

static int rbin_shrink(void *data)
{
	struct page *page;
	unsigned long size = PAGE_SIZE << MAX_RBIN_ORDER;

	if (!cpumask_empty(&rbin_cpumask))
		set_cpus_allowed_ptr(current, &rbin_cpumask);

	while (true) {
		wait_event_freezable(region.waitqueue, region.shrink_run);
		while ((page = alloc_rbin_page_from_pool(size)) != NULL)
			free_rbin_page(page);
		region.shrink_run = 0;
	}
	return 0;
}

static inline bool is_refill_blocked(void)
{
	if (time_after(jiffies, region.last_jiffies + RBIN_TIMEOUT))
		region.refill_blocked = false;
	return region.refill_blocked;
}

static ssize_t refill_mode_show(struct kobject *kobj,
		struct kobj_attribute *attr, char *buf)
{
	return sprintf(buf, "%d\n", is_refill_blocked());
}

static ssize_t refill_mode_store(struct kobject *kobj,
		struct kobj_attribute *attr,
		const char *buf, size_t count)
{
	int mode;
	int err;

	err = kstrtoint(buf, 10, &mode);
	if (err || mode > 1 || mode < 0)
		return -EINVAL;

	region.refill_blocked = !!mode;
	region.last_jiffies = jiffies;
	return count;
}

static struct kobj_attribute refill_mode_attr = __ATTR_RW(refill_mode);

static struct attribute *rbin_attrs[] = {
	&refill_mode_attr.attr,
	NULL,
};
ATTRIBUTE_GROUPS(rbin);

static bool rbin_cc_store_page_disabled(void)
{
	unsigned long flags;
	bool ret = true;

	spin_lock_irqsave(&region.lock, flags);
	if (time_before(region.timeout, jiffies) &&
			!region.dmabuf_inflight &&
			region.cc_disabled) {
		wake_rbin_shrink();
		region.cc_disabled = false;
	}
	ret = region.cc_disabled;
	spin_unlock_irqrestore(&region.lock, flags);
	return ret;
}

static void rbin_cc_allow_nonworkingset(void *data, bool *allow_nonworkingset)
{
	if ((gcma_stat_get(TOTAL_PAGE) -
			gcma_stat_get(ALLOCATED_PAGE) -
			gcma_stat_get(CACHED_PAGE)) > 0)
		*allow_nonworkingset = true;
}

static void rbin_cc_store_page_bypass(void *data, bool *bypass)
{
	if ((!current_is_kswapd() && !file_is_tiny(region.low_threshold)) ||
			is_refill_blocked() || rbin_cc_store_page_disabled())
		*bypass = true;
}

unsigned long get_rbin_available(void)
{
	return region.total_pages - get_rbin_stat(ALLOCED_PAGES);
}

static void gcma_stats_get(unsigned long *total, unsigned long *allocated,
			   unsigned long *cached, unsigned long *free)
{
	*total = gcma_stat_get(TOTAL_PAGE);
	*allocated = gcma_stat_get(ALLOCATED_PAGE);
	*cached = gcma_stat_get(CACHED_PAGE);
	*free = *total - *allocated - *cached;
}

static void rbin_show_mem(void *data, unsigned int filter, nodemask_t *nodemask)
{
	unsigned long total, allocated, cached, free;

	gcma_stats_get(&total, &allocated, &cached, &free);
	pr_info("rbintotal: %lu kB rbinpool: %lu kB\n",
		K(region.total_pages), K(get_rbin_stat(POOL_PAGES)));
	pr_info("gcmatotal: %lu kB gcmaalloc: %lu kB gcmafree: %lu kB gcmacache: %lu kB\n",
		K(total), K(allocated - get_rbin_stat(POOL_PAGES)), K(free + get_rbin_stat(POOL_PAGES)), K(cached));
}

static void rbin_meminfo(void *data, struct seq_file *m)
{
	unsigned long total, allocated, cached, free;

	gcma_stats_get(&total, &allocated, &cached, &free);
	show_val_meminfo(m, "RbinTotal", K(region.total_pages));
	show_val_meminfo(m, "RbinAlloced", K(get_rbin_stat(ALLOCED_PAGES)));
	show_val_meminfo(m, "GcmaTotal", K(total));
	show_val_meminfo(m, "GcmaAlloced", K(allocated - get_rbin_stat(POOL_PAGES)));
	show_val_meminfo(m, "GcmaFree", K(free + get_rbin_stat(POOL_PAGES)));
	show_val_meminfo(m, "GcmaCached", K(cached));
}

static void rbin_cache_adjust(void *data, unsigned long *cached)
{
	*cached += gcma_stat_get(CACHED_PAGE);
}

static void rbin_available_adjust(void *data, unsigned long *available)
{
	unsigned long total, allocated, cached, free;

	gcma_stats_get(&total, &allocated, &cached, &free);
	*available += free + cached + get_rbin_stat(POOL_PAGES);
}

static void rbin_meminfo_adjust(void *data, unsigned long *totalram, unsigned long *freeram)
{
	unsigned long total, allocated, cached, free;

	gcma_stats_get(&total, &allocated, &cached, &free);
	*totalram += total;
	*freeram += free + get_rbin_stat(POOL_PAGES);
}

static int create_rbin_page_pool(void)
{
	struct rbin_page_pool *pool;
	int order, i;

	for (order = 0; order <= MAX_RBIN_ORDER; order++) {
		pool = kzalloc(sizeof(struct rbin_page_pool), GFP_KERNEL);
		if (!pool)
			goto out;
		for (i = 0; i < POOL_TYPE_SIZE; i++)
			INIT_LIST_HEAD(&pool->items[i]);
		spin_lock_init(&pool->lock);
		region.page_pool[order] = pool;
	}
	return 0;
out:
	for (order = order - 1; order >= 0; order--)
		kfree(region.page_pool[order]);
	return -ENOMEM;
}

int init_rbinregion(unsigned long base, unsigned long size)
{
	struct kobject *kobj;
	int ret;

	spin_lock_init(&region.lock);
	if (create_rbin_page_pool())
		return -ENOMEM;

	init_waitqueue_head(&region.waitqueue);
	region.task = kthread_run(rbin_prereclaim, NULL, "rbin");
	region.task_shrink = kthread_run(rbin_shrink, NULL, "rbin_shrink");

	region.gen_pool = gen_pool_create(PAGE_SHIFT, -1);
	if (!region.gen_pool) {
		pr_err("%s failed get_pool_create\n", __func__);
		return -ENOMEM;
	}
	ret = register_gcma_area("rbin", base, size);
	if (ret) {
		gen_pool_destroy(region.gen_pool);
		return ret;
	}
	kobj = kobject_create_and_add("rbin", kernel_kobj);
	if (!kobj) {
		pr_err("failed to create kobject");
		gen_pool_destroy(region.gen_pool);
		return -ENOMEM;
	}
	ret = sysfs_create_groups(kobj, rbin_groups);
	if (ret) {
		kobject_put(kobj);
		gen_pool_destroy(region.gen_pool);
		pr_warn("sysfs initialization failed\n");
		return ret;
	}
	ret = cpuhp_setup_state_nocalls(CPUHP_AP_ONLINE_DYN,
			"rbin:online", rbin_cpu_online, NULL);
	gen_pool_add(region.gen_pool, base, size, -1);
	region.total_pages = size >> PAGE_SHIFT;
	region.low_threshold = get_low_threshold();

	register_trace_android_vh_gcma_cc_allow_nonworkingset(
			rbin_cc_allow_nonworkingset, NULL);
	register_trace_android_vh_gcma_cc_store_page_bypass(
			rbin_cc_store_page_bypass, NULL);
	register_trace_android_vh_show_mem(rbin_show_mem, NULL);
	register_trace_android_vh_meminfo_proc_show(rbin_meminfo, NULL);
	register_trace_android_vh_meminfo_cache_adjust(rbin_cache_adjust, NULL);
	register_trace_android_vh_si_mem_available_adjust(
			rbin_available_adjust, NULL);
	register_trace_android_vh_si_meminfo_adjust(rbin_meminfo_adjust, NULL);
	return 0;
}

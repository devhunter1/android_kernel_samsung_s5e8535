// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung page pool system
 *
 * Based on the ION page pool code
 * Copyright (C) 2020 Linaro Ltd.
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 * Author: <hyesoo.yu@samsung.com> for Samsung
 */

#include <linux/list.h>
#include <linux/shrinker.h>
#include <linux/spinlock.h>
#include <linux/swap.h>
#include <linux/sched/signal.h>

#include "heap_private.h"

static struct page *samsung_page_pool_fetch(struct samsung_page_pool *pool)
{
	struct page *page;

	spin_lock(&pool->lock);
	page = list_first_entry_or_null(&pool->items, struct page, lru);
	if (page) {
		pool->count--;
		list_del(&page->lru);
	}
	spin_unlock(&pool->lock);

	if (page)
		mod_node_page_state(page_pgdat(page), NR_KERNEL_MISC_RECLAIMABLE,
				    -(1 << pool->order));
	return page;
}

static struct page *samsung_page_pool_alloc(struct samsung_page_pool *pool)
{
	struct page *page;

	page = samsung_page_pool_fetch(pool);
	if (page)
		return page;

	if (fatal_signal_pending(current))
		return NULL;

	/* Unprotected page could be allocated from buddy.*/
	if (pool->protid == default_system_pool_id)
		page = alloc_pages(pool->gfp_mask, pool->order);

	return page;
}

static void samsung_page_pool_free(struct samsung_page_pool *pool, struct page *page)
{
	if (WARN_ON(pool->order != compound_order(page)))
		return;

	spin_lock(&pool->lock);
	list_add_tail(&page->lru, &pool->items);
	pool->count++;
	spin_unlock(&pool->lock);
	mod_node_page_state(page_pgdat(page), NR_KERNEL_MISC_RECLAIMABLE,
			    1 << pool->order);
}

static struct samsung_page_pool *samsung_page_pool_create(gfp_t gfp_mask, unsigned int order)
{
	struct samsung_page_pool *pool = kzalloc(sizeof(*pool), GFP_KERNEL);

	if (!pool)
		return NULL;

	pool->count = 0;
	INIT_LIST_HEAD(&pool->items);
	spin_lock_init(&pool->lock);
	pool->gfp_mask = gfp_mask;
	pool->order = order;

	return pool;
}

static void samsung_page_pool_destroy(struct samsung_page_pool *pool)
{
	struct page *page;

	/* Free any remaining pages in the pool */
	while ((page = samsung_page_pool_fetch(pool)))
		__free_pages(page, pool->order);

	kfree(pool);
}

long samsung_page_pools_get_size(struct samsung_pool_info *info)
{
	struct samsung_page_pool *pool;
	long size = 0;
	int i;

	for (i = 0; i < NUM_ORDERS; i++) {
		pool = info->pools[i];

		spin_lock(&pool->lock);
		size += ((long)pool->count << pool->order) << PAGE_SHIFT;
		spin_unlock(&pool->lock);
	}

	return size;
}

static struct page *alloc_largest_available(struct samsung_page_pool **pools, unsigned long size,
					    unsigned int max_order)
{
	struct page *page;
	int i;

	for (i = 0; i < NUM_ORDERS; i++) {
		if (size < (PAGE_SIZE << orders[i]))
			continue;
		if (max_order < orders[i])
			continue;

		page = samsung_page_pool_alloc(pools[i]);
		if (!page)
			continue;
		return page;
	}
	return NULL;
}

int samsung_page_pool_free_pages(struct samsung_pool_info *info,
				 struct list_head *page_list, enum freed_reason reason)
{
	struct samsung_page_pool **pools = info->pools;
	enum dma_heap_pool_event_type type;
	struct page *page, *tmp_page;
	long size = 0;
	int ret = 0;

	if (info->protid && (reason == FREE_UNDER_PRESSURE)) {
		ret = samsung_dma_buffer_hvc_multi(HVC_DRM_TZMP2_UNPROT, page_list, info->protid);
		// If protection fails, pages can not be freed to buddy.
		if (ret)
			reason = FREE_ERROR;
	}

	list_for_each_entry_safe(page, tmp_page, page_list, lru) {
		if (reason == FREE_UNDER_PRESSURE) {
			size -= page_size(page);
			__free_pages(page, compound_order(page));
		} else {
			size += page_size(page);
			samsung_page_pool_free(pools[page_order_index(page)], page);
		}
	}

	if (reason == FREE_UNDER_PRESSURE) {
		type = DMA_HEAP_POOL_EVENT_SHRINK;
	} else {
		type = (reason == FREE_NORMAL) ? DMA_HEAP_POOL_EVENT_FREE :
		       (reason == FREE_PREFETCH) ? DMA_HEAP_POOL_EVENT_PREFETCH :
						   DMA_HEAP_POOL_EVENT_FALLBACK;
	}

	dma_heap_event_pool_record(type, info->protid, 0, size, samsung_page_pools_get_size(info));

	return ret;
}

#define DMA_HEAP_ALLOC_MAX (totalram_pages() >> 1)
int samsung_page_pool_alloc_pages(struct samsung_pool_info *info, unsigned long size,
				  struct list_head *page_list, unsigned int *nr_pages,
				  unsigned long *alloced, bool never_fail)
{
	struct samsung_page_pool **pools = info->pools;
	struct list_head exception_pages;
	struct page *page, *tmp_page;
	unsigned long size_remaining = size;
	unsigned int max_order = orders[0];
	int ret, i = 0;

	dma_heap_event_begin();

	if ((size >> PAGE_SHIFT) > DMA_HEAP_ALLOC_MAX) {
		perrfn("Requested size %zu is too large, it should be under %ld",
		       size, DMA_HEAP_ALLOC_MAX << PAGE_SHIFT);
		return -ENOMEM;
	}

	INIT_LIST_HEAD(&exception_pages);

	while (size_remaining > 0) {
		/*
		 * Avoid trying to allocate memory if the process
		 * has been killed by SIGKILL
		 */
		if (fatal_signal_pending(current)) {
			perrfn("Fatal signal pending pid #%d", current->pid);
			ret = -EINTR;
			goto free_buffer;
		}

		page = alloc_largest_available(pools, size_remaining, max_order);
		if (!page) {
			if (!never_fail)
				break;

			ret = fatal_signal_pending(current) ? -EINTR : -ENOMEM;
			perrfn("Failed to allocate page (ret %d)", ret);
			goto free_buffer;
		}

		if (is_dma_heap_exception_page(page)) {
			list_add_tail(&page->lru, &exception_pages);
		} else {
			list_add_tail(&page->lru, page_list);
			size_remaining -= page_size(page);
			i++;
		}
		max_order = compound_order(page);
	}

	/*
	 * protected pool is allocated from only normal pool, so protected page is not
	 * inside exception region because normal pool doesn't allocate the page
	 * from exception area. So, protected page is not freed to buddy.
	 */
	list_for_each_entry_safe(page, tmp_page, &exception_pages, lru)
		__free_pages(page, compound_order(page));

	*nr_pages = i;
	*alloced = size - size_remaining;

	__dma_heap_event_record(DMA_HEAP_EVENT_PAGE_POOL_ALLOC, info->name, *alloced, begin, 0);
	dma_heap_event_pool_record(DMA_HEAP_POOL_EVENT_ALLOC, info->protid, size,
				   -(*alloced), samsung_page_pools_get_size(info));

	return 0;

free_buffer:
	list_for_each_entry_safe(page, tmp_page, &exception_pages, lru)
		__free_pages(page, compound_order(page));

	samsung_page_pool_free_pages(info, page_list, FREE_ERROR);

	return ret;
}

#define MAX_DMA_HEAP 16

struct samsung_pool_info samsung_pool_infos[MAX_DMA_HEAP];
unsigned char num_samsung_heap;
rwlock_t samsung_pool_info_lock;

void samsung_pool_set_prefetch_min(struct samsung_pool_info *info, unsigned int min)
{
	write_lock(&samsung_pool_info_lock);
	info->min = min;
	write_unlock(&samsung_pool_info_lock);
}

struct samsung_pool_info *get_samsung_pool_info(unsigned int protid)
{
	int i;

	read_lock(&samsung_pool_info_lock);
	for (i = 0; i < num_samsung_heap; i++) {
		if (protid == samsung_pool_infos[i].protid) {
			read_unlock(&samsung_pool_info_lock);
			return &samsung_pool_infos[i];
		}
	}
	read_unlock(&samsung_pool_info_lock);
	return NULL;
}

#define HIGH_ORDER_GFP  (((GFP_HIGHUSER | __GFP_ZERO | __GFP_NOWARN \
				| __GFP_NORETRY) & ~__GFP_RECLAIM) \
				| __GFP_COMP)
#define LOW_ORDER_GFP (GFP_HIGHUSER | __GFP_ZERO | __GFP_COMP)
static gfp_t order_flags[] = {HIGH_ORDER_GFP, HIGH_ORDER_GFP, HIGH_ORDER_GFP, LOW_ORDER_GFP};

int add_samsung_pool_info(const char *name, unsigned int protid)
{
	int i, ret = 0;
	struct samsung_pool_info *info;

	write_lock(&samsung_pool_info_lock);
	if (num_samsung_heap == MAX_DMA_HEAP) {
		ret = -EINVAL;

		perrfn("The number of samsung page pool exceeds %d", MAX_DMA_HEAP);
		goto err_add_heap;
	}

	info = &samsung_pool_infos[num_samsung_heap];

	info->name = name;
	info->protid = protid;

	for (i = 0; i < NUM_ORDERS; i++) {
		info->pools[i] = samsung_page_pool_create(order_flags[i], orders[i]);
		if (!info->pools[i]) {
			int j;

			for (j = 0; j < i; j++)
				samsung_page_pool_destroy(info->pools[j]);

			ret = -ENOMEM;
			goto err_add_heap;
		}
		info->pools[i]->protid = protid;
	}
	num_samsung_heap++;

err_add_heap:
	write_unlock(&samsung_pool_info_lock);

	return ret;
}

static int samsung_page_pool_do_shrink(struct samsung_pool_info *info, int nr_to_scan)
{
	struct samsung_page_pool **pool = info->pools;
	int total = 0;
	int i;

	for (i = 0; i < NUM_ORDERS; i++) {
		struct list_head page_list;
		int fetch = 0;

		INIT_LIST_HEAD(&page_list);

		while (fetch < nr_to_scan) {
			struct page *page;

			page = samsung_page_pool_fetch(pool[i]);
			if (!page)
				break;

			list_add_tail(&page->lru, &page_list);
			fetch += (1 << pool[i]->order);
		}

		if (list_empty(&page_list))
			continue;

		if (samsung_page_pool_free_pages(info, &page_list, FREE_UNDER_PRESSURE))
			continue;

		nr_to_scan -= fetch;
		total += fetch;
	}

	return total;
}

static int samsung_page_pools_shrink(int nr_to_scan)
{
	long nr_total = 0;
	long nr_freed;
	int i;

	read_lock(&samsung_pool_info_lock);
	for (i = 0; i < num_samsung_heap; i++) {
		struct samsung_pool_info *info = &samsung_pool_infos[i];

		if (info->min > samsung_page_pools_get_size(info))
			continue;

		nr_freed = samsung_page_pool_do_shrink(info, nr_to_scan);
		nr_to_scan -= nr_freed;
		nr_total += nr_freed;
		if (nr_to_scan <= 0)
			break;
	}
	read_unlock(&samsung_pool_info_lock);

	return nr_total;
}

long samsung_heap_pools_get_total(void)
{
	int i;
	long size = 0;

	read_lock(&samsung_pool_info_lock);
	for (i = 0; i < num_samsung_heap; i++)
		size += samsung_page_pools_get_size(&samsung_pool_infos[i]);
	read_unlock(&samsung_pool_info_lock);

	return size;
}

static unsigned long samsung_page_pools_shrink_count(struct shrinker *shrinker,
						     struct shrink_control *sc)
{
	long size = samsung_heap_pools_get_total();

	return size ? size >> PAGE_SHIFT : SHRINK_EMPTY;
}

static unsigned long samsung_page_pools_shrink_scan(struct shrinker *shrinker,
						    struct shrink_control *sc)
{
	long nr_total;

	if (sc->nr_to_scan == 0)
		return 0;

	nr_total = samsung_page_pools_shrink(sc->nr_to_scan);

	return (nr_total) ? nr_total : SHRINK_STOP;
}

static struct shrinker *samsung_pool_shrinker;

static int samsung_page_pool_init_shrinker(void)
{
	samsung_pool_shrinker = shrinker_alloc(0, "samsung-page-pool-shrinker");
	if (!samsung_pool_shrinker)
		return -ENOMEM;

	samsung_pool_shrinker->count_objects = samsung_page_pools_shrink_count;
	samsung_pool_shrinker->scan_objects = samsung_page_pools_shrink_scan;
	shrinker_register(samsung_pool_shrinker);

	return 0;
}

int samsung_page_pool_init(void)
{
	rwlock_init(&samsung_pool_info_lock);

	return samsung_page_pool_init_shrinker();
}

void samsung_page_pool_release(void)
{
	shrinker_free(samsung_pool_shrinker);
}

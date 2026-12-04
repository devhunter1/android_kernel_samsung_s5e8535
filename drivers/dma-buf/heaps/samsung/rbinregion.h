// SPDX-License-Identifier: GPL-2.0
#ifndef	_RBINREGION_H
#define	_RBINREGION_H

#include <linux/mm.h>
#include <linux/genalloc.h>

#define MAX_RBIN_ORDER 10

enum rbin_stat_type {
	ALLOCED_PAGES,
	POOL_PAGES,
	NR_RBIN_STATS,
};

struct rbin_region {
	struct rbin_page_pool *page_pool[MAX_RBIN_ORDER + 1];
	struct gen_pool *gen_pool;
	struct task_struct *task;
	struct task_struct *task_shrink;
	spinlock_t lock;
	wait_queue_head_t waitqueue;
	unsigned long timeout;
	unsigned long last_jiffies;
	unsigned long low_threshold;
	unsigned long total_pages;
	int dmabuf_inflight;
	bool cc_disabled;
	bool refill_blocked;
	bool task_run;
	bool shrink_run;
	atomic_t stats[NR_RBIN_STATS];
};

/* page types we track in the pool */
enum {
	POOL_LOWPAGE,	/* Clean lowmem pages */
	POOL_HIGHPAGE,	/* Clean highmem pages */
	POOL_TYPE_SIZE,
};

/**
 * struct rbin_page_pool
 * @items[]:	array of list of pages of the specific type
 * @count[]:	array of number of pages of the type in the pool
 * @lock:	protect this struct
 */
struct rbin_page_pool {
	struct list_head items[POOL_TYPE_SIZE];
	int count[POOL_TYPE_SIZE];
	spinlock_t lock;
};

void add_rbin_stat(int nr_pages, enum rbin_stat_type type);
void sub_rbin_stat(int nr_pages, enum rbin_stat_type type);
unsigned long get_rbin_available(void);
struct page *alloc_rbin_page_from_pool(unsigned long size);
struct page *alloc_rbin_page(unsigned long size, unsigned long *last_size);
void free_rbin_page(struct page *page);
void set_rbin_cpumask(int first_cpu, int last_cpu);
int init_rbinregion(unsigned long base, unsigned long size);

#endif /* _RBINREGION_H */

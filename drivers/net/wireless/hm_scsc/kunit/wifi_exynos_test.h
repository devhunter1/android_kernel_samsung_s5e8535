#ifndef WIFI_EXYNOS_TEST_H
#define WIFI_EXYNOS_TEST_H

#include "../mbulk.h"

#define MBULK_DAT_BUFSZ_REQ_BEST_MAGIC  ((u32)(-2))

/* Mbulk tracker - tracks mbulks sent and returned by fw */
struct mbulk_tracker {
	mbulk_colour colour;
};

/* mbulk pool */
struct mbulk_pool {
	bool         valid;                   /** is valid */
	u8           pid;                     /** pool id */
	struct mbulk *free_list;              /** head of free segment list */
	int          free_cnt;                /** current number of free segments */
	int          usage[MBULK_CLASS_MAX];  /** statistics of usage per mbulk clas*/
	char         *base_addr;              /** base address of the pool */
	char         *end_addr;               /** exclusive end address of the pool */
	mbulk_len_t  seg_size;                /** segment size in bytes "excluding" struct mbulk */
	u8           guard;                   /** pool guard **/
	int          tot_seg_num;             /** total number of segments in this pool */
	struct mbulk_tracker *mbulk_tracker;
	char	     shift;
#ifdef CONFIG_SCSC_WLAN_HIP4_PROFILING
	int          minor;
#endif
};

extern struct mbulk_pool mbulk_pools[MBULK_POOL_ID_MAX];

void mbulk_pool_put(struct mbulk_pool *pool, struct mbulk *m);
struct mbulk *mbulk_seg_generic_alloc(struct mbulk_pool *pool,
				      enum mbulk_class clas, size_t sig_bufsz, size_t dat_bufsz);
int mbulk_pool_get_free_count(u8 pool_id);
struct mbulk *mbulk_with_signal_alloc_by_pool(struct scsc_service *service, u8 pool_id, mbulk_colour colour,
					      enum mbulk_class clas, size_t sig_bufsz_req, size_t dat_bufsz);
mbulk_colour mbulk_get_colour(u8 pool_id, struct mbulk *m);
#ifdef CONFIG_SCSC_WLAN_DEBUG
int mbulk_pool_add(u8 pool_id, char *base, char *end, size_t seg_size, u8 guard, int minor);
#else
int mbulk_pool_add(u8 pool_id, char *base, char *end, size_t seg_size, u8 guard);
#endif
void mbulk_pool_remove(u8 pool_id);
void mbulk_pool_dump(u8 pool_id, int max_cnt);
void mbulk_free_virt_host(struct mbulk *m);

#endif //WIFI_EXYNOS_TEST_H


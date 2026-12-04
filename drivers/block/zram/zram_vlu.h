#ifndef _ZRAM_VLU_H_
#define _ZRAM_VLU_H_

#include "zram_drv.h"

#ifdef CONFIG_ZRAM_VLU
bool zram_vlu_is_configured(struct zram *zram);
void zram_vlu_init(struct zram *zram, size_t size);
void zram_vlu_deinit(struct zram *zram);
int zram_vlu_expand(struct zram *zram, unsigned long blk_idx);
int zram_vlu_is_expandable(struct zram *zram, unsigned long long limit);
extern struct device_attribute dev_attr_vlu_init;
extern struct device_attribute dev_attr_vlu_reset;
#else
#define zram_vlu_is_configured(zram)			(false)
#define zram_vlu_init(zram, size)			do {} while (0)
#define zram_vlu_deinit(zram)				do {} while (0)
#define zram_vlu_expand(zram, blk_idx)			(0)
#define zram_vlu_is_expandable(zram, limit)		(true)
#endif

#ifdef CONFIG_ZRAM_VLU_DISCARD
extern struct device_attribute dev_attr_discard_stat;
void zram_vlu_free_chunk_locked(struct zram *zram, unsigned long chunk_idx);
static inline void zram_vlu_inc_nr_io(struct zram *zram)
{
	if (zram_vlu_is_configured(zram))
		atomic64_inc(&zram->nr_io_request);
}
static inline void zram_vlu_dec_nr_io(struct zram *zram)
{
	if (zram_vlu_is_configured(zram))
		atomic64_dec(&zram->nr_io_request);
}
#else
#define zram_vlu_free_chunk_locked(zram, chunk_idx)	do {} while (0)
#define zram_vlu_inc_nr_io(zram)			do {} while (0)
#define zram_vlu_dec_nr_io(zram)			do {} while (0)
#endif

#endif
